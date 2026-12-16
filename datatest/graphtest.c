#include "config.h"
typedef struct waypoint {
    char ident[8];
    double lat;
    double lon;
} waypoint;

typedef struct airway_leg {
    char airway[12];
} airway_leg;

static int cmp_waypoint(const void *a, const void *b)
{
    return strcmp(((const waypoint *)a)->ident, ((const waypoint *)b)->ident);
}

static void print_wp(FILE *fp, const void *data)
{
    fprintf(fp, "%s", ((const waypoint *)data)->ident);
}

static void print_aw(FILE *fp, const void *data)
{
    fprintf(fp, "%s", ((const airway_leg *)data)->airway);
}

static waypoint *add_wp(digraph *g, const char *ident)
{
    waypoint *wp = (waypoint *)dg_newvertex(sizeof(waypoint));
    if (wp != NULL) {
        strcpy(wp->ident, ident);
        dg_add_vertex(g, wp);
    }
    return wp;
}

static void add_aw(digraph *g, waypoint *from, waypoint *to,
                   const char *airway, double nm)
{
    airway_leg *leg = (airway_leg *)dg_newedge(sizeof(airway_leg));
    if (leg != NULL) {
        strcpy(leg->airway, airway);
        dg_add_edge(g, from, to, nm, leg);
    }
}

int digraph_test(void)
{
    digraph *net;
    waypoint *dep, *fix1, *fix2, *stop_a, *stop_b, *arr;
    void *plan_stops[4];
    dg_tsp_result tsp;
    size_t i;

    net = dg_init(cmp_waypoint);
    if (net == NULL) {
        return 1;
    }

    /* Build sample airway network (one-way & asymmetric legs) */
    dep    = add_wp(net, "VTBS");
    fix1   = add_wp(net, "RAYON");
    fix2   = add_wp(net, "MENAM");
    stop_a = add_wp(net, "VTCC");
    stop_b = add_wp(net, "VTSP");
    arr    = add_wp(net, "WSSS");

    add_aw(net, dep,    fix1,   "A464", 45.0);
    add_aw(net, fix1,   stop_b, "A464", 380.0);
    add_aw(net, stop_b, fix2,   "M751", 410.0);
    add_aw(net, fix2,   stop_a, "W1",   310.0);
    add_aw(net, dep,    fix2,   "W1",   35.0);
    add_aw(net, stop_a, fix1,   "A1",   340.0);
    add_aw(net, stop_a, arr,    "L642", 1180.0);
    add_aw(net, stop_b, arr,    "M751", 520.0);

    dg_dump(net, stdout, print_wp, print_aw);

    /* Solve one-way flight plan: depart VTBS, visit VTCC & VTSP in best order, arrive WSSS */
    plan_stops[0] = dep;
    plan_stops[1] = stop_a;
    plan_stops[2] = stop_b;
    plan_stops[3] = arr;

    if (dg_tsp_solve(net, plan_stops, 4, DG_TSP_OPEN_FIXED_END, &tsp) == DG_OK) {
        printf("\nOptimal Stop Sequence (total=%.1f NM, exact=%d):\n  ",
               tsp.total_cost, tsp.exact);
        for (i = 0; i < tsp.stop_count; i++) {
            printf("%s%s", ((waypoint *)tsp.ordered_stops[i])->ident,
                   (i + 1 < tsp.stop_count) ? " -> " : "\n");
        }

        printf("Expanded Airway Flight Plan:\n  ");
        for (i = 0; i < tsp.route_edge_count; i++) {
            printf("%s -[%s %.0fNM]-> ",
                   ((waypoint *)tsp.route_vertices[i])->ident,
                   ((airway_leg *)tsp.route_edges[i])->airway,
                   dg_edge_weight(tsp.route_edges[i]));
        }
        printf("%s\n", ((waypoint *)tsp.route_vertices[tsp.route_vertex_count - 1])->ident);

        dg_tsp_free(&tsp);
    }

    dg_kill(net, dg_freevertex, dg_freeedge);
    return 0;
}