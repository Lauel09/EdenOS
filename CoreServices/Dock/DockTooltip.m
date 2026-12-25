/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

typedef struct dock_tip_draw_ctx {
    const HSUITheme *theme;
    const char *text;
} dock_tip_draw_ctx_t;

static void dock_tip_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_tip_draw_ctx_t *ctx = (const dock_tip_draw_ctx_t *)userCtx;
    if (!ctx || !ctx->theme || !ctx->text)
        return;
    dock_surface_draw_tooltip(canvas, ctx->theme, ctx->text);
}

void dock_update_tooltip(int show, const char *text, int anchor_local_x, int tile_top_y) {
    int ctx_open = 0, stack_open = 0, screen_locked = 0;
    double raw_scale = 1.0;
    int dock_x = 0, dock_y = 0, disp_w = 0;
    HSUITheme theme_snap;
    uint32_t theme_gen = 0;

    pthread_mutex_lock(&g_lock);
    ctx_open = g_ctx_open;
    stack_open = g_stack_open;
    screen_locked = g_screen_locked;
    raw_scale = g_backing_scale;
    dock_x = g_dock_x;
    dock_y = g_dock_y;
    disp_w = g_disp_w;
    theme_snap = g_theme;
    theme_gen = g_theme_gen;
    pthread_mutex_unlock(&g_lock);

    if (!show || !text || !text[0] || ctx_open || stack_open || screen_locked) {
        if (g_tip_visible && g_tip_win != NULL) {
            g_tip_visible = 0;
            (void)HSUISurfaceWindowHide(g_tip_win);
        }
        return;
    }

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);

    double sc = hm_clamp_scale(raw_scale);
    double w_pt = dock_surface_measure_tooltip_pt(text, &theme_snap, sc);
    if (w_pt < 54.0)
        w_pt = 54.0;
    if (w_pt > (double)TIP_MAX_W)
        w_pt = (double)TIP_MAX_W;
    double h_pt = 25.0;

    int w = hm_pt_to_px(w_pt, sc);
    int h = hm_pt_to_px(h_pt, sc);
    int edge_pad = hm_pt_to_px(8.0, sc);
    int sx = dock_x + anchor_local_x - w / 2;
    if (sx < edge_pad)
        sx = edge_pad;
    if (sx + w > disp_w - edge_pad)
        sx = disp_w - edge_pad - w;
    int sy = dock_y + tile_top_y - h - hm_pt_to_px(10.0, sc);
    if (sy < dock_y + hm_pt_to_px(2.0, sc))
        sy = dock_y + hm_pt_to_px(2.0, sc);
    if (sy < 0)
        sy = 0;

    bool created = (g_tip_win == NULL);
    if (created) {
        g_tip_win = dock_create_surface_window(HM_SHELL_SURFACE_TOOLTIP, HM_WIN_LEVEL_DOCK + 2, sx,
                                               sy, w, h, sc, false, &theme_snap);
        if (!g_tip_win)
            return;
        g_tip_x = sx;
        g_tip_y = sy;
        g_tip_w = w;
        g_tip_h = h;
        g_tip_theme_gen = theme_gen;
    }

    bool bounds_changed = (sx != g_tip_x || sy != g_tip_y || w != g_tip_w || h != g_tip_h);
    bool theme_changed = (g_tip_theme_gen != theme_gen);
    bool content_changed =
        (created || theme_changed ||
         strncmp(g_tip_text_applied, text, sizeof(g_tip_text_applied) - 1) != 0 ||
         g_tip_render_w != w || g_tip_render_h != h || fabs(g_tip_render_scale - sc) > 0.01);

    if (!bounds_changed && !theme_changed && !content_changed && g_tip_visible)
        return;

    if (bounds_changed && !created) {
        if (HSUISurfaceWindowSetFrame(g_tip_win, hm_px_to_pt((double)sx, sc),
                                      hm_px_to_pt((double)sy, sc), hm_px_to_pt((double)w, sc),
                                      hm_px_to_pt((double)h, sc), sc)) {
            g_tip_x = sx;
            g_tip_y = sy;
            g_tip_w = w;
            g_tip_h = h;
        }
    }
    if (theme_changed && !created) {
        (void)HSUISurfaceWindowApplyTheme(g_tip_win, &theme_snap);
        g_tip_theme_gen = theme_gen;
    }
    if (content_changed) {
        dock_tip_draw_ctx_t dctx = {.theme = &theme_snap, .text = text};
        if (HSUISurfaceWindowDraw(g_tip_win, dock_tip_draw_cb, &dctx)) {
            snprintf(g_tip_text_applied, sizeof(g_tip_text_applied), "%s", text);
            g_tip_render_w = w;
            g_tip_render_h = h;
            g_tip_render_scale = sc;
        }
    }
    if (!g_tip_visible) {
        g_tip_visible = 1;
        (void)HSUISurfaceWindowShow(g_tip_win);
    }
}
