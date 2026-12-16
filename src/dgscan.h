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
 * @file dgscan.h
 * @brief Multithreaded IPv4 TCP/IP network & port scanner core engine
 *        (Angry IP Scanner-style architecture, strict ANSI C89).
 *
 * Designed as a reusable, UI-agnostic scanning core exported from @c libdglib
 * (Windows DLL / Linux @c .so / static library) for both command-line utilities
 * and GUI applications (C, C++, Delphi, Free Pascal):
 *  - Parses single IPv4 hosts, start-end ranges (@c "192.168.1.1-254" or
 *    @c "192.168.1.1-192.168.1.254"), CIDR subnets (@c "192.168.1.0/24"),
 *    and port lists/ranges (@c "22,80,443,8000-8010").
 *  - Multithreaded ::dg_thread worker pool probing hosts concurrently using
 *    unprivileged non-blocking TCP connects with configurable millisecond
 *    timeouts (requires no raw sockets or administrator privileges).
 *  - Detects live hosts via open TCP ports or TCP @c RST replies (measuring
 *    exact microsecond RTT), optional reverse-DNS hostname lookup, and
 *    per-host open port discovery.
 *  - Serialized, thread-safe callback delivery (@c on_host, @c on_progress,
 *    @c on_complete) with caller-supplied @c user_ctx pointers.
 *  - Supports both blocking (dg_scan_run()) and non-blocking asynchronous
 *    (dg_scan_start() / dg_scan_wait() / dg_scan_cancel()) execution.
 */

#ifndef DGSCAN_H
#define DGSCAN_H

#include "libdglib.h"
#include "dgdatetime.h"
#include "dgnet.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dgscan_constants Scanner Return Codes, Flags & Limits
 * @{
 */
#define DG_SCAN_OK               0     /**< Operation succeeded. */
#define DG_SCAN_ERR_INVALID     -1     /**< Invalid argument, range, or NULL pointer. */
#define DG_SCAN_ERR_NOMEM       -2     /**< Memory allocation failure. */
#define DG_SCAN_ERR_THREAD      -3     /**< Worker thread creation failure. */
#define DG_SCAN_ERR_NET         -4     /**< Networking subsystem initialization failure. */
#define DG_SCAN_ERR_BUSY        -5     /**< Scanner is already running. */

#define DG_SCAN_MAX_PORTS       128    /**< Maximum ports scanned per host. */
#define DG_SCAN_DEFAULT_THREADS 32     /**< Default concurrent scanner worker threads. */
#define DG_SCAN_DEFAULT_TIMEOUT 300UL  /**< Default per-probe timeout in milliseconds. */

#define DG_SCAN_FLAG_ONLY_ALIVE     0x0001U /**< Invoke @c on_host only for alive hosts. */
#define DG_SCAN_FLAG_RESOLVE_DNS    0x0002U /**< Perform reverse-DNS lookup on alive hosts. */
#define DG_SCAN_FLAG_RST_IS_ALIVE   0x0004U /**< Treat TCP RST (ECONNREFUSED) as proof of live host. */
/** @} */

/** @brief 32-bit unsigned IPv4 address in host byte order (e.g. 127.0.0.1 = 0x7F000001). */
typedef unsigned long dg_scan_ipv4;

/**
 * @struct dg_scan_host_result
 * @brief Per-host scan result delivered to ::dg_scan_host_fn.
 */
typedef struct dg_scan_host_result {
    dg_scan_ipv4   ip_host_order;                /**< IPv4 address in host byte order. */
    char           ip[DG_NET_ADDR_STRLEN];       /**< Dotted-quad IPv4 string (e.g. @c "192.168.1.10"). */
    char           hostname[256];                /**< Reverse-DNS hostname (empty if unresolved/disabled). */
    int            alive;                        /**< Non-zero if host responded (open port or RST). */
    double         rtt_ms;                       /**< Fastest observed round-trip time in ms (-1.0 if dead). */
    size_t         open_port_count;              /**< Number of open TCP ports found. */
    unsigned short open_ports[DG_SCAN_MAX_PORTS];/**< Sorted list of open TCP ports discovered. */
} dg_scan_host_result;

/**
 * @struct dg_scan_stats
 * @brief Summary counters and timing snapshot for a scan run.
 */
typedef struct dg_scan_stats {
    size_t    total_hosts;      /**< Total IPv4 hosts in configured range. */
    size_t    scanned_hosts;    /**< Hosts completed so far. */
    size_t    alive_hosts;      /**< Alive hosts discovered so far. */
    size_t    dead_hosts;       /**< Unresponsive hosts so far. */
    size_t    total_open_ports; /**< Total open TCP ports found across all hosts. */
    double    elapsed_ms;       /**< Wall-clock elapsed time in milliseconds. */
} dg_scan_stats;

/**
 * @struct dg_scanner
 * @brief Opaque multithreaded IP/port scanner engine handle.
 */
typedef struct dg_scanner dg_scanner;

/**
 * @brief Per-host result callback (serialized internally across worker threads).
 *
 * @param result   Populated ::dg_scan_host_result for the scanned IPv4 host.
 * @param user_ctx Opaque caller context pointer (@c cfg->user_ctx).
 */
typedef void (*dg_scan_host_fn)(const dg_scan_host_result *result, void *user_ctx);

/**
 * @brief Optional progress callback invoked as hosts finish scanning.
 *
 * @param scanned  Number of hosts scanned so far.
 * @param total    Total hosts in the scan range.
 * @param alive    Alive hosts found so far.
 * @param user_ctx Opaque caller context pointer.
 */
typedef void (*dg_scan_progress_fn)(size_t scanned, size_t total, size_t alive, void *user_ctx);

/**
 * @brief Optional completion callback invoked once all workers finish.
 *
 * @param stats     Final ::dg_scan_stats summary.
 * @param cancelled Non-zero if the scan was stopped early via dg_scan_cancel().
 * @param user_ctx  Opaque caller context pointer.
 */
typedef void (*dg_scan_complete_fn)(const dg_scan_stats *stats, int cancelled, void *user_ctx);

/**
 * @struct dg_scan_config
 * @brief Configuration descriptor passed to dg_scan_create().
 */
typedef struct dg_scan_config {
    dg_scan_ipv4        start_ip;                      /**< Inclusive start IPv4 (host byte order). */
    dg_scan_ipv4        end_ip;                        /**< Inclusive end IPv4 (host byte order, >= start_ip). */
    unsigned short      ports[DG_SCAN_MAX_PORTS];      /**< TCP ports to probe per host. */
    size_t              port_count;                    /**< Number of valid entries in @c ports (0 = default probe set). */
    size_t              worker_threads;                /**< Worker pool size (0 = ::DG_SCAN_DEFAULT_THREADS). */
    unsigned long       timeout_ms;                    /**< Connect timeout per port in ms (0 = ::DG_SCAN_DEFAULT_TIMEOUT). */
    unsigned int        flags;                         /**< Bitwise OR of @c DG_SCAN_FLAG_* flags. */
    dg_scan_host_fn     on_host;                       /**< Per-host result callback (may be NULL). */
    dg_scan_progress_fn on_progress;                   /**< Optional progress callback (may be NULL). */
    dg_scan_complete_fn on_complete;                   /**< Optional completion callback (may be NULL). */
    void               *user_ctx;                      /**< Opaque caller context pointer (C++ / Delphi / GUI). */
} dg_scan_config;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * IPv4 Range, CIDR & Port Specification Helpers
 * ========================================================================= */

/**
 * @brief Parse a dotted-quad IPv4 string (@c "A.B.C.D") into host-order ::dg_scan_ipv4.
 * @return ::DG_SCAN_OK or ::DG_SCAN_ERR_INVALID.
 */
int EXPORT dg_scan_ipv4_parse(const char *str, dg_scan_ipv4 *out_ip);

/**
 * @brief Format a host-order ::dg_scan_ipv4 into dotted-quad notation in @p buf.
 * @return Number of characters written (excluding NUL), or @c 0 on invalid buffer.
 */
size_t EXPORT dg_scan_ipv4_format(dg_scan_ipv4 ip, char *buf, size_t cap);

/**
 * @brief Parse an IPv4 CIDR block (e.g. @c "192.168.1.0/24") into inclusive start/end IPs.
 *
 * For prefix lengths <= 30, excludes the network and broadcast addresses (standard
 * host range, e.g. @c .1 .. @c .254 for @c /24). For @c /31 and @c /32, includes all addresses.
 *
 * @return ::DG_SCAN_OK or ::DG_SCAN_ERR_INVALID.
 */
int EXPORT dg_scan_parse_cidr(const char *cidr, dg_scan_ipv4 *out_start, dg_scan_ipv4 *out_end);

/**
 * @brief Parse a flexible IPv4 target specification into inclusive start/end IPs.
 *
 * Accepts:
 *  - Single IP: @c "127.0.0.1"
 *  - CIDR subnet: @c "192.168.1.0/24"
 *  - Full dash range: @c "192.168.1.1-192.168.1.100"
 *  - Short last-octet range: @c "192.168.1.1-100"
 *
 * @return ::DG_SCAN_OK or ::DG_SCAN_ERR_INVALID.
 */
int EXPORT dg_scan_parse_range(const char *spec, dg_scan_ipv4 *out_start, dg_scan_ipv4 *out_end);

/**
 * @brief Parse a comma-separated list of TCP ports and ranges (e.g. @c "22,80,443,8000-8010").
 *
 * Deduplicates and sorts ports in ascending order.
 *
 * @param spec      Port specification string.
 * @param out_ports Caller-supplied array receiving parsed ports.
 * @param max_ports Capacity of @p out_ports (up to ::DG_SCAN_MAX_PORTS).
 * @param out_count Receives number of unique sorted ports written.
 * @return ::DG_SCAN_OK or ::DG_SCAN_ERR_INVALID.
 */
int EXPORT dg_scan_parse_ports(const char *spec, unsigned short *out_ports,
                               size_t max_ports, size_t *out_count);

/* =========================================================================
 * Scanner Engine Lifecycle & Execution (Sync & Async for CLI and GUI)
 * ========================================================================= */

/**
 * @brief Initialize @p cfg with sensible defaults (32 threads, 300 ms timeout,
 *        @c DG_SCAN_FLAG_ONLY_ALIVE | @c DG_SCAN_FLAG_RESOLVE_DNS | @c DG_SCAN_FLAG_RST_IS_ALIVE).
 */
void EXPORT dg_scan_config_init(dg_scan_config *cfg);

/**
 * @brief Create a multithreaded scanner instance configured by @p cfg.
 * @return Newly allocated ::dg_scanner handle, or @c NULL on invalid config / OOM.
 */
dg_scanner EXPORT *dg_scan_create(const dg_scan_config *cfg);

/**
 * @brief Destroy @p scanner (cancels and joins any active scan first; NULL-safe).
 */
void EXPORT dg_scan_destroy(dg_scanner *scanner);

/**
 * @brief Start the scan asynchronously in the background (ideal for GUI apps).
 *
 * Returns immediately after launching the worker threads. Monitor progress
 * via callbacks or dg_scan_get_stats(), cancel anytime via dg_scan_cancel(),
 * and wait for completion with dg_scan_wait().
 *
 * @return ::DG_SCAN_OK or negative @c DG_SCAN_ERR_* code.
 */
int EXPORT dg_scan_start(dg_scanner *scanner);

/**
 * @brief Execute the scan synchronously, blocking until completion or cancellation.
 * @return ::DG_SCAN_OK or negative @c DG_SCAN_ERR_* code.
 */
int EXPORT dg_scan_run(dg_scanner *scanner);

/**
 * @brief Request immediate cooperative cancellation of an active scan.
 *
 * Safe to call from another thread or from inside any callback (e.g. GUI Stop button).
 */
void EXPORT dg_scan_cancel(dg_scanner *scanner);

/**
 * @brief Wait for an asynchronous scan started with dg_scan_start() to finish.
 *
 * @param scanner    Scanner handle.
 * @param timeout_ms Timeout in ms, or ::DG_WAIT_INFINITE to block until finished.
 * @return ::DG_WAIT_OK, ::DG_WAIT_TIMEOUT, or ::DG_WAIT_ERR.
 */
int EXPORT dg_scan_wait(dg_scanner *scanner, unsigned long timeout_ms);

/** @brief Return @c 1 if @p scanner is currently running, @c 0 otherwise. */
int EXPORT dg_scan_is_running(const dg_scanner *scanner);

/** @brief Retrieve a thread-safe snapshot of live or final scan statistics. */
int EXPORT dg_scan_get_stats(const dg_scanner *scanner, dg_scan_stats *out);

/** @brief Update the opaque @c user_ctx pointer forwarded to scanner callbacks. */
void EXPORT dg_scan_set_user_ctx(dg_scanner *scanner, void *user_ctx);

/** @brief Retrieve the opaque @c user_ctx pointer stored in @p scanner. */
void EXPORT *dg_scan_get_user_ctx(const dg_scanner *scanner);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_dgscan.c
 * Angry IP Scanner-style multithreaded TCP/IP & port scanner CLI built on dgscan + dggetopt.
 */

#endif /* DGSCAN_H */
