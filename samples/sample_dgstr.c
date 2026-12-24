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
 * @file sample_dgstr.c
 * @brief Beginner tutorial & benchmark for the portable ANSI C89 extended
 *        string & memory toolkit (@c dgstr.c, narrow and wide @c wchar_t).
 *
 * Demonstrates:
 *  - Part 1: Overflow-safe bounded copies (@c dg_strlcpy / @c dg_strlcat),
 *            @c dg_stpcpy chaining, endpoints (@c dg_strend / @c dg_strnlen /
 *            @c dg_strchrnul), heap duplication (@c dg_strdup / @c dg_strndup /
 *            @c dg_memdup + DLL-safe @c dg_strfree), and in-place transforms
 *            (@c dg_strtrim / @c dg_strlwr / @c dg_strupr / @c dg_strrev).
 *  - Part 2: Reentrant @c dg_strtok_r vs CSV-safe @c dg_strsep, case-insensitive
 *            comparison & Boyer-Moore-Horspool search (@c dg_strcasecmp /
 *            @c dg_strcasestr / @c dg_strrstr / @c dg_strstartswith /
 *            @c dg_strendswith), and binary search across NULs (@c dg_memmem /
 *            @c dg_memrchr).
 *  - Part 3: Full @c wchar_t (@c _w) counterpart walkthrough.
 *  - Part 4: Throughput benchmarks for BMH search (@c dg_strcasestr /
 *            @c dg_memmem) and O(1) bitset tokenization (@c dg_strtok_r).
 */

#include "libdglib.h"
#include "dgstr.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DGSTR_BENCH_HAYSTACK 65536
#define DGSTR_BENCH_ITERS    500
#define DGSTR_TOK_ITERS      20000

/* --------------------------------------------------------------------------
 * Part 1: Safe Copies, Endpoints, Duplication & In-Place Transforms
 * -------------------------------------------------------------------------- */

static int demo_copy_dup_transform(void)
{
    char small_buf[10];
    char chain_buf[64];
    char *p;
    char *dup;
    char *ndup;
    unsigned char raw_bin[5] = { 0x10, 0x00, 0x20, 0xFF, 0x42 };
    unsigned char *bdup;
    size_t ret;

    printf("=== Part 1: Safe Copies, Duplication & In-Place Transforms ===\n");

    /* Overflow-proof strlcpy & strlcat with truncation detection */
    ret = dg_strlcpy(small_buf, "Hello, Thailand!", sizeof(small_buf));
    printf("dg_strlcpy(cap=10): \"%s\" (src_len=%lu, truncated=%d)\n",
           small_buf, (unsigned long)ret, ret >= sizeof(small_buf));

    dg_strlcpy(small_buf, "lib", sizeof(small_buf));
    ret = dg_strlcat(small_buf, "dglib_2026", sizeof(small_buf));
    printf("dg_strlcat(cap=10): \"%s\" (needed=%lu, truncated=%d)\n",
           small_buf, (unsigned long)ret, ret >= sizeof(small_buf));

    /* O(n) stpcpy chaining without rescanning from start */
    p = dg_stpcpy(chain_buf, "VTBS");
    p = dg_stpcpy(p, " -> ");
    p = dg_stpcpy(p, "VTSP");
    printf("dg_stpcpy chain   : \"%s\" (len via dg_strend=%lu, strnlen(5)=%lu)\n",
           chain_buf,
           (unsigned long)(dg_strend(chain_buf) - chain_buf),
           (unsigned long)dg_strnlen(chain_buf, 5));
    printf("dg_strchrnul('Z') : points to NUL=%d\n",
           (*dg_strchrnul(chain_buf, 'Z') == '\0') ? 1 : 0);

    /* Heap duplication + DLL-safe dg_strfree */
    dup  = dg_strdup("  \t Mixed Case 1989  \r\n");
    ndup = dg_strndup("ABCDEFGHIJ", 4);
    bdup = (unsigned char *)dg_memdup(raw_bin, sizeof(raw_bin));
    if (dup == NULL || ndup == NULL || bdup == NULL) {
        dg_strfree(dup);
        dg_strfree(ndup);
        dg_strfree(bdup);
        return -1;
    }

    printf("dg_strndup(4)     : \"%s\" | dg_memdup match=%s\n",
           ndup, memcmp(bdup, raw_bin, sizeof(raw_bin)) == 0 ? "OK" : "FAIL");

    /* In-place transforms & trims */
    {
        char tbuf[32];
        dg_strlcpy(tbuf, "   Left & Right   ", sizeof(tbuf));
        dg_strtrimleft(tbuf);
        printf("dg_strtrimleft    : \"%s\"\n", tbuf);
        dg_strtrimright(tbuf);
        printf("dg_strtrimright   : \"%s\"\n", tbuf);
    }
    dg_strtrim(dup);
    printf("dg_strtrim        : \"%s\"\n", dup);
    dg_strlwr(dup);
    printf("dg_strlwr         : \"%s\"\n", dup);
    dg_strupr(dup);
    printf("dg_strupr         : \"%s\"\n", dup);
    dg_strrev(dup);
    printf("dg_strrev         : \"%s\"\n", dup);

    /* BASIC-style slicing & insertion (heap-allocated; free with dg_strfree) */
    {
        const char *base = "VTBS-GOMES-VTSP";
        char *s_left  = dg_strleft(base, 4);
        char *s_mid   = dg_strmid(base, 5, 5);
        char *s_right = dg_strright(base, 4);
        char *s_ins   = dg_strinsert(base, 5, "V16-");
        printf("BASIC slices      : left(4)=\"%s\", mid(5,5)=\"%s\", right(4)=\"%s\"\n",
               s_left, s_mid, s_right);
        printf("dg_strinsert(5)   : \"%s\"\n", s_ins);
        dg_strfree(s_left);
        dg_strfree(s_mid);
        dg_strfree(s_right);
        dg_strfree(s_ins);
    }

    /* Zero-allocation in-place BASIC-style slicing, insertion & erasure */
    {
        char ip1[32], ip2[32], ip3[32], ip4[32], ip5[32];
        dg_strlcpy(ip1, "VTBS-GOMES-VTSP", sizeof(ip1));
        dg_strlcpy(ip2, "VTBS-GOMES-VTSP", sizeof(ip2));
        dg_strlcpy(ip3, "VTBS-GOMES-VTSP", sizeof(ip3));
        dg_strlcpy(ip4, "VTBS-VTSP", sizeof(ip4));
        dg_strlcpy(ip5, "VTBS-V16-GOMES-VTSP", sizeof(ip5));

        dg_strleft_ip(ip1, 4);
        dg_strmid_ip(ip2, 5, 5);
        dg_strright_ip(ip3, 4);
        dg_strinsert_ip(ip4, sizeof(ip4), 5, "GOMES-");
        dg_strerase_ip(ip5, 4, 4);
        printf("In-place (_ip)    : left=\"%s\", mid=\"%s\", right=\"%s\", ins=\"%s\", erase=\"%s\"\n",
               ip1, ip2, ip3, ip4, ip5);

        /* Justification (heap + zero-allocation _ip) */
        {
            char *jl = dg_strleft_justify("DG", 6);
            char *jc = dg_strcenter("DG", 6);
            char *jr = dg_strright_justify("DG", 6);
            char jip[16];
            dg_strlcpy(jip, "DG", sizeof(jip));
            dg_strcenter_ip(jip, sizeof(jip), 6);
            printf("Justify (narrow)  : left=\"%s\", center=\"%s\", right=\"%s\", center_ip=\"%s\"\n\n",
                   jl, jc, jr, jip);
            dg_strfree(jl);
            dg_strfree(jc);
            dg_strfree(jr);
        }
    }

    dg_strfree(dup);
    dg_strfree(ndup);
    dg_strfree(bdup);
    return 0;
}

/* --------------------------------------------------------------------------
 * Part 2: Reentrant Tokenizing (strtok_r vs strsep) & BMH / Binary Search
 * -------------------------------------------------------------------------- */

static int demo_tokenize_and_search(void)
{
    char tok_buf[64];
    char csv_buf[64];
    char *saveptr = NULL;
    char *tok;
    char *cursor;
    char *field;
    int idx;
    const char *hay = "Alpha beta GAMMA delta gamma omega";
    const char *hit;
    const unsigned char bin_hay[] = { 0x01, 0x00, 0xAA, 0xBB, 0x00, 0xCC, 0xDD, 0xAA, 0x02 };
    const unsigned char bin_ndl[] = { 0xBB, 0x00, 0xCC, 0xDD };
    const unsigned char *bhit;
    const unsigned char *rhit;

    printf("=== Part 2: Reentrant Tokenizing & BMH / Binary Search ===\n");

    /* dg_strtok_r collapses consecutive delimiters */
    dg_strlcpy(tok_buf, "  VTBS,,V16; ;GOMES\tSRT  ", sizeof(tok_buf));
    printf("dg_strtok_r(\" ,;\\t\"):");
    for (tok = dg_strtok_r(tok_buf, " ,;\t", &saveptr);
         tok != NULL;
         tok = dg_strtok_r(NULL, " ,;\t", &saveptr)) {
        printf(" [%s]", tok);
    }
    printf("\n");

    /* dg_strsep preserves empty CSV fields */
    dg_strlcpy(csv_buf, "field0,,field2,", sizeof(csv_buf));
    cursor = csv_buf;
    idx = 0;
    printf("dg_strsep(\",\")     :");
    while ((field = dg_strsep(&cursor, ",")) != NULL) {
        printf(" [%d:\"%s\"]", idx++, field);
    }
    printf("\n");

    /* Case-insensitive compare, prefix/suffix, BMH strcasestr, strrstr */
    printf("dg_strcasecmp(\"LibDG\", \"libdg\")   = %d\n", dg_strcasecmp("LibDG", "libdg"));
    printf("dg_strncasecmp(\"HTTP/2\", \"http\",4)= %d\n", dg_strncasecmp("HTTP/2", "http", 4));
    printf("startswith(\"Alpha\")=%d, endswith(\"omega\")=%d\n",
           dg_strstartswith(hay, "Alpha"), dg_strendswith(hay, "omega"));

    hit = dg_strcasestr(hay, "gAmMa");
    printf("dg_strcasestr(\"gAmMa\") -> offset %ld (\"%.5s\")\n",
           hit != NULL ? (long)(hit - hay) : -1L, hit != NULL ? hit : "");
    hit = dg_strrstr(hay, "gamma");
    printf("dg_strrstr(\"gamma\")    -> offset %ld (last occurrence)\n",
           hit != NULL ? (long)(hit - hay) : -1L);

    /* Binary memmem (across embedded NULs) and memrchr */
    bhit = (const unsigned char *)dg_memmem(bin_hay, sizeof(bin_hay),
                                            bin_ndl, sizeof(bin_ndl));
    rhit = (const unsigned char *)dg_memrchr(bin_hay, 0xAA, sizeof(bin_hay));
    printf("dg_memmem (with NULs)  -> offset %ld | dg_memrchr(0xAA) -> offset %ld\n\n",
           bhit != NULL ? (long)(bhit - bin_hay) : -1L,
           rhit != NULL ? (long)(rhit - bin_hay) : -1L);

    return 0;
}

/* --------------------------------------------------------------------------
 * Part 3: Wide-Character (wchar_t) Counterparts
 * -------------------------------------------------------------------------- */

static int demo_wide_strings(void)
{
    wchar_t wbuf[64];
    wchar_t wcsv[64];
    wchar_t *wdup;
    wchar_t *wcur;
    wchar_t *wf;
    const wchar_t *whit;
    size_t wfields = 0;

    printf("=== Part 3: Portable Wide-Character (_w) Counterparts ===\n");
    (void)dg_strlcpy_w(wbuf, L"  Hello ", 64);
    (void)dg_strlcat_w(wbuf, L"Wide World!  ", 64);
    wdup = dg_strdup_w(wbuf);
    if (wdup == NULL) {
        return -1;
    }

    dg_strtrim_w(wdup);
    printf("dg_wcslen after trim : %lu (startswith L\"Hello\"=%d, endswith L\"World!\"=%d)\n",
           (unsigned long)dg_wcslen(wdup),
           dg_strstartswith_w(wdup, L"Hello"),
           dg_strendswith_w(wdup, L"World!"));

    whit = dg_strcasestr_w(wdup, L"wIdE");
    printf("dg_strcasestr_w      : found at index %ld | strcasecmp_w=%d\n",
           whit != NULL ? (long)(whit - wdup) : -1L,
           dg_strcasecmp_w(L"ThaiLand", L"thailand"));

    dg_strupr_w(wdup);
    dg_strrev_w(wdup);
    dg_strrev_w(wdup); /* Double reverse restores original */
    printf("dg_strupr_w + 2x rev : equals L\"HELLO WIDE WORLD!\" -> %s\n",
           dg_wcscmp(wdup, L"HELLO WIDE WORLD!") == 0 ? "OK" : "FAIL");
    dg_strfree(wdup);

    /* Wide strsep */
    (void)dg_strlcpy_w(wcsv, L"one,,three,four", 64);
    wcur = wcsv;
    while ((wf = dg_strsep_w(&wcur, L",")) != NULL) {
        (void)wf;
        wfields++;
    }
    printf("dg_strsep_w fields   : %lu (expected 4 including empty field)\n",
           (unsigned long)wfields);

    /* Wide BASIC-style slices, insert & left/right trims */
    {
        wchar_t wt[32];
        wchar_t *wl = dg_strleft_w(L"VTBS-GOMES-VTSP", 4);
        wchar_t *wm = dg_strmid_w(L"VTBS-GOMES-VTSP", 5, 5);
        wchar_t *wr = dg_strright_w(L"VTBS-GOMES-VTSP", 4);
        wchar_t *wi = dg_strinsert_w(L"VTBS-VTSP", 5, L"SRT-");

        (void)dg_strlcpy_w(wt, L"  wide trim  ", 32);
        dg_strtrimleft_w(wt);
        dg_strtrimright_w(wt);
        printf("Wide BASIC & trims   : left=%s, mid=%s, right=%s, insert=%s, trim=%s\n\n",
               dg_wcscmp(wl, L"VTBS") == 0 ? "OK" : "FAIL",
               dg_wcscmp(wm, L"GOMES") == 0 ? "OK" : "FAIL",
               dg_wcscmp(wr, L"VTSP") == 0 ? "OK" : "FAIL",
               dg_wcscmp(wi, L"VTBS-SRT-VTSP") == 0 ? "OK" : "FAIL",
               dg_wcscmp(wt, L"wide trim") == 0 ? "OK" : "FAIL");
        dg_strfree(wl);
        dg_strfree(wm);
        dg_strfree(wr);
        dg_strfree(wi);

        /* Wide in-place (_ip_w) zero-allocation verification */
        {
            wchar_t wip1[32], wip2[32], wip3[32], wip4[32], wip5[32];
            (void)dg_strlcpy_w(wip1, L"VTBS-GOMES-VTSP", 32);
            (void)dg_strlcpy_w(wip2, L"VTBS-GOMES-VTSP", 32);
            (void)dg_strlcpy_w(wip3, L"VTBS-GOMES-VTSP", 32);
            (void)dg_strlcpy_w(wip4, L"VTBS-VTSP", 32);
            (void)dg_strlcpy_w(wip5, L"VTBS-V16-GOMES-VTSP", 32);
            dg_strleft_ip_w(wip1, 4);
            dg_strmid_ip_w(wip2, 5, 5);
            dg_strright_ip_w(wip3, 4);
            dg_strinsert_ip_w(wip4, 32, 5, L"GOMES-");
            dg_strerase_ip_w(wip5, 4, 4);
            printf("Wide in-place (_ip_w): left=%s, mid=%s, right=%s, ins=%s, erase=%s\n",
                   dg_wcscmp(wip1, L"VTBS") == 0 ? "OK" : "FAIL",
                   dg_wcscmp(wip2, L"GOMES") == 0 ? "OK" : "FAIL",
                   dg_wcscmp(wip3, L"VTSP") == 0 ? "OK" : "FAIL",
                   dg_wcscmp(wip4, L"VTBS-GOMES-VTSP") == 0 ? "OK" : "FAIL",
                   dg_wcscmp(wip5, L"VTBS-GOMES-VTSP") == 0 ? "OK" : "FAIL");
            {
                wchar_t *wjl = dg_strleft_justify_w(L"DG", 6);
                wchar_t *wjc = dg_strcenter_w(L"DG", 6);
                wchar_t *wjr = dg_strright_justify_w(L"DG", 6);
                wchar_t wjip[16];
                (void)dg_strlcpy_w(wjip, L"DG", 16);
                dg_strright_justify_ip_w(wjip, 16, 6);
                printf("Wide justify (_w)    : left=%s, center=%s, right=%s, right_ip=%s\n\n",
                       dg_wcscmp(wjl, L"DG    ") == 0 ? "OK" : "FAIL",
                       dg_wcscmp(wjc, L"  DG  ") == 0 ? "OK" : "FAIL",
                       dg_wcscmp(wjr, L"    DG") == 0 ? "OK" : "FAIL",
                       dg_wcscmp(wjip, L"    DG") == 0 ? "OK" : "FAIL");
                dg_strfree_w(wjl);
                dg_strfree_w(wjc);
                dg_strfree_w(wjr);
            }
        }
    }

    return 0;
}

/* --------------------------------------------------------------------------
 * Part 4: BMH Search & O(1) Bitset Tokenizer Benchmarks
 * -------------------------------------------------------------------------- */

static int demo_dgstr_benchmarks(void)
{
    char *hay = NULL;
    const char *needle = "DG_NEEDLE_TARGET_89";
    size_t nlen = strlen(needle);
    size_t hits = 0;
    size_t tok_total = 0;
    int iter;
    dg_dt_u64 t0_ms, t0_us, dt_ms, dt_us;
    double ms;
    double mb;

    printf("=== Part 4: Throughput Benchmarks ===\n");
    hay = (char *)malloc(DGSTR_BENCH_HAYSTACK + 1);
    if (hay == NULL) {
        return -1;
    }
    memset(hay, 'x', DGSTR_BENCH_HAYSTACK);
    /* Place needle near the end so BMH scans almost the entire 64 KB buffer */
    memcpy(hay + DGSTR_BENCH_HAYSTACK - nlen - 16, "dg_needle_target_89", nlen);
    hay[DGSTR_BENCH_HAYSTACK] = '\0';

    /* 1. dg_strcasestr (BMH case-insensitive scan) */
    mb = ((double)DGSTR_BENCH_HAYSTACK * DGSTR_BENCH_ITERS) / (1024.0 * 1024.0);
    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();
    for (iter = 0; iter < DGSTR_BENCH_ITERS; iter++) {
        if (dg_strcasestr(hay, needle) != NULL) {
            hits++;
        }
    }
    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    ms = (double)dt_us / 1000.0;
    printf("  dg_strcasestr (BMH, 32 MB): %8.3f ms (%lu ms tick) | %7.2f MB/s (hits=%lu)\n",
           ms, (unsigned long)dt_ms, ms > 0.0 ? mb / (ms / 1000.0) : 0.0,
           (unsigned long)hits);

    /* 2. dg_memmem (BMH binary scan with embedded NUL bytes) */
    hay[1024] = '\0';
    hay[8192] = '\0';
    hits = 0;
    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();
    for (iter = 0; iter < DGSTR_BENCH_ITERS; iter++) {
        if (dg_memmem(hay, DGSTR_BENCH_HAYSTACK, "dg_needle_target_89", nlen) != NULL) {
            hits++;
        }
    }
    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    ms = (double)dt_us / 1000.0;
    printf("  dg_memmem     (BMH, 32 MB): %8.3f ms (%lu ms tick) | %7.2f MB/s (hits=%lu)\n",
           ms, (unsigned long)dt_ms, ms > 0.0 ? mb / (ms / 1000.0) : 0.0,
           (unsigned long)hits);

    free(hay);

    /* 3. dg_strtok_r multi-delimiter tokenization */
    {
        const char *sample_line = "VTBS,BKK;V16:GOMES\tDCT SRT,V14;ALEP:VTSP";
        char line_copy[64];
        char *sp;
        char *t;

        t0_ms = dg_dt_tick_count64();
        t0_us = dg_dt_tick_us64();
        for (iter = 0; iter < DGSTR_TOK_ITERS; iter++) {
            dg_strlcpy(line_copy, sample_line, sizeof(line_copy));
            sp = NULL;
            for (t = dg_strtok_r(line_copy, ",;:\t ", &sp);
                 t != NULL;
                 t = dg_strtok_r(NULL, ",;:\t ", &sp)) {
                tok_total++;
            }
        }
        dt_ms = dg_dt_tick_count64() - t0_ms;
        dt_us = dg_dt_tick_us64() - t0_us;
        ms = (double)dt_us / 1000.0;
        printf("  dg_strtok_r (%lu tokens) : %8.3f ms (%lu ms tick) | %.2f M tok/sec\n",
               (unsigned long)tok_total, ms, (unsigned long)dt_ms,
               ms > 0.0 ? ((double)tok_total / (ms * 1000.0)) : 0.0);
    }

    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int dgstr_test(int argc, char *argv[])
{
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    (void)argc;
    (void)argv;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (demo_copy_dup_transform() != 0 ||
        demo_tokenize_and_search() != 0 ||
        demo_wide_strings() != 0 ||
        demo_dgstr_benchmarks() != 0) {
        rc = -1;
    }

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] dgstr_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dgstr_test(argc, argv);
}
#endif
