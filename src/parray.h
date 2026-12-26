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
 * @file parray.h
 * @brief Generic auto-growable and auto-shrinkable array of pointers.
 *
 * Supports both standard heap allocation (malloc/realloc/free) and a
 * switchable tiered slab memory pool, unsorted mode, and Delphi TStringList
 * style sorted mode with duplicate rejection.
 * Strictly compliant with ANSI C (C89/C90).
 */

#ifndef PARRAY_H
#define PARRAY_H

#include "libdglib.h"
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
#define PARRAY_OK         0   /**< Operation completed successfully */
#define PARRAY_ERR       -1   /**< Invalid argument, state, or allocation failure */
#define PARRAY_EDUP      -2   /**< Duplicate element rejected in sorted mode */
#define PARRAY_ESORTED   -3   /**< Operation disallowed while array is sorted */
/** @} */

/**
 * @enum parray_dupes
 * @brief Duplicate-handling policy when the array is in sorted mode.
 */
typedef enum parray_dupes {
    PARRAY_DUP_ACCEPT = 0, /**< Allow duplicate elements (unsorted default) */
    PARRAY_DUP_IGNORE = 1, /**< Silently reject duplicates (sorted default) */
    PARRAY_DUP_ERROR  = 2  /**< Reject duplicates with PARRAY_EDUP */
} parray_dupes;

/**
 * @brief Element comparison callback signature.
 *
 * @param a        Pointer to the first element.
 * @param b        Pointer to the second element.
 * @param user_ctx Opaque caller context pointer from @c parray::user_ctx.
 * @return Negative if a < b, zero if a == b, positive if a > b.
 */
typedef int (*parray_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Element destructor callback used by parray_clear() and parray_kill().
 *
 * @param item     Pointer stored in the array slot being cleared.
 * @param user_ctx Opaque caller context pointer passed to parray_clear() / parray_kill().
 */
typedef void (*parray_free_fn)(void *item, void *user_ctx);

/**
 * @brief Element visitor callback used by parray_foreach().
 *
 * @param index    Zero-based index of the current element.
 * @param item     Pointer stored at @p index.
 * @param user_ctx Opaque caller context pointer.
 * @return Zero to continue iteration, or non-zero to stop early.
 */
typedef int (*parray_visit_fn)(size_t index, void *item, void *user_ctx);

/**
 * @struct parray
 * @brief Dynamic pointer array container.
 */
typedef struct parray {
    void **items;           /**< Backing contiguous array of element pointers */
    size_t count;           /**< Number of active pointers currently stored */
    size_t capacity;        /**< Current allocated slot capacity */
    parray_cmp cmp;         /**< Comparator for sorting, searching, and dedupe */
    parray_dupes dupes;     /**< Duplicate handling mode */
    int sorted;             /**< Non-zero when sorted invariant is enforced */
    int auto_shrink;        /**< Non-zero when automatic shrinking is active */
    int pool_mode;          /**< Non-zero when memory pool allocation is requested */
    int hdr_pooled;         /**< Non-zero if this struct came from the header pool */
    int buf_pooled;         /**< Non-zero if @c items currently resides in a pool slab */
    void *user_ctx;         /**< Opaque caller context pointer forwarded to cmp and free callbacks */
} parray;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Create a new pointer array backed by standard malloc/realloc/free.
 *
 * Intended for standard usage where an application maintains only a few
 * dynamic arrays at once.
 *
 * @param cmp   Optional comparator callback (required if sorted mode is used).
 * @param dupes Initial duplicate policy.
 * @return Pointer to the initialized array, or NULL on allocation failure.
 */
parray EXPORT *parray_init(parray_cmp cmp, parray_dupes dupes);

/**
 * @brief Create a new pointer array backed by the internal tiered slab memory pool.
 *
 * Useful when an application must allocate, grow, shrink, and destroy many
 * short-lived dynamic arrays without heap fragmentation.
 *
 * @param cmp   Optional comparator callback (required if sorted mode is used).
 * @param dupes Initial duplicate policy.
 * @return Pointer to the initialized pooled array, or NULL on allocation failure.
 */
parray EXPORT *parray_init_pooled(parray_cmp cmp, parray_dupes dupes);

/**
 * @brief Switch an existing array between standard heap allocation and the memory pool.
 *
 * Migrates the existing backing pointer buffer seamlessly between heap memory
 * and the slab pool while preserving all stored pointers and flags.
 *
 * @param arr      Target pointer array.
 * @param use_pool Non-zero to enable memory pool backing, zero for standard heap.
 * @return PARRAY_OK on success, or PARRAY_ERR on invalid input or allocation failure.
 */
int EXPORT parray_use_pool(parray *arr, int use_pool);

/**
 * @brief Query whether the array is currently configured to use the memory pool.
 *
 * @param arr Target pointer array.
 * @return 1 if memory pool mode is enabled, 0 otherwise.
 */
int EXPORT parray_is_pooled(const parray *arr);

/**
 * @brief Release all internal memory pool slabs allocated for pooled arrays.
 *
 * Should only be called after all pooled @c parray instances have been destroyed
 * via parray_kill().
 */
void EXPORT parray_pool_shutdown(void);

/**
 * @brief Remove all elements from the array and shrink capacity back to minimum.
 *
 * Leaves the container empty and ready for reuse.
 *
 * @param arr      Target pointer array.
 * @param free_fn  Optional destructor invoked on each stored pointer before removal.
 * @param user_ctx Opaque caller context pointer forwarded to @p free_fn (may be NULL).
 */
void EXPORT parray_clear(parray *arr, parray_free_fn free_fn, void *user_ctx);

/**
 * @brief Clear all elements and destroy the pointer array container.
 *
 * @param arr      Target pointer array (NULL-safe).
 * @param free_fn  Optional destructor invoked on each stored pointer before freeing.
 * @param user_ctx Opaque caller context pointer forwarded to @p free_fn (may be NULL).
 */
void EXPORT parray_kill(parray *arr, parray_free_fn free_fn, void *user_ctx);

/**
 * @brief Enable or disable sorted mode (Delphi TStringList Sorted behavior).
 *
 * When enabling sorted mode, @p arr->cmp must be non-NULL. Existing elements
 * are immediately sorted via the integrated QuickSort and deduplicated if
 * duplicate rejection is active. If @p dupes was PARRAY_DUP_ACCEPT, it
 * switches to PARRAY_DUP_IGNORE automatically.
 *
 * @param arr    Target pointer array.
 * @param sorted Non-zero to enable sorted mode, zero to disable.
 * @return PARRAY_OK on success, or PARRAY_ERR if @p arr is NULL or lacks a comparator.
 */
int EXPORT parray_set_sorted(parray *arr, int sorted);

/**
 * @brief Query whether sorted mode is currently active.
 *
 * @param arr Target pointer array.
 * @return 1 if sorted mode is enabled, 0 otherwise.
 */
int EXPORT parray_is_sorted(const parray *arr);

/**
 * @brief Set the duplicate-handling policy.
 *
 * If the array is currently sorted and @p dupes is PARRAY_DUP_IGNORE or
 * PARRAY_DUP_ERROR, existing duplicate elements are compacted immediately.
 *
 * @param arr   Target pointer array.
 * @param dupes New duplicate policy.
 * @return PARRAY_OK on success, or PARRAY_ERR if @p arr is NULL.
 */
int EXPORT parray_set_dupes(parray *arr, parray_dupes dupes);

/**
 * @brief Retrieve the active duplicate-handling policy.
 *
 * @param arr Target pointer array.
 * @return Active @c parray_dupes policy (defaults to PARRAY_DUP_ACCEPT if NULL).
 */
parray_dupes EXPORT parray_get_dupes(const parray *arr);

/**
 * @brief Set or replace the element comparison callback.
 *
 * If the array is currently sorted, it is re-sorted and deduplicated under the
 * new comparator.
 *
 * @param arr Target pointer array.
 * @param cmp New comparator callback.
 * @return PARRAY_OK on success, or PARRAY_ERR if @p arr is NULL or @p cmp is NULL while sorted.
 */
int EXPORT parray_set_cmp(parray *arr, parray_cmp cmp);

/**
 * @brief Enable or disable automatic capacity shrinking when elements are removed.
 *
 * Enabled by default. When enabled, capacity halves whenever count drops to
 * at most one quarter of capacity.
 *
 * @param arr    Target pointer array.
 * @param enable Non-zero to enable auto-shrinking, zero to disable.
 */
void EXPORT parray_set_auto_shrink(parray *arr, int enable);

/**
 * @brief Ensure the array can hold at least @p min_capacity pointers without reallocating.
 *
 * @param arr          Target pointer array.
 * @param min_capacity Minimum required slot capacity.
 * @return PARRAY_OK on success, or PARRAY_ERR on invalid input or allocation failure.
 */
int EXPORT parray_reserve(parray *arr, size_t min_capacity);

/**
 * @brief Shrink allocated capacity down to match the current element count.
 *
 * @param arr Target pointer array.
 * @return PARRAY_OK on success, or PARRAY_ERR on invalid input or allocation failure.
 */
int EXPORT parray_shrink_to_fit(parray *arr);

/**
 * @brief Return the number of elements currently stored in the array.
 *
 * @param arr Target pointer array.
 * @return Active element count (0 if @p arr is NULL).
 */
size_t EXPORT parray_count(const parray *arr);

/**
 * @brief Return the current allocated pointer slot capacity.
 *
 * @param arr Target pointer array.
 * @return Allocated slot capacity (0 if @p arr is NULL).
 */
size_t EXPORT parray_capacity(const parray *arr);

/**
 * @brief Check whether the array contains zero elements.
 *
 * @param arr Target pointer array.
 * @return 1 if empty or NULL, 0 otherwise.
 */
int EXPORT parray_is_empty(const parray *arr);

/**
 * @brief Retrieve the pointer stored at @p index.
 *
 * @param arr   Target pointer array.
 * @param index Zero-based element index.
 * @return Stored pointer, or NULL if @p arr is NULL or @p index is out of bounds.
 */
void EXPORT *parray_get(const parray *arr, size_t index);

/**
 * @brief Retrieve the first pointer in the array (index 0).
 *
 * @param arr Target pointer array.
 * @return First pointer, or NULL if @p arr is NULL or empty.
 */
void EXPORT *parray_first(const parray *arr);

/**
 * @brief Retrieve the last pointer in the array (index count - 1).
 *
 * @param arr Target pointer array.
 * @return Last pointer, or NULL if @p arr is NULL or empty.
 */
void EXPORT *parray_last(const parray *arr);

/**
 * @brief Return direct read-only access to the underlying contiguous pointer array.
 *
 * @param arr Target pointer array.
 * @return Base @c void * const * pointer, or NULL if @p arr is NULL or empty.
 */
void EXPORT * const *parray_data(const parray *arr);

/**
 * @brief Add a pointer to the array (sorted/duplicate-aware).
 *
 * In unsorted mode, appends @p item to the end of the array.
 * In sorted mode, locates the sorted position via iterative binary search:
 * if an equal item already exists and duplicate rejection is enabled, the
 * insertion is rejected, @p out_index receives the existing index (matching
 * Delphi TStringList.Add), and PARRAY_EDUP is returned so the caller retains
 * ownership of @p item.
 *
 * @param arr       Target pointer array.
 * @param item      Pointer to add.
 * @param out_index Optional output receiving the inserted or existing index.
 * @return PARRAY_OK on insertion, PARRAY_EDUP if rejected as duplicate, or PARRAY_ERR on failure.
 */
int EXPORT parray_add(parray *arr, void *item, size_t *out_index);

/**
 * @brief Insert a pointer at a specific zero-based index (unsorted mode only).
 *
 * Mirrors Delphi TStringList.Insert: disallowed when @p arr is sorted.
 *
 * @param arr   Target pointer array.
 * @param index Insertion position in the range [0 .. count].
 * @param item  Pointer to insert.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR on bounds/alloc error.
 */
int EXPORT parray_insert(parray *arr, size_t index, void *item);

/**
 * @brief Replace the pointer at @p index (unsorted mode only).
 *
 * Mirrors Delphi TStringList.Put: disallowed when @p arr is sorted.
 *
 * @param arr     Target pointer array.
 * @param index   Zero-based index in the range [0 .. count - 1].
 * @param item    New pointer value to store.
 * @param out_old Optional output receiving the displaced pointer.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR on bounds error.
 */
int EXPORT parray_set(parray *arr, size_t index, void *item, void **out_old);

/**
 * @brief Delete and return the pointer at @p index, shifting trailing elements left.
 *
 * Valid in both sorted and unsorted modes. Automatically shrinks capacity if
 * auto-shrinking is enabled.
 *
 * @param arr   Target pointer array.
 * @param index Zero-based index to remove.
 * @return Removed pointer, or NULL if @p arr is NULL or @p index is out of bounds.
 */
void EXPORT *parray_delete(parray *arr, size_t index);

/**
 * @brief Locate and remove the first element matching @p key.
 *
 * Uses iterative binary search in O(log n) when sorted, or linear scan in O(n)
 * when unsorted. Automatically shrinks capacity if auto-shrinking is enabled.
 *
 * @param arr Target pointer array.
 * @param key Key pointer passed to comparator (or compared by address if cmp is NULL).
 * @return Removed pointer, or NULL if not found.
 */
void EXPORT *parray_remove(parray *arr, const void *key);

/**
 * @brief Remove and return the last pointer in the array.
 *
 * Valid in both sorted and unsorted modes. Automatically shrinks capacity if
 * auto-shrinking is enabled.
 *
 * @param arr Target pointer array.
 * @return Removed last pointer, or NULL if @p arr is NULL or empty.
 */
void EXPORT *parray_pop(parray *arr);

/**
 * @brief Exchange the pointers at @p idx1 and @p idx2 (unsorted mode only).
 *
 * Mirrors Delphi TStringList.Exchange: disallowed when @p arr is sorted.
 *
 * @param arr  Target pointer array.
 * @param idx1 First zero-based index.
 * @param idx2 Second zero-based index.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR on bounds error.
 */
int EXPORT parray_swap(parray *arr, size_t idx1, size_t idx2);

/**
 * @brief Reverse all elements in place (unsorted mode only).
 *
 * Disallowed when @p arr is sorted because reversing violates sort order.
 *
 * @param arr Target pointer array.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR if @p arr is NULL.
 */
int EXPORT parray_reverse(parray *arr);

/**
 * @brief Seed the internal pseudo-random number generator used by parray_shuffle().
 *
 * @param seed Seed value (zero is remapped to a non-zero default constant).
 */
void EXPORT parray_seed(unsigned long seed);

/**
 * @brief Randomly shuffle all elements in place using Fisher-Yates (unsorted mode only).
 *
 * Disallowed when @p arr is sorted because shuffling violates sort order.
 *
 * @param arr Target pointer array.
 * @return PARRAY_OK on success, PARRAY_ESORTED if sorted, or PARRAY_ERR if @p arr is NULL.
 */
int EXPORT parray_shuffle(parray *arr);

/**
 * @brief Perform an iterative (non-recursive) binary search on a sorted array.
 *
 * Requires @p arr to be in sorted mode with a valid comparator.
 *
 * @param arr       Sorted pointer array.
 * @param key       Key pointer to search for.
 * @param out_index Optional output receiving the first matching index if found, or the
 *                  lower-bound insertion index if not found.
 * @return 1 if found, 0 if not found, or PARRAY_ERR if @p arr is NULL, unsorted, or lacks cmp.
 */
int EXPORT parray_bsearch(const parray *arr, const void *key, size_t *out_index);

/**
 * @brief Search for @p key in either sorted or unsorted mode.
 *
 * Delegates to iterative parray_bsearch() when sorted, or performs a linear
 * scan when unsorted.
 *
 * @param arr       Target pointer array.
 * @param key       Key pointer to search for.
 * @param out_index Optional output receiving the matching index (or insertion index if sorted).
 * @return 1 if found, 0 if not found, or PARRAY_ERR if @p arr is NULL.
 */
int EXPORT parray_find(const parray *arr, const void *key, size_t *out_index);

/**
 * @brief Sort the array in place using an integrated non-recursive QuickSort.
 *
 * Uses median-of-three pivot selection with an insertion-sort cutoff for small
 * partitions and does not depend on @c qsort() from the C standard library.
 * If duplicate rejection is active, adjacent duplicates are compacted after sorting.
 *
 * @param arr Target pointer array.
 * @return PARRAY_OK on success, or PARRAY_ERR if @p arr is NULL or lacks a comparator.
 */
int EXPORT parray_sort(parray *arr);

/**
 * @brief Sort an unsorted array in place using an explicit comparator callback.
 *
 * Disallowed if @p arr is currently locked to a primary sort order (unless
 * @p cmp matches @p arr->cmp).
 *
 * @param arr      Target pointer array.
 * @param cmp      Comparator function to order elements.
 * @param user_ctx Opaque caller context pointer forwarded to @p cmp (may be NULL).
 * @return PARRAY_OK on success, PARRAY_ESORTED if locked to another comparator, or PARRAY_ERR.
 */
int EXPORT parray_sort_by(parray *arr, parray_cmp cmp, void *user_ctx);

/**
 * @brief Iterate over every pointer in index order [0 .. count - 1].
 *
 * @param arr      Target pointer array.
 * @param visit    Callback invoked for each element.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all elements were visited, or the non-zero value returned by @p visit.
 */
int EXPORT parray_foreach(const parray *arr, parray_visit_fn visit, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_parray.c
 * Beginner sample demonstrating the auto-growable/auto-shrinkable
 */
#endif /* PARRAY_H */