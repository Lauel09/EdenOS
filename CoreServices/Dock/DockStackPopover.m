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
    /* Include user-facing CoreServices apps in the Applications stack */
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

        /* Deduplicate aliases/symlinks by bundle ID or display name */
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

void dock_render_stack(void) {
    int W = 0, H = 0, app_count = 0, hover_idx = -1;
    dock_tile_kind_t kind = DOCK_TILE_STACK_APPS;
    int dark_mode = 0;
    uint32_t harmony_family = 0, harmony_blur = 0;
    double raw_scale = 1.0;
    dock_stack_app_t apps[DOCK_MAX_STACK_APPS];

    pthread_mutex_lock(&g_lock);
    if (!g_stack_surf || g_stack_wid == 0 || !g_stack_open) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    W = g_stack_w;
    H = g_stack_h;
    app_count = g_stack_app_count;
    if (app_count > DOCK_MAX_STACK_APPS)
        app_count = DOCK_MAX_STACK_APPS;
    memcpy(apps, g_stack_apps, (size_t)app_count * sizeof(apps[0]));
    hover_idx = g_stack_hover_idx;
    kind = g_stack_kind;
    dark_mode = g_dark_mode;
    harmony_family = g_harmony_family;
    harmony_blur = g_harmony_blur;
    raw_scale = g_backing_scale;
    dock_write_ready_file_locked();
    pthread_mutex_unlock(&g_lock);

    dock_init_coretext_once();

    double sc_mat = hm_clamp_scale(raw_scale);
    /* Sync frosted glass popover backdrop material */
    (void)SLSWindowSetBackdropMaterial(
        g_cid, g_stack_wid, SLBackdropMaterialPopover,
        dark_mode ? SLBackdropAppearanceDark : SLBackdropAppearanceLight,
        harmony_blur ? (float)(24.0 * sc_mat) : 0.0f,
        (float)(((harmony_family == CUIHarmonyThemeFamilyClassic) ? 6.0 : 14.0) * sc_mat), -1.0f);
    (void)SLSSetWindowShadowAndRimParameters(g_cid, g_stack_wid, 18.0 * sc_mat, 0.36, 0,
                                             6.0 * sc_mat, 1);

    if (dock_ensure_surface_size(&g_stack_surf, &g_stack_surf_w, &g_stack_surf_h, g_stack_wid, W,
                                 H) != 0)
        return;
    if (IOSurfaceLock(g_stack_surf, 0, NULL) != KERN_SUCCESS)
        return;
    size_t bpr = IOSurfaceGetBytesPerRow(g_stack_surf);
    /* Clear to transparent — SkyLight compositor renders the frosted glass */
    uint8_t *base = eden_back_buffer_begin(&g_back, bpr * (size_t)H);
    if (!base) {
        IOSurfaceUnlock(g_stack_surf, 0, NULL);
        return;
    }

    uint8_t fg_r = dark_mode ? 244 : 22;
    uint8_t fg_g = dark_mode ? 247 : 26;
    uint8_t fg_b = dark_mode ? 252 : 36;
    uint8_t sub_r = dark_mode ? 186 : 74;
    uint8_t sub_g = dark_mode ? 194 : 84;
    uint8_t sub_b = dark_mode ? 208 : 102;
    uint8_t sep_r = dark_mode ? 255 : 0;
    uint8_t sep_g = dark_mode ? 255 : 0;
    uint8_t sep_b = dark_mode ? 255 : 0;
    uint8_t sep_a = dark_mode ? 34 : 26;
    uint8_t sel_r = 15, sel_g = 118, sel_b = 110;
    dock_get_accent_rgb(&sel_r, &sel_g, &sel_b);

    double sc = sc_mat;
    int pad_x = hm_pt_to_px((double)STACK_PAD_X, sc);
    int pad_y = hm_pt_to_px((double)STACK_PAD_Y, sc);
    int hdr_h = hm_pt_to_px((double)STACK_HEADER_H, sc);
    int cell_w = hm_pt_to_px((double)STACK_CELL_W, sc);
    int cell_h = hm_pt_to_px((double)STACK_CELL_H, sc);
    int cnt_w = hm_pt_to_px(80.0, sc);
    int isz = hm_pt_to_px(44.0, sc);
    int pad2 = hm_pt_to_px(2.0, sc);
    int pad4 = hm_pt_to_px(4.0, sc);
    int pad6 = hm_pt_to_px(6.0, sc);
    int lbl_h = hm_pt_to_px(20.0, sc);

    /* Header title + subtle right-aligned item count */
    const char *sname = (kind == DOCK_TILE_STACK_DOWNLOADS) ? "Downloads" : "Applications";
    char cnt_str[32];
    snprintf(cnt_str, sizeof(cnt_str), "%d %s", app_count, app_count == 1 ? "item" : "items");
    dock_draw_ct_text(base, bpr, W, H, sname, g_font_hdr, pad_x, pad2, W - pad_x * 2 - cnt_w,
                      hdr_h - pad4, 0, (double)(W - pad_x * 2 - cnt_w), fg_r, fg_g, fg_b, 255);
    dock_draw_ct_text(base, bpr, W, H, cnt_str, g_font_hdr_sub, W - pad_x - cnt_w, pad2, cnt_w,
                      hdr_h - pad4, 2, (double)cnt_w, sub_r, sub_g, sub_b, 255);
    fill_rrect(base, bpr, W, H, pad_x, hdr_h - 1, W - pad_x * 2, (sc >= 1.5) ? 2 : 1, 0, sep_r,
               sep_g, sep_b, sep_a);

    if (app_count == 0) {
        dock_draw_ct_text(base, bpr, W, H, "Folder is empty", g_font_ctx, 0, hdr_h + pad_y, W,
                          cell_h, 1, (double)(W - pad_x * 2), sub_r, sub_g, sub_b, 255);
    }

    for (int i = 0; i < app_count; i++) {
        int col = i % STACK_COLS;
        int row = i / STACK_COLS;
        int cx0 = pad_x + col * cell_w;
        int cy0 = hdr_h + pad_y + row * cell_h;
        int hov = (i == hover_idx);

        if (hov) {
            fill_rrect(base, bpr, W, H, cx0 + pad2, cy0 + pad2, cell_w - pad4, cell_h - pad4,
                       hm_pt_to_px(9.0, sc), sel_r, sel_g, sel_b, dark_mode ? 225 : 230);
        }

        int ix = cx0 + (cell_w - isz) / 2;
        int iy = cy0 + pad6;
        if (kind == DOCK_TILE_STACK_APPS || apps[i].icon_src != 0) {
            dock_draw_app_icon_locked(base, bpr, W, H, apps[i].name, apps[i].bundle_id,
                                      apps[i].app_path, DOCK_TILE_PINNED, ix, iy, isz, 0);
        } else {
            squircle_style_t st = dock_style_for_app(apps[i].name, "", DOCK_TILE_PINNED);
            dock_draw_squircle_icon_locked(base, bpr, W, H, ix, iy, isz, 0, &st);
        }

        /* Crisp CoreText centered label with automatic ellipsis truncation */
        dock_draw_ct_text(base, bpr, W, H, apps[i].name, g_font_stack, cx0 + pad2, iy + isz + pad4,
                          cell_w - pad4, lbl_h, 1, (double)(cell_w - pad6), hov ? 255 : fg_r,
                          hov ? 255 : fg_g, hov ? 255 : fg_b, hov ? 255 : (dark_mode ? 236 : 230));
    }

    eden_back_buffer_end(&g_back, IOSurfaceGetBaseAddress(g_stack_surf), bpr * (size_t)H);
    IOSurfaceUnlock(g_stack_surf, 0, NULL);
    dock_sls_flush(g_stack_wid, W, H);
}

void dock_close_stack(void) {
    CGSWindowID wid = 0;
    dock_tile_kind_t kind = DOCK_TILE_STACK_APPS;
    pthread_mutex_lock(&g_lock);
    if (!g_stack_open) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    g_stack_open = 0;
    g_stack_hover_idx = -1;
    g_hover_active = 0;
    g_hover_local_x = -1;
    g_hover_idx = -1;
    wid = g_stack_wid;
    kind = g_stack_kind;
    pthread_mutex_unlock(&g_lock);

    if (wid != 0)
        SLSOrderWindow(g_cid, wid, kCGSOrderOut, 0);
    dock_render();
    fprintf(stderr, "DOCK: %s stack popup closed\n",
            kind == DOCK_TILE_STACK_DOWNLOADS ? "Downloads" : "Applications");
}

void dock_open_stack(dock_tile_kind_t kind) {
    dock_close_ctx();

    double raw_scale = 1.0;
    pthread_mutex_lock(&g_lock);
    raw_scale = g_backing_scale;
    pthread_mutex_unlock(&g_lock);

    double sc = hm_clamp_scale(raw_scale);
    int box_w = hm_pt_to_px((double)STACK_MAX_W, sc);
    int max_h = hm_pt_to_px((double)STACK_MAX_H, sc);
    if (!dock_ensure_popup_window(&g_stack_wid, &g_stack_surf, &g_stack_surf_w, &g_stack_surf_h,
                                  box_w, max_h, 23))
        return;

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
    pthread_mutex_lock(&g_lock);
    g_stack_kind = kind;
    g_stack_app_count = scanned_count;
    if (scanned_count > 0)
        memcpy(g_stack_apps, scanned, (size_t)scanned_count * sizeof(scanned[0]));

    /* Find stack tile center */
    int anchor_x = g_dock_x + g_dock_w - hm_pt_to_px(40.0, sc);
    for (int i = 0; i < g_tile_count; i++) {
        if (g_tiles[i].kind == kind) {
            anchor_x = g_dock_x + g_tiles[i].local_x;
            break;
        }
    }
    int margin = hm_pt_to_px(8.0, sc);
    int px = anchor_x - box_w / 2;
    if (px + box_w > g_disp_w - margin)
        px = g_disp_w - box_w - margin;
    if (px < margin)
        px = margin;
    int menubar_h = hm_pt_to_px(HM_MENUBAR_HEIGHT_PT, sc);
    int py = g_dock_y + g_pill_y_local - box_h - hm_pt_to_px(10.0, sc);
    if (py < menubar_h + margin)
        py = menubar_h + margin;

    g_stack_x = px;
    g_stack_y = py;
    g_stack_w = box_w;
    g_stack_h = box_h;
    g_stack_hover_idx = -1;
    g_stack_open = 1;
    sx = px;
    sy = py;
    pthread_mutex_unlock(&g_lock);

    dock_set_window_bounds(g_stack_wid, sx, sy, box_w, box_h);
    dock_render_stack();
    SLSOrderWindow(g_cid, g_stack_wid, kCGSOrderAbove, 0);
    dock_render();
    fprintf(stderr, "DOCK: %s stack popup opened count=%d rect=(%d,%d %dx%d)\n",
            kind == DOCK_TILE_STACK_DOWNLOADS ? "Downloads" : "Applications", scanned_count, sx, sy,
            box_w, box_h);
}
