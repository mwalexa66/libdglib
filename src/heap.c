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
 * intrusive binary heap (priority queue) implementation
 *****************************************************************************/

#include "libdglib.h"
#include "heap.h"
#include <stdlib.h>

#define HEAP_MIN_CAPACITY 16
#define HEAP_MAX_DEPTH    128

/****************************************************************************
 * internal sift and resize helpers
 ****************************************************************************/
static void heap_sift_up(heap *h, size_t idx)
{
    heap_node *node;
    size_t parent;

    node = h->items[idx];
    while (idx > 0) {
        parent = (idx - 1) >> 1;
        if (h->cmp(HEAP_USERSPACE(node), HEAP_USERSPACE(h->items[parent]), h->user_ctx) < 0) {
            h->items[idx] = h->items[parent];
            h->items[idx]->index = idx;
            idx = parent;
        } else {
            break;
        }
    }

    h->items[idx] = node;
    node->index = idx;
}

static void heap_sift_down(heap *h, size_t idx)
{
    heap_node *node;
    size_t left;
    size_t right;
    size_t best;

    node = h->items[idx];
    for (;;) {
        left = (idx << 1) + 1;
        if (left >= h->size) {
            break;
        }

        best = left;
        right = left + 1;
        if (right < h->size &&
            h->cmp(HEAP_USERSPACE(h->items[right]),
                   HEAP_USERSPACE(h->items[left]), h->user_ctx) < 0) {
            best = right;
        }

        if (h->cmp(HEAP_USERSPACE(h->items[best]), HEAP_USERSPACE(node), h->user_ctx) < 0) {
            h->items[idx] = h->items[best];
            h->items[idx]->index = idx;
            idx = best;
        } else {
            break;
        }
    }

    h->items[idx] = node;
    node->index = idx;
}

static int heap_resize(heap *h, size_t new_capacity)
{
    heap_node **new_items;

    if (new_capacity == 0 || new_capacity > ((size_t)-1) / sizeof(heap_node *)) {
        return -1;
    }

    new_items = (heap_node **)g_dg_alloc.realloc_fn(h->items, new_capacity * sizeof(heap_node *));
    if (new_items == NULL) {
        return -1;
    }

    h->items = new_items;
    h->capacity = new_capacity;
    return 0;
}

static void heap_maybe_shrink(heap *h)
{
    size_t new_cap;

    if (h->capacity > HEAP_MIN_CAPACITY && h->size <= (h->capacity >> 2)) {
        new_cap = h->capacity >> 1;
        if (new_cap < HEAP_MIN_CAPACITY) {
            new_cap = HEAP_MIN_CAPACITY;
        }
        if (new_cap < h->capacity) {
            /* ignore realloc failure on shrink; existing buffer stays valid */
            (void)heap_resize(h, new_cap);
        }
    }
}

/****************************************************************************
 * heap creation, clearance, destruction
 ****************************************************************************/

/**
 * @brief Allocate and initialize a new intrusive binary heap.
 *
 * @param initial_capacity Initial slot capacity (clamped upward to HEAP_MIN_CAPACITY).
 * @param cmp              Priority comparator callback (must not be NULL).
 * @return Newly allocated @c heap instance, or NULL on invalid comparator or OOM.
 */
heap *heap_init(size_t initial_capacity, heap_cmp cmp)
{
    heap *h;
    size_t cap;

    if (cmp == NULL) {
        return NULL;
    }

    cap = (initial_capacity < HEAP_MIN_CAPACITY) ? HEAP_MIN_CAPACITY : initial_capacity;
    if (cap > ((size_t)-1) / sizeof(heap_node *)) {
        return NULL;
    }

    h = (heap *)g_dg_alloc.calloc_fn(1, sizeof(heap));
    if (h == NULL) {
        return NULL;
    }

    h->items = (heap_node **)g_dg_alloc.calloc_fn(cap, sizeof(heap_node *));
    if (h->items == NULL) {
        g_dg_alloc.free_fn(h);
        return NULL;
    }

    h->capacity = cap;
    h->size = 0;
    h->cmp = cmp;

    return h;
}

/**
 * @brief Remove and destroy all elements in @p h, leaving the container reusable.
 *
 * @param h        Target binary heap (NULL-safe).
 * @param freenode Optional element destructor callback receiving user-space pointers.
 * @param user_ctx Opaque caller context pointer forwarded to @p freenode.
 */
void heap_clear(heap *h, heap_free freenode, void *user_ctx)
{
    size_t i;
    heap_node *node;

    if (h == NULL) {
        return;
    }

    if (h->items != NULL) {
        for (i = 0; i < h->size; i++) {
            node = h->items[i];
            h->items[i] = NULL;
            if (node != NULL) {
                node->index = HEAP_INVALID_INDEX;
                if (freenode != NULL) {
                    freenode(HEAP_USERSPACE(node), user_ctx);
                } else {
                    g_dg_alloc.free_fn(node);
                }
            }
        }
    }

    h->size = 0;
}

/**
 * @brief Destroy all elements in @p h and free the @c heap container itself.
 *
 * @param h        Target binary heap (NULL-safe).
 * @param freenode Optional element destructor callback (see heap_clear()).
 * @param user_ctx Opaque caller context pointer forwarded to heap_clear().
 */
void heap_kill(heap *h, heap_free freenode, void *user_ctx)
{
    if (h != NULL) {
        heap_clear(h, freenode, user_ctx);
        g_dg_alloc.free_fn(h->items);
        h->items = NULL;
        h->capacity = 0;
        h->cmp = NULL;
        g_dg_alloc.free_fn(h);
    }
}

/****************************************************************************
 * node creation or destruction (single calloc per node + payload)
 ****************************************************************************/

/**
 * @brief Allocate a zero-initialized @c heap_node header plus @p size payload bytes.
 *
 * @param size Payload size in bytes following the @c heap_node header.
 * @return User-space payload pointer (`HEAP_USERSPACE`), or NULL on overflow or OOM.
 */
void *heap_newnode(size_t size)
{
    heap_node *node;

    if (size > ((size_t)-1) - sizeof(heap_node)) {
        return NULL;
    }

    node = (heap_node *)g_dg_alloc.calloc_fn(1, sizeof(heap_node) + size);
    if (node != NULL) {
        node->index = HEAP_INVALID_INDEX;
    }
    return HEAP_USERSPACE(node);
}

/**
 * @brief Free a node block previously allocated with heap_newnode().
 *
 * @param ptr User-space payload pointer (NULL-safe).
 */
void heap_freenode(void *ptr)
{
    heap_node *node;

    node = HEAP_HEADER(ptr);
    if (node != NULL) {
        node->index = HEAP_INVALID_INDEX;
        g_dg_alloc.free_fn(node);
    }
}

void heap_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    heap_freenode(ptr);
}

/****************************************************************************
 * priority queue operations
 ****************************************************************************/

/**
 * @brief Insert a node allocated via heap_newnode() into @p h in O(log n) time.
 *
 * @param h    Target binary heap.
 * @param data Unattached user-space payload pointer (`node->index == HEAP_INVALID_INDEX`).
 * @return @p data on success, or NULL on invalid arguments, duplicate node, or OOM.
 */
void *heap_push(heap *h, void *data)
{
    heap_node *node;
    size_t new_cap;

    node = HEAP_HEADER(data);
    if (h == NULL || h->cmp == NULL || node == NULL || node->index != HEAP_INVALID_INDEX) {
        return NULL;
    }

    if (h->size >= h->capacity) {
        if (h->capacity > ((size_t)-1) >> 1) {
            return NULL;
        }
        new_cap = (h->capacity == 0) ? HEAP_MIN_CAPACITY : (h->capacity << 1);
        if (new_cap <= h->capacity || heap_resize(h, new_cap) != 0) {
            return NULL;
        }
    }

    h->items[h->size] = node;
    node->index = h->size;
    h->size++;

    heap_sift_up(h, h->size - 1);
    return data;
}

/**
 * @brief Remove and return the highest-priority (root) element from @p h in O(log n) time.
 *
 * @param h Target binary heap.
 * @return Highest-priority user-space payload pointer, or NULL if @p h is NULL or empty.
 */
void *heap_pop(heap *h)
{
    heap_node *top;
    heap_node *last;

    if (h == NULL || h->items == NULL || h->size == 0) {
        return NULL;
    }

    top = h->items[0];
    top->index = HEAP_INVALID_INDEX;
    h->size--;

    if (h->size > 0) {
        last = h->items[h->size];
        h->items[h->size] = NULL;
        h->items[0] = last;
        last->index = 0;
        heap_sift_down(h, 0);
    } else {
        h->items[0] = NULL;
    }

    heap_maybe_shrink(h);
    return HEAP_USERSPACE(top);
}

/**
 * @brief Inspect the highest-priority (root) element without removing it in O(1) time.
 *
 * @param h Source binary heap.
 * @return Highest-priority user-space payload pointer, or NULL if @p h is NULL or empty.
 */
void *heap_peek(const heap *h)
{
    if (h == NULL || h->items == NULL || h->size == 0) {
        return NULL;
    }
    return HEAP_USERSPACE(h->items[0]);
}

/**
 * @brief Restore heap ordering after modifying @p data's priority key in-place in O(log n) time.
 *
 * @param h    Target binary heap.
 * @param data User-space payload pointer currently stored in @p h.
 * @return @p data on success, or NULL if @p h is invalid or @p data is not in @p h.
 */
void *heap_update(heap *h, void *data)
{
    heap_node *node;
    size_t idx;
    size_t parent;

    node = HEAP_HEADER(data);
    if (h == NULL || h->cmp == NULL || h->items == NULL || node == NULL) {
        return NULL;
    }

    idx = node->index;
    if (idx >= h->size || h->items[idx] != node) {
        return NULL;
    }

    if (idx > 0) {
        parent = (idx - 1) >> 1;
        if (h->cmp(data, HEAP_USERSPACE(h->items[parent]), h->user_ctx) < 0) {
            heap_sift_up(h, idx);
            return data;
        }
    }

    heap_sift_down(h, idx);
    return data;
}

/**
 * @brief Unlink an arbitrary known element directly from @p h in O(log n) time.
 *
 * @param h    Target binary heap.
 * @param data User-space payload pointer currently stored in @p h.
 * @return Detached @p data pointer, or NULL if @p h is invalid or @p data is not in @p h.
 */
void *heap_remove(heap *h, void *data)
{
    heap_node *node;
    heap_node *last;
    size_t idx;
    size_t parent;

    node = HEAP_HEADER(data);
    if (h == NULL || h->cmp == NULL || h->items == NULL || node == NULL) {
        return NULL;
    }

    idx = node->index;
    if (idx >= h->size || h->items[idx] != node) {
        return NULL;
    }

    node->index = HEAP_INVALID_INDEX;
    h->size--;

    if (idx == h->size) {
        h->items[idx] = NULL;
    } else {
        last = h->items[h->size];
        h->items[h->size] = NULL;
        h->items[idx] = last;
        last->index = idx;

        if (idx > 0) {
            parent = (idx - 1) >> 1;
            if (h->cmp(HEAP_USERSPACE(last), HEAP_USERSPACE(h->items[parent]), h->user_ctx) < 0) {
                heap_sift_up(h, idx);
                heap_maybe_shrink(h);
                return data;
            }
        }
        heap_sift_down(h, idx);
    }

    heap_maybe_shrink(h);
    return data;
}

/****************************************************************************
 * state queries and array-order walkers
 ****************************************************************************/

/**
 * @brief Return the number of elements currently stored in @p h.
 *
 * @param h Source binary heap.
 * @return Active element count (0 if @p h is NULL or empty).
 */
size_t heap_size(const heap *h)
{
    return (h != NULL) ? h->size : 0;
}

/**
 * @brief Return the currently allocated slot capacity of @p h.
 *
 * @param h Source binary heap.
 * @return Allocated capacity in slots (0 if @p h is NULL).
 */
size_t heap_capacity(const heap *h)
{
    return (h != NULL) ? h->capacity : 0;
}

/**
 * @brief Check whether @p h is NULL or contains zero elements.
 *
 * @param h Source binary heap.
 * @return 1 if @p h is NULL or empty, 0 otherwise.
 */
int heap_is_empty(const heap *h)
{
    return (h == NULL || h->size == 0) ? 1 : 0;
}

/**
 * @brief Return the element at internal heap-array index @p index in O(1) time.
 *
 * @param h     Source binary heap.
 * @param index Zero-based internal array index.
 * @return User-space payload pointer at @p index, or NULL if out of bounds.
 */
void *heap_at(const heap *h, size_t index)
{
    if (h == NULL || h->items == NULL || index >= h->size) {
        return NULL;
    }
    return HEAP_USERSPACE(h->items[index]);
}

/**
 * @brief Return the first element in internal heap-array order (the root).
 *
 * @param h Source binary heap.
 * @return First user-space payload pointer, or NULL if @p h is NULL or empty.
 */
void *heap_first(const heap *h)
{
    return heap_at(h, 0);
}

/**
 * @brief Advance to the next element in internal heap-array order after @p prev.
 *
 * @param h    Source binary heap.
 * @param prev Current user-space payload pointer stored in @p h.
 * @return Next user-space payload pointer in array order, or NULL at the end.
 */
void *heap_next(const heap *h, const void *prev)
{
    const heap_node *node;

    node = HEAP_HEADER(prev);
    if (h == NULL || h->items == NULL || node == NULL || node->index >= h->size) {
        return NULL;
    }
    if (h->items[node->index] != node || node->index + 1 >= h->size) {
        return NULL;
    }
    return HEAP_USERSPACE(h->items[node->index + 1]);
}

/****************************************************************************
 * recursive helper for ASCII directory-style heap dump
 ****************************************************************************/
static void heap_dump_node(const heap *h, size_t idx, FILE *fp,
                           heap_print_fn print_fn, void *user_ctx,
                           unsigned char *branches,
                           size_t depth, int is_last, char side)
{
    size_t i;
    size_t left;
    size_t right;

    if (idx >= h->size) {
        return;
    }

    for (i = 0; i < depth; i++) {
        if (branches[i]) {
            fprintf(fp, "|   ");
        } else {
            fprintf(fp, "    ");
        }
    }

    if (depth > 0) {
        fprintf(fp, "+-- %c: ", side);
    } else {
        fprintf(fp, "ROOT ");
    }

    if (print_fn != NULL) {
        print_fn(fp, HEAP_USERSPACE(h->items[idx]), user_ctx);
    } else {
        fprintf(fp, "%p", HEAP_USERSPACE(h->items[idx]));
    }
    fprintf(fp, "\n");

    if (depth + 1 >= HEAP_MAX_DEPTH) {
        return;
    }

    if (depth > 0) {
        branches[depth] = (unsigned char)(!is_last);
    }

    left = (idx << 1) + 1;
    right = left + 1;

    if (right < h->size) {
        heap_dump_node(h, right, fp, print_fn, user_ctx, branches, depth + 1, 0, 'R');
        heap_dump_node(h, left,  fp, print_fn, user_ctx, branches, depth + 1, 1, 'L');
    } else if (left < h->size) {
        heap_dump_node(h, left,  fp, print_fn, user_ctx, branches, depth + 1, 1, 'L');
    }
}

/****************************************************************************
 * dump the heap to fp like a directory tree using ASCII +-| characters
 ****************************************************************************/

/**
 * @brief Render an ASCII directory-style tree diagram of @p h to @p fp.
 *
 * @param h        Source binary heap.
 * @param fp       Destination output stream.
 * @param print_fn Optional element formatting callback (prints pointer address if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn.
 */
void heap_dump(const heap *h, FILE *fp, heap_print_fn print_fn, void *user_ctx)
{
    unsigned char branches[HEAP_MAX_DEPTH];
    size_t i;

    if (h == NULL || fp == NULL) {
        return;
    }

    if (h->size == 0 || h->items == NULL) {
        fprintf(fp, "(empty heap)\n");
        return;
    }

    for (i = 0; i < HEAP_MAX_DEPTH; i++) {
        branches[i] = 0;
    }

    heap_dump_node(h, 0, fp, print_fn, user_ctx, branches, 0, 1, ' ');
}

/**
 * @brief Write an ASCII directory-style tree diagram of @p h to a file path.
 *
 * Uses @p filename when non-NULL; otherwise falls back to @p wfilename on Windows.
 *
 * @param h         Source binary heap.
 * @param filename  Narrow file path, or NULL to use @p wfilename.
 * @param wfilename Wide file path (Windows `_wfopen`), or NULL.
 * @param print_fn  Optional element formatting callback.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_fn.
 * @return 0 on success, 1 on invalid arguments, or 2 on file open/write/close error.
 */
int heap_dumptofile(const heap *h, const char *filename, const wchar_t *wfilename,
                    heap_print_fn print_fn, void *user_ctx)
{
    FILE *fp;
    int rc;

    if (h == NULL || (filename == NULL && wfilename == NULL)) {
        return 1;
    }

    fp = NULL;
    if (filename != NULL) {
        fp = fopen(filename, "wt");
    }
#if defined(_WIN32)
    else if (wfilename != NULL) {
        fp = _wfopen(wfilename, L"wt");
    }
#else
    (void)wfilename;
#endif

    if (fp == NULL) {
        return 2;
    }

    heap_dump(h, fp, print_fn, user_ctx);
    rc = ferror(fp) ? 2 : 0;

    if (fclose(fp) != 0) {
        rc = 2;
    }

    return rc;
}