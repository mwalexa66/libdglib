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
 * @file trie.h
 * @brief Generic intrusive prefix tree (Trie) for C-string and binary keys.
 *
 * Implements an ordered Left-Child Right-Sibling (LCRS) prefix tree with
 * intrusive single-allocation nodes (`TRIE_USERSPACE` / `TRIE_HEADER`),
 * lexicographical linked-list style walkers, longest-prefix matching,
 * prefix iteration/pruning, and directory-style ASCII dumping.
 * Strictly compliant with ANSI C (C89/C90).
 */

#ifndef TRIE_H
#define TRIE_H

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

/** @name Traversal Orders
 *  @{
 */
#define TRIE_TRAVERSE_ASC  0 /**< Lexicographical ascending order (pre-order) */
#define TRIE_TRAVERSE_DESC 1 /**< Lexicographical descending order (reverse) */
/** @} */

/**
 * @struct trie_node
 * @brief Intrusive trie node header preceding user-space payload bytes.
 *
 * When a node represents a terminal key (`is_end != 0` and `internal_node == 0`),
 * the caller's payload immediately follows this header at `TRIE_USERSPACE(node)`.
 * Non-terminal prefix routing nodes have `internal_node != 0` and are managed
 * automatically by the trie. Includes fundamental C89 alignment padding so user
 * payloads are properly aligned on both 32-bit and 64-bit platforms.
 */
typedef struct trie_node {
    struct trie_node *parent;       /**< Parent node in the trie (NULL for root) */
    struct trie_node *first_child;  /**< Head of sorted child list (NULL if leaf) */
    struct trie_node *next_sibling; /**< Next sibling in ascending byte order */
    struct trie_node *prev_sibling; /**< Previous sibling in descending byte order */
    unsigned char key_byte;         /**< Transition byte from parent to this node */
    unsigned char is_end;           /**< Non-zero if a stored key terminates here */
    unsigned char internal_node;    /**< Non-zero if bare internal routing node */
    union {
        void *ptr_val;              /**< Data pointer alignment member */
        long long_val;              /**< Long integer alignment member */
        double double_val;          /**< Floating-point alignment member */
        void (*fn_val)(void);       /**< Function pointer alignment member */
    } align_pad;                    /**< Fundamental alignment padding for user payload */
} trie_node;

/**
 * @brief Destructor callback invoked on each terminal node's user-space pointer.
 *
 * @param ptr      User-space pointer (`TRIE_USERSPACE(node)`) being released.
 * @param user_ctx Opaque caller context pointer passed to trie_clear() / trie_kill() / trie_delete_prefix*().
 */
typedef void (*trie_free)(void *ptr, void *user_ctx);

/**
 * @brief Visitor callback invoked during trie traversal or prefix iteration.
 *
 * @param data     User-space pointer stored at the visited terminal node.
 * @param user_ctx Caller-supplied opaque context pointer.
 * @return Zero to continue iteration, or non-zero to stop early and return that code.
 */
typedef int (*trie_visit_fn)(void *data, void *user_ctx);

/**
 * @brief Print callback used by trie_dump() to format terminal node payloads.
 *
 * @param fp       Destination output stream.
 * @param data     User-space pointer stored at the terminal node.
 * @param user_ctx Opaque caller context pointer passed to trie_dump().
 */
typedef void (*trie_print_fn)(FILE *fp, const void *data, void *user_ctx);

/**
 * @struct trie
 * @brief Intrusive prefix tree (Trie) container descriptor.
 */
typedef struct trie {
    trie_node *root; /**< Root node of the trie (NULL when empty) */
    size_t size;     /**< Total number of terminal keys stored in the trie */
    void *user_ctx;  /**< Opaque caller context pointer forwarded to callbacks */
} trie;

/** @name Intrusive Header / User-Space Pointer Conversion Macros
 *  @{
 */

/**
 * @brief Convert an intrusive @c trie_node header pointer to its user-space payload pointer.
 * @param n Pointer to @c trie_node (NULL-safe).
 * @return User-space payload pointer, or NULL if @p n is NULL.
 */
#define TRIE_USERSPACE(n) ((n) != NULL ? (void *)((trie_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space payload pointer back to its intrusive @c trie_node header.
 * @param p User-space payload pointer (NULL-safe).
 * @return Pointer to the preceding @c trie_node header, or NULL if @p p is NULL.
 */
#define TRIE_HEADER(p)    ((p) != NULL ? ((trie_node *)(p) - 1) : NULL)

/** @} */

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize a new empty trie container.
 *
 * @return Pointer to the initialized @c trie, or NULL on allocation failure.
 */
trie EXPORT *trie_init(void);

/**
 * @brief Remove all keys and nodes from the trie, leaving it empty and ready for reuse.
 *
 * Traverses the trie iteratively in O(1) auxiliary space without recursion.
 * Internal routing nodes are freed automatically; for each terminal user node,
 * @p fn is invoked on its user-space pointer if @p fn is non-NULL (pass
 * @c trie_freenode for standard allocations, a custom pool deallocator for
 * pooled nodes, or NULL to unlink without freeing).
 *
 * @param t        Target trie (NULL-safe).
 * @param fn       Optional destructor callback for terminal user-space pointers.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT trie_clear(trie *t, trie_free fn, void *user_ctx);

/**
 * @brief Clear all nodes in the trie and free the @c trie container itself.
 *
 * @param t        Target trie (NULL-safe).
 * @param fn       Optional destructor callback for terminal user-space pointers.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 */
void EXPORT trie_kill(trie *t, trie_free fn, void *user_ctx);

/**
 * @brief Allocate a zero-initialized intrusive trie node plus @p size payload bytes.
 *
 * Allocates @c sizeof(trie_node) + @p size in a single @c calloc call and returns
 * @c TRIE_USERSPACE(node).
 *
 * @param size Number of usable payload bytes to allocate after the node header.
 * @return User-space pointer to the new node payload, or NULL on size overflow
 *         or allocation failure.
 */
void EXPORT *trie_newnode(size_t size);

/**
 * @brief Free an intrusive node previously allocated with trie_newnode().
 *
 * @param ptr User-space pointer returned by trie_newnode() (NULL-safe).
 */
void EXPORT trie_freenode(void *ptr);

/**
 * @brief ::trie_free adapter wrapping trie_freenode() for trie_clear(), trie_kill(), and trie_delete_prefix().
 *
 * @param ptr      User-space pointer returned by trie_newnode() (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT trie_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Insert an intrusive payload node under a NUL-terminated string key.
 *
 * Rejects duplicate keys or already-attached nodes without modifying the trie.
 *
 * @param t    Target trie.
 * @param key  NUL-terminated key string (must not be NULL).
 * @param data Unattached user-space pointer allocated via trie_newnode() or custom allocator.
 * @return @p data on insertion, or NULL on duplicate key, invalid args, or OOM.
 */
void EXPORT *trie_insert(trie *t, const char *key, void *data);

/**
 * @brief Insert an intrusive payload node under an arbitrary binary byte key.
 *
 * Supports embedded NUL bytes and zero-length keys (@p len == 0).
 *
 * @param t    Target trie.
 * @param key  Pointer to key bytes (must not be NULL unless @p len == 0).
 * @param len  Length of @p key in bytes.
 * @param data Unattached user-space pointer allocated via trie_newnode() or custom allocator.
 * @return @p data on insertion, or NULL on duplicate key, invalid args, or OOM.
 */
void EXPORT *trie_insert_mem(trie *t, const void *key, size_t len, void *data);

/**
 * @brief Insert @p data under @p key, or replace an existing entry in place.
 *
 * If @p key already exists, its terminal node is replaced by @c TRIE_HEADER(data)
 * and the displaced user-space pointer is written to @p *old_data (if non-NULL).
 *
 * @param t        Target trie.
 * @param key      NUL-terminated key string.
 * @param data     User-space pointer to store.
 * @param old_data Optional output receiving the displaced user-space pointer on update.
 * @return @p data on success, or NULL on invalid arguments or allocation failure.
 */
void EXPORT *trie_upsert(trie *t, const char *key, void *data, void **old_data);

/**
 * @brief Insert @p data under a binary key, or replace an existing entry in place.
 *
 * @param t        Target trie.
 * @param key      Pointer to key bytes.
 * @param len      Length of @p key in bytes.
 * @param data     User-space pointer to store.
 * @param old_data Optional output receiving the displaced user-space pointer on update.
 * @return @p data on success, or NULL on invalid arguments or allocation failure.
 */
void EXPORT *trie_upsert_mem(trie *t, const void *key, size_t len,
                             void *data, void **old_data);

/**
 * @brief Look up the user-space payload associated with a NUL-terminated key.
 *
 * @param t   Source trie.
 * @param key NUL-terminated key string to search for.
 * @return User-space payload pointer if found, or NULL if absent.
 */
void EXPORT *trie_search(const trie *t, const char *key);

/**
 * @brief Look up the user-space payload associated with an arbitrary binary key.
 *
 * @param t   Source trie.
 * @param key Pointer to key bytes.
 * @param len Length of @p key in bytes.
 * @return User-space payload pointer if found, or NULL if absent.
 */
void EXPORT *trie_search_mem(const trie *t, const void *key, size_t len);

/**
 * @brief Test whether a NUL-terminated key exists in the trie.
 *
 * @param t   Source trie.
 * @param key NUL-terminated key string.
 * @return 1 if present, 0 otherwise.
 */
int EXPORT trie_contains(const trie *t, const char *key);

/**
 * @brief Test whether a binary byte key exists in the trie.
 *
 * @param t   Source trie.
 * @param key Pointer to key bytes.
 * @param len Length of @p key in bytes.
 * @return 1 if present, 0 otherwise.
 */
int EXPORT trie_contains_mem(const trie *t, const void *key, size_t len);

/**
 * @brief Unlink and return the terminal node matching a NUL-terminated key.
 *
 * Prunes any resulting dead-end internal routing ancestors and returns the
 * unlinked user-space pointer to the caller (free with trie_freenode() or custom
 * deallocator).
 *
 * @param t   Target trie.
 * @param key NUL-terminated key string to remove.
 * @return Unlinked user-space payload pointer, or NULL if not found.
 */
void EXPORT *trie_delete(trie *t, const char *key);

/**
 * @brief Unlink and return the terminal node matching a binary byte key.
 *
 * @param t   Target trie.
 * @param key Pointer to key bytes.
 * @param len Length of @p key in bytes.
 * @return Unlinked user-space payload pointer, or NULL if not found.
 */
void EXPORT *trie_delete_mem(trie *t, const void *key, size_t len);

/**
 * @brief Unlink an exact terminal node directly via its user-space pointer.
 *
 * Uses intrusive parent links in O(depth) without requiring the key string.
 *
 * @param t    Target trie.
 * @param data User-space pointer currently stored in @p t.
 * @return @p data if unlinked, or NULL if @p t or @p data is invalid.
 */
void EXPORT *trie_remove(trie *t, void *data);

/**
 * @brief Check whether at least one key in the trie starts with @p prefix.
 *
 * @param t      Source trie.
 * @param prefix NUL-terminated prefix string.
 * @return 1 if any stored key begins with @p prefix, 0 otherwise.
 */
int EXPORT trie_has_prefix(const trie *t, const char *prefix);

/**
 * @brief Check whether at least one key in the trie starts with a binary prefix.
 *
 * @param t      Source trie.
 * @param prefix Pointer to prefix bytes.
 * @param len    Length of @p prefix in bytes.
 * @return 1 if any stored key begins with @p prefix, 0 otherwise.
 */
int EXPORT trie_has_prefix_mem(const trie *t, const void *prefix, size_t len);

/**
 * @brief Find the stored key that is the longest prefix of @p query.
 *
 * Useful for IP/URL routing tables, dictionary segmentation, and lexer rules.
 *
 * @param t         Source trie.
 * @param query     NUL-terminated input string to match against.
 * @param match_len Optional output receiving the matched prefix byte length.
 * @return User-space payload of the longest matching prefix key, or NULL if none match.
 */
void EXPORT *trie_longest_prefix(const trie *t, const char *query, size_t *match_len);

/**
 * @brief Find the stored key that is the longest prefix of a binary @p query.
 *
 * @param t         Source trie.
 * @param query     Pointer to input bytes.
 * @param len       Length of @p query in bytes.
 * @param match_len Optional output receiving the matched prefix byte length.
 * @return User-space payload of the longest matching prefix key, or NULL if none match.
 */
void EXPORT *trie_longest_prefix_mem(const trie *t, const void *query,
                                     size_t len, size_t *match_len);

/**
 * @brief Count how many stored keys begin with the given NUL-terminated @p prefix.
 *
 * @param t      Source trie.
 * @param prefix NUL-terminated prefix string (pass "" to count all keys).
 * @return Number of stored keys sharing @p prefix.
 */
size_t EXPORT trie_count_prefix(const trie *t, const char *prefix);

/**
 * @brief Count how many stored keys begin with the given binary @p prefix.
 *
 * @param t      Source trie.
 * @param prefix Pointer to prefix bytes.
 * @param len    Length of @p prefix in bytes.
 * @return Number of stored keys sharing @p prefix.
 */
size_t EXPORT trie_count_prefix_mem(const trie *t, const void *prefix, size_t len);

/**
 * @brief Remove and destroy all keys sharing a NUL-terminated @p prefix.
 *
 * @param t        Target trie.
 * @param prefix   NUL-terminated prefix string.
 * @param fn       Optional destructor callback invoked on each removed user-space pointer.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 * @return Number of keys removed from the trie.
 */
size_t EXPORT trie_delete_prefix(trie *t, const char *prefix, trie_free fn, void *user_ctx);

/**
 * @brief Remove and destroy all keys sharing a binary @p prefix.
 *
 * @param t        Target trie.
 * @param prefix   Pointer to prefix bytes.
 * @param len      Length of @p prefix in bytes.
 * @param fn       Optional destructor callback invoked on each removed user-space pointer.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn (may be NULL).
 * @return Number of keys removed from the trie.
 */
size_t EXPORT trie_delete_prefix_mem(trie *t, const void *prefix,
                                     size_t len, trie_free fn, void *user_ctx);

/**
 * @brief Compute the byte length of the key associated with a stored node.
 *
 * Walks parent pointers from @c TRIE_HEADER(data) to the root in O(depth).
 *
 * @param data User-space pointer of a node currently linked in a trie.
 * @return Key length in bytes (0 if @p data is NULL or at root).
 */
size_t EXPORT trie_key_len(const void *data);

/**
 * @brief Reconstruct the NUL-terminated key string for a stored node into @p buf.
 *
 * Writes at most @p buf_size - 1 bytes plus a NUL terminator when @p buf != NULL
 * and @p buf_size > 0, and always returns the full key length (excluding NUL).
 *
 * @param data     User-space pointer of a node currently linked in a trie.
 * @param buf      Destination character buffer (may be NULL to query length).
 * @param buf_size Capacity of @p buf in bytes.
 * @return Full key length in bytes (excluding NUL terminator).
 */
size_t EXPORT trie_get_key(const void *data, char *buf, size_t buf_size);

/**
 * @brief Reconstruct the raw binary key bytes for a stored node into @p buf.
 *
 * Copies up to @p buf_size bytes into @p buf (without appending a NUL byte)
 * and returns the full key length in bytes.
 *
 * @param data     User-space pointer of a node currently linked in a trie.
 * @param buf      Destination byte buffer (may be NULL to query length).
 * @param buf_size Capacity of @p buf in bytes.
 * @return Full key length in bytes.
 */
size_t EXPORT trie_get_key_mem(const void *data, void *buf, size_t buf_size);

/**
 * @brief Return the lexicographically smallest (first) entry in the trie.
 *
 * @param t Source trie.
 * @return User-space pointer of the first entry, or NULL if empty.
 */
void EXPORT *trie_getfirst(const trie *t);

/**
 * @brief Return the lexicographically largest (last) entry in the trie.
 *
 * @param t Source trie.
 * @return User-space pointer of the last entry, or NULL if empty.
 */
void EXPORT *trie_getlast(const trie *t);

/**
 * @brief Advance to the next entry in ascending lexicographical order.
 *
 * Operates directly via intrusive links on @p prev without needing the @c trie pointer.
 *
 * @param prev User-space pointer of the current entry.
 * @return User-space pointer of the next entry, or NULL at the end of the trie.
 */
void EXPORT *trie_getnext(const void *prev);

/**
 * @brief Step backward to the previous entry in descending lexicographical order.
 *
 * Operates directly via intrusive links on @p curr without needing the @c trie pointer.
 *
 * @param curr User-space pointer of the current entry.
 * @return User-space pointer of the previous entry, or NULL at the start of the trie.
 */
void EXPORT *trie_getprev(const void *curr);

/**
 * @brief Return the first lexicographical entry matching @p prefix.
 *
 * @param t      Source trie.
 * @param prefix NUL-terminated prefix string.
 * @return User-space pointer of the first matching entry, or NULL if none match.
 */
void EXPORT *trie_prefix_first(const trie *t, const char *prefix);

/**
 * @brief Return the first lexicographical entry matching a binary @p prefix.
 *
 * @param t      Source trie.
 * @param prefix Pointer to prefix bytes.
 * @param len    Length of @p prefix in bytes.
 * @return User-space pointer of the first matching entry, or NULL if none match.
 */
void EXPORT *trie_prefix_first_mem(const trie *t, const void *prefix, size_t len);

/**
 * @brief Advance to the next entry within the subtree rooted at @p prefix.
 *
 * @param t      Source trie.
 * @param prefix NUL-terminated prefix string bounding the iteration.
 * @param prev   User-space pointer of the current matching entry.
 * @return Next matching user-space pointer, or NULL when the prefix range ends.
 */
void EXPORT *trie_prefix_next(const trie *t, const char *prefix, const void *prev);

/**
 * @brief Advance to the next entry within the subtree rooted at a binary @p prefix.
 *
 * @param t      Source trie.
 * @param prefix Pointer to prefix bytes bounding the iteration.
 * @param len    Length of @p prefix in bytes.
 * @param prev   User-space pointer of the current matching entry.
 * @return Next matching user-space pointer, or NULL when the prefix range ends.
 */
void EXPORT *trie_prefix_next_mem(const trie *t, const void *prefix,
                                  size_t len, const void *prev);

/**
 * @brief Traverse all terminal entries in ascending or descending lexicographical order.
 *
 * @param t        Source trie.
 * @param order    @c TRIE_TRAVERSE_ASC or @c TRIE_TRAVERSE_DESC.
 * @param visit    Callback invoked for each terminal entry.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all entries were visited, -1 on invalid @p order, or the non-zero
 *         return value from @p visit if stopped early.
 */
int EXPORT trie_traverse(const trie *t, int order, trie_visit_fn visit, void *user_ctx);

/**
 * @brief Iterate over all entries matching a NUL-terminated @p prefix in ascending order.
 *
 * @param t        Source trie.
 * @param prefix   NUL-terminated prefix string.
 * @param visit    Callback invoked for each matching entry.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all matching entries were visited, or the non-zero return value from @p visit.
 */
int EXPORT trie_prefix_foreach(const trie *t, const char *prefix,
                               trie_visit_fn visit, void *user_ctx);

/**
 * @brief Iterate over all entries matching a binary @p prefix in ascending order.
 *
 * @param t        Source trie.
 * @param prefix   Pointer to prefix bytes.
 * @param len      Length of @p prefix in bytes.
 * @param visit    Callback invoked for each matching entry.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all matching entries were visited, or the non-zero return value from @p visit.
 */
int EXPORT trie_prefix_foreach_mem(const trie *t, const void *prefix, size_t len,
                                   trie_visit_fn visit, void *user_ctx);

/**
 * @brief Return the total number of keys currently stored in the trie.
 *
 * @param t Source trie.
 * @return Active key count (0 if @p t is NULL).
 */
size_t EXPORT trie_size(const trie *t);

/**
 * @brief Check whether the trie contains zero keys.
 *
 * @param t Source trie.
 * @return 1 if empty or NULL, 0 otherwise.
 */
int EXPORT trie_is_empty(const trie *t);

/**
 * @brief Compute the maximum key length (edge depth) currently stored in the trie.
 *
 * @param t Source trie.
 * @return Maximum depth in bytes (0 if @p t is NULL or empty).
 */
size_t EXPORT trie_max_depth(const trie *t);

/**
 * @brief Render the trie hierarchy to @p fp using ASCII directory-tree connectors.
 *
 * Displays edge characters/bytes, `[END]` markers on terminal nodes, and invokes
 * @p print_fn on each terminal user-space pointer if @p print_fn is non-NULL.
 *
 * @param t        Source trie.
 * @param fp       Destination output stream (defaults to @c stdout if NULL).
 * @param print_fn Optional callback to print user-space payload details.
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn (may be NULL).
 */
void EXPORT trie_dump(const trie *t, FILE *fp, trie_print_fn print_fn, void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_trie.c
 * Beginner sample demonstrating the intrusive LCRS prefix tree
 */
#endif /* TRIE_H */