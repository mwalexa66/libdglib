/*
 * Strict ANSI C89 unit, regression, leak, and benchmark test suite for cconv.c
 */
#include "libdglib.h"
#include "cconv.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* =========================================================================
 * Custom allocation tracker (compiled into cconv.c when -DTRACK_LEAKS)
 * ========================================================================= */
static size_t g_live_allocs = 0;
static size_t g_total_allocs = 0;

void *test_cconv_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (p != NULL) {
        g_live_allocs++;
        g_total_allocs++;
    }
    return p;
}

void test_cconv_free(void *ptr)
{
    if (ptr != NULL) {
        if (g_live_allocs == 0) {
            fprintf(stderr, "FATAL: double free detected!\n");
            exit(2);
        }
        g_live_allocs--;
    }
    free(ptr);
}

/* =========================================================================
 * Minimal sbuf implementation matching user's sbuf.h/sbuf.c semantics
 * (slab-pooled up to SBUF_POOL_BUF_SIZE=256, heap promotion beyond)
 * ========================================================================= */
int sbuf_reserve(sbuf *sb, size_t additional)
{
    size_t needed;
    size_t new_cap;
    char *p;

    if (sb == NULL) {
        return -1;
    }
    if (sb->len >= ((size_t)-1) - 1 || additional > ((size_t)-1) - 1 - sb->len) {
        return -1;
    }
    needed = sb->len + additional + 1;
    if (needed <= sb->capacity) {
        return 0;
    }
    new_cap = sb->capacity << 1;
    if (new_cap < needed) {
        new_cap = needed;
    }
    if (sb->is_pooled) {
        p = (char *)malloc(new_cap);
        if (p == NULL) {
            return -1;
        }
        memcpy(p, sb->data, sb->len + 1);
        free(sb->data);
        sb->data = p;
        sb->capacity = new_cap;
        sb->is_pooled = 0;
    } else {
        p = (char *)realloc(sb->data, new_cap);
        if (p == NULL) {
            return -1;
        }
        sb->data = p;
        sb->capacity = new_cap;
    }
    return 0;
}

static void sbuf_test_init(sbuf *sb)
{
    sb->data = (char *)malloc(SBUF_POOL_BUF_SIZE);
    sb->data[0] = '\0';
    sb->len = 0;
    sb->capacity = SBUF_POOL_BUF_SIZE;
    sb->is_pooled = 1;
}

static void sbuf_test_free(sbuf *sb)
{
    free(sb->data);
    sb->data = NULL;
    sb->len = 0;
    sb->capacity = 0;
    sb->is_pooled = 0;
}

/* =========================================================================
 * Test assertion harness
 * ========================================================================= */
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

static void test_parse_names(void)
{
    CHECK(dg_cconv_parse_name("UTF-8") == CCONV_UTF8, "parse UTF-8");
    CHECK(dg_cconv_parse_name("  utf_8 ") == CCONV_UTF8, "parse utf_8");
    CHECK(dg_cconv_parse_name("Windows-1252") == CCONV_CP1252, "parse Windows-1252");
    CHECK(dg_cconv_parse_name("ANSI") == CCONV_CP1252, "parse ANSI");
    CHECK(dg_cconv_parse_name("windows-1258") == CCONV_CP1258, "parse Windows-1258");
    CHECK(dg_cconv_parse_name("CP874") == CCONV_CP874, "parse CP874");
    CHECK(dg_cconv_parse_name("TIS-620") == CCONV_ISO_8859_11, "parse TIS-620");
    CHECK(dg_cconv_parse_name("ISO_8859-11") == CCONV_ISO_8859_11, "parse ISO-8859-11");
    CHECK(dg_cconv_parse_name("ISO-8859-7") == CCONV_ISO_8859_7, "parse ISO-8859-7");
    CHECK(dg_cconv_parse_name("latin-9") == CCONV_ISO_8859_15, "parse latin-9");
    CHECK(dg_cconv_parse_name("KOI8-R") == CCONV_KOI8_R, "parse KOI8-R");
    CHECK(dg_cconv_parse_name("koi8u") == CCONV_KOI8_U, "parse KOI8-U");
    CHECK(dg_cconv_parse_name("Macintosh") == CCONV_MACROMAN, "parse Macintosh");
    CHECK(dg_cconv_parse_name("IBM866") == CCONV_CP866, "parse IBM866");
    CHECK(dg_cconv_parse_name("UCS-4LE") == CCONV_UTF32LE, "parse UCS-4LE");
    CHECK(dg_cconv_parse_name("UCS2BE") == CCONV_UCS2BE, "parse UCS2BE");
    CHECK(dg_cconv_parse_name("") == CCONV_UNKNOWN, "parse empty");
    CHECK(dg_cconv_parse_name(NULL) == CCONV_UNKNOWN, "parse NULL");
    CHECK(dg_cconv_parse_name("nonexistent-charset") == CCONV_UNKNOWN, "parse unknown");
    CHECK(dg_cconv_parse_name("way-too-long-charset-name-exceeding-32-chars") == CCONV_UNKNOWN, "parse too long");
    CHECK(strcmp(dg_cconv_encoding_name(CCONV_KOI8_U), "KOI8-U") == 0, "encoding_name KOI8-U");
    CHECK(strcmp(dg_cconv_encoding_name(CCONV_UNKNOWN), "UNKNOWN") == 0, "encoding_name UNKNOWN");
    CHECK(dg_cconv_nul_width(CCONV_UTF8) == 1, "nul_width UTF8");
    CHECK(dg_cconv_nul_width(CCONV_UTF16BE) == 2, "nul_width UTF16BE");
    CHECK(dg_cconv_nul_width(CCONV_UCS2) == 2, "nul_width UCS2");
    CHECK(dg_cconv_nul_width(CCONV_UTF32LE) == 4, "nul_width UTF32LE");
    CHECK(dg_cconv_nul_width(CCONV_UNKNOWN) == 0, "nul_width UNKNOWN");
}

static void test_all_single_byte_roundtrips(void)
{
    static const cconv_encoding sb_encs[] = {
        CCONV_ASCII,
        CCONV_ISO_8859_1, CCONV_ISO_8859_2, CCONV_ISO_8859_3, CCONV_ISO_8859_4,
        CCONV_ISO_8859_5, CCONV_ISO_8859_6, CCONV_ISO_8859_7, CCONV_ISO_8859_8,
        CCONV_ISO_8859_9, CCONV_ISO_8859_11, CCONV_ISO_8859_13, CCONV_ISO_8859_15,
        CCONV_CP1250, CCONV_CP1251, CCONV_CP1252, CCONV_CP1253, CCONV_CP1254,
        CCONV_CP1255, CCONV_CP1256, CCONV_CP1257, CCONV_CP1258, CCONV_CP874,
        CCONV_CP437, CCONV_CP850, CCONV_CP852, CCONV_CP866,
        CCONV_KOI8_R, CCONV_KOI8_U, CCONV_MACROMAN
    };
    size_t e;
    unsigned int b;

    for (e = 0; e < sizeof(sb_encs) / sizeof(sb_encs[0]); e++) {
        cconv_encoding enc = sb_encs[e];
        const char *ename = dg_cconv_encoding_name(enc);
        int all_ok = 1;

        /* Canonical name must round-trip through parse_name */
        if (dg_cconv_parse_name(ename) != enc) {
            fprintf(stderr, "parse_name(%s) mismatch!\n", ename);
            all_ok = 0;
        }

        for (b = 0; b < 256; b++) {
            unsigned char src_b = (unsigned char)b;
            unsigned long cp = 0;
            size_t consumed = 0;
            int rc = dg_cconv_decode_cp(enc, &src_b, 1, &cp, &consumed);

            if (b < 0x80U) {
                if (rc != CCONV_OK || cp != (unsigned long)b || consumed != 1) {
                    all_ok = 0;
                    break;
                }
            }
            if (rc == CCONV_OK) {
                unsigned char out_b = 0;
                size_t written = 0;
                int erc = dg_cconv_encode_cp(enc, cp, &out_b, 1, &written);
                /* Reverse lookup must succeed and decode back to the identical cp */
                if (erc != CCONV_OK || written != 1) {
                    fprintf(stderr, "rev encode fail %s byte 0x%02X -> U+%04lX\n",
                            ename, b, cp);
                    all_ok = 0;
                    break;
                } else {
                    unsigned long cp2 = 0;
                    size_t cons2 = 0;
                    int drc2 = dg_cconv_decode_cp(enc, &out_b, 1, &cp2, &cons2);
                    if (drc2 != CCONV_OK || cp2 != cp) {
                        fprintf(stderr, "roundtrip cp mismatch %s 0x%02X -> U+%04lX -> 0x%02X -> U+%04lX\n",
                                ename, b, cp, (unsigned int)out_b, cp2);
                        all_ok = 0;
                        break;
                    }
                }
            } else if (rc != CCONV_ERR_INVALID_SEQ) {
                all_ok = 0;
                break;
            }
        }
        CHECK(all_ok, ename);
    }
}

static void test_unicode_and_regressions(void)
{
    /* UTF-8 string with ASCII + 2-byte (é) + 3-byte (€) + 4-byte (😀 U+1F600) */
    const unsigned char utf8_mix[] = {
        'H', 'i', ' ',
        0xC3U, 0xA9U,                   /* U+00E9 */
        0xE2U, 0x82U, 0xACU,            /* U+20AC */
        0xF0U, 0x9FU, 0x98U, 0x80U      /* U+1F600 */
    };
    dg_cconv_u16 *u16;
    dg_cconv_u32 *u32;
    char *back;
    size_t units = 0;
    size_t len = 0;
    size_t out_bytes = 0;
    int rc;

    /* 1. UTF-8 -> UTF-16 -> UTF-8 */
    u16 = dg_utf8_toutf16((const char *)utf8_mix, sizeof(utf8_mix), &units, CCONV_STRICT);
    CHECK(u16 != NULL && units == 7, "utf8_toutf16 length (3 ASCII + 2 BMP + 2 surrogate)");
    if (u16 != NULL) {
        CHECK(u16[3] == 0x00E9U && u16[4] == 0x20ACU &&
              u16[5] == 0xD83DU && u16[6] == 0xDE00U && u16[7] == 0,
              "utf8_toutf16 code units + NUL");
        back = dg_utf16_toutf8(u16, DG_CCONV_NT, &len, CCONV_STRICT);
        CHECK(back != NULL && len == sizeof(utf8_mix) &&
              memcmp(back, utf8_mix, sizeof(utf8_mix)) == 0,
              "utf16_toutf8 NT roundtrip");
        dg_cconv_free(back);
        dg_cconv_free(u16);
    }

    /* 2. Regression #1: UTF-32 exact 4-byte units on 32/64-bit */
    CHECK(sizeof(dg_cconv_u32) == 4, "sizeof(dg_cconv_u32) == 4");
    u32 = dg_utf8_toutf32((const char *)utf8_mix, sizeof(utf8_mix), &units, CCONV_STRICT);
    CHECK(u32 != NULL && units == 6, "utf8_toutf32 count");
    if (u32 != NULL) {
        CHECK(u32[0] == 'H' && u32[3] == 0x00E9UL && u32[4] == 0x20ACUL &&
              u32[5] == 0x1F600UL && u32[6] == 0,
              "utf8_toutf32 exact values + NUL");
        back = dg_utf32_toutf8(u32, DG_CCONV_NT, &len, CCONV_STRICT);
        CHECK(back != NULL && len == sizeof(utf8_mix) &&
              memcmp(back, utf8_mix, sizeof(utf8_mix)) == 0,
              "utf32_toutf8 NT roundtrip");
        dg_cconv_free(back);
        dg_cconv_free(u32);
    }

    /* 3. Regression #2: BUFFER_SMALL + CCONV_REPLACE + unmappable char undercount fix */
    {
        /* UTF-8: "A" + U+1F600 (unmappable in UCS-2LE and CP1252) + "B" */
        const unsigned char src[] = { 'A', 0xF0U, 0x9FU, 0x98U, 0x80U, 'B' };
        unsigned char tiny[3]; /* holds "A" (2 bytes) in UCS-2LE, too small for U+FFFD (2 bytes) */
        size_t need_ucs2 = 0;
        size_t need_cp1252 = 0;

        /* UCS-2LE expected: 'A'(2) + U+FFFD(2) + 'B'(2) = 6 bytes */
        rc = dg_cconv_convert(CCONV_UTF8, src, sizeof(src),
                              CCONV_UCS2LE, tiny, sizeof(tiny),
                              &need_ucs2, CCONV_REPLACE);
        CHECK(rc == CCONV_ERR_BUFFER_SMALL && need_ucs2 == 6,
              "Regression: BUFFER_SMALL + REPLACE + unmappable UCS2LE exact count");

        /* CP1252 expected: 'A'(1) + '?'(1) + 'B'(1) = 3 bytes with cap=1 */
        rc = dg_cconv_convert(CCONV_UTF8, src, sizeof(src),
                              CCONV_CP1252, tiny, 1,
                              &need_cp1252, CCONV_REPLACE);
        CHECK(rc == CCONV_ERR_BUFFER_SMALL && need_cp1252 == 3,
              "Regression: BUFFER_SMALL + REPLACE + unmappable CP1252 exact count");
    }

    /* 4. Regression #3: CCONV_SKIP_BOM for UCS2LE/UCS2BE AND UTF16LE starting with BOM+NUL */
    {
        const unsigned char ucs2le_bom[] = { 0xFFU, 0xFEU, 'O', 0x00U, 'K', 0x00U };
        const unsigned char ucs2be_bom[] = { 0xFEU, 0xFFU, 0x00U, 'O', 0x00U, 'K' };
        const unsigned char utf16le_bom_nul[] = { 0xFFU, 0xFEU, 0x00U, 0x00U, 'X', 0x00U };
        unsigned char dst[16];

        rc = dg_cconv_convert(CCONV_UCS2LE, ucs2le_bom, sizeof(ucs2le_bom),
                              CCONV_UTF8, dst, sizeof(dst), &out_bytes, CCONV_SKIP_BOM);
        CHECK(rc == CCONV_OK && out_bytes == 2 && memcmp(dst, "OK", 2) == 0,
              "Regression: CCONV_SKIP_BOM on UCS2LE");

        rc = dg_cconv_convert(CCONV_UCS2BE, ucs2be_bom, sizeof(ucs2be_bom),
                              CCONV_UTF8, dst, sizeof(dst), &out_bytes, CCONV_SKIP_BOM);
        CHECK(rc == CCONV_OK && out_bytes == 2 && memcmp(dst, "OK", 2) == 0,
              "Regression: CCONV_SKIP_BOM on UCS2BE");

        rc = dg_cconv_convert(CCONV_UTF16LE, utf16le_bom_nul, sizeof(utf16le_bom_nul),
                              CCONV_UTF8, dst, sizeof(dst), &out_bytes, CCONV_SKIP_BOM);
        CHECK(rc == CCONV_OK && out_bytes == 2 && dst[0] == 0x00U && dst[1] == 'X',
              "Regression: CCONV_SKIP_BOM on UTF16LE BOM followed by NUL");
    }

    /* 5. Regression #4: write_bom(UNKNOWN) and WRITE_BOM with dst!=NULL, dst_cap==0 */
    {
        unsigned char dummy[4];
        size_t bw = 99;
        rc = dg_cconv_write_bom(CCONV_UNKNOWN, dummy, sizeof(dummy), &bw);
        CHECK(rc == CCONV_ERR_INVALID && bw == 0, "write_bom UNKNOWN returns ERR_INVALID");

        rc = dg_cconv_convert(CCONV_UTF8, "", 0, CCONV_UTF8, dummy, 0, &out_bytes, CCONV_WRITE_BOM);
        CHECK(rc == CCONV_ERR_BUFFER_SMALL && out_bytes == 3,
              "WRITE_BOM empty src with dst!=NULL cap==0 returns BUFFER_SMALL");
    }

    /* 6. Overlap rejection */
    {
        unsigned char buf[16] = "hello world";
        rc = dg_cconv_convert(CCONV_UTF8, buf, 5, CCONV_UTF8, buf + 2, 10, &out_bytes, CCONV_STRICT);
        CHECK(rc == CCONV_ERR_INVALID, "overlapping src/dst rejected");
    }

    /* 7. Malformed / truncated / overlong UTF-8 validation */
    {
        const unsigned char overlong[] = { 0xC0U, 0xAFU };
        const unsigned char surrog_utf8[] = { 0xEDU, 0xA0U, 0x80U };
        const unsigned char trunc_utf8[] = { 'a', 'b', 0xE2U, 0x82U };
        size_t cp_cnt = 0;
        size_t err_off = 0;

        rc = dg_cconv_validate(CCONV_UTF8, overlong, sizeof(overlong), &cp_cnt, &err_off);
        CHECK(rc == CCONV_ERR_INVALID_SEQ && err_off == 0, "reject overlong UTF-8");

        rc = dg_cconv_validate(CCONV_UTF8, surrog_utf8, sizeof(surrog_utf8), &cp_cnt, &err_off);
        CHECK(rc == CCONV_ERR_INVALID_SEQ && err_off == 0, "reject surrogate in UTF-8");

        rc = dg_cconv_validate(CCONV_UTF8, trunc_utf8, sizeof(trunc_utf8), &cp_cnt, &err_off);
        CHECK(rc == CCONV_ERR_TRUNCATED && cp_cnt == 2 && err_off == 2,
              "detect truncated UTF-8 at offset 2");
    }

    /* 8. sbuf integration (slab boundary, promotion, UTF-16/32 NUL, aliasing guard) */
    {
        sbuf sb;
        char blk255[255];

        sbuf_test_init(&sb);

        rc = dg_cconv_to_sbuf(CCONV_UTF8, "Hello ", 6, CCONV_UTF8, &sb, CCONV_STRICT);
        CHECK(rc == CCONV_OK && sb.len == 6 && sb.is_pooled == 1, "sbuf append 1 stays pooled");
        rc = dg_cconv_to_sbuf(CCONV_CP1252, "\x80\xE9", 2, CCONV_UTF8, &sb, CCONV_STRICT);
        CHECK(rc == CCONV_OK && sb.len == 11 &&
              memcmp(sb.data, "Hello \xE2\x82\xAC\xC3\xA9", 11) == 0 &&
              sb.data[11] == '\0' && sb.is_pooled == 1,
              "sbuf append CP1252 -> UTF-8 (Euro + e-acute)");

        /* Aliasing src inside out->data must be cleanly rejected before reserve */
        rc = dg_cconv_to_sbuf(CCONV_UTF8, sb.data, sb.len, CCONV_UTF8, &sb, CCONV_STRICT);
        CHECK(rc == CCONV_ERR_INVALID, "sbuf self-aliasing rejected");
        sbuf_test_free(&sb);

        /* Exact 255-byte payload stays in SBUF_POOL_BUF_SIZE (256) slab without heap promotion */
        sbuf_test_init(&sb);
        memset(blk255, 'A', sizeof(blk255));
        rc = dg_cconv_to_sbuf(CCONV_ASCII, blk255, sizeof(blk255), CCONV_UTF8, &sb, CCONV_STRICT);
        CHECK(rc == CCONV_OK && sb.len == 255 && sb.data[255] == '\0' && sb.is_pooled == 1,
              "sbuf 255-byte UTF-8 stays in 256-byte slab pool");
        /* Appending 1 more byte transparently promotes to heap */
        rc = dg_cconv_to_sbuf(CCONV_ASCII, "Z", 1, CCONV_UTF8, &sb, CCONV_STRICT);
        CHECK(rc == CCONV_OK && sb.len == 256 && sb.data[255] == 'Z' && sb.data[256] == '\0' &&
              sb.is_pooled == 0,
              "sbuf 256-byte UTF-8 transparently promotes to heap");
        sbuf_test_free(&sb);

        /* UTF-32 into sbuf gets full 4-byte NUL terminator */
        sbuf_test_init(&sb);
        rc = dg_cconv_to_sbuf(CCONV_ASCII, "AB", 2, CCONV_UTF32LE, &sb, CCONV_STRICT);
        CHECK(rc == CCONV_OK && sb.len == 8 &&
              sb.data[8] == '\0' && sb.data[9] == '\0' &&
              sb.data[10] == '\0' && sb.data[11] == '\0',
              "sbuf UTF-32LE writes full 4-byte NUL");
        sbuf_test_free(&sb);
    }

    /* 9. wchar_t bridge + overflow guard + ANSI shorthands */
    {
        wchar_t *ws;
        size_t wlen = 0;
        char *ansi;
        char *utf8_back;
        dg_cconv_u16 *a16;
        size_t a16_u = 0;

        ws = dg_utf8_towchar((const char *)utf8_mix, sizeof(utf8_mix), &wlen, CCONV_STRICT);
        CHECK(ws != NULL && wlen > 0, "dg_utf8_towchar");
        utf8_back = dg_wchar_toutf8(ws, DG_CCONV_NT, &len, CCONV_STRICT);
        CHECK(utf8_back != NULL && len == sizeof(utf8_mix) &&
              memcmp(utf8_back, utf8_mix, sizeof(utf8_mix)) == 0,
              "dg_wchar_toutf8 NT roundtrip");
        dg_cconv_free(utf8_back);
        dg_cconv_free(ws);

        /* Overflow check on wlen */
        utf8_back = dg_cconv_from_wchar_utf8((const wchar_t *)L"a", (size_t)-2, &len, CCONV_STRICT);
        CHECK(utf8_back == NULL && len == 0, "from_wchar_utf8 overflow rejected");

        /* ANSI shorthands: CP1252 <-> UTF-8 <-> UTF-16 */
        ansi = dg_utf8_toansi("Caf\xC3\xA9 \xE2\x82\xAC", DG_CCONV_NT, CCONV_CP1252, &len, CCONV_STRICT);
        CHECK(ansi != NULL && len == 6 &&
              (unsigned char)ansi[3] == 0xE9U && (unsigned char)ansi[5] == 0x80U,
              "dg_utf8_toansi CP1252");
        if (ansi != NULL) {
            utf8_back = dg_ansi_toutf8(ansi, DG_CCONV_NT, CCONV_CP1252, &len, CCONV_STRICT);
            CHECK(utf8_back != NULL && strcmp(utf8_back, "Caf\xC3\xA9 \xE2\x82\xAC") == 0,
                  "dg_ansi_toutf8 CP1252");
            a16 = dg_ansi_toutf16(ansi, DG_CCONV_NT, CCONV_CP1252, &a16_u, CCONV_STRICT);
            CHECK(a16 != NULL && a16_u == 6 && a16[5] == 0x20ACU, "dg_ansi_toutf16 CP1252");
            if (a16 != NULL) {
                char *ansi2 = dg_utf16_toansi(a16, DG_CCONV_NT, CCONV_CP1252, &len, CCONV_STRICT);
                CHECK(ansi2 != NULL && len == 6 && memcmp(ansi2, ansi, 6) == 0,
                      "dg_utf16_toansi CP1252");
                dg_cconv_free(ansi2);
                dg_cconv_free(a16);
            }
            dg_cconv_free(utf8_back);
            dg_cconv_free(ansi);
        }
    }
}

static void run_benchmark(void)
{
    const size_t sz = 100 * 1024;
    const int iters = 200;
    char *src;
    unsigned char *dst;
    size_t i;
    int iter;
    size_t out_bytes = 0;
    clock_t t0;
    clock_t t1;
    double ms;

    src = (char *)malloc(sz);
    dst = (unsigned char *)malloc(sz * 2 + 4);
    if (src == NULL || dst == NULL) {
        free(src);
        free(dst);
        return;
    }

    /* 90% ASCII + 10% CP1252 accented chars */
    for (i = 0; i < sz; i++) {
        src[i] = (i % 10 == 9) ? (char)0xE9 : (char)('a' + (i % 26));
    }

    t0 = clock();
    for (iter = 0; iter < iters; iter++) {
        (void)dg_cconv_convert(CCONV_CP1252, src, sz,
                               CCONV_UTF8, dst, sz * 2 + 4,
                               &out_bytes, CCONV_STRICT);
    }
    t1 = clock();
    ms = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
    printf("Benchmark (%d x 100KB CP1252->UTF8): %.1f ms (out=%lu bytes)\n",
           iters, ms, (unsigned long)out_bytes);

    t0 = clock();
    for (iter = 0; iter < iters; iter++) {
        (void)dg_cconv_convert(CCONV_UTF8, dst, out_bytes,
                               CCONV_CP1252, src, sz,
                               &i, CCONV_STRICT);
    }
    t1 = clock();
    ms = ((double)(t1 - t0) * 1000.0) / (double)CLOCKS_PER_SEC;
    printf("Benchmark (%d x ~110KB UTF8->CP1252): %.1f ms\n", iters, ms);

    free(src);
    free(dst);
}

int main(void)
{
    test_parse_names();
    test_all_single_byte_roundtrips();
    test_unicode_and_regressions();
    run_benchmark();

    printf("Passed: %d, Failed: %d, Live allocs: %lu (total: %lu)\n",
           g_pass, g_fail, (unsigned long)g_live_allocs, (unsigned long)g_total_allocs);

    return (g_fail == 0 && g_live_allocs == 0) ? 0 : 1;
}
