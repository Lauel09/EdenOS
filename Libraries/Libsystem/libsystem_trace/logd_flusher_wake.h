/* SPDX-License-Identifier: MPL-2.0 */
/*
 * logd_flusher_wake.h -- Lock-free-producer wake/park helper for
 * libsystem_trace's background ELOG flusher thread (P2-LIVE-63).
 *
 * Replaces the unconditional 100 Hz (10 ms nanosleep) idle polling loop with
 * an indefinite Mach semaphore park when the MPSC ring is empty:
 *   - Consumer publishes `parked = 1` with seq_cst ordering, re-checks
 *     `has_work(ctx)`, and blocks in `semaphore_wait()` (0 idle wakeups/sec).
 *   - Producer stays strictly lock-free and non-blocking: after publishing
 *     its ring frame header, it issues a seq_cst fence, checks `parked`, and
 *     signals the semaphore only on the `1 -> 0` transition.
 *   - Gracefully falls back to a 10 ms nanosleep if `semaphore_create()` fails.
 *   - Provides `logd_flusher_wake_reset_after_fork()` to clear child state
 *     without destroying parent Mach port names.
 */

#ifndef EDEN_LOGD_FLUSHER_WAKE_H
#define EDEN_LOGD_FLUSHER_WAKE_H

#include <mach/kern_return.h>
#include <mach/mach_init.h>
#include <mach/semaphore.h>
#include <mach/task.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#define LOGD_FLUSHER_FALLBACK_NS 10000000L /* 10 ms fallback if semaphore_create fails */

typedef struct {
    semaphore_t sem;
    _Atomic int sem_ready; /* 1 when `sem` is a valid Mach semaphore */
    _Atomic int parked;    /* 1 when consumer is parked or committing to park */
    _Atomic uint64_t wake_signals;
    _Atomic uint64_t park_entries;
    _Atomic uint64_t fallback_sleeps;
} logd_flusher_wake_t;

typedef bool (*logd_flusher_has_work_fn)(void *ctx);

#define LOGD_FLUSHER_WAKE_INIT \
    { MACH_PORT_NULL, 0, 0, 0, 0, 0 }

static inline bool
logd_flusher_wake_init(logd_flusher_wake_t *w)
{
    if (!w)
        return false;
    atomic_store_explicit(&w->parked, 0, memory_order_relaxed);
    atomic_store_explicit(&w->wake_signals, 0, memory_order_relaxed);
    atomic_store_explicit(&w->park_entries, 0, memory_order_relaxed);
    atomic_store_explicit(&w->fallback_sleeps, 0, memory_order_relaxed);

    semaphore_t s = MACH_PORT_NULL;
    kern_return_t kr = semaphore_create(mach_task_self(), &s, SYNC_POLICY_FIFO, 0);
    if (kr == KERN_SUCCESS && s != MACH_PORT_NULL) {
        w->sem = s;
        atomic_store_explicit(&w->sem_ready, 1, memory_order_release);
        return true;
    }
    w->sem = MACH_PORT_NULL;
    atomic_store_explicit(&w->sem_ready, 0, memory_order_release);
    return false;
}

static inline void
logd_flusher_wake_destroy(logd_flusher_wake_t *w)
{
    if (!w)
        return;
    if (atomic_exchange_explicit(&w->sem_ready, 0, memory_order_acq_rel) == 1) {
        semaphore_t s = w->sem;
        w->sem = MACH_PORT_NULL;
        if (s != MACH_PORT_NULL)
            (void)semaphore_destroy(mach_task_self(), s);
    }
    atomic_store_explicit(&w->parked, 0, memory_order_relaxed);
}

/* Reset state in a forked child without calling semaphore_destroy(), because
 * parent Mach port names are not inherited across fork(). */
static inline void
logd_flusher_wake_reset_after_fork(logd_flusher_wake_t *w)
{
    if (!w)
        return;
    atomic_store_explicit(&w->sem_ready, 0, memory_order_relaxed);
    w->sem = MACH_PORT_NULL;
    atomic_store_explicit(&w->parked, 0, memory_order_relaxed);
    atomic_store_explicit(&w->wake_signals, 0, memory_order_relaxed);
    atomic_store_explicit(&w->park_entries, 0, memory_order_relaxed);
    atomic_store_explicit(&w->fallback_sleeps, 0, memory_order_relaxed);
}

/* Lock-free, non-blocking wake for producers and shutdown.
 * Call AFTER publishing work (or stop flag) with release semantics.
 * Returns true if semaphore_signal() was issued. */
static inline bool
logd_flusher_wake_notify(logd_flusher_wake_t *w)
{
    if (!w)
        return false;
    if (atomic_load_explicit(&w->sem_ready, memory_order_acquire) == 0)
        return false;
    /* Pairs with consumer's seq_cst store of parked=1 + fence before re-check. */
    atomic_thread_fence(memory_order_seq_cst);
    if (atomic_load_explicit(&w->parked, memory_order_relaxed) == 0)
        return false;
    if (atomic_exchange_explicit(&w->parked, 0, memory_order_acq_rel) == 1) {
        semaphore_t s = w->sem;
        if (s != MACH_PORT_NULL) {
            (void)semaphore_signal(s);
            atomic_fetch_add_explicit(&w->wake_signals, 1, memory_order_relaxed);
            return true;
        }
    }
    return false;
}

/* Park the flusher thread when idle.
 * Returns true if the thread parked (or slept in fallback mode), false if
 * work/stop became visible during the pre-park re-check. */
static inline bool
logd_flusher_wake_park_if_idle(logd_flusher_wake_t *w,
                               logd_flusher_has_work_fn has_work,
                               void *ctx)
{
    if (!w)
        return false;
    if (atomic_load_explicit(&w->sem_ready, memory_order_acquire) == 0) {
        if (has_work && has_work(ctx))
            return false;
        struct timespec ts = { .tv_sec = 0, .tv_nsec = LOGD_FLUSHER_FALLBACK_NS };
        nanosleep(&ts, NULL);
        atomic_fetch_add_explicit(&w->fallback_sleeps, 1, memory_order_relaxed);
        return true;
    }

    atomic_store_explicit(&w->parked, 1, memory_order_seq_cst);
    atomic_thread_fence(memory_order_seq_cst);

    if (has_work && has_work(ctx)) {
        atomic_store_explicit(&w->parked, 0, memory_order_seq_cst);
        return false;
    }

    semaphore_t s = w->sem;
    if (s == MACH_PORT_NULL) {
        atomic_store_explicit(&w->parked, 0, memory_order_relaxed);
        return false;
    }

    atomic_fetch_add_explicit(&w->park_entries, 1, memory_order_relaxed);
    (void)semaphore_wait(s);
    atomic_store_explicit(&w->parked, 0, memory_order_seq_cst);
    return true;
}

/* Bounded exponential backoff for drain/socket failure retries (e.g., EMFILE/ENFILE)
 * so the flusher thread never spins at 10 kHz when head cannot advance. */
#define LOGD_FLUSHER_BACKOFF_MIN_NS 1000000L   /* 1 ms initial retry backoff */
#define LOGD_FLUSHER_BACKOFF_MAX_NS 250000000L /* 250 ms retry backoff cap */

typedef struct {
    long next_ns;
    uint64_t stalls;
} logd_flusher_backoff_t;

#define LOGD_FLUSHER_BACKOFF_INIT \
    { LOGD_FLUSHER_BACKOFF_MIN_NS, 0 }

static inline void
logd_flusher_backoff_reset(logd_flusher_backoff_t *b)
{
    if (!b)
        return;
    b->next_ns = LOGD_FLUSHER_BACKOFF_MIN_NS;
    b->stalls = 0;
}

static inline long
logd_flusher_backoff_next_ns(logd_flusher_backoff_t *b)
{
    if (!b)
        return LOGD_FLUSHER_BACKOFF_MIN_NS;
    long cur = b->next_ns;
    if (cur < LOGD_FLUSHER_BACKOFF_MIN_NS)
        cur = LOGD_FLUSHER_BACKOFF_MIN_NS;
    if (cur > LOGD_FLUSHER_BACKOFF_MAX_NS)
        cur = LOGD_FLUSHER_BACKOFF_MAX_NS;
    b->stalls++;
    b->next_ns = (cur >= LOGD_FLUSHER_BACKOFF_MAX_NS / 2)
                     ? LOGD_FLUSHER_BACKOFF_MAX_NS
                     : (cur * 2);
    return cur;
}

static inline void
logd_flusher_backoff_sleep(logd_flusher_backoff_t *b)
{
    long ns = logd_flusher_backoff_next_ns(b);
    struct timespec ts;
    ts.tv_sec = ns / 1000000000L;
    ts.tv_nsec = ns % 1000000000L;
    nanosleep(&ts, NULL);
}

#endif /* EDEN_LOGD_FLUSHER_WAKE_H */
