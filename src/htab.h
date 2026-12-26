/**
 * @file htab.h
 * @brief Open-addressing linear-probing hash table with dynamic rehashing.
 */
#ifndef HTAB_H
#define HTAB_H

#include "libdglib.h"

#if !defined(_SSIZE_T_DEFINED) && !defined(__ssize_t_defined) && !defined(_SSIZE_T)
/** @brief Signed index type returned by htab_first() and htab_next() (-1 on end). */
typedef ptrdiff_t ssize_t;
#define _SSIZE_T_DEFINED
#define __ssize_t_defined
#define _SSIZE_T
#endif

/** @name Bucket State Constants
 *  @{
 */
#define HTAB_EMPTY    0 /**< Slot has never been occupied. */
#define HTAB_OCCUPIED 1 /**< Slot currently holds an active key/value pair. */
#define HTAB_DELETED  2 /**< Slot holds a tombstone left by a deleted entry. */
/** @} */

/**
 * @brief Hash function callback mapping a key pointer to a @c size_t hash.
 * @param key      Key pointer to hash.
 * @param user_ctx Opaque caller context pointer from @c htab::user_ctx.
 * @return Computed hash value.
 */
typedef size_t (*htab_hash_fn)(const void *key, void *user_ctx);
/**
 * @brief Key comparator callback returning 0 when @p a and @p b are equal.
 * @param a        First key pointer.
 * @param b        Second key pointer.
 * @param user_ctx Opaque caller context pointer from @c htab::user_ctx.
 * @return Zero if equal, non-zero otherwise.
 */
typedef int (*htab_cmp_fn)(const void *a, const void *b, void *user_ctx);
/**
 * @brief Optional destructor callback for freeing stored keys or values.
 * @param ptr      Pointer to the stored key or value being released.
 * @param user_ctx Opaque caller context pointer passed to htab_clear() / htab_kill().
 */
typedef void (*htab_free_fn)(void *ptr, void *user_ctx);

/**
 * @struct htab_bucket
 * @brief Single open-addressing hash table slot.
 */
typedef struct htab_bucket {
    size_t hash;         /**< Cached hash value of @c key. */
    void *key;           /**< Stored key pointer. */
    void *value;         /**< Stored value pointer. */
    unsigned char state; /**< Slot state (::HTAB_EMPTY, ::HTAB_OCCUPIED, or ::HTAB_DELETED). */
} htab_bucket;

/**
 * @struct htab
 * @brief Open-addressing linear-probing hash table descriptor.
 */
typedef struct htab {
    htab_bucket *buckets; /**< Dynamically allocated bucket array. */
    size_t capacity;      /**< Total number of allocated buckets (prime). */
    size_t size;          /**< Number of active ::HTAB_OCCUPIED entries. */
    size_t tombstones;    /**< Number of ::HTAB_DELETED tombstone slots. */
    htab_hash_fn hash_fn; /**< Key hash callback (defaults to hash_pjw64()). */
    htab_cmp_fn cmp_fn;   /**< Key equality comparator callback. */
    int pool_mode;        /**< Non-zero when tiered slab memory pool mode is requested. */
    int hdr_pooled;       /**< Non-zero if this descriptor came from the header slab pool. */
    int buf_pooled;       /**< Non-zero if @c buckets currently resides in a bucket slab pool. */
    void *user_ctx;       /**< Opaque caller context pointer forwarded to callbacks. */
} htab;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Default 64-bit PJW hash function for NUL-terminated C string keys.
 * @param key      Pointer to NUL-terminated C string.
 * @param user_ctx Unused opaque context pointer (for ::htab_hash_fn compatibility).
 * @return Computed hash value.
 */
size_t EXPORT hash_pjw64(const void *key, void *user_ctx);

/**
 * @brief Allocate and initialize a new hash table backed by standard heap allocation.
 * @param initial_capacity Minimum initial bucket count (rounded up to prime).
 * @param hash_fn          Key hash callback (or @c NULL to use hash_pjw64()).
 * @param cmp_fn           Key equality comparator (or @c NULL to use @c strcmp()).
 * @return Newly allocated ::htab handle, or @c NULL on allocation failure.
 */
htab EXPORT *htab_init(size_t initial_capacity, htab_hash_fn hash_fn, htab_cmp_fn cmp_fn);

/**
 * @brief Allocate and initialize a new hash table backed by the internal tiered slab pool.
 *
 * Uses prime-sized slab tiers (`127`, `257`, `521`, `1049`, `2099`, `4201`,
 * `8419`) to recycle descriptors and bucket arrays in O(1) without heap
 * fragmentation, falling back seamlessly to standard heap allocation above
 * the largest slab tier.
 *
 * @param initial_capacity Minimum initial bucket count (rounded up to a prime tier).
 * @param hash_fn          Key hash callback (or @c NULL to use hash_pjw64()).
 * @param cmp_fn           Key equality comparator (or @c NULL to use @c strcmp()).
 * @return Newly allocated pooled ::htab handle, or @c NULL on allocation failure.
 */
htab EXPORT *htab_init_pooled(size_t initial_capacity, htab_hash_fn hash_fn, htab_cmp_fn cmp_fn);

/**
 * @brief Switch an existing hash table between standard heap allocation and the slab pool.
 *
 * Migrates the active bucket array seamlessly between heap memory and the
 * prime-tiered slab pool while preserving all stored key/value entries and
 * purging any tombstones.
 *
 * @param t        Target hash table.
 * @param use_pool Non-zero to enable slab pool backing, zero for standard heap.
 * @return 0 on success, or -1 on invalid arguments or allocation failure.
 */
int EXPORT htab_use_pool(htab *t, int use_pool);

/**
 * @brief Query whether the hash table is currently configured to use the slab pool.
 *
 * @param t Target hash table.
 * @return 1 if memory pool mode is enabled, 0 otherwise.
 */
int EXPORT htab_is_pooled(const htab *t);

/**
 * @brief Release all internal memory pool slabs allocated for pooled hash tables.
 *
 * Should only be called after all pooled ::htab instances have been destroyed
 * via htab_kill().
 */
void EXPORT htab_pool_shutdown(void);

/**
 * @brief Remove all entries from @p t without freeing the table container itself.
 * @param t        Target hash table (NULL-safe).
 * @param free_key Optional destructor invoked on each stored key.
 * @param free_val Optional destructor invoked on each stored value.
 * @param user_ctx Opaque caller context pointer forwarded to @p free_key and @p free_val (may be NULL).
 */
void EXPORT  htab_clear(htab *t, htab_free_fn free_key, htab_free_fn free_val, void *user_ctx);

/**
 * @brief Clear all entries and free the hash table @p t and its bucket array.
 * @param t        Target hash table (NULL-safe).
 * @param free_key Optional destructor invoked on each stored key.
 * @param free_val Optional destructor invoked on each stored value.
 * @param user_ctx Opaque caller context pointer forwarded to @p free_key and @p free_val (may be NULL).
 */
void EXPORT  htab_kill(htab *t, htab_free_fn free_key, htab_free_fn free_val, void *user_ctx);

/**
 * @brief Insert or update a key/value pair in @p t, rehashing automatically at >= 2/3 load.
 *
 * Purges tombstones in-place if live occupancy is below 50%, otherwise grows
 * to the next doubled prime capacity (or next slab tier when pooled).
 *
 * @param t         Target hash table.
 * @param key       Key pointer to insert.
 * @param value     Value pointer to associate with @p key.
 * @param old_value Optional output receiving the previous value if @p key existed.
 * @return 0 on new insertion, 1 if an existing key was updated, or -1 on error/OOM.
 */
int EXPORT htab_insert(htab *t, void *key, void *value, void **old_value);

/**
 * @brief Look up the value associated with @p key in @p t.
 * @param t   Source hash table.
 * @param key Key pointer to search for.
 * @return Stored value pointer, or @c NULL if not found.
 */
void EXPORT *htab_search(const htab *t, const void *key);

/**
 * @brief Test whether @p key exists in @p t (distinguishes stored @c NULL values).
 * @param t   Source hash table.
 * @param key Key pointer to search for.
 * @return 1 if @p key is present, 0 otherwise.
 */
int EXPORT htab_contains(const htab *t, const void *key);

/**
 * @brief Delete the entry matching @p key from @p t, shrinking with hysteresis at <= 25% load.
 * @param t       Target hash table.
 * @param key     Key pointer to remove.
 * @param out_key Optional output receiving the stored key pointer for caller cleanup.
 * @return Stored value pointer of the removed entry, or @c NULL if not found.
 */
void EXPORT *htab_delete(htab *t, const void *key, void **out_key);

/**
 * @brief Return the bucket index of the first occupied entry in @p t.
 * @param t Source hash table.
 * @return Non-negative bucket index, or @c -1 if @p t is empty or @c NULL.
 */
ssize_t EXPORT htab_first(const htab *t);

/**
 * @brief Advance to the next occupied bucket index after @p prev_idx.
 * @param t        Source hash table.
 * @param prev_idx Previous bucket index returned by htab_first() or htab_next().
 * @return Next occupied bucket index, or @c -1 when iteration is complete.
 */
ssize_t EXPORT htab_next(const htab *t, ssize_t prev_idx);

/**
 * @brief Retrieve the key stored in occupied bucket @p idx.
 * @param t   Source hash table.
 * @param idx Valid occupied bucket index.
 * @return Key pointer, or @c NULL if out of range or unoccupied.
 */
void EXPORT *htab_bucket_key(const htab *t, ssize_t idx);

/**
 * @brief Retrieve the value stored in occupied bucket @p idx.
 * @param t   Source hash table.
 * @param idx Valid occupied bucket index.
 * @return Value pointer, or @c NULL if out of range or unoccupied.
 */
void EXPORT *htab_bucket_val(const htab *t, ssize_t idx);

/**
 * @brief Return the number of active entries currently stored in @p t.
 * @param t Source hash table.
 * @return Active entry count, or 0 if @p t is @c NULL.
 */
size_t EXPORT htab_size(const htab *t);

/**
 * @brief Return the current bucket array capacity of @p t.
 * @param t Source hash table.
 * @return Total bucket slot count, or 0 if @p t is @c NULL.
 */
size_t EXPORT htab_capacity(const htab *t);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_htab.c
 * Beginner sample & benchmark for standard (heap) vs tiered slab-pooled
 */
#endif /* HTAB_H */