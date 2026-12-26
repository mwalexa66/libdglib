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
 * @file sample_queue.c
 * @brief Beginner sample demonstrating intrusive FIFO @c queue usage with both
 *        stream-based dg_getline() and memory-mapped dg_mapline().
 *
 * Walkthrough:
 *  1. Opens the text file given on the command line (@c argv[1]).
 *  2. Pass 1 (stdio stream): reads every line with dg_getline(), allocates a
 *     single-block intrusive node via queue_newnode(), copies the line into
 *     it, and appends it with queue_push().
 *  3. Walks the queue non-destructively with queue_first() / queue_next() and
 *     prints every pushed line in FIFO order.
 *  4. Clears all nodes using queue_clear(q, queue_freenode) so the queue
 *     container can be reused cleanly.
 *  5. Pass 2 (memory-mapped I/O): repeats the same workflow using
 *     dg_mapfile_open() + dg_mapline(), walks and displays the queue again,
 *     clears it with queue_clear(q, queue_freenode), and destroys the queue
 *     with queue_kill().
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_queue.c ../lib/libdglib_static.a -lm -o sample_queue.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_queue.c ../src/queue.c ../src/dggetline.c \
 *       ../src/dgmapline.c ../src/sbuf.c -o sample_queue
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_queue sample_input.txt
 * @endcode
 */

#include "libdglib.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Strip trailing '\r' and '\n' characters in place and return the trimmed length */
static size_t trim_line_endings(char *line, size_t len)
{
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        len--;
    }
    line[len] = '\0';
    return len;
}

/*
 * Allocate a single contiguous intrusive queue node holding the NUL-terminated
 * line text and push it onto the tail of the queue.
 *
 * Because the line bytes live directly inside the intrusive node payload (with
 * no nested heap allocations), queue_freenode() can release each node directly.
 */
static int push_line_node(queue *q, const char *text, size_t len)
{
    char *node;

    if (len >= (size_t)INT_MAX) {
        return -1;
    }

    node = (char *)queue_newnode((int)(len + 1));
    if (node == NULL) {
        return -1;
    }

    if (len > 0) {
        memcpy(node, text, len);
    }
    node[len] = '\0';

    queue_push(q, node);
    return 0;
}

/* Walk the queue from front to back without removing any nodes */
static void display_queue(queue *q, const char *heading)
{
    const char *item;
    size_t idx = 1;

    printf("=== %s (%lu lines) ===\n", heading, (unsigned long)q->count);
    for (item = (const char *)queue_first(q);
         item != NULL;
         item = (const char *)queue_next((void *)item)) {
        printf("  [%lu] %s\n", (unsigned long)idx, item);
        idx++;
    }
}

/* Pass 1: Read lines from a stdio FILE* stream using dg_getline() */
static int run_getline_pass(queue *q, const char *filename)
{
    FILE *fp;
    char *line = NULL;
    size_t cap = 0;
    ssize_t nread;

    fp = fopen(filename, "rb");
    if (fp == NULL) {
        fprintf(stderr, "Error: cannot open file '%s'\n", filename);
        return -1;
    }

    while ((nread = dg_getline(&line, &cap, fp)) >= 0) {
        size_t len = trim_line_endings(line, (size_t)nread);
        if (push_line_node(q, line, len) != 0) {
            fprintf(stderr, "Error: out of memory pushing node (dg_getline)\n");
            dg_getline_free(line);
            fclose(fp);
            return -1;
        }
    }

    dg_getline_free(line);
    fclose(fp);

    display_queue(q, "Pass 1: dg_getline() stream");

    /* Clear every node using the intrusive deallocator adapter queue_freenode_cb */
    queue_clear(q, queue_freenode_cb, NULL);
    printf("Cleared queue after Pass 1 (count = %lu).\n\n", (unsigned long)q->count);
    return 0;
}

/* Pass 2: Read lines from a memory-mapped file using dg_mapline() */
static int run_mapline_pass(queue *q, const char *filename)
{
    dg_mapfile *mf;
    char *line = NULL;
    size_t cap = 0;
    ssize_t nread;

    mf = dg_mapfile_open(filename);
    if (mf == NULL) {
        fprintf(stderr, "Error: cannot memory-map file '%s'\n", filename);
        return -1;
    }

    while ((nread = dg_mapline(&line, &cap, mf)) >= 0) {
        size_t len = trim_line_endings(line, (size_t)nread);
        if (push_line_node(q, line, len) != 0) {
            fprintf(stderr, "Error: out of memory pushing node (dg_mapline)\n");
            dg_mapline_free(line);
            dg_mapfile_close(mf);
            return -1;
        }
    }

    dg_mapline_free(line);
    dg_mapfile_close(mf);

    display_queue(q, "Pass 2: dg_mapline() memory-mapped stream");

    /* Clear every node using the intrusive deallocator adapter queue_freenode_cb */
    queue_clear(q, queue_freenode_cb, NULL);
    printf("Cleared queue after Pass 2 (count = %lu).\n", (unsigned long)q->count);
    return 0;
}

int queue_test(int argc, char *argv[])
{
    queue *q;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <text_file>\n", (argc > 0) ? argv[0] : "sample_queue");
        return -1;
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    q = queue_init();
    if (q == NULL) {
        fprintf(stderr, "Error: failed to initialize queue\n");
        return -1;
    }

    if (run_getline_pass(q, argv[1]) != 0) {
        rc = -1;
    } else if (run_mapline_pass(q, argv[1]) != 0) {
        rc = -1;
    }

    /* Queue is already empty after queue_clear(); free the container itself */
    queue_kill(q, queue_freenode_cb, NULL);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] queue_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return queue_test(argc, argv);
}
#endif
