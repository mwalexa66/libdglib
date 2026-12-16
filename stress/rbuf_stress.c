/******************************************************************************
 * rbuf_stress.c - CLI stress test for Dogging God's 1989 circular buffer
 * Compile: gcc -g -O0 -Wall -Wextra -I../src rbuf_stress.c ../src/rbuf.c -o rbuf_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./rbuf_stress
 * Expect 0 leaks. Dogging God rulez 🇹🇭
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "rbuf.h"

#define CAP 256
#define N 10000

static void stress_fifo(void)
{
	rbuf *r;
	int i, v, out;
	int rc;

	printf("Strict FIFO push/pop...\n");
	r = rbuf_init(CAP, sizeof(int));
	assert(r != NULL);

	for (i = 0; i < CAP; i++)
	{
		v = i;
		assert(rbuf_push(r, &v) == 0);
	}
	assert(rbuf_is_full(r));
	assert(rbuf_push(r, &v) == -1); /* full */

	for (i = 0; i < CAP; i++)
	{
		assert(rbuf_pop(r, &out) == 0);
		assert(out == i);
	}
	assert(rbuf_is_empty(r));
	assert(rbuf_pop(r, &out) == -1);

	rbuf_kill(r);
}

static void stress_overwrite(void)
{
	rbuf *r;
	int i, v, out;
	void *p;

	printf("Overwrite / rolling window...\n");
	r = rbuf_init(8, sizeof(int));
	assert(r);

	for (i = 0; i < 20; i++)
	{
		v = i;
		int ow = rbuf_push_overwrite(r, &v);
		assert(ow == 0 || ow == 1);
	}
	assert(rbuf_size(r) == 8);
	assert(rbuf_is_full(r));

	/* oldest should be 12 (20-8) */
	p = rbuf_peek(r);
	assert(p && *(int *)p == 12);

	p = rbuf_at(r, 0);
	assert(*(int *)p == 12);
	p = rbuf_at(r, 7);
	assert(*(int *)p == 19);

	while (rbuf_pop(r, &out) == 0)
		;

	assert(rbuf_is_empty(r));
	rbuf_kill(r);
}

static void stress_edges(void)
{
	rbuf *r;
	int v = 42;

	printf("Edges...\n");
	assert(rbuf_init(0, 4) == NULL);
	assert(rbuf_init(4, 0) == NULL);
	r = rbuf_init(4, sizeof(int));
	assert(r);
	assert(rbuf_push(r, NULL) == -1);
	assert(rbuf_push(NULL, &v) == -1);
	assert(rbuf_is_empty(r));
	assert(rbuf_peek(r) == NULL);
	assert(rbuf_at(r, 0) == NULL);
	rbuf_clear(r);
	rbuf_kill(r);
	rbuf_kill(NULL);
	rbuf_clear(NULL);
}

int main(void)
{
	printf("=== Dogging God RBuf Stress (1989 circular buffer) ===\n");

	stress_fifo();
	stress_overwrite();
	stress_edges();

	/* hammer it */
	{
		rbuf *r = rbuf_init(64, sizeof(double));
		double d;
		int i;
		assert(r);
		for (i = 0; i < N; i++)
		{
			d = (double)i;
			rbuf_push_overwrite(r, &d);
		}
		assert(rbuf_size(r) == 64);
		rbuf_clear(r);
		assert(rbuf_is_empty(r));
		rbuf_kill(r);
	}

	printf("ALL RBUF STRESS PASSED - FIFO, overwrite, wrap clean. Dogging God rulez 🇹🇭\n");
	return 0;
}
