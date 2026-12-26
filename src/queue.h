/**
 * @file queue.h
 * @brief Intrusive singly-linked FIFO queue container.
 *
 * Allocates each node header and caller payload in a single contiguous heap
 * block via queue_newnode(), converting between header and user-space pointers
 * with QUEUE_HEADER() and QUEUE_USERSPACE(). Strictly compliant with ANSI C
 * (C89/C90).
 */
#ifndef queue_h
#define queue_h

#include "libdglib.h"

/**
 * @brief Intrusive queue node header structure.
 *
 * Precedes the caller's payload in memory. The payload is allocated with a
 * caller-defined byte size via queue_newnode() and accessed through
 * QUEUE_USERSPACE().
 */
struct queue_node_t
{
	struct queue_node_t *next; /**< Pointer to the next node toward the tail */
};

/**
 * @brief Typedef alias for @c struct @c queue_node_t.
 */
typedef struct queue_node_t queue_node;

/**
 * @brief FIFO queue container descriptor.
 */
struct queue_t
{
	size_t count;      /**< Number of elements currently stored in the queue */
	queue_node *top;   /**< Pointer to the front (oldest / next-to-pop) node */
	queue_node *tail;  /**< Pointer to the back (most recently pushed) node */
	void *user_ctx;    /**< Opaque caller context pointer forwarded to callbacks */
};

/**
 * @brief Typedef alias for @c struct @c queue_t.
 */
typedef struct queue_t queue;

/**
 * @brief Node destructor callback invoked by queue_clear() and queue_kill().
 *
 * Receives the user-space payload pointer (as returned by queue_newnode()).
 * When provided, the callback is responsible for releasing any nested
 * resources and freeing the node block itself via queue_freenode().
 *
 * @param ptr      User-space pointer to the node payload being destroyed.
 * @param user_ctx Opaque caller context pointer passed to queue_clear() / queue_kill().
 */
typedef void (*queue_free)(void *ptr, void *user_ctx);

/**
 * @brief Convert an intrusive @c queue_node header pointer to its user-space payload pointer.
 *
 * @param ptr Pointer to a @c queue_node header (NULL-safe).
 * @return Pointer to the caller payload immediately following the header, or NULL.
 */
#define QUEUE_USERSPACE(ptr) ((ptr != NULL) ? ((void *)((queue_node *)(ptr) + 1)) : NULL)

/**
 * @brief Convert a user-space payload pointer back to its intrusive @c queue_node header.
 *
 * @param n User-space pointer returned by queue_newnode() (NULL-safe).
 * @return Pointer to the preceding @c queue_node header, or NULL.
 */
#define QUEUE_HEADER(n) ((n != NULL) ? ((queue_node *)(n) - 1) : NULL)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize an empty FIFO queue container.
 *
 * @return Pointer to the newly initialized @c queue, or NULL on allocation failure.
 */
queue EXPORT *queue_init(void);

/**
 * @brief Clear all nodes from the queue and free the queue container itself.
 *
 * @param q        Target queue container (NULL-safe).
 * @param fn       Optional destructor callback forwarded to queue_clear().
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT queue_kill(queue *q, queue_free fn, void *user_ctx);

/**
 * @brief Allocate a single zero-initialized block holding a @c queue_node header and payload.
 *
 * @param size Size in bytes of the caller's payload area (must be >= 0).
 * @return User-space pointer ready for caller data, or NULL on invalid size or OOM.
 * @sa queue_freenode(), QUEUE_USERSPACE(), QUEUE_HEADER()
 */
void EXPORT *queue_newnode(int size);

/**
 * @brief Free an unlinked node previously allocated with queue_newnode().
 *
 * @warning Do not call on a node that is still linked inside a @c queue; pop or
 *          clear it first.
 *
 * @param ptr User-space pointer returned by queue_newnode() or queue_pop() (NULL-safe).
 */
void EXPORT queue_freenode(void *ptr);

/**
 * @brief Two-argument destructor adapter forwarding to queue_freenode().
 *
 * Compatible with ::queue_free callbacks passed to queue_clear() / queue_kill().
 *
 * @param ptr      User-space pointer returned by queue_newnode() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT queue_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Remove and destroy all nodes currently stored in the queue.
 *
 * Resets @c count to 0 and both @c top and @c tail to NULL so the container
 * remains valid for reuse. If @p fn is non-NULL, it is invoked with each node's
 * user-space pointer and is expected to call queue_freenode(); if NULL, each
 * node block is freed automatically.
 *
 * @param q        Target queue container (NULL-safe).
 * @param fn       Optional destructor callback for node payloads.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT queue_clear(queue *q, queue_free fn, void *user_ctx);

/**
 * @brief Append an intrusive node to the back (tail) of the queue in O(1).
 *
 * @param q   Target queue container.
 * @param ptr User-space node pointer allocated via queue_newnode().
 */
void EXPORT queue_push(queue *q, void *ptr);

/**
 * @brief Pop and return the front (oldest) element from the queue in O(1).
 *
 * Ownership of the returned node transfers back to the caller, who must
 * eventually release it with queue_freenode() (or push it onto another queue).
 *
 * @param q Target queue container.
 * @return User-space pointer to the popped element, or NULL if @p q is NULL or empty.
 */
void EXPORT *queue_pop(queue *q);

/**
 * @brief Pop and return the first (front) element to begin draining the queue in FIFO order.
 *
 * Designed to pair with queue_popnext() in a destructive drain loop. Ownership
 * of each popped node transfers to the caller, who may safely free it with
 * queue_freenode() inside the loop body:
 * @code
 * void *item;
 * for (item = queue_popfirst(q); item != NULL; item = queue_popnext(q)) {
 *     queue_freenode(item);
 * }
 * @endcode
 *
 * @param q Target queue container.
 * @return User-space pointer to the popped front element, or NULL if @p q is NULL or empty.
 * @sa queue_popnext(), queue_pop()
 */
void EXPORT *queue_popfirst(queue *q);

/**
 * @brief Pop and return the next element from the queue during a FIFO drain loop.
 *
 * Pops the current front node of @p q in O(1) until the queue is empty.
 * Ownership of the returned node transfers to the caller, who must release it
 * with queue_freenode().
 *
 * @param q Target queue container.
 * @return User-space pointer to the next popped element, or NULL when @p q is empty.
 * @sa queue_popfirst(), queue_pop()
 */
void EXPORT *queue_popnext(queue *q);

/**
 * @brief Return the user-space pointer of the front element without removing it.
 *
 * Begins a non-destructive front-to-back traversal when paired with queue_next().
 *
 * @param q Target queue container.
 * @return User-space pointer to the front element, or NULL if @p q is NULL or empty.
 * @sa queue_next()
 */
void EXPORT *queue_first(queue *q);

/**
 * @brief Advance to the next element behind @p prev during front-to-back queue traversal.
 *
 * @param prev User-space pointer returned by queue_first() or a prior queue_next() call.
 * @return User-space pointer to the next element, or NULL at the tail of the queue.
 * @sa queue_first()
 */
void EXPORT *queue_next(void *prev);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_queue.c
 * Beginner sample demonstrating intrusive FIFO @c queue usage with both
 */
#endif /* queue_h */