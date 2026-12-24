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
 * @file sample_dgmem.c
 * @brief Beginner walkthrough and benchmark for the @c dgmem module.
 *
 * Demonstrates:
 *  1. Cross-platform physical/commit RAM inspection via dg_mem_get_info(),
 *     dg_mem_page_size(), dg_mem_total_phys64(), dg_mem_avail_phys64(),
 *     dg_mem_total_phys(), and dg_mem_avail_phys().
 *  2. Simulated Swiss-cheese heap fragmentation followed by OS heap
 *     compaction and working-set trimming via dg_mem_compact_heap() and
 *     dg_defrag(0, 0, 0).
 *  3. Controlled, OOM-safe page-scrub defragmentation via dg_defrag() with
 *     explicit RAM bounds, automatic RAM discovery, and argument validation.
 *  4. Throughput benchmarks for memory info queries, heap compaction, and
 *     page-scrub defragmentation.
 */

#include "libdglib.h"
#include "dgmem.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DGMEM_MIB ((double)(1024.0 * 1024.0))
#define DGMEM_GIB ((double)(1024.0 * 1024.0 * 1024.0))

static double bytes_to_mib(dg_mem_u64 bytes)
{
    return (double)bytes / DGMEM_MIB;
}

static double bytes_to_gib(dg_mem_u64 bytes)
{
    return (double)bytes / DGMEM_GIB;
}

/* =========================================================================
 * Part 1: Host Physical / Commit Memory & OS Page Size Inspection
 * ========================================================================= */
static int dgmem_part1_query(void)
{
    dg_mem_info info;
    size_t page_sz;
    dg_mem_u64 tot64;
    dg_mem_u64 av64;
    size_t tot_sz;
    size_t av_sz;
    int rc;
    int ok;

    printf("=== Part 1: Host Physical Memory & OS Page Size Query ===\n");
    ok = 1;

    if (dg_mem_get_info(NULL) != DG_MEM_ERR_INVALID) {
        ok = 0;
    }

    page_sz = dg_mem_page_size();
    rc = dg_mem_get_info(&info);
    if (rc != DG_MEM_OK || info.total_phys == 0 || page_sz == 0) {
        printf("ERROR: dg_mem_get_info() failed (rc=%d)\n", rc);
        return -1;
    }

    tot64  = dg_mem_total_phys64();
    av64   = dg_mem_avail_phys64();
    tot_sz = dg_mem_total_phys();
    av_sz  = dg_mem_avail_phys();

    if (tot64 != info.total_phys || tot_sz == 0 || av64 == 0 || av_sz == 0) {
        ok = 0;
    }

    printf("  OS Page Size       : %lu bytes\n", (unsigned long)page_sz);
    printf("  Total Physical RAM : %8.2f MiB (%.2f GiB)\n",
           bytes_to_mib(info.total_phys), bytes_to_gib(info.total_phys));
    printf("  Avail Physical RAM : %8.2f MiB (%.2f GiB)\n",
           bytes_to_mib(info.avail_phys), bytes_to_gib(info.avail_phys));
    if (info.total_commit > 0) {
        printf("  Commit Limit       : %8.2f MiB (Avail: %.2f MiB)\n",
               bytes_to_mib(info.total_commit), bytes_to_mib(info.avail_commit));
    }
    printf("  Memory Load        : %u%%\n", info.load_pct);
    printf("  Scalar Wrappers    : total64=%.2f GiB, avail64=%.2f GiB, size_t=%lu-bit\n",
           bytes_to_gib(tot64), bytes_to_gib(av64), (unsigned long)(sizeof(size_t) * 8));

    printf("Memory query verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Simulated Heap Fragmentation & OS Heap Compaction
 * ========================================================================= */
static int dgmem_part2_heap_compact(void)
{
    enum { NBLKS = 2000 };
    void *ptrs[NBLKS];
    size_t i;
    size_t total_alloc;
    dg_mem_u64 av_before;
    dg_mem_u64 av_after;
    dg_dt_u64 t0;
    double ms_compact;
    int rc1;
    int rc2;
    int ok;

    printf("\n=== Part 2: Simulated Heap Fragmentation & Compaction ===\n");
    ok = 1;
    total_alloc = 0;

    /* Allocate 2,000 variable-sized blocks (1 KiB..16 KiB) and touch each page */
    for (i = 0; i < (size_t)NBLKS; i++) {
        size_t sz;
        sz = (size_t)(1024UL + ((i * 997UL) % 15360UL));
        ptrs[i] = malloc(sz);
        if (ptrs[i] != NULL) {
            memset(ptrs[i], (int)(i & 0xFFU), sz);
            total_alloc += sz;
        }
    }

    /* Create Swiss-cheese fragmentation: free odd slots first, then even slots */
    for (i = 1; i < (size_t)NBLKS; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }
    av_before = dg_mem_avail_phys64();
    for (i = 0; i < (size_t)NBLKS; i += 2) {
        free(ptrs[i]);
        ptrs[i] = NULL;
    }

    t0 = dg_dt_tick_us64();
    rc1 = dg_mem_compact_heap();
    rc2 = dg_defrag(0, 0, 0); /* 0 bytes = compact/trim fast path */
    ms_compact = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    av_after = dg_mem_avail_phys64();

    if (rc1 != DG_MEM_OK || rc2 != DG_MEM_OK) {
        ok = 0;
    }

    printf("  Churned %d mixed blocks (%.2f MiB total), freed in alternating passes\n",
           NBLKS, (double)total_alloc / DGMEM_MIB);
    printf("  dg_mem_compact_heap() + dg_defrag(0,0,0): rc=%d/%d in %.3f ms\n",
           rc1, rc2, ms_compact);
    printf("  Host avail RAM: %.2f MiB -> %.2f MiB\n",
           bytes_to_mib(av_before), bytes_to_mib(av_after));

    printf("Heap compaction verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Controlled OOM-Safe Memory Defragmentation (dg_defrag)
 * ========================================================================= */
static int dgmem_part3_defrag(void)
{
    size_t cur_avail;
    size_t max_avail;
    size_t scrub_16m;
    size_t scrub_8m;
    dg_dt_u64 t0;
    double ms_explicit;
    double ms_auto;
    int rc_bad;
    int rc_exp;
    int rc_auto;
    int ok;

    printf("\n=== Part 3: Controlled OOM-Safe Defragmentation (dg_defrag) ===\n");
    ok = 1;

    /* Invalid guard: cur_avail > max_avail must return DG_MEM_ERR_INVALID */
    rc_bad = dg_defrag(4096, 8192, 4096);
    printf("  Guard check dg_defrag(4096, cur=8192 > max=4096) -> rc=%d (expected %d)\n",
           rc_bad, DG_MEM_ERR_INVALID);
    if (rc_bad != DG_MEM_ERR_INVALID) {
        ok = 0;
    }

    cur_avail = dg_mem_avail_phys();
    max_avail = dg_mem_total_phys();
    scrub_16m = (size_t)(16UL * 1024UL * 1024UL);
    scrub_8m  = (size_t)(8UL  * 1024UL * 1024UL);

    /* Explicit RAM bounds */
    t0 = dg_dt_tick_us64();
    rc_exp = dg_defrag(scrub_16m, cur_avail, max_avail);
    ms_explicit = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    printf("  dg_defrag(16 MiB, explicit avail/max) -> rc=%d in %.3f ms\n",
           rc_exp, ms_explicit);
    if (rc_exp != DG_MEM_OK) {
        ok = 0;
    }

    /* Auto-query host RAM (cur_avail=0, max_avail=0) */
    t0 = dg_dt_tick_us64();
    rc_auto = dg_defrag(scrub_8m, 0, 0);
    ms_auto = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    printf("  dg_defrag( 8 MiB, auto-query 0, 0)    -> rc=%d in %.3f ms\n",
           rc_auto, ms_auto);
    if (rc_auto != DG_MEM_OK) {
        ok = 0;
    }

    printf("  Avail RAM after defrag: %.2f MiB\n",
           bytes_to_mib(dg_mem_avail_phys64()));

    printf("Defrag verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 4: Throughput Benchmark
 * ========================================================================= */
static int dgmem_part4_benchmark(void)
{
    unsigned long i;
    dg_mem_info info;
    dg_dt_u64 t0;
    double ms_info;
    double ms_compact;
    double ms_scrub;
    dg_mem_u64 sink;
    size_t scrub_32m;

    printf("\n=== Part 4: Throughput Benchmark ===\n");
    sink = 0;

    /* 1. 1,000x dg_mem_get_info() */
    t0 = dg_dt_tick_us64();
    for (i = 0; i < 1000UL; i++) {
        if (dg_mem_get_info(&info) == DG_MEM_OK) {
            sink += info.avail_phys;
        }
    }
    ms_info = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 2. 50x dg_mem_compact_heap() */
    t0 = dg_dt_tick_us64();
    for (i = 0; i < 50UL; i++) {
        (void)dg_mem_compact_heap();
    }
    ms_compact = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 3. 32 MiB controlled page-scrub defrag */
    scrub_32m = (size_t)(32UL * 1024UL * 1024UL);
    t0 = dg_dt_tick_us64();
    (void)dg_defrag(scrub_32m, 0, 0);
    ms_scrub = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  1. dg_mem_get_info()     (1000x) : %7.3f ms | %9.0f calls/s (sink=%lu)\n",
           ms_info,
           (ms_info > 0.0) ? (1000.0 * 1000.0 / ms_info) : 0.0,
           (unsigned long)(sink & 0xFFFFUL));
    printf("  2. dg_mem_compact_heap() (  50x) : %7.3f ms | %9.0f calls/s\n",
           ms_compact,
           (ms_compact > 0.0) ? (50.0 * 1000.0 / ms_compact) : 0.0);
    printf("  3. dg_defrag(32 MiB)     (   1x) : %7.3f ms | %7.1f MiB/s\n",
           ms_scrub,
           (ms_scrub > 0.0) ? (32.0 * 1000.0 / ms_scrub) : 0.0);

    return 0;
}

int dgmem_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (dgmem_part1_query() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgmem_part2_heap_compact() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgmem_part3_defrag() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgmem_part4_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] dgmem_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dgmem_test(argc, argv);
}
#endif
