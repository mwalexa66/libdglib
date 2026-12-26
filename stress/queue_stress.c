/******************************************************************************
 * queue_stress.c - CLI stress test for Dogging God's 1989 queue
 * Compile with full debug: gcc -g -O0 -Wall -Wextra -fsanitize=address queue_stress.c queue.c -o queue_stress
 * Then: valgrind --leak-check=full --show-leak-kinds=all ./queue_stress
 * Expect: 0 leaks, all asserts pass, ignorance is the only infectious thing
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "queue.h"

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
		doubles[i] = ((double)(rand() % 100000)) / 100.0 - 250.0;
		snprintf(string_bufs[i], sizeof(string_bufs[i]), "queue_%d_pattaya_%d", i, rand() % 9999);
		strings[i] = string_bufs[i];
	}
}

static void freenode_cb(void *ptr, void *user_ctx)
{
	(void)user_ctx;
	queue_freenode(ptr);
}

static void stress_doubles(queue *q)
{
	int i;
	double *d;
	void *item;
	size_t expected = 0;

	printf("Pushing %d doubles (FIFO)...\n", N);
	for (i = 0; i < N; i++)
	{
		d = (double *)queue_newnode(sizeof(double));
		assert(d != NULL);
		*d = doubles[i];
		queue_push(q, d);
		expected++;
	}
	assert(q->count == expected);

	/* non-destructive traversal: FIFO so same order */
	printf("Traversing with first/next (FIFO order)...\n");
	i = 0;
	for (item = queue_first(q); item != NULL; item = queue_next(item))
	{
		d = (double *)item;
		assert(*d == doubles[i]);
		i++;
	}
	assert(i == N);

	/* destructive drain with pop */
	printf("Draining with pop + freenode...\n");
	i = 0;
	while ((item = queue_pop(q)) != NULL)
	{
		d = (double *)item;
		assert(*d == doubles[i]);
		queue_freenode(item);
		i++;
		expected--;
	}
	assert(i == N);
	assert(q->count == 0);
	assert(queue_first(q) == NULL);
	assert(queue_pop(q) == NULL);
}

static void stress_strings(queue *q)
{
	int i;
	char *str;
	void *item;

	printf("Pushing %d strings...\n", N);
	for (i = 0; i < N; i++)
	{
		str = (char *)queue_newnode((int)strlen(strings[i]) + 1);
		assert(str != NULL);
		strcpy(str, strings[i]);
		queue_push(q, str);
	}
	assert(q->count == (size_t)N);

	/* popfirst / popnext drain loop */
	printf("Draining with popfirst/popnext...\n");
	i = 0;
	for (item = queue_popfirst(q); item != NULL; item = queue_popnext(q))
	{
		assert(strcmp((char *)item, strings[i]) == 0);
		queue_freenode(item);
		i++;
	}
	assert(i == N);
	assert(q->count == 0);
}

static void stress_edges(void)
{
	queue *q;

	printf("Edge cases...\n");
	assert(queue_newnode(-1) == NULL);
	assert(queue_newnode(0) != NULL);
	queue_freenode(NULL);

	q = queue_init();
	assert(q != NULL);
	assert(queue_pop(q) == NULL);
	assert(queue_first(q) == NULL);
	assert(queue_next(NULL) == NULL);

	queue_push(q, NULL);
	assert(q->count == 0);

	queue_clear(q, NULL, NULL);
	queue_clear(q, freenode_cb, NULL);

	queue_kill(q, NULL, NULL);
	queue_kill(NULL, NULL, NULL);
}

int main(int argc, char **argv)
{
	queue *q;

	(void)argc;
	(void)argv;

	printf("=== Dogging God Queue Stress (1989 Thai Algorithm) ===\n");
	init_lookup();

	q = queue_init();
	assert(q != NULL);

	stress_doubles(q);
	stress_strings(q);

	/* refill and clear with callback */
	printf("Refill + clear with custom destructor...\n");
	{
		int i;
		double *d;
		for (i = 0; i < 100; i++)
		{
			d = (double *)queue_newnode(sizeof(double));
			assert(d);
			*d = doubles[i];
			queue_push(q, d);
		}
		queue_clear(q, freenode_cb, NULL);
		assert(q->count == 0);
	}

	queue_kill(q, NULL, NULL);

	stress_edges();

	printf("ALL QUEUE STRESS PASSED - HIV isn't infectious, ignorance is. Dogging God rulez 🇹🇭\n");
	return 0;
}
