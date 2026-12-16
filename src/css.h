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
 *
 * comment-aware CSS stylesheet parser & serializer header (backed by dom & sbuf)
 * strict ANSI C (C89/C90)
 ******************************************************************************/

/**
 * @file css.h
 * @brief Comment-preserving CSS stylesheet DOM parser, query/mutation API,
 *        and pretty/minified serializer backed by @c dom_tree and @c sbuf.
 */

#ifndef CSS_H
#define CSS_H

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

/** @name Parser Option Flags
 *  Bitwise OR flags passed to css_parse_str(), css_parse_stream(), and css_parse_file().
 *  @{
 */
#define CSS_OPT_DEFAULT        0x00 /**< Preserve standalone and same-line trailing comments */
#define CSS_OPT_STRIP_COMMENTS 0x01 /**< Discard all CSS comments during parsing */
/** @} */

/** @name Status and Error Codes
 *  @{
 */
#define CSS_OK              0 /**< Operation completed successfully */
#define CSS_ERR_NOMEM      -1 /**< Memory allocation failure */
#define CSS_ERR_IO         -2 /**< File open, read, write, or flush I/O failure */
#define CSS_ERR_SYNTAX     -3 /**< Malformed CSS rule, selector, \@rule, or declaration */
#define CSS_ERR_UNCLOSED   -4 /**< Unterminated comment, string, parenthesis, bracket, or block */
#define CSS_ERR_INVALID    -5 /**< NULL pointer or invalid argument */
/** @} */

/**
 * @enum css_type
 * @brief Discriminator identifying the syntactic role of a @ref css_node in the DOM tree.
 */
typedef enum css_type {
    CSS_STYLESHEET = 0, /**< Root container node representing an entire stylesheet */
    CSS_RULE,           /**< Qualified rule: @c selector { declarations... } */
    CSS_DECLARATION,    /**< Property declaration: @c property: value [!important]; */
    CSS_AT_RULE,        /**< At-rule: statement (@c \@import ...;) or block (@c \@media ... { ... }) */
    CSS_COMMENT         /**< Standalone block comment node */
} css_type;

/**
 * @struct css_node
 * @brief Payload stored inside each @c dom_node of a parsed CSS stylesheet tree.
 */
typedef struct css_node {
    css_type type;         /**< Syntactic node category */
    sbuf *name;            /**< Selector (RULE), property (DECL), or keyword without '\@' (AT_RULE) */
    sbuf *value;           /**< Property value (DECL), prelude (AT_RULE), or comment body (COMMENT) */
    sbuf *inline_comment;  /**< Optional same-line trailing comment text after ';' (DECL), or NULL */
    int important;         /**< Non-zero if declaration carries @c !important */
    int is_block;          /**< Non-zero if @c CSS_AT_RULE encloses a @c { ... } child block */
} css_node;

/**
 * @struct css_error
 * @brief Diagnostic error code, 1-based source location, and human-readable message.
 */
typedef struct css_error {
    int code;       /**< Status or error code (@ref CSS_OK on success) */
    size_t line;    /**< 1-based source line number where the error occurred */
    size_t col;     /**< 1-based source column number where the error occurred */
    char msg[128];  /**< NUL-terminated diagnostic description */
} css_error;

#ifdef __cplusplus
extern "C" {
#endif

/*
 * parsing routines (string, stream, and ANSI / UTF-16LE file path)
 */

/**
 * @brief Parse an in-memory CSS buffer into a hierarchical @c dom_tree.
 * @param src     Pointer to UTF-8/ASCII CSS source bytes (optional leading UTF-8 BOM is skipped).
 * @param len     Byte length of @p src.
 * @param options Bitwise OR combination of @c CSS_OPT_* flags.
 * @param err     Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree whose root is a @ref CSS_STYLESHEET node,
 *         or NULL on syntax, unclosed-construct, invalid-argument, or memory error.
 */
dom_tree EXPORT *css_parse_str(const char *src, size_t len, int options, css_error *err);

/**
 * @brief Read an open @c FILE stream to EOF and parse its contents as a CSS stylesheet.
 * @param fp      Readable binary/text stream positioned at the start of CSS input.
 * @param options Bitwise OR combination of @c CSS_OPT_* flags.
 * @param err     Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree on success, or NULL on I/O, parse, or memory error.
 */
dom_tree EXPORT *css_parse_stream(FILE *fp, int options, css_error *err);

/**
 * @brief Open a CSS file by narrow or wide path and parse it into a @c dom_tree.
 *
 * Uses @p filename when non-NULL; otherwise falls back to @p wfilename on Windows.
 *
 * @param filename  Narrow NUL-terminated file path, or NULL to use @p wfilename.
 * @param wfilename Wide NUL-terminated file path (Windows @c _wfopen), or NULL.
 * @param options   Bitwise OR combination of @c CSS_OPT_* flags.
 * @param err       Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree on success, or NULL on I/O, parse, or memory error.
 */
dom_tree EXPORT *css_parse_file(const char *filename, const wchar_t *wfilename,
                                int options, css_error *err);

/*
 * DOM node constructors, destructor, and tree cleanup
 */

/**
 * @brief Allocate and initialize a root @ref CSS_STYLESHEET node.
 * @return User-space pointer to the new @ref css_node, or NULL on allocation failure.
 */
css_node EXPORT *css_new_stylesheet(void);

/**
 * @brief Allocate and initialize a @ref CSS_RULE node with the given selector text.
 * @param selector Non-NULL selector string (e.g., @c "body" or @c "h1, h2").
 * @return User-space pointer to the new @ref css_node, or NULL if @p selector is NULL
 *         or memory allocation fails.
 */
css_node EXPORT *css_new_rule(const char *selector);

/**
 * @brief Allocate and initialize a @ref CSS_DECLARATION node.
 * @param prop      Non-NULL CSS property name (e.g., @c "color").
 * @param value     Non-NULL CSS property value without trailing @c !important.
 * @param important Non-zero to mark the declaration as @c !important, 0 otherwise.
 * @return User-space pointer to the new @ref css_node, or NULL on invalid input
 *         or memory allocation fails.
 */
css_node EXPORT *css_new_declaration(const char *prop, const char *value, int important);

/**
 * @brief Allocate and initialize a @ref CSS_AT_RULE node.
 * @param name     Non-NULL at-rule identifier without leading @c '\@' (e.g., @c "media").
 * @param prelude  Optional at-rule prelude string (NULL is treated as @c "").
 * @param is_block Non-zero if the at-rule encloses a @c { ... } block, 0 if statement-terminated.
 * @return User-space pointer to the new @ref css_node, or NULL if @p name is NULL
 *         or memory allocation fails.
 */
css_node EXPORT *css_new_at_rule(const char *name, const char *prelude, int is_block);

/**
 * @brief Allocate and initialize a standalone @ref CSS_COMMENT node.
 * @param text Inner comment text excluding outer delimiters (NULL is treated as @c "").
 * @return User-space pointer to the new @ref css_node, or NULL on allocation failure.
 */
css_node EXPORT *css_new_comment(const char *text);

/**
 * @brief Release all @c sbuf buffers owned by @p ptr and return the @ref css_node to the DOM pool.
 * @param ptr User-space @ref css_node pointer (NULL-safe).
 */
void EXPORT css_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping css_freenode() for dom_clear(), dom_kill(), and dom_delete().
 * @param ptr      Pointer to a @ref css_node (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT css_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Destroy an entire CSS @c dom_tree and release all associated nodes and buffers.
 * @param doc Target CSS DOM tree (NULL-safe).
 */
void EXPORT css_kill(dom_tree *doc);

/*
 * navigation, selector matching, and property query/mutation helpers
 */

/**
 * @brief Retrieve the root @ref CSS_STYLESHEET node of @p doc.
 * @param doc Source CSS DOM tree.
 * @return Pointer to the root @ref css_node, or NULL if @p doc is NULL or empty.
 */
css_node EXPORT *css_root(const dom_tree *doc);

/**
 * @brief Test whether a comma-separated selector list contains @p single_selector.
 *
 * Splits @p selector_list only on top-level commas outside quotes, parentheses,
 * and attribute brackets, comparing trimmed segments by exact match.
 *
 * @param selector_list   Comma-separated selector list (e.g., @c "h1, .title, a[data-x=\",\"]").
 * @param single_selector Target single selector to match (leading/trailing whitespace ignored).
 * @return 1 if @p single_selector matches one of the list entries, 0 otherwise.
 */
int EXPORT css_selector_list_match(const char *selector_list, const char *single_selector);

/**
 * @brief Find the first direct child @ref CSS_RULE under @p scope matching @p selector.
 * @param scope    Parent container node (e.g., css_root() or a block @ref CSS_AT_RULE).
 * @param selector Exact selector string or single selector within a comma-separated rule list.
 * @return Matching @ref CSS_RULE node, or NULL if not found or arguments are invalid.
 */
css_node EXPORT *css_find_rule(const css_node *scope, const char *selector);

/**
 * @brief Find the first direct child @ref CSS_AT_RULE under @p scope matching @p name.
 * @param scope          Parent container node (e.g., css_root() or a block @ref CSS_AT_RULE).
 * @param name           Case-insensitive at-rule identifier without @c '\@' (e.g., @c "media").
 * @param prelude_substr Optional substring required within the prelude (NULL or @c "" matches any).
 * @return Matching @ref CSS_AT_RULE node, or NULL if not found or arguments are invalid.
 */
css_node EXPORT *css_find_at_rule(const css_node *scope, const char *name,
                                  const char *prelude_substr);

/**
 * @brief Retrieve the effective @ref CSS_DECLARATION node for @p prop inside @p rule_or_at.
 *
 * Matches property names case-insensitively and returns the last matching
 * declaration in source order in accordance with CSS cascade rules.
 *
 * @param rule_or_at Container node (@ref CSS_RULE or declaration-bearing @ref CSS_AT_RULE).
 * @param prop       Case-insensitive CSS property name.
 * @return Matching @ref CSS_DECLARATION node, or NULL if not found.
 */
css_node EXPORT *css_get_decl(const css_node *rule_or_at, const char *prop);

/**
 * @brief Retrieve the value string of @p prop inside @p rule_or_at, or @p fallback if absent.
 * @param rule_or_at Container node (@ref CSS_RULE or declaration-bearing @ref CSS_AT_RULE).
 * @param prop       Case-insensitive CSS property name.
 * @param fallback   Default string returned when @p prop is not set.
 * @return Pointer to the internal NUL-terminated property value string, or @p fallback.
 */
const char EXPORT *css_get_prop(const css_node *rule_or_at, const char *prop,
                                const char *fallback);

/**
 * @brief Set or update property @p prop on @p rule_or_at inside @p doc.
 *
 * If a declaration for @p prop already exists, updates its value and @p important
 * flag in place while preserving any trailing @c inline_comment; otherwise appends
 * a new @ref CSS_DECLARATION child.
 *
 * @param doc        Owning CSS DOM tree.
 * @param rule_or_at Target container node (@ref CSS_RULE or block @ref CSS_AT_RULE).
 * @param prop       CSS property name.
 * @param value      CSS property value string (excluding @c !important).
 * @param important  Non-zero to set @c !important, 0 otherwise.
 * @return Pointer to the updated or newly created @ref CSS_DECLARATION node, or NULL on error.
 */
css_node EXPORT *css_set_prop(dom_tree *doc, css_node *rule_or_at,
                              const char *prop, const char *value, int important);

/**
 * @brief Remove all declarations matching @p prop (case-insensitively) from @p rule_or_at.
 * @param doc        Owning CSS DOM tree.
 * @param rule_or_at Target container node.
 * @param prop       Case-insensitive CSS property name to remove.
 * @return 0 if at least one declaration was removed, or -1 if none matched or arguments are invalid.
 */
int EXPORT css_remove_prop(dom_tree *doc, css_node *rule_or_at, const char *prop);

/*
 * serialization (pretty = 1 formatted, pretty = 0 minified) & AST dump
 */

/**
 * @brief Serialize the CSS DOM tree @p doc into @p out.
 * @param doc    Source CSS DOM tree.
 * @param out    Destination dynamic string buffer (appended to existing content).
 * @param pretty Non-zero for indented multi-line formatting, 0 for compact minified CSS.
 * @return @ref CSS_OK on success, @ref CSS_ERR_INVALID if arguments are NULL or a node type is
 *         invalid, or @ref CSS_ERR_NOMEM on buffer growth failure.
 */
int EXPORT css_to_sbuf(const dom_tree *doc, sbuf *out, int pretty);

/**
 * @brief Serialize @p doc and write the resulting CSS text to an open @c FILE stream.
 * @param doc    Source CSS DOM tree.
 * @param fp     Writable output stream.
 * @param pretty Non-zero for indented multi-line formatting, 0 for compact minified CSS.
 * @return @ref CSS_OK on success, or @ref CSS_ERR_INVALID, @ref CSS_ERR_NOMEM, or @ref CSS_ERR_IO.
 */
int EXPORT css_save_stream(const dom_tree *doc, FILE *fp, int pretty);

/**
 * @brief Serialize @p doc and save it to a file specified by narrow or wide path.
 * @param doc       Source CSS DOM tree.
 * @param filename  Narrow NUL-terminated destination path, or NULL to use @p wfilename.
 * @param wfilename Wide NUL-terminated destination path (Windows @c _wfopen), or NULL.
 * @param pretty    Non-zero for indented multi-line formatting, 0 for compact minified CSS.
 * @return @ref CSS_OK on success, or @ref CSS_ERR_INVALID, @ref CSS_ERR_NOMEM, or @ref CSS_ERR_IO.
 */
int EXPORT css_save_file(const dom_tree *doc, const char *filename,
                         const wchar_t *wfilename, int pretty);

/**
 * @brief Render an ASCII directory-style diagnostic dump of the CSS DOM tree @p doc to @p fp.
 * @param doc Source CSS DOM tree to inspect.
 * @param fp  Writable destination stream.
 * @see css_save_file
 */
void EXPORT css_dump_tree(const dom_tree *doc, FILE *fp);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_css.c
 * Beginner tutorial & benchmark for the comment-aware DOM CSS parser
 */
#endif /* CSS_H */