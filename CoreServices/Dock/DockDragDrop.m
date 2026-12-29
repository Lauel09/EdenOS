/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"
#include "../pboard/pboard_proto.h"

#include <spawn.h>

extern char **environ;

#define DRAG_GHOST_W_PT 96
#define DRAG_GHOST_H_PT 96
#define CONFIRM_W_PT 340
#define CONFIRM_H_PT 156

int dock_build_drag_tile_refs_locked(const dock_state_t *dock, dock_drag_tile_ref_t *out,
                                     int max_count) {
    if (!dock || !out || max_count <= 0)
        return 0;
    int n = (dock->tile_count < max_count) ? dock->tile_count : max_count;
    for (int i = 0; i < n; i++) {
        const dock_tile_t *t = &dock->tiles[i];
        out[i].type = t->type;
        out[i].section = t->section;
        out[i].is_pinned = t->is_pinned;
        out[i].wid = (t->type == DOCK_TILE_MINIMIZED) ? t->wid : 0u;
        out[i].path = t->app_path;
        out[i].name = t->name;
        out[i].base_axis_px =
            (dock->metrics.orientation == DOCK_ORIENT_BOTTOM) ? t->base_x : t->base_y;
    }
    return n;
}

void dock_refresh_trash_count(dock_state_t *dock) {
    if (!dock)
        return;
    char tdir[PATH_MAX];
    pthread_mutex_lock(&dock->lock);
    if (!dock->trash_dir[0])
        (void)dock_trash_dir_path(dock->trash_dir, sizeof(dock->trash_dir));
    snprintf(tdir, sizeof(tdir), "%s", dock->trash_dir);
    pthread_mutex_unlock(&dock->lock);

    int cnt = dock_trash_count_items(tdir);
    int changed = 0;
    pthread_mutex_lock(&dock->lock);
    if (cnt != dock->trash_item_count) {
        dock->trash_item_count = cnt;
        for (int i = 0; i < dock->tile_count; i++) {
            if (dock->tiles[i].type == DOCK_TILE_TRASH) {
                dock->tiles[i].icon_src = (cnt > 0) ? 1 : 0;
                break;
            }
        }
        changed = 1;
    }
    pthread_mutex_unlock(&dock->lock);
    if (changed)
        dock_signal_event(dock, DOCK_DIRTY_RENDER);
}

/* ---- Floating Drag Ghost Window ---- */

typedef struct dock_ghost_draw_ctx {
    dock_state_t *dock;
    const HSUITheme *theme;
    dock_tile_t tile;
    int will_remove;
} dock_ghost_draw_ctx_t;

static void dock_ghost_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_ghost_draw_ctx_t *ctx = (const dock_ghost_draw_ctx_t *)userCtx;
    if (!canvas || !ctx || !ctx->theme)
        return;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));

    double w_pt = (double)canvas->widthPx / canvas->scale;
    double h_pt = (double)canvas->heightPx / canvas->scale;
    double icon_sz = 56.0;
    double ix = (w_pt - icon_sz) * 0.5;
    double iy = (h_pt - icon_sz) * 0.5 + (ctx->will_remove ? 8.0 : 0.0);
    HSUIRectPt dst = {ix, iy, icon_sz, icon_sz};
    dock_draw_tile_icon_canvas(ctx->dock, canvas, ctx->theme, &ctx->tile, dst, false);

    if (ctx->will_remove) {
        double pw = 66.0;
        double ph = 20.0;
        double px = (w_pt - pw) * 0.5;
        double py = 2.0;
        HSUIRectPt pill = {px, py, pw, ph};
        HSUICanvasFillRoundedRectPt(canvas, pill, ph * 0.5, HSUIColorFromRGBA8(220, 48, 42, 238));
        HSUICanvasDrawText(canvas, pill, "Remove", 11.5, HSUIFontStyleSemibold,
                           HSUITextAlignCenter, HSUIColorFromRGBA8(255, 255, 255, 255), true, NULL,
                           NULL);
    }
}

void dock_drag_hide_ghost(dock_state_t *dock) {
    if (!dock)
        return;
    HSUISurfaceWindow *win = NULL;
    pthread_mutex_lock(&dock->lock);
    win = dock->drag_win;
    pthread_mutex_unlock(&dock->lock);
    if (win && HSUISurfaceWindowIsVisible(win))
        (void)HSUISurfaceWindowHide(win);
}

void dock_drag_update_ghost(dock_state_t *dock) {
    if (!dock)
        return;
    dock_tile_t tile_snap;
    memset(&tile_snap, 0, sizeof(tile_snap));
    HSUITheme theme_snap;
    double sc = 1.0;
    int cx = 0, cy = 0, will_remove = 0, active = 0;

    pthread_mutex_lock(&dock->lock);
    active = dock_drag_is_internal(&dock->drag) ? 1 : 0;
    if (active && dock->drag.orig_idx >= 0 && dock->drag.orig_idx < dock->tile_count) {
        tile_snap = dock->tiles[dock->drag.orig_idx];
        cx = dock->drag.cur_x_px;
        cy = dock->drag.cur_y_px;
        will_remove = dock->drag.will_remove;
        sc = hm_clamp_scale(dock->backing_scale);
        theme_snap = dock->theme;
    } else {
        active = 0;
    }
    pthread_mutex_unlock(&dock->lock);

    if (!active) {
        dock_drag_hide_ghost(dock);
        return;
    }
    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);

    int gw = hm_pt_to_px((double)DRAG_GHOST_W_PT, sc);
    int gh = hm_pt_to_px((double)DRAG_GHOST_H_PT, sc);
    int gx = cx - gw / 2;
    int gy = cy - gh / 2;

    if (!dock->drag_win) {
        dock->drag_win =
            dock_create_surface_window(dock, HM_SHELL_SURFACE_TOOLTIP, HM_WIN_LEVEL_DOCK + 4, gx,
                                       gy, gw, gh, sc, true, &theme_snap);
        if (!dock->drag_win)
            return;
    }
    (void)HSUISurfaceWindowSetFrame(dock->drag_win, hm_px_to_pt((double)gx, sc),
                                    hm_px_to_pt((double)gy, sc), hm_px_to_pt((double)gw, sc),
                                    hm_px_to_pt((double)gh, sc), sc);
    dock_ghost_draw_ctx_t gctx = {
        .dock = dock,
        .theme = &theme_snap,
        .tile = tile_snap,
        .will_remove = will_remove,
    };
    (void)HSUISurfaceWindowDraw(dock->drag_win, dock_ghost_draw_cb, &gctx);
    if (!HSUISurfaceWindowIsVisible(dock->drag_win))
        (void)HSUISurfaceWindowShow(dock->drag_win);
}

/* ---- Empty Trash Harmony Confirmation Dialog ---- */

typedef struct dock_confirm_draw_ctx {
    const HSUITheme *theme;
    int item_count;
    int hover_btn; /* 1 = Cancel, 2 = Empty Trash */
} dock_confirm_draw_ctx_t;

static void dock_confirm_button_rects_pt(double w_pt, double h_pt, HSUIRectPt *cancel_r,
                                         HSUIRectPt *empty_r) {
    double bw = 112.0;
    double bh = 28.0;
    double pad = 18.0;
    double gap = 10.0;
    double by = h_pt - pad - bh;
    if (empty_r)
        *empty_r = HSUIRectMake(w_pt - pad - bw, by, bw, bh);
    if (cancel_r)
        *cancel_r = HSUIRectMake(w_pt - pad - bw * 2.0 - gap, by, bw, bh);
}

static void dock_confirm_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_confirm_draw_ctx_t *ctx = (const dock_confirm_draw_ctx_t *)userCtx;
    if (!canvas || !ctx || !ctx->theme)
        return;
    const HSUITheme *theme = ctx->theme;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));
    double w_pt = (double)canvas->widthPx / canvas->scale;
    double h_pt = (double)canvas->heightPx / canvas->scale;
    dock_surface_draw_backdrop(canvas, theme, HM_SHELL_SURFACE_STACK,
                               HSUIRectMake(0.0, 0.0, w_pt, h_pt));

    HSUICanvasDrawText(canvas, HSUIRectMake(18.0, 16.0, w_pt - 36.0, 24.0),
                       "Empty the Trash?", 14.0, HSUIFontStyleBold, HSUITextAlignLeft,
                       theme->palette.label, true, NULL, NULL);

    char body[160];
    snprintf(body, sizeof(body),
             "Are you sure you want to permanently erase %d %s in the Trash?",
             ctx->item_count, ctx->item_count == 1 ? "item" : "items");
    HSUICanvasDrawText(canvas, HSUIRectMake(18.0, 44.0, w_pt - 36.0, 44.0), body, 12.0,
                       HSUIFontStyleRegular, HSUITextAlignLeft, theme->palette.secondaryLabel,
                       false, NULL, NULL);

    HSUIRectPt cancel_r, empty_r;
    dock_confirm_button_rects_pt(w_pt, h_pt, &cancel_r, &empty_r);

    HSUIColor cancel_bg =
        (ctx->hover_btn == 1)
            ? HSUIColorWithAlpha(theme->palette.controlBackground, 1.0)
            : HSUIColorWithAlpha(theme->palette.controlBackground, 0.85);
    HSUICanvasFillRoundedRectPt(canvas, cancel_r, 6.0, cancel_bg);
    HSUICanvasStrokeRoundedRectPt(canvas, cancel_r, 6.0, 1.0,
                                  HSUIColorWithAlpha(theme->palette.label, 0.20));
    HSUICanvasDrawText(canvas, cancel_r, "Cancel", 12.5, HSUIFontStyleMedium, HSUITextAlignCenter,
                       theme->palette.label, true, NULL, NULL);

    HSUIColor empty_bg = (ctx->hover_btn == 2) ? HSUIColorFromRGBA8(235, 58, 50, 255)
                                               : HSUIColorFromRGBA8(215, 45, 38, 255);
    HSUICanvasFillRoundedRectPt(canvas, empty_r, 6.0, empty_bg);
    HSUICanvasDrawText(canvas, empty_r, "Empty Trash", 12.5, HSUIFontStyleSemibold,
                       HSUITextAlignCenter, HSUIColorFromRGBA8(255, 255, 255, 255), true, NULL,
                       NULL);
}

int dock_confirm_hit_button_locked(const dock_state_t *dock, int sx, int sy) {
    if (!dock || !dock->confirm_open)
        return 0;
    if (sx < dock->confirm_x || sx >= dock->confirm_x + dock->confirm_w || sy < dock->confirm_y ||
        sy >= dock->confirm_y + dock->confirm_h)
        return 0;
    double sc = hm_clamp_scale(dock->backing_scale);
    double lx = hm_px_to_pt((double)(sx - dock->confirm_x), sc);
    double ly = hm_px_to_pt((double)(sy - dock->confirm_y), sc);
    double w_pt = hm_px_to_pt((double)dock->confirm_w, sc);
    double h_pt = hm_px_to_pt((double)dock->confirm_h, sc);
    HSUIRectPt cancel_r, empty_r;
    dock_confirm_button_rects_pt(w_pt, h_pt, &cancel_r, &empty_r);
    if (lx >= cancel_r.x && lx <= cancel_r.x + cancel_r.width && ly >= cancel_r.y &&
        ly <= cancel_r.y + cancel_r.height)
        return 1;
    if (lx >= empty_r.x && lx <= empty_r.x + empty_r.width && ly >= empty_r.y &&
        ly <= empty_r.y + empty_r.height)
        return 2;
    return 0;
}

void dock_render_confirm(dock_state_t *dock) {
    if (!dock)
        return;
    int X = 0, Y = 0, W = 0, H = 0, cnt = 0, hbtn = 0;
    double sc = 1.0;
    HSUITheme theme_snap;
    HSUISurfaceWindow *win = NULL;

    pthread_mutex_lock(&dock->lock);
    if (!dock->confirm_open || !dock->confirm_win) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    X = dock->confirm_x;
    Y = dock->confirm_y;
    W = dock->confirm_w;
    H = dock->confirm_h;
    cnt = dock->trash_item_count;
    hbtn = dock->confirm_hover_btn;
    sc = hm_clamp_scale(dock->backing_scale);
    theme_snap = dock->theme;
    win = dock->confirm_win;
    pthread_mutex_unlock(&dock->lock);

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);
    (void)HSUISurfaceWindowSetFrame(win, hm_px_to_pt((double)X, sc), hm_px_to_pt((double)Y, sc),
                                    hm_px_to_pt((double)W, sc), hm_px_to_pt((double)H, sc), sc);
    (void)HSUISurfaceWindowApplyTheme(win, &theme_snap);
    dock_confirm_draw_ctx_t dctx = {.theme = &theme_snap, .item_count = cnt, .hover_btn = hbtn};
    (void)HSUISurfaceWindowDraw(win, dock_confirm_draw_cb, &dctx);
}

void dock_close_empty_trash_confirm(dock_state_t *dock) {
    if (!dock)
        return;
    HSUISurfaceWindow *win = NULL;
    pthread_mutex_lock(&dock->lock);
    if (!dock->confirm_open) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    dock->confirm_open = 0;
    dock->confirm_hover_btn = 0;
    win = dock->confirm_win;
    pthread_mutex_unlock(&dock->lock);
    if (win)
        (void)HSUISurfaceWindowHide(win);
}

void dock_open_empty_trash_confirm(dock_state_t *dock) {
    if (!dock)
        return;
    dock_refresh_trash_count(dock);
    HSUITheme theme_snap;
    double sc = 1.0;
    int cx = 0, cy = 0, cw = 0, ch = 0;

    pthread_mutex_lock(&dock->lock);
    if (dock->screen_locked || dock->trash_item_count <= 0) {
        pthread_mutex_unlock(&dock->lock);
        return;
    }
    sc = hm_clamp_scale(dock->backing_scale);
    theme_snap = dock->theme;
    cw = hm_pt_to_px((double)CONFIRM_W_PT, sc);
    ch = hm_pt_to_px((double)CONFIRM_H_PT, sc);
    cx = (dock->disp_w - cw) / 2;
    cy = (dock->disp_h - ch) / 2;
    dock->confirm_x = cx;
    dock->confirm_y = cy;
    dock->confirm_w = cw;
    dock->confirm_h = ch;
    dock->confirm_hover_btn = 0;
    dock->confirm_open = 1;
    pthread_mutex_unlock(&dock->lock);

    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);
    if (!dock->confirm_win) {
        dock->confirm_win =
            dock_create_surface_window(dock, HM_SHELL_SURFACE_STACK, HM_WIN_LEVEL_POPUP_MENU + 2,
                                       cx, cy, cw, ch, sc, false, &theme_snap);
        if (!dock->confirm_win) {
            pthread_mutex_lock(&dock->lock);
            dock->confirm_open = 0;
            pthread_mutex_unlock(&dock->lock);
            return;
        }
    }
    dock_render_confirm(dock);
    (void)HSUISurfaceWindowShow(dock->confirm_win);
    fprintf(stderr, "DOCK: opened Empty Trash confirmation dialog\n");
}

void dock_confirm_handle_click(dock_state_t *dock, int sx, int sy) {
    if (!dock)
        return;
    int btn = 0;
    char tdir[PATH_MAX] = "";
    pthread_mutex_lock(&dock->lock);
    btn = dock_confirm_hit_button_locked(dock, sx, sy);
    snprintf(tdir, sizeof(tdir), "%s", dock->trash_dir);
    pthread_mutex_unlock(&dock->lock);

    dock_close_empty_trash_confirm(dock);
    if (btn == 2 && tdir[0]) {
        char *dir_copy = strdup(tdir);
        if (!dir_copy)
            return;
        dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
            bool ok = dock_trash_empty_dir(dir_copy);
            dock_refresh_trash_count(dock);
            fprintf(stderr, "DOCK: confirmed Empty Trash dir=%s ok=%d\n", dir_copy, (int)ok);
            free(dir_copy);
        });
    }
}

/* ---- Event-Driven ~/.Trash Vnode Watcher (kqueue via libdispatch, zero polling) ---- */

void dock_trash_watch_start(dock_state_t *dock) {
    if (!dock || !dock->notify_q || dock->trash_watch_src != NULL)
        return;
    char tdir[PATH_MAX];
    pthread_mutex_lock(&dock->lock);
    if (!dock->trash_dir[0])
        (void)dock_trash_dir_path(dock->trash_dir, sizeof(dock->trash_dir));
    snprintf(tdir, sizeof(tdir), "%s", dock->trash_dir);
    pthread_mutex_unlock(&dock->lock);
    if (!tdir[0])
        return;

    int flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC;
#ifdef O_EVTONLY
    flags = O_EVTONLY | O_CLOEXEC;
#endif
    int fd = open(tdir, flags);
    if (fd < 0)
        return;

    dispatch_source_t src = dispatch_source_create(
        DISPATCH_SOURCE_TYPE_VNODE, (uintptr_t)fd,
        DISPATCH_VNODE_WRITE | DISPATCH_VNODE_RENAME | DISPATCH_VNODE_DELETE | DISPATCH_VNODE_LINK,
        dock->notify_q);
    if (!src) {
        close(fd);
        return;
    }
    dock->trash_watch_fd = fd;
    dock->trash_watch_src = src;
    dispatch_source_set_event_handler(src, ^{
        dock_refresh_trash_count(dock);
    });
    dispatch_source_set_cancel_handler(src, ^{
        close(fd);
    });
    dispatch_resume(src);
}

void dock_trash_watch_stop(dock_state_t *dock) {
    if (!dock || !dock->trash_watch_src)
        return;
    dispatch_source_t src = dock->trash_watch_src;
    dock->trash_watch_src = NULL;
    dock->trash_watch_fd = -1;
    dispatch_source_cancel(src);
    dispatch_release(src);
}

/* ---- Send Files / Folders to Already-Running App or Launch ---- */

static pid_t dock_find_running_app_pid(dock_state_t *dock, const char *app_path,
                                       uint32_t *out_wid) {
    if (out_wid)
        *out_wid = 0;
    if (!dock || !app_path || !app_path[0])
        return 0;
    pid_t found = 0;
    uint32_t wid = 0;
    pthread_mutex_lock(&dock->lock);
    for (int i = 0; i < dock->tile_count; i++) {
        const dock_tile_t *t = &dock->tiles[i];
        if ((t->type == DOCK_TILE_APP || t->type == DOCK_TILE_RECENT_APP) && t->is_running &&
            t->pid > 1 && t->app_path[0] && strcmp(t->app_path, app_path) == 0) {
            found = t->pid;
            wid = t->wid;
            break;
        }
    }
    pthread_mutex_unlock(&dock->lock);
    if (found <= 1)
        found = dock_find_pid_for_app_path(dock, app_path, NULL);
    if (found > 1 && kill(found, 0) != 0 && errno != EPERM)
        return 0;
    if (out_wid)
        *out_wid = wid;
    return found;
}

static bool dock_send_files_to_running_app(dock_state_t *dock, const char *app_path,
                                           const char *const *paths, int path_count) {
    if (!dock || !app_path || !app_path[0] || !paths || path_count <= 0)
        return false;
    uint32_t wid = 0;
    pid_t pid = dock_find_running_app_pid(dock, app_path, &wid);
    if (pid <= 1)
        return false;

    char list_path[128], tmp_path[160];
    snprintf(list_path, sizeof(list_path), "/tmp/eden-open-files-%d.txt", (int)pid);
    snprintf(tmp_path, sizeof(tmp_path), "/tmp/eden-open-files-%d.tmp.%d", (int)pid, (int)getpid());
    FILE *f = fopen(tmp_path, "w");
    if (!f)
        return false;
    for (int i = 0; i < path_count; i++) {
        if (paths[i] && paths[i][0])
            fprintf(f, "%s\n", paths[i]);
    }
    int ok = (ferror(f) == 0);
    if (fclose(f) != 0)
        ok = 0;
    if (!ok || rename(tmp_path, list_path) != 0) {
        (void)unlink(tmp_path);
        return false;
    }

    if (wid != 0)
        (void)dock_sls_activate(dock, wid, NULL);
    char topic[96];
    snprintf(topic, sizeof(topic), "org.edenos.appkit.openFiles.%d", (int)pid);
    (void)notify_post(topic);
    fprintf(stderr, "DOCK: sent %d item(s) to running app %s pid=%d\n", path_count, app_path,
            (int)pid);
    return true;
}

void dock_open_folder_in_atlas(dock_state_t *dock, const char *folder_path) {
    if (!dock || !folder_path || !folder_path[0])
        return;
    const char *atlas_app = "/System/Library/CoreServices/Atlas.app";
    const char *one_path[1] = {folder_path};
    if (dock_send_files_to_running_app(dock, atlas_app, one_path, 1))
        return;

    const char *atlas_bin = "/System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas";
    if (access(atlas_bin, X_OK) == 0) {
        char *const argv[] = {(char *)atlas_bin, (char *)folder_path, NULL};
        pid_t pid = 0;
        if (posix_spawn(&pid, atlas_bin, NULL, NULL, argv, environ) == 0) {
            fprintf(stderr, "DOCK: opened folder %s in Atlas pid=%d\n", folder_path, (int)pid);
            return;
        }
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)folder_path, (CFIndex)strlen(folder_path), true);
    if (url) {
        (void)LSOpenCFURLRef(url, NULL);
        CFRelease(url);
    }
}

void dock_open_files_with_app(dock_state_t *dock, const char *app_path, const char *const *paths,
                              int path_count) {
    if (!dock || !app_path || !app_path[0] || !paths || path_count <= 0)
        return;
    if (dock_send_files_to_running_app(dock, app_path, paths, path_count))
        return;

    /* App not running yet: resolve executable inside .app bundle and pass paths as arguments. */
    char exe[PATH_MAX] = "";
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSString *plistPath = [NSString stringWithFormat:@"%s/Contents/Info.plist", app_path];
    NSDictionary *info = [NSDictionary dictionaryWithContentsOfFile:plistPath];
    NSString *cfExe = [info objectForKey:@"CFBundleExecutable"];
    if ([cfExe isKindOfClass:[NSString class]] && [cfExe length] > 0) {
        snprintf(exe, sizeof(exe), "%s/Contents/MacOS/%s", app_path, [cfExe UTF8String]);
    }
    [pool release];

    if (exe[0] && access(exe, X_OK) == 0) {
        char **argv = (char **)calloc((size_t)path_count + 2u, sizeof(char *));
        if (argv) {
            int argc = 0;
            argv[argc++] = exe;
            for (int i = 0; i < path_count; i++) {
                if (paths[i] && paths[i][0])
                    argv[argc++] = (char *)paths[i];
            }
            argv[argc] = NULL;
            pid_t pid = 0;
            int rc = posix_spawn(&pid, exe, NULL, NULL, argv, environ);
            free(argv);
            if (rc == 0) {
                fprintf(stderr, "DOCK: opened %d file(s) with %s pid=%d\n", path_count, app_path,
                        (int)pid);
                return;
            }
        }
    }
    /* Fallback: launch the app bundle via LaunchServices */
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app_path, (CFIndex)strlen(app_path), true);
    if (url) {
        (void)LSOpenCFURLRef(url, NULL);
        CFRelease(url);
    }
}

/* ---- SkyLightServer External Drag Pasteboard & Receiver ---- */

static void dock_free_path_list(char **paths, int count) {
    if (!paths)
        return;
    for (int i = 0; i < count; i++)
        free(paths[i]);
    free(paths);
}

static int dock_read_pboard_file_paths(const char *pboard_name, char ***out_paths) {
    if (out_paths)
        *out_paths = NULL;
    if (!pboard_name || !pboard_name[0] || !out_paths)
        return 0;
    mach_port_t pb = MACH_PORT_NULL;
    if (pboard_client_connect(&pb) != KERN_SUCCESS || pb == MACH_PORT_NULL)
        return 0;

    pb_mach_req_t req;
    pb_mach_rep_t rep;
    memset(&req, 0, sizeof(req));
    memset(&rep, 0, sizeof(rep));
    req.op = PB_OP_GET_ITEM_COUNT;
    strncpy(req.name, pboard_name, sizeof(req.name) - 1);
    if (pboard_call(pb, &req, NULL, 0, &rep, NULL, NULL) != PB_OK || rep.u32_val == 0) {
        mach_port_deallocate(mach_task_self(), pb);
        return 0;
    }

    uint32_t item_count = rep.u32_val;
    char **list = (char **)calloc((size_t)item_count, sizeof(char *));
    if (!list) {
        mach_port_deallocate(mach_task_self(), pb);
        return 0;
    }

    int got = 0;
    for (uint32_t idx = 0; idx < item_count; idx++) {
        memset(&req, 0, sizeof(req));
        memset(&rep, 0, sizeof(rep));
        req.op = PB_OP_GET_ITEM_ID;
        req.index = idx;
        strncpy(req.name, pboard_name, sizeof(req.name) - 1);
        if (pboard_call(pb, &req, NULL, 0, &rep, NULL, NULL) != PB_OK)
            continue;
        uint64_t item_id = rep.item_id;

        uint8_t *data = NULL;
        size_t data_len = 0;
        memset(&req, 0, sizeof(req));
        memset(&rep, 0, sizeof(rep));
        req.op = PB_OP_GET_FLAVOR_DATA;
        req.item_id = item_id;
        strncpy(req.name, pboard_name, sizeof(req.name) - 1);
        strncpy(req.uti, "public.file-url", sizeof(req.uti) - 1);
        if (pboard_call(pb, &req, NULL, 0, &rep, &data, &data_len) == PB_OK && data &&
            data_len > 0) {
            char *raw = (char *)malloc(data_len + 1u);
            if (raw) {
                memcpy(raw, data, data_len);
                raw[data_len] = '\0';
                char decoded[PATH_MAX];
                if (dock_decode_file_url_path(raw, decoded, sizeof(decoded))) {
                    char *dup = strdup(decoded);
                    if (dup)
                        list[got++] = dup;
                } else {
                    fprintf(stderr, "DOCK: rejected overlong or invalid dragged file URL (len=%zu)\n",
                            data_len);
                }
                free(raw);
            }
            free(data);
        } else if (data) {
            free(data);
        }
    }
    mach_port_deallocate(mach_task_self(), pb);
    if (got == 0) {
        free(list);
        return 0;
    }
    *out_paths = list;
    return got;
}

static uint32_t dock_drag_op_for_action(dock_drag_drop_action_t act) {
    switch (act) {
    case DOCK_DROP_PIN_APP:
    case DOCK_DROP_OPEN_WITH_APP:
    case DOCK_DROP_COPY_TO_FOLDER:
        return DOCK_DRAG_OP_COPY;
    case DOCK_DROP_MOVE_TO_FOLDER:
    case DOCK_DROP_MOVE_TO_TRASH:
        return DOCK_DRAG_OP_MOVE;
    default:
        return DOCK_DRAG_OP_NONE;
    }
}

static void *dock_ext_drag_thread(void *arg) {
    dock_state_t *dock = (dock_state_t *)arg;
    if (!dock || dock->drag_port == MACH_PORT_NULL)
        return NULL;

    struct {
        ca_msg_drag_event_t ev;
        mach_msg_trailer_t trailer;
    } buf;

    while (!g_dock_stop) {
        memset(&buf, 0, sizeof(buf));
        kern_return_t kr = mach_msg(&buf.ev.header, MACH_RCV_MSG, 0, sizeof(buf), dock->drag_port,
                                    MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
        if (kr != KERN_SUCCESS || g_dock_stop)
            break;

        const ca_msg_drag_event_t *ev = &buf.ev;
        uint32_t id = (uint32_t)ev->header.msgh_id;
        uint64_t now_ns = dock_anim_now_ns();

        if (id == SLS_EVT_DRAG_ENTER) {
            char **paths = NULL;
            int pc = dock_read_pboard_file_paths(ev->pboard_name, &paths);
            bool all_apps = (pc > 0);
            for (int i = 0; i < pc; i++) {
                if (!dock_trash_path_is_app_bundle(paths[i]))
                    all_apps = false;
            }
            dock_drag_drop_action_t act = DOCK_DROP_NONE;
            pthread_mutex_lock(&dock->lock);
            dock_drag_begin_external(&dock->drag, ev->session_id, (const char *const *)paths, pc,
                                     all_apps);
            dock_drag_tile_ref_t refs[DOCK_MAX_TILES];
            int rn = dock_build_drag_tile_refs_locked(dock, refs, DOCK_MAX_TILES);
            int hit = dock_in_band_locked(dock, ev->x, ev->y)
                          ? dock_hit_tile_locked(dock, ev->x, ev->y)
                          : -1;
            act = dock_drag_update_external(&dock->drag, ev->x, ev->y, &dock->metrics, refs, rn,
                                            hit, ev->allowed_ops, now_ns);
            pthread_mutex_unlock(&dock->lock);
            dock_free_path_list(paths, pc);
            (void)SLSDragReply(dock->cid, ev->session_id, ev->wid, dock_drag_op_for_action(act));
            dock_signal_event(dock, DOCK_DIRTY_RENDER);
        } else if (id == SLS_EVT_DRAG_MOVE) {
            dock_drag_drop_action_t act = DOCK_DROP_NONE;
            pthread_mutex_lock(&dock->lock);
            dock_drag_tile_ref_t refs[DOCK_MAX_TILES];
            int rn = dock_build_drag_tile_refs_locked(dock, refs, DOCK_MAX_TILES);
            int hit = dock_in_band_locked(dock, ev->x, ev->y)
                          ? dock_hit_tile_locked(dock, ev->x, ev->y)
                          : -1;
            act = dock_drag_update_external(&dock->drag, ev->x, ev->y, &dock->metrics, refs, rn,
                                            hit, ev->allowed_ops, now_ns);
            pthread_mutex_unlock(&dock->lock);
            (void)SLSDragReply(dock->cid, ev->session_id, ev->wid, dock_drag_op_for_action(act));
            dock_signal_event(dock, DOCK_DIRTY_HOVER);
        } else if (id == SLS_EVT_DRAG_DROP) {
            dock_drag_drop_action_t act = DOCK_DROP_NONE;
            int pc = 0;
            char **paths = NULL;
            int hover_idx = -1, insert_idx = -1;
            dock_tile_t tgt;
            memset(&tgt, 0, sizeof(tgt));
            char tdir[PATH_MAX] = "";
            uint32_t session_id = ev->session_id;
            uint32_t target_wid = ev->wid;

            pthread_mutex_lock(&dock->lock);
            dock_drag_tile_ref_t refs[DOCK_MAX_TILES];
            int rn = dock_build_drag_tile_refs_locked(dock, refs, DOCK_MAX_TILES);
            int hit = dock_in_band_locked(dock, ev->x, ev->y)
                          ? dock_hit_tile_locked(dock, ev->x, ev->y)
                          : -1;
            act = dock_drag_update_external(&dock->drag, ev->x, ev->y, &dock->metrics, refs, rn,
                                            hit, ev->allowed_ops, now_ns);
            /* Transfer ownership of ext_paths so we can run file I/O in the background. */
            pc = dock->drag.ext_path_count;
            paths = dock->drag.ext_paths;
            dock->drag.ext_paths = NULL;
            dock->drag.ext_path_count = 0;
            hover_idx = dock->drag.ext_hover_tile_idx;
            insert_idx = dock->drag.insert_idx;
            if (hover_idx >= 0 && hover_idx < dock->tile_count)
                tgt = dock->tiles[hover_idx];
            snprintf(tdir, sizeof(tdir), "%s", dock->trash_dir);
            dock_drag_cancel(&dock->drag);
            pthread_mutex_unlock(&dock->lock);

            if (act == DOCK_DROP_PIN_APP && pc > 0 && paths) {
                bool all_ok = true;
                bool changed = false;
                pthread_mutex_lock(&dock->lock);
                for (int i = 0; i < pc; i++) {
                    if (!paths[i] || strlen(paths[i]) >= 256) {
                        all_ok = false;
                        continue;
                    }
                    int exists = 0;
                    for (int j = 0; j < dock->pinned_count; j++) {
                        if (strcmp(dock->pinned_paths[j], paths[i]) == 0) {
                            exists = 1;
                            break;
                        }
                    }
                    if (!exists) {
                        if (dock->pinned_count >= DOCK_MAX_PINNED) {
                            all_ok = false;
                            continue;
                        }
                        int pos = (insert_idx >= 0 && insert_idx <= dock->pinned_count)
                                      ? insert_idx
                                      : dock->pinned_count;
                        for (int j = dock->pinned_count; j > pos; j--)
                            memcpy(dock->pinned_paths[j], dock->pinned_paths[j - 1], 256);
                        snprintf(dock->pinned_paths[pos], 256, "%s", paths[i]);
                        dock->pinned_count++;
                        insert_idx = pos + 1;
                        changed = true;
                    }
                }
                if (changed) {
                    dock_save_prefs_locked(dock);
                    dock_rebuild_tiles_locked(
                        dock, dock->has_last_win_list ? &dock->last_win_list : NULL);
                }
                pthread_mutex_unlock(&dock->lock);
                dock_free_path_list(paths, pc);
                (void)SLSDragDropResult(dock->cid, session_id, target_wid, all_ok ? 1u : 0u,
                                        all_ok ? dock_drag_op_for_action(act) : 0u);
                dock_signal_event(dock, DOCK_DIRTY_RENDER);
            } else if ((act == DOCK_DROP_OPEN_WITH_APP || act == DOCK_DROP_MOVE_TO_FOLDER ||
                        act == DOCK_DROP_COPY_TO_FOLDER || act == DOCK_DROP_MOVE_TO_TRASH) &&
                       pc > 0 && paths) {
                char *tgt_app_copy = strdup(tgt.app_path);
                char *tdir_copy = strdup(tdir);
                dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^{
                    bool ok = false;
                    if (act == DOCK_DROP_OPEN_WITH_APP && tgt_app_copy && tgt_app_copy[0]) {
                        dock_open_files_with_app(dock, tgt_app_copy, (const char *const *)paths,
                                                 pc);
                        ok = true;
                    } else if (act == DOCK_DROP_MOVE_TO_FOLDER && tgt_app_copy && tgt_app_copy[0]) {
                        ok = dock_trash_transfer_items((const char *const *)paths, pc, tgt_app_copy,
                                                       false, false);
                    } else if (act == DOCK_DROP_COPY_TO_FOLDER && tgt_app_copy && tgt_app_copy[0]) {
                        ok = dock_trash_transfer_items((const char *const *)paths, pc, tgt_app_copy,
                                                       true, false);
                    } else if (act == DOCK_DROP_MOVE_TO_TRASH && tdir_copy && tdir_copy[0]) {
                        ok = dock_trash_transfer_items((const char *const *)paths, pc, tdir_copy,
                                                       false, true);
                        dock_refresh_trash_count(dock);
                    }
                    (void)SLSDragDropResult(dock->cid, session_id, target_wid, ok ? 1u : 0u,
                                            ok ? dock_drag_op_for_action(act) : 0u);
                    dock_signal_event(dock, DOCK_DIRTY_RENDER);
                    free(tgt_app_copy);
                    free(tdir_copy);
                    dock_free_path_list(paths, pc);
                });
            } else {
                dock_free_path_list(paths, pc);
                (void)SLSDragDropResult(dock->cid, session_id, target_wid, 0u, 0u);
                dock_signal_event(dock, DOCK_DIRTY_RENDER);
            }
        } else if (id == SLS_EVT_DRAG_LEAVE || id == SLS_EVT_DRAG_END) {
            pthread_mutex_lock(&dock->lock);
            dock_drag_cancel(&dock->drag);
            pthread_mutex_unlock(&dock->lock);
            dock_signal_event(dock, DOCK_DIRTY_RENDER);
        }
    }
    return NULL;
}

void dock_ext_drag_start(dock_state_t *dock) {
    if (!dock || dock->cid == 0 || dock->wid == 0)
        return;
    mach_port_t port = MACH_PORT_NULL;
    if (mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &port) != KERN_SUCCESS)
        return;
    if (SLSDragRegisterPort(dock->cid, port) != kSLSErrorSuccess) {
        mach_port_destroy(mach_task_self(), port);
        return;
    }
    (void)SLSWindowSetAcceptsDrag(dock->cid, dock->wid, 1);
    dock->drag_port = port;
    pthread_t th;
    if (pthread_create(&th, NULL, dock_ext_drag_thread, dock) == 0)
        pthread_detach(th);
}

void dock_ext_drag_stop(dock_state_t *dock) {
    if (!dock || dock->drag_port == MACH_PORT_NULL)
        return;
    mach_port_t p = dock->drag_port;
    dock->drag_port = MACH_PORT_NULL;
    mach_port_destroy(mach_task_self(), p);
}
