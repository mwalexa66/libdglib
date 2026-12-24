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
 * @file dgnet.c
 * @brief Cross-platform multithreaded TCP/IP & UDP server/client networking
 *        implementation built on @c dgthread (Winsock2 / POSIX BSD sockets).
 */

#if defined(_WIN32) || defined(_WIN64)
#  ifndef _WIN32_WINNT
#    define _WIN32_WINNT 0x0600
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
#  include <windows.h>
#else
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  include <sys/types.h>
#  include <sys/socket.h>
#  include <sys/select.h>
#  include <netinet/in.h>
#  include <netinet/tcp.h>
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <unistd.h>
#  include <fcntl.h>
#  include <errno.h>
#  include <pthread.h>
#endif

#include "libdglib.h"
#include "dgnet.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

/* =========================================================================
 * Platform socket abstraction helpers
 * ========================================================================= */
#if defined(_WIN32) || defined(_WIN64)
typedef SOCKET dg_sock_t;
#  define DG_INVALID_SOCK INVALID_SOCKET
#  define DG_SEND_FLAGS   0
#  define DG_SHUT_BOTH    SD_BOTH

static void dg_sock_close_raw(dg_sock_t s)
{
    if (s != DG_INVALID_SOCK) {
        closesocket(s);
    }
}

static int dg_sock_err(void)
{
    return (int)WSAGetLastError();
}

static int dg_sock_is_timeout(int err)
{
    return (err == WSAETIMEDOUT || err == WSAEWOULDBLOCK) ? 1 : 0;
}

static int dg_sock_is_eintr(int err)
{
    return (err == WSAEINTR) ? 1 : 0;
}

static int dg_sock_set_nonblocking(dg_sock_t s, int nb)
{
    u_long mode = nb ? 1UL : 0UL;
    return (ioctlsocket(s, FIONBIO, &mode) == 0) ? 0 : -1;
}

static int dg_sock_set_timeout_opt(dg_sock_t s, int optname, unsigned long ms)
{
    DWORD tv = (DWORD)ms;
    return (setsockopt(s, SOL_SOCKET, optname, (const char *)&tv, (int)sizeof(tv)) == 0) ? 0 : -1;
}

#else
typedef int dg_sock_t;
#  define DG_INVALID_SOCK (-1)
#  ifdef MSG_NOSIGNAL
#    define DG_SEND_FLAGS MSG_NOSIGNAL
#  else
#    define DG_SEND_FLAGS 0
#  endif
#  define DG_SHUT_BOTH    SHUT_RDWR

static void dg_sock_close_raw(dg_sock_t s)
{
    if (s != DG_INVALID_SOCK) {
        close(s);
    }
}

static int dg_sock_err(void)
{
    return errno;
}

static int dg_sock_is_timeout(int err)
{
    return (err == EAGAIN || err == EWOULDBLOCK || err == ETIMEDOUT) ? 1 : 0;
}

static int dg_sock_is_eintr(int err)
{
    return (err == EINTR) ? 1 : 0;
}

static int dg_sock_set_nonblocking(dg_sock_t s, int nb)
{
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) {
        return -1;
    }
    if (nb) {
        flags |= O_NONBLOCK;
    } else {
        flags &= ~O_NONBLOCK;
    }
    return (fcntl(s, F_SETFL, flags) == 0) ? 0 : -1;
}

static int dg_sock_set_timeout_opt(dg_sock_t s, int optname, unsigned long ms)
{
    struct timeval tv;
    tv.tv_sec  = (long)(ms / 1000UL);
    tv.tv_usec = (long)((ms % 1000UL) * 1000UL);
    return (setsockopt(s, SOL_SOCKET, optname, (const void *)&tv, (socklen_t)sizeof(tv)) == 0) ? 0 : -1;
}
#endif

static int dg_af_to_os(int family)
{
    if (family == DG_NET_AF_IPV4) return AF_INET;
    if (family == DG_NET_AF_IPV6) return AF_INET6;
    return AF_UNSPEC;
}

static void dg_sockaddr_to_dgaddr(const struct sockaddr *sa, socklen_t salen, dg_net_addr *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    if (sa == NULL) {
        return;
    }

    if (sa->sa_family == AF_INET) {
        const struct sockaddr_in *sin = (const struct sockaddr_in *)sa;
        out->family = DG_NET_AF_IPV4;
        out->port   = ntohs(sin->sin_port);
    } else if (sa->sa_family == AF_INET6) {
        const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)sa;
        out->family = DG_NET_AF_IPV6;
        out->port   = ntohs(sin6->sin6_port);
    }

    if (getnameinfo(sa, salen, out->ip, (socklen_t)sizeof(out->ip),
                    NULL, 0, NI_NUMERICHOST) != 0) {
        out->ip[0] = '\0';
    }
}

static int dg_resolve_addr(const char *host, unsigned short port, int socktype,
                           int family, int passive, struct addrinfo **out_res)
{
    struct addrinfo hints;
    char port_str[16];
    const char *node = (host != NULL && host[0] != '\0') ? host : NULL;
    int rc;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = dg_af_to_os(family);
    hints.ai_socktype = socktype;
    if (passive && node == NULL) {
        hints.ai_flags = AI_PASSIVE;
        if (hints.ai_family == AF_UNSPEC) {
            hints.ai_family = AF_INET;
        }
    }

    sprintf(port_str, "%u", (unsigned int)port);
    rc = getaddrinfo(node, port_str, &hints, out_res);
    return (rc == 0 && *out_res != NULL) ? DG_NET_OK : DG_NET_ERR_RESOLVE;
}

static int dg_sock_select_read(dg_sock_t s, unsigned long timeout_ms)
{
    fd_set rfds;
    struct timeval tv;
    int rc;

    if (s == DG_INVALID_SOCK) {
        return -1;
    }
    FD_ZERO(&rfds);
    FD_SET(s, &rfds);
    tv.tv_sec  = (long)(timeout_ms / 1000UL);
    tv.tv_usec = (long)((timeout_ms % 1000UL) * 1000UL);
#if defined(_WIN32) || defined(_WIN64)
    rc = select(0, &rfds, NULL, NULL, &tv);
#else
    rc = select(s + 1, &rfds, NULL, NULL, &tv);
#endif
    return rc;
}

static int dg_sock_set_nodelay_raw(dg_sock_t s, int nodelay)
{
    int flag = nodelay ? 1 : 0;
    return (setsockopt(s, IPPROTO_TCP, TCP_NODELAY,
                       (const char *)&flag, (socklen_t)sizeof(flag)) == 0)
           ? DG_NET_OK : DG_NET_ERR_SOCKET;
}

static int dg_sock_set_reuse_raw(dg_sock_t s, int reuse)
{
    int flag = reuse ? 1 : 0;
    return (setsockopt(s, SOL_SOCKET, SO_REUSEADDR,
                       (const char *)&flag, (socklen_t)sizeof(flag)) == 0)
           ? DG_NET_OK : DG_NET_ERR_SOCKET;
}

static int dg_sock_set_broadcast_raw(dg_sock_t s, int enable)
{
    int flag = enable ? 1 : 0;
    return (setsockopt(s, SOL_SOCKET, SO_BROADCAST,
                       (const char *)&flag, (socklen_t)sizeof(flag)) == 0)
           ? DG_NET_OK : DG_NET_ERR_SOCKET;
}

/* =========================================================================
 * Reference-counted Winsock2 / networking subsystem lifecycle
 * ========================================================================= */
#if defined(_WIN32) || defined(_WIN64)
static volatile LONG g_net_spin = 0;
static int g_net_refcount = 0;

static void dg_net_spin_lock(void)
{
    while (InterlockedExchange(&g_net_spin, 1) != 0) {
        Sleep(0);
    }
}

static void dg_net_spin_unlock(void)
{
    InterlockedExchange(&g_net_spin, 0);
}
#endif

int EXPORT dg_net_init(void)
{
#if defined(_WIN32) || defined(_WIN64)
    int rc = DG_NET_OK;
    dg_net_spin_lock();
    if (g_net_refcount == 0) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            rc = DG_NET_ERR_SOCKET;
        } else {
            g_net_refcount = 1;
        }
    } else {
        g_net_refcount++;
    }
    dg_net_spin_unlock();
    return rc;
#else
    return DG_NET_OK;
#endif
}

void EXPORT dg_net_shutdown(void)
{
#if defined(_WIN32) || defined(_WIN64)
    dg_net_spin_lock();
    if (g_net_refcount > 0) {
        g_net_refcount--;
        if (g_net_refcount == 0) {
            WSACleanup();
        }
    }
    dg_net_spin_unlock();
#endif
}

int EXPORT dg_net_last_error(void)
{
    return dg_sock_err();
}

/* =========================================================================
 * Shared low-level stream I/O helpers (used by both TCP client & conn)
 * ========================================================================= */
static ssize_t dg_stream_send_once(dg_sock_t s, const void *data, size_t len)
{
    int chunk;
    int n;

    if (s == DG_INVALID_SOCK) {
        return DG_NET_ERR_CLOSED;
    }
    if (len == 0) {
        return 0;
    }
    if (data == NULL) {
        return DG_NET_ERR_INVALID;
    }

    chunk = (len > (size_t)INT_MAX) ? INT_MAX : (int)len;
    for (;;) {
        n = (int)send(s, (const char *)data, chunk, DG_SEND_FLAGS);
        if (n >= 0) {
            return (ssize_t)n;
        }
        {
            int e = dg_sock_err();
            if (dg_sock_is_eintr(e)) {
                continue;
            }
            if (dg_sock_is_timeout(e)) {
                return DG_NET_ERR_TIMEOUT;
            }
            return DG_NET_ERR_IO;
        }
    }
}

static int dg_stream_send_all(dg_sock_t s, const void *data, size_t len, size_t *out_sent)
{
    const char *p = (const char *)data;
    size_t total = 0;

    if (out_sent != NULL) {
        *out_sent = 0;
    }
    if (len == 0) {
        return DG_NET_OK;
    }
    if (data == NULL) {
        return DG_NET_ERR_INVALID;
    }

    while (total < len) {
        ssize_t n = dg_stream_send_once(s, p + total, len - total);
        if (n < 0) {
            if (out_sent != NULL) *out_sent = total;
            return (int)n;
        }
        if (n == 0) {
            if (out_sent != NULL) *out_sent = total;
            return DG_NET_ERR_CLOSED;
        }
        total += (size_t)n;
    }
    if (out_sent != NULL) {
        *out_sent = total;
    }
    return DG_NET_OK;
}

static ssize_t dg_stream_recv_once(dg_sock_t s, void *buf, size_t cap)
{
    int chunk;
    int n;

    if (s == DG_INVALID_SOCK) {
        return DG_NET_ERR_CLOSED;
    }
    if (cap == 0) {
        return 0;
    }
    if (buf == NULL) {
        return DG_NET_ERR_INVALID;
    }

    chunk = (cap > (size_t)INT_MAX) ? INT_MAX : (int)cap;
    for (;;) {
        n = (int)recv(s, (char *)buf, chunk, 0);
        if (n >= 0) {
            return (ssize_t)n;
        }
        {
            int e = dg_sock_err();
            if (dg_sock_is_eintr(e)) {
                continue;
            }
            if (dg_sock_is_timeout(e)) {
                return DG_NET_ERR_TIMEOUT;
            }
            return DG_NET_ERR_IO;
        }
    }
}

static ssize_t dg_stream_recv_exact(dg_sock_t s, void *buf, size_t len, size_t *out_read)
{
    char *p = (char *)buf;
    size_t total = 0;

    if (out_read != NULL) {
        *out_read = 0;
    }
    if (len == 0) {
        return 0;
    }
    if (buf == NULL) {
        return DG_NET_ERR_INVALID;
    }

    while (total < len) {
        ssize_t n = dg_stream_recv_once(s, p + total, len - total);
        if (n < 0) {
            if (out_read != NULL) *out_read = total;
            return n;
        }
        if (n == 0) {
            if (out_read != NULL) *out_read = total;
            return DG_NET_ERR_CLOSED;
        }
        total += (size_t)n;
    }
    if (out_read != NULL) {
        *out_read = total;
    }
    return (ssize_t)total;
}

static ssize_t dg_stream_recv_line(dg_sock_t s, char *buf, size_t cap, size_t *out_raw_bytes)
{
    size_t pos = 0;
    size_t raw = 0;
    char ch;

    if (out_raw_bytes != NULL) {
        *out_raw_bytes = 0;
    }
    if (buf == NULL || cap == 0) {
        return DG_NET_ERR_INVALID;
    }
    buf[0] = '\0';

    while (pos < cap - 1) {
        ssize_t n = dg_stream_recv_once(s, &ch, 1);
        if (n < 0) {
            if (out_raw_bytes != NULL) *out_raw_bytes = raw;
            buf[pos] = '\0';
            return n;
        }
        if (n == 0) {
            if (out_raw_bytes != NULL) *out_raw_bytes = raw;
            buf[pos] = '\0';
            return (pos > 0) ? (ssize_t)pos : DG_NET_ERR_CLOSED;
        }
        raw++;
        if (ch == '\n') {
            if (pos > 0 && buf[pos - 1] == '\r') {
                pos--;
            }
            buf[pos] = '\0';
            if (out_raw_bytes != NULL) *out_raw_bytes = raw;
            return (ssize_t)pos;
        }
        buf[pos++] = ch;
    }

    buf[pos] = '\0';
    if (out_raw_bytes != NULL) *out_raw_bytes = raw;
    return (ssize_t)pos;
}

/* =========================================================================
 * TCP Client Implementation
 * ========================================================================= */
struct dg_tcp_client {
    dg_sock_t sock;
};

static int dg_connect_with_timeout(dg_sock_t s, const struct sockaddr *sa,
                                   socklen_t salen, unsigned long timeout_ms)
{
    int rc;

    if (timeout_ms == 0) {
        rc = connect(s, sa, salen);
        return (rc == 0) ? DG_NET_OK : DG_NET_ERR_CONNECT;
    }

    if (dg_sock_set_nonblocking(s, 1) != 0) {
        return DG_NET_ERR_SOCKET;
    }

    rc = connect(s, sa, salen);
    if (rc != 0) {
        int e = dg_sock_err();
#if defined(_WIN32) || defined(_WIN64)
        int in_prog = (e == WSAEWOULDBLOCK || e == WSAEINPROGRESS);
#else
        int in_prog = (e == EINPROGRESS || e == EWOULDBLOCK);
#endif
        if (!in_prog) {
            (void)dg_sock_set_nonblocking(s, 0);
            return DG_NET_ERR_CONNECT;
        }

        {
            fd_set wfds;
            fd_set efds;
            struct timeval tv;
            int sel;
            int so_err = 0;
            socklen_t so_len = (socklen_t)sizeof(so_err);

            FD_ZERO(&wfds);
            FD_ZERO(&efds);
            FD_SET(s, &wfds);
            FD_SET(s, &efds);
            tv.tv_sec  = (long)(timeout_ms / 1000UL);
            tv.tv_usec = (long)((timeout_ms % 1000UL) * 1000UL);
#if defined(_WIN32) || defined(_WIN64)
            sel = select(0, NULL, &wfds, &efds, &tv);
#else
            sel = select(s + 1, NULL, &wfds, &efds, &tv);
#endif
            if (sel == 0) {
                (void)dg_sock_set_nonblocking(s, 0);
                return DG_NET_ERR_TIMEOUT;
            }
            if (sel < 0 ||
                getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&so_err, &so_len) != 0 ||
                so_err != 0) {
                (void)dg_sock_set_nonblocking(s, 0);
                return DG_NET_ERR_CONNECT;
            }
        }
    }

    (void)dg_sock_set_nonblocking(s, 0);
    return DG_NET_OK;
}

dg_tcp_client EXPORT *dg_tcp_client_connect(const char *host, unsigned short port,
                                            unsigned long timeout_ms)
{
    struct addrinfo *res = NULL;
    struct addrinfo *ai;
    dg_sock_t sock = DG_INVALID_SOCK;
    dg_tcp_client *client;

    if (host == NULL || host[0] == '\0' || port == 0) {
        return NULL;
    }
    if (dg_net_init() != DG_NET_OK) {
        return NULL;
    }
    if (dg_resolve_addr(host, port, SOCK_STREAM, DG_NET_AF_ANY, 0, &res) != DG_NET_OK) {
        dg_net_shutdown();
        return NULL;
    }

    for (ai = res; ai != NULL; ai = ai->ai_next) {
        dg_sock_t s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == DG_INVALID_SOCK) {
            continue;
        }
        if (dg_connect_with_timeout(s, ai->ai_addr, (socklen_t)ai->ai_addrlen, timeout_ms) == DG_NET_OK) {
            sock = s;
            break;
        }
        dg_sock_close_raw(s);
    }
    freeaddrinfo(res);

    if (sock == DG_INVALID_SOCK) {
        dg_net_shutdown();
        return NULL;
    }

    client = (dg_tcp_client *)g_dg_alloc.calloc_fn(1, sizeof(dg_tcp_client));
    if (client == NULL) {
        dg_sock_close_raw(sock);
        dg_net_shutdown();
        return NULL;
    }
    client->sock = sock;
    (void)dg_sock_set_nodelay_raw(sock, 1);
    return client;
}

int EXPORT dg_tcp_client_set_timeouts(dg_tcp_client *client,
                                      unsigned long recv_timeout_ms,
                                      unsigned long send_timeout_ms)
{
    if (client == NULL || client->sock == DG_INVALID_SOCK) {
        return DG_NET_ERR_INVALID;
    }
    if (dg_sock_set_timeout_opt(client->sock, SO_RCVTIMEO, recv_timeout_ms) != 0) {
        return DG_NET_ERR_SOCKET;
    }
    if (dg_sock_set_timeout_opt(client->sock, SO_SNDTIMEO, send_timeout_ms) != 0) {
        return DG_NET_ERR_SOCKET;
    }
    return DG_NET_OK;
}

int EXPORT dg_tcp_client_set_nodelay(dg_tcp_client *client, int nodelay)
{
    if (client == NULL || client->sock == DG_INVALID_SOCK) {
        return DG_NET_ERR_INVALID;
    }
    return dg_sock_set_nodelay_raw(client->sock, nodelay);
}

ssize_t EXPORT dg_tcp_client_send(dg_tcp_client *client, const void *data, size_t len)
{
    if (client == NULL) {
        return DG_NET_ERR_INVALID;
    }
    return dg_stream_send_once(client->sock, data, len);
}

int EXPORT dg_tcp_client_send_all(dg_tcp_client *client, const void *data, size_t len)
{
    if (client == NULL) {
        return DG_NET_ERR_INVALID;
    }
    return dg_stream_send_all(client->sock, data, len, NULL);
}

ssize_t EXPORT dg_tcp_client_recv(dg_tcp_client *client, void *buf, size_t cap)
{
    if (client == NULL) {
        return DG_NET_ERR_INVALID;
    }
    return dg_stream_recv_once(client->sock, buf, cap);
}

ssize_t EXPORT dg_tcp_client_recv_exact(dg_tcp_client *client, void *buf, size_t len)
{
    if (client == NULL) {
        return DG_NET_ERR_INVALID;
    }
    return dg_stream_recv_exact(client->sock, buf, len, NULL);
}

ssize_t EXPORT dg_tcp_client_recv_line(dg_tcp_client *client, char *buf, size_t cap)
{
    if (client == NULL) {
        return DG_NET_ERR_INVALID;
    }
    return dg_stream_recv_line(client->sock, buf, cap, NULL);
}

int EXPORT dg_tcp_client_get_peer(const dg_tcp_client *client, dg_net_addr *out)
{
    struct sockaddr_storage ss;
    socklen_t slen = (socklen_t)sizeof(ss);

    if (client == NULL || client->sock == DG_INVALID_SOCK || out == NULL) {
        return DG_NET_ERR_INVALID;
    }
    if (getpeername(client->sock, (struct sockaddr *)&ss, &slen) != 0) {
        return DG_NET_ERR_SOCKET;
    }
    dg_sockaddr_to_dgaddr((const struct sockaddr *)&ss, slen, out);
    return DG_NET_OK;
}

int EXPORT dg_tcp_client_get_local(const dg_tcp_client *client, dg_net_addr *out)
{
    struct sockaddr_storage ss;
    socklen_t slen = (socklen_t)sizeof(ss);

    if (client == NULL || client->sock == DG_INVALID_SOCK || out == NULL) {
        return DG_NET_ERR_INVALID;
    }
    if (getsockname(client->sock, (struct sockaddr *)&ss, &slen) != 0) {
        return DG_NET_ERR_SOCKET;
    }
    dg_sockaddr_to_dgaddr((const struct sockaddr *)&ss, slen, out);
    return DG_NET_OK;
}

int EXPORT dg_tcp_client_is_connected(const dg_tcp_client *client)
{
    return (client != NULL && client->sock != DG_INVALID_SOCK) ? 1 : 0;
}

void EXPORT dg_tcp_client_close(dg_tcp_client *client)
{
    if (client == NULL) {
        return;
    }
    if (client->sock != DG_INVALID_SOCK) {
        (void)shutdown(client->sock, DG_SHUT_BOTH);
        dg_sock_close_raw(client->sock);
        client->sock = DG_INVALID_SOCK;
    }
    g_dg_alloc.free_fn(client);
    dg_net_shutdown();
}

/* =========================================================================
 * Multithreaded TCP Server Implementation (built on dg_thread)
 * ========================================================================= */
struct dg_tcp_conn {
    dg_sock_t       sock;
    dg_net_addr     peer;
    dg_tcp_server  *server;
    struct dg_tcp_conn *next;
};

struct dg_tcp_server {
    char               bind_addr[DG_NET_ADDR_STRLEN];
    unsigned short     cfg_port;
    unsigned short     bound_port;
    int                family;
    int                backlog;
    size_t             worker_count;
    unsigned long      io_timeout_ms;
    int                reuse_addr;
    int                nodelay;
    dg_tcp_handler_fn  on_client;
    dg_tcp_error_fn    on_error;
    void              *user_ctx;

    dg_sock_t          listen_sock;
    dg_thread         *accept_thread;
    dg_thread        **workers;

    dg_mutex          *q_mtx;
    dg_event          *q_ev;
    dg_tcp_conn       *q_head;
    dg_tcp_conn       *q_tail;

    dg_mutex          *stats_mtx;
    dg_tcp_stats       stats;

    volatile int       running;
    volatile int       stop_flag;
};

static void dg_tcp_server_report_error(dg_tcp_server *srv, int err_code, int os_err)
{
    if (srv != NULL && srv->on_error != (dg_tcp_error_fn)0) {
        srv->on_error(srv, err_code, os_err, srv->user_ctx);
    }
}

static int dg_tcp_worker_loop(dg_thread *th, void *user_ctx)
{
    dg_tcp_server *srv = (dg_tcp_server *)user_ctx;
    (void)th;

    for (;;) {
        dg_tcp_conn *conn = NULL;

        dg_mutex_lock(srv->q_mtx);
        if (srv->q_head != NULL) {
            conn = srv->q_head;
            srv->q_head = conn->next;
            if (srv->q_head == NULL) {
                srv->q_tail = NULL;
                if (!srv->stop_flag) {
                    dg_event_reset(srv->q_ev);
                }
            }
            conn->next = NULL;
        } else if (srv->stop_flag) {
            dg_mutex_unlock(srv->q_mtx);
            break;
        }
        dg_mutex_unlock(srv->q_mtx);

        if (conn == NULL) {
            (void)dg_event_wait(srv->q_ev, 50UL);
            continue;
        }

        dg_mutex_lock(srv->stats_mtx);
        srv->stats.active_conns++;
        dg_mutex_unlock(srv->stats_mtx);

        if (srv->on_client != (dg_tcp_handler_fn)0) {
            srv->on_client(conn, srv->user_ctx);
        }

        if (conn->sock != DG_INVALID_SOCK) {
            (void)shutdown(conn->sock, DG_SHUT_BOTH);
            dg_sock_close_raw(conn->sock);
            conn->sock = DG_INVALID_SOCK;
        }
        g_dg_alloc.free_fn(conn);

        dg_mutex_lock(srv->stats_mtx);
        if (srv->stats.active_conns > 0) {
            srv->stats.active_conns--;
        }
        dg_mutex_unlock(srv->stats_mtx);
    }

    return 0;
}

static int dg_tcp_accept_loop(dg_thread *th, void *user_ctx)
{
    dg_tcp_server *srv = (dg_tcp_server *)user_ctx;
    (void)th;

    while (!srv->stop_flag) {
        int sel = dg_sock_select_read(srv->listen_sock, 50UL);
        if (sel == 0) {
            continue;
        }
        if (sel < 0) {
            int e = dg_sock_err();
            if (srv->stop_flag) {
                break;
            }
            if (!dg_sock_is_eintr(e)) {
                dg_tcp_server_report_error(srv, DG_NET_ERR_IO, e);
                dg_thread_sleep_ms(10UL);
            }
            continue;
        }

        {
            struct sockaddr_storage ss;
            socklen_t slen = (socklen_t)sizeof(ss);
            dg_sock_t csock = accept(srv->listen_sock, (struct sockaddr *)&ss, &slen);
            dg_tcp_conn *conn;

            if (csock == DG_INVALID_SOCK) {
                int e = dg_sock_err();
                if (srv->stop_flag) {
                    break;
                }
                if (!dg_sock_is_eintr(e)) {
                    dg_tcp_server_report_error(srv, DG_NET_ERR_IO, e);
                }
                continue;
            }

            if (srv->nodelay) {
                (void)dg_sock_set_nodelay_raw(csock, 1);
            }
            if (srv->io_timeout_ms > 0) {
                (void)dg_sock_set_timeout_opt(csock, SO_RCVTIMEO, srv->io_timeout_ms);
                (void)dg_sock_set_timeout_opt(csock, SO_SNDTIMEO, srv->io_timeout_ms);
            }

            conn = (dg_tcp_conn *)g_dg_alloc.calloc_fn(1, sizeof(dg_tcp_conn));
            if (conn == NULL) {
                dg_sock_close_raw(csock);
                dg_tcp_server_report_error(srv, DG_NET_ERR_NOMEM, 0);
                continue;
            }
            conn->sock   = csock;
            conn->server = srv;
            dg_sockaddr_to_dgaddr((const struct sockaddr *)&ss, slen, &conn->peer);

            dg_mutex_lock(srv->stats_mtx);
            srv->stats.total_accepted++;
            dg_mutex_unlock(srv->stats_mtx);

            dg_mutex_lock(srv->q_mtx);
            if (srv->q_tail != NULL) {
                srv->q_tail->next = conn;
                srv->q_tail = conn;
            } else {
                srv->q_head = conn;
                srv->q_tail = conn;
            }
            dg_event_set(srv->q_ev);
            dg_mutex_unlock(srv->q_mtx);
        }
    }

    return 0;
}

void EXPORT dg_tcp_server_config_init(dg_tcp_server_config *cfg)
{
    if (cfg == NULL) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->bind_addr      = NULL;
    cfg->port           = 0;
    cfg->family         = DG_NET_AF_IPV4;
    cfg->backlog        = DG_NET_DEFAULT_BACKLOG;
    cfg->worker_threads = DG_NET_DEFAULT_WORKERS;
    cfg->io_timeout_ms  = 0;
    cfg->reuse_addr     = 1;
    cfg->nodelay        = 1;
}

dg_tcp_server EXPORT *dg_tcp_server_create(const dg_tcp_server_config *cfg)
{
    dg_tcp_server *srv;

    if (cfg == NULL || cfg->on_client == (dg_tcp_handler_fn)0) {
        return NULL;
    }
    if (dg_net_init() != DG_NET_OK) {
        return NULL;
    }

    srv = (dg_tcp_server *)g_dg_alloc.calloc_fn(1, sizeof(dg_tcp_server));
    if (srv == NULL) {
        dg_net_shutdown();
        return NULL;
    }

    if (cfg->bind_addr != NULL && cfg->bind_addr[0] != '\0') {
        size_t blen = strlen(cfg->bind_addr);
        if (blen >= sizeof(srv->bind_addr)) {
            blen = sizeof(srv->bind_addr) - 1;
        }
        memcpy(srv->bind_addr, cfg->bind_addr, blen);
        srv->bind_addr[blen] = '\0';
    }

    srv->cfg_port      = cfg->port;
    srv->family        = (cfg->family == DG_NET_AF_IPV6 || cfg->family == DG_NET_AF_ANY)
                         ? cfg->family : DG_NET_AF_IPV4;
    srv->backlog       = (cfg->backlog > 0) ? cfg->backlog : DG_NET_DEFAULT_BACKLOG;
    srv->worker_count  = (cfg->worker_threads > 0) ? cfg->worker_threads : DG_NET_DEFAULT_WORKERS;
    srv->io_timeout_ms = cfg->io_timeout_ms;
    srv->reuse_addr    = cfg->reuse_addr ? 1 : 0;
    srv->nodelay       = cfg->nodelay ? 1 : 0;
    srv->on_client     = cfg->on_client;
    srv->on_error      = cfg->on_error;
    srv->user_ctx      = cfg->user_ctx;
    srv->listen_sock   = DG_INVALID_SOCK;

    srv->q_mtx     = dg_mutex_create();
    srv->stats_mtx = dg_mutex_create();
    srv->q_ev      = dg_event_create(1, 0); /* manual-reset event */
    srv->workers   = (dg_thread **)g_dg_alloc.calloc_fn(srv->worker_count, sizeof(dg_thread *));

    if (srv->q_mtx == NULL || srv->stats_mtx == NULL ||
        srv->q_ev == NULL || srv->workers == NULL) {
        dg_tcp_server_destroy(srv);
        return NULL;
    }
    return srv;
}

int EXPORT dg_tcp_server_start(dg_tcp_server *srv)
{
    struct addrinfo *res = NULL;
    struct addrinfo *ai;
    dg_sock_t lsock = DG_INVALID_SOCK;
    struct sockaddr_storage bound_ss;
    socklen_t bound_len = (socklen_t)sizeof(bound_ss);
    size_t i;

    if (srv == NULL) {
        return DG_NET_ERR_INVALID;
    }
    if (srv->running) {
        return DG_NET_OK;
    }

    if (dg_resolve_addr(srv->bind_addr[0] ? srv->bind_addr : NULL,
                        srv->cfg_port, SOCK_STREAM, srv->family, 1, &res) != DG_NET_OK) {
        return DG_NET_ERR_RESOLVE;
    }

    for (ai = res; ai != NULL; ai = ai->ai_next) {
        dg_sock_t s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == DG_INVALID_SOCK) {
            continue;
        }
        if (srv->reuse_addr) {
            (void)dg_sock_set_reuse_raw(s, 1);
        }
        if (bind(s, ai->ai_addr, (socklen_t)ai->ai_addrlen) == 0) {
            lsock = s;
            break;
        }
        dg_sock_close_raw(s);
    }
    freeaddrinfo(res);

    if (lsock == DG_INVALID_SOCK) {
        return DG_NET_ERR_BIND;
    }

    if (listen(lsock, srv->backlog) != 0) {
        dg_sock_close_raw(lsock);
        return DG_NET_ERR_LISTEN;
    }

    if (getsockname(lsock, (struct sockaddr *)&bound_ss, &bound_len) == 0) {
        dg_net_addr tmp;
        dg_sockaddr_to_dgaddr((const struct sockaddr *)&bound_ss, bound_len, &tmp);
        srv->bound_port = tmp.port;
    } else {
        srv->bound_port = srv->cfg_port;
    }

    srv->listen_sock = lsock;
    srv->stop_flag   = 0;
    dg_event_reset(srv->q_ev);

    /* Launch worker pool threads */
    for (i = 0; i < srv->worker_count; i++) {
        srv->workers[i] = dg_thread_create_oneshot(dg_tcp_worker_loop, NULL, srv, 0);
        if (srv->workers[i] == NULL) {
            srv->running = 1;
            dg_tcp_server_stop(srv);
            return DG_NET_ERR_THREAD;
        }
    }

    /* Launch dedicated acceptor thread */
    srv->accept_thread = dg_thread_create_oneshot(dg_tcp_accept_loop, NULL, srv, 0);
    if (srv->accept_thread == NULL) {
        srv->running = 1;
        dg_tcp_server_stop(srv);
        return DG_NET_ERR_THREAD;
    }

    srv->running = 1;
    return DG_NET_OK;
}

void EXPORT dg_tcp_server_stop(dg_tcp_server *srv)
{
    size_t i;
    dg_tcp_conn *c;

    if (srv == NULL) {
        return;
    }

    srv->stop_flag = 1;

    /* Join acceptor thread first so no new connections are enqueued */
    if (srv->accept_thread != NULL) {
        (void)dg_thread_join(srv->accept_thread, DG_WAIT_INFINITE);
        dg_thread_destroy(srv->accept_thread);
        srv->accept_thread = NULL;
    }

    if (srv->listen_sock != DG_INVALID_SOCK) {
        dg_sock_close_raw(srv->listen_sock);
        srv->listen_sock = DG_INVALID_SOCK;
    }

    /* Wake all idle workers so they drain and exit */
    if (srv->q_mtx != NULL && srv->q_ev != NULL) {
        dg_mutex_lock(srv->q_mtx);
        dg_event_set(srv->q_ev);
        dg_mutex_unlock(srv->q_mtx);
    }

    if (srv->workers != NULL) {
        for (i = 0; i < srv->worker_count; i++) {
            if (srv->workers[i] != NULL) {
                (void)dg_thread_join(srv->workers[i], DG_WAIT_INFINITE);
                dg_thread_destroy(srv->workers[i]);
                srv->workers[i] = NULL;
            }
        }
    }

    /* Release any leftover queued connections (safety cleanup) */
    if (srv->q_mtx != NULL) {
        dg_mutex_lock(srv->q_mtx);
        while (srv->q_head != NULL) {
            c = srv->q_head;
            srv->q_head = c->next;
            if (c->sock != DG_INVALID_SOCK) {
                dg_sock_close_raw(c->sock);
            }
            g_dg_alloc.free_fn(c);
        }
        srv->q_tail = NULL;
        dg_mutex_unlock(srv->q_mtx);
    }

    srv->running = 0;
}

void EXPORT dg_tcp_server_destroy(dg_tcp_server *srv)
{
    if (srv == NULL) {
        return;
    }
    dg_tcp_server_stop(srv);
    if (srv->workers != NULL) {
        g_dg_alloc.free_fn(srv->workers);
    }
    if (srv->q_ev != NULL) {
        dg_event_destroy(srv->q_ev);
    }
    if (srv->q_mtx != NULL) {
        dg_mutex_destroy(srv->q_mtx);
    }
    if (srv->stats_mtx != NULL) {
        dg_mutex_destroy(srv->stats_mtx);
    }
    g_dg_alloc.free_fn(srv);
    dg_net_shutdown();
}

int EXPORT dg_tcp_server_is_running(const dg_tcp_server *srv)
{
    return (srv != NULL && srv->running) ? 1 : 0;
}

unsigned short EXPORT dg_tcp_server_port(const dg_tcp_server *srv)
{
    return (srv != NULL) ? srv->bound_port : 0;
}

int EXPORT dg_tcp_server_get_stats(const dg_tcp_server *srv, dg_tcp_stats *out)
{
    if (srv == NULL || out == NULL) {
        return DG_NET_ERR_INVALID;
    }
    dg_mutex_lock(srv->stats_mtx);
    *out = srv->stats;
    dg_mutex_unlock(srv->stats_mtx);
    return DG_NET_OK;
}

void EXPORT dg_tcp_server_set_user_ctx(dg_tcp_server *srv, void *user_ctx)
{
    if (srv != NULL) {
        srv->user_ctx = user_ctx;
    }
}

void EXPORT *dg_tcp_server_get_user_ctx(const dg_tcp_server *srv)
{
    return (srv != NULL) ? srv->user_ctx : NULL;
}

/* --- Server-side accepted connection I/O --- */
ssize_t EXPORT dg_tcp_conn_send(dg_tcp_conn *conn, const void *data, size_t len)
{
    ssize_t n;
    if (conn == NULL) {
        return DG_NET_ERR_INVALID;
    }
    n = dg_stream_send_once(conn->sock, data, len);
    if (n > 0 && conn->server != NULL) {
        dg_mutex_lock(conn->server->stats_mtx);
        conn->server->stats.bytes_out += (dg_dt_u64)n;
        dg_mutex_unlock(conn->server->stats_mtx);
    }
    return n;
}

int EXPORT dg_tcp_conn_send_all(dg_tcp_conn *conn, const void *data, size_t len)
{
    size_t sent = 0;
    int rc;
    if (conn == NULL) {
        return DG_NET_ERR_INVALID;
    }
    rc = dg_stream_send_all(conn->sock, data, len, &sent);
    if (sent > 0 && conn->server != NULL) {
        dg_mutex_lock(conn->server->stats_mtx);
        conn->server->stats.bytes_out += (dg_dt_u64)sent;
        dg_mutex_unlock(conn->server->stats_mtx);
    }
    return rc;
}

ssize_t EXPORT dg_tcp_conn_recv(dg_tcp_conn *conn, void *buf, size_t cap)
{
    ssize_t n;
    if (conn == NULL) {
        return DG_NET_ERR_INVALID;
    }
    n = dg_stream_recv_once(conn->sock, buf, cap);
    if (n > 0 && conn->server != NULL) {
        dg_mutex_lock(conn->server->stats_mtx);
        conn->server->stats.bytes_in += (dg_dt_u64)n;
        dg_mutex_unlock(conn->server->stats_mtx);
    }
    return n;
}

ssize_t EXPORT dg_tcp_conn_recv_exact(dg_tcp_conn *conn, void *buf, size_t len)
{
    size_t got = 0;
    ssize_t rc;
    if (conn == NULL) {
        return DG_NET_ERR_INVALID;
    }
    rc = dg_stream_recv_exact(conn->sock, buf, len, &got);
    if (got > 0 && conn->server != NULL) {
        dg_mutex_lock(conn->server->stats_mtx);
        conn->server->stats.bytes_in += (dg_dt_u64)got;
        dg_mutex_unlock(conn->server->stats_mtx);
    }
    return rc;
}

ssize_t EXPORT dg_tcp_conn_recv_line(dg_tcp_conn *conn, char *buf, size_t cap)
{
    size_t raw = 0;
    ssize_t rc;
    if (conn == NULL) {
        return DG_NET_ERR_INVALID;
    }
    rc = dg_stream_recv_line(conn->sock, buf, cap, &raw);
    if (raw > 0 && conn->server != NULL) {
        dg_mutex_lock(conn->server->stats_mtx);
        conn->server->stats.bytes_in += (dg_dt_u64)raw;
        dg_mutex_unlock(conn->server->stats_mtx);
    }
    return rc;
}

int EXPORT dg_tcp_conn_get_peer(const dg_tcp_conn *conn, dg_net_addr *out)
{
    if (conn == NULL || out == NULL) {
        return DG_NET_ERR_INVALID;
    }
    *out = conn->peer;
    return DG_NET_OK;
}

int EXPORT dg_tcp_conn_should_stop(const dg_tcp_conn *conn)
{
    return (conn == NULL || conn->server == NULL || conn->server->stop_flag) ? 1 : 0;
}

void EXPORT dg_tcp_conn_close(dg_tcp_conn *conn)
{
    if (conn != NULL && conn->sock != DG_INVALID_SOCK) {
        (void)shutdown(conn->sock, DG_SHUT_BOTH);
        dg_sock_close_raw(conn->sock);
        conn->sock = DG_INVALID_SOCK;
    }
}

/* =========================================================================
 * UDP Client Implementation
 * ========================================================================= */
struct dg_udp_client {
    dg_sock_t sock;
    int       family;
};

dg_udp_client EXPORT *dg_udp_client_create(int family)
{
    dg_udp_client *client;
    int af;
    dg_sock_t s;

    if (dg_net_init() != DG_NET_OK) {
        return NULL;
    }

    af = (family == DG_NET_AF_IPV6) ? AF_INET6 : AF_INET;
    s = socket(af, SOCK_DGRAM, IPPROTO_UDP);
    if (s == DG_INVALID_SOCK) {
        dg_net_shutdown();
        return NULL;
    }

    client = (dg_udp_client *)g_dg_alloc.calloc_fn(1, sizeof(dg_udp_client));
    if (client == NULL) {
        dg_sock_close_raw(s);
        dg_net_shutdown();
        return NULL;
    }
    client->sock   = s;
    client->family = (af == AF_INET6) ? DG_NET_AF_IPV6 : DG_NET_AF_IPV4;
    return client;
}

int EXPORT dg_udp_client_bind(dg_udp_client *client, const char *bind_addr, unsigned short port)
{
    struct addrinfo *res = NULL;
    int rc;

    if (client == NULL || client->sock == DG_INVALID_SOCK) {
        return DG_NET_ERR_INVALID;
    }
    if (dg_resolve_addr(bind_addr, port, SOCK_DGRAM, client->family, 1, &res) != DG_NET_OK) {
        return DG_NET_ERR_RESOLVE;
    }
    rc = (bind(client->sock, res->ai_addr, (socklen_t)res->ai_addrlen) == 0)
         ? DG_NET_OK : DG_NET_ERR_BIND;
    freeaddrinfo(res);
    return rc;
}

int EXPORT dg_udp_client_set_timeouts(dg_udp_client *client,
                                      unsigned long recv_timeout_ms,
                                      unsigned long send_timeout_ms)
{
    if (client == NULL || client->sock == DG_INVALID_SOCK) {
        return DG_NET_ERR_INVALID;
    }
    if (dg_sock_set_timeout_opt(client->sock, SO_RCVTIMEO, recv_timeout_ms) != 0) {
        return DG_NET_ERR_SOCKET;
    }
    if (dg_sock_set_timeout_opt(client->sock, SO_SNDTIMEO, send_timeout_ms) != 0) {
        return DG_NET_ERR_SOCKET;
    }
    return DG_NET_OK;
}

int EXPORT dg_udp_client_set_broadcast(dg_udp_client *client, int enable)
{
    if (client == NULL || client->sock == DG_INVALID_SOCK) {
        return DG_NET_ERR_INVALID;
    }
    return dg_sock_set_broadcast_raw(client->sock, enable);
}

static ssize_t dg_dgram_sendto_host(dg_sock_t s, int family, const char *host,
                                    unsigned short port, const void *data, size_t len)
{
    struct addrinfo *res = NULL;
    int chunk;
    int n;

    if (s == DG_INVALID_SOCK) {
        return DG_NET_ERR_CLOSED;
    }
    if (host == NULL || host[0] == '\0' || port == 0 || (len > 0 && data == NULL)) {
        return DG_NET_ERR_INVALID;
    }
    if (dg_resolve_addr(host, port, SOCK_DGRAM, family, 0, &res) != DG_NET_OK) {
        return DG_NET_ERR_RESOLVE;
    }

    chunk = (len > (size_t)INT_MAX) ? INT_MAX : (int)len;
    for (;;) {
        n = (int)sendto(s, (const char *)(data != NULL ? data : ""), chunk, 0,
                        res->ai_addr, (socklen_t)res->ai_addrlen);
        if (n >= 0) {
            freeaddrinfo(res);
            return (ssize_t)n;
        }
        {
            int e = dg_sock_err();
            if (dg_sock_is_eintr(e)) {
                continue;
            }
            freeaddrinfo(res);
            return dg_sock_is_timeout(e) ? DG_NET_ERR_TIMEOUT : DG_NET_ERR_IO;
        }
    }
}

ssize_t EXPORT dg_udp_client_sendto(dg_udp_client *client, const char *host,
                                    unsigned short port, const void *data, size_t len)
{
    if (client == NULL) {
        return DG_NET_ERR_INVALID;
    }
    return dg_dgram_sendto_host(client->sock, client->family, host, port, data, len);
}

ssize_t EXPORT dg_udp_client_recvfrom(dg_udp_client *client, void *buf, size_t cap,
                                      dg_net_addr *out_sender)
{
    struct sockaddr_storage ss;
    socklen_t slen;
    int chunk;
    int n;

    if (client == NULL || client->sock == DG_INVALID_SOCK || (cap > 0 && buf == NULL)) {
        return DG_NET_ERR_INVALID;
    }

    chunk = (cap > (size_t)INT_MAX) ? INT_MAX : (int)cap;
    for (;;) {
        slen = (socklen_t)sizeof(ss);
        n = (int)recvfrom(client->sock, (char *)buf, chunk, 0,
                          (struct sockaddr *)&ss, &slen);
        if (n >= 0) {
            if (out_sender != NULL) {
                dg_sockaddr_to_dgaddr((const struct sockaddr *)&ss, slen, out_sender);
            }
            return (ssize_t)n;
        }
        {
            int e = dg_sock_err();
            if (dg_sock_is_eintr(e)) {
                continue;
            }
            return dg_sock_is_timeout(e) ? DG_NET_ERR_TIMEOUT : DG_NET_ERR_IO;
        }
    }
}

int EXPORT dg_udp_client_get_local(const dg_udp_client *client, dg_net_addr *out)
{
    struct sockaddr_storage ss;
    socklen_t slen = (socklen_t)sizeof(ss);

    if (client == NULL || client->sock == DG_INVALID_SOCK || out == NULL) {
        return DG_NET_ERR_INVALID;
    }
    if (getsockname(client->sock, (struct sockaddr *)&ss, &slen) != 0) {
        return DG_NET_ERR_SOCKET;
    }
    dg_sockaddr_to_dgaddr((const struct sockaddr *)&ss, slen, out);
    return DG_NET_OK;
}

void EXPORT dg_udp_client_close(dg_udp_client *client)
{
    if (client == NULL) {
        return;
    }
    if (client->sock != DG_INVALID_SOCK) {
        dg_sock_close_raw(client->sock);
        client->sock = DG_INVALID_SOCK;
    }
    g_dg_alloc.free_fn(client);
    dg_net_shutdown();
}

/* =========================================================================
 * Multithreaded UDP Server Implementation (built on dg_thread)
 * ========================================================================= */
typedef struct dg_udp_packet {
    dg_net_addr           sender;
    size_t                len;
    struct dg_udp_packet *next;
    unsigned char         data[1]; /* Flexible payload allocated via sizeof + len */
} dg_udp_packet;

struct dg_udp_server {
    char               bind_addr[DG_NET_ADDR_STRLEN];
    unsigned short     cfg_port;
    unsigned short     bound_port;
    int                family;
    size_t             worker_count;
    size_t             max_dgram_size;
    size_t             max_queue_depth;
    int                reuse_addr;
    int                broadcast;
    dg_udp_handler_fn  on_datagram;
    dg_udp_error_fn    on_error;
    void              *user_ctx;

    dg_sock_t          sock;
    dg_thread         *recv_thread;
    dg_thread        **workers;

    dg_mutex          *q_mtx;
    dg_event          *q_ev;
    dg_udp_packet     *q_head;
    dg_udp_packet     *q_tail;
    size_t             q_len;

    dg_mutex          *send_mtx;
    dg_mutex          *stats_mtx;
    dg_udp_stats       stats;

    volatile int       running;
    volatile int       stop_flag;
};

static void dg_udp_server_report_error(dg_udp_server *srv, int err_code, int os_err)
{
    if (srv != NULL && srv->on_error != (dg_udp_error_fn)0) {
        srv->on_error(srv, err_code, os_err, srv->user_ctx);
    }
}

static int dg_udp_worker_loop(dg_thread *th, void *user_ctx)
{
    dg_udp_server *srv = (dg_udp_server *)user_ctx;
    (void)th;

    for (;;) {
        dg_udp_packet *pkt = NULL;

        dg_mutex_lock(srv->q_mtx);
        if (srv->q_head != NULL) {
            pkt = srv->q_head;
            srv->q_head = pkt->next;
            if (srv->q_head == NULL) {
                srv->q_tail = NULL;
                if (!srv->stop_flag) {
                    dg_event_reset(srv->q_ev);
                }
            }
            if (srv->q_len > 0) {
                srv->q_len--;
            }
            pkt->next = NULL;
        } else if (srv->stop_flag) {
            dg_mutex_unlock(srv->q_mtx);
            break;
        }
        dg_mutex_unlock(srv->q_mtx);

        if (pkt == NULL) {
            (void)dg_event_wait(srv->q_ev, 50UL);
            continue;
        }

        if (srv->on_datagram != (dg_udp_handler_fn)0) {
            srv->on_datagram(srv, &pkt->sender, pkt->data, pkt->len, srv->user_ctx);
        }
        g_dg_alloc.free_fn(pkt);
    }

    return 0;
}

static int dg_udp_recv_loop(dg_thread *th, void *user_ctx)
{
    dg_udp_server *srv = (dg_udp_server *)user_ctx;
    unsigned char *scratch;
    (void)th;

    scratch = (unsigned char *)g_dg_alloc.malloc_fn(srv->max_dgram_size);
    if (scratch == NULL) {
        dg_udp_server_report_error(srv, DG_NET_ERR_NOMEM, 0);
        return -1;
    }

    while (!srv->stop_flag) {
        int sel = dg_sock_select_read(srv->sock, 50UL);
        if (sel == 0) {
            continue;
        }
        if (sel < 0) {
            int e = dg_sock_err();
            if (srv->stop_flag) {
                break;
            }
            if (!dg_sock_is_eintr(e)) {
                dg_udp_server_report_error(srv, DG_NET_ERR_IO, e);
                dg_thread_sleep_ms(10UL);
            }
            continue;
        }

        {
            struct sockaddr_storage ss;
            socklen_t slen = (socklen_t)sizeof(ss);
            int n = (int)recvfrom(srv->sock, (char *)scratch, (int)srv->max_dgram_size,
                                  0, (struct sockaddr *)&ss, &slen);
            dg_udp_packet *pkt;

            if (n < 0) {
                int e = dg_sock_err();
                if (srv->stop_flag) {
                    break;
                }
#if defined(_WIN32) || defined(_WIN64)
                /* Ignore ICMP Port Unreachable noise on Windows UDP sockets */
                if (e == WSAECONNRESET) {
                    continue;
                }
#endif
                if (!dg_sock_is_eintr(e)) {
                    dg_udp_server_report_error(srv, DG_NET_ERR_IO, e);
                }
                continue;
            }

            dg_mutex_lock(srv->stats_mtx);
            srv->stats.datagrams_in++;
            srv->stats.bytes_in += (dg_dt_u64)n;
            dg_mutex_unlock(srv->stats_mtx);

            /* Check bounded queue depth before allocating packet */
            dg_mutex_lock(srv->q_mtx);
            if (srv->q_len >= srv->max_queue_depth) {
                dg_mutex_unlock(srv->q_mtx);
                dg_mutex_lock(srv->stats_mtx);
                srv->stats.datagrams_dropped++;
                dg_mutex_unlock(srv->stats_mtx);
                continue;
            }
            dg_mutex_unlock(srv->q_mtx);

            pkt = (dg_udp_packet *)g_dg_alloc.malloc_fn(sizeof(dg_udp_packet) + (size_t)n);
            if (pkt == NULL) {
                dg_mutex_lock(srv->stats_mtx);
                srv->stats.datagrams_dropped++;
                dg_mutex_unlock(srv->stats_mtx);
                continue;
            }
            dg_sockaddr_to_dgaddr((const struct sockaddr *)&ss, slen, &pkt->sender);
            pkt->len  = (size_t)n;
            pkt->next = NULL;
            if (n > 0) {
                memcpy(pkt->data, scratch, (size_t)n);
            }
            pkt->data[(size_t)n] = 0;

            dg_mutex_lock(srv->q_mtx);
            if (srv->q_tail != NULL) {
                srv->q_tail->next = pkt;
                srv->q_tail = pkt;
            } else {
                srv->q_head = pkt;
                srv->q_tail = pkt;
            }
            srv->q_len++;
            dg_event_set(srv->q_ev);
            dg_mutex_unlock(srv->q_mtx);
        }
    }

    g_dg_alloc.free_fn(scratch);
    return 0;
}

void EXPORT dg_udp_server_config_init(dg_udp_server_config *cfg)
{
    if (cfg == NULL) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->bind_addr         = NULL;
    cfg->port              = 0;
    cfg->family            = DG_NET_AF_IPV4;
    cfg->worker_threads    = DG_NET_DEFAULT_WORKERS;
    cfg->max_datagram_size = DG_NET_UDP_DEFAULT_MAX;
    cfg->max_queue_depth   = DG_NET_UDP_DEFAULT_QMAX;
    cfg->reuse_addr        = 1;
    cfg->broadcast         = 0;
}

dg_udp_server EXPORT *dg_udp_server_create(const dg_udp_server_config *cfg)
{
    dg_udp_server *srv;

    if (cfg == NULL || cfg->on_datagram == (dg_udp_handler_fn)0) {
        return NULL;
    }
    if (dg_net_init() != DG_NET_OK) {
        return NULL;
    }

    srv = (dg_udp_server *)g_dg_alloc.calloc_fn(1, sizeof(dg_udp_server));
    if (srv == NULL) {
        dg_net_shutdown();
        return NULL;
    }

    if (cfg->bind_addr != NULL && cfg->bind_addr[0] != '\0') {
        size_t blen = strlen(cfg->bind_addr);
        if (blen >= sizeof(srv->bind_addr)) {
            blen = sizeof(srv->bind_addr) - 1;
        }
        memcpy(srv->bind_addr, cfg->bind_addr, blen);
        srv->bind_addr[blen] = '\0';
    }

    srv->cfg_port        = cfg->port;
    srv->family          = (cfg->family == DG_NET_AF_IPV6 || cfg->family == DG_NET_AF_ANY)
                           ? cfg->family : DG_NET_AF_IPV4;
    srv->worker_count    = (cfg->worker_threads > 0) ? cfg->worker_threads : DG_NET_DEFAULT_WORKERS;
    srv->max_dgram_size  = (cfg->max_datagram_size > 0) ? cfg->max_datagram_size : DG_NET_UDP_DEFAULT_MAX;
    if (srv->max_dgram_size > 65535UL) {
        srv->max_dgram_size = 65535UL;
    }
    srv->max_queue_depth = (cfg->max_queue_depth > 0) ? cfg->max_queue_depth : DG_NET_UDP_DEFAULT_QMAX;
    srv->reuse_addr      = cfg->reuse_addr ? 1 : 0;
    srv->broadcast       = cfg->broadcast ? 1 : 0;
    srv->on_datagram     = cfg->on_datagram;
    srv->on_error        = cfg->on_error;
    srv->user_ctx        = cfg->user_ctx;
    srv->sock            = DG_INVALID_SOCK;

    srv->q_mtx     = dg_mutex_create();
    srv->send_mtx  = dg_mutex_create();
    srv->stats_mtx = dg_mutex_create();
    srv->q_ev      = dg_event_create(1, 0);
    srv->workers   = (dg_thread **)g_dg_alloc.calloc_fn(srv->worker_count, sizeof(dg_thread *));

    if (srv->q_mtx == NULL || srv->send_mtx == NULL || srv->stats_mtx == NULL ||
        srv->q_ev == NULL || srv->workers == NULL) {
        dg_udp_server_destroy(srv);
        return NULL;
    }
    return srv;
}

int EXPORT dg_udp_server_start(dg_udp_server *srv)
{
    struct addrinfo *res = NULL;
    struct addrinfo *ai;
    dg_sock_t usock = DG_INVALID_SOCK;
    struct sockaddr_storage bound_ss;
    socklen_t bound_len = (socklen_t)sizeof(bound_ss);
    size_t i;

    if (srv == NULL) {
        return DG_NET_ERR_INVALID;
    }
    if (srv->running) {
        return DG_NET_OK;
    }

    if (dg_resolve_addr(srv->bind_addr[0] ? srv->bind_addr : NULL,
                        srv->cfg_port, SOCK_DGRAM, srv->family, 1, &res) != DG_NET_OK) {
        return DG_NET_ERR_RESOLVE;
    }

    for (ai = res; ai != NULL; ai = ai->ai_next) {
        dg_sock_t s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (s == DG_INVALID_SOCK) {
            continue;
        }
        if (srv->reuse_addr) {
            (void)dg_sock_set_reuse_raw(s, 1);
        }
        if (srv->broadcast) {
            (void)dg_sock_set_broadcast_raw(s, 1);
        }
        if (bind(s, ai->ai_addr, (socklen_t)ai->ai_addrlen) == 0) {
            usock = s;
            srv->family = (ai->ai_family == AF_INET6) ? DG_NET_AF_IPV6 : DG_NET_AF_IPV4;
            break;
        }
        dg_sock_close_raw(s);
    }
    freeaddrinfo(res);

    if (usock == DG_INVALID_SOCK) {
        return DG_NET_ERR_BIND;
    }

    if (getsockname(usock, (struct sockaddr *)&bound_ss, &bound_len) == 0) {
        dg_net_addr tmp;
        dg_sockaddr_to_dgaddr((const struct sockaddr *)&bound_ss, bound_len, &tmp);
        srv->bound_port = tmp.port;
    } else {
        srv->bound_port = srv->cfg_port;
    }

    srv->sock      = usock;
    srv->stop_flag = 0;
    dg_event_reset(srv->q_ev);

    for (i = 0; i < srv->worker_count; i++) {
        srv->workers[i] = dg_thread_create_oneshot(dg_udp_worker_loop, NULL, srv, 0);
        if (srv->workers[i] == NULL) {
            srv->running = 1;
            dg_udp_server_stop(srv);
            return DG_NET_ERR_THREAD;
        }
    }

    srv->recv_thread = dg_thread_create_oneshot(dg_udp_recv_loop, NULL, srv, 0);
    if (srv->recv_thread == NULL) {
        srv->running = 1;
        dg_udp_server_stop(srv);
        return DG_NET_ERR_THREAD;
    }

    srv->running = 1;
    return DG_NET_OK;
}

void EXPORT dg_udp_server_stop(dg_udp_server *srv)
{
    size_t i;
    dg_udp_packet *pkt;

    if (srv == NULL) {
        return;
    }

    srv->stop_flag = 1;

    if (srv->recv_thread != NULL) {
        (void)dg_thread_join(srv->recv_thread, DG_WAIT_INFINITE);
        dg_thread_destroy(srv->recv_thread);
        srv->recv_thread = NULL;
    }

    if (srv->q_mtx != NULL && srv->q_ev != NULL) {
        dg_mutex_lock(srv->q_mtx);
        dg_event_set(srv->q_ev);
        dg_mutex_unlock(srv->q_mtx);
    }

    if (srv->workers != NULL) {
        for (i = 0; i < srv->worker_count; i++) {
            if (srv->workers[i] != NULL) {
                (void)dg_thread_join(srv->workers[i], DG_WAIT_INFINITE);
                dg_thread_destroy(srv->workers[i]);
                srv->workers[i] = NULL;
            }
        }
    }

    if (srv->sock != DG_INVALID_SOCK) {
        dg_sock_close_raw(srv->sock);
        srv->sock = DG_INVALID_SOCK;
    }

    if (srv->q_mtx != NULL) {
        dg_mutex_lock(srv->q_mtx);
        while (srv->q_head != NULL) {
            pkt = srv->q_head;
            srv->q_head = pkt->next;
            g_dg_alloc.free_fn(pkt);
        }
        srv->q_tail = NULL;
        srv->q_len  = 0;
        dg_mutex_unlock(srv->q_mtx);
    }

    srv->running = 0;
}

void EXPORT dg_udp_server_destroy(dg_udp_server *srv)
{
    if (srv == NULL) {
        return;
    }
    dg_udp_server_stop(srv);
    if (srv->workers != NULL) {
        g_dg_alloc.free_fn(srv->workers);
    }
    if (srv->q_ev != NULL) {
        dg_event_destroy(srv->q_ev);
    }
    if (srv->q_mtx != NULL) {
        dg_mutex_destroy(srv->q_mtx);
    }
    if (srv->send_mtx != NULL) {
        dg_mutex_destroy(srv->send_mtx);
    }
    if (srv->stats_mtx != NULL) {
        dg_mutex_destroy(srv->stats_mtx);
    }
    g_dg_alloc.free_fn(srv);
    dg_net_shutdown();
}

ssize_t EXPORT dg_udp_server_sendto_host(dg_udp_server *srv, const char *host,
                                         unsigned short port, const void *data, size_t len)
{
    ssize_t n;

    if (srv == NULL || srv->sock == DG_INVALID_SOCK) {
        return DG_NET_ERR_INVALID;
    }

    dg_mutex_lock(srv->send_mtx);
    n = dg_dgram_sendto_host(srv->sock, srv->family, host, port, data, len);
    dg_mutex_unlock(srv->send_mtx);

    if (n >= 0) {
        dg_mutex_lock(srv->stats_mtx);
        srv->stats.datagrams_out++;
        srv->stats.bytes_out += (dg_dt_u64)n;
        dg_mutex_unlock(srv->stats_mtx);
    }
    return n;
}

ssize_t EXPORT dg_udp_server_sendto(dg_udp_server *srv, const dg_net_addr *dest,
                                    const void *data, size_t len)
{
    if (srv == NULL || dest == NULL) {
        return DG_NET_ERR_INVALID;
    }
    return dg_udp_server_sendto_host(srv, dest->ip, dest->port, data, len);
}

int EXPORT dg_udp_server_is_running(const dg_udp_server *srv)
{
    return (srv != NULL && srv->running) ? 1 : 0;
}

unsigned short EXPORT dg_udp_server_port(const dg_udp_server *srv)
{
    return (srv != NULL) ? srv->bound_port : 0;
}

int EXPORT dg_udp_server_get_stats(const dg_udp_server *srv, dg_udp_stats *out)
{
    if (srv == NULL || out == NULL) {
        return DG_NET_ERR_INVALID;
    }
    dg_mutex_lock(srv->stats_mtx);
    *out = srv->stats;
    dg_mutex_unlock(srv->stats_mtx);
    return DG_NET_OK;
}

void EXPORT dg_udp_server_set_user_ctx(dg_udp_server *srv, void *user_ctx)
{
    if (srv != NULL) {
        srv->user_ctx = user_ctx;
    }
}

void EXPORT *dg_udp_server_get_user_ctx(const dg_udp_server *srv)
{
    return (srv != NULL) ? srv->user_ctx : NULL;
}
