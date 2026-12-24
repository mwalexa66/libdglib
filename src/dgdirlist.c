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
 * @file dgdirlist.c
 * @brief Cross-platform iterative directory listing & wildcard traversal
 *        implementation (Win32 FindFirstFileW/A and POSIX opendir/readdir).
 */

#if !defined(_WIN32) && !defined(_WIN64)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  ifndef _DEFAULT_SOURCE
#    define _DEFAULT_SOURCE
#  endif
#  ifndef _XOPEN_SOURCE
#    define _XOPEN_SOURCE 700
#  endif
#endif

#include "libdglib.h"
#include "dgdirlist.h"
#include "dgsort.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#else
#  include <sys/types.h>
#  include <sys/stat.h>
#  include <dirent.h>
#  include <unistd.h>
#endif

/* =========================================================================
 * Portable Character Folding & Iterative Glob Matching (Narrow & Wide)
 * ========================================================================= */

static unsigned char dg_dl_fold_a(unsigned char c, int icase)
{
    if (icase && c >= (unsigned char)'A' && c <= (unsigned char)'Z') {
        return (unsigned char)(c + ('a' - 'A'));
    }
    return c;
}

static unsigned long dg_dl_fold_w(wchar_t c, int icase)
{
    unsigned long u = (unsigned long)(unsigned int)c;
    if (icase && u >= (unsigned long)'A' && u <= (unsigned long)'Z') {
        return u + (unsigned long)('a' - 'A');
    }
    return u;
}

static int dg_dl_match_class_a(const char **pat_ptr, unsigned char ch, int icase)
{
    const char *p = *pat_ptr;
    unsigned char target = dg_dl_fold_a(ch, icase);
    int negate = 0;
    int matched = 0;
    int first = 1;

    if (*p == '!' || *p == '^') {
        negate = 1;
        p++;
    }

    while (*p != '\0' && (*p != ']' || first)) {
        unsigned char c1;
        first = 0;
        if (*p == '\\' && p[1] != '\0') {
            p++;
        }
        c1 = dg_dl_fold_a((unsigned char)*p, icase);
        p++;

        if (*p == '-' && p[1] != '\0' && p[1] != ']') {
            unsigned char c2;
            p++;
            if (*p == '\\' && p[1] != '\0') {
                p++;
            }
            c2 = dg_dl_fold_a((unsigned char)*p, icase);
            p++;
            if (c1 <= c2) {
                if (target >= c1 && target <= c2) {
                    matched = 1;
                }
            } else {
                if (target >= c2 && target <= c1) {
                    matched = 1;
                }
            }
        } else {
            if (target == c1) {
                matched = 1;
            }
        }
    }

    if (*p != ']') {
        return -1; /* Malformed unclosed '[', treat literally */
    }
    *pat_ptr = p + 1;
    return negate ? !matched : matched;
}

int EXPORT dg_dirlist_match(const char *pattern, const char *str, int icase)
{
    const char *p;
    const char *s;
    const char *star_p = NULL;
    const char *star_s = NULL;

    if (str == NULL) {
        return 0;
    }
    if (pattern == NULL) {
        return 1;
    }

    p = pattern;
    s = str;

    while (*s != '\0') {
        if (*p == '*') {
            while (*p == '*') {
                p++;
            }
            if (*p == '\0') {
                return 1;
            }
            star_p = p;
            star_s = s;
            continue;
        }
        if (*p == '?') {
            p++;
            s++;
            continue;
        }
        if (*p == '[') {
            const char *cls = p + 1;
            int r = dg_dl_match_class_a(&cls, (unsigned char)*s, icase);
            if (r == 1) {
                p = cls;
                s++;
                continue;
            }
            if (r == -1) {
                if (dg_dl_fold_a((unsigned char)*p, icase) ==
                    dg_dl_fold_a((unsigned char)*s, icase)) {
                    p++;
                    s++;
                    continue;
                }
            }
        } else {
            const char *lit = p;
            if (*lit == '\\' && lit[1] != '\0') {
                lit++;
            }
            if (*lit != '\0' &&
                dg_dl_fold_a((unsigned char)*lit, icase) ==
                dg_dl_fold_a((unsigned char)*s, icase)) {
                p = lit + 1;
                s++;
                continue;
            }
        }

        if (star_p != NULL) {
            star_s++;
            s = star_s;
            p = star_p;
            continue;
        }
        return 0;
    }

    while (*p == '*') {
        p++;
    }
    return (*p == '\0') ? 1 : 0;
}

static int dg_dl_match_class_w(const wchar_t **pat_ptr, wchar_t ch, int icase)
{
    const wchar_t *p = *pat_ptr;
    unsigned long target = dg_dl_fold_w(ch, icase);
    int negate = 0;
    int matched = 0;
    int first = 1;

    if (*p == (wchar_t)'!' || *p == (wchar_t)'^') {
        negate = 1;
        p++;
    }

    while (*p != (wchar_t)0 && (*p != (wchar_t)']' || first)) {
        unsigned long c1;
        first = 0;
        if (*p == (wchar_t)'\\' && p[1] != (wchar_t)0) {
            p++;
        }
        c1 = dg_dl_fold_w(*p, icase);
        p++;

        if (*p == (wchar_t)'-' && p[1] != (wchar_t)0 && p[1] != (wchar_t)']') {
            unsigned long c2;
            p++;
            if (*p == (wchar_t)'\\' && p[1] != (wchar_t)0) {
                p++;
            }
            c2 = dg_dl_fold_w(*p, icase);
            p++;
            if (c1 <= c2) {
                if (target >= c1 && target <= c2) {
                    matched = 1;
                }
            } else {
                if (target >= c2 && target <= c1) {
                    matched = 1;
                }
            }
        } else {
            if (target == c1) {
                matched = 1;
            }
        }
    }

    if (*p != (wchar_t)']') {
        return -1;
    }
    *pat_ptr = p + 1;
    return negate ? !matched : matched;
}

int EXPORT dg_dirlist_match_w(const wchar_t *pattern, const wchar_t *str, int icase)
{
    const wchar_t *p;
    const wchar_t *s;
    const wchar_t *star_p = NULL;
    const wchar_t *star_s = NULL;

    if (str == NULL) {
        return 0;
    }
    if (pattern == NULL) {
        return 1;
    }

    p = pattern;
    s = str;

    while (*s != (wchar_t)0) {
        if (*p == (wchar_t)'*') {
            while (*p == (wchar_t)'*') {
                p++;
            }
            if (*p == (wchar_t)0) {
                return 1;
            }
            star_p = p;
            star_s = s;
            continue;
        }
        if (*p == (wchar_t)'?') {
            p++;
            s++;
            continue;
        }
        if (*p == (wchar_t)'[') {
            const wchar_t *cls = p + 1;
            int r = dg_dl_match_class_w(&cls, *s, icase);
            if (r == 1) {
                p = cls;
                s++;
                continue;
            }
            if (r == -1) {
                if (dg_dl_fold_w(*p, icase) == dg_dl_fold_w(*s, icase)) {
                    p++;
                    s++;
                    continue;
                }
            }
        } else {
            const wchar_t *lit = p;
            if (*lit == (wchar_t)'\\' && lit[1] != (wchar_t)0) {
                lit++;
            }
            if (*lit != (wchar_t)0 &&
                dg_dl_fold_w(*lit, icase) == dg_dl_fold_w(*s, icase)) {
                p = lit + 1;
                s++;
                continue;
            }
        }

        if (star_p != NULL) {
            star_s++;
            s = star_s;
            p = star_p;
            continue;
        }
        return 0;
    }

    while (*p == (wchar_t)'*') {
        p++;
    }
    return (*p == (wchar_t)0) ? 1 : 0;
}

/* =========================================================================
 * Formatting Helpers (ls -l mode string & ls -lh human size)
 * ========================================================================= */

char EXPORT *dg_dirlist_format_mode(unsigned int mode, char *buf)
{
    unsigned int ftype;

    if (buf == NULL) {
        return NULL;
    }

    ftype = mode & 0170000U;
    if (ftype == 0040000U)      { buf[0] = 'd'; }
    else if (ftype == 0120000U) { buf[0] = 'l'; }
    else if (ftype == 0020000U) { buf[0] = 'c'; }
    else if (ftype == 0060000U) { buf[0] = 'b'; }
    else if (ftype == 0010000U) { buf[0] = 'p'; }
    else if (ftype == 0140000U) { buf[0] = 's'; }
    else                        { buf[0] = '-'; }

    buf[1]  = (mode & 0400U) ? 'r' : '-';
    buf[2]  = (mode & 0200U) ? 'w' : '-';
    buf[3]  = (mode & 0100U) ? 'x' : '-';
    buf[4]  = (mode & 0040U) ? 'r' : '-';
    buf[5]  = (mode & 0020U) ? 'w' : '-';
    buf[6]  = (mode & 0010U) ? 'x' : '-';
    buf[7]  = (mode & 0004U) ? 'r' : '-';
    buf[8]  = (mode & 0002U) ? 'w' : '-';
    buf[9]  = (mode & 0001U) ? 'x' : '-';
    buf[10] = '\0';
    return buf;
}

char EXPORT *dg_dirlist_format_size(dg_dl_u64 bytes, char *buf, size_t cap)
{
    static const char *units[] = { "B", "K", "M", "G", "T", "P" };
    double val = (double)bytes;
    size_t u = 0;
    char tmp[32];
    size_t len;

    if (buf == NULL || cap == 0) {
        return NULL;
    }

    while (val >= 1024.0 && u < 5) {
        val /= 1024.0;
        u++;
    }

    if (u == 0) {
        sprintf(tmp, "%luB", (unsigned long)bytes);
    } else if (val < 10.0) {
        sprintf(tmp, "%.1f%s", val, units[u]);
    } else {
        sprintf(tmp, "%.0f%s", val, units[u]);
    }

    len = strlen(tmp);
    if (len >= cap) {
        len = cap - 1;
    }
    memcpy(buf, tmp, len);
    buf[len] = '\0';
    return buf;
}

/* =========================================================================
 * Options Initializers
 * ========================================================================= */

void EXPORT dg_dirlist_options_init(dg_dirlist_options *opts)
{
    if (opts != NULL) {
        memset(opts, 0, sizeof(*opts));
    }
}

void EXPORT dg_dirlist_options_init_w(dg_dirlist_options_w *opts)
{
    if (opts != NULL) {
        memset(opts, 0, sizeof(*opts));
    }
}

/* =========================================================================
 * Internal String, Path, Stack, & Per-Directory Item Helpers
 * ========================================================================= */

static size_t dg_dl_wlen(const wchar_t *s)
{
    size_t n = 0;
    while (s[n] != (wchar_t)0) {
        n++;
    }
    return n;
}

static char *dg_dl_strdup_a(const char *s)
{
    size_t n = strlen(s);
    char *out = (char *)g_dg_alloc.malloc_fn(n + 1);
    if (out != NULL) {
        memcpy(out, s, n + 1);
    }
    return out;
}

static wchar_t *dg_dl_strdup_w(const wchar_t *s)
{
    size_t n = dg_dl_wlen(s);
    wchar_t *out = (wchar_t *)g_dg_alloc.malloc_fn((n + 1) * sizeof(wchar_t));
    if (out != NULL) {
        memcpy(out, s, (n + 1) * sizeof(wchar_t));
    }
    return out;
}

static int dg_dl_is_sep_a(char c)
{
    return (c == '/' || c == '\\') ? 1 : 0;
}

static int dg_dl_is_sep_w(wchar_t c)
{
    return (c == (wchar_t)'/' || c == (wchar_t)'\\') ? 1 : 0;
}

static char *dg_dl_join_a(const char *dir, const char *name, char sep)
{
    size_t dlen = strlen(dir);
    size_t nlen = strlen(name);
    int need_sep = (dlen > 0 && !dg_dl_is_sep_a(dir[dlen - 1])) ? 1 : 0;
    char *out = (char *)g_dg_alloc.malloc_fn(dlen + (size_t)need_sep + nlen + 1);
    if (out == NULL) {
        return NULL;
    }
    if (dlen > 0) {
        memcpy(out, dir, dlen);
    }
    if (need_sep) {
        out[dlen] = sep;
    }
    memcpy(out + dlen + (size_t)need_sep, name, nlen + 1);
    return out;
}

#if defined(_WIN32) || defined(_WIN64)
static wchar_t *dg_dl_join_w(const wchar_t *dir, const wchar_t *name, wchar_t sep)
{
    size_t dlen = dg_dl_wlen(dir);
    size_t nlen = dg_dl_wlen(name);
    int need_sep = (dlen > 0 && !dg_dl_is_sep_w(dir[dlen - 1])) ? 1 : 0;
    wchar_t *out = (wchar_t *)g_dg_alloc.malloc_fn((dlen + (size_t)need_sep + nlen + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    if (dlen > 0) {
        memcpy(out, dir, dlen * sizeof(wchar_t));
    }
    if (need_sep) {
        out[dlen] = sep;
    }
    memcpy(out + dlen + (size_t)need_sep, name, (nlen + 1) * sizeof(wchar_t));
    return out;
}
#endif

/* Trim redundant trailing separators except root ("/", "\", "C:\") */
static void dg_dl_trim_root_a(char *s)
{
    size_t len = strlen(s);
    while (len > 1 && dg_dl_is_sep_a(s[len - 1])) {
        if (len == 3 && s[1] == ':') {
            break;
        }
        if (len == 2 && dg_dl_is_sep_a(s[0])) {
            break;
        }
        s[--len] = '\0';
    }
}

static void dg_dl_trim_root_w(wchar_t *s)
{
    size_t len = dg_dl_wlen(s);
    while (len > 1 && dg_dl_is_sep_w(s[len - 1])) {
        if (len == 3 && s[1] == (wchar_t)':') {
            break;
        }
        if (len == 2 && dg_dl_is_sep_w(s[0])) {
            break;
        }
        s[--len] = (wchar_t)0;
    }
}

static int dg_dl_strcmp_a(const char *a, const char *b, int icase)
{
    while (*a != '\0' && *b != '\0') {
        unsigned char ca = dg_dl_fold_a((unsigned char)*a, icase);
        unsigned char cb = dg_dl_fold_a((unsigned char)*b, icase);
        if (ca != cb) {
            return (ca < cb) ? -1 : 1;
        }
        a++;
        b++;
    }
    if (*a == '\0' && *b == '\0') {
        return 0;
    }
    return (*a == '\0') ? -1 : 1;
}

static int dg_dl_strcmp_w(const wchar_t *a, const wchar_t *b, int icase)
{
    while (*a != (wchar_t)0 && *b != (wchar_t)0) {
        unsigned long ca = dg_dl_fold_w(*a, icase);
        unsigned long cb = dg_dl_fold_w(*b, icase);
        if (ca != cb) {
            return (ca < cb) ? -1 : 1;
        }
        a++;
        b++;
    }
    if (*a == (wchar_t)0 && *b == (wchar_t)0) {
        return 0;
    }
    return (*a == (wchar_t)0) ? -1 : 1;
}

/* =========================================================================
 * Owned Per-Directory Item Buffers & Explicit Iterative Directory Stacks
 * ========================================================================= */

typedef struct dg_dl_item_a {
    char            *name_own;
    char            *full_own;
    dg_dirlist_entry meta;
} dg_dl_item_a;

typedef struct dg_dl_item_w {
    wchar_t           *name_own;
    wchar_t           *full_own;
    dg_dirlist_entry_w meta;
} dg_dl_item_w;

typedef struct dg_dl_frame_a {
    char  *path;
    size_t depth;
} dg_dl_frame_a;

typedef struct dg_dl_frame_w {
    wchar_t *path;
    size_t   depth;
} dg_dl_frame_w;

typedef struct dg_dl_stack_a {
    dg_dl_frame_a *data;
    size_t         len;
    size_t         cap;
} dg_dl_stack_a;

typedef struct dg_dl_stack_w {
    dg_dl_frame_w *data;
    size_t         len;
    size_t         cap;
} dg_dl_stack_w;

static int dg_dl_stack_push_a(dg_dl_stack_a *st, char *owned_path, size_t depth)
{
    if (st->len == st->cap) {
        size_t new_cap = (st->cap == 0) ? 16 : (st->cap * 2);
        dg_dl_frame_a *nd = (dg_dl_frame_a *)g_dg_alloc.realloc_fn(st->data, new_cap * sizeof(dg_dl_frame_a));
        if (nd == NULL) {
            g_dg_alloc.free_fn(owned_path);
            return 0;
        }
        st->data = nd;
        st->cap  = new_cap;
    }
    st->data[st->len].path  = owned_path;
    st->data[st->len].depth = depth;
    st->len++;
    return 1;
}

static void dg_dl_stack_free_a(dg_dl_stack_a *st)
{
    size_t i;
    for (i = 0; i < st->len; i++) {
        g_dg_alloc.free_fn(st->data[i].path);
    }
    g_dg_alloc.free_fn(st->data);
    st->data = NULL;
    st->len  = 0;
    st->cap  = 0;
}

static int dg_dl_stack_push_w(dg_dl_stack_w *st, wchar_t *owned_path, size_t depth)
{
    if (st->len == st->cap) {
        size_t new_cap = (st->cap == 0) ? 16 : (st->cap * 2);
        dg_dl_frame_w *nd = (dg_dl_frame_w *)g_dg_alloc.realloc_fn(st->data, new_cap * sizeof(dg_dl_frame_w));
        if (nd == NULL) {
            g_dg_alloc.free_fn(owned_path);
            return 0;
        }
        st->data = nd;
        st->cap  = new_cap;
    }
    st->data[st->len].path  = owned_path;
    st->data[st->len].depth = depth;
    st->len++;
    return 1;
}

static void dg_dl_stack_free_w(dg_dl_stack_w *st)
{
    size_t i;
    for (i = 0; i < st->len; i++) {
        g_dg_alloc.free_fn(st->data[i].path);
    }
    g_dg_alloc.free_fn(st->data);
    st->data = NULL;
    st->len  = 0;
    st->cap  = 0;
}

static void dg_dl_items_free_a(dg_dl_item_a *items, size_t count)
{
    size_t i;
    for (i = 0; i < count; i++) {
        g_dg_alloc.free_fn(items[i].name_own);
        g_dg_alloc.free_fn(items[i].full_own);
    }
    g_dg_alloc.free_fn(items);
}

static void dg_dl_items_free_w(dg_dl_item_w *items, size_t count)
{
    size_t i;
    for (i = 0; i < count; i++) {
        g_dg_alloc.free_fn(items[i].name_own);
        g_dg_alloc.free_fn(items[i].full_own);
    }
    g_dg_alloc.free_fn(items);
}

static int dg_dl_cmp_item_a(const void *a, const void *b, void *user_ctx)
{
    const dg_dl_item_a *ia = (const dg_dl_item_a *)a;
    const dg_dl_item_a *ib = (const dg_dl_item_a *)b;
    unsigned int flags = *(const unsigned int *)user_ctx;
    int icase = (flags & DG_DIRLIST_ICASE) ? 1 : 0;
    int c = 0;

    if (flags & DG_DIRLIST_DIRS_FIRST) {
        if (ia->meta.is_dir != ib->meta.is_dir) {
            return ia->meta.is_dir ? -1 : 1;
        }
    }

    if (flags & DG_DIRLIST_SORT_SIZE) {
        if (ia->meta.size < ib->meta.size) { c = -1; }
        else if (ia->meta.size > ib->meta.size) { c = 1; }
    } else if (flags & DG_DIRLIST_SORT_MTIME) {
        if (ia->meta.mtime_sec < ib->meta.mtime_sec) { c = -1; }
        else if (ia->meta.mtime_sec > ib->meta.mtime_sec) { c = 1; }
    }

    if (c == 0) {
        c = dg_dl_strcmp_a(ia->name_own, ib->name_own, icase);
    }
    if (flags & DG_DIRLIST_SORT_DESC) {
        c = -c;
    }
    return c;
}

static int dg_dl_cmp_item_w(const void *a, const void *b, void *user_ctx)
{
    const dg_dl_item_w *ia = (const dg_dl_item_w *)a;
    const dg_dl_item_w *ib = (const dg_dl_item_w *)b;
    unsigned int flags = *(const unsigned int *)user_ctx;
    int icase = (flags & DG_DIRLIST_ICASE) ? 1 : 0;
    int c = 0;

    if (flags & DG_DIRLIST_DIRS_FIRST) {
        if (ia->meta.is_dir != ib->meta.is_dir) {
            return ia->meta.is_dir ? -1 : 1;
        }
    }

    if (flags & DG_DIRLIST_SORT_SIZE) {
        if (ia->meta.size < ib->meta.size) { c = -1; }
        else if (ia->meta.size > ib->meta.size) { c = 1; }
    } else if (flags & DG_DIRLIST_SORT_MTIME) {
        if (ia->meta.mtime_sec < ib->meta.mtime_sec) { c = -1; }
        else if (ia->meta.mtime_sec > ib->meta.mtime_sec) { c = 1; }
    }

    if (c == 0) {
        c = dg_dl_strcmp_w(ia->name_own, ib->name_own, icase);
    }
    if (flags & DG_DIRLIST_SORT_DESC) {
        c = -c;
    }
    return c;
}

/* =========================================================================
 * Platform Backends: Win32 (FindFirstFileA / FindFirstFileW) vs POSIX
 * ========================================================================= */

#if defined(_WIN32) || defined(_WIN64)

static dg_dl_i64 dg_dl_filetime_to_unix(const FILETIME *ft)
{
    /* Windows epoch 1601-01-01 to Unix epoch 1970-01-01 = 11644473600 seconds */
    const dg_dl_u64 epoch_diff = ((dg_dl_u64)11644473UL * (dg_dl_u64)1000UL) + (dg_dl_u64)600UL;
    const dg_dl_u64 hi = (dg_dl_u64)(unsigned long)ft->dwHighDateTime;
    const dg_dl_u64 lo = (dg_dl_u64)(unsigned long)ft->dwLowDateTime;
    dg_dl_u64 ticks = ((hi << 16) << 16) | lo;
    dg_dl_u64 secs = ticks / (dg_dl_u64)10000000UL;
    if (secs < epoch_diff) {
        return 0;
    }
    return (dg_dl_i64)(secs - epoch_diff);
}

static int dg_dl_has_exec_ext_a(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (dot == NULL) {
        return 0;
    }
    return (dg_dl_strcmp_a(dot, ".exe", 1) == 0 ||
            dg_dl_strcmp_a(dot, ".bat", 1) == 0 ||
            dg_dl_strcmp_a(dot, ".cmd", 1) == 0 ||
            dg_dl_strcmp_a(dot, ".com", 1) == 0) ? 1 : 0;
}

static int dg_dl_has_exec_ext_w(const wchar_t *name)
{
    const wchar_t *p = name;
    const wchar_t *dot = NULL;
    while (*p != (wchar_t)0) {
        if (*p == (wchar_t)'.') {
            dot = p;
        }
        p++;
    }
    if (dot == NULL) {
        return 0;
    }
    return (dg_dl_strcmp_w(dot, L".exe", 1) == 0 ||
            dg_dl_strcmp_w(dot, L".bat", 1) == 0 ||
            dg_dl_strcmp_w(dot, L".cmd", 1) == 0 ||
            dg_dl_strcmp_w(dot, L".com", 1) == 0) ? 1 : 0;
}

static unsigned int dg_dl_win_synth_mode(DWORD attrs, int is_exec)
{
    unsigned int perm = (attrs & FILE_ATTRIBUTE_READONLY) ? 0444U : 0644U;
    if (attrs & FILE_ATTRIBUTE_REPARSE_POINT) {
        return 0120777U;
    }
    if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
        return 0040000U | perm | 0111U;
    }
    if (is_exec) {
        perm |= 0111U;
    }
    return 0100000U | perm;
}

/* Build Win32 extended-length search pattern: \\?\X:\...\* or \\?\UNC\srv\share\...\* */
static wchar_t *dg_dl_win_search_w(const wchar_t *dir)
{
    size_t len = dg_dl_wlen(dir);
    int has_sep = (len > 0 && dg_dl_is_sep_w(dir[len - 1])) ? 1 : 0;
    int is_ext = (len >= 4 && dir[0] == L'\\' && dir[1] == L'\\' &&
                  (dir[2] == L'?' || dir[2] == L'.') && dir[3] == L'\\') ? 1 : 0;
    int is_unc = (!is_ext && len >= 3 &&
                  dg_dl_is_sep_w(dir[0]) && dg_dl_is_sep_w(dir[1]) &&
                  !dg_dl_is_sep_w(dir[2])) ? 1 : 0;
    int is_drv = (!is_ext && !is_unc && len >= 3 &&
                  ((dir[0] >= L'A' && dir[0] <= L'Z') || (dir[0] >= L'a' && dir[0] <= L'z')) &&
                  dir[1] == L':' && dg_dl_is_sep_w(dir[2])) ? 1 : 0;
    size_t extra = is_unc ? 6 : (is_drv ? 4 : 0);
    wchar_t *out = (wchar_t *)g_dg_alloc.malloc_fn((len + extra + (has_sep ? 0 : 1) + 2) * sizeof(wchar_t));
    size_t pos = 0;
    size_t i;

    if (out == NULL) {
        return NULL;
    }
    if (is_unc) {
        out[pos++] = L'\\'; out[pos++] = L'\\'; out[pos++] = L'?'; out[pos++] = L'\\';
        out[pos++] = L'U';  out[pos++] = L'N';  out[pos++] = L'C'; out[pos++] = L'\\';
        for (i = 2; i < len; i++) {
            out[pos++] = (dir[i] == L'/') ? L'\\' : dir[i];
        }
    } else if (is_drv) {
        out[pos++] = L'\\'; out[pos++] = L'\\'; out[pos++] = L'?'; out[pos++] = L'\\';
        for (i = 0; i < len; i++) {
            out[pos++] = (dir[i] == L'/') ? L'\\' : dir[i];
        }
    } else {
        for (i = 0; i < len; i++) {
            out[pos++] = (dir[i] == L'/') ? L'\\' : dir[i];
        }
    }
    if (!has_sep && pos > 0) {
        out[pos++] = L'\\';
    }
    out[pos++] = L'*';
    out[pos]   = (wchar_t)0;
    return out;
}

static char *dg_dl_win_search_a(const char *dir)
{
    size_t len = strlen(dir);
    int has_sep = (len > 0 && dg_dl_is_sep_a(dir[len - 1])) ? 1 : 0;
    char *out = (char *)g_dg_alloc.malloc_fn(len + (has_sep ? 0 : 1) + 2);
    size_t pos = 0;
    size_t i;

    if (out == NULL) {
        return NULL;
    }
    for (i = 0; i < len; i++) {
        out[pos++] = (dir[i] == '/') ? '\\' : dir[i];
    }
    if (!has_sep && pos > 0) {
        out[pos++] = '\\';
    }
    out[pos++] = '*';
    out[pos]   = '\0';
    return out;
}

static int dg_dl_read_dir_a(const char *dir_path,
                            size_t depth,
                            unsigned int flags,
                            dg_dl_item_a **out_items,
                            size_t *out_count,
                            int *out_os_err)
{
    char *search = dg_dl_win_search_a(dir_path);
    WIN32_FIND_DATAA fd;
    HANDLE h;
    dg_dl_item_a *items = NULL;
    size_t count = 0;
    size_t cap = 0;

    *out_items = NULL;
    *out_count = 0;
    *out_os_err = 0;

    if (search == NULL) {
        *out_os_err = ENOMEM;
        return -1;
    }

    h = FindFirstFileA(search, &fd);
    g_dg_alloc.free_fn(search);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_NO_MORE_FILES) {
            return 1; /* Empty directory */
        }
        *out_os_err = (int)err;
        return 0;
    }

    do {
        const char *name = fd.cFileName;
        int is_hidden;
        int is_dir;
        int is_symlink;
        dg_dl_item_a *it;

        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
            continue;
        }
        is_hidden = ((fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0 ||
                     name[0] == '.') ? 1 : 0;
        if (is_hidden && !(flags & DG_DIRLIST_SHOW_HIDDEN)) {
            continue;
        }

        if (count == cap) {
            size_t new_cap = (cap == 0) ? 32 : (cap * 2);
            dg_dl_item_a *ni = (dg_dl_item_a *)g_dg_alloc.realloc_fn(items, new_cap * sizeof(dg_dl_item_a));
            if (ni == NULL) {
                FindClose(h);
                dg_dl_items_free_a(items, count);
                *out_os_err = ENOMEM;
                return -1;
            }
            items = ni;
            cap   = new_cap;
        }

        it = &items[count];
        memset(it, 0, sizeof(*it));
        it->name_own = dg_dl_strdup_a(name);
        it->full_own = dg_dl_join_a(dir_path, name, '\\');
        if (it->name_own == NULL || it->full_own == NULL) {
            g_dg_alloc.free_fn(it->name_own);
            g_dg_alloc.free_fn(it->full_own);
            FindClose(h);
            dg_dl_items_free_a(items, count);
            *out_os_err = ENOMEM;
            return -1;
        }

        is_dir     = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
        is_symlink = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? 1 : 0;

        it->meta.name        = it->name_own;
        it->meta.full_path   = it->full_own;
        it->meta.dir_path    = dir_path;
        it->meta.depth       = depth;
        it->meta.size        = is_dir ? (dg_dl_u64)0 :
                               ((((dg_dl_u64)(unsigned long)fd.nFileSizeHigh << 16) << 16) |
                                (dg_dl_u64)(unsigned long)fd.nFileSizeLow);
        it->meta.mtime_sec   = dg_dl_filetime_to_unix(&fd.ftLastWriteTime);
        it->meta.ctime_sec   = dg_dl_filetime_to_unix(&fd.ftCreationTime);
        it->meta.atime_sec   = dg_dl_filetime_to_unix(&fd.ftLastAccessTime);
        it->meta.attrs       = (unsigned int)fd.dwFileAttributes;
        it->meta.mode        = dg_dl_win_synth_mode(fd.dwFileAttributes, dg_dl_has_exec_ext_a(name));
        it->meta.is_dir      = is_dir;
        it->meta.is_file     = (!is_dir) ? 1 : 0;
        it->meta.is_symlink  = is_symlink;
        it->meta.is_hidden   = is_hidden;
        it->meta.is_readonly = (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 1 : 0;
        count++;
    } while (FindNextFileA(h, &fd) != 0);

    FindClose(h);
    *out_items = items;
    *out_count = count;
    return 1;
}

static int dg_dl_read_dir_w(const wchar_t *dir_path,
                            size_t depth,
                            unsigned int flags,
                            dg_dl_item_w **out_items,
                            size_t *out_count,
                            int *out_os_err)
{
    wchar_t *search = dg_dl_win_search_w(dir_path);
    WIN32_FIND_DATAW fd;
    HANDLE h;
    dg_dl_item_w *items = NULL;
    size_t count = 0;
    size_t cap = 0;

    *out_items = NULL;
    *out_count = 0;
    *out_os_err = 0;

    if (search == NULL) {
        *out_os_err = ENOMEM;
        return -1;
    }

    h = FindFirstFileW(search, &fd);
    g_dg_alloc.free_fn(search);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_NO_MORE_FILES) {
            return 1;
        }
        *out_os_err = (int)err;
        return 0;
    }

    do {
        const wchar_t *name = fd.cFileName;
        int is_hidden;
        int is_dir;
        int is_symlink;
        dg_dl_item_w *it;

        if ((name[0] == L'.' && name[1] == L'\0') ||
            (name[0] == L'.' && name[1] == L'.' && name[2] == L'\0')) {
            continue;
        }
        is_hidden = ((fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0 ||
                     name[0] == L'.') ? 1 : 0;
        if (is_hidden && !(flags & DG_DIRLIST_SHOW_HIDDEN)) {
            continue;
        }

        if (count == cap) {
            size_t new_cap = (cap == 0) ? 32 : (cap * 2);
            dg_dl_item_w *ni = (dg_dl_item_w *)g_dg_alloc.realloc_fn(items, new_cap * sizeof(dg_dl_item_w));
            if (ni == NULL) {
                FindClose(h);
                dg_dl_items_free_w(items, count);
                *out_os_err = ENOMEM;
                return -1;
            }
            items = ni;
            cap   = new_cap;
        }

        it = &items[count];
        memset(it, 0, sizeof(*it));
        it->name_own = dg_dl_strdup_w(name);
        it->full_own = dg_dl_join_w(dir_path, name, L'\\');
        if (it->name_own == NULL || it->full_own == NULL) {
            g_dg_alloc.free_fn(it->name_own);
            g_dg_alloc.free_fn(it->full_own);
            FindClose(h);
            dg_dl_items_free_w(items, count);
            *out_os_err = ENOMEM;
            return -1;
        }

        is_dir     = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
        is_symlink = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ? 1 : 0;

        it->meta.name        = it->name_own;
        it->meta.full_path   = it->full_own;
        it->meta.dir_path    = dir_path;
        it->meta.depth       = depth;
        it->meta.size        = is_dir ? (dg_dl_u64)0 :
                               ((((dg_dl_u64)(unsigned long)fd.nFileSizeHigh << 16) << 16) |
                                (dg_dl_u64)(unsigned long)fd.nFileSizeLow);
        it->meta.mtime_sec   = dg_dl_filetime_to_unix(&fd.ftLastWriteTime);
        it->meta.ctime_sec   = dg_dl_filetime_to_unix(&fd.ftCreationTime);
        it->meta.atime_sec   = dg_dl_filetime_to_unix(&fd.ftLastAccessTime);
        it->meta.attrs       = (unsigned int)fd.dwFileAttributes;
        it->meta.mode        = dg_dl_win_synth_mode(fd.dwFileAttributes, dg_dl_has_exec_ext_w(name));
        it->meta.is_dir      = is_dir;
        it->meta.is_file     = (!is_dir) ? 1 : 0;
        it->meta.is_symlink  = is_symlink;
        it->meta.is_hidden   = is_hidden;
        it->meta.is_readonly = (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 1 : 0;
        count++;
    } while (FindNextFileW(h, &fd) != 0);

    FindClose(h);
    *out_items = items;
    *out_count = count;
    return 1;
}

#else /* POSIX (Linux, macOS, BSD) */

static char *dg_dl_wide_to_utf8(const wchar_t *ws)
{
    size_t len = dg_dl_wlen(ws);
    char *out = (char *)g_dg_alloc.malloc_fn((len * 4) + 1);
    size_t i;
    size_t pos = 0;

    if (out == NULL) {
        return NULL;
    }
    for (i = 0; i < len; i++) {
        unsigned long cp = (unsigned long)(unsigned int)ws[i];
        if (cp < 0x80UL) {
            out[pos++] = (char)cp;
        } else if (cp < 0x800UL) {
            out[pos++] = (char)(0xC0UL | (cp >> 6));
            out[pos++] = (char)(0x80UL | (cp & 0x3FUL));
        } else if (cp < 0x10000UL) {
            out[pos++] = (char)(0xE0UL | (cp >> 12));
            out[pos++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
            out[pos++] = (char)(0x80UL | (cp & 0x3FUL));
        } else if (cp <= 0x10FFFFUL) {
            out[pos++] = (char)(0xF0UL | (cp >> 18));
            out[pos++] = (char)(0x80UL | ((cp >> 12) & 0x3FUL));
            out[pos++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
            out[pos++] = (char)(0x80UL | (cp & 0x3FUL));
        } else {
            out[pos++] = '?';
        }
    }
    out[pos] = '\0';
    return out;
}

static wchar_t *dg_dl_utf8_to_wide(const char *s)
{
    size_t len = strlen(s);
    wchar_t *out = (wchar_t *)g_dg_alloc.malloc_fn((len + 1) * sizeof(wchar_t));
    size_t i = 0;
    size_t pos = 0;

    if (out == NULL) {
        return NULL;
    }
    while (i < len) {
        unsigned char c = (unsigned char)s[i];
        unsigned long cp;
        if (c < 0x80U) {
            cp = c;
            i += 1;
        } else if ((c & 0xE0U) == 0xC0U && i + 1 < len) {
            cp = ((unsigned long)(c & 0x1FU) << 6) |
                 (unsigned long)((unsigned char)s[i + 1] & 0x3FU);
            i += 2;
        } else if ((c & 0xF0U) == 0xE0U && i + 2 < len) {
            cp = ((unsigned long)(c & 0x0FU) << 12) |
                 ((unsigned long)((unsigned char)s[i + 1] & 0x3FU) << 6) |
                 (unsigned long)((unsigned char)s[i + 2] & 0x3FU);
            i += 3;
        } else if ((c & 0xF8U) == 0xF0U && i + 3 < len) {
            cp = ((unsigned long)(c & 0x07U) << 18) |
                 ((unsigned long)((unsigned char)s[i + 1] & 0x3FU) << 12) |
                 ((unsigned long)((unsigned char)s[i + 2] & 0x3FU) << 6) |
                 (unsigned long)((unsigned char)s[i + 3] & 0x3FU);
            i += 4;
        } else {
            cp = (unsigned long)'?';
            i += 1;
        }
        out[pos++] = (wchar_t)cp;
    }
    out[pos] = (wchar_t)0;
    return out;
}

static int dg_dl_read_dir_a(const char *dir_path,
                            size_t depth,
                            unsigned int flags,
                            dg_dl_item_a **out_items,
                            size_t *out_count,
                            int *out_os_err)
{
    DIR *dp;
    struct dirent *de;
    dg_dl_item_a *items = NULL;
    size_t count = 0;
    size_t cap = 0;

    *out_items = NULL;
    *out_count = 0;
    *out_os_err = 0;

    dp = opendir(dir_path);
    if (dp == NULL) {
        *out_os_err = errno;
        return 0;
    }

    while ((de = readdir(dp)) != NULL) {
        const char *name = de->d_name;
        int is_hidden;
        dg_dl_item_a *it;
        struct stat st;
        struct stat lst;
        int have_st = 0;
        int is_symlink = 0;
        int is_dir = 0;
        int is_file = 0;

        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
            continue;
        }
        is_hidden = (name[0] == '.') ? 1 : 0;
        if (is_hidden && !(flags & DG_DIRLIST_SHOW_HIDDEN)) {
            continue;
        }

        if (count == cap) {
            size_t new_cap = (cap == 0) ? 32 : (cap * 2);
            dg_dl_item_a *ni = (dg_dl_item_a *)g_dg_alloc.realloc_fn(items, new_cap * sizeof(dg_dl_item_a));
            if (ni == NULL) {
                closedir(dp);
                dg_dl_items_free_a(items, count);
                *out_os_err = ENOMEM;
                return -1;
            }
            items = ni;
            cap   = new_cap;
        }

        it = &items[count];
        memset(it, 0, sizeof(*it));
        it->name_own = dg_dl_strdup_a(name);
        it->full_own = dg_dl_join_a(dir_path, name, '/');
        if (it->name_own == NULL || it->full_own == NULL) {
            g_dg_alloc.free_fn(it->name_own);
            g_dg_alloc.free_fn(it->full_own);
            closedir(dp);
            dg_dl_items_free_a(items, count);
            *out_os_err = ENOMEM;
            return -1;
        }

        if (lstat(it->full_own, &lst) == 0) {
            is_symlink = S_ISLNK(lst.st_mode) ? 1 : 0;
            if (is_symlink && (flags & DG_DIRLIST_FOLLOW_LINKS) &&
                stat(it->full_own, &st) == 0) {
                have_st = 1;
            } else {
                st = lst;
                have_st = 1;
            }
        }

        if (have_st) {
            is_dir  = S_ISDIR(st.st_mode) ? 1 : 0;
            is_file = S_ISREG(st.st_mode) ? 1 : 0;
            it->meta.size        = is_dir ? (dg_dl_u64)0 : (dg_dl_u64)st.st_size;
            it->meta.mtime_sec   = (dg_dl_i64)st.st_mtime;
            it->meta.ctime_sec   = (dg_dl_i64)st.st_ctime;
            it->meta.atime_sec   = (dg_dl_i64)st.st_atime;
            it->meta.mode        = (unsigned int)st.st_mode;
            it->meta.is_readonly = ((st.st_mode & 0222U) == 0) ? 1 : 0;
        }

        it->meta.name       = it->name_own;
        it->meta.full_path  = it->full_own;
        it->meta.dir_path   = dir_path;
        it->meta.depth      = depth;
        it->meta.attrs      = 0U;
        it->meta.is_dir     = is_dir;
        it->meta.is_file    = is_file;
        it->meta.is_symlink = is_symlink;
        it->meta.is_hidden  = is_hidden;
        count++;
    }

    closedir(dp);
    *out_items = items;
    *out_count = count;
    return 1;
}

static int dg_dl_read_dir_w(const wchar_t *dir_path,
                            size_t depth,
                            unsigned int flags,
                            dg_dl_item_w **out_items,
                            size_t *out_count,
                            int *out_os_err)
{
    char *dir_u8 = dg_dl_wide_to_utf8(dir_path);
    dg_dl_item_a *items_a = NULL;
    size_t count_a = 0;
    dg_dl_item_w *items_w = NULL;
    size_t i;
    int rc;

    *out_items = NULL;
    *out_count = 0;
    *out_os_err = 0;

    if (dir_u8 == NULL) {
        *out_os_err = ENOMEM;
        return -1;
    }

    rc = dg_dl_read_dir_a(dir_u8, depth, flags, &items_a, &count_a, out_os_err);
    g_dg_alloc.free_fn(dir_u8);
    if (rc <= 0 || count_a == 0) {
        dg_dl_items_free_a(items_a, count_a);
        return rc;
    }

    items_w = (dg_dl_item_w *)g_dg_alloc.malloc_fn(count_a * sizeof(dg_dl_item_w));
    if (items_w == NULL) {
        dg_dl_items_free_a(items_a, count_a);
        *out_os_err = ENOMEM;
        return -1;
    }

    for (i = 0; i < count_a; i++) {
        memset(&items_w[i], 0, sizeof(items_w[i]));
        items_w[i].name_own = dg_dl_utf8_to_wide(items_a[i].name_own);
        items_w[i].full_own = dg_dl_utf8_to_wide(items_a[i].full_own);
        if (items_w[i].name_own == NULL || items_w[i].full_own == NULL) {
            g_dg_alloc.free_fn(items_w[i].name_own);
            g_dg_alloc.free_fn(items_w[i].full_own);
            dg_dl_items_free_w(items_w, i);
            dg_dl_items_free_a(items_a, count_a);
            *out_os_err = ENOMEM;
            return -1;
        }
        items_w[i].meta.name        = items_w[i].name_own;
        items_w[i].meta.full_path   = items_w[i].full_own;
        items_w[i].meta.dir_path    = dir_path;
        items_w[i].meta.depth       = items_a[i].meta.depth;
        items_w[i].meta.size        = items_a[i].meta.size;
        items_w[i].meta.mtime_sec   = items_a[i].meta.mtime_sec;
        items_w[i].meta.ctime_sec   = items_a[i].meta.ctime_sec;
        items_w[i].meta.atime_sec   = items_a[i].meta.atime_sec;
        items_w[i].meta.mode        = items_a[i].meta.mode;
        items_w[i].meta.attrs       = items_a[i].meta.attrs;
        items_w[i].meta.is_dir      = items_a[i].meta.is_dir;
        items_w[i].meta.is_file     = items_a[i].meta.is_file;
        items_w[i].meta.is_symlink  = items_a[i].meta.is_symlink;
        items_w[i].meta.is_hidden   = items_a[i].meta.is_hidden;
        items_w[i].meta.is_readonly = items_a[i].meta.is_readonly;
    }

    dg_dl_items_free_a(items_a, count_a);
    *out_items = items_w;
    *out_count = count_a;
    return 1;
}

#endif /* _WIN32 vs POSIX */

/* =========================================================================
 * Core Iterative Traversal Engines (Narrow & Wide)
 * ========================================================================= */

int EXPORT dg_dirlist_scan(const char *root_dir,
                           const dg_dirlist_options *opts,
                           dg_dirlist_stats *out_stats)
{
    dg_dirlist_options def_opts;
    dg_dirlist_stats stats;
    dg_dl_stack_a stack;
    char *root_copy;
    unsigned int flags;
    int icase;
    int want_sort;
    int ok = 1;

    if (out_stats != NULL) {
        memset(out_stats, 0, sizeof(*out_stats));
    }
    if (root_dir == NULL || root_dir[0] == '\0') {
        return 0;
    }

    if (opts == NULL) {
        dg_dirlist_options_init(&def_opts);
        opts = &def_opts;
    }

    memset(&stats, 0, sizeof(stats));
    memset(&stack, 0, sizeof(stack));

    root_copy = dg_dl_strdup_a(root_dir);
    if (root_copy == NULL) {
        return 0;
    }
    dg_dl_trim_root_a(root_copy);

    if (!dg_dl_stack_push_a(&stack, root_copy, 0)) {
        return 0;
    }

    flags     = opts->flags;
    icase     = (flags & DG_DIRLIST_ICASE) ? 1 : 0;
    want_sort = (flags & (DG_DIRLIST_SORT_NAME | DG_DIRLIST_SORT_SIZE |
                          DG_DIRLIST_SORT_MTIME | DG_DIRLIST_DIRS_FIRST)) ? 1 : 0;

    while (stack.len > 0) {
        char *cur_dir;
        size_t cur_depth;
        dg_dl_item_a *items = NULL;
        size_t count = 0;
        int os_err = 0;
        int rrc;
        size_t i;
        size_t push_base;

        stack.len--;
        cur_dir   = stack.data[stack.len].path;
        cur_depth = stack.data[stack.len].depth;

        rrc = dg_dl_read_dir_a(cur_dir, cur_depth, flags, &items, &count, &os_err);
        if (rrc < 0) {
            /* Fatal OOM */
            g_dg_alloc.free_fn(cur_dir);
            ok = 0;
            break;
        }
        if (rrc == 0) {
            stats.errors++;
            if (opts->on_error != NULL) {
                int erc = opts->on_error(cur_dir, os_err, opts->user_ctx);
                if (erc == DG_DIRLIST_STOP) {
                    stats.aborted = 1;
                    g_dg_alloc.free_fn(cur_dir);
                    break;
                }
            }
            if (cur_depth == 0 && stats.dirs_visited == 0) {
                g_dg_alloc.free_fn(cur_dir);
                ok = 0;
                break;
            }
            g_dg_alloc.free_fn(cur_dir);
            continue;
        }

        stats.dirs_visited++;

        if (want_sort && count > 1) {
            dg_qsort(items, count, sizeof(dg_dl_item_a), dg_dl_cmp_item_a, &flags);
        }

        push_base = stack.len;

        for (i = 0; i < count; i++) {
            dg_dl_item_a *it = &items[i];

            if (it->meta.is_dir) {
                int dir_matches = 1;
                int descend = 0;
                int cb_rc = DG_DIRLIST_CONTINUE;

                if ((flags & DG_DIRLIST_MATCH_DIRS) && opts->pattern != NULL) {
                    dir_matches = dg_dirlist_match(opts->pattern, it->name_own, icase);
                }

                if (dir_matches) {
                    stats.dirs_matched++;
                    if (opts->on_dir != NULL) {
                        cb_rc = opts->on_dir(&it->meta, opts->user_ctx);
                        if (cb_rc == DG_DIRLIST_STOP) {
                            stats.aborted = 1;
                            break;
                        }
                    }
                }

                if (cb_rc != DG_DIRLIST_SKIP_DIR && (flags & DG_DIRLIST_RECURSIVE)) {
                    if (!it->meta.is_symlink || (flags & DG_DIRLIST_FOLLOW_LINKS)) {
                        if (opts->max_depth == 0 || (cur_depth + 1) < opts->max_depth) {
                            descend = 1;
                        }
                    }
                }

                if (descend) {
                    char *sub = dg_dl_strdup_a(it->full_own);
                    if (sub == NULL || !dg_dl_stack_push_a(&stack, sub, cur_depth + 1)) {
                        ok = 0;
                        break;
                    }
                }
            } else {
                if (opts->pattern != NULL &&
                    !dg_dirlist_match(opts->pattern, it->name_own, icase)) {
                    continue;
                }
                stats.files_matched++;
                stats.total_bytes += it->meta.size;
                if (opts->on_file != NULL) {
                    int cb_rc = opts->on_file(&it->meta, opts->user_ctx);
                    if (cb_rc == DG_DIRLIST_STOP) {
                        stats.aborted = 1;
                        break;
                    }
                }
            }
        }

        /* Reverse newly pushed child directories so LIFO pop visits them in forward order */
        if (ok && !stats.aborted && stack.len > push_base + 1) {
            size_t lo = push_base;
            size_t hi = stack.len - 1;
            while (lo < hi) {
                dg_dl_frame_a tmp = stack.data[lo];
                stack.data[lo] = stack.data[hi];
                stack.data[hi] = tmp;
                lo++;
                hi--;
            }
        }

        dg_dl_items_free_a(items, count);
        g_dg_alloc.free_fn(cur_dir);

        if (!ok || stats.aborted) {
            break;
        }
    }

    dg_dl_stack_free_a(&stack);
    if (out_stats != NULL) {
        *out_stats = stats;
    }
    return ok;
}

int EXPORT dg_dirlist_scan_w(const wchar_t *root_dir,
                             const dg_dirlist_options_w *opts,
                             dg_dirlist_stats *out_stats)
{
    dg_dirlist_options_w def_opts;
    dg_dirlist_stats stats;
    dg_dl_stack_w stack;
    wchar_t *root_copy;
    unsigned int flags;
    int icase;
    int want_sort;
    int ok = 1;

    if (out_stats != NULL) {
        memset(out_stats, 0, sizeof(*out_stats));
    }
    if (root_dir == NULL || root_dir[0] == (wchar_t)0) {
        return 0;
    }

    if (opts == NULL) {
        dg_dirlist_options_init_w(&def_opts);
        opts = &def_opts;
    }

    memset(&stats, 0, sizeof(stats));
    memset(&stack, 0, sizeof(stack));

    root_copy = dg_dl_strdup_w(root_dir);
    if (root_copy == NULL) {
        return 0;
    }
    dg_dl_trim_root_w(root_copy);

    if (!dg_dl_stack_push_w(&stack, root_copy, 0)) {
        return 0;
    }

    flags     = opts->flags;
    icase     = (flags & DG_DIRLIST_ICASE) ? 1 : 0;
    want_sort = (flags & (DG_DIRLIST_SORT_NAME | DG_DIRLIST_SORT_SIZE |
                          DG_DIRLIST_SORT_MTIME | DG_DIRLIST_DIRS_FIRST)) ? 1 : 0;

    while (stack.len > 0) {
        wchar_t *cur_dir;
        size_t cur_depth;
        dg_dl_item_w *items = NULL;
        size_t count = 0;
        int os_err = 0;
        int rrc;
        size_t i;
        size_t push_base;

        stack.len--;
        cur_dir   = stack.data[stack.len].path;
        cur_depth = stack.data[stack.len].depth;

        rrc = dg_dl_read_dir_w(cur_dir, cur_depth, flags, &items, &count, &os_err);
        if (rrc < 0) {
            g_dg_alloc.free_fn(cur_dir);
            ok = 0;
            break;
        }
        if (rrc == 0) {
            stats.errors++;
            if (opts->on_error != NULL) {
                int erc = opts->on_error(cur_dir, os_err, opts->user_ctx);
                if (erc == DG_DIRLIST_STOP) {
                    stats.aborted = 1;
                    g_dg_alloc.free_fn(cur_dir);
                    break;
                }
            }
            if (cur_depth == 0 && stats.dirs_visited == 0) {
                g_dg_alloc.free_fn(cur_dir);
                ok = 0;
                break;
            }
            g_dg_alloc.free_fn(cur_dir);
            continue;
        }

        stats.dirs_visited++;

        if (want_sort && count > 1) {
            dg_qsort(items, count, sizeof(dg_dl_item_w), dg_dl_cmp_item_w, &flags);
        }

        push_base = stack.len;

        for (i = 0; i < count; i++) {
            dg_dl_item_w *it = &items[i];

            if (it->meta.is_dir) {
                int dir_matches = 1;
                int descend = 0;
                int cb_rc = DG_DIRLIST_CONTINUE;

                if ((flags & DG_DIRLIST_MATCH_DIRS) && opts->pattern != NULL) {
                    dir_matches = dg_dirlist_match_w(opts->pattern, it->name_own, icase);
                }

                if (dir_matches) {
                    stats.dirs_matched++;
                    if (opts->on_dir != NULL) {
                        cb_rc = opts->on_dir(&it->meta, opts->user_ctx);
                        if (cb_rc == DG_DIRLIST_STOP) {
                            stats.aborted = 1;
                            break;
                        }
                    }
                }

                if (cb_rc != DG_DIRLIST_SKIP_DIR && (flags & DG_DIRLIST_RECURSIVE)) {
                    if (!it->meta.is_symlink || (flags & DG_DIRLIST_FOLLOW_LINKS)) {
                        if (opts->max_depth == 0 || (cur_depth + 1) < opts->max_depth) {
                            descend = 1;
                        }
                    }
                }

                if (descend) {
                    wchar_t *sub = dg_dl_strdup_w(it->full_own);
                    if (sub == NULL || !dg_dl_stack_push_w(&stack, sub, cur_depth + 1)) {
                        ok = 0;
                        break;
                    }
                }
            } else {
                if (opts->pattern != NULL &&
                    !dg_dirlist_match_w(opts->pattern, it->name_own, icase)) {
                    continue;
                }
                stats.files_matched++;
                stats.total_bytes += it->meta.size;
                if (opts->on_file != NULL) {
                    int cb_rc = opts->on_file(&it->meta, opts->user_ctx);
                    if (cb_rc == DG_DIRLIST_STOP) {
                        stats.aborted = 1;
                        break;
                    }
                }
            }
        }

        if (ok && !stats.aborted && stack.len > push_base + 1) {
            size_t lo = push_base;
            size_t hi = stack.len - 1;
            while (lo < hi) {
                dg_dl_frame_w tmp = stack.data[lo];
                stack.data[lo] = stack.data[hi];
                stack.data[hi] = tmp;
                lo++;
                hi--;
            }
        }

        dg_dl_items_free_w(items, count);
        g_dg_alloc.free_fn(cur_dir);

        if (!ok || stats.aborted) {
            break;
        }
    }

    dg_dl_stack_free_w(&stack);
    if (out_stats != NULL) {
        *out_stats = stats;
    }
    return ok;
}

int EXPORT dg_dirlist_list(const char *root_dir,
                           const char *pattern,
                           unsigned int flags,
                           dg_dirlist_on_directory_found on_dir,
                           dg_dirlist_on_file_found on_file,
                           void *user_ctx)
{
    dg_dirlist_options opts;
    dg_dirlist_options_init(&opts);
    opts.flags    = flags;
    opts.pattern  = pattern;
    opts.on_dir   = on_dir;
    opts.on_file  = on_file;
    opts.user_ctx = user_ctx;
    return dg_dirlist_scan(root_dir, &opts, NULL);
}

int EXPORT dg_dirlist_list_w(const wchar_t *root_dir,
                             const wchar_t *pattern,
                             unsigned int flags,
                             dg_dirlist_on_directory_found_w on_dir,
                             dg_dirlist_on_file_found_w on_file,
                             void *user_ctx)
{
    dg_dirlist_options_w opts;
    dg_dirlist_options_init_w(&opts);
    opts.flags    = flags;
    opts.pattern  = pattern;
    opts.on_dir   = on_dir;
    opts.on_file  = on_file;
    opts.user_ctx = user_ctx;
    return dg_dirlist_scan_w(root_dir, &opts, NULL);
}
