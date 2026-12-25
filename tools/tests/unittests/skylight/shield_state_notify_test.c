/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/*
 * shield_state_notify_test.c
 *
 * Host ASan/UBSan unit test for SkyLightServer lock-shield state publishing:
 *   1. Topic name contract in CARenderProto.h (CA_SHIELD_STATE_NOTIFY_NAME).
 *   2. Startup seed sets notifyd state to 0 silently (no post); if a shield
 *      is already active at startup, immediately publishes state 1 + post.
 *   3. Lock (0 -> 1) and unlock (1 -> 0) transitions strictly call
 *      notify_set_state BEFORE notify_post, with deduplication on repeats.
 *   4. Late client registering while locked observes state == 1 immediately
 *      via notify_get_state, then observes state == 0 after unlock (both in
 *      mock notifyd and against live host Darwin notifyd).
 *   5. Error recovery if notifyd fails temporarily.
 *
 * Build & run via:
 *   sh tools/fleet/verify-code.sh --asan \
 *      tools/tests/unittests/skylight/shield_state_notify_test.c
 */

#include <notify.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../../../../CoreServices/SkyLightServer/CARenderProto.h"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_fails = 0;

#define CHECK(cond, msg, ...)                                                                      \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: " msg "\n", __FILE__, __LINE__, ##__VA_ARGS__);         \
            g_fails++;                                                                             \
        } else {                                                                                   \
            printf("PASS: " msg "\n", ##__VA_ARGS__);                                              \
        }                                                                                          \
    } while (0)

typedef struct mock_shield_env {
    pthread_mutex_t wlock;
    pthread_mutex_t pub_lock;
    uint32_t shield_active; /* 0 = unlocked, 1 = locked */
    ca_focus_notify_state_t state;
    int token;

    int next_tok_id;
    int fail_ensure;
    int fail_set_state;
    int fail_post;

    uint64_t notifyd_state;
    uint64_t state_seen_at_last_post;
    uint32_t set_state_count;
    uint32_t post_count;
    uint32_t cancel_count;
} mock_shield_env_t;

static uint32_t mock_read_latest_shield(void *ctx) {
    mock_shield_env_t *e = (mock_shield_env_t *)ctx;
    pthread_mutex_lock(&e->wlock);
    uint32_t v = e->shield_active ? 1u : 0u;
    pthread_mutex_unlock(&e->wlock);
    return v;
}

static int mock_ensure_token(void *ctx, int *tok_io) {
    mock_shield_env_t *e = (mock_shield_env_t *)ctx;
    if (e->fail_ensure)
        return -1;
    *tok_io = ++e->next_tok_id;
    return 0;
}

static int mock_set_state(void *ctx, int tok, uint64_t val) {
    mock_shield_env_t *e = (mock_shield_env_t *)ctx;
    (void)tok;
    if (e->fail_set_state)
        return -1;
    e->notifyd_state = val;
    e->set_state_count++;
    return 0;
}

static int mock_post(void *ctx) {
    mock_shield_env_t *e = (mock_shield_env_t *)ctx;
    if (e->fail_post)
        return -1;
    e->state_seen_at_last_post = e->notifyd_state;
    e->post_count++;
    return 0;
}

static void mock_cancel_token(void *ctx, int tok) {
    mock_shield_env_t *e = (mock_shield_env_t *)ctx;
    (void)tok;
    e->cancel_count++;
}

static const ca_focus_notify_ops_t k_mock_ops = {
    .read_latest_wid = mock_read_latest_shield,
    .ensure_token = mock_ensure_token,
    .set_state = mock_set_state,
    .post = mock_post,
    .cancel_token = mock_cancel_token,
};

static void env_init(mock_shield_env_t *e) {
    memset(e, 0, sizeof(*e));
    pthread_mutex_init(&e->wlock, NULL);
    pthread_mutex_init(&e->pub_lock, NULL);
    e->token = NOTIFY_TOKEN_INVALID;
    e->notifyd_state = 99ULL;
    e->state_seen_at_last_post = 99ULL;
}

static void env_destroy(mock_shield_env_t *e) {
    pthread_mutex_destroy(&e->wlock);
    pthread_mutex_destroy(&e->pub_lock);
}

static void env_startup_seed(mock_shield_env_t *e) {
    int pub = 0;
    pthread_mutex_lock(&e->pub_lock);
    (void)ca_focus_notify_seed_zero(&e->state, &e->token, NOTIFY_TOKEN_INVALID, &k_mock_ops, e);
    pthread_mutex_lock(&e->wlock);
    pub = ca_focus_notify_should_publish(&e->state, e->shield_active ? 1u : 0u);
    pthread_mutex_unlock(&e->wlock);
    pthread_mutex_unlock(&e->pub_lock);
    if (pub) {
        pthread_mutex_lock(&e->pub_lock);
        (void)ca_focus_notify_sync(&e->state, &e->token, NOTIFY_TOKEN_INVALID, &k_mock_ops, e);
        pthread_mutex_unlock(&e->pub_lock);
    }
}

static void env_set_shield(mock_shield_env_t *e, uint32_t locked) {
    pthread_mutex_lock(&e->wlock);
    e->shield_active = locked ? 1u : 0u;
    int pub = ca_focus_notify_should_publish(&e->state, e->shield_active);
    pthread_mutex_unlock(&e->wlock);
    if (pub) {
        pthread_mutex_lock(&e->pub_lock);
        (void)ca_focus_notify_sync(&e->state, &e->token, NOTIFY_TOKEN_INVALID, &k_mock_ops, e);
        pthread_mutex_unlock(&e->pub_lock);
    }
}

static void test_topic_contract(void) {
    CHECK(strcmp(CA_SHIELD_STATE_NOTIFY_NAME, "org.edenos.skylight.shieldStateChanged") == 0,
          "CA_SHIELD_STATE_NOTIFY_NAME == org.edenos.skylight.shieldStateChanged");
    CHECK(strcmp(CA_SHIELD_STATE_NOTIFY_NAME, "org.edenos.loginwindow.lockScreen") != 0,
          "shield-state topic is distinct from lockScreen request topic");
}

static void test_startup_lock_unlock_and_late_client(void) {
    mock_shield_env_t env;
    env_init(&env);

    /* Startup unlocked: sets state 0 without posting. */
    env_startup_seed(&env);
    CHECK(env.notifyd_state == 0ULL && env.set_state_count == 1u && env.post_count == 0u,
          "startup seed sets state=0 once without spurious post");

    /* Redundant unlocked update does not post. */
    env_set_shield(&env, 0u);
    CHECK(env.post_count == 0u && env.set_state_count == 1u,
          "redundant unlocked state deduplicated");

    /* Lock (0 -> 1): sets state 1 BEFORE posting. */
    env_set_shield(&env, 1u);
    CHECK(env.notifyd_state == 1ULL && env.state_seen_at_last_post == 1ULL &&
              env.post_count == 1u && env.set_state_count == 2u,
          "lock transition sets state=1 before posting");

    /* Duplicate lock does not repost. */
    env_set_shield(&env, 1u);
    CHECK(env.post_count == 1u, "duplicate lock transition deduplicated");

    /* Client registering while locked reads current state == 1 immediately. */
    uint64_t late_client_state = env.notifyd_state;
    CHECK(late_client_state == 1ULL, "late client registering while locked sees state=1");

    /* Unlock (1 -> 0): sets state 0 BEFORE posting. */
    env_set_shield(&env, 0u);
    CHECK(env.notifyd_state == 0ULL && env.state_seen_at_last_post == 0ULL &&
              env.post_count == 2u && env.set_state_count == 3u,
          "unlock transition sets state=0 before posting");

    /* Already-locked startup case: seeds 0, detects locked=1, publishes 1 + post. */
    mock_shield_env_t locked_boot;
    env_init(&locked_boot);
    locked_boot.shield_active = 1u;
    env_startup_seed(&locked_boot);
    CHECK(locked_boot.notifyd_state == 1ULL && locked_boot.state_seen_at_last_post == 1ULL &&
              locked_boot.post_count == 1u,
          "startup with shield already active immediately publishes state=1");

    env_destroy(&locked_boot);
    env_destroy(&env);
}

static void test_error_recovery(void) {
    mock_shield_env_t env;
    env_init(&env);

    env.fail_ensure = 1;
    env_startup_seed(&env);
    CHECK(env.token == NOTIFY_TOKEN_INVALID && env.post_count == 0u,
          "startup seed failure leaves token invalid and state uncommitted");

    env.fail_ensure = 0;
    env_set_shield(&env, 1u);
    CHECK(env.notifyd_state == 1ULL && env.post_count == 1u,
          "subsequent lock recovers and publishes state=1");

    env.fail_post = 1;
    env_set_shield(&env, 0u);
    CHECK(env.token == NOTIFY_TOKEN_INVALID && env.cancel_count == 1u,
          "post failure cancels token and resets dedup state");

    env.fail_post = 0;
    env_set_shield(&env, 0u);
    CHECK(env.notifyd_state == 0ULL && env.post_count == 2u,
          "retry after post failure publishes unlock state=0");

    env_destroy(&env);
}

/* Live host Darwin notifyd round-trip: startup seed (0), lock (1 + post),
 * late client registering while locked observes state == 1, unlock (0 + post)
 * notifies both early and late clients and sets state == 0. */
typedef struct real_notify_ctx {
    const char *topic;
    uint32_t shield_active;
} real_notify_ctx_t;

static uint32_t real_read_latest(void *ctx) {
    return ((real_notify_ctx_t *)ctx)->shield_active ? 1u : 0u;
}

static int real_ensure_token(void *ctx, int *tok_io) {
    real_notify_ctx_t *r = (real_notify_ctx_t *)ctx;
    int tok = NOTIFY_TOKEN_INVALID;
    if (notify_register_check(r->topic, &tok) != NOTIFY_STATUS_OK || tok == NOTIFY_TOKEN_INVALID)
        return -1;
    *tok_io = tok;
    return 0;
}

static int real_set_state(void *ctx, int tok, uint64_t val) {
    (void)ctx;
    return (notify_set_state(tok, val) == NOTIFY_STATUS_OK) ? 0 : -1;
}

static int real_post(void *ctx) {
    real_notify_ctx_t *r = (real_notify_ctx_t *)ctx;
    return (notify_post(r->topic) == NOTIFY_STATUS_OK) ? 0 : -1;
}

static void real_cancel(void *ctx, int tok) {
    (void)ctx;
    (void)notify_cancel(tok);
}

static const ca_focus_notify_ops_t k_real_ops = {
    .read_latest_wid = real_read_latest,
    .ensure_token = real_ensure_token,
    .set_state = real_set_state,
    .post = real_post,
    .cancel_token = real_cancel,
};

static int wait_for_notify_state(int tok, uint64_t expected, int timeout_ms, uint64_t *out_val) {
    for (int i = 0; i < timeout_ms; i++) {
        int changed = 0;
        if (notify_check(tok, &changed) == NOTIFY_STATUS_OK && changed) {
            uint64_t v = 99ULL;
            if (notify_get_state(tok, &v) == NOTIFY_STATUS_OK) {
                *out_val = v;
                if (v == expected)
                    return 0;
            }
        }
        usleep(1000);
    }
    return -1;
}

static void test_live_darwin_notifyd(void) {
    char topic[128];
    snprintf(topic, sizeof(topic), "org.edenos.skylight.test.shieldState.%d", (int)getpid());

    real_notify_ctx_t rctx = {.topic = topic, .shield_active = 0u};
    ca_focus_notify_state_t st;
    memset(&st, 0, sizeof(st));
    int pub_tok = NOTIFY_TOKEN_INVALID;

    if (ca_focus_notify_seed_zero(&st, &pub_tok, NOTIFY_TOKEN_INVALID, &k_real_ops, &rctx) != 0) {
        printf("SKIP: host notifyd unreachable in this environment\n");
        return;
    }

    int early_tok = NOTIFY_TOKEN_INVALID;
    CHECK(notify_register_check(topic, &early_tok) == NOTIFY_STATUS_OK &&
              early_tok != NOTIFY_TOKEN_INVALID,
          "live notifyd: early client registered");

    int changed = 0;
    uint64_t val = 99ULL;
    CHECK(notify_check(early_tok, &changed) == NOTIFY_STATUS_OK &&
              notify_get_state(early_tok, &val) == NOTIFY_STATUS_OK && val == 0ULL,
          "live notifyd: startup seeded state is 0 (got %llu)", (unsigned long long)val);

    /* Lock: state 0 -> 1 + post */
    rctx.shield_active = 1u;
    CHECK(ca_focus_notify_sync(&st, &pub_tok, NOTIFY_TOKEN_INVALID, &k_real_ops, &rctx) == 0,
          "live notifyd: lock sync succeeded");

    val = 99ULL;
    CHECK(wait_for_notify_state(early_tok, 1ULL, 200, &val) == 0 && val == 1ULL,
          "live notifyd: early client sees lock post + state=1 (val=%llu)",
          (unsigned long long)val);

    /* Late client registers WHILE locked and immediately queries state (no post needed) */
    int late_tok = NOTIFY_TOKEN_INVALID;
    CHECK(notify_register_check(topic, &late_tok) == NOTIFY_STATUS_OK &&
              late_tok != NOTIFY_TOKEN_INVALID,
          "live notifyd: late client registered while locked");

    uint64_t late_val = 99ULL;
    int late_changed = 0;
    CHECK(notify_check(late_tok, &late_changed) == NOTIFY_STATUS_OK &&
              notify_get_state(late_tok, &late_val) == NOTIFY_STATUS_OK && late_val == 1ULL,
          "live notifyd: late client registering while locked sees state=1 (val=%llu)",
          (unsigned long long)late_val);

    /* Unlock: state 1 -> 0 + post */
    rctx.shield_active = 0u;
    CHECK(ca_focus_notify_sync(&st, &pub_tok, NOTIFY_TOKEN_INVALID, &k_real_ops, &rctx) == 0,
          "live notifyd: unlock sync succeeded");

    val = 99ULL;
    CHECK(wait_for_notify_state(early_tok, 0ULL, 200, &val) == 0 && val == 0ULL,
          "live notifyd: early client sees unlock post + state=0 (val=%llu)",
          (unsigned long long)val);

    late_val = 99ULL;
    CHECK(wait_for_notify_state(late_tok, 0ULL, 200, &late_val) == 0 && late_val == 0ULL,
          "live notifyd: late client sees unlock post + state=0 (val=%llu)",
          (unsigned long long)late_val);

    (void)notify_cancel(late_tok);
    (void)notify_cancel(early_tok);
    (void)notify_cancel(pub_tok);
}

int main(void) {
    test_topic_contract();
    test_startup_lock_unlock_and_late_client();
    test_error_recovery();
    test_live_darwin_notifyd();
    printf("SHIELD_STATE_NOTIFY_TEST FAILS=%d\n", g_fails);
    return g_fails ? 1 : 0;
}
