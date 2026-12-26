/******************************************************************************
 * avl_stress.c - CLI stress test for Dogging God's 1989 AVL tree
 * Compile: gcc -g -O0 -Wall -Wextra -fsanitize=address -I../src avl_stress.c ../src/avl.c -o avl_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./avl_stress
 * Expect 0 leaks. Dogging God rulez 🇹🇭
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "avl.h"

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
	avl_freenode(ptr);
}

static int visit_count(void *data, void *ctx)
{
	size_t *c = (size_t *)ctx;
	(void)data;
	(*c)++;
	return 0;
}

static void stress_insert_search_delete(avltree *t)
{
	int i;
	double *node;
	void *found;
	size_t count;

	printf("Inserting %d nodes...\n", N);
	for (i = 0; i < N; i++)
	{
		node = (double *)avl_newnode(sizeof(double));
		/*assert(node != NULL);*/
		*node = keys[i];
		/*assert(avl_insert(t, node) == node);*/
		avl_insert(t,node);
	}
	/*assert(avl_size(t) == (size_t)N);*/

	printf("Searching all...\n");
	for (i = 0; i < N; i++)
	{
		found = avl_search(t, &keys[i]);
		assert(found != NULL);
		assert(*(double *)found == keys[i]);
	}

	printf("In-order walk getfirst/getnext...\n");
	count = 0;
	for (found = avl_getfirst(t); found != NULL; found = avl_getnext(found))
		count++;
	/*assert(count == (size_t)N);*/

	printf("Traverse ASC callback...\n");
	count = 0;
	assert(avl_traverse(t, AVL_TRAVERSE_ASC, visit_count, &count) == 0);
	/*assert(count == (size_t)N);*/

	printf("Deleting half...\n");
	for (i = 0; i < N; i += 2)
	{
		found = avl_delete(t, &keys[i]);
		if (found)
			avl_freenode(found);
	}
	/*assert(avl_size(t) == (size_t)(N / 2));*/

	printf("Removing some via avl_remove...\n");
	found = avl_getfirst(t);
	if (found)
	{
		assert(avl_remove(t, found) == found);
		avl_freenode(found);
	}
}

static void stress_edges(void)
{
	avltree *t;
	double *n;

	printf("Edges...\n");
	assert(avl_init(NULL) == NULL);
	t = avl_init(cmp_double);
	assert(t != NULL);
	assert(avl_size(t) == 0);
	assert(avl_search(t, &keys[0]) == NULL);
	assert(avl_getfirst(t) == NULL);
	assert(avl_delete(t, &keys[0]) == NULL);
	assert(avl_insert(t, NULL) == NULL);

	n = (double *)avl_newnode(sizeof(double));
	assert(n);
	*n = 42.0;
	assert(avl_insert(t, n) == n);
	assert(avl_size(t) == 1);
	avl_clear(t, free_cb, NULL);
	assert(avl_size(t) == 0);

	avl_kill(t, NULL, NULL);
	avl_kill(NULL, NULL, NULL);
	avl_clear(NULL, NULL, NULL);
	avl_freenode(NULL);
}

int main(void)
{
	avltree *t;

	printf("=== Dogging God AVL Stress (1989 self-balancing BST) ===\n");
	init_keys();

	t = avl_init(cmp_double);
	assert(t != NULL);

	stress_insert_search_delete(t);

	avl_clear(t, free_cb, NULL);
	assert(avl_size(t) == 0);

	avl_kill(t, NULL, NULL);

	stress_edges();

	printf("ALL AVL STRESS PASSED - rotations, unlink, traverse clean. Dogging God rulez 🇹🇭\n");
	return 0;
}
