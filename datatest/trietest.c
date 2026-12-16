#include "config.h"

typedef struct route_entry {
    int handler_id;
    const char *method;
} route_entry;

static void print_route(FILE *fp, const void *data)
{
    const route_entry *r = (const route_entry *)data;
    fprintf(fp, "handler=%d [%s]", r->handler_id, r->method);
}

static int visit_route(void *data, void *user_ctx)
{
    char key_buf[128];
    const route_entry *r = (const route_entry *)data;
    (void)user_ctx;

    trie_get_key(data, key_buf, sizeof(key_buf));
    printf("  %-22s -> handler=%d (%s)\n", key_buf, r->handler_id, r->method);
    return 0;
}

int trie_test(void)
{
    trie *routes;
    route_entry *entry;
    route_entry *best;
    size_t match_len;
    char key_buf[128];

    routes = trie_init();
    if (routes == NULL) {
        return 1;
    }

    /* Allocate intrusive nodes in a single calloc and insert */
    entry = (route_entry *)trie_newnode(sizeof(route_entry));
    entry->handler_id = 100;
    entry->method = "GET";
    trie_insert(routes, "/api", entry);

    entry = (route_entry *)trie_newnode(sizeof(route_entry));
    entry->handler_id = 101;
    entry->method = "GET";
    trie_insert(routes, "/api/v1/users", entry);

    entry = (route_entry *)trie_newnode(sizeof(route_entry));
    entry->handler_id = 102;
    entry->method = "POST";
    trie_insert(routes, "/api/v1/users/login", entry);

    entry = (route_entry *)trie_newnode(sizeof(route_entry));
    entry->handler_id = 200;
    entry->method = "GET";
    trie_insert(routes, "/static/logo.png", entry);

    printf("--- Trie Structure (size=%lu, max_depth=%lu) ---\n",
           (unsigned long)trie_size(routes),
           (unsigned long)trie_max_depth(routes));
    trie_dump(routes, stdout, print_route);

    /* Lexicographical linked-list style walk */
    printf("\n--- Sorted Lexicographical Walk ---\n");
    for (entry = (route_entry *)trie_getfirst(routes);
         entry != NULL;
         entry = (route_entry *)trie_getnext(entry)) {
        trie_get_key(entry, key_buf, sizeof(key_buf));
        printf("  %s -> %d\n", key_buf, entry->handler_id);
    }

    /* Prefix-scoped iteration */
    printf("\n--- Prefix '/api/v1' Matches (%lu) ---\n",
           (unsigned long)trie_count_prefix(routes, "/api/v1"));
    trie_prefix_foreach(routes, "/api/v1", visit_route, NULL);

    /* Longest-prefix routing match */
    best = (route_entry *)trie_longest_prefix(routes, "/api/v1/users/42/profile", &match_len);
    if (best != NULL) {
        trie_get_key(best, key_buf, sizeof(key_buf));
        printf("\nLongest prefix match: '%s' (len=%lu, handler=%d)\n",
               key_buf, (unsigned long)match_len, best->handler_id);
    }

    /* Delete a single key and free its intrusive block */
    entry = (route_entry *)trie_delete(routes, "/api/v1/users");
    if (entry != NULL) {
        trie_freenode(entry);
    }

    /* Clear all remaining nodes and destroy trie */
    trie_kill(routes, trie_freenode);
    return 0;
}