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
 * @file avlset.h
 * @brief Ordered mathematical set container built on top of @c avltree.
 *
 * Provides strictly unique, sorted elements with O(log n) insertion, lookup,
 * deletion, lower/upper-bound queries, O(log n + k) range iteration,
 * linear-time sorted-merge set relations (equality, subset, superset,
 * disjointness), and full set algebra (union, intersection, difference,
 * symmetric difference, and in-place updates).
 *
 * Supports optional element copy (@c copy_fn) and destructor (@c free_fn)
 * hooks plus a mutable @c user_ctx pointer forwarded to all callbacks
 * (for C++ / Delphi interoperability). Strictly ANSI C89/C90 compliant.
 */

#ifndef AVLSET_H
#define AVLSET_H

#include "libdglib.h"
#include "avl.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup avlset_status Status Codes for ::avlset Operations
 * @{
 */
#define AVLSET_OK           0  /**< Operation succeeded (element inserted/updated). */
#define AVLSET_EXISTS       1  /**< Element was already present in the set. */
#define AVLSET_ERR_INVALID -1  /**< Invalid argument (e.g. NULL set or comparator). */
#define AVLSET_ERR_NOMEM   -2  /**< Heap allocation or element copy failed. */
/** @} */

/**
 * @brief Three-way element comparator callback for ::avlset.
 *
 * @param a        First element or lookup key.
 * @param b        Second element stored in the set.
 * @param user_ctx Caller context pointer (@c s->user_ctx).
 * @return Negative if @p a < @p b, 0 if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*avlset_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Optional element clone callback used by set-producing operations
 *        (avlset_clone(), avlset_union(), avlset_intersection(), etc.).
 *
 * If @c NULL, set-producing routines copy element pointers shallowly.
 *
 * @param elem     Source element to duplicate.
 * @param user_ctx Caller context pointer (@c s->user_ctx).
 * @return Newly allocated duplicate element, or @c NULL on OOM.
 */
typedef void *(*avlset_copy)(const void *elem, void *user_ctx);

/**
 * @brief Optional element destructor callback invoked on removal/clearance.
 *
 * @param elem     Element pointer being released.
 * @param user_ctx Caller context pointer (@c s->user_ctx).
 */
typedef void (*avlset_free)(void *elem, void *user_ctx);

/**
 * @brief Visitor callback invoked by avlset_foreach() and avlset_range().
 *
 * @param elem     Element pointer stored in the set.
 * @param user_ctx Opaque caller context passed to the traversal function.
 * @return @c 0 to continue iteration, or non-zero to stop early and return that value.
 */
typedef int (*avlset_visit)(void *elem, void *user_ctx);

/**
 * @struct avlset
 * @brief Ordered set container backed by a self-balancing ::avltree.
 */
typedef struct avlset {
    avltree     *tree;     /**< Underlying intrusive AVL tree holding element slots. */
    avlset_cmp   cmp;      /**< Three-way element comparator. */
    avlset_copy  copy_fn;  /**< Optional element clone callback (NULL = shallow). */
    avlset_free  free_fn;  /**< Optional element destructor callback (NULL = non-owning). */
    void        *user_ctx; /**< Mutable caller context forwarded to all callbacks. */
} avlset;

/**
 * @struct avlset_iter
 * @brief Lightweight bidirectional cursor for walking an ::avlset in sorted order.
 */
typedef struct avlset_iter {
    void *slot; /**< Opaque pointer to current internal AVL slot, or NULL at end. */
} avlset_iter;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle & cloning
 * ========================================================================= */

/**
 * @brief Allocate and initialize an empty ::avlset.
 *
 * Set @c s->user_ctx after initialization if your callbacks require a context
 * pointer (it may be updated at any time).
 *
 * @param cmp     Three-way element comparator (must not be @c NULL).
 * @param copy_fn Optional element deep-copy callback (may be @c NULL for shallow sets).
 * @param free_fn Optional element destructor callback (may be @c NULL for non-owning sets).
 * @return Newly allocated ::avlset, or @c NULL on invalid arguments or OOM.
 */
avlset EXPORT *avlset_init(avlset_cmp cmp, avlset_copy copy_fn, avlset_free free_fn);

/**
 * @brief Remove all elements from @p s (invoking @c free_fn if set) and keep @p s reusable.
 * @param s        Target set (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_fn; if @c NULL, falls back to @c s->user_ctx.
 */
void EXPORT avlset_clear(avlset *s, void *user_ctx);

/**
 * @brief Remove all elements from @p s and free the set descriptor itself.
 * @param s        Target set (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_fn; if @c NULL, falls back to @c s->user_ctx.
 */
void EXPORT avlset_kill(avlset *s, void *user_ctx);

/**
 * @brief Create a new ::avlset containing all elements of @p s.
 *
 * Duplicates each element using @c s->copy_fn if non-NULL, otherwise copies
 * element pointers shallowly. Inherits @c cmp, @c copy_fn, @c free_fn, and
 * @c user_ctx from @p s.
 *
 * @param s Source set.
 * @return Newly allocated cloned ::avlset, or @c NULL on error/OOM.
 */
avlset EXPORT *avlset_clone(const avlset *s);

/* =========================================================================
 * Membership, insertion, removal, & size
 * ========================================================================= */

/**
 * @brief Insert @p elem into @p s if no equivalent element is already present.
 *
 * Transfers pointer @p elem directly into @p s without invoking @c copy_fn.
 * If an equivalent element already exists, @p s is untouched and
 * ::AVLSET_EXISTS is returned.
 *
 * @param s    Target set.
 * @param elem Element pointer to insert.
 * @return ::AVLSET_OK if inserted, ::AVLSET_EXISTS if duplicate, or negative error.
 */
int EXPORT avlset_add(avlset *s, void *elem);

/**
 * @brief Clone @p elem (via @c s->copy_fn if set) and insert it into @p s if absent.
 *
 * Checks membership first so @c copy_fn is not called for duplicates.
 *
 * @param s    Target set.
 * @param elem Source element to copy and insert.
 * @return ::AVLSET_OK if inserted, ::AVLSET_EXISTS if duplicate, or negative error.
 */
int EXPORT avlset_add_copy(avlset *s, const void *elem);

/**
 * @brief Test whether an element matching @p key exists in @p s (O(log n)).
 * @param s   Target set.
 * @param key Lookup key passed to @c s->cmp.
 * @return @c 1 if present, @c 0 otherwise.
 */
int EXPORT avlset_contains(const avlset *s, const void *key);

/**
 * @brief Look up and return the stored element pointer matching @p key (O(log n)).
 * @param s   Target set.
 * @param key Lookup key passed to @c s->cmp.
 * @return Stored element pointer if found, or @c NULL if absent.
 */
void EXPORT *avlset_find(const avlset *s, const void *key);

/**
 * @brief Remove the element matching @p key from @p s and invoke @c s->free_fn if set.
 * @param s   Target set.
 * @param key Lookup key passed to @c s->cmp.
 * @return @c 1 if an element was removed, @c 0 if not found or invalid arguments.
 */
int EXPORT avlset_remove(avlset *s, const void *key);

/**
 * @brief Detach and return the element matching @p key WITHOUT invoking @c s->free_fn.
 * @param s   Target set.
 * @param key Lookup key passed to @c s->cmp.
 * @return Detached element pointer if found, or @c NULL if absent.
 */
void EXPORT *avlset_extract(avlset *s, const void *key);

/**
 * @brief Return the number of unique elements currently in @p s.
 * @param s Target set.
 * @return Cardinality of @p s (@c 0 if @p s is @c NULL).
 */
size_t EXPORT avlset_size(const avlset *s);

/**
 * @brief Test whether @p s contains zero elements.
 * @param s Target set.
 * @return @c 1 if empty or @c NULL, @c 0 otherwise.
 */
int EXPORT avlset_is_empty(const avlset *s);

/* =========================================================================
 * Ordered queries, bounds, range iteration, & cursors
 * ========================================================================= */

/**
 * @brief Return the smallest element in @p s (O(log n)), or @c NULL if empty.
 */
void EXPORT *avlset_min(const avlset *s);

/**
 * @brief Return the largest element in @p s (O(log n)), or @c NULL if empty.
 */
void EXPORT *avlset_max(const avlset *s);

/**
 * @brief Return the smallest element in @p s greater than or equal to @p key (O(log n)).
 * @param s   Target set.
 * @param key Lower-bound key.
 * @return Matching element pointer, or @c NULL if all elements are < @p key.
 */
void EXPORT *avlset_lower_bound(const avlset *s, const void *key);

/**
 * @brief Return the smallest element in @p s strictly greater than @p key (O(log n)).
 * @param s   Target set.
 * @param key Strict lower-bound key.
 * @return Matching element pointer, or @c NULL if all elements are <= @p key.
 */
void EXPORT *avlset_upper_bound(const avlset *s, const void *key);

/**
 * @brief Position @p it at the smallest (first) element of @p s.
 * @return @c 1 if positioned at a valid element, @c 0 if @p s is empty or invalid.
 */
int EXPORT avlset_first(const avlset *s, avlset_iter *it);

/**
 * @brief Position @p it at the largest (last) element of @p s.
 * @return @c 1 if positioned at a valid element, @c 0 if @p s is empty or invalid.
 */
int EXPORT avlset_last(const avlset *s, avlset_iter *it);

/**
 * @brief Advance @p it to the next element in ascending sorted order.
 * @return @c 1 if a next element exists, @c 0 if the end was reached.
 */
int EXPORT avlset_next(avlset_iter *it);

/**
 * @brief Move @p it to the previous element in descending sorted order.
 * @return @c 1 if a previous element exists, @c 0 if the start was reached.
 */
int EXPORT avlset_prev(avlset_iter *it);

/**
 * @brief Retrieve the element pointer at cursor @p it, or @c NULL if at end.
 */
void EXPORT *avlset_iter_get(const avlset_iter *it);

/**
 * @brief Visit every element of @p s in ascending (@p descending == 0) or
 *        descending (@p descending != 0) sorted order.
 *
 * @param s          Target set.
 * @param descending @c 0 for ascending, non-zero for descending.
 * @param visit      Visitor callback (non-zero return aborts early).
 * @param user_ctx   Opaque context pointer passed to @p visit.
 * @return @c 0 if all elements were visited, @c -1 on invalid args, or @p visit's non-zero code.
 */
int EXPORT avlset_foreach(const avlset *s, int descending,
                          avlset_visit visit, void *user_ctx);

/**
 * @brief Visit all elements @c x in @p s satisfying @p lo <= @c x <= @p hi
 *        in ascending sorted order in O(log n + k) time.
 *
 * Pass @p lo == @c NULL for an unbounded lower end, or @p hi == @c NULL for an
 * unbounded upper end.
 *
 * @param s        Target set.
 * @param lo       Inclusive lower bound key, or @c NULL.
 * @param hi       Inclusive upper bound key, or @c NULL.
 * @param visit    Visitor callback (non-zero return aborts early).
 * @param user_ctx Opaque context pointer passed to @p visit.
 * @return @c 0 on completion, @c -1 on invalid args, or @p visit's non-zero code.
 */
int EXPORT avlset_range(const avlset *s, const void *lo, const void *hi,
                        avlset_visit visit, void *user_ctx);

/* =========================================================================
 * Mathematical set relations (O(|A| + |B|) sorted merge)
 * ========================================================================= */

/**
 * @brief Test set equality (@c A == @c B).
 * @return @c 1 if @p a and @p b contain the exact same elements, @c 0 otherwise.
 */
int EXPORT avlset_equals(const avlset *a, const avlset *b);

/**
 * @brief Test whether @p a is a subset of @p b (@c A <= @c B).
 * @return @c 1 if every element of @p a is in @p b, @c 0 otherwise.
 */
int EXPORT avlset_is_subset(const avlset *a, const avlset *b);

/**
 * @brief Test whether @p a is a strict/proper subset of @p b (@c A < @c B).
 * @return @c 1 if @p a is a subset of @p b and @c |A| < @c |B|, @c 0 otherwise.
 */
int EXPORT avlset_is_proper_subset(const avlset *a, const avlset *b);

/**
 * @brief Test whether @p a is a superset of @p b (@c A >= @c B).
 * @return @c 1 if every element of @p b is in @p a, @c 0 otherwise.
 */
int EXPORT avlset_is_superset(const avlset *a, const avlset *b);

/**
 * @brief Test whether @p a and @p b share no common elements (@c A & @c B == empty).
 * @return @c 1 if disjoint, @c 0 if at least one element is shared (or invalid args).
 */
int EXPORT avlset_is_disjoint(const avlset *a, const avlset *b);

/* =========================================================================
 * Mathematical set algebra (returns newly allocated ::avlset)
 * ========================================================================= */

/**
 * @brief Return a new set containing the union @c A U @c B.
 *
 * Uses @p a's @c cmp, @c copy_fn, @c free_fn, and @c user_ctx.
 *
 * @return Newly allocated ::avlset, or @c NULL on error/OOM.
 */
avlset EXPORT *avlset_union(const avlset *a, const avlset *b);

/**
 * @brief Return a new set containing the intersection @c A & @c B.
 * @return Newly allocated ::avlset, or @c NULL on error/OOM.
 */
avlset EXPORT *avlset_intersection(const avlset *a, const avlset *b);

/**
 * @brief Return a new set containing the difference @c A \ @c B.
 * @return Newly allocated ::avlset, or @c NULL on error/OOM.
 */
avlset EXPORT *avlset_difference(const avlset *a, const avlset *b);

/**
 * @brief Return a new set containing the symmetric difference @c (A \ B) U (B \ A).
 * @return Newly allocated ::avlset, or @c NULL on error/OOM.
 */
avlset EXPORT *avlset_sym_diff(const avlset *a, const avlset *b);

/* =========================================================================
 * In-place set mutation algebra
 * ========================================================================= */

/**
 * @brief Mutate @p dst in-place to @c dst U @c src (copying new elements via @c dst->copy_fn).
 * @return ::AVLSET_OK on success, or negative @c AVLSET_ERR_* code.
 */
int EXPORT avlset_update_union(avlset *dst, const avlset *src);

/**
 * @brief Mutate @p dst in-place to @c dst & @c src (freeing removed elements via @c dst->free_fn).
 * @return ::AVLSET_OK on success, or ::AVLSET_ERR_INVALID.
 */
int EXPORT avlset_update_intersection(avlset *dst, const avlset *src);

/**
 * @brief Mutate @p dst in-place to @c dst \ @c src (freeing removed elements via @c dst->free_fn).
 * @return ::AVLSET_OK on success, or ::AVLSET_ERR_INVALID.
 */
int EXPORT avlset_update_difference(avlset *dst, const avlset *src);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_avlset.c
 * Beginner walkthrough and benchmark for the @c avlset ordered set module.
 */
#endif /* AVLSET_H */
