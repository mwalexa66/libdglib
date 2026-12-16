/*
 * Strict ANSI C89 unit, boundary, leak-tracker, and benchmark test suite
 * for dgstr.h / dgstr.c (both narrow and wide APIs + drop-in compat macros).
 */
#include "libdglib.h"
#include "dgstr.h"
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

static void test_len_end_and_wide_core(void)
{
    const char *s = "hello";
    const wchar_t *ws = L"hello";
    char non_nt[4] = { 'A', 'B', 'C', 'D' };
    wchar_t wnon_nt[4] = { (wchar_t)'A', (wchar_t)'B', (wchar_t)'C', (wchar_t)'D' };

    CHECK(strend(s) == s + 5 && *strend(s) == '\0', "strend");
    CHECK(strend("")[0] == '\0', "strend empty");
    CHECK(strend(NULL) == NULL, "strend NULL");

    CHECK(strend_w(ws) == ws + 5 && *strend_w(ws) == (wchar_t)0, "strend_w");
    CHECK(strend_w(NULL) == NULL, "strend_w NULL");

    CHECK(strnlen(s, 100) == 5 && strnlen(s, 3) == 3, "strnlen");
    CHECK(strnlen(non_nt, 4) == 4 && strnlen(NULL, 10) == 0, "strnlen non-NT & NULL");
    CHECK(wcsnlen(ws, 100) == 5 && wcsnlen(wnon_nt, 4) == 4 && wcsnlen(NULL, 5) == 0, "wcsnlen");

    CHECK(wcslen(ws) == 5 && wcslen(NULL) == 0, "wcslen");
    CHECK(wcscmp(L"abc", L"abc") == 0 && wcscmp(L"abc", L"abd") < 0 && wcscmp(L"abd", L"abc") > 0, "wcscmp");
    CHECK(wcsncmp(L"abcdef", L"abcxyz", 3) == 0 && wcsncmp(L"abcdef", L"abcxyz", 4) < 0, "wcsncmp");
    CHECK(wcschr(ws, (wchar_t)'l') == ws + 2 && wcsrchr(ws, (wchar_t)'l') == ws + 3, "wcschr/wcsrchr");
    CHECK(wcsstr(L"foo bar baz", L"bar") != NULL && wcsstr(L"foo", L"xyz") == NULL, "wcsstr");

    CHECK(strchrnul(s, 'e') == s + 1 && strchrnul(s, 'z') == s + 5, "strchrnul");
    CHECK(wcschrnul(ws, (wchar_t)'e') == ws + 1 && wcschrnul(ws, (wchar_t)'z') == ws + 5, "wcschrnul");
}

static void test_safe_copy_cat_and_dup(void)
{
    char buf[8];
    char small[4];
    char unterminated[4] = { 'X', 'Y', 'Z', 'W' };
    wchar_t wbuf[8];
    wchar_t wsmall[4];
    char *p;
    wchar_t *wp;
    unsigned char bin[5] = { 0x01, 0x00, 0x02, 0xFF, 0x03 };
    unsigned char *bdup;

    /* stpcpy / stpncpy */
    p = stpcpy(buf, "hi");
    CHECK(p == buf + 2 && strcmp(buf, "hi") == 0, "stpcpy");
    p = stpncpy(buf, "ab", 5);
    CHECK(p == buf + 2 && buf[2] == '\0' && buf[3] == '\0' && buf[4] == '\0', "stpncpy padding");
    wp = wcpcpy(wbuf, L"hi");
    CHECK(wp == wbuf + 2 && wcscmp(wbuf, L"hi") == 0, "wcpcpy");
    wp = wcpncpy(wbuf, L"ab", 5);
    CHECK(wp == wbuf + 2 && wbuf[4] == (wchar_t)0, "wcpncpy padding");

    /* strlcpy / strlcat */
    CHECK(strlcpy(small, "abcdef", sizeof(small)) == 6 && strcmp(small, "abc") == 0, "strlcpy trunc");
    CHECK(strlcpy(NULL, "abcdef", 0) == 6, "strlcpy size 0");
    CHECK(strlcpy(buf, "hi", sizeof(buf)) == 2 && strlcat(buf, " world!", sizeof(buf)) == 9 &&
          strcmp(buf, "hi worl") == 0, "strlcat trunc");
    CHECK(strlcat(unterminated, "AB", sizeof(unterminated)) == 6, "strlcat unterminated safe");

    CHECK(wcslcpy(wsmall, L"abcdef", 4) == 6 && wcscmp(wsmall, L"abc") == 0, "wcslcpy trunc");
    CHECK(wcslcpy(wbuf, L"hi", 8) == 2 && wcslcat(wbuf, L" world!", 8) == 9 &&
          wcscmp(wbuf, L"hi worl") == 0, "wcslcat trunc");

    /* strdup / strndup / memdup / wcsdup / wcsndup */
    p = strdup("hello");
    CHECK(p != NULL && strcmp(p, "hello") == 0, "strdup");
    dg_strfree(p);

    p = strndup("hello world", 5);
    CHECK(p != NULL && strcmp(p, "hello") == 0, "strndup");
    dg_strfree(p);

    CHECK(strdup(NULL) == NULL && strndup(NULL, 5) == NULL, "strdup/strndup NULL");

    wp = wcsdup(L"wide test");
    CHECK(wp != NULL && wcscmp(wp, L"wide test") == 0, "wcsdup");
    dg_strfree(wp);

    wp = wcsndup(L"wide test", 4);
    CHECK(wp != NULL && wcscmp(wp, L"wide") == 0, "wcsndup");
    dg_strfree(wp);

    bdup = (unsigned char *)memdup(bin, sizeof(bin));
    CHECK(bdup != NULL && memcmp(bdup, bin, sizeof(bin)) == 0, "memdup binary with NUL");
    dg_strfree(bdup);
    CHECK(memdup(NULL, 5) == NULL && memdup(bin, 0) == NULL, "memdup NULL/0");
}

static void test_tokenizers(void)
{
    char s1[] = "  alpha, ; beta\tgamma  ";
    char *save1 = NULL;
    char *t;
    char csv[] = "a,,c,";
    char *cur = csv;
    wchar_t ws1[] = L"  one, ; two\tthree  ";
    wchar_t *wsave = NULL;
    wchar_t *wt;
    wchar_t wcsv[] = L"x,,z,";
    wchar_t *wcur = wcsv;
    char single[] = "::foo::bar::";
    char *st;

    /* strtok_r multi-delim (256-bit bitset path) */
    t = strtok_r(s1, " ,;\t", &save1);
    CHECK(t != NULL && strcmp(t, "alpha") == 0, "strtok_r tok1");
    t = strtok_r(NULL, " ,;\t", &save1);
    CHECK(t != NULL && strcmp(t, "beta") == 0, "strtok_r tok2");
    t = strtok_r(NULL, " ,;\t", &save1);
    CHECK(t != NULL && strcmp(t, "gamma") == 0, "strtok_r tok3");
    t = strtok_r(NULL, " ,;\t", &save1);
    CHECK(t == NULL, "strtok_r end");

    /* strtok single-char fast path */
    st = strtok(single, ":");
    CHECK(st != NULL && strcmp(st, "foo") == 0, "strtok 1-char tok1");
    st = strtok(NULL, ":");
    CHECK(st != NULL && strcmp(st, "bar") == 0, "strtok 1-char tok2");
    CHECK(strtok(NULL, ":") == NULL, "strtok 1-char end");

    /* strsep preserves empty CSV fields */
    CHECK(strcmp(strsep(&cur, ","), "a") == 0, "strsep f1");
    CHECK(strcmp(strsep(&cur, ","), "") == 0, "strsep empty f2");
    CHECK(strcmp(strsep(&cur, ","), "c") == 0, "strsep f3");
    CHECK(strcmp(strsep(&cur, ","), "") == 0, "strsep trailing empty f4");
    CHECK(strsep(&cur, ",") == NULL, "strsep end");

    /* Wide wcstok_r and wcssep */
    wt = wcstok_r(ws1, L" ,;\t", &wsave);
    CHECK(wt != NULL && wcscmp(wt, L"one") == 0, "wcstok_r 1");
    wt = wcstok_r(NULL, L" ,;\t", &wsave);
    CHECK(wt != NULL && wcscmp(wt, L"two") == 0, "wcstok_r 2");
    wt = wcstok_r(NULL, L" ,;\t", &wsave);
    CHECK(wt != NULL && wcscmp(wt, L"three") == 0, "wcstok_r 3");
    CHECK(wcstok_r(NULL, L" ,;\t", &wsave) == NULL, "wcstok_r end");

    CHECK(wcscmp(wcssep(&wcur, L","), L"x") == 0, "wcssep 1");
    CHECK(wcscmp(wcssep(&wcur, L","), L"") == 0, "wcssep empty 2");
    CHECK(wcscmp(wcssep(&wcur, L","), L"z") == 0, "wcssep 3");
    CHECK(wcscmp(wcssep(&wcur, L","), L"") == 0, "wcssep trailing 4");
    CHECK(wcssep(&wcur, L",") == NULL, "wcssep end");
}

static void test_case_search_and_transforms(void)
{
    const char *hay = "The quick BROWN fox jumps over the lazy brown DOG";
    const wchar_t *whay = L"The quick BROWN fox jumps over the lazy brown DOG";
    const unsigned char bin_hay[] = { 0x00, 0x11, 0x22, 0x00, 0xAA, 0xBB, 0xCC, 0xDD, 0x22, 0x99 };
    const unsigned char bin_ndl[] = { 0x00, 0xAA, 0xBB, 0xCC, 0xDD };
    char tbuf[32];
    wchar_t wtbuf[32];
    char *hit;
    wchar_t *whit;

    CHECK(strcasecmp("HeLLo", "hello") == 0, "strcasecmp eq");
    CHECK(strcasecmp("abc", "ABD") < 0 && stricmp("ABD", "abc") > 0, "strcasecmp/stricmp cmp");
    CHECK(strncasecmp("AbCdEf", "aBcXYZ", 3) == 0 && strnicmp("AbCd", "aBcZ", 4) < 0, "strncasecmp");
    CHECK(wcscasecmp(L"HeLLo", L"hello") == 0 && wcsncasecmp(L"AbCd", L"aBcZ", 3) == 0, "wcscasecmp/wcsncasecmp");

    /* BMH (>=4) and short (<4) strcasestr */
    hit = strcasestr(hay, "brown fox");
    CHECK(hit != NULL && strncmp(hit, "BROWN fox", 9) == 0, "strcasestr BMH >=4");
    hit = strcasestr(hay, "dog");
    CHECK(hit != NULL && strcmp(hit, "DOG") == 0, "strcasestr short <4");
    CHECK(strcasestr(hay, "missing") == NULL, "strcasestr miss");

    whit = wcscasestr(whay, L"brown fox");
    CHECK(whit != NULL && wcsncmp(whit, L"BROWN fox", 9) == 0, "wcscasestr");

    /* strrstr */
    hit = strrstr("one two one three one", "one");
    CHECK(hit != NULL && strcmp(hit, "one") == 0 && hit == (strrstr("one two one three one", "one")), "strrstr last");
    CHECK(strrstr("abc", "xyz") == NULL, "strrstr miss");
    whit = wcsrstr(L"ab cd ab ef", L"ab");
    CHECK(whit != NULL && wcscmp(whit, L"ab ef") == 0, "wcsrstr");

    /* prefix / suffix */
    CHECK(strstartswith("libdglib.so", "lib") == 1 && strstartswith("libdglib.so", "dg") == 0, "strstartswith");
    CHECK(strendswith("libdglib.so", ".so") == 1 && strendswith("libdglib.so", ".dll") == 0, "strendswith");
    CHECK(wcsstartswith(L"libdglib.dll", L"lib") == 1 && wcsendswith(L"libdglib.dll", L".dll") == 1, "wcs starts/ends");

    /* memmem & memrchr with embedded NULs */
    CHECK(memmem(bin_hay, sizeof(bin_hay), bin_ndl, sizeof(bin_ndl)) == bin_hay + 3, "memmem BMH embedded NUL");
    CHECK(memmem(bin_hay, sizeof(bin_hay), bin_ndl, 2) == bin_hay + 3, "memmem short 2-byte");
    CHECK(memrchr(bin_hay, 0x22, sizeof(bin_hay)) == bin_hay + 8, "memrchr last 0x22");
    CHECK(memrchr(bin_hay, 0x77, sizeof(bin_hay)) == NULL, "memrchr miss");

    /* In-place strlwr / strupr / strrev / strtrim */
    strcpy(tbuf, "  HeLLo 123! \t\n");
    CHECK(strcmp(strtrim(tbuf), "HeLLo 123!") == 0, "strtrim");
    CHECK(strcmp(strlwr(tbuf), "hello 123!") == 0, "strlwr");
    CHECK(strcmp(strupr(tbuf), "HELLO 123!") == 0, "strupr");
    CHECK(strcmp(strrev(tbuf), "!321 OLLEH") == 0, "strrev");
    strcpy(tbuf, "   \t  ");
    CHECK(strcmp(strtrim(tbuf), "") == 0, "strtrim all whitespace");

    wcslcpy(wtbuf, L"  HeLLo 123! \t\n", 32);
    CHECK(wcscmp(wcstrim(wtbuf), L"HeLLo 123!") == 0, "wcstrim");
    CHECK(wcscmp(wcslwr(wtbuf), L"hello 123!") == 0, "wcslwr");
    CHECK(wcscmp(wcsupr(wtbuf), L"HELLO 123!") == 0, "wcsupr");
    CHECK(wcscmp(wcsrev(wtbuf), L"!321 OLLEH") == 0, "wcsrev");
}

static void test_stress_and_benchmark(void)
{
    const size_t sz = 100 * 1024;
    const int iters = 300;
    char *buf;
    int i;
    clock_t t0, t1;
    double ms;
    int ok = 1;

    buf = (char *)malloc(sz + 1);
    if (buf == NULL) {
        return;
    }
    memset(buf, 'a', sz);
    memcpy(buf + sz - 16, "NeEdLe_TaRgEt_99", 16);
    buf[sz] = '\0';

    t0 = clock();
    for (i = 0; i < iters; i++) {
        char *hit = strcasestr(buf, "needle_target_99");
        if (hit != buf + sz - 16) {
            ok = 0;
            break;
        }
    }
    t1 = clock();
    ms = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
    CHECK(ok, "300x 100KB BMH strcasestr");
    printf("Benchmark (%d x 100KB strcasestr BMH): %.1f ms\n", iters, ms);

    /* Exact-sized heap stress on strdup/strndup/wcsdup/wcsndup */
    ok = 1;
    for (i = 0; i < 1000; i++) {
        char *d1 = strdup("stress-item-0123456789");
        char *d2 = strndup(d1, (size_t)(i % 20));
        wchar_t *w1 = wcsdup(L"wide-stress-0123456789");
        wchar_t *w2 = wcsndup(w1, (size_t)(i % 20));
        if (d1 == NULL || d2 == NULL || w1 == NULL || w2 == NULL ||
            strlen(d2) != (size_t)(i % 20) || wcslen(w2) != (size_t)(i % 20)) {
            ok = 0;
        }
        dg_strfree(d1);
        dg_strfree(d2);
        dg_strfree(w1);
        dg_strfree(w2);
        if (!ok) {
            break;
        }
    }
    CHECK(ok, "1000x strdup/strndup/wcsdup/wcsndup heap stress");

    free(buf);
}

int main(void)
{
    test_len_end_and_wide_core();
    test_safe_copy_cat_and_dup();
    test_tokenizers();
    test_case_search_and_transforms();
    test_stress_and_benchmark();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
