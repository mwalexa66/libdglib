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
 * @file sample_smbconf.c
 * @brief Beginner tutorial & benchmark for the comment-aware Samba @c smb.conf
 *        SAX and DOM parser.
 *
 * Demonstrates:
 *  - Part 1: Streaming Samba SAX parsing across files, sections, parameters,
 *            `include =` directives (including `%` runtime macros), `#` and
 *            `;` comments, backslash line continuations, plus early abort
 *            (@c SMB_ERR_ABORTED) and syntax error diagnostics.
 *  - Part 2: Indexed DOM parsing -- O(1) case-insensitive section lookup,
 *            Samba canonical parameter lookup (ignoring case & extra spaces),
 *            octal mask parsing (`0644`), `copy =` share inheritance and
 *            `[global]` fallback via @c smb_get_str_effective(), dirty-tracked
 *            comment-preserving edits (@c smb_set_str / @c smb_set_bool /
 *            @c smb_set_octal / @c smb_add_comment /
 *            @c smb_insert_comment_before / @c smb_delete_section), and
 *            comment-preserving serialization via @c smb_to_sbuf().
 *  - Part 3: Head-to-head SAX vs DOM throughput benchmark (ms & MB/s).
 *
 * Usage:
 *   sample_smbconf [path/to/smb.conf]
 *   (Uses a built-in Samba smb.conf when no file path is provided.)
 */

#include "libdglib.h"
#include "smbconf.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMB_PREVIEW_LIMIT 24

/* Built-in fallback smb.conf (short C89 literals <= 509 bytes each) */
static const char *g_builtin_smb_lines[] = {
    "# Sample Samba 4 smb.conf for libdglib\n",
    "; Both '#' and ';' standalone comments are preserved verbatim on save!\n",
    "\n",
    "[global]\n",
    "\tworkgroup = WORKGROUP\n",
    "\tserver string = Samba File Server #1; Main Node\n",
    "\tserver role = standalone server\n",
    "\tlog file = /var/log/samba/log.%m\n",
    "\tmax log size = 1000\n",
    "\tvalid users = @staff, \\\n",
    "\t              @admins\n",
    "\tinclude = /etc/samba/smb.conf.%m\n",
    "\n",
    "# Reusable template share\n",
    "[template_share]\n",
    "\tbrowseable = yes\n",
    "\tread only = no\n",
    "\tcreate mask = 0644\n",
    "\tdirectory mask = 0755\n",
    "\n",
    "; Engineering share inherits masks & flags via copy = template_share\n",
    "[engineering]\n",
    "\tcopy = template_share\n",
    "\tcomment = Engineering Docs #2\n",
    "\tpath = /srv/samba/engineering\n",
    "\n",
    "[legacy_tmp]\n",
    "\tpath = /tmp/old_share\n",
    "\tguest ok = yes\n",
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

static char *build_fallback_smb(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(1024);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_smb_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_smb_lines[i]) != 0) {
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
 * PART 1: STREAMING SAMBA SAX CALLBACKS
 * ========================================================================== */

typedef struct smb_sax_ctx {
    size_t files_entered;
    size_t sections;
    size_t params;
    size_t includes;
    size_t hash_comments;
    size_t semi_comments;
    size_t blanks;
    size_t total_events;

    int print_events;
    size_t preview_limit;
    size_t printed;

    int had_error;
    smb_error last_err;
} smb_sax_ctx;

static int sax_on_file_enter(void *user_ctx, const smb_file *file)
{
    smb_sax_ctx *c = (smb_sax_ctx *)user_ctx;

    (void)file;
    c->files_entered++;
    c->total_events++;
    return 0;
}

static int sax_on_file_exit(void *user_ctx, const smb_file *file)
{
    smb_sax_ctx *c = (smb_sax_ctx *)user_ctx;

    (void)file;
    c->total_events++;
    return 0;
}

static int sax_on_section(void *user_ctx, const smb_file *file, size_t line_no,
                          const char *name)
{
    smb_sax_ctx *c = (smb_sax_ctx *)user_ctx;

    (void)file;
    c->sections++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        printf("  [SAX %2lu] L%-3lu [%s]\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no,
               name != NULL ? name : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_param(void *user_ctx, const smb_file *file, size_t line_no,
                        const char *section, const char *key, const char *value)
{
    smb_sax_ctx *c = (smb_sax_ctx *)user_ctx;
    char vprev[48];

    (void)file;
    c->params++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        copy_trunc(vprev, sizeof(vprev), value, value != NULL ? strlen(value) : 0);
        printf("  [SAX %2lu] L%-3lu [%s] %s = \"%s\"%s\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no,
               (section != NULL && section[0] != '\0') ? section : "<root>",
               key != NULL ? key : "",
               vprev, (value != NULL && strlen(value) >= sizeof(vprev)) ? "..." : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_include(void *user_ctx, const smb_file *file, size_t line_no,
                          const char *section, const char *path, int has_macro)
{
    smb_sax_ctx *c = (smb_sax_ctx *)user_ctx;

    (void)file;
    c->includes++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        printf("  [SAX %2lu] L%-3lu [%s] include = \"%s\"%s\n",
               (unsigned long)(c->printed + 1), (unsigned long)line_no,
               (section != NULL && section[0] != '\0') ? section : "<root>",
               path != NULL ? path : "",
               has_macro ? " [Samba %macro]" : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_comment(void *user_ctx, const smb_file *file, size_t line_no,
                          const char *text, char comment_char)
{
    smb_sax_ctx *c = (smb_sax_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    (void)text;
    if (comment_char == ';') {
        c->semi_comments++;
    } else {
        c->hash_comments++;
    }
    c->total_events++;
    return 0;
}

static int sax_on_blank(void *user_ctx, const smb_file *file, size_t line_no)
{
    smb_sax_ctx *c = (smb_sax_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    c->blanks++;
    c->total_events++;
    return 0;
}

static void sax_on_error(void *user_ctx, const smb_error *err)
{
    smb_sax_ctx *c = (smb_sax_ctx *)user_ctx;

    c->had_error = 1;
    if (err != NULL) {
        c->last_err = *err;
    }
}

/* Early-abort SAX callback stopping as soon as "workgroup" is read */
typedef struct smb_find_ctx {
    char workgroup[64];
    int found;
    size_t params_seen;
} smb_find_ctx;

static int find_workgroup_cb(void *user_ctx, const smb_file *file, size_t line_no,
                             const char *section, const char *key, const char *value)
{
    smb_find_ctx *f = (smb_find_ctx *)user_ctx;

    (void)file;
    (void)line_no;
    (void)section;
    f->params_seen++;
    if (key != NULL && strcmp(key, "workgroup") == 0) {
        copy_trunc(f->workgroup, sizeof(f->workgroup), value, value != NULL ? strlen(value) : 0);
        f->found = 1;
        return 1; /* Abort SAX immediately with SMB_ERR_ABORTED */
    }
    return 0;
}

/* ==========================================================================
 * PART 2: DOM TRAVERSAL & COMMENT-PRESERVING MUTATION DEMO
 * ========================================================================== */

typedef struct smb_dom_stats {
    size_t total_nodes;
    size_t sections;
    size_t params;
    size_t includes;
    size_t comments;
    size_t blanks;
} smb_dom_stats;

static int smb_dom_count_visitor(void *node_ptr, void *user_ctx)
{
    const smb_node *n = (const smb_node *)node_ptr;
    smb_dom_stats *st = (smb_dom_stats *)user_ctx;

    st->total_nodes++;
    switch (n->type) {
        case SMB_ROOT:
        case SMB_INCLUDED_FILE:
            break;
        case SMB_SECTION:  st->sections++; break;
        case SMB_PARAM:    st->params++;   break;
        case SMB_INCLUDE:  st->includes++; break;
        case SMB_COMMENT:  st->comments++; break;
        case SMB_BLANK:    st->blanks++;   break;
    }
    return 0;
}

/* Demonstrate Samba canonical keys, copy= inheritance & comment-preserving save */
static int demo_smb_inheritance_and_mutation(void)
{
    char *src;
    size_t len = 0;
    smb_conf *conf;
    smb_error err;
    smb_node *eng_sec;
    const smb_file *f0;
    sbuf *ser;
    int del_rc;

    src = build_fallback_smb(&len);
    if (src == NULL) {
        return -1;
    }
    conf = smb_parse_str(src, len, ".", SMB_OPT_NO_INCLUDES, &err);
    free(src);
    if (conf == NULL) {
        fprintf(stderr, "Samba mutation demo parse failed: %s\n", err.msg);
        return -1;
    }

    printf("\nSamba semantics & inheritance demo (built-in config):\n");
    printf("  Canonical key (\"  READ   ONLY \")     = %d (no->0)\n",
           smb_get_bool(conf, "TEMPLATE_SHARE", "  READ   ONLY ", -1));
    printf("  Octal mask (template_share/create)    = 0%lo (%ld dec)\n",
           (unsigned long)smb_get_int(conf, "template_share", "create mask", 0),
           smb_get_int(conf, "template_share", "create mask", 0));
    printf("  Joined continuation (valid users)     = \"%s\"\n",
           smb_get_str(conf, "global", "valid users", ""));
    printf("  Hash/semi kept in value (server str)  = \"%s\"\n",
           smb_get_str(conf, "global", "server string", ""));
    printf("  copy= inheritance (eng/create mask)   = \"%s\" (from template_share)\n",
           smb_get_str_effective(conf, "engineering", "create mask", "none"));
    printf("  [global] fallback (eng/workgroup)     = \"%s\" (from [global])\n",
           smb_get_str_effective(conf, "engineering", "workgroup", "none"));

    /* Comment-preserving edits + dirty tracking */
    f0 = smb_node_file(conf, smb_root(conf));
    printf("\nComment-preserving mutations (file#0 dirty before=%d):\n",
           f0 != NULL ? f0->dirty : 0);

    (void)smb_set_str(conf, "global", "workgroup", "THAILAND_CORP");
    (void)smb_set_octal(conf, "engineering", "create mask", 0660UL);
    (void)smb_set_bool(conf, "engineering", "read only", 0);
    (void)smb_add_comment(conf, "engineering", "Group-writable share updated by libdglib", '#');

    eng_sec = smb_find_section(conf, "engineering");
    if (eng_sec != NULL) {
        (void)smb_insert_comment_before(conf, eng_sec,
                                        "Inserted right before [engineering]", ';');
    }

    del_rc = smb_delete_section(conf, "legacy_tmp");
    printf("  Updated workgroup, set engineering mask=0660, deleted [legacy_tmp] (rc=%d, dirty=%d)\n",
           del_rc, f0 != NULL ? f0->dirty : 0);

    ser = sbuf_init(1024);
    if (ser != NULL && smb_to_sbuf(conf, NULL, ser, 0) == SMB_OK) {
        printf("\nSaved smb.conf with ALL '#' & ';' comments retained (%lu bytes):\n",
               (unsigned long)sbuf_len(ser));
        printf("----------------------------------------\n%s----------------------------------------\n",
               sbuf_cstr(ser));
    }
    sbuf_kill(ser);

    /* Synthetic malformed smb.conf error test */
    {
        const char *bad_smb = "[global]\n  workgroup = OK\n[unterminated_section\n";
        smb_conf *fail_c;
        memset(&err, 0, sizeof(err));
        fail_c = smb_parse_str(bad_smb, strlen(bad_smb), ".", SMB_OPT_NO_INCLUDES, &err);
        printf("[Synthetic test] DOM bad smb.conf : conf=%s, code=%d (SYNTAX=%d) at line %lu -> \"%s\"\n\n",
               fail_c == NULL ? "NULL" : "NON-NULL",
               err.code, SMB_ERR_SYNTAX, (unsigned long)err.line, err.msg);
        if (fail_c != NULL) {
            smb_kill(fail_c);
        }
    }

    smb_kill(conf);
    return 0;
}

/* Minimal zero-overhead SAX callbacks for pure throughput benchmarking */
static int bench_on_sec(void *ctx, const smb_file *f, size_t line, const char *name)
{
    (void)f;
    (void)line;
    (void)name;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_param(void *ctx, const smb_file *f, size_t line,
                          const char *sec, const char *k, const char *v)
{
    (void)f;
    (void)line;
    (void)sec;
    (void)k;
    (void)v;
    (*(size_t *)ctx)++;
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int smbconf_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    int parse_opts = SMB_OPT_INCLUDE_SUBTREE;
    char *conf_buf = NULL;
    size_t conf_len = 0;

    smb_sax_callbacks sax_cb;
    smb_sax_ctx sax_ctx;
    smb_error serr;
    int sax_rc;
    smb_conf *conf = NULL;
    smb_dom_stats dom_st;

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
            fprintf(stderr, "Error: cannot read smb.conf file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)conf_len);
    } else {
        conf_buf = build_fallback_smb(&conf_len);
        if (conf_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback smb.conf.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        parse_opts = SMB_OPT_NO_INCLUDES;
        printf("Input source: built-in sample smb.conf (%lu bytes; pass an smb.conf file as argv[1] to parse yours)\n\n",
               (unsigned long)conf_len);
    }

    /* ======================================================================
     * PART 1: STREAMING SAMBA SAX PARSER
     * ====================================================================== */
    printf("=== Part 1: Streaming Samba SAX Parser (Zero-DOM) ===\n");
    memset(&sax_cb, 0, sizeof(sax_cb));
    sax_cb.on_file_enter = sax_on_file_enter;
    sax_cb.on_file_exit  = sax_on_file_exit;
    sax_cb.on_section    = sax_on_section;
    sax_cb.on_param      = sax_on_param;
    sax_cb.on_include    = sax_on_include;
    sax_cb.on_comment    = sax_on_comment;
    sax_cb.on_blank      = sax_on_blank;
    sax_cb.on_error      = sax_on_error;

    memset(&sax_ctx, 0, sizeof(sax_ctx));
    sax_ctx.print_events  = 1;
    sax_ctx.preview_limit = SMB_PREVIEW_LIMIT;
    memset(&serr, 0, sizeof(serr));

    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        sax_rc = smb_sax_parse_file(input_file, NULL, &sax_cb, &sax_ctx, parse_opts, &serr);
    } else {
        sax_rc = smb_sax_parse_str(conf_buf, conf_len, ".", &sax_cb, &sax_ctx, parse_opts, &serr);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (sax_rc != SMB_OK) {
        fprintf(stderr, "Samba SAX parse failed (code=%d) at %s:%lu: %s\n",
                sax_rc, serr.file, (unsigned long)serr.line, serr.msg);
        rc = -1;
    } else {
        size_t total_printable = sax_ctx.sections + sax_ctx.params + sax_ctx.includes;
        if (total_printable > sax_ctx.preview_limit) {
            printf("  ... (%lu more entries omitted from preview)\n",
                   (unsigned long)(total_printable - sax_ctx.preview_limit));
        }
        printf("SAX summary (%.3f ms): events=%lu, files=%lu\n",
               (double)stage_us / 1000.0,
               (unsigned long)sax_ctx.total_events,
               (unsigned long)sax_ctx.files_entered);
        printf("  sections=%lu, params=%lu, includes=%lu, comments=%lu ('#'=%lu, ';'=%lu), blanks=%lu\n",
               (unsigned long)sax_ctx.sections,
               (unsigned long)sax_ctx.params,
               (unsigned long)sax_ctx.includes,
               (unsigned long)(sax_ctx.hash_comments + sax_ctx.semi_comments),
               (unsigned long)sax_ctx.hash_comments,
               (unsigned long)sax_ctx.semi_comments,
               (unsigned long)sax_ctx.blanks);
    }

    /* Demonstrate SAX early-abort & syntax error diagnostics */
    if (rc == 0) {
        const char *abort_cfg = "[global]\n  server role = standalone\n  workgroup = EARLY_WG\n  max log size = 50\n";
        const char *bad_cfg   = "[global]\n  missing_equals_sign\n";
        smb_sax_callbacks find_cb;
        smb_find_ctx find_ctx;
        smb_sax_ctx err_ctx;
        int abort_rc;
        int err_rc;

        memset(&find_cb, 0, sizeof(find_cb));
        find_cb.on_param = find_workgroup_cb;
        memset(&find_ctx, 0, sizeof(find_ctx));
        abort_rc = smb_sax_parse_str(abort_cfg, strlen(abort_cfg), ".",
                                     &find_cb, &find_ctx, SMB_OPT_NO_INCLUDES, NULL);
        printf("[Synthetic test] SAX early-abort  : rc=%d (SMB_ERR_ABORTED=%d), workgroup=\"%s\" after %lu params\n",
               abort_rc, SMB_ERR_ABORTED, find_ctx.workgroup,
               (unsigned long)find_ctx.params_seen);

        memset(&err_ctx, 0, sizeof(err_ctx));
        memset(&serr, 0, sizeof(serr));
        err_rc = smb_sax_parse_str(bad_cfg, strlen(bad_cfg), ".",
                                   &sax_cb, &err_ctx, SMB_OPT_NO_INCLUDES, &serr);
        printf("[Synthetic test] SAX bad syntax   : rc=%d (SYNTAX=%d) at line %lu -> \"%s\"\n\n",
               err_rc, SMB_ERR_SYNTAX, (unsigned long)serr.line, serr.msg);
    }

    /* ======================================================================
     * PART 2: INDEXED DOM PARSER, COMMENT PRESERVATION & INHERITANCE
     * ====================================================================== */
    if (rc == 0) {
        printf("=== Part 2: Indexed Samba DOM Parser (dom_tree + htab) ===\n");
        memset(&serr, 0, sizeof(serr));
        stage_us = dg_dt_tick_us64();
        if (input_file != NULL) {
            conf = smb_parse_file(input_file, NULL, parse_opts, &serr);
        } else {
            conf = smb_parse_str(conf_buf, conf_len, ".", parse_opts, &serr);
        }
        stage_us = dg_dt_tick_us64() - stage_us;

        if (conf == NULL) {
            fprintf(stderr, "Samba DOM parse failed (code=%d) at %s:%lu: %s\n",
                    serr.code, serr.file, (unsigned long)serr.line, serr.msg);
            rc = -1;
        }
    }

    if (rc == 0 && conf != NULL) {
        smb_node *root = smb_root(conf);
        sbuf *ser_out;

        memset(&dom_st, 0, sizeof(dom_st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, smb_dom_count_visitor, &dom_st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu, files=%lu\n",
               (double)stage_us / 1000.0,
               (unsigned long)dom_size(conf->tree),
               (unsigned long)conf->file_count);
        printf("DOM traverse tally  : sections=%lu, params=%lu, includes=%lu, comments=%lu, blanks=%lu\n",
               (unsigned long)dom_st.sections,
               (unsigned long)dom_st.params,
               (unsigned long)dom_st.includes,
               (unsigned long)dom_st.comments,
               (unsigned long)dom_st.blanks);
        printf("SAX vs DOM integrity: %s (sections=%lu/%lu, params=%lu/%lu, comments=%lu/%lu)\n",
               (sax_ctx.sections == dom_st.sections &&
                sax_ctx.params == dom_st.params &&
                (sax_ctx.hash_comments + sax_ctx.semi_comments) == dom_st.comments)
                   ? "MATCH" : "DIFF",
               (unsigned long)sax_ctx.sections, (unsigned long)dom_st.sections,
               (unsigned long)sax_ctx.params, (unsigned long)dom_st.params,
               (unsigned long)(sax_ctx.hash_comments + sax_ctx.semi_comments),
               (unsigned long)dom_st.comments);

        if (dom_size(conf->tree) <= 55) {
            printf("\nDOM tree diagram (smb_dump_tree):\n");
            smb_dump_tree(conf, stdout);
        }

        ser_out = sbuf_init(256);
        if (ser_out != NULL && smb_to_sbuf(conf, NULL, ser_out, 0) == SMB_OK) {
            printf("\nSerialization via smb_to_sbuf(): %lu bytes\n",
                   (unsigned long)sbuf_len(ser_out));
        }
        sbuf_kill(ser_out);

        smb_kill(conf);
        conf = NULL;

        if (demo_smb_inheritance_and_mutation() != 0) {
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
        smb_sax_callbacks bench_cb;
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
        bench_cb.on_section = bench_on_sec;
        bench_cb.on_param   = bench_on_param;

        /* Benchmark 1: Streaming SAX */
        sax_t0_ms = dg_dt_tick_count64();
        sax_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            if (smb_sax_parse_str(conf_buf, conf_len, ".", &bench_cb, &sax_sink,
                                  SMB_OPT_NO_INCLUDES, NULL) != SMB_OK) {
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
            smb_conf *c = smb_parse_str(conf_buf, conf_len, ".",
                                        SMB_OPT_NO_INCLUDES, NULL);
            if (c == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(c->tree);
            smb_kill(c);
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
    printf("\n[Benchmark] smbconf_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return smbconf_test(argc, argv);
}
#endif
