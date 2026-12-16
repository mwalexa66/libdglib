#include "config.h"

int cconv_test(void)
{
    /* Windows-1252 "Café — €100" (0xE9 = é, 0x97 = —, 0x80 = €) */
    const unsigned char cp1252_src[] = {
        'C', 'a', 'f', 0xE9, ' ', 0x97, ' ', 0x80, '1', '0', '0'
    };
    /* UTF-8 with BOM + supplementary emoji U+1F680 (🚀: F0 9F 9A 80) */
    const unsigned char utf8_bom_src[] = {
        0xEF, 0xBB, 0xBF, 'H', 'i', ' ', 0xF0, 0x9F, 0x9A, 0x80
    };

    sbuf *utf8_buf;
    unsigned short *u16;
    unsigned long *u32;
    wchar_t *wide;
    char *back_utf8;
    cconv_encoding detected;
    size_t bom_bytes;
    size_t units;
    size_t len;

    /* 1. Windows-1252 -> UTF-8 directly into an sbuf */
    utf8_buf = sbuf_init(64);
    if (cconv_to_sbuf(CCONV_CP1252, cp1252_src, sizeof(cp1252_src),
                      CCONV_UTF8, utf8_buf, CCONV_STRICT) == CCONV_OK) {
        printf("CP1252 -> UTF-8: %s (%lu bytes)\n",
               sbuf_cstr(utf8_buf), (unsigned long)sbuf_len(utf8_buf));
    }

    /* 2. UTF-8 -> UTF-16LE (surrogate pairs) & UTF-32LE (UCS-4) */
    if (cconv_detect_bom(utf8_bom_src, sizeof(utf8_bom_src),
                         &detected, &bom_bytes)) {
        printf("Detected BOM: %s (%lu bytes)\n",
               cconv_encoding_name(detected), (unsigned long)bom_bytes);
    }

    u16 = cconv_alloc_utf16(CCONV_UTF8, utf8_bom_src, sizeof(utf8_bom_src),
                            &units, CCONV_STRICT | CCONV_SKIP_BOM);
    if (u16 != NULL) {
        /* "Hi " (3 units) + 🚀 surrogate pair (2 units) = 5 UTF-16 code units */
        printf("UTF-16 units: %lu (hi=0x%04X, lo=0x%04X)\n",
               (unsigned long)units, (unsigned int)u16[3], (unsigned int)u16[4]);
        cconv_free(u16);
    }

    u32 = cconv_alloc_utf32(CCONV_UTF8, utf8_bom_src, sizeof(utf8_bom_src),
                            &units, CCONV_STRICT | CCONV_SKIP_BOM);
    if (u32 != NULL) {
        /* 4 scalar code points: 'H', 'i', ' ', U+0001F680 */
        printf("UTF-32 scalars: %lu (cp[3]=U+%06lX)\n",
               (unsigned long)units, u32[3]);
        cconv_free(u32);
    }

    /* 3. Cross-platform wchar_t bridge (Windows UTF-16 / Unix UTF-32) */
    wide = cconv_alloc_wchar(CCONV_CP1252, cp1252_src, sizeof(cp1252_src),
                             &units, CCONV_STRICT);
    if (wide != NULL) {
        back_utf8 = cconv_from_wchar_utf8(wide, units, &len, CCONV_STRICT);
        if (back_utf8 != NULL) {
            printf("Round-trip via wchar_t: %s\n", back_utf8);
            cconv_free(back_utf8);
        }
        cconv_free(wide);
    }

    sbuf_kill(utf8_buf);
    sbuf_pool_shutdown();
    return 0;
}