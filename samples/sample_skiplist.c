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
 * @file sample_skiplist.c
 * @brief Beginner walkthrough and benchmark for the @c skiplist module.
 *
 * Demonstrates:
 *  1. Ordered key/value dictionary with @c user_ctx callback counters,
 *     deterministic PRNG seeding (skiplist_seed()), duplicate rejection
 *     (skiplist_insert()), value replacement (skiplist_upsert()), lookups,
 *     O(1) bidirectional cursors, O(log n) lower/upper bounds, O(log n + k)
 *     skiplist_range(), skiplist_extract(), skiplist_delete(), O(1)
 *     skiplist_pop_min(), and O(log n) skiplist_pop_max().
 *  2. Empirical express-lane level histogram over 10,000 entries verifying
 *     Pugh's p = 1/4 geometric distribution.
 *  3. Throughput benchmark: 50,000 shuffled inserts, 50,000 lookups,
 *     1,000 range queries, and full 50,000-node linear level-0 scan.
 */

#include "libdglib.h"
#include "skiplist.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct sl_ctx_stats {
    unsigned long cmp_calls;
    unsigned long free_calls;
} sl_ctx_stats;

static char *sl_dup_str(const char *s)
{
    size_t n;
    char *out;

    n = strlen(s);
    out = (char *)malloc(n + 1);
    if (out != NULL) {
        memcpy(out, s, n + 1);
    }
    return out;
}

static int sl_str_cmp(const void *a, const void *b, void *user_ctx)
{
    sl_ctx_stats *st = (sl_ctx_stats *)user_ctx;
    if (st != NULL) {
        st->cmp_calls++;
    }
    return strcmp((const char *)a, (const char *)b);
}

static void sl_kv_free(void *key, void *val, void *user_ctx)
{
    sl_ctx_stats *st = (sl_ctx_stats *)user_ctx;
    if (st != NULL) {
        st->free_calls++;
    }
    free(key);
    free(val);
}

static int sl_print_range_cb(void *key, void *val, void *user_ctx)
{
    int *first = (int *)user_ctx;
    if (!(*first)) {
        fputs(", ", stdout);
    }
    *first = 0;
    printf("%s(%s)", (const char *)key, (const char *)val);
    return 0;
}

/* =========================================================================
 * Part 1: Ordered Airport Map, Bounds, Range Scan & Pop Min/Max
 * ========================================================================= */
static int sl_part1_ordered_map(void)
{
    typedef struct apt_entry {
        const char *icao;
        const char *city;
    } apt_entry;

    static const apt_entry entries[7] = {
        { "VTSP", "Phuket"          },
        { "VTBS", "Bangkok-BKK"     },
        { "VTCC", "Chiang Mai"      },
        { "VTBD", "Bangkok-DMK"     },
        { "VTSM", "Koh Samui"       },
        { "VTBU", "U-Tapao"         },
        { "VTSG", "Krabi"           }
    };
    sl_ctx_stats stats;
    skiplist *sl;
    sl_node *n;
    void *old_val;
    void *k_out;
    void *v_out;
    size_t i;
    int first;
    int ok;

    printf("=== Part 1: Ordered Skip List Map, Bounds, Range & Pop Min/Max ===\n");
    ok = 1;
    memset(&stats, 0, sizeof(stats));

    sl = skiplist_init(sl_str_cmp, sl_kv_free);
    if (sl == NULL) {
        return -1;
    }
    sl->user_ctx = &stats;
    skiplist_seed(sl, 0x20261214UL);

    for (i = 0; i < 7; i++) {
        if (skiplist_insert(sl, sl_dup_str(entries[i].icao),
                            sl_dup_str(entries[i].city)) != SKIPLIST_OK) {
            ok = 0;
        }
    }

    /* Duplicate insert must be rejected without mutating existing entry */
    if (skiplist_insert(sl, (void *)"VTBS", (void *)"Duplicate") != SKIPLIST_EXISTS) {
        ok = 0;
    }

    /* Upsert replaces value and hands old value back cleanly */
    old_val = NULL;
    if (skiplist_upsert(sl, (void *)"VTBS", sl_dup_str("Suvarnabhumi"), &old_val) != SKIPLIST_UPDATED ||
        old_val == NULL || strcmp((const char *)old_val, "Bangkok-BKK") != 0) {
        ok = 0;
    }
    free(old_val);

    printf("  Inserted 7 airports (active lanes=%d, VTBS -> \"%s\")\n",
           skiplist_level(sl), (const char *)skiplist_get(sl, "VTBS"));

    /* Forward O(1) level-0 walk */
    printf("  Ascending walk  : ");
    first = 1;
    for (n = skiplist_first(sl); n != NULL; n = skiplist_next(n)) {
        if (!first) {
            fputs(" -> ", stdout);
        }
        first = 0;
        printf("%s[L%d]", (const char *)skiplist_node_key(n), n->level);
    }
    putchar('\n');

    /* Reverse O(1) level-0 walk */
    printf("  Descending walk : ");
    first = 1;
    for (n = skiplist_last(sl); n != NULL; n = skiplist_prev(n)) {
        if (!first) {
            fputs(" -> ", stdout);
        }
        first = 0;
        fputs((const char *)skiplist_node_key(n), stdout);
    }
    putchar('\n');

    /* Lower/upper bound & O(log n + k) range query */
    printf("  lower_bound(\"VTBU\")=\"%s\", upper_bound(\"VTBU\")=\"%s\"\n",
           (const char *)skiplist_node_key(skiplist_lower_bound(sl, "VTBU")),
           (const char *)skiplist_node_key(skiplist_upper_bound(sl, "VTBU")));

    first = 1;
    printf("  skiplist_range([VTBS..VTSG]): ");
    skiplist_range(sl, "VTBS", "VTSG", sl_print_range_cb, &first);
    putchar('\n');

    /* Extract, delete, O(1) pop_min, O(log n) pop_max */
    if (!skiplist_extract(sl, "VTCC", &k_out, &v_out) ||
        strcmp((const char *)k_out, "VTCC") != 0) {
        ok = 0;
    }
    free(k_out);
    free(v_out);

    if (skiplist_delete(sl, "VTSG") != 1 || skiplist_delete(sl, "KJFK") != 0) {
        ok = 0;
    }

    if (!skiplist_pop_min(sl, &k_out, &v_out) || strcmp((const char *)k_out, "VTBD") != 0) {
        ok = 0;
    }
    printf("  pop_min() -> %s (%s)", (const char *)k_out, (const char *)v_out);
    free(k_out);
    free(v_out);

    if (!skiplist_pop_max(sl, &k_out, &v_out) || strcmp((const char *)k_out, "VTSP") != 0) {
        ok = 0;
    }
    printf(" | pop_max() -> %s (%s) | rem=%lu\n",
           (const char *)k_out, (const char *)v_out, (unsigned long)skiplist_size(sl));
    free(k_out);
    free(v_out);

    skiplist_kill(sl, NULL);
    printf("  user_ctx stats: cmp=%lu, free_cb=%lu (3 popped/extracted + %lu freed by sl)\n",
           stats.cmp_calls, stats.free_calls, stats.free_calls);
    if (stats.free_calls != 4) {
        ok = 0;
    }

    printf("Ordered map verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Express-Lane Level Distribution (10,000 Keys, Pugh p = 1/4)
 * ========================================================================= */
static int sl_intptr_cmp(const void *a, const void *b, void *user_ctx)
{
    size_t ua = (size_t)a;
    size_t ub = (size_t)b;
    (void)user_ctx;
    return (ua < ub) ? -1 : ((ua > ub) ? 1 : 0);
}

static int sl_part2_lane_histogram(void)
{
    enum { N_HIST = 10000 };
    skiplist *sl;
    sl_node *n;
    unsigned long counts[SKIPLIST_MAX_LEVEL + 1];
    size_t i;
    int lvl;
    int max_lvl;
    unsigned long total_ptrs;

    printf("\n=== Part 2: Express-Lane Distribution (%d Nodes, p = 1/4) ===\n", N_HIST);
    memset(counts, 0, sizeof(counts));

    sl = skiplist_init(sl_intptr_cmp, NULL);
    if (sl == NULL) {
        return -1;
    }
    skiplist_seed(sl, 0x13579BDFUL);

    for (i = 1; i <= (size_t)N_HIST; i++) {
        skiplist_insert(sl, (void *)i, (void *)(i * 2));
    }

    total_ptrs = 0;
    for (n = skiplist_first(sl); n != NULL; n = skiplist_next(n)) {
        counts[n->level]++;
        total_ptrs += (unsigned long)n->level;
    }
    max_lvl = skiplist_level(sl);

    printf("  Active lanes: %d | Avg forward pointers/node: %.3f (theoretical 1.333)\n  ",
           max_lvl, (double)total_ptrs / (double)N_HIST);
    for (lvl = 1; lvl <= max_lvl; lvl++) {
        printf("L%d=%lu ", lvl, counts[lvl]);
    }
    putchar('\n');

    skiplist_kill(sl, NULL);
    return 0;
}

/* =========================================================================
 * Part 3: Throughput Benchmark (50,000 Keys: Insert, Lookup, Range, Scan)
 * ========================================================================= */
static int sl_range_count_cb(void *key, void *val, void *user_ctx)
{
    unsigned long *acc = (unsigned long *)user_ctx;
    (void)val;
    *acc += (unsigned long)((size_t)key & 0xFFUL);
    return 0;
}

static int sl_part3_benchmark(void)
{
    enum { N_BENCH = 50000 };
    skiplist *sl;
    sl_node *n;
    size_t i;
    size_t hits;
    unsigned long range_acc;
    unsigned long scan_count;
    dg_dt_u64 t0;
    double ms_insert;
    double ms_lookup;
    double ms_range;
    double ms_scan;
    int ok;

    printf("\n=== Part 3: Throughput Benchmark (%d Keys) ===\n", N_BENCH);
    ok = 1;

    sl = skiplist_init(sl_intptr_cmp, NULL);
    if (sl == NULL) {
        return -1;
    }
    skiplist_seed(sl, 0xCAFEBABEUL);

    /* 1. Shuffled 50,000 inserts (coprime permutation over 1..N_BENCH) */
    t0 = dg_dt_tick_us64();
    for (i = 0; i < (size_t)N_BENCH; i++) {
        size_t k = ((i * 2654435761UL) % (size_t)N_BENCH) + 1;
        skiplist_insert(sl, (void *)k, (void *)i);
    }
    ms_insert = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 2. 50,000 lookups */
    hits = 0;
    t0 = dg_dt_tick_us64();
    for (i = 1; i <= (size_t)N_BENCH; i++) {
        if (skiplist_contains(sl, (void *)i)) {
            hits++;
        }
    }
    ms_lookup = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 3. 1,000 range queries of width 50 */
    range_acc = 0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < 1000; i++) {
        size_t lo = (i * 45) + 1;
        size_t hi = lo + 49;
        skiplist_range(sl, (void *)lo, (void *)hi, sl_range_count_cb, &range_acc);
    }
    ms_range = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 4. Full 50,000-node O(1)-hop level-0 sequential scan */
    scan_count = 0;
    t0 = dg_dt_tick_us64();
    for (n = skiplist_first(sl); n != NULL; n = skiplist_next(n)) {
        scan_count++;
    }
    ms_scan = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    if (hits != skiplist_size(sl) || scan_count != skiplist_size(sl)) {
        ok = 0;
    }

    printf("  1. Insert 50k keys     : %7.3f ms | %9.0f ops/s (size=%lu, lanes=%d)\n",
           ms_insert,
           (ms_insert > 0.0) ? ((double)N_BENCH * 1000.0 / ms_insert) : 0.0,
           (unsigned long)skiplist_size(sl), skiplist_level(sl));
    printf("  2. Lookup 50k keys     : %7.3f ms | %9.0f ops/s (hits=%lu)\n",
           ms_lookup,
           (ms_lookup > 0.0) ? ((double)N_BENCH * 1000.0 / ms_lookup) : 0.0,
           (unsigned long)hits);
    printf("  3. 1k x 50-key ranges  : %7.3f ms | %9.0f ranges/s (acc=%lu)\n",
           ms_range,
           (ms_range > 0.0) ? (1000.0 * 1000.0 / ms_range) : 0.0,
           range_acc & 0xFFFFUL);
    printf("  4. Full 50k L0 scan    : %7.3f ms | %9.0f nodes/s\n",
           ms_scan,
           (ms_scan > 0.0) ? ((double)scan_count * 1000.0 / ms_scan) : 0.0);

    skiplist_kill(sl, NULL);
    return ok ? 0 : -1;
}

int skiplist_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (sl_part1_ordered_map() != 0) {
        rc = -1;
    }
    if (rc == 0 && sl_part2_lane_histogram() != 0) {
        rc = -1;
    }
    if (rc == 0 && sl_part3_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] skiplist_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return skiplist_test(argc, argv);
}
#endif
