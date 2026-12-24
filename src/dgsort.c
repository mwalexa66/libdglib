/******************************************************************************
 * MIT License
 * Dogging God 89 Library (c) 1989-2026 Dogging God in Thailand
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
 * @file dgsort.c
 * @brief Implementation of super-optimized non-recursive Introsort/Quicksort,
 *        Ciura-gap Shellsort, strictly stable iterative hybrid Mergesort,
 *        and iterative binary search routines.
 */

#include "libdglib.h"
#include "dgsort.h"

#include <stdlib.h>
#include <string.h>

#define DG_SORT_STACK_ELEM_MAX   256
#define DG_SORT_STACK_MERGE_MAX  4096
#define DG_SORT_MERGE_RUN        16
#define DG_SORT_QSORT_CUTOFF     16
#define DG_SORT_QSORT_STACK_CAP  128

/*
 * Check that (nmemb * size) does not overflow size_t.
 */
static int dg_sort_mul_safe(size_t nmemb, size_t size, size_t *out_bytes)
{
    if (size == 0) {
        return 0;
    }
    if (nmemb > ((size_t)-1) / size) {
        return 0;
    }
    if (out_bytes != NULL) {
        *out_bytes = nmemb * size;
    }
    return 1;
}

/*
 * Strictly stable insertion sort for small runs (length <= DG_SORT_MERGE_RUN).
 * Uses strict `>` comparison (`cmp(a[j-1], key) > 0`) to preserve stability.
 */
static void dg_insertion_sort_run(unsigned char *arr,
                                  size_t count,
                                  size_t size,
                                  unsigned char *tmp,
                                  dg_sort_cmp_fn cmp,
                                  void *user_ctx)
{
    size_t i;

    for (i = 1; i < count; i++) {
        unsigned char *cur = arr + (i * size);
        unsigned char *prev = cur - size;

        if (cmp(prev, cur, user_ctx) > 0) {
            size_t j = i;
            memcpy(tmp, cur, size);
            do {
                memcpy(arr + (j * size), arr + ((j - 1) * size), size);
                j--;
            } while (j > 0 && cmp(arr + ((j - 1) * size), tmp, user_ctx) > 0);
            memcpy(arr + (j * size), tmp, size);
        }
    }
}

/* =========================================================================
 * Super-Optimized Non-Recursive Introsort / Quicksort (Zero Heap Alloc)
 * ========================================================================= */

/*
 * Alignment- and strict-aliasing-safe element swap with fixed-width 4/8-byte
 * register fast paths and chunked stack swap for arbitrarily large structs.
 */
static void dg_sort_swap(unsigned char *a, unsigned char *b, size_t size)
{
    if (a == b) {
        return;
    }
    if (size == 4) {
        unsigned char t[4];
        memcpy(t, a, 4);
        memcpy(a, b, 4);
        memcpy(b, t, 4);
    } else if (size == 8) {
        unsigned char t[8];
        memcpy(t, a, 8);
        memcpy(a, b, 8);
        memcpy(b, t, 8);
    } else {
        unsigned char buf[64];
        while (size > sizeof(buf)) {
            memcpy(buf, a, sizeof(buf));
            memcpy(a, b, sizeof(buf));
            memcpy(b, buf, sizeof(buf));
            a += sizeof(buf);
            b += sizeof(buf);
            size -= sizeof(buf);
        }
        if (size > 0) {
            memcpy(buf, a, size);
            memcpy(a, b, size);
            memcpy(b, buf, size);
        }
    }
}

/*
 * Zero-allocation insertion sort for small quicksort partitions (count <= 16).
 */
static void dg_qsort_insertion(unsigned char *lo,
                               unsigned char *hi,
                               size_t size,
                               dg_sort_cmp_fn cmp,
                               void *user_ctx)
{
    unsigned char *cur;

    if (size == 4) {
        for (cur = lo + 4; cur <= hi; cur += 4) {
            if (cmp(cur - 4, cur, user_ctx) > 0) {
                unsigned char key[4];
                unsigned char *p = cur;
                memcpy(key, cur, 4);
                do {
                    memcpy(p, p - 4, 4);
                    p -= 4;
                } while (p > lo && cmp(p - 4, key, user_ctx) > 0);
                memcpy(p, key, 4);
            }
        }
    } else if (size == 8) {
        for (cur = lo + 8; cur <= hi; cur += 8) {
            if (cmp(cur - 8, cur, user_ctx) > 0) {
                unsigned char key[8];
                unsigned char *p = cur;
                memcpy(key, cur, 8);
                do {
                    memcpy(p, p - 8, 8);
                    p -= 8;
                } while (p > lo && cmp(p - 8, key, user_ctx) > 0);
                memcpy(p, key, 8);
            }
        }
    } else if (size <= DG_SORT_STACK_ELEM_MAX) {
        unsigned char key[DG_SORT_STACK_ELEM_MAX];
        for (cur = lo + size; cur <= hi; cur += size) {
            if (cmp(cur - size, cur, user_ctx) > 0) {
                unsigned char *p = cur;
                memcpy(key, cur, size);
                do {
                    memcpy(p, p - size, size);
                    p -= size;
                } while (p > lo && cmp(p - size, key, user_ctx) > 0);
                memcpy(p, key, size);
            }
        }
    } else {
        for (cur = lo + size; cur <= hi; cur += size) {
            unsigned char *p = cur;
            while (p > lo && cmp(p - size, p, user_ctx) > 0) {
                dg_sort_swap(p - size, p, size);
                p -= size;
            }
        }
    }
}

/*
 * In-place iterative Heapsort fallback for Introsort depth-limit exhaustion.
 * Guarantees O(n log n) worst-case time with O(1) space.
 */
static void dg_heapsort_sift_down(unsigned char *base,
                                  size_t root,
                                  size_t end,
                                  size_t size,
                                  dg_sort_cmp_fn cmp,
                                  void *user_ctx)
{
    for (;;) {
        size_t child = (root << 1) + 1;
        size_t swap_idx = root;

        if (child > end) {
            break;
        }
        if (cmp(base + (swap_idx * size), base + (child * size), user_ctx) < 0) {
            swap_idx = child;
        }
        if (child + 1 <= end &&
            cmp(base + (swap_idx * size), base + ((child + 1) * size), user_ctx) < 0) {
            swap_idx = child + 1;
        }
        if (swap_idx == root) {
            break;
        }
        dg_sort_swap(base + (root * size), base + (swap_idx * size), size);
        root = swap_idx;
    }
}

static void dg_heapsort_range(unsigned char *lo,
                              size_t count,
                              size_t size,
                              dg_sort_cmp_fn cmp,
                              void *user_ctx)
{
    size_t start;
    size_t end;

    if (count <= 1) {
        return;
    }

    start = count >> 1;
    while (start > 0) {
        start--;
        dg_heapsort_sift_down(lo, start, count - 1, size, cmp, user_ctx);
    }

    end = count - 1;
    while (end > 0) {
        dg_sort_swap(lo, lo + (end * size), size);
        end--;
        dg_heapsort_sift_down(lo, 0, end, size, cmp, user_ctx);
    }
}

/*
 * Return pointer to the median of three elements (does not mutate array).
 */
static unsigned char *dg_qsort_med3(unsigned char *a,
                                    unsigned char *b,
                                    unsigned char *c,
                                    dg_sort_cmp_fn cmp,
                                    void *user_ctx)
{
    if (cmp(a, b, user_ctx) < 0) {
        if (cmp(b, c, user_ctx) < 0) {
            return b;
        }
        return (cmp(a, c, user_ctx) < 0) ? c : a;
    }
    if (cmp(b, c, user_ctx) > 0) {
        return b;
    }
    return (cmp(a, c, user_ctx) < 0) ? a : c;
}

static size_t dg_qsort_depth_limit(size_t n)
{
    size_t d = 0;
    while (n > 1) {
        n >>= 1;
        d++;
    }
    return d << 1;
}

typedef struct dg_qsort_frame {
    unsigned char *lo;
    unsigned char *hi;
    size_t         depth;
} dg_qsort_frame;

int EXPORT dg_qsort(void *base,
                    size_t nmemb,
                    size_t size,
                    dg_sort_cmp_fn cmp,
                    void *user_ctx)
{
    dg_qsort_frame stack[DG_SORT_QSORT_STACK_CAP];
    size_t sp = 0;
    unsigned char *lo;
    unsigned char *hi;
    size_t depth;

    if (size == 0 || cmp == NULL) {
        return 0;
    }
    if (nmemb <= 1) {
        return (base != NULL || nmemb == 0) ? 1 : 0;
    }
    if (base == NULL || !dg_sort_mul_safe(nmemb, size, NULL)) {
        return 0;
    }

    lo    = (unsigned char *)base;
    hi    = lo + ((nmemb - 1) * size);
    depth = dg_qsort_depth_limit(nmemb);

    for (;;) {
        size_t n = ((size_t)(hi - lo) / size) + 1;

        if (n <= DG_SORT_QSORT_CUTOFF) {
            if (n > 1) {
                dg_qsort_insertion(lo, hi, size, cmp, user_ctx);
            }
            if (sp == 0) {
                break;
            }
            sp--;
            lo    = stack[sp].lo;
            hi    = stack[sp].hi;
            depth = stack[sp].depth;
            continue;
        }

        if (depth == 0) {
            dg_heapsort_range(lo, n, size, cmp, user_ctx);
            if (sp == 0) {
                break;
            }
            sp--;
            lo    = stack[sp].lo;
            hi    = stack[sp].hi;
            depth = stack[sp].depth;
            continue;
        }
        depth--;

        {
            unsigned char *mid = lo + ((n >> 1) * size);

            /* Tukey's Ninther (median-of-9) for partitions > 40 elements */
            if (n > 40) {
                size_t step = (n >> 3) * size;
                unsigned char *m1 = dg_qsort_med3(lo, lo + step, lo + (step << 1), cmp, user_ctx);
                unsigned char *m2 = dg_qsort_med3(mid - step, mid, mid + step, cmp, user_ctx);
                unsigned char *m3 = dg_qsort_med3(hi - (step << 1), hi - step, hi, cmp, user_ctx);
                unsigned char *piv = dg_qsort_med3(m1, m2, m3, cmp, user_ctx);
                dg_sort_swap(piv, mid, size);
            }

            /* Sort (lo, mid, hi) in-place: establishes *lo <= *mid <= *hi sentinels */
            if (cmp(mid, lo, user_ctx) < 0) {
                dg_sort_swap(lo, mid, size);
            }
            if (cmp(hi, mid, user_ctx) < 0) {
                dg_sort_swap(mid, hi, size);
                if (cmp(mid, lo, user_ctx) < 0) {
                    dg_sort_swap(lo, mid, size);
                }
            }

            /*
             * Heavy-duplicate detector: if *lo == *hi (so *lo == *mid == *hi),
             * run 3-way Dutch National Flag partitioning to collapse all equal
             * elements in a single O(n) pass.
             */
            if (cmp(lo, hi, user_ctx) == 0) {
                unsigned char *lt  = lo;
                unsigned char *cur = lo + size;
                unsigned char *gt  = hi;
                unsigned char *l_lo = lo;
                unsigned char *l_hi;
                unsigned char *r_lo;
                unsigned char *r_hi = hi;
                int has_left;
                int has_right;

                while (cur <= gt) {
                    int c = cmp(cur, lt, user_ctx);
                    if (c < 0) {
                        dg_sort_swap(lt, cur, size);
                        lt  += size;
                        cur += size;
                    } else if (c > 0) {
                        dg_sort_swap(cur, gt, size);
                        gt -= size;
                    } else {
                        cur += size;
                    }
                }

                has_left  = (lt > lo) ? 1 : 0;
                has_right = (gt < hi) ? 1 : 0;
                l_hi = has_left  ? (lt - size) : lo;
                r_lo = has_right ? (gt + size) : hi;

                if (has_left && has_right) {
                    /* Push larger partition, iterate smaller first (<= log2 stack) */
                    if ((size_t)(l_hi - l_lo) >= (size_t)(r_hi - r_lo)) {
                        stack[sp].lo    = l_lo;
                        stack[sp].hi    = l_hi;
                        stack[sp].depth = depth;
                        sp++;
                        lo = r_lo;
                        hi = r_hi;
                    } else {
                        stack[sp].lo    = r_lo;
                        stack[sp].hi    = r_hi;
                        stack[sp].depth = depth;
                        sp++;
                        lo = l_lo;
                        hi = l_hi;
                    }
                } else if (has_left) {
                    lo = l_lo;
                    hi = l_hi;
                } else if (has_right) {
                    lo = r_lo;
                    hi = r_hi;
                } else {
                    if (sp == 0) {
                        break;
                    }
                    sp--;
                    lo    = stack[sp].lo;
                    hi    = stack[sp].hi;
                    depth = stack[sp].depth;
                }
            } else {
                /*
                 * Sentinel-guarded Hoare bidirectional partition:
                 * Pivot moves to p_piv = hi - size.
                 * *lo <= *p_piv guards j; *p_piv == *p_piv guards i (zero bounds checks!).
                 */
                unsigned char *p_piv = hi - size;
                unsigned char *i_ptr = lo;
                unsigned char *j_ptr = p_piv;
                unsigned char *l_lo  = lo;
                unsigned char *l_hi;
                unsigned char *r_lo;
                unsigned char *r_hi  = hi;

                dg_sort_swap(mid, p_piv, size);

                if (size == 4) {
                    for (;;) {
                        do { i_ptr += 4; } while (cmp(i_ptr, p_piv, user_ctx) < 0);
                        do { j_ptr -= 4; } while (cmp(j_ptr, p_piv, user_ctx) > 0);
                        if (i_ptr >= j_ptr) {
                            break;
                        }
                        {
                            unsigned char t[4];
                            memcpy(t, i_ptr, 4);
                            memcpy(i_ptr, j_ptr, 4);
                            memcpy(j_ptr, t, 4);
                        }
                    }
                } else if (size == 8) {
                    for (;;) {
                        do { i_ptr += 8; } while (cmp(i_ptr, p_piv, user_ctx) < 0);
                        do { j_ptr -= 8; } while (cmp(j_ptr, p_piv, user_ctx) > 0);
                        if (i_ptr >= j_ptr) {
                            break;
                        }
                        {
                            unsigned char t[8];
                            memcpy(t, i_ptr, 8);
                            memcpy(i_ptr, j_ptr, 8);
                            memcpy(j_ptr, t, 8);
                        }
                    }
                } else {
                    for (;;) {
                        do { i_ptr += size; } while (cmp(i_ptr, p_piv, user_ctx) < 0);
                        do { j_ptr -= size; } while (cmp(j_ptr, p_piv, user_ctx) > 0);
                        if (i_ptr >= j_ptr) {
                            break;
                        }
                        dg_sort_swap(i_ptr, j_ptr, size);
                    }
                }

                dg_sort_swap(i_ptr, p_piv, size);

                l_hi = i_ptr - size;
                r_lo = i_ptr + size;

                /* Push larger side onto stack, loop on smaller side */
                if ((size_t)(l_hi - l_lo) >= (size_t)(r_hi - r_lo)) {
                    if (l_lo < l_hi) {
                        stack[sp].lo    = l_lo;
                        stack[sp].hi    = l_hi;
                        stack[sp].depth = depth;
                        sp++;
                    }
                    if (r_lo < r_hi) {
                        lo = r_lo;
                        hi = r_hi;
                    } else if (sp > 0) {
                        sp--;
                        lo    = stack[sp].lo;
                        hi    = stack[sp].hi;
                        depth = stack[sp].depth;
                    } else {
                        break;
                    }
                } else {
                    if (r_lo < r_hi) {
                        stack[sp].lo    = r_lo;
                        stack[sp].hi    = r_hi;
                        stack[sp].depth = depth;
                        sp++;
                    }
                    if (l_lo < l_hi) {
                        lo = l_lo;
                        hi = l_hi;
                    } else if (sp > 0) {
                        sp--;
                        lo    = stack[sp].lo;
                        hi    = stack[sp].hi;
                        depth = stack[sp].depth;
                    } else {
                        break;
                    }
                }
            }
        }
    }

    return 1;
}

/* =========================================================================
 * Generic Ciura-Gap Shellsort (In-Place, Iterative, Zero-Alloc <= 256 B)
 * ========================================================================= */

int EXPORT dg_shellsort(void *base,
                        size_t nmemb,
                        size_t size,
                        dg_sort_cmp_fn cmp,
                        void *user_ctx)
{
    /*
     * Marcin Ciura's empirical optimal Shellsort gap sequence (2001),
     * extended dynamically by h = floor(h * 2.25) for very large arrays.
     */
    static const size_t ciura_base[] = {
        1, 4, 10, 23, 57, 132, 301, 701, 1750
    };
    const size_t ciura_count = sizeof(ciura_base) / sizeof(ciura_base[0]);
    size_t gaps[64];
    size_t gap_count = 0;
    size_t g_idx;
    unsigned char stack_tmp[DG_SORT_STACK_ELEM_MAX];
    unsigned char *tmp;
    unsigned char *arr;
    int heap_tmp = 0;

    if (size == 0 || cmp == NULL) {
        return 0;
    }
    if (nmemb <= 1) {
        return (base != NULL || nmemb == 0) ? 1 : 0;
    }
    if (base == NULL || !dg_sort_mul_safe(nmemb, size, NULL)) {
        return 0;
    }

    /* Populate gap sequence < nmemb */
    for (g_idx = 0; g_idx < ciura_count && ciura_base[g_idx] < nmemb; g_idx++) {
        gaps[gap_count++] = ciura_base[g_idx];
    }
    if (gap_count == ciura_count) {
        size_t h = gaps[gap_count - 1];
        while (gap_count < (sizeof(gaps) / sizeof(gaps[0]))) {
            /* h_next = floor(h * 9 / 4) with overflow guard */
            size_t next_h;
            if (h > (((size_t)-1) / 9)) {
                break;
            }
            next_h = (h * 9) / 4;
            if (next_h <= h || next_h >= nmemb) {
                break;
            }
            gaps[gap_count++] = next_h;
            h = next_h;
        }
    }

    if (size <= DG_SORT_STACK_ELEM_MAX) {
        tmp = stack_tmp;
    } else {
        tmp = (unsigned char *)g_dg_alloc.malloc_fn(size);
        if (tmp == NULL) {
            return 0;
        }
        heap_tmp = 1;
    }

    arr = (unsigned char *)base;

    /* Specialized zero-call fast path for pointer / 4-byte / 8-byte elements */
    if (size == sizeof(void *)) {
        const size_t esz = sizeof(void *);
        while (gap_count > 0) {
            size_t gap = gaps[--gap_count];
            size_t step = gap * esz;
            size_t i;

            for (i = gap; i < nmemb; i++) {
                unsigned char *cur = arr + (i * esz);
                unsigned char *prev = cur - step;

                if (cmp(prev, cur, user_ctx) > 0) {
                    size_t j = i;
                    unsigned char key_buf[sizeof(void *)];
                    memcpy(key_buf, cur, esz);
                    do {
                        memcpy(arr + (j * esz), arr + ((j - gap) * esz), esz);
                        j -= gap;
                    } while (j >= gap && cmp(arr + ((j - gap) * esz), key_buf, user_ctx) > 0);
                    memcpy(arr + (j * esz), key_buf, esz);
                }
            }
        }
    } else if (size == sizeof(int)) {
        const size_t esz = sizeof(int);
        while (gap_count > 0) {
            size_t gap = gaps[--gap_count];
            size_t step = gap * esz;
            size_t i;

            for (i = gap; i < nmemb; i++) {
                unsigned char *cur = arr + (i * esz);
                unsigned char *prev = cur - step;

                if (cmp(prev, cur, user_ctx) > 0) {
                    size_t j = i;
                    unsigned char key_buf[sizeof(int)];
                    memcpy(key_buf, cur, esz);
                    do {
                        memcpy(arr + (j * esz), arr + ((j - gap) * esz), esz);
                        j -= gap;
                    } while (j >= gap && cmp(arr + ((j - gap) * esz), key_buf, user_ctx) > 0);
                    memcpy(arr + (j * esz), key_buf, esz);
                }
            }
        }
    } else {
        while (gap_count > 0) {
            size_t gap = gaps[--gap_count];
            size_t step = gap * size;
            size_t i;

            for (i = gap; i < nmemb; i++) {
                unsigned char *cur = arr + (i * size);
                unsigned char *prev = cur - step;

                if (cmp(prev, cur, user_ctx) > 0) {
                    size_t j = i;
                    memcpy(tmp, cur, size);
                    do {
                        memcpy(arr + (j * size), arr + ((j - gap) * size), size);
                        j -= gap;
                    } while (j >= gap && cmp(arr + ((j - gap) * size), tmp, user_ctx) > 0);
                    memcpy(arr + (j * size), tmp, size);
                }
            }
        }
    }

    if (heap_tmp) {
        g_dg_alloc.free_fn(tmp);
    }
    return 1;
}

/* =========================================================================
 * Strictly Stable Iterative Hybrid Mergesort (Multi-Key Friendly)
 * ========================================================================= */

int EXPORT dg_mergesort_buf(void *base,
                            size_t nmemb,
                            size_t size,
                            void *scratch,
                            dg_sort_cmp_fn cmp,
                            void *user_ctx)
{
    size_t total_bytes = 0;
    unsigned char *src;
    unsigned char *dst;
    unsigned char *base_bytes;
    size_t width;
    size_t i;

    if (size == 0 || cmp == NULL) {
        return 0;
    }
    if (nmemb <= 1) {
        return (base != NULL || nmemb == 0) ? 1 : 0;
    }
    if (base == NULL || scratch == NULL) {
        return 0;
    }
    if (!dg_sort_mul_safe(nmemb, size, &total_bytes)) {
        return 0;
    }

    base_bytes = (unsigned char *)base;

    /*
     * Phase 1: Sort contiguous runs of up to DG_SORT_MERGE_RUN elements in-place
     * using strictly stable insertion sort (uses first `size` bytes of scratch
     * as element swap temp, avoiding any extra stack/heap buffer).
     */
    for (i = 0; i < nmemb; i += DG_SORT_MERGE_RUN) {
        size_t run_len = nmemb - i;
        if (run_len > DG_SORT_MERGE_RUN) {
            run_len = DG_SORT_MERGE_RUN;
        }
        dg_insertion_sort_run(base_bytes + (i * size), run_len, size,
                              (unsigned char *)scratch, cmp, user_ctx);
    }

    if (nmemb <= DG_SORT_MERGE_RUN) {
        return 1;
    }

    /*
     * Phase 2: Iterative bottom-up ping-pong merging between src and dst.
     */
    src = base_bytes;
    dst = (unsigned char *)scratch;

    for (width = DG_SORT_MERGE_RUN; width < nmemb; width <<= 1) {
        unsigned char *tmp_swap;

        for (i = 0; i < nmemb; i += (width << 1)) {
            size_t left = i;
            size_t mid = i + width;
            size_t right;

            if (mid >= nmemb) {
                /* Trailing single run: copy directly to dst */
                memcpy(dst + (left * size), src + (left * size),
                       (nmemb - left) * size);
                break;
            }

            right = mid + width;
            if (right > nmemb) {
                right = nmemb;
            }

            /* Already-sorted fast path: if last(left) <= first(right), bulk copy */
            if (cmp(src + ((mid - 1) * size), src + (mid * size), user_ctx) <= 0) {
                memcpy(dst + (left * size), src + (left * size),
                       (right - left) * size);
            } else {
                unsigned char *p_l = src + (left * size);
                unsigned char *p_l_end = src + (mid * size);
                unsigned char *p_r = p_l_end;
                unsigned char *p_r_end = src + (right * size);
                unsigned char *p_out = dst + (left * size);

                /* Strictly stable merge: <= picks left element on ties */
                while (p_l < p_l_end && p_r < p_r_end) {
                    if (cmp(p_l, p_r, user_ctx) <= 0) {
                        memcpy(p_out, p_l, size);
                        p_l += size;
                    } else {
                        memcpy(p_out, p_r, size);
                        p_r += size;
                    }
                    p_out += size;
                }

                if (p_l < p_l_end) {
                    memcpy(p_out, p_l, (size_t)(p_l_end - p_l));
                } else if (p_r < p_r_end) {
                    memcpy(p_out, p_r, (size_t)(p_r_end - p_r));
                }
            }
        }

        /* Swap ping-pong buffers */
        tmp_swap = src;
        src = dst;
        dst = tmp_swap;

        /* Guard against width <<= 1 overflow on huge nmemb */
        if (width > (((size_t)-1) >> 1)) {
            break;
        }
    }

    /* If odd number of merge passes ended in scratch, copy back once */
    if (src != base_bytes) {
        memcpy(base_bytes, src, total_bytes);
    }

    return 1;
}

int EXPORT dg_mergesort(void *base,
                        size_t nmemb,
                        size_t size,
                        dg_sort_cmp_fn cmp,
                        void *user_ctx)
{
    size_t total_bytes = 0;
    unsigned char stack_buf[DG_SORT_STACK_MERGE_MAX];
    void *scratch;
    int rc;

    if (size == 0 || cmp == NULL) {
        return 0;
    }
    if (nmemb <= 1) {
        return (base != NULL || nmemb == 0) ? 1 : 0;
    }
    if (base == NULL || !dg_sort_mul_safe(nmemb, size, &total_bytes)) {
        return 0;
    }

    if (total_bytes <= DG_SORT_STACK_MERGE_MAX) {
        return dg_mergesort_buf(base, nmemb, size, stack_buf, cmp, user_ctx);
    }

    scratch = g_dg_alloc.malloc_fn(total_bytes);
    if (scratch == NULL) {
        return 0;
    }

    rc = dg_mergesort_buf(base, nmemb, size, scratch, cmp, user_ctx);
    g_dg_alloc.free_fn(scratch);
    return rc;
}

/* =========================================================================
 * Iterative Binary Search, Lower/Upper Bounds & Sortedness Check
 * ========================================================================= */

size_t EXPORT dg_bsearch_index(const void *key,
                               const void *base,
                               size_t nmemb,
                               size_t size,
                               dg_sort_cmp_fn cmp,
                               void *user_ctx)
{
    const unsigned char *arr;
    size_t lo;
    size_t hi;

    if (key == NULL || cmp == NULL || size == 0) {
        return DG_SORT_NOT_FOUND;
    }
    if (nmemb == 0) {
        return DG_SORT_NOT_FOUND;
    }
    if (base == NULL || !dg_sort_mul_safe(nmemb, size, NULL)) {
        return DG_SORT_NOT_FOUND;
    }

    arr = (const unsigned char *)base;
    lo = 0;
    hi = nmemb;

    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        int c = cmp(key, arr + (mid * size), user_ctx);

        if (c == 0) {
            return mid;
        }
        if (c < 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }

    return DG_SORT_NOT_FOUND;
}

void EXPORT *dg_bsearch(const void *key,
                        const void *base,
                        size_t nmemb,
                        size_t size,
                        dg_sort_cmp_fn cmp,
                        void *user_ctx)
{
    size_t idx = dg_bsearch_index(key, base, nmemb, size, cmp, user_ctx);

    if (idx == DG_SORT_NOT_FOUND) {
        return NULL;
    }
    return (void *)((const unsigned char *)base + (idx * size));
}

size_t EXPORT dg_lower_bound(const void *key,
                             const void *base,
                             size_t nmemb,
                             size_t size,
                             dg_sort_cmp_fn cmp,
                             void *user_ctx)
{
    const unsigned char *arr;
    size_t lo;
    size_t hi;

    if (key == NULL || cmp == NULL || size == 0) {
        return DG_SORT_NOT_FOUND;
    }
    if (nmemb == 0) {
        return 0;
    }
    if (base == NULL || !dg_sort_mul_safe(nmemb, size, NULL)) {
        return DG_SORT_NOT_FOUND;
    }

    arr = (const unsigned char *)base;
    lo = 0;
    hi = nmemb;

    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        if (cmp(arr + (mid * size), key, user_ctx) < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }

    return lo;
}

size_t EXPORT dg_upper_bound(const void *key,
                             const void *base,
                             size_t nmemb,
                             size_t size,
                             dg_sort_cmp_fn cmp,
                             void *user_ctx)
{
    const unsigned char *arr;
    size_t lo;
    size_t hi;

    if (key == NULL || cmp == NULL || size == 0) {
        return DG_SORT_NOT_FOUND;
    }
    if (nmemb == 0) {
        return 0;
    }
    if (base == NULL || !dg_sort_mul_safe(nmemb, size, NULL)) {
        return DG_SORT_NOT_FOUND;
    }

    arr = (const unsigned char *)base;
    lo = 0;
    hi = nmemb;

    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        if (cmp(arr + (mid * size), key, user_ctx) <= 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }

    return lo;
}

int EXPORT dg_is_sorted(const void *base,
                        size_t nmemb,
                        size_t size,
                        dg_sort_cmp_fn cmp,
                        void *user_ctx)
{
    const unsigned char *arr;
    size_t i;

    if (size == 0 || cmp == NULL) {
        return 0;
    }
    if (nmemb <= 1) {
        return (base != NULL || nmemb == 0) ? 1 : 0;
    }
    if (base == NULL || !dg_sort_mul_safe(nmemb, size, NULL)) {
        return 0;
    }

    arr = (const unsigned char *)base;
    for (i = 1; i < nmemb; i++) {
        if (cmp(arr + ((i - 1) * size), arr + (i * size), user_ctx) > 0) {
            return 0;
        }
    }
    return 1;
}
