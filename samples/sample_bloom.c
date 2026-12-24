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
 * @file sample_bloom.c
 * @brief Beginner walkthrough and benchmark for the @c bloom probabilistic filter.
 *
 * Demonstrates:
 *  1. Web-crawler URL deduplication with automatic optimal sizing (bloom_init()
 *     for 10,000 URLs @ 1.0% false-positive rate): verifies zero false negatives,
 *     measures empirical false-positive rate against 10,000 unseen URLs, and
 *     compares Swamidass-Baldi cardinality estimation (bloom_est_count()).
 *  2. Sharded filter algebra: bloom_clone(), word-parallel bloom_union(),
 *     bloom_intersect(), bloom_clear(), and incompatible-geometry rejection.
 *  3. Throughput benchmark: 100,000 inserts and 100,000 membership probes.
 */

#include "libdglib.h"
#include "bloom.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Part 1: URL Deduplicator (10,000 URLs @ 1% Target FP Rate)
 * ========================================================================= */
static int bloom_part1_dedup(void)
{
    enum { N_ITEMS = 10000 };
    bloom_filter *bf;
    char key[64];
    unsigned long i;
    unsigned long false_neg;
    unsigned long false_pos;
    double emp_fp;
    int ok;

    printf("=== Part 1: Crawler URL Deduplicator (%d URLs @ 1.0%% Target FP) ===\n", N_ITEMS);
    ok = 1;

    bf = bloom_init((size_t)N_ITEMS, 0.01);
    if (bf == NULL) {
        return -1;
    }

    for (i = 0; i < (unsigned long)N_ITEMS; i++) {
        sprintf(key, "https://navdata.example.org/route/%06lu/chart.html", i);
        if (bloom_add_cstr(bf, key) != BLOOM_OK) {
            ok = 0;
        }
    }

    /* Guarantee: zero false negatives for every inserted URL */
    false_neg = 0;
    for (i = 0; i < (unsigned long)N_ITEMS; i++) {
        sprintf(key, "https://navdata.example.org/route/%06lu/chart.html", i);
        if (!bloom_check_cstr(bf, key)) {
            false_neg++;
        }
    }

    /* Measure empirical false-positive rate on 10,000 unseen URLs */
    false_pos = 0;
    for (i = 0; i < (unsigned long)N_ITEMS; i++) {
        sprintf(key, "https://unseen.example.net/page/%06lu/index.html", i);
        if (bloom_check_cstr(bf, key)) {
            false_pos++;
        }
    }
    emp_fp = (double)false_pos * 100.0 / (double)N_ITEMS;

    printf("  Optimal geometry : m=%lu bits (%.2f KiB), k=%u hashes\n",
           (unsigned long)bloom_bit_count(bf),
           (double)bloom_bit_count(bf) / (8.0 * 1024.0),
           bloom_hash_count(bf));
    printf("  Fill & estimates : popcount=%lu (%.1f%% full), est_count=%lu (actual=%d)\n",
           (unsigned long)bloom_popcount(bf),
           bloom_fill_ratio(bf) * 100.0,
           (unsigned long)bloom_est_count(bf), N_ITEMS);
    printf("  Accuracy         : false_neg=%lu (must be 0), false_pos=%lu/%d (%.2f%%, est=%.2f%%)\n",
           false_neg, false_pos, N_ITEMS, emp_fp, bloom_est_fp_rate(bf) * 100.0);

    if (false_neg != 0 || emp_fp > 2.5) {
        ok = 0;
    }

    bloom_kill(bf);
    printf("Deduplicator verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Sharded Filter Algebra (Clone, Union, Intersect, Clear & Guards)
 * ========================================================================= */
static int bloom_part2_algebra(void)
{
    bloom_filter *a;
    bloom_filter *b;
    bloom_filter *u;
    bloom_filter *inter;
    bloom_filter *incompat;
    int ok;

    printf("\n=== Part 2: Sharded Filter Union, Intersection & Guards ===\n");
    ok = 1;

    a = bloom_init_raw(2048, 5U);
    b = bloom_init_raw(2048, 5U);
    incompat = bloom_init_raw(4096, 5U);
    if (a == NULL || b == NULL || incompat == NULL) {
        bloom_kill(a); bloom_kill(b); bloom_kill(incompat);
        return -1;
    }

    bloom_add_cstr(a, "VTBS");
    bloom_add_cstr(a, "BKK");
    bloom_add_cstr(a, "GOMES");

    bloom_add_cstr(b, "GOMES");
    bloom_add_cstr(b, "SRT");
    bloom_add_cstr(b, "VTSP");

    u = bloom_clone(a);
    inter = bloom_clone(a);
    if (bloom_union(u, b) != BLOOM_OK ||
        bloom_intersect(inter, b) != BLOOM_OK ||
        bloom_union(u, incompat) != BLOOM_ERR_INVALID) {
        ok = 0;
    }

    printf("  Union (A|B) contains VTBS=%d, GOMES=%d, VTSP=%d (popcount=%lu)\n",
           bloom_check_cstr(u, "VTBS"), bloom_check_cstr(u, "GOMES"),
           bloom_check_cstr(u, "VTSP"), (unsigned long)bloom_popcount(u));
    printf("  Intersect (A&B) contains GOMES=%d (shared), VTBS=%d, VTSP=%d (popcount=%lu)\n",
           bloom_check_cstr(inter, "GOMES"), bloom_check_cstr(inter, "VTBS"),
           bloom_check_cstr(inter, "VTSP"), (unsigned long)bloom_popcount(inter));

    if (!bloom_check_cstr(u, "VTBS") || !bloom_check_cstr(u, "VTSP") ||
        !bloom_check_cstr(inter, "GOMES")) {
        ok = 0;
    }

    bloom_clear(u);
    if (bloom_popcount(u) != 0 || bloom_check_cstr(u, "VTBS") != 0) {
        ok = 0;
    }

    bloom_kill(a);
    bloom_kill(b);
    bloom_kill(u);
    bloom_kill(inter);
    bloom_kill(incompat);

    printf("Filter algebra verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Throughput Benchmark (100,000 Adds + 100,000 Probes)
 * ========================================================================= */
static int bloom_part3_benchmark(void)
{
    enum { N_BENCH = 100000 };
    bloom_filter *bf;
    unsigned long i;
    unsigned long hits;
    dg_dt_u64 t0;
    double ms_add;
    double ms_check;

    printf("\n=== Part 3: Throughput Benchmark (%d Binary Keys @ 1%% FP) ===\n", N_BENCH);

    bf = bloom_init((size_t)N_BENCH, 0.01);
    if (bf == NULL) {
        return -1;
    }

    t0 = dg_dt_tick_us64();
    for (i = 0; i < (unsigned long)N_BENCH; i++) {
        bloom_add(bf, &i, sizeof(i));
    }
    ms_add = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    hits = 0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < (unsigned long)N_BENCH; i++) {
        if (bloom_check(bf, &i, sizeof(i))) {
            hits++;
        }
    }
    ms_check = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  1. Add   100k keys (%.1f KiB RAM, k=%u) : %7.3f ms | %9.0f ops/s\n",
           (double)bloom_bit_count(bf) / (8.0 * 1024.0), bloom_hash_count(bf),
           ms_add, (ms_add > 0.0) ? ((double)N_BENCH * 1000.0 / ms_add) : 0.0);
    printf("  2. Check 100k keys (hits=%lu)         : %7.3f ms | %9.0f ops/s\n",
           hits, ms_check, (ms_check > 0.0) ? ((double)N_BENCH * 1000.0 / ms_check) : 0.0);

    bloom_kill(bf);
    return (hits == (unsigned long)N_BENCH) ? 0 : -1;
}

int bloom_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (bloom_part1_dedup() != 0) {
        rc = -1;
    }
    if (rc == 0 && bloom_part2_algebra() != 0) {
        rc = -1;
    }
    if (rc == 0 && bloom_part3_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] bloom_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return bloom_test(argc, argv);
}
#endif
