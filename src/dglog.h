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
 * @file dglog.h
 * @brief Thread-safe, buffered, cross-platform logging engine (ANSI C89).
 *
 * Procedural ANSI C89 translation of @c sfpx.logger.pas supporting both
 * independent logger instances (dg_log_create() / dg_log_destroy()) and a
 * built-in global singleton logger (pass @c NULL as @p log to any API call,
 * or retrieve it explicitly via dg_log_default()).
 *
 * Features:
 *  - Five severity levels: @c DG_LOG_INFO ('I'), @c DG_LOG_VERBOSE ('V'),
 *    @c DG_LOG_DEBUG ('D'), @c DG_LOG_WARNING ('W'), and @c DG_LOG_ERROR ('E').
 *  - Fixed 32 KiB buffered file output (matching @c TBufferedFileStream) using
 *    native Win32 @c CreateFileA/@c CreateFileW and POSIX @c open/@c write
 *    with zero per-line heap reallocations.
 *  - Append-or-truncate file creation (narrow and wide @c wchar_t paths).
 *  - Optional user callback (::dg_log_fn) with opaque @c user_ctx, console
 *    echoing, and independent file logging.
 *  - Integrated ::dg_mutex synchronization with explicit dg_log_lock() /
 *    dg_log_unlock() plus thread-safe @c dg_log_safe_* wrappers.
 *  - OS system error formatting (@c FormatMessageA on Win32, @c strerror on
 *    POSIX) for dg_log_error() / dg_log_safe_error().
 *  - Strict ANSI C89 bounded printf-style formatter (requires no C99 @c vsnprintf).
 */

#ifndef DGLOG_H
#define DGLOG_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dglog_constants Logger Return Codes & Buffer Defaults
 * @{
 */
#define DG_LOG_OK               0     /**< Operation succeeded. */
#define DG_LOG_ERR_INVALID     -1     /**< Invalid argument (e.g. NULL filename). */
#define DG_LOG_ERR_IO          -2     /**< File open, seek, write, or flush I/O failure. */
#define DG_LOG_ERR_DISABLED    -3     /**< File logging is not enabled (call dg_log_set_to_file first). */
#define DG_LOG_ERR_NOMEM       -4     /**< Memory allocation failure. */

#define DG_LOG_DEFAULT_BUFSIZE  32768 /**< Default file write buffer size in bytes (32 KiB). */
/** @} */

/**
 * @enum dg_log_level
 * @brief Log entry severity level (maps directly to @c TLoggerState).
 */
typedef enum dg_log_level {
    DG_LOG_INFO    = 0, /**< Informational message (@c 'I'). */
    DG_LOG_VERBOSE = 1, /**< Verbose diagnostic message (@c 'V'). */
    DG_LOG_DEBUG   = 2, /**< Debug trace message (@c 'D'). */
    DG_LOG_WARNING = 3, /**< Warning condition (@c 'W'). */
    DG_LOG_ERROR   = 4  /**< Error condition (@c 'E'). */
} dg_log_level;

/**
 * @struct dg_logger
 * @brief Opaque buffered, thread-safe logger instance descriptor.
 *
 * Pass @c NULL to any @c dg_log_* routine to operate on the built-in global
 * singleton logger (mirroring Delphi's static @c TLogger class).
 */
typedef struct dg_logger dg_logger;

/**
 * @brief Optional user-defined log sink callback (maps to @c TLogFunction).
 *
 * When installed via dg_log_set_callback(), replaces console output while
 * file logging continues independently when enabled.
 *
 * @param msg      Formatted message body (without timestamp/level prefix).
 * @param level    Severity level of the log entry.
 * @param user_ctx Opaque caller context pointer set via dg_log_set_user_ctx().
 */
typedef void (*dg_log_fn)(const char *msg, dg_log_level level, void *user_ctx);

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle & Global Singleton Management
 * ========================================================================= */

/**
 * @brief Allocate and initialize a new independent logger instance.
 *
 * Starts with all enable flags set to @c 0 (disabled), no open file, no
 * callback, an integrated ::dg_mutex, and a @ref DG_LOG_DEFAULT_BUFSIZE
 * (32 KiB) write buffer.
 *
 * @return Newly allocated ::dg_logger handle, or @c NULL on out-of-memory.
 */
dg_logger EXPORT *dg_log_create(void);

/**
 * @brief Flush, close any open log file, and destroy a logger instance.
 *
 * Passing @c NULL tears down the built-in global singleton logger (equivalent
 * to dg_log_global_shutdown()).
 *
 * @param log Logger handle returned by dg_log_create(), or @c NULL.
 */
void EXPORT dg_log_destroy(dg_logger *log);

/**
 * @brief Return the built-in global singleton logger, lazy-initializing on first use.
 *
 * @return Pointer to the global ::dg_logger singleton, or @c NULL on OOM.
 */
dg_logger EXPORT *dg_log_default(void);

/**
 * @brief Flush, close, and release the built-in global singleton logger.
 *
 * Safe to call even if the global logger was never initialized. Automatically
 * invoked by dglib_shutdown().
 */
void EXPORT dg_log_global_shutdown(void);

/* =========================================================================
 * Buffered Log File Management (32 KiB Stream Buffer)
 * ========================================================================= */

/**
 * @brief Open or create the output log file using a narrow path string.
 *
 * Requires file logging to be enabled first via
 * dg_log_set_to_file(@p log, 1, @p append) (matching @c TLogger.CreateLogFile);
 * returns ::DG_LOG_ERR_DISABLED otherwise. Closes any previously open log file
 * before opening @p filename.
 *
 * Append behavior:
 *  - When @p append_existing < @c 0, uses the append mode configured via
 *    dg_log_set_to_file().
 *  - When @p append_existing > @c 0 or the logger's append mode is non-zero,
 *    opens an existing file and seeks to EOF (auto-creating it if absent).
 *  - When both @p append_existing == @c 0 and the logger's append mode is @c 0,
 *    creates/truncates a brand-new log file every time.
 *
 * @param log             Logger handle, or @c NULL for the global logger.
 * @param filename        NUL-terminated file path.
 * @param append_existing @c 1 to append, @c 0 to use truncate unless enabled
 *                        via dg_log_set_to_file(), or @c -1 to inherit the
 *                        logger's configured append mode.
 * @return ::DG_LOG_OK on success, or a negative @c DG_LOG_ERR_* code on failure.
 */
int EXPORT dg_log_create_file(dg_logger *log, const char *filename, int append_existing);

/**
 * @brief Open or create the output log file using a wide (@c wchar_t) path string.
 *
 * Uses native @c CreateFileW on Windows and converts to narrow path on POSIX.
 * Requires file logging to be enabled via dg_log_set_to_file(@p log, 1, @p append).
 * Follows the same append/create-new rules as dg_log_create_file().
 *
 * @param log             Logger handle, or @c NULL for the global logger.
 * @param filename        NUL-terminated wide file path.
 * @param append_existing @c 1 to append, @c 0 to use truncate unless enabled
 *                        via dg_log_set_to_file(), or @c -1 to inherit the
 *                        logger's configured append mode.
 * @return ::DG_LOG_OK on success, or a negative @c DG_LOG_ERR_* code on failure.
 */
int EXPORT dg_log_create_file_w(dg_logger *log, const wchar_t *filename, int append_existing);

/**
 * @brief Flush any buffered log bytes to the underlying OS file handle.
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @return ::DG_LOG_OK on success, or ::DG_LOG_ERR_IO on write failure.
 */
int EXPORT dg_log_flush(dg_logger *log);

/**
 * @brief Flush buffered bytes and close the active log file (maps to @c TLogger.Finish).
 *
 * Safe to call when no file is open. Does not destroy the logger itself.
 *
 * @param log Logger handle, or @c NULL for the global logger.
 */
void EXPORT dg_log_finish(dg_logger *log);

/* =========================================================================
 * Synchronization (Mutex / Critical Section)
 * ========================================================================= */

/**
 * @brief Acquire the logger's internal mutual exclusion lock (maps to @c TLogger.Lock).
 *
 * @param log Logger handle, or @c NULL for the global logger.
 */
void EXPORT dg_log_lock(dg_logger *log);

/**
 * @brief Release the logger's internal mutual exclusion lock (maps to @c TLogger.Unlock).
 *
 * @param log Logger handle, or @c NULL for the global logger.
 */
void EXPORT dg_log_unlock(dg_logger *log);

/* =========================================================================
 * Configuration Properties (Getters & Setters)
 * ========================================================================= */

/** @brief Enable (@c 1) or disable (@c 0) all logging output. */
void EXPORT dg_log_set_enabled(dg_logger *log, int enabled);
/** @brief Query whether logging is currently enabled (@c 1) or disabled (@c 0). */
int  EXPORT dg_log_get_enabled(const dg_logger *log);

/** @brief Enable (@c 1) or disable (@c 0) @c DG_LOG_VERBOSE messages. */
void EXPORT dg_log_set_verbose(dg_logger *log, int enabled);
/** @brief Query whether verbose logging is enabled (@c 1 or @c 0). */
int  EXPORT dg_log_get_verbose(const dg_logger *log);

/** @brief Enable (@c 1) or disable (@c 0) @c DG_LOG_DEBUG messages. */
void EXPORT dg_log_set_debug(dg_logger *log, int enabled);
/** @brief Query whether debug logging is enabled (@c 1 or @c 0). */
int  EXPORT dg_log_get_debug(const dg_logger *log);

/** @brief Enable (@c 1) or disable (@c 0) @c DG_LOG_WARNING messages. */
void EXPORT dg_log_set_warning(dg_logger *log, int enabled);
/** @brief Query whether warning logging is enabled (@c 1 or @c 0). */
int  EXPORT dg_log_get_warning(const dg_logger *log);

/** @brief Enable (@c 1) or disable (@c 0) console echoing (when no callback is set). */
void EXPORT dg_log_set_to_console(dg_logger *log, int enabled);
/** @brief Query whether console logging is enabled (@c 1 or @c 0). */
int  EXPORT dg_log_get_to_console(const dg_logger *log);

/**
 * @brief Enable (@c 1) or disable (@c 0) buffered file output and configure
 *        append vs. create-new mode.
 *
 * @param log     Logger handle, or @c NULL for the global logger.
 * @param enabled Non-zero to enable buffered file output; @c 0 to disable.
 * @param append  Non-zero to append to an existing log file (auto-creating it
 *                if it does not exist); @c 0 to create a new (truncated) log
 *                file every time dg_log_create_file() / dg_log_create_file_w()
 *                is called.
 */
void EXPORT dg_log_set_to_file(dg_logger *log, int enabled, int append);
/** @brief Query whether file logging is enabled (@c 1 or @c 0). */
int  EXPORT dg_log_get_to_file(const dg_logger *log);
/** @brief Query whether file append mode is enabled (@c 1) or create-new/truncate (@c 0). */
int  EXPORT dg_log_get_file_append(const dg_logger *log);

/** @brief Install or clear (@c NULL) the user-defined log callback (::dg_log_fn). */
void      EXPORT dg_log_set_callback(dg_logger *log, dg_log_fn fn);
/** @brief Retrieve the currently installed log callback, or @c NULL. */
dg_log_fn EXPORT dg_log_get_callback(const dg_logger *log);

/** @brief Set the opaque caller context pointer passed to ::dg_log_fn. */
void EXPORT  dg_log_set_user_ctx(dg_logger *log, void *user_ctx);
/** @brief Retrieve the opaque caller context pointer stored in @p log. */
void EXPORT *dg_log_get_user_ctx(const dg_logger *log);

/* =========================================================================
 * OS System Error Helper
 * ========================================================================= */

/**
 * @brief Format a platform OS error code into @p buf (Win32 @c FormatMessageA / POSIX @c strerror).
 *
 * Strips trailing CR/LF characters and guarantees NUL termination when @p buf_size > 0.
 *
 * @param sys_err  OS error code (e.g. Win32 @c GetLastError() or POSIX @c errno).
 * @param buf      Destination character buffer.
 * @param buf_size Total capacity of @p buf in bytes (including NUL).
 * @return Number of characters written (excluding NUL), or @c 0 on invalid buffer.
 */
size_t EXPORT dg_log_syserror_msg(unsigned long sys_err, char *buf, size_t buf_size);

/* =========================================================================
 * Core Logging Routines (Caller-Managed Locking / Single-Threaded Fast Path)
 * ========================================================================= */

/**
 * @brief Emit a pre-formatted log message at severity @p level (maps to @c TLogger.Log).
 *
 * Formats @c "YYYY-MM-DD HH.MM.SS: X - <msg>\\r\\n" (where @c X is I/V/D/W/E).
 * Invokes the installed callback (passing @p msg, @p level, and @c user_ctx)
 * or echoes to @c stdout when console output is enabled, and writes to the
 * 32 KiB file buffer when file logging is active.
 *
 * @param log   Logger handle, or @c NULL for the global logger.
 * @param level Severity level (@c DG_LOG_INFO .. @c DG_LOG_ERROR).
 * @param msg   NUL-terminated message text (NULL treated as @c "").
 */
void EXPORT dg_log_write(dg_logger *log, dg_log_level level, const char *msg);

/**
 * @brief Emit a formatted @c DG_LOG_INFO message (maps to @c TLogger.Log(str, args)).
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @param fmt Printf-style ANSI C89 format string.
 * @param ... Format arguments.
 */
void EXPORT dg_log_info(dg_logger *log, const char *fmt, ...);

/**
 * @brief Emit a formatted @c DG_LOG_VERBOSE message if verbose logging is enabled.
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @param fmt Printf-style ANSI C89 format string.
 * @param ... Format arguments.
 */
void EXPORT dg_log_verbose(dg_logger *log, const char *fmt, ...);

/**
 * @brief Emit a formatted @c DG_LOG_DEBUG message if debug logging is enabled.
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @param fmt Printf-style ANSI C89 format string.
 * @param ... Format arguments.
 */
void EXPORT dg_log_debug(dg_logger *log, const char *fmt, ...);

/**
 * @brief Emit a formatted @c DG_LOG_WARNING message if warning logging is enabled.
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @param fmt Printf-style ANSI C89 format string.
 * @param ... Format arguments.
 */
void EXPORT dg_log_warning(dg_logger *log, const char *fmt, ...);

/**
 * @brief Emit a formatted @c DG_LOG_ERROR message with optional OS error text
 *        (maps to @c TLogger.LogError).
 *
 * When @p sys_err != 0, appends @c " (<sys_err>): <OS error description>" to
 * the formatted message before logging. Automatically flushes the file buffer.
 *
 * @param log     Logger handle, or @c NULL for the global logger.
 * @param sys_err Platform OS error code (pass @c 0 to omit OS error text).
 * @param fmt     Printf-style ANSI C89 format string.
 * @param ...     Format arguments.
 */
void EXPORT dg_log_error(dg_logger *log, unsigned long sys_err, const char *fmt, ...);

/**
 * @brief Non-variadic error helper accepting a pre-formatted message and optional OS error code.
 *
 * Convenient for FFI callers (e.g. Delphi/Free Pascal) formatting strings on the host side.
 *
 * @param log     Logger handle, or @c NULL for the global logger.
 * @param sys_err Platform OS error code (pass @c 0 to omit OS error text).
 * @param msg     Pre-formatted message string.
 */
void EXPORT dg_log_error_str(dg_logger *log, unsigned long sys_err, const char *msg);

/* =========================================================================
 * Thread-Safe Logging Routines (Internally Guarded by dg_log_lock / unlock)
 * ========================================================================= */

/**
 * @brief Thread-safe counterpart to dg_log_write() (maps to @c TLogger.SafeLog).
 *
 * @param log   Logger handle, or @c NULL for the global logger.
 * @param level Severity level.
 * @param msg   NUL-terminated message text.
 */
void EXPORT dg_log_safe_write(dg_logger *log, dg_log_level level, const char *msg);

/**
 * @brief Thread-safe counterpart to dg_log_info().
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @param fmt Printf-style ANSI C89 format string.
 * @param ... Format arguments.
 */
void EXPORT dg_log_safe_info(dg_logger *log, const char *fmt, ...);

/**
 * @brief Thread-safe counterpart to dg_log_verbose().
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @param fmt Printf-style ANSI C89 format string.
 * @param ... Format arguments.
 */
void EXPORT dg_log_safe_verbose(dg_logger *log, const char *fmt, ...);

/**
 * @brief Thread-safe counterpart to dg_log_debug() (maps to @c TLogger.SafeLogDebug).
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @param fmt Printf-style ANSI C89 format string.
 * @param ... Format arguments.
 */
void EXPORT dg_log_safe_debug(dg_logger *log, const char *fmt, ...);

/**
 * @brief Thread-safe counterpart to dg_log_warning() (maps to @c TLogger.SafeLogWarning).
 *
 * @param log Logger handle, or @c NULL for the global logger.
 * @param fmt Printf-style ANSI C89 format string.
 * @param ... Format arguments.
 */
void EXPORT dg_log_safe_warning(dg_logger *log, const char *fmt, ...);

/**
 * @brief Thread-safe counterpart to dg_log_error() (maps to @c TLogger.SafeLogError).
 *
 * @param log     Logger handle, or @c NULL for the global logger.
 * @param sys_err Platform OS error code (pass @c 0 to omit OS error text).
 * @param fmt     Printf-style ANSI C89 format string.
 * @param ...     Format arguments.
 */
void EXPORT dg_log_safe_error(dg_logger *log, unsigned long sys_err, const char *fmt, ...);

/**
 * @brief Thread-safe non-variadic counterpart to dg_log_error_str().
 *
 * @param log     Logger handle, or @c NULL for the global logger.
 * @param sys_err Platform OS error code (pass @c 0 to omit OS error text).
 * @param msg     Pre-formatted message string.
 */
void EXPORT dg_log_safe_error_str(dg_logger *log, unsigned long sys_err, const char *msg);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dglog.c
 * Beginner tutorial & benchmark for the thread-safe 32 KiB buffered
 */
#endif /* DGLOG_H */
