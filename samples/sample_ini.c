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
 * @file sample_ini.c
 * @brief Beginner tutorial & benchmark for the comment-aware DOM INI parser.
 *
 * Demonstrates:
 *  - Part 1: Parsing an INI file (or built-in fallback) into a @c dom_tree,
 *            traversing sections/entries/comments/blanks via @c dom_traverse()
 *            with @c user_ctx, visual tree dump via @c ini_dump_tree(), and
 *            LF vs CRLF serialization via @c ini_to_sbuf().
 *  - Part 2: Case-insensitive typed getters & comment-preserving setters
 *            (str, int/hex, double, bool), standalone & inline comment editing,
 *            Hex & MIME Base64 binary codecs (with 2-pass size query + @c sbuf
 *            helpers), key/section deletion, and syntax error diagnostics.
 *  - Part 3: Parse+destroy and serialization throughput benchmarks (ms & MB/s).
 *
 * Usage:
 *   sample_ini [path/to/config.ini]
 *   (Uses a built-in sample INI document when no file path is provided.)
 */

#include "libdglib.h"
#include "ini.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INI_SECTION_PREVIEW 10
#define INI_ENTRY_PREVIEW    6

/* Built-in fallback INI (short C89 literals <= 509 bytes each) */
static const char *g_builtin_ini_lines[] = {
    "; Global application metadata (pre-section scope)\n",
    "app_name = libdglib-demo ; inline semicolon comment\n",
    "schema_ver = 3\n",
    "\n",
    "[Server] # network listener settings\n",
    "host = 127.0.0.1\n",
    "port = 8080 ; TCP listen port\n",
    "flags = 0x1A4 # hex integer literal\n",
    "timeout_sec = 12.5\n",
    "tls_enabled = yes\n",
    "\n",
    "[Database]\n",
    "# Connection pool configuration\n",
    "driver = sqlite3\n",
    "max_conns = 16\n",
    "readonly = off\n",
    "\n",
    "[Obsolete]\n",
    "remove_me = legacy\n",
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

/* Load an entire file into a malloc'd buffer for benchmarking */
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

static char *build_fallback_ini(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(512);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_ini_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_ini_lines[i]) != 0) {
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

/* --------------------------------------------------------------------------
 * DOM Traversal Stats Collector (via user_ctx)
 * -------------------------------------------------------------------------- */

typedef struct ini_stats_ctx {
    size_t total_nodes;
    size_t sections;
    size_t entries;
    size_t comments;
    size_t blanks;
    size_t inline_comments;
} ini_stats_ctx;

static int ini_stats_visitor(void *node_ptr, void *user_ctx)
{
    const ini_node *n = (const ini_node *)node_ptr;
    ini_stats_ctx *st = (ini_stats_ctx *)user_ctx;

    st->total_nodes++;
    switch (n->type) {
        case INI_ROOT:
            break;
        case INI_SECTION:
            st->sections++;
            break;
        case INI_ENTRY:
            st->entries++;
            break;
        case INI_COMMENT:
            st->comments++;
            break;
        case INI_BLANK:
            st->blanks++;
            break;
    }
    if (n->inline_comment != NULL && sbuf_len(n->inline_comment) > 0) {
        st->inline_comments++;
    }
    return 0;
}

static void preview_ini_entries(const ini_node *container, const char *label)
{
    dom_iter it;
    ini_node *child;
    size_t shown = 0;
    size_t total_entries = 0;

    dom_iter_children(&it, container);
    while ((child = (ini_node *)dom_iter_next(&it)) != NULL) {
        if (child->type == INI_ENTRY) {
            total_entries++;
        }
    }
    if (total_entries == 0) {
        return;
    }

    printf("  [%s] (%lu entries):\n", label, (unsigned long)total_entries);
    dom_iter_children(&it, container);
    while ((child = (ini_node *)dom_iter_next(&it)) != NULL &&
           shown < INI_ENTRY_PREVIEW) {
        if (child->type == INI_ENTRY) {
            char val_preview[52];
            const char *k = (child->name != NULL) ? sbuf_cstr(child->name) : "";
            const char *v = (child->value != NULL) ? sbuf_cstr(child->value) : "";
            copy_trunc(val_preview, sizeof(val_preview), v, strlen(v));
            printf("    %s = %s%s", k, val_preview,
                   (strlen(v) >= sizeof(val_preview)) ? "..." : "");
            if (child->inline_comment != NULL && sbuf_len(child->inline_comment) > 0) {
                printf("  %c%s", child->comment_char ? child->comment_char : ';',
                       sbuf_cstr(child->inline_comment));
            }
            printf("\n");
            shown++;
        }
    }
    if (total_entries > INI_ENTRY_PREVIEW) {
        printf("    ... (%lu more entries omitted)\n",
               (unsigned long)(total_entries - INI_ENTRY_PREVIEW));
    }
}

/* --------------------------------------------------------------------------
 * Part 2: Typed API, Comment Preservation, Binary Hex/Base64 & Editing Demo
 * -------------------------------------------------------------------------- */

static int demo_ini_editing_and_codecs(void)
{
    char *src_buf;
    size_t src_len = 0;
    dom_tree *doc;
    ini_node *port_node;
    ini_node *db_sec;
    ini_error err;
    sbuf *serialized;
    sbuf *hex_sb;
    sbuf *b64_sb;
    const unsigned char raw_blob[12] = {
        0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0xCA, 0xFE
    };
    unsigned char decoded[32];
    size_t req_len = 0;
    size_t dec_len = 0;
    int del_rc1;
    int del_rc2;

    printf("=== Part 2: Typed Getters, Comment-Preserving Edits & Binary Codecs ===\n");
    src_buf = build_fallback_ini(&src_len);
    if (src_buf == NULL) {
        return -1;
    }
    doc = ini_parse_str(src_buf, src_len, &err);
    free(src_buf);
    if (doc == NULL) {
        fprintf(stderr, "Failed to parse editing demo INI: %s\n", err.msg);
        return -1;
    }

    /* Case-insensitive typed getters (supports global scope, hex ints, yes/off bools) */
    printf("Typed reads (case-insensitive):\n");
    printf("  global app_name   = \"%s\"\n", ini_get_str(doc, NULL, "APP_NAME", "none"));
    printf("  [server] port     = %ld\n", ini_get_int(doc, "server", "PORT", -1));
    printf("  [server] flags    = 0x%lX (%ld dec)\n",
           (unsigned long)ini_get_int(doc, "SERVER", "flags", 0),
           ini_get_int(doc, "SERVER", "flags", 0));
    printf("  [server] timeout  = %.2f\n", ini_get_double(doc, "Server", "timeout_sec", 0.0));
    printf("  [server] tls      = %d (yes->1)\n", ini_get_bool(doc, "Server", "tls_enabled", -1));
    printf("  [database] ro     = %d (off->0)\n", ini_get_bool(doc, "Database", "readonly", -1));
    printf("  missing fallback  = \"%s\"\n", ini_get_str(doc, "NoSuch", "key", "<default>"));

    /* Update existing value: inline comment is preserved automatically! */
    port_node = ini_set_int(doc, "Server", "port", 9443);
    (void)ini_set_double(doc, "Server", "timeout_sec", 30.25);
    (void)ini_set_bool(doc, "Database", "readonly", 1);
    (void)ini_set_str(doc, "Server", "bind_iface", "eth0");
    (void)ini_set_inline_comment(ini_find_entry(doc, "Server", "bind_iface"),
                                 "added via ini_set_inline_comment()", ';');

    printf("\nComment preservation after ini_set_int(Server, port, 9443):\n");
    printf("  port=%s | inline_comment=\"%s\"\n",
           ini_get_str(doc, "Server", "port", ""),
           (port_node != NULL && port_node->inline_comment != NULL)
               ? sbuf_cstr(port_node->inline_comment) : "");

    /* Insert standalone comment right before [Database] and append one inside it */
    db_sec = ini_find_section(doc, "Database");
    if (db_sec != NULL) {
        (void)ini_insert_comment_before(doc, db_sec,
                                        "Inserted before [Database]", ';');
    }
    (void)ini_add_comment(doc, "Database", "Appended inside [Database]", '#');

    /* Binary Hex & MIME Base64 codecs (two-pass size query + sbuf helpers) */
    (void)ini_set_hex(doc, "Binary", "key_hex", raw_blob, sizeof(raw_blob), 1);
    (void)ini_set_base64(doc, "Binary", "key_b64", raw_blob, sizeof(raw_blob));

    printf("\nBinary codecs stored under [Binary]:\n");
    printf("  key_hex = %s\n", ini_get_str(doc, "Binary", "key_hex", ""));
    printf("  key_b64 = %s\n", ini_get_str(doc, "Binary", "key_b64", ""));

    /* Two-pass Hex decode + sbuf decode verification */
    (void)ini_get_hex(doc, "Binary", "key_hex", NULL, 0, &req_len);
    memset(decoded, 0, sizeof(decoded));
    (void)ini_get_hex(doc, "Binary", "key_hex", decoded, sizeof(decoded), &dec_len);
    hex_sb = sbuf_init(32);
    (void)ini_get_hex_sbuf(doc, "Binary", "key_hex", hex_sb);
    printf("  Hex verify    : req=%lu, dec=%lu, buf_match=%s, sbuf_match=%s\n",
           (unsigned long)req_len, (unsigned long)dec_len,
           (dec_len == sizeof(raw_blob) && memcmp(decoded, raw_blob, sizeof(raw_blob)) == 0)
               ? "OK" : "FAIL",
           (sbuf_len(hex_sb) == sizeof(raw_blob) &&
            memcmp(sbuf_cstr(hex_sb), raw_blob, sizeof(raw_blob)) == 0)
               ? "OK" : "FAIL");
    sbuf_kill(hex_sb);

    /* Two-pass Base64 decode + sbuf decode verification */
    req_len = 0;
    dec_len = 0;
    (void)ini_get_base64(doc, "Binary", "key_b64", NULL, 0, &req_len);
    memset(decoded, 0, sizeof(decoded));
    (void)ini_get_base64(doc, "Binary", "key_b64", decoded, sizeof(decoded), &dec_len);
    b64_sb = sbuf_init(32);
    (void)ini_get_base64_sbuf(doc, "Binary", "key_b64", b64_sb);
    printf("  Base64 verify : req=%lu, dec=%lu, buf_match=%s, sbuf_match=%s\n",
           (unsigned long)req_len, (unsigned long)dec_len,
           (dec_len == sizeof(raw_blob) && memcmp(decoded, raw_blob, sizeof(raw_blob)) == 0)
               ? "OK" : "FAIL",
           (sbuf_len(b64_sb) == sizeof(raw_blob) &&
            memcmp(sbuf_cstr(b64_sb), raw_blob, sizeof(raw_blob)) == 0)
               ? "OK" : "FAIL");
    sbuf_kill(b64_sb);

    /* Deletion API */
    del_rc1 = ini_delete_key(doc, "Obsolete", "remove_me");
    del_rc2 = ini_delete_section(doc, "Obsolete");
    printf("\nDeletion demo: delete_key=%d, delete_section=%d, second_delete=%d (NOTFOUND=%d)\n",
           del_rc1, del_rc2, ini_delete_section(doc, "Obsolete"), INI_ERR_NOTFOUND);

    /* Emit round-tripped edited INI */
    serialized = sbuf_init(512);
    if (serialized != NULL && ini_to_sbuf(doc, serialized, 0) == INI_OK) {
        printf("\nEdited INI serialized via ini_to_sbuf() (%lu bytes):\n",
               (unsigned long)sbuf_len(serialized));
        printf("----------------------------------------\n%s----------------------------------------\n",
               sbuf_cstr(serialized));
    }
    sbuf_kill(serialized);

    /* Synthetic malformed INI diagnostic test */
    {
        const char *bad_ini = "[Good]\na=1\n[UnclosedSection\nb=2\n";
        dom_tree *fail_doc;
        memset(&err, 0, sizeof(err));
        fail_doc = ini_parse_str(bad_ini, strlen(bad_ini), &err);
        printf("[Synthetic test] INI bad syntax: doc=%s, code=%d at line %lu -> \"%s\"\n\n",
               fail_doc == NULL ? "NULL" : "NON-NULL",
               err.code, (unsigned long)err.line, err.msg);
        if (fail_doc != NULL) {
            ini_kill(fail_doc);
        }
    }

    ini_kill(doc);
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int ini_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    char *ini_buf = NULL;
    size_t ini_len = 0;

    dom_tree *doc = NULL;
    ini_error err;
    ini_stats_ctx st;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 stage_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (input_file != NULL) {
        ini_buf = slurp_file(input_file, &ini_len);
        if (ini_buf == NULL) {
            fprintf(stderr, "Error: cannot read INI file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)ini_len);
    } else {
        ini_buf = build_fallback_ini(&ini_len);
        if (ini_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback INI.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: built-in sample INI (%lu bytes; pass a .ini file as argv[1] to parse yours)\n\n",
               (unsigned long)ini_len);
    }

    /* ======================================================================
     * PART 1: PARSE & INSPECT INI DOM TREE
     * ====================================================================== */
    printf("=== Part 1: DOM INI Parse & Structural Inspection ===\n");
    memset(&err, 0, sizeof(err));
    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        doc = ini_parse_file(input_file, NULL, &err);
    } else {
        doc = ini_parse_str(ini_buf, ini_len, &err);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (doc == NULL) {
        fprintf(stderr, "INI parse failed (code=%d) at line %lu: %s\n",
                err.code, (unsigned long)err.line, err.msg);
        rc = -1;
    }

    if (rc == 0 && doc != NULL) {
        const ini_node *root = (const ini_node *)dom_root(doc);
        dom_iter it;
        ini_node *child;
        size_t sec_shown = 0;
        sbuf *lf_out;
        sbuf *crlf_out;

        memset(&st, 0, sizeof(st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, ini_stats_visitor, &st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu\n",
               (double)stage_us / 1000.0, (unsigned long)dom_size(doc));
        printf("DOM traverse tally : sections=%lu, entries=%lu, comments=%lu, blanks=%lu, inline_comments=%lu\n",
               (unsigned long)st.sections,
               (unsigned long)st.entries,
               (unsigned long)st.comments,
               (unsigned long)st.blanks,
               (unsigned long)st.inline_comments);

        if (root != NULL) {
            printf("\nParsed content preview (up to %d sections, %d entries each):\n",
                   INI_SECTION_PREVIEW, INI_ENTRY_PREVIEW);
            preview_ini_entries(root, "<global>");
            dom_iter_children(&it, root);
            while ((child = (ini_node *)dom_iter_next(&it)) != NULL) {
                if (child->type == INI_SECTION) {
                    if (sec_shown < INI_SECTION_PREVIEW) {
                        preview_ini_entries(child,
                                            child->name != NULL ? sbuf_cstr(child->name) : "");
                    }
                    sec_shown++;
                }
            }
            if (sec_shown > INI_SECTION_PREVIEW) {
                printf("  ... (%lu more sections omitted)\n",
                       (unsigned long)(sec_shown - INI_SECTION_PREVIEW));
            }
        }

        if (dom_size(doc) <= 50) {
            printf("\nDOM tree diagram (ini_dump_tree):\n");
            ini_dump_tree(doc, stdout);
        }

        lf_out   = sbuf_init(256);
        crlf_out = sbuf_init(256);
        if (lf_out != NULL && crlf_out != NULL) {
            if (ini_to_sbuf(doc, lf_out, 0) == INI_OK &&
                ini_to_sbuf(doc, crlf_out, 1) == INI_OK) {
                printf("\nSerialization via ini_to_sbuf(): LF=%lu bytes, CRLF=%lu bytes\n\n",
                       (unsigned long)sbuf_len(lf_out),
                       (unsigned long)sbuf_len(crlf_out));
            }
        }
        sbuf_kill(lf_out);
        sbuf_kill(crlf_out);

        ini_kill(doc);
        doc = NULL;
    }

    /* ======================================================================
     * PART 2: TYPED API, COMMENT PRESERVATION & BINARY CODECS
     * ====================================================================== */
    if (rc == 0 && demo_ini_editing_and_codecs() != 0) {
        rc = -1;
    }

    /* ======================================================================
     * PART 3: DOM PARSE & SERIALIZE THROUGHPUT BENCHMARK
     * ====================================================================== */
    if (rc == 0 && ini_len > 0) {
        size_t iters;
        size_t k;
        size_t dom_sink = 0;
        size_t ser_bytes = 0;
        dom_tree *ser_doc;
        sbuf *ser_buf;
        dg_dt_u64 p_t0_ms, p_t0_us, p_dt_ms, p_dt_us;
        dg_dt_u64 s_t0_ms, s_t0_us, s_dt_ms, s_dt_us;
        double parse_ms, ser_ms;
        double total_mb;

        iters = (size_t)(4194304UL / (unsigned long)(ini_len > 0 ? ini_len : 1));
        if (iters < 3) {
            iters = 3;
        } else if (iters > 500) {
            iters = 500;
        }
        total_mb = ((double)ini_len * (double)iters) / (1024.0 * 1024.0);

        printf("=== Part 3: DOM INI Benchmark (%lu iterations x %lu bytes = %.2f MB) ===\n",
               (unsigned long)iters, (unsigned long)ini_len, total_mb);

        /* Benchmark 1: ini_parse_str + ini_kill */
        p_t0_ms = dg_dt_tick_count64();
        p_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            dom_tree *t = ini_parse_str(ini_buf, ini_len, NULL);
            if (t == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(t);
            ini_kill(t);
        }
        p_dt_ms = dg_dt_tick_count64() - p_t0_ms;
        p_dt_us = dg_dt_tick_us64() - p_t0_us;
        parse_ms = (double)p_dt_us / 1000.0;

        /* Benchmark 2: ini_to_sbuf serialization */
        ser_doc = (rc == 0) ? ini_parse_str(ini_buf, ini_len, NULL) : NULL;
        ser_buf = (ser_doc != NULL) ? sbuf_init(ini_len + 64) : NULL;
        s_t0_ms = dg_dt_tick_count64();
        s_t0_us = dg_dt_tick_us64();
        if (ser_doc != NULL && ser_buf != NULL) {
            for (k = 0; k < iters; k++) {
                sbuf_clear(ser_buf);
                if (ini_to_sbuf(ser_doc, ser_buf, 0) != INI_OK) {
                    rc = -1;
                    break;
                }
                ser_bytes += sbuf_len(ser_buf);
            }
        }
        s_dt_ms = dg_dt_tick_count64() - s_t0_ms;
        s_dt_us = dg_dt_tick_us64() - s_t0_us;
        ser_ms = (double)s_dt_us / 1000.0;

        sbuf_kill(ser_buf);
        ini_kill(ser_doc);

        if (rc == 0) {
            double ser_mb = (double)ser_bytes / (1024.0 * 1024.0);
            printf("  DOM parse + destroy : %8.3f ms (%lu ms tick) | %7.2f MB/s (nodes=%lu)\n",
                   parse_ms, (unsigned long)p_dt_ms,
                   (parse_ms > 0.0) ? (total_mb / (parse_ms / 1000.0)) : 0.0,
                   (unsigned long)dom_sink);
            printf("  DOM serialize (LF)  : %8.3f ms (%lu ms tick) | %7.2f MB/s (bytes=%lu)\n",
                   ser_ms, (unsigned long)s_dt_ms,
                   (ser_ms > 0.0) ? (ser_mb / (ser_ms / 1000.0)) : 0.0,
                   (unsigned long)ser_bytes);
        }
    }

    free(ini_buf);

    /* Release internal dom & sbuf slab pools cleanly (0 Valgrind leaks) */
    dom_pool_shutdown();
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] ini_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return ini_test(argc, argv);
}
#endif
