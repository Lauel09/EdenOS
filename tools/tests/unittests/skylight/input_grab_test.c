/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * input_grab_test.c -- Unit tests for SkyLightServer modal input grab:
 * inside clicks route to the owner, outside clicks dismiss the grab and are
 * swallowed without reaching windows below, and grabs auto-release on owner
 * exit, screen lock, window hide/destroy, replacement, and session reset.
 */
#include <notify.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "../../../../CoreServices/SkyLightServer/CARenderProto.h"
#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"

static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__);                              \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static int wait_for_notify_state(int tok, uint64_t expected, uint64_t *out_val) {
    for (int i = 0; i < 200; i++) {
        int changed = 0;
        uint64_t val = 0;
        if (notify_check(tok, &changed) == NOTIFY_STATUS_OK && changed &&
            notify_get_state(tok, &val) == NOTIFY_STATUS_OK) {
            if (out_val != NULL)
                *out_val = val;
            if (val == expected)
                return 1;
        }
        usleep(1000);
    }
    return 0;
}

static void test_acquire_release_and_flags(void) {
    sls_modal_grab_t g;
    memset(&g, 0, sizeof(g));
    uint32_t replaced = 99u;

    CHECK(sls_modal_grab_acquire(&g, 0u, 100u, CA_INPUT_GRAB_DEFAULT, 0, &replaced) == -1,
          "acquire rejects wid 0");
    CHECK(sls_modal_grab_acquire(&g, 10u, 0u, CA_INPUT_GRAB_DEFAULT, 0, &replaced) == -1,
          "acquire rejects owner 0");
    CHECK(sls_modal_grab_acquire(&g, 10u, 100u, CA_INPUT_GRAB_DEFAULT, 1, &replaced) == -2,
          "acquire rejects while shield is active");
    CHECK(!g.active, "grab remains inactive after rejected acquire");

    CHECK(sls_modal_grab_acquire(&g, 0x120u, 0xA1u, CA_INPUT_GRAB_WINDOW_ONLY, 0, &replaced) == 0,
          "acquire succeeds when unlocked");
    CHECK(replaced == 0u, "first acquire has no replaced wid");
    CHECK(g.active && g.wid == 0x120u && g.owner_id == 0xA1u &&
              g.flags == CA_INPUT_GRAB_WINDOW_ONLY,
          "acquire stores wid, owner, and flags");

    /* Wrong owner cannot release; non-matching wid is a no-op */
    CHECK(sls_modal_grab_release(&g, 0x120u, 0xB2u) == -1, "wrong owner release fails");
    CHECK(g.active, "grab still active after wrong owner release");
    CHECK(sls_modal_grab_release(&g, 0x999u, 0xA1u) == 0, "mismatched wid release is no-op");
    CHECK(g.active, "grab still active after mismatched wid");

    /* Replacement notifies old wid */
    CHECK(sls_modal_grab_acquire(&g, 0x121u, 0xB2u, CA_INPUT_GRAB_DEFAULT, 0, &replaced) == 0,
          "second acquire replaces existing grab");
    CHECK(replaced == 0x120u, "replaced wid reported");
    CHECK(g.active && g.wid == 0x121u && g.owner_id == 0xB2u, "new grab active");

    /* wid == 0 releases any grab owned by caller */
    CHECK(sls_modal_grab_release(&g, 0u, 0xB2u) == 1, "owner release with wid 0 succeeds");
    CHECK(!g.active && g.wid == 0u && g.owner_id == 0u, "grab cleared after release");
}

static void test_outside_click_dismisses_and_blocks_below(void) {
    sls_modal_grab_t g;
    memset(&g, 0, sizeof(g));
    const int64_t kLingerNs = 300000000LL;
    int64_t t = 1000000000LL;

    CHECK(sls_modal_grab_acquire(&g, 0x200u, 0x10u, CA_INPUT_GRAB_DEFAULT, 0, NULL) == 0,
          "acquire menu/popover grab");

    /* Active grab advertises full-screen input blocker for grab wid */
    uint32_t blocker = 0u;
    CHECK(sls_modal_grab_input_blocker(&g, t, &blocker) == 1 && blocker == 0x200u,
          "active grab blocks input to windows below");

    /* Inside click stays active and routes to owner */
    uint32_t dismissed = 0u;
    CHECK(sls_modal_grab_on_pointer_down(&g, 1, t, kLingerNs, &dismissed) ==
              SLS_MODAL_GRAB_DOWN_INSIDE,
          "inside click routes to owner");
    CHECK(g.active && dismissed == 0u, "inside click keeps grab active");

    /* Outside click dismisses grab and swallows through release */
    t += 10000000LL;
    CHECK(sls_modal_grab_on_pointer_down(&g, 0, t, kLingerNs, &dismissed) ==
              SLS_MODAL_GRAB_DOWN_DISMISS,
          "outside click dismisses grab");
    CHECK(dismissed == 0x200u, "outside click reports dismissed wid");
    CHECK(!g.active && g.swallow_until_up, "grab inactive and swallowing until release");
    CHECK(sls_modal_grab_input_blocker(&g, t, &blocker) == 1 && blocker == UINT32_MAX,
          "outside click installs full-screen blocker for windows below");

    /* Additional button press while held is also swallowed */
    t += 5000000LL;
    CHECK(sls_modal_grab_on_pointer_down(&g, 0, t, kLingerNs, &dismissed) ==
              SLS_MODAL_GRAB_DOWN_SWALLOW,
          "second button down during swallow is swallowed");

    /* Drag while button held is swallowed */
    t += 10000000LL;
    CHECK(sls_modal_grab_on_pointer_motion_or_up(&g, 1, t, kLingerNs) == 1,
          "drag during outside click is swallowed");
    CHECK(g.swallow_until_up, "still swallowing while button held");

    /* Button release is swallowed; linger stays active briefly for slow raw-HID apps */
    t += 10000000LL;
    CHECK(sls_modal_grab_on_pointer_motion_or_up(&g, 0, t, kLingerNs) == 1,
          "release of outside click is swallowed");
    CHECK(!g.swallow_until_up, "swallow clears after release");
    CHECK(sls_modal_grab_input_blocker(&g, t + 50000000LL, &blocker) == 1 && blocker == UINT32_MAX,
          "blocker lingers briefly after release");
    CHECK(sls_modal_grab_input_blocker(&g, t + kLingerNs + 1LL, &blocker) == 0,
          "blocker expires after linger window");

    /* A fresh click right after release immediately passes through to windows below */
    CHECK(sls_modal_grab_acquire(&g, 0x201u, 0x10u, CA_INPUT_GRAB_DEFAULT, 0, NULL) == 0,
          "re-acquire for rapid second click test");
    CHECK(sls_modal_grab_on_pointer_down(&g, 0, t, kLingerNs, &dismissed) ==
              SLS_MODAL_GRAB_DOWN_DISMISS,
          "dismiss second grab");
    CHECK(sls_modal_grab_on_pointer_motion_or_up(&g, 0, t + 1000000LL, kLingerNs) == 1,
          "release outside click");
    CHECK(sls_modal_grab_on_pointer_down(&g, 0, t + 2000000LL, kLingerNs, &dismissed) ==
              SLS_MODAL_GRAB_DOWN_PASSTHROUGH,
          "fresh click after release passes through immediately");
    CHECK(sls_modal_grab_input_blocker(&g, t + 2000000LL, &blocker) == 0,
          "fresh click clears stale linger blocker");
}

static void test_auto_release_owner_exit_shield_and_window_close(void) {
    sls_modal_grab_t g;
    memset(&g, 0, sizeof(g));
    uint32_t dismissed = 0u;
    uint32_t blocker = 0u;

    /* Owner exit */
    CHECK(sls_modal_grab_acquire(&g, 0x300u, 0x55u, CA_INPUT_GRAB_DEFAULT, 0, NULL) == 0,
          "acquire before owner exit");
    CHECK(sls_modal_grab_on_owner_exit(&g, 0x99u, &dismissed) == 0 && dismissed == 0u && g.active,
          "unrelated connection exit does not clear grab");
    CHECK(sls_modal_grab_on_owner_exit(&g, 0x55u, &dismissed) == 1 && dismissed == 0x300u,
          "owner exit releases grab and reports wid");
    CHECK(!g.active && sls_modal_grab_input_blocker(&g, 1000LL, &blocker) == 0,
          "owner exit clears blocker");

    /* Screen lock (shield activation) */
    CHECK(sls_modal_grab_acquire(&g, 0x301u, 0x56u, CA_INPUT_GRAB_DEFAULT, 0, NULL) == 0,
          "acquire before screen lock");
    CHECK(sls_modal_grab_force_clear(&g, &dismissed) == 1 && dismissed == 0x301u,
          "screen lock force-clears grab and reports wid");
    CHECK(!g.active && sls_modal_grab_input_blocker(&g, 1000LL, &blocker) == 0,
          "screen lock clears blocker");
    CHECK(sls_modal_grab_acquire(&g, 0x301u, 0x56u, CA_INPUT_GRAB_DEFAULT, 1, NULL) == -2,
          "cannot re-acquire while screen is locked");

    /* Window hidden / destroyed */
    CHECK(sls_modal_grab_acquire(&g, 0x302u, 0x57u, CA_INPUT_GRAB_DEFAULT, 0, NULL) == 0,
          "acquire before window close");
    CHECK(sls_modal_grab_on_window_hidden(&g, 0x999u, &dismissed) == 0 && g.active,
          "hiding unrelated window keeps grab");
    CHECK(sls_modal_grab_on_window_hidden(&g, 0x302u, &dismissed) == 1 && dismissed == 0x302u,
          "hiding grabbed window releases grab");
    CHECK(!g.active, "grab inactive after grabbed window closes");
}

static void test_dismiss_notifyd_payload(void) {
    CHECK(strcmp(CA_INPUT_GRAB_DISMISSED_NOTIFY_NAME, "org.edenos.skylight.inputGrabDismissed") ==
              0,
          "dismiss topic name matches contract");

    uint64_t packed = CA_GRAB_DISMISS_PACK(CA_GRAB_DISMISS_OUTSIDE_CLICK, 0x456u);
    CHECK(CA_GRAB_DISMISS_REASON(packed) == CA_GRAB_DISMISS_OUTSIDE_CLICK, "unpack reason");
    CHECK(CA_GRAB_DISMISS_WID(packed) == 0x456u, "unpack wid");

    char topic[128];
    snprintf(topic, sizeof(topic), "%s.test.%d", CA_INPUT_GRAB_DISMISSED_NOTIFY_NAME,
             (int)getpid());

    int pub_tok = NOTIFY_TOKEN_INVALID;
    int sub_tok = NOTIFY_TOKEN_INVALID;
    CHECK(notify_register_check(topic, &pub_tok) == NOTIFY_STATUS_OK, "register publisher");
    CHECK(notify_register_check(topic, &sub_tok) == NOTIFY_STATUS_OK, "register subscriber");

    int initial_changed = 0;
    (void)notify_check(sub_tok, &initial_changed);

    const uint32_t reasons[3] = {
        CA_GRAB_DISMISS_OUTSIDE_CLICK,
        CA_GRAB_DISMISS_SHIELD,
        CA_GRAB_DISMISS_OWNER_EXIT,
    };
    const uint32_t wids[3] = {0x401u, 0x402u, 0x403u};
    for (int i = 0; i < 3; i++) {
        uint64_t want = CA_GRAB_DISMISS_PACK(reasons[i], wids[i]);
        CHECK(notify_set_state(pub_tok, want) == NOTIFY_STATUS_OK, "notify_set_state succeeds");
        CHECK(notify_post(topic) == NOTIFY_STATUS_OK, "notify_post succeeds");
        uint64_t got = 0;
        CHECK(wait_for_notify_state(sub_tok, want, &got), "subscriber receives packed state");
        CHECK(CA_GRAB_DISMISS_REASON(got) == reasons[i], "received dismiss reason matches");
        CHECK(CA_GRAB_DISMISS_WID(got) == wids[i], "received dismiss wid matches");
    }

    (void)notify_cancel(sub_tok);
    (void)notify_cancel(pub_tok);
}

int main(void) {
    test_acquire_release_and_flags();
    test_outside_click_dismisses_and_blocks_below();
    test_auto_release_owner_exit_shield_and_window_close();
    test_dismiss_notifyd_payload();
    if (g_fails != 0) {
        fprintf(stderr, "input_grab_test: FAILS=%d\n", g_fails);
        return 1;
    }
    printf("input_grab_test: PASS FAILS=0\n");
    return 0;
}
