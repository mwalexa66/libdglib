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
 ******************************************************************************/

/**
 * @file dggetopt.h
 * @brief Portable ANSI C89 GNU-compatible command-line parser (narrow and wide).
 *
 * Features:
 *  - Full narrow (@c char) and wide (@c wchar_t, @c _w suffix) APIs for Win32
 *    and Unix/Linux portability.
 *  - Reentrant (@c _r) variants backed by caller-owned ::dg_getopt_data /
 *    ::dg_getopt_data_w structs, plus a default global state struct accessed
 *    through dg_getopt_global_state() / dg_getopt_global_state_w() (no raw
 *    exported global variables, DLL-safe on Windows).
 *  - Enriched ::dgoption / ::dgoption_w structs with a @c desc field and
 *    built-in help printers / formatters.
 *  - Unified flag handling: when @c flag != @c NULL, BOTH the long option
 *    (@c --name) and its paired short option (@c -val) set @c *flag and
 *    return @c 1. Short-option characters placed in @c val are validated
 *    against @c optstring.
 *  - GCC-style @c argv permutation (options may appear before or after
 *    non-option arguments; @c POSIXLY_CORRECT is deliberately ignored).
 *  - Concatenated short options (@c -stf @c file), repeated options
 *    (@c -I @c ../src @c -I/data), @c -- terminator, unambiguous long-option
 *    prefix abbreviation, and @c getopt_long_only support.
 *  - Zero heap allocations (O(1) stack space, Valgrind-clean).
 *  - Optional drop-in GNU @c getopt macro wrappers (disable with
 *    `#define DG_GETOPT_NO_GNU_COMPAT` before including this header).
 */

#ifndef DGGETOPT_H
#define DGGETOPT_H

#include "libdglib.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dggetopt_has_arg Option Argument Requirement Constants
 * @{
 */
#define DG_NO_ARGUMENT        0 /**< Option takes no argument. */
#define DG_REQUIRED_ARGUMENT  1 /**< Option requires an argument. */
#define DG_OPTIONAL_ARGUMENT  2 /**< Option accepts an optional attached argument. */
/** @} */

/**
 * @struct dgoption
 * @brief Narrow (@c char) long-option descriptor with built-in help text.
 *
 * Terminate an option array with an all-zero sentinel entry
 * @c { @c NULL, @c 0, @c NULL, @c 0, @c NULL @c }.
 *
 * Behavior of @c flag and @c val:
 *  - If @c flag == @c NULL: matching @c --name or @c -val returns @c val.
 *  - If @c flag != @c NULL and @c val == 0: long-option-only boolean flag;
 *    matching @c --name sets @c *flag = 1 and returns @c 0.
 *  - If @c flag != @c NULL and @c val != 0: matching @c --name or @c -val
 *    sets @c *flag (to @c 1 for short-option chars, or to @c val for
 *    non-printable flag values) and returns @c 1.
 *  - If @c val is a printable ASCII short-option character (@c 0x21..0x7E),
 *    it must also appear in @c optstring; otherwise an invalid-option error
 *    (@c '?') is returned. Use @c val == 0 or @c val >= 256 for long-only
 *    options with no short-option alias.
 */
typedef struct dgoption {
    const char *name;     /**< Long option name without leading "--" (NULL terminates list). */
    int         has_arg;  /**< ::DG_NO_ARGUMENT, ::DG_REQUIRED_ARGUMENT, or ::DG_OPTIONAL_ARGUMENT. */
    int        *flag;     /**< Optional pointer to int flag set when option matches. */
    int         val;      /**< Return value (if flag == NULL) or paired short-option character. */
    const char *desc;     /**< Human-readable help description for dg_getopt_print_help(). */
} dgoption;

/**
 * @struct dgoption_w
 * @brief Wide (@c wchar_t) long-option descriptor with built-in help text.
 *
 * Win32-friendly wide-character counterpart to ::dgoption.
 * Terminate an option array with @c { @c NULL, @c 0, @c NULL, @c 0, @c NULL @c }.
 */
typedef struct dgoption_w {
    const wchar_t *name;    /**< Long option name without leading L"--" (NULL terminates list). */
    int            has_arg; /**< ::DG_NO_ARGUMENT, ::DG_REQUIRED_ARGUMENT, or ::DG_OPTIONAL_ARGUMENT. */
    int           *flag;    /**< Optional pointer to int flag set when option matches. */
    int            val;     /**< Return value (if flag == NULL) or paired short-option character. */
    const wchar_t *desc;    /**< Human-readable help description for dg_getopt_print_help_w(). */
} dgoption_w;

/**
 * @struct dg_getopt_data
 * @brief Reentrant parser state for narrow (@c char) option parsing.
 *
 * Replaces static global @c optarg, @c optind, @c opterr, and @c optopt.
 * Initialize with dg_getopt_init() before first use (or zero-initialize and
 * let the parser auto-initialize on first call).
 */
typedef struct dg_getopt_data {
    char       *dg_optarg;     /**< Argument associated with the current option, or NULL. */
    int         dg_optind;     /**< Index of the next argv element to process (starts at 1). */
    int         dg_opterr;     /**< Non-zero to print diagnostic messages to stderr (default 1). */
    int         dg_optopt;     /**< Unrecognized or missing-argument option character. */
    /* Internal parser state (do not modify directly) */
    int         initialized;   /**< Non-zero once initialized. */
    const char *nextchar;      /**< Cursor inside the current clustered short-option token. */
    int         first_nonopt;  /**< Start index of deferred non-option arguments in argv. */
    int         last_nonopt;   /**< End index (exclusive) of deferred non-option arguments. */
} dg_getopt_data;

/**
 * @struct dg_getopt_data_w
 * @brief Reentrant parser state for wide (@c wchar_t) option parsing.
 *
 * Initialize with dg_getopt_init_w() before first use.
 */
typedef struct dg_getopt_data_w {
    wchar_t       *dg_optarg;    /**< Wide argument associated with the current option, or NULL. */
    int            dg_optind;    /**< Index of the next argv element to process (starts at 1). */
    int            dg_opterr;    /**< Non-zero to print diagnostic messages to stderr (default 1). */
    int            dg_optopt;    /**< Unrecognized or missing-argument option character. */
    /* Internal parser state (do not modify directly) */
    int            initialized;  /**< Non-zero once initialized. */
    const wchar_t *nextchar;     /**< Cursor inside the current clustered wide short-option token. */
    int            first_nonopt; /**< Start index of deferred non-option arguments in argv. */
    int            last_nonopt;  /**< End index (exclusive) of deferred non-option arguments. */
} dg_getopt_data_w;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * State initialization & global state accessors (DLL-safe)
 * ========================================================================= */

/**
 * @brief Return a pointer to the default global narrow parser state struct.
 *
 * Automatically initializes the global state on first access if not yet
 * initialized. Using an accessor function avoids DLL data-export issues on
 * Windows while keeping @c optarg / @c optind / @c opterr / @c optopt
 * assignable as lvalues through header macros.
 *
 * @return Non-NULL pointer to the global ::dg_getopt_data instance.
 */
dg_getopt_data EXPORT *dg_getopt_global_state(void);

/**
 * @brief Return a pointer to the default global wide parser state struct.
 *
 * @return Non-NULL pointer to the global ::dg_getopt_data_w instance.
 */
dg_getopt_data_w EXPORT *dg_getopt_global_state_w(void);

/**
 * @brief Initialize or reset a narrow ::dg_getopt_data parser state.
 *
 * Sets @c optind = 1, @c opterr = 1, @c optopt = 0, @c optarg = NULL, and
 * resets internal scan/permutation cursors.
 *
 * @param d Pointer to a ::dg_getopt_data struct to initialize, or @c NULL
 *          to initialize/reset the global state returned by
 *          dg_getopt_global_state().
 */
void EXPORT dg_getopt_init(dg_getopt_data *d);

/**
 * @brief Initialize or reset a wide ::dg_getopt_data_w parser state.
 *
 * @param d Pointer to a ::dg_getopt_data_w struct to initialize, or @c NULL
 *          to initialize/reset the global wide state returned by
 *          dg_getopt_global_state_w().
 */
void EXPORT dg_getopt_init_w(dg_getopt_data_w *d);

/* =========================================================================
 * Narrow (char) GNU-compatible API (uses global dg_getopt_data)
 * ========================================================================= */

/**
 * @brief Parse short command-line options (GNU @c getopt signature).
 *
 * Supports concatenated short options (@c -stf @c file), repeated options
 * (@c -I @c dir1 @c -I dir2), GCC-style permutation of non-option operands,
 * optional arguments (@c "d::"), and silent error mode (leading @c ':').
 *
 * @param argc      Argument count.
 * @param argv      Argument vector (permuted in-place so non-options move to
 *                  @c argv[optind..argc-1] when parsing finishes).
 * @param optstring Short option specification string.
 * @return Option character, @c '?' on unknown option / missing argument
 *         (or @c ':' if @p optstring starts with @c ':'), or @c -1 when done.
 */
int EXPORT dg_getopt(int argc, char * const argv[], const char *optstring);

/**
 * @brief Parse short and @c --long command-line options (GNU @c getopt_long signature).
 *
 * @param argc      Argument count.
 * @param argv      Argument vector (permuted in-place).
 * @param optstring Short option specification string.
 * @param longopts  NULL-terminated array of ::dgoption entries (may be NULL).
 * @param longindex Optional output receiving the matched index in @p longopts.
 * @return Option value, @c 0 when a long-only option had @c flag != @c NULL
 *         and @c val == 0, @c 1 when a paired short/long option had
 *         @c flag != @c NULL, @c '?' / @c ':' on error, or @c -1 when done.
 */
int EXPORT dg_getopt_long(int argc, char * const argv[],
                          const char *optstring,
                          const dgoption *longopts, int *longindex);

/**
 * @brief Parse options allowing single-dash long options (GNU @c getopt_long_only signature).
 *
 * Single-dash tokens (e.g. @c -stack or @c -output=file) are matched against
 * @p longopts first and fall back to short options in @p optstring if no
 * long option matches.
 *
 * @param argc      Argument count.
 * @param argv      Argument vector (permuted in-place).
 * @param optstring Short option specification string.
 * @param longopts  NULL-terminated array of ::dgoption entries (may be NULL).
 * @param longindex Optional output receiving the matched index in @p longopts.
 * @return Option value, @c 1 when @c flag != @c NULL, @c '?' / @c ':' on error,
 *         or @c -1 when no options remain.
 */
int EXPORT dg_getopt_long_only(int argc, char * const argv[],
                               const char *optstring,
                               const dgoption *longopts, int *longindex);

/* =========================================================================
 * Narrow (char) reentrant (_r) API (thread-safe, caller-owned state)
 * ========================================================================= */

/**
 * @brief Reentrant short-option parser using caller-supplied ::dg_getopt_data.
 *
 * @param argc      Argument count.
 * @param argv      Argument vector (permuted in-place).
 * @param optstring Short option specification string.
 * @param d         Caller-owned parser state (must not be NULL).
 * @return Option character, @c '?' / @c ':' on error, or @c -1 when done.
 */
int EXPORT dg_getopt_r(int argc, char * const argv[],
                       const char *optstring, dg_getopt_data *d);

/**
 * @brief Reentrant @c getopt_long using caller-supplied ::dg_getopt_data.
 *
 * @param argc      Argument count.
 * @param argv      Argument vector (permuted in-place).
 * @param optstring Short option specification string.
 * @param longopts  NULL-terminated array of ::dgoption entries (may be NULL).
 * @param longindex Optional output receiving matched index in @p longopts.
 * @param d         Caller-owned parser state (must not be NULL).
 * @return Option value, @c 1 when @c flag != @c NULL, @c '?' / @c ':' on error,
 *         or @c -1 when done.
 */
int EXPORT dg_getopt_long_r(int argc, char * const argv[],
                            const char *optstring,
                            const dgoption *longopts, int *longindex,
                            dg_getopt_data *d);

/**
 * @brief Reentrant @c getopt_long_only using caller-supplied ::dg_getopt_data.
 *
 * @param argc      Argument count.
 * @param argv      Argument vector (permuted in-place).
 * @param optstring Short option specification string.
 * @param longopts  NULL-terminated array of ::dgoption entries (may be NULL).
 * @param longindex Optional output receiving matched index in @p longopts.
 * @param d         Caller-owned parser state (must not be NULL).
 * @return Option value, @c 1 when @c flag != @c NULL, @c '?' / @c ':' on error,
 *         or @c -1 when done.
 */
int EXPORT dg_getopt_long_only_r(int argc, char * const argv[],
                                 const char *optstring,
                                 const dgoption *longopts, int *longindex,
                                 dg_getopt_data *d);

/* =========================================================================
 * Wide (wchar_t) GNU-compatible API (uses global dg_getopt_data_w)
 * ========================================================================= */

/**
 * @brief Parse wide (@c wchar_t) short command-line options.
 *
 * @param argc      Argument count.
 * @param argv      Wide argument vector (permuted in-place).
 * @param optstring Wide short-option specification string.
 * @return Option character, @c '?' / @c ':' on error, or @c -1 when done.
 */
int EXPORT dg_getopt_w(int argc, wchar_t * const argv[],
                       const wchar_t *optstring);

/**
 * @brief Parse wide (@c wchar_t) short and @c --long command-line options.
 *
 * @param argc      Argument count.
 * @param argv      Wide argument vector (permuted in-place).
 * @param optstring Wide short-option specification string.
 * @param longopts  NULL-terminated array of ::dgoption_w entries (may be NULL).
 * @param longindex Optional output receiving matched index in @p longopts.
 * @return Option value, @c 1 when @c flag != @c NULL, @c '?' / @c ':' on error,
 *         or @c -1 when done.
 */
int EXPORT dg_getopt_long_w(int argc, wchar_t * const argv[],
                            const wchar_t *optstring,
                            const dgoption_w *longopts, int *longindex);

/**
 * @brief Parse wide (@c wchar_t) options allowing single-dash long options.
 *
 * @param argc      Argument count.
 * @param argv      Wide argument vector (permuted in-place).
 * @param optstring Wide short-option specification string.
 * @param longopts  NULL-terminated array of ::dgoption_w entries (may be NULL).
 * @param longindex Optional output receiving matched index in @p longopts.
 * @return Option value, @c 1 when @c flag != @c NULL, @c '?' / @c ':' on error,
 *         or @c -1 when done.
 */
int EXPORT dg_getopt_long_only_w(int argc, wchar_t * const argv[],
                                 const wchar_t *optstring,
                                 const dgoption_w *longopts, int *longindex);

/* =========================================================================
 * Wide (wchar_t) reentrant (_r_w) API (thread-safe, caller-owned state)
 * ========================================================================= */

/**
 * @brief Reentrant wide short-option parser using caller-supplied ::dg_getopt_data_w.
 *
 * @param argc      Argument count.
 * @param argv      Wide argument vector (permuted in-place).
 * @param optstring Wide short-option specification string.
 * @param d         Caller-owned wide parser state (must not be NULL).
 * @return Option character, @c '?' / @c ':' on error, or @c -1 when done.
 */
int EXPORT dg_getopt_r_w(int argc, wchar_t * const argv[],
                         const wchar_t *optstring, dg_getopt_data_w *d);

/**
 * @brief Reentrant wide @c getopt_long using caller-supplied ::dg_getopt_data_w.
 *
 * @param argc      Argument count.
 * @param argv      Wide argument vector (permuted in-place).
 * @param optstring Wide short-option specification string.
 * @param longopts  NULL-terminated array of ::dgoption_w entries (may be NULL).
 * @param longindex Optional output receiving matched index in @p longopts.
 * @param d         Caller-owned wide parser state (must not be NULL).
 * @return Option value, @c 1 when @c flag != @c NULL, @c '?' / @c ':' on error,
 *         or @c -1 when done.
 */
int EXPORT dg_getopt_long_r_w(int argc, wchar_t * const argv[],
                              const wchar_t *optstring,
                              const dgoption_w *longopts, int *longindex,
                              dg_getopt_data_w *d);

/**
 * @brief Reentrant wide @c getopt_long_only using caller-supplied ::dg_getopt_data_w.
 *
 * @param argc      Argument count.
 * @param argv      Wide argument vector (permuted in-place).
 * @param optstring Wide short-option specification string.
 * @param longopts  NULL-terminated array of ::dgoption_w entries (may be NULL).
 * @param longindex Optional output receiving matched index in @p longopts.
 * @param d         Caller-owned wide parser state (must not be NULL).
 * @return Option value, @c 1 when @c flag != @c NULL, @c '?' / @c ':' on error,
 *         or @c -1 when done.
 */
int EXPORT dg_getopt_long_only_r_w(int argc, wchar_t * const argv[],
                                   const wchar_t *optstring,
                                   const dgoption_w *longopts, int *longindex,
                                   dg_getopt_data_w *d);

/* =========================================================================
 * Auto-generated help printers & wide buffer formatter
 * ========================================================================= */

/**
 * @brief Print a formatted usage and option help table derived from ::dgoption.
 *
 * Automatically aligns short options (@c -h), long options (@c --help),
 * argument placeholders (`<arg>` / `[=arg]`), and each entry's @c desc text.
 *
 * @param stream       Output stream (defaults to @c stdout if NULL).
 * @param prog_name    Program name shown on the @c Usage: line (optional; omit
 *                     the Usage header if NULL).
 * @param usage_suffix Optional trailing operand syntax (e.g. @c "[OPTIONS] FILE...").
 * @param longopts     NULL-terminated array of ::dgoption entries.
 */
void EXPORT dg_getopt_print_help(FILE *stream, const char *prog_name,
                                 const char *usage_suffix,
                                 const dgoption *longopts);

/**
 * @brief Print a formatted usage and option help table from ::dgoption_w.
 *
 * Encodes wide strings safely as UTF-8 bytes to @p stream so it never conflicts
 * with byte-oriented C stdio streams (e.g. mixed with @c printf on Linux) and
 * compiles under strict ANSI C89.
 *
 * @param stream       Output stream (defaults to @c stdout if NULL).
 * @param prog_name    Wide program name (optional; omit Usage header if NULL).
 * @param usage_suffix Optional wide operand syntax (e.g. @c L"[OPTIONS] FILE...").
 * @param longopts     NULL-terminated array of ::dgoption_w entries.
 */
void EXPORT dg_getopt_print_help_w(FILE *stream, const wchar_t *prog_name,
                                   const wchar_t *usage_suffix,
                                   const dgoption_w *longopts);

/**
 * @brief Format a wide (@c wchar_t) option help table into a caller buffer.
 *
 * Pass @p buf == @c NULL or @p cap == 0 to compute the exact required length
 * (in @c wchar_t units, excluding the terminating @c L'\\0').
 *
 * @param buf          Destination wide buffer, or @c NULL to measure only.
 * @param cap          Capacity of @p buf in @c wchar_t units (including NUL).
 * @param prog_name    Wide program name (optional).
 * @param usage_suffix Optional wide operand syntax.
 * @param longopts     NULL-terminated array of ::dgoption_w entries.
 * @return Total number of @c wchar_t characters that would be written
 *         (excluding terminating NUL).
 */
size_t EXPORT dg_getopt_format_help_w(wchar_t *buf, size_t cap,
                                      const wchar_t *prog_name,
                                      const wchar_t *usage_suffix,
                                      const dgoption_w *longopts);

#ifdef __cplusplus
}
#endif

/* =========================================================================
 * Drop-in GNU getopt compatibility macros
 * Define DG_GETOPT_NO_GNU_COMPAT before including dggetopt.h to disable.
 * ========================================================================= */
#ifndef DG_GETOPT_NO_GNU_COMPAT
/*
 * On POSIX systems, pre-include <unistd.h> BEFORE defining optarg/optind/...
 * macros so any subsequent `#include <unistd.h>` does not macro-expand glibc's
 * `extern char *optarg;` declaration.
 */
#  if defined(__unix__) || defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
#    include <unistd.h>
#  endif
#  ifndef no_argument
#    define no_argument       DG_NO_ARGUMENT        /**< Alias for ::DG_NO_ARGUMENT. */
#  endif
#  ifndef required_argument
#    define required_argument DG_REQUIRED_ARGUMENT  /**< Alias for ::DG_REQUIRED_ARGUMENT. */
#  endif
#  ifndef optional_argument
#    define optional_argument DG_OPTIONAL_ARGUMENT  /**< Alias for ::DG_OPTIONAL_ARGUMENT. */
#  endif
/** @name Drop-In GNU getopt Compatibility Aliases
 *  @{
 */
#  define option              dgoption                                   /**< Alias for ::dgoption. */
#  define option_w            dgoption_w                                 /**< Alias for ::dgoption_w. */
#  define optarg              (dg_getopt_global_state()->dg_optarg)      /**< Global narrow option argument pointer. */
#  define optind              (dg_getopt_global_state()->dg_optind)      /**< Global narrow argv scan index. */
#  define opterr              (dg_getopt_global_state()->dg_opterr)      /**< Global narrow error-printing flag. */
#  define optopt              (dg_getopt_global_state()->dg_optopt)      /**< Global narrow offending option character. */
#  define getopt              dg_getopt                                  /**< Alias for dg_getopt(). */
#  define getopt_long         dg_getopt_long                             /**< Alias for dg_getopt_long(). */
#  define getopt_long_only    dg_getopt_long_only                        /**< Alias for dg_getopt_long_only(). */
#  define getopt_init()       dg_getopt_init(NULL)                       /**< Reset global narrow parser state. */
#  define optarg_w            (dg_getopt_global_state_w()->dg_optarg)    /**< Global wide option argument pointer. */
#  define optind_w            (dg_getopt_global_state_w()->dg_optind)    /**< Global wide argv scan index. */
#  define opterr_w            (dg_getopt_global_state_w()->dg_opterr)    /**< Global wide error-printing flag. */
#  define optopt_w            (dg_getopt_global_state_w()->dg_optopt)    /**< Global wide offending option character. */
#  define getopt_w            dg_getopt_w                                /**< Alias for dg_getopt_w(). */
#  define getopt_long_w       dg_getopt_long_w                           /**< Alias for dg_getopt_long_w(). */
#  define getopt_long_only_w  dg_getopt_long_only_w                      /**< Alias for dg_getopt_long_only_w(). */
#  define getopt_init_w()     dg_getopt_init_w(NULL)                     /**< Reset global wide parser state. */
/** @} */
#endif /* DG_GETOPT_NO_GNU_COMPAT */


/**
 * @example sample_all.c
 * Combined dggetopt-driven runner executing all 48 modular libdglib sample suites.
 */
#endif /* DGGETOPT_H */
