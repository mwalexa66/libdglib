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
 * @file ini.h
 * @brief Comment-aware Windows-style INI parser and serializer header.
 *
 * Preserves section structure, standalone comments, end-of-line inline comments,
 * comment delimiter characters (`;` or `#`), and blank lines using @c dom_tree
 * and @c sbuf. Includes typed getters/setters and Hex / MIME Base64 binary
 * codecs. Strictly compliant with ANSI C (C89/C90).
 */

#ifndef INI_H
#define INI_H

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

/** @name Status and Error Codes
 *  @{
 */
#define INI_OK            0   /**< Operation completed successfully */
#define INI_ERR_NOMEM    -1   /**< Memory allocation failure */
#define INI_ERR_IO       -2   /**< File open, read, or write I/O failure */
#define INI_ERR_SYNTAX   -3   /**< Malformed section header or key-value syntax */
#define INI_ERR_NOTFOUND -4   /**< Requested section or key does not exist */
#define INI_ERR_DECODE   -5   /**< Malformed Hex or MIME Base64 payload */
#define INI_ERR_BUFSIZE  -6   /**< Caller-provided output buffer is too small */
#define INI_ERR_INVALID  -7   /**< Invalid NULL argument, empty name, or overflow */
/** @} */

/**
 * @enum ini_node_type
 * @brief Node discriminator for elements inside a parsed INI DOM tree.
 */
typedef enum ini_node_type {
    INI_ROOT = 0,   /**< Document root (holds global entries and @c INI_SECTION children) */
    INI_SECTION,    /**< `[Section]` header node */
    INI_ENTRY,      /**< `Key=Value` entry node (with optional inline comment) */
    INI_COMMENT,    /**< Standalone full-line comment (`; ...` or `# ...`) */
    INI_BLANK       /**< Blank line preserved for layout fidelity */
} ini_node_type;

/**
 * @struct ini_node
 * @brief Payload stored inside each @c dom_node of an INI document.
 */
typedef struct ini_node {
    ini_node_type type;     /**< Node kind tag */
    sbuf *name;             /**< Section name (`INI_SECTION`) or key name (`INI_ENTRY`) */
    sbuf *value;            /**< Entry value (`INI_ENTRY`) or comment text (`INI_COMMENT`) */
    sbuf *inline_comment;   /**< End-of-line comment text without leading `;` or `#` */
    char comment_char;      /**< Original comment delimiter character (`';'` or `'#'`) */
} ini_node;

/**
 * @struct ini_error
 * @brief Optional diagnostic error details populated by INI parse routines.
 */
typedef struct ini_error {
    int code;       /**< Status or error code (`INI_OK` or negative `INI_ERR_*`) */
    size_t line;    /**< 1-based line number where the error occurred */
    char msg[128];  /**< NUL-terminated human-readable diagnostic message */
} ini_error;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Create a new empty INI document containing an initialized `INI_ROOT` node.
 *
 * @return Newly allocated @c dom_tree on success, or NULL on allocation failure.
 */
dom_tree EXPORT *ini_create(void);

/**
 * @brief Parse a NUL-terminated or length-bounded INI string into a DOM tree.
 *
 * Skips an optional leading UTF-8 BOM (`EF BB BF`) and preserves comments and
 * blank lines.
 *
 * @param src Pointer to the INI text buffer.
 * @param len Length of @p src in bytes.
 * @param err Optional diagnostic output structure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *ini_parse_str(const char *src, size_t len, ini_error *err);

/**
 * @brief Parse an INI document from an open `FILE *` stream.
 *
 * @param fp  Open readable stream positioned at the start of INI content.
 * @param err Optional diagnostic output structure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *ini_parse_stream(FILE *fp, ini_error *err);

/**
 * @brief Open and parse an INI file on disk.
 *
 * Pass either @p filename (ANSI/UTF-8) or @p wfilename (Windows wide path)
 * and set the unused path parameter to NULL.
 *
 * @param filename  Narrow multibyte file path (checked first if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param err       Optional diagnostic output structure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *ini_parse_file(const char *filename, const wchar_t *wfilename,
                                ini_error *err);

/**
 * @brief Serialize an INI DOM tree into an @c sbuf string buffer.
 *
 * Preserves section ordering, full-line comments, inline comments, comment
 * delimiters, and blank lines.
 *
 * @param doc  Source INI DOM tree.
 * @param out  Destination @c sbuf buffer (appended to).
 * @param crlf Non-zero to emit `\r\n` line endings, zero for `\n`.
 * @return `INI_OK` on success, `INI_ERR_INVALID` on NULL arguments, or `INI_ERR_NOMEM`.
 */
int EXPORT ini_to_sbuf(const dom_tree *doc, sbuf *out, int crlf);

/**
 * @brief Serialize an INI DOM tree and write it to an open `FILE *` stream.
 *
 * @param doc  Source INI DOM tree.
 * @param fp   Open writable stream.
 * @param crlf Non-zero to emit `\r\n` line endings, zero for `\n`.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int EXPORT ini_save_stream(const dom_tree *doc, FILE *fp, int crlf);

/**
 * @brief Serialize an INI DOM tree and save it to a file on disk.
 *
 * Pass either @p filename (ANSI/UTF-8) or @p wfilename (Windows wide path)
 * and set the unused path parameter to NULL.
 *
 * @param doc       Source INI DOM tree.
 * @param filename  Narrow multibyte destination path (checked first if non-NULL).
 * @param wfilename Wide-character destination path used on Windows when @p filename is NULL.
 * @param crlf      Non-zero to emit `\r\n` line endings, zero for `\n`.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int EXPORT ini_save_file(const dom_tree *doc, const char *filename,
                         const wchar_t *wfilename, int crlf);

/**
 * @brief Destroy a single @c ini_node payload and any owned @c sbuf strings.
 *
 * Compatible with @c dom_kill() node-destructor callbacks.
 *
 * @param ptr Pointer to an @c ini_node instance (NULL-safe).
 */
void EXPORT ini_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping ini_freenode() for dom_clear(), dom_kill(), and dom_delete().
 *
 * @param ptr      Pointer to an @c ini_node instance (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT ini_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Destroy an entire INI @c dom_tree and all contained @c ini_node payloads.
 *
 * @param doc Target INI DOM tree to destroy (NULL-safe).
 */
void EXPORT ini_kill(dom_tree *doc);

/**
 * @brief Print a human-readable hierarchical dump of an INI DOM tree.
 *
 * @param doc Source INI DOM tree (NULL-safe).
 * @param fp  Open writable stream (NULL-safe).
 */
void EXPORT ini_dump_tree(const dom_tree *doc, FILE *fp);

/**
 * @brief Find a section node by case-insensitive name.
 *
 * Pass @p section as NULL or `""` to retrieve the `INI_ROOT` node holding
 * global (pre-section) entries.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name (case-insensitive), or NULL/`""` for global scope.
 * @return Matching @c ini_node (`INI_SECTION` or `INI_ROOT`), or NULL if not found.
 */
ini_node EXPORT *ini_find_section(const dom_tree *doc, const char *section);

/**
 * @brief Find an existing section by name or create and append it if absent.
 *
 * Pass @p section as NULL or `""` to retrieve the `INI_ROOT` node.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name (case-insensitive), or NULL/`""` for global scope.
 * @return Existing or newly created @c ini_node, or NULL on error.
 */
ini_node EXPORT *ini_ensure_section(dom_tree *doc, const char *section);

/**
 * @brief Find an entry (`INI_ENTRY`) by case-insensitive section and key names.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @return Matching `INI_ENTRY` node, or NULL if not found.
 */
ini_node EXPORT *ini_find_entry(const dom_tree *doc, const char *section, const char *key);

/**
 * @brief Delete a single key-value entry from a section (or global scope).
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name to delete (case-insensitive).
 * @return `INI_OK` on deletion, `INI_ERR_NOTFOUND` if absent, or `INI_ERR_INVALID`.
 */
int EXPORT ini_delete_key(dom_tree *doc, const char *section, const char *key);

/**
 * @brief Delete an entire section and all of its child entries and comments.
 *
 * @param doc     Target INI DOM tree.
 * @param section Non-empty section name to delete (case-insensitive).
 * @return `INI_OK` on deletion, `INI_ERR_NOTFOUND` if absent, or `INI_ERR_INVALID`.
 */
int EXPORT ini_delete_section(dom_tree *doc, const char *section);

/**
 * @brief Append a standalone full-line comment to a section (or global scope).
 *
 * @param doc          Target INI DOM tree.
 * @param section      Section name, or NULL/`""` for global scope.
 * @param comment      Comment text (without leading delimiter).
 * @param comment_char Delimiter character (`';'` or `'#'`; defaults to `';'`).
 * @return Newly created `INI_COMMENT` node, or NULL on failure.
 */
ini_node EXPORT *ini_add_comment(dom_tree *doc, const char *section,
                                 const char *comment, char comment_char);

/**
 * @brief Insert a standalone full-line comment immediately before @p target.
 *
 * @param doc          Target INI DOM tree.
 * @param target       Existing child node (must not be `INI_ROOT`).
 * @param comment      Comment text (without leading delimiter).
 * @param comment_char Delimiter character (`';'` or `'#'`; defaults to `';'`).
 * @return Newly created `INI_COMMENT` node, or NULL on failure.
 */
ini_node EXPORT *ini_insert_comment_before(dom_tree *doc, ini_node *target,
                                           const char *comment, char comment_char);

/**
 * @brief Set, replace, or clear the end-of-line inline comment on a node.
 *
 * @param node         Target `INI_ENTRY` or `INI_SECTION` node.
 * @param comment      Comment text (without leading delimiter), or NULL to remove.
 * @param comment_char Delimiter character (`';'` or `'#'`; defaults to `';'`).
 * @return `INI_OK` on success, `INI_ERR_INVALID` on invalid node, or `INI_ERR_NOMEM`.
 */
int EXPORT ini_set_inline_comment(ini_node *node, const char *comment, char comment_char);

/**
 * @brief Retrieve a string value by section and key.
 *
 * @param doc      Source INI DOM tree.
 * @param section  Section name, or NULL/`""` for global scope.
 * @param key      Key name (case-insensitive).
 * @param fallback Value returned if the section or key does not exist.
 * @return NUL-terminated string value, or @p fallback.
 */
const char EXPORT *ini_get_str(const dom_tree *doc, const char *section,
                               const char *key, const char *fallback);

/**
 * @brief Retrieve and parse a signed `long` integer value (supports decimal, `0x` hex, `0` octal).
 *
 * @param doc      Source INI DOM tree.
 * @param section  Section name, or NULL/`""` for global scope.
 * @param key      Key name (case-insensitive).
 * @param fallback Value returned if missing or not a valid integer.
 * @return Parsed @c long integer, or @p fallback.
 */
long EXPORT ini_get_int(const dom_tree *doc, const char *section,
                        const char *key, long fallback);

/**
 * @brief Retrieve and parse a floating-point `double` value.
 *
 * @param doc      Source INI DOM tree.
 * @param section  Section name, or NULL/`""` for global scope.
 * @param key      Key name (case-insensitive).
 * @param fallback Value returned if missing or not a valid floating-point number.
 * @return Parsed @c double value, or @p fallback.
 */
double EXPORT ini_get_double(const dom_tree *doc, const char *section,
                             const char *key, double fallback);

/**
 * @brief Retrieve and parse a boolean value (`1`/`true`/`yes`/`on` vs `0`/`false`/`no`/`off`).
 *
 * @param doc      Source INI DOM tree.
 * @param section  Section name, or NULL/`""` for global scope.
 * @param key      Key name (case-insensitive).
 * @param fallback Value returned if missing or unrecognized.
 * @return `1` for true, `0` for false, or @p fallback.
 */
int EXPORT ini_get_bool(const dom_tree *doc, const char *section,
                        const char *key, int fallback);

/**
 * @brief Create or update a string key-value entry, preserving any existing inline comment.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param value   String value to store (NULL treated as empty string `""`).
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node EXPORT *ini_set_str(dom_tree *doc, const char *section,
                             const char *key, const char *value);

/**
 * @brief Create or update a signed `long` integer entry, preserving any existing inline comment.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param value   Integer value to format and store.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node EXPORT *ini_set_int(dom_tree *doc, const char *section,
                             const char *key, long value);

/**
 * @brief Create or update a `double` floating-point entry, preserving any existing inline comment.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param value   Floating-point value to format and store.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node EXPORT *ini_set_double(dom_tree *doc, const char *section,
                                const char *key, double value);

/**
 * @brief Create or update a boolean entry (`"true"` or `"false"`), preserving any inline comment.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param value   Non-zero for `"true"`, zero for `"false"`.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node EXPORT *ini_set_bool(dom_tree *doc, const char *section,
                              const char *key, int value);

/**
 * @brief Encode a binary buffer as hexadecimal and store it under @p section / @p key.
 *
 * @param doc       Target INI DOM tree.
 * @param section   Section name, or NULL/`""` for global scope.
 * @param key       Non-empty key name.
 * @param data      Pointer to binary source bytes.
 * @param len       Length of @p data in bytes.
 * @param uppercase Non-zero for uppercase hex digits (`0-9A-F`), zero for lowercase.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node EXPORT *ini_set_hex(dom_tree *doc, const char *section, const char *key,
                             const void *data, size_t len, int uppercase);

/**
 * @brief Decode a hexadecimal-encoded entry into a caller-supplied byte buffer.
 *
 * If @p out_buf is NULL, writes the exact required byte length to @p out_len and
 * returns `INI_OK`.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @param out_buf Destination buffer, or NULL to query required byte count.
 * @param max_len Capacity of @p out_buf in bytes.
 * @param out_len Optional output receiving the decoded byte count.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int EXPORT ini_get_hex(const dom_tree *doc, const char *section, const char *key,
                       void *out_buf, size_t max_len, size_t *out_len);

/**
 * @brief Decode a hexadecimal-encoded entry into an @c sbuf binary buffer.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @param out_bin Destination @c sbuf cleared and populated with decoded bytes.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int EXPORT ini_get_hex_sbuf(const dom_tree *doc, const char *section, const char *key,
                            sbuf *out_bin);

/**
 * @brief Encode a binary buffer as MIME Base64 and store it under @p section / @p key.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param data    Pointer to binary source bytes.
 * @param len     Length of @p data in bytes.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node EXPORT *ini_set_base64(dom_tree *doc, const char *section, const char *key,
                                const void *data, size_t len);

/**
 * @brief Decode a MIME Base64-encoded entry into a caller-supplied byte buffer.
 *
 * If @p out_buf is NULL, writes the exact required byte length to @p out_len and
 * returns `INI_OK`.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @param out_buf Destination buffer, or NULL to query required byte count.
 * @param max_len Capacity of @p out_buf in bytes.
 * @param out_len Optional output receiving the decoded byte count.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int EXPORT ini_get_base64(const dom_tree *doc, const char *section, const char *key,
                          void *out_buf, size_t max_len, size_t *out_len);

/**
 * @brief Decode a MIME Base64-encoded entry into an @c sbuf binary buffer.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @param out_bin Destination @c sbuf cleared and populated with decoded bytes.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int EXPORT ini_get_base64_sbuf(const dom_tree *doc, const char *section, const char *key,
                               sbuf *out_bin);

/**
 * @brief Encode raw binary bytes as hexadecimal text into an @c sbuf.
 *
 * @param data      Pointer to binary source bytes.
 * @param len       Length of @p data in bytes.
 * @param uppercase Non-zero for uppercase hex digits (`0-9A-F`), zero for lowercase.
 * @param out       Destination @c sbuf buffer (appended to).
 * @return `INI_OK` on success, `INI_ERR_INVALID` on bad inputs, or `INI_ERR_NOMEM`.
 */
int EXPORT ini_encode_hex(const void *data, size_t len, int uppercase, sbuf *out);

/**
 * @brief Decode hexadecimal text (with optional whitespace or `:` separators) into binary bytes.
 *
 * @param hex_str Pointer to hexadecimal text.
 * @param hex_len Length of @p hex_str in bytes.
 * @param out_bin Destination @c sbuf buffer (appended to).
 * @return `INI_OK` on success, `INI_ERR_DECODE` on malformed hex, or `INI_ERR_NOMEM`.
 */
int EXPORT ini_decode_hex(const char *hex_str, size_t hex_len, sbuf *out_bin);

/**
 * @brief Encode raw binary bytes as MIME Base64 text into an @c sbuf.
 *
 * @param data Pointer to binary source bytes.
 * @param len  Length of @p data in bytes.
 * @param out  Destination @c sbuf buffer (appended to).
 * @return `INI_OK` on success, `INI_ERR_INVALID` on bad inputs, or `INI_ERR_NOMEM`.
 */
int EXPORT ini_encode_base64(const void *data, size_t len, sbuf *out);

/**
 * @brief Decode MIME Base64 text (ignoring ASCII whitespace) into binary bytes.
 *
 * @param b64_str Pointer to Base64 text.
 * @param b64_len Length of @p b64_str in bytes.
 * @param out_bin Destination @c sbuf buffer (appended to).
 * @return `INI_OK` on success, `INI_ERR_DECODE` on malformed Base64, or `INI_ERR_NOMEM`.
 */
int EXPORT ini_decode_base64(const char *b64_str, size_t b64_len, sbuf *out_bin);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_ini.c
 * Beginner tutorial & benchmark for the comment-aware DOM INI parser.
 */
#endif /* INI_H */