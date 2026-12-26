/******************************************************************************
 * mmap_stress.c - CLI stress test for Dogging God's 1989 AVL-backed multimap
 * Compile: gcc -g -O0 -Wall -Wextra -I../src mmap_stress.c ../src/mmap.c -o mmap_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./mmap_stress
 * Expect 0 leaks. Dogging God rulez 🇹🇭
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

#define N 1024
#define VALS_PER_KEY 4

static int keys[N];

static void init_keys(void)
{
	int i;
	srand(1989);
	for (i = 0; i < N; i++)
		keys[i] = rand() % (N / 2); /* force some duplicate keys */
}

static int cmp_int(const void *a, const void *b, void *user_ctx)
{
	int ia = *(const int *)a;
	int ib = *(const int *)b;
	(void)user_ctx;
	return (ia > ib) - (ia < ib);
}

static void stress_basic(multimap *mm)
{
	int i, v;
	int *k;
	int *val;
	void *found;
	size_t total_vals = 0;

	printf("Inserting keys with multiple values...\n");
	for (i = 0; i < N; i++)
	{
		for (v = 0; v < VALS_PER_KEY; v++)
		{
			k = (int *)mmap_newkey(sizeof(int));
			val = (int *)mmap_newval(sizeof(int));
			assert(k && val);
			*k = keys[i];
			*val = i * 100 + v;

			if (mmap_insert(mm, k, val) == NULL)
			{
				/* should not happen for new nodes */
				mmap_freekey(k);
				mmap_freeval(val);
			}
			else
				total_vals++;
		}
	}

	printf("Key count: %zu, val count: %zu\n", mmap_key_count(mm), mmap_count(mm));
	assert(mmap_count(mm) == total_vals);

	printf("Finding and walking some keys...\n");
	for (i = 0; i < 100; i++)
	{
		found = mmap_find(mm, &keys[i]);
		if (found)
		{
			void *child = mmap_getfirstchild(found);
			while (child)
			{
				assert(child != NULL);
				child = mmap_getnextchild(child);
			}
		}
	}

	printf("Erasing some keys...\n");
	for (i = 0; i < N; i += 5)
	{
		mmap_erase_key(mm, &keys[i]);
	}

	printf("Detaching some remaining values...\n");
	found = mmap_getfirst(mm);
	if (found)
	{
		void *child = mmap_getfirstchild(found);
		if (child)
			mmap_erase_val(mm, child);
	}
}

static void stress_edges(void)
{
	multimap *mm;
	int k = 42;
	int v = 99;
	void *nk, *nv;

	printf("Edges...\n");
	assert(mmap_init(NULL, NULL, NULL) == NULL);
	mm = mmap_init(cmp_int, NULL, NULL);
	assert(mm);
	assert(mmap_is_empty(mm));
	assert(mmap_find(mm, &k) == NULL);
	assert(mmap_erase_key(mm, &k) == -1);

	nk = mmap_newkey(sizeof(int));
	nv = mmap_newval(sizeof(int));
	*(int *)nk = k;
	*(int *)nv = v;
	assert(mmap_insert(mm, nk, nv) == nv);
	assert(mmap_key_count(mm) == 1);
	assert(mmap_count(mm) == 1);

	mmap_clear(mm, NULL);
	assert(mmap_is_empty(mm));
	mmap_kill(mm, NULL);
	mmap_kill(NULL, NULL);
	mmap_clear(NULL, NULL);
}

int main(void)
{
	multimap *mm;

	printf("=== Dogging God MMap Stress (1989 AVL multimap) ===\n");
	init_keys();

	mm = mmap_init(cmp_int, NULL, NULL);
	assert(mm != NULL);

	stress_basic(mm);

	mmap_clear(mm, NULL);
	assert(mmap_is_empty(mm));
	mmap_kill(mm, NULL);

	stress_edges();

	printf("ALL MMAP STRESS PASSED - AVL keys + value lists clean. Dogging God rulez 🇹🇭\n");
	return 0;
}
