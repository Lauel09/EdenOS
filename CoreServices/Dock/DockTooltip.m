/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

void dock_update_tooltip(int show, const char *text, int anchor_local_x, int tile_top_y) {
    int ctx_open = 0, stack_open = 0;
    double raw_scale = 1.0;
    int dock_x = 0, dock_y = 0, disp_w = 0;
    int dark_mode = 0;
    uint32_t harmony_family = 0, harmony_blur = 0;

    pthread_mutex_lock(&g_lock);
    ctx_open = g_ctx_open;
    stack_open = g_stack_open;
    raw_scale = g_backing_scale;
    dock_x = g_dock_x;
    dock_y = g_dock_y;
    disp_w = g_disp_w;
    dark_mode = g_dark_mode;
    harmony_family = g_harmony_family;
    harmony_blur = g_harmony_blur;
    pthread_mutex_unlock(&g_lock);

    if (!show || !text || !text[0] || ctx_open || stack_open) {
        if (g_tip_visible && g_tip_wid != 0) {
            g_tip_visible = 0;
            SLSOrderWindow(g_cid, g_tip_wid, kCGSOrderOut, 0);
        }
        return;
    }

    dock_init_coretext_once();
    double sc = hm_clamp_scale(raw_scale);
    double tw = dock_measure_text(text, g_font_tip);
    int pad_w = hm_pt_to_px(24.0, sc);
    int min_w = hm_pt_to_px(54.0, sc);
    int max_w = hm_pt_to_px((double)TIP_MAX_W, sc);
    int w = (int)ceil(tw) + pad_w;
    if (w < min_w)
        w = min_w;
    if (w > max_w)
        w = max_w;
    int h = hm_pt_to_px(25.0, sc);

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

    int created = (g_tip_wid == 0 || g_tip_surf == NULL);
    if (!dock_ensure_popup_window(&g_tip_wid, &g_tip_surf, &g_tip_surf_w, &g_tip_surf_h, w, h, 22))
        return;

    int bounds_changed = (sx != g_tip_x || sy != g_tip_y || w != g_tip_w || h != g_tip_h);
    int style_changed =
        (g_tip_dark_applied != dark_mode || g_tip_family_applied != (int)harmony_family ||
         g_tip_blur_applied != (int)harmony_blur);
    int content_changed =
        (created || strncmp(g_tip_text_applied, text, sizeof(g_tip_text_applied) - 1) != 0 ||
         g_tip_render_w != w || g_tip_render_h != h || g_tip_render_dark != dark_mode ||
         fabs(g_tip_render_scale - sc) > 0.01);

    if (!bounds_changed && !style_changed && !content_changed && g_tip_visible)
        return;

    if (bounds_changed) {
        g_tip_x = sx;
        g_tip_y = sy;
        g_tip_w = w;
        g_tip_h = h;
        dock_set_window_bounds(g_tip_wid, sx, sy, w, h);
    }
    if (style_changed) {
        g_tip_dark_applied = dark_mode;
        g_tip_family_applied = (int)harmony_family;
        g_tip_blur_applied = (int)harmony_blur;
        (void)SLSWindowSetBackdropMaterial(
            g_cid, g_tip_wid, SLBackdropMaterialPopover,
            dark_mode ? SLBackdropAppearanceDark : SLBackdropAppearanceLight,
            harmony_blur ? (float)(20.0 * sc) : 0.0f,
            (float)(((harmony_family == CUIHarmonyThemeFamilyClassic) ? 4.0 : 8.0) * sc), -1.0f);
        (void)SLSSetWindowShadowAndRimParameters(g_cid, g_tip_wid, 10.0 * sc, 0.28, 0, 3.0 * sc, 1);
    }

    if (content_changed) {
        if (dock_ensure_surface_size(&g_tip_surf, &g_tip_surf_w, &g_tip_surf_h, g_tip_wid, w, h) !=
            0)
            return;
        if (IOSurfaceLock(g_tip_surf, 0, NULL) == KERN_SUCCESS) {
            size_t bpr = IOSurfaceGetBytesPerRow(g_tip_surf);
            uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)h);
            if (!base) {
                IOSurfaceUnlock(g_tip_surf, 0, NULL);
                return;
            }
            uint8_t tr = dark_mode ? 244 : 22;
            uint8_t tg = dark_mode ? 247 : 26;
            uint8_t tb = dark_mode ? 252 : 36;
            dock_draw_ct_text(base, bpr, w, h, text, g_font_tip, 0, 0, w, h, 1,
                              (double)(w - hm_pt_to_px(16.0, sc)), tr, tg, tb, 255);
            eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_tip_surf), bpr * (size_t)h);
            IOSurfaceUnlock(g_tip_surf, 0, NULL);
        }
        snprintf(g_tip_text_applied, sizeof(g_tip_text_applied), "%s", text);
        g_tip_render_w = w;
        g_tip_render_h = h;
        g_tip_render_dark = dark_mode;
        g_tip_render_scale = sc;
        dock_sls_flush(g_tip_wid, w, h);
    }
    if (!g_tip_visible) {
        g_tip_visible = 1;
        SLSOrderWindow(g_cid, g_tip_wid, kCGSOrderAbove, 0);
    }
}

/* ---- Main Dock Rendering (Frosted Pill Window + Transparent Icon Overlay) ---- */
