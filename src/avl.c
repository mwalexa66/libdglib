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
 * AVL self-balancing binary search tree implementation (stateless)
 *****************************************************************************/
#include "libdglib.h"
#include "avl.h"

#define AVL_STACK_INIT_CAP  128
#define AVL_MAX_DUMP_DEPTH  128 /* depth of 128 covers billions of AVL nodes */

/*****************************************************************************
 * internal height, rotation, rebalancing, and traversal helpers
 *****************************************************************************/
static int avl_node_height(const avl_node *n)
{
    return (n != NULL) ? n->height : 0;
}

static void avl_update_height(avl_node *n)
{
    int lh;
    int rh;

    if (n != NULL) {
        lh = avl_node_height(n->left);
        rh = avl_node_height(n->right);
        n->height = 1 + ((lh > rh) ? lh : rh);
    }
}

static int avl_balance_factor(const avl_node *n)
{
    if (n == NULL) {
        return 0;
    }
    return avl_node_height(n->left) - avl_node_height(n->right);
}

static void avl_rotate_left(avltree *t, avl_node *x)
{
    avl_node *y;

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

    avl_update_height(x);
    avl_update_height(y);
}

static void avl_rotate_right(avltree *t, avl_node *y)
{
    avl_node *x;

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
    } else if (y == y->parent->left) {
        y->parent->left = x;
    } else {
        y->parent->right = x;
    }

    x->right = y;
    y->parent = x;

    avl_update_height(y);
    avl_update_height(x);
}

static void avl_rebalance_up(avltree *t, avl_node *node)
{
    avl_node *curr;
    avl_node *next_up;
    int bf;

    curr = node;
    while (curr != NULL) {
        next_up = curr->parent;
        avl_update_height(curr);
        bf = avl_balance_factor(curr);

        if (bf > 1) {
            if (avl_balance_factor(curr->left) < 0) {
                avl_rotate_left(t, curr->left);
            }
            avl_rotate_right(t, curr);
        } else if (bf < -1) {
            if (avl_balance_factor(curr->right) > 0) {
                avl_rotate_right(t, curr->right);
            }
            avl_rotate_left(t, curr);
        }

        curr = next_up;
    }
}

static avl_node *avl_leftmost(avl_node *n)
{
    if (n == NULL) {
        return NULL;
    }
    while (n->left != NULL) {
        n = n->left;
    }
    return n;
}

static avl_node *avl_rightmost(avl_node *n)
{
    if (n == NULL) {
        return NULL;
    }
    while (n->right != NULL) {
        n = n->right;
    }
    return n;
}

static int avl_belongs_to_tree(const avltree *t, const avl_node *n)
{
    const avl_node *curr;

    if (t == NULL || n == NULL || t->root == NULL || n->height == 0) {
        return 0;
    }

    curr = n;
    while (curr->parent != NULL) {
        curr = curr->parent;
    }

    return (curr == t->root) ? 1 : 0;
}

/*
 * physically unlinks node `z` by relinking its in-order successor into `z`'s
 * slot so external payload pointers remain valid and `z` is returned intact
 */
static void avl_unlink_node(avltree *t, avl_node *z)
{
    avl_node *rebalance_start;
    avl_node *child;
    avl_node *y;

    if (z->left == NULL || z->right == NULL) {
        child = (z->left != NULL) ? z->left : z->right;
        rebalance_start = z->parent;

        if (child != NULL) {
            child->parent = z->parent;
        }
        if (z->parent == NULL) {
            t->root = child;
        } else if (z == z->parent->left) {
            z->parent->left = child;
        } else {
            z->parent->right = child;
        }
    } else {
        y = avl_leftmost(z->right);
        if (y->parent == z) {
            rebalance_start = y;
            y->parent = z->parent;
            if (z->parent == NULL) {
                t->root = y;
            } else if (z == z->parent->left) {
                z->parent->left = y;
            } else {
                z->parent->right = y;
            }

            y->left = z->left;
            if (y->left != NULL) {
                y->left->parent = y;
            }
        } else {
            rebalance_start = y->parent;
            y->parent->left = y->right;
            if (y->right != NULL) {
                y->right->parent = y->parent;
            }

            y->right = z->right;
            y->right->parent = y;

            y->parent = z->parent;
            if (z->parent == NULL) {
                t->root = y;
            } else if (z == z->parent->left) {
                z->parent->left = y;
            } else {
                z->parent->right = y;
            }

            y->left = z->left;
            y->left->parent = y;
        }
    }

    z->left = NULL;
    z->right = NULL;
    z->parent = NULL;
    z->height = 0;

    if (t->size > 0) {
        t->size--;
    }

    avl_rebalance_up(t, rebalance_start);
}

/****************************************************************************
 * tree creation, clearance, destruction
 ****************************************************************************/

/**
 * @brief Allocate and initialize an empty AVL tree.
 *
 * @param cmp Three-way comparator callback (must be non-NULL).
 * @return Pointer to the initialized @c avltree, or NULL on error or OOM.
 */
avltree *avl_init(avl_cmp cmp)
{
    avltree *t;

    if (cmp == NULL) {
        return NULL;
    }

    t = (avltree *)g_dg_alloc.calloc_fn(1, sizeof(avltree));
    if (t != NULL) {
        t->root = NULL;
        t->size = 0;
        t->cmp = cmp;
    }

    return t;
}

/**
 * @brief Remove all nodes from the AVL tree and reset it to empty for reuse.
 *
 * @param t        Target AVL tree (NULL-safe).
 * @param fn       Optional node destructor callback, or NULL to unlink without freeing.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn.
 */
void avl_clear(avltree *t, avl_free fn, void *user_ctx)
{
    avl_node *curr;
    avl_node *parent;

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
            curr->height = 0;
            if (t->size > 0) {
                t->size--;
            }
            if (fn != NULL) {
                fn(AVL_USERSPACE(curr), user_ctx);
            }
            curr = parent;
        }
    }

    t->root = NULL;
    t->size = 0;
}

/**
 * @brief Destroy all nodes in the AVL tree and free the tree descriptor itself.
 *
 * @param t        Target AVL tree (NULL-safe).
 * @param fn       Optional node destructor callback forwarded to avl_clear().
 * @param user_ctx Opaque caller context pointer forwarded to avl_clear().
 */
void avl_kill(avltree *t, avl_free fn, void *user_ctx)
{
    if (t != NULL) {
        avl_clear(t, fn, user_ctx);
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
void *avl_newnode(size_t size)
{
    avl_node *node;

    if (size > ((size_t)-1) - sizeof(avl_node)) {
        return NULL;
    }

    node = (avl_node *)g_dg_alloc.calloc_fn(1, sizeof(avl_node) + size);
    return AVL_USERSPACE(node);
}

/**
 * @brief Free a node previously allocated with avl_newnode().
 *
 * @param ptr User-space payload pointer returned by avl_newnode() (NULL-safe).
 */
void avl_freenode(void *ptr)
{
    if (ptr != NULL) {
        g_dg_alloc.free_fn(AVL_HEADER(ptr));
    }
}

void avl_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    avl_freenode(ptr);
}

/****************************************************************************
 * insertion, search, deletion
 ****************************************************************************/

/**
 * @brief Insert an intrusive node payload into the AVL tree and rebalance.
 *
 * @param t    Target AVL tree.
 * @param data User-space payload pointer of a detached node.
 * @return @p data on success, or NULL on duplicate key or invalid arguments.
 */
void *avl_insert(avltree *t, void *data)
{
    avl_node *node;
    avl_node *curr;
    avl_node *parent;
    int c;

    node = AVL_HEADER(data);
    if (t == NULL || t->cmp == NULL || node == NULL) {
        return NULL;
    }
    if (node->parent != NULL || node->left != NULL ||
        node->right != NULL || node->height != 0 || t->root == node) {
        return NULL;
    }

    parent = NULL;
    curr = t->root;
    c = 0;

    while (curr != NULL) {
        parent = curr;
        c = t->cmp(data, AVL_USERSPACE(curr), t->user_ctx);
        if (c == 0) {
            return NULL; /* duplicate key */
        }
        curr = (c < 0) ? curr->left : curr->right;
    }

    node->left = NULL;
    node->right = NULL;
    node->parent = parent;
    node->height = 1;

    if (parent == NULL) {
        t->root = node;
    } else if (c < 0) {
        parent->left = node;
    } else {
        parent->right = node;
    }

    t->size++;
    avl_rebalance_up(t, parent);
    return data;
}

/**
 * @brief Search the AVL tree for a node matching @p key.
 *
 * @param t   Target AVL tree.
 * @param key Key pointer passed as the first argument to @c t->cmp.
 * @return Matching user-space payload pointer, or NULL if not found.
 */
void *avl_search(const avltree *t, const void *key)
{
    avl_node *curr;
    int c;

    if (t == NULL || t->cmp == NULL || key == NULL) {
        return NULL;
    }

    curr = t->root;
    while (curr != NULL) {
        c = t->cmp(key, AVL_USERSPACE(curr), t->user_ctx);
        if (c == 0) {
            return AVL_USERSPACE(curr);
        }
        curr = (c < 0) ? curr->left : curr->right;
    }

    return NULL;
}

/**
 * @brief Find the node matching @p key, unlink and rebalance, and return its payload.
 *
 * @param t   Target AVL tree.
 * @param key Key pointer passed as the first argument to @c t->cmp.
 * @return Detached user-space payload pointer, or NULL if not found.
 */
void *avl_delete(avltree *t, const void *key)
{
    avl_node *curr;
    int c;

    if (t == NULL || t->cmp == NULL || key == NULL) {
        return NULL;
    }

    curr = t->root;
    while (curr != NULL) {
        c = t->cmp(key, AVL_USERSPACE(curr), t->user_ctx);
        if (c == 0) {
            avl_unlink_node(t, curr);
            return AVL_USERSPACE(curr);
        }
        curr = (c < 0) ? curr->left : curr->right;
    }

    return NULL;
}

/**
 * @brief Unlink a known attached node @p data directly from @p t and rebalance.
 *
 * @param t    Target AVL tree.
 * @param data User-space payload pointer of the node to unlink.
 * @return @p data if unlinked, or NULL if @p data does not belong to @p t.
 */
void *avl_remove(avltree *t, void *data)
{
    avl_node *node;

    node = AVL_HEADER(data);
    if (!avl_belongs_to_tree(t, node)) {
        return NULL;
    }

    avl_unlink_node(t, node);
    return data;
}

/**
 * @brief Return the number of nodes currently stored in the AVL tree.
 *
 * @param t Target AVL tree.
 * @return Element count (0 if @p t is NULL).
 */
size_t avl_size(const avltree *t)
{
    return (t != NULL) ? t->size : 0;
}

/****************************************************************************
 * sorted linked-list style walkers
 ****************************************************************************/

/**
 * @brief Return the smallest (leftmost) element in the AVL tree.
 *
 * @param t Target AVL tree.
 * @return User-space payload pointer of the minimum node, or NULL if empty.
 */
void *avl_getfirst(const avltree *t)
{
    if (t == NULL || t->root == NULL) {
        return NULL;
    }
    return AVL_USERSPACE(avl_leftmost(t->root));
}

/**
 * @brief Return the largest (rightmost) element in the AVL tree.
 *
 * @param t Target AVL tree.
 * @return User-space payload pointer of the maximum node, or NULL if empty.
 */
void *avl_getlast(const avltree *t)
{
    if (t == NULL || t->root == NULL) {
        return NULL;
    }
    return AVL_USERSPACE(avl_rightmost(t->root));
}

/**
 * @brief Return the in-order successor of @p prev in ascending sorted order.
 *
 * @param prev Current node's user-space payload pointer.
 * @return Next node's user-space payload pointer, or NULL at the end.
 */
void *avl_getnext(void *prev)
{
    avl_node *curr;
    avl_node *p;

    curr = AVL_HEADER(prev);
    if (curr == NULL) {
        return NULL;
    }

    if (curr->right != NULL) {
        return AVL_USERSPACE(avl_leftmost(curr->right));
    }

    p = curr->parent;
    while (p != NULL && curr == p->right) {
        curr = p;
        p = p->parent;
    }

    return AVL_USERSPACE(p);
}

/**
 * @brief Return the in-order predecessor of @p curr in descending sorted order.
 *
 * @param curr Current node's user-space payload pointer.
 * @return Previous node's user-space payload pointer, or NULL at the start.
 */
void *avl_getprev(void *curr)
{
    avl_node *node;
    avl_node *p;

    node = AVL_HEADER(curr);
    if (node == NULL) {
        return NULL;
    }

    if (node->left != NULL) {
        return AVL_USERSPACE(avl_rightmost(node->left));
    }

    p = node->parent;
    while (p != NULL && node == p->left) {
        node = p;
        p = p->parent;
    }

    return AVL_USERSPACE(p);
}

/****************************************************************************
 * stack-based callback traversal and directory-style tree dump
 ****************************************************************************/
static int avl_stack_grow(avl_node ***stack, avl_node **inline_buf, size_t *cap)
{
    size_t new_cap;
    avl_node **grown;
    size_t i;

    if (*cap > (((size_t)-1) / sizeof(avl_node *)) >> 1) {
        return -1;
    }

    new_cap = (*cap) << 1;
    if (*stack == inline_buf) {
        grown = (avl_node **)g_dg_alloc.malloc_fn(new_cap * sizeof(avl_node *));
        if (grown == NULL) {
            return -1;
        }
        for (i = 0; i < *cap; i++) {
            grown[i] = inline_buf[i];
        }
    } else {
        grown = (avl_node **)g_dg_alloc.realloc_fn(*stack, new_cap * sizeof(avl_node *));
        if (grown == NULL) {
            return -1;
        }
    }

    *stack = grown;
    *cap = new_cap;
    return 0;
}

/**
 * @brief Traverse the AVL tree iteratively using an inline stack and invoke @p visit.
 *
 * @param t        Target AVL tree.
 * @param order    Traversal order (@c AVL_TRAVERSE_ASC, @c AVL_TRAVERSE_DESC,
 *                 @c AVL_TRAVERSE_PRE, or @c AVL_TRAVERSE_POST).
 * @param visit    Callback invoked on each visited payload.
 * @param user_ctx Opaque context pointer forwarded to @p visit.
 * @return 0 on completion, -1 on invalid arguments/OOM, or non-zero callback result.
 */
int avl_traverse(const avltree *t, int order, avl_visit_fn visit, void *user_ctx)
{
    avl_node *stack_inline[AVL_STACK_INIT_CAP];
    avl_node **stack;
    size_t cap;
    size_t top;
    avl_node *curr;
    avl_node *peek;
    avl_node *last_visited;
    int rc;

    if (t == NULL || visit == NULL) {
        return -1;
    }
    if (order < AVL_TRAVERSE_ASC || order > AVL_TRAVERSE_POST) {
        return -1;
    }
    if (t->root == NULL) {
        return 0;
    }

    stack = stack_inline;
    cap = AVL_STACK_INIT_CAP;
    top = 0;
    rc = 0;

    switch (order) {
        case AVL_TRAVERSE_ASC:
            curr = t->root;
            while (curr != NULL || top > 0) {
                while (curr != NULL) {
                    if (top >= cap && avl_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[top++] = curr;
                    curr = curr->left;
                }
                curr = stack[--top];
                rc = visit(AVL_USERSPACE(curr), user_ctx);
                if (rc != 0) {
                    goto cleanup;
                }
                curr = curr->right;
            }
            break;

        case AVL_TRAVERSE_DESC:
            curr = t->root;
            while (curr != NULL || top > 0) {
                while (curr != NULL) {
                    if (top >= cap && avl_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[top++] = curr;
                    curr = curr->right;
                }
                curr = stack[--top];
                rc = visit(AVL_USERSPACE(curr), user_ctx);
                if (rc != 0) {
                    goto cleanup;
                }
                curr = curr->left;
            }
            break;

        case AVL_TRAVERSE_PRE:
            stack[top++] = t->root;
            while (top > 0) {
                curr = stack[--top];
                rc = visit(AVL_USERSPACE(curr), user_ctx);
                if (rc != 0) {
                    goto cleanup;
                }
                if (curr->right != NULL) {
                    if (top >= cap && avl_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[top++] = curr->right;
                }
                if (curr->left != NULL) {
                    if (top >= cap && avl_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[top++] = curr->left;
                }
            }
            break;

        case AVL_TRAVERSE_POST:
            curr = t->root;
            last_visited = NULL;
            while (curr != NULL || top > 0) {
                if (curr != NULL) {
                    if (top >= cap && avl_stack_grow(&stack, stack_inline, &cap) != 0) {
                        rc = -1;
                        goto cleanup;
                    }
                    stack[top++] = curr;
                    curr = curr->left;
                } else {
                    peek = stack[top - 1];
                    if (peek->right != NULL && last_visited != peek->right) {
                        curr = peek->right;
                    } else {
                        rc = visit(AVL_USERSPACE(peek), user_ctx);
                        if (rc != 0) {
                            goto cleanup;
                        }
                        last_visited = stack[--top];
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

static void avl_dump_rec(const avl_node *node, FILE *fp, avl_print_fn print_fn,
                         void *user_ctx, unsigned char *branches, size_t depth,
                         int is_left, int is_last)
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
        fprintf(fp, is_left ? "+-- [L] " : "+-- [R] ");
    } else {
        fprintf(fp, "ROOT ");
    }

    if (print_fn != NULL) {
        print_fn(fp, AVL_USERSPACE(node), user_ctx);
    } else {
        fprintf(fp, "%p", AVL_USERSPACE(node));
    }

    fprintf(fp, " (h=%d, bf=%d)\n", node->height, avl_balance_factor(node));

    if (depth + 1 >= AVL_MAX_DUMP_DEPTH) {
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

    if (node->left != NULL) {
        avl_dump_rec(node->left, fp, print_fn, user_ctx,
                     branches, depth + 1, 1, (node->right == NULL) ? 1 : 0);
    }
    if (node->right != NULL) {
        avl_dump_rec(node->right, fp, print_fn, user_ctx,
                     branches, depth + 1, 0, 1);
    }
}

/**
 * @brief Render an ASCII directory-style diagram of the AVL tree to @p fp.
 *
 * @param t        Target AVL tree.
 * @param fp       Destination @c FILE* output stream.
 * @param print_fn Optional payload formatting callback, or NULL to print addresses.
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn.
 */
void avl_dump(const avltree *t, FILE *fp, avl_print_fn print_fn, void *user_ctx)
{
    unsigned char branches[AVL_MAX_DUMP_DEPTH];
    size_t i;

    if (t == NULL || fp == NULL) {
        return;
    }

    if (t->root == NULL) {
        fprintf(fp, "(empty tree)\n");
        return;
    }

    for (i = 0; i < AVL_MAX_DUMP_DEPTH; i++) {
        branches[i] = 0;
    }

    avl_dump_rec(t->root, fp, print_fn, user_ctx, branches, 0, 0, 1);
}

/**
 * @brief Open a file in binary write mode and dump the AVL tree structure to it.
 *
 * @param t         Target AVL tree.
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param print_fn  Optional payload formatting callback, or NULL to print addresses.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_fn.
 * @return 0 on success, or -1 on invalid arguments or I/O failure.
 */
int avl_dumptofile(const avltree *t, const char *filename,
                   const wchar_t *wfilename, avl_print_fn print_fn,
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

    avl_dump(t, fp, print_fn, user_ctx);
    rc = ferror(fp) ? -1 : 0;

    if (fclose(fp) != 0) {
        rc = -1;
    }

    return rc;
}