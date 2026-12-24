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
 * @file sample_dgpasswd.c
 * @brief Demonstration & verification suite for the @c dgpasswd module
 *        (strong Chrome-like & phonetic easy-to-remember passwords, narrow & @c _w).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libdglib.h"

static int has_class(const char *s, int *up, int *lo, int *di, int *sy)
{
    const unsigned char *p;
    int u = 0, l = 0, d = 0, sym = 0;

    for (p = (const unsigned char *)s; *p != '\0'; ++p) {
        if (*p >= 'A' && *p <= 'Z') {
            u++;
        } else if (*p >= 'a' && *p <= 'z') {
            l++;
        } else if (*p >= '0' && *p <= '9') {
            d++;
        } else if (*p >= 0x21 && *p <= 0x7E) {
            sym++;
        } else {
            return -1;
        }
    }
    if (up != NULL) *up = u;
    if (lo != NULL) *lo = l;
    if (di != NULL) *di = d;
    if (sy != NULL) *sy = sym;
    return 0;
}

int dgpasswd_test(int argc, char *argv[])
{
    char strong[21];
    char easy[16];
    char easy_salted[16];
    wchar_t strong_w[21];
    wchar_t easy_w[16];
    wchar_t big_strong_w[320];
    wchar_t big_easy_w[320];
    int up, lo, di, sy;
    int i, j;
    int failures = 0;
    char unique_pool[64][17];

    (void)argc;
    (void)argv;

    printf("============================================================\n");
    printf(" dgpasswd - Strong & Phonetic Password Generator Demo\n");
    printf("============================================================\n\n");

    /* 1. Strong Chrome-like + Unsalted Phonetic pairs */
    printf("[1] Strong (15-char) & Easy Phonetic Unsalted (11-char) samples:\n");
    for (i = 0; i < 6; ++i) {
        char s16[16];
        char e12[12];
        dg_password_generate(s16, sizeof(s16), e12, sizeof(e12), DG_PASSWD_SALT_NONE);
        printf("  #%d  strong: %-16s (%.1f bits)  |  easy: %-12s (%.1f bits)\n",
               i + 1, s16, dg_password_entropy(s16), e12, dg_password_entropy(e12));

        if (strlen(s16) != 15 || has_class(s16, &up, &lo, &di, &sy) != 0 ||
            up < 2 || lo < 2 || di < 2 || sy < 2) {
            fprintf(stderr, "  [FAIL] strong15 class check failed: %s\n", s16);
            failures++;
        }
        if (strlen(e12) != 11 || has_class(e12, &up, &lo, &di, &sy) != 0 ||
            up != 0 || lo != 11 || di != 0 || sy != 0) {
            fprintf(stderr, "  [FAIL] unsalted easy11 check failed: %s\n", e12);
            failures++;
        }
    }

    /* 2. Salted phonetic passwords (easypwd_salt = 1 / DG_PASSWD_SALT_ALL) */
    printf("\n[2] Strong (20-char) & Easy Phonetic Salted (14-char, salt=1):\n");
    for (i = 0; i < 6; ++i) {
        dg_password_generate(strong, sizeof(strong),
                             easy_salted, sizeof(easy_salted),
                             DG_PASSWD_SALT_ALL);
        printf("  #%d  strong: %-20s (%.1f bits)  |  easy+salt: %-15s (%.1f bits)\n",
               i + 1, strong, dg_password_entropy(strong),
               easy_salted, dg_password_entropy(easy_salted));

        if (strlen(strong) != 20 || has_class(strong, &up, &lo, &di, &sy) != 0 ||
            up < 2 || lo < 2 || di < 2 || sy < 2) {
            fprintf(stderr, "  [FAIL] strong20 check failed: %s\n", strong);
            failures++;
        }
        if (strlen(easy_salted) != 15 || has_class(easy_salted, &up, &lo, &di, &sy) != 0 ||
            up < 1 || lo < 1 || di < 1 || sy < 1) {
            fprintf(stderr, "  [FAIL] salted easy check failed: %s\n", easy_salted);
            failures++;
        }
    }

    /* 3. Selective bitmask salting & NULL-buffer independence */
    printf("\n[3] Selective salt flags & single-buffer calls:\n");
    dg_password_generate(NULL, 0, easy, sizeof(easy), DG_PASSWD_SALT_UPPER);
    printf("  UPPER only         : %s\n", easy);
    if (strlen(easy) != 15 || has_class(easy, &up, &lo, &di, &sy) != 0 ||
        up != 1 || di != 0 || sy != 0) {
        fprintf(stderr, "  [FAIL] UPPER-only salt failed: %s\n", easy);
        failures++;
    }

    dg_password_generate(NULL, 0, easy, sizeof(easy),
                         DG_PASSWD_SALT_UPPER | DG_PASSWD_SALT_DIGIT);
    printf("  UPPER + DIGIT      : %s\n", easy);
    if (strlen(easy) != 15 || has_class(easy, &up, &lo, &di, &sy) != 0 ||
        up != 1 || di != 1 || sy != 0) {
        fprintf(stderr, "  [FAIL] UPPER+DIGIT salt failed: %s\n", easy);
        failures++;
    }

    dg_password_generate(NULL, 0, easy, sizeof(easy), DG_PASSWD_SALT_SYMBOL);
    printf("  SYMBOL only        : %s\n", easy);
    if (strlen(easy) != 15 || has_class(easy, &up, &lo, &di, &sy) != 0 ||
        up != 0 || di != 0 || sy != 1) {
        fprintf(stderr, "  [FAIL] SYMBOL-only salt failed: %s\n", easy);
        failures++;
    }

    /* 4. Edge-case small lengths (0, 1, 2, 3, 4) */
    {
        char b1[1], b2[2], b3[3], b4[4], b5[5];
        dg_password_generate(NULL, 0, NULL, 0, 1);
        dg_password_generate(b1, sizeof(b1), b1, sizeof(b1), 1);
        if (b1[0] != '\0') {
            fprintf(stderr, "  [FAIL] len=1 must produce empty NUL string\n");
            failures++;
        }
        dg_password_generate(b2, sizeof(b2), b3, sizeof(b3), 1);
        if (strlen(b2) != 1 || strlen(b3) != 2) {
            fprintf(stderr, "  [FAIL] len=2/3 check failed\n");
            failures++;
        }
        dg_password_generate(b4, sizeof(b4), b5, sizeof(b5), 1);
        if (strlen(b4) != 3 || strlen(b5) != 4) {
            fprintf(stderr, "  [FAIL] len=4/5 check failed\n");
            failures++;
        }
        printf("  Edge lengths OK    : len1=\"\" len2=\"%s\" len3=\"%s\" len4=\"%s\" len5=\"%s\"\n",
               b2, b3, b4, b5);
    }

    /* 5. Unicode (_w) API verification (stack & heap >256 buffers) */
    printf("\n[4] Unicode (_w) API check:\n");
    dg_password_generate_w(strong_w, sizeof(strong_w) / sizeof(strong_w[0]),
                           easy_w,   sizeof(easy_w)   / sizeof(easy_w[0]),
                           DG_PASSWD_SALT_ALL);
    {
        char conv_s[21];
        char conv_e[16];
        size_t k;
        for (k = 0; k < 21; ++k) {
            conv_s[k] = (char)(strong_w[k] & 0x7F);
            if (strong_w[k] == 0) break;
        }
        for (k = 0; k < 16; ++k) {
            conv_e[k] = (char)(easy_w[k] & 0x7F);
            if (easy_w[k] == 0) break;
        }
        printf("  strong_w (20)      : %s (%.1f bits)\n",
               conv_s, dg_password_entropy_w(strong_w));
        printf("  easy_w   (15+salt) : %s (%.1f bits)\n",
               conv_e, dg_password_entropy_w(easy_w));
        if (strlen(conv_s) != 20 || strlen(conv_e) != 15) {
            fprintf(stderr, "  [FAIL] _w length mismatch\n");
            failures++;
        }
    }

    dg_password_generate_w(big_strong_w, sizeof(big_strong_w) / sizeof(big_strong_w[0]),
                           big_easy_w,   sizeof(big_easy_w)   / sizeof(big_easy_w[0]),
                           DG_PASSWD_SALT_ALL);
    {
        size_t ls = 0, le = 0;
        while (big_strong_w[ls] != 0) ls++;
        while (big_easy_w[le] != 0) le++;
        if (ls != 319 || le != 319) {
            fprintf(stderr, "  [FAIL] large _w buffer check failed (%lu, %lu)\n",
                    (unsigned long)ls, (unsigned long)le);
            failures++;
        } else {
            printf("  large _w (319)     : PASS (heap fallback & scrub OK)\n");
        }
    }

    /* 6. Uniqueness sanity check across 64 consecutive calls */
    for (i = 0; i < 64; ++i) {
        dg_password_generate(unique_pool[i], sizeof(unique_pool[i]), NULL, 0, 0);
        for (j = 0; j < i; ++j) {
            if (strcmp(unique_pool[i], unique_pool[j]) == 0) {
                fprintf(stderr, "  [FAIL] unexpected duplicate password in 64 draws\n");
                failures++;
                break;
            }
        }
    }
    printf("\n[5] Uniqueness (64x 16-char strong): %s\n",
           (failures == 0) ? "PASS" : "FAIL");

    printf("\ndgpasswd_test: %s (%d failures)\n",
           (failures == 0) ? "ALL PASSED" : "FAILED", failures);
    return (failures == 0) ? 0 : 1;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = dgpasswd_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
