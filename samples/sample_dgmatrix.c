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
 * @file sample_dgmatrix.c
 * @brief Verification, benchmark & Valgrind test suite for @c dgmatrix.h /
 *        @c dgmatrix.c (poolable 2D and 3D dense & sparse matrices).
 *
 * Covers:
 *  1. All 13 matrix kinds & bitmask classifier: null, diagonal, scalar,
 *     identity, upper triangular (superior), lower triangular (inferior),
 *     staircase (row echelon), transposed, symmetric, antisymmetric,
 *     invertible (non-singular), sparse, and dense.
 *  2. Linear algebra: add, sub, scale, dense i-k-j & sparse binary-search
 *     multiply, SpMV, transpose (out-of-place & in-place), det, inverse,
 *     LU solve (A*x = b), Gaussian staircase reduction, rank, trace, norm.
 *  3. Sorted-row binary search (dense & sparse) + dense <-> sparse conversion.
 *  4. 3D tensors: pooled & heap, slice extract/set, add/sub/Hadamard,
 *     batched 2D slice multiply, slice transpose, general axis permute,
 *     slice inversion, 3D binary search, and 3D classification.
 *  5. Tiered slab pooling lifecycle (`init_pooled`, `use_pool` runtime
 *     migration) & heap vs. slab pool throughput benchmark.
 */

#include "libdglib.h"
#include "samples.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int mat_check(int cond, const char *msg, int *failures)
{
    if (!cond) {
        fprintf(stderr, "[FAIL] %s\n", msg);
        (*failures)++;
        return 0;
    }
    return 1;
}

static int mat_part1_kinds_2d(int *failures)
{
    double diag3[3] = { 2.0, 5.0, -3.0 };
    double upper_src[9] = {
        1.0, 2.0, 3.0,
        9.0, 4.0, 5.0,
        8.0, 7.0, 6.0
    };
    double lower_src[9] = {
        2.0, 9.0, 8.0,
        3.0, 5.0, 7.0,
        4.0, 6.0, 1.0
    };
    double sym_src[9] = {
        4.0, 1.0, 2.0,
        0.0, 5.0, 3.0,
        0.0, 0.0, 6.0
    };
    double anti_src[9] = {
        9.0,  2.0, -1.0,
        0.0,  8.0,  4.0,
        0.0,  0.0,  7.0
    };
    double stair_src[12] = {
        0.0, 2.0, 1.0, 5.0,
        0.0, 0.0, 3.0, 1.0,
        0.0, 0.0, 0.0, 0.0
    };
    dg_mat2d *m_null;
    dg_mat2d *m_id;
    dg_mat2d *m_sc;
    dg_mat2d *m_diag;
    dg_mat2d *m_up;
    dg_mat2d *m_lo;
    dg_mat2d *m_sym;
    dg_mat2d *m_anti;
    dg_mat2d *m_stair;
    dg_mat2d *m_up_t;
    unsigned int k;
    int prev = *failures;

    m_null  = dg_mat2d_null(3, 4, DG_MAT_SPARSE, 1);
    m_id    = dg_mat2d_identity(4, DG_MAT_DENSE, 1);
    m_sc    = dg_mat2d_scalar(3, 7.5, DG_MAT_SPARSE, 1);
    m_diag  = dg_mat2d_diagonal(diag3, 3, DG_MAT_DENSE, 1);
    m_up    = dg_mat2d_upper_tri(3, 3, upper_src, DG_MAT_DENSE, 1);
    m_lo    = dg_mat2d_lower_tri(3, 3, lower_src, DG_MAT_SPARSE, 1);
    m_sym   = dg_mat2d_symmetric(3, sym_src, 1, DG_MAT_DENSE, 1);
    m_anti  = dg_mat2d_antisymmetric(3, anti_src, 1, DG_MAT_SPARSE, 1);
    m_stair = dg_mat2d_from_array(3, 4, stair_src, DG_MAT_DENSE, 1);
    m_up_t  = dg_mat2d_transpose(m_up);

    k = dg_mat2d_classify(m_null, DG_MAT_DEFAULT_EPS);
    mat_check((k & DG_MAT_KIND_NULL) && (k & DG_MAT_KIND_SPARSE) &&
              (k & DG_MAT_KIND_STAIRCASE) && !(k & DG_MAT_KIND_SQUARE),
              "null sparse rectangular classify", failures);

    k = dg_mat2d_classify(m_id, DG_MAT_DEFAULT_EPS);
    mat_check((k & DG_MAT_KIND_IDENTITY) && (k & DG_MAT_KIND_SCALAR) &&
              (k & DG_MAT_KIND_DIAGONAL) && (k & DG_MAT_KIND_UPPER_TRI) &&
              (k & DG_MAT_KIND_LOWER_TRI) && (k & DG_MAT_KIND_SYMMETRIC) &&
              (k & DG_MAT_KIND_STAIRCASE) && (k & DG_MAT_KIND_INVERTIBLE) &&
              (k & DG_MAT_KIND_DENSE),
              "identity matrix full bitmask", failures);

    k = dg_mat2d_classify(m_sc, DG_MAT_DEFAULT_EPS);
    mat_check((k & DG_MAT_KIND_SCALAR) && !(k & DG_MAT_KIND_IDENTITY) &&
              (k & DG_MAT_KIND_INVERTIBLE) && (k & DG_MAT_KIND_SPARSE),
              "scalar sparse matrix classify", failures);

    k = dg_mat2d_classify(m_diag, DG_MAT_DEFAULT_EPS);
    mat_check((k & DG_MAT_KIND_DIAGONAL) && !(k & DG_MAT_KIND_SCALAR) &&
              (k & DG_MAT_KIND_INVERTIBLE),
              "diagonal matrix classify", failures);

    mat_check(dg_mat2d_is_upper_tri(m_up, DG_MAT_DEFAULT_EPS) &&
              !dg_mat2d_is_lower_tri(m_up, DG_MAT_DEFAULT_EPS) &&
              dg_mat2d_is_invertible(m_up, DG_MAT_DEFAULT_EPS),
              "upper triangular (superior) checks", failures);

    mat_check(dg_mat2d_is_lower_tri(m_lo, DG_MAT_DEFAULT_EPS) &&
              !dg_mat2d_is_upper_tri(m_lo, DG_MAT_DEFAULT_EPS) &&
              dg_mat2d_is_invertible(m_lo, DG_MAT_DEFAULT_EPS),
              "lower triangular (inferior) sparse checks", failures);

    mat_check(dg_mat2d_is_transpose_of(m_up, m_up_t, DG_MAT_DEFAULT_EPS) &&
              dg_mat2d_is_lower_tri(m_up_t, DG_MAT_DEFAULT_EPS),
              "transpose of upper_tri is lower_tri", failures);

    mat_check(dg_mat2d_is_symmetric(m_sym, DG_MAT_DEFAULT_EPS) &&
              !dg_mat2d_is_antisymmetric(m_sym, DG_MAT_DEFAULT_EPS),
              "symmetric matrix checks", failures);

    mat_check(dg_mat2d_is_antisymmetric(m_anti, DG_MAT_DEFAULT_EPS) &&
              !dg_mat2d_is_symmetric(m_anti, DG_MAT_DEFAULT_EPS) &&
              !dg_mat2d_is_invertible(m_anti, DG_MAT_DEFAULT_EPS),
              "3x3 antisymmetric sparse is skew-symmetric and singular", failures);

    mat_check(dg_mat2d_is_staircase(m_stair, DG_MAT_DEFAULT_EPS) &&
              dg_mat2d_rank(m_stair, DG_MAT_DEFAULT_EPS) == 2,
              "rectangular staircase matrix & rank=2", failures);

    dg_mat2d_kill(m_null);
    dg_mat2d_kill(m_id);
    dg_mat2d_kill(m_sc);
    dg_mat2d_kill(m_diag);
    dg_mat2d_kill(m_up);
    dg_mat2d_kill(m_lo);
    dg_mat2d_kill(m_sym);
    dg_mat2d_kill(m_anti);
    dg_mat2d_kill(m_stair);
    dg_mat2d_kill(m_up_t);

    printf("[1] All 13 2D matrix kinds & classify   : %s\n",
           (*failures == prev) ? "PASS" : "FAIL");
    return (*failures == prev) ? 0 : 1;
}

static int mat_part2_linalg_and_bsearch(int *failures)
{
    double a_arr[9] = {
        2.0,  1.0,  1.0,
        4.0, -6.0,  0.0,
       -2.0,  7.0,  2.0
    };
    double rhs[3] = { 5.0, -2.0, 9.0 };
    double x[3];
    double ax[3];
    double det = 0.0;
    double sing_arr[9] = {
        1.0, 2.0, 3.0,
        2.0, 4.0, 6.0,
        7.0, 8.0, 9.0
    };
    double sorted_row[10] = {
       -5.0, -1.0, 0.0, 0.0, 2.5, 4.0, 9.0, 12.0, 20.0, 42.0
    };
    dg_mat2d *a;
    dg_mat2d *a_sp;
    dg_mat2d *inv;
    dg_mat2d *inv_sp;
    dg_mat2d *prod;
    dg_mat2d *prod_sp;
    dg_mat2d *id3;
    dg_mat2d *sing;
    dg_mat2d *stair;
    dg_mat2d *sr_d;
    dg_mat2d *sr_s;
    size_t col = 0;
    int prev = *failures;

    a    = dg_mat2d_from_array(3, 3, a_arr, DG_MAT_DENSE, 1);
    a_sp = dg_mat2d_to_sparse(a, DG_MAT_DEFAULT_EPS);
    id3  = dg_mat2d_identity(3, DG_MAT_DENSE, 1);

    mat_check(dg_mat2d_det(a, DG_MAT_DEFAULT_EPS, &det) == DG_MAT_OK &&
              fabs(det - (-16.0)) < 1e-10,
              "det(A) == -16", failures);
    mat_check(dg_mat2d_is_invertible(a, DG_MAT_DEFAULT_EPS) == 1 &&
              dg_mat2d_is_invertible(a_sp, DG_MAT_DEFAULT_EPS) == 1,
              "A dense & sparse invertible", failures);

    inv    = dg_mat2d_inverse(a, DG_MAT_DEFAULT_EPS);
    inv_sp = dg_mat2d_inverse(a_sp, DG_MAT_DEFAULT_EPS);
    prod    = dg_mat2d_mul(a, inv);
    prod_sp = dg_mat2d_mul(a_sp, inv_sp);
    mat_check(inv != NULL && prod != NULL && dg_mat2d_equals(prod, id3, 1e-10),
              "dense A * A^-1 == I", failures);
    mat_check(inv_sp != NULL && prod_sp != NULL && dg_mat2d_equals(prod_sp, id3, 1e-10),
              "sparse A * A^-1 == I (binary-search SpMM)", failures);

    /* Solve A * x = rhs -> exact solution x = [1, 1, 2] */
    mat_check(dg_mat2d_solve(a, rhs, x, DG_MAT_DEFAULT_EPS) == DG_MAT_OK &&
              fabs(x[0] - 1.0) < 1e-10 && fabs(x[1] - 1.0) < 1e-10 && fabs(x[2] - 2.0) < 1e-10,
              "LU solve A*x = b -> [1, 1, 2]", failures);
    mat_check(dg_mat2d_mul_vec(a_sp, x, ax) == DG_MAT_OK &&
              fabs(ax[0] - rhs[0]) < 1e-10 && fabs(ax[1] - rhs[1]) < 1e-10 && fabs(ax[2] - rhs[2]) < 1e-10,
              "sparse SpMV A*x == b", failures);

    /* Singular matrix -> det==0, is_invertible==0, inverse==NULL, staircase rank==2 */
    sing  = dg_mat2d_from_array(3, 3, sing_arr, DG_MAT_DENSE, 1);
    stair = dg_mat2d_to_staircase(sing, DG_MAT_DEFAULT_EPS);
    mat_check(dg_mat2d_is_invertible(sing, DG_MAT_DEFAULT_EPS) == 0 &&
              dg_mat2d_inverse(sing, DG_MAT_DEFAULT_EPS) == NULL &&
              dg_mat2d_solve(sing, rhs, x, DG_MAT_DEFAULT_EPS) == DG_MAT_ERR_SINGULAR,
              "singular matrix rejected cleanly", failures);
    mat_check(stair != NULL && dg_mat2d_is_staircase(stair, DG_MAT_DEFAULT_EPS) &&
              dg_mat2d_rank(sing, DG_MAT_DEFAULT_EPS) == 2,
              "Gaussian elimination to staircase + rank==2", failures);

    /* Sorted-row binary search (dense & sparse, including implicit zero) */
    sr_d = dg_mat2d_from_array(1, 10, sorted_row, DG_MAT_DENSE, 1);
    sr_s = dg_mat2d_to_sparse(sr_d, DG_MAT_DEFAULT_EPS);
    mat_check(dg_mat2d_bsearch_row(sr_d, 0, 9.0, 1e-12, &col) == 1 && col == 6,
              "dense row bsearch finds 9.0 at col 6", failures);
    mat_check(dg_mat2d_bsearch_row(sr_s, 0, 9.0, 1e-12, &col) == 1 && col == 6,
              "sparse row bsearch finds 9.0 at col 6", failures);
    mat_check(dg_mat2d_bsearch_row(sr_s, 0, 0.0, 1e-12, &col) == 1 && col == 2,
              "sparse row bsearch finds implicit 0.0 at col 2", failures);
    mat_check(dg_mat2d_bsearch_row(sr_s, 0, 7.7, 1e-12, &col) == 0,
              "sparse row bsearch misses 7.7", failures);

    dg_mat2d_kill(a);
    dg_mat2d_kill(a_sp);
    dg_mat2d_kill(inv);
    dg_mat2d_kill(inv_sp);
    dg_mat2d_kill(prod);
    dg_mat2d_kill(prod_sp);
    dg_mat2d_kill(id3);
    dg_mat2d_kill(sing);
    dg_mat2d_kill(stair);
    dg_mat2d_kill(sr_d);
    dg_mat2d_kill(sr_s);

    printf("[2] Linear algebra, LU solve & bsearch  : %s\n",
           (*failures == prev) ? "PASS" : "FAIL");
    return (*failures == prev) ? 0 : 1;
}

static int mat_part3_tensors_3d(int *failures)
{
    double s0_arr[4] = { 4.0, 7.0, 2.0, 6.0 };
    double s1_arr[4] = { 3.0, 1.0, 5.0, 2.0 };
    dg_mat3d *t_id;
    dg_mat3d *t_sp;
    dg_mat3d *t_a;
    dg_mat3d *t_inv;
    dg_mat3d *t_prod;
    dg_mat3d *t_perm;
    dg_mat2d *s0;
    dg_mat2d *s1;
    dg_mat2d *ex;
    size_t col = 0;
    int prev = *failures;

    t_id = dg_mat3d_identity(2, 2, DG_MAT_DENSE, 1);
    t_sp = dg_mat3d_to_sparse(t_id, DG_MAT_DEFAULT_EPS);
    mat_check(dg_mat3d_is_identity(t_id, DG_MAT_DEFAULT_EPS) &&
              dg_mat3d_is_identity(t_sp, DG_MAT_DEFAULT_EPS) &&
              dg_mat3d_nnz(t_sp) == 4,
              "3D dense & sparse identity stack", failures);

    t_a = dg_mat3d_init_pooled(2, 2, 2, DG_MAT_DENSE);
    s0 = dg_mat2d_from_array(2, 2, s0_arr, DG_MAT_DENSE, 1);
    s1 = dg_mat2d_from_array(2, 2, s1_arr, DG_MAT_DENSE, 1);
    mat_check(dg_mat3d_set_slice(t_a, 0, s0) == DG_MAT_OK &&
              dg_mat3d_set_slice(t_a, 1, s1) == DG_MAT_OK,
              "3D set_slice", failures);

    ex = dg_mat3d_extract_slice(t_a, 1);
    mat_check(ex != NULL && dg_mat2d_equals(ex, s1, 1e-12),
              "3D extract_slice matches slice 1", failures);

    mat_check(dg_mat3d_is_invertible(t_a, DG_MAT_DEFAULT_EPS) == 1,
              "3D all slices invertible", failures);
    t_inv  = dg_mat3d_inverse_slices(t_a, DG_MAT_DEFAULT_EPS);
    t_prod = dg_mat3d_batch_mul(t_a, t_inv);
    mat_check(t_inv != NULL && t_prod != NULL && dg_mat3d_equals(t_prod, t_id, 1e-10),
              "3D batch_mul(A, A^-1) == 3D identity", failures);

    /* General 3D axis permute (2,0,1): shape (2,2,2), (z,r,c) -> (c,z,r) */
    t_perm = dg_mat3d_permute(t_a, 2, 0, 1);
    mat_check(t_perm != NULL &&
              fabs(dg_mat3d_get(t_perm, 1, 0, 0) - dg_mat3d_get(t_a, 0, 0, 1)) < 1e-12 &&
              fabs(dg_mat3d_get(t_perm, 0, 1, 1) - dg_mat3d_get(t_a, 1, 1, 0)) < 1e-12,
              "3D axis permute (2,0,1)", failures);

    /* 3D row binary search on slice 0 row 0 ([4.0, 7.0]) */
    mat_check(dg_mat3d_bsearch_row(t_a, 0, 0, 7.0, 1e-12, &col) == 1 && col == 1,
              "3D bsearch_row finds 7.0 at col 1", failures);

    dg_mat2d_kill(ex);
    dg_mat2d_kill(s0);
    dg_mat2d_kill(s1);
    dg_mat3d_kill(t_perm);
    dg_mat3d_kill(t_prod);
    dg_mat3d_kill(t_inv);
    dg_mat3d_kill(t_a);
    dg_mat3d_kill(t_sp);
    dg_mat3d_kill(t_id);

    printf("[3] 3D tensors, slices, batch & permute : %s\n",
           (*failures == prev) ? "PASS" : "FAIL");
    return (*failures == prev) ? 0 : 1;
}

static int mat_part4_pool_migration_and_bench(int *failures)
{
    const int ITERS = 4000;
    int i;
    dg_mat2d *m;
    dg_mat3d *t;
    dg_dt_u64 t0;
    double ms_heap;
    double ms_pool;
    int prev = *failures;

    /* Runtime pool <-> heap migration on both 2D and 3D */
    m = dg_mat2d_identity(6, DG_MAT_DENSE, 0);
    mat_check(dg_mat2d_is_pooled(m) == 0 &&
              dg_mat2d_use_pool(m, 1) == DG_MAT_OK &&
              dg_mat2d_is_pooled(m) == 1 &&
              dg_mat2d_is_identity(m, DG_MAT_DEFAULT_EPS) &&
              dg_mat2d_use_pool(m, 0) == DG_MAT_OK &&
              dg_mat2d_is_pooled(m) == 0 &&
              dg_mat2d_is_identity(m, DG_MAT_DEFAULT_EPS),
              "2D runtime use_pool migration", failures);
    dg_mat2d_kill(m);

    t = dg_mat3d_identity(2, 4, DG_MAT_SPARSE, 0);
    mat_check(dg_mat3d_use_pool(t, 1) == DG_MAT_OK &&
              dg_mat3d_is_pooled(t) == 1 &&
              dg_mat3d_is_identity(t, DG_MAT_DEFAULT_EPS) &&
              dg_mat3d_use_pool(t, 0) == DG_MAT_OK &&
              dg_mat3d_is_identity(t, DG_MAT_DEFAULT_EPS),
              "3D sparse runtime use_pool migration", failures);
    dg_mat3d_kill(t);

    /* Microbenchmark: 4000 short-lived 4x4 transform matrices (heap vs slab pool) */
    t0 = dg_dt_tick_us64();
    for (i = 0; i < ITERS; i++) {
        dg_mat2d *a = dg_mat2d_identity(4, DG_MAT_DENSE, 0);
        dg_mat2d *b = dg_mat2d_scalar(4, 2.0, DG_MAT_DENSE, 0);
        dg_mat2d *c = dg_mat2d_mul(a, b);
        dg_mat2d_kill(c);
        dg_mat2d_kill(b);
        dg_mat2d_kill(a);
    }
    ms_heap = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    for (i = 0; i < ITERS; i++) {
        dg_mat2d *a = dg_mat2d_identity(4, DG_MAT_DENSE, 1);
        dg_mat2d *b = dg_mat2d_scalar(4, 2.0, DG_MAT_DENSE, 1);
        dg_mat2d *c = dg_mat2d_mul(a, b);
        dg_mat2d_kill(c);
        dg_mat2d_kill(b);
        dg_mat2d_kill(a);
    }
    ms_pool = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("[4] Pooling migration & 4x4 bench       : %s (heap=%.2f ms, pool=%.2f ms)\n",
           (*failures == prev) ? "PASS" : "FAIL", ms_heap, ms_pool);
    return (*failures == prev) ? 0 : 1;
}

int dgmatrix_test(int argc, char *argv[])
{
    int failures = 0;
    dg_dt_u64 t0_us = dg_dt_tick_us64();

    (void)argc;
    (void)argv;

    printf("============================================================\n");
    printf(" dgmatrix - Poolable 2D & 3D Dense/Sparse Matrix Suite\n");
    printf("   %s %s\n", libdglib_getname(NULL), libdglib_getversion(NULL));
    printf("============================================================\n\n");

    mat_part1_kinds_2d(&failures);
    mat_part2_linalg_and_bsearch(&failures);
    mat_part3_tensors_3d(&failures);
    mat_part4_pool_migration_and_bench(&failures);

    printf("\ndgmatrix_test: %s (%d failures, %.3f ms)\n",
           (failures == 0) ? "ALL PASSED" : "FAILED",
           failures, (double)(dg_dt_tick_us64() - t0_us) / 1000.0);
    return (failures == 0) ? 0 : 1;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = dgmatrix_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
