/**
 * @file mmap.h
 * @brief Generic AVL-backed multimap (dictionary) with intrusive layout.
 *
 * Stores unique sorted keys in an intrusive AVL self-balancing binary search
 * tree, where each key node owns an intrusive doubly-linked list of associated
 * value nodes. Supports zero global state, custom intrusive allocators, O(log K)
 * key/range lookups, O(1) adjacent value insertion/detachment, and sorted key
 * plus child-list iteration. Strictly compliant with ANSI C (C89/C90).
 */
#ifndef MMAP_H
#define MMAP_H

#include "libdglib.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  define EXPORT
#endif

struct mmap_val_node;

/**
 * @brief Intrusive AVL key node header stored immediately before user key bytes.
 *
 * Custom intrusive allocators must allocate `sizeof(mmap_key_node) + key_size`
 * bytes, zero-initialize the header bytes, and pass `MMAP_KEY_USERSPACE(hdr)`
 * to multimap routines.
 */
typedef struct mmap_key_node {
    struct mmap_key_node *left;   /**< Pointer to left child key subtree, or NULL */
    struct mmap_key_node *right;  /**< Pointer to right child key subtree, or NULL */
    struct mmap_key_node *parent; /**< Pointer to parent key node, or NULL if root */
    struct mmap_val_node *head;   /**< First value node in this key's doubly-linked list */
    struct mmap_val_node *tail;   /**< Last value node in this key's doubly-linked list */
    size_t val_count;             /**< Number of values currently attached to this key */
    int height;                   /**< AVL subtree height (1 for leaf keys, 0 when detached) */
} mmap_key_node;

/**
 * @brief Intrusive doubly-linked value node header stored immediately before user value bytes.
 *
 * Custom intrusive allocators must allocate `sizeof(mmap_val_node) + val_size`
 * bytes, zero-initialize the header bytes, and pass `MMAP_VAL_USERSPACE(hdr)`
 * to multimap routines.
 */
typedef struct mmap_val_node {
    struct mmap_key_node *owner; /**< Owning key node in the AVL tree, or NULL if detached */
    struct mmap_val_node *prev;  /**< Previous sibling value under the same key, or NULL */
    struct mmap_val_node *next;  /**< Next sibling value under the same key, or NULL */
} mmap_val_node;

/**
 * @brief Three-way key comparator callback signature.
 *
 * @param a        Pointer to the lookup key or candidate user key.
 * @param b        Pointer to an existing user key stored in the multimap.
 * @param user_ctx Opaque caller context pointer (@c mm->user_ctx).
 * @return Negative if @p a < @p b, 0 if @p a == @p b, positive if @p a > @p b.
 */
typedef int (*mmap_cmp)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Alias for @ref mmap_cmp key comparator callback signature.
 */
typedef int (*mmap_cmp_fn)(const void *a, const void *b, void *user_ctx);

/**
 * @brief Destructor callback invoked when releasing user keys or values.
 *
 * @param ptr      User-space key or value pointer to release.
 * @param user_ctx Opaque caller context pointer (@c mm->user_ctx).
 */
typedef void (*mmap_free_fn)(void *ptr, void *user_ctx);

/**
 * @brief Formatting callback used by mmap_dump() to render a key or value.
 *
 * @param fp       Destination output stream.
 * @param ptr      User-space key or value pointer to format.
 * @param user_ctx Opaque caller context pointer passed to mmap_dump().
 */
typedef void (*mmap_print_fn)(FILE *fp, const void *ptr, void *user_ctx);

/**
 * @brief AVL-backed multimap container descriptor.
 */
typedef struct multimap {
    mmap_key_node *root;  /**< Root key node of the AVL tree, or NULL when empty */
    size_t key_count;     /**< Total number of distinct keys in the multimap */
    size_t val_count;     /**< Total number of values across all keys */
    mmap_cmp cmp;         /**< Three-way key comparator function */
    mmap_free_fn freekey; /**< Optional custom key destructor (NULL = mmap_freekey) */
    mmap_free_fn freeval; /**< Optional custom value destructor (NULL = mmap_freeval) */
    void *user_ctx;       /**< Opaque caller context pointer forwarded to callbacks */
} multimap;

/**
 * @brief Convert an @c mmap_key_node header pointer to its user-space key pointer.
 *
 * @param n Pointer to an @c mmap_key_node header (NULL-safe).
 * @return User-space key pointer immediately following @p n, or NULL.
 */
#define MMAP_KEY_USERSPACE(n) ((n) != NULL ? (void *)((mmap_key_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space key pointer back to its preceding @c mmap_key_node header.
 *
 * @param p User-space key pointer (NULL-safe).
 * @return Pointer to the @c mmap_key_node header immediately preceding @p p, or NULL.
 */
#define MMAP_KEY_HEADER(p)    ((p) != NULL ? ((mmap_key_node *)(p) - 1) : NULL)

/**
 * @brief Convert an @c mmap_val_node header pointer to its user-space value pointer.
 *
 * @param n Pointer to an @c mmap_val_node header (NULL-safe).
 * @return User-space value pointer immediately following @p n, or NULL.
 */
#define MMAP_VAL_USERSPACE(n) ((n) != NULL ? (void *)((mmap_val_node *)(n) + 1) : NULL)

/**
 * @brief Convert a user-space value pointer back to its preceding @c mmap_val_node header.
 *
 * @param p User-space value pointer (NULL-safe).
 * @return Pointer to the @c mmap_val_node header immediately preceding @p p, or NULL.
 */
#define MMAP_VAL_HEADER(p)    ((p) != NULL ? ((mmap_val_node *)(p) - 1) : NULL)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize an empty multimap container.
 *
 * Pass NULL for @p freekey and/or @p freeval to use the default heap
 * destructors mmap_freekey() and mmap_freeval(), or pass custom destructors
 * matching your intrusive allocator.
 *
 * @param cmp     Three-way key comparator callback (must be non-NULL).
 * @param freekey Optional custom key destructor callback, or NULL.
 * @param freeval Optional custom value destructor callback, or NULL.
 * @return Pointer to the initialized @c multimap, or NULL if @p cmp is NULL or OOM.
 */
multimap EXPORT *mmap_init(mmap_cmp_fn cmp, mmap_free_fn freekey, mmap_free_fn freeval);

/**
 * @brief Remove and release all keys and values from @p mm, leaving it empty for reuse.
 *
 * Traverses the AVL tree iteratively in O(1) auxiliary space, releasing each
 * key's doubly-linked value list via @c mm->freeval (or mmap_freeval()) and each
 * key node via @c mm->freekey (or mmap_freekey()).
 *
 * @param mm       Target multimap container (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c freekey/@c freeval; if @c NULL, falls back to @c mm->user_ctx.
 */
void EXPORT mmap_clear(multimap *mm, void *user_ctx);

/**
 * @brief Destroy all keys and values in @p mm and free the container descriptor itself.
 *
 * @param mm       Target multimap container (NULL-safe).
 * @param user_ctx Optional per-call context forwarded to @c freekey/@c freeval; if @c NULL, falls back to @c mm->user_ctx.
 */
void EXPORT mmap_kill(multimap *mm, void *user_ctx);

/**
 * @brief Allocate a zero-initialized @c mmap_key_node header followed by @p size key bytes.
 *
 * @param size User key payload size in bytes.
 * @return User-space key pointer (`MMAP_KEY_USERSPACE(hdr)`), or NULL on overflow or OOM.
 * @sa mmap_freekey()
 */
void EXPORT *mmap_newkey(size_t size);

/**
 * @brief Free a key node previously allocated with mmap_newkey().
 *
 * @param key User-space key pointer returned by mmap_newkey() (NULL-safe).
 */
void EXPORT mmap_freekey(void *key);

/**
 * @brief Two-argument key destructor adapter forwarding to mmap_freekey().
 *
 * Compatible with ::mmap_free_fn callbacks passed to mmap_init().
 *
 * @param key      User-space key pointer returned by mmap_newkey() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT mmap_freekey_cb(void *key, void *user_ctx);

/**
 * @brief Allocate a zero-initialized @c mmap_val_node header followed by @p size value bytes.
 *
 * @param size User value payload size in bytes.
 * @return User-space value pointer (`MMAP_VAL_USERSPACE(hdr)`), or NULL on overflow or OOM.
 * @sa mmap_freeval()
 */
void EXPORT *mmap_newval(size_t size);

/**
 * @brief Free a value node previously allocated with mmap_newval().
 *
 * @param val User-space value pointer returned by mmap_newval() (NULL-safe).
 */
void EXPORT mmap_freeval(void *val);

/**
 * @brief Two-argument value destructor adapter forwarding to mmap_freeval().
 *
 * Compatible with ::mmap_free_fn callbacks passed to mmap_init().
 *
 * @param val      User-space value pointer returned by mmap_newval() (NULL-safe).
 * @param user_ctx Unused caller context pointer.
 */
void EXPORT mmap_freeval_cb(void *val, void *user_ctx);

/**
 * @brief Adopt intrusive @p key and @p val pointers and append @p val to @p key's value list.
 *
 * If an equivalent key already exists in the AVL tree, the redundant @p key is
 * automatically released via @c mm->freekey (or mmap_freekey()) and @p val is
 * appended to the tail of the existing key's doubly-linked value list.
 *
 * @param mm  Target multimap container.
 * @param key Detached user-space key pointer.
 * @param val Detached user-space value pointer.
 * @return @p val on success, or NULL if arguments are invalid or already attached.
 */
void EXPORT *mmap_insert(multimap *mm, void *key, void *val);

/**
 * @brief Adopt intrusive @p key and @p val pointers and prepend @p val to @p key's value list.
 *
 * Behaves like mmap_insert(), except @p val is inserted at the head of the
 * key's doubly-linked value list instead of the tail.
 *
 * @param mm  Target multimap container.
 * @param key Detached user-space key pointer.
 * @param val Detached user-space value pointer.
 * @return @p val on success, or NULL if arguments are invalid or already attached.
 */
void EXPORT *mmap_prepend(multimap *mm, void *key, void *val);

/**
 * @brief Copy @p key and @p val bytes into newly allocated heap-backed nodes and insert them.
 *
 * Convenience helper for standard heap-backed multimaps (`freekey`/`freeval`
 * either NULL or set to mmap_freekey()/mmap_freeval()).
 *
 * @param mm       Target multimap container.
 * @param key      Pointer to source key bytes.
 * @param key_size Byte length of @p key.
 * @param val      Pointer to source value bytes (may be NULL if @p val_size is 0).
 * @param val_size Byte length of @p val.
 * @return User-space pointer to the copied value node, or NULL on error or OOM.
 */
void EXPORT *mmap_insert_copy(multimap *mm, const void *key, size_t key_size,
                              const void *val, size_t val_size);

/**
 * @brief Insert a detached value node @p new_val immediately before @p sibling_val.
 *
 * @param mm          Target multimap container owning @p sibling_val.
 * @param sibling_val Existing attached value pointer acting as anchor.
 * @param new_val     Detached user-space value pointer to insert.
 * @return @p new_val on success, or NULL if invalid or @p sibling_val is not in @p mm.
 */
void EXPORT *mmap_insert_before_val(multimap *mm, void *sibling_val, void *new_val);

/**
 * @brief Insert a detached value node @p new_val immediately after @p sibling_val.
 *
 * @param mm          Target multimap container owning @p sibling_val.
 * @param sibling_val Existing attached value pointer acting as anchor.
 * @param new_val     Detached user-space value pointer to insert.
 * @return @p new_val on success, or NULL if invalid or @p sibling_val is not in @p mm.
 */
void EXPORT *mmap_insert_after_val(multimap *mm, void *sibling_val, void *new_val);

/**
 * @brief Look up the canonical stored key pointer matching @p key in O(log K) time.
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return Stored user-space key pointer if found, or NULL if absent.
 */
void EXPORT *mmap_find(const multimap *mm, const void *key);

/**
 * @brief Return the first (head) value associated with @p key in O(log K) time.
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return User-space pointer to the first value for @p key, or NULL if absent.
 */
void EXPORT *mmap_find_first(const multimap *mm, const void *key);

/**
 * @brief Return the last (tail) value associated with @p key in O(log K) time.
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return User-space pointer to the last value for @p key, or NULL if absent.
 */
void EXPORT *mmap_find_last(const multimap *mm, const void *key);

/**
 * @brief Return the first stored key that is greater than or equal to @p key (`>= key`).
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return User-space pointer to the lower-bound key, or NULL if all keys are smaller.
 */
void EXPORT *mmap_lower_bound(const multimap *mm, const void *key);

/**
 * @brief Return the first stored key that is strictly greater than @p key (`> key`).
 *
 * @param mm  Target multimap container.
 * @param key Search key passed as the first argument to @c mm->cmp.
 * @return User-space pointer to the upper-bound key, or NULL if no key is greater.
 */
void EXPORT *mmap_upper_bound(const multimap *mm, const void *key);

/**
 * @brief Unlink a specific attached value node @p val without freeing its memory.
 *
 * If @p val was the last remaining value under its key, the key node is
 * automatically removed from the AVL tree and released via @c mm->freekey
 * (or mmap_freekey()), and @p *key_removed (if non-NULL) is set to 1.
 *
 * @param mm          Target multimap container.
 * @param val         Attached user-space value pointer to detach.
 * @param key_removed Optional output flag set to 1 if the owning key was also removed,
 *                    or 0 otherwise.
 * @return Detached @p val pointer on success, or NULL if @p val does not belong to @p mm.
 */
void EXPORT *mmap_detach_val(multimap *mm, void *val, int *key_removed);

/**
 * @brief Unlink a specific attached value node @p val and release its memory.
 *
 * Automatically removes and releases the owning key node if @p val was its
 * last value.
 *
 * @param mm  Target multimap container.
 * @param val Attached user-space value pointer to erase.
 * @return 0 on success, or -1 if @p val is invalid or does not belong to @p mm.
 */
int EXPORT mmap_erase_val(multimap *mm, void *val);

/**
 * @brief Remove @p key and release all of its associated values and the key node itself.
 *
 * @param mm  Target multimap container.
 * @param key Search key identifying the bucket to remove.
 * @return 0 on success, or -1 if @p key was not found.
 */
int EXPORT mmap_erase_key(multimap *mm, const void *key);

/**
 * @brief Return the smallest (leftmost) key in the multimap.
 *
 * Begins a naturally sorted ascending key iteration when paired with mmap_getnext().
 *
 * @param mm Target multimap container.
 * @return User-space pointer to the minimum key, or NULL if empty.
 * @sa mmap_getnext()
 */
void EXPORT *mmap_getfirst(const multimap *mm);

/**
 * @brief Return the largest (rightmost) key in the multimap.
 *
 * Begins a naturally sorted descending key iteration when paired with mmap_getprev().
 *
 * @param mm Target multimap container.
 * @return User-space pointer to the maximum key, or NULL if empty.
 * @sa mmap_getprev()
 */
void EXPORT *mmap_getlast(const multimap *mm);

/**
 * @brief Return the next key after @p key in ascending sorted order.
 *
 * @param key Current user-space key pointer.
 * @return Next user-space key pointer, or NULL at the end of the tree.
 */
void EXPORT *mmap_getnext(const void *key);

/**
 * @brief Return the previous key before @p key in descending sorted order.
 *
 * @param key Current user-space key pointer.
 * @return Previous user-space key pointer, or NULL at the start of the tree.
 */
void EXPORT *mmap_getprev(const void *key);

/**
 * @brief Return the first (head) value in @p key's doubly-linked value list.
 *
 * @param key Attached user-space key pointer.
 * @return First user-space value pointer, or NULL if @p key is NULL or empty.
 * @sa mmap_getnextchild()
 */
void EXPORT *mmap_getfirstchild(const void *key);

/**
 * @brief Return the last (tail) value in @p key's doubly-linked value list.
 *
 * @param key Attached user-space key pointer.
 * @return Last user-space value pointer, or NULL if @p key is NULL or empty.
 * @sa mmap_getprevchild()
 */
void EXPORT *mmap_getlastchild(const void *key);

/**
 * @brief Advance to the next sibling value under the same key.
 *
 * @param val Current user-space value pointer.
 * @return Next user-space value pointer, or NULL at the end of the list.
 */
void EXPORT *mmap_getnextchild(const void *val);

/**
 * @brief Move backward to the previous sibling value under the same key.
 *
 * @param val Current user-space value pointer.
 * @return Previous user-space value pointer, or NULL at the start of the list.
 */
void EXPORT *mmap_getprevchild(const void *val);

/**
 * @brief Return the owning user-space key pointer for an attached value @p val.
 *
 * @param val Attached user-space value pointer.
 * @return Owning user-space key pointer, or NULL if @p val is NULL or detached.
 */
void EXPORT *mmap_parent_key(const void *val);

/**
 * @brief Return the number of distinct keys currently stored in @p mm.
 *
 * @param mm Target multimap container.
 * @return Distinct key count (0 if @p mm is NULL).
 */
size_t EXPORT mmap_key_count(const multimap *mm);

/**
 * @brief Return the total number of values stored across all keys in @p mm.
 *
 * @param mm Target multimap container.
 * @return Total value count (0 if @p mm is NULL).
 */
size_t EXPORT mmap_count(const multimap *mm);

/**
 * @brief Return the number of values attached to a specific key node @p key.
 *
 * @param key Attached user-space key pointer.
 * @return Value count for @p key (0 if @p key is NULL).
 */
size_t EXPORT mmap_child_count(const void *key);

/**
 * @brief Test whether the multimap contains zero keys.
 *
 * @param mm Target multimap container.
 * @return 1 if @p mm is NULL or empty, 0 otherwise.
 */
int EXPORT mmap_is_empty(const multimap *mm);

/**
 * @brief Return the current height of the underlying AVL key tree.
 *
 * @param mm Target multimap container.
 * @return Tree height (0 if @p mm is NULL or empty).
 */
int EXPORT mmap_height(const multimap *mm);

/**
 * @brief Render an ASCII directory-style diagram of the multimap and its value lists to @p fp.
 *
 * @param mm        Target multimap container.
 * @param fp        Destination @c FILE* output stream.
 * @param print_key Optional key formatting callback, or NULL to print addresses.
 * @param print_val Optional value formatting callback, or NULL to print addresses.
 * @param user_ctx  Opaque caller context pointer forwarded to @p print_key and @p print_val (may be NULL).
 */
void EXPORT mmap_dump(const multimap *mm, FILE *fp,
                      mmap_print_fn print_key, mmap_print_fn print_val,
                      void *user_ctx);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_mmap.c
 * Beginner sample demonstrating the AVL-backed intrusive @c multimap
 */
#endif /* MMAP_H */
