/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live63_logd_flusher_idle_test.c -- Host ASan/UBSan unit test for
 * P2-LIVE-63(i): libsystem_trace lock-free Mach semaphore wake/park helper
 * (Libraries/Libsystem/libsystem_trace/logd_flusher_wake.h).
 *
 * Uses the real production header directly (zero shadow mocks).
 */

#include "../../../../Libraries/Libsystem/libsystem_trace/logd_flusher_wake.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(const char *name, bool ok, const char *detail) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS (%s)\n", name, detail ? detail : "ok");
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
    }
}

static uint64_t mono_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void sleep_ms(long ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000L;
    ts.tv_nsec = (ms % 1000L) * 1000000L;
    nanosleep(&ts, NULL);
}

typedef struct {
    logd_flusher_wake_t wake;
    _Atomic uint64_t produced;
    _Atomic uint64_t consumed;
    _Atomic uint64_t loop_wakes;
    _Atomic uint64_t last_drain_ns;
    _Atomic int stop;
} flusher_harness_t;

static bool harness_has_work_or_stop(void *ctx) {
    flusher_harness_t *h = (flusher_harness_t *)ctx;
    if (atomic_load_explicit(&h->stop, memory_order_acquire) != 0)
        return true;
    uint64_t c = atomic_load_explicit(&h->consumed, memory_order_acquire);
    uint64_t p = atomic_load_explicit(&h->produced, memory_order_acquire);
    return c != p;
}

static void *harness_flusher_main(void *arg) {
    flusher_harness_t *h = (flusher_harness_t *)arg;
    while (!atomic_load_explicit(&h->stop, memory_order_acquire)) {
        uint64_t c = atomic_load_explicit(&h->consumed, memory_order_acquire);
        uint64_t p = atomic_load_explicit(&h->produced, memory_order_acquire);
        if (c != p) {
            atomic_store_explicit(&h->consumed, p, memory_order_release);
            atomic_store_explicit(&h->last_drain_ns, mono_ns(), memory_order_release);
            continue;
        }
        if (logd_flusher_wake_park_if_idle(&h->wake, harness_has_work_or_stop, h)) {
            atomic_fetch_add_explicit(&h->loop_wakes, 1, memory_order_relaxed);
        }
    }
    uint64_t p = atomic_load_explicit(&h->produced, memory_order_acquire);
    atomic_store_explicit(&h->consumed, p, memory_order_release);
    return NULL;
}

static void harness_init(flusher_harness_t *h, bool enable_sem) {
    logd_flusher_wake_t z = LOGD_FLUSHER_WAKE_INIT;
    h->wake = z;
    atomic_store_explicit(&h->produced, 0, memory_order_relaxed);
    atomic_store_explicit(&h->consumed, 0, memory_order_relaxed);
    atomic_store_explicit(&h->loop_wakes, 0, memory_order_relaxed);
    atomic_store_explicit(&h->last_drain_ns, 0, memory_order_relaxed);
    atomic_store_explicit(&h->stop, 0, memory_order_relaxed);
    if (enable_sem) {
        (void)logd_flusher_wake_init(&h->wake);
    }
}

static void harness_enqueue_one(flusher_harness_t *h) {
    atomic_fetch_add_explicit(&h->produced, 1, memory_order_release);
    (void)logd_flusher_wake_notify(&h->wake);
}

static bool wait_until_parked(flusher_harness_t *h, long timeout_ms) {
    uint64_t deadline = mono_ns() + (uint64_t)timeout_ms * 1000000ULL;
    while (mono_ns() < deadline) {
        if (atomic_load_explicit(&h->wake.parked, memory_order_acquire) == 1 &&
            atomic_load_explicit(&h->wake.park_entries, memory_order_acquire) >= 1) {
            return true;
        }
        sleep_ms(1);
    }
    return false;
}

static bool wait_until_consumed(flusher_harness_t *h, uint64_t target, long timeout_ms) {
    uint64_t deadline = mono_ns() + (uint64_t)timeout_ms * 1000000ULL;
    while (mono_ns() < deadline) {
        if (atomic_load_explicit(&h->consumed, memory_order_acquire) >= target)
            return true;
        sleep_ms(1);
    }
    return false;
}

/* Test 1: Pre-fix 10 ms polling contrast (~100 Hz) & graceful fallback when sem_ready == 0 */
static void test_prefix_poll_and_fallback(void) {
    flusher_harness_t h;
    harness_init(&h, false /* fallback 10 ms nanosleep mode */);

    pthread_t thr;
    int rc = pthread_create(&thr, NULL, harness_flusher_main, &h);
    check_cond("fallback-thread-create", rc == 0, "pthread_create");
    if (rc != 0)
        return;

    sleep_ms(250);
    uint64_t fallback_wakes = atomic_load_explicit(&h.wake.fallback_sleeps, memory_order_relaxed);
    char buf[128];
    snprintf(buf, sizeof(buf), "250ms_idle_poll_wakes=%llu (~%.0f Hz)",
             (unsigned long long)fallback_wakes, (double)fallback_wakes * 4.0);
    /* Pre-fix 10 ms poll fires ~20-25 times in 250 ms (~80-100 Hz) */
    check_cond("prefix-10ms-poll-contrast", fallback_wakes >= 12, buf);

    /* Ensure fallback still drains enqueued work cleanly */
    harness_enqueue_one(&h);
    bool drained = wait_until_consumed(&h, 1, 200);
    check_cond("fallback-drains-work", drained, "frame drained in fallback mode");

    atomic_store_explicit(&h.stop, 1, memory_order_release);
    (void)logd_flusher_wake_notify(&h.wake);
    pthread_join(thr, NULL);
    logd_flusher_wake_destroy(&h.wake);
}

/* Test 2: Post-fix indefinite park (0 wakeups over 1.0 s idle) + <10 ms single-enqueue wake */
static void test_idle_zero_wakeups_and_immediate_wake(void) {
    flusher_harness_t h;
    harness_init(&h, true);
    check_cond("sem-init-ready", atomic_load_explicit(&h.wake.sem_ready, memory_order_acquire) == 1,
               "Mach semaphore created");

    pthread_t thr;
    int rc = pthread_create(&thr, NULL, harness_flusher_main, &h);
    check_cond("flusher-thread-create", rc == 0, "pthread_create");
    if (rc != 0) {
        logd_flusher_wake_destroy(&h.wake);
        return;
    }

    bool parked = wait_until_parked(&h, 200);
    check_cond("flusher-initial-park", parked, "parked=1");

    uint64_t w0 = atomic_load_explicit(&h.loop_wakes, memory_order_acquire);
    uint64_t p0 = atomic_load_explicit(&h.wake.park_entries, memory_order_acquire);
    sleep_ms(1000);
    uint64_t w1 = atomic_load_explicit(&h.loop_wakes, memory_order_acquire);
    uint64_t p1 = atomic_load_explicit(&h.wake.park_entries, memory_order_acquire);

    char buf[128];
    snprintf(buf, sizeof(buf), "idle_1s_wakes=%llu park_entries_delta=%llu",
             (unsigned long long)(w1 - w0), (unsigned long long)(p1 - p0));
    check_cond("postfix-1s-idle-zero-wakeups", (w1 - w0) == 0 && (p1 - p0) == 0, buf);

    /* Single enqueue immediate wake (< 10 ms) */
    uint64_t t_enq = mono_ns();
    harness_enqueue_one(&h);
    bool drained = wait_until_consumed(&h, 1, 200);
    uint64_t t_drain = atomic_load_explicit(&h.last_drain_ns, memory_order_acquire);
    double lat_ms = (t_drain >= t_enq) ? (double)(t_drain - t_enq) / 1e6 : 999.0;
    snprintf(buf, sizeof(buf), "latency_ms=%.3f signals=%llu", lat_ms,
             (unsigned long long)atomic_load_explicit(&h.wake.wake_signals, memory_order_relaxed));
    check_cond("single-enqueue-immediate-wake", drained && lat_ms < 10.0, buf);

    /* Clean stop while parked */
    sleep_ms(20);
    uint64_t t_stop = mono_ns();
    atomic_store_explicit(&h.stop, 1, memory_order_release);
    (void)logd_flusher_wake_notify(&h.wake);
    pthread_join(thr, NULL);
    double stop_ms = (double)(mono_ns() - t_stop) / 1e6;
    snprintf(buf, sizeof(buf), "stop_join_ms=%.3f", stop_ms);
    check_cond("clean-stop-while-parked", stop_ms < 100.0, buf);

    logd_flusher_wake_destroy(&h.wake);
}

typedef struct {
    flusher_harness_t *h;
    int count;
    int tid;
} burst_producer_arg_t;

static void *burst_producer_main(void *arg) {
    burst_producer_arg_t *a = (burst_producer_arg_t *)arg;
    for (int i = 0; i < a->count; i++) {
        harness_enqueue_one(a->h);
        if ((i & 31) == 0) {
            /* Brief micro-gap so consumer repeatedly drains and races to re-park */
            struct timespec ts = {.tv_sec = 0, .tv_nsec = 200000L}; /* 200 us */
            nanosleep(&ts, NULL);
        }
    }
    return NULL;
}

/* Test 3: Multi-producer concurrent burst (4 threads x 500 frames) with 0 lost wakeups + clean re-park */
static void test_multiproducer_burst_and_repark(void) {
    enum { NTHREADS = 4, PER_THREAD = 500 };
    const uint64_t total = (uint64_t)NTHREADS * (uint64_t)PER_THREAD;

    flusher_harness_t h;
    harness_init(&h, true);

    pthread_t flusher;
    int rc = pthread_create(&flusher, NULL, harness_flusher_main, &h);
    check_cond("burst-flusher-create", rc == 0, "pthread_create");
    if (rc != 0) {
        logd_flusher_wake_destroy(&h.wake);
        return;
    }

    (void)wait_until_parked(&h, 200);

    pthread_t prods[NTHREADS];
    burst_producer_arg_t args[NTHREADS];
    for (int i = 0; i < NTHREADS; i++) {
        args[i].h = &h;
        args[i].count = PER_THREAD;
        args[i].tid = i;
        rc = pthread_create(&prods[i], NULL, burst_producer_main, &args[i]);
        if (rc != 0) {
            check_cond("burst-producer-create", false, "pthread_create failed");
        }
    }
    for (int i = 0; i < NTHREADS; i++) {
        pthread_join(prods[i], NULL);
    }

    bool all_drained = wait_until_consumed(&h, total, 500);
    uint64_t got = atomic_load_explicit(&h.consumed, memory_order_acquire);
    char buf[128];
    snprintf(buf, sizeof(buf), "drained=%llu/%llu wake_signals=%llu", (unsigned long long)got,
             (unsigned long long)total,
             (unsigned long long)atomic_load_explicit(&h.wake.wake_signals, memory_order_relaxed));
    check_cond("multiproducer-zero-lost-wakeups", all_drained && got == total, buf);

    /* Wait for re-park, then assert 0 wakeups over 300 ms idle */
    sleep_ms(30);
    uint64_t w0 = atomic_load_explicit(&h.loop_wakes, memory_order_acquire);
    sleep_ms(300);
    uint64_t w1 = atomic_load_explicit(&h.loop_wakes, memory_order_acquire);
    int is_parked = atomic_load_explicit(&h.wake.parked, memory_order_acquire);
    snprintf(buf, sizeof(buf), "post_burst_300ms_wakes=%llu parked=%d",
             (unsigned long long)(w1 - w0), is_parked);
    check_cond("multiproducer-clean-repark", (w1 - w0) == 0 && is_parked == 1, buf);

    atomic_store_explicit(&h.stop, 1, memory_order_release);
    (void)logd_flusher_wake_notify(&h.wake);
    pthread_join(flusher, NULL);
    logd_flusher_wake_destroy(&h.wake);
}

/* Test 4: Post-fork reset safety (child resets state without destroying parent sem and re-inits) */
static void test_post_fork_reset_safety(void) {
    logd_flusher_wake_t parent_wake = LOGD_FLUSHER_WAKE_INIT;
    bool parent_ok = logd_flusher_wake_init(&parent_wake);
    check_cond("fork-parent-init", parent_ok && parent_wake.sem != MACH_PORT_NULL,
               "parent sem ready");
    if (!parent_ok)
        return;

    /* Simulate parent parked state before fork */
    atomic_store_explicit(&parent_wake.parked, 1, memory_order_relaxed);

    pid_t pid = fork();
    if (pid < 0) {
        check_cond("fork-syscall", false, "fork failed");
        logd_flusher_wake_destroy(&parent_wake);
        return;
    }

    if (pid == 0) {
        /* Child process: reset without semaphore_destroy(), then re-init and exercise full cycle */
        logd_flusher_wake_reset_after_fork(&parent_wake);
        if (parent_wake.sem != MACH_PORT_NULL ||
            atomic_load_explicit(&parent_wake.sem_ready, memory_order_acquire) != 0 ||
            atomic_load_explicit(&parent_wake.parked, memory_order_acquire) != 0) {
            _exit(2);
        }

        flusher_harness_t ch;
        harness_init(&ch, true);
        if (atomic_load_explicit(&ch.wake.sem_ready, memory_order_acquire) != 1)
            _exit(3);

        pthread_t cthr;
        if (pthread_create(&cthr, NULL, harness_flusher_main, &ch) != 0)
            _exit(4);
        if (!wait_until_parked(&ch, 200))
            _exit(5);

        uint64_t cw0 = atomic_load_explicit(&ch.loop_wakes, memory_order_acquire);
        sleep_ms(150);
        uint64_t cw1 = atomic_load_explicit(&ch.loop_wakes, memory_order_acquire);
        if ((cw1 - cw0) != 0)
            _exit(6);

        harness_enqueue_one(&ch);
        if (!wait_until_consumed(&ch, 1, 200))
            _exit(7);

        atomic_store_explicit(&ch.stop, 1, memory_order_release);
        (void)logd_flusher_wake_notify(&ch.wake);
        pthread_join(cthr, NULL);
        logd_flusher_wake_destroy(&ch.wake);
        _exit(0);
    }

    int status = 0;
    pid_t wr = waitpid(pid, &status, 0);
    bool child_ok = (wr == pid) && WIFEXITED(status) && (WEXITSTATUS(status) == 0);
    char buf[96];
    snprintf(buf, sizeof(buf), "child_pid=%d exited=%d code=%d", (int)pid,
             WIFEXITED(status) ? 1 : 0, WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    check_cond("post-fork-reset-and-reinit", child_ok, buf);

    /* Parent semaphore remains intact and destroyable after child exits */
    logd_flusher_wake_destroy(&parent_wake);
    check_cond("fork-parent-sem-clean-destroy",
               atomic_load_explicit(&parent_wake.sem_ready, memory_order_acquire) == 0 &&
                   parent_wake.sem == MACH_PORT_NULL,
               "parent sem destroyed cleanly");
}

typedef struct {
    logd_flusher_wake_t wake;
    logd_flusher_backoff_t backoff;
    _Atomic uint64_t produced;
    _Atomic uint64_t consumed;
    _Atomic uint64_t stall_iters;
    _Atomic int fail_drain;
    _Atomic int use_backoff;
    _Atomic int stop;
} backoff_harness_t;

static bool backoff_has_work_or_stop(void *ctx) {
    backoff_harness_t *h = (backoff_harness_t *)ctx;
    if (atomic_load_explicit(&h->stop, memory_order_acquire) != 0)
        return true;
    return atomic_load_explicit(&h->consumed, memory_order_acquire) !=
           atomic_load_explicit(&h->produced, memory_order_acquire);
}

static void *backoff_flusher_main(void *arg) {
    backoff_harness_t *h = (backoff_harness_t *)arg;
    while (!atomic_load_explicit(&h->stop, memory_order_acquire)) {
        uint64_t head = atomic_load_explicit(&h->consumed, memory_order_acquire);
        uint64_t tail = atomic_load_explicit(&h->produced, memory_order_acquire);
        if (head != tail) {
            if (atomic_load_explicit(&h->fail_drain, memory_order_acquire) == 0) {
                atomic_store_explicit(&h->consumed, tail, memory_order_release);
                logd_flusher_backoff_reset(&h->backoff);
            } else {
                atomic_fetch_add_explicit(&h->stall_iters, 1, memory_order_relaxed);
                if (atomic_load_explicit(&h->use_backoff, memory_order_acquire) != 0) {
                    logd_flusher_backoff_sleep(&h->backoff);
                } else {
                    /* Pre-fix 100 us fixed spin */
                    struct timespec ts = {.tv_sec = 0, .tv_nsec = 100000L};
                    nanosleep(&ts, NULL);
                }
            }
            continue;
        }
        logd_flusher_backoff_reset(&h->backoff);
        (void)logd_flusher_wake_park_if_idle(&h->wake, backoff_has_work_or_stop, h);
    }
    return NULL;
}

/* Test 5: Bounded exponential backoff on drain/socket failure (vs pre-fix 10 kHz spin) */
static void test_drain_failure_bounded_backoff(void) {
    logd_flusher_backoff_t b = LOGD_FLUSHER_BACKOFF_INIT;
    const long expected[] = {
        1000000L,  2000000L,  4000000L,   8000000L,   16000000L,
        32000000L, 64000000L, 128000000L, 250000000L, 250000000L,
    };
    bool seq_ok = true;
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++) {
        long got = logd_flusher_backoff_next_ns(&b);
        if (got != expected[i]) {
            seq_ok = false;
            break;
        }
    }
    check_cond("backoff-sequence-1ms-to-250ms-cap", seq_ok && b.stalls == 10,
               "1ms->2ms->...->250ms capped");

    logd_flusher_backoff_reset(&b);
    long after_reset = logd_flusher_backoff_next_ns(&b);
    check_cond("backoff-reset-on-progress",
               after_reset == LOGD_FLUSHER_BACKOFF_MIN_NS && b.stalls == 1,
               "reset restores 1ms initial delay");

    /* Contrast pre-fix 100 us spin vs post-fix bounded backoff under sustained drain failure */
    backoff_harness_t pre;
    logd_flusher_wake_t z = LOGD_FLUSHER_WAKE_INIT;
    pre.wake = z;
    pre.backoff = (logd_flusher_backoff_t)LOGD_FLUSHER_BACKOFF_INIT;
    atomic_store_explicit(&pre.produced, 1, memory_order_relaxed);
    atomic_store_explicit(&pre.consumed, 0, memory_order_relaxed);
    atomic_store_explicit(&pre.stall_iters, 0, memory_order_relaxed);
    atomic_store_explicit(&pre.fail_drain, 1, memory_order_relaxed);
    atomic_store_explicit(&pre.use_backoff, 0, memory_order_relaxed);
    atomic_store_explicit(&pre.stop, 0, memory_order_relaxed);
    (void)logd_flusher_wake_init(&pre.wake);

    pthread_t pre_thr;
    int rc = pthread_create(&pre_thr, NULL, backoff_flusher_main, &pre);
    check_cond("backoff-prefix-thread-create", rc == 0, "pthread_create");
    if (rc == 0) {
        sleep_ms(120);
        atomic_store_explicit(&pre.stop, 1, memory_order_release);
        (void)logd_flusher_wake_notify(&pre.wake);
        pthread_join(pre_thr, NULL);
    }
    uint64_t pre_stalls = atomic_load_explicit(&pre.stall_iters, memory_order_acquire);
    logd_flusher_wake_destroy(&pre.wake);

    backoff_harness_t post;
    post.wake = z;
    post.backoff = (logd_flusher_backoff_t)LOGD_FLUSHER_BACKOFF_INIT;
    atomic_store_explicit(&post.produced, 1, memory_order_relaxed);
    atomic_store_explicit(&post.consumed, 0, memory_order_relaxed);
    atomic_store_explicit(&post.stall_iters, 0, memory_order_relaxed);
    atomic_store_explicit(&post.fail_drain, 1, memory_order_relaxed);
    atomic_store_explicit(&post.use_backoff, 1, memory_order_relaxed);
    atomic_store_explicit(&post.stop, 0, memory_order_relaxed);
    (void)logd_flusher_wake_init(&post.wake);

    pthread_t post_thr;
    rc = pthread_create(&post_thr, NULL, backoff_flusher_main, &post);
    check_cond("backoff-postfix-thread-create", rc == 0, "pthread_create");
    uint64_t post_stalls = 0;
    bool recovered = false;
    if (rc == 0) {
        sleep_ms(120);
        post_stalls = atomic_load_explicit(&post.stall_iters, memory_order_acquire);
        /* Clear failure and confirm pending work drains and backoff resets */
        atomic_store_explicit(&post.fail_drain, 0, memory_order_release);
        uint64_t deadline = mono_ns() + 500000000ULL;
        while (mono_ns() < deadline) {
            if (atomic_load_explicit(&post.consumed, memory_order_acquire) == 1) {
                recovered = true;
                break;
            }
            sleep_ms(5);
        }
        atomic_store_explicit(&post.stop, 1, memory_order_release);
        (void)logd_flusher_wake_notify(&post.wake);
        pthread_join(post_thr, NULL);
    }
    logd_flusher_wake_destroy(&post.wake);

    char buf[160];
    snprintf(buf, sizeof(buf), "120ms_stalls: prefix_100us=%llu postfix_backoff=%llu",
             (unsigned long long)pre_stalls, (unsigned long long)post_stalls);
    /* Pre-fix 100 us spin burns hundreds of iterations; post-fix bounded backoff <= 12 */
    check_cond("drain-failure-eliminates-10khz-spin", pre_stalls >= 100 && post_stalls <= 12, buf);
    check_cond("drain-failure-recovers-on-success", recovered && post.backoff.stalls == 0,
               "pending work drained and backoff reset");
}

/* Test 6: Direct _libtrace_fork_child()-style reset inside fork child without pthread_atfork */
static void test_fork_child_hook_no_atfork(void) {
    /* Simulate calling the libsystem_trace fork-child reset directly (as Libsystem's
     * libSystem_atfork_child() -> _libtrace_fork_child() does) without registering
     * pthread_atfork(), including across nested fork(). */
    logd_flusher_wake_t w = LOGD_FLUSHER_WAKE_INIT;
    bool init_ok = logd_flusher_wake_init(&w);
    check_cond("fork-hook-parent-init", init_ok, "parent wake initialized");
    if (!init_ok)
        return;

    pid_t pid = fork();
    if (pid < 0) {
        check_cond("fork-hook-fork", false, "fork failed");
        logd_flusher_wake_destroy(&w);
        return;
    }

    if (pid == 0) {
        /* Emulate _libtrace_fork_child() resetting wake state without pthread_atfork */
        logd_flusher_wake_reset_after_fork(&w);
        if (w.sem != MACH_PORT_NULL ||
            atomic_load_explicit(&w.sem_ready, memory_order_acquire) != 0)
            _exit(2);

        /* Re-init in child and verify a second nested fork also resets cleanly */
        if (!logd_flusher_wake_init(&w))
            _exit(3);

        pid_t gpid = fork();
        if (gpid < 0)
            _exit(4);
        if (gpid == 0) {
            logd_flusher_wake_reset_after_fork(&w);
            if (w.sem != MACH_PORT_NULL ||
                atomic_load_explicit(&w.sem_ready, memory_order_acquire) != 0 ||
                atomic_load_explicit(&w.parked, memory_order_acquire) != 0)
                _exit(5);
            if (!logd_flusher_wake_init(&w))
                _exit(6);
            logd_flusher_wake_destroy(&w);
            _exit(0);
        }

        int gstatus = 0;
        if (waitpid(gpid, &gstatus, 0) != gpid || !WIFEXITED(gstatus) || WEXITSTATUS(gstatus) != 0)
            _exit(7);
        logd_flusher_wake_destroy(&w);
        _exit(0);
    }

    int status = 0;
    pid_t wr = waitpid(pid, &status, 0);
    bool ok = (wr == pid) && WIFEXITED(status) && (WEXITSTATUS(status) == 0);
    char buf[96];
    snprintf(buf, sizeof(buf), "child_exit=%d", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    check_cond("fork-child-hook-nested-reset-no-atfork", ok, buf);
    logd_flusher_wake_destroy(&w);
}

int main(void) {
    test_prefix_poll_and_fallback();
    test_idle_zero_wakeups_and_immediate_wake();
    test_multiproducer_burst_and_repark();
    test_post_fork_reset_safety();
    test_drain_failure_bounded_backoff();
    test_fork_child_hook_no_atfork();

    printf("P2-LIVE-63-LOGD-FLUSHER-IDLE-TEST CHECKS=%d FAILS=%d\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
