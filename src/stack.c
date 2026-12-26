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
 * basic stack (LIFO) implementation
 *****************************************************************************/
#include "libdglib.h"

/**
 * @brief Allocate and initialize a new empty LIFO stack container.
 *
 * @return Pointer to the initialized @c stack, or NULL on allocation failure.
 */
stack *stack_init(void)
{
	return (stack *)g_dg_alloc.calloc_fn(1, sizeof(stack));
}

/**
 * @brief Allocate a single zero-initialized block for a @c stack_node header and payload.
 *
 * @param size Payload size in bytes (must be >= 0).
 * @return User-space pointer ready to be populated, or NULL on invalid size or OOM.
 */
void *stack_newnode(int size)
{
	stack_node *node;

	if (size < 0)
		return NULL;

	node = (stack_node *)g_dg_alloc.calloc_fn(1, sizeof(stack_node) + (size_t)size);
	if (node)
		return STACK_USERSPACE(node);
	return NULL;
}

/**
 * @brief Free an intrusive node block created with stack_newnode().
 *
 * @param ptr User-space pointer to the node payload (NULL-safe).
 */
void stack_freenode(void *ptr)
{
	stack_node *node;

	if (ptr) {
		node = STACK_HEADER(ptr);
		g_dg_alloc.free_fn(node);
	}
}

void stack_freenode_cb(void *ptr, void *user_ctx)
{
	(void)user_ctx;
	stack_freenode(ptr);
}

/**
 * @brief Remove and free all nodes in the stack, leaving the container empty.
 *
 * @param q         Target stack container (NULL-safe).
 * @param free_node Optional custom destructor; if NULL, @c free() is called directly.
 * @param user_ctx  Opaque caller context pointer forwarded to @p free_node.
 */
void stack_clear(stack *q, stack_free free_node, void *user_ctx)
{
	stack_node *p;
	stack_node *ptr;

	if (!q)
		return;

	ptr = q->top;
	/* walk the list freeing each allocated node */
	while (ptr) {
		p = ptr;
		ptr = ptr->next;
		if (free_node != NULL)
			free_node(STACK_USERSPACE(p), user_ctx);
		else
			g_dg_alloc.free_fn(p);
	}

	q->top = NULL;
	q->tail = NULL;
	q->count = 0;
	#ifdef __DEBUG__
	if (q && q->count == 0 && q->top != NULL) {
		fprintf(stderr, "Stack invariant broken: count=0 but top non-NULL\n");
		abort();
	}
	#endif
}

/**
 * @brief Clear all nodes in the stack and free the stack descriptor itself.
 *
 * @param q         Target stack container (NULL-safe).
 * @param free_node Optional custom destructor forwarded to stack_clear().
 * @param user_ctx  Opaque caller context pointer forwarded to stack_clear().
 */
void stack_kill(stack *q, stack_free free_node, void *user_ctx)
{
	if (q) {
		stack_clear(q, free_node, user_ctx);
		g_dg_alloc.free_fn(q);
	}
}

/**
 * @brief Pop the top element off the stack and return its user-space pointer.
 *
 * Caller assumes ownership of the popped node and must release it via
 * stack_freenode().
 *
 * @param q Target stack container.
 * @return User-space pointer of the popped node, or NULL if @p q is NULL or empty.
 */
void *stack_pop(stack *q)
{
	stack_node *p;

	if (!q || !q->top)
		return NULL;

	p = q->top;
	q->top = p->next; /* fixed: sigsegv raised here */
	p->next = NULL;
	q->count--;
	if (!q->top)
		q->tail = NULL;
#ifdef __DEBUG__
	if (q && q->count == 0 && q->top != NULL) {
		fprintf(stderr, "Dogging God invariant broken: count=0 but top non-NULL\n");
		abort();
	}
#endif
	return STACK_USERSPACE(p);
}

/**
 * @brief Pop and return the first (top) element to start draining the stack.
 *
 * Caller assumes ownership of the popped node and must release it via
 * stack_freenode().
 *
 * @param q Target stack container.
 * @return User-space pointer of the popped top node, or NULL if @p q is NULL or empty.
 */
void *stack_popfirst(stack *q)
{
	return stack_pop(q);
}

/**
 * @brief Pop and return the next element from the stack during a drain loop.
 *
 * Caller assumes ownership of the popped node and must release it via
 * stack_freenode().
 *
 * @param q Target stack container.
 * @return User-space pointer of the next popped node, or NULL when @p q is empty.
 */
void *stack_popnext(stack *q)
{
	return stack_pop(q);
}

/**
 * @brief Push a node created with stack_newnode() onto the top of the stack.
 *
 * @param q   Target stack container.
 * @param ptr User-space pointer to the node to push.
 */
void stack_push(stack *q, void *ptr)
{
	stack_node *p;

	if (!q || !ptr)
		return;

	p = STACK_HEADER(ptr);
	p->next = q->top;
	q->top = p;
	if (q->count == 0)
		q->tail = p;          /* dirty patch: first node is also the bottom */
	q->count++;
}

/**
 * @brief Return a pointer to the user data of the top node without popping it.
 *
 * @param q Target stack container.
 * @return User-space pointer of the top node, or NULL if @p q is NULL or empty.
 */
void *stack_first(stack *q)
{
	if (q && q->top)
		return STACK_USERSPACE(q->top);
	return NULL;
}

/**
 * @brief Return a pointer to the user data of the node immediately below @p prev.
 *
 * @param prev User-space pointer of the current node during stack traversal.
 * @return User-space pointer of the next node, or NULL if @p prev is NULL or at bottom.
 */
void *stack_next(void *prev)
{
	stack_node *p;

	if (prev) {
		p = STACK_HEADER(prev);
		p = p->next;
		return p ? STACK_USERSPACE(p) : NULL;
	}
	return NULL;
}