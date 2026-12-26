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
 * @file lru.c
 * @brief Implementation of the bounded O(1) LRU cache (htab + dlist + mpool).
 */

#include "libdglib.h"
#include "lru.h"
#include <stdlib.h>

#define LRU_DEFAULT_SLAB_MAX 64

/* no-op node callback so dlist_clear does not call free() on mpool blocks */
static void lru_noop_free(void *ptr, void *user_ctx)
{
    (void)ptr;
    (void)user_ctx;
}

/* keep inner container user_ctx synchronized with cache->user_ctx */
static void lru_sync_ctx(const lru *cache)
{
    if (cache != NULL) {
        if (cache->map != NULL) {
            cache->map->user_ctx = cache->user_ctx;
        }
        if (cache->order != NULL) {
            cache->order->user_ctx = cache->user_ctx;
        }
    }
}

/* allocate one intrusive dlist_node + lru_entry block from the cache pool */
static lru_entry *lru_alloc_entry(lru *cache)
{
    dlist_node *raw;

    raw = (dlist_node *)mpool_calloc(cache->pool,
                                     1,
                                     sizeof(dlist_node) + sizeof(lru_entry));
    if (raw == NULL) {
        return NULL;
    }

    return (lru_entry *)DLST_USERSPACE(raw);
}

/* return an intrusive lru_entry block back to the cache pool */
static void lru_release_entry(lru *cache, lru_entry *entry)
{
    if (cache != NULL && entry != NULL) {
        mpool_free(cache->pool, DLST_HEADER(entry));
    }
}

/* run key/value destructors on an entry with explicit context */
static void lru_destroy_payload_ctx(const lru *cache, lru_entry *entry, void *ctx)
{
    if (entry == NULL) {
        return;
    }

    if (cache->free_key != NULL && entry->key != NULL) {
        cache->free_key(entry->key, ctx);
    }
    if (cache->free_val != NULL && entry->value != NULL) {
        cache->free_val(entry->value, ctx);
    }

    entry->key = NULL;
    entry->value = NULL;
}

/* run key/value destructors on an entry */
static void lru_destroy_payload(const lru *cache, lru_entry *entry)
{
    lru_destroy_payload_ctx(cache, entry, cache->user_ctx);
}

/* promote an existing entry already linked in cache->order to MRU head */
static void lru_promote_entry(lru *cache, lru_entry *entry)
{
    if (dlist_first(cache->order) == (void *)entry) {
        return;
    }

    dlist_remove(cache->order, entry);
    dlist_push_front(cache->order, entry);
}

/**
 * @brief Create a bounded LRU cache with default @c mpool slab sizing.
 *
 * @param max_entries Maximum number of items the cache can hold (must be >= 1).
 * @param hash_fn     Key hash function (NULL defaults to @c hash_pjw64).
 * @param cmp_fn      Key comparator (NULL defaults to string comparison).
 * @param free_key    Optional destructor called when a key is evicted/deleted/cleared.
 * @param free_val    Optional destructor called when a value is evicted/replaced/cleared.
 * @return Pointer to the initialized @c lru cache, or NULL on invalid args/OOM.
 */
lru *lru_init(size_t max_entries,
              lru_hash_fn hash_fn,
              lru_cmp_fn cmp_fn,
              lru_free_fn free_key,
              lru_free_fn free_val)
{
    size_t slab_blocks;

    if (max_entries == 0) {
        return NULL;
    }

    slab_blocks = (max_entries < LRU_DEFAULT_SLAB_MAX)
                  ? max_entries
                  : LRU_DEFAULT_SLAB_MAX;

    return lru_init_ex(max_entries, slab_blocks, hash_fn, cmp_fn, free_key, free_val);
}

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
lru *lru_init_ex(size_t max_entries,
                 size_t slab_blocks,
                 lru_hash_fn hash_fn,
                 lru_cmp_fn cmp_fn,
                 lru_free_fn free_key,
                 lru_free_fn free_val)
{
    lru *cache;
    size_t init_buckets;

    if (max_entries == 0) {
        return NULL;
    }

    if (sizeof(dlist_node) > ((size_t)-1) - sizeof(lru_entry)) {
        return NULL;
    }

    if (max_entries > ((size_t)-1) - 1 - (max_entries >> 1)) {
        return NULL;
    }

    if (slab_blocks == 0) {
        slab_blocks = (max_entries < LRU_DEFAULT_SLAB_MAX)
                      ? max_entries
                      : LRU_DEFAULT_SLAB_MAX;
    }

    cache = (lru *)g_dg_alloc.calloc_fn(1, sizeof(lru));
    if (cache == NULL) {
        return NULL;
    }

    /* pre-size htab so load factor stays well below 75% at max_entries */
    init_buckets = max_entries + (max_entries >> 1) + 1;
    cache->map = htab_init(init_buckets, hash_fn, cmp_fn);
    if (cache->map == NULL) {
        g_dg_alloc.free_fn(cache);
        return NULL;
    }

    cache->order = dlist_init();
    if (cache->order == NULL) {
        htab_kill(cache->map, NULL, NULL, NULL);
        g_dg_alloc.free_fn(cache);
        return NULL;
    }

    cache->pool = mpool_init(sizeof(dlist_node) + sizeof(lru_entry), slab_blocks);
    if (cache->pool == NULL) {
        dlist_kill(cache->order, NULL, NULL);
        htab_kill(cache->map, NULL, NULL, NULL);
        g_dg_alloc.free_fn(cache);
        return NULL;
    }

    cache->max_entries = max_entries;
    cache->free_key = free_key;
    cache->free_val = free_val;
    cache->on_evict = NULL;
    cache->evict_ctx = NULL;
    cache->hits = 0;
    cache->misses = 0;
    cache->evictions = 0;
    cache->insertions = 0;
    cache->updates = 0;

    return cache;
}

/**
 * @brief Register or clear an eviction notification callback.
 *
 * @param cache    Target LRU cache.
 * @param on_evict Callback invoked before an evicted entry is destroyed (NULL to disable).
 * @param user_ctx Opaque pointer forwarded to @p on_evict.
 */
void lru_set_evict_cb(lru *cache, lru_evict_fn on_evict, void *user_ctx)
{
    if (cache == NULL) {
        return;
    }

    cache->on_evict = on_evict;
    cache->evict_ctx = user_ctx;
}

/**
 * @brief Remove all entries from the cache and reset the @c mpool in O(chunks).
 *
 * @param cache    Target LRU cache (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_key/@c free_val; if @c NULL, falls back to @c cache->user_ctx.
 */
void lru_clear(lru *cache, void *user_ctx)
{
    lru_entry *curr;
    void *ctx;

    if (cache == NULL) {
        return;
    }

    lru_sync_ctx(cache);
    ctx = (user_ctx != NULL) ? user_ctx : cache->user_ctx;

    if (cache->free_key != NULL || cache->free_val != NULL) {
        for (curr = (lru_entry *)dlist_first(cache->order);
             curr != NULL;
             curr = (lru_entry *)dlist_next(curr)) {
            lru_destroy_payload_ctx(cache, curr, ctx);
        }
    }

    htab_clear(cache->map, NULL, NULL, NULL);
    dlist_clear(cache->order, lru_noop_free, NULL);
    mpool_clear(cache->pool);
}

/**
 * @brief Destroy the LRU cache and release all entries, tables, lists, and pool slabs.
 *
 * @param cache    Target LRU cache (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to lru_clear().
 */
void lru_kill(lru *cache, void *user_ctx)
{
    if (cache == NULL) {
        return;
    }

    lru_clear(cache, user_ctx);
    mpool_kill(cache->pool);
    dlist_kill(cache->order, lru_noop_free, NULL);
    htab_kill(cache->map, NULL, NULL, NULL);
    g_dg_alloc.free_fn(cache);
}

/**
 * @brief Dynamically change the maximum entry capacity of the cache.
 *
 * @param cache           Target LRU cache.
 * @param new_max_entries New maximum capacity (must be >= 1).
 * @return LRU_OK on success, or LRU_ERR if @p cache is NULL or @p new_max_entries == 0.
 */
int lru_resize(lru *cache, size_t new_max_entries)
{
    if (cache == NULL || new_max_entries == 0) {
        return LRU_ERR;
    }

    while (cache->order->size > new_max_entries) {
        if (lru_evict_oldest(cache) != 1) {
            break;
        }
    }

    cache->max_entries = new_max_entries;
    return LRU_OK;
}

/**
 * @brief Insert a new key/value pair or update an existing key and promote to MRU.
 *
 * @param cache     Target LRU cache.
 * @param key       Key pointer (must not be NULL).
 * @param value     Value pointer to cache (may be NULL).
 * @param old_value Optional output receiving the displaced value on update.
 * @return 0 if inserted as new, 1 if existing key was updated, or LRU_ERR on failure.
 */
int lru_put(lru *cache, void *key, void *value, void **old_value)
{
    lru_entry *entry;
    void *displaced;

    if (old_value != NULL) {
        *old_value = NULL;
    }

    if (cache == NULL || key == NULL || cache->max_entries == 0) {
        return LRU_ERR;
    }

    lru_sync_ctx(cache);

    entry = (lru_entry *)htab_search(cache->map, key);
    if (entry != NULL) {
        displaced = entry->value;
        entry->value = value;

        if (old_value != NULL) {
            *old_value = displaced;
        } else if (cache->free_val != NULL && displaced != NULL && displaced != value) {
            cache->free_val(displaced, cache->user_ctx);
        }

        /* htab retains the original key pointer; free duplicate incoming key if distinct */
        if (key != entry->key && cache->free_key != NULL) {
            cache->free_key(key, cache->user_ctx);
        }

        lru_promote_entry(cache, entry);
        cache->updates++;
        return 1;
    }

    /* evict oldest entry if at capacity */
    while (cache->order->size >= cache->max_entries) {
        if (lru_evict_oldest(cache) != 1) {
            return LRU_ERR;
        }
    }

    entry = lru_alloc_entry(cache);
    if (entry == NULL) {
        return LRU_ERR;
    }

    entry->key = key;
    entry->value = value;
    entry->hits = 0;

    if (htab_insert(cache->map, key, entry, NULL) < 0) {
        lru_release_entry(cache, entry);
        return LRU_ERR;
    }

    dlist_push_front(cache->order, entry);
    cache->insertions++;
    return 0;
}

/**
 * @brief Look up @p key, promote the entry to MRU on hit, and return its value.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to look up.
 * @return Cached value pointer on hit, or NULL on miss or invalid arguments.
 */
void *lru_get(lru *cache, const void *key)
{
    lru_entry *entry;

    if (cache == NULL || key == NULL) {
        return NULL;
    }

    lru_sync_ctx(cache);

    entry = (lru_entry *)htab_search(cache->map, key);
    if (entry == NULL) {
        cache->misses++;
        return NULL;
    }

    lru_promote_entry(cache, entry);
    entry->hits++;
    cache->hits++;
    return entry->value;
}

/**
 * @brief Look up @p key with explicit hit/miss status (supports cached NULL values).
 *
 * @param cache     Target LRU cache.
 * @param key       Key pointer to look up.
 * @param out_value Optional output receiving the cached value pointer on hit.
 * @return 1 on cache hit, 0 on cache miss, or LRU_ERR if @p cache or @p key is NULL.
 */
int lru_get_found(lru *cache, const void *key, void **out_value)
{
    lru_entry *entry;

    if (cache == NULL || key == NULL) {
        return LRU_ERR;
    }

    lru_sync_ctx(cache);

    entry = (lru_entry *)htab_search(cache->map, key);
    if (entry == NULL) {
        cache->misses++;
        return 0;
    }

    lru_promote_entry(cache, entry);
    entry->hits++;
    cache->hits++;

    if (out_value != NULL) {
        *out_value = entry->value;
    }
    return 1;
}

/**
 * @brief Retrieve the cached value for @p key without altering recency or statistics.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to inspect.
 * @return Cached value pointer if present, or NULL if absent.
 */
void *lru_peek(const lru *cache, const void *key)
{
    lru_entry *entry;

    if (cache == NULL || key == NULL) {
        return NULL;
    }

    lru_sync_ctx(cache);

    entry = (lru_entry *)htab_search(cache->map, key);
    return (entry != NULL) ? entry->value : NULL;
}

/**
 * @brief Check whether @p key is currently present without altering recency or stats.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to test.
 * @return 1 if present in cache, 0 otherwise.
 */
int lru_contains(const lru *cache, const void *key)
{
    if (cache == NULL || key == NULL) {
        return 0;
    }
    lru_sync_ctx(cache);
    return htab_contains(cache->map, key);
}

/**
 * @brief Promote an existing entry to MRU without modifying its value.
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to promote.
 * @return 1 if found and promoted to MRU, 0 if not present, or LRU_ERR on invalid args.
 */
int lru_touch(lru *cache, const void *key)
{
    lru_entry *entry;

    if (cache == NULL || key == NULL) {
        return LRU_ERR;
    }

    lru_sync_ctx(cache);

    entry = (lru_entry *)htab_search(cache->map, key);
    if (entry == NULL) {
        return 0;
    }

    lru_promote_entry(cache, entry);
    return 1;
}

/**
 * @brief Remove and destroy the entry matching @p key in O(1).
 *
 * @param cache Target LRU cache.
 * @param key   Key pointer to delete.
 * @return 1 if the entry was found and deleted, 0 if not found, or LRU_ERR on invalid args.
 */
int lru_delete(lru *cache, const void *key)
{
    lru_entry *entry;

    if (cache == NULL || key == NULL) {
        return LRU_ERR;
    }

    lru_sync_ctx(cache);

    entry = (lru_entry *)htab_delete(cache->map, key, NULL);
    if (entry == NULL) {
        return 0;
    }

    dlist_remove(cache->order, entry);
    lru_destroy_payload(cache, entry);
    lru_release_entry(cache, entry);
    return 1;
}

/**
 * @brief Detach and remove @p key in O(1) without calling @c free_key or @c free_val.
 *
 * @param cache   Target LRU cache.
 * @param key     Key pointer to extract.
 * @param out_key Optional output receiving the detached key pointer.
 * @return Detached value pointer if found, or NULL if absent.
 */
void *lru_extract(lru *cache, const void *key, void **out_key)
{
    lru_entry *entry;
    void *val;

    if (cache == NULL || key == NULL) {
        return NULL;
    }

    lru_sync_ctx(cache);

    entry = (lru_entry *)htab_delete(cache->map, key, out_key);
    if (entry == NULL) {
        return NULL;
    }

    dlist_remove(cache->order, entry);
    val = entry->value;
    entry->key = NULL;
    entry->value = NULL;
    lru_release_entry(cache, entry);
    return val;
}

/**
 * @brief Explicitly evict the single least-recently-used (tail) entry in O(1).
 *
 * @param cache Target LRU cache.
 * @return 1 if an entry was evicted, 0 if the cache was empty, or LRU_ERR if NULL.
 */
int lru_evict_oldest(lru *cache)
{
    lru_entry *victim;

    if (cache == NULL) {
        return LRU_ERR;
    }

    victim = (lru_entry *)dlist_pop_back(cache->order);
    if (victim == NULL) {
        return 0;
    }

    lru_sync_ctx(cache);
    htab_delete(cache->map, victim->key, NULL);
    cache->evictions++;

    if (cache->on_evict != NULL) {
        cache->on_evict(victim->key, victim->value, cache->evict_ctx);
    }

    lru_destroy_payload(cache, victim);
    lru_release_entry(cache, victim);
    return 1;
}

/**
 * @brief Explicitly evict up to @p count oldest entries from the LRU tail.
 *
 * @param cache Target LRU cache.
 * @param count Maximum number of entries to evict.
 * @return Actual number of entries evicted.
 */
size_t lru_evict_n(lru *cache, size_t count)
{
    size_t evicted;

    if (cache == NULL || count == 0) {
        return 0;
    }

    evicted = 0;
    while (evicted < count && lru_evict_oldest(cache) == 1) {
        evicted++;
    }

    return evicted;
}

/**
 * @brief Return the key of the most-recently-used (head) entry without modifying order.
 *
 * @param cache Target LRU cache.
 * @return MRU key pointer, or NULL if @p cache is NULL or empty.
 */
void *lru_mru_key(const lru *cache)
{
    lru_entry *entry;

    if (cache == NULL) {
        return NULL;
    }

    entry = (lru_entry *)dlist_first(cache->order);
    return (entry != NULL) ? entry->key : NULL;
}

/**
 * @brief Return the value of the most-recently-used (head) entry without modifying order.
 *
 * @param cache Target LRU cache.
 * @return MRU value pointer, or NULL if @p cache is NULL or empty.
 */
void *lru_mru_val(const lru *cache)
{
    lru_entry *entry;

    if (cache == NULL) {
        return NULL;
    }

    entry = (lru_entry *)dlist_first(cache->order);
    return (entry != NULL) ? entry->value : NULL;
}

/**
 * @brief Return the key of the least-recently-used (tail) entry without modifying order.
 *
 * @param cache Target LRU cache.
 * @return LRU key pointer, or NULL if @p cache is NULL or empty.
 */
void *lru_lru_key(const lru *cache)
{
    lru_entry *entry;

    if (cache == NULL) {
        return NULL;
    }

    entry = (lru_entry *)dlist_last(cache->order);
    return (entry != NULL) ? entry->key : NULL;
}

/**
 * @brief Return the value of the least-recently-used (tail) entry without modifying order.
 *
 * @param cache Target LRU cache.
 * @return LRU value pointer, or NULL if @p cache is NULL or empty.
 */
void *lru_lru_val(const lru *cache)
{
    lru_entry *entry;

    if (cache == NULL) {
        return NULL;
    }

    entry = (lru_entry *)dlist_last(cache->order);
    return (entry != NULL) ? entry->value : NULL;
}

/**
 * @brief Return the first (most-recently-used) entry for read-only walking.
 *
 * @param cache Target LRU cache.
 * @return Pointer to the MRU @c lru_entry, or NULL if empty.
 */
const lru_entry *lru_first_mru(const lru *cache)
{
    if (cache == NULL) {
        return NULL;
    }
    return (const lru_entry *)dlist_first(cache->order);
}

/**
 * @brief Return the last (least-recently-used) entry for read-only walking.
 *
 * @param cache Target LRU cache.
 * @return Pointer to the LRU @c lru_entry, or NULL if empty.
 */
const lru_entry *lru_last_lru(const lru *cache)
{
    if (cache == NULL) {
        return NULL;
    }
    return (const lru_entry *)dlist_last(cache->order);
}

/**
 * @brief Advance to the next older entry toward the LRU tail.
 *
 * @param curr Current @c lru_entry pointer.
 * @return Next older @c lru_entry, or NULL at the LRU tail.
 */
const lru_entry *lru_next_older(const lru_entry *curr)
{
    const dlist_node *hdr;

    if (curr == NULL) {
        return NULL;
    }

    hdr = (const dlist_node *)curr - 1;
    return (hdr->next != NULL) ? (const lru_entry *)DLST_USERSPACE(hdr->next) : NULL;
}

/**
 * @brief Step backward to the previous newer entry toward the MRU head.
 *
 * @param curr Current @c lru_entry pointer.
 * @return Previous newer @c lru_entry, or NULL at the MRU head.
 */
const lru_entry *lru_prev_newer(const lru_entry *curr)
{
    const dlist_node *hdr;

    if (curr == NULL) {
        return NULL;
    }

    hdr = (const dlist_node *)curr - 1;
    return (hdr->prev != NULL) ? (const lru_entry *)DLST_USERSPACE(hdr->prev) : NULL;
}

/**
 * @brief Visit every active cache entry from most-recently-used to least-recently-used.
 *
 * @param cache    Target LRU cache.
 * @param visit    Visitor callback invoked per entry.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all entries were visited, or the non-zero return value from @p visit.
 */
int lru_foreach_mru(const lru *cache, lru_visit_fn visit, void *user_ctx)
{
    const lru_entry *curr;
    const lru_entry *next;
    int rc;

    if (cache == NULL || visit == NULL) {
        return 0;
    }

    for (curr = lru_first_mru(cache); curr != NULL; curr = next) {
        next = lru_next_older(curr);
        rc = visit(curr->key, curr->value, curr->hits, user_ctx);
        if (rc != 0) {
            return rc;
        }
    }

    return 0;
}

/**
 * @brief Visit every active cache entry from least-recently-used to most-recently-used.
 *
 * @param cache    Target LRU cache.
 * @param visit    Visitor callback invoked per entry.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all entries were visited, or the non-zero return value from @p visit.
 */
int lru_foreach_lru(const lru *cache, lru_visit_fn visit, void *user_ctx)
{
    const lru_entry *curr;
    const lru_entry *prev;
    int rc;

    if (cache == NULL || visit == NULL) {
        return 0;
    }

    for (curr = lru_last_lru(cache); curr != NULL; curr = prev) {
        prev = lru_prev_newer(curr);
        rc = visit(curr->key, curr->value, curr->hits, user_ctx);
        if (rc != 0) {
            return rc;
        }
    }

    return 0;
}

/**
 * @brief Return the number of entries currently stored in the cache.
 *
 * @param cache Target LRU cache.
 * @return Active entry count (0 if @p cache is NULL).
 */
size_t lru_size(const lru *cache)
{
    return (cache != NULL && cache->order != NULL) ? cache->order->size : 0;
}

/**
 * @brief Return the maximum entry capacity of the cache.
 *
 * @param cache Target LRU cache.
 * @return Maximum entry capacity (0 if @p cache is NULL).
 */
size_t lru_capacity(const lru *cache)
{
    return (cache != NULL) ? cache->max_entries : 0;
}

/**
 * @brief Check whether the cache contains zero entries.
 *
 * @param cache Target LRU cache.
 * @return 1 if empty or NULL, 0 otherwise.
 */
int lru_is_empty(const lru *cache)
{
    return (lru_size(cache) == 0) ? 1 : 0;
}

/**
 * @brief Check whether the cache has reached its maximum entry capacity.
 *
 * @param cache Target LRU cache.
 * @return 1 if @c size >= @c capacity, 0 otherwise.
 */
int lru_is_full(const lru *cache)
{
    if (cache == NULL) {
        return 0;
    }
    return (lru_size(cache) >= cache->max_entries) ? 1 : 0;
}

/**
 * @brief Compute the cumulative cache hit ratio in the range [0.0 .. 1.0].
 *
 * @param cache Target LRU cache.
 * @return @c hits / (hits + misses), or 0.0 if no lookups have occurred.
 */
double lru_hit_rate(const lru *cache)
{
    size_t total;

    if (cache == NULL) {
        return 0.0;
    }

    total = cache->hits + cache->misses;
    if (total == 0) {
        return 0.0;
    }

    return (double)cache->hits / (double)total;
}

/**
 * @brief Populate @p out_stats with current cache counters and @c mpool metrics.
 *
 * @param cache     Target LRU cache.
 * @param out_stats Destination @c lru_stats structure.
 */
void lru_get_stats(const lru *cache, lru_stats *out_stats)
{
    if (out_stats == NULL) {
        return;
    }

    if (cache == NULL) {
        out_stats->capacity = 0;
        out_stats->size = 0;
        out_stats->hits = 0;
        out_stats->misses = 0;
        out_stats->evictions = 0;
        out_stats->insertions = 0;
        out_stats->updates = 0;
        out_stats->pool_active = 0;
        out_stats->pool_capacity = 0;
        return;
    }

    out_stats->capacity = cache->max_entries;
    out_stats->size = lru_size(cache);
    out_stats->hits = cache->hits;
    out_stats->misses = cache->misses;
    out_stats->evictions = cache->evictions;
    out_stats->insertions = cache->insertions;
    out_stats->updates = cache->updates;
    out_stats->pool_active = mpool_active_count(cache->pool);
    out_stats->pool_capacity = mpool_capacity(cache->pool);
}

/**
 * @brief Reset cumulative hit, miss, eviction, insertion, and update counters to zero.
 *
 * @param cache Target LRU cache (NULL-safe).
 */
void lru_reset_stats(lru *cache)
{
    if (cache == NULL) {
        return;
    }

    cache->hits = 0;
    cache->misses = 0;
    cache->evictions = 0;
    cache->insertions = 0;
    cache->updates = 0;
}