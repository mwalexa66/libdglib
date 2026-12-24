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
 * @file sample_bitset.c
 * @brief Beginner sample demonstrating the dynamic arbitrary-width @c bitset
 *        (@c bitset.c) with small-buffer optimization, word-level set algebra,
 *        fast bit-scanning, and a Sieve of Eratosthenes prime finder.
 *
 * Walkthrough:
 *  1. **Small-Buffer Optimization & Bit/Range Ops**: allocates a 24-bit mask
 *     stored inline inside @c inline_words (zero secondary heap allocation),
 *     exercising bitset_set(), bitset_clear_bit(), bitset_toggle(),
 *     bitset_test(), bitset_set_range(), bitset_clear_range(),
 *     bitset_set_all(), bitset_clear(), bitset_count(), bitset_any(),
 *     bitset_none(), bitset_all(), bitset_to_str(), bitset_from_str(), and
 *     bitset_equals().
 *  2. **Word-Level Set Algebra**: demonstrates bitset_clone(), bitset_copy(),
 *     bitset_or() (union), bitset_and() (intersection), bitset_xor()
 *     (symmetric diff), bitset_diff() (difference), bitset_not() (complement),
 *     and bitset_is_subset().
 *  3. **Dynamic Growth & Fast Bit Scanning**: grows a bitset past inline
 *     storage via bitset_set_grow() and bitset_resize(), then scans set/clear
 *     bits with bitset_find_first(), bitset_find_next(),
 *     bitset_find_first_zero(), and bitset_for_each().
 *  4. **Real-World Demo — Sieve of Eratosthenes**: computes and prints all
 *     prime numbers up to 100 in 101 bits (~16 bytes of storage!).
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_bitset.c ../lib/libdglib_static.a -lm -o sample_bitset.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_bitset.c ../src/bitset.c -o ./sample_bitset
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_bitset
 * @endcode
 */

#include "libdglib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_bits(const char *label, const bitset *bs)
{
    char buf[128];
    (void)bitset_to_str(bs, buf, sizeof(buf));
    printf("  %-18s: %s (count=%lu / size=%lu)\n",
           label,
           buf,
           (unsigned long)bitset_count(bs),
           (unsigned long)bitset_size(bs));
}

static int visit_print_bit(size_t bit, void *user_ctx)
{
    size_t *visited = (size_t *)user_ctx;
    if (visited != NULL) {
        (*visited)++;
    }
    printf(" %lu", (unsigned long)bit);
    return 0;
}

/* Part 1: Inline SBO storage, single-bit ops, ranges, and string round-trip */
static int demo_basic_ops(void)
{
    bitset *bs;
    bitset *parsed;
    char str_buf[64];

    printf("=== Part 1: Inline Small-Buffer Optimization & Bit/Range Ops ===\n");
    bs = bitset_init(24);
    if (bs == NULL) {
        return -1;
    }

    printf("Created 24-bit bitset: inline storage? %s (cap_words=%lu)\n",
           (bs->words == bs->inline_words) ? "YES (0 extra malloc)" : "heap",
           (unsigned long)bs->cap_words);
    printf("Initial state: none=%d, any=%d, all=%d\n",
           bitset_none(bs), bitset_any(bs), bitset_all(bs));

    (void)bitset_set(bs, 0);
    (void)bitset_set(bs, 3);
    (void)bitset_set_range(bs, 8, 16);   /* Set bits [8..15] */
    (void)bitset_clear_range(bs, 10, 13);/* Clear bits [10..12] */
    (void)bitset_toggle(bs, 3);          /* Flip bit 3 back to 0 */
    (void)bitset_toggle(bs, 23);         /* Flip top bit 23 to 1 */
    (void)bitset_clear_bit(bs, 8);
    print_bits("After edits", bs);
    printf("  bitset_test(0)=%d, bitset_test(3)=%d, bitset_test(23)=%d\n",
           bitset_test(bs, 0), bitset_test(bs, 3), bitset_test(bs, 23));

    /* String round-trip: bitset_to_str() -> bitset_from_str() -> bitset_equals() */
    (void)bitset_to_str(bs, str_buf, sizeof(str_buf));
    parsed = bitset_from_str(str_buf);
    if (parsed == NULL) {
        bitset_kill(bs);
        return -1;
    }
    printf("  bitset_from_str round-trip equals original? %d\n",
           bitset_equals(bs, parsed));
    bitset_kill(parsed);

    /* Bulk fill & clear */
    bitset_set_all(bs);
    printf("  After bitset_set_all(): all=%d, count=%lu\n",
           bitset_all(bs), (unsigned long)bitset_count(bs));
    bitset_clear(bs);
    printf("  After bitset_clear()  : none=%d, count=%lu\n\n",
           bitset_none(bs), (unsigned long)bitset_count(bs));

    bitset_kill(bs);
    return 0;
}

/* Part 2: Word-level bitwise set algebra */
static int demo_set_algebra(void)
{
    bitset *a;
    bitset *b;
    bitset *tmp;

    printf("=== Part 2: Word-Level Set Algebra (AND, OR, XOR, DIFF, NOT) ===\n");
    a = bitset_from_str("111100001010");
    b = bitset_from_str("001111000110");
    tmp = bitset_init(12);
    if (a == NULL || b == NULL || tmp == NULL) {
        bitset_kill(a);
        bitset_kill(b);
        bitset_kill(tmp);
        return -1;
    }

    print_bits("Set A", a);
    print_bits("Set B", b);

    (void)bitset_copy(tmp, a);
    (void)bitset_or(tmp, b);
    print_bits("A OR  B (union)", tmp);
    printf("  bitset_is_subset(A, A|B) = %d, bitset_is_subset(A|B, A) = %d\n",
           bitset_is_subset(a, tmp), bitset_is_subset(tmp, a));

    (void)bitset_copy(tmp, a);
    (void)bitset_and(tmp, b);
    print_bits("A AND B (inter)", tmp);

    (void)bitset_copy(tmp, a);
    (void)bitset_xor(tmp, b);
    print_bits("A XOR B (symdiff)", tmp);

    (void)bitset_copy(tmp, a);
    (void)bitset_diff(tmp, b);
    print_bits("A \\ B   (diff)", tmp);

    bitset_kill(tmp);
    tmp = bitset_clone(a);
    if (tmp != NULL) {
        bitset_not(tmp);
        print_bits("NOT A   (comp)", tmp);
        bitset_kill(tmp);
    }
    printf("\n");

    bitset_kill(b);
    bitset_kill(a);
    return 0;
}

/* Part 3: Automatic heap growth beyond inline_words & fast bit scanning */
static int demo_growth_and_scanning(void)
{
    bitset *bs;
    size_t idx;
    size_t first_zero;
    size_t visited = 0;

    printf("=== Part 3: Dynamic Growth & Fast Bit Scanning ===\n");
    bs = bitset_init(16);
    if (bs == NULL) {
        return -1;
    }
    printf("Start (16 bits) : inline=%d\n", (bs->words == bs->inline_words) ? 1 : 0);

    (void)bitset_set(bs, 0);
    (void)bitset_set(bs, 1);
    (void)bitset_set(bs, 2);
    (void)bitset_set(bs, 7);

    /* Auto-grow past inline_words capacity */
    if (bitset_set_grow(bs, 500) != 0 || bitset_resize(bs, 512) != 0) {
        bitset_kill(bs);
        return -1;
    }
    printf("Grown (512 bits): inline=%d (spilled transparently to heap), count=%lu\n",
           (bs->words == bs->inline_words) ? 1 : 0,
           (unsigned long)bitset_count(bs));

    first_zero = bitset_find_first_zero(bs);
    printf("  bitset_find_first_zero() = %lu\n", (unsigned long)first_zero);

    printf("  bitset_find_first / find_next:");
    for (idx = bitset_find_first(bs);
         idx != BITSET_NPOS;
         idx = bitset_find_next(bs, idx)) {
        printf(" %lu", (unsigned long)idx);
    }
    printf("\n");

    printf("  bitset_for_each() callback   :");
    (void)bitset_for_each(bs, visit_print_bit, &visited);
    printf("  (visited=%lu)\n\n", (unsigned long)visited);

    bitset_kill(bs);
    return 0;
}

/* Part 4: Classic Sieve of Eratosthenes (primes <= 100 in 101 bits) */
static int demo_prime_sieve(void)
{
    const size_t limit = 100;
    bitset *is_prime;
    size_t p;
    size_t m;
    size_t visited = 0;

    printf("=== Part 4: Sieve of Eratosthenes (Primes <= %lu in %lu bits) ===\n",
           (unsigned long)limit, (unsigned long)(limit + 1));

    is_prime = bitset_init(limit + 1);
    if (is_prime == NULL) {
        return -1;
    }

    bitset_set_all(is_prime);
    (void)bitset_clear_bit(is_prime, 0);
    (void)bitset_clear_bit(is_prime, 1);

    for (p = 2; p * p <= limit; p++) {
        if (bitset_test(is_prime, p)) {
            for (m = p * p; m <= limit; m += p) {
                (void)bitset_clear_bit(is_prime, m);
            }
        }
    }

    printf("Primes (%lu total):", (unsigned long)bitset_count(is_prime));
    (void)bitset_for_each(is_prime, visit_print_bit, &visited);
    printf("\n");

    bitset_kill(is_prime);
    return 0;
}

int bitset_sample_test(int argc, char *argv[])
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

    if (demo_basic_ops() != 0 ||
        demo_set_algebra() != 0 ||
        demo_growth_and_scanning() != 0 ||
        demo_prime_sieve() != 0) {
        rc = -1;
    }

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] bitset_sample_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return bitset_sample_test(argc, argv);
}
#endif
