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
 * @file dgmem.c
 * @brief Cross-platform Windows NT / POSIX physical memory queries, heap
 *        compaction, and OOM-safe memory defragmentation implementation.
 */

#if !defined(_WIN32) && !defined(_WIN64)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  ifndef _DEFAULT_SOURCE
#    define _DEFAULT_SOURCE
#  endif
#  include <unistd.h>
#  include <sys/types.h>
#  include <sys/mman.h>
#  if defined(__APPLE__)
#    include <sys/sysctl.h>
#    include <mach/mach.h>
#    include <malloc/malloc.h>
#  elif defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)
#    include <sys/sysctl.h>
#  endif
#endif

#include "libdglib.h"
#include "dgmem.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

/* Safe chunk size for OS page-scrub pass (4 MiB) */
#define DG_MEM_SCRUB_CHUNK   ((size_t)(4UL * 1024UL * 1024UL))
/* Minimum available physical RAM required before performing a scrub pass (4 MiB) */
#define DG_MEM_MIN_HEADROOM  ((size_t)(4UL * 1024UL * 1024UL))
/* Cap scrub virtual address reservation on 32-bit processes (256 MiB) */
#define DG_MEM_32BIT_CAP     ((size_t)(256UL * 1024UL * 1024UL))

static size_t dg_mem_clamp_size_t(dg_mem_u64 val)
{
    if (sizeof(size_t) < 8) {
        dg_mem_u64 max_sz = (dg_mem_u64)((size_t)-1);
        if (val > max_sz) {
            return (size_t)-1;
        }
    }
    return (size_t)val;
}

/****************************************************************************
 * Platform-specific physical memory queries & heap compaction
 ****************************************************************************/
#if defined(_WIN32) || defined(_WIN64)

size_t EXPORT dg_mem_page_size(void)
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return (si.dwPageSize > 0) ? (size_t)si.dwPageSize : (size_t)4096;
}

int EXPORT dg_mem_get_info(dg_mem_info *info)
{
    MEMORYSTATUSEX ms;

    if (info == NULL) {
        return DG_MEM_ERR_INVALID;
    }
    memset(info, 0, sizeof(*info));
    info->page_size = dg_mem_page_size();

    memset(&ms, 0, sizeof(ms));
    ms.dwLength = (DWORD)sizeof(ms);
    if (!GlobalMemoryStatusEx(&ms)) {
        return DG_MEM_ERR_UNSUPPORTED;
    }

    info->total_phys   = (dg_mem_u64)ms.ullTotalPhys;
    info->avail_phys   = (dg_mem_u64)ms.ullAvailPhys;
    info->total_commit = (dg_mem_u64)ms.ullTotalPageFile;
    info->avail_commit = (dg_mem_u64)ms.ullAvailPageFile;
    info->load_pct     = (unsigned int)ms.dwMemoryLoad;
    return DG_MEM_OK;
}

int EXPORT dg_mem_compact_heap(void)
{
    DWORD count;
    DWORD i;
    HANDLE stack_heaps[32];
    HANDLE *heaps = stack_heaps;

    /* Compact all heaps owned by this process (default + CRT heaps) */
    count = GetProcessHeaps(32, stack_heaps);
    if (count > 32) {
        heaps = (HANDLE *)g_dg_alloc.malloc_fn((size_t)count * sizeof(HANDLE));
        if (heaps != NULL) {
            count = GetProcessHeaps(count, heaps);
        } else {
            heaps = stack_heaps;
            count = 32;
        }
    }
    for (i = 0; i < count; i++) {
        if (heaps[i] != NULL) {
            (void)HeapCompact(heaps[i], 0);
        }
    }
    if (heaps != stack_heaps) {
        g_dg_alloc.free_fn(heaps);
    }

    /* Trim process working set back to OS standby/free list */
    (void)SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    return DG_MEM_OK;
}

static void *dg_mem_os_alloc(size_t bytes)
{
    return VirtualAlloc(NULL, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
}

static void dg_mem_os_free(void *ptr, size_t bytes)
{
    (void)bytes;
    if (ptr != NULL) {
        (void)VirtualFree(ptr, 0, MEM_RELEASE);
    }
}

#else /* POSIX: Linux, macOS, BSD */

size_t EXPORT dg_mem_page_size(void)
{
#ifdef _SC_PAGESIZE
    long ps = sysconf(_SC_PAGESIZE);
    if (ps > 0) {
        return (size_t)ps;
    }
#endif
    return (size_t)4096;
}

#if defined(__linux__)
static int dg_parse_meminfo_kb(const char *line, const char *key, dg_mem_u64 *out_kb)
{
    size_t klen = strlen(key);
    const char *p;
    dg_mem_u64 val = 0;
    int got_digit = 0;

    if (strncmp(line, key, klen) != 0) {
        return 0;
    }
    p = line + klen;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    while (*p >= '0' && *p <= '9') {
        val = val * 10 + (dg_mem_u64)(*p - '0');
        got_digit = 1;
        p++;
    }
    if (got_digit) {
        *out_kb = val;
        return 1;
    }
    return 0;
}

static int dg_linux_read_meminfo(dg_mem_info *info)
{
    FILE *fp;
    char line[256];
    dg_mem_u64 mem_total = 0;
    dg_mem_u64 mem_avail = 0;
    dg_mem_u64 mem_free  = 0;
    dg_mem_u64 buffers   = 0;
    dg_mem_u64 cached    = 0;
    dg_mem_u64 swap_total = 0;
    dg_mem_u64 swap_free  = 0;
    int has_total = 0;
    int has_avail = 0;
    int has_free  = 0;

    fp = fopen("/proc/meminfo", "r");
    if (fp == NULL) {
        return 0;
    }
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        if (dg_parse_meminfo_kb(line, "MemTotal:", &mem_total)) {
            has_total = 1;
        } else if (dg_parse_meminfo_kb(line, "MemAvailable:", &mem_avail)) {
            has_avail = 1;
        } else if (dg_parse_meminfo_kb(line, "MemFree:", &mem_free)) {
            has_free = 1;
        } else if (dg_parse_meminfo_kb(line, "Buffers:", &buffers)) {
            /* parsed */
        } else if (dg_parse_meminfo_kb(line, "Cached:", &cached)) {
            /* parsed */
        } else if (dg_parse_meminfo_kb(line, "SwapTotal:", &swap_total)) {
            /* parsed */
        } else if (dg_parse_meminfo_kb(line, "SwapFree:", &swap_free)) {
            /* parsed */
        }
    }
    fclose(fp);

    if (!has_total) {
        return 0;
    }
    info->total_phys = mem_total * (dg_mem_u64)1024;
    if (has_avail) {
        info->avail_phys = mem_avail * (dg_mem_u64)1024;
    } else if (has_free) {
        info->avail_phys = (mem_free + buffers + cached) * (dg_mem_u64)1024;
        if (info->avail_phys > info->total_phys) {
            info->avail_phys = info->total_phys;
        }
    }
    info->total_commit = (mem_total + swap_total) * (dg_mem_u64)1024;
    info->avail_commit = ((has_avail ? mem_avail : mem_free) + swap_free) * (dg_mem_u64)1024;
    return 1;
}
#endif /* __linux__ */

int EXPORT dg_mem_get_info(dg_mem_info *info)
{
    size_t ps;
    int ok = 0;

    if (info == NULL) {
        return DG_MEM_ERR_INVALID;
    }
    memset(info, 0, sizeof(*info));
    ps = dg_mem_page_size();
    info->page_size = ps;

#if defined(__linux__)
    ok = dg_linux_read_meminfo(info);
#elif defined(__APPLE__)
    {
        dg_mem_u64 total_ram = 0;
        size_t sz = sizeof(total_ram);
        if (sysctlbyname("hw.memsize", &total_ram, &sz, NULL, 0) == 0 && total_ram > 0) {
            vm_statistics64_data_t vmstat;
            mach_msg_type_number_t cnt = HOST_VM_INFO64_COUNT;
            info->total_phys = total_ram;
            if (host_statistics64(mach_host_self(), HOST_VM_INFO64,
                                  (host_info64_t)&vmstat, &cnt) == KERN_SUCCESS) {
                dg_mem_u64 avail_pages = (dg_mem_u64)vmstat.free_count +
                                         (dg_mem_u64)vmstat.inactive_count +
                                         (dg_mem_u64)vmstat.purgeable_count;
                info->avail_phys = avail_pages * (dg_mem_u64)ps;
                if (info->avail_phys > info->total_phys) {
                    info->avail_phys = info->total_phys;
                }
            }
            ok = 1;
        }
    }
#endif

    /* Generic POSIX sysconf fallback */
    if (!ok) {
#if defined(_SC_PHYS_PAGES)
        {
            long total_pages = sysconf(_SC_PHYS_PAGES);
            if (total_pages > 0) {
                info->total_phys = (dg_mem_u64)total_pages * (dg_mem_u64)ps;
                ok = 1;
            }
        }
#endif
#if defined(_SC_AVPHYS_PAGES)
        {
            long avail_pages = sysconf(_SC_AVPHYS_PAGES);
            if (avail_pages > 0) {
                info->avail_phys = (dg_mem_u64)avail_pages * (dg_mem_u64)ps;
            }
        }
#endif
    }

    if (!ok) {
        return DG_MEM_ERR_UNSUPPORTED;
    }

    if (info->total_phys > 0 && info->avail_phys <= info->total_phys) {
        dg_mem_u64 used = info->total_phys - info->avail_phys;
        info->load_pct = (unsigned int)((used * (dg_mem_u64)100) / info->total_phys);
    }
    return DG_MEM_OK;
}

int EXPORT dg_mem_compact_heap(void)
{
#if defined(__GLIBC__)
    (void)malloc_trim(0);
#elif defined(__APPLE__)
    (void)malloc_zone_pressure_relief(NULL, 0);
#endif
    return DG_MEM_OK;
}

static void *dg_mem_os_alloc(size_t bytes)
{
#if defined(MAP_ANONYMOUS)
    void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, (off_t)0);
    return (p == MAP_FAILED) ? NULL : p;
#elif defined(MAP_ANON)
    void *p = mmap(NULL, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, (off_t)0);
    return (p == MAP_FAILED) ? NULL : p;
#else
    return g_dg_alloc.malloc_fn(bytes);
#endif
}

static void dg_mem_os_free(void *ptr, size_t bytes)
{
    if (ptr == NULL) {
        return;
    }
#if defined(MAP_ANONYMOUS) || defined(MAP_ANON)
    (void)munmap(ptr, bytes);
#else
    (void)bytes;
    g_dg_alloc.free_fn(ptr);
#endif
}

#endif /* Win32 vs POSIX */

/****************************************************************************
 * Cross-platform convenience wrappers & controlled memory defragmentation
 ****************************************************************************/
dg_mem_u64 EXPORT dg_mem_avail_phys64(void)
{
    dg_mem_info info;
    if (dg_mem_get_info(&info) != DG_MEM_OK) {
        return (dg_mem_u64)0;
    }
    return info.avail_phys;
}

dg_mem_u64 EXPORT dg_mem_total_phys64(void)
{
    dg_mem_info info;
    if (dg_mem_get_info(&info) != DG_MEM_OK) {
        return (dg_mem_u64)0;
    }
    return info.total_phys;
}

size_t EXPORT dg_mem_avail_phys(void)
{
    return dg_mem_clamp_size_t(dg_mem_avail_phys64());
}

size_t EXPORT dg_mem_total_phys(void)
{
    return dg_mem_clamp_size_t(dg_mem_total_phys64());
}

int EXPORT dg_defrag(size_t amount_to_defrag, size_t cur_avail, size_t max_avail)
{
    size_t target;
    size_t safe_cap;
    size_t page_sz;
    size_t chunk_sz;
    size_t max_chunks;
    void **chunks;
    size_t *chunk_sizes;
    size_t allocated_chunks = 0;
    size_t remaining;
    size_t i;

    if (cur_avail > 0 && max_avail > 0 && cur_avail > max_avail) {
        return DG_MEM_ERR_INVALID;
    }

    if (cur_avail == 0) {
        cur_avail = dg_mem_avail_phys();
    }
    if (max_avail == 0) {
        max_avail = dg_mem_total_phys();
    }
    if (max_avail > 0 && cur_avail > max_avail) {
        cur_avail = max_avail;
    }

    /* Fast path: heap compaction & working-set trim only */
    if (amount_to_defrag == 0) {
        return dg_mem_compact_heap();
    }

    /* Compute OOM-safe scrub ceiling: never consume more than 50% of available RAM */
    if (cur_avail <= DG_MEM_MIN_HEADROOM) {
        (void)dg_mem_compact_heap();
        return DG_MEM_OK;
    }

    safe_cap = cur_avail / 2;
    if (max_avail > 0 && safe_cap > (max_avail / 2)) {
        safe_cap = max_avail / 2;
    }
    if (sizeof(size_t) <= 4 && safe_cap > DG_MEM_32BIT_CAP) {
        safe_cap = DG_MEM_32BIT_CAP;
    }

    target = (amount_to_defrag > safe_cap) ? safe_cap : amount_to_defrag;
    page_sz = dg_mem_page_size();
    if (page_sz == 0) {
        page_sz = 4096;
    }

    /* Round target down to a page boundary (minimum 1 page) */
    if (target < page_sz) {
        target = page_sz;
    } else {
        target = (target / page_sz) * page_sz;
    }

    chunk_sz = DG_MEM_SCRUB_CHUNK;
    if (chunk_sz > target) {
        chunk_sz = target;
    }
    if (chunk_sz < page_sz) {
        chunk_sz = page_sz;
    }

    max_chunks = (target + chunk_sz - 1) / chunk_sz;
    if (max_chunks == 0 || max_chunks > (((size_t)-1) / sizeof(void *))) {
        return DG_MEM_ERR_NOMEM;
    }

    chunks      = (void **)g_dg_alloc.calloc_fn(max_chunks, sizeof(void *));
    chunk_sizes = (size_t *)g_dg_alloc.calloc_fn(max_chunks, sizeof(size_t));
    if (chunks == NULL || chunk_sizes == NULL) {
        g_dg_alloc.free_fn(chunks);
        g_dg_alloc.free_fn(chunk_sizes);
        return DG_MEM_ERR_NOMEM;
    }

    /*
     * Stage 1: Claim OS virtual pages in chunks and touch one byte per page
     * to commit physical frames and encourage OS standby-list reclamation.
     */
    remaining = target;
    while (remaining > 0 && allocated_chunks < max_chunks) {
        size_t req = (remaining > chunk_sz) ? chunk_sz : remaining;
        void *blk = dg_mem_os_alloc(req);
        if (blk == NULL) {
            /* Graceful partial scrub: stop claiming more memory, do not OOM */
            break;
        }
        {
            volatile unsigned char *p = (volatile unsigned char *)blk;
            size_t off;
            for (off = 0; off < req; off += page_sz) {
                p[off] = (unsigned char)0x5AU;
            }
        }
        chunks[allocated_chunks]      = blk;
        chunk_sizes[allocated_chunks] = req;
        allocated_chunks++;
        remaining -= req;
    }

    /* Release every claimed chunk immediately back to the OS */
    for (i = 0; i < allocated_chunks; i++) {
        dg_mem_os_free(chunks[i], chunk_sizes[i]);
    }
    g_dg_alloc.free_fn(chunks);
    g_dg_alloc.free_fn(chunk_sizes);

    /* Stage 2: Compact process heaps & trim working set */
    (void)dg_mem_compact_heap();

    return (allocated_chunks > 0) ? DG_MEM_OK : DG_MEM_ERR_NOMEM;
}
