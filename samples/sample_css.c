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
 * @file sample_css.c
 * @brief Beginner tutorial & benchmark for the comment-aware DOM CSS parser
 *        and pretty/minified serializer.
 *
 * Demonstrates:
 *  - Part 1: Parsing a CSS file (or built-in fallback stylesheet) into a
 *            @c dom_tree, traversing rules/@-rules/declarations/comments via
 *            @c dom_traverse() with @c user_ctx, visual tree dump via
 *            @c css_dump_tree(), and minified vs pretty byte comparison.
 *  - Part 2: Quote/bracket-aware @c css_selector_list_match(), rule & @-rule
 *            queries (@c css_find_rule / @c css_find_at_rule), cascade-aware
 *            @c css_get_prop() / @c css_get_decl(), comment-preserving
 *            @c css_set_prop(), @c css_remove_prop(), programmatic rule
 *            construction (@c css_new_rule / @c css_new_declaration), and
 *            unclosed-block error diagnostics (@c CSS_ERR_UNCLOSED).
 *  - Part 3: Parse+destroy, minify, and pretty-print throughput benchmarks
 *            (ms & MB/s).
 *
 * Usage:
 *   sample_css [path/to/style.css]
 *   (Uses a built-in CSS stylesheet when no file path is provided.)
 */

#include "libdglib.h"
#include "css.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CSS_RULE_PREVIEW 10
#define CSS_DECL_PREVIEW  6

/* Built-in fallback CSS (short C89 string literals <= 509 bytes each) */
static const char *g_builtin_css_lines[] = {
    "/* Base theme stylesheet for libdglib */\n",
    "@import url(\"reset.css\");\n",
    "\n",
    "body {\n",
    "  font-family: \"Segoe UI\", sans-serif;\n",
    "  color: #333333; /* default foreground */\n",
    "  color: #1a1a1a;\n",
    "  background: #fafafa !important;\n",
    "  margin: 0;\n",
    "}\n",
    "\n",
    "h1, .title, a[data-sep=\",\"] {\n",
    "  font-weight: 700;\n",
    "  line-height: 1.25; /* compact heading */\n",
    "}\n",
    "\n",
    "@media screen and (max-width: 768px) {\n",
    "  body {\n",
    "    font-size: 14px;\n",
    "  }\n",
    "  .sidebar {\n",
    "    display: none;\n",
    "  }\n",
    "}\n",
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

static char *build_fallback_css(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(512);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_css_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_css_lines[i]) != 0) {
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

typedef struct css_stats_ctx {
    size_t total_nodes;
    size_t rules;
    size_t decls;
    size_t important_decls;
    size_t at_statements;
    size_t at_blocks;
    size_t comments;
    size_t inline_comments;
} css_stats_ctx;

static int css_stats_visitor(void *node_ptr, void *user_ctx)
{
    const css_node *n = (const css_node *)node_ptr;
    css_stats_ctx *st = (css_stats_ctx *)user_ctx;

    st->total_nodes++;
    switch (n->type) {
        case CSS_STYLESHEET:
            break;
        case CSS_RULE:
            st->rules++;
            break;
        case CSS_DECLARATION:
            st->decls++;
            if (n->important) {
                st->important_decls++;
            }
            break;
        case CSS_AT_RULE:
            if (n->is_block) {
                st->at_blocks++;
            } else {
                st->at_statements++;
            }
            break;
        case CSS_COMMENT:
            st->comments++;
            break;
    }
    if (n->inline_comment != NULL && sbuf_len(n->inline_comment) > 0) {
        st->inline_comments++;
    }
    return 0;
}

static void preview_css_top_level(const css_node *root)
{
    dom_iter it;
    css_node *child;
    size_t shown = 0;
    size_t total = 0;

    dom_iter_children(&it, root);
    while ((child = (css_node *)dom_iter_next(&it)) != NULL) {
        if (child->type == CSS_RULE || child->type == CSS_AT_RULE) {
            total++;
            if (shown < CSS_RULE_PREVIEW) {
                if (child->type == CSS_RULE) {
                    dom_iter dit;
                    css_node *d;
                    size_t dshown = 0;
                    char sprev[48];
                    const char *sel = (child->name != NULL) ? sbuf_cstr(child->name) : "";
                    copy_trunc(sprev, sizeof(sprev), sel, strlen(sel));
                    printf("  rule \"%s\"%s (%lu children):\n",
                           sprev, (strlen(sel) >= sizeof(sprev)) ? "..." : "",
                           (unsigned long)dom_child_count(child));
                    dom_iter_children(&dit, child);
                    while ((d = (css_node *)dom_iter_next(&dit)) != NULL &&
                           dshown < CSS_DECL_PREVIEW) {
                        if (d->type == CSS_DECLARATION) {
                            printf("    %s: %s%s;\n",
                                   d->name != NULL ? sbuf_cstr(d->name) : "",
                                   d->value != NULL ? sbuf_cstr(d->value) : "",
                                   d->important ? " !important" : "");
                            dshown++;
                        }
                    }
                } else {
                    printf("  @%s %s%s (%lu children)\n",
                           child->name != NULL ? sbuf_cstr(child->name) : "",
                           child->value != NULL ? sbuf_cstr(child->value) : "",
                           child->is_block ? " { ... }" : ";",
                           (unsigned long)dom_child_count(child));
                }
                shown++;
            }
        }
    }
    if (total > CSS_RULE_PREVIEW) {
        printf("  ... (%lu more top-level rules/@-rules omitted)\n",
               (unsigned long)(total - CSS_RULE_PREVIEW));
    }
}

/* --------------------------------------------------------------------------
 * Part 2: Selector Matching, Cascade Queries, Comment-Preserving Mutation
 * -------------------------------------------------------------------------- */

static int demo_css_queries_and_mutation(void)
{
    char *src_buf;
    size_t src_len = 0;
    dom_tree *doc;
    css_node *root;
    css_node *body_rule;
    css_node *heading_rule;
    css_node *media_rule;
    css_node *media_body;
    css_node *lh_decl;
    css_node *btn_rule;
    css_error err;
    sbuf *pretty_sb;
    sbuf *mini_sb;
    int rem_rc;

    printf("=== Part 2: Selector Matching, Cascade Queries & Live Mutation ===\n");
    src_buf = build_fallback_css(&src_len);
    if (src_buf == NULL) {
        return -1;
    }
    doc = css_parse_str(src_buf, src_len, CSS_OPT_DEFAULT, &err);
    free(src_buf);
    if (doc == NULL) {
        fprintf(stderr, "CSS demo parse failed: %s\n", err.msg);
        return -1;
    }
    root = css_root(doc);

    /* Quote/bracket-aware selector list matching */
    printf("Selector list matching on \"h1, .title, a[data-sep=\\\",\\\"]\":\n");
    printf("  match(\".title\")          = %d\n",
           css_selector_list_match("h1, .title, a[data-sep=\",\"]", ".title"));
    printf("  match(\"a[data-sep=\\\",\\\"]\") = %d\n",
           css_selector_list_match("h1, .title, a[data-sep=\",\"]", "a[data-sep=\",\"]"));
    printf("  match(\"h2\")              = %d\n",
           css_selector_list_match("h1, .title, a[data-sep=\",\"]", "h2"));

    /* Rule & @-rule lookup + CSS cascade order (last declaration wins) */
    body_rule = css_find_rule(root, "body");
    heading_rule = css_find_rule(root, ".title");
    media_rule = css_find_at_rule(root, "MEDIA", "768px");
    media_body = (media_rule != NULL) ? css_find_rule(media_rule, "body") : NULL;

    printf("\nCascade & nested rule lookups:\n");
    printf("  body color (cascade last) = \"%s\"\n",
           css_get_prop(body_rule, "COLOR", "unset"));
    printf("  body background important = %d\n",
           (css_get_decl(body_rule, "background") != NULL)
               ? css_get_decl(body_rule, "background")->important : 0);
    printf("  .title line-height        = \"%s\"\n",
           css_get_prop(heading_rule, "line-height", "unset"));
    printf("  @media(768px) body font   = \"%s\"\n",
           css_get_prop(media_body, "font-size", "unset"));

    /* Comment-preserving in-place property update + removal */
    lh_decl = css_set_prop(doc, heading_rule, "line-height", "1.4", 1);
    rem_rc = css_remove_prop(doc, body_rule, "margin");
    printf("\nLive mutation:\n");
    printf("  updated .title line-height = \"%s\" (important=%d, inline_comment=\"%s\")\n",
           css_get_prop(heading_rule, "line-height", ""),
           lh_decl != NULL ? lh_decl->important : 0,
           (lh_decl != NULL && lh_decl->inline_comment != NULL)
               ? sbuf_cstr(lh_decl->inline_comment) : "");
    printf("  css_remove_prop(body, margin) -> %d (now \"%s\")\n",
           rem_rc, css_get_prop(body_rule, "margin", "<removed>"));

    /* Programmatically construct and append a new CSS rule */
    btn_rule = css_new_rule(".btn-primary");
    if (btn_rule != NULL && dom_append_child(doc, root, btn_rule) != NULL) {
        (void)dom_append_child(doc, btn_rule, css_new_declaration("padding", "8px 16px", 0));
        (void)dom_append_child(doc, btn_rule, css_new_declaration("border-radius", "4px", 0));
    }

    pretty_sb = sbuf_init(512);
    mini_sb   = sbuf_init(512);
    if (pretty_sb != NULL && mini_sb != NULL &&
        css_to_sbuf(doc, pretty_sb, 1) == CSS_OK &&
        css_to_sbuf(doc, mini_sb, 0) == CSS_OK) {
        printf("\nMinified edited CSS (%lu bytes):\n  %s\n",
               (unsigned long)sbuf_len(mini_sb), sbuf_cstr(mini_sb));
        printf("Pretty edited CSS   (%lu bytes, %.1f%% size saved by minifier)\n",
               (unsigned long)sbuf_len(pretty_sb),
               (sbuf_len(pretty_sb) > 0)
                   ? (100.0 * (double)(sbuf_len(pretty_sb) - sbuf_len(mini_sb)) /
                      (double)sbuf_len(pretty_sb))
                   : 0.0);
    }
    sbuf_kill(pretty_sb);
    sbuf_kill(mini_sb);

    /* Synthetic malformed CSS error test */
    {
        const char *bad_css = "body {\n  color: red;\n";
        dom_tree *fail_doc;
        memset(&err, 0, sizeof(err));
        fail_doc = css_parse_str(bad_css, strlen(bad_css), CSS_OPT_DEFAULT, &err);
        printf("[Synthetic test] CSS bad syntax: doc=%s, code=%d (UNCLOSED=%d) at line %lu, col %lu -> \"%s\"\n\n",
               fail_doc == NULL ? "NULL" : "NON-NULL",
               err.code, CSS_ERR_UNCLOSED,
               (unsigned long)err.line, (unsigned long)err.col, err.msg);
        if (fail_doc != NULL) {
            css_kill(fail_doc);
        }
    }

    css_kill(doc);
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int css_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    char *css_buf = NULL;
    size_t css_len = 0;

    dom_tree *doc = NULL;
    css_error err;
    css_stats_ctx st;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 stage_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (input_file != NULL) {
        css_buf = slurp_file(input_file, &css_len);
        if (css_buf == NULL) {
            fprintf(stderr, "Error: cannot read CSS file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)css_len);
    } else {
        css_buf = build_fallback_css(&css_len);
        if (css_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback CSS.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: built-in sample CSS (%lu bytes; pass a .css file as argv[1] to parse yours)\n\n",
               (unsigned long)css_len);
    }

    /* ======================================================================
     * PART 1: PARSE & INSPECT CSS DOM TREE
     * ====================================================================== */
    printf("=== Part 1: DOM CSS Parse & Structural Inspection ===\n");
    memset(&err, 0, sizeof(err));
    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        doc = css_parse_file(input_file, NULL, CSS_OPT_DEFAULT, &err);
    } else {
        doc = css_parse_str(css_buf, css_len, CSS_OPT_DEFAULT, &err);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (doc == NULL) {
        fprintf(stderr, "CSS parse failed (code=%d) at line %lu, col %lu: %s\n",
                err.code, (unsigned long)err.line, (unsigned long)err.col, err.msg);
        rc = -1;
    }

    if (rc == 0 && doc != NULL) {
        css_node *root = css_root(doc);
        sbuf *mini_out;
        sbuf *pretty_out;

        memset(&st, 0, sizeof(st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, css_stats_visitor, &st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu\n",
               (double)stage_us / 1000.0, (unsigned long)dom_size(doc));
        printf("DOM traverse tally : rules=%lu, decls=%lu (!important=%lu), @stmt=%lu, @block=%lu, comments=%lu, inline_comments=%lu\n\n",
               (unsigned long)st.rules,
               (unsigned long)st.decls,
               (unsigned long)st.important_decls,
               (unsigned long)st.at_statements,
               (unsigned long)st.at_blocks,
               (unsigned long)st.comments,
               (unsigned long)st.inline_comments);

        if (root != NULL) {
            printf("Top-level stylesheet preview:\n");
            preview_css_top_level(root);
        }

        if (dom_size(doc) <= 50) {
            printf("\nDOM tree diagram (css_dump_tree):\n");
            css_dump_tree(doc, stdout);
        }

        mini_out   = sbuf_init(256);
        pretty_out = sbuf_init(256);
        if (mini_out != NULL && pretty_out != NULL) {
            if (css_to_sbuf(doc, mini_out, 0) == CSS_OK &&
                css_to_sbuf(doc, pretty_out, 1) == CSS_OK) {
                printf("\nSerialization via css_to_sbuf(): minified=%lu bytes, pretty=%lu bytes\n\n",
                       (unsigned long)sbuf_len(mini_out),
                       (unsigned long)sbuf_len(pretty_out));
            }
        }
        sbuf_kill(mini_out);
        sbuf_kill(pretty_out);

        css_kill(doc);
        doc = NULL;
    }

    /* ======================================================================
     * PART 2: SELECTORS, CASCADE QUERIES & COMMENT-PRESERVING MUTATION
     * ====================================================================== */
    if (rc == 0 && demo_css_queries_and_mutation() != 0) {
        rc = -1;
    }

    /* ======================================================================
     * PART 3: DOM PARSE, MINIFY & PRETTY-PRINT THROUGHPUT BENCHMARK
     * ====================================================================== */
    if (rc == 0 && css_len > 0) {
        size_t iters;
        size_t k;
        size_t dom_sink = 0;
        size_t min_bytes = 0;
        size_t prt_bytes = 0;
        dom_tree *ser_doc;
        sbuf *ser_buf;
        dg_dt_u64 p_t0_ms, p_t0_us, p_dt_ms, p_dt_us;
        dg_dt_u64 m_t0_ms, m_t0_us, m_dt_ms, m_dt_us;
        dg_dt_u64 f_t0_ms, f_t0_us, f_dt_ms, f_dt_us;
        double parse_ms, min_ms, prt_ms;
        double total_mb;

        iters = (size_t)(4194304UL / (unsigned long)(css_len > 0 ? css_len : 1));
        if (iters < 3) {
            iters = 3;
        } else if (iters > 500) {
            iters = 500;
        }
        total_mb = ((double)css_len * (double)iters) / (1024.0 * 1024.0);

        printf("=== Part 3: DOM CSS Benchmark (%lu iterations x %lu bytes = %.2f MB) ===\n",
               (unsigned long)iters, (unsigned long)css_len, total_mb);

        /* Benchmark 1: css_parse_str + css_kill */
        p_t0_ms = dg_dt_tick_count64();
        p_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            dom_tree *t = css_parse_str(css_buf, css_len, CSS_OPT_DEFAULT, NULL);
            if (t == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(t);
            css_kill(t);
        }
        p_dt_ms = dg_dt_tick_count64() - p_t0_ms;
        p_dt_us = dg_dt_tick_us64() - p_t0_us;
        parse_ms = (double)p_dt_us / 1000.0;

        /* Benchmarks 2 & 3: minify vs pretty serialize */
        ser_doc = (rc == 0) ? css_parse_str(css_buf, css_len, CSS_OPT_DEFAULT, NULL) : NULL;
        ser_buf = (ser_doc != NULL) ? sbuf_init(css_len + 64) : NULL;

        m_t0_ms = dg_dt_tick_count64();
        m_t0_us = dg_dt_tick_us64();
        if (ser_doc != NULL && ser_buf != NULL) {
            for (k = 0; k < iters; k++) {
                sbuf_clear(ser_buf);
                if (css_to_sbuf(ser_doc, ser_buf, 0) != CSS_OK) {
                    rc = -1;
                    break;
                }
                min_bytes += sbuf_len(ser_buf);
            }
        }
        m_dt_ms = dg_dt_tick_count64() - m_t0_ms;
        m_dt_us = dg_dt_tick_us64() - m_t0_us;
        min_ms = (double)m_dt_us / 1000.0;

        f_t0_ms = dg_dt_tick_count64();
        f_t0_us = dg_dt_tick_us64();
        if (rc == 0 && ser_doc != NULL && ser_buf != NULL) {
            for (k = 0; k < iters; k++) {
                sbuf_clear(ser_buf);
                if (css_to_sbuf(ser_doc, ser_buf, 1) != CSS_OK) {
                    rc = -1;
                    break;
                }
                prt_bytes += sbuf_len(ser_buf);
            }
        }
        f_dt_ms = dg_dt_tick_count64() - f_t0_ms;
        f_dt_us = dg_dt_tick_us64() - f_t0_us;
        prt_ms = (double)f_dt_us / 1000.0;

        sbuf_kill(ser_buf);
        css_kill(ser_doc);

        if (rc == 0) {
            double min_mb = (double)min_bytes / (1024.0 * 1024.0);
            double prt_mb = (double)prt_bytes / (1024.0 * 1024.0);
            printf("  DOM parse + destroy : %8.3f ms (%lu ms tick) | %7.2f MB/s (nodes=%lu)\n",
                   parse_ms, (unsigned long)p_dt_ms,
                   (parse_ms > 0.0) ? (total_mb / (parse_ms / 1000.0)) : 0.0,
                   (unsigned long)dom_sink);
            printf("  Serialize (minify)  : %8.3f ms (%lu ms tick) | %7.2f MB/s (bytes=%lu)\n",
                   min_ms, (unsigned long)m_dt_ms,
                   (min_ms > 0.0) ? (min_mb / (min_ms / 1000.0)) : 0.0,
                   (unsigned long)min_bytes);
            printf("  Serialize (pretty)  : %8.3f ms (%lu ms tick) | %7.2f MB/s (bytes=%lu)\n",
                   prt_ms, (unsigned long)f_dt_ms,
                   (prt_ms > 0.0) ? (prt_mb / (prt_ms / 1000.0)) : 0.0,
                   (unsigned long)prt_bytes);
        }
    }

    free(css_buf);

    /* Release internal dom & sbuf slab pools cleanly (0 Valgrind leaks) */
    dom_pool_shutdown();
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] css_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return css_test(argc, argv);
}
#endif
