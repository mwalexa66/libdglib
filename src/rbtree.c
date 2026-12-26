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
 * red-black self-balancing binary search tree implementation (stateless)
 *****************************************************************************/
#include "libdglib.h"

#define RB_IS_BLACK(n) ((n) == NULL || (n)->color == RB_BLACK)
#define RB_IS_RED(n)   ((n) != NULL && (n)->color == RB_RED)
#define RB_MAX_STACK   128

/****************************************************************************
 * internal rotations and rebalancing helpers
 ****************************************************************************/
static void rb_rotate_left(rbtree *t, rb_node *x)
{
    rb_node *y;

    if (t == NULL || x == NULL || x->right == NULL) {
        return;
    }

    y = x->right;
    x->right = y->left;
    if (y->left != NULL) {
        y->left->parent = x;
    }

    y->parent = x->parent;
    if (x->parent == NULL) {
        t->root = y;
    } else if (x == x->parent->left) {
        x->parent->left = y;
    } else {
        x->parent->right = y;
    }

    y->left = x;
    x->parent = y;
}

static void rb_rotate_right(rbtree *t, rb_node *y)
{
    rb_node *x;

    if (t == NULL || y == NULL || y->left == NULL) {
        return;
    }

    x = y->left;
    y->left = x->right;
    if (x->right != NULL) {
        x->right->parent = y;
    }

    x->parent = y->parent;
    if (y->parent == NULL) {
        t->root = x;
    } else if (y == y->parent->right) {
        y->parent->right = x;
    } else {
        y->parent->left = x;
    }

    x->right = y;
    y->parent = x;
}

static void rb_insert_fixup(rbtree *t, rb_node *z)
{
    rb_node *uncle;

    while (z != t->root && z->parent != NULL &&
           z->parent->parent != NULL && z->parent->color == RB_RED) {
        if (z->parent == z->parent->parent->left) {
            uncle = z->parent->parent->right;
            if (RB_IS_RED(uncle)) {
                z->parent->color = RB_BLACK;
                uncle->color = RB_BLACK;
                z->parent->parent->color = RB_RED;
                z = z->parent->parent;
            } else {
                if (z == z->parent->right) {
                    z = z->parent;
                    rb_rotate_left(t, z);
                }
                z->parent->color = RB_BLACK;
                z->parent->parent->color = RB_RED;
                rb_rotate_right(t, z->parent->parent);
            }
        } else {
            uncle = z->parent->parent->left;
            if (RB_IS_RED(uncle)) {
                z->parent->color = RB_BLACK;
                uncle->color = RB_BLACK;
                z->parent->parent->color = RB_RED;
                z = z->parent->parent;
            } else {
                if (z == z->parent->left) {
                    z = z->parent;
                    rb_rotate_right(t, z);
                }
                z->parent->color = RB_BLACK;
                z->parent->parent->color = RB_RED;
                rb_rotate_left(t, z->parent->parent);
            }
        }
    }

    if (t->root != NULL) {
        t->root->color = RB_BLACK;
    }
}

static void rb_transplant(rbtree *t, rb_node *u, rb_node *v)
{
    if (u->parent == NULL) {
        t->root = v;
    } else if (u == u->parent->left) {
        u->parent->left = v;
    } else {
        u->parent->right = v;
    }

    if (v != NULL) {
        v->parent = u->parent;
    }
}

static rb_node *rb_subtree_min(rb_node *n)
{
    if (n == NULL) {
        return NULL;
    }
    while (n->left != NULL) {
        n = n->left;
    }
    return n;
}

static rb_node *rb_subtree_max(rb_node *n)
{
    if (n == NULL) {
        return NULL;
    }
    while (n->right != NULL) {
        n = n->right;
    }
    return n;
}

static void rb_delete_fixup(rbtree *t, rb_node *x, rb_node *x_parent)
{
    rb_node *w;

    while (x != t->root && RB_IS_BLACK(x)) {
        if (x_parent == NULL) {
            break;
        }
        if (x == x_parent->left) {
            w = x_parent->right;
            if (w == NULL) {
                x = x_parent;
                x_parent = x->parent;
                continue;
            }
            if (w->color == RB_RED) {
                w->color = RB_BLACK;
                x_parent->color = RB_RED;
                rb_rotate_left(t, x_parent);
                w = x_parent->right;
                if (w == NULL) {
                    x = x_parent;
                    x_parent = x->parent;
                    continue;
                }
            }
            if (RB_IS_BLACK(w->left) && RB_IS_BLACK(w->right)) {
                w->color = RB_RED;
                x = x_parent;
                x_parent = x->parent;
            } else {
                if (RB_IS_BLACK(w->right)) {
                    if (w->left != NULL) {
                        w->left->color = RB_BLACK;
                    }
                    w->color = RB_RED;
                    rb_rotate_right(t, w);
                    w = x_parent->right;
                }
                if (w != NULL) {
                    w->color = x_parent->color;
                    if (w->right != NULL) {
                        w->right->color = RB_BLACK;
                    }
                }
                x_parent->color = RB_BLACK;
                rb_rotate_left(t, x_parent);
                x = t->root;
                x_parent = NULL;
            }
        } else {
            w = x_parent->left;
            if (w == NULL) {
                x = x_parent;
                x_parent = x->parent;
                continue;
            }
            if (w->color == RB_RED) {
                w->color = RB_BLACK;
                x_parent->color = RB_RED;
                rb_rotate_right(t, x_parent);
                w = x_parent->left;
                if (w == NULL) {
                    x = x_parent;
                    x_parent = x->parent;
                    continue;
                }
            }
            if (RB_IS_BLACK(w->right) && RB_IS_BLACK(w->left)) {
                w->color = RB_RED;
                x = x_parent;
                x_parent = x->parent;
            } else {
                if (RB_IS_BLACK(w->left)) {
                    if (w->right != NULL) {
                        w->right->color = RB_BLACK;
                    }
                    w->color = RB_RED;
                    rb_rotate_left(t, w);
                    w = x_parent->left;
                }
                if (w != NULL) {
                    w->color = x_parent->color;
                    if (w->left != NULL) {
                        w->left->color = RB_BLACK;
                    }
                }
                x_parent->color = RB_BLACK;
                rb_rotate_right(t, x_parent);
                x = t->root;
                x_parent = NULL;
            }
        }
    }

    if (x != NULL) {
        x->color = RB_BLACK;
    }
}

static void rb_unlink_node(rbtree *t, rb_node *z)
{
    rb_node *y;
    rb_node *x;
    rb_node *x_parent;
    unsigned char y_original_color;

    y = z;
    y_original_color = y->color;

    if (z->left == NULL) {
        x = z->right;
        x_parent = z->parent;
        rb_transplant(t, z, z->right);
    } else if (z->right == NULL) {
        x = z->left;
        x_parent = z->parent;
        rb_transplant(t, z, z->left);
    } else {
        y = rb_subtree_min(z->right);
        y_original_color = y->color;
        x = y->right;
        if (y->parent == z) {
            x_parent = y;
        } else {
            x_parent = y->parent;
            rb_transplant(t, y, y->right);
            y->right = z->right;
            y->right->parent = y;
        }
        rb_transplant(t, z, y);
        y->left = z->left;
        y->left->parent = y;
        y->color = z->color;
    }

    z->parent = NULL;
    z->left = NULL;
    z->right = NULL;
    z->color = RB_RED;

    if (t->size > 0) {
        t->size--;
    }

    if (y_original_color == RB_BLACK) {
        rb_delete_fixup(t, x, x_parent);
    }
}

/****************************************************************************
 * tree creation, clearance, destruction
 ****************************************************************************/

/**
 * @brief Allocate and initialize an empty Red-Black tree.
 *
 * @param cmp Three-way comparator callback (must be non-NULL).
 * @return Pointer to the initialized @c rbtree, or NULL on error or OOM.
 */
rbtree *rb_init(rb_cmp cmp)
{
    rbtree *t;

    if (cmp == NULL) {
        return NULL;
    }

    t = (rbtree *)g_dg_alloc.calloc_fn(1, sizeof(rbtree));
    if (t != NULL) {
        t->root = NULL;
        t->size = 0;
        t->cmp = cmp;
    }

    return t;
}

/**
 * @brief Remove all nodes from the Red-Black tree and reset it to empty for reuse.
 *
 * @param t        Target Red-Black tree (NULL-safe).
 * @param fn       Optional custom node destructor callback, or NULL for standard @c free().
 * @param user_ctx Opaque caller context pointer forwarded to @p fn.
 */
void rb_clear(rbtree *t, rb_free fn, void *user_ctx)
{
    rb_node *curr;
    rb_node *parent;

    if (t == NULL) {
        return;
    }

    /* Iterative post-order traversal (O(1) extra stack space) */
    curr = t->root;
    while (curr != NULL) {
        if (curr->left != NULL) {
            curr = curr->left;
        } else if (curr->right != NULL) {
            curr = curr->right;
        } else {
            parent = curr->parent;
            if (parent != NULL) {
                if (parent->left == curr) {
                    parent->left = NULL;
                } else {
                    parent->right = NULL;
                }
            } else {
                t->root = NULL;
            }
            curr->parent = NULL;
            curr->left = NULL;
            curr->right = NULL;
            curr->color = RB_RED;
            if (t->size > 0) {
                t->size--;
            }
            if (fn != NULL) {
                fn(RB_USERSPACE(curr), user_ctx);
            } else {
                g_dg_alloc.free_fn(curr);
            }
            curr = parent;
        }
    }

    t->root = NULL;
    t->size = 0;
}

/**
 * @brief Destroy all nodes in the Red-Black tree and free the tree descriptor itself.
 *
 * @param t        Target Red-Black tree (NULL-safe).
 * @param fn       Optional custom node destructor callback forwarded to rb_clear().
 * @param user_ctx Opaque caller context pointer forwarded to rb_clear().
 */
void rb_kill(rbtree *t, rb_free fn, void *user_ctx)
{
    if (t != NULL) {
        rb_clear(t, fn, user_ctx);
        g_dg_alloc.free_fn(t);
    }
}

/****************************************************************************
 * node creation or destruction (single calloc per node + payload)
 ****************************************************************************/

/**
 * @brief Allocate a single zero-initialized node header plus @p size payload bytes.
 *
 * @param size Payload size in bytes.
 * @return User-space payload pointer, or NULL on overflow or OOM.
 */
void *rb_newnode(size_t size)
{
    rb_node *node;

    if (size > ((size_t)-1) - sizeof(rb_node)) {
        return NULL;
    }

    node = (rb_node *)g_dg_alloc.calloc_fn(1, sizeof(rb_node) + size);
    return RB_USERSPACE(node);
}

/**
 * @brief Free a node previously allocated with rb_newnode().
 *
 * @param ptr User-space payload pointer returned by rb_newnode() (NULL-safe).
 */
void rb_freenode(void *ptr)
{
    rb_node *node = RB_HEADER(ptr);
    if (node != NULL) {
        g_dg_alloc.free_fn(node);
    }
}

void rb_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    rb_freenode(ptr);
}

/****************************************************************************
 * insertion, search, deletion
 ****************************************************************************/

/**
 * @brief Insert an intrusive node payload into the Red-Black tree and rebalance.
 *
 * @param t    Target Red-Black tree.
 * @param data User-space payload pointer of a detached node.
 * @return @p data on success, or NULL on duplicate key or invalid arguments.
 */
void *rb_insert(rbtree *t, void *data)
{
    rb_node *z = RB_HEADER(data);
    rb_node *y;
    rb_node *x;
    int rc;

    if (t == NULL || t->cmp == NULL || z == NULL) {
        return NULL;
    }
    if (z->parent != NULL || z->left != NULL ||
        z->right != NULL || z->color != RB_RED || t->root == z) {
        return NULL;
    }

    y = NULL;
    x = t->root;
    rc = 0;

    while (x != NULL) {
        y = x;
        rc = t->cmp(data, RB_USERSPACE(x), t->user_ctx);
        if (rc < 0) {
            x = x->left;
        } else if (rc > 0) {
            x = x->right;
        } else {
            /* duplicate key rejected */
            return NULL;
        }
    }

    z->parent = y;
    z->left = NULL;
    z->right = NULL;
    z->color = RB_RED;

    if (y == NULL) {
        t->root = z;
    } else if (rc < 0) {
        y->left = z;
    } else {
        y->right = z;
    }

    t->size++;
    rb_insert_fixup(t, z);

    return data;
}

/**
 * @brief Search the Red-Black tree for a node matching @p key.
 *
 * @param t   Target Red-Black tree.
 * @param key Key pointer passed as the first argument to @c t->cmp.
 * @return Matching user-space payload pointer, or NULL if not found.
 */
void *rb_search(const rbtree *t, const void *key)
{
    rb_node *curr;
    int rc;

    if (t == NULL || t->cmp == NULL || key == NULL) {
        return NULL;
    }

    curr = t->root;
    while (curr != NULL) {
        rc = t->cmp(key, RB_USERSPACE(curr), t->user_ctx);
        if (rc < 0) {
            curr = curr->left;
        } else if (rc > 0) {
            curr = curr->right;
        } else {
            return RB_USERSPACE(curr);
        }
    }

    return NULL;
}

/**
 * @brief Find the node matching @p key, unlink and rebalance, and return its payload.
 *
 * @param t   Target Red-Black tree.
 * @param key Key pointer passed as the first argument to @c t->cmp.
 * @return Detached user-space payload pointer, or NULL if not found.
 */
void *rb_delete(rbtree *t, const void *key)
{
    void *found;

    found = rb_search(t, key);
    if (found == NULL) {
        return NULL;
    }

    rb_unlink_node(t, RB_HEADER(found));
    return found;
}

/**
 * @brief Unlink a known attached node @p data directly from @p t and rebalance.
 *
 * @param t    Target Red-Black tree.
 * @param data User-space payload pointer of the node to unlink.
 * @return @p data if unlinked, or NULL if @p data does not belong to @p t.
 */
void *rb_remove(rbtree *t, void *data)
{
    rb_node *z = RB_HEADER(data);
    rb_node *check;

    if (t == NULL || z == NULL || t->root == NULL) {
        return NULL;
    }

    check = z;
    while (check->parent != NULL) {
        check = check->parent;
    }
    if (check != t->root) {
        return NULL;
    }

    rb_unlink_node(t, z);
    return data;
}

/**
 * @brief Return the number of nodes currently stored in the Red-Black tree.
 *
 * @param t Target Red-Black tree.
 * @return Element count (0 if @p t is NULL).
 */
size_t rb_size(const rbtree *t)
{
    return (t != NULL) ? t->size : 0;
}

/****************************************************************************
 * sorted linked-list style walkers
 ****************************************************************************/

/**
 * @brief Return the smallest (leftmost) element in the Red-Black tree.
 *
 * @param t Target Red-Black tree.
 * @return User-space payload pointer of the minimum node, or NULL if empty.
 */
void *rb_getfirst(const rbtree *t)
{
    if (t == NULL || t->root == NULL) {
        return NULL;
    }
    return RB_USERSPACE(rb_subtree_min(t->root));
}

/**
 * @brief Return the largest (rightmost) element in the Red-Black tree.
 *
 * @param t Target Red-Black tree.
 * @return User-space payload pointer of the maximum node, or NULL if empty.
 */
void *rb_getlast(const rbtree *t)
{
    if (t == NULL || t->root == NULL) {
        return NULL;
    }
    return RB_USERSPACE(rb_subtree_max(t->root));
}

/**
 * @brief Return the in-order successor of @p prev in ascending sorted order.
 *
 * @param prev Current node's user-space payload pointer.
 * @return Next node's user-space payload pointer, or NULL at the end.
 */
void *rb_getnext(void *prev)
{
    rb_node *n = RB_HEADER(prev);
    rb_node *p;

    if (n == NULL) {
        return NULL;
    }

    if (n->right != NULL) {
        return RB_USERSPACE(rb_subtree_min(n->right));
    }

    p = n->parent;
    while (p != NULL && n == p->right) {
        n = p;
        p = p->parent;
    }

    return RB_USERSPACE(p);
}

/**
 * @brief Return the in-order predecessor of @p curr in descending sorted order.
 *
 * @param curr Current node's user-space payload pointer.
 * @return Previous node's user-space payload pointer, or NULL at the start.
 */
void *rb_getprev(void *curr)
{
    rb_node *n = RB_HEADER(curr);
    rb_node *p;

    if (n == NULL) {
        return NULL;
    }

    if (n->left != NULL) {
        return RB_USERSPACE(rb_subtree_max(n->left));
    }

    p = n->parent;
    while (p != NULL && n == p->left) {
        n = p;
        p = p->parent;
    }

    return RB_USERSPACE(p);
}

/****************************************************************************
 * stack-based callback traversal and directory-style tree dump
 ****************************************************************************/
static int rb_stack_grow(rb_node ***stack, rb_node **inline_buf, size_t *cap)
{
    size_t new_cap;
    rb_node **grown;
    size_t i;

    if (*cap > (((size_t)-1) / sizeof(rb_node *)) >> 1) {
        return -1;
    }

    new_cap = (*cap) << 1;
    if (*stack == inline_buf) {
        grown = (rb_node **)g_dg_alloc.malloc_fn(new_cap * sizeof(rb_node *));
        if (grown == NULL) {
            return -1;
        }
        for (i = 0; i < *cap; i++) {
            grown[i] = inline_buf[i];
        }
    } else {
        grown = (rb_node **)g_dg_alloc.realloc_fn(*stack, new_cap * sizeof(rb_node *));
        if (grown == NULL) {
            return -1;
        }
    }

    *stack = grown;
    *cap = new_cap;
    return 0;
}

/**
 * @brief Traverse the Red-Black tree iteratively using an inline stack and invoke @p visit.
 *
 * @param t        Target Red-Black tree.
 * @param order    Traversal order (@c RB_TRAVERSE_ASC, @c RB_TRAVERSE_DESC,
 *                 @c RB_TRAVERSE_PRE, or @c RB_TRAVERSE_POST).
 * @param visit    Callback invoked on each visited payload.
 * @param user_ctx Opaque context pointer forwarded to @p visit.
 * @return 0 on completion, -1 on invalid arguments/OOM, or non-zero callback result.
 */
int rb_traverse(const rbtree *t, int order, rb_visit_fn visit, void *user_ctx)
{
    rb_node *stack_inline[RB_MAX_STACK];
    rb_node **stack;
    size_t cap;
    size_t sp;
    rb_node *curr;
    rb_node *peek;
    rb_node *last_visited;
    int rc;

    if (t == NULL || visit == NULL) {
        return -1;
    }
    if (order < RB_TRAVERSE_ASC || order > RB_TRAVERSE_POST) {
        return -1;
    }
    if (t->root == NULL) {
        return 0;
    }

    stack = stack_inline;
    cap = RB_MAX_STACK;
    sp = 0;
    rc = 0;

    switch (order) {
        case RB_TRAVERSE_ASC:
            curr = t->root;
            while (curr != NULL || sp > 0) {
                while (curr != NULL) {
                    if (sp >= cap && rb_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[sp++] = curr;
                    curr = curr->left;
                }
                curr = stack[--sp];
                rc = visit(RB_USERSPACE(curr), user_ctx);
                if (rc != 0) {
                    goto cleanup;
                }
                curr = curr->right;
            }
            break;

        case RB_TRAVERSE_DESC:
            curr = t->root;
            while (curr != NULL || sp > 0) {
                while (curr != NULL) {
                    if (sp >= cap && rb_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[sp++] = curr;
                    curr = curr->right;
                }
                curr = stack[--sp];
                rc = visit(RB_USERSPACE(curr), user_ctx);
                if (rc != 0) {
                    goto cleanup;
                }
                curr = curr->left;
            }
            break;

        case RB_TRAVERSE_PRE:
            stack[sp++] = t->root;
            while (sp > 0) {
                curr = stack[--sp];
                rc = visit(RB_USERSPACE(curr), user_ctx);
                if (rc != 0) {
                    goto cleanup;
                }
                if (curr->right != NULL) {
                    if (sp >= cap && rb_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[sp++] = curr->right;
                }
                if (curr->left != NULL) {
                    if (sp >= cap && rb_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[sp++] = curr->left;
                }
            }
            break;

        case RB_TRAVERSE_POST:
            curr = t->root;
            last_visited = NULL;
            while (curr != NULL || sp > 0) {
                if (curr != NULL) {
                    if (sp >= cap && rb_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[sp++] = curr;
                    curr = curr->left;
                } else {
                    peek = stack[sp - 1];
                    if (peek->right != NULL && last_visited != peek->right) {
                        curr = peek->right;
                    } else {
                        rc = visit(RB_USERSPACE(peek), user_ctx);
                        if (rc != 0) {
                            goto cleanup;
                        }
                        last_visited = stack[--sp];
                    }
                }
            }
            break;
    }

cleanup:
    if (stack != stack_inline) {
        g_dg_alloc.free_fn(stack);
    }
    return rc;
}

static void rb_dump_node(const rb_node *node, FILE *fp, rb_print_fn print_fn,
                         void *user_ctx, unsigned char *branches, size_t depth,
                         int is_last, char side)
{
    size_t i;

    if (node == NULL) {
        return;
    }

    for (i = 0; i < depth; i++) {
        if (branches[i]) {
            fprintf(fp, "|   ");
        } else {
            fprintf(fp, "    ");
        }
    }

    if (depth > 0) {
        fprintf(fp, "+-- %c: ", side);
    } else {
        fprintf(fp, "ROOT ");
    }

    fprintf(fp, "[%c] ", (node->color == RB_RED) ? 'R' : 'B');

    if (print_fn != NULL) {
        print_fn(fp, RB_USERSPACE(node), user_ctx);
    } else {
        fprintf(fp, "%p", RB_USERSPACE(node));
    }
    fprintf(fp, "\n");

    if (depth + 1 >= RB_MAX_STACK) {
        if (node->left != NULL || node->right != NULL) {
            for (i = 0; i < depth; i++) {
                fprintf(fp, branches[i] ? "|   " : "    ");
            }
            fprintf(fp, "%s... (max depth reached)\n",
                    (depth > 0 && !is_last) ? "|   " : "    ");
        }
        return;
    }

    if (depth > 0) {
        branches[depth] = (unsigned char)(!is_last);
    }

    if (node->right != NULL && node->left != NULL) {
        rb_dump_node(node->right, fp, print_fn, user_ctx, branches, depth + 1, 0, 'R');
        rb_dump_node(node->left,  fp, print_fn, user_ctx, branches, depth + 1, 1, 'L');
    } else if (node->right != NULL) {
        rb_dump_node(node->right, fp, print_fn, user_ctx, branches, depth + 1, 1, 'R');
    } else if (node->left != NULL) {
        rb_dump_node(node->left,  fp, print_fn, user_ctx, branches, depth + 1, 1, 'L');
    }
}

/**
 * @brief Render an ASCII directory-style diagram of the Red-Black tree to @p fp.
 *
 * @param t        Target Red-Black tree.
 * @param fp       Destination @c FILE* output stream.
 * @param print_fn Optional payload formatting callback, or NULL to print addresses.
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn.
 */
void rb_dump(const rbtree *t, FILE *fp, rb_print_fn print_fn, void *user_ctx)
{
    unsigned char branches[RB_MAX_STACK];
    size_t i;

    if (t == NULL || fp == NULL) {
        return;
    }

    if (t->root == NULL) {
        fprintf(fp, "(empty tree)\n");
        return;
    }

    for (i = 0; i < RB_MAX_STACK; i++) {
        branches[i] = 0;
    }

    rb_dump_node(t->root, fp, print_fn, user_ctx, branches, 0, 1, ' ');
}

/**
 * @brief Open a file in binary write mode and dump the Red-Black tree structure to it.
 *
 * @param t         Target Red-Black tree.
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param print_fn  Optional payload formatting callback, or NULL to print addresses.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_fn.
 * @return 0 on success, or -1 on invalid arguments or I/O failure.
 */
int rb_dumptofile(const rbtree *t, const char *filename,
                  const wchar_t *wfilename, rb_print_fn print_fn,
                  void *user_ctx)
{
    FILE *fp;
    int rc;

    if (t == NULL || (filename == NULL && wfilename == NULL)) {
        return -1;
    }

    fp = NULL;
    if (filename != NULL) {
        fp = fopen(filename, "wb");
    }
#if defined(_WIN32)
    else if (wfilename != NULL) {
        fp = _wfopen(wfilename, L"wb");
    }
#else
    (void)wfilename;
#endif

    if (fp == NULL) {
        return -1;
    }

    rb_dump(t, fp, print_fn, user_ctx);
    rc = ferror(fp) ? -1 : 0;

    if (fclose(fp) != 0) {
        rc = -1;
    }

    return rc;
}