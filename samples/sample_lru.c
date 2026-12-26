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
 * @file sample_lru.c
 * @brief Beginner tutorial & benchmark for the O(1) bounded LRU cache.
 *
 * Demonstrates:
 *  - Part 1: String-keyed LRU cache walkthrough (capacity 4): automatic O(1)
 *            tail eviction with @c on_evict callback, @c user_ctx destructor
 *            telemetry, MRU/LRU iteration, @c lru_get(), @c lru_get_found()
 *            with cached NULL values, non-mutating @c lru_peek() /
 *            @c lru_contains(), @c lru_touch(), in-place updates with
 *            @c old_value capture, @c lru_extract(), @c lru_delete(),
 *            @c lru_resize(), @c lru_evict_n(), @c lru_get_stats(), and
 *            warm-pool @c lru_clear().
 *  - Part 2: 80/20 hot/cold workload benchmark (100,000 ops on a 256-slot
 *            integer-keyed cache) measuring ops/sec, hit rate, evictions, and
 *            zero-fragmentation @c mpool slot recycling.
 *
 * Usage:
 *   sample_lru [sample_guids.txt]
 *   (Uses built-in sample entries when no file path is provided.)
 */

#include "libdglib.h"
#include "lru.h"
#include "dgfilemap.h"
#include "dgstr.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LRU_BENCH_CAP     256
#define LRU_BENCH_HOT     200
#define LRU_BENCH_COLD    2048
#define LRU_BENCH_OPS     100000UL

/* --------------------------------------------------------------------------
 * Context structs for user_ctx and on_evict telemetry
 * -------------------------------------------------------------------------- */

typedef struct lru_demo_ctx {
    size_t free_calls;
    size_t evict_calls;
    int verbose_evict;
} lru_demo_ctx;

static void free_str_cb(void *ptr, void *user_ctx)
{
    lru_demo_ctx *ctx = (lru_demo_ctx *)user_ctx;

    if (ctx != NULL) {
        ctx->free_calls++;
    }
    dg_strfree((char *)ptr);
}

static void on_evict_cb(void *key, void *value, void *user_ctx)
{
    lru_demo_ctx *ctx = (lru_demo_ctx *)user_ctx;

    if (ctx != NULL) {
        ctx->evict_calls++;
        if (ctx->verbose_evict) {
            printf("    [evict #%lu] key=\"%s\", val=\"%s\"\n",
                   (unsigned long)ctx->evict_calls,
                   key != NULL ? (const char *)key : "(null)",
                   value != NULL ? (const char *)value : "(null)");
        }
    }
}

static int visit_print_entry(void *key, void *value, size_t hits, void *user_ctx)
{
    size_t *rank = (size_t *)user_ctx;

    (*rank)++;
    printf("    #%lu  %-20s -> %-18s (hits=%lu)\n",
           (unsigned long)(*rank),
           key != NULL ? (const char *)key : "(null)",
           value != NULL ? (const char *)value : "(null)",
           (unsigned long)hits);
    return 0;
}

/* Parse optional sample_guids.txt lines ("value {GUID}") into cache */
static size_t load_guids_into_lru(lru *cache, const char *path)
{
    dg_filemap *fm;
    size_t loaded = 0;
    const unsigned char *p;
    const unsigned char *end;

    fm = dg_mopen(path);
    if (fm == NULL) {
        return 0;
    }
    p = fm->data;
    end = fm->data + fm->size;

    while (p < end) {
        const unsigned char *line_start = p;
        const unsigned char *line_end;
        const unsigned char *sep;
        size_t val_len;
        size_t key_len;
        char *val_str;
        char *key_str;

        while (p < end && *p != '\n' && *p != '\r') {
            p++;
        }
        line_end = p;
        while (p < end && (*p == '\n' || *p == '\r')) {
            p++;
        }

        if (line_end == line_start) {
            continue;
        }

        /* Find first whitespace separating name and {GUID} */
        sep = line_start;
        while (sep < line_end && *sep != ' ' && *sep != '\t') {
            sep++;
        }
        val_len = (size_t)(sep - line_start);
        while (sep < line_end && (*sep == ' ' || *sep == '\t')) {
            sep++;
        }
        if (val_len == 0 || sep >= line_end) {
            continue;
        }

        /* Strip optional curly braces from GUID */
        if (*sep == '{') {
            sep++;
        }
        if (line_end > sep && *(line_end - 1) == '}') {
            line_end--;
        }
        key_len = (size_t)(line_end - sep);
        if (key_len == 0) {
            continue;
        }

        /* Keep key readable in output (shortened GUID prefix if > 16 chars) */
        if (key_len > 16) {
            key_len = 16;
        }

        key_str = dg_strndup((const char *)sep, key_len);
        val_str = dg_strndup((const char *)line_start, val_len);
        if (key_str == NULL || val_str == NULL) {
            dg_strfree(key_str);
            dg_strfree(val_str);
            break;
        }
        printf("  lru_put(\"%s\" -> \"%s\")\n", key_str, val_str);
        if (lru_put(cache, key_str, val_str, NULL) < 0) {
            dg_strfree(key_str);
            dg_strfree(val_str);
            break;
        }
        loaded++;
        if (loaded >= 7) {
            break;
        }
    }

    dg_mclose(fm);
    return loaded;
}

/* --------------------------------------------------------------------------
 * Part 1: Bounded String-Keyed LRU Walkthrough
 * -------------------------------------------------------------------------- */

static int demo_lru_walkthrough(const char *opt_file)
{
    static const char *defaults[][2] = {
        { "VTBS", "Suvarnabhumi" },
        { "VTSP", "Phuket" },
        { "VTSB", "Surat Thani" },
        { "VTCC", "Chiang Mai" },
        { "VTBD", "Don Mueang" },
        { "VTSG", "Krabi" },
        { "VTSM", "Samui" }
    };
    lru *cache;
    lru_demo_ctx ctx;
    lru_stats st;
    size_t loaded = 0;
    size_t i;
    size_t rank;
    void *val;
    void *old_val = NULL;
    void *ext_key = NULL;
    void *ext_val = NULL;
    char *mru_probe;
    char *lru_probe;
    int found;

    printf("=== Part 1: Bounded O(1) LRU Cache Walkthrough (capacity=4) ===\n");
    memset(&ctx, 0, sizeof(ctx));
    ctx.verbose_evict = 1;

    /* NULL hash/cmp defaults to hash_pjw64 + strcmp for NUL-terminated C strings */
    cache = lru_init(4, NULL, NULL, free_str_cb, free_str_cb);
    if (cache == NULL) {
        return -1;
    }
    cache->user_ctx = &ctx;
    lru_set_evict_cb(cache, on_evict_cb, &ctx);

    if (opt_file != NULL) {
        loaded = load_guids_into_lru(cache, opt_file);
    }
    if (loaded == 0) {
        for (i = 0; i < sizeof(defaults) / sizeof(defaults[0]); i++) {
            char *k = dg_strdup(defaults[i][0]);
            char *v = dg_strdup(defaults[i][1]);
            printf("  lru_put(\"%s\" -> \"%s\")\n", k, v);
            (void)lru_put(cache, k, v, NULL);
            loaded++;
        }
    }

    printf("\nAfter %lu puts into cap=4 cache (size=%lu, is_full=%d):\n",
           (unsigned long)loaded, (unsigned long)lru_size(cache), lru_is_full(cache));
    printf("  MRU -> LRU order:\n");
    rank = 0;
    (void)lru_foreach_mru(cache, visit_print_entry, &rank);

    /* Grab copies of current LRU tail and MRU head keys for lookup/promotion tests */
    lru_probe = dg_strdup((const char *)lru_lru_key(cache));
    mru_probe = dg_strdup((const char *)lru_mru_key(cache));

    /* Non-mutating peek/contains does NOT alter recency or hit/miss stats */
    printf("\nNon-mutating peek(\"%s\") = \"%s\" | contains=%d (LRU key still \"%s\")\n",
           lru_probe, (const char *)lru_peek(cache, lru_probe),
           lru_contains(cache, lru_probe), (const char *)lru_lru_key(cache));

    /* lru_get() on the oldest key promotes it all the way to MRU! */
    val = lru_get(cache, lru_probe);
    printf("lru_get(\"%s\") HIT -> \"%s\" (promoted to MRU: \"%s\", new LRU: \"%s\")\n",
           lru_probe, (const char *)val,
           (const char *)lru_mru_key(cache), (const char *)lru_lru_key(cache));

    /* Miss test */
    val = lru_get(cache, "NON_EXISTENT_KEY");
    printf("lru_get(\"NON_EXISTENT_KEY\") -> %s\n", val == NULL ? "MISS (NULL)" : "HIT");

    /* lru_touch() promotes without reading value */
    (void)lru_touch(cache, (const char *)lru_lru_key(cache));
    printf("After lru_touch(oldest) -> new MRU=\"%s\"\n", (const char *)lru_mru_key(cache));

    /* In-place update capturing old_value instead of auto-freeing it */
    {
        char *dup_k = dg_strdup(mru_probe);
        char *new_v = dg_strdup("UPDATED_VALUE");
        int upd = lru_put(cache, dup_k, new_v, &old_val);
        printf("In-place lru_put(\"%s\", \"UPDATED_VALUE\") -> rc=%d (1=updated), captured old=\"%s\"\n",
               mru_probe, upd, old_val != NULL ? (const char *)old_val : "(null)");
        dg_strfree((char *)old_val);
    }

    /* Cached NULL value disambiguation via lru_get_found() */
    (void)lru_put(cache, dg_strdup("NULL_SLOT"), NULL, NULL);
    val = (void *)1;
    found = lru_get_found(cache, "NULL_SLOT", &val);
    printf("lru_get_found(\"NULL_SLOT\") -> found=%d, val=%s\n",
           found, val == NULL ? "NULL (cached)" : "NON-NULL");

    /* lru_extract() transfers ownership back to caller without calling free_key/free_val */
    ext_val = lru_extract(cache, "NULL_SLOT", &ext_key);
    printf("lru_extract(\"NULL_SLOT\") -> extracted key=\"%s\", val=%s (size=%lu)\n",
           ext_key != NULL ? (const char *)ext_key : "(null)",
           ext_val == NULL ? "NULL" : (const char *)ext_val,
           (unsigned long)lru_size(cache));
    dg_strfree((char *)ext_key);
    dg_strfree((char *)ext_val);

    /* Explicit delete (does not fire on_evict) */
    {
        int del_rc = lru_delete(cache, mru_probe);
        printf("lru_delete(\"%s\") -> %d (size=%lu)\n",
               mru_probe, del_rc, (unsigned long)lru_size(cache));
    }

    /* Resize down to 1 -> evicts oldest entries automatically */
    printf("Resizing cache capacity 4 -> 1:\n");
    (void)lru_resize(cache, 1);
    printf("  After resize(1): size=%lu, cap=%lu, remaining MRU=\"%s\"\n",
           (unsigned long)lru_size(cache), (unsigned long)lru_capacity(cache),
           (const char *)lru_mru_key(cache));

    /* Evict remaining entry explicitly */
    printf("lru_evict_n(cache, 4) -> evicted %lu\n", (unsigned long)lru_evict_n(cache, 4));

    /* Inspect stats snapshot */
    lru_get_stats(cache, &st);
    printf("\nStats snapshot: cap=%lu, size=%lu, hits=%lu, misses=%lu, hit_rate=%.1f%%, evictions=%lu, ins=%lu, upd=%lu\n",
           (unsigned long)st.capacity, (unsigned long)st.size,
           (unsigned long)st.hits, (unsigned long)st.misses,
           lru_hit_rate(cache) * 100.0,
           (unsigned long)st.evictions, (unsigned long)st.insertions,
           (unsigned long)st.updates);
    printf("Pool telemetry: active=%lu / cap=%lu | user_ctx frees=%lu, on_evict=%lu\n\n",
           (unsigned long)st.pool_active, (unsigned long)st.pool_capacity,
           (unsigned long)ctx.free_calls, (unsigned long)ctx.evict_calls);

    lru_reset_stats(cache);
    lru_clear(cache, NULL);
    lru_kill(cache, NULL);
    dg_strfree(lru_probe);
    dg_strfree(mru_probe);
    return 0;
}

/* --------------------------------------------------------------------------
 * Part 2: 80/20 Hot/Cold Integer-Key Benchmark (O(1) + mpool recycling)
 * -------------------------------------------------------------------------- */

static size_t hash_int_key(const void *key, void *user_ctx)
{
    unsigned long x = (unsigned long)(*(const int *)key);
    (void)user_ctx;
    /* SplitMix-style 32-bit avalanche mixer */
    x = ((x >> 16) ^ x) * 0x45d9f3bUL;
    x = ((x >> 16) ^ x) * 0x45d9f3bUL;
    x = (x >> 16) ^ x;
    return (size_t)x;
}

static int cmp_int_key(const void *a, const void *b, void *user_ctx)
{
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    (void)user_ctx;
    return (ia > ib) - (ia < ib);
}

static int demo_lru_benchmark(void)
{
    int keys[LRU_BENCH_COLD];
    lru *cache;
    lru_stats st;
    unsigned long rng = 0x12345678UL;
    unsigned long op;
    size_t i;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    double elapsed_ms;
    volatile int sink = 0;

    printf("=== Part 2: 80/20 Hot/Cold Workload Benchmark (%lu ops, cap=%d) ===\n",
           LRU_BENCH_OPS, LRU_BENCH_CAP);

    for (i = 0; i < LRU_BENCH_COLD; i++) {
        keys[i] = (int)i;
    }

    cache = lru_init_ex(LRU_BENCH_CAP, 64, hash_int_key, cmp_int_key, NULL, NULL);
    if (cache == NULL) {
        return -1;
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    for (op = 0; op < LRU_BENCH_OPS; op++) {
        size_t idx;
        void *hit;

        /* Fast LCG PRNG */
        rng = rng * 1664525UL + 1013904223UL;
        if ((rng % 100UL) < 80UL) {
            /* 80% hot set: fits comfortably inside 256-slot cache */
            idx = (size_t)((rng >> 8) % LRU_BENCH_HOT);
        } else {
            /* 20% cold tail: causes misses & steady O(1) evictions */
            idx = (size_t)((rng >> 8) % LRU_BENCH_COLD);
        }

        hit = lru_get(cache, &keys[idx]);
        if (hit != NULL) {
            sink += *(int *)hit;
        } else {
            (void)lru_put(cache, &keys[idx], &keys[idx], NULL);
        }
    }

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    elapsed_ms = (double)dt_us / 1000.0;

    lru_get_stats(cache, &st);
    printf("  Elapsed     : %.3f ms (%lu ms tick) | %.2f M ops/sec\n",
           elapsed_ms, (unsigned long)dt_ms,
           (elapsed_ms > 0.0) ? ((double)LRU_BENCH_OPS / (elapsed_ms * 1000.0)) : 0.0);
    printf("  Hit rate    : %.2f%% (hits=%lu, misses=%lu, evictions=%lu)\n",
           lru_hit_rate(cache) * 100.0,
           (unsigned long)st.hits, (unsigned long)st.misses,
           (unsigned long)st.evictions);
    printf("  mpool slabs : active=%lu / capacity=%lu (zero heap churn after warmup!)\n",
           (unsigned long)st.pool_active, (unsigned long)st.pool_capacity);

    (void)sink;
    lru_kill(cache, NULL);
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int lru_test(int argc, char *argv[])
{
    const char *opt_file = (argc >= 2) ? argv[1] : NULL;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (demo_lru_walkthrough(opt_file) != 0) {
        rc = -1;
    }
    if (rc == 0 && demo_lru_benchmark() != 0) {
        rc = -1;
    }

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] lru_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return lru_test(argc, argv);
}
#endif
