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
 * @file sample_btree.c
 * @brief Beginner walkthrough and benchmark for the @c btree high-fanout B-Tree.
 *
 * Demonstrates:
 *  1. **Indexing a memory-mapped file with @c btree + @c dgfilemap**:
 *     Generates a 5,000-record variable-length data file, scans it once to
 *     build an Order-16 B-Tree mapping record keys -> exact file byte offsets
 *     (tree height = 3!), then performs instant O(log_t n) random-access
 *     record fetches via dg_mseek() and sorted range scans via btree_range().
 *  2. Full CLRS B-Tree mutation & deletion stress test (minimum degree t = 3
 *     to trigger maximal splits, borrows, merges, and root shrinkage): 1,000
 *     shuffled inserts, upsert, extract, 800 deletions, and @c user_ctx
 *     destructor accounting.
 *  3. Throughput benchmark (50,000 shuffled inserts, 50,000 lookups, 10,000
 *     deletions, and 1,000 range queries at t = 16).
 */

#include "libdglib.h"
#include "btree.h"
#include "dgfilemap.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BT_TMP_DATAFILE "sample_btree_records.dat"

typedef struct bt_str_ctx {
    unsigned long cmp_calls;
    unsigned long free_calls;
} bt_str_ctx;

static char *bt_dup_str(const char *s, size_t len)
{
    char *out = (char *)malloc(len + 1);
    if (out != NULL) {
        memcpy(out, s, len);
        out[len] = '\0';
    }
    return out;
}

static int bt_str_cmp(const void *a, const void *b, void *user_ctx)
{
    bt_str_ctx *st = (bt_str_ctx *)user_ctx;
    if (st != NULL) {
        st->cmp_calls++;
    }
    return strcmp((const char *)a, (const char *)b);
}

static void bt_key_only_free(void *key, void *val, void *user_ctx)
{
    bt_str_ctx *st = (bt_str_ctx *)user_ctx;
    (void)val;
    if (st != NULL) {
        st->free_calls++;
    }
    free(key);
}

typedef struct bt_file_range_ctx {
    dg_filemap   *fm;
    unsigned long shown;
    unsigned long total;
} bt_file_range_ctx;

static int bt_file_range_cb(void *key, void *val, void *user_ctx)
{
    bt_file_range_ctx *ctx = (bt_file_range_ctx *)user_ctx;
    size_t offset = (size_t)val;

    ctx->total++;
    if (ctx->shown < 4UL && dg_mseek(ctx->fm, (dg_s64)offset, SEEK_SET) == 0) {
        const char *rec = dg_mgetcstr(ctx->fm, NULL);
        if (rec != NULL) {
            printf("    key=\"%s\" @ offset=%6lu -> \"%s\"\n",
                   (const char *)key, (unsigned long)offset, rec);
            ctx->shown++;
        }
    }
    return 0;
}

/* =========================================================================
 * Part 1: Indexing a Memory-Mapped File with btree + dgfilemap
 * ========================================================================= */
static int bt_part1_file_index(void)
{
    enum { N_RECS = 5000 };
    FILE *fp;
    dg_filemap *fm;
    btree *idx;
    unsigned long i;
    char line[128];
    const char *probes[3] = { "WPT00042", "WPT02500", "WPT04999" };
    void *min_k;
    void *max_k;
    bt_file_range_ctx rctx;
    dg_dt_u64 t0;
    double ms_build;
    int ok;

    printf("=== Part 1: File Indexing with btree (t=16) + dgfilemap ===\n");
    ok = 1;

    /* Generate a 5,000-record NUL-delimited data file in shuffled key order */
    fp = fopen(BT_TMP_DATAFILE, "wb");
    if (fp == NULL) {
        printf("ERROR: cannot create %s\n", BT_TMP_DATAFILE);
        return -1;
    }
    for (i = 0; i < (unsigned long)N_RECS; i++) {
        unsigned long id = (i * 1999UL + 37UL) % (unsigned long)N_RECS;
        int n = sprintf(line, "WPT%05lu|lat=%02lu.%03luN|lon=%03lu.%03luE|FL%03lu",
                        id, 8UL + (id % 12UL), id % 1000UL,
                        98UL + (id % 7UL), (id * 7UL) % 1000UL,
                        200UL + (id % 21UL) * 10UL);
        fwrite(line, 1, (size_t)n + 1, fp); /* include NUL separator */
    }
    fclose(fp);

    fm = dg_mopen(BT_TMP_DATAFILE);
    if (fm == NULL) {
        (void)remove(BT_TMP_DATAFILE);
        return -1;
    }

    idx = btree_init(16, bt_str_cmp, bt_key_only_free);
    if (idx == NULL) {
        dg_mclose(fm);
        (void)remove(BT_TMP_DATAFILE);
        return -1;
    }

    /* Single pass over mapped file: index key ("WPTxxxxx") -> exact byte offset */
    t0 = dg_dt_tick_us64();
    while (!dg_meof(fm)) {
        size_t rec_off = dg_mtell(fm);
        const char *rec = dg_mgetcstr(fm, NULL);
        const char *sep;
        if (rec == NULL) {
            break;
        }
        sep = strchr(rec, '|');
        if (sep != NULL) {
            char *k = bt_dup_str(rec, (size_t)(sep - rec));
            if (btree_insert(idx, k, (void *)rec_off) != BTREE_OK) {
                free(k);
                ok = 0;
                break;
            }
        }
    }
    ms_build = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    btree_min(idx, &min_k, NULL);
    btree_max(idx, &max_k, NULL);
    printf("  Indexed %lu records (%lu bytes) in %.3f ms -> height=%d, min=%s, max=%s\n",
           (unsigned long)btree_size(idx), (unsigned long)dg_msize(fm),
           ms_build, btree_height(idx), (const char *)min_k, (const char *)max_k);
    if (btree_size(idx) != (size_t)N_RECS || btree_height(idx) > 4) {
        ok = 0;
    }

    /* Direct random-access record fetch via B-Tree offset -> dg_mseek() */
    printf("  Random-access indexed lookups (zero file scan):\n");
    for (i = 0; i < 3; i++) {
        void *off_ptr = NULL;
        if (!btree_lookup(idx, probes[i], NULL, &off_ptr)) {
            ok = 0;
        } else {
            size_t off = (size_t)off_ptr;
            const char *rec;
            dg_mseek(fm, (dg_s64)off, SEEK_SET);
            rec = dg_mgetcstr(fm, NULL);
            printf("    lookup(\"%s\") -> offset=%6lu -> \"%s\"\n",
                   probes[i], (unsigned long)off, (rec != NULL) ? rec : "(err)");
            if (rec == NULL || strncmp(rec, probes[i], 8) != 0) {
                ok = 0;
            }
        }
    }

    /* Sorted range scan directly resolving file offsets */
    rctx.fm    = fm;
    rctx.shown = 0;
    rctx.total = 0;
    printf("  Sorted btree_range([WPT01000..WPT01009]) (first 4 shown):\n");
    btree_range(idx, "WPT01000", "WPT01009", bt_file_range_cb, &rctx);
    printf("  Range total matched: %lu records (expected 10)\n", rctx.total);
    if (rctx.total != 10UL) {
        ok = 0;
    }

    btree_kill(idx, NULL);
    dg_mclose(fm);
    (void)remove(BT_TMP_DATAFILE);

    printf("File index verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: CLRS Split / Borrow / Merge Deletion Stress (Small Degree t = 3)
 * ========================================================================= */
static int bt_intptr_cmp(const void *a, const void *b, void *user_ctx)
{
    size_t ua = (size_t)a;
    size_t ub = (size_t)b;
    (void)user_ctx;
    return (ua < ub) ? -1 : ((ua > ub) ? 1 : 0);
}

static void bt_val_free_counter(void *key, void *val, void *user_ctx)
{
    unsigned long *freed = (unsigned long *)user_ctx;
    (void)key;
    if (freed != NULL) {
        (*freed)++;
    }
    free(val);
}

typedef struct bt_order_chk {
    size_t        prev;
    unsigned long count;
    int           sorted;
} bt_order_chk;

static int bt_order_cb(void *key, void *val, void *user_ctx)
{
    bt_order_chk *c = (bt_order_chk *)user_ctx;
    size_t k = (size_t)key;
    (void)val;
    if (c->count > 0 && k <= c->prev) {
        c->sorted = 0;
    }
    c->prev = k;
    c->count++;
    return 0;
}

static int bt_part2_delete_stress(void)
{
    enum { N_STRESS = 1000 };
    btree *bt;
    unsigned long freed_count;
    size_t i;
    void *old_v;
    void *ext_v;
    bt_order_chk chk;
    int ok;

    printf("\n=== Part 2: Full CLRS Split/Borrow/Merge Stress Test (t = 3) ===\n");
    ok = 1;
    freed_count = 0;

    bt = btree_init(3, bt_intptr_cmp, bt_val_free_counter);
    if (bt == NULL) {
        return -1;
    }
    bt->user_ctx = &freed_count;

    /* Insert 1,000 shuffled keys with heap-allocated int values */
    for (i = 0; i < (size_t)N_STRESS; i++) {
        size_t k = ((i * 523UL) % (size_t)N_STRESS) + 1;
        int *v = (int *)malloc(sizeof(int));
        *v = (int)(k * 10);
        if (btree_insert(bt, (void *)k, v) != BTREE_OK) {
            free(v);
            ok = 0;
        }
    }

    /* Upsert key 500 */
    {
        int *nv = (int *)malloc(sizeof(int));
        *nv = 99999;
        old_v = NULL;
        if (btree_upsert(bt, (void *)500, nv, &old_v) != BTREE_UPDATED ||
            old_v == NULL || *(int *)old_v != 5000) {
            ok = 0;
        }
        free(old_v);
    }

    /* Extract key 250 without calling free_fn */
    ext_v = NULL;
    if (!btree_extract(bt, (void *)250, NULL, &ext_v) || ext_v == NULL || *(int *)ext_v != 2500) {
        ok = 0;
    }
    free(ext_v);

    /* Delete 799 keys in pseudo-random order to trigger all borrow/merge/root-shrink cases */
    for (i = 0; i < 800; i++) {
        size_t k = ((i * 317UL) % (size_t)N_STRESS) + 1;
        if (k == 250) {
            continue;
        }
        if (btree_delete(bt, (void *)k) != 1) {
            ok = 0;
        }
    }

    chk.prev   = 0;
    chk.count  = 0;
    chk.sorted = 1;
    btree_foreach(bt, 0, bt_order_cb, &chk);
    if (!chk.sorted || chk.count != btree_size(bt)) {
        ok = 0;
    }

    printf("  After 1000 inserts, 1 upsert, 1 extract, ~800 deletes: size=%lu, height=%d, sorted=%d\n",
           (unsigned long)btree_size(bt), btree_height(bt), chk.sorted);

    btree_kill(bt, NULL);
    printf("  user_ctx destructor calls: %lu (+1 extracted = %lu total, expected %d)\n",
           freed_count, freed_count + 1UL, N_STRESS);
    if (freed_count + 1UL != (unsigned long)N_STRESS) {
        ok = 0;
    }

    printf("CLRS delete stress verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Throughput Benchmark (50,000 Keys, t = 16)
 * ========================================================================= */
static int bt_range_sum_cb(void *key, void *val, void *user_ctx)
{
    unsigned long *acc = (unsigned long *)user_ctx;
    (void)val;
    *acc += (unsigned long)((size_t)key & 0xFFUL);
    return 0;
}

static int bt_part3_benchmark(void)
{
    enum { N_BENCH = 50000 };
    btree *bt;
    size_t i;
    size_t hits;
    size_t dels;
    unsigned long range_acc;
    dg_dt_u64 t0;
    double ms_insert;
    double ms_lookup;
    double ms_range;
    double ms_delete;
    int ok;

    printf("\n=== Part 3: Throughput Benchmark (%d Keys, Order t = 16) ===\n", N_BENCH);
    ok = 1;

    bt = btree_init(16, bt_intptr_cmp, NULL);
    if (bt == NULL) {
        return -1;
    }

    t0 = dg_dt_tick_us64();
    for (i = 0; i < (size_t)N_BENCH; i++) {
        size_t k = ((i * 2654435761UL) % (size_t)N_BENCH) + 1;
        btree_insert(bt, (void *)k, (void *)i);
    }
    ms_insert = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    hits = 0;
    t0 = dg_dt_tick_us64();
    for (i = 1; i <= (size_t)N_BENCH; i++) {
        if (btree_contains(bt, (void *)i)) {
            hits++;
        }
    }
    ms_lookup = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    range_acc = 0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < 1000; i++) {
        size_t lo = (i * 45) + 1;
        size_t hi = lo + 49;
        btree_range(bt, (void *)lo, (void *)hi, bt_range_sum_cb, &range_acc);
    }
    ms_range = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    dels = 0;
    t0 = dg_dt_tick_us64();
    for (i = 1; i <= 10000; i++) {
        if (btree_delete(bt, (void *)(i * 5))) {
            dels++;
        }
    }
    ms_delete = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    if (hits != (size_t)N_BENCH || dels != 10000 || btree_size(bt) != (size_t)(N_BENCH - 10000)) {
        ok = 0;
    }

    printf("  1. Insert 50k keys     : %7.3f ms | %9.0f ops/s (height=%d)\n",
           ms_insert, (ms_insert > 0.0) ? ((double)N_BENCH * 1000.0 / ms_insert) : 0.0,
           btree_height(bt));
    printf("  2. Lookup 50k keys     : %7.3f ms | %9.0f ops/s (hits=%lu)\n",
           ms_lookup, (ms_lookup > 0.0) ? ((double)N_BENCH * 1000.0 / ms_lookup) : 0.0,
           (unsigned long)hits);
    printf("  3. 1k x 50-key ranges  : %7.3f ms | %9.0f ranges/s (acc=%lu)\n",
           ms_range, (ms_range > 0.0) ? (1000.0 * 1000.0 / ms_range) : 0.0,
           range_acc & 0xFFFFUL);
    printf("  4. Delete 10k keys     : %7.3f ms | %9.0f ops/s (rem=%lu)\n",
           ms_delete, (ms_delete > 0.0) ? (10000.0 * 1000.0 / ms_delete) : 0.0,
           (unsigned long)btree_size(bt));

    btree_kill(bt, NULL);
    return ok ? 0 : -1;
}

int btree_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (bt_part1_file_index() != 0) {
        rc = -1;
    }
    if (rc == 0 && bt_part2_delete_stress() != 0) {
        rc = -1;
    }
    if (rc == 0 && bt_part3_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] btree_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return btree_test(argc, argv);
}
#endif
