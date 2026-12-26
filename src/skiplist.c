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
 * @file skiplist.c
 * @brief Doubly-linked level-0 Skip List implementation (strict ANSI C89).
 */

#include "libdglib.h"
#include "skiplist.h"
#include <stdlib.h>
#include <string.h>

#define SL_DEFAULT_SEED 0x9E3779B9UL

static sl_node *sl_alloc_node(int level, void *key, void *val)
{
    size_t sz;
    sl_node *n;

    if (level < 1 || level > SKIPLIST_MAX_LEVEL) {
        return NULL;
    }
    sz = sizeof(sl_node) + (size_t)(level - 1) * sizeof(sl_node *);
    n = (sl_node *)g_dg_alloc.calloc_fn(1, sz);
    if (n == NULL) {
        return NULL;
    }
    n->key   = key;
    n->val   = val;
    n->prev  = NULL;
    n->level = level;
    return n;
}

/* Fast 32-bit xorshift PRNG (strict ANSI C89, zero global state) */
static unsigned long sl_xorshift32(skiplist *sl)
{
    unsigned long x = sl->rng & 0xFFFFFFFFUL;
    if (x == 0UL) {
        x = SL_DEFAULT_SEED;
    }
    x ^= (x << 13) & 0xFFFFFFFFUL;
    x ^= (x >> 17) & 0xFFFFFFFFUL;
    x ^= (x << 5)  & 0xFFFFFFFFUL;
    sl->rng = x;
    return x;
}

/* Geometric level draw with Pugh's optimal p = 1/4 (2 bits per level) */
static int sl_random_level(skiplist *sl)
{
    int lvl = 1;
    unsigned long r = sl_xorshift32(sl);
    int bits_left = 16;

    while ((r & 3UL) == 0UL && lvl < SKIPLIST_MAX_LEVEL) {
        lvl++;
        r >>= 2;
        bits_left--;
        if (bits_left == 0 && lvl < SKIPLIST_MAX_LEVEL) {
            r = sl_xorshift32(sl);
            bits_left = 16;
        }
    }
    return lvl;
}

/****************************************************************************
 * Lifecycle & PRNG seeding
 ****************************************************************************/
skiplist EXPORT *skiplist_init(skiplist_cmp cmp, skiplist_free free_fn)
{
    skiplist *sl;

    if (cmp == NULL) {
        return NULL;
    }

    sl = (skiplist *)g_dg_alloc.malloc_fn(sizeof(skiplist));
    if (sl == NULL) {
        return NULL;
    }

    sl->head = sl_alloc_node(SKIPLIST_MAX_LEVEL, NULL, NULL);
    if (sl->head == NULL) {
        g_dg_alloc.free_fn(sl);
        return NULL;
    }

    sl->tail     = NULL;
    sl->size     = 0;
    sl->level    = 1;
    sl->rng      = SL_DEFAULT_SEED;
    sl->cmp      = cmp;
    sl->free_fn  = free_fn;
    sl->user_ctx = NULL;
    return sl;
}

void EXPORT skiplist_seed(skiplist *sl, unsigned long seed)
{
    if (sl == NULL) {
        return;
    }
    sl->rng = (seed & 0xFFFFFFFFUL) ? (seed & 0xFFFFFFFFUL) : SL_DEFAULT_SEED;
}

void EXPORT skiplist_clear(skiplist *sl, void *user_ctx)
{
    sl_node *cur;
    sl_node *nxt;
    void *ctx;
    int i;

    if (sl == NULL || sl->head == NULL) {
        return;
    }

    ctx = (user_ctx != NULL) ? user_ctx : sl->user_ctx;
    cur = sl->head->forward[0];
    while (cur != NULL) {
        nxt = cur->forward[0];
        if (sl->free_fn != NULL) {
            sl->free_fn(cur->key, cur->val, ctx);
        }
        g_dg_alloc.free_fn(cur);
        cur = nxt;
    }

    for (i = 0; i < SKIPLIST_MAX_LEVEL; i++) {
        sl->head->forward[i] = NULL;
    }
    sl->tail  = NULL;
    sl->size  = 0;
    sl->level = 1;
}

void EXPORT skiplist_kill(skiplist *sl, void *user_ctx)
{
    if (sl == NULL) {
        return;
    }
    skiplist_clear(sl, user_ctx);
    g_dg_alloc.free_fn(sl->head);
    sl->head = NULL;
    g_dg_alloc.free_fn(sl);
}

/****************************************************************************
 * Core insertion, lookup, deletion, & metrics
 ****************************************************************************/
static int sl_insert_internal(skiplist *sl, void *key, void *val,
                              int allow_update, void **old_val_out)
{
    sl_node *update[SKIPLIST_MAX_LEVEL];
    sl_node *x;
    sl_node *next;
    sl_node *node;
    int i;
    int lvl;

    if (sl == NULL || sl->head == NULL) {
        return SKIPLIST_ERR_INVALID;
    }

    x = sl->head;
    for (i = sl->level - 1; i >= 0; i--) {
        while ((next = x->forward[i]) != NULL &&
               sl->cmp(next->key, key, sl->user_ctx) < 0) {
            x = next;
        }
        update[i] = x;
    }

    next = x->forward[0];
    if (next != NULL && sl->cmp(next->key, key, sl->user_ctx) == 0) {
        if (!allow_update) {
            return SKIPLIST_EXISTS;
        }
        if (old_val_out != NULL) {
            *old_val_out = next->val;
        }
        next->val = val;
        return SKIPLIST_UPDATED;
    }

    lvl = sl_random_level(sl);
    node = sl_alloc_node(lvl, key, val);
    if (node == NULL) {
        return SKIPLIST_ERR_NOMEM;
    }

    if (lvl > sl->level) {
        for (i = sl->level; i < lvl; i++) {
            update[i] = sl->head;
        }
        sl->level = lvl;
    }

    for (i = 0; i < lvl; i++) {
        node->forward[i] = update[i]->forward[i];
        update[i]->forward[i] = node;
    }

    /* Maintain doubly-linked level-0 prev & tail pointers */
    node->prev = (update[0] == sl->head) ? NULL : update[0];
    if (node->forward[0] != NULL) {
        node->forward[0]->prev = node;
    } else {
        sl->tail = node;
    }

    sl->size++;
    return SKIPLIST_OK;
}

int EXPORT skiplist_insert(skiplist *sl, void *key, void *val)
{
    return sl_insert_internal(sl, key, val, 0, NULL);
}

int EXPORT skiplist_upsert(skiplist *sl, void *key, void *val, void **old_val_out)
{
    return sl_insert_internal(sl, key, val, 1, old_val_out);
}

static sl_node *sl_find_node(const skiplist *sl, const void *key)
{
    sl_node *x;
    sl_node *next;
    int i;

    if (sl == NULL || sl->head == NULL || sl->size == 0) {
        return NULL;
    }

    x = sl->head;
    for (i = sl->level - 1; i >= 0; i--) {
        while ((next = x->forward[i]) != NULL &&
               sl->cmp(next->key, key, sl->user_ctx) < 0) {
            x = next;
        }
    }

    next = x->forward[0];
    if (next != NULL && sl->cmp(next->key, key, sl->user_ctx) == 0) {
        return next;
    }
    return NULL;
}

int EXPORT skiplist_contains(const skiplist *sl, const void *key)
{
    return (sl_find_node(sl, key) != NULL) ? 1 : 0;
}

void EXPORT *skiplist_get(const skiplist *sl, const void *key)
{
    sl_node *n = sl_find_node(sl, key);
    return (n != NULL) ? n->val : NULL;
}

int EXPORT skiplist_lookup(const skiplist *sl, const void *key,
                           void **out_key, void **out_val)
{
    sl_node *n = sl_find_node(sl, key);
    if (n == NULL) {
        return 0;
    }
    if (out_key != NULL) {
        *out_key = n->key;
    }
    if (out_val != NULL) {
        *out_val = n->val;
    }
    return 1;
}

static int sl_unlink_key(skiplist *sl, const void *key,
                         int invoke_free, void **out_key, void **out_val)
{
    sl_node *update[SKIPLIST_MAX_LEVEL];
    sl_node *x;
    sl_node *next;
    sl_node *target;
    int i;

    if (sl == NULL || sl->head == NULL || sl->size == 0) {
        return 0;
    }

    x = sl->head;
    for (i = sl->level - 1; i >= 0; i--) {
        while ((next = x->forward[i]) != NULL &&
               sl->cmp(next->key, key, sl->user_ctx) < 0) {
            x = next;
        }
        update[i] = x;
    }

    target = x->forward[0];
    if (target == NULL || sl->cmp(target->key, key, sl->user_ctx) != 0) {
        return 0;
    }

    for (i = 0; i < sl->level; i++) {
        if (update[i]->forward[i] != target) {
            break;
        }
        update[i]->forward[i] = target->forward[i];
    }

    /* Update level-0 prev & tail pointers */
    if (target->forward[0] != NULL) {
        target->forward[0]->prev = target->prev;
    } else {
        sl->tail = target->prev;
    }

    while (sl->level > 1 && sl->head->forward[sl->level - 1] == NULL) {
        sl->level--;
    }

    sl->size--;

    if (out_key != NULL) {
        *out_key = target->key;
    }
    if (out_val != NULL) {
        *out_val = target->val;
    }
    if (invoke_free && sl->free_fn != NULL) {
        sl->free_fn(target->key, target->val, sl->user_ctx);
    }
    g_dg_alloc.free_fn(target);
    return 1;
}

int EXPORT skiplist_delete(skiplist *sl, const void *key)
{
    return sl_unlink_key(sl, key, 1, NULL, NULL);
}

int EXPORT skiplist_extract(skiplist *sl, const void *key,
                            void **out_key, void **out_val)
{
    return sl_unlink_key(sl, key, 0, out_key, out_val);
}

int EXPORT skiplist_pop_min(skiplist *sl, void **out_key, void **out_val)
{
    sl_node *first;
    int i;

    if (sl == NULL || sl->head == NULL || sl->size == 0) {
        return 0;
    }

    first = sl->head->forward[0];
    if (first == NULL) {
        return 0;
    }

    for (i = 0; i < first->level; i++) {
        sl->head->forward[i] = first->forward[i];
    }
    if (first->forward[0] != NULL) {
        first->forward[0]->prev = NULL;
    } else {
        sl->tail = NULL;
    }

    while (sl->level > 1 && sl->head->forward[sl->level - 1] == NULL) {
        sl->level--;
    }

    sl->size--;
    if (out_key != NULL) {
        *out_key = first->key;
    }
    if (out_val != NULL) {
        *out_val = first->val;
    }
    g_dg_alloc.free_fn(first);
    return 1;
}

int EXPORT skiplist_pop_max(skiplist *sl, void **out_key, void **out_val)
{
    if (sl == NULL || sl->tail == NULL) {
        return 0;
    }
    return sl_unlink_key(sl, sl->tail->key, 0, out_key, out_val);
}

size_t EXPORT skiplist_size(const skiplist *sl)
{
    return (sl != NULL) ? sl->size : 0;
}

int EXPORT skiplist_is_empty(const skiplist *sl)
{
    return (sl == NULL || sl->size == 0) ? 1 : 0;
}

int EXPORT skiplist_level(const skiplist *sl)
{
    return (sl != NULL) ? sl->level : 0;
}

/****************************************************************************
 * Ordered bounds, bidirectional cursors, & range iteration
 ****************************************************************************/
sl_node EXPORT *skiplist_first(const skiplist *sl)
{
    if (sl == NULL || sl->head == NULL) {
        return NULL;
    }
    return sl->head->forward[0];
}

sl_node EXPORT *skiplist_last(const skiplist *sl)
{
    return (sl != NULL) ? sl->tail : NULL;
}

sl_node EXPORT *skiplist_next(const sl_node *node)
{
    return (node != NULL) ? node->forward[0] : NULL;
}

sl_node EXPORT *skiplist_prev(const sl_node *node)
{
    return (node != NULL) ? node->prev : NULL;
}

void EXPORT *skiplist_node_key(const sl_node *node)
{
    return (node != NULL) ? node->key : NULL;
}

void EXPORT *skiplist_node_val(const sl_node *node)
{
    return (node != NULL) ? node->val : NULL;
}

sl_node EXPORT *skiplist_lower_bound(const skiplist *sl, const void *key)
{
    sl_node *x;
    sl_node *next;
    int i;

    if (sl == NULL || sl->head == NULL || sl->size == 0) {
        return NULL;
    }

    x = sl->head;
    for (i = sl->level - 1; i >= 0; i--) {
        while ((next = x->forward[i]) != NULL &&
               sl->cmp(next->key, key, sl->user_ctx) < 0) {
            x = next;
        }
    }
    return x->forward[0];
}

sl_node EXPORT *skiplist_upper_bound(const skiplist *sl, const void *key)
{
    sl_node *x;
    sl_node *next;
    int i;

    if (sl == NULL || sl->head == NULL || sl->size == 0) {
        return NULL;
    }

    x = sl->head;
    for (i = sl->level - 1; i >= 0; i--) {
        while ((next = x->forward[i]) != NULL &&
               sl->cmp(next->key, key, sl->user_ctx) <= 0) {
            x = next;
        }
    }
    return x->forward[0];
}

int EXPORT skiplist_foreach(const skiplist *sl, int descending,
                            skiplist_visit visit, void *user_ctx)
{
    sl_node *cur;

    if (sl == NULL || sl->head == NULL || visit == NULL) {
        return SKIPLIST_ERR_INVALID;
    }

    cur = descending ? sl->tail : sl->head->forward[0];
    while (cur != NULL) {
        int rc = visit(cur->key, cur->val, user_ctx);
        if (rc != 0) {
            return rc;
        }
        cur = descending ? cur->prev : cur->forward[0];
    }
    return 0;
}

int EXPORT skiplist_range(const skiplist *sl, const void *lo, const void *hi,
                          skiplist_visit visit, void *user_ctx)
{
    sl_node *cur;

    if (sl == NULL || sl->head == NULL || visit == NULL) {
        return SKIPLIST_ERR_INVALID;
    }
    if (lo != NULL && hi != NULL && sl->cmp(lo, hi, sl->user_ctx) > 0) {
        return 0;
    }

    cur = (lo != NULL) ? skiplist_lower_bound(sl, lo) : sl->head->forward[0];
    while (cur != NULL) {
        int rc;
        if (hi != NULL && sl->cmp(cur->key, hi, sl->user_ctx) > 0) {
            break;
        }
        rc = visit(cur->key, cur->val, user_ctx);
        if (rc != 0) {
            return rc;
        }
        cur = cur->forward[0];
    }
    return 0;
}
