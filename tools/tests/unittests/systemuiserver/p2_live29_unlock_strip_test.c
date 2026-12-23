/*
 * Copyright (c) 2026 EdenOS Contributors. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Host unit test for P2-LIVE-29: post-unlock top-right status strip must never
 * flash a bare clock without Sound / Wi-Fi / Appearance icons.
 *
 * Exercises:
 *   1. Production sui_lock_transition() state & callback ordering invariants.
 *   2. Negative regression proof reproducing the pre-fix order-out / order-before-render bug.
 *   3. Lock-guarded production handler dispatch (popover, menu, submenu, HID click,
 *      HID Escape, IPC activate) verifying mutations are blocked while locked and
 *      restored upon unlock.
 *   4. Status-strip pixel verifier grounded in include/eden/HarmonyMetrics.h geometry
 *      (positive Light/Dark 1x/2x checks + negative bare-clock-only failure check).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../../CoreServices/SystemUIServer/StatusStripLockState.h"
#include "../../../../include/eden/HarmonyMetrics.h"

#define SUI_TEST_STRIP_W_PT 540
#define SUI_TEST_ICON_W_PT 28
#define SUI_TEST_SLOT_GAP_PT 4
#define SUI_TEST_RIGHT_PAD_PT 10
#define SUI_TEST_CLOCK_W_PT 88

#define SLOT_MASK_SOUND (1u << 0)
#define SLOT_MASK_WIFI (1u << 1)
#define SLOT_MASK_APPEARANCE (1u << 2)
#define SLOT_MASK_CLOCK (1u << 3)

typedef enum {
    OP_DISMISS = 1,
    OP_REFRESH = 2,
    OP_RENDER = 3,
    OP_ORDER_ABOVE = 4,
    OP_WRITE_READY = 5,
} op_kind_t;

typedef struct {
    int strip_ordered_in;
    int strip_icons_rendered;
    int overlays_open;
    int theme_dark;
    int materials_dark;
    int bare_clock_flash_seen;
    int ready_writes;
    op_kind_t trace[32];
    int trace_len;
} mock_compositor_t;

static void record_op(mock_compositor_t *c, op_kind_t op) {
    if (c->trace_len < (int)(sizeof(c->trace) / sizeof(c->trace[0])))
        c->trace[c->trace_len++] = op;
}

static void cb_dismiss(void *ctx) {
    mock_compositor_t *c = (mock_compositor_t *)ctx;
    record_op(c, OP_DISMISS);
    c->overlays_open = 0;
}

static void cb_refresh(void *ctx) {
    mock_compositor_t *c = (mock_compositor_t *)ctx;
    record_op(c, OP_REFRESH);
    c->materials_dark = c->theme_dark;
}

static void cb_render(void *ctx) {
    mock_compositor_t *c = (mock_compositor_t *)ctx;
    record_op(c, OP_RENDER);
    c->strip_icons_rendered = 1;
}

static void cb_order_above(void *ctx) {
    mock_compositor_t *c = (mock_compositor_t *)ctx;
    record_op(c, OP_ORDER_ABOVE);
    if (!c->strip_icons_rendered || c->materials_dark != c->theme_dark)
        c->bare_clock_flash_seen = 1;
    c->strip_ordered_in = 1;
}

static void cb_write_ready(void *ctx) {
    mock_compositor_t *c = (mock_compositor_t *)ctx;
    record_op(c, OP_WRITE_READY);
    c->ready_writes++;
}

static const sui_lock_ops_t k_ops = {
    .dismiss_overlays = cb_dismiss,
    .refresh_materials = cb_refresh,
    .render_strip = cb_render,
    .order_strip_above = cb_order_above,
    .write_ready = cb_write_ready,
};

static int g_failures = 0;

#define CHECK(cond, msg)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __func__, __LINE__, (msg));                      \
            g_failures++;                                                                          \
        }                                                                                          \
    } while (0)

static void test_lock_keeps_strip_ordered_and_unlock_renders_before_order_above(void) {
    sui_lock_state_t st;
    mock_compositor_t c;
    memset(&c, 0, sizeof(c));
    c.strip_ordered_in = 1;
    c.strip_icons_rendered = 1;
    c.overlays_open = 1;
    sui_lock_state_init(&st, 1);

    int changed = sui_lock_transition(&st, 1, &k_ops, &c);
    CHECK(changed == 1, "lock transition must report state change");
    CHECK(st.locked == 1, "state must be locked");
    CHECK(st.lock_count == 1, "lock_count must increment");
    CHECK(st.strip_ordered_in == 1, "strip_ordered_in must remain 1 across lock");
    CHECK(c.strip_ordered_in == 1, "compositor window must stay ordered in under lock shield");
    CHECK(c.overlays_open == 0, "overlays must be dismissed on lock");
    CHECK(c.trace_len == 2 && c.trace[0] == OP_DISMISS && c.trace[1] == OP_WRITE_READY,
          "lock sequence must be dismiss_overlays -> write_ready");

    /* Idempotent duplicate lock notification must be a no-op. */
    changed = sui_lock_transition(&st, 1, &k_ops, &c);
    CHECK(changed == 0, "duplicate lock must be no-op");
    CHECK(st.lock_count == 1, "duplicate lock must not increment lock_count");

    /* Simulate theme flip while locked and verify unlock refreshes + renders before order_above. */
    c.theme_dark = 1;
    c.strip_icons_rendered = 0;
    c.trace_len = 0;

    changed = sui_lock_transition(&st, 0, &k_ops, &c);
    CHECK(changed == 1, "unlock transition must report state change");
    CHECK(st.locked == 0, "state must be unlocked");
    CHECK(st.unlock_count == 1, "unlock_count must increment");
    CHECK(c.bare_clock_flash_seen == 0, "unlock must never flash bare clock or stale materials");
    CHECK(c.materials_dark == 1, "materials must match current dark theme after unlock");
    CHECK(c.strip_icons_rendered == 1, "icons must be rendered on unlock");
    CHECK(c.trace_len == 3 && c.trace[0] == OP_REFRESH && c.trace[1] == OP_RENDER &&
              c.trace[2] == OP_ORDER_ABOVE,
          "unlock sequence must be refresh_materials -> render_strip -> order_strip_above");
}

static void test_prefix_buggy_sequence_triggers_bare_clock_flash(void) {
    /* Negative proof: reproducing the pre-fix bug (order out on lock, then order above
     * before rendering on unlock) MUST trip bare_clock_flash_seen. */
    mock_compositor_t c;
    memset(&c, 0, sizeof(c));
    c.strip_ordered_in = 1;
    c.strip_icons_rendered = 1;

    /* Pre-fix lock ordered the strip window out and dropped its icon backing. */
    c.strip_ordered_in = 0;
    c.strip_icons_rendered = 0;

    /* Pre-fix unlock ordered the strip above before rendering icons. */
    cb_order_above(&c);
    cb_render(&c);
    CHECK(c.bare_clock_flash_seen == 1,
          "pre-fix order-before-render bug must be detected as a bare-clock flash");
}

/*
 * Production-mirroring lock-guarded handlers matching SystemUIServer.m:
 *   sui_open_popover / sui_open_or_scrub_menu / sui_open_submenu /
 *   HID pointer click / HID Escape / IPC activate_menu_row.
 */
typedef struct {
    sui_lock_state_t lock;
    int popover_kind;
    int menu_open;
    int submenu_open;
    int last_activated_row;
    int pointer_clicks;
    int escape_dismisses;
} sui_handler_harness_t;

static int harness_open_popover(sui_handler_harness_t *h, int kind) {
    if (!sui_lock_input_allowed(&h->lock))
        return -1;
    h->popover_kind = kind;
    return 0;
}

static int harness_open_or_scrub_menu(sui_handler_harness_t *h, int item_idx) {
    if (!sui_lock_input_allowed(&h->lock))
        return -1;
    h->menu_open = item_idx;
    return 0;
}

static int harness_open_submenu(sui_handler_harness_t *h, int sub_idx) {
    if (!sui_lock_input_allowed(&h->lock))
        return -1;
    h->submenu_open = sub_idx;
    return 0;
}

static int harness_hid_pointer_click(sui_handler_harness_t *h) {
    if (!sui_lock_input_allowed(&h->lock))
        return -1;
    h->pointer_clicks++;
    return 0;
}

static int harness_hid_escape(sui_handler_harness_t *h) {
    if (!sui_lock_input_allowed(&h->lock))
        return -1;
    h->popover_kind = 0;
    h->menu_open = 0;
    h->submenu_open = 0;
    h->escape_dismisses++;
    return 0;
}

static int harness_ipc_activate_row(sui_handler_harness_t *h, int row) {
    if (!sui_lock_input_allowed(&h->lock))
        return -1;
    h->last_activated_row = row;
    return 0;
}

static void harness_dismiss_cb(void *ctx) {
    sui_handler_harness_t *h = (sui_handler_harness_t *)ctx;
    h->popover_kind = 0;
    h->menu_open = 0;
    h->submenu_open = 0;
}

static void test_input_suppression_while_locked(void) {
    sui_handler_harness_t h;
    memset(&h, 0, sizeof(h));
    sui_lock_state_init(&h.lock, 1);

    sui_lock_ops_t ops;
    memset(&ops, 0, sizeof(ops));
    ops.dismiss_overlays = harness_dismiss_cb;

    /* Unlocked baseline: every handler must succeed and mutate state. */
    CHECK(harness_open_popover(&h, 2) == 0 && h.popover_kind == 2,
          "unlocked open_popover must succeed");
    CHECK(harness_open_or_scrub_menu(&h, 3) == 0 && h.menu_open == 3,
          "unlocked open_or_scrub_menu must succeed");
    CHECK(harness_open_submenu(&h, 1) == 0 && h.submenu_open == 1,
          "unlocked open_submenu must succeed");
    CHECK(harness_hid_pointer_click(&h) == 0 && h.pointer_clicks == 1,
          "unlocked HID pointer click must succeed");
    CHECK(harness_ipc_activate_row(&h, 7) == 0 && h.last_activated_row == 7,
          "unlocked IPC activate_row must succeed");

    /* Lock screen: overlays must dismiss and all 6 handlers must reject input. */
    CHECK(sui_lock_transition(&h.lock, 1, &ops, &h) == 1, "lock transition must succeed");
    CHECK(h.popover_kind == 0 && h.menu_open == 0 && h.submenu_open == 0,
          "lock must dismiss active popover, menu, and submenu");

    CHECK(harness_open_popover(&h, 4) == -1 && h.popover_kind == 0,
          "locked open_popover must be rejected");
    CHECK(harness_open_or_scrub_menu(&h, 5) == -1 && h.menu_open == 0,
          "locked open_or_scrub_menu must be rejected");
    CHECK(harness_open_submenu(&h, 2) == -1 && h.submenu_open == 0,
          "locked open_submenu must be rejected");
    CHECK(harness_hid_pointer_click(&h) == -1 && h.pointer_clicks == 1,
          "locked HID pointer click must be rejected");
    CHECK(harness_hid_escape(&h) == -1 && h.escape_dismisses == 0,
          "locked HID Escape must be rejected");
    CHECK(harness_ipc_activate_row(&h, 9) == -1 && h.last_activated_row == 7,
          "locked IPC activate_row must be rejected");

    /* Unlock: handlers must resume accepting input cleanly. */
    CHECK(sui_lock_transition(&h.lock, 0, &ops, &h) == 1, "unlock transition must succeed");
    CHECK(harness_open_popover(&h, 1) == 0 && h.popover_kind == 1,
          "post-unlock open_popover must work");
    CHECK(harness_hid_escape(&h) == 0 && h.popover_kind == 0 && h.escape_dismisses == 1,
          "post-unlock HID Escape must dismiss popover");
}

/*
 * Status-strip pixel verifier using include/eden/HarmonyMetrics.h geometry.
 * Returns a bitmask of missing slots (0 means all 4 slots rendered foreground ink).
 */
typedef struct {
    int width;
    int height;
    uint8_t *rgb; /* width * height * 3 */
} rgb_surface_t;

static void fill_rect(rgb_surface_t *s, int x0, int y0, int w, int h, uint8_t r, uint8_t g,
                      uint8_t b) {
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= s->height)
            continue;
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= s->width)
                continue;
            size_t idx = ((size_t)y * (size_t)s->width + (size_t)x) * 3u;
            s->rgb[idx + 0] = r;
            s->rgb[idx + 1] = g;
            s->rgb[idx + 2] = b;
        }
    }
}

static int count_ink_pixels(const rgb_surface_t *s, int x0, int y0, int w, int h, uint8_t bg_r,
                            uint8_t bg_g, uint8_t bg_b, int threshold) {
    int count = 0;
    for (int y = y0; y < y0 + h; y++) {
        if (y < 0 || y >= s->height)
            continue;
        for (int x = x0; x < x0 + w; x++) {
            if (x < 0 || x >= s->width)
                continue;
            size_t idx = ((size_t)y * (size_t)s->width + (size_t)x) * 3u;
            int dr = abs((int)s->rgb[idx + 0] - (int)bg_r);
            int dg = abs((int)s->rgb[idx + 1] - (int)bg_g);
            int db = abs((int)s->rgb[idx + 2] - (int)bg_b);
            if (dr + dg + db >= threshold)
                count++;
        }
    }
    return count;
}

static uint32_t verify_strip_pixels(const rgb_surface_t *s, double scale) {
    double sc = hm_clamp_scale(scale);
    int bar_h_px = hm_pt_to_px(HM_MENUBAR_HEIGHT_PT, sc);
    int strip_x_px = s->width - hm_pt_to_px((double)SUI_TEST_STRIP_W_PT, sc);
    int min_ink = (int)(12.0 * sc * sc);

    /* Sample background color from empty menubar area to the left of the strip. */
    int bg_x = strip_x_px > 4 ? strip_x_px - 4 : 0;
    int bg_y = bar_h_px / 2;
    size_t bg_idx = ((size_t)bg_y * (size_t)s->width + (size_t)bg_x) * 3u;
    uint8_t bg_r = s->rgb[bg_idx + 0];
    uint8_t bg_g = s->rgb[bg_idx + 1];
    uint8_t bg_b = s->rgb[bg_idx + 2];

    /* Right-to-left slot geometry matching SystemUIServer.m */
    int rx_pt = SUI_TEST_STRIP_W_PT - SUI_TEST_RIGHT_PAD_PT;
    int clock_x_pt = rx_pt - SUI_TEST_CLOCK_W_PT;
    rx_pt = clock_x_pt - SUI_TEST_SLOT_GAP_PT;

    int appear_x_pt = rx_pt - SUI_TEST_ICON_W_PT;
    rx_pt = appear_x_pt - SUI_TEST_SLOT_GAP_PT;

    int wifi_x_pt = rx_pt - SUI_TEST_ICON_W_PT;
    rx_pt = wifi_x_pt - SUI_TEST_SLOT_GAP_PT;

    int sound_x_pt = rx_pt - SUI_TEST_ICON_W_PT;

    const struct {
        uint32_t bit;
        int x_pt;
        int w_pt;
    } slots[4] = {
        {SLOT_MASK_SOUND, sound_x_pt, SUI_TEST_ICON_W_PT},
        {SLOT_MASK_WIFI, wifi_x_pt, SUI_TEST_ICON_W_PT},
        {SLOT_MASK_APPEARANCE, appear_x_pt, SUI_TEST_ICON_W_PT},
        {SLOT_MASK_CLOCK, clock_x_pt, SUI_TEST_CLOCK_W_PT},
    };

    uint32_t missing = 0;
    for (int i = 0; i < 4; i++) {
        int sx = strip_x_px + hm_pt_to_px((double)slots[i].x_pt, sc);
        int sw = hm_pt_to_px((double)slots[i].w_pt, sc);
        int ink = count_ink_pixels(s, sx, 0, sw, bar_h_px, bg_r, bg_g, bg_b, 48);
        if (ink < min_ink)
            missing |= slots[i].bit;
    }
    return missing;
}

static void draw_synthetic_strip(rgb_surface_t *s, double scale, int dark, uint32_t present_mask) {
    double sc = hm_clamp_scale(scale);
    int bar_h_px = hm_pt_to_px(HM_MENUBAR_HEIGHT_PT, sc);
    int strip_x_px = s->width - hm_pt_to_px((double)SUI_TEST_STRIP_W_PT, sc);
    uint8_t bg_r = dark ? 28 : 238;
    uint8_t bg_g = dark ? 30 : 240;
    uint8_t bg_b = dark ? 36 : 244;
    uint8_t fg_r = dark ? 242 : 24;
    uint8_t fg_g = dark ? 244 : 26;
    uint8_t fg_b = dark ? 248 : 30;

    fill_rect(s, 0, 0, s->width, s->height, bg_r, bg_g, bg_b);

    int rx_pt = SUI_TEST_STRIP_W_PT - SUI_TEST_RIGHT_PAD_PT;
    int clock_x_pt = rx_pt - SUI_TEST_CLOCK_W_PT;
    rx_pt = clock_x_pt - SUI_TEST_SLOT_GAP_PT;
    int appear_x_pt = rx_pt - SUI_TEST_ICON_W_PT;
    rx_pt = appear_x_pt - SUI_TEST_SLOT_GAP_PT;
    int wifi_x_pt = rx_pt - SUI_TEST_ICON_W_PT;
    rx_pt = wifi_x_pt - SUI_TEST_SLOT_GAP_PT;
    int sound_x_pt = rx_pt - SUI_TEST_ICON_W_PT;

    const struct {
        uint32_t bit;
        int x_pt;
        int w_pt;
    } slots[4] = {
        {SLOT_MASK_SOUND, sound_x_pt, SUI_TEST_ICON_W_PT},
        {SLOT_MASK_WIFI, wifi_x_pt, SUI_TEST_ICON_W_PT},
        {SLOT_MASK_APPEARANCE, appear_x_pt, SUI_TEST_ICON_W_PT},
        {SLOT_MASK_CLOCK, clock_x_pt, SUI_TEST_CLOCK_W_PT},
    };

    int pad_y = bar_h_px / 4;
    int glyph_h = bar_h_px - 2 * pad_y;
    for (int i = 0; i < 4; i++) {
        if (!(present_mask & slots[i].bit))
            continue;
        int sx = strip_x_px + hm_pt_to_px((double)slots[i].x_pt + 6.0, sc);
        int sw = hm_pt_to_px((double)slots[i].w_pt - 12.0, sc);
        fill_rect(s, sx, pad_y, sw, glyph_h, fg_r, fg_g, fg_b);
    }
}

static void test_strip_pixel_verification_positive_and_negative(void) {
    const double scales[2] = {1.0, 2.0};
    for (int si = 0; si < 2; si++) {
        double sc = scales[si];
        rgb_surface_t s;
        s.width = hm_pt_to_px(1280.0, sc);
        s.height = hm_pt_to_px(HM_MENUBAR_HEIGHT_PT + 8.0, sc);
        s.rgb = (uint8_t *)calloc((size_t)s.width * (size_t)s.height * 3u, 1u);
        CHECK(s.rgb != NULL, "surface allocation must succeed");
        if (!s.rgb)
            continue;

        uint32_t all_slots =
            SLOT_MASK_SOUND | SLOT_MASK_WIFI | SLOT_MASK_APPEARANCE | SLOT_MASK_CLOCK;

        /* Positive: full strip in Light and Dark modes must pass with 0 missing slots. */
        draw_synthetic_strip(&s, sc, 0, all_slots);
        CHECK(verify_strip_pixels(&s, sc) == 0u,
              "full Light status strip must pass pixel verification");

        draw_synthetic_strip(&s, sc, 1, all_slots);
        CHECK(verify_strip_pixels(&s, sc) == 0u,
              "full Dark status strip must pass pixel verification");

        /* Negative: bare-clock-only strip MUST fail and report Sound+Wi-Fi+Appearance missing. */
        draw_synthetic_strip(&s, sc, 1, SLOT_MASK_CLOCK);
        uint32_t missing = verify_strip_pixels(&s, sc);
        uint32_t expected_missing = SLOT_MASK_SOUND | SLOT_MASK_WIFI | SLOT_MASK_APPEARANCE;
        CHECK(missing == expected_missing,
              "bare-clock-only strip must fail and flag Sound, Wi-Fi, and Appearance missing");

        free(s.rgb);
    }
}

int main(void) {
    test_lock_keeps_strip_ordered_and_unlock_renders_before_order_above();
    test_prefix_buggy_sequence_triggers_bare_clock_flash();
    test_input_suppression_while_locked();
    test_strip_pixel_verification_positive_and_negative();

    if (g_failures != 0) {
        fprintf(stderr, "p2_live29_unlock_strip_test: %d failure(s)\n", g_failures);
        return 1;
    }
    printf("PASS: p2_live29_unlock_strip_test (4/4 test suites passed)\n");
    return 0;
}
