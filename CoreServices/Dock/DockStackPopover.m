/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

static int cmp_stack_app_name(const void *a, const void *b) {
    const dock_stack_app_t *sa = (const dock_stack_app_t *)a;
    const dock_stack_app_t *sb = (const dock_stack_app_t *)b;
    return strcasecmp(sa->name, sb->name);
}

static void dock_stack_add_candidate(char paths[][256], int *n, int max_n, const char *cand) {
    if (!cand || !cand[0] || *n >= max_n)
        return;
    if (access(cand, F_OK) != 0)
        return;
    const char *base = strrchr(cand, '/');
    base = base ? (base + 1) : cand;
    if (dock_app_bundle_is_test_harness(cand, base))
        return;
    for (int i = 0; i < *n; i++) {
        if (strcmp(paths[i], cand) == 0)
            return;
    }
    strncpy(paths[*n], cand, 255);
    paths[*n][255] = '\0';
    (*n)++;
}

static int dock_scan_applications_stack(dock_stack_app_t *out_apps, int max_out) {
    int app_count = 0;
    char paths[DOCK_MAX_STACK_APPS][256];
    int n = 0;
    static const char *const kScanDirs[] = {"/Applications", "/System/Applications",
                                            "/usr/local/Applications", NULL};
    for (int di = 0; kScanDirs[di] != NULL && n < DOCK_MAX_STACK_APPS; di++) {
        DIR *d = opendir(kScanDirs[di]);
        if (d == NULL)
            continue;
        struct dirent *de;
        while ((de = readdir(d)) != NULL && n < DOCK_MAX_STACK_APPS) {
            size_t len = strlen(de->d_name);
            if (len > 4 && strcasecmp(de->d_name + len - 4, ".app") == 0) {
                char cand[256];
                snprintf(cand, sizeof(cand), "%s/%s", kScanDirs[di], de->d_name);
                char plist_p[300], macos_p[300];
                snprintf(plist_p, sizeof(plist_p), "%s/Contents/Info.plist", cand);
                snprintf(macos_p, sizeof(macos_p), "%s/Contents/MacOS", cand);
                if (access(plist_p, F_OK) == 0 || access(macos_p, F_OK) == 0)
                    dock_stack_add_candidate(paths, &n, DOCK_MAX_STACK_APPS, cand);
            }
        }
        closedir(d);
    }
    static const char *const kCoreUserApps[] = {"/System/Library/CoreServices/Atlas.app",
                                                "/System/Library/CoreServices/DiskImageMounter.app",
                                                "/System/Library/CoreServices/Installer.app", NULL};
    for (int ci = 0; kCoreUserApps[ci] != NULL && n < DOCK_MAX_STACK_APPS; ci++) {
        dock_stack_add_candidate(paths, &n, DOCK_MAX_STACK_APPS, kCoreUserApps[ci]);
    }

    int limit = max_out < 12 ? max_out : 12;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    for (int i = 0; i < n && app_count < limit; i++) {
        NSString *nsPath = [NSString stringWithUTF8String:paths[i]];
        NSDictionary *info =
            [NSDictionary dictionaryWithContentsOfFile:
                              [nsPath stringByAppendingPathComponent:@"Contents/Info.plist"]];
        NSString *name = [info objectForKey:@"CFBundleDisplayName"];
        if (!name)
            name = [info objectForKey:@"CFBundleName"];
        if (!name)
            name = [[nsPath lastPathComponent] stringByDeletingPathExtension];
        NSString *bid = [info objectForKey:@"CFBundleIdentifier"];
        const char *name_c = [name isKindOfClass:[NSString class]] ? [name UTF8String] : "App";
        const char *bid_c = [bid isKindOfClass:[NSString class]] ? [bid UTF8String] : "";

        int dup = 0;
        for (int j = 0; j < app_count; j++) {
            if ((bid_c[0] && out_apps[j].bundle_id[0] &&
                 strcasecmp(out_apps[j].bundle_id, bid_c) == 0) ||
                strcasecmp(out_apps[j].name, name_c) == 0) {
                dup = 1;
                break;
            }
        }
        if (dup)
            continue;

        dock_stack_app_t *sa = &out_apps[app_count++];
        memset(sa, 0, sizeof(*sa));
        strncpy(sa->app_path, paths[i], sizeof(sa->app_path) - 1);
        strncpy(sa->name, name_c ?: "App", sizeof(sa->name) - 1);
        if (bid_c[0])
            strncpy(sa->bundle_id, bid_c, sizeof(sa->bundle_id) - 1);
        dock_color_for_name(sa->name, &sa->cr, &sa->cg, &sa->cb);
        dock_icon_entry_t *ic = dock_load_icon_locked(sa->app_path);
        sa->icon_src = ic ? ic->source_kind : 0;
    }
    [pool release];

    if (app_count > 1)
        qsort(out_apps, (size_t)app_count, sizeof(out_apps[0]), cmp_stack_app_name);
    return app_count;
}

static int dock_scan_downloads_stack(dock_stack_app_t *out_apps, int max_out) {
    int app_count = 0;
    const char *home = getenv("HOME");
    if (!home || !home[0])
        home = "/var/root";
    char dl_dir[256];
    snprintf(dl_dir, sizeof(dl_dir), "%s/Downloads", home);

    char names[DOCK_MAX_STACK_APPS][128];
    int n = 0;
    DIR *d = opendir(dl_dir);
    if (d != NULL) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && n < DOCK_MAX_STACK_APPS) {
            if (de->d_name[0] == '.')
                continue;
            strncpy(names[n], de->d_name, sizeof(names[0]) - 1);
            names[n][sizeof(names[0]) - 1] = '\0';
            n++;
        }
        closedir(d);
    }
    if (n > 1)
        qsort(names, (size_t)n, sizeof(names[0]), cmp_cstr);

    int limit = max_out < 12 ? max_out : 12;
    for (int i = 0; i < n && app_count < limit; i++) {
        dock_stack_app_t *sa = &out_apps[app_count++];
        memset(sa, 0, sizeof(*sa));
        strncpy(sa->name, names[i], sizeof(sa->name) - 1);
        snprintf(sa->app_path, sizeof(sa->app_path), "%s/%s", dl_dir, names[i]);
        dock_color_for_name(sa->name, &sa->cr, &sa->cg, &sa->cb);
        size_t nl = strlen(names[i]);
        if (nl > 4 && strcmp(names[i] + nl - 4, ".app") == 0) {
            dock_icon_entry_t *ic = dock_load_icon_locked(sa->app_path);
            sa->icon_src = ic ? ic->source_kind : 0;
        }
    }
    return app_count;
}

typedef struct dock_stack_draw_ctx {
    const HSUITheme *theme;
    dock_tile_kind_t kind;
    const dock_stack_app_t *apps;
    int app_count;
    int hover_idx;
} dock_stack_draw_ctx_t;

static void dock_stack_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_stack_draw_ctx_t *ctx = (const dock_stack_draw_ctx_t *)userCtx;
    if (!canvas || !ctx || !ctx->theme)
        return;

    const char *sname = (ctx->kind == DOCK_TILE_STACK_DOWNLOADS) ? "Downloads" : "Applications";
    dock_surface_draw_stack_chrome(canvas, ctx->theme, sname, ctx->app_count, (double)STACK_PAD_X,
                                   (double)STACK_PAD_Y, (double)STACK_HEADER_H,
                                   (double)STACK_CELL_H);

    double isz_pt = 44.0;
    for (int i = 0; i < ctx->app_count; i++) {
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
        if (ctx->kind == DOCK_TILE_STACK_APPS || ctx->apps[i].icon_src != 0) {
            dock_draw_app_icon_canvas(canvas, ctx->theme, ctx->apps[i].name, ctx->apps[i].bundle_id,
                                      ctx->apps[i].app_path, DOCK_TILE_PINNED, icon_pt, false);
        } else {
            dock_squircle_style_t st =
                dock_style_for_app(ctx->apps[i].name, "", DOCK_TILE_PINNED, ctx->theme->dark);
            dock_surface_draw_squircle_icon(canvas, ctx->theme, icon_pt, false, &st);
        }

        HSUIRectPt label_pt = {cx0 + 2.0, cy0 + 6.0 + isz_pt + 4.0, (double)STACK_CELL_W - 4.0,
                               20.0};
        dock_surface_draw_stack_cell_label(canvas, ctx->theme, label_pt, ctx->apps[i].name, hov);
    }
}

void dock_render_stack(void) {
    int X = 0, Y = 0, W = 0, H = 0, app_count = 0, hover_idx = -1;
    dock_tile_kind_t kind = DOCK_TILE_STACK_APPS;
    double raw_scale = 1.0;
    HSUITheme theme_snap;
    dock_stack_app_t apps[DOCK_MAX_STACK_APPS];
    HSUISurfaceWindow *win = NULL;

    pthread_mutex_lock(&g_lock);
    if (!g_stack_win || !g_stack_open) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    X = g_stack_x;
    Y = g_stack_y;
    W = g_stack_w;
    H = g_stack_h;
    app_count = g_stack_app_count;
    if (app_count > DOCK_MAX_STACK_APPS)
        app_count = DOCK_MAX_STACK_APPS;
    if (app_count > 0)
        memcpy(apps, g_stack_apps, (size_t)app_count * sizeof(apps[0]));
    hover_idx = g_stack_hover_idx;
    kind = g_stack_kind;
    raw_scale = g_backing_scale;
    theme_snap = g_theme;
    win = g_stack_win;
    dock_write_ready_file_locked();
    pthread_mutex_unlock(&g_lock);

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);

    double sc = hm_clamp_scale(raw_scale);
    (void)HSUISurfaceWindowSetFrame(win, hm_px_to_pt((double)X, sc), hm_px_to_pt((double)Y, sc),
                                    hm_px_to_pt((double)W, sc), hm_px_to_pt((double)H, sc), sc);
    (void)HSUISurfaceWindowApplyTheme(win, &theme_snap);
    dock_stack_draw_ctx_t dctx = {
        .theme = &theme_snap,
        .kind = kind,
        .apps = apps,
        .app_count = app_count,
        .hover_idx = hover_idx,
    };
    (void)HSUISurfaceWindowDraw(win, dock_stack_draw_cb, &dctx);
}

void dock_close_stack(void) {
    HSUISurfaceWindow *win = NULL;
    uint64_t close_gen = 0;
    dock_tile_kind_t kind = DOCK_TILE_STACK_APPS;
    pthread_mutex_lock(&g_lock);
    if (!g_stack_open) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    g_stack_open = 0;
    close_gen = g_stack_open_gen;
    g_stack_hover_idx = -1;
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    win = g_stack_win;
    kind = g_stack_kind;
    pthread_mutex_unlock(&g_lock);

    if (win != NULL)
        (void)HSUISurfaceWindowHide(win);
    dock_disarm_hover_watchdog();
    dock_overlay_close_async(DOCK_OVERLAY_STACK, close_gen);
    dock_render();
    fprintf(stderr, "DOCK: %s stack popup closed\n",
            kind == DOCK_TILE_STACK_DOWNLOADS ? "Downloads" : "Applications");
}

void dock_open_stack(dock_tile_kind_t kind) {
    dock_close_ctx();

    double raw_scale = 1.0;
    HSUITheme theme_snap;
    pthread_mutex_lock(&g_lock);
    if (g_screen_locked) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    raw_scale = g_backing_scale;
    theme_snap = g_theme;
    pthread_mutex_unlock(&g_lock);

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);

    double sc = hm_clamp_scale(raw_scale);
    int box_w = hm_pt_to_px((double)STACK_MAX_W, sc);
    int max_h = hm_pt_to_px((double)STACK_MAX_H, sc);

    dock_stack_app_t scanned[DOCK_MAX_STACK_APPS];
    int scanned_count = 0;
    if (kind == DOCK_TILE_STACK_DOWNLOADS)
        scanned_count = dock_scan_downloads_stack(scanned, DOCK_MAX_STACK_APPS);
    else
        scanned_count = dock_scan_applications_stack(scanned, DOCK_MAX_STACK_APPS);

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
    pthread_mutex_lock(&g_lock);
    if (g_screen_locked) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    g_stack_kind = kind;
    g_stack_app_count = scanned_count;
    if (scanned_count > 0)
        memcpy(g_stack_apps, scanned, (size_t)scanned_count * sizeof(scanned[0]));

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

    int anchor_x = g_dock_x + g_dock_w - hm_pt_to_px(40.0, sc);
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == kind) {
            anchor_x = g_dock_x + g_tiles[i].local_x;
            break;
        }
    }
    dock_layout_rect_t pop_rect;
    dock_layout_popup_rect(&g_layout_metrics, ltiles, lcount, g_hover_idx, g_disp_w, anchor_x,
                           box_w, box_h, &pop_rect);
    int px = pop_rect.x;
    int py = pop_rect.y;

    g_stack_x = px;
    g_stack_y = py;
    g_stack_w = box_w;
    g_stack_h = box_h;
    g_stack_hover_idx = -1;
    g_stack_open = 1;
    g_stack_open_gen++;
    open_gen = g_stack_open_gen;
    sx = px;
    sy = py;
    pthread_mutex_unlock(&g_lock);

    if (!g_stack_win) {
        g_stack_win = dock_create_surface_window(HM_SHELL_SURFACE_STACK, HM_WIN_LEVEL_POPUP_MENU,
                                                 sx, sy, box_w, box_h, sc, false, &theme_snap);
        if (!g_stack_win) {
            pthread_mutex_lock(&g_lock);
            g_stack_open = 0;
            pthread_mutex_unlock(&g_lock);
            return;
        }
    }

    dock_disarm_hover_watchdog();
    dock_render_stack();
    (void)HSUISurfaceWindowShow(g_stack_win);
    dock_overlay_open_async(DOCK_OVERLAY_STACK,
                            CGRectMake(hm_px_to_pt((double)sx, sc), hm_px_to_pt((double)sy, sc),
                                       hm_px_to_pt((double)box_w, sc),
                                       hm_px_to_pt((double)box_h, sc)),
                            HSUISurfaceWindowGetWindowID(g_stack_win), open_gen);
    dock_render();
    fprintf(stderr, "DOCK: %s stack popup opened count=%d rect=(%d,%d %dx%d)\n",
            kind == DOCK_TILE_STACK_DOWNLOADS ? "Downloads" : "Applications", scanned_count, sx, sy,
            box_w, box_h);
}
