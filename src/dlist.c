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
 * intrusive mergesort enabled double linked list
 *******************************************************************************/

#include "libdglib.h"
#include "dlist.h"
/**
 * @brief Allocate and initialize a new empty doubly-linked list container.
 *
 * @return Pointer to the initialized @c dlist, or NULL on allocation failure.
 */
dlist *dlist_init(void)
{
    dlist *ptr = (dlist *)g_dg_alloc.calloc_fn(1, sizeof(dlist));
    if (ptr != NULL) {
        ptr->head = NULL;
        ptr->tail = NULL;
        ptr->size = 0;
    }
    return ptr;
}

/**
 * @brief Remove and free all elements in the list, leaving it empty for reuse.
 *
 * @param l        Target doubly-linked list container (NULL-safe).
 * @param fn       Optional custom destructor; if NULL, @c free() is called directly.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn.
 */
void dlist_clear(dlist *l, dlist_free fn, void *user_ctx)
{
    dlist_node *curr;
    dlist_node *next;

    if (l == NULL) {
        return;
    }

    curr = l->head;
    while (curr != NULL) {
        next = curr->next;
        curr->prev = NULL;
        curr->next = NULL;
        if (fn != NULL) {
            fn(DLST_USERSPACE(curr), user_ctx);
        } else {
            g_dg_alloc.free_fn(curr);
        }
        curr = next;
    }

    l->head = NULL;
    l->tail = NULL;
    l->size = 0;
}

/**
 * @brief Clear all nodes from a doubly-linked list and free the container itself.
 *
 * @param l        Target doubly-linked list container (NULL-safe).
 * @param fn       Optional custom destructor forwarded to dlist_clear().
 * @param user_ctx Opaque caller context pointer forwarded to dlist_clear().
 */
void dlist_kill(dlist *l, dlist_free fn, void *user_ctx)
{
    if (l != NULL) {
        dlist_clear(l, fn, user_ctx);
        g_dg_alloc.free_fn(l);
    }
}

/**
 * @brief Insert a node at the start (head) of the list in O(1).
 *
 * @param l    Target doubly-linked list container.
 * @param data User-space pointer to the node to insert.
 * @return @p data on success, or NULL if @p l or @p data is NULL or already head/tail.
 */
void *dlist_push_front(dlist *l, void *data)
{
    dlist_node *node = DLST_HEADER(data);

    if (l == NULL || node == NULL || l->head == node || l->tail == node) {
        return NULL;
    }

    node->prev = NULL;
    node->next = l->head;

    if (l->head != NULL) {
        l->head->prev = node;
    } else {
        l->tail = node;
    }
    l->head = node;
    l->size++;

    return data;
}

/**
 * @brief Append a node at the back (tail) of the list in O(1).
 *
 * @param l    Target doubly-linked list container.
 * @param data User-space pointer to the node to append.
 * @return @p data on success, or NULL if @p l or @p data is NULL or already head/tail.
 */
void *dlist_push_back(dlist *l, void *data)
{
    dlist_node *node = DLST_HEADER(data);

    if (l == NULL || node == NULL || l->head == node || l->tail == node) {
        return NULL;
    }

    node->next = NULL;
    node->prev = l->tail;

    if (l->tail != NULL) {
        l->tail->next = node;
    } else {
        l->head = node;
    }
    l->tail = node;
    l->size++;

    return data;
}

/**
 * @brief Allocate a single zero-initialized block for a @c dlist_node header and payload.
 *
 * @param size Payload size in bytes.
 * @return User-space pointer ready to be populated, or NULL on overflow or OOM.
 */
void *dlist_newnode(size_t size)
{
    dlist_node *node;

    if (size > ((size_t)-1) - sizeof(dlist_node)) {
        return NULL;
    }

    node = (dlist_node *)g_dg_alloc.calloc_fn(1, sizeof(dlist_node) + size);
    return DLST_USERSPACE(node);
}

/**
 * @brief Free an intrusive node created with dlist_newnode().
 *
 * @param ptr User-space pointer to the node payload (NULL-safe).
 */
void dlist_freenode(void *ptr)
{
    dlist_node *node = DLST_HEADER(ptr);
    if (node != NULL) {
        g_dg_alloc.free_fn(node);
    }
}

/**
 * @brief Pop the node at the front (head) of the list in O(1).
 *
 * Caller owns the returned node and must release it with dlist_freenode().
 *
 * @param l Target doubly-linked list container.
 * @return User-space pointer of the popped node, or NULL if @p l is NULL or empty.
 */
void *dlist_pop_front(dlist *l)
{
    dlist_node *node;

    if (l == NULL || l->head == NULL) {
        return NULL;
    }

    node = l->head;
    l->head = node->next;

    if (l->head != NULL) {
        l->head->prev = NULL;
    } else {
        l->tail = NULL;
    }

    node->prev = NULL;
    node->next = NULL;
    l->size--;

    return DLST_USERSPACE(node);
}

/**
 * @brief Pop the node at the back (tail) of the list in O(1).
 *
 * Caller owns the returned node and must release it with dlist_freenode().
 *
 * @param l Target doubly-linked list container.
 * @return User-space pointer of the popped node, or NULL if @p l is NULL or empty.
 */
void *dlist_pop_back(dlist *l)
{
    dlist_node *node;

    if (l == NULL || l->tail == NULL) {
        return NULL;
    }

    node = l->tail;
    l->tail = node->prev;

    if (l->tail != NULL) {
        l->tail->next = NULL;
    } else {
        l->head = NULL;
    }

    node->prev = NULL;
    node->next = NULL;
    l->size--;

    return DLST_USERSPACE(node);
}

/**
 * @brief Insert a node before a known anchor node in the list in O(1).
 *
 * @param l Target doubly-linked list container.
 * @param d User-space pointer to the new node to insert.
 * @param a User-space pointer to the existing anchor node.
 * @return @p d on success, or NULL if invalid or @p a is not linked in @p l.
 */
void *dlist_insert_before(dlist *l, void *d, void *a)
{
    dlist_node *node = DLST_HEADER(d);
    dlist_node *after = DLST_HEADER(a);

    if (l == NULL || node == NULL || after == NULL || l->head == NULL || node == after) {
        return NULL;
    }

    if (l->head == after) {
        return dlist_push_front(l, d);
    }

    if (after->prev == NULL) {
        return NULL;
    }

    node->prev = after->prev;
    node->next = after;
    after->prev->next = node;
    after->prev = node;
    l->size++;

    return d;
}

/**
 * @brief Insert a node after a known anchor node in the list in O(1).
 *
 * @param l    Target doubly-linked list container.
 * @param data User-space pointer to the new node to insert.
 * @param b    User-space pointer to the existing anchor node.
 * @return @p data on success, or NULL if invalid or @p b is not linked in @p l.
 */
void *dlist_insert_after(dlist *l, void *data, void *b)
{
    dlist_node *before = DLST_HEADER(b);
    dlist_node *node = DLST_HEADER(data);

    if (l == NULL || before == NULL || node == NULL || l->tail == NULL || node == before) {
        return NULL;
    }

    if (l->tail == before) {
        return dlist_push_back(l, data);
    }

    if (before->next == NULL) {
        return NULL;
    }

    node->prev = before;
    node->next = before->next;
    before->next->prev = node;
    before->next = node;
    l->size++;

    return data;
}

/**
 * @brief Unlink a node preceding a known successor node in the list in O(1).
 *
 * Caller owns the returned node and must release it with dlist_freenode().
 *
 * @param l  Target doubly-linked list container.
 * @param td Optional user-space pointer to the target node to unlink, or NULL.
 * @param a  User-space pointer to the successor node immediately after the target.
 * @return User-space pointer of the unlinked node, or NULL if invalid or unlinked.
 */
void *dlist_delete_next(dlist *l, void *td, void *a)
{
    dlist_node *todel = DLST_HEADER(td);
    dlist_node *after = DLST_HEADER(a);
    dlist_node *target;

    if (l == NULL || l->head == NULL) {
        return NULL;
    }

    if (todel != NULL) {
        if (todel->next != after) {
            return NULL;
        }
        target = todel;
    } else {
        if (after == NULL || after->prev == NULL) {
            return NULL;
        }
        target = after->prev;
    }

    if ((target->prev == NULL && l->head != target) ||
        (target->next == NULL && l->tail != target)) {
        return NULL;
    }

    if (target->prev != NULL) {
        target->prev->next = target->next;
    } else {
        l->head = target->next;
    }

    if (target->next != NULL) {
        target->next->prev = target->prev;
    } else {
        l->tail = target->prev;
    }

    target->prev = NULL;
    target->next = NULL;
    l->size--;

    return DLST_USERSPACE(target);
}

/**
 * @brief Unlink any known node directly from the list in O(1).
 *
 * Caller owns the returned node and must release it with dlist_freenode().
 *
 * @param l    Target doubly-linked list container.
 * @param data User-space pointer to the node to unlink.
 * @return @p data on success, or NULL if invalid or @p data is not in @p l.
 */
void *dlist_remove(dlist *l, void *data)
{
    dlist_node *target = DLST_HEADER(data);

    if (l == NULL || target == NULL || l->head == NULL) {
        return NULL;
    }

    if ((target->prev == NULL && l->head != target) ||
        (target->next == NULL && l->tail != target)) {
        return NULL;
    }

    if (target->prev != NULL) {
        target->prev->next = target->next;
    } else {
        l->head = target->next;
    }

    if (target->next != NULL) {
        target->next->prev = target->prev;
    } else {
        l->tail = target->prev;
    }

    target->prev = NULL;
    target->next = NULL;
    l->size--;

    return data;
}

/**
 * @brief Return the user-space pointer of the first (head) node without removing it.
 *
 * @param l Target doubly-linked list container.
 * @return User-space pointer of the first node, or NULL if @p l is NULL or empty.
 */
void *dlist_first(dlist *l)
{
    if (l == NULL) {
        return NULL;
    }
    return DLST_USERSPACE(l->head);
}

/**
 * @brief Return the user-space pointer of the last (tail) node without removing it.
 *
 * @param l Target doubly-linked list container.
 * @return User-space pointer of the last node, or NULL if @p l is NULL or empty.
 */
void *dlist_last(dlist *l)
{
    if (l == NULL) {
        return NULL;
    }
    return DLST_USERSPACE(l->tail);
}

/**
 * @brief Return the user-space pointer of the node immediately following @p prev.
 *
 * @param prev User-space pointer of the current node during forward traversal.
 * @return User-space pointer of the next node, or NULL if @p prev is NULL or at tail.
 */
void *dlist_next(void *prev)
{
    dlist_node *p = DLST_HEADER(prev);
    if (p == NULL || p->next == NULL) {
        return NULL;
    }
    return DLST_USERSPACE(p->next);
}

/**
 * @brief Return the user-space pointer of the node immediately preceding @p curr.
 *
 * @param curr User-space pointer of the current node during reverse traversal.
 * @return User-space pointer of the previous node, or NULL if @p curr is NULL or at head.
 */
void *dlist_prev(void *curr)
{
    dlist_node *p = DLST_HEADER(curr);
    if (p == NULL || p->prev == NULL) {
        return NULL;
    }
    return DLST_USERSPACE(p->prev);
}

/********************************************************************
 * merge sort routines
 ********************************************************************/
static void split_list(dlist_node *source, dlist_node **front_ref, dlist_node **back_ref)
{
    dlist_node *slow;
    dlist_node *fast;

    slow = source;
    fast = source->next;

    while (fast != NULL) {
        fast = fast->next;
        if (fast != NULL) {
            slow = slow->next;
            fast = fast->next;
        }
    }

    *front_ref = source;
    *back_ref = slow->next;
    slow->next = NULL;
    if (*back_ref != NULL) {
        (*back_ref)->prev = NULL;
    }
}

void dlist_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    dlist_freenode(ptr);
}

static dlist_node *merge_sorted(dlist_node *a, dlist_node *a_tail,
                                dlist_node *b, dlist_node *b_tail,
                                dlist_node **tail_ref, dlist_cmp cmp, void *user_ctx)
{
    dlist_node dummy;
    dlist_node *tail;

    dummy.prev = NULL;
    dummy.next = NULL;
    tail = &dummy;

    while (a != NULL && b != NULL) {
        if (cmp(DLST_USERSPACE(a), DLST_USERSPACE(b), user_ctx) <= 0) {
            tail->next = a;
            a->prev = (tail == &dummy) ? NULL : tail;
            a = a->next;
        } else {
            tail->next = b;
            b->prev = (tail == &dummy) ? NULL : tail;
            b = b->next;
        }
        tail = tail->next;
    }

    if (a != NULL) {
        tail->next = a;
        a->prev = (tail == &dummy) ? NULL : tail;
        if (tail_ref != NULL) {
            *tail_ref = a_tail;
        }
    } else {
        tail->next = b;
        if (b != NULL) {
            b->prev = (tail == &dummy) ? NULL : tail;
        }
        if (tail_ref != NULL) {
            *tail_ref = b_tail;
        }
    }

    return dummy.next;
}

static void merge_sort_nodes(dlist_node **head_ref, dlist_node **tail_ref,
                             dlist_cmp cmp, void *user_ctx)
{
    dlist_node *head;
    dlist_node *a;
    dlist_node *a_tail;
    dlist_node *b;
    dlist_node *b_tail;

    head = *head_ref;
    if (head == NULL || head->next == NULL) {
        if (head != NULL) {
            head->prev = NULL;
        }
        if (tail_ref != NULL) {
            *tail_ref = head;
        }
        return;
    }

    split_list(head, &a, &b);
    merge_sort_nodes(&a, &a_tail, cmp, user_ctx);
    merge_sort_nodes(&b, &b_tail, cmp, user_ctx);

    *head_ref = merge_sorted(a, a_tail, b, b_tail, tail_ref, cmp, user_ctx);
}

/**
 * @brief Sort the doubly-linked list in place using stable O(n log n) merge sort.
 *
 * @param l        Target doubly-linked list container.
 * @param cmp      Comparator callback ordering pairs of user-space elements.
 * @param user_ctx Opaque caller context pointer forwarded to @p cmp.
 */
void dlist_sort(dlist *l, dlist_cmp cmp, void *user_ctx)
{
    if (l == NULL || cmp == NULL || l->size < 2) {
        return;
    }
    merge_sort_nodes(&l->head, &l->tail, cmp, user_ctx);
}