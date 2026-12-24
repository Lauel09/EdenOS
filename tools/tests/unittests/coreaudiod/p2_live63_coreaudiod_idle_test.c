/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live63_coreaudiod_idle_test.c -- Host ASan/UBSan unit test proving
 * coreaudiod's RT mixer thread parks at ~0 wakeups/s with 0 running clients,
 * wakes immediately when a client starts, re-parks when the client stops,
 * and shuts down cleanly without race or deadlock.
 */

#include "coreaudiod_mixer.h"

#include <mach/mach_time.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* Override weak EdenOS 2-arg os_workgroup_interval_create on host macOS (which uses 3 args). */
void *os_workgroup_interval_create(const char *name, void *attr) {
    (void)name;
    (void)attr;
    return NULL;
}

static int g_fails = 0;

static void check(bool cond, const char *desc) {
    if (cond) {
        printf("  [PASS] %s\n", desc);
    } else {
        printf("  [FAIL] %s\n", desc);
        g_fails++;
    }
    fflush(stdout);
}

static uint64_t monotonic_ms(void) {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0) {
        mach_timebase_info(&tb);
        if (tb.numer == 0 || tb.denom == 0) {
            tb.numer = 1;
            tb.denom = 1;
        }
    }
    uint64_t ticks = mach_absolute_time();
    return (uint64_t)(((__uint128_t)ticks * (__uint128_t)tb.numer) /
                      ((__uint128_t)tb.denom * 1000000ULL));
}

static void noop_notify(uint32_t obj_id, uint32_t selector, uint32_t scope, uint32_t element) {
    (void)obj_id;
    (void)selector;
    (void)scope;
    (void)element;
}

int main(void) {
    printf("=== P2-LIVE-63 coreaudiod Idle-Parking Unit Test ===\n");

    ca_daemon_state_t st;
    int rc = ca_mixer_init(&st, noop_notify);
    check(rc == 0, "ca_mixer_init succeeded");
    if (rc != 0) {
        return 1;
    }

    /* 1. Idle with 0 clients: RT thread must park with 0 active wakeups/s */
    usleep(30000); /* allow RT thread to enter parked state */
    uint64_t w0 = atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire);
    usleep(250000); /* 250 ms idle window */
    uint64_t w1 = atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire);
    printf("  idle (0 clients) wakeups over 250ms: %llu\n", (unsigned long long)(w1 - w0));
    check(w1 - w0 == 0ULL, "0 RT wakeups/s when 0 clients are running");

    /* 2. Create a client (not yet running): RT thread must remain parked */
    uint32_t cid = 0;
    semaphore_t sem = MACH_PORT_NULL;
    char shm_path[128] = {0};
    rc = ca_mixer_create_client(&st, st.default_output_id, 48000U, 256U, 2U, getpid(),
                                MACH_PORT_NULL, &cid, &sem, shm_path, sizeof(shm_path));
    check(rc == 0 && cid != 0U, "ca_mixer_create_client succeeded");

    uint64_t w2 = atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire);
    usleep(150000);
    uint64_t w3 = atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire);
    printf("  idle (1 stopped client) wakeups over 150ms: %llu\n", (unsigned long long)(w3 - w2));
    check(w3 - w2 == 0ULL, "0 RT wakeups/s when client is attached but stopped");

    /* 3. Start client: RT thread must wake immediately (< 50 ms) and mix */
    uint64_t t_start = monotonic_ms();
    rc = ca_mixer_set_client_running(&st, cid, true);
    check(rc == 0, "ca_mixer_set_client_running(true) succeeded");

    bool woke = false;
    uint64_t wake_ms = 0;
    for (int i = 0; i < 100; i++) {
        if (atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire) > w3) {
            woke = true;
            wake_ms = monotonic_ms() - t_start;
            break;
        }
        usleep(1000);
    }
    printf("  wake latency on client start: %llu ms\n", (unsigned long long)wake_ms);
    check(woke && wake_ms < 50ULL, "RT mixer woke immediately (<50ms) on client start");

    usleep(80000);
    uint64_t w_active = atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire);
    printf("  active wakeups after 80ms: %llu\n", (unsigned long long)(w_active - w3));
    check(w_active - w3 >= 5ULL, "RT mixer actively cycles while client is running");

    /* 4. Stop client: RT thread must re-park to 0 wakeups/s */
    rc = ca_mixer_set_client_running(&st, cid, false);
    check(rc == 0, "ca_mixer_set_client_running(false) succeeded");
    usleep(40000); /* allow current quantum to finish and park */
    uint64_t w4 = atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire);
    usleep(250000);
    uint64_t w5 = atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire);
    printf("  re-parked wakeups over 250ms: %llu\n", (unsigned long long)(w5 - w4));
    check(w5 - w4 == 0ULL, "RT mixer re-parks to 0 wakeups/s after client stops");

    /* 5. Rapid start/stop stress (no lost wakeup / deadlock) */
    for (int iter = 0; iter < 10; iter++) {
        uint64_t before = atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire);
        (void)ca_mixer_set_client_running(&st, cid, true);
        bool ok = false;
        for (int w = 0; w < 50; w++) {
            if (atomic_load_explicit(&st.rt_wakeup_count, memory_order_acquire) > before) {
                ok = true;
                break;
            }
            usleep(1000);
        }
        if (!ok) {
            check(false, "rapid start/stop stress lost wakeup");
            break;
        }
        (void)ca_mixer_set_client_running(&st, cid, false);
        usleep(15000);
    }
    check(g_fails == 0, "10x rapid start/stop cycles had 0 lost wakeups");

    /* 6. Destroy client & clean shutdown while parked */
    rc = ca_mixer_destroy_client(&st, cid);
    check(rc == 0, "ca_mixer_destroy_client succeeded");

    uint64_t t_shut = monotonic_ms();
    ca_mixer_shutdown(&st);
    uint64_t shut_ms = monotonic_ms() - t_shut;
    printf("  shutdown latency while parked: %llu ms\n", (unsigned long long)shut_ms);
    check(shut_ms < 200ULL, "ca_mixer_shutdown woke parked RT thread cleanly (<200ms)");

    printf("P2-LIVE-63-COREAUDIOD-IDLE-TEST FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
