/******************************************************************************
 * bitset_stress.c - Stress test for Dogging God's 1989 dynamic bitset
 * Compile: gcc -g -O0 -Wall -Wextra -I../src bitset_stress.c ../src/bitset.c -o bitset_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./bitset_stress
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

static int visit_count(size_t bit, void *ctx)
{
    size_t *c = (size_t *)ctx;
    (void)bit;
    (*c)++;
    return 0;
}

int main(void)
{
    bitset *a, *b, *c;
    char buf[128];
    size_t count;
    size_t i;

    printf("=== Dogging God Bitset Stress (1989 SWAR bitset) ===\n");

    a = bitset_init(100);
    assert(a);
    assert(bitset_size(a) == 100);
    assert(bitset_none(a));

    printf("Set / test / grow / range...\n");
    assert(bitset_set(a, 0) == 0);
    assert(bitset_set(a, 63) == 0);
    assert(bitset_set(a, 99) == 0);
    assert(bitset_test(a, 0) && bitset_test(a, 63) && bitset_test(a, 99));
    assert(bitset_count(a) == 3);

    assert(bitset_set_grow(a, 200) == 0);
    assert(bitset_size(a) == 201);
    assert(bitset_test(a, 200));

    assert(bitset_set_range(a, 10, 20) == 0);
    assert(bitset_count(a) >= 13);

    printf("Algebra + equals + subset...\n");
    b = bitset_clone(a);
    assert(b && bitset_equals(a, b));

    bitset_clear(b);
    bitset_set_range(b, 0, 50);
    assert(bitset_or(a, b) == 0);
    assert(bitset_and(a, b) == 0);
    assert(bitset_is_subset(b, a));

    printf("Find first / next / for_each...\n");
    i = bitset_find_first(a);
    assert(i != BITSET_NPOS);
    count = 0;
    bitset_for_each(a, visit_count, &count);
    assert(count == bitset_count(a));

    printf("String round-trip...\n");
    c = bitset_from_str("1011001");
    assert(c);
    assert(bitset_to_str(c, buf, sizeof(buf)) == 7);
    assert(strcmp(buf, "1011001") == 0);
    bitset_kill(c);

    printf("Resize down + kill...\n");
    assert(bitset_resize(a, 32) == 0);
    assert(bitset_size(a) == 32);
    bitset_kill(a);
    bitset_kill(b);
    bitset_kill(NULL);

    printf("ALL BITSET STRESS PASSED - set/range/algebra/find clean. Dogging God rulez 🇹🇭\n");
    return 0;
}
