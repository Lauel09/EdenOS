/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "SUIMenuGrabState.h"

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define MS(x) ((uint64_t)(x) * 1000000ULL)

/* Helper simulating SystemUIServer's menu + SkyLight grab state around SUIMenuGrabState. */
typedef struct FakeMenuHarness {
    SUIMenuGrabState grab;
    int activeMenuIdx;
    int acquireCount;
    int releaseCount;
    int closeCount;
} FakeMenuHarness;

static void harness_init(FakeMenuHarness *h) {
    SUIMenuGrabStateInit(&h->grab);
    h->activeMenuIdx = -1;
    h->acquireCount = 0;
    h->releaseCount = 0;
    h->closeCount = 0;
}

static void harness_open_initial(FakeMenuHarness *h, int idx, uint64_t nowNs) {
    SUIMenuGrabAction act = SUIMenuGrabStateOnMouseDown(&h->grab, SUI_MENU_CLICK_TITLE, idx, nowNs);
    assert(act == SUI_MENU_GRAB_ACTION_OPEN_NEW);
    h->activeMenuIdx = idx;
    h->acquireCount++;
}

static void harness_hover_scrub(FakeMenuHarness *h, int idx) {
    assert(h->activeMenuIdx >= 0);
    SUIMenuGrabStateOnExternalOpen(&h->grab, idx, true);
    h->activeMenuIdx = idx;
}

static SUIMenuGrabAction harness_mouse_down(FakeMenuHarness *h, SUIMenuClickTarget target,
                                            int titleIdx, uint64_t nowNs) {
    SUIMenuGrabAction act = SUIMenuGrabStateOnMouseDown(&h->grab, target, titleIdx, nowNs);
    if (act == SUI_MENU_GRAB_ACTION_OPEN_NEW) {
        h->activeMenuIdx = titleIdx;
        h->acquireCount++;
    } else if (act == SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB) {
        h->activeMenuIdx = titleIdx;
        h->acquireCount++;
    } else if (act == SUI_MENU_GRAB_ACTION_CLOSE) {
        h->activeMenuIdx = -1;
        h->releaseCount++;
        h->closeCount++;
    }
    return act;
}

static SUIMenuGrabAction harness_grab_dismiss(FakeMenuHarness *h, bool isOutsideClick,
                                              uint64_t nowNs) {
    bool reacquire = false;
    SUIMenuGrabAction act =
        SUIMenuGrabStateOnGrabDismiss(&h->grab, isOutsideClick, nowNs, &reacquire);
    if (act == SUI_MENU_GRAB_ACTION_CLOSE) {
        h->activeMenuIdx = -1;
        h->closeCount++;
    } else if (reacquire) {
        h->acquireCount++;
    }
    return act;
}

/* 1. Same-title click: Order A (HID click first) and Order B (grab dismiss first). */
static void test_same_title_both_orders(void) {
    FakeMenuHarness h;

    /* Order A: HID click arrives before inputGrabDismissed. */
    harness_init(&h);
    harness_open_initial(&h, 1, MS(100));
    assert(h.activeMenuIdx == 1);

    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 1, MS(200)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);
    assert(h.releaseCount == 1);

    /* Late OUTSIDE_CLICK notification must be a no-op and must not block a fresh open. */
    assert(harness_grab_dismiss(&h, true, MS(202)) == SUI_MENU_GRAB_ACTION_NONE);
    assert(h.activeMenuIdx == -1);

    /* Next deliberate click on title 1 immediately reopens. */
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 1, MS(250)) ==
           SUI_MENU_GRAB_ACTION_OPEN_NEW);
    assert(h.activeMenuIdx == 1);

    /* Order B: inputGrabDismissed arrives before HID click. */
    harness_init(&h);
    harness_open_initial(&h, 1, MS(100));
    assert(harness_grab_dismiss(&h, true, MS(200)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);
    assert(h.grab.recentDismissValid);

    /* Paired HID click on the same title MUST NOT reopen the menu. */
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 1, MS(203)) == SUI_MENU_GRAB_ACTION_NONE);
    assert(h.activeMenuIdx == -1);
    assert(!h.grab.recentDismissValid);

    /* Subsequent deliberate click on title 1 (even within 250ms) DOES reopen. */
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 1, MS(260)) ==
           SUI_MENU_GRAB_ACTION_OPEN_NEW);
    assert(h.activeMenuIdx == 1);
}

/* 2. Other-title click: Order A (HID click first) and Order B (grab dismiss first). */
static void test_other_title_both_orders(void) {
    FakeMenuHarness h;

    /* Order A: HID click on title 2 arrives before inputGrabDismissed for title 1's grab. */
    harness_init(&h);
    harness_open_initial(&h, 1, MS(100));
    uint64_t grab1 = h.grab.activeGrabId;

    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 2, MS(200)) ==
           SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB);
    assert(h.activeMenuIdx == 2);
    assert(h.grab.activeGrabId > grab1);
    assert(h.grab.pendingOutsideDismissGrabId == grab1);

    /* Stale OUTSIDE_CLICK notification is consumed and re-acquires grab for title 2. */
    int acqBefore = h.acquireCount;
    assert(harness_grab_dismiss(&h, true, MS(204)) == SUI_MENU_GRAB_ACTION_NONE);
    assert(h.activeMenuIdx == 2);
    assert(h.acquireCount == acqBefore + 1);
    assert(h.grab.pendingOutsideDismissGrabId == 0);

    /* Subsequent real outside click immediately dismisses title 2. */
    assert(harness_grab_dismiss(&h, true, MS(230)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);

    /* Order B: inputGrabDismissed for title 1 arrives before HID click on title 2. */
    harness_init(&h);
    harness_open_initial(&h, 1, MS(100));
    assert(harness_grab_dismiss(&h, true, MS(200)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);

    /* Trailing HID click on title 2 opens title 2 cleanly with a new grab. */
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 2, MS(203)) ==
           SUI_MENU_GRAB_ACTION_OPEN_NEW);
    assert(h.activeMenuIdx == 2);
    assert(!h.grab.recentDismissValid);
    assert(h.grab.pendingOutsideDismissGrabId == 0);
}

/* 3. Click on title after hover-scrub: Order A and Order B. */
static void test_title_after_hover_both_orders(void) {
    FakeMenuHarness h;

    /* Order A: hover from title 1 -> title 2, then click title 2 before grab dismiss. */
    harness_init(&h);
    harness_open_initial(&h, 1, MS(100));
    harness_hover_scrub(&h, 2);
    assert(h.activeMenuIdx == 2);
    assert(h.grab.hoverScrubbedIdx == 2);

    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 2, MS(200)) ==
           SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB);
    assert(h.activeMenuIdx == 2);
    assert(h.grab.hoverScrubbedIdx == -1);

    assert(harness_grab_dismiss(&h, true, MS(203)) == SUI_MENU_GRAB_ACTION_NONE);
    assert(h.activeMenuIdx == 2);

    /* Clicking title 2 a second time (no longer hover-scrubbed) closes it. */
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 2, MS(300)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);

    /* Order B: hover from title 1 -> title 2, grab dismiss arrives before click on title 2. */
    harness_init(&h);
    harness_open_initial(&h, 1, MS(100));
    harness_hover_scrub(&h, 2);
    assert(harness_grab_dismiss(&h, true, MS(200)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);

    /* Click on the hover-scrubbed title 2 keeps/reopens title 2 rather than toggling closed. */
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 2, MS(203)) ==
           SUI_MENU_GRAB_ACTION_OPEN_NEW);
    assert(h.activeMenuIdx == 2);
    assert(h.grab.hoverScrubbedIdx == -1);

    /* Now a second click on title 2 (Order B) DOES stay closed. */
    assert(harness_grab_dismiss(&h, true, MS(300)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 2, MS(302)) == SUI_MENU_GRAB_ACTION_NONE);
    assert(h.activeMenuIdx == -1);
}

/* 4. Real outside click: Order A, Order B, coalesced switches, expiry, and Esc/Lock. */
static void test_outside_click_both_orders_and_no_stale_credit(void) {
    FakeMenuHarness h;

    /* Order A: HID outside click arrives before inputGrabDismissed. */
    harness_init(&h);
    harness_open_initial(&h, 0, MS(100));
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_OUTSIDE, -1, MS(200)) ==
           SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);
    assert(harness_grab_dismiss(&h, true, MS(203)) == SUI_MENU_GRAB_ACTION_NONE);
    assert(h.activeMenuIdx == -1);

    /* Order B: inputGrabDismissed arrives before HID outside click. */
    harness_init(&h);
    harness_open_initial(&h, 0, MS(100));
    assert(harness_grab_dismiss(&h, true, MS(200)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_OUTSIDE, -1, MS(203)) ==
           SUI_MENU_GRAB_ACTION_NONE);
    assert(!h.grab.recentDismissValid);
    /* Immediate click on title 0 after an outside click opens cleanly. */
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 0, MS(220)) ==
           SUI_MENU_GRAB_ACTION_OPEN_NEW);
    assert(h.activeMenuIdx == 0);

    /*
     * Regression for old counter bug: rapid multi-title switching where
     * SkyLight coalesces the two OUTSIDE_CLICK notifications into one must
     * NEVER leave stale ignore credit that swallows the next real outside click.
     */
    harness_init(&h);
    harness_open_initial(&h, 0, MS(100));
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 1, MS(150)) ==
           SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB);
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 2, MS(160)) ==
           SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB);
    assert(h.activeMenuIdx == 2);

    /* Single coalesced OUTSIDE_CLICK arrives -> consumes pending slot completely. */
    assert(harness_grab_dismiss(&h, true, MS(165)) == SUI_MENU_GRAB_ACTION_NONE);
    assert(h.activeMenuIdx == 2);
    assert(h.grab.pendingOutsideDismissGrabId == 0);

    /* Next real outside click (Order B) MUST close immediately. */
    assert(harness_grab_dismiss(&h, true, MS(190)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);

    /*
     * Regression for dropped notification: if a title switch's OUTSIDE_CLICK
     * never arrives, expiry (250 ms) guarantees a later outside click closes.
     */
    harness_init(&h);
    harness_open_initial(&h, 0, MS(100));
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 1, MS(200)) ==
           SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB);
    assert(harness_grab_dismiss(&h, true, MS(500)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);

    /*
     * Non-OUTSIDE_CLICK dismissal (Esc / Lock / Replaced) must ALWAYS close
     * even during a pending title-switch window, and must NOT suppress a fast
     * subsequent click on the same title.
     */
    harness_init(&h);
    harness_open_initial(&h, 0, MS(100));
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 1, MS(200)) ==
           SUI_MENU_GRAB_ACTION_KEEP_OPEN_REGRAB);
    assert(harness_grab_dismiss(&h, false, MS(205)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);
    assert(!h.grab.recentDismissValid);
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 1, MS(220)) ==
           SUI_MENU_GRAB_ACTION_OPEN_NEW);
    assert(h.activeMenuIdx == 1);

    /* Clear hover scrub when moving into menu rows -> same-title click closes. */
    harness_hover_scrub(&h, 2);
    SUIMenuGrabStateClearHoverScrub(&h.grab);
    assert(harness_mouse_down(&h, SUI_MENU_CLICK_TITLE, 2, MS(300)) == SUI_MENU_GRAB_ACTION_CLOSE);
    assert(h.activeMenuIdx == -1);
}

int main(void) {
    test_same_title_both_orders();
    test_other_title_both_orders();
    test_title_after_hover_both_orders();
    test_outside_click_both_orders_and_no_stale_credit();
    printf("PASS: sui_menu_grab_test\n");
    return 0;
}
