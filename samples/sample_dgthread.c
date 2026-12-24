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
 * @file sample_dgthread.c
 * @brief Beginner walkthrough and stress benchmark for @c dgthread
 *        (Win32/POSIX threads, mutex/critical section, events, precision
 *        threaded timer, event-driven worker loop, and performance counters).
 */

#include "libdglib.h"
#include "dgthread.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Part 1: One-Shot Worker Created Suspended + Post-Work Notify Callback
 * ========================================================================= */
typedef struct oneshot_ctx {
    unsigned long worker_tid;
    int           work_ran;
    int           notify_ran;
    int           notify_seen_rc;
    long          result_sum;
} oneshot_ctx;

static int oneshot_work(dg_thread *th, void *user_ctx)
{
    oneshot_ctx *ctx = (oneshot_ctx *)user_ctx;
    long i;
    long sum = 0;

    for (i = 1; i <= 10000; i++) {
        sum += i;
    }

    dg_thread_lock(th);
    ctx->worker_tid = dg_thread_current_id();
    ctx->work_ran   = 1;
    ctx->result_sum = sum;
    dg_thread_unlock(th);

    return 42; /* Custom exit code */
}

static void oneshot_notify(dg_thread *th, int work_rc, void *user_ctx)
{
    oneshot_ctx *ctx = (oneshot_ctx *)user_ctx;
    dg_thread_lock(th);
    ctx->notify_ran     = 1;
    ctx->notify_seen_rc = work_rc;
    dg_thread_unlock(th);
}

static int dgth_part1_oneshot(void)
{
    oneshot_ctx ctx;
    dg_thread *th;
    dg_thread *unused_susp;
    dg_thread_perf perf;
    unsigned long main_tid;
    int ok;

    printf("=== Part 1: One-Shot Worker (Create Suspended + Notify Callback) ===\n");
    ok = 1;
    memset(&ctx, 0, sizeof(ctx));
    main_tid = dg_thread_current_id();

    /* Create suspended -> configure ctx -> launch via dg_thread_start() */
    th = dg_thread_create_oneshot(oneshot_work, oneshot_notify, NULL, 1);
    if (th == NULL) {
        return -1;
    }
    dg_thread_sleep_ms(15);
    if (ctx.work_ran != 0) {
        ok = 0;
    }
    printf("  Created suspended: state=%d, work_ran=%d (expected 0)\n",
           dg_thread_state(th), ctx.work_ran);

    dg_thread_set_ctx(th, &ctx);
    dg_thread_start(th);

    if (dg_thread_join(th, 5000UL) != DG_WAIT_OK) {
        ok = 0;
    }
    dg_thread_get_perf(th, &perf);

    printf("  Joined cleanly   : main_tid=%lu, worker_tid=%lu, exit_code=%d, sum=%ld\n",
           main_tid, ctx.worker_tid, dg_thread_exit_code(th), ctx.result_sum);
    printf("  Notify callback  : ran=%d (seen_rc=%d) | perf: iters=%lu, exec=%.0f us\n",
           ctx.notify_ran, ctx.notify_seen_rc, perf.iterations, (double)perf.last_exec_us);

    if (!ctx.work_ran || !ctx.notify_ran || ctx.notify_seen_rc != 42 ||
        dg_thread_exit_code(th) != 42 || ctx.result_sum != 50005000L ||
        ctx.worker_tid == main_tid || perf.iterations != 1UL) {
        ok = 0;
    }
    dg_thread_destroy(th);

    /* Verify destroying a never-started suspended thread never deadlocks or leaks */
    unused_susp = dg_thread_create_oneshot(oneshot_work, NULL, &ctx, 1);
    if (unused_susp == NULL) {
        ok = 0;
    } else {
        dg_thread_destroy(unused_susp);
    }

    printf("One-shot verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Drift-Free Periodic Service Timer + Pause/Resume + Perf Counter
 * ========================================================================= */
typedef struct timer_ctx {
    unsigned long ticks;
    unsigned long notifications;
} timer_ctx;

static int timer_work(dg_thread *th, void *user_ctx)
{
    timer_ctx *ctx = (timer_ctx *)user_ctx;
    volatile unsigned long spin;

    /* Simulate tiny ~100-iteration service heartbeat workload */
    for (spin = 0; spin < 200UL; spin++) {
        /* busy work */
    }

    dg_thread_lock(th);
    ctx->ticks++;
    dg_thread_unlock(th);
    return 0; /* Continue looping */
}

static void timer_notify(dg_thread *th, int work_rc, void *user_ctx)
{
    timer_ctx *ctx = (timer_ctx *)user_ctx;
    (void)work_rc;
    /* Simulated SendMessage / QueueAsync hook */
    dg_thread_lock(th);
    ctx->notifications++;
    dg_thread_unlock(th);
}

static int dgth_part2_periodic_timer(void)
{
    timer_ctx ctx;
    dg_thread *th;
    dg_thread_perf perf;
    unsigned long ticks_at_pause;
    unsigned long ticks_after_pause;
    int ok;

    printf("\n=== Part 2: Periodic Service Timer (25 ms -> Pause -> 15 ms) ===\n");
    ok = 1;
    memset(&ctx, 0, sizeof(ctx));

    th = dg_thread_create_timer(timer_work, timer_notify, &ctx, 25UL, 0);
    if (th == NULL) {
        return -1;
    }

    dg_thread_sleep_ms(115);

    /* Pause cooperatively between iterations */
    dg_thread_suspend(th);
    dg_thread_sleep_ms(35); /* Allow any in-flight tick to finish */
    dg_thread_lock(th);
    ticks_at_pause = ctx.ticks;
    dg_thread_unlock(th);

    dg_thread_sleep_ms(70);
    dg_thread_lock(th);
    ticks_after_pause = ctx.ticks;
    dg_thread_unlock(th);

    /* Dynamically speed up timer to 15 ms and resume */
    dg_thread_set_interval(th, 15UL);
    dg_thread_resume(th);
    dg_thread_sleep_ms(85);

    if (dg_thread_stop(th, 5000UL) != DG_WAIT_OK) {
        ok = 0;
    }
    dg_thread_get_perf(th, &perf);

    printf("  Ticks before pause=%lu, during 70ms pause=%lu (frozen=%d), final=%lu (notifies=%lu)\n",
           ticks_at_pause, ticks_after_pause,
           (ticks_at_pause == ticks_after_pause),
           ctx.ticks, ctx.notifications);
    printf("  Perf counter: iters=%lu, min=%.0f us, avg=%.1f us, max=%.0f us, uptime=%.1f ms\n",
           perf.iterations, (double)perf.min_exec_us, perf.avg_exec_us,
           (double)perf.max_exec_us, (double)perf.uptime_us / 1000.0);

    if (ticks_at_pause < 2UL || ticks_after_pause != ticks_at_pause ||
        ctx.ticks <= ticks_at_pause || ctx.notifications != ctx.ticks ||
        perf.iterations != ctx.ticks) {
        ok = 0;
    }

    dg_thread_destroy(th);
    printf("Periodic timer verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Zero-CPU Event-Driven Loop (interval_ms == 0) + dg_thread_trigger()
 * ========================================================================= */
typedef struct evloop_ctx {
    unsigned long jobs_done;
    unsigned long target_jobs;
    dg_event     *all_done_ev;
} evloop_ctx;

static int evloop_work(dg_thread *th, void *user_ctx)
{
    evloop_ctx *ctx = (evloop_ctx *)user_ctx;
    dg_thread_lock(th);
    ctx->jobs_done++;
    dg_thread_unlock(th);
    return 0;
}

static void evloop_notify(dg_thread *th, int work_rc, void *user_ctx)
{
    evloop_ctx *ctx = (evloop_ctx *)user_ctx;
    int done;
    (void)work_rc;

    dg_thread_lock(th);
    done = (ctx->jobs_done >= ctx->target_jobs) ? 1 : 0;
    dg_thread_unlock(th);
    if (done) {
        dg_event_set(ctx->all_done_ev);
    }
}

static int dgth_part3_event_driven(void)
{
    evloop_ctx ctx;
    dg_thread *th;
    dg_thread_perf perf;
    unsigned long i;
    int wait_rc;
    int ok;

    printf("\n=== Part 3: Event-Driven Worker Loop (interval_ms = 0, Trigger-Only) ===\n");
    ok = 1;

    ctx.jobs_done   = 0;
    ctx.target_jobs = 5UL;
    ctx.all_done_ev = dg_event_create(1, 0);
    if (ctx.all_done_ev == NULL) {
        return -1;
    }

    /* Standalone event timeout check */
    if (dg_event_wait(ctx.all_done_ev, 10UL) != DG_WAIT_TIMEOUT) {
        ok = 0;
    }

    /* interval_ms == 0: thread sleeps at 0% CPU until dg_thread_trigger() */
    th = dg_thread_create_timer(evloop_work, evloop_notify, &ctx, 0UL, 0);
    if (th == NULL) {
        dg_event_destroy(ctx.all_done_ev);
        return -1;
    }

    dg_thread_sleep_ms(30);
    if (ctx.jobs_done != 0UL) {
        ok = 0;
    }

    /* Fire 5 rapid triggers back-to-back (lossless pending_triggers queue!) */
    for (i = 0; i < 5UL; i++) {
        dg_thread_trigger(th);
    }

    wait_rc = dg_event_wait(ctx.all_done_ev, 5000UL);
    dg_thread_stop(th, 5000UL);
    dg_thread_get_perf(th, &perf);

    printf("  Idle jobs=0 -> 5 burst triggers -> wait_rc=%d, jobs_done=%lu, iters=%lu\n",
           wait_rc, ctx.jobs_done, perf.iterations);
    if (wait_rc != DG_WAIT_OK || ctx.jobs_done != 5UL || perf.iterations != 5UL) {
        ok = 0;
    }

    dg_thread_destroy(th);
    dg_event_destroy(ctx.all_done_ev);
    printf("Event-driven loop verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 4: 4-Thread Mutex Contention Stress Benchmark (200,000 Locked Ops)
 * ========================================================================= */
typedef struct mtx_stress_ctx {
    dg_mutex     *mtx;
    unsigned long shared_counter;
    unsigned long iters_per_thread;
} mtx_stress_ctx;

static int mtx_stress_worker(dg_thread *th, void *user_ctx)
{
    mtx_stress_ctx *ctx = (mtx_stress_ctx *)user_ctx;
    unsigned long i;
    (void)th;

    for (i = 0; i < ctx->iters_per_thread; i++) {
        dg_mutex_lock(ctx->mtx);
        ctx->shared_counter++;
        dg_mutex_unlock(ctx->mtx);
    }
    return 0;
}

static int dgth_part4_mutex_stress(void)
{
    enum { N_WORKERS = 4, ITERS_EACH = 50000 };
    mtx_stress_ctx ctx;
    dg_thread *workers[N_WORKERS];
    int i;
    dg_dt_u64 t0;
    double ms;
    int ok;

    printf("\n=== Part 4: 4-Thread Mutex Contention Stress (%d x %d = %d ops) ===\n",
           N_WORKERS, ITERS_EACH, N_WORKERS * ITERS_EACH);
    ok = 1;

    ctx.mtx              = dg_mutex_create();
    ctx.shared_counter   = 0;
    ctx.iters_per_thread = (unsigned long)ITERS_EACH;
    if (ctx.mtx == NULL) {
        return -1;
    }

    /* Quick trylock sanity check */
    if (!dg_mutex_trylock(ctx.mtx)) {
        ok = 0;
    } else {
        dg_mutex_unlock(ctx.mtx);
    }

    t0 = dg_dt_tick_us64();
    for (i = 0; i < N_WORKERS; i++) {
        workers[i] = dg_thread_create_oneshot(mtx_stress_worker, NULL, &ctx, 0);
        if (workers[i] == NULL) {
            ok = 0;
        }
    }
    for (i = 0; i < N_WORKERS; i++) {
        if (workers[i] != NULL) {
            if (dg_thread_join(workers[i], 10000UL) != DG_WAIT_OK) {
                ok = 0;
            }
            dg_thread_destroy(workers[i]);
        }
    }
    ms = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  Final shared_counter = %lu (expected %lu) in %.3f ms (%.0f lock/unlock ops/s)\n",
           ctx.shared_counter, (unsigned long)(N_WORKERS * ITERS_EACH),
           ms, (ms > 0.0) ? ((double)(N_WORKERS * ITERS_EACH) * 1000.0 / ms) : 0.0);

    if (ctx.shared_counter != (unsigned long)(N_WORKERS * ITERS_EACH)) {
        ok = 0;
    }

    dg_mutex_destroy(ctx.mtx);
    printf("Mutex stress verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

int dgthread_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (dgth_part1_oneshot() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgth_part2_periodic_timer() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgth_part3_event_driven() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgth_part4_mutex_stress() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] dgthread_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dgthread_test(argc, argv);
}
#endif
