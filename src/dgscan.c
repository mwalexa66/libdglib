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
 * @file dgscan.c
 * @brief Multithreaded IPv4 TCP/IP network & port scanner core implementation.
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
#  include <arpa/inet.h>
#  include <netdb.h>
#  include <unistd.h>
#  include <fcntl.h>
#  include <errno.h>
#endif

#include "libdglib.h"
#include "dgscan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Platform socket helpers
 * ========================================================================= */
#if defined(_WIN32) || defined(_WIN64)
typedef SOCKET dg_scan_sock_t;
#  define DG_SCAN_INVALID_SOCK INVALID_SOCKET

static void dg_scan_close_sock(dg_scan_sock_t s)
{
    if (s != DG_SCAN_INVALID_SOCK) {
        closesocket(s);
    }
}

static int dg_scan_set_nonblock(dg_scan_sock_t s)
{
    u_long nb = 1UL;
    return (ioctlsocket(s, FIONBIO, &nb) == 0) ? 0 : -1;
}

static int dg_scan_sock_err(void)
{
    return (int)WSAGetLastError();
}

static int dg_scan_is_inprogress(int e)
{
    return (e == WSAEWOULDBLOCK || e == WSAEINPROGRESS) ? 1 : 0;
}

static int dg_scan_is_refused(int e)
{
    return (e == WSAECONNREFUSED) ? 1 : 0;
}
#else
typedef int dg_scan_sock_t;
#  define DG_SCAN_INVALID_SOCK (-1)

static void dg_scan_close_sock(dg_scan_sock_t s)
{
    if (s != DG_SCAN_INVALID_SOCK) {
        close(s);
    }
}

static int dg_scan_set_nonblock(dg_scan_sock_t s)
{
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0) return -1;
    return (fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0) ? 0 : -1;
}

static int dg_scan_sock_err(void)
{
    return errno;
}

static int dg_scan_is_inprogress(int e)
{
    return (e == EINPROGRESS || e == EWOULDBLOCK) ? 1 : 0;
}

static int dg_scan_is_refused(int e)
{
    return (e == ECONNREFUSED) ? 1 : 0;
}
#endif

/* Default TCP probe ports when caller supplies port_count == 0 */
static const unsigned short k_default_probe_ports[6] = {
    80, 443, 22, 445, 135, 3389
};

/* =========================================================================
 * IPv4 Parsing, Formatting, CIDR, Range & Port List Helpers
 * ========================================================================= */
int EXPORT dg_scan_ipv4_parse(const char *str, dg_scan_ipv4 *out_ip)
{
    unsigned long octets[4];
    int part = 0;
    const char *p;

    if (str == NULL || out_ip == NULL) {
        return DG_SCAN_ERR_INVALID;
    }

    p = str;
    while (part < 4) {
        unsigned long val = 0;
        int digits = 0;

        while (*p >= '0' && *p <= '9') {
            val = val * 10UL + (unsigned long)(*p - '0');
            if (val > 255UL) {
                return DG_SCAN_ERR_INVALID;
            }
            digits++;
            p++;
        }
        if (digits == 0) {
            return DG_SCAN_ERR_INVALID;
        }
        octets[part++] = val;

        if (part < 4) {
            if (*p != '.') {
                return DG_SCAN_ERR_INVALID;
            }
            p++;
        }
    }

    if (*p != '\0') {
        return DG_SCAN_ERR_INVALID;
    }

    *out_ip = (octets[0] << 24) | (octets[1] << 16) | (octets[2] << 8) | octets[3];
    return DG_SCAN_OK;
}

size_t EXPORT dg_scan_ipv4_format(dg_scan_ipv4 ip, char *buf, size_t cap)
{
    char tmp[32];
    size_t len;

    if (buf == NULL || cap == 0) {
        return 0;
    }
    sprintf(tmp, "%lu.%lu.%lu.%lu",
            (unsigned long)((ip >> 24) & 0xFFUL),
            (unsigned long)((ip >> 16) & 0xFFUL),
            (unsigned long)((ip >>  8) & 0xFFUL),
            (unsigned long)(ip & 0xFFUL));
    len = strlen(tmp);
    if (len >= cap) {
        buf[0] = '\0';
        return 0;
    }
    memcpy(buf, tmp, len + 1);
    return len;
}

int EXPORT dg_scan_parse_cidr(const char *cidr, dg_scan_ipv4 *out_start, dg_scan_ipv4 *out_end)
{
    const char *slash;
    char ip_part[32];
    size_t ip_len;
    dg_scan_ipv4 base_ip;
    unsigned long prefix = 0;
    const char *p;
    int digits = 0;
    dg_scan_ipv4 mask;
    dg_scan_ipv4 net;
    dg_scan_ipv4 bcast;

    if (cidr == NULL || out_start == NULL || out_end == NULL) {
        return DG_SCAN_ERR_INVALID;
    }

    slash = strchr(cidr, '/');
    if (slash == NULL) {
        return DG_SCAN_ERR_INVALID;
    }
    ip_len = (size_t)(slash - cidr);
    if (ip_len == 0 || ip_len >= sizeof(ip_part)) {
        return DG_SCAN_ERR_INVALID;
    }
    memcpy(ip_part, cidr, ip_len);
    ip_part[ip_len] = '\0';

    if (dg_scan_ipv4_parse(ip_part, &base_ip) != DG_SCAN_OK) {
        return DG_SCAN_ERR_INVALID;
    }

    p = slash + 1;
    while (*p >= '0' && *p <= '9') {
        prefix = prefix * 10UL + (unsigned long)(*p - '0');
        if (prefix > 32UL) {
            return DG_SCAN_ERR_INVALID;
        }
        digits++;
        p++;
    }
    if (digits == 0 || *p != '\0') {
        return DG_SCAN_ERR_INVALID;
    }

    if (prefix == 0UL) {
        mask = 0UL;
    } else {
        mask = (0xFFFFFFFFUL << (32UL - prefix)) & 0xFFFFFFFFUL;
    }

    net   = base_ip & mask;
    bcast = (net | (~mask)) & 0xFFFFFFFFUL;

    if (prefix <= 30UL && bcast > net + 1UL) {
        *out_start = net + 1UL;
        *out_end   = bcast - 1UL;
    } else {
        *out_start = net;
        *out_end   = bcast;
    }
    return DG_SCAN_OK;
}

int EXPORT dg_scan_parse_range(const char *spec, dg_scan_ipv4 *out_start, dg_scan_ipv4 *out_end)
{
    const char *dash;
    char left[32];
    size_t llen;
    dg_scan_ipv4 s_ip;
    dg_scan_ipv4 e_ip;

    if (spec == NULL || spec[0] == '\0' || out_start == NULL || out_end == NULL) {
        return DG_SCAN_ERR_INVALID;
    }

    /* CIDR notation: e.g. 192.168.1.0/24 */
    if (strchr(spec, '/') != NULL) {
        return dg_scan_parse_cidr(spec, out_start, out_end);
    }

    /* Dash range: e.g. 192.168.1.1-192.168.1.254 OR 192.168.1.1-254 */
    dash = strchr(spec, '-');
    if (dash != NULL) {
        const char *right = dash + 1;
        llen = (size_t)(dash - spec);
        if (llen == 0 || llen >= sizeof(left) || right[0] == '\0') {
            return DG_SCAN_ERR_INVALID;
        }
        memcpy(left, spec, llen);
        left[llen] = '\0';

        if (dg_scan_ipv4_parse(left, &s_ip) != DG_SCAN_OK) {
            return DG_SCAN_ERR_INVALID;
        }

        if (strchr(right, '.') != NULL) {
            if (dg_scan_ipv4_parse(right, &e_ip) != DG_SCAN_OK) {
                return DG_SCAN_ERR_INVALID;
            }
        } else {
            /* Short last-octet range: 192.168.1.1-254 */
            unsigned long last_oct = 0;
            const char *p = right;
            int digits = 0;
            while (*p >= '0' && *p <= '9') {
                last_oct = last_oct * 10UL + (unsigned long)(*p - '0');
                if (last_oct > 255UL) {
                    return DG_SCAN_ERR_INVALID;
                }
                digits++;
                p++;
            }
            if (digits == 0 || *p != '\0') {
                return DG_SCAN_ERR_INVALID;
            }
            e_ip = (s_ip & 0xFFFFFF00UL) | last_oct;
        }

        if (e_ip < s_ip) {
            return DG_SCAN_ERR_INVALID;
        }
        *out_start = s_ip;
        *out_end   = e_ip;
        return DG_SCAN_OK;
    }

    /* Single IPv4 host */
    if (dg_scan_ipv4_parse(spec, &s_ip) != DG_SCAN_OK) {
        return DG_SCAN_ERR_INVALID;
    }
    *out_start = s_ip;
    *out_end   = s_ip;
    return DG_SCAN_OK;
}

static int dg_port_cmp(const void *a, const void *b)
{
    unsigned short pa = *(const unsigned short *)a;
    unsigned short pb = *(const unsigned short *)b;
    if (pa < pb) return -1;
    if (pa > pb) return 1;
    return 0;
}

int EXPORT dg_scan_parse_ports(const char *spec, unsigned short *out_ports,
                               size_t max_ports, size_t *out_count)
{
    const char *p;
    size_t count = 0;
    size_t i;
    size_t uniq;

    if (spec == NULL || out_ports == NULL || max_ports == 0 || out_count == NULL) {
        return DG_SCAN_ERR_INVALID;
    }
    if (max_ports > DG_SCAN_MAX_PORTS) {
        max_ports = DG_SCAN_MAX_PORTS;
    }

    p = spec;
    while (*p != '\0') {
        unsigned long p1 = 0;
        unsigned long p2 = 0;
        int d1 = 0;

        while (*p == ' ' || *p == '\t' || *p == ',') {
            p++;
        }
        if (*p == '\0') {
            break;
        }

        while (*p >= '0' && *p <= '9') {
            p1 = p1 * 10UL + (unsigned long)(*p - '0');
            if (p1 > 65535UL) return DG_SCAN_ERR_INVALID;
            d1++;
            p++;
        }
        if (d1 == 0 || p1 == 0UL) {
            return DG_SCAN_ERR_INVALID;
        }

        if (*p == '-') {
            int d2 = 0;
            p++;
            while (*p >= '0' && *p <= '9') {
                p2 = p2 * 10UL + (unsigned long)(*p - '0');
                if (p2 > 65535UL) return DG_SCAN_ERR_INVALID;
                d2++;
                p++;
            }
            if (d2 == 0 || p2 < p1) {
                return DG_SCAN_ERR_INVALID;
            }
        } else {
            p2 = p1;
        }

        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p != '\0' && *p != ',') {
            return DG_SCAN_ERR_INVALID;
        }

        {
            unsigned long cur;
            for (cur = p1; cur <= p2; cur++) {
                if (count < max_ports) {
                    out_ports[count++] = (unsigned short)cur;
                }
            }
        }
    }

    if (count == 0) {
        return DG_SCAN_ERR_INVALID;
    }

    qsort(out_ports, count, sizeof(unsigned short), dg_port_cmp);
    uniq = 1;
    for (i = 1; i < count; i++) {
        if (out_ports[i] != out_ports[uniq - 1]) {
            out_ports[uniq++] = out_ports[i];
        }
    }
    *out_count = uniq;
    return DG_SCAN_OK;
}

/* =========================================================================
 * Scanner Engine Implementation (Multithreaded Worker Pool on dgthread)
 * ========================================================================= */
#define DG_PROBE_TIMEOUT 0
#define DG_PROBE_OPEN    1
#define DG_PROBE_REFUSED 2

struct dg_scanner {
    dg_scan_config cfg;
    size_t         total_hosts;
    size_t         worker_count;

    dg_thread    **workers;
    dg_mutex      *work_mtx;
    dg_mutex      *cb_mtx;
    dg_event      *done_ev;

    size_t         next_index;
    size_t         active_workers;
    dg_dt_u64      start_us;
    dg_scan_stats  stats;

    volatile int   running;
    volatile int   cancel_flag;
};

static int dg_scan_probe_port(dg_scan_ipv4 ip_host, unsigned short port,
                              unsigned long timeout_ms, const volatile int *cancel_flag,
                              double *out_rtt_ms)
{
    dg_scan_sock_t s;
    struct sockaddr_in sin;
    dg_dt_u64 t0;
    int rc;
    int result = DG_PROBE_TIMEOUT;

    if (cancel_flag != NULL && *cancel_flag) {
        return DG_PROBE_TIMEOUT;
    }

    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == DG_SCAN_INVALID_SOCK) {
        return DG_PROBE_TIMEOUT;
    }
    if (dg_scan_set_nonblock(s) != 0) {
        dg_scan_close_sock(s);
        return DG_PROBE_TIMEOUT;
    }

    memset(&sin, 0, sizeof(sin));
    sin.sin_family      = AF_INET;
    sin.sin_port        = htons(port);
    sin.sin_addr.s_addr = htonl((unsigned long)ip_host);

    t0 = dg_dt_tick_us64();
    rc = connect(s, (const struct sockaddr *)&sin, (socklen_t)sizeof(sin));
    if (rc == 0) {
        result = DG_PROBE_OPEN;
    } else {
        int e = dg_scan_sock_err();
        if (dg_scan_is_refused(e)) {
            result = DG_PROBE_REFUSED;
        } else if (dg_scan_is_inprogress(e)) {
            unsigned long remaining = timeout_ms;
            while (remaining > 0) {
                fd_set wfds;
                fd_set efds;
                struct timeval tv;
                unsigned long slice = (remaining > 50UL) ? 50UL : remaining;
                int sel;

                if (cancel_flag != NULL && *cancel_flag) {
                    break;
                }

                FD_ZERO(&wfds);
                FD_ZERO(&efds);
                FD_SET(s, &wfds);
                FD_SET(s, &efds);
                tv.tv_sec  = (long)(slice / 1000UL);
                tv.tv_usec = (long)((slice % 1000UL) * 1000UL);
#if defined(_WIN32) || defined(_WIN64)
                sel = select(0, NULL, &wfds, &efds, &tv);
#else
                sel = select(s + 1, NULL, &wfds, &efds, &tv);
#endif
                if (sel > 0) {
                    int so_err = 0;
                    socklen_t so_len = (socklen_t)sizeof(so_err);
                    if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&so_err, &so_len) == 0) {
                        if (so_err == 0 && FD_ISSET(s, &wfds)) {
                            result = DG_PROBE_OPEN;
                        } else if (dg_scan_is_refused(so_err)) {
                            result = DG_PROBE_REFUSED;
                        }
                    }
                    break;
                }
                if (sel < 0) {
                    break;
                }
                remaining -= slice;
            }
        }
    }

    if (out_rtt_ms != NULL && result != DG_PROBE_TIMEOUT) {
        *out_rtt_ms = (double)(dg_dt_tick_us64() - t0) / 1000.0;
    }

    dg_scan_close_sock(s);
    return result;
}

static void dg_scan_resolve_hostname(dg_scan_ipv4 ip_host, char *buf, size_t cap)
{
    struct sockaddr_in sin;

    if (buf == NULL || cap == 0) {
        return;
    }
    buf[0] = '\0';

    memset(&sin, 0, sizeof(sin));
    sin.sin_family      = AF_INET;
    sin.sin_addr.s_addr = htonl((unsigned long)ip_host);

    if (getnameinfo((const struct sockaddr *)&sin, (socklen_t)sizeof(sin),
                    buf, (socklen_t)cap, NULL, 0, NI_NAMEREQD) != 0) {
        buf[0] = '\0';
    }
}

static int dg_scan_worker_fn(dg_thread *th, void *user_ctx)
{
    dg_scanner *sc = (dg_scanner *)user_ctx;
    (void)th;

    for (;;) {
        size_t idx;
        dg_scan_ipv4 ip;
        dg_scan_host_result res;
        size_t p_i;
        int is_last_worker = 0;

        dg_mutex_lock(sc->work_mtx);
        if (sc->cancel_flag || sc->next_index >= sc->total_hosts) {
            if (sc->active_workers > 0) {
                sc->active_workers--;
            }
            is_last_worker = (sc->active_workers == 0) ? 1 : 0;
            dg_mutex_unlock(sc->work_mtx);

            if (is_last_worker) {
                dg_scan_stats final_stats;
                int was_cancelled = sc->cancel_flag;

                dg_mutex_lock(sc->work_mtx);
                sc->stats.elapsed_ms = (double)(dg_dt_tick_us64() - sc->start_us) / 1000.0;
                final_stats = sc->stats;
                sc->running = 0;
                dg_mutex_unlock(sc->work_mtx);

                if (sc->cfg.on_complete != (dg_scan_complete_fn)0) {
                    dg_mutex_lock(sc->cb_mtx);
                    sc->cfg.on_complete(&final_stats, was_cancelled, sc->cfg.user_ctx);
                    dg_mutex_unlock(sc->cb_mtx);
                }
                dg_event_set(sc->done_ev);
            }
            break;
        }
        idx = sc->next_index++;
        dg_mutex_unlock(sc->work_mtx);

        ip = sc->cfg.start_ip + (dg_scan_ipv4)idx;
        memset(&res, 0, sizeof(res));
        res.ip_host_order = ip;
        res.rtt_ms        = -1.0;
        (void)dg_scan_ipv4_format(ip, res.ip, sizeof(res.ip));

        /* Probe configured ports (or default discovery probe set) */
        for (p_i = 0; p_i < sc->cfg.port_count; p_i++) {
            double rtt = -1.0;
            int status;

            if (sc->cancel_flag) {
                break;
            }
            status = dg_scan_probe_port(ip, sc->cfg.ports[p_i],
                                        sc->cfg.timeout_ms, &sc->cancel_flag, &rtt);
            if (status == DG_PROBE_OPEN) {
                res.alive = 1;
                if (res.rtt_ms < 0.0 || rtt < res.rtt_ms) {
                    res.rtt_ms = rtt;
                }
                if (res.open_port_count < DG_SCAN_MAX_PORTS) {
                    res.open_ports[res.open_port_count++] = sc->cfg.ports[p_i];
                }
            } else if (status == DG_PROBE_REFUSED &&
                       (sc->cfg.flags & DG_SCAN_FLAG_RST_IS_ALIVE)) {
                res.alive = 1;
                if (res.rtt_ms < 0.0 || rtt < res.rtt_ms) {
                    res.rtt_ms = rtt;
                }
            }
        }

        if (res.alive && (sc->cfg.flags & DG_SCAN_FLAG_RESOLVE_DNS) && !sc->cancel_flag) {
            dg_scan_resolve_hostname(ip, res.hostname, sizeof(res.hostname));
        }

        /* Update global counters and invoke serialized callbacks */
        {
            size_t snap_scanned;
            size_t snap_total;
            size_t snap_alive;

            dg_mutex_lock(sc->work_mtx);
            sc->stats.scanned_hosts++;
            if (res.alive) {
                sc->stats.alive_hosts++;
                sc->stats.total_open_ports += res.open_port_count;
            } else {
                sc->stats.dead_hosts++;
            }
            sc->stats.elapsed_ms = (double)(dg_dt_tick_us64() - sc->start_us) / 1000.0;
            snap_scanned = sc->stats.scanned_hosts;
            snap_total   = sc->stats.total_hosts;
            snap_alive   = sc->stats.alive_hosts;
            dg_mutex_unlock(sc->work_mtx);

            if (sc->cfg.on_host != (dg_scan_host_fn)0) {
                if (res.alive || !(sc->cfg.flags & DG_SCAN_FLAG_ONLY_ALIVE)) {
                    dg_mutex_lock(sc->cb_mtx);
                    sc->cfg.on_host(&res, sc->cfg.user_ctx);
                    dg_mutex_unlock(sc->cb_mtx);
                }
            }

            if (sc->cfg.on_progress != (dg_scan_progress_fn)0) {
                dg_mutex_lock(sc->cb_mtx);
                sc->cfg.on_progress(snap_scanned, snap_total, snap_alive, sc->cfg.user_ctx);
                dg_mutex_unlock(sc->cb_mtx);
            }
        }
    }

    return 0;
}

void EXPORT dg_scan_config_init(dg_scan_config *cfg)
{
    if (cfg == NULL) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->worker_threads = DG_SCAN_DEFAULT_THREADS;
    cfg->timeout_ms     = DG_SCAN_DEFAULT_TIMEOUT;
    cfg->flags          = DG_SCAN_FLAG_ONLY_ALIVE |
                          DG_SCAN_FLAG_RESOLVE_DNS |
                          DG_SCAN_FLAG_RST_IS_ALIVE;
}

dg_scanner EXPORT *dg_scan_create(const dg_scan_config *cfg)
{
    dg_scanner *sc;
    size_t i;

    if (cfg == NULL || cfg->end_ip < cfg->start_ip) {
        return NULL;
    }
    if (dg_net_init() != DG_NET_OK) {
        return NULL;
    }

    sc = (dg_scanner *)g_dg_alloc.calloc_fn(1, sizeof(dg_scanner));
    if (sc == NULL) {
        dg_net_shutdown();
        return NULL;
    }

    sc->cfg = *cfg;
    if (sc->cfg.port_count == 0) {
        for (i = 0; i < 6; i++) {
            sc->cfg.ports[i] = k_default_probe_ports[i];
        }
        sc->cfg.port_count = 6;
    } else if (sc->cfg.port_count > DG_SCAN_MAX_PORTS) {
        sc->cfg.port_count = DG_SCAN_MAX_PORTS;
    }

    if (sc->cfg.timeout_ms == 0) {
        sc->cfg.timeout_ms = DG_SCAN_DEFAULT_TIMEOUT;
    }
    if (sc->cfg.worker_threads == 0) {
        sc->cfg.worker_threads = DG_SCAN_DEFAULT_THREADS;
    }

    sc->total_hosts = (size_t)(sc->cfg.end_ip - sc->cfg.start_ip) + 1;
    sc->worker_count = (sc->cfg.worker_threads < sc->total_hosts)
                       ? sc->cfg.worker_threads : sc->total_hosts;
    if (sc->worker_count == 0) {
        sc->worker_count = 1;
    }

    sc->work_mtx = dg_mutex_create();
    sc->cb_mtx   = dg_mutex_create();
    sc->done_ev  = dg_event_create(1, 1); /* manual-reset, initially signaled (idle) */
    sc->workers  = (dg_thread **)g_dg_alloc.calloc_fn(sc->worker_count, sizeof(dg_thread *));

    if (sc->work_mtx == NULL || sc->cb_mtx == NULL ||
        sc->done_ev == NULL || sc->workers == NULL) {
        dg_scan_destroy(sc);
        return NULL;
    }
    return sc;
}

static void dg_scan_join_workers(dg_scanner *sc)
{
    size_t i;
    if (sc == NULL || sc->workers == NULL) {
        return;
    }
    for (i = 0; i < sc->worker_count; i++) {
        if (sc->workers[i] != NULL) {
            (void)dg_thread_join(sc->workers[i], DG_WAIT_INFINITE);
            dg_thread_destroy(sc->workers[i]);
            sc->workers[i] = NULL;
        }
    }
}

int EXPORT dg_scan_start(dg_scanner *sc)
{
    size_t i;

    if (sc == NULL) {
        return DG_SCAN_ERR_INVALID;
    }

    dg_mutex_lock(sc->work_mtx);
    if (sc->running) {
        dg_mutex_unlock(sc->work_mtx);
        return DG_SCAN_ERR_BUSY;
    }
    dg_mutex_unlock(sc->work_mtx);

    /* Ensure any previous run's worker handles are cleaned up */
    dg_scan_join_workers(sc);

    dg_mutex_lock(sc->work_mtx);
    memset(&sc->stats, 0, sizeof(sc->stats));
    sc->stats.total_hosts = sc->total_hosts;
    sc->next_index        = 0;
    sc->cancel_flag       = 0;
    sc->active_workers    = sc->worker_count;
    sc->start_us          = dg_dt_tick_us64();
    sc->running           = 1;
    dg_event_reset(sc->done_ev);
    dg_mutex_unlock(sc->work_mtx);

    for (i = 0; i < sc->worker_count; i++) {
        sc->workers[i] = dg_thread_create_oneshot(dg_scan_worker_fn, NULL, sc, 0);
        if (sc->workers[i] == NULL) {
            size_t failed_rem = sc->worker_count - i;
            dg_mutex_lock(sc->work_mtx);
            sc->cancel_flag = 1;
            if (sc->active_workers >= failed_rem) {
                sc->active_workers -= failed_rem;
            } else {
                sc->active_workers = 0;
            }
            if (sc->active_workers == 0) {
                sc->running = 0;
                dg_event_set(sc->done_ev);
            }
            dg_mutex_unlock(sc->work_mtx);
            dg_scan_join_workers(sc);
            return DG_SCAN_ERR_THREAD;
        }
    }

    return DG_SCAN_OK;
}

int EXPORT dg_scan_run(dg_scanner *sc)
{
    int rc = dg_scan_start(sc);
    if (rc != DG_SCAN_OK) {
        return rc;
    }
    (void)dg_scan_wait(sc, DG_WAIT_INFINITE);
    return DG_SCAN_OK;
}

void EXPORT dg_scan_cancel(dg_scanner *sc)
{
    if (sc != NULL) {
        sc->cancel_flag = 1;
    }
}

int EXPORT dg_scan_wait(dg_scanner *sc, unsigned long timeout_ms)
{
    int rc;
    if (sc == NULL || sc->done_ev == NULL) {
        return DG_WAIT_ERR;
    }
    rc = dg_event_wait(sc->done_ev, timeout_ms);
    if (rc == DG_WAIT_OK) {
        dg_scan_join_workers(sc);
    }
    return rc;
}

int EXPORT dg_scan_is_running(const dg_scanner *sc)
{
    return (sc != NULL && sc->running) ? 1 : 0;
}

int EXPORT dg_scan_get_stats(const dg_scanner *sc, dg_scan_stats *out)
{
    if (sc == NULL || out == NULL) {
        return DG_SCAN_ERR_INVALID;
    }
    dg_mutex_lock(sc->work_mtx);
    *out = sc->stats;
    if (sc->running) {
        out->elapsed_ms = (double)(dg_dt_tick_us64() - sc->start_us) / 1000.0;
    }
    dg_mutex_unlock(sc->work_mtx);
    return DG_SCAN_OK;
}

void EXPORT dg_scan_set_user_ctx(dg_scanner *sc, void *user_ctx)
{
    if (sc != NULL) {
        sc->cfg.user_ctx = user_ctx;
    }
}

void EXPORT *dg_scan_get_user_ctx(const dg_scanner *sc)
{
    return (sc != NULL) ? sc->cfg.user_ctx : NULL;
}

void EXPORT dg_scan_destroy(dg_scanner *sc)
{
    if (sc == NULL) {
        return;
    }
    dg_scan_cancel(sc);
    (void)dg_scan_wait(sc, DG_WAIT_INFINITE);
    if (sc->workers != NULL) {
        g_dg_alloc.free_fn(sc->workers);
    }
    if (sc->done_ev != NULL) {
        dg_event_destroy(sc->done_ev);
    }
    if (sc->cb_mtx != NULL) {
        dg_mutex_destroy(sc->cb_mtx);
    }
    if (sc->work_mtx != NULL) {
        dg_mutex_destroy(sc->work_mtx);
    }
    g_dg_alloc.free_fn(sc);
    dg_net_shutdown();
}
