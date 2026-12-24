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
 * @file bloom.c
 * @brief Probabilistic Bloom filter implementation backed by @c bitset.
 */

#include "libdglib.h"
#include "bloom.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define BLOOM_LN2     0.69314718055994530942
#define BLOOM_LN2_SQ  0.48045301391820142467
#define BLOOM_MAX_K   32U

/* Two independent 32-bit avalanche hashes (strict ANSI C89, 32-bit masked) */
static unsigned long bloom_hash1(const unsigned char *p, size_t len)
{
    unsigned long h = 2166136261UL; /* FNV-1a offset basis */
    size_t i;

    for (i = 0; i < len; i++) {
        h ^= (unsigned long)p[i];
        h = (h * 16777619UL) & 0xFFFFFFFFUL;
    }
    /* Murmur3 fmix32 finalizer for full bit avalanche */
    h ^= h >> 16;
    h = (h * 0x85EBCA6BUL) & 0xFFFFFFFFUL;
    h ^= h >> 13;
    h = (h * 0xC2B2AE35UL) & 0xFFFFFFFFUL;
    h ^= h >> 16;
    return h;
}

static unsigned long bloom_hash2(const unsigned char *p, size_t len)
{
    unsigned long h = 0x9E3779B9UL; /* Golden-ratio seed + Jenkins one-at-a-time */
    size_t i;

    for (i = 0; i < len; i++) {
        h = (h + (unsigned long)p[i]) & 0xFFFFFFFFUL;
        h = (h + ((h << 10) & 0xFFFFFFFFUL)) & 0xFFFFFFFFUL;
        h ^= h >> 6;
    }
    h = (h + ((h << 3) & 0xFFFFFFFFUL)) & 0xFFFFFFFFUL;
    h ^= h >> 11;
    h = (h + ((h << 15) & 0xFFFFFFFFUL)) & 0xFFFFFFFFUL;
    /* Ensure non-zero odd stride so enhanced double hashing covers full bitspace */
    return (h | 1UL);
}

bloom_filter EXPORT *bloom_init_raw(size_t num_bits, unsigned int num_hashes)
{
    bloom_filter *bf;

    if (num_bits < 8 || num_hashes == 0 || num_hashes > BLOOM_MAX_K) {
        return NULL;
    }

    bf = (bloom_filter *)g_dg_alloc.malloc_fn(sizeof(bloom_filter));
    if (bf == NULL) {
        return NULL;
    }

    bf->bits = bitset_init(num_bits);
    if (bf->bits == NULL) {
        g_dg_alloc.free_fn(bf);
        return NULL;
    }

    bf->num_bits   = num_bits;
    bf->num_hashes = num_hashes;
    bf->insertions = 0;
    bf->user_ctx   = NULL;
    return bf;
}

bloom_filter EXPORT *bloom_init(size_t expected_items, double fp_rate)
{
    double m_dbl;
    double k_dbl;
    size_t m;
    unsigned int k;

    if (expected_items == 0 || fp_rate <= 0.0 || fp_rate >= 1.0) {
        return NULL;
    }

    m_dbl = ceil(-((double)expected_items * log(fp_rate)) / BLOOM_LN2_SQ);
    if (m_dbl < 8.0) {
        m_dbl = 8.0;
    }
    if (m_dbl > (double)((size_t)-1) * 0.5) {
        return NULL;
    }
    m = (size_t)m_dbl;

    k_dbl = floor(((double)m / (double)expected_items) * BLOOM_LN2 + 0.5);
    if (k_dbl < 1.0) {
        k = 1U;
    } else if (k_dbl > (double)BLOOM_MAX_K) {
        k = BLOOM_MAX_K;
    } else {
        k = (unsigned int)k_dbl;
    }

    return bloom_init_raw(m, k);
}

bloom_filter EXPORT *bloom_clone(const bloom_filter *bf)
{
    bloom_filter *out;

    if (bf == NULL || bf->bits == NULL) {
        return NULL;
    }

    out = (bloom_filter *)g_dg_alloc.malloc_fn(sizeof(bloom_filter));
    if (out == NULL) {
        return NULL;
    }

    out->bits = bitset_clone(bf->bits);
    if (out->bits == NULL) {
        g_dg_alloc.free_fn(out);
        return NULL;
    }

    out->num_bits   = bf->num_bits;
    out->num_hashes = bf->num_hashes;
    out->insertions = bf->insertions;
    out->user_ctx   = bf->user_ctx;
    return out;
}

void EXPORT bloom_clear(bloom_filter *bf)
{
    if (bf == NULL || bf->bits == NULL) {
        return;
    }
    bitset_clear(bf->bits);
    bf->insertions = 0;
}

void EXPORT bloom_kill(bloom_filter *bf)
{
    if (bf == NULL) {
        return;
    }
    if (bf->bits != NULL) {
        bitset_kill(bf->bits);
        bf->bits = NULL;
    }
    g_dg_alloc.free_fn(bf);
}

int EXPORT bloom_add(bloom_filter *bf, const void *data, size_t len)
{
    const unsigned char *bytes = (const unsigned char *)data;
    unsigned long h1;
    unsigned long h2;
    unsigned int i;

    if (bf == NULL || bf->bits == NULL || (data == NULL && len > 0)) {
        return BLOOM_ERR_INVALID;
    }

    h1 = bloom_hash1(bytes, len);
    h2 = bloom_hash2(bytes, len);

    for (i = 0; i < bf->num_hashes; i++) {
        size_t idx = (size_t)((h1 + (unsigned long)i * h2 +
                               (unsigned long)i * (unsigned long)i) % (unsigned long)bf->num_bits);
        bitset_set(bf->bits, idx);
    }
    bf->insertions++;
    return BLOOM_OK;
}

int EXPORT bloom_add_cstr(bloom_filter *bf, const char *str)
{
    if (bf == NULL || str == NULL) {
        return BLOOM_ERR_INVALID;
    }
    return bloom_add(bf, str, strlen(str));
}

int EXPORT bloom_check(const bloom_filter *bf, const void *data, size_t len)
{
    const unsigned char *bytes = (const unsigned char *)data;
    unsigned long h1;
    unsigned long h2;
    unsigned int i;

    if (bf == NULL || bf->bits == NULL || (data == NULL && len > 0)) {
        return 0;
    }

    h1 = bloom_hash1(bytes, len);
    h2 = bloom_hash2(bytes, len);

    for (i = 0; i < bf->num_hashes; i++) {
        size_t idx = (size_t)((h1 + (unsigned long)i * h2 +
                               (unsigned long)i * (unsigned long)i) % (unsigned long)bf->num_bits);
        if (!bitset_test(bf->bits, idx)) {
            return 0;
        }
    }
    return 1;
}

int EXPORT bloom_check_cstr(const bloom_filter *bf, const char *str)
{
    if (bf == NULL || str == NULL) {
        return 0;
    }
    return bloom_check(bf, str, strlen(str));
}

int EXPORT bloom_union(bloom_filter *dst, const bloom_filter *src)
{
    if (dst == NULL || src == NULL || dst->bits == NULL || src->bits == NULL) {
        return BLOOM_ERR_INVALID;
    }
    if (dst->num_bits != src->num_bits || dst->num_hashes != src->num_hashes) {
        return BLOOM_ERR_INVALID;
    }
    if (bitset_or(dst->bits, src->bits) != 0) {
        return BLOOM_ERR_INVALID;
    }
    dst->insertions += src->insertions;
    return BLOOM_OK;
}

int EXPORT bloom_intersect(bloom_filter *dst, const bloom_filter *src)
{
    if (dst == NULL || src == NULL || dst->bits == NULL || src->bits == NULL) {
        return BLOOM_ERR_INVALID;
    }
    if (dst->num_bits != src->num_bits || dst->num_hashes != src->num_hashes) {
        return BLOOM_ERR_INVALID;
    }
    if (bitset_and(dst->bits, src->bits) != 0) {
        return BLOOM_ERR_INVALID;
    }
    return BLOOM_OK;
}

size_t EXPORT bloom_bit_count(const bloom_filter *bf)
{
    return (bf != NULL) ? bf->num_bits : 0;
}

unsigned int EXPORT bloom_hash_count(const bloom_filter *bf)
{
    return (bf != NULL) ? bf->num_hashes : 0U;
}

size_t EXPORT bloom_popcount(const bloom_filter *bf)
{
    return (bf != NULL && bf->bits != NULL) ? bitset_count(bf->bits) : 0;
}

double EXPORT bloom_fill_ratio(const bloom_filter *bf)
{
    if (bf == NULL || bf->num_bits == 0) {
        return 0.0;
    }
    return (double)bloom_popcount(bf) / (double)bf->num_bits;
}

double EXPORT bloom_est_fp_rate(const bloom_filter *bf)
{
    double ratio;

    if (bf == NULL || bf->num_bits == 0 || bf->num_hashes == 0) {
        return 0.0;
    }
    ratio = bloom_fill_ratio(bf);
    return pow(ratio, (double)bf->num_hashes);
}

size_t EXPORT bloom_est_count(const bloom_filter *bf)
{
    double m;
    double k;
    double x;
    double ratio;
    double est;

    if (bf == NULL || bf->num_bits == 0 || bf->num_hashes == 0) {
        return 0;
    }
    m = (double)bf->num_bits;
    k = (double)bf->num_hashes;
    x = (double)bloom_popcount(bf);
    if (x <= 0.0) {
        return 0;
    }
    ratio = x / m;
    if (ratio >= 1.0) {
        return bf->insertions;
    }
    est = -(m / k) * log(1.0 - ratio);
    return (est > 0.0) ? (size_t)(est + 0.5) : 0;
}
