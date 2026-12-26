/**
 * @file slist.h
 * @brief Intrusive singly-linked list container with O(n log n) merge sort.
 *
 * Allocates each list_node header and caller payload in a single contiguous
 * heap block via list_newnode(), converting between header and user-space
 * pointers with LIST_HEADER() and LIST_USERSPACE(). Strictly compliant with
 * ANSI C (C89/C90).
 */
#ifndef slist_h
#define slist_h

#include "libdglib.h"

/**
 * @brief Intrusive singly-linked list node header structure.
 *
 * Precedes the caller's payload in memory. The payload is allocated with a
 * caller-defined byte size via list_newnode() and accessed through
 * LIST_USERSPACE().
 */
typedef struct list_node {
    struct list_node *next; /**< Pointer to the next node in the list */
} list_node;

/**
 * @brief Singly-linked list container descriptor.
 */
typedef struct list {
    list_node *head; /**< Pointer to the first node in the list, or NULL if empty */
    list_node *tail; /**< Pointer to the last node in the list, or NULL if empty */
    size_t size;     /**< Number of elements currently stored in the list */
    void *user_ctx;  /**< Opaque caller context pointer forwarded to callbacks */
} list;

/**
 * @brief Convert an intrusive @c list_node header pointer to its user-space payload pointer.
 *
 * @param n Pointer to a @c list_node header (NULL-safe).
 * @return Pointer to the caller payload immediately following the header, or NULL.
 */
#define LIST_USERSPACE(n) ((n) != NULL ? (void *)((list_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space payload pointer back to its intrusive @c list_node header.
 *
 * @param n User-space pointer returned by list_newnode() (NULL-safe).
 * @return Pointer to the preceding @c list_node header, or NULL.
 */
#define LIST_HEADER(n)    ((n) != NULL ? ((list_node *)(n) - 1) : NULL)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Element comparator callback used by list_sort().
 *
 * Receives user-space payload pointers for two elements.
 *
 * @param a        User-space pointer to the first element.
 * @param b        User-space pointer to the second element.
 * @param user_ctx Opaque caller context pointer passed to list_sort().
 * @return Negative if @p a < @p b, zero if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*list_cmp)(void *a, void *b, void *user_ctx);

/**
 * @brief Node destructor callback invoked by list_clear() and list_kill().
 *
 * Receives the user-space payload pointer (as returned by list_newnode()).
 * When provided, the callback is responsible for releasing any nested
 * resources and freeing the node block itself via list_freenode().
 *
 * @param ptr      User-space pointer to the node payload being destroyed.
 * @param user_ctx Opaque caller context pointer passed to list_clear() / list_kill().
 */
typedef void (*list_free)(void *ptr, void *user_ctx);

/**
 * @brief Allocate and initialize an empty singly-linked list container.
 *
 * @return Pointer to the newly initialized @c list, or NULL on allocation failure.
 */
list EXPORT *list_init(void);

/**
 * @brief Remove and destroy all nodes currently stored in the list.
 *
 * Resets @c head and @c tail to NULL and @c size to 0 so the container remains
 * valid for reuse. If @p fn is non-NULL, it is invoked with each node's
 * user-space pointer and is expected to call list_freenode(); if NULL, each
 * node block is freed automatically.
 *
 * @param l        Target list container (NULL-safe).
 * @param fn       Optional destructor callback for node payloads.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT list_clear(list *l, list_free fn, void *user_ctx);

/**
 * @brief Clear all nodes from the list and free the list container itself.
 *
 * @param l        Target list container (NULL-safe).
 * @param fn       Optional destructor callback forwarded to list_clear().
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT list_kill(list *l, list_free fn, void *user_ctx);

/**
 * @brief Insert an intrusive node at the front (head) of the list in O(1).
 *
 * @param l    Target list container.
 * @param data User-space node pointer allocated via list_newnode().
 * @return @p data on success, or NULL if @p l or @p data is NULL.
 */
void EXPORT *list_push_front(list *l, void *data);

/**
 * @brief Append an intrusive node to the back (tail) of the list in O(1).
 *
 * @param l    Target list container.
 * @param data User-space node pointer allocated via list_newnode().
 * @return @p data on success, or NULL if @p l or @p data is NULL.
 */
void EXPORT *list_push_back(list *l, void *data);

/**
 * @brief Pop and return the last (tail) element from the list in O(n).
 *
 * Ownership of the returned node transfers back to the caller, who must
 * eventually release it with list_freenode() (or re-insert it into a list).
 *
 * @param l Target list container.
 * @return User-space pointer to the popped tail element, or NULL if @p l is NULL or empty.
 */
void EXPORT *list_pop_back(list *l);

/**
 * @brief Pop and return the first (head) element from the list in O(1).
 *
 * Ownership of the returned node transfers back to the caller, who must
 * eventually release it with list_freenode() (or re-insert it into a list).
 *
 * @param l Target list container.
 * @return User-space pointer to the popped head element, or NULL if @p l is NULL or empty.
 */
void EXPORT *list_pop_front(list *l);

/**
 * @brief Insert a new node immediately before an existing node @p a in O(n).
 *
 * @param l Target list container.
 * @param d User-space pointer to the new node allocated via list_newnode().
 * @param a User-space pointer to the existing anchor node currently in @p l.
 * @return @p d on success, or NULL if arguments are invalid, @p d == @p a, or @p a is not in @p l.
 */
void EXPORT *list_insert_before(list *l, void *d, void *a);

/**
 * @brief Insert a new node immediately after an existing node @p b in O(1).
 *
 * @param l    Target list container.
 * @param data User-space pointer to the new node allocated via list_newnode().
 * @param b    User-space pointer to the existing anchor node currently in @p l.
 * @return @p data on success, or NULL if arguments are invalid or @p data == @p b.
 */
void EXPORT *list_insert_after(list *l, void *data, void *b);

/**
 * @brief Unlink and return a node preceding @p a (or matching @p td) in O(n).
 *
 * If @p td is non-NULL, verifies that @p td immediately precedes @p a in @p l
 * and unlinks @p td. If @p td is NULL, searches for and unlinks the node
 * immediately preceding @p a. Ownership of the unlinked node transfers to the
 * caller, who must release it via list_freenode().
 *
 * @param l  Target list container.
 * @param td Optional user-space pointer to the target node to unlink, or NULL.
 * @param a  User-space pointer to the successor node (may be NULL when unlinking tail via @p td).
 * @return User-space pointer to the unlinked node, or NULL if not found or invalid.
 */
void EXPORT *list_delete_next(list *l, void *td, void *a);

/**
 * @brief Allocate a single zero-initialized block holding a @c list_node header and payload.
 *
 * @param size Size in bytes of the caller's payload area.
 * @return User-space pointer ready for caller data, or NULL on overflow or allocation failure.
 * @sa list_freenode(), LIST_USERSPACE(), LIST_HEADER()
 */
void EXPORT *list_newnode(size_t size);

/**
 * @brief Free an unlinked node previously allocated with list_newnode().
 *
 * @warning Do not call on a node that is still linked inside a @c list; pop,
 *          delete, or clear it first.
 *
 * @param ptr User-space pointer returned by list_newnode() or pop/delete routines (NULL-safe).
 */
void EXPORT list_freenode(void *ptr);

/**
 * @brief Two-argument destructor adapter forwarding to list_freenode().
 *
 * Compatible with ::list_free callbacks passed to list_clear() / list_kill().
 *
 * @param ptr      User-space pointer returned by list_newnode() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT list_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Return the user-space pointer of the first (head) element without removing it.
 *
 * Begins a non-destructive head-to-tail traversal when paired with list_next().
 *
 * @param l Target list container.
 * @return User-space pointer to the first element, or NULL if @p l is NULL or empty.
 * @sa list_next()
 */
void EXPORT *list_first(list *l);

/**
 * @brief Advance to the next element after @p prev during head-to-tail traversal.
 *
 * @param prev User-space pointer returned by list_first() or a prior list_next() call.
 * @return User-space pointer to the next element, or NULL at the end of the list.
 * @sa list_first()
 */
void EXPORT *list_next(void *prev);

/**
 * @brief Sort the list in place using stable O(n log n) merge sort.
 *
 * Relinks intrusive node headers without moving payload bytes or allocating
 * heap memory, updating both @c head and @c tail pointers.
 *
 * @param l        Target list container.
 * @param cmp      Comparator callback ordering pairs of user-space elements.
 * @param user_ctx Opaque caller context pointer forwarded to @p cmp (may be NULL).
 */
void EXPORT list_sort(list *l, list_cmp cmp, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_slist.c
 * Beginner sample demonstrating intrusive singly-linked @c list
 */
#endif /* slist_h */