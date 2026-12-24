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
 * @file sample_dgnet.c
 * @brief Multithreaded TCP/IP & UDP server/client walkthrough, concurrent
 *        echo stress test, and loopback throughput benchmark (@c dgnet.c).
 *
 * Demonstrates:
 *  - Part 1: Multithreaded ::dg_tcp_server (4-worker ::dg_thread pool on
 *            ephemeral loopback port) serving 4 concurrent ::dg_tcp_client
 *            threads with line-based framing (dg_tcp_conn_recv_line / send_all).
 *  - Part 2: Multithreaded ::dg_udp_server (4-worker ::dg_thread pool on
 *            ephemeral loopback port) serving 4 concurrent ::dg_udp_client
 *            threads with thread-safe dg_udp_server_sendto() replies.
 *  - Part 3: Loopback request/response round-trip benchmarks for TCP and UDP.
 */

#include "libdglib.h"
#include "dgnet.h"
#include "dgthread.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NET_CLIENTS       4
#define NET_MSGS_PER_CLI  25
#define NET_TCP_BENCH_N   200
#define NET_UDP_BENCH_N   200

/* =========================================================================
 * Part 1: Multithreaded TCP Server + Concurrent Clients
 * ========================================================================= */
typedef struct tcp_srv_ctx {
    dg_mutex *mtx;
    size_t    lines_handled;
} tcp_srv_ctx;

static void sample_tcp_handler(dg_tcp_conn *conn, void *user_ctx)
{
    tcp_srv_ctx *ctx = (tcp_srv_ctx *)user_ctx;
    char line[256];
    char reply[300];
    ssize_t n;

    while (!dg_tcp_conn_should_stop(conn)) {
        n = dg_tcp_conn_recv_line(conn, line, sizeof(line));
        if (n <= 0) {
            break;
        }
        if (ctx != NULL && ctx->mtx != NULL) {
            dg_mutex_lock(ctx->mtx);
            ctx->lines_handled++;
            dg_mutex_unlock(ctx->mtx);
        }
        if (strcmp(line, "QUIT") == 0) {
            (void)dg_tcp_conn_send_all(conn, "BYE\n", 4);
            break;
        }
        sprintf(reply, "ECHO:%s\n", line);
        if (dg_tcp_conn_send_all(conn, reply, strlen(reply)) != DG_NET_OK) {
            break;
        }
    }
}

typedef struct tcp_client_task {
    unsigned short port;
    int            client_id;
    int            msg_count;
    int            ok_count;
} tcp_client_task;

static int sample_tcp_client_worker(dg_thread *th, void *user_ctx)
{
    tcp_client_task *t = (tcp_client_task *)user_ctx;
    dg_tcp_client *cli;
    char send_buf[128];
    char exp_buf[140];
    char recv_buf[256];
    int i;

    (void)th;
    cli = dg_tcp_client_connect("127.0.0.1", t->port, 3000UL);
    if (cli == NULL) {
        return -1;
    }
    (void)dg_tcp_client_set_timeouts(cli, 3000UL, 3000UL);

    for (i = 0; i < t->msg_count; i++) {
        sprintf(send_buf, "cli%d-msg%03d\n", t->client_id, i);
        sprintf(exp_buf, "ECHO:cli%d-msg%03d", t->client_id, i);
        if (dg_tcp_client_send_all(cli, send_buf, strlen(send_buf)) != DG_NET_OK) {
            break;
        }
        if (dg_tcp_client_recv_line(cli, recv_buf, sizeof(recv_buf)) <= 0) {
            break;
        }
        if (strcmp(recv_buf, exp_buf) == 0) {
            t->ok_count++;
        }
    }

    (void)dg_tcp_client_send_all(cli, "QUIT\n", 5);
    (void)dg_tcp_client_recv_line(cli, recv_buf, sizeof(recv_buf));
    dg_tcp_client_close(cli);
    return (t->ok_count == t->msg_count) ? 0 : -1;
}

/* =========================================================================
 * Part 2: Multithreaded UDP Server + Concurrent Clients
 * ========================================================================= */
typedef struct udp_srv_ctx {
    dg_mutex *mtx;
    size_t    handled;
} udp_srv_ctx;

static void sample_udp_handler(dg_udp_server *srv, const dg_net_addr *sender,
                               const void *data, size_t len, void *user_ctx)
{
    udp_srv_ctx *ctx = (udp_srv_ctx *)user_ctx;
    char reply[300];
    size_t copy_len = (len < 250) ? len : 250;

    if (ctx != NULL && ctx->mtx != NULL) {
        dg_mutex_lock(ctx->mtx);
        ctx->handled++;
        dg_mutex_unlock(ctx->mtx);
    }

    memcpy(reply, "ACK:", 4);
    if (copy_len > 0) {
        memcpy(reply + 4, data, copy_len);
    }
    (void)dg_udp_server_sendto(srv, sender, reply, 4 + copy_len);
}

typedef struct udp_client_task {
    unsigned short port;
    int            client_id;
    int            msg_count;
    int            ok_count;
} udp_client_task;

static int sample_udp_client_worker(dg_thread *th, void *user_ctx)
{
    udp_client_task *t = (udp_client_task *)user_ctx;
    dg_udp_client *cli;
    char send_buf[128];
    char exp_buf[140];
    char recv_buf[256];
    dg_net_addr from;
    int i;

    (void)th;
    cli = dg_udp_client_create(DG_NET_AF_IPV4);
    if (cli == NULL) {
        return -1;
    }
    (void)dg_udp_client_set_timeouts(cli, 3000UL, 3000UL);

    for (i = 0; i < t->msg_count; i++) {
        ssize_t r;
        sprintf(send_buf, "u%d-seq%03d", t->client_id, i);
        sprintf(exp_buf, "ACK:u%d-seq%03d", t->client_id, i);
        if (dg_udp_client_sendto(cli, "127.0.0.1", t->port, send_buf, strlen(send_buf)) < 0) {
            break;
        }
        r = dg_udp_client_recvfrom(cli, recv_buf, sizeof(recv_buf) - 1, &from);
        if (r <= 0) {
            break;
        }
        recv_buf[(size_t)r] = '\0';
        if (strcmp(recv_buf, exp_buf) == 0 && from.port == t->port) {
            t->ok_count++;
        }
    }

    dg_udp_client_close(cli);
    return (t->ok_count == t->msg_count) ? 0 : -1;
}

/* =========================================================================
 * Main Modular Entry Point
 * ========================================================================= */
int dgnet_test(int argc, char *argv[])
{
    dg_dt_u64 t0_ms, t0_us, dt_ms, dt_us;
    dg_tcp_server_config tcfg;
    dg_tcp_server *tsrv = NULL;
    tcp_srv_ctx tctx;
    dg_tcp_stats tstats;

    dg_udp_server_config ucfg;
    dg_udp_server *usrv = NULL;
    udp_srv_ctx uctx;
    dg_udp_stats ustats;

    int i;
    int ok = 1;

    (void)argc;
    (void)argv;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    /* ------------------------------------------------------------------
     * Part 1: Multithreaded TCP Server + 4 Concurrent Clients
     * ------------------------------------------------------------------ */
    printf("=== Part 1: Multithreaded TCP Server (%d workers) + %d Clients ===\n",
           DG_NET_DEFAULT_WORKERS, NET_CLIENTS);
    memset(&tctx, 0, sizeof(tctx));
    tctx.mtx = dg_mutex_create();

    dg_tcp_server_config_init(&tcfg);
    tcfg.bind_addr      = "127.0.0.1";
    tcfg.port           = 0; /* OS ephemeral port */
    tcfg.worker_threads = 4;
    tcfg.io_timeout_ms  = 3000UL;
    tcfg.on_client      = sample_tcp_handler;
    tcfg.user_ctx       = &tctx;

    tsrv = dg_tcp_server_create(&tcfg);
    if (tsrv == NULL || dg_tcp_server_start(tsrv) != DG_NET_OK) {
        fprintf(stderr, "Failed to start TCP server (os_err=%d)\n", dg_net_last_error());
        dg_tcp_server_destroy(tsrv);
        dg_mutex_destroy(tctx.mtx);
        return -1;
    }
    printf("TCP server listening on 127.0.0.1:%u\n", (unsigned int)dg_tcp_server_port(tsrv));

    {
        dg_thread *cthreads[NET_CLIENTS];
        tcp_client_task tasks[NET_CLIENTS];
        int total_ok = 0;

        for (i = 0; i < NET_CLIENTS; i++) {
            tasks[i].port      = dg_tcp_server_port(tsrv);
            tasks[i].client_id = i + 1;
            tasks[i].msg_count = NET_MSGS_PER_CLI;
            tasks[i].ok_count  = 0;
            cthreads[i] = dg_thread_create_oneshot(sample_tcp_client_worker, NULL, &tasks[i], 0);
        }
        for (i = 0; i < NET_CLIENTS; i++) {
            if (cthreads[i] != NULL) {
                (void)dg_thread_join(cthreads[i], DG_WAIT_INFINITE);
                dg_thread_destroy(cthreads[i]);
            }
            total_ok += tasks[i].ok_count;
        }
        (void)dg_tcp_server_get_stats(tsrv, &tstats);
        printf("TCP verified: %d/%d echoed | accepted=%lu, bytes_in=%lu, bytes_out=%lu\n",
               total_ok, NET_CLIENTS * NET_MSGS_PER_CLI,
               (unsigned long)tstats.total_accepted,
               (unsigned long)tstats.bytes_in,
               (unsigned long)tstats.bytes_out);
        if (total_ok != NET_CLIENTS * NET_MSGS_PER_CLI) {
            ok = 0;
        }
    }

    /* TCP loopback RTT benchmark */
    {
        dg_tcp_client *bcli = dg_tcp_client_connect("127.0.0.1", dg_tcp_server_port(tsrv), 3000UL);
        char rbuf[64];
        dg_dt_u64 b0 = dg_dt_tick_us64();
        int b_ok = 0;
        if (bcli != NULL) {
            (void)dg_tcp_client_set_timeouts(bcli, 3000UL, 3000UL);
            for (i = 0; i < NET_TCP_BENCH_N; i++) {
                if (dg_tcp_client_send_all(bcli, "PING\n", 5) == DG_NET_OK &&
                    dg_tcp_client_recv_line(bcli, rbuf, sizeof(rbuf)) > 0 &&
                    strcmp(rbuf, "ECHO:PING") == 0) {
                    b_ok++;
                }
            }
            (void)dg_tcp_client_send_all(bcli, "QUIT\n", 5);
            (void)dg_tcp_client_recv_line(bcli, rbuf, sizeof(rbuf));
            dg_tcp_client_close(bcli);
        }
        {
            double bms = (double)(dg_dt_tick_us64() - b0) / 1000.0;
            printf("TCP bench   : %d/%d RTTs in %.3f ms (%.0f req/sec)\n\n",
                   b_ok, NET_TCP_BENCH_N, bms, bms > 0.0 ? ((double)b_ok / (bms / 1000.0)) : 0.0);
            if (b_ok != NET_TCP_BENCH_N) ok = 0;
        }
    }

    dg_tcp_server_destroy(tsrv);
    dg_mutex_destroy(tctx.mtx);

    /* ------------------------------------------------------------------
     * Part 2: Multithreaded UDP Server + 4 Concurrent Clients
     * ------------------------------------------------------------------ */
    printf("=== Part 2: Multithreaded UDP Server (%d workers) + %d Clients ===\n",
           DG_NET_DEFAULT_WORKERS, NET_CLIENTS);
    memset(&uctx, 0, sizeof(uctx));
    uctx.mtx = dg_mutex_create();

    dg_udp_server_config_init(&ucfg);
    ucfg.bind_addr      = "127.0.0.1";
    ucfg.port           = 0; /* OS ephemeral port */
    ucfg.worker_threads = 4;
    ucfg.on_datagram    = sample_udp_handler;
    ucfg.user_ctx       = &uctx;

    usrv = dg_udp_server_create(&ucfg);
    if (usrv == NULL || dg_udp_server_start(usrv) != DG_NET_OK) {
        fprintf(stderr, "Failed to start UDP server (os_err=%d)\n", dg_net_last_error());
        dg_udp_server_destroy(usrv);
        dg_mutex_destroy(uctx.mtx);
        return -1;
    }
    printf("UDP server bound on 127.0.0.1:%u\n", (unsigned int)dg_udp_server_port(usrv));

    {
        dg_thread *uthreads[NET_CLIENTS];
        udp_client_task utasks[NET_CLIENTS];
        int total_ok = 0;

        for (i = 0; i < NET_CLIENTS; i++) {
            utasks[i].port      = dg_udp_server_port(usrv);
            utasks[i].client_id = i + 1;
            utasks[i].msg_count = NET_MSGS_PER_CLI;
            utasks[i].ok_count  = 0;
            uthreads[i] = dg_thread_create_oneshot(sample_udp_client_worker, NULL, &utasks[i], 0);
        }
        for (i = 0; i < NET_CLIENTS; i++) {
            if (uthreads[i] != NULL) {
                (void)dg_thread_join(uthreads[i], DG_WAIT_INFINITE);
                dg_thread_destroy(uthreads[i]);
            }
            total_ok += utasks[i].ok_count;
        }
        (void)dg_udp_server_get_stats(usrv, &ustats);
        printf("UDP verified: %d/%d ACKed | in=%lu, out=%lu, dropped=%lu\n",
               total_ok, NET_CLIENTS * NET_MSGS_PER_CLI,
               (unsigned long)ustats.datagrams_in,
               (unsigned long)ustats.datagrams_out,
               (unsigned long)ustats.datagrams_dropped);
        if (total_ok != NET_CLIENTS * NET_MSGS_PER_CLI || ustats.datagrams_dropped != 0) {
            ok = 0;
        }
    }

    /* UDP loopback RTT benchmark */
    {
        dg_udp_client *ucli = dg_udp_client_create(DG_NET_AF_IPV4);
        char rbuf[64];
        dg_dt_u64 b0 = dg_dt_tick_us64();
        int b_ok = 0;
        if (ucli != NULL) {
            (void)dg_udp_client_set_timeouts(ucli, 3000UL, 3000UL);
            for (i = 0; i < NET_UDP_BENCH_N; i++) {
                ssize_t r;
                if (dg_udp_client_sendto(ucli, "127.0.0.1", dg_udp_server_port(usrv), "PING", 4) == 4) {
                    r = dg_udp_client_recvfrom(ucli, rbuf, sizeof(rbuf) - 1, NULL);
                    if (r == 8 && memcmp(rbuf, "ACK:PING", 8) == 0) {
                        b_ok++;
                    }
                }
            }
            dg_udp_client_close(ucli);
        }
        {
            double bms = (double)(dg_dt_tick_us64() - b0) / 1000.0;
            printf("UDP bench   : %d/%d RTTs in %.3f ms (%.0f pkt/sec)\n",
                   b_ok, NET_UDP_BENCH_N, bms, bms > 0.0 ? ((double)b_ok / (bms / 1000.0)) : 0.0);
            if (b_ok != NET_UDP_BENCH_N) ok = 0;
        }
    }

    dg_udp_server_destroy(usrv);
    dg_mutex_destroy(uctx.mtx);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] dgnet_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return ok ? 0 : -1;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = dgnet_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
