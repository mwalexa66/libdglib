#include "config.h"

static char *dup_cstr(const char *s)
{
    size_t len;
    char *copy;

    len = strlen(s) + 1;
    copy = (char *)malloc(len);
    if (copy != NULL) {
        memcpy(copy, s, len);
    }
    return copy;
}

static void on_cache_evict(void *key, void *value, void *user_ctx)
{
    (void)user_ctx;
    printf("  [EVICT] %s => %s\n", (const char *)key, (const char *)value);
}

static int print_entry(void *key, void *value, size_t hits, void *user_ctx)
{
    (void)user_ctx;
    printf("  %s => %s (hits=%lu)\n",
           (const char *)key, (const char *)value, (unsigned long)hits);
    return 0;
}

int lru_test(void)
{
    lru *dns;
    lru_stats st;
    void *detached_key;
    char *detached_val;

    /* 3-slot DNS host cache with automatic key/value destructors */
    dns = lru_init(3, NULL, NULL, free, free);
    if (dns == NULL) {
        return 1;
    }
    lru_set_evict_cb(dns, on_cache_evict, NULL);

    lru_put(dns, dup_cstr("example.com"), dup_cstr("93.184.216.34"), NULL);
    lru_put(dns, dup_cstr("gnu.org"),     dup_cstr("209.51.188.116"), NULL);
    lru_put(dns, dup_cstr("kernel.org"),  dup_cstr("139.178.84.217"), NULL);

    /* Hit example.com so it becomes MRU; gnu.org becomes the oldest LRU item */
    printf("Lookup example.com: %s\n", (char *)lru_get(dns, "example.com"));
    printf("Lookup missing.org: %s\n",
           lru_get(dns, "missing.org") ? "HIT" : "MISS");

    /* Inserting a 4th host automatically evicts gnu.org and recycles its mpool slot */
    printf("\nInsertingietf.org (triggers LRU eviction):\n");
    lru_put(dns, dup_cstr("ietf.org"), dup_cstr("50.223.129.194"), NULL);

    printf("\nCache order (MRU -> LRU):\n");
    lru_foreach_mru(dns, print_entry, NULL);

    /* Extract kernel.org without freeing its key/value */
    detached_key = NULL;
    detached_val = (char *)lru_extract(dns, "kernel.org", &detached_key);
    if (detached_val != NULL) {
        printf("\nExtracted: %s => %s\n", (char *)detached_key, detached_val);
        free(detached_key);
        free(detached_val);
    }

    lru_get_stats(dns, &st);
    printf("\nStats: size=%lu/%lu, hits=%lu, misses=%lu, evictions=%lu, "
           "hit_rate=%.1f%%, pool_active=%lu/%lu\n",
           (unsigned long)st.size, (unsigned long)st.capacity,
           (unsigned long)st.hits, (unsigned long)st.misses,
           (unsigned long)st.evictions, lru_hit_rate(dns) * 100.0,
           (unsigned long)st.pool_active, (unsigned long)st.pool_capacity);

    /* Bulk reset in O(chunks) keeping mpool slabs warm */
    lru_clear(dns);
    lru_kill(dns);
    return 0;
}