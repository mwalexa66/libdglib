/******************************************************************************
 * MIT License
 * Dogging God 89 Library (c) 1989-2026 Dogging God in Thailand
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
 * @file dgdirlist.h
 * @brief Cross-platform iterative directory listing & wildcard traversal
 *        toolkit (@c ls / @c find style, narrow & Unicode @c _w, strict ANSI C89).
 *
 * Design highlights:
 *  - **100% iterative traversal**: uses an explicit heap stack of pending
 *    directories instead of C call-stack recursion, eliminating stack-overflow
 *    risk even on deeply nested trees or Win32 32K extended-length paths.
 *  - **Native OS backends**: wraps @c FindFirstFileW / @c FindNextFileW (with
 *    automatic `\\?\` & `\\?\UNC\` extended-length path promotion) and
 *    @c FindFirstFileA / @c FindNextFileA on Windows, and @c opendir /
 *    @c readdir / @c lstat on POSIX (Linux, macOS, BSD).
 *  - **Callback-driven with @c user_ctx**: separate callbacks for directories
 *    (::dg_dirlist_on_directory_found), files (::dg_dirlist_on_file_found),
 *    and non-fatal directory-access errors (::dg_dirlist_on_error), supporting
 *    early stop (::DG_DIRLIST_STOP) and subtree pruning (::DG_DIRLIST_SKIP_DIR).
 *  - **Wildcard matching & @c ls-style sorting**: iterative glob matcher
 *    (`*`, `?`, `[a-z]`, `[!...]` with optional case-insensitivity) and
 *    per-directory sorting by name, size, mtime, directories-first, or reverse
 *    order powered by dg_qsort().
 *  - **Full narrow (@c char) and wide (@c wchar_t, @c _w) APIs** with zero
 *    @c <windows.h> or @c <dirent.h> exposure in this header.
 *
 * @example sample_dgdirlist.c
 */

#ifndef DGDIRLIST_H
#define DGDIRLIST_H

#include "libdglib.h"
#include <stddef.h>
#include <limits.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  include <stdint.h>
#endif

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    ifdef BUILDING_DLL
#      define EXPORT __declspec(dllexport)
#    else
#      define EXPORT
#    endif
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/**
 * @defgroup dgdirlist_types Portable 64-Bit Size & Timestamp Types
 * @{
 */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
typedef uint64_t dg_dl_u64; /**< Unsigned 64-bit byte count. */
typedef int64_t  dg_dl_i64; /**< Signed 64-bit Unix epoch seconds. */
#elif defined(_MSC_VER) && _MSC_VER >= 1300
typedef unsigned __int64 dg_dl_u64; /**< Unsigned 64-bit byte count. */
typedef signed   __int64 dg_dl_i64; /**< Signed 64-bit Unix epoch seconds. */
#elif defined(ULONG_MAX) && (ULONG_MAX > 0xFFFFFFFFUL)
typedef unsigned long dg_dl_u64; /**< Unsigned 64-bit byte count (LP64). */
typedef long          dg_dl_i64; /**< Signed 64-bit Unix epoch seconds (LP64). */
#elif defined(__GNUC__)
__extension__ typedef unsigned long long dg_dl_u64; /**< Unsigned 64-bit byte count (GCC). */
__extension__ typedef long long          dg_dl_i64; /**< Signed 64-bit Unix epoch seconds (GCC). */
#else
typedef unsigned long dg_dl_u64; /**< Fallback unsigned byte count. */
typedef long          dg_dl_i64; /**< Fallback signed timestamp. */
#endif
/** @} */

/**
 * @defgroup dgdirlist_constants Callback Return Codes & Traversal Flags
 * @{
 */
#define DG_DIRLIST_CONTINUE     0 /**< Continue directory traversal. */
#define DG_DIRLIST_STOP         1 /**< Abort entire traversal immediately and cleanly. */
#define DG_DIRLIST_SKIP_DIR     2 /**< Skip recursing into this directory (valid in on_dir). */

#define DG_DIRLIST_RECURSIVE    0x0001U /**< Recurse into subdirectories (like @c ls -R). */
#define DG_DIRLIST_SHOW_HIDDEN  0x0002U /**< Include dotfiles / Win32 hidden & system entries (like @c ls -a). */
#define DG_DIRLIST_ICASE        0x0004U /**< Case-insensitive wildcard matching and name sorting. */
#define DG_DIRLIST_FOLLOW_LINKS 0x0008U /**< Follow directory symlinks / Win32 reparse points. */
#define DG_DIRLIST_MATCH_DIRS   0x0010U /**< Apply wildcard pattern to directory callbacks too. */
#define DG_DIRLIST_DIRS_FIRST   0x0020U /**< Emit directories before files within each directory. */
#define DG_DIRLIST_SORT_NAME    0x0040U /**< Sort entries within each directory by name. */
#define DG_DIRLIST_SORT_SIZE    0x0080U /**< Sort entries within each directory by file size. */
#define DG_DIRLIST_SORT_MTIME   0x0100U /**< Sort entries within each directory by modification time. */
#define DG_DIRLIST_SORT_DESC    0x0200U /**< Reverse the active sort order (like @c ls -r). */
/** @} */

/**
 * @struct dg_dirlist_entry
 * @brief Narrow (@c char) metadata record delivered to directory/file callbacks.
 *
 * String pointers (@c name, @c full_path, @c dir_path) are borrowed views valid
 * only for the duration of the callback invocation; copy them if you need them
 * after the callback returns.
 */
typedef struct dg_dirlist_entry {
    const char  *name;        /**< Entry basename (e.g. @c "e6b.c"). */
    const char  *full_path;   /**< Full path relative/absolute to @c root_dir. */
    const char  *dir_path;    /**< Parent directory path containing this entry. */
    size_t       depth;       /**< Nesting depth (@c 0 = direct child of @c root_dir). */
    dg_dl_u64    size;        /**< File size in bytes (@c 0 for directories). */
    dg_dl_i64    mtime_sec;   /**< Last modification time (Unix epoch seconds). */
    dg_dl_i64    ctime_sec;   /**< Creation (Win32) or status-change (POSIX) time (Unix seconds). */
    dg_dl_i64    atime_sec;   /**< Last access time (Unix epoch seconds). */
    unsigned int mode;        /**< POSIX permission & file-type bits (synthesized on Win32). */
    unsigned int attrs;       /**< Raw Win32 @c FILE_ATTRIBUTE_* bitmask (@c 0 on POSIX). */
    int          is_dir;      /**< Non-zero if entry is a directory. */
    int          is_file;     /**< Non-zero if entry is a regular file. */
    int          is_symlink;  /**< Non-zero if entry is a symbolic link or Win32 reparse point. */
    int          is_hidden;   /**< Non-zero if entry is hidden (dotfile or Win32 HIDDEN/SYSTEM). */
    int          is_readonly; /**< Non-zero if entry is read-only. */
} dg_dirlist_entry;

/**
 * @struct dg_dirlist_entry_w
 * @brief Wide (@c wchar_t) metadata record delivered to Unicode (@c _w) callbacks.
 */
typedef struct dg_dirlist_entry_w {
    const wchar_t *name;        /**< Entry basename (wide string). */
    const wchar_t *full_path;   /**< Full path (wide string). */
    const wchar_t *dir_path;    /**< Parent directory path (wide string). */
    size_t         depth;       /**< Nesting depth (@c 0 = direct child of @c root_dir). */
    dg_dl_u64      size;        /**< File size in bytes (@c 0 for directories). */
    dg_dl_i64      mtime_sec;   /**< Last modification time (Unix epoch seconds). */
    dg_dl_i64      ctime_sec;   /**< Creation (Win32) or status-change (POSIX) time (Unix seconds). */
    dg_dl_i64      atime_sec;   /**< Last access time (Unix epoch seconds). */
    unsigned int   mode;        /**< POSIX permission & file-type bits (synthesized on Win32). */
    unsigned int   attrs;       /**< Raw Win32 @c FILE_ATTRIBUTE_* bitmask (@c 0 on POSIX). */
    int            is_dir;      /**< Non-zero if entry is a directory. */
    int            is_file;     /**< Non-zero if entry is a regular file. */
    int            is_symlink;  /**< Non-zero if entry is a symbolic link or Win32 reparse point. */
    int            is_hidden;   /**< Non-zero if entry is hidden. */
    int            is_readonly; /**< Non-zero if entry is read-only. */
} dg_dirlist_entry_w;

/**
 * @brief Callback invoked when a directory is discovered (narrow).
 *
 * @param entry    Read-only metadata for the discovered directory.
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return ::DG_DIRLIST_CONTINUE to keep scanning (and descend if recursive),
 *         ::DG_DIRLIST_SKIP_DIR to skip descending into this directory, or
 *         ::DG_DIRLIST_STOP to abort the entire scan immediately.
 */
typedef int (*dg_dirlist_on_directory_found)(const dg_dirlist_entry *entry, void *user_ctx);

/**
 * @brief Callback invoked when a matching file (or non-directory entry) is found (narrow).
 *
 * @param entry    Read-only metadata for the discovered file.
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return ::DG_DIRLIST_CONTINUE to keep scanning, or ::DG_DIRLIST_STOP to abort.
 */
typedef int (*dg_dirlist_on_file_found)(const dg_dirlist_entry *entry, void *user_ctx);

/**
 * @brief Optional callback invoked when a directory cannot be opened (narrow).
 *
 * @param path     Path of the unreadable directory.
 * @param err_code OS error code (@c GetLastError() on Win32, @c errno on POSIX).
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return ::DG_DIRLIST_CONTINUE to skip and continue, or ::DG_DIRLIST_STOP to abort.
 */
typedef int (*dg_dirlist_on_error)(const char *path, int err_code, void *user_ctx);

/**
 * @brief Callback invoked when a directory is discovered (Unicode @c wchar_t).
 */
typedef int (*dg_dirlist_on_directory_found_w)(const dg_dirlist_entry_w *entry, void *user_ctx);

/**
 * @brief Callback invoked when a matching file is discovered (Unicode @c wchar_t).
 */
typedef int (*dg_dirlist_on_file_found_w)(const dg_dirlist_entry_w *entry, void *user_ctx);

/**
 * @brief Optional callback invoked when a directory cannot be opened (Unicode @c wchar_t).
 */
typedef int (*dg_dirlist_on_error_w)(const wchar_t *path, int err_code, void *user_ctx);

/**
 * @struct dg_dirlist_options
 * @brief Configuration options for dg_dirlist_scan() (narrow).
 */
typedef struct dg_dirlist_options {
    unsigned int                   flags;     /**< Bitwise OR of @c DG_DIRLIST_* flags. */
    size_t                         max_depth; /**< Maximum recursion depth (@c 0 = unlimited when recursive). */
    const char                    *pattern;   /**< Optional wildcard glob (e.g. @c "*.c"), or @c NULL for all. */
    dg_dirlist_on_directory_found  on_dir;    /**< Optional callback for discovered directories. */
    dg_dirlist_on_file_found       on_file;   /**< Optional callback for discovered files. */
    dg_dirlist_on_error            on_error;  /**< Optional callback for unreadable subdirectories. */
    void                          *user_ctx;  /**< Opaque context pointer forwarded to all callbacks. */
} dg_dirlist_options;

/**
 * @struct dg_dirlist_options_w
 * @brief Configuration options for dg_dirlist_scan_w() (Unicode @c wchar_t).
 */
typedef struct dg_dirlist_options_w {
    unsigned int                     flags;     /**< Bitwise OR of @c DG_DIRLIST_* flags. */
    size_t                           max_depth; /**< Maximum recursion depth (@c 0 = unlimited when recursive). */
    const wchar_t                   *pattern;   /**< Optional wide wildcard glob (e.g. @c L"*.c"), or @c NULL. */
    dg_dirlist_on_directory_found_w  on_dir;    /**< Optional callback for discovered directories. */
    dg_dirlist_on_file_found_w       on_file;   /**< Optional callback for discovered files. */
    dg_dirlist_on_error_w            on_error;  /**< Optional callback for unreadable subdirectories. */
    void                            *user_ctx;  /**< Opaque context pointer forwarded to all callbacks. */
} dg_dirlist_options_w;

/**
 * @struct dg_dirlist_stats
 * @brief Aggregate traversal counters returned by dg_dirlist_scan() / dg_dirlist_scan_w().
 */
typedef struct dg_dirlist_stats {
    size_t    dirs_visited;  /**< Total directories opened and enumerated. */
    size_t    dirs_matched;  /**< Total directories passed to @c on_dir (matching filters). */
    size_t    files_matched; /**< Total files passed to @c on_file (matching filters). */
    dg_dl_u64 total_bytes;   /**< Sum of byte sizes across all matched files. */
    size_t    errors;        /**< Number of directory-open errors encountered. */
    int       aborted;       /**< Non-zero if a callback returned ::DG_DIRLIST_STOP. */
} dg_dirlist_stats;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Zero-initialize a ::dg_dirlist_options struct to safe defaults.
 *
 * @param opts Destination options struct (no-op if @c NULL).
 */
void EXPORT dg_dirlist_options_init(dg_dirlist_options *opts);

/**
 * @brief Zero-initialize a ::dg_dirlist_options_w struct to safe defaults.
 *
 * @param opts Destination wide options struct (no-op if @c NULL).
 */
void EXPORT dg_dirlist_options_init_w(dg_dirlist_options_w *opts);

/**
 * @brief Iteratively list and optionally recurse a directory tree (narrow).
 *
 * @param root_dir  Root directory path (must be non-NULL and non-empty).
 * @param opts      Traversal options and callbacks (may be @c NULL for defaults).
 * @param out_stats Optional output receiving aggregate traversal statistics.
 * @return @c 1 on success (including clean early stop via ::DG_DIRLIST_STOP),
 *         or @c 0 on invalid arguments, root directory open failure, or OOM.
 */
int EXPORT dg_dirlist_scan(const char *root_dir,
                           const dg_dirlist_options *opts,
                           dg_dirlist_stats *out_stats);

/**
 * @brief Iteratively list and optionally recurse a directory tree (Unicode @c wchar_t).
 *
 * On Windows, directly wraps @c FindFirstFileW / @c FindNextFileW with automatic
 * `\\?\` / `\\?\UNC\` extended-length path promotion (up to 32,767 wide chars).
 * On POSIX, transparently bridges UTF-8 to @c opendir / @c readdir / @c lstat.
 *
 * @param root_dir  Wide root directory path (must be non-NULL and non-empty).
 * @param opts      Wide traversal options and callbacks (may be @c NULL for defaults).
 * @param out_stats Optional output receiving aggregate traversal statistics.
 * @return @c 1 on success, or @c 0 on invalid arguments, root open failure, or OOM.
 */
int EXPORT dg_dirlist_scan_w(const wchar_t *root_dir,
                             const dg_dirlist_options_w *opts,
                             dg_dirlist_stats *out_stats);

/**
 * @brief Convenience one-call directory lister (narrow).
 *
 * Populates a ::dg_dirlist_options struct from the supplied parameters and
 * invokes dg_dirlist_scan().
 *
 * @param root_dir Root directory path.
 * @param pattern  Optional wildcard pattern (e.g. @c "*.h"), or @c NULL.
 * @param flags    Bitwise OR of @c DG_DIRLIST_* flags.
 * @param on_dir   Optional directory callback.
 * @param on_file  Optional file callback.
 * @param user_ctx Optional opaque context forwarded to callbacks.
 * @return @c 1 on success, or @c 0 on error.
 */
int EXPORT dg_dirlist_list(const char *root_dir,
                           const char *pattern,
                           unsigned int flags,
                           dg_dirlist_on_directory_found on_dir,
                           dg_dirlist_on_file_found on_file,
                           void *user_ctx);

/**
 * @brief Convenience one-call directory lister (Unicode @c wchar_t).
 *
 * @param root_dir Wide root directory path.
 * @param pattern  Optional wide wildcard pattern (e.g. @c L"*.h"), or @c NULL.
 * @param flags    Bitwise OR of @c DG_DIRLIST_* flags.
 * @param on_dir   Optional wide directory callback.
 * @param on_file  Optional wide file callback.
 * @param user_ctx Optional opaque context forwarded to callbacks.
 * @return @c 1 on success, or @c 0 on error.
 */
int EXPORT dg_dirlist_list_w(const wchar_t *root_dir,
                             const wchar_t *pattern,
                             unsigned int flags,
                             dg_dirlist_on_directory_found_w on_dir,
                             dg_dirlist_on_file_found_w on_file,
                             void *user_ctx);

/**
 * @brief Iterative glob wildcard matcher (narrow @c char).
 *
 * Supports `*` (any sequence), `?` (single char), `[abc]` / `[a-z]` character
 * classes, negated `[!a-z]` / `[^a-z]` classes, and `\` escaping. Non-recursive
 * linear-backtrack algorithm immune to exponential `******` backtracking.
 *
 * @param pattern Wildcard pattern (if @c NULL, matches everything).
 * @param str     Candidate string to test (returns @c 0 if @c NULL).
 * @param icase   Non-zero for ASCII case-insensitive matching.
 * @return @c 1 if @p str matches @p pattern, @c 0 otherwise.
 */
int EXPORT dg_dirlist_match(const char *pattern, const char *str, int icase);

/**
 * @brief Iterative glob wildcard matcher (Unicode @c wchar_t).
 *
 * @param pattern Wide wildcard pattern (if @c NULL, matches everything).
 * @param str     Candidate wide string to test (returns @c 0 if @c NULL).
 * @param icase   Non-zero for case-insensitive matching.
 * @return @c 1 if @p str matches @p pattern, @c 0 otherwise.
 */
int EXPORT dg_dirlist_match_w(const wchar_t *pattern, const wchar_t *str, int icase);

/**
 * @brief Format a POSIX @c mode bitmask into a 10-character @c ls -l string
 *        (e.g. @c "drwxr-xr-x", @c "-rw-r--r--", @c "lrwxrwxrwx").
 *
 * @param mode POSIX mode value from ::dg_dirlist_entry::mode.
 * @param buf  Caller-supplied buffer of at least 11 bytes (NUL-terminated).
 * @return @p buf, or @c NULL if @p buf is @c NULL.
 */
char EXPORT *dg_dirlist_format_mode(unsigned int mode, char *buf);

/**
 * @brief Format a 64-bit byte count into a human-readable @c ls -lh string
 *        (e.g. @c "512B", @c "4.2K", @c "12.8M", @c "1.5G").
 *
 * @param bytes File size in bytes.
 * @param buf   Destination buffer (must not be @c NULL).
 * @param cap   Capacity of @p buf in bytes (recommended `>= 16`).
 * @return @p buf, or @c NULL if @p buf is @c NULL or @p cap is `0`.
 */
char EXPORT *dg_dirlist_format_size(dg_dl_u64 bytes, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* DGDIRLIST_H */
