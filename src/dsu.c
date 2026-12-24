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
 * @file dsu.c
 * @brief Disjoint-Set Union (Union-Find) implementation (strict ANSI C89).
 */

#include "libdglib.h"
#include "dsu.h"
#include <stdlib.h>
#include <string.h>

dsu EXPORT *dsu_init(size_t n)
{
    dsu *d;
    size_t i;

    d = (dsu *)g_dg_alloc.malloc_fn(sizeof(dsu));
    if (d == NULL) {
        return NULL;
    }

    d->parent     = NULL;
    d->sz         = NULL;
    d->count      = 0;
    d->capacity   = 0;
    d->components = 0;
    d->user_ctx   = NULL;

    if (n > 0) {
        if (n > ((size_t)-1) / sizeof(size_t)) {
            g_dg_alloc.free_fn(d);
            return NULL;
        }
        d->parent = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
        d->sz     = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
        if (d->parent == NULL || d->sz == NULL) {
            g_dg_alloc.free_fn(d->parent);
            g_dg_alloc.free_fn(d->sz);
            g_dg_alloc.free_fn(d);
            return NULL;
        }
        for (i = 0; i < n; i++) {
            d->parent[i] = i;
            d->sz[i]     = 1;
        }
        d->count      = n;
        d->capacity   = n;
        d->components = n;
    }
    return d;
}

dsu EXPORT *dsu_clone(const dsu *src)
{
    dsu *out;

    if (src == NULL) {
        return NULL;
    }

    out = (dsu *)g_dg_alloc.malloc_fn(sizeof(dsu));
    if (out == NULL) {
        return NULL;
    }

    out->parent     = NULL;
    out->sz         = NULL;
    out->count      = src->count;
    out->capacity   = src->count;
    out->components = src->components;
    out->user_ctx   = src->user_ctx;

    if (src->count > 0) {
        out->parent = (size_t *)g_dg_alloc.malloc_fn(src->count * sizeof(size_t));
        out->sz     = (size_t *)g_dg_alloc.malloc_fn(src->count * sizeof(size_t));
        if (out->parent == NULL || out->sz == NULL) {
            g_dg_alloc.free_fn(out->parent);
            g_dg_alloc.free_fn(out->sz);
            g_dg_alloc.free_fn(out);
            return NULL;
        }
        memcpy(out->parent, src->parent, src->count * sizeof(size_t));
        memcpy(out->sz,     src->sz,     src->count * sizeof(size_t));
    }
    return out;
}

void EXPORT dsu_reset(dsu *d)
{
    size_t i;

    if (d == NULL) {
        return;
    }
    for (i = 0; i < d->count; i++) {
        d->parent[i] = i;
        d->sz[i]     = 1;
    }
    d->components = d->count;
}

void EXPORT dsu_kill(dsu *d)
{
    if (d == NULL) {
        return;
    }
    g_dg_alloc.free_fn(d->parent);
    g_dg_alloc.free_fn(d->sz);
    g_dg_alloc.free_fn(d);
}

int EXPORT dsu_reserve(dsu *d, size_t min_cap)
{
    size_t new_cap;
    size_t *new_parent;
    size_t *new_sz;

    if (d == NULL) {
        return -1;
    }
    if (min_cap <= d->capacity) {
        return 0;
    }

    new_cap = (d->capacity == 0) ? 16 : d->capacity;
    while (new_cap < min_cap) {
        if (new_cap > (((size_t)-1) / sizeof(size_t)) / 2) {
            new_cap = min_cap;
            break;
        }
        new_cap *= 2;
    }
    if (new_cap > ((size_t)-1) / sizeof(size_t)) {
        return -1;
    }

    new_parent = (size_t *)g_dg_alloc.malloc_fn(new_cap * sizeof(size_t));
    new_sz     = (size_t *)g_dg_alloc.malloc_fn(new_cap * sizeof(size_t));
    if (new_parent == NULL || new_sz == NULL) {
        g_dg_alloc.free_fn(new_parent);
        g_dg_alloc.free_fn(new_sz);
        return -1;
    }

    if (d->count > 0) {
        memcpy(new_parent, d->parent, d->count * sizeof(size_t));
        memcpy(new_sz,     d->sz,     d->count * sizeof(size_t));
    }
    g_dg_alloc.free_fn(d->parent);
    g_dg_alloc.free_fn(d->sz);
    d->parent   = new_parent;
    d->sz       = new_sz;
    d->capacity = new_cap;
    return 0;
}

size_t EXPORT dsu_make_set(dsu *d)
{
    size_t idx;

    if (d == NULL) {
        return DSU_NPOS;
    }
    if (d->count >= d->capacity) {
        if (dsu_reserve(d, d->count + 1) != 0) {
            return DSU_NPOS;
        }
    }
    idx = d->count++;
    d->parent[idx] = idx;
    d->sz[idx]     = 1;
    d->components++;
    return idx;
}

size_t EXPORT dsu_find(dsu *d, size_t x)
{
    if (d == NULL || x >= d->count) {
        return DSU_NPOS;
    }
    /* Iterative path halving: zero recursion, O(alpha(n)) amortized */
    while (d->parent[x] != x) {
        d->parent[x] = d->parent[d->parent[x]];
        x = d->parent[x];
    }
    return x;
}

int EXPORT dsu_union(dsu *d, size_t a, size_t b)
{
    size_t ra;
    size_t rb;

    if (d == NULL || a >= d->count || b >= d->count) {
        return -1;
    }
    ra = dsu_find(d, a);
    rb = dsu_find(d, b);
    if (ra == rb) {
        return 0;
    }

    /* Union by size: attach smaller tree under larger root */
    if (d->sz[ra] < d->sz[rb]) {
        size_t tmp = ra;
        ra = rb;
        rb = tmp;
    }
    d->parent[rb] = ra;
    d->sz[ra]    += d->sz[rb];
    d->components--;
    return 1;
}

int EXPORT dsu_connected(dsu *d, size_t a, size_t b)
{
    size_t ra;
    size_t rb;

    if (d == NULL || a >= d->count || b >= d->count) {
        return 0;
    }
    ra = dsu_find(d, a);
    rb = dsu_find(d, b);
    return (ra != DSU_NPOS && ra == rb) ? 1 : 0;
}

size_t EXPORT dsu_set_size(dsu *d, size_t x)
{
    size_t r;

    if (d == NULL || x >= d->count) {
        return 0;
    }
    r = dsu_find(d, x);
    return (r != DSU_NPOS) ? d->sz[r] : 0;
}

size_t EXPORT dsu_count(const dsu *d)
{
    return (d != NULL) ? d->count : 0;
}

size_t EXPORT dsu_components(const dsu *d)
{
    return (d != NULL) ? d->components : 0;
}

int EXPORT dsu_foreach_root(const dsu *d, dsu_root_visit visit, void *user_ctx)
{
    size_t i;

    if (d == NULL || visit == NULL) {
        return -1;
    }
    for (i = 0; i < d->count; i++) {
        if (d->parent[i] == i) {
            int rc = visit(i, d->sz[i], user_ctx);
            if (rc != 0) {
                return rc;
            }
        }
    }
    return 0;
}
