/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * scroll_event_phase_test.m -- macOS/EdenOS parity test for NSEventPhase
 * constants and IOHID scroll decode fields used by AppKit's scroll path.
 */
#import <AppKit/AppKit.h>
#include <eden/ScrollEvent.h>
#include <math.h>
#include <stdio.h>

static int g_fail = 0;

static void check(const char *name, int ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fail++;
}

static int near(double a, double b) {
    return fabs(a - b) < 1e-6;
}

int main(void) {
    @autoreleasepool {
        check("phase-none", EDEN_SCROLL_PHASE_NONE == NSEventPhaseNone);
        check("phase-began", EDEN_SCROLL_PHASE_BEGAN == NSEventPhaseBegan);
        check("phase-stationary", EDEN_SCROLL_PHASE_STATIONARY == NSEventPhaseStationary);
        check("phase-changed", EDEN_SCROLL_PHASE_CHANGED == NSEventPhaseChanged);
        check("phase-ended", EDEN_SCROLL_PHASE_ENDED == NSEventPhaseEnded);
        check("phase-cancelled", EDEN_SCROLL_PHASE_CANCELLED == NSEventPhaseCancelled);
        check("phase-may-begin", EDEN_SCROLL_PHASE_MAY_BEGIN == NSEventPhaseMayBegin);

        eden_scroll_event_fields_t f;
        eden_scroll_decode(0.0, -1.0, 0, 0, &f);
        check("discrete-no-precise", f.has_precise_deltas == 0);
        check("discrete-fields", near(f.scrolling_delta_y, -1.0) && near(f.delta_y, -1.0));
        check("discrete-no-phase",
              f.phase == NSEventPhaseNone && f.momentum_phase == NSEventPhaseNone);

        uint32_t opts =
            ((uint32_t)EDEN_SCROLL_IOHID_PHASE_CHANGED << EDEN_SCROLL_IOHID_PHASE_SHIFT);
        eden_scroll_decode(-12.0, 30.5, 1, opts, &f);
        check("precise-flag", f.has_precise_deltas == 1);
        check("precise-scroll",
              near(f.scrolling_delta_x, -12.0) && near(f.scrolling_delta_y, 30.5));
        check("precise-delta", near(f.delta_x, -1.2) && near(f.delta_y, 3.05));
        check("precise-phase", f.phase == NSEventPhaseChanged);

        opts = ((uint32_t)EDEN_SCROLL_IOHID_MOMENTUM_START << EDEN_SCROLL_IOHID_MOMENTUM_SHIFT);
        eden_scroll_decode(0.0, 4.0, 1, opts, &f);
        check("momentum-phase", f.momentum_phase == NSEventPhaseBegan);

        printf("SCROLL_EVENT_PHASE_CHECK=%s FAILS=%d\n", g_fail == 0 ? "PASS" : "FAIL", g_fail);
        return g_fail == 0 ? 0 : 1;
    }
}
