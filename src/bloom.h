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
 * @file bloom.h
 * @brief Space-efficient probabilistic Bloom filter built on top of ::bitset.
 *
 * Features:
 *  - Automatic optimal bit-array sizing (@c m) and hash-function count (@c k)
 *    for any target capacity and false-positive rate (bloom_init()), or
 *    explicit manual sizing (bloom_init_raw()).
 *  - Kirsch-Mitzenmacher enhanced double hashing using two independent 32-bit
 *    avalanche hashes (zero false negatives; tunable false-positive rate).
 *  - Word-parallel set union (bloom_union()) and intersection
 *    (bloom_intersect()) delegating directly to @c bitset_or() / @c bitset_and().
 *  - Fill-ratio, estimated false-positive rate, and Swamidass-Baldi
 *    cardinality estimation (bloom_est_count()).
 *  - Strictly ANSI C89/C90 compliant.
 */

#ifndef BLOOM_H
#define BLOOM_H

#include "libdglib.h"
#include "bitset.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup bloom_status Status Codes for ::bloom_filter Operations
 * @{
 */
#define BLOOM_OK           0  /**< Operation succeeded. */
#define BLOOM_ERR_INVALID -1  /**< Invalid argument or incompatible filter geometry. */
#define BLOOM_ERR_NOMEM   -2  /**< Heap allocation failed. */
/** @} */

/**
 * @struct bloom_filter
 * @brief Probabilistic set-membership filter backed by a ::bitset.
 */
typedef struct bloom_filter {
    bitset       *bits;        /**< Underlying bit storage of width @c num_bits. */
    size_t        num_bits;    /**< Total number of bits (@c m). */
    unsigned int  num_hashes;  /**< Number of hash probes per item (@c k). */
    size_t        insertions;  /**< Total bloom_add() calls performed since init/clear. */
    void         *user_ctx;    /**< Mutable caller context pointer. */
} bloom_filter;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Create a Bloom filter sized optimally for @p expected_items and @p fp_rate.
 *
 * Computes @c m = ceil(-n * ln(p) / (ln 2)^2) and @c k = round((m / n) * ln 2).
 *
 * @param expected_items Expected number of unique items (>= 1).
 * @param fp_rate        Target false-positive probability in (0.0, 1.0) (e.g. 0.01).
 * @return Newly allocated ::bloom_filter, or @c NULL on invalid parameters or OOM.
 */
bloom_filter EXPORT *bloom_init(size_t expected_items, double fp_rate);

/**
 * @brief Create a Bloom filter with explicit bit count @p num_bits and hash count @p num_hashes.
 *
 * @param num_bits   Bit-array width @c m (>= 8).
 * @param num_hashes Number of hash functions @c k (1..32).
 * @return Newly allocated ::bloom_filter, or @c NULL on invalid parameters or OOM.
 */
bloom_filter EXPORT *bloom_init_raw(size_t num_bits, unsigned int num_hashes);

/**
 * @brief Create a deep copy of an existing ::bloom_filter.
 * @return Cloned ::bloom_filter, or @c NULL on error/OOM.
 */
bloom_filter EXPORT *bloom_clone(const bloom_filter *bf);

/**
 * @brief Reset all bits in @p bf to zero and reset insertion count to 0.
 * @param bf Target filter (NULL-safe).
 */
void EXPORT bloom_clear(bloom_filter *bf);

/**
 * @brief Destroy @p bf and release its underlying ::bitset.
 * @param bf Target filter (NULL-safe).
 */
void EXPORT bloom_kill(bloom_filter *bf);

/**
 * @brief Insert an arbitrary byte sequence (@p data, @p len) into @p bf.
 * @return ::BLOOM_OK on success, or ::BLOOM_ERR_INVALID on NULL arguments.
 */
int EXPORT bloom_add(bloom_filter *bf, const void *data, size_t len);

/**
 * @brief Insert a NUL-terminated C string into @p bf.
 * @return ::BLOOM_OK on success, or ::BLOOM_ERR_INVALID on NULL arguments.
 */
int EXPORT bloom_add_cstr(bloom_filter *bf, const char *str);

/**
 * @brief Test whether (@p data, @p len) may be a member of @p bf.
 *
 * Guarantees zero false negatives: a return value of @c 0 means the item is
 * **definitely not** in the filter; @c 1 means it is **probably** present.
 *
 * @return @c 1 if possibly present, @c 0 if definitely absent (or invalid args).
 */
int EXPORT bloom_check(const bloom_filter *bf, const void *data, size_t len);

/**
 * @brief Test whether a NUL-terminated C string may be a member of @p bf.
 * @return @c 1 if possibly present, @c 0 if definitely absent.
 */
int EXPORT bloom_check_cstr(const bloom_filter *bf, const char *str);

/**
 * @brief In-place union of two compatible Bloom filters (@c dst |= @c src).
 *
 * Both filters must have identical @c num_bits and @c num_hashes.
 *
 * @return ::BLOOM_OK on success, or ::BLOOM_ERR_INVALID if incompatible or NULL.
 */
int EXPORT bloom_union(bloom_filter *dst, const bloom_filter *src);

/**
 * @brief In-place intersection of two compatible Bloom filters (@c dst &= @c src).
 *
 * Both filters must have identical @c num_bits and @c num_hashes.
 *
 * @return ::BLOOM_OK on success, or ::BLOOM_ERR_INVALID if incompatible or NULL.
 */
int EXPORT bloom_intersect(bloom_filter *dst, const bloom_filter *src);

/** @brief Return the bit-array width @c m of @p bf (0 if NULL). */
size_t EXPORT bloom_bit_count(const bloom_filter *bf);

/** @brief Return the number of hash probes @c k of @p bf (0 if NULL). */
unsigned int EXPORT bloom_hash_count(const bloom_filter *bf);

/** @brief Return the number of bits currently set to 1 in @p bf (0 if NULL). */
size_t EXPORT bloom_popcount(const bloom_filter *bf);

/** @brief Return the fraction of set bits in @p bf in [0.0, 1.0]. */
double EXPORT bloom_fill_ratio(const bloom_filter *bf);

/** @brief Return the current estimated false-positive probability @c (X/m)^k. */
double EXPORT bloom_est_fp_rate(const bloom_filter *bf);

/** @brief Estimate the number of unique inserted items via Swamidass-Baldi formula. */
size_t EXPORT bloom_est_count(const bloom_filter *bf);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_bloom.c
 * Beginner walkthrough and benchmark for the @c bloom probabilistic filter.
 */
#endif /* BLOOM_H */
