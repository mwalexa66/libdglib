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
 * @file sample_rbtree.c
 * @brief Beginner sample demonstrating intrusive self-balancing @c rbtree
 *        (@c rbtree.c) combined with dg_getline_to_sbuf() and slab-pooled
 *        @c sbuf string buffers (@c sbuf.c).
 *
 * Highlights:
 *  - Reads every line from @c argv[1] directly into a reused slab-pooled
 *    @c sbuf via dg_getline_to_sbuf() (zero per-line heap allocations for
 *    lines shorter than @c SBUF_POOL_BUF_SIZE).
 *  - Uses safe @c sbuf helpers (sbuf_trim(), sbuf_next_token(),
 *    sbuf_starts_with(), sbuf_erase(), sbuf_ends_with(), sbuf_truncate()) to
 *    parse the value and @c {GUID} key without raw pointer arithmetic.
 *  - Demonstrates embedded-NUL binary building in @c sbuf to assemble the
 *    single-allocation intrusive payload @c "guid_key\\0value\\0\\0" stored in
 *    each rb_newnode() block.
 *  - Walks the naturally sorted Red-Black tree twice: first with iterators
 *    (rb_getfirst() / rb_getnext()), then with callback traversal
 *    (rb_traverse()).
 *  - Releases all nodes with rb_kill(tree, rb_freenode), frees every @c sbuf,
 *    and shuts down the slab pool via sbuf_pool_shutdown() for 0 Valgrind leaks.
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_rbtree.c ../lib/libdglib_static.a -lm -o sample_rbtree.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_rbtree.c ../src/rbtree.c ../src/dggetline.c \
 *       ../src/sbuf.c ../src/dgstr.c -o sample_rbtree
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_rbtree sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Three-way comparator for rbtree: compares two intrusive nodes by their GUID
 * key. Since each payload begins with "key\0value\0\0", dg_strcasecmp()
 * naturally compares only the key up to the first '\0'.
 */
static int cmp_record_by_key(const void *a, const void *b, void *user_ctx)
{
    (void)user_ctx;
    return dg_strcasecmp((const char *)a, (const char *)b);
}

/* Visitor callback invoked by rb_traverse() for each node */
static int visit_print_node(void *data, void *user_ctx)
{
    const char *key_part = (const char *)data;
    const char *val_part = dg_strend(key_part) + 1;
    size_t *visited = (size_t *)user_ctx;

    if (visited != NULL) {
        (*visited)++;
    }
    printf("Key = %s, Value = %s\n", key_part, val_part);
    return 0; /* Return 0 to continue traversal */
}

/*
 * Read all lines from fp using dg_getline_to_sbuf(), parse each line using
 * reused slab-pooled sbuf instances, and insert packed "key\0value\0\0" nodes
 * into the Red-Black tree.
 */
static int load_from_stream(rbtree *tree, FILE *fp)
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

        /*
         * Assemble "guid_key\0value\0\0" inside rec_sb (sbuf preserves embedded
         * NUL bytes), then copy into a single intrusive rb_newnode() block.
         */
        sbuf_clear(rec_sb);
        if (sbuf_append_sbuf(rec_sb, key_sb) != 0 ||
            sbuf_append_char(rec_sb, '\0') != 0 ||
            sbuf_append_sbuf(rec_sb, val_sb) != 0 ||
            sbuf_append_mem(rec_sb, "\0\0", 2) != 0) {
            rc = -1;
            break;
        }

        node = (char *)rb_newnode(sbuf_len(rec_sb));
        if (node == NULL) {
            rc = -1;
            break;
        }
        memcpy(node, sbuf_data(rec_sb), sbuf_len(rec_sb));

        if (rb_insert(tree, node) == NULL) {
            /* Duplicate key: release detached node so nothing leaks */
            rb_freenode(node);
        }
    }

    sbuf_kill(rec_sb);
    sbuf_kill(key_sb);
    sbuf_kill(val_sb);
    sbuf_kill(line_sb);
    return rc;
}

int rbtree_test(int argc, char *argv[])
{
    FILE *fp;
    rbtree *tree;
    const char *node;
    size_t visited = 0;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <guid_pairs_file>\n",
                (argc > 0) ? argv[0] : "sample_rbtree");
        return -1;
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    fp = fopen(argv[1], "rb");
    if (fp == NULL) {
        fprintf(stderr, "Error: cannot open file '%s'\n", argv[1]);
        return -1;
    }

    tree = rb_init(cmp_record_by_key);
    if (tree == NULL) {
        fprintf(stderr, "Error: failed to initialize Red-Black tree\n");
        fclose(fp);
        return -1;
    }

    if (load_from_stream(tree, fp) != 0) {
        fprintf(stderr, "Error: out of memory while parsing '%s'\n", argv[1]);
        rb_kill(tree, rb_freenode_cb, NULL);
        sbuf_pool_shutdown();
        fclose(fp);
        return -1;
    }
    fclose(fp);

    printf("Loaded %lu records into Red-Black tree via dg_getline_to_sbuf().\n\n",
           (unsigned long)rb_size(tree));

    /* Pass 1: Sorted iterator walk using rb_getfirst() / rb_getnext() */
    printf("=== Pass 1: Iterator walk (rb_getfirst / rb_getnext, ascending) ===\n");
    for (node = (const char *)rb_getfirst(tree);
         node != NULL;
         node = (const char *)rb_getnext((void *)node)) {
        const char *key_part = node;
        const char *val_part = dg_strend(key_part) + 1;
        printf("Key = %s, Value = %s\n", key_part, val_part);
    }

    /* Pass 2: Iterative callback traversal using rb_traverse() */
    printf("\n=== Pass 2: Callback traversal (rb_traverse, RB_TRAVERSE_ASC) ===\n");
    rb_traverse(tree, RB_TRAVERSE_ASC, visit_print_node, &visited);
    printf("\nTraversal visited %lu nodes.\n", (unsigned long)visited);

    /* Free every intrusive node + tree container, then tear down sbuf slab pool */
    rb_kill(tree, rb_freenode_cb, NULL);
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] rbtree_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return 0;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return rbtree_test(argc, argv);
}
#endif
