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
 ******************************************************************************/

/**
 * @file digraph.h
 * @brief Weighted directed graph (digraph) and flight-plan TSP solver.
 *
 * Provides an intrusive, stateless weighted directed graph with doubly-linked
 * incoming and outgoing adjacency lists (supporting parallel edges and
 * self-loops), single-pair Dijkstra shortest-path routing, and an asymmetric
 * Travelling Salesman Problem (TSP) solver supporting closed round-trips and
 * open-jaw flight plans. Strictly compliant with ANSI C (C89/C90).
 */
#ifndef DIGRAPH_H
#define DIGRAPH_H

#include "libdglib.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/** @name Status Codes
 *  @{
 */
#define DG_OK               0   /**< Operation completed successfully */
#define DG_ERR_INVALID     -1   /**< Invalid argument, foreign vertex/edge, or bad mode */
#define DG_ERR_NOMEM       -2   /**< Memory allocation failure or size overflow */
#define DG_ERR_UNREACHABLE -3   /**< No valid directed route connects required stops */
/** @} */

/** @name TSP Tour Modes
 *  @{
 */
#define DG_TSP_CLOSED         0 /**< Round-trip: waypoints[0] -> ... -> waypoints[0] */
#define DG_TSP_OPEN_FIXED_END 1 /**< One-way: waypoints[0] -> ... -> waypoints[count - 1] */
#define DG_TSP_OPEN_ANY_END   2 /**< One-way: waypoints[0] -> ... -> optimal final stop */
/** @} */

/**
 * @brief Maximum waypoint count solved via exact Held-Karp dynamic programming
 *        before switching to the Nearest-Neighbor + 2-opt heuristic fallback.
 */
#define DG_TSP_EXACT_MAX_STOPS 15

struct dg_edge;

/**
 * @brief Intrusive directed-graph vertex header preceding user payload bytes.
 *
 * Allocated together with user payload bytes via dg_newvertex() and accessed
 * via @ref DG_V_USERSPACE and @ref DG_V_HEADER.
 */
typedef struct dg_vertex {
    struct dg_vertex *prev;     /**< Previous vertex in graph vertex list */
    struct dg_vertex *next;     /**< Next vertex in graph vertex list */
    struct dg_edge *out_head;   /**< Head of doubly-linked outgoing edge list */
    struct dg_edge *out_tail;   /**< Tail of doubly-linked outgoing edge list */
    struct dg_edge *in_head;    /**< Head of doubly-linked incoming edge list */
    struct dg_edge *in_tail;    /**< Tail of doubly-linked incoming edge list */
    size_t out_degree;          /**< Number of outgoing directed edges */
    size_t in_degree;           /**< Number of incoming directed edges */
    size_t index;               /**< Dense zero-based vertex index (0 .. v_count - 1) */
} dg_vertex;

/**
 * @brief Intrusive directed-graph edge header preceding user payload bytes.
 *
 * Allocated together with user payload bytes via dg_newedge() and accessed
 * via @ref DG_E_USERSPACE and @ref DG_E_HEADER.
 */
typedef struct dg_edge {
    struct dg_vertex *from;     /**< Origin (tail) vertex header */
    struct dg_vertex *to;       /**< Destination (head) vertex header */
    struct dg_edge *prev_out;   /**< Previous edge in origin's outgoing list */
    struct dg_edge *next_out;   /**< Next edge in origin's outgoing list */
    struct dg_edge *prev_in;    /**< Previous edge in destination's incoming list */
    struct dg_edge *next_in;    /**< Next edge in destination's incoming list */
    double weight;              /**< Non-negative edge traversal cost */
} dg_edge;

/**
 * @brief Key-to-vertex comparison callback used by dg_search().
 *
 * @param a        Search key pointer passed to dg_search().
 * @param b        User-space vertex payload pointer (`DG_V_USERSPACE(v)`).
 * @param user_ctx Opaque caller context pointer from @c digraph::user_ctx.
 * @return Zero if @p a matches @p b, non-zero otherwise.
 */
typedef int (*dg_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Destructor callback for vertex or edge user-space payloads.
 *
 * @param ptr      User-space pointer (`DG_V_USERSPACE` or `DG_E_USERSPACE`) to release.
 * @param user_ctx Opaque caller context pointer passed to dg_clear() / dg_kill() / dg_remove_vertex().
 */
typedef void (*dg_free)(void *ptr, void *user_ctx);

/**
 * @brief Formatting callback used by dg_dump() and dg_dumptofile().
 *
 * @param fp       Destination output stream.
 * @param data     User-space vertex or edge payload pointer.
 * @param user_ctx Opaque caller context pointer passed to dg_dump() / dg_dumptofile().
 */
typedef void (*dg_print_fn)(FILE *fp, const void *data, void *user_ctx);

/**
 * @brief Weighted directed graph container descriptor.
 */
typedef struct digraph {
    dg_vertex *v_head;  /**< First vertex in the graph's doubly-linked vertex list */
    dg_vertex *v_tail;  /**< Last vertex in the graph's doubly-linked vertex list */
    size_t v_count;     /**< Total number of vertices currently in the graph */
    size_t e_count;     /**< Total number of directed edges currently in the graph */
    dg_cmp cmp;         /**< Optional vertex search comparator */
    void *user_ctx;     /**< Opaque caller context pointer forwarded to callbacks */
} digraph;

/**
 * @brief Shortest-path query result returned by dg_shortest_path().
 *
 * Must be released via dg_path_free() when dg_shortest_path() returns @ref DG_OK.
 */
typedef struct dg_path {
    void **vertices;        /**< Ordered array of vertex payload pointers (length: vertex_count) */
    size_t vertex_count;    /**< Number of vertices along the path (`edge_count + 1`) */
    void **edges;           /**< Ordered array of edge payload pointers (length: edge_count) */
    size_t edge_count;      /**< Number of edges traversed along the path */
    double total_cost;      /**< Sum of edge weights along the shortest path */
} dg_path;

/**
 * @brief Flight-plan TSP solver result returned by dg_tsp_solve().
 *
 * Must be released via dg_tsp_free() after use.
 */
typedef struct dg_tsp_result {
    int status;                 /**< @ref DG_OK on success, or @c DG_ERR_* code */
    int exact;                  /**< 1 if solved via exact Held-Karp DP, 0 if 2-opt heuristic */
    double total_cost;          /**< Total route cost across all airway legs */
    void **ordered_stops;       /**< Required waypoints in optimal visit order */
    size_t stop_count;          /**< Number of entries in @c ordered_stops */
    void **route_vertices;      /**< Full expanded vertex sequence including intermediate nodes */
    size_t route_vertex_count;  /**< Number of entries in @c route_vertices */
    void **route_edges;         /**< Full expanded edge sequence across all legs */
    size_t route_edge_count;    /**< Number of entries in @c route_edges */
} dg_tsp_result;

/** @name Intrusive Header / User-Space Pointer Conversion Macros
 *  @{
 */

/**
 * @brief Convert a @c dg_vertex header pointer to its user-space payload pointer.
 * @param n Pointer to @c dg_vertex (NULL-safe).
 * @return User-space payload pointer, or NULL if @p n is NULL.
 */
#define DG_V_USERSPACE(n) ((n) != NULL ? (void *)((dg_vertex *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space vertex payload pointer back to its @c dg_vertex header.
 * @param p User-space vertex payload pointer (NULL-safe).
 * @return Pointer to @c dg_vertex header, or NULL if @p p is NULL.
 */
#define DG_V_HEADER(p)    ((p) != NULL ? ((dg_vertex *)(p) - 1) : NULL)

/**
 * @brief Convert a @c dg_edge header pointer to its user-space payload pointer.
 * @param n Pointer to @c dg_edge (NULL-safe).
 * @return User-space payload pointer, or NULL if @p n is NULL.
 */
#define DG_E_USERSPACE(n) ((n) != NULL ? (void *)((dg_edge *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space edge payload pointer back to its @c dg_edge header.
 * @param p User-space edge payload pointer (NULL-safe).
 * @return Pointer to @c dg_edge header, or NULL if @p p is NULL.
 */
#define DG_E_HEADER(p)    ((p) != NULL ? ((dg_edge *)(p) - 1) : NULL)

/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize an empty weighted directed graph.
 *
 * @param cmp Optional key-to-vertex comparator for dg_search() (may be NULL).
 * @return Pointer to the initialized @c digraph, or NULL on allocation failure.
 */
digraph EXPORT *dg_init(dg_cmp cmp);

/**
 * @brief Remove and destroy all vertices and edges, leaving @p g empty for reuse.
 *
 * If @p free_v or @p free_e is non-NULL, it is invoked on each vertex or edge
 * user-space pointer; if NULL, the underlying intrusive block is freed via @c free().
 *
 * @param g        Target directed graph (NULL-safe).
 * @param free_v   Optional vertex destructor callback (e.g. dg_freevertex()).
 * @param free_e   Optional edge destructor callback (e.g. dg_freeedge()).
 * @param user_ctx Opaque caller context pointer forwarded to @p free_v and @p free_e (may be NULL).
 */
void EXPORT dg_clear(digraph *g, dg_free free_v, dg_free free_e, void *user_ctx);

/**
 * @brief Clear all vertices and edges and free the @c digraph container itself.
 *
 * @param g        Target directed graph (NULL-safe).
 * @param free_v   Optional vertex destructor callback (falls back to @c free() if NULL).
 * @param free_e   Optional edge destructor callback (falls back to @c free() if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p free_v and @p free_e (may be NULL).
 */
void EXPORT dg_kill(digraph *g, dg_free free_v, dg_free free_e, void *user_ctx);

/**
 * @brief Allocate a zero-initialized intrusive vertex header plus @p size payload bytes.
 *
 * @param size Payload size in bytes following the @c dg_vertex header.
 * @return User-space pointer (`DG_V_USERSPACE`), or NULL on overflow or OOM.
 */
void EXPORT *dg_newvertex(size_t size);

/**
 * @brief Free an intrusive vertex previously allocated with dg_newvertex().
 *
 * @param ptr User-space vertex pointer (NULL-safe).
 */
void EXPORT dg_freevertex(void *ptr);

/**
 * @brief ::dg_free adapter wrapping dg_freevertex() for dg_clear() and dg_kill().
 *
 * @param ptr      User-space vertex pointer (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT dg_freevertex_cb(void *ptr, void *user_ctx);

/**
 * @brief Allocate a zero-initialized intrusive edge header plus @p size payload bytes.
 *
 * @param size Payload size in bytes following the @c dg_edge header.
 * @return User-space pointer (`DG_E_USERSPACE`), or NULL on overflow or OOM.
 */
void EXPORT *dg_newedge(size_t size);

/**
 * @brief Free an intrusive edge previously allocated with dg_newedge().
 *
 * @param ptr User-space edge pointer (NULL-safe).
 */
void EXPORT dg_freeedge(void *ptr);

/**
 * @brief ::dg_free adapter wrapping dg_freeedge() for dg_clear(), dg_kill(), and dg_remove_vertex().
 *
 * @param ptr      User-space edge pointer (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT dg_freeedge_cb(void *ptr, void *user_ctx);

/**
 * @brief Insert an unlinked intrusive vertex into @p g.
 *
 * @param g     Target directed graph.
 * @param vdata User-space vertex pointer allocated via dg_newvertex().
 * @return @p vdata on success, or NULL if @p g/@p vdata is NULL or already linked.
 */
void EXPORT *dg_add_vertex(digraph *g, void *vdata);

/**
 * @brief Search for a vertex matching @p key using the graph's @c cmp callback.
 *
 * @param g   Source directed graph.
 * @param key Key pointer passed as the first argument to @c g->cmp.
 * @return Matching user-space vertex pointer, or NULL if not found or @c cmp is NULL.
 */
void EXPORT *dg_search(const digraph *g, const void *key);

/**
 * @brief Unlink a vertex and all of its incoming and outgoing incident edges from @p g.
 *
 * Updates dense vertex indices for remaining vertices in O(V + deg).
 *
 * @param g        Target directed graph.
 * @param vdata    User-space pointer of a vertex belonging to @p g.
 * @param free_e   Optional destructor invoked on each unlinked incident edge's user pointer.
 * @param user_ctx Opaque caller context pointer forwarded to @p free_e (may be NULL).
 * @return Unlinked @p vdata pointer on success, or NULL if @p vdata does not belong to @p g.
 */
void EXPORT *dg_remove_vertex(digraph *g, void *vdata, dg_free free_e, void *user_ctx);

/**
 * @brief Return the total number of vertices currently in @p g.
 *
 * @param g Source directed graph.
 * @return Vertex count (0 if @p g is NULL).
 */
size_t EXPORT dg_vertex_count(const digraph *g);

/**
 * @brief Add a weighted directed edge from @p from_v to @p to_v.
 *
 * Supports parallel edges between the same vertex pair as well as self-loops.
 *
 * @param g      Target directed graph.
 * @param from_v Origin vertex user-space pointer (must belong to @p g).
 * @param to_v   Destination vertex user-space pointer (must belong to @p g).
 * @param weight Non-negative edge cost (must satisfy `weight >= 0.0` and not be NaN).
 * @param edata  Unlinked user-space edge pointer allocated via dg_newedge().
 * @return @p edata on success, or NULL on invalid arguments or foreign vertices.
 */
void EXPORT *dg_add_edge(digraph *g, void *from_v, void *to_v, double weight, void *edata);

/**
 * @brief Find the first directed edge from @p from_v to @p to_v.
 *
 * @param g      Source directed graph.
 * @param from_v Origin vertex user-space pointer.
 * @param to_v   Destination vertex user-space pointer.
 * @return User-space pointer of the first matching edge, or NULL if none exists.
 */
void EXPORT *dg_find_edge(const digraph *g, const void *from_v, const void *to_v);

/**
 * @brief Find the minimum-weight directed edge among parallel edges from @p from_v to @p to_v.
 *
 * @param g      Source directed graph.
 * @param from_v Origin vertex user-space pointer.
 * @param to_v   Destination vertex user-space pointer.
 * @return User-space pointer of the lowest-weight matching edge, or NULL if none exists.
 */
void EXPORT *dg_find_min_edge(const digraph *g, const void *from_v, const void *to_v);

/**
 * @brief Unlink a directed edge from @p g without freeing its memory.
 *
 * @param g     Target directed graph.
 * @param edata User-space edge pointer currently linked in @p g.
 * @return Unlinked @p edata pointer on success, or NULL if invalid or foreign.
 */
void EXPORT *dg_remove_edge(digraph *g, void *edata);

/**
 * @brief Return the total number of directed edges currently in @p g.
 *
 * @param g Source directed graph.
 * @return Edge count (0 if @p g is NULL).
 */
size_t EXPORT dg_edge_count(const digraph *g);

/**
 * @brief Return the weight assigned to @p edata.
 *
 * @param edata User-space edge pointer.
 * @return Edge weight (0.0 if @p edata is NULL).
 */
double EXPORT dg_edge_weight(const void *edata);

/**
 * @brief Update the weight of @p edata if @p weight is non-negative and not NaN.
 *
 * @param edata  User-space edge pointer.
 * @param weight New non-negative edge cost.
 */
void EXPORT dg_set_edge_weight(void *edata, double weight);

/**
 * @brief Return the origin vertex user-space pointer of @p edata.
 *
 * @param edata User-space edge pointer.
 * @return Origin vertex payload pointer, or NULL if @p edata is NULL or unlinked.
 */
void EXPORT *dg_edge_from(const void *edata);

/**
 * @brief Return the destination vertex user-space pointer of @p edata.
 *
 * @param edata User-space edge pointer.
 * @return Destination vertex payload pointer, or NULL if @p edata is NULL or unlinked.
 */
void EXPORT *dg_edge_to(const void *edata);

/**
 * @brief Return the first vertex in @p g's insertion-ordered vertex list.
 *
 * @param g Source directed graph.
 * @return First user-space vertex pointer, or NULL if empty.
 */
void EXPORT *dg_getfirst(const digraph *g);

/**
 * @brief Return the last vertex in @p g's insertion-ordered vertex list.
 *
 * @param g Source directed graph.
 * @return Last user-space vertex pointer, or NULL if empty.
 */
void EXPORT *dg_getlast(const digraph *g);

/**
 * @brief Return the next vertex after @p vdata in the graph's vertex list.
 *
 * @param vdata Current user-space vertex pointer.
 * @return Next user-space vertex pointer, or NULL at the end of the list.
 */
void EXPORT *dg_getnext(const void *vdata);

/**
 * @brief Return the previous vertex before @p vdata in the graph's vertex list.
 *
 * @param vdata Current user-space vertex pointer.
 * @return Previous user-space vertex pointer, or NULL at the start of the list.
 */
void EXPORT *dg_getprev(const void *vdata);

/**
 * @brief Return the first outgoing directed edge leaving @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return First outgoing user-space edge pointer, or NULL if @c out_degree == 0.
 */
void EXPORT *dg_first_out(const void *vdata);

/**
 * @brief Return the last outgoing directed edge leaving @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return Last outgoing user-space edge pointer, or NULL if @c out_degree == 0.
 */
void EXPORT *dg_last_out(const void *vdata);

/**
 * @brief Return the next outgoing edge leaving the same origin vertex after @p edata.
 *
 * @param edata Current user-space edge pointer.
 * @return Next outgoing user-space edge pointer, or NULL at the end of the list.
 */
void EXPORT *dg_next_out(const void *edata);

/**
 * @brief Return the previous outgoing edge leaving the same origin vertex before @p edata.
 *
 * @param edata Current user-space edge pointer.
 * @return Previous outgoing user-space edge pointer, or NULL at the start of the list.
 */
void EXPORT *dg_prev_out(const void *edata);

/**
 * @brief Return the out-degree (number of outgoing edges) of @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return Outgoing edge count (0 if @p vdata is NULL).
 */
size_t EXPORT dg_out_degree(const void *vdata);

/**
 * @brief Return the first incoming directed edge entering @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return First incoming user-space edge pointer, or NULL if @c in_degree == 0.
 */
void EXPORT *dg_first_in(const void *vdata);

/**
 * @brief Return the last incoming directed edge entering @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return Last incoming user-space edge pointer, or NULL if @c in_degree == 0.
 */
void EXPORT *dg_last_in(const void *vdata);

/**
 * @brief Return the next incoming edge entering the same destination vertex after @p edata.
 *
 * @param edata Current user-space edge pointer.
 * @return Next incoming user-space edge pointer, or NULL at the end of the list.
 */
void EXPORT *dg_next_in(const void *edata);

/**
 * @brief Return the previous incoming edge entering the same destination vertex before @p edata.
 *
 * @param edata Current user-space edge pointer.
 * @return Previous incoming user-space edge pointer, or NULL at the start of the list.
 */
void EXPORT *dg_prev_in(const void *edata);

/**
 * @brief Return the in-degree (number of incoming edges) of @p vdata.
 *
 * @param vdata User-space vertex pointer.
 * @return Incoming edge count (0 if @p vdata is NULL).
 */
size_t EXPORT dg_in_degree(const void *vdata);

/**
 * @brief Compute the minimum-cost directed path from @p start_v to @p goal_v via Dijkstra.
 *
 * Stateless and reentrant on read-only graphs. On @ref DG_OK, the caller must
 * free @p out_path using dg_path_free().
 *
 * @param g        Source directed graph.
 * @param start_v  Origin vertex user-space pointer belonging to @p g.
 * @param goal_v   Destination vertex user-space pointer belonging to @p g.
 * @param out_path Output structure receiving the shortest vertex/edge sequence and cost.
 * @return @ref DG_OK on success, or @ref DG_ERR_INVALID, @ref DG_ERR_NOMEM,
 *         or @ref DG_ERR_UNREACHABLE.
 */
int EXPORT dg_shortest_path(const digraph *g, void *start_v, void *goal_v, dg_path *out_path);

/**
 * @brief Free the dynamic arrays inside a @c dg_path structure and zero its fields.
 *
 * @param path Path structure populated by dg_shortest_path() (NULL-safe).
 */
void EXPORT dg_path_free(dg_path *path);

/**
 * @brief Solve the asymmetric flight-plan Travelling Salesman Problem over @p waypoints.
 *
 * Runs multi-source Dijkstra across @p g to compute shortest inter-waypoint legs,
 * optimizes stop order via exact Held-Karp dynamic programming when
 * `count <= DG_TSP_EXACT_MAX_STOPS` (or asymmetric Nearest-Neighbor + 2-opt
 * local search for larger counts), and expands all intermediate vertices and edges.
 * The caller must release @p out_result with dg_tsp_free().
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
int EXPORT dg_tsp_solve(const digraph *g, void * const *waypoints, size_t count,
                        int mode, dg_tsp_result *out_result);

/**
 * @brief Free all result arrays owned by @p res and zero its fields.
 *
 * @param res Result structure populated by dg_tsp_solve() (NULL-safe).
 */
void EXPORT dg_tsp_free(dg_tsp_result *res);

/**
 * @brief Render an ASCII adjacency listing of @p g to @p fp.
 *
 * @param g        Source directed graph.
 * @param fp       Destination output stream.
 * @param print_v  Optional vertex print callback (prints pointer address if NULL).
 * @param print_e  Optional edge print callback (prints weight only if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p print_v and @p print_e (may be NULL).
 */
void EXPORT dg_dump(const digraph *g, FILE *fp, dg_print_fn print_v, dg_print_fn print_e,
                    void *user_ctx);

/**
 * @brief Write an ASCII adjacency listing of @p g to a file path (ANSI or UTF-16LE).
 *
 * Uses @p filename when non-NULL; otherwise falls back to @p wfilename on Windows.
 *
 * @param g         Source directed graph.
 * @param filename  Narrow file path, or NULL to use @p wfilename.
 * @param wfilename Wide file path (Windows `_wfopen`), or NULL.
 * @param print_v   Optional vertex print callback.
 * @param print_e   Optional edge print callback.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_v and @p print_e (may be NULL).
 * @return 0 on success, or -1 on invalid arguments or file I/O failure.
 */
int EXPORT dg_dumptofile(const digraph *g, const char *filename, const wchar_t *wfilename,
                         dg_print_fn print_v, dg_print_fn print_e, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_digraph.c
 * Comprehensive sample exercising every @c digraph API routine
 */
#endif /* DIGRAPH_H */