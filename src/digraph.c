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
 *
 * weighted directed graph (digraph) and flight-plan TSP solver
 * strict ANSI C (C89/C90), stateless & reentrant on read-only queries
 *******************************************************************************/
#include "libdglib.h"
#include "digraph.h"
#include <float.h>
#include <stdlib.h>
#include <string.h>

#define DG_INF DBL_MAX

/****************************************************************************
 * internal validation and adjacency list helpers
 ****************************************************************************/
static int dg_vertex_belongs(const digraph *g, const dg_vertex *v)
{
    const dg_vertex *curr;

    if (g == NULL || v == NULL) {
        return 0;
    }
    if (v->index >= g->v_count) {
        return 0;
    }
    if (v->prev != NULL || v->next != NULL || g->v_head == v) {
        /* fast path when vertex is linked; confirm ownership */
        curr = v;
        while (curr->prev != NULL) {
            curr = curr->prev;
        }
        return (curr == g->v_head) ? 1 : 0;
    }
    return 0;
}

static void dg_unlink_edge_internal(digraph *g, dg_edge *e)
{
    dg_vertex *from;
    dg_vertex *to;

    from = e->from;
    to = e->to;

    if (from != NULL) {
        if (e->prev_out != NULL) {
            e->prev_out->next_out = e->next_out;
        } else {
            from->out_head = e->next_out;
        }
        if (e->next_out != NULL) {
            e->next_out->prev_out = e->prev_out;
        } else {
            from->out_tail = e->prev_out;
        }
        if (from->out_degree > 0) {
            from->out_degree--;
        }
    }

    if (to != NULL) {
        if (e->prev_in != NULL) {
            e->prev_in->next_in = e->next_in;
        } else {
            to->in_head = e->next_in;
        }
        if (e->next_in != NULL) {
            e->next_in->prev_in = e->prev_in;
        } else {
            to->in_tail = e->prev_in;
        }
        if (to->in_degree > 0) {
            to->in_degree--;
        }
    }

    e->from = NULL;
    e->to = NULL;
    e->prev_out = NULL;
    e->next_out = NULL;
    e->prev_in = NULL;
    e->next_in = NULL;

    if (g->e_count > 0) {
        g->e_count--;
    }
}

/****************************************************************************
 * graph creation, clearance, destruction
 ****************************************************************************/

/**
 * @brief Allocate and initialize an empty weighted directed graph.
 *
 * @param cmp Optional key-to-vertex comparator for dg_search() (may be NULL).
 * @return Pointer to the initialized @c digraph, or NULL on allocation failure.
 */
digraph *dg_init(dg_cmp cmp)
{
    digraph *g;

    g = (digraph *)g_dg_alloc.calloc_fn(1, sizeof(digraph));
    if (g != NULL) {
        g->v_head = NULL;
        g->v_tail = NULL;
        g->v_count = 0;
        g->e_count = 0;
        g->cmp = cmp;
    }

    return g;
}

/**
 * @brief Remove and destroy all vertices and edges, leaving @p g empty for reuse.
 *
 * @param g      Target directed graph (NULL-safe).
 * @param free_v   Optional vertex destructor callback (falls back to @c free() if NULL).
 * @param free_e   Optional edge destructor callback (falls back to @c free() if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p free_v and @p free_e.
 */
void dg_clear(digraph *g, dg_free free_v, dg_free free_e, void *user_ctx)
{
    dg_vertex *v;
    dg_vertex *next_v;
    dg_edge *e;
    dg_edge *next_e;

    if (g == NULL) {
        return;
    }

    v = g->v_head;
    while (v != NULL) {
        next_v = v->next;

        /* free all outgoing edges of v */
        e = v->out_head;
        while (e != NULL) {
            next_e = e->next_out;
            e->from = NULL;
            e->to = NULL;
            e->prev_out = NULL;
            e->next_out = NULL;
            e->prev_in = NULL;
            e->next_in = NULL;
            if (free_e != NULL) {
                free_e(DG_E_USERSPACE(e), user_ctx);
            } else {
                g_dg_alloc.free_fn(e);
            }
            e = next_e;
        }

        v->prev = NULL;
        v->next = NULL;
        v->out_head = NULL;
        v->out_tail = NULL;
        v->in_head = NULL;
        v->in_tail = NULL;
        v->out_degree = 0;
        v->in_degree = 0;
        v->index = 0;

        if (free_v != NULL) {
            free_v(DG_V_USERSPACE(v), user_ctx);
        } else {
            g_dg_alloc.free_fn(v);
        }

        v = next_v;
    }

    g->v_head = NULL;
    g->v_tail = NULL;
    g->v_count = 0;
    g->e_count = 0;
}

/**
 * @brief Clear all vertices and edges and free the @c digraph container itself.
 *
 * @param g        Target directed graph (NULL-safe).
 * @param free_v   Optional vertex destructor callback (falls back to @c free() if NULL).
 * @param free_e   Optional edge destructor callback (falls back to @c free() if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to dg_clear().
 */
void dg_kill(digraph *g, dg_free free_v, dg_free free_e, void *user_ctx)
{
    if (g != NULL) {
        dg_clear(g, free_v, free_e, user_ctx);
        g_dg_alloc.free_fn(g);
    }
}

/****************************************************************************
 * intrusive vertex and edge allocation
 ****************************************************************************/

/**
 * @brief Allocate a zero-initialized intrusive vertex header plus @p size payload bytes.
 *
 * @param size Payload size in bytes following the @c dg_vertex header.
 * @return User-space pointer (`DG_V_USERSPACE`), or NULL on overflow or OOM.
 */
void *dg_newvertex(size_t size)
{
    dg_vertex *v;

    if (size > ((size_t)-1) - sizeof(dg_vertex)) {
        return NULL;
    }

    v = (dg_vertex *)g_dg_alloc.calloc_fn(1, sizeof(dg_vertex) + size);
    return DG_V_USERSPACE(v);
}

/**
 * @brief Free an intrusive vertex previously allocated with dg_newvertex().
 *
 * @param ptr User-space vertex pointer (NULL-safe).
 */
void dg_freevertex(void *ptr)
{
    if (ptr != NULL) {
        g_dg_alloc.free_fn(DG_V_HEADER(ptr));
    }
}

void dg_freevertex_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    dg_freevertex(ptr);
}

/**
 * @brief Allocate a zero-initialized intrusive edge header plus @p size payload bytes.
 *
 * @param size Payload size in bytes following the @c dg_edge header.
 * @return User-space pointer (`DG_E_USERSPACE`), or NULL on overflow or OOM.
 */
void *dg_newedge(size_t size)
{
    dg_edge *e;

    if (size > ((size_t)-1) - sizeof(dg_edge)) {
        return NULL;
    }

    e = (dg_edge *)g_dg_alloc.calloc_fn(1, sizeof(dg_edge) + size);
    return DG_E_USERSPACE(e);
}

/**
 * @brief Free an intrusive edge previously allocated with dg_newedge().
 *
 * @param ptr User-space edge pointer (NULL-safe).
 */
void dg_freeedge(void *ptr)
{
    if (ptr != NULL) {
        g_dg_alloc.free_fn(DG_E_HEADER(ptr));
    }
}

void dg_freeedge_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    dg_freeedge(ptr);
}

/****************************************************************************
 * core vertex primitives
 ****************************************************************************/

/**
 * @brief Insert an unlinked intrusive vertex into @p g.
 *
 * @param g     Target directed graph.
 * @param vdata User-space vertex pointer allocated via dg_newvertex().
 * @return @p vdata on success, or NULL if @p g/@p vdata is NULL or already linked.
 */
void *dg_add_vertex(digraph *g, void *vdata)
{
    dg_vertex *v;

    v = DG_V_HEADER(vdata);
    if (g == NULL || v == NULL) {
        return NULL;
    }
    if (v->prev != NULL || v->next != NULL ||
        g->v_head == v || g->v_tail == v ||
        v->out_head != NULL || v->in_head != NULL ||
        v->out_degree != 0 || v->in_degree != 0) {
        return NULL;
    }

    v->prev = g->v_tail;
    v->next = NULL;
    v->out_head = NULL;
    v->out_tail = NULL;
    v->in_head = NULL;
    v->in_tail = NULL;
    v->out_degree = 0;
    v->in_degree = 0;
    v->index = g->v_count;

    if (g->v_tail != NULL) {
        g->v_tail->next = v;
    } else {
        g->v_head = v;
    }
    g->v_tail = v;
    g->v_count++;

    return vdata;
}

/**
 * @brief Search for a vertex matching @p key using the graph's @c cmp callback.
 *
 * @param g   Source directed graph.
 * @param key Key pointer passed as the first argument to @c g->cmp.
 * @return Matching user-space vertex pointer, or NULL if not found or @c cmp is NULL.
 */
void *dg_search(const digraph *g, const void *key)
{
    dg_vertex *curr;

    if (g == NULL || key == NULL || g->cmp == NULL) {
        return NULL;
    }

    for (curr = g->v_head; curr != NULL; curr = curr->next) {
        if (g->cmp(key, DG_V_USERSPACE(curr), g->user_ctx) == 0) {
            return DG_V_USERSPACE(curr);
        }
    }

    return NULL;
}

/**
 * @brief Unlink a vertex and all of its incoming and outgoing incident edges from @p g.
 *
 * @param g        Target directed graph.
 * @param vdata    User-space pointer of a vertex belonging to @p g.
 * @param free_e   Optional destructor invoked on each unlinked incident edge's user pointer.
 * @param user_ctx Opaque caller context pointer forwarded to @p free_e.
 * @return Unlinked @p vdata pointer on success, or NULL if @p vdata does not belong to @p g.
 */
void *dg_remove_vertex(digraph *g, void *vdata, dg_free free_e, void *user_ctx)
{
    dg_vertex *v;
    dg_vertex *iter;
    dg_edge *e;
    dg_edge *next_e;

    v = DG_V_HEADER(vdata);
    if (!dg_vertex_belongs(g, v)) {
        return NULL;
    }

    /* remove all outgoing edges */
    e = v->out_head;
    while (e != NULL) {
        next_e = e->next_out;
        dg_unlink_edge_internal(g, e);
        if (free_e != NULL) {
            free_e(DG_E_USERSPACE(e), user_ctx);
        }
        e = next_e;
    }

    /* remove all incoming edges */
    e = v->in_head;
    while (e != NULL) {
        next_e = e->next_in;
        dg_unlink_edge_internal(g, e);
        if (free_e != NULL) {
            free_e(DG_E_USERSPACE(e), user_ctx);
        }
        e = next_e;
    }

    /* keep dense vertex indices valid for subsequent vertices */
    for (iter = v->next; iter != NULL; iter = iter->next) {
        if (iter->index > 0) {
            iter->index--;
        }
    }

    if (v->prev != NULL) {
        v->prev->next = v->next;
    } else {
        g->v_head = v->next;
    }

    if (v->next != NULL) {
        v->next->prev = v->prev;
    } else {
        g->v_tail = v->prev;
    }

    v->prev = NULL;
    v->next = NULL;
    v->index = 0;

    if (g->v_count > 0) {
        g->v_count--;
    }

    return vdata;
}

/**
 * @brief Return the total number of vertices currently in @p g.
 *
 * @param g Source directed graph.
 * @return Vertex count (0 if @p g is NULL).
 */
size_t dg_vertex_count(const digraph *g)
{
    return (g != NULL) ? g->v_count : 0;
}

/****************************************************************************
 * core directed edge primitives
 ****************************************************************************/

/**
 * @brief Add a weighted directed edge from @p from_v to @p to_v.
 *
 * @param g      Target directed graph.
 * @param from_v Origin vertex user-space pointer (must belong to @p g).
 * @param to_v   Destination vertex user-space pointer (must belong to @p g).
 * @param weight Non-negative edge cost (must satisfy `weight >= 0.0` and not be NaN).
 * @param edata  Unlinked user-space edge pointer allocated via dg_newedge().
 * @return @p edata on success, or NULL on invalid arguments or foreign vertices.
 */
void *dg_add_edge(digraph *g, void *from_v, void *to_v, double weight, void *edata)
{
    dg_vertex *from;
    dg_vertex *to;
    dg_edge *e;

    from = DG_V_HEADER(from_v);
    to = DG_V_HEADER(to_v);
    e = DG_E_HEADER(edata);

    if (g == NULL || e == NULL || !(weight >= 0.0)) {
        return NULL;
    }
    if (e->from != NULL || e->to != NULL ||
        e->prev_out != NULL || e->next_out != NULL ||
        e->prev_in != NULL || e->next_in != NULL) {
        return NULL;
    }
    if (!dg_vertex_belongs(g, from) || !dg_vertex_belongs(g, to)) {
        return NULL;
    }

    e->from = from;
    e->to = to;
    e->weight = weight;

    /* append to from->out list */
    e->prev_out = from->out_tail;
    e->next_out = NULL;
    if (from->out_tail != NULL) {
        from->out_tail->next_out = e;
    } else {
        from->out_head = e;
    }
    from->out_tail = e;
    from->out_degree++;

    /* append to to->in list */
    e->prev_in = to->in_tail;
    e->next_in = NULL;
    if (to->in_tail != NULL) {
        to->in_tail->next_in = e;
    } else {
        to->in_head = e;
    }
    to->in_tail = e;
    to->in_degree++;

    g->e_count++;
    return edata;
}

/**
 * @brief Find the first directed edge from @p from_v to @p to_v.
 *
 * @param g      Source directed graph.
 * @param from_v Origin vertex user-space pointer.
 * @param to_v   Destination vertex user-space pointer.
 * @return User-space pointer of the first matching edge, or NULL if none exists.
 */
void *dg_find_edge(const digraph *g, const void *from_v, const void *to_v)
{
    const dg_vertex *from;
    const dg_vertex *to;
    const dg_edge *e;

    from = DG_V_HEADER(from_v);
    to = DG_V_HEADER(to_v);
    if (!dg_vertex_belongs(g, from) || !dg_vertex_belongs(g, to)) {
        return NULL;
    }

    for (e = from->out_head; e != NULL; e = e->next_out) {
        if (e->to == to) {
            return DG_E_USERSPACE(e);
        }
    }

    return NULL;
}

/**
 * @brief Find the minimum-weight directed edge among parallel edges from @p from_v to @p to_v.
 *
 * @param g      Source directed graph.
 * @param from_v Origin vertex user-space pointer.
 * @param to_v   Destination vertex user-space pointer.
 * @return User-space pointer of the lowest-weight matching edge, or NULL if none exists.
 */
void *dg_find_min_edge(const digraph *g, const void *from_v, const void *to_v)
{
    const dg_vertex *from;
    const dg_vertex *to;
    const dg_edge *e;
    const dg_edge *best;

    from = DG_V_HEADER(from_v);
    to = DG_V_HEADER(to_v);
    if (!dg_vertex_belongs(g, from) || !dg_vertex_belongs(g, to)) {
        return NULL;
    }

    best = NULL;
    for (e = from->out_head; e != NULL; e = e->next_out) {
        if (e->to == to) {
            if (best == NULL || e->weight < best->weight) {
                best = e;
            }
        }
    }

    return DG_E_USERSPACE(best);
}

/**
 * @brief Unlink a directed edge from @p g without freeing its memory.
 *
 * @param g     Target directed graph.
 * @param edata User-space edge pointer currently linked in @p g.
 * @return Unlinked @p edata pointer on success, or NULL if invalid or foreign.
 */
void *dg_remove_edge(digraph *g, void *edata)
{
    dg_edge *e;

    e = DG_E_HEADER(edata);
    if (g == NULL || e == NULL || e->from == NULL || e->to == NULL) {
        return NULL;
    }
    if (!dg_vertex_belongs(g, e->from) || !dg_vertex_belongs(g, e->to)) {
        return NULL;
    }

    dg_unlink_edge_internal(g, e);
    return edata;
}

/**
 * @brief Return the total number of directed edges currently in @p g.
 *
 * @param g Source directed graph.
 * @return Edge count (0 if @p g is NULL).
 */
size_t dg_edge_count(const digraph *g)
{
    return (g != NULL) ? g->e_count : 0;
}

/**
 * @brief Return the weight assigned to @p edata.
 *
 * @param edata User-space edge pointer.
 * @return Edge weight (0.0 if @p edata is NULL).
 */
double dg_edge_weight(const void *edata)
{
    const dg_edge *e = DG_E_HEADER(edata);
    return (e != NULL) ? e->weight : 0.0;
}

/**
 * @brief Update the weight of @p edata if @p weight is non-negative and not NaN.
 *
 * @param edata  User-space edge pointer.
 * @param weight New non-negative edge cost.
 */
void dg_set_edge_weight(void *edata, double weight)
{
    dg_edge *e = DG_E_HEADER(edata);
    if (e != NULL && weight >= 0.0) {
        e->weight = weight;
    }
}

/**
 * @brief Return the origin vertex user-space pointer of @p edata.
 *
 * @param edata User-space edge pointer.
 * @return Origin vertex payload pointer, or NULL if @p edata is NULL or unlinked.
 */
void *dg_edge_from(const void *edata)
{
    const dg_edge *e = DG_E_HEADER(edata);
    return (e != NULL) ? DG_V_USERSPACE(e->from) : NULL;
}

/**
 * @brief Return the destination vertex user-space pointer of @p edata.
 *
 * @param edata User-space edge pointer.
 * @return Destination vertex payload pointer, or NULL if @p edata is NULL or unlinked.
 */
void *dg_edge_to(const void *edata)
{
    const dg_edge *e = DG_E_HEADER(edata);
    return (e != NULL) ? DG_V_USERSPACE(e->to) : NULL;
}

/****************************************************************************
 * vertex list and incident adjacency walkers
 ****************************************************************************/

/**
 * @brief Return the first vertex in @p g's insertion-ordered vertex list.
 *
 * @param g Source directed graph.
 * @return First user-space vertex pointer, or NULL if empty.
 */
void *dg_getfirst(const digraph *g)
{
    return (g != NULL) ? DG_V_USERSPACE(g->v_head) : NULL;
}

/**
 * @brief Return the last vertex in @p g's insertion-ordered vertex list.
 *
 * @param g Source directed graph.
 * @return Last user-space vertex pointer, or NULL if empty.
 */
void *dg_getlast(const digraph *g)
{
    return (g != NULL) ? DG_V_USERSPACE(g->v_tail) : NULL;
}

/**
 * @brief Return the next vertex after @p vdata in the graph's vertex list.
 *
 * @param vdata Current user-space vertex pointer.
 * @return Next user-space vertex pointer, or NULL at the end of the list.
 */
void *dg_getnext(const void *vdata)
{
    const dg_vertex *v = DG_V_HEADER(vdata);
    return (v != NULL) ? DG_V_USERSPACE(v->next) : NULL;
}

/**
 * @brief Return the previous vertex before @p vdata in the graph's vertex list.
 *
 * @param vdata Current user-space vertex pointer.
 * @return Previous user-space vertex pointer, or NULL at the start of the list.
 */
void *dg_getprev(const void *vdata)
{
    const dg_vertex *v = DG_V_HEADER(vdata);
    return (v != NULL) ? DG_V_USERSPACE(v->prev) : NULL;
}

/**
 * @brief Return the first outgoing directed edge leaving @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return First outgoing user-space edge pointer, or NULL if @c out_degree == 0.
 */
void *dg_first_out(const void *vdata)
{
    const dg_vertex *v = DG_V_HEADER(vdata);
    return (v != NULL) ? DG_E_USERSPACE(v->out_head) : NULL;
}

/**
 * @brief Return the last outgoing directed edge leaving @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return Last outgoing user-space edge pointer, or NULL if @c out_degree == 0.
 */
void *dg_last_out(const void *vdata)
{
    const dg_vertex *v = DG_V_HEADER(vdata);
    return (v != NULL) ? DG_E_USERSPACE(v->out_tail) : NULL;
}

/**
 * @brief Return the next outgoing edge leaving the same origin vertex after @p edata.
 *
 * @param edata Current user-space edge pointer.
 * @return Next outgoing user-space edge pointer, or NULL at the end of the list.
 */
void *dg_next_out(const void *edata)
{
    const dg_edge *e = DG_E_HEADER(edata);
    return (e != NULL) ? DG_E_USERSPACE(e->next_out) : NULL;
}

/**
 * @brief Return the previous outgoing edge leaving the same origin vertex before @p edata.
 *
 * @param edata Current user-space edge pointer.
 * @return Previous outgoing user-space edge pointer, or NULL at the start of the list.
 */
void *dg_prev_out(const void *edata)
{
    const dg_edge *e = DG_E_HEADER(edata);
    return (e != NULL) ? DG_E_USERSPACE(e->prev_out) : NULL;
}

/**
 * @brief Return the out-degree (number of outgoing edges) of @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return Outgoing edge count (0 if @p vdata is NULL).
 */
size_t dg_out_degree(const void *vdata)
{
    const dg_vertex *v = DG_V_HEADER(vdata);
    return (v != NULL) ? v->out_degree : 0;
}

/**
 * @brief Return the first incoming directed edge entering @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return First incoming user-space edge pointer, or NULL if @c in_degree == 0.
 */
void *dg_first_in(const void *vdata)
{
    const dg_vertex *v = DG_V_HEADER(vdata);
    return (v != NULL) ? DG_E_USERSPACE(v->in_head) : NULL;
}

/**
 * @brief Return the last incoming directed edge entering @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return Last incoming user-space edge pointer, or NULL if @c in_degree == 0.
 */
void *dg_last_in(const void *vdata)
{
    const dg_vertex *v = DG_V_HEADER(vdata);
    return (v != NULL) ? DG_E_USERSPACE(v->in_tail) : NULL;
}

/**
 * @brief Return the next incoming edge entering the same destination vertex after @p edata.
 *
 * @param edata Current user-space edge pointer.
 * @return Next incoming user-space edge pointer, or NULL at the end of the list.
 */
void *dg_next_in(const void *edata)
{
    const dg_edge *e = DG_E_HEADER(edata);
    return (e != NULL) ? DG_E_USERSPACE(e->next_in) : NULL;
}

/**
 * @brief Return the previous incoming edge entering the same destination vertex before @p edata.
 *
 * @param edata Current user-space edge pointer.
 * @return Previous incoming user-space edge pointer, or NULL at the start of the list.
 */
void *dg_prev_in(const void *edata)
{
    const dg_edge *e = DG_E_HEADER(edata);
    return (e != NULL) ? DG_E_USERSPACE(e->prev_in) : NULL;
}

/**
 * @brief Return the in-degree (number of incoming edges) of @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return Incoming edge count (0 if @p vdata is NULL).
 */
size_t dg_in_degree(const void *vdata)
{
    const dg_vertex *v = DG_V_HEADER(vdata);
    return (v != NULL) ? v->in_degree : 0;
}

/****************************************************************************
 * internal indexed binary min-heap & Dijkstra shortest-path engine
 ****************************************************************************/
typedef struct dg_minheap {
    size_t *heap;     /* vertex indices stored in heap */
    size_t *pos;      /* heap position per vertex index ((size_t)-1 if absent) */
    const double *dist;
    size_t size;
} dg_minheap;

static void dg_heap_swap(dg_minheap *h, size_t i, size_t j)
{
    size_t vi;
    size_t vj;

    vi = h->heap[i];
    vj = h->heap[j];
    h->heap[i] = vj;
    h->heap[j] = vi;
    h->pos[vj] = i;
    h->pos[vi] = j;
}

static void dg_heap_sift_up(dg_minheap *h, size_t idx)
{
    size_t parent;

    while (idx > 0) {
        parent = (idx - 1) >> 1;
        if (h->dist[h->heap[idx]] < h->dist[h->heap[parent]]) {
            dg_heap_swap(h, idx, parent);
            idx = parent;
        } else {
            break;
        }
    }
}

static void dg_heap_sift_down(dg_minheap *h, size_t idx)
{
    size_t left;
    size_t right;
    size_t smallest;

    for (;;) {
        left = (idx << 1) + 1;
        right = left + 1;
        smallest = idx;

        if (left < h->size && h->dist[h->heap[left]] < h->dist[h->heap[smallest]]) {
            smallest = left;
        }
        if (right < h->size && h->dist[h->heap[right]] < h->dist[h->heap[smallest]]) {
            smallest = right;
        }
        if (smallest != idx) {
            dg_heap_swap(h, idx, smallest);
            idx = smallest;
        } else {
            break;
        }
    }
}

static void dg_heap_push_or_decrease(dg_minheap *h, size_t v_idx)
{
    size_t p;

    p = h->pos[v_idx];
    if (p == (size_t)-1) {
        p = h->size++;
        h->heap[p] = v_idx;
        h->pos[v_idx] = p;
    }
    dg_heap_sift_up(h, p);
}

static size_t dg_heap_pop_min(dg_minheap *h)
{
    size_t min_v;

    min_v = h->heap[0];
    h->pos[min_v] = (size_t)-1;
    h->size--;
    if (h->size > 0) {
        h->heap[0] = h->heap[h->size];
        h->pos[h->heap[0]] = 0;
        dg_heap_sift_down(h, 0);
    }
    return min_v;
}

/*
 * runs Dijkstra from `src` over `g` using caller-supplied workspace buffers.
 * if `goal != NULL`, stops as soon as `goal` is settled.
 */
static void dg_dijkstra_run(const digraph *g, const dg_vertex *src,
                            const dg_vertex *goal, dg_vertex * const *v_table,
                            double *dist, dg_edge **prev_edge,
                            size_t *heap_buf, size_t *pos_buf)
{
    dg_minheap h;
    size_t n;
    size_t i;
    size_t u_idx;
    size_t v_idx;
    const dg_vertex *u;
    dg_edge *e;
    double nd;

    n = g->v_count;
    for (i = 0; i < n; i++) {
        dist[i] = DG_INF;
        prev_edge[i] = NULL;
        pos_buf[i] = (size_t)-1;
    }

    h.heap = heap_buf;
    h.pos = pos_buf;
    h.dist = dist;
    h.size = 0;

    dist[src->index] = 0.0;
    dg_heap_push_or_decrease(&h, src->index);

    while (h.size > 0) {
        u_idx = dg_heap_pop_min(&h);
        u = v_table[u_idx];

        if (goal != NULL && u == goal) {
            break;
        }

        for (e = u->out_head; e != NULL; e = e->next_out) {
            v_idx = e->to->index;
            if (dist[u_idx] < DG_INF - e->weight) {
                nd = dist[u_idx] + e->weight;
                if (nd < dist[v_idx]) {
                    dist[v_idx] = nd;
                    prev_edge[v_idx] = e;
                    dg_heap_push_or_decrease(&h, v_idx);
                }
            }
        }
    }
}

/****************************************************************************
 * shortest path (Dijkstra) between two vertices
 ****************************************************************************/

/**
 * @brief Compute the minimum-cost directed path from @p start_v to @p goal_v via Dijkstra.
 *
 * @param g        Source directed graph.
 * @param start_v  Origin vertex user-space pointer belonging to @p g.
 * @param goal_v   Destination vertex user-space pointer belonging to @p g.
 * @param out_path Output structure receiving the shortest vertex/edge sequence and cost.
 * @return @ref DG_OK on success, or @ref DG_ERR_INVALID, @ref DG_ERR_NOMEM,
 *         or @ref DG_ERR_UNREACHABLE.
 */
int dg_shortest_path(const digraph *g, void *start_v, void *goal_v, dg_path *out_path)
{
    const dg_vertex *src;
    const dg_vertex *dst;
    dg_vertex **v_table;
    double *dist;
    dg_edge **prev_edge;
    size_t *heap_buf;
    size_t *pos_buf;
    dg_vertex *curr;
    const dg_vertex *walk;
    const dg_edge *pe;
    size_t n;
    size_t i;
    size_t edges_len;
    size_t max_slot;
    int rc;

    if (out_path != NULL) {
        memset(out_path, 0, sizeof(dg_path));
    }
    if (g == NULL || out_path == NULL) {
        return DG_ERR_INVALID;
    }

    src = DG_V_HEADER(start_v);
    dst = DG_V_HEADER(goal_v);
    if (!dg_vertex_belongs(g, src) || !dg_vertex_belongs(g, dst)) {
        return DG_ERR_INVALID;
    }

    if (src == dst) {
        out_path->vertices = (void **)g_dg_alloc.malloc_fn(sizeof(void *));
        if (out_path->vertices == NULL) {
            return DG_ERR_NOMEM;
        }
        out_path->vertices[0] = start_v;
        out_path->vertex_count = 1;
        out_path->edges = NULL;
        out_path->edge_count = 0;
        out_path->total_cost = 0.0;
        return DG_OK;
    }

    n = g->v_count;
    max_slot = (sizeof(double) > sizeof(void *)) ? sizeof(double) : sizeof(void *);
    if (n > ((size_t)-1) / max_slot) {
        return DG_ERR_NOMEM;
    }

    v_table = (dg_vertex **)g_dg_alloc.malloc_fn(n * sizeof(dg_vertex *));
    dist = (double *)g_dg_alloc.malloc_fn(n * sizeof(double));
    prev_edge = (dg_edge **)g_dg_alloc.malloc_fn(n * sizeof(dg_edge *));
    heap_buf = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
    pos_buf = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));

    if (v_table == NULL || dist == NULL || prev_edge == NULL ||
        heap_buf == NULL || pos_buf == NULL) {
        g_dg_alloc.free_fn(v_table);
        g_dg_alloc.free_fn(dist);
        g_dg_alloc.free_fn(prev_edge);
        g_dg_alloc.free_fn(heap_buf);
        g_dg_alloc.free_fn(pos_buf);
        return DG_ERR_NOMEM;
    }

    i = 0;
    for (curr = g->v_head; curr != NULL; curr = curr->next) {
        v_table[i++] = curr;
    }

    dg_dijkstra_run(g, src, dst, v_table, dist, prev_edge, heap_buf, pos_buf);

    if (dist[dst->index] >= DG_INF) {
        rc = DG_ERR_UNREACHABLE;
        goto cleanup;
    }

    /* count hops backwards from dst to src */
    edges_len = 0;
    walk = dst;
    while (walk != src) {
        pe = prev_edge[walk->index];
        if (pe == NULL) {
            rc = DG_ERR_UNREACHABLE;
            goto cleanup;
        }
        edges_len++;
        walk = pe->from;
    }

    out_path->vertices = (void **)g_dg_alloc.malloc_fn((edges_len + 1) * sizeof(void *));
    out_path->edges = (void **)g_dg_alloc.malloc_fn(edges_len * sizeof(void *));
    if (out_path->vertices == NULL || out_path->edges == NULL) {
        dg_path_free(out_path);
        rc = DG_ERR_NOMEM;
        goto cleanup;
    }

    out_path->vertex_count = edges_len + 1;
    out_path->edge_count = edges_len;
    out_path->total_cost = dist[dst->index];

    walk = dst;
    i = edges_len;
    while (i > 0) {
        pe = prev_edge[walk->index];
        out_path->vertices[i] = DG_V_USERSPACE(walk);
        out_path->edges[i - 1] = DG_E_USERSPACE(pe);
        walk = pe->from;
        i--;
    }
    out_path->vertices[0] = start_v;
    rc = DG_OK;

cleanup:
    g_dg_alloc.free_fn(v_table);
    g_dg_alloc.free_fn(dist);
    g_dg_alloc.free_fn(prev_edge);
    g_dg_alloc.free_fn(heap_buf);
    g_dg_alloc.free_fn(pos_buf);
    return rc;
}

/**
 * @brief Free the dynamic arrays inside a @c dg_path structure and zero its fields.
 *
 * @param path Path structure populated by dg_shortest_path() (NULL-safe).
 */
void dg_path_free(dg_path *path)
{
    if (path != NULL) {
        g_dg_alloc.free_fn(path->vertices);
        g_dg_alloc.free_fn(path->edges);
        memset(path, 0, sizeof(dg_path));
    }
}

/****************************************************************************
 * dedicated Travelling Salesman Problem (TSP) flight-plan solver
 ****************************************************************************/
static int dg_tsp_held_karp(size_t k, const double *cost_mat, int mode,
                            size_t *tour_indices, size_t *out_tour_len,
                            double *out_total_cost)
{
    size_t num_bits;
    size_t num_masks;
    size_t table_elems;
    size_t max_slot;
    double *dp;
    int *parent;
    size_t mask;
    size_t full_mask;
    size_t last;
    size_t next;
    size_t bit_last;
    size_t bit_next;
    size_t first_free;
    size_t last_free;
    double cur_cost;
    double cand_cost;
    double best_cost;
    size_t best_last;
    size_t pos;
    int prev_node;

    if (k < 2 || (mode == DG_TSP_OPEN_FIXED_END && k < 3)) {
        return DG_ERR_INVALID;
    }

    /* determine set of permutable intermediate stop indices */
    if (mode == DG_TSP_OPEN_FIXED_END) {
        first_free = 1;
        last_free = k - 2;
        num_bits = k - 2;
    } else {
        first_free = 1;
        last_free = k - 1;
        num_bits = k - 1;
    }

    num_masks = (size_t)1 << num_bits;
    max_slot = (sizeof(double) > sizeof(int)) ? sizeof(double) : sizeof(int);
    if (num_masks > ((size_t)-1) / k) {
        return DG_ERR_NOMEM;
    }
    table_elems = num_masks * k;
    if (table_elems > ((size_t)-1) / max_slot) {
        return DG_ERR_NOMEM;
    }

    dp = (double *)g_dg_alloc.malloc_fn(table_elems * sizeof(double));
    parent = (int *)g_dg_alloc.malloc_fn(table_elems * sizeof(int));
    if (dp == NULL || parent == NULL) {
        g_dg_alloc.free_fn(dp);
        g_dg_alloc.free_fn(parent);
        return DG_ERR_NOMEM;
    }

    for (mask = 0; mask < table_elems; mask++) {
        dp[mask] = DG_INF;
        parent[mask] = -1;
    }

    /* base cases: direct shortest paths from start stop 0 */
    for (last = first_free; last <= last_free; last++) {
        bit_last = (size_t)1 << (last - first_free);
        dp[bit_last * k + last] = cost_mat[0 * k + last];
        parent[bit_last * k + last] = 0;
    }

    /* bottom-up subset transitions */
    for (mask = 1; mask < num_masks; mask++) {
        for (last = first_free; last <= last_free; last++) {
            bit_last = (size_t)1 << (last - first_free);
            if ((mask & bit_last) == 0) {
                continue;
            }
            cur_cost = dp[mask * k + last];
            if (cur_cost >= DG_INF) {
                continue;
            }

            for (next = first_free; next <= last_free; next++) {
                bit_next = (size_t)1 << (next - first_free);
                if ((mask & bit_next) != 0) {
                    continue;
                }
                if (cost_mat[last * k + next] >= DG_INF - cur_cost) {
                    continue;
                }
                cand_cost = cur_cost + cost_mat[last * k + next];
                if (cand_cost < dp[(mask | bit_next) * k + next]) {
                    dp[(mask | bit_next) * k + next] = cand_cost;
                    parent[(mask | bit_next) * k + next] = (int)last;
                }
            }
        }
    }

    full_mask = num_masks - 1;
    best_cost = DG_INF;
    best_last = (size_t)-1;

    for (last = first_free; last <= last_free; last++) {
        cur_cost = dp[full_mask * k + last];
        if (cur_cost >= DG_INF) {
            continue;
        }
        if (mode == DG_TSP_CLOSED) {
            if (cost_mat[last * k + 0] >= DG_INF - cur_cost) {
                continue;
            }
            cand_cost = cur_cost + cost_mat[last * k + 0];
        } else if (mode == DG_TSP_OPEN_FIXED_END) {
            if (cost_mat[last * k + (k - 1)] >= DG_INF - cur_cost) {
                continue;
            }
            cand_cost = cur_cost + cost_mat[last * k + (k - 1)];
        } else {
            cand_cost = cur_cost;
        }

        if (cand_cost < best_cost) {
            best_cost = cand_cost;
            best_last = last;
        }
    }

    if (best_last == (size_t)-1 || best_cost >= DG_INF) {
        g_dg_alloc.free_fn(dp);
        g_dg_alloc.free_fn(parent);
        return DG_ERR_UNREACHABLE;
    }

    /* reconstruct optimal stop sequence */
    if (mode == DG_TSP_CLOSED) {
        *out_tour_len = k + 1;
        tour_indices[0] = 0;
        tour_indices[k] = 0;
        pos = k - 1;
    } else if (mode == DG_TSP_OPEN_FIXED_END) {
        *out_tour_len = k;
        tour_indices[0] = 0;
        tour_indices[k - 1] = k - 1;
        pos = k - 2;
    } else {
        *out_tour_len = k;
        tour_indices[0] = 0;
        pos = k - 1;
    }

    mask = full_mask;
    last = best_last;
    while (pos >= 1) {
        tour_indices[pos] = last;
        prev_node = parent[mask * k + last];
        mask &= ~((size_t)1 << (last - first_free));
        if (prev_node <= 0) {
            break;
        }
        last = (size_t)prev_node;
        pos--;
    }

    *out_total_cost = best_cost;
    g_dg_alloc.free_fn(dp);
    g_dg_alloc.free_fn(parent);
    return DG_OK;
}

static double dg_tsp_eval_tour_cost(size_t k, const double *cost_mat,
                                    const size_t *tour, size_t tour_len)
{
    double total;
    double step;
    size_t i;

    total = 0.0;
    for (i = 0; i + 1 < tour_len; i++) {
        step = cost_mat[tour[i] * k + tour[i + 1]];
        if (step >= DG_INF - total) {
            return DG_INF;
        }
        total += step;
    }
    return total;
}

/*
 * asymmetric Nearest-Neighbor + 2-opt local search fallback for K > 15 stops
 */
static int dg_tsp_heuristic_2opt(size_t k, const double *cost_mat, int mode,
                                 size_t *tour_indices, size_t *out_tour_len,
                                 double *out_total_cost)
{
    unsigned char *visited;
    size_t *cand;
    size_t tour_len;
    size_t free_end;
    size_t cur;
    size_t step;
    size_t j;
    size_t best_j;
    double best_d;
    double cur_cost;
    double new_cost;
    int improved;
    size_t i;
    size_t rev_l;
    size_t rev_r;
    size_t tmp;

    if (k < 2 || (mode == DG_TSP_OPEN_FIXED_END && k < 3)) {
        return DG_ERR_INVALID;
    }

    visited = (unsigned char *)g_dg_alloc.calloc_fn(k, sizeof(unsigned char));
    cand = (size_t *)g_dg_alloc.malloc_fn((k + 1) * sizeof(size_t));
    if (visited == NULL || cand == NULL) {
        g_dg_alloc.free_fn(visited);
        g_dg_alloc.free_fn(cand);
        return DG_ERR_NOMEM;
    }

    tour_indices[0] = 0;
    visited[0] = 1;

    if (mode == DG_TSP_OPEN_FIXED_END) {
        visited[k - 1] = 1;
        free_end = k - 2;
        tour_len = k;
        tour_indices[k - 1] = k - 1;
    } else if (mode == DG_TSP_CLOSED) {
        free_end = k - 1;
        tour_len = k + 1;
        tour_indices[k] = 0;
    } else {
        free_end = k - 1;
        tour_len = k;
    }

    cur = 0;
    for (step = 1; step <= free_end; step++) {
        best_j = (size_t)-1;
        best_d = DG_INF;
        for (j = 1; j < k; j++) {
            if (!visited[j] && cost_mat[cur * k + j] < best_d) {
                best_d = cost_mat[cur * k + j];
                best_j = j;
            }
        }
        if (best_j == (size_t)-1) {
            g_dg_alloc.free_fn(visited);
            g_dg_alloc.free_fn(cand);
            return DG_ERR_UNREACHABLE;
        }
        visited[best_j] = 1;
        tour_indices[step] = best_j;
        cur = best_j;
    }

    cur_cost = dg_tsp_eval_tour_cost(k, cost_mat, tour_indices, tour_len);
    if (cur_cost >= DG_INF) {
        g_dg_alloc.free_fn(visited);
        g_dg_alloc.free_fn(cand);
        return DG_ERR_UNREACHABLE;
    }

    /* asymmetric 2-opt refinement over mutable middle stops [1 .. free_end] */
    improved = 1;
    while (improved && free_end >= 2) {
        improved = 0;
        for (i = 1; i < free_end; i++) {
            for (j = i + 1; j <= free_end; j++) {
                memcpy(cand, tour_indices, tour_len * sizeof(size_t));
                rev_l = i;
                rev_r = j;
                while (rev_l < rev_r) {
                    tmp = cand[rev_l];
                    cand[rev_l] = cand[rev_r];
                    cand[rev_r] = tmp;
                    rev_l++;
                    rev_r--;
                }
                new_cost = dg_tsp_eval_tour_cost(k, cost_mat, cand, tour_len);
                if (new_cost + 1e-12 < cur_cost) {
                    memcpy(tour_indices, cand, tour_len * sizeof(size_t));
                    cur_cost = new_cost;
                    improved = 1;
                }
            }
        }
    }

    *out_tour_len = tour_len;
    *out_total_cost = cur_cost;
    g_dg_alloc.free_fn(visited);
    g_dg_alloc.free_fn(cand);
    return DG_OK;
}

/**
 * @brief Solve the asymmetric flight-plan Travelling Salesman Problem over @p waypoints.
 *
 * @param g          Source directed graph.
 * @param waypoints  Array of @p count vertex user-space pointers belonging to @p g.
 * @param count      Number of waypoints in @p waypoints (must be >= 1).
 * @param mode       Tour mode: @ref DG_TSP_CLOSED, @ref DG_TSP_OPEN_FIXED_END,
 *                   or @ref DG_TSP_OPEN_ANY_END.
 * @param out_result Output structure receiving ordered stops, expanded route, and status.
 * @return @ref DG_OK on success, or @ref DG_ERR_INVALID, @ref DG_ERR_NOMEM,
 *         or @ref DG_ERR_UNREACHABLE.
 */
int dg_tsp_solve(const digraph *g, void * const *waypoints, size_t count,
                 int mode, dg_tsp_result *out_result)
{
    dg_vertex **v_table;
    double *dist;
    dg_edge **prev_edge;
    size_t *heap_buf;
    size_t *pos_buf;
    double *cost_mat;
    dg_edge **all_prev;
    size_t *tour_indices;
    dg_vertex *curr;
    const dg_vertex *walk;
    const dg_vertex *src;
    const dg_vertex *dst;
    const dg_edge *pe;
    dg_edge * const *leg_prev;
    size_t n;
    size_t i;
    size_t j;
    size_t tour_len;
    size_t total_edges;
    size_t leg_edges;
    size_t write_v;
    size_t write_e;
    size_t max_slot;
    int rc;

    if (out_result != NULL) {
        memset(out_result, 0, sizeof(dg_tsp_result));
    }
    if (g == NULL || waypoints == NULL || count == 0 || out_result == NULL) {
        if (out_result != NULL) {
            out_result->status = DG_ERR_INVALID;
        }
        return DG_ERR_INVALID;
    }
    if (mode < DG_TSP_CLOSED || mode > DG_TSP_OPEN_ANY_END) {
        out_result->status = DG_ERR_INVALID;
        return DG_ERR_INVALID;
    }

    for (i = 0; i < count; i++) {
        if (!dg_vertex_belongs(g, DG_V_HEADER(waypoints[i]))) {
            out_result->status = DG_ERR_INVALID;
            return DG_ERR_INVALID;
        }
    }

    /* degenerate single-waypoint flight plan */
    if (count == 1) {
        out_result->ordered_stops = (void **)g_dg_alloc.malloc_fn(sizeof(void *));
        out_result->route_vertices = (void **)g_dg_alloc.malloc_fn(sizeof(void *));
        if (out_result->ordered_stops == NULL || out_result->route_vertices == NULL) {
            dg_tsp_free(out_result);
            out_result->status = DG_ERR_NOMEM;
            return DG_ERR_NOMEM;
        }
        out_result->ordered_stops[0] = waypoints[0];
        out_result->stop_count = 1;
        out_result->route_vertices[0] = waypoints[0];
        out_result->route_vertex_count = 1;
        out_result->route_edges = NULL;
        out_result->route_edge_count = 0;
        out_result->total_cost = 0.0;
        out_result->exact = 1;
        out_result->status = DG_OK;
        return DG_OK;
    }

    n = g->v_count;
    max_slot = (sizeof(double) > sizeof(void *)) ? sizeof(double) : sizeof(void *);
    if (n > ((size_t)-1) / max_slot ||
        count > ((size_t)-1) / count ||
        (count * count) > ((size_t)-1) / sizeof(double) ||
        count > ((size_t)-1) / n ||
        (count * n) > ((size_t)-1) / sizeof(dg_edge *)) {
        out_result->status = DG_ERR_NOMEM;
        return DG_ERR_NOMEM;
    }

    v_table = (dg_vertex **)g_dg_alloc.malloc_fn(n * sizeof(dg_vertex *));
    dist = (double *)g_dg_alloc.malloc_fn(n * sizeof(double));
    prev_edge = (dg_edge **)g_dg_alloc.malloc_fn(n * sizeof(dg_edge *));
    heap_buf = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
    pos_buf = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
    cost_mat = (double *)g_dg_alloc.malloc_fn(count * count * sizeof(double));
    all_prev = (dg_edge **)g_dg_alloc.malloc_fn(count * n * sizeof(dg_edge *));
    tour_indices = (size_t *)g_dg_alloc.malloc_fn((count + 1) * sizeof(size_t));

    if (v_table == NULL || dist == NULL || prev_edge == NULL ||
        heap_buf == NULL || pos_buf == NULL || cost_mat == NULL ||
        all_prev == NULL || tour_indices == NULL) {
        rc = DG_ERR_NOMEM;
        goto cleanup;
    }

    i = 0;
    for (curr = g->v_head; curr != NULL; curr = curr->next) {
        v_table[i++] = curr;
    }

    /* Stage 1: run multi-source Dijkstra from every required waypoint */
    for (i = 0; i < count; i++) {
        src = DG_V_HEADER(waypoints[i]);
        dg_dijkstra_run(g, src, NULL, v_table, dist, prev_edge, heap_buf, pos_buf);
        memcpy(all_prev + (i * n), prev_edge, n * sizeof(dg_edge *));
        for (j = 0; j < count; j++) {
            dst = DG_V_HEADER(waypoints[j]);
            cost_mat[i * count + j] = dist[dst->index];
        }
    }

    /* Stage 2: solve TSP over the K x K reduced waypoint cost matrix */
    tour_len = 0;
    if (count == 2 && mode != DG_TSP_CLOSED) {
        if (cost_mat[0 * count + 1] >= DG_INF) {
            rc = DG_ERR_UNREACHABLE;
            goto cleanup;
        }
        tour_indices[0] = 0;
        tour_indices[1] = 1;
        tour_len = 2;
        out_result->total_cost = cost_mat[0 * count + 1];
        out_result->exact = 1;
        rc = DG_OK;
    } else if (count <= DG_TSP_EXACT_MAX_STOPS) {
        out_result->exact = 1;
        rc = dg_tsp_held_karp(count, cost_mat, mode, tour_indices,
                              &tour_len, &out_result->total_cost);
    } else {
        out_result->exact = 0;
        rc = dg_tsp_heuristic_2opt(count, cost_mat, mode, tour_indices,
                                   &tour_len, &out_result->total_cost);
    }

    if (rc != DG_OK) {
        goto cleanup;
    }

    /* Stage 3: expand airway legs into full waypoint and edge sequences */
    total_edges = 0;
    for (i = 0; i + 1 < tour_len; i++) {
        src = DG_V_HEADER(waypoints[tour_indices[i]]);
        dst = DG_V_HEADER(waypoints[tour_indices[i + 1]]);
        leg_prev = all_prev + (tour_indices[i] * n);

        walk = dst;
        while (walk != src) {
            pe = leg_prev[walk->index];
            if (pe == NULL) {
                rc = DG_ERR_UNREACHABLE;
                goto cleanup;
            }
            total_edges++;
            walk = pe->from;
        }
    }

    out_result->ordered_stops = (void **)g_dg_alloc.malloc_fn(tour_len * sizeof(void *));
    out_result->route_vertices = (void **)g_dg_alloc.malloc_fn((total_edges + 1) * sizeof(void *));
    out_result->route_edges = (total_edges > 0)
        ? (void **)g_dg_alloc.malloc_fn(total_edges * sizeof(void *))
        : NULL;

    if (out_result->ordered_stops == NULL || out_result->route_vertices == NULL ||
        (total_edges > 0 && out_result->route_edges == NULL)) {
        dg_tsp_free(out_result);
        rc = DG_ERR_NOMEM;
        goto cleanup;
    }

    for (i = 0; i < tour_len; i++) {
        out_result->ordered_stops[i] = waypoints[tour_indices[i]];
    }
    out_result->stop_count = tour_len;
    out_result->route_vertex_count = total_edges + 1;
    out_result->route_edge_count = total_edges;

    out_result->route_vertices[0] = waypoints[tour_indices[0]];
    write_v = 1;
    write_e = 0;

    for (i = 0; i + 1 < tour_len; i++) {
        src = DG_V_HEADER(waypoints[tour_indices[i]]);
        dst = DG_V_HEADER(waypoints[tour_indices[i + 1]]);
        leg_prev = all_prev + (tour_indices[i] * n);

        leg_edges = 0;
        walk = dst;
        while (walk != src) {
            leg_edges++;
            walk = leg_prev[walk->index]->from;
        }

        walk = dst;
        j = leg_edges;
        while (j > 0) {
            pe = leg_prev[walk->index];
            out_result->route_vertices[write_v + j - 1] = DG_V_USERSPACE(walk);
            out_result->route_edges[write_e + j - 1] = DG_E_USERSPACE(pe);
            walk = pe->from;
            j--;
        }
        write_v += leg_edges;
        write_e += leg_edges;
    }

    rc = DG_OK;

cleanup:
    g_dg_alloc.free_fn(v_table);
    g_dg_alloc.free_fn(dist);
    g_dg_alloc.free_fn(prev_edge);
    g_dg_alloc.free_fn(heap_buf);
    g_dg_alloc.free_fn(pos_buf);
    g_dg_alloc.free_fn(cost_mat);
    g_dg_alloc.free_fn(all_prev);
    g_dg_alloc.free_fn(tour_indices);

    if (out_result != NULL) {
        out_result->status = rc;
    }
    return rc;
}

/**
 * @brief Free all result arrays owned by @p res and zero its fields.
 *
 * @param res Result structure populated by dg_tsp_solve() (NULL-safe).
 */
void dg_tsp_free(dg_tsp_result *res)
{
    if (res != NULL) {
        g_dg_alloc.free_fn(res->ordered_stops);
        g_dg_alloc.free_fn(res->route_vertices);
        g_dg_alloc.free_fn(res->route_edges);
        memset(res, 0, sizeof(dg_tsp_result));
    }
}

/****************************************************************************
 * ASCII graph dump
 ****************************************************************************/

/**
 * @brief Render an ASCII adjacency listing of @p g to @p fp.
 *
 * @param g        Source directed graph.
 * @param fp       Destination output stream.
 * @param print_v  Optional vertex print callback (prints pointer address if NULL).
 * @param print_e  Optional edge print callback (prints weight only if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p print_v and @p print_e.
 */
void dg_dump(const digraph *g, FILE *fp, dg_print_fn print_v, dg_print_fn print_e,
             void *user_ctx)
{
    const dg_vertex *v;
    const dg_edge *e;

    if (g == NULL || fp == NULL) {
        return;
    }

    if (g->v_head == NULL) {
        fprintf(fp, "(empty digraph)\n");
        return;
    }

    fprintf(fp, "DIGRAPH (vertices=%lu, edges=%lu)\n",
            (unsigned long)g->v_count, (unsigned long)g->e_count);

    for (v = g->v_head; v != NULL; v = v->next) {
        fprintf(fp, "  ");
        if (print_v != NULL) {
            print_v(fp, DG_V_USERSPACE(v), user_ctx);
        } else {
            fprintf(fp, "%p", DG_V_USERSPACE(v));
        }
        fprintf(fp, " (out=%lu, in=%lu)\n",
                (unsigned long)v->out_degree, (unsigned long)v->in_degree);

        for (e = v->out_head; e != NULL; e = e->next_out) {
            fprintf(fp, "    --[");
            if (print_e != NULL) {
                print_e(fp, DG_E_USERSPACE(e), user_ctx);
                fprintf(fp, ", ");
            }
            fprintf(fp, "w=%.2f]--> ", e->weight);
            if (print_v != NULL) {
                print_v(fp, DG_V_USERSPACE(e->to), user_ctx);
            } else {
                fprintf(fp, "%p", DG_V_USERSPACE(e->to));
            }
            fprintf(fp, "\n");
        }
    }
}

/**
 * @brief Write an ASCII adjacency listing of @p g to a file path (ANSI or UTF-16LE).
 *
 * @param g         Source directed graph.
 * @param filename  Narrow file path, or NULL to use @p wfilename.
 * @param wfilename Wide file path (Windows `_wfopen`), or NULL.
 * @param print_v   Optional vertex print callback.
 * @param print_e   Optional edge print callback.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_v and @p print_e.
 * @return 0 on success, or -1 on invalid arguments or file I/O failure.
 */
int dg_dumptofile(const digraph *g, const char *filename, const wchar_t *wfilename,
                  dg_print_fn print_v, dg_print_fn print_e, void *user_ctx)
{
    FILE *fp;
    int rc;

    if (g == NULL || (filename == NULL && wfilename == NULL)) {
        return -1;
    }

    fp = NULL;
    if (filename != NULL) {
        fp = fopen(filename, "wb");
    }
#if defined(_WIN32)
    else if (wfilename != NULL) {
        fp = _wfopen(wfilename, L"wb");
    }
#else
    (void)wfilename;
#endif

    if (fp == NULL) {
        return -1;
    }

    dg_dump(g, fp, print_v, print_e, user_ctx);
    rc = ferror(fp) ? -1 : 0;

    if (fclose(fp) != 0) {
        rc = -1;
    }

    return rc;
}