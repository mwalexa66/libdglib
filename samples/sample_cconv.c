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
 * @file sample_cconv.c
 * @brief Beginner tutorial & benchmark for the standalone ANSI C89 character
 *        set conversion module (@c cconv.c).
 *
 * Demonstrates:
 *  - Part 1: Alias lookup (@c dg_cconv_parse_name / @c dg_cconv_encoding_name),
 *            BOM writing & auto-detection (@c dg_cconv_write_bom /
 *            @c dg_cconv_detect_bom), and UTF-8 stream validation with byte
 *            error offsets (@c dg_cconv_validate).
 *  - Part 2: Lossless Unicode round-trips (UTF-8 -> UTF-16LE+BOM -> UTF-32BE
 *            -> UTF-8, including 4-byte astral surrogate pairs U+1F600),
 *            portable @c wchar_t conversion (@c dg_utf8_towchar /
 *            @c dg_wchar_toutf8), legacy code pages (CP1252, Thai CP874 /
 *            TIS-620, Cyrillic CP1251 <-> KOI8-R), @c dg_cconv_to_sbuf(),
 *            two-pass sizing, and @c CCONV_STRICT vs @c CCONV_REPLACE handling.
 *  - Part 3: Multi-encoding throughput benchmarks (200 x 100 KB = ~20 MB per
 *            conversion path, reporting ms & MB/s).
 */

#include "libdglib.h"
#include "cconv.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CCONV_BENCH_SIZE  102400
#define CCONV_BENCH_ITERS 200

/* --------------------------------------------------------------------------
 * Part 1: Alias Resolution, BOM Detection & Stream Validation
 * -------------------------------------------------------------------------- */

static int demo_names_bom_and_validate(void)
{
    static const char *aliases[] = {
        "utf8", "UTF-16LE", "windows-1252", "latin1",
        "TIS-620", "cp874", "koi8r", "macintosh"
    };
    static const cconv_encoding bom_encs[] = {
        CCONV_UTF8, CCONV_UTF16LE, CCONV_UTF16BE, CCONV_UTF32LE, CCONV_UTF32BE
    };
    size_t i;

    printf("=== Part 1: Encoding Aliases, BOM Detection & Validation ===\n");
    printf("Alias resolution (binary search):\n");
    for (i = 0; i < sizeof(aliases) / sizeof(aliases[0]); i++) {
        cconv_encoding enc = dg_cconv_parse_name(aliases[i]);
        printf("  %-14s -> %-11s (nul_width=%lu)\n",
               aliases[i], dg_cconv_encoding_name(enc),
               (unsigned long)dg_cconv_nul_width(enc));
    }

    printf("\nBOM write & detect:\n");
    for (i = 0; i < sizeof(bom_encs) / sizeof(bom_encs[0]); i++) {
        unsigned char buf[8];
        size_t written = 0;
        cconv_encoding det = CCONV_UNKNOWN;
        size_t det_len = 0;
        int found;

        memset(buf, 0, sizeof(buf));
        (void)dg_cconv_write_bom(bom_encs[i], buf, sizeof(buf), &written);
        found = dg_cconv_detect_bom(buf, written, &det, &det_len);
        printf("  %-8s: wrote %lu bytes -> detected=%d (%s, %lu bytes)\n",
               dg_cconv_encoding_name(bom_encs[i]), (unsigned long)written,
               found, dg_cconv_encoding_name(det), (unsigned long)det_len);
    }

    /* Validate good UTF-8 (ASCII + Euro U+20AC + Thai U+0E01 + Emoji U+1F600) */
    {
        static const unsigned char valid_utf8[] = {
            'O', 'K', ' ',
            0xE2, 0x82, 0xAC,       /* U+20AC Euro sign */
            ' ',
            0xE0, 0xB8, 0x81,       /* U+0E01 Thai Ko Kai */
            ' ',
            0xF0, 0x9F, 0x98, 0x80  /* U+1F600 Grinning Face (surrogate pair in UTF-16) */
        };
        static const unsigned char bad_utf8[] = {
            'A', 'B', 'C', 0xC0, 0xAF, 'Z' /* Overlong '/' at byte offset 3 */
        };
        size_t cp_cnt = 0;
        size_t err_off = 0;
        int rc1 = dg_cconv_validate(CCONV_UTF8, valid_utf8, sizeof(valid_utf8),
                                    &cp_cnt, &err_off);
        int rc2 = dg_cconv_validate(CCONV_UTF8, bad_utf8, sizeof(bad_utf8),
                                    &cp_cnt, &err_off);
        printf("\nUTF-8 validation:\n");
        printf("  valid 15-byte stream : rc=%d (OK=%d)\n", rc1, CCONV_OK);
        printf("  overlong bad stream  : rc=%d (INVALID_SEQ=%d) at byte offset %lu\n\n",
               rc2, CCONV_ERR_INVALID_SEQ, (unsigned long)err_off);
    }

    return 0;
}

/* --------------------------------------------------------------------------
 * Part 2: Unicode Round-Trips, Legacy Code Pages, sbuf & Strict vs Replace
 * -------------------------------------------------------------------------- */

static int demo_roundtrips_and_codepages(void)
{
    /* UTF-8 test payload: "Cafe " + U+00E9 + " " + U+20AC + " " + U+1F600 */
    static const unsigned char utf8_src[] = {
        'C', 'a', 'f', 0xC3, 0xA9, ' ',
        0xE2, 0x82, 0xAC, ' ',
        0xF0, 0x9F, 0x98, 0x80
    };
    /* CP1252: "Caf" + 0xE9 (e-acute) + " 100" + 0x80 (Euro) + " " + 0x97 (em-dash) */
    static const unsigned char cp1252_src[] = {
        'C', 'a', 'f', 0xE9, ' ', '1', '0', '0', 0x80, ' ', 0x97
    };
    /* CP874 (Thai): "BKK " + Ko Kai (0xA1) + Sara Aa (0xD2) + Fo Fan (0xBF) */
    static const unsigned char cp874_src[] = {
        'B', 'K', 'K', ' ', 0xA1, 0xD2, 0xBF
    };
    /* CP1251 (Cyrillic "Privet"): 0xCF 0xF0 0xE8 0xE2 0xE5 0xF2 */
    static const unsigned char cp1251_src[] = {
        0xCF, 0xF0, 0xE8, 0xE2, 0xE5, 0xF2
    };

    printf("=== Part 2: Unicode Round-Trips, Code Pages & sbuf Integration ===\n");

    /* 1. Multi-hop Unicode round-trip with BOM & astral surrogate pair */
    {
        unsigned char u16_buf[64];
        unsigned char u32_buf[128];
        unsigned char back_u8[64];
        size_t u16_len = 0, u32_len = 0, back_len = 0;
        cconv_encoding bom_enc = CCONV_UNKNOWN;
        size_t bom_bytes = 0;

        (void)dg_cconv_convert(CCONV_UTF8, utf8_src, sizeof(utf8_src),
                               CCONV_UTF16LE, u16_buf, sizeof(u16_buf),
                               &u16_len, CCONV_STRICT | CCONV_WRITE_BOM);
        (void)dg_cconv_detect_bom(u16_buf, u16_len, &bom_enc, &bom_bytes);
        (void)dg_cconv_convert(bom_enc, u16_buf, u16_len,
                               CCONV_UTF32BE, u32_buf, sizeof(u32_buf),
                               &u32_len, CCONV_STRICT | CCONV_SKIP_BOM);
        (void)dg_cconv_convert(CCONV_UTF32BE, u32_buf, u32_len,
                               CCONV_UTF8, back_u8, sizeof(back_u8),
                               &back_len, CCONV_STRICT);

        printf("Unicode 3-hop (UTF-8 -> UTF-16LE+BOM -> UTF-32BE -> UTF-8):\n");
        printf("  bytes: %lu -> %lu (BOM=%s,%luB) -> %lu -> %lu | match=%s\n",
               (unsigned long)sizeof(utf8_src), (unsigned long)u16_len,
               dg_cconv_encoding_name(bom_enc), (unsigned long)bom_bytes,
               (unsigned long)u32_len, (unsigned long)back_len,
               (back_len == sizeof(utf8_src) &&
                memcmp(back_u8, utf8_src, sizeof(utf8_src)) == 0) ? "OK" : "FAIL");
    }

    /* 2. Platform wchar_t round-trip (UTF-16 on Win32, UTF-32 on Linux) */
    {
        size_t wlen = 0;
        size_t ulen = 0;
        wchar_t *wstr = dg_utf8_towchar((const char *)utf8_src, sizeof(utf8_src),
                                        &wlen, CCONV_STRICT);
        char *u8_back = (wstr != NULL)
            ? dg_wchar_toutf8(wstr, DG_CCONV_NT, &ulen, CCONV_STRICT)
            : NULL;
        printf("Platform wchar_t (sizeof=%lu): %lu wchar units -> back %lu UTF-8 bytes | match=%s\n",
               (unsigned long)sizeof(wchar_t), (unsigned long)wlen, (unsigned long)ulen,
               (u8_back != NULL && ulen == sizeof(utf8_src) &&
                memcmp(u8_back, utf8_src, sizeof(utf8_src)) == 0) ? "OK" : "FAIL");
        dg_cconv_free(wstr);
        dg_cconv_free(u8_back);
    }

    /* 3. CP1252 -> sbuf (UTF-8) -> CP1252 round-trip */
    {
        sbuf *sb = sbuf_init(32);
        size_t out_len = 0;
        char *back_1252 = NULL;

        if (sb != NULL &&
            dg_cconv_to_sbuf(CCONV_CP1252, cp1252_src, sizeof(cp1252_src),
                             CCONV_UTF8, sb, CCONV_STRICT) == CCONV_OK) {
            back_1252 = dg_utf8_toansi(sbuf_cstr(sb), sbuf_len(sb),
                                       CCONV_CP1252, &out_len, CCONV_STRICT);
            printf("CP1252 -> sbuf(UTF-8) -> CP1252: %luB -> %luB -> %luB | match=%s\n",
                   (unsigned long)sizeof(cp1252_src), (unsigned long)sbuf_len(sb),
                   (unsigned long)out_len,
                   (back_1252 != NULL && out_len == sizeof(cp1252_src) &&
                    memcmp(back_1252, cp1252_src, sizeof(cp1252_src)) == 0) ? "OK" : "FAIL");
        }
        dg_cconv_free(back_1252);
        sbuf_kill(sb);
    }

    /* 4. Thai CP874 -> UTF-16 -> CP874 shorthand round-trip */
    {
        size_t u16_units = 0;
        size_t back_len = 0;
        dg_cconv_u16 *u16 = dg_ansi_toutf16((const char *)cp874_src, sizeof(cp874_src),
                                            CCONV_CP874, &u16_units, CCONV_STRICT);
        char *back = (u16 != NULL)
            ? dg_utf16_toansi(u16, u16_units, CCONV_CP874, &back_len, CCONV_STRICT)
            : NULL;
        printf("Thai CP874 -> UTF-16 -> CP874  : %luB -> %lu units -> %luB | match=%s\n",
               (unsigned long)sizeof(cp874_src), (unsigned long)u16_units,
               (unsigned long)back_len,
               (back != NULL && back_len == sizeof(cp874_src) &&
                memcmp(back, cp874_src, sizeof(cp874_src)) == 0) ? "OK" : "FAIL");
        dg_cconv_free(u16);
        dg_cconv_free(back);
    }

    /* 5. Direct Cyrillic CP1251 -> KOI8-R -> CP1251 transcoding (two-pass sizing) */
    {
        size_t koi_req = 0;
        size_t koi_len = 0;
        size_t back_len = 0;
        unsigned char koi_buf[16];
        unsigned char back_buf[16];

        (void)dg_cconv_convert(CCONV_CP1251, cp1251_src, sizeof(cp1251_src),
                               CCONV_KOI8_R, NULL, 0, &koi_req, CCONV_STRICT);
        (void)dg_cconv_convert(CCONV_CP1251, cp1251_src, sizeof(cp1251_src),
                               CCONV_KOI8_R, koi_buf, sizeof(koi_buf),
                               &koi_len, CCONV_STRICT);
        (void)dg_cconv_convert(CCONV_KOI8_R, koi_buf, koi_len,
                               CCONV_CP1251, back_buf, sizeof(back_buf),
                               &back_len, CCONV_STRICT);
        printf("Cyrillic CP1251 -> KOI8-R -> CP1251 (2-pass req=%luB): match=%s\n",
               (unsigned long)koi_req,
               (back_len == sizeof(cp1251_src) &&
                memcmp(back_buf, cp1251_src, sizeof(cp1251_src)) == 0) ? "OK" : "FAIL");
    }

    /* 6. CCONV_STRICT vs CCONV_REPLACE on unmappable Unicode -> ASCII */
    {
        char ascii_out[32];
        size_t out_len = 0;
        int rc_strict = dg_cconv_convert(CCONV_UTF8, utf8_src, sizeof(utf8_src),
                                         CCONV_ASCII, ascii_out, sizeof(ascii_out),
                                         &out_len, CCONV_STRICT);
        int rc_repl   = dg_cconv_convert(CCONV_UTF8, utf8_src, sizeof(utf8_src),
                                         CCONV_ASCII, ascii_out, sizeof(ascii_out),
                                         &out_len, CCONV_REPLACE);
        printf("Unmappable UTF-8 -> ASCII: strict rc=%d (UNMAPPABLE=%d) | replace rc=%d -> \"%s\"\n\n",
               rc_strict, CCONV_ERR_UNMAPPABLE, rc_repl, ascii_out);
    }

    return 0;
}

/* --------------------------------------------------------------------------
 * Part 3: Multi-Encoding Throughput Benchmarks (200 x 100 KB = ~20 MB each)
 * -------------------------------------------------------------------------- */

static int demo_cconv_benchmarks(void)
{
    unsigned char *src_1252 = NULL;
    unsigned char *buf_utf8 = NULL;
    unsigned char *buf_u16  = NULL;
    unsigned char *buf_tmp  = NULL;
    size_t utf8_len = 0;
    size_t u16_len = 0;
    size_t out_len = 0;
    size_t i;
    int iter;
    dg_dt_u64 t0_ms, t0_us, dt_ms, dt_us;
    double ms;
    double mb;
    int rc = 0;

    printf("=== Part 3: Throughput Benchmarks (%d x %d KB per conversion) ===\n",
           CCONV_BENCH_ITERS, CCONV_BENCH_SIZE / 1024);

    src_1252 = (unsigned char *)malloc(CCONV_BENCH_SIZE);
    buf_utf8 = (unsigned char *)malloc(CCONV_BENCH_SIZE * 3 + 4);
    buf_u16  = (unsigned char *)malloc(CCONV_BENCH_SIZE * 4 + 4);
    buf_tmp  = (unsigned char *)malloc(CCONV_BENCH_SIZE * 4 + 4);
    if (src_1252 == NULL || buf_utf8 == NULL || buf_u16 == NULL || buf_tmp == NULL) {
        rc = -1;
        goto cleanup;
    }

    /* Mix 85% ASCII + 15% Western CP1252 accented & Euro bytes (realistic text) */
    for (i = 0; i < CCONV_BENCH_SIZE; i++) {
        switch (i % 20) {
            case 3:  src_1252[i] = 0xE9; break; /* e-acute */
            case 9:  src_1252[i] = 0x80; break; /* Euro */
            case 15: src_1252[i] = 0xFC; break; /* u-umlaut */
            default: src_1252[i] = (unsigned char)('a' + (i % 26)); break;
        }
    }

    /* 1. CP1252 -> UTF-8 */
    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();
    for (iter = 0; iter < CCONV_BENCH_ITERS; iter++) {
        if (dg_cconv_convert(CCONV_CP1252, src_1252, CCONV_BENCH_SIZE,
                             CCONV_UTF8, buf_utf8, CCONV_BENCH_SIZE * 3 + 4,
                             &utf8_len, CCONV_STRICT) != CCONV_OK) {
            rc = -1;
            goto cleanup;
        }
    }
    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    ms = (double)dt_us / 1000.0;
    mb = ((double)CCONV_BENCH_SIZE * CCONV_BENCH_ITERS) / (1024.0 * 1024.0);
    printf("  CP1252  -> UTF-8   : %8.3f ms (%lu ms tick) | %7.2f MB/s (out=%luB)\n",
           ms, (unsigned long)dt_ms, ms > 0.0 ? mb / (ms / 1000.0) : 0.0,
           (unsigned long)utf8_len);

    /* 2. UTF-8 -> CP1252 */
    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();
    for (iter = 0; iter < CCONV_BENCH_ITERS; iter++) {
        if (dg_cconv_convert(CCONV_UTF8, buf_utf8, utf8_len,
                             CCONV_CP1252, buf_tmp, CCONV_BENCH_SIZE * 4 + 4,
                             &out_len, CCONV_STRICT) != CCONV_OK) {
            rc = -1;
            goto cleanup;
        }
    }
    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    ms = (double)dt_us / 1000.0;
    mb = ((double)utf8_len * CCONV_BENCH_ITERS) / (1024.0 * 1024.0);
    printf("  UTF-8   -> CP1252  : %8.3f ms (%lu ms tick) | %7.2f MB/s (out=%luB)\n",
           ms, (unsigned long)dt_ms, ms > 0.0 ? mb / (ms / 1000.0) : 0.0,
           (unsigned long)out_len);

    /* 3. UTF-8 -> UTF-16LE */
    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();
    for (iter = 0; iter < CCONV_BENCH_ITERS; iter++) {
        if (dg_cconv_convert(CCONV_UTF8, buf_utf8, utf8_len,
                             CCONV_UTF16LE, buf_u16, CCONV_BENCH_SIZE * 4 + 4,
                             &u16_len, CCONV_STRICT) != CCONV_OK) {
            rc = -1;
            goto cleanup;
        }
    }
    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    ms = (double)dt_us / 1000.0;
    mb = ((double)utf8_len * CCONV_BENCH_ITERS) / (1024.0 * 1024.0);
    printf("  UTF-8   -> UTF-16LE: %8.3f ms (%lu ms tick) | %7.2f MB/s (out=%luB)\n",
           ms, (unsigned long)dt_ms, ms > 0.0 ? mb / (ms / 1000.0) : 0.0,
           (unsigned long)u16_len);

    /* 4. UTF-16LE -> UTF-8 */
    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();
    for (iter = 0; iter < CCONV_BENCH_ITERS; iter++) {
        if (dg_cconv_convert(CCONV_UTF16LE, buf_u16, u16_len,
                             CCONV_UTF8, buf_tmp, CCONV_BENCH_SIZE * 4 + 4,
                             &out_len, CCONV_STRICT) != CCONV_OK) {
            rc = -1;
            goto cleanup;
        }
    }
    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    ms = (double)dt_us / 1000.0;
    mb = ((double)u16_len * CCONV_BENCH_ITERS) / (1024.0 * 1024.0);
    printf("  UTF-16LE -> UTF-8  : %8.3f ms (%lu ms tick) | %7.2f MB/s (out=%luB)\n",
           ms, (unsigned long)dt_ms, ms > 0.0 ? mb / (ms / 1000.0) : 0.0,
           (unsigned long)out_len);

cleanup:
    free(src_1252);
    free(buf_utf8);
    free(buf_u16);
    free(buf_tmp);
    return rc;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int cconv_test(int argc, char *argv[])
{
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    (void)argc;
    (void)argv;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (demo_names_bom_and_validate() != 0) {
        rc = -1;
    }
    if (rc == 0 && demo_roundtrips_and_codepages() != 0) {
        rc = -1;
    }
    if (rc == 0 && demo_cconv_benchmarks() != 0) {
        rc = -1;
    }

    /* Release internal sbuf slab pool cleanly (0 Valgrind leaks) */
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] cconv_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return cconv_test(argc, argv);
}
#endif
