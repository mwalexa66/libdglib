/******************************************************************************
 * heap_stress.c - Stress test for Dogging God's 1989 intrusive binary heap
 * Compile: gcc -g -O0 -Wall -Wextra -I../src heap_stress.c ../src/heap.c -o heap_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./heap_stress
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include "libdglib.h"

typedef struct {
    int priority;
    int id;
} item;

static int cmp_item(const void *a, const void *b, void *user_ctx)
{
    const item *ia = (const item *)a;
    const item *ib = (const item *)b;
    (void)user_ctx;
    return (ia->priority > ib->priority) - (ia->priority < ib->priority);
}

static void free_item(void *p, void *user_ctx)
{
    (void)user_ctx;
    heap_freenode(p);
}

int main(void)
{
    heap *h;
    item *it;
    void *p;
    int i;
    int last_prio;

    printf("=== Dogging God Heap Stress (1989 priority queue) ===\n");

    h = heap_init(0, cmp_item);
    assert(h);
    assert(heap_is_empty(h));

    printf("Pushing 100 items...\n");
    for (i = 0; i < 100; i++) {
        it = (item *)heap_newnode(sizeof(item));
        assert(it);
        it->priority = (i * 17) % 100; /* mixed priorities */
        it->id = i;
        assert(heap_push(h, it) == it);
    }
    assert(heap_size(h) == 100);

    printf("Peek and pop in order...\n");
    last_prio = -1;
    while ((p = heap_pop(h)) != NULL) {
        it = (item *)p;
        assert(it->priority >= last_prio);
        last_prio = it->priority;
        heap_freenode(it);
    }
    assert(heap_is_empty(h));

    printf("Push, update, arbitrary remove...\n");
    for (i = 0; i < 50; i++) {
        it = (item *)heap_newnode(sizeof(item));
        it->priority = 100 - i;
        it->id = i;
        heap_push(h, it);
    }

    /* update one to highest priority */
    it = (item *)heap_at(h, 10);
    if (it) {
        it->priority = -1000;
        assert(heap_update(h, it) == it);
        assert(heap_peek(h) == it);
    }

    /* remove a few */
    for (i = 0; i < 5; i++) {
        p = heap_first(h);
        if (p) {
            assert(heap_remove(h, p) == p);
            heap_freenode(p);
        }
    }

    heap_clear(h, free_item, NULL);
    assert(heap_is_empty(h));
    heap_kill(h, NULL, NULL);

    printf("ALL HEAP STRESS PASSED - sift, update, remove clean. Dogging God rulez 🇹🇭\n");
    return 0;
}
