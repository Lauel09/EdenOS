/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p1_live62_virtio_scroll_test.c -- Host ASan/UBSan unit test for
 * EdenVirtIOHID scroll-wheel dispatch (P1-LIVE-62 / P2-LIVE-27).
 *
 * Verifies:
 *   1. Pre-fix bug reproduction (EV_REL REL_WHEEL/REL_HWHEEL dropped for both
 *      virtio-tablet and virtio-mouse) vs post-fix acceptance for fIsPointer.
 *   2. Vertical (REL_WHEEL=8) and horizontal (REL_HWHEEL=6) sign preservation.
 *   3. Coalescing multiple wheel events before EV_SYN, including cancellation.
 *   4. INT32_MIN / INT32_MAX saturating accumulation + INT16 clamping.
 *   5. Clean accumulator reset after EV_SYN flush and rejection for keyboards.
 */

#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "EdenVirtIOHIDScroll.h"

static int g_failures = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg));                      \
            g_failures++;                                                                          \
        }                                                                                          \
    } while (0)

/* Pre-fix EdenVirtIOHID::poll() EV_REL filter: only fIsMouse + REL_X/REL_Y. */
static bool prefix_poll_accepts_rel(bool is_mouse, uint16_t type, uint16_t code) {
    if (!is_mouse || type != EV_REL)
        return false;
    return code == REL_X || code == REL_Y;
}

static void test_prefix_bug_vs_postfix(void) {
    eden_virtio_scroll_state_t st;
    int32_t dy = 0;
    int32_t dx = 0;

    /* Pre-fix dropped REL_WHEEL and REL_HWHEEL on both tablet and mouse. */
    CHECK(!prefix_poll_accepts_rel(false, EV_REL, REL_WHEEL), "pre-fix dropped tablet REL_WHEEL");
    CHECK(!prefix_poll_accepts_rel(false, EV_REL, REL_HWHEEL), "pre-fix dropped tablet REL_HWHEEL");
    CHECK(!prefix_poll_accepts_rel(true, EV_REL, REL_WHEEL), "pre-fix dropped mouse REL_WHEEL");
    CHECK(!prefix_poll_accepts_rel(true, EV_REL, REL_HWHEEL), "pre-fix dropped mouse REL_HWHEEL");

    /* Post-fix accepts REL_WHEEL and REL_HWHEEL for tablet (is_pointer=true). */
    eden_virtio_scroll_init(&st);
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_WHEEL, 1),
          "post-fix tablet accepts REL_WHEEL");
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_HWHEEL, -2),
          "post-fix tablet accepts REL_HWHEEL");
    CHECK(eden_virtio_scroll_take(&st, &dy, &dx), "post-fix tablet flush emits scroll");
    CHECK(dy == 1 && dx == -2, "post-fix tablet preserves dy=+1 dx=-2");
}

static void test_device_gating_and_non_scroll_codes(void) {
    eden_virtio_scroll_state_t st;
    int32_t dy = 99;
    int32_t dx = 99;

    eden_virtio_scroll_init(&st);

    /* Non-pointer (keyboard) must never accumulate scroll. */
    CHECK(!eden_virtio_scroll_accum(&st, false, EV_REL, REL_WHEEL, 3),
          "keyboard rejects REL_WHEEL");
    CHECK(!eden_virtio_scroll_accum(&st, false, EV_REL, REL_HWHEEL, -1),
          "keyboard rejects REL_HWHEEL");
    CHECK(!eden_virtio_scroll_take(&st, &dy, &dx), "keyboard flush is empty");

    /* REL_X and REL_Y are not scroll events and must pass through to pointer path. */
    CHECK(!eden_virtio_scroll_accum(&st, true, EV_REL, REL_X, 10),
          "REL_X not consumed by scroll accumulator");
    CHECK(!eden_virtio_scroll_accum(&st, true, EV_REL, REL_Y, -10),
          "REL_Y not consumed by scroll accumulator");
    CHECK(!eden_virtio_scroll_accum(&st, true, EV_SYN, REL_WHEEL, 1), "non-EV_REL type rejected");
    CHECK(!eden_virtio_scroll_take(&st, &dy, &dx), "no pending scroll after non-scroll events");
    CHECK(dy == 99 && dx == 99, "out params untouched when nothing dispatched");
}

static void test_sign_coalescing_and_reset(void) {
    eden_virtio_scroll_state_t st;
    int32_t dy = 0;
    int32_t dx = 0;

    eden_virtio_scroll_init(&st);

    /* Coalesce multiple vertical and horizontal notches before EV_SYN. */
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_WHEEL, 3), "accum +3 dy");
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_WHEEL, -1), "accum -1 dy");
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_HWHEEL, -2), "accum -2 dx");
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_HWHEEL, -4), "accum -4 dx");
    CHECK(eden_virtio_scroll_take(&st, &dy, &dx), "take coalesced deltas");
    CHECK(dy == 2 && dx == -6, "coalesced dy=+2 dx=-6");

    /* Second EV_SYN without new wheel events must not re-dispatch. */
    dy = 42;
    dx = 42;
    CHECK(!eden_virtio_scroll_take(&st, &dy, &dx), "clean reset after EV_SYN flush");
    CHECK(dy == 42 && dx == 42, "out params untouched after reset");

    /* Canceling deltas (+2 then -2) should not emit a 0-delta event and must reset. */
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_WHEEL, 2), "accum +2");
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_WHEEL, -2), "accum -2");
    CHECK(!eden_virtio_scroll_take(&st, &dy, &dx), "zero net delta suppressed");
    CHECK(!st.dirty && st.pending_dy == 0 && st.pending_dx == 0,
          "state cleanly reset after zero net delta");
}

static void test_saturation_and_s16_clamp(void) {
    eden_virtio_scroll_state_t st;
    int32_t dy = 0;
    int32_t dx = 0;

    eden_virtio_scroll_init(&st);

    /* Positive overflow saturation at INT32_MAX (zero UB under UBSan). */
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_WHEEL, INT32_MAX), "accum INT32_MAX");
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_WHEEL, 100), "saturate +100");
    /* Negative overflow saturation at INT32_MIN. */
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_HWHEEL, INT32_MIN), "accum INT32_MIN");
    CHECK(eden_virtio_scroll_accum(&st, true, EV_REL, REL_HWHEEL, -100), "saturate -100");
    CHECK(eden_virtio_scroll_take(&st, &dy, &dx), "take saturated deltas");
    CHECK(dy == INT32_MAX, "dy saturated at INT32_MAX");
    CHECK(dx == INT32_MIN, "dx saturated at INT32_MIN");

    /* IOHIPointing/IOFixed s16 clamping bounds. */
    CHECK(eden_virtio_scroll_clamp_s16(dy) == INT16_MAX, "clamp INT32_MAX -> INT16_MAX");
    CHECK(eden_virtio_scroll_clamp_s16(dx) == INT16_MIN, "clamp INT32_MIN -> INT16_MIN");
    CHECK(eden_virtio_scroll_clamp_s16(-5) == -5, "clamp preserves -5");
    CHECK(eden_virtio_scroll_clamp_s16(7) == 7, "clamp preserves +7");
}

/* Pre-fix EdenVirtIOHID::postScroll passed REL_HWHEEL un-negated as deltaAxis2. */
static int16_t prefix_hwheel_delta(int32_t dx) {
    return eden_virtio_scroll_clamp_s16(dx);
}

static void test_hwheel_macos_sign_parity(void) {
    /* Pre-fix regression: Linux REL_HWHEEL +1 (scroll-right) produced +1 instead of -1. */
    CHECK(prefix_hwheel_delta(1) == 1, "pre-fix REL_HWHEEL +1 was inverted (+1)");
    CHECK(prefix_hwheel_delta(-1) == -1, "pre-fix REL_HWHEEL -1 was inverted (-1)");

    /* Post-fix parity with macOS IOHIDEventDriver::handleScrollReport / CGEvent:
     * traditional scroll-right (REL_HWHEEL=+1) -> deltaAxis2=-1,
     * traditional scroll-left  (REL_HWHEEL=-1) -> deltaAxis2=+1,
     * vertical scroll-up       (REL_WHEEL=+1)  -> deltaAxis1=+1 (unchanged). */
    CHECK(eden_virtio_scroll_hwheel_delta(1) == -1, "REL_HWHEEL +1 -> deltaAxis2 -1");
    CHECK(eden_virtio_scroll_hwheel_delta(-1) == 1, "REL_HWHEEL -1 -> deltaAxis2 +1");
    CHECK(eden_virtio_scroll_hwheel_delta(0) == 0, "REL_HWHEEL 0 -> deltaAxis2 0");
    CHECK(eden_virtio_scroll_hwheel_delta(5) == -5, "REL_HWHEEL +5 -> deltaAxis2 -5");
    CHECK(eden_virtio_scroll_hwheel_delta(-7) == 7, "REL_HWHEEL -7 -> deltaAxis2 +7");

    /* Overflow-safe clamping on extremes (zero UB under UBSan). */
    CHECK(eden_virtio_scroll_hwheel_delta(INT32_MIN) == INT16_MAX,
          "REL_HWHEEL INT32_MIN -> +32767 (INT16_MAX)");
    CHECK(eden_virtio_scroll_hwheel_delta(INT32_MAX) == INT16_MIN,
          "REL_HWHEEL INT32_MAX -> -32768 (INT16_MIN)");
    CHECK(eden_virtio_scroll_hwheel_delta(INT16_MIN) == INT16_MAX,
          "REL_HWHEEL -32768 -> +32767 (INT16_MAX)");
    CHECK(eden_virtio_scroll_hwheel_delta(INT16_MAX) == -32767, "REL_HWHEEL +32767 -> -32767");

    /* Vertical REL_WHEEL remains un-negated (+1 = up, -1 = down). */
    CHECK(eden_virtio_scroll_clamp_s16(1) == 1, "REL_WHEEL +1 -> deltaAxis1 +1");
    CHECK(eden_virtio_scroll_clamp_s16(-1) == -1, "REL_WHEEL -1 -> deltaAxis1 -1");
}

int main(void) {
    CHECK(REL_HWHEEL == 6, "REL_HWHEEL == 6");
    CHECK(REL_WHEEL == 8, "REL_WHEEL == 8");

    test_prefix_bug_vs_postfix();
    test_device_gating_and_non_scroll_codes();
    test_sign_coalescing_and_reset();
    test_saturation_and_s16_clamp();
    test_hwheel_macos_sign_parity();

    if (g_failures != 0) {
        fprintf(stderr, "FAIL: p1_live62_virtio_scroll_test (%d failures)\n", g_failures);
        return 1;
    }
    printf("PASS: p1_live62_virtio_scroll_test (all assertions passed)\n");
    return 0;
}
