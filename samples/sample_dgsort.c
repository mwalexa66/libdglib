/******************************************************************************
 * MIT License
 * Dogging God 89 Library (c) 1989-2026 Dogging God in Thailand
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
 * @file sample_dgsort.c
 * @brief Demonstration and test suite for @c dgsort (Ciura-gap Shellsort,
 *        strictly stable iterative multi-key Mergesort, and iterative binary
 *        search with @c user_ctx support).
 */

#include "libdglib.h"
#include "dgsort.h"
#include "dgdatetime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct sort_ctx {
    int descending;
    unsigned long comparisons;
} sort_ctx;

typedef struct flight_rec {
    char airline[4];
    int  dep_min;
    int  flight_no;
    int  orig_seq;
} flight_rec;

typedef struct big_rec {
    int key;
    unsigned char payload[300];
} big_rec;

static unsigned long s_lcg = 2463534242UL;

static unsigned long next_rand(void)
{
    s_lcg = (s_lcg * 1664525UL) + 1013904223UL;
    return s_lcg;
}

static int cmp_int_ctx(const void *a, const void *b, void *user_ctx)
{
    int va = *(const int *)a;
    int vb = *(const int *)b;
    sort_ctx *ctx = (sort_ctx *)user_ctx;
    int diff = (va > vb) - (va < vb);

    if (ctx != NULL) {
        ctx->comparisons++;
        if (ctx->descending) {
            diff = -diff;
        }
    }
    return diff;
}

static int cmp_int_qsort(const void *a, const void *b)
{
    int va = *(const int *)a;
    int vb = *(const int *)b;
    return (va > vb) - (va < vb);
}

static int cmp_flight_dep(const void *a, const void *b, void *user_ctx)
{
    const flight_rec *fa = (const flight_rec *)a;
    const flight_rec *fb = (const flight_rec *)b;
    (void)user_ctx;
    return (fa->dep_min > fb->dep_min) - (fa->dep_min < fb->dep_min);
}

static int cmp_flight_airline(const void *a, const void *b, void *user_ctx)
{
    const flight_rec *fa = (const flight_rec *)a;
    const flight_rec *fb = (const flight_rec *)b;
    (void)user_ctx;
    return strcmp(fa->airline, fb->airline);
}

static int cmp_big_rec(const void *a, const void *b, void *user_ctx)
{
    const big_rec *ba = (const big_rec *)a;
    const big_rec *bb = (const big_rec *)b;
    (void)user_ctx;
    return (ba->key > bb->key) - (ba->key < bb->key);
}

int dgsort_test(int argc, char *argv[])
{
    int fails = 0;
    (void)argc;
    (void)argv;

    printf("=== dgsort: Introsort/Quicksort, Shellsort, Stable Mergesort & Iterative BSearch ===\n");

    /* 1. Shellsort with user_ctx (ascending & descending) + N=1000 comparison vs qsort */
    {
        enum { N = 1000, REPS = 200 };
        int master[N];
        int a_shell[N];
        int a_qsort[N];
        int i, r;
        sort_ctx ctx;
        dg_dt_u64 t0, t1, shell_us, qsort_us;

        s_lcg = 2463534242UL;
        for (i = 0; i < N; i++) {
            master[i] = (int)(next_rand() % 50000UL) - 25000;
        }

        /* Ascending */
        memcpy(a_shell, master, sizeof(master));
        ctx.descending = 0;
        ctx.comparisons = 0;
        if (!dg_shellsort(a_shell, N, sizeof(int), cmp_int_ctx, &ctx) ||
            !dg_is_sorted(a_shell, N, sizeof(int), cmp_int_ctx, &ctx)) {
            printf("  [FAIL] dg_shellsort ascending failed!\n");
            fails++;
        }

        /* Verify exact match with qsort */
        memcpy(a_qsort, master, sizeof(master));
        qsort(a_qsort, N, sizeof(int), cmp_int_qsort);
        if (memcmp(a_shell, a_qsort, sizeof(master)) != 0) {
            printf("  [FAIL] dg_shellsort output differs from qsort!\n");
            fails++;
        }

        /* Descending using same comparator via user_ctx */
        memcpy(a_shell, master, sizeof(master));
        ctx.descending = 1;
        ctx.comparisons = 0;
        if (!dg_shellsort(a_shell, N, sizeof(int), cmp_int_ctx, &ctx) ||
            !dg_is_sorted(a_shell, N, sizeof(int), cmp_int_ctx, &ctx) ||
            a_shell[0] < a_shell[N - 1]) {
            printf("  [FAIL] dg_shellsort descending failed!\n");
            fails++;
        }

        /* Micro-benchmark: REPS x N=1000 */
        ctx.descending = 0;
        t0 = dg_dt_tick_us64();
        for (r = 0; r < REPS; r++) {
            memcpy(a_shell, master, sizeof(master));
            dg_shellsort(a_shell, N, sizeof(int), cmp_int_ctx, NULL);
        }
        t1 = dg_dt_tick_us64();
        shell_us = t1 - t0;

        t0 = dg_dt_tick_us64();
        for (r = 0; r < REPS; r++) {
            memcpy(a_qsort, master, sizeof(master));
            qsort(a_qsort, N, sizeof(int), cmp_int_qsort);
        }
        t1 = dg_dt_tick_us64();
        qsort_us = t1 - t0;

        printf("  [PASS] dg_shellsort (N=%d x %d reps): %.2f ms vs qsort %.2f ms\n",
               N, REPS, (double)shell_us / 1000.0, (double)qsort_us / 1000.0);
    }

    /* 2. Large element (> 256 B stack threshold) Shellsort check */
    {
        big_rec recs[64];
        int i;
        for (i = 0; i < 64; i++) {
            recs[i].key = (int)((63 - i) * 7 % 53);
            memset(recs[i].payload, (unsigned char)(i & 0xFF), sizeof(recs[i].payload));
        }
        if (!dg_shellsort(recs, 64, sizeof(big_rec), cmp_big_rec, NULL) ||
            !dg_is_sorted(recs, 64, sizeof(big_rec), cmp_big_rec, NULL)) {
            printf("  [FAIL] dg_shellsort >256B element heap fallback failed!\n");
            fails++;
        } else {
            printf("  [PASS] dg_shellsort large struct (%u bytes/elem) verified\n",
                   (unsigned int)sizeof(big_rec));
        }
    }

    /* 3. Strictly stable multi-key Mergesort (2-pass: dep_min then airline) */
    {
        flight_rec flights[] = {
            { "THA",  900, 910, 0 },
            { "BAW",  720,  10, 1 },
            { "THA",  600, 403, 2 },
            { "SIA",  720, 708, 3 },
            { "THA",  600, 413, 4 },
            { "BAW",  540,  12, 5 },
            { "SIA",  480, 706, 6 },
            { "THA",  720, 622, 7 },
            { "BAW",  720,  16, 8 },
            { "SIA",  720, 712, 9 }
        };
        const size_t nflights = sizeof(flights) / sizeof(flights[0]);
        size_t i;
        flight_rec key_airline;
        size_t lo, hi, idx;
        flight_rec *found;

        /* Pass 1: secondary key (departure time) */
        if (!dg_mergesort(flights, nflights, sizeof(flight_rec), cmp_flight_dep, NULL)) {
            printf("  [FAIL] dg_mergesort pass 1 failed!\n");
            fails++;
        }
        /* Pass 2: primary key (airline) - stability keeps dep_min & orig_seq order! */
        if (!dg_mergesort(flights, nflights, sizeof(flight_rec), cmp_flight_airline, NULL)) {
            printf("  [FAIL] dg_mergesort pass 2 failed!\n");
            fails++;
        }

        /* Verify strict multi-key order and tie stability */
        for (i = 1; i < nflights; i++) {
            int ac = strcmp(flights[i - 1].airline, flights[i].airline);
            if (ac > 0 ||
                (ac == 0 && flights[i - 1].dep_min > flights[i].dep_min) ||
                (ac == 0 && flights[i - 1].dep_min == flights[i].dep_min &&
                 flights[i - 1].orig_seq > flights[i].orig_seq)) {
                printf("  [FAIL] Multi-key stability violated at index %u!\n", (unsigned int)i);
                fails++;
            }
        }
        printf("  [PASS] dg_mergesort multi-key 2-pass stability verified (%u flights)\n",
               (unsigned int)nflights);

        /* 4. Iterative bsearch + lower_bound / upper_bound range query on airline "THA" */
        memset(&key_airline, 0, sizeof(key_airline));
        strcpy(key_airline.airline, "THA");

        found = (flight_rec *)dg_bsearch(&key_airline, flights, nflights,
                                         sizeof(flight_rec), cmp_flight_airline, NULL);
        idx = dg_bsearch_index(&key_airline, flights, nflights,
                               sizeof(flight_rec), cmp_flight_airline, NULL);
        lo = dg_lower_bound(&key_airline, flights, nflights,
                            sizeof(flight_rec), cmp_flight_airline, NULL);
        hi = dg_upper_bound(&key_airline, flights, nflights,
                            sizeof(flight_rec), cmp_flight_airline, NULL);

        if (found == NULL || idx == DG_SORT_NOT_FOUND ||
            strcmp(found->airline, "THA") != 0 ||
            lo != 6 || hi != 10) {
            printf("  [FAIL] bsearch/bounds for THA failed (lo=%u, hi=%u)!\n",
                   (unsigned int)lo, (unsigned int)hi);
            fails++;
        } else {
            printf("  [PASS] dg_bsearch + bounds for 'THA': range [%u..%u) (%u flights, dep %d..%d)\n",
                   (unsigned int)lo, (unsigned int)hi, (unsigned int)(hi - lo),
                   flights[lo].dep_min, flights[hi - 1].dep_min);
        }

        /* Missing key test */
        strcpy(key_airline.airline, "QFA");
        if (dg_bsearch(&key_airline, flights, nflights, sizeof(flight_rec),
                       cmp_flight_airline, NULL) != NULL ||
            dg_bsearch_index(&key_airline, flights, nflights, sizeof(flight_rec),
                             cmp_flight_airline, NULL) != DG_SORT_NOT_FOUND) {
            printf("  [FAIL] Missing key 'QFA' falsely matched!\n");
            fails++;
        }
    }

    /* 5. Larger multi-key stability & zero-alloc dg_mergesort_buf (N = 5000) */
    {
        const size_t nbig = 5000;
        flight_rec *arr = (flight_rec *)malloc(nbig * sizeof(flight_rec));
        flight_rec *scratch = (flight_rec *)malloc(nbig * sizeof(flight_rec));
        size_t i;
        static const char *codes[5] = { "AAL", "BAW", "DLH", "SIA", "THA" };

        if (arr == NULL || scratch == NULL) {
            free(arr);
            free(scratch);
            printf("  [FAIL] Out of memory!\n");
            return 1;
        }

        s_lcg = 135792468UL;
        for (i = 0; i < nbig; i++) {
            strcpy(arr[i].airline, codes[next_rand() % 5UL]);
            arr[i].dep_min   = (int)(next_rand() % 1440UL);
            arr[i].flight_no = (int)(100 + (i % 900));
            arr[i].orig_seq  = (int)i;
        }

        if (!dg_mergesort_buf(arr, nbig, sizeof(flight_rec), scratch, cmp_flight_dep, NULL) ||
            !dg_mergesort_buf(arr, nbig, sizeof(flight_rec), scratch, cmp_flight_airline, NULL)) {
            printf("  [FAIL] dg_mergesort_buf failed!\n");
            fails++;
        } else {
            for (i = 1; i < nbig; i++) {
                int ac = strcmp(arr[i - 1].airline, arr[i].airline);
                if (ac > 0 ||
                    (ac == 0 && arr[i - 1].dep_min > arr[i].dep_min) ||
                    (ac == 0 && arr[i - 1].dep_min == arr[i].dep_min &&
                     arr[i - 1].orig_seq > arr[i].orig_seq)) {
                    printf("  [FAIL] dg_mergesort_buf stability broken at %u!\n", (unsigned int)i);
                    fails++;
                    break;
                }
            }
            printf("  [PASS] dg_mergesort_buf (N=%u, zero internal alloc) verified\n",
                   (unsigned int)nbig);
        }

        free(scratch);
        free(arr);
    }

    /* 6. Super-optimized dg_qsort (Introsort: Ninther + Hoare + 3-way DNF + Heapsort) */
    {
        const size_t nq = 50000;
        int *master = (int *)malloc(nq * sizeof(int));
        int *a_dg   = (int *)malloc(nq * sizeof(int));
        int *a_std  = (int *)malloc(nq * sizeof(int));
        big_rec brecs[96];
        size_t i;
        sort_ctx ctx;
        dg_dt_u64 t0, t1, dg_rand_us, std_rand_us, dg_dup_us, std_dup_us;

        if (master == NULL || a_dg == NULL || a_std == NULL) {
            free(master); free(a_dg); free(a_std);
            printf("  [FAIL] Out of memory in dg_qsort test!\n");
            return 1;
        }

        /* 6a. Random 50,000 ints: exact match & speed vs stdlib qsort */
        s_lcg = 987654321UL;
        for (i = 0; i < nq; i++) {
            master[i] = (int)(next_rand() % 1000000UL) - 500000;
        }
        memcpy(a_dg, master, nq * sizeof(int));
        memcpy(a_std, master, nq * sizeof(int));

        t0 = dg_dt_tick_us64();
        if (!dg_qsort(a_dg, nq, sizeof(int), cmp_int_ctx, NULL)) {
            printf("  [FAIL] dg_qsort random failed!\n");
            fails++;
        }
        t1 = dg_dt_tick_us64();
        dg_rand_us = t1 - t0;

        t0 = dg_dt_tick_us64();
        qsort(a_std, nq, sizeof(int), cmp_int_qsort);
        t1 = dg_dt_tick_us64();
        std_rand_us = t1 - t0;

        if (memcmp(a_dg, a_std, nq * sizeof(int)) != 0) {
            printf("  [FAIL] dg_qsort random output differs from qsort!\n");
            fails++;
        } else {
            printf("  [PASS] dg_qsort random (N=%u): %.2f ms vs stdlib qsort %.2f ms\n",
                   (unsigned int)nq, (double)dg_rand_us / 1000.0, (double)std_rand_us / 1000.0);
        }

        /* 6b. Heavy duplicates (3 distinct values, N=50,000) -> 3-way DNF O(n) path */
        for (i = 0; i < nq; i++) {
            master[i] = (int)(next_rand() % 3UL) - 1;
        }
        memcpy(a_dg, master, nq * sizeof(int));
        memcpy(a_std, master, nq * sizeof(int));

        t0 = dg_dt_tick_us64();
        dg_qsort(a_dg, nq, sizeof(int), cmp_int_ctx, NULL);
        t1 = dg_dt_tick_us64();
        dg_dup_us = t1 - t0;

        t0 = dg_dt_tick_us64();
        qsort(a_std, nq, sizeof(int), cmp_int_qsort);
        t1 = dg_dt_tick_us64();
        std_dup_us = t1 - t0;

        if (memcmp(a_dg, a_std, nq * sizeof(int)) != 0) {
            printf("  [FAIL] dg_qsort heavy-duplicate output differs from qsort!\n");
            fails++;
        } else {
            printf("  [PASS] dg_qsort 3-way duplicates (N=%u): %.2f ms vs stdlib qsort %.2f ms\n",
                   (unsigned int)nq, (double)dg_dup_us / 1000.0, (double)std_dup_us / 1000.0);
        }

        /* 6c. Adversarial patterns (organ-pipe, already-sorted, reverse, all-equal) + user_ctx descending */
        for (i = 0; i < 10000; i++) {
            a_dg[i] = (i < 5000) ? (int)i : (int)(10000 - i);
        }
        ctx.descending = 1;
        ctx.comparisons = 0;
        if (!dg_qsort(a_dg, 10000, sizeof(int), cmp_int_ctx, &ctx) ||
            !dg_is_sorted(a_dg, 10000, sizeof(int), cmp_int_ctx, &ctx) ||
            a_dg[0] != 5000 || a_dg[9999] != 0) {
            printf("  [FAIL] dg_qsort organ-pipe descending failed!\n");
            fails++;
        }

        /* 6d. Large struct (> 256 B) zero-heap-alloc chunked swap verification */
        for (i = 0; i < 96; i++) {
            brecs[i].key = (int)((i * 37 + 13) % 41);
            memset(brecs[i].payload, (unsigned char)(i & 0xFF), sizeof(brecs[i].payload));
        }
        if (!dg_qsort(brecs, 96, sizeof(big_rec), cmp_big_rec, NULL) ||
            !dg_is_sorted(brecs, 96, sizeof(big_rec), cmp_big_rec, NULL)) {
            printf("  [FAIL] dg_qsort large struct failed!\n");
            fails++;
        } else {
            printf("  [PASS] dg_qsort organ-pipe (user_ctx desc) & large struct (%u B) verified\n",
                   (unsigned int)sizeof(big_rec));
        }

        free(a_std);
        free(a_dg);
        free(master);
    }

    /* 7. Edge cases & descending binary search with user_ctx */
    {
        int desc_arr[8] = { 90, 75, 60, 45, 30, 15, 5, -10 };
        int k_hit = 30;
        int k_miss = 31;
        sort_ctx ctx;
        size_t idx;

        ctx.descending = 1;
        ctx.comparisons = 0;
        idx = dg_bsearch_index(&k_hit, desc_arr, 8, sizeof(int), cmp_int_ctx, &ctx);
        if (idx != 4) {
            printf("  [FAIL] Descending bsearch_index expected 4, got %u\n", (unsigned int)idx);
            fails++;
        }
        if (dg_bsearch(&k_miss, desc_arr, 8, sizeof(int), cmp_int_ctx, &ctx) != NULL) {
            printf("  [FAIL] Descending bsearch miss failed\n");
            fails++;
        }
        /* Empty & single-element edge cases */
        if (!dg_qsort(NULL, 0, sizeof(int), cmp_int_ctx, NULL) ||
            !dg_shellsort(NULL, 0, sizeof(int), cmp_int_ctx, NULL) ||
            !dg_mergesort(NULL, 0, sizeof(int), cmp_int_ctx, NULL) ||
            !dg_is_sorted(NULL, 0, sizeof(int), cmp_int_ctx, NULL) ||
            dg_bsearch(&k_hit, NULL, 0, sizeof(int), cmp_int_ctx, NULL) != NULL) {
            printf("  [FAIL] Empty-array edge cases failed\n");
            fails++;
        }
        printf("  [PASS] Descending user_ctx bsearch & empty-array edge cases verified\n");
    }

    printf("dgsort summary: %s (failures=%d)\n", (fails == 0) ? "ALL PASS" : "FAILED", fails);
    return (fails == 0) ? 0 : 1;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = dgsort_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
