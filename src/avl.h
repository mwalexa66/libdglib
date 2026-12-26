/**
 * @file avl.h
 * @brief Intrusive AVL self-balancing binary search tree (drop-in counterpart to rbtree).
 *
 * Implements a height-balanced binary search tree using intrusive single-allocation
 * node headers (`AVL_HEADER` / `AVL_USERSPACE`), O(log n) insertion, lookup, and
 * deletion, O(1)-space non-recursive clearance, linked-list-style sorted walkers,
 * stack-backed callback traversal, and ASCII directory-style tree dumping.
 * Strictly compliant with ANSI C (C89/C90).
 */
#ifndef AVL_H
#define AVL_H

#include "libdglib.h"

/** @brief In-order traversal: left, node, right (sorted ascending). */
#define AVL_TRAVERSE_ASC  0

/** @brief Reverse in-order traversal: right, node, left (sorted descending). */
#define AVL_TRAVERSE_DESC 1

/** @brief Pre-order traversal: node, left, right. */
#define AVL_TRAVERSE_PRE  2

/** @brief Post-order traversal: left, right, node. */
#define AVL_TRAVERSE_POST 3

/**
 * @brief Intrusive AVL tree node header stored immediately before user payload bytes.
 *
 * Custom allocators must allocate `sizeof(avl_node) + payload_size` bytes,
 * zero-initialize the header bytes (so `parent`, `left`, `right` are NULL and
 * `height` is 0), and pass `AVL_USERSPACE(node)` to tree routines.
 */
typedef struct avl_node {
    struct avl_node *parent; /**< Pointer to parent node, or NULL if this node is root */
    struct avl_node *left;   /**< Pointer to left child subtree, or NULL */
    struct avl_node *right;  /**< Pointer to right child subtree, or NULL */
    int height;              /**< Subtree height (1 for leaf nodes, 0 when detached) */
} avl_node;

/**
 * @brief Three-way key/element comparator callback.
 *
 * @param a        Pointer to the search key or candidate payload.
 * @param b        Pointer to an existing node payload stored in the tree.
 * @param user_ctx Opaque caller context pointer (@c t->user_ctx).
 * @return Negative if @p a < @p b, 0 if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*avl_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Visitor callback invoked for each node during avl_traverse().
 *
 * @param data     User-space payload pointer of the visited node.
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return 0 to continue traversal, or non-zero to abort and return that code.
 */
typedef int (*avl_visit_fn)(void *data, void *user_ctx);

/**
 * @brief Formatting callback used by avl_dump() and avl_dumptofile() to print a payload.
 *
 * @param fp       Destination output stream.
 * @param data     User-space payload pointer of the node being printed.
 * @param user_ctx Opaque caller context pointer passed to avl_dump() / avl_dumptofile().
 */
typedef void (*avl_print_fn)(FILE *fp, const void *data, void *user_ctx);

/**
 * @brief Node destructor callback invoked by avl_clear() and avl_kill().
 *
 * @param ptr      User-space payload pointer of the node being destroyed.
 * @param user_ctx Opaque caller context pointer passed to avl_clear() / avl_kill().
 */
typedef void (*avl_free)(void *ptr, void *user_ctx);

/**
 * @brief AVL self-balancing binary search tree container descriptor.
 */
typedef struct avltree {
    avl_node *root; /**< Root node of the AVL tree, or NULL when empty */
    size_t size;    /**< Number of nodes currently stored in the tree */
    avl_cmp cmp;    /**< Comparator function used to order tree elements */
    void *user_ctx; /**< Opaque caller context pointer forwarded to callbacks */
} avltree;

/**
 * @brief Convert an @c avl_node header pointer to its adjacent user-space payload pointer.
 *
 * @param n Pointer to an @c avl_node header (NULL-safe).
 * @return Pointer to user payload immediately following @p n, or NULL if @p n is NULL.
 */
#define AVL_USERSPACE(n) ((n) != NULL ? (void *)((avl_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space payload pointer back to its preceding @c avl_node header.
 *
 * @param n Pointer to user payload returned by avl_newnode() (NULL-safe).
 * @return Pointer to the @c avl_node header immediately preceding @p n, or NULL.
 */
#define AVL_HEADER(n)    ((n) != NULL ? ((avl_node *)(n) - 1) : NULL)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize an empty AVL tree.
 *
 * @param cmp Three-way comparator callback used to order elements (must be non-NULL).
 * @return Pointer to the initialized @c avltree, or NULL if @p cmp is NULL or OOM.
 */
avltree EXPORT *avl_init(avl_cmp cmp);

/**
 * @brief Remove all nodes from the AVL tree and reset it to empty for reuse.
 *
 * Performs an O(1)-space iterative post-order teardown using parent pointers.
 * If @p fn is non-NULL, invokes `fn(AVL_USERSPACE(node))` on each detached node
 * (pass avl_freenode() for nodes allocated with avl_newnode(), or a custom
 * destructor for arena/pool-backed nodes). Pass NULL to unlink without freeing.
 *
 * @param t        Target AVL tree (NULL-safe).
 * @param fn       Optional node destructor callback, or NULL.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT avl_clear(avltree *t, avl_free fn, void *user_ctx);

/**
 * @brief Destroy all nodes in the AVL tree and free the tree descriptor itself.
 *
 * @param t        Target AVL tree (NULL-safe).
 * @param fn       Optional node destructor callback forwarded to avl_clear().
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT avl_kill(avltree *t, avl_free fn, void *user_ctx);

/**
 * @brief Allocate a single zero-initialized block containing an @c avl_node header
 *        followed by @p size bytes of user payload.
 *
 * @param size Payload size in bytes.
 * @return User-space payload pointer (`AVL_USERSPACE(node)`), or NULL on overflow or OOM.
 * @sa avl_freenode()
 */
void EXPORT *avl_newnode(size_t size);

/**
 * @brief Free a node previously allocated with avl_newnode().
 *
 * @note Unlink the node from its tree with avl_delete(), avl_remove(), or
 *       avl_clear() before calling avl_freenode().
 *
 * @param ptr User-space payload pointer returned by avl_newnode() (NULL-safe).
 */
void EXPORT avl_freenode(void *ptr);

/**
 * @brief Two-argument destructor adapter forwarding to avl_freenode().
 *
 * Compatible with ::avl_free callbacks passed to avl_clear() / avl_kill().
 *
 * @param ptr      User-space payload pointer returned by avl_newnode() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT avl_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Insert an intrusive node payload into the AVL tree and rebalance.
 *
 * Rejects NULL arguments, duplicate keys (`cmp == 0`), and nodes that are
 * already attached to a tree (`height != 0` or non-NULL links).
 *
 * @param t    Target AVL tree.
 * @param data User-space payload pointer of a detached node.
 * @return @p data on successful insertion, or NULL on duplicate key or error.
 */
void EXPORT *avl_insert(avltree *t, void *data);

/**
 * @brief Search the AVL tree for a node matching @p key.
 *
 * @param t   Target AVL tree.
 * @param key Key pointer passed as the first argument to @c t->cmp.
 * @return Matching user-space payload pointer if found, or NULL if absent.
 */
void EXPORT *avl_search(const avltree *t, const void *key);

/**
 * @brief Find the node matching @p key, unlink and rebalance the tree, and return
 *        its user-space payload pointer without freeing it.
 *
 * @note The caller assumes ownership of the returned detached node and should
 *       release it with avl_freenode() (or a custom allocator free) when done.
 *
 * @param t   Target AVL tree.
 * @param key Key pointer passed as the first argument to @c t->cmp.
 * @return Detached user-space payload pointer if found, or NULL if absent.
 */
void EXPORT *avl_delete(avltree *t, const void *key);

/**
 * @brief Unlink a known attached node @p data directly from @p t and rebalance.
 *
 * Verifies in O(log n) that @p data belongs to @p t before unlinking. Does not
 * free the node.
 *
 * @param t    Target AVL tree.
 * @param data User-space payload pointer of the node to unlink.
 * @return @p data if unlinked from @p t, or NULL if @p data is not in @p t.
 */
void EXPORT *avl_remove(avltree *t, void *data);

/**
 * @brief Return the number of nodes currently stored in the AVL tree.
 *
 * @param t Target AVL tree.
 * @return Element count (0 if @p t is NULL).
 */
size_t EXPORT avl_size(const avltree *t);

/**
 * @brief Return the smallest (leftmost) element in the AVL tree.
 *
 * Begins an ascending sorted walk when paired with avl_getnext().
 *
 * @param t Target AVL tree.
 * @return User-space payload pointer of the minimum node, or NULL if empty.
 * @sa avl_getnext()
 */
void EXPORT *avl_getfirst(const avltree *t);

/**
 * @brief Return the largest (rightmost) element in the AVL tree.
 *
 * Begins a descending sorted walk when paired with avl_getprev().
 *
 * @param t Target AVL tree.
 * @return User-space payload pointer of the maximum node, or NULL if empty.
 * @sa avl_getprev()
 */
void EXPORT *avl_getlast(const avltree *t);

/**
 * @brief Return the in-order successor of @p prev in ascending sorted order.
 *
 * @param prev Current node's user-space payload pointer.
 * @return Next node's user-space payload pointer, or NULL at the end of the tree.
 * @sa avl_getfirst()
 */
void EXPORT *avl_getnext(void *prev);

/**
 * @brief Return the in-order predecessor of @p curr in descending sorted order.
 *
 * @param curr Current node's user-space payload pointer.
 * @return Previous node's user-space payload pointer, or NULL at the start of the tree.
 * @sa avl_getlast()
 */
void EXPORT *avl_getprev(void *curr);

/**
 * @brief Traverse the AVL tree iteratively using an inline stack and invoke @p visit.
 *
 * Uses a stack-allocated 128-slot buffer (sufficient for up to 2^89 nodes in an
 * AVL tree) with automatic heap fallback if exceeded. Stops early if @p visit
 * returns a non-zero value.
 *
 * @param t        Target AVL tree.
 * @param order    One of @c AVL_TRAVERSE_ASC, @c AVL_TRAVERSE_DESC,
 *                 @c AVL_TRAVERSE_PRE, or @c AVL_TRAVERSE_POST.
 * @param visit    Callback invoked on each visited payload.
 * @param user_ctx Opaque context pointer forwarded to @p visit.
 * @return 0 if all nodes were visited, -1 on invalid arguments/OOM, or the non-zero
 *         status code returned by @p visit.
 */
int EXPORT avl_traverse(const avltree *t, int order, avl_visit_fn visit, void *user_ctx);

/**
 * @brief Render an ASCII directory-style diagram of the AVL tree to @p fp.
 *
 * Displays `ROOT`, `+-- [L]`, and `+-- [R]` connectors along with each node's
 * height (`h=...`) and balance factor (`bf=...`).
 *
 * @param t        Target AVL tree.
 * @param fp       Destination @c FILE* output stream.
 * @param print_fn Optional payload formatting callback, or NULL to print addresses.
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 */
void EXPORT avl_dump(const avltree *t, FILE *fp, avl_print_fn print_fn, void *user_ctx);

/**
 * @brief Open a file in binary write mode and dump the AVL tree structure to it.
 *
 * @param t         Target AVL tree.
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param print_fn  Optional payload formatting callback, or NULL to print addresses.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 * @return 0 on success, or -1 on invalid arguments, I/O open/write error, or close failure.
 */
int EXPORT avl_dumptofile(const avltree *t, const char *filename,
                          const wchar_t *wfilename, avl_print_fn print_fn,
                          void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_avl.c
 * Beginner sample demonstrating intrusive self-balancing @c avltree
 */
#endif /* AVL_H */