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
 * dynamic wide-character (wchar_t) string buffer header with embedded slab pool
 ******************************************************************************/

/**
 * @file sbuf_w.h
 * @brief Dynamic NUL-terminated wide-character (@c wchar_t) string buffer backed
 *        by an embedded slab memory pool (portable across Windows NT UTF-16 and
 *        POSIX UTF-32).
 */

#ifndef SBUF_W_H
#define SBUF_W_H

#include "libdglib.h"
#include "sbuf.h"

#ifndef EXPORT
#define EXPORT
#endif

/**
 * @brief Threshold (in @c wchar_t units, including NUL terminator) below which
 *        wide character buffers are served from the embedded fixed-block slab pool.
 */
#define SBUF_W_POOL_BUF_SIZE 256

/**
 * @struct sbuf_w
 * @brief Dynamic NUL-terminated @c wchar_t string buffer backed by an embedded
 *        slab memory pool for small allocations and heap fallback for large ones.
 */
typedef struct sbuf_w {
    wchar_t *data;           /**< Pointer to L'\\0'-terminated wide character storage. */
    size_t len;              /**< Current payload length in wchar_t units (excluding NUL). */
    size_t capacity;         /**< Total allocated buffer capacity in wchar_t units. */
    unsigned char is_pooled; /**< Non-zero if data resides in the internal wide slab pool. */
} sbuf_w;

#ifdef __cplusplus
extern "C" {
#endif

/*
 * creation, UTF-8 bridge, clearance, destruction, and pool cleanup
 */

/**
 * @brief Allocate and initialize an empty wide string buffer.
 * @param initial_capacity Initial capacity in @c wchar_t units (excluding NUL).
 *        Requests up to SBUF_W_POOL_BUF_SIZE - 1 units use the embedded slab pool.
 * @return Pointer to a newly initialized sbuf_w, or NULL on failure/overflow.
 * @note The embedded slab pools are not internally synchronized; synchronize
 *       externally if sharing across threads.
 */
sbuf_w EXPORT *sbuf_init_w(size_t initial_capacity);

/**
 * @brief Create a wide string buffer initialized from a NUL-terminated wide string.
 * @param str Source wide string (if NULL, returns an empty wide string buffer).
 * @return Newly allocated sbuf_w containing a copy of str, or NULL on failure.
 */
sbuf_w EXPORT *sbuf_from_cstr_w(const wchar_t *str);

/**
 * @brief Create a wide string buffer initialized from @p len wide units (may contain NULs).
 * @param data Pointer to source @c wchar_t array.
 * @param len  Number of @c wchar_t units to copy.
 * @return Newly allocated NUL-terminated sbuf_w, or NULL on invalid args or OOM.
 */
sbuf_w EXPORT *sbuf_from_mem_w(const wchar_t *data, size_t len);

/**
 * @brief Create a wide string buffer by decoding a NUL-terminated UTF-8 string.
 *
 * Transparently emits UTF-16 surrogate pairs for non-BMP code points on Windows NT
 * (`sizeof(wchar_t) == 2`) and UTF-32 code points on POSIX (`sizeof(wchar_t) >= 4`).
 *
 * @param utf8 Source UTF-8 C string (if NULL, returns an empty sbuf_w).
 * @return Newly allocated sbuf_w, or NULL on failure.
 */
sbuf_w EXPORT *sbuf_from_utf8_w(const char *utf8);

/**
 * @brief Encode a wide string buffer into a newly allocated narrow UTF-8 ::sbuf.
 *
 * Transparently handles UTF-16 surrogate pairs on Windows NT and UTF-32 on POSIX.
 * Release the returned ::sbuf with sbuf_kill().
 *
 * @param sb Source wide string buffer (if NULL, returns NULL).
 * @return Newly allocated UTF-8 ::sbuf, or NULL on error/OOM.
 */
sbuf EXPORT *sbuf_to_utf8_w(const sbuf_w *sb);

/**
 * @brief Create an independent deep copy of an existing wide string buffer.
 * @param sb Source wide string buffer to clone.
 * @return Newly allocated copy of sb, or NULL if sb is NULL or allocation fails.
 */
sbuf_w EXPORT *sbuf_clone_w(const sbuf_w *sb);

/**
 * @brief Extract a wide substring slice [pos, pos + len) into a new sbuf_w.
 * @param sb  Source wide string buffer.
 * @param pos Zero-based starting @c wchar_t offset (must be <= sbuf_len_w(sb)).
 * @param len Maximum number of @c wchar_t units to extract (clamped to tail).
 * @return Newly allocated sbuf_w containing the slice, or NULL on error.
 */
sbuf_w EXPORT *sbuf_substr_w(const sbuf_w *sb, size_t pos, size_t len);

/**
 * @brief Reset the wide string length to zero while retaining allocated capacity.
 * @param sb Wide string buffer to clear (no-op if NULL).
 */
void EXPORT sbuf_clear_w(sbuf_w *sb);

/**
 * @brief Release a wide string buffer's storage and return its header to the slab pool.
 * @param sb Wide string buffer to destroy (no-op if NULL).
 */
void EXPORT sbuf_kill_w(sbuf_w *sb);

/**
 * @brief Free all backing slabs held by the internal wide header and buffer pools.
 * @warning Ensure all active sbuf_w instances have been destroyed with sbuf_kill_w()
 *          before calling this teardown routine. Also invoked by dglib_shutdown().
 */
void EXPORT sbuf_pool_shutdown_w(void);

/*
 * capacity management
 */

/**
 * @brief Ensure capacity for at least @p additional @c wchar_t units beyond current length.
 * @param sb         Target wide string buffer.
 * @param additional Number of extra @c wchar_t units required (excluding NUL).
 * @return 0 on success, or -1 if sb is NULL, size overflows, or allocation fails.
 */
int EXPORT sbuf_reserve_w(sbuf_w *sb, size_t additional);

/**
 * @brief Shrink heap capacity to fit current content, demoting back into the
 *        embedded slab pool when total units fit within SBUF_W_POOL_BUF_SIZE.
 * @param sb Target wide string buffer.
 * @return 0 on success, or -1 if sb is NULL or reallocation fails.
 */
int EXPORT sbuf_shrink_to_fit_w(sbuf_w *sb);

/*
 * appending and C89-safe wide formatted building
 */

/**
 * @brief Append a single @c wchar_t to the end of the buffer.
 * @param sb Target wide string buffer.
 * @param c  Wide character to append.
 * @return 0 on success, or -1 on error.
 */
int EXPORT sbuf_append_char_w(sbuf_w *sb, wchar_t c);

/**
 * @brief Append a NUL-terminated wide string to the end of the buffer.
 * @param sb  Target wide string buffer.
 * @param str Wide string to append (no-op returning 0 if str is NULL and sb is valid).
 * @return 0 on success, or -1 if sb is NULL or allocation fails.
 */
int EXPORT sbuf_append_cstr_w(sbuf_w *sb, const wchar_t *str);

/**
 * @brief Append @p len raw @c wchar_t units to the end of the buffer (alias-safe).
 * @param sb   Target wide string buffer.
 * @param data Source @c wchar_t pointer (safe even if pointing inside sb itself).
 * @param len  Number of @c wchar_t units to append.
 * @return 0 on success, or -1 on invalid arguments or allocation failure.
 */
int EXPORT sbuf_append_mem_w(sbuf_w *sb, const wchar_t *data, size_t len);

/**
 * @brief Append the contents of another sbuf_w to @p sb (self-alias safe).
 * @param sb    Destination wide string buffer.
 * @param other Source wide string buffer (may alias sb).
 * @return 0 on success, or -1 if either pointer is NULL or allocation fails.
 */
int EXPORT sbuf_append_sbuf_w(sbuf_w *sb, const sbuf_w *other);

/**
 * @brief Format and append a signed base-10 long integer as wide digits.
 * @param sb  Target wide string buffer.
 * @param val Signed integer value to format.
 * @return 0 on success, or -1 on error.
 */
int EXPORT sbuf_append_int_w(sbuf_w *sb, long val);

/**
 * @brief Format and append an unsigned base-10 long integer as wide digits.
 * @param sb  Target wide string buffer.
 * @param val Unsigned integer value to format.
 * @return 0 on success, or -1 on error.
 */
int EXPORT sbuf_append_uint_w(sbuf_w *sb, unsigned long val);

/**
 * @brief Append formatted wide text using strict C89-safe specifiers
 *        (%c, %lc, %s, %ls [wide const wchar_t*], %hs [narrow const char*],
 *         %d, %i, %ld, %li, %u, %lu, %x, %lx, %X, %lX, %p, %%).
 * @param sb  Target wide string buffer.
 * @param fmt Wide format string.
 * @param ... Variadic format arguments matching @p fmt.
 * @return 0 on success, or -1 on invalid format specifier or allocation failure.
 */
int EXPORT sbuf_append_fmt_w(sbuf_w *sb, const wchar_t *fmt, ...);

/*
 * in-place mutation, slicing, and text justification
 */

/**
 * @brief Insert a NUL-terminated wide string at @c wchar_t index @p pos.
 * @param sb  Target wide string buffer.
 * @param pos Insertion offset (0 <= pos <= sbuf_len_w(sb)).
 * @param str Wide string to insert (safe even if pointing inside sb itself).
 * @return 0 on success, or -1 on out-of-range position or allocation failure.
 */
int EXPORT sbuf_insert_w(sbuf_w *sb, size_t pos, const wchar_t *str);

/**
 * @brief Remove up to @p count @c wchar_t units starting at index @p pos.
 * @param sb    Target wide string buffer.
 * @param pos   Starting offset (0 <= pos <= sbuf_len_w(sb)).
 * @param count Number of @c wchar_t units to erase (clamped to available tail).
 * @return 0 on success, or -1 if sb is NULL or pos > sbuf_len_w(sb).
 */
int EXPORT sbuf_erase_w(sbuf_w *sb, size_t pos, size_t count);

/**
 * @brief Shorten the wide string buffer in-place to @p new_len @c wchar_t units.
 * @param sb      Target wide string buffer (no-op if NULL or new_len >= sbuf_len_w(sb)).
 * @param new_len New string length in @c wchar_t units.
 */
void EXPORT sbuf_truncate_w(sbuf_w *sb, size_t new_len);

/**
 * @brief Strip leading and trailing ASCII/Unicode whitespace in-place.
 * @param sb Target wide string buffer (no-op if NULL or empty).
 */
void EXPORT sbuf_trim_w(sbuf_w *sb);

/**
 * @brief Strip leading ASCII/Unicode whitespace in-place.
 * @param sb Target wide string buffer (no-op if NULL or empty).
 */
void EXPORT sbuf_left_trim_w(sbuf_w *sb);

/**
 * @brief Strip trailing ASCII/Unicode whitespace in-place.
 * @param sb Target wide string buffer (no-op if NULL or empty).
 */
void EXPORT sbuf_right_trim_w(sbuf_w *sb);

/**
 * @brief Keep at most @p count leftmost @c wchar_t units in-place (BASIC @c LEFT$).
 * @param sb    Target wide string buffer (no-op if NULL or count >= sbuf_len_w(sb)).
 * @param count Maximum number of leading @c wchar_t units to retain.
 */
void EXPORT sbuf_left_w(sbuf_w *sb, size_t count);

/**
 * @brief Keep at most @p count rightmost @c wchar_t units in-place (BASIC @c RIGHT$).
 * @param sb    Target wide string buffer (no-op if NULL or count >= sbuf_len_w(sb)).
 * @param count Maximum number of trailing @c wchar_t units to retain.
 */
void EXPORT sbuf_right_w(sbuf_w *sb, size_t count);

/**
 * @brief Keep up to @p count @c wchar_t units starting at 0-based @p start in-place (BASIC @c MID$).
 *
 * Clears @p sb to empty if @p start >= sbuf_len_w(sb) or @p count == 0.
 *
 * @param sb    Target wide string buffer (no-op if NULL).
 * @param start Zero-based starting @c wchar_t offset.
 * @param count Maximum number of @c wchar_t units to retain.
 */
void EXPORT sbuf_mid_w(sbuf_w *sb, size_t start, size_t count);

/**
 * @brief Left-justify @p sb in a field of @p spaces wide characters by padding trailing spaces.
 * @param sb     Target wide string buffer.
 * @param spaces Target total field width in @c wchar_t units.
 * @return @c 0 on success, or @c -1 if @p sb is NULL or allocation fails.
 */
int EXPORT sbuf_left_justify_w(sbuf_w *sb, const size_t spaces);

/**
 * @brief Center @p sb in a field of @p spaces wide characters by padding spaces on both sides.
 * @param sb     Target wide string buffer.
 * @param spaces Target total field width in @c wchar_t units.
 * @return @c 0 on success, or @c -1 if @p sb is NULL or allocation fails.
 */
int EXPORT sbuf_center_w(sbuf_w *sb, const size_t spaces);

/**
 * @brief Right-justify @p sb in a field of @p spaces wide characters by padding leading spaces.
 * @param sb     Target wide string buffer.
 * @param spaces Target total field width in @c wchar_t units.
 * @return @c 0 on success, or @c -1 if @p sb is NULL or allocation fails.
 */
int EXPORT sbuf_right_justify_w(sbuf_w *sb, const size_t spaces);

/**
 * @brief Convert uppercase letters (ASCII, Latin-1, Greek, Cyrillic) to lowercase in-place.
 * @param sb Target wide string buffer (no-op if NULL).
 */
void EXPORT sbuf_to_lower_w(sbuf_w *sb);

/**
 * @brief Convert lowercase letters (ASCII, Latin-1, Greek, Cyrillic) to uppercase in-place.
 * @param sb Target wide string buffer (no-op if NULL).
 */
void EXPORT sbuf_to_upper_w(sbuf_w *sb);

/**
 * @brief Replace all non-overlapping occurrences of @p old_sub with @p new_sub.
 * @param sb      Target wide string buffer.
 * @param old_sub Non-empty wide substring to search for.
 * @param new_sub Replacement wide substring (may be empty).
 * @return Number of replacements performed (>= 0, clamped to INT_MAX),
 *         or -1 on invalid arguments, empty old_sub, or allocation failure.
 */
int EXPORT sbuf_replace_w(sbuf_w *sb, const wchar_t *old_sub, const wchar_t *new_sub);

/*
 * inspection, comparison, and prefix/suffix checks
 */

/**
 * @brief Return a read-only NUL-terminated wide string view of the buffer.
 * @param sb Source wide string buffer.
 * @return Pointer to internal NUL-terminated wide string, or L"" if sb is NULL.
 */
const wchar_t EXPORT *sbuf_cstr_w(const sbuf_w *sb);

/**
 * @brief Return a mutable pointer to the underlying @c wchar_t buffer.
 * @param sb Target wide string buffer.
 * @return Mutable wide character buffer pointer, or NULL if sb is NULL.
 */
wchar_t EXPORT *sbuf_data_w(sbuf_w *sb);

/**
 * @brief Return the current length in @c wchar_t units (excluding NUL).
 * @param sb Source wide string buffer.
 * @return Current string length in @c wchar_t units, or 0 if sb is NULL.
 */
size_t EXPORT sbuf_len_w(const sbuf_w *sb);

/**
 * @brief Return the total allocated capacity in @c wchar_t units.
 * @param sb Source wide string buffer.
 * @return Allocated capacity in @c wchar_t units, or 0 if sb is NULL.
 */
size_t EXPORT sbuf_capacity_w(const sbuf_w *sb);

/**
 * @brief Check whether the wide string buffer is NULL or has zero length.
 * @param sb Source wide string buffer.
 * @return 1 if empty or NULL, 0 otherwise.
 */
int EXPORT sbuf_is_empty_w(const sbuf_w *sb);

/**
 * @brief Query whether the buffer's storage currently resides in the embedded wide slab pool.
 * @param sb Source wide string buffer.
 * @return 1 if pooled, 0 if heap-allocated or NULL.
 */
int EXPORT sbuf_is_pooled_w(const sbuf_w *sb);

/**
 * @brief Lexicographically compare two wide string buffers.
 * @param a First wide string buffer (NULL treated as L"").
 * @param b Second wide string buffer (NULL treated as L"").
 * @return Negative if a < b, 0 if a == b, positive if a > b.
 */
int EXPORT sbuf_cmp_w(const sbuf_w *a, const sbuf_w *b);

/**
 * @brief Lexicographically compare a wide string buffer against a wide C string.
 * @param sb  Wide string buffer (NULL treated as L"").
 * @param str Wide C string (NULL treated as L"").
 * @return Negative if sb < str, 0 if sb == str, positive if sb > str.
 */
int EXPORT sbuf_cmp_cstr_w(const sbuf_w *sb, const wchar_t *str);

/**
 * @brief Test whether @p sb begins with the exact wide sequence @p prefix.
 * @param sb     Source wide string buffer.
 * @param prefix NUL-terminated wide prefix to test.
 * @return 1 if @p sb starts with @p prefix, 0 otherwise.
 */
int EXPORT sbuf_starts_with_w(const sbuf_w *sb, const wchar_t *prefix);

/**
 * @brief Test whether @p sb ends with the exact wide sequence @p suffix.
 * @param sb     Source wide string buffer.
 * @param suffix NUL-terminated wide suffix to test.
 * @return 1 if @p sb ends with @p suffix, 0 otherwise.
 */
int EXPORT sbuf_ends_with_w(const sbuf_w *sb, const wchar_t *suffix);

/*
 * wide string search equivalents (pointer and index variants)
 */

/**
 * @brief Locate the first occurrence of wide @p needle within @p sb.
 * @param sb     Source wide string buffer.
 * @param needle NUL-terminated wide substring to find.
 * @return Pointer to first match inside sb->data, or NULL if not found.
 */
wchar_t EXPORT *sbuf_strstr_w(const sbuf_w *sb, const wchar_t *needle);

/**
 * @brief Locate the first occurrence of wide character @p ch within @p sb.
 * @param sb Source wide string buffer.
 * @param ch Wide character to locate.
 * @return Pointer to matching @c wchar_t inside sb->data, or NULL if not found.
 */
wchar_t EXPORT *sbuf_strchr_w(const sbuf_w *sb, wchar_t ch);

/**
 * @brief Locate the last occurrence of wide character @p ch within @p sb.
 * @param sb Source wide string buffer.
 * @param ch Wide character to locate.
 * @return Pointer to last matching @c wchar_t inside sb->data, or NULL if not found.
 */
wchar_t EXPORT *sbuf_strrchr_w(const sbuf_w *sb, wchar_t ch);

/**
 * @brief Locate the first @c wchar_t in @p sb that matches any character in @p accept.
 * @param sb     Source wide string buffer.
 * @param accept NUL-terminated set of accepted wide characters.
 * @return Pointer to first matching @c wchar_t, or NULL if none match.
 */
wchar_t EXPORT *sbuf_strpbrk_w(const sbuf_w *sb, const wchar_t *accept);

/**
 * @brief Compute length of initial segment of @p sb consisting only of chars in @p accept.
 * @param sb     Source wide string buffer.
 * @param accept NUL-terminated set of accepted wide characters.
 * @return Number of leading matching @c wchar_t units.
 */
size_t EXPORT sbuf_strspn_w(const sbuf_w *sb, const wchar_t *accept);

/**
 * @brief Compute length of initial segment of @p sb consisting of chars NOT in @p reject.
 * @param sb     Source wide string buffer.
 * @param reject NUL-terminated set of rejected wide characters.
 * @return Number of leading non-matching @c wchar_t units.
 */
size_t EXPORT sbuf_strcspn_w(const sbuf_w *sb, const wchar_t *reject);

/**
 * @brief Find the zero-based index of the first occurrence of @p needle at or after @p start_pos.
 * @param sb        Source wide string buffer.
 * @param needle    NUL-terminated wide substring to locate.
 * @param start_pos @c wchar_t offset at which to begin searching.
 * @return Zero-based @c wchar_t index of match, or -1 if not found.
 */
ssize_t EXPORT sbuf_find_w(const sbuf_w *sb, const wchar_t *needle, size_t start_pos);

/**
 * @brief Find the zero-based index of the last occurrence of @p needle.
 * @param sb     Source wide string buffer.
 * @param needle NUL-terminated wide substring to locate.
 * @return Zero-based @c wchar_t index of last match, or -1 if not found.
 */
ssize_t EXPORT sbuf_rfind_w(const sbuf_w *sb, const wchar_t *needle);

/**
 * @brief Find the zero-based index of the first occurrence of @p ch at or after @p start_pos.
 * @param sb        Source wide string buffer.
 * @param ch        Wide character to locate.
 * @param start_pos @c wchar_t offset at which to begin searching.
 * @return Zero-based @c wchar_t index of match, or -1 if not found.
 */
ssize_t EXPORT sbuf_find_char_w(const sbuf_w *sb, wchar_t ch, size_t start_pos);

/**
 * @brief Find the zero-based index of the last occurrence of @p ch.
 * @param sb Source wide string buffer.
 * @param ch Wide character to locate.
 * @return Zero-based @c wchar_t index of last match, or -1 if not found.
 */
ssize_t EXPORT sbuf_rfind_char_w(const sbuf_w *sb, wchar_t ch);

/*
 * tokenization and config/CSV parsing helpers
 */

/**
 * @brief Reentrant destructive wide tokenizer writing L'\\0' at delimiter boundaries.
 * @param sb     Wide string buffer to tokenize in-place (mutated).
 * @param delims NUL-terminated set of wide delimiter characters.
 * @param cursor In/out scan position (initialize *cursor = 0 before first call).
 * @return Pointer to next NUL-terminated wide token inside sb->data, or NULL when done.
 */
wchar_t EXPORT *sbuf_strtok_w(sbuf_w *sb, const wchar_t *delims, size_t *cursor);

/**
 * @brief Non-destructive multi-delimiter wide tokenizer copying the next token into @p out_tok.
 * @param sb      Source wide string buffer.
 * @param delims  NUL-terminated set of wide delimiter characters.
 * @param cursor  In/out scan position (initialize *cursor = 0 before first call).
 * @param out_tok Destination wide buffer receiving the extracted token (must not alias sb).
 * @return 1 if a token was extracted, 0 at end of input, or -1 on error.
 */
int EXPORT sbuf_next_token_w(const sbuf_w *sb, const wchar_t *delims, size_t *cursor, sbuf_w *out_tok);

/**
 * @brief Non-destructive single-delimiter wide field splitter (CSV mode, preserves empty fields).
 * @param sb        Source wide string buffer.
 * @param delim     Single wide field separator character.
 * @param cursor    In/out scan position (initialize *cursor = 0 before first call).
 * @param out_field Destination wide buffer receiving the field (must not alias sb).
 * @return 1 if a field was extracted, 0 at end of input, or -1 on error.
 */
int EXPORT sbuf_next_field_w(const sbuf_w *sb, wchar_t delim, size_t *cursor, sbuf_w *out_field);

/**
 * @brief Split a wide configuration line on the first occurrence of @p sep into
 *        whitespace-trimmed @p out_key and @p out_val buffers.
 * @param sb      Source wide configuration line buffer.
 * @param sep     Wide key/value separator character (e.g., L'=' or L':').
 * @param out_key Destination wide buffer for trimmed key (must not alias sb or out_val).
 * @param out_val Destination wide buffer for trimmed value (must not alias sb or out_key).
 * @return 0 on success, or -1 if @p sep was not found or arguments are invalid.
 */
int EXPORT sbuf_split_kv_w(const sbuf_w *sb, wchar_t sep, sbuf_w *out_key, sbuf_w *out_val);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_sbuf_w.c
 * Native @c wchar_t slab-pooled dynamic wide string buffer tutorial, UTF-8/UTF-16/UTF-32
 * bridge, justification/slicing tests, and Valgrind verification suite.
 */
#endif /* SBUF_W_H */
