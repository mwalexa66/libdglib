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
 * @file dghash.c
 * @brief Unified strict ANSI C89 checksums (CRC-32, Adler-32, FNV-1a),
 *        cryptographic hashes (MD5, SHA-1, SHA-256, HMAC-SHA256), and
 *        OS-seeded salted GUID/UUID generator.
 */

#if !defined(_WIN32) && !defined(_WIN64)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  include <unistd.h>
#endif

#include "libdglib.h"
#include "dghash.h"
#include "dgdatetime.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

/* =========================================================================
 * Bitwise rotation & endian serialization helpers
 * ========================================================================= */
static dg_hash_u32 dg_rotl32(dg_hash_u32 x, unsigned int n)
{
    return (dg_hash_u32)((x << n) | (x >> (32U - n)));
}

static dg_hash_u32 dg_rotr32(dg_hash_u32 x, unsigned int n)
{
    return (dg_hash_u32)((x >> n) | (x << (32U - n)));
}

static dg_hash_u32 dg_load_le32(const unsigned char *p)
{
    return ((dg_hash_u32)p[0])       |
           ((dg_hash_u32)p[1] << 8)  |
           ((dg_hash_u32)p[2] << 16) |
           ((dg_hash_u32)p[3] << 24);
}

static void dg_store_le32(unsigned char *p, dg_hash_u32 v)
{
    p[0] = (unsigned char)(v & 0xFFU);
    p[1] = (unsigned char)((v >> 8) & 0xFFU);
    p[2] = (unsigned char)((v >> 16) & 0xFFU);
    p[3] = (unsigned char)((v >> 24) & 0xFFU);
}

static dg_hash_u32 dg_load_be32(const unsigned char *p)
{
    return ((dg_hash_u32)p[0] << 24) |
           ((dg_hash_u32)p[1] << 16) |
           ((dg_hash_u32)p[2] << 8)  |
           ((dg_hash_u32)p[3]);
}

static void dg_store_be32(unsigned char *p, dg_hash_u32 v)
{
    p[0] = (unsigned char)((v >> 24) & 0xFFU);
    p[1] = (unsigned char)((v >> 16) & 0xFFU);
    p[2] = (unsigned char)((v >> 8) & 0xFFU);
    p[3] = (unsigned char)(v & 0xFFU);
}

static void dg_store_be64(unsigned char *p, dg_hash_u64 v)
{
    dg_store_be32(p,     (dg_hash_u32)((v >> 16) >> 16));
    dg_store_be32(p + 4, (dg_hash_u32)(v & 0xFFFFFFFFUL));
}

static void dg_store_le64(unsigned char *p, dg_hash_u64 v)
{
    dg_store_le32(p,     (dg_hash_u32)(v & 0xFFFFFFFFUL));
    dg_store_le32(p + 4, (dg_hash_u32)((v >> 16) >> 16));
}

/* =========================================================================
 * Hex encoding / decoding & constant-time equality
 * ========================================================================= */
void EXPORT dg_hash_to_hex(const unsigned char *bytes, size_t len,
                           char *out_hex, int uppercase)
{
    const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
    size_t i;

    if (out_hex == NULL) {
        return;
    }
    if (bytes == NULL) {
        out_hex[0] = '\0';
        return;
    }
    for (i = 0; i < len; i++) {
        out_hex[i * 2]     = digits[(bytes[i] >> 4) & 0x0FU];
        out_hex[i * 2 + 1] = digits[bytes[i] & 0x0FU];
    }
    out_hex[len * 2] = '\0';
}

static int dg_hex_nibble(char c)
{
    if (c >= '0' && c <= '9') return (int)(c - '0');
    if (c >= 'a' && c <= 'f') return (int)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return (int)(c - 'A' + 10);
    return -1;
}

int EXPORT dg_hash_from_hex(const char *hex, unsigned char *out_bytes, size_t max_len)
{
    size_t slen;
    size_t nbytes;
    size_t i;

    if (hex == NULL || out_bytes == NULL) {
        return -1;
    }
    slen = strlen(hex);
    if ((slen & 1U) != 0) {
        return -1;
    }
    nbytes = slen / 2;
    if (nbytes > max_len) {
        return -1;
    }
    for (i = 0; i < nbytes; i++) {
        int hi = dg_hex_nibble(hex[i * 2]);
        int lo = dg_hex_nibble(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) {
            return -1;
        }
        out_bytes[i] = (unsigned char)((hi << 4) | lo);
    }
    return (int)nbytes;
}

int EXPORT dg_hash_consttime_eq(const void *a, const void *b, size_t len)
{
    const unsigned char *pa = (const unsigned char *)a;
    const unsigned char *pb = (const unsigned char *)b;
    unsigned char diff = 0;
    size_t i;

    if (pa == NULL || pb == NULL) {
        return 0;
    }
    for (i = 0; i < len; i++) {
        diff |= (unsigned char)(pa[i] ^ pb[i]);
    }
    return (diff == 0) ? 1 : 0;
}

/* =========================================================================
 * Checksums & non-cryptographic hashes: CRC-32, Adler-32, FNV-1a
 * ========================================================================= */
static dg_hash_u32 g_crc32_tab[256];
static int g_crc32_ready = 0;

static void dg_crc32_init_table(void)
{
    unsigned int i;
    unsigned int j;

    for (i = 0; i < 256U; i++) {
        dg_hash_u32 c = (dg_hash_u32)i;
        for (j = 0; j < 8U; j++) {
            if (c & 1U) {
                c = (c >> 1) ^ (dg_hash_u32)0xEDB88320UL;
            } else {
                c >>= 1;
            }
        }
        g_crc32_tab[i] = c;
    }
    g_crc32_ready = 1;
}

dg_hash_u32 EXPORT dg_crc32_update(dg_hash_u32 crc, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    dg_hash_u32 c;
    size_t i;

    if (!g_crc32_ready) {
        dg_crc32_init_table();
    }
    if (p == NULL || len == 0) {
        return crc;
    }
    c = ~crc;
    for (i = 0; i < len; i++) {
        c = g_crc32_tab[(c ^ (dg_hash_u32)p[i]) & 0xFFU] ^ (c >> 8);
    }
    return ~c;
}

dg_hash_u32 EXPORT dg_crc32(const void *data, size_t len)
{
    return dg_crc32_update(0U, data, len);
}

dg_hash_u32 EXPORT dg_adler32_update(dg_hash_u32 adler, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    dg_hash_u32 s1 = adler & 0xFFFFU;
    dg_hash_u32 s2 = (adler >> 16) & 0xFFFFU;
    size_t pos = 0;

    if (p == NULL || len == 0) {
        return adler;
    }
    /* Process in chunks of 5552 bytes to defer modulo without 32-bit overflow */
    while (pos < len) {
        size_t chunk = len - pos;
        size_t i;
        if (chunk > 5552) {
            chunk = 5552;
        }
        for (i = 0; i < chunk; i++) {
            s1 += (dg_hash_u32)p[pos + i];
            s2 += s1;
        }
        s1 %= 65521U;
        s2 %= 65521U;
        pos += chunk;
    }
    return (s2 << 16) | s1;
}

dg_hash_u32 EXPORT dg_adler32(const void *data, size_t len)
{
    return dg_adler32_update(1U, data, len);
}

dg_hash_u32 EXPORT dg_fnv1a_32(const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    dg_hash_u32 h = (dg_hash_u32)2166136261UL;
    size_t i;

    if (p == NULL) {
        return h;
    }
    for (i = 0; i < len; i++) {
        h ^= (dg_hash_u32)p[i];
        h *= (dg_hash_u32)16777619UL;
    }
    return h;
}

dg_hash_u64 EXPORT dg_fnv1a_64(const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    dg_hash_u64 h;
    dg_hash_u64 prime;
    size_t i;

    /* Construct 64-bit FNV-1a offset basis (0xcbf29ce484222325) & prime (0x100000001b3) C89-safely */
    h     = ((((dg_hash_u64)0xCBF29CE4UL) << 16) << 16) | (dg_hash_u64)0x84222325UL;
    prime = ((((dg_hash_u64)0x00000100UL) << 16) << 16) | (dg_hash_u64)0x000001B3UL;

    if (p == NULL) {
        return h;
    }
    for (i = 0; i < len; i++) {
        h ^= (dg_hash_u64)p[i];
        h *= prime;
    }
    return h;
}

/* =========================================================================
 * MD5 (128-bit) — round constants derived from floor(2^32 * |sin(i + 1)|)
 * ========================================================================= */
static dg_hash_u32 g_md5_t[64];
static int g_md5_ready = 0;

static void dg_md5_init_table(void)
{
    int i;
    for (i = 0; i < 64; i++) {
        double v = floor(fabs(sin((double)(i + 1))) * 4294967296.0);
        g_md5_t[i] = (dg_hash_u32)v;
    }
    g_md5_ready = 1;
}

static void dg_md5_compress(dg_md5_ctx *ctx, const unsigned char block[64])
{
    static const unsigned int shift_amt[4][4] = {
        { 7U, 12U, 17U, 22U },
        { 5U,  9U, 14U, 20U },
        { 4U, 11U, 16U, 23U },
        { 6U, 10U, 15U, 21U }
    };
    dg_hash_u32 m[16];
    dg_hash_u32 a = ctx->state[0];
    dg_hash_u32 b = ctx->state[1];
    dg_hash_u32 c = ctx->state[2];
    dg_hash_u32 d = ctx->state[3];
    int i;

    for (i = 0; i < 16; i++) {
        m[i] = dg_load_le32(block + i * 4);
    }

    for (i = 0; i < 64; i++) {
        dg_hash_u32 f;
        unsigned int g;
        unsigned int s;
        dg_hash_u32 tmp;

        if (i < 16) {
            f = (b & c) | ((~b) & d);
            g = (unsigned int)i;
            s = shift_amt[0][i & 3];
        } else if (i < 32) {
            f = (d & b) | ((~d) & c);
            g = (unsigned int)((5 * i + 1) & 15);
            s = shift_amt[1][i & 3];
        } else if (i < 48) {
            f = b ^ c ^ d;
            g = (unsigned int)((3 * i + 5) & 15);
            s = shift_amt[2][i & 3];
        } else {
            f = c ^ (b | (~d));
            g = (unsigned int)((7 * i) & 15);
            s = shift_amt[3][i & 3];
        }

        tmp = d;
        d   = c;
        c   = b;
        b   = b + dg_rotl32(a + f + g_md5_t[i] + m[g], s);
        a   = tmp;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
}

void EXPORT dg_md5_init(dg_md5_ctx *ctx)
{
    if (ctx == NULL) {
        return;
    }
    if (!g_md5_ready) {
        dg_md5_init_table();
    }
    ctx->state[0]  = (dg_hash_u32)0x67452301UL;
    ctx->state[1]  = (dg_hash_u32)0xEFCDAB89UL;
    ctx->state[2]  = (dg_hash_u32)0x98BADCFEUL;
    ctx->state[3]  = (dg_hash_u32)0x10325476UL;
    ctx->bit_count = 0;
    ctx->buf_len   = 0;
}

void EXPORT dg_md5_update(dg_md5_ctx *ctx, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    size_t pos = 0;

    if (ctx == NULL || (p == NULL && len > 0)) {
        return;
    }
    ctx->bit_count += (dg_hash_u64)len * (dg_hash_u64)8;

    if (ctx->buf_len > 0) {
        size_t need = 64 - ctx->buf_len;
        if (len < need) {
            memcpy(ctx->buf + ctx->buf_len, p, len);
            ctx->buf_len += len;
            return;
        }
        memcpy(ctx->buf + ctx->buf_len, p, need);
        dg_md5_compress(ctx, ctx->buf);
        ctx->buf_len = 0;
        pos = need;
    }

    while (pos + 64 <= len) {
        dg_md5_compress(ctx, p + pos);
        pos += 64;
    }

    if (pos < len) {
        ctx->buf_len = len - pos;
        memcpy(ctx->buf, p + pos, ctx->buf_len);
    }
}

void EXPORT dg_md5_final(dg_md5_ctx *ctx, unsigned char out[DG_MD5_DIGEST_LEN])
{
    unsigned char len_bytes[8];
    size_t i;

    if (ctx == NULL || out == NULL) {
        return;
    }
    dg_store_le64(len_bytes, ctx->bit_count);

    ctx->buf[ctx->buf_len++] = 0x80U;
    if (ctx->buf_len > 56) {
        memset(ctx->buf + ctx->buf_len, 0, 64 - ctx->buf_len);
        dg_md5_compress(ctx, ctx->buf);
        ctx->buf_len = 0;
    }
    memset(ctx->buf + ctx->buf_len, 0, 56 - ctx->buf_len);
    memcpy(ctx->buf + 56, len_bytes, 8);
    dg_md5_compress(ctx, ctx->buf);

    for (i = 0; i < 4; i++) {
        dg_store_le32(out + i * 4, ctx->state[i]);
    }
    memset(ctx, 0, sizeof(*ctx));
}

void EXPORT dg_md5(const void *data, size_t len, unsigned char out[DG_MD5_DIGEST_LEN])
{
    dg_md5_ctx ctx;
    dg_md5_init(&ctx);
    dg_md5_update(&ctx, data, len);
    dg_md5_final(&ctx, out);
}

void EXPORT dg_md5_hex(const void *data, size_t len, char out_hex[DG_MD5_HEX_LEN])
{
    unsigned char raw[DG_MD5_DIGEST_LEN];
    dg_md5(data, len, raw);
    dg_hash_to_hex(raw, DG_MD5_DIGEST_LEN, out_hex, 0);
}

/* =========================================================================
 * SHA-1 (160-bit)
 * ========================================================================= */
static void dg_sha1_compress(dg_sha1_ctx *ctx, const unsigned char block[64])
{
    dg_hash_u32 w[80];
    dg_hash_u32 a = ctx->state[0];
    dg_hash_u32 b = ctx->state[1];
    dg_hash_u32 c = ctx->state[2];
    dg_hash_u32 d = ctx->state[3];
    dg_hash_u32 e = ctx->state[4];
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = dg_load_be32(block + i * 4);
    }
    for (i = 16; i < 80; i++) {
        w[i] = dg_rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1U);
    }

    for (i = 0; i < 80; i++) {
        dg_hash_u32 f;
        dg_hash_u32 k;
        dg_hash_u32 tmp;

        if (i < 20) {
            f = (b & c) | ((~b) & d);
            k = (dg_hash_u32)0x5A827999UL;
        } else if (i < 40) {
            f = b ^ c ^ d;
            k = (dg_hash_u32)0x6ED9EBA1UL;
        } else if (i < 60) {
            f = (b & c) | (b & d) | (c & d);
            k = (dg_hash_u32)0x8F1BBCDCUL;
        } else {
            f = b ^ c ^ d;
            k = (dg_hash_u32)0xCA62C1D6UL;
        }

        tmp = dg_rotl32(a, 5U) + f + e + k + w[i];
        e = d;
        d = c;
        c = dg_rotl32(b, 30U);
        b = a;
        a = tmp;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
}

void EXPORT dg_sha1_init(dg_sha1_ctx *ctx)
{
    if (ctx == NULL) {
        return;
    }
    ctx->state[0]  = (dg_hash_u32)0x67452301UL;
    ctx->state[1]  = (dg_hash_u32)0xEFCDAB89UL;
    ctx->state[2]  = (dg_hash_u32)0x98BADCFEUL;
    ctx->state[3]  = (dg_hash_u32)0x10325476UL;
    ctx->state[4]  = (dg_hash_u32)0xC3D2E1F0UL;
    ctx->bit_count = 0;
    ctx->buf_len   = 0;
}

void EXPORT dg_sha1_update(dg_sha1_ctx *ctx, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    size_t pos = 0;

    if (ctx == NULL || (p == NULL && len > 0)) {
        return;
    }
    ctx->bit_count += (dg_hash_u64)len * (dg_hash_u64)8;

    if (ctx->buf_len > 0) {
        size_t need = 64 - ctx->buf_len;
        if (len < need) {
            memcpy(ctx->buf + ctx->buf_len, p, len);
            ctx->buf_len += len;
            return;
        }
        memcpy(ctx->buf + ctx->buf_len, p, need);
        dg_sha1_compress(ctx, ctx->buf);
        ctx->buf_len = 0;
        pos = need;
    }

    while (pos + 64 <= len) {
        dg_sha1_compress(ctx, p + pos);
        pos += 64;
    }

    if (pos < len) {
        ctx->buf_len = len - pos;
        memcpy(ctx->buf, p + pos, ctx->buf_len);
    }
}

void EXPORT dg_sha1_final(dg_sha1_ctx *ctx, unsigned char out[DG_SHA1_DIGEST_LEN])
{
    unsigned char len_bytes[8];
    size_t i;

    if (ctx == NULL || out == NULL) {
        return;
    }
    dg_store_be64(len_bytes, ctx->bit_count);

    ctx->buf[ctx->buf_len++] = 0x80U;
    if (ctx->buf_len > 56) {
        memset(ctx->buf + ctx->buf_len, 0, 64 - ctx->buf_len);
        dg_sha1_compress(ctx, ctx->buf);
        ctx->buf_len = 0;
    }
    memset(ctx->buf + ctx->buf_len, 0, 56 - ctx->buf_len);
    memcpy(ctx->buf + 56, len_bytes, 8);
    dg_sha1_compress(ctx, ctx->buf);

    for (i = 0; i < 5; i++) {
        dg_store_be32(out + i * 4, ctx->state[i]);
    }
    memset(ctx, 0, sizeof(*ctx));
}

void EXPORT dg_sha1(const void *data, size_t len, unsigned char out[DG_SHA1_DIGEST_LEN])
{
    dg_sha1_ctx ctx;
    dg_sha1_init(&ctx);
    dg_sha1_update(&ctx, data, len);
    dg_sha1_final(&ctx, out);
}

void EXPORT dg_sha1_hex(const void *data, size_t len, char out_hex[DG_SHA1_HEX_LEN])
{
    unsigned char raw[DG_SHA1_DIGEST_LEN];
    dg_sha1(data, len, raw);
    dg_hash_to_hex(raw, DG_SHA1_DIGEST_LEN, out_hex, 0);
}

/* =========================================================================
 * SHA-256 (256-bit) — IV & K derived dynamically from roots of first 64 primes
 * ========================================================================= */
static dg_hash_u32 g_sha256_iv[8];
static dg_hash_u32 g_sha256_k[64];
static int g_sha256_ready = 0;

static int dg_is_prime_int(int n)
{
    int d;
    if (n < 2) return 0;
    for (d = 2; d * d <= n; d++) {
        if ((n % d) == 0) return 0;
    }
    return 1;
}

static dg_hash_u32 dg_frac32(double x)
{
    double frac = x - floor(x);
    return (dg_hash_u32)floor(frac * 4294967296.0);
}

static void dg_sha256_init_tables(void)
{
    int found = 0;
    int cand  = 2;

    while (found < 64) {
        if (dg_is_prime_int(cand)) {
            if (found < 8) {
                g_sha256_iv[found] = dg_frac32(sqrt((double)cand));
            }
            g_sha256_k[found] = dg_frac32(pow((double)cand, 1.0 / 3.0));
            found++;
        }
        cand++;
    }
    g_sha256_ready = 1;
}

static void dg_sha256_compress(dg_sha256_ctx *ctx, const unsigned char block[64])
{
    dg_hash_u32 w[64];
    dg_hash_u32 a = ctx->state[0];
    dg_hash_u32 b = ctx->state[1];
    dg_hash_u32 c = ctx->state[2];
    dg_hash_u32 d = ctx->state[3];
    dg_hash_u32 e = ctx->state[4];
    dg_hash_u32 f = ctx->state[5];
    dg_hash_u32 g = ctx->state[6];
    dg_hash_u32 h = ctx->state[7];
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = dg_load_be32(block + i * 4);
    }
    for (i = 16; i < 64; i++) {
        dg_hash_u32 s0 = dg_rotr32(w[i - 15], 7U)  ^ dg_rotr32(w[i - 15], 18U) ^ (w[i - 15] >> 3);
        dg_hash_u32 s1 = dg_rotr32(w[i - 2],  17U) ^ dg_rotr32(w[i - 2],  19U) ^ (w[i - 2]  >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    for (i = 0; i < 64; i++) {
        dg_hash_u32 S1  = dg_rotr32(e, 6U) ^ dg_rotr32(e, 11U) ^ dg_rotr32(e, 25U);
        dg_hash_u32 ch  = (e & f) ^ ((~e) & g);
        dg_hash_u32 t1  = h + S1 + ch + g_sha256_k[i] + w[i];
        dg_hash_u32 S0  = dg_rotr32(a, 2U) ^ dg_rotr32(a, 13U) ^ dg_rotr32(a, 22U);
        dg_hash_u32 maj = (a & b) ^ (a & c) ^ (b & c);
        dg_hash_u32 t2  = S0 + maj;

        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }

    ctx->state[0] += a;
    ctx->state[1] += b;
    ctx->state[2] += c;
    ctx->state[3] += d;
    ctx->state[4] += e;
    ctx->state[5] += f;
    ctx->state[6] += g;
    ctx->state[7] += h;
}

void EXPORT dg_sha256_init(dg_sha256_ctx *ctx)
{
    int i;

    if (ctx == NULL) {
        return;
    }
    if (!g_sha256_ready) {
        dg_sha256_init_tables();
    }
    for (i = 0; i < 8; i++) {
        ctx->state[i] = g_sha256_iv[i];
    }
    ctx->bit_count = 0;
    ctx->buf_len   = 0;
}

void EXPORT dg_sha256_update(dg_sha256_ctx *ctx, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    size_t pos = 0;

    if (ctx == NULL || (p == NULL && len > 0)) {
        return;
    }
    ctx->bit_count += (dg_hash_u64)len * (dg_hash_u64)8;

    if (ctx->buf_len > 0) {
        size_t need = 64 - ctx->buf_len;
        if (len < need) {
            memcpy(ctx->buf + ctx->buf_len, p, len);
            ctx->buf_len += len;
            return;
        }
        memcpy(ctx->buf + ctx->buf_len, p, need);
        dg_sha256_compress(ctx, ctx->buf);
        ctx->buf_len = 0;
        pos = need;
    }

    while (pos + 64 <= len) {
        dg_sha256_compress(ctx, p + pos);
        pos += 64;
    }

    if (pos < len) {
        ctx->buf_len = len - pos;
        memcpy(ctx->buf, p + pos, ctx->buf_len);
    }
}

void EXPORT dg_sha256_final(dg_sha256_ctx *ctx, unsigned char out[DG_SHA256_DIGEST_LEN])
{
    unsigned char len_bytes[8];
    size_t i;

    if (ctx == NULL || out == NULL) {
        return;
    }
    dg_store_be64(len_bytes, ctx->bit_count);

    ctx->buf[ctx->buf_len++] = 0x80U;
    if (ctx->buf_len > 56) {
        memset(ctx->buf + ctx->buf_len, 0, 64 - ctx->buf_len);
        dg_sha256_compress(ctx, ctx->buf);
        ctx->buf_len = 0;
    }
    memset(ctx->buf + ctx->buf_len, 0, 56 - ctx->buf_len);
    memcpy(ctx->buf + 56, len_bytes, 8);
    dg_sha256_compress(ctx, ctx->buf);

    for (i = 0; i < 8; i++) {
        dg_store_be32(out + i * 4, ctx->state[i]);
    }
    memset(ctx, 0, sizeof(*ctx));
}

void EXPORT dg_sha256(const void *data, size_t len, unsigned char out[DG_SHA256_DIGEST_LEN])
{
    dg_sha256_ctx ctx;
    dg_sha256_init(&ctx);
    dg_sha256_update(&ctx, data, len);
    dg_sha256_final(&ctx, out);
}

void EXPORT dg_sha256_hex(const void *data, size_t len, char out_hex[DG_SHA256_HEX_LEN])
{
    unsigned char raw[DG_SHA256_DIGEST_LEN];
    dg_sha256(data, len, raw);
    dg_hash_to_hex(raw, DG_SHA256_DIGEST_LEN, out_hex, 0);
}

void EXPORT dg_hmac_sha256(const void *key, size_t key_len,
                           const void *data, size_t data_len,
                           unsigned char out[DG_SHA256_DIGEST_LEN])
{
    unsigned char kblock[64];
    unsigned char ipad[64];
    unsigned char opad[64];
    unsigned char inner_hash[DG_SHA256_DIGEST_LEN];
    dg_sha256_ctx ctx;
    size_t i;

    if (out == NULL) {
        return;
    }
    memset(kblock, 0, sizeof(kblock));
    if (key != NULL && key_len > 0) {
        if (key_len > 64) {
            dg_sha256(key, key_len, kblock);
        } else {
            memcpy(kblock, key, key_len);
        }
    }

    for (i = 0; i < 64; i++) {
        ipad[i] = (unsigned char)(kblock[i] ^ 0x36U);
        opad[i] = (unsigned char)(kblock[i] ^ 0x5CU);
    }

    dg_sha256_init(&ctx);
    dg_sha256_update(&ctx, ipad, 64);
    if (data != NULL && data_len > 0) {
        dg_sha256_update(&ctx, data, data_len);
    }
    dg_sha256_final(&ctx, inner_hash);

    dg_sha256_init(&ctx);
    dg_sha256_update(&ctx, opad, 64);
    dg_sha256_update(&ctx, inner_hash, DG_SHA256_DIGEST_LEN);
    dg_sha256_final(&ctx, out);

    memset(kblock, 0, sizeof(kblock));
    memset(ipad, 0, sizeof(ipad));
    memset(opad, 0, sizeof(opad));
    memset(inner_hash, 0, sizeof(inner_hash));
}

void EXPORT dg_hmac_sha256_hex(const void *key, size_t key_len,
                               const void *data, size_t data_len,
                               char out_hex[DG_SHA256_HEX_LEN])
{
    unsigned char raw[DG_SHA256_DIGEST_LEN];
    dg_hmac_sha256(key, key_len, data, data_len, raw);
    dg_hash_to_hex(raw, DG_SHA256_DIGEST_LEN, out_hex, 0);
}

/* =========================================================================
 * OS-Seeded SHA-256 Entropy Pool & Salted GUID / UUID Generator
 * ========================================================================= */
static unsigned char g_rng_pool[DG_SHA256_DIGEST_LEN];
static dg_hash_u64   g_rng_counter = 0;
static int           g_rng_seeded  = 0;

static void dg_collect_os_entropy(unsigned char out[32])
{
    dg_sha256_ctx ctx;
    dg_dt_u64 t_us;
    time_t now_t;
    unsigned char os_raw[32];
    int got_os = 0;

    memset(os_raw, 0, sizeof(os_raw));

#if defined(_WIN32) || defined(_WIN64)
    {
        typedef unsigned char (WINAPI *rtl_gen_rand_fn)(void *, unsigned long);
        HMODULE hmod = LoadLibraryA("advapi32.dll");
        if (hmod != NULL) {
            FARPROC proc = GetProcAddress(hmod, "SystemFunction036");
            if (proc != NULL) {
                rtl_gen_rand_fn pfn;
                memcpy(&pfn, &proc, sizeof(pfn));
                if (pfn(os_raw, (unsigned long)sizeof(os_raw))) {
                    got_os = 1;
                }
            }
            FreeLibrary(hmod);
        }
    }
#else
    {
        FILE *fp = fopen("/dev/urandom", "rb");
        if (fp != NULL) {
            if (fread(os_raw, 1, sizeof(os_raw), fp) == sizeof(os_raw)) {
                got_os = 1;
            }
            fclose(fp);
        }
    }
#endif

    dg_sha256_init(&ctx);
    dg_sha256_update(&ctx, os_raw, sizeof(os_raw));

    t_us  = dg_dt_tick_us64();
    now_t = time(NULL);
    dg_sha256_update(&ctx, &t_us,  sizeof(t_us));
    dg_sha256_update(&ctx, &now_t, sizeof(now_t));
    dg_sha256_update(&ctx, &got_os, sizeof(got_os));

#if defined(_WIN32) || defined(_WIN64)
    {
        DWORD pid = GetCurrentProcessId();
        DWORD tid = GetCurrentThreadId();
        dg_sha256_update(&ctx, &pid, sizeof(pid));
        dg_sha256_update(&ctx, &tid, sizeof(tid));
    }
#else
    {
        unsigned long pid = (unsigned long)getpid();
        dg_sha256_update(&ctx, &pid, sizeof(pid));
    }
#endif
    {
        void *stack_addr = (void *)&ctx;
        dg_sha256_update(&ctx, &stack_addr, sizeof(stack_addr));
    }
    dg_sha256_final(&ctx, out);
}

static void dg_rng_ensure_seeded(void)
{
    if (!g_rng_seeded) {
        dg_collect_os_entropy(g_rng_pool);
        g_rng_counter = 1;
        g_rng_seeded  = 1;
    }
}

void EXPORT dg_guid_seed(dg_hash_u64 seed)
{
    dg_sha256_ctx ctx;
    unsigned char sbuf[8];

    dg_store_le64(sbuf, seed);
    dg_sha256_init(&ctx);
    dg_sha256_update(&ctx, "DG_GUID_SEED_V1", 15);
    dg_sha256_update(&ctx, sbuf, sizeof(sbuf));
    dg_sha256_final(&ctx, g_rng_pool);
    g_rng_counter = 1;
    g_rng_seeded  = 1;
}

int EXPORT dg_rand_bytes(void *out, size_t len, const char *salt)
{
    unsigned char *dst = (unsigned char *)out;
    size_t pos = 0;
    size_t salt_len = (salt != NULL) ? strlen(salt) : 0;

    if (dst == NULL && len > 0) {
        return -1;
    }
    dg_rng_ensure_seeded();

    while (pos < len) {
        dg_sha256_ctx ctx;
        unsigned char ctr_buf[8];
        unsigned char tick_buf[8];
        unsigned char digest[DG_SHA256_DIGEST_LEN];
        size_t take;

        g_rng_counter++;
        dg_store_le64(ctr_buf,  g_rng_counter);
        dg_store_le64(tick_buf, (dg_hash_u64)dg_dt_tick_us64());

        dg_sha256_init(&ctx);
        dg_sha256_update(&ctx, g_rng_pool, DG_SHA256_DIGEST_LEN);
        dg_sha256_update(&ctx, ctr_buf,  8);
        dg_sha256_update(&ctx, tick_buf, 8);
        if (salt != NULL && salt_len > 0) {
            dg_sha256_update(&ctx, salt, salt_len);
        }
        dg_sha256_final(&ctx, digest);

        /* Stir pool forward (forward secrecy) and emit remaining 16 bytes */
        dg_sha256_init(&ctx);
        dg_sha256_update(&ctx, digest, 16);
        dg_sha256_update(&ctx, g_rng_pool, DG_SHA256_DIGEST_LEN);
        dg_sha256_final(&ctx, g_rng_pool);

        take = len - pos;
        if (take > 16) {
            take = 16;
        }
        memcpy(dst + pos, digest + 16, take);
        pos += take;
    }
    return 0;
}

int EXPORT dg_guid_generate(dg_guid *out, const char *salt)
{
    if (out == NULL) {
        return -1;
    }
    if (dg_rand_bytes(out->bytes, 16, salt) != 0) {
        return -1;
    }
    /* Stamp RFC-4122 Version 4 (random) and Variant 1 (10xxxxxx) bits */
    out->bytes[6] = (unsigned char)((out->bytes[6] & 0x0FU) | 0x40U);
    out->bytes[8] = (unsigned char)((out->bytes[8] & 0x3FU) | 0x80U);
    return 0;
}

int EXPORT dg_guid_from_name(dg_guid *out, const char *salt, const char *name)
{
    dg_sha256_ctx ctx;
    unsigned char digest[DG_SHA256_DIGEST_LEN];

    if (out == NULL || name == NULL) {
        return -1;
    }
    dg_sha256_init(&ctx);
    dg_sha256_update(&ctx, "DG_NAME_GUID:", 13);
    if (salt != NULL) {
        dg_sha256_update(&ctx, salt, strlen(salt));
    }
    dg_sha256_update(&ctx, ":", 1);
    dg_sha256_update(&ctx, name, strlen(name));
    dg_sha256_final(&ctx, digest);

    memcpy(out->bytes, digest, 16);
    /* Stamp RFC-4122 Version 5 (name-based) and Variant 1 bits */
    out->bytes[6] = (unsigned char)((out->bytes[6] & 0x0FU) | 0x50U);
    out->bytes[8] = (unsigned char)((out->bytes[8] & 0x3FU) | 0x80U);
    return 0;
}

size_t EXPORT dg_guid_format(const dg_guid *g, char *buf, size_t cap, int flags)
{
    const char *digits = (flags & DG_GUID_FMT_UPPER) ? "0123456789ABCDEF" : "0123456789abcdef";
    int braced = (flags & DG_GUID_FMT_BRACES) ? 1 : 0;
    size_t need = braced ? (size_t)DG_GUID_BRACED_LEN : (size_t)DG_GUID_STR_LEN;
    size_t pos = 0;
    size_t i;

    if (g == NULL || buf == NULL || cap < need) {
        return 0;
    }

    if (braced) {
        buf[pos++] = '{';
    }
    for (i = 0; i < 16; i++) {
        if (i == 4 || i == 6 || i == 8 || i == 10) {
            buf[pos++] = '-';
        }
        buf[pos++] = digits[(g->bytes[i] >> 4) & 0x0FU];
        buf[pos++] = digits[g->bytes[i] & 0x0FU];
    }
    if (braced) {
        buf[pos++] = '}';
    }
    buf[pos] = '\0';
    return pos;
}

int EXPORT dg_guid_parse(const char *str, dg_guid *out)
{
    size_t len;
    const char *p;
    size_t i;

    if (str == NULL || out == NULL) {
        return -1;
    }
    len = strlen(str);
    p   = str;
    if (len == 38 && p[0] == '{' && p[37] == '}') {
        p++;
        len = 36;
    }
    if (len != 36) {
        return -1;
    }
    if (p[8] != '-' || p[13] != '-' || p[18] != '-' || p[23] != '-') {
        return -1;
    }

    for (i = 0; i < 16; i++) {
        int hi;
        int lo;
        if (*p == '-') {
            p++;
        }
        hi = dg_hex_nibble(*p++);
        lo = dg_hex_nibble(*p++);
        if (hi < 0 || lo < 0) {
            return -1;
        }
        out->bytes[i] = (unsigned char)((hi << 4) | lo);
    }
    return 0;
}

int EXPORT dg_guid_compare(const dg_guid *a, const dg_guid *b)
{
    if (a == b) {
        return 0;
    }
    if (a == NULL) {
        return -1;
    }
    if (b == NULL) {
        return 1;
    }
    return memcmp(a->bytes, b->bytes, 16);
}

int EXPORT dg_guid_is_nil(const dg_guid *g)
{
    size_t i;

    if (g == NULL) {
        return 1;
    }
    for (i = 0; i < 16; i++) {
        if (g->bytes[i] != 0) {
            return 0;
        }
    }
    return 1;
}
