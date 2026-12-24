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
 * @file sample_dggetline.c
 * @brief Beginner walkthrough and benchmark for the @c dggetline module.
 *
 * Demonstrates:
 *  1. POSIX-compatible dg_getline() and dg_getdelim() with buffer reuse,
 *     optional CLI input file (or synthetic fallback), custom delimiters,
 *     and embedded NUL-byte preservation.
 *  2. Win32-style two-call size probe (lineptr == NULL or *n == 0) that
 *     computes the exact required buffer size and restores the stream offset.
 *  3. Pooled @c sbuf line reading via dg_getline_to_sbuf() and
 *     dg_getdelim_to_sbuf(), including transparent slab-pool -> heap promotion
 *     on long lines (> SBUF_POOL_BUF_SIZE).
 *  4. Win32-friendly Unicode dg_getline_w() and dg_getdelim_w() decoding
 *     UTF-8 streams (ASCII, Latin, Thai, 4-byte emoji surrogate pairs / UTF-32,
 *     and malformed UTF-8 -> U+FFFD recovery without swallowing '\\n').
 *  5. Throughput benchmark comparing dg_getline(), dg_getline_to_sbuf(),
 *     and dg_getline_w() over 20,000 lines.
 */

#include "libdglib.h"
#include "dggetline.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DGL_TMP_BASIC   "sample_dggetline_basic.tmp"
#define DGL_TMP_UTF8    "sample_dggetline_utf8.tmp"
#define DGL_TMP_BENCH   "sample_dggetline_bench.tmp"
#define DGL_BENCH_LINES 20000UL

static void dgl_print_preview(const char *s, size_t len, size_t max_chars)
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

static void dgl_print_wcodes(const wchar_t *ws, size_t len, size_t max_units)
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
 * Part 1: dg_getline() & dg_getdelim() (CLI file or synthetic stream)
 * ========================================================================= */
static int dgl_part1_narrow(const char *cli_path)
{
    FILE *fp;
    char *line;
    size_t cap;
    ssize_t nread;
    unsigned long line_no;
    size_t total_bytes;
    size_t longest;
    int using_cli;
    int ok;

    printf("=== Part 1: POSIX-Compatible dg_getline() & dg_getdelim() ===\n");

    fp = NULL;
    using_cli = 0;
    if (cli_path != NULL) {
        fp = fopen(cli_path, "rb");
        if (fp != NULL) {
            using_cli = 1;
            printf("Input source: file \"%s\"\n", cli_path);
        } else {
            printf("Note: could not open \"%s\", falling back to synthetic stream.\n",
                   cli_path);
        }
    }

    if (fp == NULL) {
        fp = fopen(DGL_TMP_BASIC, "wb+");
        if (fp == NULL) {
            printf("ERROR: cannot create %s\n", DGL_TMP_BASIC);
            return -1;
        }
        fputs("Flight plan: VTBS -> VTSP (FL340)\n", fp);
        fputs("Waypoint: BKK V16 GOMES DCT SRT V14 ALEP\n", fp);
        fputs("\n", fp);
        fwrite("Embedded\0NUL\0bytes preserved!\n", 1, 30, fp);
        fputs("Final line without trailing newline", fp);
        rewind(fp);
        printf("Input source: synthetic 5-line stream (with empty line, embedded NULs, no-LF tail)\n");
    }

    line = NULL;
    cap = 0;
    line_no = 0;
    total_bytes = 0;
    longest = 0;

    while ((nread = dg_getline(&line, &cap, fp)) >= 0) {
        line_no++;
        total_bytes += (size_t)nread;
        if ((size_t)nread > longest) {
            longest = (size_t)nread;
        }
        if (line_no <= 5UL) {
            printf("  [line %lu] len=%3ld cap=%3lu -> ",
                   line_no, (long)nread, (unsigned long)cap);
            dgl_print_preview(line, (size_t)nread, 56);
            putchar('\n');
        }
    }
    printf("Summary: %lu lines, %lu bytes, longest=%lu bytes, final reused cap=%lu\n",
           line_no, (unsigned long)total_bytes,
           (unsigned long)longest, (unsigned long)cap);

    fclose(fp);
    if (!using_cli) {
        (void)remove(DGL_TMP_BASIC);
    }

    /* Custom delimiter demo: dg_getdelim(..., ',', fp) */
    fp = fopen(DGL_TMP_BASIC, "wb+");
    if (fp == NULL) {
        dg_getline_free(line);
        printf("ERROR: cannot create delimiter temp file\n");
        return -1;
    }
    fputs("VTBS,BKK,GOMES,SRT,VTSP", fp);
    rewind(fp);

    printf("dg_getdelim(',') tokens:");
    ok = 1;
    line_no = 0;
    while ((nread = dg_getdelim(&line, &cap, ',', fp)) >= 0) {
        line_no++;
        printf(" [%lu]=", line_no);
        dgl_print_preview(line, (size_t)nread, 24);
    }
    printf(" (%lu tokens, reused cap=%lu)\n", line_no, (unsigned long)cap);
    if (line_no != 5UL) {
        ok = 0;
    }

    fclose(fp);
    (void)remove(DGL_TMP_BASIC);
    dg_getline_free(line);

    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Win32-Style Two-Call Exact Size Probe (lineptr == NULL / *n == 0)
 * ========================================================================= */
static int dgl_part2_size_probe(void)
{
    FILE *fp;
    size_t need;
    char *exact_buf;
    ssize_t nread;
    size_t wneed;
    wchar_t *wbuf;
    int ok;

    printf("\n=== Part 2: Win32-Style Two-Call Size Probe ===\n");

    fp = fopen(DGL_TMP_BASIC, "wb+");
    if (fp == NULL) {
        printf("ERROR: cannot create probe temp file\n");
        return -1;
    }
    fputs("Exact-sized line measured before allocation!\n", fp);
    fputs("Caf\xC3\xA9 \xF0\x9F\x98\x80\n", fp);
    rewind(fp);

    /* Narrow probe: lineptr == NULL returns -1 and populates required bytes */
    need = 0;
    nread = dg_getline(NULL, &need, fp);
    ok = (nread == -1 && need == 46);
    printf("1st call dg_getline(NULL, &need, fp) -> rc=%ld, need=%lu bytes (exact incl. NUL)\n",
           (long)nread, (unsigned long)need);

    exact_buf = (char *)malloc(need);
    if (exact_buf == NULL) {
        fclose(fp);
        (void)remove(DGL_TMP_BASIC);
        return -1;
    }
    nread = dg_getline(&exact_buf, &need, fp);
    if (nread != 45) {
        ok = 0;
    }
    printf("2nd call dg_getline(&exact_buf, &need, fp) -> rc=%ld, cap=%lu -> ",
           (long)nread, (unsigned long)need);
    dgl_print_preview(exact_buf, (nread > 0) ? (size_t)nread : 0, 56);
    putchar('\n');
    free(exact_buf);

    /* Wide probe on the second line (UTF-8 "Cafe <emoji>\n") */
    wneed = 0;
    nread = dg_getline_w(NULL, &wneed, fp);
    if (nread != -1 || wneed == 0) {
        ok = 0;
    }
    printf("1st call dg_getline_w(NULL, &wneed, fp) -> rc=%ld, wneed=%lu wchar_t units\n",
           (long)nread, (unsigned long)wneed);

    wbuf = (wchar_t *)malloc(wneed * sizeof(wchar_t));
    if (wbuf == NULL) {
        fclose(fp);
        (void)remove(DGL_TMP_BASIC);
        return -1;
    }
    nread = dg_getline_w(&wbuf, &wneed, fp);
    if (nread <= 0 || (size_t)nread + 1 != wneed) {
        ok = 0;
    }
    printf("2nd call dg_getline_w(&wbuf, &wneed, fp) -> rc=%ld units: ", (long)nread);
    dgl_print_wcodes(wbuf, (nread > 0) ? (size_t)nread : 0, 10);
    putchar('\n');

    free(wbuf);
    fclose(fp);
    (void)remove(DGL_TMP_BASIC);

    printf("Size-probe verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Pooled sbuf Streaming (dg_getline_to_sbuf / dg_getdelim_to_sbuf)
 * ========================================================================= */
static int dgl_part3_sbuf(void)
{
    FILE *fp;
    sbuf *sb;
    ssize_t nread;
    size_t i;
    int ok;

    printf("\n=== Part 3: Slab-Pooled sbuf Streaming (dg_getline_to_sbuf) ===\n");

    fp = fopen(DGL_TMP_BASIC, "wb+");
    if (fp == NULL) {
        printf("ERROR: cannot create sbuf temp file\n");
        return -1;
    }
    fputs("Short line #1 fits in SBUF_POOL_BUF_SIZE (256 B)\n", fp);
    fputs("Short line #2 reuses the exact same pool slot with zero mallocs\n", fp);
    for (i = 0; i < 2048; i++) {
        fputc('A' + (int)(i % 26), fp);
    }
    fputc('\n', fp);
    fputs("field1|field2|field3\n", fp);
    rewind(fp);

    sb = sbuf_init(0);
    if (sb == NULL) {
        fclose(fp);
        (void)remove(DGL_TMP_BASIC);
        return -1;
    }

    ok = 1;
    /* Read two short lines: both stay inside the embedded slab pool */
    for (i = 1; i <= 2; i++) {
        nread = dg_getline_to_sbuf(sb, fp);
        if (nread < 0 || !sb->is_pooled) {
            ok = 0;
        }
        printf("  [line %lu] len=%4ld cap=%4lu is_pooled=%u -> ",
               (unsigned long)i, (long)nread,
               (unsigned long)sb->capacity, (unsigned int)sb->is_pooled);
        dgl_print_preview(sb->data, sb->len, 52);
        putchar('\n');
    }

    /* Read 2048-byte line: transparently promotes from slab pool to heap */
    nread = dg_getline_to_sbuf(sb, fp);
    if (nread != 2049 || sb->is_pooled != 0) {
        ok = 0;
    }
    printf("  [line 3] len=%4ld cap=%4lu is_pooled=%u (auto-promoted to heap!) -> ",
           (long)nread, (unsigned long)sb->capacity, (unsigned int)sb->is_pooled);
    dgl_print_preview(sb->data, sb->len, 32);
    putchar('\n');

    /* Custom delimiter into sbuf */
    printf("  dg_getdelim_to_sbuf('|'):");
    for (i = 1; i <= 3; i++) {
        int delim;
        delim = (i < 3) ? '|' : '\n';
        nread = dg_getdelim_to_sbuf(sb, delim, fp);
        if (nread < 0) {
            ok = 0;
            break;
        }
        printf(" [%lu]=", (unsigned long)i);
        dgl_print_preview(sb->data, sb->len, 16);
    }
    putchar('\n');

    sbuf_kill(sb);
    fclose(fp);
    (void)remove(DGL_TMP_BASIC);

    printf("Pooled sbuf verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 4: Unicode dg_getline_w() & dg_getdelim_w()
 * ========================================================================= */
static int dgl_part4_wide(void)
{
    FILE *fp;
    wchar_t *wline;
    size_t wcap;
    ssize_t wlen;
    unsigned long line_no;
    int ok;

    printf("\n=== Part 4: Unicode dg_getline_w() & dg_getdelim_w() (sizeof(wchar_t)=%lu) ===\n",
           (unsigned long)sizeof(wchar_t));

    fp = fopen(DGL_TMP_UTF8, "wb+");
    if (fp == NULL) {
        printf("ERROR: cannot create UTF-8 temp file\n");
        return -1;
    }
    /* Line 1: Pure ASCII */
    fputs("Hello libdglib!\n", fp);
    /* Line 2: Accented Latin-1 ("Cafe naive") */
    fputs("Caf\xC3\xA9 na\xC3\xAFve\n", fp);
    /* Line 3: Thai ("Sawasdee" - 6 code points U+0E2A..U+0E35) */
    fputs("\xE0\xB8\xAA\xE0\xB8\xA7\xE0\xB8\xB1\xE0\xB8\xAA\xE0\xB8\x94\xE0\xB8\xB5\n", fp);
    /* Line 4: 4-byte supplementary emoji U+1F600 ("Hi <emoji>!") */
    fputs("Hi \xF0\x9F\x98\x80!\n", fp);
    /* Line 5: Malformed UTF-8 byte directly before '\n' -> U+FFFD + '\n' preserved */
    fputs("Bad:\xFF\n", fp);
    /* Line 6: Semicolon-delimited records for dg_getdelim_w */
    fputs("one;two;three", fp);
    rewind(fp);

    wline = NULL;
    wcap = 0;
    ok = 1;

    for (line_no = 1; line_no <= 5UL; line_no++) {
        wlen = dg_getline_w(&wline, &wcap, fp);
        if (wlen < 0) {
            ok = 0;
            break;
        }
        printf("  [wline %lu] units=%2ld -> ", line_no, (long)wlen);
        dgl_print_wcodes(wline, (size_t)wlen, 10);
        putchar('\n');

        if (line_no == 3UL) {
            /* 6 Thai code points + '\n' = 7 units, first char U+0E2A */
            if (wlen != 7 || (unsigned long)wline[0] != 0x0E2AUL) {
                ok = 0;
            }
        } else if (line_no == 4UL) {
            if (sizeof(wchar_t) == 2) {
                /* "Hi " (3) + surrogate pair (2: D83D DE00) + "!\n" (2) = 7 */
                if (wlen != 7 ||
                    (unsigned long)wline[3] != 0xD83DUL ||
                    (unsigned long)wline[4] != 0xDE00UL) {
                    ok = 0;
                }
            } else {
                /* "Hi " (3) + U+1F600 (1) + "!\n" (2) = 6 */
                unsigned long cp3;
                cp3 = (unsigned long)wline[3];
                if (wlen != 6 || cp3 != 0x1F600UL) {
                    ok = 0;
                }
            }
        } else if (line_no == 5UL) {
            /* "Bad:" (4) + U+FFFD (1) + '\n' (1) = 6 */
            if (wlen != 6 ||
                (unsigned long)wline[4] != 0xFFFDUL ||
                wline[5] != (wchar_t)'\n') {
                ok = 0;
            }
        }
    }

    /* Line 6: read 3 semicolon-delimited records via dg_getdelim_w */
    line_no = 0;
    printf("  dg_getdelim_w(';'):");
    while ((wlen = dg_getdelim_w(&wline, &wcap, (wchar_t)';', fp)) >= 0) {
        line_no++;
        printf(" [rec %lu: %ld units]", line_no, (long)wlen);
    }
    putchar('\n');
    if (line_no != 3UL) {
        ok = 0;
    }

    dg_getline_free(wline);
    fclose(fp);
    (void)remove(DGL_TMP_UTF8);

    printf("Unicode decoding & recovery verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 5: Throughput Benchmark (20,000 lines across all 3 readers)
 * ========================================================================= */
static int dgl_part5_benchmark(void)
{
    FILE *fp;
    unsigned long i;
    size_t file_bytes;
    char *line;
    size_t cap;
    sbuf *sb;
    wchar_t *wline;
    size_t wcap;
    ssize_t nread;
    unsigned long lines_narrow;
    unsigned long lines_sbuf;
    unsigned long lines_wide;
    dg_dt_u64 t0;
    double ms_narrow;
    double ms_sbuf;
    double ms_wide;
    double mb;

    printf("\n=== Part 5: Throughput Benchmark (%lu lines) ===\n", DGL_BENCH_LINES);

    fp = fopen(DGL_TMP_BENCH, "wb+");
    if (fp == NULL) {
        printf("ERROR: cannot create benchmark temp file\n");
        return -1;
    }

    file_bytes = 0;
    for (i = 0; i < DGL_BENCH_LINES; i++) {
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
    mb = (double)file_bytes / (1024.0 * 1024.0);

    /* Pass 1: dg_getline() */
    rewind(fp);
    line = NULL;
    cap = 0;
    lines_narrow = 0;
    t0 = dg_dt_tick_us64();
    while ((nread = dg_getline(&line, &cap, fp)) >= 0) {
        lines_narrow++;
    }
    ms_narrow = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    dg_getline_free(line);

    /* Pass 2: dg_getline_to_sbuf() */
    rewind(fp);
    sb = sbuf_init(0);
    if (sb == NULL) {
        fclose(fp);
        (void)remove(DGL_TMP_BENCH);
        return -1;
    }
    lines_sbuf = 0;
    t0 = dg_dt_tick_us64();
    while ((nread = dg_getline_to_sbuf(sb, fp)) >= 0) {
        lines_sbuf++;
    }
    ms_sbuf = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    sbuf_kill(sb);

    /* Pass 3: dg_getline_w() */
    rewind(fp);
    wline = NULL;
    wcap = 0;
    lines_wide = 0;
    t0 = dg_dt_tick_us64();
    while ((nread = dg_getline_w(&wline, &wcap, fp)) >= 0) {
        lines_wide++;
    }
    ms_wide = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    dg_getline_free(wline);

    fclose(fp);
    (void)remove(DGL_TMP_BENCH);

    printf("Dataset: %lu lines (%.2f MB)\n", DGL_BENCH_LINES, mb);
    printf("  1. dg_getline()         : %7.3f ms | %9.0f lines/s | %6.2f MB/s (read=%lu)\n",
           ms_narrow,
           (ms_narrow > 0.0) ? ((double)lines_narrow * 1000.0 / ms_narrow) : 0.0,
           (ms_narrow > 0.0) ? (mb * 1000.0 / ms_narrow) : 0.0,
           lines_narrow);
    printf("  2. dg_getline_to_sbuf() : %7.3f ms | %9.0f lines/s | %6.2f MB/s (read=%lu)\n",
           ms_sbuf,
           (ms_sbuf > 0.0) ? ((double)lines_sbuf * 1000.0 / ms_sbuf) : 0.0,
           (ms_sbuf > 0.0) ? (mb * 1000.0 / ms_sbuf) : 0.0,
           lines_sbuf);
    printf("  3. dg_getline_w()       : %7.3f ms | %9.0f lines/s | %6.2f MB/s (read=%lu)\n",
           ms_wide,
           (ms_wide > 0.0) ? ((double)lines_wide * 1000.0 / ms_wide) : 0.0,
           (ms_wide > 0.0) ? (mb * 1000.0 / ms_wide) : 0.0,
           lines_wide);

    if (lines_narrow != DGL_BENCH_LINES ||
        lines_sbuf != DGL_BENCH_LINES ||
        lines_wide != DGL_BENCH_LINES) {
        printf("ERROR: benchmark line count mismatch!\n");
        return -1;
    }

    return 0;
}

int dggetline_test(int argc, char *argv[])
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
    if (dgl_part1_narrow(cli_path) != 0) {
        rc = -1;
    }
    if (rc == 0 && dgl_part2_size_probe() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgl_part3_sbuf() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgl_part4_wide() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgl_part5_benchmark() != 0) {
        rc = -1;
    }

    sbuf_pool_shutdown();

    printf("\n[Benchmark] dggetline_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dggetline_test(argc, argv);
}
#endif
