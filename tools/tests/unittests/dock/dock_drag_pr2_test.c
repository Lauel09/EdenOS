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
#include <limits.h>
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
    dock_layout_compute_metrics(1920, 1080, 1.0, NULL, n, 1, m);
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
                                     DOCK_DRAG_OP_MOVE | DOCK_DRAG_OP_COPY,
                                     t) == DOCK_DROP_MOVE_TO_FOLDER);

    /* Copy-only allowed_ops on folder -> DOCK_DROP_COPY_TO_FOLDER */
    assert(dock_drag_update_external(&d, m.dock_x + refs[4].base_axis_px,
                                     m.dock_y + m.pill_y_local + 24, &m, refs, n, 4,
                                     DOCK_DRAG_OP_COPY, t) == DOCK_DROP_COPY_TO_FOLDER);

    int spring_idx = -1;
    (void)dock_drag_step(&d, 0.016, t + 300000000ULL, &spring_idx);
    assert(spring_idx == -1); /* not yet 700ms */

    (void)dock_drag_step(&d, 0.016, t + DOCK_DRAG_SPRING_DWELL_NS + 1000ULL, &spring_idx);
    assert(spring_idx == 4); /* Downloads springs open! */

    /* Hover over Trash (index 5) -> DOCK_DROP_MOVE_TO_TRASH */
    assert(dock_drag_update_external(&d, m.dock_x + refs[5].base_axis_px,
                                     m.dock_y + m.pill_y_local + 24, &m, refs, n, 5,
                                     DOCK_DRAG_OP_MOVE,
                                     t + 800000000ULL) == DOCK_DROP_MOVE_TO_TRASH);

    /* Hover over Atlas app (index 0) -> DOCK_DROP_OPEN_WITH_APP */
    assert(dock_drag_update_external(&d, m.dock_x + refs[0].base_axis_px,
                                     m.dock_y + m.pill_y_local + 24, &m, refs, n, 0,
                                     DOCK_DRAG_OP_COPY,
                                     t + 900000000ULL) == DOCK_DROP_OPEN_WITH_APP);

    /* External .app bundle drag -> DOCK_DROP_PIN_APP */
    const char *apps[] = {"/Applications/Hex Fiend.app"};
    dock_drag_begin_external(&d, 43, apps, 1, true);
    assert(dock_drag_update_external(&d, m.dock_x + refs[1].base_axis_px,
                                     m.dock_y + m.pill_y_local + 24, &m, refs, n, 1,
                                     DOCK_DRAG_OP_COPY,
                                     t + 1000000000ULL) == DOCK_DROP_PIN_APP);
    dock_drag_cancel(&d);
    printf("PASS test_external_drop_and_spring_loaded_folder\n");
}

static void test_long_path_decode_never_truncates(void) {
    /* Review #2: a 263+ byte file:// URL must NEVER return true with a truncated path. */
    char long_path[400];
    snprintf(long_path, sizeof(long_path),
             "/Users/test/Documents/very_long_directory_name_0123456789/"
             "another_very_long_subdirectory_name_0123456789/"
             "yet_another_deeply_nested_folder_0123456789/"
             "still_more_nested_directories_0123456789/"
             "extra_deep_nested_directory_level_0123456789/"
             "final_parent_folder_0123456789/target_document_name.txt");
    assert(strlen(long_path) > 263);

    char url[440];
    snprintf(url, sizeof(url), "file://%s", long_path);

    char small_buf[256];
    bool small_ok = dock_decode_file_url_path(url, small_buf, sizeof(small_buf));
    assert(!small_ok);
    assert(small_buf[0] == '\0');

    char full_buf[PATH_MAX];
    bool full_ok = dock_decode_file_url_path(url, full_buf, sizeof(full_buf));
    assert(full_ok);
    assert(strcmp(full_buf, long_path) == 0);
    printf("PASS test_long_path_decode_never_truncates\n");
}

static void test_drop_same_folder_and_already_in_trash_noop(void) {
    /* Review #3: dropping a file on its own folder or an item already in Trash must do nothing. */
    char base_dir[128];
    snprintf(base_dir, sizeof(base_dir), "/tmp/dock_same_dir_test_%d", (int)getpid());
    char trash_dir[160];
    snprintf(trash_dir, sizeof(trash_dir), "%s/Trash", base_dir);
    assert(mkdir(base_dir, 0700) == 0);
    assert(mkdir(trash_dir, 0700) == 0);

    char note[192], note2[192];
    snprintf(note, sizeof(note), "%s/note.txt", base_dir);
    snprintf(note2, sizeof(note2), "%s/note 2.txt", base_dir);
    FILE *fp = fopen(note, "w");
    assert(fp != NULL);
    fputs("stay", fp);
    fclose(fp);

    char out[PATH_MAX];
    assert(dock_move_item_to_dir(note, base_dir, out, sizeof(out)));
    assert(access(note, F_OK) == 0);
    assert(access(note2, F_OK) != 0);

    char titem[192], titem2[192];
    snprintf(titem, sizeof(titem), "%s/old.txt", trash_dir);
    snprintf(titem2, sizeof(titem2), "%s/old 2.txt", trash_dir);
    fp = fopen(titem, "w");
    assert(fp != NULL);
    fputs("trashed", fp);
    fclose(fp);

    assert(dock_trash_move_item(titem, trash_dir, out, sizeof(out)));
    assert(access(titem, F_OK) == 0);
    assert(access(titem2, F_OK) != 0);
    assert(dock_trash_count_items(trash_dir) == 1);

    (void)unlink(note);
    (void)unlink(note2);
    (void)unlink(titem);
    (void)unlink(titem2);
    (void)rmdir(trash_dir);
    (void)rmdir(base_dir);
    printf("PASS test_drop_same_folder_and_already_in_trash_noop\n");
}

static void test_external_drag_many_items(void) {
    /* Review #4: more than 16 dragged items must all be retained (no silent drop). */
    char storage[24][64];
    const char *ptrs[24];
    for (int i = 0; i < 24; i++) {
        snprintf(storage[i], sizeof(storage[i]), "/tmp/drag_item_%02d.txt", i);
        ptrs[i] = storage[i];
    }

    dock_drag_state_t d;
    dock_drag_init(&d);
    dock_drag_begin_external(&d, 77, ptrs, 24, false);
    assert(d.ext_path_count == 24);
    assert(strcmp(d.ext_paths[0], "/tmp/drag_item_00.txt") == 0);
    int last_idx = d.ext_path_count - 1;
    assert(strcmp(d.ext_paths[last_idx], "/tmp/drag_item_23.txt") == 0);
    dock_drag_cancel(&d);

    /* Partial failure: 1 valid + 1 missing file must report false (not true). */
    char base_dir[128], dst_dir[160], good_file[192], bad_file[192];
    snprintf(base_dir, sizeof(base_dir), "/tmp/dock_batch_test_%d", (int)getpid());
    snprintf(dst_dir, sizeof(dst_dir), "%s/dst", base_dir);
    snprintf(good_file, sizeof(good_file), "%s/good.txt", base_dir);
    snprintf(bad_file, sizeof(bad_file), "%s/missing.txt", base_dir);
    assert(mkdir(base_dir, 0700) == 0);
    assert(mkdir(dst_dir, 0700) == 0);
    FILE *fp = fopen(good_file, "w");
    assert(fp != NULL);
    fputs("ok", fp);
    fclose(fp);

    const char *mixed[2] = {good_file, bad_file};
    assert(!dock_trash_transfer_items(mixed, 2, dst_dir, false, false));

    /* Skipped (empty/NULL) item in external drag sets ext_had_skipped so drop reports failure. */
    const char *with_skip[3] = {good_file, "", good_file};
    dock_drag_begin_external(&d, 42u, with_skip, 3, false);
    assert(d.ext_path_count == 2);
    assert(d.ext_had_skipped == 1);
    dock_drag_cancel(&d);
    assert(d.ext_had_skipped == 0);

    char moved_good[192];
    snprintf(moved_good, sizeof(moved_good), "%s/good.txt", dst_dir);
    (void)unlink(moved_good);
    (void)unlink(good_file);
    (void)rmdir(dst_dir);
    (void)rmdir(base_dir);
    printf("PASS test_external_drag_many_items\n");
}

int main(void) {
    test_reorder_and_restart_persistence();
    test_cancelled_drag_never_launches();
    test_app_quits_mid_drag();
    test_drop_on_trash_and_confirmed_empty();
    test_external_drop_and_spring_loaded_folder();
    test_long_path_decode_never_truncates();
    test_drop_same_folder_and_already_in_trash_noop();
    test_external_drag_many_items();
    printf("ALL dock_drag_pr2_test PASSED\n");
    return 0;
}
