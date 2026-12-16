/**
 * @file cconv.h
 * @brief Portable ANSI C89 character encoding and code-page conversion module.
 *
 * Standalone, zero-dependency replacement for Win32
 * @c MultiByteToWideChar / @c WideCharToMultiByte and POSIX @c libiconv.
 * Supports Unicode transformation formats (UTF-8, UTF-16LE/BE/host,
 * UCS-2LE/BE/host, UTF-32LE/BE/host), 7-bit US-ASCII, ISO-8859-1 through
 * ISO-8859-15 (including Greek, Arabic, Hebrew, Turkish, Baltic, Thai/TIS-620),
 * Windows ANSI code pages (CP1250..CP1258, CP874), DOS/OEM code pages
 * (CP437, CP850, CP852, CP866), KOI8-R/KOI8-U, and MacRoman.
 *
 * All non-static symbols use the @c dg_ prefix and the @c EXPORT qualifier
 * from @c libdglib.h so the module links cleanly alongside @c dg_regexp into
 * static libraries or shared libraries / Windows DLLs.
 */

#ifndef CCONV_H
#define CCONV_H

#include "libdglib.h"
#include "sbuf.h"
#include <stddef.h>
#include <limits.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  include <stdint.h>
#endif

/**
 * @brief Exact-width unsigned 16-bit code unit type for UTF-16 / UCS-2.
 */
typedef unsigned short dg_cconv_u16;

/**
 * @brief Exact-width unsigned 32-bit code unit type for UTF-32 / UCS-4.
 *
 * Avoids using @c unsigned @c long on 64-bit LP64 Unix systems where
 * @c sizeof(unsigned @c long) is 8 bytes rather than 4 bytes.
 */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
typedef uint32_t dg_cconv_u32;
#elif defined(_MSC_VER) && _MSC_VER >= 1300
typedef unsigned __int32 dg_cconv_u32;
#elif UINT_MAX == 0xFFFFFFFFUL
typedef unsigned int dg_cconv_u32;
#else
typedef unsigned long dg_cconv_u32;
#endif

/**
 * @brief Supported character encodings and legacy single-byte code pages.
 */
typedef enum cconv_encoding {
    CCONV_UNKNOWN = 0,  /**< Unrecognized or invalid encoding identifier. */

    /* Unicode & 7-bit ASCII */
    CCONV_ASCII,        /**< 7-bit US-ASCII (0x00..0x7F). */
    CCONV_UTF8,         /**< UTF-8 (RFC 3629). */
    CCONV_UTF16,        /**< UTF-16 in host byte order. */
    CCONV_UTF16LE,      /**< UTF-16 Little Endian. */
    CCONV_UTF16BE,      /**< UTF-16 Big Endian. */
    CCONV_UCS2,         /**< UCS-2 BMP-only (U+0000..U+FFFF) in host byte order. */
    CCONV_UCS2LE,       /**< UCS-2 Little Endian. */
    CCONV_UCS2BE,       /**< UCS-2 Big Endian. */
    CCONV_UTF32,        /**< UTF-32 / canonical UCS-4 in host byte order. */
    CCONV_UTF32LE,      /**< UTF-32 Little Endian. */
    CCONV_UTF32BE,      /**< UTF-32 Big Endian. */

    /* ISO-8859 family */
    CCONV_ISO_8859_1,   /**< ISO-8859-1 (Latin-1, Western European). */
    CCONV_ISO_8859_2,   /**< ISO-8859-2 (Latin-2, Central European). */
    CCONV_ISO_8859_3,   /**< ISO-8859-3 (Latin-3, South European). */
    CCONV_ISO_8859_4,   /**< ISO-8859-4 (Latin-4, North European). */
    CCONV_ISO_8859_5,   /**< ISO-8859-5 (Latin/Cyrillic). */
    CCONV_ISO_8859_6,   /**< ISO-8859-6 (Latin/Arabic). */
    CCONV_ISO_8859_7,   /**< ISO-8859-7 (Latin/Greek). */
    CCONV_ISO_8859_8,   /**< ISO-8859-8 (Latin/Hebrew). */
    CCONV_ISO_8859_9,   /**< ISO-8859-9 (Latin-5, Turkish). */
    CCONV_ISO_8859_11,  /**< ISO-8859-11 / TIS-620 (Thai). */
    CCONV_ISO_8859_13,  /**< ISO-8859-13 (Latin-7, Baltic Rim). */
    CCONV_ISO_8859_15,  /**< ISO-8859-15 (Latin-9, Western European with Euro). */

    /* Windows ANSI code pages */
    CCONV_CP1250,       /**< Windows-1250 (Central European). */
    CCONV_CP1251,       /**< Windows-1251 (Cyrillic). */
    CCONV_CP1252,       /**< Windows-1252 (Western European ANSI). */
    CCONV_CP1253,       /**< Windows-1253 (Greek). */
    CCONV_CP1254,       /**< Windows-1254 (Turkish). */
    CCONV_CP1255,       /**< Windows-1255 (Hebrew). */
    CCONV_CP1256,       /**< Windows-1256 (Arabic). */
    CCONV_CP1257,       /**< Windows-1257 (Baltic). */
    CCONV_CP1258,       /**< Windows-1258 (Vietnamese). */
    CCONV_CP874,        /**< Windows-874 (Thai). */

    /* DOS / OEM & Regional legacy code pages */
    CCONV_CP437,        /**< DOS / OEM US (Code Page 437). */
    CCONV_CP850,        /**< DOS / OEM Multilingual Latin-1 (Code Page 850). */
    CCONV_CP852,        /**< DOS / OEM Latin-2 (Code Page 852). */
    CCONV_CP866,        /**< DOS / OEM Cyrillic (Code Page 866). */
    CCONV_KOI8_R,       /**< KOI8-R (Russian Cyrillic, RFC 1489). */
    CCONV_KOI8_U,       /**< KOI8-U (Ukrainian Cyrillic, RFC 2319). */
    CCONV_MACROMAN      /**< Classic Mac OS Roman (Code Page 10000). */
} cconv_encoding;

/** @brief Prefixed alias for ::cconv_encoding. */
typedef cconv_encoding dg_cconv_encoding;

/**
 * @defgroup cconv_flags Conversion Flags
 * @brief Bitwise OR flags accepted by conversion functions.
 * @{
 */
#define CCONV_STRICT           0x00  /**< Fail on invalid sequences or unmappable code points. */
#define CCONV_REPLACE          0x01  /**< Substitute U+FFFD (Unicode/UCS-2) or '?' (8-bit). */
#define CCONV_SKIP_BOM         0x02  /**< Strip a leading BOM if it matches @c src_enc. */
#define CCONV_WRITE_BOM        0x04  /**< Prepend the canonical BOM for @c dst_enc. */
/** @} */

/**
 * @defgroup cconv_status Status & Error Codes
 * @brief Return codes produced by conversion, validation, and BOM routines.
 * @{
 */
#define CCONV_OK                0    /**< Operation succeeded. */
#define CCONV_ERR_INVALID      -1    /**< NULL pointer, unknown encoding, or overlapping buffers. */
#define CCONV_ERR_NOMEM        -2    /**< Heap allocation failure or size arithmetic overflow. */
#define CCONV_ERR_BUFFER_SMALL -3    /**< Destination buffer too small (*out_bytes has required size). */
#define CCONV_ERR_INVALID_SEQ  -4    /**< Malformed byte sequence or unassigned code-page byte. */
#define CCONV_ERR_TRUNCATED    -5    /**< Incomplete multi-byte or surrogate sequence at end of input. */
#define CCONV_ERR_SURROGATE    -6    /**< Unpaired or disallowed UTF-16 surrogate code point. */
#define CCONV_ERR_UNMAPPABLE   -7    /**< Valid scalar cannot be represented in destination charset. */
/** @} */

/**
 * @defgroup cconv_constants Unicode Scalar Constants & Sentinels
 * @{
 */
#define CCONV_REPLACEMENT_CP   0xFFFDUL    /**< Unicode REPLACEMENT CHARACTER (U+FFFD). */
#define CCONV_BOM_CP           0xFEFFUL    /**< Unicode BYTE ORDER MARK (U+FEFF). */
#define CCONV_MAX_CP           0x10FFFFUL  /**< Maximum valid Unicode scalar value. */
#define DG_CCONV_NT            ((size_t)-1)/**< Sentinel indicating NUL-terminated input length. */
/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Resolve an encoding name or alias to a ::cconv_encoding value.
 *
 * Lookup ignores ASCII case, hyphens (@c -), underscores (@c _), and spaces,
 * using an iterative binary search over a sorted static alias table.
 * For example, @c "UTF-8", @c "utf8", @c "windows-1252", @c "latin1",
 * @c "TIS-620", and @c "macintosh" are all recognized.
 *
 * @param name NUL-terminated charset name or alias.
 * @return Matching ::cconv_encoding constant, or @ref CCONV_UNKNOWN if unrecognized.
 */
cconv_encoding EXPORT dg_cconv_parse_name(const char *name);

/**
 * @brief Return the canonical MIME/IANA-style name of an encoding.
 *
 * @param enc Encoding identifier.
 * @return Static NUL-terminated name string (e.g. @c "UTF-8", @c "CP1252"),
 *         or @c "UNKNOWN" for unrecognized values.
 */
const char EXPORT *dg_cconv_encoding_name(cconv_encoding enc);

/**
 * @brief Return the byte width of a NUL terminator for an encoding.
 *
 * @param enc Encoding identifier.
 * @return @c 1 for UTF-8 and single-byte encodings, @c 2 for UTF-16/UCS-2,
 *         @c 4 for UTF-32, or @c 0 for @ref CCONV_UNKNOWN.
 */
size_t EXPORT dg_cconv_nul_width(cconv_encoding enc);

/**
 * @brief Inspect a byte buffer for a leading Unicode Byte Order Mark (BOM).
 *
 * Checks UTF-32LE/BE (4 bytes) before UTF-8 (3 bytes) and UTF-16LE/BE (2 bytes).
 *
 * @param buf           Input buffer (may be @c NULL when @p byte_len is 0).
 * @param byte_len      Number of valid bytes in @p buf.
 * @param out_enc       Optional output receiving the detected ::cconv_encoding
 *                      (@ref CCONV_UNKNOWN if none found).
 * @param out_bom_bytes Optional output receiving the BOM length in bytes (0 if none).
 * @return @c 1 if a BOM was detected, @c 0 otherwise.
 */
int EXPORT dg_cconv_detect_bom(const void *buf, size_t byte_len,
                               cconv_encoding *out_enc, size_t *out_bom_bytes);

/**
 * @brief Write the canonical BOM for an encoding (or query its length).
 *
 * Encodings without a BOM (ASCII and single-byte code pages) write 0 bytes
 * and return @ref CCONV_OK. Pass @p dst == @c NULL to query the required
 * byte count without writing.
 *
 * @param enc         Target encoding.
 * @param dst         Destination buffer, or @c NULL to measure only.
 * @param dst_cap     Capacity of @p dst in bytes.
 * @param out_written Optional output receiving the BOM byte count (even on
 *                    @ref CCONV_ERR_BUFFER_SMALL).
 * @return @ref CCONV_OK, @ref CCONV_ERR_BUFFER_SMALL, or @ref CCONV_ERR_INVALID.
 */
int EXPORT dg_cconv_write_bom(cconv_encoding enc, void *dst, size_t dst_cap,
                              size_t *out_written);

/**
 * @brief Decode a single Unicode scalar value from a byte sequence.
 *
 * @param enc          Source encoding.
 * @param src          Pointer to the first byte of the encoded sequence.
 * @param len          Available bytes starting at @p src (must be > 0).
 * @param out_cp       Receives the decoded Unicode scalar value on success.
 * @param out_consumed Receives the number of bytes consumed (also set on
 *                     error to guide error recovery in @ref CCONV_REPLACE mode).
 * @return @ref CCONV_OK on success, or a negative @c CCONV_ERR_* code.
 */
int EXPORT dg_cconv_decode_cp(cconv_encoding enc, const unsigned char *src, size_t len,
                              unsigned long *out_cp, size_t *out_consumed);

/**
 * @brief Encode a single Unicode scalar value into a target encoding.
 *
 * Pass @p dst == @c NULL to compute the encoded byte length without writing.
 * On @ref CCONV_ERR_BUFFER_SMALL, @p *out_written still receives the required
 * byte length for @p cp.
 *
 * @param enc         Destination encoding.
 * @param cp          Unicode scalar value (0..0x10FFFF, excluding surrogates).
 * @param dst         Destination buffer, or @c NULL to measure only.
 * @param cap         Capacity of @p dst in bytes.
 * @param out_written Receives the required or written byte count (must not be @c NULL).
 * @return @ref CCONV_OK on success, or a negative @c CCONV_ERR_* code.
 */
int EXPORT dg_cconv_encode_cp(cconv_encoding enc, unsigned long cp,
                              unsigned char *dst, size_t cap, size_t *out_written);

/**
 * @brief Validate a byte stream in a given encoding and count its code points.
 *
 * @param enc            Encoding to validate against.
 * @param src            Input byte buffer (may be @c NULL when @p src_bytes == 0).
 * @param src_bytes      Length of @p src in bytes.
 * @param out_cp_count   Optional output receiving the number of valid code points
 *                       decoded before completion or error.
 * @param out_err_offset Optional output receiving the byte offset of the first
 *                       invalid sequence (0 if valid).
 * @return @ref CCONV_OK if the entire stream is valid, or the first negative
 *         @c CCONV_ERR_* error encountered.
 */
int EXPORT dg_cconv_validate(cconv_encoding enc, const void *src, size_t src_bytes,
                             size_t *out_cp_count, size_t *out_err_offset);

/**
 * @brief Convert a byte buffer from one encoding to another.
 *
 * Core conversion primitive replacing Win32 @c MultiByteToWideChar /
 * @c WideCharToMultiByte and @c iconv().
 *
 * - Pass @p dst == @c NULL to measure the exact payload byte count required
 *   (returned in @p *out_bytes with @ref CCONV_OK).
 * - When @p dst != @c NULL and @p dst_cap is insufficient for the payload,
 *   returns @ref CCONV_ERR_BUFFER_SMALL and stores the exact required payload
 *   size in @p *out_bytes.
 * - @p *out_bytes always excludes the trailing NUL terminator.
 * - When @p dst != @c NULL and @p dst_cap >= @c *out_bytes + @c dg_cconv_nul_width(dst_enc),
 *   an encoding-matched NUL terminator (1, 2, or 4 zero bytes) is appended.
 * - Overlapping @p src and @p dst buffers are rejected with @ref CCONV_ERR_INVALID.
 *
 * @param src_enc   Source encoding.
 * @param src       Input buffer (may be @c NULL if @p src_bytes == 0).
 * @param src_bytes Input length in bytes.
 * @param dst_enc   Destination encoding.
 * @param dst       Output buffer, or @c NULL to compute required byte count.
 * @param dst_cap   Capacity of @p dst in bytes.
 * @param out_bytes Optional output receiving payload bytes written/needed.
 * @param flags     Bitwise OR of @ref cconv_flags (@ref CCONV_STRICT,
 *                  @ref CCONV_REPLACE, @ref CCONV_SKIP_BOM, @ref CCONV_WRITE_BOM).
 * @return @ref CCONV_OK on success, or a negative @c CCONV_ERR_* status code.
 */
int EXPORT dg_cconv_convert(cconv_encoding src_enc, const void *src, size_t src_bytes,
                            cconv_encoding dst_enc, void *dst, size_t dst_cap,
                            size_t *out_bytes, int flags);

/**
 * @brief Convert a byte buffer and append the result to an existing @c sbuf.
 *
 * Reserves @c needed + @c nul_width additional bytes via @c sbuf_reserve(),
 * writes the converted payload plus encoding-matched NUL bytes at
 * @c out->data + @c out->len, and advances @c out->len by the payload size.
 *
 * @param src_enc   Source encoding.
 * @param src       Input buffer.
 * @param src_bytes Input length in bytes.
 * @param dst_enc   Destination encoding.
 * @param out       Target @c sbuf dynamic string buffer (must not be @c NULL).
 * @param flags     Bitwise OR of @ref cconv_flags.
 * @return @ref CCONV_OK on success, or a negative @c CCONV_ERR_* status code.
 */
int EXPORT dg_cconv_to_sbuf(cconv_encoding src_enc, const void *src, size_t src_bytes,
                            cconv_encoding dst_enc, sbuf *out, int flags);

/**
 * @brief Convert any supported encoding to a newly allocated NUL-terminated UTF-8 string.
 *
 * Release the returned pointer with dg_cconv_free().
 *
 * @param src_enc   Source encoding.
 * @param src       Input buffer.
 * @param src_bytes Input length in bytes.
 * @param out_len   Optional output receiving byte length (excluding NUL).
 * @param flags     Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated UTF-8 string, or @c NULL on error.
 */
char EXPORT *dg_cconv_alloc_utf8(cconv_encoding src_enc, const void *src, size_t src_bytes,
                                 size_t *out_len, int flags);

/**
 * @brief Convert any supported encoding to a newly allocated host-endian UTF-16 buffer.
 *
 * Release the returned pointer with dg_cconv_free().
 *
 * @param src_enc   Source encoding.
 * @param src       Input buffer.
 * @param src_bytes Input length in bytes.
 * @param out_units Optional output receiving number of 16-bit code units (excluding NUL).
 * @param flags     Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-16 array, or @c NULL on error.
 */
dg_cconv_u16 EXPORT *dg_cconv_alloc_utf16(cconv_encoding src_enc, const void *src,
                                          size_t src_bytes, size_t *out_units, int flags);

/**
 * @brief Convert any supported encoding to a newly allocated host-endian UTF-32 buffer.
 *
 * Returns exact-width 32-bit units (::dg_cconv_u32) on both 32-bit and 64-bit
 * platforms. Release the returned pointer with dg_cconv_free().
 *
 * @param src_enc   Source encoding.
 * @param src       Input buffer.
 * @param src_bytes Input length in bytes.
 * @param out_units Optional output receiving number of 32-bit code units (excluding NUL).
 * @param flags     Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-32 array, or @c NULL on error.
 */
dg_cconv_u32 EXPORT *dg_cconv_alloc_utf32(cconv_encoding src_enc, const void *src,
                                          size_t src_bytes, size_t *out_units, int flags);

/**
 * @brief Convert any supported encoding to a newly allocated buffer in @p dst_enc.
 *
 * Release the returned pointer with dg_cconv_free().
 *
 * @param src_enc   Source encoding.
 * @param src       Input buffer.
 * @param src_bytes Input length in bytes.
 * @param dst_enc   Destination encoding.
 * @param out_len   Optional output receiving payload length in bytes (excluding NUL).
 * @param flags     Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated byte buffer, or @c NULL on error.
 */
char EXPORT *dg_cconv_alloc_cstr(cconv_encoding src_enc, const void *src, size_t src_bytes,
                                 cconv_encoding dst_enc, size_t *out_len, int flags);

/**
 * @brief Convert any supported encoding to a newly allocated platform @c wchar_t string.
 *
 * Automatically encodes as host-endian UTF-16 on Windows (@c sizeof(wchar_t) == 2)
 * or host-endian UTF-32 on Unix/Linux (@c sizeof(wchar_t) == 4).
 * Release the returned pointer with dg_cconv_free().
 *
 * @param src_enc    Source encoding.
 * @param src        Input buffer.
 * @param src_bytes  Input length in bytes.
 * @param out_wchars Optional output receiving number of @c wchar_t units (excluding NUL).
 * @param flags      Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated @c wchar_t string, or @c NULL on error.
 */
wchar_t EXPORT *dg_cconv_alloc_wchar(cconv_encoding src_enc, const void *src,
                                     size_t src_bytes, size_t *out_wchars, int flags);

/**
 * @brief Convert a platform @c wchar_t string to a newly allocated UTF-8 string.
 *
 * Pass @p wlen == @ref DG_CCONV_NT if @p wstr is NUL-terminated.
 * Release the returned pointer with dg_cconv_free().
 *
 * @param wstr    Input wide-character buffer.
 * @param wlen    Number of @c wchar_t units, or @ref DG_CCONV_NT for NUL-terminated.
 * @param out_len Optional output receiving UTF-8 byte length (excluding NUL).
 * @param flags   Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-8 string, or @c NULL on error.
 */
char EXPORT *dg_cconv_from_wchar_utf8(const wchar_t *wstr, size_t wlen,
                                      size_t *out_len, int flags);

/**
 * @brief Release a buffer allocated by any @c dg_cconv_alloc_* or shorthand routine.
 *
 * Passing @c NULL is a safe no-op.
 *
 * @param ptr Pointer previously returned by this module.
 */
void EXPORT dg_cconv_free(void *ptr);

/* =========================================================================
 * Direct convenience shorthand wrappers (all release with dg_cconv_free)
 * ========================================================================= */

/**
 * @brief Convert a UTF-8 string to a newly allocated host-endian UTF-16 array.
 *
 * @param utf8      Input UTF-8 string.
 * @param utf8_len  Input length in bytes, or @ref DG_CCONV_NT if NUL-terminated.
 * @param out_units Optional output receiving UTF-16 code unit count (excluding NUL).
 * @param flags     Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-16 array, or @c NULL on error.
 */
dg_cconv_u16 EXPORT *dg_utf8_toutf16(const char *utf8, size_t utf8_len,
                                     size_t *out_units, int flags);

/**
 * @brief Convert a host-endian UTF-16 array to a newly allocated UTF-8 string.
 *
 * @param utf16       Input UTF-16 array.
 * @param utf16_units Input length in 16-bit units, or @ref DG_CCONV_NT if NUL-terminated.
 * @param out_len     Optional output receiving UTF-8 byte length (excluding NUL).
 * @param flags       Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-8 string, or @c NULL on error.
 */
char EXPORT *dg_utf16_toutf8(const dg_cconv_u16 *utf16, size_t utf16_units,
                             size_t *out_len, int flags);

/**
 * @brief Convert a UTF-8 string to a newly allocated host-endian UTF-32 array.
 *
 * @param utf8      Input UTF-8 string.
 * @param utf8_len  Input length in bytes, or @ref DG_CCONV_NT if NUL-terminated.
 * @param out_units Optional output receiving UTF-32 code unit count (excluding NUL).
 * @param flags     Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-32 array, or @c NULL on error.
 */
dg_cconv_u32 EXPORT *dg_utf8_toutf32(const char *utf8, size_t utf8_len,
                                     size_t *out_units, int flags);

/**
 * @brief Convert a host-endian UTF-32 array to a newly allocated UTF-8 string.
 *
 * @param utf32       Input UTF-32 array.
 * @param utf32_units Input length in 32-bit units, or @ref DG_CCONV_NT if NUL-terminated.
 * @param out_len     Optional output receiving UTF-8 byte length (excluding NUL).
 * @param flags       Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-8 string, or @c NULL on error.
 */
char EXPORT *dg_utf32_toutf8(const dg_cconv_u32 *utf32, size_t utf32_units,
                             size_t *out_len, int flags);

/**
 * @brief Convert a UTF-8 string to a newly allocated ANSI / legacy code-page string.
 *
 * @param utf8     Input UTF-8 string.
 * @param utf8_len Input length in bytes, or @ref DG_CCONV_NT if NUL-terminated.
 * @param ansi_enc Destination single-byte encoding (e.g. @ref CCONV_CP1252).
 * @param out_len  Optional output receiving byte length (excluding NUL).
 * @param flags    Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated string in @p ansi_enc, or @c NULL on error.
 */
char EXPORT *dg_utf8_toansi(const char *utf8, size_t utf8_len,
                            cconv_encoding ansi_enc, size_t *out_len, int flags);

/**
 * @brief Convert an ANSI / legacy code-page string to a newly allocated UTF-8 string.
 *
 * @param ansi     Input single-byte string.
 * @param ansi_len Input length in bytes, or @ref DG_CCONV_NT if NUL-terminated.
 * @param ansi_enc Source single-byte encoding (e.g. @ref CCONV_CP1252).
 * @param out_len  Optional output receiving UTF-8 byte length (excluding NUL).
 * @param flags    Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-8 string, or @c NULL on error.
 */
char EXPORT *dg_ansi_toutf8(const char *ansi, size_t ansi_len,
                            cconv_encoding ansi_enc, size_t *out_len, int flags);

/**
 * @brief Convert a host-endian UTF-16 array to a newly allocated ANSI code-page string.
 *
 * @param utf16       Input UTF-16 array.
 * @param utf16_units Input length in 16-bit units, or @ref DG_CCONV_NT if NUL-terminated.
 * @param ansi_enc    Destination single-byte encoding (e.g. @ref CCONV_CP1252).
 * @param out_len     Optional output receiving byte length (excluding NUL).
 * @param flags       Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated string in @p ansi_enc, or @c NULL on error.
 */
char EXPORT *dg_utf16_toansi(const dg_cconv_u16 *utf16, size_t utf16_units,
                             cconv_encoding ansi_enc, size_t *out_len, int flags);

/**
 * @brief Convert an ANSI / legacy code-page string to a newly allocated host-endian UTF-16 array.
 *
 * @param ansi      Input single-byte string.
 * @param ansi_len  Input length in bytes, or @ref DG_CCONV_NT if NUL-terminated.
 * @param ansi_enc  Source single-byte encoding (e.g. @ref CCONV_CP1252).
 * @param out_units Optional output receiving UTF-16 code unit count (excluding NUL).
 * @param flags     Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-16 array, or @c NULL on error.
 */
dg_cconv_u16 EXPORT *dg_ansi_toutf16(const char *ansi, size_t ansi_len,
                                     cconv_encoding ansi_enc, size_t *out_units, int flags);

/**
 * @brief Convert a UTF-8 string to a newly allocated platform @c wchar_t string.
 *
 * @param utf8       Input UTF-8 string.
 * @param utf8_len   Input length in bytes, or @ref DG_CCONV_NT if NUL-terminated.
 * @param out_wchars Optional output receiving @c wchar_t unit count (excluding NUL).
 * @param flags      Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated @c wchar_t string, or @c NULL on error.
 */
wchar_t EXPORT *dg_utf8_towchar(const char *utf8, size_t utf8_len,
                                size_t *out_wchars, int flags);

/**
 * @brief Convert a platform @c wchar_t string to a newly allocated UTF-8 string.
 *
 * Shorthand alias for dg_cconv_from_wchar_utf8().
 *
 * @param wstr    Input wide-character buffer.
 * @param wlen    Number of @c wchar_t units, or @ref DG_CCONV_NT if NUL-terminated.
 * @param out_len Optional output receiving UTF-8 byte length (excluding NUL).
 * @param flags   Bitwise OR of @ref cconv_flags.
 * @return Heap-allocated NUL-terminated UTF-8 string, or @c NULL on error.
 */
char EXPORT *dg_wchar_toutf8(const wchar_t *wstr, size_t wlen,
                             size_t *out_len, int flags);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_cconv.c
 * Beginner tutorial & benchmark for the standalone ANSI C89 character
 */
#endif /* CCONV_H */
