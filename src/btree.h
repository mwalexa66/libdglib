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
 * @file btree.h
 * @brief Cache-friendly high-fanout Order-@c t B-Tree ordered map and file/record
 *        index (strict ANSI C89).
 *
 * Features:
 *  - Configurable minimum degree @c t >= 2 (default ::BTREE_DEFAULT_DEGREE = 16,
 *    holding up to 31 keys and 32 children per node -> only 3–4 levels for
 *    millions of indexed records).
 *  - Contiguous key/value arrays per node searched via binary search for high
 *    CPU cache locality — ideal for in-memory database indexes and mapping keys
 *    to file byte offsets (e.g. paired with ::dg_filemap).
 *  - Full CLRS B-Tree split, borrow, and merge algorithms supporting arbitrary
 *    O(log_t n) insertion, upsert, lookup, deletion, extraction, min/max, and
 *    O(log_t n + k) ordered range scans.
 *  - Mutable @c user_ctx forwarded to comparator, destructor, and visitor callbacks.
 */

#ifndef BTREE_H
#define BTREE_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/** @brief Default B-Tree minimum degree @c t (up to 31 keys / 32 children per node). */
#define BTREE_DEFAULT_DEGREE 16

/**
 * @defgroup btree_status Status Codes for ::btree Operations
 * @{
 */
#define BTREE_OK           0  /**< Operation succeeded (new entry inserted). */
#define BTREE_UPDATED      1  /**< Existing key's value was replaced. */
#define BTREE_EXISTS       2  /**< Key already exists (not overwritten). */
#define BTREE_ERR_INVALID -1  /**< Invalid argument (NULL container/comparator/bad degree). */
#define BTREE_ERR_NOMEM   -2  /**< Heap allocation failed. */
/** @} */

/**
 * @brief Three-way key comparator callback for ::btree.
 *
 * @param a        Search key or candidate key.
 * @param b        Existing key stored in the B-Tree.
 * @param user_ctx Caller context pointer (@c bt->user_ctx).
 * @return Negative if @p a < @p b, 0 if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*btree_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Optional entry destructor invoked by btree_delete(), btree_clear(),
 *        and btree_kill().
 *
 * @param key      Stored key pointer.
 * @param val      Stored value pointer.
 * @param user_ctx Caller context pointer (@c bt->user_ctx).
 */
typedef void (*btree_free)(void *key, void *val, void *user_ctx);

/**
 * @brief Visitor callback invoked by btree_foreach() and btree_range().
 *
 * @param key      Stored key pointer.
 * @param val      Stored value pointer.
 * @param user_ctx Opaque caller context passed to the traversal function.
 * @return @c 0 to continue iteration, or non-zero to abort early and return that value.
 */
typedef int (*btree_visit)(void *key, void *val, void *user_ctx);

/**
 * @struct btree_node
 * @brief Internal or leaf B-Tree page holding up to @c 2*t - 1 sorted entries.
 */
typedef struct btree_node {
    void               **keys;     /**< Sorted array of @c n keys (capacity @c 2*t - 1). */
    void               **vals;     /**< Parallel array of @c n values (capacity @c 2*t - 1). */
    struct btree_node  **children; /**< Array of @c n + 1 child pointers (NULL for leaves). */
    int                  n;        /**< Current number of keys stored in this node. */
    int                  leaf;     /**< Non-zero if this node is a leaf. */
} btree_node;

/**
 * @struct btree
 * @brief High-fanout B-Tree container descriptor.
 */
typedef struct btree {
    btree_node *root;     /**< Root node, or NULL when empty. */
    int         t;        /**< Minimum degree (@c t >= 2; max keys/node = @c 2*t - 1). */
    size_t      size;     /**< Total number of stored key/value entries. */
    btree_cmp   cmp;      /**< Key comparator callback. */
    btree_free  free_fn;  /**< Optional key/value destructor callback. */
    void       *user_ctx; /**< Mutable caller context forwarded to callbacks. */
} btree;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle
 * ========================================================================= */

/**
 * @brief Allocate and initialize an empty ::btree with minimum degree @p min_degree.
 *
 * Pass @p min_degree == 0 to use ::BTREE_DEFAULT_DEGREE (16).
 *
 * @param min_degree Minimum degree @c t >= 2 (or 0 for default 16).
 * @param cmp        Three-way key comparator (must not be @c NULL).
 * @param free_fn    Optional key/value destructor callback (may be @c NULL).
 * @return Newly allocated ::btree, or @c NULL on error/OOM.
 */
btree EXPORT *btree_init(int min_degree, btree_cmp cmp, btree_free free_fn);

/**
 * @brief Remove all entries from @p bt (invoking @c free_fn if set) and keep @p bt reusable.
 * @param bt       Target B-Tree (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_fn; if @c NULL, falls back to @c bt->user_ctx.
 */
void EXPORT btree_clear(btree *bt, void *user_ctx);

/**
 * @brief Destroy all entries in @p bt and free the container descriptor itself.
 * @param bt       Target B-Tree (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_fn; if @c NULL, falls back to @c bt->user_ctx.
 */
void EXPORT btree_kill(btree *bt, void *user_ctx);

/* =========================================================================
 * Insertion, lookup, deletion, & metrics
 * ========================================================================= */

/**
 * @brief Insert (@p key, @p val) only if @p key is not already present (O(log_t n)).
 * @return ::BTREE_OK on insert, ::BTREE_EXISTS on duplicate, or negative error.
 */
int EXPORT btree_insert(btree *bt, void *key, void *val);

/**
 * @brief Insert (@p key, @p val), or replace an existing key's value (O(log_t n)).
 *
 * If @p key already exists, updates its value and returns ::BTREE_UPDATED
 * (writing the previous value to @p old_val_out if non-NULL).
 *
 * @return ::BTREE_OK on insert, ::BTREE_UPDATED on replace, or negative error.
 */
int EXPORT btree_upsert(btree *bt, void *key, void *val, void **old_val_out);

/**
 * @brief Test whether @p key exists in @p bt (O(log_t n)).
 * @return @c 1 if present, @c 0 otherwise.
 */
int EXPORT btree_contains(const btree *bt, const void *key);

/**
 * @brief Retrieve the value pointer associated with @p key (O(log_t n)).
 * @return Stored value pointer if found, or @c NULL if absent.
 */
void EXPORT *btree_get(const btree *bt, const void *key);

/**
 * @brief Look up @p key and optionally output both stored key and value (O(log_t n)).
 * @return @c 1 if found, @c 0 otherwise.
 */
int EXPORT btree_lookup(const btree *bt, const void *key,
                        void **out_key, void **out_val);

/**
 * @brief Remove the entry matching @p key and invoke @c bt->free_fn if set (O(log_t n)).
 * @return @c 1 if removed, @c 0 if not found or invalid arguments.
 */
int EXPORT btree_delete(btree *bt, const void *key);

/**
 * @brief Remove the entry matching @p key WITHOUT invoking @c bt->free_fn (O(log_t n)).
 * @return @c 1 if detached, @c 0 if not found or invalid arguments.
 */
int EXPORT btree_extract(btree *bt, const void *key,
                         void **out_key, void **out_val);

/** @brief Retrieve the smallest (leftmost) key/value pair. Returns @c 1 if non-empty, @c 0 if empty. */
int EXPORT btree_min(const btree *bt, void **out_key, void **out_val);

/** @brief Retrieve the largest (rightmost) key/value pair. Returns @c 1 if non-empty, @c 0 if empty. */
int EXPORT btree_max(const btree *bt, void **out_key, void **out_val);

/** @brief Return the total number of stored entries (0 if NULL). */
size_t EXPORT btree_size(const btree *bt);

/** @brief Return the current height (number of node levels; 0 if empty/NULL). */
int EXPORT btree_height(const btree *bt);

/** @brief Return @c 1 if @p bt is empty or NULL, @c 0 otherwise. */
int EXPORT btree_is_empty(const btree *bt);

/* =========================================================================
 * Ordered traversal & O(log_t n + k) range scan
 * ========================================================================= */

/**
 * @brief Visit every entry in ascending (@p descending == 0) or descending order.
 * @return @c 0 on completion, ::BTREE_ERR_INVALID on bad args, or @p visit's non-zero code.
 */
int EXPORT btree_foreach(const btree *bt, int descending,
                         btree_visit visit, void *user_ctx);

/**
 * @brief Visit all entries satisfying @p lo <= @c key <= @p hi in ascending order.
 *
 * Pass @p lo == @c NULL for an unbounded lower end, or @p hi == @c NULL for an
 * unbounded upper end.
 *
 * @return @c 0 on completion, ::BTREE_ERR_INVALID on bad args, or @p visit's non-zero code.
 */
int EXPORT btree_range(const btree *bt, const void *lo, const void *hi,
                       btree_visit visit, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_btree.c
 * Beginner walkthrough and benchmark for the @c btree high-fanout B-Tree.
 */
#endif /* BTREE_H */
