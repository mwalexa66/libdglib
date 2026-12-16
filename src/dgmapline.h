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
 * @file dgmapline.h
 * @brief Cross-platform (POSIX Linux/macOS/BSD & Win32/Win64) memory-mapped
 *        high-speed line reader with pooled @c sbuf and Unicode @c wchar_t APIs.
 *
 * Transparently wraps @c mmap() on POSIX platforms (Linux, macOS, BSD) and
 * @c CreateFileMapping() / @c MapViewOfFile() on Windows behind an opaque
 * ::dg_mapfile handle so callers never need to include @c <windows.h> or
 * @c <sys/mman.h>.
 *
 * Line boundaries are scanned directly in virtual memory with @c memchr()
 * and transferred in a single @c memcpy(), delivering multi-GB/s throughput
 * even on multi-gigabyte files.
 *
 * Core line-reading routines:
 *  - dg_mapline()         — POSIX @c getline-style line reader into @c char*.
 *  - dg_mapline_w()       — Win32-friendly UTF-8 -> @c wchar_t Unicode reader.
 *  - dg_mapline_to_sbuf() — Slab-pooled ::sbuf line reader (zero per-line heap
 *                           allocations for lines < @c SBUF_POOL_BUF_SIZE).
 */

#ifndef DGMAPLINE_H
#define DGMAPLINE_H

#include "libdglib.h"
#include "sbuf.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @struct dg_mapfile
 * @brief Opaque handle representing a read-only memory-mapped file or view.
 *
 * Created with dg_mapfile_open(), dg_mapfile_open_w(), or
 * dg_mapfile_from_mem(), and released with dg_mapfile_close().
 */
typedef struct dg_mapfile dg_mapfile;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Memory-mapped file lifecycle & inspection
 * ========================================================================= */

/**
 * @brief Open and memory-map a file read-only using a narrow path string.
 *
 * Uses @c CreateFileA / @c CreateFileMapping / @c MapViewOfFile on Windows
 * and @c open / @c fstat / @c mmap on POSIX (Linux, macOS, BSD). Empty
 * (0-byte) files are handled safely without failing OS map calls.
 *
 * @param path NUL-terminated file system path.
 * @return Handle to the mapped file, or @c NULL on error (see @c errno).
 */
dg_mapfile EXPORT *dg_mapfile_open(const char *path);

/**
 * @brief Open and memory-map a file read-only using a wide (@c wchar_t) path.
 *
 * Uses native @c CreateFileW on Windows with automatic `\\?\` and `\\?\UNC\`
 * extended-length path promotion (supporting full Unicode, UNC, and paths up
 * to 32,767 @c wchar_t characters) and encodes @p path to UTF-8 for @c open()
 * on POSIX platforms.
 *
 * @param path NUL-terminated wide file system path.
 * @return Handle to the mapped file, or @c NULL on error.
 */
dg_mapfile EXPORT *dg_mapfile_open_w(const wchar_t *path);

/**
 * @brief Wrap an existing caller-owned memory buffer as a read-only ::dg_mapfile.
 *
 * Performs zero copies and opens no OS file descriptors. The caller must keep
 * @p buf alive until dg_mapfile_close() is called.
 *
 * @param buf Pointer to read-only byte buffer (may be @c NULL when @p len == 0).
 * @param len Length of @p buf in bytes.
 * @return Handle wrapping @p buf, or @c NULL on invalid arguments or OOM.
 */
dg_mapfile EXPORT *dg_mapfile_from_mem(const void *buf, size_t len);

/**
 * @brief Unmap the view, close underlying OS handles, and free @p mf.
 *
 * Passing @c NULL is a safe no-op.
 *
 * @param mf Handle returned by dg_mapfile_open(), dg_mapfile_open_w(), or
 *           dg_mapfile_from_mem().
 */
void EXPORT dg_mapfile_close(dg_mapfile *mf);

/**
 * @brief Reset the read cursor of @p mf back to byte offset 0.
 *
 * @param mf Mapped file handle (no-op if @c NULL).
 */
void EXPORT dg_mapfile_rewind(dg_mapfile *mf);

/**
 * @brief Return the total size of the mapped file or buffer in bytes.
 *
 * @param mf Mapped file handle.
 * @return Total size in bytes, or @c 0 if @p mf is @c NULL.
 */
size_t EXPORT dg_mapfile_size(const dg_mapfile *mf);

/**
 * @brief Return the current read cursor position in bytes.
 *
 * @param mf Mapped file handle.
 * @return Current byte offset, or @c 0 if @p mf is @c NULL.
 */
size_t EXPORT dg_mapfile_tell(const dg_mapfile *mf);

/**
 * @brief Check whether the read cursor has reached the end of the mapped view.
 *
 * @param mf Mapped file handle.
 * @return @c 1 if at EOF or @p mf is @c NULL, @c 0 otherwise.
 */
int EXPORT dg_mapfile_eof(const dg_mapfile *mf);

/**
 * @brief Return a zero-copy read-only pointer and length for the next line.
 *
 * Points directly into the mapped view (NOT NUL-terminated). Includes the
 * trailing @c '\\n' if present. Useful when maximum zero-copy speed is desired.
 *
 * @param mf      Mapped file handle.
 * @param out_len Receives the byte length of the returned line slice (must not be NULL).
 * @return Pointer to the first byte of the line inside the mapped view, or
 *         @c NULL at EOF or on invalid arguments.
 */
const char EXPORT *dg_mapfile_next_slice(dg_mapfile *mf, size_t *out_len);

/* =========================================================================
 * Core memory-mapped line readers (matching dggetline API)
 * ========================================================================= */

/**
 * @brief Read the next line (up to and including @c '\\n') from @p mf into a
 *        dynamically resized NUL-terminated buffer, or query required size.
 *
 * Mirrors @c dg_getline() semantics using @c memchr() + single @c memcpy()
 * directly from the memory-mapped view. Preserves embedded NUL bytes.
 *
 * **Two-call Win32-style size-probe mode:**
 * Pass @p lineptr == @c NULL (with non-NULL @p n), OR pass a non-NULL
 * @p *lineptr with @p *n == @c 0, to query the exact buffer size needed for
 * the next line without advancing @p mf's read cursor:
 *  - Returns @c -1 and sets @p *n to @c line_len + @c 1 (bytes including
 *    the trailing @c '\\0'), or sets @p *n to @c 0 at EOF.
 *  - The caller may then allocate @p *n bytes (or use a stack buffer if it
 *    fits) and call dg_mapline() again with @p &buf and @p &n.
 *
 * **POSIX auto-allocation mode:**
 * Passing @p lineptr != @c NULL with @p *lineptr == @c NULL and @p *n == @c 0
 * allocates and grows @p *lineptr automatically as in POSIX @c getline().
 * Release library-allocated buffers with dg_mapline_free().
 *
 * @param lineptr Address of pointer to output buffer, or @c NULL for size probe.
 * @param n       Address of buffer capacity in bytes (must not be @c NULL);
 *                receives required byte count (including NUL) in size-probe mode.
 * @param mf      Mapped file handle (must not be @c NULL).
 * @return Number of bytes read (excluding trailing NUL), or @c -1 at EOF,
 *         on error, or in size-probe mode (inspect @p *n > 0 vs @p *n == 0).
 */
ssize_t EXPORT dg_mapline(char **lineptr, size_t *n, dg_mapfile *mf);

/**
 * @brief Read the next line from @p mf directly into a slab-pooled ::sbuf.
 *
 * Clears @p out, locates the line boundary with a single @c memchr(), ensures
 * capacity once via sbuf_reserve() (staying inside @c SBUF_POOL_BUF_SIZE with
 * zero heap allocations for lines < 256 bytes), and copies with one @c memcpy().
 * Embedded NUL bytes are preserved; @c out->len equals the return value.
 *
 * @param out Initialized target ::sbuf (must not be @c NULL).
 * @param mf  Mapped file handle (must not be @c NULL).
 * @return Number of bytes read (equals @c out->len), or @c -1 at EOF or error.
 */
ssize_t EXPORT dg_mapline_to_sbuf(sbuf *out, dg_mapfile *mf);

/**
 * @brief Read the next UTF-8 line from @p mf and decode it into a @c wchar_t buffer,
 *        or query the exact required @c wchar_t count.
 *
 * Win32-friendly Unicode line reader requiring no @c <wchar.h> or locale setup.
 * Fast-paths ASCII bytes, encodes supplementary Unicode scalars as UTF-16
 * surrogate pairs on Windows (@c sizeof(wchar_t)==2) or UTF-32 on Unix/Linux
 * (@c sizeof(wchar_t)==4), and substitutes @c U+FFFD for malformed UTF-8
 * sequences without losing line boundaries.
 *
 * **Two-call Win32-style size-probe mode:**
 * Pass @p lineptr == @c NULL (with non-NULL @p n), OR pass a non-NULL
 * @p *lineptr with @p *n == @c 0, to compute the exact number of @c wchar_t
 * units needed (including trailing @c L'\\0', accounting for UTF-16 surrogate
 * pairs on Windows) without advancing @p mf's cursor:
 *  - Returns @c -1 and sets @p *n to the exact required @c wchar_t unit count
 *    (allocate @c (*n) * @c sizeof(wchar_t) bytes), or sets @p *n to @c 0 at EOF.
 *
 * **POSIX auto-allocation mode:**
 * Passing @p lineptr != @c NULL with @p *lineptr == @c NULL and @p *n == @c 0
 * allocates and grows @p *lineptr automatically. Release library-allocated
 * buffers with dg_mapline_free().
 *
 * @param lineptr Address of pointer to wide output buffer, or @c NULL for size probe.
 * @param n       Address of capacity in @c wchar_t units (must not be @c NULL);
 *                receives exact required unit count (including NUL) in probe mode.
 * @param mf      Mapped file handle (must not be @c NULL).
 * @return Number of @c wchar_t units written (excluding trailing @c L'\\0'),
 *         or @c -1 at EOF, on error, or in size-probe mode.
 */
ssize_t EXPORT dg_mapline_w(wchar_t **lineptr, size_t *n, dg_mapfile *mf);

/**
 * @brief Release a buffer allocated by dg_mapline() or dg_mapline_w().
 *
 * Safe across Windows DLL CRT boundaries; passing @c NULL is a no-op.
 *
 * @param ptr Pointer previously allocated by this module.
 */
void EXPORT dg_mapline_free(void *ptr);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_dgmapline.c
 * High-speed Win32/POSIX memory-mapped line reader tutorial & benchmark.
 */

#endif /* DGMAPLINE_H */
