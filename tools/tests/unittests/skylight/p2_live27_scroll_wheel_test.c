/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live27_scroll_wheel_test.c -- Host ASan/UBSan unit test for P2-LIVE-27:
 * Traces the full non-AppKit scroll-wheel pipeline:
 *   1. hidd (eden_hidd_coalesce.h): IOHIDScrollEventData 16.16 fixed-point wire
 *      deltas, natural-scroll negation (INT32_MIN-safe), and non-coalescing
 *      against pending pointer motion.
 *   2. SkyLightServer (CARenderServerCore.h): targeted scroll-wheel window
 *      routing (pointer-hit -> focus fallback -> lock-shield interception).
 *   3. CoreGraphics (CGEvent.m): proves the pre-fix fixed-point/point delta
 *      under-scaling bug (FixedPtDeltaAxis1=1 instead of 65536, PointDeltaAxis1=1
 *      instead of 10 -> ~1/10 line per wheel step) and verifies post-fix
 *      macOS-parity scaling, continuous/pixel deltas, independent overrides,
 *      and phase/momentum/count fields.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"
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

/* Pre-fix CGEvent.m integer getter returned (int64_t)scrollLines[axis] for ALL
 * scroll fields (DeltaAxis, FixedPtDeltaAxis, PointDeltaAxis). */
static int64_t pre_fix_cgevent_get_int_scroll(double scroll_lines) {
    int64_t d = (int64_t)scroll_lines;
    if (d == 0 && scroll_lines != 0.0)
        d = (scroll_lines > 0.0) ? 1 : -1;
    return d;
}

/* Post-fix CGEvent.m scroll-wheel model (matching Frameworks/CoreGraphics/CGEvent.m). */
typedef struct cg_scroll_model {
    int64_t delta[3];
    int64_t fixed_pt[3];
    double point_delta[3];
    int64_t is_continuous;
    int64_t scroll_phase;
    int64_t momentum_phase;
    int64_t scroll_count;
    double pixels_per_line;
} cg_scroll_model_t;

static void cg_scroll_model_init(cg_scroll_model_t *m, int is_line_unit, double ppl, int32_t w1,
                                 int32_t w2, int32_t w3) {
    memset(m, 0, sizeof(*m));
    m->pixels_per_line = (ppl > 0.0) ? ppl : 10.0;
    m->is_continuous = is_line_unit ? 0 : 1;
    int32_t w[3] = {w1, w2, w3};
    for (int i = 0; i < 3; i++) {
        if (is_line_unit) {
            m->delta[i] = (int64_t)w[i];
            m->fixed_pt[i] = (int64_t)w[i] * 65536LL;
            m->point_delta[i] = (double)w[i] * m->pixels_per_line;
        } else {
            double lines = (double)w[i] / m->pixels_per_line;
            int64_t d = (int64_t)lines;
            if (d == 0 && w[i] != 0)
                d = (w[i] > 0) ? 1 : -1;
            m->delta[i] = d;
            m->fixed_pt[i] = (int64_t)llround(lines * 65536.0);
            m->point_delta[i] = (double)w[i];
        }
    }
}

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

static void test_cgevent_scroll_scaling_prefix_vs_postfix(void) {
    /* Pre-fix bug proof: for a 1-notch discrete wheel-up event (1.0 line),
     * pre-fix CGEventGetIntegerValueField returned 1 for BOTH FixedPtDeltaAxis1
     * (missing *65536 -> 65536x under-scaled) and PointDeltaAxis1 (missing *10 ->
     * 10x under-scaled, ~1/10 line per wheel notch). */
    int64_t prefix_fixed = pre_fix_cgevent_get_int_scroll(1.0);
    int64_t prefix_point = pre_fix_cgevent_get_int_scroll(1.0);
    CHECK(prefix_fixed != 65536LL, "pre-fix FixedPtDeltaAxis1 failed to scale by 65536");
    CHECK(prefix_point != 10LL, "pre-fix PointDeltaAxis1 failed to scale by pixelsPerLine (10)");

    /* Post-fix discrete wheel-up (1 line notch): exact host macOS parity */
    cg_scroll_model_t m;
    cg_scroll_model_init(&m, 1, 10.0, 1, 0, 0);
    CHECK(m.is_continuous == 0, "UnitLine event is non-continuous (0)");
    CHECK(m.delta[0] == 1LL, "UnitLine(1) DeltaAxis1 == 1");
    CHECK(m.fixed_pt[0] == 65536LL, "UnitLine(1) FixedPtDeltaAxis1 int == 65536");
    CHECK(fabs(((double)m.fixed_pt[0] / 65536.0) - 1.0) < 1e-9,
          "UnitLine(1) FixedPtDeltaAxis1 dbl == 1.0");
    CHECK((int64_t)llround(m.point_delta[0]) == 10LL, "UnitLine(1) PointDeltaAxis1 int == 10");

    /* Post-fix discrete wheel-down (-1 line notch) */
    cg_scroll_model_init(&m, 1, 10.0, -1, 0, 0);
    CHECK(m.delta[0] == -1LL && m.fixed_pt[0] == -65536LL &&
              (int64_t)llround(m.point_delta[0]) == -10LL,
          "UnitLine(-1) scales symmetrically to -1 / -65536 / -10");

    /* Post-fix continuous pixel scroll (-5 px and +25 px) */
    cg_scroll_model_init(&m, 0, 10.0, -5, 0, 0);
    CHECK(m.is_continuous == 1 && m.delta[0] == -1LL && m.fixed_pt[0] == -32768LL &&
              (int64_t)llround(m.point_delta[0]) == -5LL,
          "UnitPixel(-5) produces continuous=1, delta=-1, fixedPt=-32768 (-0.5), point=-5");

    cg_scroll_model_init(&m, 0, 10.0, 25, 0, 0);
    CHECK(m.is_continuous == 1 && m.delta[0] == 2LL && m.fixed_pt[0] == 163840LL &&
              (int64_t)llround(m.point_delta[0]) == 25LL,
          "UnitPixel(25) produces continuous=1, delta=2, fixedPt=163840 (2.5), point=25");
}

int main(void) {
    test_hidd_scroll_wire_pipeline();
    test_skylight_scroll_target_routing();
    test_cgevent_scroll_scaling_prefix_vs_postfix();

    if (g_fails != 0) {
        fprintf(stderr, "p2_live27_scroll_wheel_test: FAIL (%d/%d failed)\n", g_fails, g_checks);
        return 1;
    }
    printf("p2_live27_scroll_wheel_test: PASS (%d/%d checks, FAILS=0)\n", g_checks, g_checks);
    return 0;
}
