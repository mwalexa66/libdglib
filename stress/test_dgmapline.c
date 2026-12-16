/*
 * Strict ANSI C89 unit, real OS mmap/Win32-mapping, Unicode, pooled-sbuf,
 * Valgrind stress, and multi-MB throughput benchmark for dgmapline.h / dgmapline.c.
 *
 * Links directly with your real sbuf.c on Linux/macOS/Windows with no edits.
 */
#include "libdglib.h"
#include "sbuf.h"
#include "dgmapline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_pass++; \
    } else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

static int write_disk_file(const char *path, const void *data, size_t len)
{
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        return -1;
    }
    if (len > 0 && fwrite(data, 1, len, fp) != len) {
        fclose(fp);
        return -1;
    }
    return (fclose(fp) == 0) ? 0 : -1;
}

static void test_empty_and_missing_files(void)
{
    const char *empty_path = "dgmapline_test_empty.tmp";
    dg_mapfile *mf;
    char *line = NULL;
    wchar_t *wline = NULL;
    size_t cap = 0;
    size_t wcap = 0;
    sbuf *sb;

    CHECK(dg_mapfile_open(NULL) == NULL, "open NULL path");
    CHECK(dg_mapfile_open("dgmapline_definitely_missing_9999.tmp") == NULL, "open missing path");
    CHECK(dg_mapfile_open_w(NULL) == NULL, "open_w NULL path");

    CHECK(write_disk_file(empty_path, "", 0) == 0, "create 0-byte disk file");
    mf = dg_mapfile_open(empty_path);
    CHECK(mf != NULL && dg_mapfile_size(mf) == 0 && dg_mapfile_eof(mf) == 1,
          "0-byte file maps cleanly");
    if (mf != NULL) {
        sb = sbuf_init(0);
        CHECK(dg_mapline(&line, &cap, mf) == -1 && line == NULL, "0-byte dg_mapline -> -1");
        CHECK(dg_mapline_to_sbuf(sb, mf) == -1 && sb->len == 0, "0-byte dg_mapline_to_sbuf -> -1");
        CHECK(dg_mapline_w(&wline, &wcap, mf) == -1 && wline == NULL, "0-byte dg_mapline_w -> -1");
        sbuf_kill(sb);
        dg_mapfile_close(mf);
    }
    (void)remove(empty_path);
}

static void test_disk_narrow_sbuf_and_wide_path(void)
{
    const char *path = "dgmapline_test_data.tmp";
    const wchar_t *wpath = L"dgmapline_test_data.tmp";
    const char raw[] = "line one\n\nab\0cd\nfinal no newline";
    dg_mapfile *mf;
    char *line = NULL;
    size_t cap = 0;
    size_t slen = 0;
    const char *slice;
    sbuf *sb;
    ssize_t n;

    CHECK(write_disk_file(path, raw, sizeof(raw) - 1) == 0, "write narrow test file");

    /* Open via narrow path */
    mf = dg_mapfile_open(path);
    CHECK(mf != NULL && dg_mapfile_size(mf) == sizeof(raw) - 1, "dg_mapfile_open size exact");
    if (mf != NULL) {
        /* 1. dg_mapline */
        n = dg_mapline(&line, &cap, mf);
        CHECK(n == 9 && strcmp(line, "line one\n") == 0, "dg_mapline 1");
        n = dg_mapline(&line, &cap, mf);
        CHECK(n == 1 && strcmp(line, "\n") == 0, "dg_mapline 2 empty");
        n = dg_mapline(&line, &cap, mf);
        CHECK(n == 6 && memcmp(line, "ab\0cd\n", 6) == 0 && line[6] == '\0',
              "dg_mapline 3 embedded NUL");
        n = dg_mapline(&line, &cap, mf);
        CHECK(n == 16 && strcmp(line, "final no newline") == 0, "dg_mapline 4 no NL");
        CHECK(dg_mapfile_eof(mf) == 1 && dg_mapline(&line, &cap, mf) == -1, "dg_mapline EOF");

        /* 2. Rewind + zero-copy dg_mapfile_next_slice */
        dg_mapfile_rewind(mf);
        CHECK(dg_mapfile_tell(mf) == 0 && dg_mapfile_eof(mf) == 0, "rewind resets tell/eof");
        slice = dg_mapfile_next_slice(mf, &slen);
        CHECK(slice != NULL && slen == 9 && memcmp(slice, "line one\n", 9) == 0, "next_slice 1");
        dg_mapfile_close(mf);
    }
    dg_mapline_free(line);

    /* Open via wide path (CreateFileW on Win32 / UTF-8 open on POSIX) + dg_mapline_to_sbuf */
    mf = dg_mapfile_open_w(wpath);
    CHECK(mf != NULL, "dg_mapfile_open_w succeeds");
    if (mf != NULL) {
        sb = sbuf_init(0);
        n = dg_mapline_to_sbuf(sb, mf);
        CHECK(n == 9 && sb->len == 9 && sbuf_is_pooled(sb) == 1 &&
              strcmp(sb->data, "line one\n") == 0, "sbuf line 1 pooled");
        n = dg_mapline_to_sbuf(sb, mf);
        CHECK(n == 1 && strcmp(sb->data, "\n") == 0, "sbuf line 2");
        n = dg_mapline_to_sbuf(sb, mf);
        CHECK(n == 6 && sb->len == 6 && memcmp(sb->data, "ab\0cd\n", 6) == 0,
              "sbuf line 3 embedded NUL");
        n = dg_mapline_to_sbuf(sb, mf);
        CHECK(n == 16 && strcmp(sb->data, "final no newline") == 0, "sbuf line 4");
        CHECK(dg_mapline_to_sbuf(sb, mf) == -1 && sb->len == 0, "sbuf EOF");
        sbuf_kill(sb);
        dg_mapfile_close(mf);
    }

    (void)remove(path);
}

static void test_sbuf_slab_boundary_and_large_line(void)
{
    char *buf;
    dg_mapfile *mf;
    sbuf *sb;
    ssize_t n;
    size_t i;

    /* Line 1: exact 255 bytes (stays pooled); Line 2: 2048 bytes (promotes to heap) */
    buf = (char *)malloc(255 + 2048);
    CHECK(buf != NULL, "alloc boundary buffer");
    if (buf == NULL) {
        return;
    }

    memset(buf, 'P', 254);
    buf[254] = '\n';
    for (i = 0; i < 2047; i++) {
        buf[255 + i] = (char)('a' + (i % 26));
    }
    buf[255 + 2047] = '\n';

    mf = dg_mapfile_from_mem(buf, 255 + 2048);
    CHECK(mf != NULL, "dg_mapfile_from_mem");
    if (mf != NULL) {
        sb = sbuf_init(0);
        n = dg_mapline_to_sbuf(sb, mf);
        CHECK(n == 255 && sb->len == 255 && sbuf_is_pooled(sb) == 1 &&
              memcmp(sb->data, buf, 255) == 0 && sb->data[255] == '\0',
              "255-byte mapped line stays in 256-byte slab pool");

        n = dg_mapline_to_sbuf(sb, mf);
        CHECK(n == 2048 && sb->len == 2048 && sbuf_is_pooled(sb) == 0 &&
              memcmp(sb->data, buf + 255, 2048) == 0 && sb->data[2048] == '\0',
              "2048-byte mapped line promotes transparently to heap");

        CHECK(dg_mapline_to_sbuf(sb, mf) == -1, "from_mem EOF");
        sbuf_kill(sb);
        dg_mapfile_close(mf);
    }
    free(buf);
}

static void test_unicode_mapline_w(void)
{
    const unsigned char utf8_data[] = {
        'H', 'i', ' ',
        0xC3U, 0xA9U,                   /* U+00E9 */
        ' ',
        0xE2U, 0x82U, 0xACU,            /* U+20AC */
        ' ',
        0xF0U, 0x9FU, 0x98U, 0x80U,     /* U+1F600 */
        '\n',
        'A', 0xC3U, '\n',               /* truncated 2-byte before NL */
        'B', 0xE2U, 0x82U, '\n',        /* truncated 3-byte before NL */
        'C', 0xC0U, 0xAFU, '\n',        /* overlong UTF-8 (2 replacement chars) */
        'E', 'N', 'D'                   /* no trailing NL */
    };
    dg_mapfile *mf;
    wchar_t *wline = NULL;
    size_t wcap = 0;
    ssize_t n;

    mf = dg_mapfile_from_mem(utf8_data, sizeof(utf8_data));
    CHECK(mf != NULL, "from_mem UTF-8");
    if (mf != NULL) {
        n = dg_mapline_w(&wline, &wcap, mf);
        if (sizeof(wchar_t) == 2) {
            CHECK(n == 10 && wline[3] == (wchar_t)0x00E9 && wline[5] == (wchar_t)0x20AC &&
                  wline[7] == (wchar_t)0xD83D && wline[8] == (wchar_t)0xDE00 &&
                  wline[9] == (wchar_t)'\n' && wline[10] == (wchar_t)0,
                  "dg_mapline_w UTF-16 BMP + surrogate pair");
        } else {
            CHECK(n == 9 && wline[3] == (wchar_t)0x00E9 && wline[5] == (wchar_t)0x20AC &&
                  wline[7] == (wchar_t)0x1F600UL && wline[8] == (wchar_t)'\n' &&
                  wline[9] == (wchar_t)0,
                  "dg_mapline_w UTF-32 BMP + supplementary");
        }

        n = dg_mapline_w(&wline, &wcap, mf);
        CHECK(n == 3 && wline[0] == (wchar_t)'A' && wline[1] == (wchar_t)0xFFFD &&
              wline[2] == (wchar_t)'\n',
              "dg_mapline_w malformed 0xC3 preserves NL");

        n = dg_mapline_w(&wline, &wcap, mf);
        CHECK(n == 3 && wline[0] == (wchar_t)'B' && wline[1] == (wchar_t)0xFFFD &&
              wline[2] == (wchar_t)'\n',
              "dg_mapline_w malformed 0xE2 0x82 preserves NL");

        n = dg_mapline_w(&wline, &wcap, mf);
        CHECK(n == 4 && wline[0] == (wchar_t)'C' && wline[1] == (wchar_t)0xFFFD &&
              wline[2] == (wchar_t)0xFFFD && wline[3] == (wchar_t)'\n',
              "dg_mapline_w overlong rejected safely");

        n = dg_mapline_w(&wline, &wcap, mf);
        CHECK(n == 3 && wline[0] == (wchar_t)'E' && wline[2] == (wchar_t)'D' &&
              wline[3] == (wchar_t)0,
              "dg_mapline_w final line without NL");

        CHECK(dg_mapline_w(&wline, &wcap, mf) == -1, "dg_mapline_w EOF");
        dg_mapfile_close(mf);
    }
    dg_mapline_free(wline);
}

static void test_benchmark(void)
{
    const char *path = "dgmapline_bench.tmp";
    const int nlines = 100000;
    const char *sample = "This is a typical log line with 64 chars of realistic payload!!\n";
    FILE *fp;
    dg_mapfile *mf;
    int i;
    int count;
    clock_t t0, t1;
    double ms_slice, ms_sbuf, ms_char, ms_wide;
    size_t slen = 0;
    char *line = NULL;
    size_t cap = 0;
    wchar_t *wline = NULL;
    size_t wcap = 0;
    sbuf *sb;

    fp = fopen(path, "wb");
    CHECK(fp != NULL, "create benchmark disk file");
    if (fp == NULL) {
        return;
    }
    for (i = 0; i < nlines; i++) {
        fputs(sample, fp);
    }
    fclose(fp);

    mf = dg_mapfile_open(path);
    CHECK(mf != NULL && dg_mapfile_size(mf) == (size_t)nlines * 64, "map 6.4MB benchmark file");
    if (mf != NULL) {
        /* 1. Zero-copy slice */
        count = 0;
        t0 = clock();
        while (dg_mapfile_next_slice(mf, &slen) != NULL) {
            count++;
        }
        t1 = clock();
        ms_slice = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
        CHECK(count == nlines, "slice read 100000 lines");

        /* 2. Pooled sbuf */
        dg_mapfile_rewind(mf);
        sb = sbuf_init(0);
        count = 0;
        t0 = clock();
        while (dg_mapline_to_sbuf(sb, mf) != -1) {
            count++;
        }
        t1 = clock();
        ms_sbuf = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
        CHECK(count == nlines && sbuf_is_pooled(sb) == 1, "sbuf read 100000 lines staying pooled");
        sbuf_kill(sb);

        /* 3. dg_mapline */
        dg_mapfile_rewind(mf);
        count = 0;
        t0 = clock();
        while (dg_mapline(&line, &cap, mf) != -1) {
            count++;
        }
        t1 = clock();
        ms_char = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
        CHECK(count == nlines, "dg_mapline read 100000 lines");
        dg_mapline_free(line);

        /* 4. dg_mapline_w */
        dg_mapfile_rewind(mf);
        count = 0;
        t0 = clock();
        while (dg_mapline_w(&wline, &wcap, mf) != -1) {
            count++;
        }
        t1 = clock();
        ms_wide = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
        CHECK(count == nlines, "dg_mapline_w read 100000 lines");
        dg_mapline_free(wline);

        printf("Benchmark (%d lines, 6.4 MB mmap): slice=%.1f ms, sbuf=%.1f ms, mapline=%.1f ms, wide=%.1f ms\n",
               nlines, ms_slice, ms_sbuf, ms_char, ms_wide);

        dg_mapfile_close(mf);
    }

    (void)remove(path);
}

static void test_size_probe_mode(void)
{
    /* Line 1: "Hello € 😀\n" (UTF-8: 15 bytes -> 10 wchar_t on Win32 UTF-16, 9 on Unix UTF-32)
     * Line 2: "X" (1 byte -> 1 wchar_t)
     */
    const unsigned char raw[] = {
        'H', 'e', 'l', 'l', 'o', ' ',
        0xE2U, 0x82U, 0xACU,            /* U+20AC */
        ' ',
        0xF0U, 0x9FU, 0x98U, 0x80U,     /* U+1F600 */
        '\n',
        'X'
    };
    dg_mapfile *mf;
    size_t need = 0;
    char *buf;
    char stack_buf[32];
    char *sp;
    wchar_t *wbuf;
    wchar_t wstack[16];
    wchar_t *wp;
    ssize_t got;
    size_t expected_w_units = (sizeof(wchar_t) == 2) ? 11 : 10;

    mf = dg_mapfile_from_mem(raw, sizeof(raw));
    CHECK(mf != NULL, "probe from_mem");
    if (mf == NULL) {
        return;
    }

    /* 1. Narrow probe with lineptr == NULL */
    got = dg_mapline(NULL, &need, mf);
    CHECK(got == -1 && need == 16 && dg_mapfile_tell(mf) == 0,
          "dg_mapline(NULL, &need) returns -1, need=16, cursor unchanged");
    buf = (char *)malloc(need);
    got = dg_mapline(&buf, &need, mf);
    CHECK(got == 15 && need == 16 && memcmp(buf, raw, 15) == 0 && buf[15] == '\0',
          "dg_mapline second call fills exact-sized buf without realloc");
    free(buf);

    /* 2. Narrow probe with non-NULL *lineptr and *n == 0 into stack buffer! */
    sp = stack_buf;
    need = 0;
    got = dg_mapline(&sp, &need, mf);
    CHECK(got == -1 && need == 2 && dg_mapfile_tell(mf) == 15,
          "dg_mapline(&sp, &zero) probes next line need=2 without advancing");
    got = dg_mapline(&sp, &need, mf);
    CHECK(got == 1 && sp == stack_buf && strcmp(stack_buf, "X") == 0,
          "dg_mapline reads directly into stack buffer (zero malloc)");

    /* 3. Narrow probe at EOF sets *n = 0 */
    need = 99;
    got = dg_mapline(NULL, &need, mf);
    CHECK(got == -1 && need == 0, "dg_mapline probe at EOF sets need=0");

    /* 4. Wide probe with lineptr == NULL (exact surrogate-aware unit count!) */
    dg_mapfile_rewind(mf);
    need = 0;
    got = dg_mapline_w(NULL, &need, mf);
    CHECK(got == -1 && need == expected_w_units + 1 && dg_mapfile_tell(mf) == 0,
          "dg_mapline_w(NULL, &need) computes exact wchar_t units + NUL");
    wbuf = (wchar_t *)malloc(need * sizeof(wchar_t));
    got = dg_mapline_w(&wbuf, &need, mf);
    CHECK(got == (ssize_t)expected_w_units && wbuf[expected_w_units] == (wchar_t)0 &&
          wbuf[6] == (wchar_t)0x20AC,
          "dg_mapline_w second call fills exact-sized wbuf without realloc");
    free(wbuf);

    /* 5. Wide probe with non-NULL *lineptr and *n == 0 into stack buffer */
    wp = wstack;
    need = 0;
    got = dg_mapline_w(&wp, &need, mf);
    CHECK(got == -1 && need == 2, "dg_mapline_w(&wp, &zero) probes need=2");
    got = dg_mapline_w(&wp, &need, mf);
    CHECK(got == 1 && wp == wstack && wstack[0] == (wchar_t)'X' && wstack[1] == (wchar_t)0,
          "dg_mapline_w reads directly into stack buffer");

    /* 6. Wide probe at EOF sets *n = 0 */
    need = 77;
    got = dg_mapline_w(NULL, &need, mf);
    CHECK(got == -1 && need == 0, "dg_mapline_w probe at EOF sets need=0");

    dg_mapfile_close(mf);
}

int main(void)
{
    test_empty_and_missing_files();
    test_disk_narrow_sbuf_and_wide_path();
    test_sbuf_slab_boundary_and_large_line();
    test_unicode_mapline_w();
    test_size_probe_mode();
    test_benchmark();

    sbuf_pool_shutdown();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
