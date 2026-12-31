/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockIcons.m -- background-rasterized, zero-copy icon texture cache.
 *
 * Each tile icon is rasterized ONCE at its maximum magnified size (largeSize
 * points x backing scale) into a BGRA IOSurfaceRef and cached.  The renderer
 * assigns that surface directly to CALayer.contents; magnification, bounce
 * and press animations only change position / transform / opacity, so the
 * compositor never uploads a temporary surface per frame.
 *
 * Real artwork comes from CUICopyHarmonyAppIcon (first-party Harmony icons)
 * and LSCopyIconForBundleURL (everything else).  When neither has an image
 * (documents, folders, Trash, minimized windows without an app icon) an
 * original Harmony-styled procedural icon is drawn with CoreGraphics.
 */

#import "DockIcons.h"
#import "DockTexture.h"
#import <CoreUI/CoreUI.h>
#import <CoreUI/CoreUISymbols.h>
#import <CoreUI/HarmonyTheme.h>
#import <CoreServices/LaunchServices/LaunchServices.h>
#import <sys/stat.h>
#import <pthread.h>
#import <math.h>

static CGImageRef dock_ls_copy_icon(NSString *path, double pointSize, double scale) {
    if (path.length == 0) {
        return NULL;
    }
    const char *cpath = [path fileSystemRepresentation];
    if (cpath == NULL || cpath[0] == '\0') {
        return NULL;
    }
    struct stat sb;
    Boolean isDir = (stat(cpath, &sb) == 0 && S_ISDIR(sb.st_mode)) ? true : false;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(
        kCFAllocatorDefault, (const UInt8 *)cpath, (CFIndex)strlen(cpath), isDir);
    if (url == NULL) {
        return NULL;
    }
    CGImageRef img = (CGImageRef)LSCopyIconForBundleURL(url, pointSize, scale);
    CFRelease(url);
    return img;
}

/* ---- Shared theme → accent fallback ------------------------------------- */

static DockColor dock_icon_accent(const DockTheme *theme) {
    if (theme != NULL && theme->accentFill.a > 0.01) {
        return theme->accentFill;
    }
    return DockColorMake(0.06, 0.46, 0.43, 1.0); /* Harmony Teal #0F766E */
}

static DockColor dock_icon_mix(DockColor c, double r, double g, double b, double t) {
    DockColor o;
    o.r = c.r + (r - c.r) * t;
    o.g = c.g + (g - c.g) * t;
    o.b = c.b + (b - c.b) * t;
    o.a = c.a;
    return o;
}

static DockColor dock_icon_scale(DockColor c, double f, double a) {
    DockColor o;
    o.r = fmin(1.0, c.r * f);
    o.g = fmin(1.0, c.g * f);
    o.b = fmin(1.0, c.b * f);
    o.a = a;
    return o;
}

static BOOL dock_icon_is_dark(const DockTheme *theme) {
    return theme != NULL && theme->dark != 0;
}

/* ---- Procedural artwork (drawn in a square pixelSize surface) ----------- */

static void dock_draw_generic_app(CGContextRef ctx, CGFloat S, const DockTheme *theme, int flags) {
    (void)flags;
    DockColor accent = dock_icon_accent(theme);
    DockColor top = dock_icon_scale(dock_icon_mix(accent, 1, 1, 1, 0.22), 1.0, 1.0);
    DockColor bottom = dock_icon_scale(accent, 0.72, 1.0);
    CGRect body = CGRectMake(S * 0.06, S * 0.06, S * 0.88, S * 0.88);
    DockDrawGradientRoundedRect(ctx, body, S * 0.215, top, bottom,
                                DockColorMake(1, 1, 1, 0.30), fmax(1.0, S * 0.014));
    /* Glyph: a small rounded window with three dots. */
    CGFloat gw = S * 0.46, gh = S * 0.40;
    CGRect g = CGRectMake((S - gw) * 0.5, S * 0.28, gw, gh);
    DockDrawGradientRoundedRect(ctx, g, S * 0.075,
                                DockColorMake(1, 1, 1, 0.96), DockColorMake(0.93, 0.96, 1.0, 0.94),
                                DockColorMake(0, 0, 0, 0.08), fmax(1.0, S * 0.008));
    CGFloat barH = gh * 0.24;
    CGContextSaveGState(ctx);
    CGPathRef gpath = CGPathCreateWithRoundedRect(g, S * 0.075, S * 0.075, NULL);
    if (gpath != NULL) {
        CGContextAddPath(ctx, gpath);
        CGContextClip(ctx);
        CGColorRef barColor = CGColorCreateSRGB(accent.r, accent.g, accent.b, 0.92);
        if (barColor != NULL) {
            CGContextSetFillColorWithColor(ctx, barColor);
            CGContextFillRect(ctx, CGRectMake(g.origin.x, CGRectGetMaxY(g) - barH, gw, barH));
            CGColorRelease(barColor);
        }
        CGPathRelease(gpath);
    }
    CGContextRestoreGState(ctx);
    CGFloat dot = S * 0.032;
    for (int i = 0; i < 3; i++) {
        CGRect d = CGRectMake(g.origin.x + S * 0.055 + (CGFloat)i * S * 0.062,
                              CGRectGetMaxY(g) - barH * 0.5 - dot * 0.5, dot, dot);
        DockDrawEllipse(ctx, d, DockColorMake(1, 1, 1, 0.92), DockColorMake(0, 0, 0, 0), 0);
    }
}

static void dock_draw_folder(CGContextRef ctx, CGFloat S, const DockTheme *theme, int flags) {
    (void)flags;
    DockColor accent = dock_icon_accent(theme);
    DockColor top = dock_icon_mix(accent, 0.50, 0.78, 0.96, 0.55);
    DockColor bottom = dock_icon_mix(accent, 0.16, 0.44, 0.78, 0.75);
    /* Back plate + tab. */
    CGRect tab = CGRectMake(S * 0.10, S * 0.62, S * 0.34, S * 0.16);
    DockDrawGradientRoundedRect(ctx, tab, S * 0.055, top, top, DockColorMake(1, 1, 1, 0.20),
                                fmax(1.0, S * 0.012));
    CGRect back = CGRectMake(S * 0.08, S * 0.24, S * 0.84, S * 0.50);
    DockDrawGradientRoundedRect(ctx, back, S * 0.075, top, bottom,
                                DockColorMake(1, 1, 1, 0.26), fmax(1.0, S * 0.013));
    /* Front flap. */
    CGRect front = CGRectMake(S * 0.08, S * 0.15, S * 0.84, S * 0.36);
    DockColor frontTop = dock_icon_scale(dock_icon_mix(accent, 0.72, 0.90, 1.0, 0.70), 1.0, 1.0);
    DockColor frontBottom = dock_icon_mix(accent, 0.24, 0.54, 0.86, 0.72);
    DockDrawGradientRoundedRect(ctx, front, S * 0.075, frontTop, frontBottom,
                                DockColorMake(1, 1, 1, 0.30), fmax(1.0, S * 0.013));
    /* Subtle top highlight band on the flap. */
    CGRect sheen = CGRectMake(S * 0.14, S * 0.44, S * 0.72, S * 0.035);
    DockDrawRoundedRect(ctx, sheen, S * 0.017, DockColorMake(1, 1, 1, 0.16),
                        DockColorMake(0, 0, 0, 0), 0);
}

static void dock_draw_trash(CGContextRef ctx, CGFloat S, const DockTheme *theme, int flags) {
    BOOL full = (flags & DOCK_ICON_FLAG_TRASH_FULL) != 0;
    BOOL dark = dock_icon_is_dark(theme);
    DockColor hi = dark ? DockColorMake(0.78, 0.81, 0.86, 1.0) : DockColorMake(0.90, 0.92, 0.95, 1.0);
    DockColor lo = dark ? DockColorMake(0.44, 0.48, 0.54, 1.0) : DockColorMake(0.62, 0.66, 0.72, 1.0);
    DockColor stroke = dark ? DockColorMake(1, 1, 1, 0.35) : DockColorMake(0.25, 0.29, 0.35, 0.35);

    /* Handle. */
    CGRect handle = CGRectMake(S * 0.39, S * 0.815, S * 0.22, S * 0.075);
    DockDrawGradientRoundedRect(ctx, handle, S * 0.03, hi, lo, stroke, fmax(1.0, S * 0.012));
    /* Lid. */
    CGRect lid = CGRectMake(S * 0.15, S * 0.725, S * 0.70, S * 0.105);
    DockDrawGradientRoundedRect(ctx, lid, S * 0.045, hi, lo, stroke, fmax(1.0, S * 0.012));
    /* Body. */
    CGRect body = CGRectMake(S * 0.215, S * 0.09, S * 0.57, S * 0.625);
    DockDrawGradientRoundedRect(ctx, body, S * 0.10, hi, lo, stroke, fmax(1.0, S * 0.012));

    /* Ribs. */
    DockColor rib = dark ? DockColorMake(0, 0, 0, 0.20) : DockColorMake(0.20, 0.24, 0.30, 0.18);
    for (int i = 0; i < 3; i++) {
        CGRect r = CGRectMake(S * (0.345 + 0.11 * (CGFloat)i), S * 0.20, S * 0.03, S * 0.40);
        DockDrawRoundedRect(ctx, r, S * 0.015, rib, DockColorMake(0, 0, 0, 0), 0);
    }

    if (full) {
        /* Crumpled paper balls peeking out of the top of the can. */
        CGContextSaveGState(ctx);
        CGPathRef bodyPath = CGPathCreateWithRoundedRect(body, S * 0.10, S * 0.10, NULL);
        if (bodyPath != NULL) {
            CGContextAddPath(ctx, bodyPath);
            CGContextClip(ctx);
            CGPathRelease(bodyPath);
        }
        DockColor paper = DockColorMake(0.985, 0.98, 0.955, 1.0);
        DockColor paperShade = DockColorMake(0.86, 0.85, 0.82, 1.0);
        CGRect p1 = CGRectMake(S * 0.27, S * 0.555, S * 0.22, S * 0.22);
        CGRect p2 = CGRectMake(S * 0.46, S * 0.585, S * 0.24, S * 0.24);
        CGRect p3 = CGRectMake(S * 0.37, S * 0.455, S * 0.27, S * 0.27);
        DockDrawEllipse(ctx, p1, paper, paperShade, fmax(1.0, S * 0.012));
        DockDrawEllipse(ctx, p2, paper, paperShade, fmax(1.0, S * 0.012));
        DockDrawEllipse(ctx, p3, paper, paperShade, fmax(1.0, S * 0.012));
        CGContextRestoreGState(ctx);
    }
}

static void dock_draw_file(CGContextRef ctx, CGFloat S, const DockTheme *theme, int flags) {
    DockColor accent = dock_icon_accent(theme);
    if ((flags & DOCK_ICON_FLAG_IS_PACKAGE) != 0) {
        CGRect box = CGRectMake(S * 0.10, S * 0.14, S * 0.80, S * 0.72);
        DockDrawGradientRoundedRect(ctx, box, S * 0.09, DockColorMake(0.93, 0.86, 0.74, 1.0),
                                    DockColorMake(0.78, 0.68, 0.53, 1.0),
                                    DockColorMake(0.35, 0.28, 0.18, 0.45), fmax(1.0, S * 0.014));
        CGRect rib = CGRectMake(S * 0.465, S * 0.14, S * 0.07, S * 0.72);
        DockDrawRoundedRect(ctx, rib, S * 0.02, dock_icon_scale(accent, 1.0, 0.85),
                            DockColorMake(0, 0, 0, 0), 0);
        return;
    }
    CGRect page = CGRectMake(S * 0.20, S * 0.08, S * 0.60, S * 0.84);
    DockDrawGradientRoundedRect(ctx, page, S * 0.07, DockColorMake(0.995, 0.995, 1.0, 1.0),
                                DockColorMake(0.90, 0.92, 0.96, 1.0),
                                DockColorMake(0.30, 0.34, 0.42, 0.40), fmax(1.0, S * 0.012));
    /* Folded corner. */
    CGRect fold = CGRectMake(S * 0.615, S * 0.755, S * 0.185, S * 0.165);
    DockDrawRoundedRect(ctx, fold, S * 0.035, DockColorMake(0.80, 0.84, 0.90, 1.0),
                        DockColorMake(0.30, 0.34, 0.42, 0.30), fmax(1.0, S * 0.008));
    /* Accent text lines. */
    for (int i = 0; i < 4; i++) {
        CGFloat w = (i == 3) ? S * 0.22 : S * 0.38;
        CGRect line = CGRectMake(S * 0.30, S * (0.60 - 0.115 * (CGFloat)i), w, S * 0.045);
        DockDrawRoundedRect(ctx, line, S * 0.022, dock_icon_scale(accent, 1.0, (i == 0) ? 0.85 : 0.45),
                            DockColorMake(0, 0, 0, 0), 0);
    }
}

static void dock_draw_url(CGContextRef ctx, CGFloat S, const DockTheme *theme, int flags) {
    (void)flags;
    dock_draw_file(ctx, S, theme, 0);
    DockColor accent = dock_icon_accent(theme);
    CGFloat r = S * 0.17;
    CGPoint c = CGPointMake(S * 0.50, S * 0.38);
    CGRect circle = CGRectMake(c.x - r, c.y - r, r * 2, r * 2);
    DockDrawEllipse(ctx, circle, DockColorMake(0.99, 0.99, 1.0, 0.95),
                    dock_icon_scale(accent, 0.85, 0.95), fmax(1.0, S * 0.022));
    /* Meridian + equator hints. */
    CGRect inner = CGRectMake(c.x - r * 0.45, c.y - r, r * 0.9, r * 2);
    DockDrawEllipse(ctx, inner, DockColorMake(0, 0, 0, 0), dock_icon_scale(accent, 0.9, 0.75),
                    fmax(1.0, S * 0.016));
    CGRect eq = CGRectMake(c.x - r, c.y - S * 0.012, r * 2, S * 0.024);
    DockDrawRoundedRect(ctx, eq, S * 0.011, dock_icon_scale(accent, 0.9, 0.75),
                        DockColorMake(0, 0, 0, 0), 0);
}

static void dock_draw_window_icon(CGContextRef ctx, CGFloat S, const DockTheme *theme, int flags) {
    (void)flags;
    BOOL dark = dock_icon_is_dark(theme);
    DockColor accent = dock_icon_accent(theme);
    CGRect win = CGRectMake(S * 0.09, S * 0.15, S * 0.82, S * 0.70);
    DockColor bodyTop = dark ? DockColorMake(0.24, 0.26, 0.30, 1.0) : DockColorMake(0.99, 0.99, 1.0, 1.0);
    DockColor bodyBottom = dark ? DockColorMake(0.15, 0.16, 0.19, 1.0) : DockColorMake(0.88, 0.90, 0.94, 1.0);
    DockDrawGradientRoundedRect(ctx, win, S * 0.085, bodyTop, bodyBottom,
                                dock_icon_scale(accent, 0.75, 0.9), fmax(1.0, S * 0.016));
    CGFloat barH = S * 0.13;
    CGContextSaveGState(ctx);
    CGPathRef wp = CGPathCreateWithRoundedRect(win, S * 0.085, S * 0.085, NULL);
    if (wp != NULL) {
        CGContextAddPath(ctx, wp);
        CGContextClip(ctx);
        CGColorRef bar = CGColorCreateSRGB(accent.r, accent.g, accent.b, 0.92);
        if (bar != NULL) {
            CGContextSetFillColorWithColor(ctx, bar);
            CGContextFillRect(ctx, CGRectMake(win.origin.x, CGRectGetMaxY(win) - barH, win.size.width, barH));
            CGColorRelease(bar);
        }
        CGPathRelease(wp);
    }
    CGContextRestoreGState(ctx);
    CGFloat dot = S * 0.045;
    for (int i = 0; i < 3; i++) {
        CGRect d = CGRectMake(win.origin.x + S * 0.065 + (CGFloat)i * S * 0.085,
                              CGRectGetMaxY(win) - barH * 0.5 - dot * 0.5, dot, dot);
        DockDrawEllipse(ctx, d, DockColorMake(1, 1, 1, 0.85), DockColorMake(0, 0, 0, 0), 0);
    }
}

/* ---- Surface wrappers --------------------------------------------------- */

static IOSurfaceRef dock_surface_from_cgimage(CGImageRef image) {
    if (image == NULL) {
        return NULL;
    }
    size_t w = CGImageGetWidth(image);
    size_t h = CGImageGetHeight(image);
    if (w == 0 || h == 0) {
        return NULL;
    }
    IOSurfaceRef surf = DockTextureCreate(w, h);
    if (surf == NULL) {
        return NULL;
    }
    CGContextRef ctx = DockTextureBegin(surf);
    if (ctx == NULL) {
        CFRelease(surf);
        return NULL;
    }
    CGContextSetInterpolationQuality(ctx, kCGInterpolationHigh);
    CGContextDrawImage(ctx, CGRectMake(0.0, 0.0, (CGFloat)w, (CGFloat)h), image);
    DockTextureEnd(surf, ctx);
    return surf;
}

static size_t dock_icon_pixel_size(const DockIconRequest *request) {
    if (request == NULL) {
        return 0;
    }
    double pt = request->pointSize > 0 ? request->pointSize : 64.0;
    double sc = request->scale > 0 ? request->scale : 1.0;
    long px = lround(pt * sc);
    if (px < 8) px = 8;
    if (px > 1024) px = 1024;
    return (size_t)px;
}

typedef void (*dock_art_fn)(CGContextRef ctx, CGFloat S, const DockTheme *theme, int flags);

static IOSurfaceRef dock_create_procedural(size_t px, const DockTheme *theme, dock_art_fn fn, int flags) {
    if (px == 0) {
        return NULL;
    }
    IOSurfaceRef surf = DockTextureCreate(px, px);
    if (surf == NULL) {
        return NULL;
    }
    CGContextRef ctx = DockTextureBegin(surf);
    if (ctx == NULL) {
        CFRelease(surf);
        return NULL;
    }
    if (fn != NULL) {
        fn(ctx, (CGFloat)px, theme, flags);
    }
    DockTextureEnd(surf, ctx);
    return surf;
}

static DockTheme dock_default_theme_snapshot(void) {
    DockTheme t;
    memset(&t, 0, sizeof(t));
    t.valid = 1;
    t.accentFill = DockColorMake(0.06, 0.46, 0.43, 1.0);
    return t;
}

/* ---- Public generators -------------------------------------------------- */

IOSurfaceRef DockIconCreatePlaceholderTexture(const DockTheme *theme, double pixelSize) {
    DockTheme fallback = dock_default_theme_snapshot();
    const DockTheme *t = theme != NULL ? theme : &fallback;
    size_t px = (size_t)lround(pixelSize > 0 ? pixelSize : 64.0);
    if (px < 8) px = 8;
    if (px > 1024) px = 1024;
    IOSurfaceRef surf = DockTextureCreate(px, px);
    if (surf == NULL) {
        return NULL;
    }
    CGContextRef ctx = DockTextureBegin(surf);
    if (ctx == NULL) {
        CFRelease(surf);
        return NULL;
    }
    CGFloat S = (CGFloat)px;
    DockColor accent = dock_icon_accent(t);
    CGRect body = CGRectMake(S * 0.07, S * 0.07, S * 0.86, S * 0.86);
    DockDrawRoundedRect(ctx, body, S * 0.20, dock_icon_scale(accent, 1.0, 0.20),
                        dock_icon_scale(accent, 1.0, 0.55), fmax(1.0, S * 0.02));
    CGRect inner = CGRectMake(S * 0.32, S * 0.32, S * 0.36, S * 0.36);
    DockDrawRoundedRect(ctx, inner, S * 0.08, dock_icon_scale(accent, 1.0, 0.45),
                        DockColorMake(0, 0, 0, 0), 0);
    DockTextureEnd(surf, ctx);
    return surf;
}

IOSurfaceRef DockIconCreateFolderArtTexture(int family, BOOL dark, double pixelSize) {
    DockTheme t = dock_default_theme_snapshot();
    t.family = family;
    t.dark = dark ? 1 : 0;
    size_t px = (size_t)lround(pixelSize > 0 ? pixelSize : 64.0);
    if (px < 8) px = 8;
    if (px > 1024) px = 1024;
    return dock_create_procedural(px, &t, dock_draw_folder, 0);
}

IOSurfaceRef DockIconCreateApplicationTexture(const DockIconRequest *request, const DockTheme *theme) {
    if (request == NULL) {
        return NULL;
    }
    DockTheme fallback = dock_default_theme_snapshot();
    const DockTheme *t = theme != NULL ? theme : &fallback;
    size_t px = dock_icon_pixel_size(request);

    /* 1. First-party Harmony artwork. */
    if (request->harmonyId[0] != '\0') {
        CFStringRef hid = CFStringCreateWithCString(kCFAllocatorDefault, request->harmonyId,
                                                    kCFStringEncodingUTF8);
        CGImageRef img = NULL;
        if (hid != NULL) {
            img = CUICopyHarmonyAppIcon(hid, (CUIHarmonyThemeFamily)request->family,
                                        request->pointSize > 0 ? request->pointSize : 64.0,
                                        request->scale > 0 ? request->scale : 1.0);
            CFRelease(hid);
        }
        if (img != NULL) {
            IOSurfaceRef surf = dock_surface_from_cgimage(img);
            CGImageRelease(img);
            if (surf != NULL) {
                return surf;
            }
        }
    }

    /* 2. LaunchServices bundle icon (app bundle, or any path LS understands). */
    if (request->path[0] != '\0') {
        NSString *path = [NSString stringWithUTF8String:request->path];
        if (path != nil) {
            CGImageRef img = dock_ls_copy_icon(path,
                                               request->pointSize > 0 ? request->pointSize : 64.0,
                                               request->scale > 0 ? request->scale : 1.0);
            if (img != NULL) {
                IOSurfaceRef surf = dock_surface_from_cgimage(img);
                CGImageRelease(img);
                if (surf != NULL) {
                    return surf;
                }
            }
        }
    }

    /* 3. Original Harmony-styled generic application artwork. */
    return dock_create_procedural(px, t, dock_draw_generic_app, 0);
}

IOSurfaceRef DockIconCreateFileTexture(const DockIconRequest *request, const DockTheme *theme) {
    if (request == NULL) {
        return NULL;
    }
    DockTheme fallback = dock_default_theme_snapshot();
    const DockTheme *t = theme != NULL ? theme : &fallback;
    size_t px = dock_icon_pixel_size(request);

    /* A file tile that acts as a running app (bundle id known) may carry the
     * app bundle path: use the application artwork first. */
    if (request->path[0] != '\0' && request->bundleID[0] != '\0') {
        NSString *path = [NSString stringWithUTF8String:request->path];
        if (path != nil) {
            CGImageRef img = dock_ls_copy_icon(path,
                                               request->pointSize > 0 ? request->pointSize : 64.0,
                                               request->scale > 0 ? request->scale : 1.0);
            if (img != NULL) {
                IOSurfaceRef surf = dock_surface_from_cgimage(img);
                CGImageRelease(img);
                if (surf != NULL) {
                    return surf;
                }
            }
        }
    }
    return dock_create_procedural(px, t, dock_draw_file, 0);
}

IOSurfaceRef DockIconCreateTrashTexture(const DockIconRequest *request, const DockTheme *theme) {
    if (request == NULL) {
        return NULL;
    }
    DockTheme fallback = dock_default_theme_snapshot();
    const DockTheme *t = theme != NULL ? theme : &fallback;
    size_t px = dock_icon_pixel_size(request);
    int full = (request->flags & DOCK_ICON_FLAG_TRASH_FULL) ? 1 : 0;
    return dock_create_procedural(px, t, dock_draw_trash, full);
}

IOSurfaceRef DockIconCreateWindowTexture(const DockIconRequest *request, const DockTheme *theme) {
    if (request == NULL) {
        return NULL;
    }
    DockTheme fallback = dock_default_theme_snapshot();
    const DockTheme *t = theme != NULL ? theme : &fallback;
    size_t px = dock_icon_pixel_size(request);

    /* The minimized window's owning app bundle path is passed as `path`: use
     * its app icon when one exists (live window snapshots are a known gap). */
    if (request->path[0] != '\0') {
        NSString *path = [NSString stringWithUTF8String:request->path];
        if (path != nil) {
            CGImageRef img = dock_ls_copy_icon(path,
                                               request->pointSize > 0 ? request->pointSize : 64.0,
                                               request->scale > 0 ? request->scale : 1.0);
            if (img != NULL) {
                IOSurfaceRef surf = dock_surface_from_cgimage(img);
                CGImageRelease(img);
                if (surf != NULL) {
                    return surf;
                }
            }
        }
    }
    return dock_create_procedural(px, t, dock_draw_window_icon, 0);
}

IOSurfaceRef DockIconCreateURLTexture(const DockIconRequest *request, const DockTheme *theme) {
    if (request == NULL) {
        return NULL;
    }
    DockTheme fallback = dock_default_theme_snapshot();
    const DockTheme *t = theme != NULL ? theme : &fallback;
    size_t px = dock_icon_pixel_size(request);
    return dock_create_procedural(px, t, dock_draw_url, 0);
}

/* ---- Cache key ---------------------------------------------------------- */

static void dock_key_append_escaped(NSMutableString *s, const char *text) {
    if (text == NULL) {
        return;
    }
    /* Escape ':' and '%' so keys of different field splits never collide. */
    for (const unsigned char *p = (const unsigned char *)text; *p != '\0'; p++) {
        if (*p == ':' || *p == '%') {
            [s appendFormat:@"%%%02X", (unsigned int)*p];
        } else {
            [s appendFormat:@"%c", (char)*p];
        }
    }
}

NSString *DockIconRequestKey(const DockIconRequest *request) {
    if (request == NULL) {
        return @"";
    }
    NSMutableString *s = [NSMutableString stringWithCapacity:96];
    [s appendFormat:@"%d:%d:%d:%.2f:%.2f:", request->source, request->family, request->flags,
                       request->pointSize, request->scale];
    dock_key_append_escaped(s, request->harmonyId);
    [s appendString:@":"];
    dock_key_append_escaped(s, request->bundleID);
    [s appendString:@":"];
    dock_key_append_escaped(s, request->path);
    return s;
}

/* ---- Cache -------------------------------------------------------------- */

@interface DockIconCache () {
    NSMutableDictionary *_textures;   /* key -> NSValue(IOSurfaceRef) */
    NSMutableSet *_pending;           /* keys being rasterized */
    dispatch_queue_t _queue;
    uint64_t _generation;
}
@end

@implementation DockIconCache

+ (instancetype)sharedCache {
    static DockIconCache *shared = nil;
    if (shared == nil) {
        shared = [[DockIconCache alloc] init];
    }
    return shared;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _textures = [[NSMutableDictionary alloc] init];
        _pending = [[NSMutableSet alloc] init];
        _queue = dispatch_queue_create("org.edenos.dock.icons", DISPATCH_QUEUE_CONCURRENT);
        _generation = 1;
    }
    return self;
}

- (IOSurfaceRef)copyTextureForKey:(NSString *)key
                          request:(const DockIconRequest *)request
                            theme:(const DockTheme *)theme {
    if (key == nil || [key length] == 0 || request == NULL) {
        return NULL;
    }
    NSValue *v = [_textures objectForKey:key];
    if (v != nil) {
        IOSurfaceRef s = (IOSurfaceRef)[v pointerValue];
        if (s != NULL) {
            CFRetain(s);
            return s;
        }
    }
    if ([_pending containsObject:key]) {
        return NULL;
    }
    [_pending addObject:key];

    DockIconRequest reqCopy = *request;
    DockTheme themeCopy;
    if (theme != NULL) {
        themeCopy = *theme;
    } else {
        memset(&themeCopy, 0, sizeof(themeCopy));
        themeCopy.valid = 1;
        themeCopy.accentFill = DockColorMake(0.06, 0.46, 0.43, 1.0);
    }
    uint64_t generation = _generation;
    NSString *keyCopy = [key copy];
    dispatch_async(_queue, ^{
        IOSurfaceRef surf = NULL;
        switch (reqCopy.source) {
        case DOCK_ICON_SOURCE_APPLICATION:
            surf = DockIconCreateApplicationTexture(&reqCopy, &themeCopy);
            break;
        case DOCK_ICON_SOURCE_FOLDER:
            surf = DockIconCreateFolderArtTexture(reqCopy.family, themeCopy.dark != 0,
                                                  reqCopy.pointSize * reqCopy.scale);
            break;
        case DOCK_ICON_SOURCE_TRASH:
            surf = DockIconCreateTrashTexture(&reqCopy, &themeCopy);
            break;
        case DOCK_ICON_SOURCE_MINIMIZED_WINDOW:
            surf = DockIconCreateWindowTexture(&reqCopy, &themeCopy);
            break;
        case DOCK_ICON_SOURCE_URL:
            surf = DockIconCreateURLTexture(&reqCopy, &themeCopy);
            break;
        case DOCK_ICON_SOURCE_FILE:
            surf = DockIconCreateFileTexture(&reqCopy, &themeCopy);
            break;
        default:
            surf = DockIconCreatePlaceholderTexture(&themeCopy, reqCopy.pointSize * reqCopy.scale);
            break;
        }
        dispatch_async(dispatch_get_main_queue(), ^{
            [_pending removeObject:keyCopy];
            if (surf != NULL) {
                if (generation == _generation) {
                    [_textures setObject:[NSValue valueWithPointer:surf] forKey:keyCopy];
                } else {
                    CFRelease(surf);
                }
            }
            if (self.onReady != nil) {
                self.onReady();
            }
        });
    });
    return NULL;
}

- (void)removeAllTextures {
    _generation++;
    for (NSValue *v in [_textures objectEnumerator]) {
        IOSurfaceRef s = (IOSurfaceRef)[v pointerValue];
        if (s != NULL) {
            CFRelease(s);
        }
    }
    [_textures removeAllObjects];
    [_pending removeAllObjects];
}

- (NSUInteger)count {
    return [_textures count];
}

@end
