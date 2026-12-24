/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p1_live44_zorder_bleed_test.c -- Host ASan/UBSan regression test for P1-LIVE-44
 * (QA-DESKTOP-30 / QA-DESKTOP-31: multi-window Z-order compositing bleed).
 *
 * Verifies:
 *   1. 3x multi-app Dock raise cycle (Atlas wid=264, System Settings wid=265,
 *      Alacritty wid=262) ending on Alacritty leaves Alacritty strictly topmost
 *      in back-to-front paint order and preserves focused-is-topmost invariant.
 *   2. Normal-window level/z_order drift recovery: if another normal window
 *      drifts to a higher level (< 20) or higher z_order, sls_focused_is_topmost_normal()
 *      detects the desync and sls_raise_app_zorder() restores strict topmost order.
 *   3. Opaque vs translucent pixel compositing: opaque normal windows without
 *      backdrop (e.g. Alacritty OpenGL IOSurface with alpha == 0 or alpha < 255)
 *      fully occlude underlying Atlas/Settings pixels across full and partial
 *      dirty rects, while translucent/backdrop windows preserve SrcOver blending
 *      and rounded-corner AA masks blend cleanly.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CARenderServerCore.h"

static int g_fails = 0;

static void check_eq_int(const char *label, int got, int want) {
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=%d want=%d\n", label, got, want);
        g_fails++;
    } else {
        printf("PASS %s (%d)\n", label, got);
    }
}

static void check_eq_u32(const char *label, uint32_t got, uint32_t want) {
    if (got != want) {
        fprintf(stderr, "FAIL %s: got=0x%08x want=0x%08x\n", label, got, want);
        g_fails++;
    } else {
        printf("PASS %s (0x%08x)\n", label, got);
    }
}

static void test_dock_raise_cycle_and_paint_order(void) {
    sls_zorder_item_t wins[4] = {
        /* wid, app_id, level, z_order, onscreen, minimized, closed, menubar_extra, has_surface */
        {262u, 1001u, 0, 10u, 1, 0, 0, 0, 1}, /* Alacritty */
        {264u, 1002u, 0, 11u, 1, 0, 0, 0, 1}, /* Atlas */
        {265u, 1003u, 0, 12u, 1, 0, 0, 0, 1}, /* System Settings */
        {300u, 1004u, 25, 5u, 1, 0, 0, 0, 1}, /* Dock / floating chrome (level >= 20) */
    };
    uint64_t next_z = 20u;

    /* 3x Dock raise cycle: Atlas -> Settings -> Alacritty */
    for (int cycle = 0; cycle < 3; cycle++) {
        check_eq_int("raise_atlas", sls_raise_app_zorder(wins, 4, 264u, &next_z), 1);
        check_eq_int("atlas_topmost", sls_focused_is_topmost_normal(wins, 4, 264u), 1);

        check_eq_int("raise_settings", sls_raise_app_zorder(wins, 4, 265u, &next_z), 1);
        check_eq_int("settings_topmost", sls_focused_is_topmost_normal(wins, 4, 265u), 1);

        check_eq_int("raise_alacritty", sls_raise_app_zorder(wins, 4, 262u, &next_z), 1);
        check_eq_int("alacritty_topmost", sls_focused_is_topmost_normal(wins, 4, 262u), 1);
    }

    /* Sort back-to-front and verify paint order: Atlas/Settings before Alacritty, Dock last. */
    sls_zorder_item_t sorted[4];
    memcpy(sorted, wins, sizeof(wins));
    sls_sort_zorder_back_to_front(sorted, 4);
    check_eq_u32("paint_0_atlas", sorted[0].wid, 264u);
    check_eq_u32("paint_1_settings", sorted[1].wid, 265u);
    check_eq_u32("paint_2_alacritty", sorted[2].wid, 262u);
    check_eq_u32("paint_3_dock", sorted[3].wid, 300u);
}

static void test_zorder_and_level_drift_recovery(void) {
    sls_zorder_item_t wins[4] = {
        {262u, 1001u, 0, 50u, 1, 0, 0, 0, 1}, /* Alacritty (focused, level 0) */
        {264u, 1002u, 3, 40u, 1, 0, 0, 0, 1}, /* Atlas drifted to normal level 3 */
        {265u, 1003u, 0, 60u, 1, 0, 0, 0, 1}, /* Settings drifted to higher z_order */
        {266u, 1001u, 0, 45u, 1, 0, 0, 0, 1}, /* Alacritty secondary sibling window */
    };
    uint64_t next_z = 60u;

    /* Desync must be detected before recovery. */
    check_eq_int("drift_detected", sls_focused_is_topmost_normal(wins, 4, 262u), 0);

    /* Re-raising focused Alacritty normalizes level & raises sibling + target above all. */
    check_eq_int("recover_raise", sls_raise_app_zorder(wins, 4, 262u, &next_z), 1);
    check_eq_int("recovered_topmost", sls_focused_is_topmost_normal(wins, 4, 262u), 1);

    sls_zorder_item_t sorted[4];
    memcpy(sorted, wins, sizeof(wins));
    sls_sort_zorder_back_to_front(sorted, 4);
    /* Alacritty sibling (266) and Alacritty main (262) must paint last, with 262 strictly last. */
    check_eq_u32("recovered_paint_2_sibling", sorted[2].wid, 266u);
    check_eq_u32("recovered_paint_3_alacritty", sorted[3].wid, 262u);
}

static void test_opaque_occlusion_and_dirty_rect_compositing(void) {
    check_eq_int("force_opaque_normal", ca_window_should_force_opaque(1, 0), 1);
    check_eq_int("force_opaque_with_backdrop", ca_window_should_force_opaque(1, 1), 0);
    check_eq_int("force_opaque_translucent", ca_window_should_force_opaque(0, 0), 0);

    /* Simulate a 4x4 dirty rect over Atlas (red 0xFFFF0000) & Settings (blue 0xFF0000FF)
     * with frontmost opaque Alacritty GL pixels whose alpha byte is 0x00 or 0x80. */
    uint32_t fb[16];
    const uint32_t atlas_px = 0xffff0000u;    /* opaque red */
    const uint32_t settings_px = 0xff0000ffu; /* opaque blue */
    const uint32_t alacritty_a0 = 0x00181a1fu;
    const uint32_t alacritty_a80 = 0x80181a1fu;
    const uint32_t expected_opaque = 0xff181a1fu;

    for (int i = 0; i < 16; i++) {
        /* Back-to-front: wallpaper -> Atlas (top half) / Settings (bottom half) -> Alacritty */
        uint32_t bg = (i < 8) ? atlas_px : settings_px;
        uint32_t sp = (i & 1) ? alacritty_a80 : alacritty_a0;
        fb[i] = ca_composite_surface_pixel_bgra(bg, sp, ca_window_should_force_opaque(1, 0), 256u);
    }
    check_eq_u32("opaque_a0_over_atlas", fb[0], expected_opaque);
    check_eq_u32("opaque_a80_over_atlas", fb[1], expected_opaque);
    check_eq_u32("opaque_a0_over_settings", fb[8], expected_opaque);
    check_eq_u32("opaque_a80_over_settings", fb[9], expected_opaque);

    /* Rounded-corner AA coverage (eff_alpha_u8=128) on opaque window blends smoothly. */
    uint32_t aa_px = ca_composite_surface_pixel_bgra(0xffff0000u, 0x000000ffu, 1, 128u);
    uint32_t aa_r = (aa_px >> 16) & 0xffu;
    uint32_t aa_b = aa_px & 0xffu;
    check_eq_int("opaque_aa_blends_red", (aa_r >= 125u && aa_r <= 130u) ? 1 : 0, 1);
    check_eq_int("opaque_aa_blends_blue", (aa_b >= 126u && aa_b <= 130u) ? 1 : 0, 1);

    /* Translucent / backdrop window (force_opaque=0) preserves SrcOver alpha semantics. */
    check_eq_u32("translucent_a0_preserves_dst",
                 ca_composite_surface_pixel_bgra(atlas_px, 0x00181a1fu, 0, 256u), atlas_px);
    uint32_t blend_px = ca_composite_surface_pixel_bgra(0xffff0000u, 0x80000080u, 0, 256u);
    uint32_t br = (blend_px >> 16) & 0xffu;
    uint32_t bb = blend_px & 0xffu;
    check_eq_int("translucent_a80_red", (br >= 125u && br <= 130u) ? 1 : 0, 1);
    check_eq_int("translucent_a80_blue", (bb == 128u) ? 1 : 0, 1);
}

int main(void) {
    test_dock_raise_cycle_and_paint_order();
    test_zorder_and_level_drift_recovery();
    test_opaque_occlusion_and_dirty_rect_compositing();
    if (g_fails != 0) {
        fprintf(stderr, "p1_live44_zorder_bleed_test: %d failure(s)\n", g_fails);
        return 1;
    }
    printf("p1_live44_zorder_bleed_test: ALL PASS\n");
    return 0;
}
