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
 * simple intrusive single linked list structure, with mergesort capabilities
 *****************************************************************************/

#include "libdglib.h"
#include <stdlib.h>

/**
 * @brief Allocate and initialize a new empty singly-linked list container.
 *
 * @return Pointer to the initialized @c list, or NULL on allocation failure.
 */
list *list_init(void)
{
    list *ptr = (list *)g_dg_alloc.calloc_fn(1, sizeof(list));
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
 * @param l        Target list container (NULL-safe).
 * @param fn       Optional custom destructor; if NULL, @c free() is called directly.
 * @param user_ctx Opaque caller context pointer forwarded to @p fn.
 */
void list_clear(list *l, list_free fn, void *user_ctx)
{
    list_node *curr;
    list_node *next;

    if (l == NULL) {
        return;
    }

    curr = l->head;
    while (curr != NULL) {
        next = curr->next;
        curr->next = NULL;
        if (fn != NULL) {
            fn(LIST_USERSPACE(curr), user_ctx);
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
 * @brief Clear all nodes from a list and free the list descriptor itself.
 *
 * @param l        Target list container (NULL-safe).
 * @param fn       Optional custom destructor forwarded to list_clear().
 * @param user_ctx Opaque caller context pointer forwarded to list_clear().
 */
void list_kill(list *l, list_free fn, void *user_ctx)
{
    if (l != NULL) {
        list_clear(l, fn, user_ctx);
        g_dg_alloc.free_fn(l);
    }
}

/**
 * @brief Insert a node at the start (head) of the list.
 *
 * @param l    Target list container.
 * @param data User-space pointer to the node to insert.
 * @return @p data on success, or NULL if @p l or @p data is NULL.
 */
void *list_push_front(list *l, void *data)
{
    list_node *node = LIST_HEADER(data);

    if (l == NULL || node == NULL) {
        return NULL;
    }

    node->next = l->head;
    l->head = node;

    if (l->tail == NULL) {
        l->tail = node;
    }
    l->size++;

    return data;
}

/**
 * @brief Append a node at the back (tail) of the list.
 *
 * @param l    Target list container.
 * @param data User-space pointer to the node to append.
 * @return @p data on success, or NULL if @p l or @p data is NULL.
 */
void *list_push_back(list *l, void *data)
{
    list_node *node = LIST_HEADER(data);

    if (l == NULL || node == NULL) {
        return NULL;
    }

    node->next = NULL;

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
 * @brief Allocate a single zero-initialized block for a @c list_node header and payload.
 *
 * @param size Payload size in bytes.
 * @return User-space pointer ready to be populated, or NULL on overflow or OOM.
 */
void *list_newnode(size_t size)
{
    list_node *node;

    if (size > ((size_t)-1) - sizeof(list_node)) {
        return NULL;
    }

    node = (list_node *)g_dg_alloc.calloc_fn(1, sizeof(list_node) + size);
    return LIST_USERSPACE(node);
}

/**
 * @brief Free an intrusive node created with list_newnode().
 *
 * @param ptr User-space pointer to the node payload (NULL-safe).
 */
void list_freenode(void *ptr)
{
    list_node *node = LIST_HEADER(ptr);
    if (node != NULL) {
        g_dg_alloc.free_fn(node);
    }
}

/**
 * @brief Pop the node at the front (head) of the list and return its user-space pointer.
 *
 * Caller owns the returned node and must release it with list_freenode().
 *
 * @param l Target list container.
 * @return User-space pointer of the popped node, or NULL if @p l is NULL or empty.
 */
void *list_pop_front(list *l)
{
    list_node *node;

    if (l == NULL || l->head == NULL) {
        return NULL;
    }

    node = l->head;
    l->head = node->next;
    node->next = NULL;

    if (l->head == NULL) {
        l->tail = NULL;
    }

    l->size--;
    return LIST_USERSPACE(node);
}

/**
 * @brief Pop the node at the back (tail) of the list and return its user-space pointer.
 *
 * Caller owns the returned node and must release it with list_freenode().
 *
 * @param l Target list container.
 * @return User-space pointer of the popped node, or NULL if @p l is NULL or empty.
 */
void *list_pop_back(list *l)
{
    list_node *curr;
    list_node *node;

    if (l == NULL || l->head == NULL) {
        return NULL;
    }

    node = l->tail;

    if (l->head == l->tail) {
        l->head = NULL;
        l->tail = NULL;
    } else {
        curr = l->head;
        while (curr->next != NULL && curr->next != l->tail) {
            curr = curr->next;
        }
        curr->next = NULL;
        l->tail = curr;
    }

    if (node != NULL) {
        node->next = NULL;
    }
    l->size--;
    return LIST_USERSPACE(node);
}

/**
 * @brief Insert a node before a known anchor node in the list in O(n).
 *
 * @param l Target list container.
 * @param d User-space pointer to the new node to insert.
 * @param a User-space pointer to the existing anchor node.
 * @return @p d on success, or NULL if invalid or @p a is not found in @p l.
 */
void *list_insert_before(list *l, void *d, void *a)
{
    list_node *prev;
    list_node *data = LIST_HEADER(d);
    list_node *after = LIST_HEADER(a);

    if (l == NULL || data == NULL || after == NULL || l->head == NULL || data == after) {
        return NULL;
    }

    if (l->head == after) {
        return list_push_front(l, d);
    }

    prev = l->head;
    while (prev->next != NULL && prev->next != after) {
        prev = prev->next;
    }

    if (prev->next != after) {
        return NULL;
    }

    data->next = after;
    prev->next = data;
    l->size++;

    return d;
}

/**
 * @brief Insert a node after a known anchor node in the list in O(1).
 *
 * @param l    Target list container.
 * @param data User-space pointer to the new node to insert.
 * @param b    User-space pointer to the existing anchor node.
 * @return @p data on success, or NULL if arguments are invalid.
 */
void *list_insert_after(list *l, void *data, void *b)
{
    list_node *before = LIST_HEADER(b);
    list_node *node = LIST_HEADER(data);

    if (l == NULL || before == NULL || node == NULL || node == before) {
        return NULL;
    }

    node->next = before->next;
    before->next = node;

    if (l->tail == before) {
        l->tail = node;
    }
    l->size++;

    return data;
}

/**
 * @brief Unlink a node preceding a known successor node in the list.
 *
 * Caller owns the returned node and must free it with list_freenode().
 *
 * @param l  Target list container.
 * @param td Optional user-space pointer to the target node to unlink, or NULL.
 * @param a  User-space pointer to the successor node immediately after the target.
 * @return User-space pointer of the unlinked node, or NULL if not found.
 */
#ifdef OLD_DELETE_NEXT
/* tangled code */
void *list_delete_next(list *l, void *td, void *a)
{
    list_node *todel = LIST_HEADER(td);
    list_node *after = LIST_HEADER(a);
    list_node *prev;
    list_node *target;

    if (l == NULL || l->head == NULL) {
        return NULL;
    }

    if (todel != NULL) {
        if (todel->next != after) {
            return NULL;
        }
        target = todel;
    } else {
        if (after == NULL || l->head == after) {
            return NULL;
        }
        if (l->head->next == after) {
            target = l->head;
        } else {
            target = NULL;
        }
    }

    if (target == l->head) {
        l->head = target->next;
        target->next = NULL;
        if (l->tail == target) {
            l->tail = NULL;
        }
        l->size--;
        return LIST_USERSPACE(target);
    }

    prev = l->head;
    if (target != NULL) {
        while (prev->next != NULL && prev->next != target) {
            prev = prev->next;
        }
        if (prev->next != target) {
            return NULL;
        }
    } else {
        while (prev->next != NULL && prev->next->next != after) {
            prev = prev->next;
        }
        if (prev->next == NULL || prev->next->next != after) {
            return NULL;
        }
        target = prev->next;
    }

    prev->next = target->next;
    target->next = NULL;
    if (l->tail == target) {
        l->tail = prev;
    }

    l->size--;
    return LIST_USERSPACE(target);
}
#else
/* new untangled method */
void *list_delete_next(list *l, void *td, void *a)
{
	list_node *todel = LIST_HEADER(td);
	list_node *after = LIST_HEADER(a);
	list_node *prev = NULL;
	list_node *target = NULL;

	if (l == NULL || l->head == NULL)
		return NULL;

	if (todel != NULL) {
		/* Caller supplied the node to delete: it must immediately precede 'a' */
		if (todel->next != after)
			return NULL;
		target = todel;

		if (target != l->head) {
			/* Confirm it is actually linked and find its predecessor */
			prev = l->head;
			while (prev != NULL && prev->next != target)
				prev = prev->next;
			if (prev == NULL || prev->next != target)
				return NULL;
		}
	} else {
		/* No explicit target: delete whatever immediately precedes 'a' */
		if (after == NULL || after == l->head)
			return NULL; /* nothing precedes head, or no anchor */

		if (l->head->next == after) {
			target = l->head; /* deleting the head */
		} else {
			prev = l->head;
			while (prev->next != NULL && prev->next->next != after)
				prev = prev->next;
			if (prev->next == NULL || prev->next->next != after)
				return NULL;
			target = prev->next;
		}
	}

	/* Unlink */
	if (target == l->head) {
		l->head = target->next;
		if (l->tail == target)
			l->tail = NULL;
	} else {
		prev->next = target->next;
		if (l->tail == target)
			l->tail = prev;
	}

	target->next = NULL;
	l->size--;
	return LIST_USERSPACE(target);
}
#endif
/**
 * @brief Return the user-space pointer of the first (head) node without removing it.
 *
 * @param l Target list container.
 * @return User-space pointer of the first node, or NULL if @p l is NULL or empty.
 */
void *list_first(list *l)
{
    if (l == NULL) {
        return NULL;
    }
    return LIST_USERSPACE(l->head);
}

/**
 * @brief Return the user-space pointer of the node immediately following @p prev.
 *
 * @param prev User-space pointer of the current node during list traversal.
 * @return User-space pointer of the next node, or NULL if @p prev is NULL or at tail.
 */
void *list_next(void *prev)
{
    list_node *p = LIST_HEADER(prev);
    if (p == NULL || p->next == NULL) {
        return NULL;
    }
    return LIST_USERSPACE(p->next);
}

/********************************************************************
 * merge sort routines
 ********************************************************************/
static void split_list(list_node *source, list_node **front_ref, list_node **back_ref)
{
    list_node *slow;
    list_node *fast;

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
}

void list_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    list_freenode(ptr);
}

static list_node *merge_sorted(list_node *a, list_node *a_tail,
                               list_node *b, list_node *b_tail,
                               list_node **tail_ref, list_cmp cmp, void *user_ctx)
{
    list_node dummy;
    list_node *tail;

    dummy.next = NULL;
    tail = &dummy;

    while (a != NULL && b != NULL) {
        if (cmp(LIST_USERSPACE(a), LIST_USERSPACE(b), user_ctx) <= 0) {
            tail->next = a;
            a = a->next;
        } else {
            tail->next = b;
            b = b->next;
        }
        tail = tail->next;
    }

    if (a != NULL) {
        tail->next = a;
        if (tail_ref != NULL) {
            *tail_ref = a_tail;
        }
    } else {
        tail->next = b;
        if (tail_ref != NULL) {
            *tail_ref = b_tail;
        }
    }

    return dummy.next;
}

static void merge_sort_nodes(list_node **head_ref, list_node **tail_ref,
                             list_cmp cmp, void *user_ctx)
{
    list_node *head;
    list_node *a;
    list_node *a_tail;
    list_node *b;
    list_node *b_tail;

    head = *head_ref;
    if (head == NULL || head->next == NULL) {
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
 * @brief Sort the list in place using stable O(n log n) merge sort.
 *
 * @param l        Target list container.
 * @param cmp      Comparator callback ordering pairs of user-space elements.
 * @param user_ctx Opaque caller context pointer forwarded to @p cmp.
 */
void list_sort(list *l, list_cmp cmp, void *user_ctx)
{
    if (l == NULL || cmp == NULL || l->size < 2) {
        return;
    }
    merge_sort_nodes(&l->head, &l->tail, cmp, user_ctx);
}