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
 * @file lru.h
 * @brief Bounded O(1) Least-Recently-Used (LRU) cache backed by htab, dlist, and mpool.
 *
 * Combines an open-addressing hash table (`htab`) for O(1) key lookup, an
 * intrusive doubly-linked list (`dlist`) for O(1) recency promotion and tail
 * eviction, and a fixed-block slab memory pool (`mpool`) for zero-fragmentation
 * entry recycling. Strictly compliant with ANSI C (C89/C90).
 */

#ifndef LRU_H
#define LRU_H

#include "libdglib.h"
#include "htab.h"
#include "dlist.h"
#include "mpool.h"
#include <stddef.h>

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
#define LRU_OK        0   /**< Operation completed successfully */
#define LRU_ERR      -1   /**< Invalid argument or memory allocation failure */
#define LRU_NOTFOUND -2   /**< Requested key was not found in the cache */
/** @} */

/**
 * @typedef lru_hash_fn
 * @brief Key hash callback signature (matches @c htab_hash_fn).
 *
 * @param key      Key pointer to hash.
 * @param user_ctx Opaque caller context pointer from @c lru::user_ctx.
 * @return Pointer-width hash code.
 */
typedef htab_hash_fn lru_hash_fn;

/**
 * @typedef lru_cmp_fn
 * @brief Key comparison callback signature (matches @c htab_cmp_fn).
 *
 * @param a        First key pointer.
 * @param b        Second key pointer.
 * @param user_ctx Opaque caller context pointer from @c lru::user_ctx.
 * @return Negative if a < b, zero if a == b, positive if a > b.
 */
typedef htab_cmp_fn lru_cmp_fn;

/**
 * @typedef lru_free_fn
 * @brief Key or value destructor callback signature (matches @c htab_free_fn).
 *
 * @param ptr      Pointer to the key or value being released.
 * @param user_ctx Opaque caller context pointer from @c lru::user_ctx.
 */
typedef htab_free_fn lru_free_fn;

/**
 * @typedef lru_evict_fn
 * @brief Optional notification callback invoked right before an entry is evicted.
 *
 * Invoked when an entry is displaced due to capacity overflow (via lru_put() or
 * lru_resize()) or explicit eviction (via lru_evict_oldest() / lru_evict_n()),
 * immediately prior to running @c free_key and @c free_val.
 *
 * @param key      Evicted key pointer.
 * @param value    Evicted value pointer.
 * @param user_ctx Caller-supplied opaque context pointer.
 */
typedef void (*lru_evict_fn)(void *key, void *value, void *user_ctx);

/**
 * @typedef lru_visit_fn
 * @brief Entry visitor callback used by lru_foreach_mru() and lru_foreach_lru().
 *
 * @param key        Entry key pointer.
 * @param value      Entry value pointer.
 * @param entry_hits Number of cache hits recorded for this entry.
 * @param user_ctx   Caller-supplied opaque context pointer.
 * @return Zero to continue iteration, or non-zero to stop early and return that code.
 */
typedef int (*lru_visit_fn)(void *key, void *value, size_t entry_hits, void *user_ctx);

/**
 * @struct lru_entry
 * @brief Intrusive cache entry payload stored inside each @c dlist_node block.
 *
 * Allocated from the cache's @c mpool as @c sizeof(dlist_node) + @c sizeof(lru_entry)
 * so its user-space address doubles directly as a @c dlist node pointer.
 */
typedef struct lru_entry {
    void *key;      /**< Key pointer indexed by @c htab */
    void *value;    /**< Cached value pointer */
    size_t hits;    /**< Number of hits on this entry since insertion */
} lru_entry;

/**
 * @struct lru_stats
 * @brief Cache telemetry and memory-pool utilization snapshot.
 */
typedef struct lru_stats {
    size_t capacity;        /**< Maximum entry capacity */
    size_t size;            /**< Current active entry count */
    size_t hits;            /**< Total lookup hits */
    size_t misses;          /**< Total lookup misses */
    size_t evictions;       /**< Total entries evicted due to capacity/evict calls */
    size_t insertions;      /**< Total new keys inserted */
    size_t updates;         /**< Total existing keys updated in place */
    size_t pool_active;     /**< Active blocks checked out from @c mpool */
    size_t pool_capacity;   /**< Total block capacity across allocated @c mpool slabs */
} lru_stats;

/**
 * @struct lru
 * @brief Bounded LRU cache container combining @c htab, @c dlist, and @c mpool.
 */
typedef struct lru {
    htab *map;              /**< Hash table mapping key -> @c lru_entry* */
    dlist *order;           /**< Doubly-linked recency list (head = MRU, tail = LRU) */
    mpool *pool;            /**< Fixed-block slab pool for @c dlist_node + @c lru_entry */
    size_t max_entries;     /**< Maximum number of cached entries before tail eviction */
    lru_free_fn free_key;   /**< Optional destructor for evicted/deleted/cleared keys */
    lru_free_fn free_val;   /**< Optional destructor for evicted/replaced/cleared values */
    lru_evict_fn on_evict;  /**< Optional callback notified upon entry eviction */
    void *evict_ctx;        /**< Opaque user context passed to @c on_evict */
    void *user_ctx;         /**< Opaque caller context pointer forwarded to hash, cmp, and free callbacks */
    size_t hits;            /**< Cumulative lookup hit counter */
    size_t misses;          /**< Cumulative lookup miss counter */
    size_t evictions;       /**< Cumulative eviction counter */
    size_t insertions;      /**< Cumulative new-insertion counter */
    size_t updates;         /**< Cumulative in-place update counter */
} lru;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Create a bounded LRU cache with default @c mpool slab sizing.
 *
 * Pass NULL for @p hash_fn and @p cmp_fn to use @c hash_pjw64 and @c strcmp
 * for NUL-terminated C-string keys.
 *
 * @param max_entries Maximum number of items the cache can hold (must be >= 1).
 * @param hash_fn     Key hash function (NULL defaults to @c hash_pjw64).
 * @param cmp_fn      Key comparator (NULL defaults to string comparison).
 * @param free_key    Optional destructor called when a key is evicted/deleted/cleared.
 * @param free_val    Optional destructor called when a value is evicted/replaced/cleared.
 * @return Pointer to the initialized @c lru cache, or NULL on invalid args/OOM.
 */
lru EXPORT *lru_init(size_t max_entries,
                     lru_hash_fn hash_fn,
                     lru_cmp_fn cmp_fn,
                     lru_free_fn free_key,
                     lru_free_fn free_val);

/**
 * @brief Create a bounded LRU cache with explicit @c mpool slab granularity.
 *
 * @param max_entries Maximum number of items the cache can hold (must be >= 1).
 * @param slab_blocks Number of entries per @c mpool slab chunk (0 = automatic).
 * @param hash_fn     Key hash function (NULL defaults to @c hash_pjw64).
 * @param cmp_fn      Key comparator (NULL defaults to string comparison).
 * @param free_key    Optional destructor called when a key is evicted/deleted/cleared.
 * @param free_val    Optional destructor called when a value is evicted/replaced/cleared.
 * @return Pointer to the initialized @c lru cache, or NULL on invalid args/OOM.
 */
lru EXPORT *lru_init_ex(size_t max_entries,
                        size_t slab_blocks,
                        lru_hash_fn hash_fn,
                        lru_cmp_fn cmp_fn,
                        lru_free_fn free_key,
                        lru_free_fn free_val);

/**
 * @brief Register or clear an eviction notification callback.
 *
 * @param cache    Target LRU cache.
 * @param on_evict Callback invoked before an evicted entry is destroyed (NULL to disable).
 * @param user_ctx Opaque pointer forwarded to @p on_evict.
 */
void EXPORT lru_set_evict_cb(lru *cache, lru_evict_fn on_evict, void *user_ctx);

/**
 * @brief Remove all entries from the cache and reset the @c mpool in O(chunks).
 *
 * Invokes @c free_key and @c free_val (if configured) on every active entry,
 * clears @c htab and @c dlist, and rewinds all @c mpool slabs so existing
 * memory remains warm for immediate reuse.
 *
 * @param cache    Target LRU cache (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_key/@c free_val; if @c NULL, falls back to @c cache->user_ctx.
 */
void EXPORT lru_clear(lru *cache, void *user_ctx);

/**
 * @brief Destroy the LRU cache and release all entries, tables, lists, and pool slabs.
 *
 * @param cache    Target LRU cache (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_key/@c free_val; if @c NULL, falls back to @c cache->user_ctx.
 */
void EXPORT lru_kill(lru *cache, void *user_ctx);

/**
 * @brief Dynamically change the maximum entry capacity of the cache.
 *
 * If @p new_max_entries is smaller than the current entry count, the oldest
 * LRU entries are evicted in order until @c size <= @p new_max_entries.
 *
 * @param cache           Target LRU cache.
 * @param new_max_entries New maximum capacity (must be >= 1).
 * @return LRU_OK on success, or LRU_ERR if @p cache is NULL or @p new_max_entries == 0.
 */
int EXPORT lru_resize(lru *cache, size_t new_max_entries);

/**
 * @brief Insert a new key/value pair or update an existing key and promote to MRU.
 *
 * - If @p key already exists: promotes the entry to MRU, updates its value, and
 *   either writes the previous value to @p *old_value (if @p old_value != NULL)
 *   or destroys it via @c free_val (if configured and @p old_value == NULL).
 *   If @p key is a distinct pointer from the stored key and @c free_key is set,
 *   the duplicate incoming @p key is released automatically.
 * - If @p key is new and the cache is full: evicts the least-recently-used tail
 *   entry first and recycles its @c mpool slot in O(1).
 *
 * @param cache     Target LRU cache.
 * @param key       Key pointer (must not be NULL).
 * @param value     Value pointer to cache (may be NULL).
 * @param old_value Optional output receiving the displaced value on update.
 * @return 0 if inserted as new, 1 if existing key was updated, or LRU_ERR on failure.
 */
int EXPORT lru_put(lru *cache, void *key, void *value, void **old_value);

/**
 * @brief Look up @p key, promote the entry to MRU on hit, and return its value.
 *
 * Increments @c hits and @c entry->hits on a match, or @c misses if absent.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to look up.
 * @return Cached value pointer on hit, or NULL on miss or invalid arguments.
 */
void EXPORT *lru_get(lru *cache, const void *key);

/**
 * @brief Look up @p key with explicit hit/miss status (supports cached NULL values).
 *
 * Promotes the entry to MRU and updates hit/miss statistics identically to lru_get().
 *
 * @param cache     Target LRU cache.
 * @param key       Key pointer to look up.
 * @param out_value Optional output receiving the cached value pointer on hit.
 * @return 1 on cache hit, 0 on cache miss, or LRU_ERR if @p cache or @p key is NULL.
 */
int EXPORT lru_get_found(lru *cache, const void *key, void **out_value);

/**
 * @brief Retrieve the cached value for @p key without altering recency or statistics.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to inspect.
 * @return Cached value pointer if present, or NULL if absent.
 */
void EXPORT *lru_peek(const lru *cache, const void *key);

/**
 * @brief Check whether @p key is currently present without altering recency or stats.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to test.
 * @return 1 if present in cache, 0 otherwise.
 */
int EXPORT lru_contains(const lru *cache, const void *key);

/**
 * @brief Promote an existing entry to MRU without modifying its value.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to promote.
 * @return 1 if found and promoted to MRU, 0 if not present, or LRU_ERR on invalid args.
 */
int EXPORT lru_touch(lru *cache, const void *key);

/**
 * @brief Remove and destroy the entry matching @p key in O(1).
 *
 * Invokes @c free_key and @c free_val (if configured) and returns the entry block
 * to @c mpool. Does not trigger @c on_evict.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to delete.
 * @return 1 if the entry was found and deleted, 0 if not found, or LRU_ERR on invalid args.
 */
int EXPORT lru_delete(lru *cache, const void *key);

/**
 * @brief Detach and remove @p key in O(1) without calling @c free_key or @c free_val.
 *
 * Transfers ownership of the detached value (and optionally key) back to the caller,
 * while returning the internal entry node slot to @c mpool.
 *
 * @param cache   Target LRU cache.
 * @param key     Key pointer to extract.
 * @param out_key Optional output receiving the detached key pointer.
 * @return Detached value pointer if found, or NULL if absent.
 */
void EXPORT *lru_extract(lru *cache, const void *key, void **out_key);

/**
 * @brief Explicitly evict the single least-recently-used (tail) entry in O(1).
 *
 * Invokes @c on_evict (if configured), runs @c free_key and @c free_val, and
 * returns the node slot to @c mpool.
 *
 * @param cache Target LRU cache.
 * @return 1 if an entry was evicted, 0 if the cache was empty, or LRU_ERR if NULL.
 */
int EXPORT lru_evict_oldest(lru *cache);

/**
 * @brief Explicitly evict up to @p count oldest entries from the LRU tail.
 *
 * @param cache Target LRU cache.
 * @param count Maximum number of entries to evict.
 * @return Actual number of entries evicted.
 */
size_t EXPORT lru_evict_n(lru *cache, size_t count);

/**
 * @brief Return the key of the most-recently-used (head) entry without modifying order.
 *
 * @param cache Target LRU cache.
 * @return MRU key pointer, or NULL if @p cache is NULL or empty.
 */
void EXPORT *lru_mru_key(const lru *cache);

/**
 * @brief Return the value of the most-recently-used (head) entry without modifying order.
 *
 * @param cache Target LRU cache.
 * @return MRU value pointer, or NULL if @p cache is NULL or empty.
 */
void EXPORT *lru_mru_val(const lru *cache);

/**
 * @brief Return the key of the least-recently-used (tail) entry without modifying order.
 *
 * @param cache Target LRU cache.
 * @return LRU key pointer, or NULL if @p cache is NULL or empty.
 */
void EXPORT *lru_lru_key(const lru *cache);

/**
 * @brief Return the value of the least-recently-used (tail) entry without modifying order.
 *
 * @param cache Target LRU cache.
 * @return LRU value pointer, or NULL if @p cache is NULL or empty.
 */
void EXPORT *lru_lru_val(const lru *cache);

/**
 * @brief Return the first (most-recently-used) entry for read-only walking.
 *
 * @param cache Target LRU cache.
 * @return Pointer to the MRU @c lru_entry, or NULL if empty.
 */
const lru_entry EXPORT *lru_first_mru(const lru *cache);

/**
 * @brief Return the last (least-recently-used) entry for read-only walking.
 *
 * @param cache Target LRU cache.
 * @return Pointer to the LRU @c lru_entry, or NULL if empty.
 */
const lru_entry EXPORT *lru_last_lru(const lru *cache);

/**
 * @brief Advance to the next older entry toward the LRU tail.
 *
 * @param curr Current @c lru_entry pointer.
 * @return Next older @c lru_entry, or NULL at the LRU tail.
 */
const lru_entry EXPORT *lru_next_older(const lru_entry *curr);

/**
 * @brief Step backward to the previous newer entry toward the MRU head.
 *
 * @param curr Current @c lru_entry pointer.
 * @return Previous newer @c lru_entry, or NULL at the MRU head.
 */
const lru_entry EXPORT *lru_prev_newer(const lru_entry *curr);

/**
 * @brief Visit every active cache entry from most-recently-used to least-recently-used.
 *
 * @param cache    Target LRU cache.
 * @param visit    Visitor callback invoked per entry.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all entries were visited, or the non-zero return value from @p visit.
 */
int EXPORT lru_foreach_mru(const lru *cache, lru_visit_fn visit, void *user_ctx);

/**
 * @brief Visit every active cache entry from least-recently-used to most-recently-used.
 *
 * @param cache    Target LRU cache.
 * @param visit    Visitor callback invoked per entry.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all entries were visited, or the non-zero return value from @p visit.
 */
int EXPORT lru_foreach_lru(const lru *cache, lru_visit_fn visit, void *user_ctx);

/**
 * @brief Return the number of entries currently stored in the cache.
 *
 * @param cache Target LRU cache.
 * @return Active entry count (0 if @p cache is NULL).
 */
size_t EXPORT lru_size(const lru *cache);

/**
 * @brief Return the maximum entry capacity of the cache.
 *
 * @param cache Target LRU cache.
 * @return Maximum entry capacity (0 if @p cache is NULL).
 */
size_t EXPORT lru_capacity(const lru *cache);

/**
 * @brief Check whether the cache contains zero entries.
 *
 * @param cache Target LRU cache.
 * @return 1 if empty or NULL, 0 otherwise.
 */
int EXPORT lru_is_empty(const lru *cache);

/**
 * @brief Check whether the cache has reached its maximum entry capacity.
 *
 * @param cache Target LRU cache.
 * @return 1 if @c size >= @c capacity, 0 otherwise.
 */
int EXPORT lru_is_full(const lru *cache);

/**
 * @brief Compute the cumulative cache hit ratio in the range [0.0 .. 1.0].
 *
 * @param cache Target LRU cache.
 * @return @c hits / (hits + misses), or 0.0 if no lookups have occurred.
 */
double EXPORT lru_hit_rate(const lru *cache);

/**
 * @brief Populate @p out_stats with current cache counters and @c mpool metrics.
 *
 * @param cache     Target LRU cache.
 * @param out_stats Destination @c lru_stats structure.
 */
void EXPORT lru_get_stats(const lru *cache, lru_stats *out_stats);

/**
 * @brief Reset cumulative hit, miss, eviction, insertion, and update counters to zero.
 *
 * Does not modify cached entries or per-entry hit counts.
 *
 * @param cache Target LRU cache (NULL-safe).
 */
void EXPORT lru_reset_stats(lru *cache);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_lru.c
 * Beginner tutorial & benchmark for the O(1) bounded LRU cache.
 */
#endif /* LRU_H */