/*
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Host-differential & concurrency test suite for EdenOS /usr/sbin/distnoted.
 *
 * Verifies:
 *   1. Exact & wildcard (name=NULL, object=NULL) subscription matching.
 *   2. All 4 CFNotificationSuspensionBehavior modes:
 *      Drop, Coalesce (latest-wins per (name, object)), Hold (FIFO), DeliverImmediately.
 *   3. DN_POST_DELIVER_IMMEDIATELY override during suspension.
 *   4. Re-entrant delivery callback (broker lock not held during callback).
 *   5. Peer disconnect cleanup & queue/userinfo bounds enforcement.
 *   6. 8-thread concurrent post/subscribe/suspend/resume stress test.
 */

#include "broker.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, fmt, ...)                                                 \
    do {                                                                      \
        if (cond) {                                                           \
            g_pass++;                                                         \
        } else {                                                              \
            g_fail++;                                                         \
            fprintf(stderr, "FAIL [%s:%d]: " fmt "\n", __func__, __LINE__,    \
                    ##__VA_ARGS__);                                           \
        }                                                                     \
    } while (0)

typedef struct {
    uint64_t peer_id;
    uint64_t token;
    char name[64];
    char object[64];
    char payload[64];
} rec_event_t;

typedef struct {
    pthread_mutex_t mu;
    rec_event_t events[128];
    size_t count;
    atomic_int total_count;
    dn_broker_t *reentrant_broker;
    bool trigger_reentrant;
} recorder_t;

static void record_cb(const dn_delivery_t *del, void *ctx) {
    recorder_t *r = (recorder_t *)ctx;
    atomic_fetch_add(&r->total_count, 1);

    if (r->trigger_reentrant && r->reentrant_broker) {
        r->trigger_reentrant = false;
        /* Must NOT deadlock because broker releases mutex before invoking callback */
        uint64_t tok = 0u;
        dn_broker_add_observer(r->reentrant_broker, 999u, "reentrant.test",
                               NULL, DN_SUSPEND_DROP, &tok);
    }

    pthread_mutex_lock(&r->mu);
    if (r->count < 128u) {
        rec_event_t *e = &r->events[r->count++];
        memset(e, 0, sizeof(*e));
        e->peer_id = del->peer_id;
        e->token = del->token;
        snprintf(e->name, sizeof(e->name), "%s", del->name ? del->name : "");
        snprintf(e->object, sizeof(e->object), "%s", del->object ? del->object : "");
        if (del->userinfo && del->userinfo_len > 0u) {
            size_t n = del->userinfo_len < sizeof(e->payload) - 1u
                           ? del->userinfo_len
                           : sizeof(e->payload) - 1u;
            memcpy(e->payload, del->userinfo, n);
            e->payload[n] = '\0';
        }
    }
    pthread_mutex_unlock(&r->mu);
}

static void recorder_init(recorder_t *r) {
    memset(r, 0, sizeof(*r));
    pthread_mutex_init(&r->mu, NULL);
    atomic_init(&r->total_count, 0);
}

static void recorder_reset(recorder_t *r) {
    pthread_mutex_lock(&r->mu);
    r->count = 0u;
    atomic_store(&r->total_count, 0);
    pthread_mutex_unlock(&r->mu);
}

static void recorder_destroy(recorder_t *r) {
    pthread_mutex_destroy(&r->mu);
}

/* =========================================================================
 * 1. Exact & Wildcard Matching + Re-entrant Callback Safety
 * ========================================================================= */

static void test_matching_and_reentrancy(void) {
    recorder_t rec;
    recorder_init(&rec);
    dn_broker_config_t cfg = {0, 0, record_cb, &rec};
    dn_broker_t *b = dn_broker_create(&cfg);
    CHECK(b != NULL, "dn_broker_create");
    rec.reentrant_broker = b;

    uint64_t t_exact = 0, t_any_obj = 0, t_any_name = 0, t_wild = 0;
    CHECK(dn_broker_add_observer(b, 1u, "AppleInterfaceThemeChangedNotification",
                                 "com.apple.hitoolbox", DN_SUSPEND_COALESCE,
                                 &t_exact) == DN_OK,
          "add exact observer");
    CHECK(dn_broker_add_observer(b, 2u, "AppleInterfaceThemeChangedNotification",
                                 NULL, DN_SUSPEND_COALESCE, &t_any_obj) == DN_OK,
          "add name-only observer");
    CHECK(dn_broker_add_observer(b, 3u, NULL, "com.apple.hitoolbox",
                                 DN_SUSPEND_COALESCE, &t_any_name) == DN_OK,
          "add object-only observer");
    CHECK(dn_broker_add_observer(b, 4u, NULL, NULL, DN_SUSPEND_COALESCE,
                                 &t_wild) == DN_OK,
          "add full-wildcard observer");

    rec.trigger_reentrant = true;
    uint32_t deliv = 0, queued = 0;
    const char *ui = "dark=1";
    CHECK(dn_broker_post(b, "AppleInterfaceThemeChangedNotification",
                         "com.apple.hitoolbox", (const uint8_t *)ui,
                         strlen(ui), 0u, &deliv, &queued) == DN_OK &&
              deliv == 4u && queued == 0u,
          "all 4 observers matched (deliv=%u)", deliv);
    CHECK(dn_broker_observer_count(b) == 5u,
          "re-entrant observer registered cleanly without deadlock");

    /* Post with different object: only t_any_obj and t_wild should match */
    recorder_reset(&rec);
    CHECK(dn_broker_post(b, "AppleInterfaceThemeChangedNotification",
                         "other.obj", NULL, 0u, 0u, &deliv, &queued) == DN_OK &&
              deliv == 2u,
          "different object matched 2 observers (deliv=%u)", deliv);

    /* Remove by token & by matching */
    CHECK(dn_broker_remove_observer(b, 1u, t_exact) == DN_OK, "remove exact");
    CHECK(dn_broker_remove_observer(b, 1u, t_exact) == DN_ERR_NOT_FOUND,
          "double remove returns NOT_FOUND");
    CHECK(dn_broker_remove_matching(b, 2u, "AppleInterfaceThemeChangedNotification",
                                    NULL) == 1u,
          "remove_matching removed 1");

    dn_broker_destroy(b);
    recorder_destroy(&rec);
}

/* =========================================================================
 * 2. All 4 Suspension Policies: Drop, Coalesce, Hold, DeliverImmediately
 * ========================================================================= */

static void test_suspension_policies(void) {
    recorder_t rec;
    recorder_init(&rec);
    dn_broker_config_t cfg = {0, 0, record_cb, &rec};
    dn_broker_t *b = dn_broker_create(&cfg);

    uint64_t t_drop = 0, t_coal = 0, t_hold = 0, t_imm = 0;
    dn_broker_add_observer(b, 10u, "com.eden.evt", NULL, DN_SUSPEND_DROP, &t_drop);
    dn_broker_add_observer(b, 11u, "com.eden.evt", NULL, DN_SUSPEND_COALESCE, &t_coal);
    dn_broker_add_observer(b, 12u, "com.eden.evt", NULL, DN_SUSPEND_HOLD, &t_hold);
    dn_broker_add_observer(b, 13u, "com.eden.evt", NULL,
                           DN_SUSPEND_DELIVER_IMMEDIATELY, &t_imm);

    /* Suspend all 4 peers */
    for (uint64_t p = 10u; p <= 13u; p++) {
        CHECK(dn_broker_set_suspended(b, p, true) == DN_OK, "suspend peer %llu",
              (unsigned long long)p);
    }

    /* Post 3 times with payloads v1, v2, v3 */
    const char *vals[3] = {"v1", "v2", "v3"};
    for (int i = 0; i < 3; i++) {
        uint32_t deliv = 0, queued = 0;
        CHECK(dn_broker_post(b, "com.eden.evt", "objA",
                             (const uint8_t *)vals[i], 2u, 0u, &deliv,
                             &queued) == DN_OK &&
                  deliv == 1u && queued == 2u,
              "suspended post %d -> deliv=%u queued=%u", i, deliv, queued);
    }

    /* Peer 13 (DeliverImmediately) received all 3 immediately */
    CHECK(rec.count == 3u && rec.events[0].peer_id == 13u &&
              strcmp(rec.events[2].payload, "v3") == 0,
          "DeliverImmediately peer received all 3 immediately");

    /* Queue depths: Drop=0, Coalesce=1, Hold=3 */
    CHECK(dn_broker_queued_count(b, 10u) == 0u, "Drop queued == 0");
    CHECK(dn_broker_queued_count(b, 11u) == 1u, "Coalesce queued == 1");
    CHECK(dn_broker_queued_count(b, 12u) == 3u, "Hold queued == 3");

    /* DN_POST_DELIVER_IMMEDIATELY overrides Drop/Coalesce/Hold while suspended */
    recorder_reset(&rec);
    uint32_t deliv = 0, queued = 0;
    CHECK(dn_broker_post(b, "com.eden.evt", "objA", (const uint8_t *)"urgent",
                         6u, DN_POST_DELIVER_IMMEDIATELY, &deliv, &queued) == DN_OK &&
              deliv == 4u && queued == 0u,
          "DN_POST_DELIVER_IMMEDIATELY bypasses suspension for all 4 peers");

    /* Resume Coalesce peer -> receives ONLY latest ("v3") */
    recorder_reset(&rec);
    CHECK(dn_broker_set_suspended(b, 11u, false) == DN_OK && rec.count == 1u &&
              strcmp(rec.events[0].payload, "v3") == 0 &&
              dn_broker_queued_count(b, 11u) == 0u,
          "Coalesce peer flushes single latest payload v3");

    /* Resume Hold peer -> receives v1, v2, v3 in exact FIFO order */
    recorder_reset(&rec);
    CHECK(dn_broker_set_suspended(b, 12u, false) == DN_OK && rec.count == 3u &&
              strcmp(rec.events[0].payload, "v1") == 0 &&
              strcmp(rec.events[1].payload, "v2") == 0 &&
              strcmp(rec.events[2].payload, "v3") == 0,
          "Hold peer flushes v1, v2, v3 in exact FIFO order");

    /* Resume Drop peer -> receives nothing */
    recorder_reset(&rec);
    CHECK(dn_broker_set_suspended(b, 10u, false) == DN_OK && rec.count == 0u,
          "Drop peer flushes 0 notifications on resume");

    dn_broker_destroy(b);
    recorder_destroy(&rec);
}

/* =========================================================================
 * 3. Disconnect Cleanup & Limits
 * ========================================================================= */

static void test_disconnect_and_limits(void) {
    recorder_t rec;
    recorder_init(&rec);
    dn_broker_config_t cfg = {2u, 16u, record_cb, &rec};
    dn_broker_t *b = dn_broker_create(&cfg);

    uint64_t tok = 0;
    dn_broker_add_observer(b, 50u, "com.eden.lim", NULL, DN_SUSPEND_HOLD, &tok);
    dn_broker_set_suspended(b, 50u, true);

    /* Oversized userinfo rejected */
    uint8_t big[32];
    memset(big, 'X', sizeof(big));
    CHECK(dn_broker_post(b, "com.eden.lim", NULL, big, sizeof(big), 0u, NULL,
                         NULL) == DN_ERR_LIMIT_EXCEEDED,
          "oversized userinfo rejected");

    /* Queue capped at max_queue_per_peer (2) */
    for (int i = 0; i < 5; i++) {
        dn_broker_post(b, "com.eden.lim", NULL, (const uint8_t *)"ok", 2u, 0u,
                       NULL, NULL);
    }
    CHECK(dn_broker_queued_count(b, 50u) == 2u, "per-peer queue capped at 2");

    /* Disconnect reclaims observer and queue */
    dn_broker_peer_disconnected(b, 50u);
    CHECK(dn_broker_observer_count(b) == 0u && dn_broker_queued_count(b, 50u) == 0u,
          "peer_disconnected reclaims observers and queued messages");

    dn_broker_destroy(b);
    recorder_destroy(&rec);
}

/* =========================================================================
 * 4. 8-Thread Concurrency Stress Test
 * ========================================================================= */

typedef struct {
    dn_broker_t *broker;
    uint64_t peer_id;
} stress_t;

static void *stress_worker(void *arg) {
    stress_t *st = (stress_t *)arg;
    uint64_t tok = 0;
    dn_broker_add_observer(st->broker, st->peer_id, "com.eden.stress", NULL,
                           (st->peer_id & 1u) ? DN_SUSPEND_COALESCE
                                              : DN_SUSPEND_HOLD,
                           &tok);
    for (int i = 0; i < 50; i++) {
        if ((i % 7) == 0) dn_broker_set_suspended(st->broker, st->peer_id, true);
        dn_broker_post(st->broker, "com.eden.stress", "obj",
                       (const uint8_t *)"ping", 4u, 0u, NULL, NULL);
        if ((i % 7) == 3) dn_broker_set_suspended(st->broker, st->peer_id, false);
    }
    dn_broker_set_suspended(st->broker, st->peer_id, false);
    dn_broker_peer_disconnected(st->broker, st->peer_id);
    return NULL;
}

static void test_concurrency_stress(void) {
    recorder_t rec;
    recorder_init(&rec);
    dn_broker_config_t cfg = {0, 0, record_cb, &rec};
    dn_broker_t *b = dn_broker_create(&cfg);

    pthread_t th[8];
    stress_t args[8];
    for (int i = 0; i < 8; i++) {
        args[i].broker = b;
        args[i].peer_id = (uint64_t)(i + 1);
        pthread_create(&th[i], NULL, stress_worker, &args[i]);
    }
    for (int i = 0; i < 8; i++) {
        pthread_join(th[i], NULL);
    }

    CHECK(dn_broker_observer_count(b) == 0u && atomic_load(&rec.total_count) > 0,
          "8-thread stress test completed cleanly (deliveries=%d)",
          atomic_load(&rec.total_count));

    dn_broker_destroy(b);
    recorder_destroy(&rec);
}

int main(void) {
    printf("=== EdenOS Clean-Room distnoted Host-Differential Test Suite ===\n");
    test_matching_and_reentrancy();
    test_suspension_policies();
    test_disconnect_and_limits();
    test_concurrency_stress();

    printf("RESULT: %d PASS, %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
