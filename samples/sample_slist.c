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
 * @file sample_slist.c
 * @brief Beginner sample demonstrating intrusive singly-linked @c list
 *        (@c slist.c), zero-copy @c dgfilemap reading, plain C string helpers
 *        from @c dgstr.c, single-allocation double-NUL key/value packing, and
 *        in-place O(n log n) merge sort via list_sort().
 *
 * Memory layout of each intrusive node (ONE allocation total — no struct and
 * no separate malloc for key or value):
 * @code
 *   [ list_node header ][ guid_key '\0' value '\0' '\0' ]
 *                        ^-- pointer returned by list_newnode()
 * @endcode
 *
 * Because @c guid_key sits at offset 0 and ends with @c '\\0':
 *  - Comparing two nodes by key is just @c dg_strcasecmp((const char *)a, (const char *)b).
 *  - Advancing from @c key to @c value is simply @c dg_strend(key) + 1.
 *  - Double NUL (@c "\\0\\0") after @c value marks the end of the record.
 *  - Freeing the entire list is a single @c list_kill(lst, list_freenode).
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_slist.c ../lib/libdglib_static.a -lm -o sample_slist.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_slist.c ../src/slist.c ../src/dgfilemap.c \
 *       ../src/dgstr.c -o sample_slist
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_slist sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Comparator for list_sort(): compares two intrusive nodes by their GUID key.
 * Each user-space pointer begins directly with "key\0value\0\0", so
 * dg_strcasecmp() naturally compares only the key portion up to the first '\0'.
 */
static int cmp_record_by_key(void *a, void *b, void *user_ctx)
{
    (void)user_ctx;
    return dg_strcasecmp((const char *)a, (const char *)b);
}

/*
 * Parse one mutable NUL-terminated line ("value_col   {guid_key}") into a
 * single intrusive list node containing "guid_key\0value_col\0\0".
 *
 * Returns 1 if a node was pushed, 0 if the line was blank/skipped, -1 on OOM.
 */
static int parse_and_push_line(list *lst, char *line)
{
    char *saveptr = NULL;
    char *val_tok;
    char *key_tok;
    char *key_end;
    size_t key_len;
    size_t val_len;
    size_t rec_size;
    char *rec;
    char *p;

    dg_strtrim(line);
    if (line[0] == '\0') {
        return 0; /* Ignore empty lines */
    }

    /* Split two whitespace-delimited columns: left = value, right = {GUID} key */
    val_tok = dg_strtok_r(line, " \t", &saveptr);
    key_tok = dg_strtok_r(NULL, " \t", &saveptr);
    if (val_tok == NULL || key_tok == NULL) {
        return 0; /* Ignore malformed lines missing either column */
    }

    /* Strip surrounding curly braces '{' and '}' from the GUID key */
    if (key_tok[0] == '{') {
        key_tok++;
    }
    key_end = dg_strend(key_tok);
    if (key_end > key_tok && key_end[-1] == '}') {
        key_end[-1] = '\0';
    }

    key_len = strlen(key_tok);
    val_len = strlen(val_tok);
    if (key_len == 0 || val_len == 0) {
        return 0;
    }

    /*
     * Single intrusive allocation holding:
     *   [list_node header] + key + '\0' + value + '\0' + '\0'
     */
    rec_size = key_len + 1 + val_len + 2;
    rec = (char *)list_newnode(rec_size);
    if (rec == NULL) {
        return -1;
    }

    p = dg_stpcpy(rec, key_tok);     /* Copy key and first '\0' */
    p = dg_stpcpy(p + 1, val_tok);   /* Copy value and second '\0' */
    p[1] = '\0';                     /* Extra '\0' completes double-NUL end marker */

    list_push_back(lst, rec);
    return 1;
}

/*
 * Scan the entire memory-mapped file line by line without fread()/fgets()
 * overhead, parsing each line into the singly-linked list.
 */
static int load_from_filemap(list *lst, dg_filemap *fm)
{
    char stack_buf[1024];

    while (!dg_meof(fm)) {
        const unsigned char *ptr = dg_mptr(fm);
        size_t rem = dg_mremaining(fm);
        const unsigned char *nl;
        size_t line_len;
        size_t advance;
        char *line_buf;
        int heap_tmp = 0;
        int rc;

        nl = (const unsigned char *)memchr(ptr, '\n', rem);
        if (nl != NULL) {
            line_len = (size_t)(nl - ptr);
            advance  = line_len + 1;
        } else {
            line_len = rem;
            advance  = rem;
        }

        /* Strip optional Windows CR ('\r') before '\n' */
        if (line_len > 0 && ptr[line_len - 1] == '\r') {
            line_len--;
        }

        /* Use stack buffer for typical lines; fall back to dg_strndup for long lines */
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

        rc = parse_and_push_line(lst, line_buf);
        if (heap_tmp) {
            dg_strfree(line_buf);
        }
        if (rc < 0) {
            return -1;
        }

        if (dg_mskip(fm, advance) != 0) {
            break;
        }
    }

    return 0;
}

int slist_test(int argc, char *argv[])
{
    dg_filemap *fm;
    list *lst;
    const char *node;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <guid_pairs_file>\n",
                (argc > 0) ? argv[0] : "sample_slist");
        return -1;
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    fm = dg_mopen(argv[1]);
    if (fm == NULL) {
        fprintf(stderr, "Error: cannot open/map file '%s'\n", argv[1]);
        return -1;
    }

    lst = list_init();
    if (lst == NULL) {
        fprintf(stderr, "Error: failed to initialize singly-linked list\n");
        dg_mclose(fm);
        return -1;
    }

    if (load_from_filemap(lst, fm) != 0) {
        fprintf(stderr, "Error: out of memory while parsing '%s'\n", argv[1]);
        list_kill(lst, list_freenode_cb, NULL);
        dg_mclose(fm);
        return -1;
    }

    printf("Loaded %lu records (%lu bytes mapped). Sorting by GUID key...\n\n",
           (unsigned long)lst->size, (unsigned long)dg_msize(fm));

    /* In-place O(n log n) merge sort by GUID key */
    list_sort(lst, cmp_record_by_key, NULL);

    /* Iterate sorted list and print each packed "key\0value\0\0" node */
    for (node = (const char *)list_first(lst);
         node != NULL;
         node = (const char *)list_next((void *)node)) {
        const char *key_part = node;
        const char *val_part = dg_strend(key_part) + 1;
        printf("Key = %s, Value = %s\n", key_part, val_part);
    }

    /* Release every intrusive node + list container, then unmap file */
    list_kill(lst, list_freenode_cb, NULL);
    dg_mclose(fm);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] slist_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return 0;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return slist_test(argc, argv);
}
#endif
