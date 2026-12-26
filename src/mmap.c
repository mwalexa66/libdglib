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
 * generic AVL-backed multimap implementation (stateless)
 ******************************************************************************/

#include "libdglib.h"
#include "mmap.h"
#include <stdlib.h>
#include <string.h>

#define MMAP_MAX_DUMP_DEPTH 128

/****************************************************************************
 * internal AVL height, rotation, rebalancing, and list helpers
 ****************************************************************************/
static int mmap_node_height(const mmap_key_node *n)
{
    return (n != NULL) ? n->height : 0;
}

static void mmap_update_height(mmap_key_node *n)
{
    int lh;
    int rh;

    if (n != NULL) {
        lh = mmap_node_height(n->left);
        rh = mmap_node_height(n->right);
        n->height = 1 + ((lh > rh) ? lh : rh);
    }
}

static int mmap_balance_factor(const mmap_key_node *n)
{
    if (n == NULL) {
        return 0;
    }
    return mmap_node_height(n->left) - mmap_node_height(n->right);
}

static void mmap_rotate_left(multimap *mm, mmap_key_node *x)
{
    mmap_key_node *y;

    if (mm == NULL || x == NULL || x->right == NULL) {
        return;
    }

    y = x->right;
    x->right = y->left;
    if (y->left != NULL) {
        y->left->parent = x;
    }

    y->parent = x->parent;
    if (x->parent == NULL) {
        mm->root = y;
    } else if (x == x->parent->left) {
        x->parent->left = y;
    } else {
        x->parent->right = y;
    }

    y->left = x;
    x->parent = y;

    mmap_update_height(x);
    mmap_update_height(y);
}

static void mmap_rotate_right(multimap *mm, mmap_key_node *y)
{
    mmap_key_node *x;

    if (mm == NULL || y == NULL || y->left == NULL) {
        return;
    }

    x = y->left;
    y->left = x->right;
    if (x->right != NULL) {
        x->right->parent = y;
    }

    x->parent = y->parent;
    if (y->parent == NULL) {
        mm->root = x;
    } else if (y == y->parent->left) {
        y->parent->left = x;
    } else {
        y->parent->right = x;
    }

    x->right = y;
    y->parent = x;

    mmap_update_height(y);
    mmap_update_height(x);
}

static void mmap_rebalance_up(multimap *mm, mmap_key_node *node)
{
    mmap_key_node *curr;
    mmap_key_node *next_up;
    int bf;

    curr = node;
    while (curr != NULL) {
        next_up = curr->parent;
        mmap_update_height(curr);
        bf = mmap_balance_factor(curr);

        if (bf > 1) {
            if (mmap_balance_factor(curr->left) < 0) {
                mmap_rotate_left(mm, curr->left);
            }
            mmap_rotate_right(mm, curr);
        } else if (bf < -1) {
            if (mmap_balance_factor(curr->right) > 0) {
                mmap_rotate_right(mm, curr->right);
            }
            mmap_rotate_left(mm, curr);
        }

        curr = next_up;
    }
}

static mmap_key_node *mmap_leftmost(mmap_key_node *n)
{
    if (n == NULL) {
        return NULL;
    }
    while (n->left != NULL) {
        n = n->left;
    }
    return n;
}

static mmap_key_node *mmap_rightmost(mmap_key_node *n)
{
    if (n == NULL) {
        return NULL;
    }
    while (n->right != NULL) {
        n = n->right;
    }
    return n;
}

static int mmap_key_belongs_to(const multimap *mm, const mmap_key_node *k)
{
    const mmap_key_node *curr;

    if (mm == NULL || k == NULL || mm->root == NULL || k->height == 0) {
        return 0;
    }

    curr = k;
    while (curr->parent != NULL) {
        curr = curr->parent;
    }

    return (curr == mm->root) ? 1 : 0;
}

static void mmap_release_key_user_ctx(const multimap *mm, void *key_user, void *ctx)
{
    if (key_user == NULL) {
        return;
    }
    if (mm != NULL && mm->freekey != NULL) {
        mm->freekey(key_user, ctx);
    } else {
        mmap_freekey(key_user);
    }
}

static void mmap_release_key_user(const multimap *mm, void *key_user)
{
    mmap_release_key_user_ctx(mm, key_user, (mm != NULL) ? mm->user_ctx : NULL);
}

static void mmap_release_val_user_ctx(const multimap *mm, void *val_user, void *ctx)
{
    if (val_user == NULL) {
        return;
    }
    if (mm != NULL && mm->freeval != NULL) {
        mm->freeval(val_user, ctx);
    } else {
        mmap_freeval(val_user);
    }
}

static void mmap_release_val_user(const multimap *mm, void *val_user)
{
    mmap_release_val_user_ctx(mm, val_user, (mm != NULL) ? mm->user_ctx : NULL);
}

static void mmap_free_val_list_ctx(multimap *mm, mmap_key_node *knode, void *ctx)
{
    mmap_val_node *curr;
    mmap_val_node *next;

    curr = knode->head;
    knode->head = NULL;
    knode->tail = NULL;

    while (curr != NULL) {
        next = curr->next;
        curr->owner = NULL;
        curr->prev = NULL;
        curr->next = NULL;
        if (knode->val_count > 0) {
            knode->val_count--;
        }
        if (mm != NULL && mm->val_count > 0) {
            mm->val_count--;
        }
        mmap_release_val_user_ctx(mm, MMAP_VAL_USERSPACE(curr), ctx);
        curr = next;
    }

    knode->val_count = 0;
}

static void mmap_free_val_list(multimap *mm, mmap_key_node *knode)
{
    mmap_free_val_list_ctx(mm, knode, (mm != NULL) ? mm->user_ctx : NULL);
}

static void mmap_link_val_tail(mmap_key_node *knode, mmap_val_node *vnode)
{
    vnode->owner = knode;
    vnode->next = NULL;
    vnode->prev = knode->tail;

    if (knode->tail != NULL) {
        knode->tail->next = vnode;
    } else {
        knode->head = vnode;
    }
    knode->tail = vnode;
    knode->val_count++;
}

static void mmap_link_val_head(mmap_key_node *knode, mmap_val_node *vnode)
{
    vnode->owner = knode;
    vnode->prev = NULL;
    vnode->next = knode->head;

    if (knode->head != NULL) {
        knode->head->prev = vnode;
    } else {
        knode->tail = vnode;
    }
    knode->head = vnode;
    knode->val_count++;
}

/*
 * unlink and remove an empty AVL key node by relinking its successor node
 * into its tree position (preserves all external key and val->owner pointers)
 */
static void mmap_avl_remove_key_node(multimap *mm, mmap_key_node *z)
{
    mmap_key_node *rebalance_start;
    mmap_key_node *child;
    mmap_key_node *y;

    if (z->left == NULL || z->right == NULL) {
        child = (z->left != NULL) ? z->left : z->right;
        rebalance_start = z->parent;

        if (child != NULL) {
            child->parent = z->parent;
        }
        if (z->parent == NULL) {
            mm->root = child;
        } else if (z == z->parent->left) {
            z->parent->left = child;
        } else {
            z->parent->right = child;
        }
    } else {
        y = mmap_leftmost(z->right);
        if (y->parent == z) {
            rebalance_start = y;
            y->parent = z->parent;
            if (z->parent == NULL) {
                mm->root = y;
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
                mm->root = y;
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
    z->head = NULL;
    z->tail = NULL;
    z->val_count = 0;
    z->height = 0;

    if (mm->key_count > 0) {
        mm->key_count--;
    }

    mmap_rebalance_up(mm, rebalance_start);
}

static mmap_key_node *mmap_find_key_node(const multimap *mm, const void *key)
{
    mmap_key_node *curr;
    int c;

    if (mm == NULL || mm->cmp == NULL || key == NULL) {
        return NULL;
    }

    curr = mm->root;
    while (curr != NULL) {
        c = mm->cmp(key, MMAP_KEY_USERSPACE(curr), mm->user_ctx);
        if (c == 0) {
            return curr;
        }
        curr = (c < 0) ? curr->left : curr->right;
    }

    return NULL;
}

static int mmap_key_is_attached(const multimap *mm, const mmap_key_node *k)
{
    if (k == NULL) {
        return 0;
    }
    if (k->parent != NULL || k->left != NULL || k->right != NULL ||
        k->head != NULL || k->tail != NULL ||
        k->val_count != 0 || k->height != 0) {
        return 1;
    }
    if (mm != NULL && mm->root == k) {
        return 1;
    }
    return 0;
}

static int mmap_val_is_attached(const mmap_val_node *v)
{
    if (v == NULL) {
        return 0;
    }
    if (v->owner != NULL || v->prev != NULL || v->next != NULL) {
        return 1;
    }
    return 0;
}

static void *mmap_insert_impl(multimap *mm, void *key, void *val, int at_head)
{
    mmap_key_node *knode;
    mmap_val_node *vnode;
    mmap_key_node *curr;
    mmap_key_node *parent;
    int c;

    knode = MMAP_KEY_HEADER(key);
    vnode = MMAP_VAL_HEADER(val);
    if (mm == NULL || mm->cmp == NULL || knode == NULL || vnode == NULL) {
        return NULL;
    }
    if (mmap_key_is_attached(mm, knode) || mmap_val_is_attached(vnode)) {
        return NULL;
    }

    parent = NULL;
    curr = mm->root;
    c = 0;

    while (curr != NULL) {
        parent = curr;
        c = mm->cmp(key, MMAP_KEY_USERSPACE(curr), mm->user_ctx);
        if (c == 0) {
            /* Key already exists in AVL tree: release redundant key wrapper */
            if (knode != curr) {
                mmap_release_key_user(mm, key);
            }
            if (at_head) {
                mmap_link_val_head(curr, vnode);
            } else {
                mmap_link_val_tail(curr, vnode);
            }
            mm->val_count++;
            return val;
        }
        curr = (c < 0) ? curr->left : curr->right;
    }

    /* Insert brand-new key node into the AVL tree */
    knode->left = NULL;
    knode->right = NULL;
    knode->parent = parent;
    knode->head = NULL;
    knode->tail = NULL;
    knode->val_count = 0;
    knode->height = 1;

    if (parent == NULL) {
        mm->root = knode;
    } else if (c < 0) {
        parent->left = knode;
    } else {
        parent->right = knode;
    }

    if (at_head) {
        mmap_link_val_head(knode, vnode);
    } else {
        mmap_link_val_tail(knode, vnode);
    }

    mm->key_count++;
    mm->val_count++;

    mmap_rebalance_up(mm, parent);
    return val;
}

/****************************************************************************
 * multimap creation, clearance, and destruction
 ****************************************************************************/

/**
 * @brief Allocate and initialize an empty multimap container.
 *
 * @param cmp     Three-way key comparator callback (must be non-NULL).
 * @param freekey Optional custom key destructor callback, or NULL.
 * @param freeval Optional custom value destructor callback, or NULL.
 * @return Pointer to the initialized @c multimap, or NULL if @p cmp is NULL or OOM.
 */
multimap EXPORT *mmap_init(mmap_cmp_fn cmp, mmap_free_fn freekey, mmap_free_fn freeval)
{
    multimap *mm;

    if (cmp == NULL) {
        return NULL;
    }

    mm = (multimap *)g_dg_alloc.malloc_fn(sizeof(multimap));
    if (mm != NULL) {
        mm->root = NULL;
        mm->key_count = 0;
        mm->val_count = 0;
        mm->cmp = cmp;
        mm->freekey = freekey;
        mm->freeval = freeval;
    }

    return mm;
}

/**
 * @brief Remove and release all keys and values from @p mm, leaving it empty for reuse.
 *
 * @param mm       Target multimap container (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c freekey/@c freeval; if @c NULL, falls back to @c mm->user_ctx.
 */
void EXPORT mmap_clear(multimap *mm, void *user_ctx)
{
    mmap_key_node *curr;
    mmap_key_node *parent;
    void *ctx;

    if (mm == NULL) {
        return;
    }

    ctx = (user_ctx != NULL) ? user_ctx : mm->user_ctx;

    /* Iterative post-order traversal to free all value lists and key nodes */
    curr = mm->root;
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
                mm->root = NULL;
            }
            curr->parent = NULL;
            curr->height = 0;
            mmap_free_val_list_ctx(mm, curr, ctx);
            if (mm->key_count > 0) {
                mm->key_count--;
            }
            mmap_release_key_user_ctx(mm, MMAP_KEY_USERSPACE(curr), ctx);
            curr = parent;
        }
    }

    mm->root = NULL;
    mm->key_count = 0;
    mm->val_count = 0;
}

/**
 * @brief Destroy all keys and values in @p mm and free the container descriptor itself.
 *
 * @param mm       Target multimap container (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to mmap_clear().
 */
void EXPORT mmap_kill(multimap *mm, void *user_ctx)
{
    if (mm != NULL) {
        mmap_clear(mm, user_ctx);
        g_dg_alloc.free_fn(mm);
    }
}

/****************************************************************************
 * default heap-backed intrusive key and value allocators
 ****************************************************************************/

/**
 * @brief Allocate a zero-initialized @c mmap_key_node header followed by @p size key bytes.
 *
 * @param size User key payload size in bytes.
 * @return User-space key pointer, or NULL on overflow or OOM.
 */
void EXPORT *mmap_newkey(size_t size)
{
    mmap_key_node *knode;

    if (size > ((size_t)-1) - sizeof(mmap_key_node)) {
        return NULL;
    }

    knode = (mmap_key_node *)g_dg_alloc.malloc_fn(sizeof(mmap_key_node) + size);
    if (knode != NULL) {
        memset(knode, 0, sizeof(mmap_key_node));
    }

    return MMAP_KEY_USERSPACE(knode);
}

/**
 * @brief Free a key node previously allocated with mmap_newkey().
 *
 * @param key User-space key pointer returned by mmap_newkey() (NULL-safe).
 */
void EXPORT mmap_freekey(void *key)
{
    if (key != NULL) {
        g_dg_alloc.free_fn(MMAP_KEY_HEADER(key));
    }
}

void EXPORT mmap_freekey_cb(void *key, void *user_ctx)
{
    (void)user_ctx;
    mmap_freekey(key);
}

/**
 * @brief Allocate a zero-initialized @c mmap_val_node header followed by @p size value bytes.
 *
 * @param size User value payload size in bytes.
 * @return User-space value pointer, or NULL on overflow or OOM.
 */
void EXPORT *mmap_newval(size_t size)
{
    mmap_val_node *vnode;

    if (size > ((size_t)-1) - sizeof(mmap_val_node)) {
        return NULL;
    }

    vnode = (mmap_val_node *)g_dg_alloc.malloc_fn(sizeof(mmap_val_node) + size);
    if (vnode != NULL) {
        memset(vnode, 0, sizeof(mmap_val_node));
    }

    return MMAP_VAL_USERSPACE(vnode);
}

/**
 * @brief Free a value node previously allocated with mmap_newval().
 *
 * @param val User-space value pointer returned by mmap_newval() (NULL-safe).
 */
void EXPORT mmap_freeval(void *val)
{
    if (val != NULL) {
        g_dg_alloc.free_fn(MMAP_VAL_HEADER(val));
    }
}

void EXPORT mmap_freeval_cb(void *val, void *user_ctx)
{
    (void)user_ctx;
    mmap_freeval(val);
}

/****************************************************************************
 * insertion routines
 ****************************************************************************/

/**
 * @brief Adopt intrusive @p key and @p val pointers and append @p val to @p key's value list.
 *
 * @param mm  Target multimap container.
 * @param key Detached user-space key pointer.
 * @param val Detached user-space value pointer.
 * @return @p val on success, or NULL on invalid or already attached pointers.
 */
void EXPORT *mmap_insert(multimap *mm, void *key, void *val)
{
    return mmap_insert_impl(mm, key, val, 0);
}

/**
 * @brief Adopt intrusive @p key and @p val pointers and prepend @p val to @p key's value list.
 *
 * @param mm  Target multimap container.
 * @param key Detached user-space key pointer.
 * @param val Detached user-space value pointer.
 * @return @p val on success, or NULL on invalid or already attached pointers.
 */
void EXPORT *mmap_prepend(multimap *mm, void *key, void *val)
{
    return mmap_insert_impl(mm, key, val, 1);
}

/**
 * @brief Copy @p key and @p val bytes into newly allocated heap-backed nodes and insert them.
 *
 * @param mm       Target multimap container.
 * @param key      Pointer to source key bytes.
 * @param key_size Byte length of @p key.
 * @param val      Pointer to source value bytes (may be NULL if @p val_size is 0).
 * @param val_size Byte length of @p val.
 * @return User-space pointer to the copied value node, or NULL on error or OOM.
 */
void EXPORT *mmap_insert_copy(multimap *mm, const void *key, size_t key_size,
                              const void *val, size_t val_size)
{
    mmap_key_node *existing;
    void *val_copy;
    void *key_copy;

    if (mm == NULL || mm->cmp == NULL || key == NULL ||
        (val == NULL && val_size > 0)) {
        return NULL;
    }
    if ((mm->freekey != NULL && mm->freekey != mmap_freekey_cb) ||
        (mm->freeval != NULL && mm->freeval != mmap_freeval_cb)) {
        return NULL;
    }

    val_copy = mmap_newval(val_size);
    if (val_copy == NULL) {
        return NULL;
    }
    if (val_size > 0) {
        memcpy(val_copy, val, val_size);
    }

    existing = mmap_find_key_node(mm, key);
    if (existing != NULL) {
        mmap_link_val_tail(existing, MMAP_VAL_HEADER(val_copy));
        mm->val_count++;
        return val_copy;
    }

    key_copy = mmap_newkey(key_size);
    if (key_copy == NULL) {
        mmap_freeval(val_copy);
        return NULL;
    }
    if (key_size > 0) {
        memcpy(key_copy, key, key_size);
    }

    if (mmap_insert_impl(mm, key_copy, val_copy, 0) == NULL) {
        mmap_freekey(key_copy);
        mmap_freeval(val_copy);
        return NULL;
    }

    return val_copy;
}

/**
 * @brief Insert a detached value node @p new_val immediately before @p sibling_val.
 *
 * @param mm          Target multimap container owning @p sibling_val.
 * @param sibling_val Existing attached value pointer acting as anchor.
 * @param new_val     Detached user-space value pointer to insert.
 * @return @p new_val on success, or NULL on invalid arguments or wrong container.
 */
void EXPORT *mmap_insert_before_val(multimap *mm, void *sibling_val, void *new_val)
{
    mmap_val_node *sib;
    mmap_val_node *nv;

    sib = MMAP_VAL_HEADER(sibling_val);
    nv = MMAP_VAL_HEADER(new_val);
    if (mm == NULL || sib == NULL || nv == NULL || sib->owner == NULL) {
        return NULL;
    }
    if (!mmap_key_belongs_to(mm, sib->owner) || mmap_val_is_attached(nv)) {
        return NULL;
    }

    nv->owner = sib->owner;
    nv->prev = sib->prev;
    nv->next = sib;

    if (sib->prev != NULL) {
        sib->prev->next = nv;
    } else {
        sib->owner->head = nv;
    }
    sib->prev = nv;

    sib->owner->val_count++;
    mm->val_count++;
    return new_val;
}

/**
 * @brief Insert a detached value node @p new_val immediately after @p sibling_val.
 *
 * @param mm          Target multimap container owning @p sibling_val.
 * @param sibling_val Existing attached value pointer acting as anchor.
 * @param new_val     Detached user-space value pointer to insert.
 * @return @p new_val on success, or NULL on invalid arguments or wrong container.
 */
void EXPORT *mmap_insert_after_val(multimap *mm, void *sibling_val, void *new_val)
{
    mmap_val_node *sib;
    mmap_val_node *nv;

    sib = MMAP_VAL_HEADER(sibling_val);
    nv = MMAP_VAL_HEADER(new_val);
    if (mm == NULL || sib == NULL || nv == NULL || sib->owner == NULL) {
        return NULL;
    }
    if (!mmap_key_belongs_to(mm, sib->owner) || mmap_val_is_attached(nv)) {
        return NULL;
    }

    nv->owner = sib->owner;
    nv->prev = sib;
    nv->next = sib->next;

    if (sib->next != NULL) {
        sib->next->prev = nv;
    } else {
        sib->owner->tail = nv;
    }
    sib->next = nv;

    sib->owner->val_count++;
    mm->val_count++;
    return new_val;
}

/****************************************************************************
 * search & range lookup routines
 ****************************************************************************/

/**
 * @brief Look up the canonical stored key pointer matching @p key in O(log K) time.
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return Stored user-space key pointer if found, or NULL if absent.
 */
void EXPORT *mmap_find(const multimap *mm, const void *key)
{
    mmap_key_node *knode = mmap_find_key_node(mm, key);
    return MMAP_KEY_USERSPACE(knode);
}

/**
 * @brief Return the first (head) value associated with @p key in O(log K) time.
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return User-space pointer to the first value for @p key, or NULL if absent.
 */
void EXPORT *mmap_find_first(const multimap *mm, const void *key)
{
    mmap_key_node *knode = mmap_find_key_node(mm, key);
    return (knode != NULL) ? MMAP_VAL_USERSPACE(knode->head) : NULL;
}

/**
 * @brief Return the last (tail) value associated with @p key in O(log K) time.
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return User-space pointer to the last value for @p key, or NULL if absent.
 */
void EXPORT *mmap_find_last(const multimap *mm, const void *key)
{
    mmap_key_node *knode = mmap_find_key_node(mm, key);
    return (knode != NULL) ? MMAP_VAL_USERSPACE(knode->tail) : NULL;
}

/**
 * @brief Return the first stored key greater than or equal to @p key (`>= key`).
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return User-space pointer to the lower-bound key, or NULL if none exists.
 */
void EXPORT *mmap_lower_bound(const multimap *mm, const void *key)
{
    mmap_key_node *curr;
    mmap_key_node *cand;
    int c;

    if (mm == NULL || mm->cmp == NULL || key == NULL) {
        return NULL;
    }

    curr = mm->root;
    cand = NULL;

    while (curr != NULL) {
        c = mm->cmp(key, MMAP_KEY_USERSPACE(curr), mm->user_ctx);
        if (c <= 0) {
            cand = curr;
            curr = curr->left;
        } else {
            curr = curr->right;
        }
    }

    return MMAP_KEY_USERSPACE(cand);
}

/**
 * @brief Return the first stored key strictly greater than @p key (`> key`).
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return User-space pointer to the upper-bound key, or NULL if none exists.
 */
void EXPORT *mmap_upper_bound(const multimap *mm, const void *key)
{
    mmap_key_node *curr;
    mmap_key_node *cand;
    int c;

    if (mm == NULL || mm->cmp == NULL || key == NULL) {
        return NULL;
    }

    curr = mm->root;
    cand = NULL;

    while (curr != NULL) {
        c = mm->cmp(key, MMAP_KEY_USERSPACE(curr), mm->user_ctx);
        if (c < 0) {
            cand = curr;
            curr = curr->left;
        } else {
            curr = curr->right;
        }
    }

    return MMAP_KEY_USERSPACE(cand);
}

/****************************************************************************
 * unlinking and deletion routines
 ****************************************************************************/

/**
 * @brief Unlink a specific attached value node @p val without freeing its memory.
 *
 * @param mm          Target multimap container.
 * @param val         Attached user-space value pointer to detach.
 * @param key_removed Optional output flag set to 1 if the owning key was also removed.
 * @return Detached @p val pointer on success, or NULL if @p val is not in @p mm.
 */
void EXPORT *mmap_detach_val(multimap *mm, void *val, int *key_removed)
{
    mmap_val_node *vnode;
    mmap_key_node *owner;

    if (key_removed != NULL) {
        *key_removed = 0;
    }

    vnode = MMAP_VAL_HEADER(val);
    if (mm == NULL || vnode == NULL || vnode->owner == NULL) {
        return NULL;
    }
    if (!mmap_key_belongs_to(mm, vnode->owner)) {
        return NULL;
    }

    owner = vnode->owner;

    if (vnode->prev != NULL) {
        vnode->prev->next = vnode->next;
    } else {
        owner->head = vnode->next;
    }

    if (vnode->next != NULL) {
        vnode->next->prev = vnode->prev;
    } else {
        owner->tail = vnode->prev;
    }

    vnode->owner = NULL;
    vnode->prev = NULL;
    vnode->next = NULL;

    if (owner->val_count > 0) {
        owner->val_count--;
    }
    if (mm->val_count > 0) {
        mm->val_count--;
    }

    /* If the doubly-linked list is now empty, remove the key from the AVL tree */
    if (owner->val_count == 0) {
        mmap_avl_remove_key_node(mm, owner);
        mmap_release_key_user(mm, MMAP_KEY_USERSPACE(owner));
        if (key_removed != NULL) {
            *key_removed = 1;
        }
    }

    return val;
}

/**
 * @brief Unlink a specific attached value node @p val and release its memory.
 *
 * @param mm  Target multimap container.
 * @param val Attached user-space value pointer to erase.
 * @return 0 on success, or -1 if @p val is invalid or does not belong to @p mm.
 */
int EXPORT mmap_erase_val(multimap *mm, void *val)
{
    void *detached;

    detached = mmap_detach_val(mm, val, NULL);
    if (detached == NULL) {
        return -1;
    }

    mmap_release_val_user(mm, detached);
    return 0;
}

/**
 * @brief Remove @p key and release all of its associated values and the key node itself.
 *
 * @param mm  Target multimap container.
 * @param key Search key identifying the bucket to remove.
 * @return 0 on success, or -1 if @p key was not found.
 */
int EXPORT mmap_erase_key(multimap *mm, const void *key)
{
    mmap_key_node *knode;

    knode = mmap_find_key_node(mm, key);
    if (knode == NULL) {
        return -1;
    }

    mmap_free_val_list(mm, knode);
    mmap_avl_remove_key_node(mm, knode);
    mmap_release_key_user(mm, MMAP_KEY_USERSPACE(knode));

    return 0;
}

/****************************************************************************
 * naturally sorted key iteration & doubly-linked value list walking
 ****************************************************************************/

/**
 * @brief Return the smallest (leftmost) key in the multimap.
 *
 * @param mm Target multimap container.
 * @return User-space pointer to the minimum key, or NULL if empty.
 */
void EXPORT *mmap_getfirst(const multimap *mm)
{
    if (mm == NULL || mm->root == NULL) {
        return NULL;
    }
    return MMAP_KEY_USERSPACE(mmap_leftmost(mm->root));
}

/**
 * @brief Return the largest (rightmost) key in the multimap.
 *
 * @param mm Target multimap container.
 * @return User-space pointer to the maximum key, or NULL if empty.
 */
void EXPORT *mmap_getlast(const multimap *mm)
{
    if (mm == NULL || mm->root == NULL) {
        return NULL;
    }
    return MMAP_KEY_USERSPACE(mmap_rightmost(mm->root));
}

/**
 * @brief Return the next key after @p key in ascending sorted order.
 *
 * @param key Current user-space key pointer.
 * @return Next user-space key pointer, or NULL at the end of the tree.
 */
void EXPORT *mmap_getnext(const void *key)
{
    const mmap_key_node *curr;
    const mmap_key_node *p;

    curr = MMAP_KEY_HEADER(key);
    if (curr == NULL) {
        return NULL;
    }

    if (curr->right != NULL) {
        return MMAP_KEY_USERSPACE(mmap_leftmost(curr->right));
    }

    p = curr->parent;
    while (p != NULL && curr == p->right) {
        curr = p;
        p = p->parent;
    }

    return MMAP_KEY_USERSPACE(p);
}

/**
 * @brief Return the previous key before @p key in descending sorted order.
 *
 * @param key Current user-space key pointer.
 * @return Previous user-space key pointer, or NULL at the start of the tree.
 */
void EXPORT *mmap_getprev(const void *key)
{
    const mmap_key_node *curr;
    const mmap_key_node *p;

    curr = MMAP_KEY_HEADER(key);
    if (curr == NULL) {
        return NULL;
    }

    if (curr->left != NULL) {
        return MMAP_KEY_USERSPACE(mmap_rightmost(curr->left));
    }

    p = curr->parent;
    while (p != NULL && curr == p->left) {
        curr = p;
        p = p->parent;
    }

    return MMAP_KEY_USERSPACE(p);
}

/**
 * @brief Return the first (head) value in @p key's doubly-linked value list.
 *
 * @param key Attached user-space key pointer.
 * @return First user-space value pointer, or NULL if @p key is NULL or empty.
 */
void EXPORT *mmap_getfirstchild(const void *key)
{
    const mmap_key_node *knode = MMAP_KEY_HEADER(key);
    return (knode != NULL) ? MMAP_VAL_USERSPACE(knode->head) : NULL;
}

/**
 * @brief Return the last (tail) value in @p key's doubly-linked value list.
 *
 * @param key Attached user-space key pointer.
 * @return Last user-space value pointer, or NULL if @p key is NULL or empty.
 */
void EXPORT *mmap_getlastchild(const void *key)
{
    const mmap_key_node *knode = MMAP_KEY_HEADER(key);
    return (knode != NULL) ? MMAP_VAL_USERSPACE(knode->tail) : NULL;
}

/**
 * @brief Advance to the next sibling value under the same key.
 *
 * @param val Current user-space value pointer.
 * @return Next user-space value pointer, or NULL at the end of the list.
 */
void EXPORT *mmap_getnextchild(const void *val)
{
    const mmap_val_node *vnode = MMAP_VAL_HEADER(val);
    return (vnode != NULL) ? MMAP_VAL_USERSPACE(vnode->next) : NULL;
}

/**
 * @brief Move backward to the previous sibling value under the same key.
 *
 * @param val Current user-space value pointer.
 * @return Previous user-space value pointer, or NULL at the start of the list.
 */
void EXPORT *mmap_getprevchild(const void *val)
{
    const mmap_val_node *vnode = MMAP_VAL_HEADER(val);
    return (vnode != NULL) ? MMAP_VAL_USERSPACE(vnode->prev) : NULL;
}

/**
 * @brief Return the owning user-space key pointer for an attached value @p val.
 *
 * @param val Attached user-space value pointer.
 * @return Owning user-space key pointer, or NULL if @p val is NULL or detached.
 */
void EXPORT *mmap_parent_key(const void *val)
{
    const mmap_val_node *vnode = MMAP_VAL_HEADER(val);
    return (vnode != NULL) ? MMAP_KEY_USERSPACE(vnode->owner) : NULL;
}

/****************************************************************************
 * metrics and ASCII tree/list dump
 ****************************************************************************/

/**
 * @brief Return the number of distinct keys currently stored in @p mm.
 *
 * @param mm Target multimap container.
 * @return Distinct key count (0 if @p mm is NULL).
 */
size_t EXPORT mmap_key_count(const multimap *mm)
{
    return (mm != NULL) ? mm->key_count : 0;
}

/**
 * @brief Return the total number of values stored across all keys in @p mm.
 *
 * @param mm Target multimap container.
 * @return Total value count (0 if @p mm is NULL).
 */
size_t EXPORT mmap_count(const multimap *mm)
{
    return (mm != NULL) ? mm->val_count : 0;
}

/**
 * @brief Return the number of values attached to a specific key node @p key.
 *
 * @param key Attached user-space key pointer.
 * @return Value count for @p key (0 if @p key is NULL).
 */
size_t EXPORT mmap_child_count(const void *key)
{
    const mmap_key_node *knode = MMAP_KEY_HEADER(key);
    return (knode != NULL) ? knode->val_count : 0;
}

/**
 * @brief Test whether the multimap contains zero keys.
 *
 * @param mm Target multimap container.
 * @return 1 if @p mm is NULL or empty, 0 otherwise.
 */
int EXPORT mmap_is_empty(const multimap *mm)
{
    return (mm == NULL || mm->key_count == 0) ? 1 : 0;
}

/**
 * @brief Return the current height of the underlying AVL key tree.
 *
 * @param mm Target multimap container.
 * @return Tree height (0 if @p mm is NULL or empty).
 */
int EXPORT mmap_height(const multimap *mm)
{
    return (mm != NULL) ? mmap_node_height(mm->root) : 0;
}

static void mmap_dump_rec(const mmap_key_node *node, FILE *fp,
                          mmap_print_fn print_key, mmap_print_fn print_val,
                          void *user_ctx, unsigned char *branches, size_t depth,
                          int is_left, int is_last)
{
    const mmap_val_node *v;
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

    if (print_key != NULL) {
        print_key(fp, MMAP_KEY_USERSPACE(node), user_ctx);
    } else {
        fprintf(fp, "%p", MMAP_KEY_USERSPACE(node));
    }

    fprintf(fp, " (h=%d, bf=%d, count=%lu) -> [",
            node->height, mmap_balance_factor(node),
            (unsigned long)node->val_count);

    for (v = node->head; v != NULL; v = v->next) {
        if (print_val != NULL) {
            print_val(fp, MMAP_VAL_USERSPACE(v), user_ctx);
        } else {
            fprintf(fp, "%p", MMAP_VAL_USERSPACE(v));
        }
        if (v->next != NULL) {
            fprintf(fp, " <-> ");
        }
    }
    fprintf(fp, "]\n");

    if (depth + 1 >= MMAP_MAX_DUMP_DEPTH) {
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
        mmap_dump_rec(node->left, fp, print_key, print_val, user_ctx,
                      branches, depth + 1, 1, (node->right == NULL) ? 1 : 0);
    }
    if (node->right != NULL) {
        mmap_dump_rec(node->right, fp, print_key, print_val, user_ctx,
                      branches, depth + 1, 0, 1);
    }
}

/**
 * @brief Render an ASCII directory-style diagram of the multimap and its value lists to @p fp.
 *
 * @param mm        Target multimap container.
 * @param fp        Destination @c FILE* output stream.
 * @param print_key Optional key formatting callback, or NULL to print addresses.
 * @param print_val Optional value formatting callback, or NULL to print addresses.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_key and @p print_val.
 */
void EXPORT mmap_dump(const multimap *mm, FILE *fp,
                      mmap_print_fn print_key, mmap_print_fn print_val,
                      void *user_ctx)
{
    unsigned char branches[MMAP_MAX_DUMP_DEPTH];
    size_t i;

    if (mm == NULL || fp == NULL) {
        return;
    }

    if (mm->root == NULL) {
        fprintf(fp, "(empty multimap)\n");
        return;
    }

    for (i = 0; i < MMAP_MAX_DUMP_DEPTH; i++) {
        branches[i] = 0;
    }

    mmap_dump_rec(mm->root, fp, print_key, print_val, user_ctx, branches, 0, 0, 1);
}
