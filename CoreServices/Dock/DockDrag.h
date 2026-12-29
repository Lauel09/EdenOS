/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_DRAG_H
#define DOCK_DRAG_H

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "DockLayoutMath.h"

#ifdef __cplusplus
extern "C" {
#endif

/* macOS-matched drag thresholds and timing constants. */
#define DOCK_DRAG_THRESHOLD_PT 6.0
#define DOCK_DRAG_REMOVE_DIST_PT 80.0
#define DOCK_DRAG_GAP_TAU_SEC 0.040
#define DOCK_DRAG_SPRING_DWELL_NS 700000000ULL /* 0.7 s hover opens folder stack */

/* NSDragOperation bitmask values shared with SkyLightServer / AppKit. */
#define DOCK_DRAG_OP_NONE 0u
#define DOCK_DRAG_OP_COPY 1u
#define DOCK_DRAG_OP_MOVE 16u

typedef enum dock_drag_mode {
    DOCK_DRAG_NONE = 0,
    DOCK_DRAG_PENDING = 1,  /* mouse down, waiting for >= 6pt movement */
    DOCK_DRAG_INTERNAL = 2, /* dragging a Dock tile to reorder or remove */
    DOCK_DRAG_EXTERNAL = 3  /* external file/app drag over Dock via SkyLight */
} dock_drag_mode_t;

typedef enum dock_drag_drop_action {
    DOCK_DROP_NONE = 0,
    DOCK_DROP_REORDER = 1,
    DOCK_DROP_REMOVE = 2,
    DOCK_DROP_PIN_APP = 3,
    DOCK_DROP_OPEN_WITH_APP = 4,
    DOCK_DROP_MOVE_TO_FOLDER = 5,
    DOCK_DROP_MOVE_TO_TRASH = 6,
    DOCK_DROP_COPY_TO_FOLDER = 7
} dock_drag_drop_action_t;

typedef struct dock_drag_tile_ref {
    dock_tile_type_t type;
    dock_tile_section_t section;
    int is_pinned;
    uint32_t wid;
    const char *path;
    const char *name;
    int base_axis_px;
} dock_drag_tile_ref_t;

typedef struct dock_drag_state {
    dock_drag_mode_t mode;

    /* Pending / internal drag source identity */
    int down_x_px;
    int down_y_px;
    int cur_x_px;
    int cur_y_px;
    int orig_idx;
    int insert_idx;
    int section_start;
    int section_end; /* inclusive */
    dock_tile_type_t tile_type;
    dock_tile_section_t tile_section;
    int tile_is_pinned;
    uint32_t tile_wid;
    char tile_path[PATH_MAX];
    char tile_name[64];
    int will_remove; /* 1 when dragged >= 80pt outside Dock band */

    /* Smooth gap animation (stepped by the single 60 Hz frame clock) */
    double gap_progress; /* 0.0 -> 1.0 */
    double gap_axis_current;
    double gap_axis_target;

    /* External drag payload (SkyLightServer SLS_EVT_DRAG_*, dynamically sized) */
    uint32_t ext_session_id;
    int ext_path_count;
    char **ext_paths;
    int ext_all_apps;
    int ext_had_skipped;
    int ext_hover_tile_idx;
    dock_drag_drop_action_t ext_action;

    /* Spring-loaded folder dwell (same monotonic clock, no second timer) */
    int spring_tile_idx;
    uint64_t spring_start_ns;
    int spring_triggered;
} dock_drag_state_t;

void dock_drag_init(dock_drag_state_t *d);
void dock_drag_cancel(dock_drag_state_t *d);
bool dock_drag_is_active(const dock_drag_state_t *d);
bool dock_drag_is_internal(const dock_drag_state_t *d);
bool dock_drag_is_external(const dock_drag_state_t *d);

/* Begin tracking a potential internal drag on mouse-down over a Dock tile.
 * Trash tiles cannot be dragged to reorder or remove. */
bool dock_drag_begin_pending(dock_drag_state_t *d, int tile_idx, const dock_drag_tile_ref_t *tile,
                             int x_px, int y_px);

/* Update pointer position during pending/internal drag.
 * Promotes DOCK_DRAG_PENDING -> DOCK_DRAG_INTERNAL once distance >= 6pt.
 * Returns true if drag state or visual target changed. */
bool dock_drag_update_internal(dock_drag_state_t *d, int x_px, int y_px, double scale,
                               const dock_layout_metrics_t *m, const dock_drag_tile_ref_t *tiles,
                               int tile_count);

/* Reconcile an active internal drag when the tile list changes mid-drag
 * (e.g. an unpinned running app quits). Cancels cleanly if the dragged tile
 * itself disappeared; otherwise updates orig_idx/section bounds safely.
 * Returns true if drag was cancelled. */
bool dock_drag_reconcile_tiles(dock_drag_state_t *d, const dock_drag_tile_ref_t *tiles,
                               int tile_count);

/* Finish an internal drag on mouse-up. Returns the action to perform
 * (DOCK_DROP_REORDER, DOCK_DROP_REMOVE, or DOCK_DROP_NONE) and fills
 * *out_from_idx / *out_to_idx when reordering. Always resets drag state. */
dock_drag_drop_action_t dock_drag_finish_internal(dock_drag_state_t *d, int *out_from_idx,
                                                  int *out_to_idx);

/* Begin/update/end an external drag over the Dock (from SkyLightServer). */
void dock_drag_begin_external(dock_drag_state_t *d, uint32_t session_id, const char *const *paths,
                              int path_count, bool all_apps);
dock_drag_drop_action_t dock_drag_update_external(dock_drag_state_t *d, int x_px, int y_px,
                                                  const dock_layout_metrics_t *m,
                                                  const dock_drag_tile_ref_t *tiles, int tile_count,
                                                  int hit_tile_idx, uint32_t allowed_ops,
                                                  uint64_t now_ns);

/* Advance gap animation and spring-loaded folder dwell using exact dt_sec and
 * monotonic now_ns (called from the single 60 Hz frame clock).
 * Sets *out_spring_tile_idx >= 0 on the frame a folder should spring open.
 * Returns true if any visual animation value changed. */
bool dock_drag_step(dock_drag_state_t *d, double dt_sec, uint64_t now_ns,
                    int *out_spring_tile_idx);

/* Pure array helpers for committing reorder or removal on pinned lists. */
bool dock_drag_reorder_strings(char items[][256], int count, int from_idx, int to_idx);
bool dock_drag_reorder_folders(char paths[][256], char labels[][64], int count, int from_idx,
                               int to_idx);
bool dock_drag_remove_string(char items[][256], int *count, int idx);
bool dock_drag_remove_folder(char paths[][256], char labels[][64], int *count, int idx);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_DRAG_H */
