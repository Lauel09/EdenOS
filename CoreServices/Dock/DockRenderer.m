/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockInternal.h"

/* ---- CoreUI First-Party Harmony App Icon Binding ---- */

typedef CGImageRef (*fn_CUICopyHarmonyAppIcon)(CFStringRef, CUIHarmonyThemeFamily, CGFloat,
                                               CGFloat);
static fn_CUICopyHarmonyAppIcon p_CUICopyHarmonyAppIcon = NULL;
static int g_coreui_inited = 0;

/* Protects g_icon_cache, g_icon_clock, and g_harmony_icons outside g_lock. */
static pthread_mutex_t g_icon_cache_lock = PTHREAD_MUTEX_INITIALIZER;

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
    dock_surface_fallback_theme(out_theme, 0, CUIHarmonyThemeFamilyModern, 0);
}

void dock_apply_theme_to_state_locked(const HSUITheme *theme) {
    if (!theme || !theme->valid)
        return;
    g_theme = *theme;
    g_dark_mode = theme->dark ? 1 : 0;
    g_harmony_family = (uint32_t)theme->family;
    g_harmony_accent = (uint32_t)theme->accent;
    g_harmony_blur = theme->backdropBlurEnabled ? 1u : 0u;
    g_theme_gen++;
}

void dock_theme_changed_cb(CFNotificationCenterRef center, void *observer, CFStringRef name,
                           const void *object, CFDictionaryRef userInfo) {
    (void)center;
    (void)observer;
    (void)name;
    (void)object;
    (void)userInfo;
    dock_signal_event(DOCK_DIRTY_THEME);
}

/* ---- Dock HSUISurfaceWindow Backend Ops ----
 *
 * Chrome surfaces (pill, tooltip, menu, stack) use g_dock_chrome_ops:
 *   When blur is OFF (default), we set SLBackdropMaterialNone so SkyLight
 *   does not paint an unrounded rectangular backdrop behind our anti-aliased
 *   rounded HarmonyShellUI chrome (CARenderServerCore forces cr=0 at level>=20).
 *   When the user opts in to blur (blurRadiusPx > 0), we forward the real
 *   material + corner radius + blur radius so opt-in blur continues working.
 *
 * Icon overlay window uses g_dock_overlay_ops with NO backdrop material and
 * NO compositor shadow/rim.
 */

static CGSConnectionID dock_ops_cid(void) {
    return (g_cid != 0) ? g_cid : SLSMainConnectionID();
}

static bool dock_ops_create_window(void *ctx, int32_t xPx, int32_t yPx, int32_t wPx, int32_t hPx,
                                   int32_t level, bool opaque, uint32_t *outWid) {
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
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
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
    if (cid != 0 && wid != 0) {
        (void)SLSOrderWindow(cid, (CGSWindowID)wid, kCGSOrderOut, 0);
        (void)SLSReleaseWindow(cid, (CGSWindowID)wid);
    }
}

static bool dock_ops_set_window_shape(void *ctx, uint32_t wid, int32_t xPx, int32_t yPx,
                                      int32_t wPx, int32_t hPx) {
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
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
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
    if (cid == 0 || wid == 0)
        return false;
    return SLSSetWindowLevel(cid, (CGSWindowID)wid, level) == kSLSErrorSuccess;
}

static bool dock_ops_order_window(void *ctx, uint32_t wid, bool visible) {
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
    if (cid == 0 || wid == 0)
        return false;
    return SLSOrderWindow(cid, (CGSWindowID)wid, visible ? kCGSOrderAbove : kCGSOrderOut, 0) ==
           kSLSErrorSuccess;
}

static bool dock_ops_set_window_surface(void *ctx, uint32_t wid, void *surfaceHandle) {
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
    if (cid == 0 || wid == 0 || !surfaceHandle)
        return false;
    return SLSSetWindowSurface(cid, (CGSWindowID)wid, (IOSurfaceRef)surfaceHandle) ==
           kSLSErrorSuccess;
}

static bool dock_ops_flush_window(void *ctx, uint32_t wid, int32_t wPx, int32_t hPx) {
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
    if (cid == 0 || wid == 0 || wPx <= 0 || hPx <= 0)
        return false;
    CGRect flushRect = CGRectMake(0.0, 0.0, (CGFloat)wPx, (CGFloat)hPx);
    return SLSFlushWindow(cid, (CGSWindowID)wid, NULL, flushRect) == kSLSErrorSuccess;
}

static bool dock_ops_chrome_set_backdrop(void *ctx, uint32_t wid, int32_t material,
                                         int32_t appearance, float blurRadiusPx,
                                         float cornerRadiusPx, float tintOpacity) {
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
    if (cid == 0 || wid == 0)
        return false;
    if (blurRadiusPx <= 0.0f) {
        /* Blur OFF: clear the material but keep the published corner radius so
         * SkyLight uses the cached rounded-rect shadow path, not alpha-shape. */
        return SLSWindowSetBackdropMaterial(cid, (CGSWindowID)wid, SLBackdropMaterialNone,
                                            appearance, 0.0f, cornerRadiusPx,
                                            0.0f) == kSLSErrorSuccess;
    }
    return SLSWindowSetBackdropMaterial(cid, (CGSWindowID)wid, material, appearance, blurRadiusPx,
                                        cornerRadiusPx, tintOpacity) == kSLSErrorSuccess;
}

/* Shadow parameters arrive in points from HarmonyShellUI; SkyLight scales them. */
static bool dock_ops_chrome_set_shadow(void *ctx, uint32_t wid, double stdDevPt, double density,
                                       int32_t offsetXPt, int32_t offsetYPt, int32_t flags) {
    (void)ctx;
    CGSConnectionID cid = dock_ops_cid();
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

static const HSUISurfaceWindowOps g_dock_chrome_ops = {
    .ctx = NULL,
    .createWindow = dock_ops_create_window,
    .releaseWindow = dock_ops_release_window,
    .setWindowShape = dock_ops_set_window_shape,
    .setWindowLevel = dock_ops_set_window_level,
    .orderWindow = dock_ops_order_window,
    .setWindowSurface = dock_ops_set_window_surface,
    .flushWindow = dock_ops_flush_window,
    .setBackdropMaterial = dock_ops_chrome_set_backdrop,
    .setShadowAndRim = dock_ops_chrome_set_shadow,
    .createSurface = dock_ops_create_surface,
    .releaseSurface = dock_ops_release_surface,
    .lockSurface = dock_ops_lock_surface,
    .unlockSurface = dock_ops_unlock_surface,
    .getSurfaceAllocSize = dock_ops_surface_alloc_size,
    .beginBackBuffer = NULL,
};

static const HSUISurfaceWindowOps g_dock_overlay_ops = {
    .ctx = NULL,
    .createWindow = dock_ops_create_window,
    .releaseWindow = dock_ops_release_window,
    .setWindowShape = dock_ops_set_window_shape,
    .setWindowLevel = dock_ops_set_window_level,
    .orderWindow = dock_ops_order_window,
    .setWindowSurface = dock_ops_set_window_surface,
    .flushWindow = dock_ops_flush_window,
    .setBackdropMaterial = NULL,
    .setShadowAndRim = NULL,
    .createSurface = dock_ops_create_surface,
    .releaseSurface = dock_ops_release_surface,
    .lockSurface = dock_ops_lock_surface,
    .unlockSurface = dock_ops_unlock_surface,
    .getSurfaceAllocSize = dock_ops_surface_alloc_size,
    .beginBackBuffer = NULL,
};

HSUISurfaceWindow *dock_create_surface_window(uint32_t surface_kind, int32_t level, int x_px,
                                              int y_px, int w_px, int h_px, double scale,
                                              bool is_overlay, const HSUITheme *theme) {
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
    return HSUISurfaceWindowCreateWithOps(&desc,
                                          is_overlay ? &g_dock_overlay_ops : &g_dock_chrome_ops);
}

/* ---- Icon Caching (LaunchServices + CoreUI Harmony First-Party Icons) ---- */

static dock_icon_entry_t *dock_load_icon_cache_locked(const char *app_path) {
    if (!app_path || app_path[0] == '\0')
        return NULL;
    g_icon_clock++;
    int empty_slot = -1;
    int lru_slot = 0;
    uint64_t lru_clock = UINT64_MAX;
    for (int i = 0; i < DOCK_ICON_CACHE_SZ; i++) {
        if (g_icon_cache[i].used && strcmp(g_icon_cache[i].path, app_path) == 0) {
            g_icon_cache[i].last_use = g_icon_clock;
            return &g_icon_cache[i];
        }
        if (!g_icon_cache[i].used && empty_slot < 0)
            empty_slot = i;
        if (g_icon_cache[i].used && g_icon_cache[i].last_use < lru_clock) {
            lru_clock = g_icon_cache[i].last_use;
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
    dock_icon_entry_t *e = &g_icon_cache[slot];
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
    e->last_use = g_icon_clock;
    return e;
}

dock_icon_entry_t *dock_load_icon_locked(const char *app_path) {
    pthread_mutex_lock(&g_icon_cache_lock);
    dock_icon_entry_t *e = dock_load_icon_cache_locked(app_path);
    pthread_mutex_unlock(&g_icon_cache_lock);
    return e;
}

const char *dock_harmony_icon_id(const char *name, const char *bundle_id) {
    const char *n = name ? name : "";
    const char *b = bundle_id ? bundle_id : "";
    if (strcasestr(n, "Atlas") || strcasestr(n, "Filer") || strcasestr(b, "finder"))
        return "atlas";
    if (strcasestr(n, "Settings") || strcasestr(n, "Preferences") || strcasestr(b, "preferences"))
        return "settings";
    if (strcasestr(n, "Alacritty") || strcasestr(n, "Terminal") || strcasestr(n, "Console") ||
        strcasestr(b, "terminal"))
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
                                         dock_tile_kind_t kind, bool dark_mode) {
    dock_squircle_style_t st;
    if (kind == DOCK_TILE_STACK_APPS) {
        st = (dock_squircle_style_t){72, 166, 255, 14, 102, 232, 255, 255, 255, "square.grid.2x2",
                                     0};
        return st;
    }
    if (kind == DOCK_TILE_STACK_DOWNLOADS) {
        st = (dock_squircle_style_t){
            66, 206, 238, 12, 128, 214, 255, 255, 255, "arrow.down.circle.fill", 0};
        return st;
    }
    if (kind == DOCK_TILE_MINIMIZED && (!bundle_id || !bundle_id[0]) &&
        (!name || !name[0] || strcmp(name, "Window") == 0)) {
        st = (dock_squircle_style_t){126, 138, 158, 72, 82, 100, 255, 255, 255, "display", 0};
        return st;
    }

    const char *n = name ? name : "";
    const char *b = bundle_id ? bundle_id : "";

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
    if (strcasestr(n, "Trash")) {
        st = (dock_squircle_style_t){176, 184, 198, 112, 120, 134, 255, 255, 255, "trash.fill", 0};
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

void dock_draw_app_icon_canvas(HSUICanvas *canvas, const HSUITheme *theme, const char *name,
                               const char *bundle_id, const char *app_path, dock_tile_kind_t kind,
                               HSUIRectPt dst_pt, bool pressed) {
    if (!canvas || !theme)
        return;
    bool is_classic = (theme->family == CUIHarmonyThemeFamilyClassic);

    if (kind == DOCK_TILE_STACK_APPS || kind == DOCK_TILE_STACK_DOWNLOADS) {
        dock_squircle_style_t st = dock_style_for_app(name, bundle_id, kind, theme->dark);
        dock_surface_draw_squircle_icon(canvas, theme, dst_pt, pressed, &st);
        return;
    }

    /* 1. EdenOS CoreUI Harmony first-party app icon (Modern vs Classic) — NO grey tile backdrop */
    const char *hid = dock_harmony_icon_id(name, bundle_id);
    if (hid != NULL) {
        pthread_mutex_lock(&g_icon_cache_lock);
        dock_harmony_icon_entry_t *hic =
            dock_load_harmony_icon_locked(hid, (uint32_t)theme->family);
        if (hic && hic->pixels) {
            dock_surface_draw_icon_pixels(canvas, dst_pt, hic->pixels, hic->dim, hic->dim, pressed,
                                          is_classic);
            pthread_mutex_unlock(&g_icon_cache_lock);
            return;
        }
        pthread_mutex_unlock(&g_icon_cache_lock);
    }

    /* 2. Real high-res bundle icon (Assets.car / .icns) — NO grey tile backdrop */
    if (app_path && app_path[0]) {
        pthread_mutex_lock(&g_icon_cache_lock);
        dock_icon_entry_t *ic = dock_load_icon_cache_locked(app_path);
        if (ic != NULL && ic->source_kind >= 1 && ic->source_kind <= 3) {
            dock_surface_draw_icon_pixels(canvas, dst_pt, ic->pixels, DOCK_ICON_TEX_DIM,
                                          DOCK_ICON_TEX_DIM, pressed, is_classic);
            pthread_mutex_unlock(&g_icon_cache_lock);
            return;
        }
        pthread_mutex_unlock(&g_icon_cache_lock);
    }

    /* 3. Squircle + CoreUI vector symbol for generic apps */
    dock_squircle_style_t st = dock_style_for_app(name, bundle_id, kind, theme->dark);
    dock_surface_draw_squircle_icon(canvas, theme, dst_pt, pressed, &st);
}

void dock_draw_tile_icon_canvas(HSUICanvas *canvas, const HSUITheme *theme, const dock_tile_t *t,
                                HSUIRectPt dst_pt, bool pressed) {
    if (!t)
        return;
    const char *icon_name =
        (t->kind == DOCK_TILE_MINIMIZED && t->app_name[0]) ? t->app_name : t->name;
    dock_draw_app_icon_canvas(canvas, theme, icon_name, t->bundle_id, t->app_path, t->kind, dst_pt,
                              pressed);
}

/* ---- Main Dock Rendering (HarmonyShellUI Pill Surface + Icon Overlay) ---- */

typedef struct dock_pill_draw_ctx {
    const HSUITheme *theme;
} dock_pill_draw_ctx_t;

static void dock_pill_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_pill_draw_ctx_t *ctx = (const dock_pill_draw_ctx_t *)userCtx;
    if (!ctx || !ctx->theme)
        return;
    dock_surface_draw_pill(canvas, ctx->theme);
}

typedef struct dock_overlay_draw_ctx {
    const HSUITheme *theme;
    const dock_tile_t *tiles;
    int tile_count;
    double scale;
    int pill_y;
    int pill_h;
    int sep_gap;
    int tile_gap;
    int hover_idx;
    int press_idx;
    int bounce_active;
    int bounce_offset_y;
    const char *bounce_name;
    const char *bounce_path;
} dock_overlay_draw_ctx_t;

static void dock_overlay_draw_cb(HSUICanvas *canvas, void *userCtx) {
    const dock_overlay_draw_ctx_t *ctx = (const dock_overlay_draw_ctx_t *)userCtx;
    if (!canvas || !ctx || !ctx->theme)
        return;

    const HSUITheme *theme = ctx->theme;
    double sc = ctx->scale;
    bool is_classic = (theme->family == CUIHarmonyThemeFamilyClassic);
    double pill_y_pt = hm_px_to_pt((double)ctx->pill_y, sc);
    double pill_h_pt = hm_px_to_pt((double)ctx->pill_h, sc);
    double baseline_y_pt = pill_y_pt + pill_h_pt - (is_classic ? 9.0 : 11.0);
    double min_ty_pt = 28.0;
    double sep_y_pt = pill_y_pt + (is_classic ? 9.0 : 10.0);
    double sep_h_pt = pill_h_pt - 24.0;

    int prev_group = -1;
    for (int i = 0; i < ctx->tile_count; i++) {
        const dock_tile_t *t = &ctx->tiles[i];
        int grp = (t->kind == DOCK_TILE_PINNED) ? 0 : (t->kind == DOCK_TILE_TRANSIENT) ? 1 : 2;
        double sz_pt = hm_px_to_pt((double)t->draw_size, sc);
        double cx_pt = hm_px_to_pt((double)t->local_x, sc);
        double tx_pt = cx_pt - sz_pt * 0.5;

        if (prev_group != -1 && grp != prev_group) {
            double sep_x_pt = tx_pt - hm_px_to_pt((double)(ctx->sep_gap + ctx->tile_gap) * 0.5, sc);
            dock_surface_draw_separator(canvas, theme, sep_x_pt, sep_y_pt, sep_h_pt);
        }
        prev_group = grp;

        bool hovered = (i == ctx->hover_idx);
        bool pressed = (i == ctx->press_idx);
        double bounce_pt = 0.0;
        if (ctx->bounce_active &&
            ((ctx->bounce_path[0] && strcmp(t->app_path, ctx->bounce_path) == 0) ||
             (ctx->bounce_name[0] && strcasecmp(t->name, ctx->bounce_name) == 0))) {
            bounce_pt = (double)ctx->bounce_offset_y;
        }

        double hover_lift_pt = hovered ? -2.0 : 0.0;
        double press_shift_pt = pressed ? 2.0 : 0.0;
        double ty_pt = baseline_y_pt - sz_pt + press_shift_pt + bounce_pt + hover_lift_pt;
        if (ty_pt < min_ty_pt)
            ty_pt = min_ty_pt;

        HSUIRectPt icon_rect = {tx_pt, ty_pt, sz_pt, sz_pt};
        dock_draw_tile_icon_canvas(canvas, theme, t, icon_rect, pressed);

        if (dock_layout_tile_shows_running_dot(t->kind, t->is_running)) {
            double dot_y_pt = pill_y_pt + pill_h_pt - (is_classic ? 4.5 : 5.5);
            dock_surface_draw_running_dot(canvas, theme, cx_pt, dot_y_pt);
        }

        if (t->badge[0] != '\0') {
            dock_surface_draw_badge(canvas, theme, t->badge, tx_pt + sz_pt, ty_pt);
        }
    }
}

void dock_render(void) {
    int order_out_ctx = 0;
    HSUISurfaceWindow *ctx_win_out = NULL;
    dock_tile_t tiles_snap[DOCK_MAX_TILES];
    dock_layout_tile_t ltiles_snap[DOCK_MAX_TILES];
    dock_layout_metrics_t metrics_snap;
    dock_layout_rect_t pill_local_snap;
    int tile_count = 0;
    double sc = 1.0;
    int dock_x = 0, dock_y = 0;
    int pill_h = 0, pill_y = 0, sep_gap = 0, tile_gap = 0;
    int hover_active = 0, hover_idx = -1, press_idx = -1, ctx_open = 0, stack_open = 0;
    int bounce_active = 0, bounce_offset_y = 0;
    char bounce_name[64];
    char bounce_path[256];
    HSUITheme theme_snap;
    uint32_t theme_gen = 0;
    HSUISurfaceWindow *pill_win = NULL;
    HSUISurfaceWindow *icon_win = NULL;

    pthread_mutex_lock(&g_lock);
    if (g_ctx_needs_order_out) {
        order_out_ctx = 1;
        ctx_win_out = g_ctx_win;
        g_ctx_needs_order_out = 0;
    }
    if (!g_icon_win) {
        pthread_mutex_unlock(&g_lock);
        if (order_out_ctx && ctx_win_out)
            (void)HSUISurfaceWindowHide(ctx_win_out);
        return;
    }
    dock_compute_layout_locked();
    g_last_rendered_layout_hash = dock_layout_hash_locked();
    dock_write_ready_file_locked();
    dock_emit_layout_log_locked();

    sc = hm_clamp_scale(g_backing_scale);
    metrics_snap = g_layout_metrics;
    pill_local_snap = g_pill_local_rect;
    dock_x = g_dock_x;
    dock_y = g_dock_y;
    pill_h = g_pill_h_px;
    pill_y = g_pill_y_local;
    sep_gap = g_sep_gap_px;
    tile_gap = g_tile_gap_px;
    theme_snap = g_theme;
    theme_gen = g_theme_gen;
    hover_active = g_hover_active;
    hover_idx = g_hover_idx;
    press_idx = g_press_idx;
    ctx_open = g_ctx_open;
    stack_open = g_stack_open;
    bounce_active = g_bounce_active;
    bounce_offset_y = g_bounce_offset_y;
    memcpy(bounce_name, g_bounce_name, sizeof(bounce_name));
    memcpy(bounce_path, g_bounce_path, sizeof(bounce_path));
    tile_count = g_tile_count;
    if (tile_count > DOCK_MAX_TILES)
        tile_count = DOCK_MAX_TILES;
    if (tile_count > 0) {
        memcpy(tiles_snap, g_tiles, (size_t)tile_count * sizeof(dock_tile_t));
        for (int i = 0; i < tile_count; i++) {
            ltiles_snap[i].group = (tiles_snap[i].kind == DOCK_TILE_PINNED)      ? 0
                                   : (tiles_snap[i].kind == DOCK_TILE_TRANSIENT) ? 1
                                                                                 : 2;
            ltiles_snap[i].base_x = tiles_snap[i].base_x;
            ltiles_snap[i].local_x = tiles_snap[i].local_x;
            ltiles_snap[i].draw_size = tiles_snap[i].draw_size;
            ltiles_snap[i].scale = tiles_snap[i].scale;
        }
    }
    pill_win = g_pill_win;
    icon_win = g_icon_win;
    pthread_mutex_unlock(&g_lock);

    dock_sync_window_bounds();

    if (order_out_ctx && ctx_win_out)
        (void)HSUISurfaceWindowHide(ctx_win_out);
    if (!theme_snap.valid)
        dock_surface_fallback_theme(&theme_snap, 0, CUIHarmonyThemeFamilyModern, 0);

    bool is_classic = (theme_snap.family == CUIHarmonyThemeFamilyClassic);
    int pill_x = pill_local_snap.x;
    int pill_w = pill_local_snap.w;
    if (pill_local_snap.h > 0)
        pill_h = pill_local_snap.h;

    /* 1. Update HarmonyShellUI Dock pill surface (level HM_WIN_LEVEL_DOCK),
     * strictly sized from real tile content. */
    if (pill_win != NULL && pill_w > 0 && pill_h > 0) {
        int abs_px = dock_x + pill_x;
        int abs_py = dock_y + pill_y;
        bool frame_changed = (abs_px != g_pill_x || abs_py != g_pill_y || pill_w != g_pill_w ||
                              pill_h != g_pill_h || fabs(sc - g_pill_scale_applied) > 0.01);
        bool size_changed =
            (pill_w != g_pill_w || pill_h != g_pill_h || fabs(sc - g_pill_scale_applied) > 0.01);
        bool theme_changed = (g_pill_theme_gen != theme_gen);

        if (frame_changed) {
            if (HSUISurfaceWindowSetFrame(
                    pill_win, hm_px_to_pt((double)abs_px, sc), hm_px_to_pt((double)abs_py, sc),
                    hm_px_to_pt((double)pill_w, sc), hm_px_to_pt((double)pill_h, sc), sc)) {
                g_pill_x = abs_px;
                g_pill_y = abs_py;
                g_pill_w = pill_w;
                g_pill_h = pill_h;
                g_pill_scale_applied = sc;
            }
        }
        if (theme_changed) {
            (void)HSUISurfaceWindowApplyTheme(pill_win, &theme_snap);
            g_pill_theme_gen = theme_gen;
        }
        if (size_changed || theme_changed || !HSUISurfaceWindowIsVisible(pill_win)) {
            dock_pill_draw_ctx_t pctx = {.theme = &theme_snap};
            (void)HSUISurfaceWindowDraw(pill_win, dock_pill_draw_cb, &pctx);
            if (!HSUISurfaceWindowIsVisible(pill_win))
                (void)HSUISurfaceWindowShow(pill_win);
        }
    }

    /* 2. Draw Dock icon overlay via HarmonyShellUI HSUISurfaceWindow + HSUICanvas
     * and restrict its input rect so empty space above/beside the pill never takes clicks. */
    dock_overlay_draw_ctx_t octx = {
        .theme = &theme_snap,
        .tiles = tiles_snap,
        .tile_count = tile_count,
        .scale = sc,
        .pill_y = pill_y,
        .pill_h = pill_h,
        .sep_gap = sep_gap,
        .tile_gap = tile_gap,
        .hover_idx = hover_idx,
        .press_idx = press_idx,
        .bounce_active = bounce_active,
        .bounce_offset_y = bounce_offset_y,
        .bounce_name = bounce_name,
        .bounce_path = bounce_path,
    };
    (void)HSUISurfaceWindowDraw(icon_win, dock_overlay_draw_cb, &octx);
    if (!HSUISurfaceWindowIsVisible(icon_win))
        (void)HSUISurfaceWindowShow(icon_win);

    dock_layout_rect_t input_rect;
    dock_layout_compute_input_rect(&metrics_snap, ltiles_snap, tile_count, &pill_local_snap,
                                   hover_active, &input_rect);
    uint32_t icon_wid = HSUISurfaceWindowGetWindowID(icon_win);
    if (g_cid != 0 && icon_wid != 0 && input_rect.w > 0 && input_rect.h > 0) {
        if (input_rect.x != g_icon_input_rect_applied.x ||
            input_rect.y != g_icon_input_rect_applied.y ||
            input_rect.w != g_icon_input_rect_applied.w ||
            input_rect.h != g_icon_input_rect_applied.h) {
            CGRect ir = CGRectMake((CGFloat)input_rect.x, (CGFloat)input_rect.y,
                                   (CGFloat)input_rect.w, (CGFloat)input_rect.h);
            if (SLSSetWindowInputRect(g_cid, (CGSWindowID)icon_wid, ir) == kSLSErrorSuccess) {
                g_icon_input_rect_applied = input_rect;
            }
        }
    }

    /* 3. Update floating tooltip for hovered tile. */
    int tip_show = 0;
    const char *tip_text = NULL;
    int tip_anchor_x = 0;
    int tip_tile_top = pill_y;
    if (hover_idx >= 0 && hover_idx < tile_count && tiles_snap[hover_idx].name[0] != '\0' &&
        !ctx_open && !stack_open) {
        const dock_tile_t *ht = &tiles_snap[hover_idx];
        int ty = dock_layout_tile_top_local_px(&metrics_snap, ht->draw_size, 1);
        tip_show = 1;
        tip_text = ht->name;
        tip_anchor_x = ht->local_x;
        tip_tile_top = ty;
    }
    dock_update_tooltip(tip_show, tip_text, tip_anchor_x, tip_tile_top);
}
