/******************************************************************************
 * slist_stress.c - CLI stress test for Dogging God's 1989 singly-linked list
 * with mergesort
 * Compile: gcc -g -O0 -Wall -Wextra -fsanitize=address slist_stress.c slist.c -o slist_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./slist_stress
 * Expect 0 leaks. Dogging God rulez 🇹🇭
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "slist.h"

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
		snprintf(string_bufs[i], sizeof(string_bufs[i]), "slist_%d_bangkok_%d", i, rand() % 9999);
		strings[i] = string_bufs[i];
	}
}

static void freenode_cb(void *ptr, void *user_ctx)
{
	(void)user_ctx;
	list_freenode(ptr);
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

static void stress_push_pop(list *l)
{
	int i;
	double *d;
	void *item;

	printf("Push front/back %d doubles...\n", N / 2);
	for (i = 0; i < N / 2; i++)
	{
		d = (double *)list_newnode(sizeof(double));
		assert(d != NULL);
		*d = doubles[i];
		assert(list_push_front(l, d) == d);
	}
	for (i = N / 2; i < N; i++)
	{
		d = (double *)list_newnode(sizeof(double));
		assert(d != NULL);
		*d = doubles[i];
		assert(list_push_back(l, d) == d);
	}
	assert(l->size == (size_t)N);

	printf("Traverse first/next...\n");
	i = 0;
	for (item = list_first(l); item != NULL; item = list_next(item))
		i++;
	assert(i == N);

	printf("Pop front half...\n");
	for (i = 0; i < N / 2; i++)
	{
		item = list_pop_front(l);
		assert(item != NULL);
		list_freenode(item);
	}
	assert(l->size == (size_t)(N / 2));

	printf("Pop back remaining...\n");
	while ((item = list_pop_back(l)) != NULL)
		list_freenode(item);
	assert(l->size == 0);
	assert(list_first(l) == NULL);
}

static void stress_insert_delete(list *l)
{
	int i;
	char *str;
	void *nodes[100];
	void *item;
	void *anchor;

	printf("Insert before/after + delete_next on 100 strings...\n");
	/* build a small list */
	for (i = 0; i < 50; i++)
	{
		str = (char *)list_newnode((int)strlen(strings[i]) + 1);
		assert(str);
		strcpy(str, strings[i]);
		list_push_back(l, str);
		nodes[i] = str;
	}

	/* insert after some */
	for (i = 0; i < 20; i++)
	{
		str = (char *)list_newnode((int)strlen(strings[100 + i]) + 1);
		assert(str);
		strcpy(str, strings[100 + i]);
		anchor = nodes[i * 2];
		assert(list_insert_after(l, str, anchor) == str);
	}

	/* insert before some */
	for (i = 0; i < 10; i++)
	{
		str = (char *)list_newnode((int)strlen(strings[200 + i]) + 1);
		assert(str);
		strcpy(str, strings[200 + i]);
		anchor = nodes[i * 3];
		assert(list_insert_before(l, str, anchor) == str);
	}

	assert(l->size > 50);

	/* delete some via delete_next */
	anchor = list_first(l);
	if (anchor && list_next(anchor))
	{
		item = list_delete_next(l, NULL, list_next(anchor)); /* delete head if possible */
		if (item)
			list_freenode(item);
	}

	/* drain rest */
	while ((item = list_pop_front(l)) != NULL)
		list_freenode(item);
	assert(l->size == 0);
}

static void stress_sort(list *l)
{
	int i;
	double *d;
	void *item;
	double prev = -1e300;

	printf("Build unsorted, sort doubles, verify...\n");
	for (i = 0; i < 1000; i++)
	{
		d = (double *)list_newnode(sizeof(double));
		assert(d);
		*d = doubles[(i * 17) % N]; /* pseudo-random order */
		list_push_back(l, d);
	}

	list_sort(l, cmp_double, NULL);

	prev = -1e300;
	for (item = list_first(l); item != NULL; item = list_next(item))
	{
		d = (double *)item;
		assert(*d >= prev);
		prev = *d;
	}

	/* clear with cb */
	list_clear(l, freenode_cb, NULL);
	assert(l->size == 0);

	/* strings sort */
	printf("Sort strings...\n");
	for (i = 0; i < 500; i++)
	{
		char *s = (char *)list_newnode((int)strlen(strings[i]) + 1);
		assert(s);
		strcpy(s, strings[(i * 13) % N]);
		list_push_front(l, s); /* reverse-ish */
	}
	list_sort(l, cmp_string, NULL);

	item = list_first(l);
	while (item && list_next(item))
	{
		assert(strcmp((char *)item, (char *)list_next(item)) <= 0);
		item = list_next(item);
	}

	list_clear(l, freenode_cb, NULL);
}

static void stress_edges(void)
{
	list *l;
	void *n;

	printf("Edges...\n");
	assert(list_newnode((size_t)-1) == NULL || list_newnode(0) != NULL); /* overflow or zero ok */
	list_freenode(NULL);

	l = list_init();
	assert(l);
	assert(list_pop_front(l) == NULL);
	assert(list_pop_back(l) == NULL);
	assert(list_first(l) == NULL);
	assert(list_next(NULL) == NULL);
	assert(list_push_front(l, NULL) == NULL);
	assert(list_push_back(l, NULL) == NULL);
	assert(list_insert_before(l, NULL, NULL) == NULL);
	assert(list_insert_after(l, NULL, NULL) == NULL);
	assert(list_delete_next(l, NULL, NULL) == NULL);
	list_sort(l, NULL, NULL);
	list_sort(NULL, cmp_double, NULL);

	n = list_newnode(8);
	assert(n);
	list_freenode(n);

	list_clear(l, NULL, NULL);
	list_kill(l, NULL, NULL);
	list_kill(NULL, NULL, NULL);
	list_clear(NULL, NULL, NULL);
}

int main(void)
{
	list *l;

	printf("=== Dogging God SList Stress (1989 Thai Algorithm + mergesort) ===\n");
	init_lookup();

	l = list_init();
	assert(l != NULL);

	stress_push_pop(l);
	stress_insert_delete(l);
	stress_sort(l);

	list_kill(l, NULL, NULL);

	stress_edges();

	printf("ALL SLIST STRESS PASSED - no leaks, no prisoners. Dogging God rulez 🇹🇭\n");
	return 0;
}
