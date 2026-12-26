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
 * @file trie.c
 * @brief Implementation of the generic intrusive prefix tree (Trie).
 */

#include "libdglib.h"
#include "trie.h"
#include <stdlib.h>
#include <string.h>

#define TRIE_MAX_DUMP_DEPTH 256

/* check whether an intrusive user node is already attached in a trie */
static int trie_node_is_attached(const trie *t, const trie_node *n)
{
    if (n == NULL) {
        return 0;
    }
    if (n->parent != NULL || n->first_child != NULL ||
        n->prev_sibling != NULL || n->next_sibling != NULL ||
        n->internal_node != 0) {
        return 1;
    }
    if (t != NULL && t->root == n) {
        return 1;
    }
    return 0;
}

/* allocate a bare internal prefix-routing node */
static trie_node *trie_new_internal(void)
{
    trie_node *n;

    n = (trie_node *)g_dg_alloc.calloc_fn(1, sizeof(trie_node));
    if (n != NULL) {
        n->internal_node = 1;
    }
    return n;
}

/* find child of `parent` matching `byte` (children are sorted ascending) */
static trie_node *trie_find_child(const trie_node *parent, unsigned char byte)
{
    trie_node *curr;

    if (parent == NULL) {
        return NULL;
    }

    curr = parent->first_child;
    while (curr != NULL && curr->key_byte < byte) {
        curr = curr->next_sibling;
    }

    if (curr != NULL && curr->key_byte == byte) {
        return curr;
    }
    return NULL;
}

/* insert `child` into `parent`'s sorted child list */
static void trie_attach_child(trie_node *parent, trie_node *child)
{
    trie_node *curr;
    trie_node *prev;

    child->parent = parent;
    child->prev_sibling = NULL;
    child->next_sibling = NULL;

    prev = NULL;
    curr = parent->first_child;
    while (curr != NULL && curr->key_byte < child->key_byte) {
        prev = curr;
        curr = curr->next_sibling;
    }

    child->prev_sibling = prev;
    child->next_sibling = curr;

    if (prev != NULL) {
        prev->next_sibling = child;
    } else {
        parent->first_child = child;
    }

    if (curr != NULL) {
        curr->prev_sibling = child;
    }
}

/* unlink `child` from its parent and siblings */
static void trie_detach_child(trie_node *child)
{
    trie_node *parent;

    if (child == NULL) {
        return;
    }

    parent = child->parent;
    if (child->prev_sibling != NULL) {
        child->prev_sibling->next_sibling = child->next_sibling;
    } else if (parent != NULL) {
        parent->first_child = child->next_sibling;
    }

    if (child->next_sibling != NULL) {
        child->next_sibling->prev_sibling = child->prev_sibling;
    }

    child->parent = NULL;
    child->prev_sibling = NULL;
    child->next_sibling = NULL;
}

/* replace `old_node` in place with `new_node`, transferring all tree links */
static void trie_replace_node(trie *t, trie_node *old_node, trie_node *new_node)
{
    trie_node *child;

    new_node->parent = old_node->parent;
    new_node->first_child = old_node->first_child;
    new_node->prev_sibling = old_node->prev_sibling;
    new_node->next_sibling = old_node->next_sibling;
    new_node->key_byte = old_node->key_byte;

    if (old_node->parent != NULL) {
        if (old_node->parent->first_child == old_node) {
            old_node->parent->first_child = new_node;
        }
    } else {
        t->root = new_node;
    }

    if (old_node->prev_sibling != NULL) {
        old_node->prev_sibling->next_sibling = new_node;
    }
    if (old_node->next_sibling != NULL) {
        old_node->next_sibling->prev_sibling = new_node;
    }

    for (child = new_node->first_child; child != NULL; child = child->next_sibling) {
        child->parent = new_node;
    }

    old_node->parent = NULL;
    old_node->first_child = NULL;
    old_node->prev_sibling = NULL;
    old_node->next_sibling = NULL;
}

/* prune upward any childless non-terminal internal routing nodes */
static void trie_prune_upward(trie *t, trie_node *node)
{
    trie_node *parent;

    while (node != NULL && node->first_child == NULL && node->is_end == 0) {
        parent = node->parent;
        if (parent != NULL) {
            trie_detach_child(node);
        } else {
            t->root = NULL;
        }
        if (node->internal_node) {
            g_dg_alloc.free_fn(node);
        }
        node = parent;
    }
}

/* non-recursive O(1)-space post-order teardown of an entire subtree */
static size_t trie_destroy_subtree(trie_node *subroot, trie_free fn, void *user_ctx)
{
    trie_node *curr;
    trie_node *parent;
    trie_node *next_sib;
    size_t removed_keys;

    if (subroot == NULL) {
        return 0;
    }

    removed_keys = 0;
    curr = subroot;

    while (curr != NULL) {
        if (curr->first_child != NULL) {
            curr = curr->first_child;
        } else {
            parent = (curr == subroot) ? NULL : curr->parent;
            next_sib = (curr == subroot) ? NULL : curr->next_sibling;

            if (parent != NULL) {
                parent->first_child = next_sib;
                if (next_sib != NULL) {
                    next_sib->prev_sibling = NULL;
                }
            }

            curr->parent = NULL;
            curr->prev_sibling = NULL;
            curr->next_sibling = NULL;

            if (curr->internal_node) {
                g_dg_alloc.free_fn(curr);
            } else {
                if (curr->is_end) {
                    removed_keys++;
                }
                curr->is_end = 0;
                if (fn != NULL) {
                    fn(TRIE_USERSPACE(curr), user_ctx);
                }
            }

            curr = (next_sib != NULL) ? next_sib : parent;
        }
    }

    return removed_keys;
}

/* walk down from root matching `len` bytes; returns node or NULL */
static trie_node *trie_walk_bytes(const trie *t, const unsigned char *bytes, size_t len)
{
    trie_node *curr;
    size_t i;

    if (t == NULL || t->root == NULL) {
        return NULL;
    }
    if (len > 0 && bytes == NULL) {
        return NULL;
    }

    curr = t->root;
    for (i = 0; i < len; i++) {
        curr = trie_find_child(curr, bytes[i]);
        if (curr == NULL) {
            return NULL;
        }
    }

    return curr;
}

/* descend leftmost from `node` until reaching a terminal node */
static trie_node *trie_leftmost_terminal(trie_node *node)
{
    while (node != NULL && node->is_end == 0) {
        node = node->first_child;
    }
    return node;
}

/* descend rightmost from `node` to its deepest rightmost terminal node */
static trie_node *trie_rightmost_terminal(trie_node *node)
{
    trie_node *child;

    while (node != NULL && node->first_child != NULL) {
        child = node->first_child;
        while (child->next_sibling != NULL) {
            child = child->next_sibling;
        }
        node = child;
    }
    return (node != NULL && node->is_end) ? node : NULL;
}

/* core insertion / upsert engine for arbitrary byte keys */
static void *trie_put_internal(trie *t, const void *key, size_t len,
                               void *data, int allow_replace, void **old_data)
{
    const unsigned char *bytes;
    trie_node *user_node;
    trie_node *curr;
    trie_node *child;
    trie_node *created_head;
    size_t i;

    if (old_data != NULL) {
        *old_data = NULL;
    }

    if (t == NULL || data == NULL || (len > 0 && key == NULL)) {
        return NULL;
    }

    bytes = (const unsigned char *)key;
    user_node = TRIE_HEADER(data);

    /* handle self-upsert before checking attachment or touching intrusive links */
    if (allow_replace && t->root != NULL) {
        curr = trie_walk_bytes(t, bytes, len);
        if (curr == user_node && curr->is_end) {
            if (old_data != NULL) {
                *old_data = data;
            }
            return data;
        }
    }

    /* reject nodes already linked into a trie */
    if (trie_node_is_attached(t, user_node)) {
        return NULL;
    }

    /* empty trie: create root if needed */
    if (t->root == NULL) {
        if (len == 0) {
            user_node->parent = NULL;
            user_node->first_child = NULL;
            user_node->next_sibling = NULL;
            user_node->prev_sibling = NULL;
            user_node->key_byte = 0;
            user_node->is_end = 1;
            user_node->internal_node = 0;
            t->root = user_node;
            t->size = 1;
            return data;
        }
        t->root = trie_new_internal();
        if (t->root == NULL) {
            return NULL;
        }
    }

    /* walk existing prefix as far as possible */
    curr = t->root;
    i = 0;
    while (i < len) {
        child = trie_find_child(curr, bytes[i]);
        if (child == NULL) {
            break;
        }
        curr = child;
        i++;
    }

    /* case 1: exact node already exists in the trie */
    if (i == len) {
        if (curr->is_end) {
            if (!allow_replace) {
                return NULL;
            }
            if (old_data != NULL) {
                *old_data = TRIE_USERSPACE(curr);
            }
            user_node->is_end = 1;
            user_node->internal_node = 0;
            trie_replace_node(t, curr, user_node);
            curr->is_end = 0;
            return data;
        }

        /* promote internal routing node into user terminal node */
        user_node->is_end = 1;
        user_node->internal_node = 0;
        trie_replace_node(t, curr, user_node);
        if (curr->internal_node) {
            g_dg_alloc.free_fn(curr);
        }
        t->size++;
        return data;
    }

    /* case 2: build remaining suffix chain [i .. len - 1] */
    created_head = NULL;

    while (i < len - 1) {
        child = trie_new_internal();
        if (child == NULL) {
            if (created_head != NULL) {
                trie_detach_child(created_head);
                trie_destroy_subtree(created_head, NULL, NULL);
            }
            if (t->size == 0 && t->root != NULL && t->root->first_child == NULL) {
                g_dg_alloc.free_fn(t->root);
                t->root = NULL;
            }
            return NULL;
        }
        child->key_byte = bytes[i];
        trie_attach_child(curr, child);
        if (created_head == NULL) {
            created_head = child;
        }
        curr = child;
        i++;
    }

    user_node->parent = NULL;
    user_node->first_child = NULL;
    user_node->next_sibling = NULL;
    user_node->prev_sibling = NULL;
    user_node->key_byte = bytes[len - 1];
    user_node->is_end = 1;
    user_node->internal_node = 0;
    trie_attach_child(curr, user_node);
    t->size++;

    return data;
}

/* core unlink helper for an existing terminal trie_node */
static void *trie_unlink_terminal(trie *t, trie_node *target)
{
    trie_node *replacement;
    trie_node *parent;
    void *user_ptr;

    if (t == NULL || target == NULL || target->is_end == 0) {
        return NULL;
    }

    user_ptr = TRIE_USERSPACE(target);

    /* if target still has children, demote it to an internal routing node */
    if (target->first_child != NULL) {
        replacement = trie_new_internal();
        if (replacement == NULL) {
            return NULL;
        }
        trie_replace_node(t, target, replacement);
        target->is_end = 0;
        t->size--;
        return user_ptr;
    }

    /* target is a leaf: detach and prune dead-end internal ancestors */
    parent = target->parent;
    if (parent != NULL) {
        trie_detach_child(target);
    } else {
        t->root = NULL;
    }

    target->is_end = 0;
    t->size--;

    if (parent != NULL) {
        trie_prune_upward(t, parent);
    }

    return user_ptr;
}

/* depth-bounded recursive helper for ASCII directory-style tree dump */
static void trie_dump_node(const trie_node *node, FILE *fp,
                           const char *prefix_str, int is_last, int is_root,
                           size_t depth, trie_print_fn print_fn, void *user_ctx)
{
    char next_prefix[512];
    const trie_node *child;
    size_t plen;

    if (node == NULL) {
        return;
    }

    if (is_root) {
        fprintf(fp, "(root)");
    } else {
        fprintf(fp, "%s%s ", prefix_str, is_last ? "+- " : "|- ");
        if (node->key_byte >= 32 && node->key_byte <= 126) {
            fprintf(fp, "'%c' (0x%02X)", (char)node->key_byte, (unsigned int)node->key_byte);
        } else {
            fprintf(fp, "0x%02X", (unsigned int)node->key_byte);
        }
    }

    if (node->is_end) {
        fprintf(fp, " [END]");
        if (print_fn != NULL) {
            fprintf(fp, " -> ");
            print_fn(fp, TRIE_USERSPACE(node), user_ctx);
        }
    }
    fprintf(fp, "\n");

    if (depth + 1 >= TRIE_MAX_DUMP_DEPTH) {
        return;
    }

    plen = strlen(prefix_str);
    if (is_root) {
        next_prefix[0] = '\0';
    } else if (plen + 4 < sizeof(next_prefix)) {
        memcpy(next_prefix, prefix_str, plen);
        memcpy(next_prefix + plen, is_last ? "   " : "|  ", 4);
    } else {
        memcpy(next_prefix, prefix_str, sizeof(next_prefix) - 1);
        next_prefix[sizeof(next_prefix) - 1] = '\0';
    }

    for (child = node->first_child; child != NULL; child = child->next_sibling) {
        trie_dump_node(child, fp, next_prefix,
                       (child->next_sibling == NULL) ? 1 : 0, 0,
                       depth + 1, print_fn, user_ctx);
    }
}

/**
 * @brief Allocate and initialize a new empty trie container.
 *
 * @return Pointer to the initialized @c trie, or NULL on allocation failure.
 */
trie *trie_init(void)
{
    trie *t;

    t = (trie *)g_dg_alloc.calloc_fn(1, sizeof(trie));
    if (t != NULL) {
        t->root = NULL;
        t->size = 0;
    }
    return t;
}

/**
 * @brief Remove all keys and nodes from the trie, leaving it empty and ready for reuse.
 *
 * @param t        Target trie (NULL-safe).
 * @param fn       Optional destructor callback for terminal user-space pointers.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn.
 */
void trie_clear(trie *t, trie_free fn, void *user_ctx)
{
    if (t == NULL) {
        return;
    }

    trie_destroy_subtree(t->root, fn, user_ctx);
    t->root = NULL;
    t->size = 0;
}

/**
 * @brief Clear all nodes in the trie and free the @c trie container itself.
 *
 * @param t        Target trie (NULL-safe).
 * @param fn       Optional destructor callback for terminal user-space pointers.
 * @param user_ctx Opaque caller context pointer forwarded to trie_clear().
 */
void trie_kill(trie *t, trie_free fn, void *user_ctx)
{
    if (t != NULL) {
        trie_clear(t, fn, user_ctx);
        g_dg_alloc.free_fn(t);
    }
}

/**
 * @brief Allocate a zero-initialized intrusive trie node plus @p size payload bytes.
 *
 * @param size Number of usable payload bytes to allocate after the node header.
 * @return User-space pointer to the new node payload, or NULL on overflow or OOM.
 */
void *trie_newnode(size_t size)
{
    trie_node *node;

    if (size > ((size_t)-1) - sizeof(trie_node)) {
        return NULL;
    }

    node = (trie_node *)g_dg_alloc.calloc_fn(1, sizeof(trie_node) + size);
    return TRIE_USERSPACE(node);
}

/**
 * @brief Free an intrusive node previously allocated with trie_newnode().
 *
 * @param ptr User-space pointer returned by trie_newnode() (NULL-safe).
 */
void trie_freenode(void *ptr)
{
    trie_node *node;

    node = TRIE_HEADER(ptr);
    if (node != NULL) {
        g_dg_alloc.free_fn(node);
    }
}

void trie_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    trie_freenode(ptr);
}

/**
 * @brief Insert an intrusive payload node under a NUL-terminated string key.
 *
 * @param t    Target trie.
 * @param key  NUL-terminated key string (must not be NULL).
 * @param data Unattached user-space pointer allocated via trie_newnode() or custom allocator.
 * @return @p data on insertion, or NULL on duplicate key, invalid args, or OOM.
 */
void *trie_insert(trie *t, const char *key, void *data)
{
    if (key == NULL) {
        return NULL;
    }
    return trie_put_internal(t, key, strlen(key), data, 0, NULL);
}

/**
 * @brief Insert an intrusive payload node under an arbitrary binary byte key.
 *
 * @param t    Target trie.
 * @param key  Pointer to key bytes (must not be NULL unless @p len == 0).
 * @param len  Length of @p key in bytes.
 * @param data Unattached user-space pointer allocated via trie_newnode() or custom allocator.
 * @return @p data on insertion, or NULL on duplicate key, invalid args, or OOM.
 */
void *trie_insert_mem(trie *t, const void *key, size_t len, void *data)
{
    return trie_put_internal(t, key, len, data, 0, NULL);
}

/**
 * @brief Insert @p data under @p key, or replace an existing entry in place.
 *
 * @param t        Target trie.
 * @param key      NUL-terminated key string.
 * @param data     User-space pointer to store.
 * @param old_data Optional output receiving the displaced user-space pointer on update.
 * @return @p data on success, or NULL on invalid arguments or allocation failure.
 */
void *trie_upsert(trie *t, const char *key, void *data, void **old_data)
{
    if (key == NULL) {
        if (old_data != NULL) {
            *old_data = NULL;
        }
        return NULL;
    }
    return trie_put_internal(t, key, strlen(key), data, 1, old_data);
}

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
void *trie_upsert_mem(trie *t, const void *key, size_t len,
                      void *data, void **old_data)
{
    return trie_put_internal(t, key, len, data, 1, old_data);
}

/**
 * @brief Look up the user-space payload associated with a NUL-terminated key.
 *
 * @param t   Source trie.
 * @param key NUL-terminated key string to search for.
 * @return User-space payload pointer if found, or NULL if absent.
 */
void *trie_search(const trie *t, const char *key)
{
    if (key == NULL) {
        return NULL;
    }
    return trie_search_mem(t, key, strlen(key));
}

/**
 * @brief Look up the user-space payload associated with an arbitrary binary key.
 *
 * @param t   Source trie.
 * @param key Pointer to key bytes.
 * @param len Length of @p key in bytes.
 * @return User-space payload pointer if found, or NULL if absent.
 */
void *trie_search_mem(const trie *t, const void *key, size_t len)
{
    trie_node *node;

    node = trie_walk_bytes(t, (const unsigned char *)key, len);
    if (node != NULL && node->is_end) {
        return TRIE_USERSPACE(node);
    }
    return NULL;
}

/**
 * @brief Test whether a NUL-terminated key exists in the trie.
 *
 * @param t   Source trie.
 * @param key NUL-terminated key string.
 * @return 1 if present, 0 otherwise.
 */
int trie_contains(const trie *t, const char *key)
{
    return (trie_search(t, key) != NULL) ? 1 : 0;
}

/**
 * @brief Test whether a binary byte key exists in the trie.
 *
 * @param t   Source trie.
 * @param key Pointer to key bytes.
 * @param len Length of @p key in bytes.
 * @return 1 if present, 0 otherwise.
 */
int trie_contains_mem(const trie *t, const void *key, size_t len)
{
    return (trie_search_mem(t, key, len) != NULL) ? 1 : 0;
}

/**
 * @brief Unlink and return the terminal node matching a NUL-terminated key.
 *
 * @param t   Target trie.
 * @param key NUL-terminated key string to remove.
 * @return Unlinked user-space payload pointer, or NULL if not found.
 */
void *trie_delete(trie *t, const char *key)
{
    if (key == NULL) {
        return NULL;
    }
    return trie_delete_mem(t, key, strlen(key));
}

/**
 * @brief Unlink and return the terminal node matching a binary byte key.
 *
 * @param t   Target trie.
 * @param key Pointer to key bytes.
 * @param len Length of @p key in bytes.
 * @return Unlinked user-space payload pointer, or NULL if not found.
 */
void *trie_delete_mem(trie *t, const void *key, size_t len)
{
    trie_node *target;

    target = trie_walk_bytes(t, (const unsigned char *)key, len);
    if (target == NULL || target->is_end == 0) {
        return NULL;
    }
    return trie_unlink_terminal(t, target);
}

/**
 * @brief Unlink an exact terminal node directly via its user-space pointer.
 *
 * @param t    Target trie.
 * @param data User-space pointer currently stored in @p t.
 * @return @p data if unlinked, or NULL if @p t or @p data is invalid.
 */
void *trie_remove(trie *t, void *data)
{
    trie_node *target;
    trie_node *check;

    if (t == NULL || data == NULL || t->root == NULL) {
        return NULL;
    }

    target = TRIE_HEADER(data);
    if (target->is_end == 0 || target->internal_node != 0) {
        return NULL;
    }

    /* verify node belongs to this trie */
    check = target;
    while (check->parent != NULL) {
        check = check->parent;
    }
    if (check != t->root) {
        return NULL;
    }

    return trie_unlink_terminal(t, target);
}

/**
 * @brief Check whether at least one key in the trie starts with @p prefix.
 *
 * @param t      Source trie.
 * @param prefix NUL-terminated prefix string.
 * @return 1 if any stored key begins with @p prefix, 0 otherwise.
 */
int trie_has_prefix(const trie *t, const char *prefix)
{
    if (prefix == NULL) {
        return 0;
    }
    return trie_has_prefix_mem(t, prefix, strlen(prefix));
}

/**
 * @brief Check whether at least one key in the trie starts with a binary prefix.
 *
 * @param t      Source trie.
 * @param prefix Pointer to prefix bytes.
 * @param len    Length of @p prefix in bytes.
 * @return 1 if any stored key begins with @p prefix, 0 otherwise.
 */
int trie_has_prefix_mem(const trie *t, const void *prefix, size_t len)
{
    trie_node *anchor;

    if (t == NULL || t->size == 0) {
        return 0;
    }
    anchor = trie_walk_bytes(t, (const unsigned char *)prefix, len);
    return (anchor != NULL) ? 1 : 0;
}

/**
 * @brief Find the stored key that is the longest prefix of @p query.
 *
 * @param t         Source trie.
 * @param query     NUL-terminated input string to match against.
 * @param match_len Optional output receiving the matched prefix byte length.
 * @return User-space payload of the longest matching prefix key, or NULL if none match.
 */
void *trie_longest_prefix(const trie *t, const char *query, size_t *match_len)
{
    if (query == NULL) {
        if (match_len != NULL) {
            *match_len = 0;
        }
        return NULL;
    }
    return trie_longest_prefix_mem(t, query, strlen(query), match_len);
}

/**
 * @brief Find the stored key that is the longest prefix of a binary @p query.
 *
 * @param t         Source trie.
 * @param query     Pointer to input bytes.
 * @param len       Length of @p query in bytes.
 * @param match_len Optional output receiving the matched prefix byte length.
 * @return User-space payload of the longest matching prefix key, or NULL if none match.
 */
void *trie_longest_prefix_mem(const trie *t, const void *query,
                              size_t len, size_t *match_len)
{
    const unsigned char *bytes;
    trie_node *curr;
    trie_node *best;
    size_t best_len;
    size_t i;

    if (match_len != NULL) {
        *match_len = 0;
    }

    if (t == NULL || t->root == NULL || (len > 0 && query == NULL)) {
        return NULL;
    }

    bytes = (const unsigned char *)query;
    curr = t->root;
    best = curr->is_end ? curr : NULL;
    best_len = 0;

    for (i = 0; i < len; i++) {
        curr = trie_find_child(curr, bytes[i]);
        if (curr == NULL) {
            break;
        }
        if (curr->is_end) {
            best = curr;
            best_len = i + 1;
        }
    }

    if (best != NULL) {
        if (match_len != NULL) {
            *match_len = best_len;
        }
        return TRIE_USERSPACE(best);
    }

    return NULL;
}

/**
 * @brief Count how many stored keys begin with the given NUL-terminated @p prefix.
 *
 * @param t      Source trie.
 * @param prefix NUL-terminated prefix string (pass "" to count all keys).
 * @return Number of stored keys sharing @p prefix.
 */
size_t trie_count_prefix(const trie *t, const char *prefix)
{
    if (prefix == NULL) {
        return 0;
    }
    return trie_count_prefix_mem(t, prefix, strlen(prefix));
}

/**
 * @brief Count how many stored keys begin with the given binary @p prefix.
 *
 * @param t      Source trie.
 * @param prefix Pointer to prefix bytes.
 * @param len    Length of @p prefix in bytes.
 * @return Number of stored keys sharing @p prefix.
 */
size_t trie_count_prefix_mem(const trie *t, const void *prefix, size_t len)
{
    void *curr;
    size_t count;

    if (t == NULL || t->size == 0) {
        return 0;
    }
    if (len == 0) {
        return t->size;
    }

    count = 0;
    for (curr = trie_prefix_first_mem(t, prefix, len);
         curr != NULL;
         curr = trie_prefix_next_mem(t, prefix, len, curr)) {
        count++;
    }

    return count;
}

/**
 * @brief Remove and destroy all keys sharing a NUL-terminated @p prefix.
 *
 * @param t        Target trie.
 * @param prefix   NUL-terminated prefix string.
 * @param fn       Optional destructor callback invoked on each removed user-space pointer.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn.
 * @return Number of keys removed from the trie.
 */
size_t trie_delete_prefix(trie *t, const char *prefix, trie_free fn, void *user_ctx)
{
    if (prefix == NULL) {
        return 0;
    }
    return trie_delete_prefix_mem(t, prefix, strlen(prefix), fn, user_ctx);
}

/**
 * @brief Remove and destroy all keys sharing a binary @p prefix.
 *
 * @param t        Target trie.
 * @param prefix   Pointer to prefix bytes.
 * @param len      Length of @p prefix in bytes.
 * @param fn       Optional destructor callback invoked on each removed user-space pointer.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn.
 * @return Number of keys removed from the trie.
 */
size_t trie_delete_prefix_mem(trie *t, const void *prefix,
                              size_t len, trie_free fn, void *user_ctx)
{
    trie_node *anchor;
    trie_node *parent;
    size_t removed;

    if (t == NULL || t->root == NULL) {
        return 0;
    }

    if (len == 0) {
        removed = t->size;
        trie_clear(t, fn, user_ctx);
        return removed;
    }

    anchor = trie_walk_bytes(t, (const unsigned char *)prefix, len);
    if (anchor == NULL) {
        return 0;
    }

    parent = anchor->parent;
    if (parent != NULL) {
        trie_detach_child(anchor);
    } else {
        t->root = NULL;
    }

    removed = trie_destroy_subtree(anchor, fn, user_ctx);
    if (t->size >= removed) {
        t->size -= removed;
    } else {
        t->size = 0;
    }

    if (parent != NULL) {
        trie_prune_upward(t, parent);
    }

    return removed;
}

/**
 * @brief Compute the byte length of the key associated with a stored node.
 *
 * @param data User-space pointer of a node currently linked in a trie.
 * @return Key length in bytes (0 if @p data is NULL or at root).
 */
size_t trie_key_len(const void *data)
{
    const trie_node *node;
    size_t depth;

    node = TRIE_HEADER(data);
    if (node == NULL) {
        return 0;
    }

    depth = 0;
    while (node->parent != NULL) {
        depth++;
        node = node->parent;
    }

    return depth;
}

/**
 * @brief Reconstruct the NUL-terminated key string for a stored node into @p buf.
 *
 * @param data     User-space pointer of a node currently linked in a trie.
 * @param buf      Destination character buffer (may be NULL to query length).
 * @param buf_size Capacity of @p buf in bytes.
 * @return Full key length in bytes (excluding NUL terminator).
 */
size_t trie_get_key(const void *data, char *buf, size_t buf_size)
{
    size_t len;
    size_t copy_len;

    if (data == NULL) {
        if (buf != NULL && buf_size > 0) {
            buf[0] = '\0';
        }
        return 0;
    }

    len = trie_key_len(data);
    if (buf != NULL && buf_size > 0) {
        copy_len = (len < buf_size - 1) ? len : (buf_size - 1);
        trie_get_key_mem(data, buf, copy_len);
        buf[copy_len] = '\0';
    }

    return len;
}

/**
 * @brief Reconstruct the raw binary key bytes for a stored node into @p buf.
 *
 * @param data     User-space pointer of a node currently linked in a trie.
 * @param buf      Destination byte buffer (may be NULL to query length).
 * @param buf_size Capacity of @p buf in bytes.
 * @return Full key length in bytes.
 */
size_t trie_get_key_mem(const void *data, void *buf, size_t buf_size)
{
    const trie_node *node;
    unsigned char *out;
    size_t len;
    size_t pos;

    if (data == NULL) {
        return 0;
    }

    len = trie_key_len(data);
    if (buf == NULL || buf_size == 0 || len == 0) {
        return len;
    }

    out = (unsigned char *)buf;
    node = TRIE_HEADER(data);
    pos = len;

    while (node != NULL && node->parent != NULL) {
        pos--;
        if (pos < buf_size) {
            out[pos] = node->key_byte;
        }
        node = node->parent;
    }

    return len;
}

/**
 * @brief Return the lexicographically smallest (first) entry in the trie.
 *
 * @param t Source trie.
 * @return User-space pointer of the first entry, or NULL if empty.
 */
void *trie_getfirst(const trie *t)
{
    trie_node *first;

    if (t == NULL || t->root == NULL || t->size == 0) {
        return NULL;
    }

    first = trie_leftmost_terminal(t->root);
    return TRIE_USERSPACE(first);
}

/**
 * @brief Return the lexicographically largest (last) entry in the trie.
 *
 * @param t Source trie.
 * @return User-space pointer of the last entry, or NULL if empty.
 */
void *trie_getlast(const trie *t)
{
    trie_node *last;

    if (t == NULL || t->root == NULL || t->size == 0) {
        return NULL;
    }

    last = trie_rightmost_terminal(t->root);
    return TRIE_USERSPACE(last);
}

/**
 * @brief Advance to the next entry in ascending lexicographical order.
 *
 * @param prev User-space pointer of the current entry.
 * @return User-space pointer of the next entry, or NULL at the end of the trie.
 */
void *trie_getnext(const void *prev)
{
    const trie_node *n;

    n = TRIE_HEADER(prev);
    if (n == NULL) {
        return NULL;
    }

    if (n->first_child != NULL) {
        return TRIE_USERSPACE(trie_leftmost_terminal(n->first_child));
    }

    while (n != NULL) {
        if (n->next_sibling != NULL) {
            return TRIE_USERSPACE(trie_leftmost_terminal(n->next_sibling));
        }
        n = n->parent;
    }

    return NULL;
}

/**
 * @brief Step backward to the previous entry in descending lexicographical order.
 *
 * @param curr User-space pointer of the current entry.
 * @return User-space pointer of the previous entry, or NULL at the start of the trie.
 */
void *trie_getprev(const void *curr)
{
    const trie_node *n;

    n = TRIE_HEADER(curr);
    if (n == NULL) {
        return NULL;
    }

    while (n != NULL) {
        if (n->prev_sibling != NULL) {
            return TRIE_USERSPACE(trie_rightmost_terminal(n->prev_sibling));
        }
        n = n->parent;
        if (n != NULL && n->is_end) {
            return TRIE_USERSPACE(n);
        }
    }

    return NULL;
}

/**
 * @brief Return the first lexicographical entry matching @p prefix.
 *
 * @param t      Source trie.
 * @param prefix NUL-terminated prefix string.
 * @return User-space pointer of the first matching entry, or NULL if none match.
 */
void *trie_prefix_first(const trie *t, const char *prefix)
{
    if (prefix == NULL) {
        return NULL;
    }
    return trie_prefix_first_mem(t, prefix, strlen(prefix));
}

/**
 * @brief Return the first lexicographical entry matching a binary @p prefix.
 *
 * @param t      Source trie.
 * @param prefix Pointer to prefix bytes.
 * @param len    Length of @p prefix in bytes.
 * @return User-space pointer of the first matching entry, or NULL if none match.
 */
void *trie_prefix_first_mem(const trie *t, const void *prefix, size_t len)
{
    trie_node *anchor;

    if (t == NULL || t->size == 0) {
        return NULL;
    }

    anchor = trie_walk_bytes(t, (const unsigned char *)prefix, len);
    if (anchor == NULL) {
        return NULL;
    }

    return TRIE_USERSPACE(trie_leftmost_terminal(anchor));
}

/**
 * @brief Advance to the next entry within the subtree rooted at @p prefix.
 *
 * @param t      Source trie.
 * @param prefix NUL-terminated prefix string bounding the iteration.
 * @param prev   User-space pointer of the current matching entry.
 * @return Next matching user-space pointer, or NULL when the prefix range ends.
 */
void *trie_prefix_next(const trie *t, const char *prefix, const void *prev)
{
    if (prefix == NULL) {
        return NULL;
    }
    return trie_prefix_next_mem(t, prefix, strlen(prefix), prev);
}

/**
 * @brief Advance to the next entry within the subtree rooted at a binary @p prefix.
 *
 * @param t      Source trie.
 * @param prefix Pointer to prefix bytes bounding the iteration.
 * @param len    Length of @p prefix in bytes.
 * @param prev   User-space pointer of the current matching entry.
 * @return Next matching user-space pointer, or NULL when the prefix range ends.
 */
void *trie_prefix_next_mem(const trie *t, const void *prefix,
                           size_t len, const void *prev)
{
    const trie_node *anchor;
    const trie_node *n;
    const trie_node *check;

    if (t == NULL || prev == NULL || t->size == 0) {
        return NULL;
    }

    anchor = trie_walk_bytes(t, (const unsigned char *)prefix, len);
    if (anchor == NULL) {
        return NULL;
    }

    n = TRIE_HEADER(prev);

    /* verify that `prev` actually resides inside `anchor`'s subtree */
    check = n;
    while (check != NULL && check != anchor) {
        check = check->parent;
    }
    if (check != anchor) {
        return NULL;
    }

    if (n->first_child != NULL) {
        return TRIE_USERSPACE(trie_leftmost_terminal(n->first_child));
    }

    while (n != NULL && n != anchor) {
        if (n->next_sibling != NULL) {
            return TRIE_USERSPACE(trie_leftmost_terminal(n->next_sibling));
        }
        n = n->parent;
    }

    return NULL;
}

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
int trie_traverse(const trie *t, int order, trie_visit_fn visit, void *user_ctx)
{
    void *curr;
    int rc;

    if (t == NULL || visit == NULL || t->size == 0) {
        return 0;
    }

    if (order == TRIE_TRAVERSE_DESC) {
        for (curr = trie_getlast(t); curr != NULL; curr = trie_getprev(curr)) {
            rc = visit(curr, user_ctx);
            if (rc != 0) {
                return rc;
            }
        }
        return 0;
    }

    if (order == TRIE_TRAVERSE_ASC) {
        for (curr = trie_getfirst(t); curr != NULL; curr = trie_getnext(curr)) {
            rc = visit(curr, user_ctx);
            if (rc != 0) {
                return rc;
            }
        }
        return 0;
    }

    return -1;
}

/**
 * @brief Iterate over all entries matching a NUL-terminated @p prefix in ascending order.
 *
 * @param t        Source trie.
 * @param prefix   NUL-terminated prefix string.
 * @param visit    Callback invoked for each matching entry.
 * @param user_ctx Opaque pointer forwarded to @p visit.
 * @return 0 if all matching entries were visited, or the non-zero return value from @p visit.
 */
int trie_prefix_foreach(const trie *t, const char *prefix,
                        trie_visit_fn visit, void *user_ctx)
{
    if (prefix == NULL) {
        return 0;
    }
    return trie_prefix_foreach_mem(t, prefix, strlen(prefix), visit, user_ctx);
}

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
int trie_prefix_foreach_mem(const trie *t, const void *prefix, size_t len,
                            trie_visit_fn visit, void *user_ctx)
{
    void *curr;
    int rc;

    if (t == NULL || visit == NULL || t->size == 0) {
        return 0;
    }

    for (curr = trie_prefix_first_mem(t, prefix, len);
         curr != NULL;
         curr = trie_prefix_next_mem(t, prefix, len, curr)) {
        rc = visit(curr, user_ctx);
        if (rc != 0) {
            return rc;
        }
    }

    return 0;
}

/**
 * @brief Return the total number of keys currently stored in the trie.
 *
 * @param t Source trie.
 * @return Active key count (0 if @p t is NULL).
 */
size_t trie_size(const trie *t)
{
    return (t != NULL) ? t->size : 0;
}

/**
 * @brief Check whether the trie contains zero keys.
 *
 * @param t Source trie.
 * @return 1 if empty or NULL, 0 otherwise.
 */
int trie_is_empty(const trie *t)
{
    return (trie_size(t) == 0) ? 1 : 0;
}

/**
 * @brief Compute the maximum key length (edge depth) currently stored in the trie.
 *
 * @param t Source trie.
 * @return Maximum depth in bytes (0 if @p t is NULL or empty).
 */
size_t trie_max_depth(const trie *t)
{
    void *curr;
    size_t max_d;
    size_t d;

    if (t == NULL || t->size == 0) {
        return 0;
    }

    max_d = 0;
    for (curr = trie_getfirst(t); curr != NULL; curr = trie_getnext(curr)) {
        d = trie_key_len(curr);
        if (d > max_d) {
            max_d = d;
        }
    }

    return max_d;
}

/**
 * @brief Render the trie hierarchy to @p fp using ASCII directory-tree connectors.
 *
 * @param t        Source trie.
 * @param fp       Destination output stream (defaults to @c stdout if NULL).
 * @param print_fn Optional callback to print user-space payload details.
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn.
 */
void trie_dump(const trie *t, FILE *fp, trie_print_fn print_fn, void *user_ctx)
{
    if (fp == NULL) {
        fp = stdout;
    }

    if (t == NULL || t->root == NULL) {
        fprintf(fp, "(empty trie)\n");
        return;
    }

    trie_dump_node(t->root, fp, "", 1, 1, 0, print_fn, user_ctx);
}