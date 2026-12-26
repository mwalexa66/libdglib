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
 * @file sample_dgalloc.c
 * @brief Verification & Valgrind test suite for the zero-overhead pluggable
 *        global allocator (@c dgalloc.h / @c dgalloc.c).
 *
 * Demonstrates and verifies:
 *  1. Default C RTL function pointers installed in ::g_dg_alloc (automatic via
 *     @c DllMain / @c .so constructor, or via dg_alloc_init() for static builds).
 *  2. Zero-overhead direct dispatch: custom tracking hooks installed via
 *     dg_alloc_set_hooks() intercept every allocation across intrusive
 *     containers (@c avl), slab pools (@c sbuf, @c sbuf_w, @c parray),
 *     @c dgstr, @c json, and @c regexp_w with exact 0-leak balance after
 *     dglib_shutdown().
 *  3. Struct-based installation via dg_alloc_set() and RTL restoration via
 *     dg_alloc_set(NULL) and dg_alloc_reset().
 */

#include "libdglib.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long g_tr_mallocs  = 0;
static unsigned long g_tr_callocs  = 0;
static unsigned long g_tr_reallocs = 0;
static unsigned long g_tr_frees    = 0;
static long          g_tr_live     = 0;

static void tr_reset_stats(void)
{
    g_tr_mallocs  = 0;
    g_tr_callocs  = 0;
    g_tr_reallocs = 0;
    g_tr_frees    = 0;
    g_tr_live     = 0;
}

static void *tr_malloc(size_t size)
{
    void *p = malloc(size);
    if (p != NULL) {
        g_tr_mallocs++;
        g_tr_live++;
    }
    return p;
}

static void *tr_calloc(size_t nmemb, size_t size)
{
    void *p = calloc(nmemb, size);
    if (p != NULL) {
        g_tr_callocs++;
        g_tr_live++;
    }
    return p;
}

static void *tr_realloc(void *ptr, size_t size)
{
    void *p;
    if (size == 0) {
        if (ptr != NULL) {
            g_tr_frees++;
            g_tr_live--;
            free(ptr);
        }
        return NULL;
    }
    p = realloc(ptr, size);
    if (p != NULL) {
        g_tr_reallocs++;
        if (ptr == NULL) {
            g_tr_live++;
        }
    }
    return p;
}

static void tr_free(void *ptr)
{
    if (ptr != NULL) {
        g_tr_frees++;
        g_tr_live--;
        free(ptr);
    }
}

static int al_int_cmp(const void *a, const void *b, void *user_ctx)
{
    int va = *(const int *)a;
    int vb = *(const int *)b;
    (void)user_ctx;
    return (va < vb) ? -1 : (va > vb) ? 1 : 0;
}

static int al_check(int cond, const char *msg, int *failures)
{
    if (!cond) {
        fprintf(stderr, "[FAIL] %s\n", msg);
        (*failures)++;
        return 0;
    }
    return 1;
}

int dgalloc_test(int argc, char *argv[])
{
    int failures = 0;
    int prev;
    dg_allocator cur;
    dg_dt_u64 t0_us = dg_dt_tick_us64();
    dg_dt_u64 dt_us;

    (void)argc;
    (void)argv;

    printf("============================================================\n");
    printf(" dgalloc - Zero-Overhead Global Custom Allocator Test Suite\n");
    printf("   %s %s\n", libdglib_getname(NULL), libdglib_getversion(NULL));
    printf("============================================================\n\n");

    /* Ensure any pre-existing library pools are drained before swapping allocators */
    dglib_shutdown();
    dg_alloc_reset();

    /* 1. Default C RTL direct pointers via dg_alloc_get() */
    prev = failures;
    {
        unsigned char *p;
        size_t i;
        int all_zero = 1;

        al_check(dg_alloc_is_custom() == 0, "default allocator is RTL", &failures);
        dg_alloc_get(&cur);
        al_check(cur.malloc_fn != NULL && cur.calloc_fn != NULL &&
                 cur.realloc_fn != NULL && cur.free_fn != NULL,
                 "dg_alloc_get returns 4 non-NULL RTL function pointers", &failures);

        p = (unsigned char *)cur.calloc_fn(32, 1);
        al_check(p != NULL, "direct RTL calloc_fn non-null", &failures);
        if (p != NULL) {
            for (i = 0; i < 32; i++) {
                if (p[i] != 0) all_zero = 0;
            }
            al_check(all_zero == 1, "direct RTL calloc_fn zeroed", &failures);
            p = (unsigned char *)cur.realloc_fn(p, 128);
            al_check(p != NULL, "direct RTL realloc_fn grow", &failures);
            cur.free_fn(p);
        }
        cur.free_fn(NULL);
    }
    printf("[1] Default direct RTL pointers         : %s\n",
           (failures == prev) ? "PASS" : "FAIL");

    /* 2. Custom 4-hook tracking allocator across intrusive, slab & parser modules */
    prev = failures;
    {
        avltree *tree;
        int *av;
        sbuf *sb;
        sbuf_w *sbw;
        char *dup;
        wchar_t *wdup;
        char *cent;
        parray *pa;
        dom_tree *jdoc;
        dg_regexp_w *rew;
        dg_regexp_match_w m;
        int vals[4];
        int i;

        tr_reset_stats();
        dg_alloc_set_hooks(tr_malloc, tr_calloc, tr_realloc, tr_free);
        al_check(dg_alloc_is_custom() == 1, "dg_alloc_is_custom == 1", &failures);

        /* Exercise intrusive AVL tree (avl_newnode calls g_dg_alloc.calloc_fn directly) */
        tree = avl_init(al_int_cmp);
        for (i = 0; i < 4; i++) {
            av = (int *)avl_newnode(sizeof(int));
            if (av != NULL) {
                *av = (i + 1) * 100;
                (void)avl_insert(tree, av);
            }
        }
        al_check(tree != NULL && avl_size(tree) == 4, "intrusive avl via direct g_dg_alloc", &failures);

        /* Exercise sbuf (slab pool + heap promotion) */
        sb = sbuf_from_cstr("dgalloc");
        al_check(sb != NULL && sbuf_reserve(sb, 512) == 0, "sbuf via direct g_dg_alloc", &failures);
        al_check(sbuf_center(sb, 15) == 0, "sbuf_center via direct g_dg_alloc", &failures);

        /* Exercise sbuf_w (wide slab pool + UTF-8 bridge) */
        sbw = sbuf_from_utf8_w("VTBS-VTSP");
        al_check(sbw != NULL && sbuf_right_justify_w(sbw, 16) == 0, "sbuf_w via direct g_dg_alloc", &failures);

        /* Exercise dgstr narrow + wide */
        dup  = dg_strdup("hello");
        wdup = dg_strdup_w(L"world");
        cent = dg_strcenter("DG", 8);
        al_check(dup != NULL && wdup != NULL && cent != NULL, "dgstr via direct g_dg_alloc", &failures);

        /* Exercise parray */
        pa = parray_init(NULL, PARRAY_DUP_ACCEPT);
        for (i = 0; i < 4; i++) {
            vals[i] = i * 10;
            (void)parray_add(pa, &vals[i], NULL);
        }
        al_check(pa != NULL && parray_count(pa) == 4, "parray via direct g_dg_alloc", &failures);

        /* Exercise json DOM parser */
        {
            const char *jsrc = "{\"name\":\"libdglib\",\"ver\":\"1.3.0.5\",\"ok\":true}";
            jdoc = json_parse_str(jsrc, strlen(jsrc), JSON_ENC_UTF8, NULL);
        }
        al_check(jdoc != NULL, "json_parse_str via direct g_dg_alloc", &failures);

        /* Exercise regexp_w */
        rew = dg_regcompile_w(L"(?<icao>[A-Z]{4})", 0, NULL);
        al_check(rew != NULL && dg_regsearch_cstr_w(rew, L"Airport VTBS", &m) == 1,
                 "regexp_w via direct g_dg_alloc", &failures);

        /* Tear down everything cleanly */
        dg_regfree_w(rew);
        json_kill(jdoc);
        parray_kill(pa, NULL, NULL);
        dg_strfree(cent);
        dg_strfree_w(wdup);
        dg_strfree(dup);
        sbuf_kill_w(sbw);
        sbuf_kill(sb);
        avl_kill(tree, avl_freenode_cb, NULL);
        dglib_shutdown();

        al_check(g_tr_mallocs > 0 && g_tr_callocs > 0,
                 "custom allocator observed both malloc_fn and calloc_fn", &failures);
        al_check(g_tr_live == 0,
                 "exact 0 live blocks after dglib_shutdown()", &failures);
        printf("[2] Intrusive/slab/parser tracking      : %s (mallocs=%lu, callocs=%lu, reallocs=%lu, frees=%lu, live=%ld)\n",
               (failures == prev) ? "PASS" : "FAIL",
               g_tr_mallocs, g_tr_callocs, g_tr_reallocs, g_tr_frees, g_tr_live);
    }

    /* 3. dg_alloc_set(&cfg), dg_alloc_set(NULL) & dg_alloc_reset() */
    prev = failures;
    {
        dg_allocator cfg;
        void *p;

        tr_reset_stats();
        cfg.malloc_fn  = tr_malloc;
        cfg.calloc_fn  = tr_calloc;
        cfg.realloc_fn = tr_realloc;
        cfg.free_fn    = tr_free;
        dg_alloc_set(&cfg);
        al_check(dg_alloc_is_custom() == 1, "dg_alloc_set(&cfg) active", &failures);

        dg_alloc_get(&cur);
        al_check(cur.malloc_fn == tr_malloc && cur.calloc_fn == tr_calloc &&
                 cur.realloc_fn == tr_realloc && cur.free_fn == tr_free,
                 "dg_alloc_get returns exact installed pointers", &failures);

        p = cur.realloc_fn(NULL, 32);
        al_check(p != NULL && g_tr_live == 1, "realloc_fn(NULL, 32)", &failures);
        p = cur.realloc_fn(p, 0);
        al_check(p == NULL && g_tr_live == 0, "realloc_fn(p, 0) frees cleanly", &failures);

        dg_alloc_set(NULL);
        al_check(dg_alloc_is_custom() == 0, "dg_alloc_set(NULL) restores RTL", &failures);

        dg_alloc_set(&cfg);
        dg_alloc_reset();
        al_check(dg_alloc_is_custom() == 0, "dg_alloc_reset() restores RTL", &failures);
    }
    printf("[3] dg_alloc_set / NULL / reset         : %s\n",
           (failures == prev) ? "PASS" : "FAIL");

    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\ndgalloc_test: %s (%d failures, %.3f ms)\n",
           (failures == 0) ? "ALL PASSED" : "FAILED",
           failures, (double)dt_us / 1000.0);
    return (failures == 0) ? 0 : 1;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = dgalloc_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
