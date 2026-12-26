/**
 * @file stack.h
 * @brief Intrusive singly-linked LIFO stack container.
 *
 * Allocates each node header and caller payload in a single contiguous heap
 * block via stack_newnode(), converting between header and user-space pointers
 * with STACK_HEADER() and STACK_USERSPACE(). Strictly compliant with ANSI C
 * (C89/C90).
 */
#ifndef stack_h
#define stack_h

#include "libdglib.h"

/**
 * @brief Intrusive stack node header structure.
 *
 * Precedes the caller's payload in memory. The payload is allocated with a
 * caller-defined byte size via stack_newnode() and accessed through
 * STACK_USERSPACE().
 */
struct stack_node_t
{
	struct stack_node_t *next; /**< Pointer to the next node below on the stack */
};

/**
 * @brief Typedef alias for @c struct @c stack_node_t.
 */
typedef struct stack_node_t stack_node;

/**
 * @brief LIFO stack container descriptor.
 */
struct stack_t
{
	size_t count;      /**< Number of elements currently pushed onto the stack */
	stack_node *top;   /**< Pointer to the top (most recently pushed) node */
	stack_node *tail;  /**< Reserved pointer retained for struct layout compatibility */
	void *user_ctx;    /**< Opaque caller context pointer forwarded to callbacks */
};

/**
 * @brief Typedef alias for @c struct @c stack_t.
 */
typedef struct stack_t stack;

/**
 * @brief Node destructor callback invoked by stack_clear() and stack_kill().
 *
 * Receives the user-space payload pointer (as returned by stack_newnode()).
 * When provided, the callback is responsible for releasing any nested
 * resources and freeing the node block itself via stack_freenode().
 *
 * @param ptr      User-space pointer to the node payload being destroyed.
 * @param user_ctx Opaque caller context pointer passed to stack_clear() / stack_kill().
 */
typedef void (*stack_free)(void *ptr, void *user_ctx);

/**
 * @brief Convert an intrusive @c stack_node header pointer to its user-space payload pointer.
 *
 * @param ptr Pointer to a @c stack_node header (NULL-safe).
 * @return Pointer to the caller payload immediately following the header, or NULL.
 */
#define STACK_USERSPACE(ptr) ((ptr != NULL) ? ((void *)((stack_node *)(ptr) + 1)) : NULL)

/**
 * @brief Convert a user-space payload pointer back to its intrusive @c stack_node header.
 *
 * @param n User-space pointer returned by stack_newnode() (NULL-safe).
 * @return Pointer to the preceding @c stack_node header, or NULL.
 */
#define STACK_HEADER(n) ((n != NULL) ? ((stack_node *)(n) - 1) : NULL)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize an empty LIFO stack container.
 *
 * @return Pointer to the newly initialized @c stack, or NULL on allocation failure.
 */
stack EXPORT *stack_init(void);

/**
 * @brief Allocate a single zero-initialized block holding a @c stack_node header and payload.
 *
 * @param size Size in bytes of the caller's payload area (must be >= 0).
 * @return User-space pointer ready for caller data, or NULL on invalid size or OOM.
 * @sa stack_freenode(), STACK_USERSPACE(), STACK_HEADER()
 */
void EXPORT *stack_newnode(int size);

/**
 * @brief Remove and destroy all nodes currently stored in the stack.
 *
 * Resets @c count to 0 and @c top to NULL so the container remains valid for reuse.
 * If @p free_node is non-NULL, it is invoked with each node's user-space pointer
 * and is expected to call stack_freenode(); if NULL, each node block is freed
 * automatically.
 *
 * @param q         Target stack container (NULL-safe).
 * @param free_node Optional destructor callback for node payloads.
 * @param user_ctx  Opaque caller context pointer forwarded to @p free_node (may be NULL).
 */
void EXPORT stack_clear(stack *q, stack_free free_node, void *user_ctx);

/**
 * @brief Clear all nodes from the stack and free the stack container itself.
 *
 * @param q         Target stack container (NULL-safe).
 * @param free_node Optional destructor callback forwarded to stack_clear().
 * @param user_ctx  Opaque caller context pointer forwarded to @p free_node (may be NULL).
 */
void EXPORT stack_kill(stack *q, stack_free free_node, void *user_ctx);

/**
 * @brief Free an unlinked node previously allocated with stack_newnode().
 *
 * @warning Do not call on a node that is still linked inside a @c stack; pop or
 *          clear it first.
 *
 * @param ptr User-space pointer returned by stack_newnode() or stack_pop() (NULL-safe).
 */
void EXPORT stack_freenode(void *ptr);

/**
 * @brief Two-argument destructor adapter forwarding to stack_freenode().
 *
 * Compatible with ::stack_free callbacks passed to stack_clear() / stack_kill().
 *
 * @param ptr      User-space pointer returned by stack_newnode() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT stack_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Push an intrusive node onto the top of the stack in O(1).
 *
 * @param q   Target stack container.
 * @param ptr User-space node pointer allocated via stack_newnode().
 */
void EXPORT stack_push(stack *q, void *ptr);

/**
 * @brief Pop and return the top element from the stack in O(1).
 *
 * Ownership of the returned node transfers back to the caller, who must
 * eventually release it with stack_freenode() (or push it onto another stack).
 *
 * @param q Target stack container.
 * @return User-space pointer to the popped element, or NULL if @p q is NULL or empty.
 */
void EXPORT *stack_pop(stack *q);

/**
 * @brief Pop and return the first (top) element to begin draining the stack in LIFO order.
 *
 * Designed to pair with stack_popnext() in a destructive drain loop. Ownership
 * of each popped node transfers to the caller, who may safely free it with
 * stack_freenode() inside the loop body:
 * @code
 * void *item;
 * for (item = stack_popfirst(s); item != NULL; item = stack_popnext(s)) {
 *     stack_freenode(item);
 * }
 * @endcode
 *
 * @param q Target stack container.
 * @return User-space pointer to the popped top element, or NULL if @p q is NULL or empty.
 * @sa stack_popnext(), stack_pop()
 */
void EXPORT *stack_popfirst(stack *q);

/**
 * @brief Pop and return the next element from the stack during a drain loop.
 *
 * Pops the current top node of @p q in O(1) until the stack is empty.
 * Ownership of the returned node transfers to the caller, who must release it
 * with stack_freenode().
 *
 * @param q Target stack container.
 * @return User-space pointer to the next popped element, or NULL when @p q is empty.
 * @sa stack_popfirst(), stack_pop()
 */
void EXPORT *stack_popnext(stack *q);

/**
 * @brief Return the user-space pointer of the top element without removing it.
 *
 * Begins a non-destructive top-to-bottom traversal when paired with stack_next().
 *
 * @param q Target stack container.
 * @return User-space pointer to the top element, or NULL if @p q is NULL or empty.
 * @sa stack_next()
 */
void EXPORT *stack_first(stack *q);

/**
 * @brief Advance to the next element below @p prev during top-to-bottom stack traversal.
 *
 * @param prev User-space pointer returned by stack_first() or a prior stack_next() call.
 * @return User-space pointer to the next element, or NULL at the bottom of the stack.
 * @sa stack_first()
 */
void EXPORT *stack_next(void *prev);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_stack.c
 * Beginner sample demonstrating intrusive LIFO @c stack usage with both
 */
#endif /* stack_h */