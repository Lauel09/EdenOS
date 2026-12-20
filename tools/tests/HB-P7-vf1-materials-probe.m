/* SPDX-License-Identifier: MPL-2.0
 * HB-P7-vf1-materials-probe.m -- SkyLight-only visual materials probe for
 * Phase 7 P7-VF1: Real Separable Backdrop Blur, Vibrancy, Two-Layer Shadows,
 * 1px Specular Inner Rims & Silky AA Rounded Corners.
 *
 * Links ONLY SkyLight, CoreFoundation, IOSurface, CoreGraphics (ZERO AppKit).
 */
#import <stdio.h>
#import <stdlib.h>
#import <string.h>
#import <stdint.h>
#import <stdbool.h>
#import <math.h>
#import <unistd.h>
#import <signal.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <IOSurface/IOSurfaceRef.h>
#import "SkyLight.h"
#import "CARenderProto.h"

static volatile sig_atomic_t g_stop = 0;
static void on_sig(int sig) { (void)sig; g_stop = 1; }

static IOSurfaceRef create_bgra_surface(int w, int h)
{
    if (w < 16) w = 16;
    if (h < 16) h = 16;
    int32_t iw = w, ih = h, bpe = 4, bpr = w * 4, pfmt = 0x42475241; /* 'BGRA' */

    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 6,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) return NULL;

    CFNumberRef nw    = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &iw);
    CFNumberRef nh    = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &ih);
    CFNumberRef nbpe  = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpe);
    CFNumberRef nbpr  = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &bpr);
    CFNumberRef npfmt = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &pfmt);

    CFDictionarySetValue(dict, kIOSurfaceWidth, nw);
    CFDictionarySetValue(dict, kIOSurfaceHeight, nh);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerElement, nbpe);
    CFDictionarySetValue(dict, kIOSurfaceBytesPerRow, nbpr);
    CFDictionarySetValue(dict, kIOSurfacePixelFormat, npfmt);
    CFDictionarySetValue(dict, kIOSurfaceIsGlobal, kCFBooleanTrue);

    IOSurfaceRef surf = IOSurfaceCreate(dict);
    CFRelease(nw); CFRelease(nh); CFRelease(nbpe); CFRelease(nbpr); CFRelease(npfmt);
    CFRelease(dict);
    return surf;
}

static inline uint32_t pack_premul_bgra(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    if (a == 255)
        return (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    uint32_t pr = ((uint32_t)r * a + 127u) / 255u;
    uint32_t pg = ((uint32_t)g * a + 127u) / 255u;
    uint32_t pb = ((uint32_t)b * a + 127u) / 255u;
    return ((uint32_t)a << 24) | (pr << 16) | (pg << 8) | pb;
}

static inline uint32_t premul_src_over(uint32_t dst, uint32_t src)
{
    uint32_t sa = (src >> 24) & 0xffu;
    if (sa == 0) return dst;
    if (sa >= 255u || (dst >> 24) == 0) return src;
    uint32_t inv = 255u - sa;
    uint32_t sb =  src        & 0xffu;
    uint32_t sg = (src >>  8) & 0xffu;
    uint32_t sr = (src >> 16) & 0xffu;
    uint32_t db =  dst        & 0xffu;
    uint32_t dg = (dst >>  8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t da = (dst >> 24) & 0xffu;
    uint32_t ob = sb + (db * inv + 127u) / 255u;
    uint32_t og = sg + (dg * inv + 127u) / 255u;
    uint32_t or_ = sr + (dr * inv + 127u) / 255u;
    uint32_t oa = sa + (da * inv + 127u) / 255u;
    if (ob > 255u) ob = 255u;
    if (og > 255u) og = 255u;
    if (or_ > 255u) or_ = 255u;
    if (oa > 255u) oa = 255u;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

static void fill_rrect_premul(uint8_t *base, size_t bpr, int sw, int sh,
                              int rx, int ry, int rw, int rh, float cr,
                              uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    int x0 = rx < 0 ? 0 : rx;
    int y0 = ry < 0 ? 0 : ry;
    int x1 = (rx + rw) > sw ? sw : (rx + rw);
    int y1 = (ry + rh) > sh ? sh : (ry + rh);
    float cx = rx + rw * 0.5f;
    float cy = ry + rh * 0.5f;
    float hw = rw * 0.5f;
    float hh = rh * 0.5f;
    if (cr > hw) cr = hw;
    if (cr > hh) cr = hh;
    float inner_w = hw - cr;
    float inner_h = hh - cr;
    uint32_t solid_px = pack_premul_bgra(r, g, b, a);
    for (int y = y0; y < y1; y++) {
        uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
        float qy = fabsf((y + 0.5f) - cy) - inner_h;
        for (int x = x0; x < x1; x++) {
            float qx = fabsf((x + 0.5f) - cx) - inner_w;
            if (qx <= 0.0f && qy <= 0.0f) {
                row[x] = premul_src_over(row[x], solid_px);
                continue;
            }
            float ox = qx > 0.0f ? qx : 0.0f;
            float oy = qy > 0.0f ? qy : 0.0f;
            float d = sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0.0f) - cr;
            float cov = 0.5f - d;
            if (cov <= 0.0f) continue;
            if (cov >= 1.0f) {
                row[x] = premul_src_over(row[x], solid_px);
                continue;
            }
            uint8_t ea = (uint8_t)(cov * (float)a + 0.5f);
            if (ea == 0) continue;
            row[x] = premul_src_over(row[x], pack_premul_bgra(r, g, b, ea));
        }
    }
}

/* Vivid Sequoia-style colorful diagonal aurora gradient + crisp high-frequency
 * geometric test pattern so real backdrop blur is visually unmistakable and
 * quantitatively verifiable. */
static IOSurfaceRef make_wallpaper_surface(int w, int h)
{
    IOSurfaceRef surf = create_bgra_surface(w, h);
    if (!surf) return NULL;
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS) {
        CFRelease(surf);
        return NULL;
    }
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);

    for (int y = 0; y < h; y++) {
        uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
        float ny = (float)y / (float)(h > 1 ? h - 1 : 1);
        float dy1 = (ny - 0.22f);
        float dy1_sq = dy1 * dy1;
        for (int x = 0; x < w; x++) {
            float nx = (float)x / (float)(w > 1 ? w - 1 : 1);
            float diag = 0.55f * nx + 0.45f * ny;

            /* Multi-stop vivid aurora gradient: cobalt -> magenta -> coral -> warm gold */
            float r, g, b;
            if (diag < 0.35f) {
                float t = diag * (1.0f / 0.35f);
                r = 24.0f + t * 145.0f;
                g = 62.0f + t * 18.0f;
                b = 186.0f + t * 48.0f;
            } else if (diag < 0.70f) {
                float t = (diag - 0.35f) * (1.0f / 0.35f);
                r = 169.0f + t * 78.0f;
                g = 80.0f + t * 46.0f;
                b = 234.0f - t * 124.0f;
            } else {
                float t = (diag - 0.70f) * (1.0f / 0.30f);
                r = 247.0f - t * 12.0f;
                g = 126.0f + t * 88.0f;
                b = 110.0f - t * 52.0f;
            }

            /* Glowing cyan-teal radial orb in upper-right (fast rational falloff, zero expf) */
            float dx1 = (nx - 0.78f) * 1.5f;
            float q1 = (dx1 * dx1 + dy1_sq) * 14.0f;
            float orb1 = 1.0f / (1.0f + q1 + 0.5f * q1 * q1);
            r = r * (1.0f - orb1 * 0.65f) + 40.0f * orb1 * 0.65f;
            g = g * (1.0f - orb1 * 0.65f) + 228.0f * orb1 * 0.65f;
            b = b * (1.0f - orb1 * 0.65f) + 235.0f * orb1 * 0.65f;

            /* Crisp high-contrast geometric vertical stripe band (y in [130..440])
             * spanning BOTH unoccluded wallpaper and behind frosted glass windows. */
            if (y >= 130 && y < 440) {
                int stripe = (x / 10) & 1;
                if (stripe) {
                    r = fminf(255.0f, r * 0.62f + 110.0f);
                    g = fminf(255.0f, g * 0.62f + 110.0f);
                    b = fminf(255.0f, b * 0.62f + 110.0f);
                } else {
                    r *= 0.35f;
                    g *= 0.35f;
                    b *= 0.38f;
                }
            }

            /* Crisp bright geometric accent circles & diagonal ribbon */
            float cx = (float)x - (float)w * 0.22f;
            float cy = (float)y - (float)h * 0.68f;
            if (cx * cx + cy * cy < 58.0f * 58.0f) {
                r = 255.0f; g = 214.0f; b = 64.0f;
            }
            float cx2 = (float)x - (float)w * 0.84f;
            float cy2 = (float)y - (float)h * 0.65f;
            if (cx2 * cx2 + cy2 * cy2 < 48.0f * 48.0f) {
                r = 68.0f; g = 232.0f; b = 168.0f;
            }

            /* Dock pill composites directly over the vivid aurora gradient so real
             * frosted translucency, blur, and two-layer shadow are unmistakably visible. */

            uint8_t ru = (uint8_t)(r < 0 ? 0 : (r > 255 ? 255 : r));
            uint8_t gu = (uint8_t)(g < 0 ? 0 : (g > 255 ? 255 : g));
            uint8_t bu = (uint8_t)(b < 0 ? 0 : (b > 255 ? 255 : b));
            row[x] = (255u << 24) | ((uint32_t)ru << 16) | ((uint32_t)gu << 8) | (uint32_t)bu;
        }
    }

    IOSurfaceUnlock(surf, 0, NULL);
    return surf;
}

static IOSurfaceRef make_sidebar_content(int w, int h, int dark)
{
    IOSurfaceRef surf = create_bgra_surface(w, h);
    if (!surf) return NULL;
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS) {
        CFRelease(surf);
        return NULL;
    }
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    memset(base, 0, bpr * (size_t)h);

    /* Subtle translucent right content pane (left 132px stays pure frosted sidebar) */
    int split_x = 132;
    for (int y = 0; y < h; y++) {
        uint32_t *row = (uint32_t *)(base + (size_t)y * bpr);
        row[split_x] = dark ? pack_premul_bgra(255, 255, 255, 28)
                            : pack_premul_bgra(0, 0, 0, 24);
        for (int x = split_x + 1; x < w; x++) {
            row[x] = dark ? pack_premul_bgra(30, 32, 38, 128)
                          : pack_premul_bgra(255, 255, 255, 138);
        }
    }

    /* Sidebar active selection pill + icon dots */
    fill_rrect_premul(base, bpr, w, h, 10, 16, split_x - 20, 28, 7.0f,
                      10, 132, 255, dark ? 210 : 225);
    for (int i = 0; i < 5; i++) {
        int ry = 22 + i * 36;
        uint8_t ir = (i == 0) ? 255 : (dark ? 190 : 70);
        uint8_t ig = (i == 0) ? 255 : (dark ? 200 : 80);
        uint8_t ib = (i == 0) ? 255 : (dark ? 215 : 95);
        fill_rrect_premul(base, bpr, w, h, 20, ry, 14, 14, 4.0f, ir, ig, ib, 220);
        fill_rrect_premul(base, bpr, w, h, 42, ry + 3, 66 - (i % 3) * 10, 8, 4.0f,
                          ir, ig, ib, (i == 0) ? 235 : 140);
    }

    /* Subtle cards on right pane */
    uint8_t cr = dark ? 255 : 30;
    uint8_t cg = dark ? 255 : 36;
    uint8_t cb = dark ? 255 : 48;
    fill_rrect_premul(base, bpr, w, h, split_x + 18, 22, w - split_x - 36, 46, 8.0f,
                      cr, cg, cb, dark ? 26 : 18);
    fill_rrect_premul(base, bpr, w, h, split_x + 18, 82, w - split_x - 36, 46, 8.0f,
                      cr, cg, cb, dark ? 20 : 14);

    IOSurfaceUnlock(surf, 0, NULL);
    return surf;
}

static IOSurfaceRef make_hud_content(int w, int h, int dark)
{
    IOSurfaceRef surf = create_bgra_surface(w, h);
    if (!surf) return NULL;
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS) {
        CFRelease(surf);
        return NULL;
    }
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    memset(base, 0, bpr * (size_t)h);

    /* Minimal translucent HUD glyph bars (leaves >=80% pure frosted glass visible) */
    uint8_t r = dark ? 240 : 28;
    uint8_t g = dark ? 244 : 34;
    uint8_t b = dark ? 252 : 46;
    fill_rrect_premul(base, bpr, w, h, 24, 24, 44, 44, 11.0f, 52, 148, 255, 225);
    fill_rrect_premul(base, bpr, w, h, 82, 32, 130, 10, 5.0f, r, g, b, 190);
    fill_rrect_premul(base, bpr, w, h, 82, 50, 88, 8, 4.0f, r, g, b, 115);

    IOSurfaceUnlock(surf, 0, NULL);
    return surf;
}

static IOSurfaceRef make_dock_content(int w, int h)
{
    IOSurfaceRef surf = create_bgra_surface(w, h);
    if (!surf) return NULL;
    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS) {
        CFRelease(surf);
        return NULL;
    }
    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    memset(base, 0, bpr * (size_t)h);

    static const uint8_t kIcons[7][3] = {
        {  38, 132, 248 }, /* Finder */
        {  48, 192, 238 }, /* Safari */
        {  52, 199,  89 }, /* Messages */
        {  88,  86, 214 }, /* Mail */
        { 255,  69,  96 }, /* Music */
        { 255, 159,  10 }, /* Notes */
        { 142, 142, 147 }  /* Settings */
    };
    int icon_sz = 46;
    int gap = 16;
    int total_w = 7 * icon_sz + 6 * gap;
    int start_x = (w - total_w) / 2;
    int iy = (h - icon_sz) / 2 - 2;

    for (int i = 0; i < 7; i++) {
        int ix = start_x + i * (icon_sz + gap);
        fill_rrect_premul(base, bpr, w, h, ix, iy, icon_sz, icon_sz, 11.0f,
                          kIcons[i][0], kIcons[i][1], kIcons[i][2], 245);
        /* Subtle top gloss on icon */
        fill_rrect_premul(base, bpr, w, h, ix + 4, iy + 3, icon_sz - 8, 12, 6.0f,
                          255, 255, 255, 48);
        /* Running indicator dot under first 3 icons */
        if (i < 3) {
            fill_rrect_premul(base, bpr, w, h, ix + icon_sz / 2 - 2, iy + icon_sz + 4,
                              4, 4, 2.0f, 255, 255, 255, 220);
        }
    }

    IOSurfaceUnlock(surf, 0, NULL);
    return surf;
}

static CGSWindowID create_window(CGSConnectionID cid, int x, int y, int w, int h,
                                 int level, const char *title, IOSurfaceRef surf)
{
    CGRect rect = CGRectMake((CGFloat)x, (CGFloat)y, (CGFloat)w, (CGFloat)h);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != 0 || !rgn)
        return 0;
    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        SLSReleaseRegion(rgn);
        return 0;
    }
    SLSReleaseRegion(rgn);
    SLSSetWindowLevel(cid, wid, level);
    if (title != NULL) {
        CFStringRef cfTitle = CFStringCreateWithCString(kCFAllocatorDefault, title, kCFStringEncodingUTF8);
        if (cfTitle) {
            SLSSetWindowTitle(cid, wid, cfTitle);
            CFRelease(cfTitle);
        }
    }
    if (surf != NULL)
        SLSSetWindowSurface(cid, wid, surf);
    return wid;
}

static int run_self_test(int n_flushes)
{
    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        fprintf(stderr, "VF1_SELF_TEST:FAIL SLSNewConnection\n");
        return 1;
    }

    /* 1. Unknown wid=0 shadow contract preservation */
    int sd = 77, dens = 77, ox = 77, oy = 77, fl = 77;
    int rc_set0 = SLSSetWindowShadowAndRimParameters(cid, 0, 12.0, 0.5, 0, 8, 1);
    int rc_get0 = SLSGetWindowShadowAndRimParameters(cid, 0, &sd, &dens, &ox, &oy, &fl);
    if (rc_set0 != kSLSErrorSuccess || rc_get0 != kSLSErrorFailure || sd != 77) {
        fprintf(stderr, "VF1_SELF_TEST:FAIL unknown_wid_shadow rc_set=%d rc_get=%d sd=%d\n",
                rc_set0, rc_get0, sd);
        return 1;
    }

    /* 2. Backdrop material & shadow/rim round-trip on live window */
    IOSurfaceRef s = make_hud_content(300, 200, 0);
    CGSWindowID wid = create_window(cid, 120, 120, 300, 200, 0, NULL, s);
    if (!wid) {
        fprintf(stderr, "VF1_SELF_TEST:FAIL create_window\n");
        return 1;
    }

    int rc = SLSWindowSetBackdropMaterial(cid, wid, SLBackdropMaterialPopover,
                                          SLBackdropAppearanceDark, 22.0f, 16.0f, 0.55f);
    int32_t mat = -1, app = -1;
    float br = -1.0f, cr = -1.0f, to = -1.0f;
    int rc2 = SLSWindowGetBackdropMaterial(cid, wid, &mat, &app, &br, &cr, &to);
    if (rc != 0 || rc2 != 0 || mat != SLBackdropMaterialPopover ||
        app != SLBackdropAppearanceDark || fabsf(br - 22.0f) > 0.01f ||
        fabsf(cr - 16.0f) > 0.01f || fabsf(to - 0.55f) > 0.01f) {
        fprintf(stderr, "VF1_SELF_TEST:FAIL backdrop_roundtrip rc=%d/%d mat=%d app=%d br=%.2f cr=%.2f to=%.2f\n",
                rc, rc2, mat, app, br, cr, to);
        return 1;
    }

    SLSSetWindowShadowAndRimParameters(cid, wid, 18.0, 1.0, 2, 12, 3);
    int gsd = 0, gdens = 0, gox = 0, goy = 0, gfl = 0;
    int rc3 = SLSGetWindowShadowAndRimParameters(cid, wid, &gsd, &gdens, &gox, &goy, &gfl);
    if (rc3 != 0 || gsd != 18 || gox != 2 || goy != 12 || gfl != 3) {
        fprintf(stderr, "VF1_SELF_TEST:FAIL shadow_roundtrip rc=%d sd=%d ox=%d oy=%d fl=%d\n",
                rc3, gsd, gox, goy, gfl);
        return 1;
    }

    /* 3. Steady-state dirty-rect compositor pacing benchmark */
    SLSOrderWindow(cid, wid, 1, 0);
    if (n_flushes < 1) n_flushes = 1;
    for (int i = 0; i < n_flushes; i++) {
        SLSFlushWindow(cid, wid, NULL, CGRectMake(0, 0, 300, 200));
    }
    uint64_t frames = 0, p99_us = 0, td = 0;
    uint32_t ldr = 0, mdr = 0;
    SLSGetCompositorStats(cid, &frames, &p99_us, &ldr, &mdr, &td);

    /* 4. 2x Retina HiDPI scale toggle & composite verification */
    double orig_scale = 1.0, cur_scale = 0.0;
    SLSGetDisplayBackingScaleFactor(0, &orig_scale);
    if (orig_scale < 1.0) orig_scale = 1.0;
    if (SLSSetDisplayBackingScaleFactor(0, 2.0) == 0) {
        SLSGetDisplayBackingScaleFactor(0, &cur_scale);
        SLSFlushWindow(cid, wid, NULL, CGRectMake(0, 0, 300, 200));
        SLSSetDisplayBackingScaleFactor(0, orig_scale);
        if (fabs(cur_scale - 2.0) > 0.05) {
            fprintf(stderr, "VF1_SELF_TEST:FAIL hidpi_2x cur_scale=%.2f\n", cur_scale);
            SLSReleaseWindow(cid, wid);
            if (s) CFRelease(s);
            return 1;
        }
    }

    SLSReleaseWindow(cid, wid);
    if (s) CFRelease(s);
    printf("\nVF1_SELF_TEST:PASS frames=%llu p99_us=%llu\n",
           (unsigned long long)frames, (unsigned long long)p99_us);
    fflush(stdout);
    return 0;
}

static int run_scene(int dark, int hold_sec, const char *ready_file)
{
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        fprintf(stderr, "VF1_SCENE:FAIL SLSNewConnection\n");
        return 1;
    }

    unsigned int dispW = 1280, dispH = 800;
    float scale = 1.0f;
    uint32_t pseq = 0, dfr = 0;
    if (SLSGetDisplayProperties(0, &dispW, &dispH, &scale, &pseq, &dfr) != 0 ||
        dispW < 640 || dispH < 480) {
        dispW = 1280;
        dispH = 800;
    }

    SLSSetAppearanceMode(cid, dark ? 1 : 0);
    SLSWindowPerformWMAction(cid, 0, CA_WM_ACT_SET_APP_MENU, 0, 0,
                             "Finder|File  Edit  View  Go  Window  Help");

    int32_t app_mode = dark ? SLBackdropAppearanceDark : SLBackdropAppearanceLight;

    /* 0. High-contrast vivid wallpaper window (level -20) */
    IOSurfaceRef s_bg = make_wallpaper_surface((int)dispW, (int)dispH);
    CGSWindowID wid_bg = create_window(cid, 0, 0, (int)dispW, (int)dispH, -20, NULL, s_bg);
    SLSWindowSetBackdropMaterial(cid, wid_bg, SLBackdropMaterialNone, app_mode, 0.0f, 0.0f, -1.0f);
    SLSOrderWindow(cid, wid_bg, 1, 0);

    /* 1. Active titled Sidebar frosted window (12pt corners) */
    IOSurfaceRef s_side = make_sidebar_content(380, 290, dark);
    CGSWindowID wid_side = create_window(cid, 72, 108, 380, 290, 0, "Finder - Sidebar", s_side);
    SLSWindowSetBackdropMaterial(cid, wid_side, SLBackdropMaterialSidebar, app_mode, 20.0f, 12.0f, -1.0f);
    SLSOrderWindow(cid, wid_side, 1, 0);

    /* 2. Inactive titled Popover frosted window (16pt corners) */
    IOSurfaceRef s_pop = make_sidebar_content(360, 250, dark);
    CGSWindowID wid_pop = create_window(cid, 560, 122, 360, 250, 0, "Inspector - Popover", s_pop);
    SLSWindowSetBackdropMaterial(cid, wid_pop, SLBackdropMaterialPopover, app_mode, 24.0f, 16.0f, -1.0f);
    SLSOrderWindow(cid, wid_pop, 1, 0);

    /* 3. Floating HUDWindow overlapping both high-contrast stripes and windows (16pt corners) */
    IOSurfaceRef s_hud = make_hud_content(340, 190, dark);
    CGSWindowID wid_hud = create_window(cid, 330, 290, 340, 190, 3, NULL, s_hud);
    SLSWindowSetBackdropMaterial(cid, wid_hud, SLBackdropMaterialHUDWindow, app_mode, 26.0f, 16.0f, -1.0f);
    SLSOrderWindow(cid, wid_hud, 1, 0);

    /* 4. Floating Dock pill (16pt corners, well clear of bottom system Dock & its shadow) */
    int dock_w = 480, dock_h = 68;
    int dock_x = ((int)dispW - dock_w) / 2;
    int dock_y = (int)dispH - dock_h - 124;
    IOSurfaceRef s_dock = make_dock_content(dock_w, dock_h);
    CGSWindowID wid_dock = create_window(cid, dock_x, dock_y, dock_w, dock_h, 20, NULL, s_dock);
    SLSWindowSetBackdropMaterial(cid, wid_dock, SLBackdropMaterialDock, app_mode, 26.0f, 16.0f, -1.0f);
    SLSOrderWindow(cid, wid_dock, 1, 0);

    /* Focus wid_side last so wid_side renders active (traffic lights + deep shadow)
     * while wid_pop renders inactive (muted traffic lights + subtler shadow). */
    SLSWindowPerformWMAction(cid, wid_side, CA_WM_ACT_FOCUS, 0, 0, NULL);

    /* Flush full screen and wait until compositor actually presents the new frame */
    unsigned int pw2 = 0, ph2 = 0;
    float sc2 = 1.0f;
    uint32_t pseq0 = 0, pseq1 = 0, dfr2 = 0;
    SLSGetDisplayProperties(0, &pw2, &ph2, &sc2, &pseq0, &dfr2);
    SLSFlushWindow(cid, wid_bg, NULL, CGRectMake(0, 0, (CGFloat)dispW, (CGFloat)dispH));
    SLSFlushWindow(cid, wid_dock, NULL, CGRectMake(0, 0, (CGFloat)dock_w, (CGFloat)dock_h));
    for (int wait_i = 0; wait_i < 200; wait_i++) {
        usleep(100000);
        if (SLSGetDisplayProperties(0, &pw2, &ph2, &sc2, &pseq1, &dfr2) == 0 && pseq1 > pseq0)
            break;
    }
    usleep(150000);

    uint64_t frames = 0, p99_us = 0, td = 0;
    uint32_t ldr = 0, mdr = 0;
    SLSGetCompositorStats(cid, &frames, &p99_us, &ldr, &mdr, &td);

    if (ready_file && ready_file[0]) {
        FILE *f = fopen(ready_file, "w");
        if (f) {
            fprintf(f, "mode=%s disp=%ux%u p99_us=%llu\n",
                    dark ? "dark" : "light", dispW, dispH, (unsigned long long)p99_us);
            fclose(f);
        }
    }
    printf("VF1_SCENE_READY:%s disp=%ux%u p99_us=%llu\n",
           dark ? "dark" : "light", dispW, dispH, (unsigned long long)p99_us);
    fflush(stdout);

    int elapsed_ms = 0;
    while (!g_stop && (hold_sec <= 0 || elapsed_ms < hold_sec * 1000)) {
        usleep(50000);
        elapsed_ms += 50;
    }

    SLSReleaseWindow(cid, wid_dock);
    SLSReleaseWindow(cid, wid_hud);
    SLSReleaseWindow(cid, wid_pop);
    SLSReleaseWindow(cid, wid_side);
    SLSReleaseWindow(cid, wid_bg);
    if (s_dock) CFRelease(s_dock);
    if (s_hud)  CFRelease(s_hud);
    if (s_pop)  CFRelease(s_pop);
    if (s_side) CFRelease(s_side);
    if (s_bg)   CFRelease(s_bg);
    return 0;
}

int main(int argc, char **argv)
{
    int self_test = 0;
    int n_flushes = 70;
    int dark = -1;
    int hold_sec = 30;
    const char *ready_file = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) {
            self_test = 1;
        } else if (strcmp(argv[i], "--flushes") == 0 && i + 1 < argc) {
            n_flushes = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--scene") == 0 && i + 1 < argc) {
            i++;
            if (strcmp(argv[i], "dark") == 0) dark = 1;
            else dark = 0;
        } else if (strcmp(argv[i], "--hold") == 0 && i + 1 < argc) {
            hold_sec = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--ready-file") == 0 && i + 1 < argc) {
            ready_file = argv[++i];
        }
    }

    if (self_test)
        return run_self_test(n_flushes);
    if (dark >= 0)
        return run_scene(dark, hold_sec, ready_file);

    fprintf(stderr, "usage: %s --self-test [--flushes N] | --scene light|dark [--hold N] [--ready-file PATH]\n", argv[0]);
    return 2;
}
