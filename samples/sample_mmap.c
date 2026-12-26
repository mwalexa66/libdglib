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
 * @file sample_mmap.c
 * @brief Beginner sample demonstrating the AVL-backed intrusive @c multimap
 *        (@c mmap.c) with grouped random keys and zero-copy @c dgfilemap I/O.
 *
 * Walkthrough:
 *  1. Opens @c argv[1] via dg_mopen() and scans non-empty lines from mapped
 *     memory.
 *  2. Every 4 lines, generates a fresh random alphanumeric key string (e.g.
 *     @c "KEY-7F3A9C12") and groups those 4 lines under that shared key.
 *  3. Allocates each key with mmap_newkey() and each line value with
 *     mmap_newval() (single-block intrusive headers + payload) and inserts
 *     with mmap_insert(). When the key already exists in the AVL tree,
 *     mmap_insert() automatically frees the redundant key node and appends
 *     the new value node to the existing key's doubly-linked child list.
 *  4. Walks all keys in sorted ascending order via mmap_getfirst() /
 *     mmap_getnext() and walks each key's child values via
 *     mmap_getfirstchild() / mmap_getnextchild().
 *  5. Demonstrates O(log K) lookup via mmap_find_first() and back-reference
 *     via mmap_parent_key().
 *  6. Frees every intrusive key/value node and container via mmap_kill(),
 *     then closes the file mapping with dg_mclose().
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_mmap.c ../lib/libdglib_static.a -lm -o sample_mmap.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_mmap.c ../src/mmap.c ../src/dgfilemap.c \
 *       ../src/dgstr.c -o sample_mmap
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_mmap sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MMAP_SAMPLE_GROUP_SIZE 4
#define MMAP_SAMPLE_KEY_LEN    12 /* "KEY-XXXXXXXX" */

static int cmp_key_str(const void *a, const void *b, void *user_ctx)
{
    (void)user_ctx;
    return strcmp((const char *)a, (const char *)b);
}

/* Generate a random alphanumeric key string of the form "KEY-XXXXXXXX" */
static void make_random_key(char *out, size_t out_cap)
{
    static const char alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const size_t alpha_len = sizeof(alphabet) - 1;
    size_t i;

    if (out_cap < MMAP_SAMPLE_KEY_LEN + 1) {
        return;
    }
    out[0] = 'K';
    out[1] = 'E';
    out[2] = 'Y';
    out[3] = '-';
    for (i = 4; i < MMAP_SAMPLE_KEY_LEN; i++) {
        out[i] = alphabet[(size_t)(rand() % (int)alpha_len)];
    }
    out[MMAP_SAMPLE_KEY_LEN] = '\0';
}

/*
 * Scan the memory-mapped file line by line, generating a new random key every
 * MMAP_SAMPLE_GROUP_SIZE (4) non-empty lines and inserting each line using
 * intrusive mmap_newkey() / mmap_newval() allocations.
 */
static int load_grouped_lines(multimap *mm, dg_filemap *fm,
                              char *first_key_out, size_t first_key_cap)
{
    char stack_buf[1024];
    char cur_key[MMAP_SAMPLE_KEY_LEN + 1];
    size_t in_group = 0;

    cur_key[0] = '\0';

    while (!dg_meof(fm)) {
        const unsigned char *ptr = dg_mptr(fm);
        size_t rem = dg_mremaining(fm);
        const unsigned char *nl;
        size_t line_len;
        size_t advance;
        char *line_buf;
        int heap_tmp = 0;
        size_t trimmed_len;
        char *key_node;
        char *val_node;

        nl = (const unsigned char *)memchr(ptr, '\n', rem);
        if (nl != NULL) {
            line_len = (size_t)(nl - ptr);
            advance  = line_len + 1;
        } else {
            line_len = rem;
            advance  = rem;
        }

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
                return -1;
            }
            heap_tmp = 1;
        }

        dg_strtrim(line_buf);
        trimmed_len = strlen(line_buf);

        if (trimmed_len > 0) {
            if (in_group == 0) {
                make_random_key(cur_key, sizeof(cur_key));
                if (first_key_out != NULL && first_key_out[0] == '\0') {
                    (void)dg_strlcpy(first_key_out, cur_key, first_key_cap);
                }
            }

            /* Intrusive key + value allocations (header + payload in one block each) */
            key_node = (char *)mmap_newkey(MMAP_SAMPLE_KEY_LEN + 1);
            val_node = (char *)mmap_newval(trimmed_len + 1);
            if (key_node == NULL || val_node == NULL) {
                mmap_freekey(key_node);
                mmap_freeval(val_node);
                if (heap_tmp) {
                    dg_strfree(line_buf);
                }
                return -1;
            }

            memcpy(key_node, cur_key, MMAP_SAMPLE_KEY_LEN + 1);
            memcpy(val_node, line_buf, trimmed_len + 1);

            /*
             * mmap_insert() adopts both intrusive pointers; if cur_key already
             * exists in the AVL tree, the duplicate key_node is freed
             * automatically and val_node is appended to that key's list.
             */
            if (mmap_insert(mm, key_node, val_node) == NULL) {
                mmap_freekey(key_node);
                mmap_freeval(val_node);
                if (heap_tmp) {
                    dg_strfree(line_buf);
                }
                return -1;
            }

            in_group++;
            if (in_group >= MMAP_SAMPLE_GROUP_SIZE) {
                in_group = 0;
            }
        }

        if (heap_tmp) {
            dg_strfree(line_buf);
        }
        if (dg_mskip(fm, advance) != 0) {
            break;
        }
    }

    return 0;
}

int mmap_test(int argc, char *argv[])
{
    dg_filemap *fm;
    multimap *mm;
    char probe_key[MMAP_SAMPLE_KEY_LEN + 1];
    const char *k;
    const char *v;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <text_file>\n",
                (argc > 0) ? argv[0] : "sample_mmap");
        return -1;
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    srand((unsigned int)time(NULL));

    fm = dg_mopen(argv[1]);
    if (fm == NULL) {
        fprintf(stderr, "Error: cannot open/map file '%s'\n", argv[1]);
        return -1;
    }

    /* Pass NULL destructors to use built-in intrusive mmap_freekey / mmap_freeval */
    mm = mmap_init(cmp_key_str, NULL, NULL);
    if (mm == NULL) {
        fprintf(stderr, "Error: failed to initialize multimap\n");
        dg_mclose(fm);
        return -1;
    }

    probe_key[0] = '\0';
    if (load_grouped_lines(mm, fm, probe_key, sizeof(probe_key)) != 0) {
        fprintf(stderr, "Error: out of memory while loading '%s'\n", argv[1]);
        mmap_kill(mm, NULL);
        dg_mclose(fm);
        return -1;
    }

    printf("Loaded %lu lines into %lu random keys (group size = %d, AVL height = %d).\n\n",
           (unsigned long)mmap_count(mm),
           (unsigned long)mmap_key_count(mm),
           MMAP_SAMPLE_GROUP_SIZE,
           mmap_height(mm));

    /* Walk sorted keys and each key's doubly-linked child value list */
    printf("=== Sorted Keys & Grouped Values (mmap_getfirst / mmap_getfirstchild) ===\n");
    for (k = (const char *)mmap_getfirst(mm);
         k != NULL;
         k = (const char *)mmap_getnext(k)) {
        printf("Key = %s (%lu values):\n", k, (unsigned long)mmap_child_count(k));
        for (v = (const char *)mmap_getfirstchild(k);
             v != NULL;
             v = (const char *)mmap_getnextchild(v)) {
            printf("  - %s\n", v);
        }
    }

    /* Demonstrate O(log K) lookup and child-to-parent key back-pointer */
    if (probe_key[0] != '\0') {
        const char *first_val = (const char *)mmap_find_first(mm, probe_key);
        const char *owner_key = (const char *)mmap_parent_key(first_val);
        printf("\n=== Lookup Check (mmap_find_first + mmap_parent_key) ===\n");
        printf("First value under '%s': \"%s\" (owner key = '%s')\n",
               probe_key,
               (first_val != NULL) ? first_val : "(null)",
               (owner_key != NULL) ? owner_key : "(null)");
    }

    /* Free all intrusive keys, child values, and container, then unmap file */
    mmap_kill(mm, NULL);
    dg_mclose(fm);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] mmap_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return 0;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return mmap_test(argc, argv);
}
#endif
