/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_LAYOUT_MATH_H
#define DOCK_LAYOUT_MATH_H

#include "eden/HarmonyMetrics.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DOCK_LAYOUT_MAG_BOOST 0.46f
#define DOCK_LAYOUT_MAG_RADIUS_PT 112.0
#define DOCK_LAYOUT_TILE_GAP_PT (HM_SPACING_SM_PT + 2.0)
#define DOCK_LAYOUT_SEP_GAP_PT (HM_SPACING_MD_PT + 2.0)
#define DOCK_LAYOUT_PAD_X_PT HM_SPACING_LG_PT
#define DOCK_LAYOUT_MARGIN_X_PT HM_SPACING_LG_PT
#define DOCK_LAYOUT_EDGE_INSET_PT HM_DOCK_PADDING_PT
#define DOCK_LAYOUT_HOVER_BAND_EXTRA_PT (HM_SPACING_LG_PT + 2.0)
#define DOCK_LAYOUT_MIN_WIDTH_PT 160.0
#define DOCK_LAYOUT_MIN_HEIGHT_PT 128.0
#define DOCK_LAYOUT_MIN_TILE_TOP_PT HM_TITLEBAR_HEIGHT_PT
#define DOCK_LAYOUT_POPUP_GAP_PT 10.0

typedef enum dock_tile_kind {
    DOCK_TILE_PINNED = 0,
    DOCK_TILE_TRANSIENT = 1,
    DOCK_TILE_MINIMIZED = 2,
    DOCK_TILE_STACK_APPS = 3,
    DOCK_TILE_STACK_DOWNLOADS = 4
} dock_tile_kind_t;

typedef struct dock_layout_rect {
    int x;
    int y;
    int w;
    int h;
} dock_layout_rect_t;

typedef struct dock_layout_metrics {
    double backing_scale;
    int is_classic;
    int tile_base_px;
    int tile_gap_px;
    int sep_gap_px;
    int pad_x_px;
    int pill_h_px;
    int pill_y_local;
    float mag_radius_px;
    int dock_x;
    int dock_y;
    int dock_w;
    int dock_h;
    dock_layout_rect_t dock_rect;
} dock_layout_metrics_t;

typedef struct dock_layout_tile {
    int group;     /* 0=pinned, 1=transient, 2=minimized/stack */
    int base_x;    /* resting center x inside dock overlay surface */
    int local_x;   /* current (possibly magnified) center x inside dock overlay surface */
    int draw_size; /* current icon draw size in backing pixels */
    float scale;   /* current magnification factor (1.0 .. 1.0 + DOCK_MAG_BOOST) */
} dock_layout_tile_t;

/* Count separator transitions between adjacent tile groups. */
int dock_layout_count_separators(const int *groups, int count);

/* Compute resolution-independent Dock metrics and window bounds from HarmonyMetrics.h. */
void dock_layout_compute_metrics(int disp_w, int disp_h, double backing_scale, int is_classic,
                                 int tile_count, int sep_count, dock_layout_metrics_t *out);

/* Compute resting and pointer-anchored magnified tile positions plus exact content-sized
 * pill rects (both current and resting) in Dock overlay local pixel coordinates. */
void dock_layout_compute_tiles(const dock_layout_metrics_t *m, const int *groups, int count,
                               int hover_active, int hover_local_x, dock_layout_tile_t *out_tiles,
                               dock_layout_rect_t *out_pill_local,
                               dock_layout_rect_t *out_rest_pill_local);

/* Compute the SkyLight window-local input rect (backing pixels) for the Dock icon overlay
 * window. At rest it covers strictly the content-sized pill so empty space above and beside
 * the pill passes clicks through to windows underneath; while hovering it expands vertically
 * to cover the magnified icons without extending outside the pill's horizontal span. */
void dock_layout_compute_input_rect(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles,
                                    int count, const dock_layout_rect_t *pill_local,
                                    int hover_active, dock_layout_rect_t *out_input_rect);

/* True when screen-space point (sx, sy) in backing pixels is inside the active Dock hit band. */
int dock_layout_in_band(const dock_layout_metrics_t *m, const dock_layout_rect_t *pill_local,
                        int hover_active, int sx, int sy);

/* Hit-test screen-space point (sx, sy) in backing pixels against laid-out tiles.
 * Returns tile index [0..count-1] or -1 if outside the active band or on a separator. */
int dock_layout_hit_tile(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles, int count,
                         const dock_layout_rect_t *pill_local, int hover_active, int sx, int sy);

/* True iff a tile of the given kind should display the running indicator dot.
 * Minimized window tiles and folder stacks never draw a running dot; the app's
 * own pinned or transient tile keeps its running dot. */
int dock_layout_tile_shows_running_dot(dock_tile_kind_t kind, int is_running);

/* Compute the rendered top Y (in Dock overlay local backing pixels) for a tile
 * icon of size draw_size_px, matching DockRenderer.m (including the 2pt hover lift
 * and minimum headroom clamp). */
int dock_layout_tile_top_local_px(const dock_layout_metrics_t *m, int draw_size_px, int hovered);

/* Place a context menu or stack popover horizontally centered on anchor_x_screen
 * (clamped within screen margins) and vertically clear of both the Dock pill and
 * any horizontally overlapping magnified tile icons by DOCK_LAYOUT_POPUP_GAP_PT. */
void dock_layout_popup_rect(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles,
                            int count, int hover_idx, int disp_w, int anchor_x_screen, int popup_w,
                            int popup_h, dock_layout_rect_t *out_rect);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_LAYOUT_MATH_H */
