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
 * @file avlset.c
 * @brief Ordered mathematical set implementation backed by @c avltree.
 */

#include "libdglib.h"
#include "avlset.h"
#include <stdlib.h>

typedef struct avlset_slot {
    void *elem;
} avlset_slot;

/* Internal AVL comparator shim: t->user_ctx always points to owning avlset */
static int avlset_slot_cmp(const void *a, const void *b, void *ctx)
{
    const avlset *s = (const avlset *)ctx;
    const avlset_slot *sa = (const avlset_slot *)a;
    const avlset_slot *sb = (const avlset_slot *)b;
    return s->cmp(sa->elem, sb->elem, s->user_ctx);
}

typedef struct avlset_clear_ctx {
    avlset *set;
    void   *user_ctx;
} avlset_clear_ctx;

/* Internal AVL destructor shim used by avlset_clear / avlset_kill */
static void avlset_slot_free(void *ptr, void *ctx)
{
    avlset_clear_ctx *cc = (avlset_clear_ctx *)ctx;
    avlset_slot *slot = (avlset_slot *)ptr;
    if (slot != NULL) {
        if (cc != NULL && cc->set != NULL && cc->set->free_fn != NULL) {
            cc->set->free_fn(slot->elem, cc->user_ctx);
        }
        avl_freenode(slot);
    }
}

/* Helper: allocate an avlset_slot and insert into s->tree (no duplicate check) */
static int avlset_insert_raw(avlset *s, void *elem)
{
    avlset_slot *slot;

    slot = (avlset_slot *)avl_newnode(sizeof(avlset_slot));
    if (slot == NULL) {
        return AVLSET_ERR_NOMEM;
    }
    slot->elem = elem;
    if (avl_insert(s->tree, slot) == NULL) {
        avl_freenode(slot);
        return AVLSET_EXISTS;
    }
    return AVLSET_OK;
}

/* Helper: copy elem using s->copy_fn (if set) and insert raw into s */
static int avlset_insert_copied(avlset *s, const void *elem)
{
    void *dup;
    int rc;

    if (s->copy_fn != NULL) {
        dup = s->copy_fn(elem, s->user_ctx);
        if (dup == NULL) {
            return AVLSET_ERR_NOMEM;
        }
    } else {
        dup = (void *)elem;
    }

    rc = avlset_insert_raw(s, dup);
    if (rc != AVLSET_OK && s->copy_fn != NULL && s->free_fn != NULL) {
        s->free_fn(dup, s->user_ctx);
    }
    return rc;
}

static avlset *avlset_make_like(const avlset *src)
{
    avlset *out;

    if (src == NULL || src->cmp == NULL) {
        return NULL;
    }
    out = avlset_init(src->cmp, src->copy_fn, src->free_fn);
    if (out != NULL) {
        out->user_ctx = src->user_ctx;
    }
    return out;
}

/****************************************************************************
 * Lifecycle & cloning
 ****************************************************************************/
avlset EXPORT *avlset_init(avlset_cmp cmp, avlset_copy copy_fn, avlset_free free_fn)
{
    avlset *s;

    if (cmp == NULL) {
        return NULL;
    }

    s = (avlset *)g_dg_alloc.malloc_fn(sizeof(avlset));
    if (s == NULL) {
        return NULL;
    }

    s->tree = avl_init(avlset_slot_cmp);
    if (s->tree == NULL) {
        g_dg_alloc.free_fn(s);
        return NULL;
    }

    s->cmp      = cmp;
    s->copy_fn  = copy_fn;
    s->free_fn  = free_fn;
    s->user_ctx = NULL;
    s->tree->user_ctx = s;
    return s;
}

void EXPORT avlset_clear(avlset *s, void *user_ctx)
{
    avlset_clear_ctx cc;

    if (s == NULL || s->tree == NULL) {
        return;
    }
    cc.set      = s;
    cc.user_ctx = (user_ctx != NULL) ? user_ctx : s->user_ctx;
    avl_clear(s->tree, avlset_slot_free, &cc);
}

void EXPORT avlset_kill(avlset *s, void *user_ctx)
{
    avlset_clear_ctx cc;

    if (s == NULL) {
        return;
    }
    if (s->tree != NULL) {
        cc.set      = s;
        cc.user_ctx = (user_ctx != NULL) ? user_ctx : s->user_ctx;
        avl_kill(s->tree, avlset_slot_free, &cc);
        s->tree = NULL;
    }
    g_dg_alloc.free_fn(s);
}

avlset EXPORT *avlset_clone(const avlset *s)
{
    avlset *out;
    avlset_slot *cur;

    out = avlset_make_like(s);
    if (out == NULL) {
        return NULL;
    }

    for (cur = (avlset_slot *)avl_getfirst(s->tree);
         cur != NULL;
         cur = (avlset_slot *)avl_getnext(cur)) {
        if (avlset_insert_copied(out, cur->elem) != AVLSET_OK) {
            avlset_kill(out, NULL);
            return NULL;
        }
    }
    return out;
}

/****************************************************************************
 * Membership, insertion, removal, & size
 ****************************************************************************/
int EXPORT avlset_add(avlset *s, void *elem)
{
    avlset_slot probe;

    if (s == NULL || s->tree == NULL) {
        return AVLSET_ERR_INVALID;
    }

    probe.elem = elem;
    if (avl_search(s->tree, &probe) != NULL) {
        return AVLSET_EXISTS;
    }
    return avlset_insert_raw(s, elem);
}

int EXPORT avlset_add_copy(avlset *s, const void *elem)
{
    avlset_slot probe;

    if (s == NULL || s->tree == NULL) {
        return AVLSET_ERR_INVALID;
    }

    probe.elem = (void *)elem;
    if (avl_search(s->tree, &probe) != NULL) {
        return AVLSET_EXISTS;
    }
    return avlset_insert_copied(s, elem);
}

int EXPORT avlset_contains(const avlset *s, const void *key)
{
    avlset_slot probe;

    if (s == NULL || s->tree == NULL) {
        return 0;
    }
    probe.elem = (void *)key;
    return (avl_search(s->tree, &probe) != NULL) ? 1 : 0;
}

void EXPORT *avlset_find(const avlset *s, const void *key)
{
    avlset_slot probe;
    avlset_slot *found;

    if (s == NULL || s->tree == NULL) {
        return NULL;
    }
    probe.elem = (void *)key;
    found = (avlset_slot *)avl_search(s->tree, &probe);
    return (found != NULL) ? found->elem : NULL;
}

int EXPORT avlset_remove(avlset *s, const void *key)
{
    avlset_slot probe;
    avlset_slot *removed;

    if (s == NULL || s->tree == NULL) {
        return 0;
    }
    probe.elem = (void *)key;
    removed = (avlset_slot *)avl_delete(s->tree, &probe);
    if (removed == NULL) {
        return 0;
    }
    if (s->free_fn != NULL) {
        s->free_fn(removed->elem, s->user_ctx);
    }
    avl_freenode(removed);
    return 1;
}

void EXPORT *avlset_extract(avlset *s, const void *key)
{
    avlset_slot probe;
    avlset_slot *removed;
    void *elem;

    if (s == NULL || s->tree == NULL) {
        return NULL;
    }
    probe.elem = (void *)key;
    removed = (avlset_slot *)avl_delete(s->tree, &probe);
    if (removed == NULL) {
        return NULL;
    }
    elem = removed->elem;
    avl_freenode(removed);
    return elem;
}

size_t EXPORT avlset_size(const avlset *s)
{
    if (s == NULL || s->tree == NULL) {
        return 0;
    }
    return avl_size(s->tree);
}

int EXPORT avlset_is_empty(const avlset *s)
{
    return (avlset_size(s) == 0) ? 1 : 0;
}

/****************************************************************************
 * Ordered queries, bounds, range iteration, & cursors
 ****************************************************************************/
void EXPORT *avlset_min(const avlset *s)
{
    avlset_slot *slot;
    if (s == NULL || s->tree == NULL) {
        return NULL;
    }
    slot = (avlset_slot *)avl_getfirst(s->tree);
    return (slot != NULL) ? slot->elem : NULL;
}

void EXPORT *avlset_max(const avlset *s)
{
    avlset_slot *slot;
    if (s == NULL || s->tree == NULL) {
        return NULL;
    }
    slot = (avlset_slot *)avl_getlast(s->tree);
    return (slot != NULL) ? slot->elem : NULL;
}

static avlset_slot *avlset_lower_bound_slot(const avlset *s, const void *key)
{
    avl_node *cur;
    avlset_slot *best;

    if (s == NULL || s->tree == NULL) {
        return NULL;
    }

    cur  = s->tree->root;
    best = NULL;
    while (cur != NULL) {
        avlset_slot *slot = (avlset_slot *)AVL_USERSPACE(cur);
        int c = s->cmp(slot->elem, key, s->user_ctx);
        if (c >= 0) {
            best = slot;
            cur = cur->left;
        } else {
            cur = cur->right;
        }
    }
    return best;
}

void EXPORT *avlset_lower_bound(const avlset *s, const void *key)
{
    avlset_slot *slot = avlset_lower_bound_slot(s, key);
    return (slot != NULL) ? slot->elem : NULL;
}

void EXPORT *avlset_upper_bound(const avlset *s, const void *key)
{
    avl_node *cur;
    avlset_slot *best;

    if (s == NULL || s->tree == NULL) {
        return NULL;
    }

    cur  = s->tree->root;
    best = NULL;
    while (cur != NULL) {
        avlset_slot *slot = (avlset_slot *)AVL_USERSPACE(cur);
        int c = s->cmp(slot->elem, key, s->user_ctx);
        if (c > 0) {
            best = slot;
            cur = cur->left;
        } else {
            cur = cur->right;
        }
    }
    return (best != NULL) ? best->elem : NULL;
}

int EXPORT avlset_first(const avlset *s, avlset_iter *it)
{
    if (it == NULL) {
        return 0;
    }
    if (s == NULL || s->tree == NULL) {
        it->slot = NULL;
        return 0;
    }
    it->slot = avl_getfirst(s->tree);
    return (it->slot != NULL) ? 1 : 0;
}

int EXPORT avlset_last(const avlset *s, avlset_iter *it)
{
    if (it == NULL) {
        return 0;
    }
    if (s == NULL || s->tree == NULL) {
        it->slot = NULL;
        return 0;
    }
    it->slot = avl_getlast(s->tree);
    return (it->slot != NULL) ? 1 : 0;
}

int EXPORT avlset_next(avlset_iter *it)
{
    if (it == NULL || it->slot == NULL) {
        return 0;
    }
    it->slot = avl_getnext(it->slot);
    return (it->slot != NULL) ? 1 : 0;
}

int EXPORT avlset_prev(avlset_iter *it)
{
    if (it == NULL || it->slot == NULL) {
        return 0;
    }
    it->slot = avl_getprev(it->slot);
    return (it->slot != NULL) ? 1 : 0;
}

void EXPORT *avlset_iter_get(const avlset_iter *it)
{
    if (it == NULL || it->slot == NULL) {
        return NULL;
    }
    return ((const avlset_slot *)it->slot)->elem;
}

typedef struct avlset_visit_wrap {
    avlset_visit fn;
    void        *user_ctx;
} avlset_visit_wrap;

static int avlset_visit_bridge(void *data, void *ctx)
{
    avlset_visit_wrap *w = (avlset_visit_wrap *)ctx;
    avlset_slot *slot = (avlset_slot *)data;
    return w->fn(slot->elem, w->user_ctx);
}

int EXPORT avlset_foreach(const avlset *s, int descending,
                          avlset_visit visit, void *user_ctx)
{
    avlset_visit_wrap w;

    if (s == NULL || s->tree == NULL || visit == NULL) {
        return AVLSET_ERR_INVALID;
    }
    w.fn       = visit;
    w.user_ctx = user_ctx;
    return avl_traverse(s->tree,
                        descending ? AVL_TRAVERSE_DESC : AVL_TRAVERSE_ASC,
                        avlset_visit_bridge, &w);
}

int EXPORT avlset_range(const avlset *s, const void *lo, const void *hi,
                        avlset_visit visit, void *user_ctx)
{
    avlset_slot *cur;

    if (s == NULL || s->tree == NULL || visit == NULL) {
        return AVLSET_ERR_INVALID;
    }
    if (lo != NULL && hi != NULL && s->cmp(lo, hi, s->user_ctx) > 0) {
        return 0;
    }

    if (lo != NULL) {
        cur = avlset_lower_bound_slot(s, lo);
    } else {
        cur = (avlset_slot *)avl_getfirst(s->tree);
    }

    while (cur != NULL) {
        int rc;
        if (hi != NULL && s->cmp(cur->elem, hi, s->user_ctx) > 0) {
            break;
        }
        rc = visit(cur->elem, user_ctx);
        if (rc != 0) {
            return rc;
        }
        cur = (avlset_slot *)avl_getnext(cur);
    }
    return 0;
}

/****************************************************************************
 * Mathematical set relations (O(|A| + |B|) sorted merge)
 ****************************************************************************/
int EXPORT avlset_equals(const avlset *a, const avlset *b)
{
    avlset_slot *pa;
    avlset_slot *pb;

    if (a == NULL || b == NULL || a->tree == NULL || b->tree == NULL) {
        return 0;
    }
    if (a == b) {
        return 1;
    }
    if (avl_size(a->tree) != avl_size(b->tree)) {
        return 0;
    }

    pa = (avlset_slot *)avl_getfirst(a->tree);
    pb = (avlset_slot *)avl_getfirst(b->tree);
    while (pa != NULL && pb != NULL) {
        if (a->cmp(pa->elem, pb->elem, a->user_ctx) != 0) {
            return 0;
        }
        pa = (avlset_slot *)avl_getnext(pa);
        pb = (avlset_slot *)avl_getnext(pb);
    }
    return (pa == NULL && pb == NULL) ? 1 : 0;
}

int EXPORT avlset_is_subset(const avlset *a, const avlset *b)
{
    avlset_slot *pa;
    avlset_slot *pb;

    if (a == NULL || b == NULL || a->tree == NULL || b->tree == NULL) {
        return 0;
    }
    if (a == b || avl_size(a->tree) == 0) {
        return 1;
    }
    if (avl_size(a->tree) > avl_size(b->tree)) {
        return 0;
    }

    pa = (avlset_slot *)avl_getfirst(a->tree);
    pb = (avlset_slot *)avl_getfirst(b->tree);
    while (pa != NULL && pb != NULL) {
        int c = a->cmp(pa->elem, pb->elem, a->user_ctx);
        if (c == 0) {
            pa = (avlset_slot *)avl_getnext(pa);
            pb = (avlset_slot *)avl_getnext(pb);
        } else if (c > 0) {
            pb = (avlset_slot *)avl_getnext(pb);
        } else {
            /* pa->elem < pb->elem => missing from b */
            return 0;
        }
    }
    return (pa == NULL) ? 1 : 0;
}

int EXPORT avlset_is_proper_subset(const avlset *a, const avlset *b)
{
    if (a == NULL || b == NULL || a->tree == NULL || b->tree == NULL) {
        return 0;
    }
    if (avl_size(a->tree) >= avl_size(b->tree)) {
        return 0;
    }
    return avlset_is_subset(a, b);
}

int EXPORT avlset_is_superset(const avlset *a, const avlset *b)
{
    return avlset_is_subset(b, a);
}

int EXPORT avlset_is_disjoint(const avlset *a, const avlset *b)
{
    avlset_slot *pa;
    avlset_slot *pb;

    if (a == NULL || b == NULL || a->tree == NULL || b->tree == NULL) {
        return 0;
    }
    if (avl_size(a->tree) == 0 || avl_size(b->tree) == 0) {
        return 1;
    }
    if (a == b) {
        return 0;
    }

    pa = (avlset_slot *)avl_getfirst(a->tree);
    pb = (avlset_slot *)avl_getfirst(b->tree);
    while (pa != NULL && pb != NULL) {
        int c = a->cmp(pa->elem, pb->elem, a->user_ctx);
        if (c == 0) {
            return 0;
        } else if (c < 0) {
            pa = (avlset_slot *)avl_getnext(pa);
        } else {
            pb = (avlset_slot *)avl_getnext(pb);
        }
    }
    return 1;
}

/****************************************************************************
 * Mathematical set algebra (returns newly allocated avlset)
 ****************************************************************************/
avlset EXPORT *avlset_union(const avlset *a, const avlset *b)
{
    avlset *out;
    avlset_slot *pa;
    avlset_slot *pb;

    if (a == NULL || b == NULL || a->tree == NULL || b->tree == NULL) {
        return NULL;
    }
    out = avlset_make_like(a);
    if (out == NULL) {
        return NULL;
    }

    pa = (avlset_slot *)avl_getfirst(a->tree);
    pb = (avlset_slot *)avl_getfirst(b->tree);
    while (pa != NULL && pb != NULL) {
        int c = a->cmp(pa->elem, pb->elem, a->user_ctx);
        if (c < 0) {
            if (avlset_insert_copied(out, pa->elem) != AVLSET_OK) {
                avlset_kill(out, NULL);
                return NULL;
            }
            pa = (avlset_slot *)avl_getnext(pa);
        } else if (c > 0) {
            if (avlset_insert_copied(out, pb->elem) != AVLSET_OK) {
                avlset_kill(out, NULL);
                return NULL;
            }
            pb = (avlset_slot *)avl_getnext(pb);
        } else {
            if (avlset_insert_copied(out, pa->elem) != AVLSET_OK) {
                avlset_kill(out, NULL);
                return NULL;
            }
            pa = (avlset_slot *)avl_getnext(pa);
            pb = (avlset_slot *)avl_getnext(pb);
        }
    }
    while (pa != NULL) {
        if (avlset_insert_copied(out, pa->elem) != AVLSET_OK) {
            avlset_kill(out, NULL);
            return NULL;
        }
        pa = (avlset_slot *)avl_getnext(pa);
    }
    while (pb != NULL) {
        if (avlset_insert_copied(out, pb->elem) != AVLSET_OK) {
            avlset_kill(out, NULL);
            return NULL;
        }
        pb = (avlset_slot *)avl_getnext(pb);
    }
    return out;
}

avlset EXPORT *avlset_intersection(const avlset *a, const avlset *b)
{
    avlset *out;
    avlset_slot *pa;
    avlset_slot *pb;

    if (a == NULL || b == NULL || a->tree == NULL || b->tree == NULL) {
        return NULL;
    }
    out = avlset_make_like(a);
    if (out == NULL) {
        return NULL;
    }

    pa = (avlset_slot *)avl_getfirst(a->tree);
    pb = (avlset_slot *)avl_getfirst(b->tree);
    while (pa != NULL && pb != NULL) {
        int c = a->cmp(pa->elem, pb->elem, a->user_ctx);
        if (c < 0) {
            pa = (avlset_slot *)avl_getnext(pa);
        } else if (c > 0) {
            pb = (avlset_slot *)avl_getnext(pb);
        } else {
            if (avlset_insert_copied(out, pa->elem) != AVLSET_OK) {
                avlset_kill(out, NULL);
                return NULL;
            }
            pa = (avlset_slot *)avl_getnext(pa);
            pb = (avlset_slot *)avl_getnext(pb);
        }
    }
    return out;
}

avlset EXPORT *avlset_difference(const avlset *a, const avlset *b)
{
    avlset *out;
    avlset_slot *pa;
    avlset_slot *pb;

    if (a == NULL || b == NULL || a->tree == NULL || b->tree == NULL) {
        return NULL;
    }
    out = avlset_make_like(a);
    if (out == NULL) {
        return NULL;
    }

    pa = (avlset_slot *)avl_getfirst(a->tree);
    pb = (avlset_slot *)avl_getfirst(b->tree);
    while (pa != NULL && pb != NULL) {
        int c = a->cmp(pa->elem, pb->elem, a->user_ctx);
        if (c < 0) {
            if (avlset_insert_copied(out, pa->elem) != AVLSET_OK) {
                avlset_kill(out, NULL);
                return NULL;
            }
            pa = (avlset_slot *)avl_getnext(pa);
        } else if (c > 0) {
            pb = (avlset_slot *)avl_getnext(pb);
        } else {
            pa = (avlset_slot *)avl_getnext(pa);
            pb = (avlset_slot *)avl_getnext(pb);
        }
    }
    while (pa != NULL) {
        if (avlset_insert_copied(out, pa->elem) != AVLSET_OK) {
            avlset_kill(out, NULL);
            return NULL;
        }
        pa = (avlset_slot *)avl_getnext(pa);
    }
    return out;
}

avlset EXPORT *avlset_sym_diff(const avlset *a, const avlset *b)
{
    avlset *out;
    avlset_slot *pa;
    avlset_slot *pb;

    if (a == NULL || b == NULL || a->tree == NULL || b->tree == NULL) {
        return NULL;
    }
    out = avlset_make_like(a);
    if (out == NULL) {
        return NULL;
    }

    pa = (avlset_slot *)avl_getfirst(a->tree);
    pb = (avlset_slot *)avl_getfirst(b->tree);
    while (pa != NULL && pb != NULL) {
        int c = a->cmp(pa->elem, pb->elem, a->user_ctx);
        if (c < 0) {
            if (avlset_insert_copied(out, pa->elem) != AVLSET_OK) {
                avlset_kill(out, NULL);
                return NULL;
            }
            pa = (avlset_slot *)avl_getnext(pa);
        } else if (c > 0) {
            if (avlset_insert_copied(out, pb->elem) != AVLSET_OK) {
                avlset_kill(out, NULL);
                return NULL;
            }
            pb = (avlset_slot *)avl_getnext(pb);
        } else {
            pa = (avlset_slot *)avl_getnext(pa);
            pb = (avlset_slot *)avl_getnext(pb);
        }
    }
    while (pa != NULL) {
        if (avlset_insert_copied(out, pa->elem) != AVLSET_OK) {
            avlset_kill(out, NULL);
            return NULL;
        }
        pa = (avlset_slot *)avl_getnext(pa);
    }
    while (pb != NULL) {
        if (avlset_insert_copied(out, pb->elem) != AVLSET_OK) {
            avlset_kill(out, NULL);
            return NULL;
        }
        pb = (avlset_slot *)avl_getnext(pb);
    }
    return out;
}

/****************************************************************************
 * In-place set mutation algebra
 ****************************************************************************/
int EXPORT avlset_update_union(avlset *dst, const avlset *src)
{
    avlset_slot *cur;

    if (dst == NULL || src == NULL || dst->tree == NULL || src->tree == NULL) {
        return AVLSET_ERR_INVALID;
    }
    if (dst == src) {
        return AVLSET_OK;
    }

    for (cur = (avlset_slot *)avl_getfirst(src->tree);
         cur != NULL;
         cur = (avlset_slot *)avl_getnext(cur)) {
        int rc = avlset_add_copy(dst, cur->elem);
        if (rc < 0) {
            return rc;
        }
    }
    return AVLSET_OK;
}

int EXPORT avlset_update_intersection(avlset *dst, const avlset *src)
{
    avlset_slot *pd;
    avlset_slot *ps;

    if (dst == NULL || src == NULL || dst->tree == NULL || src->tree == NULL) {
        return AVLSET_ERR_INVALID;
    }
    if (dst == src) {
        return AVLSET_OK;
    }

    pd = (avlset_slot *)avl_getfirst(dst->tree);
    ps = (avlset_slot *)avl_getfirst(src->tree);
    while (pd != NULL) {
        avlset_slot *next_d = (avlset_slot *)avl_getnext(pd);
        int keep = 0;

        while (ps != NULL) {
            int c = dst->cmp(pd->elem, ps->elem, dst->user_ctx);
            if (c == 0) {
                keep = 1;
                ps = (avlset_slot *)avl_getnext(ps);
                break;
            } else if (c > 0) {
                ps = (avlset_slot *)avl_getnext(ps);
            } else {
                break;
            }
        }

        if (!keep) {
            if (avl_remove(dst->tree, pd) != NULL) {
                if (dst->free_fn != NULL) {
                    dst->free_fn(pd->elem, dst->user_ctx);
                }
                avl_freenode(pd);
            }
        }
        pd = next_d;
    }
    return AVLSET_OK;
}

int EXPORT avlset_update_difference(avlset *dst, const avlset *src)
{
    avlset_slot *pd;
    avlset_slot *ps;

    if (dst == NULL || src == NULL || dst->tree == NULL || src->tree == NULL) {
        return AVLSET_ERR_INVALID;
    }
    if (dst == src) {
        avlset_clear(dst, NULL);
        return AVLSET_OK;
    }

    pd = (avlset_slot *)avl_getfirst(dst->tree);
    ps = (avlset_slot *)avl_getfirst(src->tree);
    while (pd != NULL && ps != NULL) {
        int c = dst->cmp(pd->elem, ps->elem, dst->user_ctx);
        if (c < 0) {
            pd = (avlset_slot *)avl_getnext(pd);
        } else if (c > 0) {
            ps = (avlset_slot *)avl_getnext(ps);
        } else {
            avlset_slot *next_d = (avlset_slot *)avl_getnext(pd);
            ps = (avlset_slot *)avl_getnext(ps);
            if (avl_remove(dst->tree, pd) != NULL) {
                if (dst->free_fn != NULL) {
                    dst->free_fn(pd->elem, dst->user_ctx);
                }
                avl_freenode(pd);
            }
            pd = next_d;
        }
    }
    return AVLSET_OK;
}
