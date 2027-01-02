/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

#include "HLSCommon.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreUI/HarmonyTheme.h>
#include <eden/HarmonyMetrics.h>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-const-variable"
#endif
#include "../../tools/bootloader/eden_boot_logo.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

/* ---- Pure-C ABI-Compatible Dynamic Binding for CoreGraphics, CoreText & CoreUI ---- */
typedef void *hls_CGColorSpaceRef;
typedef void *hls_CGColorRef;
typedef void *hls_CGContextRef;
typedef void *hls_CGImageRef;
typedef const void *hls_CTFontRef;
typedef const void *hls_CTFontDescriptorRef;
typedef const void *hls_CTLineRef;

typedef struct {
    double x, y, w, h;
} hls_CGRect_t;

typedef struct {
    double a, b, c, d, tx, ty;
} hls_CGAffineTransform_t;

#define HLS_CG_BITMAP_BGRA_PREMUL                                                                  \
    (2u | 0x2000u) /* kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little */
#define HLS_CG_BLEND_MODE_COPY 17

typedef struct hls_gfx_api {
    int inited;
    hls_CGColorSpaceRef (*CGColorSpaceCreateDeviceRGB)(void);
    void (*CGColorSpaceRelease)(hls_CGColorSpaceRef);
    hls_CGColorRef (*CGColorCreate)(hls_CGColorSpaceRef, const double *);
    void (*CGColorRelease)(hls_CGColorRef);
    hls_CGContextRef (*CGBitmapContextCreate)(void *, size_t, size_t, size_t, size_t,
                                              hls_CGColorSpaceRef, uint32_t);
    void (*CGContextRelease)(hls_CGContextRef);
    void (*CGContextSaveGState)(hls_CGContextRef);
    void (*CGContextRestoreGState)(hls_CGContextRef);
    void (*CGContextTranslateCTM)(hls_CGContextRef, double, double);
    void (*CGContextScaleCTM)(hls_CGContextRef, double, double);
    void (*CGContextSetAllowsAntialiasing)(hls_CGContextRef, bool);
    void (*CGContextSetShouldAntialias)(hls_CGContextRef, bool);
    void (*CGContextSetAllowsFontSmoothing)(hls_CGContextRef, bool);
    void (*CGContextSetShouldSmoothFonts)(hls_CGContextRef, bool);
    void (*CGContextSetTextMatrix)(hls_CGContextRef, hls_CGAffineTransform_t);
    void (*CGContextSetTextPosition)(hls_CGContextRef, double, double);
    void (*CGContextSetBlendMode)(hls_CGContextRef, int32_t);
    void (*CGContextDrawImage)(hls_CGContextRef, hls_CGRect_t, hls_CGImageRef);
    size_t (*CGImageGetWidth)(hls_CGImageRef);
    size_t (*CGImageGetHeight)(hls_CGImageRef);
    void (*CGImageRelease)(hls_CGImageRef);
    hls_CTFontDescriptorRef (*CTFontDescriptorCreateWithAttributes)(CFDictionaryRef);
    hls_CTFontRef (*CTFontCreateWithFontDescriptor)(hls_CTFontDescriptorRef, double,
                                                    const hls_CGAffineTransform_t *);
    hls_CTFontRef (*CTFontCreateUIFontForLanguage)(uint32_t, double, CFStringRef);
    double (*CTFontGetCapHeight)(hls_CTFontRef);
    hls_CTLineRef (*CTLineCreateWithAttributedString)(CFAttributedStringRef);
    void (*CTLineDraw)(hls_CTLineRef, hls_CGContextRef);
    double (*CTLineGetTypographicBounds)(hls_CTLineRef, double *, double *, double *);
    CFStringRef kCTFontAttributeName;
    CFStringRef kCTForegroundColorAttributeName;
    CFStringRef kCTFontFamilyNameAttribute;
    CFStringRef kCTFontTraitsAttribute;
    CFStringRef kCTFontWeightTrait;
    CFStringRef kCTFontSymbolicTrait;
    bool (*CUISystemSymbolExists)(CFStringRef);
    hls_CGImageRef (*CUICopyTintedSystemSymbolImage)(CFStringRef, double, double, double, double,
                                                     double, double);
    hls_CGImageRef (*CUICopyHarmonyAppIcon)(CFStringRef, CUIHarmonyThemeFamily, double, double);
} hls_gfx_api_t;

static hls_gfx_api_t g_hls_gfx;

static void *hls_dlsym_any(void *handle, const char *name) {
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (!sym && handle)
        sym = dlsym(handle, name);
    return sym;
}

static CFStringRef hls_dlcfstr_any(void *handle, const char *name) {
    const CFStringRef *ptr = (const CFStringRef *)hls_dlsym_any(handle, name);
    return ptr ? *ptr : NULL;
}

static void hls_gfx_init(void) {
    if (g_hls_gfx.inited)
        return;
    g_hls_gfx.inited = 1;

    void *h_cg = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics",
                        RTLD_LAZY | RTLD_LOCAL);
    void *h_ct =
        dlopen("/System/Library/Frameworks/CoreText.framework/CoreText", RTLD_LAZY | RTLD_LOCAL);
    void *h_cui =
        dlopen("/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI", RTLD_LAZY | RTLD_LOCAL);

    g_hls_gfx.CGColorSpaceCreateDeviceRGB = hls_dlsym_any(h_cg, "CGColorSpaceCreateDeviceRGB");
    g_hls_gfx.CGColorSpaceRelease = hls_dlsym_any(h_cg, "CGColorSpaceRelease");
    g_hls_gfx.CGColorCreate = hls_dlsym_any(h_cg, "CGColorCreate");
    g_hls_gfx.CGColorRelease = hls_dlsym_any(h_cg, "CGColorRelease");
    g_hls_gfx.CGBitmapContextCreate = hls_dlsym_any(h_cg, "CGBitmapContextCreate");
    g_hls_gfx.CGContextRelease = hls_dlsym_any(h_cg, "CGContextRelease");
    g_hls_gfx.CGContextSaveGState = hls_dlsym_any(h_cg, "CGContextSaveGState");
    g_hls_gfx.CGContextRestoreGState = hls_dlsym_any(h_cg, "CGContextRestoreGState");
    g_hls_gfx.CGContextTranslateCTM = hls_dlsym_any(h_cg, "CGContextTranslateCTM");
    g_hls_gfx.CGContextScaleCTM = hls_dlsym_any(h_cg, "CGContextScaleCTM");
    g_hls_gfx.CGContextSetAllowsAntialiasing =
        hls_dlsym_any(h_cg, "CGContextSetAllowsAntialiasing");
    g_hls_gfx.CGContextSetShouldAntialias = hls_dlsym_any(h_cg, "CGContextSetShouldAntialias");
    g_hls_gfx.CGContextSetAllowsFontSmoothing =
        hls_dlsym_any(h_cg, "CGContextSetAllowsFontSmoothing");
    g_hls_gfx.CGContextSetShouldSmoothFonts = hls_dlsym_any(h_cg, "CGContextSetShouldSmoothFonts");
    g_hls_gfx.CGContextSetTextMatrix = hls_dlsym_any(h_cg, "CGContextSetTextMatrix");
    g_hls_gfx.CGContextSetTextPosition = hls_dlsym_any(h_cg, "CGContextSetTextPosition");
    g_hls_gfx.CGContextSetBlendMode = hls_dlsym_any(h_cg, "CGContextSetBlendMode");
    g_hls_gfx.CGContextDrawImage = hls_dlsym_any(h_cg, "CGContextDrawImage");
    g_hls_gfx.CGImageGetWidth = hls_dlsym_any(h_cg, "CGImageGetWidth");
    g_hls_gfx.CGImageGetHeight = hls_dlsym_any(h_cg, "CGImageGetHeight");
    g_hls_gfx.CGImageRelease = hls_dlsym_any(h_cg, "CGImageRelease");

    g_hls_gfx.CTFontDescriptorCreateWithAttributes =
        hls_dlsym_any(h_ct, "CTFontDescriptorCreateWithAttributes");
    g_hls_gfx.CTFontCreateWithFontDescriptor =
        hls_dlsym_any(h_ct, "CTFontCreateWithFontDescriptor");
    g_hls_gfx.CTFontCreateUIFontForLanguage = hls_dlsym_any(h_ct, "CTFontCreateUIFontForLanguage");
    g_hls_gfx.CTFontGetCapHeight = hls_dlsym_any(h_ct, "CTFontGetCapHeight");
    g_hls_gfx.CTLineCreateWithAttributedString =
        hls_dlsym_any(h_ct, "CTLineCreateWithAttributedString");
    g_hls_gfx.CTLineDraw = hls_dlsym_any(h_ct, "CTLineDraw");
    g_hls_gfx.CTLineGetTypographicBounds = hls_dlsym_any(h_ct, "CTLineGetTypographicBounds");
    g_hls_gfx.kCTFontAttributeName = hls_dlcfstr_any(h_ct, "kCTFontAttributeName");
    g_hls_gfx.kCTForegroundColorAttributeName =
        hls_dlcfstr_any(h_ct, "kCTForegroundColorAttributeName");
    g_hls_gfx.kCTFontFamilyNameAttribute = hls_dlcfstr_any(h_ct, "kCTFontFamilyNameAttribute");
    g_hls_gfx.kCTFontTraitsAttribute = hls_dlcfstr_any(h_ct, "kCTFontTraitsAttribute");
    g_hls_gfx.kCTFontWeightTrait = hls_dlcfstr_any(h_ct, "kCTFontWeightTrait");
    g_hls_gfx.kCTFontSymbolicTrait = hls_dlcfstr_any(h_ct, "kCTFontSymbolicTrait");

    g_hls_gfx.CUISystemSymbolExists = hls_dlsym_any(h_cui, "CUISystemSymbolExists");
    g_hls_gfx.CUICopyTintedSystemSymbolImage =
        hls_dlsym_any(h_cui, "CUICopyTintedSystemSymbolImage");
    g_hls_gfx.CUICopyHarmonyAppIcon = hls_dlsym_any(h_cui, "CUICopyHarmonyAppIcon");
}

/* ---- Math & Pixel Blending ---- */

float hls_clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

float hls_lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

float hls_smoothstepf(float e0, float e1, float x) {
    float t = hls_clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline uint32_t hls_blend_premul(uint32_t dst, uint32_t sr, uint32_t sg, uint32_t sb,
                                        uint32_t sa) {
    if (sa == 0u)
        return dst;
    if (sa >= 255u) {
        return (255u << 24) | ((sr & 0xffu) << 16) | ((sg & 0xffu) << 8) | (sb & 0xffu);
    }
    uint32_t da = (dst >> 24) & 0xffu;
    if (da == 0u) {
        return (sa << 24) | (sr << 16) | (sg << 8) | sb;
    }
    uint32_t inv = 255u - sa;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;

    uint32_t ob = sb + (db * inv + 127u) / 255u;
    uint32_t og = sg + (dg * inv + 127u) / 255u;
    uint32_t or_ = sr + (dr * inv + 127u) / 255u;
    uint32_t oa = sa + (da * inv + 127u) / 255u;
    if (ob > 255u)
        ob = 255u;
    if (og > 255u)
        og = 255u;
    if (or_ > 255u)
        or_ = 255u;
    if (oa > 255u)
        oa = 255u;
    return (oa << 24) | (or_ << 16) | (og << 8) | ob;
}

void hls_put_px_premul(uint8_t *base, size_t bpr, int W, int H, int x, int y, uint8_t sr,
                       uint8_t sg, uint8_t sb, uint8_t sa) {
    if (x < 0 || y < 0 || x >= W || y >= H || sa == 0)
        return;
    uint32_t *row = (uint32_t *)(void *)(base + (size_t)y * bpr);
    row[x] = hls_blend_premul(row[x], sr, sg, sb, sa);
}

void hls_put_px(uint8_t *base, size_t bpr, int W, int H, int x, int y, uint8_t r, uint8_t g,
                uint8_t b, uint8_t a) {
    if (x < 0 || y < 0 || x >= W || y >= H || a == 0)
        return;
    uint32_t *row = (uint32_t *)(void *)(base + (size_t)y * bpr);
    if (a == 255) {
        row[x] = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        return;
    }
    uint32_t sr = ((uint32_t)r * a + 127u) / 255u;
    uint32_t sg = ((uint32_t)g * a + 127u) / 255u;
    uint32_t sb = ((uint32_t)b * a + 127u) / 255u;
    row[x] = hls_blend_premul(row[x], sr, sg, sb, a);
}

/* ---- Anti-Aliased SDF Shapes ---- */

void hls_draw_aa_circle_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy, float rad,
                           uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (rad <= 0.0f || a == 0)
        return;
    int x0 = (int)floorf(cx - rad - 1.5f);
    int x1 = (int)ceilf(cx + rad + 1.5f);
    int y0 = (int)floorf(cy - rad - 1.5f);
    int y1 = (int)ceilf(cy + rad + 1.5f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W)
        x1 = W;
    if (y1 > H)
        y1 = H;

    for (int py = y0; py < y1; py++) {
        float dy = ((float)py + 0.5f) - cy;
        for (int px = x0; px < x1; px++) {
            float dx = ((float)px + 0.5f) - cx;
            float d = sqrtf(dx * dx + dy * dy);
            float cov = hls_clampf(rad - d + 0.5f, 0.0f, 1.0f);
            if (cov > 0.0f) {
                hls_put_px(base, bpr, W, H, px, py, r, g, b, (uint8_t)(cov * (float)a + 0.5f));
            }
        }
    }
}

void hls_draw_aa_circle_shadow_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
                                  float rad, float blur, uint8_t max_a) {
    if (rad <= 0.0f || blur <= 0.0f || max_a == 0)
        return;
    float outer = rad + blur;
    int x0 = (int)floorf(cx - outer - 1.0f);
    int x1 = (int)ceilf(cx + outer + 1.0f);
    int y0 = (int)floorf(cy - outer - 1.0f);
    int y1 = (int)ceilf(cy + outer + 1.0f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W)
        x1 = W;
    if (y1 > H)
        y1 = H;

    for (int py = y0; py < y1; py++) {
        float dy = ((float)py + 0.5f) - cy;
        for (int px = x0; px < x1; px++) {
            float dx = ((float)px + 0.5f) - cx;
            float d = sqrtf(dx * dx + dy * dy);
            if (d >= outer)
                continue;
            float t = (d <= rad) ? 1.0f : hls_clampf(1.0f - (d - rad) / blur, 0.0f, 1.0f);
            float falloff = t * t * (3.0f - 2.0f * t);
            uint8_t sa = (uint8_t)(falloff * (float)max_a + 0.5f);
            if (sa > 0)
                hls_put_px(base, bpr, W, H, px, py, 6, 10, 20, sa);
        }
    }
}

void hls_draw_aa_ring_specular_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
                                  float rad, float thick, uint8_t r, uint8_t g, uint8_t b,
                                  uint8_t top_a, uint8_t bot_a) {
    float outer = rad;
    float inner = rad - thick;
    int x0 = (int)floorf(cx - outer - 1.5f);
    int x1 = (int)ceilf(cx + outer + 1.5f);
    int y0 = (int)floorf(cy - outer - 1.5f);
    int y1 = (int)ceilf(cy + outer + 1.5f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W)
        x1 = W;
    if (y1 > H)
        y1 = H;

    for (int py = y0; py < y1; py++) {
        float dy = ((float)py + 0.5f) - cy;
        float ny = hls_clampf((dy / (outer + 0.001f)) * 0.5f + 0.5f, 0.0f, 1.0f);
        float alpha_f = hls_lerpf((float)top_a, (float)bot_a, ny);
        for (int px = x0; px < x1; px++) {
            float dx = ((float)px + 0.5f) - cx;
            float d = sqrtf(dx * dx + dy * dy);
            float cov_out = hls_clampf(outer - d + 0.5f, 0.0f, 1.0f);
            float cov_in = hls_clampf(inner - d + 0.5f, 0.0f, 1.0f);
            float ring = cov_out - cov_in;
            if (ring > 0.0f) {
                hls_put_px(base, bpr, W, H, px, py, r, g, b, (uint8_t)(ring * alpha_f + 0.5f));
            }
        }
    }
}

static float hls_sdf_rounded_rect(float px, float py, float cx, float cy, float hx, float hy,
                                  float rad) {
    float dx = fabsf(px - cx) - hx;
    float dy = fabsf(py - cy) - hy;
    float qx = (dx > 0.0f) ? dx : 0.0f;
    float qy = (dy > 0.0f) ? dy : 0.0f;
    float outside = sqrtf(qx * qx + qy * qy);
    float inside = (dx > dy) ? dx : dy;
    if (inside > 0.0f)
        inside = 0.0f;
    return outside + inside - rad;
}

void hls_draw_aa_rrect_shadow_px(uint8_t *base, size_t bpr, int W, int H, float rx, float ry,
                                 float rw, float rh, float rad, float blur, uint8_t max_a) {
    if (rw <= 0.0f || rh <= 0.0f || blur <= 0.0f || max_a == 0)
        return;
    if (rad * 2.0f > rw)
        rad = rw * 0.5f;
    if (rad * 2.0f > rh)
        rad = rh * 0.5f;
    float cx = rx + rw * 0.5f;
    float cy = ry + rh * 0.5f;
    float hx = rw * 0.5f - rad;
    float hy = rh * 0.5f - rad;
    if (hx < 0.0f)
        hx = 0.0f;
    if (hy < 0.0f)
        hy = 0.0f;

    int x0 = (int)floorf(rx - blur - 1.0f);
    int x1 = (int)ceilf(rx + rw + blur + 1.0f);
    int y0 = (int)floorf(ry - blur - 1.0f);
    int y1 = (int)ceilf(ry + rh + blur + 1.0f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W)
        x1 = W;
    if (y1 > H)
        y1 = H;

    for (int py = y0; py < y1; py++) {
        float fy = (float)py + 0.5f;
        for (int px = x0; px < x1; px++) {
            float fx = (float)px + 0.5f;
            float sdf = hls_sdf_rounded_rect(fx, fy, cx, cy, hx, hy, rad);
            if (sdf >= blur)
                continue;
            float t = (sdf <= 0.0f) ? 1.0f : hls_clampf(1.0f - sdf / blur, 0.0f, 1.0f);
            float falloff = t * t * (3.0f - 2.0f * t);
            uint8_t sa = (uint8_t)(falloff * (float)max_a + 0.5f);
            if (sa > 0)
                hls_put_px(base, bpr, W, H, px, py, 6, 10, 20, sa);
        }
    }
}

void hls_draw_aa_rrect_glass_px(uint8_t *base, size_t bpr, int W, int H, float rx, float ry,
                                float rw, float rh, float rad, float rim_px, uint8_t fr, uint8_t fg,
                                uint8_t fb, uint8_t fa, uint8_t br, uint8_t bg, uint8_t bb,
                                uint8_t top_ba, uint8_t bot_ba) {
    if (rw <= 0.0f || rh <= 0.0f)
        return;
    if (rad * 2.0f > rw)
        rad = rw * 0.5f;
    if (rad * 2.0f > rh)
        rad = rh * 0.5f;
    float cx = rx + rw * 0.5f;
    float cy = ry + rh * 0.5f;
    float hx = rw * 0.5f - rad;
    float hy = rh * 0.5f - rad;
    if (hx < 0.0f)
        hx = 0.0f;
    if (hy < 0.0f)
        hy = 0.0f;

    int x0 = (int)floorf(rx - 1.5f);
    int x1 = (int)ceilf(rx + rw + 1.5f);
    int y0 = (int)floorf(ry - 1.5f);
    int y1 = (int)ceilf(ry + rh + 1.5f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W)
        x1 = W;
    if (y1 > H)
        y1 = H;

    for (int py = y0; py < y1; py++) {
        float fy = (float)py + 0.5f;
        float ny = hls_clampf((fy - ry) / (rh + 0.001f), 0.0f, 1.0f);
        float rim_a = hls_lerpf((float)top_ba, (float)bot_ba, ny);
        float sheen = (1.0f - ny) * 0.14f;
        uint8_t cr =
            (uint8_t)hls_clampf((float)fr + (255.0f - (float)fr) * sheen + 0.5f, 0.0f, 255.0f);
        uint8_t cg =
            (uint8_t)hls_clampf((float)fg + (255.0f - (float)fg) * sheen + 0.5f, 0.0f, 255.0f);
        uint8_t cb =
            (uint8_t)hls_clampf((float)fb + (255.0f - (float)fb) * sheen + 0.5f, 0.0f, 255.0f);

        for (int px = x0; px < x1; px++) {
            float fx = (float)px + 0.5f;
            float sdf = hls_sdf_rounded_rect(fx, fy, cx, cy, hx, hy, rad);
            if (sdf > 0.75f)
                continue;

            float cov = hls_clampf(0.5f - sdf, 0.0f, 1.0f);
            if (fa > 0 && cov > 0.0f) {
                hls_put_px(base, bpr, W, H, px, py, cr, cg, cb, (uint8_t)(cov * (float)fa + 0.5f));
            }
            if ((top_ba > 0 || bot_ba > 0) && sdf > -(rim_px + 0.75f)) {
                float cov_in = hls_clampf(0.5f - (sdf + rim_px), 0.0f, 1.0f);
                float ring = cov - cov_in;
                if (ring > 0.0f) {
                    hls_put_px(base, bpr, W, H, px, py, br, bg, bb, (uint8_t)(ring * rim_a + 0.5f));
                }
            }
        }
    }
}

void hls_draw_aa_rrect_vgrad_px(uint8_t *base, size_t bpr, int W, int H, float rx, float ry,
                                float rw, float rh, float rad, uint8_t tr, uint8_t tg, uint8_t tb,
                                uint8_t br, uint8_t bg, uint8_t bb, uint8_t alpha) {
    if (rw <= 0.0f || rh <= 0.0f || alpha == 0)
        return;
    if (rad * 2.0f > rw)
        rad = rw * 0.5f;
    if (rad * 2.0f > rh)
        rad = rh * 0.5f;
    float cx = rx + rw * 0.5f;
    float cy = ry + rh * 0.5f;
    float hx = rw * 0.5f - rad;
    float hy = rh * 0.5f - rad;
    if (hx < 0.0f)
        hx = 0.0f;
    if (hy < 0.0f)
        hy = 0.0f;

    int x0 = (int)floorf(rx - 1.5f);
    int x1 = (int)ceilf(rx + rw + 1.5f);
    int y0 = (int)floorf(ry - 1.5f);
    int y1 = (int)ceilf(ry + rh + 1.5f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W)
        x1 = W;
    if (y1 > H)
        y1 = H;

    for (int py = y0; py < y1; py++) {
        float fy = (float)py + 0.5f;
        float ny = hls_clampf((fy - ry) / (rh + 0.001f), 0.0f, 1.0f);
        uint8_t cr = (uint8_t)(hls_lerpf((float)tr, (float)br, ny) + 0.5f);
        uint8_t cg = (uint8_t)(hls_lerpf((float)tg, (float)bg, ny) + 0.5f);
        uint8_t cb = (uint8_t)(hls_lerpf((float)tb, (float)bb, ny) + 0.5f);
        for (int px = x0; px < x1; px++) {
            float fx = (float)px + 0.5f;
            float sdf = hls_sdf_rounded_rect(fx, fy, cx, cy, hx, hy, rad);
            float cov = hls_clampf(0.5f - sdf, 0.0f, 1.0f);
            if (cov > 0.0f) {
                hls_put_px(base, bpr, W, H, px, py, cr, cg, cb,
                           (uint8_t)(cov * (float)alpha + 0.5f));
            }
        }
    }
}

void hls_draw_aa_circle_vgrad_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
                                 float rad, uint8_t tr, uint8_t tg, uint8_t tb, uint8_t br,
                                 uint8_t bg, uint8_t bb, uint8_t alpha) {
    if (rad <= 0.0f || alpha == 0)
        return;
    int x0 = (int)floorf(cx - rad - 1.5f);
    int x1 = (int)ceilf(cx + rad + 1.5f);
    int y0 = (int)floorf(cy - rad - 1.5f);
    int y1 = (int)ceilf(cy + rad + 1.5f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W)
        x1 = W;
    if (y1 > H)
        y1 = H;

    for (int py = y0; py < y1; py++) {
        float dy = ((float)py + 0.5f) - cy;
        float ny = hls_clampf((dy / (rad + 0.001f)) * 0.5f + 0.5f, 0.0f, 1.0f);
        uint8_t cr = (uint8_t)(hls_lerpf((float)tr, (float)br, ny) + 0.5f);
        uint8_t cg = (uint8_t)(hls_lerpf((float)tg, (float)bg, ny) + 0.5f);
        uint8_t cb = (uint8_t)(hls_lerpf((float)tb, (float)bb, ny) + 0.5f);
        for (int px = x0; px < x1; px++) {
            float dx = ((float)px + 0.5f) - cx;
            float d = sqrtf(dx * dx + dy * dy);
            float cov = hls_clampf(rad - d + 0.5f, 0.0f, 1.0f);
            if (cov > 0.0f) {
                hls_put_px(base, bpr, W, H, px, py, cr, cg, cb,
                           (uint8_t)(cov * (float)alpha + 0.5f));
            }
        }
    }
}

void hls_blit_static_region(const hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr,
                            int surf_w_px, int surf_h_px, int disp_w, int disp_h, int rx0, int ry0,
                            int rx1, int ry1) {
    if (!ctx || !ctx->static_buf || !surf_base)
        return;
    int s = ctx->scale;
    if (rx0 < 0)
        rx0 = 0;
    if (ry0 < 0)
        ry0 = 0;
    if (rx1 > disp_w)
        rx1 = disp_w;
    if (ry1 > disp_h)
        ry1 = disp_h;
    if (rx1 <= rx0 || ry1 <= ry0)
        return;

    int px0 = rx0 * s;
    int py0 = ry0 * s;
    int px1 = rx1 * s;
    int py1 = ry1 * s;
    if (px1 > surf_w_px)
        px1 = surf_w_px;
    if (py1 > surf_h_px)
        py1 = surf_h_px;
    if (px1 <= px0 || py1 <= py0)
        return;

    size_t row_bytes = (size_t)(px1 - px0) * 4;
    for (int py = py0; py < py1; py++) {
        memcpy(surf_base + (size_t)py * surf_bpr + (size_t)px0 * 4,
               &ctx->static_buf[(size_t)py * (size_t)ctx->surf_w + (size_t)px0], row_bytes);
    }
}

/* ---- Atmospheric Twilight Mountain Horizon Wallpaper Fallback ---- */

static inline float hls_wp_hash_dither(uint32_t x, uint32_t y) {
    uint32_t h1 = (x * 374761393u + y * 668265263u) ^ 0x5bf03635u;
    h1 = (h1 ^ (h1 >> 13)) * 1274126177u;
    uint32_t h2 = (h1 ^ (h1 >> 16));
    float u1 = (float)(h2 & 0xFFu) * (1.0f / 255.0f);
    float u2 = (float)((h2 >> 8) & 0xFFu) * (1.0f / 255.0f);
    return (u1 + u2 - 1.0f) * 0.75f;
}

static float hls_wp_ridge_fbm(float tx, float phase, float f1, float f2, float f3, float f4) {
    float s1 = sinf(tx * f1 + phase);
    float s2 = sinf(tx * f2 + phase * 1.73f + 0.8f);
    float s3 = sinf(tx * f3 + phase * 2.41f + 1.9f);
    float s4 = sinf(tx * f4 + phase * 3.17f + 0.4f);
    return 0.50f * s1 + 0.27f * s2 + 0.14f * (1.0f - fabsf(s3)) + 0.09f * s4;
}

static void hls_bake_twilight_wallpaper_impl(uint32_t *dst_bgra, uint32_t w, uint32_t h,
                                             int apply_lock_scrim) {
    if (!dst_bgra || w == 0 || h == 0)
        return;

    size_t col_cnt = (size_t)w;
    float *r0 = (float *)malloc(col_cnt * sizeof(float));
    float *r1 = (float *)malloc(col_cnt * sizeof(float));
    float *r2 = (float *)malloc(col_cnt * sizeof(float));
    float *r3 = (float *)malloc(col_cnt * sizeof(float));
    float *glow_x = (float *)malloc(col_cnt * sizeof(float));
    float *vig_x = (float *)malloc(col_cnt * sizeof(float));
    float *sin_x7 = (float *)malloc(col_cnt * sizeof(float));
    float *cos_x7 = (float *)malloc(col_cnt * sizeof(float));
    float *sin_x13 = (float *)malloc(col_cnt * sizeof(float));
    float *cos_x13 = (float *)malloc(col_cnt * sizeof(float));
    float *scrim_vx2 = (float *)malloc(col_cnt * sizeof(float));
    if (!r0 || !r1 || !r2 || !r3 || !glow_x || !vig_x || !sin_x7 || !cos_x7 || !sin_x13 ||
        !cos_x13 || !scrim_vx2) {
        free(r0);
        free(r1);
        free(r2);
        free(r3);
        free(glow_x);
        free(vig_x);
        free(sin_x7);
        free(cos_x7);
        free(sin_x13);
        free(cos_x13);
        free(scrim_vx2);
        return;
    }

    float inv_w = (w > 1) ? (1.0f / (float)(w - 1)) : 0.0f;
    float inv_h = (h > 1) ? (1.0f / (float)(h - 1)) : 0.0f;

    for (uint32_t x = 0; x < w; x++) {
        float tx = (float)x * inv_w;
        float edge_lift = powf(fabsf(tx - 0.52f) * 1.9f, 1.85f);

        float p0 = hls_wp_ridge_fbm(tx, 0.55f, 6.2f, 13.4f, 24.0f, 41.0f);
        r0[x] = 0.728f - 0.042f * edge_lift + 0.026f * p0 -
                0.020f * expf(-((tx - 0.22f) * (tx - 0.22f)) * 42.0f) -
                0.024f * expf(-((tx - 0.84f) * (tx - 0.84f)) * 34.0f);

        float p1 = hls_wp_ridge_fbm(tx, 2.15f, 5.1f, 11.2f, 21.5f, 36.0f);
        r1[x] = 0.778f - 0.048f * edge_lift + 0.028f * p1 -
                0.032f * expf(-((tx - 0.14f) * (tx - 0.14f)) * 28.0f) -
                0.028f * expf(-((tx - 0.78f) * (tx - 0.78f)) * 26.0f);

        float p2 = hls_wp_ridge_fbm(tx, 4.05f, 4.3f, 9.6f, 18.2f, 31.0f);
        r2[x] = 0.832f - 0.056f * edge_lift + 0.022f * p2 -
                0.026f * expf(-((tx - 0.08f) * (tx - 0.08f)) * 24.0f) -
                0.024f * expf(-((tx - 0.90f) * (tx - 0.90f)) * 22.0f);

        float p3 = hls_wp_ridge_fbm(tx, 5.40f, 3.8f, 8.4f, 16.0f, 28.0f);
        r3[x] = 0.905f - 0.068f * edge_lift + 0.018f * p3;

        float gx = (tx - 0.54f) * 1.55f;
        glow_x[x] = gx * gx;

        float vx = (tx - 0.5f) * 2.0f;
        vig_x[x] = vx * vx;

        float a7 = tx * 7.5f;
        sin_x7[x] = sinf(a7);
        cos_x7[x] = cosf(a7);

        float a13 = tx * 13.0f;
        sin_x13[x] = sinf(a13);
        cos_x13[x] = cosf(a13);

        float svx = (tx - 0.5f) * 1.6f;
        scrim_vx2[x] = svx * svx;
    }

    static const struct {
        float t;
        float r, g, b;
    } kSkyStops[] = {
        {0.00f, 28.0f, 46.0f, 72.0f},    {0.18f, 42.0f, 63.0f, 92.0f},
        {0.36f, 72.0f, 84.0f, 114.0f},   {0.50f, 128.0f, 108.0f, 128.0f},
        {0.61f, 206.0f, 138.0f, 118.0f}, {0.71f, 240.0f, 174.0f, 118.0f},
        {0.79f, 248.0f, 204.0f, 138.0f}, {1.00f, 232.0f, 172.0f, 124.0f},
    };
    const int nstops = (int)(sizeof(kSkyStops) / sizeof(kSkyStops[0]));
    float aa_px = 1.6f * inv_h;

    for (uint32_t y = 0; y < h; y++) {
        float ty = (float)y * inv_h;
        int si = 0;
        while (si + 1 < nstops && ty > kSkyStops[si + 1].t)
            si++;
        float sky_r, sky_g, sky_b;
        if (si + 1 >= nstops) {
            sky_r = kSkyStops[nstops - 1].r;
            sky_g = kSkyStops[nstops - 1].g;
            sky_b = kSkyStops[nstops - 1].b;
        } else {
            float span = kSkyStops[si + 1].t - kSkyStops[si].t;
            float u = (span > 1e-5f) ? hls_clampf((ty - kSkyStops[si].t) / span, 0.0f, 1.0f) : 0.0f;
            float ue = u * u * (3.0f - 2.0f * u);
            float k = 0.65f * u + 0.35f * ue;
            sky_r = hls_lerpf(kSkyStops[si].r, kSkyStops[si + 1].r, k);
            sky_g = hls_lerpf(kSkyStops[si].g, kSkyStops[si + 1].g, k);
            sky_b = hls_lerpf(kSkyStops[si].b, kSkyStops[si + 1].b, k);
        }

        float gy = (ty - 0.73f) * 4.4f;
        float gy2 = gy * gy;
        float vy = (ty - 0.45f) * 2.0f;
        float vy2 = vy * vy;

        int do_wisp = (ty > 0.25f && ty < 0.76f);
        float wisp_scale = 0.0f;
        float sy14 = 0.0f, cy14 = 0.0f, sy9 = 0.0f, cy9 = 0.0f;
        if (do_wisp) {
            float dy = ty - 0.58f;
            wisp_scale = expf(-(dy * dy) * 28.0f) * 2.75f;
            sy14 = sinf(ty * 14.0f);
            cy14 = cosf(ty * 14.0f);
            sy9 = sinf(ty * 9.0f);
            cy9 = cosf(ty * 9.0f);
        }

        float scrim_vy = (ty - 0.45f) * 1.6f;
        float scrim_vy2 = scrim_vy * scrim_vy;
        float scrim_top =
            apply_lock_scrim ? (0.42f + (1.0f - hls_smoothstepf(0.0f, 0.25f, ty)) * 0.08f) : 0.0f;

        uint32_t *row = dst_bgra + (size_t)y * w;
        for (uint32_t x = 0; x < w; x++) {
            float hglow = 1.0f / (1.0f + glow_x[x] * 1.8f + gy2);
            float cr = sky_r + hglow * 24.0f;
            float cg = sky_g + hglow * 18.0f;
            float cb = sky_b + hglow * 4.0f;

            if (do_wisp) {
                float s = sin_x7[x] * cy14 + cos_x7[x] * sy14;
                float c = cos_x13[x] * cy9 + sin_x13[x] * sy9;
                float wm = (s + c) * wisp_scale;
                cr += wm * 1.15f;
                cg += wm * 0.85f;
                cb += wm * 0.65f;
            }

            if (ty > r0[x] - aa_px) {
                float cov = hls_smoothstepf(r0[x] - aa_px, r0[x] + aa_px, ty);
                float depth = hls_clampf((ty - r0[x]) * 7.5f, 0.0f, 1.0f);
                cr = hls_lerpf(cr, hls_lerpf(118.0f, 136.0f, depth), cov * 0.90f);
                cg = hls_lerpf(cg, hls_lerpf(92.0f, 106.0f, depth), cov * 0.90f);
                cb = hls_lerpf(cb, hls_lerpf(116.0f, 128.0f, depth), cov * 0.90f);
            }
            if (ty > r1[x] - aa_px) {
                float cov = hls_smoothstepf(r1[x] - aa_px, r1[x] + aa_px, ty);
                float depth = hls_clampf((ty - r1[x]) * 7.0f, 0.0f, 1.0f);
                cr = hls_lerpf(cr, hls_lerpf(74.0f, 92.0f, depth), cov * 0.95f);
                cg = hls_lerpf(cg, hls_lerpf(70.0f, 86.0f, depth), cov * 0.95f);
                cb = hls_lerpf(cb, hls_lerpf(104.0f, 118.0f, depth), cov * 0.95f);
            }
            if (ty > r2[x] - aa_px) {
                float cov = hls_smoothstepf(r2[x] - aa_px, r2[x] + aa_px, ty);
                float depth = hls_clampf((ty - r2[x]) * 6.5f, 0.0f, 1.0f);
                cr = hls_lerpf(cr, hls_lerpf(54.0f, 64.0f, depth), cov * 0.97f);
                cg = hls_lerpf(cg, hls_lerpf(58.0f, 68.0f, depth), cov * 0.97f);
                cb = hls_lerpf(cb, hls_lerpf(86.0f, 96.0f, depth), cov * 0.97f);
            }
            if (ty > r3[x] - aa_px) {
                float cov = hls_smoothstepf(r3[x] - aa_px, r3[x] + aa_px, ty);
                float depth = hls_clampf((ty - r3[x]) * 8.0f, 0.0f, 1.0f);
                cr = hls_lerpf(cr, hls_lerpf(38.0f, 30.0f, depth), cov);
                cg = hls_lerpf(cg, hls_lerpf(44.0f, 36.0f, depth), cov);
                cb = hls_lerpf(cb, hls_lerpf(68.0f, 58.0f, depth), cov);
            }

            float vig = 1.0f - 0.055f * (vig_x[x] + vy2 * 0.65f);
            float dither = hls_wp_hash_dither(x, y);
            cr = hls_clampf(cr * vig + dither, 0.0f, 255.0f);
            cg = hls_clampf(cg * vig + dither, 0.0f, 255.0f);
            cb = hls_clampf(cb * vig + dither, 0.0f, 255.0f);

            if (apply_lock_scrim) {
                float radial = hls_clampf(scrim_vx2[x] + scrim_vy2, 0.0f, 1.5f);
                float darken = hls_clampf(scrim_top + radial * 0.16f, 0.38f, 0.72f);
                cr = hls_clampf(hls_lerpf(cr, 10.0f, darken), 0.0f, 255.0f);
                cg = hls_clampf(hls_lerpf(cg, 14.0f, darken), 0.0f, 255.0f);
                cb = hls_clampf(hls_lerpf(cb, 24.0f, darken), 0.0f, 255.0f);
            }

            row[x] = (255u << 24) | ((uint32_t)(uint8_t)(cr + 0.5f) << 16) |
                     ((uint32_t)(uint8_t)(cg + 0.5f) << 8) | (uint32_t)(uint8_t)(cb + 0.5f);
        }
    }

    free(r0);
    free(r1);
    free(r2);
    free(r3);
    free(glow_x);
    free(vig_x);
    free(sin_x7);
    free(cos_x7);
    free(sin_x13);
    free(cos_x13);
    free(scrim_vx2);
}

void hls_bake_twilight_wallpaper(uint32_t *dst_bgra, uint32_t w, uint32_t h) {
    hls_bake_twilight_wallpaper_impl(dst_bgra, w, h, 0);
}

void hls_bake_lock_scrim(uint32_t *dst_bgra, uint32_t w, uint32_t h) {
    hls_bake_twilight_wallpaper_impl(dst_bgra, w, h, 1);
}

/* ---- Desktop Wallpaper Loader (/usr/libexec/eden-wallpaper) ---- */
#define HLS_WP_HELPER_BIN "/usr/libexec/eden-wallpaper"
#define HLS_WP_REPLY_MAGIC 0x4C445057u /* "WPDL" */
#define HLS_WP_REPLY_VERSION 1u
#define HLS_WP_STATUS_OK 0u
#define HLS_WP_TIMEOUT_MS 10000

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t status;
    uint32_t width;
    uint32_t height;
} hls_wp_reply_t;

static long long hls_wp_mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + (long long)ts.tv_nsec / 1000000LL;
}

static int hls_wp_read_exact(int fd, void *buf, size_t len, long long deadline_ms) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < len) {
        long long now = hls_wp_mono_ms();
        if (now >= deadline_ms)
            return 0;
        int timeout = (int)(deadline_ms - now);
        if (timeout > 500)
            timeout = 500;
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, timeout);
        if (pr < 0) {
            if (errno == EINTR)
                continue;
            return 0;
        }
        if (pr == 0)
            continue;
        if (pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) {
            ssize_t n = read(fd, p + got, len - got);
            if (n > 0) {
                got += (size_t)n;
                continue;
            }
            return 0;
        }
        ssize_t n = read(fd, p + got, len - got);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return 0;
        }
        if (n == 0)
            return 0;
        got += (size_t)n;
    }
    return 1;
}

int hls_load_desktop_wallpaper(const char *username, uint32_t *dst_bgra, uint32_t w, uint32_t h) {
    if (!dst_bgra || w == 0 || h == 0 || access(HLS_WP_HELPER_BIN, X_OK) != 0)
        return 0;

    char user[64] = "eden";
    if (username && username[0]) {
        snprintf(user, sizeof(user), "%s", username);
    } else {
        FILE *fp = fopen("/etc/eden-login-user", "r");
        if (fp) {
            char line[64];
            if (fgets(line, sizeof(line), fp) != NULL) {
                char *s = line;
                while (*s == ' ' || *s == '\t')
                    s++;
                char *e = s;
                while (*e && *e != '\r' && *e != '\n' && *e != ' ' && *e != '\t')
                    e++;
                *e = '\0';
                if (*s)
                    snprintf(user, sizeof(user), "%s", s);
            }
            fclose(fp);
        }
    }

    char home[384] = "";
    uid_t uid = 501;
    gid_t gid = 20;
    struct passwd pwd, *res = NULL;
    char pwbuf[4096];
    if (getpwnam_r(user, &pwd, pwbuf, sizeof(pwbuf), &res) == 0 && res != NULL) {
        uid = res->pw_uid;
        gid = res->pw_gid;
        if (res->pw_dir && res->pw_dir[0]) {
            snprintf(home, sizeof(home), "%s", res->pw_dir);
            if (uid != 0 && strcmp(home, "/var/root") == 0)
                snprintf(home, sizeof(home), "/Users/%s", user);
        }
    }
    if (!home[0])
        snprintf(home, sizeof(home), "/Users/%s", user);

    char pref[512];
    snprintf(pref, sizeof(pref), "%s/Library/Preferences/com.apple.desktop.plist", home);

    int pfd[2];
    if (pipe(pfd) != 0)
        return 0;
    char wstr[24], hstr[24];
    snprintf(wstr, sizeof(wstr), "%u", w);
    snprintf(hstr, sizeof(hstr), "%u", h);
    char *argv[] = {(char *)HLS_WP_HELPER_BIN,
                    (char *)"--width",
                    wstr,
                    (char *)"--height",
                    hstr,
                    (char *)"--pref",
                    pref,
                    NULL};
    char *envp[] = {(char *)"PATH=/usr/bin:/bin", NULL};

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return 0;
    }
    if (pid == 0) {
        close(pfd[0]);
        if (dup2(pfd[1], STDOUT_FILENO) == -1)
            _exit(127);
        if (pfd[1] != STDOUT_FILENO)
            close(pfd[1]);
        int dn_r = open("/dev/null", O_RDONLY);
        if (dn_r >= 0) {
            (void)dup2(dn_r, STDIN_FILENO);
            if (dn_r > STDERR_FILENO)
                close(dn_r);
        }
        int dn_w = open("/dev/null", O_WRONLY);
        if (dn_w >= 0) {
            (void)dup2(dn_w, STDERR_FILENO);
            if (dn_w > STDERR_FILENO)
                close(dn_w);
        }
        if (getuid() == 0) {
            gid_t groups[1] = {gid};
            (void)setgroups(1, groups);
            if (setgid(gid) != 0 || setuid(uid) != 0)
                _exit(126);
        }
        execve(HLS_WP_HELPER_BIN, argv, envp);
        _exit(127);
    }

    close(pfd[1]);
    long long deadline = hls_wp_mono_ms() + HLS_WP_TIMEOUT_MS;
    hls_wp_reply_t rep;
    memset(&rep, 0, sizeof(rep));
    int ok = 0;
    if (hls_wp_read_exact(pfd[0], &rep, sizeof(rep), deadline) && rep.magic == HLS_WP_REPLY_MAGIC &&
        rep.version == HLS_WP_REPLY_VERSION && rep.status == HLS_WP_STATUS_OK && rep.width == w &&
        rep.height == h &&
        hls_wp_read_exact(pfd[0], dst_bgra, (size_t)w * (size_t)h * sizeof(uint32_t), deadline)) {
        ok = 1;
    }
    close(pfd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    }
    return ok;
}

void hls_apply_lock_vignette(uint32_t *bgra, uint32_t w, uint32_t h) {
    if (!bgra || w == 0 || h == 0)
        return;
    float inv_w = (w > 1) ? (1.0f / (float)(w - 1)) : 0.0f;
    float inv_h = (h > 1) ? (1.0f / (float)(h - 1)) : 0.0f;
    for (uint32_t y = 0; y < h; y++) {
        float vy = ((float)y * inv_h - 0.5f) * 2.0f;
        float vy2 = vy * vy;
        uint32_t *row = bgra + (size_t)y * (size_t)w;
        for (uint32_t x = 0; x < w; x++) {
            float vx = ((float)x * inv_w - 0.5f) * 2.0f;
            float r2 = vx * vx + vy2;
            float dim = 0.78f - 0.14f * (r2 > 1.5f ? 1.5f : r2);
            uint32_t px = row[x];
            uint32_t b = (uint32_t)((float)(px & 0xFFu) * dim);
            uint32_t g = (uint32_t)((float)((px >> 8) & 0xFFu) * dim);
            uint32_t r = (uint32_t)((float)((px >> 16) & 0xFFu) * dim);
            row[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
}

/* ---- CoreText Typography ---- */

static hls_CTFontRef hls_load_font_weighted(const char *family, double pt, double weight_trait,
                                            int bold_bit, uint32_t ui_fallback) {
    hls_CTFontRef f = NULL;
    if (g_hls_gfx.CTFontDescriptorCreateWithAttributes &&
        g_hls_gfx.CTFontCreateWithFontDescriptor && g_hls_gfx.kCTFontFamilyNameAttribute &&
        g_hls_gfx.kCTFontTraitsAttribute && g_hls_gfx.kCTFontWeightTrait &&
        g_hls_gfx.kCTFontSymbolicTrait) {
        CFStringRef fam =
            CFStringCreateWithCString(kCFAllocatorDefault, family, kCFStringEncodingUTF8);
        if (fam) {
            CFNumberRef wnum =
                CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &weight_trait);
            uint32_t sym = bold_bit ? (1u << 1) : 0u;
            CFNumberRef snum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &sym);
            if (wnum && snum) {
                const void *tkeys[2] = {g_hls_gfx.kCTFontWeightTrait,
                                        g_hls_gfx.kCTFontSymbolicTrait};
                const void *tvals[2] = {wnum, snum};
                CFDictionaryRef traits = CFDictionaryCreate(kCFAllocatorDefault, tkeys, tvals, 2,
                                                            &kCFTypeDictionaryKeyCallBacks,
                                                            &kCFTypeDictionaryValueCallBacks);
                if (traits) {
                    const void *akeys[2] = {g_hls_gfx.kCTFontFamilyNameAttribute,
                                            g_hls_gfx.kCTFontTraitsAttribute};
                    const void *avals[2] = {fam, traits};
                    CFDictionaryRef attrs = CFDictionaryCreate(kCFAllocatorDefault, akeys, avals, 2,
                                                               &kCFTypeDictionaryKeyCallBacks,
                                                               &kCFTypeDictionaryValueCallBacks);
                    if (attrs) {
                        hls_CTFontDescriptorRef desc =
                            g_hls_gfx.CTFontDescriptorCreateWithAttributes(attrs);
                        if (desc) {
                            f = g_hls_gfx.CTFontCreateWithFontDescriptor(desc, pt, NULL);
                            CFRelease(desc);
                        }
                        CFRelease(attrs);
                    }
                    CFRelease(traits);
                }
            }
            if (wnum)
                CFRelease(wnum);
            if (snum)
                CFRelease(snum);
            CFRelease(fam);
        }
    }
    if (!f && g_hls_gfx.CTFontCreateUIFontForLanguage) {
        f = g_hls_gfx.CTFontCreateUIFontForLanguage(ui_fallback, pt, NULL);
    }
    return f;
}

double hls_measure_text_pt(hls_ctx_t *ctx, hls_font_id_t fid, const char *utf8) {
    if (!ctx || !utf8 || !utf8[0] || fid >= HLS_FONT_COUNT || !ctx->fonts[fid] ||
        !g_hls_gfx.kCTFontAttributeName || !g_hls_gfx.CTLineCreateWithAttributedString ||
        !g_hls_gfx.CTLineGetTypographicBounds)
        return 0.0;
    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (!cfStr)
        return 0.0;

    const void *keys[1] = {g_hls_gfx.kCTFontAttributeName};
    const void *vals[1] = {ctx->fonts[fid]};
    CFDictionaryRef attrs =
        CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs);
    hls_CTLineRef line = astr ? g_hls_gfx.CTLineCreateWithAttributedString(astr) : NULL;
    double w = 0.0;
    if (line) {
        w = g_hls_gfx.CTLineGetTypographicBounds(line, NULL, NULL, NULL);
        CFRelease(line);
    }
    if (astr)
        CFRelease(astr);
    if (attrs)
        CFRelease(attrs);
    CFRelease(cfStr);
    return hm_px_to_pt(w, (double)ctx->scale);
}

static void hls_draw_text_line_cg(hls_ctx_t *ctx, hls_CGContextRef cg, hls_font_id_t fid,
                                  const char *utf8, double x_px, double baseline_y_px, uint8_t cr,
                                  uint8_t cg_c, uint8_t cb, uint8_t ca) {
    if (!ctx || !cg || !utf8 || !utf8[0] || ca == 0 || !ctx->fonts[fid] ||
        !g_hls_gfx.CGColorCreate || !g_hls_gfx.CGColorRelease ||
        !g_hls_gfx.CTLineCreateWithAttributedString || !g_hls_gfx.CTLineDraw ||
        !g_hls_gfx.kCTFontAttributeName || !g_hls_gfx.kCTForegroundColorAttributeName)
        return;

    double rgba[4] = {(double)cr / 255.0, (double)cg_c / 255.0, (double)cb / 255.0,
                      (double)ca / 255.0};
    hls_CGColorRef color = g_hls_gfx.CGColorCreate(ctx->rgb_cs, rgba);
    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (cfStr && color) {
        const void *keys[2] = {g_hls_gfx.kCTFontAttributeName,
                               g_hls_gfx.kCTForegroundColorAttributeName};
        const void *vals[2] = {ctx->fonts[fid], color};
        CFDictionaryRef attrs =
            CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks,
                               &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs);
        hls_CTLineRef line = astr ? g_hls_gfx.CTLineCreateWithAttributedString(astr) : NULL;
        if (line) {
            static const hls_CGAffineTransform_t kIdent = {1.0, 0.0, 0.0, 1.0, 0.0, 0.0};
            if (g_hls_gfx.CGContextSaveGState)
                g_hls_gfx.CGContextSaveGState(cg);
            if (g_hls_gfx.CGContextTranslateCTM) {
                g_hls_gfx.CGContextTranslateCTM(cg, x_px, baseline_y_px);
                if (g_hls_gfx.CGContextSetTextMatrix)
                    g_hls_gfx.CGContextSetTextMatrix(cg, kIdent);
                if (g_hls_gfx.CGContextSetTextPosition)
                    g_hls_gfx.CGContextSetTextPosition(cg, 0.0, 0.0);
            } else {
                if (g_hls_gfx.CGContextSetTextMatrix)
                    g_hls_gfx.CGContextSetTextMatrix(cg, kIdent);
                if (g_hls_gfx.CGContextSetTextPosition)
                    g_hls_gfx.CGContextSetTextPosition(cg, x_px, baseline_y_px);
            }
            g_hls_gfx.CTLineDraw(line, cg);
            if (g_hls_gfx.CGContextRestoreGState)
                g_hls_gfx.CGContextRestoreGState(cg);
            CFRelease(line);
        }
        if (astr)
            CFRelease(astr);
        if (attrs)
            CFRelease(attrs);
    }
    if (cfStr)
        CFRelease(cfStr);
    if (color)
        g_hls_gfx.CGColorRelease(color);
}

void hls_draw_text_pt(hls_ctx_t *ctx, uint8_t *base, size_t bpr, int W_px, int H_px,
                      hls_font_id_t fid, const char *utf8, int x_pt, int box_y_pt, int box_w_pt,
                      int box_h_pt, int align, int shadow_strength, uint8_t cr, uint8_t cg_c,
                      uint8_t cb, uint8_t ca) {
    if (!ctx || !base || !utf8 || !utf8[0] || ca == 0 || !ctx->fonts[fid] || !ctx->rgb_cs ||
        !g_hls_gfx.CGBitmapContextCreate || !g_hls_gfx.CGContextRelease)
        return;

    hls_CGContextRef cg = g_hls_gfx.CGBitmapContextCreate(base, (size_t)W_px, (size_t)H_px, 8, bpr,
                                                          ctx->rgb_cs, HLS_CG_BITMAP_BGRA_PREMUL);
    if (!cg)
        return;

    if (g_hls_gfx.CGContextSetAllowsAntialiasing)
        g_hls_gfx.CGContextSetAllowsAntialiasing(cg, true);
    if (g_hls_gfx.CGContextSetShouldAntialias)
        g_hls_gfx.CGContextSetShouldAntialias(cg, true);
    if (g_hls_gfx.CGContextSetAllowsFontSmoothing)
        g_hls_gfx.CGContextSetAllowsFontSmoothing(cg, true);
    if (g_hls_gfx.CGContextSetShouldSmoothFonts)
        g_hls_gfx.CGContextSetShouldSmoothFonts(cg, true);

    double sc = (double)ctx->scale;
    double tw = hls_measure_text_pt(ctx, fid, utf8);
    double draw_x = (double)x_pt;
    if (align == 1)
        draw_x = (double)x_pt + ((double)box_w_pt - tw) * 0.5;
    else if (align == 2)
        draw_x = (double)(x_pt + box_w_pt) - tw;
    double draw_x_px = draw_x * sc;

    double capH_px =
        g_hls_gfx.CTFontGetCapHeight ? g_hls_gfx.CTFontGetCapHeight(ctx->fonts[fid]) : (12.0 * sc);
    if (capH_px <= 1.0)
        capH_px = 12.0 * sc;
    double box_bottom_cg_px = (double)H_px - (double)(box_y_pt + box_h_pt) * sc;
    double baseline_y_px = floor(box_bottom_cg_px + ((double)box_h_pt * sc - capH_px) * 0.5 + 0.5);

    if (shadow_strength >= 2) {
        hls_draw_text_line_cg(ctx, cg, fid, utf8, draw_x_px - 1.5 * sc, baseline_y_px - 3.0 * sc, 6,
                              10, 22, 26);
        hls_draw_text_line_cg(ctx, cg, fid, utf8, draw_x_px + 1.5 * sc, baseline_y_px - 3.0 * sc, 6,
                              10, 22, 26);
        hls_draw_text_line_cg(ctx, cg, fid, utf8, draw_x_px, baseline_y_px - 4.0 * sc, 6, 10, 22,
                              30);
        hls_draw_text_line_cg(ctx, cg, fid, utf8, draw_x_px, baseline_y_px - 2.0 * sc, 6, 10, 22,
                              46);
    } else if (shadow_strength == 1) {
        hls_draw_text_line_cg(ctx, cg, fid, utf8, draw_x_px, baseline_y_px - 1.5 * sc, 6, 10, 22,
                              54);
        hls_draw_text_line_cg(ctx, cg, fid, utf8, draw_x_px, baseline_y_px - 0.8 * sc, 6, 10, 22,
                              42);
    }

    hls_draw_text_line_cg(ctx, cg, fid, utf8, draw_x_px, baseline_y_px, cr, cg_c, cb, ca);
    g_hls_gfx.CGContextRelease(cg);
}

/* ---- CoreUI Vector System Symbol Cache & Blitter ---- */

static hls_sym_entry_t *hls_get_cached_symbol(hls_ctx_t *ctx, const char *sym_name, double pt_size,
                                              uint8_t cr, uint8_t cg_c, uint8_t cb, uint8_t ca) {
    if (!ctx || !sym_name || !sym_name[0] || ca == 0 || !ctx->rgb_cs ||
        !g_hls_gfx.CUISystemSymbolExists || !g_hls_gfx.CUICopyTintedSystemSymbolImage ||
        !g_hls_gfx.CGImageGetWidth || !g_hls_gfx.CGImageGetHeight || !g_hls_gfx.CGImageRelease ||
        !g_hls_gfx.CGBitmapContextCreate || !g_hls_gfx.CGContextDrawImage ||
        !g_hls_gfx.CGContextRelease)
        return NULL;
    char key[96];
    snprintf(key, sizeof(key), "%s|%.1f|%d|%02x%02x%02x%02x", sym_name, pt_size, ctx->scale, cr,
             cg_c, cb, ca);

    int empty = -1;
    for (int i = 0; i < HLS_SYM_CACHE_CAP; i++) {
        if (ctx->syms[i].used && strcmp(ctx->syms[i].key, key) == 0)
            return &ctx->syms[i];
        if (!ctx->syms[i].used && empty < 0)
            empty = i;
    }

    CFStringRef cfName =
        CFStringCreateWithCString(kCFAllocatorDefault, sym_name, kCFStringEncodingUTF8);
    if (!cfName)
        return NULL;
    if (!g_hls_gfx.CUISystemSymbolExists(cfName)) {
        CFRelease(cfName);
        return NULL;
    }

    hls_CGImageRef img = g_hls_gfx.CUICopyTintedSystemSymbolImage(
        cfName, pt_size, (double)ctx->scale, (double)cr / 255.0, (double)cg_c / 255.0,
        (double)cb / 255.0, (double)ca / 255.0);
    CFRelease(cfName);
    if (!img)
        return NULL;

    int iw = (int)g_hls_gfx.CGImageGetWidth(img);
    int ih = (int)g_hls_gfx.CGImageGetHeight(img);
    if (iw <= 0 || ih <= 0) {
        g_hls_gfx.CGImageRelease(img);
        return NULL;
    }

    uint32_t *pix = (uint32_t *)calloc((size_t)iw * (size_t)ih, sizeof(uint32_t));
    if (!pix) {
        g_hls_gfx.CGImageRelease(img);
        return NULL;
    }

    hls_CGContextRef cg = g_hls_gfx.CGBitmapContextCreate(
        pix, (size_t)iw, (size_t)ih, 8, (size_t)iw * 4, ctx->rgb_cs, HLS_CG_BITMAP_BGRA_PREMUL);
    if (!cg) {
        free(pix);
        g_hls_gfx.CGImageRelease(img);
        return NULL;
    }
    if (g_hls_gfx.CGContextSetBlendMode)
        g_hls_gfx.CGContextSetBlendMode(cg, HLS_CG_BLEND_MODE_COPY);
    hls_CGRect_t draw_r = {0.0, 0.0, (double)iw, (double)ih};
    g_hls_gfx.CGContextDrawImage(cg, draw_r, img);
    g_hls_gfx.CGContextRelease(cg);
    g_hls_gfx.CGImageRelease(img);

    int slot = (empty >= 0) ? empty : (HLS_SYM_CACHE_CAP - 1);
    free(ctx->syms[slot].pixels);
    ctx->syms[slot].used = 1;
    strncpy(ctx->syms[slot].key, key, sizeof(ctx->syms[slot].key) - 1);
    ctx->syms[slot].key[sizeof(ctx->syms[slot].key) - 1] = '\0';
    ctx->syms[slot].w = iw;
    ctx->syms[slot].h = ih;
    ctx->syms[slot].pixels = pix;
    return &ctx->syms[slot];
}

int hls_draw_symbol_centered_pt(hls_ctx_t *ctx, uint8_t *base, size_t bpr, int W_px, int H_px,
                                int cx_pt, int cy_pt, const char *sym_name, double pt_size,
                                uint8_t cr, uint8_t cg_c, uint8_t cb, uint8_t ca, int with_shadow) {
    hls_sym_entry_t *sym = hls_get_cached_symbol(ctx, sym_name, pt_size, cr, cg_c, cb, ca);
    if (!sym || !sym->pixels)
        return 0;

    int dx0 = cx_pt * ctx->scale - sym->w / 2;
    int dy0 = cy_pt * ctx->scale - sym->h / 2;

    if (with_shadow) {
        hls_sym_entry_t *shd = hls_get_cached_symbol(ctx, sym_name, pt_size, 8, 12, 22, 68);
        if (shd && shd->pixels) {
            int sdy = dy0 + ctx->scale;
            for (int y = 0; y < shd->h; y++) {
                int py = sdy + y;
                if (py < 0 || py >= H_px)
                    continue;
                const uint32_t *srow = shd->pixels + (size_t)y * (size_t)shd->w;
                for (int x = 0; x < shd->w; x++) {
                    uint32_t sp = srow[x];
                    uint32_t sa = (sp >> 24) & 0xffu;
                    if (sa > 0) {
                        hls_put_px_premul(
                            base, bpr, W_px, H_px, dx0 + x, py, (uint8_t)((sp >> 16) & 0xffu),
                            (uint8_t)((sp >> 8) & 0xffu), (uint8_t)(sp & 0xffu), (uint8_t)sa);
                    }
                }
            }
        }
    }

    for (int y = 0; y < sym->h; y++) {
        int py = dy0 + y;
        if (py < 0 || py >= H_px)
            continue;
        const uint32_t *srow = sym->pixels + (size_t)y * (size_t)sym->w;
        for (int x = 0; x < sym->w; x++) {
            uint32_t sp = srow[x];
            uint32_t sa = (sp >> 24) & 0xffu;
            if (sa > 0) {
                hls_put_px_premul(base, bpr, W_px, H_px, dx0 + x, py, (uint8_t)((sp >> 16) & 0xffu),
                                  (uint8_t)((sp >> 8) & 0xffu), (uint8_t)(sp & 0xffu), (uint8_t)sa);
            }
        }
    }
    return 1;
}

/* Render our EdenOS leaf emblem in Classic brushed silver-chrome metallic shading
 * with curved glossy reflection and soft drop shadow, using CoreUI's eden-leaf
 * icon silhouette. */
int hls_draw_eden_emblem_metallic_pt(hls_ctx_t *ctx, uint8_t *base, size_t bpr, int W_px, int H_px,
                                     int cx_pt, int cy_pt, double pt_size) {
    if (!ctx || !base || pt_size <= 0.0)
        return 0;

    const int sw = EDEN_BOOT_LOGO_W;
    const int sh = EDEN_BOOT_LOGO_H;
    const size_t total = (size_t)sw * (size_t)sh;
    uint8_t *src = (uint8_t *)calloc(total, 1);
    if (!src)
        return 0;

    /* Decode native HD veined EdenOS fig-leaf alpha mask from RLE pairs */
    size_t idx = 0;
    size_t pos = 0;
    while (idx + 1 < EDEN_BOOT_LOGO_RLE_LEN && pos < total) {
        uint32_t run = gEDEN_BOOT_LOGORLE[idx++];
        uint8_t a = gEDEN_BOOT_LOGORLE[idx++];
        if (a == 0) {
            pos += run;
            continue;
        }
        while (run-- > 0 && pos < total) {
            src[pos++] = a;
        }
    }

    int s = ctx->scale;
    int ih = (int)llround(pt_size * (double)s);
    if (ih < 16)
        ih = 16;
    int iw = (int)llround((double)ih * ((double)sw / (double)sh));
    if (iw < 16)
        iw = 16;

    /* Area-averaged box resample to target size for razor-sharp veins & edges */
    uint8_t *mask = (uint8_t *)calloc((size_t)iw * (size_t)ih, 1);
    if (!mask) {
        free(src);
        return 0;
    }

    float sx_step = (float)sw / (float)iw;
    float sy_step = (float)sh / (float)ih;
    for (int y = 0; y < ih; y++) {
        float sy0 = (float)y * sy_step;
        float sy1 = sy0 + sy_step;
        int iy0 = (int)floorf(sy0);
        int iy1 = (int)ceilf(sy1);
        if (iy0 < 0)
            iy0 = 0;
        if (iy1 > sh)
            iy1 = sh;
        for (int x = 0; x < iw; x++) {
            float sx0 = (float)x * sx_step;
            float sx1 = sx0 + sx_step;
            int ix0 = (int)floorf(sx0);
            int ix1 = (int)ceilf(sx1);
            if (ix0 < 0)
                ix0 = 0;
            if (ix1 > sw)
                ix1 = sw;

            float sum = 0.0f;
            float wsum = 0.0f;
            for (int sy = iy0; sy < iy1; sy++) {
                float wy = fminf((float)(sy + 1), sy1) - fmaxf((float)sy, sy0);
                if (wy <= 0.0f)
                    continue;
                const uint8_t *srow = src + (size_t)sy * (size_t)sw;
                for (int sx = ix0; sx < ix1; sx++) {
                    float wx = fminf((float)(sx + 1), sx1) - fmaxf((float)sx, sx0);
                    if (wx <= 0.0f)
                        continue;
                    float w = wx * wy;
                    sum += (float)srow[sx] * w;
                    wsum += w;
                }
            }
            float avg = (wsum > 0.0f) ? (sum / wsum) : 0.0f;
            mask[(size_t)y * (size_t)iw + (size_t)x] =
                (uint8_t)hls_clampf(avg + 0.5f, 0.0f, 255.0f);
        }
    }
    free(src);

    int dx0 = cx_pt * s - iw / 2;
    int dy0 = cy_pt * s - ih / 2;

    /* 1. Soft embossed drop shadow beneath silhouette */
    for (int y = 0; y < ih; y++) {
        const uint8_t *mrow = mask + (size_t)y * (size_t)iw;
        int py = dy0 + y + (int)llround(1.5 * (double)s);
        if (py < 0 || py >= H_px)
            continue;
        for (int x = 0; x < iw; x++) {
            uint8_t a = mrow[x];
            if (a > 0) {
                uint8_t sa = (uint8_t)(((uint32_t)a * 48u) / 255u);
                hls_put_px(base, bpr, W_px, H_px, dx0 + x, py, 16, 18, 22, sa);
            }
        }
    }

    /* 2. Sculpted Mavericks / Snow Leopard brushed silver-chrome shading */
    for (int y = 0; y < ih; y++) {
        int py = dy0 + y;
        if (py < 0 || py >= H_px)
            continue;
        float ny = (float)y / (float)(ih > 1 ? ih - 1 : 1);
        const uint8_t *mrow = mask + (size_t)y * (size_t)iw;
        for (int x = 0; x < iw; x++) {
            uint8_t a = mrow[x];
            if (a == 0)
                continue;
            float nx = (float)x / (float)(iw > 1 ? iw - 1 : 1);

            /* Brushed silver-chrome vertical curve */
            float chrome = 0.0f;
            if (ny < 0.46f) {
                float t = ny / 0.46f;
                chrome = hls_lerpf(248.0f, 182.0f, t);
            } else {
                float t = (ny - 0.46f) / 0.54f;
                chrome = hls_lerpf(168.0f, 214.0f, t) - 26.0f * sinf(t * 3.14159f);
            }

            /* Curved upper-left glossy specular sweep */
            float gloss_line = 0.52f - 0.22f * nx + 0.09f * sinf(nx * 3.14159f);
            if (ny < gloss_line) {
                float gt = hls_clampf((gloss_line - ny) * 3.4f, 0.0f, 1.0f);
                chrome += gt * 34.0f;
            }

            /* 3D beveled edge & vein lighting from alpha gradient */
            int ym = (y > 0) ? (y - 1) : 0;
            int yp = (y + 1 < ih) ? (y + 1) : (ih - 1);
            int xm = (x > 0) ? (x - 1) : 0;
            int xp = (x + 1 < iw) ? (x + 1) : (iw - 1);
            float a_up = (float)mask[(size_t)ym * (size_t)iw + (size_t)x];
            float a_dn = (float)mask[(size_t)yp * (size_t)iw + (size_t)x];
            float a_lt = (float)mrow[xm];
            float a_rt = (float)mrow[xp];

            float gx = (a_rt - a_lt) / 255.0f;
            float gy = (a_dn - a_up) / 255.0f;
            /* Light from top-left: brighter on top/left bevel, darker on bottom/right */
            chrome += (gy * 0.72f + gx * 0.42f) * 52.0f;

            if (a_up < 175.0f || a_dn < 175.0f || a_lt < 175.0f || a_rt < 175.0f) {
                chrome = hls_lerpf(chrome, 114.0f, 0.58f);
            }

            uint8_t cr = (uint8_t)hls_clampf(chrome + 0.5f, 84.0f, 252.0f);
            uint8_t cg_v = (uint8_t)hls_clampf(chrome + 1.5f, 86.0f, 253.0f);
            uint8_t cb = (uint8_t)hls_clampf(chrome + 4.5f, 90.0f, 255.0f);
            hls_put_px(base, bpr, W_px, H_px, dx0 + x, py, cr, cg_v, cb, a);
        }
    }

    free(mask);
    return 1;
}

/* ---- HLS Lifecycle & Style Dispatch ---- */

static hls_CTFontRef g_hls_font_cache[2][HLS_FONT_COUNT];
static int g_hls_font_cache_init[2];

hls_ctx_t *hls_create(int disp_w, int disp_h, int scale, int is_lock, const HLSStyleOps *style) {
    if (disp_w <= 0 || disp_h <= 0)
        return NULL;
    int s = (int)llround(hm_clamp_scale((double)scale));
    if (s < 1)
        s = 1;
    if (s > 2)
        s = 2;

    hls_gfx_init();

    hls_ctx_t *ctx = (hls_ctx_t *)calloc(1, sizeof(*ctx));
    if (!ctx)
        return NULL;

    ctx->disp_w = disp_w;
    ctx->disp_h = disp_h;
    ctx->scale = s;
    ctx->surf_w = hm_pt_to_px((double)disp_w, (double)s);
    ctx->surf_h = hm_pt_to_px((double)disp_h, (double)s);
    ctx->is_lock = is_lock ? 1 : 0;
    ctx->style = style ? style : &kHLSStyleModern;

    ctx->static_buf =
        (uint32_t *)calloc((size_t)ctx->surf_w * (size_t)ctx->surf_h, sizeof(uint32_t));
    if (!ctx->static_buf) {
        free(ctx);
        return NULL;
    }

    ctx->rgb_cs =
        g_hls_gfx.CGColorSpaceCreateDeviceRGB ? g_hls_gfx.CGColorSpaceCreateDeviceRGB() : NULL;

    int sidx = (s >= 2) ? 1 : 0;
    if (!g_hls_font_cache_init[sidx]) {
        double fs = (double)s;
        g_hls_font_cache[sidx][HLS_FONT_CLOCK] =
            hls_load_font_weighted("Inter Display", 96.0 * fs, 0.45, 1, 3);
        g_hls_font_cache[sidx][HLS_FONT_DATE] =
            hls_load_font_weighted("Inter Display", 21.0 * fs, 0.30, 0, 3);
        g_hls_font_cache[sidx][HLS_FONT_USERNAME] =
            hls_load_font_weighted("Inter", 15.5 * fs, 0.30, 0, 3);
        g_hls_font_cache[sidx][HLS_FONT_PLACEHOLDER] =
            hls_load_font_weighted("Inter", HM_FONT_BODY_PT * fs, 0.20, 0, 2);
        g_hls_font_cache[sidx][HLS_FONT_STATUS] =
            hls_load_font_weighted("Inter", 12.5 * fs, 0.20, 0, 2);
        g_hls_font_cache[sidx][HLS_FONT_ACTION] =
            hls_load_font_weighted("Inter", 12.0 * fs, 0.20, 0, 2);
        g_hls_font_cache[sidx][HLS_FONT_HINT] =
            hls_load_font_weighted("Inter", 11.5 * fs, 0.20, 0, 2);
        g_hls_font_cache[sidx][HLS_FONT_CLASSIC_TITLE] =
            hls_load_font_weighted("Inter Display", 26.0 * fs, 0.40, 1, 3);
        g_hls_font_cache[sidx][HLS_FONT_CLASSIC_SUBTITLE] =
            hls_load_font_weighted("Inter", 13.0 * fs, 0.0, 0, 2);
        g_hls_font_cache[sidx][HLS_FONT_CLASSIC_USER] =
            hls_load_font_weighted("Inter", 16.0 * fs, 0.30, 0, 3);
        g_hls_font_cache_init[sidx] = 1;
    }
    for (int i = 0; i < HLS_FONT_COUNT; i++) {
        ctx->fonts[i] = g_hls_font_cache[sidx][i];
    }

    return ctx;
}

void hls_destroy(hls_ctx_t *ctx) {
    if (!ctx)
        return;
    for (int i = 0; i < HLS_SYM_CACHE_CAP; i++) {
        free(ctx->syms[i].pixels);
    }
    if (ctx->rgb_cs && g_hls_gfx.CGColorSpaceRelease)
        g_hls_gfx.CGColorSpaceRelease(ctx->rgb_cs);
    free(ctx->static_buf);
    free(ctx);
}

const HLSStyleOps *hls_get_style(const hls_ctx_t *ctx) {
    return (ctx && ctx->style) ? ctx->style : &kHLSStyleModern;
}

void hls_compute_layout(const HLSStyleOps *style, int disp_w, int disp_h, int is_lock,
                        int user_count, hls_layout_t *out) {
    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    const HLSStyleOps *st = style ? style : &kHLSStyleModern;
    if (st->computeLayout)
        st->computeLayout(disp_w, disp_h, is_lock, user_count, out);
}

void hls_bake_static(hls_ctx_t *ctx, const hls_frame_params_t *p) {
    if (!ctx || !p || !ctx->style || !ctx->style->bakeStatic)
        return;
    ctx->style->bakeStatic(ctx, p);
}

void hls_render_region(hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr, int surf_w_px,
                       int surf_h_px, const hls_frame_params_t *p, int rx0, int ry0, int rx1,
                       int ry1) {
    if (!ctx || !surf_base || !p || !ctx->style || !ctx->style->renderRegion)
        return;
    ctx->style->renderRegion(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, p, rx0, ry0, rx1, ry1);
}
