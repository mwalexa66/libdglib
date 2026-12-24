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
 * @file dgpath.c
 * @brief Portable strict ANSI C89 Delphi @c TPath-style path & filesystem toolkit.
 *
 * All heap-allocated strings returned by this module are allocated with
 * standard @c malloc() and released with standard @c free().
 */

#if !defined(_WIN32) && !defined(_WIN64)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  include <sys/types.h>
#  include <sys/stat.h>
#  include <dirent.h>
#  include <unistd.h>
#  include <pwd.h>
#endif

#include "libdglib.h"
#include "dgpath.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

/****************************************************************************
 * Pure ANSI C89 string & wide-string allocation helpers (plain malloc/free)
 ****************************************************************************/
static char dg_eff_sep(char sep)
{
    return (sep != '\0') ? sep : DG_PATH_SEP;
}

static wchar_t dg_eff_sep_w(wchar_t sep)
{
    return (sep != (wchar_t)0) ? sep : DG_PATH_SEP_W;
}

static size_t dg_p_wcslen(const wchar_t *s)
{
    size_t n = 0;
    if (s == NULL) {
        return 0;
    }
    while (s[n] != (wchar_t)0) {
        n++;
    }
    return n;
}

static char *dg_p_strndup(const char *s, size_t n)
{
    char *out;
    if (n == (size_t)-1) {
        return NULL;
    }
    out = (char *)g_dg_alloc.malloc_fn(n + 1);
    if (out != NULL) {
        if (n > 0 && s != NULL) {
            memcpy(out, s, n);
        }
        out[n] = '\0';
    }
    return out;
}

static wchar_t *dg_p_wcsndup(const wchar_t *s, size_t n)
{
    wchar_t *out;
    if (n > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    out = (wchar_t *)g_dg_alloc.malloc_fn((n + 1) * sizeof(wchar_t));
    if (out != NULL) {
        if (n > 0 && s != NULL) {
            memcpy(out, s, n * sizeof(wchar_t));
        }
        out[n] = (wchar_t)0;
    }
    return out;
}

static int dg_is_ascii_alpha(int c)
{
    return ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) ? 1 : 0;
}

static int dg_is_unc_word_a(char a, char b, char c)
{
    return ((a == 'U' || a == 'u') &&
            (b == 'N' || b == 'n') &&
            (c == 'C' || c == 'c')) ? 1 : 0;
}

static int dg_is_unc_word_w(wchar_t a, wchar_t b, wchar_t c)
{
    return ((a == (wchar_t)'U' || a == (wchar_t)'u') &&
            (b == (wchar_t)'N' || b == (wchar_t)'n') &&
            (c == (wchar_t)'C' || c == (wchar_t)'c')) ? 1 : 0;
}

/*
 * Return root prefix length:
 *   "\\?\UNC\server\share\" -> length through share (and trailing sep if present)
 *   "\\?\C:\" or "\\.\C:\"  -> 7 (or device prefix)
 *   "\\server\share\"       -> length through share (when sep == '\\')
 *   "C:\"                   -> 3
 *   "/" or "\"              -> 1
 *   relative                -> 0
 */
static size_t dg_root_len_a(const char *p, size_t len, char sep)
{
    size_t i;

    if (sep == '\\' && len >= 4 && p[0] == '\\' && p[1] == '\\' &&
        (p[2] == '?' || p[2] == '.') && p[3] == '\\') {
        /* Extended-length UNC: \\?\UNC\server\share[\] */
        if (p[2] == '?' && len >= 8 &&
            dg_is_unc_word_a(p[4], p[5], p[6]) && p[7] == '\\') {
            i = 8;
            while (i < len && p[i] != '\\') {
                i++;
            }
            if (i > 8 && i < len && p[i] == '\\') {
                i++;
                while (i < len && p[i] != '\\') {
                    i++;
                }
                if (i < len && p[i] == '\\') {
                    i++;
                }
            }
            return i;
        }
        /* Extended-length drive: \\?\C:\ or \\.\C:\ */
        if (len >= 7 && dg_is_ascii_alpha((unsigned char)p[4]) &&
            p[5] == ':' && p[6] == '\\') {
            return 7;
        }
        if (len >= 6 && dg_is_ascii_alpha((unsigned char)p[4]) &&
            p[5] == ':') {
            return 6;
        }
        /* Other device/volume prefix: \\?\Volume{...}\ */
        i = 4;
        while (i < len && p[i] != '\\') {
            i++;
        }
        if (i < len && p[i] == '\\') {
            i++;
        }
        return i;
    }

    /* Standard UNC path: \\server\share[\] */
    if (sep == '\\' && len >= 3 && p[0] == '\\' && p[1] == '\\' && p[2] != '\\') {
        i = 2;
        while (i < len && p[i] != '\\') {
            i++;
        }
        if (i < len && p[i] == '\\') {
            i++;
            while (i < len && p[i] != '\\') {
                i++;
            }
            if (i < len && p[i] == '\\') {
                i++;
            }
        }
        return i;
    }

    if (len >= 3 && dg_is_ascii_alpha((unsigned char)p[0]) &&
        p[1] == ':' && p[2] == sep) {
        return 3;
    }
    if (len >= 1 && p[0] == sep) {
        return 1;
    }
    return 0;
}

static size_t dg_root_len_w(const wchar_t *p, size_t len, wchar_t sep)
{
    size_t i;

    if (sep == (wchar_t)'\\' && len >= 4 &&
        p[0] == (wchar_t)'\\' && p[1] == (wchar_t)'\\' &&
        (p[2] == (wchar_t)'?' || p[2] == (wchar_t)'.') &&
        p[3] == (wchar_t)'\\') {
        /* Extended-length UNC: \\?\UNC\server\share[\] */
        if (p[2] == (wchar_t)'?' && len >= 8 &&
            dg_is_unc_word_w(p[4], p[5], p[6]) && p[7] == (wchar_t)'\\') {
            i = 8;
            while (i < len && p[i] != (wchar_t)'\\') {
                i++;
            }
            if (i > 8 && i < len && p[i] == (wchar_t)'\\') {
                i++;
                while (i < len && p[i] != (wchar_t)'\\') {
                    i++;
                }
                if (i < len && p[i] == (wchar_t)'\\') {
                    i++;
                }
            }
            return i;
        }
        /* Extended-length drive: \\?\C:\ or \\.\C:\ */
        if (len >= 7 && dg_is_ascii_alpha((int)p[4]) &&
            p[5] == (wchar_t)':' && p[6] == (wchar_t)'\\') {
            return 7;
        }
        if (len >= 6 && dg_is_ascii_alpha((int)p[4]) &&
            p[5] == (wchar_t)':') {
            return 6;
        }
        /* Other device/volume prefix: \\?\Volume{...}\ */
        i = 4;
        while (i < len && p[i] != (wchar_t)'\\') {
            i++;
        }
        if (i < len && p[i] == (wchar_t)'\\') {
            i++;
        }
        return i;
    }

    /* Standard UNC path: \\server\share[\] */
    if (sep == (wchar_t)'\\' && len >= 3 &&
        p[0] == (wchar_t)'\\' && p[1] == (wchar_t)'\\' &&
        p[2] != (wchar_t)'\\') {
        i = 2;
        while (i < len && p[i] != (wchar_t)'\\') {
            i++;
        }
        if (i < len && p[i] == (wchar_t)'\\') {
            i++;
            while (i < len && p[i] != (wchar_t)'\\') {
                i++;
            }
            if (i < len && p[i] == (wchar_t)'\\') {
                i++;
            }
        }
        return i;
    }

    if (len >= 3 && dg_is_ascii_alpha((int)p[0]) &&
        p[1] == (wchar_t)':' && p[2] == sep) {
        return 3;
    }
    if (len >= 1 && p[0] == sep) {
        return 1;
    }
    return 0;
}

/* Pure C89 UTF-8 <-> wchar_t helpers for POSIX wide paths */
#if !defined(_WIN32) && !defined(_WIN64)
static char *dg_p_wstr_to_utf8(const wchar_t *ws)
{
    size_t i;
    size_t needed = 0;
    size_t pos = 0;
    char *out;

    if (ws == NULL) {
        return NULL;
    }
    for (i = 0; ws[i] != (wchar_t)0; i++) {
        unsigned long cp = (unsigned long)ws[i];
        if (needed > ((size_t)-1) - 5 || (cp >= 0xD800UL && cp <= 0xDFFFUL) || cp > 0x10FFFFUL) {
            return NULL;
        }
        if (cp <= 0x7FUL) needed += 1;
        else if (cp <= 0x7FFUL) needed += 2;
        else if (cp <= 0xFFFFUL) needed += 3;
        else needed += 4;
    }
    out = (char *)g_dg_alloc.malloc_fn(needed + 1);
    if (out == NULL) {
        return NULL;
    }
    for (i = 0; ws[i] != (wchar_t)0; i++) {
        unsigned long cp = (unsigned long)ws[i];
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

static wchar_t *dg_p_utf8_to_wstr(const char *s)
{
    size_t slen;
    wchar_t *out;
    const unsigned char *p;
    const unsigned char *end;
    size_t wpos = 0;

    if (s == NULL) {
        return NULL;
    }
    slen = strlen(s);
    if (slen > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    out = (wchar_t *)g_dg_alloc.malloc_fn((slen + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    p   = (const unsigned char *)s;
    end = p + slen;
    while (p < end) {
        unsigned char b0 = *p;
        if (b0 < 0x80U) {
            out[wpos++] = (wchar_t)b0;
            p += 1;
        } else if (b0 >= 0xC2U && b0 <= 0xDFU && (size_t)(end - p) >= 2 && (p[1] & 0xC0U) == 0x80U) {
            out[wpos++] = (wchar_t)(((unsigned long)(b0 & 0x1FU) << 6) | (p[1] & 0x3FU));
            p += 2;
        } else if (b0 >= 0xE0U && b0 <= 0xEFU && (size_t)(end - p) >= 3 &&
                   (p[1] & 0xC0U) == 0x80U && (p[2] & 0xC0U) == 0x80U) {
            out[wpos++] = (wchar_t)(((unsigned long)(b0 & 0x0FU) << 12) |
                                    ((unsigned long)(p[1] & 0x3FU) << 6) |
                                    (p[2] & 0x3FU));
            p += 3;
        } else if (b0 >= 0xF0U && b0 <= 0xF4U && (size_t)(end - p) >= 4 &&
                   (p[1] & 0xC0U) == 0x80U && (p[2] & 0xC0U) == 0x80U && (p[3] & 0xC0U) == 0x80U) {
            unsigned long cp = ((unsigned long)(b0 & 0x07U) << 18) |
                               ((unsigned long)(p[1] & 0x3FU) << 12) |
                               ((unsigned long)(p[2] & 0x3FU) << 6) |
                               (p[3] & 0x3FU);
            out[wpos++] = (wchar_t)cp;
            p += 4;
        } else {
            out[wpos++] = (wchar_t)0xFFFD;
            p += 1;
        }
    }
    out[wpos] = (wchar_t)0;
    return out;
}
#endif

/****************************************************************************
 * Narrow path manipulation routines
 ****************************************************************************/
int EXPORT dg_path_is_absolute(const char *path, char sep)
{
    size_t len;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    sep = dg_eff_sep(sep);
    len = strlen(path);
    return (dg_root_len_a(path, len, sep) > 0) ? 1 : 0;
}

int EXPORT dg_path_is_unc(const char *path, char sep)
{
    size_t len;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    sep = dg_eff_sep(sep);
    len = strlen(path);
    if (len < 3 || path[0] != sep || path[1] != sep || path[2] == sep) {
        return 0;
    }
    /* Extended UNC: \\?\UNC\server... */
    if (len >= 4 && (path[2] == '?' || path[2] == '.') && path[3] == sep) {
        if (path[2] == '?' && len > 8 &&
            dg_is_unc_word_a(path[4], path[5], path[6]) &&
            path[7] == sep && path[8] != sep) {
            return 1;
        }
        return 0;
    }
    return 1;
}

int EXPORT dg_path_has_trailing_sep(const char *path, char sep)
{
    size_t len;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    sep = dg_eff_sep(sep);
    len = strlen(path);
    return (path[len - 1] == sep) ? 1 : 0;
}

char EXPORT *dg_path_add_trailing_sep(const char *path, char sep)
{
    size_t len;
    char *out;

    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep(sep);
    len = strlen(path);
    if (len == 0 || path[len - 1] == sep) {
        return dg_p_strndup(path, len);
    }
    if (len > ((size_t)-1) - 2) {
        return NULL;
    }
    out = (char *)g_dg_alloc.malloc_fn(len + 2);
    if (out != NULL) {
        memcpy(out, path, len);
        out[len]     = sep;
        out[len + 1] = '\0';
    }
    return out;
}

char EXPORT *dg_path_remove_trailing_sep(const char *path, char sep)
{
    size_t len;
    size_t rlen;

    if (path == NULL) {
        return NULL;
    }
    sep  = dg_eff_sep(sep);
    len  = strlen(path);
    rlen = dg_root_len_a(path, len, sep);
    while (len > rlen && path[len - 1] == sep) {
        len--;
    }
    return dg_p_strndup(path, len);
}

char EXPORT *dg_path_combine(const char *p1, const char *p2, char sep)
{
    size_t l1;
    size_t l2;
    size_t r1;
    int need_sep;
    size_t total;
    char *out;

    sep = dg_eff_sep(sep);
    l1 = (p1 != NULL) ? strlen(p1) : 0;
    l2 = (p2 != NULL) ? strlen(p2) : 0;

    if (l1 == 0) {
        return dg_p_strndup((p2 != NULL) ? p2 : "", l2);
    }
    if (l2 == 0) {
        return dg_p_strndup(p1, l1);
    }
    if (dg_root_len_a(p2, l2, sep) > 0) {
        return dg_p_strndup(p2, l2);
    }

    /* Strip extra trailing separators on p1 beyond its root */
    r1 = dg_root_len_a(p1, l1, sep);
    while (l1 > r1 && p1[l1 - 1] == sep) {
        l1--;
    }
    need_sep = (p1[l1 - 1] == sep) ? 0 : 1;

    if (l1 > ((size_t)-1) - l2 - (size_t)need_sep - 1) {
        return NULL;
    }
    total = l1 + (size_t)need_sep + l2;
    out = (char *)g_dg_alloc.malloc_fn(total + 1);
    if (out != NULL) {
        memcpy(out, p1, l1);
        if (need_sep) {
            out[l1] = sep;
        }
        memcpy(out + l1 + (size_t)need_sep, p2, l2);
        out[total] = '\0';
    }
    return out;
}

char EXPORT *dg_path_get_dir(const char *path, char sep)
{
    size_t len;
    size_t rlen;
    size_t i;

    if (path == NULL) {
        return NULL;
    }
    sep  = dg_eff_sep(sep);
    len  = strlen(path);
    rlen = dg_root_len_a(path, len, sep);

    /* Find last separator */
    i = len;
    while (i > 0 && path[i - 1] != sep) {
        i--;
    }
    if (i == 0) {
        return dg_p_strndup("", 0);
    }
    /* Strip trailing separators beyond root */
    while (i > rlen && path[i - 1] == sep) {
        i--;
    }
    return dg_p_strndup(path, i);
}

static const char *dg_find_filename_ptr_a(const char *path, char sep)
{
    const char *p = path;
    const char *last_sep = NULL;
    while (*p != '\0') {
        if (*p == sep) {
            last_sep = p;
        }
        p++;
    }
    return (last_sep != NULL) ? (last_sep + 1) : path;
}

static const char *dg_find_ext_ptr_a(const char *fname)
{
    const char *dot = strrchr(fname, '.');
    /* Leading dotfile (e.g. ".bashrc") has no extension */
    if (dot == NULL || dot == fname) {
        return NULL;
    }
    return dot;
}

char EXPORT *dg_path_get_filename(const char *path, char sep)
{
    const char *fn;
    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep(sep);
    fn  = dg_find_filename_ptr_a(path, sep);
    return dg_p_strndup(fn, strlen(fn));
}

char EXPORT *dg_path_get_ext(const char *path, char sep)
{
    const char *fn;
    const char *dot;
    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep(sep);
    fn  = dg_find_filename_ptr_a(path, sep);
    dot = dg_find_ext_ptr_a(fn);
    if (dot == NULL) {
        return dg_p_strndup("", 0);
    }
    return dg_p_strndup(dot, strlen(dot));
}

char EXPORT *dg_path_get_stem(const char *path, char sep)
{
    const char *fn;
    const char *dot;
    size_t stem_len;

    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep(sep);
    fn  = dg_find_filename_ptr_a(path, sep);
    dot = dg_find_ext_ptr_a(fn);
    stem_len = (dot != NULL) ? (size_t)(dot - fn) : strlen(fn);
    return dg_p_strndup(fn, stem_len);
}

char EXPORT *dg_path_change_ext(const char *path, const char *new_ext, char sep)
{
    const char *fn;
    const char *dot;
    size_t base_len;
    size_t ext_len;
    int add_dot;
    size_t total;
    char *out;

    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep(sep);
    fn  = dg_find_filename_ptr_a(path, sep);
    dot = dg_find_ext_ptr_a(fn);
    base_len = (dot != NULL) ? (size_t)(dot - path) : strlen(path);

    ext_len = (new_ext != NULL) ? strlen(new_ext) : 0;
    add_dot = (ext_len > 0 && new_ext[0] != '.') ? 1 : 0;

    if (base_len > ((size_t)-1) - ext_len - (size_t)add_dot - 1) {
        return NULL;
    }
    total = base_len + (size_t)add_dot + ext_len;
    out = (char *)g_dg_alloc.malloc_fn(total + 1);
    if (out != NULL) {
        if (base_len > 0) {
            memcpy(out, path, base_len);
        }
        if (add_dot) {
            out[base_len] = '.';
        }
        if (ext_len > 0) {
            memcpy(out + base_len + (size_t)add_dot, new_ext, ext_len);
        }
        out[total] = '\0';
    }
    return out;
}

/****************************************************************************
 * Zero-allocation caller-buffer path manipulation routines (Narrow)
 ****************************************************************************/
static size_t dg_p_copy_buf_a(char *out, size_t out_cap, const char *src, size_t len)
{
    if (out != NULL && out_cap > 0) {
        size_t copy_len = (len < out_cap - 1) ? len : (out_cap - 1);
        if (copy_len > 0 && src != NULL) {
            memmove(out, src, copy_len);
        }
        out[copy_len] = '\0';
    }
    return len;
}

size_t EXPORT dg_path_add_trailing_sep_buf(const char *path, char sep,
                                           char *out, size_t out_cap)
{
    size_t len;
    size_t total;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep(sep);
    len = strlen(path);
    if (len == 0 || path[len - 1] == sep) {
        return dg_p_copy_buf_a(out, out_cap, path, len);
    }
    total = len + 1;
    if (out != NULL && out_cap > 0) {
        size_t max_chars = out_cap - 1;
        size_t copy_base = (len < max_chars) ? len : max_chars;
        if (copy_base > 0) {
            memmove(out, path, copy_base);
        }
        if (copy_base < max_chars) {
            out[copy_base++] = sep;
        }
        out[copy_base] = '\0';
    }
    return total;
}

size_t EXPORT dg_path_remove_trailing_sep_buf(const char *path, char sep,
                                              char *out, size_t out_cap)
{
    size_t len;
    size_t rlen;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep  = dg_eff_sep(sep);
    len  = strlen(path);
    rlen = dg_root_len_a(path, len, sep);
    while (len > rlen && path[len - 1] == sep) {
        len--;
    }
    return dg_p_copy_buf_a(out, out_cap, path, len);
}

size_t EXPORT dg_path_combine_buf(const char *p1, const char *p2, char sep,
                                  char *out, size_t out_cap)
{
    size_t l1;
    size_t l2;
    size_t r1;
    int need_sep;
    size_t total;

    sep = dg_eff_sep(sep);
    l1 = (p1 != NULL) ? strlen(p1) : 0;
    l2 = (p2 != NULL) ? strlen(p2) : 0;

    if (l1 == 0) {
        return dg_p_copy_buf_a(out, out_cap, (p2 != NULL) ? p2 : "", l2);
    }
    if (l2 == 0) {
        return dg_p_copy_buf_a(out, out_cap, p1, l1);
    }
    if (dg_root_len_a(p2, l2, sep) > 0) {
        return dg_p_copy_buf_a(out, out_cap, p2, l2);
    }

    r1 = dg_root_len_a(p1, l1, sep);
    while (l1 > r1 && p1[l1 - 1] == sep) {
        l1--;
    }
    need_sep = (p1[l1 - 1] == sep) ? 0 : 1;
    total = l1 + (size_t)need_sep + l2;

    if (out != NULL && out_cap > 0) {
        size_t max_chars = out_cap - 1;
        size_t pos = 0;
        size_t c1 = (l1 < max_chars) ? l1 : max_chars;
        if (c1 > 0) {
            memmove(out, p1, c1);
            pos = c1;
        }
        if (need_sep && pos < max_chars) {
            out[pos++] = sep;
        }
        if (pos < max_chars && l2 > 0) {
            size_t c2 = (l2 < (max_chars - pos)) ? l2 : (max_chars - pos);
            memmove(out + pos, p2, c2);
            pos += c2;
        }
        out[pos] = '\0';
    }
    return total;
}

size_t EXPORT dg_path_get_dir_buf(const char *path, char sep,
                                  char *out, size_t out_cap)
{
    size_t len;
    size_t rlen;
    size_t i;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep  = dg_eff_sep(sep);
    len  = strlen(path);
    rlen = dg_root_len_a(path, len, sep);

    i = len;
    while (i > 0 && path[i - 1] != sep) {
        i--;
    }
    if (i == 0) {
        return dg_p_copy_buf_a(out, out_cap, "", 0);
    }
    while (i > rlen && path[i - 1] == sep) {
        i--;
    }
    return dg_p_copy_buf_a(out, out_cap, path, i);
}

size_t EXPORT dg_path_get_filename_buf(const char *path, char sep,
                                       char *out, size_t out_cap)
{
    const char *fn;
    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep(sep);
    fn  = dg_find_filename_ptr_a(path, sep);
    return dg_p_copy_buf_a(out, out_cap, fn, strlen(fn));
}

size_t EXPORT dg_path_get_ext_buf(const char *path, char sep,
                                  char *out, size_t out_cap)
{
    const char *fn;
    const char *dot;
    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep(sep);
    fn  = dg_find_filename_ptr_a(path, sep);
    dot = dg_find_ext_ptr_a(fn);
    if (dot == NULL) {
        return dg_p_copy_buf_a(out, out_cap, "", 0);
    }
    return dg_p_copy_buf_a(out, out_cap, dot, strlen(dot));
}

size_t EXPORT dg_path_get_stem_buf(const char *path, char sep,
                                   char *out, size_t out_cap)
{
    const char *fn;
    const char *dot;
    size_t stem_len;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep(sep);
    fn  = dg_find_filename_ptr_a(path, sep);
    dot = dg_find_ext_ptr_a(fn);
    stem_len = (dot != NULL) ? (size_t)(dot - fn) : strlen(fn);
    return dg_p_copy_buf_a(out, out_cap, fn, stem_len);
}

size_t EXPORT dg_path_change_ext_buf(const char *path, const char *new_ext, char sep,
                                     char *out, size_t out_cap)
{
    const char *fn;
    const char *dot;
    size_t base_len;
    size_t ext_len;
    int add_dot;
    size_t total;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep(sep);
    fn  = dg_find_filename_ptr_a(path, sep);
    dot = dg_find_ext_ptr_a(fn);
    base_len = (dot != NULL) ? (size_t)(dot - path) : strlen(path);

    ext_len = (new_ext != NULL) ? strlen(new_ext) : 0;
    add_dot = (ext_len > 0 && new_ext[0] != '.') ? 1 : 0;
    total = base_len + (size_t)add_dot + ext_len;

    if (out != NULL && out_cap > 0) {
        size_t max_chars = out_cap - 1;
        size_t pos = 0;
        size_t cb = (base_len < max_chars) ? base_len : max_chars;
        if (cb > 0) {
            memmove(out, path, cb);
            pos = cb;
        }
        if (add_dot && pos < max_chars) {
            out[pos++] = '.';
        }
        if (ext_len > 0 && pos < max_chars) {
            size_t ce = (ext_len < (max_chars - pos)) ? ext_len : (max_chars - pos);
            memmove(out + pos, new_ext, ce);
            pos += ce;
        }
        out[pos] = '\0';
    }
    return total;
}

/****************************************************************************
 * Wide (_w) path manipulation routines
 ****************************************************************************/
int EXPORT dg_path_is_absolute_w(const wchar_t *path, wchar_t sep)
{
    size_t len;
    if (path == NULL || path[0] == (wchar_t)0) {
        return 0;
    }
    sep = dg_eff_sep_w(sep);
    len = dg_p_wcslen(path);
    return (dg_root_len_w(path, len, sep) > 0) ? 1 : 0;
}

int EXPORT dg_path_is_unc_w(const wchar_t *path, wchar_t sep)
{
    size_t len;
    if (path == NULL || path[0] == (wchar_t)0) {
        return 0;
    }
    sep = dg_eff_sep_w(sep);
    len = dg_p_wcslen(path);
    if (len < 3 || path[0] != sep || path[1] != sep || path[2] == sep) {
        return 0;
    }
    if (len >= 4 && (path[2] == (wchar_t)'?' || path[2] == (wchar_t)'.') && path[3] == sep) {
        if (path[2] == (wchar_t)'?' && len > 8 &&
            dg_is_unc_word_w(path[4], path[5], path[6]) &&
            path[7] == sep && path[8] != sep) {
            return 1;
        }
        return 0;
    }
    return 1;
}

wchar_t EXPORT *dg_path_from_extended_w(const wchar_t *path)
{
    size_t len;

    if (path == NULL) {
        return NULL;
    }
    len = dg_p_wcslen(path);
    if (len >= 8 &&
        path[0] == (wchar_t)'\\' && path[1] == (wchar_t)'\\' &&
        path[2] == (wchar_t)'?'  && path[3] == (wchar_t)'\\' &&
        dg_is_unc_word_w(path[4], path[5], path[6]) &&
        path[7] == (wchar_t)'\\') {
        /* \\?\UNC\server\share -> \\server\share */
        size_t rest = len - 8;
        wchar_t *out = (wchar_t *)g_dg_alloc.malloc_fn((rest + 3) * sizeof(wchar_t));
        if (out != NULL) {
            out[0] = (wchar_t)'\\';
            out[1] = (wchar_t)'\\';
            if (rest > 0) {
                memcpy(out + 2, path + 8, rest * sizeof(wchar_t));
            }
            out[rest + 2] = (wchar_t)0;
        }
        return out;
    }
    if (len >= 4 &&
        path[0] == (wchar_t)'\\' && path[1] == (wchar_t)'\\' &&
        path[2] == (wchar_t)'?'  && path[3] == (wchar_t)'\\') {
        return dg_p_wcsndup(path + 4, len - 4);
    }
    return dg_p_wcsndup(path, len);
}

int EXPORT dg_path_has_trailing_sep_w(const wchar_t *path, wchar_t sep)
{
    size_t len;
    if (path == NULL || path[0] == (wchar_t)0) {
        return 0;
    }
    sep = dg_eff_sep_w(sep);
    len = dg_p_wcslen(path);
    return (path[len - 1] == sep) ? 1 : 0;
}

wchar_t EXPORT *dg_path_add_trailing_sep_w(const wchar_t *path, wchar_t sep)
{
    size_t len;
    wchar_t *out;

    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep_w(sep);
    len = dg_p_wcslen(path);
    if (len == 0 || path[len - 1] == sep) {
        return dg_p_wcsndup(path, len);
    }
    if (len > (((size_t)-1) / sizeof(wchar_t)) - 2) {
        return NULL;
    }
    out = (wchar_t *)g_dg_alloc.malloc_fn((len + 2) * sizeof(wchar_t));
    if (out != NULL) {
        memcpy(out, path, len * sizeof(wchar_t));
        out[len]     = sep;
        out[len + 1] = (wchar_t)0;
    }
    return out;
}

wchar_t EXPORT *dg_path_remove_trailing_sep_w(const wchar_t *path, wchar_t sep)
{
    size_t len;
    size_t rlen;

    if (path == NULL) {
        return NULL;
    }
    sep  = dg_eff_sep_w(sep);
    len  = dg_p_wcslen(path);
    rlen = dg_root_len_w(path, len, sep);
    while (len > rlen && path[len - 1] == sep) {
        len--;
    }
    return dg_p_wcsndup(path, len);
}

wchar_t EXPORT *dg_path_combine_w(const wchar_t *p1, const wchar_t *p2, wchar_t sep)
{
    size_t l1;
    size_t l2;
    size_t r1;
    int need_sep;
    size_t total;
    wchar_t *out;

    sep = dg_eff_sep_w(sep);
    l1 = dg_p_wcslen(p1);
    l2 = dg_p_wcslen(p2);

    if (l1 == 0) {
        return dg_p_wcsndup((p2 != NULL) ? p2 : L"", l2);
    }
    if (l2 == 0) {
        return dg_p_wcsndup(p1, l1);
    }
    if (dg_root_len_w(p2, l2, sep) > 0) {
        return dg_p_wcsndup(p2, l2);
    }

    r1 = dg_root_len_w(p1, l1, sep);
    while (l1 > r1 && p1[l1 - 1] == sep) {
        l1--;
    }
    need_sep = (p1[l1 - 1] == sep) ? 0 : 1;

    if (l1 > (((size_t)-1) / sizeof(wchar_t)) - l2 - (size_t)need_sep - 1) {
        return NULL;
    }
    total = l1 + (size_t)need_sep + l2;
    out = (wchar_t *)g_dg_alloc.malloc_fn((total + 1) * sizeof(wchar_t));
    if (out != NULL) {
        memcpy(out, p1, l1 * sizeof(wchar_t));
        if (need_sep) {
            out[l1] = sep;
        }
        memcpy(out + l1 + (size_t)need_sep, p2, l2 * sizeof(wchar_t));
        out[total] = (wchar_t)0;
    }
    return out;
}

wchar_t EXPORT *dg_path_get_dir_w(const wchar_t *path, wchar_t sep)
{
    size_t len;
    size_t rlen;
    size_t i;

    if (path == NULL) {
        return NULL;
    }
    sep  = dg_eff_sep_w(sep);
    len  = dg_p_wcslen(path);
    rlen = dg_root_len_w(path, len, sep);

    i = len;
    while (i > 0 && path[i - 1] != sep) {
        i--;
    }
    if (i == 0) {
        return dg_p_wcsndup(L"", 0);
    }
    while (i > rlen && path[i - 1] == sep) {
        i--;
    }
    return dg_p_wcsndup(path, i);
}

static const wchar_t *dg_find_filename_ptr_w(const wchar_t *path, wchar_t sep)
{
    const wchar_t *p = path;
    const wchar_t *last_sep = NULL;
    while (*p != (wchar_t)0) {
        if (*p == sep) {
            last_sep = p;
        }
        p++;
    }
    return (last_sep != NULL) ? (last_sep + 1) : path;
}

static const wchar_t *dg_find_ext_ptr_w(const wchar_t *fname)
{
    const wchar_t *p = fname;
    const wchar_t *dot = NULL;
    while (*p != (wchar_t)0) {
        if (*p == (wchar_t)'.') {
            dot = p;
        }
        p++;
    }
    if (dot == NULL || dot == fname) {
        return NULL;
    }
    return dot;
}

wchar_t EXPORT *dg_path_get_filename_w(const wchar_t *path, wchar_t sep)
{
    const wchar_t *fn;
    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep_w(sep);
    fn  = dg_find_filename_ptr_w(path, sep);
    return dg_p_wcsndup(fn, dg_p_wcslen(fn));
}

wchar_t EXPORT *dg_path_get_ext_w(const wchar_t *path, wchar_t sep)
{
    const wchar_t *fn;
    const wchar_t *dot;
    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep_w(sep);
    fn  = dg_find_filename_ptr_w(path, sep);
    dot = dg_find_ext_ptr_w(fn);
    if (dot == NULL) {
        return dg_p_wcsndup(L"", 0);
    }
    return dg_p_wcsndup(dot, dg_p_wcslen(dot));
}

wchar_t EXPORT *dg_path_get_stem_w(const wchar_t *path, wchar_t sep)
{
    const wchar_t *fn;
    const wchar_t *dot;
    size_t stem_len;

    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep_w(sep);
    fn  = dg_find_filename_ptr_w(path, sep);
    dot = dg_find_ext_ptr_w(fn);
    stem_len = (dot != NULL) ? (size_t)(dot - fn) : dg_p_wcslen(fn);
    return dg_p_wcsndup(fn, stem_len);
}

wchar_t EXPORT *dg_path_change_ext_w(const wchar_t *path, const wchar_t *new_ext, wchar_t sep)
{
    const wchar_t *fn;
    const wchar_t *dot;
    size_t base_len;
    size_t ext_len;
    int add_dot;
    size_t total;
    wchar_t *out;

    if (path == NULL) {
        return NULL;
    }
    sep = dg_eff_sep_w(sep);
    fn  = dg_find_filename_ptr_w(path, sep);
    dot = dg_find_ext_ptr_w(fn);
    base_len = (dot != NULL) ? (size_t)(dot - path) : dg_p_wcslen(path);

    ext_len = dg_p_wcslen(new_ext);
    add_dot = (ext_len > 0 && new_ext[0] != (wchar_t)'.') ? 1 : 0;

    if (base_len > (((size_t)-1) / sizeof(wchar_t)) - ext_len - (size_t)add_dot - 1) {
        return NULL;
    }
    total = base_len + (size_t)add_dot + ext_len;
    out = (wchar_t *)g_dg_alloc.malloc_fn((total + 1) * sizeof(wchar_t));
    if (out != NULL) {
        if (base_len > 0) {
            memcpy(out, path, base_len * sizeof(wchar_t));
        }
        if (add_dot) {
            out[base_len] = (wchar_t)'.';
        }
        if (ext_len > 0) {
            memcpy(out + base_len + (size_t)add_dot, new_ext, ext_len * sizeof(wchar_t));
        }
        out[total] = (wchar_t)0;
    }
    return out;
}

/****************************************************************************
 * Zero-allocation caller-buffer path manipulation routines (Wide _w)
 ****************************************************************************/
static size_t dg_p_copy_buf_w(wchar_t *out, size_t out_units, const wchar_t *src, size_t len)
{
    if (out != NULL && out_units > 0) {
        size_t copy_len = (len < out_units - 1) ? len : (out_units - 1);
        if (copy_len > 0 && src != NULL) {
            memmove(out, src, copy_len * sizeof(wchar_t));
        }
        out[copy_len] = (wchar_t)0;
    }
    return len;
}

size_t EXPORT dg_path_from_extended_buf_w(const wchar_t *path,
                                          wchar_t *out, size_t out_units)
{
    size_t len;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    len = dg_p_wcslen(path);
    if (len >= 8 &&
        path[0] == (wchar_t)'\\' && path[1] == (wchar_t)'\\' &&
        path[2] == (wchar_t)'?'  && path[3] == (wchar_t)'\\' &&
        dg_is_unc_word_w(path[4], path[5], path[6]) &&
        path[7] == (wchar_t)'\\') {
        /* \\?\UNC\server\share -> \\server\share */
        size_t rest = len - 8;
        size_t total = rest + 2;
        if (out != NULL && out_units > 0) {
            size_t max_u = out_units - 1;
            size_t pos = 0;
            size_t cr = (max_u > 2) ? ((rest < max_u - 2) ? rest : (max_u - 2)) : 0;
            if (cr > 0) {
                memmove(out + 2, path + 8, cr * sizeof(wchar_t));
            }
            if (pos < max_u) { out[pos++] = (wchar_t)'\\'; }
            if (pos < max_u) { out[pos++] = (wchar_t)'\\'; }
            pos += cr;
            out[pos] = (wchar_t)0;
        }
        return total;
    }
    if (len >= 4 &&
        path[0] == (wchar_t)'\\' && path[1] == (wchar_t)'\\' &&
        path[2] == (wchar_t)'?'  && path[3] == (wchar_t)'\\') {
        return dg_p_copy_buf_w(out, out_units, path + 4, len - 4);
    }
    return dg_p_copy_buf_w(out, out_units, path, len);
}

size_t EXPORT dg_path_add_trailing_sep_buf_w(const wchar_t *path, wchar_t sep,
                                             wchar_t *out, size_t out_units)
{
    size_t len;
    size_t total;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep_w(sep);
    len = dg_p_wcslen(path);
    if (len == 0 || path[len - 1] == sep) {
        return dg_p_copy_buf_w(out, out_units, path, len);
    }
    total = len + 1;
    if (out != NULL && out_units > 0) {
        size_t max_u = out_units - 1;
        size_t copy_base = (len < max_u) ? len : max_u;
        if (copy_base > 0) {
            memmove(out, path, copy_base * sizeof(wchar_t));
        }
        if (copy_base < max_u) {
            out[copy_base++] = sep;
        }
        out[copy_base] = (wchar_t)0;
    }
    return total;
}

size_t EXPORT dg_path_remove_trailing_sep_buf_w(const wchar_t *path, wchar_t sep,
                                                wchar_t *out, size_t out_units)
{
    size_t len;
    size_t rlen;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep  = dg_eff_sep_w(sep);
    len  = dg_p_wcslen(path);
    rlen = dg_root_len_w(path, len, sep);
    while (len > rlen && path[len - 1] == sep) {
        len--;
    }
    return dg_p_copy_buf_w(out, out_units, path, len);
}

size_t EXPORT dg_path_combine_buf_w(const wchar_t *p1, const wchar_t *p2, wchar_t sep,
                                    wchar_t *out, size_t out_units)
{
    size_t l1;
    size_t l2;
    size_t r1;
    int need_sep;
    size_t total;

    sep = dg_eff_sep_w(sep);
    l1 = dg_p_wcslen(p1);
    l2 = dg_p_wcslen(p2);

    if (l1 == 0) {
        return dg_p_copy_buf_w(out, out_units, (p2 != NULL) ? p2 : L"", l2);
    }
    if (l2 == 0) {
        return dg_p_copy_buf_w(out, out_units, p1, l1);
    }
    if (dg_root_len_w(p2, l2, sep) > 0) {
        return dg_p_copy_buf_w(out, out_units, p2, l2);
    }

    r1 = dg_root_len_w(p1, l1, sep);
    while (l1 > r1 && p1[l1 - 1] == sep) {
        l1--;
    }
    need_sep = (p1[l1 - 1] == sep) ? 0 : 1;
    total = l1 + (size_t)need_sep + l2;

    if (out != NULL && out_units > 0) {
        size_t max_u = out_units - 1;
        size_t pos = 0;
        size_t c1 = (l1 < max_u) ? l1 : max_u;
        if (c1 > 0) {
            memmove(out, p1, c1 * sizeof(wchar_t));
            pos = c1;
        }
        if (need_sep && pos < max_u) {
            out[pos++] = sep;
        }
        if (pos < max_u && l2 > 0) {
            size_t c2 = (l2 < (max_u - pos)) ? l2 : (max_u - pos);
            memmove(out + pos, p2, c2 * sizeof(wchar_t));
            pos += c2;
        }
        out[pos] = (wchar_t)0;
    }
    return total;
}

size_t EXPORT dg_path_get_dir_buf_w(const wchar_t *path, wchar_t sep,
                                    wchar_t *out, size_t out_units)
{
    size_t len;
    size_t rlen;
    size_t i;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep  = dg_eff_sep_w(sep);
    len  = dg_p_wcslen(path);
    rlen = dg_root_len_w(path, len, sep);

    i = len;
    while (i > 0 && path[i - 1] != sep) {
        i--;
    }
    if (i == 0) {
        return dg_p_copy_buf_w(out, out_units, L"", 0);
    }
    while (i > rlen && path[i - 1] == sep) {
        i--;
    }
    return dg_p_copy_buf_w(out, out_units, path, i);
}

size_t EXPORT dg_path_get_filename_buf_w(const wchar_t *path, wchar_t sep,
                                         wchar_t *out, size_t out_units)
{
    const wchar_t *fn;
    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep_w(sep);
    fn  = dg_find_filename_ptr_w(path, sep);
    return dg_p_copy_buf_w(out, out_units, fn, dg_p_wcslen(fn));
}

size_t EXPORT dg_path_get_ext_buf_w(const wchar_t *path, wchar_t sep,
                                    wchar_t *out, size_t out_units)
{
    const wchar_t *fn;
    const wchar_t *dot;
    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep_w(sep);
    fn  = dg_find_filename_ptr_w(path, sep);
    dot = dg_find_ext_ptr_w(fn);
    if (dot == NULL) {
        return dg_p_copy_buf_w(out, out_units, L"", 0);
    }
    return dg_p_copy_buf_w(out, out_units, dot, dg_p_wcslen(dot));
}

size_t EXPORT dg_path_get_stem_buf_w(const wchar_t *path, wchar_t sep,
                                     wchar_t *out, size_t out_units)
{
    const wchar_t *fn;
    const wchar_t *dot;
    size_t stem_len;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep_w(sep);
    fn  = dg_find_filename_ptr_w(path, sep);
    dot = dg_find_ext_ptr_w(fn);
    stem_len = (dot != NULL) ? (size_t)(dot - fn) : dg_p_wcslen(fn);
    return dg_p_copy_buf_w(out, out_units, fn, stem_len);
}

size_t EXPORT dg_path_change_ext_buf_w(const wchar_t *path, const wchar_t *new_ext, wchar_t sep,
                                       wchar_t *out, size_t out_units)
{
    const wchar_t *fn;
    const wchar_t *dot;
    size_t base_len;
    size_t ext_len;
    int add_dot;
    size_t total;

    if (path == NULL) {
        return DG_PATH_ERR;
    }
    sep = dg_eff_sep_w(sep);
    fn  = dg_find_filename_ptr_w(path, sep);
    dot = dg_find_ext_ptr_w(fn);
    base_len = (dot != NULL) ? (size_t)(dot - path) : dg_p_wcslen(path);

    ext_len = dg_p_wcslen(new_ext);
    add_dot = (ext_len > 0 && new_ext[0] != (wchar_t)'.') ? 1 : 0;
    total = base_len + (size_t)add_dot + ext_len;

    if (out != NULL && out_units > 0) {
        size_t max_u = out_units - 1;
        size_t pos = 0;
        size_t cb = (base_len < max_u) ? base_len : max_u;
        if (cb > 0) {
            memmove(out, path, cb * sizeof(wchar_t));
            pos = cb;
        }
        if (add_dot && pos < max_u) {
            out[pos++] = (wchar_t)'.';
        }
        if (ext_len > 0 && pos < max_u) {
            size_t ce = (ext_len < (max_u - pos)) ? ext_len : (max_u - pos);
            memmove(out + pos, new_ext, ce * sizeof(wchar_t));
            pos += ce;
        }
        out[pos] = (wchar_t)0;
    }
    return total;
}

/****************************************************************************
 * Win32 extended-length (\\?\ and \\?\UNC\) canonicalizer (up to 32,767 wchars)
 ****************************************************************************/
#if defined(_WIN32) || defined(_WIN64)

static int dg_win_is_sep_w(wchar_t c)
{
    return (c == (wchar_t)'\\' || c == (wchar_t)'/') ? 1 : 0;
}

static int dg_win_has_ext_prefix_w(const wchar_t *p, size_t len)
{
    return (len >= 4 &&
            p[0] == (wchar_t)'\\' && p[1] == (wchar_t)'\\' &&
            (p[2] == (wchar_t)'?' || p[2] == (wchar_t)'.') &&
            p[3] == (wchar_t)'\\') ? 1 : 0;
}

/*
 * Canonicalize an absolute drive ("X:\...") or UNC ("\\server\share\...")
 * wide path in O(N) time with no MAX_PATH limit, emitting "\\?\X:\..." or
 * "\\?\UNC\server\share\..." in a single malloc() buffer.
 */
static wchar_t *dg_win_canonicalize_ext_w(const wchar_t *abs_path)
{
    size_t len;
    wchar_t *out;
    size_t opos = 0;
    size_t root_end = 0;
    size_t idx = 0;
    int is_unc = 0;

    if (abs_path == NULL || abs_path[0] == (wchar_t)0) {
        return NULL;
    }
    len = dg_p_wcslen(abs_path);
    if (dg_win_has_ext_prefix_w(abs_path, len)) {
        return dg_p_wcsndup(abs_path, len);
    }
    if (len > (((size_t)-1) / sizeof(wchar_t)) - 16) {
        return NULL;
    }

    if (len >= 3 && dg_win_is_sep_w(abs_path[0]) && dg_win_is_sep_w(abs_path[1]) &&
        !dg_win_is_sep_w(abs_path[2])) {
        is_unc = 1;
    } else if (!(len >= 3 && dg_is_ascii_alpha((int)abs_path[0]) &&
                 abs_path[1] == (wchar_t)':' && dg_win_is_sep_w(abs_path[2]))) {
        /* Not a recognized absolute drive/UNC path: return plain copy */
        return dg_p_wcsndup(abs_path, len);
    }

    out = (wchar_t *)g_dg_alloc.malloc_fn((len + 16) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }

    if (is_unc) {
        size_t s_start;
        size_t s_end;
        size_t sh_start;
        size_t sh_end;

        /* Write "\\?\UNC\" */
        out[0] = (wchar_t)'\\'; out[1] = (wchar_t)'\\';
        out[2] = (wchar_t)'?';  out[3] = (wchar_t)'\\';
        out[4] = (wchar_t)'U';  out[5] = (wchar_t)'N';
        out[6] = (wchar_t)'C';  out[7] = (wchar_t)'\\';
        opos = 8;

        idx = 2;
        while (idx < len && dg_win_is_sep_w(abs_path[idx])) {
            idx++;
        }
        s_start = idx;
        while (idx < len && !dg_win_is_sep_w(abs_path[idx])) {
            idx++;
        }
        s_end = idx;
        if (s_end > s_start) {
            memcpy(out + opos, abs_path + s_start, (s_end - s_start) * sizeof(wchar_t));
            opos += (s_end - s_start);
        }

        while (idx < len && dg_win_is_sep_w(abs_path[idx])) {
            idx++;
        }
        sh_start = idx;
        while (idx < len && !dg_win_is_sep_w(abs_path[idx])) {
            idx++;
        }
        sh_end = idx;
        if (sh_end > sh_start) {
            out[opos++] = (wchar_t)'\\';
            memcpy(out + opos, abs_path + sh_start, (sh_end - sh_start) * sizeof(wchar_t));
            opos += (sh_end - sh_start);
        }

        /* Add root separator if there is a trailing sep or remaining path */
        if (idx < len && dg_win_is_sep_w(abs_path[idx])) {
            out[opos++] = (wchar_t)'\\';
        }
        root_end = opos;
    } else {
        /* Write "\\?\X:\" */
        out[0] = (wchar_t)'\\'; out[1] = (wchar_t)'\\';
        out[2] = (wchar_t)'?';  out[3] = (wchar_t)'\\';
        out[4] = abs_path[0];   out[5] = (wchar_t)':';
        out[6] = (wchar_t)'\\';
        opos = 7;
        root_end = 7;
        idx = 3;
    }

    /* Walk remaining components, resolving "." and ".." without popping past root_end */
    while (idx < len) {
        size_t c_start;
        size_t c_end;
        size_t clen;

        while (idx < len && dg_win_is_sep_w(abs_path[idx])) {
            idx++;
        }
        if (idx >= len) {
            break;
        }
        c_start = idx;
        while (idx < len && !dg_win_is_sep_w(abs_path[idx])) {
            idx++;
        }
        c_end = idx;
        clen = c_end - c_start;

        if (clen == 1 && abs_path[c_start] == (wchar_t)'.') {
            continue;
        }
        if (clen == 2 &&
            abs_path[c_start] == (wchar_t)'.' &&
            abs_path[c_start + 1] == (wchar_t)'.') {
            if (opos > root_end) {
                while (opos > root_end && out[opos - 1] != (wchar_t)'\\') {
                    opos--;
                }
                if (opos > root_end && out[opos - 1] == (wchar_t)'\\') {
                    opos--;
                }
            }
            continue;
        }

        if (opos > root_end && out[opos - 1] != (wchar_t)'\\') {
            out[opos++] = (wchar_t)'\\';
        } else if (opos == root_end && opos > 0 && out[opos - 1] != (wchar_t)'\\') {
            out[opos++] = (wchar_t)'\\';
            root_end = opos;
        }
        memcpy(out + opos, abs_path + c_start, clen * sizeof(wchar_t));
        opos += clen;
    }

    out[opos] = (wchar_t)0;
    return out;
}

wchar_t EXPORT *dg_path_to_extended_w(const wchar_t *path)
{
    size_t len;
    wchar_t *cwd_raw;
    wchar_t *cwd;
    wchar_t *joined;
    wchar_t *ext;

    if (path == NULL || path[0] == (wchar_t)0) {
        return NULL;
    }
    len = dg_p_wcslen(path);

    /* Already extended-length or device namespace: preserve verbatim */
    if (dg_win_has_ext_prefix_w(path, len)) {
        return dg_p_wcsndup(path, len);
    }

    /* Already UNC ("\\server\..." or "//server/...") or absolute drive ("X:\...") */
    if ((len >= 3 && dg_win_is_sep_w(path[0]) && dg_win_is_sep_w(path[1]) &&
         !dg_win_is_sep_w(path[2])) ||
        (len >= 3 && dg_is_ascii_alpha((int)path[0]) &&
         path[1] == (wchar_t)':' && dg_win_is_sep_w(path[2]))) {
        return dg_win_canonicalize_ext_w(path);
    }

    /* Drive-relative path like "C:foo\bar" -> ask Win32 GetFullPathNameW */
    if (len >= 2 && dg_is_ascii_alpha((int)path[0]) && path[1] == (wchar_t)':') {
        DWORD need = GetFullPathNameW(path, 0, NULL, NULL);
        if (need > 0) {
            wchar_t *full = (wchar_t *)g_dg_alloc.malloc_fn(((size_t)need + 1) * sizeof(wchar_t));
            if (full != NULL) {
                if (GetFullPathNameW(path, need + 1, full, NULL) > 0) {
                    ext = dg_win_canonicalize_ext_w(full);
                    g_dg_alloc.free_fn(full);
                    return ext;
                }
                g_dg_alloc.free_fn(full);
            }
        }
        return dg_p_wcsndup(path, len);
    }

    /* Root-relative ("\foo") or relative ("foo\bar"): resolve against CWD */
    cwd_raw = dg_path_get_current_dir_w();
    if (cwd_raw == NULL) {
        return dg_p_wcsndup(path, len);
    }
    cwd = dg_path_from_extended_w(cwd_raw);
    g_dg_alloc.free_fn(cwd_raw);
    if (cwd == NULL) {
        return dg_p_wcsndup(path, len);
    }

    if (dg_win_is_sep_w(path[0])) {
        /* Root-relative "\foo": anchor to CWD's drive or UNC share root */
        size_t cwd_len = dg_p_wcslen(cwd);
        size_t rlen = dg_root_len_w(cwd, cwd_len, (wchar_t)'\\');
        if (rlen > 0) {
            size_t base_len = (cwd[rlen - 1] == (wchar_t)'\\') ? (rlen - 1) : rlen;
            if (base_len <= (((size_t)-1) / sizeof(wchar_t)) - len - 1) {
                joined = (wchar_t *)g_dg_alloc.malloc_fn((base_len + len + 1) * sizeof(wchar_t));
                if (joined != NULL) {
                    memcpy(joined, cwd, base_len * sizeof(wchar_t));
                    memcpy(joined + base_len, path, len * sizeof(wchar_t));
                    joined[base_len + len] = (wchar_t)0;
                    ext = dg_win_canonicalize_ext_w(joined);
                    g_dg_alloc.free_fn(joined);
                    g_dg_alloc.free_fn(cwd);
                    return ext;
                }
            }
        }
        g_dg_alloc.free_fn(cwd);
        return dg_p_wcsndup(path, len);
    }

    joined = dg_path_combine_w(cwd, path, (wchar_t)'\\');
    g_dg_alloc.free_fn(cwd);
    if (joined == NULL) {
        return NULL;
    }
    ext = dg_win_canonicalize_ext_w(joined);
    g_dg_alloc.free_fn(joined);
    return ext;
}

#else /* POSIX has no \\?\ extended-length prefix mechanism */

wchar_t EXPORT *dg_path_to_extended_w(const wchar_t *path)
{
    if (path == NULL || path[0] == (wchar_t)0) {
        return NULL;
    }
    return dg_p_wcsndup(path, dg_p_wcslen(path));
}

#endif /* Win32 vs POSIX extended path */

/****************************************************************************
 * Filesystem queries & directory creation (Win32 vs POSIX)
 ****************************************************************************/
#if defined(_WIN32) || defined(_WIN64)

static DWORD dg_win_get_attrs_w(const wchar_t *path)
{
    wchar_t *ext;
    DWORD attr;

    if (path == NULL || path[0] == (wchar_t)0) {
        return INVALID_FILE_ATTRIBUTES;
    }
    ext = dg_path_to_extended_w(path);
    if (ext == NULL) {
        return GetFileAttributesW(path);
    }
    attr = GetFileAttributesW(ext);
    g_dg_alloc.free_fn(ext);
    return attr;
}

int EXPORT dg_path_exists(const char *path)
{
    DWORD attr;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) ? 1 : 0;
}

int EXPORT dg_path_exists_w(const wchar_t *path)
{
    DWORD attr = dg_win_get_attrs_w(path);
    return (attr != INVALID_FILE_ATTRIBUTES) ? 1 : 0;
}

int EXPORT dg_path_file_exists(const char *path)
{
    DWORD attr;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) ? 1 : 0;
}

int EXPORT dg_path_file_exists_w(const wchar_t *path)
{
    DWORD attr = dg_win_get_attrs_w(path);
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) ? 1 : 0;
}

int EXPORT dg_path_dir_exists(const char *path)
{
    DWORD attr;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) ? 1 : 0;
}

int EXPORT dg_path_dir_exists_w(const wchar_t *path)
{
    DWORD attr = dg_win_get_attrs_w(path);
    return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) ? 1 : 0;
}

int EXPORT dg_path_mkdir(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    if (dg_path_dir_exists(path)) {
        return 0;
    }
    if (CreateDirectoryA(path, NULL)) {
        return 0;
    }
    return dg_path_dir_exists(path) ? 0 : -1;
}

int EXPORT dg_path_mkdir_w(const wchar_t *path)
{
    wchar_t *ext;
    DWORD attr;
    BOOL ok;

    if (path == NULL || path[0] == (wchar_t)0) {
        return -1;
    }
    ext = dg_path_to_extended_w(path);
    if (ext == NULL) {
        return -1;
    }
    attr = GetFileAttributesW(ext);
    if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        g_dg_alloc.free_fn(ext);
        return 0;
    }
    ok = CreateDirectoryW(ext, NULL);
    if (!ok) {
        attr = GetFileAttributesW(ext);
        ok = (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0) ? TRUE : FALSE;
    }
    g_dg_alloc.free_fn(ext);
    return ok ? 0 : -1;
}

int EXPORT dg_path_rmdir(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    return RemoveDirectoryA(path) ? 0 : -1;
}

int EXPORT dg_path_rmdir_w(const wchar_t *path)
{
    wchar_t *ext;
    BOOL ok;

    if (path == NULL || path[0] == (wchar_t)0) {
        return -1;
    }
    ext = dg_path_to_extended_w(path);
    if (ext == NULL) {
        return -1;
    }
    ok = RemoveDirectoryW(ext);
    g_dg_alloc.free_fn(ext);
    return ok ? 0 : -1;
}

#else /* POSIX */

int EXPORT dg_path_exists(const char *path)
{
    struct stat st;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    return (stat(path, &st) == 0) ? 1 : 0;
}

int EXPORT dg_path_exists_w(const wchar_t *path)
{
    char *u8 = dg_p_wstr_to_utf8(path);
    int r;
    if (u8 == NULL) {
        return 0;
    }
    r = dg_path_exists(u8);
    g_dg_alloc.free_fn(u8);
    return r;
}

int EXPORT dg_path_file_exists(const char *path)
{
    struct stat st;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    return (stat(path, &st) == 0 && S_ISREG(st.st_mode)) ? 1 : 0;
}

int EXPORT dg_path_file_exists_w(const wchar_t *path)
{
    char *u8 = dg_p_wstr_to_utf8(path);
    int r;
    if (u8 == NULL) {
        return 0;
    }
    r = dg_path_file_exists(u8);
    g_dg_alloc.free_fn(u8);
    return r;
}

int EXPORT dg_path_dir_exists(const char *path)
{
    struct stat st;
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    return (stat(path, &st) == 0 && S_ISDIR(st.st_mode)) ? 1 : 0;
}

int EXPORT dg_path_dir_exists_w(const wchar_t *path)
{
    char *u8 = dg_p_wstr_to_utf8(path);
    int r;
    if (u8 == NULL) {
        return 0;
    }
    r = dg_path_dir_exists(u8);
    g_dg_alloc.free_fn(u8);
    return r;
}

int EXPORT dg_path_mkdir(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    if (dg_path_dir_exists(path)) {
        return 0;
    }
    if (mkdir(path, 0755) == 0) {
        return 0;
    }
    return dg_path_dir_exists(path) ? 0 : -1;
}

int EXPORT dg_path_mkdir_w(const wchar_t *path)
{
    char *u8 = dg_p_wstr_to_utf8(path);
    int r;
    if (u8 == NULL) {
        return -1;
    }
    r = dg_path_mkdir(u8);
    g_dg_alloc.free_fn(u8);
    return r;
}

int EXPORT dg_path_rmdir(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    return (rmdir(path) == 0) ? 0 : -1;
}

int EXPORT dg_path_rmdir_w(const wchar_t *path)
{
    char *u8 = dg_p_wstr_to_utf8(path);
    int r;
    if (u8 == NULL) {
        return -1;
    }
    r = dg_path_rmdir(u8);
    g_dg_alloc.free_fn(u8);
    return r;
}

#endif /* Win32 vs POSIX fs */

int EXPORT dg_path_mkdir_p(const char *path, char sep)
{
    char *buf;
    size_t len;
    size_t rlen;
    size_t i;

    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    if (dg_path_dir_exists(path)) {
        return 0;
    }

    sep = dg_eff_sep(sep);
    buf = dg_path_remove_trailing_sep(path, sep);
    if (buf == NULL) {
        return -1;
    }
    len  = strlen(buf);
    rlen = dg_root_len_a(buf, len, sep);

    for (i = rlen; i < len; i++) {
        if (buf[i] == sep) {
            buf[i] = '\0';
            if (buf[0] != '\0' && dg_path_mkdir(buf) != 0) {
                g_dg_alloc.free_fn(buf);
                return -1;
            }
            buf[i] = sep;
        }
    }

    if (dg_path_mkdir(buf) != 0) {
        g_dg_alloc.free_fn(buf);
        return -1;
    }

    g_dg_alloc.free_fn(buf);
    return 0;
}

int EXPORT dg_path_mkdir_p_w(const wchar_t *path, wchar_t sep)
{
    wchar_t *buf;
    size_t len;
    size_t rlen;
    size_t i;

    if (path == NULL || path[0] == (wchar_t)0) {
        return -1;
    }
    if (dg_path_dir_exists_w(path)) {
        return 0;
    }

#if defined(_WIN32) || defined(_WIN64)
    {
        wchar_t *ext;
        DWORD attr;
        (void)sep;
        ext = dg_path_to_extended_w(path);
        if (ext == NULL) {
            return -1;
        }
        buf = dg_path_remove_trailing_sep_w(ext, (wchar_t)'\\');
        g_dg_alloc.free_fn(ext);
        if (buf == NULL) {
            return -1;
        }
        len  = dg_p_wcslen(buf);
        rlen = dg_root_len_w(buf, len, (wchar_t)'\\');

        for (i = rlen; i < len; i++) {
            if (buf[i] == (wchar_t)'\\') {
                buf[i] = (wchar_t)0;
                attr = GetFileAttributesW(buf);
                if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                    if (!CreateDirectoryW(buf, NULL)) {
                        attr = GetFileAttributesW(buf);
                        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                            g_dg_alloc.free_fn(buf);
                            return -1;
                        }
                    }
                }
                buf[i] = (wchar_t)'\\';
            }
        }

        attr = GetFileAttributesW(buf);
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            if (!CreateDirectoryW(buf, NULL)) {
                attr = GetFileAttributesW(buf);
                if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
                    g_dg_alloc.free_fn(buf);
                    return -1;
                }
            }
        }
        g_dg_alloc.free_fn(buf);
        return 0;
    }
#else
    sep = dg_eff_sep_w(sep);
    buf = dg_path_remove_trailing_sep_w(path, sep);
    if (buf == NULL) {
        return -1;
    }
    len  = dg_p_wcslen(buf);
    rlen = dg_root_len_w(buf, len, sep);

    for (i = rlen; i < len; i++) {
        if (buf[i] == sep) {
            buf[i] = (wchar_t)0;
            if (buf[0] != (wchar_t)0 && dg_path_mkdir_w(buf) != 0) {
                g_dg_alloc.free_fn(buf);
                return -1;
            }
            buf[i] = sep;
        }
    }

    if (dg_path_mkdir_w(buf) != 0) {
        g_dg_alloc.free_fn(buf);
        return -1;
    }

    g_dg_alloc.free_fn(buf);
    return 0;
#endif
}

#define DG_PATH_RMDIR_MAX_DEPTH 256

#if defined(_WIN32) || defined(_WIN64)

static int dg_win_is_dot_or_dotdot_w(const wchar_t *name)
{
    if (name[0] == (wchar_t)'.') {
        if (name[1] == (wchar_t)0) {
            return 1;
        }
        if (name[1] == (wchar_t)'.' && name[2] == (wchar_t)0) {
            return 1;
        }
    }
    return 0;
}

static int dg_win_rmdir_r_ext_w(const wchar_t *ext_dir, int depth)
{
    DWORD attr;
    size_t dlen;
    wchar_t *pattern;
    WIN32_FIND_DATAW fd;
    HANDLE hfind;
    int rc;

    if (ext_dir == NULL || ext_dir[0] == (wchar_t)0 || depth > DG_PATH_RMDIR_MAX_DEPTH) {
        return -1;
    }

    attr = GetFileAttributesW(ext_dir);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        return -1;
    }

    /* Never descend into a directory symlink / NTFS junction reparse point */
    if ((attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        if ((attr & FILE_ATTRIBUTE_READONLY) != 0) {
            SetFileAttributesW(ext_dir, attr & ~(DWORD)FILE_ATTRIBUTE_READONLY);
        }
        return RemoveDirectoryW(ext_dir) ? 0 : -1;
    }

    dlen = dg_p_wcslen(ext_dir);
    if (dlen > (((size_t)-1) / sizeof(wchar_t)) - 3) {
        return -1;
    }

    pattern = (wchar_t *)g_dg_alloc.malloc_fn((dlen + 3) * sizeof(wchar_t));
    if (pattern == NULL) {
        return -1;
    }
    memcpy(pattern, ext_dir, dlen * sizeof(wchar_t));
    if (dlen > 0 && pattern[dlen - 1] == (wchar_t)'\\') {
        pattern[dlen]     = (wchar_t)'*';
        pattern[dlen + 1] = (wchar_t)0;
    } else {
        pattern[dlen]     = (wchar_t)'\\';
        pattern[dlen + 1] = (wchar_t)'*';
        pattern[dlen + 2] = (wchar_t)0;
    }

    rc = 0;
    hfind = FindFirstFileW(pattern, &fd);
    g_dg_alloc.free_fn(pattern);

    if (hfind == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err != ERROR_FILE_NOT_FOUND && err != ERROR_NO_MORE_FILES) {
            return -1;
        }
    } else {
        do {
            size_t nlen;
            size_t clen;
            wchar_t *child;
            int has_sep;

            if (dg_win_is_dot_or_dotdot_w(fd.cFileName)) {
                continue;
            }

            nlen = dg_p_wcslen(fd.cFileName);
            has_sep = (dlen > 0 && ext_dir[dlen - 1] == (wchar_t)'\\') ? 1 : 0;
            if (dlen + (size_t)(has_sep ? 0 : 1) > (((size_t)-1) / sizeof(wchar_t)) - nlen - 1) {
                rc = -1;
                break;
            }
            clen = dlen + (size_t)(has_sep ? 0 : 1) + nlen;
            child = (wchar_t *)g_dg_alloc.malloc_fn((clen + 1) * sizeof(wchar_t));
            if (child == NULL) {
                rc = -1;
                break;
            }
            memcpy(child, ext_dir, dlen * sizeof(wchar_t));
            if (!has_sep) {
                child[dlen] = (wchar_t)'\\';
                memcpy(child + dlen + 1, fd.cFileName, nlen * sizeof(wchar_t));
            } else {
                memcpy(child + dlen, fd.cFileName, nlen * sizeof(wchar_t));
            }
            child[clen] = (wchar_t)0;

            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
                    if ((fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0) {
                        SetFileAttributesW(child, fd.dwFileAttributes & ~(DWORD)FILE_ATTRIBUTE_READONLY);
                    }
                    if (!RemoveDirectoryW(child)) {
                        rc = -1;
                    }
                } else {
                    if (dg_win_rmdir_r_ext_w(child, depth + 1) != 0) {
                        rc = -1;
                    }
                }
            } else {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0) {
                    SetFileAttributesW(child, fd.dwFileAttributes & ~(DWORD)FILE_ATTRIBUTE_READONLY);
                }
                if (!DeleteFileW(child)) {
                    rc = -1;
                }
            }

            g_dg_alloc.free_fn(child);
            if (rc != 0) {
                break;
            }
        } while (FindNextFileW(hfind, &fd));

        FindClose(hfind);
    }

    if (rc != 0) {
        return -1;
    }

    if ((attr & FILE_ATTRIBUTE_READONLY) != 0) {
        SetFileAttributesW(ext_dir, attr & ~(DWORD)FILE_ATTRIBUTE_READONLY);
    }
    return RemoveDirectoryW(ext_dir) ? 0 : -1;
}

int EXPORT dg_path_rmdir_r_w(const wchar_t *path)
{
    wchar_t *trimmed;
    wchar_t *ext;
    wchar_t *clean;
    size_t len;
    size_t rlen;
    int rc;

    if (path == NULL || path[0] == (wchar_t)0) {
        return -1;
    }
    trimmed = dg_path_remove_trailing_sep_w(path, (wchar_t)'\\');
    if (trimmed == NULL) {
        return -1;
    }
    if (dg_win_is_dot_or_dotdot_w(trimmed)) {
        g_dg_alloc.free_fn(trimmed);
        return -1;
    }
    /* Also check forward-slash trailing dot forms like "./" or "../" */
    {
        wchar_t *trimmed_fwd;
        trimmed_fwd = dg_path_remove_trailing_sep_w(trimmed, (wchar_t)'/');
        g_dg_alloc.free_fn(trimmed);
        if (trimmed_fwd == NULL) {
            return -1;
        }
        if (dg_win_is_dot_or_dotdot_w(trimmed_fwd)) {
            g_dg_alloc.free_fn(trimmed_fwd);
            return -1;
        }
        ext = dg_path_to_extended_w(trimmed_fwd);
        g_dg_alloc.free_fn(trimmed_fwd);
    }
    if (ext == NULL) {
        return -1;
    }
    clean = dg_path_remove_trailing_sep_w(ext, (wchar_t)'\\');
    g_dg_alloc.free_fn(ext);
    if (clean == NULL) {
        return -1;
    }

    len  = dg_p_wcslen(clean);
    rlen = dg_root_len_w(clean, len, (wchar_t)'\\');
    if (len == 0 || len <= rlen) {
        g_dg_alloc.free_fn(clean);
        return -1;
    }

    rc = dg_win_rmdir_r_ext_w(clean, 0);
    g_dg_alloc.free_fn(clean);
    return rc;
}

int EXPORT dg_path_rmdir_r(const char *path)
{
    int wneed;
    wchar_t *wpath;
    int rc;

    if (path == NULL || path[0] == '\0') {
        return -1;
    }
    if ((path[0] == '.' && path[1] == '\0') ||
        (path[0] == '.' && path[1] == '.' && path[2] == '\0')) {
        return -1;
    }

    wneed = MultiByteToWideChar(CP_ACP, 0, path, -1, NULL, 0);
    if (wneed <= 0) {
        return -1;
    }
    wpath = (wchar_t *)g_dg_alloc.malloc_fn((size_t)wneed * sizeof(wchar_t));
    if (wpath == NULL) {
        return -1;
    }
    if (MultiByteToWideChar(CP_ACP, 0, path, -1, wpath, wneed) <= 0) {
        g_dg_alloc.free_fn(wpath);
        return -1;
    }

    rc = dg_path_rmdir_r_w(wpath);
    g_dg_alloc.free_fn(wpath);
    return rc;
}

#else /* POSIX */

static int dg_posix_is_dot_or_dotdot(const char *name)
{
    if (name[0] == '.') {
        if (name[1] == '\0') {
            return 1;
        }
        if (name[1] == '.' && name[2] == '\0') {
            return 1;
        }
    }
    return 0;
}

static int dg_posix_rmdir_r_impl(const char *dir, int depth)
{
    struct stat st;
    DIR *dp;
    struct dirent *ent;
    size_t dlen;
    int rc;

    if (dir == NULL || dir[0] == '\0' || depth > DG_PATH_RMDIR_MAX_DEPTH) {
        return -1;
    }

    if (lstat(dir, &st) != 0) {
        return -1;
    }
    /* Never traverse a symlink; caller asked to remove a directory */
    if (!S_ISDIR(st.st_mode)) {
        return -1;
    }

    dp = opendir(dir);
    if (dp == NULL) {
        return -1;
    }

    dlen = strlen(dir);
    rc = 0;

    while ((ent = readdir(dp)) != NULL) {
        size_t nlen;
        size_t clen;
        char *child;
        struct stat cst;
        int has_sep;

        if (dg_posix_is_dot_or_dotdot(ent->d_name)) {
            continue;
        }

        nlen = strlen(ent->d_name);
        has_sep = (dlen > 0 && dir[dlen - 1] == '/') ? 1 : 0;
        if (dlen + (size_t)(has_sep ? 0 : 1) > ((size_t)-1) - nlen - 1) {
            rc = -1;
            break;
        }
        clen = dlen + (size_t)(has_sep ? 0 : 1) + nlen;
        child = (char *)g_dg_alloc.malloc_fn(clen + 1);
        if (child == NULL) {
            rc = -1;
            break;
        }
        memcpy(child, dir, dlen);
        if (!has_sep) {
            child[dlen] = '/';
            memcpy(child + dlen + 1, ent->d_name, nlen);
        } else {
            memcpy(child + dlen, ent->d_name, nlen);
        }
        child[clen] = '\0';

        if (lstat(child, &cst) != 0) {
            rc = -1;
        } else if (S_ISDIR(cst.st_mode)) {
            if (dg_posix_rmdir_r_impl(child, depth + 1) != 0) {
                rc = -1;
            }
        } else {
            if (unlink(child) != 0) {
                rc = -1;
            }
        }

        g_dg_alloc.free_fn(child);
        if (rc != 0) {
            break;
        }
    }

    closedir(dp);
    if (rc != 0) {
        return -1;
    }
    return (rmdir(dir) == 0) ? 0 : -1;
}

int EXPORT dg_path_rmdir_r(const char *path)
{
    char *clean;
    size_t len;
    size_t rlen;
    int rc;

    if (path == NULL || path[0] == '\0' || dg_posix_is_dot_or_dotdot(path)) {
        return -1;
    }

    clean = dg_path_remove_trailing_sep(path, '/');
    if (clean == NULL) {
        return -1;
    }
    if (dg_posix_is_dot_or_dotdot(clean)) {
        g_dg_alloc.free_fn(clean);
        return -1;
    }
    len  = strlen(clean);
    rlen = dg_root_len_a(clean, len, '/');
    if (len == 0 || len <= rlen) {
        g_dg_alloc.free_fn(clean);
        return -1;
    }

    rc = dg_posix_rmdir_r_impl(clean, 0);
    g_dg_alloc.free_fn(clean);
    return rc;
}

int EXPORT dg_path_rmdir_r_w(const wchar_t *path)
{
    char *u8;
    int rc;

    if (path == NULL || path[0] == (wchar_t)0) {
        return -1;
    }
    u8 = dg_p_wstr_to_utf8(path);
    if (u8 == NULL) {
        return -1;
    }
    rc = dg_path_rmdir_r(u8);
    g_dg_alloc.free_fn(u8);
    return rc;
}

#endif /* Win32 vs POSIX rmdir_r */

/****************************************************************************
 * User & system directory discovery (Win32 Known Folders vs POSIX XDG/macOS)
 ****************************************************************************/
#if defined(_WIN32) || defined(_WIN64)

typedef struct dg_win_guid {
    unsigned long  d1;
    unsigned short d2;
    unsigned short d3;
    unsigned char  d4[8];
} dg_win_guid;

typedef HRESULT (WINAPI *dg_shgetknownfolder_fn)(const dg_win_guid *, DWORD, HANDLE, PWSTR *);
typedef void    (WINAPI *dg_cotaskmemfree_fn)(LPVOID);

static char *dg_win_wstr_to_ansi(const wchar_t *ws)
{
    int needed;
    char *out;

    if (ws == NULL) {
        return NULL;
    }
    needed = WideCharToMultiByte(CP_ACP, 0, ws, -1, NULL, 0, NULL, NULL);
    if (needed <= 0) {
        return NULL;
    }
    out = (char *)g_dg_alloc.malloc_fn((size_t)needed);
    if (out == NULL) {
        return NULL;
    }
    if (WideCharToMultiByte(CP_ACP, 0, ws, -1, out, needed, NULL, NULL) <= 0) {
        g_dg_alloc.free_fn(out);
        return NULL;
    }
    return out;
}

static wchar_t *dg_win_getenv_w(const wchar_t *name)
{
    DWORD len;
    wchar_t *buf;

    len = GetEnvironmentVariableW(name, NULL, 0);
    if (len == 0) {
        return NULL;
    }
    buf = (wchar_t *)g_dg_alloc.malloc_fn((size_t)len * sizeof(wchar_t));
    if (buf == NULL) {
        return NULL;
    }
    if (GetEnvironmentVariableW(name, buf, len) == 0) {
        g_dg_alloc.free_fn(buf);
        return NULL;
    }
    return buf;
}

static wchar_t *dg_win_known_folder_w(const dg_win_guid *guid)
{
    HMODULE h_shell;
    HMODULE h_ole;
    FARPROC p_kf_raw;
    FARPROC p_free_raw;
    dg_shgetknownfolder_fn p_kf;
    dg_cotaskmemfree_fn p_free;
    PWSTR os_path = NULL;
    wchar_t *res = NULL;

    h_shell = LoadLibraryA("shell32.dll");
    if (h_shell == NULL) {
        return NULL;
    }
    h_ole = LoadLibraryA("ole32.dll");
    if (h_ole == NULL) {
        FreeLibrary(h_shell);
        return NULL;
    }

    p_kf_raw   = GetProcAddress(h_shell, "SHGetKnownFolderPath");
    p_free_raw = GetProcAddress(h_ole, "CoTaskMemFree");
    if (p_kf_raw != NULL && p_free_raw != NULL) {
        memcpy(&p_kf, &p_kf_raw, sizeof(p_kf));
        memcpy(&p_free, &p_free_raw, sizeof(p_free));
        if (SUCCEEDED(p_kf(guid, 0, NULL, &os_path)) && os_path != NULL) {
            /* Copy into plain malloc() buffer and release OS memory internally */
            res = dg_path_remove_trailing_sep_w((const wchar_t *)os_path, L'\\');
            p_free((LPVOID)os_path);
        }
    }

    FreeLibrary(h_ole);
    FreeLibrary(h_shell);
    return res;
}

wchar_t EXPORT *dg_path_get_user_dir_w(dg_path_folder folder)
{
    static const dg_win_guid k_profile   = {0x5E6C858FUL,0x0E22U,0x4760U,{0x9A,0xFE,0xEA,0x33,0x17,0xB6,0x71,0x73}};
    static const dg_win_guid k_downloads = {0x374DE290UL,0x123FU,0x4565U,{0x91,0x64,0x39,0xC4,0x92,0x5E,0x46,0x7B}};
    static const dg_win_guid k_documents = {0xFDD39AD0UL,0x238FU,0x46AFU,{0xAD,0xB4,0x6C,0x85,0x48,0x03,0x69,0xC7}};
    static const dg_win_guid k_pictures  = {0x33E28130UL,0x4E1EU,0x4676U,{0x83,0x5A,0x98,0x39,0x5C,0x3B,0xC3,0xBB}};
    static const dg_win_guid k_desktop   = {0xB4BFCC3AUL,0xDB2CU,0x424CU,{0xB0,0x29,0x7F,0xE9,0x9A,0x87,0xC6,0x41}};
    static const dg_win_guid k_music     = {0x4BD8D571UL,0x6D19U,0x48D3U,{0xBE,0x97,0x42,0x22,0x20,0x08,0x0E,0x43}};
    static const dg_win_guid k_videos    = {0x18989B1DUL,0x99B5U,0x455BU,{0x84,0x1C,0xAB,0x7C,0x74,0xE4,0xDD,0xFC}};
    static const dg_win_guid k_roaming   = {0x3EB685DBUL,0x65F9U,0x4CF6U,{0xA0,0x3A,0xE3,0xEF,0x65,0x72,0x9F,0x3D}};
    static const dg_win_guid k_local     = {0xF1B32785UL,0x6FBAU,0x4FCFU,{0x9D,0x55,0x7B,0x8E,0x7F,0x15,0x70,0x91}};

    const dg_win_guid *guid = NULL;
    const wchar_t *sub = NULL;
    wchar_t *res;
    wchar_t *home;

    if (folder == DG_FOLDER_TEMP) {
        DWORD need = GetTempPathW(0, NULL);
        wchar_t *tmp;
        if (need == 0) {
            return NULL;
        }
        tmp = (wchar_t *)g_dg_alloc.malloc_fn(((size_t)need + 1) * sizeof(wchar_t));
        if (tmp == NULL) {
            return NULL;
        }
        if (GetTempPathW(need + 1, tmp) == 0) {
            g_dg_alloc.free_fn(tmp);
            return NULL;
        }
        res = dg_path_remove_trailing_sep_w(tmp, L'\\');
        g_dg_alloc.free_fn(tmp);
        return res;
    }

    switch (folder) {
        case DG_FOLDER_HOME:      guid = &k_profile;   break;
        case DG_FOLDER_DOWNLOADS: guid = &k_downloads; sub = L"Downloads"; break;
        case DG_FOLDER_DOCUMENTS: guid = &k_documents; sub = L"Documents"; break;
        case DG_FOLDER_PICTURES:  guid = &k_pictures;  sub = L"Pictures";  break;
        case DG_FOLDER_DESKTOP:   guid = &k_desktop;   sub = L"Desktop";   break;
        case DG_FOLDER_MUSIC:     guid = &k_music;     sub = L"Music";     break;
        case DG_FOLDER_VIDEOS:    guid = &k_videos;    sub = L"Videos";    break;
        case DG_FOLDER_CONFIG:    guid = &k_roaming;   break;
        case DG_FOLDER_CACHE:
        case DG_FOLDER_DATA:      guid = &k_local;     break;
        default:                  return NULL;
    }

    res = dg_win_known_folder_w(guid);
    if (res != NULL) {
        return res;
    }

    /* Fallback to environment variables if Known Folder API unavailable */
    if (folder == DG_FOLDER_CONFIG) {
        return dg_win_getenv_w(L"APPDATA");
    }
    if (folder == DG_FOLDER_CACHE || folder == DG_FOLDER_DATA) {
        return dg_win_getenv_w(L"LOCALAPPDATA");
    }
    home = dg_win_getenv_w(L"USERPROFILE");
    if (home == NULL) {
        return NULL;
    }
    if (sub == NULL) {
        res = dg_path_remove_trailing_sep_w(home, L'\\');
        g_dg_alloc.free_fn(home);
        return res;
    }
    res = dg_path_combine_w(home, sub, L'\\');
    g_dg_alloc.free_fn(home);
    return res;
}

char EXPORT *dg_path_get_user_dir(dg_path_folder folder)
{
    wchar_t *wp = dg_path_get_user_dir_w(folder);
    char *res;
    if (wp == NULL) {
        return NULL;
    }
    res = dg_win_wstr_to_ansi(wp);
    g_dg_alloc.free_fn(wp);
    return res;
}

wchar_t EXPORT *dg_path_get_current_dir_w(void)
{
    DWORD need = GetCurrentDirectoryW(0, NULL);
    wchar_t *buf;
    if (need == 0) {
        return NULL;
    }
    buf = (wchar_t *)g_dg_alloc.malloc_fn(((size_t)need + 1) * sizeof(wchar_t));
    if (buf == NULL) {
        return NULL;
    }
    if (GetCurrentDirectoryW(need + 1, buf) == 0) {
        g_dg_alloc.free_fn(buf);
        return NULL;
    }
    return buf;
}

char EXPORT *dg_path_get_current_dir(void)
{
    wchar_t *wp = dg_path_get_current_dir_w();
    char *res;
    if (wp == NULL) {
        return NULL;
    }
    res = dg_win_wstr_to_ansi(wp);
    g_dg_alloc.free_fn(wp);
    return res;
}

#else /* POSIX: Linux, macOS, BSD */

static char *dg_posix_home(void)
{
    const char *env = getenv("HOME");
    struct passwd *pw;

    if (env != NULL && env[0] != '\0') {
        return dg_path_remove_trailing_sep(env, '/');
    }
    pw = getpwuid(getuid());
    if (pw != NULL && pw->pw_dir != NULL && pw->pw_dir[0] != '\0') {
        return dg_path_remove_trailing_sep(pw->pw_dir, '/');
    }
    return NULL;
}

static char *dg_posix_xdg_user_dir(const char *home, const char *xdg_key)
{
    const char *cfg_env = getenv("XDG_CONFIG_HOME");
    char *cfg_dir;
    char *dirs_file;
    FILE *fp;
    char line[1024];
    size_t klen;
    char *found = NULL;

    if (cfg_env != NULL && cfg_env[0] != '\0') {
        cfg_dir = dg_path_remove_trailing_sep(cfg_env, '/');
    } else {
        cfg_dir = dg_path_combine(home, ".config", '/');
    }
    if (cfg_dir == NULL) {
        return NULL;
    }
    dirs_file = dg_path_combine(cfg_dir, "user-dirs.dirs", '/');
    g_dg_alloc.free_fn(cfg_dir);
    if (dirs_file == NULL) {
        return NULL;
    }

    fp = fopen(dirs_file, "r");
    g_dg_alloc.free_fn(dirs_file);
    if (fp == NULL) {
        return NULL;
    }

    klen = strlen(xdg_key);
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        const char *p = line;
        const char *q;
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '#' || *p == '\0' || *p == '\n') {
            continue;
        }
        if (strncmp(p, xdg_key, klen) == 0 && p[klen] == '=') {
            p += klen + 1;
            if (*p == '"') {
                p++;
                q = strchr(p, '"');
                if (q != NULL) {
                    size_t vlen = (size_t)(q - p);
                    if (vlen >= 5 && strncmp(p, "$HOME", 5) == 0 &&
                        (vlen == 5 || p[5] == '/')) {
                        char *rel = dg_p_strndup(p + ((vlen > 5) ? 6 : 5),
                                                 (vlen > 5) ? (vlen - 6) : 0);
                        if (rel != NULL) {
                            found = dg_path_combine(home, rel, '/');
                            g_dg_alloc.free_fn(rel);
                        }
                    } else {
                        found = dg_p_strndup(p, vlen);
                    }
                    break;
                }
            }
        }
    }

    fclose(fp);
    if (found != NULL) {
        char *clean = dg_path_remove_trailing_sep(found, '/');
        g_dg_alloc.free_fn(found);
        return clean;
    }
    return NULL;
}

char EXPORT *dg_path_get_user_dir(dg_path_folder folder)
{
    const char *env;
    char *home;
    char *res;

    if (folder == DG_FOLDER_TEMP) {
        env = getenv("TMPDIR");
        if (env != NULL && env[0] != '\0') {
            return dg_path_remove_trailing_sep(env, '/');
        }
        return dg_p_strndup("/tmp", 4);
    }

    home = dg_posix_home();
    if (home == NULL) {
        return NULL;
    }

    switch (folder) {
        case DG_FOLDER_HOME:
            return home;

        case DG_FOLDER_CONFIG:
#if defined(__APPLE__)
            res = dg_path_combine(home, "Library/Application Support", '/');
            g_dg_alloc.free_fn(home);
            return res;
#else
            env = getenv("XDG_CONFIG_HOME");
            if (env != NULL && env[0] != '\0') {
                g_dg_alloc.free_fn(home);
                return dg_path_remove_trailing_sep(env, '/');
            }
            res = dg_path_combine(home, ".config", '/');
            g_dg_alloc.free_fn(home);
            return res;
#endif

        case DG_FOLDER_CACHE:
#if defined(__APPLE__)
            res = dg_path_combine(home, "Library/Caches", '/');
            g_dg_alloc.free_fn(home);
            return res;
#else
            env = getenv("XDG_CACHE_HOME");
            if (env != NULL && env[0] != '\0') {
                g_dg_alloc.free_fn(home);
                return dg_path_remove_trailing_sep(env, '/');
            }
            res = dg_path_combine(home, ".cache", '/');
            g_dg_alloc.free_fn(home);
            return res;
#endif

        case DG_FOLDER_DATA:
#if defined(__APPLE__)
            res = dg_path_combine(home, "Library/Application Support", '/');
            g_dg_alloc.free_fn(home);
            return res;
#else
            env = getenv("XDG_DATA_HOME");
            if (env != NULL && env[0] != '\0') {
                g_dg_alloc.free_fn(home);
                return dg_path_remove_trailing_sep(env, '/');
            }
            res = dg_path_combine(home, ".local/share", '/');
            g_dg_alloc.free_fn(home);
            return res;
#endif

        case DG_FOLDER_DOWNLOADS:
            res = dg_posix_xdg_user_dir(home, "XDG_DOWNLOAD_DIR");
            if (res == NULL) res = dg_path_combine(home, "Downloads", '/');
            g_dg_alloc.free_fn(home);
            return res;

        case DG_FOLDER_DOCUMENTS:
            res = dg_posix_xdg_user_dir(home, "XDG_DOCUMENTS_DIR");
            if (res == NULL) res = dg_path_combine(home, "Documents", '/');
            g_dg_alloc.free_fn(home);
            return res;

        case DG_FOLDER_PICTURES:
            res = dg_posix_xdg_user_dir(home, "XDG_PICTURES_DIR");
            if (res == NULL) res = dg_path_combine(home, "Pictures", '/');
            g_dg_alloc.free_fn(home);
            return res;

        case DG_FOLDER_DESKTOP:
            res = dg_posix_xdg_user_dir(home, "XDG_DESKTOP_DIR");
            if (res == NULL) res = dg_path_combine(home, "Desktop", '/');
            g_dg_alloc.free_fn(home);
            return res;

        case DG_FOLDER_MUSIC:
            res = dg_posix_xdg_user_dir(home, "XDG_MUSIC_DIR");
            if (res == NULL) res = dg_path_combine(home, "Music", '/');
            g_dg_alloc.free_fn(home);
            return res;

        case DG_FOLDER_VIDEOS:
            res = dg_posix_xdg_user_dir(home, "XDG_VIDEOS_DIR");
            if (res == NULL) res = dg_path_combine(home, "Videos", '/');
            g_dg_alloc.free_fn(home);
            return res;

        default:
            g_dg_alloc.free_fn(home);
            return NULL;
    }
}

wchar_t EXPORT *dg_path_get_user_dir_w(dg_path_folder folder)
{
    char *p = dg_path_get_user_dir(folder);
    wchar_t *w;
    if (p == NULL) {
        return NULL;
    }
    w = dg_p_utf8_to_wstr(p);
    g_dg_alloc.free_fn(p);
    return w;
}

char EXPORT *dg_path_get_current_dir(void)
{
    size_t cap = 256;
    char *buf;

    for (;;) {
        buf = (char *)g_dg_alloc.malloc_fn(cap);
        if (buf == NULL) {
            return NULL;
        }
        if (getcwd(buf, cap) != NULL) {
            return buf;
        }
        g_dg_alloc.free_fn(buf);
#ifdef ERANGE
        if (errno != ERANGE) {
            return NULL;
        }
#endif
        if (cap > ((size_t)-1) / 2) {
            return NULL;
        }
        cap *= 2;
    }
}

wchar_t EXPORT *dg_path_get_current_dir_w(void)
{
    char *p = dg_path_get_current_dir();
    wchar_t *w;
    if (p == NULL) {
        return NULL;
    }
    w = dg_p_utf8_to_wstr(p);
    g_dg_alloc.free_fn(p);
    return w;
}

#endif /* Win32 vs POSIX user dirs */

/****************************************************************************
 * Convenience Delphi TPath-style user directory shorthands (all free()-able)
 ****************************************************************************/
char EXPORT *dg_path_get_home_dir(void)         { return dg_path_get_user_dir(DG_FOLDER_HOME); }
wchar_t EXPORT *dg_path_get_home_dir_w(void)    { return dg_path_get_user_dir_w(DG_FOLDER_HOME); }
char EXPORT *dg_path_get_downloads_dir(void)    { return dg_path_get_user_dir(DG_FOLDER_DOWNLOADS); }
wchar_t EXPORT *dg_path_get_downloads_dir_w(void){ return dg_path_get_user_dir_w(DG_FOLDER_DOWNLOADS); }
char EXPORT *dg_path_get_documents_dir(void)    { return dg_path_get_user_dir(DG_FOLDER_DOCUMENTS); }
wchar_t EXPORT *dg_path_get_documents_dir_w(void){ return dg_path_get_user_dir_w(DG_FOLDER_DOCUMENTS); }
char EXPORT *dg_path_get_pictures_dir(void)     { return dg_path_get_user_dir(DG_FOLDER_PICTURES); }
wchar_t EXPORT *dg_path_get_pictures_dir_w(void){ return dg_path_get_user_dir_w(DG_FOLDER_PICTURES); }
char EXPORT *dg_path_get_desktop_dir(void)      { return dg_path_get_user_dir(DG_FOLDER_DESKTOP); }
wchar_t EXPORT *dg_path_get_desktop_dir_w(void) { return dg_path_get_user_dir_w(DG_FOLDER_DESKTOP); }
char EXPORT *dg_path_get_music_dir(void)        { return dg_path_get_user_dir(DG_FOLDER_MUSIC); }
wchar_t EXPORT *dg_path_get_music_dir_w(void)   { return dg_path_get_user_dir_w(DG_FOLDER_MUSIC); }
char EXPORT *dg_path_get_videos_dir(void)       { return dg_path_get_user_dir(DG_FOLDER_VIDEOS); }
wchar_t EXPORT *dg_path_get_videos_dir_w(void)  { return dg_path_get_user_dir_w(DG_FOLDER_VIDEOS); }
char EXPORT *dg_path_get_config_dir(void)       { return dg_path_get_user_dir(DG_FOLDER_CONFIG); }
wchar_t EXPORT *dg_path_get_config_dir_w(void)  { return dg_path_get_user_dir_w(DG_FOLDER_CONFIG); }
char EXPORT *dg_path_get_cache_dir(void)        { return dg_path_get_user_dir(DG_FOLDER_CACHE); }
wchar_t EXPORT *dg_path_get_cache_dir_w(void)   { return dg_path_get_user_dir_w(DG_FOLDER_CACHE); }
char EXPORT *dg_path_get_data_dir(void)         { return dg_path_get_user_dir(DG_FOLDER_DATA); }
wchar_t EXPORT *dg_path_get_data_dir_w(void)    { return dg_path_get_user_dir_w(DG_FOLDER_DATA); }
char EXPORT *dg_path_get_temp_dir(void)         { return dg_path_get_user_dir(DG_FOLDER_TEMP); }
wchar_t EXPORT *dg_path_get_temp_dir_w(void)    { return dg_path_get_user_dir_w(DG_FOLDER_TEMP); }
