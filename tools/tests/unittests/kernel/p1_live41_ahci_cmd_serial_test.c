/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * P1-LIVE-41 host ASan/UBSan concurrency test for EdenAHCIPort slot-0
 * command serialization (EdenAHCICmdSerial.h).
 *
 * Proves that without per-port slot-0 ownership across IOLockSleepDeadline,
 * concurrent callers on the same port overlap in issueCommand(), clobber the
 * shared per-port dmaBuf/slot-0 command table while DMA is in flight, and
 * silently corrupt read buffers (e.g. HFS+ volume headers -> errno = 19).
 */

#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../../../../Kernel/Extensions/EdenAHCIPort/EdenAHCICmdSerial.h"

#define SECTOR_BYTES 512u
#define NUM_THREADS 8
#define ITERS_PER_T 40

static int g_passes = 0;
static int g_fails = 0;

static void check_cond(bool cond, const char *name, const char *detail) {
    if (cond) {
        g_passes++;
        printf("PASS: %s (%s)\n", name, detail);
    } else {
        g_fails++;
        fprintf(stderr, "FAIL: %s (%s)\n", name, detail);
    }
}

/* Simulated IOLock + per-channel condition variable table. */
typedef struct SimLockCtx {
    pthread_mutex_t mu;
    /* Map up to 4 distinct channel addresses to condvars. */
    void *ch_addr[4];
    pthread_cond_t ch_cond[4];
    int ch_count;
} SimLockCtx;

static void sim_ctx_init(SimLockCtx *c) {
    pthread_mutex_init(&c->mu, NULL);
    c->ch_count = 0;
    for (int i = 0; i < 4; i++) {
        c->ch_addr[i] = NULL;
        pthread_cond_init(&c->ch_cond[i], NULL);
    }
}

static void sim_ctx_destroy(SimLockCtx *c) {
    for (int i = 0; i < 4; i++)
        pthread_cond_destroy(&c->ch_cond[i]);
    pthread_mutex_destroy(&c->mu);
}

static pthread_cond_t *sim_find_cond_locked(SimLockCtx *c, void *channel) {
    for (int i = 0; i < c->ch_count; i++) {
        if (c->ch_addr[i] == channel)
            return &c->ch_cond[i];
    }
    if (c->ch_count < 4) {
        int idx = c->ch_count++;
        c->ch_addr[idx] = channel;
        return &c->ch_cond[idx];
    }
    abort();
}

static void sim_lock(void *ctx) {
    SimLockCtx *c = (SimLockCtx *)ctx;
    pthread_mutex_lock(&c->mu);
}

static void sim_unlock(void *ctx) {
    SimLockCtx *c = (SimLockCtx *)ctx;
    pthread_mutex_unlock(&c->mu);
}

static void sim_sleep_ms(void *ctx, void *channel, uint32_t timeout_ms) {
    SimLockCtx *c = (SimLockCtx *)ctx;
    pthread_cond_t *cv = sim_find_cond_locked(c, channel);
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += (time_t)(timeout_ms / 1000u);
    ts.tv_nsec += (long)(timeout_ms % 1000u) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }
    (void)pthread_cond_timedwait(cv, &c->mu, &ts);
}

static void sim_sleep_wait(void *ctx, void *channel) {
    SimLockCtx *c = (SimLockCtx *)ctx;
    pthread_cond_t *cv = sim_find_cond_locked(c, channel);
    (void)pthread_cond_wait(cv, &c->mu);
}

static void sim_wakeup(void *ctx, void *channel, bool one_thread) {
    SimLockCtx *c = (SimLockCtx *)ctx;
    /*
     * Match IOLockWakeup semantics: safe to call with or without lock held.
     * In host pthread, channel lookup is constant once pre-registered.
     */
    pthread_cond_t *cv = NULL;
    for (int i = 0; i < c->ch_count; i++) {
        if (c->ch_addr[i] == channel) {
            cv = &c->ch_cond[i];
            break;
        }
    }
    if (!cv)
        return;
    if (one_thread)
        pthread_cond_signal(cv);
    else
        pthread_cond_broadcast(cv);
}

static const EdenAHCISerialOps kSimOps = {
    .lock = sim_lock,
    .unlock = sim_unlock,
    .sleep_ms = sim_sleep_ms,
    .sleep_wait = sim_sleep_wait,
    .wakeup = sim_wakeup,
};

static void fill_expected_sector(uint8_t *buf, uint64_t lba) {
    /* Simulate HFS+ volume header signature ("H+") + unique LBA payload. */
    buf[0] = 'H';
    buf[1] = '+';
    for (size_t i = 2; i < SECTOR_BYTES; i++) {
        buf[i] = (uint8_t)(((lba * 131u) + i * 17u + 0x5Au) & 0xFFu);
    }
}

/* Simulated AHCI port with a single slot-0 and shared dmaBuf. */
typedef struct SimPort {
    SimLockCtx *lock_ctx;
    EdenAHCIPortSerialState serial;
    uint8_t dma_buf[SECTOR_BYTES];

    /* Simulated HBA hardware state (protected by hw_mu). */
    pthread_mutex_t hw_mu;
    pthread_cond_t hw_cv;
    bool hw_stop;
    uint32_t port_ci;
    uint64_t active_lba;
    uint32_t dma_delay_us;

    /* Concurrency invariant counters (atomic). */
    int active_owners;
    int max_owners;
    int slot_overlaps;
    int corrupt_reads;
    int ok_reads;
} SimPort;

static void *sim_hba_worker(void *arg) {
    SimPort *p = (SimPort *)arg;
    for (;;) {
        pthread_mutex_lock(&p->hw_mu);
        while (!p->hw_stop && (p->port_ci & 1u) == 0u)
            pthread_cond_wait(&p->hw_cv, &p->hw_mu);
        if (p->hw_stop) {
            pthread_mutex_unlock(&p->hw_mu);
            break;
        }
        uint64_t lba = p->active_lba;
        uint32_t delay = p->dma_delay_us;
        pthread_mutex_unlock(&p->hw_mu);

        if (delay > 0)
            usleep(delay);

        /* HBA completes DMA into shared per-port dma_buf and clears CI. */
        uint8_t tmp[SECTOR_BYTES];
        fill_expected_sector(tmp, lba);
        pthread_mutex_lock(&p->hw_mu);
        memcpy(p->dma_buf, tmp, SECTOR_BYTES);
        p->port_ci = 0u;
        pthread_mutex_unlock(&p->hw_mu);

        eden_ahci_serial_notify_irq(&p->serial, &kSimOps, p->lock_ctx);
    }
    return NULL;
}

typedef struct ReaderArg {
    SimPort *port;
    int tid;
} ReaderArg;

static void *concurrent_reader_thread(void *arg) {
    ReaderArg *ra = (ReaderArg *)arg;
    SimPort *p = ra->port;
    uint8_t expected[SECTOR_BYTES];
    uint8_t got[SECTOR_BYTES];

    for (int i = 0; i < ITERS_PER_T; i++) {
        uint64_t lba = (uint64_t)(ra->tid * 1000 + i + 2);
        fill_expected_sector(expected, lba);

        if (!eden_ahci_serial_acquire(&p->serial, &kSimOps, p->lock_ctx))
            continue;

        int owners = __atomic_add_fetch(&p->active_owners, 1, __ATOMIC_SEQ_CST);
        int prev_max = __atomic_load_n(&p->max_owners, __ATOMIC_SEQ_CST);
        while (owners > prev_max &&
               !__atomic_compare_exchange_n(&p->max_owners, &prev_max, owners, false,
                                            __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST)) {
        }

        /*
         * Mirror EdenAHCIPort::issueCommand():
         *   1. bzero(dmaBuf, byteCount)
         *   2. Check PORT_CI & 1U
         *   3. Write PORT_CI = 1U
         *   4. Wait via IOLockSleepDeadline (eden_ahci_serial_wait_dma)
         *   5. Copy dmaBuf -> caller buffer
         */
        pthread_mutex_lock(&p->hw_mu);
        memset(p->dma_buf, 0, SECTOR_BYTES);
        if (p->port_ci & 1u) {
            __atomic_add_fetch(&p->slot_overlaps, 1, __ATOMIC_SEQ_CST);
        }
        p->active_lba = lba;
        p->port_ci = 1u;
        pthread_cond_signal(&p->hw_cv);
        pthread_mutex_unlock(&p->hw_mu);

        for (int spin = 0; spin < 500; spin++) {
            pthread_mutex_lock(&p->hw_mu);
            uint32_t ci = p->port_ci;
            pthread_mutex_unlock(&p->hw_mu);
            if ((ci & 1u) == 0u)
                break;
            eden_ahci_serial_wait_dma(&p->serial, &kSimOps, p->lock_ctx, 5u);
            if (p->serial.stopping)
                break;
        }

        pthread_mutex_lock(&p->hw_mu);
        memcpy(got, p->dma_buf, SECTOR_BYTES);
        pthread_mutex_unlock(&p->hw_mu);

        if (memcmp(got, expected, SECTOR_BYTES) != 0) {
            __atomic_add_fetch(&p->corrupt_reads, 1, __ATOMIC_SEQ_CST);
        } else {
            __atomic_add_fetch(&p->ok_reads, 1, __ATOMIC_SEQ_CST);
        }

        __atomic_sub_fetch(&p->active_owners, 1, __ATOMIC_SEQ_CST);
        eden_ahci_serial_release(&p->serial, &kSimOps, p->lock_ctx);
    }
    return NULL;
}

static void test_concurrent_slot0_serialization(void) {
    SimLockCtx lctx;
    sim_ctx_init(&lctx);

    SimPort port;
    memset(&port, 0, sizeof(port));
    port.lock_ctx = &lctx;
    eden_ahci_serial_init(&port.serial);
    pthread_mutex_init(&port.hw_mu, NULL);
    pthread_cond_init(&port.hw_cv, NULL);
    port.dma_delay_us = 350u;

    /* Pre-register channels so lockless wakeup finds them cleanly. */
    sim_lock(&lctx);
    (void)sim_find_cond_locked(&lctx, &port.serial.wait_channel);
    (void)sim_find_cond_locked(&lctx, &port.serial.cmd_busy_channel);
    sim_unlock(&lctx);

    pthread_t hba_thr;
    pthread_create(&hba_thr, NULL, sim_hba_worker, &port);

    pthread_t readers[NUM_THREADS];
    ReaderArg args[NUM_THREADS];
    for (int t = 0; t < NUM_THREADS; t++) {
        args[t].port = &port;
        args[t].tid = t;
        pthread_create(&readers[t], NULL, concurrent_reader_thread, &args[t]);
    }
    for (int t = 0; t < NUM_THREADS; t++)
        pthread_join(readers[t], NULL);

    pthread_mutex_lock(&port.hw_mu);
    port.hw_stop = true;
    pthread_cond_signal(&port.hw_cv);
    pthread_mutex_unlock(&port.hw_mu);
    pthread_join(hba_thr, NULL);

    char detail[192];
    snprintf(detail, sizeof(detail),
             "max_owners=%d slot_overlaps=%d corrupt_reads=%d ok_reads=%d/%d", port.max_owners,
             port.slot_overlaps, port.corrupt_reads, port.ok_reads, NUM_THREADS * ITERS_PER_T);
    check_cond(port.max_owners == 1 && port.slot_overlaps == 0 && port.corrupt_reads == 0 &&
                   port.ok_reads == NUM_THREADS * ITERS_PER_T,
               "concurrent_slot0_no_overlap_no_corruption", detail);

    pthread_cond_destroy(&port.hw_cv);
    pthread_mutex_destroy(&port.hw_mu);
    sim_ctx_destroy(&lctx);
}

/* Test 2: Teardown / stop() drains in-flight owner and rejects queued waiter. */
typedef struct StopTestCtx {
    SimLockCtx *lctx;
    EdenAHCIPortSerialState *st;
    bool owner_ready;
    bool owner_saw_stop;
    bool waiter_acquired;
} StopTestCtx;

static void *stop_owner_thread(void *arg) {
    StopTestCtx *sc = (StopTestCtx *)arg;
    if (!eden_ahci_serial_acquire(sc->st, &kSimOps, sc->lctx))
        return NULL;
    __atomic_store_n(&sc->owner_ready, true, __ATOMIC_RELEASE);
    while (!sc->st->stopping) {
        eden_ahci_serial_wait_dma(sc->st, &kSimOps, sc->lctx, 20u);
    }
    sc->owner_saw_stop = true;
    eden_ahci_serial_release(sc->st, &kSimOps, sc->lctx);
    return NULL;
}

static void *stop_waiter_thread(void *arg) {
    StopTestCtx *sc = (StopTestCtx *)arg;
    while (!__atomic_load_n(&sc->owner_ready, __ATOMIC_ACQUIRE))
        usleep(1000);
    usleep(5000);
    bool got = eden_ahci_serial_acquire(sc->st, &kSimOps, sc->lctx);
    if (got) {
        sc->waiter_acquired = true;
        eden_ahci_serial_release(sc->st, &kSimOps, sc->lctx);
    }
    return NULL;
}

static void test_stop_drains_owner_and_wakes_waiter(void) {
    SimLockCtx lctx;
    sim_ctx_init(&lctx);

    EdenAHCIPortSerialState st;
    eden_ahci_serial_init(&st);

    sim_lock(&lctx);
    (void)sim_find_cond_locked(&lctx, &st.wait_channel);
    (void)sim_find_cond_locked(&lctx, &st.cmd_busy_channel);
    sim_unlock(&lctx);

    StopTestCtx sc = {
        .lctx = &lctx,
        .st = &st,
        .owner_ready = false,
        .owner_saw_stop = false,
        .waiter_acquired = false,
    };

    pthread_t t_owner, t_waiter;
    pthread_create(&t_owner, NULL, stop_owner_thread, &sc);
    pthread_create(&t_waiter, NULL, stop_waiter_thread, &sc);

    while (!__atomic_load_n(&sc.owner_ready, __ATOMIC_ACQUIRE))
        usleep(1000);
    usleep(15000);

    eden_ahci_serial_begin_stop(&st, &kSimOps, &lctx);
    bool busy_after_stop = st.cmd_busy;

    pthread_join(t_owner, NULL);
    pthread_join(t_waiter, NULL);

    char detail[128];
    snprintf(detail, sizeof(detail), "owner_saw_stop=%d waiter_acquired=%d busy_after_stop=%d",
             sc.owner_saw_stop ? 1 : 0, sc.waiter_acquired ? 1 : 0, busy_after_stop ? 1 : 0);
    check_cond(sc.owner_saw_stop && !sc.waiter_acquired && !busy_after_stop,
               "stop_drains_owner_and_rejects_queued_waiter", detail);

    sim_ctx_destroy(&lctx);
}

/* Test 3: Two distinct ports sharing one controller lock do not block each other mid-DMA. */
typedef struct MultiPortCtx {
    SimLockCtx *lctx;
    EdenAHCIPortSerialState *p0;
    EdenAHCIPortSerialState *p1;
    bool p0_sleeping;
    bool p1_done;
} MultiPortCtx;

static void *port0_sleeper(void *arg) {
    MultiPortCtx *mc = (MultiPortCtx *)arg;
    if (!eden_ahci_serial_acquire(mc->p0, &kSimOps, mc->lctx))
        return NULL;
    __atomic_store_n(&mc->p0_sleeping, true, __ATOMIC_RELEASE);
    while (!__atomic_load_n(&mc->p1_done, __ATOMIC_ACQUIRE)) {
        eden_ahci_serial_wait_dma(mc->p0, &kSimOps, mc->lctx, 10u);
    }
    eden_ahci_serial_release(mc->p0, &kSimOps, mc->lctx);
    return NULL;
}

static void test_multiport_independence(void) {
    SimLockCtx lctx;
    sim_ctx_init(&lctx);

    EdenAHCIPortSerialState p0, p1;
    eden_ahci_serial_init(&p0);
    eden_ahci_serial_init(&p1);

    sim_lock(&lctx);
    (void)sim_find_cond_locked(&lctx, &p0.wait_channel);
    (void)sim_find_cond_locked(&lctx, &p0.cmd_busy_channel);
    (void)sim_find_cond_locked(&lctx, &p1.wait_channel);
    (void)sim_find_cond_locked(&lctx, &p1.cmd_busy_channel);
    sim_unlock(&lctx);

    MultiPortCtx mc = {
        .lctx = &lctx,
        .p0 = &p0,
        .p1 = &p1,
        .p0_sleeping = false,
        .p1_done = false,
    };

    pthread_t t0;
    pthread_create(&t0, NULL, port0_sleeper, &mc);
    while (!__atomic_load_n(&mc.p0_sleeping, __ATOMIC_ACQUIRE))
        usleep(1000);
    usleep(2000);

    bool p1_ok = eden_ahci_serial_acquire(&p1, &kSimOps, &lctx);
    if (p1_ok) {
        eden_ahci_serial_release(&p1, &kSimOps, &lctx);
    }
    __atomic_store_n(&mc.p1_done, true, __ATOMIC_RELEASE);
    eden_ahci_serial_notify_irq(&p0, &kSimOps, &lctx);
    pthread_join(t0, NULL);

    check_cond(p1_ok && !p0.cmd_busy && !p1.cmd_busy, "multiport_independent_mid_dma",
               p1_ok ? "port1 proceeded while port0 slept" : "port1 blocked");

    sim_ctx_destroy(&lctx);
}

int main(void) {
    test_concurrent_slot0_serialization();
    test_stop_drains_owner_and_wakes_waiter();
    test_multiport_independence();

    printf("\n=== P1-LIVE-41-AHCI-CMD-SERIAL: PASSES=%d FAILS=%d ===\n", g_passes, g_fails);
    return g_fails == 0 ? 0 : 1;
}
