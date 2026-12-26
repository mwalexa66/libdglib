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
 * generic hierarchical DOM tree implementation (with embedded memory pool)
 ******************************************************************************/

#include "libdglib.h"
#include "dom.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

/****************************************************************************
 * embedded fixed-block slab memory pool (self-contained, static linkage)
 ****************************************************************************/
#define DOM_POOL_SLAB_BLOCKS 64
#define DOM_POOL_MIN_SHIFT   6   /* smallest node slab block = 64 bytes */
#define DOM_POOL_NUM_CLASSES 26  /* size classes: 64 B .. 2 GiB */
#define DOM_POOL_INVALID_IDX 0xFFU
#define DOM_MAX_DUMP_DEPTH   256

typedef union dom_align_u {
    void *ptr_val;
    long long_val;
    double double_val;
    void (*fn_val)(void);
} dom_align_u;

#define DOM_ALIGN_SIZE          (sizeof(dom_align_u))
#define DOM_ALIGN_UP(n)         (((n) + (DOM_ALIGN_SIZE - 1)) & ~(DOM_ALIGN_SIZE - 1))
#define DOM_CHUNK_HEADER_SIZE   (DOM_ALIGN_UP(sizeof(dom_mpool_chunk)))

typedef struct dom_mpool_slot {
    struct dom_mpool_slot *next;
} dom_mpool_slot;

typedef struct dom_mpool_chunk {
    struct dom_mpool_chunk *next;
    size_t capacity;
    size_t used;
} dom_mpool_chunk;

typedef struct dom_mpool {
    dom_mpool_chunk *chunks;
    dom_mpool_chunk *tail_chunk;
    dom_mpool_chunk *alloc_chunk;
    dom_mpool_slot *free_list;
    size_t stride;
    size_t blocks_per_chunk;
    int initialized;
} dom_mpool;

#define DOM_CHUNK_DATA(c) ((unsigned char *)(c) + DOM_CHUNK_HEADER_SIZE)

static dom_mpool g_tree_pool;
static dom_mpool g_node_pools[DOM_POOL_NUM_CLASSES];

static dom_mpool_chunk *dom_mpool_new_chunk(size_t stride, size_t blocks)
{
    dom_mpool_chunk *chunk;

    if (stride == 0 || blocks == 0) {
        return NULL;
    }

    if (blocks > ((size_t)-1 - DOM_CHUNK_HEADER_SIZE) / stride) {
        return NULL;
    }

    chunk = (dom_mpool_chunk *)g_dg_alloc.malloc_fn(DOM_CHUNK_HEADER_SIZE + (blocks * stride));
    if (chunk != NULL) {
        chunk->next = NULL;
        chunk->capacity = blocks;
        chunk->used = 0;
    }

    return chunk;
}

static int dom_mpool_ensure(dom_mpool *p, size_t block_size, size_t blocks)
{
    size_t stride;
    dom_mpool_chunk *first;

    if (p->initialized) {
        return 0;
    }

    if (block_size > ((size_t)-1) - (DOM_ALIGN_SIZE - 1)) {
        return -1;
    }

    stride = DOM_ALIGN_UP(block_size);
    if (stride < sizeof(dom_mpool_slot)) {
        stride = DOM_ALIGN_UP(sizeof(dom_mpool_slot));
    }

    first = dom_mpool_new_chunk(stride, blocks);
    if (first == NULL) {
        return -1;
    }

    p->chunks = first;
    p->tail_chunk = first;
    p->alloc_chunk = first;
    p->free_list = NULL;
    p->stride = stride;
    p->blocks_per_chunk = blocks;
    p->initialized = 1;

    return 0;
}

static int dom_mpool_owns(const dom_mpool *p, const void *ptr)
{
    const dom_mpool_chunk *curr;
    const unsigned char *uptr;
    const unsigned char *base;
    const unsigned char *used_end;

    if (p == NULL || !p->initialized || ptr == NULL || p->stride == 0) {
        return 0;
    }

    uptr = (const unsigned char *)ptr;
    for (curr = p->chunks; curr != NULL; curr = curr->next) {
        base = (const unsigned char *)curr + DOM_CHUNK_HEADER_SIZE;
        used_end = base + (curr->used * p->stride);
        if (uptr >= base && uptr < used_end) {
            return (((size_t)(uptr - base) % p->stride) == 0) ? 1 : 0;
        }
    }

    return 0;
}

static void *dom_mpool_alloc(dom_mpool *p)
{
    dom_mpool_slot *slot;
    dom_mpool_chunk *chunk;
    void *ptr;

    if (p == NULL || !p->initialized || p->stride == 0) {
        return NULL;
    }

    if (p->free_list != NULL) {
        slot = p->free_list;
        p->free_list = slot->next;
        memset(slot, 0, p->stride);
        return (void *)slot;
    }

    chunk = p->alloc_chunk;
    while (chunk != NULL && chunk->used >= chunk->capacity) {
        chunk = chunk->next;
    }

    if (chunk == NULL) {
        chunk = dom_mpool_new_chunk(p->stride, p->blocks_per_chunk);
        if (chunk == NULL) {
            return NULL;
        }
        if (p->tail_chunk != NULL) {
            p->tail_chunk->next = chunk;
        } else {
            p->chunks = chunk;
        }
        p->tail_chunk = chunk;
    }

    p->alloc_chunk = chunk;
    ptr = DOM_CHUNK_DATA(chunk) + (chunk->used * p->stride);
    chunk->used++;
    memset(ptr, 0, p->stride);

    return ptr;
}

static void dom_mpool_free(dom_mpool *p, void *ptr)
{
    dom_mpool_slot *slot;

    if (ptr == NULL || p == NULL || !p->initialized) {
        return;
    }

    if (!dom_mpool_owns(p, ptr)) {
        return;
    }

    slot = (dom_mpool_slot *)ptr;
    if (p->free_list == slot) {
        return;
    }

    slot->next = p->free_list;
    p->free_list = slot;
}

static void dom_mpool_destroy(dom_mpool *p)
{
    dom_mpool_chunk *curr;
    dom_mpool_chunk *next;

    curr = p->chunks;
    while (curr != NULL) {
        next = curr->next;
        g_dg_alloc.free_fn(curr);
        curr = next;
    }

    p->chunks = NULL;
    p->tail_chunk = NULL;
    p->alloc_chunk = NULL;
    p->free_list = NULL;
    p->stride = 0;
    p->blocks_per_chunk = 0;
    p->initialized = 0;
}

static int dom_select_pool_class(size_t total_bytes, unsigned char *out_idx)
{
    unsigned char idx;
    size_t shift;
    size_t block_size;
    size_t max_bits;

    max_bits = sizeof(size_t) * CHAR_BIT;
    for (idx = 0; idx < DOM_POOL_NUM_CLASSES; idx++) {
        shift = (size_t)idx + DOM_POOL_MIN_SHIFT;
        if (shift >= max_bits) {
            break;
        }
        block_size = (size_t)1 << shift;
        if (block_size >= total_bytes) {
            *out_idx = idx;
            return 0;
        }
    }

    return -1;
}

/****************************************************************************
 * internal tree helpers
 ****************************************************************************/
static int dom_node_is_attached(const dom_tree *t, const dom_node *n)
{
    if (n == NULL) {
        return 0;
    }
    if (n->parent != NULL || n->prev_sibling != NULL || n->next_sibling != NULL) {
        return 1;
    }
    if (t != NULL && t->root == n) {
        return 1;
    }
    return 0;
}

static int dom_node_in_tree(const dom_tree *t, const dom_node *n)
{
    const dom_node *curr;

    if (t == NULL || n == NULL || t->root == NULL) {
        return 0;
    }

    curr = n;
    while (curr->parent != NULL) {
        curr = curr->parent;
    }

    return (curr == t->root) ? 1 : 0;
}

static size_t dom_count_subtree(const dom_node *root_n)
{
    const dom_node *curr;
    size_t count;

    if (root_n == NULL) {
        return 0;
    }

    count = 0;
    curr = root_n;

    for (;;) {
        count++;
        if (curr->first_child != NULL) {
            curr = curr->first_child;
        } else {
            while (curr != root_n && curr->next_sibling == NULL) {
                curr = curr->parent;
            }
            if (curr == root_n) {
                break;
            }
            curr = curr->next_sibling;
        }
    }

    return count;
}

static void dom_free_subtree(dom_node *root_n, dom_free freenode, void *user_ctx)
{
    dom_node *curr;
    dom_node *next;

    if (root_n == NULL) {
        return;
    }

    curr = root_n;
    while (curr->first_child != NULL) {
        curr = curr->first_child;
    }

    while (curr != NULL) {
        if (curr == root_n) {
            next = NULL;
        } else if (curr->next_sibling != NULL) {
            next = curr->next_sibling;
            while (next->first_child != NULL) {
                next = next->first_child;
            }
        } else {
            next = curr->parent;
        }

        if (freenode != NULL) {
            freenode(DOM_USERSPACE(curr), user_ctx);
        } else {
            dom_freenode(DOM_USERSPACE(curr));
        }

        curr = next;
    }
}

/****************************************************************************
 * tree creation, clearance, destruction, and embedded pool cleanup
 ****************************************************************************/

/**
 * @brief Allocate and initialize an empty DOM tree descriptor from the embedded pool.
 *
 * @return Pointer to a newly initialized @c dom_tree, or NULL on allocation failure.
 */
dom_tree *dom_init(void)
{
    dom_tree *t;

    if (dom_mpool_ensure(&g_tree_pool, sizeof(dom_tree), DOM_POOL_SLAB_BLOCKS) != 0) {
        return NULL;
    }

    t = (dom_tree *)dom_mpool_alloc(&g_tree_pool);
    if (t != NULL) {
        t->root = NULL;
        t->size = 0;
    }

    return t;
}

/**
 * @brief Destroy all nodes in @p t and reset the tree to empty without freeing @p t.
 *
 * @param t        Target DOM tree (NULL-safe).
 * @param freenode Optional node destructor callback (defaults to dom_freenode() if NULL).
 */
void dom_clear(dom_tree *t, dom_free freenode, void *user_ctx)
{
    if (t == NULL) {
        return;
    }

    if (t->root != NULL) {
        dom_free_subtree(t->root, freenode, user_ctx);
        t->root = NULL;
    }
    t->size = 0;
}

/**
 * @brief Destroy all nodes in @p t and return the @c dom_tree container to its pool.
 *
 * @param t        Target DOM tree (NULL-safe).
 * @param freenode Optional node destructor callback (defaults to dom_freenode() if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to dom_clear().
 */
void dom_kill(dom_tree *t, dom_free freenode, void *user_ctx)
{
    if (t != NULL) {
        dom_clear(t, freenode, user_ctx);
        dom_mpool_free(&g_tree_pool, t);
    }
}

/**
 * @brief Release all backing slab memory held by the embedded tree and node pools.
 */
void dom_pool_shutdown(void)
{
    size_t i;

    for (i = 0; i < DOM_POOL_NUM_CLASSES; i++) {
        dom_mpool_destroy(&g_node_pools[i]);
    }
    dom_mpool_destroy(&g_tree_pool);
}

/****************************************************************************
 * node allocation and deallocation (served exclusively by embedded mpool)
 ****************************************************************************/

/**
 * @brief Allocate a zero-initialized DOM node header plus @p size user payload bytes.
 *
 * @param size Payload size in bytes following the @c dom_node header.
 * @return User-space payload pointer (`DOM_USERSPACE`), or NULL on overflow or OOM.
 */
void *dom_newnode(size_t size)
{
    size_t total;
    size_t block_size;
    size_t blocks;
    unsigned char idx;
    dom_node *node;

    if (size > ((size_t)-1) - sizeof(dom_node)) {
        return NULL;
    }

    total = sizeof(dom_node) + size;
    if (dom_select_pool_class(total, &idx) != 0) {
        return NULL;
    }

    block_size = (size_t)1 << ((size_t)idx + DOM_POOL_MIN_SHIFT);
    blocks = (block_size <= 1024) ? DOM_POOL_SLAB_BLOCKS : 16;

    if (dom_mpool_ensure(&g_node_pools[idx], block_size, blocks) != 0) {
        return NULL;
    }

    node = (dom_node *)dom_mpool_alloc(&g_node_pools[idx]);
    if (node != NULL) {
        node->pool_idx = idx;
    }

    return DOM_USERSPACE(node);
}

/**
 * @brief Return a node allocated via dom_newnode() back to the embedded slab pool.
 *
 * @param ptr User-space node payload pointer (NULL-safe and idempotent).
 */
void dom_freenode(void *ptr)
{
    dom_node *node;
    unsigned char idx;

    node = DOM_HEADER(ptr);
    if (node != NULL && node->pool_idx < DOM_POOL_NUM_CLASSES) {
        idx = node->pool_idx;
        node->pool_idx = (unsigned char)DOM_POOL_INVALID_IDX;
        dom_mpool_free(&g_node_pools[idx], node);
    }
}

void dom_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    dom_freenode(ptr);
}

/****************************************************************************
 * hierarchy insertion (root, children, siblings, parent wrapping)
 ****************************************************************************/

/**
 * @brief Set an unattached node (or detached subtree) as the root of an empty tree.
 *
 * @param t    Target DOM tree (must be empty).
 * @param data User-space node pointer allocated via dom_newnode().
 * @return @p data on success, or NULL if @p t is non-empty or arguments are invalid.
 */
void *dom_set_root(dom_tree *t, void *data)
{
    dom_node *node;

    node = DOM_HEADER(data);
    if (t == NULL || node == NULL || t->root != NULL || dom_node_is_attached(t, node)) {
        return NULL;
    }

    node->parent = NULL;
    node->prev_sibling = NULL;
    node->next_sibling = NULL;
    t->root = node;
    t->size = dom_count_subtree(node);

    return data;
}

/**
 * @brief Append @p child as the last child of @p parent inside @p t.
 *
 * @param t      Target DOM tree.
 * @param parent Parent user-space node pointer belonging to @p t (or NULL for root).
 * @param child  Unattached user-space node (or detached subtree) to append.
 * @return @p child on success, or NULL on invalid arguments or foreign @p parent.
 */
void *dom_append_child(dom_tree *t, void *parent, void *child)
{
    dom_node *p;
    dom_node *c;

    c = DOM_HEADER(child);
    if (t == NULL || c == NULL || dom_node_is_attached(t, c)) {
        return NULL;
    }

    if (parent == NULL) {
        return dom_set_root(t, child);
    }

    p = DOM_HEADER(parent);
    if (!dom_node_in_tree(t, p)) {
        return NULL;
    }

    c->parent = p;
    c->next_sibling = NULL;
    c->prev_sibling = p->last_child;

    if (p->last_child != NULL) {
        p->last_child->next_sibling = c;
    } else {
        p->first_child = c;
    }
    p->last_child = c;

    t->size += dom_count_subtree(c);
    return child;
}

/**
 * @brief Insert @p child as the first child of @p parent inside @p t.
 *
 * @param t      Target DOM tree.
 * @param parent Parent user-space node pointer belonging to @p t (or NULL for root).
 * @param child  Unattached user-space node (or detached subtree) to prepend.
 * @return @p child on success, or NULL on invalid arguments or foreign @p parent.
 */
void *dom_prepend_child(dom_tree *t, void *parent, void *child)
{
    dom_node *p;
    dom_node *c;

    c = DOM_HEADER(child);
    if (t == NULL || c == NULL || dom_node_is_attached(t, c)) {
        return NULL;
    }

    if (parent == NULL) {
        return dom_set_root(t, child);
    }

    p = DOM_HEADER(parent);
    if (!dom_node_in_tree(t, p)) {
        return NULL;
    }

    c->parent = p;
    c->prev_sibling = NULL;
    c->next_sibling = p->first_child;

    if (p->first_child != NULL) {
        p->first_child->prev_sibling = c;
    } else {
        p->last_child = c;
    }
    p->first_child = c;

    t->size += dom_count_subtree(c);
    return child;
}

/**
 * @brief Insert @p new_node immediately before @p sibling under the same parent.
 *
 * @param t        Target DOM tree.
 * @param sibling  Existing non-root node belonging to @p t.
 * @param new_node Unattached user-space node (or detached subtree) to insert.
 * @return @p new_node on success, or NULL if @p sibling is root, foreign, or invalid.
 */
void *dom_insert_before(dom_tree *t, void *sibling, void *new_node)
{
    dom_node *sib;
    dom_node *n;

    sib = DOM_HEADER(sibling);
    n = DOM_HEADER(new_node);
    if (t == NULL || sib == NULL || n == NULL || sib->parent == NULL) {
        return NULL;
    }
    if (!dom_node_in_tree(t, sib) || dom_node_is_attached(t, n)) {
        return NULL;
    }

    n->parent = sib->parent;
    n->prev_sibling = sib->prev_sibling;
    n->next_sibling = sib;

    if (sib->prev_sibling != NULL) {
        sib->prev_sibling->next_sibling = n;
    } else {
        sib->parent->first_child = n;
    }
    sib->prev_sibling = n;

    t->size += dom_count_subtree(n);
    return new_node;
}

/**
 * @brief Insert @p new_node immediately after @p sibling under the same parent.
 *
 * @param t        Target DOM tree.
 * @param sibling  Existing non-root node belonging to @p t.
 * @param new_node Unattached user-space node (or detached subtree) to insert.
 * @return @p new_node on success, or NULL if @p sibling is root, foreign, or invalid.
 */
void *dom_insert_after(dom_tree *t, void *sibling, void *new_node)
{
    dom_node *sib;
    dom_node *n;

    sib = DOM_HEADER(sibling);
    n = DOM_HEADER(new_node);
    if (t == NULL || sib == NULL || n == NULL || sib->parent == NULL) {
        return NULL;
    }
    if (!dom_node_in_tree(t, sib) || dom_node_is_attached(t, n)) {
        return NULL;
    }

    n->parent = sib->parent;
    n->prev_sibling = sib;
    n->next_sibling = sib->next_sibling;

    if (sib->next_sibling != NULL) {
        sib->next_sibling->prev_sibling = n;
    } else {
        sib->parent->last_child = n;
    }
    sib->next_sibling = n;

    t->size += dom_count_subtree(n);
    return new_node;
}

/**
 * @brief Splice @p new_parent into @p target's position and make @p target its sole child.
 *
 * @param t          Target DOM tree.
 * @param target     Existing node belonging to @p t (may be root or interior node).
 * @param new_parent Unattached childless node allocated via dom_newnode().
 * @return @p new_parent on success, or NULL on invalid arguments.
 */
void *dom_wrap_node(dom_tree *t, void *target, void *new_parent)
{
    dom_node *tgt;
    dom_node *np;

    tgt = DOM_HEADER(target);
    np = DOM_HEADER(new_parent);
    if (t == NULL || tgt == NULL || np == NULL) {
        return NULL;
    }
    if (!dom_node_in_tree(t, tgt) || dom_node_is_attached(t, np)) {
        return NULL;
    }
    if (np->first_child != NULL || np->last_child != NULL) {
        return NULL;
    }

    np->parent = tgt->parent;
    np->prev_sibling = tgt->prev_sibling;
    np->next_sibling = tgt->next_sibling;

    if (tgt->parent == NULL) {
        t->root = np;
    } else {
        if (tgt->prev_sibling != NULL) {
            tgt->prev_sibling->next_sibling = np;
        } else {
            tgt->parent->first_child = np;
        }
        if (tgt->next_sibling != NULL) {
            tgt->next_sibling->prev_sibling = np;
        } else {
            tgt->parent->last_child = np;
        }
    }

    tgt->parent = np;
    tgt->prev_sibling = NULL;
    tgt->next_sibling = NULL;
    np->first_child = tgt;
    np->last_child = tgt;

    t->size++;
    return new_parent;
}

/****************************************************************************
 * unlinking and subtree deletion
 ****************************************************************************/

/**
 * @brief Unlink @p node (and its entire subtree) from @p t without freeing memory.
 *
 * @param t    Target DOM tree.
 * @param node User-space node pointer belonging to @p t.
 * @return Detached @p node pointer on success, or NULL if @p node is not in @p t.
 */
void *dom_detach(dom_tree *t, void *node)
{
    dom_node *n;
    size_t sub_count;

    n = DOM_HEADER(node);
    if (t == NULL || n == NULL || !dom_node_in_tree(t, n)) {
        return NULL;
    }

    sub_count = dom_count_subtree(n);

    if (n->parent == NULL) {
        t->root = NULL;
    } else {
        if (n->prev_sibling != NULL) {
            n->prev_sibling->next_sibling = n->next_sibling;
        } else {
            n->parent->first_child = n->next_sibling;
        }
        if (n->next_sibling != NULL) {
            n->next_sibling->prev_sibling = n->prev_sibling;
        } else {
            n->parent->last_child = n->prev_sibling;
        }
    }

    n->parent = NULL;
    n->prev_sibling = NULL;
    n->next_sibling = NULL;

    if (t->size >= sub_count) {
        t->size -= sub_count;
    } else {
        t->size = 0;
    }

    return node;
}

/**
 * @brief Detach @p node from @p t and recursively free @p node and all descendants.
 *
 * @param t        Target DOM tree.
 * @param node     User-space node pointer belonging to @p t.
 * @param freenode Optional node destructor callback (defaults to dom_freenode() if NULL).
 * @return 0 on success, or -1 if @p node does not belong to @p t.
 */
int dom_delete(dom_tree *t, void *node, dom_free freenode, void *user_ctx)
{
    void *detached;

    detached = dom_detach(t, node);
    if (detached == NULL) {
        return -1;
    }

    dom_free_subtree(DOM_HEADER(detached), freenode, user_ctx);
    return 0;
}

/**
 * @brief Remove and recursively free all direct children and descendants of @p parent.
 *
 * @param t        Target DOM tree.
 * @param parent   User-space node pointer belonging to @p t.
 * @param freenode Optional node destructor callback (defaults to dom_freenode() if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p freenode.
 * @return 0 on success, or -1 if @p parent does not belong to @p t.
 */
int dom_delete_children(dom_tree *t, void *parent, dom_free freenode, void *user_ctx)
{
    dom_node *p;
    dom_node *curr;
    dom_node *next;
    size_t removed;

    p = DOM_HEADER(parent);
    if (t == NULL || p == NULL || !dom_node_in_tree(t, p)) {
        return -1;
    }

    removed = 0;
    curr = p->first_child;
    while (curr != NULL) {
        next = curr->next_sibling;
        removed += dom_count_subtree(curr);
        curr->parent = NULL;
        curr->prev_sibling = NULL;
        curr->next_sibling = NULL;
        dom_free_subtree(curr, freenode, user_ctx);
        curr = next;
    }

    p->first_child = NULL;
    p->last_child = NULL;

    if (t->size >= removed) {
        t->size -= removed;
    } else {
        t->size = 0;
    }

    return 0;
}

/****************************************************************************
 * hierarchy navigation and metrics
 ****************************************************************************/

/**
 * @brief Return the root node of @p t.
 *
 * @param t Source DOM tree.
 * @return Root user-space node pointer, or NULL if @p t is NULL or empty.
 */
void *dom_root(const dom_tree *t)
{
    return (t != NULL) ? DOM_USERSPACE(t->root) : NULL;
}

/**
 * @brief Return the parent of @p node.
 *
 * @param node User-space node pointer.
 * @return Parent user-space node pointer, or NULL if @p node is NULL or root.
 */
void *dom_parent(const void *node)
{
    const dom_node *n = DOM_HEADER(node);
    return (n != NULL) ? DOM_USERSPACE(n->parent) : NULL;
}

/**
 * @brief Return the first child of @p node.
 *
 * @param node User-space node pointer.
 * @return First child user-space node pointer, or NULL if @p node has no children.
 */
void *dom_first_child(const void *node)
{
    const dom_node *n = DOM_HEADER(node);
    return (n != NULL) ? DOM_USERSPACE(n->first_child) : NULL;
}

/**
 * @brief Return the last child of @p node.
 *
 * @param node User-space node pointer.
 * @return Last child user-space node pointer, or NULL if @p node has no children.
 */
void *dom_last_child(const void *node)
{
    const dom_node *n = DOM_HEADER(node);
    return (n != NULL) ? DOM_USERSPACE(n->last_child) : NULL;
}

/**
 * @brief Return the next sibling immediately following @p node.
 *
 * @param node User-space node pointer.
 * @return Next sibling user-space node pointer, or NULL at the end of the sibling list.
 */
void *dom_next_sibling(const void *node)
{
    const dom_node *n = DOM_HEADER(node);
    return (n != NULL) ? DOM_USERSPACE(n->next_sibling) : NULL;
}

/**
 * @brief Return the previous sibling immediately preceding @p node.
 *
 * @param node User-space node pointer.
 * @return Previous sibling user-space node pointer, or NULL at the start of the sibling list.
 */
void *dom_prev_sibling(const void *node)
{
    const dom_node *n = DOM_HEADER(node);
    return (n != NULL) ? DOM_USERSPACE(n->prev_sibling) : NULL;
}

/**
 * @brief Return the total number of nodes currently attached in @p t.
 *
 * @param t Source DOM tree.
 * @return Node count (0 if @p t is NULL or empty).
 */
size_t dom_size(const dom_tree *t)
{
    return (t != NULL) ? t->size : 0;
}

/**
 * @brief Count the direct children of @p parent.
 *
 * @param parent User-space parent node pointer.
 * @return Number of direct children (0 if @p parent is NULL or a leaf).
 */
size_t dom_child_count(const void *parent)
{
    const dom_node *p = DOM_HEADER(parent);
    const dom_node *c;
    size_t count;

    if (p == NULL) {
        return 0;
    }

    count = 0;
    for (c = p->first_child; c != NULL; c = c->next_sibling) {
        count++;
    }

    return count;
}

/**
 * @brief Compute the depth of @p node from its root (root depth is 0).
 *
 * @param node User-space node pointer.
 * @return Edge distance from the root node (0 if @p node is NULL or root).
 */
size_t dom_depth(const void *node)
{
    const dom_node *n = DOM_HEADER(node);
    size_t depth;

    if (n == NULL) {
        return 0;
    }

    depth = 0;
    while (n->parent != NULL) {
        depth++;
        n = n->parent;
    }

    return depth;
}

/**
 * @brief Test whether @p ancestor is a strict ancestor of @p node.
 *
 * @param ancestor Candidate ancestor user-space node pointer.
 * @param node     Candidate descendant user-space node pointer.
 * @return 1 if @p ancestor lies on @p node's strict ancestor chain, 0 otherwise.
 */
int dom_is_ancestor(const void *ancestor, const void *node)
{
    const dom_node *anc = DOM_HEADER(ancestor);
    const dom_node *curr = DOM_HEADER(node);

    if (anc == NULL || curr == NULL) {
        return 0;
    }

    curr = curr->parent;
    while (curr != NULL) {
        if (curr == anc) {
            return 1;
        }
        curr = curr->parent;
    }

    return 0;
}

/****************************************************************************
 * child and sibling iterators (safe against current-node removal)
 ****************************************************************************/

/**
 * @brief Initialize a forward iterator over the direct children of @p parent.
 *
 * @param it     Iterator state to initialize.
 * @param parent User-space parent node pointer (may be NULL for empty iteration).
 */
void dom_iter_children(dom_iter *it, const void *parent)
{
    const dom_node *p = DOM_HEADER(parent);

    if (it == NULL) {
        return;
    }

    it->curr = (p != NULL) ? p->first_child : NULL;
    it->next = (it->curr != NULL) ? it->curr->next_sibling : NULL;
    it->stop = NULL;
    it->reverse = 0;
}

/**
 * @brief Initialize a reverse iterator over the direct children of @p parent.
 *
 * @param it     Iterator state to initialize.
 * @param parent User-space parent node pointer (may be NULL for empty iteration).
 */
void dom_iter_children_rev(dom_iter *it, const void *parent)
{
    const dom_node *p = DOM_HEADER(parent);

    if (it == NULL) {
        return;
    }

    it->curr = (p != NULL) ? p->last_child : NULL;
    it->next = (it->curr != NULL) ? it->curr->prev_sibling : NULL;
    it->stop = NULL;
    it->reverse = 1;
}

/**
 * @brief Initialize a forward iterator across all siblings sharing @p node's parent.
 *
 * @param it           Iterator state to initialize.
 * @param node         Reference user-space node pointer.
 * @param include_self Non-zero to yield @p node in sequence, 0 to skip @p node.
 */
void dom_iter_siblings(dom_iter *it, const void *node, int include_self)
{
    const dom_node *n = DOM_HEADER(node);
    dom_node *start;

    if (it == NULL) {
        return;
    }

    it->curr = NULL;
    it->next = NULL;
    it->stop = NULL;
    it->reverse = 0;

    if (n == NULL) {
        return;
    }

    if (n->parent != NULL) {
        start = n->parent->first_child;
    } else if (n->prev_sibling != NULL) {
        start = n->prev_sibling;
        while (start->prev_sibling != NULL) {
            start = start->prev_sibling;
        }
    } else if (!include_self) {
        start = n->next_sibling;
    } else {
        start = (dom_node *)(void *)n;
    }

    if (!include_self && start == n) {
        start = start->next_sibling;
    }

    it->curr = start;
    it->stop = include_self ? NULL : n;

    if (start != NULL) {
        it->next = start->next_sibling;
        if (!include_self && it->next == n) {
            it->next = it->next->next_sibling;
        }
    }
}

/**
 * @brief Advance @p it and return the next user-space node pointer.
 *
 * @param it Active iterator state.
 * @return Next user-space node pointer, or NULL when iteration is complete.
 */
void *dom_iter_next(dom_iter *it)
{
    dom_node *yielded;

    if (it == NULL || it->curr == NULL) {
        return NULL;
    }

    yielded = it->curr;
    it->curr = it->next;

    if (it->curr != NULL) {
        if (it->reverse) {
            it->next = it->curr->prev_sibling;
        } else {
            it->next = it->curr->next_sibling;
            if (it->stop != NULL && it->next == it->stop) {
                it->next = it->next->next_sibling;
            }
        }
    } else {
        it->next = NULL;
    }

    return DOM_USERSPACE(yielded);
}

/****************************************************************************
 * search and subtree traversal
 ****************************************************************************/

/**
 * @brief Find the first node in @p subtree_root matching @p pred (pre-order DFS).
 *
 * @param subtree_root User-space root node of the subtree to search.
 * @param pred         Predicate callback testing each node.
 * @param ctx          Context pointer passed to @p pred.
 * @return First matching user-space node pointer, or NULL if none matches.
 */
void *dom_find(const void *subtree_root, dom_pred_fn pred, const void *ctx)
{
    const dom_node *root_n = DOM_HEADER(subtree_root);
    const dom_node *curr;

    if (root_n == NULL || pred == NULL) {
        return NULL;
    }

    curr = root_n;
    for (;;) {
        if (pred(DOM_USERSPACE(curr), ctx) != 0) {
            return DOM_USERSPACE(curr);
        }

        if (curr->first_child != NULL) {
            curr = curr->first_child;
        } else {
            while (curr != root_n && curr->next_sibling == NULL) {
                curr = curr->parent;
            }
            if (curr == root_n) {
                break;
            }
            curr = curr->next_sibling;
        }
    }

    return NULL;
}

/**
 * @brief Find the first direct child of @p parent matching @p pred.
 *
 * @param parent User-space parent node pointer.
 * @param pred   Predicate callback testing each child.
 * @param ctx    Context pointer passed to @p pred.
 * @return First matching child user-space pointer, or NULL if none matches.
 */
void *dom_find_child(const void *parent, dom_pred_fn pred, const void *ctx)
{
    const dom_node *p = DOM_HEADER(parent);
    const dom_node *c;

    if (p == NULL || pred == NULL) {
        return NULL;
    }

    for (c = p->first_child; c != NULL; c = c->next_sibling) {
        if (pred(DOM_USERSPACE(c), ctx) != 0) {
            return DOM_USERSPACE(c);
        }
    }

    return NULL;
}

/**
 * @brief Find the first following sibling after @p node matching @p pred.
 *
 * @param node Starting user-space node pointer (not tested itself).
 * @param pred Predicate callback testing each subsequent sibling.
 * @param ctx  Context pointer passed to @p pred.
 * @return First matching following sibling pointer, or NULL if none matches.
 */
void *dom_find_sibling(const void *node, dom_pred_fn pred, const void *ctx)
{
    const dom_node *n = DOM_HEADER(node);
    const dom_node *s;

    if (n == NULL || pred == NULL) {
        return NULL;
    }

    for (s = n->next_sibling; s != NULL; s = s->next_sibling) {
        if (pred(DOM_USERSPACE(s), ctx) != 0) {
            return DOM_USERSPACE(s);
        }
    }

    return NULL;
}

/**
 * @brief Find the nearest strict ancestor of @p node matching @p pred.
 *
 * @param node Starting user-space node pointer (not tested itself).
 * @param pred Predicate callback testing each ancestor upward toward root.
 * @param ctx  Context pointer passed to @p pred.
 * @return First matching ancestor user-space pointer, or NULL if none matches.
 */
void *dom_find_ancestor(const void *node, dom_pred_fn pred, const void *ctx)
{
    const dom_node *n = DOM_HEADER(node);
    const dom_node *p;

    if (n == NULL || pred == NULL) {
        return NULL;
    }

    for (p = n->parent; p != NULL; p = p->parent) {
        if (pred(DOM_USERSPACE(p), ctx) != 0) {
            return DOM_USERSPACE(p);
        }
    }

    return NULL;
}

/**
 * @brief Count and optionally visit all nodes in @p subtree_root matching @p pred.
 *
 * @param subtree_root User-space root node of the subtree to search.
 * @param pred         Predicate callback testing each node.
 * @param ctx          Context pointer passed to @p pred.
 * @param on_match     Optional visitor callback invoked for each match (may be NULL).
 * @param visit_ctx    Context pointer passed to @p on_match.
 * @return Number of matching nodes visited before completion or early stop.
 */
size_t dom_find_all(const void *subtree_root, dom_pred_fn pred, const void *ctx,
                    dom_visit_fn on_match, void *visit_ctx)
{
    const dom_node *root_n = DOM_HEADER(subtree_root);
    const dom_node *curr;
    size_t matches;

    if (root_n == NULL || pred == NULL) {
        return 0;
    }

    matches = 0;
    curr = root_n;

    for (;;) {
        if (pred(DOM_USERSPACE(curr), ctx) != 0) {
            matches++;
            if (on_match != NULL && on_match(DOM_USERSPACE(curr), visit_ctx) != 0) {
                break;
            }
        }

        if (curr->first_child != NULL) {
            curr = curr->first_child;
        } else {
            while (curr != root_n && curr->next_sibling == NULL) {
                curr = curr->parent;
            }
            if (curr == root_n) {
                break;
            }
            curr = curr->next_sibling;
        }
    }

    return matches;
}

/**
 * @brief Traverse @p subtree_root iteratively in pre-order or post-order.
 *
 * @param subtree_root User-space root node of the subtree to traverse.
 * @param order        Traversal order: @ref DOM_TRAVERSE_PRE or @ref DOM_TRAVERSE_POST.
 * @param visit        Visitor callback invoked on each node.
 * @param user_ctx     Context pointer passed to @p visit.
 * @return 0 on full traversal, -1 on invalid @p order, or the non-zero return
 *         value from @p visit if stopped early.
 */
int dom_traverse(const void *subtree_root, int order,
                 dom_visit_fn visit, void *user_ctx)
{
    const dom_node *root_n = DOM_HEADER(subtree_root);
    const dom_node *curr;
    const dom_node *next;
    int rc;

    if (root_n == NULL || visit == NULL) {
        return 0;
    }

    if (order == DOM_TRAVERSE_PRE) {
        curr = root_n;
        for (;;) {
            rc = visit(DOM_USERSPACE(curr), user_ctx);
            if (rc != 0) {
                return rc;
            }

            if (curr->first_child != NULL) {
                curr = curr->first_child;
            } else {
                while (curr != root_n && curr->next_sibling == NULL) {
                    curr = curr->parent;
                }
                if (curr == root_n) {
                    break;
                }
                curr = curr->next_sibling;
            }
        }
        return 0;
    }

    if (order == DOM_TRAVERSE_POST) {
        curr = root_n;
        while (curr->first_child != NULL) {
            curr = curr->first_child;
        }

        while (curr != NULL) {
            if (curr == root_n) {
                next = NULL;
            } else if (curr->next_sibling != NULL) {
                next = curr->next_sibling;
                while (next->first_child != NULL) {
                    next = next->first_child;
                }
            } else {
                next = curr->parent;
            }

            rc = visit(DOM_USERSPACE(curr), user_ctx);
            if (rc != 0) {
                return rc;
            }

            curr = next;
        }
        return 0;
    }

    return -1;
}

/****************************************************************************
 * ASCII directory-style hierarchy dump
 ****************************************************************************/
static void dom_dump_rec(const dom_node *node, FILE *fp, dom_print_fn print_fn,
                         unsigned char *branches, size_t depth, int is_last,
                         void *user_ctx)
{
    const dom_node *child;
    size_t i;

    if (node == NULL) {
        return;
    }

    for (i = 0; i < depth; i++) {
        if (branches[i]) {
            fprintf(fp, "|   ");
        } else {
            fprintf(fp, "    ");
        }
    }

    if (depth > 0) {
        fprintf(fp, "+-- ");
    } else {
        fprintf(fp, "ROOT ");
    }

    if (print_fn != NULL) {
        print_fn(fp, DOM_USERSPACE(node), user_ctx);
    } else {
        fprintf(fp, "%p", DOM_USERSPACE(node));
    }
    fprintf(fp, "\n");

    if (depth + 1 >= DOM_MAX_DUMP_DEPTH) {
        return;
    }

    if (depth > 0) {
        branches[depth] = (unsigned char)(!is_last);
    }

    for (child = node->first_child; child != NULL; child = child->next_sibling) {
        dom_dump_rec(child, fp, print_fn, branches, depth + 1,
                     (child->next_sibling == NULL) ? 1 : 0, user_ctx);
    }
}

static void dom_dump_subtree_ctx(const void *subtree_root, FILE *fp,
                                 dom_print_fn print_fn, void *user_ctx)
{
    const dom_node *root_n = DOM_HEADER(subtree_root);
    unsigned char branches[DOM_MAX_DUMP_DEPTH];
    size_t i;

    if (fp == NULL) {
        return;
    }

    if (root_n == NULL) {
        fprintf(fp, "(empty tree)\n");
        return;
    }

    for (i = 0; i < DOM_MAX_DUMP_DEPTH; i++) {
        branches[i] = 0;
    }

    dom_dump_rec(root_n, fp, print_fn, branches, 0, 1, user_ctx);
}

/**
 * @brief Render an ASCII directory-style tree diagram rooted at @p subtree_root.
 *
 * @param subtree_root User-space root node of the subtree to print.
 * @param fp           Destination output stream.
 * @param print_fn     Optional node formatting callback (prints address if NULL).
 */
void dom_dump_subtree(const void *subtree_root, FILE *fp, dom_print_fn print_fn,
                      void *user_ctx)
{
    dom_dump_subtree_ctx(subtree_root, fp, print_fn, user_ctx);
}

/**
 * @brief Render an ASCII directory-style tree diagram of @p t to @p fp.
 *
 * @param t        Source DOM tree.
 * @param fp       Destination output stream.
 * @param print_fn Optional node formatting callback (prints address if NULL).
 * @param user_ctx Opaque caller context pointer forwarded to @p print_fn.
 */
void dom_dump(const dom_tree *t, FILE *fp, dom_print_fn print_fn, void *user_ctx)
{
    if (t == NULL || fp == NULL) {
        return;
    }
    dom_dump_subtree_ctx(DOM_USERSPACE(t->root), fp, print_fn, user_ctx);
}

/**
 * @brief Write an ASCII directory-style tree diagram of @p t to a file path.
 *
 * Uses @p filename when non-NULL; otherwise falls back to @p wfilename on Windows.
 *
 * @param t         Source DOM tree.
 * @param filename  Narrow file path, or NULL to use @p wfilename.
 * @param wfilename Wide file path (Windows `_wfopen`), or NULL.
 * @param print_fn  Optional node formatting callback.
 * @return 0 on success, 1 on invalid arguments, or 2 on file open/write/close error.
 */
int dom_dumptofile(const dom_tree *t, const char *filename, const wchar_t *wfilename,
                   dom_print_fn print_fn, void *user_ctx)
{
    FILE *fp;
    int rc;

    if (t == NULL || (filename == NULL && wfilename == NULL)) {
        return 1;
    }

    fp = NULL;
    if (filename != NULL) {
        fp = fopen(filename, "wt");
    }
#if defined(_WIN32)
    else if (wfilename != NULL) {
        fp = _wfopen(wfilename, L"wt");
    }
#else
    (void)wfilename;
#endif

    if (fp == NULL) {
        return 2;
    }

    dom_dump(t, fp, print_fn, user_ctx);
    rc = ferror(fp) ? 2 : 0;

    if (fclose(fp) != 0) {
        rc = 2;
    }

    return rc;
}