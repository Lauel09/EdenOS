/* SPDX-License-Identifier: MPL-2.0 */
/*
 * Host unit tests for P1-LIVE-62 / P2-LIVE-27 (hidd + SkyLight scroll-wheel),
 * P2-LIVE-60 (minimized window ghost restore), and P2-LIVE-58 (HW cursor hotspot).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SkyLightServer/CARenderServerCore.h"
#include "../../../../Kernel/Extensions/IOHIDFamily/hidd/eden_hidd_coalesce.h"

static int g_fails = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL: %s (line %d)\n", (msg), __LINE__);                              \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

static void test_p2_live_58_hw_cursor_hotspot(void) {
    uint32_t px = 0u, py = 0u;

    /* 2x resize cursor with hotspot (22, 22) at window corner (200, 120) */
    ca_hw_cursor_compute_pos(200, 120, 22, 22, &px, &py);
    CHECK(px == 178u && py == 98u, "2x resize hotspot (22,22) subtracts from pointer (200,120)");

    /* Arrow cursor with hotspot (4, 3) */
    ca_hw_cursor_compute_pos(640, 400, 4, 3, &px, &py);
    CHECK(px == 636u && py == 397u, "arrow hotspot (4,3) subtracts from pointer (640,400)");

    /* Near top-left screen edge: clamps at 0 instead of wrapping negative */
    ca_hw_cursor_compute_pos(10, 5, 22, 22, &px, &py);
    CHECK(px == 0u && py == 0u, "near-origin cursor clamps top-left pos to (0,0)");

    /* Negative hotspot inputs treated as 0 */
    ca_hw_cursor_compute_pos(50, 60, -8, -4, &px, &py);
    CHECK(px == 50u && py == 60u, "negative hotspot clamped to 0");

    /* Zero hotspot leaves pointer coordinate unchanged */
    ca_hw_cursor_compute_pos(1280, 800, 0, 0, &px, &py);
    CHECK(px == 1280u && py == 800u, "zero hotspot preserves coordinate");
}

static void test_p2_live_60_minimized_ghost_restore(void) {
    /* kCGSOrderAbove (place=1) must NOT unminimize a minimized window */
    CHECK(sls_order_should_unminimize(1, 1, 0) == 0,
          "kCGSOrderAbove does not unminimize minimized window");
    /* kCGSOrderBelow (place=-1) must NOT unminimize a minimized window */
    CHECK(sls_order_should_unminimize(1, -1, 0) == 0,
          "kCGSOrderBelow does not unminimize minimized window");
    /* Explicit unminimize (Dock click / Cmd+Tab / req->unminimize) DOES restore */
    CHECK(sls_order_should_unminimize(1, 1, 1) == 1,
          "explicit unminimize restores minimized window");
    /* Non-minimized window never reports unminimize transition */
    CHECK(sls_order_should_unminimize(0, 1, 1) == 0,
          "non-minimized window does not trigger unminimize");

    /* Hit-test eligibility excludes minimized and closed_by_wm windows */
    CHECK(sls_window_is_hittable(1, 1, 0, 0, 1) == 1, "normal onscreen window is hittable");
    CHECK(sls_window_is_hittable(1, 1, 1, 0, 1) == 0, "minimized window is never hittable");
    CHECK(sls_window_is_hittable(1, 0, 1, 0, 1) == 0,
          "offscreen minimized window is never hittable");
    CHECK(sls_window_is_hittable(1, 1, 0, 1, 1) == 0, "closed_by_wm window is never hittable");
    CHECK(sls_window_is_hittable(1, 1, 0, 0, 0) == 0, "surfaceless window is not hittable");
    CHECK(sls_window_is_hittable(0, 1, 0, 0, 1) == 0, "unused slot is not hittable");
}

static void test_p1_live_62_scroll_routing_and_hidd(void) {
    int blocked = 0;

    /* Pointer over hittable window routes to that window (even if another is focused) */
    uint32_t target = sls_select_scroll_target_wid(0u, 102u, 1, 0, 0, 101u, 1, 0, 0, &blocked);
    CHECK(target == 102u && blocked == 0, "scroll routes to hittable window under pointer");

    /* Pointer over empty desktop falls back to onscreen focused window */
    target = sls_select_scroll_target_wid(0u, 0u, 0, 0, 0, 101u, 1, 0, 0, &blocked);
    CHECK(target == 101u && blocked == 0, "scroll falls back to focused onscreen window");

    /* Pointer over minimized window never routes to minimized window */
    target = sls_select_scroll_target_wid(0u, 102u, 1, 1, 0, 101u, 1, 0, 0, &blocked);
    CHECK(target == 101u && blocked == 0, "scroll skips minimized window under pointer");

    /* Both hit and focused minimized -> returns 0 (never broadcasts) */
    target = sls_select_scroll_target_wid(0u, 102u, 0, 1, 0, 101u, 0, 1, 0, &blocked);
    CHECK(target == 0u && blocked == 0, "scroll returns 0 when no eligible window exists");

    /* Lock-screen shield intercepts scroll and marks shield_blocked */
    target = sls_select_scroll_target_wid(999u, 102u, 1, 0, 0, 101u, 1, 0, 0, &blocked);
    CHECK(target == 999u && blocked == 1, "active shield intercepts scroll targeting other window");

    /* Scroll directly on shield does not count as blocked */
    target = sls_select_scroll_target_wid(999u, 999u, 1, 0, 0, 101u, 1, 0, 0, &blocked);
    CHECK(target == 999u && blocked == 0, "scroll on shield itself is allowed without block count");

    /* hidd scroll settings: natural_scroll = 0 preserves signed deltas */
    uint8_t pkt[64];
    memset(pkt, 0, sizeof(pkt));
    uint32_t off = 16u;
    uint32_t ev_size = 28u;
    uint32_t ev_type = EDEN_HIDD_EVENT_TYPE_SCROLL;
    int32_t dx = -2, dy = 5, dz = 1;
    memcpy(pkt + off + 0u, &ev_size, 4u);
    memcpy(pkt + off + 4u, &ev_type, 4u);
    memcpy(pkt + off + 16u, &dx, 4u);
    memcpy(pkt + off + 20u, &dy, 4u);
    memcpy(pkt + off + 24u, &dz, 4u);

    uint32_t n = eden_hidd_apply_scroll_settings(pkt, sizeof(pkt), off, 1u, 0);
    int32_t ox = 0, oy = 0, oz = 0;
    memcpy(&ox, pkt + off + 16u, 4u);
    memcpy(&oy, pkt + off + 20u, 4u);
    memcpy(&oz, pkt + off + 24u, 4u);
    CHECK(n == 1u && ox == -2 && oy == 5 && oz == 1,
          "hidd natural_scroll=0 preserves signed x/y/z deltas");

    /* hidd scroll settings: natural_scroll = 1 negates x/y/z cleanly */
    n = eden_hidd_apply_scroll_settings(pkt, sizeof(pkt), off, 1u, 1);
    memcpy(&ox, pkt + off + 16u, 4u);
    memcpy(&oy, pkt + off + 20u, 4u);
    memcpy(&oz, pkt + off + 24u, 4u);
    CHECK(n == 1u && ox == 2 && oy == -5 && oz == -1, "hidd natural_scroll=1 negates x/y/z deltas");

    /* INT32_MIN negation does not invoke UB */
    int32_t min_i32 = (-2147483647 - 1);
    memcpy(pkt + off + 20u, &min_i32, 4u);
    n = eden_hidd_apply_scroll_settings(pkt, sizeof(pkt), off, 1u, 1);
    memcpy(&oy, pkt + off + 20u, 4u);
    CHECK(n == 1u && oy == 2147483647, "hidd INT32_MIN scroll delta saturates safely");

    /* Pointer coalescer flushes pending move before scroll event */
    eden_hidd_coalescer_t coal;
    eden_hidd_coalesce_init(&coal, 0u, 1);
    eden_hidd_ptr_sample_t s1;
    memset(&s1, 0, sizeof(s1));
    s1.x = 100;
    s1.y = 200;
    eden_hidd_ptr_sample_t flushed;
    memset(&flushed, 0, sizeof(flushed));
    int nb = 0;
    CHECK(eden_hidd_coalesce_step(&coal, &s1, &flushed, &nb) == EDEN_HIDD_ACT_BUFFER,
          "coalescer buffers non-button pointer move");
    CHECK(eden_hidd_coalesce_finish(&coal, &flushed, &nb) == 1 && flushed.x == 100 &&
              flushed.y == 200,
          "coalescer flushes pending pointer move prior to scroll event");
}

int main(void) {
    test_p2_live_58_hw_cursor_hotspot();
    test_p2_live_60_minimized_ghost_restore();
    test_p1_live_62_scroll_routing_and_hidd();

    if (g_fails != 0) {
        fprintf(stderr, "p2_live58_60_62_skylight_hidd_test: FAIL (%d failures)\n", g_fails);
        return 1;
    }
    printf("p2_live58_60_62_skylight_hidd_test: PASS (all checks)\n");
    return 0;
}
