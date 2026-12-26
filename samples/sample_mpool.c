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
 * @file sample_mpool.c
 * @brief Beginner walkthrough demonstrating how the fixed-block slab memory
 *        pool (@c mpool.c) works internally and why it outperforms raw
 *        @c malloc() / @c free() for fixed-size objects and intrusive containers.
 *
 * Walkthrough:
 *  1. **Contiguous Slab Layout & Automatic Growth**: allocates blocks from a
 *     4-block slab and prints pointer addresses + byte stride deltas, proving
 *     adjacent objects live contiguously inside one OS allocation (cache-local,
 *     zero per-object heap headers) and automatically chain a second slab when
 *     full.
 *  2. **O(1) Intrusive LIFO Free-List Recycling & Safety**: frees two blocks
 *     via mpool_free() and re-allocates them, demonstrating exact LIFO address
 *     reuse (CPU-cache warm) plus mpool_owns() safety against foreign or
 *     misaligned pointers and oversized requests.
 *  3. **O(chunks) Warm Bulk Reset**: calls mpool_clear() to reclaim every slot
 *     in bulk without releasing slabs back to the OS, keeping memory hot for
 *     per-frame or per-request workloads.
 *  4. **Intrusive Container Integration (@c mpool + @c avltree + @c user_ctx)**:
 *     allocates @c sizeof(avl_node) + payload directly from an @c mpool, sets
 *     @c tree->user_ctx = pool, and shows both individual recycling via a
 *     2-arg destructor callback and bulk O(chunks) teardown via
 *     @c avl_clear(tree, NULL) + @c mpool_clear(pool).
 *  5. **Side-by-Side Benchmark**: compares standard @c malloc()/@c free()
 *     against @c mpool_malloc()/@c mpool_free() and @c mpool_clear() bulk reset
 *     over 51,200 fixed-size allocations.
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_mpool.c ../lib/libdglib_static.a -lm -o sample_mpool.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_mpool.c ../src/mpool.c ../src/avl.c \
 *       ../src/dgstr.c -o ./sample_mpool
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_mpool
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Example fixed-size object (e.g., a game entity, network packet, or AST node) */
typedef struct demo_item {
    int id;
    double value;
    char label[24];
} demo_item;

/* Payload stored inside an mpool-backed intrusive AVL tree node */
typedef struct pooled_rec {
    int key;
    char name[32];
} pooled_rec;

/* =========================================================================
 * Section 1 & 2 & 3: Slab Layout, LIFO Free-List Recycling, Warm Reset
 * ========================================================================= */

static int demo_slab_and_recycling(void)
{
    mpool *pool;
    demo_item *items[6];
    demo_item *reused1;
    demo_item *reused2;
    demo_item *after_clear;
    demo_item stack_obj;
    size_t i;

    printf("=== Part 1: Contiguous Slab Layout & Automatic Growth ===\n");

    /* Small 4-block slab so we can watch Slab #1 fill and Slab #2 chain */
    pool = mpool_init(sizeof(demo_item), 4);
    if (pool == NULL) {
        fprintf(stderr, "Error: mpool_init failed\n");
        return -1;
    }

    printf("Pool created: block_size=%lu B, aligned stride=%lu B, initial capacity=%lu blocks.\n",
           (unsigned long)mpool_block_size(pool),
           (unsigned long)pool->stride,
           (unsigned long)mpool_capacity(pool));

    /* Allocate 4 blocks from Slab #1 using mpool_calloc() (zero-initialized) */
    for (i = 0; i < 4; i++) {
        items[i] = (demo_item *)mpool_calloc(pool, 1, sizeof(demo_item));
        if (items[i] == NULL) {
            mpool_kill(pool);
            return -1;
        }
        items[i]->id = (int)(i + 1);
        items[i]->value = (double)(i + 1) * 10.5;
        sprintf(items[i]->label, "slab1_item_%lu", (unsigned long)(i + 1));

        printf("  alloc[%lu] @ %p", (unsigned long)i, (void *)items[i]);
        if (i > 0) {
            ptrdiff_t delta = (const char *)items[i] - (const char *)items[i - 1];
            printf("  (delta = +%ld B == stride)", (long)delta);
        }
        printf("\n");
    }
    printf("After 4 allocs: active=%lu, capacity=%lu (still 1 OS slab!).\n",
           (unsigned long)mpool_active_count(pool),
           (unsigned long)mpool_capacity(pool));

    /* Allocating a 5th & 6th block automatically chains Slab #2 */
    items[4] = (demo_item *)mpool_malloc(pool, sizeof(demo_item));
    items[5] = (demo_item *)mpool_malloc(pool, sizeof(demo_item));
    if (items[4] == NULL || items[5] == NULL) {
        mpool_kill(pool);
        return -1;
    }
    printf("After 6 allocs: active=%lu, capacity=%lu (Slab #2 chained automatically).\n\n",
           (unsigned long)mpool_active_count(pool),
           (unsigned long)mpool_capacity(pool));

    printf("=== Part 2: O(1) Intrusive LIFO Recycling & Ownership Safety ===\n");
    printf("Freeing items[1] (%p) then items[3] (%p) onto intrusive free_list...\n",
           (void *)items[1], (void *)items[3]);
    mpool_free(pool, items[1]);
    mpool_free(pool, items[3]);
    printf("After 2 frees : active=%lu, capacity=%lu (no OS free() called!).\n",
           (unsigned long)mpool_active_count(pool),
           (unsigned long)mpool_capacity(pool));

    /* Next two allocations pop directly from the LIFO free list in O(1) */
    reused1 = (demo_item *)mpool_malloc(pool, sizeof(demo_item));
    reused2 = (demo_item *)mpool_malloc(pool, sizeof(demo_item));
    printf("Re-alloc #1   : %p (matches items[3]? %s)\n",
           (void *)reused1, (reused1 == items[3]) ? "YES - LIFO hit!" : "no");
    printf("Re-alloc #2   : %p (matches items[1]? %s)\n",
           (void *)reused2, (reused2 == items[1]) ? "YES - LIFO hit!" : "no");

    /* Ownership and bounds validation */
    memset(&stack_obj, 0, sizeof(stack_obj));
    printf("mpool_owns(reused1)       = %d (valid pooled block)\n",
           mpool_owns(pool, reused1));
    printf("mpool_owns(reused1 + 1 B) = %d (misaligned interior pointer rejected)\n",
           mpool_owns(pool, (const char *)reused1 + 1));
    printf("mpool_owns(&stack_obj)    = %d (foreign stack pointer rejected)\n",
           mpool_owns(pool, &stack_obj));
    mpool_free(pool, &stack_obj); /* Safe no-op: foreign pointers are ignored */
    printf("mpool_malloc(oversized)   = %s (requests > block_size safely return NULL)\n\n",
           (mpool_malloc(pool, sizeof(demo_item) + 1) == NULL) ? "NULL" : "unexpected");

    printf("=== Part 3: O(chunks) Warm Bulk Reset (mpool_clear) ===\n");
    mpool_clear(pool);
    printf("After mpool_clear(): active=%lu, capacity=%lu (both slabs kept warm!).\n",
           (unsigned long)mpool_active_count(pool),
           (unsigned long)mpool_capacity(pool));

    after_clear = (demo_item *)mpool_calloc(pool, 1, sizeof(demo_item));
    printf("First alloc after clear: %p (reused Slot 0 of Slab #1? %s)\n\n",
           (void *)after_clear,
           (after_clear == items[0]) ? "YES - zero syscalls!" : "no");

    /* Single mpool_kill() releases all chained slabs and the pool header */
    mpool_kill(pool);
    return 0;
}

/* =========================================================================
 * Section 4: Pairing mpool with an Intrusive Container (avltree + user_ctx)
 * ========================================================================= */

static int cmp_pooled_rec(const void *a, const void *b, void *user_ctx)
{
    const pooled_rec *ra = (const pooled_rec *)a;
    const pooled_rec *rb = (const pooled_rec *)b;
    (void)user_ctx;
    return (ra->key > rb->key) - (ra->key < rb->key);
}

/*
 * Custom 2-arg destructor callback matching avl_free:
 * receives the mpool* via tree->user_ctx and returns the full intrusive
 * [avl_node header + pooled_rec payload] block back to the pool in O(1)!
 */
static void free_pooled_avl_node(void *user_ptr, void *user_ctx)
{
    mpool *pool = (mpool *)user_ctx;
    if (pool != NULL && user_ptr != NULL) {
        mpool_free(pool, AVL_HEADER(user_ptr));
    }
}

static pooled_rec *alloc_pooled_avl_rec(mpool *pool, int key, const char *name)
{
    avl_node *raw;
    pooled_rec *rec;

    raw = (avl_node *)mpool_calloc(pool, 1, sizeof(avl_node) + sizeof(pooled_rec));
    if (raw == NULL) {
        return NULL;
    }
    rec = (pooled_rec *)AVL_USERSPACE(raw);
    rec->key = key;
    (void)dg_strlcpy(rec->name, name, sizeof(rec->name));
    return rec;
}

static int demo_intrusive_avl_with_mpool(void)
{
    static const struct {
        int key;
        const char *name;
    } entries[] = {
        { 42, "Alpha" },
        { 17, "Bravo" },
        { 99, "Charlie" },
        {  8, "Delta" },
        { 63, "Echo" },
        { 25, "Foxtrot" }
    };
    mpool *node_pool;
    avltree *tree;
    pooled_rec *rec;
    size_t i;

    printf("=== Part 4: Zero-Fragmentation Pattern (mpool + avltree + user_ctx) ===\n");

    node_pool = mpool_init(sizeof(avl_node) + sizeof(pooled_rec), 16);
    tree = avl_init(cmp_pooled_rec);
    if (node_pool == NULL || tree == NULL) {
        avl_kill(tree, NULL, NULL);
        mpool_kill(node_pool);
        return -1;
    }

    /* Attach pool pointer to tree->user_ctx so destructor callbacks can free into it */
    tree->user_ctx = node_pool;

    for (i = 0; i < sizeof(entries) / sizeof(entries[0]); i++) {
        rec = alloc_pooled_avl_rec(node_pool, entries[i].key, entries[i].name);
        if (rec == NULL || avl_insert(tree, rec) == NULL) {
            if (rec != NULL) {
                mpool_free(node_pool, AVL_HEADER(rec));
            }
            avl_kill(tree, NULL, NULL);
            mpool_kill(node_pool);
            return -1;
        }
    }

    printf("Inserted %lu AVL nodes from mpool (pool active=%lu / cap=%lu):\n",
           (unsigned long)avl_size(tree),
           (unsigned long)mpool_active_count(node_pool),
           (unsigned long)mpool_capacity(node_pool));

    for (rec = (pooled_rec *)avl_getfirst(tree);
         rec != NULL;
         rec = (pooled_rec *)avl_getnext(rec)) {
        printf("  key=%2d  name=%-10s  (mpool_owns(AVL_HEADER)=%d)\n",
               rec->key, rec->name, mpool_owns(node_pool, AVL_HEADER(rec)));
    }

    /* Mode A: Per-node recycling via avl_clear() + tree->user_ctx callback */
    avl_clear(tree, free_pooled_avl_node, node_pool);
    printf("After avl_clear(tree, free_pooled_avl_node): tree_size=%lu, pool active=%lu.\n",
           (unsigned long)avl_size(tree),
           (unsigned long)mpool_active_count(node_pool));

    /* Mode B: Re-insert, then instant O(chunks) bulk reset (unlink + mpool_clear) */
    for (i = 0; i < 3; i++) {
        rec = alloc_pooled_avl_rec(node_pool, entries[i].key, entries[i].name);
        if (rec != NULL) {
            (void)avl_insert(tree, rec);
        }
    }
    avl_clear(tree, NULL, NULL);   /* Unlinks nodes without calling free() */
    mpool_clear(node_pool);  /* Reclaims every slab slot in O(chunks) */
    printf("After bulk avl_clear(NULL) + mpool_clear() : tree_size=%lu, pool active=%lu.\n\n",
           (unsigned long)avl_size(tree),
           (unsigned long)mpool_active_count(node_pool));

    avl_kill(tree, NULL, NULL);
    mpool_kill(node_pool);
    return 0;
}

/* =========================================================================
 * Section 5: Side-by-Side Benchmark (malloc/free vs mpool_malloc/free vs clear)
 * ========================================================================= */

#define BENCH_ROUNDS 200
#define BENCH_BATCH  256

static int demo_benchmark(void)
{
    void *ptrs[BENCH_BATCH];
    mpool *pool;
    clock_t t0;
    clock_t t1;
    double ms_malloc;
    double ms_mpool_free;
    double ms_mpool_clear;
    size_t r;
    size_t i;
    volatile unsigned long sink = 0;

    printf("=== Part 5: Benchmark (%lu fixed-size alloc/free ops) ===\n",
           (unsigned long)((size_t)BENCH_ROUNDS * (size_t)BENCH_BATCH));

    /* 1. Standard heap malloc() + free() */
    t0 = clock();
    for (r = 0; r < BENCH_ROUNDS; r++) {
        for (i = 0; i < BENCH_BATCH; i++) {
            demo_item *it = (demo_item *)malloc(sizeof(demo_item));
            if (it == NULL) {
                return -1;
            }
            it->id = (int)(r + i);
            ptrs[i] = it;
        }
        for (i = 0; i < BENCH_BATCH; i++) {
            sink += (unsigned long)((demo_item *)ptrs[i])->id;
            free(ptrs[i]);
        }
    }
    t1 = clock();
    ms_malloc = (double)(t1 - t0) * 1000.0 / (double)CLOCKS_PER_SEC;

    /* 2. mpool_malloc() + individual mpool_free() */
    pool = mpool_init(sizeof(demo_item), BENCH_BATCH);
    if (pool == NULL) {
        return -1;
    }

    t0 = clock();
    for (r = 0; r < BENCH_ROUNDS; r++) {
        for (i = 0; i < BENCH_BATCH; i++) {
            demo_item *it = (demo_item *)mpool_malloc(pool, sizeof(demo_item));
            if (it == NULL) {
                mpool_kill(pool);
                return -1;
            }
            it->id = (int)(r + i);
            ptrs[i] = it;
        }
        for (i = 0; i < BENCH_BATCH; i++) {
            sink += (unsigned long)((demo_item *)ptrs[i])->id;
            mpool_free(pool, ptrs[i]);
        }
    }
    t1 = clock();
    ms_mpool_free = (double)(t1 - t0) * 1000.0 / (double)CLOCKS_PER_SEC;

    /* 3. mpool_malloc() + O(chunks) bulk mpool_clear() per round */
    mpool_clear(pool);
    t0 = clock();
    for (r = 0; r < BENCH_ROUNDS; r++) {
        for (i = 0; i < BENCH_BATCH; i++) {
            demo_item *it = (demo_item *)mpool_malloc(pool, sizeof(demo_item));
            if (it == NULL) {
                mpool_kill(pool);
                return -1;
            }
            it->id = (int)(r + i);
            ptrs[i] = it;
        }
        for (i = 0; i < BENCH_BATCH; i++) {
            sink += (unsigned long)((demo_item *)ptrs[i])->id;
        }
        mpool_clear(pool);
    }
    t1 = clock();
    ms_mpool_clear = (double)(t1 - t0) * 1000.0 / (double)CLOCKS_PER_SEC;

    mpool_kill(pool);
    (void)sink;

    printf("  malloc() + free()          : %.2f ms\n", ms_malloc);
    printf("  mpool_malloc + mpool_free  : %.2f ms\n", ms_mpool_free);
    printf("  mpool_malloc + mpool_clear : %.2f ms (O(chunks) bulk reset)\n",
           ms_mpool_clear);
    return 0;
}

int mpool_test(int argc, char *argv[])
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

    if (demo_slab_and_recycling() != 0 ||
        demo_intrusive_avl_with_mpool() != 0 ||
        demo_benchmark() != 0) {
        rc = -1;
    }

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] mpool_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return mpool_test(argc, argv);
}
#endif
