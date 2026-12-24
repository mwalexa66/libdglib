/******************************************************************************
 * MIT License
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
 * @file dgfft.c
 * @brief Portable strict ANSI C89 O(N log N) Fast Fourier Transform implementation.
 *
 * Combines iterative Cooley-Tukey Radix-2 (for powers of two, with specialized
 * multiplication-free stages 2 & 4 and precomputed twiddle tables) with
 * Bluestein's Chirp-Z algorithm (for arbitrary non-power-of-two lengths).
 */

#include "libdglib.h"
#include "dgfft.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Optional custom allocator hooks */
#ifndef DG_FFT_MALLOC
#  define DG_FFT_MALLOC(sz) g_dg_alloc.malloc_fn(sz)
#endif
#ifndef DG_FFT_FREE
#  define DG_FFT_FREE(ptr) g_dg_alloc.free_fn(ptr)
#endif

#define DG_FFT_PI 3.14159265358979323846264338327950288

struct dg_fft_plan {
    size_t      n;               /* Logical transform length */
    size_t      m;               /* Radix-2 length (== n if pow2, else next_pow2(2n-1)) */
    int         is_bluestein;    /* 0 = direct Radix-2, 1 = Bluestein Chirp-Z */
    size_t     *bitrev;          /* Precomputed bit-reversal table of length m */
    dg_complex *twiddles;        /* Forward twiddle factors exp(-i*2*pi*k/m), len m/2 */
    dg_complex *chirp;           /* Bluestein chirp w[k] = exp(-i*pi*k^2/n), len n */
    dg_complex *bluestein_b_fft; /* Precomputed FFT_m(b) kernel, len m */
    dg_complex *work;            /* Reusable scratch buffer of length m (Bluestein) */
};

static void *dg_fft_alloc_array(size_t count, size_t elem_size)
{
    if (count == 0 || elem_size == 0) {
        return NULL;
    }
    if (count > ((size_t)-1) / elem_size) {
        return NULL;
    }
    return DG_FFT_MALLOC(count * elem_size);
}

/****************************************************************************
 * Complex number arithmetic (dg_complex)
 ****************************************************************************/
dg_complex EXPORT dg_complex_make(double re, double im)
{
    dg_complex z;
    z.re = re;
    z.im = im;
    return z;
}

dg_complex EXPORT dg_complex_from_polar(double mag, double phase_rad)
{
    dg_complex z;
    z.re = mag * cos(phase_rad);
    z.im = mag * sin(phase_rad);
    return z;
}

dg_complex EXPORT dg_complex_add(dg_complex a, dg_complex b)
{
    dg_complex z;
    z.re = a.re + b.re;
    z.im = a.im + b.im;
    return z;
}

dg_complex EXPORT dg_complex_sub(dg_complex a, dg_complex b)
{
    dg_complex z;
    z.re = a.re - b.re;
    z.im = a.im - b.im;
    return z;
}

dg_complex EXPORT dg_complex_mul(dg_complex a, dg_complex b)
{
    dg_complex z;
    z.re = a.re * b.re - a.im * b.im;
    z.im = a.re * b.im + a.im * b.re;
    return z;
}

int EXPORT dg_complex_div_safe(dg_complex a, dg_complex b, dg_complex *out)
{
    double abs_re;
    double abs_im;
    double r;
    double denom;

    if (out == NULL) {
        return DG_FFT_ERR_INVALID;
    }
    if (b.re == 0.0 && b.im == 0.0) {
        out->re = 0.0;
        out->im = 0.0;
        return DG_FFT_ERR_INVALID;
    }

    abs_re = fabs(b.re);
    abs_im = fabs(b.im);
    /* Smith's overflow-safe complex division */
    if (abs_re >= abs_im) {
        r = b.im / b.re;
        denom = b.re + b.im * r;
        out->re = (a.re + a.im * r) / denom;
        out->im = (a.im - a.re * r) / denom;
    } else {
        r = b.re / b.im;
        denom = b.im + b.re * r;
        out->re = (a.re * r + a.im) / denom;
        out->im = (a.im * r - a.re) / denom;
    }
    return DG_FFT_OK;
}

dg_complex EXPORT dg_complex_div(dg_complex a, dg_complex b)
{
    dg_complex z;
    (void)dg_complex_div_safe(a, b, &z);
    return z;
}

dg_complex EXPORT dg_complex_scale(dg_complex a, double s)
{
    dg_complex z;
    z.re = a.re * s;
    z.im = a.im * s;
    return z;
}

dg_complex EXPORT dg_complex_neg(dg_complex a)
{
    dg_complex z;
    z.re = -a.re;
    z.im = -a.im;
    return z;
}

dg_complex EXPORT dg_complex_conj(dg_complex a)
{
    dg_complex z;
    z.re = a.re;
    z.im = -a.im;
    return z;
}

double EXPORT dg_complex_abs(dg_complex a)
{
    double x = fabs(a.re);
    double y = fabs(a.im);
    double t;

    if (x == 0.0) {
        return y;
    }
    if (y == 0.0) {
        return x;
    }
    if (x > y) {
        t = y / x;
        return x * sqrt(1.0 + t * t);
    }
    t = x / y;
    return y * sqrt(1.0 + t * t);
}

double EXPORT dg_complex_norm(dg_complex a)
{
    return a.re * a.re + a.im * a.im;
}

double EXPORT dg_complex_arg(dg_complex a)
{
    return atan2(a.im, a.re);
}

dg_complex EXPORT dg_complex_sqrt(dg_complex a)
{
    dg_complex z;
    double mag;
    double w;

    if (a.re == 0.0 && a.im == 0.0) {
        z.re = 0.0;
        z.im = 0.0;
        return z;
    }
    mag = dg_complex_abs(a);
    if (a.re >= 0.0) {
        w = sqrt(0.5 * (mag + a.re));
        z.re = w;
        z.im = (w != 0.0) ? (0.5 * a.im / w) : 0.0;
    } else {
        w = sqrt(0.5 * (mag - a.re));
        z.re = (w != 0.0) ? (0.5 * fabs(a.im) / w) : 0.0;
        z.im = (a.im < 0.0) ? -w : w;
    }
    return z;
}

dg_complex EXPORT dg_complex_exp(dg_complex a)
{
    dg_complex z;
    double er = exp(a.re);
    z.re = er * cos(a.im);
    z.im = er * sin(a.im);
    return z;
}

int EXPORT dg_complex_eq(dg_complex a, dg_complex b, double eps)
{
    if (eps < 0.0) {
        eps = 0.0;
    }
    return (fabs(a.re - b.re) <= eps && fabs(a.im - b.im) <= eps) ? 1 : 0;
}

/****************************************************************************
 * Size & bit-reversal helpers
 ****************************************************************************/
int EXPORT dg_fft_is_pow2(size_t n)
{
    return (n != 0 && (n & (n - 1)) == 0) ? 1 : 0;
}

size_t EXPORT dg_fft_next_pow2(size_t n)
{
    size_t p;

    if (n <= 1) {
        return 1;
    }
    p = 1;
    while (p < n) {
        if (p > ((size_t)-1) >> 1) {
            return 0; /* overflow */
        }
        p <<= 1;
    }
    return p;
}

static void dg_build_bitrev(size_t *bitrev, size_t m)
{
    size_t i;
    size_t j;
    size_t bit;

    bitrev[0] = 0;
    j = 0;
    for (i = 1; i < m; i++) {
        bit = m >> 1;
        while ((j & bit) != 0) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        bitrev[i] = j;
    }
}

/****************************************************************************
 * Core iterative Cooley-Tukey Radix-2 engine (zero heap allocations)
 ****************************************************************************/
static void dg_radix2_exec(const dg_fft_plan *plan, const dg_complex *in,
                           dg_complex *out, int dir)
{
    size_t m;
    size_t i;
    size_t j;
    size_t len;
    size_t half;
    size_t step;
    const size_t *bitrev;
    const dg_complex *tw;

    m = plan->m;
    if (m <= 1) {
        if (m == 1 && in != out) {
            out[0] = in[0];
        }
        return;
    }

    bitrev = plan->bitrev;
    tw     = plan->twiddles;

    /* 1. Bit-reversal permutation */
    if (in == out) {
        for (i = 0; i < m; i++) {
            j = bitrev[i];
            if (i < j) {
                dg_complex tmp = out[i];
                out[i] = out[j];
                out[j] = tmp;
            }
        }
    } else {
        for (i = 0; i < m; i++) {
            out[bitrev[i]] = in[i];
        }
    }

    /* 2. Specialized Stage 1 (len = 2, zero multiplications) */
    for (i = 0; i < m; i += 2) {
        double u0r = out[i].re;
        double u0i = out[i].im;
        double u1r = out[i + 1].re;
        double u1i = out[i + 1].im;

        out[i].re     = u0r + u1r;
        out[i].im     = u0i + u1i;
        out[i + 1].re = u0r - u1r;
        out[i + 1].im = u0i - u1i;
    }

    /* 3. Specialized Stage 2 (len = 4, zero multiplications) */
    if (m >= 4) {
        if (dir == DG_FFT_FORWARD) {
            for (i = 0; i < m; i += 4) {
                double a0r = out[i].re,     a0i = out[i].im;
                double a1r = out[i + 1].re, a1i = out[i + 1].im;
                double a2r = out[i + 2].re, a2i = out[i + 2].im;
                double a3r = out[i + 3].re, a3i = out[i + 3].im;
                /* w(1) = -i => a3 * (-i) = (a3i, -a3r) */
                out[i].re     = a0r + a2r;
                out[i].im     = a0i + a2i;
                out[i + 2].re = a0r - a2r;
                out[i + 2].im = a0i - a2i;
                out[i + 1].re = a1r + a3i;
                out[i + 1].im = a1i - a3r;
                out[i + 3].re = a1r - a3i;
                out[i + 3].im = a1i + a3r;
            }
        } else {
            for (i = 0; i < m; i += 4) {
                double a0r = out[i].re,     a0i = out[i].im;
                double a1r = out[i + 1].re, a1i = out[i + 1].im;
                double a2r = out[i + 2].re, a2i = out[i + 2].im;
                double a3r = out[i + 3].re, a3i = out[i + 3].im;
                /* w(1) = +i => a3 * (+i) = (-a3i, +a3r) */
                out[i].re     = a0r + a2r;
                out[i].im     = a0i + a2i;
                out[i + 2].re = a0r - a2r;
                out[i + 2].im = a0i - a2i;
                out[i + 1].re = a1r - a3i;
                out[i + 1].im = a1i + a3r;
                out[i + 3].re = a1r + a3i;
                out[i + 3].im = a1i - a3r;
            }
        }
    }

    /* 4. General butterfly stages (len = 8, 16, ..., m) */
    for (len = 8; len <= m; len <<= 1) {
        half = len >> 1;
        step = m / len;

        if (dir == DG_FFT_FORWARD) {
            for (i = 0; i < m; i += len) {
                for (j = 0; j < half; j++) {
                    double wr = tw[j * step].re;
                    double wi = tw[j * step].im;
                    double ur = out[i + j].re;
                    double ui = out[i + j].im;
                    double vr = out[i + j + half].re;
                    double vi = out[i + j + half].im;
                    double tr = vr * wr - vi * wi;
                    double ti = vr * wi + vi * wr;

                    out[i + j].re        = ur + tr;
                    out[i + j].im        = ui + ti;
                    out[i + j + half].re = ur - tr;
                    out[i + j + half].im = ui - ti;
                }
            }
        } else {
            for (i = 0; i < m; i += len) {
                for (j = 0; j < half; j++) {
                    double wr =  tw[j * step].re;
                    double wi = -tw[j * step].im;
                    double ur = out[i + j].re;
                    double ui = out[i + j].im;
                    double vr = out[i + j + half].re;
                    double vi = out[i + j + half].im;
                    double tr = vr * wr - vi * wi;
                    double ti = vr * wi + vi * wr;

                    out[i + j].re        = ur + tr;
                    out[i + j].im        = ui + ti;
                    out[i + j + half].re = ur - tr;
                    out[i + j + half].im = ui - ti;
                }
            }
        }
    }

    /* 5. Normalize inverse transform by 1/m */
    if (dir == DG_FFT_INVERSE) {
        double inv_m = 1.0 / (double)m;
        for (i = 0; i < m; i++) {
            out[i].re *= inv_m;
            out[i].im *= inv_m;
        }
    }
}

/****************************************************************************
 * Plan lifecycle (Radix-2 and Bluestein Chirp-Z)
 ****************************************************************************/
dg_fft_plan EXPORT *dg_fft_plan_create(size_t n)
{
    dg_fft_plan *plan;
    size_t m;
    size_t i;
    size_t half_m;

    if (n == 0) {
        return NULL;
    }

    plan = (dg_fft_plan *)DG_FFT_MALLOC(sizeof(dg_fft_plan));
    if (plan == NULL) {
        return NULL;
    }
    memset(plan, 0, sizeof(dg_fft_plan));

    plan->n = n;
    if (dg_fft_is_pow2(n)) {
        plan->is_bluestein = 0;
        m = n;
    } else {
        if (n > ((size_t)-1) / 2) {
            dg_fft_plan_destroy(plan);
            return NULL;
        }
        m = dg_fft_next_pow2(2 * n - 1);
        if (m == 0) {
            dg_fft_plan_destroy(plan);
            return NULL;
        }
        plan->is_bluestein = 1;
    }
    plan->m = m;

    if (m > 1) {
        plan->bitrev = (size_t *)dg_fft_alloc_array(m, sizeof(size_t));
        half_m = m >> 1;
        plan->twiddles = (dg_complex *)dg_fft_alloc_array(half_m, sizeof(dg_complex));
        if (plan->bitrev == NULL || plan->twiddles == NULL) {
            dg_fft_plan_destroy(plan);
            return NULL;
        }
        dg_build_bitrev(plan->bitrev, m);
        for (i = 0; i < half_m; i++) {
            double ang = (-2.0 * DG_FFT_PI * (double)i) / (double)m;
            plan->twiddles[i].re = cos(ang);
            plan->twiddles[i].im = sin(ang);
        }
    }

    /* Precompute Bluestein chirp & circular convolution kernel FFT */
    if (plan->is_bluestein) {
        size_t two_n;
        size_t sq;

        plan->chirp           = (dg_complex *)dg_fft_alloc_array(n, sizeof(dg_complex));
        plan->bluestein_b_fft = (dg_complex *)dg_fft_alloc_array(m, sizeof(dg_complex));
        plan->work            = (dg_complex *)dg_fft_alloc_array(m, sizeof(dg_complex));
        if (plan->chirp == NULL || plan->bluestein_b_fft == NULL || plan->work == NULL) {
            dg_fft_plan_destroy(plan);
            return NULL;
        }

        /* Overflow-free exact recurrence for sq = (i * i) mod (2 * n) */
        two_n = 2 * n;
        sq = 0;
        for (i = 0; i < n; i++) {
            double ang = (-DG_FFT_PI * (double)sq) / (double)n;
            plan->chirp[i].re = cos(ang);
            plan->chirp[i].im = sin(ang);
            sq += (2 * i + 1);
            if (sq >= two_n) {
                sq %= two_n;
            }
        }

        for (i = 0; i < m; i++) {
            plan->bluestein_b_fft[i].re = 0.0;
            plan->bluestein_b_fft[i].im = 0.0;
        }
        plan->bluestein_b_fft[0].re = 1.0;
        plan->bluestein_b_fft[0].im = 0.0;
        for (i = 1; i < n; i++) {
            double cr =  plan->chirp[i].re;
            double ci = -plan->chirp[i].im;
            plan->bluestein_b_fft[i].re     = cr;
            plan->bluestein_b_fft[i].im     = ci;
            plan->bluestein_b_fft[m - i].re = cr;
            plan->bluestein_b_fft[m - i].im = ci;
        }

        dg_radix2_exec(plan, plan->bluestein_b_fft, plan->bluestein_b_fft, DG_FFT_FORWARD);
    }

    return plan;
}

void EXPORT dg_fft_plan_destroy(dg_fft_plan *plan)
{
    if (plan == NULL) {
        return;
    }
    DG_FFT_FREE(plan->bitrev);
    DG_FFT_FREE(plan->twiddles);
    DG_FFT_FREE(plan->chirp);
    DG_FFT_FREE(plan->bluestein_b_fft);
    DG_FFT_FREE(plan->work);
    DG_FFT_FREE(plan);
}

size_t EXPORT dg_fft_plan_size(const dg_fft_plan *plan)
{
    return (plan != NULL) ? plan->n : 0;
}

int EXPORT dg_fft_exec(dg_fft_plan *plan, const dg_complex *in,
                       dg_complex *out, int dir)
{
    size_t n;
    size_t m;
    size_t i;

    if (plan == NULL || in == NULL || out == NULL ||
        (dir != DG_FFT_FORWARD && dir != DG_FFT_INVERSE)) {
        return DG_FFT_ERR_INVALID;
    }

    n = plan->n;
    if (n == 1) {
        out[0] = in[0];
        return DG_FFT_OK;
    }

    if (!plan->is_bluestein) {
        dg_radix2_exec(plan, in, out, dir);
        return DG_FFT_OK;
    }

    /* Bluestein Chirp-Z execution (zero heap allocations) */
    m = plan->m;
    if (dir == DG_FFT_FORWARD) {
        for (i = 0; i < n; i++) {
            double xr = in[i].re;
            double xi = in[i].im;
            double wr = plan->chirp[i].re;
            double wi = plan->chirp[i].im;
            plan->work[i].re = xr * wr - xi * wi;
            plan->work[i].im = xr * wi + xi * wr;
        }
    } else {
        /* Conjugate input for IFFT(X) = (1/N) * conj(FFT(conj(X))) */
        for (i = 0; i < n; i++) {
            double xr =  in[i].re;
            double xi = -in[i].im;
            double wr = plan->chirp[i].re;
            double wi = plan->chirp[i].im;
            plan->work[i].re = xr * wr - xi * wi;
            plan->work[i].im = xr * wi + xi * wr;
        }
    }

    for (i = n; i < m; i++) {
        plan->work[i].re = 0.0;
        plan->work[i].im = 0.0;
    }

    dg_radix2_exec(plan, plan->work, plan->work, DG_FFT_FORWARD);

    for (i = 0; i < m; i++) {
        double ar = plan->work[i].re;
        double ai = plan->work[i].im;
        double br = plan->bluestein_b_fft[i].re;
        double bi = plan->bluestein_b_fft[i].im;
        plan->work[i].re = ar * br - ai * bi;
        plan->work[i].im = ar * bi + ai * br;
    }

    dg_radix2_exec(plan, plan->work, plan->work, DG_FFT_INVERSE);

    if (dir == DG_FFT_FORWARD) {
        for (i = 0; i < n; i++) {
            double cr = plan->work[i].re;
            double ci = plan->work[i].im;
            double wr = plan->chirp[i].re;
            double wi = plan->chirp[i].im;
            out[i].re = cr * wr - ci * wi;
            out[i].im = cr * wi + ci * wr;
        }
    } else {
        double inv_n = 1.0 / (double)n;
        for (i = 0; i < n; i++) {
            double cr = plan->work[i].re;
            double ci = plan->work[i].im;
            double wr = plan->chirp[i].re;
            double wi = plan->chirp[i].im;
            out[i].re =  (cr * wr - ci * wi) * inv_n;
            out[i].im = -(cr * wi + ci * wr) * inv_n;
        }
    }

    return DG_FFT_OK;
}

/****************************************************************************
 * One-shot complex & real FFT / IFFT convenience routines
 ****************************************************************************/
static int dg_fft_oneshot(dg_complex *data, size_t n, int dir)
{
    dg_fft_plan *plan;
    int rc;

    if (data == NULL || n == 0) {
        return DG_FFT_ERR_INVALID;
    }
    if (n == 1) {
        return DG_FFT_OK;
    }

    plan = dg_fft_plan_create(n);
    if (plan == NULL) {
        return DG_FFT_ERR_NOMEM;
    }

    rc = dg_fft_exec(plan, data, data, dir);
    dg_fft_plan_destroy(plan);
    return rc;
}

int EXPORT dg_fft(dg_complex *data, size_t n)
{
    return dg_fft_oneshot(data, n, DG_FFT_FORWARD);
}

int EXPORT dg_ifft(dg_complex *data, size_t n)
{
    return dg_fft_oneshot(data, n, DG_FFT_INVERSE);
}

int EXPORT dg_fft_real(const double *in, dg_complex *out, size_t n)
{
    size_t i;

    if (in == NULL || out == NULL || n == 0) {
        return DG_FFT_ERR_INVALID;
    }
    for (i = 0; i < n; i++) {
        out[i].re = in[i];
        out[i].im = 0.0;
    }
    return dg_fft(out, n);
}

int EXPORT dg_ifft_real(const dg_complex *in, double *out, size_t n)
{
    dg_complex *tmp;
    dg_fft_plan *plan;
    size_t i;
    int rc;

    if (in == NULL || out == NULL || n == 0) {
        return DG_FFT_ERR_INVALID;
    }
    if (n == 1) {
        out[0] = in[0].re;
        return DG_FFT_OK;
    }

    plan = dg_fft_plan_create(n);
    if (plan == NULL) {
        return DG_FFT_ERR_NOMEM;
    }
    tmp = (dg_complex *)dg_fft_alloc_array(n, sizeof(dg_complex));
    if (tmp == NULL) {
        dg_fft_plan_destroy(plan);
        return DG_FFT_ERR_NOMEM;
    }

    rc = dg_fft_exec(plan, in, tmp, DG_FFT_INVERSE);
    if (rc == DG_FFT_OK) {
        for (i = 0; i < n; i++) {
            out[i] = tmp[i].re;
        }
    }

    DG_FFT_FREE(tmp);
    dg_fft_plan_destroy(plan);
    return rc;
}

/****************************************************************************
 * Spectral analysis, windowing, & fast linear convolution
 ****************************************************************************/
int EXPORT dg_fft_magnitude(const dg_complex *spec, double *out_mag, size_t n)
{
    size_t i;

    if (spec == NULL || out_mag == NULL || n == 0) {
        return DG_FFT_ERR_INVALID;
    }

    for (i = 0; i < n; i++) {
        double a = (spec[i].re < 0.0) ? -spec[i].re : spec[i].re;
        double b = (spec[i].im < 0.0) ? -spec[i].im : spec[i].im;
        if (a == 0.0 && b == 0.0) {
            out_mag[i] = 0.0;
        } else if (a >= b) {
            double r = b / a;
            out_mag[i] = a * sqrt(1.0 + r * r);
        } else {
            double r = a / b;
            out_mag[i] = b * sqrt(1.0 + r * r);
        }
    }
    return DG_FFT_OK;
}

int EXPORT dg_fft_power(const dg_complex *spec, double *out_pow, size_t n)
{
    size_t i;

    if (spec == NULL || out_pow == NULL || n == 0) {
        return DG_FFT_ERR_INVALID;
    }
    for (i = 0; i < n; i++) {
        out_pow[i] = spec[i].re * spec[i].re + spec[i].im * spec[i].im;
    }
    return DG_FFT_OK;
}

int EXPORT dg_fft_apply_window(double *samples, size_t n, int window_type)
{
    size_t i;
    double denom;

    if (samples == NULL || n == 0) {
        return DG_FFT_ERR_INVALID;
    }
    if (window_type == DG_FFT_WIN_RECT) {
        return DG_FFT_OK;
    }
    if (window_type != DG_FFT_WIN_HANN &&
        window_type != DG_FFT_WIN_HAMMING &&
        window_type != DG_FFT_WIN_BLACKMAN) {
        return DG_FFT_ERR_INVALID;
    }
    if (n == 1) {
        return DG_FFT_OK;
    }

    denom = (double)(n - 1);
    if (window_type == DG_FFT_WIN_HANN) {
        for (i = 0; i < n; i++) {
            double w = 0.5 * (1.0 - cos((2.0 * DG_FFT_PI * (double)i) / denom));
            samples[i] *= w;
        }
    } else if (window_type == DG_FFT_WIN_HAMMING) {
        for (i = 0; i < n; i++) {
            double w = 0.54 - 0.46 * cos((2.0 * DG_FFT_PI * (double)i) / denom);
            samples[i] *= w;
        }
    } else {
        for (i = 0; i < n; i++) {
            double phase = (2.0 * DG_FFT_PI * (double)i) / denom;
            double w = 0.42 - 0.5 * cos(phase) + 0.08 * cos(2.0 * phase);
            samples[i] *= w;
        }
    }

    return DG_FFT_OK;
}

int EXPORT dg_fft_convolve(const double *a, size_t na,
                           const double *b, size_t nb,
                           double *out, size_t out_len)
{
    size_t full_len;
    size_t m;
    size_t i;
    size_t copy_len;
    dg_fft_plan *plan;
    dg_complex *fa;
    dg_complex *fb;

    if (a == NULL || b == NULL || out == NULL ||
        na == 0 || nb == 0 || out_len == 0) {
        return DG_FFT_ERR_INVALID;
    }
    if (na > ((size_t)-1) - nb) {
        return DG_FFT_ERR_NOMEM;
    }
    full_len = na + nb - 1;
    m = dg_fft_next_pow2(full_len);
    if (m == 0) {
        return DG_FFT_ERR_NOMEM;
    }

    plan = dg_fft_plan_create(m);
    fa   = (dg_complex *)dg_fft_alloc_array(m, sizeof(dg_complex));
    fb   = (dg_complex *)dg_fft_alloc_array(m, sizeof(dg_complex));
    if (plan == NULL || fa == NULL || fb == NULL) {
        DG_FFT_FREE(fa);
        DG_FFT_FREE(fb);
        dg_fft_plan_destroy(plan);
        return DG_FFT_ERR_NOMEM;
    }

    for (i = 0; i < na; i++) {
        fa[i].re = a[i];
        fa[i].im = 0.0;
    }
    for (i = na; i < m; i++) {
        fa[i].re = 0.0;
        fa[i].im = 0.0;
    }
    for (i = 0; i < nb; i++) {
        fb[i].re = b[i];
        fb[i].im = 0.0;
    }
    for (i = nb; i < m; i++) {
        fb[i].re = 0.0;
        fb[i].im = 0.0;
    }

    (void)dg_fft_exec(plan, fa, fa, DG_FFT_FORWARD);
    (void)dg_fft_exec(plan, fb, fb, DG_FFT_FORWARD);

    for (i = 0; i < m; i++) {
        double ar = fa[i].re, ai = fa[i].im;
        double br = fb[i].re, bi = fb[i].im;
        fa[i].re = ar * br - ai * bi;
        fa[i].im = ar * bi + ai * br;
    }

    (void)dg_fft_exec(plan, fa, fa, DG_FFT_INVERSE);

    copy_len = (out_len < full_len) ? out_len : full_len;
    for (i = 0; i < copy_len; i++) {
        out[i] = fa[i].re;
    }
    for (i = copy_len; i < out_len; i++) {
        out[i] = 0.0;
    }

    DG_FFT_FREE(fa);
    DG_FFT_FREE(fb);
    dg_fft_plan_destroy(plan);
    return DG_FFT_OK;
}
