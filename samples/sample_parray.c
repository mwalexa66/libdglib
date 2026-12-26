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
 * @file sample_parray.c
 * @brief Beginner sample demonstrating the auto-growable/auto-shrinkable
 *        pointer array (@c parray.c) in both standard heap (unpooled) mode and
 *        tiered slab-pool mode, with a side-by-side benchmark.
 *
 * Walkthrough:
 *  1. **Part 1 (Unpooled Functional Walkthrough)**: loads strings from
 *     @c argv[1] (e.g. @c sample_guids.txt) via @c dgfilemap into an unpooled
 *     @c parray, exercising unsorted operations (parray_add(), parray_insert(),
 *     parray_set(), parray_swap(), parray_reverse(), parray_shuffle(),
 *     parray_sort_by(), parray_foreach()), Delphi @c TStringList sorted mode
 *     (parray_set_sorted(), duplicate rejection via @c PARRAY_DUP_ERROR,
 *     parray_bsearch(), parray_remove(), parray_delete(), parray_pop()), and
 *     @c arr->user_ctx forwarding into comparators and destructors.
 *  2. **Part 2 (Unpooled Benchmark)**: times 600 short-lived heap-backed
 *     arrays through grow, QuickSort, binary search, auto-shrink, and kill.
 *  3. **Part 3 (Pooled Functional Walkthrough & Live Migration)**: demonstrates
 *     parray_init_pooled(), parray_is_pooled(), and seamless runtime migration
 *     between pool and heap via parray_use_pool().
 *  4. **Part 4 (Pooled Benchmark & Summary)**: runs the exact same 600-array
 *     workload with parray_init_pooled(), compares timings against unpooled,
 *     and releases internal pool slabs via parray_pool_shutdown().
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_parray.c ../lib/libdglib_static.a -lm -o sample_parray.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_parray.c ../src/parray.c ../src/dgfilemap.c \
 *       ../src/dgstr.c ../src/dgdatetime.c -lm -o ./sample_parray
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_parray sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PARRAY_BENCH_ARRAYS 600
#define PARRAY_BENCH_ITEMS  64

typedef struct parray_demo_ctx {
    size_t cmp_calls;
    size_t free_calls;
} parray_demo_ctx;

static int cmp_cstr_asc(const void *a, const void *b, void *user_ctx)
{
    parray_demo_ctx *ctx = (parray_demo_ctx *)user_ctx;
    if (ctx != NULL) {
        ctx->cmp_calls++;
    }
    return dg_strcasecmp((const char *)a, (const char *)b);
}

static int cmp_cstr_desc(const void *a, const void *b, void *user_ctx)
{
    return -cmp_cstr_asc(a, b, user_ctx);
}

static int cmp_int_ptr(const void *a, const void *b, void *user_ctx)
{
    int va = *(const int *)a;
    int vb = *(const int *)b;
    (void)user_ctx;
    return (va > vb) - (va < vb);
}

static void free_str_cb(void *item, void *user_ctx)
{
    parray_demo_ctx *ctx = (parray_demo_ctx *)user_ctx;
    if (ctx != NULL) {
        ctx->free_calls++;
    }
    dg_strfree(item);
}

static int visit_print_item(size_t index, void *item, void *user_ctx)
{
    size_t *printed = (size_t *)user_ctx;
    if (printed != NULL) {
        (*printed)++;
    }
    printf("  [%lu] %s\n", (unsigned long)index, (const char *)item);
    return 0;
}

/* Load labels from optional GUID file (or fallback sample strings) into arr */
static int load_sample_strings(parray *arr, const char *filename)
{
    static const char *fallback[] = {
        "Delta", "Alpha", "Foxtrot", "Charlie", "Bravo", "Echo", "Golf"
    };
    dg_filemap *fm;
    char stack_buf[1024];
    size_t i;

    if (filename == NULL || filename[0] == '\0') {
        for (i = 0; i < sizeof(fallback) / sizeof(fallback[0]); i++) {
            char *dup = dg_strdup(fallback[i]);
            if (dup == NULL || parray_add(arr, dup, NULL) != PARRAY_OK) {
                dg_strfree(dup);
                return -1;
            }
        }
        return 0;
    }

    fm = dg_mopen(filename);
    if (fm == NULL) {
        fprintf(stderr, "Error: cannot open/map file '%s'\n", filename);
        return -1;
    }

    while (!dg_meof(fm)) {
        const unsigned char *ptr = dg_mptr(fm);
        size_t rem = dg_mremaining(fm);
        const unsigned char *nl = (const unsigned char *)memchr(ptr, '\n', rem);
        size_t line_len = (nl != NULL) ? (size_t)(nl - ptr) : rem;
        size_t advance  = (nl != NULL) ? (line_len + 1) : rem;
        char *line_buf;
        int heap_tmp = 0;
        char *saveptr = NULL;
        char *val_tok;

        if (line_len > 0 && ptr[line_len - 1] == '\r') {
            line_len--;
        }
        if (line_len < sizeof(stack_buf)) {
            if (line_len > 0) {
                memcpy(stack_buf, ptr, line_len);
            }
            stack_buf[line_len] = '\0';
            line_buf = stack_buf;
        } else {
            line_buf = dg_strndup((const char *)ptr, line_len);
            if (line_buf == NULL) {
                dg_mclose(fm);
                return -1;
            }
            heap_tmp = 1;
        }

        dg_strtrim(line_buf);
        val_tok = dg_strtok_r(line_buf, " \t", &saveptr);
        if (val_tok != NULL && val_tok[0] != '\0') {
            char *dup = dg_strdup(val_tok);
            if (dup == NULL || parray_add(arr, dup, NULL) != PARRAY_OK) {
                dg_strfree(dup);
                if (heap_tmp) {
                    dg_strfree(line_buf);
                }
                dg_mclose(fm);
                return -1;
            }
        }

        if (heap_tmp) {
            dg_strfree(line_buf);
        }
        if (dg_mskip(fm, advance) != 0) {
            break;
        }
    }

    dg_mclose(fm);
    return 0;
}

/* Part 1: Full functional walkthrough on an unpooled (heap) parray */
static int demo_unpooled_walkthrough(const char *filename)
{
    parray *arr;
    parray_demo_ctx ctx;
    char *extra;
    char *dup_probe;
    void *old_item = NULL;
    void *removed;
    size_t idx = 0;
    size_t printed = 0;
    int rc;

    memset(&ctx, 0, sizeof(ctx));
    printf("=== Part 1: Unpooled (Heap) parray Walkthrough ===\n");

    arr = parray_init(cmp_cstr_asc, PARRAY_DUP_ACCEPT);
    if (arr == NULL) {
        return -1;
    }
    arr->user_ctx = &ctx;

    if (load_sample_strings(arr, filename) != 0) {
        parray_kill(arr, free_str_cb, &ctx);
        return -1;
    }

    printf("Loaded %lu items (cap=%lu, is_pooled=%d, is_sorted=%d).\n",
           (unsigned long)parray_count(arr),
           (unsigned long)parray_capacity(arr),
           parray_is_pooled(arr),
           parray_is_sorted(arr));

    /* Unsorted operations: insert, set, swap, reverse, shuffle, sort_by */
    extra = dg_strdup("_InsertedHead");
    if (extra != NULL) {
        (void)parray_insert(arr, 0, extra);
    }
    extra = dg_strdup("_ReplacedHead");
    if (extra != NULL && parray_set(arr, 0, extra, &old_item) == PARRAY_OK) {
        dg_strfree(old_item);
    }
    if (parray_count(arr) >= 2) {
        (void)parray_swap(arr, 0, 1);
    }
    (void)parray_reverse(arr);
    parray_seed(1989UL);
    (void)parray_shuffle(arr);
    (void)parray_sort_by(arr, cmp_cstr_desc, &ctx);
    printf("Unsorted sort_by(desc): first=\"%s\", last=\"%s\"\n",
           (const char *)parray_first(arr),
           (const char *)parray_last(arr));

    /* Switch to Delphi TStringList-style sorted mode with strict duplicate error */
    (void)parray_set_dupes(arr, PARRAY_DUP_ERROR);
    (void)parray_set_sorted(arr, 1);
    printf("\nSwitched to sorted mode (is_sorted=%d, dupes=%d):\n",
           parray_is_sorted(arr), (int)parray_get_dupes(arr));
    (void)parray_foreach(arr, visit_print_item, &printed);

    /* Guard against unsorted-only mutation while sorted */
    rc = parray_reverse(arr);
    printf("parray_reverse() while sorted -> %d (expected PARRAY_ESORTED=%d)\n",
           rc, PARRAY_ESORTED);

    /* Test duplicate rejection (PARRAY_EDUP leaves ownership with caller) */
    if (parray_count(arr) > 0) {
        dup_probe = dg_strdup((const char *)parray_first(arr));
        if (dup_probe != NULL) {
            rc = parray_add(arr, dup_probe, &idx);
            printf("Duplicate parray_add(\"%s\") -> %d (PARRAY_EDUP=%d, existing idx=%lu)\n",
                   dup_probe, rc, PARRAY_EDUP, (unsigned long)idx);
            if (rc == PARRAY_EDUP) {
                dg_strfree(dup_probe);
            }
        }
    }

    /* Binary search, remove, delete, pop, shrink_to_fit */
    if (parray_count(arr) > 2) {
        const char *target = (const char *)parray_get(arr, 1);
        rc = parray_bsearch(arr, target, &idx);
        printf("parray_bsearch(\"%s\") -> found=%d at idx=%lu\n",
               target, rc, (unsigned long)idx);

        removed = parray_remove(arr, target);
        dg_strfree(removed);
        removed = parray_pop(arr);
        dg_strfree(removed);
    }

    (void)parray_reserve(arr, 32);
    printf("After reserve(32): count=%lu, cap=%lu",
           (unsigned long)parray_count(arr), (unsigned long)parray_capacity(arr));
    (void)parray_shrink_to_fit(arr);
    printf(" -> after shrink_to_fit: cap=%lu\n",
           (unsigned long)parray_capacity(arr));

    parray_clear(arr, free_str_cb, &ctx);
    printf("After parray_clear(): is_empty=%d | user_ctx: cmp_calls=%lu, free_calls=%lu\n\n",
           parray_is_empty(arr),
           (unsigned long)ctx.cmp_calls,
           (unsigned long)ctx.free_calls);

    parray_kill(arr, NULL, NULL);
    return 0;
}

/* Part 3: Pooled parray walkthrough + live pool/heap migration */
static int demo_pooled_walkthrough(void)
{
    parray *arr;
    int vals[8];
    size_t i;
    size_t idx = 0;
    int probe = 30;
    int found;

    printf("=== Part 3: Pooled parray Walkthrough & Live Pool Migration ===\n");
    arr = parray_init_pooled(cmp_int_ptr, PARRAY_DUP_IGNORE);
    if (arr == NULL) {
        return -1;
    }

    for (i = 0; i < 8; i++) {
        vals[i] = (int)((8 - i) * 10); /* 80, 70, ..., 10 */
        (void)parray_add(arr, &vals[i], NULL);
    }
    (void)parray_set_sorted(arr, 1);
    printf("Pooled array created: count=%lu, cap=%lu, is_pooled=%d, first=%d, last=%d\n",
           (unsigned long)parray_count(arr),
           (unsigned long)parray_capacity(arr),
           parray_is_pooled(arr),
           *(int *)parray_first(arr),
           *(int *)parray_last(arr));

    /* Live migration: pool -> heap -> pool with zero data loss */
    (void)parray_use_pool(arr, 0);
    found = parray_bsearch(arr, &probe, &idx);
    printf("Migrated to heap    : is_pooled=%d, bsearch(30)=%d (idx=%lu)\n",
           parray_is_pooled(arr), found, (unsigned long)idx);

    (void)parray_use_pool(arr, 1);
    printf("Migrated to pool    : is_pooled=%d, data[0]=%d, data[count-1]=%d\n\n",
           parray_is_pooled(arr),
           *(int *)parray_data(arr)[0],
           *(int *)parray_data(arr)[parray_count(arr) - 1]);

    parray_kill(arr, NULL, NULL);
    return 0;
}

/* Shared benchmark kernel for unpooled vs pooled comparison */
static int run_parray_benchmark(int use_pool, double *out_ms, dg_dt_u64 *out_tick_ms)
{
    int keys[PARRAY_BENCH_ITEMS];
    size_t a;
    size_t i;
    size_t idx = 0;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    volatile size_t sink = 0;

    for (i = 0; i < PARRAY_BENCH_ITEMS; i++) {
        keys[i] = (int)(((i * 37) + 13) % PARRAY_BENCH_ITEMS);
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    for (a = 0; a < PARRAY_BENCH_ARRAYS; a++) {
        parray *arr = use_pool
            ? parray_init_pooled(cmp_int_ptr, PARRAY_DUP_ACCEPT)
            : parray_init(cmp_int_ptr, PARRAY_DUP_ACCEPT);
        if (arr == NULL) {
            return -1;
        }
        parray_set_auto_shrink(arr, 1);

        for (i = 0; i < PARRAY_BENCH_ITEMS; i++) {
            if (parray_add(arr, &keys[i], NULL) != PARRAY_OK) {
                parray_kill(arr, NULL, NULL);
                return -1;
            }
        }

        (void)parray_set_sorted(arr, 1);
        for (i = 0; i < PARRAY_BENCH_ITEMS; i += 4) {
            if (parray_bsearch(arr, &keys[i], &idx) == 1) {
                sink += idx;
            }
        }

        /* Pop 75% to exercise auto-shrinking before destruction */
        for (i = 0; i < (PARRAY_BENCH_ITEMS * 3) / 4; i++) {
            (void)parray_pop(arr);
        }

        parray_kill(arr, NULL, NULL);
    }

    *out_tick_ms = dg_dt_tick_count64() - t0_ms;
    *out_ms = (double)(dg_dt_tick_us64() - t0_us) / 1000.0;
    (void)sink;
    return 0;
}

int parray_test(int argc, char *argv[])
{
    const char *opt_file = (argc >= 2) ? argv[1] : NULL;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    double ms_unpooled = 0.0;
    double ms_pooled = 0.0;
    dg_dt_u64 tick_unpooled = 0;
    dg_dt_u64 tick_pooled = 0;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (demo_unpooled_walkthrough(opt_file) != 0) {
        rc = -1;
    }

    if (rc == 0) {
        printf("=== Part 2: Unpooled Benchmark (%d short-lived arrays x %d items) ===\n",
               PARRAY_BENCH_ARRAYS, PARRAY_BENCH_ITEMS);
        if (run_parray_benchmark(0, &ms_unpooled, &tick_unpooled) != 0) {
            rc = -1;
        } else {
            printf("  Unpooled (malloc/realloc/free): %.3f ms (%lu ms tick)\n\n",
                   ms_unpooled, (unsigned long)tick_unpooled);
        }
    }

    if (rc == 0 && demo_pooled_walkthrough() != 0) {
        rc = -1;
    }

    if (rc == 0) {
        printf("=== Part 4: Pooled Benchmark (%d short-lived arrays x %d items) ===\n",
               PARRAY_BENCH_ARRAYS, PARRAY_BENCH_ITEMS);
        if (run_parray_benchmark(1, &ms_pooled, &tick_pooled) != 0) {
            rc = -1;
        } else {
            printf("  Pooled   (tiered slab pool)   : %.3f ms (%lu ms tick)\n",
                   ms_pooled, (unsigned long)tick_pooled);
            if (ms_pooled > 0.0) {
                printf("  Speedup  (unpooled / pooled)  : %.2fx\n",
                       ms_unpooled / ms_pooled);
            }
        }
    }

    /* Release all internal parray slab pool chunks cleanly (0 Valgrind leaks) */
    parray_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] parray_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return parray_test(argc, argv);
}
#endif
