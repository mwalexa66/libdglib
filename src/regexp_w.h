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
 * @file regexp_w.h
 * @brief Native wide-character (@c wchar_t) Unicode regular expression engine
 *        (zero UTF-8 conversion overhead on Windows NT UTF-16 & POSIX UTF-32).
 *
 * Separate companion module to @ref regexp.h operating directly on native
 * @c wchar_t code units:
 * - **Windows (NT / Win32 / Win64)**: native 16-bit UTF-16 with full surrogate
 *   pair decoding (U+10000..U+10FFFF) and fast single-instruction BMP paths.
 * - **POSIX (Linux / macOS / BSD)**: native 32-bit UTF-32 scalar values.
 *
 * Features:
 * - Reuses all @c DG_PCRE2_* compile, match, and error constants from @ref regexp.h.
 * - Hybrid **O(n) Lazy DFA / Thompson PikeVM** engine (ReDoS-safe linear time)
 *   with automatic **NFA backtracking VM** for backreferences and lookarounds.
 * - Greedy, lazy (@c *?, @c +?, @c ??, @c {m,n}?), and possessive (@c *+,
 *   @c ++, @c ?+, @c {m,n}+) quantifiers, atomic groups @c (?>...), inline
 *   flags `(?imsxU)`, named captures `(?<name>...)` / `(?P<name>...)`,
 *   backreferences `\1..\9` / `\k<name>`, lookahead `(?=...)` /
 *   `(?!...)`, bounded lookbehind `(?<=...)` / `(?<!...)`, Unicode character
 *   classes & case-folding (ASCII, Latin-1, Greek, Cyrillic, and @c towlower),
 *   and literal prefix fast scanning.
 * - Strictly compliant with ANSI C (C89/C90).
 */

#ifndef DG_REGEXP_W_H
#define DG_REGEXP_W_H

#include <stddef.h>
#include <wchar.h>
#include "libdglib.h"
#include "regexp.h"

#ifndef EXPORT
#  define EXPORT
#endif

/** @brief Sentinel wide length indicating a NUL-terminated @c wchar_t string. */
#define DG_REGEXP_W_NT DG_PCRE2_ZERO_TERMINATED

/**
 * @brief Opaque compiled native @c wchar_t regular expression handle.
 */
typedef struct dg_regexp_w dg_regexp_w;

/**
 * @brief Diagnostic compilation error details populated by @ref dg_regcompile_w.
 */
typedef struct dg_regexp_error_w {
    int code;             /**< @c DG_PCRE2_ERROR_* code (@ref DG_PCRE2_ERROR_NONE on success). */
    size_t offset;        /**< Code-unit offset in @c wchar_t units where the error occurred. */
    wchar_t msg[128];     /**< NUL-terminated wide human-readable error description. */
} dg_regexp_error_w;

/**
 * @brief Fixed-size capture span table (in @c wchar_t code-unit offsets).
 */
typedef struct dg_regexp_match_w {
    int count;                                  /**< Number of capture slots (including group 0). */
    size_t start[DG_REGEXP_MAX_CAPTURES];       /**< Capture start offsets in @c wchar_t units (@ref DG_PCRE2_UNSET if unset). */
    size_t end[DG_REGEXP_MAX_CAPTURES];         /**< Capture end offsets in @c wchar_t units (@ref DG_PCRE2_UNSET if unset). */
} dg_regexp_match_w;

/**
 * @brief Iterator callback invoked for each match found by @ref dg_regfind_all_w.
 *
 * @param match    Pointer to the current match capture spans.
 * @param subject  Original wide subject buffer passed to @ref dg_regfind_all_w.
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return Zero to continue searching, or non-zero to stop iteration immediately.
 */
typedef int (*dg_regexp_iter_fn_w)(const dg_regexp_match_w *match,
                                   const wchar_t *subject,
                                   void *user_ctx);

/**
 * @brief Replacement callback invoked for each match in @ref dg_regreplace_cb_w.
 *
 * @param match        Pointer to the current match capture spans.
 * @param subject      Original wide subject buffer passed to @ref dg_regreplace_cb_w.
 * @param out_repl_len Output parameter receiving length in @c wchar_t units
 *                     (or @ref DG_REGEXP_W_NT if NUL-terminated).
 * @param user_ctx     Caller-supplied opaque context pointer.
 * @return Heap-allocated replacement wide string (freed by the engine via @c free()),
 *         or @c NULL to substitute an empty string.
 */
typedef wchar_t *(*dg_regexp_replace_fn_w)(const dg_regexp_match_w *match,
                                           const wchar_t *subject,
                                           size_t *out_repl_len,
                                           void *user_ctx);

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Compile a NUL-terminated wide pattern into a native @ref dg_regexp_w handle.
 *
 * @param pattern NUL-terminated @c wchar_t regular expression string.
 * @param options Bitwise OR of @c DG_PCRE2_* compile flags.
 * @param err     Optional diagnostic error structure (may be @c NULL).
 * @return Compiled wide pattern handle, or @c NULL on error. Free via @ref dg_regfree_w.
 */
dg_regexp_w EXPORT *dg_regcompile_w(
    const wchar_t *pattern,
    dg_pcre2_uint32 options,
    dg_regexp_error_w *err);

/**
 * @brief Compile a length-bounded wide pattern (may contain embedded NULs) into a @ref dg_regexp_w handle.
 *
 * @param pattern     Pointer to @c wchar_t pattern units.
 * @param pattern_len Pattern length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param options     Bitwise OR of @c DG_PCRE2_* compile flags.
 * @param err         Optional diagnostic error structure (may be @c NULL).
 * @return Compiled wide pattern handle, or @c NULL on error. Free via @ref dg_regfree_w.
 */
dg_regexp_w EXPORT *dg_regcompile_len_w(
    const wchar_t *pattern,
    size_t pattern_len,
    dg_pcre2_uint32 options,
    dg_regexp_error_w *err);

/**
 * @brief Destroy a compiled wide pattern created by @ref dg_regcompile_w or @ref dg_regcompile_len_w.
 *
 * @param re Compiled pattern handle (safe to pass @c NULL).
 */
void EXPORT dg_regfree_w(dg_regexp_w *re);

/**
 * @brief Return the total number of capture slots (including group 0).
 *
 * @param re Compiled pattern handle.
 * @return Capture slot count (>= 1 for valid @p re), or @c 0 if @p re is @c NULL.
 */
int EXPORT dg_regcapture_count_w(const dg_regexp_w *re);

/**
 * @brief Look up the capture group index for a named wide capturing group.
 *
 * @param re   Compiled pattern handle.
 * @param name NUL-terminated @c wchar_t group name.
 * @return Group index (> 0) if found, or @c -1 if not found or invalid.
 */
int EXPORT dg_regnamed_group_w(const dg_regexp_w *re, const wchar_t *name);

/**
 * @brief Override the per-pattern backtracking VM step limit.
 *
 * @param re        Compiled pattern handle.
 * @param max_steps Maximum backtracking steps per search (`0` = unlimited).
 */
void EXPORT dg_regset_match_limit_w(dg_regexp_w *re, unsigned long max_steps);

/**
 * @brief Configure the maximum state budget of the pattern's Lazy DFA / PikeVM cache.
 *
 * Pass @c 0 to disable the linear-time DFA/PikeVM path and force the backtracking VM.
 *
 * @param re         Compiled pattern handle.
 * @param max_states Maximum cached states (`0` = disable DFA/PikeVM fast path).
 */
void EXPORT dg_regset_dfa_cache_limit_w(dg_regexp_w *re, unsigned long max_states);

/**
 * @brief Query whether @p re is eligible for O(n) linear-time DFA/PikeVM matching.
 *
 * Patterns without backreferences, lookarounds, or atomic/possessive constructs
 * execute in guaranteed O(n) time without exponential backtracking.
 *
 * @param re Compiled pattern handle.
 * @return @c 1 if eligible, @c 0 otherwise.
 */
int EXPORT dg_regis_dfa_eligible_w(const dg_regexp_w *re);

/**
 * @brief Match or search a wide subject using the O(n) linear-time engine directly.
 *
 * Ideal for ReDoS-safe validation and high-speed scanning directly on native
 * @c wchar_t buffers without UTF-8 conversion. Falls back transparently to the
 * backtracking VM if the pattern uses backreferences or lookarounds.
 *
 * @param re           Compiled pattern handle.
 * @param subject      Wide subject buffer.
 * @param len          Subject length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param start_offset Starting @c wchar_t code-unit offset.
 * @param exec_opts    Bitwise OR of @c DG_PCRE2_* execution flags.
 * @param out_start    Optional output receiving match start @c wchar_t offset.
 * @param out_end      Optional output receiving match end @c wchar_t offset (exclusive).
 * @return @c 1 on match, @c 0 on no match, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_regmatch_dfa_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    size_t start_offset,
    dg_pcre2_uint32 exec_opts,
    size_t *out_start,
    size_t *out_end);

/**
 * @brief Search for the first match of @p re in wide @p subject starting at @p start_offset.
 *
 * @param re           Compiled pattern handle.
 * @param subject      Wide subject buffer.
 * @param len          Subject length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param start_offset Starting @c wchar_t code-unit offset.
 * @param exec_opts    Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param match        Optional output structure populated with capture offsets on match.
 * @return @c 1 on match, @c 0 on no match, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_regsearch_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    size_t start_offset,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_match_w *match);

/**
 * @brief Search a NUL-terminated wide string from offset 0 with default options.
 *
 * @param re      Compiled pattern handle.
 * @param subject NUL-terminated wide subject string.
 * @param match   Optional output structure populated on match.
 * @return @c 1 on match, @c 0 on no match, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_regsearch_cstr_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    dg_regexp_match_w *match);

/**
 * @brief Attempt an anchored match of @p re at offset 0 of wide @p subject.
 *
 * @param re        Compiled pattern handle.
 * @param subject   Wide subject buffer.
 * @param len       Subject length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param exec_opts Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param match     Optional output structure populated on match.
 * @return @c 1 on match, @c 0 on no match, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_regmatch_start_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_match_w *match);

/**
 * @brief Iterate over all non-overlapping matches of @p re in wide @p subject.
 *
 * @param re        Compiled pattern handle.
 * @param subject   Wide subject buffer.
 * @param len       Subject length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param exec_opts Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param cb        Callback invoked for each match (return non-zero to stop early).
 * @param user_ctx  Opaque pointer forwarded to @p cb.
 * @return Number of matches delivered to @p cb (>= 0), or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_regfind_all_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_iter_fn_w cb,
    void *user_ctx);

/**
 * @brief Return a zero-copy pointer and length slice for a captured wide group.
 *
 * @param match   Populated wide match structure.
 * @param group   Capture group index (0 = full match).
 * @param subject Original wide subject buffer.
 * @param out_ptr Optional output receiving pointer to start of slice.
 * @param out_len Optional output receiving slice length in @c wchar_t units.
 * @return @c 0 on success, or @c -1 if the group is invalid or unset.
 */
int EXPORT dg_reggroup_slice_w(
    const dg_regexp_match_w *match,
    int group,
    const wchar_t *subject,
    const wchar_t **out_ptr,
    size_t *out_len);

/**
 * @brief Copy a captured wide group into a caller-provided NUL-terminated wide buffer.
 *
 * @param match    Populated wide match structure.
 * @param group    Capture group index (0 = full match).
 * @param subject  Original wide subject buffer.
 * @param dst      Destination @c wchar_t buffer.
 * @param dst_size Capacity of @p dst in @c wchar_t units (including NUL terminator).
 * @return Number of @c wchar_t units copied (excluding NUL), or @c -1 if invalid/unset.
 */
int EXPORT dg_reggroup_copy_w(
    const dg_regexp_match_w *match,
    int group,
    const wchar_t *subject,
    wchar_t *dst,
    size_t dst_size);

/**
 * @brief Perform single or global Perl-style replacement on a wide string.
 *
 * Supports @c $0..$99, @c $&, <code>$&#96;</code>, @c $', @c $$, @c ${n}, @c ${name},
 * @c $+{name}, and backslash escapes (@c \\1..@c \\9, @c \\n, @c \\r, @c \\t).
 * Release the returned buffer via @ref dg_regstrfree_w.
 *
 * @param re          Compiled wide pattern handle.
 * @param subject     Wide subject buffer.
 * @param len         Subject length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param replacement NUL-terminated wide replacement template.
 * @param global      Zero for first match only; non-zero for global replacement.
 * @param exec_opts   Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param out_len     Optional output receiving resulting length in @c wchar_t units (excluding NUL).
 * @return Newly allocated NUL-terminated wide string, or @c NULL on error/OOM.
 */
wchar_t EXPORT *dg_regreplace_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    const wchar_t *replacement,
    int global,
    dg_pcre2_uint32 exec_opts,
    size_t *out_len);

/**
 * @brief Perform single or global wide replacement using a callback to build each substitution.
 *
 * Release the returned string via @ref dg_regstrfree_w.
 *
 * @param re        Compiled wide pattern handle.
 * @param subject   Wide subject buffer.
 * @param len       Subject length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param cb        Callback producing each heap-allocated wide replacement string.
 * @param user_ctx  Opaque pointer forwarded to @p cb.
 * @param global    Zero for first match only; non-zero for all non-overlapping matches.
 * @param exec_opts Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param out_len   Optional output receiving resulting length in @c wchar_t units (excluding NUL).
 * @return Newly allocated NUL-terminated wide string, or @c NULL on error/OOM.
 */
wchar_t EXPORT *dg_regreplace_cb_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    dg_regexp_replace_fn_w cb,
    void *user_ctx,
    int global,
    dg_pcre2_uint32 exec_opts,
    size_t *out_len);

/**
 * @brief Split a wide subject into heap-allocated pieces separated by matches of @p re.
 *
 * Release the returned array via @ref dg_regsplit_free_w.
 *
 * @param re         Compiled wide delimiter pattern.
 * @param subject    Wide subject buffer.
 * @param len        Subject length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param max_splits Maximum number of splits (0 = unlimited).
 * @param exec_opts  Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param out_count  Optional output receiving the number of resulting pieces.
 * @return Array of NUL-terminated wide strings, or @c NULL on error/OOM.
 */
wchar_t EXPORT **dg_regsplit_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    size_t max_splits,
    dg_pcre2_uint32 exec_opts,
    size_t *out_count);

/**
 * @brief Free a wide string array returned by @ref dg_regsplit_w.
 *
 * @param parts Array pointer returned by @ref dg_regsplit_w (safe to pass @c NULL).
 * @param count Number of elements reported in @c out_count.
 */
void EXPORT dg_regsplit_free_w(wchar_t **parts, size_t count);

/**
 * @brief Escape all regex metacharacters in a wide literal (Perl @c quotemeta).
 *
 * Release the returned wide string via @ref dg_regstrfree_w.
 *
 * @param literal Input wide string.
 * @param len     Input length in @c wchar_t units, or @ref DG_REGEXP_W_NT.
 * @param out_len Optional output receiving escaped length in @c wchar_t units (excluding NUL).
 * @return Newly allocated NUL-terminated escaped wide string, or @c NULL on error/OOM.
 */
wchar_t EXPORT *dg_regescape_w(const wchar_t *literal, size_t len, size_t *out_len);

/**
 * @brief Free a wide string returned by @ref dg_regreplace_w, @ref dg_regreplace_cb_w, or @ref dg_regescape_w.
 *
 * @param str Wide string pointer to free (safe to pass @c NULL).
 */
void EXPORT dg_regstrfree_w(wchar_t *str);

/**
 * @brief Retrieve a wide human-readable message for any @c DG_PCRE2_ERROR_* code.
 *
 * @param errorcode Error code returned by @c dg_reg*_w or @c dg_pcre2_* functions.
 * @param buffer    Destination @c wchar_t buffer.
 * @param bufflen   Capacity of @p buffer in @c wchar_t units (including NUL).
 * @return Message length in @c wchar_t units (excluding NUL) on success,
 *         @ref DG_PCRE2_ERROR_NOMEMORY if truncated, or @ref DG_PCRE2_ERROR_BADDATA.
 */
int EXPORT dg_regerror_msg_w(int errorcode, wchar_t *buffer, size_t bufflen);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_regexp_w.c
 * Native wide-character (@c wchar_t) Unicode regex tutorial, Valgrind check & NT speed benchmark.
 */
#endif /* DG_REGEXP_W_H */
