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
            dst[i].checked = (src[i].checked != 0);
            dst[i].hasSubmenu = (src[i].has_submenu != 0);
            dst[i].label = src[i].label;
        }
    }
}

void dock_render_ctx(dock_state_t *dock) {
    if (!dock)
        return;
    int W = 0, H = 0, X = 0, Y = 0, item_count = 0, hover_row = -1;
    double raw_scale = 1.0;
    HSUITheme theme_snap;
    dock_ctx_item_t local_items[CTX_MAX_ITEMS];
    HSUIPopoverItem hsui_items[CTX_MAX_ITEMS];
    HSUILayoutResult layout_snap;
    HSUIControlsState state_snap;
    HSUISurfaceWindow *win = NULL;

    pthread_mutex_lock(&dock->lock);
    if (!dock->ctx_win || !dock->ctx_open) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    X = dock->ctx_x;
    Y = dock->ctx_y;
    W = dock->ctx_w;
    H = dock->ctx_h;
    item_count = dock->ctx_item_count;
    if (item_count > CTX_MAX_ITEMS)
        item_count = CTX_MAX_ITEMS;
    memcpy(local_items, dock->ctx_items, (size_t)item_count * sizeof(local_items[0]));
    hover_row = dock->ctx_hover_row;
    raw_scale = dock->backing_scale;
    theme_snap = dock->theme;
    win = dock->ctx_win;
    dock_build_ctx_hsui_items(dock->ctx_items, item_count, dock->ctx_hsui_items);
    if (HSUIPopoverLayoutCompute(&dock->theme, HM_SHELL_SURFACE_MENU, (double)CTX_MENU_W,
                                 dock->ctx_hsui_items, (size_t)item_count, &dock->ctx_layout)) {
        double sc = hm_clamp_scale(dock->backing_scale);
        for (int i = 0; i < item_count && (size_t)i < dock->ctx_layout.itemCount; i++) {
            const HSUIRectPt *r = dock->ctx_items[i].is_sep ? &dock->ctx_layout.items[i].framePt
                                                            : &dock->ctx_layout.items[i].hitRectPt;
            dock->ctx_items[i].y0 = hm_pt_to_px(r->y, sc);
            dock->ctx_items[i].y1 = hm_pt_to_px(r->y + r->height, sc);
        }
    }
    layout_snap = dock->ctx_layout;
    HSUIControlsStateInit(&dock->ctx_state);
    dock->ctx_state.hoveredIndex = hover_row;
    state_snap = dock->ctx_state;
    pthread_mutex_unlock(&dock->lock);

    dock_write_ready_file_snapshot(dock);

    if (!theme_snap.valid)
        (void)HSUIThemeLoadFallback(&theme_snap, false, false);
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

void dock_close_submenu(dock_state_t *dock) {
    if (!dock)
        return;
    HSUISurfaceWindow *swin = NULL;
    pthread_mutex_lock(&dock->lock);
    if (!dock->sub_open) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    dock->sub_open = 0;
    dock->sub_hover_row = -1;
    dock->sub_state.hoveredIndex = -1;
    swin = dock->sub_win;
    pthread_mutex_unlock(&dock->lock);
    if (swin)
        (void)HSUISurfaceWindowHide(swin);
}

void dock_render_submenu(dock_state_t *dock) {
    if (!dock)
        return;
    int W = 0, H = 0, X = 0, Y = 0, item_count = 0, hover_row = -1;
    double raw_scale = 1.0;
    HSUITheme theme_snap;
    dock_ctx_item_t local_items[4];
    HSUIPopoverItem hsui_items[4];
    HSUILayoutResult layout_snap;
    HSUIControlsState state_snap;
    HSUISurfaceWindow *win = NULL;

    pthread_mutex_lock(&dock->lock);
    if (!dock->sub_win || !dock->sub_open) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    X = dock->sub_x;
    Y = dock->sub_y;
    W = dock->sub_w;
    H = dock->sub_h;
    item_count = dock->sub_item_count;
    if (item_count > 4)
        item_count = 4;
    memcpy(local_items, dock->sub_items, (size_t)item_count * sizeof(local_items[0]));
    hover_row = dock->sub_hover_row;
    raw_scale = dock->backing_scale;
    theme_snap = dock->theme;
    win = dock->sub_win;
    dock_build_ctx_hsui_items(dock->sub_items, item_count, dock->sub_hsui_items);
    (void)HSUIPopoverLayoutCompute(&dock->theme, HM_SHELL_SURFACE_MENU, 132.0, dock->sub_hsui_items,
                                   (size_t)item_count, &dock->sub_layout);
    layout_snap = dock->sub_layout;
    HSUIControlsStateInit(&dock->sub_state);
    dock->sub_state.hoveredIndex = hover_row;
    state_snap = dock->sub_state;
    pthread_mutex_unlock(&dock->lock);

    if (!theme_snap.valid)
        (void)HSUIThemeLoadFallback(&theme_snap, false, false);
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

void dock_open_position_submenu(dock_state_t *dock, int parent_row_idx) {
    if (!dock)
        return;
    HSUITheme theme_snap;
    double sc = 1.0;
    int sx = 0, sy = 0, sw = 0, sh = 0;

    pthread_mutex_lock(&dock->lock);
    if (!dock->ctx_open || dock->screen_locked) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    sc = hm_clamp_scale(dock->backing_scale);
    theme_snap = dock->theme;
    if (!theme_snap.valid)
        (void)HSUIThemeLoadFallback(&theme_snap, false, false);

    dock->sub_item_count = 0;
    dock->sub_hover_row = -1;

    dock_ctx_item_t *it = &dock->sub_items[dock->sub_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_POS_LEFT;
    it->enabled = 1;
    it->checked = (dock->prefs.orientation == DOCK_ORIENT_LEFT) ? 1 : 0;
    snprintf(it->label, sizeof(it->label), "Left");

    it = &dock->sub_items[dock->sub_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_POS_BOTTOM;
    it->enabled = 1;
    it->checked = (dock->prefs.orientation == DOCK_ORIENT_BOTTOM) ? 1 : 0;
    snprintf(it->label, sizeof(it->label), "Bottom");

    it = &dock->sub_items[dock->sub_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_POS_RIGHT;
    it->enabled = 1;
    it->checked = (dock->prefs.orientation == DOCK_ORIENT_RIGHT) ? 1 : 0;
    snprintf(it->label, sizeof(it->label), "Right");

    dock_build_ctx_hsui_items(dock->sub_items, dock->sub_item_count, dock->sub_hsui_items);
    HSUIControlsStateInit(&dock->sub_state);
    if (!HSUIPopoverLayoutCompute(&theme_snap, HM_SHELL_SURFACE_MENU, 132.0, dock->sub_hsui_items,
                                  (size_t)dock->sub_item_count, &dock->sub_layout)) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }

    sw = hm_pt_to_px(132.0, sc);
    sh = hm_pt_to_px(dock->sub_layout.totalHeightPt, sc);
    int row_y = dock->ctx_y;
    if (parent_row_idx >= 0 && parent_row_idx < dock->ctx_item_count)
        row_y = dock->ctx_y + dock->ctx_items[parent_row_idx].y0;
    int overlap = hm_pt_to_px(2.0, sc);
    int pad = hm_pt_to_px(8.0, sc);
    sx = dock->ctx_x + dock->ctx_w - overlap;
    if (sx + sw > dock->disp_w - pad)
        sx = dock->ctx_x - sw + overlap;
    if (sx < pad)
        sx = pad;
    sy = row_y - hm_pt_to_px(4.0, sc);
    double mb_pt = (dock->metrics.menu_bar_height_pt > 0.0) ? dock->metrics.menu_bar_height_pt
                                                            : HM_MENUBAR_HEIGHT_PT;
    int min_y = hm_pt_to_px(mb_pt + 4.0, sc);
    if (sy < min_y)
        sy = min_y;
    if (sy + sh > dock->disp_h - pad)
        sy = dock->disp_h - pad - sh;

    dock->sub_x = sx;
    dock->sub_y = sy;
    dock->sub_w = sw;
    dock->sub_h = sh;
    dock->sub_open = 1;
    pthread_mutex_unlock(&dock->lock);

    if (!dock->sub_win) {
        dock->sub_win =
            dock_create_surface_window(dock, HM_SHELL_SURFACE_MENU, HM_WIN_LEVEL_POPUP_MENU + 1, sx,
                                       sy, sw, sh, sc, false, &theme_snap);
        if (!dock->sub_win) {
            pthread_mutex_lock(&dock->lock);
            dock->sub_open = 0;
            pthread_mutex_unlock(&dock->lock);
            return;
        }
    }
    dock_render_submenu(dock);
    (void)HSUISurfaceWindowShow(dock->sub_win);
}

void dock_close_ctx(dock_state_t *dock) {
    if (!dock)
        return;
    dock_close_submenu(dock);
    HSUISurfaceWindow *win = NULL;
    uint64_t close_gen = 0;
    pthread_mutex_lock(&dock->lock);
    if (!dock->ctx_open) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    dock->ctx_open = 0;
    close_gen = dock->ctx_open_gen;
    dock->ctx_needs_order_out = 0;
    dock->ctx_tile_idx = -1;
    dock->ctx_hover_row = -1;
    dock->ctx_state.hoveredIndex = -1;
    dock->hover_active = 0;
    dock->hover_local_axis = -1;
    dock->hover_idx = -1;
    dock_anim_set_hover(&dock->anim, false, 0.0, dock_anim_now_ns());
    win = dock->ctx_win;
    pthread_mutex_unlock(&dock->lock);

    if (win != NULL)
        (void)HSUISurfaceWindowHide(win);
    dock_disarm_hover_watchdog(dock);
    dock_overlay_close_async(dock, DOCK_OVERLAY_CTX, close_gen);
    dock_render(dock);
}

void dock_open_ctx(dock_state_t *dock, int tile_idx) {
    if (!dock)
        return;
    dock_close_stack(dock);

    double raw_scale = 1.0;
    HSUITheme theme_snap;
    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked || tile_idx < 0 || tile_idx >= dock->tile_count ||
        dock->tiles[tile_idx].type == DOCK_TILE_FOLDER) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    bool is_trash = (dock->tiles[tile_idx].type == DOCK_TILE_TRASH);
    raw_scale = dock->backing_scale;
    theme_snap = dock->theme;
    pthread_mutex_unlock(&dock->lock);

    if (is_trash)
        dock_refresh_trash_count(dock);

    if (!theme_snap.valid)
        (void)HSUIThemeLoadFallback(&theme_snap, false, false);

    double sc = hm_clamp_scale(raw_scale);
    int menu_w = hm_pt_to_px((double)CTX_MENU_W, sc);
    int max_h = hm_pt_to_px((double)CTX_MAX_H, sc);

    int ctx_x = 0, ctx_y = 0, ctx_w = 0, ctx_h = 0;
    uint64_t open_gen = 0;
    char target_name[64];
    target_name[0] = '\0';

    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked || tile_idx < 0 || tile_idx >= dock->tile_count ||
        dock->tiles[tile_idx].type == DOCK_TILE_FOLDER) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    dock->ctx_tile_idx = tile_idx;
    dock->ctx_target = dock->tiles[tile_idx];
    dock->ctx_item_count = 0;
    dock->ctx_hover_row = -1;

    if (dock->ctx_target.type == DOCK_TILE_TRASH) {
        dock_ctx_item_t *it = &dock->ctx_items[dock->ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->action = CTX_ACT_OPEN_TRASH;
        it->enabled = 1;
        snprintf(it->label, sizeof(it->label), "Open");

        it = &dock->ctx_items[dock->ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->is_sep = 1;

        it = &dock->ctx_items[dock->ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->action = CTX_ACT_EMPTY_TRASH;
        it->enabled = (dock->trash_item_count > 0) ? 1 : 0;
        snprintf(it->label, sizeof(it->label), "Empty Trash...");
    } else {
        dock_ctx_item_t *it = &dock->ctx_items[dock->ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->action = CTX_ACT_OPEN_OR_SHOW;
        it->enabled = 1;
        snprintf(it->label, sizeof(it->label), "%s",
                 dock->ctx_target.is_running ? "Show" : "Open");

        it = &dock->ctx_items[dock->ctx_item_count++];
        memset(it, 0, sizeof(*it));
        it->is_sep = 1;

        it = &dock->ctx_items[dock->ctx_item_count++];
        memset(it, 0, sizeof(*it));
        if (dock->ctx_target.is_pinned) {
            it->action = CTX_ACT_REMOVE_FROM_DOCK;
            it->enabled = (dock->ctx_target.app_path[0] != '\0');
            snprintf(it->label, sizeof(it->label), "Remove from Dock");
        } else {
            it->action = CTX_ACT_KEEP_IN_DOCK;
            it->enabled = (dock->ctx_target.app_path[0] != '\0');
            snprintf(it->label, sizeof(it->label), "Keep in Dock");
        }

        if (dock->ctx_target.is_running) {
            it = &dock->ctx_items[dock->ctx_item_count++];
            memset(it, 0, sizeof(*it));
            it->is_sep = 1;

            it = &dock->ctx_items[dock->ctx_item_count++];
            memset(it, 0, sizeof(*it));
            it->action = CTX_ACT_QUIT;
            it->enabled = 1;
            snprintf(it->label, sizeof(it->label), "Quit");
        }
    }

    dock_build_ctx_hsui_items(dock->ctx_items, dock->ctx_item_count, dock->ctx_hsui_items);
    HSUIControlsStateInit(&dock->ctx_state);
    if (!HSUIPopoverLayoutCompute(&theme_snap, HM_SHELL_SURFACE_MENU, (double)CTX_MENU_W,
                                  dock->ctx_hsui_items, (size_t)dock->ctx_item_count,
                                  &dock->ctx_layout)) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    for (int i = 0; i < dock->ctx_item_count && (size_t)i < dock->ctx_layout.itemCount; i++) {
        const HSUIRectPt *r = dock->ctx_items[i].is_sep ? &dock->ctx_layout.items[i].framePt
                                                        : &dock->ctx_layout.items[i].hitRectPt;
        dock->ctx_items[i].y0 = hm_pt_to_px(r->y, sc);
        dock->ctx_items[i].y1 = hm_pt_to_px(r->y + r->height, sc);
    }

    dock_compute_layout_locked(dock);
    dock_layout_tile_t ltiles[DOCK_MAX_TILES];
    int lcount = (dock->tile_count > DOCK_MAX_TILES) ? DOCK_MAX_TILES : dock->tile_count;
    for (int i = 0; i < lcount; i++) {
        ltiles[i].group = (int)dock->tiles[i].section;
        ltiles[i].base_x = dock->tiles[i].base_x;
        ltiles[i].local_x = dock->tiles[i].local_x;
        ltiles[i].base_y = dock->tiles[i].base_y;
        ltiles[i].local_y = dock->tiles[i].local_y;
        ltiles[i].draw_size = dock->tiles[i].draw_size;
        ltiles[i].scale = dock->tiles[i].scale;
    }

    dock->ctx_w = menu_w;
    dock->ctx_h = hm_pt_to_px(dock->ctx_layout.totalHeightPt, sc);
    if (dock->ctx_h > max_h)
        dock->ctx_h = max_h;

    int anchor_axis = (dock->metrics.orientation != DOCK_ORIENT_BOTTOM)
                          ? (dock->metrics.dock_y + dock->tiles[tile_idx].local_y)
                          : (dock->metrics.dock_x + dock->tiles[tile_idx].local_x);
    dock_layout_rect_t pop_rect;
    dock_layout_popup_rect(&dock->metrics, ltiles, lcount, dock->hover_idx, dock->disp_w,
                           anchor_axis, dock->ctx_w, dock->ctx_h, &pop_rect);
    dock->ctx_x = pop_rect.x;
    dock->ctx_y = pop_rect.y;
    dock->ctx_open = 1;
    dock->ctx_open_gen++;
    open_gen = dock->ctx_open_gen;
    dock->ctx_needs_order_out = 0;

    ctx_x = dock->ctx_x;
    ctx_y = dock->ctx_y;
    ctx_w = dock->ctx_w;
    ctx_h = dock->ctx_h;
    snprintf(target_name, sizeof(target_name), "%s", dock->ctx_target.name);
    pthread_mutex_unlock(&dock->lock);

    if (!dock->ctx_win) {
        dock->ctx_win =
            dock_create_surface_window(dock, HM_SHELL_SURFACE_MENU, HM_WIN_LEVEL_POPUP_MENU, ctx_x,
                                       ctx_y, ctx_w, ctx_h, sc, false, &theme_snap);
        if (!dock->ctx_win) {
            pthread_mutex_lock(&dock->lock);
            dock->ctx_open = 0;
            pthread_mutex_unlock(&dock->lock);
            return;
        }
    }

    dock_disarm_hover_watchdog(dock);
    dock_render_ctx(dock);
    (void)HSUISurfaceWindowShow(dock->ctx_win);
    dock_overlay_open_async(
        dock, DOCK_OVERLAY_CTX,
        CGRectMake(hm_px_to_pt((double)ctx_x, sc), hm_px_to_pt((double)ctx_y, sc),
                   hm_px_to_pt((double)ctx_w, sc), hm_px_to_pt((double)ctx_h, sc)),
        HSUISurfaceWindowGetWindowID(dock->ctx_win), open_gen);
    dock_render(dock);
    fprintf(stderr, "DOCK: context menu opened tile=%s rect=(%d,%d %dx%d)\n", target_name, ctx_x,
            ctx_y, ctx_w, ctx_h);
}

void dock_open_divider_ctx(dock_state_t *dock, int anchor_x, int anchor_y) {
    if (!dock)
        return;
    dock_close_stack(dock);

    double raw_scale = 1.0;
    HSUITheme theme_snap;
    int ctx_x = 0, ctx_y = 0, ctx_w = 0, ctx_h = 0;
    uint64_t open_gen = 0;

    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    raw_scale = dock->backing_scale;
    theme_snap = dock->theme;
    if (!theme_snap.valid)
        (void)HSUIThemeLoadFallback(&theme_snap, false, false);

    double sc = hm_clamp_scale(raw_scale);
    int menu_w = hm_pt_to_px((double)CTX_MENU_W, sc);
    int max_h = hm_pt_to_px((double)CTX_MAX_H, sc);

    dock->ctx_tile_idx = -1;
    memset(&dock->ctx_target, 0, sizeof(dock->ctx_target));
    snprintf(dock->ctx_target.name, sizeof(dock->ctx_target.name), "Divider");
    dock->ctx_item_count = 0;
    dock->ctx_hover_row = -1;

    dock_ctx_item_t *it = &dock->ctx_items[dock->ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_TOGGLE_AUTOHIDE;
    it->enabled = 1;
    snprintf(it->label, sizeof(it->label), "%s",
             dock->prefs.autohide ? "Turn Hiding Off" : "Turn Hiding On");

    it = &dock->ctx_items[dock->ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_TOGGLE_MAGNIFICATION;
    it->enabled = 1;
    snprintf(it->label, sizeof(it->label), "%s",
             dock->prefs.magnification ? "Turn Magnification Off" : "Turn Magnification On");

    it = &dock->ctx_items[dock->ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->is_sep = 1;

    it = &dock->ctx_items[dock->ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_SUBMENU_POSITION;
    it->enabled = 1;
    it->has_submenu = 1;
    snprintf(it->label, sizeof(it->label), "Position on Screen");

    it = &dock->ctx_items[dock->ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->is_sep = 1;

    it = &dock->ctx_items[dock->ctx_item_count++];
    memset(it, 0, sizeof(*it));
    it->action = CTX_ACT_TOGGLE_RECENTS;
    it->enabled = 1;
    snprintf(it->label, sizeof(it->label), "%s",
             dock->prefs.show_recents ? "Hide Recent Apps" : "Show Recent Apps");

    dock_build_ctx_hsui_items(dock->ctx_items, dock->ctx_item_count, dock->ctx_hsui_items);
    HSUIControlsStateInit(&dock->ctx_state);
    if (!HSUIPopoverLayoutCompute(&theme_snap, HM_SHELL_SURFACE_MENU, (double)CTX_MENU_W,
                                  dock->ctx_hsui_items, (size_t)dock->ctx_item_count,
                                  &dock->ctx_layout)) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    for (int i = 0; i < dock->ctx_item_count && (size_t)i < dock->ctx_layout.itemCount; i++) {
        const HSUIRectPt *r = dock->ctx_items[i].is_sep ? &dock->ctx_layout.items[i].framePt
                                                        : &dock->ctx_layout.items[i].hitRectPt;
        dock->ctx_items[i].y0 = hm_pt_to_px(r->y, sc);
        dock->ctx_items[i].y1 = hm_pt_to_px(r->y + r->height, sc);
    }

    dock->ctx_w = menu_w;
    dock->ctx_h = hm_pt_to_px(dock->ctx_layout.totalHeightPt, sc);
    if (dock->ctx_h > max_h)
        dock->ctx_h = max_h;

    int pad = hm_pt_to_px(8.0, sc);
    ctx_x = anchor_x - dock->ctx_w / 2;
    ctx_y = anchor_y - dock->ctx_h - pad;
    if (dock->prefs.orientation == DOCK_ORIENT_LEFT) {
        ctx_x = dock->metrics.dock_x + dock->metrics.pill_thick_px + pad * 2;
        ctx_y = anchor_y - dock->ctx_h / 2;
    } else if (dock->prefs.orientation == DOCK_ORIENT_RIGHT) {
        ctx_x = dock->metrics.dock_x + dock->metrics.pill_cross_local - dock->ctx_w - pad;
        ctx_y = anchor_y - dock->ctx_h / 2;
    }
    if (ctx_x < pad)
        ctx_x = pad;
    if (ctx_x + dock->ctx_w > dock->disp_w - pad)
        ctx_x = dock->disp_w - pad - dock->ctx_w;
    double mb_pt = (dock->metrics.menu_bar_height_pt > 0.0) ? dock->metrics.menu_bar_height_pt
                                                            : HM_MENUBAR_HEIGHT_PT;
    int min_y = hm_pt_to_px(mb_pt + 4.0, sc);
    if (ctx_y < min_y)
        ctx_y = min_y;
    if (ctx_y + dock->ctx_h > dock->disp_h - pad)
        ctx_y = dock->disp_h - pad - dock->ctx_h;

    dock->ctx_x = ctx_x;
    dock->ctx_y = ctx_y;
    dock->ctx_open = 1;
    dock->ctx_open_gen++;
    open_gen = dock->ctx_open_gen;
    dock->ctx_needs_order_out = 0;
    ctx_w = dock->ctx_w;
    ctx_h = dock->ctx_h;
    pthread_mutex_unlock(&dock->lock);

    if (!dock->ctx_win) {
        dock->ctx_win =
            dock_create_surface_window(dock, HM_SHELL_SURFACE_MENU, HM_WIN_LEVEL_POPUP_MENU, ctx_x,
                                       ctx_y, ctx_w, ctx_h, sc, false, &theme_snap);
        if (!dock->ctx_win) {
            pthread_mutex_lock(&dock->lock);
            dock->ctx_open = 0;
            pthread_mutex_unlock(&dock->lock);
            return;
        }
    }

    dock_disarm_hover_watchdog(dock);
    dock_render_ctx(dock);
    (void)HSUISurfaceWindowShow(dock->ctx_win);
    dock_overlay_open_async(
        dock, DOCK_OVERLAY_CTX,
        CGRectMake(hm_px_to_pt((double)ctx_x, sc), hm_px_to_pt((double)ctx_y, sc),
                   hm_px_to_pt((double)ctx_w, sc), hm_px_to_pt((double)ctx_h, sc)),
        HSUISurfaceWindowGetWindowID(dock->ctx_win), open_gen);
    dock_render(dock);
    fprintf(stderr, "DOCK: divider menu opened rect=(%d,%d %dx%d)\n", ctx_x, ctx_y, ctx_w, ctx_h);
}

void dock_execute_ctx_action(dock_state_t *dock, int action, const dock_tile_t *target) {
    if (!dock || !target)
        return;
    pthread_mutex_lock(&dock->lock);
    int allowed = dock_lock_guard_action(dock->screen_locked);
    pthread_mutex_unlock(&dock->lock);
    if (!allowed) {
        fprintf(stderr, "DOCK: context menu action=%d refused tile=%s (screen locked)\n", action,
                target->name);
        return;
    }

    if (action == CTX_ACT_TOGGLE_AUTOHIDE || action == CTX_ACT_TOGGLE_MAGNIFICATION ||
        action == CTX_ACT_POS_LEFT || action == CTX_ACT_POS_BOTTOM || action == CTX_ACT_POS_RIGHT ||
        action == CTX_ACT_TOGGLE_RECENTS) {
        pthread_mutex_lock(&dock->lock);
        if (action == CTX_ACT_TOGGLE_AUTOHIDE) {
            dock->prefs.autohide = !dock->prefs.autohide;
            /* Slide smoothly instead of snapping reveal_current. */
            dock_autohide_set_enabled(&dock->autohide, dock->prefs.autohide);
        } else if (action == CTX_ACT_TOGGLE_MAGNIFICATION) {
            dock->prefs.magnification = !dock->prefs.magnification;
        } else if (action == CTX_ACT_POS_LEFT) {
            dock->prefs.orientation = DOCK_ORIENT_LEFT;
        } else if (action == CTX_ACT_POS_BOTTOM) {
            dock->prefs.orientation = DOCK_ORIENT_BOTTOM;
        } else if (action == CTX_ACT_POS_RIGHT) {
            dock->prefs.orientation = DOCK_ORIENT_RIGHT;
        } else if (action == CTX_ACT_TOGGLE_RECENTS) {
            dock->prefs.show_recents = !dock->prefs.show_recents;
        }
        dock_prefs_clamp(&dock->prefs);
        dock->orientation = dock->prefs.orientation;
        dock_save_prefs_locked(dock);
        dock_rebuild_tiles_locked(dock, dock->has_last_win_list ? &dock->last_win_list : NULL);
        dock->last_icon_hash = 0;
        dock->dock_bounds_dirty = 1;
        dock->dock_rect_dirty = 1;
        pthread_mutex_unlock(&dock->lock);
        dock_render(dock);
        return;
    }

    if (action == CTX_ACT_OPEN_TRASH) {
        char tdir[256] = "";
        pthread_mutex_lock(&dock->lock);
        snprintf(tdir, sizeof(tdir), "%s", dock->trash_dir);
        pthread_mutex_unlock(&dock->lock);
        if (tdir[0])
            dock_open_folder_in_atlas(dock, tdir);
    } else if (action == CTX_ACT_EMPTY_TRASH) {
        dock_open_empty_trash_confirm(dock);
    } else if (action == CTX_ACT_OPEN_OR_SHOW) {
        dock_launch_tile_async(dock, target, !target->is_running);
    } else if (action == CTX_ACT_KEEP_IN_DOCK) {
        pthread_mutex_lock(&dock->lock);
        dock_add_pin_path_locked(dock, target->app_path);
        dock_save_prefs_locked(dock);
        pthread_mutex_unlock(&dock->lock);

        ca_msg_win_list_rep_t wl;
        memset(&wl, 0, sizeof(wl));
        int wl_ok = (dock_sls_win_list(dock, &wl) == 0);
        int rebuilt = 0;
        (void)dock_apply_win_list_query(dock, wl_ok, &wl, 1, 0, &rebuilt);
        if (wl_ok)
            dock_watch_running_tiles(dock);
        if (rebuilt)
            dock_render(dock);
        fprintf(stderr, "DOCK: context menu Keep in Dock path=%s wl_ok=%d\n", target->app_path,
                wl_ok);
    } else if (action == CTX_ACT_REMOVE_FROM_DOCK) {
        pthread_mutex_lock(&dock->lock);
        dock_remove_pin_path_locked(dock, target->app_path);
        dock_save_prefs_locked(dock);
        pthread_mutex_unlock(&dock->lock);

        ca_msg_win_list_rep_t wl;
        memset(&wl, 0, sizeof(wl));
        int wl_ok = (dock_sls_win_list(dock, &wl) == 0);
        int rebuilt = 0;
        (void)dock_apply_win_list_query(dock, wl_ok, &wl, 1, 0, &rebuilt);
        if (wl_ok)
            dock_watch_running_tiles(dock);
        if (rebuilt)
            dock_render(dock);
        fprintf(stderr, "DOCK: context menu Remove from Dock path=%s wl_ok=%d\n", target->app_path,
                wl_ok);
    } else if (action == CTX_ACT_QUIT) {
        pid_t pids[16];
        int npids = 0;
        if (target->app_path[0]) {
            npids = dock_collect_pids_for_app_path(dock, target->app_path, target->exec_name, 1,
                                                   pids, (int)(sizeof(pids) / sizeof(pids[0])));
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
            pid_t fallback = dock_find_pid_for_app(dock, target->name, target->exec_name, NULL, 0);
            if (fallback > 1)
                pids[npids++] = fallback;
        }
        pthread_mutex_lock(&dock->lock);
        allowed = dock_lock_guard_action(dock->screen_locked);
        pthread_mutex_unlock(&dock->lock);
        if (!allowed) {
            fprintf(stderr, "DOCK: context menu Quit refused tile=%s (screen locked)\n",
                    target->name);
            return;
        }
        if (npids > 0) {
            for (int i = 0; i < npids; i++) {
                if (dock->proc_watcher)
                    (void)dock_proc_watcher_watch(dock->proc_watcher, pids[i]);
                int krc = kill(pids[i], SIGTERM);
                fprintf(stderr, "DOCK: context menu Quit name=%s pid=%d rc=%d\n", target->name,
                        (int)pids[i], krc);
            }
            /* Event-driven: kqueue NOTE_EXIT and SkyLight window-list notifications
             * update the Dock immediately when the process exits — no fixed sleep. */
            dock_signal_event(dock, DOCK_DIRTY_WIN_LIST);
        } else {
            fprintf(stderr, "DOCK: context menu Quit name=%s pid=not_found\n", target->name);
        }
    }
}
