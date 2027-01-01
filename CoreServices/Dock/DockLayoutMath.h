/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_LAYOUT_MATH_H
#define DOCK_LAYOUT_MATH_H

#include "eden/HarmonyMetrics.h"
#include <stdbool.h>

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

/* Dock screen-edge orientation. All layout math runs on a primary/cross axis
 * so bottom, left, and right share the exact same solver. */
typedef enum dock_orientation {
    DOCK_ORIENT_BOTTOM = 0,
    DOCK_ORIENT_LEFT = 1,
    DOCK_ORIENT_RIGHT = 2
} dock_orientation_t;

/* Unified tile model: apps, recent apps, folders (no special cases for
 * Applications or Downloads), files, minimized windows, and Trash. */
typedef enum dock_tile_type {
    DOCK_TILE_APP = 0,
    DOCK_TILE_RECENT_APP = 1,
    DOCK_TILE_FOLDER = 2,
    DOCK_TILE_FILE = 3,
    DOCK_TILE_MINIMIZED = 4,
    DOCK_TILE_TRASH = 5
} dock_tile_type_t;

/* Logical sections separated by vertical/horizontal dividers in the Dock. */
typedef enum dock_tile_section {
    DOCK_SECTION_APPS = 0,
    DOCK_SECTION_RECENTS = 1,
    DOCK_SECTION_OTHERS = 2
} dock_tile_section_t;

typedef struct dock_layout_rect {
    int x;
    int y;
    int w;
    int h;
} dock_layout_rect_t;

typedef struct dock_style_layout_metrics {
    double pill_extra_cross_pt;
    double edge_margin_pt;
    double outer_pad_pt;
    double baseline_inset_pt;
    double render_baseline_inset_pt;
    double sep_cross_inset_pt;
    double indicator_edge_inset_pt;
    double corner_radius_pt;
    double pressed_icon_radius_ratio;
    double menu_bar_height_pt;
} dock_style_layout_metrics_t;

typedef struct dock_layout_metrics {
    dock_orientation_t orientation;
    double backing_scale;
    double edge_margin_pt;
    double outer_pad_pt;
    double pill_extra_cross_pt;
    double baseline_inset_pt;
    int disp_w;
    int disp_h;
    int tile_base_px;
    int tile_gap_px;
    int sep_gap_px;
    int pad_axis_px;
    int pill_thick_px;
    int pill_cross_local;
    float mag_radius_px;
    float mag_boost;
    int dock_x;
    int dock_y;
    int dock_w;
    int dock_h;
    /* Primary-axis and cross-axis dimensions of the Dock overlay surface. */
    int axis_len_px;
    int cross_len_px;
    /* Convenience aliases for bottom orientation (equal to pad_axis_px / pill_thick_px / pill_cross_local). */
    int pad_x_px;
    int pill_h_px;
    int pill_y_local;
    dock_layout_rect_t dock_rect;
    double menu_bar_height_pt;
} dock_layout_metrics_t;

typedef struct dock_layout_tile {
    int group;      /* section index: 0=apps, 1=recents/transient, 2=others */
    int base_axis;  /* resting center along primary axis (overlay-local px) */
    int local_axis; /* current (magnified) center along primary axis (overlay-local px) */
    int base_x;     /* screen-oriented local X center (== base_axis for bottom) */
    int local_x;    /* screen-oriented local X center (== local_axis for bottom) */
    int base_y;     /* screen-oriented local Y center */
    int local_y;    /* screen-oriented local Y center */
    int draw_size;  /* current icon draw size in backing pixels */
    float scale;    /* current magnification factor (1.0 .. 1.0 + mag_boost) */
} dock_layout_tile_t;

/* Count separator transitions between adjacent tile sections. */
int dock_layout_count_separators(const int *groups, int count);

/* Compute resolution-independent, axis-generic Dock metrics and window bounds.
 * `style_metrics` supplies theme/style-owned spacing and insets (NULL = default pill). */
void dock_layout_compute_metrics_orient(dock_orientation_t orient, int disp_w, int disp_h,
                                        double backing_scale,
                                        const dock_style_layout_metrics_t *style_metrics,
                                        int tile_count, int sep_count,
                                        double tile_size_override_pt, float mag_boost,
                                        dock_layout_metrics_t *out);

/* Convenience bottom-orientation metrics wrapper. */
void dock_layout_compute_metrics(int disp_w, int disp_h, double backing_scale,
                                 const dock_style_layout_metrics_t *style_metrics, int tile_count,
                                 int sep_count, dock_layout_metrics_t *out);

/* Compute resting and smoothly magnified tile positions along the primary axis
 * using a raised-cosine bell curve scaled by mag_factor in [0.0 .. 1.0]. */
void dock_layout_compute_tiles_anim(const dock_layout_metrics_t *m, const int *groups, int count,
                                    float mag_factor, float hover_axis_pos,
                                    dock_layout_tile_t *out_tiles,
                                    dock_layout_rect_t *out_pill_local,
                                    dock_layout_rect_t *out_rest_pill_local);

/* Convenience wrapper for full hover (hover_active ? 1.0f : 0.0f). */
void dock_layout_compute_tiles(const dock_layout_metrics_t *m, const int *groups, int count,
                               int hover_active, int hover_local_x, dock_layout_tile_t *out_tiles,
                               dock_layout_rect_t *out_pill_local,
                               dock_layout_rect_t *out_rest_pill_local);

/* Compute SkyLight window-local input rect (backing pixels) for the icon overlay. */
void dock_layout_compute_input_rect(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles,
                                    int count, const dock_layout_rect_t *pill_local,
                                    int hover_active, dock_layout_rect_t *out_input_rect);

/* True when screen-space point (sx, sy) in backing pixels is inside the active Dock hit band. */
int dock_layout_in_band(const dock_layout_metrics_t *m, const dock_layout_rect_t *pill_local,
                        int hover_active, int sx, int sy);

/* Hit-test screen-space point (sx, sy) in backing pixels against laid-out tiles. */
int dock_layout_hit_tile(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles, int count,
                         const dock_layout_rect_t *pill_local, int hover_active, int sx, int sy);

/* True iff a tile of the given type should display the running indicator dot. */
int dock_layout_tile_shows_running_dot(dock_tile_type_t type, int is_running);

/* Compute rendered top Y (bottom orientation) in Dock overlay local backing pixels. */
int dock_layout_tile_top_local_px(const dock_layout_metrics_t *m, int draw_size_px, int hovered);

/* Compute the full visual bounding box of a single tile (including icon, hover
 * lift, bounce offset, badge overhang, running indicator dot, and optional bottom
 * shelf reflection strip) in overlay-local backing pixels, clamped to [0, dock_w) x [0, dock_h). */
dock_layout_rect_t dock_layout_tile_visual_rect_with_reflection(const dock_layout_metrics_t *m,
                                                                const dock_layout_tile_t *tile,
                                                                int hovered, int pressed,
                                                                double bounce_offset_pt,
                                                                int has_badge,
                                                                double reflection_h_pt);

dock_layout_rect_t dock_layout_tile_visual_rect(const dock_layout_metrics_t *m,
                                                const dock_layout_tile_t *tile, int hovered,
                                                int pressed, double bounce_offset_pt,
                                                int has_badge);

/* Compute bounding union of two rects (empty rects with w<=0 or h<=0 are ignored). */
dock_layout_rect_t dock_layout_rect_union(dock_layout_rect_t a, dock_layout_rect_t b);

/* Clamp a rect to [0, max_w) x [0, max_h) and expand by pad_px on all sides. */
dock_layout_rect_t dock_layout_rect_expand_clamp(dock_layout_rect_t r, int pad_px, int max_w,
                                                 int max_h);

/* Place a context menu or stack popover clear of both the Dock pill and any
 * horizontally overlapping magnified tile icons by DOCK_LAYOUT_POPUP_GAP_PT. */
void dock_layout_popup_rect(const dock_layout_metrics_t *m, const dock_layout_tile_t *tiles,
                            int count, int hover_idx, int disp_w, int anchor_x_screen, int popup_w,
                            int popup_h, dock_layout_rect_t *out_rect);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_LAYOUT_MATH_H */
