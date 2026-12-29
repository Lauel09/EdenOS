/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_SURFACE_DRAW_H
#define DOCK_SURFACE_DRAW_H

#include <HarmonyShellUI/HSUICanvas.h>
#include <HarmonyShellUI/HSUIControls.h>
#include <HarmonyShellUI/HSUITheme.h>
#include <eden/HarmonyMetrics.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dock_squircle_style {
    uint8_t top_r, top_g, top_b;
    uint8_t bot_r, bot_g, bot_b;
    uint8_t sym_r, sym_g, sym_b;
    const char *symbol;
    int is_generic_app;
} dock_squircle_style_t;

/* Populate a deterministic valid HSUITheme fallback when live CoreUI catalog
 * is unavailable (e.g. very early startup or headless tests). */
void dock_surface_fallback_theme(HSUITheme *out, int dark, uint32_t family, uint32_t blur);

/* Resolve canonical corner radius in logical points from HarmonyMetrics.h. */
double dock_surface_corner_radius_pt(uint32_t surface_kind, const HSUITheme *theme);

/* Draw Harmony surface chrome (rounded fill when blur OFF, border + Classic bevel). */
void dock_surface_draw_backdrop(HSUICanvas *canvas, const HSUITheme *theme, uint32_t surface_kind,
                                HSUIRectPt bounds_pt);

/* Draw the Dock pill surface (full canvas bounds). */
void dock_surface_draw_pill(HSUICanvas *canvas, const HSUITheme *theme);

/* Measure total tooltip width (including horizontal padding) and draw a floating Dock tooltip.
 * Returns true if the text fit without truncation. */
double dock_surface_measure_tooltip_pt(const char *utf8, const HSUITheme *theme, double scale);
bool dock_surface_draw_tooltip(HSUICanvas *canvas, const HSUITheme *theme, const char *utf8);

/* Draw the Dock context menu using HarmonyShellUI HSUIControlsDraw. */
bool dock_surface_draw_ctx_menu(HSUICanvas *canvas, const HSUITheme *theme,
                                const HSUIPopoverItem *items, const HSUILayoutResult *layout,
                                const HSUIControlsState *state);

/* Draw stack popover background, header, item count, hairline divider, and empty state. */
void dock_surface_draw_stack_chrome(HSUICanvas *canvas, const HSUITheme *theme, const char *title,
                                    int item_count, double pad_x_pt, double pad_y_pt,
                                    double hdr_h_pt, double cell_h_pt);

/* Draw a stack grid cell hover highlight and centered truncated label. */
void dock_surface_draw_stack_cell_bg(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt cell_pt,
                                     bool hovered);
void dock_surface_draw_stack_cell_label(HSUICanvas *canvas, const HSUITheme *theme,
                                        HSUIRectPt label_pt, const char *name, bool hovered);

/* Draw Dock overlay elements (vertical separator, running indicator, badge pill). */
void dock_surface_draw_separator(HSUICanvas *canvas, const HSUITheme *theme, double x_pt,
                                 double y_pt, double height_pt);
void dock_surface_draw_separator_h(HSUICanvas *canvas, const HSUITheme *theme, double x_pt,
                                   double y_pt, double width_pt);
void dock_surface_draw_running_dot(HSUICanvas *canvas, const HSUITheme *theme, double cx_pt,
                                   double cy_pt);
void dock_surface_draw_badge(HSUICanvas *canvas, const HSUITheme *theme, const char *badge,
                             double icon_right_pt, double icon_top_pt);

/* Blit premultiplied BGRA app icon with NO rectangular grey backdrop tile.
 * Only draws a subtle pressed overlay when pressed is true. */
void dock_surface_draw_icon_pixels(HSUICanvas *canvas, HSUIRectPt dst_pt,
                                   const uint32_t *premul_bgra, int src_w, int src_h, bool pressed,
                                   bool is_classic);

/* Render continuous squircle fallback icon + CoreUI vector symbol via HSUICanvas. */
void dock_surface_draw_squircle_icon(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt dst_pt,
                                     bool pressed, const dock_squircle_style_t *st);

/* Render an open macOS-style tapered wastebasket without an app squircle tile
 * (empty or overflowing with crumpled paper when full). */
void dock_surface_draw_trash_icon(HSUICanvas *canvas, const HSUITheme *theme, HSUIRectPt dst_pt,
                                  bool full, bool pressed);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_SURFACE_DRAW_H */
