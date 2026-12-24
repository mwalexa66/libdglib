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
 * @file sample_arena.c
 * @brief Beginner guide to the region-based linear bump allocator (@c arena.c)
 *        featuring variable-size allocation, power-of-two alignment, in-place
 *        tip reallocation, LIFO scratch checkpoints, and one-shot teardown.
 *
 * Walkthrough:
 *  1. **Variable-Size Bump Allocation & Alignment**: allocates heterogeneous
 *     objects via arena_alloc(), arena_calloc(), arena_strdup(),
 *     arena_strndup(), arena_memdup(), and 64-byte cache-line-aligned
 *     arena_alloc_aligned(), verifying ownership via arena_owns().
 *  2. **Zero-Copy Tip Reallocation**: grows an array at the arena tip in place
 *     via arena_realloc_zero() (same pointer, newly added bytes zeroed) and
 *     shrinks in place via arena_realloc().
 *  3. **LIFO Scratch Checkpoints (arena_save() / arena_restore())**: creates a
 *     scoped checkpoint, allocates temporary scratch buffers (spilling across
 *     region blocks), and rewinds all scratch memory in O(1) without touching
 *     earlier persistent data.
 *  4. **Warm Reset vs Trim & Stats**: contrasts arena_clear() (keeps all
 *     chained blocks warm) with arena_trim() (frees secondary blocks back to
 *     the OS) and prints a full @c arena_stats snapshot.
 *  5. **Real-World Pattern (Optional @c argv[1] GUID file)**: parses every
 *     @c "value {GUID}" line from @c argv[1] into arena-allocated structs and
 *     strings, then frees the entire graph of allocations in ONE arena_kill()
 *     call with zero per-record @c free() loops.
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_arena.c ../lib/libdglib_static.a -lm -o sample_arena.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_arena.c ../src/arena.c ../src/dgfilemap.c \
 *       ../src/dgstr.c -o ./sample_arena
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_arena sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct guid_entry {
    const char *guid;
    const char *value;
} guid_entry;

static void print_stats(const arena *a, const char *tag)
{
    arena_stats st;
    arena_get_stats(a, &st);
    printf("  [%s] blocks=%lu, alloc=%lu B / cap=%lu B (rem=%lu B), peak=%lu B, allocs=%lu\n",
           tag,
           (unsigned long)st.block_count,
           (unsigned long)st.total_allocated,
           (unsigned long)st.total_capacity,
           (unsigned long)arena_remaining(a),
           (unsigned long)st.peak_allocated,
           (unsigned long)st.alloc_count);
}

/* Parts 1-4: Alignment, tip realloc, checkpoints, clear vs trim */
static int demo_arena_core(void)
{
    arena *a;
    char *s1;
    char *s2;
    unsigned char raw_src[4];
    unsigned char *raw_copy;
    void *aligned64;
    int *nums;
    int *grown;
    int *shrunk;
    int stack_var = 0;
    arena_mark mark;
    void *scratch1;
    void *scratch2;

    printf("=== Part 1: Variable-Size Allocation, Alignment & Geometric Growth ===\n");
    /* Start with 256-byte blocks and geometric auto_grow = 1 */
    a = arena_init_ex(256, 1);
    if (a == NULL) {
        return -1;
    }

    s1 = arena_strdup(a, "Persistent arena string");
    s2 = arena_strndup(a, "Truncated_Example_Text", 9);
    raw_src[0] = 0xDE; raw_src[1] = 0xAD; raw_src[2] = 0xBE; raw_src[3] = 0xEF;
    raw_copy = (unsigned char *)arena_memdup(a, raw_src, sizeof(raw_src));
    aligned64 = arena_alloc_aligned(a, 64, 64);

    if (s1 == NULL || s2 == NULL || raw_copy == NULL || aligned64 == NULL) {
        arena_kill(a);
        return -1;
    }

    printf("  arena_strdup   : \"%s\" (owns=%d)\n", s1, arena_owns(a, s1));
    printf("  arena_strndup  : \"%s\"\n", s2);
    printf("  arena_memdup   : %02X %02X %02X %02X\n",
           raw_copy[0], raw_copy[1], raw_copy[2], raw_copy[3]);
    printf("  aligned(64 B)  : %p (mod 64 == %lu)\n",
           aligned64, (unsigned long)(((size_t)aligned64) % 64));
    printf("  owns(&stack)   : %d (foreign pointer rejected)\n",
           arena_owns(a, &stack_var));
    print_stats(a, "after Part 1");

    printf("\n=== Part 2: Zero-Copy In-Place Tip Reallocation ===\n");
    nums = (int *)arena_calloc(a, 4, sizeof(int));
    if (nums == NULL) {
        arena_kill(a);
        return -1;
    }
    nums[0] = 10; nums[1] = 20; nums[2] = 30; nums[3] = 40;

    /* Grow at the tip: extends in place without copying and zeroes new slots */
    grown = (int *)arena_realloc_zero(a, nums, 4 * sizeof(int), 8 * sizeof(int));
    if (grown == NULL) {
        arena_kill(a);
        return -1;
    }
    printf("  Before grow: %p | After grow(4->8 ints): %p (same ptr? %s)\n",
           (void *)nums, (void *)grown,
           (grown == nums) ? "YES - zero copy!" : "relocated");
    printf("  Preserved nums[3]=%d, zeroed new slot nums[7]=%d\n",
           grown[3], grown[7]);

    /* Shrink back in place */
    shrunk = (int *)arena_realloc(a, grown, 8 * sizeof(int), 4 * sizeof(int));
    printf("  After shrink(8->4 ints): %p (same ptr? %s)\n",
           (void *)shrunk, (shrunk == grown) ? "YES" : "no");
    print_stats(a, "after Part 2");

    printf("\n=== Part 3: Scoped LIFO Checkpoints (arena_save / arena_restore) ===\n");
    mark = arena_save(a);
    print_stats(a, "checkpoint saved");

    /* Allocate temporary scratch buffers large enough to chain a second block */
    scratch1 = arena_alloc(a, 180);
    scratch2 = arena_alloc(a, 300);
    if (scratch1 == NULL || scratch2 == NULL) {
        arena_kill(a);
        return -1;
    }
    memset(scratch1, 0xAA, 180);
    memset(scratch2, 0x55, 300);
    print_stats(a, "inside scratch scope");

    /* Instant O(1) rollback discards all temporary allocations */
    arena_restore(a, mark);
    print_stats(a, "after arena_restore");
    printf("  Persistent string still intact: \"%s\" (owns(s1)=%d, owns(scratch2)=%d)\n",
           s1, arena_owns(a, s1), arena_owns(a, scratch2));

    printf("\n=== Part 4: Warm Reset (arena_clear) vs OS Trim (arena_trim) ===\n");
    arena_clear(a);
    print_stats(a, "after arena_clear (blocks kept warm)");

    arena_trim(a);
    print_stats(a, "after arena_trim  (secondary blocks freed)");

    arena_kill(a);
    return 0;
}

/* Part 5: One-shot bulk parsing of GUID file into a single arena */
static int demo_guid_bulk_parse(const char *filename)
{
    dg_filemap *fm;
    arena *a;
    guid_entry *entries = NULL;
    size_t count = 0;
    size_t cap = 8;
    char stack_buf[1024];
    size_t i;

    fm = dg_mopen(filename);
    if (fm == NULL) {
        fprintf(stderr, "Error: cannot open/map file '%s'\n", filename);
        return -1;
    }

    a = arena_init(4096);
    if (a == NULL) {
        dg_mclose(fm);
        return -1;
    }

    entries = (guid_entry *)arena_calloc(a, cap, sizeof(guid_entry));
    if (entries == NULL) {
        arena_kill(a);
        dg_mclose(fm);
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
        char *key_tok;
        char *key_end;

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
                arena_kill(a);
                dg_mclose(fm);
                return -1;
            }
            heap_tmp = 1;
        }

        dg_strtrim(line_buf);
        val_tok = dg_strtok_r(line_buf, " \t", &saveptr);
        key_tok = dg_strtok_r(NULL, " \t", &saveptr);

        if (val_tok != NULL && key_tok != NULL) {
            if (key_tok[0] == '{') {
                key_tok++;
            }
            key_end = dg_strend(key_tok);
            if (key_end > key_tok && key_end[-1] == '}') {
                key_end[-1] = '\0';
            }
            if (key_tok[0] != '\0' && val_tok[0] != '\0') {
                if (count == cap) {
                    size_t new_cap = cap * 2;
                    guid_entry *grown = (guid_entry *)arena_realloc_zero(
                        a, entries,
                        cap * sizeof(guid_entry),
                        new_cap * sizeof(guid_entry));
                    if (grown == NULL) {
                        if (heap_tmp) {
                            dg_strfree(line_buf);
                        }
                        arena_kill(a);
                        dg_mclose(fm);
                        return -1;
                    }
                    entries = grown;
                    cap = new_cap;
                }
                entries[count].guid  = arena_strdup(a, key_tok);
                entries[count].value = arena_strdup(a, val_tok);
                if (entries[count].guid == NULL || entries[count].value == NULL) {
                    if (heap_tmp) {
                        dg_strfree(line_buf);
                    }
                    arena_kill(a);
                    dg_mclose(fm);
                    return -1;
                }
                count++;
            }
        }

        if (heap_tmp) {
            dg_strfree(line_buf);
        }
        if (dg_mskip(fm, advance) != 0) {
            break;
        }
    }

    printf("\n=== Part 5: Bulk-Parsed '%s' Into 1 Arena (0 Per-String free() Calls!) ===\n",
           filename);
    for (i = 0; i < count; i++) {
        printf("  [%lu] Key = %s, Value = %s\n",
               (unsigned long)(i + 1), entries[i].guid, entries[i].value);
    }
    print_stats(a, "after bulk parse");

    /* ONE arena_kill() releases the array + every string in O(blocks)! */
    arena_kill(a);
    dg_mclose(fm);
    printf("Released all %lu records + strings in a single arena_kill() call.\n",
           (unsigned long)count);
    return 0;
}

int arena_test(int argc, char *argv[])
{
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (demo_arena_core() != 0) {
        rc = -1;
    } else if (argc >= 2 && argv[1] != NULL && argv[1][0] != '\0') {
        if (demo_guid_bulk_parse(argv[1]) != 0) {
            rc = -1;
        }
    }

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] arena_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return arena_test(argc, argv);
}
#endif
