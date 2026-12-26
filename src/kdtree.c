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
 * @file kdtree.c
 * @brief Arbitrary-dimension K-D Tree spatial index & geodesic helpers (ANSI C89).
 */

#include "libdglib.h"
#include "kdtree.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define KD_PI          3.14159265358979323846
#define KD_DEG2RAD     (KD_PI / 180.0)
#define KD_INLINE_CAP  128

typedef struct kd_stack_item {
    const kd_node *node;
    double         min_dist_sq; /* Lower bound on distance to subtree (for NN pruning) */
} kd_stack_item;

typedef struct kd_stack {
    kd_stack_item  inline_buf[KD_INLINE_CAP];
    kd_stack_item *items;
    size_t         len;
    size_t         cap;
} kd_stack;

static void kd_stack_init(kd_stack *st)
{
    st->items = st->inline_buf;
    st->len   = 0;
    st->cap   = KD_INLINE_CAP;
}

static void kd_stack_free(kd_stack *st)
{
    if (st->items != st->inline_buf) {
        g_dg_alloc.free_fn(st->items);
        st->items = st->inline_buf;
    }
    st->len = 0;
    st->cap = KD_INLINE_CAP;
}

static int kd_stack_push(kd_stack *st, const kd_node *node, double min_dist_sq)
{
    if (st->len >= st->cap) {
        size_t new_cap;
        kd_stack_item *tmp;

        if (st->cap > ((size_t)-1) / (2 * sizeof(kd_stack_item))) {
            return -1;
        }
        new_cap = st->cap * 2;
        if (st->items == st->inline_buf) {
            tmp = (kd_stack_item *)g_dg_alloc.malloc_fn(new_cap * sizeof(kd_stack_item));
            if (tmp == NULL) {
                return -1;
            }
            memcpy(tmp, st->inline_buf, st->len * sizeof(kd_stack_item));
        } else {
            tmp = (kd_stack_item *)g_dg_alloc.realloc_fn(st->items, new_cap * sizeof(kd_stack_item));
            if (tmp == NULL) {
                return -1;
            }
        }
        st->items = tmp;
        st->cap   = new_cap;
    }
    st->items[st->len].node        = node;
    st->items[st->len].min_dist_sq = min_dist_sq;
    st->len++;
    return 0;
}

static double kd_dist_sq(const double *a, const double *b, int dims)
{
    double sum = 0.0;
    int i;
    for (i = 0; i < dims; i++) {
        double d = a[i] - b[i];
        sum += d * d;
    }
    return sum;
}

static kd_node *kd_alloc_node(int dims, const double *coords, void *data, int axis)
{
    size_t sz;
    kd_node *n;

    if (dims < 1) {
        return NULL;
    }
    sz = sizeof(kd_node) + (size_t)(dims - 1) * sizeof(double);
    n = (kd_node *)g_dg_alloc.malloc_fn(sz);
    if (n == NULL) {
        return NULL;
    }
    n->data  = data;
    n->left  = NULL;
    n->right = NULL;
    n->axis  = axis;
    memcpy(n->coords, coords, (size_t)dims * sizeof(double));
    return n;
}

/****************************************************************************
 * Lifecycle, insertion, & in-place median rebalancing
 ****************************************************************************/
kdtree EXPORT *kdtree_init(int dims, kd_free free_fn)
{
    kdtree *kd;

    if (dims < 1) {
        return NULL;
    }
    kd = (kdtree *)g_dg_alloc.malloc_fn(sizeof(kdtree));
    if (kd == NULL) {
        return NULL;
    }
    kd->root     = NULL;
    kd->size     = 0;
    kd->dims     = dims;
    kd->free_fn  = free_fn;
    kd->user_ctx = NULL;
    return kd;
}

void EXPORT kdtree_clear(kdtree *kd, void *user_ctx)
{
    kd_node *cur;
    void *ctx;

    if (kd == NULL) {
        return;
    }

    ctx = (user_ctx != NULL) ? user_ctx : kd->user_ctx;

    /* O(1)-space, O(n)-time iterative teardown via right-rotation flattening */
    cur = kd->root;
    while (cur != NULL) {
        if (cur->left != NULL) {
            kd_node *left = cur->left;
            cur->left   = left->right;
            left->right = cur;
            cur = left;
        } else {
            kd_node *next = cur->right;
            if (kd->free_fn != NULL) {
                kd->free_fn(cur->data, ctx);
            }
            g_dg_alloc.free_fn(cur);
            cur = next;
        }
    }

    kd->root = NULL;
    kd->size = 0;
}

void EXPORT kdtree_kill(kdtree *kd, void *user_ctx)
{
    if (kd == NULL) {
        return;
    }
    kdtree_clear(kd, user_ctx);
    g_dg_alloc.free_fn(kd);
}

int EXPORT kdtree_insert(kdtree *kd, const double *coords, void *data)
{
    kd_node *n;
    kd_node *cur;
    kd_node *parent;
    int depth;
    int axis;

    if (kd == NULL || coords == NULL) {
        return KDTREE_ERR_INVALID;
    }

    if (kd->root == NULL) {
        n = kd_alloc_node(kd->dims, coords, data, 0);
        if (n == NULL) {
            return KDTREE_ERR_NOMEM;
        }
        kd->root = n;
        kd->size = 1;
        return KDTREE_OK;
    }

    cur    = kd->root;
    parent = NULL;
    depth  = 0;
    while (cur != NULL) {
        parent = cur;
        axis   = cur->axis;
        if (coords[axis] < cur->coords[axis]) {
            cur = cur->left;
        } else {
            cur = cur->right;
        }
        depth++;
    }

    axis = depth % kd->dims;
    n = kd_alloc_node(kd->dims, coords, data, axis);
    if (n == NULL) {
        return KDTREE_ERR_NOMEM;
    }
    if (coords[parent->axis] < parent->coords[parent->axis]) {
        parent->left = n;
    } else {
        parent->right = n;
    }
    kd->size++;
    return KDTREE_OK;
}

/* Quickselect partitioning by arr[i]->coords[axis] with median-of-three pivot */
static void kd_nth_element(kd_node **arr, size_t left, size_t right,
                           size_t nth, int axis)
{
    while (left < right) {
        size_t mid = left + (right - left) / 2;
        size_t i;
        size_t store;
        double pivot_val;
        kd_node *tmp;

        /* Median-of-three ordering of left, mid, right */
        if (arr[mid]->coords[axis] < arr[left]->coords[axis]) {
            tmp = arr[left]; arr[left] = arr[mid]; arr[mid] = tmp;
        }
        if (arr[right]->coords[axis] < arr[left]->coords[axis]) {
            tmp = arr[left]; arr[left] = arr[right]; arr[right] = tmp;
        }
        if (arr[right]->coords[axis] < arr[mid]->coords[axis]) {
            tmp = arr[mid]; arr[mid] = arr[right]; arr[right] = tmp;
        }

        /* Place pivot at right */
        tmp = arr[mid]; arr[mid] = arr[right]; arr[right] = tmp;
        pivot_val = arr[right]->coords[axis];

        /* 3-way Dutch National Flag partition handles duplicate coordinates cleanly */
        {
            size_t lt = left;
            size_t gt = right;
            i = left;
            while (i < gt) {
                double v = arr[i]->coords[axis];
                if (v < pivot_val) {
                    tmp = arr[lt]; arr[lt] = arr[i]; arr[i] = tmp;
                    lt++;
                    i++;
                } else if (v > pivot_val) {
                    gt--;
                    tmp = arr[i]; arr[i] = arr[gt]; arr[gt] = tmp;
                } else {
                    i++;
                }
            }
            /* Move pivot from right into [gt] */
            tmp = arr[gt]; arr[gt] = arr[right]; arr[right] = tmp;
            store = gt;

            if (nth < lt) {
                if (lt == 0) {
                    break;
                }
                right = lt - 1;
            } else if (nth <= store) {
                break;
            } else {
                left = store + 1;
            }
        }
    }
}

static kd_node *kd_build_balanced(kd_node **arr, size_t lo, size_t hi,
                                  int depth, int dims)
{
    size_t mid;
    int axis;
    kd_node *root;

    if (lo > hi) {
        return NULL;
    }
    axis = depth % dims;
    if (lo == hi) {
        root = arr[lo];
        root->left  = NULL;
        root->right = NULL;
        root->axis  = axis;
        return root;
    }

    mid = lo + (hi - lo) / 2;
    kd_nth_element(arr, lo, hi, mid, axis);

    root = arr[mid];
    root->axis  = axis;
    root->left  = (mid > lo) ? kd_build_balanced(arr, lo, mid - 1, depth + 1, dims) : NULL;
    root->right = (mid < hi) ? kd_build_balanced(arr, mid + 1, hi, depth + 1, dims) : NULL;
    return root;
}

int EXPORT kdtree_rebalance(kdtree *kd)
{
    kd_node **arr;
    kd_stack st;
    size_t count;

    if (kd == NULL) {
        return KDTREE_ERR_INVALID;
    }
    if (kd->size <= 2 || kd->root == NULL) {
        return KDTREE_OK;
    }

    arr = (kd_node **)g_dg_alloc.malloc_fn(kd->size * sizeof(kd_node *));
    if (arr == NULL) {
        return KDTREE_ERR_NOMEM;
    }

    kd_stack_init(&st);
    count = 0;
    if (kd_stack_push(&st, kd->root, 0.0) != 0) {
        kd_stack_free(&st);
        g_dg_alloc.free_fn(arr);
        return KDTREE_ERR_NOMEM;
    }

    while (st.len > 0) {
        kd_node *n = (kd_node *)st.items[--st.len].node;
        if (count < kd->size) {
            arr[count++] = n;
        }
        if (n->right != NULL && kd_stack_push(&st, n->right, 0.0) != 0) {
            kd_stack_free(&st);
            g_dg_alloc.free_fn(arr);
            return KDTREE_ERR_NOMEM;
        }
        if (n->left != NULL && kd_stack_push(&st, n->left, 0.0) != 0) {
            kd_stack_free(&st);
            g_dg_alloc.free_fn(arr);
            return KDTREE_ERR_NOMEM;
        }
    }
    kd_stack_free(&st);

    if (count > 0) {
        kd->root = kd_build_balanced(arr, 0, count - 1, 0, kd->dims);
        kd->size = count;
    }
    g_dg_alloc.free_fn(arr);
    return KDTREE_OK;
}

size_t EXPORT kdtree_size(const kdtree *kd)
{
    return (kd != NULL) ? kd->size : 0;
}

int EXPORT kdtree_dims(const kdtree *kd)
{
    return (kd != NULL) ? kd->dims : 0;
}

int EXPORT kdtree_is_empty(const kdtree *kd)
{
    return (kd == NULL || kd->size == 0) ? 1 : 0;
}

/****************************************************************************
 * Spatial queries (1-NN, K-NN, Radius, Bounding Box, & Iteration)
 ****************************************************************************/
int EXPORT kdtree_nearest(const kdtree *kd, const double *target, kd_result *out)
{
    kd_stack st;
    const kd_node *best_node;
    double best_dsq;
    int dims;

    if (kd == NULL || kd->root == NULL || target == NULL || out == NULL) {
        return 0;
    }

    dims      = kd->dims;
    best_node = kd->root;
    best_dsq  = kd_dist_sq(kd->root->coords, target, dims);

    kd_stack_init(&st);
    if (kd_stack_push(&st, kd->root, 0.0) != 0) {
        kd_stack_free(&st);
        return 0;
    }

    while (st.len > 0) {
        kd_stack_item it = st.items[--st.len];
        const kd_node *n = it.node;
        double dsq;
        double diff;
        double diff_sq;
        const kd_node *near_child;
        const kd_node *far_child;

        if (it.min_dist_sq >= best_dsq) {
            continue;
        }

        dsq = kd_dist_sq(n->coords, target, dims);
        if (dsq < best_dsq) {
            best_dsq  = dsq;
            best_node = n;
        }

        diff = target[n->axis] - n->coords[n->axis];
        if (diff < 0.0) {
            near_child = n->left;
            far_child  = n->right;
        } else {
            near_child = n->right;
            far_child  = n->left;
        }

        /* Push far child first so near child is popped and explored first */
        diff_sq = diff * diff;
        if (far_child != NULL && diff_sq < best_dsq) {
            if (kd_stack_push(&st, far_child, diff_sq) != 0) {
                break;
            }
        }
        if (near_child != NULL) {
            if (kd_stack_push(&st, near_child, 0.0) != 0) {
                break;
            }
        }
    }

    kd_stack_free(&st);

    out->data    = best_node->data;
    out->coords  = best_node->coords;
    out->dist_sq = best_dsq;
    out->dist    = sqrt(best_dsq);
    return 1;
}

/* Max-heap helpers for K-NN (heap[0] holds the farthest of the current K best) */
static void kd_heap_sift_up(kd_result *heap, size_t idx)
{
    while (idx > 0) {
        size_t parent = (idx - 1) / 2;
        if (heap[parent].dist_sq >= heap[idx].dist_sq) {
            break;
        }
        {
            kd_result tmp = heap[parent];
            heap[parent] = heap[idx];
            heap[idx]    = tmp;
        }
        idx = parent;
    }
}

static void kd_heap_sift_down(kd_result *heap, size_t count, size_t idx)
{
    for (;;) {
        size_t left = 2 * idx + 1;
        size_t right = left + 1;
        size_t largest = idx;

        if (left < count && heap[left].dist_sq > heap[largest].dist_sq) {
            largest = left;
        }
        if (right < count && heap[right].dist_sq > heap[largest].dist_sq) {
            largest = right;
        }
        if (largest == idx) {
            break;
        }
        {
            kd_result tmp = heap[idx];
            heap[idx]     = heap[largest];
            heap[largest] = tmp;
        }
        idx = largest;
    }
}

size_t EXPORT kdtree_knn(const kdtree *kd, const double *target,
                         size_t k, kd_result *out)
{
    kd_stack st;
    size_t count;
    size_t i;
    int dims;

    if (kd == NULL || kd->root == NULL || target == NULL || out == NULL || k == 0) {
        return 0;
    }

    if (k == 1) {
        return (size_t)kdtree_nearest(kd, target, out);
    }

    dims  = kd->dims;
    count = 0;

    kd_stack_init(&st);
    if (kd_stack_push(&st, kd->root, 0.0) != 0) {
        kd_stack_free(&st);
        return 0;
    }

    while (st.len > 0) {
        kd_stack_item it = st.items[--st.len];
        const kd_node *n = it.node;
        double dsq;
        double diff;
        double diff_sq;
        const kd_node *near_child;
        const kd_node *far_child;

        if (count == k && it.min_dist_sq >= out[0].dist_sq) {
            continue;
        }

        dsq = kd_dist_sq(n->coords, target, dims);
        if (count < k) {
            out[count].data    = n->data;
            out[count].coords  = n->coords;
            out[count].dist_sq = dsq;
            out[count].dist    = 0.0;
            kd_heap_sift_up(out, count);
            count++;
        } else if (dsq < out[0].dist_sq) {
            out[0].data    = n->data;
            out[0].coords  = n->coords;
            out[0].dist_sq = dsq;
            out[0].dist    = 0.0;
            kd_heap_sift_down(out, count, 0);
        }

        diff = target[n->axis] - n->coords[n->axis];
        if (diff < 0.0) {
            near_child = n->left;
            far_child  = n->right;
        } else {
            near_child = n->right;
            far_child  = n->left;
        }

        diff_sq = diff * diff;
        if (far_child != NULL && (count < k || diff_sq < out[0].dist_sq)) {
            if (kd_stack_push(&st, far_child, diff_sq) != 0) {
                break;
            }
        }
        if (near_child != NULL) {
            if (kd_stack_push(&st, near_child, 0.0) != 0) {
                break;
            }
        }
    }

    kd_stack_free(&st);

    /* Heapsort in-place to ascending distance order */
    for (i = count; i > 1; i--) {
        kd_result tmp = out[0];
        out[0]     = out[i - 1];
        out[i - 1] = tmp;
        kd_heap_sift_down(out, i - 1, 0);
    }
    for (i = 0; i < count; i++) {
        out[i].dist = sqrt(out[i].dist_sq);
    }
    return count;
}

int EXPORT kdtree_radius(const kdtree *kd, const double *center, double radius,
                         kd_visit visit, void *user_ctx)
{
    kd_stack st;
    double r_sq;
    int dims;
    int rc;

    if (kd == NULL || center == NULL || visit == NULL || radius < 0.0) {
        return KDTREE_ERR_INVALID;
    }
    if (kd->root == NULL) {
        return 0;
    }

    dims = kd->dims;
    r_sq = radius * radius;
    rc   = 0;

    kd_stack_init(&st);
    if (kd_stack_push(&st, kd->root, 0.0) != 0) {
        kd_stack_free(&st);
        return KDTREE_ERR_NOMEM;
    }

    while (st.len > 0) {
        const kd_node *n = st.items[--st.len].node;
        double dsq = kd_dist_sq(n->coords, center, dims);
        double diff;

        if (dsq <= r_sq) {
            rc = visit(n->data, n->coords, sqrt(dsq), user_ctx);
            if (rc != 0) {
                break;
            }
        }

        diff = center[n->axis] - n->coords[n->axis];
        if (n->right != NULL && diff >= -radius) {
            if (kd_stack_push(&st, n->right, 0.0) != 0) {
                rc = KDTREE_ERR_NOMEM;
                break;
            }
        }
        if (n->left != NULL && diff <= radius) {
            if (kd_stack_push(&st, n->left, 0.0) != 0) {
                rc = KDTREE_ERR_NOMEM;
                break;
            }
        }
    }

    kd_stack_free(&st);
    return rc;
}

int EXPORT kdtree_range_box(const kdtree *kd, const double *min_bounds,
                            const double *max_bounds,
                            kd_visit visit, void *user_ctx)
{
    kd_stack st;
    int dims;
    int i;
    int rc;

    if (kd == NULL || min_bounds == NULL || max_bounds == NULL || visit == NULL) {
        return KDTREE_ERR_INVALID;
    }
    dims = kd->dims;
    for (i = 0; i < dims; i++) {
        if (min_bounds[i] > max_bounds[i]) {
            return 0;
        }
    }
    if (kd->root == NULL) {
        return 0;
    }

    rc = 0;
    kd_stack_init(&st);
    if (kd_stack_push(&st, kd->root, 0.0) != 0) {
        kd_stack_free(&st);
        return KDTREE_ERR_NOMEM;
    }

    while (st.len > 0) {
        const kd_node *n = st.items[--st.len].node;
        int inside = 1;
        int ax = n->axis;

        for (i = 0; i < dims; i++) {
            if (n->coords[i] < min_bounds[i] || n->coords[i] > max_bounds[i]) {
                inside = 0;
                break;
            }
        }
        if (inside) {
            rc = visit(n->data, n->coords, 0.0, user_ctx);
            if (rc != 0) {
                break;
            }
        }

        if (n->right != NULL && max_bounds[ax] >= n->coords[ax]) {
            if (kd_stack_push(&st, n->right, 0.0) != 0) {
                rc = KDTREE_ERR_NOMEM;
                break;
            }
        }
        if (n->left != NULL && min_bounds[ax] <= n->coords[ax]) {
            if (kd_stack_push(&st, n->left, 0.0) != 0) {
                rc = KDTREE_ERR_NOMEM;
                break;
            }
        }
    }

    kd_stack_free(&st);
    return rc;
}

int EXPORT kdtree_foreach(const kdtree *kd, kd_visit visit, void *user_ctx)
{
    kd_stack st;
    int rc;

    if (kd == NULL || visit == NULL) {
        return KDTREE_ERR_INVALID;
    }
    if (kd->root == NULL) {
        return 0;
    }

    rc = 0;
    kd_stack_init(&st);
    if (kd_stack_push(&st, kd->root, 0.0) != 0) {
        kd_stack_free(&st);
        return KDTREE_ERR_NOMEM;
    }

    while (st.len > 0) {
        const kd_node *n = st.items[--st.len].node;
        rc = visit(n->data, n->coords, 0.0, user_ctx);
        if (rc != 0) {
            break;
        }
        if (n->right != NULL && kd_stack_push(&st, n->right, 0.0) != 0) {
            rc = KDTREE_ERR_NOMEM;
            break;
        }
        if (n->left != NULL && kd_stack_push(&st, n->left, 0.0) != 0) {
            rc = KDTREE_ERR_NOMEM;
            break;
        }
    }

    kd_stack_free(&st);
    return rc;
}

/****************************************************************************
 * Geodesic / Aviation Lat-Lon Helpers (3D Unit-Sphere ECEF & Haversine)
 ****************************************************************************/
void EXPORT kdtree_geo_to_ecef(double lat_deg, double lon_deg, double out_xyz[3])
{
    double lat;
    double lon;
    double clat;

    if (out_xyz == NULL) {
        return;
    }
    lat  = lat_deg * KD_DEG2RAD;
    lon  = lon_deg * KD_DEG2RAD;
    clat = cos(lat);
    out_xyz[0] = clat * cos(lon);
    out_xyz[1] = clat * sin(lon);
    out_xyz[2] = sin(lat);
}

double EXPORT kdtree_haversine_km(double lat1_deg, double lon1_deg,
                                  double lat2_deg, double lon2_deg)
{
    double lat1 = lat1_deg * KD_DEG2RAD;
    double lat2 = lat2_deg * KD_DEG2RAD;
    double dlat = (lat2_deg - lat1_deg) * KD_DEG2RAD;
    double dlon = (lon2_deg - lon1_deg) * KD_DEG2RAD;
    double sdlat = sin(dlat * 0.5);
    double sdlon = sin(dlon * 0.5);
    double a = sdlat * sdlat + cos(lat1) * cos(lat2) * sdlon * sdlon;
    double c;

    if (a < 0.0) {
        a = 0.0;
    } else if (a > 1.0) {
        a = 1.0;
    }
    c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
    return KDTREE_EARTH_RADIUS_KM * c;
}

double EXPORT kdtree_haversine_nm(double lat1_deg, double lon1_deg,
                                  double lat2_deg, double lon2_deg)
{
    return kdtree_haversine_km(lat1_deg, lon1_deg, lat2_deg, lon2_deg) / KDTREE_KM_PER_NM;
}

double EXPORT kdtree_km_to_chord(double km)
{
    double half_angle;
    if (km <= 0.0) {
        return 0.0;
    }
    half_angle = (km / KDTREE_EARTH_RADIUS_KM) * 0.5;
    if (half_angle >= KD_PI * 0.5) {
        return 2.0;
    }
    return 2.0 * sin(half_angle);
}

double EXPORT kdtree_chord_to_km(double chord)
{
    double half;
    if (chord <= 0.0) {
        return 0.0;
    }
    half = chord * 0.5;
    if (half >= 1.0) {
        return KDTREE_EARTH_RADIUS_KM * KD_PI;
    }
    return 2.0 * KDTREE_EARTH_RADIUS_KM * asin(half);
}
