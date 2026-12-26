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
 * @file sample_heap.c
 * @brief Beginner sample demonstrating the intrusive binary min-heap (priority
 *        queue in @c heap.c) paired with dg_getline_to_sbuf() and slab-pooled
 *        @c sbuf string buffers.
 *
 * Highlights:
 *  - Streams lines from @c argv[1] into a reused slab-pooled @c sbuf via
 *    dg_getline_to_sbuf() and parses the left value and right @c {GUID} key
 *    using safe @c sbuf helpers.
 *  - Packs @c "guid_key\\0value\\0\\0" into a single intrusive heap_newnode()
 *    block (zero structs, zero double malloc) and inserts it in O(log n) with
 *    heap_push().
 *  - **Pass 1 (non-destructive walk)**: inspects the highest-priority root via
 *    heap_peek() and walks internal heap-array order with heap_first() /
 *    heap_next().
 *  - **Pass 2 (priority extraction)**: drains the priority queue in exact
 *    ascending key order via heap_pop(), freeing each detached node with
 *    heap_freenode().
 *  - Releases the heap container with heap_kill() and tears down the slab pool
 *    with sbuf_pool_shutdown() for 0 Valgrind leaks.
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_heap.c ../lib/libdglib_static.a -lm -o sample_heap.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_heap.c ../src/heap.c ../src/dggetline.c \
 *       ../src/sbuf.c ../src/dgstr.c -o sample_heap
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_heap sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Min-heap priority comparator: lexicographically smaller GUID keys have
 * higher priority (sit closer to the root). Each node begins with
 * "guid_key\0value\0\0", so dg_strcasecmp() compares only the key.
 */
static int cmp_record_by_key(const void *a, const void *b, void *user_ctx)
{
    (void)user_ctx;
    return dg_strcasecmp((const char *)a, (const char *)b);
}

/*
 * Read all lines from fp via dg_getline_to_sbuf(), parse with reused pooled
 * sbufs, and push packed "key\0value\0\0" nodes into the priority queue.
 */
static int load_from_stream(heap *pq, FILE *fp)
{
    sbuf *line_sb;
    sbuf *val_sb;
    sbuf *key_sb;
    sbuf *rec_sb;
    int rc = 0;

    line_sb = sbuf_init(0);
    val_sb  = sbuf_init(0);
    key_sb  = sbuf_init(0);
    rec_sb  = sbuf_init(0);
    if (line_sb == NULL || val_sb == NULL || key_sb == NULL || rec_sb == NULL) {
        sbuf_kill(line_sb);
        sbuf_kill(val_sb);
        sbuf_kill(key_sb);
        sbuf_kill(rec_sb);
        return -1;
    }

    while (dg_getline_to_sbuf(line_sb, fp) >= 0) {
        size_t cursor = 0;
        char *node;

        sbuf_trim(line_sb);
        if (sbuf_is_empty(line_sb)) {
            continue; /* Skip blank lines */
        }

        /* Extract left column (value) and right column ({GUID} key) */
        if (sbuf_next_token(line_sb, " \t", &cursor, val_sb) != 1 ||
            sbuf_next_token(line_sb, " \t", &cursor, key_sb) != 1) {
            continue; /* Skip malformed lines */
        }

        /* Strip surrounding curly braces '{' and '}' from the GUID key */
        if (sbuf_starts_with(key_sb, "{")) {
            (void)sbuf_erase(key_sb, 0, 1);
        }
        if (sbuf_ends_with(key_sb, "}")) {
            sbuf_truncate(key_sb, sbuf_len(key_sb) - 1);
        }
        if (sbuf_is_empty(key_sb) || sbuf_is_empty(val_sb)) {
            continue;
        }

        /* Assemble "guid_key\0value\0\0" inside rec_sb (embedded NULs preserved) */
        sbuf_clear(rec_sb);
        if (sbuf_append_sbuf(rec_sb, key_sb) != 0 ||
            sbuf_append_char(rec_sb, '\0') != 0 ||
            sbuf_append_sbuf(rec_sb, val_sb) != 0 ||
            sbuf_append_mem(rec_sb, "\0\0", 2) != 0) {
            rc = -1;
            break;
        }

        /* Single intrusive allocation holding [heap_node header][key\0value\0\0] */
        node = (char *)heap_newnode(sbuf_len(rec_sb));
        if (node == NULL) {
            rc = -1;
            break;
        }
        memcpy(node, sbuf_data(rec_sb), sbuf_len(rec_sb));

        if (heap_push(pq, node) == NULL) {
            heap_freenode(node);
            rc = -1;
            break;
        }
    }

    sbuf_kill(rec_sb);
    sbuf_kill(key_sb);
    sbuf_kill(val_sb);
    sbuf_kill(line_sb);
    return rc;
}

int heap_test(int argc, char *argv[])
{
    FILE *fp;
    heap *pq;
    const char *top;
    const char *node;
    void *popped;
    size_t drained = 0;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <guid_pairs_file>\n",
                (argc > 0) ? argv[0] : "sample_heap");
        return -1;
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    fp = fopen(argv[1], "rb");
    if (fp == NULL) {
        fprintf(stderr, "Error: cannot open file '%s'\n", argv[1]);
        return -1;
    }

    pq = heap_init(16, cmp_record_by_key);
    if (pq == NULL) {
        fprintf(stderr, "Error: failed to initialize binary heap\n");
        fclose(fp);
        return -1;
    }

    if (load_from_stream(pq, fp) != 0) {
        fprintf(stderr, "Error: out of memory while parsing '%s'\n", argv[1]);
        heap_kill(pq, heap_freenode_cb, NULL);
        sbuf_pool_shutdown();
        fclose(fp);
        return -1;
    }
    fclose(fp);

    printf("Loaded %lu records into binary min-heap (capacity = %lu).\n",
           (unsigned long)heap_size(pq), (unsigned long)heap_capacity(pq));

    top = (const char *)heap_peek(pq);
    if (top != NULL) {
        printf("Highest-priority root (heap_peek): Key = %s, Value = %s\n\n",
               top, dg_strend(top) + 1);
    }

    /* Pass 1: Non-destructive walk in internal heap-array order */
    printf("=== Pass 1: Heap-array iterator walk (heap_first / heap_next) ===\n");
    for (node = (const char *)heap_first(pq);
         node != NULL;
         node = (const char *)heap_next(pq, node)) {
        const char *key_part = node;
        const char *val_part = dg_strend(key_part) + 1;
        printf("Key = %s, Value = %s\n", key_part, val_part);
    }

    /* Pass 2: Destructive priority-order drain via heap_pop() (sorted ascending) */
    printf("\n=== Pass 2: Priority-order extraction (heap_pop + heap_freenode) ===\n");
    while ((popped = heap_pop(pq)) != NULL) {
        const char *key_part = (const char *)popped;
        const char *val_part = dg_strend(key_part) + 1;
        printf("Key = %s, Value = %s\n", key_part, val_part);
        heap_freenode(popped);
        drained++;
    }

    printf("\nDrained %lu nodes (heap_is_empty = %d).\n",
           (unsigned long)drained, heap_is_empty(pq));

    /* Free heap container and tear down sbuf slab pool */
    heap_kill(pq, heap_freenode_cb, NULL);
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] heap_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return 0;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return heap_test(argc, argv);
}
#endif
