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
 * @file sample_kdtree.c
 * @brief Beginner walkthrough and benchmark for the @c kdtree spatial index.
 *
 * Demonstrates:
 *  1. Global aviation waypoint & airport spatial index on the 3D Earth unit
 *     sphere via kdtree_geo_to_ecef(), kdtree_rebalance(), 1-NN
 *     kdtree_nearest(), K-NN kdtree_knn(), exact 150 NM kdtree_radius() via
 *     kdtree_km_to_chord(), Haversine cross-checks, and ±180° antimeridian
 *     correctness (Fiji/Samoa).
 *  2. 2D orthogonal bounding-box query (kdtree_range_box()) with owning
 *     payloads and @c user_ctx destructor counting.
 *  3. Benchmark over 50,000 global 3D waypoints comparing balanced K-D tree
 *     1-NN & 5-NN queries against brute-force linear scan.
 */

#include "libdglib.h"
#include "kdtree.h"
#include "dgdatetime.h"
#include "samples.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct kd_airport {
    const char *icao;
    const char *name;
    double      lat;
    double      lon;
} kd_airport;

typedef struct kd_rad_ctx {
    unsigned long count;
    double        ref_lat;
    double        ref_lon;
} kd_rad_ctx;

static int kd_print_radius_cb(void *data, const double *coords, double dist, void *user_ctx)
{
    const kd_airport *apt = (const kd_airport *)data;
    kd_rad_ctx *ctx = (kd_rad_ctx *)user_ctx;
    double km_chord;
    double nm_hav;

    (void)coords;
    km_chord = kdtree_chord_to_km(dist);
    nm_hav   = kdtree_haversine_nm(ctx->ref_lat, ctx->ref_lon, apt->lat, apt->lon);
    ctx->count++;
    printf("    %-4s (%-14s): %6.1f NM (%6.1f km)\n",
           apt->icao, apt->name, nm_hav, km_chord);
    return 0;
}

/* =========================================================================
 * Part 1: Global Aviation 3D ECEF Spatial Index (1-NN, K-NN, Radius, Dateline)
 * ========================================================================= */
static int kd_part1_aviation(void)
{
    static const kd_airport airports[14] = {
        { "VTBS", "Suvarnabhumi",  13.6811, 100.7473 },
        { "VTBD", "Don Mueang",    13.9126, 100.6068 },
        { "VTBU", "U-Tapao",       12.6799, 101.0050 },
        { "VTPH", "Hua Hin",       12.6362,  99.9515 },
        { "VTCC", "Chiang Mai",    18.7668,  98.9626 },
        { "VTSP", "Phuket",         8.1132,  98.3169 },
        { "VTSM", "Koh Samui",      9.5478, 100.0623 },
        { "VTSG", "Krabi",          8.0991,  98.9862 },
        { "VTSB", "Surat Thani",    9.1326,  99.1356 },
        { "WSSS", "Singapore",      1.3502, 103.9944 },
        { "WMKK", "Kuala Lumpur",   2.7456, 101.7099 },
        { "VDPP", "Phnom Penh",    11.5466, 104.8441 },
        { "NFFN", "Nadi (Fiji)",  -17.7554, 177.4434 },
        { "NSFA", "Apia (Samoa)", -13.8300,-172.0083 }
    };
    kdtree *kd;
    size_t i;
    double q[3];
    kd_result nn;
    kd_result knn[5];
    size_t got;
    kd_rad_ctx rctx;
    double rad_chord;
    int ok;

    printf("=== Part 1: Aviation 3D ECEF Spatial Index (Nearest, K-NN, Radius, Antimeridian) ===\n");
    ok = 1;

    kd = kdtree_init(3, NULL);
    if (kd == NULL) {
        return -1;
    }

    for (i = 0; i < 14; i++) {
        double xyz[3];
        kdtree_geo_to_ecef(airports[i].lat, airports[i].lon, xyz);
        if (kdtree_insert(kd, xyz, (void *)&airports[i]) != KDTREE_OK) {
            ok = 0;
        }
    }
    if (kdtree_rebalance(kd) != KDTREE_OK || kdtree_size(kd) != 14) {
        ok = 0;
    }

    /* 1-NN & 5-NN diversion search from aircraft near Hua Hin (12.60N, 99.95E) */
    kdtree_geo_to_ecef(12.60, 99.95, q);
    if (!kdtree_nearest(kd, q, &nn) || strcmp(((const kd_airport *)nn.data)->icao, "VTPH") != 0) {
        ok = 0;
    }
    printf("Aircraft at (12.60N, 99.95E) -> nearest airport: %s (%s, %.2f NM)\n",
           ((const kd_airport *)nn.data)->icao,
           ((const kd_airport *)nn.data)->name,
           kdtree_chord_to_km(nn.dist) / KDTREE_KM_PER_NM);

    got = kdtree_knn(kd, q, 5, knn);
    printf("  5 Nearest diversion airports:\n");
    for (i = 0; i < got; i++) {
        const kd_airport *apt = (const kd_airport *)knn[i].data;
        double nm = kdtree_chord_to_km(knn[i].dist) / KDTREE_KM_PER_NM;
        double hav_nm = kdtree_haversine_nm(12.60, 99.95, apt->lat, apt->lon);
        printf("    #%lu %-4s (%-14s): %6.1f NM (Haversine=%6.1f NM)\n",
               (unsigned long)(i + 1), apt->icao, apt->name, nm, hav_nm);
        if (fabs(nm - hav_nm) > 0.01) {
            ok = 0;
        }
    }
    if (got != 5) {
        ok = 0;
    }

    /* Radius search: all airports within 150 NM of VTBS */
    kdtree_geo_to_ecef(airports[0].lat, airports[0].lon, q);
    rad_chord = kdtree_km_to_chord(150.0 * KDTREE_KM_PER_NM);
    rctx.count   = 0;
    rctx.ref_lat = airports[0].lat;
    rctx.ref_lon = airports[0].lon;
    printf("  Airports within 150 NM of VTBS:\n");
    if (kdtree_radius(kd, q, rad_chord, kd_print_radius_cb, &rctx) != 0 || rctx.count != 4) {
        ok = 0;
    }

    /* Antimeridian test: aircraft at (15.0S, 179.9E) -> Fiji & Samoa across +-180 deg! */
    kdtree_geo_to_ecef(-15.0, 179.9, q);
    got = kdtree_knn(kd, q, 2, knn);
    printf("  Antimeridian test (15.0S, 179.9E) -> #1 %s (%.1f NM), #2 %s (%.1f NM)\n",
           ((const kd_airport *)knn[0].data)->icao,
           kdtree_chord_to_km(knn[0].dist) / KDTREE_KM_PER_NM,
           ((const kd_airport *)knn[1].data)->icao,
           kdtree_chord_to_km(knn[1].dist) / KDTREE_KM_PER_NM);
    if (got != 2 ||
        strcmp(((const kd_airport *)knn[0].data)->icao, "NFFN") != 0 ||
        strcmp(((const kd_airport *)knn[1].data)->icao, "NSFA") != 0) {
        ok = 0;
    }

    kdtree_kill(kd, NULL);
    printf("Aviation spatial verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: 2D Orthogonal Bounding-Box Query & user_ctx Destructor Verification
 * ========================================================================= */
static void kd_free_counter(void *data, void *user_ctx)
{
    unsigned long *freed = (unsigned long *)user_ctx;
    if (freed != NULL) {
        (*freed)++;
    }
    free(data);
}

static int kd_box_count_cb(void *data, const double *coords, double dist, void *user_ctx)
{
    unsigned long *hits = (unsigned long *)user_ctx;
    (void)data;
    (void)coords;
    (void)dist;
    (*hits)++;
    return 0;
}

static int kd_part2_box_and_ctx(void)
{
    kdtree *kd;
    int x;
    int y;
    unsigned long freed_count;
    unsigned long box_hits;
    unsigned long all_hits;
    double lo[2];
    double hi[2];
    int ok;

    printf("\n=== Part 2: 2D Bounding-Box Query & Owning user_ctx Destructor ===\n");
    ok = 1;
    freed_count = 0;

    kd = kdtree_init(2, kd_free_counter);
    if (kd == NULL) {
        return -1;
    }
    kd->user_ctx = &freed_count;

    /* Insert 10x10 grid [0..9] x [0..9] with heap-allocated integer payloads */
    for (x = 0; x < 10; x++) {
        for (y = 0; y < 10; y++) {
            double pt[2];
            int *val = (int *)malloc(sizeof(int));
            if (val == NULL) {
                kdtree_kill(kd, NULL);
                return -1;
            }
            *val = x * 10 + y;
            pt[0] = (double)x;
            pt[1] = (double)y;
            kdtree_insert(kd, pt, val);
        }
    }
    kdtree_rebalance(kd);

    /* Query closed box [2..5] x [3..6] -> 4 x 4 = 16 points */
    lo[0] = 2.0; lo[1] = 3.0;
    hi[0] = 5.0; hi[1] = 6.0;
    box_hits = 0;
    all_hits = 0;
    kdtree_range_box(kd, lo, hi, kd_box_count_cb, &box_hits);
    kdtree_foreach(kd, kd_box_count_cb, &all_hits);

    kdtree_kill(kd, NULL);

    printf("  10x10 grid: foreach=%lu, box([2..5]x[3..6])=%lu (expected 16), user_ctx freed=%lu\n",
           all_hits, box_hits, freed_count);
    if (all_hits != 100 || box_hits != 16 || freed_count != 100) {
        ok = 0;
    }

    printf("2D box & destructor verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Spatial Benchmark (50,000 Global Waypoints: K-D Tree vs Brute Force)
 * ========================================================================= */
static unsigned long kd_lcg_next(unsigned long *state)
{
    *state = (*state * 1664525UL + 1013904223UL) & 0xFFFFFFFFUL;
    return *state;
}

static int kd_part3_benchmark(void)
{
    enum { N_PTS = 50000, N_QUERIES = 1000 };
    kdtree *kd;
    double *pts;
    double queries[N_QUERIES * 3];
    unsigned long rng;
    size_t i;
    size_t q;
    dg_dt_u64 t0;
    double ms_insert;
    double ms_rebal;
    double ms_kd_1nn;
    double ms_kd_5nn;
    double ms_brute;
    size_t mismatches;
    kd_result nn;
    kd_result knn[5];

    printf("\n=== Part 3: Spatial Benchmark (%d Global 3D Waypoints, %d Queries) ===\n",
           N_PTS, N_QUERIES);

    pts = (double *)malloc((size_t)N_PTS * 3 * sizeof(double));
    if (pts == NULL) {
        return -1;
    }

    rng = 0x20261214UL;
    for (i = 0; i < (size_t)N_PTS; i++) {
        double lat = ((double)(kd_lcg_next(&rng) & 0xFFFFUL) / 65535.0) * 160.0 - 80.0;
        double lon = ((double)(kd_lcg_next(&rng) & 0xFFFFUL) / 65535.0) * 360.0 - 180.0;
        kdtree_geo_to_ecef(lat, lon, &pts[i * 3]);
    }
    for (q = 0; q < (size_t)N_QUERIES; q++) {
        double lat = ((double)(kd_lcg_next(&rng) & 0xFFFFUL) / 65535.0) * 160.0 - 80.0;
        double lon = ((double)(kd_lcg_next(&rng) & 0xFFFFUL) / 65535.0) * 360.0 - 180.0;
        kdtree_geo_to_ecef(lat, lon, &queries[q * 3]);
    }

    kd = kdtree_init(3, NULL);
    if (kd == NULL) {
        free(pts);
        return -1;
    }

    t0 = dg_dt_tick_us64();
    for (i = 0; i < (size_t)N_PTS; i++) {
        kdtree_insert(kd, &pts[i * 3], (void *)(i + 1));
    }
    ms_insert = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    kdtree_rebalance(kd);
    ms_rebal = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 1,000 K-D tree 1-NN queries */
    t0 = dg_dt_tick_us64();
    for (q = 0; q < (size_t)N_QUERIES; q++) {
        kdtree_nearest(kd, &queries[q * 3], &nn);
    }
    ms_kd_1nn = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 1,000 K-D tree 5-NN queries */
    t0 = dg_dt_tick_us64();
    for (q = 0; q < (size_t)N_QUERIES; q++) {
        kdtree_knn(kd, &queries[q * 3], 5, knn);
    }
    ms_kd_5nn = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* Brute-force 1-NN verification over 1,000 queries */
    mismatches = 0;
    t0 = dg_dt_tick_us64();
    for (q = 0; q < (size_t)N_QUERIES; q++) {
        const double *qt = &queries[q * 3];
        double best_dsq = 1e30;
        size_t best_idx = 0;
        for (i = 0; i < (size_t)N_PTS; i++) {
            double dx = pts[i * 3]     - qt[0];
            double dy = pts[i * 3 + 1] - qt[1];
            double dz = pts[i * 3 + 2] - qt[2];
            double dsq = dx * dx + dy * dy + dz * dz;
            if (dsq < best_dsq) {
                best_dsq = dsq;
                best_idx = i;
            }
        }
        kdtree_nearest(kd, qt, &nn);
        if (fabs(nn.dist_sq - best_dsq) > 1e-12) {
            mismatches++;
        }
        (void)best_idx;
    }
    ms_brute = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  1. Bulk insert 50k pts : %7.3f ms\n", ms_insert);
    printf("  2. In-place rebalance  : %7.3f ms\n", ms_rebal);
    printf("  3. K-D Tree 1-NN (1k)  : %7.3f ms | %8.0f queries/s\n",
           ms_kd_1nn, (ms_kd_1nn > 0.0) ? (1000.0 * 1000.0 / ms_kd_1nn) : 0.0);
    printf("  4. K-D Tree 5-NN (1k)  : %7.3f ms | %8.0f queries/s\n",
           ms_kd_5nn, (ms_kd_5nn > 0.0) ? (1000.0 * 1000.0 / ms_kd_5nn) : 0.0);
    printf("  5. Brute-force 1-NN    : %7.3f ms | speedup=%.1fx (exact match, mismatches=%lu)\n",
           ms_brute,
           (ms_kd_1nn > 0.0) ? (ms_brute / ms_kd_1nn) : 0.0,
           (unsigned long)mismatches);

    kdtree_kill(kd, NULL);
    free(pts);
    return (mismatches == 0) ? 0 : -1;
}

int kdtree_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (kd_part1_aviation() != 0) {
        rc = -1;
    }
    if (rc == 0 && kd_part2_box_and_ctx() != 0) {
        rc = -1;
    }
    if (rc == 0 && kd_part3_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] kdtree_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return kdtree_test(argc, argv);
}
#endif
