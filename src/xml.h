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
 * @file xml.h
 * @brief ANSI & UTF-8 streaming (SAX) and hierarchical (DOM) XML parser header.
 *
 * Provides both a zero-DOM event-driven SAX parser for arbitrarily large XML
 * streams and a full DOM builder/serializer backed by @c dom_tree and @c sbuf.
 * Strictly compliant with ANSI C (C89/C90).
 */

#ifndef XML_H
#define XML_H

#include "libdglib.h"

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
#define XML_ENC_AUTO 0  /**< Skip UTF-8 BOM; preserve valid UTF-8 and transcode isolated Windows-1252/ANSI bytes */
#define XML_ENC_UTF8 1  /**< Strict UTF-8 validation (skips optional leading UTF-8 BOM) */
#define XML_ENC_ANSI 2  /**< Single-byte Windows-1252 / Latin-1 input transcoded to UTF-8 */
/** @} */

/** @name Parser Option Flags (Bitwise OR)
 *  @{
 */
#define XML_OPT_DEFAULT         0x00  /**< Ignore prolog/comments/PIs in DOM; trim whitespace-only text */
#define XML_OPT_KEEP_COMMENTS   0x01  /**< Retain `<!-- ... -->` comment nodes inside the root element */
#define XML_OPT_KEEP_PI         0x02  /**< Retain `<?target ...?>` processing instruction nodes inside root */
#define XML_OPT_KEEP_WHITESPACE 0x04  /**< Retain whitespace-only text nodes between elements */
/** @} */

/** @name Parse Status and Error Codes
 *  @{
 */
#define XML_OK               0   /**< Operation completed successfully */
#define XML_ERR_NOMEM       -1   /**< Memory allocation failure */
#define XML_ERR_IO          -2   /**< File open, read, write, or close I/O error */
#define XML_ERR_SYNTAX      -3   /**< Malformed XML markup, attribute, or document structure */
#define XML_ERR_ENTITY      -4   /**< Unknown, malformed, or out-of-range entity/character reference */
#define XML_ERR_ENCODING    -5   /**< Invalid UTF-8 byte sequence in strict UTF-8 mode */
#define XML_ERR_TAG_MISMATCH -6  /**< Closing tag name does not match the open element on the stack */
#define XML_ERR_UNCLOSED    -7   /**< Unexpected end of input while elements remain unclosed */
#define XML_ERR_ABORTED     -8   /**< Parsing aborted because a SAX callback returned non-zero */
#define XML_ERR_INVALID     -9   /**< Invalid NULL argument passed to an API entry point */
/** @} */

/**
 * @enum xml_type
 * @brief Node discriminator for payloads stored inside each @c dom_node.
 */
typedef enum xml_type {
    XML_ELEMENT = 0,  /**< XML element node (`<tag ...>...</tag>`) */
    XML_ATTRIBUTE,    /**< Element attribute child node (`name="value"`) */
    XML_TEXT,         /**< Decoded character data node */
    XML_CDATA,        /**< Unescaped `<![CDATA[...]]>` character data section */
    XML_COMMENT,      /**< XML comment node (`<!-- ... -->`) */
    XML_PI            /**< Processing instruction node (`<?target data?>`) */
} xml_type;

/**
 * @struct xml_node
 * @brief Payload stored inside each @c dom_node of a parsed or constructed XML tree.
 */
typedef struct xml_node {
    xml_type type;  /**< Node kind tag */
    sbuf *name;     /**< Tag name (`XML_ELEMENT`), attribute name (`XML_ATTRIBUTE`), PI target (`XML_PI`), or NULL */
    sbuf *value;    /**< Attribute value (`XML_ATTRIBUTE`), text/data (`XML_TEXT`/`XML_CDATA`/`XML_COMMENT`/`XML_PI`), or NULL */
} xml_node;

/**
 * @struct xml_sax_callbacks
 * @brief Event callback table for streaming SAX XML parsing.
 *
 * Any unused callback pointer may be set to NULL. Content callbacks must return
 * `0` to continue parsing or a non-zero integer to abort immediately with
 * `XML_ERR_ABORTED`.
 */
typedef struct xml_sax_callbacks {
    /** @brief Invoked when an opening tag `<name` is encountered. */
    int (*on_elem_start)(void *ctx, const char *name, size_t name_len);
    /** @brief Invoked for each parsed `name="val"` attribute on the current element. */
    int (*on_attr)(void *ctx, const char *name, size_t name_len,
                   const char *val, size_t val_len);
    /** @brief Invoked when the opening tag ends (`>` or `/>`). */
    int (*on_elem_open_end)(void *ctx, const char *name, size_t name_len,
                            int is_self_closing);
    /** @brief Invoked when an element closes (`</name>` or self-closing `/>`). */
    int (*on_elem_end)(void *ctx, const char *name, size_t name_len);
    /** @brief Invoked for decoded character data between tags. */
    int (*on_text)(void *ctx, const char *text, size_t len);
    /** @brief Invoked for `<![CDATA[...]]>` sections. */
    int (*on_cdata)(void *ctx, const char *data, size_t len);
    /** @brief Invoked for `<!-- ... -->` comments. */
    int (*on_comment)(void *ctx, const char *text, size_t len);
    /** @brief Invoked for `<?target data?>` processing instructions. */
    int (*on_pi)(void *ctx, const char *target, size_t target_len,
                 const char *data, size_t data_len);
    /** @brief Invoked when a syntax, encoding, entity, or I/O error occurs. */
    void (*on_error)(void *ctx, int err_code, size_t line, size_t col,
                     const char *msg);
} xml_sax_callbacks;

/**
 * @struct xml_error
 * @brief Optional diagnostic output populated by DOM parse functions.
 */
typedef struct xml_error {
    int code;       /**< Status or error code (`XML_OK` or negative `XML_ERR_*`) */
    size_t line;    /**< 1-based line number where the error occurred (0 if N/A) */
    size_t col;     /**< 1-based column number where the error occurred (0 if N/A) */
    char msg[128];  /**< NUL-terminated human-readable error description */
} xml_error;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Stream-parse an XML memory buffer using SAX event callbacks.
 *
 * @param src      Pointer to the XML character buffer.
 * @param len      Length of @p src in bytes.
 * @param cb       Optional table of SAX callbacks (may be NULL for validation-only).
 * @param user_ctx Opaque caller context pointer forwarded to callbacks.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int EXPORT xml_sax_parse_str(const char *src, size_t len,
                             const xml_sax_callbacks *cb, void *user_ctx,
                             int encoding, int options);

/**
 * @brief Stream-parse an XML document from an open `FILE *` stream using SAX callbacks.
 *
 * @param fp       Open readable stream positioned at the start of XML content.
 * @param cb       Optional table of SAX callbacks (may be NULL for validation-only).
 * @param user_ctx Opaque caller context pointer forwarded to callbacks.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int EXPORT xml_sax_parse_stream(FILE *fp,
                                const xml_sax_callbacks *cb, void *user_ctx,
                                int encoding, int options);

/**
 * @brief Open an XML file on disk and stream-parse it using SAX callbacks.
 *
 * @param filename Path to the XML file to read.
 * @param cb       Optional table of SAX callbacks (may be NULL for validation-only).
 * @param user_ctx Opaque caller context pointer forwarded to callbacks.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int EXPORT xml_sax_parse_file(const char *filename,
                              const xml_sax_callbacks *cb, void *user_ctx,
                              int encoding, int options);

/**
 * @brief Parse an XML memory buffer into a hierarchical @c dom_tree of @c xml_node payloads.
 *
 * @param src      Pointer to the XML character buffer.
 * @param len      Length of @p src in bytes.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @param err      Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *xml_parse_str(const char *src, size_t len,
                               int encoding, int options, xml_error *err);

/**
 * @brief Parse an XML document from an open `FILE *` stream into a @c dom_tree.
 *
 * @param fp       Open readable stream positioned at the start of XML content.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @param err      Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *xml_parse_stream(FILE *fp,
                                  int encoding, int options, xml_error *err);

/**
 * @brief Open and parse an XML file on disk into a @c dom_tree.
 *
 * @param filename Path to the XML file to read.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @param err      Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree EXPORT *xml_parse_file(const char *filename,
                                int encoding, int options, xml_error *err);

/**
 * @brief Allocate a detached `XML_ELEMENT` node with the given tag name.
 *
 * @param name Non-empty NUL-terminated element tag name.
 * @return Newly allocated @c xml_node payload pointer, or NULL on invalid input or OOM.
 */
xml_node EXPORT *xml_new_element(const char *name);

/**
 * @brief Allocate a detached `XML_ATTRIBUTE` node with the given name and value.
 *
 * @param name  Non-empty NUL-terminated attribute name.
 * @param value Attribute value string (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on invalid input or OOM.
 */
xml_node EXPORT *xml_new_attr(const char *name, const char *value);

/**
 * @brief Allocate a detached `XML_TEXT` node.
 *
 * @param text Text content (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on OOM.
 */
xml_node EXPORT *xml_new_text(const char *text);

/**
 * @brief Allocate a detached `XML_CDATA` node.
 *
 * @param data Raw CDATA content (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on OOM.
 */
xml_node EXPORT *xml_new_cdata(const char *data);

/**
 * @brief Allocate a detached `XML_COMMENT` node.
 *
 * @param text Comment text (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on OOM.
 */
xml_node EXPORT *xml_new_comment(const char *text);

/**
 * @brief Allocate a detached `XML_PI` processing instruction node.
 *
 * @param target Non-empty NUL-terminated processing instruction target.
 * @param data   Optional instruction payload (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on invalid input or OOM.
 */
xml_node EXPORT *xml_new_pi(const char *target, const char *data);

/**
 * @brief Release any @c sbuf strings owned by @p ptr and return the @c dom_node to its slab pool.
 *
 * Compatible with @c dom_kill() and @c dom_delete() destructor callbacks.
 *
 * @param ptr Pointer to an @c xml_node payload (NULL-safe).
 */
void EXPORT xml_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping xml_freenode() for dom_clear(), dom_kill(), and dom_delete().
 *
 * @param ptr      Pointer to an @c xml_node payload (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT xml_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Destroy an entire XML @c dom_tree and all contained @c xml_node payloads.
 *
 * @param doc Target XML DOM tree to destroy (NULL-safe).
 */
void EXPORT xml_kill(dom_tree *doc);

/**
 * @brief Return the root `XML_ELEMENT` node of an XML DOM tree.
 *
 * @param doc Source XML DOM tree.
 * @return Root @c xml_node pointer, or NULL if @p doc is NULL or empty.
 */
xml_node EXPORT *xml_root(const dom_tree *doc);

/**
 * @brief Return the first `XML_ATTRIBUTE` child node of @p elem.
 *
 * @param elem Target `XML_ELEMENT` node.
 * @return First attribute @c xml_node, or NULL if @p elem has no attributes.
 */
xml_node EXPORT *xml_first_attr(const xml_node *elem);

/**
 * @brief Return the next `XML_ATTRIBUTE` sibling following @p attr.
 *
 * @param attr Current `XML_ATTRIBUTE` node.
 * @return Next attribute @c xml_node, or NULL if none remain.
 */
xml_node EXPORT *xml_next_attr(const xml_node *attr);

/**
 * @brief Find an attribute node on @p elem by exact attribute name.
 *
 * @param elem Target `XML_ELEMENT` node.
 * @param name NUL-terminated attribute name to look up.
 * @return Matching `XML_ATTRIBUTE` node, or NULL if not found.
 */
xml_node EXPORT *xml_get_attr(const xml_node *elem, const char *name);

/**
 * @brief Retrieve the NUL-terminated string value of an attribute on @p elem.
 *
 * @param elem     Target `XML_ELEMENT` node.
 * @param name     NUL-terminated attribute name to look up.
 * @param fallback Value returned if the attribute is not present.
 * @return NUL-terminated attribute value, or @p fallback.
 */
const char EXPORT *xml_get_attr_cstr(const xml_node *elem, const char *name,
                                     const char *fallback);

/**
 * @brief Create or update an attribute on @p elem inside @p doc.
 *
 * Keeps `XML_ATTRIBUTE` child nodes grouped ahead of element/text children.
 *
 * @param doc   Owning XML DOM tree.
 * @param elem  Target `XML_ELEMENT` node.
 * @param name  Non-empty NUL-terminated attribute name.
 * @param value Attribute value string (NULL is stored as `""`).
 * @return Created or updated `XML_ATTRIBUTE` node, or NULL on error.
 */
xml_node EXPORT *xml_set_attr(dom_tree *doc, xml_node *elem,
                              const char *name, const char *value);

/**
 * @brief Remove and free a named attribute from @p elem inside @p doc.
 *
 * @param doc  Owning XML DOM tree.
 * @param elem Target `XML_ELEMENT` node.
 * @param name NUL-terminated attribute name to remove.
 * @return `0` on success, or `-1` if the attribute or arguments are invalid.
 */
int EXPORT xml_remove_attr(dom_tree *doc, xml_node *elem, const char *name);

/**
 * @brief Return the first direct child node of type `XML_ELEMENT` under @p parent.
 *
 * @param parent Parent `XML_ELEMENT` node.
 * @return First child element @c xml_node, or NULL if none exists.
 */
xml_node EXPORT *xml_first_child_elem(const xml_node *parent);

/**
 * @brief Return the next following sibling node of type `XML_ELEMENT` after @p elem.
 *
 * @param elem Reference @c xml_node.
 * @return Next sibling element @c xml_node, or NULL if none exists.
 */
xml_node EXPORT *xml_next_sibling_elem(const xml_node *elem);

/**
 * @brief Find the first direct child element of @p parent with tag name @p tag_name.
 *
 * @param parent   Parent `XML_ELEMENT` node.
 * @param tag_name NUL-terminated child element tag name.
 * @return Matching child `XML_ELEMENT` node, or NULL if not found.
 */
xml_node EXPORT *xml_find_elem(const xml_node *parent, const char *tag_name);

/**
 * @brief Append all direct `XML_TEXT` and `XML_CDATA` child contents of @p elem into @p out.
 *
 * @param elem Source @c xml_node.
 * @param out  Destination @c sbuf buffer (appended to).
 * @return `0` on success, or `-1` on NULL arguments or allocation failure.
 */
int EXPORT xml_elem_text(const xml_node *elem, sbuf *out);

/**
 * @brief Return the NUL-terminated string of the first direct `XML_TEXT` or `XML_CDATA` child of @p elem.
 *
 * @param elem     Source @c xml_node.
 * @param fallback Value returned if @p elem has no text or CDATA child.
 * @return NUL-terminated text pointer, or @p fallback.
 */
const char EXPORT *xml_elem_text_cstr(const xml_node *elem, const char *fallback);

/**
 * @brief Serialize an XML DOM tree into an @c sbuf string buffer.
 *
 * @param doc    Source XML DOM tree.
 * @param out    Destination @c sbuf buffer (appended to).
 * @param pretty Non-zero to emit 2-space indented pretty-printed XML, `0` for compact output.
 * @return `XML_OK` on success, `XML_ERR_INVALID` on NULL arguments, or `XML_ERR_NOMEM`.
 */
int EXPORT xml_to_sbuf(const dom_tree *doc, sbuf *out, int pretty);

/**
 * @brief Serialize an XML DOM tree and write it to an open `FILE *` stream.
 *
 * @param doc    Source XML DOM tree.
 * @param fp     Open writable stream.
 * @param pretty Non-zero to emit indented pretty-printed XML with a trailing newline.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int EXPORT xml_dump(const dom_tree *doc, FILE *fp, int pretty);

/**
 * @brief Print an ASCII directory-style hierarchy dump of an XML DOM tree to @p fp.
 *
 * @param doc Source XML DOM tree (NULL-safe).
 * @param fp  Open writable stream (NULL-safe).
 */
void EXPORT xml_dump_tree(const dom_tree *doc, FILE *fp);

/**
 * @brief Serialize an XML DOM tree and save it to a file on disk.
 *
 * Uses @p filename when non-NULL; otherwise falls back to @p wfilename on Windows.
 *
 * @param doc       Source XML DOM tree.
 * @param filename  Narrow multibyte destination path (checked first if non-NULL).
 * @param wfilename Wide-character destination path used on Windows when @p filename is NULL.
 * @param pretty    Non-zero to emit indented pretty-printed XML, `0` for compact output.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int EXPORT xml_dump_tofile(const dom_tree *doc, const char *filename,
                           const wchar_t *wfilename, int pretty);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_xml.c
 * Beginner tutorial & benchmark for the libdglib SAX and DOM XML parser.
 */
#endif /* XML_H */