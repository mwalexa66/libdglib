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
 * @file kdtree.h
 * @brief Arbitrary-dimension K-D Tree spatial index with exact 1-NN, K-NN,
 *        radius search, orthogonal bounding-box query, in-place median
 *        rebalancing, and geodesic (lat/lon <-> 3D ECEF) helpers.
 *
 * Features:
 *  - Supports any dimension @c dims >= 1 (2D planar, 3D Euclidean / Earth
 *    unit-sphere ECEF, or higher-dimensional feature vectors) with a single
 *    heap allocation per node.
 *  - Branch-and-bound pruning for exact 1-Nearest Neighbor (kdtree_nearest()),
 *    sorted K-Nearest Neighbors (kdtree_knn()), Euclidean hypersphere search
 *    (kdtree_radius()), and axis-aligned bounding-box search
 *    (kdtree_range_box()).
 *  - In-place O(n log n) median-split rebalancing (kdtree_rebalance()) that
 *    relinks existing nodes without reallocating them.
 *  - O(1)-space non-recursive tree destruction and stack-overflow-safe
 *    iterative traversals.
 *  - Built-in WGS-84 mean-radius geodesic helpers (kdtree_geo_to_ecef(),
 *    kdtree_haversine_km(), kdtree_haversine_nm(), kdtree_km_to_chord(),
 *    kdtree_chord_to_km()) for exact global lat/lon nearest-waypoint & radius
 *    queries across the antimeridian and poles.
 *  - Mutable @c user_ctx forwarded to destructor and visitor callbacks.
 *  - Strictly ANSI C89/C90 compliant.
 */

#ifndef KDTREE_H
#define KDTREE_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup kdtree_status Status Codes & Geodesic Constants
 * @{
 */
#define KDTREE_OK           0  /**< Operation succeeded. */
#define KDTREE_ERR_INVALID -1  /**< Invalid argument (NULL pointer, dims < 1, negative radius). */
#define KDTREE_ERR_NOMEM   -2  /**< Heap allocation failed. */

#define KDTREE_EARTH_RADIUS_KM 6371.0088 /**< Mean Earth radius in kilometers. */
#define KDTREE_KM_PER_NM       1.852     /**< Exact kilometers per international nautical mile. */
/** @} */

/**
 * @brief Optional payload destructor callback invoked by kdtree_clear() / kdtree_kill().
 *
 * @param data     Stored user payload pointer.
 * @param user_ctx Caller context pointer (@c kd->user_ctx).
 */
typedef void (*kd_free)(void *data, void *user_ctx);

/**
 * @brief Visitor callback invoked by kdtree_radius(), kdtree_range_box(), and kdtree_foreach().
 *
 * @param data     Stored user payload pointer.
 * @param coords   Read-only pointer to the node's @c dims coordinates.
 * @param dist     Euclidean distance to query center (for kdtree_radius(); 0.0 otherwise).
 * @param user_ctx Opaque caller context pointer passed to the query routine.
 * @return @c 0 to continue visiting, or non-zero to abort early and return that value.
 */
typedef int (*kd_visit)(void *data, const double *coords, double dist, void *user_ctx);

/**
 * @struct kd_result
 * @brief Result record populated by kdtree_nearest() and kdtree_knn().
 */
typedef struct kd_result {
    void         *data;    /**< Stored user payload pointer of the matched node. */
    const double *coords;  /**< Read-only pointer to the matched node's coordinates. */
    double        dist_sq; /**< Squared Euclidean distance from the query target. */
    double        dist;    /**< Euclidean distance (@c sqrt(dist_sq)) from the query target. */
} kd_result;

/**
 * @struct kd_node
 * @brief Single-allocation K-D tree node holding inline coordinates.
 */
typedef struct kd_node {
    void           *data;      /**< User payload pointer. */
    struct kd_node *left;      /**< Left subtree (coord[axis] < split). */
    struct kd_node *right;     /**< Right subtree (coord[axis] >= split). */
    int             axis;      /**< Splitting dimension in [0, dims - 1]. */
    double          coords[1]; /**< Variable-length inline coordinate array of length @c dims. */
} kd_node;

/**
 * @struct kdtree
 * @brief Arbitrary-dimension K-D tree container descriptor.
 */
typedef struct kdtree {
    kd_node *root;     /**< Root node, or NULL when empty. */
    size_t   size;     /**< Number of stored points. */
    int      dims;     /**< Spatial dimensionality (>= 1). */
    kd_free  free_fn;  /**< Optional payload destructor callback. */
    void    *user_ctx; /**< Mutable caller context forwarded to callbacks. */
} kdtree;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Lifecycle, insertion, & in-place median rebalancing
 * ========================================================================= */

/**
 * @brief Allocate and initialize an empty @p dims-dimensional ::kdtree.
 *
 * @param dims    Number of spatial dimensions (must be >= 1).
 * @param free_fn Optional payload destructor callback (may be @c NULL).
 * @return Newly allocated ::kdtree, or @c NULL on invalid @p dims or OOM.
 */
kdtree EXPORT *kdtree_init(int dims, kd_free free_fn);

/**
 * @brief Remove all nodes from @p kd in O(1) extra space and keep @p kd reusable.
 * @param kd       Target K-D tree (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_fn; if @c NULL, falls back to @c kd->user_ctx.
 */
void EXPORT kdtree_clear(kdtree *kd, void *user_ctx);

/**
 * @brief Remove all nodes from @p kd and free the container descriptor itself.
 * @param kd       Target K-D tree (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c free_fn; if @c NULL, falls back to @c kd->user_ctx.
 */
void EXPORT kdtree_kill(kdtree *kd, void *user_ctx);

/**
 * @brief Insert a point with @c kd->dims coordinates and associated @p data payload.
 *
 * Copies @p coords into the newly allocated node.
 *
 * @param kd     Target K-D tree.
 * @param coords Array of @c kd->dims @c double coordinates (must not be @c NULL).
 * @param data   User payload pointer (may be @c NULL).
 * @return ::KDTREE_OK, ::KDTREE_ERR_INVALID, or ::KDTREE_ERR_NOMEM.
 */
int EXPORT kdtree_insert(kdtree *kd, const double *coords, void *data);

/**
 * @brief Rebuild @p kd in-place into a perfectly balanced median-split K-D tree.
 *
 * Relinks existing ::kd_node pointers in O(n log n) time without reallocating
 * nodes or invoking @c free_fn. Recommended after bulk-loading data for optimal
 * O(log n) query speed.
 *
 * @param kd Target K-D tree.
 * @return ::KDTREE_OK, ::KDTREE_ERR_INVALID, or ::KDTREE_ERR_NOMEM.
 */
int EXPORT kdtree_rebalance(kdtree *kd);

/** @brief Return the number of points stored in @p kd (0 if NULL). */
size_t EXPORT kdtree_size(const kdtree *kd);

/** @brief Return the dimensionality @c dims of @p kd (0 if NULL). */
int EXPORT kdtree_dims(const kdtree *kd);

/** @brief Return @c 1 if @p kd is empty or NULL, @c 0 otherwise. */
int EXPORT kdtree_is_empty(const kdtree *kd);

/* =========================================================================
 * Spatial queries (1-NN, K-NN, Radius, Bounding Box, & Iteration)
 * ========================================================================= */

/**
 * @brief Find the single closest point to @p target using branch-and-bound pruning.
 *
 * @param kd     Target K-D tree.
 * @param target Array of @c kd->dims query coordinates (must not be @c NULL).
 * @param out    Output ::kd_result receiving the nearest neighbor (must not be @c NULL).
 * @return @c 1 if a nearest neighbor was found, @c 0 if @p kd is empty or invalid.
 */
int EXPORT kdtree_nearest(const kdtree *kd, const double *target, kd_result *out);

/**
 * @brief Find up to @p k closest points to @p target, sorted by ascending distance.
 *
 * @param kd     Target K-D tree.
 * @param target Array of @c kd->dims query coordinates (must not be @c NULL).
 * @param k      Maximum number of neighbors to return.
 * @param out    Caller-provided array of at least @p k ::kd_result entries.
 * @return Actual number of neighbors written into @p out (0 .. min(k, kd->size)).
 */
size_t EXPORT kdtree_knn(const kdtree *kd, const double *target,
                         size_t k, kd_result *out);

/**
 * @brief Visit every point within Euclidean @p radius of @p center.
 *
 * @param kd       Target K-D tree.
 * @param center   Array of @c kd->dims query center coordinates.
 * @param radius   Non-negative inclusive Euclidean radius.
 * @param visit    Visitor callback invoked for each point with @c dist <= @p radius.
 * @param user_ctx Opaque caller context pointer passed to @p visit.
 * @return @c 0 on completion, ::KDTREE_ERR_INVALID on bad args, ::KDTREE_ERR_NOMEM
 *         on scratch stack OOM, or @p visit's non-zero early-abort code.
 */
int EXPORT kdtree_radius(const kdtree *kd, const double *center, double radius,
                         kd_visit visit, void *user_ctx);

/**
 * @brief Visit every point inside the axis-aligned box @p min_bounds <= @c p <= @p max_bounds.
 *
 * @param kd         Target K-D tree.
 * @param min_bounds Array of @c kd->dims inclusive minimum bounds.
 * @param max_bounds Array of @c kd->dims inclusive maximum bounds.
 * @param visit      Visitor callback invoked for each point inside the box.
 * @param user_ctx   Opaque caller context pointer passed to @p visit.
 * @return @c 0 on completion, negative error code, or @p visit's non-zero abort code.
 */
int EXPORT kdtree_range_box(const kdtree *kd, const double *min_bounds,
                            const double *max_bounds,
                            kd_visit visit, void *user_ctx);

/**
 * @brief Visit every stored point in @p kd iteratively (pre-order).
 * @return @c 0 on completion, negative error code, or @p visit's non-zero abort code.
 */
int EXPORT kdtree_foreach(const kdtree *kd, kd_visit visit, void *user_ctx);

/* =========================================================================
 * Geodesic / Aviation Lat-Lon Helpers (3D Unit-Sphere ECEF & Haversine)
 * ========================================================================= */

/**
 * @brief Convert geographic latitude/longitude (degrees) to a 3D unit-sphere
 *        ECEF vector @p out_xyz suitable for an exact 3D ::kdtree.
 *
 * Using 3D unit-sphere coordinates avoids flat-earth distortion, pole
 * singularities, and ±180° antimeridian wrap-around bugs.
 *
 * @param lat_deg Latitude in decimal degrees [-90, +90].
 * @param lon_deg Longitude in decimal degrees [-180, +180].
 * @param out_xyz Output 3-element array @c {x, y, z} on the unit sphere.
 */
void EXPORT kdtree_geo_to_ecef(double lat_deg, double lon_deg, double out_xyz[3]);

/**
 * @brief Compute exact great-circle Haversine distance in kilometers.
 */
double EXPORT kdtree_haversine_km(double lat1_deg, double lon1_deg,
                                  double lat2_deg, double lon2_deg);

/**
 * @brief Compute exact great-circle Haversine distance in international nautical miles.
 */
double EXPORT kdtree_haversine_nm(double lat1_deg, double lon1_deg,
                                  double lat2_deg, double lon2_deg);

/**
 * @brief Convert a great-circle surface distance in km to 3D unit-sphere chord
 *        length for exact radius searches with kdtree_radius().
 */
double EXPORT kdtree_km_to_chord(double km);

/**
 * @brief Convert a 3D unit-sphere Euclidean chord distance back to great-circle km.
 */
double EXPORT kdtree_chord_to_km(double chord);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_kdtree.c
 * Beginner walkthrough and benchmark for the @c kdtree spatial index.
 */
#endif /* KDTREE_H */
