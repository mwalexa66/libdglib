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
 * @file sample_dgfft.c
 * @brief Beginner walkthrough and benchmark for the @c dgfft O(N log N) FFT module.
 *
 * Demonstrates:
 *  1. Multi-tone signal spectrum analysis using dg_fft_real(), dg_fft_magnitude(),
 *     dg_fft_power(), Parseval's energy conservation theorem, and exact
 *     dg_ifft_real() reconstruction.
 *  2. Spectral leakage suppression comparing Rectangular, Hann, Hamming, and
 *     Blackman windows via dg_fft_apply_window() on a non-integer-bin tone.
 *  3. Arbitrary prime-length Bluestein Chirp-Z FFT (N = 1009) using reusable
 *     zero-allocation plans (dg_fft_plan_create / dg_fft_exec / dg_fft_plan_size)
 *     and one-shot dg_fft() / dg_ifft().
 *  4. Fast O((N+M) log(N+M)) linear convolution via dg_fft_convolve() verified
 *     against a direct O(N*M) reference FIR filter.
 *  5. Throughput benchmarks for Radix-2 plans (4096 & 65536), prime Bluestein
 *     plans (1009), and fast FFT convolution vs naive O(N*M).
 */

#include "libdglib.h"
#include "dgfft.h"
#include "dgdatetime.h"
#include "samples.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DGFFT_PI 3.14159265358979323846

/* =========================================================================
 * Part 1: Multi-Tone Real Spectrum, Parseval's Theorem & IFFT Round-Trip
 * ========================================================================= */
static int dgfft_part1_spectrum(void)
{
    enum { N = 1024 };
    double signal[N];
    double recon[N];
    dg_complex spec[N];
    double mag[N];
    double pwr[N];
    size_t i;
    double time_energy;
    double freq_energy;
    double max_err;
    double amp_dc;
    double amp_50;
    double amp_120;
    double amp_300;
    int ok;

    printf("=== Part 1: Multi-Tone Spectrum Analysis, Parseval & IFFT ===\n");
    ok = 1;

    /* fs = 1024 Hz -> bin k corresponds directly to k Hz */
    time_energy = 0.0;
    for (i = 0; i < (size_t)N; i++) {
        double t;
        t = (double)i / (double)N;
        signal[i] = 0.25
                  + 2.0 * cos(2.0 * DGFFT_PI * 50.0 * t)
                  + 1.0 * sin(2.0 * DGFFT_PI * 120.0 * t)
                  + 0.5 * cos(2.0 * DGFFT_PI * 300.0 * t);
        time_energy += signal[i] * signal[i];
    }

    if (dg_fft_real(signal, spec, (size_t)N) != DG_FFT_OK ||
        dg_fft_magnitude(spec, mag, (size_t)N) != DG_FFT_OK ||
        dg_fft_power(spec, pwr, (size_t)N) != DG_FFT_OK) {
        printf("ERROR: dg_fft_real / magnitude / power failed\n");
        return -1;
    }

    freq_energy = 0.0;
    for (i = 0; i < (size_t)N; i++) {
        freq_energy += pwr[i];
    }
    freq_energy /= (double)N;

    amp_dc  = mag[0] / (double)N;
    amp_50  = (2.0 * mag[50]) / (double)N;
    amp_120 = (2.0 * mag[120]) / (double)N;
    amp_300 = (2.0 * mag[300]) / (double)N;

    printf("Signal: N=%d, fs=%d Hz (DC=0.25, 50Hz=2.0, 120Hz=1.0, 300Hz=0.5)\n", N, N);
    printf("  Recovered peaks : DC=%.4f | 50Hz=%.4f | 120Hz=%.4f | 300Hz=%.4f\n",
           amp_dc, amp_50, amp_120, amp_300);
    printf("  Parseval energy : time=%.6f vs freq/N=%.6f (diff=%.2e)\n",
           time_energy, freq_energy, fabs(time_energy - freq_energy));

    if (fabs(amp_dc - 0.25) > 1e-10 ||
        fabs(amp_50 - 2.0) > 1e-10 ||
        fabs(amp_120 - 1.0) > 1e-10 ||
        fabs(amp_300 - 0.5) > 1e-10 ||
        fabs(time_energy - freq_energy) > 1e-8) {
        ok = 0;
    }

    if (dg_ifft_real(spec, recon, (size_t)N) != DG_FFT_OK) {
        ok = 0;
    }
    max_err = 0.0;
    for (i = 0; i < (size_t)N; i++) {
        double err;
        err = fabs(recon[i] - signal[i]);
        if (err > max_err) {
            max_err = err;
        }
    }
    printf("  dg_ifft_real()  : max reconstruction error = %.3e\n", max_err);
    if (max_err > 1e-12) {
        ok = 0;
    }

    printf("Spectrum verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Window Functions & Spectral Leakage Suppression
 * ========================================================================= */
static int dgfft_part2_windows(void)
{
    typedef struct win_spec {
        const char *name;
        int         type;
    } win_spec;

    static const win_spec wins[4] = {
        { "Rectangular", DG_FFT_WIN_RECT     },
        { "Hann",        DG_FFT_WIN_HANN     },
        { "Hamming",     DG_FFT_WIN_HAMMING  },
        { "Blackman",    DG_FFT_WIN_BLACKMAN }
    };
    enum { N = 1024 };
    double buf[N];
    dg_complex spec[N];
    double mag[N];
    size_t w;
    size_t i;
    double db_rect;
    double db_blackman;
    int ok;

    printf("\n=== Part 2: Window Functions (Non-Bin-Aligned 100.5 Hz Tone) ===\n");
    ok = 1;
    db_rect = 0.0;
    db_blackman = 0.0;

    for (w = 0; w < 4; w++) {
        double peak;
        double sidelobe;
        double ratio_db;

        for (i = 0; i < (size_t)N; i++) {
            buf[i] = sin(2.0 * DGFFT_PI * 100.5 * ((double)i / (double)N));
        }

        if (dg_fft_apply_window(buf, (size_t)N, wins[w].type) != DG_FFT_OK ||
            dg_fft_real(buf, spec, (size_t)N) != DG_FFT_OK ||
            dg_fft_magnitude(spec, mag, (size_t)N) != DG_FFT_OK) {
            ok = 0;
            break;
        }

        peak = (mag[100] > mag[101]) ? mag[100] : mag[101];
        /* Measure spectral leakage 20 bins away from the main lobe */
        sidelobe = mag[120];
        ratio_db = (peak > 0.0 && sidelobe > 0.0)
                   ? (20.0 * log10(sidelobe / peak))
                   : -200.0;

        printf("  %-11s: peak_mag=%7.2f | bin[120] leakage=%9.5f (%6.1f dB)\n",
               wins[w].name, peak, sidelobe, ratio_db);

        if (w == 0) {
            db_rect = ratio_db;
        } else if (w == 3) {
            db_blackman = ratio_db;
        }
    }

    /* Blackman should crush sidelobe leakage by > 40 dB compared to Rectangular */
    if (db_blackman >= db_rect - 40.0) {
        ok = 0;
    }

    printf("Windowing verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Prime-Length Bluestein Chirp-Z FFT (N = 1009) & Reusable Plans
 * ========================================================================= */
static int dgfft_part3_prime_bluestein(void)
{
    enum { N_PRIME = 1009 };
    dg_fft_plan *plan;
    dg_complex src[N_PRIME];
    dg_complex freq[N_PRIME];
    dg_complex back[N_PRIME];
    dg_complex oneshot[N_PRIME];
    size_t i;
    double err_plan;
    double err_oneshot;
    int ok;

    printf("\n=== Part 3: Arbitrary Prime-Length Bluestein FFT (N = %d) ===\n", N_PRIME);
    ok = 1;

    printf("Size helpers: is_pow2(1024)=%d, is_pow2(%d)=%d, next_pow2(%d)=%lu\n",
           dg_fft_is_pow2(1024), N_PRIME, dg_fft_is_pow2(N_PRIME),
           N_PRIME, (unsigned long)dg_fft_next_pow2(N_PRIME));
    if (dg_fft_is_pow2(1024) != 1 || dg_fft_is_pow2(N_PRIME) != 0 ||
        dg_fft_next_pow2(N_PRIME) != 1024) {
        ok = 0;
    }

    for (i = 0; i < (size_t)N_PRIME; i++) {
        src[i].re = cos(0.03 * (double)i) + 0.4 * sin(0.11 * (double)i);
        src[i].im = -0.7 * sin(0.05 * (double)i) + 0.2 * cos(0.17 * (double)i);
        oneshot[i] = src[i];
    }

    plan = dg_fft_plan_create((size_t)N_PRIME);
    if (plan == NULL || dg_fft_plan_size(plan) != (size_t)N_PRIME) {
        dg_fft_plan_destroy(plan);
        return -1;
    }

    if (dg_fft_exec(plan, src, freq, DG_FFT_FORWARD) != DG_FFT_OK ||
        dg_fft_exec(plan, freq, back, DG_FFT_INVERSE) != DG_FFT_OK) {
        ok = 0;
    }
    dg_fft_plan_destroy(plan);

    /* Also verify one-shot in-place dg_fft() / dg_ifft() */
    if (dg_fft(oneshot, (size_t)N_PRIME) != DG_FFT_OK ||
        dg_ifft(oneshot, (size_t)N_PRIME) != DG_FFT_OK) {
        ok = 0;
    }

    err_plan = 0.0;
    err_oneshot = 0.0;
    for (i = 0; i < (size_t)N_PRIME; i++) {
        double dr;
        double di;
        double e;
        dr = back[i].re - src[i].re;
        di = back[i].im - src[i].im;
        e = sqrt(dr * dr + di * di);
        if (e > err_plan) {
            err_plan = e;
        }
        dr = oneshot[i].re - src[i].re;
        di = oneshot[i].im - src[i].im;
        e = sqrt(dr * dr + di * di);
        if (e > err_oneshot) {
            err_oneshot = e;
        }
    }

    printf("Reusable Bluestein plan (N=%d) : max round-trip err = %.3e\n", N_PRIME, err_plan);
    printf("One-shot dg_fft/dg_ifft (N=%d) : max round-trip err = %.3e\n", N_PRIME, err_oneshot);
    if (err_plan > 1e-11 || err_oneshot > 1e-11) {
        ok = 0;
    }

    printf("Bluestein verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 4: Fast O((N+M) log(N+M)) Linear Convolution vs Naive Reference
 * ========================================================================= */
static void naive_convolve(const double *a, size_t na,
                           const double *b, size_t nb,
                           double *out)
{
    size_t i;
    size_t j;
    size_t nout;

    nout = na + nb - 1;
    for (i = 0; i < nout; i++) {
        out[i] = 0.0;
    }
    for (i = 0; i < na; i++) {
        double ai;
        ai = a[i];
        for (j = 0; j < nb; j++) {
            out[i + j] += ai * b[j];
        }
    }
}

static int dgfft_part4_convolve(void)
{
    enum { NA = 512, NB = 65, NOUT = NA + NB - 1 };
    double a[NA];
    double b[NB];
    double fast_out[NOUT];
    double ref_out[NOUT];
    size_t i;
    double max_err;
    int ok;

    printf("\n=== Part 4: Fast FFT Linear Convolution vs Naive O(N*M) ===\n");
    ok = 1;

    for (i = 0; i < (size_t)NA; i++) {
        a[i] = sin(0.05 * (double)i) + 0.5 * cos(0.41 * (double)i);
    }
    /* Symmetric sinc-like 65-tap FIR low-pass kernel */
    for (i = 0; i < (size_t)NB; i++) {
        double x;
        x = (double)i - 32.0;
        b[i] = (fabs(x) < 1e-9) ? 0.2 : (sin(0.2 * DGFFT_PI * x) / (DGFFT_PI * x));
    }

    if (dg_fft_convolve(a, (size_t)NA, b, (size_t)NB, fast_out, (size_t)NOUT) != DG_FFT_OK) {
        printf("ERROR: dg_fft_convolve failed\n");
        return -1;
    }
    naive_convolve(a, (size_t)NA, b, (size_t)NB, ref_out);

    max_err = 0.0;
    for (i = 0; i < (size_t)NOUT; i++) {
        double err;
        err = fabs(fast_out[i] - ref_out[i]);
        if (err > max_err) {
            max_err = err;
        }
    }

    printf("Convolved %d-sample signal * %d-tap FIR -> %d outputs: max err vs naive = %.3e\n",
           NA, NB, NOUT, max_err);
    if (max_err > 1e-11) {
        ok = 0;
    }

    printf("Convolution verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 5: Throughput Benchmark (Radix-2, Bluestein Prime, Fast Convolution)
 * ========================================================================= */
static int dgfft_part5_benchmark(void)
{
    enum { N_4K = 4096, N_64K = 65536, N_PRIME = 1009, CONV_A = 4096, CONV_B = 256 };
    dg_complex *buf_in;
    dg_complex *buf_out;
    dg_fft_plan *plan_4k;
    dg_fft_plan *plan_64k;
    dg_fft_plan *plan_prime;
    double *ca;
    double *cb;
    double *cout_fast;
    double *cout_ref;
    size_t i;
    unsigned long iter;
    dg_dt_u64 t0;
    double ms_4k;
    double ms_64k;
    double ms_prime;
    double ms_conv_fast;
    double ms_conv_naive;
    double sink;

    printf("\n=== Part 5: Throughput Benchmark ===\n");

    buf_in    = (dg_complex *)malloc((size_t)N_64K * sizeof(dg_complex));
    buf_out   = (dg_complex *)malloc((size_t)N_64K * sizeof(dg_complex));
    ca        = (double *)malloc((size_t)CONV_A * sizeof(double));
    cb        = (double *)malloc((size_t)CONV_B * sizeof(double));
    cout_fast = (double *)malloc((size_t)(CONV_A + CONV_B - 1) * sizeof(double));
    cout_ref  = (double *)malloc((size_t)(CONV_A + CONV_B - 1) * sizeof(double));

    if (buf_in == NULL || buf_out == NULL || ca == NULL ||
        cb == NULL || cout_fast == NULL || cout_ref == NULL) {
        free(buf_in); free(buf_out); free(ca); free(cb); free(cout_fast); free(cout_ref);
        return -1;
    }

    for (i = 0; i < (size_t)N_64K; i++) {
        buf_in[i].re = cos(0.01 * (double)(i & 1023U));
        buf_in[i].im = sin(0.02 * (double)(i & 1023U));
    }
    for (i = 0; i < (size_t)CONV_A; i++) {
        ca[i] = sin(0.01 * (double)i);
    }
    for (i = 0; i < (size_t)CONV_B; i++) {
        cb[i] = 1.0 / (double)CONV_B;
    }

    plan_4k    = dg_fft_plan_create((size_t)N_4K);
    plan_64k   = dg_fft_plan_create((size_t)N_64K);
    plan_prime = dg_fft_plan_create((size_t)N_PRIME);

    sink = 0.0;

    /* 1. Radix-2 N=4096 x 1000 */
    t0 = dg_dt_tick_us64();
    for (iter = 0; iter < 1000UL; iter++) {
        dg_fft_exec(plan_4k, buf_in, buf_out, DG_FFT_FORWARD);
        sink += buf_out[iter & 63UL].re;
    }
    ms_4k = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 2. Radix-2 N=65536 x 100 */
    t0 = dg_dt_tick_us64();
    for (iter = 0; iter < 100UL; iter++) {
        dg_fft_exec(plan_64k, buf_in, buf_out, DG_FFT_FORWARD);
        sink += buf_out[iter & 63UL].re;
    }
    ms_64k = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 3. Prime Bluestein N=1009 x 1000 */
    t0 = dg_dt_tick_us64();
    for (iter = 0; iter < 1000UL; iter++) {
        dg_fft_exec(plan_prime, buf_in, buf_out, DG_FFT_FORWARD);
        sink += buf_out[iter & 63UL].re;
    }
    ms_prime = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 4. Fast FFT convolution vs naive O(N*M) (4096 * 256 x 20 runs) */
    t0 = dg_dt_tick_us64();
    for (iter = 0; iter < 20UL; iter++) {
        dg_fft_convolve(ca, (size_t)CONV_A, cb, (size_t)CONV_B,
                        cout_fast, (size_t)(CONV_A + CONV_B - 1));
        sink += cout_fast[iter];
    }
    ms_conv_fast = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    for (iter = 0; iter < 20UL; iter++) {
        naive_convolve(ca, (size_t)CONV_A, cb, (size_t)CONV_B, cout_ref);
        sink += cout_ref[iter];
    }
    ms_conv_naive = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  1. Radix-2   N=4096  (1000x) : %7.3f ms | %8.0f FFT/s | %6.1f Msamp/s\n",
           ms_4k,
           (ms_4k > 0.0) ? (1000.0 * 1000.0 / ms_4k) : 0.0,
           (ms_4k > 0.0) ? ((1000.0 * (double)N_4K) / (ms_4k * 1000.0)) : 0.0);
    printf("  2. Radix-2   N=65536 ( 100x) : %7.3f ms | %8.0f FFT/s | %6.1f Msamp/s\n",
           ms_64k,
           (ms_64k > 0.0) ? (100.0 * 1000.0 / ms_64k) : 0.0,
           (ms_64k > 0.0) ? ((100.0 * (double)N_64K) / (ms_64k * 1000.0)) : 0.0);
    printf("  3. Bluestein N=1009  (1000x) : %7.3f ms | %8.0f FFT/s | %6.1f Msamp/s\n",
           ms_prime,
           (ms_prime > 0.0) ? (1000.0 * 1000.0 / ms_prime) : 0.0,
           (ms_prime > 0.0) ? ((1000.0 * (double)N_PRIME) / (ms_prime * 1000.0)) : 0.0);
    printf("  4. Convolve 4096*256 (  20x) : FFT=%6.3f ms vs Naive=%6.3f ms (%.1fx speedup, sink=%.1f)\n",
           ms_conv_fast, ms_conv_naive,
           (ms_conv_fast > 0.0) ? (ms_conv_naive / ms_conv_fast) : 0.0,
           fmod(fabs(sink), 1000.0));

    dg_fft_plan_destroy(plan_4k);
    dg_fft_plan_destroy(plan_64k);
    dg_fft_plan_destroy(plan_prime);
    free(buf_in); free(buf_out); free(ca); free(cb); free(cout_fast); free(cout_ref);

    return 0;
}

static int dgfft_part0_complex(void)
{
    dg_complex a = dg_complex_make(3.0, 4.0);
    dg_complex b = dg_complex_make(1.0, -2.0);
    dg_complex sum, diff, prod, quot, rt, sq, ex, big_a, big_b, big_q;
    dg_complex zero = dg_complex_make(0.0, 0.0);

    printf("=== Part 0: Complex Arithmetic (dg_complex) ===\n");
    sum  = dg_complex_add(a, b);
    diff = dg_complex_sub(a, b);
    prod = dg_complex_mul(a, b);
    quot = dg_complex_div(a, b);
    rt   = dg_complex_mul(quot, b);
    sq   = dg_complex_sqrt(dg_complex_make(-1.0, 0.0));
    ex   = dg_complex_exp(dg_complex_make(0.0, 3.14159265358979323846));

    /* Smith's overflow-safe division check at 1e200 scale */
    big_a = dg_complex_make(3.0e200, 4.0e200);
    big_b = dg_complex_make(1.0e200, -2.0e200);
    big_q = dg_complex_div(big_a, big_b);

    if (!dg_complex_eq(sum,  dg_complex_make(4.0, 2.0), 1e-12) ||
        !dg_complex_eq(diff, dg_complex_make(2.0, 6.0), 1e-12) ||
        !dg_complex_eq(prod, dg_complex_make(11.0, -2.0), 1e-12) ||
        !dg_complex_eq(quot, dg_complex_make(-1.0, 2.0), 1e-12) ||
        !dg_complex_eq(rt, a, 1e-12) ||
        !dg_complex_eq(big_q, dg_complex_make(-1.0, 2.0), 1e-12) ||
        fabs(dg_complex_abs(a) - 5.0) > 1e-12 ||
        fabs(dg_complex_norm(a) - 25.0) > 1e-12 ||
        !dg_complex_eq(dg_complex_conj(a), dg_complex_make(3.0, -4.0), 1e-12) ||
        !dg_complex_eq(dg_complex_neg(a), dg_complex_make(-3.0, -4.0), 1e-12) ||
        !dg_complex_eq(dg_complex_scale(a, 2.0), dg_complex_make(6.0, 8.0), 1e-12) ||
        !dg_complex_eq(sq, dg_complex_make(0.0, 1.0), 1e-12) ||
        !dg_complex_eq(ex, dg_complex_make(-1.0, 0.0), 1e-12) ||
        dg_complex_div_safe(a, zero, &rt) != DG_FFT_ERR_INVALID) {
        fprintf(stderr, "[FAIL] dg_complex arithmetic verification failed\n");
        return -1;
    }

    printf("  a=(%.1f%+.1fi), b=(%.1f%+.1fi): a+b=(%.1f%+.1fi), a-b=(%.1f%+.1fi), a*b=(%.1f%+.1fi), a/b=(%.1f%+.1fi) | PASS\n\n",
           a.re, a.im, b.re, b.im,
           sum.re, sum.im, diff.re, diff.im, prod.re, prod.im, quot.re, quot.im);
    return 0;
}

int dgfft_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (dgfft_part0_complex() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgfft_part1_spectrum() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgfft_part2_windows() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgfft_part3_prime_bluestein() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgfft_part4_convolve() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgfft_part5_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] dgfft_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dgfft_test(argc, argv);
}
#endif
