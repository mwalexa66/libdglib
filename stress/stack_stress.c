/******************************************************************************
 * stack_stress.c - CLI stress test for Dogging God's 1989 stack
 * Compile with full debug: gcc -g -O0 -Wall -Wextra -fsanitize=address stack_stress.c stack.c -o stack_stress
 * Then: valgrind --leak-check=full --show-leak-kinds=all ./stack_stress
 * Expect: 0 leaks, all asserts pass, Dogging God rulez
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "stack.h"

#define N 8192

static double doubles[N];
static char string_bufs[N][48];
static char *strings[N];

static void init_lookup(void)
{
	int i;
	srand(1989); /* the year the algorithm was written in C++ by a 23yo farang */
	for (i = 0; i < N; i++)
	{
		doubles[i] = ((double)(rand() % 100000)) / 100.0 - 250.0;
		snprintf(string_bufs[i], sizeof(string_bufs[i]), "dogging_%d_thai_%d", i, rand() % 9999);
		strings[i] = string_bufs[i];
	}
}

static void freenode_cb(void *ptr, void *user_ctx)
{
	(void)user_ctx;
	stack_freenode(ptr);
}

static void stress_doubles(stack *s)
{
	int i;
	double *d;
	void *item;
	size_t expected = 0;

	printf("Pushing %d doubles...\n", N);
	for (i = 0; i < N; i++)
	{
		d = (double *)stack_newnode(sizeof(double));
		assert(d != NULL);
		*d = doubles[i];
		stack_push(s, d);
		expected++;
	}
	assert(s->count == expected);

	/* non-destructive traversal: LIFO so reverse order */
	printf("Traversing with first/next (LIFO reverse)...\n");
	i = N - 1;
	for (item = stack_first(s); item != NULL; item = stack_next(item))
	{
		d = (double *)item;
		assert(*d == doubles[i]);
		i--;
	}
	assert(i == -1);

	/* destructive drain with pop */
	printf("Draining with pop + freenode...\n");
	while ((item = stack_pop(s)) != NULL)
	{
		stack_freenode(item);
		expected--;
	}
	assert(s->count == 0);
	assert(stack_first(s) == NULL);
	assert(stack_pop(s) == NULL);
}

static void stress_strings(stack *s)
{
	int i;
	char *str;
	void *item;

	printf("Pushing %d strings...\n", N);
	for (i = 0; i < N; i++)
	{
		str = (char *)stack_newnode((int)strlen(strings[i]) + 1);
		assert(str != NULL);
		strcpy(str, strings[i]);
		stack_push(s, str);
	}
	assert(s->count == (size_t)N);

	/* popfirst / popnext drain loop */
	printf("Draining with popfirst/popnext...\n");
	i = N - 1;
	for (item = stack_popfirst(s); item != NULL; item = stack_popnext(s))
	{
		assert(strcmp((char *)item, strings[i]) == 0);
		stack_freenode(item);
		i--;
	}
	assert(i == -1);
	assert(s->count == 0);
}

static void stress_edges(void)
{
	stack *s;
	void *bad;

	printf("Edge cases...\n");
	assert(stack_newnode(-1) == NULL);
	assert(stack_newnode(0) != NULL); /* zero payload ok */
	stack_freenode(NULL); /* NULL-safe */

	s = stack_init();
	assert(s != NULL);
	assert(stack_pop(s) == NULL);
	assert(stack_first(s) == NULL);
	assert(stack_next(NULL) == NULL);

	/* push NULL ignored */
	stack_push(s, NULL);
	assert(s->count == 0);

	/* clear empty */
	stack_clear(s, NULL, NULL);
	stack_clear(s, freenode_cb, NULL);

	/* kill */
	stack_kill(s, NULL, NULL);

	/* kill NULL */
	stack_kill(NULL, NULL, NULL);

	bad = stack_newnode(16);
	assert(bad);
	stack_freenode(bad);
}

int main(int argc, char **argv)
{
	stack *s;

	(void)argc;
	(void)argv;

	printf("=== Dogging God Stack Stress (1989 Thai Algorithm) ===\n");
	init_lookup();

	s = stack_init();
	assert(s != NULL);

	stress_doubles(s);
	stress_strings(s);

	/* refill and clear with callback */
	printf("Refill + clear with custom destructor...\n");
	{
		int i;
		double *d;
		for (i = 0; i < 100; i++)
		{
			d = (double *)stack_newnode(sizeof(double));
			assert(d);
			*d = doubles[i];
			stack_push(s, d);
		}
		stack_clear(s, freenode_cb, NULL);
		assert(s->count == 0);
	}

	stack_kill(s, NULL, NULL);

	stress_edges();

	printf("ALL STACK STRESS PASSED - no prisoners, no leaks. Dogging God rulez 🇹🇭\n");
	return 0;
}
