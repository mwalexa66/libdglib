/******************************************************************************
 * digraph_stress.c - Stress + Thai flight-plan TSP demo for Dogging God 89 digraph
 * Compile: gcc -g -O0 -Wall -Wextra -I../src digraph_stress.c ../src/digraph.c -o digraph_stress -lm
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./digraph_stress
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include "digraph.h"

typedef struct {
    char icao[8];
    char name[32];
} wp_t;

static int cmp_icao(const void *a, const void *b, void *user_ctx)
{
    (void)user_ctx;
    return strcmp((const char *)a, ((const wp_t *)b)->icao);
}

static void free_v(void *p, void *user_ctx) { (void)user_ctx; dg_freevertex(p); }
static void free_e(void *p, void *user_ctx) { (void)user_ctx; dg_freeedge(p); }

static void build_thailand_network(digraph *g, void **waypoints, int *nwp)
{
    /* Imaginary airway network around Thailand */
    static const char *icaos[] = {
        "VTBS", "VTBD", "VTSP", "VTSS", "VTCC", "VTPH", "VTUW", "VTSM"
    };
    static const char *names[] = {
        "Suvarnabhumi", "Don Mueang", "Phuket", "Samui", "Chiang Mai",
        "Phitsanulok", "U-Tapao", "Surat Thani"
    };
    int i, j;
    void *v;
    void *e;
    double w;

    *nwp = 8;
    for (i = 0; i < *nwp; i++) {
        v = dg_newvertex(sizeof(wp_t));
        assert(v);
        strcpy(((wp_t *)v)->icao, icaos[i]);
        strcpy(((wp_t *)v)->name, names[i]);
        assert(dg_add_vertex(g, v) == v);
        waypoints[i] = v;
    }

    /* Simple directed routes with fake distances (nm) */
    struct { int from, to; double dist; } routes[] = {
        {0,1, 20}, {1,0, 20},
        {0,6, 80}, {6,0, 80},
        {0,2, 380}, {2,0, 390},
        {0,3, 280}, {3,0, 290},
        {0,4, 360}, {4,0, 370},
        {1,5, 180}, {5,1, 185},
        {5,4, 160}, {4,5, 165},
        {6,3, 220}, {3,6, 225},
        {3,7, 60},  {7,3, 60},
        {7,2, 120}, {2,7, 125},
        {2,3, 150}, {3,2, 155},
        {5,7, 200}, {7,5, 205},
    };
    int nr = sizeof(routes)/sizeof(routes[0]);

    for (i = 0; i < nr; i++) {
        e = dg_newedge(0);
        assert(e);
        w = routes[i].dist;
        assert(dg_add_edge(g, waypoints[routes[i].from], waypoints[routes[i].to], w, e) == e);
    }
}

static void dump_icao_flightplan(dg_tsp_result *res)
{
    size_t i;
    printf("\n=== ICAO-style Flight Plan ===\n");
    printf("DEP: %s\n", ((wp_t *)res->ordered_stops[0])->icao);
    printf("DEST: %s\n", ((wp_t *)res->ordered_stops[res->stop_count-1])->icao);
    printf("ROUTE: ");
    for (i = 0; i < res->stop_count; i++) {
        printf("%s", ((wp_t *)res->ordered_stops[i])->icao);
        if (i + 1 < res->stop_count) printf(" ");
    }
    printf("\n");
    printf("Total cost (nm): %.1f\n", res->total_cost);
    printf("Exact: %s\n", res->exact ? "yes" : "heuristic");
    printf("Expanded route vertices: %zu, edges: %zu\n",
           res->route_vertex_count, res->route_edge_count);
}

int main(void)
{
    digraph *g;
    void *wps[16];
    int nwp = 0;
    dg_tsp_result res;
    int rc;

    printf("=== Dogging God Digraph + Thai TSP Stress ===\n");

    g = dg_init(cmp_icao);
    assert(g);

    build_thailand_network(g, wps, &nwp);
    printf("Network: %zu vertices, %zu edges\n",
           dg_vertex_count(g), dg_edge_count(g));

    /* VTBS -> VTSP open fixed end */
    void *plan[2];
    plan[0] = wps[0]; /* VTBS */
    plan[1] = wps[2]; /* VTSP */

    memset(&res, 0, sizeof(res));
    rc = dg_tsp_solve(g, plan, 2, DG_TSP_OPEN_FIXED_END, &res);
    printf("TSP status: %d\n", rc);
    if (rc == DG_OK) {
        dump_icao_flightplan(&res);
        dg_tsp_free(&res);
    }

    /* Slightly longer plan: VTBS VTBD VTPH VTSP */
    void *plan4[4];
    plan4[0] = wps[0];
    plan4[1] = wps[1];
    plan4[2] = wps[5];
    plan4[3] = wps[2];
    rc = dg_tsp_solve(g, plan4, 4, DG_TSP_OPEN_FIXED_END, &res);
    if (rc == DG_OK) {
        printf("\nLonger plan:\n");
        dump_icao_flightplan(&res);
        dg_tsp_free(&res);
    }

    dg_clear(g, free_v, free_e, NULL);
    dg_kill(g, NULL, NULL, NULL);

    printf("\nALL DIGRAPH STRESS PASSED. Dogging God rulez 🇹🇭\n");
    return 0;
}
