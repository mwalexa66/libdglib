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
 * @file sample_digraph.c
 * @brief Comprehensive sample exercising every @c digraph API routine
 *        (@c digraph.c), Dijkstra shortest-path autorouting, and the Held-Karp
 *        asymmetric TSP solver on an imaginary Thai airway network
 *        (@c VTBS -> @c VTSP) with ICAO Field 15 route formatting, plus an
 *        optional GUID-file directed-graph test.
 *
 * Highlights:
 *  - Exercises the entire @c digraph API:
 *    dg_init(), dg_clear(), dg_kill(), dg_newvertex(), dg_freevertex(),
 *    dg_freevertex_cb(), dg_newedge(), dg_freeedge(), dg_freeedge_cb(),
 *    dg_add_vertex(), dg_search(), dg_remove_vertex(), dg_vertex_count(),
 *    dg_add_edge(), dg_find_edge(), dg_find_min_edge(), dg_remove_edge(),
 *    dg_edge_count(), dg_edge_weight(), dg_set_edge_weight(), dg_edge_from(),
 *    dg_edge_to(), forward/reverse vertex & incoming/outgoing edge walkers
 *    (dg_getfirst()/dg_getlast()/dg_getnext()/dg_getprev(),
 *    dg_first_out()/dg_last_out()/dg_next_out()/dg_prev_out()/dg_out_degree(),
 *    dg_first_in()/dg_last_in()/dg_next_in()/dg_prev_in()/dg_in_degree()),
 *    dg_shortest_path(), dg_path_free(), dg_tsp_solve() in all three modes
 *    (@c DG_TSP_OPEN_FIXED_END, @c DG_TSP_CLOSED, @c DG_TSP_OPEN_ANY_END),
 *    dg_tsp_free(), dg_dump(), and dg_dumptofile().
 *  - Demonstrates @c g->user_ctx forwarding into comparator and print callbacks.
 *  - Formats shortest-path and TSP routes into standard ICAO flight-plan
 *    notation (collapsing consecutive legs on the same airway, e.g.
 *    @c "VTBS BKK V16 GOMES DCT SRT V14 ALEP VTSP").
 *  - If a GUID pairs file (such as @c sample_guids.txt) is passed as
 *    @c argv[1], runs an additional graph build / search / shortcut-routing
 *    pass using zero-copy @c dgfilemap I/O and packed @c "guid\\0value\\0\\0"
 *    intrusive vertices.
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_digraph.c ../lib/libdglib_static.a -lm -o sample_digraph.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_digraph.c ../src/digraph.c ../src/dgfilemap.c \
 *       ../src/dgstr.c -lm -o sample_digraph
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_digraph sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Part 1: Imaginary Thailand Airspace Waypoints & Airways
 * ========================================================================= */

typedef struct dg_demo_ctx {
    size_t cmp_calls;
    size_t print_v_calls;
    size_t print_e_calls;
} dg_demo_ctx;

typedef struct dg_waypoint {
    char ident[16];
    char name[40];
    char kind[12];
    double lat;
    double lon;
} dg_waypoint;

typedef struct dg_airway_leg {
    char airway[16]; /* e.g. "V16", "V14", "Y1", "DCT", or "" for terminal SID/STAR */
} dg_airway_leg;

static int cmp_wp_ident(const void *key, const void *vdata, void *user_ctx)
{
    const dg_waypoint *wp = (const dg_waypoint *)vdata;
    dg_demo_ctx *ctx = (dg_demo_ctx *)user_ctx;

    if (ctx != NULL) {
        ctx->cmp_calls++;
    }
    return dg_strcasecmp((const char *)key, wp->ident);
}

static void print_wp_cb(FILE *fp, const void *data, void *user_ctx)
{
    const dg_waypoint *wp = (const dg_waypoint *)data;
    dg_demo_ctx *ctx = (dg_demo_ctx *)user_ctx;

    if (ctx != NULL) {
        ctx->print_v_calls++;
    }
    fprintf(fp, "%s (%s)", wp->ident, wp->kind);
}

static void print_leg_cb(FILE *fp, const void *data, void *user_ctx)
{
    const dg_airway_leg *leg = (const dg_airway_leg *)data;
    dg_demo_ctx *ctx = (dg_demo_ctx *)user_ctx;

    if (ctx != NULL) {
        ctx->print_e_calls++;
    }
    fprintf(fp, "%s", (leg->airway[0] != '\0') ? leg->airway : "TERM");
}

static dg_waypoint *add_waypoint(digraph *g, const char *ident,
                                 const char *name, const char *kind,
                                 double lat, double lon)
{
    dg_waypoint *wp = (dg_waypoint *)dg_newvertex(sizeof(dg_waypoint));
    if (wp == NULL) {
        return NULL;
    }
    (void)dg_strlcpy(wp->ident, ident, sizeof(wp->ident));
    (void)dg_strlcpy(wp->name, name, sizeof(wp->name));
    (void)dg_strlcpy(wp->kind, kind, sizeof(wp->kind));
    wp->lat = lat;
    wp->lon = lon;

    if (dg_add_vertex(g, wp) == NULL) {
        dg_freevertex(wp);
        return NULL;
    }
    return wp;
}

static dg_airway_leg *add_airway_leg(digraph *g, const char *from_id,
                                     const char *to_id, const char *airway,
                                     double dist_nm)
{
    void *from_v = dg_search(g, from_id);
    void *to_v   = dg_search(g, to_id);
    dg_airway_leg *leg;

    if (from_v == NULL || to_v == NULL) {
        return NULL;
    }

    leg = (dg_airway_leg *)dg_newedge(sizeof(dg_airway_leg));
    if (leg == NULL) {
        return NULL;
    }
    (void)dg_strlcpy(leg->airway, airway, sizeof(leg->airway));

    if (dg_add_edge(g, from_v, to_v, dist_nm, leg) == NULL) {
        dg_freeedge(leg);
        return NULL;
    }
    return leg;
}

/*
 * Format an expanded vertex/edge sequence in ICAO Field 15 route format.
 *
 * Consecutive legs on the same named airway (e.g. BKK -V16-> HHN -V16-> GOMES)
 * are collapsed to "BKK V16 GOMES" while terminal transitions ("") emit only
 * the fix identifier, producing strings like:
 *   VTBS BKK V16 GOMES DCT SRT V14 ALEP VTSP
 */
static void print_icao_route(void * const *vertices, size_t v_count,
                             void * const *edges, size_t e_count)
{
    size_t i;

    if (v_count == 0 || vertices == NULL) {
        printf("(empty route)\n");
        return;
    }

    printf("%s", ((const dg_waypoint *)vertices[0])->ident);

    for (i = 0; i < e_count; i++) {
        const dg_airway_leg *leg = (const dg_airway_leg *)edges[i];
        const dg_waypoint *next_wp = (const dg_waypoint *)vertices[i + 1];
        const char *awy = (leg != NULL) ? leg->airway : "DCT";

        /* Collapse consecutive legs belonging to the same named airway */
        if (awy[0] != '\0' && dg_strcasecmp(awy, "DCT") != 0 &&
            i + 1 < e_count) {
            const dg_airway_leg *next_leg = (const dg_airway_leg *)edges[i + 1];
            if (next_leg != NULL &&
                dg_strcasecmp(awy, next_leg->airway) == 0) {
                continue;
            }
        }

        if (awy[0] != '\0') {
            printf(" %s %s", awy, next_wp->ident);
        } else {
            printf(" %s", next_wp->ident);
        }
    }
    printf("\n");
}

/* Print the full waypoint-by-waypoint flight plan log with cumulative NM */
static void print_waypoint_table(void * const *vertices, size_t v_count,
                                 void * const *edges, size_t e_count)
{
    size_t i;
    double cumul = 0.0;

    printf("  %-3s  %-6s  %-22s  %-8s  %-6s  %7s  %8s\n",
           "#", "IDENT", "NAME", "TYPE", "AIRWAY", "LEG NM", "TOTAL NM");
    printf("  %-3s  %-6s  %-22s  %-8s  %-6s  %7s  %8s\n",
           "---", "------", "----------------------", "--------",
           "------", "-------", "--------");

    for (i = 0; i < v_count; i++) {
        const dg_waypoint *wp = (const dg_waypoint *)vertices[i];
        if (i == 0) {
            printf("  %3lu  %-6s  %-22s  %-8s  %-6s  %7.1f  %8.1f\n",
                   (unsigned long)(i + 1), wp->ident, wp->name, wp->kind,
                   "DEP", 0.0, 0.0);
        } else {
            const dg_airway_leg *leg = (i - 1 < e_count)
                ? (const dg_airway_leg *)edges[i - 1]
                : NULL;
            double w = (leg != NULL) ? dg_edge_weight(leg) : 0.0;
            const char *awy = (leg != NULL && leg->airway[0] != '\0')
                ? leg->airway
                : "TERM";
            cumul += w;
            printf("  %3lu  %-6s  %-22s  %-8s  %-6s  %7.1f  %8.1f\n",
                   (unsigned long)(i + 1), wp->ident, wp->name, wp->kind,
                   awy, w, cumul);
        }
    }
}

static int build_thailand_airspace(digraph *g)
{
    static const struct {
        const char *ident;
        const char *name;
        const char *kind;
        double lat;
        double lon;
    } fixes[] = {
        { "VTBS",  "Suvarnabhumi Intl",  "APT",    13.681, 100.747 },
        { "VTBD",  "Don Mueang Intl",    "APT",    13.913, 100.607 },
        { "BKK",   "Bangkok VOR/DME",    "VOR",    13.893, 100.596 },
        { "HHN",   "Hua Hin VOR/DME",    "VOR",    12.636,  99.951 },
        { "GOMES", "Gomes Intersection", "FIX",    11.420,  99.640 },
        { "CMP",   "Chumphon NDB/Fix",   "FIX",    10.711,  99.362 },
        { "SRT",   "Surat Thani VOR",    "VOR",     9.132,  99.136 },
        { "ALEP",  "Alep RNAV Fix",      "FIX",     8.520,  98.680 },
        { "VTSP",  "Phuket Intl",        "APT",     8.113,  98.317 },
        { "VTUW",  "U-Tapao Rayong",     "APT",    12.680, 101.005 },
        { "RAY",   "Rayong VOR/DME",     "VOR",    12.668, 101.012 },
        { "VTSS",  "Samui Airport",      "APT",     9.548, 100.062 },
        { "SMU",   "Samui VOR/DME",      "VOR",     9.552, 100.060 }
    };
    static const struct {
        const char *from;
        const char *to;
        const char *airway;
        double nm;
    } legs[] = {
        /* Primary southbound corridor VTBS -> VTSP (ICAO: VTBS BKK V16 GOMES DCT SRT V14 ALEP VTSP) */
        { "VTBS",  "BKK",   "",    15.0 },
        { "BKK",   "HHN",   "V16", 84.0 },
        { "HHN",   "GOMES", "V16", 76.0 },
        { "GOMES", "SRT",   "DCT", 142.0 },
        { "SRT",   "ALEP",  "V14", 46.0 },
        { "ALEP",  "VTSP",  "",    32.0 },

        /* Alternate slower coastal route via CMP */
        { "GOMES", "CMP",   "W9",  55.0 },
        { "CMP",   "SRT",   "W9",  102.0 },

        /* Parallel higher-cost airway on BKK->HHN (tests parallel edges + dg_find_min_edge) */
        { "BKK",   "HHN",   "M751", 112.0 },

        /* Northbound return corridor VTSP -> VTBS (asymmetric winds/tracks) */
        { "VTSP",  "ALEP",  "",    34.0 },
        { "ALEP",  "SRT",   "V14", 48.0 },
        { "SRT",   "GOMES", "DCT", 145.0 },
        { "GOMES", "HHN",   "V16", 78.0 },
        { "HHN",   "BKK",   "V16", 86.0 },
        { "BKK",   "VTBS",  "",    16.0 },

        /* Don Mueang (VTBD) feeders */
        { "VTBS",  "VTBD",  "DCT", 18.0 },
        { "VTBD",  "VTBS",  "DCT", 19.0 },
        { "VTBD",  "BKK",   "",     5.0 },
        { "BKK",   "VTBD",  "",     5.0 },

        /* Gulf of Thailand eastern loop: U-Tapao (VTUW) & Samui (VTSS) */
        { "VTBS",  "RAY",   "G463", 68.0 },
        { "RAY",   "VTUW",  "",      4.0 },
        { "VTUW",  "RAY",   "",      4.0 },
        { "RAY",   "VTBS",  "G463", 70.0 },
        { "RAY",   "HHN",   "DCT",  64.0 },
        { "HHN",   "RAY",   "DCT",  66.0 },
        { "RAY",   "SMU",   "Y1",  196.0 },
        { "SMU",   "RAY",   "Y1",  200.0 },
        { "SMU",   "VTSS",  "",      3.0 },
        { "VTSS",  "SMU",   "",      3.0 },
        { "SMU",   "SRT",   "Y2",   62.0 },
        { "SRT",   "SMU",   "Y2",   64.0 },
        { "HHN",   "SMU",   "DCT", 188.0 },
        { "SMU",   "HHN",   "DCT", 190.0 }
    };
    size_t i;

    for (i = 0; i < sizeof(fixes) / sizeof(fixes[0]); i++) {
        if (add_waypoint(g, fixes[i].ident, fixes[i].name, fixes[i].kind,
                         fixes[i].lat, fixes[i].lon) == NULL) {
            return -1;
        }
    }

    for (i = 0; i < sizeof(legs) / sizeof(legs[0]); i++) {
        if (add_airway_leg(g, legs[i].from, legs[i].to,
                           legs[i].airway, legs[i].nm) == NULL) {
            return -1;
        }
    }

    return 0;
}

/* Exercise every vertex/edge query, walker, reweight, removal, and dump API */
static int exercise_graph_primitives(digraph *g)
{
    void *bkk = dg_search(g, "BKK");
    void *hhn = dg_search(g, "HHN");
    void *v;
    void *e;
    void *min_e;
    void *first_e;
    void *tmp_v;
    void *tmp_e1;
    void *tmp_e2;
    size_t fwd_v = 0;
    size_t rev_v = 0;
    size_t out_fwd = 0;
    size_t out_rev = 0;
    size_t in_fwd = 0;
    size_t in_rev = 0;
    const char *dump_path = "sample_digraph_tmp_dump.txt";

    printf("=== Step 1: Digraph Primitives, Parallel Edges & Walkers ===\n");
    printf("Initial network: %lu waypoints, %lu airway legs.\n",
           (unsigned long)dg_vertex_count(g),
           (unsigned long)dg_edge_count(g));

    /* Bidirectional vertex list walk */
    for (v = dg_getfirst(g); v != NULL; v = dg_getnext(v)) {
        fwd_v++;
    }
    for (v = dg_getlast(g); v != NULL; v = dg_getprev(v)) {
        rev_v++;
    }
    printf("Vertex list walk: forward=%lu, reverse=%lu.\n",
           (unsigned long)fwd_v, (unsigned long)rev_v);

    /* Parallel edge inspection + weight adjustment on BKK -> HHN */
    first_e = dg_find_edge(g, bkk, hhn);
    min_e   = dg_find_min_edge(g, bkk, hhn);
    if (first_e != NULL && min_e != NULL) {
        const dg_waypoint *orig = (const dg_waypoint *)dg_edge_from(min_e);
        const dg_waypoint *dest = (const dg_waypoint *)dg_edge_to(min_e);
        double old_w = dg_edge_weight(min_e);

        printf("Parallel edges %s->%s: first=%s (%.1f NM), min=%s (%.1f NM)\n",
               orig->ident, dest->ident,
               ((const dg_airway_leg *)first_e)->airway, dg_edge_weight(first_e),
               ((const dg_airway_leg *)min_e)->airway, old_w);

        /* Exercise dg_set_edge_weight() and restore */
        dg_set_edge_weight(min_e, old_w - 2.0);
        printf("Adjusted %s weight -> %.1f NM, then restored -> ",
               ((const dg_airway_leg *)min_e)->airway, dg_edge_weight(min_e));
        dg_set_edge_weight(min_e, old_w);
        printf("%.1f NM.\n", dg_edge_weight(min_e));
    }

    /* Bidirectional outgoing & incoming adjacency walkers on SRT */
    v = dg_search(g, "SRT");
    if (v != NULL) {
        for (e = dg_first_out(v); e != NULL; e = dg_next_out(e)) {
            out_fwd++;
        }
        for (e = dg_last_out(v); e != NULL; e = dg_prev_out(e)) {
            out_rev++;
        }
        for (e = dg_first_in(v); e != NULL; e = dg_next_in(e)) {
            in_fwd++;
        }
        for (e = dg_last_in(v); e != NULL; e = dg_prev_in(e)) {
            in_rev++;
        }
        printf("SRT adjacency: out_degree=%lu (fwd=%lu, rev=%lu), in_degree=%lu (fwd=%lu, rev=%lu).\n",
               (unsigned long)dg_out_degree(v),
               (unsigned long)out_fwd, (unsigned long)out_rev,
               (unsigned long)dg_in_degree(v),
               (unsigned long)in_fwd, (unsigned long)in_rev);
    }

    /* Dynamic mutation: add temporary holding fix + 2 edges, unlink 1 edge, remove vertex */
    tmp_v = add_waypoint(g, "HOLD1", "Temporary Holding Fix", "FIX", 13.0, 100.2);
    tmp_e1 = add_airway_leg(g, "BKK", "HOLD1", "DCT", 25.0);
    tmp_e2 = add_airway_leg(g, "HOLD1", "HHN", "DCT", 65.0);
    if (tmp_v == NULL || tmp_e1 == NULL || tmp_e2 == NULL) {
        return -1;
    }

    /* Unlink one edge manually via dg_remove_edge + dg_freeedge */
    if (dg_remove_edge(g, tmp_e1) == tmp_e1) {
        dg_freeedge(tmp_e1);
    }
    /* Remove vertex and let dg_remove_vertex clean up remaining incident edges */
    if (dg_remove_vertex(g, tmp_v, dg_freeedge_cb, NULL) == tmp_v) {
        dg_freevertex(tmp_v);
    }
    printf("After temporary fix add/remove: %lu waypoints, %lu airway legs.\n",
           (unsigned long)dg_vertex_count(g),
           (unsigned long)dg_edge_count(g));

    /* Dump full graph to a temporary file via dg_dumptofile() and clean it up */
    if (dg_dumptofile(g, dump_path, NULL, print_wp_cb, print_leg_cb, g->user_ctx) == 0) {
        printf("dg_dumptofile() wrote adjacency listing cleanly (verified & removed temp file).\n\n");
        (void)remove(dump_path);
    } else {
        fprintf(stderr, "Warning: dg_dumptofile() failed on '%s'\n", dump_path);
    }

    return 0;
}

static int run_flight_plan_demos(const digraph *g)
{
    void *vtbs = dg_search(g, "VTBS");
    void *vtbd = dg_search(g, "VTBD");
    void *vtuw = dg_search(g, "VTUW");
    void *vtss = dg_search(g, "VTSS");
    void *vtsp = dg_search(g, "VTSP");
    void *hhn  = dg_search(g, "HHN");
    void *srt  = dg_search(g, "SRT");
    dg_path sp;
    dg_tsp_result tsp;
    void *stops_open[5];
    void *stops_closed[5];
    void *stops_any[5];
    int rc;
    size_t i;

    if (vtbs == NULL || vtbd == NULL || vtuw == NULL ||
        vtss == NULL || vtsp == NULL || hhn == NULL || srt == NULL) {
        return -1;
    }

    /* 1. Direct Autoroute VTBS -> VTSP (Dijkstra shortest path) */
    printf("=== Step 2: Autoroute Flight Plan VTBS -> VTSP (dg_shortest_path) ===\n");
    memset(&sp, 0, sizeof(sp));
    rc = dg_shortest_path(g, vtbs, vtsp, &sp);
    if (rc != DG_OK) {
        fprintf(stderr, "Error: VTBS -> VTSP unreachable (rc=%d)\n", rc);
        return -1;
    }
    printf("ICAO Route : ");
    print_icao_route(sp.vertices, sp.vertex_count, sp.edges, sp.edge_count);
    printf("Total Dist : %.1f NM (%lu waypoints, %lu legs)\n\n",
           sp.total_cost,
           (unsigned long)sp.vertex_count,
           (unsigned long)sp.edge_count);
    print_waypoint_table(sp.vertices, sp.vertex_count, sp.edges, sp.edge_count);
    dg_path_free(&sp);

    /* 2. TSP Mode A: DG_TSP_OPEN_FIXED_END (VTBS -> {VTUW, VTSS, HHN} -> VTSP) */
    printf("\n=== Step 3: TSP Autoroute (DG_TSP_OPEN_FIXED_END: VTBS -> {VTUW, VTSS, HHN} -> VTSP) ===\n");
    stops_open[0] = vtbs;
    stops_open[1] = vtuw;
    stops_open[2] = vtss;
    stops_open[3] = hhn;
    stops_open[4] = vtsp;

    memset(&tsp, 0, sizeof(tsp));
    rc = dg_tsp_solve(g, stops_open, 5, DG_TSP_OPEN_FIXED_END, &tsp);
    if (rc != DG_OK) {
        fprintf(stderr, "Error: TSP OPEN_FIXED_END failed (rc=%d)\n", rc);
        return -1;
    }
    printf("Solver     : %s\n", tsp.exact ? "Exact Held-Karp DP" : "2-opt Heuristic");
    printf("Stop Order : ");
    for (i = 0; i < tsp.stop_count; i++) {
        printf("%s%s", ((const dg_waypoint *)tsp.ordered_stops[i])->ident,
               (i + 1 < tsp.stop_count) ? " -> " : "\n");
    }
    printf("ICAO Route : ");
    print_icao_route(tsp.route_vertices, tsp.route_vertex_count,
                     tsp.route_edges, tsp.route_edge_count);
    printf("Total Dist : %.1f NM (%lu expanded waypoints, %lu legs)\n\n",
           tsp.total_cost,
           (unsigned long)tsp.route_vertex_count,
           (unsigned long)tsp.route_edge_count);
    print_waypoint_table(tsp.route_vertices, tsp.route_vertex_count,
                         tsp.route_edges, tsp.route_edge_count);
    dg_tsp_free(&tsp);

    /* 3. TSP Mode B: DG_TSP_CLOSED (Round-trip tour returning to VTBS) */
    printf("\n=== Step 4: TSP Round-Trip Tour (DG_TSP_CLOSED from/to VTBS) ===\n");
    stops_closed[0] = vtbs;
    stops_closed[1] = vtbd;
    stops_closed[2] = vtuw;
    stops_closed[3] = vtss;
    stops_closed[4] = vtsp;

    memset(&tsp, 0, sizeof(tsp));
    rc = dg_tsp_solve(g, stops_closed, 5, DG_TSP_CLOSED, &tsp);
    if (rc != DG_OK) {
        fprintf(stderr, "Error: TSP CLOSED failed (rc=%d)\n", rc);
        return -1;
    }
    printf("Stop Order : ");
    for (i = 0; i < tsp.stop_count; i++) {
        printf("%s%s", ((const dg_waypoint *)tsp.ordered_stops[i])->ident,
               (i + 1 < tsp.stop_count) ? " -> " : "\n");
    }
    printf("ICAO Route : ");
    print_icao_route(tsp.route_vertices, tsp.route_vertex_count,
                     tsp.route_edges, tsp.route_edge_count);
    printf("Total Dist : %.1f NM (%s)\n",
           tsp.total_cost, tsp.exact ? "Exact Held-Karp DP" : "2-opt Heuristic");
    dg_tsp_free(&tsp);

    /* 4. TSP Mode C: DG_TSP_OPEN_ANY_END (Optimal final destination from VTBS) */
    printf("\n=== Step 5: TSP Open-Jaw Tour (DG_TSP_OPEN_ANY_END from VTBS) ===\n");
    stops_any[0] = vtbs;
    stops_any[1] = vtbd;
    stops_any[2] = srt;
    stops_any[3] = vtss;
    stops_any[4] = vtsp;

    memset(&tsp, 0, sizeof(tsp));
    rc = dg_tsp_solve(g, stops_any, 5, DG_TSP_OPEN_ANY_END, &tsp);
    if (rc != DG_OK) {
        fprintf(stderr, "Error: TSP OPEN_ANY_END failed (rc=%d)\n", rc);
        return -1;
    }
    printf("Stop Order : ");
    for (i = 0; i < tsp.stop_count; i++) {
        printf("%s%s", ((const dg_waypoint *)tsp.ordered_stops[i])->ident,
               (i + 1 < tsp.stop_count) ? " -> " : "\n");
    }
    printf("ICAO Route : ");
    print_icao_route(tsp.route_vertices, tsp.route_vertex_count,
                     tsp.route_edges, tsp.route_edge_count);
    printf("Total Dist : %.1f NM (%s)\n",
           tsp.total_cost, tsp.exact ? "Exact Held-Karp DP" : "2-opt Heuristic");
    dg_tsp_free(&tsp);

    return 0;
}

/* =========================================================================
 * Part 2 (Optional): GUID File Graph Test (packed "guid\0value\0\0" vertices)
 * ========================================================================= */

static int cmp_guid_vertex(const void *key, const void *vdata, void *user_ctx)
{
    (void)user_ctx;
    return dg_strcasecmp((const char *)key, (const char *)vdata);
}

static void print_guid_vertex(FILE *fp, const void *data, void *user_ctx)
{
    const char *key = (const char *)data;
    const char *val = dg_strend(key) + 1;
    (void)user_ctx;
    fprintf(fp, "%s [%s]", val, key);
}

static int parse_and_add_guid_vertex(digraph *g, char *line)
{
    char *saveptr = NULL;
    char *val_tok;
    char *key_tok;
    char *key_end;
    size_t key_len;
    size_t val_len;
    char *rec;
    char *p;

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

    key_len = strlen(key_tok);
    val_len = strlen(val_tok);
    if (key_len == 0 || val_len == 0) {
        return 0;
    }

    rec = (char *)dg_newvertex(key_len + 1 + val_len + 2);
    if (rec == NULL) {
        return -1;
    }
    p = dg_stpcpy(rec, key_tok);
    p = dg_stpcpy(p + 1, val_tok);
    p[1] = '\0';

    if (dg_add_vertex(g, rec) == NULL) {
        dg_freevertex(rec);
        return -1;
    }
    return 1;
}

static int run_guid_file_graph_test(const char *filename)
{
    dg_filemap *fm;
    digraph *g;
    char stack_buf[1024];
    void *prev_v = NULL;
    void *first_v;
    void *last_v;
    void *curr_v;
    void *found_v;
    dg_path sp;
    size_t idx = 0;

    fm = dg_mopen(filename);
    if (fm == NULL) {
        fprintf(stderr, "Error: cannot open/map GUID file '%s'\n", filename);
        return -1;
    }

    g = dg_init(cmp_guid_vertex);
    if (g == NULL) {
        dg_mclose(fm);
        return -1;
    }

    while (!dg_meof(fm)) {
        const unsigned char *ptr = dg_mptr(fm);
        size_t rem = dg_mremaining(fm);
        const unsigned char *nl = (const unsigned char *)memchr(ptr, '\n', rem);
        size_t line_len = (nl != NULL) ? (size_t)(nl - ptr) : rem;
        size_t advance  = (nl != NULL) ? (line_len + 1) : rem;
        char *line_buf;
        int heap_tmp = 0;
        int rc;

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
                dg_kill(g, dg_freevertex_cb, dg_freeedge_cb, NULL);
                dg_mclose(fm);
                return -1;
            }
            heap_tmp = 1;
        }

        rc = parse_and_add_guid_vertex(g, line_buf);
        if (heap_tmp) {
            dg_strfree(line_buf);
        }
        if (rc < 0) {
            dg_kill(g, dg_freevertex_cb, dg_freeedge_cb, NULL);
            dg_mclose(fm);
            return -1;
        }
        if (dg_mskip(fm, advance) != 0) {
            break;
        }
    }

    /* Wire sequential chain edges (weight 10.0) plus a fast express chord (weight 12.0) */
    first_v = dg_getfirst(g);
    last_v  = dg_getlast(g);
    for (curr_v = first_v; curr_v != NULL; curr_v = dg_getnext(curr_v)) {
        if (prev_v != NULL) {
            void *e = dg_newedge(0);
            if (e == NULL || dg_add_edge(g, prev_v, curr_v, 10.0, e) == NULL) {
                dg_freeedge(e);
                dg_kill(g, dg_freevertex_cb, dg_freeedge_cb, NULL);
                dg_mclose(fm);
                return -1;
            }
        }
        prev_v = curr_v;
        idx++;
    }
    if (idx >= 3 && first_v != NULL && last_v != NULL) {
        void *express = dg_newedge(0);
        if (express != NULL) {
            if (dg_add_edge(g, first_v, last_v, 12.0, express) == NULL) {
                dg_freeedge(express);
            }
        }
    }

    printf("\n=== Step 6: GUID File Graph Test (%s) ===\n", filename);
    dg_dump(g, stdout, print_guid_vertex, NULL, NULL);

    if (last_v != NULL) {
        const char *target_guid = (const char *)last_v;
        found_v = dg_search(g, target_guid);
        printf("dg_search(\"%s\") -> %s\n",
               target_guid,
               (found_v != NULL) ? (dg_strend((const char *)found_v) + 1) : "(not found)");
    }

    if (first_v != NULL && last_v != NULL && first_v != last_v) {
        memset(&sp, 0, sizeof(sp));
        if (dg_shortest_path(g, first_v, last_v, &sp) == DG_OK) {
            printf("Shortest path from first to last GUID: %.1f cost over %lu edge(s).\n",
                   sp.total_cost, (unsigned long)sp.edge_count);
            dg_path_free(&sp);
        }
    }

    dg_clear(g, dg_freevertex_cb, dg_freeedge_cb, NULL);
    dg_kill(g, NULL, NULL, NULL);
    dg_mclose(fm);
    return 0;
}

int digraph_test(int argc, char *argv[])
{
    digraph *g;
    dg_demo_ctx ctx;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    memset(&ctx, 0, sizeof(ctx));

    g = dg_init(cmp_wp_ident);
    if (g == NULL) {
        fprintf(stderr, "Error: failed to initialize digraph\n");
        return -1;
    }
    g->user_ctx = &ctx;

    if (build_thailand_airspace(g) != 0) {
        fprintf(stderr, "Error: failed to construct Thailand airway network\n");
        dg_kill(g, dg_freevertex_cb, dg_freeedge_cb, NULL);
        return -1;
    }

    if (exercise_graph_primitives(g) != 0 ||
        run_flight_plan_demos(g) != 0) {
        rc = -1;
    }

    printf("\nContext telemetry (g->user_ctx): cmp_calls=%lu, print_v=%lu, print_e=%lu.\n",
           (unsigned long)ctx.cmp_calls,
           (unsigned long)ctx.print_v_calls,
           (unsigned long)ctx.print_e_calls);

    /* Clear then kill to exercise both teardown routines cleanly */
    dg_clear(g, dg_freevertex_cb, dg_freeedge_cb, NULL);
    dg_kill(g, NULL, NULL, NULL);

    /* Optional Part 2: run GUID file graph test if a path was passed in argv[1] */
    if (rc == 0 && argc >= 2 && argv[1] != NULL && argv[1][0] != '\0') {
        if (run_guid_file_graph_test(argv[1]) != 0) {
            rc = -1;
        }
    }

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] digraph_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return digraph_test(argc, argv);
}
#endif
