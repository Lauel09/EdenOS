/* SPDX-License-Identifier: MPL-2.0
 * SLChromeRender.c -- SkyLightServer UI-only visual polish renderer:
 *   1. Atmospheric twilight mountain horizon wallpaper (dithered, zero banding)
 *   2. Cached Retina CoreText/CoreGraphics typography (64-entry LRU BGRA cache)
 *   3. EdenOS Harmony 16x16pt geometric window controls + semantic hover tinting
 *   4. Elevated Cmd+Tab app switcher HUD with CoreUI vector symbols
 */
#include "SLChromeRender.h"
#include "CARenderProto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <pthread.h>

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CGGeometry.h>
#include <CoreGraphics/CGAffineTransform.h>
#include <CoreGraphics/CGColorSpace.h>
#include "CoreUI/CoreUISymbols.h"

/* ---- CoreGraphics C ABI declarations (avoiding ObjC-only CGLayer/CGWindow headers) ---- */
typedef void *CGContextRef;
enum { SL_CG_BLEND_MODE_COPY = 17 };

extern CGColorRef CGColorCreate(CGColorSpaceRef space, const CGFloat *components);
extern void CGColorRelease(CGColorRef color);
extern CGContextRef CGBitmapContextCreate(void *data, size_t width, size_t height,
                                          size_t bitsPerComponent, size_t bytesPerRow,
                                          CGColorSpaceRef space, CGBitmapInfo bitmapInfo);
extern void CGContextRelease(CGContextRef c);
extern void CGContextTranslateCTM(CGContextRef c, CGFloat tx, CGFloat ty);
extern void CGContextSetTextMatrix(CGContextRef c, CGAffineTransform t);
extern void CGContextSetTextPosition(CGContextRef c, CGFloat x, CGFloat y);
extern void CGContextSetBlendMode(CGContextRef c, int mode);
extern void CGContextDrawImage(CGContextRef c, CGRect rect, CGImageRef image);

/* ---- CoreText C ABI declarations (linked directly via -framework CoreText) ---- */
typedef const void *sl_CTFontRef;
typedef const void *sl_CTLineRef;
typedef uint32_t sl_CTLineTruncationType;
enum { SL_CT_TRUNCATION_END = 1 };

extern sl_CTFontRef CTFontCreateWithName(CFStringRef name, CGFloat size,
                                         const CGAffineTransform *matrix);
extern CGFloat CTFontGetCapHeight(sl_CTFontRef font);
extern sl_CTLineRef CTLineCreateWithAttributedString(CFAttributedStringRef string);
extern void CTLineDraw(sl_CTLineRef line, CGContextRef context);
extern CGFloat CTLineGetTypographicBounds(sl_CTLineRef line, CGFloat *ascent, CGFloat *descent,
                                          CGFloat *leading);
extern sl_CTLineRef CTLineCreateTruncatedLine(sl_CTLineRef line, double width,
                                              sl_CTLineTruncationType truncationType,
                                              sl_CTLineRef truncationToken);
extern const CFStringRef kCTFontAttributeName;
extern const CFStringRef kCTForegroundColorAttributeName;

/* ---- Pixel & Blending Helpers ---- */

static inline uint32_t sl_blend_premul(uint32_t dst, uint32_t sr, uint32_t sg, uint32_t sb,
                                       uint32_t sa) {
    if (sa == 0u)
        return dst;
    if (sa >= 255u) {
        return (255u << 24) | ((sr & 0xffu) << 16) | ((sg & 0xffu) << 8) | (sb & 0xffu);
    }
    uint32_t inv = 255u - sa;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t da = (dst >> 24) & 0xffu;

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

static inline void sl_put_px(uint8_t *base, uint32_t stride, sl_clip_rect_t clip, int x, int y,
                             uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (x < clip.x0 || x >= clip.x1 || y < clip.y0 || y >= clip.y1 || a == 0)
        return;
    uint32_t *row = (uint32_t *)(base + (size_t)y * stride);
    if (a == 255) {
        row[x] = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        return;
    }
    uint32_t sr = ((uint32_t)r * a + 127u) / 255u;
    uint32_t sg = ((uint32_t)g * a + 127u) / 255u;
    uint32_t sb = ((uint32_t)b * a + 127u) / 255u;
    row[x] = sl_blend_premul(row[x], sr, sg, sb, a);
}

static inline float sl_clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float sl_smoothstep(float e0, float e1, float x) {
    float t = sl_clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline float sl_lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

/* ============================================================================
 * 1. Atmospheric Twilight Mountain Horizon Wallpaper
 *    Matches /Users/ariya/eden-os/desktop-mockup.jpeg:
 *    Deep twilight slate-blue zenith -> muted violet-blue -> rosy coral-peach
 *    -> glowing golden amber horizon behind 4 layered atmospheric-perspective
 *    mountain ridges with soft mist falloff and triangular-PDF dithering.
 * ============================================================================ */

static inline float wp_hash_dither(uint32_t x, uint32_t y) {
    /* Fast deterministic 2D hash -> triangular PDF in [-0.75, +0.75] LSB */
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
    /* Sharp-ish mountain ridgeline via blended smooth & ridged harmonics */
    float ridge_shape = 0.50f * s1 + 0.27f * s2 + 0.14f * (1.0f - fabsf(s3)) + 0.09f * s4;
    return ridge_shape;
}

void sl_chrome_bake_twilight_wallpaper(uint32_t *dst_bgra, uint32_t w, uint32_t h) {
    if (!dst_bgra || w == 0 || h == 0)
        return;

    float *r0 = (float *)malloc((size_t)w * sizeof(float));
    float *r1 = (float *)malloc((size_t)w * sizeof(float));
    float *r2 = (float *)malloc((size_t)w * sizeof(float));
    float *r3 = (float *)malloc((size_t)w * sizeof(float));
    float *glow_x = (float *)malloc((size_t)w * sizeof(float));
    float *vig_x = (float *)malloc((size_t)w * sizeof(float));
    float *wisp_x = (float *)malloc((size_t)w * sizeof(float));
    if (!r0 || !r1 || !r2 || !r3 || !glow_x || !vig_x || !wisp_x) {
        free(r0);
        free(r1);
        free(r2);
        free(r3);
        free(glow_x);
        free(vig_x);
        free(wisp_x);
        return;
    }

    float inv_w = (w > 1) ? (1.0f / (float)(w - 1)) : 0.0f;
    float inv_h = (h > 1) ? (1.0f / (float)(h - 1)) : 0.0f;

    /* Precompute 4 layered mountain silhouettes matching desktop-mockup.jpeg:
     * Higher framing peaks on left & right, sweeping gently into a glowing
     * central valley so both windows and the floating Dock sit harmoniously. */
    for (uint32_t x = 0; x < w; x++) {
        float tx = (float)x * inv_w;
        float edge_lift = powf(fabsf(tx - 0.52f) * 1.9f, 1.85f);

        /* Far hazy mountain peaks */
        float p0 = wp_ridge_fbm(tx, 0.55f, 6.2f, 13.4f, 24.0f, 41.0f);
        r0[x] = 0.728f - 0.042f * edge_lift + 0.026f * p0 -
                0.020f * expf(-((tx - 0.22f) * (tx - 0.22f)) * 42.0f) -
                0.024f * expf(-((tx - 0.84f) * (tx - 0.84f)) * 34.0f);

        /* Mid-far indigo-plum ridge */
        float p1 = wp_ridge_fbm(tx, 2.15f, 5.1f, 11.2f, 21.5f, 36.0f);
        r1[x] = 0.778f - 0.048f * edge_lift + 0.028f * p1 -
                0.032f * expf(-((tx - 0.14f) * (tx - 0.14f)) * 28.0f) -
                0.028f * expf(-((tx - 0.78f) * (tx - 0.78f)) * 26.0f);

        /* Mid-near slate-indigo ridge (broad, gentle across lower third) */
        float p2 = wp_ridge_fbm(tx, 4.05f, 4.3f, 9.6f, 18.2f, 31.0f);
        r2[x] = 0.832f - 0.056f * edge_lift + 0.022f * p2 -
                0.026f * expf(-((tx - 0.08f) * (tx - 0.08f)) * 24.0f) -
                0.024f * expf(-((tx - 0.90f) * (tx - 0.90f)) * 22.0f);

        /* Foreground twilight silhouette sweeping from bottom-left & bottom-right */
        float p3 = wp_ridge_fbm(tx, 5.40f, 3.8f, 8.4f, 16.0f, 28.0f);
        r3[x] = 0.905f - 0.068f * edge_lift + 0.018f * p3;

        /* Warm horizon sun-glow centered slightly right-of-center (tx ~ 0.54) */
        float gx = (tx - 0.54f) * 1.55f;
        glow_x[x] = gx * gx;

        float vx = (tx - 0.5f) * 2.0f;
        vig_x[x] = vx * vx;
        wisp_x[x] = sinf(tx * 7.5f) * 0.55f + cosf(tx * 13.0f + 0.7f) * 0.45f;
    }

    /* Multi-stop twilight sky gradient (calibrated to desktop-mockup.jpeg) */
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
    float aa_px = 1.6f * inv_h; /* ~1.6px vertical AA edge on ridge silhouettes */

    for (uint32_t y = 0; y < h; y++) {
        float ty = (float)y * inv_h;

        /* Sample multi-stop sky gradient with smooth cubic interpolation */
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
            float u = (span > 1e-5f) ? sl_clampf((ty - kSkyStops[si].t) / span, 0.0f, 1.0f) : 0.0f;
            /* Subtle S-curve ease within stop for ultra-smooth transitions */
            float ue = u * u * (3.0f - 2.0f * u);
            float k = 0.65f * u + 0.35f * ue;
            sky_r = sl_lerpf(kSkyStops[si].r, kSkyStops[si + 1].r, k);
            sky_g = sl_lerpf(kSkyStops[si].g, kSkyStops[si + 1].g, k);
            sky_b = sl_lerpf(kSkyStops[si].b, kSkyStops[si + 1].b, k);
        }

        float gy = (ty - 0.73f) * 4.4f;
        float gy2 = gy * gy;
        float vy = (ty - 0.45f) * 2.0f;
        float vy2 = vy * vy;
        float wisp_band =
            (ty > 0.25f && ty < 0.76f)
                ? (expf(-((ty - 0.58f) * (ty - 0.58f)) * 28.0f) * 5.0f * cosf(ty * 11.0f))
                : 0.0f;

        uint32_t *row = dst_bgra + (size_t)y * w;
        for (uint32_t x = 0; x < w; x++) {
            /* Warm horizon bloom behind the central valley */
            float hglow = 1.0f / (1.0f + glow_x[x] * 1.8f + gy2);
            float cr = sky_r + hglow * 24.0f;
            float cg = sky_g + hglow * 18.0f;
            float cb = sky_b + hglow * 4.0f;

            if (wisp_band != 0.0f) {
                float wm = wisp_x[x] * wisp_band;
                cr += wm * 1.15f;
                cg += wm * 0.85f;
                cb += wm * 0.65f;
            }

            /* Layer 0: Far atmospheric mauve-violet mountain range with luminous valley mist */
            if (ty > r0[x] - aa_px) {
                float cov = sl_smoothstep(r0[x] - aa_px, r0[x] + aa_px, ty);
                float depth = sl_clampf((ty - r0[x]) * 8.0f, 0.0f, 1.0f);
                float mr = sl_lerpf(120.0f, 148.0f, depth);
                float mg = sl_lerpf(94.0f, 116.0f, depth);
                float mb = sl_lerpf(118.0f, 134.0f, depth);
                cr = sl_lerpf(cr, mr, cov * 0.90f);
                cg = sl_lerpf(cg, mg, cov * 0.90f);
                cb = sl_lerpf(cb, mb, cov * 0.90f);
            }

            /* Layer 1: Mid-far dusty indigo-plum ridge with soft atmospheric haze */
            if (ty > r1[x] - aa_px) {
                float cov = sl_smoothstep(r1[x] - aa_px, r1[x] + aa_px, ty);
                float depth = sl_clampf((ty - r1[x]) * 7.5f, 0.0f, 1.0f);
                float mr = sl_lerpf(74.0f, 100.0f, depth);
                float mg = sl_lerpf(70.0f, 92.0f, depth);
                float mb = sl_lerpf(104.0f, 126.0f, depth);
                cr = sl_lerpf(cr, mr, cov * 0.95f);
                cg = sl_lerpf(cg, mg, cov * 0.95f);
                cb = sl_lerpf(cb, mb, cov * 0.95f);
            }

            /* Layer 2: Mid-near twilight slate-indigo ridge */
            if (ty > r2[x] - aa_px) {
                float cov = sl_smoothstep(r2[x] - aa_px, r2[x] + aa_px, ty);
                float depth = sl_clampf((ty - r2[x]) * 6.5f, 0.0f, 1.0f);
                float mr = sl_lerpf(54.0f, 64.0f, depth);
                float mg = sl_lerpf(58.0f, 68.0f, depth);
                float mb = sl_lerpf(86.0f, 96.0f, depth);
                cr = sl_lerpf(cr, mr, cov * 0.97f);
                cg = sl_lerpf(cg, mg, cov * 0.97f);
                cb = sl_lerpf(cb, mb, cov * 0.97f);
            }

            /* Layer 3: Foreground framing silhouette */
            if (ty > r3[x] - aa_px) {
                float cov = sl_smoothstep(r3[x] - aa_px, r3[x] + aa_px, ty);
                float depth = sl_clampf((ty - r3[x]) * 8.0f, 0.0f, 1.0f);
                float mr = sl_lerpf(38.0f, 30.0f, depth);
                float mg = sl_lerpf(44.0f, 36.0f, depth);
                float mb = sl_lerpf(68.0f, 58.0f, depth);
                cr = sl_lerpf(cr, mr, cov);
                cg = sl_lerpf(cg, mg, cov);
                cb = sl_lerpf(cb, mb, cov);
            }

            /* Gentle optical vignette + triangular-PDF dithering (zero banding) */
            float vig = 1.0f - 0.055f * (vig_x[x] + vy2 * 0.65f);
            float dither = wp_hash_dither(x, y);
            cr = sl_clampf(cr * vig + dither, 0.0f, 255.0f);
            cg = sl_clampf(cg * vig + dither, 0.0f, 255.0f);
            cb = sl_clampf(cb * vig + dither, 0.0f, 255.0f);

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
    free(wisp_x);
}

/* ============================================================================
 * 2. Cached Retina CoreText / CoreGraphics Typography Engine
 *    64-entry LRU cache keyed by (text, style, rgba, max_w, box_h, scale).
 *    Steady-state window drag/composite does ZERO CoreText shaping per frame.
 * ============================================================================ */

#define SL_TEXT_CACHE_CAP 64
#define SL_TEXT_MAX_STR 128

typedef struct sl_text_cache_entry {
    int used;
    uint64_t lru_tick;
    uint32_t hash;
    int style;
    uint32_t rgba;
    int max_w;
    int box_h;
    int scale_key;
    char text[SL_TEXT_MAX_STR];
    int bmp_w;
    int bmp_h;
    int adv_w;
    uint32_t *pixels; /* bmp_w * bmp_h premultiplied BGRA */
} sl_text_cache_entry_t;

static pthread_mutex_t g_text_lock = PTHREAD_MUTEX_INITIALIZER;
static sl_text_cache_entry_t g_text_cache[SL_TEXT_CACHE_CAP];
static uint64_t g_text_lru_clock = 0;

/* Cached CTFontRef per (style, supersample_2x) */
static sl_CTFontRef g_fonts[6][2];
static int g_fonts_init = 0;

static sl_CTFontRef make_ct_font(const char *primary, const char *fallback, CGFloat pt) {
    CFStringRef n1 = CFStringCreateWithCString(kCFAllocatorDefault, primary, kCFStringEncodingUTF8);
    sl_CTFontRef f = n1 ? CTFontCreateWithName(n1, pt, NULL) : NULL;
    if (n1)
        CFRelease(n1);
    if (!f && fallback) {
        CFStringRef n2 =
            CFStringCreateWithCString(kCFAllocatorDefault, fallback, kCFStringEncodingUTF8);
        f = n2 ? CTFontCreateWithName(n2, pt, NULL) : NULL;
        if (n2)
            CFRelease(n2);
    }
    return f;
}

static void init_fonts_locked(void) {
    if (g_fonts_init)
        return;
    g_fonts_init = 1;
    /* Load only the 4 unique font objects (SemiBold & Medium at 1x/2x) */
    sl_CTFontRef sb1 = make_ct_font("Inter-SemiBold", "Helvetica-Bold", 13.0);
    sl_CTFontRef sb2 = make_ct_font("Inter-SemiBold", "Helvetica-Bold", 26.0);
    sl_CTFontRef md1 = make_ct_font("Inter-Medium", "Helvetica", 13.0);
    sl_CTFontRef md2 = make_ct_font("Inter-Medium", "Helvetica", 26.0);
    g_fonts[0][0] = sb1;
    g_fonts[0][1] = sb2; /* TITLEBAR_FOCUSED */
    g_fonts[1][0] = sb1;
    g_fonts[1][1] = sb2; /* TITLEBAR_UNFOCUSED */
    g_fonts[2][0] = sb1;
    g_fonts[2][1] = sb2; /* HUD_SELECTED */
    g_fonts[3][0] = md1;
    g_fonts[3][1] = md2; /* HUD_REGULAR */
    g_fonts[4][0] = sb1;
    g_fonts[4][1] = sb2; /* MENUBAR_BOLD */
    g_fonts[5][0] = md1;
    g_fonts[5][1] = md2; /* MENUBAR_REGULAR */
}

static uint32_t fnv1a_str(const char *s) {
    uint32_t h = 2166136261u;
    for (; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 16777619u;
    }
    return h;
}

static sl_CTLineRef create_ct_line_truncated(const char *utf8, sl_CTFontRef font, uint8_t r,
                                             uint8_t g, uint8_t b, uint8_t a, double max_width) {
    if (!utf8 || !utf8[0] || !font)
        return NULL;
    CFStringRef cfStr = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (!cfStr)
        return NULL;

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[4] = {(CGFloat)r / 255.0, (CGFloat)g / 255.0, (CGFloat)b / 255.0,
                        (CGFloat)a / 255.0};
    CGColorRef color = cs ? CGColorCreate(cs, comps) : NULL;
    if (cs)
        CGColorSpaceRelease(cs);

    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    if (color)
        CFDictionarySetValue(attrs, kCTForegroundColorAttributeName, color);

    CFAttributedStringRef attrStr = CFAttributedStringCreate(kCFAllocatorDefault, cfStr, attrs);
    CFRelease(cfStr);
    sl_CTLineRef line = attrStr ? CTLineCreateWithAttributedString(attrStr) : NULL;
    if (attrStr)
        CFRelease(attrStr);

    if (line && max_width > 4.0) {
        double w = (double)CTLineGetTypographicBounds(line, NULL, NULL, NULL);
        if (w > max_width) {
            CFStringRef ellStr = CFStringCreateWithCString(kCFAllocatorDefault, "\xE2\x80\xA6",
                                                           kCFStringEncodingUTF8);
            CFAttributedStringRef ellAttr =
                ellStr ? CFAttributedStringCreate(kCFAllocatorDefault, ellStr, attrs) : NULL;
            sl_CTLineRef ellLine = ellAttr ? CTLineCreateWithAttributedString(ellAttr) : NULL;
            if (ellLine) {
                sl_CTLineRef trunc =
                    CTLineCreateTruncatedLine(line, max_width, SL_CT_TRUNCATION_END, ellLine);
                if (trunc) {
                    CFRelease(line);
                    line = trunc;
                }
                CFRelease(ellLine);
            }
            if (ellAttr)
                CFRelease(ellAttr);
            if (ellStr)
                CFRelease(ellStr);
        }
    }

    CFRelease(attrs);
    if (color)
        CGColorRelease(color);
    return line;
}

static sl_text_cache_entry_t *get_or_render_text_locked(const char *utf8, sl_text_style_t style,
                                                        int max_w, int box_h, uint8_t r, uint8_t g,
                                                        uint8_t b, uint8_t a, float backing_scale) {
    if (!utf8 || !utf8[0] || max_w <= 2 || box_h <= 4)
        return NULL;

    int st_idx = ((int)style >= 0 && (int)style < 6) ? (int)style : 0;
    int scale_key = (backing_scale >= 1.5f) ? 2 : 1;
    uint32_t rgba = ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | (uint32_t)a;

    char key_str[SL_TEXT_MAX_STR];
    strncpy(key_str, utf8, SL_TEXT_MAX_STR - 1);
    key_str[SL_TEXT_MAX_STR - 1] = '\0';
    uint32_t h = fnv1a_str(key_str);

    g_text_lru_clock++;
    int empty_slot = -1;
    int lru_slot = 0;
    uint64_t lru_min = UINT64_MAX;

    for (int i = 0; i < SL_TEXT_CACHE_CAP; i++) {
        sl_text_cache_entry_t *e = &g_text_cache[i];
        if (e->used) {
            if (e->hash == h && e->style == st_idx && e->rgba == rgba && e->max_w == max_w &&
                e->box_h == box_h && e->scale_key == scale_key && strcmp(e->text, key_str) == 0) {
                e->lru_tick = g_text_lru_clock;
                return e;
            }
            if (e->lru_tick < lru_min) {
                lru_min = e->lru_tick;
                lru_slot = i;
            }
        } else if (empty_slot < 0) {
            empty_slot = i;
        }
    }

    init_fonts_locked();
    /* When Retina (scale_key == 2) and rendering into a native 2x physical
     * chrome box (box_h >= 40, e.g. 52px Retina titlebar/menubar), rasterize
     * directly at 2x font size without 2x2 downsampling for crisp Retina type.
     * For compact 1x-height boxes at 2x, keep 2x supersampling + 2x2 downsample. */
    int native_2x = (scale_key == 2 && box_h >= 40) ? 1 : 0;
    int supersample = (scale_key == 2 && !native_2x) ? 2 : 1;
    int font_scale = (scale_key == 2) ? 2 : 1;
    sl_CTFontRef font = g_fonts[st_idx][font_scale == 2 ? 1 : 0];
    if (!font)
        font = g_fonts[st_idx][0];
    if (!font)
        return NULL;

    double max_render_w = (double)max_w * (double)supersample;
    sl_CTLineRef line = create_ct_line_truncated(key_str, font, r, g, b, a, max_render_w);
    if (!line)
        return NULL;

    CGFloat asc = 10.0 * font_scale, desc = 3.0 * font_scale, lead = 0.0;
    double line_w = (double)CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    int pad_x = 2 * font_scale;
    int rw = (int)ceil(line_w) + 2 * pad_x;
    if (rw < 2 * pad_x)
        rw = 2 * pad_x;
    if (rw > max_w * supersample)
        rw = max_w * supersample;
    int rh = box_h * supersample;

    uint32_t *rbuf = (uint32_t *)calloc((size_t)rw * (size_t)rh, sizeof(uint32_t));
    if (!rbuf) {
        CFRelease(line);
        return NULL;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        cs ? CGBitmapContextCreate(
                 rbuf, (size_t)rw, (size_t)rh, 8, (size_t)rw * 4, cs,
                 (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little))
           : NULL;
    if (cs)
        CGColorSpaceRelease(cs);

    if (ctx) {
        /* Optical vertical baseline centering in Quartz bottom-left coordinates.
         * Translate the CTM and keep textPosition at (0,0) so CoreText CTLineDraw
         * + Onyx2D O2ContextShowGlyphsAtPositions never double-add textPosition. */
        double cap_h = (double)CTFontGetCapHeight(font);
        double cg_y = ca_chrome_text_baseline_y((double)rh, (double)asc, (double)desc, cap_h);
        CGContextTranslateCTM(ctx, (CGFloat)(1 * supersample), (CGFloat)round(cg_y));
        CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
        CGContextSetTextPosition(ctx, 0.0, 0.0);
        CTLineDraw(line, ctx);
        CGContextRelease(ctx);
    }
    CFRelease(line);

    int out_w = (supersample == 2) ? ((rw + 1) / 2) : rw;
    int out_h = box_h;
    uint32_t *final_pix = rbuf;

    if (supersample == 2) {
        final_pix = (uint32_t *)calloc((size_t)out_w * (size_t)out_h, sizeof(uint32_t));
        if (!final_pix) {
            free(rbuf);
            return NULL;
        }
        for (int y = 0; y < out_h; y++) {
            int sy0 = y * 2;
            int sy1 = (sy0 + 1 < rh) ? (sy0 + 1) : sy0;
            const uint32_t *srow0 = rbuf + (size_t)sy0 * rw;
            const uint32_t *srow1 = rbuf + (size_t)sy1 * rw;
            uint32_t *drow = final_pix + (size_t)y * out_w;
            for (int x = 0; x < out_w; x++) {
                int sx0 = x * 2;
                int sx1 = (sx0 + 1 < rw) ? (sx0 + 1) : sx0;
                uint32_t p0 = srow0[sx0], p1 = srow0[sx1];
                uint32_t p2 = srow1[sx0], p3 = srow1[sx1];
                uint32_t da = (((p0 >> 24) & 0xffu) + ((p1 >> 24) & 0xffu) + ((p2 >> 24) & 0xffu) +
                               ((p3 >> 24) & 0xffu) + 2u) >>
                              2;
                if (da == 0)
                    continue;
                uint32_t dr = (((p0 >> 16) & 0xffu) + ((p1 >> 16) & 0xffu) + ((p2 >> 16) & 0xffu) +
                               ((p3 >> 16) & 0xffu) + 2u) >>
                              2;
                uint32_t dg = (((p0 >> 8) & 0xffu) + ((p1 >> 8) & 0xffu) + ((p2 >> 8) & 0xffu) +
                               ((p3 >> 8) & 0xffu) + 2u) >>
                              2;
                uint32_t db = ((p0 & 0xffu) + (p1 & 0xffu) + (p2 & 0xffu) + (p3 & 0xffu) + 2u) >> 2;
                if (dr > da)
                    dr = da;
                if (dg > da)
                    dg = da;
                if (db > da)
                    db = da;
                drow[x] = (da << 24) | (dr << 16) | (dg << 8) | db;
            }
        }
        free(rbuf);
    }

    int slot = (empty_slot >= 0) ? empty_slot : lru_slot;
    sl_text_cache_entry_t *e = &g_text_cache[slot];
    free(e->pixels);
    memset(e, 0, sizeof(*e));
    e->used = 1;
    e->lru_tick = g_text_lru_clock;
    e->hash = h;
    e->style = st_idx;
    e->rgba = rgba;
    e->max_w = max_w;
    e->box_h = box_h;
    e->scale_key = scale_key;
    strncpy(e->text, key_str, SL_TEXT_MAX_STR - 1);
    e->bmp_w = out_w;
    e->bmp_h = out_h;
    e->adv_w = (int)ceil(line_w / (double)supersample);
    if (e->adv_w > out_w)
        e->adv_w = out_w;
    e->pixels = final_pix;
    return e;
}

int sl_chrome_draw_text_bgra(uint8_t *base, uint32_t stride, sl_clip_rect_t clip, const char *utf8,
                             sl_text_style_t style, int box_x, int box_y, int box_w, int box_h,
                             sl_text_align_t align, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                             float backing_scale) {
    if (!base || !utf8 || !utf8[0] || box_w <= 2 || box_h <= 4)
        return 0;

    pthread_mutex_lock(&g_text_lock);
    sl_text_cache_entry_t *e =
        get_or_render_text_locked(utf8, style, box_w, box_h, r, g, b, a, backing_scale);
    if (!e || !e->pixels) {
        pthread_mutex_unlock(&g_text_lock);
        return 0;
    }

    int adv = e->adv_w;
    int bw = e->bmp_w;
    int bh = e->bmp_h;
    int dx0 = box_x;
    if (align == SL_TEXT_ALIGN_CENTER)
        dx0 = box_x + (box_w - adv) / 2 - 1;
    else if (align == SL_TEXT_ALIGN_RIGHT)
        dx0 = box_x + box_w - adv - 1;

    int x0 = dx0 > clip.x0 ? dx0 : clip.x0;
    int y0 = box_y > clip.y0 ? box_y : clip.y0;
    int x1 = (dx0 + bw) < clip.x1 ? (dx0 + bw) : clip.x1;
    int y1 = (box_y + bh) < clip.y1 ? (box_y + bh) : clip.y1;

    for (int py = y0; py < y1; py++) {
        const uint32_t *srow = e->pixels + (size_t)(py - box_y) * (size_t)bw;
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        for (int px = x0; px < x1; px++) {
            uint32_t sp = srow[px - dx0];
            uint32_t sa = (sp >> 24) & 0xffu;
            if (sa == 0u)
                continue;
            uint32_t sr = (sp >> 16) & 0xffu;
            uint32_t sg = (sp >> 8) & 0xffu;
            uint32_t sb = sp & 0xffu;
            drow[px] = sl_blend_premul(drow[px], sr, sg, sb, sa);
        }
    }

    pthread_mutex_unlock(&g_text_lock);
    return adv;
}

/* ============================================================================
 * 3. EdenOS Harmony 16x16pt Geometric Window Controls
 *    Original rounded-square controls with always-visible crisp geometric
 *    glyphs ('x' Close, '-' Minimize, diagonal/box Maximize/Zoom), warm
 *    neutral idle chrome, hairline border, and semantic per-button hover
 *    tinting. Zero Apple traffic-light colors.
 * ============================================================================ */

static float dist_to_segment(float px, float py, float ax, float ay, float bx, float by) {
    float vx = bx - ax, vy = by - ay;
    float wx = px - ax, wy = py - ay;
    float len2 = vx * vx + vy * vy;
    float t = (len2 > 1e-6f) ? sl_clampf((wx * vx + wy * vy) / len2, 0.0f, 1.0f) : 0.0f;
    float dx = px - (ax + t * vx);
    float dy = py - (ay + t * vy);
    return sqrtf(dx * dx + dy * dy);
}

static float sdf_rounded_box(float px, float py, float half_w, float half_h, float rad) {
    float qx = fabsf(px) - (half_w - rad);
    float qy = fabsf(py) - (half_h - rad);
    float ox = (qx > 0.0f) ? qx : 0.0f;
    float oy = (qy > 0.0f) ? qy : 0.0f;
    float inside = (qx > qy) ? qx : qy;
    if (inside > 0.0f)
        inside = 0.0f;
    return sqrtf(ox * ox + oy * oy) + inside - rad;
}

static void harmony_accent_rgb(uint32_t accent_color, int dark_mode, uint8_t *out_r, uint8_t *out_g,
                               uint8_t *out_b) {
    /* EdenOS Harmony accent tokens (Light / Dark) */
    switch (accent_color) {
    case SL_HARMONY_ACCENT_SAGE:
        *out_r = dark_mode ? 0x6E : 0x2E;
        *out_g = dark_mode ? 0xE7 : 0x6F;
        *out_b = dark_mode ? 0xB7 : 0x40;
        break;
    case SL_HARMONY_ACCENT_AMBER:
        *out_r = dark_mode ? 0xF5 : 0xB4;
        *out_g = dark_mode ? 0x9E : 0x53;
        *out_b = dark_mode ? 0x0B : 0x09;
        break;
    case SL_HARMONY_ACCENT_TERRACOTTA:
        *out_r = dark_mode ? 0xF8 : 0xB8;
        *out_g = dark_mode ? 0x71 : 0x4A;
        *out_b = dark_mode ? 0x71 : 0x39;
        break;
    case SL_HARMONY_ACCENT_INDIGO:
        *out_r = dark_mode ? 0x81 : 0x43;
        *out_g = dark_mode ? 0x8C : 0x38;
        *out_b = dark_mode ? 0xF8 : 0xCA;
        break;
    case SL_HARMONY_ACCENT_GRAPHITE:
        *out_r = dark_mode ? 0x9C : 0x4B;
        *out_g = dark_mode ? 0xA3 : 0x55;
        *out_b = dark_mode ? 0xAF : 0x63;
        break;
    case SL_HARMONY_ACCENT_TEAL:
    default:
        *out_r = dark_mode ? 0x2D : 0x0F;
        *out_g = dark_mode ? 0xD4 : 0x76;
        *out_b = dark_mode ? 0xBF : 0x6E;
        break;
    }
}

void sl_chrome_draw_harmony_control_bgra(uint8_t *base, uint32_t stride, sl_clip_rect_t clip,
                                         int cx, int cy, int button_kind, int focused, int hovered,
                                         int dark_mode, uint32_t theme_family,
                                         uint32_t accent_color, int high_contrast,
                                         float backing_scale) {
    if (!base)
        return;

    int classic = (theme_family == SL_HARMONY_THEME_CLASSIC) ? 1 : 0;
    const float s = (backing_scale >= 1.5f) ? 2.0f : 1.0f;
    const float half_sz = 8.0f * s; /* 16x16pt geometric control */
    const float radius = (classic ? 3.0f : 4.5f) * s;
    const int ir = (int)(9.0f * s + 0.5f);

    uint8_t fr, fg, fb, fa;
    uint8_t br, bg, bb, ba;
    uint8_t gr, gg, gb, ga;

    if (hovered) {
        if (button_kind == 1) {
            /* Close: warm terracotta-crimson fill + crisp white 'x' */
            if (dark_mode) {
                fr = 0xDC;
                fg = 0x26;
                fb = 0x26;
                fa = 248;
                br = 0xF8;
                bg = 0x71;
                bb = 0x71;
                ba = high_contrast ? 220 : 140;
            } else {
                fr = 0xB9;
                fg = 0x1C;
                fb = 0x1C;
                fa = 245;
                br = 0x99;
                bg = 0x1B;
                bb = 0x1B;
                ba = high_contrast ? 230 : 165;
            }
            gr = 0xFF;
            gg = 0xFF;
            gb = 0xFF;
            ga = 255;
        } else if (button_kind == 2) {
            /* Minimize: warm amber-ochre surface + deep amber glyph */
            if (dark_mode) {
                fr = 0x4A;
                fg = 0x33;
                fb = 0x16;
                fa = 236;
                br = 0xF5;
                bg = 0x9E;
                bb = 0x0B;
                ba = high_contrast ? 220 : 145;
                gr = 0xFC;
                gg = 0xD3;
                gb = 0x4D;
                ga = 255;
            } else {
                fr = 0xF6;
                fg = 0xDF;
                fb = 0xB5;
                fa = 242;
                br = 0xB4;
                bg = 0x53;
                bb = 0x09;
                ba = high_contrast ? 220 : 150;
                gr = 0x9A;
                gg = 0x46;
                gb = 0x07;
                ga = 255;
            }
        } else {
            /* Maximize/Zoom: active Eden accent tint + accent glyph */
            uint8_t ar, ag, ab;
            harmony_accent_rgb(accent_color, dark_mode, &ar, &ag, &ab);
            if (dark_mode) {
                fr = (uint8_t)(24 + ((int)ar * 62) / 255);
                fg = (uint8_t)(24 + ((int)ag * 62) / 255);
                fb = (uint8_t)(22 + ((int)ab * 62) / 255);
                fa = 236;
                br = ar;
                bg = ag;
                bb = ab;
                ba = high_contrast ? 230 : 165;
                gr = ar;
                gg = ag;
                gb = ab;
                ga = 255;
            } else {
                fr = (uint8_t)(246 - ((255 - (int)ar) * 44) / 255);
                fg = (uint8_t)(244 - ((255 - (int)ag) * 44) / 255);
                fb = (uint8_t)(239 - ((255 - (int)ab) * 44) / 255);
                fa = 244;
                br = ar;
                bg = ag;
                bb = ab;
                ba = high_contrast ? 230 : 155;
                gr = ar;
                gg = ag;
                gb = ab;
                ga = 255;
            }
        }
    } else if (focused) {
        /* Idle focused: clean warm stone surface + hairline border + always-visible glyph */
        if (dark_mode) {
            fr = classic ? 0x2F : 0x2B;
            fg = classic ? 0x2C : 0x28;
            fb = classic ? 0x28 : 0x24;
            fa = classic ? 225 : 190;
            br = 0xF5;
            bg = 0xF0;
            bb = 0xE6;
            ba = high_contrast ? 128 : (classic ? 76 : 46);
            gr = 0xB8;
            gg = 0xB2;
            gb = 0xA6;
            ga = high_contrast ? 250 : 228;
        } else {
            fr = classic ? 0xE2 : 0xE8;
            fg = classic ? 0xDD : 0xE3;
            fb = classic ? 0xD3 : 0xDA;
            fa = classic ? 235 : 205;
            br = 0x1C;
            bg = 0x19;
            bb = 0x17;
            ba = high_contrast ? 132 : (classic ? 74 : 44);
            gr = 0x57;
            gg = 0x53;
            gb = 0x4E;
            ga = high_contrast ? 250 : 232;
        }
    } else {
        /* Unfocused & not hovered: quiet recessed surface + dimmed glyph (~38% alpha) */
        if (dark_mode) {
            fr = 0x26;
            fg = 0x24;
            fb = 0x21;
            fa = 120;
            br = 0xF5;
            bg = 0xF0;
            bb = 0xE6;
            ba = high_contrast ? 72 : 28;
            gr = 0xB8;
            gg = 0xB2;
            gb = 0xA6;
            ga = high_contrast ? 148 : 98;
        } else {
            fr = 0xE4;
            fg = 0xDF;
            fb = 0xD6;
            fa = 130;
            br = 0x1C;
            bg = 0x19;
            bb = 0x17;
            ba = high_contrast ? 72 : 28;
            gr = 0x57;
            gg = 0x53;
            gb = 0x4E;
            ga = high_contrast ? 148 : 98;
        }
    }

    const float border_w = (s >= 1.5f) ? 1.25f : 1.05f;
    for (int dy = -ir; dy <= ir; dy++) {
        int py = cy + dy;
        if (py < clip.y0 || py >= clip.y1)
            continue;
        float fdy = (float)dy;
        for (int dx = -ir; dx <= ir; dx++) {
            int px = cx + dx;
            if (px < clip.x0 || px >= clip.x1)
                continue;
            float fdx = (float)dx;
            float sdf = sdf_rounded_box(fdx, fdy, half_sz, half_sz, radius);
            if (sdf > 0.75f)
                continue;

            float fill_cov = sl_clampf(0.5f - sdf, 0.0f, 1.0f);
            if (fill_cov > 0.0f && fa > 0) {
                float cr = (float)fr, cg = (float)fg, cb = (float)fb;
                if (classic && !hovered && focused) {
                    /* Subtle tactile top highlight / bottom shade in Harmony Classic */
                    float grad = sl_clampf(-fdy / half_sz, -1.0f, 1.0f) * 0.06f;
                    if (grad > 0.0f) {
                        cr += (255.0f - cr) * grad;
                        cg += (255.0f - cg) * grad;
                        cb += (255.0f - cb) * grad;
                    } else {
                        cr *= (1.0f + grad);
                        cg *= (1.0f + grad);
                        cb *= (1.0f + grad);
                    }
                }
                sl_put_px(base, stride, clip, px, py, (uint8_t)sl_clampf(cr + 0.5f, 0.0f, 255.0f),
                          (uint8_t)sl_clampf(cg + 0.5f, 0.0f, 255.0f),
                          (uint8_t)sl_clampf(cb + 0.5f, 0.0f, 255.0f),
                          (uint8_t)(fill_cov * (float)fa + 0.5f));
            }

            /* Hairline border around the rounded square */
            if (ba > 0 && sdf > -(border_w + 0.75f)) {
                float border_cov = sl_clampf(0.5f - sdf, 0.0f, 1.0f) -
                                   sl_clampf(0.5f - border_w - sdf, 0.0f, 1.0f);
                if (border_cov > 0.0f) {
                    sl_put_px(base, stride, clip, px, py, br, bg, bb,
                              (uint8_t)(border_cov * (float)ba + 0.5f));
                }
            }

            /* Crisp always-visible geometric SDF glyphs inside the 16x16pt button */
            float gdx = fdx / s;
            float gdy = fdy / s;
            if (fabsf(gdx) <= 5.5f && fabsf(gdy) <= 5.5f) {
                float gd = 100.0f;
                if (button_kind == 1) {
                    /* Close 'x' (2 diagonal strokes) */
                    float d1 = dist_to_segment(gdx, gdy, -3.0f, -3.0f, 3.0f, 3.0f);
                    float d2 = dist_to_segment(gdx, gdy, -3.0f, 3.0f, 3.0f, -3.0f);
                    gd = (d1 < d2) ? d1 : d2;
                } else if (button_kind == 2) {
                    /* Minimize '-' (clean horizontal bar) */
                    gd = dist_to_segment(gdx, gdy, -3.4f, 0.0f, 3.4f, 0.0f);
                } else if (classic) {
                    /* Classic Maximize: crisp hollow geometric square */
                    float top = dist_to_segment(gdx, gdy, -3.0f, -2.8f, 3.0f, -2.8f);
                    float bot = dist_to_segment(gdx, gdy, -3.0f, 2.8f, 3.0f, 2.8f);
                    float lft = dist_to_segment(gdx, gdy, -3.0f, -2.8f, -3.0f, 2.8f);
                    float rgt = dist_to_segment(gdx, gdy, 3.0f, -2.8f, 3.0f, 2.8f);
                    gd = top;
                    if (bot < gd)
                        gd = bot;
                    if (lft < gd)
                        gd = lft;
                    if (rgt < gd)
                        gd = rgt;
                } else {
                    /* Modern Maximize/Zoom: diagonal expand arrows (NE/SW corners) */
                    float diag = dist_to_segment(gdx, gdy, -2.9f, 2.9f, 2.9f, -2.9f);
                    float ne_h = dist_to_segment(gdx, gdy, 0.4f, -3.0f, 3.0f, -3.0f);
                    float ne_v = dist_to_segment(gdx, gdy, 3.0f, -3.0f, 3.0f, -0.4f);
                    float sw_h = dist_to_segment(gdx, gdy, -3.0f, 3.0f, -0.4f, 3.0f);
                    float sw_v = dist_to_segment(gdx, gdy, -3.0f, 0.4f, -3.0f, 3.0f);
                    gd = diag;
                    if (ne_h < gd)
                        gd = ne_h;
                    if (ne_v < gd)
                        gd = ne_v;
                    if (sw_h < gd)
                        gd = sw_h;
                    if (sw_v < gd)
                        gd = sw_v;
                }

                float half_stroke = (high_contrast ? 0.72f : 0.62f) * s;
                float gcov = sl_clampf(half_stroke - (gd * s) + 0.5f, 0.0f, 1.0f);
                if (gcov > 0.0f) {
                    uint8_t out_a = (uint8_t)(gcov * (float)ga + 0.5f);
                    sl_put_px(base, stride, clip, px, py, gr, gg, gb, out_a);
                }
            }
        }
    }
}

/* ============================================================================
 * 4. Frosted Cmd+Tab App Switcher HUD with CoreUI Vector Symbols
 * ============================================================================ */

#define SL_SYM_CACHE_CAP 24

typedef struct sl_sym_cache_entry {
    int used;
    char key[96];
    int dim;
    uint32_t *pixels; /* dim * dim premultiplied BGRA */
} sl_sym_cache_entry_t;

static pthread_mutex_t g_sym_lock = PTHREAD_MUTEX_INITIALIZER;
static sl_sym_cache_entry_t g_sym_cache[SL_SYM_CACHE_CAP];

static sl_sym_cache_entry_t *load_coreui_symbol_locked(const char *sym_name, int pt_size, uint8_t r,
                                                       uint8_t g, uint8_t b, uint8_t a) {
    if (!sym_name || !sym_name[0])
        return NULL;
    char key[96];
    snprintf(key, sizeof(key), "%s|%d|%02x%02x%02x%02x", sym_name, pt_size, r, g, b, a);
    int empty = -1;
    for (int i = 0; i < SL_SYM_CACHE_CAP; i++) {
        if (g_sym_cache[i].used && strcmp(g_sym_cache[i].key, key) == 0)
            return &g_sym_cache[i];
        if (!g_sym_cache[i].used && empty < 0)
            empty = i;
    }

    CFStringRef cfName =
        CFStringCreateWithCString(kCFAllocatorDefault, sym_name, kCFStringEncodingUTF8);
    if (!cfName)
        return NULL;
    bool exists = CUISystemSymbolExists(cfName);
    if (!exists) {
        CFRelease(cfName);
        return NULL;
    }

    CGImageRef img =
        CUICopyTintedSystemSymbolImage(cfName, (double)pt_size, 2.0, (double)r / 255.0,
                                       (double)g / 255.0, (double)b / 255.0, (double)a / 255.0);
    CFRelease(cfName);
    if (!img)
        return NULL;

    int dim = (int)CGImageGetWidth(img);
    if (dim <= 0)
        dim = pt_size * 2;
    uint32_t *pix = (uint32_t *)calloc((size_t)dim * (size_t)dim, sizeof(uint32_t));
    if (!pix) {
        CGImageRelease(img);
        return NULL;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx =
        cs ? CGBitmapContextCreate(
                 pix, (size_t)dim, (size_t)dim, 8, (size_t)dim * 4, cs,
                 (CGBitmapInfo)(kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little))
           : NULL;
    if (cs)
        CGColorSpaceRelease(cs);
    if (!ctx) {
        free(pix);
        CGImageRelease(img);
        return NULL;
    }
    CGContextSetBlendMode(ctx, SL_CG_BLEND_MODE_COPY);
    CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)dim, (CGFloat)dim), img);
    CGContextRelease(ctx);
    CGImageRelease(img);

    int slot = (empty >= 0) ? empty : (SL_SYM_CACHE_CAP - 1);
    free(g_sym_cache[slot].pixels);
    g_sym_cache[slot].used = 1;
    strncpy(g_sym_cache[slot].key, key, sizeof(g_sym_cache[slot].key) - 1);
    g_sym_cache[slot].key[sizeof(g_sym_cache[slot].key) - 1] = '\0';
    g_sym_cache[slot].dim = dim;
    g_sym_cache[slot].pixels = pix;
    return &g_sym_cache[slot];
}

static void blit_premul_scaled(uint8_t *base, uint32_t stride, sl_clip_rect_t clip,
                               const uint32_t *src, int sw, int sh, int dx0, int dy0, int dw,
                               int dh) {
    if (!src || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0)
        return;
    int y_start = (dy0 < clip.y0) ? (clip.y0 - dy0) : 0;
    int y_end = (dy0 + dh > clip.y1) ? (clip.y1 - dy0) : dh;
    int x_start = (dx0 < clip.x0) ? (clip.x0 - dx0) : 0;
    int x_end = (dx0 + dw > clip.x1) ? (clip.x1 - dx0) : dw;

    for (int y = y_start; y < y_end; y++) {
        float fy = ((float)y + 0.5f) * (float)sh / (float)dh - 0.5f;
        int iy0 = (int)floorf(fy);
        int iy1 = iy0 + 1;
        float wy = fy - (float)iy0;
        if (iy0 < 0)
            iy0 = 0;
        if (iy1 >= sh)
            iy1 = sh - 1;
        uint32_t *drow = (uint32_t *)(base + (size_t)(dy0 + y) * stride);
        for (int x = x_start; x < x_end; x++) {
            float fx = ((float)x + 0.5f) * (float)sw / (float)dw - 0.5f;
            int ix0 = (int)floorf(fx);
            int ix1 = ix0 + 1;
            float wx = fx - (float)ix0;
            if (ix0 < 0)
                ix0 = 0;
            if (ix1 >= sw)
                ix1 = sw - 1;

            uint32_t p00 = src[iy0 * sw + ix0];
            uint32_t p10 = src[iy0 * sw + ix1];
            uint32_t p01 = src[iy1 * sw + ix0];
            uint32_t p11 = src[iy1 * sw + ix1];

            float w00 = (1.0f - wx) * (1.0f - wy);
            float w10 = wx * (1.0f - wy);
            float w01 = (1.0f - wx) * wy;
            float w11 = wx * wy;

            float fa = ((p00 >> 24) & 0xffu) * w00 + ((p10 >> 24) & 0xffu) * w10 +
                       ((p01 >> 24) & 0xffu) * w01 + ((p11 >> 24) & 0xffu) * w11;
            if (fa < 0.5f)
                continue;

            float fr = ((p00 >> 16) & 0xffu) * w00 + ((p10 >> 16) & 0xffu) * w10 +
                       ((p01 >> 16) & 0xffu) * w01 + ((p11 >> 16) & 0xffu) * w11;
            float fg = ((p00 >> 8) & 0xffu) * w00 + ((p10 >> 8) & 0xffu) * w10 +
                       ((p01 >> 8) & 0xffu) * w01 + ((p11 >> 8) & 0xffu) * w11;
            float fb = (p00 & 0xffu) * w00 + (p10 & 0xffu) * w10 + (p01 & 0xffu) * w01 +
                       (p11 & 0xffu) * w11;

            uint32_t a = (uint32_t)(fa + 0.5f);
            if (a > 255u)
                a = 255u;
            uint32_t r = (uint32_t)(fr + 0.5f);
            if (r > a)
                r = a;
            uint32_t g = (uint32_t)(fg + 0.5f);
            if (g > a)
                g = a;
            uint32_t b = (uint32_t)(fb + 0.5f);
            if (b > a)
                b = a;
            drow[dx0 + x] = sl_blend_premul(drow[dx0 + x], r, g, b, a);
        }
    }
}

typedef struct hud_icon_style {
    uint8_t top_r, top_g, top_b;
    uint8_t bot_r, bot_g, bot_b;
    uint8_t sym_r, sym_g, sym_b;
    const char *symbol;
} hud_icon_style_t;

static hud_icon_style_t hud_style_for_app(const char *name, int idx) {
    const char *n = name ? name : "";
    if (strcasestr(n, "Filer") || strcasestr(n, "Finder")) {
        return (hud_icon_style_t){62, 162, 250, 20, 102, 224, 255, 255, 255, "folder.fill"};
    }
    if (strcasestr(n, "Terminal") || strcasestr(n, "Alacritty") || strcasestr(n, "Shell")) {
        return (hud_icon_style_t){56, 62, 76, 24, 28, 36, 240, 244, 250, "terminal"};
    }
    if (strcasestr(n, "Settings") || strcasestr(n, "Preferences")) {
        return (hud_icon_style_t){96, 104, 118, 56, 62, 74, 240, 244, 250, "gearshape.fill"};
    }
    if (strcasestr(n, "Atlas")) {
        return (hud_icon_style_t){32, 134, 152, 18, 86, 108, 255, 255, 255, "globe"};
    }
    if (strcasestr(n, "Safari") || strcasestr(n, "Browser")) {
        return (hud_icon_style_t){58, 154, 246, 24, 96, 212, 255, 255, 255, "safari"};
    }
    if (strcasestr(n, "Text") || strcasestr(n, "Note") || strcasestr(n, "Edit") ||
        strcasestr(n, "Doc")) {
        return (hud_icon_style_t){232, 168, 72, 188, 116, 36, 255, 255, 255, "doc.text"};
    }
    /* Curated deep macOS icon tiles (preserve clean high contrast on both Light
     * and Dark frosted HUD glass as well as HB-P7-wm-chrome-gate.sh telemetry) */
    static const hud_icon_style_t kCurated[] = {
        {54, 66, 92, 28, 36, 56, 242, 246, 255, "desktopcomputer"},
        {46, 82, 104, 24, 48, 68, 242, 248, 255, "square.grid.2x2"},
        {72, 62, 106, 42, 34, 72, 246, 242, 255, "hammer"},
        {44, 96, 82, 24, 60, 52, 240, 255, 248, "doc.text"},
        {92, 64, 72, 56, 36, 44, 255, 244, 246, "paintbrush"},
        {58, 78, 112, 32, 46, 74, 242, 248, 255, "globe"},
    };
    return kCurated[(unsigned)idx % (sizeof(kCurated) / sizeof(kCurated[0]))];
}

static void draw_aa_rounded_pill(uint8_t *base, uint32_t stride, sl_clip_rect_t clip, int rx,
                                 int ry, int rw, int rh, float rad, float sc, uint8_t fr,
                                 uint8_t fg, uint8_t fb, uint8_t fa, uint8_t br, uint8_t bg,
                                 uint8_t bb, uint8_t ba) {
    if (rw <= 0 || rh <= 0)
        return;
    float cx = (float)rx + (float)rw * 0.5f;
    float cy = (float)ry + (float)rh * 0.5f;
    float hx = (float)rw * 0.5f - rad;
    float hy = (float)rh * 0.5f - rad;
    if (hx < 0.0f)
        hx = 0.0f;
    if (hy < 0.0f)
        hy = 0.0f;
    float ring_w = 1.5f * ((sc >= 1.0f) ? sc : 1.0f);

    int y0 = (ry - 1 > clip.y0) ? (ry - 1) : clip.y0;
    int y1 = (ry + rh + 1 < clip.y1) ? (ry + rh + 1) : clip.y1;
    int x0 = (rx - 1 > clip.x0) ? (rx - 1) : clip.x0;
    int x1 = (rx + rw + 1 < clip.x1) ? (rx + rw + 1) : clip.x1;

    for (int py = y0; py < y1; py++) {
        float dy = fabsf(((float)py + 0.5f) - cy) - hy;
        float qy = (dy > 0.0f) ? dy : 0.0f;
        for (int px = x0; px < x1; px++) {
            float dx = fabsf(((float)px + 0.5f) - cx) - hx;
            float qx = (dx > 0.0f) ? dx : 0.0f;
            float outside = sqrtf(qx * qx + qy * qy);
            float inside = (dx > dy) ? dx : dy;
            if (inside > 0.0f)
                inside = 0.0f;
            float sdf = outside + inside - rad;
            if (sdf > 0.75f)
                continue;

            float cov = sl_clampf(0.5f - sdf, 0.0f, 1.0f);
            if (fa > 0 && cov > 0.0f) {
                sl_put_px(base, stride, clip, px, py, fr, fg, fb,
                          (uint8_t)(cov * (float)fa + 0.5f));
            }
            if (ba > 0 && sdf > -(ring_w + 0.75f)) {
                float ring =
                    sl_clampf(0.5f - sdf, 0.0f, 1.0f) - sl_clampf(0.5f - ring_w - sdf, 0.0f, 1.0f);
                if (ring > 0.0f) {
                    sl_put_px(base, stride, clip, px, py, br, bg, bb,
                              (uint8_t)(ring * (float)ba + 0.5f));
                }
            }
        }
    }
}

static void draw_hud_squircle_icon(uint8_t *base, uint32_t stride, sl_clip_rect_t clip, int tx,
                                   int ty, int sz, int dark_mode, float sc,
                                   const hud_icon_style_t *st) {
    if (sz < 12 || !st)
        return;
    float s = (sc >= 1.0f) ? sc : 1.0f;
    float half = (float)sz * 0.5f;
    float cx = (float)tx + half;
    float cy = (float)ty + half;
    int shd_x_pad = (int)llroundf(3.0f * s);
    int shd_y_pad = (int)llroundf(6.0f * s);
    /* Fast exact p=4 superellipse (zero powf() calls in hot loop) */
    /* 1. Soft diffused drop shadow below squircle */
    for (int y = ty - 1; y < ty + sz + shd_y_pad; y++) {
        if (y < clip.y0 || y >= clip.y1)
            continue;
        float ny = (((float)y + 0.5f - (cy + 2.5f * s)) / (half + 1.5f * s));
        float ny2 = ny * ny;
        if (ny2 > 1.49f)
            continue;
        float nyp = ny2 * ny2;
        for (int x = tx - shd_x_pad; x < tx + sz + shd_x_pad; x++) {
            if (x < clip.x0 || x >= clip.x1)
                continue;
            float nx = (((float)x + 0.5f - cx) / (half + 1.2f * s));
            float nx2 = nx * nx;
            if (nx2 > 1.49f)
                continue;
            float r = sqrtf(sqrtf(nx2 * nx2 + nyp));
            if (r >= 1.15f)
                continue;
            float af = (r <= 0.88f) ? 1.0f : (1.15f - r) / 0.27f;
            af *= af;
            uint8_t sa = (uint8_t)(af * (dark_mode ? 86.0f : 54.0f));
            sl_put_px(base, stride, clip, x, y, 8, 12, 22, sa);
        }
    }

    /* 2. Squircle body with lighting gradient + top glass sheen + 1px inner rim */
    for (int y = ty - 1; y <= ty + sz; y++) {
        if (y < clip.y0 || y >= clip.y1)
            continue;
        float fy = sl_clampf(((float)y + 0.5f - (float)ty) / (float)sz, 0.0f, 1.0f);
        float dy = ((float)y + 0.5f - cy) / (half - 0.5f);
        float dy2 = dy * dy;
        if (dy2 > 1.33f)
            continue;
        float adyp = dy2 * dy2;

        float br = sl_lerpf((float)st->top_r, (float)st->bot_r, fy);
        float bg = sl_lerpf((float)st->top_g, (float)st->bot_g, fy);
        float bb = sl_lerpf((float)st->top_b, (float)st->bot_b, fy);

        for (int x = tx - 1; x <= tx + sz; x++) {
            if (x < clip.x0 || x >= clip.x1)
                continue;
            float dx = ((float)x + 0.5f - cx) / (half - 0.5f);
            float dx2 = dx * dx;
            if (dx2 > 1.33f)
                continue;
            float r = sqrtf(sqrtf(dx2 * dx2 + adyp));
            float dist_px = (r - 1.0f) * (half - 0.5f);
            if (dist_px > 0.75f)
                continue;

            float cov = sl_clampf((0.75f - dist_px) / 1.5f, 0.0f, 1.0f);
            float rr = br, gg = bg, bb2 = bb;

            if (fy < 0.48f) {
                float sheen = (1.0f - fy / 0.48f) * 0.13f;
                rr += (255.0f - rr) * sheen;
                gg += (255.0f - gg) * sheen;
                bb2 += (255.0f - bb2) * sheen;
            }
            if (dist_px > -1.35f * s && dist_px <= 0.1f) {
                if (dy < 0.0f) {
                    float rim = (-dy) * 0.30f;
                    rr += (255.0f - rr) * rim;
                    gg += (255.0f - gg) * rim;
                    bb2 += (255.0f - bb2) * rim;
                } else {
                    float shade = dy * 0.16f;
                    rr *= (1.0f - shade);
                    gg *= (1.0f - shade);
                    bb2 *= (1.0f - shade);
                }
            }

            sl_put_px(base, stride, clip, x, y, (uint8_t)sl_clampf(rr + 0.5f, 0.0f, 255.0f),
                      (uint8_t)sl_clampf(gg + 0.5f, 0.0f, 255.0f),
                      (uint8_t)sl_clampf(bb2 + 0.5f, 0.0f, 255.0f), (uint8_t)(cov * 255.0f + 0.5f));
        }
    }

    /* 3. Centered CoreUI vector system symbol with subtle drop shadow */
    int sym_draw = (int)llroundf((float)sz * 0.52f);
    if (sym_draw < 20)
        sym_draw = 20;
    int sx = tx + (sz - sym_draw) / 2;
    int sy = ty + (sz - sym_draw) / 2;
    int sym_shd_dy = (int)llroundf(s);
    if (sym_shd_dy < 1)
        sym_shd_dy = 1;

    const char *sym_name = st->symbol ? st->symbol : "desktopcomputer";
    pthread_mutex_lock(&g_sym_lock);
    sl_sym_cache_entry_t *sym =
        load_coreui_symbol_locked(sym_name, 32, st->sym_r, st->sym_g, st->sym_b, 252);
    if (!sym && strcmp(sym_name, "desktopcomputer") != 0) {
        sym =
            load_coreui_symbol_locked("desktopcomputer", 32, st->sym_r, st->sym_g, st->sym_b, 252);
    }
    sl_sym_cache_entry_t *shd = sym ? load_coreui_symbol_locked(sym_name, 32, 0, 0, 0, 62) : NULL;
    if (shd && shd->pixels) {
        blit_premul_scaled(base, stride, clip, shd->pixels, shd->dim, shd->dim, sx, sy + sym_shd_dy,
                           sym_draw, sym_draw);
    }
    if (sym && sym->pixels) {
        blit_premul_scaled(base, stride, clip, sym->pixels, sym->dim, sym->dim, sx, sy, sym_draw,
                           sym_draw);
    }
    pthread_mutex_unlock(&g_sym_lock);
}

void sl_chrome_draw_app_switcher_bgra(uint8_t *base, uint32_t w, uint32_t h, uint32_t stride,
                                      sl_clip_rect_t clip, const ca_desktop_snapshot_t *desk,
                                      float backing_scale) {
    if (!desk || !desk->switcher_active || desk->switcher_count <= 0)
        return;

    int count = desk->switcher_count;
    if (count > CA_SWITCHER_MAX_APPS)
        count = CA_SWITCHER_MAX_APPS;

    int dark = desk->dark_mode ? 1 : 0;
    float sc = (backing_scale >= 1.0f) ? backing_scale : 1.0f;

    sls_switcher_hud_layout_t hud;
    sls_switcher_compute_layout(w, h, ca_scaled_menubar_h(sc), count, sc, &hud);
    int tile_w = hud.tile_w;
    int gap = hud.gap;
    int pad_x = hud.pad_x;
    int panel_w = hud.panel_w;
    int panel_h = hud.panel_h;
    int px = hud.px;
    int py = hud.py;

    /* Early reject if dirty rect doesn't intersect HUD + shadow bounds */
    sl_clip_rect_t outer = {
        px - hud.margin_l > clip.x0 ? px - hud.margin_l : clip.x0,
        py - hud.margin_t > clip.y0 ? py - hud.margin_t : clip.y0,
        px + panel_w + hud.margin_r < clip.x1 ? px + panel_w + hud.margin_r : clip.x1,
        py + panel_h + hud.margin_b < clip.y1 ? py + panel_h + hud.margin_b : clip.y1};
    if (outer.x0 >= outer.x1 || outer.y0 >= outer.y1)
        return;

    /* 1. SLBackdropMaterialHUDWindow elevated Harmony surface (blur OFF by default) */
    int classic = (sl_backdrop_get_harmony_theme_family() == SL_HARMONY_THEME_CLASSIC) ? 1 : 0;
    float hud_cr = (classic ? 8.0f : 16.0f) * sc;
    sl_backdrop_apply_bgra(base, w, h, stride, clip, 0xFFFF0002u, px, py, panel_w, panel_h,
                           SL_BACKDROP_MATERIAL_HUD_WINDOW, dark, 0.0f, hud_cr, -1.0f, 1.0f, sc);

    /* 2. Soft two-layer drop shadow */
    sl_shadow_params_t hud_sh = {1, 0, 0.0f, 0.0f, 0, 0, 0};
    sl_draw_two_layer_shadow_bgra(base, w, h, stride, clip, px, py, panel_w, panel_h, hud_cr,
                                  &hud_sh, 1.0f, sc);

    /* 3. Crisp 1px specular rim */
    sl_draw_specular_rim_bgra(base, w, h, stride, clip, px, py, panel_w, panel_h, hud_cr, dark, 1,
                              1.0f, sc);

    sl_clip_rect_t panel = {px > clip.x0 ? px : clip.x0, py > clip.y0 ? py : clip.y0,
                            px + panel_w < clip.x1 ? px + panel_w : clip.x1,
                            py + panel_h < clip.y1 ? py + panel_h : clip.y1};
    if (panel.x0 >= panel.x1 || panel.y0 >= panel.y1)
        return;

    /* 4. App tiles: Harmony-scaled selection pill + squircle + Retina CoreText label */
    float sel_rad = (classic ? 6.0f : 13.0f) * sc;
    int label_pad_x = hm_pt_to_px(4.0, (double)sc);
    for (int i = 0; i < count; i++) {
        int tx = px + pad_x + i * (tile_w + gap);
        int ty = py + hud.pad_y;
        int th = hud.tile_h;
        int sel = (i == desk->switcher_selected);

        if (sel) {
            if (dark) {
                draw_aa_rounded_pill(base, stride, panel, tx, ty, tile_w, th, sel_rad, sc, 255, 255,
                                     255, 38, 255, 255, 255, 86);
            } else {
                draw_aa_rounded_pill(base, stride, panel, tx, ty, tile_w, th, sel_rad, sc, 16, 22,
                                     34, 22, 16, 22, 34, 44);
            }
        }

        const char *name = desk->switcher_apps[i][0] ? desk->switcher_apps[i] : "App";
        hud_icon_style_t st = hud_style_for_app(name, i);

        int icon_sz = hud.icon_sz;
        int ix = tx + (tile_w - icon_sz) / 2;
        int iy = ty + hud.icon_pad_y;
        draw_hud_squircle_icon(base, stride, panel, ix, iy, icon_sz, dark, sc, &st);

        /* Crisp centered CoreText app label below the icon (warm Harmony ink) */
        uint8_t lr = dark ? 0xF5 : 0x1C;
        uint8_t lg = dark ? 0xF2 : 0x19;
        uint8_t lb = dark ? 0xEC : 0x17;
        uint8_t la = sel ? 255 : 210;
        sl_chrome_draw_text_bgra(
            base, stride, panel, name, sel ? SL_TEXT_STYLE_HUD_SELECTED : SL_TEXT_STYLE_HUD_REGULAR,
            tx + label_pad_x, iy + icon_sz + hud.label_gap_y, tile_w - 2 * label_pad_x, hud.label_h,
            SL_TEXT_ALIGN_CENTER, lr, lg, lb, la, sc);
    }
}

void sl_chrome_warmup(void) {
    pthread_mutex_lock(&g_text_lock);
    init_fonts_locked();
    /* Prime CoreText/Onyx2D glyph rasterizer for both SemiBold and Medium faces once at startup */
    (void)get_or_render_text_locked("EdenOS File Edit View Window Help", SL_TEXT_STYLE_MENUBAR_BOLD,
                                    280, 26, 24, 28, 36, 240, 1.0f);
    (void)get_or_render_text_locked("File   Edit   View   Window   Help",
                                    SL_TEXT_STYLE_MENUBAR_REGULAR, 280, 26, 38, 46, 58, 232, 1.0f);
    pthread_mutex_unlock(&g_text_lock);

    static const char *kWarmSyms[] = {"folder.fill", "terminal",        "gearshape.fill", "safari",
                                      "doc.text",    "desktopcomputer", "square.grid.2x2"};
    pthread_mutex_lock(&g_sym_lock);
    for (size_t i = 0; i < sizeof(kWarmSyms) / sizeof(kWarmSyms[0]); i++) {
        (void)load_coreui_symbol_locked(kWarmSyms[i], 32, 240, 244, 250, 252);
        (void)load_coreui_symbol_locked(kWarmSyms[i], 32, 255, 255, 255, 252);
        (void)load_coreui_symbol_locked(kWarmSyms[i], 32, 0, 0, 0, 62);
    }
    pthread_mutex_unlock(&g_sym_lock);
}
