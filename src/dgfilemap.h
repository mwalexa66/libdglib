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
 * @file dgfilemap.h
 * @brief Cross-platform (POSIX Linux/macOS/BSD & Win32/Win64) memory-mapped
 *        binary and structured file reader.
 *
 * Wraps OS memory mapping (@c mmap() on POSIX, @c CreateFileMapping() /
 * @c MapViewOfFile() on Windows) behind ::dg_filemap without pulling
 * @c <windows.h> or @c <sys/mman.h> into caller translation units.
 *
 * Provides bounds-checked, alignment-safe, strict-aliasing-safe, endian-aware
 * binary readers: dg_mopen(), dg_mopen_w(), dg_mopen_mem(), dg_mclose(),
 * dg_mseek(), dg_mskip(), dg_mread(), dg_mread_exact(), dg_mview(),
 * dg_mget1(), dg_mget2(), dg_mget4(), dg_mget8(), dg_mgetfloat(),
 * dg_mgetdouble(), dg_mpeek1(), and dg_mgetcstr().
 */

#ifndef DGFILEMAP_H
#define DGFILEMAP_H

#include "libdglib.h"
#include <stddef.h>
#include <stdio.h>
#include <limits.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  include <stdint.h>
#endif

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dgfilemap_types Portable Exact-Width Binary Scalar Types (C89-safe)
 * @{
 */
typedef unsigned char  dg_u8;  /**< Unsigned 8-bit integer. */
typedef unsigned short dg_u16; /**< Unsigned 16-bit integer. */

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
typedef uint32_t dg_u32; /**< Unsigned 32-bit integer. */
typedef uint64_t dg_u64; /**< Unsigned 64-bit integer. */
typedef int64_t  dg_s64; /**< Signed 64-bit offset/integer. */
#elif defined(_MSC_VER) && _MSC_VER >= 1300
typedef unsigned __int32 dg_u32; /**< Unsigned 32-bit integer. */
typedef unsigned __int64 dg_u64; /**< Unsigned 64-bit integer. */
typedef signed   __int64 dg_s64; /**< Signed 64-bit offset/integer. */
#else
#  if UINT_MAX == 0xFFFFFFFFUL
typedef unsigned int  dg_u32; /**< Unsigned 32-bit integer. */
#  else
typedef unsigned long dg_u32; /**< Unsigned 32-bit integer. */
#  endif
#  if defined(ULONG_MAX) && (ULONG_MAX > 0xFFFFFFFFUL)
typedef unsigned long dg_u64; /**< Unsigned 64-bit integer (LP64). */
typedef long          dg_s64; /**< Signed 64-bit offset/integer (LP64). */
#  elif defined(__GNUC__)
__extension__ typedef unsigned long long dg_u64; /**< Unsigned 64-bit integer (GCC). */
__extension__ typedef long long          dg_s64; /**< Signed 64-bit offset/integer (GCC). */
#  else
typedef unsigned long dg_u64; /**< Fallback unsigned integer. */
typedef long          dg_s64; /**< Fallback signed integer. */
#  endif
#endif
/** @} */

/**
 * @defgroup dgfilemap_endian Byte-Order Modes for Multi-Byte Numeric Readers
 * @{
 */
#define DG_FM_ENDIAN_HOST 0 /**< Native host byte order (default). */
#define DG_FM_ENDIAN_LE   1 /**< Little-endian byte order (x86, ZIP, WAV, PE). */
#define DG_FM_ENDIAN_BE   2 /**< Big-endian byte order (network, PNG, Java, TIFF-MM). */
/** @} */

/**
 * @struct dg_filemap
 * @brief Memory-mapped file reader descriptor holding mapping metadata and cursor.
 *
 * Treat internal handle fields (@c raw_map, @c os_handle1, @c os_handle2,
 * @c is_mapped) as read-only; mutate position through dg_mseek(), dg_mskip(),
 * dg_mrewind(), and the read routines.
 */
typedef struct dg_filemap {
    const unsigned char *data;       /**< Base pointer to mapped bytes (NULL if 0-byte file). */
    size_t               size;       /**< Total mapped byte length. */
    size_t               pos;        /**< Current read cursor in [0, size]. */
    int                  endian;     /**< Active byte order (DG_FM_ENDIAN_*). */
    int                  is_mapped;  /**< Non-zero if backed by an OS memory mapping. */
    void                *raw_map;    /**< Mutable base address passed to munmap/UnmapViewOfFile. */
    void                *os_handle1; /**< Internal OS handle (Win32 file handle; unused on POSIX). */
    void                *os_handle2; /**< Internal OS handle (Win32 mapping handle; unused on POSIX). */
} dg_filemap;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle & opening
 * ========================================================================= */

/**
 * @brief Open and memory-map a file read-only using a narrow path string.
 *
 * Uses @c CreateFileA / @c CreateFileMapping / @c MapViewOfFile on Windows
 * and @c open / @c fstat / @c mmap on POSIX (Linux, macOS, BSD). Empty
 * (0-byte) files succeed cleanly with @c size == 0.
 *
 * @param path NUL-terminated file path.
 * @return Newly allocated ::dg_filemap handle, or @c NULL on failure (see @c errno).
 */
dg_filemap EXPORT *dg_mopen(const char *path);

/**
 * @brief Open and memory-map a file read-only using a wide (@c wchar_t) path.
 *
 * Uses native @c CreateFileW on Windows with automatic `\\?\` and `\\?\UNC\`
 * extended-length path promotion (supporting UNC paths and paths up to 32,767
 * @c wchar_t characters), and UTF-8 encodes @p path for @c open() on POSIX.
 *
 * @param path NUL-terminated wide file path.
 * @return Newly allocated ::dg_filemap handle, or @c NULL on failure.
 */
dg_filemap EXPORT *dg_mopen_w(const wchar_t *path);

/**
 * @brief Wrap an existing caller-owned memory buffer as a read-only ::dg_filemap.
 *
 * Zero-copy; opens no OS file descriptors. Caller must keep @p buf alive
 * until dg_mclose() is called.
 *
 * @param buf Pointer to byte buffer (may be @c NULL when @p len == 0).
 * @param len Size of @p buf in bytes.
 * @return Newly allocated ::dg_filemap handle, or @c NULL on error.
 */
dg_filemap EXPORT *dg_mopen_mem(const void *buf, size_t len);

/**
 * @brief Unmap the view, release OS handles, and free @p fm.
 *
 * Passing @c NULL is a safe no-op.
 *
 * @param fm Handle returned by dg_mopen(), dg_mopen_w(), or dg_mopen_mem().
 */
void EXPORT dg_mclose(dg_filemap *fm);

/* =========================================================================
 * Positioning, skipping, endianness, & status inspection
 * ========================================================================= */

/**
 * @brief Reposition the read cursor of @p fm (like @c fseeko / @c lseek).
 *
 * Supports @c SEEK_SET, @c SEEK_CUR, and @c SEEK_END. Seeking before byte 0
 * or past @c fm->size fails without modifying @c fm->pos.
 *
 * @param fm     Target mapped file handle.
 * @param offset Signed 64-bit byte offset relative to @p whence.
 * @param whence @c SEEK_SET, @c SEEK_CUR, or @c SEEK_END.
 * @return @c 0 on success, or @c -1 on invalid arguments or out-of-range seek.
 */
int EXPORT dg_mseek(dg_filemap *fm, dg_s64 offset, int whence);

/**
 * @brief Advance the read cursor forward by exactly @p bytes.
 *
 * Bounds- and overflow-checked: if @p bytes exceeds remaining unread bytes,
 * leaves @c fm->pos unchanged and returns @c -1.
 *
 * @param fm    Target mapped file handle.
 * @param bytes Number of bytes to skip.
 * @return @c 0 on success, or @c -1 if @p fm is @c NULL or insufficient bytes remain.
 */
int EXPORT dg_mskip(dg_filemap *fm, size_t bytes);

/**
 * @brief Reset the read cursor of @p fm to offset 0.
 *
 * @param fm Target mapped file handle (no-op if @c NULL).
 */
void EXPORT dg_mrewind(dg_filemap *fm);

/**
 * @brief Return the current read cursor offset in bytes.
 * @param fm Target mapped file handle.
 * @return Current offset, or @c 0 if @p fm is @c NULL.
 */
size_t EXPORT dg_mtell(const dg_filemap *fm);

/**
 * @brief Return the total mapped file or buffer size in bytes.
 * @param fm Target mapped file handle.
 * @return Total size in bytes, or @c 0 if @p fm is @c NULL.
 */
size_t EXPORT dg_msize(const dg_filemap *fm);

/**
 * @brief Return the number of unread bytes remaining from @c fm->pos to EOF.
 * @param fm Target mapped file handle.
 * @return Remaining byte count, or @c 0 if @p fm is @c NULL or at EOF.
 */
size_t EXPORT dg_mremaining(const dg_filemap *fm);

/**
 * @brief Test whether the read cursor has reached EOF.
 * @param fm Target mapped file handle.
 * @return @c 1 if @p fm is @c NULL or @c fm->pos >= @c fm->size, @c 0 otherwise.
 */
int EXPORT dg_meof(const dg_filemap *fm);

/**
 * @brief Return the base byte pointer of the mapped file or buffer.
 * @param fm Target mapped file handle.
 * @return Base pointer, or @c NULL if @p fm is @c NULL or 0-byte file.
 */
const unsigned char EXPORT *dg_mdata(const dg_filemap *fm);

/**
 * @brief Return a pointer to the unread byte at the current cursor position.
 * @param fm Target mapped file handle.
 * @return Pointer to @c fm->data + @c fm->pos, or @c NULL if @p fm is @c NULL or at EOF.
 */
const unsigned char EXPORT *dg_mptr(const dg_filemap *fm);

/**
 * @brief Configure byte order used by dg_mget2(), dg_mget4(), dg_mget8(),
 *        dg_mgetfloat(), and dg_mgetdouble().
 *
 * @param fm     Target mapped file handle.
 * @param endian ::DG_FM_ENDIAN_HOST, ::DG_FM_ENDIAN_LE, or ::DG_FM_ENDIAN_BE.
 */
void EXPORT dg_mset_endian(dg_filemap *fm, int endian);

/**
 * @brief Query the active byte-order mode of @p fm.
 * @param fm Target mapped file handle.
 * @return Active @c DG_FM_ENDIAN_* constant (::DG_FM_ENDIAN_HOST if @p fm is NULL).
 */
int EXPORT dg_mget_endian(const dg_filemap *fm);

/* =========================================================================
 * Bulk, zero-copy, and typed binary readers
 * ========================================================================= */

/**
 * @brief Read up to @p len bytes from @p fm into @p dst (clamped to remaining bytes).
 *
 * Advances @c fm->pos by the number of bytes actually copied.
 *
 * @param fm  Target mapped file handle.
 * @param dst Destination buffer (must not be @c NULL if @p len > 0).
 * @param len Maximum bytes to read.
 * @return Number of bytes read (may be less than @p len near EOF, or @c 0 at EOF).
 */
size_t EXPORT dg_mread(dg_filemap *fm, void *dst, size_t len);

/**
 * @brief Atomically read exactly @p len bytes from @p fm into @p dst.
 *
 * If fewer than @p len bytes remain, writes nothing, leaves @c fm->pos
 * unchanged, and returns @c -1.
 *
 * @param fm  Target mapped file handle.
 * @param dst Destination buffer (must not be @c NULL if @p len > 0).
 * @param len Exact number of bytes required.
 * @return @c 0 on success, or @c -1 on short read or invalid arguments.
 */
int EXPORT dg_mread_exact(dg_filemap *fm, void *dst, size_t len);

/**
 * @brief Obtain a zero-copy read-only pointer to the next @p len bytes and advance cursor.
 *
 * If fewer than @p len bytes remain, returns @c NULL without modifying @c fm->pos.
 *
 * @param fm  Target mapped file handle.
 * @param len Number of contiguous bytes requested.
 * @return Pointer into mapped view, or @c NULL on insufficient remaining bytes.
 */
const void EXPORT *dg_mview(dg_filemap *fm, size_t len);

/**
 * @brief Peek the next single byte without advancing @c fm->pos.
 *
 * @param fm  Target mapped file handle.
 * @param out Receives the next byte (must not be @c NULL).
 * @return @c 0 on success, or @c -1 at EOF or invalid arguments.
 */
int EXPORT dg_mpeek1(const dg_filemap *fm, dg_u8 *out);

/**
 * @brief Read an unsigned 8-bit integer (1 byte) and advance cursor by 1.
 *
 * @param fm  Target mapped file handle.
 * @param out Receives the 1-byte value (must not be @c NULL).
 * @return @c 0 on success, or @c -1 on EOF or invalid arguments.
 */
int EXPORT dg_mget1(dg_filemap *fm, dg_u8 *out);

/**
 * @brief Read an unsigned 16-bit integer (2 bytes, endian-aware) and advance cursor by 2.
 *
 * Alignment- and strict-aliasing-safe. On EOF/short read, leaves @c fm->pos unchanged.
 *
 * @param fm  Target mapped file handle.
 * @param out Receives the 16-bit value (must not be @c NULL).
 * @return @c 0 on success, or @c -1 on insufficient bytes or invalid arguments.
 */
int EXPORT dg_mget2(dg_filemap *fm, dg_u16 *out);

/**
 * @brief Read an unsigned 32-bit integer (4 bytes, endian-aware) and advance cursor by 4.
 *
 * Alignment- and strict-aliasing-safe. On EOF/short read, leaves @c fm->pos unchanged.
 *
 * @param fm  Target mapped file handle.
 * @param out Receives the 32-bit value (must not be @c NULL).
 * @return @c 0 on success, or @c -1 on insufficient bytes or invalid arguments.
 */
int EXPORT dg_mget4(dg_filemap *fm, dg_u32 *out);

/**
 * @brief Read an unsigned 64-bit integer (8 bytes, endian-aware) and advance cursor by 8.
 *
 * Alignment- and strict-aliasing-safe. On EOF/short read, leaves @c fm->pos unchanged.
 *
 * @param fm  Target mapped file handle.
 * @param out Receives the 64-bit value (must not be @c NULL).
 * @return @c 0 on success, or @c -1 on insufficient bytes or invalid arguments.
 */
int EXPORT dg_mget8(dg_filemap *fm, dg_u64 *out);

/**
 * @brief Read an IEEE-754 32-bit @c float (4 bytes, endian-aware) and advance cursor by 4.
 *
 * Alignment- and strict-aliasing-safe via @c memcpy().
 *
 * @param fm  Target mapped file handle.
 * @param out Receives the decoded @c float (must not be @c NULL).
 * @return @c 0 on success, or @c -1 on insufficient bytes or invalid arguments.
 */
int EXPORT dg_mgetfloat(dg_filemap *fm, float *out);

/**
 * @brief Read an IEEE-754 64-bit @c double (8 bytes, endian-aware) and advance cursor by 8.
 *
 * Alignment- and strict-aliasing-safe via @c memcpy().
 *
 * @param fm  Target mapped file handle.
 * @param out Receives the decoded @c double (must not be @c NULL).
 * @return @c 0 on success, or @c -1 on insufficient bytes or invalid arguments.
 */
int EXPORT dg_mgetdouble(dg_filemap *fm, double *out);

/**
 * @brief Read a NUL-terminated C string directly from the mapped view (zero-copy).
 *
 * Scans remaining bytes with @c memchr(..., '\\0', rem). Advances @c fm->pos
 * past the terminating NUL byte. If no NUL terminator exists before EOF,
 * leaves @c fm->pos unchanged and returns @c NULL (never over-reads).
 *
 * @param fm      Target mapped file handle.
 * @param out_len Optional output receiving string length (excluding NUL).
 * @return Read-only pointer to the NUL-terminated string inside the mapped view,
 *         or @c NULL if no NUL terminator was found before EOF.
 */
const char EXPORT *dg_mgetcstr(dg_filemap *fm, size_t *out_len);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_dgfilemap.c
 * Endian-aware, bounds-checked memory-mapped binary file reader tutorial & benchmark.
 */

#endif /* DGFILEMAP_H */
