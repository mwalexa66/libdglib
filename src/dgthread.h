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
 * @file dgthread.h
 * @brief Cross-platform (Win32/Win64 & POSIX pthreads) thread engine,
 *        mutex/critical-section, Win32-style events, periodic/event-driven
 *        threaded timer, and integrated microsecond performance counter.
 *
 * Completely hides OS headers (@c <windows.h> / @c <pthread.h>) behind opaque
 * handles while staying strictly ANSI C89/C90 compliant:
 *  - **Windows**: @c CreateThread, @c CRITICAL_SECTION, @c CreateEvent,
 *    @c WaitForSingleObject / @c WaitForMultipleObjects, @c Sleep.
 *  - **POSIX**: @c pthread_create / @c pthread_join, @c pthread_mutex_t,
 *    @c pthread_cond_t event emulation (monotonic timed waits), @c nanosleep.
 *
 * Execution modes:
 *  - ::DG_THREAD_ONESHOT — runs @c work_fn once, invokes optional @c notify_fn,
 *    and exits cleanly.
 *  - ::DG_THREAD_TIMER with @c interval_ms > 0 — drift-free periodic timer
 *    looping @c work_fn + optional @c notify_fn every @c interval_ms ms (also
 *    supports immediate wake via dg_thread_trigger()).
 *  - ::DG_THREAD_TIMER with @c interval_ms == 0 — zero-CPU event-driven worker
 *    loop executing @c work_fn + @c notify_fn only when signaled via
 *    dg_thread_trigger() until dg_thread_stop().
 *
 * Threads can be started immediately (::DG_THREAD_START_IMMEDIATE) or created
 * suspended (::DG_THREAD_CREATE_SUSPENDED), safely paused/resumed, and
 * gracefully shut down at any moment without leaking handles or deadlocking.
 */

#ifndef DGTHREAD_H
#define DGTHREAD_H

#include "libdglib.h"
#include "dgdatetime.h"
#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup dgthread_constants Thread Modes, Flags, States & Wait Codes
 * @{
 */
#define DG_WAIT_INFINITE         0xFFFFFFFFUL /**< Wait indefinitely without timeout. */

#define DG_WAIT_OK               0  /**< Event signaled or thread joined successfully. */
#define DG_WAIT_TIMEOUT          1  /**< Wait elapsed before object became signaled. */
#define DG_WAIT_ERR             -1  /**< Invalid argument or OS wait error. */

#define DG_THREAD_ONESHOT        0  /**< Execute work callback once and exit cleanly. */
#define DG_THREAD_TIMER          1  /**< Loop work callback on interval_ms (or on trigger if 0). */

#define DG_THREAD_START_IMMEDIATE 0 /**< Begin executing immediately upon creation. */
#define DG_THREAD_CREATE_SUSPENDED 1 /**< Start paused until dg_thread_resume() / dg_thread_start(). */

#define DG_TH_STATE_CREATED      0  /**< Thread object constructed, awaiting launch. */
#define DG_TH_STATE_SUSPENDED    1  /**< Thread alive but suspended before/between iterations. */
#define DG_TH_STATE_RUNNING      2  /**< Thread actively running or waiting on timer/event. */
#define DG_TH_STATE_STOPPING     3  /**< Stop requested; awaiting worker exit. */
#define DG_TH_STATE_EXITED       4  /**< Worker routine has finished cleanly. */
/** @} */

/**
 * @struct dg_mutex
 * @brief Opaque cross-platform mutual exclusion lock (CRITICAL_SECTION / pthread_mutex).
 */
typedef struct dg_mutex dg_mutex;

/**
 * @struct dg_event
 * @brief Opaque cross-platform manual- or auto-reset event (CreateEvent / condvar).
 */
typedef struct dg_event dg_event;

/**
 * @struct dg_thread
 * @brief Opaque cross-platform managed worker / timer thread handle.
 */
typedef struct dg_thread dg_thread;

/**
 * @brief Primary worker callback executed inside the managed thread.
 *
 * In ::DG_THREAD_TIMER mode, returning @c 0 continues looping; returning any
 * non-zero value cleanly terminates the thread and stores that value as the
 * thread's exit code.
 *
 * @param th       Handle of the executing ::dg_thread.
 * @param user_ctx Caller context pointer (@c user_ctx).
 * @return @c 0 to continue (in timer mode), or exit code to terminate.
 */
typedef int (*dg_thread_fn)(dg_thread *th, void *user_ctx);

/**
 * @brief Optional secondary notification callback invoked right after @c work_fn
 *        returns on each iteration (e.g. for @c SendMessage, @c PostMessage,
 *        or async queue dispatch).
 *
 * @param th       Handle of the executing ::dg_thread.
 * @param work_rc  Return code produced by @c work_fn on this iteration.
 * @param user_ctx Caller context pointer (@c user_ctx).
 */
typedef void (*dg_thread_notify_fn)(dg_thread *th, int work_rc, void *user_ctx);

/**
 * @struct dg_thread_perf
 * @brief Thread-safe snapshot of integrated microsecond performance counters.
 */
typedef struct dg_thread_perf {
    unsigned long iterations;    /**< Total completed work callback executions. */
    dg_dt_u64     total_exec_us; /**< Cumulative work+notify execution time in microseconds. */
    dg_dt_u64     last_exec_us;  /**< Most recent execution duration in microseconds. */
    dg_dt_u64     min_exec_us;   /**< Shortest observed execution duration in microseconds. */
    dg_dt_u64     max_exec_us;   /**< Longest observed execution duration in microseconds. */
    dg_dt_u64     uptime_us;     /**< Elapsed microseconds since thread began running. */
    double        avg_exec_us;   /**< Average execution duration per iteration in microseconds. */
} dg_thread_perf;

/**
 * @struct dg_thread_config
 * @brief Configuration descriptor passed to dg_thread_create().
 */
typedef struct dg_thread_config {
    dg_thread_fn        work_fn;      /**< Required primary worker callback. */
    dg_thread_notify_fn notify_fn;    /**< Optional secondary post-work callback (may be NULL). */
    void               *user_ctx;     /**< Opaque caller context pointer forwarded to callbacks. */
    int                 mode;         /**< ::DG_THREAD_ONESHOT or ::DG_THREAD_TIMER. */
    unsigned long       interval_ms;  /**< Timer period in ms (0 = event-driven trigger-only loop). */
    int                 create_flags; /**< ::DG_THREAD_START_IMMEDIATE or ::DG_THREAD_CREATE_SUSPENDED. */
    size_t              stack_size;   /**< Optional stack size in bytes (0 = OS default). */
} dg_thread_config;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Mutual Exclusion Lock (Win32 CRITICAL_SECTION / POSIX pthread_mutex)
 * ========================================================================= */

/** @brief Allocate and initialize a cross-platform mutex. Returns @c NULL on failure. */
dg_mutex EXPORT *dg_mutex_create(void);

/** @brief Destroy a mutex and free its descriptor (NULL-safe). */
void EXPORT dg_mutex_destroy(dg_mutex *mtx);

/** @brief Acquire the mutex, blocking until available (no-op if NULL). */
void EXPORT dg_mutex_lock(dg_mutex *mtx);

/** @brief Try to acquire the mutex without blocking. Returns @c 1 if acquired, @c 0 otherwise. */
int EXPORT dg_mutex_trylock(dg_mutex *mtx);

/** @brief Release the mutex (no-op if NULL). */
void EXPORT dg_mutex_unlock(dg_mutex *mtx);

/* =========================================================================
 * Synchronization Event (Win32 CreateEvent / POSIX condvar+mutex)
 * ========================================================================= */

/**
 * @brief Create a manual-reset or auto-reset synchronization event.
 *
 * @param manual_reset  Non-zero for manual-reset (stays signaled until dg_event_reset(),
 *                      waking all waiters); @c 0 for auto-reset (resets automatically
 *                      after waking a single waiter).
 * @param initial_state Non-zero to create in the signaled state, @c 0 nonsignaled.
 * @return Newly allocated ::dg_event, or @c NULL on error/OOM.
 */
dg_event EXPORT *dg_event_create(int manual_reset, int initial_state);

/** @brief Destroy an event and release OS resources (NULL-safe). */
void EXPORT dg_event_destroy(dg_event *ev);

/** @brief Transition @p ev to the signaled state. Returns @c 0 on success, @c -1 on error. */
int EXPORT dg_event_set(dg_event *ev);

/** @brief Transition @p ev to the nonsignaled state. Returns @c 0 on success, @c -1 on error. */
int EXPORT dg_event_reset(dg_event *ev);

/**
 * @brief Wait until @p ev becomes signaled or @p timeout_ms elapses.
 *
 * @param ev         Target event.
 * @param timeout_ms Timeout in milliseconds, @c 0 to poll, or ::DG_WAIT_INFINITE.
 * @return ::DG_WAIT_OK, ::DG_WAIT_TIMEOUT, or ::DG_WAIT_ERR.
 */
int EXPORT dg_event_wait(dg_event *ev, unsigned long timeout_ms);

/* =========================================================================
 * Managed Thread & Precision Threaded Timer Engine
 * ========================================================================= */

/** @brief Fill @p cfg with safe defaults (one-shot, immediate start, default stack). */
void EXPORT dg_thread_config_init(dg_thread_config *cfg);

/**
 * @brief Create a managed OS thread configured by @p cfg.
 *
 * @param cfg Thread configuration (must be non-NULL with non-NULL @c work_fn).
 * @return Newly created ::dg_thread handle, or @c NULL on error/OOM.
 */
dg_thread EXPORT *dg_thread_create(const dg_thread_config *cfg);

/**
 * @brief Convenience constructor for a one-shot worker thread.
 */
dg_thread EXPORT *dg_thread_create_oneshot(dg_thread_fn work_fn,
                                           dg_thread_notify_fn notify_fn,
                                           void *user_ctx,
                                           int start_suspended);

/**
 * @brief Convenience constructor for a periodic or event-driven timer thread.
 *
 * Pass @p interval_ms > 0 for a precise periodic timer, or @p interval_ms == 0
 * for a zero-CPU event-driven loop woken only by dg_thread_trigger().
 */
dg_thread EXPORT *dg_thread_create_timer(dg_thread_fn work_fn,
                                         dg_thread_notify_fn notify_fn,
                                         void *user_ctx,
                                         unsigned long interval_ms,
                                         int start_suspended);

/** @brief Start a suspended thread or resume a paused thread. Returns @c 0 on success. */
int EXPORT dg_thread_resume(dg_thread *th);

/** @brief Alias for dg_thread_resume() for starting a @c DG_THREAD_CREATE_SUSPENDED thread. */
int EXPORT dg_thread_start(dg_thread *th);

/**
 * @brief Cooperatively pause a timer/event thread between iterations (deadlock-safe).
 * @return @c 0 on success, or @c -1 on error.
 */
int EXPORT dg_thread_suspend(dg_thread *th);

/**
 * @brief Signal a thread's wake event (runs one iteration on an @c interval_ms==0
 *        event loop, or triggers an immediate tick on a periodic timer).
 * @return @c 0 on success, or @c -1 on error.
 */
int EXPORT dg_thread_trigger(dg_thread *th);

/**
 * @brief Dynamically update a timer thread's period in milliseconds.
 * @return @c 0 on success, or @c -1 on error.
 */
int EXPORT dg_thread_set_interval(dg_thread *th, unsigned long interval_ms);

/**
 * @brief Request safe graceful shutdown and wait up to @p timeout_ms for exit.
 *
 * Wakes suspended, paused, sleeping-timer, or event-waiting threads immediately.
 *
 * @param th         Target thread handle.
 * @param timeout_ms Wait limit in ms (recommend ::DG_WAIT_INFINITE).
 * @return ::DG_WAIT_OK on clean exit, ::DG_WAIT_TIMEOUT if still winding down, or ::DG_WAIT_ERR.
 */
int EXPORT dg_thread_stop(dg_thread *th, unsigned long timeout_ms);

/**
 * @brief Wait for @p th to exit naturally without signaling stop (useful for one-shot threads).
 * @return ::DG_WAIT_OK, ::DG_WAIT_TIMEOUT, or ::DG_WAIT_ERR.
 */
int EXPORT dg_thread_join(dg_thread *th, unsigned long timeout_ms);

/**
 * @brief Safely stop (if still running), join, and free all resources owned by @p th.
 * @param th Target thread handle (NULL-safe).
 */
void EXPORT dg_thread_destroy(dg_thread *th);

/** @brief Return @c 1 if stop has been requested on @p th, @c 0 otherwise (thread-safe). */
int EXPORT dg_thread_should_stop(const dg_thread *th);

/** @brief Return the current @c DG_TH_STATE_* state of @p th (thread-safe). */
int EXPORT dg_thread_state(const dg_thread *th);

/** @brief Return the last exit code returned by @c work_fn (thread-safe). */
int EXPORT dg_thread_exit_code(const dg_thread *th);

/** @brief Return the OS thread identifier of @p th (0 if NULL). */
unsigned long EXPORT dg_thread_id(const dg_thread *th);

/** @brief Acquire the thread's built-in shared-data mutex. */
void EXPORT dg_thread_lock(dg_thread *th);

/** @brief Release the thread's built-in shared-data mutex. */
void EXPORT dg_thread_unlock(dg_thread *th);

/** @brief Update @p th's mutable @c user_ctx pointer (synchronized under internal lock). */
void EXPORT dg_thread_set_ctx(dg_thread *th, void *user_ctx);

/** @brief Read @p th's current @c user_ctx pointer (synchronized under internal lock). */
void EXPORT *dg_thread_get_ctx(const dg_thread *th);

/**
 * @brief Capture a consistent thread-safe snapshot of @p th's performance counters.
 * @return @c 0 on success, or @c -1 on invalid arguments.
 */
int EXPORT dg_thread_get_perf(const dg_thread *th, dg_thread_perf *out);

/** @brief Reset @p th's performance counters back to zero (thread-safe). */
void EXPORT dg_thread_reset_perf(dg_thread *th);

/* =========================================================================
 * Thread Utilities
 * ========================================================================= */

/** @brief Sleep the calling thread for @p ms milliseconds. */
void EXPORT dg_thread_sleep_ms(unsigned long ms);

/** @brief Return the OS thread identifier of the calling thread. */
unsigned long EXPORT dg_thread_current_id(void);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dgthread.c
 * Beginner walkthrough and stress benchmark for @c dgthread
 */
#endif /* DGTHREAD_H */
