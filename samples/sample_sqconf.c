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
 * @file sample_sqconf.c
 * @brief Beginner tutorial & benchmark for the comment-aware Squid @c squid.conf
 *        SAX and indexed DOM parser.
 *
 * Demonstrates:
 *  - Part 1: Streaming Squid SAX parsing with an explicit @c if / @c else
 *            conditional stack in @c user_ctx, inline comment capture, early
 *            abort (@c SQUID_ERR_ABORTED), and conditional mismatch errors
 *            (@c SQUID_ERR_COND_MISMATCH).
 *  - Part 2: Indexed DOM parsing -- O(1) case-insensitive directive lookups
 *            (@c squid_find_first / @c squid_next_match), multi-line ACL
 *            walkers (@c squid_find_acl / @c squid_next_acl), source provenance
 *            & dirty tracking (@c squid_node_file), comment-preserving edits
 *            (@c squid_set_directive_args / @c squid_set_inline_comment /
 *            @c squid_append_node / @c squid_remove_node), visual dump
 *            (@c squid_dump_tree), and round-trip serialization via
 *            @c squid_to_sbuf().
 *  - Part 3: Head-to-head SAX vs DOM throughput benchmark (ms & MB/s).
 *
 * Usage:
 *   sample_sqconf [path/to/squid.conf]
 *   (Uses a built-in Squid proxy configuration when no file path is provided.)
 */

#include "libdglib.h"
#include "sqconf.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SQ_SAX_MAX_DEPTH  64
#define SQ_SAX_FRAME_MAX  72
#define SQ_SAX_PATH_MAX   512
#define SQ_PREVIEW_LIMIT  24

/* Built-in fallback squid.conf (short C89 literals <= 509 bytes each) */
static const char *g_builtin_squid_lines[] = {
    "# Sample Squid 5 proxy configuration for libdglib\n",
    "http_port 3128 # standard HTTP proxy port\n",
    "workers 2\n",
    "\n",
    "# Access Control Lists (multi-line definitions)\n",
    "acl localnet src 10.0.0.0/8\n",
    "acl localnet src 192.168.0.0/16\n",
    "acl SSL_ports port 443\n",
    "acl Safe_ports port 80 443\n",
    "\n",
    "http_access deny !Safe_ports\n",
    "http_access allow localnet\n",
    "http_access deny all\n",
    "\n",
    "if ${process_number} = 1\n",
    "    cache_dir ufs /var/spool/squid/worker1 1024 16 256\n",
    "else\n",
    "    cache_dir ufs /var/spool/squid/worker2 1024 16 256\n",
    "endif\n",
    "\n",
    "coredump_dir /var/spool/squid\n",
    "include /etc/squid/conf.d/*.conf\n",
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

static char *build_fallback_squid(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(1024);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_squid_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_squid_lines[i]) != 0) {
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
 * PART 1: STREAMING SQUID SAX STATE MACHINE (Conditional if/else Stack)
 * ========================================================================== */

typedef struct sq_sax_ctx {
    char stack[SQ_SAX_MAX_DEPTH][SQ_SAX_FRAME_MAX];
    size_t depth;
    size_t max_depth;

    size_t files_entered;
    size_t directives;
    size_t ifs;
    size_t elses;
    size_t includes;
    size_t comments;
    size_t blanks;
    size_t total_events;

    int print_events;
    size_t preview_limit;
    size_t printed;

    int had_error;
    squid_error last_err;
} sq_sax_ctx;

static void sax_format_scope(const sq_sax_ctx *c, char *out, size_t out_size)
{
    size_t i;
    size_t stored;

    if (c->depth == 0) {
        copy_trunc(out, out_size, "/", 1);
        return;
    }
    out[0] = '\0';
    stored = (c->depth < SQ_SAX_MAX_DEPTH) ? c->depth : SQ_SAX_MAX_DEPTH;
    for (i = 0; i < stored; i++) {
        append_trunc(out, out_size, "/");
        append_trunc(out, out_size, c->stack[i]);
    }
    if (c->depth > SQ_SAX_MAX_DEPTH) {
        append_trunc(out, out_size, "/...");
    }
}

static int sax_on_file_enter(void *user_ctx, const squid_file *file)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;

    (void)file;
    c->files_entered++;
    c->total_events++;
    return 0;
}

static int sax_on_file_exit(void *user_ctx, const squid_file *file)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;

    (void)file;
    c->total_events++;
    return 0;
}

static int sax_on_if_start(void *user_ctx, const squid_file *file, size_t line_no,
                           const sbuf * const *args, size_t argc,
                           const char *inline_comment)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;
    char label[SQ_SAX_FRAME_MAX];
    char scope[SQ_SAX_PATH_MAX];
    size_t i;

    (void)file;
    (void)inline_comment;
    c->ifs++;
    c->total_events++;

    copy_trunc(label, sizeof(label), "if[", 3);
    for (i = 0; i < argc; i++) {
        if (i > 0) {
            append_trunc(label, sizeof(label), " ");
        }
        if (args != NULL && args[i] != NULL) {
            append_trunc(label, sizeof(label), sbuf_cstr(args[i]));
        }
    }
    append_trunc(label, sizeof(label), "]");

    if (c->depth < SQ_SAX_MAX_DEPTH) {
        copy_trunc(c->stack[c->depth], SQ_SAX_FRAME_MAX, label, strlen(label));
    }
    c->depth++;
    if (c->depth > c->max_depth) {
        c->max_depth = c->depth;
    }

    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_scope(c, scope, sizeof(scope));
        printf("  [SAX %2lu] L%-3lu %-36s <if start>\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no, scope);
        c->printed++;
    }
    return 0;
}

static int sax_on_else(void *user_ctx, const squid_file *file, size_t line_no,
                       const char *inline_comment)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;
    char scope[SQ_SAX_PATH_MAX];

    (void)file;
    (void)inline_comment;
    c->elses++;
    c->total_events++;
    if (c->depth > 0 && c->depth <= SQ_SAX_MAX_DEPTH) {
        append_trunc(c->stack[c->depth - 1], SQ_SAX_FRAME_MAX, ":else");
    }
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_scope(c, scope, sizeof(scope));
        printf("  [SAX %2lu] L%-3lu %-36s <else branch>\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no, scope);
        c->printed++;
    }
    return 0;
}

static int sax_on_if_end(void *user_ctx, const squid_file *file, size_t line_no,
                         const char *inline_comment)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    (void)inline_comment;
    c->total_events++;
    if (c->depth > 0) {
        c->depth--;
    }
    return 0;
}

static int sax_on_directive(void *user_ctx, const squid_file *file, size_t line_no,
                            const char *name, const sbuf * const *args, size_t argc,
                            const char *inline_comment)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;
    char scope[SQ_SAX_PATH_MAX];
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
        printf("  [SAX %2lu] L%-3lu %-36s = %s",
               (unsigned long)(c->printed + 1), (unsigned long)line_no, scope, arg_buf);
        if (inline_comment != NULL && inline_comment[0] != '\0') {
            printf("  #%s", inline_comment);
        }
        printf("\n");
        c->printed++;
    }
    return 0;
}

static int sax_on_include(void *user_ctx, const squid_file *file, size_t line_no,
                          const sbuf * const *patterns, size_t pattern_count,
                          const char *inline_comment)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;
    char scope[SQ_SAX_PATH_MAX];

    (void)file;
    (void)inline_comment;
    c->includes++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_scope(c, scope, sizeof(scope));
        printf("  [SAX %2lu] L%-3lu %-36s include \"%s\"\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no, scope,
               (pattern_count > 0 && patterns != NULL && patterns[0] != NULL)
                   ? sbuf_cstr(patterns[0]) : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_comment(void *user_ctx, const squid_file *file, size_t line_no,
                          const char *text)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    (void)text;
    c->comments++;
    c->total_events++;
    return 0;
}

static int sax_on_blank(void *user_ctx, const squid_file *file, size_t line_no)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    c->blanks++;
    c->total_events++;
    return 0;
}

static void sax_on_error(void *user_ctx, const squid_error *err)
{
    sq_sax_ctx *c = (sq_sax_ctx *)user_ctx;

    c->had_error = 1;
    if (err != NULL) {
        c->last_err = *err;
    }
}

/* Early-abort SAX callback stopping as soon as "http_port" is seen */
typedef struct sq_find_ctx {
    char port_arg[64];
    int found;
    size_t directives_seen;
} sq_find_ctx;

static int find_http_port_cb(void *user_ctx, const squid_file *file, size_t line_no,
                             const char *name, const sbuf * const *args, size_t argc,
                             const char *inline_comment)
{
    sq_find_ctx *f = (sq_find_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    (void)inline_comment;
    f->directives_seen++;
    if (name != NULL && strcmp(name, "http_port") == 0) {
        if (argc > 0 && args != NULL && args[0] != NULL) {
            copy_trunc(f->port_arg, sizeof(f->port_arg),
                       sbuf_cstr(args[0]), sbuf_len(args[0]));
        }
        f->found = 1;
        return 1; /* Abort SAX immediately with SQUID_ERR_ABORTED */
    }
    return 0;
}

/* ==========================================================================
 * PART 2: DOM TRAVERSAL & LIVE MUTATION DEMO
 * ========================================================================== */

typedef struct sq_dom_stats {
    size_t total_nodes;
    size_t directives;
    size_t ifs;
    size_t elses;
    size_t includes;
    size_t comments;
    size_t blanks;
} sq_dom_stats;

static int sq_dom_count_visitor(void *node_ptr, void *user_ctx)
{
    const squid_node *n = (const squid_node *)node_ptr;
    sq_dom_stats *st = (sq_dom_stats *)user_ctx;

    st->total_nodes++;
    switch (n->type) {
        case SQUID_ROOT:
        case SQUID_INCLUDED_FILE:
            break;
        case SQUID_DIRECTIVE: st->directives++; break;
        case SQUID_IF:        st->ifs++;        break;
        case SQUID_ELSE:      st->elses++;      break;
        case SQUID_INCLUDE:   st->includes++;   break;
        case SQUID_COMMENT:   st->comments++;   break;
        case SQUID_BLANK:     st->blanks++;     break;
    }
    return 0;
}

/* Dedicated ACL walker + live comment-preserving mutation demo */
static int demo_squid_mutation(void)
{
    char *src;
    size_t len = 0;
    squid_conf *conf;
    squid_error err;
    squid_node *port_node;
    squid_node *acl_node;
    const squid_file *origin;
    const char *new_port[1] = { "8080" };
    const char *vis_arg[1]  = { "proxy.libdglib.local" };
    size_t acl_cnt = 0;
    sbuf *ser;

    src = build_fallback_squid(&len);
    if (src == NULL) {
        return -1;
    }
    conf = squid_parse_str(src, len, ".", SQUID_OPT_NO_INCLUDES, &err);
    free(src);
    if (conf == NULL) {
        fprintf(stderr, "Squid mutation demo parse failed: %s\n", err.msg);
        return -1;
    }

    printf("\nACL walker & live DOM mutation (built-in demo):\n");
    for (acl_node = squid_find_acl(conf, "localnet");
         acl_node != NULL;
         acl_node = squid_next_acl(acl_node)) {
        acl_cnt++;
        printf("  acl \"localnet\" #%lu (line %lu): type=%s value=%s\n",
               (unsigned long)acl_cnt,
               (unsigned long)acl_node->line_no,
               squid_get_arg(acl_node, 1) != NULL ? squid_get_arg(acl_node, 1) : "",
               squid_get_arg(acl_node, 2) != NULL ? squid_get_arg(acl_node, 2) : "");
    }

    port_node = squid_find_first(conf, "HTTP_PORT"); /* case-insensitive O(1) */
    if (port_node != NULL) {
        origin = squid_node_file(conf, port_node);
        printf("  Before edit: http_port %s (dirty=%d, inline=\"%s\")\n",
               squid_get_arg(port_node, 0),
               origin != NULL ? origin->dirty : 0,
               port_node->inline_comment != NULL ? sbuf_cstr(port_node->inline_comment) : "");

        (void)squid_set_directive_args(conf, port_node, new_port, 1);
        (void)squid_set_inline_comment(conf, port_node, " updated via squid_set_directive_args()");
        printf("  After  edit: http_port %s (dirty=%d)\n",
               squid_get_arg(port_node, 0),
               origin != NULL ? origin->dirty : 0);
    }

    (void)squid_append_node(conf, squid_root(conf),
                            squid_new_directive("visible_hostname", vis_arg, 1));
    {
        squid_node *cd = squid_find_first(conf, "coredump_dir");
        if (cd != NULL) {
            (void)squid_remove_node(conf, cd);
        }
        printf("  Removed coredump_dir -> squid_find_first(\"coredump_dir\") = %s\n",
               squid_find_first(conf, "coredump_dir") == NULL ? "NULL (index synced)" : "FOUND");
    }

    ser = sbuf_init(512);
    if (ser != NULL && squid_to_sbuf(conf, NULL, ser, 0) == SQUID_OK) {
        printf("  Round-trip squid_to_sbuf() after edits: %lu bytes\n",
               (unsigned long)sbuf_len(ser));
    }
    sbuf_kill(ser);

    /* Synthetic DOM unclosed if-block error test */
    {
        const char *bad_dom = "if ${process_number} = 1\n  http_port 3128\n";
        squid_conf *fail_c;
        memset(&err, 0, sizeof(err));
        fail_c = squid_parse_str(bad_dom, strlen(bad_dom), ".", SQUID_OPT_NO_INCLUDES, &err);
        printf("[Synthetic test] DOM bad config  : conf=%s, code=%d (UNCLOSED=%d) at line %lu -> \"%s\"\n\n",
               fail_c == NULL ? "NULL" : "NON-NULL",
               err.code, SQUID_ERR_UNCLOSED, (unsigned long)err.line, err.msg);
        if (fail_c != NULL) {
            squid_kill(fail_c);
        }
    }

    squid_kill(conf);
    return 0;
}

/* Minimal zero-overhead SAX callbacks for pure throughput benchmarking */
static int bench_on_dir(void *ctx, const squid_file *f, size_t line,
                        const char *name, const sbuf * const *args, size_t argc,
                        const char *ic)
{
    (void)f;
    (void)line;
    (void)name;
    (void)args;
    (void)argc;
    (void)ic;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_if(void *ctx, const squid_file *f, size_t line,
                       const sbuf * const *args, size_t argc, const char *ic)
{
    (void)f;
    (void)line;
    (void)args;
    (void)argc;
    (void)ic;
    (*(size_t *)ctx)++;
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int sqconf_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    int parse_opts = SQUID_OPT_INCLUDE_SUBTREE;
    char *conf_buf = NULL;
    size_t conf_len = 0;

    squid_sax_callbacks sax_cb;
    sq_sax_ctx sax_ctx;
    squid_error serr;
    int sax_rc;
    squid_conf *conf = NULL;
    sq_dom_stats dom_st;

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
            fprintf(stderr, "Error: cannot read squid.conf file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)conf_len);
    } else {
        conf_buf = build_fallback_squid(&conf_len);
        if (conf_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback squid.conf.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        parse_opts = SQUID_OPT_NO_INCLUDES;
        printf("Input source: built-in sample squid.conf (%lu bytes; pass a squid.conf file as argv[1] to parse yours)\n\n",
               (unsigned long)conf_len);
    }

    /* ======================================================================
     * PART 1: STREAMING SQUID SAX PARSER
     * ====================================================================== */
    printf("=== Part 1: Streaming Squid SAX Parser (Zero-DOM if/else Stack) ===\n");
    memset(&sax_cb, 0, sizeof(sax_cb));
    sax_cb.on_file_enter = sax_on_file_enter;
    sax_cb.on_file_exit  = sax_on_file_exit;
    sax_cb.on_if_start   = sax_on_if_start;
    sax_cb.on_else       = sax_on_else;
    sax_cb.on_if_end     = sax_on_if_end;
    sax_cb.on_directive  = sax_on_directive;
    sax_cb.on_include    = sax_on_include;
    sax_cb.on_comment    = sax_on_comment;
    sax_cb.on_blank      = sax_on_blank;
    sax_cb.on_error      = sax_on_error;

    memset(&sax_ctx, 0, sizeof(sax_ctx));
    sax_ctx.print_events  = 1;
    sax_ctx.preview_limit = SQ_PREVIEW_LIMIT;
    memset(&serr, 0, sizeof(serr));

    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        sax_rc = squid_sax_parse_file(input_file, NULL, &sax_cb, &sax_ctx, parse_opts, &serr);
        if (sax_rc == SQUID_ERR_INCLUDE_MISSING) {
            printf("  (Note: external include target not present locally; retrying with SQUID_OPT_NO_INCLUDES)\n");
            parse_opts = SQUID_OPT_NO_INCLUDES;
            memset(&sax_ctx, 0, sizeof(sax_ctx));
            sax_ctx.print_events  = 1;
            sax_ctx.preview_limit = SQ_PREVIEW_LIMIT;
            memset(&serr, 0, sizeof(serr));
            stage_us = dg_dt_tick_us64();
            sax_rc = squid_sax_parse_file(input_file, NULL, &sax_cb, &sax_ctx, parse_opts, &serr);
        }
    } else {
        sax_rc = squid_sax_parse_str(conf_buf, conf_len, ".", &sax_cb, &sax_ctx, parse_opts, &serr);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (sax_rc != SQUID_OK) {
        fprintf(stderr, "Squid SAX parse failed (code=%d) at %s:%lu: %s\n",
                sax_rc, serr.file, (unsigned long)serr.line, serr.msg);
        rc = -1;
    } else {
        size_t total_printable = sax_ctx.directives + sax_ctx.ifs + sax_ctx.elses + sax_ctx.includes;
        if (total_printable > sax_ctx.preview_limit) {
            printf("  ... (%lu more directives omitted from preview)\n",
                   (unsigned long)(total_printable - sax_ctx.preview_limit));
        }
        printf("SAX summary (%.3f ms): events=%lu, files=%lu, max_depth=%lu\n",
               (double)stage_us / 1000.0,
               (unsigned long)sax_ctx.total_events,
               (unsigned long)sax_ctx.files_entered,
               (unsigned long)sax_ctx.max_depth);
        printf("  directives=%lu, if=%lu, else=%lu, includes=%lu, comments=%lu, blanks=%lu\n",
               (unsigned long)sax_ctx.directives,
               (unsigned long)sax_ctx.ifs,
               (unsigned long)sax_ctx.elses,
               (unsigned long)sax_ctx.includes,
               (unsigned long)sax_ctx.comments,
               (unsigned long)sax_ctx.blanks);
    }

    /* Demonstrate SAX early-abort & conditional-mismatch diagnostics */
    if (rc == 0) {
        const char *abort_cfg = "workers 2\nhttp_port 3129\ncoredump_dir /tmp\n";
        const char *bad_cfg   = "http_port 3128\nendif\n";
        squid_sax_callbacks find_cb;
        sq_find_ctx find_ctx;
        sq_sax_ctx err_ctx;
        int abort_rc;
        int err_rc;

        memset(&find_cb, 0, sizeof(find_cb));
        find_cb.on_directive = find_http_port_cb;
        memset(&find_ctx, 0, sizeof(find_ctx));
        abort_rc = squid_sax_parse_str(abort_cfg, strlen(abort_cfg), ".",
                                       &find_cb, &find_ctx, SQUID_OPT_NO_INCLUDES, NULL);
        printf("[Synthetic test] SAX early-abort : rc=%d (SQUID_ERR_ABORTED=%d), http_port=\"%s\" after %lu directives\n",
               abort_rc, SQUID_ERR_ABORTED, find_ctx.port_arg,
               (unsigned long)find_ctx.directives_seen);

        memset(&err_ctx, 0, sizeof(err_ctx));
        memset(&serr, 0, sizeof(serr));
        err_rc = squid_sax_parse_str(bad_cfg, strlen(bad_cfg), ".",
                                     &sax_cb, &err_ctx, SQUID_OPT_NO_INCLUDES, &serr);
        printf("[Synthetic test] SAX bad endif   : rc=%d (COND_MISMATCH=%d) at line %lu -> \"%s\"\n\n",
               err_rc, SQUID_ERR_COND_MISMATCH, (unsigned long)serr.line, serr.msg);
    }

    /* ======================================================================
     * PART 2: INDEXED DOM PARSER, ACL WALKERS & LIVE MUTATION
     * ====================================================================== */
    if (rc == 0) {
        printf("=== Part 2: Indexed Squid DOM Parser (dom_tree + htab) ===\n");
        memset(&serr, 0, sizeof(serr));
        stage_us = dg_dt_tick_us64();
        if (input_file != NULL) {
            conf = squid_parse_file(input_file, NULL, parse_opts, &serr);
        } else {
            conf = squid_parse_str(conf_buf, conf_len, ".", parse_opts, &serr);
        }
        stage_us = dg_dt_tick_us64() - stage_us;

        if (conf == NULL) {
            fprintf(stderr, "Squid DOM parse failed (code=%d) at %s:%lu: %s\n",
                    serr.code, serr.file, (unsigned long)serr.line, serr.msg);
            rc = -1;
        }
    }

    if (rc == 0 && conf != NULL) {
        squid_node *root = squid_root(conf);
        squid_node *m;
        size_t match_cnt;
        sbuf *ser_out;

        memset(&dom_st, 0, sizeof(dom_st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, sq_dom_count_visitor, &dom_st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu, files=%lu\n",
               (double)stage_us / 1000.0,
               (unsigned long)dom_size(conf->tree),
               (unsigned long)conf->file_count);
        printf("DOM traverse tally  : directives=%lu, if=%lu, else=%lu, includes=%lu, comments=%lu, blanks=%lu\n",
               (unsigned long)dom_st.directives,
               (unsigned long)dom_st.ifs,
               (unsigned long)dom_st.elses,
               (unsigned long)dom_st.includes,
               (unsigned long)dom_st.comments,
               (unsigned long)dom_st.blanks);
        printf("SAX vs DOM integrity: %s (directives=%lu/%lu, if=%lu/%lu)\n",
               (sax_ctx.directives == dom_st.directives &&
                sax_ctx.ifs == dom_st.ifs) ? "MATCH" : "DIFF",
               (unsigned long)sax_ctx.directives, (unsigned long)dom_st.directives,
               (unsigned long)sax_ctx.ifs, (unsigned long)dom_st.ifs);

        match_cnt = 0;
        for (m = squid_find_first(conf, "http_access"); m != NULL; m = squid_next_match(m)) {
            printf("  index[\"http_access\"] #%lu -> line %lu: %s %s\n",
                   (unsigned long)(match_cnt + 1),
                   (unsigned long)m->line_no,
                   squid_get_arg(m, 0) != NULL ? squid_get_arg(m, 0) : "",
                   squid_get_arg(m, 1) != NULL ? squid_get_arg(m, 1) : "");
            match_cnt++;
            if (match_cnt >= 4) {
                break;
            }
        }

        if (dom_size(conf->tree) <= 55) {
            printf("\nDOM tree diagram (squid_dump_tree):\n");
            squid_dump_tree(conf, stdout);
        }

        ser_out = sbuf_init(256);
        if (ser_out != NULL && squid_to_sbuf(conf, NULL, ser_out, 0) == SQUID_OK) {
            printf("\nSerialization via squid_to_sbuf(): %lu bytes\n",
                   (unsigned long)sbuf_len(ser_out));
        }
        sbuf_kill(ser_out);

        squid_kill(conf);
        conf = NULL;

        if (demo_squid_mutation() != 0) {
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
        squid_sax_callbacks bench_cb;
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
        bench_cb.on_directive = bench_on_dir;
        bench_cb.on_if_start  = bench_on_if;

        /* Benchmark 1: Streaming SAX */
        sax_t0_ms = dg_dt_tick_count64();
        sax_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            if (squid_sax_parse_str(conf_buf, conf_len, ".", &bench_cb, &sax_sink,
                                    SQUID_OPT_NO_INCLUDES, NULL) != SQUID_OK) {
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
            squid_conf *c = squid_parse_str(conf_buf, conf_len, ".",
                                            SQUID_OPT_NO_INCLUDES, NULL);
            if (c == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(c->tree);
            squid_kill(c);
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
    printf("\n[Benchmark] sqconf_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return sqconf_test(argc, argv);
}
#endif
