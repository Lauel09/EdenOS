/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host ASan/UBSan test for PR 3 Dock layout, positions, auto-hide, divider, and recents:
 *  1. Bottom, Left, and Right orientation metrics + shrink-to-fit when full.
 *  2. Preferences defaults, clamping, magnification boost, and orientation strings.
 *  3. Auto-hide state machine (120 ms edge delay, smooth reveal/hide, off-edge slide).
 *  4. Divider hit-test and drag-to-resize on Bottom, Left, and Right.
 *  5. Recent applications MRU ring (max 3, deduplication, removal).
 */

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "DockLayoutMath.h"
#include "DockPrefs.h"

static void test_positions_and_shrink_to_fit(void) {
    dock_orientation_t orients[3] = {DOCK_ORIENT_BOTTOM, DOCK_ORIENT_LEFT, DOCK_ORIENT_RIGHT};
    for (int oi = 0; oi < 3; oi++) {
        dock_layout_metrics_t m;
        /* 28 tiles (full Dock) on 1280x800 @ 1x must shrink to fit within screen bounds */
        dock_layout_compute_metrics_orient(orients[oi], 1280, 800, 1.0, NULL, 28, 2, 64.0, 0.45f,
                                           &m);
        assert(m.orientation == orients[oi]);
        assert(m.tile_base_px < 64); /* shrunk from 64pt */
        assert(m.dock_x >= 0 && m.dock_y >= 0);
        assert(m.dock_x + m.dock_w <= 1280);
        assert(m.dock_y + m.dock_h <= 800);
        if (orients[oi] == DOCK_ORIENT_LEFT)
            assert(m.dock_x < 64);
        if (orients[oi] == DOCK_ORIENT_RIGHT)
            assert(m.dock_x + m.dock_w >= 1200);
    }
    printf("PASS test_positions_and_shrink_to_fit (bottom/left/right 28-tile shrink)\n");
}

static void test_prefs_clamping_and_mag_boost(void) {
    dock_prefs_t p;
    dock_prefs_init_defaults(&p);
    assert(p.orientation == DOCK_ORIENT_BOTTOM);
    assert(p.tile_size_pt == DOCK_TILE_SIZE_DEFAULT_PT);
    assert(p.magnification == 1);
    assert(dock_prefs_mag_boost(&p) > 0.4f);

    p.magnification = 0;
    assert(dock_prefs_mag_boost(&p) == 0.0f);

    p.magnification = 1;
    p.tile_size_pt = 4.0;
    p.large_size_pt = 999.0;
    dock_prefs_clamp(&p);
    assert(p.tile_size_pt == DOCK_TILE_SIZE_MIN_PT);
    assert(p.large_size_pt == DOCK_TILE_SIZE_MAX_PT);

    assert(dock_prefs_orient_from_str("left") == DOCK_ORIENT_LEFT);
    assert(dock_prefs_orient_from_str("right") == DOCK_ORIENT_RIGHT);
    assert(dock_prefs_orient_from_str("bottom") == DOCK_ORIENT_BOTTOM);
    assert(strcmp(dock_prefs_orient_to_str(DOCK_ORIENT_LEFT), "left") == 0);
    printf("PASS test_prefs_clamping_and_mag_boost\n");
}

static void test_autohide_edge_delay_and_slide(void) {
    dock_autohide_state_t ah;
    dock_autohide_init(&ah, 1);
    assert(ah.reveal_current == 0.0);
    assert(!dock_autohide_is_active(&ah));

    /* Bottom edge detection */
    assert(dock_autohide_pointer_at_edge(DOCK_ORIENT_BOTTOM, 1920, 1080, 960, 1079));
    assert(!dock_autohide_pointer_at_edge(DOCK_ORIENT_BOTTOM, 1920, 1080, 960, 1000));
    assert(dock_autohide_pointer_at_edge(DOCK_ORIENT_LEFT, 1920, 1080, 1, 500));
    assert(dock_autohide_pointer_at_edge(DOCK_ORIENT_RIGHT, 1920, 1080, 1918, 500));

    /* Brush edge for 50 ms (< 120 ms delay) -> must NOT reveal yet */
    uint64_t t = 1000000000ULL;
    assert(dock_autohide_update(&ah, 1, true, false, false, t));
    assert(dock_autohide_is_active(&ah));
    (void)dock_autohide_step(&ah, 0.016, t + 50000000ULL);
    assert(ah.reveal_target == 0.0);

    /* Dwell >= 120 ms at edge -> reveals smoothly to 1.0 */
    assert(dock_autohide_step(&ah, 0.016, t + DOCK_AUTOHIDE_DELAY_NS + 1000ULL));
    assert(ah.reveal_target == 1.0);
    for (int f = 0; f < 40; f++) {
        t += 16666667ULL;
        (void)dock_autohide_step(&ah, 1.0 / 60.0, t + DOCK_AUTOHIDE_DELAY_NS);
    }
    assert(ah.reveal_current == 1.0);
    assert(!dock_autohide_is_active(&ah));
    assert(dock_autohide_offset_px(DOCK_ORIENT_BOTTOM, 1.0, 120) == 0);

    /* Move pointer away -> hides smoothly back to 0.0 */
    assert(dock_autohide_update(&ah, 1, false, false, false, t + 200000000ULL));
    for (int f = 0; f < 40; f++)
        (void)dock_autohide_step(&ah, 1.0 / 60.0, t + 300000000ULL);
    assert(ah.reveal_current == 0.0);
    assert(dock_autohide_offset_px(DOCK_ORIENT_BOTTOM, 0.0, 120) == 120);
    assert(dock_autohide_offset_px(DOCK_ORIENT_LEFT, 0.0, 120) == -120);
    assert(dock_autohide_offset_px(DOCK_ORIENT_RIGHT, 0.0, 120) == 120);
    printf("PASS test_autohide_edge_delay_and_slide\n");
}

static void test_divider_hit_and_drag_resize(void) {
    int groups[] = {0, 0, 0, 2, 2};
    dock_layout_metrics_t m;
    dock_layout_compute_metrics_orient(DOCK_ORIENT_BOTTOM, 1920, 1080, 1.0, NULL, 5, 1, 48.0, 0.45f,
                                       &m);
    dock_layout_tile_t tiles[5];
    dock_layout_rect_t pill, rest;
    dock_layout_compute_tiles_anim(&m, groups, 5, 0.0f, -1.0f, tiles, &pill, &rest);

    int sep_x = m.dock_x + (tiles[2].local_x + tiles[3].local_x) / 2;
    int pill_cy = m.dock_y + pill.y + pill.h / 2;
    assert(dock_divider_hit(&m, tiles, 5, &pill, sep_x, pill_cy));
    assert(!dock_divider_hit(&m, tiles, 5, &pill, m.dock_x + tiles[0].local_x, pill_cy));

    /* Drag divider UP by 24pt on Bottom -> tile size grows from 48 to 72 */
    dock_divider_state_t div;
    memset(&div, 0, sizeof(div));
    dock_divider_begin_drag(&div, DOCK_ORIENT_BOTTOM, sep_x, pill_cy, 48.0);
    double grown = dock_divider_update_drag(&div, DOCK_ORIENT_BOTTOM, 1.0, sep_x, pill_cy - 24);
    assert(fabs(grown - 72.0) < 0.01);

    /* Drag divider RIGHT by 20pt on Left -> tile size grows from 48 to 68 */
    dock_divider_begin_drag(&div, DOCK_ORIENT_LEFT, 60, 400, 48.0);
    double left_grown = dock_divider_update_drag(&div, DOCK_ORIENT_LEFT, 1.0, 80, 400);
    assert(fabs(left_grown - 68.0) < 0.01);
    dock_divider_end_drag(&div);
    assert(!div.dragging);
    printf("PASS test_divider_hit_and_drag_resize\n");
}

static void test_recent_apps_ring(void) {
    char recents[DOCK_MAX_RECENTS][256];
    int count = 0;

    dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/A.app");
    dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/B.app");
    dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/C.app");
    dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/D.app");
    assert(count == 3);
    assert(strcmp(recents[0], "/Applications/D.app") == 0);
    assert(strcmp(recents[1], "/Applications/C.app") == 0);
    assert(strcmp(recents[2], "/Applications/B.app") == 0);

    /* Re-recording B moves it to MRU slot 0 without duplicating */
    dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/B.app");
    assert(count == 3);
    assert(strcmp(recents[0], "/Applications/B.app") == 0);
    assert(strcmp(recents[1], "/Applications/D.app") == 0);

    dock_recents_remove(recents, &count, "/Applications/D.app");
    assert(count == 2);
    assert(strcmp(recents[0], "/Applications/B.app") == 0);
    assert(strcmp(recents[1], "/Applications/C.app") == 0);
    printf("PASS test_recent_apps_ring\n");
}

static void test_popup_rect_left_right_beside_icon(void) {
    /* Review #12: on Left and Right, popups must open beside the icon, not above bottom. */
    int groups[] = {0, 0, 0, 2, 2};
    dock_layout_metrics_t ml, mr;
    dock_layout_tile_t tl[5], tr[5];
    dock_layout_rect_t pill, rest, pop;

    dock_layout_compute_metrics_orient(DOCK_ORIENT_LEFT, 1920, 1080, 1.0, NULL, 5, 1, 48.0, 0.45f,
                                       &ml);
    dock_layout_compute_tiles_anim(&ml, groups, 5, 0.0f, -1.0f, tl, &pill, &rest);
    int anchor_yl = ml.dock_y + tl[1].local_y;
    dock_layout_popup_rect(&ml, tl, 5, 1, 1920, anchor_yl, 180, 140, &pop);
    int left_pill_right = ml.dock_x + ml.pill_cross_local + ml.pill_thick_px;
    assert(pop.x >= left_pill_right);
    assert(pop.y + pop.h / 2 >= anchor_yl - 40 && pop.y + pop.h / 2 <= anchor_yl + 40);

    dock_layout_compute_metrics_orient(DOCK_ORIENT_RIGHT, 1920, 1080, 1.0, NULL, 5, 1, 48.0, 0.45f,
                                       &mr);
    dock_layout_compute_tiles_anim(&mr, groups, 5, 0.0f, -1.0f, tr, &pill, &rest);
    int anchor_yr = mr.dock_y + tr[1].local_y;
    dock_layout_popup_rect(&mr, tr, 5, 1, 1920, anchor_yr, 180, 140, &pop);
    int right_pill_left = mr.dock_x + mr.pill_cross_local;
    assert(pop.x + pop.w <= right_pill_left);
    assert(pop.y + pop.h / 2 >= anchor_yr - 40 && pop.y + pop.h / 2 <= anchor_yr + 40);
    printf("PASS test_popup_rect_left_right_beside_icon\n");
}

static void test_divider_cancel_on_lock_and_esc(void) {
    /* Review #13: screen lock and Esc must clear divider.dragging (and Esc restores size). */
    dock_divider_state_t div;
    memset(&div, 0, sizeof(div));
    double tile_sz = 48.0;
    dock_divider_begin_drag(&div, DOCK_ORIENT_BOTTOM, 500, 1020, tile_sz);
    assert(div.dragging == 1);
    tile_sz = dock_divider_update_drag(&div, DOCK_ORIENT_BOTTOM, 1.0, 500, 990);
    assert(fabs(tile_sz - 78.0) < 0.01);

    /* Lock clears dragging without resizing further */
    assert(dock_divider_cancel_drag(&div, false, NULL));
    assert(div.dragging == 0);
    assert(!dock_divider_cancel_drag(&div, false, NULL));

    /* Esc clears dragging AND restores start_tile_size_pt */
    dock_divider_begin_drag(&div, DOCK_ORIENT_BOTTOM, 500, 1020, 48.0);
    tile_sz = dock_divider_update_drag(&div, DOCK_ORIENT_BOTTOM, 1.0, 500, 996);
    assert(fabs(tile_sz - 72.0) < 0.01);
    assert(dock_divider_cancel_drag(&div, true, &tile_sz));
    assert(div.dragging == 0);
    assert(fabs(tile_sz - 48.0) < 0.01);
    printf("PASS test_divider_cancel_on_lock_and_esc\n");
}

static void test_recents_dirty_flag_and_autohide_slide_toggle(void) {
    /* Review #14: dock_recents_record reports true only when order actually changes. */
    char recents[DOCK_MAX_RECENTS][256];
    int count = 0;
    assert(dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/A.app"));
    assert(!dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/A.app"));
    assert(dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/B.app"));
    assert(dock_recents_record(recents, &count, DOCK_MAX_RECENTS, "/Applications/A.app"));
    assert(strcmp(recents[0], "/Applications/A.app") == 0);
    assert(strcmp(recents[1], "/Applications/B.app") == 0);

    /* Review #16: toggling autohide via menu slides reveal_current instead of snapping. */
    dock_autohide_state_t ah;
    dock_autohide_init(&ah, 0);
    assert(ah.reveal_current == 1.0);
    dock_autohide_set_enabled(&ah, 1);
    assert(ah.reveal_current == 1.0);
    assert(ah.reveal_target == 0.0);
    assert(dock_autohide_is_active(&ah));
    assert(dock_autohide_step(&ah, 1.0 / 60.0, 1000000000ULL));
    assert(ah.reveal_current > 0.0 && ah.reveal_current < 1.0);
    printf("PASS test_recents_dirty_flag_and_autohide_slide_toggle\n");
}

int main(void) {
    test_positions_and_shrink_to_fit();
    test_prefs_clamping_and_mag_boost();
    test_autohide_edge_delay_and_slide();
    test_divider_hit_and_drag_resize();
    test_recent_apps_ring();
    test_popup_rect_left_right_beside_icon();
    test_divider_cancel_on_lock_and_esc();
    test_recents_dirty_flag_and_autohide_slide_toggle();
    printf("ALL dock_layout_pr3_test PASSED\n");
    return 0;
}
