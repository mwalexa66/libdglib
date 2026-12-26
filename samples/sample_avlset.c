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
 * @file sample_avlset.c
 * @brief Beginner walkthrough and benchmark for the @c avlset ordered set module.
 *
 * Demonstrates:
 *  1. Owning string set with deep copy/free hooks and @c user_ctx call counting:
 *     avlset_add_copy(), duplicate rejection (AVLSET_EXISTS), avlset_contains(),
 *     avlset_find(), avlset_extract(), avlset_remove(), avlset_min/max(),
 *     avlset_lower_bound(), avlset_upper_bound(), bidirectional cursors,
 *     avlset_foreach(), and O(log n + k) avlset_range().
 *  2. Full mathematical set algebra & relations on airport/waypoint sets:
 *     avlset_union(), avlset_intersection(), avlset_difference(),
 *     avlset_sym_diff(), avlset_clone(), avlset_equals(), avlset_is_subset(),
 *     avlset_is_proper_subset(), avlset_is_superset(), avlset_is_disjoint().
 *  3. In-place set mutation algebra: avlset_update_union(),
 *     avlset_update_intersection(), and avlset_update_difference().
 *  4. Throughput benchmark: 50,000 inserts, 50,000 lookups, and linear-time
 *     sorted-merge union / intersection / difference across two 25,000-element
 *     sets.
 */

#include "libdglib.h"
#include "avlset.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct set_stats_ctx {
    unsigned long cmp_calls;
    unsigned long copy_calls;
    unsigned long free_calls;
} set_stats_ctx;

static int str_set_cmp(const void *a, const void *b, void *user_ctx)
{
    set_stats_ctx *st = (set_stats_ctx *)user_ctx;
    if (st != NULL) {
        st->cmp_calls++;
    }
    return strcmp((const char *)a, (const char *)b);
}

static void *str_set_copy(const void *elem, void *user_ctx)
{
    set_stats_ctx *st = (set_stats_ctx *)user_ctx;
    const char *src = (const char *)elem;
    size_t len;
    char *dup;

    if (st != NULL) {
        st->copy_calls++;
    }
    len = strlen(src);
    dup = (char *)malloc(len + 1);
    if (dup != NULL) {
        memcpy(dup, src, len + 1);
    }
    return dup;
}

static void str_set_free(void *elem, void *user_ctx)
{
    set_stats_ctx *st = (set_stats_ctx *)user_ctx;
    if (st != NULL) {
        st->free_calls++;
    }
    free(elem);
}

static int print_str_elem(void *elem, void *user_ctx)
{
    int *first = (int *)user_ctx;
    if (!(*first)) {
        fputs(", ", stdout);
    }
    *first = 0;
    fputs((const char *)elem, stdout);
    return 0;
}

static void print_str_set(const char *label, const avlset *s)
{
    int first = 1;
    printf("  %-22s (%2lu): { ", label, (unsigned long)avlset_size(s));
    avlset_foreach(s, 0, print_str_elem, &first);
    printf(" }\n");
}

/* =========================================================================
 * Part 1: Core Operations, Bounds, Cursors & O(log n + k) Range Queries
 * ========================================================================= */
static int avlset_part1_core(void)
{
    static const char *airports[8] = {
        "VTSP", "VTBS", "VTCC", "VTBD", "VTSM", "VTBU", "VTBS", "VTSG"
    };
    set_stats_ctx stats;
    avlset *s;
    avlset_iter it;
    size_t i;
    int dups;
    int first;
    char *extracted;
    int ok;

    printf("=== Part 1: Core Owning Set, Bounds, Cursors & Range Query ===\n");
    ok = 1;
    memset(&stats, 0, sizeof(stats));

    s = avlset_init(str_set_cmp, str_set_copy, str_set_free);
    if (s == NULL) {
        return -1;
    }
    s->user_ctx = &stats;

    dups = 0;
    for (i = 0; i < 8; i++) {
        int rc = avlset_add_copy(s, airports[i]);
        if (rc == AVLSET_EXISTS) {
            dups++;
        } else if (rc != AVLSET_OK) {
            ok = 0;
        }
    }
    print_str_set("Thai airports", s);
    printf("  Inserted 8 inputs -> size=%lu, duplicates_rejected=%d\n",
           (unsigned long)avlset_size(s), dups);
    if (avlset_size(s) != 7 || dups != 1) {
        ok = 0;
    }

    printf("  min=\"%s\", max=\"%s\", lower_bound(\"VTBU\")=\"%s\", upper_bound(\"VTBU\")=\"%s\"\n",
           (const char *)avlset_min(s),
           (const char *)avlset_max(s),
           (const char *)avlset_lower_bound(s, "VTBU"),
           (const char *)avlset_upper_bound(s, "VTBU"));
    if (strcmp((const char *)avlset_min(s), "VTBD") != 0 ||
        strcmp((const char *)avlset_max(s), "VTSP") != 0 ||
        strcmp((const char *)avlset_lower_bound(s, "VTBU"), "VTBU") != 0 ||
        strcmp((const char *)avlset_upper_bound(s, "VTBU"), "VTCC") != 0) {
        ok = 0;
    }

    /* O(log n + k) closed range query [VTBS .. VTSG] */
    first = 1;
    printf("  avlset_range([VTBS..VTSG]): { ");
    avlset_range(s, "VTBS", "VTSG", print_str_elem, &first);
    printf(" }\n");

    /* Reverse cursor walk */
    printf("  Reverse cursor walk       : ");
    first = 1;
    if (avlset_last(s, &it)) {
        do {
            if (!first) {
                fputs(" -> ", stdout);
            }
            first = 0;
            fputs((const char *)avlset_iter_get(&it), stdout);
        } while (avlset_prev(&it));
    }
    putchar('\n');

    /* Extract (no free) vs Remove (calls free_fn) */
    extracted = (char *)avlset_extract(s, "VTCC");
    if (extracted == NULL || strcmp(extracted, "VTCC") != 0 || avlset_contains(s, "VTCC")) {
        ok = 0;
    }
    free(extracted);

    if (avlset_remove(s, "VTSG") != 1 || avlset_remove(s, "KJFK") != 0 || avlset_size(s) != 5) {
        ok = 0;
    }

    avlset_kill(s, NULL);
    printf("  user_ctx counters: cmp=%lu, copy=%lu, free=%lu (1 extracted manually + %lu freed by set)\n",
           stats.cmp_calls, stats.copy_calls, stats.free_calls, stats.free_calls);
    if (stats.copy_calls != 7 || stats.free_calls != 6) {
        ok = 0;
    }

    printf("Core verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Mathematical Set Algebra & Relations
 * ========================================================================= */
static int avlset_part2_algebra(void)
{
    static const char *route_a[5] = { "VTBS", "BKK", "GOMES", "SRT", "VTSP" };
    static const char *route_b[5] = { "VTBD", "BKK", "GOMES", "HHN", "VTSM" };
    static const char *sub_a[2]   = { "BKK", "VTSP" };
    static const char *disj[2]    = { "WSSS", "WMKK" };
    avlset *a;
    avlset *b;
    avlset *sub;
    avlset *d;
    avlset *u;
    avlset *inter;
    avlset *diff;
    avlset *sdiff;
    avlset *cloned;
    size_t i;
    int ok;

    printf("\n=== Part 2: Mathematical Set Algebra & Relations ===\n");
    ok = 1;

    a   = avlset_init(str_set_cmp, str_set_copy, str_set_free);
    b   = avlset_init(str_set_cmp, str_set_copy, str_set_free);
    sub = avlset_init(str_set_cmp, str_set_copy, str_set_free);
    d   = avlset_init(str_set_cmp, str_set_copy, str_set_free);

    for (i = 0; i < 5; i++) {
        avlset_add_copy(a, route_a[i]);
        avlset_add_copy(b, route_b[i]);
    }
    for (i = 0; i < 2; i++) {
        avlset_add_copy(sub, sub_a[i]);
        avlset_add_copy(d, disj[i]);
    }

    u      = avlset_union(a, b);
    inter  = avlset_intersection(a, b);
    diff   = avlset_difference(a, b);
    sdiff  = avlset_sym_diff(a, b);
    cloned = avlset_clone(a);

    print_str_set("Set A (Route 1)", a);
    print_str_set("Set B (Route 2)", b);
    print_str_set("A U B (Union)", u);
    print_str_set("A & B (Intersection)", inter);
    print_str_set("A \\ B (Difference)", diff);
    print_str_set("A ^ B (Sym Diff)", sdiff);

    printf("  Relations: equals(A,clone)=%d, subset(sub,A)=%d, proper_subset=%d, superset(A,sub)=%d, disjoint(A,D)=%d, disjoint(A,B)=%d\n",
           avlset_equals(a, cloned),
           avlset_is_subset(sub, a),
           avlset_is_proper_subset(sub, a),
           avlset_is_superset(a, sub),
           avlset_is_disjoint(a, d),
           avlset_is_disjoint(a, b));

    if (avlset_size(u) != 8 || avlset_size(inter) != 2 ||
        avlset_size(diff) != 3 || avlset_size(sdiff) != 6 ||
        !avlset_equals(a, cloned) || !avlset_is_subset(sub, a) ||
        !avlset_is_proper_subset(sub, a) || avlset_is_proper_subset(a, cloned) ||
        !avlset_is_superset(a, sub) || !avlset_is_disjoint(a, d) ||
        avlset_is_disjoint(a, b)) {
        ok = 0;
    }

    /* Part 3 (inline): In-place set mutation algebra on cloned copies */
    printf("\n=== Part 3: In-Place Set Mutation Algebra ===\n");
    if (avlset_update_union(cloned, b) != AVLSET_OK || !avlset_equals(cloned, u)) {
        ok = 0;
    }
    print_str_set("A |= B (in-place)", cloned);

    if (avlset_update_intersection(cloned, a) != AVLSET_OK || !avlset_equals(cloned, a)) {
        ok = 0;
    }
    print_str_set("(A|B) &= A (back to A)", cloned);

    if (avlset_update_difference(cloned, b) != AVLSET_OK || !avlset_equals(cloned, diff)) {
        ok = 0;
    }
    print_str_set("A -= B (in-place)", cloned);

    avlset_kill(a, NULL);
    avlset_kill(b, NULL);
    avlset_kill(sub, NULL);
    avlset_kill(d, NULL);
    avlset_kill(u, NULL);
    avlset_kill(inter, NULL);
    avlset_kill(diff, NULL);
    avlset_kill(sdiff, NULL);
    avlset_kill(cloned, NULL);

    printf("Set algebra verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 4: Throughput Benchmark (50,000 integer keys + 25k/25k set algebra)
 * ========================================================================= */
static int intptr_cmp(const void *a, const void *b, void *user_ctx)
{
    size_t ua = (size_t)a;
    size_t ub = (size_t)b;
    (void)user_ctx;
    return (ua < ub) ? -1 : ((ua > ub) ? 1 : 0);
}

static int avlset_part4_benchmark(void)
{
    enum { N_BENCH = 25000 };
    avlset *sa;
    avlset *sb;
    avlset *su;
    avlset *si;
    avlset *sd;
    size_t i;
    size_t found;
    dg_dt_u64 t0;
    double ms_insert;
    double ms_lookup;
    double ms_union;
    double ms_inter;
    double ms_diff;
    int ok;

    printf("\n=== Part 4: Throughput Benchmark (Two %d-Element Sets, 50%% Overlap) ===\n",
           N_BENCH);
    ok = 1;

    /* Non-owning integer-as-pointer sets (zero per-element malloc!) */
    sa = avlset_init(intptr_cmp, NULL, NULL);
    sb = avlset_init(intptr_cmp, NULL, NULL);
    if (sa == NULL || sb == NULL) {
        avlset_kill(sa, NULL);
        avlset_kill(sb, NULL);
        return -1;
    }

    /* Insert 50,000 elements total: A = [1..25000], B = [12501..37500] (12,500 overlap) */
    t0 = dg_dt_tick_us64();
    for (i = 1; i <= (size_t)N_BENCH; i++) {
        size_t ka = ((i * 2654435761UL) % (size_t)N_BENCH) + 1;
        avlset_add(sa, (void *)ka);
        avlset_add(sb, (void *)(i + (size_t)(N_BENCH / 2)));
    }
    ms_insert = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 50,000 membership queries */
    found = 0;
    t0 = dg_dt_tick_us64();
    for (i = 1; i <= (size_t)(N_BENCH * 2); i++) {
        if (avlset_contains(sa, (void *)i)) {
            found++;
        }
    }
    ms_lookup = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    su = avlset_union(sa, sb);
    ms_union = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    si = avlset_intersection(sa, sb);
    ms_inter = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    sd = avlset_difference(sa, sb);
    ms_diff = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    if (avlset_size(si) != (size_t)(N_BENCH / 2) ||
        avlset_size(sd) != (size_t)(N_BENCH / 2) ||
        avlset_size(su) != (size_t)(N_BENCH + N_BENCH / 2) ||
        found != avlset_size(sa)) {
        ok = 0;
    }

    printf("  1. Insert 50k elements  : %7.3f ms | %9.0f ops/s (|A|=%lu, |B|=%lu)\n",
           ms_insert,
           (ms_insert > 0.0) ? (50000.0 * 1000.0 / ms_insert) : 0.0,
           (unsigned long)avlset_size(sa), (unsigned long)avlset_size(sb));
    printf("  2. Lookup 50k keys      : %7.3f ms | %9.0f ops/s (hits=%lu)\n",
           ms_lookup,
           (ms_lookup > 0.0) ? (50000.0 * 1000.0 / ms_lookup) : 0.0,
           (unsigned long)found);
    printf("  3. Union        (|U|=%lu) : %7.3f ms\n", (unsigned long)avlset_size(su), ms_union);
    printf("  4. Intersection (|I|=%lu) : %7.3f ms\n", (unsigned long)avlset_size(si), ms_inter);
    printf("  5. Difference   (|D|=%lu) : %7.3f ms\n", (unsigned long)avlset_size(sd), ms_diff);

    avlset_kill(sa, NULL);
    avlset_kill(sb, NULL);
    avlset_kill(su, NULL);
    avlset_kill(si, NULL);
    avlset_kill(sd, NULL);

    return ok ? 0 : -1;
}

int avlset_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (avlset_part1_core() != 0) {
        rc = -1;
    }
    if (rc == 0 && avlset_part2_algebra() != 0) {
        rc = -1;
    }
    if (rc == 0 && avlset_part4_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] avlset_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return avlset_test(argc, argv);
}
#endif
