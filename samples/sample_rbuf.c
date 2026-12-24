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
 * @file sample_rbuf.c
 * @brief Beginner sample demonstrating the single-allocation bounded circular
 *        (ring) buffer (@c rbuf.c) in both strict FIFO and rolling-window modes.
 *
 * Walkthrough:
 *  1. Allocates a fixed-capacity ring buffer (@c RBUF_DEMO_CAP = 4 slots) of
 *     fixed-size @c rbuf_line_rec structs with rbuf_init() — one flat @c calloc
 *     block holds both the header and all slots (zero per-element @c malloc).
 *  2. **Pass 1 (Strict bounded FIFO)**: streams lines from @c argv[1] via
 *     dg_getline() and pushes them with rbuf_push() until rbuf_is_full()
 *     rejects overflow, demonstrates rbuf_peek(), rbuf_at(), and wrap-around
 *     after popping two slots with rbuf_pop(), then resets in O(1) via
 *     rbuf_clear().
 *  3. **Pass 2 (Rolling window — @c tail -n 4)**: reuses the exact same ring
 *     buffer to stream the entire file with rbuf_push_overwrite(), counting
 *     overwrites so the buffer finishes holding the last 4 non-empty lines in
 *     chronological order.
 *  4. Walks the final window with rbuf_at(), drains with rbuf_pop(), and frees
 *     the single flat buffer with rbuf_kill().
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_rbuf.c ../lib/libdglib_static.a -lm -o sample_rbuf.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_rbuf.c ../src/rbuf.c ../src/dggetline.c \
 *       ../src/dgstr.c ../src/sbuf.c -o sample_rbuf
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_rbuf sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RBUF_DEMO_CAP      4
#define RBUF_LINE_TEXT_MAX 96

/* Fixed-size value type stored directly inside the flat rbuf backing array */
typedef struct rbuf_line_rec {
    size_t line_no;
    char text[RBUF_LINE_TEXT_MAX];
} rbuf_line_rec;

/* Populate a fixed-size record from a raw line (strips CR/LF and trims) */
static int make_record(rbuf_line_rec *rec, size_t line_no, char *line)
{
    dg_strtrim(line);
    if (line[0] == '\0') {
        return 0; /* Skip blank lines */
    }

    memset(rec, 0, sizeof(*rec));
    rec->line_no = line_no;
    (void)dg_strlcpy(rec->text, line, sizeof(rec->text));
    return 1;
}

/* Non-destructive logical walk from oldest (index 0) to newest (count - 1) */
static void display_rbuf(const rbuf *rb, const char *heading)
{
    size_t i;
    size_t count = rbuf_size(rb);

    printf("=== %s (size=%lu / cap=%lu, full=%d, empty=%d) ===\n",
           heading,
           (unsigned long)count,
           (unsigned long)rbuf_capacity(rb),
           rbuf_is_full(rb),
           rbuf_is_empty(rb));

    for (i = 0; i < count; i++) {
        const rbuf_line_rec *rec = (const rbuf_line_rec *)rbuf_at(rb, i);
        if (rec != NULL) {
            printf("  [slot %lu | line %2lu] %s\n",
                   (unsigned long)i,
                   (unsigned long)rec->line_no,
                   rec->text);
        }
    }
}

/* Pass 1: Strict bounded FIFO mode using rbuf_push(), rbuf_peek(), rbuf_pop() */
static int run_strict_fifo_pass(rbuf *rb, const char *filename)
{
    FILE *fp;
    char *line = NULL;
    size_t cap = 0;
    ssize_t nread;
    size_t line_no = 0;
    size_t pushed = 0;
    size_t rejected = 0;
    rbuf_line_rec rec;
    rbuf_line_rec popped;
    const rbuf_line_rec *front;

    fp = fopen(filename, "rb");
    if (fp == NULL) {
        fprintf(stderr, "Error: cannot open file '%s'\n", filename);
        return -1;
    }

    /* Fill until full; further rbuf_push() calls return -1 (backpressure) */
    while ((nread = dg_getline(&line, &cap, fp)) >= 0) {
        (void)nread;
        line_no++;
        if (!make_record(&rec, line_no, line)) {
            continue;
        }

        if (rbuf_push(rb, &rec) == 0) {
            pushed++;
        } else {
            rejected++;
            /* Demonstrate wrap-around: pop 2 oldest slots once, then push 2 more */
            if (rejected == 1) {
                printf("Strict FIFO reached capacity (%lu); rbuf_push() rejected line %lu.\n",
                       (unsigned long)rbuf_capacity(rb),
                       (unsigned long)rec.line_no);

                front = (const rbuf_line_rec *)rbuf_peek(rb);
                if (front != NULL) {
                    printf("Oldest item (rbuf_peek): line %lu -> \"%s\"\n",
                           (unsigned long)front->line_no, front->text);
                }

                if (rbuf_pop(rb, &popped) == 0) {
                    printf("Popped oldest #1: line %lu -> \"%s\"\n",
                           (unsigned long)popped.line_no, popped.text);
                }
                if (rbuf_pop(rb, &popped) == 0) {
                    printf("Popped oldest #2: line %lu -> \"%s\"\n",
                           (unsigned long)popped.line_no, popped.text);
                }

                /* Retry pushing the previously rejected line into the wrapped slot */
                if (rbuf_push(rb, &rec) == 0) {
                    pushed++;
                }
            } else {
                break;
            }
        }
    }

    dg_getline_free(line);
    fclose(fp);

    printf("Strict FIFO pass: pushed=%lu, rejected=%lu.\n\n",
           (unsigned long)pushed, (unsigned long)rejected);
    display_rbuf(rb, "Pass 1: Strict FIFO after wrap-around");

    /* O(1) warm reset keeps the single flat allocation ready for Pass 2 */
    rbuf_clear(rb);
    printf("Cleared ring buffer in O(1) (size=%lu, is_empty=%d).\n\n",
           (unsigned long)rbuf_size(rb), rbuf_is_empty(rb));
    return 0;
}

/* Pass 2: Rolling-window mode using rbuf_push_overwrite() (tail -n N) */
static int run_rolling_window_pass(rbuf *rb, const char *filename)
{
    FILE *fp;
    char *line = NULL;
    size_t cap = 0;
    ssize_t nread;
    size_t line_no = 0;
    size_t total_records = 0;
    size_t overwrites = 0;
    rbuf_line_rec rec;
    rbuf_line_rec drained;
    size_t popped_count = 0;

    fp = fopen(filename, "rb");
    if (fp == NULL) {
        fprintf(stderr, "Error: cannot open file '%s'\n", filename);
        return -1;
    }

    while ((nread = dg_getline(&line, &cap, fp)) >= 0) {
        int rc;
        (void)nread;
        line_no++;
        if (!make_record(&rec, line_no, line)) {
            continue;
        }

        rc = rbuf_push_overwrite(rb, &rec);
        if (rc < 0) {
            dg_getline_free(line);
            fclose(fp);
            return -1;
        }
        if (rc == 1) {
            overwrites++;
        }
        total_records++;
    }

    dg_getline_free(line);
    fclose(fp);

    printf("Rolling-window pass: streamed %lu lines (%lu oldest slots overwritten).\n\n",
           (unsigned long)total_records, (unsigned long)overwrites);
    display_rbuf(rb, "Pass 2: Rolling Window (last N lines via rbuf_push_overwrite)");

    printf("\nDraining final window with rbuf_pop():\n");
    while (rbuf_pop(rb, &drained) == 0) {
        printf("  pop -> [line %2lu] %s\n",
               (unsigned long)drained.line_no, drained.text);
        popped_count++;
    }
    printf("Drained %lu items (is_empty=%d).\n",
           (unsigned long)popped_count, rbuf_is_empty(rb));
    return 0;
}

int rbuf_test(int argc, char *argv[])
{
    rbuf *rb;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <text_file>\n",
                (argc > 0) ? argv[0] : "sample_rbuf");
        return -1;
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    rb = rbuf_init(RBUF_DEMO_CAP, sizeof(rbuf_line_rec));
    if (rb == NULL) {
        fprintf(stderr, "Error: failed to initialize circular buffer\n");
        return -1;
    }

    if (run_strict_fifo_pass(rb, argv[1]) != 0) {
        rc = -1;
    } else if (run_rolling_window_pass(rb, argv[1]) != 0) {
        rc = -1;
    }

    /* Single free() releases header + backing element array together */
    rbuf_kill(rb);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] rbuf_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return rbuf_test(argc, argv);
}
#endif
