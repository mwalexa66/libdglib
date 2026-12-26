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
 * @file sample_htab.c
 * @brief Beginner sample & benchmark for standard (heap) vs tiered slab-pooled
 *        open-addressing hash tables (@c htab.c).
 *
 * Highlights:
 *  - Part 1: Standard (unpooled) @c htab walkthrough loading @c argv[1] via
 *            zero-copy @c dgfilemap (or built-in fallback pairs), bucket
 *            iteration (@c htab_first / @c htab_next), O(1) lookup/deletion,
 *            and @c user_ctx destructor telemetry.
 *  - Part 2: Unpooled benchmark creating, growing (`127 -> 257 -> 521`),
 *            searching, shrinking, and destroying 400 short-lived hash tables.
 *  - Part 3: Pooled @c htab_init_pooled() walkthrough + live
 *            @c htab_use_pool() migration (pool -> heap -> pool) with zero
 *            data loss.
 *  - Part 4: Pooled benchmark on the identical 400-table workload with speedup
 *            comparison and clean @c htab_pool_shutdown() teardown.
 */

#include "libdglib.h"
#include "htab.h"
#include "dgfilemap.h"
#include "dgstr.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HTAB_BENCH_TABLES 400
#define HTAB_BENCH_ITEMS  220

typedef struct htab_demo_ctx {
    size_t free_calls;
} htab_demo_ctx;

/* Destructor callback matching htab_free_fn (receives tbl->user_ctx) */
static void free_str_cb(void *ptr, void *user_ctx)
{
    htab_demo_ctx *ctx = (htab_demo_ctx *)user_ctx;

    if (ctx != NULL) {
        ctx->free_calls++;
    }
    dg_strfree((char *)ptr);
}

/*
 * Parse one mutable NUL-terminated line ("value_col   {guid_key}") and insert
 * it into the hash table keyed by the lowercased GUID string.
 */
static int parse_and_insert_line(htab *tbl, char *line,
                                 char *first_key_buf, size_t first_key_cap)
{
    char *saveptr = NULL;
    char *val_tok;
    char *key_tok;
    char *key_end;
    char *key_dup;
    char *val_dup;
    void *old_val = NULL;
    int rc;

    dg_strtrim(line);
    if (line[0] == '\0') {
        return 0;
    }

    val_tok = dg_strtok_r(line, " \t", &saveptr);
    key_tok = dg_strtok_r(NULL, " \t", &saveptr);
    if (val_tok == NULL || key_tok == NULL) {
        return 0;
    }

    if (key_tok[0] == '{') {
        key_tok++;
    }
    key_end = dg_strend(key_tok);
    if (key_end > key_tok && key_end[-1] == '}') {
        key_end[-1] = '\0';
    }
    dg_strlwr(key_tok);

    if (key_tok[0] == '\0' || val_tok[0] == '\0') {
        return 0;
    }

    key_dup = dg_strdup(key_tok);
    val_dup = dg_strdup(val_tok);
    if (key_dup == NULL || val_dup == NULL) {
        dg_strfree(key_dup);
        dg_strfree(val_dup);
        return -1;
    }

    rc = htab_insert(tbl, key_dup, val_dup, &old_val);
    if (rc < 0) {
        dg_strfree(key_dup);
        dg_strfree(val_dup);
        return -1;
    }
    if (rc == 1) {
        dg_strfree(key_dup);
        dg_strfree((char *)old_val);
    } else if (first_key_buf != NULL && first_key_buf[0] == '\0') {
        (void)dg_strlcpy(first_key_buf, key_dup, first_key_cap);
    }

    return 1;
}

static int load_from_filemap(htab *tbl, dg_filemap *fm,
                             char *first_key_buf, size_t first_key_cap)
{
    char stack_buf[1024];

    if (dg_mseek(fm, 0, SEEK_SET) != 0) {
        return -1;
    }

    while (!dg_meof(fm)) {
        const unsigned char *ptr = dg_mptr(fm);
        size_t rem = dg_mremaining(fm);
        const unsigned char *nl;
        size_t line_len;
        size_t advance;
        char *line_buf;
        int heap_tmp = 0;
        int rc;

        nl = (const unsigned char *)memchr(ptr, '\n', rem);
        if (nl != NULL) {
            line_len = (size_t)(nl - ptr);
            advance  = line_len + 1;
        } else {
            line_len = rem;
            advance  = rem;
        }

        if (line_len > 0 && ptr[line_len - 1] == '\r') {
            line_len--;
        }

        if (line_len < sizeof(stack_buf)) {
            if (line_len > 0) {
                memcpy(stack_buf, ptr, line_len);
            }
            stack_buf[line_len] = '\0';
            line_buf = stack_buf;
        } else {
            line_buf = dg_strndup((const char *)ptr, line_len);
            if (line_buf == NULL) {
                return -1;
            }
            heap_tmp = 1;
        }

        rc = parse_and_insert_line(tbl, line_buf, first_key_buf, first_key_cap);
        if (heap_tmp) {
            dg_strfree(line_buf);
        }
        if (rc < 0) {
            return -1;
        }

        if (dg_mskip(fm, advance) != 0) {
            break;
        }
    }

    return 0;
}

static int load_defaults(htab *tbl, char *first_key_buf, size_t first_key_cap)
{
    static const char *pairs[][2] = {
        { "1fae24b4-d47b-4e14-9cb4-e4078db7de4f", "_AltoCumulus58-1s" },
        { "44888dc4-e069-418a-9297-04a09df2d7af", "_AltoCumulus58-2s" },
        { "ed03bb6c-4724-4925-ba0c-6ae7e33d3ba5", "_AltoCumulus58-3s" },
        { "23a1062e-36f3-46a4-aa1a-abf565f9e3b3", "_altocumulus58-5s" },
        { "6e7cde84-e4cf-443b-83bc-229e73b675e4", "_altocumulus58-6s" }
    };
    size_t i;

    for (i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++) {
        char *k = dg_strdup(pairs[i][0]);
        char *v = dg_strdup(pairs[i][1]);
        if (k == NULL || v == NULL || htab_insert(tbl, k, v, NULL) < 0) {
            dg_strfree(k);
            dg_strfree(v);
            return -1;
        }
        if (i == 0 && first_key_buf != NULL) {
            (void)dg_strlcpy(first_key_buf, k, first_key_cap);
        }
    }
    return 0;
}

/* --------------------------------------------------------------------------
 * Integer-key callbacks for the unpooled vs pooled benchmark
 * -------------------------------------------------------------------------- */

static size_t hash_int_key(const void *key, void *user_ctx)
{
    unsigned long x = (unsigned long)(*(const int *)key);
    (void)user_ctx;
    x = ((x >> 16) ^ x) * 0x45d9f3bUL;
    x = ((x >> 16) ^ x) * 0x45d9f3bUL;
    x = (x >> 16) ^ x;
    return (size_t)x;
}

static int cmp_int_key(const void *a, const void *b, void *user_ctx)
{
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    (void)user_ctx;
    return (ia > ib) - (ia < ib);
}

static int run_htab_benchmark(int use_pool, double *out_ms, dg_dt_u64 *out_tick_ms)
{
    int keys[HTAB_BENCH_ITEMS];
    size_t t_idx;
    size_t i;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    volatile int sink = 0;

    for (i = 0; i < HTAB_BENCH_ITEMS; i++) {
        keys[i] = (int)((i * 73) + 19);
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    for (t_idx = 0; t_idx < HTAB_BENCH_TABLES; t_idx++) {
        htab *tbl = use_pool
            ? htab_init_pooled(0, hash_int_key, cmp_int_key)
            : htab_init(0, hash_int_key, cmp_int_key);
        if (tbl == NULL) {
            return -1;
        }

        /* Grow through prime tiers: 127 -> 257 -> 521 */
        for (i = 0; i < HTAB_BENCH_ITEMS; i++) {
            if (htab_insert(tbl, &keys[i], &keys[i], NULL) < 0) {
                htab_kill(tbl, NULL, NULL, NULL);
                return -1;
            }
        }

        /* Probe hits */
        for (i = 0; i < HTAB_BENCH_ITEMS; i += 2) {
            void *v = htab_search(tbl, &keys[i]);
            if (v != NULL) {
                sink += *(int *)v;
            }
        }

        /* Delete 85% to exercise tier auto-shrinking (521 -> 257 -> 127) */
        for (i = 0; i < (HTAB_BENCH_ITEMS * 85) / 100; i++) {
            (void)htab_delete(tbl, &keys[i], NULL);
        }

        htab_kill(tbl, NULL, NULL, NULL);
    }

    *out_tick_ms = dg_dt_tick_count64() - t0_ms;
    *out_ms = (double)(dg_dt_tick_us64() - t0_us) / 1000.0;
    (void)sink;
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int htab_test(int argc, char *argv[])
{
    const char *opt_file = (argc >= 2) ? argv[1] : NULL;
    dg_filemap *fm = NULL;
    htab *tbl = NULL;
    htab_demo_ctx ctx;
    char probe_key[128];
    ssize_t idx;
    size_t shown;
    double ms_unpooled = 0.0;
    double ms_pooled = 0.0;
    dg_dt_u64 tick_unpooled = 0;
    dg_dt_u64 tick_pooled = 0;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (opt_file != NULL) {
        fm = dg_mopen(opt_file);
        if (fm == NULL) {
            fprintf(stderr, "Error: cannot open/map file '%s'\n", opt_file);
            return -1;
        }
    }

    /* ======================================================================
     * PART 1: STANDARD (UNPOOLED HEAP) HASH TABLE WALKTHROUGH
     * ====================================================================== */
    printf("=== Part 1: Standard (Unpooled Heap) Hash Table Walkthrough ===\n");
    memset(&ctx, 0, sizeof(ctx));
    tbl = htab_init(16, NULL, NULL);
    if (tbl == NULL) {
        dg_mclose(fm);
        return -1;
    }
    tbl->user_ctx = &ctx;

    probe_key[0] = '\0';
    if (fm != NULL) {
        rc = load_from_filemap(tbl, fm, probe_key, sizeof(probe_key));
    } else {
        rc = load_defaults(tbl, probe_key, sizeof(probe_key));
    }
    if (rc != 0) {
        htab_kill(tbl, free_str_cb, free_str_cb, &ctx);
        dg_mclose(fm);
        return -1;
    }

    printf("Loaded %lu records (prime cap=%lu, is_pooled=%d).\n",
           (unsigned long)htab_size(tbl),
           (unsigned long)htab_capacity(tbl),
           htab_is_pooled(tbl));

    shown = 0;
    for (idx = htab_first(tbl); idx >= 0; idx = htab_next(tbl, idx)) {
        if (shown < 10) {
            printf("  [bucket %3ld] Key = %s, Value = %s\n",
                   (long)idx,
                   (const char *)htab_bucket_key(tbl, idx),
                   (const char *)htab_bucket_val(tbl, idx));
        }
        shown++;
    }
    if (shown > 10) {
        printf("  ... (%lu more buckets omitted)\n", (unsigned long)(shown - 10));
    }

    if (probe_key[0] != '\0') {
        const char *found_val = (const char *)htab_search(tbl, probe_key);
        void *removed_key = NULL;
        void *removed_val;

        printf("O(1) lookup : contains(\"%s\")=%d, search()=\"%s\"\n",
               probe_key, htab_contains(tbl, probe_key),
               found_val != NULL ? found_val : "(null)");

        removed_val = htab_delete(tbl, probe_key, &removed_key);
        printf("O(1) delete : removed \"%s\" -> \"%s\" (remaining=%lu, contains=%d)\n",
               removed_key != NULL ? (const char *)removed_key : "(null)",
               removed_val != NULL ? (const char *)removed_val : "(null)",
               (unsigned long)htab_size(tbl),
               htab_contains(tbl, probe_key));
        dg_strfree((char *)removed_key);
        dg_strfree((char *)removed_val);
    }

    htab_kill(tbl, free_str_cb, free_str_cb, &ctx);
    printf("After htab_kill(): user_ctx free_calls=%lu\n\n", (unsigned long)ctx.free_calls);

    /* ======================================================================
     * PART 2: UNPOOLED BENCHMARK
     * ====================================================================== */
    printf("=== Part 2: Unpooled Hash Table Benchmark (%d tables x %d keys) ===\n",
           HTAB_BENCH_TABLES, HTAB_BENCH_ITEMS);
    if (run_htab_benchmark(0, &ms_unpooled, &tick_unpooled) != 0) {
        dg_mclose(fm);
        return -1;
    }
    printf("  Unpooled (calloc/free)      : %8.3f ms (%lu ms tick)\n\n",
           ms_unpooled, (unsigned long)tick_unpooled);

    /* ======================================================================
     * PART 3: POOLED HASH TABLE WALKTHROUGH & LIVE MIGRATION
     * ====================================================================== */
    printf("=== Part 3: Pooled Hash Table Walkthrough & Live Migration ===\n");
    memset(&ctx, 0, sizeof(ctx));
    tbl = htab_init_pooled(16, NULL, NULL);
    if (tbl == NULL) {
        dg_mclose(fm);
        htab_pool_shutdown();
        return -1;
    }
    tbl->user_ctx = &ctx;

    probe_key[0] = '\0';
    if (fm != NULL) {
        rc = load_from_filemap(tbl, fm, probe_key, sizeof(probe_key));
    } else {
        rc = load_defaults(tbl, probe_key, sizeof(probe_key));
    }
    if (rc != 0) {
        htab_kill(tbl, free_str_cb, free_str_cb, &ctx);
        dg_mclose(fm);
        htab_pool_shutdown();
        return -1;
    }

    printf("Pooled table ready : size=%lu, cap=%lu, is_pooled=%d, buf_pooled=%d\n",
           (unsigned long)htab_size(tbl),
           (unsigned long)htab_capacity(tbl),
           htab_is_pooled(tbl),
           tbl->buf_pooled);

    /* Live migration: pool -> heap -> pool with zero data loss */
    (void)htab_use_pool(tbl, 0);
    printf("Migrated to heap   : is_pooled=%d, buf_pooled=%d, search(\"%s\")=\"%s\"\n",
           htab_is_pooled(tbl), tbl->buf_pooled, probe_key,
           (const char *)htab_search(tbl, probe_key));

    (void)htab_use_pool(tbl, 1);
    printf("Migrated to pool   : is_pooled=%d, buf_pooled=%d, search(\"%s\")=\"%s\"\n\n",
           htab_is_pooled(tbl), tbl->buf_pooled, probe_key,
           (const char *)htab_search(tbl, probe_key));

    htab_kill(tbl, free_str_cb, free_str_cb, &ctx);
    dg_mclose(fm);

    /* ======================================================================
     * PART 4: POOLED BENCHMARK & SPEEDUP
     * ====================================================================== */
    printf("=== Part 4: Pooled Hash Table Benchmark (%d tables x %d keys) ===\n",
           HTAB_BENCH_TABLES, HTAB_BENCH_ITEMS);
    if (run_htab_benchmark(1, &ms_pooled, &tick_pooled) != 0) {
        htab_pool_shutdown();
        return -1;
    }
    printf("  Pooled   (prime slab tiers) : %8.3f ms (%lu ms tick)\n",
           ms_pooled, (unsigned long)tick_pooled);
    if (ms_pooled > 0.0) {
        printf("  Speedup  (unpooled / pooled): %.2fx\n",
               ms_unpooled / ms_pooled);
    }

    /* Release all internal htab slab pool chunks cleanly (0 Valgrind leaks) */
    htab_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] htab_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return 0;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return htab_test(argc, argv);
}
#endif
