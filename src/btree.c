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
 ******************************************************************************/

/**
 * @file btree.c
 * @brief High-fanout Order-@c t B-Tree implementation (strict ANSI C89).
 */

#include "libdglib.h"
#include "btree.h"
#include <stdlib.h>
#include <string.h>

static btree_node *bt_alloc_node(int t, int leaf)
{
    btree_node *node;
    size_t max_keys = (size_t)(2 * t - 1);

    node = (btree_node *)g_dg_alloc.malloc_fn(sizeof(btree_node));
    if (node == NULL) {
        return NULL;
    }

    node->keys     = (void **)g_dg_alloc.malloc_fn(max_keys * sizeof(void *));
    node->vals     = (void **)g_dg_alloc.malloc_fn(max_keys * sizeof(void *));
    node->children = leaf ? NULL : (btree_node **)g_dg_alloc.calloc_fn(max_keys + 1, sizeof(btree_node *));
    node->n        = 0;
    node->leaf     = leaf ? 1 : 0;

    if (node->keys == NULL || node->vals == NULL || (!leaf && node->children == NULL)) {
        g_dg_alloc.free_fn(node->keys);
        g_dg_alloc.free_fn(node->vals);
        g_dg_alloc.free_fn(node->children);
        g_dg_alloc.free_fn(node);
        return NULL;
    }
    return node;
}

static void bt_free_node_shell(btree_node *node)
{
    if (node == NULL) {
        return;
    }
    g_dg_alloc.free_fn(node->keys);
    g_dg_alloc.free_fn(node->vals);
    g_dg_alloc.free_fn(node->children);
    g_dg_alloc.free_fn(node);
}

static void bt_destroy_subtree(btree *bt, btree_node *node, void *ctx)
{
    int i;

    if (node == NULL) {
        return;
    }
    if (!node->leaf) {
        for (i = 0; i <= node->n; i++) {
            bt_destroy_subtree(bt, node->children[i], ctx);
        }
    }
    if (bt->free_fn != NULL) {
        for (i = 0; i < node->n; i++) {
            bt->free_fn(node->keys[i], node->vals[i], ctx);
        }
    }
    bt_free_node_shell(node);
}

/* Binary search inside a single node: returns first index i where keys[i] >= key */
static int bt_node_lower_bound(const btree *bt, const btree_node *node,
                               const void *key, int *exact_out)
{
    int lo = 0;
    int hi = node->n;

    if (exact_out != NULL) {
        *exact_out = 0;
    }
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        int c = bt->cmp(node->keys[mid], key, bt->user_ctx);
        if (c < 0) {
            lo = mid + 1;
        } else if (c > 0) {
            hi = mid;
        } else {
            if (exact_out != NULL) {
                *exact_out = 1;
            }
            return mid;
        }
    }
    return lo;
}

static btree_node *bt_search_slot(const btree *bt, const void *key, int *idx_out)
{
    btree_node *cur;

    if (bt == NULL || bt->root == NULL) {
        return NULL;
    }

    cur = bt->root;
    while (cur != NULL) {
        int exact = 0;
        int idx = bt_node_lower_bound(bt, cur, key, &exact);
        if (exact) {
            if (idx_out != NULL) {
                *idx_out = idx;
            }
            return cur;
        }
        if (cur->leaf) {
            return NULL;
        }
        cur = cur->children[idx];
    }
    return NULL;
}

/****************************************************************************
 * Lifecycle
 ****************************************************************************/
btree EXPORT *btree_init(int min_degree, btree_cmp cmp, btree_free free_fn)
{
    btree *bt;

    if (cmp == NULL) {
        return NULL;
    }
    if (min_degree == 0) {
        min_degree = BTREE_DEFAULT_DEGREE;
    }
    if (min_degree < 2 || min_degree > 4096) {
        return NULL;
    }

    bt = (btree *)g_dg_alloc.malloc_fn(sizeof(btree));
    if (bt == NULL) {
        return NULL;
    }
    bt->root     = NULL;
    bt->t        = min_degree;
    bt->size     = 0;
    bt->cmp      = cmp;
    bt->free_fn  = free_fn;
    bt->user_ctx = NULL;
    return bt;
}

void EXPORT btree_clear(btree *bt, void *user_ctx)
{
    void *ctx;

    if (bt == NULL) {
        return;
    }
    ctx = (user_ctx != NULL) ? user_ctx : bt->user_ctx;
    bt_destroy_subtree(bt, bt->root, ctx);
    bt->root = NULL;
    bt->size = 0;
}

void EXPORT btree_kill(btree *bt, void *user_ctx)
{
    if (bt == NULL) {
        return;
    }
    btree_clear(bt, user_ctx);
    g_dg_alloc.free_fn(bt);
}

/****************************************************************************
 * Insertion & Upsert (CLRS proactive split)
 ****************************************************************************/
static int bt_split_child(btree *bt, btree_node *parent, int i)
{
    int t = bt->t;
    btree_node *y = parent->children[i];
    btree_node *z = bt_alloc_node(t, y->leaf);
    int j;

    if (z == NULL) {
        return BTREE_ERR_NOMEM;
    }

    z->n = t - 1;
    for (j = 0; j < t - 1; j++) {
        z->keys[j] = y->keys[j + t];
        z->vals[j] = y->vals[j + t];
    }
    if (!y->leaf) {
        for (j = 0; j < t; j++) {
            z->children[j] = y->children[j + t];
        }
    }
    y->n = t - 1;

    /* Make space in parent for new child z and median key y->keys[t - 1] */
    for (j = parent->n; j >= i + 1; j--) {
        parent->children[j + 1] = parent->children[j];
    }
    parent->children[i + 1] = z;

    for (j = parent->n - 1; j >= i; j--) {
        parent->keys[j + 1] = parent->keys[j];
        parent->vals[j + 1] = parent->vals[j];
    }
    parent->keys[i] = y->keys[t - 1];
    parent->vals[i] = y->vals[t - 1];
    parent->n++;
    return BTREE_OK;
}

static int bt_insert_nonfull(btree *bt, btree_node *node, void *key, void *val)
{
    for (;;) {
        int exact = 0;
        int idx = bt_node_lower_bound(bt, node, key, &exact);

        if (exact) {
            return BTREE_EXISTS;
        }

        if (node->leaf) {
            int j;
            for (j = node->n; j > idx; j--) {
                node->keys[j] = node->keys[j - 1];
                node->vals[j] = node->vals[j - 1];
            }
            node->keys[idx] = key;
            node->vals[idx] = val;
            node->n++;
            bt->size++;
            return BTREE_OK;
        }

        if (node->children[idx]->n == 2 * bt->t - 1) {
            int rc = bt_split_child(bt, node, idx);
            if (rc != BTREE_OK) {
                return rc;
            }
            {
                int c = bt->cmp(key, node->keys[idx], bt->user_ctx);
                if (c == 0) {
                    return BTREE_EXISTS;
                }
                if (c > 0) {
                    idx++;
                }
            }
        }
        node = node->children[idx];
    }
}

static int bt_insert_internal(btree *bt, void *key, void *val,
                              int allow_update, void **old_val_out)
{
    btree_node *found;
    int idx = 0;

    if (bt == NULL) {
        return BTREE_ERR_INVALID;
    }

    /* Fast duplicate/update check avoids unnecessary proactive node splits */
    found = bt_search_slot(bt, key, &idx);
    if (found != NULL) {
        if (!allow_update) {
            return BTREE_EXISTS;
        }
        if (old_val_out != NULL) {
            *old_val_out = found->vals[idx];
        }
        found->vals[idx] = val;
        return BTREE_UPDATED;
    }

    if (bt->root == NULL) {
        bt->root = bt_alloc_node(bt->t, 1);
        if (bt->root == NULL) {
            return BTREE_ERR_NOMEM;
        }
        bt->root->keys[0] = key;
        bt->root->vals[0] = val;
        bt->root->n       = 1;
        bt->size          = 1;
        return BTREE_OK;
    }

    if (bt->root->n == 2 * bt->t - 1) {
        btree_node *s = bt_alloc_node(bt->t, 0);
        if (s == NULL) {
            return BTREE_ERR_NOMEM;
        }
        s->children[0] = bt->root;
        bt->root = s;
        if (bt_split_child(bt, s, 0) != BTREE_OK) {
            return BTREE_ERR_NOMEM;
        }
    }

    return bt_insert_nonfull(bt, bt->root, key, val);
}

int EXPORT btree_insert(btree *bt, void *key, void *val)
{
    return bt_insert_internal(bt, key, val, 0, NULL);
}

int EXPORT btree_upsert(btree *bt, void *key, void *val, void **old_val_out)
{
    return bt_insert_internal(bt, key, val, 1, old_val_out);
}

/****************************************************************************
 * Lookup & metrics
 ****************************************************************************/
int EXPORT btree_contains(const btree *bt, const void *key)
{
    return (bt_search_slot(bt, key, NULL) != NULL) ? 1 : 0;
}

void EXPORT *btree_get(const btree *bt, const void *key)
{
    int idx = 0;
    btree_node *n = bt_search_slot(bt, key, &idx);
    return (n != NULL) ? n->vals[idx] : NULL;
}

int EXPORT btree_lookup(const btree *bt, const void *key,
                        void **out_key, void **out_val)
{
    int idx = 0;
    btree_node *n = bt_search_slot(bt, key, &idx);
    if (n == NULL) {
        return 0;
    }
    if (out_key != NULL) {
        *out_key = n->keys[idx];
    }
    if (out_val != NULL) {
        *out_val = n->vals[idx];
    }
    return 1;
}

int EXPORT btree_min(const btree *bt, void **out_key, void **out_val)
{
    btree_node *cur;

    if (bt == NULL || bt->root == NULL || bt->root->n == 0) {
        return 0;
    }
    cur = bt->root;
    while (!cur->leaf) {
        cur = cur->children[0];
    }
    if (out_key != NULL) {
        *out_key = cur->keys[0];
    }
    if (out_val != NULL) {
        *out_val = cur->vals[0];
    }
    return 1;
}

int EXPORT btree_max(const btree *bt, void **out_key, void **out_val)
{
    btree_node *cur;

    if (bt == NULL || bt->root == NULL || bt->root->n == 0) {
        return 0;
    }
    cur = bt->root;
    while (!cur->leaf) {
        cur = cur->children[cur->n];
    }
    if (out_key != NULL) {
        *out_key = cur->keys[cur->n - 1];
    }
    if (out_val != NULL) {
        *out_val = cur->vals[cur->n - 1];
    }
    return 1;
}

size_t EXPORT btree_size(const btree *bt)
{
    return (bt != NULL) ? bt->size : 0;
}

int EXPORT btree_height(const btree *bt)
{
    int h = 0;
    btree_node *cur;

    if (bt == NULL || bt->root == NULL) {
        return 0;
    }
    cur = bt->root;
    while (cur != NULL) {
        h++;
        if (cur->leaf) {
            break;
        }
        cur = cur->children[0];
    }
    return h;
}

int EXPORT btree_is_empty(const btree *bt)
{
    return (bt == NULL || bt->size == 0) ? 1 : 0;
}

/****************************************************************************
 * Full CLRS B-Tree Deletion & Extraction (Borrow / Merge / Predecessor / Succ)
 ****************************************************************************/
static void bt_borrow_from_prev(btree_node *node, int idx)
{
    btree_node *child = node->children[idx];
    btree_node *sib   = node->children[idx - 1];
    int i;

    for (i = child->n - 1; i >= 0; i--) {
        child->keys[i + 1] = child->keys[i];
        child->vals[i + 1] = child->vals[i];
    }
    if (!child->leaf) {
        for (i = child->n; i >= 0; i--) {
            child->children[i + 1] = child->children[i];
        }
        child->children[0] = sib->children[sib->n];
    }

    child->keys[0] = node->keys[idx - 1];
    child->vals[0] = node->vals[idx - 1];

    node->keys[idx - 1] = sib->keys[sib->n - 1];
    node->vals[idx - 1] = sib->vals[sib->n - 1];

    child->n++;
    sib->n--;
}

static void bt_borrow_from_next(btree_node *node, int idx)
{
    btree_node *child = node->children[idx];
    btree_node *sib   = node->children[idx + 1];
    int i;

    child->keys[child->n] = node->keys[idx];
    child->vals[child->n] = node->vals[idx];
    if (!child->leaf) {
        child->children[child->n + 1] = sib->children[0];
    }

    node->keys[idx] = sib->keys[0];
    node->vals[idx] = sib->vals[0];

    for (i = 1; i < sib->n; i++) {
        sib->keys[i - 1] = sib->keys[i];
        sib->vals[i - 1] = sib->vals[i];
    }
    if (!sib->leaf) {
        for (i = 1; i <= sib->n; i++) {
            sib->children[i - 1] = sib->children[i];
        }
    }

    child->n++;
    sib->n--;
}

static void bt_merge(btree *bt, btree_node *node, int idx)
{
    int t = bt->t;
    btree_node *child = node->children[idx];
    btree_node *sib   = node->children[idx + 1];
    int i;

    child->keys[t - 1] = node->keys[idx];
    child->vals[t - 1] = node->vals[idx];

    for (i = 0; i < sib->n; i++) {
        child->keys[i + t] = sib->keys[i];
        child->vals[i + t] = sib->vals[i];
    }
    if (!child->leaf) {
        for (i = 0; i <= sib->n; i++) {
            child->children[i + t] = sib->children[i];
        }
    }

    for (i = idx + 1; i < node->n; i++) {
        node->keys[i - 1] = node->keys[i];
        node->vals[i - 1] = node->vals[i];
    }
    for (i = idx + 2; i <= node->n; i++) {
        node->children[i - 1] = node->children[i];
    }

    child->n += sib->n + 1;
    node->n--;
    bt_free_node_shell(sib);
}

static int bt_delete_from_node(btree *bt, btree_node *node, const void *key,
                               int invoke_free, void **out_key, void **out_val)
{
    int exact = 0;
    int idx = bt_node_lower_bound(bt, node, key, &exact);

    if (exact) {
        if (node->leaf) {
            int i;
            if (out_key != NULL) {
                *out_key = node->keys[idx];
            }
            if (out_val != NULL) {
                *out_val = node->vals[idx];
            }
            if (invoke_free && bt->free_fn != NULL) {
                bt->free_fn(node->keys[idx], node->vals[idx], bt->user_ctx);
            }
            for (i = idx + 1; i < node->n; i++) {
                node->keys[i - 1] = node->keys[i];
                node->vals[i - 1] = node->vals[i];
            }
            node->n--;
            return 1;
        }

        /* Internal node hit: replace with predecessor, successor, or merge */
        if (node->children[idx]->n >= bt->t) {
            btree_node *cur = node->children[idx];
            void *pk;
            void *pv;
            while (!cur->leaf) {
                cur = cur->children[cur->n];
            }
            pk = cur->keys[cur->n - 1];
            pv = cur->vals[cur->n - 1];

            if (out_key != NULL) {
                *out_key = node->keys[idx];
            }
            if (out_val != NULL) {
                *out_val = node->vals[idx];
            }
            if (invoke_free && bt->free_fn != NULL) {
                bt->free_fn(node->keys[idx], node->vals[idx], bt->user_ctx);
            }
            node->keys[idx] = pk;
            node->vals[idx] = pv;
            return bt_delete_from_node(bt, node->children[idx], pk, 0, NULL, NULL);
        } else if (node->children[idx + 1]->n >= bt->t) {
            btree_node *cur = node->children[idx + 1];
            void *sk;
            void *sv;
            while (!cur->leaf) {
                cur = cur->children[0];
            }
            sk = cur->keys[0];
            sv = cur->vals[0];

            if (out_key != NULL) {
                *out_key = node->keys[idx];
            }
            if (out_val != NULL) {
                *out_val = node->vals[idx];
            }
            if (invoke_free && bt->free_fn != NULL) {
                bt->free_fn(node->keys[idx], node->vals[idx], bt->user_ctx);
            }
            node->keys[idx] = sk;
            node->vals[idx] = sv;
            return bt_delete_from_node(bt, node->children[idx + 1], sk, 0, NULL, NULL);
        } else {
            bt_merge(bt, node, idx);
            return bt_delete_from_node(bt, node->children[idx], key,
                                       invoke_free, out_key, out_val);
        }
    }

    /* Not found in this node */
    if (node->leaf) {
        return 0;
    }

    /* Ensure target child has at least t keys before descending */
    if (node->children[idx]->n < bt->t) {
        if (idx > 0 && node->children[idx - 1]->n >= bt->t) {
            bt_borrow_from_prev(node, idx);
        } else if (idx < node->n && node->children[idx + 1]->n >= bt->t) {
            bt_borrow_from_next(node, idx);
        } else {
            if (idx < node->n) {
                bt_merge(bt, node, idx);
            } else {
                bt_merge(bt, node, idx - 1);
                idx--;
            }
        }
    }

    return bt_delete_from_node(bt, node->children[idx], key,
                               invoke_free, out_key, out_val);
}

static int bt_unlink_key(btree *bt, const void *key,
                         int invoke_free, void **out_key, void **out_val)
{
    int removed;

    if (bt == NULL || bt->root == NULL || bt->size == 0) {
        return 0;
    }

    removed = bt_delete_from_node(bt, bt->root, key, invoke_free, out_key, out_val);
    if (removed) {
        bt->size--;
    }

    if (bt->root != NULL && bt->root->n == 0) {
        btree_node *old_root = bt->root;
        if (old_root->leaf) {
            bt->root = NULL;
        } else {
            bt->root = old_root->children[0];
        }
        bt_free_node_shell(old_root);
    }

    return removed;
}

int EXPORT btree_delete(btree *bt, const void *key)
{
    return bt_unlink_key(bt, key, 1, NULL, NULL);
}

int EXPORT btree_extract(btree *bt, const void *key,
                         void **out_key, void **out_val)
{
    return bt_unlink_key(bt, key, 0, out_key, out_val);
}

/****************************************************************************
 * Ordered traversal & O(log_t n + k) range scan
 ****************************************************************************/
static int bt_traverse_asc(const btree_node *node, btree_visit visit, void *user_ctx)
{
    int i;
    int rc;

    if (node == NULL) {
        return 0;
    }
    for (i = 0; i < node->n; i++) {
        if (!node->leaf) {
            rc = bt_traverse_asc(node->children[i], visit, user_ctx);
            if (rc != 0) {
                return rc;
            }
        }
        rc = visit(node->keys[i], node->vals[i], user_ctx);
        if (rc != 0) {
            return rc;
        }
    }
    if (!node->leaf) {
        return bt_traverse_asc(node->children[node->n], visit, user_ctx);
    }
    return 0;
}

static int bt_traverse_desc(const btree_node *node, btree_visit visit, void *user_ctx)
{
    int i;
    int rc;

    if (node == NULL) {
        return 0;
    }
    if (!node->leaf) {
        rc = bt_traverse_desc(node->children[node->n], visit, user_ctx);
        if (rc != 0) {
            return rc;
        }
    }
    for (i = node->n - 1; i >= 0; i--) {
        rc = visit(node->keys[i], node->vals[i], user_ctx);
        if (rc != 0) {
            return rc;
        }
        if (!node->leaf) {
            rc = bt_traverse_desc(node->children[i], visit, user_ctx);
            if (rc != 0) {
                return rc;
            }
        }
    }
    return 0;
}

int EXPORT btree_foreach(const btree *bt, int descending,
                         btree_visit visit, void *user_ctx)
{
    if (bt == NULL || visit == NULL) {
        return BTREE_ERR_INVALID;
    }
    if (bt->root == NULL) {
        return 0;
    }
    return descending ? bt_traverse_desc(bt->root, visit, user_ctx)
                      : bt_traverse_asc(bt->root, visit, user_ctx);
}

static int bt_range_node(const btree *bt, const btree_node *node,
                         const void *lo, const void *hi,
                         btree_visit visit, void *user_ctx)
{
    int start;
    int i;
    int rc;

    if (node == NULL) {
        return 0;
    }

    start = (lo != NULL) ? bt_node_lower_bound(bt, node, lo, NULL) : 0;

    for (i = start; i < node->n; i++) {
        if (!node->leaf) {
            rc = bt_range_node(bt, node->children[i], lo, hi, visit, user_ctx);
            if (rc != 0) {
                return rc;
            }
        }
        if (hi != NULL && bt->cmp(node->keys[i], hi, bt->user_ctx) > 0) {
            return 0;
        }
        rc = visit(node->keys[i], node->vals[i], user_ctx);
        if (rc != 0) {
            return rc;
        }
    }

    if (!node->leaf) {
        return bt_range_node(bt, node->children[node->n], lo, hi, visit, user_ctx);
    }
    return 0;
}

int EXPORT btree_range(const btree *bt, const void *lo, const void *hi,
                       btree_visit visit, void *user_ctx)
{
    if (bt == NULL || visit == NULL) {
        return BTREE_ERR_INVALID;
    }
    if (lo != NULL && hi != NULL && bt->cmp(lo, hi, bt->user_ctx) > 0) {
        return 0;
    }
    if (bt->root == NULL) {
        return 0;
    }
    return bt_range_node(bt, bt->root, lo, hi, visit, user_ctx);
}
