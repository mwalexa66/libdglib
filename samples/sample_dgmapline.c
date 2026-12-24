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
 * @file sample_dgmapline.c
 * @brief Beginner walkthrough and benchmark for the @c dgmapline module.
 *
 * Demonstrates:
 *  1. Cross-platform memory-mapped file lifecycle (dg_mapfile_open(),
 *     dg_mapfile_open_w(), dg_mapfile_from_mem(), size/tell/eof/rewind,
 *     zero-copy dg_mapfile_next_slice(), and dg_mapline()).
 *  2. Win32-style two-call exact size probe (lineptr == NULL / *n == 0)
 *     for both dg_mapline() and dg_mapline_w() without advancing cursor.
 *  3. Slab-pooled @c sbuf line reading via dg_mapline_to_sbuf(), including
 *     transparent pool -> heap promotion on long lines (> SBUF_POOL_BUF_SIZE).
 *  4. Win32-friendly Unicode dg_mapline_w() decoding UTF-8 directly from the
 *     mapped view (ASCII, Latin, Thai, 4-byte emoji surrogate pair / UTF-32,
 *     and malformed UTF-8 -> U+FFFD recovery without losing newlines).
 *  5. Head-to-head throughput benchmark over 20,000 lines comparing:
 *     dg_mapfile_next_slice() (zero-copy), dg_mapline(), dg_mapline_to_sbuf(),
 *     dg_mapline_w(), and stdio dg_getline().
 */

#include "libdglib.h"
#include "dgmapline.h"
#include "dggetline.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DGM_TMP_BASIC   "sample_dgmapline_basic.tmp"
#define DGM_TMP_UTF8    "sample_dgmapline_utf8.tmp"
#define DGM_TMP_BENCH   "sample_dgmapline_bench.tmp"
#define DGM_BENCH_LINES 20000UL

static void dgm_print_preview(const char *s, size_t len, size_t max_chars)
{
    size_t i;
    size_t end;

    end = len;
    while (end > 0 && (s[end - 1] == '\n' || s[end - 1] == '\r')) {
        end--;
    }

    putchar('"');
    for (i = 0; i < end && i < max_chars; i++) {
        unsigned char c;
        c = (unsigned char)s[i];
        if (c == '\0') {
            fputs("\\0", stdout);
        } else if (c < 0x20U || c == 0x7FU) {
            printf("\\x%02X", (unsigned int)c);
        } else {
            putchar((int)c);
        }
    }
    if (end > max_chars) {
        fputs("...", stdout);
    }
    putchar('"');
}

static void dgm_print_wcodes(const wchar_t *ws, size_t len, size_t max_units)
{
    size_t i;
    size_t limit;

    limit = (len < max_units) ? len : max_units;
    for (i = 0; i < limit; i++) {
        if (i > 0) {
            putchar(' ');
        }
        printf("U+%04lX", (unsigned long)ws[i]);
    }
    if (len > max_units) {
        fputs(" ...", stdout);
    }
}

/* =========================================================================
 * Part 1: Lifecycle, dg_mapline(), Zero-Copy Slices, Wide Path & Mem View
 * ========================================================================= */
static int dgm_part1_narrow(const char *cli_path)
{
    FILE *fp;
    dg_mapfile *mf;
    char *line;
    size_t cap;
    ssize_t nread;
    unsigned long line_no;
    size_t total_bytes;
    size_t longest;
    int using_cli;
    int ok;
    const char *slice;
    size_t slice_len;
    unsigned long slice_count;
    const char *mem_src;
    wchar_t wpath[64];
    size_t i;

    printf("=== Part 1: Memory-Mapped Lifecycle, dg_mapline() & Zero-Copy Slices ===\n");

    mf = NULL;
    using_cli = 0;
    if (cli_path != NULL) {
        mf = dg_mapfile_open(cli_path);
        if (mf != NULL) {
            using_cli = 1;
            printf("Input source: mapped file \"%s\" (%lu bytes)\n",
                   cli_path, (unsigned long)dg_mapfile_size(mf));
        } else {
            printf("Note: could not map \"%s\", falling back to synthetic file.\n",
                   cli_path);
        }
    }

    if (mf == NULL) {
        fp = fopen(DGM_TMP_BASIC, "wb");
        if (fp == NULL) {
            printf("ERROR: cannot create %s\n", DGM_TMP_BASIC);
            return -1;
        }
        fputs("Flight plan: VTBS -> VTSP (FL340)\n", fp);
        fputs("Waypoint: BKK V16 GOMES DCT SRT V14 ALEP\n", fp);
        fputs("\n", fp);
        fwrite("Embedded\0NUL\0bytes preserved!\n", 1, 30, fp);
        fputs("Final line without trailing newline", fp);
        fclose(fp);

        mf = dg_mapfile_open(DGM_TMP_BASIC);
        if (mf == NULL) {
            (void)remove(DGM_TMP_BASIC);
            printf("ERROR: dg_mapfile_open(%s) failed\n", DGM_TMP_BASIC);
            return -1;
        }
        printf("Input source: synthetic mapped file (%lu bytes, empty line + NULs + no-LF tail)\n",
               (unsigned long)dg_mapfile_size(mf));
    }

    line = NULL;
    cap = 0;
    line_no = 0;
    total_bytes = 0;
    longest = 0;

    while ((nread = dg_mapline(&line, &cap, mf)) >= 0) {
        line_no++;
        total_bytes += (size_t)nread;
        if ((size_t)nread > longest) {
            longest = (size_t)nread;
        }
        if (line_no <= 5UL) {
            printf("  [line %lu] len=%3ld cap=%3lu pos=%4lu -> ",
                   line_no, (long)nread, (unsigned long)cap,
                   (unsigned long)dg_mapfile_tell(mf));
            dgm_print_preview(line, (size_t)nread, 52);
            putchar('\n');
        }
    }
    ok = (dg_mapfile_eof(mf) == 1 && total_bytes == dg_mapfile_size(mf));
    printf("Summary: %lu lines, %lu/%lu bytes, longest=%lu, eof=%d, reused cap=%lu\n",
           line_no, (unsigned long)total_bytes, (unsigned long)dg_mapfile_size(mf),
           (unsigned long)longest, dg_mapfile_eof(mf), (unsigned long)cap);

    /* Rewind and verify zero-copy dg_mapfile_next_slice() */
    dg_mapfile_rewind(mf);
    slice_count = 0;
    while ((slice = dg_mapfile_next_slice(mf, &slice_len)) != NULL) {
        slice_count++;
    }
    if (slice_count != line_no) {
        ok = 0;
    }
    printf("dg_mapfile_rewind() + dg_mapfile_next_slice(): %lu zero-copy slices (match=%s)\n",
           slice_count, (slice_count == line_no) ? "OK" : "FAIL");

    dg_mapfile_close(mf);

    /* Wide path open check (dg_mapfile_open_w) when using our local temp file */
    if (!using_cli) {
        for (i = 0; DGM_TMP_BASIC[i] != '\0' && i < 63; i++) {
            wpath[i] = (wchar_t)(unsigned char)DGM_TMP_BASIC[i];
        }
        wpath[i] = (wchar_t)0;

        mf = dg_mapfile_open_w(wpath);
        if (mf == NULL || dg_mapfile_size(mf) != total_bytes) {
            ok = 0;
        } else {
            printf("dg_mapfile_open_w(): mapped %lu bytes via wide path OK\n",
                   (unsigned long)dg_mapfile_size(mf));
        }
        dg_mapfile_close(mf);
        (void)remove(DGM_TMP_BASIC);
    }

    /* Zero-copy in-memory wrapper (dg_mapfile_from_mem) + 0-byte empty edge case */
    mem_src = "alpha\nbeta\ngamma";
    mf = dg_mapfile_from_mem(mem_src, strlen(mem_src));
    if (mf == NULL) {
        ok = 0;
    } else {
        unsigned long mem_lines;
        mem_lines = 0;
        printf("dg_mapfile_from_mem():");
        while ((nread = dg_mapline(&line, &cap, mf)) >= 0) {
            mem_lines++;
            printf(" [%lu]=", mem_lines);
            dgm_print_preview(line, (size_t)nread, 16);
        }
        printf(" (%lu lines)\n", mem_lines);
        if (mem_lines != 3UL) {
            ok = 0;
        }
        dg_mapfile_close(mf);
    }

    mf = dg_mapfile_from_mem(NULL, 0);
    if (mf == NULL || dg_mapfile_size(mf) != 0 || dg_mapfile_eof(mf) != 1 ||
        dg_mapline(&line, &cap, mf) != -1) {
        ok = 0;
    }
    dg_mapfile_close(mf);
    dg_mapline_free(line);

    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Win32-Style Two-Call Exact Size Probe (lineptr == NULL / *n == 0)
 * ========================================================================= */
static int dgm_part2_size_probe(void)
{
    const char *sample_data;
    dg_mapfile *mf;
    size_t pos_before;
    size_t need;
    char *exact_buf;
    ssize_t nread;
    size_t wneed;
    wchar_t *wbuf;
    int ok;

    printf("\n=== Part 2: Win32-Style Two-Call Size Probe ===\n");

    sample_data = "Exact-sized mapped line before allocation!\nCaf\xC3\xA9 \xF0\x9F\x98\x80\n";
    mf = dg_mapfile_from_mem(sample_data, strlen(sample_data));
    if (mf == NULL) {
        printf("ERROR: dg_mapfile_from_mem failed\n");
        return -1;
    }

    /* Narrow size probe: cursor must not advance */
    pos_before = dg_mapfile_tell(mf);
    need = 0;
    nread = dg_mapline(NULL, &need, mf);
    ok = (nread == -1 && need == 44 && dg_mapfile_tell(mf) == pos_before);
    printf("1st call dg_mapline(NULL, &need, mf) -> rc=%ld, need=%lu bytes, pos=%lu (unchanged)\n",
           (long)nread, (unsigned long)need, (unsigned long)dg_mapfile_tell(mf));

    exact_buf = (char *)malloc(need);
    if (exact_buf == NULL) {
        dg_mapfile_close(mf);
        return -1;
    }
    nread = dg_mapline(&exact_buf, &need, mf);
    if (nread != 43) {
        ok = 0;
    }
    printf("2nd call dg_mapline(&exact_buf, &need, mf) -> rc=%ld, cap=%lu -> ",
           (long)nread, (unsigned long)need);
    dgm_print_preview(exact_buf, (nread > 0) ? (size_t)nread : 0, 56);
    putchar('\n');
    free(exact_buf);

    /* Wide size probe on line 2 ("Cafe <emoji>\n") */
    pos_before = dg_mapfile_tell(mf);
    wneed = 0;
    nread = dg_mapline_w(NULL, &wneed, mf);
    if (nread != -1 || wneed == 0 || dg_mapfile_tell(mf) != pos_before) {
        ok = 0;
    }
    printf("1st call dg_mapline_w(NULL, &wneed, mf) -> rc=%ld, wneed=%lu wchar_t units, pos=%lu\n",
           (long)nread, (unsigned long)wneed, (unsigned long)dg_mapfile_tell(mf));

    wbuf = (wchar_t *)malloc(wneed * sizeof(wchar_t));
    if (wbuf == NULL) {
        dg_mapfile_close(mf);
        return -1;
    }
    nread = dg_mapline_w(&wbuf, &wneed, mf);
    if (nread <= 0 || (size_t)nread + 1 != wneed) {
        ok = 0;
    }
    printf("2nd call dg_mapline_w(&wbuf, &wneed, mf) -> rc=%ld units: ", (long)nread);
    dgm_print_wcodes(wbuf, (nread > 0) ? (size_t)nread : 0, 10);
    putchar('\n');

    free(wbuf);
    dg_mapfile_close(mf);

    printf("Size-probe verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Slab-Pooled sbuf Streaming (dg_mapline_to_sbuf)
 * ========================================================================= */
static int dgm_part3_sbuf(void)
{
    FILE *fp;
    dg_mapfile *mf;
    sbuf *sb;
    ssize_t nread;
    size_t i;
    int ok;

    printf("\n=== Part 3: Slab-Pooled sbuf Streaming (dg_mapline_to_sbuf) ===\n");

    fp = fopen(DGM_TMP_BASIC, "wb");
    if (fp == NULL) {
        printf("ERROR: cannot create sbuf temp file\n");
        return -1;
    }
    fputs("Short mapped line #1 fits inside SBUF_POOL_BUF_SIZE (256 B)\n", fp);
    fputs("Short mapped line #2 reuses the slab slot with zero mallocs\n", fp);
    for (i = 0; i < 2048; i++) {
        fputc('A' + (int)(i % 26), fp);
    }
    fputc('\n', fp);
    fclose(fp);

    mf = dg_mapfile_open(DGM_TMP_BASIC);
    if (mf == NULL) {
        (void)remove(DGM_TMP_BASIC);
        return -1;
    }

    sb = sbuf_init(0);
    if (sb == NULL) {
        dg_mapfile_close(mf);
        (void)remove(DGM_TMP_BASIC);
        return -1;
    }

    ok = 1;
    for (i = 1; i <= 2; i++) {
        nread = dg_mapline_to_sbuf(sb, mf);
        if (nread < 0 || !sb->is_pooled) {
            ok = 0;
        }
        printf("  [line %lu] len=%4ld cap=%4lu is_pooled=%u -> ",
               (unsigned long)i, (long)nread,
               (unsigned long)sb->capacity, (unsigned int)sb->is_pooled);
        dgm_print_preview(sb->data, sb->len, 52);
        putchar('\n');
    }

    nread = dg_mapline_to_sbuf(sb, mf);
    if (nread != 2049 || sb->is_pooled != 0) {
        ok = 0;
    }
    printf("  [line 3] len=%4ld cap=%4lu is_pooled=%u (auto-promoted to heap!) -> ",
           (long)nread, (unsigned long)sb->capacity, (unsigned int)sb->is_pooled);
    dgm_print_preview(sb->data, sb->len, 32);
    putchar('\n');

    sbuf_kill(sb);
    dg_mapfile_close(mf);
    (void)remove(DGM_TMP_BASIC);

    printf("Pooled sbuf verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 4: Unicode dg_mapline_w() (UTF-8 Mapped View -> wchar_t)
 * ========================================================================= */
static int dgm_part4_wide(void)
{
    FILE *fp;
    dg_mapfile *mf;
    wchar_t *wline;
    size_t wcap;
    ssize_t wlen;
    unsigned long line_no;
    int ok;

    printf("\n=== Part 4: Unicode dg_mapline_w() (sizeof(wchar_t)=%lu) ===\n",
           (unsigned long)sizeof(wchar_t));

    fp = fopen(DGM_TMP_UTF8, "wb");
    if (fp == NULL) {
        printf("ERROR: cannot create UTF-8 temp file\n");
        return -1;
    }
    fputs("Hello libdglib!\n", fp);
    fputs("Caf\xC3\xA9 na\xC3\xAFve\n", fp);
    fputs("\xE0\xB8\xAA\xE0\xB8\xA7\xE0\xB8\xB1\xE0\xB8\xAA\xE0\xB8\x94\xE0\xB8\xB5\n", fp);
    fputs("Hi \xF0\x9F\x98\x80!\n", fp);
    fputs("Bad:\xFF\n", fp);
    fclose(fp);

    mf = dg_mapfile_open(DGM_TMP_UTF8);
    if (mf == NULL) {
        (void)remove(DGM_TMP_UTF8);
        return -1;
    }

    wline = NULL;
    wcap = 0;
    ok = 1;

    for (line_no = 1; line_no <= 5UL; line_no++) {
        wlen = dg_mapline_w(&wline, &wcap, mf);
        if (wlen < 0) {
            ok = 0;
            break;
        }
        printf("  [wline %lu] units=%2ld -> ", line_no, (long)wlen);
        dgm_print_wcodes(wline, (size_t)wlen, 10);
        putchar('\n');

        if (line_no == 3UL) {
            if (wlen != 7 || (unsigned long)wline[0] != 0x0E2AUL) {
                ok = 0;
            }
        } else if (line_no == 4UL) {
            if (sizeof(wchar_t) == 2) {
                if (wlen != 7 ||
                    (unsigned long)wline[3] != 0xD83DUL ||
                    (unsigned long)wline[4] != 0xDE00UL) {
                    ok = 0;
                }
            } else {
                unsigned long cp3;
                cp3 = (unsigned long)wline[3];
                if (wlen != 6 || cp3 != 0x1F600UL) {
                    ok = 0;
                }
            }
        } else if (line_no == 5UL) {
            if (wlen != 6 ||
                (unsigned long)wline[4] != 0xFFFDUL ||
                wline[5] != (wchar_t)'\n') {
                ok = 0;
            }
        }
    }

    dg_mapline_free(wline);
    dg_mapfile_close(mf);
    (void)remove(DGM_TMP_UTF8);

    printf("Unicode decoding & recovery verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 5: Throughput Benchmark (20,000 lines: mmap vs stdio dg_getline)
 * ========================================================================= */
static int dgm_part5_benchmark(void)
{
    FILE *fp;
    dg_mapfile *mf;
    unsigned long i;
    size_t file_bytes;
    const char *slice;
    size_t slice_len;
    char *line;
    size_t cap;
    sbuf *sb;
    wchar_t *wline;
    size_t wcap;
    ssize_t nread;
    unsigned long c_slice;
    unsigned long c_narrow;
    unsigned long c_sbuf;
    unsigned long c_wide;
    unsigned long c_stdio;
    size_t sink_bytes;
    dg_dt_u64 t0;
    double ms_slice;
    double ms_narrow;
    double ms_sbuf;
    double ms_wide;
    double ms_stdio;
    double mb;

    printf("\n=== Part 5: Throughput Benchmark (%lu lines: dgmapline vs dggetline) ===\n",
           DGM_BENCH_LINES);

    fp = fopen(DGM_TMP_BENCH, "wb");
    if (fp == NULL) {
        printf("ERROR: cannot create benchmark temp file\n");
        return -1;
    }

    file_bytes = 0;
    for (i = 0; i < DGM_BENCH_LINES; i++) {
        int written;
        written = fprintf(fp,
            "2026-12-14 10:30:%02lu.%03lu [INFO] route=VTBS-VTSP wpt=WPT%05lu alt=FL340 msg=Caf\xC3\xA9\n",
            (unsigned long)(i % 60UL),
            (unsigned long)(i % 1000UL),
            i);
        if (written > 0) {
            file_bytes += (size_t)written;
        }
    }
    fclose(fp);

    mf = dg_mapfile_open(DGM_TMP_BENCH);
    if (mf == NULL) {
        (void)remove(DGM_TMP_BENCH);
        printf("ERROR: dg_mapfile_open(%s) failed\n", DGM_TMP_BENCH);
        return -1;
    }
    mb = (double)file_bytes / (1024.0 * 1024.0);
    sink_bytes = 0;

    /* Pass 1: zero-copy dg_mapfile_next_slice() */
    dg_mapfile_rewind(mf);
    c_slice = 0;
    t0 = dg_dt_tick_us64();
    while ((slice = dg_mapfile_next_slice(mf, &slice_len)) != NULL) {
        c_slice++;
        sink_bytes += slice_len + (size_t)(unsigned char)slice[0];
    }
    ms_slice = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* Pass 2: dg_mapline() */
    dg_mapfile_rewind(mf);
    line = NULL;
    cap = 0;
    c_narrow = 0;
    t0 = dg_dt_tick_us64();
    while ((nread = dg_mapline(&line, &cap, mf)) >= 0) {
        c_narrow++;
        sink_bytes += (size_t)nread;
    }
    ms_narrow = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    dg_mapline_free(line);

    /* Pass 3: dg_mapline_to_sbuf() */
    dg_mapfile_rewind(mf);
    sb = sbuf_init(0);
    if (sb == NULL) {
        dg_mapfile_close(mf);
        (void)remove(DGM_TMP_BENCH);
        return -1;
    }
    c_sbuf = 0;
    t0 = dg_dt_tick_us64();
    while ((nread = dg_mapline_to_sbuf(sb, mf)) >= 0) {
        c_sbuf++;
        sink_bytes += (size_t)nread;
    }
    ms_sbuf = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    sbuf_kill(sb);

    /* Pass 4: dg_mapline_w() */
    dg_mapfile_rewind(mf);
    wline = NULL;
    wcap = 0;
    c_wide = 0;
    t0 = dg_dt_tick_us64();
    while ((nread = dg_mapline_w(&wline, &wcap, mf)) >= 0) {
        c_wide++;
        sink_bytes += (size_t)nread;
    }
    ms_wide = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    dg_mapline_free(wline);

    dg_mapfile_close(mf);

    /* Pass 5 (baseline): stdio dg_getline() on the identical file */
    fp = fopen(DGM_TMP_BENCH, "rb");
    if (fp == NULL) {
        (void)remove(DGM_TMP_BENCH);
        return -1;
    }
    line = NULL;
    cap = 0;
    c_stdio = 0;
    t0 = dg_dt_tick_us64();
    while ((nread = dg_getline(&line, &cap, fp)) >= 0) {
        c_stdio++;
        sink_bytes += (size_t)nread;
    }
    ms_stdio = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    dg_getline_free(line);
    fclose(fp);

    (void)remove(DGM_TMP_BENCH);

    printf("Dataset: %lu lines (%.2f MB, checksum=%lu)\n",
           DGM_BENCH_LINES, mb, (unsigned long)(sink_bytes & 0xFFFFUL));
    printf("  1. dg_mapfile_next_slice() : %7.3f ms | %10.0f lines/s | %7.2f MB/s (read=%lu)\n",
           ms_slice,
           (ms_slice > 0.0) ? ((double)c_slice * 1000.0 / ms_slice) : 0.0,
           (ms_slice > 0.0) ? (mb * 1000.0 / ms_slice) : 0.0,
           c_slice);
    printf("  2. dg_mapline()            : %7.3f ms | %10.0f lines/s | %7.2f MB/s (read=%lu)\n",
           ms_narrow,
           (ms_narrow > 0.0) ? ((double)c_narrow * 1000.0 / ms_narrow) : 0.0,
           (ms_narrow > 0.0) ? (mb * 1000.0 / ms_narrow) : 0.0,
           c_narrow);
    printf("  3. dg_mapline_to_sbuf()    : %7.3f ms | %10.0f lines/s | %7.2f MB/s (read=%lu)\n",
           ms_sbuf,
           (ms_sbuf > 0.0) ? ((double)c_sbuf * 1000.0 / ms_sbuf) : 0.0,
           (ms_sbuf > 0.0) ? (mb * 1000.0 / ms_sbuf) : 0.0,
           c_sbuf);
    printf("  4. dg_mapline_w()          : %7.3f ms | %10.0f lines/s | %7.2f MB/s (read=%lu)\n",
           ms_wide,
           (ms_wide > 0.0) ? ((double)c_wide * 1000.0 / ms_wide) : 0.0,
           (ms_wide > 0.0) ? (mb * 1000.0 / ms_wide) : 0.0,
           c_wide);
    printf("  5. dg_getline() [stdio]    : %7.3f ms | %10.0f lines/s | %7.2f MB/s (read=%lu)\n",
           ms_stdio,
           (ms_stdio > 0.0) ? ((double)c_stdio * 1000.0 / ms_stdio) : 0.0,
           (ms_stdio > 0.0) ? (mb * 1000.0 / ms_stdio) : 0.0,
           c_stdio);
    if (ms_narrow > 0.0 && ms_slice > 0.0) {
        printf("  Speedup over stdio dg_getline(): dg_mapline=%.1fx, next_slice=%.1fx\n",
               ms_stdio / ms_narrow, ms_stdio / ms_slice);
    }

    if (c_slice != DGM_BENCH_LINES ||
        c_narrow != DGM_BENCH_LINES ||
        c_sbuf != DGM_BENCH_LINES ||
        c_wide != DGM_BENCH_LINES ||
        c_stdio != DGM_BENCH_LINES) {
        printf("ERROR: benchmark line count mismatch!\n");
        return -1;
    }

    return 0;
}

int dgmapline_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    const char *cli_path;
    int rc;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    cli_path = (argc > 1 && argv != NULL && argv[1] != NULL && argv[1][0] != '\0')
               ? argv[1] : NULL;

    rc = 0;
    if (dgm_part1_narrow(cli_path) != 0) {
        rc = -1;
    }
    if (rc == 0 && dgm_part2_size_probe() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgm_part3_sbuf() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgm_part4_wide() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgm_part5_benchmark() != 0) {
        rc = -1;
    }

    sbuf_pool_shutdown();

    printf("\n[Benchmark] dgmapline_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dgmapline_test(argc, argv);
}
#endif
