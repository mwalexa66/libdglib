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
 * @file sample_dgfilemap.c
 * @brief Beginner walkthrough and benchmark for the @c dgfilemap module.
 *
 * Demonstrates:
 *  1. Optional CLI binary file hex-header / tail inspection via dg_mopen(),
 *     dg_mread(), and dg_mseek().
 *  2. Structured mixed-endian binary archive decoding:
 *     Big-Endian header (dg_mread_exact, dg_mget2, dg_mget4, dg_mget8, dg_mskip)
 *     followed by Little-Endian waypoint records (dg_mpeek1, dg_mget1,
 *     zero-copy dg_mgetcstr, dg_mgetdouble, dg_mgetfloat, dg_mget2, dg_mget4)
 *     and a zero-copy dg_mview() trailer, plus dg_mopen_w() verification.
 *  3. In-memory zero-copy wrapper (dg_mopen_mem), random-access seeking
 *     (SEEK_SET / SEEK_CUR / SEEK_END / dg_mrewind), empty-file handling,
 *     and atomic cursor-preservation on out-of-bounds/short reads.
 *  4. Throughput benchmark over 100,000 binary telemetry records (3.05 MB)
 *     comparing dg_filemap typed readers, zero-copy dg_mview(), and stdio fread().
 */

#include "libdglib.h"
#include "dgfilemap.h"
#include "dgdatetime.h"
#include "samples.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DGFM_TMP_ARCHIVE "sample_dgfilemap_nav.bin"
#define DGFM_TMP_BENCH   "sample_dgfilemap_bench.bin"
#define DGFM_BENCH_RECS  100000UL

/* Portable byte-order write helpers for generating test binary files */
static void put_be16(FILE *fp, dg_u16 v)
{
    fputc((int)((v >> 8) & 0xFFU), fp);
    fputc((int)(v & 0xFFU), fp);
}

static void put_be32(FILE *fp, dg_u32 v)
{
    fputc((int)((v >> 24) & 0xFFUL), fp);
    fputc((int)((v >> 16) & 0xFFUL), fp);
    fputc((int)((v >> 8) & 0xFFUL), fp);
    fputc((int)(v & 0xFFUL), fp);
}

static void put_be64(FILE *fp, dg_u32 hi, dg_u32 lo)
{
    put_be32(fp, hi);
    put_be32(fp, lo);
}

static void put_le16(FILE *fp, dg_u16 v)
{
    fputc((int)(v & 0xFFU), fp);
    fputc((int)((v >> 8) & 0xFFU), fp);
}

static void put_le32(FILE *fp, dg_u32 v)
{
    fputc((int)(v & 0xFFUL), fp);
    fputc((int)((v >> 8) & 0xFFUL), fp);
    fputc((int)((v >> 16) & 0xFFUL), fp);
    fputc((int)((v >> 24) & 0xFFUL), fp);
}

static void put_le64(FILE *fp, dg_u32 hi, dg_u32 lo)
{
    put_le32(fp, lo);
    put_le32(fp, hi);
}

static int host_is_big_endian(void)
{
    dg_u16 probe;
    unsigned char bytes[2];

    probe = 0x0102U;
    memcpy(bytes, &probe, 2);
    return (bytes[0] == 0x01U) ? 1 : 0;
}

static void put_le_float(FILE *fp, float v)
{
    unsigned char raw[4];
    int i;

    memcpy(raw, &v, 4);
    if (host_is_big_endian()) {
        for (i = 3; i >= 0; i--) {
            fputc((int)raw[i], fp);
        }
    } else {
        fwrite(raw, 1, 4, fp);
    }
}

static void put_le_double(FILE *fp, double v)
{
    unsigned char raw[8];
    int i;

    memcpy(raw, &v, 8);
    if (host_is_big_endian()) {
        for (i = 7; i >= 0; i--) {
            fputc((int)raw[i], fp);
        }
    } else {
        fwrite(raw, 1, 8, fp);
    }
}

typedef struct nav_wpt_spec {
    dg_u8       tag;
    const char *id;
    double      lat;
    double      lon;
    float       elev_ft;
    dg_u16      flags;
    dg_u32      crc;
} nav_wpt_spec;

static void print_hex_line(const unsigned char *buf, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        if (i > 0) {
            putchar(' ');
        }
        printf("%02X", (unsigned int)buf[i]);
    }
}

/* =========================================================================
 * Optional CLI binary file peek (when argv[1] is supplied)
 * ========================================================================= */
static void dgfm_inspect_cli(const char *cli_path)
{
    dg_filemap *fm;
    unsigned char head[16];
    unsigned char tail[16];
    size_t nhead;
    size_t ntail;

    fm = dg_mopen(cli_path);
    if (fm == NULL) {
        printf("Note: could not map CLI file \"%s\" (proceeding with built-in demos)\n\n",
               cli_path);
        return;
    }

    printf("=== CLI File Inspection: \"%s\" ===\n", cli_path);
    printf("Size: %lu bytes (base=%s)\n",
           (unsigned long)dg_msize(fm),
           (dg_mdata(fm) != NULL) ? "mapped" : "empty");

    nhead = dg_mread(fm, head, sizeof(head));
    printf("First %lu bytes: ", (unsigned long)nhead);
    print_hex_line(head, nhead);
    putchar('\n');

    if (dg_msize(fm) > 0) {
        dg_s64 tail_off;
        tail_off = (dg_msize(fm) >= 16) ? (dg_s64)-16 : (dg_s64)(-(long)dg_msize(fm));
        if (dg_mseek(fm, tail_off, SEEK_END) == 0) {
            ntail = dg_mread(fm, tail, sizeof(tail));
            printf("Last  %lu bytes: ", (unsigned long)ntail);
            print_hex_line(tail, ntail);
            putchar('\n');
        }
    }

    dg_mclose(fm);
    putchar('\n');
}

/* =========================================================================
 * Part 1: Mixed-Endian Binary Archive Reader & Wide-Path Open
 * ========================================================================= */
static int dgfm_part1_archive(void)
{
    static const nav_wpt_spec specs[4] = {
        { 1U, "VTBS", 13.681108, 100.747283,   5.0f, 0x0001U, 0xA1B2C3D4UL },
        { 2U, "BKK",  13.893500, 100.596200,  10.0f, 0x0002U, 0x11223344UL },
        { 2U, "GOMES", 9.816667,  99.216667,   0.0f, 0x0004U, 0x55667788UL },
        { 1U, "VTSP",  8.113200,  98.316872,  82.0f, 0x0001U, 0xDEADBEEFUL }
    };
    static const unsigned char trailer_ref[16] = {
        0x44U, 0x47U, 0x4EU, 0x50U, 0x5FU, 0x45U, 0x4EU, 0x44U,
        0x00U, 0x11U, 0x22U, 0x33U, 0x44U, 0x55U, 0x66U, 0x77U
    };
    FILE *fp;
    dg_filemap *fm;
    char magic[4];
    dg_u16 version;
    dg_u32 rec_count;
    dg_u64 stamp;
    dg_u32 stamp_hi;
    dg_u32 stamp_lo;
    size_t i;
    const unsigned char *trailer;
    wchar_t wpath[64];
    int ok;

    printf("=== Part 1: Mixed-Endian Binary Archive (BE Header + LE Payload) ===\n");

    fp = fopen(DGFM_TMP_ARCHIVE, "wb");
    if (fp == NULL) {
        printf("ERROR: cannot create %s\n", DGFM_TMP_ARCHIVE);
        return -1;
    }

    /* Big-Endian header (22 bytes) */
    fwrite("DGNP", 1, 4, fp);
    put_be16(fp, 0x0102U);
    put_be32(fp, 4UL);
    put_be64(fp, 0x01020304UL, 0x05060708UL);
    fwrite("\0\0\0\0", 1, 4, fp); /* 4 reserved bytes */

    /* Little-Endian waypoint records */
    for (i = 0; i < 4; i++) {
        fputc((int)specs[i].tag, fp);
        fwrite(specs[i].id, 1, strlen(specs[i].id) + 1, fp); /* NUL-terminated */
        put_le_double(fp, specs[i].lat);
        put_le_double(fp, specs[i].lon);
        put_le_float(fp, specs[i].elev_ft);
        put_le16(fp, specs[i].flags);
        put_le32(fp, specs[i].crc);
    }

    /* 16-byte raw trailer */
    fwrite(trailer_ref, 1, sizeof(trailer_ref), fp);
    fclose(fp);

    fm = dg_mopen(DGFM_TMP_ARCHIVE);
    if (fm == NULL) {
        (void)remove(DGFM_TMP_ARCHIVE);
        printf("ERROR: dg_mopen(%s) failed\n", DGFM_TMP_ARCHIVE);
        return -1;
    }

    ok = 1;
    dg_mset_endian(fm, DG_FM_ENDIAN_BE);
    if (dg_mget_endian(fm) != DG_FM_ENDIAN_BE) {
        ok = 0;
    }

    if (dg_mread_exact(fm, magic, 4) != 0 ||
        memcmp(magic, "DGNP", 4) != 0 ||
        dg_mget2(fm, &version) != 0 ||
        dg_mget4(fm, &rec_count) != 0 ||
        dg_mget8(fm, &stamp) != 0 ||
        dg_mskip(fm, 4) != 0) {
        printf("ERROR: failed reading archive header\n");
        dg_mclose(fm);
        (void)remove(DGFM_TMP_ARCHIVE);
        return -1;
    }

    stamp_hi = (dg_u32)((stamp >> 16) >> 16);
    stamp_lo = (dg_u32)(stamp & 0xFFFFFFFFUL);
    if (version != 0x0102U || rec_count != 4UL ||
        stamp_hi != 0x01020304UL || stamp_lo != 0x05060708UL) {
        ok = 0;
    }

    printf("Mapped \"%s\": size=%lu bytes, magic=\"%.4s\", ver=0x%04X, records=%lu, stamp=0x%08lX%08lX\n",
           DGFM_TMP_ARCHIVE, (unsigned long)dg_msize(fm), magic,
           (unsigned int)version, (unsigned long)rec_count,
           (unsigned long)stamp_hi, (unsigned long)stamp_lo);

    /* Switch to Little-Endian for waypoint payload */
    dg_mset_endian(fm, DG_FM_ENDIAN_LE);
    for (i = 0; i < (size_t)rec_count; i++) {
        dg_u8 peek_tag;
        dg_u8 tag;
        const char *id;
        size_t id_len;
        double lat;
        double lon;
        float elev;
        dg_u16 flags;
        dg_u32 crc;

        if (dg_mpeek1(fm, &peek_tag) != 0 ||
            dg_mget1(fm, &tag) != 0 ||
            peek_tag != tag ||
            (id = dg_mgetcstr(fm, &id_len)) == NULL ||
            dg_mgetdouble(fm, &lat) != 0 ||
            dg_mgetdouble(fm, &lon) != 0 ||
            dg_mgetfloat(fm, &elev) != 0 ||
            dg_mget2(fm, &flags) != 0 ||
            dg_mget4(fm, &crc) != 0) {
            ok = 0;
            break;
        }

        printf("  [wpt %lu] tag=%u id=\"%-5s\" (len=%lu) lat=%9.6f lon=%10.6f elev=%4.0f ft flags=0x%04X crc=0x%08lX\n",
               (unsigned long)(i + 1), (unsigned int)tag, id, (unsigned long)id_len,
               lat, lon, (double)elev, (unsigned int)flags, (unsigned long)crc);

        if (tag != specs[i].tag ||
            strcmp(id, specs[i].id) != 0 ||
            fabs(lat - specs[i].lat) > 1e-9 ||
            fabs(lon - specs[i].lon) > 1e-9 ||
            fabs((double)(elev - specs[i].elev_ft)) > 1e-5 ||
            flags != specs[i].flags ||
            crc != specs[i].crc) {
            ok = 0;
        }
    }

    /* Zero-copy view of final 16-byte trailer */
    printf("Remaining before trailer: %lu bytes (mptr!=NULL: %d)\n",
           (unsigned long)dg_mremaining(fm), dg_mptr(fm) != NULL);
    trailer = (const unsigned char *)dg_mview(fm, 16);
    if (trailer == NULL || memcmp(trailer, trailer_ref, 16) != 0 || dg_meof(fm) != 1) {
        ok = 0;
    } else {
        printf("Zero-copy dg_mview(16) trailer: ");
        print_hex_line(trailer, 16);
        printf(" | eof=%d\n", dg_meof(fm));
    }

    dg_mclose(fm);

    /* Wide-path open verification (dg_mopen_w) */
    for (i = 0; DGFM_TMP_ARCHIVE[i] != '\0' && i < 63; i++) {
        wpath[i] = (wchar_t)(unsigned char)DGFM_TMP_ARCHIVE[i];
    }
    wpath[i] = (wchar_t)0;
    fm = dg_mopen_w(wpath);
    if (fm == NULL || dg_msize(fm) == 0) {
        ok = 0;
    } else {
        printf("dg_mopen_w(): mapped %lu bytes via wide path OK\n",
               (unsigned long)dg_msize(fm));
    }
    dg_mclose(fm);
    (void)remove(DGFM_TMP_ARCHIVE);

    printf("Archive decode verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: In-Memory View, Random Seeking & Atomic Bounds Safety
 * ========================================================================= */
static int dgfm_part2_seek_and_safety(void)
{
    static const unsigned char raw[12] = {
        0x10U, 0x20U, 0x30U, 0x40U,
        'H',   'i',   0x00U,
        0xAAU, 0xBBU, 0xCCU, 0xDDU, 0xEEU
    };
    dg_filemap *fm;
    dg_filemap *empty_fm;
    dg_u8 b;
    dg_u64 big;
    const char *s;
    size_t slen;
    unsigned char tail[8];
    size_t n;
    int ok;

    printf("\n=== Part 2: dg_mopen_mem(), Random Seeking & Atomic Safety ===\n");

    fm = dg_mopen_mem(raw, sizeof(raw));
    if (fm == NULL) {
        return -1;
    }

    ok = 1;
    /* Seek to NUL-terminated string at offset 4 */
    if (dg_mseek(fm, 4, SEEK_SET) != 0) {
        ok = 0;
    }
    s = dg_mgetcstr(fm, &slen);
    if (s == NULL || slen != 2 || strcmp(s, "Hi") != 0 || dg_mtell(fm) != 7) {
        ok = 0;
    }
    printf("SEEK_SET(4) + dg_mgetcstr(): \"%s\" (len=%lu, pos=%lu)\n",
           (s != NULL) ? s : "(null)", (unsigned long)slen, (unsigned long)dg_mtell(fm));

    /* SEEK_END(-2) + SEEK_CUR(-1) -> offset 9 (0xCC) */
    if (dg_mseek(fm, -2, SEEK_END) != 0 || dg_mseek(fm, -1, SEEK_CUR) != 0 ||
        dg_mget1(fm, &b) != 0 || b != 0xCCU || dg_mtell(fm) != 10) {
        ok = 0;
    }
    printf("SEEK_END(-2) + SEEK_CUR(-1) + dg_mget1(): 0x%02X (pos=%lu, rem=%lu)\n",
           (unsigned int)b, (unsigned long)dg_mtell(fm), (unsigned long)dg_mremaining(fm));

    /* Atomic failure checks at pos=10 (only 2 bytes left): pos must NOT change! */
    if (dg_mseek(fm, 99, SEEK_SET) != -1 || dg_mtell(fm) != 10) {
        ok = 0;
    }
    if (dg_mseek(fm, -50, SEEK_CUR) != -1 || dg_mtell(fm) != 10) {
        ok = 0;
    }
    if (dg_mskip(fm, 5) != -1 || dg_mtell(fm) != 10) {
        ok = 0;
    }
    if (dg_mget8(fm, &big) != -1 || dg_mtell(fm) != 10) {
        ok = 0;
    }
    if (dg_mread_exact(fm, tail, 4) != -1 || dg_mtell(fm) != 10) {
        ok = 0;
    }
    if (dg_mview(fm, 4) != NULL || dg_mtell(fm) != 10) {
        ok = 0;
    }
    if (dg_mgetcstr(fm, &slen) != NULL || dg_mtell(fm) != 10) {
        ok = 0;
    }
    printf("Atomic guard checks (overshoot seek/skip/get8/read_exact/view/unterm cstr): pos stayed %lu OK\n",
           (unsigned long)dg_mtell(fm));

    /* Clamped dg_mread reads the final 2 bytes and reaches EOF */
    n = dg_mread(fm, tail, sizeof(tail));
    if (n != 2 || tail[0] != 0xDDU || tail[1] != 0xEEU || dg_meof(fm) != 1) {
        ok = 0;
    }
    printf("Clamped dg_mread(8) at rem=2: read=%lu bytes (0x%02X 0x%02X), eof=%d\n",
           (unsigned long)n, (unsigned int)tail[0], (unsigned int)tail[1], dg_meof(fm));

    dg_mrewind(fm);
    if (dg_mtell(fm) != 0 || dg_meof(fm) != 0) {
        ok = 0;
    }
    dg_mclose(fm);

    /* Empty 0-byte mapping check */
    empty_fm = dg_mopen_mem(NULL, 0);
    if (empty_fm == NULL || dg_msize(empty_fm) != 0 || dg_meof(empty_fm) != 1 ||
        dg_mget1(empty_fm, &b) != -1) {
        ok = 0;
    }
    dg_mclose(empty_fm);

    printf("Seek & atomic-bounds verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Binary Throughput Benchmark (100,000 x 32-byte records = 3.05 MB)
 * ========================================================================= */
static int dgfm_part3_benchmark(void)
{
    FILE *fp;
    dg_filemap *fm;
    unsigned long i;
    size_t total_bytes;
    double mb;
    dg_dt_u64 t0;
    double ms_typed;
    double ms_view;
    double ms_stdio_fields;
    double ms_stdio_block;
    double acc_typed;
    double acc_view;
    double acc_stdio_fields;
    double acc_stdio_block;
    int ok;

    printf("\n=== Part 3: Binary Telemetry Benchmark (%lu x 32-byte records) ===\n",
           DGFM_BENCH_RECS);

    fp = fopen(DGFM_TMP_BENCH, "wb");
    if (fp == NULL) {
        printf("ERROR: cannot create benchmark binary file\n");
        return -1;
    }

    for (i = 0; i < DGFM_BENCH_RECS; i++) {
        put_le64(fp, 0UL, (dg_u32)i);
        put_le_double(fp, 13.0 + (double)(i % 1000UL) * 0.001);
        put_le_double(fp, 100.0 + (double)(i % 500UL) * 0.001);
        put_le_float(fp, 34000.0f + (float)(i % 100UL));
        put_le32(fp, (dg_u32)(i & 0xFFFFUL));
    }
    fclose(fp);

    fm = dg_mopen(DGFM_TMP_BENCH);
    if (fm == NULL) {
        (void)remove(DGFM_TMP_BENCH);
        return -1;
    }
    dg_mset_endian(fm, DG_FM_ENDIAN_LE);
    total_bytes = dg_msize(fm);
    mb = (double)total_bytes / (1024.0 * 1024.0);

    /* Pass 1: dg_filemap typed readers (dg_mget8/double/float/4) */
    dg_mrewind(fm);
    acc_typed = 0.0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGFM_BENCH_RECS; i++) {
        dg_u64 seq;
        double lat;
        double lon;
        float alt;
        dg_u32 flg;
        if (dg_mget8(fm, &seq) != 0 ||
            dg_mgetdouble(fm, &lat) != 0 ||
            dg_mgetdouble(fm, &lon) != 0 ||
            dg_mgetfloat(fm, &alt) != 0 ||
            dg_mget4(fm, &flg) != 0) {
            break;
        }
        acc_typed += lat + lon + (double)alt + (double)(unsigned long)(seq & 0xFFUL) + (double)flg;
    }
    ms_typed = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* Pass 2: dg_filemap zero-copy dg_mview(fm, 32) */
    dg_mrewind(fm);
    acc_view = 0.0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGFM_BENCH_RECS; i++) {
        const unsigned char *rec;
        double lat;
        double lon;
        float alt;
        dg_u32 flg;
        rec = (const unsigned char *)dg_mview(fm, 32);
        if (rec == NULL) {
            break;
        }
        memcpy(&lat, rec + 8, 8);
        memcpy(&lon, rec + 16, 8);
        memcpy(&alt, rec + 24, 4);
        memcpy(&flg, rec + 28, 4);
        acc_view += lat + lon + (double)alt + (double)(unsigned long)rec[0] + (double)flg;
    }
    ms_view = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    dg_mclose(fm);

    /* Pass 3: stdio per-field fread() baseline */
    fp = fopen(DGFM_TMP_BENCH, "rb");
    if (fp == NULL) {
        (void)remove(DGFM_TMP_BENCH);
        return -1;
    }
    acc_stdio_fields = 0.0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGFM_BENCH_RECS; i++) {
        dg_u64 seq;
        double lat;
        double lon;
        float alt;
        dg_u32 flg;
        if (fread(&seq, 8, 1, fp) != 1 ||
            fread(&lat, 8, 1, fp) != 1 ||
            fread(&lon, 8, 1, fp) != 1 ||
            fread(&alt, 4, 1, fp) != 1 ||
            fread(&flg, 4, 1, fp) != 1) {
            break;
        }
        acc_stdio_fields += lat + lon + (double)alt + (double)(unsigned long)(seq & 0xFFUL) + (double)flg;
    }
    ms_stdio_fields = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* Pass 4: stdio 32-byte block fread() baseline */
    rewind(fp);
    acc_stdio_block = 0.0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGFM_BENCH_RECS; i++) {
        unsigned char rec[32];
        double lat;
        double lon;
        float alt;
        dg_u32 flg;
        if (fread(rec, 32, 1, fp) != 1) {
            break;
        }
        memcpy(&lat, rec + 8, 8);
        memcpy(&lon, rec + 16, 8);
        memcpy(&alt, rec + 24, 4);
        memcpy(&flg, rec + 28, 4);
        acc_stdio_block += lat + lon + (double)alt + (double)(unsigned long)rec[0] + (double)flg;
    }
    ms_stdio_block = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    fclose(fp);
    (void)remove(DGFM_TMP_BENCH);

    ok = (fabs(acc_typed - acc_stdio_fields) < 1e-3);
    if (!host_is_big_endian()) {
        if (fabs(acc_typed - acc_view) > 1e-3 || fabs(acc_typed - acc_stdio_block) > 1e-3) {
            ok = 0;
        }
    }

    printf("Dataset: %lu records (%.2f MB, checksum match=%s)\n",
           DGFM_BENCH_RECS, mb, ok ? "OK" : "FAIL");
    printf("  1. dg_mview(32) [zero-copy]  : %7.3f ms | %10.0f rec/s | %7.2f MB/s\n",
           ms_view,
           (ms_view > 0.0) ? ((double)DGFM_BENCH_RECS * 1000.0 / ms_view) : 0.0,
           (ms_view > 0.0) ? (mb * 1000.0 / ms_view) : 0.0);
    printf("  2. dg_mget*() [typed fields] : %7.3f ms | %10.0f rec/s | %7.2f MB/s\n",
           ms_typed,
           (ms_typed > 0.0) ? ((double)DGFM_BENCH_RECS * 1000.0 / ms_typed) : 0.0,
           (ms_typed > 0.0) ? (mb * 1000.0 / ms_typed) : 0.0);
    printf("  3. stdio fread() [32B block] : %7.3f ms | %10.0f rec/s | %7.2f MB/s\n",
           ms_stdio_block,
           (ms_stdio_block > 0.0) ? ((double)DGFM_BENCH_RECS * 1000.0 / ms_stdio_block) : 0.0,
           (ms_stdio_block > 0.0) ? (mb * 1000.0 / ms_stdio_block) : 0.0);
    printf("  4. stdio fread() [5 fields]  : %7.3f ms | %10.0f rec/s | %7.2f MB/s\n",
           ms_stdio_fields,
           (ms_stdio_fields > 0.0) ? ((double)DGFM_BENCH_RECS * 1000.0 / ms_stdio_fields) : 0.0,
           (ms_stdio_fields > 0.0) ? (mb * 1000.0 / ms_stdio_fields) : 0.0);
    if (ms_typed > 0.0 && ms_view > 0.0) {
        printf("  Speedup vs stdio per-field fread(): dg_mget=%.1fx, dg_mview=%.1fx\n",
               ms_stdio_fields / ms_typed, ms_stdio_fields / ms_view);
    }

    return ok ? 0 : -1;
}

int dgfilemap_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    const char *cli_path;
    int rc;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    cli_path = (argc > 1 && argv != NULL && argv[1] != NULL && argv[1][0] != '\0')
               ? argv[1] : NULL;

    if (cli_path != NULL) {
        dgfm_inspect_cli(cli_path);
    }

    rc = 0;
    if (dgfm_part1_archive() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgfm_part2_seek_and_safety() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgfm_part3_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] dgfilemap_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dgfilemap_test(argc, argv);
}
#endif
