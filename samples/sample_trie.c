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
 * @file sample_trie.c
 * @brief Beginner sample demonstrating the intrusive LCRS prefix tree
 *        (@c trie.c) with GUID-file prefix indexing, longest-prefix URL/binary
 *        routing, lexicographical walkers, and ASCII tree dumping.
 *
 * Walkthrough:
 *  1. **Part 1 (GUID File Prefix Index)**: maps @c argv[1] via dg_mopen(),
 *     normalizes each left-column label to lowercase as the trie key, and
 *     stores the stripped GUID string directly inside a single intrusive
 *     trie_newnode() block.
 *  2. Exercises lookup, key reconstruction, and walkers: trie_size(),
 *     trie_max_depth(), trie_contains(), trie_search(), trie_key_len(),
 *     trie_get_key(), trie_getfirst()/trie_getnext(),
 *     trie_getlast()/trie_getprev(), and trie_traverse() (ASC & DESC).
 *  3. Exercises prefix autocomplete & pruning: trie_has_prefix(),
 *     trie_count_prefix(), trie_prefix_first()/trie_prefix_next(),
 *     trie_prefix_foreach(), trie_upsert(), trie_delete(), trie_remove(),
 *     trie_delete_prefix(), and trie_clear() with @c t->user_ctx telemetry.
 *  4. **Part 2 (URL Longest-Prefix Routing & Binary Keys)**: demonstrates
 *     trie_longest_prefix() for HTTP path routing, trie_insert_mem() /
 *     trie_search_mem() / trie_get_key_mem() / trie_longest_prefix_mem() with
 *     embedded NUL bytes, and ASCII hierarchy rendering via trie_dump().
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_trie.c ../lib/libdglib_static.a -lm -o sample_trie.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_trie.c ../src/trie.c ../src/dgfilemap.c \
 *       ../src/dgstr.c -o ./sample_trie
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_trie sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include "dgstr.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct trie_demo_ctx {
    size_t print_calls;
    size_t free_calls;
} trie_demo_ctx;

/* Print callback for trie_dump() receiving t->user_ctx */
static void print_payload_cb(FILE *fp, const void *data, void *user_ctx)
{
    trie_demo_ctx *ctx = (trie_demo_ctx *)user_ctx;
    if (ctx != NULL) {
        ctx->print_calls++;
    }
    fprintf(fp, "\"%s\"", (const char *)data);
}

/* Destructor callback for trie_clear() / trie_delete_prefix() receiving t->user_ctx */
static void free_payload_cb(void *ptr, void *user_ctx)
{
    trie_demo_ctx *ctx = (trie_demo_ctx *)user_ctx;
    if (ctx != NULL) {
        ctx->free_calls++;
    }
    trie_freenode(ptr);
}

/* Visitor callback for trie_traverse() and trie_prefix_foreach() */
static int visit_print_entry(void *data, void *user_ctx)
{
    size_t *count = (size_t *)user_ctx;
    char key_buf[128];

    (void)trie_get_key(data, key_buf, sizeof(key_buf));
    if (count != NULL) {
        (*count)++;
    }
    printf("  %-22s -> %s\n", key_buf, (const char *)data);
    return 0;
}

/* Allocate an intrusive trie node holding a NUL-terminated string payload */
static char *make_trie_str_node(const char *payload)
{
    size_t len = strlen(payload);
    char *node = (char *)trie_newnode(len + 1);
    if (node != NULL) {
        memcpy(node, payload, len + 1);
    }
    return node;
}

/* Load "label  {GUID}" lines from filemap: lowercased label = key, GUID = payload */
static int load_guid_file(trie *t, dg_filemap *fm,
                          char *first_key_out, size_t first_key_cap)
{
    char stack_buf[1024];

    while (!dg_meof(fm)) {
        const unsigned char *ptr = dg_mptr(fm);
        size_t rem = dg_mremaining(fm);
        const unsigned char *nl = (const unsigned char *)memchr(ptr, '\n', rem);
        size_t line_len = (nl != NULL) ? (size_t)(nl - ptr) : rem;
        size_t advance  = (nl != NULL) ? (line_len + 1) : rem;
        char *line_buf;
        int heap_tmp = 0;
        char *saveptr = NULL;
        char *label_tok;
        char *guid_tok;
        char *guid_end;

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
                return -1;
            }
            heap_tmp = 1;
        }

        dg_strtrim(line_buf);
        label_tok = dg_strtok_r(line_buf, " \t", &saveptr);
        guid_tok  = dg_strtok_r(NULL, " \t", &saveptr);

        if (label_tok != NULL && guid_tok != NULL) {
            dg_strlwr(label_tok);
            if (guid_tok[0] == '{') {
                guid_tok++;
            }
            guid_end = dg_strend(guid_tok);
            if (guid_end > guid_tok && guid_end[-1] == '}') {
                guid_end[-1] = '\0';
            }

            if (label_tok[0] != '\0' && guid_tok[0] != '\0') {
                char *node = make_trie_str_node(guid_tok);
                if (node == NULL) {
                    if (heap_tmp) {
                        dg_strfree(line_buf);
                    }
                    return -1;
                }
                if (trie_insert(t, label_tok, node) == NULL) {
                    trie_freenode(node); /* Duplicate key */
                } else if (first_key_out != NULL && first_key_out[0] == '\0') {
                    (void)dg_strlcpy(first_key_out, label_tok, first_key_cap);
                }
            }
        }

        if (heap_tmp) {
            dg_strfree(line_buf);
        }
        if (dg_mskip(fm, advance) != 0) {
            break;
        }
    }

    return 0;
}

/* Part 1: GUID file prefix indexing, upsert, prefix iteration, and pruning */
static int demo_guid_prefix_index(const char *filename)
{
    dg_filemap *fm;
    trie *t;
    trie_demo_ctx ctx;
    char probe_key[128];
    char key_buf[128];
    void *curr;
    void *found;
    void *old_val = NULL;
    char *updated_node;
    size_t count;
    size_t deleted_prefix;

    memset(&ctx, 0, sizeof(ctx));
    probe_key[0] = '\0';

    fm = dg_mopen(filename);
    if (fm == NULL) {
        fprintf(stderr, "Error: cannot open/map file '%s'\n", filename);
        return -1;
    }

    t = trie_init();
    if (t == NULL) {
        dg_mclose(fm);
        return -1;
    }
    t->user_ctx = &ctx;

    if (load_guid_file(t, fm, probe_key, sizeof(probe_key)) != 0) {
        trie_kill(t, free_payload_cb, &ctx);
        dg_mclose(fm);
        return -1;
    }

    printf("=== Part 1: GUID File Prefix Tree (%s) ===\n", filename);
    printf("Loaded %lu keys (max key depth = %lu bytes, is_empty = %d).\n\n",
           (unsigned long)trie_size(t),
           (unsigned long)trie_max_depth(t),
           trie_is_empty(t));

    /* Ascending walk via trie_getfirst() / trie_getnext() + trie_get_key() */
    printf("Ascending lexicographical walk (trie_getfirst / trie_getnext):\n");
    for (curr = trie_getfirst(t); curr != NULL; curr = trie_getnext(curr)) {
        (void)trie_get_key(curr, key_buf, sizeof(key_buf));
        printf("  %-22s (len=%2lu) -> %s\n",
               key_buf, (unsigned long)trie_key_len(curr), (const char *)curr);
    }

    /* Descending traversal via trie_traverse(TRIE_TRAVERSE_DESC) */
    printf("\nDescending traversal (trie_traverse, TRIE_TRAVERSE_DESC):\n");
    count = 0;
    (void)trie_traverse(t, TRIE_TRAVERSE_DESC, visit_print_entry, &count);

    /* Prefix queries & autocomplete iterator */
    printf("\nPrefix queries for \"_altocumulus58-\":\n");
    printf("  trie_has_prefix   = %d\n", trie_has_prefix(t, "_altocumulus58-"));
    printf("  trie_count_prefix = %lu\n", (unsigned long)trie_count_prefix(t, "_altocumulus58-"));
    printf("  trie_prefix_first / trie_prefix_next:\n");
    for (curr = trie_prefix_first(t, "_altocumulus58-");
         curr != NULL;
         curr = trie_prefix_next(t, "_altocumulus58-", curr)) {
        (void)trie_get_key(curr, key_buf, sizeof(key_buf));
        printf("    match: %s -> %s\n", key_buf, (const char *)curr);
    }

    /* Upsert (replace existing key in place) + direct trie_remove() */
    if (probe_key[0] != '\0') {
        printf("\nUpsert & Delete checks on \"%s\":\n", probe_key);
        printf("  trie_contains = %d, before upsert = %s\n",
               trie_contains(t, probe_key),
               (const char *)trie_search(t, probe_key));

        updated_node = make_trie_str_node("UPDATED-GUID-0000-0000");
        if (updated_node != NULL &&
            trie_upsert(t, probe_key, updated_node, &old_val) != NULL) {
            printf("  after upsert  = %s (displaced = %s)\n",
                   (const char *)trie_search(t, probe_key),
                   (old_val != NULL) ? (const char *)old_val : "(none)");
            trie_freenode(old_val);
        } else {
            trie_freenode(updated_node);
        }

        found = trie_delete(t, probe_key);
        if (found != NULL) {
            printf("  trie_delete() removed \"%s\" -> %s (remaining=%lu)\n",
                   probe_key, (const char *)found, (unsigned long)trie_size(t));
            trie_freenode(found);
        }
    }

    /* Direct pointer unlink via trie_remove() on the last entry */
    found = trie_getlast(t);
    if (found != NULL && trie_remove(t, found) == found) {
        printf("  trie_remove() unlinked last node -> %s (remaining=%lu)\n",
               (const char *)found, (unsigned long)trie_size(t));
        trie_freenode(found);
    }

    /* Bulk prefix prune via trie_delete_prefix() using t->user_ctx */
    deleted_prefix = trie_delete_prefix(t, "_altocumulus58-", free_payload_cb, &ctx);
    printf("  trie_delete_prefix(\"_altocumulus58-\") removed %lu entries (remaining=%lu).\n",
           (unsigned long)deleted_prefix, (unsigned long)trie_size(t));

    trie_clear(t, free_payload_cb, &ctx);
    printf("  user_ctx free_calls = %lu, is_empty = %d.\n\n",
           (unsigned long)ctx.free_calls, trie_is_empty(t));

    trie_kill(t, NULL, NULL);
    dg_mclose(fm);
    return 0;
}

/* Part 2: HTTP longest-prefix router, binary keys with embedded NUL, and ASCII dump */
static int demo_routing_and_binary_keys(void)
{
    static const struct {
        const char *path;
        const char *handler;
    } routes[] = {
        { "/",              "root_handler" },
        { "/api",           "api_fallback" },
        { "/api/v1",        "api_v1_router" },
        { "/api/v1/users",  "users_service" },
        { "/api/v2/health", "health_probe" }
    };
    static const unsigned char bin_k1[4] = { 0x0A, 0x00, 0x01, 0x00 };
    static const unsigned char bin_k2[6] = { 0x0A, 0x00, 0x01, 0x00, 0xFE, 0xFF };
    static const unsigned char bin_q[7]  = { 0x0A, 0x00, 0x01, 0x00, 0x12, 0x34, 0x56 };
    trie *router;
    trie *bin_trie;
    trie_demo_ctx ctx;
    size_t i;
    size_t match_len = 0;
    const char *handler;
    unsigned char raw_key[16];
    size_t raw_len;
    size_t prefixed_count = 0;

    memset(&ctx, 0, sizeof(ctx));

    printf("=== Part 2: Longest-Prefix URL Routing & Binary Embedded-NUL Keys ===\n");
    router = trie_init();
    if (router == NULL) {
        return -1;
    }
    router->user_ctx = &ctx;

    for (i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        char *node = make_trie_str_node(routes[i].handler);
        if (node == NULL || trie_insert(router, routes[i].path, node) == NULL) {
            trie_freenode(node);
            trie_kill(router, trie_freenode_cb, NULL);
            return -1;
        }
    }

    handler = (const char *)trie_longest_prefix(router, "/api/v1/users/42/profile", &match_len);
    printf("Route \"/api/v1/users/42/profile\" -> %s (matched prefix len=%lu)\n",
           (handler != NULL) ? handler : "(none)", (unsigned long)match_len);

    handler = (const char *)trie_longest_prefix(router, "/api/v1/orders/99", &match_len);
    printf("Route \"/api/v1/orders/99\"        -> %s (matched prefix len=%lu)\n",
           (handler != NULL) ? handler : "(none)", (unsigned long)match_len);

    printf("\nAll routes under prefix \"/api\" (trie_prefix_foreach):\n");
    (void)trie_prefix_foreach(router, "/api", visit_print_entry, &prefixed_count);

    printf("\nASCII Trie Dump (trie_dump with user_ctx):\n");
    trie_dump(router, stdout, print_payload_cb, &ctx);
    printf("user_ctx print_calls = %lu.\n\n", (unsigned long)ctx.print_calls);

    trie_kill(router, trie_freenode_cb, NULL);

    /* Binary keys containing embedded 0x00 bytes */
    bin_trie = trie_init();
    if (bin_trie == NULL) {
        return -1;
    }
    (void)trie_insert_mem(bin_trie, bin_k1, sizeof(bin_k1), make_trie_str_node("subnet_10_0_1"));
    (void)trie_insert_mem(bin_trie, bin_k2, sizeof(bin_k2), make_trie_str_node("host_10_0_1_feff"));

    handler = (const char *)trie_longest_prefix_mem(bin_trie, bin_q, sizeof(bin_q), &match_len);
    printf("Binary embedded-NUL longest prefix -> %s (matched %lu bytes, exact contains=%d)\n",
           (handler != NULL) ? handler : "(none)",
           (unsigned long)match_len,
           trie_contains_mem(bin_trie, bin_k1, sizeof(bin_k1)));

    if (handler != NULL) {
        raw_len = trie_get_key_mem(handler, raw_key, sizeof(raw_key));
        printf("Reconstructed binary key (%lu bytes):", (unsigned long)raw_len);
        for (i = 0; i < raw_len && i < sizeof(raw_key); i++) {
            printf(" %02X", (unsigned int)raw_key[i]);
        }
        printf("\n");
    }

    trie_kill(bin_trie, trie_freenode_cb, NULL);
    return 0;
}

int trie_test(int argc, char *argv[])
{
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (argc >= 2 && argv[1] != NULL && argv[1][0] != '\0') {
        if (demo_guid_prefix_index(argv[1]) != 0) {
            rc = -1;
        }
    }
    if (rc == 0 && demo_routing_and_binary_keys() != 0) {
        rc = -1;
    }

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] trie_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return trie_test(argc, argv);
}
#endif
