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
 * @file sample_dsu.c
 * @brief Beginner walkthrough and benchmark for the @c dsu (Union-Find) module.
 *
 * Demonstrates:
 *  1. Dynamic airway-corridor connectivity using dsu_init(0), dsu_make_set(),
 *     dsu_union(), dsu_connected(), dsu_find(), dsu_set_size(),
 *     dsu_components(), dsu_foreach_root(), dsu_clone(), and dsu_reset().
 *  2. Kruskal's Minimum Spanning Tree (MST) over a weighted regional Thai/ASEAN
 *     airport network using O(alpha(n)) cycle detection.
 *  3. Throughput benchmark: 200,000 elements with 400,000 random unions and
 *     400,000 connectivity queries.
 */

#include "libdglib.h"
#include "dsu.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int dsu_print_comp_cb(size_t root, size_t set_size, void *user_ctx)
{
    const char **names = (const char **)user_ctx;
    printf("    component root=%s (id=%lu), size=%lu\n",
           names[root], (unsigned long)root, (unsigned long)set_size);
    return 0;
}

/* =========================================================================
 * Part 1: Dynamic Connectivity, Component Inspection, Clone & Reset
 * ========================================================================= */
static int dsu_part1_connectivity(void)
{
    static const char *nodes[8] = {
        "VTBS", "VTBD", "VTBU", "VTSP", "VTSM", "VTSG", "WSSS", "WMKK"
    };
    dsu *d;
    dsu *copy;
    size_t i;
    int ok;

    printf("=== Part 1: Dynamic Airway Connectivity & Component Inspection ===\n");
    ok = 1;

    d = dsu_init(0);
    if (d == NULL) {
        return -1;
    }
    for (i = 0; i < 8; i++) {
        if (dsu_make_set(d) != i) {
            ok = 0;
        }
    }

    /* Cluster 1: Bangkok TMA {VTBS(0), VTBD(1), VTBU(2)} */
    dsu_union(d, 0, 1);
    dsu_union(d, 1, 2);
    /* Cluster 2: Southern Thailand {VTSP(3), VTSM(4), VTSG(5)} */
    dsu_union(d, 3, 4);
    dsu_union(d, 4, 5);
    /* Cluster 3: Malay Peninsula {WSSS(6), WMKK(7)} */
    dsu_union(d, 6, 7);

    printf("  8 airports grouped into %lu regional clusters:\n",
           (unsigned long)dsu_components(d));
    dsu_foreach_root(d, dsu_print_comp_cb, (void *)nodes);

    printf("  connected(VTBS, VTBU)=%d | connected(VTBS, VTSP)=%d | redundant union(0,2)=%d\n",
           dsu_connected(d, 0, 2), dsu_connected(d, 0, 3), dsu_union(d, 0, 2));
    if (dsu_components(d) != 3 || !dsu_connected(d, 0, 2) ||
        dsu_connected(d, 0, 3) || dsu_union(d, 0, 2) != 0 ||
        dsu_set_size(d, 0) != 3) {
        ok = 0;
    }

    /* Clone, merge Bangkok + Southern Thailand on clone, then reset original */
    copy = dsu_clone(d);
    if (copy == NULL || dsu_union(copy, 0, 3) != 1 || dsu_components(copy) != 2 ||
        dsu_set_size(copy, 5) != 6) {
        ok = 0;
    }
    printf("  Clone after linking VTBS-VTSP: components=%lu, Thailand size=%lu\n",
           (unsigned long)dsu_components(copy), (unsigned long)dsu_set_size(copy, 5));

    dsu_reset(d);
    if (dsu_components(d) != 8 || dsu_connected(d, 0, 1)) {
        ok = 0;
    }
    printf("  Original after dsu_reset(): components=%lu (all singletons)\n",
           (unsigned long)dsu_components(d));

    dsu_kill(copy);
    dsu_kill(d);

    printf("Connectivity verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Kruskal's Minimum Spanning Tree (Regional Airway Backbone)
 * ========================================================================= */
typedef struct mst_edge {
    size_t u;
    size_t v;
    int    nm;
} mst_edge;

static int cmp_mst_edge(const void *a, const void *b)
{
    const mst_edge *ea = (const mst_edge *)a;
    const mst_edge *eb = (const mst_edge *)b;
    return (ea->nm < eb->nm) ? -1 : ((ea->nm > eb->nm) ? 1 : 0);
}

static int dsu_part2_kruskal(void)
{
    static const char *apts[6] = {
        "VTBS", "VTCC", "VTSP", "VTSM", "WMKK", "WSSS"
    };
    mst_edge edges[10] = {
        { 0, 1, 315 }, /* VTBS - VTCC */
        { 0, 3, 250 }, /* VTBS - VTSM */
        { 0, 2, 365 }, /* VTBS - VTSP */
        { 2, 3, 135 }, /* VTSP - VTSM */
        { 2, 4, 385 }, /* VTSP - WMKK */
        { 3, 4, 420 }, /* VTSM - WMKK */
        { 4, 5, 160 }, /* WMKK - WSSS */
        { 2, 5, 530 }, /* VTSP - WSSS */
        { 0, 5, 765 }, /* VTBS - WSSS */
        { 1, 2, 640 }  /* VTCC - VTSP */
    };
    dsu *d;
    size_t i;
    size_t mst_edges;
    int total_nm;
    int ok;

    printf("\n=== Part 2: Kruskal's Minimum Spanning Tree (6 Airports, 10 Candidate Links) ===\n");
    ok = 1;

    qsort(edges, 10, sizeof(mst_edge), cmp_mst_edge);

    d = dsu_init(6);
    if (d == NULL) {
        return -1;
    }

    mst_edges = 0;
    total_nm  = 0;
    for (i = 0; i < 10 && mst_edges < 5; i++) {
        if (dsu_union(d, edges[i].u, edges[i].v) == 1) {
            printf("  + MST edge #%lu: %s <-> %s (%d NM)\n",
                   (unsigned long)(mst_edges + 1),
                   apts[edges[i].u], apts[edges[i].v], edges[i].nm);
            total_nm += edges[i].nm;
            mst_edges++;
        }
    }

    printf("  MST complete: %lu edges, total backbone = %d NM, components = %lu\n",
           (unsigned long)mst_edges, total_nm, (unsigned long)dsu_components(d));
    /* Expected MST: 135 + 160 + 250 + 315 + 385 = 1245 NM */
    if (mst_edges != 5 || total_nm != 1245 || dsu_components(d) != 1) {
        ok = 0;
    }

    dsu_kill(d);
    printf("Kruskal MST verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Throughput Benchmark (200k Elements, 400k Unions, 400k Queries)
 * ========================================================================= */
static int dsu_part3_benchmark(void)
{
    enum { N_ELEMS = 200000, N_OPS = 400000 };
    dsu *d;
    unsigned long rng;
    unsigned long i;
    unsigned long merges;
    unsigned long same;
    dg_dt_u64 t0;
    double ms_union;
    double ms_query;

    printf("\n=== Part 3: Throughput Benchmark (%d Elements, %d Unions + %d Queries) ===\n",
           N_ELEMS, N_OPS, N_OPS);

    d = dsu_init((size_t)N_ELEMS);
    if (d == NULL) {
        return -1;
    }

    rng = 0x12345678UL;
    merges = 0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < (unsigned long)N_OPS; i++) {
        size_t a;
        size_t b;
        rng = (rng * 1664525UL + 1013904223UL) & 0xFFFFFFFFUL;
        a = (size_t)(rng % (unsigned long)N_ELEMS);
        rng = (rng * 1664525UL + 1013904223UL) & 0xFFFFFFFFUL;
        b = (size_t)(rng % (unsigned long)N_ELEMS);
        if (dsu_union(d, a, b) == 1) {
            merges++;
        }
    }
    ms_union = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    same = 0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < (unsigned long)N_OPS; i++) {
        size_t a;
        size_t b;
        rng = (rng * 1664525UL + 1013904223UL) & 0xFFFFFFFFUL;
        a = (size_t)(rng % (unsigned long)N_ELEMS);
        rng = (rng * 1664525UL + 1013904223UL) & 0xFFFFFFFFUL;
        b = (size_t)(rng % (unsigned long)N_ELEMS);
        if (dsu_connected(d, a, b)) {
            same++;
        }
    }
    ms_query = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  1. 400k random unions  : %7.3f ms | %10.0f ops/s (merges=%lu, comps=%lu)\n",
           ms_union, (ms_union > 0.0) ? ((double)N_OPS * 1000.0 / ms_union) : 0.0,
           merges, (unsigned long)dsu_components(d));
    printf("  2. 400k connected()    : %7.3f ms | %10.0f ops/s (same=%lu)\n",
           ms_query, (ms_query > 0.0) ? ((double)N_OPS * 1000.0 / ms_query) : 0.0,
           same);

    dsu_kill(d);
    return 0;
}

int dsu_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (dsu_part1_connectivity() != 0) {
        rc = -1;
    }
    if (rc == 0 && dsu_part2_kruskal() != 0) {
        rc = -1;
    }
    if (rc == 0 && dsu_part3_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] dsu_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dsu_test(argc, argv);
}
#endif
