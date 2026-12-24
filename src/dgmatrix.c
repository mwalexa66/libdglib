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
 * Poolable 2D and 3D Dense/Sparse Matrix & Linear Algebra Implementation
 ******************************************************************************/

/**
 * @file dgmatrix.c
 * @brief Implementation of the poolable 2D and 3D dense/sparse matrix containers.
 */

#include "libdglib.h"
#include "dgmatrix.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DG_MAT_POOL_MIN_CAP    16
#define DG_MAT_POOL_TIERS      8    /* 16, 32, 64, 128, 256, 512, 1024, 2048 */
#define DG_MAT_HDR_SLAB_BLOCKS 16

/* =========================================================================
 * Tiered Slab Memory Pool (parray-style, backed directly by g_dg_alloc)
 * ========================================================================= */

typedef struct mat_pool_slot {
    struct mat_pool_slot *next;
} mat_pool_slot;

typedef struct mat_pool_chunk {
    struct mat_pool_chunk *next;
    size_t capacity;
    size_t used;
} mat_pool_chunk;

typedef union mat_align_u {
    void *ptr_val;
    mat_pool_slot *slot_val;
    size_t size_val;
    long long_val;
    double double_val;
    void (*fn_val)(void);
} mat_align_u;

#define MAT_CHUNK_HDR_SIZE \
    ((sizeof(mat_pool_chunk) + (sizeof(mat_align_u) - 1)) & ~(sizeof(mat_align_u) - 1))

#define MAT_CHUNK_DATA(c) ((unsigned char *)(c) + MAT_CHUNK_HDR_SIZE)

typedef struct mat_slab_pool {
    mat_pool_chunk *chunks;
    mat_pool_chunk *tail_chunk;
    mat_pool_chunk *alloc_chunk;
    mat_pool_slot  *free_list;
    size_t stride;
    size_t blocks_per_chunk;
    int initialized;
} mat_slab_pool;

static mat_slab_pool g_mat2d_hdr_pool;
static mat_slab_pool g_mat3d_hdr_pool;
static mat_slab_pool g_dbl_pools[DG_MAT_POOL_TIERS];
static mat_slab_pool g_key_pools[DG_MAT_POOL_TIERS];

static int mat_tier_for_cap(size_t cap)
{
    size_t tier_cap;
    int tier;

    tier_cap = DG_MAT_POOL_MIN_CAP;
    for (tier = 0; tier < DG_MAT_POOL_TIERS; tier++) {
        if (cap <= tier_cap) {
            return tier;
        }
        tier_cap <<= 1;
    }
    return -1;
}

static size_t mat_cap_for_tier(int tier)
{
    return (size_t)DG_MAT_POOL_MIN_CAP << tier;
}

static size_t mat_blocks_for_tier(int tier)
{
    if (tier <= 3) {
        return 8;
    }
    if (tier <= 5) {
        return 4;
    }
    return 2;
}

static void mat_slab_ensure(mat_slab_pool *p, size_t stride, size_t blocks)
{
    if (!p->initialized) {
        size_t align = sizeof(mat_align_u);
        if (stride < sizeof(mat_pool_slot)) {
            stride = sizeof(mat_pool_slot);
        }
        stride = (stride + (align - 1)) & ~(align - 1);
        p->chunks           = NULL;
        p->tail_chunk       = NULL;
        p->alloc_chunk      = NULL;
        p->free_list        = NULL;
        p->stride           = stride;
        p->blocks_per_chunk = blocks;
        p->initialized      = 1;
    }
}

static mat_pool_chunk *mat_slab_new_chunk(size_t stride, size_t blocks)
{
    mat_pool_chunk *chunk;

    if (stride == 0 || blocks == 0 ||
        blocks > ((size_t)-1 - MAT_CHUNK_HDR_SIZE) / stride) {
        return NULL;
    }

    chunk = (mat_pool_chunk *)g_dg_alloc.malloc_fn(MAT_CHUNK_HDR_SIZE + (blocks * stride));
    if (chunk != NULL) {
        chunk->next     = NULL;
        chunk->capacity = blocks;
        chunk->used     = 0;
    }
    return chunk;
}

static void *mat_slab_alloc(mat_slab_pool *p)
{
    mat_pool_slot *slot;
    mat_pool_chunk *chunk;
    void *ptr;

    if (p->free_list != NULL) {
        slot = p->free_list;
        p->free_list = slot->next;
        slot->next = NULL;
        return (void *)slot;
    }

    chunk = p->alloc_chunk;
    while (chunk != NULL && chunk->used == chunk->capacity) {
        chunk = chunk->next;
    }

    if (chunk == NULL) {
        chunk = mat_slab_new_chunk(p->stride, p->blocks_per_chunk);
        if (chunk == NULL) {
            return NULL;
        }
        if (p->tail_chunk != NULL) {
            p->tail_chunk->next = chunk;
        } else {
            p->chunks = chunk;
        }
        p->tail_chunk = chunk;
    }

    p->alloc_chunk = chunk;
    ptr = MAT_CHUNK_DATA(chunk) + (chunk->used * p->stride);
    chunk->used++;
    return ptr;
}

static void mat_slab_free(mat_slab_pool *p, void *ptr)
{
    mat_pool_slot *slot;

    if (ptr == NULL || !p->initialized) {
        return;
    }
    slot = (mat_pool_slot *)ptr;
    slot->next = p->free_list;
    p->free_list = slot;
}

static void mat_slab_shutdown(mat_slab_pool *p)
{
    mat_pool_chunk *c;
    mat_pool_chunk *next;

    if (!p->initialized) {
        return;
    }
    c = p->chunks;
    while (c != NULL) {
        next = c->next;
        g_dg_alloc.free_fn(c);
        c = next;
    }
    p->chunks      = NULL;
    p->tail_chunk  = NULL;
    p->alloc_chunk = NULL;
    p->free_list   = NULL;
    p->initialized = 0;
}

void EXPORT dg_matrix_pool_shutdown(void)
{
    int i;
    mat_slab_shutdown(&g_mat2d_hdr_pool);
    mat_slab_shutdown(&g_mat3d_hdr_pool);
    for (i = 0; i < DG_MAT_POOL_TIERS; i++) {
        mat_slab_shutdown(&g_dbl_pools[i]);
        mat_slab_shutdown(&g_key_pools[i]);
    }
}

/* Buffer allocation / deallocation helpers (pool-aware) */
static double *mat_alloc_dbl(size_t count, int use_pool, size_t *out_cap, int *out_pooled)
{
    int tier;
    double *buf;

    if (count == 0) {
        *out_cap = 0;
        *out_pooled = 0;
        return NULL;
    }
    if (use_pool) {
        tier = mat_tier_for_cap(count);
        if (tier >= 0) {
            size_t tcap = mat_cap_for_tier(tier);
            mat_slab_ensure(&g_dbl_pools[tier], tcap * sizeof(double), mat_blocks_for_tier(tier));
            buf = (double *)mat_slab_alloc(&g_dbl_pools[tier]);
            if (buf != NULL) {
                *out_cap = tcap;
                *out_pooled = 1;
                return buf;
            }
        }
    }
    if (count > ((size_t)-1) / sizeof(double)) {
        return NULL;
    }
    buf = (double *)g_dg_alloc.malloc_fn(count * sizeof(double));
    if (buf != NULL) {
        *out_cap = count;
        *out_pooled = 0;
    }
    return buf;
}

static void mat_free_dbl(double *buf, size_t cap, int pooled)
{
    int tier;
    if (buf == NULL) {
        return;
    }
    if (pooled) {
        tier = mat_tier_for_cap(cap);
        if (tier >= 0) {
            mat_slab_free(&g_dbl_pools[tier], buf);
            return;
        }
    }
    g_dg_alloc.free_fn(buf);
}

static size_t *mat_alloc_keys(size_t count, int use_pool, size_t *out_cap, int *out_pooled)
{
    int tier;
    size_t *buf;

    if (count == 0) {
        *out_cap = 0;
        *out_pooled = 0;
        return NULL;
    }
    if (use_pool) {
        tier = mat_tier_for_cap(count);
        if (tier >= 0) {
            size_t tcap = mat_cap_for_tier(tier);
            mat_slab_ensure(&g_key_pools[tier], tcap * sizeof(size_t), mat_blocks_for_tier(tier));
            buf = (size_t *)mat_slab_alloc(&g_key_pools[tier]);
            if (buf != NULL) {
                *out_cap = tcap;
                *out_pooled = 1;
                return buf;
            }
        }
    }
    if (count > ((size_t)-1) / sizeof(size_t)) {
        return NULL;
    }
    buf = (size_t *)g_dg_alloc.malloc_fn(count * sizeof(size_t));
    if (buf != NULL) {
        *out_cap = count;
        *out_pooled = 0;
    }
    return buf;
}

static void mat_free_keys(size_t *buf, size_t cap, int pooled)
{
    int tier;
    if (buf == NULL) {
        return;
    }
    if (pooled) {
        tier = mat_tier_for_cap(cap);
        if (tier >= 0) {
            mat_slab_free(&g_key_pools[tier], buf);
            return;
        }
    }
    g_dg_alloc.free_fn(buf);
}

/* =========================================================================
 * Core Math & Iterative Binary Search Helpers
 * ========================================================================= */

static double mat_norm_eps(double eps)
{
    return (eps < 0.0) ? 0.0 : eps;
}

static int mat_mul_overflow(size_t a, size_t b, size_t *out)
{
    if (a != 0 && b > ((size_t)-1) / a) {
        return 1;
    }
    *out = a * b;
    return 0;
}

/* Iterative lower-bound binary search on sorted linear keys[0..n-1] */
static size_t mat_bsearch_key(const size_t *keys, size_t n, size_t target, int *found)
{
    size_t lo;
    size_t hi;
    size_t mid;

    lo = 0;
    hi = n;
    while (lo < hi) {
        mid = lo + ((hi - lo) >> 1);
        if (keys[mid] < target) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (found != NULL) {
        *found = (lo < n && keys[lo] == target) ? 1 : 0;
    }
    return lo;
}

/* Grow sparse key/val parallel arrays cleanly (pool-aware) */
static int mat_sparse_ensure_cap(size_t **keys_p, double **vals_p,
                                 size_t nnz, size_t *cap_p,
                                 int pool_mode, int *buf_pooled_p,
                                 size_t need)
{
    size_t new_cap;
    size_t k_cap;
    size_t v_cap;
    int k_pooled;
    int v_pooled;
    size_t *new_keys;
    double *new_vals;

    if (need <= *cap_p) {
        return DG_MAT_OK;
    }

    new_cap = (*cap_p == 0) ? DG_MAT_POOL_MIN_CAP : (*cap_p);
    while (new_cap < need) {
        if (new_cap > ((size_t)-1) >> 1) {
            new_cap = need;
            break;
        }
        new_cap <<= 1;
    }

    k_cap = 0;
    v_cap = 0;
    k_pooled = 0;
    v_pooled = 0;
    new_keys = mat_alloc_keys(new_cap, pool_mode, &k_cap, &k_pooled);
    new_vals = mat_alloc_dbl(new_cap, pool_mode, &v_cap, &v_pooled);
    if (new_keys == NULL || new_vals == NULL) {
        mat_free_keys(new_keys, k_cap, k_pooled);
        mat_free_dbl(new_vals, v_cap, v_pooled);
        return DG_MAT_ERR_NOMEM;
    }

    if (nnz > 0 && *keys_p != NULL && *vals_p != NULL) {
        memcpy(new_keys, *keys_p, nnz * sizeof(size_t));
        memcpy(new_vals, *vals_p, nnz * sizeof(double));
    }

    mat_free_keys(*keys_p, *cap_p, *buf_pooled_p);
    mat_free_dbl(*vals_p, *cap_p, *buf_pooled_p);

    *keys_p       = new_keys;
    *vals_p       = new_vals;
    *cap_p        = (k_cap < v_cap) ? k_cap : v_cap;
    *buf_pooled_p = (k_pooled && v_pooled) ? 1 : 0;
    return DG_MAT_OK;
}

static int mat_sparse_set_raw(size_t **keys_p, double **vals_p,
                              size_t *nnz_p, size_t *cap_p,
                              int pool_mode, int *buf_pooled_p,
                              size_t key, double val)
{
    int found;
    size_t idx;

    idx = mat_bsearch_key(*keys_p, *nnz_p, key, &found);
    if (val == 0.0) {
        if (found) {
            if (idx + 1 < *nnz_p) {
                memmove(&(*keys_p)[idx], &(*keys_p)[idx + 1], (*nnz_p - idx - 1) * sizeof(size_t));
                memmove(&(*vals_p)[idx], &(*vals_p)[idx + 1], (*nnz_p - idx - 1) * sizeof(double));
            }
            (*nnz_p)--;
        }
        return DG_MAT_OK;
    }

    if (found) {
        (*vals_p)[idx] = val;
        return DG_MAT_OK;
    }

    if (mat_sparse_ensure_cap(keys_p, vals_p, *nnz_p, cap_p,
                              pool_mode, buf_pooled_p, *nnz_p + 1) != DG_MAT_OK) {
        return DG_MAT_ERR_NOMEM;
    }

    if (idx < *nnz_p) {
        memmove(&(*keys_p)[idx + 1], &(*keys_p)[idx], (*nnz_p - idx) * sizeof(size_t));
        memmove(&(*vals_p)[idx + 1], &(*vals_p)[idx], (*nnz_p - idx) * sizeof(double));
    }
    (*keys_p)[idx] = key;
    (*vals_p)[idx] = val;
    (*nnz_p)++;
    return DG_MAT_OK;
}

static double mat_sparse_get_raw(const size_t *keys, const double *vals,
                                 size_t nnz, size_t key)
{
    int found;
    size_t idx;
    if (nnz == 0 || keys == NULL || vals == NULL) {
        return 0.0;
    }
    idx = mat_bsearch_key(keys, nnz, key, &found);
    return found ? vals[idx] : 0.0;
}

/* =========================================================================
 * 2D Matrix: Core Lifecycle & Pooling
 * ========================================================================= */

static dg_mat2d *mat2d_alloc_internal(size_t rows, size_t cols,
                                      dg_mat_storage storage, int pooled)
{
    dg_mat2d *m;
    size_t total;
    size_t cap;
    int buf_pooled;

    if (rows == 0 || cols == 0) {
        return NULL;
    }
    if (mat_mul_overflow(rows, cols, &total)) {
        return NULL;
    }

    if (pooled) {
        mat_slab_ensure(&g_mat2d_hdr_pool, sizeof(dg_mat2d), DG_MAT_HDR_SLAB_BLOCKS);
        m = (dg_mat2d *)mat_slab_alloc(&g_mat2d_hdr_pool);
    } else {
        m = (dg_mat2d *)g_dg_alloc.malloc_fn(sizeof(dg_mat2d));
    }
    if (m == NULL) {
        return NULL;
    }

    m->rows       = rows;
    m->cols       = cols;
    m->storage    = (storage == DG_MAT_SPARSE) ? DG_MAT_SPARSE : DG_MAT_DENSE;
    m->data       = NULL;
    m->data_cap   = 0;
    m->sp_keys    = NULL;
    m->sp_vals    = NULL;
    m->sp_nnz     = 0;
    m->sp_cap     = 0;
    m->pool_mode  = pooled ? 1 : 0;
    m->hdr_pooled = pooled ? 1 : 0;
    m->buf_pooled = 0;

    if (m->storage == DG_MAT_DENSE) {
        cap = 0;
        buf_pooled = 0;
        m->data = mat_alloc_dbl(total, m->pool_mode, &cap, &buf_pooled);
        if (m->data == NULL) {
            if (m->hdr_pooled) {
                mat_slab_free(&g_mat2d_hdr_pool, m);
            } else {
                g_dg_alloc.free_fn(m);
            }
            return NULL;
        }
        memset(m->data, 0, total * sizeof(double));
        m->data_cap   = cap;
        m->buf_pooled = buf_pooled;
    }

    return m;
}

dg_mat2d EXPORT *dg_mat2d_init(size_t rows, size_t cols, dg_mat_storage storage)
{
    return mat2d_alloc_internal(rows, cols, storage, 0);
}

dg_mat2d EXPORT *dg_mat2d_init_pooled(size_t rows, size_t cols, dg_mat_storage storage)
{
    return mat2d_alloc_internal(rows, cols, storage, 1);
}

int EXPORT dg_mat2d_use_pool(dg_mat2d *m, int use_pool)
{
    int want;

    if (m == NULL) {
        return DG_MAT_ERR;
    }
    want = use_pool ? 1 : 0;
    if (m->pool_mode == want) {
        return DG_MAT_OK;
    }

    if (m->storage == DG_MAT_DENSE && m->data != NULL) {
        size_t total = m->rows * m->cols;
        size_t new_cap = 0;
        int new_pooled = 0;
        double *new_data = mat_alloc_dbl(total, want, &new_cap, &new_pooled);
        if (new_data == NULL) {
            return DG_MAT_ERR_NOMEM;
        }
        memcpy(new_data, m->data, total * sizeof(double));
        mat_free_dbl(m->data, m->data_cap, m->buf_pooled);
        m->data       = new_data;
        m->data_cap   = new_cap;
        m->buf_pooled = new_pooled;
    } else if (m->storage == DG_MAT_SPARSE && m->sp_cap > 0) {
        size_t need = (m->sp_nnz > 0) ? m->sp_nnz : DG_MAT_POOL_MIN_CAP;
        size_t k_cap = 0;
        size_t v_cap = 0;
        int k_pooled = 0;
        int v_pooled = 0;
        size_t *nk = mat_alloc_keys(need, want, &k_cap, &k_pooled);
        double *nv = mat_alloc_dbl(need, want, &v_cap, &v_pooled);
        if (nk == NULL || nv == NULL) {
            mat_free_keys(nk, k_cap, k_pooled);
            mat_free_dbl(nv, v_cap, v_pooled);
            return DG_MAT_ERR_NOMEM;
        }
        if (m->sp_nnz > 0) {
            memcpy(nk, m->sp_keys, m->sp_nnz * sizeof(size_t));
            memcpy(nv, m->sp_vals, m->sp_nnz * sizeof(double));
        }
        mat_free_keys(m->sp_keys, m->sp_cap, m->buf_pooled);
        mat_free_dbl(m->sp_vals, m->sp_cap, m->buf_pooled);
        m->sp_keys    = nk;
        m->sp_vals    = nv;
        m->sp_cap     = (k_cap < v_cap) ? k_cap : v_cap;
        m->buf_pooled = (k_pooled && v_pooled) ? 1 : 0;
    }

    m->pool_mode = want;
    return DG_MAT_OK;
}

int EXPORT dg_mat2d_is_pooled(const dg_mat2d *m)
{
    return (m != NULL && m->pool_mode) ? 1 : 0;
}

void EXPORT dg_mat2d_kill(dg_mat2d *m)
{
    if (m == NULL) {
        return;
    }
    if (m->data != NULL) {
        mat_free_dbl(m->data, m->data_cap, m->buf_pooled);
    }
    if (m->sp_keys != NULL) {
        mat_free_keys(m->sp_keys, m->sp_cap, m->buf_pooled);
    }
    if (m->sp_vals != NULL) {
        mat_free_dbl(m->sp_vals, m->sp_cap, m->buf_pooled);
    }
    if (m->hdr_pooled) {
        mat_slab_free(&g_mat2d_hdr_pool, m);
    } else {
        g_dg_alloc.free_fn(m);
    }
}

dg_mat2d EXPORT *dg_mat2d_clone(const dg_mat2d *src)
{
    dg_mat2d *dst;
    size_t total;

    if (src == NULL) {
        return NULL;
    }
    dst = mat2d_alloc_internal(src->rows, src->cols, src->storage, src->pool_mode);
    if (dst == NULL) {
        return NULL;
    }
    if (src->storage == DG_MAT_DENSE) {
        total = src->rows * src->cols;
        memcpy(dst->data, src->data, total * sizeof(double));
    } else if (src->sp_nnz > 0) {
        if (mat_sparse_ensure_cap(&dst->sp_keys, &dst->sp_vals, 0, &dst->sp_cap,
                                  dst->pool_mode, &dst->buf_pooled, src->sp_nnz) != DG_MAT_OK) {
            dg_mat2d_kill(dst);
            return NULL;
        }
        memcpy(dst->sp_keys, src->sp_keys, src->sp_nnz * sizeof(size_t));
        memcpy(dst->sp_vals, src->sp_vals, src->sp_nnz * sizeof(double));
        dst->sp_nnz = src->sp_nnz;
    }
    return dst;
}

dg_mat2d EXPORT *dg_mat2d_from_array(size_t rows, size_t cols, const double *values,
                                     dg_mat_storage storage, int pooled)
{
    dg_mat2d *m;
    size_t total;
    size_t i;

    m = mat2d_alloc_internal(rows, cols, storage, pooled);
    if (m == NULL || values == NULL) {
        return m;
    }
    total = rows * cols;
    if (m->storage == DG_MAT_DENSE) {
        memcpy(m->data, values, total * sizeof(double));
    } else {
        size_t nnz = 0;
        for (i = 0; i < total; i++) {
            if (values[i] != 0.0) {
                nnz++;
            }
        }
        if (nnz > 0) {
            size_t pos = 0;
            if (mat_sparse_ensure_cap(&m->sp_keys, &m->sp_vals, 0, &m->sp_cap,
                                      m->pool_mode, &m->buf_pooled, nnz) != DG_MAT_OK) {
                dg_mat2d_kill(m);
                return NULL;
            }
            for (i = 0; i < total; i++) {
                if (values[i] != 0.0) {
                    m->sp_keys[pos] = i;
                    m->sp_vals[pos] = values[i];
                    pos++;
                }
            }
            m->sp_nnz = nnz;
        }
    }
    return m;
}

/* =========================================================================
 * 2D Matrix: Specialized Kind Constructors
 * ========================================================================= */

dg_mat2d EXPORT *dg_mat2d_null(size_t rows, size_t cols, dg_mat_storage storage, int pooled)
{
    return mat2d_alloc_internal(rows, cols, storage, pooled);
}

dg_mat2d EXPORT *dg_mat2d_identity(size_t n, dg_mat_storage storage, int pooled)
{
    return dg_mat2d_scalar(n, 1.0, storage, pooled);
}

dg_mat2d EXPORT *dg_mat2d_scalar(size_t n, double value, dg_mat_storage storage, int pooled)
{
    dg_mat2d *m;
    size_t i;

    m = mat2d_alloc_internal(n, n, storage, pooled);
    if (m == NULL || value == 0.0) {
        return m;
    }
    if (m->storage == DG_MAT_DENSE) {
        for (i = 0; i < n; i++) {
            m->data[i * n + i] = value;
        }
    } else {
        if (mat_sparse_ensure_cap(&m->sp_keys, &m->sp_vals, 0, &m->sp_cap,
                                  m->pool_mode, &m->buf_pooled, n) != DG_MAT_OK) {
            dg_mat2d_kill(m);
            return NULL;
        }
        for (i = 0; i < n; i++) {
            m->sp_keys[i] = i * n + i;
            m->sp_vals[i] = value;
        }
        m->sp_nnz = n;
    }
    return m;
}

dg_mat2d EXPORT *dg_mat2d_diagonal(const double *diag_vals, size_t n,
                                   dg_mat_storage storage, int pooled)
{
    dg_mat2d *m;
    size_t i;

    if (diag_vals == NULL || n == 0) {
        return NULL;
    }
    m = mat2d_alloc_internal(n, n, storage, pooled);
    if (m == NULL) {
        return NULL;
    }
    if (m->storage == DG_MAT_DENSE) {
        for (i = 0; i < n; i++) {
            m->data[i * n + i] = diag_vals[i];
        }
    } else {
        size_t nnz = 0;
        for (i = 0; i < n; i++) {
            if (diag_vals[i] != 0.0) {
                nnz++;
            }
        }
        if (nnz > 0) {
            size_t pos = 0;
            if (mat_sparse_ensure_cap(&m->sp_keys, &m->sp_vals, 0, &m->sp_cap,
                                      m->pool_mode, &m->buf_pooled, nnz) != DG_MAT_OK) {
                dg_mat2d_kill(m);
                return NULL;
            }
            for (i = 0; i < n; i++) {
                if (diag_vals[i] != 0.0) {
                    m->sp_keys[pos] = i * n + i;
                    m->sp_vals[pos] = diag_vals[i];
                    pos++;
                }
            }
            m->sp_nnz = nnz;
        }
    }
    return m;
}

dg_mat2d EXPORT *dg_mat2d_upper_tri(size_t rows, size_t cols, const double *values,
                                    dg_mat_storage storage, int pooled)
{
    dg_mat2d *m;
    size_t r;
    size_t c;

    m = mat2d_alloc_internal(rows, cols, storage, pooled);
    if (m == NULL || values == NULL) {
        return m;
    }
    for (r = 0; r < rows; r++) {
        for (c = r; c < cols; c++) {
            double v = values[r * cols + c];
            if (v != 0.0) {
                if (dg_mat2d_set(m, r, c, v) != DG_MAT_OK) {
                    dg_mat2d_kill(m);
                    return NULL;
                }
            }
        }
    }
    return m;
}

dg_mat2d EXPORT *dg_mat2d_lower_tri(size_t rows, size_t cols, const double *values,
                                    dg_mat_storage storage, int pooled)
{
    dg_mat2d *m;
    size_t r;
    size_t c;
    size_t clim;

    m = mat2d_alloc_internal(rows, cols, storage, pooled);
    if (m == NULL || values == NULL) {
        return m;
    }
    for (r = 0; r < rows; r++) {
        clim = (r + 1 < cols) ? (r + 1) : cols;
        for (c = 0; c < clim; c++) {
            double v = values[r * cols + c];
            if (v != 0.0) {
                if (dg_mat2d_set(m, r, c, v) != DG_MAT_OK) {
                    dg_mat2d_kill(m);
                    return NULL;
                }
            }
        }
    }
    return m;
}

dg_mat2d EXPORT *dg_mat2d_symmetric(size_t n, const double *values, int from_upper,
                                    dg_mat_storage storage, int pooled)
{
    dg_mat2d *m;
    size_t r;
    size_t c;

    m = mat2d_alloc_internal(n, n, storage, pooled);
    if (m == NULL || values == NULL) {
        return m;
    }
    for (r = 0; r < n; r++) {
        for (c = r; c < n; c++) {
            double v = from_upper ? values[r * n + c] : values[c * n + r];
            if (v != 0.0) {
                if (dg_mat2d_set(m, r, c, v) != DG_MAT_OK ||
                    (r != c && dg_mat2d_set(m, c, r, v) != DG_MAT_OK)) {
                    dg_mat2d_kill(m);
                    return NULL;
                }
            }
        }
    }
    return m;
}

dg_mat2d EXPORT *dg_mat2d_antisymmetric(size_t n, const double *values, int from_upper,
                                        dg_mat_storage storage, int pooled)
{
    dg_mat2d *m;
    size_t r;
    size_t c;

    m = mat2d_alloc_internal(n, n, storage, pooled);
    if (m == NULL || values == NULL) {
        return m;
    }
    for (r = 0; r < n; r++) {
        for (c = r + 1; c < n; c++) {
            double v = from_upper ? values[r * n + c] : -values[c * n + r];
            if (v != 0.0) {
                if (dg_mat2d_set(m, r, c, v) != DG_MAT_OK ||
                    dg_mat2d_set(m, c, r, -v) != DG_MAT_OK) {
                    dg_mat2d_kill(m);
                    return NULL;
                }
            }
        }
    }
    return m;
}

/* =========================================================================
 * 2D Matrix: Accessors, Conversions, & Binary Search
 * ========================================================================= */

size_t EXPORT dg_mat2d_rows(const dg_mat2d *m) { return (m != NULL) ? m->rows : 0; }
size_t EXPORT dg_mat2d_cols(const dg_mat2d *m) { return (m != NULL) ? m->cols : 0; }
int EXPORT dg_mat2d_is_sparse(const dg_mat2d *m) { return (m != NULL && m->storage == DG_MAT_SPARSE) ? 1 : 0; }
int EXPORT dg_mat2d_is_dense(const dg_mat2d *m)  { return (m != NULL && m->storage == DG_MAT_DENSE) ? 1 : 0; }

const double EXPORT *dg_mat2d_data(const dg_mat2d *m)
{
    return (m != NULL && m->storage == DG_MAT_DENSE) ? m->data : NULL;
}

size_t EXPORT dg_mat2d_nnz(const dg_mat2d *m)
{
    size_t i;
    size_t total;
    size_t cnt;

    if (m == NULL) {
        return 0;
    }
    if (m->storage == DG_MAT_SPARSE) {
        return m->sp_nnz;
    }
    total = m->rows * m->cols;
    cnt = 0;
    for (i = 0; i < total; i++) {
        if (m->data[i] != 0.0) {
            cnt++;
        }
    }
    return cnt;
}

double EXPORT dg_mat2d_density(const dg_mat2d *m)
{
    size_t total;
    if (m == NULL || m->rows == 0 || m->cols == 0) {
        return 0.0;
    }
    total = m->rows * m->cols;
    return (double)dg_mat2d_nnz(m) / (double)total;
}

double EXPORT dg_mat2d_get(const dg_mat2d *m, size_t row, size_t col)
{
    if (m == NULL || row >= m->rows || col >= m->cols) {
        return 0.0;
    }
    if (m->storage == DG_MAT_DENSE) {
        return m->data[row * m->cols + col];
    }
    return mat_sparse_get_raw(m->sp_keys, m->sp_vals, m->sp_nnz, row * m->cols + col);
}

int EXPORT dg_mat2d_set(dg_mat2d *m, size_t row, size_t col, double val)
{
    if (m == NULL || row >= m->rows || col >= m->cols) {
        return DG_MAT_ERR;
    }
    if (m->storage == DG_MAT_DENSE) {
        m->data[row * m->cols + col] = val;
        return DG_MAT_OK;
    }
    return mat_sparse_set_raw(&m->sp_keys, &m->sp_vals, &m->sp_nnz, &m->sp_cap,
                              m->pool_mode, &m->buf_pooled, row * m->cols + col, val);
}

void EXPORT dg_mat2d_clear(dg_mat2d *m)
{
    if (m == NULL) {
        return;
    }
    if (m->storage == DG_MAT_DENSE) {
        memset(m->data, 0, m->rows * m->cols * sizeof(double));
    } else {
        m->sp_nnz = 0;
    }
}

int EXPORT dg_mat2d_fill(dg_mat2d *m, double val)
{
    size_t total;
    size_t i;

    if (m == NULL) {
        return DG_MAT_ERR;
    }
    if (val == 0.0) {
        dg_mat2d_clear(m);
        return DG_MAT_OK;
    }
    total = m->rows * m->cols;
    if (m->storage == DG_MAT_DENSE) {
        for (i = 0; i < total; i++) {
            m->data[i] = val;
        }
        return DG_MAT_OK;
    }
    if (mat_sparse_ensure_cap(&m->sp_keys, &m->sp_vals, 0, &m->sp_cap,
                              m->pool_mode, &m->buf_pooled, total) != DG_MAT_OK) {
        return DG_MAT_ERR_NOMEM;
    }
    for (i = 0; i < total; i++) {
        m->sp_keys[i] = i;
        m->sp_vals[i] = val;
    }
    m->sp_nnz = total;
    return DG_MAT_OK;
}

dg_mat2d EXPORT *dg_mat2d_to_sparse(const dg_mat2d *m, double eps)
{
    dg_mat2d *out;
    size_t i;
    size_t nnz;
    size_t pos;

    if (m == NULL) {
        return NULL;
    }
    eps = mat_norm_eps(eps);
    out = mat2d_alloc_internal(m->rows, m->cols, DG_MAT_SPARSE, m->pool_mode);
    if (out == NULL) {
        return NULL;
    }

    if (m->storage == DG_MAT_DENSE) {
        size_t total = m->rows * m->cols;
        nnz = 0;
        for (i = 0; i < total; i++) {
            if (fabs(m->data[i]) > eps) {
                nnz++;
            }
        }
        if (nnz > 0) {
            if (mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals, 0, &out->sp_cap,
                                      out->pool_mode, &out->buf_pooled, nnz) != DG_MAT_OK) {
                dg_mat2d_kill(out);
                return NULL;
            }
            pos = 0;
            for (i = 0; i < total; i++) {
                if (fabs(m->data[i]) > eps) {
                    out->sp_keys[pos] = i;
                    out->sp_vals[pos] = m->data[i];
                    pos++;
                }
            }
            out->sp_nnz = nnz;
        }
    } else {
        nnz = 0;
        for (i = 0; i < m->sp_nnz; i++) {
            if (fabs(m->sp_vals[i]) > eps) {
                nnz++;
            }
        }
        if (nnz > 0) {
            if (mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals, 0, &out->sp_cap,
                                      out->pool_mode, &out->buf_pooled, nnz) != DG_MAT_OK) {
                dg_mat2d_kill(out);
                return NULL;
            }
            pos = 0;
            for (i = 0; i < m->sp_nnz; i++) {
                if (fabs(m->sp_vals[i]) > eps) {
                    out->sp_keys[pos] = m->sp_keys[i];
                    out->sp_vals[pos] = m->sp_vals[i];
                    pos++;
                }
            }
            out->sp_nnz = nnz;
        }
    }
    return out;
}

dg_mat2d EXPORT *dg_mat2d_to_dense(const dg_mat2d *m)
{
    dg_mat2d *out;
    size_t i;

    if (m == NULL) {
        return NULL;
    }
    if (m->storage == DG_MAT_DENSE) {
        return dg_mat2d_clone(m);
    }
    out = mat2d_alloc_internal(m->rows, m->cols, DG_MAT_DENSE, m->pool_mode);
    if (out == NULL) {
        return NULL;
    }
    for (i = 0; i < m->sp_nnz; i++) {
        out->data[m->sp_keys[i]] = m->sp_vals[i];
    }
    return out;
}

int EXPORT dg_mat2d_bsearch_row(const dg_mat2d *m, size_t row, double target,
                                double eps, size_t *out_col)
{
    size_t lo;
    size_t hi;
    size_t mid;

    if (m == NULL || row >= m->rows) {
        return 0;
    }
    eps = mat_norm_eps(eps);

    if (m->storage == DG_MAT_DENSE) {
        const double *rptr = m->data + (row * m->cols);
        lo = 0;
        hi = m->cols;
        while (lo < hi) {
            double v;
            mid = lo + ((hi - lo) >> 1);
            v = rptr[mid];
            if (fabs(v - target) <= eps) {
                if (out_col != NULL) {
                    *out_col = mid;
                }
                return 1;
            }
            if (v < target) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        return 0;
    } else {
        /* Sparse sorted row: locate row slice [row_start .. row_end) via binary search */
        size_t base_key = row * m->cols;
        size_t end_key  = base_key + m->cols;
        size_t s_lo = mat_bsearch_key(m->sp_keys, m->sp_nnz, base_key, NULL);
        size_t s_hi = mat_bsearch_key(m->sp_keys, m->sp_nnz, end_key, NULL);

        /* Binary search among stored non-zero entries in this row */
        lo = s_lo;
        hi = s_hi;
        while (lo < hi) {
            double v;
            mid = lo + ((hi - lo) >> 1);
            v = m->sp_vals[mid];
            if (fabs(v - target) <= eps) {
                if (out_col != NULL) {
                    *out_col = m->sp_keys[mid] - base_key;
                }
                return 1;
            }
            if (v < target) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }

        /* If searching for zero (within eps), check if any implicit zero column exists */
        if (fabs(target) <= eps && (s_hi - s_lo) < m->cols) {
            size_t c = 0;
            size_t k = s_lo;
            /* Binary search first missing key in [base_key .. end_key-1] */
            size_t cl = 0;
            size_t ch = m->cols;
            while (cl < ch) {
                size_t cm = cl + ((ch - cl) >> 1);
                if (s_lo + cm < s_hi && m->sp_keys[s_lo + cm] == base_key + cm) {
                    cl = cm + 1;
                } else {
                    ch = cm;
                }
            }
            c = cl;
            (void)k;
            if (c < m->cols) {
                if (out_col != NULL) {
                    *out_col = c;
                }
                return 1;
            }
        }
        return 0;
    }
}

/* =========================================================================
 * 2D Matrix: Internal Partial-Pivoting LU Engine
 * ========================================================================= */

/*
 * Performs in-place partial-pivoting LU on dense n x n matrix `lu`.
 * Sets *out_sign (+1 or -1) and *out_min_pivot.
 * Returns 1 if non-singular (all pivots > eps), 0 if singular.
 */
static int mat_lu_factor(double *lu, size_t *perm, size_t n, double eps,
                         int *out_sign, double *out_min_pivot)
{
    size_t i;
    size_t j;
    size_t k;
    int sign = 1;
    double min_piv = -1.0;

    for (i = 0; i < n; i++) {
        perm[i] = i;
    }

    for (k = 0; k < n; k++) {
        size_t piv_row = k;
        double max_val = fabs(lu[k * n + k]);
        double piv_val;

        for (i = k + 1; i < n; i++) {
            double v = fabs(lu[i * n + k]);
            if (v > max_val) {
                max_val = v;
                piv_row = i;
            }
        }

        if (min_piv < 0.0 || max_val < min_piv) {
            min_piv = max_val;
        }
        if (max_val <= eps) {
            if (out_sign != NULL) *out_sign = sign;
            if (out_min_pivot != NULL) *out_min_pivot = max_val;
            return 0;
        }

        if (piv_row != k) {
            size_t tmp_p;
            for (j = 0; j < n; j++) {
                double tmp = lu[k * n + j];
                lu[k * n + j] = lu[piv_row * n + j];
                lu[piv_row * n + j] = tmp;
            }
            tmp_p = perm[k];
            perm[k] = perm[piv_row];
            perm[piv_row] = tmp_p;
            sign = -sign;
        }

        piv_val = lu[k * n + k];
        for (i = k + 1; i < n; i++) {
            double factor = lu[i * n + k] / piv_val;
            lu[i * n + k] = factor;
            if (factor != 0.0) {
                double *row_i = lu + (i * n);
                const double *row_k = lu + (k * n);
                for (j = k + 1; j < n; j++) {
                    row_i[j] -= factor * row_k[j];
                }
            }
        }
    }

    if (out_sign != NULL) *out_sign = sign;
    if (out_min_pivot != NULL) *out_min_pivot = (min_piv < 0.0) ? 0.0 : min_piv;
    return 1;
}

static void mat_lu_solve_vec(const double *lu, const size_t *perm, size_t n,
                             const double *b, double *x)
{
    size_t i;
    size_t j;

    /* Forward substitution L*y = P*b (unit diagonal in L) */
    for (i = 0; i < n; i++) {
        double sum = b[perm[i]];
        const double *row_i = lu + (i * n);
        for (j = 0; j < i; j++) {
            sum -= row_i[j] * x[j];
        }
        x[i] = sum;
    }

    /* Backward substitution U*x = y */
    i = n;
    while (i > 0) {
        double sum;
        const double *row_i;
        i--;
        sum = x[i];
        row_i = lu + (i * n);
        for (j = i + 1; j < n; j++) {
            sum -= row_i[j] * x[j];
        }
        x[i] = sum / row_i[i];
    }
}

static double *mat2d_extract_dense_copy(const dg_mat2d *m)
{
    size_t total = m->rows * m->cols;
    double *buf;
    size_t i;

    if (total > ((size_t)-1) / sizeof(double)) {
        return NULL;
    }
    buf = (double *)g_dg_alloc.malloc_fn(total * sizeof(double));
    if (buf == NULL) {
        return NULL;
    }
    if (m->storage == DG_MAT_DENSE) {
        memcpy(buf, m->data, total * sizeof(double));
    } else {
        memset(buf, 0, total * sizeof(double));
        for (i = 0; i < m->sp_nnz; i++) {
            buf[m->sp_keys[i]] = m->sp_vals[i];
        }
    }
    return buf;
}

/* =========================================================================
 * 2D Matrix: Kind Predicates & Complete Classifier
 * ========================================================================= */

int EXPORT dg_mat2d_is_square(const dg_mat2d *m)
{
    return (m != NULL && m->rows == m->cols) ? 1 : 0;
}

int EXPORT dg_mat2d_is_null(const dg_mat2d *m, double eps)
{
    size_t i;
    size_t total;

    if (m == NULL) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    if (m->storage == DG_MAT_SPARSE) {
        for (i = 0; i < m->sp_nnz; i++) {
            if (fabs(m->sp_vals[i]) > eps) {
                return 0;
            }
        }
        return 1;
    }
    total = m->rows * m->cols;
    for (i = 0; i < total; i++) {
        if (fabs(m->data[i]) > eps) {
            return 0;
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_diagonal(const dg_mat2d *m, double eps)
{
    size_t r;
    size_t c;
    size_t i;

    if (m == NULL || m->rows != m->cols) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    if (m->storage == DG_MAT_SPARSE) {
        for (i = 0; i < m->sp_nnz; i++) {
            r = m->sp_keys[i] / m->cols;
            c = m->sp_keys[i] % m->cols;
            if (r != c && fabs(m->sp_vals[i]) > eps) {
                return 0;
            }
        }
        return 1;
    }
    for (r = 0; r < m->rows; r++) {
        const double *rptr = m->data + (r * m->cols);
        for (c = 0; c < m->cols; c++) {
            if (r != c && fabs(rptr[c]) > eps) {
                return 0;
            }
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_scalar(const dg_mat2d *m, double eps)
{
    double d0;
    size_t i;

    if (!dg_mat2d_is_diagonal(m, eps)) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    d0 = dg_mat2d_get(m, 0, 0);
    for (i = 1; i < m->rows; i++) {
        if (fabs(dg_mat2d_get(m, i, i) - d0) > eps) {
            return 0;
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_identity(const dg_mat2d *m, double eps)
{
    size_t i;

    if (!dg_mat2d_is_diagonal(m, eps)) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    for (i = 0; i < m->rows; i++) {
        if (fabs(dg_mat2d_get(m, i, i) - 1.0) > eps) {
            return 0;
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_upper_tri(const dg_mat2d *m, double eps)
{
    size_t r;
    size_t c;
    size_t i;

    if (m == NULL) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    if (m->storage == DG_MAT_SPARSE) {
        for (i = 0; i < m->sp_nnz; i++) {
            r = m->sp_keys[i] / m->cols;
            c = m->sp_keys[i] % m->cols;
            if (r > c && fabs(m->sp_vals[i]) > eps) {
                return 0;
            }
        }
        return 1;
    }
    for (r = 1; r < m->rows; r++) {
        size_t clim = (r < m->cols) ? r : m->cols;
        const double *rptr = m->data + (r * m->cols);
        for (c = 0; c < clim; c++) {
            if (fabs(rptr[c]) > eps) {
                return 0;
            }
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_lower_tri(const dg_mat2d *m, double eps)
{
    size_t r;
    size_t c;
    size_t i;

    if (m == NULL) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    if (m->storage == DG_MAT_SPARSE) {
        for (i = 0; i < m->sp_nnz; i++) {
            r = m->sp_keys[i] / m->cols;
            c = m->sp_keys[i] % m->cols;
            if (r < c && fabs(m->sp_vals[i]) > eps) {
                return 0;
            }
        }
        return 1;
    }
    for (r = 0; r < m->rows; r++) {
        const double *rptr = m->data + (r * m->cols);
        for (c = r + 1; c < m->cols; c++) {
            if (fabs(rptr[c]) > eps) {
                return 0;
            }
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_staircase(const dg_mat2d *m, double eps)
{
    int seen_zero_row = 0;
    int has_prev_piv = 0;
    size_t prev_piv = 0;
    size_t r;
    size_t c;

    if (m == NULL) {
        return 0;
    }
    eps = mat_norm_eps(eps);

    if (m->storage == DG_MAT_SPARSE) {
        size_t idx = 0;
        for (r = 0; r < m->rows; r++) {
            size_t row_end = (r + 1) * m->cols;
            int found_piv = 0;
            size_t piv_col = 0;

            while (idx < m->sp_nnz && m->sp_keys[idx] < row_end) {
                if (!found_piv && fabs(m->sp_vals[idx]) > eps) {
                    found_piv = 1;
                    piv_col = m->sp_keys[idx] - (r * m->cols);
                }
                idx++;
            }
            if (!found_piv) {
                seen_zero_row = 1;
            } else {
                if (seen_zero_row) {
                    return 0;
                }
                if (has_prev_piv && piv_col <= prev_piv) {
                    return 0;
                }
                prev_piv = piv_col;
                has_prev_piv = 1;
            }
        }
        return 1;
    }

    for (r = 0; r < m->rows; r++) {
        const double *rptr = m->data + (r * m->cols);
        int found_piv = 0;
        size_t piv_col = 0;

        for (c = 0; c < m->cols; c++) {
            if (fabs(rptr[c]) > eps) {
                found_piv = 1;
                piv_col = c;
                break;
            }
        }
        if (!found_piv) {
            seen_zero_row = 1;
        } else {
            if (seen_zero_row) {
                return 0;
            }
            if (has_prev_piv && piv_col <= prev_piv) {
                return 0;
            }
            prev_piv = piv_col;
            has_prev_piv = 1;
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_symmetric(const dg_mat2d *m, double eps)
{
    size_t r;
    size_t c;
    size_t i;

    if (m == NULL || m->rows != m->cols) {
        return 0;
    }
    eps = mat_norm_eps(eps);

    if (m->storage == DG_MAT_SPARSE) {
        size_t n = m->cols;
        for (i = 0; i < m->sp_nnz; i++) {
            double v = m->sp_vals[i];
            r = m->sp_keys[i] / n;
            c = m->sp_keys[i] % n;
            if (r != c) {
                double tv = mat_sparse_get_raw(m->sp_keys, m->sp_vals, m->sp_nnz, c * n + r);
                if (fabs(v - tv) > eps) {
                    return 0;
                }
            }
        }
        return 1;
    }

    for (r = 0; r < m->rows; r++) {
        for (c = r + 1; c < m->cols; c++) {
            if (fabs(m->data[r * m->cols + c] - m->data[c * m->cols + r]) > eps) {
                return 0;
            }
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_antisymmetric(const dg_mat2d *m, double eps)
{
    size_t r;
    size_t c;
    size_t i;

    if (m == NULL || m->rows != m->cols) {
        return 0;
    }
    eps = mat_norm_eps(eps);

    if (m->storage == DG_MAT_SPARSE) {
        size_t n = m->cols;
        for (i = 0; i < m->sp_nnz; i++) {
            double v = m->sp_vals[i];
            r = m->sp_keys[i] / n;
            c = m->sp_keys[i] % n;
            if (r == c) {
                if (fabs(v) > eps) {
                    return 0;
                }
            } else {
                double tv = mat_sparse_get_raw(m->sp_keys, m->sp_vals, m->sp_nnz, c * n + r);
                if (fabs(v + tv) > eps) {
                    return 0;
                }
            }
        }
        return 1;
    }

    for (r = 0; r < m->rows; r++) {
        if (fabs(m->data[r * m->cols + r]) > eps) {
            return 0;
        }
        for (c = r + 1; c < m->cols; c++) {
            if (fabs(m->data[r * m->cols + c] + m->data[c * m->cols + r]) > eps) {
                return 0;
            }
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_transpose_of(const dg_mat2d *a, const dg_mat2d *b, double eps)
{
    size_t r;
    size_t c;
    size_t i;

    if (a == NULL || b == NULL) {
        return 0;
    }
    if (a->rows != b->cols || a->cols != b->rows) {
        return 0;
    }
    eps = mat_norm_eps(eps);

    if (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_SPARSE) {
        for (i = 0; i < a->sp_nnz; i++) {
            r = a->sp_keys[i] / a->cols;
            c = a->sp_keys[i] % a->cols;
            if (fabs(a->sp_vals[i] - dg_mat2d_get(b, c, r)) > eps) {
                return 0;
            }
        }
        for (i = 0; i < b->sp_nnz; i++) {
            r = b->sp_keys[i] / b->cols;
            c = b->sp_keys[i] % b->cols;
            if (fabs(b->sp_vals[i] - dg_mat2d_get(a, c, r)) > eps) {
                return 0;
            }
        }
        return 1;
    }

    for (r = 0; r < a->rows; r++) {
        for (c = 0; c < a->cols; c++) {
            if (fabs(dg_mat2d_get(a, r, c) - dg_mat2d_get(b, c, r)) > eps) {
                return 0;
            }
        }
    }
    return 1;
}

int EXPORT dg_mat2d_is_invertible(const dg_mat2d *m, double eps)
{
    size_t n;
    size_t i;
    double *lu;
    size_t *perm;
    int ok;

    if (m == NULL || m->rows != m->cols) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    n = m->rows;

    /* O(n) fast-path for upper or lower triangular (covers diagonal/scalar/identity) */
    if (dg_mat2d_is_upper_tri(m, eps) || dg_mat2d_is_lower_tri(m, eps)) {
        for (i = 0; i < n; i++) {
            if (fabs(dg_mat2d_get(m, i, i)) <= eps) {
                return 0;
            }
        }
        return 1;
    }

    lu = mat2d_extract_dense_copy(m);
    perm = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
    if (lu == NULL || perm == NULL) {
        g_dg_alloc.free_fn(lu);
        g_dg_alloc.free_fn(perm);
        return 0;
    }

    ok = mat_lu_factor(lu, perm, n, eps, NULL, NULL);
    g_dg_alloc.free_fn(lu);
    g_dg_alloc.free_fn(perm);
    return ok;
}

unsigned int EXPORT dg_mat2d_classify(const dg_mat2d *m, double eps)
{
    unsigned int flags = DG_MAT_KIND_NONE;
    int is_sq;
    int is_up;
    int is_lo;

    if (m == NULL) {
        return DG_MAT_KIND_NONE;
    }
    eps = mat_norm_eps(eps);

    flags |= (m->storage == DG_MAT_SPARSE) ? DG_MAT_KIND_SPARSE : DG_MAT_KIND_DENSE;
    is_sq = (m->rows == m->cols) ? 1 : 0;
    if (is_sq) {
        flags |= DG_MAT_KIND_SQUARE;
    }
    if (dg_mat2d_is_null(m, eps)) {
        flags |= DG_MAT_KIND_NULL;
    }

    is_up = dg_mat2d_is_upper_tri(m, eps);
    is_lo = dg_mat2d_is_lower_tri(m, eps);
    if (is_up) {
        flags |= DG_MAT_KIND_UPPER_TRI;
    }
    if (is_lo) {
        flags |= DG_MAT_KIND_LOWER_TRI;
    }
    if (dg_mat2d_is_staircase(m, eps)) {
        flags |= DG_MAT_KIND_STAIRCASE;
    }

    if (is_sq) {
        if (is_up && is_lo) {
            flags |= DG_MAT_KIND_DIAGONAL;
            if (dg_mat2d_is_scalar(m, eps)) {
                flags |= DG_MAT_KIND_SCALAR;
                if (fabs(dg_mat2d_get(m, 0, 0) - 1.0) <= eps) {
                    flags |= DG_MAT_KIND_IDENTITY;
                }
            }
        }
        if (dg_mat2d_is_symmetric(m, eps)) {
            flags |= DG_MAT_KIND_SYMMETRIC;
        }
        if (dg_mat2d_is_antisymmetric(m, eps)) {
            flags |= DG_MAT_KIND_ANTISYMMETRIC;
        }
        if (!(flags & DG_MAT_KIND_NULL) && dg_mat2d_is_invertible(m, eps)) {
            flags |= DG_MAT_KIND_INVERTIBLE;
        }
    }

    return flags;
}

/* =========================================================================
 * 2D Matrix: Linear Algebra Operations
 * ========================================================================= */

static dg_mat2d *mat2d_add_sub_impl(const dg_mat2d *a, const dg_mat2d *b, double sign)
{
    dg_mat2d *out;
    size_t i;
    size_t j;
    size_t total;

    if (a == NULL || b == NULL || a->rows != b->rows || a->cols != b->cols) {
        return NULL;
    }

    if (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_SPARSE) {
        out = mat2d_alloc_internal(a->rows, a->cols, DG_MAT_SPARSE, a->pool_mode);
        if (out == NULL) {
            return NULL;
        }
        if (a->sp_nnz + b->sp_nnz > 0) {
            if (mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals, 0, &out->sp_cap,
                                      out->pool_mode, &out->buf_pooled,
                                      a->sp_nnz + b->sp_nnz) != DG_MAT_OK) {
                dg_mat2d_kill(out);
                return NULL;
            }
        }
        /* O(nnz_a + nnz_b) sorted merge */
        i = 0;
        j = 0;
        while (i < a->sp_nnz && j < b->sp_nnz) {
            if (a->sp_keys[i] < b->sp_keys[j]) {
                out->sp_keys[out->sp_nnz] = a->sp_keys[i];
                out->sp_vals[out->sp_nnz] = a->sp_vals[i];
                out->sp_nnz++;
                i++;
            } else if (b->sp_keys[j] < a->sp_keys[i]) {
                out->sp_keys[out->sp_nnz] = b->sp_keys[j];
                out->sp_vals[out->sp_nnz] = sign * b->sp_vals[j];
                out->sp_nnz++;
                j++;
            } else {
                double v = a->sp_vals[i] + sign * b->sp_vals[j];
                if (v != 0.0) {
                    out->sp_keys[out->sp_nnz] = a->sp_keys[i];
                    out->sp_vals[out->sp_nnz] = v;
                    out->sp_nnz++;
                }
                i++;
                j++;
            }
        }
        while (i < a->sp_nnz) {
            out->sp_keys[out->sp_nnz] = a->sp_keys[i];
            out->sp_vals[out->sp_nnz] = a->sp_vals[i];
            out->sp_nnz++;
            i++;
        }
        while (j < b->sp_nnz) {
            out->sp_keys[out->sp_nnz] = b->sp_keys[j];
            out->sp_vals[out->sp_nnz] = sign * b->sp_vals[j];
            out->sp_nnz++;
            j++;
        }
        return out;
    }

    out = mat2d_alloc_internal(a->rows, a->cols, DG_MAT_DENSE, a->pool_mode);
    if (out == NULL) {
        return NULL;
    }
    total = a->rows * a->cols;
    if (a->storage == DG_MAT_DENSE && b->storage == DG_MAT_DENSE) {
        for (i = 0; i < total; i++) {
            out->data[i] = a->data[i] + sign * b->data[i];
        }
    } else {
        if (a->storage == DG_MAT_DENSE) {
            memcpy(out->data, a->data, total * sizeof(double));
        } else {
            for (i = 0; i < a->sp_nnz; i++) {
                out->data[a->sp_keys[i]] = a->sp_vals[i];
            }
        }
        if (b->storage == DG_MAT_DENSE) {
            for (i = 0; i < total; i++) {
                out->data[i] += sign * b->data[i];
            }
        } else {
            for (i = 0; i < b->sp_nnz; i++) {
                out->data[b->sp_keys[i]] += sign * b->sp_vals[i];
            }
        }
    }
    return out;
}

dg_mat2d EXPORT *dg_mat2d_add(const dg_mat2d *a, const dg_mat2d *b)
{
    return mat2d_add_sub_impl(a, b, 1.0);
}

dg_mat2d EXPORT *dg_mat2d_sub(const dg_mat2d *a, const dg_mat2d *b)
{
    return mat2d_add_sub_impl(a, b, -1.0);
}

void EXPORT dg_mat2d_scale_inplace(dg_mat2d *m, double s)
{
    size_t i;
    size_t total;

    if (m == NULL) {
        return;
    }
    if (s == 0.0) {
        dg_mat2d_clear(m);
        return;
    }
    if (m->storage == DG_MAT_DENSE) {
        total = m->rows * m->cols;
        for (i = 0; i < total; i++) {
            m->data[i] *= s;
        }
    } else {
        for (i = 0; i < m->sp_nnz; i++) {
            m->sp_vals[i] *= s;
        }
    }
}

dg_mat2d EXPORT *dg_mat2d_scale(const dg_mat2d *m, double s)
{
    dg_mat2d *out = dg_mat2d_clone(m);
    if (out != NULL) {
        dg_mat2d_scale_inplace(out, s);
    }
    return out;
}

dg_mat2d EXPORT *dg_mat2d_mul(const dg_mat2d *a, const dg_mat2d *b)
{
    dg_mat2d *out;
    size_t i;
    size_t k;
    size_t j;
    size_t m_rows;
    size_t n_inner;
    size_t p_cols;

    if (a == NULL || b == NULL || a->cols != b->rows) {
        return NULL;
    }
    m_rows  = a->rows;
    n_inner = a->cols;
    p_cols  = b->cols;

    /* Sparse x Sparse using binary search row-slice lookup into B */
    if (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_SPARSE) {
        double *row_acc;
        size_t *touched;
        unsigned char *marks;
        size_t a_idx;

        out = mat2d_alloc_internal(m_rows, p_cols, DG_MAT_SPARSE, a->pool_mode);
        if (out == NULL) {
            return NULL;
        }
        if (a->sp_nnz == 0 || b->sp_nnz == 0) {
            return out;
        }

        row_acc = (double *)g_dg_alloc.calloc_fn(p_cols, sizeof(double));
        touched = (size_t *)g_dg_alloc.malloc_fn(p_cols * sizeof(size_t));
        marks   = (unsigned char *)g_dg_alloc.calloc_fn(p_cols, 1);
        if (row_acc == NULL || touched == NULL || marks == NULL) {
            g_dg_alloc.free_fn(row_acc);
            g_dg_alloc.free_fn(touched);
            g_dg_alloc.free_fn(marks);
            dg_mat2d_kill(out);
            return NULL;
        }

        a_idx = 0;
        for (i = 0; i < m_rows && a_idx < a->sp_nnz; i++) {
            size_t a_row_end = (i + 1) * n_inner;
            size_t t_cnt = 0;

            if (a->sp_keys[a_idx] >= a_row_end) {
                continue;
            }
            while (a_idx < a->sp_nnz && a->sp_keys[a_idx] < a_row_end) {
                double av = a->sp_vals[a_idx];
                size_t col_k = a->sp_keys[a_idx] - (i * n_inner);
                size_t b_base = col_k * p_cols;
                size_t b_end  = b_base + p_cols;
                /* O(log nnz_B) binary search to jump directly to row col_k of B */
                size_t b_idx  = mat_bsearch_key(b->sp_keys, b->sp_nnz, b_base, NULL);

                while (b_idx < b->sp_nnz && b->sp_keys[b_idx] < b_end) {
                    size_t col_j = b->sp_keys[b_idx] - b_base;
                    if (!marks[col_j]) {
                        marks[col_j] = 1;
                        touched[t_cnt++] = col_j;
                    }
                    row_acc[col_j] += av * b->sp_vals[b_idx];
                    b_idx++;
                }
                a_idx++;
            }

            if (t_cnt > 0) {
                /* Insertion/shell sort touched columns (ascending) to append sorted keys in O(1) */
                size_t gap;
                for (gap = t_cnt >> 1; gap > 0; gap >>= 1) {
                    size_t p;
                    for (p = gap; p < t_cnt; p++) {
                        size_t val_c = touched[p];
                        size_t q = p;
                        while (q >= gap && touched[q - gap] > val_c) {
                            touched[q] = touched[q - gap];
                            q -= gap;
                        }
                        touched[q] = val_c;
                    }
                }
                for (j = 0; j < t_cnt; j++) {
                    size_t col_j = touched[j];
                    double v = row_acc[col_j];
                    row_acc[col_j] = 0.0;
                    marks[col_j]   = 0;
                    if (v != 0.0) {
                        if (mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals,
                                                  out->sp_nnz, &out->sp_cap,
                                                  out->pool_mode, &out->buf_pooled,
                                                  out->sp_nnz + 1) != DG_MAT_OK) {
                            g_dg_alloc.free_fn(row_acc);
                            g_dg_alloc.free_fn(touched);
                            g_dg_alloc.free_fn(marks);
                            dg_mat2d_kill(out);
                            return NULL;
                        }
                        out->sp_keys[out->sp_nnz] = i * p_cols + col_j;
                        out->sp_vals[out->sp_nnz] = v;
                        out->sp_nnz++;
                    }
                }
            }
        }

        g_dg_alloc.free_fn(row_acc);
        g_dg_alloc.free_fn(touched);
        g_dg_alloc.free_fn(marks);
        return out;
    }

    /* Dense output (Dense x Dense, Sparse x Dense, or Dense x Sparse) */
    out = mat2d_alloc_internal(m_rows, p_cols, DG_MAT_DENSE, a->pool_mode);
    if (out == NULL) {
        return NULL;
    }

    if (a->storage == DG_MAT_DENSE && b->storage == DG_MAT_DENSE) {
        /* Cache-friendly i-k-j order with zero-skip */
        for (i = 0; i < m_rows; i++) {
            double *c_row = out->data + (i * p_cols);
            const double *a_row = a->data + (i * n_inner);
            for (k = 0; k < n_inner; k++) {
                double aik = a_row[k];
                if (aik != 0.0) {
                    const double *b_row = b->data + (k * p_cols);
                    for (j = 0; j < p_cols; j++) {
                        c_row[j] += aik * b_row[j];
                    }
                }
            }
        }
    } else if (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_DENSE) {
        for (i = 0; i < a->sp_nnz; i++) {
            size_t r = a->sp_keys[i] / n_inner;
            size_t col_k = a->sp_keys[i] % n_inner;
            double av = a->sp_vals[i];
            double *c_row = out->data + (r * p_cols);
            const double *b_row = b->data + (col_k * p_cols);
            for (j = 0; j < p_cols; j++) {
                c_row[j] += av * b_row[j];
            }
        }
    } else {
        /* Dense A x Sparse B */
        for (k = 0; k < b->sp_nnz; k++) {
            size_t bk = b->sp_keys[k] / p_cols;
            size_t bj = b->sp_keys[k] % p_cols;
            double bv = b->sp_vals[k];
            for (i = 0; i < m_rows; i++) {
                double aik = a->data[i * n_inner + bk];
                if (aik != 0.0) {
                    out->data[i * p_cols + bj] += aik * bv;
                }
            }
        }
    }

    return out;
}

int EXPORT dg_mat2d_mul_vec(const dg_mat2d *m, const double *vec, double *out_vec)
{
    size_t r;
    size_t c;
    size_t i;

    if (m == NULL || vec == NULL || out_vec == NULL) {
        return DG_MAT_ERR;
    }

    if (m->storage == DG_MAT_SPARSE) {
        memset(out_vec, 0, m->rows * sizeof(double));
        for (i = 0; i < m->sp_nnz; i++) {
            r = m->sp_keys[i] / m->cols;
            c = m->sp_keys[i] % m->cols;
            out_vec[r] += m->sp_vals[i] * vec[c];
        }
        return DG_MAT_OK;
    }

    for (r = 0; r < m->rows; r++) {
        const double *rptr = m->data + (r * m->cols);
        double sum = 0.0;
        for (c = 0; c < m->cols; c++) {
            sum += rptr[c] * vec[c];
        }
        out_vec[r] = sum;
    }
    return DG_MAT_OK;
}

dg_mat2d EXPORT *dg_mat2d_transpose(const dg_mat2d *m)
{
    dg_mat2d *out;
    size_t r;
    size_t c;
    size_t i;

    if (m == NULL) {
        return NULL;
    }
    out = mat2d_alloc_internal(m->cols, m->rows, m->storage, m->pool_mode);
    if (out == NULL) {
        return NULL;
    }

    if (m->storage == DG_MAT_DENSE) {
        for (r = 0; r < m->rows; r++) {
            const double *rptr = m->data + (r * m->cols);
            for (c = 0; c < m->cols; c++) {
                out->data[c * m->rows + r] = rptr[c];
            }
        }
    } else if (m->sp_nnz > 0) {
        /* Bucket-sort transpose in O(nnz + cols) -> strictly sorted keys */
        size_t *counts = (size_t *)g_dg_alloc.calloc_fn(m->cols, sizeof(size_t));
        size_t *offsets = (size_t *)g_dg_alloc.malloc_fn(m->cols * sizeof(size_t));
        size_t acc = 0;

        if (counts == NULL || offsets == NULL ||
            mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals, 0, &out->sp_cap,
                                  out->pool_mode, &out->buf_pooled, m->sp_nnz) != DG_MAT_OK) {
            g_dg_alloc.free_fn(counts);
            g_dg_alloc.free_fn(offsets);
            dg_mat2d_kill(out);
            return NULL;
        }
        for (i = 0; i < m->sp_nnz; i++) {
            counts[m->sp_keys[i] % m->cols]++;
        }
        for (c = 0; c < m->cols; c++) {
            offsets[c] = acc;
            acc += counts[c];
        }
        for (i = 0; i < m->sp_nnz; i++) {
            size_t pos;
            r = m->sp_keys[i] / m->cols;
            c = m->sp_keys[i] % m->cols;
            pos = offsets[c]++;
            out->sp_keys[pos] = c * m->rows + r;
            out->sp_vals[pos] = m->sp_vals[i];
        }
        out->sp_nnz = m->sp_nnz;
        g_dg_alloc.free_fn(counts);
        g_dg_alloc.free_fn(offsets);
    }

    return out;
}

int EXPORT dg_mat2d_transpose_inplace(dg_mat2d *m)
{
    size_t r;
    size_t c;

    if (m == NULL) {
        return DG_MAT_ERR;
    }
    if (m->rows != m->cols) {
        return DG_MAT_ERR_DIM;
    }
    if (m->storage == DG_MAT_DENSE) {
        size_t n = m->rows;
        for (r = 0; r < n; r++) {
            for (c = r + 1; c < n; c++) {
                double tmp = m->data[r * n + c];
                m->data[r * n + c] = m->data[c * n + r];
                m->data[c * n + r] = tmp;
            }
        }
        return DG_MAT_OK;
    } else {
        dg_mat2d *t = dg_mat2d_transpose(m);
        if (t == NULL) {
            return DG_MAT_ERR_NOMEM;
        }
        mat_free_keys(m->sp_keys, m->sp_cap, m->buf_pooled);
        mat_free_dbl(m->sp_vals, m->sp_cap, m->buf_pooled);
        m->sp_keys    = t->sp_keys;
        m->sp_vals    = t->sp_vals;
        m->sp_nnz     = t->sp_nnz;
        m->sp_cap     = t->sp_cap;
        m->buf_pooled = t->buf_pooled;
        t->sp_keys = NULL;
        t->sp_vals = NULL;
        dg_mat2d_kill(t);
        return DG_MAT_OK;
    }
}

double EXPORT dg_mat2d_trace(const dg_mat2d *m)
{
    double sum = 0.0;
    size_t i;

    if (m == NULL || m->rows != m->cols) {
        return 0.0;
    }
    for (i = 0; i < m->rows; i++) {
        sum += dg_mat2d_get(m, i, i);
    }
    return sum;
}

double EXPORT dg_mat2d_frobenius_norm(const dg_mat2d *m)
{
    double sum = 0.0;
    size_t i;
    size_t total;

    if (m == NULL) {
        return 0.0;
    }
    if (m->storage == DG_MAT_SPARSE) {
        for (i = 0; i < m->sp_nnz; i++) {
            sum += m->sp_vals[i] * m->sp_vals[i];
        }
        return sqrt(sum);
    }
    total = m->rows * m->cols;
    for (i = 0; i < total; i++) {
        sum += m->data[i] * m->data[i];
    }
    return sqrt(sum);
}

int EXPORT dg_mat2d_det(const dg_mat2d *m, double eps, double *out_det)
{
    size_t n;
    size_t i;
    double det;
    double *lu;
    size_t *perm;
    int sign;

    if (m == NULL || m->rows != m->cols) {
        return DG_MAT_ERR_DIM;
    }
    eps = mat_norm_eps(eps);
    n = m->rows;

    /* O(n) fast-path for upper/lower triangular (includes diagonal/scalar/identity) */
    if (dg_mat2d_is_upper_tri(m, eps) || dg_mat2d_is_lower_tri(m, eps)) {
        det = 1.0;
        for (i = 0; i < n; i++) {
            det *= dg_mat2d_get(m, i, i);
        }
        if (out_det != NULL) {
            *out_det = det;
        }
        return DG_MAT_OK;
    }

    lu = mat2d_extract_dense_copy(m);
    perm = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
    if (lu == NULL || perm == NULL) {
        g_dg_alloc.free_fn(lu);
        g_dg_alloc.free_fn(perm);
        return DG_MAT_ERR_NOMEM;
    }

    sign = 1;
    if (!mat_lu_factor(lu, perm, n, eps, &sign, NULL)) {
        det = 0.0;
    } else {
        det = (double)sign;
        for (i = 0; i < n; i++) {
            det *= lu[i * n + i];
        }
    }

    g_dg_alloc.free_fn(lu);
    g_dg_alloc.free_fn(perm);
    if (out_det != NULL) {
        *out_det = det;
    }
    return DG_MAT_OK;
}

dg_mat2d EXPORT *dg_mat2d_inverse(const dg_mat2d *m, double eps)
{
    size_t n;
    size_t i;
    size_t j;
    double *lu;
    size_t *perm;
    double *rhs;
    double *col;
    dg_mat2d *inv;

    if (m == NULL || m->rows != m->cols) {
        return NULL;
    }
    eps = mat_norm_eps(eps);
    n = m->rows;

    /* O(n) fast-path for diagonal matrices (including scalar/identity) */
    if (dg_mat2d_is_diagonal(m, eps)) {
        inv = mat2d_alloc_internal(n, n, m->storage, m->pool_mode);
        if (inv == NULL) {
            return NULL;
        }
        for (i = 0; i < n; i++) {
            double d = dg_mat2d_get(m, i, i);
            if (fabs(d) <= eps) {
                dg_mat2d_kill(inv);
                return NULL;
            }
            if (dg_mat2d_set(inv, i, i, 1.0 / d) != DG_MAT_OK) {
                dg_mat2d_kill(inv);
                return NULL;
            }
        }
        return inv;
    }

    lu   = mat2d_extract_dense_copy(m);
    perm = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
    rhs  = (double *)g_dg_alloc.calloc_fn(n, sizeof(double));
    col  = (double *)g_dg_alloc.malloc_fn(n * sizeof(double));
    if (lu == NULL || perm == NULL || rhs == NULL || col == NULL) {
        g_dg_alloc.free_fn(lu);
        g_dg_alloc.free_fn(perm);
        g_dg_alloc.free_fn(rhs);
        g_dg_alloc.free_fn(col);
        return NULL;
    }

    if (!mat_lu_factor(lu, perm, n, eps, NULL, NULL)) {
        g_dg_alloc.free_fn(lu);
        g_dg_alloc.free_fn(perm);
        g_dg_alloc.free_fn(rhs);
        g_dg_alloc.free_fn(col);
        return NULL;
    }

    inv = mat2d_alloc_internal(n, n, m->storage, m->pool_mode);
    if (inv == NULL) {
        g_dg_alloc.free_fn(lu);
        g_dg_alloc.free_fn(perm);
        g_dg_alloc.free_fn(rhs);
        g_dg_alloc.free_fn(col);
        return NULL;
    }

    for (j = 0; j < n; j++) {
        rhs[j] = 1.0;
        mat_lu_solve_vec(lu, perm, n, rhs, col);
        rhs[j] = 0.0;
        for (i = 0; i < n; i++) {
            double v = (fabs(col[i]) <= eps * 1.0e-3) ? 0.0 : col[i];
            if (inv->storage == DG_MAT_DENSE) {
                inv->data[i * n + j] = v;
            } else if (v != 0.0) {
                if (dg_mat2d_set(inv, i, j, v) != DG_MAT_OK) {
                    dg_mat2d_kill(inv);
                    g_dg_alloc.free_fn(lu);
                    g_dg_alloc.free_fn(perm);
                    g_dg_alloc.free_fn(rhs);
                    g_dg_alloc.free_fn(col);
                    return NULL;
                }
            }
        }
    }

    g_dg_alloc.free_fn(lu);
    g_dg_alloc.free_fn(perm);
    g_dg_alloc.free_fn(rhs);
    g_dg_alloc.free_fn(col);
    return inv;
}

int EXPORT dg_mat2d_solve(const dg_mat2d *a, const double *b, double *x_out, double eps)
{
    size_t n;
    double *lu;
    size_t *perm;
    double *b_copy;

    if (a == NULL || b == NULL || x_out == NULL) {
        return DG_MAT_ERR;
    }
    if (a->rows != a->cols) {
        return DG_MAT_ERR_DIM;
    }
    eps = mat_norm_eps(eps);
    n = a->rows;

    lu     = mat2d_extract_dense_copy(a);
    perm   = (size_t *)g_dg_alloc.malloc_fn(n * sizeof(size_t));
    b_copy = (double *)g_dg_alloc.malloc_fn(n * sizeof(double));
    if (lu == NULL || perm == NULL || b_copy == NULL) {
        g_dg_alloc.free_fn(lu);
        g_dg_alloc.free_fn(perm);
        g_dg_alloc.free_fn(b_copy);
        return DG_MAT_ERR_NOMEM;
    }

    memcpy(b_copy, b, n * sizeof(double));
    if (!mat_lu_factor(lu, perm, n, eps, NULL, NULL)) {
        g_dg_alloc.free_fn(lu);
        g_dg_alloc.free_fn(perm);
        g_dg_alloc.free_fn(b_copy);
        return DG_MAT_ERR_SINGULAR;
    }

    mat_lu_solve_vec(lu, perm, n, b_copy, x_out);
    g_dg_alloc.free_fn(lu);
    g_dg_alloc.free_fn(perm);
    g_dg_alloc.free_fn(b_copy);
    return DG_MAT_OK;
}

dg_mat2d EXPORT *dg_mat2d_to_staircase(const dg_mat2d *m, double eps)
{
    double *work;
    dg_mat2d *out;
    size_t rows;
    size_t cols;
    size_t r_piv;
    size_t col;
    size_t i;
    size_t j;

    if (m == NULL) {
        return NULL;
    }
    eps = mat_norm_eps(eps);
    rows = m->rows;
    cols = m->cols;
    work = mat2d_extract_dense_copy(m);
    if (work == NULL) {
        return NULL;
    }

    r_piv = 0;
    for (col = 0; col < cols && r_piv < rows; col++) {
        size_t best_r = r_piv;
        double best_v = fabs(work[r_piv * cols + col]);
        double piv_val;

        for (i = r_piv + 1; i < rows; i++) {
            double v = fabs(work[i * cols + col]);
            if (v > best_v) {
                best_v = v;
                best_r = i;
            }
        }
        if (best_v <= eps) {
            for (i = r_piv; i < rows; i++) {
                work[i * cols + col] = 0.0;
            }
            continue;
        }
        if (best_r != r_piv) {
            for (j = col; j < cols; j++) {
                double tmp = work[r_piv * cols + j];
                work[r_piv * cols + j] = work[best_r * cols + j];
                work[best_r * cols + j] = tmp;
            }
        }
        piv_val = work[r_piv * cols + col];
        for (i = r_piv + 1; i < rows; i++) {
            double factor = work[i * cols + col] / piv_val;
            work[i * cols + col] = 0.0;
            if (fabs(factor) > 0.0) {
                for (j = col + 1; j < cols; j++) {
                    double nv = work[i * cols + j] - factor * work[r_piv * cols + j];
                    work[i * cols + j] = (fabs(nv) <= eps) ? 0.0 : nv;
                }
            }
        }
        r_piv++;
    }

    out = dg_mat2d_from_array(rows, cols, work, m->storage, m->pool_mode);
    g_dg_alloc.free_fn(work);
    return out;
}

size_t EXPORT dg_mat2d_rank(const dg_mat2d *m, double eps)
{
    dg_mat2d *echelon;
    size_t rank = 0;
    size_t r;
    size_t c;

    if (m == NULL) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    echelon = dg_mat2d_to_staircase(m, eps);
    if (echelon == NULL) {
        return 0;
    }
    for (r = 0; r < echelon->rows; r++) {
        for (c = 0; c < echelon->cols; c++) {
            if (fabs(dg_mat2d_get(echelon, r, c)) > eps) {
                rank++;
                break;
            }
        }
    }
    dg_mat2d_kill(echelon);
    return rank;
}

int EXPORT dg_mat2d_equals(const dg_mat2d *a, const dg_mat2d *b, double eps)
{
    size_t i;
    size_t total;

    if (a == NULL || b == NULL) {
        return 0;
    }
    if (a->rows != b->rows || a->cols != b->cols) {
        return 0;
    }
    eps = mat_norm_eps(eps);

    if (a->storage == DG_MAT_DENSE && b->storage == DG_MAT_DENSE) {
        total = a->rows * a->cols;
        for (i = 0; i < total; i++) {
            if (fabs(a->data[i] - b->data[i]) > eps) {
                return 0;
            }
        }
        return 1;
    }
    if (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_SPARSE) {
        size_t ia = 0;
        size_t ib = 0;
        while (ia < a->sp_nnz && ib < b->sp_nnz) {
            if (a->sp_keys[ia] == b->sp_keys[ib]) {
                if (fabs(a->sp_vals[ia] - b->sp_vals[ib]) > eps) {
                    return 0;
                }
                ia++;
                ib++;
            } else if (a->sp_keys[ia] < b->sp_keys[ib]) {
                if (fabs(a->sp_vals[ia]) > eps) {
                    return 0;
                }
                ia++;
            } else {
                if (fabs(b->sp_vals[ib]) > eps) {
                    return 0;
                }
                ib++;
            }
        }
        while (ia < a->sp_nnz) {
            if (fabs(a->sp_vals[ia++]) > eps) return 0;
        }
        while (ib < b->sp_nnz) {
            if (fabs(b->sp_vals[ib++]) > eps) return 0;
        }
        return 1;
    }

    {
        size_t r;
        size_t c;
        for (r = 0; r < a->rows; r++) {
            for (c = 0; c < a->cols; c++) {
                if (fabs(dg_mat2d_get(a, r, c) - dg_mat2d_get(b, r, c)) > eps) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

void EXPORT dg_mat2d_dump(const dg_mat2d *m, FILE *fp)
{
    size_t r;
    size_t c;

    if (fp == NULL) {
        fp = stdout;
    }
    if (m == NULL) {
        fprintf(fp, "dg_mat2d(NULL)\n");
        return;
    }
    fprintf(fp, "dg_mat2d[%lu x %lu] (%s, pooled=%d, nnz=%lu):\n",
            (unsigned long)m->rows, (unsigned long)m->cols,
            (m->storage == DG_MAT_SPARSE) ? "sparse" : "dense",
            m->pool_mode, (unsigned long)dg_mat2d_nnz(m));
    for (r = 0; r < m->rows; r++) {
        fprintf(fp, "  [");
        for (c = 0; c < m->cols; c++) {
            fprintf(fp, "%s%8.4f", (c > 0) ? ", " : "", dg_mat2d_get(m, r, c));
        }
        fprintf(fp, "]\n");
    }
}

/* =========================================================================
 * 3D Matrix / Tensor: Core Lifecycle, Pooling, & Constructors
 * ========================================================================= */

static dg_mat3d *mat3d_alloc_internal(size_t depth, size_t rows, size_t cols,
                                      dg_mat_storage storage, int pooled)
{
    dg_mat3d *m;
    size_t plane;
    size_t total;
    size_t cap;
    int buf_pooled;

    if (depth == 0 || rows == 0 || cols == 0) {
        return NULL;
    }
    if (mat_mul_overflow(rows, cols, &plane) ||
        mat_mul_overflow(depth, plane, &total)) {
        return NULL;
    }

    if (pooled) {
        mat_slab_ensure(&g_mat3d_hdr_pool, sizeof(dg_mat3d), DG_MAT_HDR_SLAB_BLOCKS);
        m = (dg_mat3d *)mat_slab_alloc(&g_mat3d_hdr_pool);
    } else {
        m = (dg_mat3d *)g_dg_alloc.malloc_fn(sizeof(dg_mat3d));
    }
    if (m == NULL) {
        return NULL;
    }

    m->depth      = depth;
    m->rows       = rows;
    m->cols       = cols;
    m->storage    = (storage == DG_MAT_SPARSE) ? DG_MAT_SPARSE : DG_MAT_DENSE;
    m->data       = NULL;
    m->data_cap   = 0;
    m->sp_keys    = NULL;
    m->sp_vals    = NULL;
    m->sp_nnz     = 0;
    m->sp_cap     = 0;
    m->pool_mode  = pooled ? 1 : 0;
    m->hdr_pooled = pooled ? 1 : 0;
    m->buf_pooled = 0;

    if (m->storage == DG_MAT_DENSE) {
        cap = 0;
        buf_pooled = 0;
        m->data = mat_alloc_dbl(total, m->pool_mode, &cap, &buf_pooled);
        if (m->data == NULL) {
            if (m->hdr_pooled) {
                mat_slab_free(&g_mat3d_hdr_pool, m);
            } else {
                g_dg_alloc.free_fn(m);
            }
            return NULL;
        }
        memset(m->data, 0, total * sizeof(double));
        m->data_cap   = cap;
        m->buf_pooled = buf_pooled;
    }

    return m;
}

dg_mat3d EXPORT *dg_mat3d_init(size_t depth, size_t rows, size_t cols, dg_mat_storage storage)
{
    return mat3d_alloc_internal(depth, rows, cols, storage, 0);
}

dg_mat3d EXPORT *dg_mat3d_init_pooled(size_t depth, size_t rows, size_t cols, dg_mat_storage storage)
{
    return mat3d_alloc_internal(depth, rows, cols, storage, 1);
}

int EXPORT dg_mat3d_use_pool(dg_mat3d *m, int use_pool)
{
    int want;

    if (m == NULL) {
        return DG_MAT_ERR;
    }
    want = use_pool ? 1 : 0;
    if (m->pool_mode == want) {
        return DG_MAT_OK;
    }

    if (m->storage == DG_MAT_DENSE && m->data != NULL) {
        size_t total = m->depth * m->rows * m->cols;
        size_t new_cap = 0;
        int new_pooled = 0;
        double *new_data = mat_alloc_dbl(total, want, &new_cap, &new_pooled);
        if (new_data == NULL) {
            return DG_MAT_ERR_NOMEM;
        }
        memcpy(new_data, m->data, total * sizeof(double));
        mat_free_dbl(m->data, m->data_cap, m->buf_pooled);
        m->data       = new_data;
        m->data_cap   = new_cap;
        m->buf_pooled = new_pooled;
    } else if (m->storage == DG_MAT_SPARSE && m->sp_cap > 0) {
        size_t need = (m->sp_nnz > 0) ? m->sp_nnz : DG_MAT_POOL_MIN_CAP;
        size_t k_cap = 0;
        size_t v_cap = 0;
        int k_pooled = 0;
        int v_pooled = 0;
        size_t *nk = mat_alloc_keys(need, want, &k_cap, &k_pooled);
        double *nv = mat_alloc_dbl(need, want, &v_cap, &v_pooled);
        if (nk == NULL || nv == NULL) {
            mat_free_keys(nk, k_cap, k_pooled);
            mat_free_dbl(nv, v_cap, v_pooled);
            return DG_MAT_ERR_NOMEM;
        }
        if (m->sp_nnz > 0) {
            memcpy(nk, m->sp_keys, m->sp_nnz * sizeof(size_t));
            memcpy(nv, m->sp_vals, m->sp_nnz * sizeof(double));
        }
        mat_free_keys(m->sp_keys, m->sp_cap, m->buf_pooled);
        mat_free_dbl(m->sp_vals, m->sp_cap, m->buf_pooled);
        m->sp_keys    = nk;
        m->sp_vals    = nv;
        m->sp_cap     = (k_cap < v_cap) ? k_cap : v_cap;
        m->buf_pooled = (k_pooled && v_pooled) ? 1 : 0;
    }

    m->pool_mode = want;
    return DG_MAT_OK;
}

int EXPORT dg_mat3d_is_pooled(const dg_mat3d *m)
{
    return (m != NULL && m->pool_mode) ? 1 : 0;
}

void EXPORT dg_mat3d_kill(dg_mat3d *m)
{
    if (m == NULL) {
        return;
    }
    if (m->data != NULL) {
        mat_free_dbl(m->data, m->data_cap, m->buf_pooled);
    }
    if (m->sp_keys != NULL) {
        mat_free_keys(m->sp_keys, m->sp_cap, m->buf_pooled);
    }
    if (m->sp_vals != NULL) {
        mat_free_dbl(m->sp_vals, m->sp_cap, m->buf_pooled);
    }
    if (m->hdr_pooled) {
        mat_slab_free(&g_mat3d_hdr_pool, m);
    } else {
        g_dg_alloc.free_fn(m);
    }
}

dg_mat3d EXPORT *dg_mat3d_clone(const dg_mat3d *src)
{
    dg_mat3d *dst;
    size_t total;

    if (src == NULL) {
        return NULL;
    }
    dst = mat3d_alloc_internal(src->depth, src->rows, src->cols, src->storage, src->pool_mode);
    if (dst == NULL) {
        return NULL;
    }
    if (src->storage == DG_MAT_DENSE) {
        total = src->depth * src->rows * src->cols;
        memcpy(dst->data, src->data, total * sizeof(double));
    } else if (src->sp_nnz > 0) {
        if (mat_sparse_ensure_cap(&dst->sp_keys, &dst->sp_vals, 0, &dst->sp_cap,
                                  dst->pool_mode, &dst->buf_pooled, src->sp_nnz) != DG_MAT_OK) {
            dg_mat3d_kill(dst);
            return NULL;
        }
        memcpy(dst->sp_keys, src->sp_keys, src->sp_nnz * sizeof(size_t));
        memcpy(dst->sp_vals, src->sp_vals, src->sp_nnz * sizeof(double));
        dst->sp_nnz = src->sp_nnz;
    }
    return dst;
}

dg_mat3d EXPORT *dg_mat3d_from_array(size_t depth, size_t rows, size_t cols,
                                     const double *values, dg_mat_storage storage, int pooled)
{
    dg_mat3d *m;
    size_t total;
    size_t i;

    m = mat3d_alloc_internal(depth, rows, cols, storage, pooled);
    if (m == NULL || values == NULL) {
        return m;
    }
    total = depth * rows * cols;
    if (m->storage == DG_MAT_DENSE) {
        memcpy(m->data, values, total * sizeof(double));
    } else {
        size_t nnz = 0;
        for (i = 0; i < total; i++) {
            if (values[i] != 0.0) {
                nnz++;
            }
        }
        if (nnz > 0) {
            size_t pos = 0;
            if (mat_sparse_ensure_cap(&m->sp_keys, &m->sp_vals, 0, &m->sp_cap,
                                      m->pool_mode, &m->buf_pooled, nnz) != DG_MAT_OK) {
                dg_mat3d_kill(m);
                return NULL;
            }
            for (i = 0; i < total; i++) {
                if (values[i] != 0.0) {
                    m->sp_keys[pos] = i;
                    m->sp_vals[pos] = values[i];
                    pos++;
                }
            }
            m->sp_nnz = nnz;
        }
    }
    return m;
}

dg_mat3d EXPORT *dg_mat3d_null(size_t depth, size_t rows, size_t cols,
                               dg_mat_storage storage, int pooled)
{
    return mat3d_alloc_internal(depth, rows, cols, storage, pooled);
}

dg_mat3d EXPORT *dg_mat3d_identity(size_t depth, size_t n, dg_mat_storage storage, int pooled)
{
    return dg_mat3d_scalar(depth, n, 1.0, storage, pooled);
}

dg_mat3d EXPORT *dg_mat3d_scalar(size_t depth, size_t n, double value,
                                 dg_mat_storage storage, int pooled)
{
    dg_mat3d *m;
    size_t z;
    size_t i;

    m = mat3d_alloc_internal(depth, n, n, storage, pooled);
    if (m == NULL || value == 0.0) {
        return m;
    }
    if (m->storage == DG_MAT_DENSE) {
        for (z = 0; z < depth; z++) {
            size_t base = z * n * n;
            for (i = 0; i < n; i++) {
                m->data[base + i * n + i] = value;
            }
        }
    } else {
        size_t nnz = depth * n;
        size_t pos = 0;
        if (mat_sparse_ensure_cap(&m->sp_keys, &m->sp_vals, 0, &m->sp_cap,
                                  m->pool_mode, &m->buf_pooled, nnz) != DG_MAT_OK) {
            dg_mat3d_kill(m);
            return NULL;
        }
        for (z = 0; z < depth; z++) {
            size_t base = z * n * n;
            for (i = 0; i < n; i++) {
                m->sp_keys[pos] = base + i * n + i;
                m->sp_vals[pos] = value;
                pos++;
            }
        }
        m->sp_nnz = nnz;
    }
    return m;
}

dg_mat3d EXPORT *dg_mat3d_diagonal(size_t depth, const double *diag_vals, size_t n,
                                   dg_mat_storage storage, int pooled)
{
    dg_mat3d *m;
    size_t z;
    size_t i;

    if (diag_vals == NULL || depth == 0 || n == 0) {
        return NULL;
    }
    m = mat3d_alloc_internal(depth, n, n, storage, pooled);
    if (m == NULL) {
        return NULL;
    }
    for (z = 0; z < depth; z++) {
        for (i = 0; i < n; i++) {
            if (diag_vals[i] != 0.0) {
                if (dg_mat3d_set(m, z, i, i, diag_vals[i]) != DG_MAT_OK) {
                    dg_mat3d_kill(m);
                    return NULL;
                }
            }
        }
    }
    return m;
}

/* =========================================================================
 * 3D Matrix: Accessors, Slicing, Operations, & Classification
 * ========================================================================= */

size_t EXPORT dg_mat3d_depth(const dg_mat3d *m) { return (m != NULL) ? m->depth : 0; }
size_t EXPORT dg_mat3d_rows(const dg_mat3d *m)  { return (m != NULL) ? m->rows : 0; }
size_t EXPORT dg_mat3d_cols(const dg_mat3d *m)  { return (m != NULL) ? m->cols : 0; }
int EXPORT dg_mat3d_is_sparse(const dg_mat3d *m) { return (m != NULL && m->storage == DG_MAT_SPARSE) ? 1 : 0; }
int EXPORT dg_mat3d_is_dense(const dg_mat3d *m)  { return (m != NULL && m->storage == DG_MAT_DENSE) ? 1 : 0; }

const double EXPORT *dg_mat3d_data(const dg_mat3d *m)
{
    return (m != NULL && m->storage == DG_MAT_DENSE) ? m->data : NULL;
}

size_t EXPORT dg_mat3d_nnz(const dg_mat3d *m)
{
    size_t i;
    size_t total;
    size_t cnt;

    if (m == NULL) {
        return 0;
    }
    if (m->storage == DG_MAT_SPARSE) {
        return m->sp_nnz;
    }
    total = m->depth * m->rows * m->cols;
    cnt = 0;
    for (i = 0; i < total; i++) {
        if (m->data[i] != 0.0) {
            cnt++;
        }
    }
    return cnt;
}

double EXPORT dg_mat3d_density(const dg_mat3d *m)
{
    size_t total;
    if (m == NULL || m->depth == 0 || m->rows == 0 || m->cols == 0) {
        return 0.0;
    }
    total = m->depth * m->rows * m->cols;
    return (double)dg_mat3d_nnz(m) / (double)total;
}

double EXPORT dg_mat3d_get(const dg_mat3d *m, size_t z, size_t row, size_t col)
{
    size_t key;
    if (m == NULL || z >= m->depth || row >= m->rows || col >= m->cols) {
        return 0.0;
    }
    key = ((z * m->rows) + row) * m->cols + col;
    if (m->storage == DG_MAT_DENSE) {
        return m->data[key];
    }
    return mat_sparse_get_raw(m->sp_keys, m->sp_vals, m->sp_nnz, key);
}

int EXPORT dg_mat3d_set(dg_mat3d *m, size_t z, size_t row, size_t col, double val)
{
    size_t key;
    if (m == NULL || z >= m->depth || row >= m->rows || col >= m->cols) {
        return DG_MAT_ERR;
    }
    key = ((z * m->rows) + row) * m->cols + col;
    if (m->storage == DG_MAT_DENSE) {
        m->data[key] = val;
        return DG_MAT_OK;
    }
    return mat_sparse_set_raw(&m->sp_keys, &m->sp_vals, &m->sp_nnz, &m->sp_cap,
                              m->pool_mode, &m->buf_pooled, key, val);
}

void EXPORT dg_mat3d_clear(dg_mat3d *m)
{
    if (m == NULL) {
        return;
    }
    if (m->storage == DG_MAT_DENSE) {
        memset(m->data, 0, m->depth * m->rows * m->cols * sizeof(double));
    } else {
        m->sp_nnz = 0;
    }
}

int EXPORT dg_mat3d_fill(dg_mat3d *m, double val)
{
    size_t total;
    size_t i;

    if (m == NULL) {
        return DG_MAT_ERR;
    }
    if (val == 0.0) {
        dg_mat3d_clear(m);
        return DG_MAT_OK;
    }
    total = m->depth * m->rows * m->cols;
    if (m->storage == DG_MAT_DENSE) {
        for (i = 0; i < total; i++) {
            m->data[i] = val;
        }
        return DG_MAT_OK;
    }
    if (mat_sparse_ensure_cap(&m->sp_keys, &m->sp_vals, 0, &m->sp_cap,
                              m->pool_mode, &m->buf_pooled, total) != DG_MAT_OK) {
        return DG_MAT_ERR_NOMEM;
    }
    for (i = 0; i < total; i++) {
        m->sp_keys[i] = i;
        m->sp_vals[i] = val;
    }
    m->sp_nnz = total;
    return DG_MAT_OK;
}

dg_mat3d EXPORT *dg_mat3d_to_sparse(const dg_mat3d *m, double eps)
{
    dg_mat3d *out;
    size_t i;
    size_t nnz = 0;
    size_t pos = 0;

    if (m == NULL) {
        return NULL;
    }
    eps = mat_norm_eps(eps);
    out = mat3d_alloc_internal(m->depth, m->rows, m->cols, DG_MAT_SPARSE, m->pool_mode);
    if (out == NULL) {
        return NULL;
    }

    if (m->storage == DG_MAT_DENSE) {
        size_t total = m->depth * m->rows * m->cols;
        for (i = 0; i < total; i++) {
            if (fabs(m->data[i]) > eps) nnz++;
        }
        if (nnz > 0) {
            if (mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals, 0, &out->sp_cap,
                                      out->pool_mode, &out->buf_pooled, nnz) != DG_MAT_OK) {
                dg_mat3d_kill(out);
                return NULL;
            }
            for (i = 0; i < total; i++) {
                if (fabs(m->data[i]) > eps) {
                    out->sp_keys[pos] = i;
                    out->sp_vals[pos] = m->data[i];
                    pos++;
                }
            }
            out->sp_nnz = nnz;
        }
    } else {
        for (i = 0; i < m->sp_nnz; i++) {
            if (fabs(m->sp_vals[i]) > eps) nnz++;
        }
        if (nnz > 0) {
            if (mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals, 0, &out->sp_cap,
                                      out->pool_mode, &out->buf_pooled, nnz) != DG_MAT_OK) {
                dg_mat3d_kill(out);
                return NULL;
            }
            for (i = 0; i < m->sp_nnz; i++) {
                if (fabs(m->sp_vals[i]) > eps) {
                    out->sp_keys[pos] = m->sp_keys[i];
                    out->sp_vals[pos] = m->sp_vals[i];
                    pos++;
                }
            }
            out->sp_nnz = nnz;
        }
    }
    return out;
}

dg_mat3d EXPORT *dg_mat3d_to_dense(const dg_mat3d *m)
{
    dg_mat3d *out;
    size_t i;

    if (m == NULL) {
        return NULL;
    }
    if (m->storage == DG_MAT_DENSE) {
        return dg_mat3d_clone(m);
    }
    out = mat3d_alloc_internal(m->depth, m->rows, m->cols, DG_MAT_DENSE, m->pool_mode);
    if (out == NULL) {
        return NULL;
    }
    for (i = 0; i < m->sp_nnz; i++) {
        out->data[m->sp_keys[i]] = m->sp_vals[i];
    }
    return out;
}

int EXPORT dg_mat3d_bsearch_row(const dg_mat3d *m, size_t z, size_t row,
                                double target, double eps, size_t *out_col)
{
    size_t base_key;
    size_t lo;
    size_t hi;
    size_t mid;

    if (m == NULL || z >= m->depth || row >= m->rows) {
        return 0;
    }
    eps = mat_norm_eps(eps);
    base_key = ((z * m->rows) + row) * m->cols;

    if (m->storage == DG_MAT_DENSE) {
        const double *rptr = m->data + base_key;
        lo = 0;
        hi = m->cols;
        while (lo < hi) {
            double v;
            mid = lo + ((hi - lo) >> 1);
            v = rptr[mid];
            if (fabs(v - target) <= eps) {
                if (out_col != NULL) *out_col = mid;
                return 1;
            }
            if (v < target) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        return 0;
    } else {
        size_t s_lo = mat_bsearch_key(m->sp_keys, m->sp_nnz, base_key, NULL);
        size_t s_hi = mat_bsearch_key(m->sp_keys, m->sp_nnz, base_key + m->cols, NULL);
        lo = s_lo;
        hi = s_hi;
        while (lo < hi) {
            double v;
            mid = lo + ((hi - lo) >> 1);
            v = m->sp_vals[mid];
            if (fabs(v - target) <= eps) {
                if (out_col != NULL) *out_col = m->sp_keys[mid] - base_key;
                return 1;
            }
            if (v < target) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (fabs(target) <= eps && (s_hi - s_lo) < m->cols) {
            size_t cl = 0;
            size_t ch = m->cols;
            while (cl < ch) {
                size_t cm = cl + ((ch - cl) >> 1);
                if (s_lo + cm < s_hi && m->sp_keys[s_lo + cm] == base_key + cm) {
                    cl = cm + 1;
                } else {
                    ch = cm;
                }
            }
            if (cl < m->cols) {
                if (out_col != NULL) *out_col = cl;
                return 1;
            }
        }
        return 0;
    }
}

dg_mat2d EXPORT *dg_mat3d_extract_slice(const dg_mat3d *m, size_t z)
{
    dg_mat2d *s;
    size_t plane;
    size_t base;

    if (m == NULL || z >= m->depth) {
        return NULL;
    }
    s = mat2d_alloc_internal(m->rows, m->cols, m->storage, m->pool_mode);
    if (s == NULL) {
        return NULL;
    }
    plane = m->rows * m->cols;
    base = z * plane;

    if (m->storage == DG_MAT_DENSE) {
        memcpy(s->data, m->data + base, plane * sizeof(double));
    } else {
        size_t lo = mat_bsearch_key(m->sp_keys, m->sp_nnz, base, NULL);
        size_t hi = mat_bsearch_key(m->sp_keys, m->sp_nnz, base + plane, NULL);
        size_t cnt = hi - lo;
        if (cnt > 0) {
            size_t i;
            if (mat_sparse_ensure_cap(&s->sp_keys, &s->sp_vals, 0, &s->sp_cap,
                                      s->pool_mode, &s->buf_pooled, cnt) != DG_MAT_OK) {
                dg_mat2d_kill(s);
                return NULL;
            }
            for (i = 0; i < cnt; i++) {
                s->sp_keys[i] = m->sp_keys[lo + i] - base;
                s->sp_vals[i] = m->sp_vals[lo + i];
            }
            s->sp_nnz = cnt;
        }
    }
    return s;
}

int EXPORT dg_mat3d_set_slice(dg_mat3d *m, size_t z, const dg_mat2d *slice)
{
    size_t plane;
    size_t base;
    size_t i;

    if (m == NULL || slice == NULL || z >= m->depth) {
        return DG_MAT_ERR;
    }
    if (m->rows != slice->rows || m->cols != slice->cols) {
        return DG_MAT_ERR_DIM;
    }
    plane = m->rows * m->cols;
    base = z * plane;

    if (m->storage == DG_MAT_DENSE) {
        if (slice->storage == DG_MAT_DENSE) {
            memcpy(m->data + base, slice->data, plane * sizeof(double));
        } else {
            memset(m->data + base, 0, plane * sizeof(double));
            for (i = 0; i < slice->sp_nnz; i++) {
                m->data[base + slice->sp_keys[i]] = slice->sp_vals[i];
            }
        }
        return DG_MAT_OK;
    } else {
        /* Clear existing sparse slice [base .. base+plane) via binary search bounds */
        size_t lo = mat_bsearch_key(m->sp_keys, m->sp_nnz, base, NULL);
        size_t hi = mat_bsearch_key(m->sp_keys, m->sp_nnz, base + plane, NULL);
        if (hi > lo) {
            if (hi < m->sp_nnz) {
                memmove(&m->sp_keys[lo], &m->sp_keys[hi], (m->sp_nnz - hi) * sizeof(size_t));
                memmove(&m->sp_vals[lo], &m->sp_vals[hi], (m->sp_nnz - hi) * sizeof(double));
            }
            m->sp_nnz -= (hi - lo);
        }
        if (slice->storage == DG_MAT_SPARSE) {
            for (i = 0; i < slice->sp_nnz; i++) {
                if (mat_sparse_set_raw(&m->sp_keys, &m->sp_vals, &m->sp_nnz, &m->sp_cap,
                                       m->pool_mode, &m->buf_pooled,
                                       base + slice->sp_keys[i], slice->sp_vals[i]) != DG_MAT_OK) {
                    return DG_MAT_ERR_NOMEM;
                }
            }
        } else {
            for (i = 0; i < plane; i++) {
                if (slice->data[i] != 0.0) {
                    if (mat_sparse_set_raw(&m->sp_keys, &m->sp_vals, &m->sp_nnz, &m->sp_cap,
                                           m->pool_mode, &m->buf_pooled,
                                           base + i, slice->data[i]) != DG_MAT_OK) {
                        return DG_MAT_ERR_NOMEM;
                    }
                }
            }
        }
        return DG_MAT_OK;
    }
}

static dg_mat3d *mat3d_add_sub_impl(const dg_mat3d *a, const dg_mat3d *b, double sign)
{
    dg_mat3d *out;
    size_t i;
    size_t j;
    size_t total;

    if (a == NULL || b == NULL ||
        a->depth != b->depth || a->rows != b->rows || a->cols != b->cols) {
        return NULL;
    }

    if (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_SPARSE) {
        out = mat3d_alloc_internal(a->depth, a->rows, a->cols, DG_MAT_SPARSE, a->pool_mode);
        if (out == NULL) return NULL;
        if (a->sp_nnz + b->sp_nnz > 0) {
            if (mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals, 0, &out->sp_cap,
                                      out->pool_mode, &out->buf_pooled,
                                      a->sp_nnz + b->sp_nnz) != DG_MAT_OK) {
                dg_mat3d_kill(out);
                return NULL;
            }
        }
        i = 0;
        j = 0;
        while (i < a->sp_nnz && j < b->sp_nnz) {
            if (a->sp_keys[i] < b->sp_keys[j]) {
                out->sp_keys[out->sp_nnz] = a->sp_keys[i];
                out->sp_vals[out->sp_nnz] = a->sp_vals[i];
                out->sp_nnz++;
                i++;
            } else if (b->sp_keys[j] < a->sp_keys[i]) {
                out->sp_keys[out->sp_nnz] = b->sp_keys[j];
                out->sp_vals[out->sp_nnz] = sign * b->sp_vals[j];
                out->sp_nnz++;
                j++;
            } else {
                double v = a->sp_vals[i] + sign * b->sp_vals[j];
                if (v != 0.0) {
                    out->sp_keys[out->sp_nnz] = a->sp_keys[i];
                    out->sp_vals[out->sp_nnz] = v;
                    out->sp_nnz++;
                }
                i++;
                j++;
            }
        }
        while (i < a->sp_nnz) {
            out->sp_keys[out->sp_nnz] = a->sp_keys[i];
            out->sp_vals[out->sp_nnz] = a->sp_vals[i];
            out->sp_nnz++;
            i++;
        }
        while (j < b->sp_nnz) {
            out->sp_keys[out->sp_nnz] = b->sp_keys[j];
            out->sp_vals[out->sp_nnz] = sign * b->sp_vals[j];
            out->sp_nnz++;
            j++;
        }
        return out;
    }

    out = mat3d_alloc_internal(a->depth, a->rows, a->cols, DG_MAT_DENSE, a->pool_mode);
    if (out == NULL) return NULL;
    total = a->depth * a->rows * a->cols;

    if (a->storage == DG_MAT_DENSE) {
        memcpy(out->data, a->data, total * sizeof(double));
    } else {
        for (i = 0; i < a->sp_nnz; i++) out->data[a->sp_keys[i]] = a->sp_vals[i];
    }
    if (b->storage == DG_MAT_DENSE) {
        for (i = 0; i < total; i++) out->data[i] += sign * b->data[i];
    } else {
        for (i = 0; i < b->sp_nnz; i++) out->data[b->sp_keys[i]] += sign * b->sp_vals[i];
    }
    return out;
}

dg_mat3d EXPORT *dg_mat3d_add(const dg_mat3d *a, const dg_mat3d *b)
{
    return mat3d_add_sub_impl(a, b, 1.0);
}

dg_mat3d EXPORT *dg_mat3d_sub(const dg_mat3d *a, const dg_mat3d *b)
{
    return mat3d_add_sub_impl(a, b, -1.0);
}

dg_mat3d EXPORT *dg_mat3d_hadamard(const dg_mat3d *a, const dg_mat3d *b)
{
    dg_mat3d *out;
    size_t i;
    size_t j;
    size_t total;

    if (a == NULL || b == NULL ||
        a->depth != b->depth || a->rows != b->rows || a->cols != b->cols) {
        return NULL;
    }

    if (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_SPARSE) {
        size_t cap_est = (a->sp_nnz < b->sp_nnz) ? a->sp_nnz : b->sp_nnz;
        out = mat3d_alloc_internal(a->depth, a->rows, a->cols, DG_MAT_SPARSE, a->pool_mode);
        if (out == NULL) return NULL;
        if (cap_est > 0) {
            if (mat_sparse_ensure_cap(&out->sp_keys, &out->sp_vals, 0, &out->sp_cap,
                                      out->pool_mode, &out->buf_pooled, cap_est) != DG_MAT_OK) {
                dg_mat3d_kill(out);
                return NULL;
            }
        }
        i = 0;
        j = 0;
        while (i < a->sp_nnz && j < b->sp_nnz) {
            if (a->sp_keys[i] < b->sp_keys[j]) {
                i++;
            } else if (b->sp_keys[j] < a->sp_keys[i]) {
                j++;
            } else {
                double v = a->sp_vals[i] * b->sp_vals[j];
                if (v != 0.0) {
                    out->sp_keys[out->sp_nnz] = a->sp_keys[i];
                    out->sp_vals[out->sp_nnz] = v;
                    out->sp_nnz++;
                }
                i++;
                j++;
            }
        }
        return out;
    }

    out = mat3d_alloc_internal(a->depth, a->rows, a->cols, DG_MAT_DENSE, a->pool_mode);
    if (out == NULL) return NULL;
    total = a->depth * a->rows * a->cols;

    if (a->storage == DG_MAT_DENSE && b->storage == DG_MAT_DENSE) {
        for (i = 0; i < total; i++) {
            out->data[i] = a->data[i] * b->data[i];
        }
    } else if (a->storage == DG_MAT_SPARSE) {
        for (i = 0; i < a->sp_nnz; i++) {
            out->data[a->sp_keys[i]] = a->sp_vals[i] * b->data[a->sp_keys[i]];
        }
    } else {
        for (i = 0; i < b->sp_nnz; i++) {
            out->data[b->sp_keys[i]] = a->data[b->sp_keys[i]] * b->sp_vals[i];
        }
    }
    return out;
}

void EXPORT dg_mat3d_scale_inplace(dg_mat3d *m, double s)
{
    size_t i;
    size_t total;

    if (m == NULL) return;
    if (s == 0.0) {
        dg_mat3d_clear(m);
        return;
    }
    if (m->storage == DG_MAT_DENSE) {
        total = m->depth * m->rows * m->cols;
        for (i = 0; i < total; i++) m->data[i] *= s;
    } else {
        for (i = 0; i < m->sp_nnz; i++) m->sp_vals[i] *= s;
    }
}

dg_mat3d EXPORT *dg_mat3d_scale(const dg_mat3d *m, double s)
{
    dg_mat3d *out = dg_mat3d_clone(m);
    if (out != NULL) {
        dg_mat3d_scale_inplace(out, s);
    }
    return out;
}

dg_mat3d EXPORT *dg_mat3d_batch_mul(const dg_mat3d *a, const dg_mat3d *b)
{
    dg_mat3d *out;
    dg_mat_storage out_st;
    size_t z;

    if (a == NULL || b == NULL || a->depth != b->depth || a->cols != b->rows) {
        return NULL;
    }
    out_st = (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_SPARSE)
             ? DG_MAT_SPARSE : DG_MAT_DENSE;
    out = mat3d_alloc_internal(a->depth, a->rows, b->cols, out_st, a->pool_mode);
    if (out == NULL) {
        return NULL;
    }
    for (z = 0; z < a->depth; z++) {
        dg_mat2d *sa = dg_mat3d_extract_slice(a, z);
        dg_mat2d *sb = dg_mat3d_extract_slice(b, z);
        dg_mat2d *sc = (sa != NULL && sb != NULL) ? dg_mat2d_mul(sa, sb) : NULL;
        int rc = (sc != NULL) ? dg_mat3d_set_slice(out, z, sc) : DG_MAT_ERR_NOMEM;
        dg_mat2d_kill(sa);
        dg_mat2d_kill(sb);
        dg_mat2d_kill(sc);
        if (rc != DG_MAT_OK) {
            dg_mat3d_kill(out);
            return NULL;
        }
    }
    return out;
}

dg_mat3d EXPORT *dg_mat3d_permute(const dg_mat3d *m, int axis0, int axis1, int axis2)
{
    size_t dims[3];
    size_t odims[3];
    dg_mat3d *out;
    size_t z;
    size_t r;
    size_t c;
    size_t i;

    if (m == NULL) {
        return NULL;
    }
    /* Validate permutation of {0, 1, 2} */
    if (axis0 < 0 || axis0 > 2 || axis1 < 0 || axis1 > 2 || axis2 < 0 || axis2 > 2 ||
        axis0 == axis1 || axis0 == axis2 || axis1 == axis2) {
        return NULL;
    }

    dims[0] = m->depth;
    dims[1] = m->rows;
    dims[2] = m->cols;
    odims[0] = dims[axis0];
    odims[1] = dims[axis1];
    odims[2] = dims[axis2];

    out = mat3d_alloc_internal(odims[0], odims[1], odims[2], m->storage, m->pool_mode);
    if (out == NULL) {
        return NULL;
    }

    if (m->storage == DG_MAT_DENSE) {
        for (z = 0; z < m->depth; z++) {
            for (r = 0; r < m->rows; r++) {
                for (c = 0; c < m->cols; c++) {
                    size_t idx[3];
                    size_t dst_key;
                    idx[0] = z;
                    idx[1] = r;
                    idx[2] = c;
                    dst_key = ((idx[axis0] * odims[1]) + idx[axis1]) * odims[2] + idx[axis2];
                    out->data[dst_key] = m->data[((z * m->rows) + r) * m->cols + c];
                }
            }
        }
    } else {
        size_t plane = m->rows * m->cols;
        for (i = 0; i < m->sp_nnz; i++) {
            size_t key = m->sp_keys[i];
            size_t idx[3];
            idx[0] = key / plane;
            idx[1] = (key % plane) / m->cols;
            idx[2] = key % m->cols;
            if (dg_mat3d_set(out, idx[axis0], idx[axis1], idx[axis2], m->sp_vals[i]) != DG_MAT_OK) {
                dg_mat3d_kill(out);
                return NULL;
            }
        }
    }
    return out;
}

dg_mat3d EXPORT *dg_mat3d_transpose_slices(const dg_mat3d *m)
{
    return dg_mat3d_permute(m, 0, 2, 1);
}

dg_mat3d EXPORT *dg_mat3d_inverse_slices(const dg_mat3d *m, double eps)
{
    dg_mat3d *out;
    size_t z;

    if (m == NULL || m->rows != m->cols) {
        return NULL;
    }
    out = mat3d_alloc_internal(m->depth, m->rows, m->cols, m->storage, m->pool_mode);
    if (out == NULL) {
        return NULL;
    }
    for (z = 0; z < m->depth; z++) {
        dg_mat2d *s = dg_mat3d_extract_slice(m, z);
        dg_mat2d *inv = (s != NULL) ? dg_mat2d_inverse(s, eps) : NULL;
        int rc = (inv != NULL) ? dg_mat3d_set_slice(out, z, inv) : DG_MAT_ERR_SINGULAR;
        dg_mat2d_kill(s);
        dg_mat2d_kill(inv);
        if (rc != DG_MAT_OK) {
            dg_mat3d_kill(out);
            return NULL;
        }
    }
    return out;
}

double EXPORT dg_mat3d_frobenius_norm(const dg_mat3d *m)
{
    double sum = 0.0;
    size_t i;
    size_t total;

    if (m == NULL) return 0.0;
    if (m->storage == DG_MAT_SPARSE) {
        for (i = 0; i < m->sp_nnz; i++) sum += m->sp_vals[i] * m->sp_vals[i];
        return sqrt(sum);
    }
    total = m->depth * m->rows * m->cols;
    for (i = 0; i < total; i++) sum += m->data[i] * m->data[i];
    return sqrt(sum);
}

int EXPORT dg_mat3d_equals(const dg_mat3d *a, const dg_mat3d *b, double eps)
{
    size_t i;
    size_t total;

    if (a == NULL || b == NULL) return 0;
    if (a->depth != b->depth || a->rows != b->rows || a->cols != b->cols) return 0;
    eps = mat_norm_eps(eps);

    if (a->storage == DG_MAT_DENSE && b->storage == DG_MAT_DENSE) {
        total = a->depth * a->rows * a->cols;
        for (i = 0; i < total; i++) {
            if (fabs(a->data[i] - b->data[i]) > eps) return 0;
        }
        return 1;
    }
    if (a->storage == DG_MAT_SPARSE && b->storage == DG_MAT_SPARSE) {
        size_t ia = 0;
        size_t ib = 0;
        while (ia < a->sp_nnz && ib < b->sp_nnz) {
            if (a->sp_keys[ia] == b->sp_keys[ib]) {
                if (fabs(a->sp_vals[ia] - b->sp_vals[ib]) > eps) return 0;
                ia++;
                ib++;
            } else if (a->sp_keys[ia] < b->sp_keys[ib]) {
                if (fabs(a->sp_vals[ia++]) > eps) return 0;
            } else {
                if (fabs(b->sp_vals[ib++]) > eps) return 0;
            }
        }
        while (ia < a->sp_nnz) { if (fabs(a->sp_vals[ia++]) > eps) return 0; }
        while (ib < b->sp_nnz) { if (fabs(b->sp_vals[ib++]) > eps) return 0; }
        return 1;
    }

    {
        size_t z;
        size_t r;
        size_t c;
        for (z = 0; z < a->depth; z++) {
            for (r = 0; r < a->rows; r++) {
                for (c = 0; c < a->cols; c++) {
                    if (fabs(dg_mat3d_get(a, z, r, c) - dg_mat3d_get(b, z, r, c)) > eps) {
                        return 0;
                    }
                }
            }
        }
    }
    return 1;
}

unsigned int EXPORT dg_mat3d_classify(const dg_mat3d *m, double eps)
{
    unsigned int acc = 0;
    size_t z;

    if (m == NULL) {
        return DG_MAT_KIND_NONE;
    }
    for (z = 0; z < m->depth; z++) {
        dg_mat2d *s = dg_mat3d_extract_slice(m, z);
        unsigned int sk;
        if (s == NULL) {
            return DG_MAT_KIND_NONE;
        }
        sk = dg_mat2d_classify(s, eps);
        dg_mat2d_kill(s);
        if (z == 0) {
            acc = sk;
        } else {
            acc &= sk;
        }
    }
    return acc;
}

int EXPORT dg_mat3d_is_null(const dg_mat3d *m, double eps)
{
    size_t i;
    size_t total;

    if (m == NULL) return 0;
    eps = mat_norm_eps(eps);
    if (m->storage == DG_MAT_SPARSE) {
        for (i = 0; i < m->sp_nnz; i++) {
            if (fabs(m->sp_vals[i]) > eps) return 0;
        }
        return 1;
    }
    total = m->depth * m->rows * m->cols;
    for (i = 0; i < total; i++) {
        if (fabs(m->data[i]) > eps) return 0;
    }
    return 1;
}

int EXPORT dg_mat3d_is_diagonal(const dg_mat3d *m, double eps)      { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_DIAGONAL) ? 1 : 0; }
int EXPORT dg_mat3d_is_scalar(const dg_mat3d *m, double eps)        { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_SCALAR) ? 1 : 0; }
int EXPORT dg_mat3d_is_identity(const dg_mat3d *m, double eps)      { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_IDENTITY) ? 1 : 0; }
int EXPORT dg_mat3d_is_upper_tri(const dg_mat3d *m, double eps)     { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_UPPER_TRI) ? 1 : 0; }
int EXPORT dg_mat3d_is_lower_tri(const dg_mat3d *m, double eps)     { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_LOWER_TRI) ? 1 : 0; }
int EXPORT dg_mat3d_is_staircase(const dg_mat3d *m, double eps)     { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_STAIRCASE) ? 1 : 0; }
int EXPORT dg_mat3d_is_symmetric(const dg_mat3d *m, double eps)     { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_SYMMETRIC) ? 1 : 0; }
int EXPORT dg_mat3d_is_antisymmetric(const dg_mat3d *m, double eps) { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_ANTISYMMETRIC) ? 1 : 0; }
int EXPORT dg_mat3d_is_invertible(const dg_mat3d *m, double eps)    { return (dg_mat3d_classify(m, eps) & DG_MAT_KIND_INVERTIBLE) ? 1 : 0; }

void EXPORT dg_mat3d_dump(const dg_mat3d *m, FILE *fp)
{
    size_t z;
    size_t r;
    size_t c;

    if (fp == NULL) {
        fp = stdout;
    }
    if (m == NULL) {
        fprintf(fp, "dg_mat3d(NULL)\n");
        return;
    }
    fprintf(fp, "dg_mat3d[%lu x %lu x %lu] (%s, pooled=%d, nnz=%lu):\n",
            (unsigned long)m->depth, (unsigned long)m->rows, (unsigned long)m->cols,
            (m->storage == DG_MAT_SPARSE) ? "sparse" : "dense",
            m->pool_mode, (unsigned long)dg_mat3d_nnz(m));
    for (z = 0; z < m->depth; z++) {
        fprintf(fp, "  Slice z=%lu:\n", (unsigned long)z);
        for (r = 0; r < m->rows; r++) {
            fprintf(fp, "    [");
            for (c = 0; c < m->cols; c++) {
                fprintf(fp, "%s%8.4f", (c > 0) ? ", " : "", dg_mat3d_get(m, z, r, c));
            }
            fprintf(fp, "]\n");
        }
    }
}
