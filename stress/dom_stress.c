/******************************************************************************
 * dom_stress.c - Stress test for Dogging God's 1989 hierarchical DOM tree
 * Compile: gcc -g -O0 -Wall -Wextra -I../src dom_stress.c ../src/dom.c -o dom_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./dom_stress
 * Ends with dom_pool_shutdown().
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

typedef struct {
    char name[32];
    int id;
} node_data;

static int visit_count(void *node, void *ctx)
{
    size_t *c = (size_t *)ctx;
    (void)node;
    (*c)++;
    return 0;
}

int main(void)
{
    dom_tree *t;
    void *root, *a, *b, *c, *d;
    node_data *nd;
    dom_iter it;
    void *n;
    size_t count;

    printf("=== Dogging God DOM Stress (1989 hierarchical tree + pool) ===\n");

    t = dom_init();
    assert(t);

    root = dom_newnode(sizeof(node_data));
    assert(root);
    nd = (node_data *)root;
    strcpy(nd->name, "ROOT");
    nd->id = 0;
    assert(dom_set_root(t, root) == root);
    assert(dom_size(t) == 1);

    a = dom_newnode(sizeof(node_data));
    b = dom_newnode(sizeof(node_data));
    c = dom_newnode(sizeof(node_data));
    d = dom_newnode(sizeof(node_data));
    assert(a && b && c && d);

    ((node_data *)a)->id = 1; strcpy(((node_data *)a)->name, "A");
    ((node_data *)b)->id = 2; strcpy(((node_data *)b)->name, "B");
    ((node_data *)c)->id = 3; strcpy(((node_data *)c)->name, "C");
    ((node_data *)d)->id = 4; strcpy(((node_data *)d)->name, "D");

    assert(dom_append_child(t, root, a) == a);
    assert(dom_append_child(t, root, b) == b);
    assert(dom_append_child(t, a, c) == c);
    assert(dom_insert_after(t, c, d) == d);

    assert(dom_size(t) == 5);
    assert(dom_child_count(root) == 2);
    assert(dom_depth(c) == 2);
    assert(dom_is_ancestor(root, c));

    printf("Children iteration...\n");
    dom_iter_children(&it, root);
    count = 0;
    while ((n = dom_iter_next(&it)) != NULL)
        count++;
    assert(count == 2);

    printf("Pre-order traverse...\n");
    count = 0;
    assert(dom_traverse(root, DOM_TRAVERSE_PRE, visit_count, &count) == 0);
    assert(count == 5);

    printf("Delete a subtree...\n");
    assert(dom_delete(t, a, NULL, NULL) == 0);
    assert(dom_size(t) == 2); /* root + b */

    printf("Dump...\n");
    dom_dump(t, stdout, NULL, NULL);

    dom_clear(t, NULL, NULL);
    assert(dom_size(t) == 0);
    dom_kill(t, NULL, NULL);

    dom_pool_shutdown();

    printf("ALL DOM STRESS PASSED - hierarchy, pool, traverse clean. Dogging God rulez 🇹🇭\n");
    return 0;
}
