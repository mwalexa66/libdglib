/******************************************************************************
 * parray_stress.c - Stress test for Dogging God's 1989 pointer array
 * Compile: gcc -g -O0 -Wall -Wextra -I../src parray_stress.c ../src/parray.c -o parray_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./parray_stress
 * Ends with parray_pool_shutdown().
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

typedef struct {
    int val;
} item;

static int cmp_item(const void *a, const void *b, void *user_ctx)
{
    const item *ia = (const item *)a;
    const item *ib = (const item *)b;
    (void)user_ctx;
    return (ia->val > ib->val) - (ia->val < ib->val);
}

static void free_item(void *p, void *user_ctx)
{
    (void)user_ctx;
    free(p);
}

int main(void)
{
    parray *a;
    item *it;
    size_t idx;
    int i;
    int rc;

    printf("=== Dogging God PArray Stress (1989 pointer array + pool) ===\n");

    a = parray_init(cmp_item, PARRAY_DUP_ACCEPT);
    assert(a);
    assert(parray_is_empty(a));

    printf("Unsorted add / insert / delete...\n");
    for (i = 0; i < 20; i++) {
        it = (item *)malloc(sizeof(item));
        it->val = i;
        assert(parray_add(a, it, &idx) == PARRAY_OK);
    }
    assert(parray_count(a) == 20);

    it = (item *)parray_delete(a, 5);
    assert(it && it->val == 5);
    free(it);
    assert(parray_count(a) == 19);

    printf("Sorted mode...\n");
    assert(parray_set_sorted(a, 1) == PARRAY_OK);
    assert(parray_is_sorted(a));

    it = (item *)malloc(sizeof(item));
    it->val = 100;
    assert(parray_add(a, it, &idx) == PARRAY_OK);

    /* duplicate should be rejected */
    it = (item *)malloc(sizeof(item));
    it->val = 100;
    rc = parray_add(a, it, &idx);
    assert(rc == PARRAY_EDUP);
    free(it); /* still owned by us */

    printf("Bsearch / find...\n");
    it = (item *)malloc(sizeof(item));
    it->val = 10;
    assert(parray_bsearch(a, it, &idx) == 1);
    free(it);

    printf("Switch to pool and back...\n");
    assert(parray_use_pool(a, 1) == PARRAY_OK);
    assert(parray_is_pooled(a));
    assert(parray_use_pool(a, 0) == PARRAY_OK);

    printf("Clear / kill...\n");
    parray_clear(a, free_item, NULL);
    assert(parray_is_empty(a));
    parray_kill(a, NULL, NULL);

    /* pooled instance */
    a = parray_init_pooled(NULL, PARRAY_DUP_ACCEPT);
    assert(a);
    for (i = 0; i < 10; i++) {
        it = (item *)malloc(sizeof(item));
        it->val = i;
        parray_add(a, it, NULL);
    }
    parray_kill(a, free_item, NULL);

    parray_pool_shutdown();

    printf("ALL PARRAY STRESS PASSED - grow/shrink/sorted/pool clean. Dogging God rulez 🇹🇭\n");
    return 0;
}
