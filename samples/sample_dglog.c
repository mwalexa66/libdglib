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
 * @file sample_dglog.c
 * @brief Beginner tutorial & benchmark for the thread-safe 32 KiB buffered
 *        logging module (@c dglog.c).
 *
 * Demonstrates:
 *  - Part 1: Global singleton logger (pass @c NULL) with custom ::dg_log_fn
 *            callback + @c user_ctx, severity filtering (Info/Verbose/Debug/
 *            Warning/Error), and OS system error formatting.
 *  - Part 2: Independent ::dg_logger instance with 32 KiB buffered file output
 *            (truncate + append modes), verified on disk and cleaned up.
 *  - Part 3: Multi-threaded concurrent logging using ::dg_thread +
 *            @c dg_log_safe_* synchronization.
 *  - Part 4: Buffered throughput benchmark (20,000 log lines into 32 KiB stream).
 */

#include "libdglib.h"
#include "dglog.h"
#include "dgthread.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DGLOG_TEMP_FILE   "sample_dglog_tmp.log"
#define DGLOG_BENCH_LINES 20000

typedef struct log_cb_stats {
    size_t counts[5];
    size_t total;
    int    echo;
} log_cb_stats;

static void sample_log_callback(const char *msg, dg_log_level level, void *user_ctx)
{
    static const char *names[5] = { "INFO", "VERB", "DBG ", "WARN", "ERR " };
    log_cb_stats *st = (log_cb_stats *)user_ctx;

    if (st != NULL) {
        if ((int)level >= 0 && (int)level <= 4) {
            st->counts[(int)level]++;
        }
        st->total++;
        if (st->echo) {
            printf("  [CB:%s] %s\n",
                   ((int)level >= 0 && (int)level <= 4) ? names[(int)level] : "????",
                   msg != NULL ? msg : "");
        }
    }
}

typedef struct worker_log_ctx {
    dg_logger *logger;
    int        worker_id;
    int        lines;
} worker_log_ctx;

static int log_worker_fn(dg_thread *th, void *user_ctx)
{
    worker_log_ctx *w = (worker_log_ctx *)user_ctx;
    int i;

    (void)th;
    for (i = 0; i < w->lines; i++) {
        dg_log_safe_info(w->logger, "worker=%d seq=%03d status=OK", w->worker_id, i);
    }
    return 0;
}

static size_t count_file_lines(const char *path)
{
    FILE *fp = fopen(path, "rb");
    size_t lines = 0;
    int ch;

    if (fp == NULL) {
        return 0;
    }
    while ((ch = fgetc(fp)) != EOF) {
        if (ch == '\n') {
            lines++;
        }
    }
    fclose(fp);
    return lines;
}

int dglog_test(int argc, char *argv[])
{
    dg_dt_u64 t0_ms, t0_us, dt_ms, dt_us;
    log_cb_stats stats;
    dg_logger *file_log = NULL;
    size_t nlines;
    int rc;

    (void)argc;
    (void)argv;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    /* ------------------------------------------------------------------
     * Part 1: Global Singleton Logger + Callback + Level Filtering
     * ------------------------------------------------------------------ */
    printf("=== Part 1: Global Singleton Logger & Callback Routing ===\n");
    memset(&stats, 0, sizeof(stats));
    stats.echo = 1;

    dg_log_set_enabled(NULL, 1);
    dg_log_set_verbose(NULL, 0);
    dg_log_set_debug(NULL, 1);
    dg_log_set_warning(NULL, 1);
    dg_log_set_callback(NULL, sample_log_callback);
    dg_log_set_user_ctx(NULL, &stats);

    dg_log_info(NULL, "Application %s v%s initialized", libdglib_getname(NULL), libdglib_getversion(NULL));
    dg_log_verbose(NULL, "This verbose message is filtered out (verbose=0)");
    dg_log_debug(NULL, "Debug trace: hex=0x%04X float=%.2f", 0xBEEFU, 3.14159);
    dg_log_warning(NULL, "Disk watermark at %d%%", 88);
    dg_log_error(NULL, 2UL, "Simulated open failure for %s", "missing.cfg");

    printf("Callback tally: total=%lu (I=%lu V=%lu D=%lu W=%lu E=%lu)\n\n",
           (unsigned long)stats.total,
           (unsigned long)stats.counts[DG_LOG_INFO],
           (unsigned long)stats.counts[DG_LOG_VERBOSE],
           (unsigned long)stats.counts[DG_LOG_DEBUG],
           (unsigned long)stats.counts[DG_LOG_WARNING],
           (unsigned long)stats.counts[DG_LOG_ERROR]);

    if (stats.total != 4 || stats.counts[DG_LOG_VERBOSE] != 0 || stats.counts[DG_LOG_ERROR] != 1) {
        fprintf(stderr, "dglog Part 1 tally mismatch!\n");
        dg_log_global_shutdown();
        return -1;
    }
    dg_log_global_shutdown();

    /* ------------------------------------------------------------------
     * Part 2: 32 KiB Buffered File Logger (Truncate + Append)
     * ------------------------------------------------------------------ */
    printf("=== Part 2: 32 KiB Buffered File Logger (Truncate & Append) ===\n");
    file_log = dg_log_create();
    if (file_log == NULL) {
        return -1;
    }

    /* Creating file before enabling log_to_file returns DG_LOG_ERR_DISABLED */
    rc = dg_log_create_file(file_log, DGLOG_TEMP_FILE, -1);
    printf("dg_log_create_file before set_to_file(1, 0): rc=%d (expected %d)\n",
           rc, DG_LOG_ERR_DISABLED);
    if (rc != DG_LOG_ERR_DISABLED) {
        dg_log_destroy(file_log);
        return -1;
    }

    /* Mode 1: append=1 on non-existent file auto-creates it */
    remove(DGLOG_TEMP_FILE);
    dg_log_set_enabled(file_log, 1);
    dg_log_set_to_file(file_log, 1, 1);
    dg_log_set_verbose(file_log, 1);
    dg_log_set_warning(file_log, 1);

    if (dg_log_create_file(file_log, DGLOG_TEMP_FILE, -1) != DG_LOG_OK) {
        dg_log_destroy(file_log);
        return -1;
    }
    dg_log_info(file_log, "Session 1 start (auto-created in append mode)");
    dg_log_verbose(file_log, "Session 1 verbose line");
    dg_log_finish(file_log);

    /* Mode 2: Reopen with logger append=1 -> appends to existing file */
    if (dg_log_create_file(file_log, DGLOG_TEMP_FILE, -1) != DG_LOG_OK) {
        dg_log_destroy(file_log);
        return -1;
    }
    dg_log_warning(file_log, "Session 2 appended warning");
    dg_log_error_str(file_log, 0UL, "Session 2 error entry");
    dg_log_finish(file_log);

    nlines = count_file_lines(DGLOG_TEMP_FILE);
    printf("File lines verified after auto-create + append: %lu (expected 4)\n",
           (unsigned long)nlines);
    if (nlines != 4) {
        dg_log_destroy(file_log);
        remove(DGLOG_TEMP_FILE);
        return -1;
    }

    /* Mode 3: Switch to append=0 -> creates a fresh truncated log file */
    dg_log_set_to_file(file_log, 1, 0);
    if (dg_log_create_file(file_log, DGLOG_TEMP_FILE, -1) != DG_LOG_OK) {
        dg_log_destroy(file_log);
        remove(DGLOG_TEMP_FILE);
        return -1;
    }
    dg_log_info(file_log, "Session 3 fresh log file (truncated)");
    dg_log_finish(file_log);

    nlines = count_file_lines(DGLOG_TEMP_FILE);
    printf("File lines verified after create-new (append=0): %lu (expected 1)\n\n",
           (unsigned long)nlines);
    if (nlines != 1) {
        dg_log_destroy(file_log);
        remove(DGLOG_TEMP_FILE);
        return -1;
    }

    /* ------------------------------------------------------------------
     * Part 3: Multi-Threaded Concurrent SafeLog (4 threads x 50 lines)
     * ------------------------------------------------------------------ */
    printf("=== Part 3: Multi-Threaded dg_log_safe_info (4 threads x 50 lines) ===\n");
    {
        dg_thread *threads[4];
        worker_log_ctx wctx[4];
        dg_thread_config cfg;
        int i;

        if (dg_log_create_file(file_log, DGLOG_TEMP_FILE, 0) != DG_LOG_OK) {
            dg_log_destroy(file_log);
            remove(DGLOG_TEMP_FILE);
            return -1;
        }

        for (i = 0; i < 4; i++) {
            wctx[i].logger = file_log;
            wctx[i].worker_id = i + 1;
            wctx[i].lines = 50;
            memset(&cfg, 0, sizeof(cfg));
            cfg.work_fn = log_worker_fn;
            cfg.user_ctx = &wctx[i];
            cfg.mode = DG_THREAD_ONESHOT;
            cfg.create_flags = DG_THREAD_START_IMMEDIATE;
            threads[i] = dg_thread_create(&cfg);
        }
        for (i = 0; i < 4; i++) {
            if (threads[i] != NULL) {
                dg_thread_join(threads[i], DG_WAIT_INFINITE);
                dg_thread_destroy(threads[i]);
            }
        }
        dg_log_finish(file_log);

        nlines = count_file_lines(DGLOG_TEMP_FILE);
        printf("Concurrent lines written cleanly: %lu (expected 200)\n\n",
               (unsigned long)nlines);
        if (nlines != 200) {
            dg_log_destroy(file_log);
            remove(DGLOG_TEMP_FILE);
            return -1;
        }
    }

    /* ------------------------------------------------------------------
     * Part 4: 32 KiB Buffered Throughput Benchmark
     * ------------------------------------------------------------------ */
    printf("=== Part 4: 32 KiB Buffered File Benchmark (%d lines) ===\n",
           DGLOG_BENCH_LINES);
    {
        dg_dt_u64 b0_ms, b0_us, bdt_ms, bdt_us;
        double bms;
        int i;

        if (dg_log_create_file(file_log, DGLOG_TEMP_FILE, 0) != DG_LOG_OK) {
            dg_log_destroy(file_log);
            remove(DGLOG_TEMP_FILE);
            return -1;
        }

        b0_ms = dg_dt_tick_count64();
        b0_us = dg_dt_tick_us64();
        for (i = 0; i < DGLOG_BENCH_LINES; i++) {
            dg_log_info(file_log, "bench_event id=%d payload=VTBS-VTSP-OK", i);
        }
        dg_log_finish(file_log);
        bdt_ms = dg_dt_tick_count64() - b0_ms;
        bdt_us = dg_dt_tick_us64() - b0_us;
        bms = (double)bdt_us / 1000.0;

        nlines = count_file_lines(DGLOG_TEMP_FILE);
        printf("  Logged %lu lines in %.3f ms (%lu ms tick) | %.0f lines/sec\n",
               (unsigned long)nlines, bms, (unsigned long)bdt_ms,
               bms > 0.0 ? ((double)nlines / (bms / 1000.0)) : 0.0);
    }

    dg_log_destroy(file_log);
    remove(DGLOG_TEMP_FILE);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] dglog_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return 0;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dglog_test(argc, argv);
}
#endif
