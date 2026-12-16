/******************************************************************************
 * arena_stress.c - Stress test for Dogging God's 1989 linear arena allocator
 * Compile: gcc -g -O0 -Wall -Wextra -I../src arena_stress.c ../src/arena.c -o arena_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./arena_stress
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

int main(void)
{
    arena *a;
    void *p1, *p2, *p3;
    char *s;
    arena_mark mark;
    arena_stats st;
    int i;

    printf("=== Dogging God Arena Stress (1989 bump allocator) ===\n");

    a = arena_init(4096);
    assert(a);
    assert(arena_block_count(a) == 1);

    printf("Basic alloc / calloc / strdup...\n");
    p1 = arena_alloc(a, 100);
    assert(p1 && arena_owns(a, p1));
    p2 = arena_calloc(a, 10, 8);
    assert(p2 && *(char *)p2 == 0);
    s = arena_strdup(a, "VTBS Bangkok");
    assert(s && strcmp(s, "VTBS Bangkok") == 0);

    printf("Checkpoint restore...\n");
    mark = arena_save(a);
    p3 = arena_alloc(a, 200);
    assert(p3);
    arena_restore(a, mark);
    assert(!arena_owns(a, p3)); /* rolled back */
    assert(arena_owns(a, p1));

    printf("Tip realloc...\n");
    p1 = arena_realloc(a, p1, 100, 150);
    assert(p1);

    printf("Force new block...\n");
    for (i = 0; i < 20; i++) {
        void *big = arena_alloc(a, 3000);
        assert(big);
    }
    assert(arena_block_count(a) > 1);

    arena_get_stats(a, &st);
    printf("Blocks: %zu, allocated: %zu, capacity: %zu\n",
           st.block_count, st.total_allocated, st.total_capacity);

    printf("Clear and reuse...\n");
    arena_clear(a);
    assert(arena_allocated(a) == 0);
    p1 = arena_alloc(a, 50);
    assert(p1 && arena_owns(a, p1));

    arena_trim(a);
    assert(arena_block_count(a) == 1);

    arena_kill(a);
    arena_kill(NULL);

    printf("ALL ARENA STRESS PASSED - bump, restore, trim clean. Dogging God rulez 🇹🇭\n");
    return 0;
}
