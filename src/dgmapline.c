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
 * @file dgmapline.c
 * @brief Cross-platform Win32/POSIX memory-mapped line reader implementation.
 *
 * Compiles cleanly under strict ANSI C89 (-ansi -pedantic -Wall -Wextra -Werror)
 * on Linux, macOS, BSD, and Windows (Win32/Win64).
 */

/* Expose POSIX mmap/open/fstat under strict -ansi on Unix/Linux/macOS */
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
#include "dgmapline.h"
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
#ifndef DG_MAPLINE_MALLOC
#  define DG_MAPLINE_MALLOC(sz) g_dg_alloc.malloc_fn(sz)
#endif
#ifndef DG_MAPLINE_REALLOC
#  define DG_MAPLINE_REALLOC(ptr, sz) g_dg_alloc.realloc_fn(ptr, sz)
#endif
#ifndef DG_MAPLINE_FREE
#  define DG_MAPLINE_FREE(ptr) g_dg_alloc.free_fn(ptr)
#endif

#define DG_MAPLINE_INIT_CAP 128
#define DG_MAP_SSIZE_MAX    ((size_t)(((size_t)-1) >> 1))

struct dg_mapfile {
    const unsigned char *data;
    void                *raw_map;
    size_t               size;
    size_t               pos;
    int                  is_mapped;
#if defined(_WIN32) || defined(_WIN64)
    HANDLE               h_file;
    HANDLE               h_map;
#endif
};

static void dg_map_set_inval(void)
{
#ifdef EINVAL
    errno = EINVAL;
#endif
}

static void dg_map_set_nomem(void)
{
#ifdef ENOMEM
    errno = ENOMEM;
#endif
}

/****************************************************************************
 * Platform-specific file open & memory-mapping wrappers (Win32 vs POSIX)
 ****************************************************************************/
#if defined(_WIN32) || defined(_WIN64)

static dg_mapfile *dg_mapfile_from_win32_handle(HANDLE h_file)
{
    LARGE_INTEGER li;
    size_t fsize;
    HANDLE h_map;
    void *view;
    dg_mapfile *mf;

    if (h_file == INVALID_HANDLE_VALUE) {
        return NULL;
    }

    if (!GetFileSizeEx(h_file, &li) || li.QuadPart < 0) {
        CloseHandle(h_file);
        return NULL;
    }

    mf = (dg_mapfile *)DG_MAPLINE_MALLOC(sizeof(dg_mapfile));
    if (mf == NULL) {
        CloseHandle(h_file);
        dg_map_set_nomem();
        return NULL;
    }

    mf->data      = NULL;
    mf->raw_map   = NULL;
    mf->size      = 0;
    mf->pos       = 0;
    mf->is_mapped = 0;
    mf->h_file    = INVALID_HANDLE_VALUE;
    mf->h_map     = NULL;

    /* 0-byte files cannot be passed to CreateFileMapping; handle cleanly */
    if (li.HighPart == 0 && li.LowPart == 0) {
        CloseHandle(h_file);
        return mf;
    }

    if (sizeof(size_t) <= 4) {
        if (li.HighPart != 0) {
            DG_MAPLINE_FREE(mf);
            CloseHandle(h_file);
            dg_map_set_nomem();
            return NULL;
        }
        fsize = (size_t)(unsigned long)li.LowPart;
    } else {
        fsize = ((((size_t)(unsigned long)li.HighPart) << 16) << 16) |
                (size_t)(unsigned long)li.LowPart;
    }

    h_map = CreateFileMappingA(h_file, NULL, PAGE_READONLY, 0, 0, NULL);
    if (h_map == NULL) {
        DG_MAPLINE_FREE(mf);
        CloseHandle(h_file);
        return NULL;
    }

    view = MapViewOfFile(h_map, FILE_MAP_READ, 0, 0, 0);
    if (view == NULL) {
        CloseHandle(h_map);
        CloseHandle(h_file);
        DG_MAPLINE_FREE(mf);
        return NULL;
    }

    mf->data      = (const unsigned char *)view;
    mf->raw_map   = view;
    mf->size      = fsize;
    mf->pos       = 0;
    mf->is_mapped = 1;
    mf->h_file    = h_file;
    mf->h_map     = h_map;
    return mf;
}

dg_mapfile EXPORT *dg_mapfile_open(const char *path)
{
    HANDLE h_file;

    if (path == NULL || path[0] == '\0') {
        dg_map_set_inval();
        return NULL;
    }

    h_file = CreateFileA(path,
                         GENERIC_READ,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         NULL,
                         OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                         NULL);
    return dg_mapfile_from_win32_handle(h_file);
}

static wchar_t *dg_ml_win_to_ext_w(const wchar_t *path)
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
        out = (wchar_t *)DG_MAPLINE_MALLOC((len + 7) * sizeof(wchar_t));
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
        out = (wchar_t *)DG_MAPLINE_MALLOC((len + 5) * sizeof(wchar_t));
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

dg_mapfile EXPORT *dg_mapfile_open_w(const wchar_t *path)
{
    HANDLE h_file;
    wchar_t *ext;

    if (path == NULL || path[0] == (wchar_t)0) {
        dg_map_set_inval();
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
        ext = dg_ml_win_to_ext_w(path);
        if (ext != NULL) {
            h_file = CreateFileW(ext,
                                 GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 NULL,
                                 OPEN_EXISTING,
                                 FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                                 NULL);
            DG_MAPLINE_FREE(ext);
        }
    }
    return dg_mapfile_from_win32_handle(h_file);
}

#else /* POSIX: Linux, macOS, FreeBSD, etc. */

dg_mapfile EXPORT *dg_mapfile_open(const char *path)
{
    int fd;
    struct stat st;
    size_t fsize;
    void *view;
    dg_mapfile *mf;

    if (path == NULL || path[0] == '\0') {
        dg_map_set_inval();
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
        dg_map_set_inval();
        return NULL;
    }

    mf = (dg_mapfile *)DG_MAPLINE_MALLOC(sizeof(dg_mapfile));
    if (mf == NULL) {
        close(fd);
        dg_map_set_nomem();
        return NULL;
    }

    mf->data      = NULL;
    mf->raw_map   = NULL;
    mf->size      = 0;
    mf->pos       = 0;
    mf->is_mapped = 0;

    /* 0-byte files cannot be passed to mmap(); return empty valid handle */
    if (st.st_size == 0) {
        close(fd);
        return mf;
    }

    fsize = (size_t)st.st_size;
    if ((off_t)fsize != st.st_size) {
        DG_MAPLINE_FREE(mf);
        close(fd);
        dg_map_set_nomem();
        return NULL;
    }

    view = mmap(NULL, fsize, PROT_READ, MAP_PRIVATE, fd, (off_t)0);
    if (view == MAP_FAILED) {
        int saved_errno = errno;
        close(fd);
        DG_MAPLINE_FREE(mf);
        errno = saved_errno;
        return NULL;
    }
    close(fd); /* POSIX guarantees mapping stays alive after closing fd */

#if defined(POSIX_MADV_SEQUENTIAL)
    (void)posix_madvise(view, fsize, POSIX_MADV_SEQUENTIAL);
#endif

    mf->data      = (const unsigned char *)view;
    mf->raw_map   = view;
    mf->size      = fsize;
    mf->pos       = 0;
    mf->is_mapped = 1;
    return mf;
}

/* Encode wchar_t path to UTF-8 for POSIX open() without <wchar.h> */
static char *dg_wpath_to_utf8(const wchar_t *wpath)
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
            dg_map_set_inval();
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
            dg_map_set_inval();
            return NULL;
        }
    }

    out = (char *)DG_MAPLINE_MALLOC(needed + 1);
    if (out == NULL) {
        dg_map_set_nomem();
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

dg_mapfile EXPORT *dg_mapfile_open_w(const wchar_t *path)
{
    char *utf8_path;
    dg_mapfile *mf;

    if (path == NULL || path[0] == (wchar_t)0) {
        dg_map_set_inval();
        return NULL;
    }

    utf8_path = dg_wpath_to_utf8(path);
    if (utf8_path == NULL) {
        return NULL;
    }

    mf = dg_mapfile_open(utf8_path);
    DG_MAPLINE_FREE(utf8_path);
    return mf;
}

#endif /* Win32 vs POSIX */

dg_mapfile EXPORT *dg_mapfile_from_mem(const void *buf, size_t len)
{
    dg_mapfile *mf;

    if (buf == NULL && len > 0) {
        dg_map_set_inval();
        return NULL;
    }

    mf = (dg_mapfile *)DG_MAPLINE_MALLOC(sizeof(dg_mapfile));
    if (mf == NULL) {
        dg_map_set_nomem();
        return NULL;
    }

    mf->data      = (const unsigned char *)buf;
    mf->raw_map   = NULL;
    mf->size      = len;
    mf->pos       = 0;
    mf->is_mapped = 0;
#if defined(_WIN32) || defined(_WIN64)
    mf->h_file    = INVALID_HANDLE_VALUE;
    mf->h_map     = NULL;
#endif
    return mf;
}

void EXPORT dg_mapfile_close(dg_mapfile *mf)
{
    if (mf == NULL) {
        return;
    }

    if (mf->is_mapped && mf->raw_map != NULL) {
#if defined(_WIN32) || defined(_WIN64)
        UnmapViewOfFile((LPCVOID)mf->raw_map);
        if (mf->h_map != NULL) {
            CloseHandle(mf->h_map);
        }
        if (mf->h_file != INVALID_HANDLE_VALUE) {
            CloseHandle(mf->h_file);
        }
#else
        (void)munmap(mf->raw_map, mf->size);
#endif
    }

    mf->data      = NULL;
    mf->raw_map   = NULL;
    mf->size      = 0;
    mf->pos       = 0;
    mf->is_mapped = 0;
    DG_MAPLINE_FREE(mf);
}

void EXPORT dg_mapfile_rewind(dg_mapfile *mf)
{
    if (mf != NULL) {
        mf->pos = 0;
    }
}

size_t EXPORT dg_mapfile_size(const dg_mapfile *mf)
{
    return (mf != NULL) ? mf->size : 0;
}

size_t EXPORT dg_mapfile_tell(const dg_mapfile *mf)
{
    return (mf != NULL) ? mf->pos : 0;
}

int EXPORT dg_mapfile_eof(const dg_mapfile *mf)
{
    return (mf == NULL || mf->pos >= mf->size) ? 1 : 0;
}

const char EXPORT *dg_mapfile_next_slice(dg_mapfile *mf, size_t *out_len)
{
    const unsigned char *start;
    const unsigned char *nl;
    size_t rem;
    size_t line_len;

    if (out_len != NULL) {
        *out_len = 0;
    }
    if (mf == NULL || out_len == NULL || mf->pos >= mf->size) {
        return NULL;
    }

    start = mf->data + mf->pos;
    rem   = mf->size - mf->pos;
    nl    = (const unsigned char *)memchr(start, '\n', rem);
    line_len = (nl != NULL) ? ((size_t)(nl - start) + 1) : rem;

    mf->pos += line_len;
    *out_len = line_len;
    return (const char *)start;
}

/****************************************************************************
 * Buffer growth helpers (overflow-safe, leak-free on OOM)
 ****************************************************************************/
static int dg_map_ensure_char_cap(char **lineptr, size_t *n, size_t need)
{
    size_t cur;
    size_t new_cap;
    char *tmp;

    if (*lineptr != NULL && *n >= need) {
        return 0;
    }

    cur = *n;
    if (cur < DG_MAPLINE_INIT_CAP) {
        new_cap = DG_MAPLINE_INIT_CAP;
    } else if (cur > ((size_t)-1) / 2) {
        new_cap = (size_t)-1;
    } else {
        new_cap = cur * 2;
    }
    if (new_cap < need) {
        new_cap = need;
    }

    if (*lineptr == NULL) {
        tmp = (char *)DG_MAPLINE_MALLOC(new_cap);
    } else {
        tmp = (char *)DG_MAPLINE_REALLOC(*lineptr, new_cap);
    }
    if (tmp == NULL) {
        dg_map_set_nomem();
        return -1;
    }

    *lineptr = tmp;
    *n = new_cap;
    return 0;
}

static int dg_map_ensure_wchar_cap(wchar_t **lineptr, size_t *n, size_t need_units)
{
    size_t max_units;
    size_t cur;
    size_t new_cap;
    wchar_t *tmp;

    if (*lineptr != NULL && *n >= need_units) {
        return 0;
    }

    max_units = ((size_t)-1) / sizeof(wchar_t);
    if (need_units > max_units) {
        dg_map_set_nomem();
        return -1;
    }

    cur = *n;
    if (cur < DG_MAPLINE_INIT_CAP) {
        new_cap = DG_MAPLINE_INIT_CAP;
    } else if (cur > max_units / 2) {
        new_cap = max_units;
    } else {
        new_cap = cur * 2;
    }
    if (new_cap < need_units) {
        new_cap = need_units;
    }

    if (*lineptr == NULL) {
        tmp = (wchar_t *)DG_MAPLINE_MALLOC(new_cap * sizeof(wchar_t));
    } else {
        tmp = (wchar_t *)DG_MAPLINE_REALLOC(*lineptr, new_cap * sizeof(wchar_t));
    }
    if (tmp == NULL) {
        dg_map_set_nomem();
        return -1;
    }

    *lineptr = tmp;
    *n = new_cap;
    return 0;
}

/****************************************************************************
 * Core memory-mapped line readers: dg_mapline, dg_mapline_to_sbuf, dg_mapline_w
 ****************************************************************************/
ssize_t EXPORT dg_mapline(char **lineptr, size_t *n, dg_mapfile *mf)
{
    const unsigned char *start;
    const unsigned char *nl;
    size_t rem;
    size_t line_len;
    int probe_only;

    if (n == NULL || mf == NULL) {
        dg_map_set_inval();
        return -1;
    }

    probe_only = (lineptr == NULL || (*lineptr != NULL && *n == 0)) ? 1 : 0;

    if (mf->pos >= mf->size) {
        if (probe_only) {
            *n = 0;
        } else if (*lineptr != NULL && *n > 0) {
            (*lineptr)[0] = '\0';
        }
        return -1;
    }

    start = mf->data + mf->pos;
    rem   = mf->size - mf->pos;
    nl    = (const unsigned char *)memchr(start, '\n', rem);
    line_len = (nl != NULL) ? ((size_t)(nl - start) + 1) : rem;

    if (line_len > DG_MAP_SSIZE_MAX || line_len == (size_t)-1) {
        if (probe_only) {
            *n = 0;
        }
        dg_map_set_nomem();
        return -1;
    }

    if (probe_only) {
        *n = line_len + 1;
        return -1;
    }

    if (dg_map_ensure_char_cap(lineptr, n, line_len + 1) != 0) {
        return -1;
    }

    memcpy(*lineptr, start, line_len);
    (*lineptr)[line_len] = '\0';
    mf->pos += line_len;
    return (ssize_t)line_len;
}

ssize_t EXPORT dg_mapline_to_sbuf(sbuf *out, dg_mapfile *mf)
{
    const unsigned char *start;
    const unsigned char *nl;
    size_t rem;
    size_t line_len;

    if (out == NULL || mf == NULL) {
        dg_map_set_inval();
        return -1;
    }

    sbuf_clear(out);

    if (mf->pos >= mf->size) {
        return -1;
    }

    start = mf->data + mf->pos;
    rem   = mf->size - mf->pos;
    nl    = (const unsigned char *)memchr(start, '\n', rem);
    line_len = (nl != NULL) ? ((size_t)(nl - start) + 1) : rem;

    if (line_len > DG_MAP_SSIZE_MAX) {
        dg_map_set_nomem();
        return -1;
    }

    /* sbuf_reserve() adds +1 for NUL; lines <= 255 bytes stay in the 256-byte slab pool */
    if (sbuf_reserve(out, line_len) != 0) {
        dg_map_set_nomem();
        return -1;
    }

    memcpy(out->data, start, line_len);
    out->data[line_len] = '\0';
    out->len = line_len;
    mf->pos += line_len;
    return (ssize_t)line_len;
}

/* Decode UTF-8 span [start, start + byte_len) into dst (or measure only when dst == NULL) */
static size_t dg_decode_utf8_span_w(const unsigned char *start, size_t byte_len,
                                    wchar_t *dst)
{
    const unsigned char *p;
    const unsigned char *end;
    size_t wpos;

    p    = start;
    end  = start + byte_len;
    wpos = 0;

    while (p < end) {
        unsigned char b0;
        unsigned long cp;

        /* Bulk ASCII fast path */
        if (dst != NULL) {
            while (p < end && *p < 0x80U) {
                dst[wpos++] = (wchar_t)(*p++);
            }
        } else {
            while (p < end && *p < 0x80U) {
                wpos++;
                p++;
            }
        }
        if (p >= end) {
            break;
        }

        b0 = *p;
        if (b0 >= 0xC2U && b0 <= 0xDFU) {
            if ((size_t)(end - p) >= 2 && (p[1] & 0xC0U) == 0x80U) {
                cp = ((unsigned long)(b0 & 0x1FU) << 6) |
                     ((unsigned long)(p[1] & 0x3FU));
                if (dst != NULL) {
                    dst[wpos] = (wchar_t)cp;
                }
                wpos++;
                p += 2;
            } else {
                if (dst != NULL) {
                    dst[wpos] = (wchar_t)0xFFFD;
                }
                wpos++;
                p += 1;
            }
        } else if (b0 >= 0xE0U && b0 <= 0xEFU) {
            if ((size_t)(end - p) >= 3 &&
                (p[1] & 0xC0U) == 0x80U &&
                !(b0 == 0xE0U && p[1] < 0xA0U) &&
                !(b0 == 0xEDU && p[1] > 0x9FU) &&
                (p[2] & 0xC0U) == 0x80U) {
                cp = ((unsigned long)(b0 & 0x0FU) << 12) |
                     ((unsigned long)(p[1] & 0x3FU) << 6)  |
                     ((unsigned long)(p[2] & 0x3FU));
                if (dst != NULL) {
                    dst[wpos] = (wchar_t)cp;
                }
                wpos++;
                p += 3;
            } else {
                if (dst != NULL) {
                    dst[wpos] = (wchar_t)0xFFFD;
                }
                wpos++;
                if ((size_t)(end - p) >= 2 && (p[1] & 0xC0U) == 0x80U &&
                    !(b0 == 0xE0U && p[1] < 0xA0U) &&
                    !(b0 == 0xEDU && p[1] > 0x9FU)) {
                    p += 2;
                } else {
                    p += 1;
                }
            }
        } else if (b0 >= 0xF0U && b0 <= 0xF4U) {
            if ((size_t)(end - p) >= 4 &&
                (p[1] & 0xC0U) == 0x80U &&
                !(b0 == 0xF0U && p[1] < 0x90U) &&
                !(b0 == 0xF4U && p[1] > 0x8FU) &&
                (p[2] & 0xC0U) == 0x80U &&
                (p[3] & 0xC0U) == 0x80U) {
                cp = ((unsigned long)(b0 & 0x07U) << 18) |
                     ((unsigned long)(p[1] & 0x3FU) << 12) |
                     ((unsigned long)(p[2] & 0x3FU) << 6)  |
                     ((unsigned long)(p[3] & 0x3FU));
                if (sizeof(wchar_t) == 2) {
                    if (dst != NULL) {
                        unsigned long adj = cp - 0x10000UL;
                        dst[wpos]     = (wchar_t)(0xD800UL + (adj >> 10));
                        dst[wpos + 1] = (wchar_t)(0xDC00UL + (adj & 0x3FFUL));
                    }
                    wpos += 2;
                } else {
                    if (dst != NULL) {
                        dst[wpos] = (wchar_t)cp;
                    }
                    wpos++;
                }
                p += 4;
            } else {
                if (dst != NULL) {
                    dst[wpos] = (wchar_t)0xFFFD;
                }
                wpos++;
                if ((size_t)(end - p) >= 2 && (p[1] & 0xC0U) == 0x80U &&
                    !(b0 == 0xF0U && p[1] < 0x90U) &&
                    !(b0 == 0xF4U && p[1] > 0x8FU)) {
                    if ((size_t)(end - p) >= 3 && (p[2] & 0xC0U) == 0x80U) {
                        p += 3;
                    } else {
                        p += 2;
                    }
                } else {
                    p += 1;
                }
            }
        } else {
            if (dst != NULL) {
                dst[wpos] = (wchar_t)0xFFFD;
            }
            wpos++;
            p += 1;
        }
    }

    if (dst != NULL) {
        dst[wpos] = (wchar_t)0;
    }
    return wpos;
}

ssize_t EXPORT dg_mapline_w(wchar_t **lineptr, size_t *n, dg_mapfile *mf)
{
    const unsigned char *start;
    const unsigned char *nl;
    size_t rem;
    size_t byte_len;
    size_t wpos;
    int probe_only;

    if (n == NULL || mf == NULL) {
        dg_map_set_inval();
        return -1;
    }

    probe_only = (lineptr == NULL || (*lineptr != NULL && *n == 0)) ? 1 : 0;

    if (mf->pos >= mf->size) {
        if (probe_only) {
            *n = 0;
        } else if (*lineptr != NULL && *n > 0) {
            (*lineptr)[0] = (wchar_t)0;
        }
        return -1;
    }

    start = mf->data + mf->pos;
    rem   = mf->size - mf->pos;
    /* In UTF-8, 0x0A ('\n') never occurs inside a multi-byte sequence */
    nl    = (const unsigned char *)memchr(start, '\n', rem);
    byte_len = (nl != NULL) ? ((size_t)(nl - start) + 1) : rem;

    if (byte_len > DG_MAP_SSIZE_MAX || byte_len == (size_t)-1) {
        if (probe_only) {
            *n = 0;
        }
        dg_map_set_nomem();
        return -1;
    }

    if (probe_only) {
        wpos = dg_decode_utf8_span_w(start, byte_len, NULL);
        *n = wpos + 1;
        return -1;
    }

    /* Check exact decoded size if caller supplied a pre-sized buffer smaller than byte_len+1 */
    if (*lineptr == NULL || *n < byte_len + 1) {
        size_t exact_units = dg_decode_utf8_span_w(start, byte_len, NULL);
        if (dg_map_ensure_wchar_cap(lineptr, n, exact_units + 1) != 0) {
            return -1;
        }
    }

    wpos = dg_decode_utf8_span_w(start, byte_len, *lineptr);
    mf->pos += byte_len;
    return (ssize_t)wpos;
}

void EXPORT dg_mapline_free(void *ptr)
{
    DG_MAPLINE_FREE(ptr);
}
