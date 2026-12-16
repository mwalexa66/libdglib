/******************************************************************************
 * mpool_stress.c - Stress test for Dogging God's 1989 fixed-block memory pool
 * Compile: gcc -g -O0 -Wall -Wextra -I../src mpool_stress.c ../src/mpool.c -o mpool_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./mpool_stress
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

#define BLOCK 64
#define CHUNK 32
#define N 1000

int main(void)
{
    mpool *p;
    void *ptrs[N];
    int i;
    size_t active;

    printf("=== Dogging God MPool Stress (1989 slab pool) ===\n");

    p = mpool_init(BLOCK, CHUNK);
    assert(p != NULL);
    assert(mpool_block_size(p) == BLOCK);
    assert(mpool_active_count(p) == 0);

    printf("Allocating %d blocks...\n", N);
    for (i = 0; i < N; i++) {
        ptrs[i] = mpool_malloc(p, BLOCK);
        assert(ptrs[i] != NULL);
        assert(mpool_owns(p, ptrs[i]));
        memset(ptrs[i], 0xAB, BLOCK);
    }
    active = mpool_active_count(p);
    assert(active == (size_t)N);

    printf("Freeing every other...\n");
    for (i = 0; i < N; i += 2) {
        mpool_free(p, ptrs[i]);
        ptrs[i] = NULL;
    }

    printf("Reallocating freed slots...\n");
    for (i = 0; i < N; i += 2) {
        ptrs[i] = mpool_malloc(p, 16);
        assert(ptrs[i] != NULL);
        assert(mpool_owns(p, ptrs[i]));
    }
    assert(mpool_active_count(p) == active);

    printf("calloc test...\n");
    {
        void *z = mpool_calloc(p, 1, 8);
        assert(z);
        assert(*(unsigned char *)z == 0);
        mpool_free(p, z);
    }

    printf("Clear and reuse...\n");
    mpool_clear(p);
    assert(mpool_active_count(p) == 0);
    for (i = 0; i < 100; i++) {
        void *b = mpool_malloc(p, BLOCK);
        assert(b && mpool_owns(p, b));
        mpool_free(p, b);
    }

    printf("Edges...\n");
    assert(mpool_init(0, 10) == NULL);
    assert(mpool_malloc(p, BLOCK + 1) == NULL);
    assert(mpool_malloc(NULL, 8) == NULL);
    mpool_free(p, NULL);
    mpool_free(NULL, ptrs[0]);

    mpool_kill(p);
    mpool_kill(NULL);
    mpool_clear(NULL);

    printf("ALL MPOOL STRESS PASSED - slabs, free list, clear clean. Dogging God rulez 🇹🇭\n");
    return 0;
}
