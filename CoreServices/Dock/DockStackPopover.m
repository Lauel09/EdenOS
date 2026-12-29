/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

static int cmp_stack_item_name(const void *a, const void *b) {
    const dock_stack_item_t *sa = (const dock_stack_item_t *)a;
    const dock_stack_item_t *sb = (const dock_stack_item_t *)b;
    return strcasecmp(sa->name, sb->name);
}

static bool dock_path_is_app_bundle(const char *path, const char *entry_name) {
    if (!entry_name)
        return false;
    size_t len = strlen(entry_name);
    if (len <= 4 || strcasecmp(entry_name + len - 4, ".app") != 0)
        return false;
    char plist_p[300], macos_p[300];
    snprintf(plist_p, sizeof(plist_p), "%s/Contents/Info.plist", path);
    snprintf(macos_p, sizeof(macos_p), "%s/Contents/MacOS", path);
    return (access(plist_p, F_OK) == 0 || access(macos_p, F_OK) == 0);
}

static void dock_scan_dir_into_items(dock_state_t *dock, const char *dir_path,
                                     dock_stack_item_t *out_items, int *io_count, int max_out) {
    if (!dir_path || !dir_path[0] || !out_items || !io_count)
        return;
    DIR *d = opendir(dir_path);
    if (!d)
        return;

    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    struct dirent *de;
    while ((de = readdir(d)) != NULL && *io_count < max_out) {
        if (de->d_name[0] == '.')
            continue;
        char full[256];
        int n = snprintf(full, sizeof(full), "%s/%s", dir_path, de->d_name);
        if (n <= 0 || (size_t)n >= sizeof(full))
            continue;

        bool is_app = dock_path_is_app_bundle(full, de->d_name);
        if (is_app && dock_app_bundle_is_test_harness(full, de->d_name))
            continue;

        char display_name[64];
        char bid_buf[64];
        display_name[0] = '\0';
        bid_buf[0] = '\0';

        if (is_app) {
            NSString *nsPath = [NSString stringWithUTF8String:full];
            NSDictionary *info =
                [NSDictionary dictionaryWithContentsOfFile:
                                  [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"]];
            NSString *name = [info objectForKey:@"CFBundleDisplayName"];
            if (!name)
                name = [info objectForKey:@"CFBundleName"];
            if (!name)
                name = [[nsPath lastPathComponent] stringByDeletingPathExtension];
            NSString *bid = [info objectForKey:@"CFBundleIdentifier"];
            if ([name isKindOfClass:[NSString class]])
                snprintf(display_name, sizeof(display_name), "%s", [name UTF8String]);
            if ([bid isKindOfClass:[NSString class]])
                snprintf(bid_buf, sizeof(bid_buf), "%s", [bid UTF8String]);
        }
        if (!display_name[0])
            snprintf(display_name, sizeof(display_name), "%s", de->d_name);

        int dup = 0;
        for (int j = 0; j < *io_count; j++) {
            if (strcmp(out_items[j].path, full) == 0 ||
                (bid_buf[0] && out_items[j].bundle_id[0] &&
                 strcasecmp(out_items[j].bundle_id, bid_buf) == 0)) {
                dup = 1;
                break;
            }
        }
        if (dup)
            continue;

        struct stat st;
        int is_dir = (stat(full, &st) == 0 && S_ISDIR(st.st_mode) && !is_app) ? 1 : 0;

        dock_stack_item_t *it = &out_items[(*io_count)++];
        memset(it, 0, sizeof(*it));
        snprintf(it->path, sizeof(it->path), "%s", full);
        snprintf(it->name, sizeof(it->name), "%s", display_name);
        snprintf(it->bundle_id, sizeof(it->bundle_id), "%s", bid_buf);
        it->is_dir = is_dir;
        it->is_app_bundle = is_app ? 1 : 0;
        dock_color_for_name(it->name, &it->cr, &it->cg, &it->cb);
        if (is_app) {
            dock_icon_entry_t *ic = dock_load_icon_locked(dock, it->path);
            it->icon_src = ic ? ic->source_kind : 0;
        }
    }
    [pool release];
    closedir(d);
}

static int dock_scan_folder_stack(dock_state_t *dock, const char *folder_path,
                                  dock_stack_item_t *out_items, int max_out) {
    int count = 0;
    int cap = (max_out < DOCK_MAX_STACK_ITEMS) ? max_out : DOCK_MAX_STACK_ITEMS;
    dock_scan_dir_into_items(dock, folder_path, out_items, &count, cap);

    /* When scanning /Applications, also merge standard system app directories
     * so built-in apps are discoverable from the Applications folder tile. */
    if (folder_path && strcmp(folder_path, "/Applications") == 0) {
        dock_scan_dir_into_items(dock, "/System/Applications", out_items, &count, cap);
        dock_scan_dir_into_items(dock, "/usr/local/Applications", out_items, &count, cap);
    }

    if (count > 1)
        qsort(out_items, (size_t)count, sizeof(out_items[0]), cmp_stack_item_name);
    if (count > 12)
        count = 12;
    return count;
}

typedef struct dock_stack_draw_ctx {
    dock_state_t *dock;
    const HSUITheme *theme;
    const char *title;
    const dock_stack_item_t *items;
    int item_count;
    int hover_idx;
} dock_stack_draw_ctx_t;

static void dock_stack_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_stack_draw_ctx_t *ctx = (const dock_stack_draw_ctx_t *)userCtx;
    if (!canvas || !ctx || !ctx->theme)
        return;

    const char *sname = (ctx->title && ctx->title[0]) ? ctx->title : "Folder";
    dock_surface_draw_stack_chrome(canvas, ctx->theme, sname, ctx->item_count, (double)STACK_PAD_X,
                                   (double)STACK_PAD_Y, (double)STACK_HEADER_H,
                                   (double)STACK_CELL_H);

    double isz_pt = 44.0;
    for (int i = 0; i < ctx->item_count; i++) {
        int col = i % STACK_COLS;
        int row = i / STACK_COLS;
        double cx0 = (double)STACK_PAD_X + (double)col * (double)STACK_CELL_W;
        double cy0 =
            (double)STACK_HEADER_H + (double)STACK_PAD_Y + (double)row * (double)STACK_CELL_H;
        bool hov = (i == ctx->hover_idx);

        HSUIRectPt cell_pt = {cx0, cy0, (double)STACK_CELL_W, (double)STACK_CELL_H};
        dock_surface_draw_stack_cell_bg(canvas, ctx->theme, cell_pt, hov);

        HSUIRectPt icon_pt = {
            cx0 + ((double)STACK_CELL_W - isz_pt) * 0.5,
            cy0 + 6.0,
            isz_pt,
            isz_pt,
        };
        dock_tile_type_t draw_type = ctx->items[i].is_dir          ? DOCK_TILE_FOLDER
                                     : ctx->items[i].is_app_bundle ? DOCK_TILE_APP
                                                                   : DOCK_TILE_FILE;
        if (ctx->items[i].is_app_bundle || ctx->items[i].icon_src != 0) {
            dock_draw_app_icon_canvas(ctx->dock, canvas, ctx->theme, ctx->items[i].name,
                                      ctx->items[i].bundle_id, ctx->items[i].path, draw_type,
                                      icon_pt, false);
        } else {
            dock_squircle_style_t st =
                dock_style_for_app(ctx->items[i].name, "", draw_type, ctx->theme->dark);
            dock_surface_draw_squircle_icon(canvas, ctx->theme, icon_pt, false, &st);
        }

        HSUIRectPt label_pt = {cx0 + 2.0, cy0 + 6.0 + isz_pt + 4.0, (double)STACK_CELL_W - 4.0,
                               20.0};
        dock_surface_draw_stack_cell_label(canvas, ctx->theme, label_pt, ctx->items[i].name, hov);
    }
}

void dock_render_stack(dock_state_t *dock) {
    if (!dock)
        return;
    int X = 0, Y = 0, W = 0, H = 0, item_count = 0, hover_idx = -1;
    char title[64];
    double raw_scale = 1.0;
    HSUITheme theme_snap;
    dock_stack_item_t items[DOCK_MAX_STACK_ITEMS];
    HSUISurfaceWindow *win = NULL;

    pthread_mutex_lock(&dock->lock);
    if (!dock->stack_win || !dock->stack_open) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    X = dock->stack_x;
    Y = dock->stack_y;
    W = dock->stack_w;
    H = dock->stack_h;
    item_count = dock->stack_item_count;
    if (item_count > DOCK_MAX_STACK_ITEMS)
        item_count = DOCK_MAX_STACK_ITEMS;
    if (item_count > 0)
        memcpy(items, dock->stack_items, (size_t)item_count * sizeof(items[0]));
    hover_idx = dock->stack_hover_idx;
    snprintf(title, sizeof(title), "%s", dock->stack_title);
    raw_scale = dock->backing_scale;
    theme_snap = dock->theme;
    win = dock->stack_win;
    pthread_mutex_unlock(&dock->lock);

    dock_write_ready_file_snapshot(dock);

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);

    double sc = hm_clamp_scale(raw_scale);
    (void)HSUISurfaceWindowSetFrame(win, hm_px_to_pt((double)X, sc), hm_px_to_pt((double)Y, sc),
                                    hm_px_to_pt((double)W, sc), hm_px_to_pt((double)H, sc), sc);
    (void)HSUISurfaceWindowApplyTheme(win, &theme_snap);
    dock_stack_draw_ctx_t dctx = {
        .dock = dock,
        .theme = &theme_snap,
        .title = title,
        .items = items,
        .item_count = item_count,
        .hover_idx = hover_idx,
    };
    (void)HSUISurfaceWindowDraw(win, dock_stack_draw_cb, &dctx);
}

void dock_close_stack(dock_state_t *dock) {
    if (!dock)
        return;
    HSUISurfaceWindow *win = NULL;
    uint64_t close_gen = 0;
    char title[64];
    pthread_mutex_lock(&dock->lock);
    if (!dock->stack_open) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    dock->stack_open = 0;
    close_gen = dock->stack_open_gen;
    dock->stack_hover_idx = -1;
    dock->hover_active = 0;
    dock->hover_local_axis = -1;
    dock->hover_idx = -1;
    dock_anim_set_hover(&dock->anim, false, 0.0, dock_anim_now_ns());
    win = dock->stack_win;
    snprintf(title, sizeof(title), "%s", dock->stack_title);
    pthread_mutex_unlock(&dock->lock);

    if (win != NULL)
        (void)HSUISurfaceWindowHide(win);
    dock_disarm_hover_watchdog(dock);
    dock_overlay_close_async(dock, DOCK_OVERLAY_STACK, close_gen);
    dock_render(dock);
    fprintf(stderr, "DOCK: %s stack popup closed\n", title);
}

void dock_open_stack_for_tile(dock_state_t *dock, int tile_idx) {
    if (!dock)
        return;
    dock_close_ctx(dock);

    double raw_scale = 1.0;
    HSUITheme theme_snap;
    char folder_path[256];
    char folder_title[64];
    folder_path[0] = '\0';
    folder_title[0] = '\0';

    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked || tile_idx < 0 || tile_idx >= dock->tile_count ||
        dock->tiles[tile_idx].type != DOCK_TILE_FOLDER) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    raw_scale = dock->backing_scale;
    theme_snap = dock->theme;
    snprintf(folder_path, sizeof(folder_path), "%s", dock->tiles[tile_idx].app_path);
    snprintf(folder_title, sizeof(folder_title), "%s", dock->tiles[tile_idx].name);
    pthread_mutex_unlock(&dock->lock);

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);

    double sc = hm_clamp_scale(raw_scale);
    int box_w = hm_pt_to_px((double)STACK_MAX_W, sc);
    int max_h = hm_pt_to_px((double)STACK_MAX_H, sc);

    dock_stack_item_t scanned[DOCK_MAX_STACK_ITEMS];
    int scanned_count = dock_scan_folder_stack(dock, folder_path, scanned, DOCK_MAX_STACK_ITEMS);

    int rows = (scanned_count + STACK_COLS - 1) / STACK_COLS;
    if (rows < 1)
        rows = 1;
    if (rows > 3)
        rows = 3;
    int box_h = hm_pt_to_px((double)(STACK_HEADER_H + STACK_PAD_Y * 2 + rows * STACK_CELL_H), sc);
    if (box_h > max_h)
        box_h = max_h;

    int sx = 0, sy = 0;
    uint64_t open_gen = 0;
    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    snprintf(dock->stack_title, sizeof(dock->stack_title), "%s", folder_title);
    snprintf(dock->stack_folder_path, sizeof(dock->stack_folder_path), "%s", folder_path);
    dock->stack_item_count = scanned_count;
    if (scanned_count > 0)
        memcpy(dock->stack_items, scanned, (size_t)scanned_count * sizeof(scanned[0]));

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

    int anchor_axis = (dock->metrics.orientation != DOCK_ORIENT_BOTTOM)
                          ? (dock->metrics.dock_y + dock->metrics.dock_h - hm_pt_to_px(40.0, sc))
                          : (dock->metrics.dock_x + dock->metrics.dock_w - hm_pt_to_px(40.0, sc));
    if (tile_idx >= 0 && tile_idx < dock->tile_count) {
        anchor_axis = (dock->metrics.orientation != DOCK_ORIENT_BOTTOM)
                          ? (dock->metrics.dock_y + dock->tiles[tile_idx].local_y)
                          : (dock->metrics.dock_x + dock->tiles[tile_idx].local_x);
    }

    dock_layout_rect_t pop_rect;
    dock_layout_popup_rect(&dock->metrics, ltiles, lcount, dock->hover_idx, dock->disp_w,
                           anchor_axis, box_w, box_h, &pop_rect);
    dock->stack_x = pop_rect.x;
    dock->stack_y = pop_rect.y;
    dock->stack_w = box_w;
    dock->stack_h = box_h;
    dock->stack_hover_idx = -1;
    dock->stack_open = 1;
    dock->stack_open_gen++;
    open_gen = dock->stack_open_gen;
    sx = dock->stack_x;
    sy = dock->stack_y;
    pthread_mutex_unlock(&dock->lock);

    if (!dock->stack_win) {
        dock->stack_win =
            dock_create_surface_window(dock, HM_SHELL_SURFACE_POPOVER, HM_WIN_LEVEL_POPUP_MENU, sx,
                                       sy, box_w, box_h, sc, false, &theme_snap);
        if (!dock->stack_win) {
            pthread_mutex_lock(&dock->lock);
            dock->stack_open = 0;
            pthread_mutex_unlock(&dock->lock);
            return;
        }
    }

    dock_disarm_hover_watchdog(dock);
    dock_render_stack(dock);
    (void)HSUISurfaceWindowShow(dock->stack_win);
    dock_overlay_open_async(dock, DOCK_OVERLAY_STACK,
                            CGRectMake(hm_px_to_pt((double)sx, sc), hm_px_to_pt((double)sy, sc),
                                       hm_px_to_pt((double)box_w, sc),
                                       hm_px_to_pt((double)box_h, sc)),
                            HSUISurfaceWindowGetWindowID(dock->stack_win), open_gen);
    dock_render(dock);
    fprintf(stderr, "DOCK: %s stack popup opened items=%d rect=(%d,%d %dx%d)\n", folder_title,
            scanned_count, sx, sy, box_w, box_h);
}
