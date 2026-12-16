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
 * @file json.h
 * @brief ANSI & UTF-8 streaming (SAX) and hierarchical (DOM) JSON parser header.
 *
 * Provides a zero-backtracking streaming SAX engine capable of parsing
 * multi-gigabyte JSON streams alongside a DOM builder backed by @c dom_tree
 * and @c sbuf. Strictly compliant with ANSI C (C89/C90).
 */

#ifndef JSON_H
#define JSON_H

#include "libdglib.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/** @name Input Character Encoding Modes
 *  @{
 */
#define JSON_ENC_AUTO 0  /**< Skip UTF-8 BOM; preserve valid UTF-8, transcode isolated ANSI bytes */
#define JSON_ENC_UTF8 1  /**< Strict UTF-8 validation (skips optional leading UTF-8 BOM) */
#define JSON_ENC_ANSI 2  /**< Single-byte Windows-1252 / Latin-1 transcoded to UTF-8 */
/** @} */

/** @name Parse Status and Error Codes
 *  @{
 */
#define JSON_OK              0   /**< Operation completed successfully */
#define JSON_ERR_NOMEM      -1   /**< Memory allocation failure */
#define JSON_ERR_IO         -2   /**< File open, read, or write I/O failure */
#define JSON_ERR_SYNTAX     -3   /**< Malformed JSON token or structural syntax error */
#define JSON_ERR_ESCAPE     -4   /**< Invalid string escape or UTF-16 surrogate pair */
#define JSON_ERR_ENCODING   -5   /**< Invalid UTF-8 byte sequence in strict UTF-8 mode */
#define JSON_ERR_NUMBER     -6   /**< Malformed or out-of-range JSON numeric literal */
#define JSON_ERR_ABORTED    -7   /**< Parsing aborted early by a non-zero SAX callback */
#define JSON_ERR_INVALID    -8   /**< Invalid NULL argument or configuration parameter */
/** @} */

/**
 * @enum json_type
 * @brief Discriminator for JSON DOM node value types.
 */
typedef enum json_type {
    JSON_OBJECT = 0, /**< Key-value object container `{ ... }` */
    JSON_ARRAY,      /**< Ordered value array container `[ ... ]` */
    JSON_STRING,     /**< UTF-8 string value stored in @c str_val */
    JSON_NUMBER,     /**< Numeric value stored in @c num_val and optionally @c int_val */
    JSON_BOOL,       /**< Boolean value (`1` for true, `0` for false) in @c bool_val */
    JSON_NULL        /**< JSON `null` literal */
} json_type;

/**
 * @struct json_node
 * @brief Payload stored inside each @c dom_node of a parsed JSON DOM tree.
 */
typedef struct json_node {
    json_type type;     /**< Value type tag */
    sbuf *key;          /**< Member key string (non-NULL when parent is JSON_OBJECT) */
    int is_int;         /**< Non-zero if number parsed cleanly as a signed @c long */
    long int_val;       /**< Exact signed integer value when @c is_int is non-zero */
    double num_val;     /**< Floating-point numeric value when @c type == JSON_NUMBER */
    int bool_val;       /**< Boolean flag (`1` or `0`) when @c type == JSON_BOOL */
    sbuf *str_val;      /**< Decoded UTF-8 string value when @c type == JSON_STRING */
} json_node;

/**
 * @struct json_sax_callbacks
 * @brief Event callback table for the streaming SAX JSON parser.
 *
 * Any unused callback pointer may be set to NULL. Value callbacks return 0 to
 * continue parsing or non-zero to abort immediately with @c JSON_ERR_ABORTED.
 */
typedef struct json_sax_callbacks {
    int (*on_object_start)(void *ctx); /**< Invoked upon `{` */
    int (*on_object_end)(void *ctx);   /**< Invoked upon `}` */
    int (*on_array_start)(void *ctx);  /**< Invoked upon `[` */
    int (*on_array_end)(void *ctx);    /**< Invoked upon `]` */
    int (*on_key)(void *ctx, const char *key, size_t len); /**< Invoked for each object key */
    int (*on_string)(void *ctx, const char *val, size_t len); /**< Invoked for each string value */
    int (*on_number)(void *ctx, const char *raw, size_t len,
                     double num_val, long int_val, int is_int); /**< Invoked for each number */
    int (*on_bool)(void *ctx, int val); /**< Invoked for `true` (`1`) or `false` (`0`) */
    int (*on_null)(void *ctx);          /**< Invoked for `null` */
    void (*on_error)(void *ctx, int err_code, size_t line, size_t col,
                     const char *msg);  /**< Optional diagnostic error reporter */
} json_sax_callbacks;

/**
 * @struct json_error
 * @brief Optional diagnostic error details populated by DOM parse routines.
 */
typedef struct json_error {
    int code;       /**< Status or error code (`JSON_OK` or negative `JSON_ERR_*`) */
    size_t line;    /**< 1-based line number where the error occurred */
    size_t col;     /**< 1-based column number where the error occurred */
    char msg[128];  /**< NUL-terminated human-readable diagnostic message */
} json_error;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parse a JSON memory buffer using the streaming SAX engine.
 *
 * @param src      Pointer to the JSON byte buffer.
 * @param len      Length of @p src in bytes.
 * @param cb       Optional table of SAX event callbacks.
 * @param user_ctx Opaque user pointer forwarded to every SAX callback.
 * @param encoding Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int EXPORT json_sax_parse_str(const char *src, size_t len,
                              const json_sax_callbacks *cb, void *user_ctx,
                              int encoding);

/**
 * @brief Parse a JSON input stream (`FILE *`) using the streaming SAX engine.
 *
 * @param fp       Open readable binary stream positioned at the start of JSON data.
 * @param cb       Optional table of SAX event callbacks.
 * @param user_ctx Opaque user pointer forwarded to every SAX callback.
 * @param encoding Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int EXPORT json_sax_parse_stream(FILE *fp,
                                 const json_sax_callbacks *cb, void *user_ctx,
                                 int encoding);

/**
 * @brief Open and parse a JSON file on disk using the streaming SAX engine.
 *
 * @param filename  Narrow multibyte file path (checked first if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param cb        Optional table of SAX event callbacks.
 * @param user_ctx  Opaque user pointer forwarded to every SAX callback.
 * @param encoding  Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int EXPORT json_sax_parse_file(const char *filename, const wchar_t *wfilename,
                               const json_sax_callbacks *cb, void *user_ctx,
                               int encoding);

/**
 * @brief Parse a JSON memory buffer into a hierarchical @c dom_tree of @c json_node items.
 *
 * @param src      Pointer to the JSON byte buffer.
 * @param len      Length of @p src in bytes.
 * @param encoding Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @param err      Optional diagnostic structure receiving error details on failure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *json_parse_str(const char *src, size_t len, int encoding, json_error *err);

/**
 * @brief Parse a JSON `FILE *` stream into a hierarchical @c dom_tree of @c json_node items.
 *
 * @param fp       Open readable binary stream positioned at the start of JSON data.
 * @param encoding Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @param err      Optional diagnostic structure receiving error details on failure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *json_parse_stream(FILE *fp, int encoding, json_error *err);

/**
 * @brief Open and parse a JSON file on disk into a hierarchical @c dom_tree of @c json_node items.
 *
 * @param filename  Narrow multibyte file path (checked first if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param encoding  Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @param err       Optional diagnostic structure receiving error details on failure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *json_parse_file(const char *filename, const wchar_t *wfilename,
                                 int encoding, json_error *err);

/**
 * @brief Destroy a single @c json_node payload and any owned @c sbuf strings.
 *
 * Compatible with @c dom_kill() node-destructor callbacks.
 *
 * @param ptr Pointer to a @c json_node instance (NULL-safe).
 */
void EXPORT json_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping json_freenode() for dom_clear(), dom_kill(), and dom_delete().
 *
 * @param ptr      Pointer to a @c json_node instance (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT json_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Destroy an entire JSON @c dom_tree and all contained @c json_node payloads.
 *
 * @param doc Target DOM tree to destroy (NULL-safe).
 */
void EXPORT json_kill(dom_tree *doc);

/**
 * @brief Retrieve the root @c json_node of a parsed JSON DOM tree.
 *
 * @param doc Source JSON DOM tree.
 * @return Root @c json_node pointer, or NULL if @p doc is NULL or empty.
 */
json_node EXPORT *json_root(const dom_tree *doc);

/**
 * @brief Look up a direct child member by key inside a `JSON_OBJECT` node.
 *
 * @param obj Object node (`obj->type == JSON_OBJECT`).
 * @param key NUL-terminated UTF-8 member key to search for.
 * @return Matching child @c json_node, or NULL if not found or invalid.
 */
json_node EXPORT *json_object_get(const json_node *obj, const char *key);

/**
 * @brief Retrieve the element at zero-based @p index inside a `JSON_ARRAY` node.
 *
 * @param arr   Array node (`arr->type == JSON_ARRAY`).
 * @param index Zero-based element index.
 * @return Child @c json_node at @p index, or NULL if out of bounds or invalid.
 */
json_node EXPORT *json_array_get(const json_node *arr, size_t index);

/**
 * @brief Extract the NUL-terminated string from a `JSON_STRING` node.
 *
 * @param node     Target node.
 * @param fallback Value returned if @p node is NULL or not `JSON_STRING`.
 * @return Pointer to the node's string buffer, or @p fallback.
 */
const char EXPORT *json_get_cstr(const json_node *node, const char *fallback);

/**
 * @brief Extract the floating-point value from a `JSON_NUMBER` node.
 *
 * @param node     Target node.
 * @param fallback Value returned if @p node is NULL or not `JSON_NUMBER`.
 * @return Numeric @c double value, or @p fallback.
 */
double EXPORT json_get_num(const json_node *node, double fallback);

/**
 * @brief Extract a signed @c long integer value from a `JSON_NUMBER` node.
 *
 * Returns @p fallback if @p node is not a number or its floating-point value
 * lies outside `[LONG_MIN, LONG_MAX]`.
 *
 * @param node     Target node.
 * @param fallback Value returned if @p node is NULL, not `JSON_NUMBER`, or out of range.
 * @return Signed @c long value, or @p fallback.
 */
long EXPORT json_get_int(const json_node *node, long fallback);

/**
 * @brief Extract the boolean flag from a `JSON_BOOL` node.
 *
 * @param node     Target node.
 * @param fallback Value returned if @p node is NULL or not `JSON_BOOL`.
 * @return `1` for true, `0` for false, or @p fallback if not `JSON_BOOL`.
 */
int EXPORT json_get_bool(const json_node *node, int fallback);

/**
 * @brief Serialize a JSON DOM tree into an @c sbuf string buffer.
 *
 * @param doc    Source JSON DOM tree.
 * @param out    Destination @c sbuf buffer (appended to).
 * @param pretty Non-zero for 2-space indented formatting, zero for compact output.
 * @return `JSON_OK` on success, `JSON_ERR_INVALID` on NULL arguments, or `JSON_ERR_NOMEM`.
 */
int EXPORT json_to_sbuf(const dom_tree *doc, sbuf *out, int pretty);

/**
 * @brief Serialize a JSON DOM tree directly to a `FILE *` stream.
 *
 * @param doc    Source JSON DOM tree.
 * @param fp     Open writable stream.
 * @param pretty Non-zero for 2-space indented formatting, zero for compact output.
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int EXPORT json_dump(const dom_tree *doc, FILE *fp, int pretty);

/**
 * @brief Print a human-readable hierarchical structure dump of a JSON DOM tree.
 *
 * @param doc Source JSON DOM tree (NULL-safe).
 * @param fp  Open writable stream (NULL-safe).
 */
void EXPORT json_dump_tree(const dom_tree *doc, FILE *fp);

/**
 * @brief Serialize a JSON DOM tree and write it to a file on disk.
 *
 * @param doc    Source JSON DOM tree.
 * @param astr   Narrow multibyte destination path (checked first if non-NULL).
 * @param wstr   Wide-character destination path used on Windows when @p astr is NULL.
 * @param pretty Non-zero for 2-space indented formatting, zero for compact output.
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int EXPORT json_dump_tofile(const dom_tree *doc, const char *astr,
                            const wchar_t *wstr, int pretty);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_json.c
 * Beginner tutorial & benchmark for the libdglib SAX and DOM JSON parser.
 */
#endif /* JSON_H */