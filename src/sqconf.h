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
 * @file sqconf.h
 * @brief Recursive, comment-aware Squid @c squid.conf SAX and DOM parser interface.
 *
 * Provides both a streaming SAX-style recursive parser and an indexed DOM AST
 * backed by @c dom, @c sbuf, and @c htab with source-file provenance tracking,
 * ACL walkers, dirty-file write-back, and round-trip serialization.
 * Strictly compliant with ANSI C (C89/C90).
 */

#ifndef SQCONF_H
#define SQCONF_H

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

/** @name Parser Option Flags
 *  @brief Bitwise OR flags controlling include expansion and comment retention.
 *  @{
 */
#define SQUID_OPT_INCLUDE_SUBTREE 0x00 /**< Attach resolved included files under @c SQUID_INCLUDE nodes (default) */
#define SQUID_OPT_INCLUDE_FLATTEN 0x01 /**< Splice included nodes directly inline into the enclosing scope */
#define SQUID_OPT_NO_INCLUDES     0x02 /**< Record @c include directives without recursing into target files */
#define SQUID_OPT_STRIP_COMMENTS  0x04 /**< Omit standalone comments and blank lines when constructing the DOM */
/** @} */

/** @name Status and Error Codes
 *  @brief Return codes produced by SAX/DOM parsing, mutation, and serialization routines.
 *  @{
 */
#define SQUID_OK                    0 /**< Operation completed successfully */
#define SQUID_ERR_NOMEM            -1 /**< Out-of-memory allocation failure */
#define SQUID_ERR_IO               -2 /**< File open, seek, read, or write I/O error */
#define SQUID_ERR_SYNTAX           -3 /**< Configuration syntax error (unterminated quote, malformed directive, etc.) */
#define SQUID_ERR_UNCLOSED         -4 /**< Unclosed @c if conditional block encountered at end of file */
#define SQUID_ERR_COND_MISMATCH    -5 /**< Unexpected or duplicate @c else / @c endif without matching @c if */
#define SQUID_ERR_CIRCULAR_INCLUDE -6 /**< Recursive @c include cycle detected */
#define SQUID_ERR_INCLUDE_MISSING  -7 /**< Required non-wildcard @c include target file does not exist */
#define SQUID_ERR_ABORTED          -8 /**< Parsing aborted early by a non-zero SAX callback return value */
#define SQUID_ERR_INVALID          -9 /**< Invalid argument or disallowed DOM operation */
/** @} */

/**
 * @enum squid_node_type
 * @brief Discriminator identifying the syntactic role of a @c squid_node in the DOM tree.
 */
typedef enum squid_node_type {
    SQUID_ROOT = 0,      /**< Top-level configuration root container */
    SQUID_DIRECTIVE,     /**< Standard directive: @c name @c arg1 @c arg2 ... */
    SQUID_IF,            /**< Conditional block: @c if @c \<expr\> ... [@c else ...] @c endif */
    SQUID_ELSE,          /**< @c else branch container child inside a @c SQUID_IF node */
    SQUID_INCLUDE,       /**< @c include @c \<pattern...\> directive */
    SQUID_INCLUDED_FILE, /**< Resolved file wrapper inside @c SQUID_INCLUDE (subtree mode) */
    SQUID_COMMENT,       /**< Standalone @c \# comment line */
    SQUID_BLANK          /**< Blank or whitespace-only line */
} squid_node_type;

/**
 * @struct squid_file
 * @brief Source file provenance and dirty-tracking metadata record.
 */
typedef struct squid_file {
    size_t file_id;               /**< Zero-based file index (0 = root input, 1..N = included files) */
    sbuf *path;                   /**< Resolved filesystem path or @c "\<memory\>" */
    size_t include_depth;         /**< Nesting depth (0 for root, +1 per nested @c include) */
    int dirty;                    /**< Non-zero when nodes belonging to this file were mutated in the DOM */
    struct squid_node *file_root; /**< @c SQUID_ROOT or @c SQUID_INCLUDED_FILE subtree root (subtree mode) */
} squid_file;

/**
 * @struct squid_node
 * @brief DOM AST node payload stored inside each @c dom_node.
 */
typedef struct squid_node {
    squid_node_type type;         /**< Node classification tag */
    sbuf *name;                   /**< Directive name, @c "if", @c "else", @c "include", or NULL */
    sbuf **args;                  /**< Array of parsed argument @c sbuf pointers (NULL if @c argc == 0) */
    size_t argc;                  /**< Number of parsed arguments in @c args */
    sbuf *raw_text;               /**< Comment body (@c SQUID_COMMENT) or file path (@c SQUID_INCLUDED_FILE) */
    sbuf *inline_comment;         /**< Optional end-of-line @c \# comment text (excluding leading @c '#') */
    size_t file_id;               /**< Source file index into @c squid_conf::files */
    size_t line_no;               /**< 1-based starting line number in the source file */
    struct squid_node *next_same; /**< Intrusive linked list of nodes sharing the same case-folded name */
} squid_node;

/**
 * @struct squid_error
 * @brief Diagnostic error report populated when parsing fails.
 */
typedef struct squid_error {
    int code;       /**< Negative @c SQUID_ERR_* status code */
    size_t line;    /**< 1-based line number where the error occurred (0 if file-level) */
    char file[260]; /**< NUL-terminated path or label of the offending source file */
    char msg[160];  /**< NUL-terminated human-readable error description */
} squid_error;

/**
 * @struct squid_sax_callbacks
 * @brief Event callback table for the recursive streaming SAX parser.
 *
 * Any unused callback pointer may be set to @c NULL. Event handlers return @c 0
 * to continue parsing or a non-zero integer to abort immediately with
 * @c SQUID_ERR_ABORTED.
 */
typedef struct squid_sax_callbacks {
    int (*on_file_enter)(void *ctx, const squid_file *file); /**< Invoked upon entering a root or included file */
    int (*on_file_exit)(void *ctx, const squid_file *file);  /**< Invoked upon finishing a file cleanly */
    int (*on_directive)(void *ctx, const squid_file *file, size_t line_no,
                        const char *name, const sbuf * const *args, size_t argc,
                        const char *inline_comment); /**< Invoked for standard Squid directives */
    int (*on_if_start)(void *ctx, const squid_file *file, size_t line_no,
                       const sbuf * const *args, size_t argc,
                       const char *inline_comment); /**< Invoked on opening @c if @c \<expr\> */
    int (*on_else)(void *ctx, const squid_file *file, size_t line_no,
                   const char *inline_comment); /**< Invoked on @c else branch separator */
    int (*on_if_end)(void *ctx, const squid_file *file, size_t line_no,
                     const char *inline_comment); /**< Invoked on closing @c endif */
    int (*on_include)(void *ctx, const squid_file *file, size_t line_no,
                      const sbuf * const *patterns, size_t pattern_count,
                      const char *inline_comment); /**< Invoked for @c include @c \<pattern...\> */
    int (*on_comment)(void *ctx, const squid_file *file, size_t line_no,
                      const char *text); /**< Invoked for standalone @c \# comment lines */
    int (*on_blank)(void *ctx, const squid_file *file, size_t line_no); /**< Invoked for blank lines */
    void (*on_error)(void *ctx, const squid_error *err); /**< Invoked whenever a parse or I/O error occurs */
} squid_sax_callbacks;

/**
 * @struct squid_conf
 * @brief Complete parsed Squid configuration handle combining DOM, hash index, and file table.
 */
typedef struct squid_conf {
    dom_tree *tree;     /**< Hierarchical DOM abstract syntax tree */
    htab *index;        /**< Case-insensitive hash index mapping directive name to head @c squid_node* */
    squid_file **files; /**< Dynamic table of source file records indexed by @c file_id */
    size_t file_count;  /**< Number of registered source files */
    size_t file_cap;    /**< Allocated capacity of the @c files array */
    int options;        /**< Bitwise OR of @c SQUID_OPT_* flags used during parsing */
    void *user_ctx;     /**< Opaque caller context pointer */
} squid_conf;

#ifdef __cplusplus
extern "C" {
#endif

/*
 * SAX-style recursive streaming parser
 */

/**
 * @brief Parse an in-memory Squid configuration buffer using streaming SAX callbacks.
 *
 * @param src      Pointer to configuration text bytes (must be non-NULL).
 * @param len      Length of @p src in bytes.
 * @param base_dir Base directory used to resolve relative @c include paths (NULL defaults to @c ".").
 * @param cb       Optional SAX callback table (may be NULL).
 * @param user_ctx Opaque user context pointer forwarded to all SAX callbacks.
 * @param options  Bitwise OR of @c SQUID_OPT_* flags.
 * @param err      Optional diagnostic structure populated on failure (may be NULL).
 * @return @c SQUID_OK on success, or a negative @c SQUID_ERR_* code on failure.
 */
int EXPORT squid_sax_parse_str(const char *src, size_t len, const char *base_dir,
                               const squid_sax_callbacks *cb, void *user_ctx,
                               int options, squid_error *err);

/**
 * @brief Parse a Squid configuration file from disk using streaming SAX callbacks.
 *
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param cb        Optional SAX callback table (may be NULL).
 * @param user_ctx  Opaque user context pointer forwarded to all SAX callbacks.
 * @param options   Bitwise OR of @c SQUID_OPT_* flags.
 * @param err       Optional diagnostic structure populated on failure (may be NULL).
 * @return @c SQUID_OK on success, or a negative @c SQUID_ERR_* code on failure.
 */
int EXPORT squid_sax_parse_file(const char *filename, const wchar_t *wfilename,
                                const squid_sax_callbacks *cb, void *user_ctx,
                                int options, squid_error *err);

/*
 * DOM + index parser (supports subtree, flatten, or no-include modes)
 */

/**
 * @brief Parse an in-memory Squid configuration buffer into an indexed DOM handle.
 *
 * @param src      Pointer to configuration text bytes (must be non-NULL).
 * @param len      Length of @p src in bytes.
 * @param base_dir Base directory used to resolve relative @c include paths (NULL defaults to @c ".").
 * @param options  Bitwise OR of @c SQUID_OPT_* flags.
 * @param err      Optional diagnostic structure populated on failure (may be NULL).
 * @return Newly allocated @c squid_conf handle on success, or NULL on failure.
 */
squid_conf EXPORT *squid_parse_str(const char *src, size_t len, const char *base_dir,
                                   int options, squid_error *err);

/**
 * @brief Parse a Squid configuration file from disk into an indexed DOM handle.
 *
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param options   Bitwise OR of @c SQUID_OPT_* flags.
 * @param err       Optional diagnostic structure populated on failure (may be NULL).
 * @return Newly allocated @c squid_conf handle on success, or NULL on failure.
 */
squid_conf EXPORT *squid_parse_file(const char *filename, const wchar_t *wfilename,
                                    int options, squid_error *err);

/**
 * @brief Destroy a configuration handle, freeing its DOM tree, hash index, and file records.
 *
 * @param conf Configuration handle to destroy (NULL-safe).
 */
void EXPORT squid_kill(squid_conf *conf);

/*
 * O(1) indexed queries, ACL walkers & source provenance lookup
 */

/**
 * @brief Return the root @c SQUID_ROOT DOM node of a parsed configuration.
 *
 * @param conf Configuration handle.
 * @return Pointer to the root @c squid_node, or NULL if @p conf is NULL.
 */
squid_node EXPORT *squid_root(const squid_conf *conf);

/**
 * @brief Look up the first directive, conditional, or include matching @p name (case-insensitive).
 *
 * @param conf Configuration handle.
 * @param name Directive name to search for (e.g., @c "http_port", @c "acl", @c "http_access").
 * @return Head @c squid_node in the match chain, or NULL if not found.
 * @sa squid_next_match()
 */
squid_node EXPORT *squid_find_first(const squid_conf *conf, const char *name);

/**
 * @brief Advance to the next node sharing the same directive name.
 *
 * @param node Current @c squid_node returned by squid_find_first() or a prior squid_next_match().
 * @return Next matching @c squid_node, or NULL at the end of the chain.
 */
squid_node EXPORT *squid_next_match(const squid_node *node);

/**
 * @brief Find the first @c acl directive defining @p acl_name (exact case-sensitive ACL name match).
 *
 * @param conf     Configuration handle.
 * @param acl_name ACL identifier to look up (argument index 0 of @c acl directives).
 * @return First matching @c acl @c squid_node, or NULL if not defined.
 * @sa squid_next_acl()
 */
squid_node EXPORT *squid_find_acl(const squid_conf *conf, const char *acl_name);

/**
 * @brief Advance to the next @c acl directive defining the same ACL identifier as @p acl_node.
 *
 * @param acl_node Current @c acl @c squid_node returned by squid_find_acl() or squid_next_acl().
 * @return Next matching @c acl @c squid_node, or NULL if no further lines define that ACL.
 */
squid_node EXPORT *squid_next_acl(const squid_node *acl_node);

/**
 * @brief Retrieve the source file metadata record from which @p node originated.
 *
 * @param conf Configuration handle.
 * @param node Target DOM node.
 * @return Pointer to the owning @c squid_file record, or NULL if invalid.
 */
const squid_file EXPORT *squid_node_file(const squid_conf *conf, const squid_node *node);

/**
 * @brief Return the NUL-terminated C string of argument @p idx on @p node.
 *
 * @param node Target DOM node.
 * @param idx  Zero-based argument index.
 * @return NUL-terminated argument string, or NULL if @p node is NULL or @p idx is out of range.
 */
const char EXPORT *squid_get_arg(const squid_node *node, size_t idx);

/*
 * DOM node constructors & mutations (automatically update index & dirty flags)
 */

/**
 * @brief Allocate a detached @c SQUID_DIRECTIVE node with the given name and arguments.
 *
 * @param name Directive name (must be non-NULL and non-empty).
 * @param argv Array of @p argc argument C strings (may be NULL if @p argc == 0).
 * @param argc Number of arguments in @p argv.
 * @return Newly allocated @c squid_node, or NULL on invalid input or OOM.
 */
squid_node EXPORT *squid_new_directive(const char *name, const char **argv, size_t argc);

/**
 * @brief Allocate a detached @c SQUID_IF conditional block node with the given expression tokens.
 *
 * @param argv Array of @p argc condition token C strings (may be NULL if @p argc == 0).
 * @param argc Number of expression tokens in @p argv.
 * @return Newly allocated @c squid_node, or NULL on OOM.
 */
squid_node EXPORT *squid_new_if(const char **argv, size_t argc);

/**
 * @brief Allocate a detached @c SQUID_COMMENT node.
 *
 * @param text Comment text excluding the leading @c '#' prefix (NULL is treated as empty).
 * @return Newly allocated @c squid_node, or NULL on OOM.
 */
squid_node EXPORT *squid_new_comment(const char *text);

/**
 * @brief Allocate a detached @c SQUID_BLANK line node.
 *
 * @return Newly allocated @c squid_node, or NULL on OOM.
 */
squid_node EXPORT *squid_new_blank(void);

/**
 * @brief Free a detached @c squid_node and all of its owned strings.
 *
 * @note If the node is attached to a @c squid_conf tree, call squid_remove_node()
 *       instead so the DOM links and secondary hash index remain consistent.
 *
 * @param ptr Pointer to a @c squid_node (NULL-safe).
 */
void EXPORT squid_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping squid_freenode() for dom_clear(), dom_kill(), and dom_delete().
 *
 * @param ptr      Pointer to a @c squid_node (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT squid_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Append a detached child node (or detached subtree) under @p parent, updating the index and dirty flag.
 *
 * @param conf   Configuration handle.
 * @param parent Parent container node belonging to @p conf.
 * @param child  Detached child node (or subtree) to attach.
 * @return @c SQUID_OK on success, or @c SQUID_ERR_INVALID on invalid arguments.
 */
int EXPORT squid_append_node(squid_conf *conf, squid_node *parent, squid_node *child);

/**
 * @brief Replace the argument list of an existing directive, conditional, or include node.
 *
 * @param conf Configuration handle.
 * @param node Target node to update (@c SQUID_DIRECTIVE, @c SQUID_IF, or @c SQUID_INCLUDE).
 * @param argv Array of @p argc replacement argument C strings (may be NULL if @p argc == 0).
 * @param argc Number of arguments in @p argv.
 * @return @c SQUID_OK on success, @c SQUID_ERR_INVALID on bad arguments, or @c SQUID_ERR_NOMEM on OOM.
 */
int EXPORT squid_set_directive_args(squid_conf *conf, squid_node *node,
                                    const char **argv, size_t argc);

/**
 * @brief Set, replace, or clear the trailing end-of-line comment on @p node.
 *
 * @param conf    Configuration handle.
 * @param node    Target DOM node.
 * @param comment New comment text excluding leading @c '#', or NULL to remove the inline comment.
 * @return @c SQUID_OK on success, @c SQUID_ERR_INVALID on bad arguments, or @c SQUID_ERR_NOMEM on OOM.
 */
int EXPORT squid_set_inline_comment(squid_conf *conf, squid_node *node,
                                    const char *comment);

/**
 * @brief Remove @p node and all of its descendants from the DOM tree, updating the index and dirty flags.
 *
 * @param conf Configuration handle.
 * @param node Target node to remove (must belong to @p conf and must not be @c squid_root(conf)).
 * @return @c SQUID_OK on success, or @c SQUID_ERR_INVALID if @p conf or @p node is invalid.
 */
int EXPORT squid_remove_node(squid_conf *conf, squid_node *node);

/*
 * round-trip serialization & per-file saving
 */

/**
 * @brief Serialize @p subtree (or the entire configuration when @p subtree is NULL) into @p out.
 *
 * @param conf            Configuration handle.
 * @param subtree         Subtree root whose children will be serialized, or NULL for @c squid_root(conf).
 * @param out             Destination @c sbuf buffer (appended to, not cleared).
 * @param expand_includes Non-zero to inline resolved @c SQUID_INCLUDE subtrees, zero to emit the @c include line only.
 * @return @c SQUID_OK on success, or @c SQUID_ERR_INVALID if @p conf or @p out is NULL.
 */
int EXPORT squid_to_sbuf(const squid_conf *conf, const squid_node *subtree,
                         sbuf *out, int expand_includes);

/**
 * @brief Serialize the entire configuration and write it to a single output file.
 *
 * @param conf            Configuration handle.
 * @param filename        UTF-8/ANSI output path (takes precedence if non-NULL).
 * @param wfilename       Wide-character output path used on Windows when @p filename is NULL.
 * @param expand_includes Non-zero to inline included subtrees, zero to preserve @c include directives.
 * @return @c SQUID_OK on success, or a negative @c SQUID_ERR_* code on error.
 */
int EXPORT squid_save_file(const squid_conf *conf, const char *filename,
                           const wchar_t *wfilename, int expand_includes);

/**
 * @brief Write back only the source files whose DOM nodes were modified in subtree mode.
 *
 * @param conf Configuration handle parsed without @c SQUID_OPT_INCLUDE_FLATTEN.
 * @return @c SQUID_OK on success, or a negative @c SQUID_ERR_* code on error.
 */
int EXPORT squid_save_dirty(squid_conf *conf);

/**
 * @brief Dump a human-readable hierarchical representation of the DOM tree to @p fp.
 *
 * @param conf Configuration handle (NULL-safe).
 * @param fp   Destination output stream (NULL-safe).
 */
void EXPORT squid_dump_tree(const squid_conf *conf, FILE *fp);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_sqconf.c
 * Beginner tutorial & benchmark for the comment-aware Squid @c squid.conf
 */
#endif /* SQCONF_H */