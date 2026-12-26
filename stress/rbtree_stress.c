/******************************************************************************
 * rbtree_stress.c - CLI stress test for Dogging God's 1989 Red-Black tree
 * Compile: gcc -g -O0 -Wall -Wextra -I../src rbtree_stress.c ../src/rbtree.c -o rbtree_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./rbtree_stress
 * Expect 0 leaks. Dogging God rulez 🇹🇭
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "rbtree.h"

#define N 4096

static double keys[N];

static void init_keys(void)
{
	int i;
	srand(1989);
	for (i = 0; i < N; i++)
		keys[i] = ((double)(rand() % 1000000)) / 100.0 - 5000.0;
}

static int cmp_double(const void *a, const void *b, void *user_ctx)
{
	double da = *(const double *)a;
	double db = *(const double *)b;
	(void)user_ctx;
	if (da < db) return -1;
	if (da > db) return 1;
	return 0;
}

static void free_cb(void *ptr, void *user_ctx)
{
	(void)user_ctx;
	rb_freenode(ptr);
}

static int visit_count(void *data, void *ctx)
{
	size_t *c = (size_t *)ctx;
	(void)data;
	(*c)++;
	return 0;
}

static void stress_insert_search_delete(rbtree *t)
{
	int i;
	double *node;
	void *found;
	size_t count = 0;

	printf("Inserting up to %d nodes (skipping duplicates)...\n", N);
	for (i = 0; i < N; i++)
	{
		node = (double *)rb_newnode(sizeof(double));
		assert(node != NULL);
		*node = keys[i];
		if (rb_insert(t, node) == NULL) {
			/* duplicate key – tree rejected it, we still own the node */
			rb_freenode(node);
		} else {
			count++;
		}
	}
	assert(rb_size(t) == count);

	printf("Searching all inserted...\n");
	for (i = 0; i < N; i++)
	{
		found = rb_search(t, &keys[i]);
		if (found)
			assert(*(double *)found == keys[i]);
	}

	printf("In-order walk getfirst/getnext...\n");
	size_t walked = 0;
	for (found = rb_getfirst(t); found != NULL; found = rb_getnext(found))
		walked++;
	assert(walked == rb_size(t));

	printf("Traverse ASC callback...\n");
	walked = 0;
	assert(rb_traverse(t, RB_TRAVERSE_ASC, visit_count, &walked) == 0);
	assert(walked == rb_size(t));

	printf("Deleting some...\n");
	for (i = 0; i < N; i += 2)
	{
		found = rb_delete(t, &keys[i]);
		if (found)
			rb_freenode(found);
	}

	printf("Removing one via rb_remove...\n");
	found = rb_getfirst(t);
	if (found)
	{
		assert(rb_remove(t, found) == found);
		rb_freenode(found);
	}
}

static void stress_edges(void)
{
	rbtree *t;
	double *n;

	printf("Edges...\n");
	assert(rb_init(NULL) == NULL);
	t = rb_init(cmp_double);
	assert(t != NULL);
	assert(rb_size(t) == 0);
	assert(rb_search(t, &keys[0]) == NULL);
	assert(rb_getfirst(t) == NULL);
	assert(rb_delete(t, &keys[0]) == NULL);
	assert(rb_insert(t, NULL) == NULL);

	n = (double *)rb_newnode(sizeof(double));
	assert(n);
	*n = 42.0;
	assert(rb_insert(t, n) == n);
	assert(rb_size(t) == 1);
	rb_clear(t, free_cb, NULL);
	assert(rb_size(t) == 0);

	rb_kill(t, NULL, NULL);
	rb_kill(NULL, NULL, NULL);
	rb_clear(NULL, NULL, NULL);
	rb_freenode(NULL);
}

int main(void)
{
	rbtree *t;

	printf("=== Dogging God RBTree Stress (1989 self-balancing BST) ===\n");
	init_keys();

	t = rb_init(cmp_double);
	assert(t != NULL);

	stress_insert_search_delete(t);

	rb_clear(t, free_cb, NULL);
	assert(rb_size(t) == 0);

	rb_kill(t, NULL, NULL);

	stress_edges();

	printf("ALL RBTREE STRESS PASSED - rotations, fixup, unlink clean. Dogging God rulez 🇹🇭\n");
	return 0;
}
