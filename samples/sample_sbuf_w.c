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
 * @file sample_sbuf_w.c
 * @brief Native @c wchar_t slab-pooled dynamic wide string buffer (@c sbuf_w.c)
 *        and @c dgstr justification verification & Valgrind test application.
 *
 * Portable across Windows NT (2-byte UTF-16 with surrogate pairs) and POSIX
 * (4-byte UTF-32). Zero memory leaks under Valgrind.
 */

#include "libdglib.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sw_check(int cond, const char *msg, int *failures)
{
    if (!cond) {
        fprintf(stderr, "[FAIL] %s\n", msg);
        (*failures)++;
        return 0;
    }
    return 1;
}

/* Part 1: Slab pool lifecycle, promotion to heap, demotion back to pool */
static void test_pool_lifecycle_w(int *failures)
{
    sbuf_w *sb;
    int i;

    sb = sbuf_from_cstr_w(L"Hello wide slab pool!");
    sw_check(sb != NULL && sbuf_is_pooled_w(sb) == 1 && sbuf_len_w(sb) == 21,
             "sbuf_from_cstr_w pooled init", failures);

    sw_check(sbuf_reserve_w(sb, 400) == 0 && sbuf_is_pooled_w(sb) == 0,
             "sbuf_reserve_w heap promotion", failures);

    for (i = 0; i < 10; i++) {
        sw_check(sbuf_append_fmt_w(sb, L" [%d]", i + 1) == 0,
                 "sbuf_append_fmt_w growth", failures);
    }

    sbuf_truncate_w(sb, 21);
    sw_check(sbuf_shrink_to_fit_w(sb) == 0 && sbuf_is_pooled_w(sb) == 1,
             "sbuf_shrink_to_fit_w pool demotion", failures);
    sw_check(sbuf_cmp_cstr_w(sb, L"Hello wide slab pool!") == 0,
             "sbuf_cmp_cstr_w after shrink", failures);

    sbuf_clear_w(sb);
    sw_check(sbuf_is_empty_w(sb) == 1 && sbuf_len_w(sb) == 0,
             "sbuf_clear_w empty check", failures);

    sbuf_kill_w(sb);
}

/* Part 2: Building, wide formatting (%s, %ls, %hs, %c, %d, %x), self-append, embedded NUL */
static void test_building_and_fmt_w(int *failures)
{
    sbuf_w *sb;
    sbuf_w *tag;
    sbuf_w *bin;
    wchar_t bin_tail[5];
    ssize_t nul_pos;

    sb = sbuf_init_w(0);
    tag = sbuf_from_cstr_w(L"OK");
    sw_check(sb != NULL && tag != NULL, "sbuf_init_w alloc", failures);

    sw_check(sbuf_append_fmt_w(sb, L"Flight %hs-%d %ls=%lu hex=0x%X %%",
                               "TG", 201, L"FL", 350UL, 0x2AU) == 0,
             "sbuf_append_fmt_w specifiers", failures);
    sw_check(sbuf_cmp_cstr_w(sb, L"Flight TG-201 FL=350 hex=0x2A %") == 0,
             "sbuf_append_fmt_w output", failures);

    sw_check(sbuf_append_char_w(tag, (wchar_t)'-') == 0 &&
             sbuf_append_sbuf_w(tag, tag) == 0,
             "sbuf_append_sbuf_w self-alias", failures);
    sw_check(sbuf_cmp_cstr_w(tag, L"OK-OK-") == 0,
             "sbuf_append_sbuf_w self-alias content", failures);

    /* Embedded NUL binary safety */
    bin = sbuf_from_mem_w(L"KEY", 3);
    bin_tail[0] = (wchar_t)0;
    bin_tail[1] = (wchar_t)'V';
    bin_tail[2] = (wchar_t)'A';
    bin_tail[3] = (wchar_t)'L';
    bin_tail[4] = (wchar_t)0;
    sw_check(sbuf_append_mem_w(bin, bin_tail, 5) == 0,
             "sbuf_append_mem_w embedded NULs", failures);
    nul_pos = sbuf_find_char_w(bin, (wchar_t)0, 0);
    sw_check(sbuf_len_w(bin) == 8 && nul_pos == 3,
             "sbuf_find_char_w embedded NUL index", failures);

    sbuf_kill_w(bin);
    sbuf_kill_w(tag);
    sbuf_kill_w(sb);
}

/* Part 3: Trim, left/right trim, BASIC slicing, justify, Unicode case & replace */
static void test_trim_slice_justify_w(int *failures)
{
    sbuf_w *sb;
    sbuf_w *cl;
    sbuf_w *sub;
    wchar_t nbsp_str[10];

    /* ASCII + Unicode NBSP (U+00A0) & Ideographic Space (U+3000) trims */
    nbsp_str[0] = (wchar_t)0x00A0;
    nbsp_str[1] = (wchar_t)' ';
    nbsp_str[2] = (wchar_t)'A';
    nbsp_str[3] = (wchar_t)'B';
    nbsp_str[4] = (wchar_t)'C';
    nbsp_str[5] = (wchar_t)'\t';
    nbsp_str[6] = (wchar_t)0x3000;
    nbsp_str[7] = (wchar_t)0;

    sb = sbuf_from_cstr_w(nbsp_str);
    sbuf_left_trim_w(sb);
    sw_check(sbuf_len_w(sb) == 5 && sbuf_starts_with_w(sb, L"ABC") == 1,
             "sbuf_left_trim_w Unicode spaces", failures);
    sbuf_right_trim_w(sb);
    sw_check(sbuf_cmp_cstr_w(sb, L"ABC") == 0,
             "sbuf_right_trim_w Unicode spaces", failures);
    sbuf_kill_w(sb);

    /* BASIC in-place slicing: left, right, mid */
    sb = sbuf_from_cstr_w(L"VTBS-GOMES-VTSP");
    cl = sbuf_clone_w(sb);
    sub = sbuf_substr_w(sb, 5, 5);
    sw_check(sbuf_cmp_cstr_w(sub, L"GOMES") == 0, "sbuf_substr_w", failures);

    sbuf_left_w(cl, 4);
    sw_check(sbuf_cmp_cstr_w(cl, L"VTBS") == 0, "sbuf_left_w", failures);
    sbuf_kill_w(cl);

    cl = sbuf_clone_w(sb);
    sbuf_right_w(cl, 4);
    sw_check(sbuf_cmp_cstr_w(cl, L"VTSP") == 0, "sbuf_right_w", failures);
    sbuf_kill_w(cl);

    sbuf_mid_w(sb, 5, 5);
    sw_check(sbuf_cmp_cstr_w(sb, L"GOMES") == 0, "sbuf_mid_w", failures);

    /* Text justification: left_justify, center, right_justify */
    sw_check(sbuf_left_justify_w(sb, 9) == 0 && sbuf_cmp_cstr_w(sb, L"GOMES    ") == 0,
             "sbuf_left_justify_w(9)", failures);
    sbuf_trim_w(sb);
    sw_check(sbuf_center_w(sb, 10) == 0 && sbuf_cmp_cstr_w(sb, L"  GOMES   ") == 0,
             "sbuf_center_w(10) odd pad", failures);
    sbuf_trim_w(sb);
    sw_check(sbuf_right_justify_w(sb, 8) == 0 && sbuf_cmp_cstr_w(sb, L"   GOMES") == 0,
             "sbuf_right_justify_w(8)", failures);
    /* No-op when width <= current length */
    sw_check(sbuf_center_w(sb, 4) == 0 && sbuf_len_w(sb) == 8,
             "sbuf_center_w smaller width no-op", failures);

    /* Insert, erase, replace, and Greek/Latin/ASCII case conversion */
    sbuf_trim_w(sb);
    sw_check(sbuf_insert_w(sb, 0, L"WP:") == 0 && sbuf_cmp_cstr_w(sb, L"WP:GOMES") == 0,
             "sbuf_insert_w", failures);
    sw_check(sbuf_erase_w(sb, 0, 3) == 0 && sbuf_cmp_cstr_w(sb, L"GOMES") == 0,
             "sbuf_erase_w", failures);
    sw_check(sbuf_replace_w(sb, L"O", L"00") == 1 && sbuf_cmp_cstr_w(sb, L"G00MES") == 0,
             "sbuf_replace_w", failures);
    sbuf_to_lower_w(sb);
    sw_check(sbuf_cmp_cstr_w(sb, L"g00mes") == 0, "sbuf_to_lower_w ASCII", failures);
    sbuf_to_upper_w(sb);
    sw_check(sbuf_cmp_cstr_w(sb, L"G00MES") == 0, "sbuf_to_upper_w ASCII", failures);

    sbuf_kill_w(sub);
    sbuf_kill_w(sb);
}

/* Part 4: Portable NT (UTF-16 surrogate pairs) & POSIX (UTF-32) UTF-8 bridge */
static void test_utf8_bridge_w(int *failures)
{
    /* UTF-8 bytes for: "A " + Greek Alpha-Omega (U+0391 U+03A9) + " " + Rocket (U+1F680) */
    const char utf8_in[] = "A \xCE\x91\xCE\xA9 \xF0\x9F\x9A\x80";
    sbuf_w *sbw;
    sbuf *utf8_out;
    size_t expected_units;

    sbw = sbuf_from_utf8_w(utf8_in);
    sw_check(sbw != NULL, "sbuf_from_utf8_w non-null", failures);

    /* On Windows NT (2-byte wchar_t): U+1F680 occupies 2 UTF-16 code units -> total 7.
       On POSIX (4-byte wchar_t): U+1F680 occupies 1 UTF-32 code unit -> total 6. */
    expected_units = (sizeof(wchar_t) == 2) ? 7 : 6;
    sw_check(sbuf_len_w(sbw) == expected_units,
             "sbuf_from_utf8_w native wchar_t unit length", failures);

    /* Case-fold Greek Alpha-Omega inside native sbuf_w */
    sbuf_to_lower_w(sbw);
    sbuf_to_upper_w(sbw);

    utf8_out = sbuf_to_utf8_w(sbw);
    sw_check(utf8_out != NULL && strcmp(sbuf_cstr(utf8_out), utf8_in) == 0,
             "sbuf_to_utf8_w exact round-trip (Greek + Plane-1 U+1F680)", failures);

    /* Also verify dg_strrev_w keeps surrogate pairs intact on Windows NT */
    {
        wchar_t *rev = dg_strdup_w(sbuf_cstr_w(sbw));
        sbuf_w *rev_sbw;
        sbuf *rev_utf8;
        const char utf8_rev[] = "\xF0\x9F\x9A\x80 \xCE\xA9\xCE\x91 A";
        dg_strrev_w(rev);
        rev_sbw = sbuf_from_cstr_w(rev);
        rev_utf8 = sbuf_to_utf8_w(rev_sbw);
        sw_check(rev_utf8 != NULL && strcmp(sbuf_cstr(rev_utf8), utf8_rev) == 0,
                 "dg_strrev_w surrogate-pair safe round-trip", failures);
        sbuf_kill(rev_utf8);
        sbuf_kill_w(rev_sbw);
        dg_strfree_w(rev);
    }

    sbuf_kill(utf8_out);
    sbuf_kill_w(sbw);
}

/* Part 5: Search, prefix/suffix, tokenizers, CSV fields, key=value split */
static void test_search_and_tokens_w(int *failures)
{
    sbuf_w *path = sbuf_from_cstr_w(L"/var/log/libdglib/app_2026.log");
    sbuf_w *csv = sbuf_from_cstr_w(L"VTBS,,V16,GOMES");
    sbuf_w *cfg = sbuf_from_cstr_w(L"  max_conn = 4096  ");
    sbuf_w *tok = sbuf_init_w(0);
    sbuf_w *key = sbuf_init_w(0);
    sbuf_w *val = sbuf_init_w(0);
    sbuf_w *mut;
    size_t cursor;
    int count;

    sw_check(sbuf_starts_with_w(path, L"/var/log/") == 1 &&
             sbuf_ends_with_w(path, L".log") == 1,
             "sbuf_starts_with_w / sbuf_ends_with_w", failures);
    sw_check(sbuf_find_w(path, L"log", 0) == 5 &&
             sbuf_rfind_w(path, L"log") == 27,
             "sbuf_find_w / sbuf_rfind_w", failures);
    sw_check(sbuf_find_char_w(path, (wchar_t)'/', 1) == 4 &&
             sbuf_rfind_char_w(path, (wchar_t)'/') == 17,
             "sbuf_find_char_w / sbuf_rfind_char_w", failures);
    sw_check(sbuf_strspn_w(path, L"/var") == 5 &&
             sbuf_strcspn_w(path, L"0123456789") == 22 &&
             sbuf_strpbrk_w(path, L"0123456789") == sbuf_data_w(path) + 22,
             "sbuf_strspn_w / strcspn_w / strpbrk_w", failures);

    /* CSV empty-field preservation */
    cursor = 0;
    count = 0;
    while (sbuf_next_field_w(csv, (wchar_t)',', &cursor, tok) == 1) {
        if (count == 1) {
            sw_check(sbuf_is_empty_w(tok) == 1, "sbuf_next_field_w empty field", failures);
        }
        count++;
    }
    sw_check(count == 4, "sbuf_next_field_w field count == 4", failures);

    /* Non-destructive token & destructive strtok */
    mut = sbuf_from_cstr_w(L"  one   two\tthree  ");
    cursor = 0;
    count = 0;
    while (sbuf_next_token_w(mut, L" \t", &cursor, tok) == 1) {
        count++;
    }
    sw_check(count == 3, "sbuf_next_token_w count == 3", failures);

    cursor = 0;
    count = 0;
    while (sbuf_strtok_w(mut, L" \t", &cursor) != NULL) {
        count++;
    }
    sw_check(count == 3, "sbuf_strtok_w count == 3", failures);

    /* Config key=value split */
    sw_check(sbuf_split_kv_w(cfg, (wchar_t)'=', key, val) == 0 &&
             sbuf_cmp_cstr_w(key, L"max_conn") == 0 &&
             sbuf_cmp_cstr_w(val, L"4096") == 0,
             "sbuf_split_kv_w", failures);

    sbuf_kill_w(mut);
    sbuf_kill_w(val);
    sbuf_kill_w(key);
    sbuf_kill_w(tok);
    sbuf_kill_w(cfg);
    sbuf_kill_w(csv);
    sbuf_kill_w(path);
}

/* Part 6: dgstr narrow & wide justification (heap + zero-alloc _ip) */
static void test_dgstr_justify(int *failures)
{
    char *nj_l = dg_strleft_justify("DG", 6);
    char *nj_c = dg_strcenter("DG", 7);
    char *nj_r = dg_strright_justify("DG", 6);
    wchar_t *wj_l = dg_strleft_justify_w(L"DG", 6);
    wchar_t *wj_c = dg_strcenter_w(L"DG", 7);
    wchar_t *wj_r = dg_strright_justify_w(L"DG", 6);
    char nip[16];
    wchar_t wip[16];

    sw_check(nj_l != NULL && strcmp(nj_l, "DG    ") == 0, "dg_strleft_justify", failures);
    sw_check(nj_c != NULL && strcmp(nj_c, "  DG   ") == 0, "dg_strcenter", failures);
    sw_check(nj_r != NULL && strcmp(nj_r, "    DG") == 0, "dg_strright_justify", failures);
    sw_check(wj_l != NULL && dg_wcscmp(wj_l, L"DG    ") == 0, "dg_strleft_justify_w", failures);
    sw_check(wj_c != NULL && dg_wcscmp(wj_c, L"  DG   ") == 0, "dg_strcenter_w", failures);
    sw_check(wj_r != NULL && dg_wcscmp(wj_r, L"    DG") == 0, "dg_strright_justify_w", failures);

    dg_strlcpy(nip, "AB", sizeof(nip));
    dg_strleft_justify_ip(nip, sizeof(nip), 5);
    sw_check(strcmp(nip, "AB   ") == 0, "dg_strleft_justify_ip", failures);

    dg_strlcpy(nip, "AB", sizeof(nip));
    dg_strcenter_ip(nip, sizeof(nip), 6);
    sw_check(strcmp(nip, "  AB  ") == 0, "dg_strcenter_ip", failures);

    dg_strlcpy(nip, "AB", sizeof(nip));
    dg_strright_justify_ip(nip, sizeof(nip), 5);
    sw_check(strcmp(nip, "   AB") == 0, "dg_strright_justify_ip", failures);

    dg_strlcpy_w(wip, L"AB", 16);
    dg_strleft_justify_ip_w(wip, 16, 5);
    sw_check(dg_wcscmp(wip, L"AB   ") == 0, "dg_strleft_justify_ip_w", failures);

    dg_strlcpy_w(wip, L"AB", 16);
    dg_strcenter_ip_w(wip, 16, 6);
    sw_check(dg_wcscmp(wip, L"  AB  ") == 0, "dg_strcenter_ip_w", failures);

    dg_strlcpy_w(wip, L"AB", 16);
    dg_strright_justify_ip_w(wip, 16, 5);
    sw_check(dg_wcscmp(wip, L"   AB") == 0, "dg_strright_justify_ip_w", failures);

    /* Capacity clamp check on _ip_w */
    dg_strlcpy_w(wip, L"HI", 5);
    dg_strright_justify_ip_w(wip, 5, 20); /* clamped to 4 units */
    sw_check(dg_wcscmp(wip, L"  HI") == 0, "dg_strright_justify_ip_w clamp", failures);

    dg_strfree(nj_l);
    dg_strfree(nj_c);
    dg_strfree(nj_r);
    dg_strfree_w(wj_l);
    dg_strfree_w(wj_c);
    dg_strfree_w(wj_r);
}

int sbuf_w_test(int argc, char *argv[])
{
    int failures = 0;
    dg_dt_u64 t0_us = dg_dt_tick_us64();
    dg_dt_u64 dt_us;

    (void)argc;
    (void)argv;

    printf("============================================================\n");
    printf(" sbuf_w & dgstr_w - Wide String Buffer & Justify Test Suite\n");
    printf("   sizeof(wchar_t) = %lu bytes (%s)\n",
           (unsigned long)sizeof(wchar_t),
           (sizeof(wchar_t) == 2) ? "Windows NT UTF-16" : "POSIX UTF-32");
    printf("============================================================\n\n");

    {
        int prev;

        prev = failures;
        test_pool_lifecycle_w(&failures);
        printf("[1] Wide slab pool lifecycle          : %s\n", (failures == prev) ? "PASS" : "FAIL");

        prev = failures;
        test_building_and_fmt_w(&failures);
        printf("[2] Building, %%s/%%ls/%%hs fmt & NULs   : %s\n", (failures == prev) ? "PASS" : "FAIL");

        prev = failures;
        test_trim_slice_justify_w(&failures);
        printf("[3] Trim, BASIC slice, justify & case : %s\n", (failures == prev) ? "PASS" : "FAIL");

        prev = failures;
        test_utf8_bridge_w(&failures);
        printf("[4] UTF-8 <-> wchar_t & surrogate rev : %s\n", (failures == prev) ? "PASS" : "FAIL");

        prev = failures;
        test_search_and_tokens_w(&failures);
        printf("[5] Search, CSV fields & KV splitting : %s\n", (failures == prev) ? "PASS" : "FAIL");

        prev = failures;
        test_dgstr_justify(&failures);
        printf("[6] dgstr justify (narrow/_w + _ip)   : %s\n", (failures == prev) ? "PASS" : "FAIL");
    }

    sbuf_pool_shutdown_w();
    sbuf_pool_shutdown();

    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\nsbuf_w_test: %s (%d failures, %.3f ms)\n",
           (failures == 0) ? "ALL PASSED" : "FAILED",
           failures, (double)dt_us / 1000.0);
    return (failures == 0) ? 0 : 1;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = sbuf_w_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
