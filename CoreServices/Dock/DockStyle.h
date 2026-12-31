/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_STYLE_H
#define DOCK_STYLE_H

#include "DockLayoutMath.h"

#include <HarmonyShellUI/HSUICanvas.h>
#include <HarmonyShellUI/HSUITheme.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Stateless Dock style interface.
 *
 * A style receives geometry and theme values and returns layout metrics,
 * hit-testing, or drawing; it holds no mutable state and no copy of settings.
 */
typedef struct dock_style_ops {
    const char *name; /* "pill" | "shelf" */

    /* Derive layout spacing and inset metrics from theme + orientation. */
    void (*layout_metrics)(const HSUITheme *theme, dock_orientation_t orient,
                           dock_style_layout_metrics_t *out);

    /* Hit shape: true if surface-local point (lx_pt, ly_pt) is inside the Dock shape. */
    bool (*hit_shape)(const HSUITheme *theme, dock_orientation_t orient, HSUIRectPt bounds_pt,
                      double lx_pt, double ly_pt);

    /* Draw Dock background surface (pill or shelf). */
    void (*draw_background)(HSUICanvas *canvas, const HSUITheme *theme, dock_orientation_t orient,
                            HSUIRectPt bounds_pt);

    /* Draw section separator (vertical for bottom, horizontal for left/right). */
    void (*draw_separator)(HSUICanvas *canvas, const HSUITheme *theme, dock_orientation_t orient,
                           double x_pt, double y_pt, double length_pt);

    /* Draw running application indicator. */
    void (*draw_indicator)(HSUICanvas *canvas, const HSUITheme *theme, dock_orientation_t orient,
                           double cx_pt, double cy_pt);

    /* Draw notification badge pill. */
    void (*draw_badge)(HSUICanvas *canvas, const HSUITheme *theme, const char *badge,
                       double icon_right_pt, double icon_top_pt);

    /* Draw floating Dock tooltip. Returns true if text fit without truncation. */
    bool (*draw_tooltip)(HSUICanvas *canvas, const HSUITheme *theme, const char *utf8);

    /* Draw icon reflection on the Dock surface (no-op when style has no reflection). */
    void (*draw_reflection)(HSUICanvas *canvas, const HSUITheme *theme, dock_orientation_t orient,
                            HSUIRectPt icon_dst_pt, const uint32_t *premul_bgra, int src_w,
                            int src_h);
} dock_style_ops_t;

extern const dock_style_ops_t kDockStylePill;
extern const dock_style_ops_t kDockStyleShelf;

/* Resolve a Dock style by dock.shape name ("pill" | "shelf"). Unknown names fall back to pill. */
const dock_style_ops_t *dock_style_resolve(const char *shape_name);

/* Resolve the active Dock style from theme->styles.dockShape. */
const dock_style_ops_t *dock_style_for_theme(const HSUITheme *theme);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_STYLE_H */
