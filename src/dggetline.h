/******************************************************************************
 * MIT License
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
 * @file dggetline.h
 * @brief Portable strict ANSI C89 @c getline / @c getdelim replacement with
 *        pooled @c sbuf streaming and Unicode @c wchar_t support.
 *
 * Features:
 *  - POSIX-compatible dg_getline() and dg_getdelim() supporting arbitrarily
 *    long lines and embedded NUL bytes, with Autoconf-friendly fallback macros
 *    (`#ifndef HAVE_GETLINE` / `HAVE_GETDELIM`).
 *  - High-performance dg_getline_to_sbuf() / dg_getdelim_to_sbuf() writing
 *    directly into a slab-pooled ::sbuf buffer (zero heap allocations per line
 *    for lines fitting within @c SBUF_POOL_BUF_SIZE, automatic transparent heap
 *    promotion for longer lines).
 *  - Win32-friendly Unicode dg_getline_w() / dg_getdelim_w() decoding UTF-8
 *    streams directly into @c wchar_t (UTF-16 with surrogate pairs on Windows,
 *    UTF-32 on Unix/Linux) with zero @c <wchar.h> or locale dependency.
 */

#ifndef DGGETLINE_H
#define DGGETLINE_H

#include "libdglib.h"
#include "sbuf.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  define EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Read a delimited record from @p stream into a dynamically resized buffer.
 *
 * POSIX @c getdelim() replacement. Reads bytes from @p stream up to and
 * including @p delim (or EOF), preserving any embedded NUL bytes and appending
 * a terminating @c '\\0'.
 *
 * If @p *lineptr is @c NULL or @p *n is @c 0, an initial buffer is allocated
 * automatically. Reusing the same @p lineptr and @p n across calls avoids
 * repeated heap allocations. Release @p *lineptr with dg_getline_free() (or
 * @c free() when using standard allocator).
 *
 * @param lineptr Address of pointer to output buffer (must not be @c NULL).
 * @param n       Address of current buffer capacity in bytes (must not be @c NULL).
 * @param delim   Delimiter byte value (converted to @c unsigned @c char).
 * @param stream  Input stdio stream (must not be @c NULL).
 * @return Number of bytes read (including @p delim if found, excluding trailing
 *         NUL), or @c -1 on EOF before any byte is read, I/O error, or OOM.
 */
ssize_t EXPORT dg_getdelim(char **lineptr, size_t *n, int delim, FILE *stream);

/**
 * @brief Read an entire line (up to and including @c '\\n') from @p stream.
 *
 * POSIX @c getline() replacement equivalent to
 * @c dg_getdelim(lineptr, @c n, @c '\\n', @c stream).
 *
 * @param lineptr Address of pointer to output buffer (must not be @c NULL).
 * @param n       Address of current buffer capacity in bytes (must not be @c NULL).
 * @param stream  Input stdio stream (must not be @c NULL).
 * @return Number of bytes read (excluding trailing NUL), or @c -1 on EOF/error.
 */
ssize_t EXPORT dg_getline(char **lineptr, size_t *n, FILE *stream);

/**
 * @brief Read a delimited record from @p stream directly into a pooled ::sbuf.
 *
 * Clears @p out first so reusing the same ::sbuf across a loop keeps lines
 * shorter than @c SBUF_POOL_BUF_SIZE inside the slab memory pool with zero
 * per-line heap allocations, transparently promoting to heap via
 * sbuf_reserve() only when a line exceeds current capacity.
 *
 * Embedded NUL bytes are preserved; @c out->len reflects the exact byte count
 * read and @c out->data[out->len] is always @c '\\0'.
 *
 * @param out    Initialized target ::sbuf (must not be @c NULL).
 * @param delim  Delimiter byte value (converted to @c unsigned @c char).
 * @param stream Input stdio stream (must not be @c NULL).
 * @return Number of bytes read (equals @c out->len), or @c -1 on EOF before
 *         any byte is read, I/O error, or allocation failure.
 */
ssize_t EXPORT dg_getdelim_to_sbuf(sbuf *out, int delim, FILE *stream);

/**
 * @brief Read a full line (up to and including @c '\\n') directly into a pooled ::sbuf.
 *
 * Equivalent to @c dg_getdelim_to_sbuf(out, @c '\\n', @c stream).
 * Not remapped by compatibility macros.
 *
 * @param out    Initialized target ::sbuf (must not be @c NULL).
 * @param stream Input stdio stream (must not be @c NULL).
 * @return Number of bytes read (equals @c out->len), or @c -1 on EOF/error.
 */
ssize_t EXPORT dg_getline_to_sbuf(sbuf *out, FILE *stream);

/**
 * @brief Read a delimited Unicode record from a UTF-8 @p stream into @c wchar_t.
 *
 * Decodes UTF-8 bytes directly from @p stream without requiring @c <wchar.h>
 * or locale configuration (never conflicts with byte-oriented stdio streams).
 * On Windows (@c sizeof(wchar_t) == 2), supplementary Unicode scalars
 * (U+10000..U+10FFFF) are encoded as UTF-16 surrogate pairs; on Unix/Linux
 * (@c sizeof(wchar_t) == 4), they are stored directly as UTF-32 code points.
 * Malformed UTF-8 bytes are replaced with @c U+FFFD without swallowing a
 * following delimiter byte.
 *
 * @param lineptr Address of pointer to wide output buffer (must not be @c NULL).
 * @param n       Address of current capacity in @c wchar_t units (must not be @c NULL).
 * @param delim   Wide delimiter character (e.g. @c L'\\n').
 * @param stream  Input stdio stream (must not be @c NULL).
 * @return Number of @c wchar_t units written (excluding trailing @c L'\\0'),
 *         or @c -1 on EOF before any character is read, I/O error, or OOM.
 */
ssize_t EXPORT dg_getdelim_w(wchar_t **lineptr, size_t *n, wchar_t delim, FILE *stream);

/**
 * @brief Read a full Unicode line from a UTF-8 @p stream into a @c wchar_t buffer.
 *
 * Win32-friendly wide-character counterpart to dg_getline(). Equivalent to
 * @c dg_getdelim_w(lineptr, @c n, @c L'\\n', @c stream). Not remapped by
 * compatibility macros.
 *
 * @param lineptr Address of pointer to wide output buffer (must not be @c NULL).
 * @param n       Address of current capacity in @c wchar_t units (must not be @c NULL).
 * @param stream  Input stdio stream (must not be @c NULL).
 * @return Number of @c wchar_t units written (excluding trailing @c L'\\0'),
 *         or @c -1 on EOF/error.
 */
ssize_t EXPORT dg_getline_w(wchar_t **lineptr, size_t *n, FILE *stream);

/**
 * @brief Release a buffer allocated by dg_getline(), dg_getdelim(),
 *        dg_getline_w(), or dg_getdelim_w().
 *
 * Safe across Windows DLL CRT boundaries; passing @c NULL is a no-op.
 *
 * @param ptr Pointer previously allocated by this module.
 */
void EXPORT dg_getline_free(void *ptr);

#ifdef __cplusplus
}
#endif

/* =========================================================================
 * Autoconf-friendly fallback macros (only getline / getdelim are remapped;
 * dg_getline_w and dg_getline_to_sbuf are intentionally NOT remapped).
 * Define DG_GETLINE_NO_COMPAT before including dggetline.h to disable.
 * ========================================================================= */
#ifndef DG_GETLINE_NO_COMPAT
#  ifndef HAVE_GETDELIM
/** @brief Fallback macro mapping POSIX @c getdelim() to dg_getdelim(). */
#    define getdelim dg_getdelim
#  endif
#  ifndef HAVE_GETLINE
/** @brief Fallback macro mapping POSIX @c getline() to dg_getline(). */
#    define getline  dg_getline
#  endif
#endif /* DG_GETLINE_NO_COMPAT */


/**
 * @example sample_dggetline.c
 * Beginner walkthrough and benchmark for the @c dggetline module.
 */
#endif /* DGGETLINE_H */
