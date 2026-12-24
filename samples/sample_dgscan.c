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
 * @file sample_dgscan.c
 * @brief Angry IP Scanner-style multithreaded TCP/IP & port scanner CLI built
 *        on the reusable @c dgscan core engine and @c dggetopt.
 *
 * Standalone CLI usage examples:
 * @code
 *   sample_dgscan -r 192.168.1.0/24 -p 22,80,443,445,3389 -t 64 -w 250
 *   sample_dgscan 192.168.1.1-50 -p 80,443,8000-8010 --csv
 *   sample_dgscan --help
 * @endcode
 *
 * When invoked with no target range (or from @c sample_all --all), runs a
 * self-contained loopback demonstration against a temporary ::dg_tcp_server
 * to verify live host discovery, RTT measurement, open port reporting, and
 * async callback delivery with zero external network dependencies.
 */

#include "libdglib.h"
#include "dgscan.h"
#include "dgnet.h"
#include "dggetopt.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct scan_cli_ctx {
    int    csv_mode;
    size_t reported_hosts;
    size_t reported_open_ports;
    unsigned short expect_port;
    int    found_expect_port;
} scan_cli_ctx;

static void cli_on_host(const dg_scan_host_result *res, void *user_ctx)
{
    scan_cli_ctx *ctx = (scan_cli_ctx *)user_ctx;
    char ports_str[256];
    size_t pos = 0;
    size_t i;

    ports_str[0] = '\0';
    for (i = 0; i < res->open_port_count; i++) {
        char pbuf[16];
        size_t plen;
        if (ctx != NULL && ctx->expect_port != 0 && res->open_ports[i] == ctx->expect_port) {
            ctx->found_expect_port = 1;
        }
        sprintf(pbuf, "%s%u", (i > 0) ? "," : "", (unsigned int)res->open_ports[i]);
        plen = strlen(pbuf);
        if (pos + plen < sizeof(ports_str) - 1) {
            memcpy(ports_str + pos, pbuf, plen);
            pos += plen;
            ports_str[pos] = '\0';
        }
    }

    if (ctx != NULL) {
        ctx->reported_hosts++;
        ctx->reported_open_ports += res->open_port_count;
    }

    if (ctx != NULL && ctx->csv_mode) {
        printf("%s,%s,%.2f,%s,\"%s\"\n",
               res->ip,
               res->alive ? "ALIVE" : "DEAD",
               res->alive ? res->rtt_ms : -1.0,
               res->hostname[0] ? res->hostname : "",
               ports_str);
    } else {
        char rtt_str[24];
        if (res->alive && res->rtt_ms >= 0.0) {
            sprintf(rtt_str, "%.2f ms", res->rtt_ms);
        } else {
            strcpy(rtt_str, "-");
        }
        printf("  %-15s  %-5s  %9s  %-28s  %s\n",
               res->ip,
               res->alive ? "ALIVE" : "DEAD",
               rtt_str,
               res->hostname[0] ? res->hostname : "-",
               ports_str[0] ? ports_str : "-");
    }
    fflush(stdout);
}

static void cli_on_complete(const dg_scan_stats *stats, int cancelled, void *user_ctx)
{
    scan_cli_ctx *ctx = (scan_cli_ctx *)user_ctx;
    if (ctx != NULL && ctx->csv_mode) {
        return;
    }
    printf("--------------------------------------------------------------------------------\n");
    printf("Scan %s: %lu/%lu hosts scanned | %lu alive, %lu dead | %lu open ports | %.2f ms\n",
           cancelled ? "CANCELLED" : "COMPLETE",
           (unsigned long)stats->scanned_hosts,
           (unsigned long)stats->total_hosts,
           (unsigned long)stats->alive_hosts,
           (unsigned long)stats->dead_hosts,
           (unsigned long)stats->total_open_ports,
           stats->elapsed_ms);
}

static void demo_tcp_dummy_handler(dg_tcp_conn *conn, void *user_ctx)
{
    char buf[16];
    (void)user_ctx;
    /* Wait briefly for probe close */
    (void)dg_tcp_conn_recv(conn, buf, sizeof(buf));
}

int dgscan_test(int argc, char *argv[])
{
    dg_dt_u64 t0_ms, t0_us, dt_ms, dt_us;
    dg_getopt_data gopt;
    int flag_help      = 0;
    int flag_all       = 0;
    int flag_no_dns    = 0;
    int flag_open_only = 0;
    int flag_csv       = 0;
    const char *range_spec = NULL;
    const char *port_spec  = NULL;
    size_t threads         = DG_SCAN_DEFAULT_THREADS;
    unsigned long timeout  = DG_SCAN_DEFAULT_TIMEOUT;
    int opt;
    int opt_idx = 0;
    int demo_mode = 0;

    dg_scan_config scfg;
    dg_scanner *scanner = NULL;
    scan_cli_ctx ctx;
    dg_tcp_server *demo_srv = NULL;
    unsigned short demo_port = 0;
    int rc = 0;

    dgoption opts[10];

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    memset(opts, 0, sizeof(opts));
    opts[0].name = "range";     opts[0].has_arg = DG_REQUIRED_ARGUMENT; opts[0].flag = NULL;            opts[0].val = 'r'; opts[0].desc = "Target IPv4/range/CIDR (e.g. 192.168.1.0/24 or 192.168.1.1-50)";
    opts[1].name = "ports";     opts[1].has_arg = DG_REQUIRED_ARGUMENT; opts[1].flag = NULL;            opts[1].val = 'p'; opts[1].desc = "TCP port list/ranges (e.g. 22,80,443,8000-8010)";
    opts[2].name = "threads";   opts[2].has_arg = DG_REQUIRED_ARGUMENT; opts[2].flag = NULL;            opts[2].val = 't'; opts[2].desc = "Worker thread count (default 32)";
    opts[3].name = "timeout";   opts[3].has_arg = DG_REQUIRED_ARGUMENT; opts[3].flag = NULL;            opts[3].val = 'w'; opts[3].desc = "Connect timeout per port in ms (default 300)";
    opts[4].name = "all";       opts[4].has_arg = DG_NO_ARGUMENT;       opts[4].flag = &flag_all;       opts[4].val = 'a'; opts[4].desc = "Display dead/unresponsive hosts as well as alive hosts";
    opts[5].name = "no-dns";    opts[5].has_arg = DG_NO_ARGUMENT;       opts[5].flag = &flag_no_dns;    opts[5].val = 'n'; opts[5].desc = "Skip reverse-DNS hostname resolution";
    opts[6].name = "open-only"; opts[6].has_arg = DG_NO_ARGUMENT;       opts[6].flag = &flag_open_only; opts[6].val = 'o'; opts[6].desc = "Require >= 1 open port to mark alive (ignore TCP RST)";
    opts[7].name = "csv";       opts[7].has_arg = DG_NO_ARGUMENT;       opts[7].flag = &flag_csv;       opts[7].val = 'c'; opts[7].desc = "Emit CSV output instead of aligned table";
    opts[8].name = "help";      opts[8].has_arg = DG_NO_ARGUMENT;       opts[8].flag = &flag_help;      opts[8].val = 'h'; opts[8].desc = "Show this usage help and exit";

    dg_getopt_init(&gopt);
    gopt.dg_opterr = 1;

    /* Parse CLI arguments when supplied */
    if (argc > 1 && argv != NULL) {
        while ((opt = dg_getopt_long_r(argc, argv, "r:p:t:w:anoch", opts, &opt_idx, &gopt)) != -1) {
            if (opt == 'r') {
                range_spec = gopt.dg_optarg;
            } else if (opt == 'p') {
                port_spec = gopt.dg_optarg;
            } else if (opt == 't') {
                long v = strtol(gopt.dg_optarg, NULL, 10);
                if (v > 0) threads = (size_t)v;
            } else if (opt == 'w') {
                long v = strtol(gopt.dg_optarg, NULL, 10);
                if (v > 0) timeout = (unsigned long)v;
            } else if (opt == '?') {
                return -1;
            }
        }
        if (range_spec == NULL && gopt.dg_optind < argc) {
            range_spec = argv[gopt.dg_optind];
        }
    }

    if (flag_help) {
        printf("Angry IP Scanner-style multithreaded TCP/IP & port scanner (%s %s).\n",
               libdglib_getname(NULL), libdglib_getversion(NULL));
        dg_getopt_print_help(stdout,
                             (argc > 0 && argv != NULL && argv[0] != NULL) ? argv[0] : "sample_dgscan",
                             "[OPTIONS] [RANGE]",
                             opts);
        return 0;
    }

    dg_scan_config_init(&scfg);
    memset(&ctx, 0, sizeof(ctx));
    ctx.csv_mode = flag_csv;

    if (range_spec == NULL) {
        /* Self-contained loopback demonstration mode (no external network required) */
        dg_tcp_server_config tcfg;
        demo_mode = 1;

        dg_tcp_server_config_init(&tcfg);
        tcfg.bind_addr      = "127.0.0.1";
        tcfg.port           = 0;
        tcfg.worker_threads = 2;
        tcfg.io_timeout_ms  = 500UL;
        tcfg.on_client      = demo_tcp_dummy_handler;

        demo_srv = dg_tcp_server_create(&tcfg);
        if (demo_srv == NULL || dg_tcp_server_start(demo_srv) != DG_NET_OK) {
            fprintf(stderr, "Failed to start local loopback target server\n");
            dg_tcp_server_destroy(demo_srv);
            return -1;
        }
        demo_port = dg_tcp_server_port(demo_srv);
        ctx.expect_port = demo_port;

        (void)dg_scan_parse_range("127.0.0.1", &scfg.start_ip, &scfg.end_ip);
        scfg.ports[0]       = demo_port;
        scfg.ports[1]       = (unsigned short)((demo_port < 65534) ? (demo_port + 1) : (demo_port - 1));
        scfg.ports[2]       = (unsigned short)((demo_port < 65533) ? (demo_port + 2) : (demo_port - 2));
        scfg.port_count     = 3;
        scfg.worker_threads = 4;
        scfg.timeout_ms     = 250UL;
        scfg.flags          = DG_SCAN_FLAG_ONLY_ALIVE | DG_SCAN_FLAG_RESOLVE_DNS | DG_SCAN_FLAG_RST_IS_ALIVE;
    } else {
        if (dg_scan_parse_range(range_spec, &scfg.start_ip, &scfg.end_ip) != DG_SCAN_OK) {
            fprintf(stderr, "Invalid IPv4 range/CIDR specification: \"%s\"\n", range_spec);
            return -1;
        }
        if (port_spec != NULL) {
            if (dg_scan_parse_ports(port_spec, scfg.ports, DG_SCAN_MAX_PORTS, &scfg.port_count) != DG_SCAN_OK) {
                fprintf(stderr, "Invalid port specification: \"%s\"\n", port_spec);
                return -1;
            }
        }
        scfg.worker_threads = threads;
        scfg.timeout_ms     = timeout;
        scfg.flags          = 0U;
        if (!flag_all)       scfg.flags |= DG_SCAN_FLAG_ONLY_ALIVE;
        if (!flag_no_dns)    scfg.flags |= DG_SCAN_FLAG_RESOLVE_DNS;
        if (!flag_open_only) scfg.flags |= DG_SCAN_FLAG_RST_IS_ALIVE;
    }

    scfg.on_host     = cli_on_host;
    scfg.on_complete = cli_on_complete;
    scfg.user_ctx    = &ctx;

    if (flag_csv) {
        printf("IP,Status,RTT_ms,Hostname,OpenPorts\n");
    } else {
        char s_ip[DG_NET_ADDR_STRLEN];
        char e_ip[DG_NET_ADDR_STRLEN];
        (void)dg_scan_ipv4_format(scfg.start_ip, s_ip, sizeof(s_ip));
        (void)dg_scan_ipv4_format(scfg.end_ip,   e_ip, sizeof(e_ip));
        printf("=== %s %s — Angry IP Scanner CLI (%s) ===\n",
               libdglib_getname(NULL), libdglib_getversion(NULL),
               demo_mode ? "Loopback Demo" : "Live Scan");
        printf("Range: %s -> %s (%lu host(s)) | Ports: %lu | Threads: %lu | Timeout: %lu ms\n",
               s_ip, e_ip,
               (unsigned long)((scfg.end_ip - scfg.start_ip) + 1),
               (unsigned long)(scfg.port_count > 0 ? scfg.port_count : 6),
               (unsigned long)scfg.worker_threads,
               scfg.timeout_ms);
        printf("--------------------------------------------------------------------------------\n");
        printf("  %-15s  %-5s  %9s  %-28s  %s\n",
               "IP Address", "State", "Ping/RTT", "Hostname", "Open Ports");
        printf("--------------------------------------------------------------------------------\n");
    }

    scanner = dg_scan_create(&scfg);
    if (scanner == NULL) {
        fprintf(stderr, "Failed to create dg_scanner instance\n");
        dg_tcp_server_destroy(demo_srv);
        return -1;
    }

    /* Demonstrate non-blocking async start + wait (same flow a GUI uses) */
    if (dg_scan_start(scanner) != DG_SCAN_OK) {
        fprintf(stderr, "Failed to start scan\n");
        rc = -1;
    } else {
        (void)dg_scan_wait(scanner, DG_WAIT_INFINITE);
        if (demo_mode && !ctx.found_expect_port) {
            fprintf(stderr, "FAIL: expected open loopback port %u not detected!\n",
                    (unsigned int)demo_port);
            rc = -1;
        }
    }

    dg_scan_destroy(scanner);
    dg_tcp_server_destroy(demo_srv);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    if (!flag_csv) {
        printf("\n[Benchmark] dgscan_test elapsed: %.3f ms (%lu ms tick)\n",
               (double)dt_us / 1000.0, (unsigned long)dt_ms);
    }
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = dgscan_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
