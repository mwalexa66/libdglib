/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

/**
 * @file sample_httpconf.c
 * @brief Beginner tutorial & benchmark for the libdglib Apache httpd.conf
 *        streaming SAX and indexed DOM parser.
 *
 * Demonstrates:
 *  - Part 1: Streaming Apache SAX parsing -- maintaining an explicit nested
 *            section stack inside @c user_ctx across file/section/directive/
 *            include/comment events, plus early abort (@c HTTPD_ERR_ABORTED)
 *            and mismatched closing-tag diagnostics
 *            (@c HTTPD_ERR_SECTION_MISMATCH).
 *  - Part 2: Indexed DOM parsing -- loading the same config into @c httpd_conf,
 *            traversing the AST via @c dom_traverse() with @c user_ctx,
 *            case-insensitive O(1) lookups via @c httpd_find_first() /
 *            @c httpd_next_match(), source-file provenance via
 *            @c httpd_node_file(), live DOM mutation with dirty tracking
 *            (@c httpd_set_directive_args / @c httpd_append_node /
 *            @c httpd_remove_node), visual dump (@c httpd_dump_tree), and
 *            round-trip serialization via @c httpd_to_sbuf().
 *  - Part 3: Head-to-head SAX vs DOM throughput benchmark (ms & MB/s).
 *
 * Usage:
 *   sample_httpconf [path/to/httpd.conf]
 *   (Uses a built-in Apache 2.4 httpd.conf when no file path is provided.)
 */

#include "libdglib.h"
#include "httpconf.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HTTPD_SAX_MAX_DEPTH  64
#define HTTPD_SAX_FRAME_MAX  72
#define HTTPD_SAX_PATH_MAX   512
#define HTTPD_PREVIEW_LIMIT  24

/* Built-in fallback Apache httpd.conf (short C89 literals <= 509 bytes each) */
static const char *g_builtin_httpd_lines[] = {
    "# Sample Apache 2.4 httpd.conf for libdglib\n",
    "ServerRoot \"/etc/httpd\"\n",
    "Listen 80\n",
    "Listen 443 https\n",
    "ServerAdmin admin@example.com\n",
    "LoadModule rewrite_module modules/mod_rewrite.so\n",
    "LoadModule ssl_module modules/mod_ssl.so\n",
    "\n",
    "<IfModule mpm_event_module>\n",
    "    StartServers 2\n",
    "    MaxRequestWorkers 150\n",
    "</IfModule>\n",
    "\n",
    "<VirtualHost *:80>\n",
    "    ServerName www.example.com\n",
    "    DocumentRoot \"/var/www/html\"\n",
    "    <Directory \"/var/www/html\">\n",
    "        Options Indexes FollowSymLinks\n",
    "        AllowOverride All\n",
    "        Require all granted\n",
    "    </Directory>\n",
    "    ErrorLog \"logs/error_log\"\n",
    "</VirtualHost>\n",
    "\n",
    "IncludeOptional conf.d/*.conf\n",
    NULL
};

/* Safely copy up to dst_size-1 bytes into dst and NUL-terminate */
static void copy_trunc(char *dst, size_t dst_size, const char *src, size_t src_len)
{
    size_t n;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    n = src_len;
    if (n >= dst_size) {
        n = dst_size - 1;
    }
    if (n > 0) {
        memcpy(dst, src, n);
    }
    dst[n] = '\0';
}

/* Safely append a NUL-terminated string to dst within dst_size bytes */
static void append_trunc(char *dst, size_t dst_size, const char *src)
{
    size_t cur;
    size_t add;

    if (dst == NULL || dst_size == 0 || src == NULL) {
        return;
    }
    cur = strlen(dst);
    if (cur + 1 >= dst_size) {
        return;
    }
    add = strlen(src);
    if (add >= dst_size - cur) {
        add = dst_size - cur - 1;
    }
    if (add > 0) {
        memcpy(dst + cur, src, add);
    }
    dst[cur + add] = '\0';
}

/* Load an entire file into a malloc'd buffer for in-memory benchmarking */
static char *slurp_file(const char *path, size_t *out_len)
{
    FILE *fp;
    long fsz;
    size_t len;
    char *buf;

    *out_len = 0;
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    fsz = ftell(fp);
    if (fsz < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);

    len = (size_t)fsz;
    buf = (char *)malloc(len + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    if (len > 0 && fread(buf, 1, len, fp) != len) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    buf[len] = '\0';
    fclose(fp);
    *out_len = len;
    return buf;
}

static char *build_fallback_httpd(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(1024);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_httpd_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_httpd_lines[i]) != 0) {
            sbuf_kill(sb);
            return NULL;
        }
    }
    *out_len = sbuf_len(sb);
    copy = (char *)malloc(*out_len + 1);
    if (copy != NULL) {
        memcpy(copy, sbuf_cstr(sb), *out_len + 1);
    }
    sbuf_kill(sb);
    return copy;
}

/* ==========================================================================
 * PART 1: STREAMING APACHE SAX STATE MACHINE (Beginner Tutorial)
 *
 * Each <Section arg> pushes a scope label onto stack[depth]; directives and
 * includes render their full nested scope path (e.g.
 * "/VirtualHost[*:80]/Directory[/var/www/html]/AllowOverride"), and
 * </Section> pops the top frame.
 * ========================================================================== */

typedef struct httpd_sax_ctx {
    char stack[HTTPD_SAX_MAX_DEPTH][HTTPD_SAX_FRAME_MAX];
    size_t depth;
    size_t max_depth;

    size_t files_entered;
    size_t sections;
    size_t directives;
    size_t includes;
    size_t comments;
    size_t blanks;
    size_t total_events;

    int print_events;
    size_t preview_limit;
    size_t printed;

    int had_error;
    httpd_error last_err;
} httpd_sax_ctx;

static void sax_format_scope(const httpd_sax_ctx *c, char *out, size_t out_size)
{
    size_t i;
    size_t stored;

    if (c->depth == 0) {
        copy_trunc(out, out_size, "/", 1);
        return;
    }
    out[0] = '\0';
    stored = (c->depth < HTTPD_SAX_MAX_DEPTH) ? c->depth : HTTPD_SAX_MAX_DEPTH;
    for (i = 0; i < stored; i++) {
        append_trunc(out, out_size, "/");
        append_trunc(out, out_size, c->stack[i]);
    }
    if (c->depth > HTTPD_SAX_MAX_DEPTH) {
        append_trunc(out, out_size, "/...");
    }
}

static int sax_on_file_enter(void *user_ctx, const httpd_file *file)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;

    (void)file;
    c->files_entered++;
    c->total_events++;
    return 0;
}

static int sax_on_file_exit(void *user_ctx, const httpd_file *file)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;

    (void)file;
    c->total_events++;
    return 0;
}

static int sax_on_section_start(void *user_ctx, const httpd_file *file, size_t line_no,
                                const char *name, const sbuf * const *args, size_t argc)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;
    char label[HTTPD_SAX_FRAME_MAX];
    char scope[HTTPD_SAX_PATH_MAX];

    (void)file;
    c->sections++;
    c->total_events++;

    copy_trunc(label, sizeof(label), name, name != NULL ? strlen(name) : 0);
    if (argc > 0 && args != NULL && args[0] != NULL) {
        append_trunc(label, sizeof(label), "[");
        append_trunc(label, sizeof(label), sbuf_cstr(args[0]));
        append_trunc(label, sizeof(label), "]");
    }
    if (c->depth < HTTPD_SAX_MAX_DEPTH) {
        copy_trunc(c->stack[c->depth], HTTPD_SAX_FRAME_MAX, label, strlen(label));
    }
    c->depth++;
    if (c->depth > c->max_depth) {
        c->max_depth = c->depth;
    }

    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_scope(c, scope, sizeof(scope));
        printf("  [SAX %2lu] L%-3lu %-36s <section start>\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no, scope);
        c->printed++;
    }
    return 0;
}

static int sax_on_section_end(void *user_ctx, const httpd_file *file, size_t line_no,
                              const char *name)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    (void)name;
    c->total_events++;
    if (c->depth > 0) {
        c->depth--;
    }
    return 0;
}

static int sax_on_directive(void *user_ctx, const httpd_file *file, size_t line_no,
                            const char *name, const sbuf * const *args, size_t argc)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;
    char scope[HTTPD_SAX_PATH_MAX];
    char arg_buf[64];
    size_t i;

    (void)file;
    c->directives++;
    c->total_events++;

    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_scope(c, scope, sizeof(scope));
        if (strcmp(scope, "/") != 0) {
            append_trunc(scope, sizeof(scope), "/");
        }
        append_trunc(scope, sizeof(scope), name != NULL ? name : "");

        arg_buf[0] = '\0';
        for (i = 0; i < argc; i++) {
            if (i > 0) {
                append_trunc(arg_buf, sizeof(arg_buf), " ");
            }
            if (args != NULL && args[i] != NULL) {
                append_trunc(arg_buf, sizeof(arg_buf), sbuf_cstr(args[i]));
            }
        }
        printf("  [SAX %2lu] L%-3lu %-36s = %s\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no, scope, arg_buf);
        c->printed++;
    }
    return 0;
}

static int sax_on_include(void *user_ctx, const httpd_file *file, size_t line_no,
                          const char *pattern, int is_optional)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;
    char scope[HTTPD_SAX_PATH_MAX];

    (void)file;
    c->includes++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_scope(c, scope, sizeof(scope));
        printf("  [SAX %2lu] L%-3lu %-36s %s \"%s\"\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no, scope,
               is_optional ? "IncludeOptional" : "Include",
               pattern != NULL ? pattern : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_comment(void *user_ctx, const httpd_file *file, size_t line_no,
                          const char *text)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    (void)text;
    c->comments++;
    c->total_events++;
    return 0;
}

static int sax_on_blank(void *user_ctx, const httpd_file *file, size_t line_no)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    c->blanks++;
    c->total_events++;
    return 0;
}

static void sax_on_error(void *user_ctx, const httpd_error *err)
{
    httpd_sax_ctx *c = (httpd_sax_ctx *)user_ctx;

    c->had_error = 1;
    if (err != NULL) {
        c->last_err = *err;
    }
}

/* Early-abort SAX callback stopping as soon as "Listen" is seen */
typedef struct httpd_find_ctx {
    char listen_arg[64];
    int found;
    size_t directives_seen;
} httpd_find_ctx;

static int find_listen_cb(void *user_ctx, const httpd_file *file, size_t line_no,
                          const char *name, const sbuf * const *args, size_t argc)
{
    httpd_find_ctx *f = (httpd_find_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    f->directives_seen++;
    if (name != NULL && strcmp(name, "Listen") == 0) {
        if (argc > 0 && args != NULL && args[0] != NULL) {
            copy_trunc(f->listen_arg, sizeof(f->listen_arg),
                       sbuf_cstr(args[0]), sbuf_len(args[0]));
        }
        f->found = 1;
        return 1; /* Abort SAX immediately with HTTPD_ERR_ABORTED */
    }
    return 0;
}

/* ==========================================================================
 * PART 2: DOM TRAVERSAL & LIVE MUTATION DEMO
 * ========================================================================== */

typedef struct httpd_dom_stats {
    size_t total_nodes;
    size_t directives;
    size_t sections;
    size_t includes;
    size_t included_files;
    size_t comments;
    size_t blanks;
} httpd_dom_stats;

static int httpd_dom_count_visitor(void *node_ptr, void *user_ctx)
{
    const httpd_node *n = (const httpd_node *)node_ptr;
    httpd_dom_stats *st = (httpd_dom_stats *)user_ctx;

    st->total_nodes++;
    switch (n->type) {
        case HTTPD_ROOT:          break;
        case HTTPD_DIRECTIVE:     st->directives++;     break;
        case HTTPD_SECTION:       st->sections++;       break;
        case HTTPD_INCLUDE:       st->includes++;       break;
        case HTTPD_INCLUDED_FILE: st->included_files++; break;
        case HTTPD_COMMENT:       st->comments++;       break;
        case HTTPD_BLANK:         st->blanks++;         break;
    }
    return 0;
}

/* Dedicated live mutation & dirty-tracking demo on the built-in config */
static int demo_httpd_mutation(void)
{
    char *src;
    size_t len = 0;
    httpd_conf *conf;
    httpd_error err;
    httpd_node *listen_node;
    httpd_node *sec;
    httpd_node *dir;
    const httpd_file *origin;
    const char *new_listen[1] = { "8080" };
    const char *loc_arg[1] = { "/health" };
    const char *req_args[2] = { "all", "granted" };
    const char *tok_arg[1] = { "Prod" };
    sbuf *ser;

    src = build_fallback_httpd(&len);
    if (src == NULL) {
        return -1;
    }
    conf = httpd_parse_str(src, len, ".", HTTPD_OPT_NO_INCLUDES, &err);
    free(src);
    if (conf == NULL) {
        fprintf(stderr, "Mutation demo parse failed: %s\n", err.msg);
        return -1;
    }

    printf("\nLive DOM mutation & dirty tracking (built-in demo):\n");
    listen_node = httpd_find_first(conf, "listen"); /* case-insensitive O(1) */
    if (listen_node != NULL) {
        origin = httpd_node_file(conf, listen_node);
        printf("  Before edit: Listen %s (file=%s, line=%lu, dirty=%d)\n",
               httpd_get_arg(listen_node, 0),
               (origin != NULL && origin->path != NULL) ? sbuf_cstr(origin->path) : "?",
               (unsigned long)listen_node->line_no,
               origin != NULL ? origin->dirty : 0);

        (void)httpd_set_directive_args(conf, listen_node, new_listen, 1);
        printf("  After  edit: Listen %s (dirty=%d)\n",
               httpd_get_arg(listen_node, 0),
               origin != NULL ? origin->dirty : 0);
    }

    /* Append a new <Location "/health"> section and top-level ServerTokens */
    dir = httpd_new_directive("ServerTokens", tok_arg, 1);
    (void)httpd_append_node(conf, httpd_root(conf), dir);

    sec = httpd_new_section("Location", loc_arg, 1);
    if (sec != NULL && httpd_append_node(conf, httpd_root(conf), sec) == HTTPD_OK) {
        (void)httpd_append_node(conf, sec, httpd_new_directive("Require", req_args, 2));
    }

    /* Remove ServerAdmin and verify index stays synchronized */
    {
        httpd_node *sa = httpd_find_first(conf, "ServerAdmin");
        if (sa != NULL) {
            (void)httpd_remove_node(conf, sa);
        }
        printf("  Removed ServerAdmin -> httpd_find_first(\"ServerAdmin\") = %s\n",
               httpd_find_first(conf, "ServerAdmin") == NULL ? "NULL (index updated)" : "FOUND");
    }

    ser = sbuf_init(512);
    if (ser != NULL && httpd_to_sbuf(conf, NULL, ser, 0) == HTTPD_OK) {
        printf("  Round-trip httpd_to_sbuf() after edits: %lu bytes\n",
               (unsigned long)sbuf_len(ser));
    }
    sbuf_kill(ser);

    /* Synthetic DOM unclosed-section error test */
    {
        const char *bad_dom = "<IfModule mod_ssl.c>\n  Listen 443\n";
        httpd_conf *fail_c;
        memset(&err, 0, sizeof(err));
        fail_c = httpd_parse_str(bad_dom, strlen(bad_dom), ".", HTTPD_OPT_NO_INCLUDES, &err);
        printf("[Synthetic test] DOM bad config  : conf=%s, code=%d (UNCLOSED=%d) at line %lu -> \"%s\"\n\n",
               fail_c == NULL ? "NULL" : "NON-NULL",
               err.code, HTTPD_ERR_UNCLOSED,
               (unsigned long)err.line, err.msg);
        if (fail_c != NULL) {
            httpd_kill(fail_c);
        }
    }

    httpd_kill(conf);
    return 0;
}

/* Minimal zero-overhead SAX callbacks for pure throughput benchmarking */
static int bench_on_dir(void *ctx, const httpd_file *f, size_t line,
                        const char *name, const sbuf * const *args, size_t argc)
{
    (void)f;
    (void)line;
    (void)name;
    (void)args;
    (void)argc;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_sec(void *ctx, const httpd_file *f, size_t line,
                        const char *name, const sbuf * const *args, size_t argc)
{
    (void)f;
    (void)line;
    (void)name;
    (void)args;
    (void)argc;
    (*(size_t *)ctx)++;
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int httpconf_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    int parse_opts = HTTPD_OPT_INCLUDE_SUBTREE;
    char *conf_buf = NULL;
    size_t conf_len = 0;

    httpd_sax_callbacks sax_cb;
    httpd_sax_ctx sax_ctx;
    httpd_error herr;
    int sax_rc;
    httpd_conf *conf = NULL;
    httpd_dom_stats dom_st;

    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 stage_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (input_file != NULL) {
        conf_buf = slurp_file(input_file, &conf_len);
        if (conf_buf == NULL) {
            fprintf(stderr, "Error: cannot read httpd.conf file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)conf_len);
    } else {
        conf_buf = build_fallback_httpd(&conf_len);
        if (conf_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback httpd.conf.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        parse_opts = HTTPD_OPT_NO_INCLUDES;
        printf("Input source: built-in sample httpd.conf (%lu bytes; pass an httpd.conf file as argv[1] to parse yours)\n\n",
               (unsigned long)conf_len);
    }

    /* ======================================================================
     * PART 1: STREAMING APACHE SAX PARSER
     * ====================================================================== */
    printf("=== Part 1: Streaming Apache SAX Parser (Zero-DOM Section Stack) ===\n");
    memset(&sax_cb, 0, sizeof(sax_cb));
    sax_cb.on_file_enter    = sax_on_file_enter;
    sax_cb.on_file_exit     = sax_on_file_exit;
    sax_cb.on_section_start = sax_on_section_start;
    sax_cb.on_section_end   = sax_on_section_end;
    sax_cb.on_directive     = sax_on_directive;
    sax_cb.on_include       = sax_on_include;
    sax_cb.on_comment       = sax_on_comment;
    sax_cb.on_blank         = sax_on_blank;
    sax_cb.on_error         = sax_on_error;

    memset(&sax_ctx, 0, sizeof(sax_ctx));
    sax_ctx.print_events  = 1;
    sax_ctx.preview_limit = HTTPD_PREVIEW_LIMIT;
    memset(&herr, 0, sizeof(herr));

    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        sax_rc = httpd_sax_parse_file(input_file, NULL, &sax_cb, &sax_ctx, parse_opts, &herr);
        if (sax_rc == HTTPD_ERR_INCLUDE_MISSING) {
            printf("  (Note: external Include target not present locally; retrying with HTTPD_OPT_NO_INCLUDES)\n");
            parse_opts = HTTPD_OPT_NO_INCLUDES;
            memset(&sax_ctx, 0, sizeof(sax_ctx));
            sax_ctx.print_events  = 1;
            sax_ctx.preview_limit = HTTPD_PREVIEW_LIMIT;
            memset(&herr, 0, sizeof(herr));
            stage_us = dg_dt_tick_us64();
            sax_rc = httpd_sax_parse_file(input_file, NULL, &sax_cb, &sax_ctx, parse_opts, &herr);
        }
    } else {
        sax_rc = httpd_sax_parse_str(conf_buf, conf_len, ".", &sax_cb, &sax_ctx, parse_opts, &herr);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (sax_rc != HTTPD_OK) {
        fprintf(stderr, "Apache SAX parse failed (code=%d) at %s:%lu: %s\n",
                sax_rc, herr.file, (unsigned long)herr.line, herr.msg);
        rc = -1;
    } else {
        size_t total_printable = sax_ctx.sections + sax_ctx.directives + sax_ctx.includes;
        if (total_printable > sax_ctx.preview_limit) {
            printf("  ... (%lu more directives/sections omitted from preview)\n",
                   (unsigned long)(total_printable - sax_ctx.preview_limit));
        }
        printf("SAX summary (%.3f ms): events=%lu, files=%lu, max_depth=%lu\n",
               (double)stage_us / 1000.0,
               (unsigned long)sax_ctx.total_events,
               (unsigned long)sax_ctx.files_entered,
               (unsigned long)sax_ctx.max_depth);
        printf("  sections=%lu, directives=%lu, includes=%lu, comments=%lu, blanks=%lu\n",
               (unsigned long)sax_ctx.sections,
               (unsigned long)sax_ctx.directives,
               (unsigned long)sax_ctx.includes,
               (unsigned long)sax_ctx.comments,
               (unsigned long)sax_ctx.blanks);
    }

    /* Demonstrate SAX early-abort & section-mismatch diagnostics */
    if (rc == 0) {
        const char *abort_cfg = "ServerRoot \"/etc/httpd\"\nListen 8080\nServerName demo\n";
        const char *bad_cfg   = "<VirtualHost *:80>\n  ServerName x\n</Directory>\n";
        httpd_sax_callbacks find_cb;
        httpd_find_ctx find_ctx;
        httpd_sax_ctx err_ctx;
        int abort_rc;
        int err_rc;

        memset(&find_cb, 0, sizeof(find_cb));
        find_cb.on_directive = find_listen_cb;
        memset(&find_ctx, 0, sizeof(find_ctx));
        abort_rc = httpd_sax_parse_str(abort_cfg, strlen(abort_cfg), ".",
                                       &find_cb, &find_ctx, HTTPD_OPT_NO_INCLUDES, NULL);
        printf("[Synthetic test] SAX early-abort : rc=%d (HTTPD_ERR_ABORTED=%d), Listen=\"%s\" after %lu directives\n",
               abort_rc, HTTPD_ERR_ABORTED, find_ctx.listen_arg,
               (unsigned long)find_ctx.directives_seen);

        memset(&err_ctx, 0, sizeof(err_ctx));
        memset(&herr, 0, sizeof(herr));
        err_rc = httpd_sax_parse_str(bad_cfg, strlen(bad_cfg), ".",
                                     &sax_cb, &err_ctx, HTTPD_OPT_NO_INCLUDES, &herr);
        printf("[Synthetic test] SAX bad section : rc=%d (MISMATCH=%d) at line %lu -> \"%s\"\n\n",
               err_rc, HTTPD_ERR_SECTION_MISMATCH,
               (unsigned long)herr.line, herr.msg);
    }

    /* ======================================================================
     * PART 2: INDEXED DOM PARSER, HASH LOOKUPS & LIVE MUTATION
     * ====================================================================== */
    if (rc == 0) {
        printf("=== Part 2: Indexed Apache DOM Parser (dom_tree + htab) ===\n");
        memset(&herr, 0, sizeof(herr));
        stage_us = dg_dt_tick_us64();
        if (input_file != NULL) {
            conf = httpd_parse_file(input_file, NULL, parse_opts, &herr);
        } else {
            conf = httpd_parse_str(conf_buf, conf_len, ".", parse_opts, &herr);
        }
        stage_us = dg_dt_tick_us64() - stage_us;

        if (conf == NULL) {
            fprintf(stderr, "Apache DOM parse failed (code=%d) at %s:%lu: %s\n",
                    herr.code, herr.file, (unsigned long)herr.line, herr.msg);
            rc = -1;
        }
    }

    if (rc == 0 && conf != NULL) {
        httpd_node *root = httpd_root(conf);
        httpd_node *m;
        size_t match_cnt;
        sbuf *ser_out;

        memset(&dom_st, 0, sizeof(dom_st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, httpd_dom_count_visitor, &dom_st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu, files=%lu, ServerRoot=\"%s\"\n",
               (double)stage_us / 1000.0,
               (unsigned long)dom_size(conf->tree),
               (unsigned long)conf->file_count,
               (conf->server_root != NULL) ? sbuf_cstr(conf->server_root) : "");
        printf("DOM traverse tally  : sections=%lu, directives=%lu, includes=%lu, comments=%lu, blanks=%lu\n",
               (unsigned long)dom_st.sections,
               (unsigned long)dom_st.directives,
               (unsigned long)dom_st.includes,
               (unsigned long)dom_st.comments,
               (unsigned long)dom_st.blanks);
        printf("SAX vs DOM integrity: %s (sections=%lu/%lu, directives=%lu/%lu)\n",
               (sax_ctx.sections == dom_st.sections &&
                sax_ctx.directives == dom_st.directives) ? "MATCH" : "DIFF",
               (unsigned long)sax_ctx.sections, (unsigned long)dom_st.sections,
               (unsigned long)sax_ctx.directives, (unsigned long)dom_st.directives);

        /* O(1) case-insensitive hash index queries (Listen & VirtualHost) */
        match_cnt = 0;
        for (m = httpd_find_first(conf, "listen"); m != NULL; m = httpd_next_match(m)) {
            printf("  index[\"listen\"] #%lu -> line %lu: %s\n",
                   (unsigned long)(match_cnt + 1),
                   (unsigned long)m->line_no,
                   httpd_get_arg(m, 0) != NULL ? httpd_get_arg(m, 0) : "");
            match_cnt++;
            if (match_cnt >= 4) {
                break;
            }
        }
        match_cnt = 0;
        for (m = httpd_find_first(conf, "virtualhost"); m != NULL; m = httpd_next_match(m)) {
            printf("  index[\"virtualhost\"] #%lu -> line %lu: <%s %s>\n",
                   (unsigned long)(match_cnt + 1),
                   (unsigned long)m->line_no,
                   m->name != NULL ? sbuf_cstr(m->name) : "",
                   httpd_get_arg(m, 0) != NULL ? httpd_get_arg(m, 0) : "");
            match_cnt++;
            if (match_cnt >= 4) {
                break;
            }
        }

        if (dom_size(conf->tree) <= 55) {
            printf("\nDOM tree diagram (httpd_dump_tree):\n");
            httpd_dump_tree(conf, stdout);
        }

        ser_out = sbuf_init(256);
        if (ser_out != NULL && httpd_to_sbuf(conf, NULL, ser_out, 0) == HTTPD_OK) {
            printf("\nSerialization via httpd_to_sbuf(): %lu bytes\n",
                   (unsigned long)sbuf_len(ser_out));
        }
        sbuf_kill(ser_out);

        httpd_kill(conf);
        conf = NULL;

        if (demo_httpd_mutation() != 0) {
            rc = -1;
        }
    }

    /* ======================================================================
     * PART 3: SAX VS DOM IN-MEMORY THROUGHPUT BENCHMARK
     * ====================================================================== */
    if (rc == 0 && conf_len > 0) {
        size_t iters;
        size_t k;
        size_t sax_sink = 0;
        size_t dom_sink = 0;
        httpd_sax_callbacks bench_cb;
        dg_dt_u64 sax_t0_ms, sax_t0_us, sax_dt_ms, sax_dt_us;
        dg_dt_u64 dom_t0_ms, dom_t0_us, dom_dt_ms, dom_dt_us;
        double sax_ms, dom_ms;
        double total_mb;

        iters = (size_t)(4194304UL / (unsigned long)(conf_len > 0 ? conf_len : 1));
        if (iters < 3) {
            iters = 3;
        } else if (iters > 500) {
            iters = 500;
        }
        total_mb = ((double)conf_len * (double)iters) / (1024.0 * 1024.0);

        printf("=== Part 3: SAX vs DOM Benchmark (%lu iterations x %lu bytes = %.2f MB) ===\n",
               (unsigned long)iters, (unsigned long)conf_len, total_mb);

        memset(&bench_cb, 0, sizeof(bench_cb));
        bench_cb.on_directive     = bench_on_dir;
        bench_cb.on_section_start = bench_on_sec;

        /* Benchmark 1: Streaming SAX */
        sax_t0_ms = dg_dt_tick_count64();
        sax_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            if (httpd_sax_parse_str(conf_buf, conf_len, ".", &bench_cb, &sax_sink,
                                    HTTPD_OPT_NO_INCLUDES, NULL) != HTTPD_OK) {
                rc = -1;
                break;
            }
        }
        sax_dt_ms = dg_dt_tick_count64() - sax_t0_ms;
        sax_dt_us = dg_dt_tick_us64() - sax_t0_us;
        sax_ms = (double)sax_dt_us / 1000.0;

        /* Benchmark 2: DOM build + destroy */
        dom_t0_ms = dg_dt_tick_count64();
        dom_t0_us = dg_dt_tick_us64();
        for (k = 0; rc == 0 && k < iters; k++) {
            httpd_conf *c = httpd_parse_str(conf_buf, conf_len, ".",
                                            HTTPD_OPT_NO_INCLUDES, NULL);
            if (c == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(c->tree);
            httpd_kill(c);
        }
        dom_dt_ms = dg_dt_tick_count64() - dom_t0_ms;
        dom_dt_us = dg_dt_tick_us64() - dom_t0_us;
        dom_ms = (double)dom_dt_us / 1000.0;

        if (rc == 0) {
            printf("  SAX (zero-DOM stream) : %8.3f ms (%lu ms tick) | %7.2f MB/s (events=%lu)\n",
                   sax_ms, (unsigned long)sax_dt_ms,
                   (sax_ms > 0.0) ? (total_mb / (sax_ms / 1000.0)) : 0.0,
                   (unsigned long)sax_sink);
            printf("  DOM (build + destroy) : %8.3f ms (%lu ms tick) | %7.2f MB/s (nodes=%lu)\n",
                   dom_ms, (unsigned long)dom_dt_ms,
                   (dom_ms > 0.0) ? (total_mb / (dom_ms / 1000.0)) : 0.0,
                   (unsigned long)dom_sink);
            if (sax_ms > 0.0) {
                printf("  SAX speedup over DOM  : %.2fx\n", dom_ms / sax_ms);
            }
        }
    }

    free(conf_buf);

    /* Release internal dom & sbuf slab pools cleanly (0 Valgrind leaks) */
    dom_pool_shutdown();
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] httpconf_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return httpconf_test(argc, argv);
}
#endif
