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
 * @file dgthread.c
 * @brief Cross-platform Win32 / POSIX threading, mutex/critical-section,
 *        event, precision threaded timer, and performance counter implementation.
 */

#if !defined(_WIN32) && !defined(_WIN64)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  include <pthread.h>
#  include <time.h>
#  include <unistd.h>
#  include <errno.h>
#endif

#include "libdglib.h"
#include "dgthread.h"
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

/* =========================================================================
 * Platform-specific Mutex & Event implementations
 * ========================================================================= */
#if defined(_WIN32) || defined(_WIN64)

struct dg_mutex {
    CRITICAL_SECTION cs;
};

struct dg_event {
    HANDLE handle;
};

dg_mutex EXPORT *dg_mutex_create(void)
{
    dg_mutex *mtx = (dg_mutex *)g_dg_alloc.malloc_fn(sizeof(dg_mutex));
    if (mtx == NULL) {
        return NULL;
    }
    InitializeCriticalSection(&mtx->cs);
    return mtx;
}

void EXPORT dg_mutex_destroy(dg_mutex *mtx)
{
    if (mtx == NULL) {
        return;
    }
    DeleteCriticalSection(&mtx->cs);
    g_dg_alloc.free_fn(mtx);
}

void EXPORT dg_mutex_lock(dg_mutex *mtx)
{
    if (mtx != NULL) {
        EnterCriticalSection(&mtx->cs);
    }
}

int EXPORT dg_mutex_trylock(dg_mutex *mtx)
{
    if (mtx == NULL) {
        return 0;
    }
    return TryEnterCriticalSection(&mtx->cs) ? 1 : 0;
}

void EXPORT dg_mutex_unlock(dg_mutex *mtx)
{
    if (mtx != NULL) {
        LeaveCriticalSection(&mtx->cs);
    }
}

dg_event EXPORT *dg_event_create(int manual_reset, int initial_state)
{
    dg_event *ev = (dg_event *)g_dg_alloc.malloc_fn(sizeof(dg_event));
    if (ev == NULL) {
        return NULL;
    }
    ev->handle = CreateEventA(NULL,
                              manual_reset ? TRUE : FALSE,
                              initial_state ? TRUE : FALSE,
                              NULL);
    if (ev->handle == NULL) {
        g_dg_alloc.free_fn(ev);
        return NULL;
    }
    return ev;
}

void EXPORT dg_event_destroy(dg_event *ev)
{
    if (ev == NULL) {
        return;
    }
    if (ev->handle != NULL) {
        CloseHandle(ev->handle);
        ev->handle = NULL;
    }
    g_dg_alloc.free_fn(ev);
}

int EXPORT dg_event_set(dg_event *ev)
{
    if (ev == NULL || ev->handle == NULL) {
        return -1;
    }
    return SetEvent(ev->handle) ? 0 : -1;
}

int EXPORT dg_event_reset(dg_event *ev)
{
    if (ev == NULL || ev->handle == NULL) {
        return -1;
    }
    return ResetEvent(ev->handle) ? 0 : -1;
}

int EXPORT dg_event_wait(dg_event *ev, unsigned long timeout_ms)
{
    DWORD ms;
    DWORD r;

    if (ev == NULL || ev->handle == NULL) {
        return DG_WAIT_ERR;
    }
    ms = (timeout_ms == DG_WAIT_INFINITE) ? INFINITE : (DWORD)timeout_ms;
    r = WaitForSingleObject(ev->handle, ms);
    if (r == WAIT_OBJECT_0) {
        return DG_WAIT_OK;
    }
    if (r == WAIT_TIMEOUT) {
        return DG_WAIT_TIMEOUT;
    }
    return DG_WAIT_ERR;
}

void EXPORT dg_thread_sleep_ms(unsigned long ms)
{
    Sleep((DWORD)ms);
}

unsigned long EXPORT dg_thread_current_id(void)
{
    return (unsigned long)GetCurrentThreadId();
}

#else /* POSIX pthreads */

struct dg_mutex {
    pthread_mutex_t mtx;
};

struct dg_event {
    pthread_mutex_t mtx;
    pthread_cond_t  cv;
    int             manual_reset;
    int             signaled;
    int             use_monotonic;
};

dg_mutex EXPORT *dg_mutex_create(void)
{
    dg_mutex *m = (dg_mutex *)g_dg_alloc.malloc_fn(sizeof(dg_mutex));
    if (m == NULL) {
        return NULL;
    }
    if (pthread_mutex_init(&m->mtx, NULL) != 0) {
        g_dg_alloc.free_fn(m);
        return NULL;
    }
    return m;
}

void EXPORT dg_mutex_destroy(dg_mutex *mtx)
{
    if (mtx == NULL) {
        return;
    }
    pthread_mutex_destroy(&mtx->mtx);
    g_dg_alloc.free_fn(mtx);
}

void EXPORT dg_mutex_lock(dg_mutex *mtx)
{
    if (mtx != NULL) {
        pthread_mutex_lock(&mtx->mtx);
    }
}

int EXPORT dg_mutex_trylock(dg_mutex *mtx)
{
    if (mtx == NULL) {
        return 0;
    }
    return (pthread_mutex_trylock(&mtx->mtx) == 0) ? 1 : 0;
}

void EXPORT dg_mutex_unlock(dg_mutex *mtx)
{
    if (mtx != NULL) {
        pthread_mutex_unlock(&mtx->mtx);
    }
}

dg_event EXPORT *dg_event_create(int manual_reset, int initial_state)
{
    dg_event *ev;
    pthread_condattr_t attr;
    int mono = 0;

    ev = (dg_event *)g_dg_alloc.malloc_fn(sizeof(dg_event));
    if (ev == NULL) {
        return NULL;
    }
    if (pthread_mutex_init(&ev->mtx, NULL) != 0) {
        g_dg_alloc.free_fn(ev);
        return NULL;
    }
    if (pthread_condattr_init(&attr) != 0) {
        pthread_mutex_destroy(&ev->mtx);
        g_dg_alloc.free_fn(ev);
        return NULL;
    }
#if defined(CLOCK_MONOTONIC) && !defined(__APPLE__)
    if (pthread_condattr_setclock(&attr, CLOCK_MONOTONIC) == 0) {
        mono = 1;
    }
#endif
    if (pthread_cond_init(&ev->cv, &attr) != 0) {
        pthread_condattr_destroy(&attr);
        pthread_mutex_destroy(&ev->mtx);
        g_dg_alloc.free_fn(ev);
        return NULL;
    }
    pthread_condattr_destroy(&attr);

    ev->manual_reset  = manual_reset ? 1 : 0;
    ev->signaled      = initial_state ? 1 : 0;
    ev->use_monotonic = mono;
    return ev;
}

void EXPORT dg_event_destroy(dg_event *ev)
{
    if (ev == NULL) {
        return;
    }
    pthread_cond_destroy(&ev->cv);
    pthread_mutex_destroy(&ev->mtx);
    g_dg_alloc.free_fn(ev);
}

int EXPORT dg_event_set(dg_event *ev)
{
    if (ev == NULL) {
        return -1;
    }
    pthread_mutex_lock(&ev->mtx);
    ev->signaled = 1;
    if (ev->manual_reset) {
        pthread_cond_broadcast(&ev->cv);
    } else {
        pthread_cond_signal(&ev->cv);
    }
    pthread_mutex_unlock(&ev->mtx);
    return 0;
}

int EXPORT dg_event_reset(dg_event *ev)
{
    if (ev == NULL) {
        return -1;
    }
    pthread_mutex_lock(&ev->mtx);
    ev->signaled = 0;
    pthread_mutex_unlock(&ev->mtx);
    return 0;
}

static void dg_posix_deadline(struct timespec *ts, unsigned long timeout_ms, int use_mono)
{
    unsigned long add_sec;
    unsigned long add_nsec;

#if defined(CLOCK_MONOTONIC) && !defined(__APPLE__)
    if (use_mono) {
        clock_gettime(CLOCK_MONOTONIC, ts);
    } else {
        clock_gettime(CLOCK_REALTIME, ts);
    }
#else
    (void)use_mono;
    clock_gettime(CLOCK_REALTIME, ts);
#endif
    add_sec  = timeout_ms / 1000UL;
    add_nsec = (timeout_ms % 1000UL) * 1000000UL;
    ts->tv_sec  += (time_t)add_sec;
    ts->tv_nsec += (long)add_nsec;
    if (ts->tv_nsec >= 1000000000L) {
        ts->tv_sec  += 1;
        ts->tv_nsec -= 1000000000L;
    }
}

int EXPORT dg_event_wait(dg_event *ev, unsigned long timeout_ms)
{
    int rc = DG_WAIT_OK;

    if (ev == NULL) {
        return DG_WAIT_ERR;
    }
    pthread_mutex_lock(&ev->mtx);

    if (timeout_ms == 0UL) {
        if (!ev->signaled) {
            rc = DG_WAIT_TIMEOUT;
        }
    } else if (timeout_ms == DG_WAIT_INFINITE) {
        while (!ev->signaled) {
            int pr = pthread_cond_wait(&ev->cv, &ev->mtx);
            if (pr != 0) {
                rc = DG_WAIT_ERR;
                break;
            }
        }
    } else {
        struct timespec ts;
        dg_posix_deadline(&ts, timeout_ms, ev->use_monotonic);
        while (!ev->signaled) {
            int pr = pthread_cond_timedwait(&ev->cv, &ev->mtx, &ts);
            if (pr == ETIMEDOUT) {
                rc = ev->signaled ? DG_WAIT_OK : DG_WAIT_TIMEOUT;
                break;
            }
            if (pr != 0) {
                rc = DG_WAIT_ERR;
                break;
            }
        }
    }

    if (rc == DG_WAIT_OK && !ev->manual_reset) {
        ev->signaled = 0;
    }
    pthread_mutex_unlock(&ev->mtx);
    return rc;
}

void EXPORT dg_thread_sleep_ms(unsigned long ms)
{
    struct timespec req;
    struct timespec rem;

    req.tv_sec  = (time_t)(ms / 1000UL);
    req.tv_nsec = (long)((ms % 1000UL) * 1000000UL);
    while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
        req = rem;
    }
}

unsigned long EXPORT dg_thread_current_id(void)
{
    return (unsigned long)pthread_self();
}

#endif /* Win32 vs POSIX primitives */

/* =========================================================================
 * Managed Thread & Precision Timer Engine (Cross-Platform Core)
 * ========================================================================= */
struct dg_thread {
    dg_thread_fn        work_fn;
    dg_thread_notify_fn notify_fn;
    void               *user_ctx;
    int                 mode;
    unsigned long       interval_ms;
    int                 state;
    int                 stop_req;
    int                 paused;
    int                 exit_code;
    int                 joined;
    unsigned long       pending_triggers;
    unsigned long       os_tid;

    dg_mutex           *ctrl_mtx;   /* Protects control flags, state, perf */
    dg_mutex           *data_mtx;   /* Built-in user-data lock */
    dg_event           *wake_ev;    /* Auto-reset wake / trigger / stop-kick event */
    dg_event           *done_ev;    /* Manual-reset completion event for timed joins */

    /* Integrated microsecond performance counter */
    unsigned long       iterations;
    dg_dt_u64           start_us;
    dg_dt_u64           total_exec_us;
    dg_dt_u64           last_exec_us;
    dg_dt_u64           min_exec_us;
    dg_dt_u64           max_exec_us;

#if defined(_WIN32) || defined(_WIN64)
    HANDLE              os_handle;
#else
    pthread_t           os_thread;
    int                 has_os_thread;
#endif
};

static void dg_th_record_exec(dg_thread *th, dg_dt_u64 exec_us)
{
    dg_mutex_lock(th->ctrl_mtx);
    if (th->iterations == 0UL || exec_us < th->min_exec_us) {
        th->min_exec_us = exec_us;
    }
    if (exec_us > th->max_exec_us) {
        th->max_exec_us = exec_us;
    }
    th->iterations++;
    th->last_exec_us   = exec_us;
    th->total_exec_us += exec_us;
    dg_mutex_unlock(th->ctrl_mtx);
}

static void dg_th_run_iteration(dg_thread *th, int *out_rc)
{
    void *ctx;
    dg_dt_u64 t0;
    dg_dt_u64 dt;
    int rc;

    dg_mutex_lock(th->ctrl_mtx);
    ctx = th->user_ctx;
    dg_mutex_unlock(th->ctrl_mtx);

    t0 = dg_dt_tick_us64();
    rc = th->work_fn(th, ctx);
    if (th->notify_fn != NULL) {
        th->notify_fn(th, rc, ctx);
    }
    dt = dg_dt_tick_us64() - t0;

    dg_th_record_exec(th, dt);
    *out_rc = rc;
}

static void dg_th_body(dg_thread *th)
{
    int rc = 0;
    dg_dt_u64 next_deadline_us = 0;
    int deadline_init = 0;

    dg_mutex_lock(th->ctrl_mtx);
    th->os_tid = dg_thread_current_id();
    dg_mutex_unlock(th->ctrl_mtx);

    /* Wait while initially suspended (or until stop requested) */
    for (;;) {
        int is_paused;
        int stopping;

        dg_mutex_lock(th->ctrl_mtx);
        is_paused = th->paused;
        stopping  = th->stop_req;
        if (stopping) {
            th->state = DG_TH_STATE_STOPPING;
        } else if (is_paused) {
            th->state = DG_TH_STATE_SUSPENDED;
        } else {
            th->state = DG_TH_STATE_RUNNING;
            if (th->start_us == 0) {
                th->start_us = dg_dt_tick_us64();
            }
        }
        dg_mutex_unlock(th->ctrl_mtx);

        if (stopping) {
            goto done;
        }
        if (!is_paused) {
            break;
        }
        (void)dg_event_wait(th->wake_ev, DG_WAIT_INFINITE);
    }

    if (th->mode == DG_THREAD_ONESHOT) {
        dg_th_run_iteration(th, &rc);
        dg_mutex_lock(th->ctrl_mtx);
        th->exit_code = rc;
        dg_mutex_unlock(th->ctrl_mtx);
        goto done;
    }

    /* DG_THREAD_TIMER: periodic (interval_ms > 0) or event-driven (interval_ms == 0) */
    for (;;) {
        int stopping;
        int is_paused;
        unsigned long period_ms;

        dg_mutex_lock(th->ctrl_mtx);
        stopping  = th->stop_req;
        is_paused = th->paused;
        period_ms = th->interval_ms;
        if (stopping) {
            th->state = DG_TH_STATE_STOPPING;
        } else if (is_paused) {
            th->state = DG_TH_STATE_SUSPENDED;
        } else {
            th->state = DG_TH_STATE_RUNNING;
        }
        dg_mutex_unlock(th->ctrl_mtx);

        if (stopping) {
            break;
        }
        if (is_paused) {
            deadline_init = 0;
            (void)dg_event_wait(th->wake_ev, DG_WAIT_INFINITE);
            continue;
        }

        if (period_ms == 0UL) {
            /* Pure event-driven loop: lossless trigger queue + 0% CPU wait */
            int do_work = 0;

            dg_mutex_lock(th->ctrl_mtx);
            if (th->pending_triggers > 0UL) {
                th->pending_triggers--;
                do_work = 1;
            }
            dg_mutex_unlock(th->ctrl_mtx);

            if (!do_work) {
                int wr = dg_event_wait(th->wake_ev, DG_WAIT_INFINITE);
                if (wr != DG_WAIT_OK) {
                    break;
                }
                dg_mutex_lock(th->ctrl_mtx);
                stopping  = th->stop_req;
                is_paused = th->paused;
                if (!stopping && !is_paused && th->pending_triggers > 0UL) {
                    th->pending_triggers--;
                    do_work = 1;
                }
                dg_mutex_unlock(th->ctrl_mtx);
                if (stopping) {
                    break;
                }
                if (is_paused || !do_work) {
                    continue;
                }
            }

            dg_th_run_iteration(th, &rc);
            if (rc != 0) {
                dg_mutex_lock(th->ctrl_mtx);
                th->exit_code = rc;
                dg_mutex_unlock(th->ctrl_mtx);
                break;
            }
        } else {
            /* Drift-free periodic timer */
            dg_dt_u64 period_us = (dg_dt_u64)period_ms * (dg_dt_u64)1000;
            dg_dt_u64 now_us = dg_dt_tick_us64();
            unsigned long wait_ms;
            int wr;

            if (!deadline_init) {
                next_deadline_us = now_us + period_us;
                deadline_init    = 1;
            }

            if (now_us < next_deadline_us) {
                dg_dt_u64 rem_us = next_deadline_us - now_us;
                wait_ms = (unsigned long)((rem_us + 500) / 1000);
                if (wait_ms == 0UL) {
                    wait_ms = 1UL;
                }
                wr = dg_event_wait(th->wake_ev, wait_ms);
            } else {
                wr = DG_WAIT_TIMEOUT;
            }

            dg_mutex_lock(th->ctrl_mtx);
            stopping  = th->stop_req;
            is_paused = th->paused;
            period_ms = th->interval_ms;
            dg_mutex_unlock(th->ctrl_mtx);

            if (stopping) {
                break;
            }
            if (is_paused) {
                deadline_init = 0;
                continue;
            }
            if (period_ms == 0UL) {
                deadline_init = 0;
                continue;
            }

            /* Run iteration on timer expiration OR explicit dg_thread_trigger() */
            if (wr == DG_WAIT_TIMEOUT || wr == DG_WAIT_OK) {
                dg_th_run_iteration(th, &rc);
                if (rc != 0) {
                    dg_mutex_lock(th->ctrl_mtx);
                    th->exit_code = rc;
                    dg_mutex_unlock(th->ctrl_mtx);
                    break;
                }
                period_us = (dg_dt_u64)period_ms * (dg_dt_u64)1000;
                now_us = dg_dt_tick_us64();
                if (wr == DG_WAIT_OK) {
                    /* Triggered early: schedule next tick from now */
                    next_deadline_us = now_us + period_us;
                } else {
                    next_deadline_us += period_us;
                    /* Catch up without burst spiral if work overran > 2 periods */
                    if (next_deadline_us + period_us < now_us) {
                        next_deadline_us = now_us + period_us;
                    }
                }
            }
        }
    }

done:
    dg_mutex_lock(th->ctrl_mtx);
    th->state = DG_TH_STATE_EXITED;
    dg_mutex_unlock(th->ctrl_mtx);
    (void)dg_event_set(th->done_ev);
}

#if defined(_WIN32) || defined(_WIN64)
static DWORD WINAPI dg_win_thread_trampoline(LPVOID param)
{
    dg_th_body((dg_thread *)param);
    return 0;
}
#else
static void *dg_posix_thread_trampoline(void *param)
{
    dg_th_body((dg_thread *)param);
    return NULL;
}
#endif

void EXPORT dg_thread_config_init(dg_thread_config *cfg)
{
    if (cfg == NULL) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->mode         = DG_THREAD_ONESHOT;
    cfg->create_flags = DG_THREAD_START_IMMEDIATE;
}

dg_thread EXPORT *dg_thread_create(const dg_thread_config *cfg)
{
    dg_thread *th;

    if (cfg == NULL || cfg->work_fn == NULL) {
        return NULL;
    }

    th = (dg_thread *)g_dg_alloc.calloc_fn(1, sizeof(dg_thread));
    if (th == NULL) {
        return NULL;
    }

    th->work_fn     = cfg->work_fn;
    th->notify_fn   = cfg->notify_fn;
    th->user_ctx    = cfg->user_ctx;
    th->mode        = (cfg->mode == DG_THREAD_TIMER) ? DG_THREAD_TIMER : DG_THREAD_ONESHOT;
    th->interval_ms = cfg->interval_ms;
    th->paused      = (cfg->create_flags == DG_THREAD_CREATE_SUSPENDED) ? 1 : 0;
    th->state       = th->paused ? DG_TH_STATE_SUSPENDED : DG_TH_STATE_CREATED;

    th->ctrl_mtx = dg_mutex_create();
    th->data_mtx = dg_mutex_create();
    th->wake_ev  = dg_event_create(0, 0); /* auto-reset */
    th->done_ev  = dg_event_create(1, 0); /* manual-reset */

    if (th->ctrl_mtx == NULL || th->data_mtx == NULL ||
        th->wake_ev == NULL || th->done_ev == NULL) {
        dg_event_destroy(th->done_ev);
        dg_event_destroy(th->wake_ev);
        dg_mutex_destroy(th->data_mtx);
        dg_mutex_destroy(th->ctrl_mtx);
        g_dg_alloc.free_fn(th);
        return NULL;
    }

#if defined(_WIN32) || defined(_WIN64)
    {
        DWORD tid = 0;
        th->os_handle = CreateThread(NULL,
                                     (SIZE_T)cfg->stack_size,
                                     dg_win_thread_trampoline,
                                     (LPVOID)th,
                                     0,
                                     &tid);
        if (th->os_handle == NULL) {
            dg_event_destroy(th->done_ev);
            dg_event_destroy(th->wake_ev);
            dg_mutex_destroy(th->data_mtx);
            dg_mutex_destroy(th->ctrl_mtx);
            g_dg_alloc.free_fn(th);
            return NULL;
        }
        dg_mutex_lock(th->ctrl_mtx);
        th->os_tid = (unsigned long)tid;
        dg_mutex_unlock(th->ctrl_mtx);
    }
#else
    {
        pthread_attr_t attr;
        int rc;

        pthread_attr_init(&attr);
        if (cfg->stack_size > 0) {
            (void)pthread_attr_setstacksize(&attr, cfg->stack_size);
        }
        rc = pthread_create(&th->os_thread, &attr, dg_posix_thread_trampoline, th);
        pthread_attr_destroy(&attr);
        if (rc != 0) {
            dg_event_destroy(th->done_ev);
            dg_event_destroy(th->wake_ev);
            dg_mutex_destroy(th->data_mtx);
            dg_mutex_destroy(th->ctrl_mtx);
            g_dg_alloc.free_fn(th);
            return NULL;
        }
        th->has_os_thread = 1;
    }
#endif

    return th;
}

dg_thread EXPORT *dg_thread_create_oneshot(dg_thread_fn work_fn,
                                           dg_thread_notify_fn notify_fn,
                                           void *user_ctx,
                                           int start_suspended)
{
    dg_thread_config cfg;
    dg_thread_config_init(&cfg);
    cfg.work_fn      = work_fn;
    cfg.notify_fn    = notify_fn;
    cfg.user_ctx     = user_ctx;
    cfg.mode         = DG_THREAD_ONESHOT;
    cfg.create_flags = start_suspended ? DG_THREAD_CREATE_SUSPENDED : DG_THREAD_START_IMMEDIATE;
    return dg_thread_create(&cfg);
}

dg_thread EXPORT *dg_thread_create_timer(dg_thread_fn work_fn,
                                         dg_thread_notify_fn notify_fn,
                                         void *user_ctx,
                                         unsigned long interval_ms,
                                         int start_suspended)
{
    dg_thread_config cfg;
    dg_thread_config_init(&cfg);
    cfg.work_fn      = work_fn;
    cfg.notify_fn    = notify_fn;
    cfg.user_ctx     = user_ctx;
    cfg.mode         = DG_THREAD_TIMER;
    cfg.interval_ms  = interval_ms;
    cfg.create_flags = start_suspended ? DG_THREAD_CREATE_SUSPENDED : DG_THREAD_START_IMMEDIATE;
    return dg_thread_create(&cfg);
}

int EXPORT dg_thread_resume(dg_thread *th)
{
    if (th == NULL) {
        return -1;
    }
    dg_mutex_lock(th->ctrl_mtx);
    if (th->state == DG_TH_STATE_EXITED || th->stop_req) {
        dg_mutex_unlock(th->ctrl_mtx);
        return -1;
    }
    th->paused = 0;
    dg_mutex_unlock(th->ctrl_mtx);
    return dg_event_set(th->wake_ev);
}

int EXPORT dg_thread_start(dg_thread *th)
{
    return dg_thread_resume(th);
}

int EXPORT dg_thread_suspend(dg_thread *th)
{
    if (th == NULL) {
        return -1;
    }
    dg_mutex_lock(th->ctrl_mtx);
    if (th->state == DG_TH_STATE_EXITED || th->stop_req) {
        dg_mutex_unlock(th->ctrl_mtx);
        return -1;
    }
    th->paused = 1;
    dg_mutex_unlock(th->ctrl_mtx);
    return 0;
}

int EXPORT dg_thread_trigger(dg_thread *th)
{
    if (th == NULL) {
        return -1;
    }
    dg_mutex_lock(th->ctrl_mtx);
    th->pending_triggers++;
    dg_mutex_unlock(th->ctrl_mtx);
    return dg_event_set(th->wake_ev);
}

int EXPORT dg_thread_set_interval(dg_thread *th, unsigned long interval_ms)
{
    if (th == NULL) {
        return -1;
    }
    dg_mutex_lock(th->ctrl_mtx);
    th->interval_ms = interval_ms;
    dg_mutex_unlock(th->ctrl_mtx);
    return dg_event_set(th->wake_ev);
}

static void dg_th_reap_os_handle(dg_thread *th)
{
    if (th->joined) {
        return;
    }
#if defined(_WIN32) || defined(_WIN64)
    if (th->os_handle != NULL) {
        (void)WaitForSingleObject(th->os_handle, INFINITE);
        CloseHandle(th->os_handle);
        th->os_handle = NULL;
    }
#else
    if (th->has_os_thread) {
        (void)pthread_join(th->os_thread, NULL);
        th->has_os_thread = 0;
    }
#endif
    th->joined = 1;
}

int EXPORT dg_thread_join(dg_thread *th, unsigned long timeout_ms)
{
    int wr;

    if (th == NULL) {
        return DG_WAIT_ERR;
    }
    wr = dg_event_wait(th->done_ev, timeout_ms);
    if (wr == DG_WAIT_OK) {
        dg_th_reap_os_handle(th);
    }
    return wr;
}

int EXPORT dg_thread_stop(dg_thread *th, unsigned long timeout_ms)
{
    if (th == NULL) {
        return DG_WAIT_ERR;
    }
    dg_mutex_lock(th->ctrl_mtx);
    th->stop_req = 1;
    th->paused   = 0;
    if (th->state != DG_TH_STATE_EXITED) {
        th->state = DG_TH_STATE_STOPPING;
    }
    dg_mutex_unlock(th->ctrl_mtx);

    (void)dg_event_set(th->wake_ev);
    return dg_thread_join(th, timeout_ms);
}

void EXPORT dg_thread_destroy(dg_thread *th)
{
    if (th == NULL) {
        return;
    }
    (void)dg_thread_stop(th, DG_WAIT_INFINITE);
    dg_th_reap_os_handle(th);

    dg_event_destroy(th->done_ev);
    dg_event_destroy(th->wake_ev);
    dg_mutex_destroy(th->data_mtx);
    dg_mutex_destroy(th->ctrl_mtx);
    g_dg_alloc.free_fn(th);
}

int EXPORT dg_thread_should_stop(const dg_thread *th)
{
    int s;
    if (th == NULL) {
        return 1;
    }
    dg_mutex_lock(th->ctrl_mtx);
    s = th->stop_req;
    dg_mutex_unlock(th->ctrl_mtx);
    return s;
}

int EXPORT dg_thread_state(const dg_thread *th)
{
    int st;
    if (th == NULL) {
        return DG_TH_STATE_EXITED;
    }
    dg_mutex_lock(th->ctrl_mtx);
    st = th->state;
    dg_mutex_unlock(th->ctrl_mtx);
    return st;
}

int EXPORT dg_thread_exit_code(const dg_thread *th)
{
    int code;
    if (th == NULL) {
        return 0;
    }
    dg_mutex_lock(th->ctrl_mtx);
    code = th->exit_code;
    dg_mutex_unlock(th->ctrl_mtx);
    return code;
}

unsigned long EXPORT dg_thread_id(const dg_thread *th)
{
    unsigned long id;
    if (th == NULL) {
        return 0UL;
    }
    dg_mutex_lock(th->ctrl_mtx);
    id = th->os_tid;
    dg_mutex_unlock(th->ctrl_mtx);
    return id;
}

void EXPORT dg_thread_lock(dg_thread *th)
{
    if (th != NULL) {
        dg_mutex_lock(th->data_mtx);
    }
}

void EXPORT dg_thread_unlock(dg_thread *th)
{
    if (th != NULL) {
        dg_mutex_unlock(th->data_mtx);
    }
}

void EXPORT dg_thread_set_ctx(dg_thread *th, void *user_ctx)
{
    if (th == NULL) {
        return;
    }
    dg_mutex_lock(th->ctrl_mtx);
    th->user_ctx = user_ctx;
    dg_mutex_unlock(th->ctrl_mtx);
}

void EXPORT *dg_thread_get_ctx(const dg_thread *th)
{
    void *ctx;
    if (th == NULL) {
        return NULL;
    }
    dg_mutex_lock(th->ctrl_mtx);
    ctx = th->user_ctx;
    dg_mutex_unlock(th->ctrl_mtx);
    return ctx;
}

int EXPORT dg_thread_get_perf(const dg_thread *th, dg_thread_perf *out)
{
    if (th == NULL || out == NULL) {
        return -1;
    }
    dg_mutex_lock(th->ctrl_mtx);
    out->iterations    = th->iterations;
    out->total_exec_us = th->total_exec_us;
    out->last_exec_us  = th->last_exec_us;
    out->min_exec_us   = th->min_exec_us;
    out->max_exec_us   = th->max_exec_us;
    out->uptime_us     = (th->start_us > 0) ? (dg_dt_tick_us64() - th->start_us) : 0;
    out->avg_exec_us   = (th->iterations > 0UL)
                         ? ((double)th->total_exec_us / (double)th->iterations)
                         : 0.0;
    dg_mutex_unlock(th->ctrl_mtx);
    return 0;
}

void EXPORT dg_thread_reset_perf(dg_thread *th)
{
    if (th == NULL) {
        return;
    }
    dg_mutex_lock(th->ctrl_mtx);
    th->iterations    = 0;
    th->total_exec_us = 0;
    th->last_exec_us  = 0;
    th->min_exec_us   = 0;
    th->max_exec_us   = 0;
    th->start_us      = dg_dt_tick_us64();
    dg_mutex_unlock(th->ctrl_mtx);
}
