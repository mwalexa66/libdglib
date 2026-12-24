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
 * circular (ring) buffer implementation - single flat allocation
 ******************************************************************************/

#include "libdglib.h"
#include "rbuf.h"

/****************************************************************************
 * internal descriptor invariant guard
 ****************************************************************************/
static int rbuf_is_valid(const rbuf *r)
{
    if (r == NULL || r->capacity == 0 || r->elem_size == 0) {
        return 0;
    }
    if (r->count > r->capacity ||
        r->head >= r->capacity ||
        r->tail >= r->capacity) {
        return 0;
    }
    return 1;
}

/****************************************************************************
 * creation, clearance, destruction
 ****************************************************************************/

/**
 * @brief Allocate and initialize a circular buffer holding @p capacity elements
 *        of @p elem_size bytes each.
 *
 * @param capacity  Maximum number of elements (must be >= 1).
 * @param elem_size Byte size of each element (must be >= 1).
 * @return Pointer to the initialized @c rbuf, or NULL on invalid args, overflow, or OOM.
 */
rbuf *rbuf_init(size_t capacity, size_t elem_size)
{
    rbuf *ptr;

    if (capacity == 0 || elem_size == 0) {
        return NULL;
    }

    /* guard against size_t multiplication overflow */
    if (capacity > ((size_t)-1 - sizeof(rbuf)) / elem_size) {
        return NULL;
    }

    ptr = (rbuf *)g_dg_alloc.calloc_fn(1, sizeof(rbuf) + (capacity * elem_size));
    if (ptr != NULL) {
        ptr->capacity = capacity;
        ptr->elem_size = elem_size;
        ptr->head = 0;
        ptr->tail = 0;
        ptr->count = 0;
    }

    return ptr;
}

/**
 * @brief Reset read/write indices and element count to zero in O(1) time.
 *
 * @param r Target circular buffer (NULL-safe).
 */
void rbuf_clear(rbuf *r)
{
    if (r == NULL) {
        return;
    }

    r->head = 0;
    r->tail = 0;
    r->count = 0;
}

/**
 * @brief Free the circular buffer and its contiguous backing storage.
 *
 * @param r Target circular buffer (NULL-safe).
 */
void rbuf_kill(rbuf *r)
{
    if (r != NULL) {
        g_dg_alloc.free_fn(r);
    }
}

/****************************************************************************
 * insertion and extraction
 ****************************************************************************/

/**
 * @brief Push a copy of @p elem onto the back of the buffer in strict FIFO mode.
 *
 * @param r    Target circular buffer.
 * @param elem Pointer to the element bytes to copy into the buffer.
 * @return 0 on success, or -1 if @p r is invalid, @p elem is NULL, or @p r is full.
 */
int rbuf_push(rbuf *r, const void *elem)
{
    unsigned char *dst;

    if (!rbuf_is_valid(r) || elem == NULL || r->count == r->capacity) {
        return -1;
    }

    dst = RBUF_BUFFER(r) + (r->head * r->elem_size);
    memmove(dst, elem, r->elem_size);

    r->head++;
    if (r->head == r->capacity) {
        r->head = 0;
    }
    r->count++;

    return 0;
}

/**
 * @brief Push a copy of @p elem onto the back of the buffer, overwriting the
 *        oldest element if full (rolling-window mode).
 *
 * @param r    Target circular buffer.
 * @param elem Pointer to the element bytes to copy into the buffer.
 * @return 0 if inserted into a free slot, 1 if the oldest element was
 *         overwritten, or -1 on invalid arguments.
 */
int rbuf_push_overwrite(rbuf *r, const void *elem)
{
    unsigned char *dst;
    int overwritten;

    if (!rbuf_is_valid(r) || elem == NULL) {
        return -1;
    }

    dst = RBUF_BUFFER(r) + (r->head * r->elem_size);
    memmove(dst, elem, r->elem_size);

    r->head++;
    if (r->head == r->capacity) {
        r->head = 0;
    }

    if (r->count == r->capacity) {
        r->tail++;
        if (r->tail == r->capacity) {
            r->tail = 0;
        }
        overwritten = 1;
    } else {
        r->count++;
        overwritten = 0;
    }

    return overwritten;
}

/**
 * @brief Remove the oldest element from the front of the buffer and optionally
 *        copy its bytes into @p out_elem.
 *
 * @param r        Target circular buffer.
 * @param out_elem Destination buffer of at least @c r->elem_size bytes, or NULL.
 * @return 0 on success, or -1 if @p r is invalid or empty.
 */
int rbuf_pop(rbuf *r, void *out_elem)
{
    unsigned char *src;

    if (!rbuf_is_valid(r) || r->count == 0) {
        return -1;
    }

    if (out_elem != NULL) {
        src = RBUF_BUFFER(r) + (r->tail * r->elem_size);
        memmove(out_elem, src, r->elem_size);
    }

    r->tail++;
    if (r->tail == r->capacity) {
        r->tail = 0;
    }
    r->count--;

    return 0;
}

/****************************************************************************
 * zero-copy inspection (0 = oldest, count - 1 = newest)
 ****************************************************************************/

/**
 * @brief Return a direct pointer to the oldest element without removing it.
 *
 * @param r Target circular buffer.
 * @return Pointer to the oldest element in backing storage, or NULL if empty.
 */
void *rbuf_peek(const rbuf *r)
{
    if (!rbuf_is_valid(r) || r->count == 0) {
        return NULL;
    }

    return RBUF_BUFFER(r) + (r->tail * r->elem_size);
}

/**
 * @brief Return a direct pointer to the element at logical offset @p index.
 *
 * @param r     Target circular buffer.
 * @param index Zero-based logical offset from the oldest element (`0 <= index < count`).
 * @return Pointer to the requested element in backing storage, or NULL if out of range.
 */
void *rbuf_at(const rbuf *r, size_t index)
{
    size_t phys;
    size_t rem;

    if (!rbuf_is_valid(r) || index >= r->count) {
        return NULL;
    }

    rem = r->capacity - r->tail;
    if (index < rem) {
        phys = r->tail + index;
    } else {
        phys = index - rem;
    }

    return RBUF_BUFFER(r) + (phys * r->elem_size);
}

/****************************************************************************
 * state queries
 ****************************************************************************/

/**
 * @brief Return the number of active elements currently stored in the buffer.
 *
 * @param r Target circular buffer.
 * @return Active element count (0 if @p r is NULL).
 */
size_t rbuf_size(const rbuf *r)
{
    return (r != NULL) ? r->count : 0;
}

/**
 * @brief Return the maximum element capacity of the buffer.
 *
 * @param r Target circular buffer.
 * @return Maximum element count (0 if @p r is NULL).
 */
size_t rbuf_capacity(const rbuf *r)
{
    return (r != NULL) ? r->capacity : 0;
}

/**
 * @brief Test whether the circular buffer contains zero elements.
 *
 * @param r Target circular buffer.
 * @return 1 if @p r is NULL or empty, 0 otherwise.
 */
int rbuf_is_empty(const rbuf *r)
{
    return (r == NULL || r->count == 0) ? 1 : 0;
}

/**
 * @brief Test whether the circular buffer has reached its maximum capacity.
 *
 * @param r Target circular buffer.
 * @return 1 if @p r is non-NULL and full (`count == capacity`), 0 otherwise.
 */
int rbuf_is_full(const rbuf *r)
{
    return (r != NULL && r->capacity > 0 && r->count == r->capacity) ? 1 : 0;
}