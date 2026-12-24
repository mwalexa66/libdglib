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
 * @file dgfilemap.c
 * @brief Cross-platform Win32/POSIX memory-mapped binary file reader implementation.
 *
 * Compiles cleanly under strict ANSI C89 (-ansi -pedantic -Wall -Wextra -Werror)
 * on Linux, macOS, BSD, and Windows (Win32/Win64).
 */

#if !defined(_WIN32) && !defined(_WIN64)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  ifndef _FILE_OFFSET_BITS
#    define _FILE_OFFSET_BITS 64
#  endif
#  include <sys/types.h>
#  include <sys/stat.h>
#  include <sys/mman.h>
#  include <fcntl.h>
#  include <unistd.h>
#endif

#include "libdglib.h"
#include "dgfilemap.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

/* Optional custom allocator hooks */
#ifndef DG_FILEMAP_MALLOC
#  define DG_FILEMAP_MALLOC(sz) g_dg_alloc.malloc_fn(sz)
#endif
#ifndef DG_FILEMAP_FREE
#  define DG_FILEMAP_FREE(ptr) g_dg_alloc.free_fn(ptr)
#endif

/* Compile-time exact-width scalar assertions (strict ANSI C89) */
typedef char dg_fm_assert_u8 [(sizeof(dg_u8)  == 1) ? 1 : -1];
typedef char dg_fm_assert_u16[(sizeof(dg_u16) == 2) ? 1 : -1];
typedef char dg_fm_assert_u32[(sizeof(dg_u32) == 4) ? 1 : -1];
typedef char dg_fm_assert_u64[(sizeof(dg_u64) == 8) ? 1 : -1];
typedef char dg_fm_assert_s64[(sizeof(dg_s64) == 8) ? 1 : -1];
typedef char dg_fm_assert_flt[(sizeof(float)  == 4) ? 1 : -1];
typedef char dg_fm_assert_dbl[(sizeof(double) == 8) ? 1 : -1];

static void dg_fm_set_inval(void)
{
#ifdef EINVAL
    errno = EINVAL;
#endif
}

static void dg_fm_set_nomem(void)
{
#ifdef ENOMEM
    errno = ENOMEM;
#endif
}

static int dg_fm_is_host_le(void)
{
    dg_u16 x;
    x = 0x0102U;
    return (((const unsigned char *)&x)[0] == 0x02U) ? 1 : 0;
}

static int dg_fm_want_le(const dg_filemap *fm)
{
    if (fm->endian == DG_FM_ENDIAN_LE) {
        return 1;
    }
    if (fm->endian == DG_FM_ENDIAN_BE) {
        return 0;
    }
    return dg_fm_is_host_le();
}

/****************************************************************************
 * Platform-specific file open & memory mapping (Win32 vs POSIX)
 ****************************************************************************/
#if defined(_WIN32) || defined(_WIN64)

static dg_filemap *dg_mopen_win32_handle(HANDLE h_file)
{
    LARGE_INTEGER li;
    size_t fsize;
    HANDLE h_map;
    void *view;
    dg_filemap *fm;

    if (h_file == INVALID_HANDLE_VALUE) {
        return NULL;
    }

    if (!GetFileSizeEx(h_file, &li) || li.QuadPart < 0) {
        CloseHandle(h_file);
        return NULL;
    }

    fm = (dg_filemap *)DG_FILEMAP_MALLOC(sizeof(dg_filemap));
    if (fm == NULL) {
        CloseHandle(h_file);
        dg_fm_set_nomem();
        return NULL;
    }

    fm->data       = NULL;
    fm->size       = 0;
    fm->pos        = 0;
    fm->endian     = DG_FM_ENDIAN_HOST;
    fm->is_mapped  = 0;
    fm->raw_map    = NULL;
    fm->os_handle1 = (void *)INVALID_HANDLE_VALUE;
    fm->os_handle2 = NULL;

    /* 0-byte files cannot be passed to CreateFileMapping */
    if (li.HighPart == 0 && li.LowPart == 0) {
        CloseHandle(h_file);
        return fm;
    }

    if (sizeof(size_t) <= 4) {
        if (li.HighPart != 0) {
            DG_FILEMAP_FREE(fm);
            CloseHandle(h_file);
            dg_fm_set_nomem();
            return NULL;
        }
        fsize = (size_t)(unsigned long)li.LowPart;
    } else {
        fsize = ((((size_t)(unsigned long)li.HighPart) << 16) << 16) |
                (size_t)(unsigned long)li.LowPart;
    }

    h_map = CreateFileMappingA(h_file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (h_map == NULL) {
        DG_FILEMAP_FREE(fm);
        CloseHandle(h_file);
        return NULL;
    }

    view = MapViewOfFile(h_map, FILE_MAP_READ, 0, 0, 0);
    if (view == NULL) {
        CloseHandle(h_map);
        CloseHandle(h_file);
        DG_FILEMAP_FREE(fm);
        return NULL;
    }

    fm->data       = (const unsigned char *)view;
    fm->size       = fsize;
    fm->pos        = 0;
    fm->is_mapped  = 1;
    fm->raw_map    = view;
    fm->os_handle1 = (void *)h_file;
    fm->os_handle2 = (void *)h_map;
    return fm;
}

dg_filemap EXPORT *dg_mopen(const char *path)
{
    HANDLE h_file;

    if (path == NULL || path[0] == '\0') {
        dg_fm_set_inval();
        return NULL;
    }

    h_file = CreateFileA(path,
                         GENERIC_READ,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL,
                         OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                         NULL);
    return dg_mopen_win32_handle(h_file);
}

static wchar_t *dg_fm_win_to_ext_w(const wchar_t *path)
{
    size_t len = 0;
    size_t i;
    wchar_t *out;

    while (path[len] != (wchar_t)0) {
        len++;
    }
    if (len >= 4 && path[0] == (wchar_t)'\\' && path[1] == (wchar_t)'\\' &&
        (path[2] == (wchar_t)'?' || path[2] == (wchar_t)'.') &&
        path[3] == (wchar_t)'\\') {
        return NULL; /* Already extended/device path */
    }
    if (len >= 3 && (path[0] == (wchar_t)'\\' || path[0] == (wchar_t)'/') &&
        (path[1] == (wchar_t)'\\' || path[1] == (wchar_t)'/') &&
        path[2] != (wchar_t)'\\' && path[2] != (wchar_t)'/') {
        /* UNC \\server\share -> \\?\UNC\server\share */
        if (len > (((size_t)-1) / sizeof(wchar_t)) - 8) {
            return NULL;
        }
        out = (wchar_t *)DG_FILEMAP_MALLOC((len + 7) * sizeof(wchar_t));
        if (out == NULL) {
            return NULL;
        }
        out[0] = (wchar_t)'\\'; out[1] = (wchar_t)'\\';
        out[2] = (wchar_t)'?';  out[3] = (wchar_t)'\\';
        out[4] = (wchar_t)'U';  out[5] = (wchar_t)'N';
        out[6] = (wchar_t)'C';  out[7] = (wchar_t)'\\';
        for (i = 2; i < len; i++) {
            out[6 + i] = (path[i] == (wchar_t)'/') ? (wchar_t)'\\' : path[i];
        }
        out[6 + len] = (wchar_t)0;
        return out;
    }
    if (len >= 3 &&
        ((path[0] >= (wchar_t)'A' && path[0] <= (wchar_t)'Z') ||
         (path[0] >= (wchar_t)'a' && path[0] <= (wchar_t)'z')) &&
        path[1] == (wchar_t)':' &&
        (path[2] == (wchar_t)'\\' || path[2] == (wchar_t)'/')) {
        /* Drive X:\... -> \\?\X:\... */
        if (len > (((size_t)-1) / sizeof(wchar_t)) - 6) {
            return NULL;
        }
        out = (wchar_t *)DG_FILEMAP_MALLOC((len + 5) * sizeof(wchar_t));
        if (out == NULL) {
            return NULL;
        }
        out[0] = (wchar_t)'\\'; out[1] = (wchar_t)'\\';
        out[2] = (wchar_t)'?';  out[3] = (wchar_t)'\\';
        for (i = 0; i < len; i++) {
            out[4 + i] = (path[i] == (wchar_t)'/') ? (wchar_t)'\\' : path[i];
        }
        out[4 + len] = (wchar_t)0;
        return out;
    }
    return NULL;
}

dg_filemap EXPORT *dg_mopen_w(const wchar_t *path)
{
    HANDLE h_file;
    wchar_t *ext;

    if (path == NULL || path[0] == (wchar_t)0) {
        dg_fm_set_inval();
        return NULL;
    }

    h_file = CreateFileW(path,
                         GENERIC_READ,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL,
                         OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                         NULL);
    if (h_file == INVALID_HANDLE_VALUE) {
        ext = dg_fm_win_to_ext_w(path);
        if (ext != NULL) {
            h_file = CreateFileW(ext,
                                 GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 NULL,
                                 OPEN_EXISTING,
                                 FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                                 NULL);
            DG_FILEMAP_FREE(ext);
        }
    }
    return dg_mopen_win32_handle(h_file);
}

#else /* POSIX: Linux, macOS, BSD */

dg_filemap EXPORT *dg_mopen(const char *path)
{
    int fd;
    struct stat st;
    size_t fsize;
    void *view;
    dg_filemap *fm;

    if (path == NULL || path[0] == '\0') {
        dg_fm_set_inval();
        return NULL;
    }

    fd = open(path, O_RDONLY);
    if (fd < 0) {
        return NULL;
    }

    if (fstat(fd, &st) != 0) {
        close(fd);
        return NULL;
    }

    if (!S_ISREG(st.st_mode) || st.st_size < 0) {
        close(fd);
        dg_fm_set_inval();
        return NULL;
    }

    fm = (dg_filemap *)DG_FILEMAP_MALLOC(sizeof(dg_filemap));
    if (fm == NULL) {
        close(fd);
        dg_fm_set_nomem();
        return NULL;
    }

    fm->data       = NULL;
    fm->size       = 0;
    fm->pos        = 0;
    fm->endian     = DG_FM_ENDIAN_HOST;
    fm->is_mapped  = 0;
    fm->raw_map    = NULL;
    fm->os_handle1 = NULL;
    fm->os_handle2 = NULL;

    /* 0-byte files cannot be passed to mmap() */
    if (st.st_size == 0) {
        close(fd);
        return fm;
    }

    fsize = (size_t)st.st_size;
    if ((off_t)fsize != st.st_size) {
        DG_FILEMAP_FREE(fm);
        close(fd);
        dg_fm_set_nomem();
        return NULL;
    }

    view = mmap(NULL, fsize, PROT_READ, MAP_PRIVATE, fd, (off_t)0);
    if (view == MAP_FAILED) {
        int saved_errno = errno;
        close(fd);
        DG_FILEMAP_FREE(fm);
        errno = saved_errno;
        return NULL;
    }
    close(fd);

#if defined(POSIX_MADV_SEQUENTIAL)
    (void)posix_madvise(view, fsize, POSIX_MADV_SEQUENTIAL);
#endif

    fm->data      = (const unsigned char *)view;
    fm->size      = fsize;
    fm->pos       = 0;
    fm->is_mapped = 1;
    fm->raw_map   = view;
    return fm;
}

static char *dg_fm_wpath_to_utf8(const wchar_t *wpath)
{
    size_t i;
    size_t needed;
    char *out;
    size_t pos;
    unsigned long cp;

    needed = 0;
    for (i = 0; wpath[i] != (wchar_t)0; i++) {
        cp = (unsigned long)wpath[i];
        if (needed > ((size_t)-1) - 5 || (cp >= 0xD800UL && cp <= 0xDFFFUL)) {
            dg_fm_set_inval();
            return NULL;
        }
        if (cp <= 0x7FUL) {
            needed += 1;
        } else if (cp <= 0x7FFUL) {
            needed += 2;
        } else if (cp <= 0xFFFFUL) {
            needed += 3;
        } else if (cp <= 0x10FFFFUL) {
            needed += 4;
        } else {
            dg_fm_set_inval();
            return NULL;
        }
    }

    out = (char *)DG_FILEMAP_MALLOC(needed + 1);
    if (out == NULL) {
        dg_fm_set_nomem();
        return NULL;
    }

    pos = 0;
    for (i = 0; wpath[i] != (wchar_t)0; i++) {
        cp = (unsigned long)wpath[i];
        if (cp <= 0x7FUL) {
            out[pos++] = (char)cp;
        } else if (cp <= 0x7FFUL) {
            out[pos++] = (char)(0xC0UL | (cp >> 6));
            out[pos++] = (char)(0x80UL | (cp & 0x3FUL));
        } else if (cp <= 0xFFFFUL) {
            out[pos++] = (char)(0xE0UL | (cp >> 12));
            out[pos++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
            out[pos++] = (char)(0x80UL | (cp & 0x3FUL));
        } else {
            out[pos++] = (char)(0xF0UL | (cp >> 18));
            out[pos++] = (char)(0x80UL | ((cp >> 12) & 0x3FUL));
            out[pos++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
            out[pos++] = (char)(0x80UL | (cp & 0x3FUL));
        }
    }
    out[pos] = '\0';
    return out;
}

dg_filemap EXPORT *dg_mopen_w(const wchar_t *path)
{
    char *utf8_path;
    dg_filemap *fm;

    if (path == NULL || path[0] == (wchar_t)0) {
        dg_fm_set_inval();
        return NULL;
    }

    utf8_path = dg_fm_wpath_to_utf8(path);
    if (utf8_path == NULL) {
        return NULL;
    }

    fm = dg_mopen(utf8_path);
    DG_FILEMAP_FREE(utf8_path);
    return fm;
}

#endif /* Win32 vs POSIX */

dg_filemap EXPORT *dg_mopen_mem(const void *buf, size_t len)
{
    dg_filemap *fm;

    if (buf == NULL && len > 0) {
        dg_fm_set_inval();
        return NULL;
    }

    fm = (dg_filemap *)DG_FILEMAP_MALLOC(sizeof(dg_filemap));
    if (fm == NULL) {
        dg_fm_set_nomem();
        return NULL;
    }

    fm->data       = (const unsigned char *)buf;
    fm->size       = len;
    fm->pos        = 0;
    fm->endian     = DG_FM_ENDIAN_HOST;
    fm->is_mapped  = 0;
    fm->raw_map    = NULL;
#if defined(_WIN32) || defined(_WIN64)
    fm->os_handle1 = (void *)INVALID_HANDLE_VALUE;
#else
    fm->os_handle1 = NULL;
#endif
    fm->os_handle2 = NULL;
    return fm;
}

void EXPORT dg_mclose(dg_filemap *fm)
{
    if (fm == NULL) {
        return;
    }

    if (fm->is_mapped && fm->raw_map != NULL) {
#if defined(_WIN32) || defined(_WIN64)
        UnmapViewOfFile((LPCVOID)fm->raw_map);
        if (fm->os_handle2 != NULL) {
            CloseHandle((HANDLE)fm->os_handle2);
        }
        if (fm->os_handle1 != (void *)INVALID_HANDLE_VALUE) {
            CloseHandle((HANDLE)fm->os_handle1);
        }
#else
        (void)munmap(fm->raw_map, fm->size);
#endif
    }

    fm->data       = NULL;
    fm->raw_map    = NULL;
    fm->size       = 0;
    fm->pos        = 0;
    fm->is_mapped  = 0;
    DG_FILEMAP_FREE(fm);
}

/****************************************************************************
 * Positioning, skipping, endianness, & inspection
 ****************************************************************************/
int EXPORT dg_mseek(dg_filemap *fm, dg_s64 offset, int whence)
{
    dg_u64 base;
    dg_u64 mag;
    dg_u64 target;

    if (fm == NULL) {
        dg_fm_set_inval();
        return -1;
    }

    if (whence == SEEK_SET) {
        base = 0;
    } else if (whence == SEEK_CUR) {
        base = (dg_u64)fm->pos;
    } else if (whence == SEEK_END) {
        base = (dg_u64)fm->size;
    } else {
        dg_fm_set_inval();
        return -1;
    }

    if (offset < 0) {
        /* Overflow-safe magnitude even for INT64_MIN */
        mag = (dg_u64)(-(offset + 1)) + 1;
        if (mag > base) {
            dg_fm_set_inval();
            return -1;
        }
        target = base - mag;
    } else {
        mag = (dg_u64)offset;
        if (mag > (dg_u64)fm->size || base > (dg_u64)fm->size - mag) {
            dg_fm_set_inval();
            return -1;
        }
        target = base + mag;
    }

    fm->pos = (size_t)target;
    return 0;
}

int EXPORT dg_mskip(dg_filemap *fm, size_t bytes)
{
    if (fm == NULL || bytes > fm->size - fm->pos) {
        dg_fm_set_inval();
        return -1;
    }
    fm->pos += bytes;
    return 0;
}

void EXPORT dg_mrewind(dg_filemap *fm)
{
    if (fm != NULL) {
        fm->pos = 0;
    }
}

size_t EXPORT dg_mtell(const dg_filemap *fm)
{
    return (fm != NULL) ? fm->pos : 0;
}

size_t EXPORT dg_msize(const dg_filemap *fm)
{
    return (fm != NULL) ? fm->size : 0;
}

size_t EXPORT dg_mremaining(const dg_filemap *fm)
{
    if (fm == NULL || fm->pos >= fm->size) {
        return 0;
    }
    return fm->size - fm->pos;
}

int EXPORT dg_meof(const dg_filemap *fm)
{
    return (fm == NULL || fm->pos >= fm->size) ? 1 : 0;
}

const unsigned char EXPORT *dg_mdata(const dg_filemap *fm)
{
    return (fm != NULL) ? fm->data : NULL;
}

const unsigned char EXPORT *dg_mptr(const dg_filemap *fm)
{
    if (fm == NULL || fm->data == NULL || fm->pos >= fm->size) {
        return NULL;
    }
    return fm->data + fm->pos;
}

void EXPORT dg_mset_endian(dg_filemap *fm, int endian)
{
    if (fm == NULL) {
        return;
    }
    if (endian == DG_FM_ENDIAN_LE || endian == DG_FM_ENDIAN_BE) {
        fm->endian = endian;
    } else {
        fm->endian = DG_FM_ENDIAN_HOST;
    }
}

int EXPORT dg_mget_endian(const dg_filemap *fm)
{
    return (fm != NULL) ? fm->endian : DG_FM_ENDIAN_HOST;
}

/****************************************************************************
 * Bulk, zero-copy, and typed binary readers
 ****************************************************************************/
size_t EXPORT dg_mread(dg_filemap *fm, void *dst, size_t len)
{
    size_t rem;
    size_t to_copy;

    if (fm == NULL || len == 0 || (dst == NULL && len > 0)) {
        return 0;
    }
    if (fm->pos >= fm->size) {
        return 0;
    }

    rem = fm->size - fm->pos;
    to_copy = (len < rem) ? len : rem;
    if (to_copy > 0) {
        memcpy(dst, fm->data + fm->pos, to_copy);
        fm->pos += to_copy;
    }
    return to_copy;
}

int EXPORT dg_mread_exact(dg_filemap *fm, void *dst, size_t len)
{
    if (fm == NULL || (dst == NULL && len > 0)) {
        dg_fm_set_inval();
        return -1;
    }
    if (len > fm->size - fm->pos) {
        return -1;
    }
    if (len > 0) {
        memcpy(dst, fm->data + fm->pos, len);
        fm->pos += len;
    }
    return 0;
}

const void EXPORT *dg_mview(dg_filemap *fm, size_t len)
{
    const void *p;

    if (fm == NULL || len > fm->size - fm->pos) {
        return NULL;
    }
    if (len == 0) {
        return (fm->data != NULL) ? (const void *)(fm->data + fm->pos) : NULL;
    }
    p = (const void *)(fm->data + fm->pos);
    fm->pos += len;
    return p;
}

int EXPORT dg_mpeek1(const dg_filemap *fm, dg_u8 *out)
{
    if (fm == NULL || out == NULL || fm->pos >= fm->size) {
        return -1;
    }
    *out = fm->data[fm->pos];
    return 0;
}

int EXPORT dg_mget1(dg_filemap *fm, dg_u8 *out)
{
    if (fm == NULL || out == NULL || fm->pos >= fm->size) {
        return -1;
    }
    *out = fm->data[fm->pos++];
    return 0;
}

int EXPORT dg_mget2(dg_filemap *fm, dg_u16 *out)
{
    const unsigned char *p;

    if (fm == NULL || out == NULL || (fm->size - fm->pos) < 2) {
        return -1;
    }
    p = fm->data + fm->pos;
    if (dg_fm_want_le(fm)) {
        *out = (dg_u16)(((dg_u16)p[0]) | ((dg_u16)p[1] << 8));
    } else {
        *out = (dg_u16)(((dg_u16)p[0] << 8) | ((dg_u16)p[1]));
    }
    fm->pos += 2;
    return 0;
}

int EXPORT dg_mget4(dg_filemap *fm, dg_u32 *out)
{
    const unsigned char *p;

    if (fm == NULL || out == NULL || (fm->size - fm->pos) < 4) {
        return -1;
    }
    p = fm->data + fm->pos;
    if (dg_fm_want_le(fm)) {
        *out = ((dg_u32)p[0])        |
               ((dg_u32)p[1] << 8)   |
               ((dg_u32)p[2] << 16)  |
               ((dg_u32)p[3] << 24);
    } else {
        *out = ((dg_u32)p[0] << 24)  |
               ((dg_u32)p[1] << 16)  |
               ((dg_u32)p[2] << 8)   |
               ((dg_u32)p[3]);
    }
    fm->pos += 4;
    return 0;
}

int EXPORT dg_mget8(dg_filemap *fm, dg_u64 *out)
{
    const unsigned char *p;
    dg_u32 lo;
    dg_u32 hi;

    if (fm == NULL || out == NULL || (fm->size - fm->pos) < 8) {
        return -1;
    }
    p = fm->data + fm->pos;
    if (dg_fm_want_le(fm)) {
        lo = ((dg_u32)p[0])       | ((dg_u32)p[1] << 8)  |
             ((dg_u32)p[2] << 16) | ((dg_u32)p[3] << 24);
        hi = ((dg_u32)p[4])       | ((dg_u32)p[5] << 8)  |
             ((dg_u32)p[6] << 16) | ((dg_u32)p[7] << 24);
    } else {
        hi = ((dg_u32)p[0] << 24) | ((dg_u32)p[1] << 16) |
             ((dg_u32)p[2] << 8)  | ((dg_u32)p[3]);
        lo = ((dg_u32)p[4] << 24) | ((dg_u32)p[5] << 16) |
             ((dg_u32)p[6] << 8)  | ((dg_u32)p[7]);
    }
    *out = ((((dg_u64)hi) << 16) << 16) | (dg_u64)lo;
    fm->pos += 8;
    return 0;
}

int EXPORT dg_mgetfloat(dg_filemap *fm, float *out)
{
    const unsigned char *p;
    unsigned char tmp[4];

    if (fm == NULL || out == NULL || (fm->size - fm->pos) < 4) {
        return -1;
    }
    p = fm->data + fm->pos;
    if (dg_fm_want_le(fm) == dg_fm_is_host_le()) {
        memcpy(out, p, 4);
    } else {
        tmp[0] = p[3];
        tmp[1] = p[2];
        tmp[2] = p[1];
        tmp[3] = p[0];
        memcpy(out, tmp, 4);
    }
    fm->pos += 4;
    return 0;
}

int EXPORT dg_mgetdouble(dg_filemap *fm, double *out)
{
    const unsigned char *p;
    unsigned char tmp[8];

    if (fm == NULL || out == NULL || (fm->size - fm->pos) < 8) {
        return -1;
    }
    p = fm->data + fm->pos;
    if (dg_fm_want_le(fm) == dg_fm_is_host_le()) {
        memcpy(out, p, 8);
    } else {
        tmp[0] = p[7];
        tmp[1] = p[6];
        tmp[2] = p[5];
        tmp[3] = p[4];
        tmp[4] = p[3];
        tmp[5] = p[2];
        tmp[6] = p[1];
        tmp[7] = p[0];
        memcpy(out, tmp, 8);
    }
    fm->pos += 8;
    return 0;
}

const char EXPORT *dg_mgetcstr(dg_filemap *fm, size_t *out_len)
{
    const unsigned char *start;
    const unsigned char *nul;
    size_t rem;
    size_t slen;

    if (out_len != NULL) {
        *out_len = 0;
    }
    if (fm == NULL || fm->pos >= fm->size) {
        return NULL;
    }

    start = fm->data + fm->pos;
    rem   = fm->size - fm->pos;
    nul   = (const unsigned char *)memchr(start, '\0', rem);
    if (nul == NULL) {
        return NULL;
    }

    slen = (size_t)(nul - start);
    fm->pos += slen + 1;
    if (out_len != NULL) {
        *out_len = slen;
    }
    return (const char *)start;
}
