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
 *
 * dynamic string buffer header file (with embedded slab memory pool)
 ******************************************************************************/

/**
 * @file sbuf.h
 * @brief Dynamic NUL-terminated string and byte buffer backed by an embedded slab pool.
 */

#ifndef SBUF_H
#define SBUF_H

#include "libdglib.h"

#ifndef EXPORT
#define EXPORT
#endif

#if !defined(_SSIZE_T_DEFINED) && !defined(__ssize_t_defined) && !defined(_SSIZE_T) && !defined(_SSIZE_T_)
/**
 * @brief Signed size type used for index-returning search routines (-1 on miss).
 */
typedef ptrdiff_t ssize_t;
#define _SSIZE_T_DEFINED
#define __ssize_t_defined
#define _SSIZE_T
#define _SSIZE_T_
#endif

/**
 * @brief Threshold (in bytes, including NUL terminator) below which character
 *        buffers are served from the embedded fixed-block slab memory pool.
 */
#define SBUF_POOL_BUF_SIZE 256

/**
 * @struct sbuf
 * @brief Dynamic NUL-terminated string and byte buffer backed by an embedded
 *        slab memory pool for small allocations and heap fallback for large ones.
 */
typedef struct sbuf {
    char *data;              /**< Pointer to NUL-terminated character storage. */
    size_t len;              /**< Current payload length in bytes (excluding NUL). */
    size_t capacity;         /**< Total allocated buffer capacity in bytes. */
    unsigned char is_pooled; /**< Non-zero if data resides in the internal slab pool. */
} sbuf;

#ifdef __cplusplus
extern "C" {
#endif

/*
 * creation, clearance, destruction, and pool cleanup
 */

/**
 * @brief Allocate and initialize an empty string buffer.
 * @param initial_capacity Initial character capacity (excluding NUL terminator).
 *        Requests up to SBUF_POOL_BUF_SIZE - 1 bytes use the embedded slab pool.
 * @return Pointer to a newly initialized sbuf, or NULL on allocation failure
 *         or size overflow.
 * @note The embedded slab pools are not internally synchronized; synchronize
 *       externally if sharing across threads.
 */
sbuf EXPORT *sbuf_init(size_t initial_capacity);

/**
 * @brief Create a string buffer initialized from a NUL-terminated C string.
 * @param str Source C string (if NULL, returns an empty string buffer).
 * @return Newly allocated sbuf containing a copy of str, or NULL on failure.
 */
sbuf EXPORT *sbuf_from_cstr(const char *str);

/**
 * @brief Create a string buffer initialized from an arbitrary memory block.
 * @param data Pointer to source bytes (may contain embedded NULs).
 * @param len  Number of bytes to copy from data.
 * @return Newly allocated NUL-terminated sbuf, or NULL if (data == NULL && len > 0)
 *         or on allocation failure.
 */
sbuf EXPORT *sbuf_from_mem(const void *data, size_t len);

/**
 * @brief Create an independent deep copy of an existing string buffer.
 * @param sb Source string buffer to clone.
 * @return Newly allocated copy of sb, or NULL if sb is NULL or allocation fails.
 */
sbuf EXPORT *sbuf_clone(const sbuf *sb);

/**
 * @brief Extract a substring slice [pos, pos + len) into a new string buffer.
 * @param sb  Source string buffer.
 * @param pos Zero-based starting byte offset (must be <= sbuf_len(sb)).
 * @param len Maximum number of bytes to extract (clamped to available tail).
 * @return Newly allocated sbuf containing the slice, or NULL on invalid range
 *         or allocation failure.
 */
sbuf EXPORT *sbuf_substr(const sbuf *sb, size_t pos, size_t len);

/**
 * @brief Reset the string length to zero while retaining allocated capacity.
 * @param sb String buffer to clear (no-op if NULL).
 */
void EXPORT sbuf_clear(sbuf *sb);

/**
 * @brief Release a string buffer's character storage and return its header
 *        to the internal slab pool.
 * @param sb String buffer to destroy (no-op if NULL).
 */
void EXPORT sbuf_kill(sbuf *sb);

/**
 * @brief Free all backing slabs held by the internal header and buffer pools.
 * @warning Ensure all active sbuf instances have been destroyed with sbuf_kill()
 *          before calling this teardown routine.
 */
void EXPORT sbuf_pool_shutdown(void);

/*
 * capacity management
 */

/**
 * @brief Ensure capacity for at least @p additional bytes beyond current length.
 * @param sb         Target string buffer.
 * @param additional Number of extra bytes required (excluding NUL terminator).
 * @return 0 on success, or -1 if sb is NULL, size overflows, or allocation fails.
 */
int EXPORT sbuf_reserve(sbuf *sb, size_t additional);

/**
 * @brief Shrink heap capacity to fit current content, demoting back into the
 *        embedded slab pool when total size fits within SBUF_POOL_BUF_SIZE.
 * @param sb Target string buffer.
 * @return 0 on success, or -1 if sb is NULL or reallocation fails.
 */
int EXPORT sbuf_shrink_to_fit(sbuf *sb);

/*
 * appending and C89-safe formatted building
 */

/**
 * @brief Append a single character to the end of the buffer.
 * @param sb Target string buffer.
 * @param c  Character to append.
 * @return 0 on success, or -1 on error.
 */
int EXPORT sbuf_append_char(sbuf *sb, char c);

/**
 * @brief Append a NUL-terminated C string to the end of the buffer.
 * @param sb  Target string buffer.
 * @param str C string to append (no-op returning 0 if str is NULL and sb is valid).
 * @return 0 on success, or -1 if sb is NULL or allocation fails.
 */
int EXPORT sbuf_append_cstr(sbuf *sb, const char *str);

/**
 * @brief Append @p len raw bytes to the end of the buffer.
 * @param sb   Target string buffer.
 * @param data Source byte pointer (safe even if pointing inside sb itself).
 * @param len  Number of bytes to append.
 * @return 0 on success, or -1 on invalid arguments or allocation failure.
 */
int EXPORT sbuf_append_mem(sbuf *sb, const void *data, size_t len);

/**
 * @brief Append the contents of another sbuf to @p sb.
 * @param sb    Destination string buffer.
 * @param other Source string buffer (may alias sb).
 * @return 0 on success, or -1 if either pointer is NULL or allocation fails.
 */
int EXPORT sbuf_append_sbuf(sbuf *sb, const sbuf *other);

/**
 * @brief Format and append a signed base-10 long integer.
 * @param sb  Target string buffer.
 * @param val Signed integer value to format.
 * @return 0 on success, or -1 on error.
 */
int EXPORT sbuf_append_int(sbuf *sb, long val);

/**
 * @brief Format and append an unsigned base-10 long integer.
 * @param sb  Target string buffer.
 * @param val Unsigned integer value to format.
 * @return 0 on success, or -1 on error.
 */
int EXPORT sbuf_append_uint(sbuf *sb, unsigned long val);

/**
 * @brief Append formatted text using strict C89-safe format specifiers
 *        (%c, %s, %d, %i, %ld, %li, %u, %lu, %x, %lx, %X, %lX, %p, %%).
 * @param sb  Target string buffer.
 * @param fmt Format string.
 * @param ... Variadic format arguments matching @p fmt.
 * @return 0 on success, or -1 on invalid format specifier or allocation failure.
 */
int EXPORT sbuf_append_fmt(sbuf *sb, const char *fmt, ...);

/*
 * in-place mutation and slicing
 */

/**
 * @brief Insert a NUL-terminated C string at byte index @p pos.
 * @param sb  Target string buffer.
 * @param pos Insertion offset (0 <= pos <= sbuf_len(sb)).
 * @param str C string to insert (safe even if pointing inside sb itself).
 * @return 0 on success, or -1 on out-of-range position or allocation failure.
 */
int EXPORT sbuf_insert(sbuf *sb, size_t pos, const char *str);

/**
 * @brief Remove up to @p count bytes starting at byte index @p pos.
 * @param sb    Target string buffer.
 * @param pos   Starting offset (0 <= pos <= sbuf_len(sb)).
 * @param count Number of bytes to erase (clamped to available tail).
 * @return 0 on success, or -1 if sb is NULL or pos > sbuf_len(sb).
 */
int EXPORT sbuf_erase(sbuf *sb, size_t pos, size_t count);

/**
 * @brief Shorten the string buffer in-place to @p new_len bytes.
 * @param sb      Target string buffer (no-op if NULL or new_len >= sbuf_len(sb)).
 * @param new_len New string length in bytes.
 */
void EXPORT sbuf_truncate(sbuf *sb, size_t new_len);

/**
 * @brief Strip leading and trailing ASCII whitespace in-place.
 * @param sb Target string buffer (no-op if NULL or empty).
 */
void EXPORT sbuf_trim(sbuf *sb);

/**
 * @brief Strip leading ASCII whitespace in-place.
 * @param sb Target string buffer (no-op if NULL or empty).
 */
void EXPORT sbuf_left_trim(sbuf *sb);

/**
 * @brief Strip trailing ASCII whitespace in-place.
 * @param sb Target string buffer (no-op if NULL or empty).
 */
void EXPORT sbuf_right_trim(sbuf *sb);

/**
 * @brief Keep at most @p count leftmost bytes in-place (BASIC @c LEFT$).
 * @param sb    Target string buffer (no-op if NULL or count >= sbuf_len(sb)).
 * @param count Maximum number of leading bytes to retain.
 */
void EXPORT sbuf_left(sbuf *sb, size_t count);

/**
 * @brief Keep at most @p count rightmost bytes in-place (BASIC @c RIGHT$).
 * @param sb    Target string buffer (no-op if NULL or count >= sbuf_len(sb)).
 * @param count Maximum number of trailing bytes to retain.
 */
void EXPORT sbuf_right(sbuf *sb, size_t count);

/**
 * @brief Keep up to @p count bytes starting at 0-based @p start in-place (BASIC @c MID$).
 *
 * Clears @p sb to empty if @p start >= sbuf_len(sb) or @p count == 0.
 *
 * @param sb    Target string buffer (no-op if NULL).
 * @param start Zero-based starting byte offset.
 * @param count Maximum number of bytes to retain.
 */
void EXPORT sbuf_mid(sbuf *sb, size_t start, size_t count);

/**
 * @brief Left-justify @p sb in a field of @p spaces characters by padding trailing spaces.
 *
 * If sbuf_len(sb) >= @p spaces, the buffer is left unchanged and @c 0 is returned.
 *
 * @param sb     Target string buffer.
 * @param spaces Target total field width in bytes.
 * @return @c 0 on success, or @c -1 if @p sb is NULL or allocation fails.
 */
int EXPORT sbuf_left_justify(sbuf *sb, const size_t spaces);

/**
 * @brief Center @p sb in a field of @p spaces characters by padding spaces on both sides.
 *
 * When the total padding count is odd, the extra space is placed on the right
 * (`left_pad = pad / 2`, `right_pad = pad - left_pad`). No-op if sbuf_len(sb) >= @p spaces.
 *
 * @param sb     Target string buffer.
 * @param spaces Target total field width in bytes.
 * @return @c 0 on success, or @c -1 if @p sb is NULL or allocation fails.
 */
int EXPORT sbuf_center(sbuf *sb, const size_t spaces);

/**
 * @brief Right-justify @p sb in a field of @p spaces characters by padding leading spaces.
 *
 * If sbuf_len(sb) >= @p spaces, the buffer is left unchanged and @c 0 is returned.
 *
 * @param sb     Target string buffer.
 * @param spaces Target total field width in bytes.
 * @return @c 0 on success, or @c -1 if @p sb is NULL or allocation fails.
 */
int EXPORT sbuf_right_justify(sbuf *sb, const size_t spaces);

/**
 * @brief Convert ASCII uppercase characters in the buffer to lowercase in-place.
 * @param sb Target string buffer (no-op if NULL).
 */
void EXPORT sbuf_to_lower(sbuf *sb);

/**
 * @brief Convert ASCII lowercase characters in the buffer to uppercase in-place.
 * @param sb Target string buffer (no-op if NULL).
 */
void EXPORT sbuf_to_upper(sbuf *sb);

/**
 * @brief Replace all non-overlapping occurrences of @p old_sub with @p new_sub.
 * @param sb      Target string buffer.
 * @param old_sub Non-empty substring to search for.
 * @param new_sub Replacement substring (may be empty).
 * @return Number of replacements performed (>= 0, clamped to INT_MAX),
 *         or -1 on invalid arguments, empty old_sub, or allocation failure.
 */
int EXPORT sbuf_replace(sbuf *sb, const char *old_sub, const char *new_sub);

/*
 * inspection, comparison, and prefix/suffix checks
 */

/**
 * @brief Return a read-only NUL-terminated C string view of the buffer.
 * @param sb Source string buffer.
 * @return Pointer to internal NUL-terminated string, or "" if sb is NULL.
 */
const char EXPORT *sbuf_cstr(const sbuf *sb);

/**
 * @brief Return a mutable pointer to the underlying character buffer.
 * @param sb Target string buffer.
 * @return Mutable character buffer pointer, or NULL if sb is NULL.
 */
char EXPORT *sbuf_data(sbuf *sb);

/**
 * @brief Return the current byte length of the string (excluding NUL).
 * @param sb Source string buffer.
 * @return Current string length in bytes, or 0 if sb is NULL.
 */
size_t EXPORT sbuf_len(const sbuf *sb);

/**
 * @brief Return the total allocated byte capacity of the buffer.
 * @param sb Source string buffer.
 * @return Allocated capacity in bytes, or 0 if sb is NULL.
 */
size_t EXPORT sbuf_capacity(const sbuf *sb);

/**
 * @brief Check whether the string buffer is NULL or has zero length.
 * @param sb Source string buffer.
 * @return 1 if empty or NULL, 0 otherwise.
 */
int EXPORT sbuf_is_empty(const sbuf *sb);

/**
 * @brief Query whether the buffer's character storage currently resides in the
 *        embedded slab memory pool.
 * @param sb Source string buffer.
 * @return 1 if pooled, 0 if heap-allocated or NULL.
 */
int EXPORT sbuf_is_pooled(const sbuf *sb);

/**
 * @brief Lexicographically compare two string buffers (via strcmp semantics).
 * @param a First string buffer (NULL treated as "").
 * @param b Second string buffer (NULL treated as "").
 * @return Negative if a < b, 0 if a == b, positive if a > b.
 */
int EXPORT sbuf_cmp(const sbuf *a, const sbuf *b);

/**
 * @brief Lexicographically compare a string buffer against a C string.
 * @param sb  String buffer (NULL treated as "").
 * @param str C string (NULL treated as "").
 * @return Negative if sb < str, 0 if sb == str, positive if sb > str.
 */
int EXPORT sbuf_cmp_cstr(const sbuf *sb, const char *str);

/**
 * @brief Test whether @p sb begins with the exact byte sequence @p prefix.
 * @param sb     Source string buffer.
 * @param prefix NUL-terminated prefix to test.
 * @return 1 if @p sb starts with @p prefix, 0 otherwise.
 */
int EXPORT sbuf_starts_with(const sbuf *sb, const char *prefix);

/**
 * @brief Test whether @p sb ends with the exact byte sequence @p suffix.
 * @param sb     Source string buffer.
 * @param suffix NUL-terminated suffix to test.
 * @return 1 if @p sb ends with @p suffix, 0 otherwise.
 */
int EXPORT sbuf_ends_with(const sbuf *sb, const char *suffix);

/*
 * standard C string search equivalents (pointer and index variants)
 */

/**
 * @brief Locate the first occurrence of @p needle within @p sb.
 * @param sb     Source string buffer.
 * @param needle NUL-terminated substring to find.
 * @return Pointer to first match inside sb->data, or NULL if not found.
 */
char EXPORT *sbuf_strstr(const sbuf *sb, const char *needle);

/**
 * @brief Locate the first occurrence of character @p ch within @p sb
 *        (including embedded NUL bytes and the terminating NUL).
 * @param sb Source string buffer.
 * @param ch Character value (converted to unsigned char) to locate.
 * @return Pointer to matching byte inside sb->data, or NULL if not found.
 */
char EXPORT *sbuf_strchr(const sbuf *sb, int ch);

/**
 * @brief Locate the last occurrence of character @p ch within @p sb.
 * @param sb Source string buffer.
 * @param ch Character value (converted to unsigned char) to locate.
 * @return Pointer to last matching byte inside sb->data, or NULL if not found.
 */
char EXPORT *sbuf_strrchr(const sbuf *sb, int ch);

/**
 * @brief Locate the first byte in @p sb that matches any character in @p accept.
 * @param sb     Source string buffer.
 * @param accept NUL-terminated set of accepted characters.
 * @return Pointer to first matching byte, or NULL if none match.
 */
char EXPORT *sbuf_strpbrk(const sbuf *sb, const char *accept);

/**
 * @brief Compute the length of the initial segment of @p sb consisting
 *        entirely of characters in @p accept.
 * @param sb     Source string buffer.
 * @param accept NUL-terminated set of accepted characters.
 * @return Number of leading matching bytes.
 */
size_t EXPORT sbuf_strspn(const sbuf *sb, const char *accept);

/**
 * @brief Compute the length of the initial segment of @p sb consisting
 *        entirely of characters NOT in @p reject.
 * @param sb     Source string buffer.
 * @param reject NUL-terminated set of rejected characters.
 * @return Number of leading non-matching bytes.
 */
size_t EXPORT sbuf_strcspn(const sbuf *sb, const char *reject);

/**
 * @brief Find the zero-based index of the first occurrence of @p needle at or
 *        after @p start_pos.
 * @param sb        Source string buffer.
 * @param needle    NUL-terminated substring to locate.
 * @param start_pos Byte offset at which to begin searching.
 * @return Zero-based byte index of match, or -1 if not found or invalid args.
 */
ssize_t EXPORT sbuf_find(const sbuf *sb, const char *needle, size_t start_pos);

/**
 * @brief Find the zero-based index of the last occurrence of @p needle.
 * @param sb     Source string buffer.
 * @param needle NUL-terminated substring to locate.
 * @return Zero-based byte index of last match, or -1 if not found.
 */
ssize_t EXPORT sbuf_rfind(const sbuf *sb, const char *needle);

/**
 * @brief Find the zero-based index of the first occurrence of @p ch at or
 *        after @p start_pos (supports embedded NUL bytes).
 * @param sb        Source string buffer.
 * @param ch        Character to locate.
 * @param start_pos Byte offset at which to begin searching.
 * @return Zero-based byte index of match, or -1 if not found.
 */
ssize_t EXPORT sbuf_find_char(const sbuf *sb, char ch, size_t start_pos);

/**
 * @brief Find the zero-based index of the last occurrence of @p ch.
 * @param sb Source string buffer.
 * @param ch Character to locate.
 * @return Zero-based byte index of last match, or -1 if not found.
 */
ssize_t EXPORT sbuf_rfind_char(const sbuf *sb, char ch);

/*
 * tokenization and config/CSV parsing helpers
 */

/**
 * @brief Reentrant strtok-style destructive tokenizer that writes NUL bytes at
 *        delimiter boundaries and advances @p *cursor.
 * @param sb     String buffer to tokenize in-place (mutated).
 * @param delims NUL-terminated set of delimiter characters.
 * @param cursor In/out scan position (initialize *cursor = 0 before first call).
 * @return Pointer to next NUL-terminated token inside sb->data, or NULL when
 *         no tokens remain.
 */
char EXPORT *sbuf_strtok(sbuf *sb, const char *delims, size_t *cursor);

/**
 * @brief Non-destructive multi-delimiter tokenizer that copies the next token
 *        into @p out_tok without modifying @p sb.
 * @param sb      Source string buffer.
 * @param delims  NUL-terminated set of delimiter characters.
 * @param cursor  In/out scan position (initialize *cursor = 0 before first call).
 * @param out_tok Destination buffer receiving the extracted token (must not alias sb).
 * @return 1 if a token was extracted, 0 at end of input, or -1 on error.
 */
int EXPORT sbuf_next_token(const sbuf *sb, const char *delims, size_t *cursor, sbuf *out_tok);

/**
 * @brief Non-destructive single-delimiter field splitter (CSV mode) that
 *        preserves empty fields between consecutive delimiters.
 * @param sb        Source string buffer.
 * @param delim     Single field separator character.
 * @param cursor    In/out scan position (initialize *cursor = 0 before first call).
 * @param out_field Destination buffer receiving the field (must not alias sb).
 * @return 1 if a field was extracted, 0 at end of input, or -1 on error.
 */
int EXPORT sbuf_next_field(const sbuf *sb, char delim, size_t *cursor, sbuf *out_field);

/**
 * @brief Split a configuration line on the first occurrence of @p sep into
 *        whitespace-trimmed @p out_key and @p out_val buffers.
 * @param sb      Source configuration line buffer.
 * @param sep     Key/value separator character (e.g., '=' or ':').
 * @param out_key Destination buffer for trimmed key (must not alias sb or out_val).
 * @param out_val Destination buffer for trimmed value (must not alias sb or out_key).
 * @return 0 on success, or -1 if @p sep was not found or arguments are invalid.
 */
int EXPORT sbuf_split_kv(const sbuf *sb, char sep, sbuf *out_key, sbuf *out_val);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_sbuf.c
 * Beginner guide to effortless, leak-free string manipulation using the
 */
#endif /* SBUF_H */