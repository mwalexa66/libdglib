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
 * @file dgfft.h
 * @brief Portable strict ANSI C89 O(N log N) Fast Fourier Transform (FFT) module.
 *
 * Supports arbitrary transform lengths @c N >= 1 in guaranteed O(N log N) time:
 *  - Power-of-two lengths use an iterative in-place Cooley-Tukey Radix-2
 *    engine with precomputed bit-reversal and twiddle tables (zero heap
 *    allocations during dg_fft_exec()).
 *  - Arbitrary non-power-of-two lengths (including large primes) use
 *    Bluestein's Chirp-Z algorithm backed by a reusable padded Radix-2 plan,
 *    preserving full IEEE-754 double precision and O(N log N) complexity.
 *
 * Also provides one-shot complex/real FFT & IFFT helpers, spectral magnitude
 * and power functions, window functions (Hann, Hamming, Blackman), and fast
 * O((N+M) log(N+M)) linear convolution.
 */

#ifndef DGFFT_H
#define DGFFT_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @struct dg_complex
 * @brief Double-precision complex number (strict ANSI C89, no @c <complex.h>).
 */
typedef struct dg_complex {
    double re; /**< Real component. */
    double im; /**< Imaginary component. */
} dg_complex;

/**
 * @struct dg_fft_plan
 * @brief Opaque reusable FFT execution plan holding precomputed twiddles and
 *        scratch workspace.
 *
 * Create once with dg_fft_plan_create(), reuse across any number of
 * dg_fft_exec() calls with zero per-call heap allocations, and release with
 * dg_fft_plan_destroy().
 */
typedef struct dg_fft_plan dg_fft_plan;

/**
 * @defgroup dgfft_constants Transform Directions, Window Types, & Status Codes
 * @{
 */
#define DG_FFT_FORWARD      (-1) /**< Forward DFT: exp(-i * 2*pi * k * n / N). */
#define DG_FFT_INVERSE      ( 1) /**< Normalized inverse DFT: (1/N) * exp(+i * 2*pi * k * n / N). */

#define DG_FFT_OK             0  /**< Operation succeeded. */
#define DG_FFT_ERR_INVALID   -1  /**< NULL pointer, zero size, or invalid flag. */
#define DG_FFT_ERR_NOMEM     -2  /**< Heap allocation failure or size overflow. */

#define DG_FFT_WIN_RECT       0  /**< Rectangular window (no-op). */
#define DG_FFT_WIN_HANN       1  /**< Hann (raised cosine) window. */
#define DG_FFT_WIN_HAMMING    2  /**< Hamming window. */
#define DG_FFT_WIN_BLACKMAN   3  /**< Blackman window. */
/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Size helpers & reusable FFT plans
 * ========================================================================= */

/**
 * @brief Test whether @p n is an exact power of two (1, 2, 4, 8, ...).
 *
 * @param n Transform length to test.
 * @return @c 1 if @p n is a power of two, @c 0 otherwise.
 */
int EXPORT dg_fft_is_pow2(size_t n);

/**
 * @brief Return the smallest power of two greater than or equal to @p n.
 *
 * @param n Minimum length.
 * @return Smallest power of two >= @p n, or @c 0 on overflow (or if @p n == 0, returns 1).
 */
size_t EXPORT dg_fft_next_pow2(size_t n);

/**
 * @brief Create a reusable O(N log N) FFT plan for transform length @p n.
 *
 * Works for any @p n >= 1 (power-of-two uses direct Radix-2; non-power-of-two
 * precomputes a Bluestein Chirp-Z plan). Release with dg_fft_plan_destroy().
 *
 * @param n Transform length (must be >= 1).
 * @return Allocated ::dg_fft_plan, or @c NULL on invalid @p n or OOM.
 */
dg_fft_plan EXPORT *dg_fft_plan_create(size_t n);

/**
 * @brief Destroy an FFT plan and release all associated tables and workspace.
 *
 * Passing @c NULL is a safe no-op.
 *
 * @param plan Plan returned by dg_fft_plan_create().
 */
void EXPORT dg_fft_plan_destroy(dg_fft_plan *plan);

/**
 * @brief Query the transform length @c N of a ::dg_fft_plan.
 *
 * @param plan FFT plan.
 * @return Transform length @c N, or @c 0 if @p plan is @c NULL.
 */
size_t EXPORT dg_fft_plan_size(const dg_fft_plan *plan);

/**
 * @brief Execute a forward or normalized inverse FFT using a precomputed @p plan.
 *
 * Performs zero heap allocations during execution. Supports both out-of-place
 * (@p in != @p out) and in-place (@p in == @p out) operation.
 *
 * @param plan Reusable plan created for length @c N.
 * @param in   Input array of @c N ::dg_complex samples (must not be @c NULL).
 * @param out  Output array of @c N ::dg_complex samples (may alias @p in).
 * @param dir  ::DG_FFT_FORWARD or ::DG_FFT_INVERSE.
 * @return ::DG_FFT_OK on success, or ::DG_FFT_ERR_INVALID on invalid arguments.
 */
int EXPORT dg_fft_exec(dg_fft_plan *plan, const dg_complex *in,
                       dg_complex *out, int dir);

/* =========================================================================
 * One-shot complex & real FFT / IFFT convenience routines
 * ========================================================================= */

/**
 * @brief Compute an in-place forward O(N log N) FFT on @p data.
 *
 * Accepts any length @p n >= 1 (power-of-two or arbitrary).
 *
 * @param data Array of @p n ::dg_complex values transformed in-place.
 * @param n    Number of samples (>= 1).
 * @return ::DG_FFT_OK, ::DG_FFT_ERR_INVALID, or ::DG_FFT_ERR_NOMEM.
 */
int EXPORT dg_fft(dg_complex *data, size_t n);

/**
 * @brief Compute an in-place normalized inverse O(N log N) FFT on @p data.
 *
 * Satisfies @c dg_ifft(dg_fft(x, n), n) == @c x within floating-point epsilon.
 *
 * @param data Array of @p n ::dg_complex frequency bins transformed in-place.
 * @param n    Number of samples (>= 1).
 * @return ::DG_FFT_OK, ::DG_FFT_ERR_INVALID, or ::DG_FFT_ERR_NOMEM.
 */
int EXPORT dg_ifft(dg_complex *data, size_t n);

/**
 * @brief Compute the forward FFT of @p n real-valued samples into @p out.
 *
 * @param in  Input array of @p n real @c double samples.
 * @param out Output array of @p n ::dg_complex frequency bins.
 * @param n   Number of samples (>= 1).
 * @return ::DG_FFT_OK, ::DG_FFT_ERR_INVALID, or ::DG_FFT_ERR_NOMEM.
 */
int EXPORT dg_fft_real(const double *in, dg_complex *out, size_t n);

/**
 * @brief Compute the normalized inverse FFT of @p in and extract the real part.
 *
 * @param in  Input array of @p n ::dg_complex frequency bins.
 * @param out Output array of @p n real @c double samples.
 * @param n   Number of samples (>= 1).
 * @return ::DG_FFT_OK, ::DG_FFT_ERR_INVALID, or ::DG_FFT_ERR_NOMEM.
 */
int EXPORT dg_ifft_real(const dg_complex *in, double *out, size_t n);

/* =========================================================================
 * Spectral analysis, windowing, & fast FFT convolution
 * ========================================================================= */

/**
 * @brief Compute the overflow-safe magnitude spectrum @c |spec[k]|.
 *
 * @param spec    Input array of @p n ::dg_complex frequency bins.
 * @param out_mag Output array of @p n non-negative magnitudes.
 * @param n       Number of bins.
 * @return ::DG_FFT_OK or ::DG_FFT_ERR_INVALID.
 */
int EXPORT dg_fft_magnitude(const dg_complex *spec, double *out_mag, size_t n);

/**
 * @brief Compute the power spectrum @c re^2 + @c im^2 for each bin.
 *
 * @param spec    Input array of @p n ::dg_complex frequency bins.
 * @param out_pow Output array of @p n squared magnitudes.
 * @param n       Number of bins.
 * @return ::DG_FFT_OK or ::DG_FFT_ERR_INVALID.
 */
int EXPORT dg_fft_power(const dg_complex *spec, double *out_pow, size_t n);

/**
 * @brief Multiply a real signal buffer in-place by a tapered analysis window.
 *
 * @param samples     Mutable array of @p n real samples.
 * @param n           Number of samples (>= 1).
 * @param window_type ::DG_FFT_WIN_RECT, ::DG_FFT_WIN_HANN,
 *                    ::DG_FFT_WIN_HAMMING, or ::DG_FFT_WIN_BLACKMAN.
 * @return ::DG_FFT_OK or ::DG_FFT_ERR_INVALID.
 */
int EXPORT dg_fft_apply_window(double *samples, size_t n, int window_type);

/**
 * @brief Compute the linear convolution @c a * @c b in O((na+nb) log(na+nb)) time.
 *
 * Full linear convolution has length @c na + @c nb - 1. Writes
 * @c min(out_len, @c na + @c nb - 1) samples into @p out (zero-padding any
 * excess if @p out_len > @c na + @c nb - 1).
 *
 * @param a       First real input sequence of length @p na (>= 1).
 * @param na      Length of @p a.
 * @param b       Second real input sequence of length @p nb (>= 1).
 * @param nb      Length of @p b.
 * @param out     Output array of length @p out_len.
 * @param out_len Capacity of @p out in doubles (>= 1).
 * @return ::DG_FFT_OK, ::DG_FFT_ERR_INVALID, or ::DG_FFT_ERR_NOMEM.
 */
int EXPORT dg_fft_convolve(const double *a, size_t na,
                           const double *b, size_t nb,
                           double *out, size_t out_len);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dgfft.c
 * Beginner walkthrough and benchmark for the @c dgfft O(N log N) FFT module.
 */
#endif /* DGFFT_H */
