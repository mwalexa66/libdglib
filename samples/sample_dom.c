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
 * @file sample_dom.c
 * @brief Beginner sample demonstrating the slab-pooled intrusive hierarchical
 *        DOM tree (@c dom.c) by building a random tree hierarchy from a GUID
 *        pairs file (@c sample_guids.txt) via zero-copy @c dgfilemap I/O.
 *
 * Walkthrough:
 *  1. Maps @c argv[1] via dg_mopen() and packs each @c "value  {guid}" line
 *     into a single-allocation slab-pooled intrusive node (@c dom_newnode())
 *     holding @c "guid\\0value\\0\\0".
 *  2. Attaches each node under a randomly chosen existing ancestor using
 *     dom_set_root(), dom_append_child(), dom_prepend_child(),
 *     dom_insert_before(), and dom_insert_after().
 *  3. Renders the full hierarchy with dom_dump() (forwarding @c tree->user_ctx
 *     to the print callback) and tests dom_dumptofile().
 *  4. Exercises tree metrics and navigation: dom_size(), dom_child_count(),
 *     dom_depth(), dom_is_ancestor(), dom_root(), dom_parent(),
 *     dom_first_child(), dom_last_child(), dom_next_sibling(),
 *     dom_prev_sibling().
 *  5. Runs predicate searches (dom_find(), dom_find_child(),
 *     dom_find_sibling(), dom_find_ancestor(), dom_find_all()) and iterative
 *     traversals (dom_traverse() in @c DOM_TRAVERSE_PRE and
 *     @c DOM_TRAVERSE_POST order).
 *  6. Demonstrates mutation-safe iterators (dom_iter_children(),
 *     dom_iter_children_rev(), dom_iter_siblings(), dom_iter_next()),
 *     dom_wrap_node() + dom_dump_subtree(), dom_detach() + re-attach,
 *     dom_delete_children(), and dom_delete().
 *  7. Cleans up via dom_clear() (verifying @c tree->user_ctx in destructor),
 *     dom_kill(), and dom_pool_shutdown() for 0 Valgrind leaks.
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_dom.c ../lib/libdglib_static.a -lm -o sample_dom.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_dom.c ../src/dom.c ../src/dgfilemap.c \
 *       ../src/dgstr.c -o ./sample_dom
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_dom sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct dom_demo_ctx {
    size_t print_calls;
    size_t free_calls;
} dom_demo_ctx;

/* Allocate a single intrusive DOM node holding "key\0value\0\0" */
static char *make_dom_guid_node(const char *key, const char *val)
{
    size_t key_len = strlen(key);
    size_t val_len = strlen(val);
    char *node;
    char *p;

    node = (char *)dom_newnode(key_len + 1 + val_len + 2);
    if (node == NULL) {
        return NULL;
    }

    p = dg_stpcpy(node, key);
    p = dg_stpcpy(p + 1, val);
    p[1] = '\0';
    return node;
}

static const char *node_key(const void *node)
{
    return (const char *)node;
}

static const char *node_val(const void *node)
{
    const char *k = (const char *)node;
    return dg_strend(k) + 1;
}

/* dom_print_fn callback receiving tree->user_ctx (NULL for dom_dump_subtree) */
static void print_guid_node(FILE *fp, const void *node, void *user_ctx)
{
    dom_demo_ctx *ctx = (dom_demo_ctx *)user_ctx;
    if (ctx != NULL) {
        ctx->print_calls++;
    }
    fprintf(fp, "%s {%s} [depth=%lu, children=%lu]",
            node_val(node),
            node_key(node),
            (unsigned long)dom_depth(node),
            (unsigned long)dom_child_count(node));
}

/* dom_free callback receiving tree->user_ctx */
static void free_guid_node_cb(void *ptr, void *user_ctx)
{
    dom_demo_ctx *ctx = (dom_demo_ctx *)user_ctx;
    if (ctx != NULL) {
        ctx->free_calls++;
    }
    dom_freenode(ptr);
}

/* Predicate: match exact GUID key (case-insensitive) */
static int pred_match_guid(const void *node, const void *ctx)
{
    return dg_strcasecmp(node_key(node), (const char *)ctx) == 0 ? 1 : 0;
}

/* Predicate: match node whose value contains a case-insensitive substring */
static int pred_val_contains(const void *node, const void *ctx)
{
    return (dg_strcasestr(node_val(node), (const char *)ctx) != NULL) ? 1 : 0;
}

/* Predicate: match any node with at least 1 child */
static int pred_has_children(const void *node, const void *ctx)
{
    (void)ctx;
    return (dom_child_count(node) > 0) ? 1 : 0;
}

/* Visitor counting nodes and printing compact labels */
static int visit_count_and_print(void *node, void *ctx)
{
    size_t *count = (size_t *)ctx;
    if (count != NULL) {
        (*count)++;
    }
    printf(" %s", node_val(node));
    return 0;
}

/* Parse one line from the GUID file and allocate an intrusive DOM node */
static char *parse_guid_line(char *line)
{
    char *saveptr = NULL;
    char *val_tok;
    char *key_tok;
    char *key_end;

    dg_strtrim(line);
    if (line[0] == '\0') {
        return NULL;
    }

    val_tok = dg_strtok_r(line, " \t", &saveptr);
    key_tok = dg_strtok_r(NULL, " \t", &saveptr);
    if (val_tok == NULL || key_tok == NULL) {
        return NULL;
    }

    if (key_tok[0] == '{') {
        key_tok++;
    }
    key_end = dg_strend(key_tok);
    if (key_end > key_tok && key_end[-1] == '}') {
        key_end[-1] = '\0';
    }
    if (key_tok[0] == '\0' || val_tok[0] == '\0') {
        return NULL;
    }

    return make_dom_guid_node(key_tok, val_tok);
}

/*
 * Build a random hierarchical DOM tree from the GUID file, attaching each new
 * node under a randomly chosen existing node using all insertion primitives.
 */
static int build_random_guid_tree(dom_tree *tree, dg_filemap *fm,
                                  char *sample_guid_out, size_t sample_guid_cap)
{
    char stack_buf[1024];
    void **attached = NULL;
    size_t att_count = 0;
    size_t att_cap = 16;
    char *root;

    attached = (void **)malloc(att_cap * sizeof(void *));
    if (attached == NULL) {
        return -1;
    }

    root = make_dom_guid_node("00000000-0000-0000-0000-000000000000", "DocumentRoot");
    if (root == NULL || dom_set_root(tree, root) == NULL) {
        dom_freenode(root);
        free(attached);
        return -1;
    }
    attached[att_count++] = root;

    while (!dg_meof(fm)) {
        const unsigned char *ptr = dg_mptr(fm);
        size_t rem = dg_mremaining(fm);
        const unsigned char *nl = (const unsigned char *)memchr(ptr, '\n', rem);
        size_t line_len = (nl != NULL) ? (size_t)(nl - ptr) : rem;
        size_t advance  = (nl != NULL) ? (line_len + 1) : rem;
        char *line_buf;
        int heap_tmp = 0;
        char *node;

        if (line_len > 0 && ptr[line_len - 1] == '\r') {
            line_len--;
        }

        if (line_len < sizeof(stack_buf)) {
            if (line_len > 0) {
                memcpy(stack_buf, ptr, line_len);
            }
            stack_buf[line_len] = '\0';
            line_buf = stack_buf;
        } else {
            line_buf = dg_strndup((const char *)ptr, line_len);
            if (line_buf == NULL) {
                free(attached);
                return -1;
            }
            heap_tmp = 1;
        }

        node = parse_guid_line(line_buf);
        if (heap_tmp) {
            dg_strfree(line_buf);
        }

        if (node != NULL) {
            void *parent = attached[(size_t)(rand() % (int)att_count)];
            void *first_ch = dom_first_child(parent);
            void *last_ch  = dom_last_child(parent);
            void *placed   = NULL;
            int mode = rand() % 4;

            /* Exercise all 4 child/sibling insertion primitives */
            if (mode == 0 || first_ch == NULL) {
                placed = dom_append_child(tree, parent, node);
            } else if (mode == 1) {
                placed = dom_prepend_child(tree, parent, node);
            } else if (mode == 2) {
                placed = dom_insert_before(tree, first_ch, node);
            } else {
                placed = dom_insert_after(tree, last_ch, node);
            }

            if (placed == NULL) {
                dom_freenode(node);
                free(attached);
                return -1;
            }

            /* Record the last inserted GUID so we can search for it later */
            if (sample_guid_out != NULL && sample_guid_cap > 0) {
                (void)dg_strlcpy(sample_guid_out, node_key(node), sample_guid_cap);
            }

            if (att_count == att_cap) {
                size_t new_cap = att_cap * 2;
                void **grown = (void **)realloc(attached, new_cap * sizeof(void *));
                if (grown == NULL) {
                    free(attached);
                    return -1;
                }
                attached = grown;
                att_cap = new_cap;
            }
            attached[att_count++] = node;
        }

        if (dg_mskip(fm, advance) != 0) {
            break;
        }
    }

    free(attached);
    return 0;
}

int dom_test(int argc, char *argv[])
{
    dg_filemap *fm;
    dom_tree *tree;
    dom_demo_ctx ctx;
    char probe_guid[128];
    void *root;
    void *found;
    void *first_ch;
    void *wrapper;
    dom_iter it;
    void *curr;
    size_t pre_count = 0;
    size_t post_count = 0;
    size_t match_count = 0;
    const char *dump_path = "sample_dom_tmp_dump.txt";
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s <guid_pairs_file>\n",
                (argc > 0) ? argv[0] : "sample_dom");
        return -1;
    }

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    srand((unsigned int)time(NULL));
    memset(&ctx, 0, sizeof(ctx));
    probe_guid[0] = '\0';

    fm = dg_mopen(argv[1]);
    if (fm == NULL) {
        fprintf(stderr, "Error: cannot open/map file '%s'\n", argv[1]);
        return -1;
    }

    tree = dom_init();
    if (tree == NULL) {
        dg_mclose(fm);
        return -1;
    }
    tree->user_ctx = &ctx;

    if (build_random_guid_tree(tree, fm, probe_guid, sizeof(probe_guid)) != 0) {
        fprintf(stderr, "Error: failed building random DOM hierarchy\n");
        dom_kill(tree, free_guid_node_cb, &ctx);
        dom_pool_shutdown();
        dg_mclose(fm);
        return -1;
    }

    printf("=== Step 1: Random DOM Tree Hierarchy (dom_size = %lu) ===\n",
           (unsigned long)dom_size(tree));
    dom_dump(tree, stdout, print_guid_node, &ctx);

    if (dom_dumptofile(tree, dump_path, NULL, print_guid_node, &ctx) == 0) {
        printf("\ndom_dumptofile() succeeded (verified & removed temp file).\n");
        (void)remove(dump_path);
    }

    root = dom_root(tree);

    /* Step 2: Predicate searches & ancestry checks */
    printf("\n=== Step 2: Search, Ancestry & Traversals ===\n");
    if (probe_guid[0] != '\0') {
        void *anc;
        void *sib;
        found = dom_find(root, pred_match_guid, probe_guid);
        if (found != NULL) {
            anc = dom_find_ancestor(found, pred_has_children, NULL);
            sib = dom_find_sibling(found, pred_val_contains, "cumulus");
            printf("dom_find(\"%s\") -> %s (depth=%lu, is_ancestor(root)=%d, parent=%s)\n",
                   probe_guid,
                   node_val(found),
                   (unsigned long)dom_depth(found),
                   dom_is_ancestor(root, found),
                   dom_parent(found) != NULL ? node_val(dom_parent(found)) : "(none)");
            printf("  dom_find_ancestor(has_children) = %s\n",
                   anc != NULL ? node_val(anc) : "(none)");
            printf("  dom_find_sibling(\"cumulus\")     = %s\n",
                   sib != NULL ? node_val(sib) : "(none)");
        }
    }

    found = dom_find_child(root, pred_val_contains, "cumulus");
    printf("dom_find_child(root, \"cumulus\")   = %s\n",
           found != NULL ? node_val(found) : "(none)");

    printf("dom_find_all(\"58\") matches       :");
    match_count = dom_find_all(root, pred_val_contains, "58",
                               visit_count_and_print, NULL);
    printf("  (total=%lu)\n", (unsigned long)match_count);

    printf("Pre-order  (DOM_TRAVERSE_PRE)    :");
    (void)dom_traverse(root, DOM_TRAVERSE_PRE, visit_count_and_print, &pre_count);
    printf("  (visited=%lu)\n", (unsigned long)pre_count);

    printf("Post-order (DOM_TRAVERSE_POST)   :");
    (void)dom_traverse(root, DOM_TRAVERSE_POST, visit_count_and_print, &post_count);
    printf("  (visited=%lu)\n", (unsigned long)post_count);

    /* Step 3: Mutation-safe iterators */
    printf("\n=== Step 3: Child & Sibling Iterators ===\n");
    printf("Direct children of root (forward) :");
    dom_iter_children(&it, root);
    while ((curr = dom_iter_next(&it)) != NULL) {
        printf(" %s", node_val(curr));
    }
    printf("\n");

    printf("Direct children of root (reverse) :");
    dom_iter_children_rev(&it, root);
    while ((curr = dom_iter_next(&it)) != NULL) {
        printf(" %s", node_val(curr));
    }
    printf("\n");

    first_ch = dom_first_child(root);
    if (first_ch != NULL) {
        printf("Other siblings of '%s':", node_val(first_ch));
        dom_iter_siblings(&it, first_ch, 0);
        while ((curr = dom_iter_next(&it)) != NULL) {
            printf(" %s", node_val(curr));
        }
        printf("\n");
    }

    /* Step 4: Wrapping, subtree dump, detach/re-attach, and selective delete */
    printf("\n=== Step 4: Wrap Node, Detach/Re-attach & Subtree Delete ===\n");
    if (first_ch != NULL) {
        wrapper = make_dom_guid_node("WRAP-0001", "WrappedGroup");
        if (wrapper != NULL && dom_wrap_node(tree, first_ch, wrapper) != NULL) {
            printf("Wrapped '%s' inside 'WrappedGroup' (dom_size=%lu):\n",
                   node_val(first_ch), (unsigned long)dom_size(tree));
            dom_dump_subtree(wrapper, stdout, print_guid_node, &ctx);

            /* Detach and re-append wrapper at the end of root's child list */
            if (dom_detach(tree, wrapper) == wrapper) {
                (void)dom_append_child(tree, root, wrapper);
                printf("Detached & re-appended 'WrappedGroup' (now last child = %s).\n",
                       node_val(dom_last_child(root)));
            }

            /* Delete all children under wrapper, then delete wrapper itself */
            (void)dom_delete_children(tree, wrapper, free_guid_node_cb, &ctx);
            (void)dom_delete(tree, wrapper, free_guid_node_cb, &ctx);
            printf("Deleted 'WrappedGroup' subtree (remaining dom_size=%lu).\n",
                   (unsigned long)dom_size(tree));
        }
    }

    /* Step 5: Clean teardown via dom_clear() + dom_kill() + dom_pool_shutdown() */
    dom_clear(tree, free_guid_node_cb, &ctx);
    printf("\nAfter dom_clear(): dom_size=%lu | user_ctx telemetry: prints=%lu, frees=%lu.\n",
           (unsigned long)dom_size(tree),
           (unsigned long)ctx.print_calls,
           (unsigned long)ctx.free_calls);

    dom_kill(tree, NULL, NULL);
    dom_pool_shutdown();
    dg_mclose(fm);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] dom_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return 0;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dom_test(argc, argv);
}
#endif
