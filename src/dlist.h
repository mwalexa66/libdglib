/**
 * @file dlist.h
 * @brief Intrusive doubly-linked list container with O(n log n) merge sort.
 *
 * Allocates each dlist_node header and caller payload in a single contiguous
 * heap block via dlist_newnode(), converting between header and user-space
 * pointers with DLST_HEADER() and DLST_USERSPACE(). Strictly compliant with
 * ANSI C (C89/C90).
 */
#ifndef DLIST_H
#define DLIST_H

#include "libdglib.h"

/**
 * @brief Intrusive doubly-linked list node header structure.
 *
 * Precedes the caller's payload in memory. The payload is allocated with a
 * caller-defined byte size via dlist_newnode() and accessed through
 * DLST_USERSPACE().
 */
typedef struct dlist_node {
    struct dlist_node *prev; /**< Pointer to the previous node toward head, or NULL */
    struct dlist_node *next; /**< Pointer to the next node toward tail, or NULL */
} dlist_node;

/**
 * @brief Doubly-linked list container descriptor.
 */
typedef struct dlist {
    dlist_node *head; /**< Pointer to the first node in the list, or NULL if empty */
    dlist_node *tail; /**< Pointer to the last node in the list, or NULL if empty */
    size_t size;      /**< Number of elements currently stored in the list */
    void *user_ctx;   /**< Opaque caller context pointer forwarded to callbacks */
} dlist;

/**
 * @brief Convert an intrusive @c dlist_node header pointer to its user-space payload pointer.
 *
 * @param n Pointer to a @c dlist_node header (NULL-safe).
 * @return Pointer to the caller payload immediately following the header, or NULL.
 */
#define DLST_USERSPACE(n) ((n) != NULL ? (void *)((dlist_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space payload pointer back to its intrusive @c dlist_node header.
 *
 * @param n User-space pointer returned by dlist_newnode() (NULL-safe).
 * @return Pointer to the preceding @c dlist_node header, or NULL.
 */
#define DLST_HEADER(n)    ((n) != NULL ? ((dlist_node *)(n) - 1) : NULL)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Element comparator callback used by dlist_sort().
 *
 * Receives user-space payload pointers for two elements.
 *
 * @param a        User-space pointer to the first element.
 * @param b        User-space pointer to the second element.
 * @param user_ctx Opaque caller context pointer passed to dlist_sort().
 * @return Negative if @p a < @p b, zero if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*dlist_cmp)(void *a, void *b, void *user_ctx);

/**
 * @brief Node destructor callback invoked by dlist_clear() and dlist_kill().
 *
 * Receives the user-space payload pointer (as returned by dlist_newnode()).
 * When provided, the callback is responsible for releasing any nested
 * resources and freeing the node block itself via dlist_freenode().
 *
 * @param ptr      User-space pointer to the node payload being destroyed.
 * @param user_ctx Opaque caller context pointer passed to dlist_clear() / dlist_kill().
 */
typedef void (*dlist_free)(void *ptr, void *user_ctx);

/**
 * @brief Allocate and initialize an empty doubly-linked list container.
 *
 * @return Pointer to the newly initialized @c dlist, or NULL on allocation failure.
 */
dlist EXPORT *dlist_init(void);

/**
 * @brief Remove and destroy all nodes currently stored in the list.
 *
 * Resets @c head and @c tail to NULL and @c size to 0 so the container remains
 * valid for reuse. If @p fn is non-NULL, it is invoked with each node's
 * user-space pointer and is expected to call dlist_freenode(); if NULL, each
 * node block is freed automatically.
 *
 * @param l        Target doubly-linked list container (NULL-safe).
 * @param fn       Optional destructor callback for node payloads.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT dlist_clear(dlist *l, dlist_free fn, void *user_ctx);

/**
 * @brief Clear all nodes from the list and free the list container itself.
 *
 * @param l        Target doubly-linked list container (NULL-safe).
 * @param fn       Optional destructor callback forwarded to dlist_clear().
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT dlist_kill(dlist *l, dlist_free fn, void *user_ctx);

/**
 * @brief Insert an intrusive node at the front (head) of the list in O(1).
 *
 * @param l    Target doubly-linked list container.
 * @param data User-space node pointer allocated via dlist_newnode().
 * @return @p data on success, or NULL if @p l or @p data is NULL or already head/tail.
 */
void EXPORT *dlist_push_front(dlist *l, void *data);

/**
 * @brief Append an intrusive node to the back (tail) of the list in O(1).
 *
 * @param l    Target doubly-linked list container.
 * @param data User-space node pointer allocated via dlist_newnode().
 * @return @p data on success, or NULL if @p l or @p data is NULL or already head/tail.
 */
void EXPORT *dlist_push_back(dlist *l, void *data);

/**
 * @brief Pop and return the first (head) element from the list in O(1).
 *
 * Ownership of the returned node transfers back to the caller, who must
 * eventually release it with dlist_freenode() (or re-insert it into a list).
 *
 * @param l Target doubly-linked list container.
 * @return User-space pointer to the popped head element, or NULL if @p l is NULL or empty.
 */
void EXPORT *dlist_pop_front(dlist *l);

/**
 * @brief Pop and return the last (tail) element from the list in O(1).
 *
 * Ownership of the returned node transfers back to the caller, who must
 * eventually release it with dlist_freenode() (or re-insert it into a list).
 *
 * @param l Target doubly-linked list container.
 * @return User-space pointer to the popped tail element, or NULL if @p l is NULL or empty.
 */
void EXPORT *dlist_pop_back(dlist *l);

/**
 * @brief Insert a new node immediately before an existing node @p a in O(1).
 *
 * @param l Target doubly-linked list container.
 * @param d User-space pointer to the new node allocated via dlist_newnode().
 * @param a User-space pointer to the existing anchor node currently in @p l.
 * @return @p d on success, or NULL if arguments are invalid, @p d == @p a, or @p a is unlinked.
 */
void EXPORT *dlist_insert_before(dlist *l, void *d, void *a);

/**
 * @brief Insert a new node immediately after an existing node @p b in O(1).
 *
 * @param l    Target doubly-linked list container.
 * @param data User-space pointer to the new node allocated via dlist_newnode().
 * @param b    User-space pointer to the existing anchor node currently in @p l.
 * @return @p data on success, or NULL if arguments are invalid, @p data == @p b, or @p b is unlinked.
 */
void EXPORT *dlist_insert_after(dlist *l, void *data, void *b);

/**
 * @brief Unlink and return a node preceding @p a (or matching @p td) in O(1).
 *
 * If @p td is non-NULL, verifies that @p td immediately precedes @p a and is
 * validly linked in @p l, then unlinks @p td. If @p td is NULL, unlinks
 * @p a's predecessor directly via @c prev pointer. Ownership of the unlinked
 * node transfers to the caller, who must release it via dlist_freenode().
 *
 * @param l  Target doubly-linked list container.
 * @param td Optional user-space pointer to the target node to unlink, or NULL.
 * @param a  User-space pointer to the successor node (may be NULL when unlinking tail via @p td).
 * @return User-space pointer to the unlinked node, or NULL if invalid or unlinked.
 */
void EXPORT *dlist_delete_next(dlist *l, void *td, void *a);

/**
 * @brief Unlink a known node directly from the list in O(1).
 *
 * Ownership of the unlinked node transfers back to the caller, who must
 * release it via dlist_freenode(). Safely rejects NULL or already-unlinked nodes.
 *
 * @param l    Target doubly-linked list container.
 * @param data User-space pointer to the node to unlink.
 * @return @p data on success, or NULL if @p l or @p data is NULL or not in @p l.
 */
void EXPORT *dlist_remove(dlist *l, void *data);

/**
 * @brief Allocate a single zero-initialized block holding a @c dlist_node header and payload.
 *
 * @param size Size in bytes of the caller's payload area.
 * @return User-space pointer ready for caller data, or NULL on overflow or allocation failure.
 * @sa dlist_freenode(), DLST_USERSPACE(), DLST_HEADER()
 */
void EXPORT *dlist_newnode(size_t size);

/**
 * @brief Free an unlinked node previously allocated with dlist_newnode().
 *
 * @warning Do not call on a node that is still linked inside a @c dlist; pop,
 *          remove, or clear it first.
 *
 * @param ptr User-space pointer returned by dlist_newnode() or pop/remove routines (NULL-safe).
 */
void EXPORT dlist_freenode(void *ptr);

/**
 * @brief Two-argument destructor adapter forwarding to dlist_freenode().
 *
 * Compatible with ::dlist_free callbacks passed to dlist_clear() / dlist_kill().
 *
 * @param ptr      User-space pointer returned by dlist_newnode() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT dlist_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Return the user-space pointer of the first (head) element without removing it.
 *
 * Begins a non-destructive head-to-tail traversal when paired with dlist_next().
 *
 * @param l Target doubly-linked list container.
 * @return User-space pointer to the first element, or NULL if @p l is NULL or empty.
 * @sa dlist_next(), dlist_last()
 */
void EXPORT *dlist_first(dlist *l);

/**
 * @brief Return the user-space pointer of the last (tail) element without removing it.
 *
 * Begins a non-destructive tail-to-head traversal when paired with dlist_prev().
 *
 * @param l Target doubly-linked list container.
 * @return User-space pointer to the last element, or NULL if @p l is NULL or empty.
 * @sa dlist_prev(), dlist_first()
 */
void EXPORT *dlist_last(dlist *l);

/**
 * @brief Advance to the next element after @p prev during head-to-tail traversal.
 *
 * @param prev User-space pointer returned by dlist_first() or a prior dlist_next() call.
 * @return User-space pointer to the next element, or NULL at the tail of the list.
 * @sa dlist_first(), dlist_prev()
 */
void EXPORT *dlist_next(void *prev);

/**
 * @brief Step backward to the previous element before @p curr during tail-to-head traversal.
 *
 * @param curr User-space pointer returned by dlist_last() or a prior dlist_prev() call.
 * @return User-space pointer to the previous element, or NULL at the head of the list.
 * @sa dlist_last(), dlist_next()
 */
void EXPORT *dlist_prev(void *curr);

/**
 * @brief Sort the doubly-linked list in place using stable O(n log n) merge sort.
 *
 * Relinks both @c prev and @c next pointers in place without moving payload
 * bytes or allocating heap memory, updating @c head and @c tail.
 *
 * @param l        Target doubly-linked list container.
 * @param cmp      Comparator callback ordering pairs of user-space elements.
 * @param user_ctx Opaque caller context pointer forwarded to @p cmp (may be NULL).
 */
void EXPORT dlist_sort(dlist *l, dlist_cmp cmp, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dlist.c
 * Beginner sample demonstrating intrusive doubly-linked @c dlist
 */
#endif /* DLIST_H */