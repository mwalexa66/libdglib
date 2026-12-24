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
 * fixed-block memory pool implementation (slab + intrusive free list)
 ******************************************************************************/

#include "libdglib.h"
#include "mpool.h"
#include <stdlib.h>
#include <string.h>

#define MPOOL_DEFAULT_BLOCKS 64

/****************************************************************************
 * allocate a new slab holding `blocks` blocks of `stride` bytes each
 ****************************************************************************/
static mpool_chunk *mpool_new_chunk(size_t stride, size_t blocks)
{
    mpool_chunk *chunk;
    size_t data_bytes;

    if (stride == 0 || blocks == 0) {
        return NULL;
    }

    if (blocks > ((size_t)-1 - MPOOL_CHUNK_HEADER_SIZE) / stride) {
        return NULL;
    }

    data_bytes = blocks * stride;
    chunk = (mpool_chunk *)g_dg_alloc.malloc_fn(MPOOL_CHUNK_HEADER_SIZE + data_bytes);
    if (chunk != NULL) {
        chunk->next = NULL;
        chunk->capacity = blocks;
        chunk->used = 0;
    }

    return chunk;
}

/****************************************************************************
 * pool creation, bulk reset, destruction
 ****************************************************************************/

/**
 * @brief Allocate and initialize a fixed-block memory pool.
 *
 * @param block_size       Maximum usable payload size per allocation (must be >= 1).
 * @param blocks_per_chunk Number of blocks per slab chunk (0 = default 64).
 * @return Pointer to the initialized @c mpool, or NULL on invalid args, overflow, or OOM.
 */
mpool *mpool_init(size_t block_size, size_t blocks_per_chunk)
{
    mpool *p;
    mpool_chunk *first;
    size_t stride;
    size_t blocks;

    if (block_size == 0) {
        return NULL;
    }

    if (block_size > ((size_t)-1) - (MPOOL_ALIGN_SIZE - 1)) {
        return NULL;
    }

    stride = MPOOL_ALIGN_UP(block_size);
    if (stride < sizeof(mpool_slot)) {
        stride = MPOOL_ALIGN_UP(sizeof(mpool_slot));
    }

    blocks = (blocks_per_chunk == 0) ? MPOOL_DEFAULT_BLOCKS : blocks_per_chunk;

    p = (mpool *)g_dg_alloc.calloc_fn(1, sizeof(mpool));
    if (p == NULL) {
        return NULL;
    }

    first = mpool_new_chunk(stride, blocks);
    if (first == NULL) {
        g_dg_alloc.free_fn(p);
        return NULL;
    }

    p->chunks = first;
    p->tail_chunk = first;
    p->alloc_chunk = first;
    p->free_list = NULL;
    p->block_size = block_size;
    p->stride = stride;
    p->blocks_per_chunk = blocks;
    p->active_count = 0;
    p->total_capacity = blocks;

    return p;
}

/**
 * @brief Reset all slabs in O(chunks), keeping allocated memory warm for reuse.
 *
 * @param p Target memory pool (NULL-safe).
 */
void mpool_clear(mpool *p)
{
    mpool_chunk *curr;

    if (p == NULL) {
        return;
    }

    for (curr = p->chunks; curr != NULL; curr = curr->next) {
        curr->used = 0;
    }

    p->alloc_chunk = p->chunks;
    p->free_list = NULL;
    p->active_count = 0;
}

/**
 * @brief Free all allocated slabs and destroy the memory pool container.
 *
 * @param p Target memory pool (NULL-safe).
 */
void mpool_kill(mpool *p)
{
    mpool_chunk *curr;
    mpool_chunk *next;

    if (p == NULL) {
        return;
    }

    curr = p->chunks;
    while (curr != NULL) {
        next = curr->next;
        g_dg_alloc.free_fn(curr);
        curr = next;
    }

    g_dg_alloc.free_fn(p);
}

/****************************************************************************
 * standard-style block allocation and deallocation
 ****************************************************************************/

/**
 * @brief Allocate one fixed-size block from the pool in amortized O(1) time.
 *
 * @param p    Target memory pool.
 * @param size Requested byte size (must satisfy `size <= p->block_size`).
 * @return Aligned pointer to a block of @c p->block_size bytes, or NULL on error/OOM.
 */
void *mpool_malloc(mpool *p, size_t size)
{
    mpool_slot *slot;
    mpool_chunk *chunk;
    void *ptr;

    if (p == NULL || p->stride == 0 || size > p->block_size) {
        return NULL;
    }

    /* 1. reuse a recycled block if available */
    if (p->free_list != NULL) {
        slot = p->free_list;
        p->free_list = slot->next;
        slot->next = NULL;
        p->active_count++;
        return (void *)slot;
    }

    /* 2. bump-allocate from current active slab, advancing through cleared slabs */
    chunk = p->alloc_chunk;
    while (chunk != NULL && chunk->used >= chunk->capacity) {
        chunk = chunk->next;
    }

    /* 3. allocate a new slab if all existing slabs are full */
    if (chunk == NULL) {
        if (p->total_capacity > ((size_t)-1) - p->blocks_per_chunk) {
            return NULL;
        }
        chunk = mpool_new_chunk(p->stride, p->blocks_per_chunk);
        if (chunk == NULL) {
            return NULL;
        }
        if (p->tail_chunk != NULL) {
            p->tail_chunk->next = chunk;
        } else {
            p->chunks = chunk;
        }
        p->tail_chunk = chunk;
        p->total_capacity += chunk->capacity;
    }

    p->alloc_chunk = chunk;
    ptr = MPOOL_CHUNK_DATA(chunk) + (chunk->used * p->stride);
    chunk->used++;
    p->active_count++;

    return ptr;
}

/**
 * @brief Allocate and zero-initialize one block from the pool in amortized O(1) time.
 *
 * @param p     Target memory pool.
 * @param nmemb Number of elements.
 * @param size  Byte size of each element (`nmemb * size <= p->block_size`).
 * @return Zero-initialized aligned block pointer, or NULL on invalid args, overflow, or OOM.
 */
void *mpool_calloc(mpool *p, size_t nmemb, size_t size)
{
    size_t total;
    void *ptr;

    if (p == NULL) {
        return NULL;
    }

    if (nmemb != 0 && size > ((size_t)-1) / nmemb) {
        return NULL;
    }

    total = nmemb * size;
    ptr = mpool_malloc(p, total);
    if (ptr != NULL) {
        memset(ptr, 0, p->block_size);
    }

    return ptr;
}

/**
 * @brief Return a previously allocated block back to the pool's free list in O(1).
 *
 * @param p   Target memory pool.
 * @param ptr Block pointer previously returned by mpool_malloc() or mpool_calloc().
 */
void mpool_free(mpool *p, void *ptr)
{
    mpool_slot *slot;

    if (p == NULL || ptr == NULL || p->active_count == 0) {
        return;
    }

    if (!mpool_owns(p, ptr)) {
        return;
    }

    slot = (mpool_slot *)ptr;
    if (p->free_list == slot) {
        return;
    }

    slot->next = p->free_list;
    p->free_list = slot;
    p->active_count--;
}

/****************************************************************************
 * diagnostics and state queries
 ****************************************************************************/

/**
 * @brief Return the maximum usable payload size per block in @p p.
 *
 * @param p Source memory pool.
 * @return Usable block size in bytes (0 if @p p is NULL).
 */
size_t mpool_block_size(const mpool *p)
{
    return (p != NULL) ? p->block_size : 0;
}

/**
 * @brief Return the number of blocks currently checked out from @p p.
 *
 * @param p Source memory pool.
 * @return Active allocated block count (0 if @p p is NULL).
 */
size_t mpool_active_count(const mpool *p)
{
    return (p != NULL) ? p->active_count : 0;
}

/**
 * @brief Return the total block capacity across all slabs currently allocated in @p p.
 *
 * @param p Source memory pool.
 * @return Total block capacity (0 if @p p is NULL).
 */
size_t mpool_capacity(const mpool *p)
{
    return (p != NULL) ? p->total_capacity : 0;
}

/**
 * @brief Test whether @p ptr is a valid aligned block address within an active slab of @p p.
 *
 * @param p   Source memory pool.
 * @param ptr Pointer to test.
 * @return 1 if @p ptr is an exact block start within a bump-allocated slab region of @p p,
 *         0 otherwise.
 */
int mpool_owns(const mpool *p, const void *ptr)
{
    const mpool_chunk *curr;
    const unsigned char *uptr;
    const unsigned char *base;
    const unsigned char *used_end;

    if (p == NULL || ptr == NULL || p->stride == 0) {
        return 0;
    }

    uptr = (const unsigned char *)ptr;
    for (curr = p->chunks; curr != NULL; curr = curr->next) {
        base = (const unsigned char *)curr + MPOOL_CHUNK_HEADER_SIZE;
        used_end = base + (curr->used * p->stride);
        if (uptr >= base && uptr < used_end) {
            return (((size_t)(uptr - base) % p->stride) == 0) ? 1 : 0;
        }
    }

    return 0;
}