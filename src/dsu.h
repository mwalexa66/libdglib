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
 * @file dsu.h
 * @brief Disjoint-Set Union (Union-Find) container with iterative path halving
 *        and union-by-size (O(alpha(n)) amortized time per operation).
 *
 * Ideal for connected components, Kruskal's minimum spanning tree, cycle
 * detection in undirected graphs, network reachability, and equivalence-class
 * clustering. Strictly ANSI C89/C90 compliant.
 */

#ifndef DSU_H
#define DSU_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/** @brief Sentinel index returned by dsu_find() / dsu_make_set() on invalid input or OOM. */
#define DSU_NPOS ((size_t)-1)

/**
 * @brief Visitor callback invoked by dsu_foreach_root() for each disjoint component.
 *
 * @param root     Canonical representative element index of the component.
 * @param set_size Number of elements belonging to this component.
 * @param user_ctx Opaque caller context pointer.
 * @return @c 0 to continue, or non-zero to stop early and return that code.
 */
typedef int (*dsu_root_visit)(size_t root, size_t set_size, void *user_ctx);

/**
 * @struct dsu
 * @brief Disjoint-Set Union (Union-Find) forest descriptor.
 */
typedef struct dsu {
    size_t *parent;     /**< Parent pointer array (@c parent[i] == i for roots). */
    size_t *sz;         /**< Component cardinality array (valid at roots). */
    size_t  count;      /**< Number of elements currently in [0, count). */
    size_t  capacity;   /**< Allocated array capacity in elements. */
    size_t  components; /**< Current number of disjoint equivalence classes. */
    void   *user_ctx;   /**< Mutable caller context pointer. */
} dsu;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize a ::dsu with @p n singleton elements @c 0..n-1.
 *
 * @param n Initial number of elements (may be 0 for dynamic growth via dsu_make_set()).
 * @return Newly allocated ::dsu, or @c NULL on OOM.
 */
dsu EXPORT *dsu_init(size_t n);

/**
 * @brief Create a deep copy of an existing ::dsu.
 * @return Cloned ::dsu, or @c NULL on error/OOM.
 */
dsu EXPORT *dsu_clone(const dsu *d);

/**
 * @brief Reset all @c d->count elements back into isolated singletons.
 * @param d Target DSU (NULL-safe).
 */
void EXPORT dsu_reset(dsu *d);

/**
 * @brief Free all memory owned by @p d.
 * @param d Target DSU (NULL-safe).
 */
void EXPORT dsu_kill(dsu *d);

/**
 * @brief Pre-allocate storage for at least @p min_cap total elements.
 * @return @c 0 on success, or @c -1 on error/OOM.
 */
int EXPORT dsu_reserve(dsu *d, size_t min_cap);

/**
 * @brief Append a new singleton element and return its zero-based index.
 * @return New element index (@c old_count), or ::DSU_NPOS on error/OOM.
 */
size_t EXPORT dsu_make_set(dsu *d);

/**
 * @brief Find the canonical representative root of element @p x using iterative path halving.
 * @param d Target DSU.
 * @param x Element index in @c [0, d->count).
 * @return Canonical root index, or ::DSU_NPOS if @p d is NULL or @p x is out of range.
 */
size_t EXPORT dsu_find(dsu *d, size_t x);

/**
 * @brief Merge the sets containing @p a and @p b using union-by-size.
 *
 * @param d Target DSU.
 * @param a First element index.
 * @param b Second element index.
 * @return @c 1 if two distinct sets were merged, @c 0 if @p a and @p b were
 *         already in the same set, or @c -1 if @p d is NULL or either index is out of range.
 */
int EXPORT dsu_union(dsu *d, size_t a, size_t b);

/**
 * @brief Test whether elements @p a and @p b belong to the same set.
 * @return @c 1 if connected, @c 0 if disconnected or invalid arguments.
 */
int EXPORT dsu_connected(dsu *d, size_t a, size_t b);

/**
 * @brief Return the number of elements in the component containing @p x.
 * @return Component size (>= 1), or @c 0 if @p d is NULL or @p x is out of range.
 */
size_t EXPORT dsu_set_size(dsu *d, size_t x);

/** @brief Return total number of elements managed by @p d (0 if NULL). */
size_t EXPORT dsu_count(const dsu *d);

/** @brief Return the current number of disjoint sets/components (0 if NULL). */
size_t EXPORT dsu_components(const dsu *d);

/**
 * @brief Visit every canonical component root and its size.
 * @return @c 0 on completion, @c -1 on invalid args, or @p visit's non-zero code.
 */
int EXPORT dsu_foreach_root(const dsu *d, dsu_root_visit visit, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dsu.c
 * Beginner walkthrough and benchmark for the @c dsu (Union-Find) module.
 */
#endif /* DSU_H */
