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
 * intrusive binary heap (priority queue) header file
 ******************************************************************************/

/**
 * @file heap.h
 * @brief Array-backed intrusive binary heap (priority queue) container.
 */

#ifndef HEAP_H
#define HEAP_H

#include "libdglib.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/**
 * @brief Sentinel index indicating that a @c heap_node is not currently stored
 *        inside any @c heap instance.
 */
#define HEAP_INVALID_INDEX ((size_t)-1)

/**
 * @struct heap_node
 * @brief Intrusive binary heap node header preceding caller payload bytes.
 *
 * Allocated together with user payload storage via heap_newnode() and
 * converted to/from user-space pointers using @ref HEAP_USERSPACE and
 * @ref HEAP_HEADER. Includes fundamental alignment padding so user payloads
 * following the header are properly aligned on both 32-bit and 64-bit targets.
 */
typedef struct heap_node {
    size_t index; /**< Zero-based slot index in @c heap::items, or @ref HEAP_INVALID_INDEX */
    union {
        void *ptr_val;          /**< Pointer alignment member */
        long long_val;          /**< Long integer alignment member */
        double double_val;      /**< Floating-point alignment member */
        void (*fn_val)(void);   /**< Function pointer alignment member */
    } align_pad;                /**< Fundamental alignment padding for user payload */
} heap_node;

/**
 * @brief Priority comparator callback ordering two user-space heap elements.
 *
 * @param a        Pointer to the first user-space element (`HEAP_USERSPACE`).
 * @param b        Pointer to the second user-space element (`HEAP_USERSPACE`).
 * @param user_ctx Opaque caller context pointer (@c h->user_ctx).
 * @return Negative if @p a has higher priority than @p b (should sit closer to
 *         the root), 0 if equal, or positive if @p a has lower priority than @p b.
 */
typedef int (*heap_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Element destructor callback invoked by heap_clear() and heap_kill().
 *
 * @param ptr      User-space element pointer (`HEAP_USERSPACE`).
 * @param user_ctx Opaque caller context pointer passed to heap_clear() / heap_kill().
 */
typedef void (*heap_free)(void *ptr, void *user_ctx);

/**
 * @brief Formatting callback used by heap_dump() and heap_dumptofile().
 *
 * @param fp       Destination output stream.
 * @param data     User-space element pointer (`HEAP_USERSPACE`).
 * @param user_ctx Opaque caller context pointer passed to heap_dump() / heap_dumptofile().
 */
typedef void (*heap_print_fn)(FILE *fp, const void *data, void *user_ctx);

/**
 * @struct heap
 * @brief Array-backed intrusive binary heap (priority queue) container.
 */
typedef struct heap {
    heap_node **items;  /**< Dynamic array of pointers to intrusive node headers */
    size_t capacity;    /**< Allocated slot capacity of @c items */
    size_t size;        /**< Current number of active elements in the heap */
    heap_cmp cmp;       /**< Element priority comparator callback */
    void *user_ctx;     /**< Opaque caller context pointer forwarded to callbacks */
} heap;

/** @name Intrusive Node Header / User-Space Pointer Macros
 *  @{
 */

/**
 * @brief Convert a @c heap_node header pointer to its user-space payload pointer.
 * @param n Pointer to @c heap_node (NULL-safe).
 * @return User-space payload pointer, or NULL if @p n is NULL.
 */
#define HEAP_USERSPACE(n) ((n) != NULL ? (void *)((heap_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space payload pointer back to its @c heap_node header.
 * @param n User-space payload pointer (NULL-safe).
 * @return Pointer to @c heap_node header, or NULL if @p n is NULL.
 */
#define HEAP_HEADER(n)    ((n) != NULL ? ((heap_node *)(n) - 1) : NULL)

/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/*
 * heap creation, clearance, destruction
 */

/**
 * @brief Allocate and initialize a new intrusive binary heap.
 * @param initial_capacity Initial slot capacity (values below internal minimum
 *                         are clamped upward to 16).
 * @param cmp              Priority comparator callback (must not be NULL).
 * @return Newly allocated @c heap instance, or NULL if @p cmp is NULL,
 *         @p initial_capacity overflows, or memory allocation fails.
 */
heap EXPORT *heap_init(size_t initial_capacity, heap_cmp cmp);

/**
 * @brief Remove and destroy all elements in @p h, leaving the container reusable.
 * @param h        Target binary heap (NULL-safe).
 * @param freenode Optional element destructor callback receiving user-space
 *                 pointers; if NULL, underlying node blocks are freed directly.
 * @param user_ctx Opaque caller context pointer forwarded to @p freenode (may be NULL).
 */
void EXPORT heap_clear(heap *h, heap_free freenode, void *user_ctx);

/**
 * @brief Destroy all elements in @p h and free the @c heap container itself.
 * @param h        Target binary heap (NULL-safe).
 * @param freenode Optional element destructor callback (see heap_clear()).
 * @param user_ctx Opaque caller context pointer forwarded to @p freenode (may be NULL).
 */
void EXPORT heap_kill(heap *h, heap_free freenode, void *user_ctx);

/*
 * node creation or destruction (single calloc per node + payload)
 */

/**
 * @brief Allocate a zero-initialized @c heap_node header plus @p size payload bytes.
 * @param size Payload size in bytes following the @c heap_node header.
 * @return User-space payload pointer (`HEAP_USERSPACE`), or NULL on size
 *         overflow or memory allocation failure.
 */
void EXPORT *heap_newnode(size_t size);

/**
 * @brief Free a node block previously allocated with heap_newnode().
 * @param ptr User-space payload pointer (NULL-safe).
 */
void EXPORT heap_freenode(void *ptr);

/**
 * @brief Two-argument destructor adapter forwarding to heap_freenode().
 *
 * Compatible with ::heap_free callbacks passed to heap_clear() / heap_kill().
 *
 * @param ptr      User-space payload pointer returned by heap_newnode() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT heap_freenode_cb(void *ptr, void *user_ctx);

/*
 * priority queue operations
 */

/**
 * @brief Insert a node allocated via heap_newnode() into @p h in O(log n) time.
 * @param h    Target binary heap.
 * @param data Unattached user-space payload pointer (`node->index == HEAP_INVALID_INDEX`).
 * @return @p data on success, or NULL if @p h or @p data is invalid, @p data is
 *         already in a heap, or internal array growth fails.
 */
void EXPORT *heap_push(heap *h, void *data);

/**
 * @brief Remove and return the highest-priority (root) element from @p h in O(log n) time.
 * @param h Target binary heap.
 * @return Highest-priority user-space payload pointer (caller assumes ownership
 *         and must free via heap_freenode()), or NULL if @p h is NULL or empty.
 */
void EXPORT *heap_pop(heap *h);

/**
 * @brief Inspect the highest-priority (root) element without removing it in O(1) time.
 * @param h Source binary heap.
 * @return Highest-priority user-space payload pointer, or NULL if @p h is NULL or empty.
 */
void EXPORT *heap_peek(const heap *h);

/**
 * @brief Restore heap ordering after modifying @p data's priority key in-place in O(log n) time.
 * @param h    Target binary heap.
 * @param data User-space payload pointer currently stored in @p h.
 * @return @p data on success, or NULL if @p h is invalid or @p data is not in @p h.
 */
void EXPORT *heap_update(heap *h, void *data);

/**
 * @brief Unlink an arbitrary known element directly from @p h in O(log n) time.
 * @param h    Target binary heap.
 * @param data User-space payload pointer currently stored in @p h.
 * @return Detached @p data pointer (caller assumes ownership and must free via
 *         heap_freenode()), or NULL if @p h is invalid or @p data is not in @p h.
 */
void EXPORT *heap_remove(heap *h, void *data);

/*
 * state queries, walkers, and debug dump
 */

/**
 * @brief Return the number of elements currently stored in @p h.
 * @param h Source binary heap.
 * @return Active element count (0 if @p h is NULL or empty).
 */
size_t EXPORT heap_size(const heap *h);

/**
 * @brief Return the currently allocated slot capacity of @p h.
 * @param h Source binary heap.
 * @return Allocated capacity in slots (0 if @p h is NULL).
 */
size_t EXPORT heap_capacity(const heap *h);

/**
 * @brief Check whether @p h is NULL or contains zero elements.
 * @param h Source binary heap.
 * @return 1 if @p h is NULL or empty, 0 otherwise.
 */
int EXPORT heap_is_empty(const heap *h);

/**
 * @brief Return the element at internal heap-array index @p index in O(1) time.
 * @param h     Source binary heap.
 * @param index Zero-based internal array index (`0 <= index < heap_size(h)`).
 * @return User-space payload pointer at @p index, or NULL if out of bounds.
 */
void EXPORT *heap_at(const heap *h, size_t index);

/**
 * @brief Return the first element in internal heap-array order (the root).
 * @param h Source binary heap.
 * @return First user-space payload pointer, or NULL if @p h is NULL or empty.
 */
void EXPORT *heap_first(const heap *h);

/**
 * @brief Advance to the next element in internal heap-array order after @p prev.
 * @param h    Source binary heap.
 * @param prev Current user-space payload pointer stored in @p h.
 * @return Next user-space payload pointer in array order, or NULL at the end
 *         or if @p prev does not belong to @p h.
 */
void EXPORT *heap_next(const heap *h, const void *prev);

/**
 * @brief Render an ASCII directory-style tree diagram of @p h to @p fp.
 * @param h        Source binary heap.
 * @param fp       Destination output stream.
 * @param print_fn Optional element formatting callback (prints pointer address if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 */
void EXPORT heap_dump(const heap *h, FILE *fp, heap_print_fn print_fn, void *user_ctx);

/**
 * @brief Write an ASCII directory-style tree diagram of @p h to a file path.
 *
 * Uses @p filename when non-NULL; otherwise falls back to @p wfilename on Windows.
 *
 * @param h         Source binary heap.
 * @param filename  Narrow file path, or NULL to use @p wfilename.
 * @param wfilename Wide file path (Windows `_wfopen`), or NULL.
 * @param print_fn  Optional element formatting callback.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 * @return 0 on success, 1 on invalid arguments, or 2 on file open/write/close error.
 */
int EXPORT heap_dumptofile(const heap *h, const char *filename, const wchar_t *wfilename,
                           heap_print_fn print_fn, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_heap.c
 * Beginner sample demonstrating the intrusive binary min-heap (priority
 */
#endif /* HEAP_H */