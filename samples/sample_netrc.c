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
 * @file sample_netrc.c
 * @brief Beginner tutorial & benchmark for the comment-aware, secret-wiping
 *        DOM @c .netrc parser and serializer.
 *
 * Demonstrates:
 *  - Part 1: Parsing a @c .netrc file (or built-in fallback) into a
 *            @c dom_tree, traversing all node kinds via @c dom_traverse() with
 *            @c user_ctx, secret-safe inspection and redacted tree dump via
 *            @c netrc_dump_tree(..., mask_secrets=1), and serialization size.
 *  - Part 2: Exact host lookup (@c netrc_find_machine) vs @c default fallback
 *            (@c netrc_lookup / @c netrc_get_credentials), @c macdef macro
 *            retrieval (@c netrc_get_macdef), comment-preserving credential
 *            edits (@c netrc_set_field / @c netrc_set_machine /
 *            @c netrc_set_default / @c netrc_remove_machine), round-trip
 *            serialization, and syntax error diagnostics.
 *  - Part 3: Parse+secure-wipe and serialization throughput benchmarks
 *            (ms & MB/s).
 *
 * Usage:
 *   sample_netrc [path/to/.netrc]
 *   (Uses a built-in demo .netrc document when no file path is provided.)
 */

#include "libdglib.h"
#include "netrc.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NETRC_HOST_PREVIEW 10

/* Built-in fallback .netrc (demo credentials only; C89 literals <= 509 bytes) */
static const char *g_builtin_netrc_lines[] = {
    "# Demo .netrc configuration for libdglib\n",
    "machine ftp.example.com # primary archive server\n",
    "  login deploy_bot\n",
    "  password \"s3cr3t pass!\" # rotated monthly\n",
    "  account build-acct\n",
    "  macdef init\n",
    "    cd /releases/nightly\n",
    "    binary\n",
    "\n",
    "machine api.github.com\n",
    "  login octocat\n",
    "  password ghp_demo_token_12345\n",
    "\n",
    "machine legacy.internal\n",
    "  login olduser\n",
    "  password oldpass\n",
    "\n",
    "default\n",
    "  login anonymous\n",
    "  password guest@example.com\n",
    NULL
};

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

static char *build_fallback_netrc(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(512);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_netrc_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_netrc_lines[i]) != 0) {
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

typedef struct netrc_stats_ctx {
    size_t total_nodes;
    size_t machines;
    size_t defaults;
    size_t logins;
    size_t passwords;
    size_t accounts;
    size_t macdefs;
    size_t comments;
    size_t blanks;
    size_t inline_comments;
} netrc_stats_ctx;

static int netrc_stats_visitor(void *node_ptr, void *user_ctx)
{
    const netrc_node *n = (const netrc_node *)node_ptr;
    netrc_stats_ctx *st = (netrc_stats_ctx *)user_ctx;

    st->total_nodes++;
    switch (n->type) {
        case NETRC_ROOT:
            break;
        case NETRC_MACHINE:
            if (n->is_default) {
                st->defaults++;
            } else {
                st->machines++;
            }
            break;
        case NETRC_LOGIN:
            st->logins++;
            break;
        case NETRC_PASSWORD:
            st->passwords++;
            break;
        case NETRC_ACCOUNT:
            st->accounts++;
            break;
        case NETRC_MACDEF:
            st->macdefs++;
            break;
        case NETRC_COMMENT:
            st->comments++;
            break;
        case NETRC_BLANK:
            st->blanks++;
            break;
    }
    if (n->inline_comment != NULL && sbuf_len(n->inline_comment) > 0) {
        st->inline_comments++;
    }
    return 0;
}

/* Print a secret-safe summary of parsed machine/default blocks */
static void preview_netrc_machines(const netrc_node *root)
{
    dom_iter it;
    netrc_node *child;
    size_t shown = 0;
    size_t total = 0;

    dom_iter_children(&it, root);
    while ((child = (netrc_node *)dom_iter_next(&it)) != NULL) {
        if (child->type == NETRC_MACHINE) {
            total++;
            if (shown < NETRC_HOST_PREVIEW) {
                const char *login = netrc_get_login(child);
                const char *pass  = netrc_get_password(child);
                const char *acct  = netrc_get_account(child);
                if (child->is_default) {
                    printf("  [default]          ");
                } else {
                    printf("  %-18s ", child->name != NULL ? sbuf_cstr(child->name) : "");
                }
                printf("login=%-12s password=", login != NULL ? login : "(none)");
                if (pass != NULL) {
                    printf("<redacted,%lu chars>", (unsigned long)strlen(pass));
                } else {
                    printf("(none)");
                }
                if (acct != NULL) {
                    printf(" account=<redacted,%lu chars>", (unsigned long)strlen(acct));
                }
                printf("\n");
                shown++;
            }
        }
    }
    if (total > NETRC_HOST_PREVIEW) {
        printf("  ... (%lu more machine blocks omitted)\n",
               (unsigned long)(total - NETRC_HOST_PREVIEW));
    }
}

/* --------------------------------------------------------------------------
 * Part 2: Credential Lookups, Default Fallback, macdef & Live Mutation
 * -------------------------------------------------------------------------- */

static int demo_netrc_lookup_and_mutation(void)
{
    char *src_buf;
    size_t src_len = 0;
    dom_tree *doc;
    netrc_node *ftp;
    netrc_error err;
    const char *login = NULL;
    const char *pass = NULL;
    const char *acct = NULL;
    const char *macro_body;
    sbuf *ser;
    int rc_cred;
    int rc_rm;

    printf("=== Part 2: Credential Lookup, Default Fallback, macdef & Mutation ===\n");
    src_buf = build_fallback_netrc(&src_len);
    if (src_buf == NULL) {
        return -1;
    }
    doc = netrc_parse_str(src_buf, src_len, NETRC_OPT_DEFAULT, &err);
    free(src_buf);
    if (doc == NULL) {
        fprintf(stderr, "Demo .netrc parse failed: %s\n", err.msg);
        return -1;
    }

    /* Exact lookup vs automatic default fallback */
    rc_cred = netrc_get_credentials(doc, "ftp.example.com", &login, &pass, &acct);
    printf("Exact lookup (ftp.example.com)   : rc=%d, login=\"%s\", pass=\"%s\", acct=\"%s\"\n",
           rc_cred,
           login != NULL ? login : "(null)",
           pass != NULL ? pass : "(null)",
           acct != NULL ? acct : "(null)");

    login = pass = acct = NULL;
    printf("Strict find (unknown.host)       : %s\n",
           netrc_find_machine(doc, "unknown.host") == NULL ? "NULL (no fallback)" : "FOUND");
    rc_cred = netrc_get_credentials(doc, "unknown.host", &login, &pass, &acct);
    printf("Fallback lookup (unknown.host)   : rc=%d, login=\"%s\", pass=\"%s\" (from default)\n",
           rc_cred,
           login != NULL ? login : "(null)",
           pass != NULL ? pass : "(null)");

    /* Inspect macdef macro attached to ftp.example.com */
    ftp = netrc_find_machine(doc, "ftp.example.com");
    macro_body = netrc_get_macdef(ftp, "init");
    printf("macdef \"init\" on ftp.example.com : %lu bytes\n",
           (unsigned long)(macro_body != NULL ? strlen(macro_body) : 0));

    /* Comment-preserving password rotation + adding/removing machines */
    (void)netrc_set_field(doc, ftp, NETRC_PASSWORD, "rotated_2026_pw");
    (void)netrc_set_machine(doc, "registry.local", "ci_bot", "tok_998877", NULL);
    (void)netrc_set_default(doc, "anon", "anon@example.com", NULL);
    rc_rm = netrc_remove_machine(doc, "legacy.internal");
    printf("Mutation: rotated ftp password, added registry.local, removed legacy.internal (rc=%d)\n",
           rc_rm);

    /* Round-trip serialization */
    ser = sbuf_init(512);
    if (ser != NULL && netrc_to_sbuf(doc, ser) == NETRC_OK) {
        printf("\nEdited .netrc serialized via netrc_to_sbuf() (%lu bytes):\n",
               (unsigned long)sbuf_len(ser));
        printf("----------------------------------------\n%s----------------------------------------\n",
               sbuf_cstr(ser));
    }
    sbuf_kill(ser);

    /* Synthetic malformed .netrc error test */
    {
        const char *bad_netrc = "machine \"unterminated.host\n  login bob\n";
        dom_tree *fail_doc;
        memset(&err, 0, sizeof(err));
        fail_doc = netrc_parse_str(bad_netrc, strlen(bad_netrc), NETRC_OPT_DEFAULT, &err);
        printf("[Synthetic test] netrc bad syntax: doc=%s, code=%d (UNCLOSED=%d) at line %lu, col %lu -> \"%s\"\n\n",
               fail_doc == NULL ? "NULL" : "NON-NULL",
               err.code, NETRC_ERR_UNCLOSED,
               (unsigned long)err.line, (unsigned long)err.col, err.msg);
        if (fail_doc != NULL) {
            netrc_kill(fail_doc);
        }
    }

    netrc_kill(doc);
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int netrc_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    char *netrc_buf = NULL;
    size_t netrc_len = 0;

    dom_tree *doc = NULL;
    netrc_error err;
    netrc_stats_ctx st;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 stage_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (input_file != NULL) {
        netrc_buf = slurp_file(input_file, &netrc_len);
        if (netrc_buf == NULL) {
            fprintf(stderr, "Error: cannot read .netrc file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)netrc_len);
    } else {
        netrc_buf = build_fallback_netrc(&netrc_len);
        if (netrc_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback .netrc.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: built-in sample .netrc (%lu bytes; pass a .netrc file as argv[1] to parse yours)\n\n",
               (unsigned long)netrc_len);
    }

    /* ======================================================================
     * PART 1: PARSE & SECRET-SAFE DOM INSPECTION
     * ====================================================================== */
    printf("=== Part 1: DOM .netrc Parse & Secret-Safe Inspection ===\n");
    memset(&err, 0, sizeof(err));
    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        doc = netrc_parse_file(input_file, NULL, NETRC_OPT_DEFAULT, &err);
    } else {
        doc = netrc_parse_str(netrc_buf, netrc_len, NETRC_OPT_DEFAULT, &err);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (doc == NULL) {
        fprintf(stderr, "netrc parse failed (code=%d) at line %lu, col %lu: %s\n",
                err.code, (unsigned long)err.line, (unsigned long)err.col, err.msg);
        rc = -1;
    }

    if (rc == 0 && doc != NULL) {
        netrc_node *root = netrc_root(doc);
        sbuf *ser_out;

        memset(&st, 0, sizeof(st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, netrc_stats_visitor, &st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu\n",
               (double)stage_us / 1000.0, (unsigned long)dom_size(doc));
        printf("DOM traverse tally : machines=%lu, default=%lu, logins=%lu, passwords=%lu, accounts=%lu, macdefs=%lu, comments=%lu, blanks=%lu\n\n",
               (unsigned long)st.machines,
               (unsigned long)st.defaults,
               (unsigned long)st.logins,
               (unsigned long)st.passwords,
               (unsigned long)st.accounts,
               (unsigned long)st.macdefs,
               (unsigned long)st.comments,
               (unsigned long)st.blanks);

        if (root != NULL) {
            printf("Parsed machine blocks (secrets redacted):\n");
            preview_netrc_machines(root);
        }

        if (dom_size(doc) <= 50) {
            printf("\nDOM tree diagram (netrc_dump_tree, mask_secrets=1):\n");
            netrc_dump_tree(doc, stdout, 1);
        }

        ser_out = sbuf_init(256);
        if (ser_out != NULL && netrc_to_sbuf(doc, ser_out) == NETRC_OK) {
            printf("\nSerialization via netrc_to_sbuf(): %lu bytes\n\n",
                   (unsigned long)sbuf_len(ser_out));
        }
        sbuf_kill(ser_out);

        netrc_kill(doc);
        doc = NULL;
    }

    /* ======================================================================
     * PART 2: CREDENTIAL LOOKUPS, FALLBACK, MACDEF & LIVE MUTATION
     * ====================================================================== */
    if (rc == 0 && demo_netrc_lookup_and_mutation() != 0) {
        rc = -1;
    }

    /* ======================================================================
     * PART 3: DOM PARSE (WITH SECURE WIPE) & SERIALIZE BENCHMARK
     * ====================================================================== */
    if (rc == 0 && netrc_len > 0) {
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

        iters = (size_t)(4194304UL / (unsigned long)(netrc_len > 0 ? netrc_len : 1));
        if (iters < 3) {
            iters = 3;
        } else if (iters > 500) {
            iters = 500;
        }
        total_mb = ((double)netrc_len * (double)iters) / (1024.0 * 1024.0);

        printf("=== Part 3: DOM .netrc Benchmark (%lu iterations x %lu bytes = %.2f MB) ===\n",
               (unsigned long)iters, (unsigned long)netrc_len, total_mb);

        /* Benchmark 1: netrc_parse_str + netrc_kill (with secret zeroing) */
        p_t0_ms = dg_dt_tick_count64();
        p_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            dom_tree *t = netrc_parse_str(netrc_buf, netrc_len, NETRC_OPT_DEFAULT, NULL);
            if (t == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(t);
            netrc_kill(t);
        }
        p_dt_ms = dg_dt_tick_count64() - p_t0_ms;
        p_dt_us = dg_dt_tick_us64() - p_t0_us;
        parse_ms = (double)p_dt_us / 1000.0;

        /* Benchmark 2: netrc_to_sbuf serialization */
        ser_doc = (rc == 0) ? netrc_parse_str(netrc_buf, netrc_len, NETRC_OPT_DEFAULT, NULL) : NULL;
        ser_buf = (ser_doc != NULL) ? sbuf_init(netrc_len + 64) : NULL;
        s_t0_ms = dg_dt_tick_count64();
        s_t0_us = dg_dt_tick_us64();
        if (ser_doc != NULL && ser_buf != NULL) {
            for (k = 0; k < iters; k++) {
                sbuf_clear(ser_buf);
                if (netrc_to_sbuf(ser_doc, ser_buf) != NETRC_OK) {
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
        netrc_kill(ser_doc);

        if (rc == 0) {
            double ser_mb = (double)ser_bytes / (1024.0 * 1024.0);
            printf("  DOM parse + wipe/free : %8.3f ms (%lu ms tick) | %7.2f MB/s (nodes=%lu)\n",
                   parse_ms, (unsigned long)p_dt_ms,
                   (parse_ms > 0.0) ? (total_mb / (parse_ms / 1000.0)) : 0.0,
                   (unsigned long)dom_sink);
            printf("  DOM serialize         : %8.3f ms (%lu ms tick) | %7.2f MB/s (bytes=%lu)\n",
                   ser_ms, (unsigned long)s_dt_ms,
                   (ser_ms > 0.0) ? (ser_mb / (ser_ms / 1000.0)) : 0.0,
                   (unsigned long)ser_bytes);
        }
    }

    free(netrc_buf);

    /* Release internal dom & sbuf slab pools cleanly (0 Valgrind leaks) */
    dom_pool_shutdown();
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] netrc_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return netrc_test(argc, argv);
}
#endif
