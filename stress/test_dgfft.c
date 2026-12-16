/*
 * Strict ANSI C89 mathematical accuracy (vs naive DFT, Parseval, round-trip,
 * Bluestein primes), Valgrind leak, and performance benchmark suite for dgfft.
 */
#include "libdglib.h"
#include "dgfft.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TEST_PI 3.14159265358979323846264338327950288

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_pass++; \
    } else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

/* Reference O(N^2) DFT for ground-truth numerical verification */
static void naive_dft(const dg_complex *in, dg_complex *out, size_t n, int dir)
{
    size_t k, j;
    double sign = (dir == DG_FFT_FORWARD) ? -1.0 : 1.0;
    double scale = (dir == DG_FFT_INVERSE) ? (1.0 / (double)n) : 1.0;

    for (k = 0; k < n; k++) {
        double sr = 0.0, si = 0.0;
        for (j = 0; j < n; j++) {
            double ang = sign * 2.0 * TEST_PI * (double)k * (double)j / (double)n;
            double c = cos(ang), s = sin(ang);
            sr += in[j].re * c - in[j].im * s;
            si += in[j].re * s + in[j].im * c;
        }
        out[k].re = sr * scale;
        out[k].im = si * scale;
    }
}

static double max_complex_diff(const dg_complex *a, const dg_complex *b, size_t n)
{
    size_t i;
    double mx = 0.0;
    for (i = 0; i < n; i++) {
        double dr = fabs(a[i].re - b[i].re);
        double di = fabs(a[i].im - b[i].im);
        if (dr > mx) mx = dr;
        if (di > mx) mx = di;
    }
    return mx;
}

static void fill_signal(dg_complex *buf, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        buf[i].re = sin((double)(i * 3 + 1) * 0.17) + 0.5 * cos((double)(i * 5) * 0.31);
        buf[i].im = cos((double)(i * 2 + 3) * 0.23) - 0.3 * sin((double)(i * 7) * 0.11);
    }
}

static void test_helpers_and_guards(void)
{
    dg_complex c = { 1.0, 2.0 };
    double d = 0.0;

    CHECK(dg_fft_is_pow2(0) == 0 && dg_fft_is_pow2(1) == 1 &&
          dg_fft_is_pow2(2) == 1 && dg_fft_is_pow2(3) == 0 &&
          dg_fft_is_pow2(1024) == 1 && dg_fft_is_pow2(1023) == 0,
          "dg_fft_is_pow2");
    CHECK(dg_fft_next_pow2(0) == 1 && dg_fft_next_pow2(1) == 1 &&
          dg_fft_next_pow2(5) == 8 && dg_fft_next_pow2(16) == 16 &&
          dg_fft_next_pow2(17) == 32, "dg_fft_next_pow2");

    CHECK(dg_fft_plan_create(0) == NULL, "plan_create(0) returns NULL");
    CHECK(dg_fft_plan_size(NULL) == 0, "plan_size(NULL) == 0");
    CHECK(dg_fft(NULL, 8) == DG_FFT_ERR_INVALID, "dg_fft NULL rejected");
    CHECK(dg_fft(&c, 0) == DG_FFT_ERR_INVALID, "dg_fft n=0 rejected");
    CHECK(dg_fft_exec(NULL, &c, &c, DG_FFT_FORWARD) == DG_FFT_ERR_INVALID, "exec NULL plan");
    CHECK(dg_fft_apply_window(&d, 1, 99) == DG_FFT_ERR_INVALID, "invalid window type");
    dg_fft_plan_destroy(NULL);
}

static void test_against_naive_dft(void)
{
    /* Mix of powers of 2, composites, and prime lengths (Cooley-Tukey + Bluestein) */
    static const size_t sizes[] = { 1, 2, 3, 4, 5, 7, 8, 13, 15, 16, 32, 64, 97, 100, 127, 256 };
    size_t s;

    for (s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        size_t n = sizes[s];
        dg_complex *src = (dg_complex *)malloc(n * sizeof(dg_complex));
        dg_complex *ref = (dg_complex *)malloc(n * sizeof(dg_complex));
        dg_complex *out = (dg_complex *)malloc(n * sizeof(dg_complex));
        dg_complex *inv = (dg_complex *)malloc(n * sizeof(dg_complex));
        dg_fft_plan *plan = dg_fft_plan_create(n);
        double err_fwd, err_rt;
        int ok = 0;

        if (src != NULL && ref != NULL && out != NULL && inv != NULL && plan != NULL) {
            fill_signal(src, n);
            naive_dft(src, ref, n, DG_FFT_FORWARD);

            /* Out-of-place forward + in-place inverse round-trip */
            if (dg_fft_exec(plan, src, out, DG_FFT_FORWARD) == DG_FFT_OK) {
                err_fwd = max_complex_diff(out, ref, n);
                memcpy(inv, out, n * sizeof(dg_complex));
                if (dg_fft_exec(plan, inv, inv, DG_FFT_INVERSE) == DG_FFT_OK) {
                    err_rt = max_complex_diff(inv, src, n);
                    if (err_fwd < 1e-10 && err_rt < 1e-11 && dg_fft_plan_size(plan) == n) {
                        ok = 1;
                    } else {
                        fprintf(stderr, "Size %lu: err_fwd=%g err_rt=%g\n",
                                (unsigned long)n, err_fwd, err_rt);
                    }
                }
            }
        }
        CHECK(ok, "FFT vs naive DFT + round-trip");

        dg_fft_plan_destroy(plan);
        free(src);
        free(ref);
        free(out);
        free(inv);
    }
}

static void test_parseval_tone_windows_and_convolve(void)
{
    /* 1. Pure cosine tone at bin 7 (N = 64) + real round-trip */
    {
        double sig[64];
        double rec[64];
        double mag[64];
        double pwr[64];
        dg_complex spec[64];
        size_t i;
        double e_time = 0.0, e_freq = 0.0;
        double max_rec_err = 0.0;

        for (i = 0; i < 64; i++) {
            sig[i] = cos((2.0 * TEST_PI * 7.0 * (double)i) / 64.0);
            e_time += sig[i] * sig[i];
        }

        CHECK(dg_fft_real(sig, spec, 64) == DG_FFT_OK, "dg_fft_real(64)");
        CHECK(dg_fft_magnitude(spec, mag, 64) == DG_FFT_OK, "dg_fft_magnitude(64)");
        CHECK(dg_fft_power(spec, pwr, 64) == DG_FFT_OK, "dg_fft_power(64)");

        /* Cosine peaks at k=7 and k=57 with magnitude N/2 = 32.0 */
        CHECK(fabs(mag[7] - 32.0) < 1e-11 && fabs(mag[57] - 32.0) < 1e-11 &&
              mag[0] < 1e-11 && mag[10] < 1e-11, "cosine spectral peak bins 7 & 57");

        /* Parseval's theorem: sum(|x|^2) == (1/N) * sum(|X|^2) */
        for (i = 0; i < 64; i++) {
            e_freq += pwr[i];
        }
        e_freq /= 64.0;
        CHECK(fabs(e_time - e_freq) < 1e-11, "Parseval theorem holds");

        CHECK(dg_ifft_real(spec, rec, 64) == DG_FFT_OK, "dg_ifft_real(64)");
        for (i = 0; i < 64; i++) {
            double d = fabs(sig[i] - rec[i]);
            if (d > max_rec_err) max_rec_err = d;
        }
        CHECK(max_rec_err < 1e-12, "real FFT -> IFFT round-trip");
    }

    /* 2. Overflow-safe magnitude for huge values */
    {
        dg_complex huge[2];
        double mag[2];
        huge[0].re = 3.0e200; huge[0].im = 4.0e200;
        huge[1].re = 0.0;     huge[1].im = 0.0;
        CHECK(dg_fft_magnitude(huge, mag, 2) == DG_FFT_OK &&
              fabs(mag[0] - 5.0e200) < 1.0e188 && mag[1] == 0.0,
              "overflow-safe magnitude (3e200, 4e200) -> 5e200");
    }

    /* 3. Window functions */
    {
        double w[9];
        size_t i;
        for (i = 0; i < 9; i++) w[i] = 1.0;
        CHECK(dg_fft_apply_window(w, 9, DG_FFT_WIN_HANN) == DG_FFT_OK &&
              fabs(w[0]) < 1e-12 && fabs(w[4] - 1.0) < 1e-12 && fabs(w[8]) < 1e-12,
              "Hann window endpoints and peak");

        for (i = 0; i < 9; i++) w[i] = 1.0;
        CHECK(dg_fft_apply_window(w, 9, DG_FFT_WIN_HAMMING) == DG_FFT_OK &&
              fabs(w[0] - 0.08) < 1e-12 && fabs(w[4] - 1.0) < 1e-12,
              "Hamming window endpoints and peak");

        for (i = 0; i < 9; i++) w[i] = 1.0;
        CHECK(dg_fft_apply_window(w, 9, DG_FFT_WIN_BLACKMAN) == DG_FFT_OK &&
              fabs(w[0]) < 1e-12 && fabs(w[4] - 1.0) < 1e-12,
              "Blackman window endpoints and peak");
    }

    /* 4. Fast FFT convolution vs exact schoolbook convolution */
    {
        const double a[5] = { 1.0, 2.5, -1.0, 4.0, 0.5 };
        const double b[4] = { 3.0, -0.5, 2.0, 1.5 };
        double ref[8];
        double out[10];
        size_t i, j;
        double max_err = 0.0;

        memset(ref, 0, sizeof(ref));
        for (i = 0; i < 5; i++) {
            for (j = 0; j < 4; j++) {
                ref[i + j] += a[i] * b[j];
            }
        }
        CHECK(dg_fft_convolve(a, 5, b, 4, out, 10) == DG_FFT_OK, "dg_fft_convolve");
        for (i = 0; i < 8; i++) {
            double d = fabs(out[i] - ref[i]);
            if (d > max_err) max_err = d;
        }
        CHECK(max_err < 1e-12 && out[8] == 0.0 && out[9] == 0.0,
              "dg_fft_convolve matches schoolbook + zero-pads tail");
    }

    /* 5. Large prime one-shot dg_fft / dg_ifft (N = 1009) */
    {
        const size_t n = 1009;
        dg_complex *orig = (dg_complex *)malloc(n * sizeof(dg_complex));
        dg_complex *work = (dg_complex *)malloc(n * sizeof(dg_complex));
        if (orig != NULL && work != NULL) {
            fill_signal(orig, n);
            memcpy(work, orig, n * sizeof(dg_complex));
            CHECK(dg_fft(work, n) == DG_FFT_OK && dg_ifft(work, n) == DG_FFT_OK &&
                  max_complex_diff(orig, work, n) < 1e-11,
                  "1009-point prime Bluestein one-shot FFT/IFFT round-trip");
        }
        free(orig);
        free(work);
    }
}

static void test_benchmark(void)
{
    const size_t n_pow2 = 16384;
    const size_t n_blue = 10000;
    const int iters = 100;
    dg_complex *buf1 = (dg_complex *)malloc(n_pow2 * sizeof(dg_complex));
    dg_complex *buf2 = (dg_complex *)malloc(n_blue * sizeof(dg_complex));
    dg_fft_plan *p1 = dg_fft_plan_create(n_pow2);
    dg_fft_plan *p2 = dg_fft_plan_create(n_blue);
    clock_t t0, t1;
    double ms1, ms2;
    int i;

    if (buf1 != NULL && buf2 != NULL && p1 != NULL && p2 != NULL) {
        fill_signal(buf1, n_pow2);
        fill_signal(buf2, n_blue);

        t0 = clock();
        for (i = 0; i < iters; i++) {
            (void)dg_fft_exec(p1, buf1, buf1, DG_FFT_FORWARD);
            (void)dg_fft_exec(p1, buf1, buf1, DG_FFT_INVERSE);
        }
        t1 = clock();
        ms1 = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;

        t0 = clock();
        for (i = 0; i < iters; i++) {
            (void)dg_fft_exec(p2, buf2, buf2, DG_FFT_FORWARD);
            (void)dg_fft_exec(p2, buf2, buf2, DG_FFT_INVERSE);
        }
        t1 = clock();
        ms2 = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;

        printf("Benchmark (%d x FFT+IFFT): Radix2(16384)=%.1f ms, Bluestein(10000)=%.1f ms\n",
               iters, ms1, ms2);
    }

    dg_fft_plan_destroy(p1);
    dg_fft_plan_destroy(p2);
    free(buf1);
    free(buf2);
}

int main(void)
{
    test_helpers_and_guards();
    test_against_naive_dft();
    test_parseval_tone_windows_and_convolve();
    test_benchmark();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
