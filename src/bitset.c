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
 * @file bitset.c
 * @brief Dynamic arbitrary-width bitset implementation (SWAR word-accelerated).
 */

#include "libdglib.h"
#include "bitset.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* Number of bits in a single unsigned long machine word */
#define BITSET_WORD_BITS (sizeof(unsigned long) * CHAR_BIT)

/* Compute the minimum number of machine words needed to store num_bits */
static size_t bitset_words_needed(size_t num_bits)
{
    if (num_bits == 0) {
        return 0;
    }
    return ((num_bits - 1) / BITSET_WORD_BITS) + 1;
}

/* Clear unused high bits in the final word beyond bs->num_bits */
static void bitset_mask_tail(bitset *bs)
{
    size_t rem;
    unsigned long mask;

    if (bs == NULL || bs->num_words == 0) {
        return;
    }

    rem = bs->num_bits % BITSET_WORD_BITS;
    if (rem != 0) {
        mask = (1UL << rem) - 1UL;
        bs->words[bs->num_words - 1] &= mask;
    }
}

/* Count set bits in a single machine word using portable SWAR bit math */
static size_t bitset_word_popcount(unsigned long x)
{
    x = x - ((x >> 1) & (~0UL / 3UL));
    x = (x & (~0UL / 5UL)) + ((x >> 2) & (~0UL / 5UL));
    x = (x + (x >> 4)) & (~0UL / 17UL);
    return (size_t)((x * (~0UL / 255UL)) >> ((sizeof(unsigned long) - 1) * CHAR_BIT));
}

/* Count trailing zero bits in a non-zero machine word (x != 0) */
static size_t bitset_word_ctz(unsigned long x)
{
    unsigned long lowest;

    lowest = x & (0UL - x);
    return bitset_word_popcount(lowest - 1UL);
}

/* Check whether bs currently uses its embedded inline word array */
static int bitset_is_inline(const bitset *bs)
{
    return (bs->words == bs->inline_words) ? 1 : 0;
}

/****************************************************************************
 * creation, cloning, resizing, clearance, and destruction
 ****************************************************************************/

/**
 * @brief Allocate and zero-initialize a new bitset of the given bit width.
 *
 * @param num_bits Initial number of addressable bits (may be 0).
 * @return Pointer to the newly allocated bitset, or NULL on allocation failure.
 */
bitset *bitset_init(size_t num_bits)
{
    bitset *bs;
    size_t nwords;

    bs = (bitset *)g_dg_alloc.calloc_fn(1, sizeof(bitset));
    if (bs == NULL) {
        return NULL;
    }

    nwords = bitset_words_needed(num_bits);
    if (nwords <= BITSET_INLINE_WORDS) {
        bs->words = bs->inline_words;
        bs->cap_words = BITSET_INLINE_WORDS;
    } else {
        bs->words = (unsigned long *)g_dg_alloc.calloc_fn(nwords, sizeof(unsigned long));
        if (bs->words == NULL) {
            g_dg_alloc.free_fn(bs);
            return NULL;
        }
        bs->cap_words = nwords;
    }

    bs->num_bits = num_bits;
    bs->num_words = nwords;
    return bs;
}

/**
 * @brief Create an exact deep copy of an existing bitset.
 *
 * @param bs Source bitset to clone.
 * @return Pointer to the cloned bitset, or NULL if @p bs is NULL or allocation fails.
 */
bitset *bitset_clone(const bitset *bs)
{
    bitset *copy;

    if (bs == NULL) {
        return NULL;
    }

    copy = bitset_init(bs->num_bits);
    if (copy == NULL) {
        return NULL;
    }

    if (bs->num_words > 0) {
        memcpy(copy->words, bs->words, bs->num_words * sizeof(unsigned long));
    }

    return copy;
}

/**
 * @brief Resize a bitset to a new bit width, preserving existing bits in range.
 *
 * @param bs           Target bitset to resize.
 * @param new_num_bits New logical bit width.
 * @return 0 on success, or -1 if @p bs is NULL or memory allocation fails.
 */
int bitset_resize(bitset *bs, size_t new_num_bits)
{
    size_t new_words;
    size_t new_cap;
    size_t max_words;
    unsigned long *buf;

    if (bs == NULL) {
        return -1;
    }

    new_words = bitset_words_needed(new_num_bits);
    if (new_words > bs->cap_words) {
        max_words = ((size_t)-1) / sizeof(unsigned long);
        if (new_words > max_words) {
            return -1;
        }

        if (bs->cap_words > ((size_t)-1) >> 1) {
            new_cap = new_words;
        } else {
            new_cap = bs->cap_words << 1;
            if (new_cap < new_words) {
                new_cap = new_words;
            }
        }

        if (new_cap > max_words) {
            new_cap = new_words;
        }

        if (bitset_is_inline(bs)) {
            buf = (unsigned long *)g_dg_alloc.malloc_fn(new_cap * sizeof(unsigned long));
            if (buf == NULL) {
                return -1;
            }
            if (bs->num_words > 0) {
                memcpy(buf, bs->words, bs->num_words * sizeof(unsigned long));
            }
            memset(buf + bs->num_words, 0,
                   (new_cap - bs->num_words) * sizeof(unsigned long));
            bs->words = buf;
            bs->cap_words = new_cap;
        } else {
            buf = (unsigned long *)g_dg_alloc.realloc_fn(bs->words, new_cap * sizeof(unsigned long));
            if (buf == NULL) {
                return -1;
            }
            memset(buf + bs->cap_words, 0,
                   (new_cap - bs->cap_words) * sizeof(unsigned long));
            bs->words = buf;
            bs->cap_words = new_cap;
        }
    } else if (new_words < bs->num_words) {
        memset(bs->words + new_words, 0,
               (bs->num_words - new_words) * sizeof(unsigned long));
    }

    bs->num_bits = new_num_bits;
    bs->num_words = new_words;
    bitset_mask_tail(bs);

    return 0;
}

/**
 * @brief Clear all bits in the bitset to 0 without changing its bit width.
 *
 * @param bs Target bitset (NULL-safe).
 */
void bitset_clear(bitset *bs)
{
    if (bs == NULL || bs->num_words == 0) {
        return;
    }

    memset(bs->words, 0, bs->num_words * sizeof(unsigned long));
}

/**
 * @brief Set all valid bits in the bitset to 1.
 *
 * @param bs Target bitset (NULL-safe).
 */
void bitset_set_all(bitset *bs)
{
    if (bs == NULL || bs->num_words == 0) {
        return;
    }

    memset(bs->words, 0xFF, bs->num_words * sizeof(unsigned long));
    bitset_mask_tail(bs);
}

/**
 * @brief Free any heap buffer and destroy the bitset descriptor.
 *
 * @param bs Target bitset to destroy (NULL-safe).
 */
void bitset_kill(bitset *bs)
{
    if (bs == NULL) {
        return;
    }

    if (bs->words != NULL && !bitset_is_inline(bs)) {
        g_dg_alloc.free_fn(bs->words);
    }
    g_dg_alloc.free_fn(bs);
}

/****************************************************************************
 * single-bit manipulation and inspection
 ****************************************************************************/

/**
 * @brief Set a single bit to 1 within the current bounds of the bitset.
 *
 * @param bs  Target bitset.
 * @param bit Zero-based bit index to set.
 * @return 0 on success, or -1 if @p bs is NULL or @p bit >= bitset_size(bs).
 */
int bitset_set(bitset *bs, size_t bit)
{
    if (bs == NULL || bit >= bs->num_bits) {
        return -1;
    }

    bs->words[bit / BITSET_WORD_BITS] |= (1UL << (bit % BITSET_WORD_BITS));
    return 0;
}

/**
 * @brief Set a single bit to 1, automatically growing the bitset if @p bit is out of range.
 *
 * @param bs  Target bitset.
 * @param bit Zero-based bit index to set.
 * @return 0 on success, or -1 if @p bs is NULL, @p bit is invalid, or reallocation fails.
 */
int bitset_set_grow(bitset *bs, size_t bit)
{
    if (bs == NULL || bit == ((size_t)-1)) {
        return -1;
    }

    if (bit >= bs->num_bits) {
        if (bitset_resize(bs, bit + 1) != 0) {
            return -1;
        }
    }

    bs->words[bit / BITSET_WORD_BITS] |= (1UL << (bit % BITSET_WORD_BITS));
    return 0;
}

/**
 * @brief Clear a single bit to 0.
 *
 * @param bs  Target bitset.
 * @param bit Zero-based bit index to clear.
 * @return 0 on success, or -1 if @p bs is NULL or @p bit >= bitset_size(bs).
 */
int bitset_clear_bit(bitset *bs, size_t bit)
{
    if (bs == NULL || bit >= bs->num_bits) {
        return -1;
    }

    bs->words[bit / BITSET_WORD_BITS] &= ~(1UL << (bit % BITSET_WORD_BITS));
    return 0;
}

/**
 * @brief Invert (flip) the state of a single bit.
 *
 * @param bs  Target bitset.
 * @param bit Zero-based bit index to toggle.
 * @return 0 on success, or -1 if @p bs is NULL or @p bit >= bitset_size(bs).
 */
int bitset_toggle(bitset *bs, size_t bit)
{
    if (bs == NULL || bit >= bs->num_bits) {
        return -1;
    }

    bs->words[bit / BITSET_WORD_BITS] ^= (1UL << (bit % BITSET_WORD_BITS));
    return 0;
}

/**
 * @brief Test whether a single bit is set.
 *
 * @param bs  Source bitset.
 * @param bit Zero-based bit index to inspect.
 * @return 1 if the bit is set, or 0 if clear, @p bs is NULL, or @p bit is out of range.
 */
int bitset_test(const bitset *bs, size_t bit)
{
    unsigned long w;

    if (bs == NULL || bit >= bs->num_bits) {
        return 0;
    }

    w = bs->words[bit / BITSET_WORD_BITS];
    return ((w >> (bit % BITSET_WORD_BITS)) & 1UL) ? 1 : 0;
}

/****************************************************************************
 * half-open range operations [start, end)
 ****************************************************************************/

/**
 * @brief Set a half-open range of bits `[start, end)` to 1 using word-level fills.
 *
 * @param bs    Target bitset.
 * @param start Inclusive starting bit index.
 * @param end   Exclusive ending bit index.
 * @return 0 on success, or -1 if @p bs is NULL or the range is invalid/out of bounds.
 */
int bitset_set_range(bitset *bs, size_t start, size_t end)
{
    size_t w_start;
    size_t w_end;
    size_t end_rem;
    unsigned long start_mask;
    unsigned long end_mask;

    if (bs == NULL || start > end || end > bs->num_bits) {
        return -1;
    }
    if (start == end) {
        return 0;
    }

    w_start = start / BITSET_WORD_BITS;
    w_end = (end - 1) / BITSET_WORD_BITS;

    start_mask = ~0UL << (start % BITSET_WORD_BITS);
    end_rem = end % BITSET_WORD_BITS;
    end_mask = (end_rem == 0) ? ~0UL : ((1UL << end_rem) - 1UL);

    if (w_start == w_end) {
        bs->words[w_start] |= (start_mask & end_mask);
    } else {
        bs->words[w_start] |= start_mask;
        if (w_end > w_start + 1) {
            memset(bs->words + w_start + 1, 0xFF,
                   (w_end - w_start - 1) * sizeof(unsigned long));
        }
        bs->words[w_end] |= end_mask;
    }

    return 0;
}

/**
 * @brief Clear a half-open range of bits `[start, end)` to 0 using word-level fills.
 *
 * @param bs    Target bitset.
 * @param start Inclusive starting bit index.
 * @param end   Exclusive ending bit index.
 * @return 0 on success, or -1 if @p bs is NULL or the range is invalid/out of bounds.
 */
int bitset_clear_range(bitset *bs, size_t start, size_t end)
{
    size_t w_start;
    size_t w_end;
    size_t end_rem;
    unsigned long start_mask;
    unsigned long end_mask;

    if (bs == NULL || start > end || end > bs->num_bits) {
        return -1;
    }
    if (start == end) {
        return 0;
    }

    w_start = start / BITSET_WORD_BITS;
    w_end = (end - 1) / BITSET_WORD_BITS;

    start_mask = ~0UL << (start % BITSET_WORD_BITS);
    end_rem = end % BITSET_WORD_BITS;
    end_mask = (end_rem == 0) ? ~0UL : ((1UL << end_rem) - 1UL);

    if (w_start == w_end) {
        bs->words[w_start] &= ~(start_mask & end_mask);
    } else {
        bs->words[w_start] &= ~start_mask;
        if (w_end > w_start + 1) {
            memset(bs->words + w_start + 1, 0,
                   (w_end - w_start - 1) * sizeof(unsigned long));
        }
        bs->words[w_end] &= ~end_mask;
    }

    return 0;
}

/****************************************************************************
 * metrics, comparisons, and word-accelerated bit scanning
 ****************************************************************************/

/**
 * @brief Return the logical bit width of the bitset.
 *
 * @param bs Source bitset.
 * @return Number of addressable bits, or 0 if @p bs is NULL.
 */
size_t bitset_size(const bitset *bs)
{
    return (bs != NULL) ? bs->num_bits : 0;
}

/**
 * @brief Count the total number of bits set to 1 (population count).
 *
 * @param bs Source bitset.
 * @return Number of set bits, or 0 if @p bs is NULL.
 */
size_t bitset_count(const bitset *bs)
{
    size_t i;
    size_t total;

    if (bs == NULL) {
        return 0;
    }

    total = 0;
    for (i = 0; i < bs->num_words; i++) {
        if (bs->words[i] != 0UL) {
            total += bitset_word_popcount(bs->words[i]);
        }
    }

    return total;
}

/**
 * @brief Check whether at least one bit in the bitset is set to 1.
 *
 * @param bs Source bitset.
 * @return 1 if any bit is set, otherwise 0.
 */
int bitset_any(const bitset *bs)
{
    size_t i;

    if (bs == NULL) {
        return 0;
    }

    for (i = 0; i < bs->num_words; i++) {
        if (bs->words[i] != 0UL) {
            return 1;
        }
    }

    return 0;
}

/**
 * @brief Check whether all bits in the bitset are 0.
 *
 * @param bs Source bitset.
 * @return 1 if no bits are set (or @p bs is NULL/empty), otherwise 0.
 */
int bitset_none(const bitset *bs)
{
    return bitset_any(bs) ? 0 : 1;
}

/**
 * @brief Check whether every addressable bit in a non-empty bitset is set to 1.
 *
 * @param bs Source bitset.
 * @return 1 if bitset_size(bs) > 0 and all bits are 1, otherwise 0.
 */
int bitset_all(const bitset *bs)
{
    size_t i;
    size_t full_words;
    size_t rem;
    unsigned long tail_mask;

    if (bs == NULL || bs->num_bits == 0) {
        return 0;
    }

    rem = bs->num_bits % BITSET_WORD_BITS;
    full_words = (rem == 0) ? bs->num_words : (bs->num_words - 1);

    for (i = 0; i < full_words; i++) {
        if (bs->words[i] != ~0UL) {
            return 0;
        }
    }

    if (rem != 0) {
        tail_mask = (1UL << rem) - 1UL;
        if (bs->words[bs->num_words - 1] != tail_mask) {
            return 0;
        }
    }

    return 1;
}

/**
 * @brief Test whether two bitsets have identical bit widths and bit patterns.
 *
 * @param a First bitset.
 * @param b Second bitset.
 * @return 1 if both are non-NULL and equal, otherwise 0.
 */
int bitset_equals(const bitset *a, const bitset *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    if (a == b) {
        return 1;
    }
    if (a->num_bits != b->num_bits) {
        return 0;
    }
    if (a->num_words == 0) {
        return 1;
    }

    return (memcmp(a->words, b->words, a->num_words * sizeof(unsigned long)) == 0) ? 1 : 0;
}

/**
 * @brief Check whether every set bit in @p sub is also set in @p super.
 *
 * @param sub   Candidate subset bitset.
 * @param super Candidate superset bitset.
 * @return 1 if @p sub is a subset of @p super, otherwise 0.
 */
int bitset_is_subset(const bitset *sub, const bitset *super)
{
    size_t min_words;
    size_t i;

    if (sub == NULL || super == NULL) {
        return 0;
    }

    min_words = (sub->num_words < super->num_words) ? sub->num_words : super->num_words;
    for (i = 0; i < min_words; i++) {
        if ((sub->words[i] & ~super->words[i]) != 0UL) {
            return 0;
        }
    }

    for (i = min_words; i < sub->num_words; i++) {
        if (sub->words[i] != 0UL) {
            return 0;
        }
    }

    return 1;
}

/**
 * @brief Find the lowest-indexed bit set to 1.
 *
 * @param bs Source bitset.
 * @return Index of the first set bit, or `BITSET_NPOS` if none are set.
 */
size_t bitset_find_first(const bitset *bs)
{
    size_t i;

    if (bs == NULL) {
        return BITSET_NPOS;
    }

    for (i = 0; i < bs->num_words; i++) {
        if (bs->words[i] != 0UL) {
            return (i * BITSET_WORD_BITS) + bitset_word_ctz(bs->words[i]);
        }
    }

    return BITSET_NPOS;
}

/**
 * @brief Find the next bit set to 1 strictly after @p pos.
 *
 * @param bs  Source bitset.
 * @param pos Starting bit index (exclusive).
 * @return Index of the next set bit, or `BITSET_NPOS` if no subsequent bit is set.
 */
size_t bitset_find_next(const bitset *bs, size_t pos)
{
    size_t next;
    size_t word_idx;
    size_t bit_off;
    unsigned long w;

    if (bs == NULL || pos == ((size_t)-1) || pos + 1 >= bs->num_bits) {
        return BITSET_NPOS;
    }

    next = pos + 1;
    word_idx = next / BITSET_WORD_BITS;
    bit_off = next % BITSET_WORD_BITS;

    w = bs->words[word_idx] & (~0UL << bit_off);
    if (w != 0UL) {
        return (word_idx * BITSET_WORD_BITS) + bitset_word_ctz(w);
    }

    for (word_idx = word_idx + 1; word_idx < bs->num_words; word_idx++) {
        if (bs->words[word_idx] != 0UL) {
            return (word_idx * BITSET_WORD_BITS) + bitset_word_ctz(bs->words[word_idx]);
        }
    }

    return BITSET_NPOS;
}

/**
 * @brief Find the lowest-indexed bit currently cleared to 0.
 *
 * @param bs Source bitset.
 * @return Index of the first zero bit, or `BITSET_NPOS` if all bits are set.
 */
size_t bitset_find_first_zero(const bitset *bs)
{
    size_t i;
    size_t idx;

    if (bs == NULL || bs->num_bits == 0) {
        return BITSET_NPOS;
    }

    for (i = 0; i < bs->num_words; i++) {
        if (bs->words[i] != ~0UL) {
            idx = (i * BITSET_WORD_BITS) + bitset_word_ctz(~bs->words[i]);
            return (idx < bs->num_bits) ? idx : BITSET_NPOS;
        }
    }

    return BITSET_NPOS;
}

/**
 * @brief Invoke a callback for every bit set to 1 in ascending index order.
 *
 * @param bs       Source bitset.
 * @param visit    Callback function invoked for each set bit.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all set bits were visited, -1 on invalid arguments, or the non-zero callback return value.
 */
int bitset_for_each(const bitset *bs, bitset_visit_fn visit, void *user_ctx)
{
    size_t w_idx;
    size_t base;
    size_t bit;
    unsigned long w;
    int rc;

    if (bs == NULL || visit == NULL) {
        return -1;
    }

    for (w_idx = 0; w_idx < bs->num_words; w_idx++) {
        w = bs->words[w_idx];
        base = w_idx * BITSET_WORD_BITS;
        while (w != 0UL) {
            bit = base + bitset_word_ctz(w);
            if (bit >= bs->num_bits) {
                break;
            }
            rc = visit(bit, user_ctx);
            if (rc != 0) {
                return rc;
            }
            w &= (w - 1UL);
        }
    }

    return 0;
}

/****************************************************************************
 * bulk set algebra (mutates dst in place)
 ****************************************************************************/

/**
 * @brief Copy the size and bit contents of @p src into @p dst.
 *
 * @param dst Destination bitset (resized if necessary).
 * @param src Source bitset.
 * @return 0 on success, or -1 if either pointer is NULL or resizing @p dst fails.
 */
int bitset_copy(bitset *dst, const bitset *src)
{
    if (dst == NULL || src == NULL) {
        return -1;
    }
    if (dst == src) {
        return 0;
    }

    if (dst->num_bits != src->num_bits) {
        if (bitset_resize(dst, src->num_bits) != 0) {
            return -1;
        }
    }

    if (src->num_words > 0) {
        memcpy(dst->words, src->words, src->num_words * sizeof(unsigned long));
    }

    return 0;
}

/**
 * @brief Compute in-place bitwise intersection (`dst &= src`).
 *
 * @param dst Destination bitset mutated in place.
 * @param src Source operand bitset.
 * @return 0 on success, or -1 if @p dst or @p src is NULL.
 */
int bitset_and(bitset *dst, const bitset *src)
{
    size_t min_words;
    size_t i;

    if (dst == NULL || src == NULL) {
        return -1;
    }

    min_words = (dst->num_words < src->num_words) ? dst->num_words : src->num_words;
    for (i = 0; i < min_words; i++) {
        dst->words[i] &= src->words[i];
    }
    if (dst->num_words > min_words) {
        memset(dst->words + min_words, 0,
               (dst->num_words - min_words) * sizeof(unsigned long));
    }

    return 0;
}

/**
 * @brief Compute in-place bitwise union (`dst |= src`) over overlapping words.
 *
 * @param dst Destination bitset mutated in place.
 * @param src Source operand bitset.
 * @return 0 on success, or -1 if @p dst or @p src is NULL.
 */
int bitset_or(bitset *dst, const bitset *src)
{
    size_t min_words;
    size_t i;

    if (dst == NULL || src == NULL) {
        return -1;
    }

    min_words = (dst->num_words < src->num_words) ? dst->num_words : src->num_words;
    for (i = 0; i < min_words; i++) {
        dst->words[i] |= src->words[i];
    }
    bitset_mask_tail(dst);

    return 0;
}

/**
 * @brief Compute in-place bitwise symmetric difference (`dst ^= src`) over overlapping words.
 *
 * @param dst Destination bitset mutated in place.
 * @param src Source operand bitset.
 * @return 0 on success, or -1 if @p dst or @p src is NULL.
 */
int bitset_xor(bitset *dst, const bitset *src)
{
    size_t min_words;
    size_t i;

    if (dst == NULL || src == NULL) {
        return -1;
    }

    min_words = (dst->num_words < src->num_words) ? dst->num_words : src->num_words;
    for (i = 0; i < min_words; i++) {
        dst->words[i] ^= src->words[i];
    }
    bitset_mask_tail(dst);

    return 0;
}

/**
 * @brief Compute in-place bitwise difference (`dst &= ~src`) over overlapping words.
 *
 * @param dst Destination bitset mutated in place.
 * @param src Source bitset of bits to clear from @p dst.
 * @return 0 on success, or -1 if @p dst or @p src is NULL.
 */
int bitset_diff(bitset *dst, const bitset *src)
{
    size_t min_words;
    size_t i;

    if (dst == NULL || src == NULL) {
        return -1;
    }

    min_words = (dst->num_words < src->num_words) ? dst->num_words : src->num_words;
    for (i = 0; i < min_words; i++) {
        dst->words[i] &= ~src->words[i];
    }

    return 0;
}

/**
 * @brief Invert all addressable bits in the bitset in place (`bs = ~bs`).
 *
 * @param bs Target bitset (NULL-safe).
 */
void bitset_not(bitset *bs)
{
    size_t i;

    if (bs == NULL || bs->num_words == 0) {
        return;
    }

    for (i = 0; i < bs->num_words; i++) {
        bs->words[i] = ~bs->words[i];
    }
    bitset_mask_tail(bs);
}

/****************************************************************************
 * string conversion ('0'/'1' indexed left-to-right from bit 0)
 ****************************************************************************/

/**
 * @brief Format the bitset as a NUL-terminated `'0'`/`'1'` string ordered from bit 0 upward.
 *
 * @param bs       Source bitset.
 * @param buf      Destination character buffer (may be NULL to query required length).
 * @param buf_size Capacity of @p buf in bytes including the NUL terminator.
 * @return Total number of bits in @p bs (excluding the NUL terminator).
 */
size_t bitset_to_str(const bitset *bs, char *buf, size_t buf_size)
{
    size_t i;
    size_t limit;

    if (bs == NULL) {
        if (buf != NULL && buf_size > 0) {
            buf[0] = '\0';
        }
        return 0;
    }

    if (buf != NULL && buf_size > 0) {
        limit = (bs->num_bits < buf_size - 1) ? bs->num_bits : (buf_size - 1);
        for (i = 0; i < limit; i++) {
            buf[i] = bitset_test(bs, i) ? '1' : '0';
        }
        buf[limit] = '\0';
    }

    return bs->num_bits;
}

/**
 * @brief Construct a new bitset from a NUL-terminated string of `'0'` and `'1'` characters.
 *
 * @param str Input bit string where `str[0]` maps to bit 0.
 * @return Newly allocated bitset, or NULL if @p str is NULL, contains invalid characters, or allocation fails.
 */
bitset *bitset_from_str(const char *str)
{
    size_t len;
    size_t i;
    bitset *bs;

    if (str == NULL) {
        return NULL;
    }

    len = strlen(str);
    bs = bitset_init(len);
    if (bs == NULL) {
        return NULL;
    }

    for (i = 0; i < len; i++) {
        if (str[i] == '1') {
            bitset_set(bs, i);
        } else if (str[i] != '0') {
            bitset_kill(bs);
            return NULL;
        }
    }

    return bs;
}