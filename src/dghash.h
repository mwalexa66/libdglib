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
 * @file dghash.h
 * @brief Unified strict ANSI C89 checksum, cryptographic hash, HMAC, PRNG,
 *        and salted GUID/UUID generator module.
 *
 * Combines in a single zero-dependency module:
 *  - **Checksums & fast hashes**: IEEE 802.3 CRC-32, Adler-32, FNV-1a (32/64).
 *  - **Cryptographic digests**: streaming & one-shot MD5 (128-bit),
 *    SHA-1 (160-bit), SHA-256 (256-bit), and HMAC-SHA256.
 *  - **Digest helpers**: hex encoding/decoding and constant-time equality.
 *  - **GUID / UUID generator**: RFC-4122 Version 4 GUID generation driven by
 *    an OS-seeded RNG mixed with an optional user @p salt string (may be NULL),
 *    plus formatting (with optional @c {braces} and uppercase), parsing, and
 *    comparison.
 */

#ifndef DGHASH_H
#define DGHASH_H

#include "libdglib.h"
#include <stddef.h>
#include <limits.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  include <stdint.h>
#endif

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dghash_types Exact-Width Types, Digest Lengths & GUID Flags
 * @{
 */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
typedef uint32_t dg_hash_u32; /**< Unsigned 32-bit integer. */
typedef uint64_t dg_hash_u64; /**< Unsigned 64-bit integer. */
#elif defined(_MSC_VER) && _MSC_VER >= 1300
typedef unsigned __int32 dg_hash_u32; /**< Unsigned 32-bit integer (MSVC). */
typedef unsigned __int64 dg_hash_u64; /**< Unsigned 64-bit integer (MSVC). */
#else
#  if UINT_MAX == 0xFFFFFFFFUL
typedef unsigned int  dg_hash_u32; /**< Unsigned 32-bit integer. */
#  else
typedef unsigned long dg_hash_u32; /**< Unsigned 32-bit integer. */
#  endif
#  if defined(ULONG_MAX) && (ULONG_MAX > 0xFFFFFFFFUL)
typedef unsigned long dg_hash_u64; /**< Unsigned 64-bit integer (LP64). */
#  elif defined(__GNUC__)
__extension__ typedef unsigned long long dg_hash_u64; /**< Unsigned 64-bit integer (GCC). */
#  else
typedef unsigned long dg_hash_u64; /**< Fallback unsigned integer. */
#  endif
#endif

#define DG_MD5_DIGEST_LEN      16 /**< MD5 binary digest length in bytes. */
#define DG_MD5_HEX_LEN         33 /**< MD5 hex string buffer size (32 + NUL). */
#define DG_SHA1_DIGEST_LEN     20 /**< SHA-1 binary digest length in bytes. */
#define DG_SHA1_HEX_LEN        41 /**< SHA-1 hex string buffer size (40 + NUL). */
#define DG_SHA256_DIGEST_LEN   32 /**< SHA-256 binary digest length in bytes. */
#define DG_SHA256_HEX_LEN      65 /**< SHA-256 hex string buffer size (64 + NUL). */

#define DG_GUID_STR_LEN        37 /**< Bare UUID string capacity (36 + NUL). */
#define DG_GUID_BRACED_LEN     39 /**< Braced {UUID} string capacity (38 + NUL). */

#define DG_GUID_FMT_LOWER      0  /**< Format GUID in lowercase without braces. */
#define DG_GUID_FMT_UPPER      1  /**< Format GUID hex digits in uppercase. */
#define DG_GUID_FMT_BRACES     2  /**< Wrap formatted GUID in curly braces @c {...}. */
/** @} */

/**
 * @struct dg_md5_ctx
 * @brief Streaming MD5 digest state.
 */
typedef struct dg_md5_ctx {
    dg_hash_u32   state[4];   /**< Running 128-bit digest state (A, B, C, D). */
    dg_hash_u64   bit_count;  /**< Total input bits processed so far. */
    unsigned char buf[64];    /**< Partial 512-bit input block buffer. */
    size_t        buf_len;    /**< Bytes currently queued in @c buf. */
} dg_md5_ctx;

/**
 * @struct dg_sha1_ctx
 * @brief Streaming SHA-1 digest state.
 */
typedef struct dg_sha1_ctx {
    dg_hash_u32   state[5];   /**< Running 160-bit digest state (H0..H4). */
    dg_hash_u64   bit_count;  /**< Total input bits processed so far. */
    unsigned char buf[64];    /**< Partial 512-bit input block buffer. */
    size_t        buf_len;    /**< Bytes currently queued in @c buf. */
} dg_sha1_ctx;

/**
 * @struct dg_sha256_ctx
 * @brief Streaming SHA-256 digest state.
 */
typedef struct dg_sha256_ctx {
    dg_hash_u32   state[8];   /**< Running 256-bit digest state (H0..H7). */
    dg_hash_u64   bit_count;  /**< Total input bits processed so far. */
    unsigned char buf[64];    /**< Partial 512-bit input block buffer. */
    size_t        buf_len;    /**< Bytes currently queued in @c buf. */
} dg_sha256_ctx;

/**
 * @struct dg_guid
 * @brief 128-bit universally unique identifier (RFC-4122 byte layout).
 */
typedef struct dg_guid {
    unsigned char bytes[16]; /**< Raw 16-byte GUID value (big-endian RFC-4122 order). */
} dg_guid;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Non-cryptographic checksums & fast hashes (CRC-32, Adler-32, FNV-1a)
 * ========================================================================= */

/** @brief Update a running IEEE 802.3 CRC-32 checksum (pass @c 0 as initial @p crc). */
dg_hash_u32 EXPORT dg_crc32_update(dg_hash_u32 crc, const void *data, size_t len);

/** @brief Compute one-shot IEEE 802.3 CRC-32 over @p data of length @p len. */
dg_hash_u32 EXPORT dg_crc32(const void *data, size_t len);

/** @brief Update a running Adler-32 checksum (pass @c 1 as initial @p adler). */
dg_hash_u32 EXPORT dg_adler32_update(dg_hash_u32 adler, const void *data, size_t len);

/** @brief Compute one-shot Adler-32 over @p data of length @p len. */
dg_hash_u32 EXPORT dg_adler32(const void *data, size_t len);

/** @brief Compute 32-bit FNV-1a hash over @p data of length @p len. */
dg_hash_u32 EXPORT dg_fnv1a_32(const void *data, size_t len);

/** @brief Compute 64-bit FNV-1a hash over @p data of length @p len. */
dg_hash_u64 EXPORT dg_fnv1a_64(const void *data, size_t len);

/* =========================================================================
 * MD5 (128-bit)
 * ========================================================================= */

/** @brief Initialize a streaming MD5 context. */
void EXPORT dg_md5_init(dg_md5_ctx *ctx);

/** @brief Feed @p len bytes from @p data into a streaming MD5 context. */
void EXPORT dg_md5_update(dg_md5_ctx *ctx, const void *data, size_t len);

/** @brief Finalize MD5 context and write 16-byte digest into @p out. */
void EXPORT dg_md5_final(dg_md5_ctx *ctx, unsigned char out[DG_MD5_DIGEST_LEN]);

/** @brief One-shot MD5 binary digest. */
void EXPORT dg_md5(const void *data, size_t len, unsigned char out[DG_MD5_DIGEST_LEN]);

/** @brief One-shot MD5 lowercase hexadecimal digest (writes 32 chars + NUL). */
void EXPORT dg_md5_hex(const void *data, size_t len, char out_hex[DG_MD5_HEX_LEN]);

/* =========================================================================
 * SHA-1 (160-bit)
 * ========================================================================= */

/** @brief Initialize a streaming SHA-1 context. */
void EXPORT dg_sha1_init(dg_sha1_ctx *ctx);

/** @brief Feed @p len bytes from @p data into a streaming SHA-1 context. */
void EXPORT dg_sha1_update(dg_sha1_ctx *ctx, const void *data, size_t len);

/** @brief Finalize SHA-1 context and write 20-byte digest into @p out. */
void EXPORT dg_sha1_final(dg_sha1_ctx *ctx, unsigned char out[DG_SHA1_DIGEST_LEN]);

/** @brief One-shot SHA-1 binary digest. */
void EXPORT dg_sha1(const void *data, size_t len, unsigned char out[DG_SHA1_DIGEST_LEN]);

/** @brief One-shot SHA-1 lowercase hexadecimal digest (writes 40 chars + NUL). */
void EXPORT dg_sha1_hex(const void *data, size_t len, char out_hex[DG_SHA1_HEX_LEN]);

/* =========================================================================
 * SHA-256 (256-bit) & HMAC-SHA256
 * ========================================================================= */

/** @brief Initialize a streaming SHA-256 context. */
void EXPORT dg_sha256_init(dg_sha256_ctx *ctx);

/** @brief Feed @p len bytes from @p data into a streaming SHA-256 context. */
void EXPORT dg_sha256_update(dg_sha256_ctx *ctx, const void *data, size_t len);

/** @brief Finalize SHA-256 context and write 32-byte digest into @p out. */
void EXPORT dg_sha256_final(dg_sha256_ctx *ctx, unsigned char out[DG_SHA256_DIGEST_LEN]);

/** @brief One-shot SHA-256 binary digest. */
void EXPORT dg_sha256(const void *data, size_t len, unsigned char out[DG_SHA256_DIGEST_LEN]);

/** @brief One-shot SHA-256 lowercase hexadecimal digest (writes 64 chars + NUL). */
void EXPORT dg_sha256_hex(const void *data, size_t len, char out_hex[DG_SHA256_HEX_LEN]);

/**
 * @brief Compute HMAC-SHA256 authentication tag over (@p data, @p data_len).
 */
void EXPORT dg_hmac_sha256(const void *key, size_t key_len,
                           const void *data, size_t data_len,
                           unsigned char out[DG_SHA256_DIGEST_LEN]);

/**
 * @brief Compute HMAC-SHA256 and output a 64-char lowercase hex string (+ NUL).
 */
void EXPORT dg_hmac_sha256_hex(const void *key, size_t key_len,
                               const void *data, size_t data_len,
                               char out_hex[DG_SHA256_HEX_LEN]);

/* =========================================================================
 * Hex & constant-time comparison helpers
 * ========================================================================= */

/**
 * @brief Encode @p len binary bytes as NUL-terminated hex into @p out_hex
 *        (caller must provide at least @c 2*len + 1 bytes).
 */
void EXPORT dg_hash_to_hex(const unsigned char *bytes, size_t len,
                           char *out_hex, int uppercase);

/**
 * @brief Decode a hexadecimal string into up to @p max_len bytes.
 * @return Number of bytes decoded, or @c -1 on invalid hex or odd length.
 */
int EXPORT dg_hash_from_hex(const char *hex, unsigned char *out_bytes, size_t max_len);

/**
 * @brief Compare two equal-length byte buffers in constant time.
 * @return @c 1 if equal, @c 0 if different or NULL.
 */
int EXPORT dg_hash_consttime_eq(const void *a, const void *b, size_t len);

/* =========================================================================
 * Random Number & Salted GUID / UUID Generator
 * ========================================================================= */

/**
 * @brief Seed or re-seed the internal GUID/PRNG entropy pool explicitly.
 *
 * Optional: the generator auto-seeds from OS entropy on first use. Calling
 * this allows deterministic test sequences or mixing extra caller entropy.
 *
 * @param seed 64-bit seed value (mixed with salt if provided).
 */
void EXPORT dg_guid_seed(dg_hash_u64 seed);

/**
 * @brief Fill @p out with @p len pseudorandom bytes mixed via SHA-256 + OS entropy.
 * @param out  Destination buffer.
 * @param len  Number of random bytes to produce.
 * @param salt Optional NUL-terminated salt string folded into the mixer (may be @c NULL).
 * @return @c 0 on success, or @c -1 on invalid arguments.
 */
int EXPORT dg_rand_bytes(void *out, size_t len, const char *salt);

/**
 * @brief Generate a random RFC-4122 Version 4 GUID using RNG + optional @p salt.
 *
 * Draws fresh bytes from the internal SHA-256-mixed RNG (auto-seeded from OS
 * entropy: Win32 @c SystemFunction036 / high-res timers or POSIX @c /dev/urandom)
 * and, when @p salt is non-NULL, folds @p salt into the entropy mixer before
 * stamping RFC-4122 Version 4 and Variant 1 bits.
 *
 * @param out  Output ::dg_guid (must not be @c NULL).
 * @param salt Optional NUL-terminated caller salt string (may be @c NULL).
 * @return @c 0 on success, or @c -1 if @p out is @c NULL.
 */
int EXPORT dg_guid_generate(dg_guid *out, const char *salt);

/**
 * @brief Generate a deterministic GUID from a caller-supplied @p salt / name via SHA-256.
 *
 * Produces a repeatable RFC-4122-formatted GUID for identical (@p salt, @p name)
 * inputs (useful for reproducible content-addressed identifiers).
 *
 * @param out  Output ::dg_guid (must not be @c NULL).
 * @param salt Optional namespace/salt string (may be @c NULL).
 * @param name Input name/key string (must not be @c NULL).
 * @return @c 0 on success, or @c -1 on invalid arguments.
 */
int EXPORT dg_guid_from_name(dg_guid *out, const char *salt, const char *name);

/**
 * @brief Format @p g into @p buf as @c xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx
 *        (or @c {...} when ::DG_GUID_FMT_BRACES is set).
 *
 * @param g     Input ::dg_guid.
 * @param buf   Output character buffer (at least 37 bytes bare, 39 bytes braced).
 * @param cap   Capacity of @p buf in bytes.
 * @param flags Bitmask of ::DG_GUID_FMT_LOWER, ::DG_GUID_FMT_UPPER, ::DG_GUID_FMT_BRACES.
 * @return Number of characters written (excluding NUL), or @c 0 on error/small buffer.
 */
size_t EXPORT dg_guid_format(const dg_guid *g, char *buf, size_t cap, int flags);

/**
 * @brief Parse a GUID string (with or without enclosing @c {...}, any case) into @p out.
 * @return @c 0 on success, or @c -1 on invalid format.
 */
int EXPORT dg_guid_parse(const char *str, dg_guid *out);

/** @brief Lexicographically compare two ::dg_guid values (<0, 0, >0). */
int EXPORT dg_guid_compare(const dg_guid *a, const dg_guid *b);

/** @brief Return @c 1 if all 16 bytes of @p g are zero (or @p g is NULL), @c 0 otherwise. */
int EXPORT dg_guid_is_nil(const dg_guid *g);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dghash.c
 * Beginner walkthrough and benchmark for the unified @c dghash module
 */
#endif /* DGHASH_H */
