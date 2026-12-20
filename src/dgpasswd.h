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
 * @file dgpasswd.h
 * @brief Strict ANSI C89 cryptographic-entropy strong & phonetic easy-to-remember
 *        password generator module (narrow @c char and Unicode @c wchar_t).
 *
 * Powered by @c libdglib's OS-seeded SHA-256 entropy mixer (dg_rand_bytes() from
 * dghash.h) with unbiased rejection sampling (zero modulo bias) and secure stack
 * buffer scrubbing.
 *
 * Generates two complementary password styles in a single call (either output
 * buffer may be @c NULL if only one style is desired):
 *  - **Strong Chrome-like password**: High-entropy unambiguous ASCII password
 *    combining uppercase letters, lowercase letters, digits, and web-safe symbols
 *    with guaranteed character-class coverage and Fisher-Yates shuffling.
 *  - **Easy-to-remember phonetic password**: Pronounceable syllable-composed
 *    password built from a curated built-in phonetic dictionary (e.g.
 *    @c "domobravodi", @c "galipaanteo"), optionally salted at syllable
 *    boundaries with an uppercase letter, a digit, and a symbol.
 */

#ifndef DGPASSWD_H
#define DGPASSWD_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dgpasswd_flags Easy-Password Salt Flags
 * @{
 */
#define DG_PASSWD_SALT_NONE   0x00 /**< Pure lowercase phonetic password (no salting). */
#define DG_PASSWD_SALT_ALL    0x01 /**< Salt with uppercase letter, digit, and symbol (boolean @c 1). */
#define DG_PASSWD_SALT_UPPER  0x02 /**< Capitalize one syllable/character in the phonetic password. */
#define DG_PASSWD_SALT_DIGIT  0x04 /**< Insert one random digit (@c '0'-@c '9') at a syllable boundary. */
#define DG_PASSWD_SALT_SYMBOL 0x08 /**< Insert one random symbol (@c "!@#$%&*+-_=?") at a syllable boundary. */
/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Generate a strong Chrome-like password and/or an easy-to-remember
 *        phonetic password into caller-supplied narrow (@c char) buffers.
 *
 * Both @p strongbuf_len and @p easybuf_len specify total buffer capacities in
 * characters **including** the terminating NUL byte (@c '\0'). For example,
 * passing @c strongbuf_len = 16 produces a 15-character strong password plus
 * NUL terminator.
 *
 * Either @p strongbuf (with @p strongbuf_len) or @p easybuf (with
 * @p easybuf_len) may be @c NULL or @c 0 to skip generating that variant.
 *
 * Salt control (@p easypwd_salt):
 *  - @c 0 (::DG_PASSWD_SALT_NONE): Pure lowercase phonetic password
 *    (e.g. @c "domobravodi", @c "galipaanteo").
 *  - @c 1 (::DG_PASSWD_SALT_ALL): Applies all three salt classes (uppercase
 *    letter, symbol, and digit) cleanly at syllable boundaries.
 *  - Bitwise OR of ::DG_PASSWD_SALT_UPPER, ::DG_PASSWD_SALT_DIGIT, and/or
 *    ::DG_PASSWD_SALT_SYMBOL: Applies only the selected salt classes.
 *
 * @param strongbuf     Output buffer for the strong password (may be @c NULL).
 * @param strongbuf_len Capacity of @p strongbuf in @c char units (including NUL).
 * @param easybuf       Output buffer for the phonetic easy password (may be @c NULL).
 * @param easybuf_len   Capacity of @p easybuf in @c char units (including NUL).
 * @param easypwd_salt  Salt flag or bitmask for the easy password.
 */
void EXPORT dg_password_generate(char *strongbuf, const size_t strongbuf_len,
                                 char *easybuf, const size_t easybuf_len,
                                 const int easypwd_salt);

/**
 * @brief Wide-character (@c wchar_t) counterpart to dg_password_generate().
 *
 * Generates the same strong Chrome-like password and/or phonetic easy-to-remember
 * password into caller-supplied @c wchar_t buffers (NUL-terminated with @c L'\0').
 *
 * @param strongbuf     Output wide buffer for the strong password (may be @c NULL).
 * @param strongbuf_len Capacity of @p strongbuf in @c wchar_t units (including NUL).
 * @param easybuf       Output wide buffer for the phonetic easy password (may be @c NULL).
 * @param easybuf_len   Capacity of @p easybuf in @c wchar_t units (including NUL).
 * @param easypwd_salt  Salt flag or bitmask for the easy password.
 */
void EXPORT dg_password_generate_w(wchar_t *strongbuf, const size_t strongbuf_len,
                                   wchar_t *easybuf, const size_t easybuf_len,
                                   const int easypwd_salt);

/**
 * @brief Estimate the password pool entropy in bits for a narrow C string.
 *
 * Computes @c length * log2(pool_size) based on the active character classes
 * present in @p pwd (lowercase, uppercase, digits, ASCII punctuation/symbols,
 * and whitespace/extended bytes).
 *
 * @param pwd NUL-terminated password string (NULL or empty returns @c 0.0).
 * @return Estimated entropy in bits.
 */
double EXPORT dg_password_entropy(const char *pwd);

/**
 * @brief Wide-character (@c wchar_t) counterpart to dg_password_entropy().
 *
 * @param pwd NUL-terminated wide password string (NULL or empty returns @c 0.0).
 * @return Estimated entropy in bits.
 */
double EXPORT dg_password_entropy_w(const wchar_t *pwd);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_dgpasswd.c
 * Beginner walkthrough demonstrating strong Chrome-like and phonetic password generation (narrow & @c _w).
 */
#endif /* DGPASSWD_H */
