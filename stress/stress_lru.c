/* stress_lru.c — Valgrind harness for the LRU.
 * gcc -std=c89 -Wall -O0 -g -I. stress_lru.c htab.c dlist.c mpool.c lru.c -o stress_lru
 * valgrind --leak-check=full --show-leak-kinds=all ./stress_lru
 */
#include "libdglib.h"
#include "lru.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails = 0;
static int evict_count = 0;
static int free_key_count = 0;
static int free_val_count = 0;

#define CHECK(c, m) do { if (!(c)) { fprintf(stderr, "FAIL: %s\n", m); fails++; } } while (0)

static void on_evict(void *k, void *v, void *ctx)
{
    (void)k; (void)v; (void)ctx;
    evict_count++;
}

static void free_key(void *p, void *ctx) { (void)ctx; free_key_count++; free(p); }
static void free_val(void *p, void *ctx) { (void)ctx; free_val_count++; free(p); }

static int visit_count(void *k, void *v, size_t hits, void *ctx)
{
    int *n = (int *)ctx;
    (void)k; (void)v; (void)hits;
    (*n)++;
    return 0;
}

int main(void)
{
    lru *c;
    char *k1, *k2, *k3, *k4;
    void *old = NULL;
    int found;
    int nvisit = 0;
    lru_stats st;

    c = lru_init(3, NULL, NULL, free_key, free_val);
    CHECK(c != NULL, "init");
    lru_set_evict_cb(c, on_evict, NULL);

    k1 = strdup("a"); k2 = strdup("b"); k3 = strdup("c"); k4 = strdup("d");

    CHECK(lru_put(c, k1, strdup("1"), NULL) == 0, "put a");
    CHECK(lru_put(c, k2, strdup("2"), NULL) == 0, "put b");
    CHECK(lru_put(c, k3, strdup("3"), NULL) == 0, "put c");
    CHECK(lru_size(c) == 3, "full");
    CHECK(lru_is_full(c) == 1, "is_full");

    /* eviction on 4th */
    CHECK(lru_put(c, k4, strdup("4"), NULL) == 0, "put d (evict)");
    CHECK(evict_count == 1, "evict cb");
    CHECK(lru_contains(c, "a") == 0, "a gone");
    CHECK(lru_contains(c, "d") == 1, "d present");

    /* update promotes and returns old */
    CHECK(lru_put(c, strdup("b"), strdup("22"), &old) == 1, "update b");
    CHECK(old != NULL, "old value");
    free(old);
    CHECK(strcmp((char *)lru_mru_key(c), "b") == 0, "b is MRU");

    /* get promotes */
    CHECK(strcmp((char *)lru_get(c, "c"), "3") == 0, "get c");
    CHECK(strcmp((char *)lru_mru_key(c), "c") == 0, "c is MRU");

    /* peek does not promote */
    (void)lru_peek(c, "d");
    CHECK(strcmp((char *)lru_mru_key(c), "c") == 0, "peek no promote");

    /* touch */
    CHECK(lru_touch(c, "d") == 1, "touch d");
    CHECK(strcmp((char *)lru_mru_key(c), "d") == 0, "d is MRU");

    /* extract */
    {
        void *ek = NULL;
        void *ev = lru_extract(c, "b", &ek);
        CHECK(ev != NULL && ek != NULL, "extract");
        free(ek); free(ev);
    }

    /* delete */
    CHECK(lru_delete(c, "c") == 1, "delete c");
    CHECK(lru_contains(c, "c") == 0, "c gone");

    /* resize down */
    CHECK(lru_resize(c, 1) == LRU_OK, "resize");
    CHECK(lru_size(c) <= 1, "resized");

    /* foreach */
    nvisit = 0;
    lru_foreach_mru(c, visit_count, &nvisit);
    CHECK(nvisit == (int)lru_size(c), "foreach");

    /* stats */
    lru_get_stats(c, &st);
    CHECK(st.size == lru_size(c), "stats size");

    /* get_found with NULL value */
    lru_put(c, strdup("nullv"), NULL, NULL);
    found = lru_get_found(c, "nullv", &old);
    CHECK(found == 1 && old == NULL, "cached NULL");

    lru_clear(c, NULL);
    CHECK(lru_is_empty(c) == 1, "clear");
    lru_kill(c, NULL);

    /* second cache, no free fns, just exercise evict_n / mru/lru accessors */
    c = lru_init(2, NULL, NULL, NULL, NULL);
    lru_put(c, "x", "1", NULL);
    lru_put(c, "y", "2", NULL);
    CHECK(lru_evict_n(c, 5) == 2, "evict_n");
    CHECK(lru_is_empty(c) == 1, "empty after evict_n");
    lru_kill(c, NULL);

    printf("LRU stress done. Failures: %d  (evicts=%d free_key=%d free_val=%d)\n",
           fails, evict_count, free_key_count, free_val_count);
    return fails ? 1 : 0;
}