/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/*
 * Host ASan/UBSan test for PR 2 Dock mouse actions, drag-and-drop, and Trash:
 *  1. Drag-to-reorder persisted across Dock restart (and drag-out removal).
 *  2. Cancelled drag (Esc mid-drag, sub-threshold movement, drag never launches).
 *  3. Tile disappearing mid-drag (dragged app quits -> clean cancel; other tile
 *     quits -> drag continues with safely updated indices).
 *  4. Drop on Trash (moves file to Trash without direct deletion, collision-safe
 *     renaming, empty/full count, explicit confirmed empty).
 *  5. External file/app drag + spring-loaded folder dwell on single frame clock.
 */

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "DockDrag.h"
#include "DockLayoutMath.h"
#include "DockState.h"
#include "DockTrash.h"

static void make_sample_tiles(dock_layout_metrics_t *m, dock_drag_tile_ref_t *refs, int *out_n) {
    /* 4 pinned apps, 1 folder, 1 Trash */
    int groups[] = {0, 0, 0, 0, 2, 2};
    int n = 6;
    dock_layout_compute_metrics(1920, 1080, 1.0, 0, n, 1, m);
    dock_layout_tile_t lt[6];
    dock_layout_rect_t pill, rest;
    dock_layout_compute_tiles_anim(m, groups, n, 0.0f, -1.0f, lt, &pill, &rest);

    static const char *paths[6] = {
        "/System/Library/CoreServices/Atlas.app",
        "/Applications/Alacritty.app",
        "/System/Applications/System Settings.app",
        "/System/Applications/Pulse.app",
        "/Users/test/Downloads",
        "/Users/test/.Trash",
    };
    static const char *names[6] = {
        "Atlas", "Alacritty", "System Settings", "Pulse", "Downloads", "Trash",
    };
    for (int i = 0; i < n; i++) {
        memset(&refs[i], 0, sizeof(refs[i]));
        refs[i].type = (i < 4) ? DOCK_TILE_APP : ((i == 4) ? DOCK_TILE_FOLDER : DOCK_TILE_TRASH);
        refs[i].section = (i < 4) ? DOCK_SECTION_APPS : DOCK_SECTION_OTHERS;
        refs[i].is_pinned = (i < 5) ? 1 : 0;
        refs[i].path = paths[i];
        refs[i].name = names[i];
        refs[i].base_axis_px = lt[i].base_axis;
    }
    *out_n = n;
}

static void test_reorder_and_restart_persistence(void) {
    dock_layout_metrics_t m;
    dock_drag_tile_ref_t refs[6];
    int n = 0;
    make_sample_tiles(&m, refs, &n);

    char pinned[4][256];
    for (int i = 0; i < 4; i++)
        snprintf(pinned[i], sizeof(pinned[i]), "%s", refs[i].path);

    dock_drag_state_t d;
    dock_drag_init(&d);

    /* Trash cannot be dragged */
    assert(!dock_drag_begin_pending(&d, 5, &refs[5], m.dock_x + refs[5].base_axis_px,
                                    m.dock_y + m.pill_y_local + 24));

    /* Drag Atlas (idx 0) to slot 2 (past Alacritty and System Settings) */
    int start_x = m.dock_x + refs[0].base_axis_px;
    int start_y = m.dock_y + m.pill_y_local + 24;
    assert(dock_drag_begin_pending(&d, 0, &refs[0], start_x, start_y));
    /* Small jitter (< 6pt) must not start drag */
    assert(!dock_drag_update_internal(&d, start_x + 3, start_y, 1.0, &m, refs, n));
    assert(!dock_drag_is_internal(&d));

    /* Move past threshold over tile 2 */
    int target_x = m.dock_x + refs[2].base_axis_px + 4;
    assert(dock_drag_update_internal(&d, target_x, start_y, 1.0, &m, refs, n));
    assert(dock_drag_is_internal(&d));
    assert(d.insert_idx == 2);
    assert(d.will_remove == 0);

    int from_idx = -1, to_idx = -1;
    dock_drag_drop_action_t act = dock_drag_finish_internal(&d, &from_idx, &to_idx);
    assert(act == DOCK_DROP_REORDER);
    assert(from_idx == 0 && to_idx == 2);
    assert(dock_drag_reorder_strings(pinned, 4, from_idx, to_idx));

    /* Save reordered pins to a temp file and reload to simulate Dock restart */
    char tmp_path[128];
    snprintf(tmp_path, sizeof(tmp_path), "/tmp/dock_reorder_restart_%d.txt", (int)getpid());
    FILE *f = fopen(tmp_path, "w");
    assert(f != NULL);
    for (int i = 0; i < 4; i++)
        fprintf(f, "file://%s/\n", pinned[i]);
    fclose(f);

    char reloaded[4][256];
    int rc = 0;
    f = fopen(tmp_path, "r");
    assert(f != NULL);
    char line[320];
    while (rc < 4 && fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        assert(dock_decode_file_url_path(line, reloaded[rc], sizeof(reloaded[rc])));
        rc++;
    }
    fclose(f);
    (void)unlink(tmp_path);

    assert(rc == 4);
    assert(strcmp(reloaded[0], "/Applications/Alacritty.app") == 0);
    assert(strcmp(reloaded[1], "/System/Applications/System Settings.app") == 0);
    assert(strcmp(reloaded[2], "/System/Library/CoreServices/Atlas.app") == 0);
    assert(strcmp(reloaded[3], "/System/Applications/Pulse.app") == 0);

    /* Drag out (>= 80pt above pill) marks will_remove and finishes with DOCK_DROP_REMOVE */
    assert(dock_drag_begin_pending(&d, 1, &refs[1], m.dock_x + refs[1].base_axis_px, start_y));
    assert(dock_drag_update_internal(&d, m.dock_x + refs[1].base_axis_px,
                                     m.dock_y + m.pill_y_local - 100, 1.0, &m, refs, n));
    assert(d.will_remove == 1);
    assert(dock_drag_finish_internal(&d, NULL, NULL) == DOCK_DROP_REMOVE);
    printf("PASS test_reorder_and_restart_persistence\n");
}

static void test_cancelled_drag_never_launches(void) {
    dock_layout_metrics_t m;
    dock_drag_tile_ref_t refs[6];
    int n = 0;
    make_sample_tiles(&m, refs, &n);

    dock_drag_state_t d;
    dock_drag_init(&d);
    dock_press_state_t p;
    dock_press_reset(&p);

    int start_x = m.dock_x + refs[1].base_axis_px;
    int start_y = m.dock_y + m.pill_y_local + 24;
    assert(dock_press_begin(&p, 1, refs[1].path, refs[1].name, 0));
    assert(dock_drag_begin_pending(&d, 1, &refs[1], start_x, start_y));

    /* Promote to drag -> press must be cancelled so mouse-up never launches */
    assert(dock_drag_update_internal(&d, start_x + 20, start_y, 1.0, &m, refs, n));
    assert(dock_drag_is_internal(&d));
    dock_press_reset(&p);

    /* Esc cancels drag cleanly */
    dock_drag_cancel(&d);
    assert(!dock_drag_is_active(&d));
    assert(dock_drag_finish_internal(&d, NULL, NULL) == DOCK_DROP_NONE);
    assert(dock_press_release(&p, 1, refs[1].path, refs[1].name, 0) == -1);
    printf("PASS test_cancelled_drag_never_launches\n");
}

static void test_app_quits_mid_drag(void) {
    dock_layout_metrics_t m;
    dock_drag_tile_ref_t refs[6];
    int n = 0;
    make_sample_tiles(&m, refs, &n);

    /* Case A: dragged app itself quits mid-drag -> drag cancels cleanly */
    dock_drag_state_t d;
    dock_drag_init(&d);
    int start_x = m.dock_x + refs[3].base_axis_px;
    int start_y = m.dock_y + m.pill_y_local + 24;
    assert(dock_drag_begin_pending(&d, 3, &refs[3], start_x, start_y));
    assert(dock_drag_update_internal(&d, start_x - 30, start_y, 1.0, &m, refs, n));
    assert(dock_drag_is_internal(&d));

    /* Rebuild tile list without Pulse (index 3 removed) */
    dock_drag_tile_ref_t without_pulse[5];
    without_pulse[0] = refs[0];
    without_pulse[1] = refs[1];
    without_pulse[2] = refs[2];
    without_pulse[3] = refs[4];
    without_pulse[4] = refs[5];
    assert(dock_drag_reconcile_tiles(&d, without_pulse, 5));
    assert(!dock_drag_is_active(&d));

    /* Case B: a different app (index 0) quits while dragging index 3 -> drag continues safely */
    assert(dock_drag_begin_pending(&d, 3, &refs[3], start_x, start_y));
    assert(dock_drag_update_internal(&d, start_x - 20, start_y, 1.0, &m, refs, n));
    assert(dock_drag_is_internal(&d));

    dock_drag_tile_ref_t without_atlas[5];
    for (int i = 0; i < 5; i++)
        without_atlas[i] = refs[i + 1];
    assert(!dock_drag_reconcile_tiles(&d, without_atlas, 5));
    assert(dock_drag_is_internal(&d));
    assert(d.orig_idx == 2); /* Pulse shifted from 3 -> 2 */
    printf("PASS test_app_quits_mid_drag\n");
}

static void test_drop_on_trash_and_confirmed_empty(void) {
    char base_dir[128];
    snprintf(base_dir, sizeof(base_dir), "/tmp/dock_trash_test_%d", (int)getpid());
    char trash_dir[160];
    snprintf(trash_dir, sizeof(trash_dir), "%s/Trash", base_dir);
    assert(mkdir(base_dir, 0700) == 0);
    assert(mkdir(trash_dir, 0700) == 0);
    assert(dock_trash_count_items(trash_dir) == 0);

    /* Create two identically named files in separate folders to test collision-safe move */
    char f1[192], sub[160], f2[192];
    snprintf(f1, sizeof(f1), "%s/note.txt", base_dir);
    snprintf(sub, sizeof(sub), "%s/sub", base_dir);
    snprintf(f2, sizeof(f2), "%s/note.txt", sub);
    assert(mkdir(sub, 0700) == 0);

    FILE *fp = fopen(f1, "w");
    assert(fp != NULL);
    fputs("first", fp);
    fclose(fp);

    fp = fopen(f2, "w");
    assert(fp != NULL);
    fputs("second", fp);
    fclose(fp);

    char dst1[256], dst2[256];
    assert(dock_trash_move_item(f1, trash_dir, dst1, sizeof(dst1)));
    assert(access(f1, F_OK) != 0);
    assert(access(dst1, F_OK) == 0); /* moved to Trash, NOT deleted! */
    assert(dock_trash_count_items(trash_dir) == 1);

    assert(dock_trash_move_item(f2, trash_dir, dst2, sizeof(dst2)));
    assert(access(f2, F_OK) != 0);
    assert(access(dst2, F_OK) == 0);
    assert(strcmp(dst1, dst2) != 0); /* collision renamed to "note 2.txt" */
    assert(dock_trash_count_items(trash_dir) == 2);

    /* Confirmed Empty Trash clears items while keeping trash_dir intact */
    assert(dock_trash_empty_dir(trash_dir));
    assert(dock_trash_count_items(trash_dir) == 0);
    assert(access(trash_dir, F_OK) == 0);

    (void)rmdir(sub);
    (void)rmdir(trash_dir);
    (void)rmdir(base_dir);
    printf("PASS test_drop_on_trash_and_confirmed_empty\n");
}

static void test_external_drop_and_spring_loaded_folder(void) {
    dock_layout_metrics_t m;
    dock_drag_tile_ref_t refs[6];
    int n = 0;
    make_sample_tiles(&m, refs, &n);

    dock_drag_state_t d;
    dock_drag_init(&d);
    const char *files[] = {"/tmp/report.pdf"};
    dock_drag_begin_external(&d, 42, files, 1, false);

    uint64_t t = 5000000000ULL;
    /* Hover over Downloads folder (index 4) */
    assert(dock_drag_update_external(&d, m.dock_x + refs[4].base_axis_px,
                                     m.dock_y + m.pill_y_local + 24, &m, refs, n, 4,
                                     t) == DOCK_DROP_MOVE_TO_FOLDER);

    int spring_idx = -1;
    (void)dock_drag_step(&d, 0.016, t + 300000000ULL, &spring_idx);
    assert(spring_idx == -1); /* not yet 700ms */

    (void)dock_drag_step(&d, 0.016, t + DOCK_DRAG_SPRING_DWELL_NS + 1000ULL, &spring_idx);
    assert(spring_idx == 4); /* Downloads springs open! */

    /* Hover over Trash (index 5) -> DOCK_DROP_MOVE_TO_TRASH */
    assert(dock_drag_update_external(&d, m.dock_x + refs[5].base_axis_px,
                                     m.dock_y + m.pill_y_local + 24, &m, refs, n, 5,
                                     t + 800000000ULL) == DOCK_DROP_MOVE_TO_TRASH);

    /* Hover over Atlas app (index 0) -> DOCK_DROP_OPEN_WITH_APP */
    assert(dock_drag_update_external(&d, m.dock_x + refs[0].base_axis_px,
                                     m.dock_y + m.pill_y_local + 24, &m, refs, n, 0,
                                     t + 900000000ULL) == DOCK_DROP_OPEN_WITH_APP);

    /* External .app bundle drag -> DOCK_DROP_PIN_APP */
    const char *apps[] = {"/Applications/Hex Fiend.app"};
    dock_drag_begin_external(&d, 43, apps, 1, true);
    assert(dock_drag_update_external(&d, m.dock_x + refs[1].base_axis_px,
                                     m.dock_y + m.pill_y_local + 24, &m, refs, n, 1,
                                     t + 1000000000ULL) == DOCK_DROP_PIN_APP);
    printf("PASS test_external_drop_and_spring_loaded_folder\n");
}

int main(void) {
    test_reorder_and_restart_persistence();
    test_cancelled_drag_never_launches();
    test_app_quits_mid_drag();
    test_drop_on_trash_and_confirmed_empty();
    test_external_drop_and_spring_loaded_folder();
    printf("ALL dock_drag_pr2_test PASSED\n");
    return 0;
}
