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
 * @file dgstr.h
 * @brief Portable strict ANSI C89 extended string & memory routines (narrow and wide).
 *
 * Provides safe, optimized, zero-dependency implementations of widely used
 * POSIX, BSD, GNU, and Win32/MSVC string and memory functions not present in
 * ANSI C89 (such as @c strend, @c strdup, @c strndup, @c strtok_r, @c strsep,
 * @c strlcpy, @c strlcat, @c strnlen, @c strcasecmp, @c strncasecmp,
 * @c strcasestr, @c strrstr, @c strrev, @c strlwr, @c strupr, @c strtrim,
 * @c stpcpy, @c stpncpy, @c strchrnul, @c memmem, @c memrchr, @c memdup),
 * along with matching @c wchar_t (@c _w) counterparts requiring no @c <wchar.h>.
 *
 * All public functions are prefixed with @c dg_ and qualified with @c EXPORT.
 * Optional Autoconf-friendly compatibility macros map standard names (e.g.
 * @c strdup, @c strend, @c strtok_r, @c strrev, @c strcasecmp) to the @c dg_
 * routines ONLY when the corresponding @c HAVE_<FUNC> macro from @c config.h
 * is not defined (so native C library routines are used whenever available,
 * while @c dg_* functions remain exported unconditionally). Define
 * @c DG_STR_NO_COMPAT before including this header to disable all macros.
 */

#ifndef DGSTR_H
#define DGSTR_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Length, endpoints, and core wide helpers
 * ========================================================================= */

/**
 * @brief Return a pointer to the terminating NUL byte of @p s.
 *
 * @param s NUL-terminated string (returns @c NULL if @p s is @c NULL).
 * @return Pointer to @c '\\0' at the end of @p s, or @c NULL.
 */
char EXPORT *dg_strend(const char *s);

/**
 * @brief Return a pointer to the terminating wide NUL (@c L'\\0') of @p s.
 *
 * @param s NUL-terminated wide string (returns @c NULL if @p s is @c NULL).
 * @return Pointer to @c L'\\0' at the end of @p s, or @c NULL.
 */
wchar_t EXPORT *dg_strend_w(const wchar_t *s);

/**
 * @brief Compute the length of @p s, examining at most @p maxlen bytes.
 *
 * @param s      String buffer (returns @c 0 if @c NULL).
 * @param maxlen Maximum number of bytes to inspect.
 * @return String length in bytes, clamped to @p maxlen.
 */
size_t EXPORT dg_strnlen(const char *s, size_t maxlen);

/**
 * @brief Compute the length of wide string @p s, examining at most @p maxlen units.
 *
 * @param s      Wide string buffer (returns @c 0 if @c NULL).
 * @param maxlen Maximum number of @c wchar_t units to inspect.
 * @return Wide string length, clamped to @p maxlen.
 */
size_t EXPORT dg_strnlen_w(const wchar_t *s, size_t maxlen);

/**
 * @brief Pure ANSI C89 wide string length (returns @c 0 if @p s is @c NULL).
 * @param s NUL-terminated wide string.
 * @return Number of @c wchar_t units preceding @c L'\\0'.
 */
size_t EXPORT dg_wcslen(const wchar_t *s);

/**
 * @brief Pure ANSI C89 wide string lexicographical comparison.
 * @param a First wide string (NULL treated as empty).
 * @param b Second wide string (NULL treated as empty).
 * @return Negative if @p a < @p b, @c 0 if equal, positive if @p a > @p b.
 */
int EXPORT dg_wcscmp(const wchar_t *a, const wchar_t *b);

/**
 * @brief Pure ANSI C89 bounded wide string comparison (at most @p n units).
 * @param a First wide string.
 * @param b Second wide string.
 * @param n Maximum @c wchar_t units to compare.
 * @return Negative, @c 0, or positive comparison result.
 */
int EXPORT dg_wcsncmp(const wchar_t *a, const wchar_t *b, size_t n);

/**
 * @brief Locate the first occurrence of wide character @p ch in @p s.
 * @param s  NUL-terminated wide string.
 * @param ch Wide character to locate (including @c L'\\0').
 * @return Pointer to first match, or @c NULL if not found.
 */
wchar_t EXPORT *dg_wcschr(const wchar_t *s, wchar_t ch);

/**
 * @brief Locate the last occurrence of wide character @p ch in @p s.
 * @param s  NUL-terminated wide string.
 * @param ch Wide character to locate (including @c L'\\0').
 * @return Pointer to last match, or @c NULL if not found.
 */
wchar_t EXPORT *dg_wcsrchr(const wchar_t *s, wchar_t ch);

/**
 * @brief Locate the first occurrence of wide substring @p needle in @p haystack.
 * @param haystack NUL-terminated wide string to search.
 * @param needle   NUL-terminated wide substring to find.
 * @return Pointer to first match, or @c NULL if not found.
 */
wchar_t EXPORT *dg_wcsstr(const wchar_t *haystack, const wchar_t *needle);

/**
 * @brief Locate @p ch in @p s, or return a pointer to the terminating NUL if absent.
 *
 * GNU @c strchrnul equivalent.
 *
 * @param s  NUL-terminated string (returns @c NULL if @c NULL).
 * @param ch Character (converted to @c unsigned @c char) to find.
 * @return Pointer to matching character or terminating @c '\\0'.
 */
char EXPORT *dg_strchrnul(const char *s, int ch);

/**
 * @brief Wide counterpart to dg_strchrnul().
 *
 * @param s  NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param ch Wide character to find.
 * @return Pointer to matching @c wchar_t or terminating @c L'\\0'.
 */
wchar_t EXPORT *dg_strchrnul_w(const wchar_t *s, wchar_t ch);

/* =========================================================================
 * Safe bounded copy & concatenation (overflow-proof)
 * ========================================================================= */

/**
 * @brief Copy @p src to @p dst and return a pointer to the terminating NUL in @p dst.
 *
 * POSIX @c stpcpy equivalent. Caller must ensure @p dst is large enough.
 *
 * @param dst Destination buffer.
 * @param src Source NUL-terminated string.
 * @return Pointer to terminating @c '\\0' in @p dst, or @c NULL on NULL argument.
 */
char EXPORT *dg_stpcpy(char *dst, const char *src);

/**
 * @brief Wide counterpart to dg_stpcpy() (POSIX @c wcpcpy).
 * @param dst Destination wide buffer.
 * @param src Source NUL-terminated wide string.
 * @return Pointer to terminating @c L'\\0' in @p dst, or @c NULL on NULL argument.
 */
wchar_t EXPORT *dg_stpcpy_w(wchar_t *dst, const wchar_t *src);

/**
 * @brief Copy at most @p n bytes from @p src to @p dst, NUL-padding the remainder.
 *
 * POSIX @c stpncpy equivalent.
 *
 * @param dst Destination buffer of at least @p n bytes.
 * @param src Source string.
 * @param n   Maximum bytes to write.
 * @return Pointer to the first written NUL byte, or @p dst + @p n if none written.
 */
char EXPORT *dg_stpncpy(char *dst, const char *src, size_t n);

/**
 * @brief Wide counterpart to dg_stpncpy() (POSIX @c wcpncpy).
 * @param dst Destination wide buffer of at least @p n units.
 * @param src Source wide string.
 * @param n   Maximum @c wchar_t units to write.
 * @return Pointer to the first written @c L'\\0', or @p dst + @p n if none written.
 */
wchar_t EXPORT *dg_stpncpy_w(wchar_t *dst, const wchar_t *src, size_t n);

/**
 * @brief Size-bounded string copy that guarantees NUL termination (BSD @c strlcpy).
 *
 * Copies up to @p dst_size - 1 bytes from @p src into @p dst and always
 * NUL-terminates when @p dst_size > 0. Truncation occurred iff return >= @p dst_size.
 *
 * @param dst      Destination buffer (may be @c NULL only if @p dst_size == 0).
 * @param src      Source NUL-terminated string (NULL treated as @c "").
 * @param dst_size Total capacity of @p dst in bytes (including NUL).
 * @return Total length of @p src in bytes (excluding NUL).
 */
size_t EXPORT dg_strlcpy(char *dst, const char *src, size_t dst_size);

/**
 * @brief Wide counterpart to dg_strlcpy() (BSD @c wcslcpy).
 *
 * @param dst       Destination wide buffer.
 * @param src       Source NUL-terminated wide string (NULL treated as @c L"").
 * @param dst_units Total capacity of @p dst in @c wchar_t units (including NUL).
 * @return Total length of @p src in @c wchar_t units.
 */
size_t EXPORT dg_strlcpy_w(wchar_t *dst, const wchar_t *src, size_t dst_units);

/**
 * @brief Size-bounded string concatenation that guarantees NUL termination (BSD @c strlcat).
 *
 * Safely handles an unterminated @p dst within @p dst_size without over-reading.
 * Truncation occurred iff return >= @p dst_size.
 *
 * @param dst      Destination buffer containing an existing string.
 * @param src      Source string to append (NULL treated as @c "").
 * @param dst_size Total capacity of @p dst in bytes (including NUL).
 * @return Initial length of @p dst (clamped to @p dst_size) plus length of @p src.
 */
size_t EXPORT dg_strlcat(char *dst, const char *src, size_t dst_size);

/**
 * @brief Wide counterpart to dg_strlcat() (BSD @c wcslcat).
 *
 * @param dst       Destination wide buffer containing an existing wide string.
 * @param src       Source wide string to append (NULL treated as @c L"").
 * @param dst_units Total capacity of @p dst in @c wchar_t units (including NUL).
 * @return Initial length of @p dst (clamped to @p dst_units) plus length of @p src.
 */
size_t EXPORT dg_strlcat_w(wchar_t *dst, const wchar_t *src, size_t dst_units);

/* =========================================================================
 * Heap duplication & DLL-safe release
 * ========================================================================= */

/**
 * @brief Duplicate a NUL-terminated string on the heap (POSIX @c strdup).
 *
 * Release the returned buffer with dg_strfree().
 *
 * @param s Source string (returns @c NULL if @p s is @c NULL).
 * @return Newly allocated copy, or @c NULL on allocation failure.
 */
char EXPORT *dg_strdup(const char *s);

/**
 * @brief Duplicate a NUL-terminated wide string on the heap (POSIX @c wcsdup).
 *
 * Checks for multiplication overflow before allocation. Release with dg_strfree().
 *
 * @param s Source wide string (returns @c NULL if @p s is @c NULL).
 * @return Newly allocated wide copy, or @c NULL on overflow or allocation failure.
 */
wchar_t EXPORT *dg_strdup_w(const wchar_t *s);

/**
 * @brief Duplicate at most @p n bytes of @p s and NUL-terminate (POSIX @c strndup).
 *
 * Release with dg_strfree().
 *
 * @param s Source string (returns @c NULL if @p s is @c NULL).
 * @param n Maximum bytes to copy.
 * @return Newly allocated NUL-terminated copy, or @c NULL on failure.
 */
char EXPORT *dg_strndup(const char *s, size_t n);

/**
 * @brief Duplicate at most @p n @c wchar_t units of @p s and NUL-terminate.
 *
 * Release with dg_strfree().
 *
 * @param s Source wide string (returns @c NULL if @p s is @c NULL).
 * @param n Maximum @c wchar_t units to copy.
 * @return Newly allocated NUL-terminated wide copy, or @c NULL on failure.
 */
wchar_t EXPORT *dg_strndup_w(const wchar_t *s, size_t n);

/**
 * @brief Duplicate an arbitrary @p n-byte memory block on the heap.
 *
 * Release with dg_strfree().
 *
 * @param src Source memory block (returns @c NULL if @p src is @c NULL or @p n == 0).
 * @param n   Number of bytes to duplicate.
 * @return Newly allocated copy, or @c NULL on failure.
 */
void EXPORT *dg_memdup(const void *src, size_t n);

/**
 * @brief Free a heap pointer returned by dg_strdup(), dg_strndup(), dg_memdup(),
 *        or their @c _w variants.
 *
 * Safe across Windows DLL CRT boundaries; passing @c NULL is a no-op.
 *
 * @param ptr Pointer to release.
 */
void EXPORT dg_strfree(void *ptr);

/**
 * @brief Typed wide-character counterpart to dg_strfree().
 *
 * Safe across Windows DLL CRT boundaries; passing @c NULL is a no-op.
 *
 * @param ptr Wide string pointer to release.
 */
void EXPORT dg_strfree_w(wchar_t *ptr);

/* =========================================================================
 * Reentrant tokenization & field splitting
 * ========================================================================= */

/**
 * @brief Reentrant, thread-safe string tokenizer (POSIX @c strtok_r).
 *
 * Uses an O(1) 256-bit delimiter bitset when @p delim has 2+ characters and
 * an inline single-character fast path for 1-character delimiters.
 *
 * @param str     String to tokenize on first call, or @c NULL to continue.
 * @param delim   NUL-terminated set of delimiter characters.
 * @param saveptr Caller-owned state pointer preserving scan position.
 * @return Pointer to next NUL-terminated token, or @c NULL when exhausted.
 */
char EXPORT *dg_strtok_r(char *str, const char *delim, char **saveptr);

/**
 * @brief Reentrant, thread-safe wide string tokenizer (ISO C @c wcstok).
 *
 * @param str     Wide string to tokenize on first call, or @c NULL to continue.
 * @param delim   NUL-terminated wide delimiter set.
 * @param saveptr Caller-owned wide state pointer.
 * @return Pointer to next NUL-terminated wide token, or @c NULL when exhausted.
 */
wchar_t EXPORT *dg_strtok_r_w(wchar_t *str, const wchar_t *delim, wchar_t **saveptr);

/**
 * @brief Non-reentrant @c strtok wrapper backed by dg_strtok_r().
 *
 * Prefer dg_strtok_r() in multi-threaded or nested parsing code.
 *
 * @param str   String to tokenize on first call, or @c NULL to continue.
 * @param delim NUL-terminated delimiter set.
 * @return Pointer to next token, or @c NULL when exhausted.
 */
char EXPORT *dg_strtok(char *str, const char *delim);

/**
 * @brief Non-reentrant wide @c strtok wrapper backed by dg_strtok_r_w().
 *
 * @param str   Wide string to tokenize on first call, or @c NULL to continue.
 * @param delim NUL-terminated wide delimiter set.
 * @return Pointer to next wide token, or @c NULL when exhausted.
 */
wchar_t EXPORT *dg_strtok_w(wchar_t *str, const wchar_t *delim);

/**
 * @brief Extract the next delimiter-separated field, preserving empty fields (BSD @c strsep).
 *
 * Unlike @c strtok_r, consecutive delimiters (e.g. @c "a,,c") yield empty strings
 * (@c "a", @c "", @c "c"), making it ideal for CSV / delimited records.
 *
 * @param stringp Address of the current scan pointer (updated in-place; set to
 *                @c NULL when the final field is returned).
 * @param delim   NUL-terminated set of delimiter characters.
 * @return Pointer to the extracted field, or @c NULL if @p *stringp is @c NULL.
 */
char EXPORT *dg_strsep(char **stringp, const char *delim);

/**
 * @brief Wide counterpart to dg_strsep().
 *
 * @param stringp Address of the current wide scan pointer (updated in-place).
 * @param delim   NUL-terminated wide delimiter set.
 * @return Pointer to the extracted wide field, or @c NULL if @p *stringp is @c NULL.
 */
wchar_t EXPORT *dg_strsep_w(wchar_t **stringp, const wchar_t *delim);

/* =========================================================================
 * Case-insensitive comparison, search, prefix/suffix, & binary search
 * ========================================================================= */

/**
 * @brief ASCII case-insensitive string comparison (POSIX @c strcasecmp / MSVC @c _stricmp).
 *
 * Locale-independent, table-driven, unsigned-char safe.
 *
 * @param a First string (NULL treated as @c "").
 * @param b Second string (NULL treated as @c "").
 * @return Negative if @p a < @p b, @c 0 if equal, positive if @p a > @p b.
 */
int EXPORT dg_strcasecmp(const char *a, const char *b);

/**
 * @brief Wide ASCII case-insensitive string comparison.
 *
 * @param a First wide string (NULL treated as @c L"").
 * @param b Second wide string (NULL treated as @c L"").
 * @return Negative, @c 0, or positive comparison result.
 */
int EXPORT dg_strcasecmp_w(const wchar_t *a, const wchar_t *b);

/**
 * @brief Bounded ASCII case-insensitive string comparison (POSIX @c strncasecmp).
 *
 * @param a First string.
 * @param b Second string.
 * @param n Maximum bytes to compare.
 * @return Negative, @c 0, or positive comparison result.
 */
int EXPORT dg_strncasecmp(const char *a, const char *b, size_t n);

/**
 * @brief Wide bounded ASCII case-insensitive string comparison.
 *
 * @param a First wide string.
 * @param b Second wide string.
 * @param n Maximum @c wchar_t units to compare.
 * @return Negative, @c 0, or positive comparison result.
 */
int EXPORT dg_strncasecmp_w(const wchar_t *a, const wchar_t *b, size_t n);

/**
 * @brief Case-insensitive substring search (GNU @c strcasestr).
 *
 * Uses Boyer-Moore-Horspool bad-character skipping for needles >= 4 bytes.
 *
 * @param haystack String to search.
 * @param needle   Substring to find (empty needle returns @p haystack).
 * @return Pointer to first case-insensitive match, or @c NULL if not found.
 */
char EXPORT *dg_strcasestr(const char *haystack, const char *needle);

/**
 * @brief Wide case-insensitive substring search.
 *
 * @param haystack Wide string to search.
 * @param needle   Wide substring to find.
 * @return Pointer to first case-insensitive match, or @c NULL if not found.
 */
wchar_t EXPORT *dg_strcasestr_w(const wchar_t *haystack, const wchar_t *needle);

/**
 * @brief Locate the LAST occurrence of substring @p needle in @p haystack.
 *
 * @param haystack String to search.
 * @param needle   Substring to find (empty needle returns pointer to end of @p haystack).
 * @return Pointer to last match, or @c NULL if not found.
 */
char EXPORT *dg_strrstr(const char *haystack, const char *needle);

/**
 * @brief Wide counterpart to dg_strrstr().
 *
 * @param haystack Wide string to search.
 * @param needle   Wide substring to find.
 * @return Pointer to last match, or @c NULL if not found.
 */
wchar_t EXPORT *dg_strrstr_w(const wchar_t *haystack, const wchar_t *needle);

/**
 * @brief Test whether @p s starts with exact prefix @p prefix.
 *
 * @param s      String to test.
 * @param prefix Prefix to match.
 * @return @c 1 if @p s starts with @p prefix, @c 0 otherwise.
 */
int EXPORT dg_strstartswith(const char *s, const char *prefix);

/**
 * @brief Wide counterpart to dg_strstartswith().
 * @param s      Wide string to test.
 * @param prefix Wide prefix to match.
 * @return @c 1 if @p s starts with @p prefix, @c 0 otherwise.
 */
int EXPORT dg_strstartswith_w(const wchar_t *s, const wchar_t *prefix);

/**
 * @brief Test whether @p s ends with exact suffix @p suffix.
 *
 * @param s      String to test.
 * @param suffix Suffix to match.
 * @return @c 1 if @p s ends with @p suffix, @c 0 otherwise.
 */
int EXPORT dg_strendswith(const char *s, const char *suffix);

/**
 * @brief Wide counterpart to dg_strendswith().
 * @param s      Wide string to test.
 * @param suffix Wide suffix to match.
 * @return @c 1 if @p s ends with @p suffix, @c 0 otherwise.
 */
int EXPORT dg_strendswith_w(const wchar_t *s, const wchar_t *suffix);

/**
 * @brief Locate a binary byte sequence @p needle inside @p haystack (GNU @c memmem).
 *
 * Handles embedded NUL bytes; uses Boyer-Moore-Horspool skipping for needles >= 4 bytes.
 *
 * @param haystack     Pointer to memory block to search.
 * @param haystack_len Length of @p haystack in bytes.
 * @param needle       Pointer to byte sequence to locate.
 * @param needle_len   Length of @p needle in bytes (0 returns @p haystack).
 * @return Pointer to first match, or @c NULL if not found.
 */
void EXPORT *dg_memmem(const void *haystack, size_t haystack_len,
                       const void *needle, size_t needle_len);

/**
 * @brief Locate the last occurrence of byte @p c in @p buf (GNU @c memrchr).
 *
 * @param buf Memory block to search backwards.
 * @param c   Byte value (converted to @c unsigned @c char).
 * @param n   Number of bytes in @p buf.
 * @return Pointer to last matching byte, or @c NULL if not found.
 */
void EXPORT *dg_memrchr(const void *buf, int c, size_t n);

/* =========================================================================
 * In-place transformations (ASCII case, reverse, trim)
 * ========================================================================= */

/**
 * @brief Convert ASCII uppercase letters in @p s to lowercase in-place.
 *
 * @param s Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @return @p s.
 */
char EXPORT *dg_strlwr(char *s);

/**
 * @brief Wide counterpart to dg_strlwr() (converts ASCII A-Z in-place).
 * @param s Mutable NUL-terminated wide string.
 * @return @p s.
 */
wchar_t EXPORT *dg_strlwr_w(wchar_t *s);

/**
 * @brief Convert ASCII lowercase letters in @p s to uppercase in-place.
 *
 * @param s Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @return @p s.
 */
char EXPORT *dg_strupr(char *s);

/**
 * @brief Wide counterpart to dg_strupr() (converts ASCII a-z in-place).
 * @param s Mutable NUL-terminated wide string.
 * @return @p s.
 */
wchar_t EXPORT *dg_strupr_w(wchar_t *s);

/**
 * @brief Reverse a NUL-terminated string in-place.
 *
 * @param s Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @return @p s.
 */
char EXPORT *dg_strrev(char *s);

/**
 * @brief Reverse a NUL-terminated wide string in-place.
 *
 * @param s Mutable NUL-terminated wide string (returns @c NULL if @c NULL).
 * @return @p s.
 */
wchar_t EXPORT *dg_strrev_w(wchar_t *s);

/**
 * @brief Strip leading and trailing ASCII whitespace (@c ' ', @c '\\t', @c '\\n',
 *        @c '\\r', @c '\\v', @c '\\f') from @p s in-place (zero allocation).
 *
 * Shifts remaining characters to index 0 via @c memmove() so the returned
 * pointer is identical to @p s (safe to pass to @c free() / dg_strfree()).
 *
 * @param s Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @return @p s.
 */
char EXPORT *dg_strtrim(char *s);

/**
 * @brief Wide counterpart to dg_strtrim() (in-place, zero allocation).
 *
 * @param s Mutable NUL-terminated wide string (returns @c NULL if @c NULL).
 * @return @p s.
 */
wchar_t EXPORT *dg_strtrim_w(wchar_t *s);

/**
 * @brief Strip leading ASCII whitespace from @p s in-place (zero allocation).
 *
 * Shifts remaining characters to index 0 via @c memmove() so the returned
 * pointer is identical to @p s (safe to pass to @c free() / dg_strfree()).
 *
 * @param s Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @return @p s.
 */
char EXPORT *dg_strtrimleft(char *s);

/**
 * @brief Wide counterpart to dg_strtrimleft() (in-place, zero allocation).
 *
 * @param s Mutable NUL-terminated wide string (returns @c NULL if @c NULL).
 * @return @p s.
 */
wchar_t EXPORT *dg_strtrimleft_w(wchar_t *s);

/**
 * @brief Strip trailing ASCII whitespace from @p s in-place (zero allocation).
 *
 * @param s Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @return @p s.
 */
char EXPORT *dg_strtrimright(char *s);

/**
 * @brief Wide counterpart to dg_strtrimright() (in-place, zero allocation).
 *
 * @param s Mutable NUL-terminated wide string (returns @c NULL if @c NULL).
 * @return @p s.
 */
wchar_t EXPORT *dg_strtrimright_w(wchar_t *s);

/* =========================================================================
 * In-place BASIC-style slicing, insertion & erasure (zero allocation)
 * ========================================================================= */

/**
 * @brief Keep at most @p count leftmost bytes of @p s in-place (zero allocation).
 *
 * Truncates @p s in-place by writing a NUL terminator at index @p count if
 * @c strlen(s) > @p count. Never allocates heap memory.
 *
 * @param s     Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @param count Maximum number of leading bytes to retain.
 * @return @p s.
 * @sa dg_strleft()
 */
char EXPORT *dg_strleft_ip(char *s, size_t count);

/**
 * @brief Wide counterpart to dg_strleft_ip() (in-place, zero allocation).
 *
 * @param s     Mutable NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param count Maximum number of leading @c wchar_t units to retain.
 * @return @p s.
 * @sa dg_strleft_w()
 */
wchar_t EXPORT *dg_strleft_ip_w(wchar_t *s, size_t count);

/**
 * @brief Keep at most @p count rightmost bytes of @p s in-place (zero allocation).
 *
 * Shifts the trailing slice to index 0 via @c memmove() and NUL-terminates.
 * Never allocates heap memory; returned pointer is identical to @p s.
 *
 * @param s     Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @param count Maximum number of trailing bytes to retain.
 * @return @p s.
 * @sa dg_strright()
 */
char EXPORT *dg_strright_ip(char *s, size_t count);

/**
 * @brief Wide counterpart to dg_strright_ip() (in-place, zero allocation).
 *
 * @param s     Mutable NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param count Maximum number of trailing @c wchar_t units to retain.
 * @return @p s.
 * @sa dg_strright_w()
 */
wchar_t EXPORT *dg_strright_ip_w(wchar_t *s, size_t count);

/**
 * @brief Keep up to @p count bytes starting at 0-based @p start in-place (zero allocation).
 *
 * Shifts the selected substring to index 0 via @c memmove() and NUL-terminates.
 * Sets @p s to @c "" if @p start >= @c strlen(s) or @p count == 0. Never allocates.
 *
 * @param s     Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @param start Zero-based starting byte offset.
 * @param count Maximum number of bytes to retain.
 * @return @p s.
 * @sa dg_strmid()
 */
char EXPORT *dg_strmid_ip(char *s, size_t start, size_t count);

/**
 * @brief Wide counterpart to dg_strmid_ip() (in-place, zero allocation).
 *
 * @param s     Mutable NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param start Zero-based starting @c wchar_t offset.
 * @param count Maximum number of @c wchar_t units to retain.
 * @return @p s.
 * @sa dg_strmid_w()
 */
wchar_t EXPORT *dg_strmid_ip_w(wchar_t *s, size_t start, size_t count);

/**
 * @brief Insert @p ins into mutable buffer @p dst at 0-based index @p pos in-place
 *        (zero allocation, overflow-proof).
 *
 * Never writes past @p dst_size bytes and always guarantees NUL termination
 * when @p dst_size > 0. If the combined result exceeds @p dst_size - 1 bytes,
 * characters beyond the buffer capacity are safely truncated. @p pos is clamped
 * to the current string length.
 *
 * @param dst      Destination mutable string buffer (returns @c NULL if @c NULL or @p dst_size == 0).
 * @param dst_size Total capacity of @p dst in bytes (including terminating NUL).
 * @param pos      Zero-based byte insertion offset (clamped to current length).
 * @param ins      NUL-terminated string to insert (NULL or empty is a no-op).
 * @return @p dst, or @c NULL if @p dst is @c NULL or @p dst_size == 0.
 * @sa dg_strinsert()
 */
char EXPORT *dg_strinsert_ip(char *dst, size_t dst_size, size_t pos, const char *ins);

/**
 * @brief Wide counterpart to dg_strinsert_ip() (in-place, zero allocation).
 *
 * @param dst       Destination mutable wide string buffer.
 * @param dst_units Total capacity of @p dst in @c wchar_t units (including NUL).
 * @param pos       Zero-based @c wchar_t insertion offset (clamped to current length).
 * @param ins       NUL-terminated wide string to insert (NULL or empty is a no-op).
 * @return @p dst, or @c NULL if @p dst is @c NULL or @p dst_units == 0.
 * @sa dg_strinsert_w()
 */
wchar_t EXPORT *dg_strinsert_ip_w(wchar_t *dst, size_t dst_units, size_t pos, const wchar_t *ins);

/**
 * @brief Erase up to @p count bytes starting at 0-based index @p pos in-place
 *        (zero allocation).
 *
 * Shifts the trailing suffix left via @c memmove() and NUL-terminates.
 * No-op if @p pos >= @c strlen(s) or @p count == 0.
 *
 * @param s     Mutable NUL-terminated string (returns @c NULL if @c NULL).
 * @param pos   Zero-based starting byte offset.
 * @param count Maximum number of bytes to remove.
 * @return @p s.
 */
char EXPORT *dg_strerase_ip(char *s, size_t pos, size_t count);

/**
 * @brief Wide counterpart to dg_strerase_ip() (in-place, zero allocation).
 *
 * @param s     Mutable NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param pos   Zero-based starting @c wchar_t offset.
 * @param count Maximum number of @c wchar_t units to remove.
 * @return @p s.
 */
wchar_t EXPORT *dg_strerase_ip_w(wchar_t *s, size_t pos, size_t count);

/**
 * @brief Left-justify @p dst in-place within @p spaces columns by padding trailing spaces
 *        (zero allocation, overflow-proof).
 *
 * Target width @p spaces is safely clamped to @p dst_size - 1. If the existing
 * string is already at least @p spaces bytes long, @p dst is unchanged.
 *
 * @param dst      Mutable destination string buffer.
 * @param dst_size Total capacity of @p dst in bytes (including NUL).
 * @param spaces   Target field width in bytes.
 * @return @p dst, or @c NULL if @p dst is @c NULL or @p dst_size == 0.
 * @sa dg_strleft_justify()
 */
char EXPORT *dg_strleft_justify_ip(char *dst, size_t dst_size, const size_t spaces);

/**
 * @brief Wide counterpart to dg_strleft_justify_ip() (in-place, zero allocation).
 *
 * @param dst       Mutable destination wide string buffer.
 * @param dst_units Total capacity of @p dst in @c wchar_t units (including NUL).
 * @param spaces    Target field width in @c wchar_t units.
 * @return @p dst, or @c NULL if @p dst is @c NULL or @p dst_units == 0.
 * @sa dg_strleft_justify_w()
 */
wchar_t EXPORT *dg_strleft_justify_ip_w(wchar_t *dst, size_t dst_units, const size_t spaces);

/**
 * @brief Center @p dst in-place within @p spaces columns by padding spaces on both sides
 *        (zero allocation, overflow-proof).
 *
 * Target width @p spaces is safely clamped to @p dst_size - 1. When total
 * padding is odd, the extra space is placed on the right.
 *
 * @param dst      Mutable destination string buffer.
 * @param dst_size Total capacity of @p dst in bytes (including NUL).
 * @param spaces   Target field width in bytes.
 * @return @p dst, or @c NULL if @p dst is @c NULL or @p dst_size == 0.
 * @sa dg_strcenter()
 */
char EXPORT *dg_strcenter_ip(char *dst, size_t dst_size, const size_t spaces);

/**
 * @brief Wide counterpart to dg_strcenter_ip() (in-place, zero allocation).
 *
 * @param dst       Mutable destination wide string buffer.
 * @param dst_units Total capacity of @p dst in @c wchar_t units (including NUL).
 * @param spaces    Target field width in @c wchar_t units.
 * @return @p dst, or @c NULL if @p dst is @c NULL or @p dst_units == 0.
 * @sa dg_strcenter_w()
 */
wchar_t EXPORT *dg_strcenter_ip_w(wchar_t *dst, size_t dst_units, const size_t spaces);

/**
 * @brief Right-justify @p dst in-place within @p spaces columns by padding leading spaces
 *        (zero allocation, overflow-proof).
 *
 * Target width @p spaces is safely clamped to @p dst_size - 1. If the existing
 * string is already at least @p spaces bytes long, @p dst is unchanged.
 *
 * @param dst      Mutable destination string buffer.
 * @param dst_size Total capacity of @p dst in bytes (including NUL).
 * @param spaces   Target field width in bytes.
 * @return @p dst, or @c NULL if @p dst is @c NULL or @p dst_size == 0.
 * @sa dg_strright_justify()
 */
char EXPORT *dg_strright_justify_ip(char *dst, size_t dst_size, const size_t spaces);

/**
 * @brief Wide counterpart to dg_strright_justify_ip() (in-place, zero allocation).
 *
 * @param dst       Mutable destination wide string buffer.
 * @param dst_units Total capacity of @p dst in @c wchar_t units (including NUL).
 * @param spaces    Target field width in @c wchar_t units.
 * @return @p dst, or @c NULL if @p dst is @c NULL or @p dst_units == 0.
 * @sa dg_strright_justify_w()
 */
wchar_t EXPORT *dg_strright_justify_ip_w(wchar_t *dst, size_t dst_units, const size_t spaces);

/* =========================================================================
 * BASIC-style slicing & insertion (heap-allocated; free with dg_strfree)
 * ========================================================================= */

/**
 * @brief Extract up to @p count leftmost bytes of @p s (BASIC @c LEFT$).
 *
 * Clamped safely to the length of @p s. Release the returned string with
 * dg_strfree().
 *
 * @param s     Source NUL-terminated string (returns @c NULL if @c NULL).
 * @param count Maximum number of bytes to copy from the start of @p s.
 * @return Newly allocated NUL-terminated substring, or @c NULL on error/OOM.
 */
char EXPORT *dg_strleft(const char *s, size_t count);

/**
 * @brief Wide counterpart to dg_strleft() (BASIC @c LEFT$).
 *
 * Release the returned wide string with dg_strfree().
 *
 * @param s     Source NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param count Maximum number of @c wchar_t units to copy from the start.
 * @return Newly allocated NUL-terminated wide substring, or @c NULL on error/OOM.
 */
wchar_t EXPORT *dg_strleft_w(const wchar_t *s, size_t count);

/**
 * @brief Extract up to @p count rightmost bytes of @p s (BASIC @c RIGHT$).
 *
 * Clamped safely to the length of @p s. Release the returned string with
 * dg_strfree().
 *
 * @param s     Source NUL-terminated string (returns @c NULL if @c NULL).
 * @param count Maximum number of bytes to copy from the end of @p s.
 * @return Newly allocated NUL-terminated substring, or @c NULL on error/OOM.
 */
char EXPORT *dg_strright(const char *s, size_t count);

/**
 * @brief Wide counterpart to dg_strright() (BASIC @c RIGHT$).
 *
 * Release the returned wide string with dg_strfree().
 *
 * @param s     Source NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param count Maximum number of @c wchar_t units to copy from the end.
 * @return Newly allocated NUL-terminated wide substring, or @c NULL on error/OOM.
 */
wchar_t EXPORT *dg_strright_w(const wchar_t *s, size_t count);

/**
 * @brief Extract up to @p count bytes starting at 0-based index @p start (BASIC @c MID$).
 *
 * Returns a newly allocated empty string @c "" if @p start >= @c strlen(s) or
 * @p count == 0. Release the returned string with dg_strfree().
 *
 * @param s     Source NUL-terminated string (returns @c NULL if @c NULL).
 * @param start Zero-based starting byte offset.
 * @param count Maximum number of bytes to extract.
 * @return Newly allocated NUL-terminated substring, or @c NULL on error/OOM.
 */
char EXPORT *dg_strmid(const char *s, size_t start, size_t count);

/**
 * @brief Wide counterpart to dg_strmid() (BASIC @c MID$).
 *
 * Release the returned wide string with dg_strfree().
 *
 * @param s     Source NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param start Zero-based starting @c wchar_t offset.
 * @param count Maximum number of @c wchar_t units to extract.
 * @return Newly allocated NUL-terminated wide substring, or @c NULL on error/OOM.
 */
wchar_t EXPORT *dg_strmid_w(const wchar_t *s, size_t start, size_t count);

/**
 * @brief Return a new string with @p ins inserted into @p s at 0-based index @p pos.
 *
 * If @p pos exceeds the length of @p s, @p ins is appended at the end. Passing
 * @c NULL for @p ins inserts an empty string (producing a duplicate of @p s).
 * Checks for size arithmetic overflow before allocating. Release with dg_strfree().
 *
 * @param s   Base NUL-terminated string (returns @c NULL if @c NULL).
 * @param pos Zero-based byte insertion offset (clamped to @c strlen(s)).
 * @param ins NUL-terminated string to insert (NULL treated as @c "").
 * @return Newly allocated NUL-terminated result string, or @c NULL on overflow/OOM.
 */
char EXPORT *dg_strinsert(const char *s, size_t pos, const char *ins);

/**
 * @brief Wide counterpart to dg_strinsert().
 *
 * Release the returned wide string with dg_strfree().
 *
 * @param s   Base NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param pos Zero-based @c wchar_t insertion offset (clamped to length of @p s).
 * @param ins NUL-terminated wide string to insert (NULL treated as @c L"").
 * @return Newly allocated NUL-terminated wide result, or @c NULL on overflow/OOM.
 */
wchar_t EXPORT *dg_strinsert_w(const wchar_t *s, size_t pos, const wchar_t *ins);

/**
 * @brief Return a newly allocated copy of @p s left-justified in @p spaces columns.
 *
 * Pads with trailing ASCII spaces when @c strlen(s) < @p spaces; otherwise
 * duplicates @p s unchanged. Release the returned string with dg_strfree().
 *
 * @param s      Source NUL-terminated string (returns @c NULL if @c NULL).
 * @param spaces Target field width in bytes.
 * @return Newly allocated NUL-terminated string, or @c NULL on overflow/OOM.
 * @sa dg_strleft_justify_ip()
 */
char EXPORT *dg_strleft_justify(const char *s, const size_t spaces);

/**
 * @brief Wide counterpart to dg_strleft_justify().
 *
 * Release the returned wide string with dg_strfree() or dg_strfree_w().
 *
 * @param s      Source NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param spaces Target field width in @c wchar_t units.
 * @return Newly allocated NUL-terminated wide string, or @c NULL on overflow/OOM.
 * @sa dg_strleft_justify_ip_w()
 */
wchar_t EXPORT *dg_strleft_justify_w(const wchar_t *s, const size_t spaces);

/**
 * @brief Return a newly allocated copy of @p s centered in @p spaces columns.
 *
 * Pads with ASCII spaces on both sides (`left_pad = pad / 2`, `right_pad = pad - left_pad`)
 * when @c strlen(s) < @p spaces; otherwise duplicates @p s unchanged. Release with dg_strfree().
 *
 * @param s      Source NUL-terminated string (returns @c NULL if @c NULL).
 * @param spaces Target field width in bytes.
 * @return Newly allocated NUL-terminated string, or @c NULL on overflow/OOM.
 * @sa dg_strcenter_ip()
 */
char EXPORT *dg_strcenter(const char *s, const size_t spaces);

/**
 * @brief Wide counterpart to dg_strcenter().
 *
 * Release the returned wide string with dg_strfree() or dg_strfree_w().
 *
 * @param s      Source NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param spaces Target field width in @c wchar_t units.
 * @return Newly allocated NUL-terminated wide string, or @c NULL on overflow/OOM.
 * @sa dg_strcenter_ip_w()
 */
wchar_t EXPORT *dg_strcenter_w(const wchar_t *s, const size_t spaces);

/**
 * @brief Return a newly allocated copy of @p s right-justified in @p spaces columns.
 *
 * Pads with leading ASCII spaces when @c strlen(s) < @p spaces; otherwise
 * duplicates @p s unchanged. Release the returned string with dg_strfree().
 *
 * @param s      Source NUL-terminated string (returns @c NULL if @c NULL).
 * @param spaces Target field width in bytes.
 * @return Newly allocated NUL-terminated string, or @c NULL on overflow/OOM.
 * @sa dg_strright_justify_ip()
 */
char EXPORT *dg_strright_justify(const char *s, const size_t spaces);

/**
 * @brief Wide counterpart to dg_strright_justify().
 *
 * Release the returned wide string with dg_strfree() or dg_strfree_w().
 *
 * @param s      Source NUL-terminated wide string (returns @c NULL if @c NULL).
 * @param spaces Target field width in @c wchar_t units.
 * @return Newly allocated NUL-terminated wide string, or @c NULL on overflow/OOM.
 * @sa dg_strright_justify_ip_w()
 */
wchar_t EXPORT *dg_strright_justify_w(const wchar_t *s, const size_t spaces);

#ifdef __cplusplus
}
#endif

/* =========================================================================
 * Autoconf-friendly fallback compatibility macros
 * Native libc routines are used whenever HAVE_<FUNC> is defined in config.h;
 * dg_* symbols always remain available directly.
 * Define DG_STR_NO_COMPAT before including dgstr.h to disable all macros.
 * ========================================================================= */
#ifndef DG_STR_NO_COMPAT
/** @name Autoconf-Friendly Narrow String Fallback Aliases
 *  @{
 */
#  ifndef HAVE_STREND
#    define strend         dg_strend         /**< Fallback alias for dg_strend(). */
#  endif
#  ifndef HAVE_STRNLEN
#    define strnlen        dg_strnlen        /**< Fallback alias for dg_strnlen(). */
#  endif
#  ifndef HAVE_STRCHRNUL
#    define strchrnul      dg_strchrnul      /**< Fallback alias for dg_strchrnul(). */
#  endif
#  ifndef HAVE_STPCPY
#    define stpcpy         dg_stpcpy         /**< Fallback alias for dg_stpcpy(). */
#  endif
#  ifndef HAVE_STPNCPY
#    define stpncpy        dg_stpncpy        /**< Fallback alias for dg_stpncpy(). */
#  endif
#  ifndef HAVE_STRLCPY
#    define strlcpy        dg_strlcpy        /**< Fallback alias for dg_strlcpy(). */
#  endif
#  ifndef HAVE_STRLCAT
#    define strlcat        dg_strlcat        /**< Fallback alias for dg_strlcat(). */
#  endif
#  ifndef HAVE_STRDUP
#    define strdup         dg_strdup         /**< Fallback alias for dg_strdup(). */
#  endif
#  ifndef HAVE_STRNDUP
#    define strndup        dg_strndup        /**< Fallback alias for dg_strndup(). */
#  endif
#  ifndef HAVE_MEMDUP
#    define memdup         dg_memdup         /**< Fallback alias for dg_memdup(). */
#  endif
#  ifndef HAVE_STRTOK
#    define strtok         dg_strtok         /**< Fallback alias for dg_strtok(). */
#  endif
#  ifndef HAVE_STRTOK_R
#    define strtok_r       dg_strtok_r       /**< Fallback alias for dg_strtok_r(). */
#  endif
#  ifndef HAVE_STRSEP
#    define strsep         dg_strsep         /**< Fallback alias for dg_strsep(). */
#  endif
#  if !defined(HAVE_STRCASECMP) && !defined(strcasecmp)
#    define strcasecmp     dg_strcasecmp     /**< Fallback alias for dg_strcasecmp(). */
#  endif
#  if !defined(HAVE_STRNCASECMP) && !defined(strncasecmp)
#    define strncasecmp    dg_strncasecmp    /**< Fallback alias for dg_strncasecmp(). */
#  endif
#  if !defined(HAVE_STRICMP) && !defined(stricmp)
#    define stricmp        dg_strcasecmp     /**< Fallback alias for dg_strcasecmp(). */
#  endif
#  if !defined(HAVE_STRNICMP) && !defined(strnicmp)
#    define strnicmp       dg_strncasecmp    /**< Fallback alias for dg_strncasecmp(). */
#  endif
#  ifndef HAVE_STRCASESTR
#    define strcasestr     dg_strcasestr     /**< Fallback alias for dg_strcasestr(). */
#  endif
#  ifndef HAVE_STRRSTR
#    define strrstr        dg_strrstr        /**< Fallback alias for dg_strrstr(). */
#  endif
#  ifndef HAVE_STRSTARTSWITH
#    define strstartswith  dg_strstartswith  /**< Fallback alias for dg_strstartswith(). */
#  endif
#  ifndef HAVE_STRENDSWITH
#    define strendswith    dg_strendswith    /**< Fallback alias for dg_strendswith(). */
#  endif
#  ifndef HAVE_MEMMEM
#    define memmem         dg_memmem         /**< Fallback alias for dg_memmem(). */
#  endif
#  ifndef HAVE_MEMRCHR
#    define memrchr        dg_memrchr        /**< Fallback alias for dg_memrchr(). */
#  endif
#  ifndef HAVE_STRLWR
#    define strlwr         dg_strlwr         /**< Fallback alias for dg_strlwr(). */
#  endif
#  ifndef HAVE_STRUPR
#    define strupr         dg_strupr         /**< Fallback alias for dg_strupr(). */
#  endif
#  ifndef HAVE_STRREV
#    define strrev         dg_strrev         /**< Fallback alias for dg_strrev(). */
#  endif
#  ifndef HAVE_STRTRIM
#    define strtrim        dg_strtrim        /**< Fallback alias for dg_strtrim(). */
#  endif
#  ifndef HAVE_STRTRIMLEFT
#    define strtrimleft    dg_strtrimleft    /**< Fallback alias for dg_strtrimleft(). */
#  endif
#  ifndef HAVE_STRTRIMRIGHT
#    define strtrimright   dg_strtrimright   /**< Fallback alias for dg_strtrimright(). */
#  endif
#  ifndef HAVE_STRLEFT
#    define strleft        dg_strleft        /**< Fallback alias for dg_strleft(). */
#  endif
#  ifndef HAVE_STRRIGHT
#    define strright       dg_strright       /**< Fallback alias for dg_strright(). */
#  endif
#  ifndef HAVE_STRMID
#    define strmid         dg_strmid         /**< Fallback alias for dg_strmid(). */
#  endif
#  ifndef HAVE_STRINSERT
#    define strinsert      dg_strinsert      /**< Fallback alias for dg_strinsert(). */
#  endif
#  ifndef HAVE_STRLEFT_IP
#    define strleft_ip     dg_strleft_ip     /**< Fallback alias for dg_strleft_ip(). */
#  endif
#  ifndef HAVE_STRRIGHT_IP
#    define strright_ip    dg_strright_ip    /**< Fallback alias for dg_strright_ip(). */
#  endif
#  ifndef HAVE_STRMID_IP
#    define strmid_ip      dg_strmid_ip      /**< Fallback alias for dg_strmid_ip(). */
#  endif
#  ifndef HAVE_STRINSERT_IP
#    define strinsert_ip   dg_strinsert_ip   /**< Fallback alias for dg_strinsert_ip(). */
#  endif
#  ifndef HAVE_STRERASE_IP
#    define strerase_ip         dg_strerase_ip         /**< Fallback alias for dg_strerase_ip(). */
#  endif
#  ifndef HAVE_STRLEFT_JUSTIFY
#    define strleft_justify     dg_strleft_justify     /**< Fallback alias for dg_strleft_justify(). */
#  endif
#  ifndef HAVE_STRCENTER
#    define strcenter           dg_strcenter           /**< Fallback alias for dg_strcenter(). */
#  endif
#  ifndef HAVE_STRRIGHT_JUSTIFY
#    define strright_justify    dg_strright_justify    /**< Fallback alias for dg_strright_justify(). */
#  endif
#  ifndef HAVE_STRLEFT_JUSTIFY_IP
#    define strleft_justify_ip  dg_strleft_justify_ip  /**< Fallback alias for dg_strleft_justify_ip(). */
#  endif
#  ifndef HAVE_STRCENTER_IP
#    define strcenter_ip        dg_strcenter_ip        /**< Fallback alias for dg_strcenter_ip(). */
#  endif
#  ifndef HAVE_STRRIGHT_JUSTIFY_IP
#    define strright_justify_ip dg_strright_justify_ip /**< Fallback alias for dg_strright_justify_ip(). */
#  endif
/** @} */

/** @name Autoconf-Friendly Wide String Fallback Aliases
 *  @{
 */
#  ifndef HAVE_STREND_W
#    define strend_w       dg_strend_w       /**< Fallback alias for dg_strend_w(). */
#  endif
#  ifndef HAVE_WCSNLEN
#    define wcsnlen        dg_strnlen_w      /**< Fallback alias for dg_strnlen_w(). */
#  endif
#  ifndef HAVE_WCSLEN
#    define wcslen         dg_wcslen         /**< Fallback alias for dg_wcslen(). */
#  endif
#  ifndef HAVE_WCSCMP
#    define wcscmp         dg_wcscmp         /**< Fallback alias for dg_wcscmp(). */
#  endif
#  ifndef HAVE_WCSNCMP
#    define wcsncmp        dg_wcsncmp        /**< Fallback alias for dg_wcsncmp(). */
#  endif
#  ifndef HAVE_WCSCHR
#    define wcschr         dg_wcschr         /**< Fallback alias for dg_wcschr(). */
#  endif
#  ifndef HAVE_WCSRCHR
#    define wcsrchr        dg_wcsrchr        /**< Fallback alias for dg_wcsrchr(). */
#  endif
#  ifndef HAVE_WCSSTR
#    define wcsstr         dg_wcsstr         /**< Fallback alias for dg_wcsstr(). */
#  endif
#  ifndef HAVE_WCSCHRNUL
#    define wcschrnul      dg_strchrnul_w    /**< Fallback alias for dg_strchrnul_w(). */
#  endif
#  ifndef HAVE_WCPCPY
#    define wcpcpy         dg_stpcpy_w       /**< Fallback alias for dg_stpcpy_w(). */
#  endif
#  ifndef HAVE_WCPNCPY
#    define wcpncpy        dg_stpncpy_w      /**< Fallback alias for dg_stpncpy_w(). */
#  endif
#  ifndef HAVE_WCSLCPY
#    define wcslcpy        dg_strlcpy_w      /**< Fallback alias for dg_strlcpy_w(). */
#  endif
#  ifndef HAVE_WCSLCAT
#    define wcslcat        dg_strlcat_w      /**< Fallback alias for dg_strlcat_w(). */
#  endif
#  ifndef HAVE_WCSDUP
#    define wcsdup         dg_strdup_w       /**< Fallback alias for dg_strdup_w(). */
#  endif
#  ifndef HAVE_WCSNDUP
#    define wcsndup        dg_strndup_w      /**< Fallback alias for dg_strndup_w(). */
#  endif
#  ifndef HAVE_WCSTOK_R
#    define wcstok_r       dg_strtok_r_w     /**< Fallback alias for dg_strtok_r_w(). */
#  endif
#  ifndef HAVE_WCSSEP
#    define wcssep         dg_strsep_w       /**< Fallback alias for dg_strsep_w(). */
#  endif
#  if !defined(HAVE_WCSCASECMP) && !defined(wcscasecmp)
#    define wcscasecmp     dg_strcasecmp_w   /**< Fallback alias for dg_strcasecmp_w(). */
#  endif
#  if !defined(HAVE_WCSNCASECMP) && !defined(wcsncasecmp)
#    define wcsncasecmp    dg_strncasecmp_w  /**< Fallback alias for dg_strncasecmp_w(). */
#  endif
#  if !defined(HAVE_WCSICMP) && !defined(wcsicmp)
#    define wcsicmp        dg_strcasecmp_w   /**< Fallback alias for dg_strcasecmp_w(). */
#  endif
#  if !defined(HAVE_WCSNICMP) && !defined(wcsnicmp)
#    define wcsnicmp       dg_strncasecmp_w  /**< Fallback alias for dg_strncasecmp_w(). */
#  endif
#  ifndef HAVE_WCSCASESTR
#    define wcscasestr     dg_strcasestr_w   /**< Fallback alias for dg_strcasestr_w(). */
#  endif
#  ifndef HAVE_WCSRSTR
#    define wcsrstr        dg_strrstr_w      /**< Fallback alias for dg_strrstr_w(). */
#  endif
#  ifndef HAVE_WCSSTARTSWITH
#    define wcsstartswith  dg_strstartswith_w /**< Fallback alias for dg_strstartswith_w(). */
#  endif
#  ifndef HAVE_WCSENDSWITH
#    define wcsendswith    dg_strendswith_w  /**< Fallback alias for dg_strendswith_w(). */
#  endif
#  ifndef HAVE_WCSLWR
#    define wcslwr         dg_strlwr_w       /**< Fallback alias for dg_strlwr_w(). */
#  endif
#  ifndef HAVE_WCSUPR
#    define wcsupr         dg_strupr_w       /**< Fallback alias for dg_strupr_w(). */
#  endif
#  ifndef HAVE_WCSREV
#    define wcsrev         dg_strrev_w       /**< Fallback alias for dg_strrev_w(). */
#  endif
#  ifndef HAVE_WCSTRIM
#    define wcstrim        dg_strtrim_w      /**< Fallback alias for dg_strtrim_w(). */
#  endif
#  ifndef HAVE_WCSTRIMLEFT
#    define wcstrimleft    dg_strtrimleft_w  /**< Fallback alias for dg_strtrimleft_w(). */
#  endif
#  ifndef HAVE_WCSTRIMRIGHT
#    define wcstrimright   dg_strtrimright_w /**< Fallback alias for dg_strtrimright_w(). */
#  endif
#  ifndef HAVE_WCSLEFT
#    define wcsleft        dg_strleft_w      /**< Fallback alias for dg_strleft_w(). */
#  endif
#  ifndef HAVE_WCSRIGHT
#    define wcsright       dg_strright_w     /**< Fallback alias for dg_strright_w(). */
#  endif
#  ifndef HAVE_WCSMID
#    define wcsmid         dg_strmid_w       /**< Fallback alias for dg_strmid_w(). */
#  endif
#  ifndef HAVE_WCSINSERT
#    define wcsinsert      dg_strinsert_w    /**< Fallback alias for dg_strinsert_w(). */
#  endif
#  ifndef HAVE_WCSLEFT_IP
#    define wcsleft_ip     dg_strleft_ip_w   /**< Fallback alias for dg_strleft_ip_w(). */
#  endif
#  ifndef HAVE_WCSRIGHT_IP
#    define wcsright_ip    dg_strright_ip_w  /**< Fallback alias for dg_strright_ip_w(). */
#  endif
#  ifndef HAVE_WCSMID_IP
#    define wcsmid_ip      dg_strmid_ip_w    /**< Fallback alias for dg_strmid_ip_w(). */
#  endif
#  ifndef HAVE_WCSINSERT_IP
#    define wcsinsert_ip   dg_strinsert_ip_w /**< Fallback alias for dg_strinsert_ip_w(). */
#  endif
#  ifndef HAVE_WCSERASE_IP
#    define wcserase_ip         dg_strerase_ip_w         /**< Fallback alias for dg_strerase_ip_w(). */
#  endif
#  ifndef HAVE_WCSLEFT_JUSTIFY
#    define wcsleft_justify     dg_strleft_justify_w     /**< Fallback alias for dg_strleft_justify_w(). */
#  endif
#  ifndef HAVE_WCSCENTER
#    define wcscenter           dg_strcenter_w           /**< Fallback alias for dg_strcenter_w(). */
#  endif
#  ifndef HAVE_WCSRIGHT_JUSTIFY
#    define wcsright_justify    dg_strright_justify_w    /**< Fallback alias for dg_strright_justify_w(). */
#  endif
#  ifndef HAVE_WCSLEFT_JUSTIFY_IP
#    define wcsleft_justify_ip  dg_strleft_justify_ip_w  /**< Fallback alias for dg_strleft_justify_ip_w(). */
#  endif
#  ifndef HAVE_WCSCENTER_IP
#    define wcscenter_ip        dg_strcenter_ip_w        /**< Fallback alias for dg_strcenter_ip_w(). */
#  endif
#  ifndef HAVE_WCSRIGHT_JUSTIFY_IP
#    define wcsright_justify_ip dg_strright_justify_ip_w /**< Fallback alias for dg_strright_justify_ip_w(). */
#  endif
/** @} */
#endif /* DG_STR_NO_COMPAT */


/**
 * @example sample_dgstr.c
 * Beginner tutorial & benchmark for the portable ANSI C89 extended
 */
#endif /* DGSTR_H */
