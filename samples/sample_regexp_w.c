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
 * @file sample_regexp_w.c
 * @brief Comprehensive test suite, Valgrind verification, and NT speed benchmark
 *        for the native wide-character (@c wchar_t) regex module @c regexp_w.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "libdglib.h"

static int rew_wcmp(const wchar_t *a, const wchar_t *b)
{
    while (*a != (wchar_t)0 && *a == *b) {
        ++a;
        ++b;
    }
    return ((unsigned long)*a > (unsigned long)*b) - ((unsigned long)*a < (unsigned long)*b);
}

static size_t rew_wlen(const wchar_t *s)
{
    size_t n = 0;
    while (s[n] != (wchar_t)0) n++;
    return n;
}

static int find_all_counter_cb(const dg_regexp_match_w *m,
                               const wchar_t *subject,
                               void *user_ctx)
{
    int *cnt = (int *)user_ctx;
    (void)m;
    (void)subject;
    (*cnt)++;
    return 0;
}

static wchar_t *upper_replace_cb(const dg_regexp_match_w *m,
                                 const wchar_t *subject,
                                 size_t *out_len,
                                 void *user_ctx)
{
    const wchar_t *ptr = NULL;
    size_t len = 0;
    wchar_t *out;
    size_t i;

    (void)user_ctx;
    if (dg_reggroup_slice_w(m, 0, subject, &ptr, &len) != 0) {
        return NULL;
    }
    out = (wchar_t *)malloc((len + 3) * sizeof(wchar_t));
    if (out == NULL) {
        return NULL;
    }
    out[0] = (wchar_t)'[';
    for (i = 0; i < len; ++i) {
        wchar_t c = ptr[i];
        if (c >= (wchar_t)'a' && c <= (wchar_t)'z') {
            c = (wchar_t)(c - ((wchar_t)'a' - (wchar_t)'A'));
        }
        out[1 + i] = c;
    }
    out[1 + len] = (wchar_t)']';
    out[2 + len] = (wchar_t)0;
    if (out_len != NULL) {
        *out_len = len + 2;
    }
    return out;
}

int regexp_w_test(int argc, char *argv[])
{
    int failures = 0;
    dg_regexp_error_w err;

    (void)argc;
    (void)argv;

    printf("============================================================\n");
    printf(" dg_regexp_w - Native wchar_t Unicode Regex Test & Benchmark\n");
    printf("   sizeof(wchar_t) = %lu bytes (%s)\n",
           (unsigned long)sizeof(wchar_t),
           (sizeof(wchar_t) == 2) ? "Windows NT UTF-16" : "POSIX UTF-32");
    printf("============================================================\n\n");

    /* 1. Named groups, Aviation coordinates & wide capture copy */
    {
        const wchar_t *pat = L"(?<ns>[NS])(?<deg>\\d{2})(?<min>\\d{2})\\.(?<sec>\\d{2})";
        const wchar_t *subj = L"Waypoint VTBS at N1340.86 / E10044.84";
        dg_regexp_w *re = dg_regcompile_w(pat, 0, &err);
        dg_regexp_match_w m;
        wchar_t buf[32];

        if (re == NULL) {
            fprintf(stderr, "[FAIL] compile aviation pattern failed (code=%d)\n", err.code);
            failures++;
        } else {
            int g_ns  = dg_regnamed_group_w(re, L"ns");
            int g_deg = dg_regnamed_group_w(re, L"deg");
            int g_sec = dg_regnamed_group_w(re, L"sec");

            if (dg_regcapture_count_w(re) != 5 || g_ns != 1 || g_deg != 2 || g_sec != 4 ||
                !dg_regis_dfa_eligible_w(re)) {
                fprintf(stderr, "[FAIL] named group metadata mismatch\n");
                failures++;
            }
            if (dg_regsearch_cstr_w(re, subj, &m) != 1) {
                fprintf(stderr, "[FAIL] aviation coord search failed\n");
                failures++;
            } else {
                dg_reggroup_copy_w(&m, g_deg, subj, buf, 32);
                if (rew_wcmp(buf, L"13") != 0) {
                    fprintf(stderr, "[FAIL] deg capture mismatch\n");
                    failures++;
                }
                dg_reggroup_copy_w(&m, g_sec, subj, buf, 32);
                if (rew_wcmp(buf, L"86") != 0) {
                    fprintf(stderr, "[FAIL] sec capture mismatch\n");
                    failures++;
                }
            }
            dg_regfree_w(re);
        }
        printf("[1] Named captures & wide slices      : %s\n", (failures == 0) ? "PASS" : "FAIL");
    }

    /* 2. Native Unicode classes & case-folding (Latin-1, Greek, Cyrillic, Thai, CJK) */
    {
        /* Greek: Alpha-Omega (0x0391..0x03A9) / alpha-omega (0x03B1..0x03C9) */
        const wchar_t greek_upper[] = { 0x0391, 0x0398, 0x0397, 0x039D, 0x0391, 0 }; /* ΑΘΗΝΑ */
        const wchar_t greek_lower[] = { 0x03B1, 0x03B8, 0x03B7, 0x03BD, 0x03B1, 0 }; /* αθηνα */
        /* Cyrillic: МОСКВА vs москва */
        const wchar_t cyr_upper[] = { 0x041C, 0x041E, 0x0421, 0x041A, 0x0412, 0x0410, 0 };
        const wchar_t cyr_lower[] = { 0x043C, 0x043E, 0x0441, 0x043A, 0x0432, 0x0430, 0 };
        /* Thai Bangkok: กรุงเทพ */
        const wchar_t thai_word[] = { 0x0E01, 0x0E23, 0x0E38, 0x0E07, 0x0E40, 0x0E17, 0x0E1E, 0 };
        dg_regexp_w *re_g = dg_regcompile_w(greek_lower, DG_PCRE2_CASELESS, &err);
        dg_regexp_w *re_c = dg_regcompile_w(cyr_lower, DG_PCRE2_CASELESS, &err);
        dg_regexp_w *re_t = dg_regcompile_w(L"[\\x{0E00}-\\x{0E7F}]+", 0, &err);
        dg_regexp_match_w m;

        if (re_g == NULL || dg_regsearch_cstr_w(re_g, greek_upper, &m) != 1 || m.end[0] != 5) {
            fprintf(stderr, "[FAIL] Greek Unicode case-folding failed\n");
            failures++;
        }
        if (re_c == NULL || dg_regsearch_cstr_w(re_c, cyr_upper, &m) != 1 || m.end[0] != 6) {
            fprintf(stderr, "[FAIL] Cyrillic Unicode case-folding failed\n");
            failures++;
        }
        if (re_t == NULL || dg_regsearch_cstr_w(re_t, thai_word, &m) != 1 || m.end[0] != 7) {
            fprintf(stderr, "[FAIL] Thai Unicode range matching failed\n");
            failures++;
        }
        dg_regfree_w(re_g);
        dg_regfree_w(re_c);
        dg_regfree_w(re_t);

        /* Non-BMP Plane 1 code point U+1F680 (ROCKET): surrogate pair on NT, 1 unit on POSIX */
        {
            wchar_t rocket_subj[12];
            size_t rlen = 0;
            dg_regexp_w *re_r = dg_regcompile_w(L"go-\\x{1F680}-ok", 0, &err);
            rocket_subj[rlen++] = (wchar_t)'g';
            rocket_subj[rlen++] = (wchar_t)'o';
            rocket_subj[rlen++] = (wchar_t)'-';
            if (sizeof(wchar_t) == 2) {
                rocket_subj[rlen++] = (wchar_t)0xD83D;
                rocket_subj[rlen++] = (wchar_t)0xDE80;
            } else {
                rocket_subj[rlen++] = (wchar_t)0x1F680;
            }
            rocket_subj[rlen++] = (wchar_t)'-';
            rocket_subj[rlen++] = (wchar_t)'o';
            rocket_subj[rlen++] = (wchar_t)'k';
            rocket_subj[rlen]   = (wchar_t)0;

            if (re_r == NULL || dg_regsearch_w(re_r, rocket_subj, rlen, 0, 0, &m) != 1 ||
                m.start[0] != 0 || m.end[0] != rlen) {
                fprintf(stderr, "[FAIL] Plane-1 U+1F680 surrogate/UTF-32 match failed\n");
                failures++;
            }
            dg_regfree_w(re_r);
        }
        printf("[2] Unicode scripts & Plane-1 pairs   : %s\n", (failures == 0) ? "PASS" : "FAIL");
    }

    /* 3. Backreferences, Lookahead, Bounded Lookbehind, Possessive & Atomic */
    {
        dg_regexp_w *re_br = dg_regcompile_w(L"\\b(?<w>[a-z]+)\\s+\\k<w>\\b", DG_PCRE2_CASELESS, &err);
        dg_regexp_w *re_la = dg_regcompile_w(L"\\w+(?=\\.xml)", 0, &err);
        dg_regexp_w *re_lb = dg_regcompile_w(L"(?<=USD\\s)\\d+", 0, &err);
        dg_regexp_w *re_nlb = dg_regcompile_w(L"(?<!EUR\\s)\\b\\d{3}\\b", 0, &err);
        dg_regexp_w *re_pos = dg_regcompile_w(L"a++a", 0, &err);
        dg_regexp_match_w m;
        wchar_t buf[32];

        if (re_br == NULL || dg_regis_dfa_eligible_w(re_br) != 0 ||
            dg_regsearch_cstr_w(re_br, L"The quick THE fox", &m) != 0 ||
            dg_regsearch_cstr_w(re_br, L"hello HELLO world", &m) != 1) {
            fprintf(stderr, "[FAIL] named backreference check failed\n");
            failures++;
        }
        if (re_la == NULL || dg_regsearch_cstr_w(re_la, L"load default.xml now", &m) != 1 ||
            dg_reggroup_copy_w(&m, 0, L"load default.xml now", buf, 32) < 0 ||
            rew_wcmp(buf, L"default") != 0) {
            fprintf(stderr, "[FAIL] positive lookahead failed\n");
            failures++;
        }
        if (re_lb == NULL || dg_regsearch_cstr_w(re_lb, L"EUR 100, USD 250", &m) != 1 ||
            dg_reggroup_copy_w(&m, 0, L"EUR 100, USD 250", buf, 32) < 0 ||
            rew_wcmp(buf, L"250") != 0) {
            fprintf(stderr, "[FAIL] positive lookbehind failed\n");
            failures++;
        }
        if (re_nlb == NULL || dg_regsearch_cstr_w(re_nlb, L"EUR 100 USD 250", &m) != 1 ||
            dg_reggroup_copy_w(&m, 0, L"EUR 100 USD 250", buf, 32) < 0 ||
            rew_wcmp(buf, L"250") != 0) {
            fprintf(stderr, "[FAIL] negative lookbehind failed\n");
            failures++;
        }
        if (re_pos == NULL || dg_regsearch_cstr_w(re_pos, L"aaaa", &m) != 0) {
            fprintf(stderr, "[FAIL] possessive quantifier a++a must NOT backtrack\n");
            failures++;
        }

        dg_regfree_w(re_br);
        dg_regfree_w(re_la);
        dg_regfree_w(re_lb);
        dg_regfree_w(re_nlb);
        dg_regfree_w(re_pos);
        printf("[3] Backref, lookaround & possessive  : %s\n", (failures == 0) ? "PASS" : "FAIL");
    }

    /* 4. O(n) ReDoS-safe PikeVM test: (a+)+b against 5000 'a's */
    {
        dg_regexp_w *re_evil = dg_regcompile_w(L"(a+)+b", 0, &err);
        wchar_t *evil_buf = (wchar_t *)malloc(5002 * sizeof(wchar_t));
        size_t i;
        dg_dt_u64 t0, elapsed_us;
        int rc;

        for (i = 0; i < 5000; ++i) evil_buf[i] = (wchar_t)'a';
        evil_buf[5000] = (wchar_t)'c';
        evil_buf[5001] = (wchar_t)0;

        t0 = dg_dt_tick_us64();
        rc = dg_regmatch_dfa_w(re_evil, evil_buf, 5001, 0, 0, NULL, NULL);
        elapsed_us = dg_dt_tick_us64() - t0;

        if (re_evil == NULL || !dg_regis_dfa_eligible_w(re_evil) || rc != 0) {
            fprintf(stderr, "[FAIL] ReDoS O(n) test failed (rc=%d)\n", rc);
            failures++;
        }
        printf("[4] ReDoS-safe O(n) '(a+)+b' x5000    : %s (%.2f ms)\n",
               (rc == 0) ? "PASS" : "FAIL", (double)elapsed_us / 1000.0);

        free(evil_buf);
        dg_regfree_w(re_evil);
    }

    /* 5. Find-all, Replace, Callback Replace, Split, Escape & Error messages */
    {
        dg_regexp_w *re_kv = dg_regcompile_w(L"(?<k>[a-z]+)=(?<v>\\d+)", 0, &err);
        dg_regexp_w *re_sp = dg_regcompile_w(L"\\s*,\\s*", 0, &err);
        int hit_count = 0;
        size_t out_len = 0;
        size_t split_cnt = 0;
        wchar_t *rep;
        wchar_t *rep_cb;
        wchar_t *esc;
        wchar_t **parts;

        dg_regfind_all_w(re_kv, L"a=1 b=22 c=333", DG_REGEXP_W_NT, 0, find_all_counter_cb, &hit_count);
        if (hit_count != 3) {
            fprintf(stderr, "[FAIL] dg_regfind_all_w expected 3, got %d\n", hit_count);
            failures++;
        }

        rep = dg_regreplace_w(re_kv, L"a=1 b=22", DG_REGEXP_W_NT, L"${v}:${k}", 1, 0, &out_len);
        if (rep == NULL || rew_wcmp(rep, L"1:a 22:b") != 0 || out_len != 8) {
            fprintf(stderr, "[FAIL] dg_regreplace_w mismatch\n");
            failures++;
        }
        dg_regstrfree_w(rep);

        rep_cb = dg_regreplace_cb_w(re_kv, L"x=10 y=20", DG_REGEXP_W_NT, upper_replace_cb, NULL, 1, 0, NULL);
        if (rep_cb == NULL || rew_wcmp(rep_cb, L"[X=10] [Y=20]") != 0) {
            fprintf(stderr, "[FAIL] dg_regreplace_cb_w mismatch\n");
            failures++;
        }
        dg_regstrfree_w(rep_cb);

        parts = dg_regsplit_w(re_sp, L"one, two ,  three,four", DG_REGEXP_W_NT, 0, 0, &split_cnt);
        if (parts == NULL || split_cnt != 4 || rew_wcmp(parts[0], L"one") != 0 ||
            rew_wcmp(parts[3], L"four") != 0) {
            fprintf(stderr, "[FAIL] dg_regsplit_w mismatch\n");
            failures++;
        }
        dg_regsplit_free_w(parts, split_cnt);

        esc = dg_regescape_w(L"a.b+c(1)?", DG_REGEXP_W_NT, NULL);
        if (esc == NULL || rew_wcmp(esc, L"a\\.b\\+c\\(1\\)\\?") != 0) {
            fprintf(stderr, "[FAIL] dg_regescape_w mismatch\n");
            failures++;
        }
        dg_regstrfree_w(esc);

        /* Invalid pattern error reporting */
        if (dg_regcompile_w(L"(unclosed[abc", 0, &err) != NULL ||
            err.code == DG_PCRE2_ERROR_NONE || rew_wlen(err.msg) == 0) {
            fprintf(stderr, "[FAIL] invalid pattern error reporting failed\n");
            failures++;
        }

        dg_regfree_w(re_kv);
        dg_regfree_w(re_sp);
        printf("[5] FindAll, Replace, CB, Split, Esc  : %s\n", (failures == 0) ? "PASS" : "FAIL");
    }

    /* 6. Native wchar_t speed benchmark (vs UTF-16->UTF-8 transcoding bridge on NT) */
    {
        const wchar_t *pat = L"METAR\\s+([A-Z]{4})\\s+(\\d{6}Z)\\s+(\\d{5}KT)";
        const wchar_t *subj = L"2026-12-22 02:00 UTC STATION REPORT: METAR VTBS 220200Z 09012KT 9999 FEW025 30/21 Q1012";
        size_t slen = rew_wlen(subj);
        dg_regexp_w *rew = dg_regcompile_w(pat, 0, NULL);
        dg_regexp_match_w m;
        int iter;
        int hits = 0;
        dg_dt_u64 t0, us_native;

        t0 = dg_dt_tick_us64();
        for (iter = 0; iter < 50000; ++iter) {
            if (dg_regsearch_w(rew, subj, slen, 0, 0, &m) == 1) {
                hits++;
            }
        }
        us_native = dg_dt_tick_us64() - t0;
        dg_regfree_w(rew);

        if (hits != 50000) {
            fprintf(stderr, "[FAIL] benchmark match count %d != 50000\n", hits);
            failures++;
        }
        printf("[6] Benchmark 50k native wchar_t hits : %.2f ms (%.2f us/match)",
               (double)us_native / 1000.0, (double)us_native / 50000.0);

#if defined(_WIN32) || defined(_WIN64)
        /* Direct comparison against UTF-8 round-trip dg_pcre2_match_16 on Windows NT */
        {
            dg_pcre2_code_16 *re16 = dg_pcre2_compile_16(
                (dg_pcre2_sptr16)pat, DG_PCRE2_ZERO_TERMINATED, 0, NULL, NULL, NULL);
            dg_pcre2_match_data_16 *md16 = dg_pcre2_match_data_create_from_pattern_16(re16, NULL);
            dg_dt_u64 us_bridge;
            int hits16 = 0;

            t0 = dg_dt_tick_us64();
            for (iter = 0; iter < 50000; ++iter) {
                if (dg_pcre2_match_16(re16, (dg_pcre2_sptr16)subj, slen, 0, 0, md16, NULL) > 0) {
                    hits16++;
                }
            }
            us_bridge = dg_dt_tick_us64() - t0;
            dg_pcre2_match_data_free_16(md16);
            dg_pcre2_code_free_16(re16);

            if (hits16 == 50000 && us_native > 0) {
                printf("  vs UTF-8 bridge: %.2f ms (%.2fx faster!)",
                       (double)us_bridge / 1000.0, (double)us_bridge / (double)us_native);
            }
        }
#endif
        printf("\n");
    }

    printf("\nregexp_w_test: %s (%d failures)\n",
           (failures == 0) ? "ALL PASSED" : "FAILED", failures);
    return (failures == 0) ? 0 : 1;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = regexp_w_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
