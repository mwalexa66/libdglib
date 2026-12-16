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
 * @file httpconf.h
 * @brief Recursive, comment-aware Apache httpd.conf SAX and DOM parser interface.
 *
 * Provides both a streaming SAX-style recursive parser and an indexed DOM AST
 * backed by @c dom, @c sbuf, and @c htab with source-file provenance tracking
 * and round-trip serialization. Strictly compliant with ANSI C (C89/C90).
 */

#ifndef HTTPCONF_H
#define HTTPCONF_H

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

/** @brief Attach resolved included files as subtrees under @c HTTPD_INCLUDE nodes (default). */
#define HTTPD_OPT_INCLUDE_SUBTREE 0x00

/** @brief Splice included nodes directly inline into the enclosing scope. */
#define HTTPD_OPT_INCLUDE_FLATTEN 0x01

/** @brief Record @c Include / @c IncludeOptional directives without recursing into files. */
#define HTTPD_OPT_NO_INCLUDES     0x02

/** @brief Omit standalone comments and blank lines when constructing the DOM. */
#define HTTPD_OPT_STRIP_COMMENTS  0x04

/** @brief Operation completed successfully. */
#define HTTPD_OK                    0

/** @brief Out-of-memory allocation failure. */
#define HTTPD_ERR_NOMEM            -1

/** @brief File open, seek, read, or write I/O error. */
#define HTTPD_ERR_IO               -2

/** @brief Configuration syntax error (unterminated quote, malformed tag, etc.). */
#define HTTPD_ERR_SYNTAX           -3

/** @brief Unclosed @c \<Section\> block encountered at end of file. */
#define HTTPD_ERR_UNCLOSED         -4

/** @brief Closing @c \</Section\> tag does not match the active opening section. */
#define HTTPD_ERR_SECTION_MISMATCH -5

/** @brief Recursive @c Include cycle or maximum include depth exceeded. */
#define HTTPD_ERR_CIRCULAR_INCLUDE -6

/** @brief Required non-wildcard @c Include target file does not exist. */
#define HTTPD_ERR_INCLUDE_MISSING  -7

/** @brief Parsing aborted early by a non-zero SAX callback return value. */
#define HTTPD_ERR_ABORTED          -8

/** @brief Invalid argument or disallowed DOM operation. */
#define HTTPD_ERR_INVALID          -9

/**
 * @enum httpd_node_type
 * @brief Discriminator identifying the role of an @c httpd_node in the DOM tree.
 */
typedef enum httpd_node_type {
    HTTPD_ROOT = 0,      /**< Top-level configuration root container */
    HTTPD_DIRECTIVE,     /**< Standard directive: @c Name @c arg1 @c arg2 ... */
    HTTPD_SECTION,       /**< Block container: @c \<Section arg1 ...\> ... @c \</Section\> */
    HTTPD_INCLUDE,       /**< @c Include or @c IncludeOptional directive */
    HTTPD_INCLUDED_FILE, /**< Resolved file wrapper inside @c HTTPD_INCLUDE (subtree mode) */
    HTTPD_COMMENT,       /**< Standalone @c \# comment line */
    HTTPD_BLANK          /**< Blank or whitespace-only line */
} httpd_node_type;

/**
 * @struct httpd_file
 * @brief Source file provenance and dirty-tracking metadata record.
 */
typedef struct httpd_file {
    size_t file_id;               /**< Zero-based file index (0 = root input, 1..N = includes) */
    sbuf *path;                   /**< Resolved filesystem path or @c "\<memory\>" */
    size_t include_depth;         /**< Nesting depth (0 for root, +1 per nested @c Include) */
    int dirty;                    /**< Non-zero when nodes belonging to this file were mutated */
    struct httpd_node *file_root; /**< @c HTTPD_ROOT or @c HTTPD_INCLUDED_FILE subtree root */
} httpd_file;

/**
 * @struct httpd_node
 * @brief DOM AST node payload stored inside each @c dom_node.
 */
typedef struct httpd_node {
    httpd_node_type type;         /**< Node classification tag */
    sbuf *name;                   /**< Directive/section/include name, or NULL for comments/blanks */
    sbuf **args;                  /**< Array of parsed argument @c sbuf pointers (NULL if @c argc == 0) */
    size_t argc;                  /**< Number of parsed arguments in @c args */
    sbuf *raw_text;               /**< Comment body (@c HTTPD_COMMENT) or file path (@c HTTPD_INCLUDED_FILE) */
    size_t file_id;               /**< Source file index into @c httpd_conf::files */
    size_t line_no;               /**< 1-based starting line number in the source file */
    struct httpd_node *next_same; /**< Intrusive linked list of nodes sharing the same directive/section name */
} httpd_node;

/**
 * @struct httpd_error
 * @brief Diagnostic error report populated when parsing fails.
 */
typedef struct httpd_error {
    int code;       /**< Negative @c HTTPD_ERR_* status code */
    size_t line;    /**< 1-based line number where the error occurred (0 if file-level) */
    char file[260]; /**< NUL-terminated path or label of the offending source file */
    char msg[160];  /**< NUL-terminated human-readable error description */
} httpd_error;

/**
 * @struct httpd_sax_callbacks
 * @brief Event callback table for the recursive streaming SAX parser.
 *
 * Any unused callback pointer may be set to @c NULL. Event handlers return @c 0
 * to continue parsing or a non-zero integer to abort immediately with
 * @c HTTPD_ERR_ABORTED.
 */
typedef struct httpd_sax_callbacks {
    int (*on_file_enter)(void *ctx, const httpd_file *file); /**< Invoked upon entering a root or included file */
    int (*on_file_exit)(void *ctx, const httpd_file *file);  /**< Invoked upon finishing a file cleanly */
    int (*on_directive)(void *ctx, const httpd_file *file, size_t line_no,
                        const char *name, const sbuf * const *args, size_t argc); /**< Invoked for standard directives */
    int (*on_section_start)(void *ctx, const httpd_file *file, size_t line_no,
                            const char *name, const sbuf * const *args, size_t argc); /**< Invoked on opening @c \<Section\> */
    int (*on_section_end)(void *ctx, const httpd_file *file, size_t line_no,
                          const char *name); /**< Invoked on closing @c \</Section\> */
    int (*on_include)(void *ctx, const httpd_file *file, size_t line_no,
                      const char *pattern, int is_optional); /**< Invoked for @c Include / @c IncludeOptional */
    int (*on_comment)(void *ctx, const httpd_file *file, size_t line_no,
                      const char *text); /**< Invoked for standalone @c \# comment lines */
    int (*on_blank)(void *ctx, const httpd_file *file, size_t line_no); /**< Invoked for blank lines */
    void (*on_error)(void *ctx, const httpd_error *err); /**< Invoked whenever a parse or I/O error is raised */
} httpd_sax_callbacks;

/**
 * @struct httpd_conf
 * @brief Complete parsed Apache configuration handle combining DOM, hash index, and file table.
 */
typedef struct httpd_conf {
    dom_tree *tree;     /**< Hierarchical DOM abstract syntax tree */
    htab *index;        /**< Case-insensitive hash index mapping name to head @c httpd_node* */
    httpd_file **files; /**< Dynamic table of source file records indexed by @c file_id */
    size_t file_count;  /**< Number of registered source files */
    size_t file_cap;    /**< Allocated capacity of the @c files array */
    sbuf *server_root;  /**< Dynamically captured @c ServerRoot path (empty if unset) */
    int options;        /**< Bitwise OR of @c HTTPD_OPT_* flags used during parsing */
    void *user_ctx;     /**< Opaque caller context pointer */
} httpd_conf;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parse an in-memory Apache configuration buffer using streaming SAX callbacks.
 *
 * @param src      Pointer to configuration text bytes (must be non-NULL).
 * @param len      Length of @p src in bytes.
 * @param base_dir Base directory used to resolve relative @c Include paths when @c ServerRoot is unset (NULL defaults to @c ".").
 * @param cb       Optional SAX callback table (may be NULL).
 * @param user_ctx Opaque user context pointer forwarded to all SAX callbacks.
 * @param options  Bitwise OR of @c HTTPD_OPT_* flags.
 * @param err      Optional diagnostic structure populated on failure (may be NULL).
 * @return @c HTTPD_OK on success, or a negative @c HTTPD_ERR_* code on failure.
 */
int EXPORT httpd_sax_parse_str(const char *src, size_t len, const char *base_dir,
                               const httpd_sax_callbacks *cb, void *user_ctx,
                               int options, httpd_error *err);

/**
 * @brief Parse an Apache configuration file from disk using streaming SAX callbacks.
 *
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param cb        Optional SAX callback table (may be NULL).
 * @param user_ctx  Opaque user context pointer forwarded to all SAX callbacks.
 * @param options   Bitwise OR of @c HTTPD_OPT_* flags.
 * @param err       Optional diagnostic structure populated on failure (may be NULL).
 * @return @c HTTPD_OK on success, or a negative @c HTTPD_ERR_* code on failure.
 */
int EXPORT httpd_sax_parse_file(const char *filename, const wchar_t *wfilename,
                                const httpd_sax_callbacks *cb, void *user_ctx,
                                int options, httpd_error *err);

/**
 * @brief Parse an in-memory Apache configuration buffer into an indexed DOM handle.
 *
 * @param src      Pointer to configuration text bytes (must be non-NULL).
 * @param len      Length of @p src in bytes.
 * @param base_dir Base directory used to resolve relative @c Include paths when @c ServerRoot is unset.
 * @param options  Bitwise OR of @c HTTPD_OPT_* flags.
 * @param err      Optional diagnostic structure populated on failure (may be NULL).
 * @return Newly allocated @c httpd_conf handle on success, or NULL on failure.
 */
httpd_conf EXPORT *httpd_parse_str(const char *src, size_t len, const char *base_dir,
                                   int options, httpd_error *err);

/**
 * @brief Parse an Apache configuration file from disk into an indexed DOM handle.
 *
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param options   Bitwise OR of @c HTTPD_OPT_* flags.
 * @param err       Optional diagnostic structure populated on failure (may be NULL).
 * @return Newly allocated @c httpd_conf handle on success, or NULL on failure.
 */
httpd_conf EXPORT *httpd_parse_file(const char *filename, const wchar_t *wfilename,
                                    int options, httpd_error *err);

/**
 * @brief Destroy a configuration handle, freeing its DOM tree, hash index, and file records.
 *
 * @param conf Configuration handle to destroy (NULL-safe).
 */
void EXPORT httpd_kill(httpd_conf *conf);

/**
 * @brief Return the root @c HTTPD_ROOT DOM node of a parsed configuration.
 *
 * @param conf Configuration handle.
 * @return Pointer to the root @c httpd_node, or NULL if @p conf is NULL.
 */
httpd_node EXPORT *httpd_root(const httpd_conf *conf);

/**
 * @brief Look up the first directive, section, or include matching @p name (case-insensitive).
 *
 * @param conf Configuration handle.
 * @param name Directive or section name to search for.
 * @return Head @c httpd_node in the match chain, or NULL if not found.
 * @sa httpd_next_match()
 */
httpd_node EXPORT *httpd_find_first(const httpd_conf *conf, const char *name);

/**
 * @brief Advance to the next node sharing the same directive or section name.
 *
 * @param node Current @c httpd_node returned by httpd_find_first() or a prior httpd_next_match().
 * @return Next matching @c httpd_node, or NULL at the end of the chain.
 */
httpd_node EXPORT *httpd_next_match(const httpd_node *node);

/**
 * @brief Retrieve the source file metadata record from which @p node originated.
 *
 * @param conf Configuration handle.
 * @param node Target DOM node.
 * @return Pointer to the owning @c httpd_file record, or NULL if invalid.
 */
const httpd_file EXPORT *httpd_node_file(const httpd_conf *conf, const httpd_node *node);

/**
 * @brief Return the NUL-terminated C string of argument @p idx on @p node.
 *
 * @param node Target DOM node.
 * @param idx  Zero-based argument index.
 * @return NUL-terminated argument string, or NULL if @p node is NULL or @p idx is out of range.
 */
const char EXPORT *httpd_get_arg(const httpd_node *node, size_t idx);

/**
 * @brief Allocate a detached @c HTTPD_DIRECTIVE node with the given name and arguments.
 *
 * @param name Directive name (must be non-NULL and non-empty).
 * @param argv Array of @p argc argument C strings (may be NULL if @p argc == 0).
 * @param argc Number of arguments in @p argv.
 * @return Newly allocated @c httpd_node, or NULL on invalid input or OOM.
 */
httpd_node EXPORT *httpd_new_directive(const char *name, const char **argv, size_t argc);

/**
 * @brief Allocate a detached @c HTTPD_SECTION container node with the given name and arguments.
 *
 * @param name Section tag name (must be non-NULL and non-empty).
 * @param argv Array of @p argc header argument C strings (may be NULL if @p argc == 0).
 * @param argc Number of arguments in @p argv.
 * @return Newly allocated @c httpd_node, or NULL on invalid input or OOM.
 */
httpd_node EXPORT *httpd_new_section(const char *name, const char **argv, size_t argc);

/**
 * @brief Allocate a detached @c HTTPD_COMMENT node.
 *
 * @param text Comment text excluding the leading @c '#' prefix (NULL is treated as empty).
 * @return Newly allocated @c httpd_node, or NULL on OOM.
 */
httpd_node EXPORT *httpd_new_comment(const char *text);

/**
 * @brief Allocate a detached @c HTTPD_BLANK line node.
 *
 * @return Newly allocated @c httpd_node, or NULL on OOM.
 */
httpd_node EXPORT *httpd_new_blank(void);

/**
 * @brief Free a detached @c httpd_node and all of its owned strings.
 *
 * @note If the node is attached to an @c httpd_conf tree, call httpd_remove_node()
 *       instead so the DOM links and secondary hash index stay consistent.
 *
 * @param ptr Pointer to an @c httpd_node (NULL-safe).
 */
void EXPORT httpd_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping httpd_freenode() for dom_clear(), dom_kill(), and dom_delete().
 *
 * @param ptr      Pointer to an @c httpd_node (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT httpd_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Append a detached child node (or subtree) under @p parent, updating the index and dirty flag.
 *
 * @param conf   Configuration handle.
 * @param parent Parent container node (@c HTTPD_ROOT, @c HTTPD_SECTION, @c HTTPD_INCLUDE, or @c HTTPD_INCLUDED_FILE).
 * @param child  Detached child node to attach.
 * @return @c HTTPD_OK on success, or @c HTTPD_ERR_INVALID on invalid arguments.
 */
int EXPORT httpd_append_node(httpd_conf *conf, httpd_node *parent, httpd_node *child);

/**
 * @brief Replace the argument list of an existing directive, section, or include node.
 *
 * @param conf Configuration handle.
 * @param node Target node to update.
 * @param argv Array of @p argc replacement argument C strings (may be NULL if @p argc == 0).
 * @param argc Number of arguments in @p argv.
 * @return @c HTTPD_OK on success, @c HTTPD_ERR_INVALID on bad arguments, or @c HTTPD_ERR_NOMEM on OOM.
 */
int EXPORT httpd_set_directive_args(httpd_conf *conf, httpd_node *node,
                                    const char **argv, size_t argc);

/**
 * @brief Remove @p node and all of its descendants from the DOM tree, updating the index and dirty flags.
 *
 * @param conf Configuration handle.
 * @param node Target node to remove (must not be @c httpd_root(conf)).
 * @return @c HTTPD_OK on success, or @c HTTPD_ERR_INVALID if @p conf or @p node is invalid.
 */
int EXPORT httpd_remove_node(httpd_conf *conf, httpd_node *node);

/**
 * @brief Serialize @p subtree (or the entire configuration when @p subtree is NULL) into @p out.
 *
 * @param conf            Configuration handle.
 * @param subtree         Subtree root whose children will be serialized, or NULL for @c httpd_root(conf).
 * @param out             Destination @c sbuf buffer (appended to, not cleared).
 * @param expand_includes Non-zero to inline resolved @c HTTPD_INCLUDE subtrees, zero to emit the @c Include directive line only.
 * @return @c HTTPD_OK on success, or @c HTTPD_ERR_INVALID if @p conf or @p out is NULL.
 */
int EXPORT httpd_to_sbuf(const httpd_conf *conf, const httpd_node *subtree,
                         sbuf *out, int expand_includes);

/**
 * @brief Serialize the entire configuration and write it to a single output file.
 *
 * @param conf            Configuration handle.
 * @param filename        UTF-8/ANSI output path (takes precedence if non-NULL).
 * @param wfilename       Wide-character output path used on Windows when @p filename is NULL.
 * @param expand_includes Non-zero to inline included subtrees, zero to preserve @c Include directives.
 * @return @c HTTPD_OK on success, or a negative @c HTTPD_ERR_* code on error.
 */
int EXPORT httpd_save_file(const httpd_conf *conf, const char *filename,
                           const wchar_t *wfilename, int expand_includes);

/**
 * @brief Write back only the source files whose DOM nodes were modified in subtree mode.
 *
 * @param conf Configuration handle parsed without @c HTTPD_OPT_INCLUDE_FLATTEN.
 * @return @c HTTPD_OK on success, or a negative @c HTTPD_ERR_* code on error.
 */
int EXPORT httpd_save_dirty(httpd_conf *conf);

/**
 * @brief Dump a human-readable hierarchical representation of the DOM tree to @p fp.
 *
 * @param conf Configuration handle (NULL-safe).
 * @param fp   Destination output stream (NULL-safe).
 */
void EXPORT httpd_dump_tree(const httpd_conf *conf, FILE *fp);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_httpconf.c
 * Beginner tutorial & benchmark for the libdglib Apache httpd.conf
 */
#endif /* HTTPCONF_H */