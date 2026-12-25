/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockOverlayBridge.h"

#include <assert.h>
#include <notify.h>
#include <stdio.h>
#include <string.h>

#define MAX_SUBS 8

typedef struct mock_sub {
    int in_use;
    int token;
    char topic[128];
    dispatch_queue_t queue;
    HSUIOverlayNotifyHandler handler;
    void *handler_ctx;
} mock_sub_t;

typedef struct mock_topic_state {
    char topic[128];
    uint64_t state;
    int used;
} mock_topic_state_t;

typedef struct mock_transport {
    int next_token;
    mock_sub_t subs[MAX_SUBS];
    mock_topic_state_t states[MAX_SUBS];
    pid_t pid;

    int acquire_calls;
    uint32_t last_acquire_wid;
    uint32_t last_acquire_flags;

    int release_calls;
    uint32_t last_release_wid;
    int active_grab_count;
} mock_transport_t;

static mock_topic_state_t *mock_find_or_add_topic(mock_transport_t *mt, const char *topic) {
    for (int i = 0; i < MAX_SUBS; i++) {
        if (mt->states[i].used && strcmp(mt->states[i].topic, topic) == 0)
            return &mt->states[i];
    }
    for (int i = 0; i < MAX_SUBS; i++) {
        if (!mt->states[i].used) {
            mt->states[i].used = 1;
            snprintf(mt->states[i].topic, sizeof(mt->states[i].topic), "%s", topic);
            mt->states[i].state = 0;
            return &mt->states[i];
        }
    }
    return NULL;
}

static mock_sub_t *mock_find_sub(mock_transport_t *mt, int token) {
    for (int i = 0; i < MAX_SUBS; i++) {
        if (mt->subs[i].in_use && mt->subs[i].token == token)
            return &mt->subs[i];
    }
    return NULL;
}

static uint32_t mock_register_dispatch(void *ctx, const char *topic, int *out_token,
                                       dispatch_queue_t queue, HSUIOverlayNotifyHandler handler,
                                       void *handler_ctx) {
    mock_transport_t *mt = (mock_transport_t *)ctx;
    if (!mt || !topic || !out_token || !queue || !handler)
        return NOTIFY_STATUS_INVALID_NAME;
    (void)mock_find_or_add_topic(mt, topic);
    for (int i = 0; i < MAX_SUBS; i++) {
        if (!mt->subs[i].in_use) {
            mt->subs[i].in_use = 1;
            mt->subs[i].token = ++mt->next_token;
            snprintf(mt->subs[i].topic, sizeof(mt->subs[i].topic), "%s", topic);
            mt->subs[i].queue = queue;
            mt->subs[i].handler = handler;
            mt->subs[i].handler_ctx = handler_ctx;
            *out_token = mt->subs[i].token;
            return NOTIFY_STATUS_OK;
        }
    }
    return NOTIFY_STATUS_FAILED;
}

static uint32_t mock_cancel_token(void *ctx, int token) {
    mock_transport_t *mt = (mock_transport_t *)ctx;
    mock_sub_t *s = mock_find_sub(mt, token);
    if (s)
        s->in_use = 0;
    return NOTIFY_STATUS_OK;
}

static uint32_t mock_set_state(void *ctx, int token, uint64_t state) {
    mock_transport_t *mt = (mock_transport_t *)ctx;
    mock_sub_t *s = mock_find_sub(mt, token);
    if (!s)
        return NOTIFY_STATUS_INVALID_TOKEN;
    mock_topic_state_t *ts = mock_find_or_add_topic(mt, s->topic);
    if (!ts)
        return NOTIFY_STATUS_FAILED;
    ts->state = state;
    return NOTIFY_STATUS_OK;
}

static uint32_t mock_get_state(void *ctx, int token, uint64_t *out_state) {
    mock_transport_t *mt = (mock_transport_t *)ctx;
    mock_sub_t *s = mock_find_sub(mt, token);
    if (!s || !out_state)
        return NOTIFY_STATUS_INVALID_TOKEN;
    mock_topic_state_t *ts = mock_find_or_add_topic(mt, s->topic);
    *out_state = ts ? ts->state : 0u;
    return NOTIFY_STATUS_OK;
}

static uint32_t mock_post_topic(void *ctx, const char *topic) {
    mock_transport_t *mt = (mock_transport_t *)ctx;
    if (!mt || !topic)
        return NOTIFY_STATUS_INVALID_NAME;
    for (int i = 0; i < MAX_SUBS; i++) {
        if (mt->subs[i].in_use && strcmp(mt->subs[i].topic, topic) == 0) {
            mt->subs[i].handler(mt->subs[i].token, mt->subs[i].handler_ctx);
        }
    }
    return NOTIFY_STATUS_OK;
}

static pid_t mock_get_pid(void *ctx) {
    return ((mock_transport_t *)ctx)->pid;
}

static bool mock_acquire_grab(void *ctx, uint32_t wid, uint32_t flags) {
    mock_transport_t *mt = (mock_transport_t *)ctx;
    mt->acquire_calls++;
    mt->last_acquire_wid = wid;
    mt->last_acquire_flags = flags;
    mt->active_grab_count++;
    return true;
}

static void mock_release_grab(void *ctx, uint32_t wid) {
    mock_transport_t *mt = (mock_transport_t *)ctx;
    mt->release_calls++;
    mt->last_release_wid = wid;
    if (mt->active_grab_count > 0)
        mt->active_grab_count--;
}

static void mock_set_and_post(mock_transport_t *mt, const char *topic, uint64_t state) {
    mock_topic_state_t *ts = mock_find_or_add_topic(mt, topic);
    assert(ts != NULL);
    ts->state = state;
    (void)mock_post_topic(mt, topic);
}

static HSUIOverlayTransport make_vtable(mock_transport_t *mt) {
    HSUIOverlayTransport t;
    memset(&t, 0, sizeof(t));
    t.context = mt;
    t.registerDispatch = mock_register_dispatch;
    t.cancelToken = mock_cancel_token;
    t.setState = mock_set_state;
    t.getState = mock_get_state;
    t.postTopic = mock_post_topic;
    t.getPid = mock_get_pid;
    t.acquireInputGrab = mock_acquire_grab;
    t.releaseInputGrab = mock_release_grab;
    return t;
}

typedef struct bridge_obs {
    int dismiss_count;
    dock_overlay_kind_t last_kind;
    HSUIOverlayDismissReason last_reason;
    uint64_t last_tag;

    int lock_events;
    bool last_locked;
} bridge_obs_t;

static void obs_on_dismiss(dock_overlay_kind_t kind, HSUIOverlayDismissReason reason, uint64_t tag,
                           void *ctx) {
    bridge_obs_t *o = (bridge_obs_t *)ctx;
    o->dismiss_count++;
    o->last_kind = kind;
    o->last_reason = reason;
    o->last_tag = tag;
}

static void obs_on_lock(bool locked, void *ctx) {
    bridge_obs_t *o = (bridge_obs_t *)ctx;
    o->lock_events++;
    o->last_locked = locked;
}

static const char *kOverlayTopic = "org.edenos.harmony.overlayOpened";
static const char *kShieldTopic = "org.edenos.skylight.shieldState";
static const char *kGrabDismissTopic = "org.edenos.skylight.inputGrabDismissed";

static void drain_queue(dispatch_queue_t q) {
    dispatch_sync(q, ^{
                  });
}

static void test_ctx_open_tag_guard_and_manual_close(void) {
    dispatch_queue_t q = dispatch_queue_create("dock.overlay.test.1", DISPATCH_QUEUE_SERIAL);
    mock_transport_t mt;
    memset(&mt, 0, sizeof(mt));
    mt.pid = 4242;
    HSUIOverlayTransport vt = make_vtable(&mt);
    bridge_obs_t obs;
    memset(&obs, 0, sizeof(obs));

    dock_overlay_bridge_t *b = dock_overlay_bridge_create(
        q, &vt, kOverlayTopic, kShieldTopic, kGrabDismissTopic, obs_on_dismiss, obs_on_lock, &obs);
    assert(b != NULL);
    assert(!dock_overlay_bridge_is_locked(b));
    assert(dock_overlay_bridge_active_kind(b) == DOCK_OVERLAY_NONE);

    CGRect r = CGRectMake(100, 600, 180, 120);
    assert(dock_overlay_bridge_open(b, DOCK_OVERLAY_CTX, r, 701u, 11u));
    assert(dock_overlay_bridge_active_kind(b) == DOCK_OVERLAY_CTX);
    assert(mt.acquire_calls == 1);
    assert(mt.last_acquire_wid == 701u);
    assert(mt.last_acquire_flags == HSUI_INPUT_GRAB_WINDOW_ONLY);
    assert(mt.active_grab_count == 1);

    /* Mismatched kind or stale tag must NOT dismiss the active overlay. */
    assert(!dock_overlay_bridge_close(b, DOCK_OVERLAY_STACK, 11u));
    assert(!dock_overlay_bridge_close(b, DOCK_OVERLAY_CTX, 10u));
    assert(dock_overlay_bridge_active_kind(b) == DOCK_OVERLAY_CTX);
    assert(mt.release_calls == 0);

    /* Matching kind + tag dismisses and releases the grab. */
    assert(dock_overlay_bridge_close(b, DOCK_OVERLAY_CTX, 11u));
    assert(dock_overlay_bridge_active_kind(b) == DOCK_OVERLAY_NONE);
    assert(mt.release_calls == 1);
    assert(mt.last_release_wid == 701u);
    assert(mt.active_grab_count == 0);
    assert(obs.dismiss_count == 1);
    assert(obs.last_kind == DOCK_OVERLAY_CTX);
    assert(obs.last_reason == HSUI_OVERLAY_DISMISS_MANUAL);
    assert(obs.last_tag == 11u);

    dock_overlay_bridge_destroy(b);
    drain_queue(q);
    dispatch_release(q);
    printf("PASS test_ctx_open_tag_guard_and_manual_close\n");
}

static void test_swap_ctx_to_stack_and_outside_click_dismiss(void) {
    dispatch_queue_t q = dispatch_queue_create("dock.overlay.test.2", DISPATCH_QUEUE_SERIAL);
    mock_transport_t mt;
    memset(&mt, 0, sizeof(mt));
    mt.pid = 4242;
    HSUIOverlayTransport vt = make_vtable(&mt);
    bridge_obs_t obs;
    memset(&obs, 0, sizeof(obs));

    dock_overlay_bridge_t *b = dock_overlay_bridge_create(
        q, &vt, kOverlayTopic, kShieldTopic, kGrabDismissTopic, obs_on_dismiss, obs_on_lock, &obs);
    assert(b != NULL);

    /* Open context menu, then swap to stack popover. */
    assert(dock_overlay_bridge_open(b, DOCK_OVERLAY_CTX, CGRectMake(50, 500, 180, 100), 801u, 1u));
    assert(
        dock_overlay_bridge_open(b, DOCK_OVERLAY_STACK, CGRectMake(300, 420, 320, 260), 802u, 2u));

    /* Old ctx dismissed locally and its grab released; stack holds new grab. */
    assert(obs.dismiss_count == 1);
    assert(obs.last_kind == DOCK_OVERLAY_CTX);
    assert(obs.last_reason == HSUI_OVERLAY_DISMISS_REPLACED_LOCAL);
    assert(obs.last_tag == 1u);
    assert(mt.release_calls == 1);
    assert(mt.last_release_wid == 801u);
    assert(mt.acquire_calls == 2);
    assert(mt.last_acquire_wid == 802u);
    assert(mt.last_acquire_flags == HSUI_INPUT_GRAB_WINDOW_ONLY);
    assert(dock_overlay_bridge_active_kind(b) == DOCK_OVERLAY_STACK);

    /* Unrelated window's grab dismissal must be ignored. */
    uint64_t unrelated = ((uint64_t)HSUI_GRAB_DISMISS_OUTSIDE_CLICK << 32) | 999u;
    mock_set_and_post(&mt, kGrabDismissTopic, unrelated);
    assert(obs.dismiss_count == 1);
    assert(dock_overlay_bridge_active_kind(b) == DOCK_OVERLAY_STACK);

    /* Compositor outside-click dismissal on stack wid dismisses stack without
     * calling releaseInputGrab again (server already released it). */
    uint64_t outside = ((uint64_t)HSUI_GRAB_DISMISS_OUTSIDE_CLICK << 32) | 802u;
    mock_set_and_post(&mt, kGrabDismissTopic, outside);
    assert(obs.dismiss_count == 2);
    assert(obs.last_kind == DOCK_OVERLAY_STACK);
    assert(obs.last_reason == HSUI_OVERLAY_DISMISS_OUTSIDE_CLICK);
    assert(obs.last_tag == 2u);
    assert(dock_overlay_bridge_active_kind(b) == DOCK_OVERLAY_NONE);
    assert(mt.release_calls == 1);

    dock_overlay_bridge_destroy(b);
    drain_queue(q);
    dispatch_release(q);
    printf("PASS test_swap_ctx_to_stack_and_outside_click_dismiss\n");
}

static void test_lock_screen_remote_overlay_escape_and_shutdown(void) {
    dispatch_queue_t q = dispatch_queue_create("dock.overlay.test.3", DISPATCH_QUEUE_SERIAL);
    mock_transport_t mt;
    memset(&mt, 0, sizeof(mt));
    mt.pid = 4242;
    HSUIOverlayTransport vt = make_vtable(&mt);
    bridge_obs_t obs;
    memset(&obs, 0, sizeof(obs));

    dock_overlay_bridge_t *b = dock_overlay_bridge_create(
        q, &vt, kOverlayTopic, kShieldTopic, kGrabDismissTopic, obs_on_dismiss, obs_on_lock, &obs);
    assert(b != NULL);

    /* Open stack, then lock screen: dismisses stack, releases grab, blocks opens. */
    assert(
        dock_overlay_bridge_open(b, DOCK_OVERLAY_STACK, CGRectMake(200, 400, 300, 200), 901u, 3u));
    mock_set_and_post(&mt, kShieldTopic, 1u);
    assert(dock_overlay_bridge_is_locked(b));
    assert(obs.lock_events == 1 && obs.last_locked == true);
    assert(obs.dismiss_count == 1);
    assert(obs.last_kind == DOCK_OVERLAY_STACK);
    assert(obs.last_reason == HSUI_OVERLAY_DISMISS_LOCKED);
    assert(obs.last_tag == 3u);
    assert(mt.release_calls == 1 && mt.last_release_wid == 901u);

    /* Opening while locked must fail cleanly without acquiring a grab. */
    assert(!dock_overlay_bridge_open(b, DOCK_OVERLAY_CTX, CGRectMake(10, 10, 100, 80), 902u, 4u));
    assert(mt.acquire_calls == 1);

    /* Unlock restores opening. */
    mock_set_and_post(&mt, kShieldTopic, 0u);
    assert(!dock_overlay_bridge_is_locked(b));
    assert(obs.lock_events == 2 && obs.last_locked == false);

    /* Remote process opening an overlay dismisses Dock's ctx menu & releases grab. */
    assert(dock_overlay_bridge_open(b, DOCK_OVERLAY_CTX, CGRectMake(10, 10, 100, 80), 902u, 5u));
    uint64_t remote_token = ((uint64_t)9999u << 32) | 1u;
    mock_set_and_post(&mt, kOverlayTopic, remote_token);
    assert(obs.dismiss_count == 2);
    assert(obs.last_kind == DOCK_OVERLAY_CTX);
    assert(obs.last_reason == HSUI_OVERLAY_DISMISS_REPLACED_REMOTE);
    assert(obs.last_tag == 5u);
    assert(mt.release_calls == 2 && mt.last_release_wid == 902u);

    /* Escape dismisses active overlay and releases grab. */
    assert(dock_overlay_bridge_open(b, DOCK_OVERLAY_CTX, CGRectMake(10, 10, 100, 80), 903u, 6u));
    assert(dock_overlay_bridge_escape(b));
    assert(obs.dismiss_count == 3);
    assert(obs.last_reason == HSUI_OVERLAY_DISMISS_ESCAPE);
    assert(obs.last_tag == 6u);
    assert(mt.release_calls == 3 && mt.last_release_wid == 903u);

    /* Destroy while open dismisses with SHUTDOWN and releases grab. */
    assert(dock_overlay_bridge_open(b, DOCK_OVERLAY_STACK, CGRectMake(10, 10, 200, 160), 904u, 7u));
    dock_overlay_bridge_destroy(b);
    assert(obs.dismiss_count == 4);
    assert(obs.last_kind == DOCK_OVERLAY_STACK);
    assert(obs.last_reason == HSUI_OVERLAY_DISMISS_SHUTDOWN);
    assert(obs.last_tag == 7u);
    assert(mt.release_calls == 4 && mt.last_release_wid == 904u);
    assert(mt.active_grab_count == 0);

    drain_queue(q);
    dispatch_release(q);
    printf("PASS test_lock_screen_remote_overlay_escape_and_shutdown\n");
}

static void test_startup_while_locked_suppresses_overlays(void) {
    dispatch_queue_t q = dispatch_queue_create("dock.overlay.test.4", DISPATCH_QUEUE_SERIAL);
    mock_transport_t mt;
    memset(&mt, 0, sizeof(mt));
    mt.pid = 4242;
    /* Pre-seed shield state = 1 before Dock creates its overlay bridge. */
    mock_topic_state_t *ts = mock_find_or_add_topic(&mt, kShieldTopic);
    assert(ts != NULL);
    ts->state = 1u;

    HSUIOverlayTransport vt = make_vtable(&mt);
    bridge_obs_t obs;
    memset(&obs, 0, sizeof(obs));

    dock_overlay_bridge_t *b = dock_overlay_bridge_create(
        q, &vt, kOverlayTopic, kShieldTopic, kGrabDismissTopic, obs_on_dismiss, obs_on_lock, &obs);
    assert(b != NULL);
    assert(dock_overlay_bridge_is_locked(b));
    assert(!dock_overlay_bridge_open(b, DOCK_OVERLAY_CTX, CGRectMake(0, 0, 120, 90), 1001u, 1u));
    assert(mt.acquire_calls == 0);

    dock_overlay_bridge_destroy(b);
    drain_queue(q);
    dispatch_release(q);
    printf("PASS test_startup_while_locked_suppresses_overlays\n");
}

int main(void) {
    test_ctx_open_tag_guard_and_manual_close();
    test_swap_ctx_to_stack_and_outside_click_dismiss();
    test_lock_screen_remote_overlay_escape_and_shutdown();
    test_startup_while_locked_suppresses_overlays();
    printf("ALL dock_overlay_grab_test PASSED\n");
    return 0;
}
