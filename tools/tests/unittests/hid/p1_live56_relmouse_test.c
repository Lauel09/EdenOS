/* SPDX-License-Identifier: MPL-2.0
 * p1_live56_relmouse_test.c -- Host unit test for P1-LIVE-56 relative-mouse
 * pointer handling in Dock, SystemUIServer, and loginwindow.
 *
 * Proves:
 *   1. Before-fix failure: treating relative deltas in [0, 1] (such as (1, 0)
 *      or (0, 1)) without kIOHIDEventOptionIsAbsolute as normalized absolute
 *      coordinates causes a corner jump to (disp_w-1, 0) / (0, disp_h-1), and
 *      rounding 1px deltas at 2x HiDPI via llround(0.5)==1 doubles speed.
 *   2. After-fix pass: gating on kIOHIDEventOptionIsAbsolute, accumulating
 *      fractional points via hm_px_to_pt() + trunc() carry at 1x and 2x,
 *      clamping edges with carry reset, clamping absolute coordinates, and
 *      initializing lock/unlock cursor state from compositor pixels.
 */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "eden/HarmonyMetrics.h"

#define TEST_HID_OPT_ABSOLUTE 0x0001u

typedef struct {
    int disp_w;
    int disp_h;
    double scale;
    int cur_x;
    int cur_y;
    double rel_carry_x;
    double rel_carry_y;
} ptr_state_t;

/* Pre-fix behavior: inferred absolute from value range [0, 1] and rounded
 * relative deltas without fractional carry. */
static void legacy_pointer_step(ptr_state_t *st, double rx, double ry, uint32_t flags) {
    (void)flags;
    if (rx >= 0.0 && rx <= 1.0 && ry >= 0.0 && ry <= 1.0 && (rx != 0.0 || ry != 0.0)) {
        st->cur_x = (int)llround(rx * (double)st->disp_w);
        st->cur_y = (int)llround(ry * (double)st->disp_h);
    } else if (rx != 0.0 || ry != 0.0) {
        st->cur_x += (int)llround(hm_px_to_pt(rx, hm_clamp_scale(st->scale)));
        st->cur_y += (int)llround(hm_px_to_pt(ry, hm_clamp_scale(st->scale)));
    }
    if (st->cur_x < 0)
        st->cur_x = 0;
    if (st->cur_y < 0)
        st->cur_y = 0;
    if (st->cur_x >= st->disp_w)
        st->cur_x = st->disp_w - 1;
    if (st->cur_y >= st->disp_h)
        st->cur_y = st->disp_h - 1;
}

/* Post-fix behavior matching CoreServices/{Dock,SystemUIServer,loginwindow}. */
static void fixed_pointer_step(ptr_state_t *st, double rx, double ry, uint32_t flags) {
    int absolute = (flags & TEST_HID_OPT_ABSOLUTE) != 0;
    if (absolute && (rx != 0.0 || ry != 0.0)) {
        int max_x = (st->disp_w > 1) ? (st->disp_w - 1) : 0;
        int max_y = (st->disp_h > 1) ? (st->disp_h - 1) : 0;
        st->cur_x = (int)llround(rx * (double)max_x);
        st->cur_y = (int)llround(ry * (double)max_y);
        st->rel_carry_x = 0.0;
        st->rel_carry_y = 0.0;
        if (st->cur_x < 0)
            st->cur_x = 0;
        if (st->cur_y < 0)
            st->cur_y = 0;
        if (st->cur_x > max_x)
            st->cur_x = max_x;
        if (st->cur_y > max_y)
            st->cur_y = max_y;
    } else if (rx != 0.0 || ry != 0.0) {
        double sc = hm_clamp_scale(st->scale);
        st->rel_carry_x += hm_px_to_pt(rx, sc);
        st->rel_carry_y += hm_px_to_pt(ry, sc);
        int dx = (int)trunc(st->rel_carry_x);
        int dy = (int)trunc(st->rel_carry_y);
        st->cur_x += dx;
        st->cur_y += dy;
        st->rel_carry_x -= (double)dx;
        st->rel_carry_y -= (double)dy;
        if (st->cur_x < 0) {
            st->cur_x = 0;
            st->rel_carry_x = 0.0;
        }
        if (st->cur_y < 0) {
            st->cur_y = 0;
            st->rel_carry_y = 0.0;
        }
        if (st->cur_x >= st->disp_w) {
            st->cur_x = st->disp_w - 1;
            st->rel_carry_x = 0.0;
        }
        if (st->cur_y >= st->disp_h) {
            st->cur_y = st->disp_h - 1;
            st->rel_carry_y = 0.0;
        }
    }
}

static void init_from_compositor(ptr_state_t *st, int phys_cursor_x, int phys_cursor_y) {
    double sc = hm_clamp_scale(st->scale);
    st->cur_x = (int)llround(hm_px_to_pt((double)phys_cursor_x, sc));
    st->cur_y = (int)llround(hm_px_to_pt((double)phys_cursor_y, sc));
    if (st->cur_x < 0)
        st->cur_x = 0;
    if (st->cur_y < 0)
        st->cur_y = 0;
    if (st->cur_x >= st->disp_w)
        st->cur_x = st->disp_w - 1;
    if (st->cur_y >= st->disp_h)
        st->cur_y = st->disp_h - 1;
    st->rel_carry_x = 0.0;
    st->rel_carry_y = 0.0;
}

static void test_before_fix_fails(void) {
    /* Relative (1, 0) from center (640, 400) jumps to top-right corner (1279, 0). */
    ptr_state_t bad = {1280, 800, 1.0, 640, 400, 0.0, 0.0};
    legacy_pointer_step(&bad, 1.0, 0.0, 0);
    assert(bad.cur_x == 1279 && bad.cur_y == 0);

    /* Relative (0, 1) jumps to bottom-left corner (0, 799). */
    bad.cur_x = 640;
    bad.cur_y = 400;
    legacy_pointer_step(&bad, 0.0, 1.0, 0);
    assert(bad.cur_x == 0 && bad.cur_y == 799);

    /* At 2x HiDPI, 20 steps of (-1, 0) moves -20pt instead of -10pt (llround(-0.5) == -1). */
    ptr_state_t bad2x = {1280, 800, 2.0, 640, 400, 0.0, 0.0};
    for (int i = 0; i < 20; i++)
        legacy_pointer_step(&bad2x, -1.0, 0.0, 0);
    assert(bad2x.cur_x == 620);
    printf("PASS before_fix_failure_reproduced (corner_jump + 2x_double_speed)\n");
}

static void test_after_fix_1x_and_2x(void) {
    /* 1x: relative (1, 0) and (0, 1) move by +1pt without jumping to corners. */
    ptr_state_t s1 = {1280, 800, 1.0, 640, 400, 0.0, 0.0};
    fixed_pointer_step(&s1, 1.0, 0.0, 0);
    assert(s1.cur_x == 641 && s1.cur_y == 400);
    fixed_pointer_step(&s1, 0.0, 1.0, 0);
    assert(s1.cur_x == 641 && s1.cur_y == 401);

    /* 2x Retina: 20 steps of (1, 0) = +10pt exact via fractional carry. */
    ptr_state_t s2 = {1280, 800, 2.0, 640, 400, 0.0, 0.0};
    for (int i = 0; i < 20; i++)
        fixed_pointer_step(&s2, 1.0, 0.0, 0);
    assert(s2.cur_x == 650 && s2.cur_y == 400);
    assert(fabs(s2.rel_carry_x) < 1e-9);

    /* 2x Retina: 10 steps of (-1, -1) = -5pt exact. */
    for (int i = 0; i < 10; i++)
        fixed_pointer_step(&s2, -1.0, -1.0, 0);
    assert(s2.cur_x == 645 && s2.cur_y == 395);

    /* 2x Retina: odd 1px step carries 0.5pt; next 1px step completes +1pt. */
    fixed_pointer_step(&s2, 1.0, 0.0, 0);
    assert(s2.cur_x == 645 && fabs(s2.rel_carry_x - 0.5) < 1e-9);
    fixed_pointer_step(&s2, 1.0, 0.0, 0);
    assert(s2.cur_x == 646 && fabs(s2.rel_carry_x) < 1e-9);
    printf("PASS after_fix_relative_1x_and_2x_carry\n");
}

static void test_edge_clamp_and_absolute_reset(void) {
    /* Clamping at edges clears carry so reversing direction starts cleanly. */
    ptr_state_t st = {1280, 800, 2.0, 0, 0, 0.0, 0.0};
    fixed_pointer_step(&st, -5.0, -3.0, 0);
    assert(st.cur_x == 0 && st.cur_y == 0);
    assert(st.rel_carry_x == 0.0 && st.rel_carry_y == 0.0);

    st.cur_x = 1279;
    st.cur_y = 799;
    fixed_pointer_step(&st, 5.0, 3.0, 0);
    assert(st.cur_x == 1279 && st.cur_y == 799);
    assert(st.rel_carry_x == 0.0 && st.rel_carry_y == 0.0);

    /* Absolute event sets exact clamped position and clears stale carry. */
    st.rel_carry_x = 0.5;
    st.rel_carry_y = -0.5;
    fixed_pointer_step(&st, 0.5, 0.5, TEST_HID_OPT_ABSOLUTE);
    assert(st.cur_x == 640 && st.cur_y == 400);
    assert(st.rel_carry_x == 0.0 && st.rel_carry_y == 0.0);

    /* Out-of-range absolute coordinates clamp cleanly to [0, max]. */
    fixed_pointer_step(&st, -0.25, 1.5, TEST_HID_OPT_ABSOLUTE);
    assert(st.cur_x == 0 && st.cur_y == 799);
    printf("PASS edge_clamp_and_absolute_reset\n");
}

static void test_lock_unlock_cursor_sync(void) {
    /* At 2x Retina (2560x1600 phys -> 1280x800 pt), compositor cursor (1400, 900)
     * maps to logical (700, 450). */
    ptr_state_t st = {1280, 800, 2.0, 0, 0, 0.5, 0.5};
    init_from_compositor(&st, 1400, 900);
    assert(st.cur_x == 700 && st.cur_y == 450);
    assert(st.rel_carry_x == 0.0 && st.rel_carry_y == 0.0);

    /* Out-of-bounds compositor pixels clamp cleanly. */
    init_from_compositor(&st, 9999, -20);
    assert(st.cur_x == 1279 && st.cur_y == 0);
    printf("PASS lock_unlock_cursor_sync\n");
}

int main(void) {
    test_before_fix_fails();
    test_after_fix_1x_and_2x();
    test_edge_clamp_and_absolute_reset();
    test_lock_unlock_cursor_sync();
    printf("P1-LIVE-56-RELMOUSE-UNITTEST: PASS\n");
    return 0;
}
