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
 * @file dgpath.h
 * @brief Portable strict ANSI C89 Delphi @c TPath-style path manipulation,
 *        user-directory discovery, and filesystem query toolkit (narrow & wide).
 *
 * Design principles:
 *  - **Explicit path separator**: path-manipulation routines accept an
 *    explicit @c char @p sep (or @c wchar_t @p sep) parameter rather than
 *    silently guessing between @c '/' and @c '\\'. Pass ::DG_PATH_SEP /
 *    ::DG_PATH_SEP_W (or @c 0 to default to the host separator) when native
 *    behavior is desired.
 *  - **Plain @c malloc() / @c free() ownership**: every heap-allocated string
 *    returned by this module is allocated with standard @c malloc() and MUST
 *    be released with standard @c free() (never @c LocalFree / @c CoTaskMemFree).
 *  - **Zero extra link dependencies**: Win32 Known Folders are resolved
 *    dynamically from @c shell32.dll / @c ole32.dll with environment fallbacks,
 *    requiring no extra @c -lshell32 / @c -lole32 linker flags.
 *  - **Full narrow (@c char) and wide (@c wchar_t, @c _w) APIs** with no
 *    @c <wchar.h> or @c <windows.h> exposure in this header.
 *  - **Win32 UNC & extended-length path support (up to 32,767 @c wchar_t)**:
 *    on Windows, all wide filesystem functions automatically promote drive
 *    paths (@c "C:\\...") to @c "\\\\?\\C:\\..." and UNC paths
 *    (@c "\\\\server\\share\\...") to @c "\\\\?\\UNC\\server\\share\\..."
 *    when calling Win32 @c *W APIs, lifting the legacy 260-char @c MAX_PATH
 *    ceiling up to ::DG_PATH_MAX_W (32,767 wide characters). POSIX has no
 *    equivalent extended-length prefix and natively accepts dynamic paths.
 */

#ifndef DGPATH_H
#define DGPATH_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dgpath_constants Default Host Path Separators & User Folder IDs
 * @{
 */
#if defined(_WIN32) || defined(_WIN64)
#  define DG_PATH_SEP   '\\'    /**< Native host path separator (narrow). */
#  define DG_PATH_SEP_W L'\\'   /**< Native host path separator (wide). */
#else
#  define DG_PATH_SEP   '/'     /**< Native host path separator (narrow). */
#  define DG_PATH_SEP_W L'/'    /**< Native host path separator (wide). */
#endif

/**
 * @brief Maximum extended-length wide path length in @c wchar_t units on Win32.
 *
 * Windows `\\?\` and `\\?\UNC\` namespaces support up to 32,767 UTF-16
 * @c wchar_t units (~65,534 bytes). POSIX does not use a prefix mechanism.
 */
#define DG_PATH_MAX_W 32767

/**
 * @brief Sentinel return value indicating an invalid argument (e.g. NULL path)
 *        for caller-buffer @c dg_path_*_buf() routines.
 */
#define DG_PATH_ERR ((size_t)-1)

/** @brief Standard user / system directory identifiers for dg_path_get_user_dir(). */
typedef enum dg_path_folder {
    DG_FOLDER_HOME = 0,   /**< User home / profile directory. */
    DG_FOLDER_DOWNLOADS,  /**< User Downloads directory. */
    DG_FOLDER_DOCUMENTS,  /**< User Documents directory. */
    DG_FOLDER_PICTURES,   /**< User Pictures directory. */
    DG_FOLDER_DESKTOP,    /**< User Desktop directory. */
    DG_FOLDER_MUSIC,      /**< User Music directory. */
    DG_FOLDER_VIDEOS,     /**< User Videos / Movies directory. */
    DG_FOLDER_CONFIG,     /**< User application config directory (AppData/Roaming or XDG_CONFIG_HOME). */
    DG_FOLDER_CACHE,      /**< User cache directory (AppData/Local or XDG_CACHE_HOME). */
    DG_FOLDER_DATA,       /**< User app data directory (AppData/Local or XDG_DATA_HOME). */
    DG_FOLDER_TEMP        /**< System/user temporary files directory. */
} dg_path_folder;
/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Path composition, decomposition, & trailing separator helpers (Narrow)
 * All returned char* strings are allocated with malloc() — release with free().
 * ========================================================================= */

/**
 * @brief Combine two path segments using explicit separator @p sep.
 *
 * Follows Delphi @c TPath.Combine semantics:
 *  - If @p p1 is NULL or empty, returns a copy of @p p2.
 *  - If @p p2 is NULL or empty, returns a copy of @p p1.
 *  - If @p p2 is absolute (starts with @p sep or drive root like @c "C:\\"),
 *    returns a copy of @p p2.
 *  - Otherwise joins @p p1 and @p p2 with exactly one @p sep between them.
 *
 * @param p1  Base path segment.
 * @param p2  Child path segment.
 * @param sep Explicit directory separator (e.g. @c '/' or @c '\\'; @c 0 uses ::DG_PATH_SEP).
 * @return Newly @c malloc()-allocated combined path (release with @c free()), or NULL on OOM.
 */
char EXPORT *dg_path_combine(const char *p1, const char *p2, char sep);

/**
 * @brief Extract the directory portion of @p path using explicit separator @p sep.
 *
 * Strips trailing separators (preserving root paths like @c "/" or @c "C:\\").
 * Returns an empty string @c "" if @p path contains no @p sep.
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return Newly @c malloc()-allocated directory path (release with @c free()), or NULL.
 */
char EXPORT *dg_path_get_dir(const char *path, char sep);

/**
 * @brief Extract the filename (including extension) from @p path.
 *
 * Returns everything after the last @p sep (returns @c "" if @p path ends with @p sep).
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return Newly @c malloc()-allocated filename (release with @c free()), or NULL.
 */
char EXPORT *dg_path_get_filename(const char *path, char sep);

/**
 * @brief Extract the filename without its extension (stem) from @p path.
 *
 * Leading dotfiles without a secondary dot (e.g. @c ".bashrc") are preserved intact.
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return Newly @c malloc()-allocated stem (release with @c free()), or NULL.
 */
char EXPORT *dg_path_get_stem(const char *path, char sep);

/**
 * @brief Extract the file extension (including leading @c '.') from @p path.
 *
 * Ignores dots in parent directory names and leading dots on dotfiles
 * (e.g. @c "/dir.v1/readme" -> @c "", @c ".bashrc" -> @c "", @c "a.tar.gz" -> @c ".gz").
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return Newly @c malloc()-allocated extension (release with @c free()), or NULL.
 */
char EXPORT *dg_path_get_ext(const char *path, char sep);

/**
 * @brief Replace, append, or strip the file extension of @p path.
 *
 * If @p new_ext is NULL or empty, strips the existing extension. If @p new_ext
 * does not begin with @c '.', a @c '.' is prepended automatically.
 *
 * @param path    Input path.
 * @param new_ext Replacement extension (e.g. @c ".bak" or @c "bak"), or NULL to strip.
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return Newly @c malloc()-allocated path (release with @c free()), or NULL.
 */
char EXPORT *dg_path_change_ext(const char *path, const char *new_ext, char sep);

/**
 * @brief Test whether @p path ends with separator @p sep.
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return @c 1 if @p path is non-empty and ends with @p sep, @c 0 otherwise.
 */
int EXPORT dg_path_has_trailing_sep(const char *path, char sep);

/**
 * @brief Return a copy of @p path guaranteed to end with separator @p sep.
 *
 * If @p path is empty @c "", returns an empty string @c "".
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return Newly @c malloc()-allocated path (release with @c free()), or NULL.
 */
char EXPORT *dg_path_add_trailing_sep(const char *path, char sep);

/**
 * @brief Return a copy of @p path with trailing @p sep characters removed.
 *
 * Preserves filesystem roots such as @c "/" or @c "C:\\".
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return Newly @c malloc()-allocated path (release with @c free()), or NULL.
 */
char EXPORT *dg_path_remove_trailing_sep(const char *path, char sep);

/**
 * @brief Test whether @p path is rooted / absolute with respect to @p sep.
 *
 * Recognizes paths beginning with @p sep (including UNC @c "\\\\server") and
 * Windows drive roots (@c "X:\\" or @c "X:/").
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return @c 1 if absolute, @c 0 if relative or NULL.
 */
int EXPORT dg_path_is_absolute(const char *path, char sep);

/**
 * @brief Test whether @p path is a UNC path (e.g. @c "\\\\server\\share" or @c "\\\\?\\UNC\\server\\share").
 *
 * @param path Input path.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return @c 1 if @p path is a UNC or extended-length UNC path, @c 0 otherwise.
 */
int EXPORT dg_path_is_unc(const char *path, char sep);

/* =========================================================================
 * Zero-allocation caller-buffer path manipulation routines (Narrow)
 *
 * All *_buf routines write directly into caller-provided @p out without
 * calling malloc(), always NUL-terminate when @p out != NULL && @p out_cap > 0,
 * and return the full untruncated length (excluding NUL). Pass @p out = NULL
 * and @p out_cap = 0 to probe required size (allocate return_val + 1 bytes).
 * Truncation occurred iff return_val >= @p out_cap. Returns ::DG_PATH_ERR on
 * invalid NULL @p path.
 * ========================================================================= */

/**
 * @brief Combine @p p1 and @p p2 into caller-supplied buffer @p out (zero allocation).
 *
 * Mirrors dg_path_combine() without heap allocation.
 *
 * @param p1      Base path segment (NULL treated as empty).
 * @param p2      Child path segment (NULL treated as empty).
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @param out     Destination buffer (may be @c NULL with @p out_cap == 0 to probe length).
 * @param out_cap Total capacity of @p out in bytes (including NUL).
 * @return Full untruncated length in bytes (excluding NUL).
 * @sa dg_path_combine()
 */
size_t EXPORT dg_path_combine_buf(const char *p1, const char *p2, char sep,
                                  char *out, size_t out_cap);

/**
 * @brief Extract directory portion of @p path into caller buffer @p out (zero allocation).
 *
 * Safe when @p out aliases @p path (in-place modification).
 *
 * @param path    Input path (returns ::DG_PATH_ERR if @c NULL).
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @param out     Destination buffer (or @c NULL to probe length).
 * @param out_cap Total capacity of @p out in bytes (including NUL).
 * @return Full untruncated directory length, or ::DG_PATH_ERR if @p path is @c NULL.
 * @sa dg_path_get_dir()
 */
size_t EXPORT dg_path_get_dir_buf(const char *path, char sep,
                                  char *out, size_t out_cap);

/**
 * @brief Extract filename (with extension) from @p path into caller buffer @p out (zero allocation).
 *
 * Safe when @p out aliases @p path.
 *
 * @param path    Input path (returns ::DG_PATH_ERR if @c NULL).
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @param out     Destination buffer (or @c NULL to probe length).
 * @param out_cap Total capacity of @p out in bytes (including NUL).
 * @return Full untruncated filename length, or ::DG_PATH_ERR if @p path is @c NULL.
 * @sa dg_path_get_filename()
 */
size_t EXPORT dg_path_get_filename_buf(const char *path, char sep,
                                       char *out, size_t out_cap);

/**
 * @brief Extract filename without extension (stem) into caller buffer @p out (zero allocation).
 *
 * Safe when @p out aliases @p path.
 *
 * @param path    Input path (returns ::DG_PATH_ERR if @c NULL).
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @param out     Destination buffer (or @c NULL to probe length).
 * @param out_cap Total capacity of @p out in bytes (including NUL).
 * @return Full untruncated stem length, or ::DG_PATH_ERR if @p path is @c NULL.
 * @sa dg_path_get_stem()
 */
size_t EXPORT dg_path_get_stem_buf(const char *path, char sep,
                                   char *out, size_t out_cap);

/**
 * @brief Extract file extension (including leading @c '.') into caller buffer @p out (zero allocation).
 *
 * Safe when @p out aliases @p path.
 *
 * @param path    Input path (returns ::DG_PATH_ERR if @c NULL).
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @param out     Destination buffer (or @c NULL to probe length).
 * @param out_cap Total capacity of @p out in bytes (including NUL).
 * @return Full untruncated extension length, or ::DG_PATH_ERR if @p path is @c NULL.
 * @sa dg_path_get_ext()
 */
size_t EXPORT dg_path_get_ext_buf(const char *path, char sep,
                                  char *out, size_t out_cap);

/**
 * @brief Replace, append, or strip extension of @p path into caller buffer @p out (zero allocation).
 *
 * Safe when @p out aliases @p path (provided @p new_ext does not alias @p out).
 *
 * @param path    Input path (returns ::DG_PATH_ERR if @c NULL).
 * @param new_ext Replacement extension (e.g. @c ".bak" or @c "bak"), or @c NULL to strip.
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @param out     Destination buffer (or @c NULL to probe length).
 * @param out_cap Total capacity of @p out in bytes (including NUL).
 * @return Full untruncated result length, or ::DG_PATH_ERR if @p path is @c NULL.
 * @sa dg_path_change_ext()
 */
size_t EXPORT dg_path_change_ext_buf(const char *path, const char *new_ext, char sep,
                                     char *out, size_t out_cap);

/**
 * @brief Copy @p path into @p out ensuring a trailing separator @p sep (zero allocation).
 *
 * Safe when @p out aliases @p path.
 *
 * @param path    Input path (returns ::DG_PATH_ERR if @c NULL).
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @param out     Destination buffer (or @c NULL to probe length).
 * @param out_cap Total capacity of @p out in bytes (including NUL).
 * @return Full untruncated result length, or ::DG_PATH_ERR if @p path is @c NULL.
 * @sa dg_path_add_trailing_sep()
 */
size_t EXPORT dg_path_add_trailing_sep_buf(const char *path, char sep,
                                           char *out, size_t out_cap);

/**
 * @brief Copy @p path into @p out removing trailing @p sep beyond root (zero allocation).
 *
 * Safe when @p out aliases @p path.
 *
 * @param path    Input path (returns ::DG_PATH_ERR if @c NULL).
 * @param sep     Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @param out     Destination buffer (or @c NULL to probe length).
 * @param out_cap Total capacity of @p out in bytes (including NUL).
 * @return Full untruncated result length, or ::DG_PATH_ERR if @p path is @c NULL.
 * @sa dg_path_remove_trailing_sep()
 */
size_t EXPORT dg_path_remove_trailing_sep_buf(const char *path, char sep,
                                              char *out, size_t out_cap);

/* =========================================================================
 * Path composition, decomposition, & trailing separator helpers (Wide _w)
 * All returned wchar_t* strings are allocated with malloc() — release with free().
 * ========================================================================= */

/** @brief Wide (@c wchar_t) counterpart to dg_path_combine(). Release with @c free(). */
wchar_t EXPORT *dg_path_combine_w(const wchar_t *p1, const wchar_t *p2, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_get_dir(). Release with @c free(). */
wchar_t EXPORT *dg_path_get_dir_w(const wchar_t *path, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_get_filename(). Release with @c free(). */
wchar_t EXPORT *dg_path_get_filename_w(const wchar_t *path, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_get_stem(). Release with @c free(). */
wchar_t EXPORT *dg_path_get_stem_w(const wchar_t *path, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_get_ext(). Release with @c free(). */
wchar_t EXPORT *dg_path_get_ext_w(const wchar_t *path, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_change_ext(). Release with @c free(). */
wchar_t EXPORT *dg_path_change_ext_w(const wchar_t *path, const wchar_t *new_ext, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_has_trailing_sep(). */
int EXPORT dg_path_has_trailing_sep_w(const wchar_t *path, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_add_trailing_sep(). Release with @c free(). */
wchar_t EXPORT *dg_path_add_trailing_sep_w(const wchar_t *path, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_remove_trailing_sep(). Release with @c free(). */
wchar_t EXPORT *dg_path_remove_trailing_sep_w(const wchar_t *path, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_is_absolute(). */
int EXPORT dg_path_is_absolute_w(const wchar_t *path, wchar_t sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_is_unc(). */
int EXPORT dg_path_is_unc_w(const wchar_t *path, wchar_t sep);

/**
 * @brief Convert a wide path to Win32 extended-length form (`\\?\` or `\\?\UNC\`)
 *        supporting up to 32,767 @c wchar_t characters (~65 KB).
 *
 * On Windows:
 *  - Paths already prefixed with `\\?\` or `\\.\` are duplicated as-is.
 *  - UNC paths (`\\server\share\...`) are canonicalized and prefixed as
 *    `\\?\UNC\server\share\...`.
 *  - Absolute drive paths (`C:\...`) are canonicalized (resolving `.` / `..`
 *    and normalizing `'/'` to `'\\'`) and prefixed as `\\?\C:\...`.
 *  - Relative paths are resolved against the current working directory first,
 *    then canonicalized and prefixed so even long relative paths exceed @c MAX_PATH.
 *
 * On POSIX (Linux/macOS/BSD): POSIX has no `\\?\` extended-length prefix
 * mechanism, so this function simply returns a @c malloc()-allocated duplicate
 * of @p path for transparent cross-platform code.
 *
 * @param path Input wide path (must not be NULL or empty).
 * @return Newly @c malloc()-allocated wide string (release with @c free()), or NULL.
 */
wchar_t EXPORT *dg_path_to_extended_w(const wchar_t *path);

/**
 * @brief Strip a Win32 extended-length prefix (`\\?\` or `\\?\UNC\`) back to standard form.
 *
 * Converts `\\?\UNC\server\share\...` to `\\server\share\...` and
 * `\\?\C:\...` to `C:\...` (leaving non-extended paths unchanged).
 * Works identically on both Windows and POSIX.
 *
 * @param path Input wide path.
 * @return Newly @c malloc()-allocated wide string (release with @c free()), or NULL.
 */
wchar_t EXPORT *dg_path_from_extended_w(const wchar_t *path);

/* =========================================================================
 * Zero-allocation caller-buffer path manipulation routines (Wide _w)
 * ========================================================================= */

/** @brief Wide (@c wchar_t) zero-allocation counterpart to dg_path_combine_buf(). */
size_t EXPORT dg_path_combine_buf_w(const wchar_t *p1, const wchar_t *p2, wchar_t sep,
                                    wchar_t *out, size_t out_units);

/** @brief Wide (@c wchar_t) zero-allocation counterpart to dg_path_get_dir_buf(). */
size_t EXPORT dg_path_get_dir_buf_w(const wchar_t *path, wchar_t sep,
                                    wchar_t *out, size_t out_units);

/** @brief Wide (@c wchar_t) zero-allocation counterpart to dg_path_get_filename_buf(). */
size_t EXPORT dg_path_get_filename_buf_w(const wchar_t *path, wchar_t sep,
                                         wchar_t *out, size_t out_units);

/** @brief Wide (@c wchar_t) zero-allocation counterpart to dg_path_get_stem_buf(). */
size_t EXPORT dg_path_get_stem_buf_w(const wchar_t *path, wchar_t sep,
                                     wchar_t *out, size_t out_units);

/** @brief Wide (@c wchar_t) zero-allocation counterpart to dg_path_get_ext_buf(). */
size_t EXPORT dg_path_get_ext_buf_w(const wchar_t *path, wchar_t sep,
                                    wchar_t *out, size_t out_units);

/** @brief Wide (@c wchar_t) zero-allocation counterpart to dg_path_change_ext_buf(). */
size_t EXPORT dg_path_change_ext_buf_w(const wchar_t *path, const wchar_t *new_ext, wchar_t sep,
                                       wchar_t *out, size_t out_units);

/** @brief Wide (@c wchar_t) zero-allocation counterpart to dg_path_add_trailing_sep_buf(). */
size_t EXPORT dg_path_add_trailing_sep_buf_w(const wchar_t *path, wchar_t sep,
                                             wchar_t *out, size_t out_units);

/** @brief Wide (@c wchar_t) zero-allocation counterpart to dg_path_remove_trailing_sep_buf(). */
size_t EXPORT dg_path_remove_trailing_sep_buf_w(const wchar_t *path, wchar_t sep,
                                                wchar_t *out, size_t out_units);

/**
 * @brief Strip a Win32 extended-length prefix (`\\?\` or `\\?\UNC\`) into caller buffer @p out (zero allocation).
 *
 * Safe when @p out aliases @p path. Pass @p out == NULL and @p out_units == 0 to probe length.
 *
 * @param path      Input wide path (returns ::DG_PATH_ERR if @c NULL).
 * @param out       Destination wide buffer (or @c NULL to probe).
 * @param out_units Total capacity of @p out in @c wchar_t units (including NUL).
 * @return Full untruncated wide length (excluding NUL), or ::DG_PATH_ERR if @p path is @c NULL.
 * @sa dg_path_from_extended_w()
 */
size_t EXPORT dg_path_from_extended_buf_w(const wchar_t *path,
                                          wchar_t *out, size_t out_units);

/* =========================================================================
 * Filesystem queries & directory auto-creation (POSIX / Win32 wrapped)
 * ========================================================================= */

/**
 * @brief Test whether @p path exists on disk (file, directory, or other entry).
 * @return @c 1 if exists, @c 0 otherwise.
 */
int EXPORT dg_path_exists(const char *path);

/** @brief Wide (@c wchar_t) counterpart to dg_path_exists(). */
int EXPORT dg_path_exists_w(const wchar_t *path);

/**
 * @brief Test whether @p path exists and is a regular file (not a directory).
 * @return @c 1 if regular file exists, @c 0 otherwise.
 */
int EXPORT dg_path_file_exists(const char *path);

/** @brief Wide (@c wchar_t) counterpart to dg_path_file_exists(). */
int EXPORT dg_path_file_exists_w(const wchar_t *path);

/**
 * @brief Test whether @p path exists and is a directory.
 * @return @c 1 if directory exists, @c 0 otherwise.
 */
int EXPORT dg_path_dir_exists(const char *path);

/** @brief Wide (@c wchar_t) counterpart to dg_path_dir_exists(). */
int EXPORT dg_path_dir_exists_w(const wchar_t *path);

/**
 * @brief Create a single directory @p path (no-op returning 0 if it already exists).
 * @return @c 0 on success (or already exists as directory), @c -1 on error.
 */
int EXPORT dg_path_mkdir(const char *path);

/** @brief Wide (@c wchar_t) counterpart to dg_path_mkdir(). */
int EXPORT dg_path_mkdir_w(const wchar_t *path);

/**
 * @brief Recursively create @p path and all missing parent directories (@c mkdir -p).
 *
 * Splits components using explicit separator @p sep (pass @c 0 for ::DG_PATH_SEP).
 * Succeeds if @p path already exists as a directory.
 *
 * @param path Directory path to create.
 * @param sep  Explicit directory separator (@c 0 uses ::DG_PATH_SEP).
 * @return @c 0 on success, or @c -1 on failure.
 */
int EXPORT dg_path_mkdir_p(const char *path, char sep);

/** @brief Wide (@c wchar_t) counterpart to dg_path_mkdir_p(). */
int EXPORT dg_path_mkdir_p_w(const wchar_t *path, wchar_t sep);

/**
 * @brief Remove an empty directory @p path.
 * @return @c 0 on success, or @c -1 on error.
 */
int EXPORT dg_path_rmdir(const char *path);

/** @brief Wide (@c wchar_t) counterpart to dg_path_rmdir(). */
int EXPORT dg_path_rmdir_w(const wchar_t *path);

/**
 * @brief Recursively remove directory @p path and its entire subtree.
 *
 * Counterpart to dg_path_mkdir_p() (equivalent to Delphi @c TDirectory.Delete
 * with @c Recursive=True). Removes all nested files, symbolic links, and
 * subdirectories before removing @p path itself.
 *
 * Safety guarantees:
 *  - Refuses @c NULL, empty paths, @c ".", @c "..", and filesystem roots
 *    (@c "/", @c "C:\\", UNC share roots).
 *  - Never follows symbolic links or NTFS reparse points / junctions (unlinks
 *    the link/junction entry itself rather than descending into its target).
 *  - On Windows, promotes to extended-length @c "\\\\?\\" / @c "\\\\?\\UNC\\"
 *    paths internally so deep subtrees exceeding @c MAX_PATH are deleted cleanly.
 *
 * @param path Directory path to remove recursively.
 * @return @c 0 on success, or @c -1 if @p path does not exist, is not a
 *         directory, is a protected root, or any child removal fails.
 */
int EXPORT dg_path_rmdir_r(const char *path);

/**
 * @brief Wide (@c wchar_t) counterpart to dg_path_rmdir_r().
 *
 * Supports Win32 extended-length and UNC paths up to ::DG_PATH_MAX_W (32,767
 * @c wchar_t characters).
 *
 * @param path Wide directory path to remove recursively.
 * @return @c 0 on success, or @c -1 on error.
 */
int EXPORT dg_path_rmdir_r_w(const wchar_t *path);

/* =========================================================================
 * Delphi TPath-style User & System Directories (POSIX / Win32 wrapped)
 * All returned strings are allocated with malloc() — release with free().
 * ========================================================================= */

/**
 * @brief Retrieve a standard user or system directory path by ::dg_path_folder ID.
 *
 * Resolves Windows Known Folders (via dynamic @c SHGetKnownFolderPath lookup
 * with environment fallback), macOS standard directories, and Linux/BSD XDG
 * directories (including parsing @c user-dirs.dirs).
 *
 * @param folder One of ::dg_path_folder (e.g. ::DG_FOLDER_HOME, ::DG_FOLDER_DOWNLOADS).
 * @return Newly @c malloc()-allocated directory path (release with @c free()), or NULL.
 */
char EXPORT *dg_path_get_user_dir(dg_path_folder folder);

/** @brief Wide (@c wchar_t) counterpart to dg_path_get_user_dir(). Release with @c free(). */
wchar_t EXPORT *dg_path_get_user_dir_w(dg_path_folder folder);

/** @brief Return the current working directory. Release with @c free(). */
char EXPORT *dg_path_get_current_dir(void);

/** @brief Wide (@c wchar_t) counterpart to dg_path_get_current_dir(). Release with @c free(). */
wchar_t EXPORT *dg_path_get_current_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_HOME). Release with @c free(). */
char EXPORT *dg_path_get_home_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_HOME). Release with @c free(). */
wchar_t EXPORT *dg_path_get_home_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_DOWNLOADS). Release with @c free(). */
char EXPORT *dg_path_get_downloads_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_DOWNLOADS). Release with @c free(). */
wchar_t EXPORT *dg_path_get_downloads_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_DOCUMENTS). Release with @c free(). */
char EXPORT *dg_path_get_documents_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_DOCUMENTS). Release with @c free(). */
wchar_t EXPORT *dg_path_get_documents_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_PICTURES). Release with @c free(). */
char EXPORT *dg_path_get_pictures_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_PICTURES). Release with @c free(). */
wchar_t EXPORT *dg_path_get_pictures_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_DESKTOP). Release with @c free(). */
char EXPORT *dg_path_get_desktop_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_DESKTOP). Release with @c free(). */
wchar_t EXPORT *dg_path_get_desktop_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_MUSIC). Release with @c free(). */
char EXPORT *dg_path_get_music_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_MUSIC). Release with @c free(). */
wchar_t EXPORT *dg_path_get_music_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_VIDEOS). Release with @c free(). */
char EXPORT *dg_path_get_videos_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_VIDEOS). Release with @c free(). */
wchar_t EXPORT *dg_path_get_videos_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_CONFIG). Release with @c free(). */
char EXPORT *dg_path_get_config_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_CONFIG). Release with @c free(). */
wchar_t EXPORT *dg_path_get_config_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_CACHE). Release with @c free(). */
char EXPORT *dg_path_get_cache_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_CACHE). Release with @c free(). */
wchar_t EXPORT *dg_path_get_cache_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_DATA). Release with @c free(). */
char EXPORT *dg_path_get_data_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_DATA). Release with @c free(). */
wchar_t EXPORT *dg_path_get_data_dir_w(void);

/** @brief Shorthand for @c dg_path_get_user_dir(DG_FOLDER_TEMP). Release with @c free(). */
char EXPORT *dg_path_get_temp_dir(void);
/** @brief Wide shorthand for @c dg_path_get_user_dir_w(DG_FOLDER_TEMP). Release with @c free(). */
wchar_t EXPORT *dg_path_get_temp_dir_w(void);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_dgpath.c
 * Delphi TPath-style user directories, Win32 32K UNC paths, mkdir_p & recursive rmdir_r tutorial.
 */

#endif /* DGPATH_H */
