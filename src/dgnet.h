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
 * @file dgnet.h
 * @brief Cross-platform multithreaded TCP/IP & UDP server/client networking
 *        engine built on @c dgthread (Winsock2 / POSIX BSD sockets, ANSI C89).
 *
 * Provides four cohesive, zero-dependency networking components backed by
 * @c dg_thread, @c dg_mutex, and @c dg_event:
 *  - **TCP Client** (::dg_tcp_client): IPv4/IPv6 hostname resolution, connect
 *    and I/O timeouts, @c TCP_NODELAY, @c send_all, @c recv_exact, and
 *    line-oriented @c recv_line.
 *  - **Multithreaded TCP Server** (::dg_tcp_server + ::dg_tcp_conn): dedicated
 *    acceptor thread feeding a bounded worker thread pool with clean graceful
 *    shutdown, ephemeral port support (@c port == 0), per-connection I/O
 *    helpers, live byte/connection counters, and caller @c user_ctx callbacks.
 *  - **UDP Client** (::dg_udp_client): IPv4/IPv6 datagram client with optional
 *    local bind, broadcast support, timeouts, and @c sendto / @c recvfrom.
 *  - **Multithreaded UDP Server** (::dg_udp_server): dedicated datagram
 *    receiver thread dispatching packets across a worker thread pool with
 *    thread-safe @c dg_udp_server_sendto() replies and live packet/byte stats.
 *
 * Winsock2 initialization (dg_net_init()) is performed lazily and
 * reference-counted automatically; dg_net_shutdown() is also invoked by
 * dglib_shutdown().
 */

#ifndef DGNET_H
#define DGNET_H

#include "libdglib.h"
#include "dgdatetime.h"
#include "dgthread.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dgnet_constants Networking Return Codes, Families & Defaults
 * @{
 */
#define DG_NET_OK               0     /**< Operation succeeded. */
#define DG_NET_ERR_INVALID     -1     /**< Invalid argument or NULL handle. */
#define DG_NET_ERR_NOMEM       -2     /**< Memory allocation failure. */
#define DG_NET_ERR_SOCKET      -3     /**< OS socket creation or option failure. */
#define DG_NET_ERR_RESOLVE     -4     /**< Hostname / address resolution failure. */
#define DG_NET_ERR_BIND        -5     /**< Socket bind() failure (e.g. port in use). */
#define DG_NET_ERR_LISTEN      -6     /**< Socket listen() failure. */
#define DG_NET_ERR_CONNECT     -7     /**< TCP connect() failure. */
#define DG_NET_ERR_IO          -8     /**< Socket send/recv I/O failure. */
#define DG_NET_ERR_TIMEOUT     -9     /**< Connect, send, or receive operation timed out. */
#define DG_NET_ERR_CLOSED      -10    /**< Peer closed connection or handle already closed. */
#define DG_NET_ERR_THREAD      -11    /**< Worker or acceptor thread creation failure. */

#define DG_NET_AF_ANY           0     /**< Resolve either IPv4 or IPv6 (OS preference). */
#define DG_NET_AF_IPV4          4     /**< IPv4 address family (@c AF_INET). */
#define DG_NET_AF_IPV6          6     /**< IPv6 address family (@c AF_INET6). */

#define DG_NET_ADDR_STRLEN      64    /**< Buffer capacity for formatted IP address strings. */
#define DG_NET_DEFAULT_BACKLOG  64    /**< Default TCP listen backlog. */
#define DG_NET_DEFAULT_WORKERS  4     /**< Default worker pool thread count. */
#define DG_NET_UDP_DEFAULT_MAX  4096  /**< Default UDP server max datagram buffer bytes. */
#define DG_NET_UDP_DEFAULT_QMAX 256   /**< Default UDP server max queued datagrams. */
/** @} */

/**
 * @struct dg_net_addr
 * @brief Portable IPv4/IPv6 network endpoint descriptor (host byte order port).
 */
typedef struct dg_net_addr {
    char           ip[DG_NET_ADDR_STRLEN]; /**< NUL-terminated numeric IP string (e.g. @c "127.0.0.1"). */
    unsigned short port;                   /**< Host-byte-order TCP/UDP port number. */
    int            family;                 /**< ::DG_NET_AF_IPV4 or ::DG_NET_AF_IPV6. */
} dg_net_addr;

/**
 * @struct dg_tcp_client
 * @brief Opaque TCP client connection handle.
 */
typedef struct dg_tcp_client dg_tcp_client;

/**
 * @struct dg_tcp_server
 * @brief Opaque multithreaded TCP server handle.
 */
typedef struct dg_tcp_server dg_tcp_server;

/**
 * @struct dg_tcp_conn
 * @brief Opaque server-side accepted TCP client connection handle.
 */
typedef struct dg_tcp_conn dg_tcp_conn;

/**
 * @struct dg_udp_client
 * @brief Opaque UDP client socket handle.
 */
typedef struct dg_udp_client dg_udp_client;

/**
 * @struct dg_udp_server
 * @brief Opaque multithreaded UDP server handle.
 */
typedef struct dg_udp_server dg_udp_server;

/**
 * @brief TCP server per-connection worker callback.
 *
 * Executed on one of the server's ::dg_thread workers for each accepted
 * client. When this callback returns, the server automatically closes @p conn
 * and frees its resources.
 *
 * @param conn     Accepted connection handle for I/O via @c dg_tcp_conn_*().
 * @param user_ctx Opaque caller context pointer (@c cfg->user_ctx).
 */
typedef void (*dg_tcp_handler_fn)(dg_tcp_conn *conn, void *user_ctx);

/**
 * @brief Optional TCP server asynchronous error callback.
 *
 * @param srv      Server handle reporting the error.
 * @param err_code Library @c DG_NET_ERR_* code.
 * @param os_err   Platform OS error code (@c WSAGetLastError() or @c errno).
 * @param user_ctx Opaque caller context pointer.
 */
typedef void (*dg_tcp_error_fn)(dg_tcp_server *srv, int err_code, int os_err, void *user_ctx);

/**
 * @brief UDP server per-datagram worker callback.
 *
 * Executed concurrently on the server's ::dg_thread worker pool. Call
 * dg_udp_server_sendto(@p srv, @p sender, ...) to reply cleanly to the sender.
 *
 * @param srv      Owning UDP server handle.
 * @param sender   Source IP/port of the received datagram.
 * @param data     Read-only pointer to received datagram payload bytes.
 * @param len      Length of @p data in bytes.
 * @param user_ctx Opaque caller context pointer (@c cfg->user_ctx).
 */
typedef void (*dg_udp_handler_fn)(dg_udp_server *srv, const dg_net_addr *sender,
                                  const void *data, size_t len, void *user_ctx);

/**
 * @brief Optional UDP server asynchronous error callback.
 *
 * @param srv      Server handle reporting the error.
 * @param err_code Library @c DG_NET_ERR_* code.
 * @param os_err   Platform OS error code (@c WSAGetLastError() or @c errno).
 * @param user_ctx Opaque caller context pointer.
 */
typedef void (*dg_udp_error_fn)(dg_udp_server *srv, int err_code, int os_err, void *user_ctx);

/**
 * @struct dg_tcp_server_config
 * @brief Configuration descriptor passed to dg_tcp_server_create().
 */
typedef struct dg_tcp_server_config {
    const char       *bind_addr;       /**< Bind IP/host (@c NULL or @c "" for @c "0.0.0.0"). */
    unsigned short    port;            /**< Port to listen on (@c 0 for OS ephemeral port). */
    int               family;          /**< ::DG_NET_AF_IPV4 (default), ::DG_NET_AF_IPV6, or ::DG_NET_AF_ANY. */
    int               backlog;         /**< Listen backlog (0 = ::DG_NET_DEFAULT_BACKLOG). */
    size_t            worker_threads;  /**< Worker pool size (0 = ::DG_NET_DEFAULT_WORKERS). */
    unsigned long     io_timeout_ms;   /**< Per-connection recv/send timeout in ms (0 = blocking). */
    int               reuse_addr;      /**< Non-zero to enable @c SO_REUSEADDR (default 1). */
    int               nodelay;         /**< Non-zero to enable @c TCP_NODELAY (default 1). */
    dg_tcp_handler_fn on_client;       /**< Required client connection handler callback. */
    dg_tcp_error_fn   on_error;        /**< Optional error callback (may be NULL). */
    void             *user_ctx;        /**< Opaque caller context pointer forwarded to callbacks. */
} dg_tcp_server_config;

/**
 * @struct dg_tcp_stats
 * @brief Thread-safe snapshot of TCP server traffic and connection counters.
 */
typedef struct dg_tcp_stats {
    dg_dt_u64 total_accepted;  /**< Cumulative client connections accepted. */
    dg_dt_u64 active_conns;    /**< Connections currently being served by workers. */
    dg_dt_u64 bytes_in;        /**< Cumulative bytes received across all connections. */
    dg_dt_u64 bytes_out;       /**< Cumulative bytes sent across all connections. */
} dg_tcp_stats;

/**
 * @struct dg_udp_server_config
 * @brief Configuration descriptor passed to dg_udp_server_create().
 */
typedef struct dg_udp_server_config {
    const char       *bind_addr;          /**< Bind IP/host (@c NULL or @c "" for @c "0.0.0.0"). */
    unsigned short    port;               /**< Port to bind (@c 0 for OS ephemeral port). */
    int               family;             /**< ::DG_NET_AF_IPV4 (default), ::DG_NET_AF_IPV6, or ::DG_NET_AF_ANY. */
    size_t            worker_threads;     /**< Worker pool size (0 = ::DG_NET_DEFAULT_WORKERS). */
    size_t            max_datagram_size;  /**< Max datagram bytes (0 = ::DG_NET_UDP_DEFAULT_MAX). */
    size_t            max_queue_depth;    /**< Max queued datagrams before drop (0 = ::DG_NET_UDP_DEFAULT_QMAX). */
    int               reuse_addr;         /**< Non-zero to enable @c SO_REUSEADDR (default 1). */
    int               broadcast;          /**< Non-zero to enable @c SO_BROADCAST (default 0). */
    dg_udp_handler_fn on_datagram;        /**< Required incoming datagram handler callback. */
    dg_udp_error_fn   on_error;           /**< Optional error callback (may be NULL). */
    void             *user_ctx;           /**< Opaque caller context pointer forwarded to callbacks. */
} dg_udp_server_config;

/**
 * @struct dg_udp_stats
 * @brief Thread-safe snapshot of UDP server datagram and byte counters.
 */
typedef struct dg_udp_stats {
    dg_dt_u64 datagrams_in;      /**< Total datagrams received from the socket. */
    dg_dt_u64 datagrams_out;     /**< Total datagrams transmitted via dg_udp_server_sendto*(). */
    dg_dt_u64 datagrams_dropped; /**< Datagrams dropped because the worker queue was full. */
    dg_dt_u64 bytes_in;          /**< Cumulative payload bytes received. */
    dg_dt_u64 bytes_out;         /**< Cumulative payload bytes transmitted. */
} dg_udp_stats;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Subsystem Lifecycle & Diagnostics
 * ========================================================================= */

/**
 * @brief Initialize the platform networking subsystem (Winsock2 on Windows).
 *
 * Reference-counted and thread-safe. Automatically called by all server and
 * client constructors, so manual invocation is optional.
 *
 * @return ::DG_NET_OK on success, or ::DG_NET_ERR_SOCKET on initialization failure.
 */
int EXPORT dg_net_init(void);

/**
 * @brief Release a reference to the platform networking subsystem.
 *
 * Calls @c WSACleanup() on Windows when the reference count reaches zero.
 * Safe to call multiple times; invoked automatically by dglib_shutdown().
 */
void EXPORT dg_net_shutdown(void);

/**
 * @brief Return the last platform socket error code (@c WSAGetLastError() / @c errno).
 */
int EXPORT dg_net_last_error(void);

/* =========================================================================
 * TCP Client API
 * ========================================================================= */

/**
 * @brief Connect to a remote TCP endpoint (@p host:@p port) with optional timeout.
 *
 * Supports IPv4, IPv6, and DNS hostnames via @c getaddrinfo().
 *
 * @param host       Hostname or numeric IP string (e.g. @c "127.0.0.1", @c "localhost").
 * @param port       Destination TCP port number.
 * @param timeout_ms Connect timeout in milliseconds (@c 0 uses OS default blocking connect).
 * @return Newly allocated ::dg_tcp_client handle, or @c NULL on error/timeout.
 */
dg_tcp_client EXPORT *dg_tcp_client_connect(const char *host, unsigned short port,
                                            unsigned long timeout_ms);

/**
 * @brief Configure receive and send socket timeouts on @p client.
 *
 * @param client          Active TCP client handle.
 * @param recv_timeout_ms Receive timeout in ms (@c 0 disables timeout).
 * @param send_timeout_ms Send timeout in ms (@c 0 disables timeout).
 * @return ::DG_NET_OK or negative @c DG_NET_ERR_* code.
 */
int EXPORT dg_tcp_client_set_timeouts(dg_tcp_client *client,
                                      unsigned long recv_timeout_ms,
                                      unsigned long send_timeout_ms);

/**
 * @brief Enable or disable Nagle's algorithm (@c TCP_NODELAY) on @p client.
 * @return ::DG_NET_OK or negative @c DG_NET_ERR_* code.
 */
int EXPORT dg_tcp_client_set_nodelay(dg_tcp_client *client, int nodelay);

/**
 * @brief Perform a single non-looping send of up to @p len bytes.
 * @return Number of bytes sent (>= 0), or negative @c DG_NET_ERR_* code.
 */
ssize_t EXPORT dg_tcp_client_send(dg_tcp_client *client, const void *data, size_t len);

/**
 * @brief Transmit all @p len bytes, looping across partial writes and @c EINTR.
 * @return ::DG_NET_OK when all bytes are sent, or negative @c DG_NET_ERR_* code.
 */
int EXPORT dg_tcp_client_send_all(dg_tcp_client *client, const void *data, size_t len);

/**
 * @brief Receive up to @p cap bytes from the peer.
 * @return Bytes received (> 0), @c 0 on clean peer EOF, or negative @c DG_NET_ERR_* code.
 */
ssize_t EXPORT dg_tcp_client_recv(dg_tcp_client *client, void *buf, size_t cap);

/**
 * @brief Receive exactly @p len bytes, looping until filled or EOF/error.
 * @return @p len on full read, or negative @c DG_NET_ERR_* code (e.g. ::DG_NET_ERR_CLOSED).
 */
ssize_t EXPORT dg_tcp_client_recv_exact(dg_tcp_client *client, void *buf, size_t len);

/**
 * @brief Read a newline-terminated line into @p buf (strips optional @c '\\r' and @c '\\n').
 *
 * Always NUL-terminates when @p cap > 0.
 *
 * @param client Active TCP client handle.
 * @param buf    Destination character buffer.
 * @param cap    Capacity of @p buf in bytes (including NUL).
 * @return Line length excluding terminator (>= 0), or negative @c DG_NET_ERR_* code.
 */
ssize_t EXPORT dg_tcp_client_recv_line(dg_tcp_client *client, char *buf, size_t cap);

/** @brief Retrieve remote peer IP/port of @p client. Returns ::DG_NET_OK or error. */
int EXPORT dg_tcp_client_get_peer(const dg_tcp_client *client, dg_net_addr *out);

/** @brief Retrieve local bound IP/port of @p client. Returns ::DG_NET_OK or error. */
int EXPORT dg_tcp_client_get_local(const dg_tcp_client *client, dg_net_addr *out);

/** @brief Return @c 1 if @p client holds an open socket, @c 0 otherwise. */
int EXPORT dg_tcp_client_is_connected(const dg_tcp_client *client);

/** @brief Gracefully shut down, close the socket, and free @p client (NULL-safe). */
void EXPORT dg_tcp_client_close(dg_tcp_client *client);

/* =========================================================================
 * Multithreaded TCP Server & Accepted Connection API
 * ========================================================================= */

/** @brief Fill @p cfg with safe defaults (bind 0.0.0.0, backlog 64, 4 workers, reuse_addr=1, nodelay=1). */
void EXPORT dg_tcp_server_config_init(dg_tcp_server_config *cfg);

/**
 * @brief Create a multithreaded TCP server configured by @p cfg (does not bind/start yet).
 * @param cfg Configuration descriptor (must have non-NULL @c on_client).
 * @return Newly allocated ::dg_tcp_server handle, or @c NULL on invalid config / OOM.
 */
dg_tcp_server EXPORT *dg_tcp_server_create(const dg_tcp_server_config *cfg);

/**
 * @brief Bind, listen, and launch the acceptor and worker threads.
 * @return ::DG_NET_OK on success, or negative @c DG_NET_ERR_* code.
 */
int EXPORT dg_tcp_server_start(dg_tcp_server *srv);

/**
 * @brief Gracefully stop accepting connections, wake/join all worker threads, and close listener.
 */
void EXPORT dg_tcp_server_stop(dg_tcp_server *srv);

/** @brief Stop (if running) and destroy @p srv, releasing all resources (NULL-safe). */
void EXPORT dg_tcp_server_destroy(dg_tcp_server *srv);

/** @brief Return @c 1 if @p srv is actively listening, @c 0 otherwise. */
int EXPORT dg_tcp_server_is_running(const dg_tcp_server *srv);

/** @brief Return the actual bound TCP port (useful when @c cfg.port == 0). */
unsigned short EXPORT dg_tcp_server_port(const dg_tcp_server *srv);

/** @brief Retrieve a thread-safe snapshot of server traffic/connection statistics. */
int EXPORT dg_tcp_server_get_stats(const dg_tcp_server *srv, dg_tcp_stats *out);

/** @brief Update the opaque @c user_ctx pointer forwarded to server callbacks. */
void EXPORT dg_tcp_server_set_user_ctx(dg_tcp_server *srv, void *user_ctx);

/** @brief Retrieve the opaque @c user_ctx pointer stored in @p srv. */
void EXPORT *dg_tcp_server_get_user_ctx(const dg_tcp_server *srv);

/** @brief Send up to @p len bytes on server-side accepted connection @p conn. */
ssize_t EXPORT dg_tcp_conn_send(dg_tcp_conn *conn, const void *data, size_t len);

/** @brief Transmit all @p len bytes on server-side accepted connection @p conn. */
int EXPORT dg_tcp_conn_send_all(dg_tcp_conn *conn, const void *data, size_t len);

/** @brief Receive up to @p cap bytes from server-side accepted connection @p conn. */
ssize_t EXPORT dg_tcp_conn_recv(dg_tcp_conn *conn, void *buf, size_t cap);

/** @brief Receive exactly @p len bytes from server-side accepted connection @p conn. */
ssize_t EXPORT dg_tcp_conn_recv_exact(dg_tcp_conn *conn, void *buf, size_t len);

/** @brief Read a newline-terminated line from @p conn into @p buf (strips @c '\\r'/@c '\\n'). */
ssize_t EXPORT dg_tcp_conn_recv_line(dg_tcp_conn *conn, char *buf, size_t cap);

/** @brief Retrieve remote client IP/port of @p conn. */
int EXPORT dg_tcp_conn_get_peer(const dg_tcp_conn *conn, dg_net_addr *out);

/** @brief Return @c 1 if the owning server has requested shutdown, @c 0 otherwise. */
int EXPORT dg_tcp_conn_should_stop(const dg_tcp_conn *conn);

/** @brief Close the underlying socket of @p conn early (handle is still freed on handler return). */
void EXPORT dg_tcp_conn_close(dg_tcp_conn *conn);

/* =========================================================================
 * UDP Client API
 * ========================================================================= */

/**
 * @brief Create a UDP client socket.
 * @param family ::DG_NET_AF_IPV4 (or @c 0 for IPv4 default) or ::DG_NET_AF_IPV6.
 * @return Newly allocated ::dg_udp_client handle, or @c NULL on error.
 */
dg_udp_client EXPORT *dg_udp_client_create(int family);

/**
 * @brief Bind the UDP client socket to a specific local address/port.
 * @param client    UDP client handle.
 * @param bind_addr Local IP (@c NULL or @c "" for wildcard), or numeric address.
 * @param port      Local port (@c 0 for OS ephemeral port).
 * @return ::DG_NET_OK or negative @c DG_NET_ERR_* code.
 */
int EXPORT dg_udp_client_bind(dg_udp_client *client, const char *bind_addr, unsigned short port);

/**
 * @brief Set receive and send timeouts in milliseconds on @p client.
 */
int EXPORT dg_udp_client_set_timeouts(dg_udp_client *client,
                                      unsigned long recv_timeout_ms,
                                      unsigned long send_timeout_ms);

/** @brief Enable or disable @c SO_BROADCAST on @p client. */
int EXPORT dg_udp_client_set_broadcast(dg_udp_client *client, int enable);

/**
 * @brief Send a UDP datagram to @p host:@p port.
 * @return Number of bytes transmitted (>= 0), or negative @c DG_NET_ERR_* code.
 */
ssize_t EXPORT dg_udp_client_sendto(dg_udp_client *client, const char *host,
                                    unsigned short port, const void *data, size_t len);

/**
 * @brief Receive a UDP datagram into @p buf and optionally record the sender address.
 * @param client     UDP client handle.
 * @param buf        Destination buffer.
 * @param cap        Capacity of @p buf in bytes.
 * @param out_sender Optional ::dg_net_addr receiving the sender IP/port (may be NULL).
 * @return Number of bytes received (>= 0), or negative @c DG_NET_ERR_* code (e.g. ::DG_NET_ERR_TIMEOUT).
 */
ssize_t EXPORT dg_udp_client_recvfrom(dg_udp_client *client, void *buf, size_t cap,
                                      dg_net_addr *out_sender);

/** @brief Retrieve local bound IP/port of @p client. */
int EXPORT dg_udp_client_get_local(const dg_udp_client *client, dg_net_addr *out);

/** @brief Close the UDP client socket and free @p client (NULL-safe). */
void EXPORT dg_udp_client_close(dg_udp_client *client);

/* =========================================================================
 * Multithreaded UDP Server API
 * ========================================================================= */

/** @brief Fill @p cfg with safe defaults (bind 0.0.0.0, 4 workers, 4096-byte max datagram, 256 queue depth). */
void EXPORT dg_udp_server_config_init(dg_udp_server_config *cfg);

/**
 * @brief Create a multithreaded UDP server configured by @p cfg (does not bind/start yet).
 * @param cfg Configuration descriptor (must have non-NULL @c on_datagram).
 * @return Newly allocated ::dg_udp_server handle, or @c NULL on invalid config / OOM.
 */
dg_udp_server EXPORT *dg_udp_server_create(const dg_udp_server_config *cfg);

/**
 * @brief Bind the UDP socket and launch the receiver and worker threads.
 * @return ::DG_NET_OK on success, or negative @c DG_NET_ERR_* code.
 */
int EXPORT dg_udp_server_start(dg_udp_server *srv);

/**
 * @brief Stop receiving datagrams, drain/join all worker threads, and close the socket.
 */
void EXPORT dg_udp_server_stop(dg_udp_server *srv);

/** @brief Stop (if running) and destroy @p srv, releasing all resources (NULL-safe). */
void EXPORT dg_udp_server_destroy(dg_udp_server *srv);

/**
 * @brief Thread-safely send a UDP reply datagram to @p dest (typically @p sender from callback).
 * @return Number of bytes sent (>= 0), or negative @c DG_NET_ERR_* code.
 */
ssize_t EXPORT dg_udp_server_sendto(dg_udp_server *srv, const dg_net_addr *dest,
                                    const void *data, size_t len);

/**
 * @brief Thread-safely send a UDP datagram to @p host:@p port from the server's socket.
 * @return Number of bytes sent (>= 0), or negative @c DG_NET_ERR_* code.
 */
ssize_t EXPORT dg_udp_server_sendto_host(dg_udp_server *srv, const char *host,
                                         unsigned short port, const void *data, size_t len);

/** @brief Return @c 1 if @p srv is actively running, @c 0 otherwise. */
int EXPORT dg_udp_server_is_running(const dg_udp_server *srv);

/** @brief Return the actual bound UDP port (useful when @c cfg.port == 0). */
unsigned short EXPORT dg_udp_server_port(const dg_udp_server *srv);

/** @brief Retrieve a thread-safe snapshot of UDP server datagram and byte counters. */
int EXPORT dg_udp_server_get_stats(const dg_udp_server *srv, dg_udp_stats *out);

/** @brief Update the opaque @c user_ctx pointer forwarded to UDP server callbacks. */
void EXPORT dg_udp_server_set_user_ctx(dg_udp_server *srv, void *user_ctx);

/** @brief Retrieve the opaque @c user_ctx pointer stored in @p srv. */
void EXPORT *dg_udp_server_get_user_ctx(const dg_udp_server *srv);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_dgnet.c
 * Multithreaded TCP & UDP server/client walkthrough, concurrent echo stress test, and throughput benchmark.
 */

#endif /* DGNET_H */
