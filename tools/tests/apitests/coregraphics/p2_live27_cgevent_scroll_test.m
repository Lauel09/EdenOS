/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live27_cgevent_scroll_test.m -- Host macOS oracle & EdenOS API test for
 * P2-LIVE-27 CGEvent scroll-wheel field encoding (DeltaAxis, FixedPtDeltaAxis,
 * PointDeltaAxis, IsContinuous, ScrollPhase, MomentumPhase, ScrollCount,
 * InstantMouser, independent overrides, and CGEventCreateCopy).
 *
 * Emits deterministic "CHECK <id>: <val>" lines for diff-oracle comparison
 * between host macOS CoreGraphics.framework and EdenOS CoreGraphics.framework.
 */

#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

static int g_fails = 0;

static void check_i64(const char *name, int64_t actual, int64_t expected) {
    printf("CHECK %s: %lld\n", name, (long long)actual);
    if (actual != expected) {
        fprintf(stderr, "MISMATCH %s: got=%lld expected=%lld\n", name, (long long)actual,
                (long long)expected);
        g_fails++;
    }
}

static void check_dbl(const char *name, double actual, double expected) {
    printf("CHECK %s: %.3f\n", name, actual);
    if (fabs(actual - expected) > 1e-4) {
        fprintf(stderr, "MISMATCH %s: got=%.6f expected=%.6f\n", name, actual, expected);
        g_fails++;
    }
}

int main(void) {
    /* 1. Discrete mouse wheel-up (+1 line notch) */
    CGEventRef e_up = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, 1);
    check_i64("line_up1_is_continuous_int",
              CGEventGetIntegerValueField(e_up, kCGScrollWheelEventIsContinuous), 0);
    check_dbl("line_up1_is_continuous_dbl",
              CGEventGetDoubleValueField(e_up, kCGScrollWheelEventIsContinuous), 0.0);
    check_i64("line_up1_delta1_int",
              CGEventGetIntegerValueField(e_up, kCGScrollWheelEventDeltaAxis1), 1);
    check_dbl("line_up1_delta1_dbl",
              CGEventGetDoubleValueField(e_up, kCGScrollWheelEventDeltaAxis1), 1.0);
    check_i64("line_up1_fixedpt1_int",
              CGEventGetIntegerValueField(e_up, kCGScrollWheelEventFixedPtDeltaAxis1), 65536);
    check_dbl("line_up1_fixedpt1_dbl",
              CGEventGetDoubleValueField(e_up, kCGScrollWheelEventFixedPtDeltaAxis1), 1.0);
    check_i64("line_up1_point1_int",
              CGEventGetIntegerValueField(e_up, kCGScrollWheelEventPointDeltaAxis1), 10);
    check_dbl("line_up1_point1_dbl",
              CGEventGetDoubleValueField(e_up, kCGScrollWheelEventPointDeltaAxis1), 10.0);
    CFRelease(e_up);

    /* 2. Discrete mouse wheel-down (-1 line) + 2-axis horizontal (-2) */
    CGEventRef e_2ax = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 2, -1, -2);
    check_i64("line_2ax_delta1_int",
              CGEventGetIntegerValueField(e_2ax, kCGScrollWheelEventDeltaAxis1), -1);
    check_i64("line_2ax_fixedpt1_int",
              CGEventGetIntegerValueField(e_2ax, kCGScrollWheelEventFixedPtDeltaAxis1), -65536);
    check_i64("line_2ax_point1_int",
              CGEventGetIntegerValueField(e_2ax, kCGScrollWheelEventPointDeltaAxis1), -10);
    check_i64("line_2ax_delta2_int",
              CGEventGetIntegerValueField(e_2ax, kCGScrollWheelEventDeltaAxis2), -2);
    check_i64("line_2ax_fixedpt2_int",
              CGEventGetIntegerValueField(e_2ax, kCGScrollWheelEventFixedPtDeltaAxis2), -131072);
    check_i64("line_2ax_point2_int",
              CGEventGetIntegerValueField(e_2ax, kCGScrollWheelEventPointDeltaAxis2), -20);
    CFRelease(e_2ax);

    /* 3. Continuous trackpad pixel deltas (+25 px, -5 px) */
    CGEventRef e_px25 = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitPixel, 1, 25);
    check_i64("px25_is_continuous_int",
              CGEventGetIntegerValueField(e_px25, kCGScrollWheelEventIsContinuous), 1);
    check_dbl("px25_is_continuous_dbl",
              CGEventGetDoubleValueField(e_px25, kCGScrollWheelEventIsContinuous), 1.0);
    check_i64("px25_delta1_int", CGEventGetIntegerValueField(e_px25, kCGScrollWheelEventDeltaAxis1),
              2);
    check_i64("px25_fixedpt1_int",
              CGEventGetIntegerValueField(e_px25, kCGScrollWheelEventFixedPtDeltaAxis1), 163840);
    check_dbl("px25_fixedpt1_dbl",
              CGEventGetDoubleValueField(e_px25, kCGScrollWheelEventFixedPtDeltaAxis1), 2.5);
    check_i64("px25_point1_int",
              CGEventGetIntegerValueField(e_px25, kCGScrollWheelEventPointDeltaAxis1), 25);
    CFRelease(e_px25);

    CGEventRef e_pxm5 = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitPixel, 1, -5);
    check_i64("pxm5_delta1_int", CGEventGetIntegerValueField(e_pxm5, kCGScrollWheelEventDeltaAxis1),
              -1);
    check_dbl("pxm5_delta1_dbl", CGEventGetDoubleValueField(e_pxm5, kCGScrollWheelEventDeltaAxis1),
              -1.0);
    check_i64("pxm5_fixedpt1_int",
              CGEventGetIntegerValueField(e_pxm5, kCGScrollWheelEventFixedPtDeltaAxis1), -32768);
    check_dbl("pxm5_fixedpt1_dbl",
              CGEventGetDoubleValueField(e_pxm5, kCGScrollWheelEventFixedPtDeltaAxis1), -0.5);
    check_i64("pxm5_point1_int",
              CGEventGetIntegerValueField(e_pxm5, kCGScrollWheelEventPointDeltaAxis1), -5);
    CFRelease(e_pxm5);

    /* 4. Independent field overrides + phase/momentum/count/continuous + Copy */
    CGEventRef e_ov = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, 1);
    CGEventSetIntegerValueField(e_ov, kCGScrollWheelEventFixedPtDeltaAxis1, 131072);
    check_i64("ov_fixedpt_int",
              CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventFixedPtDeltaAxis1), 131072);
    check_dbl("ov_fixedpt_dbl",
              CGEventGetDoubleValueField(e_ov, kCGScrollWheelEventFixedPtDeltaAxis1), 2.0);
    check_i64("ov_delta_preserved",
              CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventDeltaAxis1), 1);
    check_i64("ov_point_preserved",
              CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventPointDeltaAxis1), 10);

    CGEventSetDoubleValueField(e_ov, kCGScrollWheelEventFixedPtDeltaAxis1, -2.5);
    check_i64("ov_fixedpt_dblset_int",
              CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventFixedPtDeltaAxis1), -163840);
    check_dbl("ov_fixedpt_dblset_dbl",
              CGEventGetDoubleValueField(e_ov, kCGScrollWheelEventFixedPtDeltaAxis1), -2.5);

    CGEventSetDoubleValueField(e_ov, kCGScrollWheelEventPointDeltaAxis1, 45.0);
    check_i64("ov_point_dblset_int",
              CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventPointDeltaAxis1), 45);
    check_dbl("ov_point_dblset_dbl",
              CGEventGetDoubleValueField(e_ov, kCGScrollWheelEventPointDeltaAxis1), 45.0);

    CGEventSetIntegerValueField(e_ov, kCGScrollWheelEventIsContinuous, 1);
    CGEventSetIntegerValueField(e_ov, kCGScrollWheelEventScrollPhase, 4);
    CGEventSetIntegerValueField(e_ov, kCGScrollWheelEventMomentumPhase, 2);
    CGEventSetIntegerValueField(e_ov, kCGScrollWheelEventScrollCount, 3);
    CGEventSetIntegerValueField(e_ov, kCGScrollWheelEventInstantMouser, 1);
    check_i64("ov_continuous_set",
              CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventIsContinuous), 1);
    check_i64("ov_phase_int", CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventScrollPhase), 4);
    check_dbl("ov_phase_dbl", CGEventGetDoubleValueField(e_ov, kCGScrollWheelEventScrollPhase),
              4.0);
    check_i64("ov_momentum_int",
              CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventMomentumPhase), 2);
    check_i64("ov_count_int", CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventScrollCount), 3);
    check_i64("ov_instant_int", CGEventGetIntegerValueField(e_ov, kCGScrollWheelEventInstantMouser),
              1);

    CGEventRef e_cp = CGEventCreateCopy(e_ov);
    check_i64("copy_point_int",
              CGEventGetIntegerValueField(e_cp, kCGScrollWheelEventPointDeltaAxis1), 45);
    check_i64("copy_phase_int", CGEventGetIntegerValueField(e_cp, kCGScrollWheelEventScrollPhase),
              4);
    check_i64("copy_momentum_int",
              CGEventGetIntegerValueField(e_cp, kCGScrollWheelEventMomentumPhase), 2);
    CFRelease(e_cp);
    CFRelease(e_ov);

    /* 5. CGEventCreate(NULL) + SetType + SetIntegerValueField (no div-by-zero) */
    CGEventRef e_raw = CGEventCreate(NULL);
    CGEventSetType(e_raw, kCGEventScrollWheel);
    CGEventSetIntegerValueField(e_raw, kCGScrollWheelEventDeltaAxis1, 2);
    check_i64("raw_delta1_int", CGEventGetIntegerValueField(e_raw, kCGScrollWheelEventDeltaAxis1),
              2);
    check_i64("raw_fixedpt1_int",
              CGEventGetIntegerValueField(e_raw, kCGScrollWheelEventFixedPtDeltaAxis1), 131072);
    check_i64("raw_point1_int",
              CGEventGetIntegerValueField(e_raw, kCGScrollWheelEventPointDeltaAxis1), 16);
    CGEventSetIntegerValueField(e_raw, kCGScrollWheelEventPointDeltaAxis1, 20);
    check_i64("raw_point1_override_int",
              CGEventGetIntegerValueField(e_raw, kCGScrollWheelEventPointDeltaAxis1), 20);
    CFRelease(e_raw);

    if (g_fails != 0) {
        fprintf(stderr, "p2_live27_cgevent_scroll_test: FAIL (%d mismatches)\n", g_fails);
        return 1;
    }
    printf("PASS: p2_live27_cgevent_scroll_test (FAILS=0)\n");
    return 0;
}
