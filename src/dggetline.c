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
 * @file dggetline.c
 * @brief Portable strict ANSI C89 @c getline / @c getdelim, pooled @c sbuf
 *        line reader, and Win32-friendly Unicode @c wchar_t line reader.
 */

#define DG_GETLINE_NO_COMPAT
#include "libdglib.h"
#include "dggetline.h"
#include <errno.h>
#include <stdlib.h>

/* Optional custom allocator hooks (override at compile time for leak testing) */
#ifndef DG_GETLINE_MALLOC
#  define DG_GETLINE_MALLOC(sz) g_dg_alloc.malloc_fn(sz)
#endif
#ifndef DG_GETLINE_REALLOC
#  define DG_GETLINE_REALLOC(ptr, sz) g_dg_alloc.realloc_fn(ptr, sz)
#endif
#ifndef DG_GETLINE_FREE
#  define DG_GETLINE_FREE(ptr) g_dg_alloc.free_fn(ptr)
#endif

#define DG_GETLINE_INIT_CAP 128
#define DG_SSIZE_MAX        ((size_t)(((size_t)-1) >> 1))

static void dg_set_errno_inval(void)
{
#ifdef EINVAL
    errno = EINVAL;
#endif
}

static void dg_set_errno_nomem(void)
{
#ifdef ENOMEM
    errno = ENOMEM;
#endif
}

/****************************************************************************
 * Narrow POSIX-compatible dg_getdelim / dg_getline
 ****************************************************************************/
static int dg_grow_char_buf(char **lineptr, size_t *n, size_t min_cap)
{
    size_t cur;
    size_t new_cap;
    char *tmp;

    cur = *n;
    if (cur < DG_GETLINE_INIT_CAP) {
        new_cap = DG_GETLINE_INIT_CAP;
    } else if (cur > ((size_t)-1) / 2) {
        new_cap = (size_t)-1;
    } else {
        new_cap = cur * 2;
    }

    if (new_cap < min_cap) {
        new_cap = min_cap;
    }

    if (*lineptr == NULL) {
        tmp = (char *)DG_GETLINE_MALLOC(new_cap);
    } else {
        tmp = (char *)DG_GETLINE_REALLOC(*lineptr, new_cap);
    }
    if (tmp == NULL) {
        dg_set_errno_nomem();
        return -1;
    }

    *lineptr = tmp;
    *n = new_cap;
    return 0;
}

ssize_t EXPORT dg_getdelim(char **lineptr, size_t *n, int delim, FILE *stream)
{
    int ch;
    unsigned char dbyte;
    char *buf;
    size_t cap;
    size_t pos;
    int probe_only;

    if (n == NULL || stream == NULL) {
        dg_set_errno_inval();
        return -1;
    }

    probe_only = (lineptr == NULL || (*lineptr != NULL && *n == 0)) ? 1 : 0;
    dbyte = (unsigned char)delim;

    /* Win32-style two-call size probe: measure record length & restore stream pos */
    if (probe_only) {
        fpos_t saved_pos;
        size_t count;

        *n = 0;
        if (fgetpos(stream, &saved_pos) != 0) {
            dg_set_errno_inval();
            return -1;
        }
        count = 0;
        for (;;) {
            ch = getc(stream);
            if (ch == EOF) {
                if (ferror(stream)) {
                    (void)fsetpos(stream, &saved_pos);
                    return -1;
                }
                break;
            }
            if (count >= DG_SSIZE_MAX) {
                (void)fsetpos(stream, &saved_pos);
                dg_set_errno_nomem();
                return -1;
            }
            count++;
            if ((unsigned char)ch == dbyte) {
                break;
            }
        }
        if (fsetpos(stream, &saved_pos) != 0) {
            return -1;
        }
        *n = (count > 0) ? (count + 1) : 0;
        return -1;
    }

    ch = getc(stream);
    if (ch == EOF) {
        if (*lineptr != NULL && *n > 0) {
            (*lineptr)[0] = '\0';
        }
        return -1;
    }

    if (*lineptr == NULL || *n < 2) {
        if (dg_grow_char_buf(lineptr, n, DG_GETLINE_INIT_CAP) != 0) {
            (void)ungetc(ch, stream);
            return -1;
        }
    }

    buf = *lineptr;
    cap = *n;
    pos = 0;

    for (;;) {
        if (pos >= DG_SSIZE_MAX) {
            dg_set_errno_nomem();
            buf[pos] = '\0';
            return -1;
        }
        if (pos + 1 >= cap) {
            if (dg_grow_char_buf(lineptr, n, pos + 2) != 0) {
                buf[pos] = '\0';
                return -1;
            }
            buf = *lineptr;
            cap = *n;
        }

        buf[pos++] = (char)ch;
        if ((unsigned char)ch == dbyte) {
            break;
        }

        ch = getc(stream);
        if (ch == EOF) {
            if (ferror(stream)) {
                buf[0] = '\0';
                return -1;
            }
            break;
        }
    }

    buf[pos] = '\0';
    return (ssize_t)pos;
}

ssize_t EXPORT dg_getline(char **lineptr, size_t *n, FILE *stream)
{
    return dg_getdelim(lineptr, n, '\n', stream);
}

/****************************************************************************
 * Pooled sbuf line readers (dg_getdelim_to_sbuf / dg_getline_to_sbuf)
 ****************************************************************************/
ssize_t EXPORT dg_getdelim_to_sbuf(sbuf *out, int delim, FILE *stream)
{
    int ch;
    unsigned char dbyte;
    char *buf;
    size_t cap;
    size_t pos;
    size_t grow;

    if (out == NULL || stream == NULL) {
        dg_set_errno_inval();
        return -1;
    }

    sbuf_clear(out);

    ch = getc(stream);
    if (ch == EOF) {
        return -1;
    }

    if (out->data == NULL || out->capacity < 2) {
        if (sbuf_reserve(out, DG_GETLINE_INIT_CAP - 1) != 0) {
            (void)ungetc(ch, stream);
            dg_set_errno_nomem();
            return -1;
        }
    }

    dbyte = (unsigned char)delim;
    buf = out->data;
    cap = out->capacity;
    pos = 0;

    for (;;) {
        if (pos >= DG_SSIZE_MAX) {
            dg_set_errno_nomem();
            out->len = 0;
            buf[0] = '\0';
            return -1;
        }
        if (pos + 1 >= cap) {
            /* Sync out->len before sbuf_reserve so pool->heap promotion copies all bytes */
            out->len = pos;
            buf[pos] = '\0';
            grow = (cap < DG_GETLINE_INIT_CAP) ? DG_GETLINE_INIT_CAP : cap;
            if (grow > DG_SSIZE_MAX - pos) {
                grow = DG_SSIZE_MAX - pos;
            }
            if (grow == 0 || sbuf_reserve(out, grow) != 0) {
                dg_set_errno_nomem();
                return -1;
            }
            buf = out->data;
            cap = out->capacity;
        }

        buf[pos++] = (char)ch;
        if ((unsigned char)ch == dbyte) {
            break;
        }

        ch = getc(stream);
        if (ch == EOF) {
            if (ferror(stream)) {
                out->len = 0;
                buf[0] = '\0';
                return -1;
            }
            break;
        }
    }

    buf[pos] = '\0';
    out->len = pos;
    return (ssize_t)pos;
}

ssize_t EXPORT dg_getline_to_sbuf(sbuf *out, FILE *stream)
{
    return dg_getdelim_to_sbuf(out, '\n', stream);
}

/****************************************************************************
 * Win32-friendly Unicode wide line reader (UTF-8 stream -> wchar_t)
 ****************************************************************************/
static int dg_grow_wchar_buf(wchar_t **lineptr, size_t *n, size_t min_units)
{
    size_t max_units;
    size_t cur;
    size_t new_cap;
    wchar_t *tmp;

    max_units = ((size_t)-1) / sizeof(wchar_t);
    if (min_units > max_units) {
        dg_set_errno_nomem();
        return -1;
    }

    cur = *n;
    if (cur < DG_GETLINE_INIT_CAP) {
        new_cap = DG_GETLINE_INIT_CAP;
    } else if (cur > max_units / 2) {
        new_cap = max_units;
    } else {
        new_cap = cur * 2;
    }

    if (new_cap < min_units) {
        new_cap = min_units;
    }

    if (*lineptr == NULL) {
        tmp = (wchar_t *)DG_GETLINE_MALLOC(new_cap * sizeof(wchar_t));
    } else {
        tmp = (wchar_t *)DG_GETLINE_REALLOC(*lineptr, new_cap * sizeof(wchar_t));
    }
    if (tmp == NULL) {
        dg_set_errno_nomem();
        return -1;
    }

    *lineptr = tmp;
    *n = new_cap;
    return 0;
}

/*
 * Decode the remainder of a multi-byte UTF-8 sequence starting with lead byte b0 >= 0x80.
 * Uses at most 1 byte of ungetc() pushback on invalid lookahead so newlines are never lost.
 */
static unsigned long dg_decode_utf8_stream_mb(unsigned char b0, FILE *stream)
{
    int c1;
    int c2;
    int c3;
    unsigned char b1;
    unsigned char b2;
    unsigned char b3;

    if (b0 >= 0xC2U && b0 <= 0xDFU) {
        c1 = getc(stream);
        if (c1 == EOF) {
            return 0xFFFDUL;
        }
        b1 = (unsigned char)c1;
        if ((b1 & 0xC0U) != 0x80U) {
            (void)ungetc(c1, stream);
            return 0xFFFDUL;
        }
        return ((unsigned long)(b0 & 0x1FU) << 6) |
               ((unsigned long)(b1 & 0x3FU));
    }

    if (b0 >= 0xE0U && b0 <= 0xEFU) {
        c1 = getc(stream);
        if (c1 == EOF) {
            return 0xFFFDUL;
        }
        b1 = (unsigned char)c1;
        if ((b1 & 0xC0U) != 0x80U ||
            (b0 == 0xE0U && b1 < 0xA0U) ||
            (b0 == 0xEDU && b1 > 0x9FU)) {
            (void)ungetc(c1, stream);
            return 0xFFFDUL;
        }
        c2 = getc(stream);
        if (c2 == EOF) {
            return 0xFFFDUL;
        }
        b2 = (unsigned char)c2;
        if ((b2 & 0xC0U) != 0x80U) {
            (void)ungetc(c2, stream);
            return 0xFFFDUL;
        }
        return ((unsigned long)(b0 & 0x0FU) << 12) |
               ((unsigned long)(b1 & 0x3FU) << 6)  |
               ((unsigned long)(b2 & 0x3FU));
    }

    if (b0 >= 0xF0U && b0 <= 0xF4U) {
        c1 = getc(stream);
        if (c1 == EOF) {
            return 0xFFFDUL;
        }
        b1 = (unsigned char)c1;
        if ((b1 & 0xC0U) != 0x80U ||
            (b0 == 0xF0U && b1 < 0x90U) ||
            (b0 == 0xF4U && b1 > 0x8FU)) {
            (void)ungetc(c1, stream);
            return 0xFFFDUL;
        }
        c2 = getc(stream);
        if (c2 == EOF) {
            return 0xFFFDUL;
        }
        b2 = (unsigned char)c2;
        if ((b2 & 0xC0U) != 0x80U) {
            (void)ungetc(c2, stream);
            return 0xFFFDUL;
        }
        c3 = getc(stream);
        if (c3 == EOF) {
            return 0xFFFDUL;
        }
        b3 = (unsigned char)c3;
        if ((b3 & 0xC0U) != 0x80U) {
            (void)ungetc(c3, stream);
            return 0xFFFDUL;
        }
        return ((unsigned long)(b0 & 0x07U) << 18) |
               ((unsigned long)(b1 & 0x3FU) << 12) |
               ((unsigned long)(b2 & 0x3FU) << 6)  |
               ((unsigned long)(b3 & 0x3FU));
    }

    return 0xFFFDUL;
}

ssize_t EXPORT dg_getdelim_w(wchar_t **lineptr, size_t *n, wchar_t delim, FILE *stream)
{
    int ch;
    unsigned long cp;
    unsigned long adj;
    wchar_t *buf;
    size_t cap;
    size_t pos;
    size_t need_units;
    int probe_only;

    if (n == NULL || stream == NULL) {
        dg_set_errno_inval();
        return -1;
    }

    probe_only = (lineptr == NULL || (*lineptr != NULL && *n == 0)) ? 1 : 0;

    /* Win32-style two-call size probe: compute exact wchar_t count + NUL & restore pos */
    if (probe_only) {
        fpos_t saved_pos;
        size_t count;

        *n = 0;
        if (fgetpos(stream, &saved_pos) != 0) {
            dg_set_errno_inval();
            return -1;
        }
        count = 0;
        for (;;) {
            ch = getc(stream);
            if (ch == EOF) {
                if (ferror(stream)) {
                    (void)fsetpos(stream, &saved_pos);
                    return -1;
                }
                break;
            }
            if ((unsigned char)ch < 0x80U) {
                cp = (unsigned long)(unsigned char)ch;
            } else {
                cp = dg_decode_utf8_stream_mb((unsigned char)ch, stream);
                if (ferror(stream)) {
                    (void)fsetpos(stream, &saved_pos);
                    return -1;
                }
            }
            need_units = (sizeof(wchar_t) == 2 && cp > 0xFFFFUL) ? 2 : 1;
            if (count > DG_SSIZE_MAX - need_units) {
                (void)fsetpos(stream, &saved_pos);
                dg_set_errno_nomem();
                return -1;
            }
            count += need_units;
            if (need_units == 1 && (wchar_t)cp == delim) {
                break;
            }
        }
        if (fsetpos(stream, &saved_pos) != 0) {
            return -1;
        }
        *n = (count > 0) ? (count + 1) : 0;
        return -1;
    }

    ch = getc(stream);
    if (ch == EOF) {
        if (*lineptr != NULL && *n > 0) {
            (*lineptr)[0] = (wchar_t)0;
        }
        return -1;
    }

    if (*lineptr == NULL || *n < 2) {
        if (dg_grow_wchar_buf(lineptr, n, DG_GETLINE_INIT_CAP) != 0) {
            (void)ungetc(ch, stream);
            return -1;
        }
    }

    buf = *lineptr;
    cap = *n;
    pos = 0;

    for (;;) {
        if ((unsigned char)ch < 0x80U) {
            cp = (unsigned long)(unsigned char)ch;
        } else {
            cp = dg_decode_utf8_stream_mb((unsigned char)ch, stream);
            if (ferror(stream)) {
                buf[0] = (wchar_t)0;
                return -1;
            }
        }

        need_units = (sizeof(wchar_t) == 2 && cp > 0xFFFFUL) ? 2 : 1;
        if (pos > DG_SSIZE_MAX - need_units) {
            dg_set_errno_nomem();
            buf[pos] = (wchar_t)0;
            return -1;
        }
        if (pos + need_units >= cap) {
            if (dg_grow_wchar_buf(lineptr, n, pos + need_units + 1) != 0) {
                buf[pos] = (wchar_t)0;
                return -1;
            }
            buf = *lineptr;
            cap = *n;
        }

        if (need_units == 2) {
            /* Encode supplementary plane scalar as UTF-16 surrogate pair on Windows */
            adj = cp - 0x10000UL;
            buf[pos++] = (wchar_t)(0xD800UL + (adj >> 10));
            buf[pos++] = (wchar_t)(0xDC00UL + (adj & 0x3FFUL));
        } else {
            buf[pos++] = (wchar_t)cp;
            if ((wchar_t)cp == delim) {
                break;
            }
        }

        ch = getc(stream);
        if (ch == EOF) {
            if (ferror(stream)) {
                buf[0] = (wchar_t)0;
                return -1;
            }
            break;
        }
    }

    buf[pos] = (wchar_t)0;
    return (ssize_t)pos;
}

ssize_t EXPORT dg_getline_w(wchar_t **lineptr, size_t *n, FILE *stream)
{
    return dg_getdelim_w(lineptr, n, (wchar_t)'\n', stream);
}

void EXPORT dg_getline_free(void *ptr)
{
    DG_GETLINE_FREE(ptr);
}
