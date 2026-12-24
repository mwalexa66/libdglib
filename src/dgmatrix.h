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
 * Poolable 2D and 3D Dense/Sparse Matrix & Linear Algebra Containers
 ******************************************************************************/

/**
 * @file dgmatrix.h
 * @brief High-performance, slab-poolable 2D and 3D dense/sparse matrix containers.
 *
 * Strictly compliant with ANSI C89/C90 and routed directly through ::g_dg_alloc
 * for zero-overhead custom allocator support.
 *
 * ### Key Capabilities
 * - **2D Matrices (::dg_mat2d)** and **3D Matrices / Tensors (::dg_mat3d)**.
 * - **Switchable Tiered Slab Pooling** (matching @c parray): create via
 *   dg_mat2d_init_pooled() / dg_mat3d_init_pooled() or migrate at runtime with
 *   dg_mat2d_use_pool() / dg_mat3d_use_pool(). Released in one call by
 *   dglib_shutdown() (which invokes dg_matrix_pool_shutdown()).
 * - **Dense & Sparse Storage**:
 *   - ::DG_MAT_DENSE: contiguous cache-friendly row-major @c double storage
 *     (cache-blocked @c i-k-j multiplication with zero-skip).
 *   - ::DG_MAT_SPARSE: strictly sorted linear-key compressed arrays enabling
 *     iterative O(log nnz) **binary search** for point get/set, symmetric /
 *     antisymmetric / transpose checks, row-slice lookups, and SpMM/SpMV.
 * - **All Matrix Kinds (Constructors & Fast Predicates / Classifier)**:
 *   null (zero), diagonal, scalar, identity, upper triangular (triangular
 *   superior), lower triangular (triangular inferior), staircase (row echelon),
 *   transposed, symmetric, antisymmetric (skew-symmetric), invertible
 *   (non-singular via LU partial-pivoting min-pivot check with O(n) fast-paths),
 *   sparse, and dense.
 * - **Linear Algebra & Tensor Ops**: add, sub, Hadamard, scale, matrix multiply,
 *   matrix-vector multiply, transpose (out-of-place & in-place), determinant,
 *   inverse, LU-based linear solver (@c A*x = @c b), Gaussian elimination to
 *   staircase (row-echelon) form, rank, trace, Frobenius norm, sorted-row
 *   binary search, 3D slice extraction/insertion, batched 3D multiplication,
 *   3D slice inversion, and general 3D axis permutation.
 */

#ifndef DGMATRIX_H
#define DGMATRIX_H

#include "libdglib.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/**
 * @defgroup dgmatrix_constants Matrix Status Codes & Classification Bitmask
 * @{
 */
#define DG_MAT_OK            0  /**< Operation completed successfully. */
#define DG_MAT_ERR          -1  /**< Invalid argument or bounds error. */
#define DG_MAT_ERR_DIM      -2  /**< Dimension mismatch or non-square matrix. */
#define DG_MAT_ERR_SINGULAR -3  /**< Matrix is singular (non-invertible). */
#define DG_MAT_ERR_NOMEM    -4  /**< Allocation failure or size overflow. */

#define DG_MAT_DEFAULT_EPS  1.0e-12 /**< Default floating-point zero tolerance. */

#define DG_MAT_KIND_NONE           0x0000U /**< No classification bits set. */
#define DG_MAT_KIND_NULL           0x0001U /**< All entries are zero within eps. */
#define DG_MAT_KIND_DIAGONAL       0x0002U /**< Square with all off-diagonal entries zero. */
#define DG_MAT_KIND_SCALAR         0x0004U /**< Diagonal with all diagonal entries equal. */
#define DG_MAT_KIND_IDENTITY       0x0008U /**< Scalar with all diagonal entries == 1. */
#define DG_MAT_KIND_UPPER_TRI      0x0010U /**< Upper triangular (superior): A[r,c]==0 for r > c. */
#define DG_MAT_KIND_LOWER_TRI      0x0020U /**< Lower triangular (inferior): A[r,c]==0 for r < c. */
#define DG_MAT_KIND_STAIRCASE      0x0040U /**< Row-echelon ("staircase") form. */
#define DG_MAT_KIND_SYMMETRIC      0x0080U /**< Square: A[r,c] == A[c,r]. */
#define DG_MAT_KIND_ANTISYMMETRIC  0x0100U /**< Square: A[r,c] == -A[c,r]. */
#define DG_MAT_KIND_INVERTIBLE     0x0200U /**< Square and non-singular (invertible). */
#define DG_MAT_KIND_SPARSE         0x0400U /**< Stored in sorted-key ::DG_MAT_SPARSE format. */
#define DG_MAT_KIND_DENSE          0x0800U /**< Stored in row-major ::DG_MAT_DENSE format. */
#define DG_MAT_KIND_SQUARE         0x1000U /**< Square dimensions (rows == cols). */
/** @} */

/**
 * @enum dg_mat_storage
 * @brief Internal storage layout of a ::dg_mat2d or ::dg_mat3d container.
 */
typedef enum dg_mat_storage {
    DG_MAT_DENSE  = 0, /**< Contiguous row-major dense @c double array. */
    DG_MAT_SPARSE = 1  /**< Sorted linear-key compressed sparse arrays with O(log nnz) binary search. */
} dg_mat_storage;

/**
 * @struct dg_mat2d
 * @brief Poolable 2D double-precision matrix container (dense or sparse).
 */
typedef struct dg_mat2d {
    size_t rows;          /**< Number of rows. */
    size_t cols;          /**< Number of columns. */
    dg_mat_storage storage; /**< Active storage mode (dense or sparse). */
    double *data;         /**< Dense row-major array (@c rows * @c cols), or NULL in sparse mode. */
    size_t data_cap;      /**< Allocated capacity of @c data (in doubles). */
    size_t *sp_keys;      /**< Sorted linear keys @c r*cols + c in sparse mode, or NULL. */
    double *sp_vals;      /**< Parallel non-zero values in sparse mode, or NULL. */
    size_t sp_nnz;        /**< Active number of stored non-zero entries in sparse mode. */
    size_t sp_cap;        /**< Allocated capacity of @c sp_keys / @c sp_vals. */
    int pool_mode;        /**< Non-zero when tiered slab pool backing is requested. */
    int hdr_pooled;       /**< Non-zero if this struct header came from the 2D header slab pool. */
    int buf_pooled;       /**< Non-zero if backing buffer(s) currently reside in slab pools. */
} dg_mat2d;

/**
 * @struct dg_mat3d
 * @brief Poolable 3D double-precision matrix / tensor container (dense or sparse).
 *
 * Indexed as @c (z, r, c) with linear index @c ((z * rows) + r) * cols + c.
 */
typedef struct dg_mat3d {
    size_t depth;         /**< Number of 2D slices (Z dimension). */
    size_t rows;          /**< Rows per slice (Y dimension). */
    size_t cols;          /**< Columns per slice (X dimension). */
    dg_mat_storage storage; /**< Active storage mode (dense or sparse). */
    double *data;         /**< Dense contiguous array (@c depth*rows*cols), or NULL in sparse mode. */
    size_t data_cap;      /**< Allocated capacity of @c data (in doubles). */
    size_t *sp_keys;      /**< Sorted linear keys @c (z*rows + r)*cols + c in sparse mode. */
    double *sp_vals;      /**< Parallel non-zero values in sparse mode. */
    size_t sp_nnz;        /**< Active number of stored non-zero entries in sparse mode. */
    size_t sp_cap;        /**< Allocated capacity of @c sp_keys / @c sp_vals. */
    int pool_mode;        /**< Non-zero when tiered slab pool backing is requested. */
    int hdr_pooled;       /**< Non-zero if this struct header came from the 3D header slab pool. */
    int buf_pooled;       /**< Non-zero if backing buffer(s) currently reside in slab pools. */
} dg_mat3d;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Global slab pool lifecycle
 * ========================================================================= */

/**
 * @brief Release all internal 2D/3D matrix header and buffer slab pools.
 *
 * Invoked automatically by dglib_shutdown(). Only call after all pooled
 * ::dg_mat2d and ::dg_mat3d instances have been destroyed.
 */
void EXPORT dg_matrix_pool_shutdown(void);

/* =========================================================================
 * 2D Matrix: Lifecycle, Pooling, & Specialized Kind Constructors
 * ========================================================================= */

/**
 * @brief Create a zero-initialized 2D matrix backed by ::g_dg_alloc heap memory.
 *
 * @param rows    Number of rows (>= 1).
 * @param cols    Number of columns (>= 1).
 * @param storage ::DG_MAT_DENSE or ::DG_MAT_SPARSE.
 * @return Newly created ::dg_mat2d, or @c NULL on invalid dimensions or OOM.
 */
dg_mat2d EXPORT *dg_mat2d_init(size_t rows, size_t cols, dg_mat_storage storage);

/**
 * @brief Create a zero-initialized 2D matrix backed by the tiered slab memory pools.
 *
 * @param rows    Number of rows (>= 1).
 * @param cols    Number of columns (>= 1).
 * @param storage ::DG_MAT_DENSE or ::DG_MAT_SPARSE.
 * @return Newly created pooled ::dg_mat2d, or @c NULL on failure.
 */
dg_mat2d EXPORT *dg_mat2d_init_pooled(size_t rows, size_t cols, dg_mat_storage storage);

/**
 * @brief Migrate an existing 2D matrix seamlessly between heap and tiered slab pool backing.
 *
 * @param m        Target matrix.
 * @param use_pool Non-zero to enable slab pooling, zero for standard ::g_dg_alloc heap.
 * @return ::DG_MAT_OK on success, or ::DG_MAT_ERR / ::DG_MAT_ERR_NOMEM on failure.
 */
int EXPORT dg_mat2d_use_pool(dg_mat2d *m, int use_pool);

/**
 * @brief Query whether slab pool mode is enabled on @p m.
 * @param m Target matrix.
 * @return @c 1 if pooled mode is active, @c 0 otherwise.
 */
int EXPORT dg_mat2d_is_pooled(const dg_mat2d *m);

/**
 * @brief Destroy a 2D matrix and release its buffer(s) and header.
 * @param m Target matrix (NULL-safe).
 */
void EXPORT dg_mat2d_kill(dg_mat2d *m);

/**
 * @brief Deep-clone a 2D matrix, preserving its storage format and pool mode.
 * @param src Source matrix.
 * @return Cloned ::dg_mat2d, or @c NULL on error/OOM.
 */
dg_mat2d EXPORT *dg_mat2d_clone(const dg_mat2d *src);

/**
 * @brief Create a 2D matrix populated from a row-major @c double array.
 *
 * @param rows    Number of rows (>= 1).
 * @param cols    Number of columns (>= 1).
 * @param values  Row-major array of @c rows * @c cols doubles (NULL yields null matrix).
 * @param storage ::DG_MAT_DENSE or ::DG_MAT_SPARSE.
 * @param pooled  Non-zero to allocate from slab pools.
 * @return Newly created ::dg_mat2d, or @c NULL on error/OOM.
 */
dg_mat2d EXPORT *dg_mat2d_from_array(size_t rows, size_t cols, const double *values,
                                     dg_mat_storage storage, int pooled);

/**
 * @brief Construct a null (all-zero) 2D matrix.
 */
dg_mat2d EXPORT *dg_mat2d_null(size_t rows, size_t cols, dg_mat_storage storage, int pooled);

/**
 * @brief Construct an @p n x @p n identity matrix (@c I_n).
 */
dg_mat2d EXPORT *dg_mat2d_identity(size_t n, dg_mat_storage storage, int pooled);

/**
 * @brief Construct an @p n x @p n scalar matrix (@p value * @c I_n).
 */
dg_mat2d EXPORT *dg_mat2d_scalar(size_t n, double value, dg_mat_storage storage, int pooled);

/**
 * @brief Construct an @p n x @p n diagonal matrix from @p diag_vals[0..n-1].
 */
dg_mat2d EXPORT *dg_mat2d_diagonal(const double *diag_vals, size_t n,
                                   dg_mat_storage storage, int pooled);

/**
 * @brief Construct an upper triangular (triangular superior) matrix (entries with @c r > @c c forced to 0).
 * @param rows    Number of rows.
 * @param cols    Number of columns.
 * @param values  Optional row-major source array (NULL yields zero upper triangular matrix).
 * @param storage Storage mode.
 * @param pooled  Non-zero to use slab pool.
 * @return Newly constructed upper triangular ::dg_mat2d, or @c NULL on failure.
 */
dg_mat2d EXPORT *dg_mat2d_upper_tri(size_t rows, size_t cols, const double *values,
                                    dg_mat_storage storage, int pooled);

/**
 * @brief Construct a lower triangular (triangular inferior) matrix (entries with @c r < @c c forced to 0).
 * @param rows    Number of rows.
 * @param cols    Number of columns.
 * @param values  Optional row-major source array (NULL yields zero lower triangular matrix).
 * @param storage Storage mode.
 * @param pooled  Non-zero to use slab pool.
 * @return Newly constructed lower triangular ::dg_mat2d, or @c NULL on failure.
 */
dg_mat2d EXPORT *dg_mat2d_lower_tri(size_t rows, size_t cols, const double *values,
                                    dg_mat_storage storage, int pooled);

/**
 * @brief Construct an @p n x @p n symmetric matrix by mirroring either the upper or lower half of @p values.
 * @param n          Square dimension.
 * @param values     Optional row-major @p n * @p n source array (NULL yields zero symmetric matrix).
 * @param from_upper Non-zero to mirror upper triangle (@c r <= @c c) into lower; zero mirrors lower into upper.
 * @param storage    Storage mode.
 * @param pooled     Non-zero to use slab pool.
 * @return Newly constructed symmetric ::dg_mat2d, or @c NULL on failure.
 */
dg_mat2d EXPORT *dg_mat2d_symmetric(size_t n, const double *values, int from_upper,
                                    dg_mat_storage storage, int pooled);

/**
 * @brief Construct an @p n x @p n antisymmetric (skew-symmetric) matrix (@c A[r,c] == -A[c,r], diag == 0).
 * @param n          Square dimension.
 * @param values     Optional row-major @p n * @p n source array (NULL yields zero antisymmetric matrix).
 * @param from_upper Non-zero to mirror negated upper triangle into lower; zero mirrors negated lower into upper.
 * @param storage    Storage mode.
 * @param pooled     Non-zero to use slab pool.
 * @return Newly constructed antisymmetric ::dg_mat2d, or @c NULL on failure.
 */
dg_mat2d EXPORT *dg_mat2d_antisymmetric(size_t n, const double *values, int from_upper,
                                        dg_mat_storage storage, int pooled);

/* =========================================================================
 * 2D Matrix: Element Access, Queries, Storage Conversion, & Binary Search
 * ========================================================================= */

/** @brief Return row count of @p m (0 if NULL). */
size_t EXPORT dg_mat2d_rows(const dg_mat2d *m);
/** @brief Return column count of @p m (0 if NULL). */
size_t EXPORT dg_mat2d_cols(const dg_mat2d *m);
/** @brief Return number of stored non-zero entries (O(1) in sparse mode, scanned in dense mode). */
size_t EXPORT dg_mat2d_nnz(const dg_mat2d *m);
/** @brief Return fraction of non-zero entries in @c [0.0, 1.0]. */
double EXPORT dg_mat2d_density(const dg_mat2d *m);
/** @brief Return 1 if @p m uses ::DG_MAT_SPARSE storage, 0 otherwise. */
int EXPORT dg_mat2d_is_sparse(const dg_mat2d *m);
/** @brief Return 1 if @p m uses ::DG_MAT_DENSE storage, 0 otherwise. */
int EXPORT dg_mat2d_is_dense(const dg_mat2d *m);
/** @brief Return direct read-only pointer to dense row-major data, or NULL if sparse/NULL. */
const double EXPORT *dg_mat2d_data(const dg_mat2d *m);

/**
 * @brief Read element @c (row, col) (O(1) dense, O(log nnz) binary search sparse).
 * @return Element value, or @c 0.0 if @p m is NULL or out of bounds.
 */
double EXPORT dg_mat2d_get(const dg_mat2d *m, size_t row, size_t col);

/**
 * @brief Write element @c (row, col) (O(1) dense, O(log nnz) binary search lookup in sparse mode).
 * @return ::DG_MAT_OK on success, ::DG_MAT_ERR on bounds error, or ::DG_MAT_ERR_NOMEM on OOM.
 */
int EXPORT dg_mat2d_set(dg_mat2d *m, size_t row, size_t col, double val);

/** @brief Zero all entries of @p m (O(1) in sparse mode, @c memset in dense mode). */
void EXPORT dg_mat2d_clear(dg_mat2d *m);

/** @brief Fill every element of @p m with @p val. */
int EXPORT dg_mat2d_fill(dg_mat2d *m, double val);

/**
 * @brief Convert @p m to a new ::DG_MAT_SPARSE matrix dropping entries with @c |v| <= @p eps.
 * Preserves @p m's pool mode.
 */
dg_mat2d EXPORT *dg_mat2d_to_sparse(const dg_mat2d *m, double eps);

/**
 * @brief Convert @p m to a new ::DG_MAT_DENSE matrix. Preserves @p m's pool mode.
 */
dg_mat2d EXPORT *dg_mat2d_to_dense(const dg_mat2d *m);

/**
 * @brief Binary search for @p target within an ascending-sorted row @p row of @p m.
 *
 * Works in O(log cols) for dense matrices and O(log nnz) for sparse matrices.
 *
 * @param m       Target matrix (row @p row must be sorted non-decreasing).
 * @param row     Zero-based row index.
 * @param target  Value to search for.
 * @param eps     Tolerance (>= 0.0).
 * @param out_col Optional output receiving the matched zero-based column index.
 * @return @c 1 if found, @c 0 otherwise.
 */
int EXPORT dg_mat2d_bsearch_row(const dg_mat2d *m, size_t row, double target,
                                double eps, size_t *out_col);

/* =========================================================================
 * 2D Matrix: Kind Predicates & Complete Classifier
 * ========================================================================= */

/** @brief Return 1 if @p m is square (@c rows == @c cols), 0 otherwise. */
int EXPORT dg_mat2d_is_square(const dg_mat2d *m);
/** @brief Return 1 if all elements satisfy @c |v| <= @p eps (O(1) for empty sparse). */
int EXPORT dg_mat2d_is_null(const dg_mat2d *m, double eps);
/** @brief Return 1 if square and all off-diagonal entries satisfy @c |v| <= @p eps. */
int EXPORT dg_mat2d_is_diagonal(const dg_mat2d *m, double eps);
/** @brief Return 1 if diagonal and all diagonal entries are equal within @p eps. */
int EXPORT dg_mat2d_is_scalar(const dg_mat2d *m, double eps);
/** @brief Return 1 if square identity matrix within @p eps. */
int EXPORT dg_mat2d_is_identity(const dg_mat2d *m, double eps);
/** @brief Return 1 if upper triangular (triangular superior: @c r > @c c entries <= @p eps). */
int EXPORT dg_mat2d_is_upper_tri(const dg_mat2d *m, double eps);
/** @brief Return 1 if lower triangular (triangular inferior: @c r < @c c entries <= @p eps). */
int EXPORT dg_mat2d_is_lower_tri(const dg_mat2d *m, double eps);
/** @brief Return 1 if @p m is in row-echelon ("staircase") form within @p eps. */
int EXPORT dg_mat2d_is_staircase(const dg_mat2d *m, double eps);
/** @brief Return 1 if square and symmetric (@c |A[r,c] - A[c,r]| <= @p eps; uses binary search in sparse mode). */
int EXPORT dg_mat2d_is_symmetric(const dg_mat2d *m, double eps);
/** @brief Return 1 if square and antisymmetric (@c |A[r,c] + A[c,r]| <= @p eps; uses binary search in sparse mode). */
int EXPORT dg_mat2d_is_antisymmetric(const dg_mat2d *m, double eps);
/** @brief Return 1 if @p b equals the transpose of @p a within @p eps (uses binary search in sparse mode). */
int EXPORT dg_mat2d_is_transpose_of(const dg_mat2d *a, const dg_mat2d *b, double eps);
/** @brief Return 1 if square and non-singular (O(n) fast-path for diagonal/triangular; partial-pivoting LU otherwise). */
int EXPORT dg_mat2d_is_invertible(const dg_mat2d *m, double eps);

/**
 * @brief Classify @p m across all matrix kinds and return a @c DG_MAT_KIND_* bitmask.
 * @param m   Target matrix.
 * @param eps Zero / equality tolerance (e.g. ::DG_MAT_DEFAULT_EPS).
 * @return Bitwise OR of all matching @c DG_MAT_KIND_* flags.
 */
unsigned int EXPORT dg_mat2d_classify(const dg_mat2d *m, double eps);

/* =========================================================================
 * 2D Matrix: Linear Algebra Operations
 * ========================================================================= */

/** @brief Return @c a + @c b (same dimensions; uses O(nnz_a + nnz_b) sorted merge when both sparse). */
dg_mat2d EXPORT *dg_mat2d_add(const dg_mat2d *a, const dg_mat2d *b);
/** @brief Return @c a - @c b (same dimensions; uses O(nnz_a + nnz_b) sorted merge when both sparse). */
dg_mat2d EXPORT *dg_mat2d_sub(const dg_mat2d *a, const dg_mat2d *b);
/** @brief Return @c s * @c m as a new matrix. */
dg_mat2d EXPORT *dg_mat2d_scale(const dg_mat2d *m, double s);
/** @brief Multiply @p m in-place by scalar @p s. */
void EXPORT dg_mat2d_scale_inplace(dg_mat2d *m, double s);

/**
 * @brief Compute matrix product @c a * @c b (@c a->cols == @c b->rows).
 *
 * Uses cache-friendly @c i-k-j order with zero-skip for dense matrices and
 * binary-search row-slice SpMM when sparse.
 */
dg_mat2d EXPORT *dg_mat2d_mul(const dg_mat2d *a, const dg_mat2d *b);

/**
 * @brief Compute matrix-vector product @c out_vec = @c m * @c vec.
 *
 * @param m       Matrix of size @c rows x @c cols.
 * @param vec     Input vector of length @c cols.
 * @param out_vec Output vector of length @c rows (must not alias @p vec).
 * @return ::DG_MAT_OK or ::DG_MAT_ERR.
 */
int EXPORT dg_mat2d_mul_vec(const dg_mat2d *m, const double *vec, double *out_vec);

/** @brief Return newly allocated transpose @c m^T. */
dg_mat2d EXPORT *dg_mat2d_transpose(const dg_mat2d *m);
/** @brief Transpose a square matrix in-place. Returns ::DG_MAT_OK or ::DG_MAT_ERR_DIM. */
int EXPORT dg_mat2d_transpose_inplace(dg_mat2d *m);

/** @brief Compute trace (sum of main diagonal entries; returns 0.0 if NULL or non-square). */
double EXPORT dg_mat2d_trace(const dg_mat2d *m);
/** @brief Compute Frobenius norm @c sqrt(sum(A[r,c]^2)). */
double EXPORT dg_mat2d_frobenius_norm(const dg_mat2d *m);

/**
 * @brief Compute determinant @c det(m) (O(n) fast-path for diagonal/triangular, LU partial pivoting otherwise).
 * @param m       Square matrix.
 * @param eps     Pivot threshold for singularity detection.
 * @param out_det Optional pointer receiving the determinant.
 * @return ::DG_MAT_OK on success (including singular matrix with det=0), ::DG_MAT_ERR_DIM if non-square, or ::DG_MAT_ERR_NOMEM.
 */
int EXPORT dg_mat2d_det(const dg_mat2d *m, double eps, double *out_det);

/**
 * @brief Compute the inverse @c m^(-1) of a square non-singular matrix.
 *
 * Uses O(n) inversion for diagonal matrices and partial-pivoting LU / Gauss-Jordan
 * for general matrices. Returns @c NULL if @p m is non-square, singular, or on OOM.
 */
dg_mat2d EXPORT *dg_mat2d_inverse(const dg_mat2d *m, double eps);

/**
 * @brief Solve the linear system @c a * @c x = @c b via partial-pivoting LU decomposition.
 *
 * @param a     Square @c n x @c n coefficient matrix.
 * @param b     Right-hand side vector of length @c n.
 * @param x_out Output solution vector of length @c n (may alias @p b).
 * @param eps   Singularity pivot tolerance.
 * @return ::DG_MAT_OK, ::DG_MAT_ERR_DIM, ::DG_MAT_ERR_SINGULAR, or ::DG_MAT_ERR_NOMEM.
 */
int EXPORT dg_mat2d_solve(const dg_mat2d *a, const double *b, double *x_out, double eps);

/**
 * @brief Reduce any @c m x @c n matrix to row-echelon ("staircase") form via Gaussian elimination with partial pivoting.
 * @param m   Input matrix.
 * @param eps Pivot zero tolerance.
 * @return Newly allocated staircase ::dg_mat2d, or @c NULL on error/OOM.
 */
dg_mat2d EXPORT *dg_mat2d_to_staircase(const dg_mat2d *m, double eps);

/**
 * @brief Compute matrix rank via staircase (row-echelon) elimination.
 */
size_t EXPORT dg_mat2d_rank(const dg_mat2d *m, double eps);

/** @brief Return 1 if @p a and @p b have equal dimensions and all entries agree within @p eps. */
int EXPORT dg_mat2d_equals(const dg_mat2d *a, const dg_mat2d *b, double eps);

/** @brief Print a human-readable summary and entries of @p m to @p fp (defaults to stdout). */
void EXPORT dg_mat2d_dump(const dg_mat2d *m, FILE *fp);

/* =========================================================================
 * 3D Matrix / Tensor: Lifecycle, Pooling, Constructors, & Operations
 * ========================================================================= */

/** @brief Create a zero-initialized 3D matrix backed by ::g_dg_alloc heap memory. */
dg_mat3d EXPORT *dg_mat3d_init(size_t depth, size_t rows, size_t cols, dg_mat_storage storage);
/** @brief Create a zero-initialized 3D matrix backed by the tiered slab memory pools. */
dg_mat3d EXPORT *dg_mat3d_init_pooled(size_t depth, size_t rows, size_t cols, dg_mat_storage storage);
/** @brief Migrate an existing 3D matrix between heap and slab pool backing. */
int EXPORT dg_mat3d_use_pool(dg_mat3d *m, int use_pool);
/** @brief Query whether slab pool mode is enabled on @p m. */
int EXPORT dg_mat3d_is_pooled(const dg_mat3d *m);
/** @brief Destroy a 3D matrix (NULL-safe). */
void EXPORT dg_mat3d_kill(dg_mat3d *m);
/** @brief Deep-clone a 3D matrix preserving storage and pool mode. */
dg_mat3d EXPORT *dg_mat3d_clone(const dg_mat3d *src);

/** @brief Construct a 3D matrix from a contiguous @c (z, r, c) array. */
dg_mat3d EXPORT *dg_mat3d_from_array(size_t depth, size_t rows, size_t cols,
                                     const double *values, dg_mat_storage storage, int pooled);
/** @brief Construct a null (all-zero) 3D matrix. */
dg_mat3d EXPORT *dg_mat3d_null(size_t depth, size_t rows, size_t cols,
                               dg_mat_storage storage, int pooled);
/** @brief Construct a 3D stack of @p depth identity matrices of size @p n x @p n. */
dg_mat3d EXPORT *dg_mat3d_identity(size_t depth, size_t n, dg_mat_storage storage, int pooled);
/** @brief Construct a 3D stack of @p depth scalar matrices (@p value * @c I_n). */
dg_mat3d EXPORT *dg_mat3d_scalar(size_t depth, size_t n, double value,
                                 dg_mat_storage storage, int pooled);
/** @brief Construct a 3D stack of @p depth diagonal matrices from @p diag_vals[0..n-1]. */
dg_mat3d EXPORT *dg_mat3d_diagonal(size_t depth, const double *diag_vals, size_t n,
                                   dg_mat_storage storage, int pooled);

/** @brief Return depth (Z slice count) of @p m. */
size_t EXPORT dg_mat3d_depth(const dg_mat3d *m);
/** @brief Return row count (Y) per slice of @p m. */
size_t EXPORT dg_mat3d_rows(const dg_mat3d *m);
/** @brief Return column count (X) per slice of @p m. */
size_t EXPORT dg_mat3d_cols(const dg_mat3d *m);
/** @brief Return number of stored non-zero entries across the 3D volume. */
size_t EXPORT dg_mat3d_nnz(const dg_mat3d *m);
/** @brief Return fraction of non-zero entries in @c [0.0, 1.0]. */
double EXPORT dg_mat3d_density(const dg_mat3d *m);
/** @brief Return 1 if @p m uses ::DG_MAT_SPARSE storage, 0 otherwise. */
int EXPORT dg_mat3d_is_sparse(const dg_mat3d *m);
/** @brief Return 1 if @p m uses ::DG_MAT_DENSE storage, 0 otherwise. */
int EXPORT dg_mat3d_is_dense(const dg_mat3d *m);
/** @brief Return direct read-only pointer to dense data, or NULL if sparse/NULL. */
const double EXPORT *dg_mat3d_data(const dg_mat3d *m);

/** @brief Read element @c (z, row, col) (O(1) dense, O(log nnz) binary search sparse). */
double EXPORT dg_mat3d_get(const dg_mat3d *m, size_t z, size_t row, size_t col);
/** @brief Write element @c (z, row, col) (O(1) dense, O(log nnz) binary search lookup sparse). */
int EXPORT dg_mat3d_set(dg_mat3d *m, size_t z, size_t row, size_t col, double val);
/** @brief Zero all entries of @p m. */
void EXPORT dg_mat3d_clear(dg_mat3d *m);
/** @brief Fill every element of @p m with @p val. */
int EXPORT dg_mat3d_fill(dg_mat3d *m, double val);

/** @brief Convert 3D matrix to ::DG_MAT_SPARSE dropping entries with @c |v| <= @p eps. */
dg_mat3d EXPORT *dg_mat3d_to_sparse(const dg_mat3d *m, double eps);
/** @brief Convert 3D matrix to ::DG_MAT_DENSE. */
dg_mat3d EXPORT *dg_mat3d_to_dense(const dg_mat3d *m);

/** @brief Binary search for @p target within an ascending-sorted row @c (z, row) of @p m. */
int EXPORT dg_mat3d_bsearch_row(const dg_mat3d *m, size_t z, size_t row,
                                double target, double eps, size_t *out_col);

/** @brief Extract depth slice @p z as a standalone ::dg_mat2d (inherits storage & pool mode). */
dg_mat2d EXPORT *dg_mat3d_extract_slice(const dg_mat3d *m, size_t z);
/** @brief Copy a ::dg_mat2d of matching @c rows x @c cols into depth slice @p z. */
int EXPORT dg_mat3d_set_slice(dg_mat3d *m, size_t z, const dg_mat2d *slice);

/** @brief Element-wise 3D addition @c a + @c b. */
dg_mat3d EXPORT *dg_mat3d_add(const dg_mat3d *a, const dg_mat3d *b);
/** @brief Element-wise 3D subtraction @c a - @c b. */
dg_mat3d EXPORT *dg_mat3d_sub(const dg_mat3d *a, const dg_mat3d *b);
/** @brief Element-wise Hadamard product @c a * @c b. */
dg_mat3d EXPORT *dg_mat3d_hadamard(const dg_mat3d *a, const dg_mat3d *b);
/** @brief Scalar multiplication @c s * @c m returning a new 3D matrix. */
dg_mat3d EXPORT *dg_mat3d_scale(const dg_mat3d *m, double s);
/** @brief Multiply @p m in-place by scalar @p s. */
void EXPORT dg_mat3d_scale_inplace(dg_mat3d *m, double s);

/** @brief Batched 2D matrix multiply across depth slices: @c C[z] = @c A[z] * @c B[z]. */
dg_mat3d EXPORT *dg_mat3d_batch_mul(const dg_mat3d *a, const dg_mat3d *b);
/** @brief Transpose rows and columns of every depth slice: @c (D, R, C) -> @c (D, C, R). */
dg_mat3d EXPORT *dg_mat3d_transpose_slices(const dg_mat3d *m);
/**
 * @brief General 3D axis transposition / permutation across axes @c {0=depth, 1=rows, 2=cols}.
 *
 * For example, @c dg_mat3d_permute(m, 0, 2, 1) transposes every slice, while
 * @c dg_mat3d_permute(m, 2, 1, 0) swaps depth and columns.
 */
dg_mat3d EXPORT *dg_mat3d_permute(const dg_mat3d *m, int axis0, int axis1, int axis2);
/** @brief Invert every depth slice @c z independently (returns NULL if any slice is singular). */
dg_mat3d EXPORT *dg_mat3d_inverse_slices(const dg_mat3d *m, double eps);

/** @brief Compute 3D Frobenius norm @c sqrt(sum(M[z,r,c]^2)). */
double EXPORT dg_mat3d_frobenius_norm(const dg_mat3d *m);
/** @brief Return 1 if @p a and @p b have equal dimensions and entries agree within @p eps. */
int EXPORT dg_mat3d_equals(const dg_mat3d *a, const dg_mat3d *b, double eps);

/** @brief Classify @p m slice-wise across all depth slices (intersection of slice kinds + storage bit). */
unsigned int EXPORT dg_mat3d_classify(const dg_mat3d *m, double eps);
/** @brief Return 1 if all elements of @p m are zero within @p eps. */
int EXPORT dg_mat3d_is_null(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is diagonal within @p eps. */
int EXPORT dg_mat3d_is_diagonal(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is scalar within @p eps. */
int EXPORT dg_mat3d_is_scalar(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is an identity matrix within @p eps. */
int EXPORT dg_mat3d_is_identity(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is upper triangular within @p eps. */
int EXPORT dg_mat3d_is_upper_tri(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is lower triangular within @p eps. */
int EXPORT dg_mat3d_is_lower_tri(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is in staircase (row-echelon) form within @p eps. */
int EXPORT dg_mat3d_is_staircase(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is symmetric within @p eps. */
int EXPORT dg_mat3d_is_symmetric(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is antisymmetric within @p eps. */
int EXPORT dg_mat3d_is_antisymmetric(const dg_mat3d *m, double eps);
/** @brief Return 1 if every depth slice is invertible (non-singular) within @p eps. */
int EXPORT dg_mat3d_is_invertible(const dg_mat3d *m, double eps);

/** @brief Print a human-readable summary and slice entries of @p m to @p fp. */
void EXPORT dg_mat3d_dump(const dg_mat3d *m, FILE *fp);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_dgmatrix.c
 * Comprehensive verification and Valgrind leak suite for 2D/3D poolable dense
 * and sparse matrices, all 13 matrix kinds, binary search, and linear algebra.
 */
#endif /* DGMATRIX_H */
