/******************************************************************************
 * MIT License
 * Dogging God 89 Library (c) 1989-2026 Dogging God in Thailand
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
 * @file dgsort.h
 * @brief Generic reentrant array sorting and iterative binary search routines
 *        for @c libdglib (strict ANSI C89).
 *
 * Provides context-aware (`user_ctx`) alternatives to standard C `qsort()` and
 * `bsearch()`:
 * - **Introsort / Quicksort (`dg_qsort`)**: Super-optimized, non-recursive,
 *   zero-heap-allocation Introsort combining Tukey's Ninther / median-of-3
 *   pivot selection, Hoare bidirectional partitioning, automatic 3-way Dutch
 *   National Flag collapse on heavy duplicates, 16-element insertion-sort
 *   cutover, smallest-first explicit stack (`<= 64` frames), and in-place
 *   heapsort fallback guaranteeing @c O(n log n) worst-case time.
 * - **Shellsort (`dg_shellsort`)**: In-place, zero-heap-overhead (for elements
 *   up to 256 bytes) sort using Marcin Ciura's optimal gap sequence. Ideal for
 *   small-to-medium arrays (~10 to ~5,000 elements) where it avoids recursion
 *   and carries lower call/partition overhead than `qsort()`.
 * - **Stable Iterative Mergesort (`dg_mergesort`, `dg_mergesort_buf`)**:
 *   Guaranteed @c O(n log n) worst-case, **strictly stable**, 100%
 *   iterative bottom-up hybrid mergesort (insertion-sorted 16-element runs +
 *   ping-pong run merging with already-sorted fast path). Specifically suited
 *   for **multi-key sorting** (multi-pass stability: sort by secondary key,
 *   then by primary key) and adversarial inputs where `qsort()` can degrade.
 * - **Iterative Binary Search (`dg_bsearch`, `dg_bsearch_index`,
 *   `dg_lower_bound`, `dg_upper_bound`)**: Zero-recursion, overflow-safe
 *   binary search and range-bound queries accepting a `user_ctx` comparator.
 * - **Sortedness Verification (`dg_is_sorted`)**: Linear @c O(n) check.
 *
 * @example sample_dgsort.c
 */

#ifndef DGSORT_H
#define DGSORT_H

#include <stddef.h>

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    ifdef BUILDING_DLL
#      define EXPORT __declspec(dllexport)
#    else
#      define EXPORT
#    endif
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Sentinel index returned by dg_bsearch_index() when no matching
 *        element is found (`(size_t)-1`).
 */
#define DG_SORT_NOT_FOUND ((size_t)-1)

/**
 * @brief Reentrant three-way element comparator callback.
 *
 * @param a        Pointer to the first element (or search key in search APIs).
 * @param b        Pointer to the second element.
 * @param user_ctx Caller-supplied opaque context pointer (may be @c NULL).
 * @return Negative if @p a < @p b, `0` if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*dg_sort_cmp_fn)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Sort an array in-place using a super-optimized, non-recursive
 *        Introsort (Quicksort + 3-way duplicate collapse + Heapsort fallback).
 *
 * Designed as a reentrant (`user_ctx`), high-throughput replacement for
 * standard C `qsort()`:
 * - **Zero heap allocations** and **zero recursion** (`O(1)` stack space via
 *   an explicit smallest-first stack bounded to `<= log2(nmemb)` frames).
 * - **Tukey's Ninther (median-of-9)** pivot selection for `nmemb > 40` and
 *   **median-of-3** for smaller partitions.
 * - **Hoare bidirectional partitioning** with automatic **3-way Dutch National
 *   Flag** switching whenever pivot samples tie, achieving @c O(n) time on
 *   all-equal and low-cardinality arrays.
 * - **Specialized 4-byte / 8-byte register-width swap fast paths** (strictly
 *   aliasing- and alignment-safe) plus chunked swapping for arbitrary structs.
 * - **Introsort depth guard** (`2 * floor(log2(nmemb))`) falling back to
 *   in-place Heapsort to guarantee @c O(n log n) worst-case complexity even on
 *   adversarial anti-quicksort inputs.
 *
 * @note Quicksort / Introsort is not stable. Use dg_mergesort() when
 *       preserving the relative order of equal keys (e.g. multi-key sorting)
 *       is required.
 *
 * @param base     Pointer to the first element of the array (may be @c NULL
 *                 only when @p nmemb is `0`).
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param cmp      Reentrant three-way comparator callback (must not be @c NULL).
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return `1` on success, or `0` on invalid arguments or `nmemb * size`
 *         overflow.
 */
int EXPORT dg_qsort(void *base,
                    size_t nmemb,
                    size_t size,
                    dg_sort_cmp_fn cmp,
                    void *user_ctx);

/**
 * @brief Sort an array in-place using Ciura-gap Shellsort.
 *
 * Uses Marcin Ciura's empirical optimal gap sequence (`1, 4, 10, 23, 57, 132,
 * 301, 701, 1750`, extended by `floor(h * 2.25)` for larger arrays) with a
 * 256-byte stack scratch buffer so arrays of typical element types incur
 * **zero heap allocations**. Non-recursive (`O(1)` stack space) and
 * particularly low-overhead for arrays of up to several thousand elements.
 *
 * @note Shellsort is not stable. Use dg_mergesort() when preserving the
 *       relative order of equal elements (e.g. multi-key sorting) is required.
 *
 * @param base     Pointer to the first element of the array (may be @c NULL
 *                 only when @p nmemb is `0`).
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param cmp      Reentrant three-way comparator callback (must not be @c NULL).
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return `1` on success, or `0` on invalid arguments or allocation failure
 *         (for elements larger than 256 bytes).
 */
int EXPORT dg_shellsort(void *base,
                        size_t nmemb,
                        size_t size,
                        dg_sort_cmp_fn cmp,
                        void *user_ctx);

/**
 * @brief Sort an array using a strictly stable, iterative hybrid Mergesort.
 *
 * Guarantees @c O(n log n) worst-case time complexity, zero recursion
 * (`O(1)` call stack), and strict stability (equal keys preserve their
 * original input order — ideal for multi-key sorting). Uses an inline 4 KiB
 * stack buffer for small arrays and allocates a single temporary buffer of
 * `nmemb * size` bytes via `malloc()` for larger arrays.
 *
 * @param base     Pointer to the first element of the array (may be @c NULL
 *                 only when @p nmemb is `0`).
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param cmp      Reentrant three-way comparator callback (must not be @c NULL).
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return `1` on success, or `0` on invalid arguments, `nmemb * size`
 *         overflow, or memory allocation failure (original array is left
 *         unmodified on allocation failure).
 */
int EXPORT dg_mergesort(void *base,
                        size_t nmemb,
                        size_t size,
                        dg_sort_cmp_fn cmp,
                        void *user_ctx);

/**
 * @brief Sort an array using strictly stable iterative Mergesort with a
 *        caller-supplied scratch buffer (zero internal heap allocation).
 *
 * Behaves identically to dg_mergesort(), but uses @p scratch (which must point
 * to at least `nmemb * size` writable bytes and must not overlap @p base)
 * instead of calling `malloc()`/`free()`. Ideal for repeated multi-key sorts
 * in latency-sensitive loops.
 *
 * @param base     Pointer to the first element of the array.
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param scratch  Caller-owned scratch buffer of at least `nmemb * size` bytes
 *                 (may be @c NULL only when @p nmemb `<= 1`).
 * @param cmp      Reentrant three-way comparator callback (must not be @c NULL).
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return `1` on success, or `0` on invalid arguments or `nmemb * size` overflow.
 */
int EXPORT dg_mergesort_buf(void *base,
                            size_t nmemb,
                            size_t size,
                            void *scratch,
                            dg_sort_cmp_fn cmp,
                            void *user_ctx);

/**
 * @brief Iterative binary search on a sorted array with @p user_ctx support.
 *
 * Uses an overflow-safe midpoint calculation (`lo + ((hi - lo) >> 1)`) and
 * zero recursion. The comparator is always called as `cmp(key, elem, user_ctx)`.
 *
 * @param key      Pointer to the key object being searched for.
 * @param base     Pointer to the first element of the sorted array.
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param cmp      Reentrant comparator matching the array's sort order.
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return Pointer to a matching element inside @p base, or @c NULL if not
 *         found or on invalid arguments.
 */
void EXPORT *dg_bsearch(const void *key,
                        const void *base,
                        size_t nmemb,
                        size_t size,
                        dg_sort_cmp_fn cmp,
                        void *user_ctx);

/**
 * @brief Iterative binary search returning the 0-based index of a matching
 *        element.
 *
 * Identical to dg_bsearch(), but returns the 0-based element index instead of
 * a raw pointer.
 *
 * @param key      Pointer to the key object being searched for.
 * @param base     Pointer to the first element of the sorted array.
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param cmp      Reentrant comparator matching the array's sort order.
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return 0-based index of a matching element in `[0, nmemb - 1]`, or
 *         ::DG_SORT_NOT_FOUND (`(size_t)-1`) if not found or on invalid input.
 */
size_t EXPORT dg_bsearch_index(const void *key,
                               const void *base,
                               size_t nmemb,
                               size_t size,
                               dg_sort_cmp_fn cmp,
                               void *user_ctx);

/**
 * @brief Iterative lower-bound search on a sorted array.
 *
 * Returns the index of the **first** element `elem` in `[0, nmemb)` such that
 * `cmp(elem, key, user_ctx) >= 0` (i.e. first element not less than @p key),
 * or @p nmemb if all elements are strictly less than @p key.
 *
 * Paired with dg_upper_bound(), yields the exact half-open range `[lo, hi)`
 * of all elements equal to @p key in a multi-key sorted array in
 * @c O(log n) time.
 *
 * @param key      Pointer to the key object.
 * @param base     Pointer to the first element of the sorted array.
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param cmp      Reentrant comparator matching the array's sort order.
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return Index in `[0, nmemb]`, or ::DG_SORT_NOT_FOUND on invalid arguments.
 */
size_t EXPORT dg_lower_bound(const void *key,
                             const void *base,
                             size_t nmemb,
                             size_t size,
                             dg_sort_cmp_fn cmp,
                             void *user_ctx);

/**
 * @brief Iterative upper-bound search on a sorted array.
 *
 * Returns the index of the **first** element `elem` in `[0, nmemb)` such that
 * `cmp(elem, key, user_ctx) > 0` (i.e. first element strictly greater than
 * @p key), or @p nmemb if no element is greater than @p key.
 *
 * @param key      Pointer to the key object.
 * @param base     Pointer to the first element of the sorted array.
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param cmp      Reentrant comparator matching the array's sort order.
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return Index in `[0, nmemb]`, or ::DG_SORT_NOT_FOUND on invalid arguments.
 */
size_t EXPORT dg_upper_bound(const void *key,
                             const void *base,
                             size_t nmemb,
                             size_t size,
                             dg_sort_cmp_fn cmp,
                             void *user_ctx);

/**
 * @brief Verify in @c O(n) time whether an array is sorted in non-decreasing
 *        order according to @p cmp.
 *
 * @param base     Pointer to the first element of the array.
 * @param nmemb    Number of elements in the array.
 * @param size     Size in bytes of each element (must be `> 0`).
 * @param cmp      Reentrant three-way comparator callback (must not be @c NULL).
 * @param user_ctx Optional caller context forwarded verbatim to @p cmp.
 * @return `1` if the array is sorted (including `nmemb <= 1`), or `0` if
 *         unsorted or arguments are invalid.
 */
int EXPORT dg_is_sorted(const void *base,
                        size_t nmemb,
                        size_t size,
                        dg_sort_cmp_fn cmp,
                        void *user_ctx);

#ifdef __cplusplus
}
#endif

#endif /* DGSORT_H */
