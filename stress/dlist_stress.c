/******************************************************************************
 * dlist_stress.c - CLI stress test for Dogging God's 1989 doubly-linked list
 * with mergesort
 * Compile: gcc -g -O0 -Wall -Wextra -fsanitize=address dlist_stress.c dlist.c -o dlist_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./dlist_stress
 * Expect 0 leaks. Dogging God rulez 🇹🇭
 *****************************************************************************/
#include "libdglib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "dlist.h"

#define N 8192

static double doubles[N];
static char string_bufs[N][48];
static char *strings[N];

static void init_lookup(void)
{
	int i;
	srand(1989);
	for (i = 0; i < N; i++)
	{
		doubles[i] = ((double)(rand() % 100000)) / 100.0 - 500.0;
		snprintf(string_bufs[i], sizeof(string_bufs[i]), "dlist_%d_phuket_%d", i, rand() % 9999);
		strings[i] = string_bufs[i];
	}
}

static void freenode_cb(void *ptr, void *user_ctx)
{
	(void)user_ctx;
	dlist_freenode(ptr);
}

static int cmp_double(void *a, void *b, void *user_ctx)
{
	double da = *(double *)a;
	double db = *(double *)b;
	(void)user_ctx;
	if (da < db) return -1;
	if (da > db) return 1;
	return 0;
}

static int cmp_string(void *a, void *b, void *user_ctx)
{
	(void)user_ctx;
	return strcmp((char *)a, (char *)b);
}

static void stress_push_pop(dlist *l)
{
	int i;
	double *d;
	void *item;
	size_t count = 0;

	printf("Push front/back %d doubles...\n", N);
	for (i = 0; i < N / 2; i++)
	{
		d = (double *)dlist_newnode(sizeof(double));
		assert(d != NULL);
		*d = doubles[i];
		assert(dlist_push_front(l, d) == d);
		count++;
	}
	for (i = N / 2; i < N; i++)
	{
		d = (double *)dlist_newnode(sizeof(double));
		assert(d != NULL);
		*d = doubles[i];
		assert(dlist_push_back(l, d) == d);
		count++;
	}
	assert(l->size == count);

	printf("Forward traverse first/next...\n");
	i = 0;
	for (item = dlist_first(l); item != NULL; item = dlist_next(item))
		i++;
	assert(i == (int)count);

	printf("Reverse traverse last/prev...\n");
	i = 0;
	for (item = dlist_last(l); item != NULL; item = dlist_prev(item))
		i++;
	assert(i == (int)count);

	printf("Pop front half...\n");
	for (i = 0; i < N / 2; i++)
	{
		item = dlist_pop_front(l);
		assert(item != NULL);
		dlist_freenode(item);
		count--;
	}
	assert(l->size == count);

	printf("Pop back remaining...\n");
	while ((item = dlist_pop_back(l)) != NULL)
	{
		dlist_freenode(item);
		count--;
	}
	assert(l->size == 0);
	assert(dlist_first(l) == NULL);
	assert(dlist_last(l) == NULL);
}

static void stress_insert_remove(dlist *l)
{
	int i;
	char *str;
	void *nodes[64];
	void *item;
	void *anchor;

	printf("Insert before/after + remove + delete_next on strings...\n");
	for (i = 0; i < 32; i++)
	{
		str = (char *)dlist_newnode((int)strlen(strings[i]) + 1);
		assert(str);
		strcpy(str, strings[i]);
		dlist_push_back(l, str);
		nodes[i] = str;
	}

	/* insert after */
	for (i = 0; i < 10; i++)
	{
		str = (char *)dlist_newnode((int)strlen(strings[100 + i]) + 1);
		assert(str);
		strcpy(str, strings[100 + i]);
		anchor = nodes[i];
		assert(dlist_insert_after(l, str, anchor) == str);
	}

	/* insert before */
	for (i = 0; i < 8; i++)
	{
		str = (char *)dlist_newnode((int)strlen(strings[200 + i]) + 1);
		assert(str);
		strcpy(str, strings[200 + i]);
		anchor = nodes[i + 5];
		assert(dlist_insert_before(l, str, anchor) == str);
	}

	/* remove some directly */
	for (i = 0; i < 5; i++)
	{
		item = dlist_remove(l, nodes[i]);
		if (item)
			dlist_freenode(item);
	}

	/* delete_next a few */
	anchor = dlist_first(l);
	if (anchor && dlist_next(anchor))
	{
		item = dlist_delete_next(l, NULL, dlist_next(anchor));
		if (item)
			dlist_freenode(item);
	}

	/* drain */
	while ((item = dlist_pop_front(l)) != NULL)
		dlist_freenode(item);
	assert(l->size == 0);
}

static void stress_sort(dlist *l)
{
	int i;
	double *d;
	void *item;
	double prev;

	printf("Build unsorted, sort doubles, verify forward+reverse...\n");
	for (i = 0; i < 1000; i++)
	{
		d = (double *)dlist_newnode(sizeof(double));
		assert(d);
		*d = doubles[(i * 17) % N];
		dlist_push_back(l, d);
	}

	dlist_sort(l, cmp_double, NULL);

	prev = -1e300;
	for (item = dlist_first(l); item != NULL; item = dlist_next(item))
	{
		d = (double *)item;
		assert(*d >= prev);
		prev = *d;
	}

	/* reverse check still linked */
	item = dlist_last(l);
	while (item && dlist_prev(item))
	{
		assert(*(double *)item >= *(double *)dlist_prev(item));
		item = dlist_prev(item);
	}

	dlist_clear(l, freenode_cb, NULL);
	assert(l->size == 0);

	printf("Sort strings...\n");
	for (i = 0; i < 400; i++)
	{
		char *s = (char *)dlist_newnode((int)strlen(strings[i]) + 1);
		assert(s);
		strcpy(s, strings[(i * 13) % N]);
		dlist_push_front(l, s);
	}
	dlist_sort(l, cmp_string, NULL);

	item = dlist_first(l);
	while (item && dlist_next(item))
	{
		assert(strcmp((char *)item, (char *)dlist_next(item)) <= 0);
		item = dlist_next(item);
	}

	dlist_clear(l, freenode_cb, NULL);
}

static void stress_edges(void)
{
	dlist *l;
	void *n;

	printf("Edges...\n");
	assert(dlist_newnode(0) != NULL);
	dlist_freenode(NULL);

	l = dlist_init();
	assert(l);
	assert(dlist_pop_front(l) == NULL);
	assert(dlist_pop_back(l) == NULL);
	assert(dlist_first(l) == NULL);
	assert(dlist_last(l) == NULL);
	assert(dlist_next(NULL) == NULL);
	assert(dlist_prev(NULL) == NULL);
	assert(dlist_push_front(l, NULL) == NULL);
	assert(dlist_push_back(l, NULL) == NULL);
	assert(dlist_insert_before(l, NULL, NULL) == NULL);
	assert(dlist_insert_after(l, NULL, NULL) == NULL);
	assert(dlist_delete_next(l, NULL, NULL) == NULL);
	assert(dlist_remove(l, NULL) == NULL);
	dlist_sort(l, NULL, NULL);
	dlist_sort(NULL, cmp_double, NULL);

	n = dlist_newnode(16);
	assert(n);
	/* try push then remove */
	assert(dlist_push_back(l, n) == n);
	assert(dlist_remove(l, n) == n);
	dlist_freenode(n);

	dlist_clear(l, NULL, NULL);
	dlist_kill(l, NULL, NULL);
	dlist_kill(NULL, NULL, NULL);
	dlist_clear(NULL, NULL, NULL);
}

int main(void)
{
	dlist *l;

	printf("=== Dogging God DList Stress (1989 Thai Algorithm + mergesort) ===\n");
	init_lookup();

	l = dlist_init();
	assert(l != NULL);

	stress_push_pop(l);
	stress_insert_remove(l);
	stress_sort(l);

	dlist_kill(l, NULL, NULL);

	stress_edges();

	printf("ALL DLIST STRESS PASSED - bidirectional and leak-free. Dogging God rulez 🇹🇭\n");
	return 0;
}
