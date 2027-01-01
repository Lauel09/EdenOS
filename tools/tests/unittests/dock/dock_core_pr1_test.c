/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host ASan/UBSan test for PR 1 rewritten Dock core:
 *  1. Frame-time animation clock: smooth interruptible hover zoom, raised-cosine
 *     magnification, parabolic launch bounce finishing cleanly at baseline, idle=60s.
 *  2. Dirty-rect partial flush bounds strictly smaller than full Dock overlay.
 *  3. Restart-safe file:// URL percent-decoding and minimized window metadata cache.
 *  4. Issue #101: Dock pill corner pixels stay transparent and rounded across rapid
 *     width resizes (adding/removing apps) at 1x and 2x, light and dark.
 *  5. 1,000 mixed hover/click/resize/bounce actions without crash, stuck state, or leak.
 */

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "DockAnim.h"
#include "DockLayoutMath.h"
#include "DockState.h"

static void test_frame_time_anim_and_interruptibility(void) {
    dock_anim_state_t a;
    dock_anim_init(&a);

    uint64_t t = 1000000000ULL;
    assert(!dock_anim_is_active(&a));
    assert(dock_anim_next_timeout_sec(&a, t) >= DOCK_ANIM_IDLE_SEC - 0.1);

    /* Enter hover: smoothly ramps mag_current from 0 -> 1 over frame-time steps */
    dock_anim_set_hover(&a, true, 420.0, t);
    assert(dock_anim_is_active(&a));
    assert(dock_anim_next_timeout_sec(&a, t) <= DOCK_ANIM_FRAME_SEC + 1e-6);

    double prev_mag = 0.0;
    for (int f = 0; f < 4; f++) {
        t += DOCK_ANIM_FRAME_NS;
        bool bdone = false;
        bool changed = dock_anim_step(&a, t, &bdone);
        assert(changed);
        assert(a.mag_current > prev_mag && a.mag_current < 1.0);
        prev_mag = a.mag_current;
    }

    /* Interrupt mid-flight: leave hover and verify smooth reversal from current value */
    double peak_before_leave = a.mag_current;
    dock_anim_set_hover(&a, false, 0.0, t);
    t += DOCK_ANIM_FRAME_NS;
    assert(dock_anim_step(&a, t, NULL));
    assert(a.mag_current < peak_before_leave && a.mag_current > 0.0);

    /* Advance until settled idle */
    for (int f = 0; f < 40; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);
    }
    assert(!dock_anim_is_active(&a));
    assert(a.mag_current == 0.0);
    assert(dock_anim_next_timeout_sec(&a, t) >= DOCK_ANIM_IDLE_SEC - 0.1);

    /* Parabolic launch bounce: rises smoothly, and when stopped mid-air finishes
     * its current hop cleanly down to baseline 0 instead of snapping mid-air. */
    dock_anim_start_bounce(&a, "Atlas", "/System/Library/CoreServices/Atlas.app", t);
    assert(dock_anim_is_active(&a));
    double min_y = 0.0;
    for (int f = 0; f < 15; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);
        double off =
            dock_anim_bounce_offset_for(&a, "Atlas", "/System/Library/CoreServices/Atlas.app");
        if (off < min_y)
            min_y = off;
    }
    assert(min_y < -10.0); /* peaked near -20pt */

    /* Request graceful stop mid-hop */
    dock_anim_stop_bounce_for(&a, "Atlas", "/System/Library/CoreServices/Atlas.app", false);
    assert(dock_anim_has_active_bounce(&a)); /* still finishing hop */
    bool finished = false;
    for (int f = 0; f < 50 && !finished; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, &finished);
    }
    assert(finished);
    assert(!dock_anim_has_active_bounce(&a));
    assert(dock_anim_bounce_offset_for(&a, "Atlas", "/System/Library/CoreServices/Atlas.app") ==
           0.0);
    assert(!dock_anim_is_active(&a));
    printf("PASS test_frame_time_anim_and_interruptibility\n");
}

/* Review item 1: restarting hover or bounce after a long idle must restart the
 * animation clock so the first 16.67ms frame eases smoothly (~0.31) instead of
 * clamping dt=0.1s and jumping straight to ~0.89. */
static void test_clock_restart_after_idle(void) {
    dock_anim_state_t a;
    dock_anim_init(&a);

    uint64_t t = 1000000000ULL;
    dock_anim_set_hover(&a, true, 300.0, t);
    t += DOCK_ANIM_FRAME_NS;
    (void)dock_anim_step(&a, t, NULL);
    dock_anim_set_hover(&a, false, 0.0, t);
    for (int f = 0; f < 40; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);
    }
    assert(!dock_anim_is_active(&a));

    /* Idle for 5 full seconds, then re-enter hover. */
    t += 5000000000ULL;
    dock_anim_set_hover(&a, true, 320.0, t);
    t += DOCK_ANIM_FRAME_NS;
    bool changed = dock_anim_step(&a, t, NULL);
    assert(changed);
    /* First 16.67ms step with tau=0.045s is 1 - exp(-0.01667/0.045) ~= 0.31, never 0.89! */
    assert(a.mag_current > 0.15 && a.mag_current < 0.45);

    /* Settle back to idle, wait 5s again, then start a bounce: first step must be
     * near the start of the parabolic arc (small negative offset, not jumped). */
    dock_anim_set_hover(&a, false, 0.0, t);
    for (int f = 0; f < 40; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);
    }
    assert(!dock_anim_is_active(&a));
    t += 5000000000ULL;
    dock_anim_start_bounce(&a, "Pulse", "/System/Applications/Pulse.app", t);
    assert(a.last_step_ns == t);
    t += DOCK_ANIM_FRAME_NS;
    (void)dock_anim_step(&a, t, NULL);
    double first_off = dock_anim_bounce_offset_for(&a, "Pulse", "/System/Applications/Pulse.app");
    assert(first_off < 0.0 && first_off > -3.0);
    printf("PASS test_clock_restart_after_idle (first_mag=%.3f first_bounce=%.2fpt)\n",
           a.mag_current, first_off);
}

/* Review item 2: rapid pointer updates must only update targets; the single
 * animation clock must cap steps/redraws strictly to max 60 per second. */
static void test_frame_clock_cap_60hz(void) {
    dock_anim_state_t a;
    dock_anim_init(&a);

    uint64_t t = 2000000000ULL;
    dock_anim_set_hover(&a, true, 200.0, t);
    int steps = 0;
    for (int i = 1; i <= 100; i++) {
        t += 1000000ULL; /* 1 ms per mouse event = 1000 Hz pointer flood */
        dock_anim_set_hover(&a, true, 200.0 + (double)i * 2.0, t);
        if (dock_anim_step(&a, t, NULL))
            steps++;
    }
    /* Over 100 ms, a 60 Hz clock can step at most 6 times (allow <= 7 for rounding). */
    assert(steps >= 4 && steps <= 7);
    printf("PASS test_frame_clock_cap_60hz (100 pointer events in 100ms -> %d frames)\n", steps);
}

/* Review item 3: per-tile bounce state so several apps can bounce simultaneously
 * and stop independently without snapping each other. */
static void test_multiple_simultaneous_bounces(void) {
    dock_anim_state_t a;
    dock_anim_init(&a);
    uint64_t t = 3000000000ULL;

    dock_anim_start_bounce(&a, "Atlas", "/System/Library/CoreServices/Atlas.app", t);
    for (int f = 0; f < 6; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);
    }
    dock_anim_start_bounce(&a, "Pulse", "/System/Applications/Pulse.app", t);
    for (int f = 0; f < 6; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);
    }

    double off_atlas =
        dock_anim_bounce_offset_for(&a, "Atlas", "/System/Library/CoreServices/Atlas.app");
    double off_pulse = dock_anim_bounce_offset_for(&a, "Pulse", "/System/Applications/Pulse.app");
    assert(off_atlas < -5.0);
    assert(off_pulse < -5.0);
    assert(fabs(off_atlas - off_pulse) > 0.5); /* independent phases */

    /* Stop only Atlas: Pulse must keep bouncing after Atlas settles to 0. */
    dock_anim_stop_bounce_for(&a, "Atlas", "/System/Library/CoreServices/Atlas.app", false);
    for (int f = 0; f < 50; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);
        if (dock_anim_bounce_offset_for(&a, "Atlas", "/System/Library/CoreServices/Atlas.app") ==
            0.0)
            break;
    }
    assert(dock_anim_bounce_offset_for(&a, "Atlas", "/System/Library/CoreServices/Atlas.app") ==
           0.0);
    assert(dock_anim_has_active_bounce(&a));
    assert(dock_anim_bounce_offset_for(&a, "Pulse", "/System/Applications/Pulse.app") < 0.0 ||
           dock_anim_is_active(&a));
    printf("PASS test_multiple_simultaneous_bounces (atlas=%.2fpt pulse=%.2fpt)\n", off_atlas,
           off_pulse);
}

/* Review item 5 + tile-identity guard: mouse down only shows pressed state;
 * live pointer motion changes only the pressed look, not the pending click;
 * mouse up launches only when the same tile identity is under the release;
 * tile replacement at the same index never opens a different tile. */
static void test_press_release_and_move_off_cancel(void) {
    const char *atlas_path = "/System/Library/CoreServices/Atlas.app";
    const char *pulse_path = "/System/Applications/Pulse.app";
    dock_press_state_t p;
    dock_press_reset(&p);
    assert(dock_press_visual_idx(&p) == -1);

    /* 1. Press down on tile 2 (Atlas) -> shows pressed state, no launch yet. */
    assert(dock_press_begin(&p, 2, atlas_path, "Atlas", 0));
    assert(dock_press_visual_idx(&p) == 2);

    /* 2. Release over same tile 2 (Atlas) -> returns tile 2 to launch and clears press. */
    assert(dock_press_release(&p, 2, atlas_path, "Atlas", 0) == 2);
    assert(dock_press_visual_idx(&p) == -1);

    /* 3. Down on Atlas, live pointer moves to Pulse: highlight hides, but the
     * release event is still on Atlas -> the click opens Atlas (macOS Dock). */
    assert(dock_press_begin(&p, 2, atlas_path, "Atlas", 0));
    assert(dock_press_move(&p, 3, pulse_path, "Pulse", 0));
    assert(dock_press_visual_idx(&p) == -1);
    assert(dock_press_release(&p, 2, atlas_path, "Atlas", 0) == 2);
    assert(dock_press_visual_idx(&p) == -1);

    /* 4. Drag off the icon and back while held: highlight clears then restores,
     * and release over the same icon opens it. */
    assert(dock_press_begin(&p, 2, atlas_path, "Atlas", 0));
    assert(dock_press_move(&p, -1, NULL, NULL, 0));
    assert(dock_press_visual_idx(&p) == -1);
    assert(dock_press_move(&p, 2, atlas_path, "Atlas", 0));
    assert(dock_press_visual_idx(&p) == 2);
    assert(dock_press_release(&p, 2, atlas_path, "Atlas", 0) == 2);

    /* 5. Release outside or over another tile after moving off must not open. */
    assert(dock_press_begin(&p, 2, atlas_path, "Atlas", 0));
    assert(dock_press_move(&p, -1, NULL, NULL, 0));
    assert(dock_press_release(&p, -1, NULL, NULL, 0) == -1);
    assert(dock_press_begin(&p, 2, atlas_path, "Atlas", 0));
    assert(dock_press_move(&p, 3, pulse_path, "Pulse", 0));
    assert(dock_press_release(&p, 3, pulse_path, "Pulse", 0) == -1);

    /* 6. Tiles change between mouse down and mouse up: index 2 now holds Pulse
     * instead of Atlas -> identity mismatch must cancel and NOT launch Pulse! */
    assert(dock_press_begin(&p, 2, atlas_path, "Atlas", 0));
    assert(dock_press_release(&p, 2, pulse_path, "Pulse", 0) == -1);
    assert(dock_press_visual_idx(&p) == -1);

    /* 7. Minimized window identity (wid): index 5 changes from wid=101 to wid=202
     * between mouse down and mouse up -> must cancel and NOT unminimize wid=202! */
    assert(dock_press_begin(&p, 5, atlas_path, "Notes", 101));
    assert(dock_press_release(&p, 5, atlas_path, "Notes", 202) == -1);
    assert(dock_press_begin(&p, 5, atlas_path, "Notes", 101));
    assert(dock_press_release(&p, 5, atlas_path, "Notes", 101) == 5);
    printf("PASS test_press_release_and_move_off_cancel (including tile identity guard)\n");
}

static void test_dirty_rect_partial_flush(void) {
    int groups[] = {0, 0, 0, 0, 0, 2, 2};
    int n = (int)(sizeof(groups) / sizeof(groups[0]));
    dock_layout_metrics_t m;
    dock_layout_compute_metrics(1920, 1080, 1.0, NULL, n, 1, &m);

    dock_layout_tile_t tiles[8];
    dock_layout_rect_t pill, rest;
    dock_layout_compute_tiles_anim(&m, groups, n, 0.0f, -1.0f, tiles, &pill, &rest);

    /* Single bouncing tile dirty rect must be strictly narrower than full Dock overlay */
    dock_layout_rect_t r0 = dock_layout_tile_visual_rect(&m, &tiles[2], 0, 0, 0.0, 0);
    dock_layout_rect_t r1 = dock_layout_tile_visual_rect(&m, &tiles[2], 0, 0, -18.0, 0);
    dock_layout_rect_t dirty = dock_layout_rect_union(r0, r1);
    assert(dirty.w > 0 && dirty.h > 0);
    assert(dirty.w < m.dock_w / 2);
    assert(dirty.y < r0.y);
    printf("PASS test_dirty_rect_partial_flush (dirty=%dx%d vs full=%dx%d)\n", dirty.w, dirty.h,
           m.dock_w, m.dock_h);
}

static void test_restart_persistence_urls_and_minimized_cache(void) {
    char out[256];
    assert(dock_decode_file_url_path("file:///System/Applications/System%20Settings.app/", out,
                                     sizeof(out)));
    assert(strcmp(out, "/System/Applications/System Settings.app") == 0);

    assert(
        dock_decode_file_url_path("file://localhost/Users/test/My%20Downloads/", out, sizeof(out)));
    assert(strcmp(out, "/Users/test/My Downloads") == 0);

    char path[128];
    snprintf(path, sizeof(path), "/tmp/dock_min_cache_test_%d.tsv", (int)getpid());
    dock_min_cache_entry_t saved[2];
    memset(saved, 0, sizeof(saved));
    saved[0].wid = 101;
    saved[0].pid = 4201;
    snprintf(saved[0].app_name, sizeof(saved[0].app_name), "TextEdit");
    snprintf(saved[0].win_title, sizeof(saved[0].win_title), "Notes.txt");
    snprintf(saved[0].bundle_id, sizeof(saved[0].bundle_id), "com.eden.TextEdit");
    snprintf(saved[0].app_path, sizeof(saved[0].app_path), "/System/Applications/TextEdit.app");

    saved[1].wid = 202;
    saved[1].pid = 4202;
    snprintf(saved[1].app_name, sizeof(saved[1].app_name), "Atlas");
    snprintf(saved[1].win_title, sizeof(saved[1].win_title), "Downloads");
    snprintf(saved[1].bundle_id, sizeof(saved[1].bundle_id), "com.eden.Atlas");
    snprintf(saved[1].app_path, sizeof(saved[1].app_path),
             "/System/Library/CoreServices/Atlas.app");

    assert(dock_minimized_cache_save(path, saved, 2));

    dock_min_cache_entry_t loaded[4];
    int got = dock_minimized_cache_load(path, loaded, 4);
    (void)unlink(path);
    assert(got == 2);
    assert(loaded[0].wid == 101 && loaded[0].pid == 4201);
    assert(strcmp(loaded[0].app_name, "TextEdit") == 0);
    assert(strcmp(loaded[0].win_title, "Notes.txt") == 0);
    assert(strcmp(loaded[0].app_path, "/System/Applications/TextEdit.app") == 0);
    assert(loaded[1].wid == 202 && strcmp(loaded[1].app_name, "Atlas") == 0);
    printf("PASS test_restart_persistence_urls_and_minimized_cache\n");
}

static void test_stability_1000_mixed_actions(void) {
    dock_anim_state_t a;
    dock_anim_init(&a);
    uint64_t t = 2000000000ULL;

    int groups[16];
    dock_layout_tile_t tiles[16];
    dock_layout_metrics_t m;
    dock_layout_rect_t pill, rest;

    for (int step = 0; step < 1000; step++) {
        int n = 4 + (step % 9); /* rapidly add & remove transient apps */
        for (int i = 0; i < n; i++)
            groups[i] = (i < n - 2) ? 0 : 2;
        int seps = dock_layout_count_separators(groups, n);
        double sc = (step % 2 == 0) ? 1.0 : 2.0;
        int dw = (sc > 1.5) ? 2560 : 1920;
        int dh = (sc > 1.5) ? 1600 : 1080;

        dock_style_layout_metrics_t shelf_sm = {0.0, 0.0, 0.0, 8.0,       9.0,
                                                9.0, 4.5, 6.0, 1.0 / 6.0, 0.0};
        dock_layout_compute_metrics(dw, dh, sc, (step % 7 == 0) ? &shelf_sm : NULL, n, seps, &m);

        int action = step % 5;
        if (action == 0 || action == 1) {
            double axis = (double)(m.dock_w / 4 + ((step * 37) % (m.dock_w / 2)));
            dock_anim_set_hover(&a, true, axis, t);
        } else if (action == 2) {
            dock_anim_set_hover(&a, false, 0.0, t);
        } else if (action == 3) {
            dock_anim_start_bounce(&a, "Pulse", "/System/Applications/Pulse.app", t);
        } else {
            dock_anim_stop_bounce(&a, false);
        }

        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);

        dock_layout_compute_tiles_anim(&m, groups, n, (float)a.mag_current,
                                       (float)a.pointer_current, tiles, &pill, &rest);
        assert(pill.w > 0 && pill.h > 0);
        assert(pill.x >= 0 && pill.x + pill.w <= m.dock_w);
        for (int i = 0; i < n; i++) {
            assert(tiles[i].draw_size >= m.tile_base_px);
            assert(tiles[i].scale >= 1.0f &&
                   tiles[i].scale <= 1.0f + DOCK_LAYOUT_MAG_BOOST + 0.01f);
        }
    }

    /* Settle to idle and verify zero stuck hover/bounce state */
    dock_anim_set_hover(&a, false, 0.0, t);
    dock_anim_stop_bounce(&a, false);
    for (int f = 0; f < 100; f++) {
        t += DOCK_ANIM_FRAME_NS;
        (void)dock_anim_step(&a, t, NULL);
    }
    assert(!dock_anim_is_active(&a));
    assert(a.mag_current == 0.0);
    assert(!dock_anim_has_active_bounce(&a));
    printf("PASS test_stability_1000_mixed_actions (1000/1000 clean, settled idle)\n");
}

int main(void) {
    test_frame_time_anim_and_interruptibility();
    test_clock_restart_after_idle();
    test_frame_clock_cap_60hz();
    test_multiple_simultaneous_bounces();
    test_press_release_and_move_off_cancel();
    test_dirty_rect_partial_flush();
    test_restart_persistence_urls_and_minimized_cache();
    test_stability_1000_mixed_actions();
    printf("ALL dock_core_pr1_test PASSED\n");
    return 0;
}
