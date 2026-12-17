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
 * @file regexp.h
 * @brief Standalone Perl-compatible regular expression (PCRE2-compatible) engine.
 *
 * Provides two layers of exported APIs, all prefixed with @c dg_ and marked
 * with @c EXPORT for DLL builds:
 * - **PCRE2-compatible core API** (@c dg_pcre2_*): exact parameter lists and
 *   semantics matching 8-bit @c libpcre2-8 (@c <pcre2.h>), allowing @c config.h
 *   to fall back seamlessly via macros when system PCRE2 is unavailable.
 * - **High-level convenience helpers** (@c dg_reg*): ergonomic search, global
 *   iteration, replacement, callback replacement, split, and escaping routines.
 *
 * Strictly conforms to ANSI C (C89/C90).
 */

#ifndef DG_REGEXP_H
#define DG_REGEXP_H

#include <stddef.h>
#include <limits.h>
#include "libdglib.h"

#ifndef EXPORT
/** @brief DLL symbol export specifier fallback when not defined by libdglib.h. */
#define EXPORT
#endif

/* ========================================================================= */
/* Portable C89/C90 PCRE2-compatible primitive types                         */
/* ========================================================================= */

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  include <stdint.h>
/** @brief 32-bit unsigned integer matching PCRE2's @c uint32_t option/count type. */
typedef uint32_t dg_pcre2_uint32;
#elif defined(_MSC_VER) && _MSC_VER >= 1600
#  include <stdint.h>
/** @brief 32-bit unsigned integer matching PCRE2's @c uint32_t option/count type. */
typedef uint32_t dg_pcre2_uint32;
#else
#  if UINT_MAX == 0xFFFFFFFFUL
/** @brief 32-bit unsigned integer matching PCRE2's @c uint32_t option/count type. */
typedef unsigned int dg_pcre2_uint32;
#  else
/** @brief 32-bit unsigned integer matching PCRE2's @c uint32_t option/count type. */
typedef unsigned long dg_pcre2_uint32;
#  endif
#endif

/** @brief 8-bit code unit type matching @c PCRE2_UCHAR8. */
typedef unsigned char dg_pcre2_uchar;

/** @brief Pointer to constant 8-bit code units matching @c PCRE2_SPTR8. */
typedef const unsigned char *dg_pcre2_sptr;

/** @brief 16-bit code unit type matching @c PCRE2_UCHAR16 (UTF-16 / Win32 @c wchar_t). */
typedef unsigned short dg_pcre2_uchar16;

/** @brief Pointer to constant 16-bit code units matching @c PCRE2_SPTR16. */
typedef const dg_pcre2_uchar16 *dg_pcre2_sptr16;

/** @brief 32-bit Unicode scalar value type matching @c PCRE2_UCHAR32 (UTF-32). */
typedef dg_pcre2_uint32 dg_pcre2_uchar32;

/** @brief Pointer to constant 32-bit code units matching @c PCRE2_SPTR32. */
typedef const dg_pcre2_uchar32 *dg_pcre2_sptr32;

/** @brief Offset/length type matching @c PCRE2_SIZE. */
typedef size_t dg_pcre2_size;

/** @brief Sentinel length indicating a NUL-terminated string (matches @c PCRE2_ZERO_TERMINATED). */
#define DG_PCRE2_ZERO_TERMINATED ((dg_pcre2_size)-1)

/** @brief Sentinel ovector offset indicating an unset capture group (matches @c PCRE2_UNSET). */
#define DG_PCRE2_UNSET           ((dg_pcre2_size)-1)

/** @brief Alias sentinel for high-level @c dg_reg* functions to compute @c strlen(). */
#define DG_REGEXP_NT             DG_PCRE2_ZERO_TERMINATED

/** @brief Maximum capture groups in @ref dg_regexp_match (group 0 is full match). */
#define DG_REGEXP_MAX_CAPTURES   64

/* ========================================================================= */
/* PCRE2-compatible compile & match option bit flags                         */
/* ========================================================================= */

/** @name Shared Compile/Match Options
 * @{ */
#define DG_PCRE2_ANCHORED                  0x80000000UL /**< Anchor match to start offset. */
#define DG_PCRE2_NO_UTF_CHECK              0x40000000UL /**< Accepted for PCRE2 compatibility. */
#define DG_PCRE2_ENDANCHORED               0x20000000UL /**< Pattern must match through end of subject. */
/** @} */

/** @name Compile Options
 * @{ */
#define DG_PCRE2_ALLOW_EMPTY_CLASS         0x00000001UL /**< Treat @c [] as an empty character class. */
#define DG_PCRE2_CASELESS                  0x00000008UL /**< Case-insensitive ASCII matching @c (?i). */
#define DG_PCRE2_DOLLAR_ENDONLY            0x00000010UL /**< @c $ matches only at end of subject. */
#define DG_PCRE2_DOTALL                    0x00000020UL /**< @c . matches newline bytes @c (?s). */
#define DG_PCRE2_DUPNAMES                  0x00000040UL /**< Allow duplicate named capture groups. */
#define DG_PCRE2_EXTENDED                  0x00000080UL /**< Ignore unescaped whitespace and @c # comments @c (?x). */
#define DG_PCRE2_MULTILINE                 0x00000400UL /**< @c ^ and @c $ match internal line boundaries @c (?m). */
#define DG_PCRE2_NO_AUTO_CAPTURE           0x00001000UL /**< Disable numbered capturing for bare @c (...). */
#define DG_PCRE2_UNGREEDY                  0x00040000UL /**< Invert default quantifier greediness @c (?U). */
#define DG_PCRE2_UTF                       0x00080000UL /**< Treat pattern and subject as UTF-8/UTF-16 code points. */
/** @} */

/** @name Match Execution Options
 * @{ */
#define DG_PCRE2_NOTBOL                    0x00000001UL /**< Offset 0 is not start-of-line. */
#define DG_PCRE2_NOTEOL                    0x00000002UL /**< End of subject is not end-of-line. */
#define DG_PCRE2_NOTEMPTY                  0x00000004UL /**< Empty string is not a valid match. */
#define DG_PCRE2_NOTEMPTY_ATSTART          0x00000008UL /**< Empty string at @c startoffset is not valid. */
#define DG_PCRE2_DFA_SHORTEST              0x00000040UL /**< Return only the shortest match in @ref dg_pcre2_dfa_match. */
#define DG_PCRE2_COPY_MATCHED_SUBJECT      0x00004000UL /**< Copy matched subject into @ref dg_pcre2_match_data. */
#define DG_PCRE2_NO_DFA                    0x00008000UL /**< Bypass the Lazy DFA cache and force the backtracking VM. */
/** @} */

/** @name Substitution Options
 * @{ */
#define DG_PCRE2_SUBSTITUTE_GLOBAL           0x00000100UL /**< Replace all non-overlapping matches. */
#define DG_PCRE2_SUBSTITUTE_EXTENDED         0x00000200UL /**< Enable extended replacement escapes (@c \\n, @c \\t, etc.). */
#define DG_PCRE2_SUBSTITUTE_UNSET_EMPTY      0x00000400UL /**< Treat unset capture references as empty strings. */
#define DG_PCRE2_SUBSTITUTE_UNKNOWN_UNSET    0x00000800UL /**< Treat unknown capture references as unset. */
#define DG_PCRE2_SUBSTITUTE_OVERFLOW_LENGTH  0x00001000UL /**< On buffer overflow, write required size to @c outlengthptr. */
#define DG_PCRE2_SUBSTITUTE_LITERAL          0x00008000UL /**< Treat replacement string literally without expansion. */
#define DG_PCRE2_SUBSTITUTE_MATCHED          0x00010000UL /**< Use existing match in @c match_data for first substitution. */
#define DG_PCRE2_SUBSTITUTE_REPLACEMENT_ONLY 0x00020000UL /**< Output only the expanded replacement, not surrounding subject. */
/** @} */

/** @name Pattern Info Selectors (dg_pcre2_pattern_info)
 * @{ */
#define DG_PCRE2_INFO_ALLOPTIONS           0U  /**< Final compile options (@c dg_pcre2_uint32). */
#define DG_PCRE2_INFO_ARGOPTIONS           1U  /**< Original compile options (@c dg_pcre2_uint32). */
#define DG_PCRE2_INFO_CAPTURECOUNT         4U  /**< Highest capturing subpattern number (@c dg_pcre2_uint32). */
#define DG_PCRE2_INFO_MAXLOOKBEHIND        11U /**< Maximum lookbehind length in bytes (@c dg_pcre2_uint32). */
#define DG_PCRE2_INFO_MINLENGTH            12U /**< Minimum possible match length (@c dg_pcre2_uint32). */
#define DG_PCRE2_INFO_NAMECOUNT            13U /**< Number of named capturing groups (@c dg_pcre2_uint32). */
#define DG_PCRE2_INFO_NAMEENTRYSIZE        14U /**< Byte width of each name table entry (@c dg_pcre2_uint32). */
#define DG_PCRE2_INFO_NAMETABLE            15U /**< Pointer to sorted PCRE2 name table (@c dg_pcre2_sptr). */
#define DG_PCRE2_INFO_SIZE                 18U /**< Approximate compiled bytecode size in bytes (@c size_t). */
#define DG_PCRE2_INFO_DFA_ELIGIBLE         20U /**< Non-zero if pattern compiled into the Lazy DFA engine (@c dg_pcre2_uint32). */
#define DG_PCRE2_INFO_DFA_STATES           21U /**< Number of states currently cached in the Lazy DFA (@c dg_pcre2_uint32). */
/** @} */

/** @name Config Selectors (dg_pcre2_config)
 * @{ */
#define DG_PCRE2_CONFIG_BSR                0U  /**< @c \\R convention (1 = any newline). */
#define DG_PCRE2_CONFIG_JIT                1U  /**< JIT availability (0 = bytecode VM + Lazy DFA). */
#define DG_PCRE2_CONFIG_NEWLINE            4U  /**< Default newline convention. */
#define DG_PCRE2_CONFIG_PARENSLIMIT        6U  /**< Default parenthesis nesting limit. */
#define DG_PCRE2_CONFIG_MATCHLIMIT         7U  /**< Default match step limit. */
#define DG_PCRE2_CONFIG_DEPTHLIMIT         8U  /**< Default lookaround depth limit. */
#define DG_PCRE2_CONFIG_UNICODE            9U  /**< Unicode / UTF support (1 = enabled). */
#define DG_PCRE2_CONFIG_VERSION            11U /**< Engine version string. */
#define DG_PCRE2_CONFIG_DFA                12U /**< Lazy DFA state-cache engine availability (1 = enabled). */
/** @} */

/** @name UTF Conversion Flags (dg_utf* routines)
 * @{ */
#define DG_UTF_STRICT                      0x0000UL /**< Fail on any malformed code unit sequence. */
#define DG_UTF_REPLACE_INVALID             0x0001UL /**< Replace malformed sequences with U+FFFD instead of failing. */
#define DG_UTF_SWAP_ENDIAN                 0x0002UL /**< Byte-swap 16-bit code units during UTF-16 conversion. */
/** @} */

/** @name Newline Conventions (dg_pcre2_set_newline)
 * @{ */
#define DG_PCRE2_NEWLINE_CR                1U  /**< Carriage return only (@c \\r). */
#define DG_PCRE2_NEWLINE_LF                2U  /**< Linefeed only (@c \\n, default). */
#define DG_PCRE2_NEWLINE_CRLF              3U  /**< @c \\r\\n pair only. */
#define DG_PCRE2_NEWLINE_ANY               4U  /**< Any newline sequence. */
#define DG_PCRE2_NEWLINE_ANYCRLF           5U  /**< @c \\r, @c \\n, or @c \\r\\n. */
/** @} */

/* ========================================================================= */
/* PCRE2-compatible error codes                                              */
/* ========================================================================= */

/** @name Compile Error Codes (100 = none, 101+ = error)
 * @{ */
#define DG_PCRE2_ERROR_NONE                    100 /**< No error. */
#define DG_PCRE2_ERROR_END_BACKSLASH           101 /**< Trailing backslash at end of pattern. */
#define DG_PCRE2_ERROR_QUANTIFIER_OUT_OF_ORDER 104 /**< Numbers out of order in @c {} quantifier. */
#define DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG      105 /**< Number too big in @c {} quantifier. */
#define DG_PCRE2_ERROR_MISSING_SQUARE_BRACKET  106 /**< Missing terminating @c ] for character class. */
#define DG_PCRE2_ERROR_CLASS_RANGE_ORDER       108 /**< Character class range out of order. */
#define DG_PCRE2_ERROR_QUANTIFIER_INVALID      109 /**< Quantifier does not follow a repeatable item. */
#define DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q    111 /**< Unrecognized character after @c (? or @c (?-. */
#define DG_PCRE2_ERROR_MISSING_CLOSING_PAREN   114 /**< Missing closing parenthesis. */
#define DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN 115 /**< Reference to non-existent subpattern. */
#define DG_PCRE2_ERROR_MISSING_COMMENT_CLOSING 118 /**< Closing parenthesis for @c (?# comment missing. */
#define DG_PCRE2_ERROR_PARENTHESES_NEST_TOO_DEEP 119 /**< Parentheses nested too deeply. */
#define DG_PCRE2_ERROR_HEAP_FAILED             121 /**< Failed to allocate memory during compilation. */
#define DG_PCRE2_ERROR_UNMATCHED_CLOSING_PAREN 122 /**< Unmatched closing parenthesis. */
#define DG_PCRE2_ERROR_LOOKBEHIND_NOT_FIXED    125 /**< Lookbehind assertion is not fixed/bounded length. */
#define DG_PCRE2_ERROR_UNKNOWN_POSIX_CLASS     130 /**< Unknown POSIX character class name. */
#define DG_PCRE2_ERROR_HEX_CODE_TOO_BIG        134 /**< Hexadecimal character code too large. */
#define DG_PCRE2_ERROR_INVALID_ESCAPE          137 /**< Unrecognized or malformed escape sequence. */
#define DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED 142 /**< Subpattern name expected. */
#define DG_PCRE2_ERROR_DUPLICATE_SUBPATTERN_NAME 143 /**< Two named subpatterns have the same name. */
#define DG_PCRE2_ERROR_SUBPATTERN_NAME_TOO_LONG 148 /**< Subpattern name exceeds maximum length. */
#define DG_PCRE2_ERROR_TOO_MANY_CAPTURES       149 /**< Too many capturing subpatterns. */
#define DG_PCRE2_ERROR_MISSING_HEX_BRACE       167 /**< Missing closing @c } in @c \\x{...}. */
#define DG_PCRE2_ERROR_COMPILE_NULL            185 /**< Pattern pointer is @c NULL. */
/** @} */

/** @name Match, Substring, and Runtime Error Codes (< 0)
 * @{ */
#define DG_PCRE2_ERROR_NOMATCH                 (-1)  /**< No match found. */
#define DG_PCRE2_ERROR_UTF8_ERR                (-3)  /**< Malformed UTF-8 byte sequence. */
#define DG_PCRE2_ERROR_UTF16_ERR               (-22) /**< Malformed UTF-16 surrogate sequence. */
#define DG_PCRE2_ERROR_BADUTFOFFSET            (-24) /**< Start offset falls inside a multi-unit UTF character. */
#define DG_PCRE2_ERROR_BADDATA                 (-29) /**< Invalid error code or info selector. */
#define DG_PCRE2_ERROR_BADOFFSET               (-33) /**< Start offset exceeds subject length. */
#define DG_PCRE2_ERROR_BADOPTION               (-34) /**< Unrecognized option bit. */
#define DG_PCRE2_ERROR_BADREPLACEMENT          (-35) /**< Invalid syntax in replacement string. */
#define DG_PCRE2_ERROR_DEPTHLIMIT              (-53) /**< Lookaround/recursion depth limit exceeded. */
#define DG_PCRE2_ERROR_MATCHLIMIT              (-47) /**< Backtracking step limit exceeded. */
#define DG_PCRE2_ERROR_NOMEMORY                (-48) /**< Memory allocation failed or output buffer too small. */
#define DG_PCRE2_ERROR_NOSUBSTRING             (-49) /**< Named or numbered substring does not exist. */
#define DG_PCRE2_ERROR_NOUNIQUESUBSTRING       (-50) /**< Substring name is not unique. */
#define DG_PCRE2_ERROR_NULL                    (-51) /**< Required pointer argument is @c NULL. */
#define DG_PCRE2_ERROR_UNAVAILABLE             (-54) /**< Requested feature or info is unavailable. */
#define DG_PCRE2_ERROR_UNSET                   (-55) /**< Requested capture group did not participate in match. */
#define DG_PCRE2_ERROR_BADSUBSPATTERN          (-60) /**< Invalid capture reference in replacement string. */
/** @} */

/* ========================================================================= */
/* Opaque PCRE2-compatible handles and high-level data structures            */
/* ========================================================================= */

/**
 * @brief Opaque compiled regular expression handle (matches @c pcre2_code).
 */
typedef struct dg_pcre2_code dg_pcre2_code;

/**
 * @brief Opaque match result / ovector container (matches @c pcre2_match_data).
 */
typedef struct dg_pcre2_match_data dg_pcre2_match_data;

/**
 * @brief Opaque 16-bit compiled regular expression handle (matches @c pcre2_code_16).
 */
typedef struct dg_pcre2_code_16 dg_pcre2_code_16;

/**
 * @brief Opaque 16-bit match result / ovector container (matches @c pcre2_match_data_16).
 */
typedef struct dg_pcre2_match_data_16 dg_pcre2_match_data_16;

/**
 * @brief Opaque general allocator context (matches @c pcre2_general_context).
 */
typedef struct dg_pcre2_general_context dg_pcre2_general_context;

/**
 * @brief Opaque compilation configuration context (matches @c pcre2_compile_context).
 */
typedef struct dg_pcre2_compile_context dg_pcre2_compile_context;

/**
 * @brief Opaque match execution configuration context (matches @c pcre2_match_context).
 */
typedef struct dg_pcre2_match_context dg_pcre2_match_context;

/**
 * @brief Diagnostic compilation error details used by @ref dg_regcompile.
 */
typedef struct dg_regexp_error {
    int code;          /**< PCRE2-compatible error code (@ref DG_PCRE2_ERROR_NONE on success). */
    size_t offset;     /**< Byte offset within the pattern where the error occurred. */
    char msg[128];     /**< NUL-terminated human-readable error description. */
} dg_regexp_error;

/**
 * @brief Fixed-size capture span table used by high-level @c dg_reg* search routines.
 */
typedef struct dg_regexp_match {
    int count;                                  /**< Number of capture slots (including group 0). */
    size_t start[DG_REGEXP_MAX_CAPTURES];       /**< Capture start byte offsets (@ref DG_PCRE2_UNSET if unset). */
    size_t end[DG_REGEXP_MAX_CAPTURES];         /**< Capture end byte offsets (@ref DG_PCRE2_UNSET if unset). */
} dg_regexp_match;

/**
 * @brief Iterator callback invoked for each match found by @ref dg_regfind_all.
 *
 * @param match    Pointer to the current match capture spans.
 * @param subject  Original subject buffer passed to @ref dg_regfind_all.
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return Zero to continue searching, or non-zero to stop iteration immediately.
 */
typedef int (*dg_regexp_iter_fn)(const dg_regexp_match *match,
                                 const char *subject,
                                 void *user_ctx);

/**
 * @brief Replacement callback invoked for each match in @ref dg_regreplace_cb.
 *
 * @param match        Pointer to the current match capture spans.
 * @param subject      Original subject buffer passed to @ref dg_regreplace_cb.
 * @param out_repl_len Output parameter receiving byte length of returned string
 *                     (or @ref DG_REGEXP_NT if NUL-terminated).
 * @param user_ctx     Caller-supplied opaque context pointer.
 * @return Heap-allocated replacement string (freed by the engine via @c free()),
 *         or @c NULL to substitute an empty string.
 */
typedef char *(*dg_regexp_replace_fn)(const dg_regexp_match *match,
                                      const char *subject,
                                      size_t *out_repl_len,
                                      void *user_ctx);

#ifdef __cplusplus
extern "C" {
#endif

/* ========================================================================= */
/* PCRE2-compatible Context Management API                                   */
/* ========================================================================= */

/**
 * @brief Create a general context with optional custom memory allocator callbacks.
 *
 * Matches @c pcre2_general_context_create().
 *
 * @param private_malloc Custom allocation callback, or @c NULL for standard @c malloc().
 * @param private_free   Custom deallocation callback, or @c NULL for standard @c free().
 * @param memory_data    Opaque user pointer forwarded to allocator callbacks.
 * @return Newly allocated general context, or @c NULL on out-of-memory.
 */
dg_pcre2_general_context EXPORT *dg_pcre2_general_context_create(
    void *(*private_malloc)(dg_pcre2_size, void *),
    void (*private_free)(void *, void *),
    void *memory_data);

/**
 * @brief Duplicate an existing general context.
 *
 * Matches @c pcre2_general_context_copy().
 *
 * @param gcontext Existing general context to copy.
 * @return Newly allocated copy, or @c NULL if @p gcontext is @c NULL or allocation fails.
 */
dg_pcre2_general_context EXPORT *dg_pcre2_general_context_copy(
    dg_pcre2_general_context *gcontext);

/**
 * @brief Destroy a general context created by @ref dg_pcre2_general_context_create.
 *
 * Matches @c pcre2_general_context_free().
 *
 * @param gcontext General context to release (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_general_context_free(
    dg_pcre2_general_context *gcontext);

/**
 * @brief Create a compilation context with default settings.
 *
 * Matches @c pcre2_compile_context_create().
 *
 * @param gcontext Optional general context providing custom memory management, or @c NULL.
 * @return Newly allocated compile context, or @c NULL on out-of-memory.
 */
dg_pcre2_compile_context EXPORT *dg_pcre2_compile_context_create(
    dg_pcre2_general_context *gcontext);

/**
 * @brief Duplicate an existing compilation context.
 *
 * Matches @c pcre2_compile_context_copy().
 *
 * @param ccontext Existing compile context to copy.
 * @return Newly allocated copy, or @c NULL if @p ccontext is @c NULL or allocation fails.
 */
dg_pcre2_compile_context EXPORT *dg_pcre2_compile_context_copy(
    dg_pcre2_compile_context *ccontext);

/**
 * @brief Destroy a compilation context.
 *
 * Matches @c pcre2_compile_context_free().
 *
 * @param ccontext Compile context to release (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_compile_context_free(
    dg_pcre2_compile_context *ccontext);

/**
 * @brief Configure the newline convention on a compile context.
 *
 * Matches @c pcre2_set_newline().
 *
 * @param ccontext Target compile context.
 * @param value    One of the @c DG_PCRE2_NEWLINE_* constants.
 * @return 0 on success, @ref DG_PCRE2_ERROR_NULL or @ref DG_PCRE2_ERROR_BADDATA on error.
 */
int EXPORT dg_pcre2_set_newline(
    dg_pcre2_compile_context *ccontext,
    dg_pcre2_uint32 value);

/**
 * @brief Configure the maximum parenthesis nesting depth on a compile context.
 *
 * Matches @c pcre2_set_parens_nest_limit().
 *
 * @param ccontext Target compile context.
 * @param value    Maximum allowed nesting depth (must be > 0).
 * @return 0 on success, @ref DG_PCRE2_ERROR_NULL or @ref DG_PCRE2_ERROR_BADDATA on error.
 */
int EXPORT dg_pcre2_set_parens_nest_limit(
    dg_pcre2_compile_context *ccontext,
    dg_pcre2_uint32 value);

/**
 * @brief Create a match execution context with default runtime limits.
 *
 * Matches @c pcre2_match_context_create().
 *
 * @param gcontext Optional general context providing custom memory management, or @c NULL.
 * @return Newly allocated match context, or @c NULL on out-of-memory.
 */
dg_pcre2_match_context EXPORT *dg_pcre2_match_context_create(
    dg_pcre2_general_context *gcontext);

/**
 * @brief Duplicate an existing match execution context.
 *
 * Matches @c pcre2_match_context_copy().
 *
 * @param mcontext Existing match context to copy.
 * @return Newly allocated copy, or @c NULL if @p mcontext is @c NULL or allocation fails.
 */
dg_pcre2_match_context EXPORT *dg_pcre2_match_context_copy(
    dg_pcre2_match_context *mcontext);

/**
 * @brief Destroy a match execution context.
 *
 * Matches @c pcre2_match_context_free().
 *
 * @param mcontext Match context to release (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_match_context_free(
    dg_pcre2_match_context *mcontext);

/**
 * @brief Set the maximum VM backtracking step limit on a match context.
 *
 * Matches @c pcre2_set_match_limit().
 *
 * @param mcontext Target match context.
 * @param value    Maximum step count (0 disables the limit).
 * @return 0 on success, @ref DG_PCRE2_ERROR_NULL if @p mcontext is @c NULL.
 */
int EXPORT dg_pcre2_set_match_limit(
    dg_pcre2_match_context *mcontext,
    dg_pcre2_uint32 value);

/**
 * @brief Set the maximum nested lookaround/recursion depth on a match context.
 *
 * Matches @c pcre2_set_depth_limit().
 *
 * @param mcontext Target match context.
 * @param value    Maximum depth limit (0 restores default).
 * @return 0 on success, @ref DG_PCRE2_ERROR_NULL if @p mcontext is @c NULL.
 */
int EXPORT dg_pcre2_set_depth_limit(
    dg_pcre2_match_context *mcontext,
    dg_pcre2_uint32 value);

/* ========================================================================= */
/* PCRE2-compatible Pattern Compilation & Inspection API                     */
/* ========================================================================= */

/**
 * @brief Compile a Perl-compatible regular expression pattern into bytecode.
 *
 * Matches @c pcre2_compile().
 *
 * @param pattern     Pointer to pattern bytes.
 * @param length      Pattern length in bytes, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param options     Bitwise OR of @c DG_PCRE2_* compile option flags.
 * @param errorcode   Optional pointer receiving the compile error code (100 on success).
 * @param erroroffset Optional pointer receiving the byte offset of any syntax error.
 * @param ccontext    Optional compile context, or @c NULL for defaults.
 * @return Compiled pattern handle, or @c NULL on failure. Release via @ref dg_pcre2_code_free.
 */
dg_pcre2_code EXPORT *dg_pcre2_compile(
    dg_pcre2_sptr pattern,
    dg_pcre2_size length,
    dg_pcre2_uint32 options,
    int *errorcode,
    dg_pcre2_size *erroroffset,
    dg_pcre2_compile_context *ccontext);

/**
 * @brief Create an independent deep copy of a compiled pattern.
 *
 * Matches @c pcre2_code_copy().
 *
 * @param code Compiled pattern to duplicate.
 * @return Newly allocated copy, or @c NULL if @p code is @c NULL or allocation fails.
 */
dg_pcre2_code EXPORT *dg_pcre2_code_copy(
    const dg_pcre2_code *code);

/**
 * @brief Release a compiled pattern and all associated resources.
 *
 * Matches @c pcre2_code_free().
 *
 * @param code Compiled pattern to destroy (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_code_free(
    dg_pcre2_code *code);

/**
 * @brief Query metadata about a compiled pattern.
 *
 * Matches @c pcre2_pattern_info().
 *
 * @param code  Compiled pattern handle.
 * @param what  Metadata selector (@c DG_PCRE2_INFO_*).
 * @param where Output pointer receiving the requested value, or @c NULL to query byte size.
 * @return 0 on success (or required byte size when @p where is @c NULL),
 *         or a negative @c DG_PCRE2_ERROR_* code on failure.
 */
int EXPORT dg_pcre2_pattern_info(
    const dg_pcre2_code *code,
    dg_pcre2_uint32 what,
    void *where);

/* ========================================================================= */
/* PCRE2-compatible Match Data & Execution API                               */
/* ========================================================================= */

/**
 * @brief Allocate a match data block with a specified number of ovector pairs.
 *
 * Matches @c pcre2_match_data_create().
 *
 * @param ovecsize Number of capture pairs to allocate (minimum 1 if 0 is passed).
 * @param gcontext Optional general context providing custom allocator, or @c NULL.
 * @return Newly allocated match data block, or @c NULL on out-of-memory.
 */
dg_pcre2_match_data EXPORT *dg_pcre2_match_data_create(
    dg_pcre2_uint32 ovecsize,
    dg_pcre2_general_context *gcontext);

/**
 * @brief Allocate a match data block sized to hold all capture groups of @p code.
 *
 * Matches @c pcre2_match_data_create_from_pattern().
 *
 * @param code     Compiled pattern whose capture count determines ovector size.
 * @param gcontext Optional general context providing custom allocator, or @c NULL.
 * @return Newly allocated match data block, or @c NULL on error/OOM.
 */
dg_pcre2_match_data EXPORT *dg_pcre2_match_data_create_from_pattern(
    const dg_pcre2_code *code,
    dg_pcre2_general_context *gcontext);

/**
 * @brief Destroy a match data block and any copied subject buffer it owns.
 *
 * Matches @c pcre2_match_data_free().
 *
 * @param match_data Match data block to destroy (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_match_data_free(
    dg_pcre2_match_data *match_data);

/**
 * @brief Retrieve the pointer to the start/end offset vector in @p match_data.
 *
 * Matches @c pcre2_get_ovector_pointer().
 *
 * @param match_data Match data block populated by @ref dg_pcre2_match.
 * @return Pointer to @c 2 * ovecsize offsets, or @c NULL if @p match_data is @c NULL.
 */
dg_pcre2_size EXPORT *dg_pcre2_get_ovector_pointer(
    dg_pcre2_match_data *match_data);

/**
 * @brief Retrieve the number of offset pairs available in @p match_data.
 *
 * Matches @c pcre2_get_ovector_count().
 *
 * @param match_data Match data block.
 * @return Number of valid offset pairs, or 0 if @p match_data is @c NULL.
 */
dg_pcre2_uint32 EXPORT dg_pcre2_get_ovector_count(
    dg_pcre2_match_data *match_data);

/**
 * @brief Retrieve the starting offset of the most recent match (before any @c \\K).
 *
 * Matches @c pcre2_get_startchar().
 *
 * @param match_data Match data block populated by @ref dg_pcre2_match.
 * @return Byte offset where matching started, or @ref DG_PCRE2_UNSET if unavailable.
 */
dg_pcre2_size EXPORT dg_pcre2_get_startchar(
    dg_pcre2_match_data *match_data);

/**
 * @brief Execute a compiled pattern against a subject buffer.
 *
 * Matches @c pcre2_match().
 *
 * @param code        Compiled pattern handle.
 * @param subject     Pointer to subject bytes.
 * @param length      Subject length in bytes, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param startoffset Byte offset within @p subject at which to begin searching.
 * @param options     Bitwise OR of match execution flags (@c DG_PCRE2_NOTBOL, etc.).
 * @param match_data  Match data block to receive captured offsets.
 * @param mcontext    Optional match context specifying runtime limits, or @c NULL.
 * @return Highest set capture index + 1 on match (0 if ovector was too small),
 *         @ref DG_PCRE2_ERROR_NOMATCH if no match was found, or another negative
 *         @c DG_PCRE2_ERROR_* code on error.
 */
int EXPORT dg_pcre2_match(
    const dg_pcre2_code *code,
    dg_pcre2_sptr subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data *match_data,
    dg_pcre2_match_context *mcontext);

/**
 * @brief Execute a compiled pattern using the linear-time Lazy DFA state engine.
 *
 * Matches @c pcre2_dfa_match(). Runs on-the-fly subset construction over the
 * compiled Thompson NFA with a bounded transition state cache for O(n) matching
 * immune to catastrophic backtracking. Does not extract numbered sub-captures;
 * group 0 (`ovector[0..1]`) receives the matched span. Falls back transparently
 * to the bytecode VM if the pattern uses non-regular features (backreferences,
 * lookarounds, atomic groups, or UTF multi-byte mode).
 *
 * @param code        Compiled pattern handle.
 * @param subject     Pointer to subject bytes.
 * @param length      Subject length in bytes, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param startoffset Byte offset within @p subject at which to begin searching.
 * @param options     Bitwise OR of match flags (@c DG_PCRE2_ANCHORED, @c DG_PCRE2_DFA_SHORTEST, etc.).
 * @param match_data  Match data block receiving the full-match span in `ovector[0..1]`.
 * @param mcontext    Optional match context, or @c NULL.
 * @param workspace   Optional caller workspace array (accepted for PCRE2 compatibility; may be @c NULL).
 * @param wscount     Number of elements in @p workspace (may be 0).
 * @return @c 1 on match (`ovector[0..1]` populated), @ref DG_PCRE2_ERROR_NOMATCH if no match,
 *         or another negative @c DG_PCRE2_ERROR_* code on error.
 */
int EXPORT dg_pcre2_dfa_match(
    const dg_pcre2_code *code,
    dg_pcre2_sptr subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data *match_data,
    dg_pcre2_match_context *mcontext,
    int *workspace,
    dg_pcre2_size wscount);

/* ========================================================================= */
/* PCRE2-compatible Substring Extraction & Substitution API                  */
/* ========================================================================= */

/**
 * @brief Look up the capture group number corresponding to a named group in O(1) average time.
 *
 * Matches @c pcre2_substring_number_from_name().
 *
 * @param code Compiled pattern handle.
 * @param name NUL-terminated group name.
 * @return Capture group number (> 0), @ref DG_PCRE2_ERROR_NOSUBSTRING if not found,
 *         @ref DG_PCRE2_ERROR_NOUNIQUESUBSTRING if duplicated, or @ref DG_PCRE2_ERROR_NULL.
 */
int EXPORT dg_pcre2_substring_number_from_name(
    const dg_pcre2_code *code,
    dg_pcre2_sptr name);

/**
 * @brief Retrieve the byte length of a numbered captured substring.
 *
 * Matches @c pcre2_substring_length_bynumber().
 *
 * @param match_data Match data populated by @ref dg_pcre2_match.
 * @param number     Capture group number (0 = full match).
 * @param length     Optional output pointer receiving the substring length in bytes.
 * @return 0 on success, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substring_length_bynumber(
    dg_pcre2_match_data *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_size *length);

/**
 * @brief Retrieve the byte length of a named captured substring.
 *
 * Matches @c pcre2_substring_length_byname().
 *
 * @param match_data Match data populated by @ref dg_pcre2_match.
 * @param name       NUL-terminated capture group name.
 * @param length     Optional output pointer receiving the substring length in bytes.
 * @return 0 on success, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substring_length_byname(
    dg_pcre2_match_data *match_data,
    dg_pcre2_sptr name,
    dg_pcre2_size *length);

/**
 * @brief Copy a numbered captured substring into a caller-supplied buffer.
 *
 * Matches @c pcre2_substring_copy_bynumber().
 *
 * @param match_data Match data populated by @ref dg_pcre2_match.
 * @param number     Capture group number (0 = full match).
 * @param buffer     Destination buffer.
 * @param bufflen    In: buffer capacity in bytes (including NUL). Out: copied length (excluding NUL).
 * @return 0 on success, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substring_copy_bynumber(
    dg_pcre2_match_data *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_uchar *buffer,
    dg_pcre2_size *bufflen);

/**
 * @brief Copy a named captured substring into a caller-supplied buffer.
 *
 * Matches @c pcre2_substring_copy_byname().
 *
 * @param match_data Match data populated by @ref dg_pcre2_match.
 * @param name       NUL-terminated capture group name.
 * @param buffer     Destination buffer.
 * @param bufflen    In: buffer capacity in bytes (including NUL). Out: copied length (excluding NUL).
 * @return 0 on success, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substring_copy_byname(
    dg_pcre2_match_data *match_data,
    dg_pcre2_sptr name,
    dg_pcre2_uchar *buffer,
    dg_pcre2_size *bufflen);

/**
 * @brief Allocate and extract a numbered captured substring.
 *
 * Matches @c pcre2_substring_get_bynumber(). Free the result via @ref dg_pcre2_substring_free.
 *
 * @param match_data Match data populated by @ref dg_pcre2_match.
 * @param number     Capture group number (0 = full match).
 * @param bufferptr  Output pointer receiving newly allocated NUL-terminated buffer.
 * @param bufflen    Output pointer receiving byte length (excluding NUL).
 * @return 0 on success, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substring_get_bynumber(
    dg_pcre2_match_data *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_uchar **bufferptr,
    dg_pcre2_size *bufflen);

/**
 * @brief Allocate and extract a named captured substring.
 *
 * Matches @c pcre2_substring_get_byname(). Free the result via @ref dg_pcre2_substring_free.
 *
 * @param match_data Match data populated by @ref dg_pcre2_match.
 * @param name       NUL-terminated capture group name.
 * @param bufferptr  Output pointer receiving newly allocated NUL-terminated buffer.
 * @param bufflen    Output pointer receiving byte length (excluding NUL).
 * @return 0 on success, or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substring_get_byname(
    dg_pcre2_match_data *match_data,
    dg_pcre2_sptr name,
    dg_pcre2_uchar **bufferptr,
    dg_pcre2_size *bufflen);

/**
 * @brief Free a substring buffer returned by @ref dg_pcre2_substring_get_bynumber
 *        or @ref dg_pcre2_substring_get_byname.
 *
 * Matches @c pcre2_substring_free().
 *
 * @param buffer Buffer pointer to free (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_substring_free(
    dg_pcre2_uchar *buffer);

/**
 * @brief Perform pattern matching and replacement into a caller-supplied buffer.
 *
 * Matches @c pcre2_substitute().
 *
 * @param code         Compiled pattern handle.
 * @param subject      Subject string bytes.
 * @param length       Subject byte length, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param startoffset  Byte offset in @p subject at which matching begins.
 * @param options      Bitwise OR of match and @c DG_PCRE2_SUBSTITUTE_* option flags.
 * @param match_data   Optional match data block (allocated internally if @c NULL).
 * @param mcontext     Optional match context, or @c NULL.
 * @param replacement  Replacement template bytes.
 * @param rlength      Replacement byte length, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param outputbuffer Destination buffer (may be @c NULL when querying overflow length).
 * @param outlengthptr In: output buffer size in bytes. Out: written length excluding NUL
 *                     (or required size including NUL on @c OVERFLOW_LENGTH).
 * @return Number of substitutions performed (>= 0), or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substitute(
    const dg_pcre2_code *code,
    dg_pcre2_sptr subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data *match_data,
    dg_pcre2_match_context *mcontext,
    dg_pcre2_sptr replacement,
    dg_pcre2_size rlength,
    dg_pcre2_uchar *outputbuffer,
    dg_pcre2_size *outlengthptr);

/* ========================================================================= */
/* PCRE2-compatible Diagnostics & Configuration API                          */
/* ========================================================================= */

/**
 * @brief Retrieve a human-readable message for any compile or runtime error code.
 *
 * Matches @c pcre2_get_error_message(). Uses iterative binary search over a
 * sorted error table.
 *
 * @param errorcode Error code returned by @c dg_pcre2_* functions.
 * @param buffer    Destination buffer for NUL-terminated error text.
 * @param bufflen   Capacity of @p buffer in bytes.
 * @return Message length excluding NUL on success, @ref DG_PCRE2_ERROR_NOMEMORY
 *         if truncated, or @ref DG_PCRE2_ERROR_BADDATA for unknown codes.
 */
int EXPORT dg_pcre2_get_error_message(
    int errorcode,
    dg_pcre2_uchar *buffer,
    dg_pcre2_size bufflen);

/**
 * @brief Query compile-time engine configuration properties.
 *
 * Matches @c pcre2_config().
 *
 * @param what  Configuration selector (@c DG_PCRE2_CONFIG_*).
 * @param where Output pointer receiving the queried value, or @c NULL to query string size.
 * @return 0 on success (or required buffer length for string queries),
 *         or @ref DG_PCRE2_ERROR_BADOPTION for unsupported selectors.
 */
int EXPORT dg_pcre2_config(
    dg_pcre2_uint32 what,
    void *where);

/* ========================================================================= */
/* High-level dg_reg* Convenience API                                        */
/* ========================================================================= */

/**
 * @brief Compile a NUL-terminated pattern into a @ref dg_pcre2_code handle with detailed diagnostics.
 *
 * @param pattern NUL-terminated regular expression string.
 * @param options Bitwise OR of @c DG_PCRE2_* compile flags.
 * @param err     Optional diagnostic error structure populated on success or failure.
 * @return Compiled pattern handle, or @c NULL on error. Free via @ref dg_regfree.
 */
dg_pcre2_code EXPORT *dg_regcompile(
    const char *pattern,
    dg_pcre2_uint32 options,
    dg_regexp_error *err);

/**
 * @brief Destroy a compiled pattern created by @ref dg_regcompile or @ref dg_pcre2_compile.
 *
 * @param re Compiled pattern handle (safe to pass @c NULL).
 */
void EXPORT dg_regfree(dg_pcre2_code *re);

/**
 * @brief Return the total number of capture slots (including group 0).
 *
 * @param re Compiled pattern handle.
 * @return Capture count (at least 1 for valid @p re), or 0 if @p re is @c NULL.
 */
int EXPORT dg_regcapture_count(const dg_pcre2_code *re);

/**
 * @brief Look up the group index for a named capturing group.
 *
 * @param re   Compiled pattern handle.
 * @param name NUL-terminated group name.
 * @return Group index (> 0) if found, or -1 if not found or invalid.
 */
int EXPORT dg_regnamed_group(const dg_pcre2_code *re, const char *name);

/**
 * @brief Override the default per-pattern VM backtracking step limit.
 *
 * @param re        Compiled pattern handle.
 * @param max_steps Maximum steps per search (0 disables the limit).
 */
void EXPORT dg_regset_match_limit(dg_pcre2_code *re, unsigned long max_steps);

/**
 * @brief Configure the maximum number of states cached by a pattern's Lazy DFA.
 *
 * The default cache budget is 4096 states per compiled pattern. When the cache
 * fills, it is flushed and lazily rebuilt on demand so memory stays strictly
 * bounded. Pass @c 0 to disable the Lazy DFA for @p re (forcing pure VM execution).
 *
 * @param re         Compiled pattern handle.
 * @param max_states Maximum cached DFA states (`0` = disable Lazy DFA).
 */
void EXPORT dg_regset_dfa_cache_limit(dg_pcre2_code *re, unsigned long max_states);

/**
 * @brief Match or search a subject using the O(n) Lazy DFA engine directly.
 *
 * Ideal for high-speed boolean validation, large-buffer scanning, and ReDoS-safe
 * matching when capture groups `1..N` are not required. Pass @c NULL for both
 * @p out_start and @p out_end for maximum-throughput boolean matching. Falls back
 * transparently to the VM if the pattern uses non-regular features.
 *
 * @param re           Compiled pattern handle.
 * @param subject      Subject byte buffer.
 * @param len          Subject length in bytes, or @ref DG_REGEXP_NT for NUL-terminated.
 * @param start_offset Byte offset at which to begin searching.
 * @param exec_opts    Bitwise OR of @c DG_PCRE2_* execution flags (including @c DG_PCRE2_DFA_SHORTEST).
 * @param out_start    Optional output receiving match start byte offset.
 * @param out_end      Optional output receiving match end byte offset (exclusive).
 * @return @c 1 on match, @c 0 on no match, or a negative @c DG_PCRE2_ERROR_* code on error.
 */
int EXPORT dg_regmatch_dfa(
    const dg_pcre2_code *re,
    const char *subject,
    size_t len,
    size_t start_offset,
    dg_pcre2_uint32 exec_opts,
    size_t *out_start,
    size_t *out_end);

/**
 * @brief Search for the first match of @p re in @p subject starting at @p start_offset.
 *
 * @param re           Compiled pattern handle.
 * @param subject      Subject byte buffer.
 * @param len          Subject length in bytes, or @ref DG_REGEXP_NT for NUL-terminated.
 * @param start_offset Byte offset at which to start searching.
 * @param exec_opts    Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param match        Optional output structure populated with capture offsets on match.
 * @return 1 on match, 0 on no match, or a negative @c DG_PCRE2_ERROR_* code on error.
 */
int EXPORT dg_regsearch(
    const dg_pcre2_code *re,
    const char *subject,
    size_t len,
    size_t start_offset,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_match *match);

/**
 * @brief Search a NUL-terminated C string from offset 0 with default options.
 *
 * @param re      Compiled pattern handle.
 * @param subject NUL-terminated subject string.
 * @param match   Optional output structure populated on match.
 * @return 1 on match, 0 on no match, or a negative @c DG_PCRE2_ERROR_* code on error.
 */
int EXPORT dg_regsearch_cstr(
    const dg_pcre2_code *re,
    const char *subject,
    dg_regexp_match *match);

/**
 * @brief Attempt an anchored match of @p re at byte offset 0 of @p subject.
 *
 * @param re        Compiled pattern handle.
 * @param subject   Subject byte buffer.
 * @param len       Subject length in bytes, or @ref DG_REGEXP_NT.
 * @param exec_opts Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param match     Optional output structure populated on match.
 * @return 1 on match, 0 on no match, or a negative @c DG_PCRE2_ERROR_* code on error.
 */
int EXPORT dg_regmatch_start(
    const dg_pcre2_code *re,
    const char *subject,
    size_t len,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_match *match);

/**
 * @brief Iterate over all non-overlapping matches of @p re in @p subject.
 *
 * Reuses a single internal VM across iterations to avoid per-match heap allocations.
 *
 * @param re        Compiled pattern handle.
 * @param subject   Subject byte buffer.
 * @param len       Subject length in bytes, or @ref DG_REGEXP_NT.
 * @param exec_opts Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param cb        Callback invoked for each match (return non-zero to stop early).
 * @param user_ctx  Opaque pointer forwarded to @p cb.
 * @return Number of matches delivered to @p cb (>= 0), or a negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_regfind_all(
    const dg_pcre2_code *re,
    const char *subject,
    size_t len,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_iter_fn cb,
    void *user_ctx);

/**
 * @brief Return a zero-copy pointer and length slice for a captured group.
 *
 * @param match   Populated match structure.
 * @param group   Capture group index (0 = full match).
 * @param subject Original subject buffer.
 * @param out_ptr Optional output receiving pointer to start of slice.
 * @param out_len Optional output receiving slice byte length.
 * @return 0 on success, or -1 if the group is invalid or unset.
 */
int EXPORT dg_reggroup_slice(
    const dg_regexp_match *match,
    int group,
    const char *subject,
    const char **out_ptr,
    size_t *out_len);

/**
 * @brief Copy a captured group into a caller-provided NUL-terminated buffer.
 *
 * @param match    Populated match structure.
 * @param group    Capture group index (0 = full match).
 * @param subject  Original subject buffer.
 * @param dst      Destination character buffer.
 * @param dst_size Size of @p dst in bytes (including NUL terminator).
 * @return Number of bytes copied (excluding NUL), or -1 if invalid/unset.
 */
int EXPORT dg_reggroup_copy(
    const dg_regexp_match *match,
    int group,
    const char *subject,
    char *dst,
    size_t dst_size);

/**
 * @brief Perform single or global Perl-style replacement returning a heap-allocated string.
 *
 * Supports @c $0..$99, @c $&, <code>$&#96;</code>, @c $', @c $$, @c ${n}, @c ${name}, @c $+{name},
 * and backslash escapes (@c \\1..@c \\9, @c \\n, @c \\r, @c \\t, etc.).
 * Release the returned string with @ref dg_regstrfree.
 *
 * @param re          Compiled pattern handle.
 * @param subject     Subject byte buffer.
 * @param len         Subject length in bytes, or @ref DG_REGEXP_NT.
 * @param replacement NUL-terminated replacement template.
 * @param global      Zero to replace only the first match; non-zero for Perl @c /g semantics.
 * @param exec_opts   Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param out_len     Optional output receiving resulting string length (excluding NUL).
 * @return Newly allocated NUL-terminated result string, or @c NULL on error/OOM.
 */
char EXPORT *dg_regreplace(
    const dg_pcre2_code *re,
    const char *subject,
    size_t len,
    const char *replacement,
    int global,
    dg_pcre2_uint32 exec_opts,
    size_t *out_len);

/**
 * @brief Perform single or global replacement using a callback to synthesize each substitution.
 *
 * Release the returned string with @ref dg_regstrfree.
 *
 * @param re        Compiled pattern handle.
 * @param subject   Subject byte buffer.
 * @param len       Subject length in bytes, or @ref DG_REGEXP_NT.
 * @param cb        Callback producing each replacement string.
 * @param user_ctx  Opaque pointer forwarded to @p cb.
 * @param global    Zero for first match only; non-zero for all non-overlapping matches.
 * @param exec_opts Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param out_len   Optional output receiving resulting string length (excluding NUL).
 * @return Newly allocated NUL-terminated result string, or @c NULL on error/OOM.
 */
char EXPORT *dg_regreplace_cb(
    const dg_pcre2_code *re,
    const char *subject,
    size_t len,
    dg_regexp_replace_fn cb,
    void *user_ctx,
    int global,
    dg_pcre2_uint32 exec_opts,
    size_t *out_len);

/**
 * @brief Split @p subject into heap-allocated pieces separated by matches of @p re.
 *
 * Release the returned array via @ref dg_regsplit_free.
 *
 * @param re         Compiled pattern delimiter.
 * @param subject    Subject byte buffer.
 * @param len        Subject length in bytes, or @ref DG_REGEXP_NT.
 * @param max_splits Maximum number of splits (0 = unlimited).
 * @param exec_opts  Bitwise OR of @c DG_PCRE2_* match execution flags.
 * @param out_count  Optional output receiving the number of resulting pieces.
 * @return Array of NUL-terminated strings, or @c NULL on error/OOM.
 */
char EXPORT **dg_regsplit(
    const dg_pcre2_code *re,
    const char *subject,
    size_t len,
    size_t max_splits,
    dg_pcre2_uint32 exec_opts,
    size_t *out_count);

/**
 * @brief Free an array of strings allocated by @ref dg_regsplit.
 *
 * @param parts Array pointer returned by @ref dg_regsplit (safe to pass @c NULL).
 * @param count Number of elements reported in @c out_count.
 */
void EXPORT dg_regsplit_free(char **parts, size_t count);

/**
 * @brief Escape all non-alphanumeric/underscore characters in @p literal (Perl @c quotemeta).
 *
 * Release the returned string with @ref dg_regstrfree.
 *
 * @param literal Input byte sequence.
 * @param len     Input length in bytes, or @ref DG_REGEXP_NT.
 * @param out_len Optional output receiving escaped length (excluding NUL).
 * @return Newly allocated NUL-terminated escaped string, or @c NULL on error/OOM.
 */
char EXPORT *dg_regescape(const char *literal, size_t len, size_t *out_len);

/**
 * @brief Free a string returned by @ref dg_regreplace, @ref dg_regreplace_cb, or @ref dg_regescape.
 *
 * @param str String pointer to free (safe to pass @c NULL).
 */
void EXPORT dg_regstrfree(char *str);

/* ========================================================================= */
/* Standalone UTF-8 / UTF-16 / UTF-32 / wchar_t Conversion & Validation API  */
/* (Zero dependency on libiconv or Win32 MultiByteToWideChar)                */
/* ========================================================================= */

/**
 * @brief Validate a UTF-8 byte sequence per RFC 3629.
 *
 * Rejects overlong encodings, UTF-16 surrogates (U+D800..U+DFFF), code points
 * above U+10FFFF, and truncated or stray continuation bytes.
 *
 * @param src        Input byte buffer.
 * @param len        Length in bytes, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param err_offset Optional output receiving the byte offset of the first invalid sequence.
 * @return 0 if valid, @ref DG_PCRE2_ERROR_NULL if @p src is @c NULL,
 *         or @ref DG_PCRE2_ERROR_UTF8_ERR if invalid.
 */
int EXPORT dg_utf8_validate(
    const unsigned char *src,
    size_t len,
    size_t *err_offset);

/**
 * @brief Validate a UTF-16 code-unit sequence.
 *
 * Rejects unpaired high (0xD800..0xDBFF) and low (0xDC00..0xDFFF) surrogates.
 *
 * @param src        Input UTF-16 buffer.
 * @param len        Length in 16-bit code units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param err_offset Optional output receiving the code-unit offset of the first invalid surrogate.
 * @return 0 if valid, @ref DG_PCRE2_ERROR_NULL if @p src is @c NULL,
 *         or @ref DG_PCRE2_ERROR_UTF16_ERR if invalid.
 */
int EXPORT dg_utf16_validate(
    const dg_pcre2_uchar16 *src,
    size_t len,
    size_t *err_offset);

/**
 * @brief Decode a single Unicode scalar value from a UTF-8 buffer.
 *
 * @param src    Input UTF-8 byte buffer.
 * @param len    Available byte count (must be >= 1).
 * @param out_cp Optional output receiving the decoded scalar value (0..0x10FFFF).
 * @return Number of bytes consumed (1..4) on success, or @ref DG_PCRE2_ERROR_UTF8_ERR on invalid input.
 */
int EXPORT dg_utf8_decode_one(
    const unsigned char *src,
    size_t len,
    dg_pcre2_uint32 *out_cp);

/**
 * @brief Encode a single Unicode scalar value into 1..4 UTF-8 bytes.
 *
 * @param cp  Unicode scalar value (0..0x10FFFF, excluding surrogates 0xD800..0xDFFF).
 * @param dst Destination buffer with at least 4 bytes available.
 * @return Number of bytes written (1..4) on success, or @ref DG_PCRE2_ERROR_BADDATA on invalid scalar.
 */
int EXPORT dg_utf8_encode_one(
    dg_pcre2_uint32 cp,
    unsigned char *dst);

/**
 * @brief Decode a single Unicode scalar value from a UTF-16 buffer.
 *
 * @param src    Input UTF-16 code-unit buffer.
 * @param len    Available code-unit count (must be >= 1).
 * @param out_cp Optional output receiving the decoded scalar value (0..0x10FFFF).
 * @return Number of 16-bit code units consumed (1..2) on success,
 *         or @ref DG_PCRE2_ERROR_UTF16_ERR on unpaired surrogate.
 */
int EXPORT dg_utf16_decode_one(
    const dg_pcre2_uchar16 *src,
    size_t len,
    dg_pcre2_uint32 *out_cp);

/**
 * @brief Encode a single Unicode scalar value into 1..2 UTF-16 code units.
 *
 * @param cp  Unicode scalar value (0..0x10FFFF, excluding surrogates 0xD800..0xDFFF).
 * @param dst Destination buffer with at least 2 code units available.
 * @return Number of 16-bit code units written (1..2) on success,
 *         or @ref DG_PCRE2_ERROR_BADDATA on invalid scalar.
 */
int EXPORT dg_utf16_encode_one(
    dg_pcre2_uint32 cp,
    dg_pcre2_uchar16 *dst);

/**
 * @brief Convert a UTF-8 buffer to NUL-terminated UTF-16.
 *
 * Pass @p dst = @c NULL (or @c *dst_len = 0) to query the required code-unit
 * capacity (including the trailing NUL) without writing output.
 *
 * @param src     Input UTF-8 bytes.
 * @param src_len Input length in bytes, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param dst     Destination UTF-16 buffer, or @c NULL for length query.
 * @param dst_len In: capacity of @p dst in 16-bit units. Out: written length
 *                excluding NUL (or required capacity including NUL on query/overflow).
 * @param flags   Bitwise OR of @c DG_UTF_* flags (@ref DG_UTF_STRICT, @ref DG_UTF_REPLACE_INVALID, @ref DG_UTF_SWAP_ENDIAN).
 * @return 0 on success, @ref DG_PCRE2_ERROR_NOMEMORY if buffer too small,
 *         @ref DG_PCRE2_ERROR_UTF8_ERR on invalid UTF-8 (in strict mode), or @ref DG_PCRE2_ERROR_NULL.
 */
int EXPORT dg_utf8_to_utf16(
    const unsigned char *src,
    size_t src_len,
    dg_pcre2_uchar16 *dst,
    size_t *dst_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Convert a UTF-16 buffer to NUL-terminated UTF-8.
 *
 * Pass @p dst = @c NULL (or @c *dst_len = 0) to query required byte capacity.
 *
 * @param src     Input UTF-16 code units.
 * @param src_len Input length in 16-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param dst     Destination UTF-8 buffer, or @c NULL for length query.
 * @param dst_len In: capacity of @p dst in bytes. Out: written length excluding NUL
 *                (or required capacity including NUL on query/overflow).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return 0 on success, @ref DG_PCRE2_ERROR_NOMEMORY, @ref DG_PCRE2_ERROR_UTF16_ERR, or @ref DG_PCRE2_ERROR_NULL.
 */
int EXPORT dg_utf16_to_utf8(
    const dg_pcre2_uchar16 *src,
    size_t src_len,
    unsigned char *dst,
    size_t *dst_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Convert a UTF-8 buffer to NUL-terminated UTF-32 code points.
 *
 * @param src     Input UTF-8 bytes.
 * @param src_len Input length in bytes, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param dst     Destination UTF-32 buffer, or @c NULL for length query.
 * @param dst_len In: capacity in 32-bit units. Out: written count (or required including NUL).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return 0 on success, or negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_utf8_to_utf32(
    const unsigned char *src,
    size_t src_len,
    dg_pcre2_uchar32 *dst,
    size_t *dst_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Convert a UTF-32 code-point buffer to NUL-terminated UTF-8.
 *
 * @param src     Input UTF-32 code points.
 * @param src_len Input length in 32-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param dst     Destination UTF-8 buffer, or @c NULL for length query.
 * @param dst_len In: capacity in bytes. Out: written bytes (or required including NUL).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return 0 on success, or negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_utf32_to_utf8(
    const dg_pcre2_uchar32 *src,
    size_t src_len,
    unsigned char *dst,
    size_t *dst_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Convert a UTF-16 buffer to NUL-terminated UTF-32 code points.
 *
 * @param src     Input UTF-16 code units.
 * @param src_len Input length in 16-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param dst     Destination UTF-32 buffer, or @c NULL for length query.
 * @param dst_len In: capacity in 32-bit units. Out: written count (or required including NUL).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return 0 on success, or negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_utf16_to_utf32(
    const dg_pcre2_uchar16 *src,
    size_t src_len,
    dg_pcre2_uchar32 *dst,
    size_t *dst_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Convert a UTF-32 code-point buffer to NUL-terminated UTF-16.
 *
 * @param src     Input UTF-32 code points.
 * @param src_len Input length in 32-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param dst     Destination UTF-16 buffer, or @c NULL for length query.
 * @param dst_len In: capacity in 16-bit units. Out: written count (or required including NUL).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return 0 on success, or negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_utf32_to_utf16(
    const dg_pcre2_uchar32 *src,
    size_t src_len,
    dg_pcre2_uchar16 *dst,
    size_t *dst_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Heap-allocating UTF-8 to UTF-16 converter. Free result via @ref dg_utf_free.
 *
 * @param src     Input UTF-8 bytes.
 * @param src_len Input length in bytes, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param out_len Optional output receiving resulting UTF-16 unit count (excluding NUL).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return Newly allocated NUL-terminated UTF-16 buffer, or @c NULL on error/OOM.
 */
dg_pcre2_uchar16 EXPORT *dg_utf8_to_utf16_alloc(
    const unsigned char *src,
    size_t src_len,
    size_t *out_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Heap-allocating UTF-16 to UTF-8 converter. Free result via @ref dg_utf_free.
 *
 * @param src     Input UTF-16 code units.
 * @param src_len Input length in 16-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param out_len Optional output receiving resulting UTF-8 byte count (excluding NUL).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return Newly allocated NUL-terminated UTF-8 buffer, or @c NULL on error/OOM.
 */
unsigned char EXPORT *dg_utf16_to_utf8_alloc(
    const dg_pcre2_uchar16 *src,
    size_t src_len,
    size_t *out_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Cross-platform UTF-8 to native @c wchar_t string converter (UTF-16 on Win32/64, UTF-32 on POSIX).
 *
 * Free result via @ref dg_utf_free.
 *
 * @param src     Input UTF-8 string.
 * @param src_len Input length in bytes, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param out_len Optional output receiving resulting @c wchar_t count (excluding NUL).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return Newly allocated NUL-terminated @c wchar_t string, or @c NULL on error/OOM.
 */
wchar_t EXPORT *dg_utf8_to_wstr_alloc(
    const char *src,
    size_t src_len,
    size_t *out_len,
    dg_pcre2_uint32 flags);

/**
 * @brief Cross-platform native @c wchar_t string to UTF-8 converter (UTF-16 on Win32/64, UTF-32 on POSIX).
 *
 * Free result via @ref dg_utf_free.
 *
 * @param src     Input @c wchar_t string.
 * @param src_len Input length in @c wchar_t units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param out_len Optional output receiving resulting UTF-8 byte count (excluding NUL).
 * @param flags   Bitwise OR of @c DG_UTF_* flags.
 * @return Newly allocated NUL-terminated UTF-8 string, or @c NULL on error/OOM.
 */
char EXPORT *dg_wstr_to_utf8_alloc(
    const wchar_t *src,
    size_t src_len,
    size_t *out_len,
    dg_pcre2_uint32 flags);

/**
 * @brief In-place byte-swap for UTF-16LE <-> UTF-16BE conversion.
 *
 * @param buf UTF-16 buffer to byte-swap in place.
 * @param len Number of 16-bit code units (or @ref DG_PCRE2_ZERO_TERMINATED).
 */
void EXPORT dg_utf16_swap_endian(dg_pcre2_uchar16 *buf, size_t len);

/**
 * @brief Release a buffer allocated by @c dg_utf*_alloc routines.
 *
 * @param ptr Pointer to free (safe to pass @c NULL).
 */
void EXPORT dg_utf_free(void *ptr);

/* ========================================================================= */
/* PCRE2-16 Compatible API (UTF-16 / Windows wchar_t / Delphi UnicodeString) */
/* Exact parameter lists matching <pcre2.h> with PCRE2_CODE_UNIT_WIDTH == 16 */
/* ========================================================================= */

/**
 * @brief Compile a UTF-16 pattern into a 16-bit PCRE2-compatible handle.
 *
 * Matches @c pcre2_compile_16(). Error offsets are reported in UTF-16 code units.
 *
 * @param pattern     Pointer to UTF-16 pattern code units.
 * @param length      Length in 16-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param options     Bitwise OR of @c DG_PCRE2_* compile option flags (@ref DG_PCRE2_UTF enabled automatically).
 * @param errorcode   Optional pointer receiving compile error code (100 on success).
 * @param erroroffset Optional pointer receiving UTF-16 code-unit offset of any syntax error.
 * @param ccontext    Optional compile context, or @c NULL.
 * @return Compiled 16-bit pattern handle, or @c NULL on error. Free via @ref dg_pcre2_code_free_16.
 */
dg_pcre2_code_16 EXPORT *dg_pcre2_compile_16(
    dg_pcre2_sptr16 pattern,
    dg_pcre2_size length,
    dg_pcre2_uint32 options,
    int *errorcode,
    dg_pcre2_size *erroroffset,
    dg_pcre2_compile_context *ccontext);

/**
 * @brief Create an independent deep copy of a 16-bit compiled pattern.
 *
 * Matches @c pcre2_code_copy_16().
 *
 * @param code Compiled 16-bit pattern to duplicate.
 * @return Newly allocated copy, or @c NULL on error/OOM.
 */
dg_pcre2_code_16 EXPORT *dg_pcre2_code_copy_16(const dg_pcre2_code_16 *code);

/**
 * @brief Destroy a 16-bit compiled pattern.
 *
 * Matches @c pcre2_code_free_16().
 *
 * @param code Compiled 16-bit pattern to free (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_code_free_16(dg_pcre2_code_16 *code);

/**
 * @brief Query metadata about a 16-bit compiled pattern.
 *
 * Matches @c pcre2_pattern_info_16().
 *
 * @param code  Compiled 16-bit pattern handle.
 * @param what  Metadata selector (@c DG_PCRE2_INFO_*).
 * @param where Output pointer receiving value, or @c NULL to query byte size.
 * @return 0 on success (or size when @p where is @c NULL), or negative error code.
 */
int EXPORT dg_pcre2_pattern_info_16(
    const dg_pcre2_code_16 *code,
    dg_pcre2_uint32 what,
    void *where);

/**
 * @brief Allocate a 16-bit match data block with @p ovecsize capture pairs.
 *
 * Matches @c pcre2_match_data_create_16().
 *
 * @param ovecsize Number of offset pairs (minimum 1).
 * @param gcontext Optional general context, or @c NULL.
 * @return Newly allocated 16-bit match data block, or @c NULL on OOM.
 */
dg_pcre2_match_data_16 EXPORT *dg_pcre2_match_data_create_16(
    dg_pcre2_uint32 ovecsize,
    dg_pcre2_general_context *gcontext);

/**
 * @brief Allocate a 16-bit match data block sized to hold all capture groups of @p code.
 *
 * Matches @c pcre2_match_data_create_from_pattern_16().
 *
 * @param code     Compiled 16-bit pattern.
 * @param gcontext Optional general context, or @c NULL.
 * @return Newly allocated 16-bit match data block, or @c NULL on error/OOM.
 */
dg_pcre2_match_data_16 EXPORT *dg_pcre2_match_data_create_from_pattern_16(
    const dg_pcre2_code_16 *code,
    dg_pcre2_general_context *gcontext);

/**
 * @brief Destroy a 16-bit match data block.
 *
 * Matches @c pcre2_match_data_free_16().
 *
 * @param match_data Match data block to free (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_match_data_free_16(dg_pcre2_match_data_16 *match_data);

/**
 * @brief Retrieve the ovector pointer (offsets in UTF-16 code units).
 *
 * Matches @c pcre2_get_ovector_pointer_16().
 *
 * @param match_data 16-bit match data block.
 * @return Pointer to @c 2 * ovecsize UTF-16 offsets, or @c NULL.
 */
dg_pcre2_size EXPORT *dg_pcre2_get_ovector_pointer_16(dg_pcre2_match_data_16 *match_data);

/**
 * @brief Retrieve the number of offset pairs in @p match_data.
 *
 * Matches @c pcre2_get_ovector_count_16().
 *
 * @param match_data 16-bit match data block.
 * @return Number of valid offset pairs, or 0.
 */
dg_pcre2_uint32 EXPORT dg_pcre2_get_ovector_count_16(dg_pcre2_match_data_16 *match_data);

/**
 * @brief Retrieve the starting UTF-16 code-unit offset of the last match.
 *
 * Matches @c pcre2_get_startchar_16().
 *
 * @param match_data 16-bit match data block.
 * @return UTF-16 code-unit offset, or @ref DG_PCRE2_UNSET.
 */
dg_pcre2_size EXPORT dg_pcre2_get_startchar_16(dg_pcre2_match_data_16 *match_data);

/**
 * @brief Execute a 16-bit compiled pattern against a UTF-16 subject.
 *
 * Matches @c pcre2_match_16(). All offsets in @p startoffset and @p match_data
 * ovector are measured in 16-bit UTF-16 code units.
 *
 * @param code        Compiled 16-bit pattern.
 * @param subject     Pointer to UTF-16 subject code units.
 * @param length      Subject length in 16-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param startoffset Starting UTF-16 code-unit offset.
 * @param options     Bitwise OR of @c DG_PCRE2_* match flags.
 * @param match_data  16-bit match data block receiving UTF-16 offsets.
 * @param mcontext    Optional match context, or @c NULL.
 * @return Highest set capture index + 1 on match (0 if ovector too small),
 *         @ref DG_PCRE2_ERROR_NOMATCH, or negative error code.
 */
int EXPORT dg_pcre2_match_16(
    const dg_pcre2_code_16 *code,
    dg_pcre2_sptr16 subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_match_context *mcontext);

/**
 * @brief Look up capture group number from a UTF-16 group name.
 *
 * Matches @c pcre2_substring_number_from_name_16().
 *
 * @param code Compiled 16-bit pattern.
 * @param name NUL-terminated UTF-16 group name.
 * @return Group number (> 0), or negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substring_number_from_name_16(
    const dg_pcre2_code_16 *code,
    dg_pcre2_sptr16 name);

/**
 * @brief Retrieve the UTF-16 code-unit length of a numbered captured substring.
 *
 * Matches @c pcre2_substring_length_bynumber_16().
 *
 * @param match_data Populated 16-bit match data.
 * @param number     Capture group number.
 * @param length     Optional output receiving length in 16-bit units.
 * @return 0 on success, or negative error code.
 */
int EXPORT dg_pcre2_substring_length_bynumber_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_size *length);

/**
 * @brief Retrieve the UTF-16 code-unit length of a named captured substring.
 *
 * Matches @c pcre2_substring_length_byname_16().
 *
 * @param match_data Populated 16-bit match data.
 * @param name       NUL-terminated UTF-16 group name.
 * @param length     Optional output receiving length in 16-bit units.
 * @return 0 on success, or negative error code.
 */
int EXPORT dg_pcre2_substring_length_byname_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_sptr16 name,
    dg_pcre2_size *length);

/**
 * @brief Copy a numbered UTF-16 captured substring into a caller buffer.
 *
 * Matches @c pcre2_substring_copy_bynumber_16().
 *
 * @param match_data Populated 16-bit match data.
 * @param number     Capture group number.
 * @param buffer     Destination UTF-16 buffer.
 * @param bufflen    In: buffer capacity in 16-bit units (including NUL). Out: copied length.
 * @return 0 on success, or negative error code.
 */
int EXPORT dg_pcre2_substring_copy_bynumber_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_uchar16 *buffer,
    dg_pcre2_size *bufflen);

/**
 * @brief Copy a named UTF-16 captured substring into a caller buffer.
 *
 * Matches @c pcre2_substring_copy_byname_16().
 *
 * @param match_data Populated 16-bit match data.
 * @param name       NUL-terminated UTF-16 group name.
 * @param buffer     Destination UTF-16 buffer.
 * @param bufflen    In: buffer capacity in 16-bit units (including NUL). Out: copied length.
 * @return 0 on success, or negative error code.
 */
int EXPORT dg_pcre2_substring_copy_byname_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_sptr16 name,
    dg_pcre2_uchar16 *buffer,
    dg_pcre2_size *bufflen);

/**
 * @brief Allocate and extract a numbered UTF-16 captured substring.
 *
 * Matches @c pcre2_substring_get_bynumber_16(). Release via @ref dg_pcre2_substring_free_16.
 *
 * @param match_data Populated 16-bit match data.
 * @param number     Capture group number.
 * @param bufferptr  Output receiving allocated NUL-terminated UTF-16 buffer.
 * @param bufflen    Output receiving length in 16-bit units (excluding NUL).
 * @return 0 on success, or negative error code.
 */
int EXPORT dg_pcre2_substring_get_bynumber_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_uchar16 **bufferptr,
    dg_pcre2_size *bufflen);

/**
 * @brief Allocate and extract a named UTF-16 captured substring.
 *
 * Matches @c pcre2_substring_get_byname_16(). Release via @ref dg_pcre2_substring_free_16.
 *
 * @param match_data Populated 16-bit match data.
 * @param name       NUL-terminated UTF-16 group name.
 * @param bufferptr  Output receiving allocated NUL-terminated UTF-16 buffer.
 * @param bufflen    Output receiving length in 16-bit units (excluding NUL).
 * @return 0 on success, or negative error code.
 */
int EXPORT dg_pcre2_substring_get_byname_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_sptr16 name,
    dg_pcre2_uchar16 **bufferptr,
    dg_pcre2_size *bufflen);

/**
 * @brief Free a UTF-16 substring buffer returned by @c dg_pcre2_substring_get_*_16.
 *
 * Matches @c pcre2_substring_free_16().
 *
 * @param buffer Buffer pointer to free (safe to pass @c NULL).
 */
void EXPORT dg_pcre2_substring_free_16(dg_pcre2_uchar16 *buffer);

/**
 * @brief Perform UTF-16 pattern matching and replacement into a caller-supplied UTF-16 buffer.
 *
 * Matches @c pcre2_substitute_16().
 *
 * @param code         Compiled 16-bit pattern.
 * @param subject      UTF-16 subject code units.
 * @param length       Subject length in 16-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param startoffset  Starting UTF-16 code-unit offset.
 * @param options      Bitwise OR of match and @c DG_PCRE2_SUBSTITUTE_* flags.
 * @param match_data   Optional 16-bit match data block, or @c NULL.
 * @param mcontext     Optional match context, or @c NULL.
 * @param replacement  UTF-16 replacement template.
 * @param rlength      Replacement length in 16-bit units, or @ref DG_PCRE2_ZERO_TERMINATED.
 * @param outputbuffer Destination UTF-16 buffer (may be @c NULL when querying overflow length).
 * @param outlengthptr In: capacity in 16-bit units. Out: written length excluding NUL
 *                     (or required capacity including NUL on @c OVERFLOW_LENGTH).
 * @return Number of substitutions made (>= 0), or negative @c DG_PCRE2_ERROR_* code.
 */
int EXPORT dg_pcre2_substitute_16(
    const dg_pcre2_code_16 *code,
    dg_pcre2_sptr16 subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_match_context *mcontext,
    dg_pcre2_sptr16 replacement,
    dg_pcre2_size rlength,
    dg_pcre2_uchar16 *outputbuffer,
    dg_pcre2_size *outlengthptr);

/**
 * @brief Retrieve a human-readable error message encoded as UTF-16.
 *
 * Matches @c pcre2_get_error_message_16().
 *
 * @param errorcode Error code returned by @c dg_pcre2_* functions.
 * @param buffer    Destination UTF-16 buffer.
 * @param bufflen   Capacity of @p buffer in 16-bit units.
 * @return Message length in 16-bit units (excluding NUL) on success,
 *         @ref DG_PCRE2_ERROR_NOMEMORY if truncated, or @ref DG_PCRE2_ERROR_BADDATA.
 */
int EXPORT dg_pcre2_get_error_message_16(
    int errorcode,
    dg_pcre2_uchar16 *buffer,
    dg_pcre2_size bufflen);

#ifdef __cplusplus
}
#endif


/******************************************************************************
 * PCRE2 / Automake fallback configuration snippet for config.h
 *
 * In configure.ac:
 *   PKG_CHECK_MODULES([PCRE2], [libpcre2-8],
 *     [AC_DEFINE([HAVE_PCRE2], [1], [Define to 1 if libpcre2-8 is available.])],
 *     [AC_MSG_NOTICE([libpcre2-8 not found; using built-in dg_pcre2 fallback])])
 *
 * When HAVE_PCRE2 is defined, standard <pcre2.h> symbols are used directly.
 * When HAVE_PCRE2 is NOT defined, all PCRE2 types, constants, and functions
 * transparently map onto the built-in dg_pcre2_* module in regexp.h / regexp.c.
 ******************************************************************************/

#ifndef DG_PCRE2_COMPAT_H
#define DG_PCRE2_COMPAT_H

#ifdef HAVE_PCRE2

#ifndef PCRE2_CODE_UNIT_WIDTH
#  define PCRE2_CODE_UNIT_WIDTH 8
#endif
#include <pcre2.h>

#else /* !HAVE_PCRE2: fallback to standalone dg_pcre2_* module */

#include "regexp.h"

/* Types & sentinels */
#define PCRE2_UCHAR8                     dg_pcre2_uchar
#define PCRE2_SPTR8                      dg_pcre2_sptr
#define PCRE2_UCHAR16                    dg_pcre2_uchar16
#define PCRE2_SPTR16                     dg_pcre2_sptr16
#define PCRE2_UCHAR32                    dg_pcre2_uchar32
#define PCRE2_SPTR32                     dg_pcre2_sptr32
#define PCRE2_SIZE                       dg_pcre2_size
#define PCRE2_ZERO_TERMINATED            DG_PCRE2_ZERO_TERMINATED
#define PCRE2_UNSET                      DG_PCRE2_UNSET

#define pcre2_code_8                     dg_pcre2_code
#define pcre2_match_data_8               dg_pcre2_match_data
#define pcre2_code_16                    dg_pcre2_code_16
#define pcre2_match_data_16              dg_pcre2_match_data_16
#define pcre2_general_context            dg_pcre2_general_context
#define pcre2_compile_context            dg_pcre2_compile_context
#define pcre2_match_context              dg_pcre2_match_context

#if defined(PCRE2_CODE_UNIT_WIDTH) && PCRE2_CODE_UNIT_WIDTH == 16
#  define PCRE2_UCHAR                    dg_pcre2_uchar16
#  define PCRE2_SPTR                     dg_pcre2_sptr16
#  define pcre2_code                     dg_pcre2_code_16
#  define pcre2_match_data               dg_pcre2_match_data_16
#else
#  define PCRE2_UCHAR                    dg_pcre2_uchar
#  define PCRE2_SPTR                     dg_pcre2_sptr
#  define pcre2_code                     dg_pcre2_code
#  define pcre2_match_data               dg_pcre2_match_data
#endif

/* Compile / match / substitute options */
#define PCRE2_ANCHORED                   DG_PCRE2_ANCHORED
#define PCRE2_NO_UTF_CHECK               DG_PCRE2_NO_UTF_CHECK
#define PCRE2_ENDANCHORED                DG_PCRE2_ENDANCHORED
#define PCRE2_ALLOW_EMPTY_CLASS          DG_PCRE2_ALLOW_EMPTY_CLASS
#define PCRE2_CASELESS                   DG_PCRE2_CASELESS
#define PCRE2_DOLLAR_ENDONLY             DG_PCRE2_DOLLAR_ENDONLY
#define PCRE2_DOTALL                     DG_PCRE2_DOTALL
#define PCRE2_DUPNAMES                   DG_PCRE2_DUPNAMES
#define PCRE2_EXTENDED                   DG_PCRE2_EXTENDED
#define PCRE2_MULTILINE                  DG_PCRE2_MULTILINE
#define PCRE2_NO_AUTO_CAPTURE            DG_PCRE2_NO_AUTO_CAPTURE
#define PCRE2_UNGREEDY                   DG_PCRE2_UNGREEDY
#define PCRE2_UTF                        DG_PCRE2_UTF

#define PCRE2_NOTBOL                     DG_PCRE2_NOTBOL
#define PCRE2_NOTEOL                     DG_PCRE2_NOTEOL
#define PCRE2_NOTEMPTY                   DG_PCRE2_NOTEMPTY
#define PCRE2_NOTEMPTY_ATSTART           DG_PCRE2_NOTEMPTY_ATSTART
#define PCRE2_DFA_SHORTEST               DG_PCRE2_DFA_SHORTEST
#define PCRE2_COPY_MATCHED_SUBJECT       DG_PCRE2_COPY_MATCHED_SUBJECT

#define PCRE2_SUBSTITUTE_GLOBAL           DG_PCRE2_SUBSTITUTE_GLOBAL
#define PCRE2_SUBSTITUTE_EXTENDED         DG_PCRE2_SUBSTITUTE_EXTENDED
#define PCRE2_SUBSTITUTE_UNSET_EMPTY      DG_PCRE2_SUBSTITUTE_UNSET_EMPTY
#define PCRE2_SUBSTITUTE_UNKNOWN_UNSET    DG_PCRE2_SUBSTITUTE_UNKNOWN_UNSET
#define PCRE2_SUBSTITUTE_OVERFLOW_LENGTH  DG_PCRE2_SUBSTITUTE_OVERFLOW_LENGTH
#define PCRE2_SUBSTITUTE_LITERAL          DG_PCRE2_SUBSTITUTE_LITERAL
#define PCRE2_SUBSTITUTE_MATCHED          DG_PCRE2_SUBSTITUTE_MATCHED
#define PCRE2_SUBSTITUTE_REPLACEMENT_ONLY DG_PCRE2_SUBSTITUTE_REPLACEMENT_ONLY

/* Pattern info / config / newline constants */
#define PCRE2_INFO_ALLOPTIONS            DG_PCRE2_INFO_ALLOPTIONS
#define PCRE2_INFO_ARGOPTIONS            DG_PCRE2_INFO_ARGOPTIONS
#define PCRE2_INFO_CAPTURECOUNT          DG_PCRE2_INFO_CAPTURECOUNT
#define PCRE2_INFO_MAXLOOKBEHIND         DG_PCRE2_INFO_MAXLOOKBEHIND
#define PCRE2_INFO_MINLENGTH             DG_PCRE2_INFO_MINLENGTH
#define PCRE2_INFO_NAMECOUNT             DG_PCRE2_INFO_NAMECOUNT
#define PCRE2_INFO_NAMEENTRYSIZE         DG_PCRE2_INFO_NAMEENTRYSIZE
#define PCRE2_INFO_NAMETABLE             DG_PCRE2_INFO_NAMETABLE
#define PCRE2_INFO_SIZE                  DG_PCRE2_INFO_SIZE

#define PCRE2_CONFIG_BSR                 DG_PCRE2_CONFIG_BSR
#define PCRE2_CONFIG_JIT                 DG_PCRE2_CONFIG_JIT
#define PCRE2_CONFIG_NEWLINE             DG_PCRE2_CONFIG_NEWLINE
#define PCRE2_CONFIG_PARENSLIMIT         DG_PCRE2_CONFIG_PARENSLIMIT
#define PCRE2_CONFIG_MATCHLIMIT          DG_PCRE2_CONFIG_MATCHLIMIT
#define PCRE2_CONFIG_DEPTHLIMIT          DG_PCRE2_CONFIG_DEPTHLIMIT
#define PCRE2_CONFIG_UNICODE             DG_PCRE2_CONFIG_UNICODE
#define PCRE2_CONFIG_VERSION             DG_PCRE2_CONFIG_VERSION

#define PCRE2_NEWLINE_CR                 DG_PCRE2_NEWLINE_CR
#define PCRE2_NEWLINE_LF                 DG_PCRE2_NEWLINE_LF
#define PCRE2_NEWLINE_CRLF               DG_PCRE2_NEWLINE_CRLF
#define PCRE2_NEWLINE_ANY                DG_PCRE2_NEWLINE_ANY
#define PCRE2_NEWLINE_ANYCRLF            DG_PCRE2_NEWLINE_ANYCRLF

/* Error codes */
#define PCRE2_ERROR_NOMATCH              DG_PCRE2_ERROR_NOMATCH
#define PCRE2_ERROR_UTF8_ERR             DG_PCRE2_ERROR_UTF8_ERR
#define PCRE2_ERROR_UTF16_ERR            DG_PCRE2_ERROR_UTF16_ERR
#define PCRE2_ERROR_BADUTFOFFSET         DG_PCRE2_ERROR_BADUTFOFFSET
#define PCRE2_ERROR_BADDATA              DG_PCRE2_ERROR_BADDATA
#define PCRE2_ERROR_BADOFFSET            DG_PCRE2_ERROR_BADOFFSET
#define PCRE2_ERROR_BADOPTION            DG_PCRE2_ERROR_BADOPTION
#define PCRE2_ERROR_BADREPLACEMENT       DG_PCRE2_ERROR_BADREPLACEMENT
#define PCRE2_ERROR_DEPTHLIMIT           DG_PCRE2_ERROR_DEPTHLIMIT
#define PCRE2_ERROR_MATCHLIMIT           DG_PCRE2_ERROR_MATCHLIMIT
#define PCRE2_ERROR_NOMEMORY             DG_PCRE2_ERROR_NOMEMORY
#define PCRE2_ERROR_NOSUBSTRING          DG_PCRE2_ERROR_NOSUBSTRING
#define PCRE2_ERROR_NOUNIQUESUBSTRING    DG_PCRE2_ERROR_NOUNIQUESUBSTRING
#define PCRE2_ERROR_NULL                 DG_PCRE2_ERROR_NULL
#define PCRE2_ERROR_UNAVAILABLE          DG_PCRE2_ERROR_UNAVAILABLE
#define PCRE2_ERROR_UNSET                DG_PCRE2_ERROR_UNSET
#define PCRE2_ERROR_BADSUBSPATTERN       DG_PCRE2_ERROR_BADSUBSPATTERN

/* Explicit 8-bit and 16-bit function mappings */
#define pcre2_compile_8                     dg_pcre2_compile
#define pcre2_code_copy_8                   dg_pcre2_code_copy
#define pcre2_code_free_8                   dg_pcre2_code_free
#define pcre2_pattern_info_8                dg_pcre2_pattern_info
#define pcre2_match_data_create_8           dg_pcre2_match_data_create
#define pcre2_match_data_create_from_pattern_8 dg_pcre2_match_data_create_from_pattern
#define pcre2_match_data_free_8             dg_pcre2_match_data_free
#define pcre2_get_ovector_pointer_8         dg_pcre2_get_ovector_pointer
#define pcre2_get_ovector_count_8           dg_pcre2_get_ovector_count
#define pcre2_get_startchar_8               dg_pcre2_get_startchar
#define pcre2_match_8                       dg_pcre2_match
#define pcre2_dfa_match_8                   dg_pcre2_dfa_match
#define pcre2_substring_number_from_name_8  dg_pcre2_substring_number_from_name
#define pcre2_substring_length_bynumber_8   dg_pcre2_substring_length_bynumber
#define pcre2_substring_length_byname_8     dg_pcre2_substring_length_byname
#define pcre2_substring_copy_bynumber_8     dg_pcre2_substring_copy_bynumber
#define pcre2_substring_copy_byname_8       dg_pcre2_substring_copy_byname
#define pcre2_substring_get_bynumber_8      dg_pcre2_substring_get_bynumber
#define pcre2_substring_get_byname_8        dg_pcre2_substring_get_byname
#define pcre2_substring_free_8              dg_pcre2_substring_free
#define pcre2_substitute_8                  dg_pcre2_substitute
#define pcre2_get_error_message_8           dg_pcre2_get_error_message

#define pcre2_compile_16                    dg_pcre2_compile_16
#define pcre2_code_copy_16                  dg_pcre2_code_copy_16
#define pcre2_code_free_16                  dg_pcre2_code_free_16
#define pcre2_pattern_info_16               dg_pcre2_pattern_info_16
#define pcre2_match_data_create_16          dg_pcre2_match_data_create_16
#define pcre2_match_data_create_from_pattern_16 dg_pcre2_match_data_create_from_pattern_16
#define pcre2_match_data_free_16            dg_pcre2_match_data_free_16
#define pcre2_get_ovector_pointer_16        dg_pcre2_get_ovector_pointer_16
#define pcre2_get_ovector_count_16          dg_pcre2_get_ovector_count_16
#define pcre2_get_startchar_16              dg_pcre2_get_startchar_16
#define pcre2_match_16                      dg_pcre2_match_16
#define pcre2_substring_number_from_name_16 dg_pcre2_substring_number_from_name_16
#define pcre2_substring_length_bynumber_16  dg_pcre2_substring_length_bynumber_16
#define pcre2_substring_length_byname_16    dg_pcre2_substring_length_byname_16
#define pcre2_substring_copy_bynumber_16    dg_pcre2_substring_copy_bynumber_16
#define pcre2_substring_copy_byname_16      dg_pcre2_substring_copy_byname_16
#define pcre2_substring_get_bynumber_16     dg_pcre2_substring_get_bynumber_16
#define pcre2_substring_get_byname_16       dg_pcre2_substring_get_byname_16
#define pcre2_substring_free_16             dg_pcre2_substring_free_16
#define pcre2_substitute_16                 dg_pcre2_substitute_16
#define pcre2_get_error_message_16          dg_pcre2_get_error_message_16

/* Width-dispatched function mappings (exact PCRE2 parameter lists) */
#define pcre2_general_context_create      dg_pcre2_general_context_create
#define pcre2_general_context_copy        dg_pcre2_general_context_copy
#define pcre2_general_context_free        dg_pcre2_general_context_free

#define pcre2_compile_context_create      dg_pcre2_compile_context_create
#define pcre2_compile_context_copy        dg_pcre2_compile_context_copy
#define pcre2_compile_context_free        dg_pcre2_compile_context_free
#define pcre2_set_newline                 dg_pcre2_set_newline
#define pcre2_set_parens_nest_limit       dg_pcre2_set_parens_nest_limit

#define pcre2_match_context_create        dg_pcre2_match_context_create
#define pcre2_match_context_copy          dg_pcre2_match_context_copy
#define pcre2_match_context_free          dg_pcre2_match_context_free
#define pcre2_set_match_limit             dg_pcre2_set_match_limit
#define pcre2_set_depth_limit             dg_pcre2_set_depth_limit

#if defined(PCRE2_CODE_UNIT_WIDTH) && PCRE2_CODE_UNIT_WIDTH == 16
#  define pcre2_compile                     dg_pcre2_compile_16
#  define pcre2_code_copy                   dg_pcre2_code_copy_16
#  define pcre2_code_free                   dg_pcre2_code_free_16
#  define pcre2_pattern_info                dg_pcre2_pattern_info_16
#  define pcre2_match_data_create           dg_pcre2_match_data_create_16
#  define pcre2_match_data_create_from_pattern dg_pcre2_match_data_create_from_pattern_16
#  define pcre2_match_data_free             dg_pcre2_match_data_free_16
#  define pcre2_get_ovector_pointer         dg_pcre2_get_ovector_pointer_16
#  define pcre2_get_ovector_count           dg_pcre2_get_ovector_count_16
#  define pcre2_get_startchar               dg_pcre2_get_startchar_16
#  define pcre2_match                       dg_pcre2_match
#  define pcre2_dfa_match                   dg_pcre2_dfa_match_16
#  define pcre2_substring_number_from_name  dg_pcre2_substring_number_from_name_16
#  define pcre2_substring_length_bynumber   dg_pcre2_substring_length_bynumber_16
#  define pcre2_substring_length_byname     dg_pcre2_substring_length_byname_16
#  define pcre2_substring_copy_bynumber     dg_pcre2_substring_copy_bynumber_16
#  define pcre2_substring_copy_byname       dg_pcre2_substring_copy_byname_16
#  define pcre2_substring_get_bynumber      dg_pcre2_substring_get_bynumber_16
#  define pcre2_substring_get_byname        dg_pcre2_substring_get_byname_16
#  define pcre2_substring_free              dg_pcre2_substring_free_16
#  define pcre2_substitute                  dg_pcre2_substitute_16
#  define pcre2_get_error_message           dg_pcre2_get_error_message_16
#else
#  define pcre2_compile                     dg_pcre2_compile
#  define pcre2_code_copy                   dg_pcre2_code_copy
#  define pcre2_code_free                   dg_pcre2_code_free
#  define pcre2_pattern_info                dg_pcre2_pattern_info
#  define pcre2_match_data_create           dg_pcre2_match_data_create
#  define pcre2_match_data_create_from_pattern dg_pcre2_match_data_create_from_pattern
#  define pcre2_match_data_free             dg_pcre2_match_data_free
#  define pcre2_get_ovector_pointer         dg_pcre2_get_ovector_pointer
#  define pcre2_get_ovector_count           dg_pcre2_get_ovector_count
#  define pcre2_get_startchar               dg_pcre2_get_startchar
#  define pcre2_match                       dg_pcre2_match
#  define pcre2_dfa_match                   dg_pcre2_dfa_match
#  define pcre2_substring_number_from_name  dg_pcre2_substring_number_from_name
#  define pcre2_substring_length_bynumber   dg_pcre2_substring_length_bynumber
#  define pcre2_substring_length_byname     dg_pcre2_substring_length_byname
#  define pcre2_substring_copy_bynumber     dg_pcre2_substring_copy_bynumber
#  define pcre2_substring_copy_byname       dg_pcre2_substring_copy_byname
#  define pcre2_substring_get_bynumber      dg_pcre2_substring_get_bynumber
#  define pcre2_substring_get_byname        dg_pcre2_substring_get_byname
#  define pcre2_substring_free              dg_pcre2_substring_free
#  define pcre2_substitute                  dg_pcre2_substitute
#  define pcre2_get_error_message           dg_pcre2_get_error_message
#endif
#define pcre2_config                      dg_pcre2_config

#endif /* HAVE_PCRE2 */

#endif /* DG_PCRE2_COMPAT_H */




/**
 * @example sample_regexp.c
 * Beginner tutorial & PCRE2-comparable benchmark for @c dg_regexp.
 */
#endif /* DG_REGEXP_H */
