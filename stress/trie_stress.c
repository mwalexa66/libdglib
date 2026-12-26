/******************************************************************************
 * trie_stress.c - Stress test for Dogging God's 1989 intrusive LCRS trie
 * Compile: gcc -g -O0 -Wall -Wextra -I../src trie_stress.c ../src/trie.c -o trie_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./trie_stress
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

typedef struct {
    int id;
    char tag[16];
} payload;

static void free_payload(void *p, void *user_ctx)
{
    (void)user_ctx;
    trie_freenode(p);
}

static int visit_count(void *data, void *ctx)
{
    size_t *c = (size_t *)ctx;
    (void)data;
    (*c)++;
    return 0;
}

int main(void)
{
    trie *t;
    payload *p;
    void *found;
    void *old;
    char keybuf[32];
    size_t count;
    int i;

    printf("=== Dogging God Trie Stress (1989 LCRS prefix tree) ===\n");

    t = trie_init();
    assert(t);
    assert(trie_is_empty(t));

    printf("Inserting string keys...\n");
    for (i = 0; i < 50; i++) {
        p = (payload *)trie_newnode(sizeof(payload));
        assert(p);
        p->id = i;
        sprintf(p->tag, "k%02d", i);
        sprintf(keybuf, "key%02d", i);
        assert(trie_insert(t, keybuf, p) == p);
    }
    assert(trie_size(t) == 50);
    assert(trie_contains(t, "key10"));
    found = trie_search(t, "key10");
    assert(found && ((payload *)found)->id == 10);

    printf("Upsert existing...\n");
    p = (payload *)trie_newnode(sizeof(payload));
    p->id = 999;
    strcpy(p->tag, "repl");
    assert(trie_upsert(t, "key10", p, &old) == p);
    assert(old != NULL);
    trie_freenode(old);
    assert(((payload *)trie_search(t, "key10"))->id == 999);

    printf("Binary keys + longest prefix...\n");
    p = (payload *)trie_newnode(sizeof(payload));
    p->id = 42;
    assert(trie_insert_mem(t, "\x01\x02\x03", 3, p) == p);
    found = trie_longest_prefix_mem(t, "\x01\x02\x03\x04", 4, NULL);
    assert(found == p);

    printf("Prefix count and iteration...\n");
    count = trie_count_prefix(t, "key");
    assert(count == 50);
    count = 0;
    trie_prefix_foreach(t, "key", visit_count, &count);
    assert(count == 50);

    printf("Ordered walk...\n");
    found = trie_getfirst(t);
    assert(found);
    count = 0;
    while (found) {
        count++;
        found = trie_getnext(found);
    }
    assert(count == trie_size(t));

    printf("Delete some + prefix delete...\n");
    found = trie_delete(t, "key00");
    assert(found);
    trie_freenode(found);
    assert(trie_size(t) == 50); /* 50 string + 1 binary - 1 */

    trie_delete_prefix(t, "key1", free_payload, NULL);
    assert(trie_size(t) < 50);

    printf("Dump (to stdout)...\n");
    trie_dump(t, stdout, NULL, NULL);

    trie_clear(t, free_payload, NULL);
    assert(trie_is_empty(t));
    trie_kill(t, NULL, NULL);
    /*trie_kill(t,NULL);
*/
    printf("ALL TRIE STRESS PASSED - insert/upsert/prefix/walk clean. Dogging God rulez 🇹🇭\n");
    return 0;
}
