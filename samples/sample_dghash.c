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
 * @file sample_dghash.c
 * @brief Beginner walkthrough and benchmark for the unified @c dghash module
 *        (CRC-32, Adler-32, FNV-1a, MD5, SHA-1, SHA-256, HMAC-SHA256, and
 *        salted GUID/UUID generation).
 */

#include "libdglib.h"
#include "dghash.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int guid_qsort_cmp(const void *a, const void *b)
{
    return dg_guid_compare((const dg_guid *)a, (const dg_guid *)b);
}

/* =========================================================================
 * Part 1: Standard Checksums, Digests, Streaming & HMAC-SHA256 Vectors
 * ========================================================================= */
static int dghash_part1_vectors(void)
{
    dg_hash_u32 crc_one;
    dg_hash_u32 crc_str;
    dg_hash_u32 adl;
    dg_hash_u32 fnv32;
    dg_hash_u64 fnv64;
    dg_hash_u32 fnv64_hi;
    dg_hash_u32 fnv64_lo;
    char md5_empty[DG_MD5_HEX_LEN];
    char md5_abc[DG_MD5_HEX_LEN];
    char sha1_abc[DG_SHA1_HEX_LEN];
    char sha256_empty[DG_SHA256_HEX_LEN];
    char sha256_abc[DG_SHA256_HEX_LEN];
    char sha256_stream[DG_SHA256_HEX_LEN];
    char hmac_hex[DG_SHA256_HEX_LEN];
    unsigned char raw1[DG_SHA256_DIGEST_LEN];
    unsigned char raw2[DG_SHA256_DIGEST_LEN];
    dg_sha256_ctx sctx;
    int ok;

    printf("=== Part 1: Checksums, Digests, Streaming & HMAC-SHA256 Verification ===\n");
    ok = 1;

    /* CRC-32 ("123456789" -> 0xCBF43926), one-shot & streaming */
    crc_one = dg_crc32("123456789", 9);
    crc_str = dg_crc32_update(0U, "1234", 4);
    crc_str = dg_crc32_update(crc_str, "56789", 5);
    printf("  CRC-32(\"123456789\")   = 0x%08lX (stream=0x%08lX)\n",
           (unsigned long)crc_one, (unsigned long)crc_str);
    if (crc_one != 0xCBF43926UL || crc_str != crc_one) {
        ok = 0;
    }

    /* Adler-32 ("Wikipedia" -> 0x11E60398) */
    adl = dg_adler32("Wikipedia", 9);
    printf("  Adler-32(\"Wikipedia\") = 0x%08lX\n", (unsigned long)adl);
    if (adl != 0x11E60398UL) {
        ok = 0;
    }

    /* FNV-1a 32 & 64 ("foobar") */
    fnv32    = dg_fnv1a_32("foobar", 6);
    fnv64    = dg_fnv1a_64("foobar", 6);
    fnv64_hi = (dg_hash_u32)((fnv64 >> 16) >> 16);
    fnv64_lo = (dg_hash_u32)(fnv64 & 0xFFFFFFFFUL);
    printf("  FNV-1a(\"foobar\")      = 32-bit: 0x%08lX | 64-bit: 0x%08lX%08lX\n",
           (unsigned long)fnv32, (unsigned long)fnv64_hi, (unsigned long)fnv64_lo);
    if (fnv32 != 0xBF9CF968UL || fnv64_hi != 0x85944171UL || fnv64_lo != 0xF73967E8UL) {
        ok = 0;
    }

    /* MD5 */
    dg_md5_hex("", 0, md5_empty);
    dg_md5_hex("abc", 3, md5_abc);
    printf("  MD5(\"abc\")            = %s\n", md5_abc);
    if (strcmp(md5_empty, "d41d8cd98f00b204e9800998ecf8427e") != 0 ||
        strcmp(md5_abc,   "900150983cd24fb0d6963f7d28e17f72") != 0) {
        ok = 0;
    }

    /* SHA-1 */
    dg_sha1_hex("abc", 3, sha1_abc);
    printf("  SHA-1(\"abc\")          = %s\n", sha1_abc);
    if (strcmp(sha1_abc, "a9993e364706816aba3e25717850c26c9cd0d89d") != 0) {
        ok = 0;
    }

    /* SHA-256 one-shot + streaming + hex decode + const-time eq */
    dg_sha256_hex("", 0, sha256_empty);
    dg_sha256_hex("abc", 3, sha256_abc);

    dg_sha256_init(&sctx);
    dg_sha256_update(&sctx, "a", 1);
    dg_sha256_update(&sctx, "bc", 2);
    dg_sha256_final(&sctx, raw1);
    dg_hash_to_hex(raw1, DG_SHA256_DIGEST_LEN, sha256_stream, 0);

    printf("  SHA-256(\"abc\")        = %s\n", sha256_abc);
    if (strcmp(sha256_empty, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") != 0 ||
        strcmp(sha256_abc,   "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") != 0 ||
        strcmp(sha256_stream, sha256_abc) != 0) {
        ok = 0;
    }

    if (dg_hash_from_hex(sha256_abc, raw2, sizeof(raw2)) != DG_SHA256_DIGEST_LEN ||
        !dg_hash_consttime_eq(raw1, raw2, DG_SHA256_DIGEST_LEN)) {
        ok = 0;
    }

    /* HMAC-SHA256 RFC 4231 Case 2 */
    dg_hmac_sha256_hex("Jefe", 4, "what do ya want for nothing?", 28, hmac_hex);
    printf("  HMAC-SHA256(RFC4231)  = %s\n", hmac_hex);
    if (strcmp(hmac_hex, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843") != 0) {
        ok = 0;
    }

    printf("Standard vectors verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Salted & Unsalted GUID / UUID Generator
 * ========================================================================= */
static int dghash_part2_guids(void)
{
    enum { N_UNIQ = 1000 };
    dg_guid g;
    dg_guid parsed;
    dg_guid det1;
    dg_guid det2;
    dg_guid det3;
    dg_guid batch[N_UNIQ];
    char s_bare[DG_GUID_STR_LEN];
    char s_braced[DG_GUID_BRACED_LEN];
    size_t i;
    unsigned long dups;
    int ok;

    printf("\n=== Part 2: Salted & Unsalted GUID / UUID Generator ===\n");
    ok = 1;

    printf("  Random v4 GUIDs (salt = NULL):\n");
    for (i = 0; i < 3; i++) {
        if (dg_guid_generate(&g, NULL) != 0 || dg_guid_is_nil(&g)) {
            ok = 0;
        }
        /* Verify RFC-4122 v4 & Variant 1 bits */
        if (((g.bytes[6] & 0xF0U) != 0x40U) || ((g.bytes[8] & 0xC0U) != 0x80U)) {
            ok = 0;
        }
        dg_guid_format(&g, s_bare, sizeof(s_bare), DG_GUID_FMT_LOWER);
        dg_guid_format(&g, s_braced, sizeof(s_braced), DG_GUID_FMT_UPPER | DG_GUID_FMT_BRACES);
        printf("    #%lu bare=%s | braced=%s\n", (unsigned long)(i + 1), s_bare, s_braced);

        if (dg_guid_parse(s_bare, &parsed) != 0 || dg_guid_compare(&g, &parsed) != 0 ||
            dg_guid_parse(s_braced, &parsed) != 0 || dg_guid_compare(&g, &parsed) != 0) {
            ok = 0;
        }
    }

    printf("  Random v4 GUIDs (salt = \"VTBS-2026-NavData\"):\n");
    for (i = 0; i < 3; i++) {
        if (dg_guid_generate(&g, "VTBS-2026-NavData") != 0) {
            ok = 0;
        }
        dg_guid_format(&g, s_braced, sizeof(s_braced), DG_GUID_FMT_LOWER | DG_GUID_FMT_BRACES);
        printf("    #%lu %s\n", (unsigned long)(i + 1), s_braced);
    }

    /* Deterministic name-based GUIDs (v5-style via SHA-256) */
    dg_guid_from_name(&det1, "navdata.th", "VTBS");
    dg_guid_from_name(&det2, "navdata.th", "VTBS");
    dg_guid_from_name(&det3, "other.ns",   "VTBS");
    dg_guid_format(&det1, s_bare, sizeof(s_bare), DG_GUID_FMT_LOWER);
    printf("  Deterministic from_name(\"navdata.th\", \"VTBS\") = %s (repeat=%d, diff_salt=%d)\n",
           s_bare,
           dg_guid_compare(&det1, &det2) == 0,
           dg_guid_compare(&det1, &det3) != 0);
    if (dg_guid_compare(&det1, &det2) != 0 || dg_guid_compare(&det1, &det3) == 0) {
        ok = 0;
    }

    /* Uniqueness check over 1,000 generated GUIDs */
    for (i = 0; i < (size_t)N_UNIQ; i++) {
        dg_guid_generate(&batch[i], (i & 1U) ? "salted-batch" : NULL);
    }
    qsort(batch, (size_t)N_UNIQ, sizeof(dg_guid), guid_qsort_cmp);
    dups = 0;
    for (i = 1; i < (size_t)N_UNIQ; i++) {
        if (dg_guid_compare(&batch[i - 1], &batch[i]) == 0) {
            dups++;
        }
    }
    printf("  Uniqueness batch (%d GUIDs): duplicates=%lu\n", N_UNIQ, dups);
    if (dups != 0) {
        ok = 0;
    }

    printf("GUID verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Throughput Benchmark (16 MiB Hashing + 10,000 GUIDs)
 * ========================================================================= */
static int dghash_part3_benchmark(void)
{
    enum { BUF_SZ = 1048576, ITERS = 16, N_GUIDS = 10000 };
    unsigned char *buf;
    unsigned char digest[DG_SHA256_DIGEST_LEN];
    dg_guid g;
    size_t i;
    int it;
    dg_dt_u64 t0;
    double mb = (double)ITERS;
    double ms_crc;
    double ms_adl;
    double ms_fnv;
    double ms_md5;
    double ms_sha1;
    double ms_sha256;
    double ms_guid;
    unsigned long sink;

    printf("\n=== Part 3: Throughput Benchmark (16 MiB Payloads & %d GUIDs) ===\n", N_GUIDS);

    buf = (unsigned char *)malloc((size_t)BUF_SZ);
    if (buf == NULL) {
        return -1;
    }
    for (i = 0; i < (size_t)BUF_SZ; i++) {
        buf[i] = (unsigned char)((i * 131UL + 17UL) & 0xFFUL);
    }
    sink = 0;

    t0 = dg_dt_tick_us64();
    for (it = 0; it < ITERS; it++) {
        sink += (unsigned long)dg_crc32(buf, (size_t)BUF_SZ);
    }
    ms_crc = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    for (it = 0; it < ITERS; it++) {
        sink += (unsigned long)dg_adler32(buf, (size_t)BUF_SZ);
    }
    ms_adl = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    for (it = 0; it < ITERS; it++) {
        sink += (unsigned long)(dg_fnv1a_64(buf, (size_t)BUF_SZ) & 0xFFFFUL);
    }
    ms_fnv = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    for (it = 0; it < ITERS; it++) {
        dg_md5(buf, (size_t)BUF_SZ, digest);
        sink += (unsigned long)digest[0];
    }
    ms_md5 = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    for (it = 0; it < ITERS; it++) {
        dg_sha1(buf, (size_t)BUF_SZ, digest);
        sink += (unsigned long)digest[0];
    }
    ms_sha1 = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    for (it = 0; it < ITERS; it++) {
        dg_sha256(buf, (size_t)BUF_SZ, digest);
        sink += (unsigned long)digest[0];
    }
    ms_sha256 = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    t0 = dg_dt_tick_us64();
    for (i = 0; i < (size_t)N_GUIDS; i++) {
        dg_guid_generate(&g, "bench-salt");
        sink += (unsigned long)g.bytes[0];
    }
    ms_guid = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  1. CRC-32   (16 MiB) : %7.3f ms | %7.1f MiB/s\n", ms_crc,    mb * 1000.0 / ms_crc);
    printf("  2. Adler-32 (16 MiB) : %7.3f ms | %7.1f MiB/s\n", ms_adl,    mb * 1000.0 / ms_adl);
    printf("  3. FNV-1a64 (16 MiB) : %7.3f ms | %7.1f MiB/s\n", ms_fnv,    mb * 1000.0 / ms_fnv);
    printf("  4. MD5      (16 MiB) : %7.3f ms | %7.1f MiB/s\n", ms_md5,    mb * 1000.0 / ms_md5);
    printf("  5. SHA-1    (16 MiB) : %7.3f ms | %7.1f MiB/s\n", ms_sha1,   mb * 1000.0 / ms_sha1);
    printf("  6. SHA-256  (16 MiB) : %7.3f ms | %7.1f MiB/s\n", ms_sha256, mb * 1000.0 / ms_sha256);
    printf("  7. GUID v4  (10k)    : %7.3f ms | %8.0f GUID/s (sink=%lu)\n",
           ms_guid, (double)N_GUIDS * 1000.0 / ms_guid, sink & 0xFFFFUL);

    free(buf);
    return 0;
}

int dghash_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (dghash_part1_vectors() != 0) {
        rc = -1;
    }
    if (rc == 0 && dghash_part2_guids() != 0) {
        rc = -1;
    }
    if (rc == 0 && dghash_part3_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] dghash_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dghash_test(argc, argv);
}
#endif
