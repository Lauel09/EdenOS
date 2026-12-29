/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_PREFS_H
#define DOCK_PREFS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "DockLayoutMath.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DOCK_TILE_SIZE_MIN_PT 16.0
#define DOCK_TILE_SIZE_MAX_PT 128.0
#define DOCK_TILE_SIZE_DEFAULT_PT 48.0
#define DOCK_LARGE_SIZE_DEFAULT_PT 70.0
#define DOCK_MAX_RECENTS 3

#define DOCK_AUTOHIDE_EDGE_PX 4
#define DOCK_AUTOHIDE_DELAY_NS 120000000ULL /* 120 ms screen-edge trigger delay */
#define DOCK_AUTOHIDE_TAU_SEC 0.055
#define DOCK_AUTOHIDE_EPSILON 0.004

#define DOCK_PREFS_CHANGED_NOTIFY "com.apple.dock.prefschanged"

typedef struct dock_prefs {
    dock_orientation_t orientation;
    double tile_size_pt;
    int magnification;
    double large_size_pt;
    int autohide;
    int show_recents;
} dock_prefs_t;

typedef struct dock_autohide_state {
    double reveal_current; /* 0.0 = hidden off-edge, 1.0 = fully visible */
    double reveal_target;
    uint64_t edge_enter_ns;
    int edge_waiting;
} dock_autohide_state_t;

typedef struct dock_divider_state {
    int dragging;
    int start_cross_px;
    double start_tile_size_pt;
} dock_divider_state_t;

/* Preferences defaults, clamping, and orientation conversion. */
void dock_prefs_init_defaults(dock_prefs_t *p);
void dock_prefs_clamp(dock_prefs_t *p);
float dock_prefs_mag_boost(const dock_prefs_t *p);
const char *dock_prefs_orient_to_str(dock_orientation_t o);
dock_orientation_t dock_prefs_orient_from_str(const char *s);

/* Auto-hide state machine (driven by the single 60 Hz frame clock). */
void dock_autohide_init(dock_autohide_state_t *ah, int autohide_enabled);
/* Smoothly transition reveal_target without snapping reveal_current (menu toggle). */
void dock_autohide_set_enabled(dock_autohide_state_t *ah, int autohide_enabled);
bool dock_autohide_is_active(const dock_autohide_state_t *ah);
bool dock_autohide_pointer_at_edge(dock_orientation_t orient, int disp_w, int disp_h, int x_px,
                                   int y_px);
bool dock_autohide_update(dock_autohide_state_t *ah, int enabled, bool at_edge, bool in_dock,
                          bool hold_visible, uint64_t now_ns);
bool dock_autohide_step(dock_autohide_state_t *ah, double dt_sec, uint64_t now_ns);
int dock_autohide_offset_px(dock_orientation_t orient, double reveal_current, int dock_cross_px);

/* Divider hit-test and live drag-to-resize. */
bool dock_divider_hit(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles, int count,
                      const dock_layout_rect_t *pill_local, int sx, int sy);
void dock_divider_begin_drag(dock_divider_state_t *div, dock_orientation_t orient, int sx, int sy,
                             double current_tile_size_pt);
double dock_divider_update_drag(const dock_divider_state_t *div, dock_orientation_t orient,
                                double scale, int sx, int sy);
void dock_divider_end_drag(dock_divider_state_t *div);
/* Cancel an in-progress divider drag (screen lock or Esc). Optionally restores
 * start_tile_size_pt into *io_tile_size_pt when restore_size is true (Esc). */
bool dock_divider_cancel_drag(dock_divider_state_t *div, bool restore_size,
                              double *io_tile_size_pt);

/* Recent applications ring (max DOCK_MAX_RECENTS = 3, MRU order).
 * Returns true if the list changed and should be persisted. */
bool dock_recents_record(char recents[][256], int *count, int max_count, const char *app_path);
bool dock_recents_remove(char recents[][256], int *count, const char *app_path);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_PREFS_H */
