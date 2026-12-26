/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 *
 * simple intrusive queue (FIFO) structure
 *****************************************************************************/
#include "libdglib.h"

/**
 * @brief Allocate and initialize a new empty FIFO queue container.
 *
 * @return Pointer to the initialized @c queue, or NULL on allocation failure.
 */
queue *queue_init(void)
{
	return (queue *)g_dg_alloc.calloc_fn(1, sizeof(queue));
}

/**
 * @brief Allocate a single zero-initialized block for a @c queue_node header and payload.
 *
 * @param size Payload size in bytes (must be >= 0).
 * @return User-space pointer ready to be populated, or NULL on invalid size or OOM.
 */
void *queue_newnode(int size)
{
	queue_node *node;

	if (size < 0)
		return NULL;

	node = (queue_node *)g_dg_alloc.calloc_fn(1, sizeof(queue_node) + (size_t)size);
	if (node)
		return QUEUE_USERSPACE(node);
	return NULL;
}

/**
 * @brief Free an intrusive node block created with queue_newnode().
 *
 * @param ptr User-space pointer to the node payload (NULL-safe).
 */
void queue_freenode(void *ptr)
{
	queue_node *node;

	if (ptr)
	{
		node = QUEUE_HEADER(ptr);
		g_dg_alloc.free_fn(node);
	}
}

void queue_freenode_cb(void *ptr, void *user_ctx)
{
	(void)user_ctx;
	queue_freenode(ptr);
}

/**
 * @brief Remove and free all nodes in the queue, leaving the container empty.
 *
 * @param q        Target queue container (NULL-safe).
 * @param fn       Optional custom destructor; if NULL, @c free() is called directly.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn.
 */
void queue_clear(queue *q, queue_free fn, void *user_ctx)
{
	queue_node *p;
	queue_node *ptr;

	if (!q)
		return;

	ptr = q->top;
	/* walk the list freeing each allocated node */
	while (ptr)
	{
		p = ptr;
		ptr = ptr->next;
		if (fn != NULL)
			fn(QUEUE_USERSPACE(p), user_ctx);
		else
			g_dg_alloc.free_fn(p);
	}

	q->top = NULL;
	q->tail = NULL;
	q->count = 0;
}

/**
 * @brief Clear all nodes in the queue and free the queue descriptor itself.
 *
 * @param q        Target queue container (NULL-safe).
 * @param fn       Optional custom destructor forwarded to queue_clear().
 * @param user_ctx Opaque caller context pointer forwarded to queue_clear().
 */
void queue_kill(queue *q, queue_free fn, void *user_ctx)
{
	if (q)
	{
		queue_clear(q, fn, user_ctx);
		g_dg_alloc.free_fn(q);
	}
}

/**
 * @brief Pop the front (oldest) element off the queue and return its user-space pointer.
 *
 * Caller assumes ownership of the popped node and must release it via
 * queue_freenode().
 *
 * @param q Target queue container.
 * @return User-space pointer of the popped node, or NULL if @p q is NULL or empty.
 */
void *queue_pop(queue *q)
{
	queue_node *p;

	if (!q || !q->top)
		return NULL;

	p = q->top;
	q->top = p->next;
	p->next = NULL;
	if (!q->top)
		q->tail = NULL;
	q->count--;
	return QUEUE_USERSPACE(p);
}

/**
 * @brief Pop and return the first (front) element to start draining the queue.
 *
 * Caller assumes ownership of the popped node and must release it via
 * queue_freenode().
 *
 * @param q Target queue container.
 * @return User-space pointer of the popped front node, or NULL if @p q is NULL or empty.
 */
void *queue_popfirst(queue *q)
{
	return queue_pop(q);
}

/**
 * @brief Pop and return the next element from the queue during a FIFO drain loop.
 *
 * Caller assumes ownership of the popped node and must release it via
 * queue_freenode().
 *
 * @param q Target queue container.
 * @return User-space pointer of the next popped node, or NULL when @p q is empty.
 */
void *queue_popnext(queue *q)
{
	return queue_pop(q);
}

/**
 * @brief Append a node created with queue_newnode() to the tail of the queue.
 *
 * @param q   Target queue container.
 * @param ptr User-space pointer to the node to append.
 */
void queue_push(queue *q, void *ptr)
{
	queue_node *p;

	if (!q || !ptr)
		return;

	p = QUEUE_HEADER(ptr);
	p->next = NULL;

	if (!q->top)
	{
		q->top = p;
		q->tail = p;
	}
	else
	{
		q->tail->next = p;
		q->tail = p;
	}

	q->count++;
}

/**
 * @brief Return a pointer to the user data of the front node without popping it.
 *
 * @param q Target queue container.
 * @return User-space pointer of the front node, or NULL if @p q is NULL or empty.
 */
void *queue_first(queue *q)
{
	if (q && q->top)
		return QUEUE_USERSPACE(q->top);
	return NULL;
}

/**
 * @brief Return a pointer to the user data of the node immediately behind @p prev.
 *
 * @param prev User-space pointer of the current node during queue traversal.
 * @return User-space pointer of the next node, or NULL if @p prev is NULL or at tail.
 */
void *queue_next(void *prev)
{
	queue_node *p;

	if (prev)
	{
		p = QUEUE_HEADER(prev);
		p = p->next;
		return p ? QUEUE_USERSPACE(p) : NULL;
	}
	return NULL;
}