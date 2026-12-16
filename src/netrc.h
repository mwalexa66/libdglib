/**
 * @file netrc.h
 * @brief Comment-aware @c .netrc parser, credential lookup, mutation, and
 *        serializer backed by ::dom_tree and ::sbuf.
 */
#ifndef NETRC_H
#define NETRC_H

#include "libdglib.h"

/** @name Parser Option Flags
 *  @{
 */
#define NETRC_OPT_DEFAULT        0x00  /**< Preserve comments and blank lines. */
#define NETRC_OPT_STRIP_COMMENTS 0x01  /**< Discard comments and blank lines. */
/** @} */

/** @name Status and Error Codes
 *  @{
 */
#define NETRC_OK            0  /**< Operation succeeded. */
#define NETRC_ERR_NOMEM    -1  /**< Memory allocation failure. */
#define NETRC_ERR_IO       -2  /**< File open, read, write, or flush I/O error. */
#define NETRC_ERR_SYNTAX   -3  /**< Malformed @c .netrc directive or token. */
#define NETRC_ERR_UNCLOSED -4  /**< Unterminated quoted token or block. */
#define NETRC_ERR_INVALID  -5  /**< NULL pointer or invalid argument. */
/** @} */

/**
 * @enum netrc_type
 * @brief Discriminator identifying the syntactic role of a ::netrc_node.
 */
typedef enum netrc_type {
    NETRC_ROOT = 0,  /**< Root document container. */
    NETRC_MACHINE,   /**< `machine <hostname>` or `default` block. */
    NETRC_LOGIN,     /**< `login <username>` field. */
    NETRC_PASSWORD,  /**< `password <secret>` field. */
    NETRC_ACCOUNT,   /**< `account <acct>` field. */
    NETRC_MACDEF,    /**< `macdef <name>` macro body terminated by a blank line. */
    NETRC_COMMENT,   /**< Standalone `# ...` comment line. */
    NETRC_BLANK      /**< Blank line. */
} netrc_type;

/**
 * @struct netrc_node
 * @brief Payload stored inside each ::dom_node of a parsed @c .netrc document.
 */
typedef struct netrc_node {
    netrc_type type;       /**< Syntactic node type (::netrc_type). */
    sbuf *name;            /**< Hostname (MACHINE) or macro name (MACDEF), else NULL. */
    sbuf *value;           /**< Credential, macro body, or comment text, else NULL. */
    sbuf *inline_comment;  /**< Optional same-line `# ...` trailing comment. */
    int is_default;        /**< Non-zero when MACHINE node represents `default`. */
} netrc_node;

/**
 * @struct netrc_error
 * @brief Diagnostic error location and message populated on parse failure.
 */
typedef struct netrc_error {
    int code;       /**< Negative @c NETRC_ERR_* status code. */
    size_t line;    /**< 1-based line number of the error. */
    size_t col;     /**< 1-based column number of the error. */
    char msg[128];  /**< Human-readable NUL-terminated error description. */
} netrc_error;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parse a @c .netrc document from a memory buffer.
 * @param src     Source text buffer.
 * @param len     Length of @p src in bytes.
 * @param options Bitwise OR of @c NETRC_OPT_* flags.
 * @param err     Optional diagnostic output structure.
 * @return Newly allocated ::dom_tree, or @c NULL on error.
 */
dom_tree EXPORT *netrc_parse_str(const char *src, size_t len, int options, netrc_error *err);

/**
 * @brief Parse a @c .netrc document from an open stdio stream.
 * @param fp      Readable input stream.
 * @param options Bitwise OR of @c NETRC_OPT_* flags.
 * @param err     Optional diagnostic output structure.
 * @return Newly allocated ::dom_tree, or @c NULL on error.
 */
dom_tree EXPORT *netrc_parse_stream(FILE *fp, int options, netrc_error *err);

/**
 * @brief Parse a @c .netrc file from a narrow or wide filesystem path.
 * @param filename  Narrow file path (used when @p wfilename is @c NULL).
 * @param wfilename Optional wide file path (preferred on Windows when non-NULL).
 * @param options   Bitwise OR of @c NETRC_OPT_* flags.
 * @param err       Optional diagnostic output structure.
 * @return Newly allocated ::dom_tree, or @c NULL on error.
 */
dom_tree EXPORT *netrc_parse_file(const char *filename, const wchar_t *wfilename,
                           int options, netrc_error *err);

/** @brief Allocate a new ::NETRC_ROOT DOM node payload. */
netrc_node EXPORT *netrc_new_root(void);
/** @brief Allocate a new ::NETRC_MACHINE DOM node payload for @p hostname. */
netrc_node EXPORT *netrc_new_machine(const char *hostname);
/** @brief Allocate a new `default` ::NETRC_MACHINE DOM node payload. */
netrc_node EXPORT *netrc_new_default(void);
/** @brief Allocate a new credential field node (login, password, or account). */
netrc_node EXPORT *netrc_new_field(netrc_type type, const char *value);
/** @brief Allocate a new ::NETRC_MACDEF macro node with @p name and @p body. */
netrc_node EXPORT *netrc_new_macdef(const char *name, const char *body);
/** @brief Allocate a new standalone ::NETRC_COMMENT node. */
netrc_node EXPORT *netrc_new_comment(const char *text);
/** @brief Allocate a new ::NETRC_BLANK line node. */
netrc_node EXPORT *netrc_new_blank(void);

/**
 * @brief Securely wipe secrets and destroy a ::netrc_node payload.
 * @param ptr User-space pointer to a ::netrc_node.
 */
void EXPORT netrc_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping netrc_freenode() for dom_clear(), dom_kill(), and dom_delete().
 * @param ptr      Pointer to a ::netrc_node (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT netrc_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Securely destroy an entire parsed @c .netrc ::dom_tree.
 * @param doc Document tree to destroy (NULL-safe).
 */
void EXPORT netrc_kill(dom_tree *doc);

/** @brief Return the root ::netrc_node payload of @p doc, or @c NULL. */
netrc_node EXPORT *netrc_root(const dom_tree *doc);

/**
 * @brief Find a machine entry matching @p hostname exactly (no `default` fallback).
 * @param doc      Parsed @c .netrc document.
 * @param hostname Target hostname string.
 * @return Matching ::netrc_node, or @c NULL if not found.
 */
netrc_node EXPORT *netrc_find_machine(const dom_tree *doc, const char *hostname);

/**
 * @brief Locate the `default` machine block in @p doc, if present.
 * @param doc Parsed @c .netrc document.
 * @return Default ::netrc_node, or @c NULL if absent.
 */
netrc_node EXPORT *netrc_find_default(const dom_tree *doc);

/**
 * @brief Look up @p hostname with automatic fallback to the `default` block.
 * @param doc      Parsed @c .netrc document.
 * @param hostname Target hostname string.
 * @return Matching or default ::netrc_node, or @c NULL if neither exists.
 */
netrc_node EXPORT *netrc_lookup(const dom_tree *doc, const char *hostname);

/** @brief Return the `login` value of @p machine, or @c NULL. */
const char EXPORT *netrc_get_login(const netrc_node *machine);
/** @brief Return the `password` value of @p machine, or @c NULL. */
const char EXPORT *netrc_get_password(const netrc_node *machine);
/** @brief Return the `account` value of @p machine, or @c NULL. */
const char EXPORT *netrc_get_account(const netrc_node *machine);
/** @brief Return the body of macro @p macro_name on @p machine, or @c NULL. */
const char EXPORT *netrc_get_macdef(const netrc_node *machine, const char *macro_name);

/**
 * @brief Retrieve login, password, and account credentials for @p hostname (with `default` fallback).
 * @param doc          Parsed @c .netrc document.
 * @param hostname     Target hostname.
 * @param out_login    Optional output receiving login string pointer.
 * @param out_password Optional output receiving password string pointer.
 * @param out_account  Optional output receiving account string pointer.
 * @return ::NETRC_OK if a matching or default entry was found, negative error otherwise.
 */
int EXPORT netrc_get_credentials(const dom_tree *doc, const char *hostname,
                          const char **out_login,
                          const char **out_password,
                          const char **out_account);

/**
 * @brief Set or update a credential field on @p machine (preserving inline comments).
 * @param doc     Parent document tree.
 * @param machine Target machine node.
 * @param type    Field type (::NETRC_LOGIN, ::NETRC_PASSWORD, or ::NETRC_ACCOUNT).
 * @param value   New field value string.
 * @return ::NETRC_OK on success, or negative @c NETRC_ERR_* code.
 */
int EXPORT netrc_set_field(dom_tree *doc, netrc_node *machine,
                    netrc_type type, const char *value);

/**
 * @brief Create or update a `machine` block and its credentials in @p doc.
 * @param doc      Target document tree.
 * @param hostname Machine hostname.
 * @param login    Optional login value (NULL to leave unset/unchanged).
 * @param password Optional password value (NULL to leave unset/unchanged).
 * @param account  Optional account value (NULL to leave unset/unchanged).
 * @return Created or updated ::netrc_node, or @c NULL on error.
 */
netrc_node EXPORT *netrc_set_machine(dom_tree *doc, const char *hostname,
                              const char *login, const char *password,
                              const char *account);

/**
 * @brief Create or update the `default` block and its credentials in @p doc.
 * @param doc      Target document tree.
 * @param login    Optional login value.
 * @param password Optional password value.
 * @param account  Optional account value.
 * @return Created or updated `default` ::netrc_node, or @c NULL on error.
 */
netrc_node EXPORT *netrc_set_default(dom_tree *doc, const char *login,
                              const char *password, const char *account);

/**
 * @brief Remove the machine entry matching @p hostname from @p doc.
 * @param doc      Target document tree.
 * @param hostname Hostname to remove (or @c NULL to remove `default`).
 * @return ::NETRC_OK if removed, or negative error code if not found.
 */
int EXPORT netrc_remove_machine(dom_tree *doc, const char *hostname);

/**
 * @brief Serialize @p doc back into @c .netrc syntax inside @p out.
 * @param doc Source document tree.
 * @param out Destination ::sbuf.
 * @return ::NETRC_OK on success, or negative @c NETRC_ERR_* code.
 */
int EXPORT netrc_to_sbuf(const dom_tree *doc, sbuf *out);

/**
 * @brief Write serialized @p doc to an open stdio stream @p fp.
 * @param doc Source document tree.
 * @param fp  Writable output stream.
 * @return ::NETRC_OK on success, or negative @c NETRC_ERR_* code.
 */
int EXPORT netrc_save_stream(const dom_tree *doc, FILE *fp);

/**
 * @brief Save serialized @p doc to a narrow or wide filesystem path.
 * @param doc       Source document tree.
 * @param filename  Narrow destination path (used when @p wfilename is @c NULL).
 * @param wfilename Optional wide destination path.
 * @return ::NETRC_OK on success, or negative @c NETRC_ERR_* code.
 */
int EXPORT netrc_save_file(const dom_tree *doc, const char *filename,
                    const wchar_t *wfilename);

/**
 * @brief Print a human-readable AST tree dump of @p doc to @p fp.
 * @param doc          Source document tree.
 * @param fp           Output stream (defaults to @c stdout if @c NULL).
 * @param mask_secrets Non-zero to redact passwords and account values.
 */
void EXPORT netrc_dump_tree(const dom_tree *doc, FILE *fp, int mask_secrets);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_netrc.c
 * Beginner tutorial & benchmark for the comment-aware, secret-wiping
 */
#endif /* NETRC_H */