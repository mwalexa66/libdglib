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
 * @file dgmem.h
 * @brief Cross-platform (Windows NT & POSIX) physical memory query, heap
 *        compaction, and controlled memory defragmentation routines.
 *
 * Provides portable wrappers around OS memory APIs without exposing
 * @c <windows.h> or POSIX headers to caller translation units:
 *  - **Windows NT (Win32/Win64)**: @c GlobalMemoryStatusEx(), @c GetSystemInfo(),
 *    @c GetProcessHeaps() / @c HeapCompact(), @c SetProcessWorkingSetSize(),
 *    and @c VirtualAlloc() / @c VirtualFree().
 *  - **POSIX (Linux/macOS/BSD)**: @c /proc/meminfo, @c sysconf(),
 *    @c mach_host_self() / @c host_statistics64() (macOS), @c mmap() /
 *    @c munmap(), and @c malloc_trim() (glibc).
 *
 * Strictly conforms to ANSI C89/C90 (@c -ansi @c -pedantic @c -Wall @c -Wextra).
 */

#ifndef DGMEM_H
#define DGMEM_H

#include "libdglib.h"
#include <stddef.h>
#include <limits.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  include <stdint.h>
#endif

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dgmem_types Types & Status Codes
 * @{
 */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
typedef uint64_t dg_mem_u64; /**< Portable unsigned 64-bit byte count. */
#elif defined(_MSC_VER) && _MSC_VER >= 1300
typedef unsigned __int64 dg_mem_u64; /**< Portable unsigned 64-bit byte count (MSVC). */
#elif defined(ULONG_MAX) && (ULONG_MAX > 0xFFFFFFFFUL)
typedef unsigned long dg_mem_u64; /**< Portable unsigned 64-bit byte count (LP64). */
#elif defined(__GNUC__)
__extension__ typedef unsigned long long dg_mem_u64; /**< Portable unsigned 64-bit byte count (GCC). */
#else
typedef unsigned long dg_mem_u64; /**< Fallback unsigned byte count. */
#endif

#define DG_MEM_OK               0  /**< Operation completed successfully. */
#define DG_MEM_ERR_INVALID     -1  /**< NULL pointer or invalid argument. */
#define DG_MEM_ERR_NOMEM       -2  /**< Memory allocation failed during scrub pass. */
#define DG_MEM_ERR_UNSUPPORTED -3  /**< Platform does not support this query. */
/** @} */

/**
 * @struct dg_mem_info
 * @brief Snapshot of host physical/virtual memory statistics and OS page size.
 */
typedef struct dg_mem_info {
    dg_mem_u64 total_phys;    /**< Total installed physical RAM in bytes. */
    dg_mem_u64 avail_phys;    /**< Currently available physical RAM in bytes. */
    dg_mem_u64 total_commit;  /**< Total commit limit (RAM + swap/pagefile) in bytes, or 0 if unavailable. */
    dg_mem_u64 avail_commit;  /**< Available commit memory in bytes, or 0 if unavailable. */
    size_t     page_size;     /**< Native OS virtual memory page size in bytes (e.g. 4096). */
    unsigned int load_pct;    /**< Estimated physical memory utilization percentage [0..100]. */
} dg_mem_info;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Query the host operating system's native virtual memory page size.
 *
 * Uses @c GetSystemInfo() on Windows NT and @c sysconf(_SC_PAGESIZE) on POSIX
 * (falling back to 4096 if unavailable).
 *
 * @return Page size in bytes (always > 0).
 */
size_t EXPORT dg_mem_page_size(void);

/**
 * @brief Populate @p info with current host physical/commit memory statistics.
 *
 * Wraps @c GlobalMemoryStatusEx() on Windows NT, @c /proc/meminfo (with
 * @c sysconf() fallback) on Linux, @c host_statistics64() / @c sysctlbyname()
 * on macOS, and @c sysconf() on other POSIX systems.
 *
 * @param info Output structure receiving memory metrics (must not be @c NULL).
 * @return ::DG_MEM_OK on success, ::DG_MEM_ERR_INVALID if @p info is @c NULL,
 *         or ::DG_MEM_ERR_UNSUPPORTED if the OS query fails.
 */
int EXPORT dg_mem_get_info(dg_mem_info *info);

/**
 * @brief Return current available physical memory in bytes (exact 64-bit).
 *
 * @return Available physical RAM in bytes, or @c 0 on failure.
 */
dg_mem_u64 EXPORT dg_mem_avail_phys64(void);

/**
 * @brief Return total installed physical memory in bytes (exact 64-bit).
 *
 * @return Total physical RAM in bytes, or @c 0 on failure.
 */
dg_mem_u64 EXPORT dg_mem_total_phys64(void);

/**
 * @brief Return current available physical memory in bytes as @c size_t.
 *
 * On 64-bit targets this equals dg_mem_avail_phys64(); on 32-bit targets
 * values exceeding @c (size_t)-1 are safely clamped to @c (size_t)-1.
 *
 * @return Available physical RAM in bytes (clamped to @c size_t), or @c 0 on failure.
 */
size_t EXPORT dg_mem_avail_phys(void);

/**
 * @brief Return total installed physical memory in bytes as @c size_t.
 *
 * On 64-bit targets this equals dg_mem_total_phys64(); on 32-bit targets
 * values exceeding @c (size_t)-1 are safely clamped to @c (size_t)-1.
 *
 * @return Total physical RAM in bytes (clamped to @c size_t), or @c 0 on failure.
 */
size_t EXPORT dg_mem_total_phys(void);

/**
 * @brief Compact process heaps and trim unused working-set memory back to the OS.
 *
 * On Windows NT, compacts all process heaps via @c GetProcessHeaps() /
 * @c HeapCompact() and trims the working set with
 * @c SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1).
 * On glibc Linux, invokes @c malloc_trim(0). On macOS, invokes
 * @c malloc_zone_pressure_relief(NULL, 0).
 *
 * @return ::DG_MEM_OK on success, or a negative @c DG_MEM_ERR_* code.
 */
int EXPORT dg_mem_compact_heap(void);

/**
 * @brief Defragment and reclaim memory safely across Windows NT and POSIX.
 *
 * Performs two safe stages:
 *  1. If @p amount_to_defrag > 0, performs a controlled, OOM-safe page scrub
 *     using OS virtual memory blocks (@c VirtualAlloc() / @c VirtualFree() on
 *     Windows NT; anonymous @c mmap() / @c munmap() on POSIX), touching one
 *     byte per page so the OS coalesces and reclaims idle standby frames, then
 *     immediately returning every block to the OS (zero leaks, Valgrind-clean).
 *     The scrub size is automatically clamped to a safe ceiling (at most 50%
 *     of @p cur_avail and 50% of @p max_avail, and capped on 32-bit targets)
 *     so it never triggers the OS OOM killer or heavy thrashing.
 *  2. Compacts the process heap and trims the working set via
 *     dg_mem_compact_heap().
 *
 * Passing @p cur_avail == 0 or @p max_avail == 0 automatically queries the
 * live host physical memory via dg_mem_avail_phys() / dg_mem_total_phys().
 * Passing @p amount_to_defrag == 0 skips the page scrub and performs only
 * heap compaction and working-set trimming.
 *
 * @param amount_to_defrag Target bytes to scrub/reclaim (0 = compact/trim only).
 * @param cur_avail        Current available physical memory in bytes (0 = auto-query).
 * @param max_avail        Total/maximum physical memory in bytes (0 = auto-query).
 * @return ::DG_MEM_OK on success, ::DG_MEM_ERR_INVALID if @p cur_avail > @p max_avail
 *         (when both are explicitly non-zero), or ::DG_MEM_ERR_NOMEM if no scrub
 *         block could be allocated.
 */
int EXPORT dg_defrag(size_t amount_to_defrag, size_t cur_avail, size_t max_avail);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dgmem.c
 * Beginner walkthrough and benchmark for the @c dgmem module.
 */
#endif /* DGMEM_H */
