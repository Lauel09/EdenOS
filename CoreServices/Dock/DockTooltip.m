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

void dock_update_tooltip(dock_state_t *dock, int show, const char *text, int anchor_local_x,
                         int tile_top_y) {
    if (!dock)
        return;

    int ctx_open = 0, stack_open = 0, screen_locked = 0;
    double raw_scale = 1.0;
    int dock_x = 0, dock_y = 0, disp_w = 0, disp_h = 0;
    int pill_cross_local = 0, pill_thick_px = 0;
    int hover_tile_edge_right = 0, hover_tile_edge_left = 0;
    dock_orientation_t orient = DOCK_ORIENT_BOTTOM;
    HSUITheme theme_snap;
    uint32_t theme_gen = 0;

    pthread_mutex_lock(&dock->lock);
    ctx_open = dock->ctx_open;
    stack_open = dock->stack_open;
    screen_locked = dock->screen_locked;
    raw_scale = dock->backing_scale;
    dock_x = dock->metrics.dock_x;
    dock_y = dock->metrics.dock_y;
    pill_cross_local = dock->metrics.pill_cross_local;
    pill_thick_px = dock->metrics.pill_thick_px;
    hover_tile_edge_right = pill_cross_local + pill_thick_px;
    hover_tile_edge_left = pill_cross_local;
    if (dock->hover_idx >= 0 && dock->hover_idx < dock->tile_count) {
        const dock_tile_t *ht = &dock->tiles[dock->hover_idx];
        int half = ht->draw_size / 2;
        if (ht->local_x + half > hover_tile_edge_right)
            hover_tile_edge_right = ht->local_x + half;
        if (ht->local_x - half < hover_tile_edge_left)
            hover_tile_edge_left = ht->local_x - half;
    }
    disp_w = dock->disp_w;
    disp_h = dock->disp_h;
    orient = dock->metrics.orientation;
    theme_snap = dock->theme;
    theme_gen = dock->theme_gen;
    pthread_mutex_unlock(&dock->lock);

    if (!show || !text || !text[0] || ctx_open || stack_open || screen_locked) {
        if (dock->tip_visible && dock->tip_win != NULL) {
            dock->tip_visible = 0;
            (void)HSUISurfaceWindowHide(dock->tip_win);
        }
        return;
    }

    if (!theme_snap.valid)
        (void)HSUIThemeLoadFallback(&theme_snap, false, false);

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
    int gap_px = hm_pt_to_px(10.0, sc);
    int sx = 0, sy = 0;
    if (orient == DOCK_ORIENT_LEFT) {
        sx = dock_x + hover_tile_edge_right + gap_px;
        sy = dock_y + anchor_local_x - h / 2;
    } else if (orient == DOCK_ORIENT_RIGHT) {
        sx = dock_x + hover_tile_edge_left - w - gap_px;
        sy = dock_y + anchor_local_x - h / 2;
    } else {
        sx = dock_x + anchor_local_x - w / 2;
        sy = dock_y + tile_top_y - h - gap_px;
    }
    if (sx < edge_pad)
        sx = edge_pad;
    if (sx + w > disp_w - edge_pad)
        sx = disp_w - edge_pad - w;
    double mb_pt = (theme_snap.valid && theme_snap.metrics.menuBarHeight > 0.0)
                       ? theme_snap.metrics.menuBarHeight
                       : HM_MENUBAR_HEIGHT_PT;
    int min_y = hm_pt_to_px(mb_pt + 4.0, sc);
    if (sy < min_y)
        sy = min_y;
    if (sy + h > disp_h - edge_pad)
        sy = disp_h - edge_pad - h;
    if (sy < 0)
        sy = 0;

    bool created = (dock->tip_win == NULL);
    if (created) {
        dock->tip_win =
            dock_create_surface_window(dock, HM_SHELL_SURFACE_TOOLTIP, HM_WIN_LEVEL_DOCK + 2, sx,
                                       sy, w, h, sc, false, &theme_snap);
        if (!dock->tip_win)
            return;
        dock->tip_x = sx;
        dock->tip_y = sy;
        dock->tip_w = w;
        dock->tip_h = h;
        dock->tip_theme_gen = theme_gen;
    }

    bool bounds_changed =
        (sx != dock->tip_x || sy != dock->tip_y || w != dock->tip_w || h != dock->tip_h);
    bool size_changed = (w != dock->tip_w || h != dock->tip_h);
    bool theme_changed = (dock->tip_theme_gen != theme_gen);
    bool content_changed =
        (created || theme_changed ||
         strncmp(dock->tip_text_applied, text, sizeof(dock->tip_text_applied) - 1) != 0 ||
         dock->tip_render_w != w || dock->tip_render_h != h ||
         fabs(dock->tip_render_scale - sc) > 0.01);

    if (!bounds_changed && !theme_changed && !content_changed && dock->tip_visible)
        return;

    if (bounds_changed && !created) {
        if (HSUISurfaceWindowSetFrame(dock->tip_win, hm_px_to_pt((double)sx, sc),
                                      hm_px_to_pt((double)sy, sc), hm_px_to_pt((double)w, sc),
                                      hm_px_to_pt((double)h, sc), sc)) {
            dock->tip_x = sx;
            dock->tip_y = sy;
            dock->tip_w = w;
            dock->tip_h = h;
        }
    }
    if (theme_changed && !created) {
        (void)HSUISurfaceWindowApplyTheme(dock->tip_win, &theme_snap);
        dock->tip_theme_gen = theme_gen;
    }
    if (content_changed) {
        dock_tip_draw_ctx_t dctx = {.theme = &theme_snap, .text = text};
        if (HSUISurfaceWindowDraw(dock->tip_win, dock_tip_draw_cb, &dctx)) {
            snprintf(dock->tip_text_applied, sizeof(dock->tip_text_applied), "%s", text);
            dock->tip_render_w = w;
            dock->tip_render_h = h;
            dock->tip_render_scale = sc;
            if (size_changed && !created)
                (void)HSUISurfaceWindowApplyTheme(dock->tip_win, &theme_snap);
        }
    }
    if (!dock->tip_visible) {
        dock->tip_visible = 1;
        (void)HSUISurfaceWindowShow(dock->tip_win);
    }
}
