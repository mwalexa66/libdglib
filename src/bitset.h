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
 * @file bitset.h
 * @brief Dynamic arbitrary-width bitset container with small-buffer optimization.
 *
 * Stores bit flags packed in machine words (`unsigned long`) with inline storage
 * for small bitsets (up to 256 bits on 64-bit targets) and automatic heap growth
 * for larger widths. Strictly compliant with ANSI C (C89/C90).
 */

#ifndef BITSET_H
#define BITSET_H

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

/** @brief Sentinel index returned by bitset_find_* routines when no matching bit exists. */
#define BITSET_NPOS ((size_t)-1)

/** @brief Number of inline machine words embedded before spilling to heap allocation. */
#define BITSET_INLINE_WORDS 4

/**
 * @struct bitset
 * @brief Dynamic bitset container descriptor.
 *
 * Bitsets requiring at most `BITSET_INLINE_WORDS` words point `words` at the
 * embedded `inline_words` array, avoiding a second heap allocation.
 */
typedef struct bitset {
    unsigned long *words;                          /**< Active word storage (inline or heap) */
    size_t num_bits;                               /**< Logical bit length of the bitset */
    size_t num_words;                              /**< Number of active machine words */
    size_t cap_words;                              /**< Allocated capacity in machine words */
    unsigned long inline_words[BITSET_INLINE_WORDS]; /**< Small-buffer inline word storage */
    void *user_ctx;                                /**< Opaque caller context pointer */
} bitset;

/**
 * @typedef bitset_visit_fn
 * @brief Callback signature used by bitset_for_each() to visit set bits.
 *
 * @param bit      Zero-based index of the current set bit.
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return 0 to continue iteration, or non-zero to abort and return that code.
 */
typedef int (*bitset_visit_fn)(size_t bit, void *user_ctx);

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and zero-initialize a new bitset of the given bit width.
 *
 * @param num_bits Initial number of addressable bits (may be 0).
 * @return Pointer to the newly allocated bitset, or NULL on allocation failure.
 */
bitset EXPORT *bitset_init(size_t num_bits);

/**
 * @brief Create an exact deep copy of an existing bitset.
 *
 * @param bs Source bitset to clone.
 * @return Pointer to the cloned bitset, or NULL if @p bs is NULL or allocation fails.
 */
bitset EXPORT *bitset_clone(const bitset *bs);

/**
 * @brief Resize a bitset to a new bit width, preserving existing bits in range.
 *
 * @param bs           Target bitset to resize.
 * @param new_num_bits New logical bit width.
 * @return 0 on success, or -1 if @p bs is NULL or memory allocation fails.
 */
int EXPORT bitset_resize(bitset *bs, size_t new_num_bits);

/**
 * @brief Clear all bits in the bitset to 0 without changing its bit width.
 *
 * @param bs Target bitset (NULL-safe).
 */
void EXPORT bitset_clear(bitset *bs);

/**
 * @brief Set all valid bits in the bitset to 1.
 *
 * @param bs Target bitset (NULL-safe).
 */
void EXPORT bitset_set_all(bitset *bs);

/**
 * @brief Free any heap buffer and destroy the bitset descriptor.
 *
 * @param bs Target bitset to destroy (NULL-safe).
 */
void EXPORT bitset_kill(bitset *bs);

/**
 * @brief Set a single bit to 1 within the current bounds of the bitset.
 *
 * @param bs  Target bitset.
 * @param bit Zero-based bit index to set.
 * @return 0 on success, or -1 if @p bs is NULL or @p bit >= bitset_size(bs).
 */
int EXPORT bitset_set(bitset *bs, size_t bit);

/**
 * @brief Set a single bit to 1, automatically growing the bitset if @p bit is out of range.
 *
 * @param bs  Target bitset.
 * @param bit Zero-based bit index to set.
 * @return 0 on success, or -1 if @p bs is NULL, @p bit is invalid, or reallocation fails.
 */
int EXPORT bitset_set_grow(bitset *bs, size_t bit);

/**
 * @brief Clear a single bit to 0.
 *
 * @param bs  Target bitset.
 * @param bit Zero-based bit index to clear.
 * @return 0 on success, or -1 if @p bs is NULL or @p bit >= bitset_size(bs).
 */
int EXPORT bitset_clear_bit(bitset *bs, size_t bit);

/**
 * @brief Invert (flip) the state of a single bit.
 *
 * @param bs  Target bitset.
 * @param bit Zero-based bit index to toggle.
 * @return 0 on success, or -1 if @p bs is NULL or @p bit >= bitset_size(bs).
 */
int EXPORT bitset_toggle(bitset *bs, size_t bit);

/**
 * @brief Test whether a single bit is set.
 *
 * @param bs  Source bitset.
 * @param bit Zero-based bit index to inspect.
 * @return 1 if the bit is set, or 0 if clear, @p bs is NULL, or @p bit is out of range.
 */
int EXPORT bitset_test(const bitset *bs, size_t bit);

/**
 * @brief Set a half-open range of bits `[start, end)` to 1 using word-level fills.
 *
 * @param bs    Target bitset.
 * @param start Inclusive starting bit index.
 * @param end   Exclusive ending bit index.
 * @return 0 on success, or -1 if @p bs is NULL or the range is invalid/out of bounds.
 */
int EXPORT bitset_set_range(bitset *bs, size_t start, size_t end);

/**
 * @brief Clear a half-open range of bits `[start, end)` to 0 using word-level fills.
 *
 * @param bs    Target bitset.
 * @param start Inclusive starting bit index.
 * @param end   Exclusive ending bit index.
 * @return 0 on success, or -1 if @p bs is NULL or the range is invalid/out of bounds.
 */
int EXPORT bitset_clear_range(bitset *bs, size_t start, size_t end);

/**
 * @brief Return the logical bit width of the bitset.
 *
 * @param bs Source bitset.
 * @return Number of addressable bits, or 0 if @p bs is NULL.
 */
size_t EXPORT bitset_size(const bitset *bs);

/**
 * @brief Count the total number of bits set to 1 (population count).
 *
 * @param bs Source bitset.
 * @return Number of set bits, or 0 if @p bs is NULL.
 */
size_t EXPORT bitset_count(const bitset *bs);

/**
 * @brief Check whether at least one bit in the bitset is set to 1.
 *
 * @param bs Source bitset.
 * @return 1 if any bit is set, otherwise 0.
 */
int EXPORT bitset_any(const bitset *bs);

/**
 * @brief Check whether all bits in the bitset are 0.
 *
 * @param bs Source bitset.
 * @return 1 if no bits are set (or @p bs is NULL/empty), otherwise 0.
 */
int EXPORT bitset_none(const bitset *bs);

/**
 * @brief Check whether every addressable bit in a non-empty bitset is set to 1.
 *
 * @param bs Source bitset.
 * @return 1 if bitset_size(bs) > 0 and all bits are 1, otherwise 0.
 */
int EXPORT bitset_all(const bitset *bs);

/**
 * @brief Test whether two bitsets have identical bit widths and bit patterns.
 *
 * @param a First bitset.
 * @param b Second bitset.
 * @return 1 if both are non-NULL and equal, otherwise 0.
 */
int EXPORT bitset_equals(const bitset *a, const bitset *b);

/**
 * @brief Check whether every set bit in @p sub is also set in @p super.
 *
 * @param sub   Candidate subset bitset.
 * @param super Candidate superset bitset.
 * @return 1 if @p sub is a subset of @p super, otherwise 0.
 */
int EXPORT bitset_is_subset(const bitset *sub, const bitset *super);

/**
 * @brief Find the lowest-indexed bit set to 1.
 *
 * @param bs Source bitset.
 * @return Index of the first set bit, or `BITSET_NPOS` if none are set.
 */
size_t EXPORT bitset_find_first(const bitset *bs);

/**
 * @brief Find the next bit set to 1 strictly after @p pos.
 *
 * @param bs  Source bitset.
 * @param pos Starting bit index (exclusive).
 * @return Index of the next set bit, or `BITSET_NPOS` if no subsequent bit is set.
 */
size_t EXPORT bitset_find_next(const bitset *bs, size_t pos);

/**
 * @brief Find the lowest-indexed bit currently cleared to 0.
 *
 * @param bs Source bitset.
 * @return Index of the first zero bit, or `BITSET_NPOS` if all bits are set.
 */
size_t EXPORT bitset_find_first_zero(const bitset *bs);

/**
 * @brief Invoke a callback for every bit set to 1 in ascending index order.
 *
 * @param bs       Source bitset.
 * @param visit    Callback function invoked for each set bit.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all set bits were visited, -1 on invalid arguments, or the non-zero callback return value.
 */
int EXPORT bitset_for_each(const bitset *bs, bitset_visit_fn visit, void *user_ctx);

/**
 * @brief Copy the size and bit contents of @p src into @p dst.
 *
 * @param dst Destination bitset (resized if necessary).
 * @param src Source bitset.
 * @return 0 on success, or -1 if either pointer is NULL or resizing @p dst fails.
 */
int EXPORT bitset_copy(bitset *dst, const bitset *src);

/**
 * @brief Compute in-place bitwise intersection (`dst &= src`).
 *
 * @param dst Destination bitset mutated in place.
 * @param src Source operand bitset.
 * @return 0 on success, or -1 if @p dst or @p src is NULL.
 */
int EXPORT bitset_and(bitset *dst, const bitset *src);

/**
 * @brief Compute in-place bitwise union (`dst |= src`) over overlapping words.
 *
 * @param dst Destination bitset mutated in place.
 * @param src Source operand bitset.
 * @return 0 on success, or -1 if @p dst or @p src is NULL.
 */
int EXPORT bitset_or(bitset *dst, const bitset *src);

/**
 * @brief Compute in-place bitwise symmetric difference (`dst ^= src`) over overlapping words.
 *
 * @param dst Destination bitset mutated in place.
 * @param src Source operand bitset.
 * @return 0 on success, or -1 if @p dst or @p src is NULL.
 */
int EXPORT bitset_xor(bitset *dst, const bitset *src);

/**
 * @brief Compute in-place bitwise difference (`dst &= ~src`) over overlapping words.
 *
 * @param dst Destination bitset mutated in place.
 * @param src Source bitset of bits to clear from @p dst.
 * @return 0 on success, or -1 if @p dst or @p src is NULL.
 */
int EXPORT bitset_diff(bitset *dst, const bitset *src);

/**
 * @brief Invert all addressable bits in the bitset in place (`bs = ~bs`).
 *
 * @param bs Target bitset (NULL-safe).
 */
void EXPORT bitset_not(bitset *bs);

/**
 * @brief Format the bitset as a NUL-terminated `'0'`/`'1'` string ordered from bit 0 upward.
 *
 * @param bs       Source bitset.
 * @param buf      Destination character buffer (may be NULL to query required length).
 * @param buf_size Capacity of @p buf in bytes including the NUL terminator.
 * @return Total number of bits in @p bs (excluding the NUL terminator).
 */
size_t EXPORT bitset_to_str(const bitset *bs, char *buf, size_t buf_size);

/**
 * @brief Construct a new bitset from a NUL-terminated string of `'0'` and `'1'` characters.
 *
 * @param str Input bit string where `str[0]` maps to bit 0.
 * @return Newly allocated bitset, or NULL if @p str is NULL, contains invalid characters, or allocation fails.
 */
bitset EXPORT *bitset_from_str(const char *str);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_bitset.c
 * Beginner sample demonstrating the dynamic arbitrary-width @c bitset
 */
#endif /* BITSET_H */