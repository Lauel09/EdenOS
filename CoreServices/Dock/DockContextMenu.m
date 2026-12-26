/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

typedef struct dock_ctx_draw_ctx {
    const HSUITheme *theme;
    const HSUIPopoverItem *items;
    const HSUILayoutResult *layout;
    const HSUIControlsState *state;
} dock_ctx_draw_ctx_t;

static void dock_ctx_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_ctx_draw_ctx_t *ctx = (const dock_ctx_draw_ctx_t *)userCtx;
    if (!ctx || !ctx->theme || !ctx->items || !ctx->layout || !ctx->state)
        return;
    (void)dock_surface_draw_ctx_menu(canvas, ctx->theme, ctx->items, ctx->layout, ctx->state);
}

static void dock_build_ctx_hsui_items(const dock_ctx_item_t *src, int count, HSUIPopoverItem *dst) {
    for (int i = 0; i < count; i++) {
        memset(&dst[i], 0, sizeof(dst[i]));
        dst[i].itemId = src[i].action;
        if (src[i].is_sep) {
            dst[i].kind = HSUIControlKindSeparator;
            dst[i].enabled = false;
        } else {
            dst[i].kind = HSUIControlKindMenuRow;
            dst[i].enabled = (src[i].enabled != 0);
            dst[i].label = src[i].label;
        }
    }
}

void dock_render_ctx(void) {
    int W = 0, H = 0, X = 0, Y = 0, item_count = 0, hover_row = -1;
    double raw_scale = 1.0;
    HSUITheme theme_snap;
    dock_ctx_item_t local_items[CTX_MAX_ITEMS];
    HSUIPopoverItem hsui_items[CTX_MAX_ITEMS];
    HSUILayoutResult layout_snap;
    HSUIControlsState state_snap;
    HSUISurfaceWindow *win = NULL;

    pthread_mutex_lock(&g_lock);
    if (!g_ctx_win || !g_ctx_open) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    X = g_ctx_x;
    Y = g_ctx_y;
    W = g_ctx_w;
    H = g_ctx_h;
    item_count = g_ctx_item_count;
    if (item_count > CTX_MAX_ITEMS)
        item_count = CTX_MAX_ITEMS;
    memcpy(local_items, g_ctx_items, (size_t)item_count * sizeof(local_items[0]));
    hover_row = g_ctx_hover_row;
    raw_scale = g_backing_scale;
    theme_snap = g_theme;
    win = g_ctx_win;
    dock_build_ctx_hsui_items(g_ctx_items, item_count, g_ctx_hsui_items);
    if (HSUIPopoverLayoutCompute(&g_theme, HM_SHELL_SURFACE_MENU, (double)CTX_MENU_W,
                                 g_ctx_hsui_items, (size_t)item_count, &g_ctx_layout)) {
        double sc = hm_clamp_scale(g_backing_scale);
        for (int i = 0; i < item_count && (size_t)i < g_ctx_layout.itemCount; i++) {
            const HSUIRectPt *r = g_ctx_items[i].is_sep ? &g_ctx_layout.items[i].framePt
                                                        : &g_ctx_layout.items[i].hitRectPt;
            g_ctx_items[i].y0 = hm_pt_to_px(r->y, sc);
            g_ctx_items[i].y1 = hm_pt_to_px(r->y + r->height, sc);
        }
    }
    layout_snap = g_ctx_layout;
    HSUIControlsStateInit(&g_ctx_state);
    g_ctx_state.hoveredIndex = hover_row;
    state_snap = g_ctx_state;
    dock_write_ready_file_locked();
    pthread_mutex_unlock(&g_lock);

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);
    if (!layout_snap.valid)
        return;

    dock_build_ctx_hsui_items(local_items, item_count, hsui_items);
    double sc = hm_clamp_scale(raw_scale);
    (void)HSUISurfaceWindowSetFrame(win, hm_px_to_pt((double)X, sc), hm_px_to_pt((double)Y, sc),
                                    hm_px_to_pt((double)W, sc), hm_px_to_pt((double)H, sc), sc);
    (void)HSUISurfaceWindowApplyTheme(win, &theme_snap);
    dock_ctx_draw_ctx_t dctx = {
        .theme = &theme_snap,
        .items = hsui_items,
        .layout = &layout_snap,
        .state = &state_snap,
    };
    (void)HSUISurfaceWindowDraw(win, dock_ctx_draw_cb, &dctx);
}

void dock_close_ctx(void) {
    HSUISurfaceWindow *win = NULL;
    uint64_t close_gen = 0;
    pthread_mutex_lock(&g_lock);
    if (!g_ctx_open) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    g_ctx_open = 0;
    close_gen = g_ctx_open_gen;
    g_ctx_needs_order_out = 0;
    g_ctx_tile_idx = -1;
    g_ctx_hover_row = -1;
    g_ctx_state.hoveredIndex = -1;
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    win = g_ctx_win;
    pthread_mutex_unlock(&g_lock);

    if (win != NULL)
        (void)HSUISurfaceWindowHide(win);
    dock_disarm_hover_watchdog();
    dock_overlay_close_async(DOCK_OVERLAY_CTX, close_gen);
    dock_render();
}

void dock_open_ctx(int tile_idx) {
    dock_close_stack();

    double raw_scale = 1.0;
    HSUITheme theme_snap;
    pthread_mutex_lock(&g_lock);
    if (g_screen_locked || tile_idx < 0 || tile_idx >= g_tile_count ||
        g_tiles[tile_idx].kind == DOCK_TILE_STACK_APPS ||
        g_tiles[tile_idx].kind == DOCK_TILE_STACK_DOWNLOADS) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    raw_scale = g_backing_scale;
    theme_snap = g_theme;
    pthread_mutex_unlock(&g_lock);

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);

    double sc = hm_clamp_scale(raw_scale);
    int menu_w = hm_pt_to_px((double)CTX_MENU_W, sc);
    int max_h = hm_pt_to_px((double)CTX_MAX_H, sc);

    int ctx_x = 0, ctx_y = 0, ctx_w = 0, ctx_h = 0;
    uint64_t open_gen = 0;
    char target_name[64];
    target_name[0] = '\0';

    pthread_mutex_lock(&g_lock);
    if (g_screen_locked || tile_idx < 0 || tile_idx >= g_tile_count ||
        g_tiles[tile_idx].kind == DOCK_TILE_STACK_APPS ||
        g_tiles[tile_idx].kind == DOCK_TILE_STACK_DOWNLOADS) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    g_ctx_tile_idx = tile_idx;
    g_ctx_target = g_tiles[tile_idx];
    g_ctx_item_count = 0;
    g_ctx_hover_row = -1;

    /* Row 0: Open or Show */
    dock_ctx_item_t *it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_OPEN_OR_SHOW;
    it->enabled = 1;
    snprintf(it->label, sizeof(it->label), "%s", g_ctx_target.is_running ? "Show" : "Open");

    /* Separator */
    it = &g_ctx_items[g_ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->is_sep = 1;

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

    /* Quit (when running) */
    if (g_ctx_target.is_running) {
        it = &g_ctx_items[g_ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->is_sep = 1;

        it = &g_ctx_items[g_ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->action = CTX_ACT_QUIT;
        it->enabled = 1;
        snprintf(it->label, sizeof(it->label), "Quit");
    }

    dock_build_ctx_hsui_items(g_ctx_items, g_ctx_item_count, g_ctx_hsui_items);
    HSUIControlsStateInit(&g_ctx_state);
    if (!HSUIPopoverLayoutCompute(&theme_snap, HM_SHELL_SURFACE_MENU, (double)CTX_MENU_W,
                                  g_ctx_hsui_items, (size_t)g_ctx_item_count, &g_ctx_layout)) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    for (int i = 0; i < g_ctx_item_count && (size_t)i < g_ctx_layout.itemCount; i++) {
        const HSUIRectPt *r = g_ctx_items[i].is_sep ? &g_ctx_layout.items[i].framePt
                                                    : &g_ctx_layout.items[i].hitRectPt;
        g_ctx_items[i].y0 = hm_pt_to_px(r->y, sc);
        g_ctx_items[i].y1 = hm_pt_to_px(r->y + r->height, sc);
    }

    dock_compute_layout_locked();
    dock_layout_tile_t ltiles[DOCK_MAX_TILES];
    int lcount = g_tile_count;
    if (lcount > DOCK_MAX_TILES)
        lcount = DOCK_MAX_TILES;
    for (int i = 0; i < lcount; i++) {
        ltiles[i].group = (g_tiles[i].kind == DOCK_TILE_PINNED)      ? 0
                          : (g_tiles[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                                     : 2;
        ltiles[i].base_x = g_tiles[i].base_x;
        ltiles[i].local_x = g_tiles[i].local_x;
        ltiles[i].draw_size = g_tiles[i].draw_size;
        ltiles[i].scale = g_tiles[i].scale;
    }

    g_ctx_w = menu_w;
    g_ctx_h = hm_pt_to_px(g_ctx_layout.totalHeightPt, sc);
    if (g_ctx_h > max_h)
        g_ctx_h = max_h;

    int anchor_x = g_dock_x + g_tiles[tile_idx].local_x;
    dock_layout_rect_t pop_rect;
    dock_layout_popup_rect(&g_layout_metrics, ltiles, lcount, g_hover_idx, g_disp_w, anchor_x,
                           g_ctx_w, g_ctx_h, &pop_rect);
    g_ctx_x = pop_rect.x;
    g_ctx_y = pop_rect.y;
    g_ctx_open = 1;
    g_ctx_open_gen++;
    open_gen = g_ctx_open_gen;
    g_ctx_needs_order_out = 0;

    ctx_x = g_ctx_x;
    ctx_y = g_ctx_y;
    ctx_w = g_ctx_w;
    ctx_h = g_ctx_h;
    snprintf(target_name, sizeof(target_name), "%s", g_ctx_target.name);
    pthread_mutex_unlock(&g_lock);

    if (!g_ctx_win) {
        g_ctx_win = dock_create_surface_window(HM_SHELL_SURFACE_MENU, HM_WIN_LEVEL_POPUP_MENU,
                                               ctx_x, ctx_y, ctx_w, ctx_h, sc, false, &theme_snap);
        if (!g_ctx_win) {
            pthread_mutex_lock(&g_lock);
            g_ctx_open = 0;
            pthread_mutex_unlock(&g_lock);
            return;
        }
    }

    dock_disarm_hover_watchdog();
    dock_render_ctx();
    (void)HSUISurfaceWindowShow(g_ctx_win);
    dock_overlay_open_async(
        DOCK_OVERLAY_CTX,
        CGRectMake(hm_px_to_pt((double)ctx_x, sc), hm_px_to_pt((double)ctx_y, sc),
                   hm_px_to_pt((double)ctx_w, sc), hm_px_to_pt((double)ctx_h, sc)),
        HSUISurfaceWindowGetWindowID(g_ctx_win), open_gen);
    dock_render();
    fprintf(stderr, "DOCK: context menu opened tile=%s rect=(%d,%d %dx%d)\n", target_name, ctx_x,
            ctx_y, ctx_w, ctx_h);
}

void dock_execute_ctx_action(int action, const dock_tile_t *target) {
    if (!target)
        return;
    pthread_mutex_lock(&g_lock);
    int allowed = dock_lock_guard_action(g_screen_locked);
    pthread_mutex_unlock(&g_lock);
    if (!allowed) {
        fprintf(stderr, "DOCK: context menu action=%d refused tile=%s (screen locked)\n", action,
                target->name);
        return;
    }

    if (action == CTX_ACT_OPEN_OR_SHOW) {
        dock_launch_tile_async(target, !target->is_running);
    } else if (action == CTX_ACT_KEEP_IN_DOCK) {
        pthread_mutex_lock(&g_lock);
        dock_add_pin_path_locked(target->app_path);
        dock_save_prefs_locked();
        pthread_mutex_unlock(&g_lock);

        ca_msg_win_list_rep_t wl;
        memset(&wl, 0, sizeof(wl));
        int wl_ok = (dock_sls_win_list(&wl) == 0);
        int rebuilt = 0;
        (void)dock_apply_win_list_query(wl_ok, &wl, 1, 0, &rebuilt);
        if (wl_ok)
            dock_watch_running_tiles();
        if (rebuilt)
            dock_render();
        fprintf(stderr, "DOCK: context menu Keep in Dock path=%s wl_ok=%d\n", target->app_path,
                wl_ok);
    } else if (action == CTX_ACT_REMOVE_FROM_DOCK) {
        pthread_mutex_lock(&g_lock);
        dock_remove_pin_path_locked(target->app_path);
        dock_save_prefs_locked();
        pthread_mutex_unlock(&g_lock);

        ca_msg_win_list_rep_t wl;
        memset(&wl, 0, sizeof(wl));
        int wl_ok = (dock_sls_win_list(&wl) == 0);
        int rebuilt = 0;
        (void)dock_apply_win_list_query(wl_ok, &wl, 1, 0, &rebuilt);
        if (wl_ok)
            dock_watch_running_tiles();
        if (rebuilt)
            dock_render();
        fprintf(stderr, "DOCK: context menu Remove from Dock path=%s wl_ok=%d\n", target->app_path,
                wl_ok);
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
        pthread_mutex_lock(&g_lock);
        allowed = dock_lock_guard_action(g_screen_locked);
        pthread_mutex_unlock(&g_lock);
        if (!allowed) {
            fprintf(stderr, "DOCK: context menu Quit refused tile=%s (screen locked)\n",
                    target->name);
            return;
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
                ca_msg_win_list_rep_t wl;
                memset(&wl, 0, sizeof(wl));
                int wl_ok = (dock_sls_win_list(&wl) == 0);
                int rebuilt = 0;
                (void)dock_apply_win_list_query(wl_ok, &wl, 0, 0, &rebuilt);
                if (wl_ok)
                    dock_watch_running_tiles();
                if (rebuilt)
                    dock_render();
            }
        } else {
            fprintf(stderr, "DOCK: context menu Quit name=%s pid=not_found\n", target->name);
        }
    }
}
