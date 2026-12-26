/**
 * @file rbtree.h
 * @brief Intrusive Red-Black self-balancing binary search tree.
 *
 * Implements a CLRS Red-Black balanced binary search tree using intrusive
 * single-allocation node headers (`RB_HEADER` / `RB_USERSPACE`), O(log n)
 * insertion, lookup, and deletion, O(1)-space iterative clearance,
 * linked-list-style sorted walkers, stack-backed callback traversal, and
 * ASCII directory-style tree dumping. Strictly compliant with ANSI C (C89/C90).
 */
#ifndef RBTREE_H
#define RBTREE_H

#include "libdglib.h"

/** @brief Red node color flag (also indicates detached/unlinked node state). */
#define RB_RED   0

/** @brief Black node color flag (tree root and black-height invariant nodes). */
#define RB_BLACK 1

/** @brief In-order traversal: left, node, right (sorted ascending). */
#define RB_TRAVERSE_ASC  0

/** @brief Reverse in-order traversal: right, node, left (sorted descending). */
#define RB_TRAVERSE_DESC 1

/** @brief Pre-order traversal: node, left, right. */
#define RB_TRAVERSE_PRE  2

/** @brief Post-order traversal: left, right, node. */
#define RB_TRAVERSE_POST 3

/**
 * @brief Intrusive Red-Black tree node header stored immediately before user payload bytes.
 *
 * Custom allocators must allocate `sizeof(rb_node) + payload_size` bytes,
 * zero-initialize the header bytes (so `parent`, `left`, `right` are NULL and
 * `color` is @c RB_RED), and pass `RB_USERSPACE(node)` to tree routines.
 */
typedef struct rb_node {
    struct rb_node *parent; /**< Pointer to parent node, or NULL if this node is root */
    struct rb_node *left;   /**< Pointer to left child subtree, or NULL */
    struct rb_node *right;  /**< Pointer to right child subtree, or NULL */
    unsigned char color;    /**< Node color: @c RB_RED (0) or @c RB_BLACK (1) */
} rb_node;

/**
 * @brief Three-way key/element comparator callback.
 *
 * @param a        Pointer to the search key or candidate payload.
 * @param b        Pointer to an existing node payload stored in the tree.
 * @param user_ctx Opaque caller context pointer (@c t->user_ctx).
 * @return Negative if @p a < @p b, 0 if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*rb_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Visitor callback invoked for each node during rb_traverse().
 *
 * @param data     User-space payload pointer of the visited node.
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return 0 to continue traversal, or non-zero to abort and return that code.
 */
typedef int (*rb_visit_fn)(void *data, void *user_ctx);

/**
 * @brief Formatting callback used by rb_dump() and rb_dumptofile() to print a payload.
 *
 * @param fp       Destination output stream.
 * @param data     User-space payload pointer of the node being printed.
 * @param user_ctx Opaque caller context pointer passed to rb_dump() / rb_dumptofile().
 */
typedef void (*rb_print_fn)(FILE *fp, const void *data, void *user_ctx);

/**
 * @brief Node destructor callback invoked by rb_clear() and rb_kill().
 *
 * @param ptr      User-space payload pointer of the node being destroyed.
 * @param user_ctx Opaque caller context pointer passed to rb_clear() / rb_kill().
 */
typedef void (*rb_free)(void *ptr, void *user_ctx);

/**
 * @brief Red-Black self-balancing binary search tree container descriptor.
 */
typedef struct rbtree {
    rb_node *root;  /**< Root node of the Red-Black tree, or NULL when empty */
    size_t size;    /**< Number of nodes currently stored in the tree */
    rb_cmp cmp;     /**< Comparator function used to order tree elements */
    void *user_ctx; /**< Opaque caller context pointer forwarded to callbacks */
} rbtree;

/**
 * @brief Convert an @c rb_node header pointer to its adjacent user-space payload pointer.
 *
 * @param n Pointer to an @c rb_node header (NULL-safe).
 * @return Pointer to user payload immediately following @p n, or NULL if @p n is NULL.
 */
#define RB_USERSPACE(n) ((n) != NULL ? (void *)((rb_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space payload pointer back to its preceding @c rb_node header.
 *
 * @param n Pointer to user payload returned by rb_newnode() (NULL-safe).
 * @return Pointer to the @c rb_node header immediately preceding @p n, or NULL.
 */
#define RB_HEADER(n)    ((n) != NULL ? ((rb_node *)(n) - 1) : NULL)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize an empty Red-Black tree.
 *
 * @param cmp Three-way comparator callback used to order elements (must be non-NULL).
 * @return Pointer to the initialized @c rbtree, or NULL if @p cmp is NULL or OOM.
 */
rbtree EXPORT *rb_init(rb_cmp cmp);

/**
 * @brief Remove all nodes from the Red-Black tree and reset it to empty for reuse.
 *
 * Performs an O(n)-time, O(1)-space iterative post-order teardown using parent
 * pointers. If @p fn is non-NULL, invokes `fn(RB_USERSPACE(node))` on each
 * detached node; if @p fn is NULL, frees each node block via standard @c free().
 *
 * @param t        Target Red-Black tree (NULL-safe).
 * @param fn       Optional custom node destructor callback, or NULL for standard @c free().
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT rb_clear(rbtree *t, rb_free fn, void *user_ctx);

/**
 * @brief Destroy all nodes in the Red-Black tree and free the tree descriptor itself.
 *
 * @param t        Target Red-Black tree (NULL-safe).
 * @param fn       Optional custom node destructor callback forwarded to rb_clear().
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT rb_kill(rbtree *t, rb_free fn, void *user_ctx);

/**
 * @brief Allocate a single zero-initialized block containing an @c rb_node header
 *        followed by @p size bytes of user payload.
 *
 * @param size Payload size in bytes.
 * @return User-space payload pointer (`RB_USERSPACE(node)`), or NULL on overflow or OOM.
 * @sa rb_freenode()
 */
void EXPORT *rb_newnode(size_t size);

/**
 * @brief Free a node previously allocated with rb_newnode().
 *
 * @note Unlink the node from its tree with rb_delete(), rb_remove(), or
 *       rb_clear() before calling rb_freenode().
 *
 * @param ptr User-space payload pointer returned by rb_newnode() (NULL-safe).
 */
void EXPORT rb_freenode(void *ptr);

/**
 * @brief Two-argument destructor adapter forwarding to rb_freenode().
 *
 * Compatible with ::rb_free callbacks passed to rb_clear() / rb_kill().
 *
 * @param ptr      User-space payload pointer returned by rb_newnode() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT rb_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Insert an intrusive node payload into the Red-Black tree and rebalance.
 *
 * Rejects NULL arguments, duplicate keys (`cmp == 0`), and nodes that are
 * already attached to a tree.
 *
 * @param t    Target Red-Black tree.
 * @param data User-space payload pointer of a detached node.
 * @return @p data on successful insertion, or NULL on duplicate key or error.
 */
void EXPORT *rb_insert(rbtree *t, void *data);

/**
 * @brief Search the Red-Black tree for a node matching @p key.
 *
 * @param t   Target Red-Black tree.
 * @param key Key pointer passed as the first argument to @c t->cmp.
 * @return Matching user-space payload pointer if found, or NULL if absent.
 */
void EXPORT *rb_search(const rbtree *t, const void *key);

/**
 * @brief Find the node matching @p key, unlink and rebalance the tree, and return
 *        its user-space payload pointer without freeing it.
 *
 * @note The caller assumes ownership of the returned detached node and should
 *       release it with rb_freenode() (or a custom allocator free) when done.
 *
 * @param t   Target Red-Black tree.
 * @param key Key pointer passed as the first argument to @c t->cmp.
 * @return Detached user-space payload pointer if found, or NULL if absent.
 */
void EXPORT *rb_delete(rbtree *t, const void *key);

/**
 * @brief Unlink a known attached node @p data directly from @p t and rebalance.
 *
 * Verifies in O(log n) that @p data belongs to @p t before unlinking. Does not
 * free the node.
 *
 * @param t    Target Red-Black tree.
 * @param data User-space payload pointer of the node to unlink.
 * @return @p data if unlinked from @p t, or NULL if @p data is not in @p t.
 */
void EXPORT *rb_remove(rbtree *t, void *data);

/**
 * @brief Return the number of nodes currently stored in the Red-Black tree.
 *
 * @param t Target Red-Black tree.
 * @return Element count (0 if @p t is NULL).
 */
size_t EXPORT rb_size(const rbtree *t);

/**
 * @brief Return the smallest (leftmost) element in the Red-Black tree.
 *
 * Begins an ascending sorted walk when paired with rb_getnext().
 *
 * @param t Target Red-Black tree.
 * @return User-space payload pointer of the minimum node, or NULL if empty.
 * @sa rb_getnext()
 */
void EXPORT *rb_getfirst(const rbtree *t);

/**
 * @brief Return the largest (rightmost) element in the Red-Black tree.
 *
 * Begins a descending sorted walk when paired with rb_getprev().
 *
 * @param t Target Red-Black tree.
 * @return User-space payload pointer of the maximum node, or NULL if empty.
 * @sa rb_getprev()
 */
void EXPORT *rb_getlast(const rbtree *t);

/**
 * @brief Return the in-order successor of @p prev in ascending sorted order.
 *
 * @param prev Current node's user-space payload pointer.
 * @return Next node's user-space payload pointer, or NULL at the end of the tree.
 * @sa rb_getfirst()
 */
void EXPORT *rb_getnext(void *prev);

/**
 * @brief Return the in-order predecessor of @p curr in descending sorted order.
 *
 * @param curr Current node's user-space payload pointer.
 * @return Previous node's user-space payload pointer, or NULL at the start of the tree.
 * @sa rb_getlast()
 */
void EXPORT *rb_getprev(void *curr);

/**
 * @brief Traverse the Red-Black tree iteratively using an inline stack and invoke @p visit.
 *
 * Uses a stack-allocated 128-slot buffer (sufficient for up to 2^64 - 1 nodes in
 * a Red-Black tree) with automatic heap fallback if exceeded. Stops early if
 * @p visit returns a non-zero value.
 *
 * @param t        Target Red-Black tree.
 * @param order    One of @c RB_TRAVERSE_ASC, @c RB_TRAVERSE_DESC,
 *                 @c RB_TRAVERSE_PRE, or @c RB_TRAVERSE_POST.
 * @param visit    Callback invoked on each visited payload.
 * @param user_ctx Opaque context pointer forwarded to @p visit.
 * @return 0 if all nodes were visited, -1 on invalid arguments/OOM, or the non-zero
 *         status code returned by @p visit.
 */
int EXPORT rb_traverse(const rbtree *t, int order, rb_visit_fn visit, void *user_ctx);

/**
 * @brief Render an ASCII directory-style diagram of the Red-Black tree to @p fp.
 *
 * Displays `ROOT`, `+-- R:`, and `+-- L:` connectors along with each node's
 * color (`[R]` or `[B]`).
 *
 * @param t        Target Red-Black tree.
 * @param fp       Destination @c FILE* output stream.
 * @param print_fn Optional payload formatting callback, or NULL to print addresses.
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 */
void EXPORT rb_dump(const rbtree *t, FILE *fp, rb_print_fn print_fn, void *user_ctx);

/**
 * @brief Open a file in binary write mode and dump the Red-Black tree structure to it.
 *
 * @param t         Target Red-Black tree.
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param print_fn  Optional payload formatting callback, or NULL to print addresses.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 * @return 0 on success, or -1 on invalid arguments, I/O open/write error, or close failure.
 */
int EXPORT rb_dumptofile(const rbtree *t, const char *filename,
                         const wchar_t *wfilename, rb_print_fn print_fn,
                         void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_rbtree.c
 * Beginner sample demonstrating intrusive self-balancing @c rbtree
 */
#endif /* RBTREE_H */