/* SPDX-License-Identifier: MPL-2.0
 * lw_render.c -- macOS Sonoma/Sequoia-grade Login & Lock Screen Renderer
 *
 * Implements:
 *  1. Dithered, band-free atmospheric twilight mountain wallpaper matching
 *     /Users/ariya/eden-os/desktop-mockup.jpeg and SkyLightServer desktop
 *  2. Transparent premultiplied BGRA Lock Screen overlay over live P7-VF1 blur
 *  3. Cached Retina CoreText + CoreGraphics typography (InterDisplay / Inter)
 *  4. Cached CoreUI vector system symbols (P7-VF3)
 *  5. Anti-aliased SDF frosted glass avatar, password pill, focus glow, and
 *     circular power action buttons
 */
#include "lw_render.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pwd.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>

#include <CoreFoundation/CoreFoundation.h>
#include <eden/HarmonyMetrics.h>

/* ---- Pure-C ABI-Compatible Dynamic Binding for CoreGraphics, CoreText & CoreUI ----
 * Loaded via RTLD_DEFAULT (when linked via -framework CoreGraphics/CoreText/CoreUI
 * in Makefile) with dlopen fallback so standalone single-TU builds also work cleanly. */
typedef void *lw_CGColorSpaceRef;
typedef void *lw_CGColorRef;
typedef void *lw_CGContextRef;
typedef void *lw_CGImageRef;
typedef const void *lw_CTFontRef;
typedef const void *lw_CTFontDescriptorRef;
typedef const void *lw_CTLineRef;

typedef struct {
    double x, y, w, h;
} lw_CGRect_t;

typedef struct {
    double a, b, c, d, tx, ty;
} lw_CGAffineTransform_t;

#define LW_CG_BITMAP_BGRA_PREMUL                                                                   \
    (2u | 0x2000u)               /* kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little */
#define LW_CG_BLEND_MODE_COPY 17 /* kCGBlendModeCopy */

typedef struct lw_gfx_api {
    int inited;
    /* CoreGraphics */
    lw_CGColorSpaceRef (*CGColorSpaceCreateDeviceRGB)(void);
    void (*CGColorSpaceRelease)(lw_CGColorSpaceRef);
    lw_CGColorRef (*CGColorCreate)(lw_CGColorSpaceRef, const double *);
    void (*CGColorRelease)(lw_CGColorRef);
    lw_CGContextRef (*CGBitmapContextCreate)(void *, size_t, size_t, size_t, size_t,
                                             lw_CGColorSpaceRef, uint32_t);
    void (*CGContextRelease)(lw_CGContextRef);
    void (*CGContextSaveGState)(lw_CGContextRef);
    void (*CGContextRestoreGState)(lw_CGContextRef);
    void (*CGContextTranslateCTM)(lw_CGContextRef, double, double);
    void (*CGContextScaleCTM)(lw_CGContextRef, double, double);
    void (*CGContextSetAllowsAntialiasing)(lw_CGContextRef, bool);
    void (*CGContextSetShouldAntialias)(lw_CGContextRef, bool);
    void (*CGContextSetAllowsFontSmoothing)(lw_CGContextRef, bool);
    void (*CGContextSetShouldSmoothFonts)(lw_CGContextRef, bool);
    void (*CGContextSetTextMatrix)(lw_CGContextRef, lw_CGAffineTransform_t);
    void (*CGContextSetTextPosition)(lw_CGContextRef, double, double);
    void (*CGContextSetBlendMode)(lw_CGContextRef, int32_t);
    void (*CGContextDrawImage)(lw_CGContextRef, lw_CGRect_t, lw_CGImageRef);
    size_t (*CGImageGetWidth)(lw_CGImageRef);
    size_t (*CGImageGetHeight)(lw_CGImageRef);
    void (*CGImageRelease)(lw_CGImageRef);
    /* CoreText */
    lw_CTFontDescriptorRef (*CTFontDescriptorCreateWithAttributes)(CFDictionaryRef);
    lw_CTFontRef (*CTFontCreateWithFontDescriptor)(lw_CTFontDescriptorRef, double,
                                                   const lw_CGAffineTransform_t *);
    lw_CTFontRef (*CTFontCreateUIFontForLanguage)(uint32_t, double, CFStringRef);
    double (*CTFontGetCapHeight)(lw_CTFontRef);
    lw_CTLineRef (*CTLineCreateWithAttributedString)(CFAttributedStringRef);
    void (*CTLineDraw)(lw_CTLineRef, lw_CGContextRef);
    double (*CTLineGetTypographicBounds)(lw_CTLineRef, double *, double *, double *);
    CFStringRef kCTFontAttributeName;
    CFStringRef kCTForegroundColorAttributeName;
    CFStringRef kCTFontFamilyNameAttribute;
    CFStringRef kCTFontTraitsAttribute;
    CFStringRef kCTFontWeightTrait;
    CFStringRef kCTFontSymbolicTrait;
    /* CoreUI */
    bool (*CUISystemSymbolExists)(CFStringRef);
    lw_CGImageRef (*CUICopyTintedSystemSymbolImage)(CFStringRef, double, double, double, double,
                                                    double, double);
} lw_gfx_api_t;

static lw_gfx_api_t g_lw_gfx;

static void *lw_dlsym_any(void *handle, const char *name) {
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (!sym && handle)
        sym = dlsym(handle, name);
    return sym;
}

static CFStringRef lw_dlcfstr_any(void *handle, const char *name) {
    const CFStringRef *ptr = (const CFStringRef *)lw_dlsym_any(handle, name);
    return ptr ? *ptr : NULL;
}

static void lw_gfx_init(void) {
    if (g_lw_gfx.inited)
        return;
    g_lw_gfx.inited = 1;

    void *h_cg = dlopen("/System/Library/Frameworks/CoreGraphics.framework/CoreGraphics",
                        RTLD_LAZY | RTLD_LOCAL);
    void *h_ct =
        dlopen("/System/Library/Frameworks/CoreText.framework/CoreText", RTLD_LAZY | RTLD_LOCAL);
    void *h_cui =
        dlopen("/System/Library/PrivateFrameworks/CoreUI.framework/CoreUI", RTLD_LAZY | RTLD_LOCAL);

    g_lw_gfx.CGColorSpaceCreateDeviceRGB = lw_dlsym_any(h_cg, "CGColorSpaceCreateDeviceRGB");
    g_lw_gfx.CGColorSpaceRelease = lw_dlsym_any(h_cg, "CGColorSpaceRelease");
    g_lw_gfx.CGColorCreate = lw_dlsym_any(h_cg, "CGColorCreate");
    g_lw_gfx.CGColorRelease = lw_dlsym_any(h_cg, "CGColorRelease");
    g_lw_gfx.CGBitmapContextCreate = lw_dlsym_any(h_cg, "CGBitmapContextCreate");
    g_lw_gfx.CGContextRelease = lw_dlsym_any(h_cg, "CGContextRelease");
    g_lw_gfx.CGContextSaveGState = lw_dlsym_any(h_cg, "CGContextSaveGState");
    g_lw_gfx.CGContextRestoreGState = lw_dlsym_any(h_cg, "CGContextRestoreGState");
    g_lw_gfx.CGContextTranslateCTM = lw_dlsym_any(h_cg, "CGContextTranslateCTM");
    g_lw_gfx.CGContextScaleCTM = lw_dlsym_any(h_cg, "CGContextScaleCTM");
    g_lw_gfx.CGContextSetAllowsAntialiasing = lw_dlsym_any(h_cg, "CGContextSetAllowsAntialiasing");
    g_lw_gfx.CGContextSetShouldAntialias = lw_dlsym_any(h_cg, "CGContextSetShouldAntialias");
    g_lw_gfx.CGContextSetAllowsFontSmoothing =
        lw_dlsym_any(h_cg, "CGContextSetAllowsFontSmoothing");
    g_lw_gfx.CGContextSetShouldSmoothFonts = lw_dlsym_any(h_cg, "CGContextSetShouldSmoothFonts");
    g_lw_gfx.CGContextSetTextMatrix = lw_dlsym_any(h_cg, "CGContextSetTextMatrix");
    g_lw_gfx.CGContextSetTextPosition = lw_dlsym_any(h_cg, "CGContextSetTextPosition");
    g_lw_gfx.CGContextSetBlendMode = lw_dlsym_any(h_cg, "CGContextSetBlendMode");
    g_lw_gfx.CGContextDrawImage = lw_dlsym_any(h_cg, "CGContextDrawImage");
    g_lw_gfx.CGImageGetWidth = lw_dlsym_any(h_cg, "CGImageGetWidth");
    g_lw_gfx.CGImageGetHeight = lw_dlsym_any(h_cg, "CGImageGetHeight");
    g_lw_gfx.CGImageRelease = lw_dlsym_any(h_cg, "CGImageRelease");

    g_lw_gfx.CTFontDescriptorCreateWithAttributes =
        lw_dlsym_any(h_ct, "CTFontDescriptorCreateWithAttributes");
    g_lw_gfx.CTFontCreateWithFontDescriptor = lw_dlsym_any(h_ct, "CTFontCreateWithFontDescriptor");
    g_lw_gfx.CTFontCreateUIFontForLanguage = lw_dlsym_any(h_ct, "CTFontCreateUIFontForLanguage");
    g_lw_gfx.CTFontGetCapHeight = lw_dlsym_any(h_ct, "CTFontGetCapHeight");
    g_lw_gfx.CTLineCreateWithAttributedString =
        lw_dlsym_any(h_ct, "CTLineCreateWithAttributedString");
    g_lw_gfx.CTLineDraw = lw_dlsym_any(h_ct, "CTLineDraw");
    g_lw_gfx.CTLineGetTypographicBounds = lw_dlsym_any(h_ct, "CTLineGetTypographicBounds");
    g_lw_gfx.kCTFontAttributeName = lw_dlcfstr_any(h_ct, "kCTFontAttributeName");
    g_lw_gfx.kCTForegroundColorAttributeName =
        lw_dlcfstr_any(h_ct, "kCTForegroundColorAttributeName");
    g_lw_gfx.kCTFontFamilyNameAttribute = lw_dlcfstr_any(h_ct, "kCTFontFamilyNameAttribute");
    g_lw_gfx.kCTFontTraitsAttribute = lw_dlcfstr_any(h_ct, "kCTFontTraitsAttribute");
    g_lw_gfx.kCTFontWeightTrait = lw_dlcfstr_any(h_ct, "kCTFontWeightTrait");
    g_lw_gfx.kCTFontSymbolicTrait = lw_dlcfstr_any(h_ct, "kCTFontSymbolicTrait");

    g_lw_gfx.CUISystemSymbolExists = lw_dlsym_any(h_cui, "CUISystemSymbolExists");
    g_lw_gfx.CUICopyTintedSystemSymbolImage = lw_dlsym_any(h_cui, "CUICopyTintedSystemSymbolImage");
}

/* ---- Font & Symbol Caches ---- */

typedef enum {
    LW_FONT_CLOCK = 0,   /* 74pt Bold (Sonoma lock clock) */
    LW_FONT_DATE,        /* 19pt SemiBold (date above clock) */
    LW_FONT_USERNAME,    /* 18pt SemiBold (user display name) */
    LW_FONT_PLACEHOLDER, /* 13pt Medium (password placeholder) */
    LW_FONT_STATUS,      /* 12.5pt Medium (error / status pill) */
    LW_FONT_ACTION,      /* 12pt Medium (Sleep / Restart / Shut Down) */
    LW_FONT_HINT,        /* 11.5pt Medium (top-right cluster & hint) */
    LW_FONT_COUNT
} lw_font_id_t;

#define LW_SYM_CACHE_CAP 24

typedef struct lw_sym_entry {
    int used;
    char key[96];
    int w;
    int h;
    uint32_t *pixels; /* premultiplied BGRA8 */
} lw_sym_entry_t;

struct lw_render_ctx {
    int disp_w;
    int disp_h;
    int scale;
    int surf_w;
    int surf_h;
    int is_lock;
    uint32_t *static_buf; /* surf_w * surf_h premultiplied BGRA8 */
    lw_CGColorSpaceRef rgb_cs;
    lw_CTFontRef fonts[LW_FONT_COUNT];
    lw_sym_entry_t syms[LW_SYM_CACHE_CAP];
};

/* ---- Math & Premultiplied BGRA8 Pixel Blending Helpers ---- */

static inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline float smoothstepf(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline uint32_t blend_premul(uint32_t dst, uint32_t sr, uint32_t sg, uint32_t sb,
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

static inline void put_px_premul(uint8_t *base, size_t bpr, int W, int H, int x, int y, uint8_t sr,
                                 uint8_t sg, uint8_t sb, uint8_t sa) {
    if (x < 0 || y < 0 || x >= W || y >= H || sa == 0)
        return;
    uint32_t *row = (uint32_t *)(void *)(base + (size_t)y * bpr);
    row[x] = blend_premul(row[x], sr, sg, sb, sa);
}

static inline void put_px(uint8_t *base, size_t bpr, int W, int H, int x, int y, uint8_t r,
                          uint8_t g, uint8_t b, uint8_t a) {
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
    row[x] = blend_premul(row[x], sr, sg, sb, a);
}

/* ---- Anti-Aliased SDF Shapes (in pixel space, scaled from logical points) ---- */

static void draw_aa_circle_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
                              float rad, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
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
            float cov = clampf(rad - d + 0.5f, 0.0f, 1.0f);
            if (cov > 0.0f) {
                put_px(base, bpr, W, H, px, py, r, g, b, (uint8_t)(cov * (float)a + 0.5f));
            }
        }
    }
}

static void draw_aa_circle_shadow_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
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
            float t = (d <= rad) ? 1.0f : clampf(1.0f - (d - rad) / blur, 0.0f, 1.0f);
            float falloff = t * t * (3.0f - 2.0f * t);
            uint8_t sa = (uint8_t)(falloff * (float)max_a + 0.5f);
            if (sa > 0)
                put_px(base, bpr, W, H, px, py, 6, 10, 20, sa);
        }
    }
}

static void draw_aa_ring_specular_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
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
        float ny = clampf((dy / (outer + 0.001f)) * 0.5f + 0.5f, 0.0f, 1.0f);
        float alpha_f = lerpf((float)top_a, (float)bot_a, ny);
        for (int px = x0; px < x1; px++) {
            float dx = ((float)px + 0.5f) - cx;
            float d = sqrtf(dx * dx + dy * dy);
            float cov_out = clampf(outer - d + 0.5f, 0.0f, 1.0f);
            float cov_in = clampf(inner - d + 0.5f, 0.0f, 1.0f);
            float ring = cov_out - cov_in;
            if (ring > 0.0f) {
                put_px(base, bpr, W, H, px, py, r, g, b, (uint8_t)(ring * alpha_f + 0.5f));
            }
        }
    }
}

static float sdf_rounded_rect(float px, float py, float cx, float cy, float hx, float hy,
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

static void draw_aa_rrect_shadow_px(uint8_t *base, size_t bpr, int W, int H, float rx, float ry,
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
            float sdf = sdf_rounded_rect(fx, fy, cx, cy, hx, hy, rad);
            if (sdf >= blur)
                continue;
            float t = (sdf <= 0.0f) ? 1.0f : clampf(1.0f - sdf / blur, 0.0f, 1.0f);
            float falloff = t * t * (3.0f - 2.0f * t);
            uint8_t sa = (uint8_t)(falloff * (float)max_a + 0.5f);
            if (sa > 0)
                put_px(base, bpr, W, H, px, py, 6, 10, 20, sa);
        }
    }
}

static void draw_aa_rrect_glass_px(uint8_t *base, size_t bpr, int W, int H, float rx, float ry,
                                   float rw, float rh, float rad, float rim_px, uint8_t fr,
                                   uint8_t fg, uint8_t fb, uint8_t fa, uint8_t br, uint8_t bg,
                                   uint8_t bb, uint8_t top_ba, uint8_t bot_ba) {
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
        float ny = clampf((fy - ry) / (rh + 0.001f), 0.0f, 1.0f);
        float rim_a = lerpf((float)top_ba, (float)bot_ba, ny);
        /* Subtle top-down glass luminosity gradient inside pill */
        float sheen = (1.0f - ny) * 0.14f;
        uint8_t cr = (uint8_t)clampf((float)fr + (255.0f - (float)fr) * sheen + 0.5f, 0.0f, 255.0f);
        uint8_t cg = (uint8_t)clampf((float)fg + (255.0f - (float)fg) * sheen + 0.5f, 0.0f, 255.0f);
        uint8_t cb = (uint8_t)clampf((float)fb + (255.0f - (float)fb) * sheen + 0.5f, 0.0f, 255.0f);

        for (int px = x0; px < x1; px++) {
            float fx = (float)px + 0.5f;
            float sdf = sdf_rounded_rect(fx, fy, cx, cy, hx, hy, rad);
            if (sdf > 0.75f)
                continue;

            float cov = clampf(0.5f - sdf, 0.0f, 1.0f);
            if (fa > 0 && cov > 0.0f) {
                put_px(base, bpr, W, H, px, py, cr, cg, cb, (uint8_t)(cov * (float)fa + 0.5f));
            }
            if ((top_ba > 0 || bot_ba > 0) && sdf > -(rim_px + 0.75f)) {
                float cov_in = clampf(0.5f - (sdf + rim_px), 0.0f, 1.0f);
                float ring = cov - cov_in;
                if (ring > 0.0f) {
                    put_px(base, bpr, W, H, px, py, br, bg, bb, (uint8_t)(ring * rim_a + 0.5f));
                }
            }
        }
    }
}

/* ---- Atmospheric Twilight Mountain Horizon Wallpaper ----
 * Matches /Users/ariya/eden-os/desktop-mockup.jpeg and SkyLightServer desktop
 * so Login Screen -> Desktop transition is visually seamless. */

static inline float wp_hash_dither(uint32_t x, uint32_t y) {
    uint32_t h1 = (x * 374761393u + y * 668265263u) ^ 0x5bf03635u;
    h1 = (h1 ^ (h1 >> 13)) * 1274126177u;
    uint32_t h2 = (h1 ^ (h1 >> 16));
    float u1 = (float)(h2 & 0xFFu) * (1.0f / 255.0f);
    float u2 = (float)((h2 >> 8) & 0xFFu) * (1.0f / 255.0f);
    return (u1 + u2 - 1.0f) * 0.75f;
}

static float wp_ridge_fbm(float tx, float phase, float f1, float f2, float f3, float f4) {
    float s1 = sinf(tx * f1 + phase);
    float s2 = sinf(tx * f2 + phase * 1.73f + 0.8f);
    float s3 = sinf(tx * f3 + phase * 2.41f + 1.9f);
    float s4 = sinf(tx * f4 + phase * 3.17f + 0.4f);
    return 0.50f * s1 + 0.27f * s2 + 0.14f * (1.0f - fabsf(s3)) + 0.09f * s4;
}

static void bake_twilight_wallpaper_impl(uint32_t *dst_bgra, uint32_t w, uint32_t h,
                                         int apply_lock_scrim) {
    if (!dst_bgra || w == 0 || h == 0)
        return;

    /* Precompute 1D per-column tables (including sin/cos for sky wisps and
     * lock-scrim horizontal vignette) so the inner pixel loop executes with
     * zero transcendental calls and a single memory pass (P2-LIVE-78). */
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

        float p0 = wp_ridge_fbm(tx, 0.55f, 6.2f, 13.4f, 24.0f, 41.0f);
        r0[x] = 0.728f - 0.042f * edge_lift + 0.026f * p0 -
                0.020f * expf(-((tx - 0.22f) * (tx - 0.22f)) * 42.0f) -
                0.024f * expf(-((tx - 0.84f) * (tx - 0.84f)) * 34.0f);

        float p1 = wp_ridge_fbm(tx, 2.15f, 5.1f, 11.2f, 21.5f, 36.0f);
        r1[x] = 0.778f - 0.048f * edge_lift + 0.028f * p1 -
                0.032f * expf(-((tx - 0.14f) * (tx - 0.14f)) * 28.0f) -
                0.028f * expf(-((tx - 0.78f) * (tx - 0.78f)) * 26.0f);

        float p2 = wp_ridge_fbm(tx, 4.05f, 4.3f, 9.6f, 18.2f, 31.0f);
        r2[x] = 0.832f - 0.056f * edge_lift + 0.022f * p2 -
                0.026f * expf(-((tx - 0.08f) * (tx - 0.08f)) * 24.0f) -
                0.024f * expf(-((tx - 0.90f) * (tx - 0.90f)) * 22.0f);

        float p3 = wp_ridge_fbm(tx, 5.40f, 3.8f, 8.4f, 16.0f, 28.0f);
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
        {0.00f, 28.0f, 46.0f, 72.0f},    /* Deep twilight slate-navy zenith */
        {0.18f, 42.0f, 63.0f, 92.0f},    /* Upper slate-blue */
        {0.36f, 72.0f, 84.0f, 114.0f},   /* Muted steel-violet */
        {0.50f, 128.0f, 108.0f, 128.0f}, /* Dusky lavender-rose */
        {0.61f, 206.0f, 138.0f, 118.0f}, /* Soft twilight coral-peach */
        {0.71f, 240.0f, 174.0f, 118.0f}, /* Warm apricot-amber glow */
        {0.79f, 248.0f, 204.0f, 138.0f}, /* Bright golden horizon band */
        {1.00f, 232.0f, 172.0f, 124.0f}, /* Lower warm atmospheric scatter */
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
            float u = (span > 1e-5f) ? clampf((ty - kSkyStops[si].t) / span, 0.0f, 1.0f) : 0.0f;
            float ue = u * u * (3.0f - 2.0f * u);
            float k = 0.65f * u + 0.35f * ue;
            sky_r = lerpf(kSkyStops[si].r, kSkyStops[si + 1].r, k);
            sky_g = lerpf(kSkyStops[si].g, kSkyStops[si + 1].g, k);
            sky_b = lerpf(kSkyStops[si].b, kSkyStops[si + 1].b, k);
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
            apply_lock_scrim ? (0.42f + (1.0f - smoothstepf(0.0f, 0.25f, ty)) * 0.08f) : 0.0f;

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
                float cov = smoothstepf(r0[x] - aa_px, r0[x] + aa_px, ty);
                float depth = clampf((ty - r0[x]) * 7.5f, 0.0f, 1.0f);
                cr = lerpf(cr, lerpf(118.0f, 136.0f, depth), cov * 0.90f);
                cg = lerpf(cg, lerpf(92.0f, 106.0f, depth), cov * 0.90f);
                cb = lerpf(cb, lerpf(116.0f, 128.0f, depth), cov * 0.90f);
            }
            if (ty > r1[x] - aa_px) {
                float cov = smoothstepf(r1[x] - aa_px, r1[x] + aa_px, ty);
                float depth = clampf((ty - r1[x]) * 7.0f, 0.0f, 1.0f);
                cr = lerpf(cr, lerpf(74.0f, 92.0f, depth), cov * 0.95f);
                cg = lerpf(cg, lerpf(70.0f, 86.0f, depth), cov * 0.95f);
                cb = lerpf(cb, lerpf(104.0f, 118.0f, depth), cov * 0.95f);
            }
            if (ty > r2[x] - aa_px) {
                float cov = smoothstepf(r2[x] - aa_px, r2[x] + aa_px, ty);
                float depth = clampf((ty - r2[x]) * 6.5f, 0.0f, 1.0f);
                cr = lerpf(cr, lerpf(54.0f, 64.0f, depth), cov * 0.97f);
                cg = lerpf(cg, lerpf(58.0f, 68.0f, depth), cov * 0.97f);
                cb = lerpf(cb, lerpf(86.0f, 96.0f, depth), cov * 0.97f);
            }
            if (ty > r3[x] - aa_px) {
                float cov = smoothstepf(r3[x] - aa_px, r3[x] + aa_px, ty);
                float depth = clampf((ty - r3[x]) * 8.0f, 0.0f, 1.0f);
                cr = lerpf(cr, lerpf(38.0f, 30.0f, depth), cov);
                cg = lerpf(cg, lerpf(44.0f, 36.0f, depth), cov);
                cb = lerpf(cb, lerpf(68.0f, 58.0f, depth), cov);
            }

            float vig = 1.0f - 0.055f * (vig_x[x] + vy2 * 0.65f);
            float dither = wp_hash_dither(x, y);
            cr = clampf(cr * vig + dither, 0.0f, 255.0f);
            cg = clampf(cg * vig + dither, 0.0f, 255.0f);
            cb = clampf(cb * vig + dither, 0.0f, 255.0f);

            if (apply_lock_scrim) {
                float radial = clampf(scrim_vx2[x] + scrim_vy2, 0.0f, 1.5f);
                float darken = clampf(scrim_top + radial * 0.16f, 0.38f, 0.72f);
                cr = clampf(lerpf(cr, 10.0f, darken), 0.0f, 255.0f);
                cg = clampf(lerpf(cg, 14.0f, darken), 0.0f, 255.0f);
                cb = clampf(lerpf(cb, 24.0f, darken), 0.0f, 255.0f);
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

static void bake_twilight_wallpaper(uint32_t *dst_bgra, uint32_t w, uint32_t h) {
    bake_twilight_wallpaper_impl(dst_bgra, w, h, 0);
}

/* Lock Screen opaque twilight shield: renders the twilight wallpaper darkened
 * with a cool-slate vignette scrim at alpha=255 so no desktop content underneath
 * can bleed through while locked (P0-LIVE-6). */
static void bake_lock_scrim(uint32_t *dst_bgra, uint32_t w, uint32_t h) {
    bake_twilight_wallpaper_impl(dst_bgra, w, h, 1);
}

/* ---- CoreText + CoreGraphics Retina Typography ---- */

static lw_CTFontRef load_font_weighted(const char *family, double pt, double weight_trait,
                                       int bold_bit, uint32_t ui_fallback) {
    lw_CTFontRef f = NULL;
    if (g_lw_gfx.CTFontDescriptorCreateWithAttributes && g_lw_gfx.CTFontCreateWithFontDescriptor &&
        g_lw_gfx.kCTFontFamilyNameAttribute && g_lw_gfx.kCTFontTraitsAttribute &&
        g_lw_gfx.kCTFontWeightTrait && g_lw_gfx.kCTFontSymbolicTrait) {
        CFStringRef fam =
            CFStringCreateWithCString(kCFAllocatorDefault, family, kCFStringEncodingUTF8);
        if (fam) {
            CFNumberRef wnum =
                CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &weight_trait);
            uint32_t sym = bold_bit ? (1u << 1) : 0u; /* kCTFontTraitBold = 1 << 1 */
            CFNumberRef snum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &sym);
            if (wnum && snum) {
                const void *tkeys[2] = {g_lw_gfx.kCTFontWeightTrait, g_lw_gfx.kCTFontSymbolicTrait};
                const void *tvals[2] = {wnum, snum};
                CFDictionaryRef traits = CFDictionaryCreate(kCFAllocatorDefault, tkeys, tvals, 2,
                                                            &kCFTypeDictionaryKeyCallBacks,
                                                            &kCFTypeDictionaryValueCallBacks);
                if (traits) {
                    const void *akeys[2] = {g_lw_gfx.kCTFontFamilyNameAttribute,
                                            g_lw_gfx.kCTFontTraitsAttribute};
                    const void *avals[2] = {fam, traits};
                    CFDictionaryRef attrs = CFDictionaryCreate(kCFAllocatorDefault, akeys, avals, 2,
                                                               &kCFTypeDictionaryKeyCallBacks,
                                                               &kCFTypeDictionaryValueCallBacks);
                    if (attrs) {
                        lw_CTFontDescriptorRef desc =
                            g_lw_gfx.CTFontDescriptorCreateWithAttributes(attrs);
                        if (desc) {
                            f = g_lw_gfx.CTFontCreateWithFontDescriptor(desc, pt, NULL);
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
    if (!f && g_lw_gfx.CTFontCreateUIFontForLanguage) {
        f = g_lw_gfx.CTFontCreateUIFontForLanguage(ui_fallback, pt, NULL);
    }
    return f;
}

static double measure_text_pt(lw_render_ctx_t *r, lw_font_id_t fid, const char *utf8) {
    if (!r || !utf8 || !utf8[0] || fid >= LW_FONT_COUNT || !r->fonts[fid] ||
        !g_lw_gfx.kCTFontAttributeName || !g_lw_gfx.CTLineCreateWithAttributedString ||
        !g_lw_gfx.CTLineGetTypographicBounds)
        return 0.0;
    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (!cfStr)
        return 0.0;

    const void *keys[1] = {g_lw_gfx.kCTFontAttributeName};
    const void *vals[1] = {r->fonts[fid]};
    CFDictionaryRef attrs =
        CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 1, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs);
    lw_CTLineRef line = astr ? g_lw_gfx.CTLineCreateWithAttributedString(astr) : NULL;
    double w = 0.0;
    if (line) {
        w = g_lw_gfx.CTLineGetTypographicBounds(line, NULL, NULL, NULL);
        CFRelease(line);
    }
    if (astr)
        CFRelease(astr);
    if (attrs)
        CFRelease(attrs);
    CFRelease(cfStr);
    /* Fonts are created at physical pixel size (pt * r->scale); return logical points. */
    return hm_px_to_pt(w, (double)r->scale);
}

/* Draw a CoreText line at physical pixel origin (x_px, baseline_y_px) using an
 * identity CTM + TranslateCTM + SetTextPosition(0, 0) so Onyx2D/CoreText never
 * double-scales or clips text at 2x HiDPI (matching SystemUIServer.m). */
static void draw_text_line_cg(lw_render_ctx_t *r, lw_CGContextRef ctx, lw_font_id_t fid,
                              const char *utf8, double x_px, double baseline_y_px, uint8_t cr,
                              uint8_t cg, uint8_t cb, uint8_t ca) {
    if (!r || !ctx || !utf8 || !utf8[0] || ca == 0 || !r->fonts[fid] || !g_lw_gfx.CGColorCreate ||
        !g_lw_gfx.CGColorRelease || !g_lw_gfx.CTLineCreateWithAttributedString ||
        !g_lw_gfx.CTLineDraw || !g_lw_gfx.kCTFontAttributeName ||
        !g_lw_gfx.kCTForegroundColorAttributeName)
        return;

    double rgba[4] = {(double)cr / 255.0, (double)cg / 255.0, (double)cb / 255.0,
                      (double)ca / 255.0};
    lw_CGColorRef color = g_lw_gfx.CGColorCreate(r->rgb_cs, rgba);
    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (cfStr && color) {
        const void *keys[2] = {g_lw_gfx.kCTFontAttributeName,
                               g_lw_gfx.kCTForegroundColorAttributeName};
        const void *vals[2] = {r->fonts[fid], color};
        CFDictionaryRef attrs =
            CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks,
                               &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs);
        lw_CTLineRef line = astr ? g_lw_gfx.CTLineCreateWithAttributedString(astr) : NULL;
        if (line) {
            static const lw_CGAffineTransform_t kIdent = {1.0, 0.0, 0.0, 1.0, 0.0, 0.0};
            if (g_lw_gfx.CGContextSaveGState)
                g_lw_gfx.CGContextSaveGState(ctx);
            if (g_lw_gfx.CGContextTranslateCTM) {
                g_lw_gfx.CGContextTranslateCTM(ctx, x_px, baseline_y_px);
                if (g_lw_gfx.CGContextSetTextMatrix)
                    g_lw_gfx.CGContextSetTextMatrix(ctx, kIdent);
                if (g_lw_gfx.CGContextSetTextPosition)
                    g_lw_gfx.CGContextSetTextPosition(ctx, 0.0, 0.0);
            } else {
                if (g_lw_gfx.CGContextSetTextMatrix)
                    g_lw_gfx.CGContextSetTextMatrix(ctx, kIdent);
                if (g_lw_gfx.CGContextSetTextPosition)
                    g_lw_gfx.CGContextSetTextPosition(ctx, x_px, baseline_y_px);
            }
            g_lw_gfx.CTLineDraw(line, ctx);
            if (g_lw_gfx.CGContextRestoreGState)
                g_lw_gfx.CGContextRestoreGState(ctx);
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
        g_lw_gfx.CGColorRelease(color);
}

/* Draw UTF-8 text vertically centered in top-down box [box_y_pt, box_y_pt + box_h_pt].
 * align: 0 = left at x_pt, 1 = centered in [x_pt, x_pt + box_w_pt], 2 = right-aligned.
 * shadow_strength: 0 = none, 1 = subtle UI shadow, 2 = lush clock shadow. */
static void draw_text_pt(lw_render_ctx_t *r, uint8_t *base, size_t bpr, int W_px, int H_px,
                         lw_font_id_t fid, const char *utf8, int x_pt, int box_y_pt, int box_w_pt,
                         int box_h_pt, int align, int shadow_strength, uint8_t cr, uint8_t cg,
                         uint8_t cb, uint8_t ca) {
    if (!r || !base || !utf8 || !utf8[0] || ca == 0 || !r->fonts[fid] || !r->rgb_cs ||
        !g_lw_gfx.CGBitmapContextCreate || !g_lw_gfx.CGContextRelease)
        return;

    lw_CGContextRef ctx = g_lw_gfx.CGBitmapContextCreate(base, (size_t)W_px, (size_t)H_px, 8, bpr,
                                                         r->rgb_cs, LW_CG_BITMAP_BGRA_PREMUL);
    if (!ctx)
        return;

    /* Keep identity CTM: fonts are sized at physical pixels (pt * r->scale) so
     * CoreText/Onyx2D positions and clips identically at 1x and 2x HiDPI. */
    if (g_lw_gfx.CGContextSetAllowsAntialiasing)
        g_lw_gfx.CGContextSetAllowsAntialiasing(ctx, true);
    if (g_lw_gfx.CGContextSetShouldAntialias)
        g_lw_gfx.CGContextSetShouldAntialias(ctx, true);
    if (g_lw_gfx.CGContextSetAllowsFontSmoothing)
        g_lw_gfx.CGContextSetAllowsFontSmoothing(ctx, true);
    if (g_lw_gfx.CGContextSetShouldSmoothFonts)
        g_lw_gfx.CGContextSetShouldSmoothFonts(ctx, true);

    double sc = (double)r->scale;
    double tw = measure_text_pt(r, fid, utf8);
    double draw_x = (double)x_pt;
    if (align == 1)
        draw_x = (double)x_pt + ((double)box_w_pt - tw) * 0.5;
    else if (align == 2)
        draw_x = (double)(x_pt + box_w_pt) - tw;
    double draw_x_px = draw_x * sc;

    double capH_px =
        g_lw_gfx.CTFontGetCapHeight ? g_lw_gfx.CTFontGetCapHeight(r->fonts[fid]) : (12.0 * sc);
    if (capH_px <= 1.0)
        capH_px = 12.0 * sc;
    double box_bottom_cg_px = (double)H_px - (double)(box_y_pt + box_h_pt) * sc;
    double baseline_y_px = floor(box_bottom_cg_px + ((double)box_h_pt * sc - capH_px) * 0.5 + 0.5);

    if (shadow_strength >= 2) {
        /* Multi-tap soft ambient drop shadow for large luminous Sonoma clock */
        draw_text_line_cg(r, ctx, fid, utf8, draw_x_px - 1.5 * sc, baseline_y_px - 3.0 * sc, 6, 10,
                          22, 26);
        draw_text_line_cg(r, ctx, fid, utf8, draw_x_px + 1.5 * sc, baseline_y_px - 3.0 * sc, 6, 10,
                          22, 26);
        draw_text_line_cg(r, ctx, fid, utf8, draw_x_px, baseline_y_px - 4.0 * sc, 6, 10, 22, 30);
        draw_text_line_cg(r, ctx, fid, utf8, draw_x_px, baseline_y_px - 2.0 * sc, 6, 10, 22, 46);
    } else if (shadow_strength == 1) {
        draw_text_line_cg(r, ctx, fid, utf8, draw_x_px, baseline_y_px - 1.5 * sc, 6, 10, 22, 54);
        draw_text_line_cg(r, ctx, fid, utf8, draw_x_px, baseline_y_px - 0.8 * sc, 6, 10, 22, 42);
    }

    draw_text_line_cg(r, ctx, fid, utf8, draw_x_px, baseline_y_px, cr, cg, cb, ca);
    g_lw_gfx.CGContextRelease(ctx);
}

/* ---- CoreUI Vector System Symbol Cache & Blitter ---- */

static lw_sym_entry_t *get_cached_symbol(lw_render_ctx_t *r, const char *sym_name, double pt_size,
                                         uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
    if (!r || !sym_name || !sym_name[0] || ca == 0 || !r->rgb_cs ||
        !g_lw_gfx.CUISystemSymbolExists || !g_lw_gfx.CUICopyTintedSystemSymbolImage ||
        !g_lw_gfx.CGImageGetWidth || !g_lw_gfx.CGImageGetHeight || !g_lw_gfx.CGImageRelease ||
        !g_lw_gfx.CGBitmapContextCreate || !g_lw_gfx.CGContextDrawImage ||
        !g_lw_gfx.CGContextRelease)
        return NULL;
    char key[96];
    snprintf(key, sizeof(key), "%s|%.1f|%d|%02x%02x%02x%02x", sym_name, pt_size, r->scale, cr, cg,
             cb, ca);

    int empty = -1;
    for (int i = 0; i < LW_SYM_CACHE_CAP; i++) {
        if (r->syms[i].used && strcmp(r->syms[i].key, key) == 0)
            return &r->syms[i];
        if (!r->syms[i].used && empty < 0)
            empty = i;
    }

    CFStringRef cfName =
        CFStringCreateWithCString(kCFAllocatorDefault, sym_name, kCFStringEncodingUTF8);
    if (!cfName)
        return NULL;
    if (!g_lw_gfx.CUISystemSymbolExists(cfName)) {
        CFRelease(cfName);
        return NULL;
    }

    lw_CGImageRef img = g_lw_gfx.CUICopyTintedSystemSymbolImage(
        cfName, pt_size, (double)r->scale, (double)cr / 255.0, (double)cg / 255.0,
        (double)cb / 255.0, (double)ca / 255.0);
    CFRelease(cfName);
    if (!img)
        return NULL;

    int iw = (int)g_lw_gfx.CGImageGetWidth(img);
    int ih = (int)g_lw_gfx.CGImageGetHeight(img);
    if (iw <= 0 || ih <= 0) {
        g_lw_gfx.CGImageRelease(img);
        return NULL;
    }

    uint32_t *pix = (uint32_t *)calloc((size_t)iw * (size_t)ih, sizeof(uint32_t));
    if (!pix) {
        g_lw_gfx.CGImageRelease(img);
        return NULL;
    }

    lw_CGContextRef ctx = g_lw_gfx.CGBitmapContextCreate(
        pix, (size_t)iw, (size_t)ih, 8, (size_t)iw * 4, r->rgb_cs, LW_CG_BITMAP_BGRA_PREMUL);
    if (!ctx) {
        free(pix);
        g_lw_gfx.CGImageRelease(img);
        return NULL;
    }
    if (g_lw_gfx.CGContextSetBlendMode)
        g_lw_gfx.CGContextSetBlendMode(ctx, LW_CG_BLEND_MODE_COPY);
    lw_CGRect_t draw_r = {0.0, 0.0, (double)iw, (double)ih};
    g_lw_gfx.CGContextDrawImage(ctx, draw_r, img);
    g_lw_gfx.CGContextRelease(ctx);
    g_lw_gfx.CGImageRelease(img);

    int slot = (empty >= 0) ? empty : (LW_SYM_CACHE_CAP - 1);
    free(r->syms[slot].pixels);
    r->syms[slot].used = 1;
    strncpy(r->syms[slot].key, key, sizeof(r->syms[slot].key) - 1);
    r->syms[slot].key[sizeof(r->syms[slot].key) - 1] = '\0';
    r->syms[slot].w = iw;
    r->syms[slot].h = ih;
    r->syms[slot].pixels = pix;
    return &r->syms[slot];
}

static int draw_symbol_centered_pt(lw_render_ctx_t *r, uint8_t *base, size_t bpr, int W_px,
                                   int H_px, int cx_pt, int cy_pt, const char *sym_name,
                                   double pt_size, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca,
                                   int with_shadow) {
    lw_sym_entry_t *sym = get_cached_symbol(r, sym_name, pt_size, cr, cg, cb, ca);
    if (!sym || !sym->pixels)
        return 0;

    int dx0 = cx_pt * r->scale - sym->w / 2;
    int dy0 = cy_pt * r->scale - sym->h / 2;

    if (with_shadow) {
        lw_sym_entry_t *shd = get_cached_symbol(r, sym_name, pt_size, 8, 12, 22, 68);
        if (shd && shd->pixels) {
            int sdy = dy0 + r->scale;
            for (int y = 0; y < shd->h; y++) {
                int py = sdy + y;
                if (py < 0 || py >= H_px)
                    continue;
                const uint32_t *srow = shd->pixels + (size_t)y * (size_t)shd->w;
                for (int x = 0; x < shd->w; x++) {
                    uint32_t sp = srow[x];
                    uint32_t sa = (sp >> 24) & 0xffu;
                    if (sa > 0) {
                        put_px_premul(base, bpr, W_px, H_px, dx0 + x, py,
                                      (uint8_t)((sp >> 16) & 0xffu), (uint8_t)((sp >> 8) & 0xffu),
                                      (uint8_t)(sp & 0xffu), (uint8_t)sa);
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
                put_px_premul(base, bpr, W_px, H_px, dx0 + x, py, (uint8_t)((sp >> 16) & 0xffu),
                              (uint8_t)((sp >> 8) & 0xffu), (uint8_t)(sp & 0xffu), (uint8_t)sa);
            }
        }
    }
    return 1;
}

/* ---- Public API ---- */

/* Process-wide font cache keyed by scale (1x vs 2x) so repeated Lock/Unlock
 * cycles never release/recreate underlying Onyx2D FreeType font handles. */
static lw_CTFontRef g_lw_font_cache[2][LW_FONT_COUNT];
static int g_lw_font_cache_init[2];

lw_render_ctx_t *lw_render_create(int disp_w, int disp_h, int scale, int is_lock) {
    if (disp_w <= 0 || disp_h <= 0)
        return NULL;
    int s = (int)llround(hm_clamp_scale((double)scale));
    if (s < 1)
        s = 1;
    if (s > 2)
        s = 2;

    lw_gfx_init();

    lw_render_ctx_t *r = (lw_render_ctx_t *)calloc(1, sizeof(*r));
    if (!r)
        return NULL;

    r->disp_w = disp_w;
    r->disp_h = disp_h;
    r->scale = s;
    r->surf_w = hm_pt_to_px((double)disp_w, (double)s);
    r->surf_h = hm_pt_to_px((double)disp_h, (double)s);
    r->is_lock = is_lock ? 1 : 0;

    r->static_buf = (uint32_t *)calloc((size_t)r->surf_w * (size_t)r->surf_h, sizeof(uint32_t));
    if (!r->static_buf) {
        free(r);
        return NULL;
    }

    r->rgb_cs =
        g_lw_gfx.CGColorSpaceCreateDeviceRGB ? g_lw_gfx.CGColorSpaceCreateDeviceRGB() : NULL;
    /* Sonoma/Sequoia typography hierarchy at physical pixel sizes (pt * scale)
     * so CTLineDraw runs with an identity CTM and never double-offsets or clips
     * at 2x Retina (matching SystemUIServer.m). */
    int sidx = (s >= 2) ? 1 : 0;
    if (!g_lw_font_cache_init[sidx]) {
        double fs = (double)s;
        g_lw_font_cache[sidx][LW_FONT_CLOCK] =
            load_font_weighted("Inter Display", 78.0 * fs, 0.40, 1, 3);
        g_lw_font_cache[sidx][LW_FONT_DATE] =
            load_font_weighted("Inter Display", 19.0 * fs, 0.30, 0, 3);
        g_lw_font_cache[sidx][LW_FONT_USERNAME] =
            load_font_weighted("Inter Display", 18.0 * fs, 0.30, 0, 3);
        g_lw_font_cache[sidx][LW_FONT_PLACEHOLDER] =
            load_font_weighted("Inter", HM_FONT_BODY_PT * fs, 0.20, 0, 2);
        g_lw_font_cache[sidx][LW_FONT_STATUS] = load_font_weighted("Inter", 12.5 * fs, 0.20, 0, 2);
        g_lw_font_cache[sidx][LW_FONT_ACTION] = load_font_weighted("Inter", 12.0 * fs, 0.20, 0, 2);
        g_lw_font_cache[sidx][LW_FONT_HINT] = load_font_weighted("Inter", 11.5 * fs, 0.20, 0, 2);
        g_lw_font_cache_init[sidx] = 1;
    }
    for (int i = 0; i < LW_FONT_COUNT; i++) {
        r->fonts[i] = g_lw_font_cache[sidx][i];
    }

    return r;
}

void lw_render_destroy(lw_render_ctx_t *r) {
    if (!r)
        return;
    for (int i = 0; i < LW_SYM_CACHE_CAP; i++) {
        free(r->syms[i].pixels);
    }
    if (r->rgb_cs && g_lw_gfx.CGColorSpaceRelease)
        g_lw_gfx.CGColorSpaceRelease(r->rgb_cs);
    free(r->static_buf);
    free(r);
}

void lw_render_compute_layout(int disp_w, int disp_h, lw_rect_t *r_clock, lw_rect_t *r_pass,
                              lw_rect_t *r_submit, lw_rect_t *r_sleep, lw_rect_t *r_restart,
                              lw_rect_t *r_shutdown, lw_rect_t *r_status) {
    int W = disp_w;
    int H = disp_h;
    int cx = W / 2;

    /* Top-center Sonoma/Sequoia date + 78pt clock in logical points */
    int clock_w = (W >= 520) ? 480 : (W - 2 * (int)HM_SPACING_LG_PT);
    int clock_y = (H * 9) / 100;
    if (clock_y < 52)
        clock_y = 52;
    *r_clock = (lw_rect_t){cx - clock_w / 2, clock_y, clock_w, 136};

    /* Center-lower password pill (236x36pt full capsule, >= HM_MIN_HIT_TARGET_PT) */
    int pill_w = 236;
    int pill_h = 36;
    int pill_y = (H * 65) / 100;
    if (pill_y + 150 > H)
        pill_y = H - 150;
    int status_w = (W >= 420) ? 380 : (W - 2 * (int)HM_SPACING_LG_PT);
    *r_pass = (lw_rect_t){cx - pill_w / 2, pill_y, pill_w, pill_h};
    *r_submit = (lw_rect_t){r_pass->x + pill_w - 32, pill_y + 3, 30, 30};
    *r_status =
        (lw_rect_t){cx - status_w / 2, pill_y + pill_h + (int)HM_SPACING_MD_PT, status_w, 30};

    /* Bottom 3-button power action bar (Sleep / Restart / Shut Down) */
    int btn_w = 82;
    int btn_h = 68;
    int gap = (int)HM_SPACING_XL_PT - 2;
    int total_w = 3 * btn_w + 2 * gap;
    int bx0 = cx - total_w / 2;
    int btn_y = H - 90;
    *r_sleep = (lw_rect_t){bx0, btn_y, btn_w, btn_h};
    *r_restart = (lw_rect_t){bx0 + btn_w + gap, btn_y, btn_w, btn_h};
    *r_shutdown = (lw_rect_t){bx0 + 2 * (btn_w + gap), btn_y, btn_w, btn_h};
}

/* Draw frosted glass user avatar badge + CoreUI symbol + display name into static_buf */
static void bake_avatar_and_identity(lw_render_ctx_t *r, const lw_render_frame_params_t *p) {
    uint8_t *base = (uint8_t *)r->static_buf;
    size_t bpr = (size_t)r->surf_w * 4;
    int W_px = r->surf_w;
    int H_px = r->surf_h;
    int s = r->scale;

    int cx_pt = p->disp_w / 2;
    int avatar_rad_pt = 44; /* 88pt diameter frosted circular avatar */
    int acy_pt = p->r_pass.y - 88;

    float acx = (float)cx_pt * (float)s;
    float acy = (float)acy_pt * (float)s;
    float arad = (float)avatar_rad_pt * (float)s;

    /* 1. Soft diffused drop shadow below avatar */
    draw_aa_circle_shadow_px(base, bpr, W_px, H_px, acx, acy + 5.0f * (float)s,
                             arad - 1.0f * (float)s, 14.0f * (float)s, 84);

    /* 2. Frosted circular avatar badge with radial twilight-glass lighting gradient */
    int x0 = (int)floorf(acx - arad - 1.5f);
    int x1 = (int)ceilf(acx + arad + 1.5f);
    int y0 = (int)floorf(acy - arad - 1.5f);
    int y1 = (int)ceilf(acy + arad + 1.5f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W_px)
        x1 = W_px;
    if (y1 > H_px)
        y1 = H_px;

    float hi_cx = acx - arad * 0.28f;
    float hi_cy = acy - arad * 0.34f;

    for (int py = y0; py < y1; py++) {
        float fy = (float)py + 0.5f;
        float dy = fy - acy;
        float ny = clampf((dy / arad) * 0.5f + 0.5f, 0.0f, 1.0f);
        for (int px = x0; px < x1; px++) {
            float fx = (float)px + 0.5f;
            float dx = fx - acx;
            float d = sqrtf(dx * dx + dy * dy);
            float cov = clampf(arad - d + 0.5f, 0.0f, 1.0f);
            if (cov <= 0.0f)
                continue;

            float hdx = fx - hi_cx;
            float hdy = fy - hi_cy;
            float hd = sqrtf(hdx * hdx + hdy * hdy) / (arad * 1.45f);
            float glow = clampf(1.0f - hd, 0.0f, 1.0f);
            glow = glow * glow;

            /* Luminous frosted indigo-slate radial glass gradient */
            float gr = lerpf(118.0f, 72.0f, ny) + glow * 54.0f;
            float gg = lerpf(134.0f, 88.0f, ny) + glow * 56.0f;
            float gb = lerpf(168.0f, 126.0f, ny) + glow * 52.0f;
            uint8_t ga = (uint8_t)(cov * 168.0f + 0.5f);

            put_px(base, bpr, W_px, H_px, px, py, (uint8_t)clampf(gr + 0.5f, 0.0f, 255.0f),
                   (uint8_t)clampf(gg + 0.5f, 0.0f, 255.0f),
                   (uint8_t)clampf(gb + 0.5f, 0.0f, 255.0f), ga);
        }
    }

    /* 3. Crisp 1px top-lit translucent specular outer ring */
    draw_aa_ring_specular_px(base, bpr, W_px, H_px, acx, acy, arad, 1.25f * (float)s, 255, 255, 255,
                             168, 64);

    /* 4. Centered crisp CoreUI vector symbol (person.fill -> person.circle) */
    if (!draw_symbol_centered_pt(r, base, bpr, W_px, H_px, cx_pt, acy_pt, "person.fill", 48.0, 255,
                                 255, 255, 240, 1)) {
        (void)draw_symbol_centered_pt(r, base, bpr, W_px, H_px, cx_pt, acy_pt, "person.circle",
                                      56.0, 255, 255, 255, 236, 1);
    }

    /* 5. Clean 18pt Semibold user display name centered below avatar */
    const char *name = (p->display_name && p->display_name[0])
                           ? p->display_name
                           : ((p->username && p->username[0]) ? p->username : "User");
    draw_text_pt(r, base, bpr, W_px, H_px, LW_FONT_USERNAME, name, cx_pt - 180, p->r_pass.y - 34,
                 360, 26, 1, 1, 255, 255, 255, 248);
}

/* Draw minimal macOS Lock Screen top-right status cluster:
 * Hostname + CoreUI wifi + CoreUI battery.100 + subtle US keyboard badge. */
static void bake_top_right_status_cluster(lw_render_ctx_t *r, const lw_render_frame_params_t *p) {
    uint8_t *base = (uint8_t *)r->static_buf;
    size_t bpr = (size_t)r->surf_w * 4;
    int W_px = r->surf_w;
    int H_px = r->surf_h;
    int s = r->scale;

    int cy_pt = 22;
    int rx = p->disp_w - 20;

    /* 1. Subtle "US" keyboard input pill (26x17pt, 1px translucent rim) */
    int kb_w = 26, kb_h = 17;
    rx -= kb_w;
    draw_aa_rrect_glass_px(base, bpr, W_px, H_px, (float)rx * (float)s,
                           (float)(cy_pt - kb_h / 2) * (float)s, (float)kb_w * (float)s,
                           (float)kb_h * (float)s, 4.0f * (float)s, 1.0f * (float)s, 255, 255, 255,
                           26, 255, 255, 255, 130, 96);
    draw_text_pt(r, base, bpr, W_px, H_px, LW_FONT_HINT, "US", rx, cy_pt - kb_h / 2, kb_w, kb_h, 1,
                 0, 255, 255, 255, 232);
    rx -= 14;

    /* 2. CoreUI battery.100 icon */
    rx -= 12;
    (void)draw_symbol_centered_pt(r, base, bpr, W_px, H_px, rx, cy_pt, "battery.100", 16.5, 255,
                                  255, 255, 232, 1);
    rx -= 24;

    /* 3. CoreUI wifi icon */
    (void)draw_symbol_centered_pt(r, base, bpr, W_px, H_px, rx, cy_pt, "wifi", 15.5, 255, 255, 255,
                                  232, 1);
    rx -= 18;

    /* 4. Subtle hostname label */
    const char *host = (p->hostname && p->hostname[0]) ? p->hostname : "EdenOS";
    int hw = (int)ceil(measure_text_pt(r, LW_FONT_HINT, host)) + 6;
    if (hw > 160)
        hw = 160;
    rx -= hw;
    draw_text_pt(r, base, bpr, W_px, H_px, LW_FONT_HINT, host, rx, cy_pt - 9, hw, 18, 2, 1, 255,
                 255, 255, 206);
}

/* ---- Desktop Wallpaper Loader (matches SkyLightServer / eden-wallpaper) ---- */
#define LW_WP_HELPER_BIN "/usr/libexec/eden-wallpaper"
#define LW_WP_REPLY_MAGIC 0x4C445057u /* "WPDL" */
#define LW_WP_REPLY_VERSION 1u
#define LW_WP_STATUS_OK 0u
#define LW_WP_TIMEOUT_MS 10000

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t status;
    uint32_t width;
    uint32_t height;
} lw_wp_reply_t;

static long long lw_wp_mono_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + (long long)ts.tv_nsec / 1000000LL;
}

static int lw_wp_read_exact(int fd, void *buf, size_t len, long long deadline_ms) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < len) {
        long long now = lw_wp_mono_ms();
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

static int lw_load_desktop_wallpaper(const char *username, uint32_t *dst_bgra, uint32_t w,
                                     uint32_t h) {
    if (!dst_bgra || w == 0 || h == 0 || access(LW_WP_HELPER_BIN, X_OK) != 0)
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
    char *argv[] = {(char *)LW_WP_HELPER_BIN, (char *)"--width", wstr, (char *)"--height", hstr,
                    (char *)"--pref",         pref,              NULL};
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
        execve(LW_WP_HELPER_BIN, argv, envp);
        _exit(127);
    }

    close(pfd[1]);
    long long deadline = lw_wp_mono_ms() + LW_WP_TIMEOUT_MS;
    lw_wp_reply_t rep;
    memset(&rep, 0, sizeof(rep));
    int ok = 0;
    if (lw_wp_read_exact(pfd[0], &rep, sizeof(rep), deadline) && rep.magic == LW_WP_REPLY_MAGIC &&
        rep.version == LW_WP_REPLY_VERSION && rep.status == LW_WP_STATUS_OK && rep.width == w &&
        rep.height == h &&
        lw_wp_read_exact(pfd[0], dst_bgra, (size_t)w * (size_t)h * sizeof(uint32_t), deadline)) {
        ok = 1;
    }
    close(pfd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
    }
    return ok;
}

static void lw_apply_lock_vignette(uint32_t *bgra, uint32_t w, uint32_t h) {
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

void lw_render_bake_static(lw_render_ctx_t *r, const lw_render_frame_params_t *p) {
    if (!r || !r->static_buf || !p)
        return;

    int loaded = lw_load_desktop_wallpaper(p->username, r->static_buf, (uint32_t)r->surf_w,
                                           (uint32_t)r->surf_h);
    if (loaded) {
        if (r->is_lock) {
            lw_apply_lock_vignette(r->static_buf, (uint32_t)r->surf_w, (uint32_t)r->surf_h);
        }
        bake_top_right_status_cluster(r, p);
    } else if (r->is_lock) {
        bake_lock_scrim(r->static_buf, (uint32_t)r->surf_w, (uint32_t)r->surf_h);
        bake_top_right_status_cluster(r, p);
    } else {
        bake_twilight_wallpaper(r->static_buf, (uint32_t)r->surf_w, (uint32_t)r->surf_h);
        bake_top_right_status_cluster(r, p);
    }

    bake_avatar_and_identity(r, p);
}

static void draw_power_button(lw_render_ctx_t *r, uint8_t *base, size_t bpr, int W_px, int H_px,
                              lw_rect_t rect, const char *sym_name, const char *label, int hover) {
    int s = r->scale;
    int cx_pt = rect.x + rect.w / 2;
    int cy_pt = rect.y + 21;
    float cx = (float)cx_pt * (float)s;
    float cy = (float)cy_pt * (float)s;
    float rad = 19.0f * (float)s; /* 38pt diameter frosted circular button */

    /* Soft ambient shadow */
    draw_aa_circle_shadow_px(base, bpr, W_px, H_px, cx, cy + 2.5f * (float)s, rad - 1.0f * (float)s,
                             6.5f * (float)s, 58);

    /* Subtle hover glow ring */
    if (hover) {
        draw_aa_circle_px(base, bpr, W_px, H_px, cx, cy, rad + 2.5f * (float)s, 255, 255, 255, 44);
    }

    /* Frosted translucent button fill + 1px specular rim */
    draw_aa_circle_px(base, bpr, W_px, H_px, cx, cy, rad, 255, 255, 255, hover ? 86 : 44);
    draw_aa_ring_specular_px(base, bpr, W_px, H_px, cx, cy, rad, 1.0f * (float)s, 255, 255, 255,
                             hover ? 195 : 132, hover ? 105 : 54);

    /* Crisp CoreUI vector symbol centered inside button */
    (void)draw_symbol_centered_pt(r, base, bpr, W_px, H_px, cx_pt, cy_pt, sym_name, 16.5, 255, 255,
                                  255, hover ? 255 : 238, 0);

    /* Crisp 12pt Medium label centered beneath button */
    draw_text_pt(r, base, bpr, W_px, H_px, LW_FONT_ACTION, label, rect.x - 10, rect.y + 46,
                 rect.w + 20, 18, 1, 1, 255, 255, 255, hover ? 255 : 226);
}

void lw_render_region(lw_render_ctx_t *r, uint8_t *surf_base, size_t surf_bpr, int surf_w_px,
                      int surf_h_px, const lw_render_frame_params_t *p, int rx0, int ry0, int rx1,
                      int ry1) {
    if (!r || !r->static_buf || !surf_base || !p)
        return;

    int W = p->disp_w;
    int H = p->disp_h;
    int s = r->scale;

    if (rx0 < 0)
        rx0 = 0;
    if (ry0 < 0)
        ry0 = 0;
    if (rx1 > W)
        rx1 = W;
    if (ry1 > H)
        ry1 = H;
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

    /* Fast row-copy of cached static backdrop + avatar + name + status cluster */
    size_t row_bytes = (size_t)(px1 - px0) * 4;
    for (int py = py0; py < py1; py++) {
        memcpy(surf_base + (size_t)py * surf_bpr + (size_t)px0 * 4,
               &r->static_buf[(size_t)py * (size_t)r->surf_w + (size_t)px0], row_bytes);
    }

    int cx = W / 2;

    /* 1. Top-center Sonoma/Sequoia date + 78pt luminous bold clock */
    if (ry0 < p->r_clock.y + p->r_clock.h && ry1 > p->r_clock.y) {
        if (p->date_str && p->date_str[0]) {
            draw_text_pt(r, surf_base, surf_bpr, surf_w_px, surf_h_px, LW_FONT_DATE, p->date_str,
                         p->r_clock.x, p->r_clock.y + 6, p->r_clock.w, 24, 1, 1, 255, 255, 255,
                         236);
        }
        if (p->time_str && p->time_str[0]) {
            draw_text_pt(r, surf_base, surf_bpr, surf_w_px, surf_h_px, LW_FONT_CLOCK, p->time_str,
                         p->r_clock.x, p->r_clock.y + 28, p->r_clock.w, 88, 1, 2, 255, 255, 255,
                         252);
        }
    }

    /* 2. Frosted glass capsule password pill (with damped spring-shake offset) */
    int fx = p->r_pass.x + p->shake_dx;
    int fy = p->r_pass.y;
    int fw = p->r_pass.w;
    int fh = p->r_pass.h;
    if (ry0 < fy + fh + 16 && ry1 > fy - 16) {
        float fx_px = (float)fx * (float)s;
        float fy_px = (float)fy * (float)s;
        float fw_px = (float)fw * (float)s;
        float fh_px = (float)fh * (float)s;
        float fr_px = fh_px * 0.5f;

        /* Soft drop shadow beneath pill */
        draw_aa_rrect_shadow_px(surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px,
                                fy_px + 3.0f * (float)s, fw_px, fh_px, fr_px, 10.0f * (float)s, 68);

        /* Subtle outer focus glow ring when focused */
        if (p->pass_focused) {
            draw_aa_rrect_glass_px(
                surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px - 2.0f * (float)s,
                fy_px - 2.0f * (float)s, fw_px + 4.0f * (float)s, fh_px + 4.0f * (float)s,
                fr_px + 2.0f * (float)s, 2.0f * (float)s, 0, 0, 0, 0, 175, 210, 255, 86, 62);
        }

        /* Translucent frosted glass capsule + crisp 1px specular rim */
        draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px, fy_px, fw_px,
                               fh_px, fr_px, 1.0f * (float)s, 255, 255, 255, p->is_lock ? 50 : 56,
                               255, 255, 255, 138, 72);

        int caret_x_pt = fx + 16;
        if (p->pass_len == 0) {
            const char *ph = "Enter Password";
            draw_text_pt(r, surf_base, surf_bpr, surf_w_px, surf_h_px, LW_FONT_PLACEHOLDER, ph,
                         fx + 16, fy, fw - 48, fh, 0, 0, 255, 255, 255, 178);
            caret_x_pt = fx + 14;
        } else {
            size_t dots = p->pass_len > 17 ? 17 : p->pass_len;
            float dot_cy = (float)(fy + fh / 2) * (float)s;
            float dot_r = 3.4f * (float)s;
            for (size_t i = 0; i < dots; i++) {
                float dot_cx = (float)(fx + 18 + (int)i * 10) * (float)s;
                draw_aa_circle_px(surf_base, surf_bpr, surf_w_px, surf_h_px, dot_cx, dot_cy, dot_r,
                                  255, 255, 255, 246);
            }
            caret_x_pt = fx + 18 + (int)dots * 10 + 1;
        }

        /* Crisp slim vertical caret when focused (P2-LIVE-21) */
        if (p->pass_focused && p->caret_visible && caret_x_pt < fx + fw - 38) {
            draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                   (float)caret_x_pt * (float)s, (float)(fy + 8) * (float)s,
                                   2.0f * (float)s, (float)(fh - 16) * (float)s, 1.0f * (float)s,
                                   0.0f, 255, 255, 255, 245, 0, 0, 0, 0, 0);
        }

        /* Integrated circular submit arrow button at right end of pill */
        int scx_pt = fx + fw - 18;
        int scy_pt = fy + fh / 2;
        if (p->pass_len > 0 || p->hover_submit) {
            float scx = (float)scx_pt * (float)s;
            float scy = (float)scy_pt * (float)s;
            float srad = 12.5f * (float)s;
            uint8_t bg_a = p->hover_submit ? 156 : 108;
            draw_aa_circle_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy, srad, 255, 255,
                              255, bg_a);
            draw_aa_ring_specular_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy, srad,
                                     1.0f * (float)s, 255, 255, 255, 190, 96);
            (void)draw_symbol_centered_pt(r, surf_base, surf_bpr, surf_w_px, surf_h_px, scx_pt,
                                          scy_pt, "arrow.right", 12.5, 255, 255, 255, 252, 0);
        } else {
            /* Subtle ghost ring when empty so click target remains discoverable */
            float scx = (float)scx_pt * (float)s;
            float scy = (float)scy_pt * (float)s;
            draw_aa_ring_specular_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy,
                                     11.5f * (float)s, 1.0f * (float)s, 255, 255, 255, 72, 44);
            (void)draw_symbol_centered_pt(r, surf_base, surf_bpr, surf_w_px, surf_h_px, scx_pt,
                                          scy_pt, "arrow.right", 11.5, 255, 255, 255, 112, 0);
        }
    }

    /* 3. Inline status / error pill or subtle hint below password capsule */
    if (ry0 < p->r_status.y + p->r_status.h + 10 && ry1 > p->r_status.y - 6) {
        if (p->status_msg && p->status_msg[0]) {
            int tw = (int)ceil(measure_text_pt(r, LW_FONT_STATUS, p->status_msg));
            int pw = tw + 26;
            if (pw > p->r_status.w)
                pw = p->r_status.w;
            int ph = 24;
            int px = cx - pw / 2;
            int py = p->r_status.y + 2;

            draw_aa_rrect_shadow_px(surf_base, surf_bpr, surf_w_px, surf_h_px, (float)px * (float)s,
                                    (float)(py + 2) * (float)s, (float)pw * (float)s,
                                    (float)ph * (float)s, (float)(ph / 2) * (float)s,
                                    6.0f * (float)s, 54);
            if (p->status_is_err) {
                draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                       (float)px * (float)s, (float)py * (float)s,
                                       (float)pw * (float)s, (float)ph * (float)s,
                                       (float)(ph / 2) * (float)s, 1.0f * (float)s, 218, 52, 58,
                                       198, 255, 175, 178, 150, 82);
            } else {
                draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                       (float)px * (float)s, (float)py * (float)s,
                                       (float)pw * (float)s, (float)ph * (float)s,
                                       (float)(ph / 2) * (float)s, 1.0f * (float)s, 42, 162, 92,
                                       192, 185, 255, 205, 140, 76);
            }
            draw_text_pt(r, surf_base, surf_bpr, surf_w_px, surf_h_px, LW_FONT_STATUS,
                         p->status_msg, px, py, pw, ph, 1, 0, 255, 255, 255, 252);
        } else {
            const char *hint =
                p->is_lock ? "Enter your password to unlock" : "Enter your password to log in";
            draw_text_pt(r, surf_base, surf_bpr, surf_w_px, surf_h_px, LW_FONT_HINT, hint,
                         p->r_status.x, p->r_status.y + 2, p->r_status.w, 20, 1, 1, 255, 255, 255,
                         172);
        }
    }

    /* 4. Bottom frosted circular power action bar (Login Screen) */
    if (!p->is_lock && ry1 > p->r_sleep.y - 12) {
        draw_power_button(r, surf_base, surf_bpr, surf_w_px, surf_h_px, p->r_sleep, "moon.fill",
                          "Sleep", p->hover_sleep);
        draw_power_button(r, surf_base, surf_bpr, surf_w_px, surf_h_px, p->r_restart,
                          "arrow.clockwise", "Restart", p->hover_restart);
        draw_power_button(r, surf_base, surf_bpr, surf_w_px, surf_h_px, p->r_shutdown, "power",
                          "Shut Down", p->hover_shutdown);
    }
}
