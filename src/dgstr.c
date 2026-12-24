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
 * @file dgstr.c
 * @brief Portable strict ANSI C89 extended string & memory routines implementation.
 *
 * Optimizations:
 *  - Locale-independent 256-byte ASCII case-folding tables (unsigned-char safe).
 *  - O(1) 256-bit delimiter bitset + single-char fast path in dg_strtok_r/dg_strsep.
 *  - Boyer-Moore-Horspool bad-character skipping in dg_memmem and dg_strcasestr.
 *  - Overflow-checked heap allocations for all dg_strdup / dg_strndup / dg_memdup routines.
 *  - Pure C89 wide-string primitives requiring no <wchar.h>.
 */

#define DG_STR_NO_COMPAT
#include "libdglib.h"
#include "dgstr.h"
#include <stdlib.h>
#include <string.h>

/* Optional custom allocator hooks (override at compile time for leak testing) */
#ifndef DG_STR_MALLOC
#  define DG_STR_MALLOC(sz) g_dg_alloc.malloc_fn(sz)
#endif
#ifndef DG_STR_FREE
#  define DG_STR_FREE(ptr) g_dg_alloc.free_fn(ptr)
#endif

/****************************************************************************
 * 256-byte ASCII case-folding lookup tables (zero locale overhead, no UB)
 ****************************************************************************/
static const unsigned char k_ascii_lower[256] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,
    0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,0x1C,0x1D,0x1E,0x1F,
    0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2A,0x2B,0x2C,0x2D,0x2E,0x2F,
    0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,
    0x40,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x6B,0x6C,0x6D,0x6E,0x6F,
    0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x5B,0x5C,0x5D,0x5E,0x5F,
    0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x6B,0x6C,0x6D,0x6E,0x6F,
    0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x7B,0x7C,0x7D,0x7E,0x7F,
    0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8A,0x8B,0x8C,0x8D,0x8E,0x8F,
    0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9A,0x9B,0x9C,0x9D,0x9E,0x9F,
    0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xAF,
    0xB0,0xB1,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB8,0xB9,0xBA,0xBB,0xBC,0xBD,0xBE,0xBF,
    0xC0,0xC1,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xCB,0xCC,0xCD,0xCE,0xCF,
    0xD0,0xD1,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,
    0xE0,0xE1,0xE2,0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xEB,0xEC,0xED,0xEE,0xEF,
    0xF0,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF
};

static const unsigned char k_ascii_upper[256] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,
    0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,0x1C,0x1D,0x1E,0x1F,
    0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2A,0x2B,0x2C,0x2D,0x2E,0x2F,
    0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,
    0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x4B,0x4C,0x4D,0x4E,0x4F,
    0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5A,0x5B,0x5C,0x5D,0x5E,0x5F,
    0x60,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x4B,0x4C,0x4D,0x4E,0x4F,
    0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5A,0x7B,0x7C,0x7D,0x7E,0x7F,
    0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8A,0x8B,0x8C,0x8D,0x8E,0x8F,
    0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9A,0x9B,0x9C,0x9D,0x9E,0x9F,
    0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xAF,
    0xB0,0xB1,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB8,0xB9,0xBA,0xBB,0xBC,0xBD,0xBE,0xBF,
    0xC0,0xC1,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xCB,0xCC,0xCD,0xCE,0xCF,
    0xD0,0xD1,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,
    0xE0,0xE1,0xE2,0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xEB,0xEC,0xED,0xEE,0xEF,
    0xF0,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF
};

static wchar_t dg_wlower_ascii(wchar_t c)
{
    if (c >= (wchar_t)'A' && c <= (wchar_t)'Z') {
        return (wchar_t)(c + ((wchar_t)'a' - (wchar_t)'A'));
    }
    return c;
}

static wchar_t dg_wupper_ascii(wchar_t c)
{
    if (c >= (wchar_t)'a' && c <= (wchar_t)'z') {
        return (wchar_t)(c - ((wchar_t)'a' - (wchar_t)'A'));
    }
    return c;
}

static int dg_is_ascii_space(unsigned char c)
{
    return (c == ' ' || c == '\t' || c == '\n' ||
            c == '\r' || c == '\v' || c == '\f') ? 1 : 0;
}

static int dg_is_ascii_space_w(wchar_t c)
{
    unsigned long cp = (unsigned long)c;
    if (cp <= 0x20UL) {
        return (cp == ' ' || cp == '\t' || cp == '\n' ||
                cp == '\r' || cp == '\v' || cp == '\f') ? 1 : 0;
    }
    return (cp == 0x00A0UL || cp == 0x1680UL ||
            (cp >= 0x2000UL && cp <= 0x200AUL) ||
            cp == 0x2028UL || cp == 0x2029UL ||
            cp == 0x202FUL || cp == 0x205FUL || cp == 0x3000UL) ? 1 : 0;
}

static void dg_wfill_spaces(wchar_t *dst, size_t count)
{
    size_t i;
    for (i = 0; i < count; i++) {
        dst[i] = (wchar_t)' ';
    }
}

/* 256-bit delimiter bitset helpers for O(1) multi-delimiter tokenization */
static void dg_delim_set_build(unsigned char bits[32], const char *delim)
{
    const unsigned char *p;
    memset(bits, 0, 32);
    for (p = (const unsigned char *)delim; *p != 0; p++) {
        bits[*p >> 3] = (unsigned char)(bits[*p >> 3] | (unsigned char)(1U << (*p & 7U)));
    }
}

static int dg_delim_set_has(const unsigned char bits[32], unsigned char c)
{
    return (bits[c >> 3] & (unsigned char)(1U << (c & 7U))) ? 1 : 0;
}

static int dg_wdelim_has(const wchar_t *delim, wchar_t ch)
{
    const wchar_t *p;
    for (p = delim; *p != (wchar_t)0; p++) {
        if (*p == ch) {
            return 1;
        }
    }
    return 0;
}

/* Internal state for non-reentrant dg_strtok / dg_strtok_w wrappers */
static char    *g_strtok_save   = NULL;
static wchar_t *g_strtok_save_w = NULL;

/****************************************************************************
 * Length, endpoints, and core wide helpers
 ****************************************************************************/
char EXPORT *dg_strend(const char *s)
{
    if (s == NULL) {
        return NULL;
    }
    return (char *)(s + strlen(s));
}

wchar_t EXPORT *dg_strend_w(const wchar_t *s)
{
    if (s == NULL) {
        return NULL;
    }
    while (*s != (wchar_t)0) {
        s++;
    }
    return (wchar_t *)s;
}

size_t EXPORT dg_strnlen(const char *s, size_t maxlen)
{
    const char *p;
    if (s == NULL || maxlen == 0) {
        return 0;
    }
    p = (const char *)memchr(s, '\0', maxlen);
    return (p != NULL) ? (size_t)(p - s) : maxlen;
}

size_t EXPORT dg_strnlen_w(const wchar_t *s, size_t maxlen)
{
    size_t n;
    if (s == NULL) {
        return 0;
    }
    n = 0;
    while (n < maxlen && s[n] != (wchar_t)0) {
        n++;
    }
    return n;
}

size_t EXPORT dg_wcslen(const wchar_t *s)
{
    const wchar_t *p;
    if (s == NULL) {
        return 0;
    }
    p = s;
    while (*p != (wchar_t)0) {
        p++;
    }
    return (size_t)(p - s);
}

int EXPORT dg_wcscmp(const wchar_t *a, const wchar_t *b)
{
    if (a == b) {
        return 0;
    }
    if (a == NULL) {
        return (b[0] == (wchar_t)0) ? 0 : -1;
    }
    if (b == NULL) {
        return (a[0] == (wchar_t)0) ? 0 : 1;
    }
    while (*a != (wchar_t)0 && *a == *b) {
        a++;
        b++;
    }
    if (*a == *b) {
        return 0;
    }
    return (*a < *b) ? -1 : 1;
}

int EXPORT dg_wcsncmp(const wchar_t *a, const wchar_t *b, size_t n)
{
    if (n == 0 || a == b) {
        return 0;
    }
    if (a == NULL) {
        return (b[0] == (wchar_t)0) ? 0 : -1;
    }
    if (b == NULL) {
        return (a[0] == (wchar_t)0) ? 0 : 1;
    }
    while (n > 0) {
        if (*a != *b) {
            return (*a < *b) ? -1 : 1;
        }
        if (*a == (wchar_t)0) {
            return 0;
        }
        a++;
        b++;
        n--;
    }
    return 0;
}

wchar_t EXPORT *dg_wcschr(const wchar_t *s, wchar_t ch)
{
    if (s == NULL) {
        return NULL;
    }
    while (*s != (wchar_t)0) {
        if (*s == ch) {
            return (wchar_t *)s;
        }
        s++;
    }
    return (ch == (wchar_t)0) ? (wchar_t *)s : NULL;
}

wchar_t EXPORT *dg_wcsrchr(const wchar_t *s, wchar_t ch)
{
    const wchar_t *last;
    if (s == NULL) {
        return NULL;
    }
    last = NULL;
    while (*s != (wchar_t)0) {
        if (*s == ch) {
            last = s;
        }
        s++;
    }
    if (ch == (wchar_t)0) {
        return (wchar_t *)s;
    }
    return (wchar_t *)last;
}

wchar_t EXPORT *dg_wcsstr(const wchar_t *haystack, const wchar_t *needle)
{
    size_t nlen;
    wchar_t first;
    const wchar_t *p;

    if (haystack == NULL || needle == NULL) {
        return NULL;
    }
    if (needle[0] == (wchar_t)0) {
        return (wchar_t *)haystack;
    }
    first = needle[0];
    nlen = dg_wcslen(needle);
    if (nlen == 1) {
        return dg_wcschr(haystack, first);
    }

    p = haystack;
    while ((p = dg_wcschr(p, first)) != NULL) {
        if (dg_wcsncmp(p + 1, needle + 1, nlen - 1) == 0) {
            return (wchar_t *)p;
        }
        p++;
    }
    return NULL;
}

char EXPORT *dg_strchrnul(const char *s, int ch)
{
    unsigned char target;
    const unsigned char *p;

    if (s == NULL) {
        return NULL;
    }
    target = (unsigned char)ch;
    for (p = (const unsigned char *)s; *p != 0 && *p != target; p++) {
    }
    return (char *)p;
}

wchar_t EXPORT *dg_strchrnul_w(const wchar_t *s, wchar_t ch)
{
    if (s == NULL) {
        return NULL;
    }
    while (*s != (wchar_t)0 && *s != ch) {
        s++;
    }
    return (wchar_t *)s;
}

/****************************************************************************
 * Safe bounded copy & concatenation
 ****************************************************************************/
char EXPORT *dg_stpcpy(char *dst, const char *src)
{
    size_t len;
    if (dst == NULL || src == NULL) {
        return NULL;
    }
    len = strlen(src);
    memcpy(dst, src, len + 1);
    return dst + len;
}

wchar_t EXPORT *dg_stpcpy_w(wchar_t *dst, const wchar_t *src)
{
    size_t len;
    if (dst == NULL || src == NULL) {
        return NULL;
    }
    len = dg_wcslen(src);
    memcpy(dst, src, (len + 1) * sizeof(wchar_t));
    return dst + len;
}

char EXPORT *dg_stpncpy(char *dst, const char *src, size_t n)
{
    size_t len;
    if (dst == NULL || src == NULL) {
        return NULL;
    }
    len = dg_strnlen(src, n);
    if (len > 0) {
        memcpy(dst, src, len);
    }
    if (len < n) {
        memset(dst + len, 0, n - len);
    }
    return dst + len;
}

wchar_t EXPORT *dg_stpncpy_w(wchar_t *dst, const wchar_t *src, size_t n)
{
    size_t len;
    size_t i;
    if (dst == NULL || src == NULL) {
        return NULL;
    }
    len = dg_strnlen_w(src, n);
    if (len > 0) {
        memcpy(dst, src, len * sizeof(wchar_t));
    }
    for (i = len; i < n; i++) {
        dst[i] = (wchar_t)0;
    }
    return dst + len;
}

size_t EXPORT dg_strlcpy(char *dst, const char *src, size_t dst_size)
{
    size_t slen;
    size_t copy;

    if (src == NULL) {
        src = "";
    }
    slen = strlen(src);
    if (dst != NULL && dst_size > 0) {
        copy = (slen >= dst_size) ? (dst_size - 1) : slen;
        if (copy > 0) {
            memcpy(dst, src, copy);
        }
        dst[copy] = '\0';
    }
    return slen;
}

size_t EXPORT dg_strlcpy_w(wchar_t *dst, const wchar_t *src, size_t dst_units)
{
    size_t slen;
    size_t copy;

    if (src == NULL) {
        src = L"";
    }
    slen = dg_wcslen(src);
    if (dst != NULL && dst_units > 0) {
        copy = (slen >= dst_units) ? (dst_units - 1) : slen;
        if (copy > 0) {
            memcpy(dst, src, copy * sizeof(wchar_t));
        }
        dst[copy] = (wchar_t)0;
    }
    return slen;
}

size_t EXPORT dg_strlcat(char *dst, const char *src, size_t dst_size)
{
    size_t dlen;
    size_t slen;
    size_t avail;
    size_t copy;

    if (src == NULL) {
        src = "";
    }
    slen = strlen(src);
    if (dst == NULL || dst_size == 0) {
        return slen;
    }
    dlen = dg_strnlen(dst, dst_size);
    if (dlen == dst_size) {
        return dst_size + slen;
    }
    avail = dst_size - dlen - 1;
    copy = (slen < avail) ? slen : avail;
    if (copy > 0) {
        memcpy(dst + dlen, src, copy);
    }
    dst[dlen + copy] = '\0';
    return dlen + slen;
}

size_t EXPORT dg_strlcat_w(wchar_t *dst, const wchar_t *src, size_t dst_units)
{
    size_t dlen;
    size_t slen;
    size_t avail;
    size_t copy;

    if (src == NULL) {
        src = L"";
    }
    slen = dg_wcslen(src);
    if (dst == NULL || dst_units == 0) {
        return slen;
    }
    dlen = dg_strnlen_w(dst, dst_units);
    if (dlen == dst_units) {
        return dst_units + slen;
    }
    avail = dst_units - dlen - 1;
    copy = (slen < avail) ? slen : avail;
    if (copy > 0) {
        memcpy(dst + dlen, src, copy * sizeof(wchar_t));
    }
    dst[dlen + copy] = (wchar_t)0;
    return dlen + slen;
}

/****************************************************************************
 * Heap duplication & DLL-safe release
 ****************************************************************************/
char EXPORT *dg_strdup(const char *s)
{
    size_t len;
    char *copy;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    if (len == (size_t)-1) {
        return NULL;
    }
    copy = (char *)DG_STR_MALLOC(len + 1);
    if (copy != NULL) {
        memcpy(copy, s, len + 1);
    }
    return copy;
}

wchar_t EXPORT *dg_strdup_w(const wchar_t *s)
{
    size_t len;
    wchar_t *copy;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    if (len > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    copy = (wchar_t *)DG_STR_MALLOC((len + 1) * sizeof(wchar_t));
    if (copy != NULL) {
        memcpy(copy, s, (len + 1) * sizeof(wchar_t));
    }
    return copy;
}

char EXPORT *dg_strndup(const char *s, size_t n)
{
    size_t len;
    char *copy;

    if (s == NULL) {
        return NULL;
    }
    len = dg_strnlen(s, n);
    if (len == (size_t)-1) {
        return NULL;
    }
    copy = (char *)DG_STR_MALLOC(len + 1);
    if (copy != NULL) {
        if (len > 0) {
            memcpy(copy, s, len);
        }
        copy[len] = '\0';
    }
    return copy;
}

wchar_t EXPORT *dg_strndup_w(const wchar_t *s, size_t n)
{
    size_t len;
    wchar_t *copy;

    if (s == NULL) {
        return NULL;
    }
    len = dg_strnlen_w(s, n);
    if (len > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    copy = (wchar_t *)DG_STR_MALLOC((len + 1) * sizeof(wchar_t));
    if (copy != NULL) {
        if (len > 0) {
            memcpy(copy, s, len * sizeof(wchar_t));
        }
        copy[len] = (wchar_t)0;
    }
    return copy;
}

void EXPORT *dg_memdup(const void *src, size_t n)
{
    void *copy;
    if (src == NULL || n == 0) {
        return NULL;
    }
    copy = DG_STR_MALLOC(n);
    if (copy != NULL) {
        memcpy(copy, src, n);
    }
    return copy;
}

void EXPORT dg_strfree(void *ptr)
{
    DG_STR_FREE(ptr);
}

/****************************************************************************
 * Reentrant tokenization & field splitting
 ****************************************************************************/
char EXPORT *dg_strtok_r(char *str, const char *delim, char **saveptr)
{
    char *tok;
    unsigned char bits[32];
    unsigned char d0;

    if (saveptr == NULL) {
        return NULL;
    }
    if (str == NULL) {
        str = *saveptr;
    }
    if (str == NULL) {
        return NULL;
    }

    if (delim == NULL || delim[0] == '\0') {
        if (*str == '\0') {
            *saveptr = NULL;
            return NULL;
        }
        *saveptr = NULL;
        return str;
    }

    /* Fast path for single-character delimiter */
    if (delim[1] == '\0') {
        d0 = (unsigned char)delim[0];
        while (*str != '\0' && (unsigned char)*str == d0) {
            str++;
        }
        if (*str == '\0') {
            *saveptr = NULL;
            return NULL;
        }
        tok = str;
        while (*str != '\0' && (unsigned char)*str != d0) {
            str++;
        }
        if (*str == '\0') {
            *saveptr = NULL;
        } else {
            *str = '\0';
            *saveptr = str + 1;
        }
        return tok;
    }

    /* Multi-character delimiter: O(1) per-byte 256-bit table lookup */
    dg_delim_set_build(bits, delim);
    while (*str != '\0' && dg_delim_set_has(bits, (unsigned char)*str)) {
        str++;
    }
    if (*str == '\0') {
        *saveptr = NULL;
        return NULL;
    }
    tok = str;
    while (*str != '\0' && !dg_delim_set_has(bits, (unsigned char)*str)) {
        str++;
    }
    if (*str == '\0') {
        *saveptr = NULL;
    } else {
        *str = '\0';
        *saveptr = str + 1;
    }
    return tok;
}

wchar_t EXPORT *dg_strtok_r_w(wchar_t *str, const wchar_t *delim, wchar_t **saveptr)
{
    wchar_t *tok;
    wchar_t d0;

    if (saveptr == NULL) {
        return NULL;
    }
    if (str == NULL) {
        str = *saveptr;
    }
    if (str == NULL) {
        return NULL;
    }

    if (delim == NULL || delim[0] == (wchar_t)0) {
        if (*str == (wchar_t)0) {
            *saveptr = NULL;
            return NULL;
        }
        *saveptr = NULL;
        return str;
    }

    if (delim[1] == (wchar_t)0) {
        d0 = delim[0];
        while (*str != (wchar_t)0 && *str == d0) {
            str++;
        }
        if (*str == (wchar_t)0) {
            *saveptr = NULL;
            return NULL;
        }
        tok = str;
        while (*str != (wchar_t)0 && *str != d0) {
            str++;
        }
        if (*str == (wchar_t)0) {
            *saveptr = NULL;
        } else {
            *str = (wchar_t)0;
            *saveptr = str + 1;
        }
        return tok;
    }

    while (*str != (wchar_t)0 && dg_wdelim_has(delim, *str)) {
        str++;
    }
    if (*str == (wchar_t)0) {
        *saveptr = NULL;
        return NULL;
    }
    tok = str;
    while (*str != (wchar_t)0 && !dg_wdelim_has(delim, *str)) {
        str++;
    }
    if (*str == (wchar_t)0) {
        *saveptr = NULL;
    } else {
        *str = (wchar_t)0;
        *saveptr = str + 1;
    }
    return tok;
}

char EXPORT *dg_strtok(char *str, const char *delim)
{
    return dg_strtok_r(str, delim, &g_strtok_save);
}

wchar_t EXPORT *dg_strtok_w(wchar_t *str, const wchar_t *delim)
{
    return dg_strtok_r_w(str, delim, &g_strtok_save_w);
}

char EXPORT *dg_strsep(char **stringp, const char *delim)
{
    char *tok;
    char *p;
    unsigned char bits[32];
    unsigned char d0;

    if (stringp == NULL || *stringp == NULL) {
        return NULL;
    }
    tok = *stringp;
    if (delim == NULL || delim[0] == '\0') {
        *stringp = NULL;
        return tok;
    }

    if (delim[1] == '\0') {
        d0 = (unsigned char)delim[0];
        p = tok;
        while (*p != '\0' && (unsigned char)*p != d0) {
            p++;
        }
    } else {
        dg_delim_set_build(bits, delim);
        p = tok;
        while (*p != '\0' && !dg_delim_set_has(bits, (unsigned char)*p)) {
            p++;
        }
    }

    if (*p == '\0') {
        *stringp = NULL;
    } else {
        *p = '\0';
        *stringp = p + 1;
    }
    return tok;
}

wchar_t EXPORT *dg_strsep_w(wchar_t **stringp, const wchar_t *delim)
{
    wchar_t *tok;
    wchar_t *p;
    wchar_t d0;

    if (stringp == NULL || *stringp == NULL) {
        return NULL;
    }
    tok = *stringp;
    if (delim == NULL || delim[0] == (wchar_t)0) {
        *stringp = NULL;
        return tok;
    }

    if (delim[1] == (wchar_t)0) {
        d0 = delim[0];
        p = tok;
        while (*p != (wchar_t)0 && *p != d0) {
            p++;
        }
    } else {
        p = tok;
        while (*p != (wchar_t)0 && !dg_wdelim_has(delim, *p)) {
            p++;
        }
    }

    if (*p == (wchar_t)0) {
        *stringp = NULL;
    } else {
        *p = (wchar_t)0;
        *stringp = p + 1;
    }
    return tok;
}

/****************************************************************************
 * Case-insensitive comparison, search, prefix/suffix, & binary search
 ****************************************************************************/
int EXPORT dg_strcasecmp(const char *a, const char *b)
{
    const unsigned char *pa;
    const unsigned char *pb;
    unsigned char ca;
    unsigned char cb;

    if (a == b) {
        return 0;
    }
    pa = (const unsigned char *)((a != NULL) ? a : "");
    pb = (const unsigned char *)((b != NULL) ? b : "");

    for (;;) {
        ca = k_ascii_lower[*pa];
        cb = k_ascii_lower[*pb];
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        if (ca == 0) {
            return 0;
        }
        pa++;
        pb++;
    }
}

int EXPORT dg_strcasecmp_w(const wchar_t *a, const wchar_t *b)
{
    wchar_t ca;
    wchar_t cb;

    if (a == b) {
        return 0;
    }
    if (a == NULL) {
        a = L"";
    }
    if (b == NULL) {
        b = L"";
    }

    for (;;) {
        ca = dg_wlower_ascii(*a);
        cb = dg_wlower_ascii(*b);
        if (ca != cb) {
            return (ca < cb) ? -1 : 1;
        }
        if (ca == (wchar_t)0) {
            return 0;
        }
        a++;
        b++;
    }
}

int EXPORT dg_strncasecmp(const char *a, const char *b, size_t n)
{
    const unsigned char *pa;
    const unsigned char *pb;
    unsigned char ca;
    unsigned char cb;

    if (n == 0 || a == b) {
        return 0;
    }
    pa = (const unsigned char *)((a != NULL) ? a : "");
    pb = (const unsigned char *)((b != NULL) ? b : "");

    while (n > 0) {
        ca = k_ascii_lower[*pa];
        cb = k_ascii_lower[*pb];
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        if (ca == 0) {
            return 0;
        }
        pa++;
        pb++;
        n--;
    }
    return 0;
}

int EXPORT dg_strncasecmp_w(const wchar_t *a, const wchar_t *b, size_t n)
{
    wchar_t ca;
    wchar_t cb;

    if (n == 0 || a == b) {
        return 0;
    }
    if (a == NULL) {
        a = L"";
    }
    if (b == NULL) {
        b = L"";
    }

    while (n > 0) {
        ca = dg_wlower_ascii(*a);
        cb = dg_wlower_ascii(*b);
        if (ca != cb) {
            return (ca < cb) ? -1 : 1;
        }
        if (ca == (wchar_t)0) {
            return 0;
        }
        a++;
        b++;
        n--;
    }
    return 0;
}

char EXPORT *dg_strcasestr(const char *haystack, const char *needle)
{
    size_t hlen;
    size_t nlen;
    const unsigned char *h;
    const unsigned char *n;
    size_t skip[256];
    size_t i;
    size_t pos;
    size_t max_pos;
    size_t last;
    unsigned char last_lo;
    unsigned char first_lo;

    if (haystack == NULL || needle == NULL) {
        return NULL;
    }
    if (needle[0] == '\0') {
        return (char *)haystack;
    }

    nlen = strlen(needle);
    hlen = strlen(haystack);
    if (nlen > hlen) {
        return NULL;
    }

    h = (const unsigned char *)haystack;
    n = (const unsigned char *)needle;
    max_pos = hlen - nlen;

    /* Short needle fast path */
    if (nlen < 4) {
        first_lo = k_ascii_lower[n[0]];
        for (pos = 0; pos <= max_pos; pos++) {
            if (k_ascii_lower[h[pos]] == first_lo) {
                for (i = 1; i < nlen; i++) {
                    if (k_ascii_lower[h[pos + i]] != k_ascii_lower[n[i]]) {
                        break;
                    }
                }
                if (i == nlen) {
                    return (char *)(h + pos);
                }
            }
        }
        return NULL;
    }

    /* Boyer-Moore-Horspool case-insensitive bad-character table */
    for (i = 0; i < 256; i++) {
        skip[i] = nlen;
    }
    last = nlen - 1;
    for (i = 0; i < last; i++) {
        skip[k_ascii_lower[n[i]]] = last - i;
    }
    last_lo = k_ascii_lower[n[last]];

    pos = 0;
    while (pos <= max_pos) {
        unsigned char c = k_ascii_lower[h[pos + last]];
        if (c == last_lo) {
            for (i = 0; i < last; i++) {
                if (k_ascii_lower[h[pos + i]] != k_ascii_lower[n[i]]) {
                    break;
                }
            }
            if (i == last) {
                return (char *)(h + pos);
            }
        }
        pos += skip[c];
    }

    return NULL;
}

wchar_t EXPORT *dg_strcasestr_w(const wchar_t *haystack, const wchar_t *needle)
{
    size_t hlen;
    size_t nlen;
    size_t pos;
    size_t max_pos;
    size_t i;
    wchar_t first_lo;

    if (haystack == NULL || needle == NULL) {
        return NULL;
    }
    if (needle[0] == (wchar_t)0) {
        return (wchar_t *)haystack;
    }

    nlen = dg_wcslen(needle);
    hlen = dg_wcslen(haystack);
    if (nlen > hlen) {
        return NULL;
    }

    max_pos = hlen - nlen;
    first_lo = dg_wlower_ascii(needle[0]);

    for (pos = 0; pos <= max_pos; pos++) {
        if (dg_wlower_ascii(haystack[pos]) == first_lo) {
            for (i = 1; i < nlen; i++) {
                if (dg_wlower_ascii(haystack[pos + i]) != dg_wlower_ascii(needle[i])) {
                    break;
                }
            }
            if (i == nlen) {
                return (wchar_t *)(haystack + pos);
            }
        }
    }
    return NULL;
}

char EXPORT *dg_strrstr(const char *haystack, const char *needle)
{
    size_t hlen;
    size_t nlen;
    const char *p;
    char first;

    if (haystack == NULL || needle == NULL) {
        return NULL;
    }
    hlen = strlen(haystack);
    nlen = strlen(needle);
    if (nlen == 0) {
        return (char *)(haystack + hlen);
    }
    if (nlen > hlen) {
        return NULL;
    }

    first = needle[0];
    p = haystack + (hlen - nlen);
    for (;;) {
        if (*p == first && memcmp(p, needle, nlen) == 0) {
            return (char *)p;
        }
        if (p == haystack) {
            break;
        }
        p--;
    }
    return NULL;
}

wchar_t EXPORT *dg_strrstr_w(const wchar_t *haystack, const wchar_t *needle)
{
    size_t hlen;
    size_t nlen;
    const wchar_t *p;
    wchar_t first;

    if (haystack == NULL || needle == NULL) {
        return NULL;
    }
    hlen = dg_wcslen(haystack);
    nlen = dg_wcslen(needle);
    if (nlen == 0) {
        return (wchar_t *)(haystack + hlen);
    }
    if (nlen > hlen) {
        return NULL;
    }

    first = needle[0];
    p = haystack + (hlen - nlen);
    for (;;) {
        if (*p == first && dg_wcsncmp(p, needle, nlen) == 0) {
            return (wchar_t *)p;
        }
        if (p == haystack) {
            break;
        }
        p--;
    }
    return NULL;
}

int EXPORT dg_strstartswith(const char *s, const char *prefix)
{
    size_t plen;
    if (s == NULL || prefix == NULL) {
        return 0;
    }
    plen = strlen(prefix);
    return (strncmp(s, prefix, plen) == 0) ? 1 : 0;
}

int EXPORT dg_strstartswith_w(const wchar_t *s, const wchar_t *prefix)
{
    size_t plen;
    if (s == NULL || prefix == NULL) {
        return 0;
    }
    plen = dg_wcslen(prefix);
    return (dg_wcsncmp(s, prefix, plen) == 0) ? 1 : 0;
}

int EXPORT dg_strendswith(const char *s, const char *suffix)
{
    size_t slen;
    size_t suflen;
    if (s == NULL || suffix == NULL) {
        return 0;
    }
    slen = strlen(s);
    suflen = strlen(suffix);
    if (suflen > slen) {
        return 0;
    }
    return (memcmp(s + (slen - suflen), suffix, suflen) == 0) ? 1 : 0;
}

int EXPORT dg_strendswith_w(const wchar_t *s, const wchar_t *suffix)
{
    size_t slen;
    size_t suflen;
    if (s == NULL || suffix == NULL) {
        return 0;
    }
    slen = dg_wcslen(s);
    suflen = dg_wcslen(suffix);
    if (suflen > slen) {
        return 0;
    }
    return (dg_wcsncmp(s + (slen - suflen), suffix, suflen) == 0) ? 1 : 0;
}

void EXPORT *dg_memmem(const void *haystack, size_t haystack_len,
                       const void *needle, size_t needle_len)
{
    const unsigned char *h;
    const unsigned char *n;
    const unsigned char *hit;
    size_t skip[256];
    size_t i;
    size_t pos;
    size_t max_pos;
    size_t last;
    unsigned char last_ch;

    if (needle_len == 0) {
        return (void *)haystack;
    }
    if (haystack == NULL || needle == NULL || needle_len > haystack_len) {
        return NULL;
    }

    h = (const unsigned char *)haystack;
    n = (const unsigned char *)needle;

    if (needle_len == 1) {
        return memchr(h, n[0], haystack_len);
    }

    max_pos = haystack_len - needle_len;

    if (needle_len < 4) {
        pos = 0;
        while (pos <= max_pos) {
            hit = (const unsigned char *)memchr(h + pos, n[0], (max_pos - pos) + 1);
            if (hit == NULL) {
                return NULL;
            }
            if (memcmp(hit + 1, n + 1, needle_len - 1) == 0) {
                return (void *)hit;
            }
            pos = (size_t)(hit - h) + 1;
        }
        return NULL;
    }

    /* Boyer-Moore-Horspool bad-character table */
    for (i = 0; i < 256; i++) {
        skip[i] = needle_len;
    }
    last = needle_len - 1;
    for (i = 0; i < last; i++) {
        skip[n[i]] = last - i;
    }
    last_ch = n[last];

    pos = 0;
    while (pos <= max_pos) {
        unsigned char c = h[pos + last];
        if (c == last_ch && memcmp(h + pos, n, last) == 0) {
            return (void *)(h + pos);
        }
        pos += skip[c];
    }

    return NULL;
}

void EXPORT *dg_memrchr(const void *buf, int c, size_t n)
{
    const unsigned char *p;
    unsigned char target;

    if (buf == NULL || n == 0) {
        return NULL;
    }
    target = (unsigned char)c;
    p = (const unsigned char *)buf + n;
    while (n > 0) {
        p--;
        n--;
        if (*p == target) {
            return (void *)p;
        }
    }
    return NULL;
}

/****************************************************************************
 * In-place transformations (ASCII case, reverse, trim)
 ****************************************************************************/
char EXPORT *dg_strlwr(char *s)
{
    unsigned char *p;
    if (s == NULL) {
        return NULL;
    }
    for (p = (unsigned char *)s; *p != 0; p++) {
        *p = k_ascii_lower[*p];
    }
    return s;
}

wchar_t EXPORT *dg_strlwr_w(wchar_t *s)
{
    wchar_t *p;
    if (s == NULL) {
        return NULL;
    }
    for (p = s; *p != (wchar_t)0; p++) {
        *p = dg_wlower_ascii(*p);
    }
    return s;
}

char EXPORT *dg_strupr(char *s)
{
    unsigned char *p;
    if (s == NULL) {
        return NULL;
    }
    for (p = (unsigned char *)s; *p != 0; p++) {
        *p = k_ascii_upper[*p];
    }
    return s;
}

wchar_t EXPORT *dg_strupr_w(wchar_t *s)
{
    wchar_t *p;
    if (s == NULL) {
        return NULL;
    }
    for (p = s; *p != (wchar_t)0; p++) {
        *p = dg_wupper_ascii(*p);
    }
    return s;
}

char EXPORT *dg_strrev(char *s)
{
    size_t len;
    char *l;
    char *r;
    char tmp;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    if (len < 2) {
        return s;
    }
    l = s;
    r = s + len - 1;
    while (l < r) {
        tmp = *l;
        *l = *r;
        *r = tmp;
        l++;
        r--;
    }
    return s;
}

wchar_t EXPORT *dg_strrev_w(wchar_t *s)
{
    size_t len;
    wchar_t *l;
    wchar_t *r;
    wchar_t tmp;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    if (len < 2) {
        return s;
    }
    l = s;
    r = s + len - 1;
    while (l < r) {
        tmp = *l;
        *l = *r;
        *r = tmp;
        l++;
        r--;
    }
    /* On Windows NT (UTF-16), restore any reversed surrogate pairs [LO, HI] -> [HI, LO] */
    if (sizeof(wchar_t) == 2) {
        size_t i;
        for (i = 0; i + 1 < len; i++) {
            unsigned long u0 = ((unsigned long)s[i]) & 0xFFFFUL;
            unsigned long u1 = ((unsigned long)s[i + 1]) & 0xFFFFUL;
            if (u0 >= 0xDC00UL && u0 <= 0xDFFFUL &&
                u1 >= 0xD800UL && u1 <= 0xDBFFUL) {
                tmp = s[i];
                s[i] = s[i + 1];
                s[i + 1] = tmp;
                i++;
            }
        }
    }
    return s;
}

char EXPORT *dg_strtrim(char *s)
{
    size_t len;
    size_t start;
    size_t end;
    size_t new_len;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    start = 0;
    while (start < len && dg_is_ascii_space((unsigned char)s[start])) {
        start++;
    }
    if (start == len) {
        s[0] = '\0';
        return s;
    }
    end = len;
    while (end > start && dg_is_ascii_space((unsigned char)s[end - 1])) {
        end--;
    }
    new_len = end - start;
    if (start > 0) {
        memmove(s, s + start, new_len);
    }
    s[new_len] = '\0';
    return s;
}

wchar_t EXPORT *dg_strtrim_w(wchar_t *s)
{
    size_t len;
    size_t start;
    size_t end;
    size_t new_len;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    start = 0;
    while (start < len && dg_is_ascii_space_w(s[start])) {
        start++;
    }
    if (start == len) {
        s[0] = (wchar_t)0;
        return s;
    }
    end = len;
    while (end > start && dg_is_ascii_space_w(s[end - 1])) {
        end--;
    }
    new_len = end - start;
    if (start > 0) {
        memmove(s, s + start, new_len * sizeof(wchar_t));
    }
    s[new_len] = (wchar_t)0;
    return s;
}

char EXPORT *dg_strtrimleft(char *s)
{
    size_t len;
    size_t start;
    size_t new_len;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    start = 0;
    while (start < len && dg_is_ascii_space((unsigned char)s[start])) {
        start++;
    }
    if (start > 0) {
        new_len = len - start;
        if (new_len > 0) {
            memmove(s, s + start, new_len);
        }
        s[new_len] = '\0';
    }
    return s;
}

wchar_t EXPORT *dg_strtrimleft_w(wchar_t *s)
{
    size_t len;
    size_t start;
    size_t new_len;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    start = 0;
    while (start < len && dg_is_ascii_space_w(s[start])) {
        start++;
    }
    if (start > 0) {
        new_len = len - start;
        if (new_len > 0) {
            memmove(s, s + start, new_len * sizeof(wchar_t));
        }
        s[new_len] = (wchar_t)0;
    }
    return s;
}

char EXPORT *dg_strtrimright(char *s)
{
    size_t end;

    if (s == NULL) {
        return NULL;
    }
    end = strlen(s);
    while (end > 0 && dg_is_ascii_space((unsigned char)s[end - 1])) {
        end--;
    }
    s[end] = '\0';
    return s;
}

wchar_t EXPORT *dg_strtrimright_w(wchar_t *s)
{
    size_t end;

    if (s == NULL) {
        return NULL;
    }
    end = dg_wcslen(s);
    while (end > 0 && dg_is_ascii_space_w(s[end - 1])) {
        end--;
    }
    s[end] = (wchar_t)0;
    return s;
}

/****************************************************************************
 * BASIC-style slicing & insertion (heap-allocated; release with dg_strfree)
 ****************************************************************************/
char EXPORT *dg_strleft(const char *s, size_t count)
{
    if (s == NULL) {
        return NULL;
    }
    return dg_strndup(s, count);
}

wchar_t EXPORT *dg_strleft_w(const wchar_t *s, size_t count)
{
    if (s == NULL) {
        return NULL;
    }
    return dg_strndup_w(s, count);
}

char EXPORT *dg_strright(const char *s, size_t count)
{
    size_t len;
    size_t start;
    size_t take;
    char *out;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    take = (count < len) ? count : len;
    start = len - take;

    out = (char *)g_dg_alloc.malloc_fn(take + 1);
    if (out == NULL) {
        return NULL;
    }
    if (take > 0) {
        memcpy(out, s + start, take);
    }
    out[take] = '\0';
    return out;
}

wchar_t EXPORT *dg_strright_w(const wchar_t *s, size_t count)
{
    size_t len;
    size_t start;
    size_t take;
    wchar_t *out;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    take = (count < len) ? count : len;
    start = len - take;

    if (take > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    out = (wchar_t *)g_dg_alloc.malloc_fn((take + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    if (take > 0) {
        memcpy(out, s + start, take * sizeof(wchar_t));
    }
    out[take] = (wchar_t)0;
    return out;
}

char EXPORT *dg_strmid(const char *s, size_t start, size_t count)
{
    size_t len;
    size_t rem;
    size_t take;
    char *out;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    if (start >= len || count == 0) {
        out = (char *)g_dg_alloc.malloc_fn(1);
        if (out != NULL) {
            out[0] = '\0';
        }
        return out;
    }
    rem = len - start;
    take = (count < rem) ? count : rem;

    out = (char *)g_dg_alloc.malloc_fn(take + 1);
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, s + start, take);
    out[take] = '\0';
    return out;
}

wchar_t EXPORT *dg_strmid_w(const wchar_t *s, size_t start, size_t count)
{
    size_t len;
    size_t rem;
    size_t take;
    wchar_t *out;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    if (start >= len || count == 0) {
        out = (wchar_t *)g_dg_alloc.malloc_fn(sizeof(wchar_t));
        if (out != NULL) {
            out[0] = (wchar_t)0;
        }
        return out;
    }
    rem = len - start;
    take = (count < rem) ? count : rem;

    if (take > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    out = (wchar_t *)g_dg_alloc.malloc_fn((take + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    memcpy(out, s + start, take * sizeof(wchar_t));
    out[take] = (wchar_t)0;
    return out;
}

char EXPORT *dg_strinsert(const char *s, size_t pos, const char *ins)
{
    size_t slen;
    size_t ilen;
    size_t total;
    char *out;

    if (s == NULL) {
        return NULL;
    }
    slen = strlen(s);
    ilen = (ins != NULL) ? strlen(ins) : 0;
    if (pos > slen) {
        pos = slen;
    }
    if (ilen > ((size_t)-1) - slen - 1) {
        return NULL;
    }
    total = slen + ilen;

    out = (char *)g_dg_alloc.malloc_fn(total + 1);
    if (out == NULL) {
        return NULL;
    }
    if (pos > 0) {
        memcpy(out, s, pos);
    }
    if (ilen > 0) {
        memcpy(out + pos, ins, ilen);
    }
    if (slen > pos) {
        memcpy(out + pos + ilen, s + pos, slen - pos);
    }
    out[total] = '\0';
    return out;
}

wchar_t EXPORT *dg_strinsert_w(const wchar_t *s, size_t pos, const wchar_t *ins)
{
    size_t slen;
    size_t ilen;
    size_t total;
    wchar_t *out;

    if (s == NULL) {
        return NULL;
    }
    slen = dg_wcslen(s);
    ilen = (ins != NULL) ? dg_wcslen(ins) : 0;
    if (pos > slen) {
        pos = slen;
    }
    if (slen > (((size_t)-1) / sizeof(wchar_t)) - 1 ||
        ilen > (((size_t)-1) / sizeof(wchar_t)) - 1 - slen) {
        return NULL;
    }
    total = slen + ilen;

    out = (wchar_t *)g_dg_alloc.malloc_fn((total + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    if (pos > 0) {
        memcpy(out, s, pos * sizeof(wchar_t));
    }
    if (ilen > 0) {
        memcpy(out + pos, ins, ilen * sizeof(wchar_t));
    }
    if (slen > pos) {
        memcpy(out + pos + ilen, s + pos, (slen - pos) * sizeof(wchar_t));
    }
    out[total] = (wchar_t)0;
    return out;
}

/****************************************************************************
 * In-place BASIC-style slicing, insertion & erasure (zero allocation)
 ****************************************************************************/
char EXPORT *dg_strleft_ip(char *s, size_t count)
{
    size_t len;

    if (s == NULL) {
        return NULL;
    }
    len = dg_strnlen(s, count);
    s[len] = '\0';
    return s;
}

wchar_t EXPORT *dg_strleft_ip_w(wchar_t *s, size_t count)
{
    size_t len;

    if (s == NULL) {
        return NULL;
    }
    len = dg_strnlen_w(s, count);
    s[len] = (wchar_t)0;
    return s;
}

char EXPORT *dg_strright_ip(char *s, size_t count)
{
    size_t len;
    size_t take;
    size_t start;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    if (count >= len) {
        return s;
    }
    take = count;
    start = len - take;
    if (take > 0) {
        memmove(s, s + start, take);
    }
    s[take] = '\0';
    return s;
}

wchar_t EXPORT *dg_strright_ip_w(wchar_t *s, size_t count)
{
    size_t len;
    size_t take;
    size_t start;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    if (count >= len) {
        return s;
    }
    take = count;
    start = len - take;
    if (take > 0) {
        memmove(s, s + start, take * sizeof(wchar_t));
    }
    s[take] = (wchar_t)0;
    return s;
}

char EXPORT *dg_strmid_ip(char *s, size_t start, size_t count)
{
    size_t len;
    size_t rem;
    size_t take;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    if (start >= len || count == 0) {
        s[0] = '\0';
        return s;
    }
    rem = len - start;
    take = (count < rem) ? count : rem;
    if (start > 0) {
        memmove(s, s + start, take);
    }
    s[take] = '\0';
    return s;
}

wchar_t EXPORT *dg_strmid_ip_w(wchar_t *s, size_t start, size_t count)
{
    size_t len;
    size_t rem;
    size_t take;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    if (start >= len || count == 0) {
        s[0] = (wchar_t)0;
        return s;
    }
    rem = len - start;
    take = (count < rem) ? count : rem;
    if (start > 0) {
        memmove(s, s + start, take * sizeof(wchar_t));
    }
    s[take] = (wchar_t)0;
    return s;
}

char EXPORT *dg_strinsert_ip(char *dst, size_t dst_size, size_t pos, const char *ins)
{
    size_t max_chars;
    size_t slen;
    size_t ilen;
    size_t ins_copy;
    size_t tail_avail;
    size_t tail_keep;
    size_t new_len;

    if (dst == NULL || dst_size == 0) {
        return NULL;
    }
    max_chars = dst_size - 1;
    slen = dg_strnlen(dst, max_chars);
    dst[slen] = '\0';

    if (ins == NULL || ins[0] == '\0') {
        return dst;
    }
    if (pos > slen) {
        pos = slen;
    }
    if (pos >= max_chars) {
        return dst;
    }

    ilen = strlen(ins);
    ins_copy = (ilen <= (max_chars - pos)) ? ilen : (max_chars - pos);
    tail_avail = slen - pos;
    tail_keep = ((max_chars - pos - ins_copy) < tail_avail)
                ? (max_chars - pos - ins_copy)
                : tail_avail;

    if (tail_keep > 0) {
        memmove(dst + pos + ins_copy, dst + pos, tail_keep);
    }
    if (ins_copy > 0) {
        memcpy(dst + pos, ins, ins_copy);
    }
    new_len = pos + ins_copy + tail_keep;
    dst[new_len] = '\0';
    return dst;
}

wchar_t EXPORT *dg_strinsert_ip_w(wchar_t *dst, size_t dst_units, size_t pos, const wchar_t *ins)
{
    size_t max_units;
    size_t slen;
    size_t ilen;
    size_t ins_copy;
    size_t tail_avail;
    size_t tail_keep;
    size_t new_len;

    if (dst == NULL || dst_units == 0) {
        return NULL;
    }
    max_units = dst_units - 1;
    slen = dg_strnlen_w(dst, max_units);
    dst[slen] = (wchar_t)0;

    if (ins == NULL || ins[0] == (wchar_t)0) {
        return dst;
    }
    if (pos > slen) {
        pos = slen;
    }
    if (pos >= max_units) {
        return dst;
    }

    ilen = dg_wcslen(ins);
    ins_copy = (ilen <= (max_units - pos)) ? ilen : (max_units - pos);
    tail_avail = slen - pos;
    tail_keep = ((max_units - pos - ins_copy) < tail_avail)
                ? (max_units - pos - ins_copy)
                : tail_avail;

    if (tail_keep > 0) {
        memmove(dst + pos + ins_copy, dst + pos, tail_keep * sizeof(wchar_t));
    }
    if (ins_copy > 0) {
        memcpy(dst + pos, ins, ins_copy * sizeof(wchar_t));
    }
    new_len = pos + ins_copy + tail_keep;
    dst[new_len] = (wchar_t)0;
    return dst;
}

char EXPORT *dg_strerase_ip(char *s, size_t pos, size_t count)
{
    size_t len;
    size_t rem;
    size_t del;
    size_t tail;

    if (s == NULL || count == 0) {
        return s;
    }
    len = strlen(s);
    if (pos >= len) {
        return s;
    }
    rem = len - pos;
    del = (count < rem) ? count : rem;
    tail = len - (pos + del);
    if (tail > 0) {
        memmove(s + pos, s + pos + del, tail);
    }
    s[pos + tail] = '\0';
    return s;
}

wchar_t EXPORT *dg_strerase_ip_w(wchar_t *s, size_t pos, size_t count)
{
    size_t len;
    size_t rem;
    size_t del;
    size_t tail;

    if (s == NULL || count == 0) {
        return s;
    }
    len = dg_wcslen(s);
    if (pos >= len) {
        return s;
    }
    rem = len - pos;
    del = (count < rem) ? count : rem;
    tail = len - (pos + del);
    if (tail > 0) {
        memmove(s + pos, s + pos + del, tail * sizeof(wchar_t));
    }
    s[pos + tail] = (wchar_t)0;
    return s;
}

void EXPORT dg_strfree_w(wchar_t *ptr)
{
    dg_strfree((void *)ptr);
}

/****************************************************************************
 * Text justification (heap-allocated & zero-allocation in-place, narrow/_w)
 ****************************************************************************/
char EXPORT *dg_strleft_justify(const char *s, const size_t spaces)
{
    size_t len;
    size_t total;
    size_t pad;
    char *out;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    total = (spaces > len) ? spaces : len;
    if (total == ((size_t)-1)) {
        return NULL;
    }
    out = (char *)DG_STR_MALLOC(total + 1);
    if (out == NULL) {
        return NULL;
    }
    if (len > 0) {
        memcpy(out, s, len);
    }
    pad = total - len;
    if (pad > 0) {
        memset(out + len, ' ', pad);
    }
    out[total] = '\0';
    return out;
}

wchar_t EXPORT *dg_strleft_justify_w(const wchar_t *s, const size_t spaces)
{
    size_t len;
    size_t total;
    size_t pad;
    wchar_t *out;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    total = (spaces > len) ? spaces : len;
    if (total > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    out = (wchar_t *)DG_STR_MALLOC((total + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    if (len > 0) {
        memcpy(out, s, len * sizeof(wchar_t));
    }
    pad = total - len;
    if (pad > 0) {
        dg_wfill_spaces(out + len, pad);
    }
    out[total] = (wchar_t)0;
    return out;
}

char EXPORT *dg_strcenter(const char *s, const size_t spaces)
{
    size_t len;
    size_t total;
    size_t pad;
    size_t left_pad;
    size_t right_pad;
    char *out;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    total = (spaces > len) ? spaces : len;
    if (total == ((size_t)-1)) {
        return NULL;
    }
    out = (char *)DG_STR_MALLOC(total + 1);
    if (out == NULL) {
        return NULL;
    }
    pad = total - len;
    left_pad = pad / 2;
    right_pad = pad - left_pad;
    if (left_pad > 0) {
        memset(out, ' ', left_pad);
    }
    if (len > 0) {
        memcpy(out + left_pad, s, len);
    }
    if (right_pad > 0) {
        memset(out + left_pad + len, ' ', right_pad);
    }
    out[total] = '\0';
    return out;
}

wchar_t EXPORT *dg_strcenter_w(const wchar_t *s, const size_t spaces)
{
    size_t len;
    size_t total;
    size_t pad;
    size_t left_pad;
    size_t right_pad;
    wchar_t *out;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    total = (spaces > len) ? spaces : len;
    if (total > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    out = (wchar_t *)DG_STR_MALLOC((total + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    pad = total - len;
    left_pad = pad / 2;
    right_pad = pad - left_pad;
    if (left_pad > 0) {
        dg_wfill_spaces(out, left_pad);
    }
    if (len > 0) {
        memcpy(out + left_pad, s, len * sizeof(wchar_t));
    }
    if (right_pad > 0) {
        dg_wfill_spaces(out + left_pad + len, right_pad);
    }
    out[total] = (wchar_t)0;
    return out;
}

char EXPORT *dg_strright_justify(const char *s, const size_t spaces)
{
    size_t len;
    size_t total;
    size_t pad;
    char *out;

    if (s == NULL) {
        return NULL;
    }
    len = strlen(s);
    total = (spaces > len) ? spaces : len;
    if (total == ((size_t)-1)) {
        return NULL;
    }
    out = (char *)DG_STR_MALLOC(total + 1);
    if (out == NULL) {
        return NULL;
    }
    pad = total - len;
    if (pad > 0) {
        memset(out, ' ', pad);
    }
    if (len > 0) {
        memcpy(out + pad, s, len);
    }
    out[total] = '\0';
    return out;
}

wchar_t EXPORT *dg_strright_justify_w(const wchar_t *s, const size_t spaces)
{
    size_t len;
    size_t total;
    size_t pad;
    wchar_t *out;

    if (s == NULL) {
        return NULL;
    }
    len = dg_wcslen(s);
    total = (spaces > len) ? spaces : len;
    if (total > (((size_t)-1) / sizeof(wchar_t)) - 1) {
        return NULL;
    }
    out = (wchar_t *)DG_STR_MALLOC((total + 1) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    pad = total - len;
    if (pad > 0) {
        dg_wfill_spaces(out, pad);
    }
    if (len > 0) {
        memcpy(out + pad, s, len * sizeof(wchar_t));
    }
    out[total] = (wchar_t)0;
    return out;
}

char EXPORT *dg_strleft_justify_ip(char *dst, size_t dst_size, const size_t spaces)
{
    size_t max_chars;
    size_t len;
    size_t target;

    if (dst == NULL || dst_size == 0) {
        return NULL;
    }
    max_chars = dst_size - 1;
    len = dg_strnlen(dst, max_chars);
    dst[len] = '\0';

    target = (spaces <= max_chars) ? spaces : max_chars;
    if (len >= target) {
        return dst;
    }
    memset(dst + len, ' ', target - len);
    dst[target] = '\0';
    return dst;
}

wchar_t EXPORT *dg_strleft_justify_ip_w(wchar_t *dst, size_t dst_units, const size_t spaces)
{
    size_t max_units;
    size_t len;
    size_t target;

    if (dst == NULL || dst_units == 0) {
        return NULL;
    }
    max_units = dst_units - 1;
    len = dg_strnlen_w(dst, max_units);
    dst[len] = (wchar_t)0;

    target = (spaces <= max_units) ? spaces : max_units;
    if (len >= target) {
        return dst;
    }
    dg_wfill_spaces(dst + len, target - len);
    dst[target] = (wchar_t)0;
    return dst;
}

char EXPORT *dg_strcenter_ip(char *dst, size_t dst_size, const size_t spaces)
{
    size_t max_chars;
    size_t len;
    size_t target;
    size_t pad;
    size_t left_pad;
    size_t right_pad;

    if (dst == NULL || dst_size == 0) {
        return NULL;
    }
    max_chars = dst_size - 1;
    len = dg_strnlen(dst, max_chars);
    dst[len] = '\0';

    target = (spaces <= max_chars) ? spaces : max_chars;
    if (len >= target) {
        return dst;
    }
    pad = target - len;
    left_pad = pad / 2;
    right_pad = pad - left_pad;

    if (left_pad > 0 && len > 0) {
        memmove(dst + left_pad, dst, len);
    }
    if (left_pad > 0) {
        memset(dst, ' ', left_pad);
    }
    if (right_pad > 0) {
        memset(dst + left_pad + len, ' ', right_pad);
    }
    dst[target] = '\0';
    return dst;
}

wchar_t EXPORT *dg_strcenter_ip_w(wchar_t *dst, size_t dst_units, const size_t spaces)
{
    size_t max_units;
    size_t len;
    size_t target;
    size_t pad;
    size_t left_pad;
    size_t right_pad;

    if (dst == NULL || dst_units == 0) {
        return NULL;
    }
    max_units = dst_units - 1;
    len = dg_strnlen_w(dst, max_units);
    dst[len] = (wchar_t)0;

    target = (spaces <= max_units) ? spaces : max_units;
    if (len >= target) {
        return dst;
    }
    pad = target - len;
    left_pad = pad / 2;
    right_pad = pad - left_pad;

    if (left_pad > 0 && len > 0) {
        memmove(dst + left_pad, dst, len * sizeof(wchar_t));
    }
    if (left_pad > 0) {
        dg_wfill_spaces(dst, left_pad);
    }
    if (right_pad > 0) {
        dg_wfill_spaces(dst + left_pad + len, right_pad);
    }
    dst[target] = (wchar_t)0;
    return dst;
}

char EXPORT *dg_strright_justify_ip(char *dst, size_t dst_size, const size_t spaces)
{
    size_t max_chars;
    size_t len;
    size_t target;
    size_t pad;

    if (dst == NULL || dst_size == 0) {
        return NULL;
    }
    max_chars = dst_size - 1;
    len = dg_strnlen(dst, max_chars);
    dst[len] = '\0';

    target = (spaces <= max_chars) ? spaces : max_chars;
    if (len >= target) {
        return dst;
    }
    pad = target - len;
    if (len > 0) {
        memmove(dst + pad, dst, len);
    }
    memset(dst, ' ', pad);
    dst[target] = '\0';
    return dst;
}

wchar_t EXPORT *dg_strright_justify_ip_w(wchar_t *dst, size_t dst_units, const size_t spaces)
{
    size_t max_units;
    size_t len;
    size_t target;
    size_t pad;

    if (dst == NULL || dst_units == 0) {
        return NULL;
    }
    max_units = dst_units - 1;
    len = dg_strnlen_w(dst, max_units);
    dst[len] = (wchar_t)0;

    target = (spaces <= max_units) ? spaces : max_units;
    if (len >= target) {
        return dst;
    }
    pad = target - len;
    if (len > 0) {
        memmove(dst + pad, dst, len * sizeof(wchar_t));
    }
    dg_wfill_spaces(dst, pad);
    dst[target] = (wchar_t)0;
    return dst;
}
