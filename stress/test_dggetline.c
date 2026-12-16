/*
 * Strict ANSI C89 unit, Unicode, pooled-sbuf, Valgrind stress, and benchmark
 * test suite for dggetline.h / dggetline.c.
 *
 * Links directly with your real sbuf.c on Linux/Windows without modification.
 */
#include "libdglib.h"
#include "sbuf.h"
#include "dggetline.h"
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

static FILE *make_mem_stream(const void *data, size_t len)
{
    FILE *fp = tmpfile();
    if (fp == NULL) {
        return NULL;
    }
    if (len > 0 && fwrite(data, 1, len, fp) != len) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    return fp;
}

static void test_narrow_getline_and_getdelim(void)
{
    const char raw[] = "first line\n\nab\0cd\nlast without nl";
    FILE *fp;
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    char *big;
    size_t i;

    /* Invalid args */
    CHECK(dg_getline(NULL, &cap, NULL) == -1, "dg_getline NULL args");

    /* Empty file */
    fp = make_mem_stream("", 0);
    CHECK(fp != NULL, "tmpfile empty");
    if (fp != NULL) {
        CHECK(getline(&line, &cap, fp) == -1 && line == NULL, "empty file returns -1 without alloc");
        fclose(fp);
    }

    /* Normal, empty, embedded NUL, and non-NL final line */
    fp = make_mem_stream(raw, sizeof(raw) - 1);
    CHECK(fp != NULL, "tmpfile narrow");
    if (fp != NULL) {
        n = getline(&line, &cap, fp);
        CHECK(n == 11 && line != NULL && strcmp(line, "first line\n") == 0, "line 1");

        n = getline(&line, &cap, fp);
        CHECK(n == 1 && strcmp(line, "\n") == 0, "line 2 empty");

        n = getline(&line, &cap, fp);
        CHECK(n == 6 && memcmp(line, "ab\0cd\n", 6) == 0 && line[6] == '\0',
              "line 3 embedded NUL preserved");

        n = getline(&line, &cap, fp);
        CHECK(n == 15 && strcmp(line, "last without nl") == 0, "line 4 no trailing NL");

        n = getline(&line, &cap, fp);
        CHECK(n == -1 && line[0] == '\0', "EOF returns -1");

        fclose(fp);
    }
    dg_getline_free(line);
    line = NULL;
    cap = 0;

    /* Custom delimiter (',') and tiny pre-allocated buffer (cap=1) */
    fp = make_mem_stream("one,two,,four", 13);
    if (fp != NULL) {
        line = (char *)malloc(1);
        cap = 1;
        n = getdelim(&line, &cap, ',', fp);
        CHECK(n == 4 && strcmp(line, "one,") == 0, "getdelim ',' rec 1 from cap=1");
        n = getdelim(&line, &cap, ',', fp);
        CHECK(n == 4 && strcmp(line, "two,") == 0, "getdelim ',' rec 2");
        n = getdelim(&line, &cap, ',', fp);
        CHECK(n == 1 && strcmp(line, ",") == 0, "getdelim ',' empty rec 3");
        n = getdelim(&line, &cap, ',', fp);
        CHECK(n == 4 && strcmp(line, "four") == 0, "getdelim ',' final rec 4");
        n = getdelim(&line, &cap, ',', fp);
        CHECK(n == -1, "getdelim EOF");
        fclose(fp);
        dg_getline_free(line);
        line = NULL;
        cap = 0;
    }

    /* Multi-KB line crossing several realloc doublings */
    big = (char *)malloc(5001);
    if (big != NULL) {
        for (i = 0; i < 5000; i++) {
            big[i] = (char)('A' + (i % 26));
        }
        big[5000] = '\n';
        fp = make_mem_stream(big, 5001);
        if (fp != NULL) {
            n = dg_getline(&line, &cap, fp);
            CHECK(n == 5001 && memcmp(line, big, 5001) == 0 && line[5001] == '\0',
                  "5001-byte line realloc growth exact");
            fclose(fp);
        }
        dg_getline_free(line);
        free(big);
    }
}

static void test_sbuf_getline(void)
{
    sbuf *sb;
    FILE *fp;
    char *longline;
    char exact255[255];
    size_t i;
    ssize_t n;

    sb = sbuf_init(0);
    CHECK(sb != NULL && sbuf_is_pooled(sb) == 1, "sbuf starts pooled");

    /* Invalid args */
    CHECK(dg_getline_to_sbuf(NULL, NULL) == -1, "dg_getline_to_sbuf NULL args");

    /* Exact 255-byte line (254 chars + '\n') stays in 256-byte slab pool! */
    memset(exact255, 'x', 254);
    exact255[254] = '\n';
    fp = make_mem_stream(exact255, 255);
    if (fp != NULL) {
        n = dg_getline_to_sbuf(sb, fp);
        CHECK(n == 255 && sb->len == 255 && sbuf_is_pooled(sb) == 1 &&
              memcmp(sb->data, exact255, 255) == 0 && sb->data[255] == '\0',
              "255-byte line stays inside 256-byte slab pool");
        CHECK(dg_getline_to_sbuf(sb, fp) == -1 && sb->len == 0, "sbuf EOF clears len");
        fclose(fp);
    }

    /* 1200-byte line transparently promotes slab pool -> heap preserving bytes 0..1199 */
    longline = (char *)malloc(1200);
    if (longline != NULL) {
        for (i = 0; i < 1199; i++) {
            longline[i] = (char)('0' + (i % 10));
        }
        longline[1199] = '\n';
        fp = make_mem_stream(longline, 1200);
        if (fp != NULL) {
            n = dg_getline_to_sbuf(sb, fp);
            CHECK(n == 1200 && sb->len == 1200 && sbuf_is_pooled(sb) == 0 &&
                  memcmp(sb->data, longline, 1200) == 0 && sb->data[1200] == '\0',
                  "1200-byte line promotes pool->heap with exact byte preservation");
            fclose(fp);
        }
        free(longline);
    }

    /* Embedded NUL in sbuf + custom delimiter */
    fp = make_mem_stream("hi\0there|tail", 13);
    if (fp != NULL) {
        n = dg_getdelim_to_sbuf(sb, '|', fp);
        CHECK(n == 9 && sb->len == 9 && memcmp(sb->data, "hi\0there|", 9) == 0,
              "dg_getdelim_to_sbuf preserves embedded NUL");
        n = dg_getdelim_to_sbuf(sb, '|', fp);
        CHECK(n == 4 && sb->len == 4 && strcmp(sb->data, "tail") == 0,
              "dg_getdelim_to_sbuf second record");
        fclose(fp);
    }

    sbuf_kill(sb);
}

static void test_wide_getline(void)
{
    /* Line 1: "Hi é € 😀\n" in UTF-8
     * Line 2: malformed 2-byte lead 0xC3 right before '\n' (must NOT swallow '\n'!)
     * Line 3: malformed 3-byte 0xE2 0x82 right before '\n'
     * Line 4: "OK" without trailing '\n'
     */
    const unsigned char utf8_stream[] = {
        'H', 'i', ' ',
        0xC3U, 0xA9U,                   /* U+00E9 */
        ' ',
        0xE2U, 0x82U, 0xACU,            /* U+20AC */
        ' ',
        0xF0U, 0x9FU, 0x98U, 0x80U,     /* U+1F600 */
        '\n',
        'A', 0xC3U, '\n',               /* truncated 2-byte before NL */
        'B', 0xE2U, 0x82U, '\n',        /* truncated 3-byte before NL */
        'O', 'K'                        /* no trailing NL */
    };
    const unsigned char euro_delim[] = {
        'f', 'o', 'o', 0xE2U, 0x82U, 0xACU, 'b', 'a', 'r'
    };
    FILE *fp;
    wchar_t *wline = NULL;
    size_t wcap = 0;
    ssize_t n;

    CHECK(dg_getline_w(NULL, &wcap, NULL) == -1, "dg_getline_w NULL args");

    fp = make_mem_stream(utf8_stream, sizeof(utf8_stream));
    CHECK(fp != NULL, "tmpfile wide");
    if (fp != NULL) {
        n = dg_getline_w(&wline, &wcap, fp);
        if (sizeof(wchar_t) == 2) {
            /* Windows UTF-16: "Hi "(3) + é(1) + " "(1) + €(1) + " "(1) + surrogate(2) + '\n'(1) = 10 */
            CHECK(n == 10 && wline[3] == (wchar_t)0x00E9 && wline[5] == (wchar_t)0x20AC &&
                  wline[7] == (wchar_t)0xD83D && wline[8] == (wchar_t)0xDE00 &&
                  wline[9] == (wchar_t)'\n' && wline[10] == (wchar_t)0,
                  "dg_getline_w UTF-16 BMP + surrogate pair");
        } else {
            /* Unix UTF-32: 9 code points */
            CHECK(n == 9 && wline[3] == (wchar_t)0x00E9 && wline[5] == (wchar_t)0x20AC &&
                  wline[7] == (wchar_t)0x1F600UL && wline[8] == (wchar_t)'\n' &&
                  wline[9] == (wchar_t)0,
                  "dg_getline_w UTF-32 BMP + supplementary");
        }

        /* Line 2: 'A', U+FFFD, '\n' */
        n = dg_getline_w(&wline, &wcap, fp);
        CHECK(n == 3 && wline[0] == (wchar_t)'A' && wline[1] == (wchar_t)0xFFFD &&
              wline[2] == (wchar_t)'\n',
              "dg_getline_w malformed 0xC3 before NL does not swallow NL");

        /* Line 3: 'B', U+FFFD, '\n' */
        n = dg_getline_w(&wline, &wcap, fp);
        CHECK(n == 3 && wline[0] == (wchar_t)'B' && wline[1] == (wchar_t)0xFFFD &&
              wline[2] == (wchar_t)'\n',
              "dg_getline_w malformed 0xE2 0x82 before NL does not swallow NL");

        /* Line 4: "OK" */
        n = dg_getline_w(&wline, &wcap, fp);
        CHECK(n == 2 && wline[0] == (wchar_t)'O' && wline[1] == (wchar_t)'K' &&
              wline[2] == (wchar_t)0,
              "dg_getline_w final line without NL");

        n = dg_getline_w(&wline, &wcap, fp);
        CHECK(n == -1, "dg_getline_w EOF");
        fclose(fp);
    }

    /* Unicode delimiter U+20AC (€) */
    fp = make_mem_stream(euro_delim, sizeof(euro_delim));
    if (fp != NULL) {
        n = dg_getdelim_w(&wline, &wcap, (wchar_t)0x20AC, fp);
        CHECK(n == 4 && wline[0] == (wchar_t)'f' && wline[3] == (wchar_t)0x20AC,
              "dg_getdelim_w U+20AC delimiter rec 1");
        n = dg_getdelim_w(&wline, &wcap, (wchar_t)0x20AC, fp);
        CHECK(n == 3 && wline[0] == (wchar_t)'b' && wline[2] == (wchar_t)'r',
              "dg_getdelim_w U+20AC delimiter rec 2");
        fclose(fp);
    }

    dg_getline_free(wline);
}

static void test_stress_and_benchmark(void)
{
    const int nlines = 20000;
    const char *sample = "This is a typical log line with 64 chars of realistic payload!!\n";
    FILE *fp;
    int i;
    int count;
    clock_t t0, t1;
    double ms_gl, ms_sb;
    char *line = NULL;
    size_t cap = 0;
    sbuf *sb;

    fp = tmpfile();
    CHECK(fp != NULL, "benchmark tmpfile");
    if (fp == NULL) {
        return;
    }

    for (i = 0; i < nlines; i++) {
        fputs(sample, fp);
    }

    /* Benchmark 1: dg_getline reusing buffer */
    rewind(fp);
    count = 0;
    t0 = clock();
    while (dg_getline(&line, &cap, fp) != -1) {
        count++;
    }
    t1 = clock();
    ms_gl = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
    CHECK(count == nlines, "dg_getline read all 20000 lines");
    dg_getline_free(line);

    /* Benchmark 2: dg_getline_to_sbuf reusing pooled sbuf */
    rewind(fp);
    sb = sbuf_init(0);
    count = 0;
    t0 = clock();
    while (dg_getline_to_sbuf(sb, fp) != -1) {
        count++;
    }
    t1 = clock();
    ms_sb = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
    CHECK(count == nlines && sbuf_is_pooled(sb) == 1,
          "dg_getline_to_sbuf read all 20000 lines staying slab-pooled");
    sbuf_kill(sb);

    printf("Benchmark (%d lines): dg_getline=%.1f ms, dg_getline_to_sbuf=%.1f ms\n",
           nlines, ms_gl, ms_sb);

    fclose(fp);
}

static void test_size_probe_mode(void)
{
    const unsigned char raw[] = {
        'H', 'e', 'l', 'l', 'o', ' ',
        0xE2U, 0x82U, 0xACU,            /* U+20AC */
        ' ',
        0xF0U, 0x9FU, 0x98U, 0x80U,     /* U+1F600 */
        '\n',
        'Z'
    };
    FILE *fp;
    size_t need = 0;
    char *buf;
    char stack_buf[32];
    char *sp;
    wchar_t *wbuf;
    wchar_t wstack[16];
    wchar_t *wp;
    ssize_t got;
    size_t expected_w_units = (sizeof(wchar_t) == 2) ? 11 : 10;

    fp = make_mem_stream(raw, sizeof(raw));
    CHECK(fp != NULL, "getline probe tmpfile");
    if (fp == NULL) {
        return;
    }

    /* 1. Narrow probe with lineptr == NULL */
    got = dg_getline(NULL, &need, fp);
    CHECK(got == -1 && need == 16, "dg_getline(NULL, &need) returns -1, need=16");
    buf = (char *)malloc(need);
    got = dg_getline(&buf, &need, fp);
    CHECK(got == 15 && memcmp(buf, raw, 15) == 0 && buf[15] == '\0',
          "dg_getline second call fills exact-sized buf");
    free(buf);

    /* 2. Narrow probe with non-NULL *lineptr and *n == 0 into stack buffer */
    sp = stack_buf;
    need = 0;
    got = dg_getline(&sp, &need, fp);
    CHECK(got == -1 && need == 2, "dg_getline(&sp, &zero) probes need=2");
    got = dg_getline(&sp, &need, fp);
    CHECK(got == 1 && sp == stack_buf && strcmp(stack_buf, "Z") == 0,
          "dg_getline reads directly into stack buffer");

    /* 3. Narrow probe at EOF sets *n = 0 */
    need = 55;
    got = dg_getline(NULL, &need, fp);
    CHECK(got == -1 && need == 0, "dg_getline probe at EOF sets need=0");

    /* 4. Wide probe with lineptr == NULL */
    rewind(fp);
    need = 0;
    got = dg_getline_w(NULL, &need, fp);
    CHECK(got == -1 && need == expected_w_units + 1,
          "dg_getline_w(NULL, &need) computes exact wchar_t units + NUL");
    wbuf = (wchar_t *)malloc(need * sizeof(wchar_t));
    got = dg_getline_w(&wbuf, &need, fp);
    CHECK(got == (ssize_t)expected_w_units && wbuf[expected_w_units] == (wchar_t)0 &&
          wbuf[6] == (wchar_t)0x20AC,
          "dg_getline_w second call fills exact-sized wbuf");
    free(wbuf);

    /* 5. Wide probe with non-NULL *lineptr and *n == 0 into stack buffer */
    wp = wstack;
    need = 0;
    got = dg_getline_w(&wp, &need, fp);
    CHECK(got == -1 && need == 2, "dg_getline_w(&wp, &zero) probes need=2");
    got = dg_getline_w(&wp, &need, fp);
    CHECK(got == 1 && wp == wstack && wstack[0] == (wchar_t)'Z' && wstack[1] == (wchar_t)0,
          "dg_getline_w reads directly into stack buffer");

    /* 6. Wide probe at EOF sets *n = 0 */
    need = 44;
    got = dg_getline_w(NULL, &need, fp);
    CHECK(got == -1 && need == 0, "dg_getline_w probe at EOF sets need=0");

    fclose(fp);
}

int main(void)
{
    test_narrow_getline_and_getdelim();
    test_sbuf_getline();
    test_wide_getline();
    test_size_probe_mode();
    test_stress_and_benchmark();

    sbuf_pool_shutdown();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
