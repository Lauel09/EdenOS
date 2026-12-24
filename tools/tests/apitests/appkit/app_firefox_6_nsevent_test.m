/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_firefox_6_nsevent_test.m
 *
 * Host macOS + EdenOS differential parity test for APP-FIREFOX-6:
 *   Verifies NSEvent swipe/scroll/gesture/mouse-coalescing/timing class and
 *   instance APIs (+isSwipeTrackingFromScrollEventsEnabled,
 *   +isMouseCoalescingEnabled/+setMouseCoalescingEnabled:,
 *   +doubleClickInterval/+keyRepeatDelay/+keyRepeatInterval,
 *   +eventWithCGEvent:/-CGEvent, scroll delta/phase/direction-inverted,
 *   magnification/rotation/pressure/touch/swipe-tracking selectors).
 */

#import <AppKit/AppKit.h>
#include <stdio.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *name, long got, long expected) {
    g_checks++;
    if (got == expected) {
        printf("CHECK %s: PASS (%ld)\n", name, got);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL (got=%ld expected=%ld)\n", name, got, expected);
    }
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        /* 1. Class selector presence */
        check_eq_int(
            "t1_cls_isSwipeTrackingFromScrollEventsEnabled",
            [NSEvent respondsToSelector:@selector(isSwipeTrackingFromScrollEventsEnabled)] ? 1 : 0,
            1);
        check_eq_int("t1_cls_isMouseCoalescingEnabled",
                     [NSEvent respondsToSelector:@selector(isMouseCoalescingEnabled)] ? 1 : 0, 1);
        check_eq_int("t1_cls_setMouseCoalescingEnabled",
                     [NSEvent respondsToSelector:@selector(setMouseCoalescingEnabled:)] ? 1 : 0, 1);
        check_eq_int("t1_cls_doubleClickInterval",
                     [NSEvent respondsToSelector:@selector(doubleClickInterval)] ? 1 : 0, 1);
        check_eq_int("t1_cls_keyRepeatDelay",
                     [NSEvent respondsToSelector:@selector(keyRepeatDelay)] ? 1 : 0, 1);
        check_eq_int("t1_cls_keyRepeatInterval",
                     [NSEvent respondsToSelector:@selector(keyRepeatInterval)] ? 1 : 0, 1);
        check_eq_int("t1_cls_eventWithCGEvent",
                     [NSEvent respondsToSelector:@selector(eventWithCGEvent:)] ? 1 : 0, 1);

        /* 2. Instance selector presence */
        check_eq_int(
            "t2_inst_isDirectionInvertedFromDevice",
            [NSEvent instancesRespondToSelector:@selector(isDirectionInvertedFromDevice)] ? 1 : 0,
            1);
        check_eq_int("t2_inst_magnification",
                     [NSEvent instancesRespondToSelector:@selector(magnification)] ? 1 : 0, 1);
        check_eq_int("t2_inst_rotation",
                     [NSEvent instancesRespondToSelector:@selector(rotation)] ? 1 : 0, 1);
        check_eq_int("t2_inst_stage", [NSEvent instancesRespondToSelector:@selector(stage)] ? 1 : 0,
                     1);
        check_eq_int("t2_inst_stageTransition",
                     [NSEvent instancesRespondToSelector:@selector(stageTransition)] ? 1 : 0, 1);
        check_eq_int("t2_inst_pressureBehavior",
                     [NSEvent instancesRespondToSelector:@selector(pressureBehavior)] ? 1 : 0, 1);
        check_eq_int(
            "t2_inst_trackSwipeEvent",
            [NSEvent
                instancesRespondToSelector:@selector(trackSwipeEventWithOptions:
                                                     dampenAmountThresholdMin:max:usingHandler:)]
                ? 1
                : 0,
            1);
        check_eq_int(
            "t2_inst_touchesMatchingPhase",
            [NSEvent instancesRespondToSelector:@selector(touchesMatchingPhase:inView:)] ? 1 : 0,
            1);
        check_eq_int("t2_inst_allTouches",
                     [NSEvent instancesRespondToSelector:@selector(allTouches)] ? 1 : 0, 1);
        check_eq_int("t2_inst_touchesForView",
                     [NSEvent instancesRespondToSelector:@selector(touchesForView:)] ? 1 : 0, 1);
        check_eq_int(
            "t2_inst_coalescedTouchesForTouch",
            [NSEvent instancesRespondToSelector:@selector(coalescedTouchesForTouch:)] ? 1 : 0, 1);
        check_eq_int("t2_inst_CGEvent",
                     [NSEvent instancesRespondToSelector:@selector(CGEvent)] ? 1 : 0, 1);

        /* 3. Class-level swipe, coalescing, and timing behavior */
        BOOL swipeEnabled = [NSEvent isSwipeTrackingFromScrollEventsEnabled];
        check_eq_int("t3_swipeTracking_valid_bool",
                     (swipeEnabled == NO || swipeEnabled == YES) ? 1 : 0, 1);
        check_eq_int("t3_swipeTracking_default_yes", swipeEnabled ? 1 : 0, 1);

        check_eq_int("t3_coalescing_default_yes", [NSEvent isMouseCoalescingEnabled] ? 1 : 0, 1);
        [NSEvent setMouseCoalescingEnabled:NO];
        check_eq_int("t3_coalescing_after_no", [NSEvent isMouseCoalescingEnabled] ? 1 : 0, 0);
        [NSEvent setMouseCoalescingEnabled:YES];
        check_eq_int("t3_coalescing_after_yes", [NSEvent isMouseCoalescingEnabled] ? 1 : 0, 1);

        NSTimeInterval dci = [NSEvent doubleClickInterval];
        NSTimeInterval krd = [NSEvent keyRepeatDelay];
        NSTimeInterval kri = [NSEvent keyRepeatInterval];
        check_eq_int("t3_doubleClickInterval_range", (dci >= 0.0 && dci <= 5.0) ? 1 : 0, 1);
        check_eq_int("t3_keyRepeatDelay_range", (krd >= 0.0 && krd <= 5.0) ? 1 : 0, 1);
        check_eq_int("t3_keyRepeatInterval_range", (kri >= 0.0 && kri <= 5.0) ? 1 : 0, 1);

        /* 4. CGEvent bridge & scroll event properties */
        int nullThrew = 0;
        @try {
            CGEventRef nullEvent = NULL;
            (void)[NSEvent eventWithCGEvent:nullEvent];
        } @catch (NSException *ex) {
            if ([[ex name] isEqualToString:NSInternalInconsistencyException]) {
                nullThrew = 1;
            }
        }
        check_eq_int("t4_eventWithCGEvent_null_throws", nullThrew, 1);

        CGEventRef cgScroll = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 2, -3, 1);
        NSEvent *scrollEv = [NSEvent eventWithCGEvent:cgScroll];
        if (cgScroll != NULL) {
            CFRelease(cgScroll);
        }
        check_eq_int("t4_scroll_nonnil", scrollEv != nil ? 1 : 0, 1);
        check_eq_int("t4_scroll_type", (long)[scrollEv type], (long)NSEventTypeScrollWheel);
        check_eq_int("t4_scroll_cgevent_nonnull", [scrollEv CGEvent] != NULL ? 1 : 0, 1);
        check_eq_int("t4_scroll_hasPrecise", [scrollEv hasPreciseScrollingDeltas] ? 1 : 0, 0);
        check_eq_int("t4_scroll_deltaX", (long)[scrollEv scrollingDeltaX], 1);
        check_eq_int("t4_scroll_deltaY", (long)[scrollEv scrollingDeltaY], -3);
        check_eq_int("t4_scroll_phase", (long)[scrollEv phase], (long)NSEventPhaseNone);
        check_eq_int("t4_scroll_momentumPhase", (long)[scrollEv momentumPhase],
                     (long)NSEventPhaseNone);
        check_eq_int("t4_scroll_dirInverted", [scrollEv isDirectionInvertedFromDevice] ? 1 : 0, 0);

        /* 5. Mouse event gesture/scroll defaults */
        NSEvent *mouseEv = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                              location:NSMakePoint(10, 20)
                                         modifierFlags:0
                                             timestamp:1.0
                                          windowNumber:0
                                               context:nil
                                           eventNumber:1
                                            clickCount:1
                                              pressure:1.0f];
        check_eq_int("t5_mouse_nonnil", mouseEv != nil ? 1 : 0, 1);
        check_eq_int("t5_mouse_hasPrecise", [mouseEv hasPreciseScrollingDeltas] ? 1 : 0, 0);
        check_eq_int("t5_mouse_momentumPhase", (long)[mouseEv momentumPhase],
                     (long)NSEventPhaseNone);
        check_eq_int("t5_mouse_rotation_zero", [mouseEv rotation] == 0.0f ? 1 : 0, 1);

        printf("CHECKS=%d\n", g_checks);
        printf("FAILS=%d\n", g_fails);
        printf("APP-FIREFOX-6-PROBE-DONE\n");
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
