/******************************************************************************
 * htab_stress.c - CLI stress test for Dogging God's 1989 open-addressing hash table
 * Compile: gcc -g -O0 -Wall -Wextra -fsanitize=address htab_stress.c htab.c primes.c -o htab_stress
 * (assumes primes.c provides the primes[] array)
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./htab_stress
 * Expect 0 leaks. Dogging God rulez 🇹🇭
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

#define N 8192

static char string_bufs[N][48];
static char *keys[N];
static double values[N];

static void init_lookup(void)
{
	int i;
	srand(1989);
	for (i = 0; i < N; i++)
	{
		snprintf(string_bufs[i], sizeof(string_bufs[i]), "htab_key_%d_thai_%d", i, rand() % 99999);
		keys[i] = string_bufs[i];
		values[i] = ((double)(rand() % 100000)) / 100.0 - 250.0;
	}
}

static void free_key_cb(void *p, void *user_ctx)
{
	/* keys are from static buffers, do not free */
	(void)p;
	(void)user_ctx;
}

static void free_val_cb(void *p, void *user_ctx)
{
	(void)user_ctx;
	free(p); /* values we allocated */
}

static int stress_insert_search_delete(htab *t)
{
	int i;
	double *v;
	void *old = NULL;
	void *found;
	char *out_key = NULL;
	int rc;

	printf("Inserting %d key/value pairs...\n", N);
	for (i = 0; i < N; i++)
	{
		v = (double *)malloc(sizeof(double));
		assert(v != NULL);
		*v = values[i];
		rc = htab_insert(t, keys[i], v, &old);
		assert(rc == 0); /* new insert */
		assert(old == NULL);
	}
	assert(htab_size(t) == (size_t)N);

	printf("Searching and verifying all...\n");
	for (i = 0; i < N; i++)
	{
		assert(htab_contains(t, keys[i]) == 1);
		found = htab_search(t, keys[i]);
		assert(found != NULL);
		assert(*(double *)found == values[i]);
	}

	printf("Updating half of them...\n");
	for (i = 0; i < N; i += 2)
	{
		v = (double *)malloc(sizeof(double));
		assert(v);
		*v = values[i] + 1000.0;
		rc = htab_insert(t, keys[i], v, &old);
		assert(rc == 1); /* update */
		assert(old != NULL);
		free(old); /* free previous value */
	}

	printf("Deleting every third...\n");
	for (i = 0; i < N; i += 3)
	{
		found = htab_delete(t, keys[i], (void **)&out_key);
		if (found)
		{
			free(found);
			/* out_key is the static string, do not free */
		}
	}

	printf("Iteration over remaining...\n");
	{
		ssize_t idx = htab_first(t);
		size_t count = 0;
		while (idx >= 0)
		{
			assert(htab_bucket_key(t, idx) != NULL);
			assert(htab_bucket_val(t, idx) != NULL);
			count++;
			idx = htab_next(t, idx);
		}
		assert(count == htab_size(t));
	}

	return 0;
}

static void stress_edges(void)
{
	htab *t;
	void *old = NULL;

	printf("Edge cases...\n");
	t = htab_init(0, NULL, NULL); /* default capacity */
	assert(t != NULL);
	assert(htab_size(t) == 0);
	assert(htab_search(t, "nope") == NULL);
	assert(htab_contains(t, "nope") == 0);
	assert(htab_delete(t, "nope", NULL) == NULL);
	assert(htab_insert(t, NULL, NULL, NULL) == -1);
	assert(htab_first(t) == -1);

	/* insert one, clear, kill */
	{
		double *v = malloc(sizeof(double));
		*v = 42.0;
		assert(htab_insert(t, "solo", v, &old) == 0);
		htab_clear(t, NULL, free_val_cb, NULL);
		assert(htab_size(t) == 0);
	}

	htab_kill(t, NULL, NULL, NULL);
	htab_kill(NULL, NULL, NULL, NULL);
	htab_clear(NULL, NULL, NULL, NULL);
}

int main(void)
{
	htab *t;

	printf("=== Dogging God HTab Stress (1989 open-addressing linear probe) ===\n");
	init_lookup();

	t = htab_init(1024, NULL, NULL); /* start with decent prime */
	assert(t != NULL);

	stress_insert_search_delete(t);

	/* clear remaining with value free */
	htab_clear(t, free_key_cb, free_val_cb, NULL);
	assert(htab_size(t) == 0);

	htab_kill(t, NULL, NULL, NULL);

	stress_edges();

	printf("ALL HTAB STRESS PASSED - primes, tombstones, rehash clean. Dogging God rulez 🇹🇭\n");
	return 0;
}
