/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

void dock_render_ctx_locked(void) {
    if (!g_ctx_surf || g_ctx_wid == 0 || !g_ctx_open)
        return;
    dock_init_coretext_once();

    double sc = hm_clamp_scale(g_backing_scale);
    /* Sync Harmony backdrop appearance + tight bounds */
    float ctx_rad = (float)(((g_harmony_family == CUIHarmonyThemeFamilyClassic) ? 4.0 : 10.0) * sc);
    float ctx_blur = g_harmony_blur ? (float)(22.0 * sc) : 0.0f;
    (void)SLSWindowSetBackdropMaterial(g_cid, g_ctx_wid, SLBackdropMaterialMenu,
                                       g_dark_mode ? SLBackdropAppearanceDark
                                                   : SLBackdropAppearanceLight,
                                       ctx_blur, ctx_rad, -1.0f);
    (void)SLSSetWindowShadowAndRimParameters(g_cid, g_ctx_wid, 14.0 * sc, 0.32, 0, 5.0 * sc, 1);

    int W = g_ctx_w, H = g_ctx_h;
    if (dock_ensure_surface_size(&g_ctx_surf, &g_ctx_surf_w, &g_ctx_surf_h, g_ctx_wid, W, H) != 0)
        return;
    if (IOSurfaceLock(g_ctx_surf, 0, NULL) != KERN_SUCCESS)
        return;
    size_t bpr = IOSurfaceGetBytesPerRow(g_ctx_surf);
    /* Clear to fully transparent — SkyLight compositor provides the frosted glass */
    uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)H);
    if (!base) {
        IOSurfaceUnlock(g_ctx_surf, 0, NULL);
        return;
    }

    uint8_t fg_r = g_dark_mode ? 242 : 24;
    uint8_t fg_g = g_dark_mode ? 245 : 28;
    uint8_t fg_b = g_dark_mode ? 250 : 38;
    uint8_t dim_r = g_dark_mode ? 136 : 142;
    uint8_t dim_g = g_dark_mode ? 142 : 148;
    uint8_t dim_b = g_dark_mode ? 154 : 160;
    uint8_t sep_r = g_dark_mode ? 255 : 0;
    uint8_t sep_g = g_dark_mode ? 255 : 0;
    uint8_t sep_b = g_dark_mode ? 255 : 0;
    uint8_t sep_a = g_dark_mode ? 38 : 30;
    uint8_t sel_r = 15, sel_g = 118, sel_b = 110;
    dock_get_accent_rgb(&sel_r, &sel_g, &sel_b);

    int sep_inset = hm_pt_to_px(12.0, sc);
    int sep_h = (sc >= 1.5) ? 2 : 1;
    int hov_inset = hm_pt_to_px(5.0, sc);
    int hov_pad_y = hm_pt_to_px(1.0, sc);
    int hov_rad = hm_pt_to_px(5.0, sc);
    int txt_x = hm_pt_to_px(14.0, sc);

    for (int i = 0; i < g_ctx_item_count; i++) {
        dock_ctx_item_t *it = &g_ctx_items[i];
        if (it->is_sep) {
            int sy = (it->y0 + it->y1) / 2;
            fill_rrect(base, bpr, W, H, sep_inset, sy, W - sep_inset * 2, sep_h, 0, sep_r, sep_g,
                       sep_b, sep_a);
            continue;
        }
        int hov = (i == g_ctx_hover_row && it->enabled);
        if (hov) {
            fill_rrect(base, bpr, W, H, hov_inset, it->y0 + hov_pad_y, W - hov_inset * 2,
                       (it->y1 - it->y0) - hov_pad_y * 2, hov_rad, sel_r, sel_g, sel_b, 255);
        }
        uint8_t tr = hov ? 255 : (it->enabled ? fg_r : dim_r);
        uint8_t tg = hov ? 255 : (it->enabled ? fg_g : dim_g);
        uint8_t tb = hov ? 255 : (it->enabled ? fg_b : dim_b);
        dock_draw_ct_text(base, bpr, W, H, it->label, g_font_ctx, txt_x, it->y0, W - txt_x * 2,
                          it->y1 - it->y0, 0, (double)(W - txt_x * 2), tr, tg, tb, 255);
    }

    eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_ctx_surf), bpr * (size_t)H);
    IOSurfaceUnlock(g_ctx_surf, 0, NULL);
    dock_sls_flush(g_ctx_wid, W, H);
    dock_write_ready_file_locked();
}

void dock_close_ctx_locked(void) {
    if (!g_ctx_open)
        return;
    g_ctx_open = 0;
    g_ctx_tile_idx = -1;
    g_ctx_hover_row = -1;
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    if (g_ctx_wid != 0)
        SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderOut, 0);
    dock_render_locked();
}

void dock_open_ctx_locked(int tile_idx) {
    if (tile_idx < 0 || tile_idx >= g_tile_count)
        return;
    double sc = hm_clamp_scale(g_backing_scale);
    int menu_w = hm_pt_to_px((double)CTX_MENU_W, sc);
    int max_h = hm_pt_to_px((double)CTX_MAX_H, sc);
    int pad_y = hm_pt_to_px((double)CTX_PAD_Y, sc);
    int row_h = hm_pt_to_px((double)CTX_ROW_H, sc);
    int sep_h = hm_pt_to_px(9.0, sc);
    if (!dock_ensure_popup_window(&g_ctx_wid, &g_ctx_surf, &g_ctx_surf_w, &g_ctx_surf_h, menu_w,
                                  max_h, 24))
        return;
    if (g_tiles[tile_idx].kind == DOCK_TILE_STACK_APPS ||
        g_tiles[tile_idx].kind == DOCK_TILE_STACK_DOWNLOADS)
        return;
    dock_close_stack_locked();

    g_ctx_tile_idx = tile_idx;
    g_ctx_target = g_tiles[tile_idx];
    g_ctx_item_count = 0;
    g_ctx_hover_row = -1;

    int y = pad_y;
    /* Row 0: Open or Show */
    dock_ctx_item_t *it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_OPEN_OR_SHOW;
    it->enabled = 1;
    snprintf(it->label, sizeof(it->label), "%s", g_ctx_target.is_running ? "Show" : "Open");
    it->y0 = y;
    it->y1 = y + row_h;
    y += row_h;

    /* Separator */
    it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->is_sep = 1;
    it->y0 = y;
    it->y1 = y + sep_h;
    y += sep_h;

    /* Options -> Keep in Dock / Remove from Dock */
    it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    if (g_ctx_target.is_pinned) {
        it->action = CTX_ACT_REMOVE_FROM_DOCK;
        it->enabled = (g_ctx_target.app_path[0] != '\0');
        snprintf(it->label, sizeof(it->label), "Remove from Dock");
    } else {
        it->action = CTX_ACT_KEEP_IN_DOCK;
        it->enabled = (g_ctx_target.app_path[0] != '\0');
        snprintf(it->label, sizeof(it->label), "Keep in Dock");
    }
    it->y0 = y;
    it->y1 = y + row_h;
    y += row_h;

    /* Quit (when running) */
    if (g_ctx_target.is_running) {
        it = &g_ctx_items[g_ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->is_sep = 1;
        it->y0 = y;
        it->y1 = y + sep_h;
        y += sep_h;

        it = &g_ctx_items[g_ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->action = CTX_ACT_QUIT;
        it->enabled = 1;
        snprintf(it->label, sizeof(it->label), "Quit");
        it->y0 = y;
        it->y1 = y + row_h;
        y += row_h;
    }

    g_ctx_w = menu_w;
    g_ctx_h = y + pad_y;
    if (g_ctx_h > max_h)
        g_ctx_h = max_h;

    int margin = hm_pt_to_px(8.0, sc);
    int menubar_h = hm_pt_to_px(HM_MENUBAR_HEIGHT_PT, sc);
    int anchor_x = g_dock_x + g_ctx_target.local_x;
    int px = anchor_x - g_ctx_w / 2;
    if (px < margin)
        px = margin;
    if (px + g_ctx_w > g_disp_w - margin)
        px = g_disp_w - g_ctx_w - margin;
    int py = g_dock_y + g_pill_y_local - g_ctx_h - hm_pt_to_px(10.0, sc);
    if (py < menubar_h + margin)
        py = menubar_h + margin;
    g_ctx_x = px;
    g_ctx_y = py;
    g_ctx_open = 1;

    dock_set_window_bounds(g_ctx_wid, g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h);
    dock_render_ctx_locked();
    SLSOrderWindow(g_cid, g_ctx_wid, kCGSOrderAbove, 0);
    dock_render_locked();
    fprintf(stderr, "DOCK: context menu opened tile=%s rect=(%d,%d %dx%d)\n", g_ctx_target.name,
            g_ctx_x, g_ctx_y, g_ctx_w, g_ctx_h);
}

/* ---- /Applications & ~/Downloads Frosted Stack Popover ---- */

void dock_execute_ctx_action(int action, const dock_tile_t *target) {
    if (action == CTX_ACT_OPEN_OR_SHOW) {
        dock_launch_tile_async(target, !target->is_running);
    } else if (action == CTX_ACT_KEEP_IN_DOCK) {
        pthread_mutex_lock(&g_lock);
        dock_add_pin_path_locked(target->app_path);
        dock_save_prefs_locked();
        ca_msg_win_list_rep_t wl;
        memset(&wl, 0, sizeof(wl));
        dock_sls_win_list(&wl);
        dock_rebuild_tiles_locked(&wl);
        dock_render_locked();
        pthread_mutex_unlock(&g_lock);
        fprintf(stderr, "DOCK: context menu Keep in Dock path=%s\n", target->app_path);
    } else if (action == CTX_ACT_REMOVE_FROM_DOCK) {
        pthread_mutex_lock(&g_lock);
        dock_remove_pin_path_locked(target->app_path);
        dock_save_prefs_locked();
        ca_msg_win_list_rep_t wl;
        memset(&wl, 0, sizeof(wl));
        dock_sls_win_list(&wl);
        dock_rebuild_tiles_locked(&wl);
        dock_render_locked();
        pthread_mutex_unlock(&g_lock);
        fprintf(stderr, "DOCK: context menu Remove from Dock path=%s\n", target->app_path);
    } else if (action == CTX_ACT_QUIT) {
        pid_t pids[16];
        int npids = 0;
        if (target->app_path[0]) {
            npids = dock_collect_pids_for_app_path(target->app_path, target->exec_name, 1, pids,
                                                   (int)(sizeof(pids) / sizeof(pids[0])));
        }
        if (target->pid > 1) {
            int seen = 0;
            for (int i = 0; i < npids; i++) {
                if (pids[i] == target->pid) {
                    seen = 1;
                    break;
                }
            }
            if (!seen && npids < (int)(sizeof(pids) / sizeof(pids[0])))
                pids[npids++] = target->pid;
        }
        if (npids == 0) {
            pid_t fallback = dock_find_pid_for_app(target->name, target->exec_name, NULL, 0);
            if (fallback > 1)
                pids[npids++] = fallback;
        }
        if (npids > 0) {
            for (int i = 0; i < npids; i++) {
                int krc = kill(pids[i], SIGTERM);
                fprintf(stderr, "DOCK: context menu Quit name=%s pid=%d rc=%d\n", target->name,
                        (int)pids[i], krc);
            }
            if (target->wid == 0) {
                for (int w = 0; w < 8; w++) {
                    int any_alive = 0;
                    for (int i = 0; i < npids; i++) {
                        if (kill(pids[i], 0) == 0) {
                            any_alive = 1;
                            break;
                        }
                    }
                    if (!any_alive)
                        break;
                    usleep(25000);
                }
                pthread_mutex_lock(&g_lock);
                ca_msg_win_list_rep_t wl;
                memset(&wl, 0, sizeof(wl));
                dock_sls_win_list(&wl);
                dock_rebuild_tiles_locked(&wl);
                dock_render_locked();
                pthread_mutex_unlock(&g_lock);
            }
        } else {
            fprintf(stderr, "DOCK: context menu Quit name=%s pid=not_found\n", target->name);
        }
    }
}
