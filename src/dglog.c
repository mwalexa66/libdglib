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
 ******************************************************************************/

/**
 * @file dglog.c
 * @brief Thread-safe, 32 KiB buffered, cross-platform logging engine (ANSI C89).
 */

#if !defined(_WIN32) && !defined(_WIN64)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  include <unistd.h>
#  include <fcntl.h>
#  include <sys/stat.h>
#  include <errno.h>
#  include <pthread.h>
#endif

#include "libdglib.h"
#include "dglog.h"
#include "dgthread.h"
#include "dgdatetime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

#define DG_LOG_LINE_SCRATCH 4096

/* =========================================================================
 * Opaque logger descriptor
 * ========================================================================= */
struct dg_logger {
    dg_mutex *mtx;
    dg_log_fn callback;
    void     *user_ctx;
    int       enabled;
    int       verbose_enabled;
    int       debug_enabled;
    int       warning_enabled;
    int       log_to_console;
    int       log_to_file;
    int       log_append;

    /* 32 KiB buffered OS file stream (zero per-line heap reallocations) */
    char     *buf;
    size_t    buf_cap;
    size_t    buf_used;
    int       file_open;
#if defined(_WIN32) || defined(_WIN64)
    HANDLE    file_handle;
#else
    int       file_fd;
#endif
};

/* =========================================================================
 * Built-in global singleton logger (mirroring Delphi static TLogger class)
 * ========================================================================= */
static dg_logger *g_default_logger = NULL;

#if defined(_WIN32) || defined(_WIN64)
static volatile LONG g_default_init_lock = 0;

static void dg_log_global_spin_lock(void)
{
    while (InterlockedExchange(&g_default_init_lock, 1) != 0) {
        Sleep(0);
    }
}

static void dg_log_global_spin_unlock(void)
{
    InterlockedExchange(&g_default_init_lock, 0);
}
#else
static pthread_mutex_t g_default_init_mtx = PTHREAD_MUTEX_INITIALIZER;

static void dg_log_global_spin_lock(void)
{
    pthread_mutex_lock(&g_default_init_mtx);
}

static void dg_log_global_spin_unlock(void)
{
    pthread_mutex_unlock(&g_default_init_mtx);
}
#endif

static dg_logger *dg_log_resolve(dg_logger *log)
{
    if (log != NULL) {
        return log;
    }
    return dg_log_default();
}

static const dg_logger *dg_log_resolve_const(const dg_logger *log)
{
    if (log != NULL) {
        return log;
    }
    return g_default_logger;
}

/* =========================================================================
 * Strict ANSI C89 bounded printf-style formatter (no C99 vsnprintf needed)
 * ========================================================================= */
static void dg_buf_append_mem(char *dst, size_t dst_cap, size_t *pos,
                              const char *src, size_t len)
{
    size_t avail;
    size_t copy_len;

    if (dst == NULL || dst_cap == 0 || *pos >= dst_cap - 1) {
        return;
    }
    avail = (dst_cap - 1) - *pos;
    copy_len = (len < avail) ? len : avail;
    if (copy_len > 0) {
        memcpy(dst + *pos, src, copy_len);
        *pos += copy_len;
    }
    dst[*pos] = '\0';
}

static void dg_buf_append_ch(char *dst, size_t dst_cap, size_t *pos, char ch)
{
    if (dst != NULL && dst_cap > 0 && *pos < dst_cap - 1) {
        dst[*pos] = ch;
        (*pos)++;
        dst[*pos] = '\0';
    }
}

static size_t dg_log_vformat(char *dst, size_t dst_cap, const char *fmt, va_list ap)
{
    size_t pos = 0;
    const char *p;

    if (dst == NULL || dst_cap == 0) {
        return 0;
    }
    dst[0] = '\0';
    if (fmt == NULL) {
        return 0;
    }

    p = fmt;
    while (*p != '\0' && pos < dst_cap - 1) {
        const char *spec_start;
        char spec_buf[64];
        size_t spec_len;
        int has_width_arg = 0;
        int has_prec_arg = 0;
        int width_val = 0;
        int prec_val = -1;
        int left_align = 0;
        int has_prec = 0;
        int len_mod = 0; /* 0=none, 'h'=short, 'l'=long */
        char conv;
        char tmp[128];

        if (*p != '%') {
            dg_buf_append_ch(dst, dst_cap, &pos, *p++);
            continue;
        }

        spec_start = p++;
        if (*p == '%') {
            dg_buf_append_ch(dst, dst_cap, &pos, '%');
            p++;
            continue;
        }

        /* Flags */
        while (*p == '-' || *p == '+' || *p == ' ' || *p == '#' || *p == '0') {
            if (*p == '-') {
                left_align = 1;
            }
            p++;
        }

        /* Width */
        if (*p == '*') {
            has_width_arg = 1;
            width_val = va_arg(ap, int);
            if (width_val < 0) {
                left_align = 1;
                width_val = -width_val;
            }
            p++;
        } else {
            while (*p >= '0' && *p <= '9') {
                if (width_val < 10000) {
                    width_val = width_val * 10 + (*p - '0');
                }
                p++;
            }
        }

        /* Precision */
        if (*p == '.') {
            has_prec = 1;
            prec_val = 0;
            p++;
            if (*p == '*') {
                has_prec_arg = 1;
                prec_val = va_arg(ap, int);
                if (prec_val < 0) {
                    has_prec = 0;
                    prec_val = -1;
                }
                p++;
            } else {
                while (*p >= '0' && *p <= '9') {
                    if (prec_val < 10000) {
                        prec_val = prec_val * 10 + (*p - '0');
                    }
                    p++;
                }
            }
        }

        /* Length modifier (C89: h or l) */
        if (*p == 'h' || *p == 'l') {
            len_mod = *p;
            p++;
        }

        conv = *p;
        if (conv == '\0') {
            break;
        }
        p++;

        /* String %s handled directly (never passes unbounded strings to sprintf) */
        if (conv == 's') {
            const char *s = va_arg(ap, const char *);
            size_t slen;
            int pad;

            if (s == NULL) {
                s = "(null)";
            }
            if (has_prec && prec_val >= 0) {
                slen = 0;
                while (slen < (size_t)prec_val && s[slen] != '\0') {
                    slen++;
                }
            } else {
                slen = strlen(s);
            }
            pad = (width_val > (int)slen) ? (width_val - (int)slen) : 0;
            if (!left_align) {
                while (pad-- > 0) {
                    dg_buf_append_ch(dst, dst_cap, &pos, ' ');
                }
            }
            dg_buf_append_mem(dst, dst_cap, &pos, s, slen);
            if (left_align) {
                while (pad-- > 0) {
                    dg_buf_append_ch(dst, dst_cap, &pos, ' ');
                }
            }
            continue;
        }

        /* Character %c handled directly */
        if (conv == 'c') {
            char ch = (char)va_arg(ap, int);
            int pad = (width_val > 1) ? (width_val - 1) : 0;
            if (!left_align) {
                while (pad-- > 0) {
                    dg_buf_append_ch(dst, dst_cap, &pos, ' ');
                }
            }
            dg_buf_append_ch(dst, dst_cap, &pos, ch);
            if (left_align) {
                while (pad-- > 0) {
                    dg_buf_append_ch(dst, dst_cap, &pos, ' ');
                }
            }
            continue;
        }

        /* Build sanitized single-specifier format into spec_buf (clamp extreme width/prec) */
        spec_len = (size_t)(p - spec_start);
        if (spec_len >= sizeof(spec_buf)) {
            dg_buf_append_mem(dst, dst_cap, &pos, spec_start, spec_len);
            continue;
        }
        memcpy(spec_buf, spec_start, spec_len);
        spec_buf[spec_len] = '\0';

        /* Clamp dynamic widths/precisions so tmp[128] can NEVER overflow */
        if (has_width_arg && width_val > 64) {
            width_val = 64;
        }
        if (has_prec_arg && prec_val > 32) {
            prec_val = 32;
        }
        if (!has_width_arg && width_val > 64) {
            /* Fall back to safe plain specifier without huge static width */
            if (len_mod == 'l') {
                sprintf(spec_buf, "%%l%c", conv);
            } else {
                sprintf(spec_buf, "%%%c", conv);
            }
        }

        tmp[0] = '\0';
        switch (conv) {
            case 'd':
            case 'i':
                if (len_mod == 'l') {
                    long v = va_arg(ap, long);
                    if (has_width_arg && has_prec_arg) sprintf(tmp, spec_buf, width_val, prec_val, v);
                    else if (has_width_arg) sprintf(tmp, spec_buf, width_val, v);
                    else if (has_prec_arg) sprintf(tmp, spec_buf, prec_val, v);
                    else sprintf(tmp, spec_buf, v);
                } else {
                    int v = va_arg(ap, int);
                    if (has_width_arg && has_prec_arg) sprintf(tmp, spec_buf, width_val, prec_val, v);
                    else if (has_width_arg) sprintf(tmp, spec_buf, width_val, v);
                    else if (has_prec_arg) sprintf(tmp, spec_buf, prec_val, v);
                    else sprintf(tmp, spec_buf, v);
                }
                break;

            case 'u':
            case 'o':
            case 'x':
            case 'X':
                if (len_mod == 'l') {
                    unsigned long v = va_arg(ap, unsigned long);
                    if (has_width_arg && has_prec_arg) sprintf(tmp, spec_buf, width_val, prec_val, v);
                    else if (has_width_arg) sprintf(tmp, spec_buf, width_val, v);
                    else if (has_prec_arg) sprintf(tmp, spec_buf, prec_val, v);
                    else sprintf(tmp, spec_buf, v);
                } else {
                    unsigned int v = va_arg(ap, unsigned int);
                    if (has_width_arg && has_prec_arg) sprintf(tmp, spec_buf, width_val, prec_val, v);
                    else if (has_width_arg) sprintf(tmp, spec_buf, width_val, v);
                    else if (has_prec_arg) sprintf(tmp, spec_buf, prec_val, v);
                    else sprintf(tmp, spec_buf, v);
                }
                break;

            case 'f':
            case 'e':
            case 'E':
            case 'g':
            case 'G':
                {
                    double v = va_arg(ap, double);
                    /* Guard against huge exponents overflowing tmp[128] on %f */
                    if (conv == 'f' && (v > 1.0e50 || v < -1.0e50)) {
                        sprintf(tmp, "%.6e", v);
                    } else if (has_width_arg && has_prec_arg) {
                        sprintf(tmp, spec_buf, width_val, prec_val, v);
                    } else if (has_width_arg) {
                        sprintf(tmp, spec_buf, width_val, v);
                    } else if (has_prec_arg) {
                        sprintf(tmp, spec_buf, prec_val, v);
                    } else {
                        sprintf(tmp, spec_buf, v);
                    }
                }
                break;

            case 'p':
                {
                    void *v = va_arg(ap, void *);
                    if (has_width_arg) sprintf(tmp, spec_buf, width_val, v);
                    else sprintf(tmp, spec_buf, v);
                }
                break;

            default:
                dg_buf_append_mem(dst, dst_cap, &pos, spec_start, spec_len);
                continue;
        }

        dg_buf_append_mem(dst, dst_cap, &pos, tmp, strlen(tmp));
    }

    dst[pos] = '\0';
    return pos;
}

/* =========================================================================
 * Low-level 32 KiB buffered OS file I/O helpers
 * ========================================================================= */
static int dg_log_raw_write(dg_logger *log, const char *data, size_t len)
{
    size_t written = 0;

    if (!log->file_open || len == 0) {
        return DG_LOG_OK;
    }

#if defined(_WIN32) || defined(_WIN64)
    while (written < len) {
        DWORD chunk = (len - written > 0x7FFFFFFFUL)
                      ? 0x7FFFFFFFUL
                      : (DWORD)(len - written);
        DWORD nw = 0;
        if (!WriteFile(log->file_handle, data + written, chunk, &nw, NULL) || nw == 0) {
            return DG_LOG_ERR_IO;
        }
        written += (size_t)nw;
    }
#else
    while (written < len) {
        ssize_t nw = write(log->file_fd, data + written, len - written);
        if (nw < 0) {
            if (errno == EINTR) {
                continue;
            }
            return DG_LOG_ERR_IO;
        }
        if (nw == 0) {
            return DG_LOG_ERR_IO;
        }
        written += (size_t)nw;
    }
#endif
    return DG_LOG_OK;
}

static int dg_log_flush_unlocked(dg_logger *log)
{
    int rc;

    if (log == NULL || !log->file_open || log->buf_used == 0) {
        return DG_LOG_OK;
    }
    rc = dg_log_raw_write(log, log->buf, log->buf_used);
    log->buf_used = 0;
    return rc;
}

static int dg_log_buf_write_unlocked(dg_logger *log, const char *data, size_t len)
{
    int rc;

    if (log == NULL || !log->file_open || len == 0) {
        return DG_LOG_OK;
    }

    if (log->buf == NULL || log->buf_cap == 0) {
        return dg_log_raw_write(log, data, len);
    }

    /* If payload fits inside remaining 32 KiB buffer, copy without syscall */
    if (len <= log->buf_cap - log->buf_used) {
        memcpy(log->buf + log->buf_used, data, len);
        log->buf_used += len;
        return DG_LOG_OK;
    }

    /* Flush existing buffer first */
    rc = dg_log_flush_unlocked(log);
    if (rc != DG_LOG_OK) {
        return rc;
    }

    /* If payload is larger than buffer capacity, write directly */
    if (len >= log->buf_cap) {
        return dg_log_raw_write(log, data, len);
    }

    memcpy(log->buf, data, len);
    log->buf_used = len;
    return DG_LOG_OK;
}

static void dg_log_close_unlocked(dg_logger *log)
{
    if (log == NULL || !log->file_open) {
        return;
    }
    (void)dg_log_flush_unlocked(log);
#if defined(_WIN32) || defined(_WIN64)
    CloseHandle(log->file_handle);
    log->file_handle = INVALID_HANDLE_VALUE;
#else
    close(log->file_fd);
    log->file_fd = -1;
#endif
    log->file_open = 0;
}

/* =========================================================================
 * Lifecycle & Global Singleton
 * ========================================================================= */
dg_logger EXPORT *dg_log_create(void)
{
    dg_logger *log;

    log = (dg_logger *)g_dg_alloc.calloc_fn(1, sizeof(dg_logger));
    if (log == NULL) {
        return NULL;
    }

    log->mtx = dg_mutex_create();
    if (log->mtx == NULL) {
        g_dg_alloc.free_fn(log);
        return NULL;
    }

    log->buf = (char *)g_dg_alloc.malloc_fn(DG_LOG_DEFAULT_BUFSIZE);
    if (log->buf == NULL) {
        dg_mutex_destroy(log->mtx);
        g_dg_alloc.free_fn(log);
        return NULL;
    }
    log->buf_cap  = DG_LOG_DEFAULT_BUFSIZE;
    log->buf_used = 0;
    log->file_open = 0;
#if defined(_WIN32) || defined(_WIN64)
    log->file_handle = INVALID_HANDLE_VALUE;
#else
    log->file_fd = -1;
#endif
    return log;
}

void EXPORT dg_log_destroy(dg_logger *log)
{
    if (log == NULL) {
        dg_log_global_shutdown();
        return;
    }

    dg_log_close_unlocked(log);
    if (log->buf != NULL) {
        g_dg_alloc.free_fn(log->buf);
        log->buf = NULL;
    }
    if (log->mtx != NULL) {
        dg_mutex_destroy(log->mtx);
        log->mtx = NULL;
    }
    g_dg_alloc.free_fn(log);
}

dg_logger EXPORT *dg_log_default(void)
{
    if (g_default_logger == NULL) {
        dg_log_global_spin_lock();
        if (g_default_logger == NULL) {
            g_default_logger = dg_log_create();
        }
        dg_log_global_spin_unlock();
    }
    return g_default_logger;
}

void EXPORT dg_log_global_shutdown(void)
{
    dg_logger *old_log = NULL;

    dg_log_global_spin_lock();
    old_log = g_default_logger;
    g_default_logger = NULL;
    dg_log_global_spin_unlock();

    if (old_log != NULL) {
        dg_log_destroy(old_log);
    }
}

/* =========================================================================
 * Buffered Log File Creation, Flush & Finish
 * ========================================================================= */
int EXPORT dg_log_create_file(dg_logger *log, const char *filename, int append_existing)
{
    dg_logger *l = dg_log_resolve(log);
    int do_append;
#if defined(_WIN32) || defined(_WIN64)
    HANDLE h;
    DWORD disp;
#else
    int fd;
    int flags;
    mode_t mode;
#endif

    if (l == NULL) {
        return DG_LOG_ERR_NOMEM;
    }
    if (filename == NULL || filename[0] == '\0') {
        return DG_LOG_ERR_INVALID;
    }
    if (!l->log_to_file) {
        return DG_LOG_ERR_DISABLED;
    }

    do_append = (append_existing < 0)
                ? l->log_append
                : ((append_existing != 0 || l->log_append != 0) ? 1 : 0);

    dg_log_close_unlocked(l);

#if defined(_WIN32) || defined(_WIN64)
    disp = do_append ? OPEN_ALWAYS : CREATE_ALWAYS;
    h = CreateFileA(filename,
                    GENERIC_READ | GENERIC_WRITE,
                    FILE_SHARE_READ,
                    NULL,
                    disp,
                    FILE_ATTRIBUTE_NORMAL,
                    NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return DG_LOG_ERR_IO;
    }
    if (do_append) {
        LARGE_INTEGER zero;
        zero.QuadPart = 0;
        if (!SetFilePointerEx(h, zero, NULL, FILE_END)) {
            CloseHandle(h);
            return DG_LOG_ERR_IO;
        }
    }
    l->file_handle = h;
    l->file_open = 1;
    return DG_LOG_OK;
#else
    mode = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH;
    flags = O_RDWR | O_CREAT | (do_append ? O_APPEND : O_TRUNC);
    fd = open(filename, flags, mode);
    if (fd < 0) {
        return DG_LOG_ERR_IO;
    }
    l->file_fd = fd;
    l->file_open = 1;
    return DG_LOG_OK;
#endif
}

int EXPORT dg_log_create_file_w(dg_logger *log, const wchar_t *filename, int append_existing)
{
    dg_logger *l = dg_log_resolve(log);
    int do_append;
#if defined(_WIN32) || defined(_WIN64)
    HANDLE h;
    DWORD disp;
#else
    size_t wlen = 0;
    size_t i;
    char *narrow;
    int rc;
#endif

    if (l == NULL) {
        return DG_LOG_ERR_NOMEM;
    }
    if (filename == NULL || filename[0] == (wchar_t)0) {
        return DG_LOG_ERR_INVALID;
    }
    if (!l->log_to_file) {
        return DG_LOG_ERR_DISABLED;
    }

    do_append = (append_existing < 0)
                ? l->log_append
                : ((append_existing != 0 || l->log_append != 0) ? 1 : 0);

    dg_log_close_unlocked(l);

#if defined(_WIN32) || defined(_WIN64)
    disp = do_append ? OPEN_ALWAYS : CREATE_ALWAYS;
    h = CreateFileW(filename,
                    GENERIC_READ | GENERIC_WRITE,
                    FILE_SHARE_READ,
                    NULL,
                    disp,
                    FILE_ATTRIBUTE_NORMAL,
                    NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return DG_LOG_ERR_IO;
    }
    if (do_append) {
        LARGE_INTEGER zero;
        zero.QuadPart = 0;
        if (!SetFilePointerEx(h, zero, NULL, FILE_END)) {
            CloseHandle(h);
            return DG_LOG_ERR_IO;
        }
    }
    l->file_handle = h;
    l->file_open = 1;
    return DG_LOG_OK;
#else
    while (filename[wlen] != (wchar_t)0) {
        wlen++;
    }
    narrow = (char *)g_dg_alloc.malloc_fn(wlen * 4 + 1);
    if (narrow == NULL) {
        return DG_LOG_ERR_NOMEM;
    }
    {
        size_t pos = 0;
        for (i = 0; i < wlen; i++) {
            unsigned long cp = (unsigned long)filename[i];
            if (cp < 0x80UL) {
                narrow[pos++] = (char)cp;
            } else if (cp < 0x800UL) {
                narrow[pos++] = (char)(0xC0UL | (cp >> 6));
                narrow[pos++] = (char)(0x80UL | (cp & 0x3FUL));
            } else if (cp < 0x10000UL) {
                narrow[pos++] = (char)(0xE0UL | (cp >> 12));
                narrow[pos++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
                narrow[pos++] = (char)(0x80UL | (cp & 0x3FUL));
            } else {
                narrow[pos++] = (char)(0xF0UL | (cp >> 18));
                narrow[pos++] = (char)(0x80UL | ((cp >> 12) & 0x3FUL));
                narrow[pos++] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
                narrow[pos++] = (char)(0x80UL | (cp & 0x3FUL));
            }
        }
        narrow[pos] = '\0';
    }
    rc = dg_log_create_file(l, narrow, do_append);
    g_dg_alloc.free_fn(narrow);
    return rc;
#endif
}

int EXPORT dg_log_flush(dg_logger *log)
{
    dg_logger *l = dg_log_resolve(log);
    if (l == NULL) {
        return DG_LOG_ERR_INVALID;
    }
    return dg_log_flush_unlocked(l);
}

void EXPORT dg_log_finish(dg_logger *log)
{
    dg_logger *l = (log != NULL) ? log : g_default_logger;
    if (l != NULL) {
        dg_log_close_unlocked(l);
    }
}

/* =========================================================================
 * Synchronization
 * ========================================================================= */
void EXPORT dg_log_lock(dg_logger *log)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL && l->mtx != NULL) {
        dg_mutex_lock(l->mtx);
    }
}

void EXPORT dg_log_unlock(dg_logger *log)
{
    dg_logger *l = (log != NULL) ? log : g_default_logger;
    if (l != NULL && l->mtx != NULL) {
        dg_mutex_unlock(l->mtx);
    }
}

/* =========================================================================
 * Property Getters & Setters
 * ========================================================================= */
void EXPORT dg_log_set_enabled(dg_logger *log, int enabled)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL) { l->enabled = enabled ? 1 : 0; }
}

int EXPORT dg_log_get_enabled(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->enabled : 0;
}

void EXPORT dg_log_set_verbose(dg_logger *log, int enabled)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL) { l->verbose_enabled = enabled ? 1 : 0; }
}

int EXPORT dg_log_get_verbose(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->verbose_enabled : 0;
}

void EXPORT dg_log_set_debug(dg_logger *log, int enabled)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL) { l->debug_enabled = enabled ? 1 : 0; }
}

int EXPORT dg_log_get_debug(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->debug_enabled : 0;
}

void EXPORT dg_log_set_warning(dg_logger *log, int enabled)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL) { l->warning_enabled = enabled ? 1 : 0; }
}

int EXPORT dg_log_get_warning(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->warning_enabled : 0;
}

void EXPORT dg_log_set_to_console(dg_logger *log, int enabled)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL) { l->log_to_console = enabled ? 1 : 0; }
}

int EXPORT dg_log_get_to_console(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->log_to_console : 0;
}

void EXPORT dg_log_set_to_file(dg_logger *log, int enabled, int append)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL) {
        l->log_to_file = enabled ? 1 : 0;
        l->log_append  = append ? 1 : 0;
    }
}

int EXPORT dg_log_get_to_file(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->log_to_file : 0;
}

int EXPORT dg_log_get_file_append(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->log_append : 0;
}

void EXPORT dg_log_set_callback(dg_logger *log, dg_log_fn fn)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL) { l->callback = fn; }
}

dg_log_fn EXPORT dg_log_get_callback(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->callback : (dg_log_fn)0;
}

void EXPORT dg_log_set_user_ctx(dg_logger *log, void *user_ctx)
{
    dg_logger *l = dg_log_resolve(log);
    if (l != NULL) { l->user_ctx = user_ctx; }
}

void EXPORT *dg_log_get_user_ctx(const dg_logger *log)
{
    const dg_logger *l = dg_log_resolve_const(log);
    return (l != NULL) ? l->user_ctx : NULL;
}

/* =========================================================================
 * OS System Error Description Helper
 * ========================================================================= */
size_t EXPORT dg_log_syserror_msg(unsigned long sys_err, char *buf, size_t buf_size)
{
    size_t len = 0;

    if (buf == NULL || buf_size == 0) {
        return 0;
    }
    buf[0] = '\0';

#if defined(_WIN32) || defined(_WIN64)
    {
        DWORD n = FormatMessageA(
            FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            NULL,
            (DWORD)sys_err,
            0,
            buf,
            (DWORD)buf_size,
            NULL);
        len = (size_t)n;
        if (len >= buf_size) {
            len = buf_size - 1;
        }
        buf[len] = '\0';
        while (len > 0 && (buf[len - 1] == '\r' || buf[len - 1] == '\n' ||
                           buf[len - 1] == ' '  || buf[len - 1] == '\t')) {
            buf[--len] = '\0';
        }
    }
#else
    {
        const char *s = strerror((int)sys_err);
        if (s != NULL) {
            size_t slen = strlen(s);
            len = (slen < buf_size - 1) ? slen : (buf_size - 1);
            if (len > 0) {
                memcpy(buf, s, len);
            }
            buf[len] = '\0';
        }
    }
#endif
    return len;
}

/* =========================================================================
 * Core Logging Dispatch (matching sfpx.logger.pas format & routing)
 * ========================================================================= */
static char dg_log_level_char(dg_log_level level)
{
    static const char states[5] = { 'I', 'V', 'D', 'W', 'E' };
    if ((int)level < 0 || (int)level > 4) {
        return '?';
    }
    return states[(int)level];
}

void EXPORT dg_log_write(dg_logger *log, dg_log_level level, const char *msg)
{
    dg_logger *l = dg_log_resolve(log);
    dg_datetime now;
    dg_dt_parts parts;
    char prefix[32];
    size_t prefix_len;
    size_t msg_len;
    const char *text;

    if (l == NULL || !l->enabled) {
        return;
    }

    text = (msg != NULL) ? msg : "";
    msg_len = strlen(text);

    now = dg_dt_now_local();
    memset(&parts, 0, sizeof(parts));
    dg_dt_decode(now, &parts);

    /* Exact sfpx.logger.pas format: "YYYY-MM-DD HH.MM.SS: X - <msg>\r\n" */
    sprintf(prefix, "%04d-%02d-%02d %02d.%02d.%02d: %c - ",
            parts.year, parts.month, parts.day,
            parts.hour, parts.minute, parts.second,
            dg_log_level_char(level));
    prefix_len = strlen(prefix);

    /* User callback takes precedence over console echo; file sink stays independent */
    if (l->callback != (dg_log_fn)0) {
        l->callback(text, level, l->user_ctx);
    } else if (l->log_to_console) {
        fwrite(prefix, 1, prefix_len, stdout);
        if (msg_len > 0) {
            fwrite(text, 1, msg_len, stdout);
        }
        fputc('\n', stdout);
        fflush(stdout);
    }

    if (l->log_to_file && l->file_open) {
        (void)dg_log_buf_write_unlocked(l, prefix, prefix_len);
        if (msg_len > 0) {
            (void)dg_log_buf_write_unlocked(l, text, msg_len);
        }
        (void)dg_log_buf_write_unlocked(l, "\r\n", 2);
        if (level == DG_LOG_ERROR) {
            (void)dg_log_flush_unlocked(l);
        }
    }
}

static void dg_log_error_dispatch(dg_logger *log, unsigned long sys_err, const char *msg)
{
    char combined[DG_LOG_LINE_SCRATCH];
    char err_txt[512];
    size_t pos = 0;
    const char *text = (msg != NULL) ? msg : "";

    if (sys_err == 0UL) {
        dg_log_write(log, DG_LOG_ERROR, text);
        return;
    }

    dg_buf_append_mem(combined, sizeof(combined), &pos, text, strlen(text));
    (void)dg_log_syserror_msg(sys_err, err_txt, sizeof(err_txt));
    {
        char code_hdr[48];
        sprintf(code_hdr, " (%lu): ", sys_err);
        dg_buf_append_mem(combined, sizeof(combined), &pos, code_hdr, strlen(code_hdr));
    }
    dg_buf_append_mem(combined, sizeof(combined), &pos, err_txt, strlen(err_txt));
    dg_log_write(log, DG_LOG_ERROR, combined);
}

void EXPORT dg_log_info(dg_logger *log, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);
    dg_log_write(l, DG_LOG_INFO, line);
}

void EXPORT dg_log_verbose(dg_logger *log, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled || !l->verbose_enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);
    dg_log_write(l, DG_LOG_VERBOSE, line);
}

void EXPORT dg_log_debug(dg_logger *log, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled || !l->debug_enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);
    dg_log_write(l, DG_LOG_DEBUG, line);
}

void EXPORT dg_log_warning(dg_logger *log, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled || !l->warning_enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);
    dg_log_write(l, DG_LOG_WARNING, line);
}

void EXPORT dg_log_error(dg_logger *log, unsigned long sys_err, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);
    dg_log_error_dispatch(l, sys_err, line);
}

void EXPORT dg_log_error_str(dg_logger *log, unsigned long sys_err, const char *msg)
{
    dg_logger *l = dg_log_resolve(log);
    if (l == NULL || !l->enabled) {
        return;
    }
    dg_log_error_dispatch(l, sys_err, msg);
}

/* =========================================================================
 * Thread-Safe Logging Routines (Mutex-Guarded)
 * ========================================================================= */
void EXPORT dg_log_safe_write(dg_logger *log, dg_log_level level, const char *msg)
{
    dg_logger *l = dg_log_resolve(log);
    if (l == NULL) {
        return;
    }
    dg_mutex_lock(l->mtx);
    dg_log_write(l, level, msg);
    dg_mutex_unlock(l->mtx);
}

void EXPORT dg_log_safe_info(dg_logger *log, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);

    dg_mutex_lock(l->mtx);
    if (l->enabled) {
        dg_log_write(l, DG_LOG_INFO, line);
    }
    dg_mutex_unlock(l->mtx);
}

void EXPORT dg_log_safe_verbose(dg_logger *log, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled || !l->verbose_enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);

    dg_mutex_lock(l->mtx);
    if (l->enabled && l->verbose_enabled) {
        dg_log_write(l, DG_LOG_VERBOSE, line);
    }
    dg_mutex_unlock(l->mtx);
}

void EXPORT dg_log_safe_debug(dg_logger *log, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled || !l->debug_enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);

    dg_mutex_lock(l->mtx);
    if (l->enabled && l->debug_enabled) {
        dg_log_write(l, DG_LOG_DEBUG, line);
    }
    dg_mutex_unlock(l->mtx);
}

void EXPORT dg_log_safe_warning(dg_logger *log, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled || !l->warning_enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);

    dg_mutex_lock(l->mtx);
    if (l->enabled && l->warning_enabled) {
        dg_log_write(l, DG_LOG_WARNING, line);
    }
    dg_mutex_unlock(l->mtx);
}

void EXPORT dg_log_safe_error(dg_logger *log, unsigned long sys_err, const char *fmt, ...)
{
    dg_logger *l = dg_log_resolve(log);
    char line[DG_LOG_LINE_SCRATCH];
    va_list ap;

    if (l == NULL || !l->enabled) {
        return;
    }
    va_start(ap, fmt);
    (void)dg_log_vformat(line, sizeof(line), fmt, ap);
    va_end(ap);

    dg_mutex_lock(l->mtx);
    if (l->enabled) {
        dg_log_error_dispatch(l, sys_err, line);
    }
    dg_mutex_unlock(l->mtx);
}

void EXPORT dg_log_safe_error_str(dg_logger *log, unsigned long sys_err, const char *msg)
{
    dg_logger *l = dg_log_resolve(log);
    if (l == NULL) {
        return;
    }
    dg_mutex_lock(l->mtx);
    if (l->enabled) {
        dg_log_error_dispatch(l, sys_err, msg);
    }
    dg_mutex_unlock(l->mtx);
}
