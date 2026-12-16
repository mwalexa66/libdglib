/*
 * Strict ANSI C89 unit and Valgrind test suite for dgmem.h / dgmem.c.
 */
#include "libdglib.h"
#include "dgmem.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_pass++; \
    } else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

static void test_memory_queries(void)
{
    size_t ps;
    dg_mem_info info;
    dg_mem_u64 avail64;
    dg_mem_u64 total64;
    size_t avail_sz;
    size_t total_sz;

    ps = dg_mem_page_size();
    CHECK(ps >= 512 && (ps & (ps - 1)) == 0, "page size is power of two >= 512");

    CHECK(dg_mem_get_info(NULL) == DG_MEM_ERR_INVALID, "get_info(NULL) returns INVALID");
    CHECK(dg_mem_get_info(&info) == DG_MEM_OK, "get_info(&info) succeeds");
    CHECK(info.page_size == ps, "info.page_size matches dg_mem_page_size()");
    CHECK(info.total_phys > 0, "total_phys > 0");
    CHECK(info.avail_phys > 0 && info.avail_phys <= info.total_phys,
          "0 < avail_phys <= total_phys");
    CHECK(info.load_pct <= 100, "load_pct in [0..100]");

    avail64  = dg_mem_avail_phys64();
    total64  = dg_mem_total_phys64();
    avail_sz = dg_mem_avail_phys();
    total_sz = dg_mem_total_phys();

    CHECK(total64 == info.total_phys && total64 > 0, "total_phys64 consistent");
    CHECK(avail64 > 0 && avail64 <= total64, "avail_phys64 in (0, total_phys64]");
    CHECK(total_sz > 0 && avail_sz > 0 && avail_sz <= total_sz,
          "size_t avail_phys & total_phys valid");

    printf("Host RAM: total=%.1f MiB, avail=%.1f MiB, page=%lu B, load=%u%%\n",
           (double)total64 / (1024.0 * 1024.0),
           (double)avail64 / (1024.0 * 1024.0),
           (unsigned long)ps,
           info.load_pct);
}

static void test_heap_compact_and_defrag(void)
{
    size_t cur_avail;
    size_t max_avail;
    void *ptrs[256];
    int i;

    /* Fragment the heap briefly then release and compact */
    for (i = 0; i < 256; i++) {
        ptrs[i] = malloc((size_t)((i + 1) * 128));
        if (ptrs[i] != NULL) {
            memset(ptrs[i], i & 0xFF, (size_t)((i + 1) * 128));
        }
    }
    for (i = 0; i < 256; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }
    for (i = 1; i < 256; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }

    CHECK(dg_mem_compact_heap() == DG_MEM_OK, "dg_mem_compact_heap() succeeds");
    CHECK(dg_defrag(0, 0, 0) == DG_MEM_OK, "dg_defrag(0, 0, 0) compact-only mode succeeds");
    CHECK(dg_defrag(1024 * 1024, 200, 100) == DG_MEM_ERR_INVALID,
          "dg_defrag rejects cur_avail > max_avail");

    /* Auto-query physical memory + 4 MiB scrub */
    CHECK(dg_defrag((size_t)(4UL * 1024UL * 1024UL), 0, 0) == DG_MEM_OK,
          "dg_defrag 4 MiB with auto-queried RAM");

    /* Explicit cur_avail / max_avail + multi-chunk 8 MiB scrub */
    cur_avail = dg_mem_avail_phys();
    max_avail = dg_mem_total_phys();
    CHECK(dg_defrag((size_t)(8UL * 1024UL * 1024UL), cur_avail, max_avail) == DG_MEM_OK,
          "dg_defrag 8 MiB multi-chunk scrub with explicit cur/max");

    /* Sub-page request rounds safely to 1 page */
    CHECK(dg_defrag(256, cur_avail, max_avail) == DG_MEM_OK,
          "dg_defrag sub-page request succeeds");

    /* Low headroom (< 4 MiB) skips scrub safely and still returns OK */
    CHECK(dg_defrag((size_t)(1024UL * 1024UL),
                    (size_t)(1024UL * 1024UL),
                    (size_t)(16UL * 1024UL * 1024UL)) == DG_MEM_OK,
          "dg_defrag low-headroom guardrail safe");
}

int main(void)
{
    test_memory_queries();
    test_heap_compact_and_defrag();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
