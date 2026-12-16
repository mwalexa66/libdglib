/*
 * Strict ANSI C89 unit, binary endianness, seek/skip bounds, Valgrind stress,
 * and throughput benchmark suite for dgfilemap.h / dgfilemap.c.
 */
#include "libdglib.h"
#include "dgfilemap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double dabs(double x)
{
    return (x < 0.0) ? -x : x;
}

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

static int write_disk_file(const char *path, const void *data, size_t len)
{
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        return -1;
    }
    if (len > 0 && fwrite(data, 1, len, fp) != len) {
        fclose(fp);
        return -1;
    }
    return (fclose(fp) == 0) ? 0 : -1;
}

static void test_empty_and_errors(void)
{
    const char *empty_path = "dgfilemap_empty.tmp";
    dg_filemap *fm;
    dg_u8 b = 0;
    dg_u16 u2 = 0;
    dg_u32 u4 = 0;
    dg_u64 u8 = 0;
    double d = 0.0;

    CHECK(dg_mopen(NULL) == NULL, "dg_mopen NULL");
    CHECK(dg_mopen("") == NULL, "dg_mopen empty path");
    CHECK(dg_mopen("dgfilemap_missing_99999.tmp") == NULL, "dg_mopen missing file");
    CHECK(dg_mopen_w(NULL) == NULL, "dg_mopen_w NULL");

    CHECK(write_disk_file(empty_path, "", 0) == 0, "create 0-byte file");
    fm = dg_mopen(empty_path);
    CHECK(fm != NULL && dg_msize(fm) == 0 && dg_mtell(fm) == 0 && dg_meof(fm) == 1,
          "0-byte file opens cleanly");
    if (fm != NULL) {
        CHECK(dg_mget1(fm, &b) == -1 && dg_mget2(fm, &u2) == -1 &&
              dg_mget4(fm, &u4) == -1 && dg_mget8(fm, &u8) == -1 &&
              dg_mgetdouble(fm, &d) == -1, "all gets fail cleanly on 0-byte file");
        CHECK(dg_mskip(fm, 1) == -1 && dg_mskip(fm, 0) == 0, "mskip 0 ok, 1 fails");
        CHECK(dg_mseek(fm, 0, SEEK_SET) == 0 && dg_mseek(fm, 1, SEEK_SET) == -1,
              "mseek 0 ok, 1 fails");
        dg_mclose(fm);
    }
    (void)remove(empty_path);
}

static void test_binary_le_be_floats_and_strings(void)
{
    const char *path = "dgfilemap_bin.tmp";
    const wchar_t *wpath = L"dgfilemap_bin.tmp";
    /* Deliberately start multi-byte fields at ODD (unaligned) offsets! */
    const unsigned char payload[] = {
        /* [0] 1-byte u8 = 0xAB */
        0xABU,
        /* [1..2] LE u16 = 0x1234 */
        0x34U, 0x12U,
        /* [3..6] LE u32 = 0x89ABCDEF */
        0xEFU, 0xCDU, 0xABU, 0x89U,
        /* [7..14] LE u64 = 0x0123456789ABCDEF */
        0xEFU, 0xCDU, 0xABU, 0x89U, 0x67U, 0x45U, 0x23U, 0x01U,
        /* [15..18] LE IEEE-754 float 3.5f = 0x40600000 */
        0x00U, 0x00U, 0x60U, 0x40U,
        /* [19..26] LE IEEE-754 double -12.25 = 0xC028800000000000 */
        0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x80U, 0x28U, 0xC0U,
        /* [27..30] 4 padding bytes to skip */
        0xDEU, 0xADU, 0xBEU, 0xEFU,
        /* [31..32] BE u16 = 0xCAFE */
        0xCAU, 0xFEU,
        /* [33..36] BE u32 = 0x11223344 */
        0x11U, 0x22U, 0x33U, 0x44U,
        /* [37..44] BE u64 = 0xFEDCBA9876543210 */
        0xFEU, 0xDCU, 0xBAU, 0x98U, 0x76U, 0x54U, 0x32U, 0x10U,
        /* [45..52] BE IEEE-754 double 6.25 = 0x4019000000000000 */
        0x40U, 0x19U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
        /* [53..58] NUL-terminated C string "hello\0" */
        'h', 'e', 'l', 'l', 'o', 0x00U,
        /* [59..61] Unterminated trailing bytes "END" */
        'E', 'N', 'D'
    };
    dg_filemap *fm;
    dg_u8 u1 = 0, pk = 0;
    dg_u16 u2 = 0;
    dg_u32 u4 = 0;
    dg_u64 u8 = 0;
    dg_u64 expected_le8;
    dg_u64 expected_be8;
    float flt = 0.0f;
    double dbl = 0.0;
    const char *cstr;
    const void *view;
    size_t clen = 0;
    char rbuf[8];

    expected_le8 = ((((dg_u64)0x01234567UL) << 16) << 16) | (dg_u64)0x89ABCDEFUL;
    expected_be8 = ((((dg_u64)0xFEDCBA98UL) << 16) << 16) | (dg_u64)0x76543210UL;

    CHECK(write_disk_file(path, payload, sizeof(payload)) == 0, "write binary test file");

    fm = dg_mopen(path);
    CHECK(fm != NULL && dg_msize(fm) == sizeof(payload), "dg_mopen binary file");
    if (fm != NULL) {
        dg_mset_endian(fm, DG_FM_ENDIAN_LE);
        CHECK(dg_mget_endian(fm) == DG_FM_ENDIAN_LE, "endian LE set");

        /* Peek & unaligned LE reads */
        CHECK(dg_mpeek1(fm, &pk) == 0 && pk == 0xABU && dg_mtell(fm) == 0, "mpeek1 no advance");
        CHECK(dg_mget1(fm, &u1) == 0 && u1 == 0xABU, "mget1");
        CHECK(dg_mget2(fm, &u2) == 0 && u2 == 0x1234U, "mget2 LE unaligned");
        CHECK(dg_mget4(fm, &u4) == 0 && u4 == 0x89ABCDEFUL, "mget4 LE unaligned");
        CHECK(dg_mget8(fm, &u8) == 0 && u8 == expected_le8, "mget8 LE unaligned");
        CHECK(dg_mgetfloat(fm, &flt) == 0 && dabs((double)flt - 3.5) < 1e-6, "mgetfloat LE");
        CHECK(dg_mgetdouble(fm, &dbl) == 0 && dabs(dbl - (-12.25)) < 1e-12, "mgetdouble LE");

        /* Skip 4 padding bytes */
        CHECK(dg_mtell(fm) == 27 && dg_mskip(fm, 4) == 0 && dg_mtell(fm) == 31, "mskip 4 bytes");

        /* Switch to Big Endian mid-stream */
        dg_mset_endian(fm, DG_FM_ENDIAN_BE);
        CHECK(dg_mget2(fm, &u2) == 0 && u2 == 0xCAFEU, "mget2 BE unaligned");
        CHECK(dg_mget4(fm, &u4) == 0 && u4 == 0x11223344UL, "mget4 BE unaligned");
        CHECK(dg_mget8(fm, &u8) == 0 && u8 == expected_be8, "mget8 BE unaligned");
        CHECK(dg_mgetdouble(fm, &dbl) == 0 && dabs(dbl - 6.25) < 1e-12, "mgetdouble BE");

        /* Zero-copy NUL-terminated C string */
        cstr = dg_mgetcstr(fm, &clen);
        CHECK(cstr != NULL && clen == 5 && strcmp(cstr, "hello") == 0 && dg_mtell(fm) == 59,
              "mgetcstr zero-copy");

        /* Unterminated tail must NOT over-read */
        CHECK(dg_mgetcstr(fm, &clen) == NULL && dg_mtell(fm) == 59,
              "mgetcstr rejects unterminated tail safely");

        /* Short-read atomicity: only 3 bytes ("END") left */
        CHECK(dg_mget4(fm, &u4) == -1 && dg_mtell(fm) == 59, "mget4 fails atomically at 3 rem");
        CHECK(dg_mget8(fm, &u8) == -1 && dg_mtell(fm) == 59, "mget8 fails atomically at 3 rem");
        CHECK(dg_mgetdouble(fm, &dbl) == -1 && dg_mtell(fm) == 59, "mgetdouble fails atomically");
        CHECK(dg_mread_exact(fm, rbuf, 4) == -1 && dg_mtell(fm) == 59, "mread_exact atomic fail");
        CHECK(dg_mskip(fm, 4) == -1 && dg_mskip(fm, (size_t)-1) == -1 && dg_mtell(fm) == 59,
              "mskip overflow/OOB rejected");

        /* Clamped dg_mread reads remaining 3 bytes */
        CHECK(dg_mread(fm, rbuf, 8) == 3 && memcmp(rbuf, "END", 3) == 0 && dg_meof(fm) == 1,
              "mread clamps to 3 remaining bytes");

        /* Seek tests (SEEK_SET, SEEK_CUR, SEEK_END, out-of-bounds, INT64_MIN) */
        CHECK(dg_mseek(fm, -3, SEEK_END) == 0 && dg_mtell(fm) == 59, "mseek -3 SEEK_END");
        CHECK(dg_mseek(fm, -6, SEEK_CUR) == 0 && dg_mtell(fm) == 53, "mseek -6 SEEK_CUR");
        CHECK(dg_mseek(fm, -1, SEEK_SET) == -1 && dg_mtell(fm) == 53, "mseek negative SEEK_SET fail");
        CHECK(dg_mseek(fm, (dg_s64)sizeof(payload) + 1, SEEK_SET) == -1 && dg_mtell(fm) == 53,
              "mseek past EOF fail");
        {
            dg_s64 min_s64 = (dg_s64)((((dg_u64)1) << 31 << 31) << 1);
            CHECK(dg_mseek(fm, min_s64, SEEK_CUR) == -1 && dg_mtell(fm) == 53,
                  "mseek INT64_MIN safe rejection");
        }

        /* Zero-copy view */
        view = dg_mview(fm, 6);
        CHECK(view != NULL && memcmp(view, "hello", 6) == 0 && dg_mtell(fm) == 59, "mview 6 bytes");
        CHECK(dg_mview(fm, 4) == NULL && dg_mtell(fm) == 59, "mview OOB returns NULL");

        dg_mclose(fm);
    }

    /* Wide path open (CreateFileW on Win32 / UTF-8 on POSIX) */
    fm = dg_mopen_w(wpath);
    CHECK(fm != NULL && dg_msize(fm) == sizeof(payload), "dg_mopen_w succeeds");
    if (fm != NULL) {
        CHECK(dg_mread_exact(fm, rbuf, 3) == 0 && (unsigned char)rbuf[0] == 0xABU,
              "mread_exact on wide-opened file");
        dg_mclose(fm);
    }

    (void)remove(path);
}

static void test_mem_wrapper_and_benchmark(void)
{
    const char *path = "dgfilemap_bench.tmp";
    const size_t nrecs = 1000000;
    dg_u64 *arr;
    dg_u64 expected_sum = 0;
    dg_u64 got_sum = 0;
    dg_u64 v = 0;
    dg_filemap *fm;
    size_t i;
    clock_t t0, t1;
    double ms;

    /* Quick dg_mopen_mem check */
    {
        const unsigned char mem[] = { 0x01U, 0x02U, 0x03U, 0x04U };
        dg_u32 m4 = 0;
        fm = dg_mopen_mem(mem, sizeof(mem));
        CHECK(fm != NULL && dg_mdata(fm) == mem && dg_mptr(fm) == mem, "dg_mopen_mem");
        if (fm != NULL) {
            dg_mset_endian(fm, DG_FM_ENDIAN_BE);
            CHECK(dg_mget4(fm, &m4) == 0 && m4 == 0x01020304UL && dg_mptr(fm) == NULL,
                  "dg_mopen_mem BE mget4");
            dg_mrewind(fm);
            CHECK(dg_mtell(fm) == 0 && dg_mremaining(fm) == 4, "mrewind + mremaining");
            dg_mclose(fm);
        }
    }

    /* 8 MB disk benchmark: 1,000,000 x dg_u64 reads via dg_mget8 */
    arr = (dg_u64 *)malloc(nrecs * sizeof(dg_u64));
    CHECK(arr != NULL, "alloc 8MB bench array");
    if (arr == NULL) {
        return;
    }
    for (i = 0; i < nrecs; i++) {
        arr[i] = (dg_u64)(i + 1);
        expected_sum += arr[i];
    }

    CHECK(write_disk_file(path, arr, nrecs * sizeof(dg_u64)) == 0, "write 8MB binary file");
    free(arr);

    fm = dg_mopen(path);
    CHECK(fm != NULL && dg_msize(fm) == nrecs * sizeof(dg_u64), "map 8MB binary file");
    if (fm != NULL) {
        t0 = clock();
        for (i = 0; i < nrecs; i++) {
            if (dg_mget8(fm, &v) != 0) {
                break;
            }
            got_sum += v;
        }
        t1 = clock();
        ms = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
        CHECK(i == nrecs && got_sum == expected_sum && dg_meof(fm) == 1,
              "1,000,000 dg_mget8 exact checksum");
        printf("Benchmark (1,000,000 x dg_mget8, 8.0 MB mmap): %.1f ms\n", ms);
        dg_mclose(fm);
    }

    (void)remove(path);
}

int main(void)
{
    test_empty_and_errors();
    test_binary_le_be_floats_and_strings();
    test_mem_wrapper_and_benchmark();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
