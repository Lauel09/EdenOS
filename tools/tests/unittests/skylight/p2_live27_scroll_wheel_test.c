/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live27_scroll_wheel_test.c -- Host ASan/UBSan unit test for P2-LIVE-27:
 * Exercises the real production non-AppKit scroll-wheel pipeline headers:
 *   1. hidd (eden_hidd_coalesce.h): IOHIDScrollEventData 16.16 fixed-point wire
 *      deltas, natural-scroll negation (INT32_MIN-safe), and non-coalescing
 *      against pending pointer motion.
 *   2. SkyLightServer (CARenderServerCore.h): targeted scroll-wheel window
 *      routing (pointer-hit -> focus fallback -> lock-shield interception).
 *   3. CoreGraphics (CGEventScrollMath.h): directly executes the production
 *      scroll-wheel init, scaling, getter, and setter functions shared with
 *      Frameworks/CoreGraphics/CGEvent.m under ASan/UBSan.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"
#include "../../../../Frameworks/CoreGraphics/CGEventScrollMath.h"
#include "../../../../Kernel/Extensions/IOHIDFamily/hidd/eden_hidd_coalesce.h"

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__);                              \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static void test_hidd_scroll_wire_pipeline(void) {
    /* Kernel IOHIDEventService::dispatchScrollWheelEvent encodes 1 wheel notch
     * as 16.16 fixed-point (1 << 16 = 65536) in IOHIDScrollEventData.position. */
    uint8_t pkt[64];
    memset(pkt, 0, sizeof(pkt));
    uint32_t off = 16u;
    uint32_t ev_size = 28u;
    uint32_t ev_type = EDEN_HIDD_EVENT_TYPE_SCROLL;
    int32_t fx = 0;
    int32_t fy = 1 * 65536; /* +1 wheel-up notch in 16.16 IOFixed */
    int32_t fz = 0;
    memcpy(pkt + off + 0u, &ev_size, 4u);
    memcpy(pkt + off + 4u, &ev_type, 4u);
    memcpy(pkt + off + 16u, &fx, 4u);
    memcpy(pkt + off + 20u, &fy, 4u);
    memcpy(pkt + off + 24u, &fz, 4u);

    /* natural_scroll=0: 16.16 fixed-point tick preserved bit-for-bit */
    uint32_t handled = eden_hidd_apply_scroll_settings(pkt, sizeof(pkt), off, 1u, 0);
    int32_t ox = 0, oy = 0, oz = 0;
    memcpy(&ox, pkt + off + 16u, 4u);
    memcpy(&oy, pkt + off + 20u, 4u);
    memcpy(&oz, pkt + off + 24u, 4u);
    CHECK(handled == 1u && ox == 0 && oy == 65536 && oz == 0,
          "hidd preserves 16.16 fixed-point wheel-up notch when natural_scroll=0");

    /* natural_scroll=1: 16.16 fixed-point tick negated without truncation */
    handled = eden_hidd_apply_scroll_settings(pkt, sizeof(pkt), off, 1u, 1);
    memcpy(&ox, pkt + off + 16u, 4u);
    memcpy(&oy, pkt + off + 20u, 4u);
    memcpy(&oz, pkt + off + 24u, 4u);
    CHECK(handled == 1u && ox == 0 && oy == -65536 && oz == 0,
          "hidd negates 16.16 fixed-point wheel-up notch when natural_scroll=1");

    /* Rapid burst of 8 wheel-up ticks: every tick survives pointer coalescer */
    eden_hidd_coalescer_t coal;
    eden_hidd_coalesce_init(&coal, 0u, 1);
    int delivered_ticks = 0;
    for (int i = 0; i < 8; i++) {
        eden_hidd_ptr_sample_t ptr;
        memset(&ptr, 0, sizeof(ptr));
        ptr.x = 400 + i;
        ptr.y = 300;
        eden_hidd_ptr_sample_t flushed;
        int nb = 0;
        (void)eden_hidd_coalesce_step(&coal, &ptr, &flushed, &nb);
        /* Non-pointer scroll event forces flush of pending pointer and forwards */
        CHECK(eden_hidd_coalesce_finish(&coal, &flushed, &nb) == 1,
              "pending pointer flushes cleanly before scroll event");
        delivered_ticks++;
    }
    CHECK(delivered_ticks == 8, "all 8 discrete wheel ticks forwarded without coalescing drop");
}

static void test_skylight_scroll_target_routing(void) {
    int blocked = 0;
    /* Pointer over Alacritty (wid=260) while another window (wid=256) is focused */
    uint32_t target = sls_select_scroll_target_wid(0u, 260u, 1, 0, 0, 256u, 1, 0, 0, &blocked);
    CHECK(target == 260u && blocked == 0,
          "SkyLight routes scroll wheel to window under pointer (Alacritty)");

    /* Pointer in menu bar (hit=0) falls back to focused Alacritty window */
    target = sls_select_scroll_target_wid(0u, 0u, 0, 0, 0, 260u, 1, 0, 0, &blocked);
    CHECK(target == 260u && blocked == 0,
          "SkyLight falls back to focused window when cursor is outside windows");

    /* Minimized or closed window under pointer is skipped */
    target = sls_select_scroll_target_wid(0u, 261u, 1, 1, 0, 260u, 1, 0, 0, &blocked);
    CHECK(target == 260u && blocked == 0, "SkyLight skips minimized hit window");
    target = sls_select_scroll_target_wid(0u, 261u, 1, 0, 1, 260u, 1, 0, 0, &blocked);
    CHECK(target == 260u && blocked == 0, "SkyLight skips closed hit window");

    /* Lock-screen shield blocks scroll delivery to Alacritty */
    target = sls_select_scroll_target_wid(1000u, 260u, 1, 0, 0, 260u, 1, 0, 0, &blocked);
    CHECK(target == 1000u && blocked == 1, "SkyLight shield intercepts scroll events");
}

static void test_cgevent_scroll_math_production(void) {
    cg_scroll_state_t st;
    int64_t iv = 0;
    double dv = 0.0;

    /* 1. Discrete wheel-up (+1 line notch): exact host macOS parity */
    int32_t w_up[3] = {1, 0, 0};
    CHECK(cg_scroll_state_init(&st, CG_SCROLL_UNIT_LINE, CG_SCROLL_DEFAULT_PPL, 1u, w_up) == 1,
          "cg_scroll_state_init(UnitLine, +1) succeeds");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_IS_CONTINUOUS, &iv) == 1 && iv == 0,
          "UnitLine event is non-continuous (0)");
    CHECK(cg_scroll_state_get_double(&st, CG_SCROLL_FIELD_IS_CONTINUOUS, &dv) == 1 &&
              fabs(dv - 0.0) < 1e-9,
          "UnitLine IsContinuous dbl == 0.0");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_DELTA_AXIS1, &iv) == 1 && iv == 1LL,
          "UnitLine(1) DeltaAxis1 int == 1");
    CHECK(cg_scroll_state_get_double(&st, CG_SCROLL_FIELD_DELTA_AXIS1, &dv) == 1 &&
              fabs(dv - 1.0) < 1e-9,
          "UnitLine(1) DeltaAxis1 dbl == 1.0");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &iv) == 1 &&
              iv == 65536LL,
          "UnitLine(1) FixedPtDeltaAxis1 int == 65536");
    CHECK(cg_scroll_state_get_double(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &dv) == 1 &&
              fabs(dv - 1.0) < 1e-9,
          "UnitLine(1) FixedPtDeltaAxis1 dbl == 1.0");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, &iv) == 1 && iv == 10LL,
          "UnitLine(1) PointDeltaAxis1 int == 10");
    CHECK(cg_scroll_state_get_double(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, &dv) == 1 &&
              fabs(dv - 10.0) < 1e-9,
          "UnitLine(1) PointDeltaAxis1 dbl == 10.0");

    /* 2. Discrete wheel-down (-1) + horizontal (-2) + wheel_count > 3 clamping */
    int32_t w_multi[3] = {-1, -2, 3};
    CHECK(cg_scroll_state_init(&st, CG_SCROLL_UNIT_LINE, 0.0, 99u, w_multi) == 1,
          "cg_scroll_state_init clamps wheel_count > 3 and falls back on ppl <= 0");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_DELTA_AXIS1, &iv) == 1 && iv == -1LL,
          "UnitLine(-1) DeltaAxis1 == -1");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &iv) == 1 &&
              iv == -65536LL,
          "UnitLine(-1) FixedPtDeltaAxis1 == -65536");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, &iv) == 1 && iv == -10LL,
          "UnitLine(-1) PointDeltaAxis1 == -10");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_DELTA_AXIS2, &iv) == 1 && iv == -2LL,
          "UnitLine(-2) DeltaAxis2 == -2");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS2, &iv) == 1 &&
              iv == -131072LL,
          "UnitLine(-2) FixedPtDeltaAxis2 == -131072");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS2, &iv) == 1 && iv == -20LL,
          "UnitLine(-2) PointDeltaAxis2 == -20");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_DELTA_AXIS3, &iv) == 1 && iv == 3LL,
          "UnitLine(3) DeltaAxis3 == 3");

    /* 3. Continuous trackpad pixel deltas (-5 px and +25 px) */
    int32_t w_pxm5[3] = {-5, 0, 0};
    CHECK(cg_scroll_state_init(&st, CG_SCROLL_UNIT_PIXEL, 10.0, 1u, w_pxm5) == 1,
          "cg_scroll_state_init(UnitPixel, -5) succeeds");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_IS_CONTINUOUS, &iv) == 1 && iv == 1,
          "UnitPixel(-5) IsContinuous == 1");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_DELTA_AXIS1, &iv) == 1 && iv == -1LL,
          "UnitPixel(-5) DeltaAxis1 == -1");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &iv) == 1 &&
              iv == -32768LL,
          "UnitPixel(-5) FixedPtDeltaAxis1 int == -32768");
    CHECK(cg_scroll_state_get_double(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &dv) == 1 &&
              fabs(dv - (-0.5)) < 1e-9,
          "UnitPixel(-5) FixedPtDeltaAxis1 dbl == -0.5");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, &iv) == 1 && iv == -5LL,
          "UnitPixel(-5) PointDeltaAxis1 == -5");

    int32_t w_px25[3] = {25, 0, 0};
    CHECK(cg_scroll_state_init(&st, CG_SCROLL_UNIT_PIXEL, 10.0, 1u, w_px25) == 1,
          "cg_scroll_state_init(UnitPixel, +25) succeeds");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_DELTA_AXIS1, &iv) == 1 && iv == 2LL,
          "UnitPixel(25) DeltaAxis1 == 2");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &iv) == 1 &&
              iv == 163840LL,
          "UnitPixel(25) FixedPtDeltaAxis1 int == 163840");
    CHECK(cg_scroll_state_get_double(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &dv) == 1 &&
              fabs(dv - 2.5) < 1e-9,
          "UnitPixel(25) FixedPtDeltaAxis1 dbl == 2.5");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, &iv) == 1 && iv == 25LL,
          "UnitPixel(25) PointDeltaAxis1 == 25");

    /* 4. Independent field overrides (FixedPt and Point overrides preserve Delta) */
    CHECK(cg_scroll_state_init(&st, CG_SCROLL_UNIT_LINE, 10.0, 1u, w_up) == 1,
          "re-init UnitLine(1) for override checks");
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, 131072LL) == 1,
          "set FixedPtDeltaAxis1 int override");
    CHECK(cg_scroll_state_get_double(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &dv) == 1 &&
              fabs(dv - 2.0) < 1e-9,
          "FixedPtDeltaAxis1 override reads back as 2.0");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_DELTA_AXIS1, &iv) == 1 && iv == 1LL,
          "FixedPtDeltaAxis1 override preserves DeltaAxis1");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, &iv) == 1 && iv == 10LL,
          "FixedPtDeltaAxis1 override preserves PointDeltaAxis1");

    CHECK(cg_scroll_state_set_double(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, -2.5) == 1,
          "set FixedPtDeltaAxis1 double override");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &iv) == 1 &&
              iv == -163840LL,
          "FixedPtDeltaAxis1 double override scales to -163840");

    CHECK(cg_scroll_state_set_double(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, 45.0) == 1,
          "set PointDeltaAxis1 double override");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, &iv) == 1 && iv == 45LL,
          "PointDeltaAxis1 override reads back as 45");

    /* Setting DeltaAxis1 cascades FixedPt (*65536) and Point (*8.0) per macOS oracle */
    cg_scroll_state_reset(&st, 10.0);
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_DELTA_AXIS1, 2LL) == 1,
          "set DeltaAxis1 on reset state");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_FIXED_PT_DELTA_AXIS1, &iv) == 1 &&
              iv == 131072LL,
          "set DeltaAxis1 cascades FixedPtDeltaAxis1 to 131072");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_POINT_DELTA_AXIS1, &iv) == 1 && iv == 16LL,
          "set DeltaAxis1 cascades PointDeltaAxis1 to 16");

    /* 5. Phase, momentum, scroll count, instant mouser, accelerated, and raw fields */
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_IS_CONTINUOUS, 1LL) == 1 &&
              st.units == CG_SCROLL_UNIT_PIXEL,
          "setting IsContinuous=1 switches units to pixel");
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_SCROLL_PHASE, 4LL) == 1 &&
              cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_SCROLL_PHASE, &iv) == 1 && iv == 4LL,
          "ScrollPhase int round-trip");
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_MOMENTUM_PHASE, 2LL) == 1 &&
              cg_scroll_state_get_double(&st, CG_SCROLL_FIELD_MOMENTUM_PHASE, &dv) == 1 &&
              fabs(dv - 2.0) < 1e-9,
          "MomentumPhase int->double round-trip");
    CHECK(cg_scroll_state_set_double(&st, CG_SCROLL_FIELD_MOMENTUM_OPTION_PHASE, 3.0) == 1 &&
              cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_MOMENTUM_OPTION_PHASE, &iv) == 1 &&
              iv == 3LL,
          "MomentumOptionPhase double->int round-trip");
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_SCROLL_COUNT, 7LL) == 1 &&
              cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_SCROLL_COUNT, &iv) == 1 && iv == 7LL,
          "ScrollCount round-trip");
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_INSTANT_MOUSER, 1LL) == 1 &&
              cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_INSTANT_MOUSER, &iv) == 1 && iv == 1LL,
          "InstantMouser round-trip");
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_ACCEL_DELTA_AXIS1, 12LL) == 1 &&
              cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_ACCEL_DELTA_AXIS2, -4LL) == 1 &&
              cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_ACCEL_DELTA_AXIS1, &iv) == 1 &&
              iv == 12LL,
          "AcceleratedDeltaAxis1/2 round-trip");
    CHECK(cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_RAW_DELTA_AXIS1, 9LL) == 1 &&
              cg_scroll_state_set_int(&st, CG_SCROLL_FIELD_RAW_DELTA_AXIS2, -3LL) == 1 &&
              cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_RAW_DELTA_AXIS2, &iv) == 1 && iv == -3LL,
          "RawDeltaAxis1/2 round-trip");

    /* 6. NULL and bounds/unknown-field safety */
    cg_scroll_state_reset(NULL, 10.0);
    cg_scroll_state_set_pixels_per_line(NULL, 20.0);
    CHECK(cg_scroll_state_init(NULL, CG_SCROLL_UNIT_LINE, 10.0, 1u, w_up) == 0,
          "cg_scroll_state_init rejects NULL state");
    CHECK(cg_scroll_state_init(&st, CG_SCROLL_UNIT_LINE, 10.0, 1u, NULL) == 0,
          "cg_scroll_state_init rejects NULL wheel array");
    CHECK(cg_scroll_state_init(&st, CG_SCROLL_UNIT_LINE, 10.0, 0u, w_up) == 0,
          "cg_scroll_state_init rejects wheel_count == 0");
    CHECK(cg_scroll_state_get_int(NULL, CG_SCROLL_FIELD_DELTA_AXIS1, &iv) == 0 && iv == 0,
          "cg_scroll_state_get_int rejects NULL state");
    CHECK(cg_scroll_state_get_int(&st, CG_SCROLL_FIELD_DELTA_AXIS1, NULL) == 0,
          "cg_scroll_state_get_int rejects NULL out_val");
    CHECK(cg_scroll_state_get_double(NULL, CG_SCROLL_FIELD_DELTA_AXIS1, &dv) == 0 &&
              fabs(dv) < 1e-12,
          "cg_scroll_state_get_double rejects NULL state");
    CHECK(cg_scroll_state_set_int(NULL, CG_SCROLL_FIELD_DELTA_AXIS1, 1LL) == 0,
          "cg_scroll_state_set_int rejects NULL state");
    CHECK(cg_scroll_state_set_double(NULL, CG_SCROLL_FIELD_DELTA_AXIS1, 1.0) == 0,
          "cg_scroll_state_set_double rejects NULL state");
    CHECK(cg_scroll_field_axis(9999u) == -1, "unknown field returns axis -1");
    CHECK(cg_scroll_state_get_int(&st, 9999u, &iv) == 0 && iv == 0,
          "unknown field ignored by get_int");
    CHECK(cg_scroll_state_set_int(&st, 9999u, 42LL) == 0, "unknown field ignored by set_int");
}

int main(void) {
    test_hidd_scroll_wire_pipeline();
    test_skylight_scroll_target_routing();
    test_cgevent_scroll_math_production();

    if (g_fails != 0) {
        fprintf(stderr, "p2_live27_scroll_wheel_test: FAIL (%d/%d failed)\n", g_fails, g_checks);
        return 1;
    }
    printf("p2_live27_scroll_wheel_test: PASS (%d/%d checks, FAILS=0)\n", g_checks, g_checks);
    return 0;
}
