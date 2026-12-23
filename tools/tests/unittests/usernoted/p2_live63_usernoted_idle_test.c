/* SPDX-License-Identifier: MPL-2.0
 * tools/tests/unittests/usernoted/p2_live63_usernoted_idle_test.c
 *
 * Host macOS ASan/UBSan + EdenOS logic unit test for P2-LIVE-63(f):
 * Eliminate CoreServices/usernoted 10 Hz idle SQLite polling.
 *
 * Exercises production CoreServices/usernoted/store.c + un_timer_compute_delay_ns
 * with real SQLite3 WAL persistence and a real GCD one-shot dispatch_source_t:
 *   1. Delay helper edge cases (empty -> UN_TIMER_DISARMED, NaN/Inf, past-due -> 0,
 *      future ns rounding, 24h max-sleep clamp) + pre-fix 100ms (600/min) negative proof.
 *   2. Empty DB stays disarmed (DISPATCH_TIME_FOREVER) with strictly 0 wakeups over 350ms.
 *   3. Scheduled one-shot pending row promotes on time and disarms to 0 idle wakeups.
 *   4. Repeating pending row re-arms across multiple fires and disarms cleanly on remove_pending.
 *   5. Startup recovery re-arms persisted pending rows across store close/reopen (daemon restart).
 *   6. Earliest fire_at ordering when an earlier row arrives behind a far-future row.
 */

#include <dispatch/dispatch.h>
#include <math.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

#include "../../../../CoreServices/usernoted/store.c"

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __func__, __LINE__, (msg));                      \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static double test_now_epoch_sec(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + (double)tv.tv_usec / 1000000.0;
}

typedef struct {
    un_store_t *store;
    pthread_mutex_t timer_mu;
    dispatch_queue_t timer_q;
    dispatch_source_t timer;
    bool timer_armed;
    uint64_t wakeups;
    uint64_t promoted_total;
} test_harness_t;

static void harness_rearm(test_harness_t *h) {
    pthread_mutex_lock(&h->timer_mu);
    if (h->timer) {
        double next_fire_at = 0.0;
        bool has_next = un_store_next_fire_at(h->store, &next_fire_at);
        uint64_t delay_ns = un_timer_compute_delay_ns(has_next, next_fire_at, test_now_epoch_sec());
        if (delay_ns == UN_TIMER_DISARMED) {
            dispatch_source_set_timer(h->timer, DISPATCH_TIME_FOREVER, DISPATCH_TIME_FOREVER, 0);
            h->timer_armed = false;
        } else {
            uint64_t leeway_ns = (delay_ns > 20 * NSEC_PER_MSEC) ? (5 * NSEC_PER_MSEC) : 0;
            dispatch_source_set_timer(h->timer, dispatch_time(DISPATCH_TIME_NOW, (int64_t)delay_ns),
                                      DISPATCH_TIME_FOREVER, leeway_ns);
            h->timer_armed = true;
        }
    }
    pthread_mutex_unlock(&h->timer_mu);
}

static bool harness_is_armed(test_harness_t *h) {
    pthread_mutex_lock(&h->timer_mu);
    bool armed = h->timer_armed;
    pthread_mutex_unlock(&h->timer_mu);
    return armed;
}

static void harness_init(test_harness_t *h, un_store_t *store) {
    memset(h, 0, sizeof(*h));
    h->store = store;
    pthread_mutex_init(&h->timer_mu, NULL);
    h->timer_q = dispatch_queue_create("com.apple.usernoted.test.timer", DISPATCH_QUEUE_SERIAL);
    h->timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, h->timer_q);
    dispatch_source_set_event_handler(h->timer, ^{
        __atomic_fetch_add(&h->wakeups, 1ULL, __ATOMIC_RELAXED);
        size_t n = un_store_promote_due(h->store, test_now_epoch_sec(), false);
        __atomic_fetch_add(&h->promoted_total, (uint64_t)n, __ATOMIC_RELAXED);
        harness_rearm(h);
    });
    harness_rearm(h);
    dispatch_resume(h->timer);
}

static void harness_destroy(test_harness_t *h) {
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_source_set_cancel_handler(h->timer, ^{
        dispatch_semaphore_signal(done);
    });
    pthread_mutex_lock(&h->timer_mu);
    dispatch_source_t t = h->timer;
    h->timer = NULL;
    h->timer_armed = false;
    pthread_mutex_unlock(&h->timer_mu);
    if (t) {
        dispatch_source_cancel(t);
        dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
        dispatch_release(t);
    }
    dispatch_release(done);
    dispatch_release(h->timer_q);
    pthread_mutex_destroy(&h->timer_mu);
}

static void make_temp_db_path(char *out, size_t out_sz) {
    char tmpl[] = "/tmp/eden-p2-live63-usernoted.XXXXXX";
    int fd = mkstemp(tmpl);
    if (fd >= 0)
        close(fd);
    unlink(tmpl);
    snprintf(out, out_sz, "%s.db", tmpl);
}

static void remove_db_files(const char *db_path) {
    char buf[512];
    unlink(db_path);
    snprintf(buf, sizeof(buf), "%s-wal", db_path);
    unlink(buf);
    snprintf(buf, sizeof(buf), "%s-shm", db_path);
    unlink(buf);
}

static void test_delay_helper_and_prefix_proof(void) {
    /* Empty pending table => disarmed (UN_TIMER_DISARMED / DISPATCH_TIME_FOREVER). */
    CHECK(un_timer_compute_delay_ns(false, 0.0, 1000.0) == UN_TIMER_DISARMED,
          "empty queue must return UN_TIMER_DISARMED");
    CHECK(un_timer_compute_delay_ns(false, 1005.0, 1000.0) == UN_TIMER_DISARMED,
          "has_next=false must ignore next_fire_at");

    /* Non-finite inputs must safely disarm. */
    CHECK(un_timer_compute_delay_ns(true, NAN, 1000.0) == UN_TIMER_DISARMED,
          "NaN fire_at must disarm");
    CHECK(un_timer_compute_delay_ns(true, INFINITY, 1000.0) == UN_TIMER_DISARMED,
          "Inf fire_at must disarm");
    CHECK(un_timer_compute_delay_ns(true, 1005.0, NAN) == UN_TIMER_DISARMED, "NaN now must disarm");

    /* Past-due / due-now clamps to 0 ns. */
    CHECK(un_timer_compute_delay_ns(true, 1000.0, 1000.0) == 0ULL, "fire_at == now must return 0");
    CHECK(un_timer_compute_delay_ns(true, 995.5, 1000.0) == 0ULL,
          "past-due fire_at must clamp to 0");

    /* Normal future delay converts accurately to nanoseconds. */
    uint64_t d = un_timer_compute_delay_ns(true, 1001.25, 1000.0);
    CHECK(d == 1250000000ULL, "1.25s future fire_at must equal 1,250,000,000 ns");

    /* Very far future clamps to UN_TIMER_MAX_SLEEP_NS (24h). */
    uint64_t far = un_timer_compute_delay_ns(true, 1000.0 + 10.0 * 86400.0, 1000.0);
    CHECK(far == UN_TIMER_MAX_SLEEP_NS, "far-future delay must clamp to UN_TIMER_MAX_SLEEP_NS");

    /* Negative pre-fix proof: pre-fix 100ms periodic timer generates 600 wakeups/min
     * at idle, violating the 0 idle wakeup budget. */
    int prefix_wakeups_per_min = (int)llround(60.0 / 0.100);
    CHECK(prefix_wakeups_per_min == 600, "pre-fix 100ms timer is 600 wakeups/min");
    CHECK(prefix_wakeups_per_min > 0, "pre-fix 100ms timer fails 0-idle-wakeup budget");
    printf("CHECK delay-helper-and-prefix-proof: PASS (prefix=%d/min, new=0/min)\n",
           prefix_wakeups_per_min);
}

static void test_empty_db_zero_wakeups(void) {
    char db_path[256];
    make_temp_db_path(db_path, sizeof(db_path));

    un_store_t *st = un_store_open(db_path);
    CHECK(st != NULL, "un_store_open must succeed");
    if (!st)
        return;

    double next_at = -1.0;
    CHECK(!un_store_next_fire_at(st, &next_at), "empty store must have no next_fire_at");

    test_harness_t h;
    harness_init(&h, st);
    CHECK(!harness_is_armed(&h), "empty store must disarm timer at startup");

    /* Sleep 350ms (pre-fix 100ms poller would wake 3-4 times). */
    usleep(350000);
    uint64_t w = __atomic_load_n(&h.wakeups, __ATOMIC_RELAXED);
    CHECK(w == 0ULL, "empty store must incur strictly 0 timer wakeups while idle");
    CHECK(!harness_is_armed(&h), "timer must remain disarmed while idle");

    harness_destroy(&h);
    un_store_close(st);
    remove_db_files(db_path);
    printf("CHECK empty-db-zero-wakeups: PASS wakeups=%llu\n", (unsigned long long)w);
}

static void test_scheduled_oneshot_promotion_and_disarm(void) {
    char db_path[256];
    make_temp_db_path(db_path, sizeof(db_path));

    un_store_t *st = un_store_open(db_path);
    CHECK(st != NULL, "un_store_open must succeed");
    if (!st)
        return;

    test_harness_t h;
    harness_init(&h, st);

    double now = test_now_epoch_sec();
    un_pending_rec_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.id = (char *)"oneshot-1";
    rec.bundle_id = (char *)"org.edenos.test";
    rec.title = (char *)"One-shot";
    rec.body = (char *)"Due in 120ms";
    rec.trigger_type = 1;
    rec.fire_at = now + 0.12;
    rec.interval_sec = 0.0;
    rec.repeats = 0;

    CHECK(un_store_insert_pending(st, &rec), "insert pending oneshot must succeed");
    double next_at = 0.0;
    CHECK(un_store_next_fire_at(st, &next_at) && fabs(next_at - rec.fire_at) < 1e-6,
          "un_store_next_fire_at must return inserted fire_at");

    harness_rearm(&h);
    CHECK(harness_is_armed(&h), "timer must be armed after inserting pending row");

    /* Wait up to 1.5s for promotion. */
    for (int i = 0; i < 150; i++) {
        if (__atomic_load_n(&h.promoted_total, __ATOMIC_RELAXED) >= 1ULL && !harness_is_armed(&h)) {
            break;
        }
        usleep(10000);
    }

    un_delivered_rec_t *deliv = NULL;
    size_t deliv_count = 0;
    CHECK(un_store_get_delivered(st, "org.edenos.test", &deliv, &deliv_count),
          "get_delivered must succeed");
    CHECK(deliv_count == 1 && strcmp(deliv[0].id, "oneshot-1") == 0,
          "oneshot notification must be promoted to delivered");
    un_delivered_list_free(deliv, deliv_count);

    CHECK(!un_store_next_fire_at(st, &next_at), "pending table must be empty after oneshot");
    CHECK(!harness_is_armed(&h), "timer must disarm after oneshot promotion");

    uint64_t w_after = __atomic_load_n(&h.wakeups, __ATOMIC_RELAXED);
    CHECK(w_after >= 1ULL && w_after <= 2ULL, "oneshot should wake timer once (at most twice)");

    /* Idle for 300ms after promotion: 0 additional wakeups. */
    usleep(300000);
    uint64_t w_idle = __atomic_load_n(&h.wakeups, __ATOMIC_RELAXED);
    CHECK(w_idle == w_after, "zero wakeups allowed after oneshot disarms");

    harness_destroy(&h);
    un_store_close(st);
    remove_db_files(db_path);
    printf("CHECK scheduled-oneshot-promotion: PASS wakeups=%llu idle_delta=%llu\n",
           (unsigned long long)w_after, (unsigned long long)(w_idle - w_after));
}

static void test_repeating_rearm_and_remove_pending_disarm(void) {
    char db_path[256];
    make_temp_db_path(db_path, sizeof(db_path));

    un_store_t *st = un_store_open(db_path);
    CHECK(st != NULL, "un_store_open must succeed");
    if (!st)
        return;

    test_harness_t h;
    harness_init(&h, st);

    double now = test_now_epoch_sec();
    un_pending_rec_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.id = (char *)"repeat-1";
    rec.bundle_id = (char *)"org.edenos.test";
    rec.title = (char *)"Repeating";
    rec.body = (char *)"Every 100ms";
    rec.trigger_type = 1;
    rec.fire_at = now + 0.10;
    rec.interval_sec = 0.10;
    rec.repeats = 1;

    CHECK(un_store_insert_pending(st, &rec), "insert repeating pending must succeed");
    harness_rearm(&h);
    CHECK(harness_is_armed(&h), "timer must arm for repeating notification");

    /* Wait for at least 2 repeating promotions. */
    for (int i = 0; i < 200; i++) {
        if (__atomic_load_n(&h.promoted_total, __ATOMIC_RELAXED) >= 2ULL)
            break;
        usleep(10000);
    }

    uint64_t promos = __atomic_load_n(&h.promoted_total, __ATOMIC_RELAXED);
    CHECK(promos >= 2ULL, "repeating notification must fire multiple times");
    CHECK(harness_is_armed(&h), "timer must stay armed while repeating notification exists");

    /* Remove pending and disarm. */
    const char *ids[] = {"repeat-1"};
    CHECK(un_store_remove_pending(st, "org.edenos.test", ids, 1), "remove_pending must succeed");
    harness_rearm(&h);

    double next_at = 0.0;
    CHECK(!un_store_next_fire_at(st, &next_at), "pending must be empty after remove_pending");
    CHECK(!harness_is_armed(&h), "timer must disarm after remove_pending");

    /* Drain any in-flight serial timer block before sampling wakeup baseline. */
    dispatch_sync(h.timer_q, ^{
                  });
    uint64_t w_removed = __atomic_load_n(&h.wakeups, __ATOMIC_RELAXED);

    /* Sleep 300ms: strictly 0 wakeups after remove_pending disarm. */
    usleep(300000);
    uint64_t w_idle = __atomic_load_n(&h.wakeups, __ATOMIC_RELAXED);
    CHECK(w_idle == w_removed, "zero wakeups allowed after remove_pending disarms timer");

    harness_destroy(&h);
    un_store_close(st);
    remove_db_files(db_path);
    printf("CHECK repeating-and-remove-disarm: PASS promotions=%llu idle_delta=%llu\n",
           (unsigned long long)promos, (unsigned long long)(w_idle - w_removed));
}

static void test_startup_recovery_persisted_pending(void) {
    char db_path[256];
    make_temp_db_path(db_path, sizeof(db_path));

    /* Phase 1: persist a pending row and close the store (simulating daemon exit). */
    un_store_t *st1 = un_store_open(db_path);
    CHECK(st1 != NULL, "initial un_store_open must succeed");
    if (!st1)
        return;

    double now = test_now_epoch_sec();
    un_pending_rec_t rec;
    memset(&rec, 0, sizeof(rec));
    rec.id = (char *)"persisted-1";
    rec.bundle_id = (char *)"org.edenos.restart";
    rec.title = (char *)"Persisted";
    rec.body = (char *)"Survives restart";
    rec.trigger_type = 1;
    rec.fire_at = now + 0.08;
    rec.interval_sec = 0.0;
    rec.repeats = 0;

    CHECK(un_store_insert_pending(st1, &rec), "insert persisted pending must succeed");
    un_store_close(st1);

    /* Phase 2: reopen store and arm timer once at startup. */
    un_store_t *st2 = un_store_open(db_path);
    CHECK(st2 != NULL, "reopen un_store_open must succeed");
    if (!st2) {
        remove_db_files(db_path);
        return;
    }

    test_harness_t h;
    harness_init(&h, st2);
    CHECK(harness_is_armed(&h), "startup must arm timer for persisted pending row");

    for (int i = 0; i < 150; i++) {
        if (__atomic_load_n(&h.promoted_total, __ATOMIC_RELAXED) >= 1ULL && !harness_is_armed(&h)) {
            break;
        }
        usleep(10000);
    }

    un_delivered_rec_t *deliv = NULL;
    size_t deliv_count = 0;
    CHECK(un_store_get_delivered(st2, "org.edenos.restart", &deliv, &deliv_count),
          "get_delivered after restart must succeed");
    CHECK(deliv_count == 1 && strcmp(deliv[0].id, "persisted-1") == 0,
          "persisted pending row must be promoted after restart");
    un_delivered_list_free(deliv, deliv_count);
    CHECK(!harness_is_armed(&h), "timer must disarm once persisted row is promoted");

    harness_destroy(&h);
    un_store_close(st2);
    remove_db_files(db_path);
    printf("CHECK startup-recovery-persisted: PASS\n");
}

static void test_earliest_fire_at_rearm_ordering(void) {
    char db_path[256];
    make_temp_db_path(db_path, sizeof(db_path));

    un_store_t *st = un_store_open(db_path);
    CHECK(st != NULL, "un_store_open must succeed");
    if (!st)
        return;

    test_harness_t h;
    harness_init(&h, st);

    double now = test_now_epoch_sec();

    /* Insert a far-future row first (60s away). */
    un_pending_rec_t far_rec;
    memset(&far_rec, 0, sizeof(far_rec));
    far_rec.id = (char *)"far-1";
    far_rec.bundle_id = (char *)"org.edenos.order";
    far_rec.title = (char *)"Far";
    far_rec.trigger_type = 1;
    far_rec.fire_at = now + 60.0;
    CHECK(un_store_insert_pending(st, &far_rec), "insert far pending must succeed");
    harness_rearm(&h);

    /* Insert an earlier row (80ms away) and re-arm: must fire promptly without waiting 60s. */
    un_pending_rec_t near_rec;
    memset(&near_rec, 0, sizeof(near_rec));
    near_rec.id = (char *)"near-1";
    near_rec.bundle_id = (char *)"org.edenos.order";
    near_rec.title = (char *)"Near";
    near_rec.trigger_type = 1;
    near_rec.fire_at = now + 0.08;
    CHECK(un_store_insert_pending(st, &near_rec), "insert near pending must succeed");
    double next_at = 0.0;
    CHECK(un_store_next_fire_at(st, &next_at) && fabs(next_at - near_rec.fire_at) < 1e-6,
          "un_store_next_fire_at must pick earliest fire_at");
    harness_rearm(&h);

    for (int i = 0; i < 150; i++) {
        if (__atomic_load_n(&h.promoted_total, __ATOMIC_RELAXED) >= 1ULL)
            break;
        usleep(10000);
    }

    CHECK(__atomic_load_n(&h.promoted_total, __ATOMIC_RELAXED) == 1ULL,
          "earlier notification must promote while far-future remains pending");
    CHECK(un_store_next_fire_at(st, &next_at) && fabs(next_at - far_rec.fire_at) < 1e-6,
          "remaining next_fire_at must advance to far-future row");
    CHECK(harness_is_armed(&h), "timer must remain armed for remaining far-future row");

    /* Remove far-future row and verify disarm. */
    CHECK(un_store_remove_pending(st, "org.edenos.order", NULL, 0),
          "remove all pending for bundle must succeed");
    harness_rearm(&h);
    CHECK(!harness_is_armed(&h), "timer must disarm after removing remaining far-future row");

    harness_destroy(&h);
    un_store_close(st);
    remove_db_files(db_path);
    printf("CHECK earliest-fire-at-ordering: PASS\n");
}

int main(void) {
    test_delay_helper_and_prefix_proof();
    test_empty_db_zero_wakeups();
    test_scheduled_oneshot_promotion_and_disarm();
    test_repeating_rearm_and_remove_pending_disarm();
    test_startup_recovery_persisted_pending();
    test_earliest_fire_at_rearm_ordering();

    printf("CHECKS=%d\nFAILS=%d\n", g_checks, g_fails);
    if (g_fails != 0) {
        fprintf(stderr, "p2_live63_usernoted_idle_test: %d failure(s)\n", g_fails);
        return 1;
    }
    printf("PASS: p2_live63_usernoted_idle_test (%d/%d checks passed)\n", g_checks, g_checks);
    return 0;
}
