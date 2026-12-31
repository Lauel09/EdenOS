/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"
#include "DockStyle.h"

/* ---- CoreUI First-Party Harmony App Icon Binding ---- */

typedef CGImageRef (*fn_CUICopyHarmonyAppIcon)(CFStringRef, CUIHarmonyThemeFamily, CGFloat,
                                               CGFloat);
static fn_CUICopyHarmonyAppIcon p_CUICopyHarmonyAppIcon = NULL;
static int g_coreui_inited = 0;

typedef struct dock_harmony_icon_entry {
    int used;
    char app_id[32];
    uint32_t family;
    int dim;
    uint32_t *pixels; /* premultiplied BGRA */
} dock_harmony_icon_entry_t;

static dock_harmony_icon_entry_t g_harmony_icons[16];

void dock_init_coreui_once(void) {
    if (g_coreui_inited)
        return;
    g_coreui_inited = 1;
    p_CUICopyHarmonyAppIcon =
        (fn_CUICopyHarmonyAppIcon)dlsym(RTLD_DEFAULT, "CUICopyHarmonyAppIcon");
    if (!p_CUICopyHarmonyAppIcon) {
        void *cui = dlopen("/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI", RTLD_LAZY);
        if (cui) {
            p_CUICopyHarmonyAppIcon = (fn_CUICopyHarmonyAppIcon)dlsym(cui, "CUICopyHarmonyAppIcon");
        }
    }
}

/* ---- Live HarmonyShellUI Theme Helpers ---- */

void dock_load_live_theme(HSUITheme *out_theme) {
    if (!out_theme)
        return;
    if (HSUIThemeLoadCurrent(out_theme) && out_theme->valid)
        return;
    (void)HSUIThemeLoadFallback(out_theme, false, false);
}

void dock_apply_theme_to_state_locked(dock_state_t *dock, const HSUITheme *theme) {
    if (!dock || !theme || !theme->valid)
        return;
    dock->theme = *theme;
    dock->dark_mode = theme->dark ? 1 : 0;
    snprintf(dock->theme_id, sizeof(dock->theme_id), "%s",
             theme->themeId[0] ? theme->themeId : "modern");
    dock->harmony_accent = (uint32_t)theme->accent;
    dock->harmony_blur = theme->backdropBlurEnabled ? 1u : 0u;
    dock->theme_gen++;
}

void dock_theme_changed_cb(CFNotificationCenterRef center, void *observer, CFStringRef name,
                           const void *object, CFDictionaryRef userInfo) {
    (void)center;
    (void)name;
    (void)object;
    (void)userInfo;
    dock_state_t *dock = (dock_state_t *)observer;
    if (dock)
        dock_signal_event(dock, DOCK_DIRTY_THEME);
}

/* ---- Dock HSUISurfaceWindow Backend Ops ---- */

static CGSConnectionID dock_ops_cid(void *ctx) {
    dock_state_t *dock = (dock_state_t *)ctx;
    if (dock && dock->cid != 0)
        return dock->cid;
    return SLSMainConnectionID();
}

static bool dock_ops_create_window(void *ctx, int32_t xPx, int32_t yPx, int32_t wPx, int32_t hPx,
                                   int32_t level, bool opaque, uint32_t *outWid) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid == 0 || !outWid || wPx <= 0 || hPx <= 0)
        return false;
    CGRect rect = CGRectMake(0.0, 0.0, (CGFloat)wPx, (CGFloat)hPx);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != kSLSErrorSuccess || !rgn)
        return false;
    CGSWindowID wid = 0;
    int rc = SLSNewWindow(cid, 2, (float)xPx, (float)yPx, rgn, &wid);
    SLSReleaseRegion(rgn);
    if (rc != kSLSErrorSuccess || wid == 0)
        return false;
    (void)SLSSetWindowLevel(cid, wid, level);
    (void)SLSSetWindowOpacity(cid, wid, opaque);
    *outWid = (uint32_t)wid;
    return true;
}

static void dock_ops_release_window(void *ctx, uint32_t wid) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid != 0 && wid != 0) {
        (void)SLSOrderWindow(cid, (CGSWindowID)wid, kCGSOrderOut, 0);
        (void)SLSReleaseWindow(cid, (CGSWindowID)wid);
    }
}

static bool dock_ops_set_window_shape(void *ctx, uint32_t wid, int32_t xPx, int32_t yPx,
                                      int32_t wPx, int32_t hPx) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid == 0 || wid == 0 || wPx <= 0 || hPx <= 0)
        return false;
    CGRect rect = CGRectMake(0.0, 0.0, (CGFloat)wPx, (CGFloat)hPx);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != kSLSErrorSuccess || !rgn)
        return false;
    int rc = SLSSetWindowShape(cid, (CGSWindowID)wid, (float)xPx, (float)yPx, rgn);
    SLSReleaseRegion(rgn);
    return rc == kSLSErrorSuccess;
}

static bool dock_ops_set_window_level(void *ctx, uint32_t wid, int32_t level) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid == 0 || wid == 0)
        return false;
    return SLSSetWindowLevel(cid, (CGSWindowID)wid, level) == kSLSErrorSuccess;
}

static bool dock_ops_order_window(void *ctx, uint32_t wid, bool visible) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid == 0 || wid == 0)
        return false;
    return SLSOrderWindow(cid, (CGSWindowID)wid, visible ? kCGSOrderAbove : kCGSOrderOut, 0) ==
           kSLSErrorSuccess;
}

static bool dock_ops_set_window_surface(void *ctx, uint32_t wid, void *surfaceHandle) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid == 0 || wid == 0 || !surfaceHandle)
        return false;
    return SLSSetWindowSurface(cid, (CGSWindowID)wid, (IOSurfaceRef)surfaceHandle) ==
           kSLSErrorSuccess;
}

static bool dock_ops_flush_window(void *ctx, uint32_t wid, int32_t wPx, int32_t hPx) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid == 0 || wid == 0 || wPx <= 0 || hPx <= 0)
        return false;
    CGRect flushRect = CGRectMake(0.0, 0.0, (CGFloat)wPx, (CGFloat)hPx);
    dock_state_t *dock = (dock_state_t *)ctx;
    if (dock && dock->pending_flush_partial && wid == (uint32_t)dock->wid &&
        dock->pending_flush_rect.w > 0 && dock->pending_flush_rect.h > 0) {
        dock_layout_rect_t r = dock_layout_rect_expand_clamp(dock->pending_flush_rect, 0, wPx, hPx);
        if (r.w > 0 && r.h > 0) {
            flushRect = CGRectMake((CGFloat)r.x, (CGFloat)r.y, (CGFloat)r.w, (CGFloat)r.h);
        }
    }
    return SLSFlushWindow(cid, (CGSWindowID)wid, NULL, flushRect) == kSLSErrorSuccess;
}

static bool dock_ops_chrome_set_backdrop(void *ctx, uint32_t wid, int32_t material,
                                         int32_t appearance, float blurRadiusPx,
                                         float cornerRadiusPx, float tintOpacity) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid == 0 || wid == 0)
        return false;
    if (blurRadiusPx <= 0.0f) {
        return SLSWindowSetBackdropMaterial(cid, (CGSWindowID)wid, SLBackdropMaterialNone,
                                            appearance, 0.0f, cornerRadiusPx,
                                            0.0f) == kSLSErrorSuccess;
    }
    return SLSWindowSetBackdropMaterial(cid, (CGSWindowID)wid, material, appearance, blurRadiusPx,
                                        cornerRadiusPx, tintOpacity) == kSLSErrorSuccess;
}

static bool dock_ops_chrome_set_shadow(void *ctx, uint32_t wid, double stdDevPt, double density,
                                       int32_t offsetXPt, int32_t offsetYPt, int32_t flags) {
    CGSConnectionID cid = dock_ops_cid(ctx);
    if (cid == 0 || wid == 0)
        return false;
    return SLSSetWindowShadowAndRimParameters(cid, (CGSWindowID)wid, (CGFloat)stdDevPt,
                                              (CGFloat)density, offsetXPt, offsetYPt,
                                              flags) == kSLSErrorSuccess;
}

static bool dock_ops_create_surface(void *ctx, int32_t wPx, int32_t hPx, void **outSurfaceHandle,
                                    size_t *outBytesPerRow) {
    (void)ctx;
    if (!outSurfaceHandle || !outBytesPerRow || wPx <= 0 || hPx <= 0)
        return false;
    int bpe = 4;
    int bprHint = wPx * bpe;
    int pf = (int)0x42475241; /* 'BGRA' */

    CFMutableDictionaryRef props = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!props)
        return false;
    CFNumberRef nW = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &wPx);
    CFNumberRef nH = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &hPx);
    CFNumberRef nBPE = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bpe);
    CFNumberRef nBPR = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &bprHint);
    CFNumberRef nPF = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pf);

    IOSurfaceRef surf = NULL;
    if (nW && nH && nBPE && nBPR && nPF) {
        CFDictionarySetValue(props, kIOSurfaceWidth, nW);
        CFDictionarySetValue(props, kIOSurfaceHeight, nH);
        CFDictionarySetValue(props, kIOSurfaceBytesPerElement, nBPE);
        CFDictionarySetValue(props, kIOSurfaceBytesPerRow, nBPR);
        CFDictionarySetValue(props, kIOSurfacePixelFormat, nPF);
        surf = IOSurfaceCreate(props);
    }
    if (nW)
        CFRelease(nW);
    if (nH)
        CFRelease(nH);
    if (nBPE)
        CFRelease(nBPE);
    if (nBPR)
        CFRelease(nBPR);
    if (nPF)
        CFRelease(nPF);
    CFRelease(props);

    if (!surf)
        return false;
    size_t realBpr = IOSurfaceGetBytesPerRow(surf);
    if (realBpr < (size_t)wPx * 4u) {
        CFRelease(surf);
        return false;
    }
    *outSurfaceHandle = (void *)surf;
    *outBytesPerRow = realBpr;
    return true;
}

static void dock_ops_release_surface(void *ctx, void *surfaceHandle) {
    (void)ctx;
    if (surfaceHandle)
        CFRelease((IOSurfaceRef)surfaceHandle);
}

static void *dock_ops_lock_surface(void *ctx, void *surfaceHandle) {
    (void)ctx;
    if (!surfaceHandle)
        return NULL;
    IOSurfaceRef surf = (IOSurfaceRef)surfaceHandle;
    if (IOSurfaceLock(surf, 0, NULL) != 0)
        return NULL;
    void *base = IOSurfaceGetBaseAddress(surf);
    if (!base) {
        (void)IOSurfaceUnlock(surf, 0, NULL);
        return NULL;
    }
    return base;
}

static void dock_ops_unlock_surface(void *ctx, void *surfaceHandle) {
    (void)ctx;
    if (surfaceHandle)
        (void)IOSurfaceUnlock((IOSurfaceRef)surfaceHandle, 0, NULL);
}

static size_t dock_ops_surface_alloc_size(void *ctx, void *surfaceHandle) {
    (void)ctx;
    return surfaceHandle ? IOSurfaceGetAllocSize((IOSurfaceRef)surfaceHandle) : 0;
}

HSUISurfaceWindow *dock_create_surface_window(dock_state_t *dock, uint32_t surface_kind,
                                              int32_t level, int x_px, int y_px, int w_px, int h_px,
                                              double scale, bool is_overlay,
                                              const HSUITheme *theme) {
    double sc = hm_clamp_scale(scale);
    if (w_px <= 0)
        w_px = 1;
    if (h_px <= 0)
        h_px = 1;
    HSUISurfaceWindowDesc desc;
    memset(&desc, 0, sizeof(desc));
    desc.surfaceKind = surface_kind;
    desc.windowLevel = level;
    desc.originXPt = hm_px_to_pt((double)x_px, sc);
    desc.originYPt = hm_px_to_pt((double)y_px, sc);
    desc.widthPt = hm_px_to_pt((double)w_px, sc);
    desc.heightPt = hm_px_to_pt((double)h_px, sc);
    desc.backingScale = sc;
    desc.opaque = false;
    desc.allowBackdropBlur = !is_overlay;
    desc.theme = theme;

    HSUISurfaceWindowOps ops = {
        .ctx = dock,
        .createWindow = dock_ops_create_window,
        .releaseWindow = dock_ops_release_window,
        .setWindowShape = dock_ops_set_window_shape,
        .setWindowLevel = dock_ops_set_window_level,
        .orderWindow = dock_ops_order_window,
        .setWindowSurface = dock_ops_set_window_surface,
        .flushWindow = dock_ops_flush_window,
        .setBackdropMaterial = is_overlay ? NULL : dock_ops_chrome_set_backdrop,
        .setShadowAndRim = is_overlay ? NULL : dock_ops_chrome_set_shadow,
        .createSurface = dock_ops_create_surface,
        .releaseSurface = dock_ops_release_surface,
        .lockSurface = dock_ops_lock_surface,
        .unlockSurface = dock_ops_unlock_surface,
        .getSurfaceAllocSize = dock_ops_surface_alloc_size,
        .beginBackBuffer = NULL,
    };
    return HSUISurfaceWindowCreateWithOps(&desc, &ops);
}

/* ---- Icon Caching (LaunchServices + CoreUI Harmony First-Party Icons) ---- */

static dock_icon_entry_t *dock_load_icon_cache_locked(dock_state_t *dock, const char *app_path) {
    if (!dock || !app_path || app_path[0] == '\0')
        return NULL;
    dock->icon_clock++;
    int empty_slot = -1;
    int lru_slot = 0;
    uint64_t lru_clock = UINT64_MAX;
    for (int i = 0; i < DOCK_ICON_CACHE_SZ; i++) {
        if (dock->icon_cache[i].used && strcmp(dock->icon_cache[i].path, app_path) == 0) {
            dock->icon_cache[i].last_use = dock->icon_clock;
            return &dock->icon_cache[i];
        }
        if (!dock->icon_cache[i].used && empty_slot < 0)
            empty_slot = i;
        if (dock->icon_cache[i].used && dock->icon_cache[i].last_use < lru_clock) {
            lru_clock = dock->icon_cache[i].last_use;
            lru_slot = i;
        }
    }

    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)app_path, (CFIndex)strlen(app_path), true);
    if (!url)
        return NULL;

    LSIconResolveInfo info;
    memset(&info, 0, sizeof(info));
    CGImageRef cgImg = (CGImageRef)LSCopyIconForBundleURLWithInfo(url, 64.0, 2.0, &info);
    CFRelease(url);
    if (!cgImg)
        return NULL;

    int slot = (empty_slot >= 0) ? empty_slot : lru_slot;
    dock_icon_entry_t *e = &dock->icon_cache[slot];
    memset(e, 0, sizeof(*e));

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        cs ? CGBitmapContextCreate(
                 e->pixels, DOCK_ICON_TEX_DIM, DOCK_ICON_TEX_DIM, 8, DOCK_ICON_TEX_DIM * 4, cs,
                 (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little))
           : NULL;
    if (cs)
        CGColorSpaceRelease(cs);
    if (!ctx) {
        CGImageRelease(cgImg);
        return NULL;
    }

    CGContextSetBlendMode(ctx, kCGBlendModeCopy);
    CGContextDrawImage(
        ctx, CGRectMake(0, 0, (CGFloat)DOCK_ICON_TEX_DIM, (CGFloat)DOCK_ICON_TEX_DIM), cgImg);
    CGContextRelease(ctx);
    CGImageRelease(cgImg);

    int non_empty = 0;
    for (int i = 0; i < DOCK_ICON_TEX_DIM * DOCK_ICON_TEX_DIM; i++) {
        if ((e->pixels[i] >> 24) & 0xFFu) {
            non_empty = 1;
            break;
        }
    }
    if (!non_empty)
        return NULL;

    e->used = 1;
    strncpy(e->path, app_path, sizeof(e->path) - 1);
    e->source_kind = (int)info.sourceKind;
    e->last_use = dock->icon_clock;
    return e;
}

dock_icon_entry_t *dock_load_icon_locked(dock_state_t *dock, const char *app_path) {
    if (!dock)
        return NULL;
    pthread_mutex_lock(&dock->icon_cache_lock);
    dock_icon_entry_t *e = dock_load_icon_cache_locked(dock, app_path);
    pthread_mutex_unlock(&dock->icon_cache_lock);
    return e;
}

const char *dock_harmony_icon_id(const char *name, const char *bundle_id) {
    const char *n = name ? name : "";
    const char *b = bundle_id ? bundle_id : "";
    if (strcasestr(n, "Atlas") || strcasestr(n, "Filer") || strcasestr(b, "finder"))
        return "atlas";
    if (strcasestr(n, "Settings") || strcasestr(n, "Preferences") || strcasestr(b, "preferences"))
        return "settings";
    if (strcasestr(n, "Alacritty") || strcasestr(n, "Terminal") || strcasestr(b, "terminal"))
        return "terminal";
    if (strcasestr(n, "Console") || strcasestr(b, "console"))
        return "console";
    if (strcasestr(n, "Beacon") || strcasestr(n, "Browser"))
        return "beacon";
    if (strcasestr(n, "Pulse") || strcasestr(n, "Monitor") || strcasestr(n, "Activity"))
        return "pulse";
    if (strcasestr(n, "Disk"))
        return "disk-utility";
    if (strcasestr(n, "System Information") || strcasestr(b, "systeminformation"))
        return "system-information";
    if (strcasestr(n, "Installer"))
        return "installer";
    return NULL;
}

static dock_harmony_icon_entry_t *dock_load_harmony_icon_locked(const char *app_id,
                                                                uint32_t family) {
    if (!app_id || !app_id[0])
        return NULL;
    int empty = -1;
    for (int i = 0; i < 16; i++) {
        if (g_harmony_icons[i].used && g_harmony_icons[i].family == family &&
            strcmp(g_harmony_icons[i].app_id, app_id) == 0)
            return &g_harmony_icons[i];
        if (!g_harmony_icons[i].used && empty < 0)
            empty = i;
    }

    dock_init_coreui_once();
    if (!p_CUICopyHarmonyAppIcon)
        return NULL;
    CFStringRef cfId =
        CFStringCreateWithCString(kCFAllocatorDefault, app_id, kCFStringEncodingUTF8);
    if (!cfId)
        return NULL;
    CGImageRef img = p_CUICopyHarmonyAppIcon(cfId, (CUIHarmonyThemeFamily)family, 64.0, 2.0);
    CFRelease(cfId);
    if (!img)
        return NULL;

    int dim = DOCK_ICON_TEX_DIM;
    uint32_t *pix = (uint32_t *)calloc((size_t)dim * (size_t)dim, sizeof(uint32_t));
    if (!pix) {
        CGImageRelease(img);
        return NULL;
    }
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        CGBitmapContextCreate(pix, (size_t)dim, (size_t)dim, 8, (size_t)dim * 4, cs,
                              kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    if (ctx) {
        CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)dim, (CGFloat)dim), img);
        CGContextRelease(ctx);
    }
    if (cs)
        CGColorSpaceRelease(cs);
    CGImageRelease(img);

    int slot = (empty >= 0) ? empty : 15;
    if (g_harmony_icons[slot].used && g_harmony_icons[slot].pixels)
        free(g_harmony_icons[slot].pixels);
    g_harmony_icons[slot].used = 1;
    snprintf(g_harmony_icons[slot].app_id, sizeof(g_harmony_icons[slot].app_id), "%s", app_id);
    g_harmony_icons[slot].family = family;
    g_harmony_icons[slot].dim = dim;
    g_harmony_icons[slot].pixels = pix;
    return &g_harmony_icons[slot];
}

dock_squircle_style_t dock_style_for_app(const char *name, const char *bundle_id,
                                         dock_tile_type_t type, bool dark_mode) {
    dock_squircle_style_t st;
    const char *n = name ? name : "";
    const char *b = bundle_id ? bundle_id : "";

    if (type == DOCK_TILE_TRASH) {
        st = (dock_squircle_style_t){176, 184, 198, 112, 120, 134, 255, 255, 255, "trash.fill", 0};
        return st;
    }
    if (type == DOCK_TILE_FOLDER) {
        if (strcasestr(n, "Downloads")) {
            st = (dock_squircle_style_t){
                66, 206, 238, 12, 128, 214, 255, 255, 255, "arrow.down.circle.fill", 0};
            return st;
        }
        if (strcasestr(n, "Applications")) {
            st = (dock_squircle_style_t){
                72, 166, 255, 14, 102, 232, 255, 255, 255, "square.grid.2x2", 0};
            return st;
        }
        st = (dock_squircle_style_t){72, 166, 255, 24, 114, 220, 255, 255, 255, "folder.fill", 0};
        return st;
    }
    if (type == DOCK_TILE_MINIMIZED && (!b[0]) && (!n[0] || strcmp(n, "Window") == 0)) {
        st = (dock_squircle_style_t){126, 138, 158, 72, 82, 100, 255, 255, 255, "display", 0};
        return st;
    }

    if (strcasestr(n, "Atlas") || strcasestr(n, "Filer") || strcasestr(b, "finder")) {
        st = (dock_squircle_style_t){28, 152, 142, 15, 118, 110, 255, 255, 255, "folder.fill", 0};
        return st;
    }
    if (strcasestr(n, "Terminal") || strcasestr(n, "Alacritty") || strcasestr(b, "terminal")) {
        st = (dock_squircle_style_t){54, 60, 74, 22, 25, 32, 238, 242, 248, "terminal", 0};
        return st;
    }
    if (strcasestr(n, "Settings") || strcasestr(n, "Preferences") || strcasestr(b, "preferences")) {
        st = (dock_squircle_style_t){214, 220, 228, 142, 150, 164, 40, 46, 56, "gearshape.fill", 0};
        return st;
    }
    if (strcasestr(n, "Status") || strcasestr(n, "Monitor")) {
        st = (dock_squircle_style_t){
            62, 208, 134, 22, 148, 86, 255, 255, 255, "slider.horizontal.3", 0};
        return st;
    }
    if (strcasestr(n, "Storyboard") || strcasestr(n, "Design")) {
        st = (dock_squircle_style_t){166, 114, 252, 98, 56, 212, 255, 255, 255, "paintbrush", 0};
        return st;
    }

    if (dark_mode) {
        st = (dock_squircle_style_t){126, 136, 154, 64, 72, 86, 246, 250, 255, "app.badge", 1};
    } else {
        st = (dock_squircle_style_t){244, 248, 253, 192, 201, 218, 38, 48, 66, "app.badge", 1};
    }
    return st;
}

void dock_draw_app_icon_canvas(dock_state_t *dock, HSUICanvas *canvas, const HSUITheme *theme,
                               const char *name, const char *bundle_id, const char *app_path,
                               dock_tile_type_t type, HSUIRectPt dst_pt, bool pressed) {
    if (!canvas || !theme)
        return;
    dock_style_layout_metrics_t sm;
    dock_style_for_theme(theme)->layout_metrics(theme, DOCK_ORIENT_BOTTOM, &sm);

    if (type == DOCK_TILE_TRASH) {
        dock_surface_draw_trash_icon(canvas, theme, dst_pt, false, pressed);
        return;
    }
    if (type == DOCK_TILE_FOLDER) {
        /* Inset folder squircle (~8.5% per side) to match standard Harmony app icon optical size. */
        double inset = dst_pt.width * 0.085;
        HSUIRectPt inset_pt = HSUIRectMake(dst_pt.x + inset, dst_pt.y + inset,
                                           fmax(4.0, dst_pt.width - inset * 2.0),
                                           fmax(4.0, dst_pt.height - inset * 2.0));
        dock_squircle_style_t st = dock_style_for_app(name, bundle_id, type, theme->dark);
        dock_surface_draw_squircle_icon(canvas, theme, inset_pt, pressed, &st);
        return;
    }

    const char *hid = dock_harmony_icon_id(name, bundle_id);
    if (hid != NULL && dock != NULL) {
        pthread_mutex_lock(&dock->icon_cache_lock);
        dock_harmony_icon_entry_t *hic =
            dock_load_harmony_icon_locked(hid, (uint32_t)theme->family);
        if (hic && hic->pixels) {
            dock_surface_draw_icon_pixels(canvas, dst_pt, hic->pixels, hic->dim, hic->dim, pressed,
                                          sm.pressed_icon_radius_ratio);
            pthread_mutex_unlock(&dock->icon_cache_lock);
            return;
        }
        pthread_mutex_unlock(&dock->icon_cache_lock);
    }

    if (app_path && app_path[0] && dock != NULL) {
        pthread_mutex_lock(&dock->icon_cache_lock);
        dock_icon_entry_t *ic = dock_load_icon_cache_locked(dock, app_path);
        if (ic != NULL && ic->source_kind >= 1 && ic->source_kind <= 3) {
            dock_surface_draw_icon_pixels(canvas, dst_pt, ic->pixels, DOCK_ICON_TEX_DIM,
                                          DOCK_ICON_TEX_DIM, pressed,
                                          sm.pressed_icon_radius_ratio);
            pthread_mutex_unlock(&dock->icon_cache_lock);
            return;
        }
        pthread_mutex_unlock(&dock->icon_cache_lock);
    }

    dock_squircle_style_t st = dock_style_for_app(name, bundle_id, type, theme->dark);
    dock_surface_draw_squircle_icon(canvas, theme, dst_pt, pressed, &st);
}

void dock_draw_tile_icon_canvas(dock_state_t *dock, HSUICanvas *canvas, const HSUITheme *theme,
                                const dock_tile_t *t, HSUIRectPt dst_pt, bool pressed) {
    if (!t)
        return;
    if (t->type == DOCK_TILE_TRASH) {
        dock_surface_draw_trash_icon(canvas, theme, dst_pt, t->icon_src > 0, pressed);
        return;
    }
    const char *icon_name =
        (t->type == DOCK_TILE_MINIMIZED && t->app_name[0]) ? t->app_name : t->name;
    dock_draw_app_icon_canvas(dock, canvas, theme, icon_name, t->bundle_id, t->app_path, t->type,
                              dst_pt, pressed);
}

/* ---- Main Dock Rendering (Pill Chrome + Dirty-Rect Icon Overlay) ---- */

typedef struct dock_pill_draw_ctx {
    const HSUITheme *theme;
    dock_orientation_t orientation;
} dock_pill_draw_ctx_t;

static void dock_pill_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_pill_draw_ctx_t *ctx = (const dock_pill_draw_ctx_t *)userCtx;
    if (!ctx || !ctx->theme || !canvas || !canvas->pixels)
        return;
    HSUICanvasClear(canvas, HSUIColorFromRGBA8(0, 0, 0, 0));
    double w_pt = (double)canvas->widthPx / canvas->scale;
    double h_pt = (double)canvas->heightPx / canvas->scale;
    dock_style_for_theme(ctx->theme)
        ->draw_background(canvas, ctx->theme, ctx->orientation, HSUIRectMake(0.0, 0.0, w_pt, h_pt));
}

typedef struct dock_overlay_draw_ctx {
    dock_state_t *dock;
    const HSUITheme *theme;
    uint32_t theme_gen;
    const dock_tile_t *tiles;
    const double *bounce_pts;
    int tile_count;
    dock_orientation_t orientation;
    double scale;
    int pill_y;
    int pill_h;
    int sep_gap;
    int tile_gap;
    int tile_step_px;
    int hover_idx;
    int press_idx;
    int drag_active;
    int drag_orig_idx;
    int drag_insert_idx;
    double drag_gap_progress;
    int ext_hover_idx;
} dock_overlay_draw_ctx_t;

static uint64_t dock_tile_visual_hash(const dock_tile_t *t, int hovered, int pressed,
                                      double bounce_pt, uint32_t theme_gen) {
    uint64_t h = 1469598103934665603ULL;
    h = dock_fnv1a_u64(h, (uint64_t)theme_gen);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->type);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->section);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->local_x);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->local_y);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->draw_size);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->is_running);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->is_minimized);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)t->icon_src);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)hovered);
    h = dock_fnv1a_u64(h, (uint64_t)(uint32_t)pressed);
    h = dock_fnv1a_u64(h, (uint64_t)(int64_t)llround(bounce_pt * 10.0));
    for (const char *p = t->name; *p; p++)
        h = dock_fnv1a_u64(h, (unsigned char)*p);
    for (const char *p = t->badge; *p; p++)
        h = dock_fnv1a_u64(h, (unsigned char)*p);
    return h;
}

static void dock_overlay_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_overlay_draw_ctx_t *ctx = (const dock_overlay_draw_ctx_t *)userCtx;
    if (!canvas || !ctx || !ctx->theme)
        return;

    const HSUITheme *theme = ctx->theme;
    const dock_style_ops_t *style = dock_style_for_theme(theme);
    dock_style_layout_metrics_t sm;
    style->layout_metrics(theme, ctx->orientation, &sm);
    double sc = ctx->scale;
    bool vert = (ctx->orientation == DOCK_ORIENT_LEFT || ctx->orientation == DOCK_ORIENT_RIGHT);
    double pill_cross_pt = hm_px_to_pt((double)ctx->pill_y, sc);
    double pill_thick_pt = hm_px_to_pt((double)ctx->pill_h, sc);
    double baseline_pt = pill_cross_pt + pill_thick_pt - sm.render_baseline_inset_pt;
    double min_cross_pt = DOCK_LAYOUT_MIN_TILE_TOP_PT;
    double sep_cross_pt = pill_cross_pt + sm.sep_cross_inset_pt;
    double sep_len_pt = pill_thick_pt - (sm.sep_cross_inset_pt * 2.0 + 2.0);
    if (sep_len_pt < 8.0)
        sep_len_pt = fmax(4.0, pill_thick_pt - 8.0);
    double surf_w_pt = (double)canvas->widthPx / sc;
    bool draw_reflections = (ctx->orientation == DOCK_ORIENT_BOTTOM &&
                             strcmp(theme->styles.dockReflection, "shelf") == 0);

    int prev_group = -1;
    for (int i = 0; i < ctx->tile_count; i++) {
        const dock_tile_t *t = &ctx->tiles[i];
        int grp = (int)t->section;
        double sz_pt = hm_px_to_pt((double)t->draw_size, sc);
        double axis_c_pt = hm_px_to_pt((double)(vert ? t->local_y : t->local_x), sc);
        double axis_t_pt = axis_c_pt - sz_pt * 0.5;

        if (prev_group != -1 && grp != prev_group) {
            double sep_axis_pt =
                axis_t_pt - hm_px_to_pt((double)(ctx->sep_gap + ctx->tile_gap) * 0.5, sc);
            if (vert)
                style->draw_separator(canvas, theme, ctx->orientation, sep_cross_pt, sep_axis_pt,
                                      sep_len_pt);
            else
                style->draw_separator(canvas, theme, ctx->orientation, sep_axis_pt, sep_cross_pt,
                                      sep_len_pt);
        }
        prev_group = grp;

        /* Hide the dragged tile in-place while floating ghost follows cursor;
         * smoothly shift neighboring tiles to open the target insertion gap. */
        if (ctx->drag_active) {
            if (i == ctx->drag_orig_idx)
                continue;
            double shift_px = 0.0;
            if (ctx->drag_orig_idx < ctx->drag_insert_idx && i > ctx->drag_orig_idx &&
                i <= ctx->drag_insert_idx) {
                shift_px = -(double)ctx->tile_step_px * ctx->drag_gap_progress;
            } else if (ctx->drag_orig_idx > ctx->drag_insert_idx && i >= ctx->drag_insert_idx &&
                       i < ctx->drag_orig_idx) {
                shift_px = (double)ctx->tile_step_px * ctx->drag_gap_progress;
            }
            axis_c_pt += hm_px_to_pt(shift_px, sc);
            axis_t_pt = axis_c_pt - sz_pt * 0.5;
        }

        bool hovered = (i == ctx->hover_idx);
        bool pressed = (i == ctx->press_idx || i == ctx->ext_hover_idx);
        double bounce_pt = (ctx->bounce_pts != NULL) ? ctx->bounce_pts[i] : 0.0;

        double hover_lift_pt = hovered ? -2.0 : 0.0;
        double press_shift_pt = pressed ? 2.0 : 0.0;
        double tx_pt = 0.0, ty_pt = 0.0;

        if (ctx->orientation == DOCK_ORIENT_LEFT) {
            /* Grows right from left pill baseline */
            double base_x = pill_cross_pt + sm.render_baseline_inset_pt;
            tx_pt = base_x - press_shift_pt - bounce_pt - hover_lift_pt;
            if (tx_pt + sz_pt > surf_w_pt - 2.0)
                tx_pt = surf_w_pt - 2.0 - sz_pt;
            ty_pt = axis_t_pt;
        } else if (ctx->orientation == DOCK_ORIENT_RIGHT) {
            /* Grows left from right pill baseline */
            tx_pt = baseline_pt - sz_pt + press_shift_pt + bounce_pt + hover_lift_pt;
            if (tx_pt < 2.0)
                tx_pt = 2.0;
            ty_pt = axis_t_pt;
        } else {
            tx_pt = axis_t_pt;
            ty_pt = baseline_pt - sz_pt + press_shift_pt + bounce_pt + hover_lift_pt;
            if (ty_pt < min_cross_pt)
                ty_pt = min_cross_pt;
        }

        HSUIRectPt icon_rect = {tx_pt, ty_pt, sz_pt, sz_pt};

        if (draw_reflections && ctx->dock != NULL && i < DOCK_MAX_TILES) {
            /* Cache each tile's flipped+faded reflection strip once and reuse until
             * the tile icon, size, scale, or theme changes. */
            int rw_px = hm_pt_to_px(sz_pt, sc);
            double max_refl_pt = (pill_cross_pt + pill_thick_pt - 4.5) - (ty_pt + sz_pt);
            double refl_pt = fmin(18.0, fmin(sz_pt * 0.42, max_refl_pt));
            int rh_px = (refl_pt > 0.5) ? hm_pt_to_px(refl_pt, sc) : 0;
            if (rw_px > 0 && rh_px > 0) {
                uint64_t rkey = 1469598103934665603ULL;
                rkey = dock_fnv1a_u64(rkey, (uint64_t)ctx->theme_gen);
                rkey = dock_fnv1a_u64(rkey, (uint64_t)(uint32_t)rw_px);
                rkey = dock_fnv1a_u64(rkey, (uint64_t)(uint32_t)rh_px);
                rkey = dock_fnv1a_u64(rkey, (uint64_t)(uint32_t)t->type);
                rkey = dock_fnv1a_u64(rkey, (uint64_t)(uint32_t)t->icon_src);
                for (const char *p = t->name; *p; p++)
                    rkey = dock_fnv1a_u64(rkey, (unsigned char)*p);
                for (const char *p = t->app_path; *p; p++)
                    rkey = dock_fnv1a_u64(rkey, (unsigned char)*p);

                if (ctx->dock->refl_cache[i].key != rkey ||
                    ctx->dock->refl_cache[i].w_px != rw_px ||
                    ctx->dock->refl_cache[i].h_px != rh_px ||
                    ctx->dock->refl_cache[i].pixels == NULL) {
                    int icon_px = rw_px;
                    int full_h_px = rh_px + hm_pt_to_px(5.0, sc);
                    uint32_t *tmp_icon = (uint32_t *)calloc((size_t)icon_px * (size_t)icon_px, 4u);
                    uint32_t *rf_full =
                        (uint32_t *)calloc((size_t)rw_px * (size_t)full_h_px, 4u);
                    if (tmp_icon && rf_full) {
                        HSUICanvas ic_cv = {
                            .pixels = (uint8_t *)tmp_icon,
                            .widthPx = icon_px,
                            .heightPx = icon_px,
                            .bytesPerRow = (size_t)icon_px * 4u,
                            .scale = sc,
                        };
                        dock_draw_tile_icon_canvas(ctx->dock, &ic_cv, theme, t,
                                                   HSUIRectMake(0.0, 0.0, sz_pt, sz_pt), false);
                        /* Precompute flipped+faded reflection in a single buffer with 5pt bottom
                         * slack so draw_reflection does not clip early; blit only rh_px rows. */
                        HSUICanvas rf_cv = {
                            .pixels = (uint8_t *)rf_full,
                            .widthPx = rw_px,
                            .heightPx = full_h_px,
                            .bytesPerRow = (size_t)rw_px * 4u,
                            .scale = sc,
                        };
                        style->draw_reflection(&rf_cv, theme, ctx->orientation,
                                               HSUIRectMake(0.0, -sz_pt, sz_pt, sz_pt), tmp_icon,
                                               icon_px, icon_px);
                        free(ctx->dock->refl_cache[i].pixels);
                        ctx->dock->refl_cache[i].pixels = rf_full;
                        ctx->dock->refl_cache[i].w_px = rw_px;
                        ctx->dock->refl_cache[i].h_px = rh_px;
                        ctx->dock->refl_cache[i].key = rkey;
                    } else {
                        free(rf_full);
                    }
                    free(tmp_icon);
                }

                if (ctx->dock->refl_cache[i].pixels) {
                    HSUICanvasBlitPremulBGRA(
                        canvas, HSUIRectMake(tx_pt, ty_pt + sz_pt, sz_pt, refl_pt),
                        (const uint8_t *)ctx->dock->refl_cache[i].pixels,
                        ctx->dock->refl_cache[i].w_px, ctx->dock->refl_cache[i].h_px,
                        (size_t)ctx->dock->refl_cache[i].w_px * 4u, 1.0);
                }
            }
        }

        dock_draw_tile_icon_canvas(ctx->dock, canvas, theme, t, icon_rect, pressed);

        if (dock_layout_tile_shows_running_dot(t->type, t->is_running)) {
            if (ctx->orientation == DOCK_ORIENT_LEFT) {
                double dot_x_pt = pill_cross_pt + sm.indicator_edge_inset_pt;
                style->draw_indicator(canvas, theme, ctx->orientation, dot_x_pt, axis_c_pt);
            } else if (ctx->orientation == DOCK_ORIENT_RIGHT) {
                double dot_x_pt = pill_cross_pt + pill_thick_pt - sm.indicator_edge_inset_pt;
                style->draw_indicator(canvas, theme, ctx->orientation, dot_x_pt, axis_c_pt);
            } else {
                double dot_y_pt = pill_cross_pt + pill_thick_pt - sm.indicator_edge_inset_pt;
                style->draw_indicator(canvas, theme, ctx->orientation, axis_c_pt, dot_y_pt);
            }
        }

        if (t->badge[0] != '\0') {
            style->draw_badge(canvas, theme, t->badge, tx_pt + sz_pt, ty_pt);
        }
    }
}

void dock_render(dock_state_t *dock) {
    if (!dock)
        return;

    int order_out_ctx = 0;
    HSUISurfaceWindow *ctx_win_out = NULL;
    dock_tile_t tiles_snap[DOCK_MAX_TILES];
    dock_layout_tile_t ltiles_snap[DOCK_MAX_TILES];
    dock_layout_metrics_t metrics_snap;
    dock_layout_rect_t pill_local_snap;
    int tile_count = 0;
    double sc = 1.0;
    int hover_active = 0, hover_idx = -1, press_idx = -1, ctx_open = 0, stack_open = 0;
    int drag_active = 0, drag_orig_idx = -1, drag_insert_idx = -1, ext_hover_idx = -1;
    double drag_gap_progress = 0.0;
    double bounce_pts[DOCK_MAX_TILES];
    memset(bounce_pts, 0, sizeof(bounce_pts));
    HSUITheme theme_snap;
    uint32_t theme_gen = 0;
    HSUISurfaceWindow *pill_win = NULL;
    HSUISurfaceWindow *icon_win = NULL;
    uint64_t icon_hash = 0;
    bool anim_settled = false;

    pthread_mutex_lock(&dock->lock);
    if (dock->ctx_needs_order_out) {
        order_out_ctx = 1;
        ctx_win_out = dock->ctx_win;
        dock->ctx_needs_order_out = 0;
    }
    if (!dock->icon_win) {
        pthread_mutex_unlock(&dock->lock);
        if (order_out_ctx && ctx_win_out)
            (void)HSUISurfaceWindowHide(ctx_win_out);
        return;
    }

    dock_compute_layout_locked(dock);
    icon_hash = dock_layout_hash_locked(dock);
    dock_emit_layout_log_locked(dock);
    anim_settled = !dock_anim_is_active(&dock->anim);

    sc = hm_clamp_scale(dock->backing_scale);
    metrics_snap = dock->metrics;
    pill_local_snap = dock->pill_local;
    theme_snap = dock->theme;
    theme_gen = dock->theme_gen;
    hover_active = dock->hover_active;
    hover_idx = dock->hover_idx;
    press_idx = dock->press_idx;
    ctx_open = dock->ctx_open;
    stack_open = dock->stack_open;
    drag_active = dock_drag_is_internal(&dock->drag) ? 1 : 0;
    drag_orig_idx = dock->drag.orig_idx;
    drag_insert_idx = dock->drag.insert_idx;
    drag_gap_progress = dock->drag.gap_progress;
    ext_hover_idx = dock_drag_is_external(&dock->drag) ? dock->drag.ext_hover_tile_idx : -1;
    tile_count = dock->tile_count;
    if (tile_count > DOCK_MAX_TILES)
        tile_count = DOCK_MAX_TILES;
    if (tile_count > 0) {
        memcpy(tiles_snap, dock->tiles, (size_t)tile_count * sizeof(dock_tile_t));
        for (int i = 0; i < tile_count; i++) {
            bounce_pts[i] =
                dock_anim_bounce_offset_for(&dock->anim, tiles_snap[i].name, tiles_snap[i].app_path);
            ltiles_snap[i].group = (int)tiles_snap[i].section;
            ltiles_snap[i].base_axis = (metrics_snap.orientation == DOCK_ORIENT_BOTTOM)
                                           ? tiles_snap[i].base_x
                                           : tiles_snap[i].base_y;
            ltiles_snap[i].local_axis = (metrics_snap.orientation == DOCK_ORIENT_BOTTOM)
                                            ? tiles_snap[i].local_x
                                            : tiles_snap[i].local_y;
            ltiles_snap[i].base_x = tiles_snap[i].base_x;
            ltiles_snap[i].local_x = tiles_snap[i].local_x;
            ltiles_snap[i].base_y = tiles_snap[i].base_y;
            ltiles_snap[i].local_y = tiles_snap[i].local_y;
            ltiles_snap[i].draw_size = tiles_snap[i].draw_size;
            ltiles_snap[i].scale = tiles_snap[i].scale;
        }
    }
    pill_win = dock->pill_win;
    icon_win = dock->icon_win;
    pthread_mutex_unlock(&dock->lock);

    /* Write /tmp/dock.ready outside dock->lock, and skip intermediate high-rate
     * hover animation frames so disk I/O never stalls the 60 Hz frame budget. */
    if (anim_settled || !hover_active)
        dock_write_ready_file_snapshot(dock);

    dock_sync_window_bounds(dock);

    if (order_out_ctx && ctx_win_out)
        (void)HSUISurfaceWindowHide(ctx_win_out);
    if (!theme_snap.valid)
        (void)HSUIThemeLoadFallback(&theme_snap, false, false);

    int pill_x = pill_local_snap.x;
    int pill_y = pill_local_snap.y;
    int pill_w = pill_local_snap.w;
    int pill_h = (pill_local_snap.h > 0) ? pill_local_snap.h : metrics_snap.pill_h_px;

    /* 1. Update Dock pill chrome window.
     * Issue #101 fix: verify actual backing surface size and re-apply theme
     * (backdrop corner radius + rounded-rect shadow) AFTER every pill resize
     * commits, so adding/removing apps never leaves square corners or stale shadows. */
    if (pill_win != NULL && pill_w > 0 && pill_h > 0) {
        int abs_px = metrics_snap.dock_x + pill_x;
        int abs_py = metrics_snap.dock_y + pill_y;
        int cur_surf_w = HSUISurfaceWindowGetWidthPx(pill_win);
        int cur_surf_h = HSUISurfaceWindowGetHeightPx(pill_win);
        bool size_changed =
            (pill_w != dock->pill_w || pill_h != dock->pill_h || pill_w != cur_surf_w ||
             pill_h != cur_surf_h || fabs(sc - dock->pill_scale_applied) > 0.01);
        bool frame_changed = (abs_px != dock->pill_x || abs_py != dock->pill_y || size_changed);
        bool theme_changed = (dock->pill_theme_gen != theme_gen);
        bool orient_changed = (dock->pill_orient_applied != metrics_snap.orientation);

        if (frame_changed) {
            if (HSUISurfaceWindowSetFrame(
                    pill_win, hm_px_to_pt((double)abs_px, sc), hm_px_to_pt((double)abs_py, sc),
                    hm_px_to_pt((double)pill_w, sc), hm_px_to_pt((double)pill_h, sc), sc)) {
                dock->pill_x = abs_px;
                dock->pill_y = abs_py;
                dock->pill_w = pill_w;
                dock->pill_h = pill_h;
                dock->pill_scale_applied = sc;
            }
        }
        if (size_changed || theme_changed || orient_changed ||
            !HSUISurfaceWindowIsVisible(pill_win)) {
            dock_pill_draw_ctx_t pctx = {
                .theme = &theme_snap,
                .orientation = metrics_snap.orientation,
            };
            if (HSUISurfaceWindowDraw(pill_win, dock_pill_draw_cb, &pctx)) {
                /* Re-publish corner radius & rounded shadow after resize/theme commit (#101). */
                (void)HSUISurfaceWindowApplyTheme(pill_win, &theme_snap);
                dock->pill_theme_gen = theme_gen;
                dock->pill_orient_applied = metrics_snap.orientation;
            }
            if (!HSUISurfaceWindowIsVisible(pill_win))
                (void)HSUISurfaceWindowShow(pill_win);
        }
    }

    /* 2. Draw Dock icon overlay ONLY when visual state changed, and flush ONLY
     * the changed tile dirty rect to SkyLightServer. */
    bool icon_visible = HSUISurfaceWindowIsVisible(icon_win);
    bool icon_changed = (!icon_visible || icon_hash != dock->last_icon_hash ||
                         tile_count != dock->last_icon_tile_count);

    if (icon_changed) {
        uint64_t new_hashes[DOCK_MAX_TILES];
        dock_layout_rect_t new_rects[DOCK_MAX_TILES];
        dock_layout_rect_t dirty = {0, 0, 0, 0};
        bool can_partial = icon_visible && (dock->last_icon_hash != 0) &&
                           (tile_count == dock->last_icon_tile_count);

        double refl_h_pt = (metrics_snap.orientation == DOCK_ORIENT_BOTTOM &&
                            strcmp(theme_snap.styles.dockReflection, "shelf") == 0)
                               ? 18.0
                               : 0.0;
        for (int i = 0; i < tile_count; i++) {
            double bpt = bounce_pts[i];
            new_hashes[i] = dock_tile_visual_hash(&tiles_snap[i], i == hover_idx, i == press_idx,
                                                  bpt, theme_gen);
            new_rects[i] = dock_layout_tile_visual_rect_with_reflection(
                &metrics_snap, &ltiles_snap[i], i == hover_idx, i == press_idx, bpt,
                tiles_snap[i].badge[0] != '\0', refl_h_pt);
            if (can_partial && new_hashes[i] != dock->last_tile_hashes[i]) {
                dirty = dock_layout_rect_union(dirty, dock->last_tile_rects[i]);
                dirty = dock_layout_rect_union(dirty, new_rects[i]);
            }
        }

        if (can_partial && dirty.w > 0 && dirty.h > 0) {
            /* Expand slightly for separator/AA edges adjacent to changed tiles. */
            dock->pending_flush_rect = dock_layout_rect_expand_clamp(
                dirty, hm_pt_to_px(12.0, sc), metrics_snap.dock_w, metrics_snap.dock_h);
            dock->pending_flush_partial = 1;
        } else {
            dock->pending_flush_rect = (dock_layout_rect_t){0, 0, 0, 0};
            dock->pending_flush_partial = 0;
        }

        dock_overlay_draw_ctx_t octx = {
            .dock = dock,
            .theme = &theme_snap,
            .theme_gen = theme_gen,
            .tiles = tiles_snap,
            .bounce_pts = bounce_pts,
            .tile_count = tile_count,
            .orientation = metrics_snap.orientation,
            .scale = sc,
            .pill_y = metrics_snap.pill_cross_local,
            .pill_h = metrics_snap.pill_thick_px,
            .sep_gap = metrics_snap.sep_gap_px,
            .tile_gap = metrics_snap.tile_gap_px,
            .tile_step_px = metrics_snap.tile_base_px + metrics_snap.tile_gap_px,
            .hover_idx = hover_idx,
            .press_idx = press_idx,
            .drag_active = drag_active,
            .drag_orig_idx = drag_orig_idx,
            .drag_insert_idx = drag_insert_idx,
            .drag_gap_progress = drag_gap_progress,
            .ext_hover_idx = ext_hover_idx,
        };
        (void)HSUISurfaceWindowDraw(icon_win, dock_overlay_draw_cb, &octx);
        dock->pending_flush_partial = 0;

        if (!icon_visible)
            (void)HSUISurfaceWindowShow(icon_win);

        dock->last_icon_hash = icon_hash;
        dock->last_icon_tile_count = tile_count;
        if (tile_count > 0) {
            memcpy(dock->last_tile_hashes, new_hashes, (size_t)tile_count * sizeof(uint64_t));
            memcpy(dock->last_tile_rects, new_rects,
                   (size_t)tile_count * sizeof(dock_layout_rect_t));
        }
    }

    /* 3. Update icon overlay input rect only when it changes. */
    dock_layout_rect_t input_rect;
    dock_layout_compute_input_rect(&metrics_snap, ltiles_snap, tile_count, &pill_local_snap,
                                   hover_active, &input_rect);
    uint32_t icon_wid = HSUISurfaceWindowGetWindowID(icon_win);
    if (dock->cid != 0 && icon_wid != 0 && input_rect.w > 0 && input_rect.h > 0) {
        if (input_rect.x != dock->icon_input_rect_applied.x ||
            input_rect.y != dock->icon_input_rect_applied.y ||
            input_rect.w != dock->icon_input_rect_applied.w ||
            input_rect.h != dock->icon_input_rect_applied.h) {
            CGRect ir = CGRectMake((CGFloat)input_rect.x, (CGFloat)input_rect.y,
                                   (CGFloat)input_rect.w, (CGFloat)input_rect.h);
            if (SLSSetWindowInputRect(dock->cid, (CGSWindowID)icon_wid, ir) == kSLSErrorSuccess) {
                dock->icon_input_rect_applied = input_rect;
            }
        }
    }

    /* 4. Update floating hover tooltip (suppressed while dragging) & drag ghost. */
    if (!drag_active && hover_active && hover_idx >= 0 && hover_idx < tile_count && !ctx_open &&
        !stack_open) {
        const dock_tile_t *ht = &tiles_snap[hover_idx];
        int anchor_axis =
            (metrics_snap.orientation == DOCK_ORIENT_BOTTOM) ? ht->local_x : ht->local_y;
        int top_y = dock_layout_tile_top_local_px(&metrics_snap, ht->draw_size, 1);
        dock_update_tooltip(dock, 1, ht->name, anchor_axis, top_y);
    } else {
        dock_update_tooltip(dock, 0, NULL, 0, 0);
    }

    if (drag_active)
        dock_drag_update_ghost(dock);
    else
        dock_drag_hide_ghost(dock);
}
