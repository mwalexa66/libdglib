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
 * generic hierarchical DOM tree header file (with embedded mpool allocator)
 ******************************************************************************/

/**
 * @file dom.h
 * @brief Generic intrusive hierarchical DOM tree with embedded slab memory pool.
 */

#ifndef DOM_H
#define DOM_H

#include "libdglib.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/** @name Subtree Traversal Orders
 *  @{
 */
#define DOM_TRAVERSE_PRE  0 /**< Pre-order traversal: visit parent before children */
#define DOM_TRAVERSE_POST 1 /**< Post-order traversal: visit children before parent */
/** @} */

/**
 * @struct dom_node
 * @brief Intrusive hierarchical DOM tree node header preceding user payload bytes.
 *
 * Allocated from the embedded power-of-two slab pool via dom_newnode() and
 * converted to/from user payload pointers with @ref DOM_USERSPACE and @ref DOM_HEADER.
 */
typedef struct dom_node {
    struct dom_node *parent;        /**< Parent node in the hierarchy (NULL for root or detached) */
    struct dom_node *first_child;   /**< First child in the doubly-linked child list */
    struct dom_node *last_child;    /**< Last child in the doubly-linked child list */
    struct dom_node *prev_sibling;  /**< Previous sibling under the same parent */
    struct dom_node *next_sibling;  /**< Next sibling under the same parent */
    unsigned char pool_idx;         /**< Slab size-class index (0xFF when freed) */
} dom_node;

/**
 * @struct dom_tree
 * @brief Hierarchical DOM tree container descriptor.
 */
typedef struct dom_tree {
    dom_node *root; /**< Root node header of the tree (NULL when empty) */
    size_t size;    /**< Total number of nodes currently attached in the tree */
    void *user_ctx; /**< Opaque caller context pointer forwarded to callbacks */
} dom_tree;

/**
 * @struct dom_iter
 * @brief Mutation-safe child and sibling iterator state.
 *
 * Pre-fetches the next node pointer on every step so callers may safely
 * detach or delete the currently yielded node during iteration.
 */
typedef struct dom_iter {
    dom_node *curr;         /**< Next node header to yield on dom_iter_next() */
    dom_node *next;         /**< Pre-fetched node header following @c curr */
    const dom_node *stop;   /**< Optional node header to skip (used when excluding self) */
    int reverse;            /**< Non-zero when iterating children in reverse order */
} dom_iter;

/**
 * @brief Predicate callback used by search functions to test a node.
 *
 * @param node User-space node payload pointer (`DOM_USERSPACE(n)`).
 * @param ctx  Caller-supplied context pointer.
 * @return Non-zero if @p node matches, 0 otherwise.
 */
typedef int (*dom_pred_fn)(const void *node, const void *ctx);

/**
 * @brief Visitor callback used by traversal and multi-match search functions.
 *
 * @param node User-space node payload pointer (`DOM_USERSPACE(n)`).
 * @param ctx  Caller-supplied context pointer.
 * @return 0 to continue traversal, or non-zero to stop early.
 */
typedef int (*dom_visit_fn)(void *node, void *ctx);

/**
 * @brief Formatting callback used by dom_dump(), dom_dump_subtree(), and dom_dumptofile().
 *
 * @param fp       Destination output stream.
 * @param node     User-space node payload pointer (`DOM_USERSPACE(n)`).
 * @param user_ctx Opaque caller context pointer passed to dom_dump() / dom_dump_subtree() / dom_dumptofile().
 */
typedef void (*dom_print_fn)(FILE *fp, const void *node, void *user_ctx);

/**
 * @brief Destructor callback for DOM node user-space pointers.
 *
 * @param ptr      User-space node payload pointer (`DOM_USERSPACE(n)`) to destroy.
 * @param user_ctx Opaque caller context pointer passed to dom_clear() / dom_kill() / dom_delete() / dom_delete_children().
 */
typedef void (*dom_free)(void *ptr, void *user_ctx);

/** @name Intrusive Node Header / User-Space Pointer Macros
 *  @{
 */

/**
 * @brief Convert a @c dom_node header pointer to its user-space payload pointer.
 * @param n Pointer to @c dom_node (NULL-safe).
 * @return User-space payload pointer, or NULL if @p n is NULL.
 */
#define DOM_USERSPACE(n) ((n) != NULL ? (void *)((dom_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space node payload pointer back to its @c dom_node header.
 * @param n User-space node payload pointer (NULL-safe).
 * @return Pointer to @c dom_node header, or NULL if @p n is NULL.
 */
#define DOM_HEADER(n)    ((n) != NULL ? ((dom_node *)(n) - 1) : NULL)

/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/*
 * tree creation, clearance, destruction, and embedded pool cleanup
 */

/**
 * @brief Allocate and initialize an empty DOM tree descriptor from the embedded pool.
 * @return Pointer to a newly initialized @c dom_tree, or NULL on allocation failure.
 * @note The embedded slab pools are not internally synchronized; synchronize
 *       externally if sharing across threads.
 */
dom_tree EXPORT *dom_init(void);

/**
 * @brief Destroy all nodes in @p t and reset the tree to empty without freeing @p t.
 * @param t        Target DOM tree (NULL-safe).
 * @param freenode Optional node destructor callback; if non-NULL, it is responsible
 *                 for releasing any payload resources and calling dom_freenode().
 *                 If NULL, dom_freenode() is called automatically on each node.
 * @param user_ctx Opaque caller context pointer forwarded to @p freenode (may be NULL).
 */
void EXPORT dom_clear(dom_tree *t, dom_free freenode, void *user_ctx);

/**
 * @brief Destroy all nodes in @p t and return the @c dom_tree container to its pool.
 * @param t        Target DOM tree (NULL-safe).
 * @param freenode Optional node destructor callback (see dom_clear()).
 * @param user_ctx Opaque caller context pointer forwarded to @p freenode (may be NULL).
 */
void EXPORT dom_kill(dom_tree *t, dom_free freenode, void *user_ctx);

/**
 * @brief Release all backing slab memory held by the embedded tree and node pools.
 * @warning Ensure all active @c dom_tree and node instances have been destroyed
 *          before calling this teardown routine.
 */
void EXPORT dom_pool_shutdown(void);

/*
 * node allocation and deallocation (served exclusively by embedded mpool)
 */

/**
 * @brief Allocate a zero-initialized DOM node header plus @p size user payload bytes.
 * @param size Payload size in bytes following the @c dom_node header.
 * @return User-space payload pointer (`DOM_USERSPACE`), or NULL on overflow,
 *         unsupported size class (> 2 GiB), or allocation failure.
 */
void EXPORT *dom_newnode(size_t size);

/**
 * @brief Return a node allocated via dom_newnode() back to the embedded slab pool.
 * @param ptr User-space node payload pointer (NULL-safe and idempotent against
 *            immediate duplicate calls).
 */
void EXPORT dom_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping dom_freenode() for dom_clear(), dom_kill(), and dom_delete().
 * @param ptr      User-space node payload pointer (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT dom_freenode_cb(void *ptr, void *user_ctx);

/*
 * hierarchy insertion (root, children, siblings, parent wrapping)
 */

/**
 * @brief Set an unattached node (or detached subtree) as the root of an empty tree.
 * @param t    Target DOM tree (must be empty).
 * @param data User-space node pointer allocated via dom_newnode().
 * @return @p data on success, or NULL if @p t is non-empty or arguments are invalid.
 */
void EXPORT *dom_set_root(dom_tree *t, void *data);

/**
 * @brief Append @p child as the last child of @p parent inside @p t.
 *
 * If @p parent is NULL, behaves identically to dom_set_root(@p t, @p child).
 *
 * @param t      Target DOM tree.
 * @param parent Parent user-space node pointer belonging to @p t (or NULL for root).
 * @param child  Unattached user-space node (or detached subtree) to append.
 * @return @p child on success, or NULL on invalid arguments or foreign @p parent.
 */
void EXPORT *dom_append_child(dom_tree *t, void *parent, void *child);

/**
 * @brief Insert @p child as the first child of @p parent inside @p t.
 *
 * If @p parent is NULL, behaves identically to dom_set_root(@p t, @p child).
 *
 * @param t      Target DOM tree.
 * @param parent Parent user-space node pointer belonging to @p t (or NULL for root).
 * @param child  Unattached user-space node (or detached subtree) to prepend.
 * @return @p child on success, or NULL on invalid arguments or foreign @p parent.
 */
void EXPORT *dom_prepend_child(dom_tree *t, void *parent, void *child);

/**
 * @brief Insert @p new_node immediately before @p sibling under the same parent.
 * @param t        Target DOM tree.
 * @param sibling  Existing non-root node belonging to @p t.
 * @param new_node Unattached user-space node (or detached subtree) to insert.
 * @return @p new_node on success, or NULL if @p sibling is root, foreign, or invalid.
 */
void EXPORT *dom_insert_before(dom_tree *t, void *sibling, void *new_node);

/**
 * @brief Insert @p new_node immediately after @p sibling under the same parent.
 * @param t        Target DOM tree.
 * @param sibling  Existing non-root node belonging to @p t.
 * @param new_node Unattached user-space node (or detached subtree) to insert.
 * @return @p new_node on success, or NULL if @p sibling is root, foreign, or invalid.
 */
void EXPORT *dom_insert_after(dom_tree *t, void *sibling, void *new_node);

/**
 * @brief Splice @p new_parent into @p target's position and make @p target its sole child.
 * @param t          Target DOM tree.
 * @param target     Existing node belonging to @p t (may be root or interior node).
 * @param new_parent Unattached childless node allocated via dom_newnode().
 * @return @p new_parent on success, or NULL on invalid arguments.
 */
void EXPORT *dom_wrap_node(dom_tree *t, void *target, void *new_parent);

/*
 * unlinking and subtree deletion
 */

/**
 * @brief Unlink @p node (and its entire subtree) from @p t without freeing memory.
 * @param t    Target DOM tree.
 * @param node User-space node pointer belonging to @p t.
 * @return Detached @p node pointer on success, or NULL if @p node is not in @p t.
 */
void EXPORT *dom_detach(dom_tree *t, void *node);

/**
 * @brief Detach @p node from @p t and recursively free @p node and all descendants.
 * @param t        Target DOM tree.
 * @param node     User-space node pointer belonging to @p t.
 * @param freenode Optional node destructor callback (see dom_clear()).
 * @param user_ctx Opaque caller context pointer forwarded to @p freenode (may be NULL).
 * @return 0 on success, or -1 if @p node does not belong to @p t.
 */
int EXPORT dom_delete(dom_tree *t, void *node, dom_free freenode, void *user_ctx);

/**
 * @brief Remove and recursively free all direct children and descendants of @p parent.
 * @param t        Target DOM tree.
 * @param parent   User-space node pointer belonging to @p t.
 * @param freenode Optional node destructor callback (see dom_clear()).
 * @param user_ctx Opaque caller context pointer forwarded to @p freenode (may be NULL).
 * @return 0 on success, or -1 if @p parent does not belong to @p t.
 */
int EXPORT dom_delete_children(dom_tree *t, void *parent, dom_free freenode, void *user_ctx);

/*
 * hierarchy navigation and metrics
 */

/**
 * @brief Return the root node of @p t.
 * @param t Source DOM tree.
 * @return Root user-space node pointer, or NULL if @p t is NULL or empty.
 */
void EXPORT *dom_root(const dom_tree *t);

/**
 * @brief Return the parent of @p node.
 * @param node User-space node pointer.
 * @return Parent user-space node pointer, or NULL if @p node is NULL or root.
 */
void EXPORT *dom_parent(const void *node);

/**
 * @brief Return the first child of @p node.
 * @param node User-space node pointer.
 * @return First child user-space node pointer, or NULL if @p node has no children.
 */
void EXPORT *dom_first_child(const void *node);

/**
 * @brief Return the last child of @p node.
 * @param node User-space node pointer.
 * @return Last child user-space node pointer, or NULL if @p node has no children.
 */
void EXPORT *dom_last_child(const void *node);

/**
 * @brief Return the next sibling immediately following @p node.
 * @param node User-space node pointer.
 * @return Next sibling user-space node pointer, or NULL at the end of the sibling list.
 */
void EXPORT *dom_next_sibling(const void *node);

/**
 * @brief Return the previous sibling immediately preceding @p node.
 * @param node User-space node pointer.
 * @return Previous sibling user-space node pointer, or NULL at the start of the sibling list.
 */
void EXPORT *dom_prev_sibling(const void *node);

/**
 * @brief Return the total number of nodes currently attached in @p t.
 * @param t Source DOM tree.
 * @return Node count (0 if @p t is NULL or empty).
 */
size_t EXPORT dom_size(const dom_tree *t);

/**
 * @brief Count the direct children of @p parent.
 * @param parent User-space parent node pointer.
 * @return Number of direct children (0 if @p parent is NULL or a leaf).
 */
size_t EXPORT dom_child_count(const void *parent);

/**
 * @brief Compute the depth of @p node from its root (root depth is 0).
 * @param node User-space node pointer.
 * @return Edge distance from the root node (0 if @p node is NULL or root).
 */
size_t EXPORT dom_depth(const void *node);

/**
 * @brief Test whether @p ancestor is a strict ancestor of @p node.
 * @param ancestor Candidate ancestor user-space node pointer.
 * @param node     Candidate descendant user-space node pointer.
 * @return 1 if @p ancestor lies on @p node's strict ancestor chain, 0 otherwise.
 */
int EXPORT dom_is_ancestor(const void *ancestor, const void *node);

/*
 * child and sibling iterators (safe against current-node removal)
 */

/**
 * @brief Initialize a forward iterator over the direct children of @p parent.
 * @param it     Iterator state to initialize.
 * @param parent User-space parent node pointer (may be NULL for empty iteration).
 */
void EXPORT dom_iter_children(dom_iter *it, const void *parent);

/**
 * @brief Initialize a reverse iterator over the direct children of @p parent.
 * @param it     Iterator state to initialize.
 * @param parent User-space parent node pointer (may be NULL for empty iteration).
 */
void EXPORT dom_iter_children_rev(dom_iter *it, const void *parent);

/**
 * @brief Initialize a forward iterator across all siblings sharing @p node's parent.
 * @param it           Iterator state to initialize.
 * @param node         Reference user-space node pointer.
 * @param include_self Non-zero to yield @p node in sequence, 0 to skip @p node.
 */
void EXPORT dom_iter_siblings(dom_iter *it, const void *node, int include_self);

/**
 * @brief Advance @p it and return the next user-space node pointer.
 * @param it Active iterator state.
 * @return Next user-space node pointer, or NULL when iteration is complete.
 */
void EXPORT *dom_iter_next(dom_iter *it);

/*
 * search and subtree traversal
 */

/**
 * @brief Find the first node in @p subtree_root matching @p pred (pre-order DFS).
 * @param subtree_root User-space root node of the subtree to search.
 * @param pred         Predicate callback testing each node.
 * @param ctx          Context pointer passed to @p pred.
 * @return First matching user-space node pointer, or NULL if none matches.
 */
void EXPORT *dom_find(const void *subtree_root, dom_pred_fn pred, const void *ctx);

/**
 * @brief Find the first direct child of @p parent matching @p pred.
 * @param parent User-space parent node pointer.
 * @param pred   Predicate callback testing each child.
 * @param ctx    Context pointer passed to @p pred.
 * @return First matching child user-space pointer, or NULL if none matches.
 */
void EXPORT *dom_find_child(const void *parent, dom_pred_fn pred, const void *ctx);

/**
 * @brief Find the first following sibling after @p node matching @p pred.
 * @param node Starting user-space node pointer (not tested itself).
 * @param pred Predicate callback testing each subsequent sibling.
 * @param ctx  Context pointer passed to @p pred.
 * @return First matching following sibling pointer, or NULL if none matches.
 */
void EXPORT *dom_find_sibling(const void *node, dom_pred_fn pred, const void *ctx);

/**
 * @brief Find the nearest strict ancestor of @p node matching @p pred.
 * @param node Starting user-space node pointer (not tested itself).
 * @param pred Predicate callback testing each ancestor upward toward root.
 * @param ctx  Context pointer passed to @p pred.
 * @return First matching ancestor user-space pointer, or NULL if none matches.
 */
void EXPORT *dom_find_ancestor(const void *node, dom_pred_fn pred, const void *ctx);

/**
 * @brief Count and optionally visit all nodes in @p subtree_root matching @p pred.
 * @param subtree_root User-space root node of the subtree to search.
 * @param pred         Predicate callback testing each node.
 * @param ctx          Context pointer passed to @p pred.
 * @param on_match     Optional visitor callback invoked for each match (may be NULL).
 * @param visit_ctx    Context pointer passed to @p on_match.
 * @return Number of matching nodes visited before completion or early stop.
 */
size_t EXPORT dom_find_all(const void *subtree_root, dom_pred_fn pred, const void *ctx,
                           dom_visit_fn on_match, void *visit_ctx);

/**
 * @brief Traverse @p subtree_root iteratively in pre-order or post-order.
 * @param subtree_root User-space root node of the subtree to traverse.
 * @param order        Traversal order: @ref DOM_TRAVERSE_PRE or @ref DOM_TRAVERSE_POST.
 * @param visit        Visitor callback invoked on each node.
 * @param user_ctx     Context pointer passed to @p visit.
 * @return 0 on full traversal, -1 on invalid @p order, or the non-zero return
 *         value from @p visit if stopped early.
 */
int EXPORT dom_traverse(const void *subtree_root, int order,
                        dom_visit_fn visit, void *user_ctx);

/*
 * ASCII directory-style hierarchy dump
 */

/**
 * @brief Render an ASCII directory-style tree diagram of @p t to @p fp.
 * @param t        Source DOM tree.
 * @param fp       Destination output stream.
 * @param print_fn Optional node formatting callback (prints address if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 */
void EXPORT dom_dump(const dom_tree *t, FILE *fp, dom_print_fn print_fn, void *user_ctx);

/**
 * @brief Render an ASCII directory-style tree diagram rooted at @p subtree_root.
 * @param subtree_root User-space root node of the subtree to print.
 * @param fp           Destination output stream.
 * @param print_fn     Optional node formatting callback (prints address if NULL).
 * @param user_ctx     Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 */
void EXPORT dom_dump_subtree(const void *subtree_root, FILE *fp, dom_print_fn print_fn,
                             void *user_ctx);

/**
 * @brief Write an ASCII directory-style tree diagram of @p t to a file path.
 *
 * Uses @p filename when non-NULL; otherwise falls back to @p wfilename on Windows.
 *
 * @param t         Source DOM tree.
 * @param filename  Narrow file path, or NULL to use @p wfilename.
 * @param wfilename Wide file path (Windows `_wfopen`), or NULL.
 * @param print_fn  Optional node formatting callback.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 * @return 0 on success, 1 on invalid arguments, or 2 if the file could not be
 *         opened or written.
 */
int EXPORT dom_dumptofile(const dom_tree *t, const char *filename, const wchar_t *wfilename,
                          dom_print_fn print_fn, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dom.c
 * Beginner sample demonstrating the slab-pooled intrusive hierarchical
 */
#endif /* DOM_H */