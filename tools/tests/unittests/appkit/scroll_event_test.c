/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * scroll_event_test.c -- Host ASan/UBSan test for IOHID -> NSEvent scroll
 * field mapping (deltas, precise flag, gesture phases, momentum phases).
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "eden/ScrollEvent.h"

static int g_pass = 0;
static int g_fail = 0;

static void check(const char *name, int cond) {
    if (cond) {
        g_pass++;
        printf("PASS %s\n", name);
    } else {
        g_fail++;
        printf("FAIL %s\n", name);
    }
}

static int near(double a, double b) {
    return fabs(a - b) < 1e-6;
}

int main(void) {
    eden_scroll_event_fields_t f;

    /* Discrete wheel up (traditional): +1 line, no phase, no precise. */
    eden_scroll_decode(0.0, 1.0, 0, 0, &f);
    check("wheel-up-precise-false", f.has_precise_deltas == 0);
    check("wheel-up-scroll-y", near(f.scrolling_delta_y, 1.0));
    check("wheel-up-delta-y", near(f.delta_y, 1.0));
    check("wheel-up-phase-none", f.phase == 0 && f.momentum_phase == 0);
    check("wheel-up-deliver", f.deliver == 1);

    /* Wheel down. */
    eden_scroll_decode(0.0, -1.0, 0, 0, &f);
    check("wheel-down-scroll-y", near(f.scrolling_delta_y, -1.0));
    check("wheel-down-delta-y", near(f.delta_y, -1.0));

    /* Horizontal scroll (sign is preserved from HID). */
    eden_scroll_decode(-1.0, 0.0, 0, 0, &f);
    check("wheel-right-scroll-x", near(f.scrolling_delta_x, -1.0));
    check("wheel-right-delta-x", near(f.delta_x, -1.0));

    /* Precise trackpad event with phase Changed and pixel units. */
    uint32_t opts = ((uint32_t)EDEN_SCROLL_IOHID_PHASE_CHANGED << EDEN_SCROLL_IOHID_PHASE_SHIFT);
    eden_scroll_decode(12.0, -30.5, 1, opts, &f);
    check("precise-flag", f.has_precise_deltas == 1);
    check("precise-scroll-x", near(f.scrolling_delta_x, 12.0));
    check("precise-scroll-y", near(f.scrolling_delta_y, -30.5));
    check("precise-line-delta-x", near(f.delta_x, 1.2));
    check("precise-line-delta-y", near(f.delta_y, -3.05));
    check("precise-phase-changed", f.phase == EDEN_SCROLL_PHASE_CHANGED);
    check("precise-momentum-none", f.momentum_phase == 0);

    /* Phase mapping for every IOHID bit. */
    check("map-began",
          eden_scroll_map_phase(EDEN_SCROLL_IOHID_PHASE_BEGAN) == EDEN_SCROLL_PHASE_BEGAN);
    check("map-ended",
          eden_scroll_map_phase(EDEN_SCROLL_IOHID_PHASE_ENDED) == EDEN_SCROLL_PHASE_ENDED);
    check("map-cancelled",
          eden_scroll_map_phase(EDEN_SCROLL_IOHID_PHASE_CANCELLED) == EDEN_SCROLL_PHASE_CANCELLED);
    check("map-maybegin",
          eden_scroll_map_phase(EDEN_SCROLL_IOHID_PHASE_MAY_BEGIN) == EDEN_SCROLL_PHASE_MAY_BEGIN);
    check("map-undefined", eden_scroll_map_phase(0) == EDEN_SCROLL_PHASE_NONE);

    /* Momentum phases. */
    check("momentum-start",
          eden_scroll_map_momentum(EDEN_SCROLL_IOHID_MOMENTUM_START) == EDEN_SCROLL_PHASE_BEGAN);
    check("momentum-continue", eden_scroll_map_momentum(EDEN_SCROLL_IOHID_MOMENTUM_CONTINUE) ==
                                   EDEN_SCROLL_PHASE_CHANGED);
    check("momentum-end",
          eden_scroll_map_momentum(EDEN_SCROLL_IOHID_MOMENTUM_END) == EDEN_SCROLL_PHASE_ENDED);
    opts = ((uint32_t)EDEN_SCROLL_IOHID_MOMENTUM_START << EDEN_SCROLL_IOHID_MOMENTUM_SHIFT);
    eden_scroll_decode(0.0, 4.0, 1, opts, &f);
    check("momentum-event-phase", f.momentum_phase == EDEN_SCROLL_PHASE_BEGAN && f.phase == 0);

    /* A zero-delta End phase must still be delivered to finish live scroll. */
    opts = ((uint32_t)EDEN_SCROLL_IOHID_PHASE_ENDED << EDEN_SCROLL_IOHID_PHASE_SHIFT);
    eden_scroll_decode(0.0, 0.0, 1, opts, &f);
    check("zero-delta-ended-deliver", f.deliver == 1 && f.phase == EDEN_SCROLL_PHASE_ENDED);

    /* Zero deltas with no phase is not an event. */
    eden_scroll_decode(0.0, 0.0, 0, 0, &f);
    check("zero-event-no-deliver", f.deliver == 0);

    /* NULL output is ignored. */
    eden_scroll_decode(1.0, 1.0, 0, 0, NULL);
    check("null-output-safe", 1);

    printf("SCROLL_EVENT_PASS=%d FAIL=%d\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
