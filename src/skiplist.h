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
 * @file skiplist.h
 * @brief Probabilistic O(log n) ordered map/dictionary implemented as a
 *        doubly-linked level-0 Skip List (Pugh, p = 1/4).
 *
 * Features:
 *  - Expected O(log n) insertion, lookup, deletion, lower_bound, and upper_bound
 *    with up to ::SKIPLIST_MAX_LEVEL (32) express lanes (supports 2^32+ items).
 *  - Doubly-linked level-0 chain for O(1) first/last/next/prev bidirectional
 *    iteration, O(1) skiplist_pop_min(), and fast O(log n + k) skiplist_range().
 *  - Per-instance embedded xorshift PRNG (no global @c rand() dependency or
 *    Windows 15-bit @c RAND_MAX limitation; deterministic seeding via
 *    skiplist_seed()).
 *  - Mutable @c user_ctx pointer forwarded to comparator, destructor, and
 *    visitor callbacks (C++ / Delphi friendly).
 *  - Strictly ANSI C89/C90 compliant.
 */

#ifndef SKIPLIST_H
#define SKIPLIST_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/** @brief Maximum number of forward express lanes per node (supports > 4B nodes). */
#define SKIPLIST_MAX_LEVEL 32

/**
 * @defgroup skiplist_status Status Codes for ::skiplist Operations
 * @{
 */
#define SKIPLIST_OK           0  /**< Operation succeeded (new entry inserted). */
#define SKIPLIST_UPDATED      1  /**< Existing key's value was replaced. */
#define SKIPLIST_EXISTS       2  /**< Key already exists (not overwritten). */
#define SKIPLIST_ERR_INVALID -1  /**< Invalid argument (NULL container/comparator). */
#define SKIPLIST_ERR_NOMEM   -2  /**< Heap allocation failed. */
/** @} */

/**
 * @brief Three-way key comparator callback.
 *
 * @param a        Search key or candidate key.
 * @param b        Existing key stored in the skip list.
 * @param user_ctx Caller context pointer (@c sl->user_ctx).
 * @return Negative if @p a < @p b, 0 if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*skiplist_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Optional entry destructor invoked by skiplist_delete(), skiplist_clear(),
 *        and skiplist_kill().
 *
 * @param key      Stored key pointer.
 * @param val      Stored value pointer.
 * @param user_ctx Caller context pointer (@c sl->user_ctx).
 */
typedef void (*skiplist_free)(void *key, void *val, void *user_ctx);

/**
 * @brief Visitor callback invoked by skiplist_foreach() and skiplist_range().
 *
 * @param key      Stored key pointer.
 * @param val      Stored value pointer.
 * @param user_ctx Opaque caller context passed to the traversal function.
 * @return @c 0 to continue iteration, or non-zero to abort early and return that value.
 */
typedef int (*skiplist_visit)(void *key, void *val, void *user_ctx);

/**
 * @struct sl_node
 * @brief Single-allocation skip list node with variable-length forward express lanes.
 */
typedef struct sl_node {
    void           *key;        /**< Key pointer ordered by @c sl->cmp. */
    void           *val;        /**< Associated value pointer (may be NULL). */
    struct sl_node *prev;       /**< Previous node on level 0 (NULL for first node). */
    int             level;      /**< Number of forward pointers allocated [1..SKIPLIST_MAX_LEVEL]. */
    struct sl_node *forward[1]; /**< Variable-length array of @c level forward links. */
} sl_node;

/**
 * @struct skiplist
 * @brief Ordered probabilistic skip list container descriptor.
 */
typedef struct skiplist {
    sl_node       *head;     /**< Sentinel header node with ::SKIPLIST_MAX_LEVEL forward lanes. */
    sl_node       *tail;     /**< Pointer to the largest (last) node on level 0, or NULL. */
    size_t         size;     /**< Current number of stored key/value entries. */
    int            level;    /**< Current highest active lane [1..SKIPLIST_MAX_LEVEL]. */
    unsigned long  rng;      /**< Per-instance 32-bit xorshift PRNG state. */
    skiplist_cmp   cmp;      /**< Key comparator callback. */
    skiplist_free  free_fn;  /**< Optional key/value destructor callback. */
    void          *user_ctx; /**< Mutable caller context forwarded to callbacks. */
} skiplist;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle & PRNG seeding
 * ========================================================================= */

/**
 * @brief Allocate and initialize an empty ::skiplist.
 *
 * @param cmp     Three-way key comparator (must not be @c NULL).
 * @param free_fn Optional key/value destructor callback (may be @c NULL).
 * @return Newly allocated ::skiplist, or @c NULL on error/OOM.
 */
skiplist EXPORT *skiplist_init(skiplist_cmp cmp, skiplist_free free_fn);

/**
 * @brief Seed the per-instance PRNG for deterministic level generation.
 *
 * @param sl   Target skip list (NULL-safe).
 * @param seed Non-zero seed value (0 is mapped to a default non-zero constant).
 */
void EXPORT skiplist_seed(skiplist *sl, unsigned long seed);

/**
 * @brief Remove all entries from @p sl (invoking @c free_fn if set) and keep @p sl reusable.
 * @param sl       Target skip list (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_fn; if @c NULL, falls back to @c sl->user_ctx.
 */
void EXPORT skiplist_clear(skiplist *sl, void *user_ctx);

/**
 * @brief Destroy all entries in @p sl and free the skip list descriptor itself.
 * @param sl       Target skip list (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_fn; if @c NULL, falls back to @c sl->user_ctx.
 */
void EXPORT skiplist_kill(skiplist *sl, void *user_ctx);

/* =========================================================================
 * Core insertion, lookup, deletion, & metrics
 * ========================================================================= */

/**
 * @brief Insert (@p key, @p val) only if @p key is not already present (O(log n)).
 *
 * @param sl  Target skip list.
 * @param key Key pointer to insert.
 * @param val Value pointer associated with @p key (may be NULL).
 * @return ::SKIPLIST_OK if inserted, ::SKIPLIST_EXISTS if duplicate, or negative error.
 */
int EXPORT skiplist_insert(skiplist *sl, void *key, void *val);

/**
 * @brief Insert (@p key, @p val), or replace an existing key's value (O(log n)).
 *
 * If @p key already exists, its value is replaced with @p val and
 * ::SKIPLIST_UPDATED is returned. When @p old_val_out is non-NULL, the previous
 * value pointer is written there so the caller can release it cleanly.
 *
 * @param sl          Target skip list.
 * @param key         Key pointer.
 * @param val         New value pointer.
 * @param old_val_out Optional output receiving the replaced value on update.
 * @return ::SKIPLIST_OK on insert, ::SKIPLIST_UPDATED on replace, or negative error.
 */
int EXPORT skiplist_upsert(skiplist *sl, void *key, void *val, void **old_val_out);

/**
 * @brief Test whether @p key exists in @p sl (O(log n)).
 * @return @c 1 if present, @c 0 otherwise.
 */
int EXPORT skiplist_contains(const skiplist *sl, const void *key);

/**
 * @brief Retrieve the value pointer associated with @p key (O(log n)).
 * @return Value pointer if found, or @c NULL if absent (use skiplist_lookup() to
 *         distinguish a stored @c NULL value from absence).
 */
void EXPORT *skiplist_get(const skiplist *sl, const void *key);

/**
 * @brief Look up @p key and optionally output both stored key and value (O(log n)).
 * @param sl      Target skip list.
 * @param key     Key to locate.
 * @param out_key Optional output receiving stored key pointer.
 * @param out_val Optional output receiving stored value pointer.
 * @return @c 1 if found, @c 0 otherwise.
 */
int EXPORT skiplist_lookup(const skiplist *sl, const void *key,
                           void **out_key, void **out_val);

/**
 * @brief Remove the entry matching @p key and invoke @c sl->free_fn if set (O(log n)).
 * @return @c 1 if removed, @c 0 if not found or invalid arguments.
 */
int EXPORT skiplist_delete(skiplist *sl, const void *key);

/**
 * @brief Remove the entry matching @p key WITHOUT invoking @c sl->free_fn (O(log n)).
 *
 * @param sl      Target skip list.
 * @param key     Key to detach.
 * @param out_key Optional output receiving detached key pointer.
 * @param out_val Optional output receiving detached value pointer.
 * @return @c 1 if found and detached, @c 0 otherwise.
 */
int EXPORT skiplist_extract(skiplist *sl, const void *key,
                            void **out_key, void **out_val);

/**
 * @brief Detach and return the smallest (first) entry in O(1) time without calling @c free_fn.
 * @return @c 1 if an entry was popped, @c 0 if empty or invalid.
 */
int EXPORT skiplist_pop_min(skiplist *sl, void **out_key, void **out_val);

/**
 * @brief Detach and return the largest (last) entry in O(log n) time without calling @c free_fn.
 * @return @c 1 if an entry was popped, @c 0 if empty or invalid.
 */
int EXPORT skiplist_pop_max(skiplist *sl, void **out_key, void **out_val);

/** @brief Return the number of entries stored in @p sl (0 if NULL). */
size_t EXPORT skiplist_size(const skiplist *sl);

/** @brief Return @c 1 if @p sl is empty or NULL, @c 0 otherwise. */
int EXPORT skiplist_is_empty(const skiplist *sl);

/** @brief Return the current active height (lane count) of @p sl (0 if NULL). */
int EXPORT skiplist_level(const skiplist *sl);

/* =========================================================================
 * Ordered bounds, bidirectional cursors, & range iteration
 * ========================================================================= */

/** @brief Return the first (minimum) node in O(1) time, or @c NULL if empty. */
sl_node EXPORT *skiplist_first(const skiplist *sl);

/** @brief Return the last (maximum) node in O(1) time, or @c NULL if empty. */
sl_node EXPORT *skiplist_last(const skiplist *sl);

/** @brief Return the next node in ascending order in O(1) time, or @c NULL at end. */
sl_node EXPORT *skiplist_next(const sl_node *node);

/** @brief Return the previous node in descending order in O(1) time, or @c NULL at start. */
sl_node EXPORT *skiplist_prev(const sl_node *node);

/** @brief Return @c node->key (NULL-safe). */
void EXPORT *skiplist_node_key(const sl_node *node);

/** @brief Return @c node->val (NULL-safe). */
void EXPORT *skiplist_node_val(const sl_node *node);

/**
 * @brief Return the first node whose key is >= @p key (O(log n)), or @c NULL.
 */
sl_node EXPORT *skiplist_lower_bound(const skiplist *sl, const void *key);

/**
 * @brief Return the first node whose key is > @p key (O(log n)), or @c NULL.
 */
sl_node EXPORT *skiplist_upper_bound(const skiplist *sl, const void *key);

/**
 * @brief Visit every entry in ascending (@p descending == 0) or descending order.
 * @return @c 0 on completion, ::SKIPLIST_ERR_INVALID on bad args, or @p visit's non-zero code.
 */
int EXPORT skiplist_foreach(const skiplist *sl, int descending,
                            skiplist_visit visit, void *user_ctx);

/**
 * @brief Visit all entries with @p lo <= @c key <= @p hi in ascending order in O(log n + k).
 *
 * Pass @p lo == @c NULL for unbounded lower end, or @p hi == @c NULL for unbounded upper end.
 *
 * @return @c 0 on completion, ::SKIPLIST_ERR_INVALID on bad args, or @p visit's non-zero code.
 */
int EXPORT skiplist_range(const skiplist *sl, const void *lo, const void *hi,
                          skiplist_visit visit, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_skiplist.c
 * Beginner walkthrough and benchmark for the @c skiplist module.
 */
#endif /* SKIPLIST_H */
