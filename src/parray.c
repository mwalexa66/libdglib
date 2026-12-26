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
 * @file parray.c
 * @brief Implementation of the generic auto-growable/auto-shrinkable pointer array.
 */

#include "libdglib.h"
#include "parray.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PARRAY_MIN_CAP          8
#define PARRAY_QSORT_CUTOFF     12
#define PARRAY_QSORT_STACK_SIZE 64
#define PARRAY_POOL_TIERS       8
#define PARRAY_HDR_SLAB_BLOCKS  16
#define PARRAY_BUF_SLAB_BLOCKS  8

/* intrusive free-list node stored inside recycled pool slots */
typedef struct parray_pool_slot {
    struct parray_pool_slot *next;
} parray_pool_slot;

/* fixed-block slab chunk header */
typedef struct parray_pool_chunk {
    struct parray_pool_chunk *next;
    size_t capacity;
    size_t used;
} parray_pool_chunk;

/* fundamental C89 alignment union for slab payload offsets */
typedef union parray_align_u {
    void *ptr_val;
    parray_pool_slot *slot_val;
    size_t size_val;
    long long_val;
    double double_val;
    void (*fn_val)(void);
} parray_align_u;

#define PARRAY_CHUNK_HDR_SIZE \
    ((sizeof(parray_pool_chunk) + (sizeof(parray_align_u) - 1)) & ~(sizeof(parray_align_u) - 1))

#define PARRAY_CHUNK_DATA(c) ((unsigned char *)(c) + PARRAY_CHUNK_HDR_SIZE)

/* slab pool state for one block stride */
typedef struct parray_slab_pool {
    parray_pool_chunk *chunks;
    parray_pool_chunk *tail_chunk;
    parray_pool_chunk *alloc_chunk;
    parray_pool_slot *free_list;
    size_t stride;
    size_t blocks_per_chunk;
    int initialized;
} parray_slab_pool;

/* global internal pools: only allocate slabs on demand when pooled mode is used */
static parray_slab_pool g_hdr_pool;
static parray_slab_pool g_buf_pools[PARRAY_POOL_TIERS];

/* PRNG state for Fisher-Yates shuffle */
static unsigned long g_rng_state = 0UL;
static int g_rng_seeded = 0;

/* map a capacity to its power-of-2 pool tier [0..7], or -1 if > 1024 */
static int parray_tier_for_cap(size_t cap)
{
    size_t tier_cap;
    int tier;

    tier_cap = PARRAY_MIN_CAP;
    for (tier = 0; tier < PARRAY_POOL_TIERS; tier++) {
        if (cap <= tier_cap) {
            return tier;
        }
        tier_cap <<= 1;
    }
    return -1;
}

/* return exact capacity corresponding to pool tier [0..7] */
static size_t parray_cap_for_tier(int tier)
{
    return (size_t)PARRAY_MIN_CAP << tier;
}

/* ensure a slab pool descriptor is initialized */
static void parray_slab_ensure(parray_slab_pool *p, size_t stride, size_t blocks)
{
    if (!p->initialized) {
        if (stride < sizeof(parray_pool_slot)) {
            stride = sizeof(parray_pool_slot);
        }
        p->chunks = NULL;
        p->tail_chunk = NULL;
        p->alloc_chunk = NULL;
        p->free_list = NULL;
        p->stride = stride;
        p->blocks_per_chunk = blocks;
        p->initialized = 1;
    }
}

/* allocate one slab chunk */
static parray_pool_chunk *parray_slab_new_chunk(size_t stride, size_t blocks)
{
    parray_pool_chunk *chunk;

    if (stride == 0 || blocks == 0 ||
        blocks > ((size_t)-1 - PARRAY_CHUNK_HDR_SIZE) / stride) {
        return NULL;
    }

    chunk = (parray_pool_chunk *)g_dg_alloc.malloc_fn(PARRAY_CHUNK_HDR_SIZE + (blocks * stride));
    if (chunk != NULL) {
        chunk->next = NULL;
        chunk->capacity = blocks;
        chunk->used = 0;
    }
    return chunk;
}

/* pop or bump-allocate one block from a slab pool */
static void *parray_slab_alloc(parray_slab_pool *p)
{
    parray_pool_slot *slot;
    parray_pool_chunk *chunk;
    void *ptr;

    if (p->free_list != NULL) {
        slot = p->free_list;
        p->free_list = slot->next;
        slot->next = NULL;
        return (void *)slot;
    }

    chunk = p->alloc_chunk;
    while (chunk != NULL && chunk->used == chunk->capacity) {
        chunk = chunk->next;
    }

    if (chunk == NULL) {
        chunk = parray_slab_new_chunk(p->stride, p->blocks_per_chunk);
        if (chunk == NULL) {
            return NULL;
        }
        if (p->tail_chunk != NULL) {
            p->tail_chunk->next = chunk;
        } else {
            p->chunks = chunk;
        }
        p->tail_chunk = chunk;
    }

    p->alloc_chunk = chunk;
    ptr = PARRAY_CHUNK_DATA(chunk) + (chunk->used * p->stride);
    chunk->used++;
    return ptr;
}

/* return one block back to a slab pool free list */
static void parray_slab_free(parray_slab_pool *p, void *ptr)
{
    parray_pool_slot *slot;

    if (p == NULL || !p->initialized || ptr == NULL) {
        return;
    }

    slot = (parray_pool_slot *)ptr;
    slot->next = p->free_list;
    p->free_list = slot;
}

/* free all chunks held by a single slab pool */
static void parray_slab_destroy(parray_slab_pool *p)
{
    parray_pool_chunk *curr;
    parray_pool_chunk *next;

    if (!p->initialized) {
        return;
    }

    curr = p->chunks;
    while (curr != NULL) {
        next = curr->next;
        g_dg_alloc.free_fn(curr);
        curr = next;
    }

    p->chunks = NULL;
    p->tail_chunk = NULL;
    p->alloc_chunk = NULL;
    p->free_list = NULL;
    p->initialized = 0;
}

/* release a backing pointer buffer according to whether it is pooled or heap */
static void parray_free_buffer(void **buf, size_t cap, int is_pooled)
{
    int tier;

    if (buf == NULL) {
        return;
    }

    if (is_pooled) {
        tier = parray_tier_for_cap(cap);
        if (tier >= 0) {
            parray_slab_free(&g_buf_pools[tier], buf);
            return;
        }
    }

    g_dg_alloc.free_fn(buf);
}

/* reallocate backing pointer buffer to new_cap using either pool or heap */
static int parray_realloc_buffer(parray *arr, size_t new_cap)
{
    void **new_items;
    size_t actual_cap;
    int new_pooled;
    int tier;

    if (new_cap == 0) {
        parray_free_buffer(arr->items, arr->capacity, arr->buf_pooled);
        arr->items = NULL;
        arr->capacity = 0;
        arr->buf_pooled = 0;
        return PARRAY_OK;
    }

    if (new_cap < PARRAY_MIN_CAP) {
        new_cap = PARRAY_MIN_CAP;
    }

    if (new_cap > ((size_t)-1) / sizeof(void *)) {
        return PARRAY_ERR;
    }

    new_items = NULL;
    actual_cap = new_cap;
    new_pooled = 0;

    if (arr->pool_mode) {
        tier = parray_tier_for_cap(new_cap);
        if (tier >= 0) {
            actual_cap = parray_cap_for_tier(tier);
            parray_slab_ensure(&g_buf_pools[tier],
                               actual_cap * sizeof(void *),
                               PARRAY_BUF_SLAB_BLOCKS);
            new_items = (void **)parray_slab_alloc(&g_buf_pools[tier]);
            if (new_items != NULL) {
                new_pooled = 1;
            }
        }
    }

    if (new_items == NULL) {
        /* use standard realloc when both old and new buffers are on the heap */
        if (!arr->buf_pooled && arr->items != NULL) {
            new_items = (void **)g_dg_alloc.realloc_fn(arr->items, actual_cap * sizeof(void *));
            if (new_items == NULL) {
                return PARRAY_ERR;
            }
            arr->items = new_items;
            arr->capacity = actual_cap;
            return PARRAY_OK;
        }

        new_items = (void **)g_dg_alloc.malloc_fn(actual_cap * sizeof(void *));
        if (new_items == NULL) {
            return PARRAY_ERR;
        }
        new_pooled = 0;
    }

    if (arr->items != NULL && arr->count > 0) {
        memcpy(new_items, arr->items, arr->count * sizeof(void *));
    }

    parray_free_buffer(arr->items, arr->capacity, arr->buf_pooled);
    arr->items = new_items;
    arr->capacity = actual_cap;
    arr->buf_pooled = new_pooled;
    return PARRAY_OK;
}

/* ensure room for at least one additional pointer */
static int parray_ensure_grow(parray *arr)
{
    size_t new_cap;

    if (arr->count < arr->capacity) {
        return PARRAY_OK;
    }

    if (arr->capacity == 0) {
        new_cap = PARRAY_MIN_CAP;
    } else {
        if (arr->capacity > ((size_t)-1) / 2) {
            return PARRAY_ERR;
        }
        new_cap = arr->capacity * 2;
    }

    return parray_realloc_buffer(arr, new_cap);
}

/* shrink capacity by half when count <= capacity / 4 (with hysteresis) */
static void parray_maybe_shrink(parray *arr)
{
    size_t target_cap;

    if (!arr->auto_shrink || arr->capacity <= PARRAY_MIN_CAP) {
        return;
    }

    if (arr->count == 0) {
        (void)parray_realloc_buffer(arr, PARRAY_MIN_CAP);
        return;
    }

    if (arr->count <= arr->capacity / 4) {
        target_cap = arr->capacity / 2;
        if (target_cap < PARRAY_MIN_CAP) {
            target_cap = PARRAY_MIN_CAP;
        }
        if (target_cap >= arr->count && target_cap < arr->capacity) {
            (void)parray_realloc_buffer(arr, target_cap);
        }
    }
}

/* remove adjacent duplicates from an already-sorted array in O(n) */
static void parray_dedupe_sorted(parray *arr)
{
    size_t read_idx;
    size_t write_idx;

    if (arr->cmp == NULL || arr->count < 2) {
        return;
    }

    write_idx = 1;
    for (read_idx = 1; read_idx < arr->count; read_idx++) {
        if (arr->cmp(arr->items[write_idx - 1], arr->items[read_idx], arr->user_ctx) != 0) {
            arr->items[write_idx] = arr->items[read_idx];
            write_idx++;
        }
    }

    if (write_idx != arr->count) {
        memset(&arr->items[write_idx], 0, (arr->count - write_idx) * sizeof(void *));
        arr->count = write_idx;
        parray_maybe_shrink(arr);
    }
}

/* insertion sort helper for small partitions inside integrated QuickSort */
static void parray_insertion_sort_range(void **items, size_t lo, size_t hi,
                                        parray_cmp cmp, void *user_ctx)
{
    size_t i;
    size_t j;
    void *key;

    for (i = lo + 1; i <= hi; i++) {
        key = items[i];
        j = i;
        while (j > lo && cmp(items[j - 1], key, user_ctx) > 0) {
            items[j] = items[j - 1];
            j--;
        }
        items[j] = key;
    }
}

/* integrated non-recursive median-of-three QuickSort (no stdlib qsort) */
static void parray_quicksort_impl(void **items, size_t count,
                                  parray_cmp cmp, void *user_ctx)
{
    size_t lo_stack[PARRAY_QSORT_STACK_SIZE];
    size_t hi_stack[PARRAY_QSORT_STACK_SIZE];
    int top;
    size_t lo;
    size_t hi;
    size_t mid;
    size_t i;
    size_t j;
    size_t left_len;
    size_t right_len;
    void *pivot;
    void *tmp;

    if (count < 2) {
        return;
    }

    top = 0;
    lo = 0;
    hi = count - 1;

    for (;;) {
        if (hi - lo < PARRAY_QSORT_CUTOFF) {
            if (lo < hi) {
                parray_insertion_sort_range(items, lo, hi, cmp, user_ctx);
            }
            if (top == 0) {
                break;
            }
            top--;
            lo = lo_stack[top];
            hi = hi_stack[top];
            continue;
        }

        /* median-of-three ordering: items[lo] <= items[mid] <= items[hi] */
        mid = lo + (hi - lo) / 2;
        if (cmp(items[lo], items[mid], user_ctx) > 0) {
            tmp = items[lo];
            items[lo] = items[mid];
            items[mid] = tmp;
        }
        if (cmp(items[lo], items[hi], user_ctx) > 0) {
            tmp = items[lo];
            items[lo] = items[hi];
            items[hi] = tmp;
        }
        if (cmp(items[mid], items[hi], user_ctx) > 0) {
            tmp = items[mid];
            items[mid] = items[hi];
            items[hi] = tmp;
        }

        /* park pivot at hi - 1; items[lo] and items[hi] act as sentinels */
        pivot = items[mid];
        items[mid] = items[hi - 1];
        items[hi - 1] = pivot;

        i = lo;
        j = hi - 1;
        for (;;) {
            while (i < hi - 1 && cmp(items[++i], pivot, user_ctx) < 0) {
            }
            while (j > lo && cmp(items[--j], pivot, user_ctx) > 0) {
            }
            if (i >= j) {
                break;
            }
            tmp = items[i];
            items[i] = items[j];
            items[j] = tmp;
        }

        /* restore pivot to final index i */
        tmp = items[i];
        items[i] = items[hi - 1];
        items[hi - 1] = tmp;

        left_len = (i > lo) ? (i - lo) : 0;
        right_len = (hi > i) ? (hi - i) : 0;

        /* push larger sub-partition first to bound stack depth <= log2(N) */
        if (left_len > right_len) {
            if (left_len > 1) {
                if (top < PARRAY_QSORT_STACK_SIZE) {
                    lo_stack[top] = lo;
                    hi_stack[top] = i - 1;
                    top++;
                } else {
                    parray_insertion_sort_range(items, lo, i - 1, cmp, user_ctx);
                }
            }
            if (right_len > 1) {
                lo = i + 1;
            } else if (top > 0) {
                top--;
                lo = lo_stack[top];
                hi = hi_stack[top];
            } else {
                break;
            }
        } else {
            if (right_len > 1) {
                if (top < PARRAY_QSORT_STACK_SIZE) {
                    lo_stack[top] = i + 1;
                    hi_stack[top] = hi;
                    top++;
                } else {
                    parray_insertion_sort_range(items, i + 1, hi, cmp, user_ctx);
                }
            }
            if (left_len > 1) {
                hi = i - 1;
            } else if (top > 0) {
                top--;
                lo = lo_stack[top];
                hi = hi_stack[top];
            } else {
                break;
            }
        }
    }
}

/* generate next 32-bit pseudo-random number (Xorshift32) */
static unsigned long parray_next_rand(void)
{
    unsigned long x;

    if (!g_rng_seeded) {
        g_rng_state = ((unsigned long)time(NULL)) ^ 0x9E3779B9UL;
        if (g_rng_state == 0UL) {
            g_rng_state = 0x12345678UL;
        }
        g_rng_seeded = 1;
    }

    x = g_rng_state & 0xFFFFFFFFUL;
    x ^= (x << 13) & 0xFFFFFFFFUL;
    x ^= (x >> 17);
    x ^= (x << 5) & 0xFFFFFFFFUL;
    if (x == 0UL) {
        x = 0x6C078965UL;
    }
    g_rng_state = x;
    return x;
}

/* internal constructor shared by heap and pooled initializers */
static parray *parray_create_internal(parray_cmp cmp, parray_dupes dupes, int pooled)
{
    parray *arr;

    if (pooled) {
        parray_slab_ensure(&g_hdr_pool, sizeof(parray), PARRAY_HDR_SLAB_BLOCKS);
        arr = (parray *)parray_slab_alloc(&g_hdr_pool);
        if (arr == NULL) {
            return NULL;
        }
        memset(arr, 0, sizeof(parray));
        arr->hdr_pooled = 1;
    } else {
        arr = (parray *)g_dg_alloc.calloc_fn(1, sizeof(parray));
        if (arr == NULL) {
            return NULL;
        }
        arr->hdr_pooled = 0;
    }

    arr->items = NULL;
    arr->count = 0;
    arr->capacity = 0;
    arr->cmp = cmp;
    arr->dupes = dupes;
    arr->sorted = 0;
    arr->auto_shrink = 1;
    arr->pool_mode = pooled ? 1 : 0;
    arr->buf_pooled = 0;

    return arr;
}

/**
 * @brief Create a new pointer array backed by standard malloc/realloc/free.
 *
 * @param cmp   Optional comparator callback (required if sorted mode is used).
 * @param dupes Initial duplicate policy.
 * @return Pointer to the initialized array, or NULL on allocation failure.
 */
parray *parray_init(parray_cmp cmp, parray_dupes dupes)
{
    return parray_create_internal(cmp, dupes, 0);
}

/**
 * @brief Create a new pointer array backed by the internal tiered slab memory pool.
 *
 * @param cmp   Optional comparator callback (required if sorted mode is used).
 * @param dupes Initial duplicate policy.
 * @return Pointer to the initialized pooled array, or NULL on allocation failure.
 */
parray *parray_init_pooled(parray_cmp cmp, parray_dupes dupes)
{
    return parray_create_internal(cmp, dupes, 1);
}

/**
 * @brief Switch an existing array between standard heap allocation and the memory pool.
 *
 * @param arr      Target pointer array.
 * @param use_pool Non-zero to enable memory pool backing, zero for standard heap.
 * @return PARRAY_OK on success, or PARRAY_ERR on invalid input or allocation failure.
 */
int parray_use_pool(parray *arr, int use_pool)
{
    int target_mode;
    int old_mode;

    if (arr == NULL) {
        return PARRAY_ERR;
    }

    target_mode = use_pool ? 1 : 0;
    if (arr->pool_mode == target_mode) {
        return PARRAY_OK;
    }

    old_mode = arr->pool_mode;
    arr->pool_mode = target_mode;
    if (arr->items != NULL) {
        if (parray_realloc_buffer(arr, arr->capacity) != PARRAY_OK) {
            arr->pool_mode = old_mode;
            return PARRAY_ERR;
        }
    }

    return PARRAY_OK;
}

/**
 * @brief Query whether the array is currently configured to use the memory pool.
 *
 * @param arr Target pointer array.
 * @return 1 if memory pool mode is enabled, 0 otherwise.
 */
int parray_is_pooled(const parray *arr)
{
    return (arr != NULL && arr->pool_mode) ? 1 : 0;
}

/**
 * @brief Release all internal memory pool slabs allocated for pooled arrays.
 */
void parray_pool_shutdown(void)
{
    int i;

    parray_slab_destroy(&g_hdr_pool);
    for (i = 0; i < PARRAY_POOL_TIERS; i++) {
        parray_slab_destroy(&g_buf_pools[i]);
    }
}

/**
 * @brief Remove all elements from the array and shrink capacity back to minimum.
 *
 * @param arr      Target pointer array.
 * @param free_fn  Optional destructor invoked on each stored pointer before removal.
 * @param user_ctx Opaque caller context pointer forwarded to @p free_fn.
 */
void parray_clear(parray *arr, parray_free_fn free_fn, void *user_ctx)
{
    size_t i;

    if (arr == NULL) {
        return;
    }

    if (free_fn != NULL && arr->items != NULL) {
        for (i = 0; i < arr->count; i++) {
            free_fn(arr->items[i], user_ctx);
        }
    }

    if (arr->items != NULL && arr->count > 0) {
        memset(arr->items, 0, arr->count * sizeof(void *));
    }

    arr->count = 0;
    if (arr->items != NULL && arr->capacity > PARRAY_MIN_CAP) {
        (void)parray_realloc_buffer(arr, PARRAY_MIN_CAP);
    }
}

/**
 * @brief Clear all elements and destroy the pointer array container.
 *
 * @param arr      Target pointer array (NULL-safe).
 * @param free_fn  Optional destructor invoked on each stored pointer before freeing.
 * @param user_ctx Opaque caller context pointer forwarded to parray_clear().
 */
void parray_kill(parray *arr, parray_free_fn free_fn, void *user_ctx)
{
    int was_hdr_pooled;

    if (arr == NULL) {
        return;
    }

    parray_clear(arr, free_fn, user_ctx);
    parray_free_buffer(arr->items, arr->capacity, arr->buf_pooled);
    arr->items = NULL;
    arr->capacity = 0;
    arr->buf_pooled = 0;

    was_hdr_pooled = arr->hdr_pooled;
    if (was_hdr_pooled) {
        parray_slab_free(&g_hdr_pool, arr);
    } else {
        g_dg_alloc.free_fn(arr);
    }
}

/**
 * @brief Enable or disable sorted mode (Delphi TStringList Sorted behavior).
 *
 * @param arr    Target pointer array.
 * @param sorted Non-zero to enable sorted mode, zero to disable.
 * @return PARRAY_OK on success, or PARRAY_ERR if @p arr is NULL or lacks a comparator.
 */
int parray_set_sorted(parray *arr, int sorted)
{
    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (!sorted) {
        arr->sorted = 0;
        return PARRAY_OK;
    }

    if (arr->cmp == NULL) {
        return PARRAY_ERR;
    }

    arr->sorted = 1;
    if (arr->dupes == PARRAY_DUP_ACCEPT) {
        arr->dupes = PARRAY_DUP_IGNORE;
    }

    if (arr->count > 1) {
        parray_quicksort_impl(arr->items, arr->count, arr->cmp, arr->user_ctx);
        if (arr->dupes != PARRAY_DUP_ACCEPT) {
            parray_dedupe_sorted(arr);
        }
    }

    return PARRAY_OK;
}

/**
 * @brief Query whether sorted mode is currently active.
 *
 * @param arr Target pointer array.
 * @return 1 if sorted mode is enabled, 0 otherwise.
 */
int parray_is_sorted(const parray *arr)
{
    return (arr != NULL && arr->sorted) ? 1 : 0;
}

/**
 * @brief Set the duplicate-handling policy.
 *
 * @param arr   Target pointer array.
 * @param dupes New duplicate policy.
 * @return PARRAY_OK on success, or PARRAY_ERR if @p arr is NULL.
 */
int parray_set_dupes(parray *arr, parray_dupes dupes)
{
    if (arr == NULL) {
        return PARRAY_ERR;
    }

    arr->dupes = dupes;
    if (arr->sorted && dupes != PARRAY_DUP_ACCEPT && arr->count > 1) {
        parray_dedupe_sorted(arr);
    }

    return PARRAY_OK;
}

/**
 * @brief Retrieve the active duplicate-handling policy.
 *
 * @param arr Target pointer array.
 * @return Active @c parray_dupes policy (defaults to PARRAY_DUP_ACCEPT if NULL).
 */
parray_dupes parray_get_dupes(const parray *arr)
{
    return (arr != NULL) ? arr->dupes : PARRAY_DUP_ACCEPT;
}

/**
 * @brief Set or replace the element comparison callback.
 *
 * @param arr Target pointer array.
 * @param cmp New comparator callback.
 * @return PARRAY_OK on success, or PARRAY_ERR if @p arr is NULL or @p cmp is NULL while sorted.
 */
int parray_set_cmp(parray *arr, parray_cmp cmp)
{
    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (arr->sorted && cmp == NULL) {
        return PARRAY_ERR;
    }

    arr->cmp = cmp;
    if (arr->sorted && arr->count > 1) {
        parray_quicksort_impl(arr->items, arr->count, arr->cmp, arr->user_ctx);
        if (arr->dupes != PARRAY_DUP_ACCEPT) {
            parray_dedupe_sorted(arr);
        }
    }

    return PARRAY_OK;
}

/**
 * @brief Enable or disable automatic capacity shrinking when elements are removed.
 *
 * @param arr    Target pointer array.
 * @param enable Non-zero to enable auto-shrinking, zero to disable.
 */
void parray_set_auto_shrink(parray *arr, int enable)
{
    if (arr != NULL) {
        arr->auto_shrink = enable ? 1 : 0;
    }
}

/**
 * @brief Ensure the array can hold at least @p min_capacity pointers without reallocating.
 *
 * @param arr          Target pointer array.
 * @param min_capacity Minimum required slot capacity.
 * @return PARRAY_OK on success, or PARRAY_ERR on invalid input or allocation failure.
 */
int parray_reserve(parray *arr, size_t min_capacity)
{
    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (min_capacity <= arr->capacity) {
        return PARRAY_OK;
    }

    return parray_realloc_buffer(arr, min_capacity);
}

/**
 * @brief Shrink allocated capacity down to match the current element count.
 *
 * @param arr Target pointer array.
 * @return PARRAY_OK on success, or PARRAY_ERR on invalid input or allocation failure.
 */
int parray_shrink_to_fit(parray *arr)
{
    size_t target;

    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (arr->items == NULL) {
        return PARRAY_OK;
    }

    target = (arr->count < PARRAY_MIN_CAP) ? PARRAY_MIN_CAP : arr->count;
    if (target >= arr->capacity) {
        return PARRAY_OK;
    }

    return parray_realloc_buffer(arr, target);
}

/**
 * @brief Return the number of elements currently stored in the array.
 *
 * @param arr Target pointer array.
 * @return Active element count (0 if @p arr is NULL).
 */
size_t parray_count(const parray *arr)
{
    return (arr != NULL) ? arr->count : 0;
}

/**
 * @brief Return the current allocated pointer slot capacity.
 *
 * @param arr Target pointer array.
 * @return Allocated slot capacity (0 if @p arr is NULL).
 */
size_t parray_capacity(const parray *arr)
{
    return (arr != NULL) ? arr->capacity : 0;
}

/**
 * @brief Check whether the array contains zero elements.
 *
 * @param arr Target pointer array.
 * @return 1 if empty or NULL, 0 otherwise.
 */
int parray_is_empty(const parray *arr)
{
    return (arr == NULL || arr->count == 0) ? 1 : 0;
}

/**
 * @brief Retrieve the pointer stored at @p index.
 *
 * @param arr   Target pointer array.
 * @param index Zero-based element index.
 * @return Stored pointer, or NULL if @p arr is NULL or @p index is out of bounds.
 */
void *parray_get(const parray *arr, size_t index)
{
    if (arr == NULL || index >= arr->count) {
        return NULL;
    }
    return arr->items[index];
}

/**
 * @brief Retrieve the first pointer in the array (index 0).
 *
 * @param arr Target pointer array.
 * @return First pointer, or NULL if @p arr is NULL or empty.
 */
void *parray_first(const parray *arr)
{
    if (arr == NULL || arr->count == 0) {
        return NULL;
    }
    return arr->items[0];
}

/**
 * @brief Retrieve the last pointer in the array (index count - 1).
 *
 * @param arr Target pointer array.
 * @return Last pointer, or NULL if @p arr is NULL or empty.
 */
void *parray_last(const parray *arr)
{
    if (arr == NULL || arr->count == 0) {
        return NULL;
    }
    return arr->items[arr->count - 1];
}

/**
 * @brief Return direct read-only access to the underlying contiguous pointer array.
 *
 * @param arr Target pointer array.
 * @return Base @c void * const * pointer, or NULL if @p arr is NULL or empty.
 */
void * const *parray_data(const parray *arr)
{
    if (arr == NULL || arr->count == 0) {
        return NULL;
    }
    return arr->items;
}

/**
 * @brief Add a pointer to the array (sorted/duplicate-aware).
 *
 * @param arr       Target pointer array.
 * @param item      Pointer to add.
 * @param out_index Optional output receiving the inserted or existing index.
 * @return PARRAY_OK on insertion, PARRAY_EDUP if rejected as duplicate, or PARRAY_ERR on failure.
 */
int parray_add(parray *arr, void *item, size_t *out_index)
{
    size_t idx;
    int found;

    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (!arr->sorted) {
        if (parray_ensure_grow(arr) != PARRAY_OK) {
            return PARRAY_ERR;
        }
        idx = arr->count;
        arr->items[idx] = item;
        arr->count++;
        if (out_index != NULL) {
            *out_index = idx;
        }
        return PARRAY_OK;
    }

    /* sorted mode: locate insertion index via iterative binary search */
    found = parray_bsearch(arr, item, &idx);
    if (found < 0) {
        return PARRAY_ERR;
    }

    if (found == 1 && arr->dupes != PARRAY_DUP_ACCEPT) {
        if (out_index != NULL) {
            *out_index = idx;
        }
        return PARRAY_EDUP;
    }

    if (parray_ensure_grow(arr) != PARRAY_OK) {
        return PARRAY_ERR;
    }

    if (idx < arr->count) {
        memmove(&arr->items[idx + 1],
                &arr->items[idx],
                (arr->count - idx) * sizeof(void *));
    }

    arr->items[idx] = item;
    arr->count++;
    if (out_index != NULL) {
        *out_index = idx;
    }
    return PARRAY_OK;
}

/**
 * @brief Insert a pointer at a specific zero-based index (unsorted mode only).
 *
 * @param arr   Target pointer array.
 * @param index Insertion position in the range [0 .. count].
 * @param item  Pointer to insert.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR on bounds/alloc error.
 */
int parray_insert(parray *arr, size_t index, void *item)
{
    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (arr->sorted) {
        return PARRAY_ESORTED;
    }

    if (index > arr->count) {
        return PARRAY_ERR;
    }

    if (parray_ensure_grow(arr) != PARRAY_OK) {
        return PARRAY_ERR;
    }

    if (index < arr->count) {
        memmove(&arr->items[index + 1],
                &arr->items[index],
                (arr->count - index) * sizeof(void *));
    }

    arr->items[index] = item;
    arr->count++;
    return PARRAY_OK;
}

/**
 * @brief Replace the pointer at @p index (unsorted mode only).
 *
 * @param arr     Target pointer array.
 * @param index   Zero-based index in the range [0 .. count - 1].
 * @param item    New pointer value to store.
 * @param out_old Optional output receiving the displaced pointer.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR on bounds error.
 */
int parray_set(parray *arr, size_t index, void *item, void **out_old)
{
    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (arr->sorted) {
        return PARRAY_ESORTED;
    }

    if (index >= arr->count) {
        return PARRAY_ERR;
    }

    if (out_old != NULL) {
        *out_old = arr->items[index];
    }
    arr->items[index] = item;
    return PARRAY_OK;
}

/**
 * @brief Delete and return the pointer at @p index, shifting trailing elements left.
 *
 * @param arr   Target pointer array.
 * @param index Zero-based index to remove.
 * @return Removed pointer, or NULL if @p arr is NULL or @p index is out of bounds.
 */
void *parray_delete(parray *arr, size_t index)
{
    void *removed;

    if (arr == NULL || index >= arr->count) {
        return NULL;
    }

    removed = arr->items[index];
    if (index + 1 < arr->count) {
        memmove(&arr->items[index],
                &arr->items[index + 1],
                (arr->count - index - 1) * sizeof(void *));
    }

    arr->count--;
    arr->items[arr->count] = NULL;
    parray_maybe_shrink(arr);
    return removed;
}

/**
 * @brief Locate and remove the first element matching @p key.
 *
 * @param arr Target pointer array.
 * @param key Key pointer passed to comparator (or compared by address if cmp is NULL).
 * @return Removed pointer, or NULL if not found.
 */
void *parray_remove(parray *arr, const void *key)
{
    size_t idx;

    if (arr == NULL || arr->count == 0) {
        return NULL;
    }

    if (parray_find(arr, key, &idx) != 1) {
        return NULL;
    }

    return parray_delete(arr, idx);
}

/**
 * @brief Remove and return the last pointer in the array.
 *
 * @param arr Target pointer array.
 * @return Removed last pointer, or NULL if @p arr is NULL or empty.
 */
void *parray_pop(parray *arr)
{
    if (arr == NULL || arr->count == 0) {
        return NULL;
    }
    return parray_delete(arr, arr->count - 1);
}

/**
 * @brief Exchange the pointers at @p idx1 and @p idx2 (unsorted mode only).
 *
 * @param arr  Target pointer array.
 * @param idx1 First zero-based index.
 * @param idx2 Second zero-based index.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR on bounds error.
 */
int parray_swap(parray *arr, size_t idx1, size_t idx2)
{
    void *tmp;

    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (arr->sorted) {
        return PARRAY_ESORTED;
    }

    if (idx1 >= arr->count || idx2 >= arr->count) {
        return PARRAY_ERR;
    }

    if (idx1 != idx2) {
        tmp = arr->items[idx1];
        arr->items[idx1] = arr->items[idx2];
        arr->items[idx2] = tmp;
    }

    return PARRAY_OK;
}

/**
 * @brief Reverse all elements in place (unsorted mode only).
 *
 * @param arr Target pointer array.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR if @p arr is NULL.
 */
int parray_reverse(parray *arr)
{
    size_t left;
    size_t right;
    void *tmp;

    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (arr->sorted) {
        return PARRAY_ESORTED;
    }

    if (arr->count < 2) {
        return PARRAY_OK;
    }

    left = 0;
    right = arr->count - 1;
    while (left < right) {
        tmp = arr->items[left];
        arr->items[left] = arr->items[right];
        arr->items[right] = tmp;
        left++;
        right--;
    }

    return PARRAY_OK;
}

/**
 * @brief Seed the internal pseudo-random number generator used by parray_shuffle().
 *
 * @param seed Seed value (zero is remapped to a non-zero default constant).
 */
void parray_seed(unsigned long seed)
{
    g_rng_state = (seed != 0UL) ? seed : 0x9E3779B9UL;
    g_rng_seeded = 1;
}

/**
 * @brief Randomly shuffle all elements in place using Fisher-Yates (unsorted mode only).
 *
 * @param arr Target pointer array.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR if @p arr is NULL.
 */
int parray_shuffle(parray *arr)
{
    size_t i;
    size_t j;
    void *tmp;

    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (arr->sorted) {
        return PARRAY_ESORTED;
    }

    if (arr->count < 2) {
        return PARRAY_OK;
    }

    for (i = arr->count - 1; i > 0; i--) {
        j = (size_t)(parray_next_rand() % (unsigned long)(i + 1));
        if (i != j) {
            tmp = arr->items[i];
            arr->items[i] = arr->items[j];
            arr->items[j] = tmp;
        }
    }

    return PARRAY_OK;
}

/**
 * @brief Perform an iterative (non-recursive) binary search on a sorted array.
 *
 * @param arr       Sorted pointer array.
 * @param key       Key pointer to search for.
 * @param out_index Optional output receiving the first matching index if found, or the
 *                  lower-bound insertion index if not found.
 * @return 1 if found, 0 if not found, or PARRAY_ERR if @p arr is NULL, unsorted, or lacks cmp.
 */
int parray_bsearch(const parray *arr, const void *key, size_t *out_index)
{
    size_t lo;
    size_t hi;
    size_t mid;
    int cmp_res;
    int found;

    if (arr == NULL || !arr->sorted || arr->cmp == NULL) {
        return PARRAY_ERR;
    }

    lo = 0;
    hi = arr->count;
    found = 0;

    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        cmp_res = arr->cmp(arr->items[mid], key, arr->user_ctx);
        if (cmp_res < 0) {
            lo = mid + 1;
        } else if (cmp_res > 0) {
            hi = mid;
        } else {
            found = 1;
            hi = mid;
        }
    }

    if (out_index != NULL) {
        *out_index = lo;
    }
    return found;
}

/**
 * @brief Search for @p key in either sorted or unsorted mode.
 *
 * @param arr       Target pointer array.
 * @param key       Key pointer to search for.
 * @param out_index Optional output receiving the matching index (or insertion index if sorted).
 * @return 1 if found, 0 if not found, or PARRAY_ERR if @p arr is NULL.
 */
int parray_find(const parray *arr, const void *key, size_t *out_index)
{
    size_t i;

    if (arr == NULL) {
        return PARRAY_ERR;
    }

    if (arr->sorted) {
        return parray_bsearch(arr, key, out_index);
    }

    for (i = 0; i < arr->count; i++) {
        if (arr->cmp != NULL) {
            if (arr->cmp(arr->items[i], key, arr->user_ctx) == 0) {
                if (out_index != NULL) {
                    *out_index = i;
                }
                return 1;
            }
        } else if (arr->items[i] == key) {
            if (out_index != NULL) {
                *out_index = i;
            }
            return 1;
        }
    }

    if (out_index != NULL) {
        *out_index = arr->count;
    }
    return 0;
}

/**
 * @brief Sort the array in place using an integrated non-recursive QuickSort.
 *
 * @param arr Target pointer array.
 * @return PARRAY_OK on success, or PARRAY_ERR if @p arr is NULL or lacks a comparator.
 */
int parray_sort(parray *arr)
{
    if (arr == NULL || arr->cmp == NULL) {
        return PARRAY_ERR;
    }

    if (arr->count > 1) {
        parray_quicksort_impl(arr->items, arr->count, arr->cmp, arr->user_ctx);
        if (arr->sorted && arr->dupes != PARRAY_DUP_ACCEPT) {
            parray_dedupe_sorted(arr);
        }
    }

    return PARRAY_OK;
}

/**
 * @brief Sort an unsorted array in place using an explicit comparator callback.
 *
 * @param arr      Target pointer array.
 * @param cmp      Comparator function to order elements.
 * @param user_ctx Opaque caller context pointer forwarded to @p cmp.
 * @return PARRAY_OK on success, PARRAY_ESORTED if locked to another comparator, or PARRAY_ERR.
 */
int parray_sort_by(parray *arr, parray_cmp cmp, void *user_ctx)
{
    if (arr == NULL || cmp == NULL) {
        return PARRAY_ERR;
    }

    if (arr->sorted && cmp != arr->cmp) {
        return PARRAY_ESORTED;
    }

    if (arr->count > 1) {
        parray_quicksort_impl(arr->items, arr->count, cmp, user_ctx);
        if (arr->sorted && arr->dupes != PARRAY_DUP_ACCEPT) {
            parray_dedupe_sorted(arr);
        }
    }

    return PARRAY_OK;
}

/**
 * @brief Iterate over every pointer in index order [0 .. count - 1].
 *
 * @param arr      Target pointer array.
 * @param visit    Callback invoked for each element.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all elements were visited, or the non-zero value returned by @p visit.
 */
int parray_foreach(const parray *arr, parray_visit_fn visit, void *user_ctx)
{
    size_t i;
    int rc;

    if (arr == NULL || visit == NULL) {
        return 0;
    }

    for (i = 0; i < arr->count; i++) {
        rc = visit(i, arr->items[i], user_ctx);
        if (rc != 0) {
            return rc;
        }
    }

    return 0;
}