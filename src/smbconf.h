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
 * @file smbconf.h
 * @brief Recursive, comment-aware Samba @c smb.conf SAX and DOM parser interface.
 *
 * Provides both a zero-DOM streaming SAX parser and an indexed DOM AST backed
 * by @c dom, @c sbuf, and @c htab. Preserves standalone `#` and `;` comments,
 * blank lines, backslash line continuations, Samba canonical parameter naming
 * (case-insensitive with internal whitespace collapsing), `include = ...`
 * provenance tracking, `copy = ...` share inheritance lookup, and round-trip
 * serialization. Strictly compliant with ANSI C (C89/C90).
 */

#ifndef SMBCONF_H
#define SMBCONF_H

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

/** @name Parser Option Flags (Bitwise OR)
 *  @{
 */
/** @brief Attach resolved `include = ...` files as subtrees under @c SMB_INCLUDE nodes (default). */
#define SMB_OPT_INCLUDE_SUBTREE 0x00
/** @brief Splice included nodes directly inline into the active scope. */
#define SMB_OPT_INCLUDE_FLATTEN 0x01
/** @brief Record `include = ...` directives without opening external files. */
#define SMB_OPT_NO_INCLUDES     0x02
/** @brief Omit standalone comments and blank lines when constructing the DOM. */
#define SMB_OPT_STRIP_COMMENTS  0x04
/** @brief Fail with @c SMB_ERR_INCLUDE_MISSING if a static `include =` target does not exist. */
#define SMB_OPT_STRICT_INCLUDES 0x08
/** @} */

/** @name Status and Error Codes
 *  @{
 */
/** @brief Operation completed successfully. */
#define SMB_OK                    0
/** @brief Out-of-memory allocation failure. */
#define SMB_ERR_NOMEM            -1
/** @brief File open, read, write, or flush I/O error. */
#define SMB_ERR_IO               -2
/** @brief Malformed section header or `key = value` parameter syntax. */
#define SMB_ERR_SYNTAX           -3
/** @brief Requested section or parameter was not found. */
#define SMB_ERR_NOTFOUND         -4
/** @brief Recursive `include` cycle or maximum include depth exceeded. */
#define SMB_ERR_CIRCULAR_INCLUDE -5
/** @brief Static `include` file does not exist (under @c SMB_OPT_STRICT_INCLUDES). */
#define SMB_ERR_INCLUDE_MISSING  -6
/** @brief Parsing aborted early by a non-zero SAX callback return value. */
#define SMB_ERR_ABORTED          -7
/** @brief Invalid NULL argument or disallowed DOM operation. */
#define SMB_ERR_INVALID          -8
/** @} */

/**
 * @enum smb_node_type
 * @brief Discriminator identifying the syntactic role of an @c smb_node in the DOM tree.
 */
typedef enum smb_node_type {
    SMB_ROOT = 0,      /**< Top-level configuration root container */
    SMB_SECTION,       /**< Share or `[global]` section header node */
    SMB_PARAM,         /**< `key = value` parameter assignment node */
    SMB_INCLUDE,       /**< `include = path` directive node */
    SMB_INCLUDED_FILE, /**< Resolved included file wrapper (subtree mode) */
    SMB_COMMENT,       /**< Standalone `# ...` or `; ...` comment line */
    SMB_BLANK          /**< Blank or whitespace-only line preserved for layout fidelity */
} smb_node_type;

/**
 * @struct smb_file
 * @brief Source file provenance and dirty-tracking metadata record.
 */
typedef struct smb_file {
    size_t file_id;             /**< Zero-based file index (0 = root input, 1..N = includes) */
    sbuf *path;                 /**< Resolved filesystem path or @c "<memory>" */
    size_t include_depth;       /**< Nesting depth (0 for root, +1 per nested `include`) */
    int dirty;                  /**< Non-zero when nodes belonging to this file were mutated */
    struct smb_node *file_root; /**< @c SMB_ROOT or @c SMB_INCLUDED_FILE subtree root */
} smb_file;

/**
 * @struct smb_node
 * @brief DOM AST node payload stored inside each intrusive @c dom_node.
 */
typedef struct smb_node {
    smb_node_type type;   /**< Node classification tag */
    sbuf *name;           /**< Section name (`SMB_SECTION`), parameter key (`SMB_PARAM`/`SMB_INCLUDE`), or NULL */
    sbuf *value;          /**< Parameter value, include path, comment text, or included file path */
    char comment_char;    /**< Original comment delimiter (`'#'` or `';'`) for @c SMB_COMMENT */
    int has_macro;        /**< Non-zero if an @c SMB_INCLUDE path contains Samba `%` substitution macros */
    size_t file_id;       /**< Source file index into @c smb_conf::files */
    size_t line_no;       /**< 1-based starting line number in the source file */
} smb_node;

/**
 * @struct smb_error
 * @brief Diagnostic error report populated when parsing fails.
 */
typedef struct smb_error {
    int code;       /**< Negative @c SMB_ERR_* status code */
    size_t line;    /**< 1-based line number where the error occurred (0 if file-level) */
    char file[260]; /**< NUL-terminated path or label of the offending source file */
    char msg[160];  /**< NUL-terminated human-readable error description */
} smb_error;

/**
 * @struct smb_sax_callbacks
 * @brief Event callback table for the recursive streaming Samba SAX parser.
 *
 * Any unused callback pointer may be set to @c NULL. Event handlers return @c 0
 * to continue parsing or a non-zero integer to abort immediately with
 * @c SMB_ERR_ABORTED.
 */
typedef struct smb_sax_callbacks {
    /** @brief Invoked upon entering the root or an included file. */
    int (*on_file_enter)(void *ctx, const smb_file *file);
    /** @brief Invoked upon leaving a file cleanly. */
    int (*on_file_exit)(void *ctx, const smb_file *file);
    /** @brief Invoked for each `[section]` header encountered. */
    int (*on_section)(void *ctx, const smb_file *file, size_t line_no,
                      const char *name);
    /** @brief Invoked for each `key = value` parameter (with active @p section name, or `""` pre-section). */
    int (*on_param)(void *ctx, const smb_file *file, size_t line_no,
                    const char *section, const char *key, const char *value);
    /** @brief Invoked for each `include = path` directive before optional recursion. */
    int (*on_include)(void *ctx, const smb_file *file, size_t line_no,
                      const char *section, const char *path, int has_macro);
    /** @brief Invoked for standalone `# ...` or `; ...` comment lines. */
    int (*on_comment)(void *ctx, const smb_file *file, size_t line_no,
                      const char *text, char comment_char);
    /** @brief Invoked for blank lines. */
    int (*on_blank)(void *ctx, const smb_file *file, size_t line_no);
    /** @brief Optional diagnostic error callback. */
    void (*on_error)(void *ctx, const smb_error *err);
} smb_sax_callbacks;

/**
 * @struct smb_conf
 * @brief Complete parsed Samba configuration handle combining DOM, section index, and file table.
 */
typedef struct smb_conf {
    dom_tree *tree;    /**< Hierarchical comment-preserving DOM tree */
    htab *sec_index;   /**< Case-insensitive hash index mapping section name -> @c smb_node* */
    smb_file **files;  /**< Dynamic table of source file provenance records indexed by @c file_id */
    size_t file_count; /**< Number of registered source files */
    size_t file_cap;   /**< Allocated capacity of the @c files array */
    int options;       /**< Bitwise OR of @c SMB_OPT_* flags used during parsing */
    void *user_ctx;    /**< Opaque caller context pointer */
} smb_conf;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * 1. Streaming SAX Parsers
 * ========================================================================= */

/**
 * @brief Parse an in-memory Samba configuration buffer using streaming SAX callbacks.
 *
 * @param src      Pointer to configuration text bytes (must be non-NULL).
 * @param len      Length of @p src in bytes.
 * @param base_dir Base directory used to resolve relative `include =` paths (NULL defaults to `"."`).
 * @param cb       Optional SAX callback table (may be NULL).
 * @param user_ctx Opaque caller context forwarded to every SAX callback.
 * @param options  Bitwise OR of @c SMB_OPT_* flags.
 * @param err      Optional diagnostic output structure (may be NULL).
 * @return @c SMB_OK on success, or a negative @c SMB_ERR_* code on failure.
 */
int EXPORT smb_sax_parse_str(const char *src, size_t len, const char *base_dir,
                             const smb_sax_callbacks *cb, void *user_ctx,
                             int options, smb_error *err);

/**
 * @brief Parse a Samba configuration file on disk using streaming SAX callbacks.
 *
 * @param filename  Narrow multibyte file path (checked first if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param cb        Optional SAX callback table (may be NULL).
 * @param user_ctx  Opaque caller context forwarded to every SAX callback.
 * @param options   Bitwise OR of @c SMB_OPT_* flags.
 * @param err       Optional diagnostic output structure (may be NULL).
 * @return @c SMB_OK on success, or a negative @c SMB_ERR_* code on failure.
 */
int EXPORT smb_sax_parse_file(const char *filename, const wchar_t *wfilename,
                              const smb_sax_callbacks *cb, void *user_ctx,
                              int options, smb_error *err);

/* =========================================================================
 * 2. DOM Document Parsing & Lifecycle
 * ========================================================================= */

/**
 * @brief Create a new empty Samba configuration DOM handle.
 *
 * @return Newly allocated @c smb_conf handle, or NULL on allocation failure.
 */
smb_conf EXPORT *smb_create(void);

/**
 * @brief Parse an in-memory Samba configuration buffer into an indexed DOM handle.
 *
 * @param src      Pointer to configuration text bytes (must be non-NULL).
 * @param len      Length of @p src in bytes.
 * @param base_dir Base directory used to resolve relative `include =` paths (NULL defaults to `"."`).
 * @param options  Bitwise OR of @c SMB_OPT_* flags.
 * @param err      Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c smb_conf handle on success, or NULL on failure.
 */
smb_conf EXPORT *smb_parse_str(const char *src, size_t len, const char *base_dir,
                               int options, smb_error *err);

/**
 * @brief Open and parse a Samba configuration file on disk into an indexed DOM handle.
 *
 * @param filename  Narrow multibyte file path (checked first if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param options   Bitwise OR of @c SMB_OPT_* flags.
 * @param err       Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c smb_conf handle on success, or NULL on failure.
 */
smb_conf EXPORT *smb_parse_file(const char *filename, const wchar_t *wfilename,
                                int options, smb_error *err);

/**
 * @brief Release a single @c smb_node payload and its owned @c sbuf strings.
 *
 * @param ptr Pointer to an @c smb_node payload (NULL-safe).
 */
void EXPORT smb_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping smb_freenode() for dom_clear(), dom_kill(), and dom_delete().
 *
 * @param ptr      Pointer to an @c smb_node payload (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT smb_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Destroy a parsed Samba configuration handle, freeing its DOM tree, index, and file table.
 *
 * @param conf Target configuration handle (NULL-safe).
 */
void EXPORT smb_kill(smb_conf *conf);

/**
 * @brief Return the root @c SMB_ROOT DOM node of @p conf.
 *
 * @param conf Configuration handle.
 * @return Root @c smb_node pointer, or NULL if @p conf is NULL.
 */
smb_node EXPORT *smb_root(const smb_conf *conf);

/**
 * @brief Retrieve the source file provenance metadata record from which @p node originated.
 *
 * @param conf Configuration handle.
 * @param node Target DOM node.
 * @return Pointer to the owning @c smb_file record, or NULL if invalid.
 */
const smb_file EXPORT *smb_node_file(const smb_conf *conf, const smb_node *node);

/* =========================================================================
 * 3. Indexed Lookup, Samba Inheritance & Typed Getters
 * ========================================================================= */

/**
 * @brief Look up a section node by case-insensitive name in O(1) average time.
 *
 * Pass @p section as NULL or `""` to retrieve @c smb_root(conf) (pre-section scope).
 *
 * @param conf    Configuration handle.
 * @param section Section name (case-insensitive), or NULL/`""` for root scope.
 * @return Matching @c SMB_SECTION (or @c SMB_ROOT) node, or NULL if not found.
 */
smb_node EXPORT *smb_find_section(const smb_conf *conf, const char *section);

/**
 * @brief Find the effective (last-in-order) parameter node for @p key inside @p section.
 *
 * Matches both @p section and @p key using Samba canonical rules (case-insensitive,
 * collapsing internal whitespace runs in @p key to a single space).
 *
 * @param conf    Configuration handle.
 * @param section Section name (e.g. `"global"`, `"public"`), or NULL/`""` for root scope.
 * @param key     Parameter key name (e.g. `"read only"`).
 * @return Matching @c SMB_PARAM node, or NULL if not found.
 */
smb_node EXPORT *smb_find_param(const smb_conf *conf, const char *section, const char *key);

/**
 * @brief Retrieve a parameter's raw string value directly from @p section.
 *
 * @param conf     Configuration handle.
 * @param section  Section name (case-insensitive).
 * @param key      Parameter key name (Samba-canonical).
 * @param fallback Default string returned if the section or key is absent.
 * @return NUL-terminated parameter value, or @p fallback.
 */
const char EXPORT *smb_get_str(const smb_conf *conf, const char *section,
                               const char *key, const char *fallback);

/**
 * @brief Retrieve a parameter's effective string value honoring `copy =` and `[global]` fallback.
 *
 * Searches @p section first, follows any `copy = <parent>` inheritance chain
 * (with cycle protection), and finally falls back to `[global]` if not found.
 *
 * @param conf     Configuration handle.
 * @param section  Target share or section name.
 * @param key      Parameter key name (Samba-canonical).
 * @param fallback Default string returned if not defined anywhere in the inheritance chain.
 * @return NUL-terminated effective value, or @p fallback.
 */
const char EXPORT *smb_get_str_effective(const smb_conf *conf, const char *section,
                                         const char *key, const char *fallback);

/**
 * @brief Retrieve and parse a signed `long` integer parameter (supports decimal, `0x` hex, and `0` octal).
 *
 * @param conf     Configuration handle.
 * @param section  Section name (case-insensitive).
 * @param key      Parameter key name (Samba-canonical).
 * @param fallback Default value returned if missing or not a valid integer.
 * @return Parsed @c long integer, or @p fallback.
 */
long EXPORT smb_get_int(const smb_conf *conf, const char *section,
                        const char *key, long fallback);

/**
 * @brief Retrieve and parse a Samba boolean parameter (`yes`/`true`/`1`/`on` vs `no`/`false`/`0`/`off`).
 *
 * @param conf     Configuration handle.
 * @param section  Section name (case-insensitive).
 * @param key      Parameter key name (Samba-canonical).
 * @param fallback Default value returned if missing or unrecognized.
 * @return `1` for true, `0` for false, or @p fallback.
 */
int EXPORT smb_get_bool(const smb_conf *conf, const char *section,
                        const char *key, int fallback);

/* =========================================================================
 * 4. Comment-Preserving DOM Mutation & Comment Editing
 * ========================================================================= */

/**
 * @brief Find an existing section by name or create and append a new `[section]` node.
 *
 * Updates the internal section hash index and marks file#0 dirty when creating.
 *
 * @param conf    Target configuration handle.
 * @param section Section name (case-insensitive), or NULL/`""` for root scope.
 * @return Existing or newly created @c smb_node, or NULL on error.
 */
smb_node EXPORT *smb_ensure_section(smb_conf *conf, const char *section);

/**
 * @brief Create or update a string parameter inside @p section, preserving all surrounding comments.
 *
 * Marks the owning @c smb_file record dirty.
 *
 * @param conf    Target configuration handle.
 * @param section Section name (auto-created if absent), or NULL/`""` for root scope.
 * @param key     Non-empty parameter name.
 * @param value   Parameter value string (NULL stored as `""`).
 * @return Created or updated @c SMB_PARAM node, or NULL on error.
 */
smb_node EXPORT *smb_set_str(smb_conf *conf, const char *section,
                             const char *key, const char *value);

/**
 * @brief Create or update a decimal integer parameter inside @p section.
 *
 * @param conf    Target configuration handle.
 * @param section Section name (auto-created if absent).
 * @param key     Non-empty parameter name.
 * @param value   Signed integer value to format and store.
 * @return Created or updated @c SMB_PARAM node, or NULL on error.
 */
smb_node EXPORT *smb_set_int(smb_conf *conf, const char *section,
                             const char *key, long value);

/**
 * @brief Create or update a 4-digit octal mask parameter (e.g. `0644`, `0755`) inside @p section.
 *
 * @param conf    Target configuration handle.
 * @param section Section name (auto-created if absent).
 * @param key     Non-empty parameter name (e.g. `"create mask"`).
 * @param value   Unsigned octal permission mask value.
 * @return Created or updated @c SMB_PARAM node, or NULL on error.
 */
smb_node EXPORT *smb_set_octal(smb_conf *conf, const char *section,
                               const char *key, unsigned long value);

/**
 * @brief Create or update a Samba boolean parameter (`"yes"` or `"no"`) inside @p section.
 *
 * @param conf    Target configuration handle.
 * @param section Section name (auto-created if absent).
 * @param key     Non-empty parameter name.
 * @param value   Non-zero for `"yes"`, zero for `"no"`.
 * @return Created or updated @c SMB_PARAM node, or NULL on error.
 */
smb_node EXPORT *smb_set_bool(smb_conf *conf, const char *section,
                              const char *key, int value);

/**
 * @brief Append a standalone `#` or `;` comment line to @p section (or root scope).
 *
 * @param conf         Target configuration handle.
 * @param section      Section name, or NULL/`""` for root scope.
 * @param text         Comment body excluding the leading delimiter character.
 * @param comment_char Comment delimiter (`'#'` or `';'`; defaults to `'#'`).
 * @return Newly created @c SMB_COMMENT node, or NULL on error.
 */
smb_node EXPORT *smb_add_comment(smb_conf *conf, const char *section,
                                 const char *text, char comment_char);

/**
 * @brief Insert a standalone `#` or `;` comment line immediately before @p target.
 *
 * @param conf         Target configuration handle.
 * @param target       Existing child node (must not be @c SMB_ROOT).
 * @param text         Comment body excluding the leading delimiter character.
 * @param comment_char Comment delimiter (`'#'` or `';'`; defaults to `'#'`).
 * @return Newly created @c SMB_COMMENT node, or NULL on error.
 */
smb_node EXPORT *smb_insert_comment_before(smb_conf *conf, smb_node *target,
                                           const char *text, char comment_char);

/**
 * @brief Delete a parameter matching @p key (Samba-canonical) from @p section.
 *
 * @param conf    Target configuration handle.
 * @param section Section name, or NULL/`""` for root scope.
 * @param key     Parameter name to remove.
 * @return @c SMB_OK on deletion, @c SMB_ERR_NOTFOUND if absent, or @c SMB_ERR_INVALID.
 */
int EXPORT smb_delete_param(smb_conf *conf, const char *section, const char *key);

/**
 * @brief Delete an entire `[section]` and all of its child parameters and comments.
 *
 * Keeps the internal section hash index synchronized and marks the owning file dirty.
 *
 * @param conf    Target configuration handle.
 * @param section Non-empty section name to delete (case-insensitive).
 * @return @c SMB_OK on deletion, @c SMB_ERR_NOTFOUND if absent, or @c SMB_ERR_INVALID.
 */
int EXPORT smb_delete_section(smb_conf *conf, const char *section);

/* =========================================================================
 * 5. Comment-Preserving Serialization & AST Tree Dump
 * ========================================================================= */

/**
 * @brief Serialize @p subtree (or the entire configuration when NULL) into @p out.
 *
 * Preserves every retained `#` and `;` comment, blank line, and section/parameter
 * ordering.
 *
 * @param conf            Configuration handle.
 * @param subtree         Subtree root whose children will be serialized, or NULL for @c smb_root(conf).
 * @param out             Destination @c sbuf buffer (appended to, not cleared).
 * @param expand_includes Non-zero to inline resolved @c SMB_INCLUDE subtrees, zero to emit the `include =` line only.
 * @return @c SMB_OK on success, or a negative @c SMB_ERR_* code on error.
 */
int EXPORT smb_to_sbuf(const smb_conf *conf, const smb_node *subtree,
                       sbuf *out, int expand_includes);

/**
 * @brief Serialize the entire Samba configuration and save it to a file on disk.
 *
 * @param conf            Configuration handle.
 * @param filename        Narrow multibyte output path (checked first if non-NULL).
 * @param wfilename       Wide-character output path used on Windows when @p filename is NULL.
 * @param expand_includes Non-zero to inline included subtrees, zero to preserve `include =` directives.
 * @return @c SMB_OK on success, or a negative @c SMB_ERR_* code on error.
 */
int EXPORT smb_save_file(const smb_conf *conf, const char *filename,
                         const wchar_t *wfilename, int expand_includes);

/**
 * @brief Write back only the source files whose DOM nodes were modified in subtree mode.
 *
 * @param conf Configuration handle parsed without @c SMB_OPT_INCLUDE_FLATTEN.
 * @return @c SMB_OK on success, or a negative @c SMB_ERR_* code on error.
 */
int EXPORT smb_save_dirty(smb_conf *conf);

/**
 * @brief Dump a human-readable ASCII tree diagram of the Samba DOM to @p fp.
 *
 * @param conf Configuration handle (NULL-safe).
 * @param fp   Destination output stream (NULL-safe).
 */
void EXPORT smb_dump_tree(const smb_conf *conf, FILE *fp);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_smbconf.c
 * Beginner tutorial & benchmark for the comment-aware Samba @c smb.conf
 */
#endif /* SMBCONF_H */
