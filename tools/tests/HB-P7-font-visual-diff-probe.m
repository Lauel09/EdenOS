/* SPDX-License-Identifier: MPL-2.0
 * HB-P7-font-visual-diff-probe.m -- Phase 7 P7-T16 Dual-Arch CoreText +
 * CoreGraphics 2x Retina Typography Craft, Dark-Mode Stem Darkening &
 * Visual Audit Specimen Probe.
 *
 * Links ONLY CoreText, CoreGraphics, CoreFoundation, IOSurface, SkyLight
 * (ZERO AppKit dependency).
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
#import <CoreText/CoreText.h>
#import <IOSurface/IOSurfaceRef.h>
#import "SkyLight.h"

/* CoreGraphics font smoothing style SPI (implemented in CoreGraphics + Onyx2D). */
extern void CGContextSetFontSmoothingStyle(CGContextRef c, int style);
extern int  CGContextGetFontSmoothingStyle(CGContextRef c);

static volatile sig_atomic_t g_stop = 0;
static void on_sig(int sig) { (void)sig; g_stop = 1; }

/* ------------------------------------------------------------------------- */
/* Surface & Bitmap Context Helpers                                          */
/* ------------------------------------------------------------------------- */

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

static CGContextRef create_bgra_bitmap(int w, int h, uint8_t **out_buf)
{
    size_t bpr = (size_t)w * 4;
    uint8_t *buf = (uint8_t *)calloc((size_t)h, bpr);
    if (!buf) return NULL;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        buf, (size_t)w, (size_t)h, 8, bpr, cs,
        kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(cs);
    if (!ctx) {
        free(buf);
        return NULL;
    }
    *out_buf = buf;
    return ctx;
}

/* ------------------------------------------------------------------------- */
/* Font Creation Helpers (CoreText only, ZERO AppKit)                        */
/* ------------------------------------------------------------------------- */

static CTFontRef create_system_font_with_weight(CGFloat size, CGFloat weight_trait)
{
    CTFontRef base = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, NULL);
    if (!base) return NULL;

    CFNumberRef wnum = CFNumberCreate(kCFAllocatorDefault, kCFNumberCGFloatType, &weight_trait);
    CFMutableDictionaryRef traits = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(traits, kCTFontWeightTrait, wnum);
    if (weight_trait >= 0.35) {
        uint32_t sym = kCTFontTraitBold;
        CFNumberRef snum = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &sym);
        CFDictionarySetValue(traits, kCTFontSymbolicTrait, snum);
        CFRelease(snum);
    }

    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontTraitsAttribute, traits);

    CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes(attrs);
    CTFontRef weighted = CTFontCreateCopyWithAttributes(base, size, NULL, desc);

    CFRelease(desc);
    CFRelease(attrs);
    CFRelease(traits);
    CFRelease(wnum);
    CFRelease(base);
    return weighted;
}

static CTFontRef create_family_font(const char *family_utf8, CGFloat size)
{
    CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, family_utf8, kCFStringEncodingUTF8);
    if (!name) return NULL;
    CTFontRef f = CTFontCreateWithName(name, size, NULL);
    CFRelease(name);
    return f;
}

static CTLineRef create_line_utf8(const char *utf8, CTFontRef font, CGColorRef color)
{
    CFStringRef str = CFStringCreateWithCString(kCFAllocatorDefault, utf8, kCFStringEncodingUTF8);
    if (!str) return NULL;

    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        kCFAllocatorDefault, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontAttributeName, font);
    if (color) {
        CFDictionarySetValue(attrs, kCTForegroundColorAttributeName, color);
    }

    CFAttributedStringRef astr = CFAttributedStringCreate(kCFAllocatorDefault, str, attrs);
    CTLineRef line = astr ? CTLineCreateWithAttributedString(astr) : NULL;

    if (astr) CFRelease(astr);
    CFRelease(attrs);
    CFRelease(str);
    return line;
}

static void draw_text_utf8(CGContextRef ctx, CGFloat x, CGFloat y,
                           const char *utf8, CTFontRef font,
                           CGFloat r, CGFloat g, CGFloat b, CGFloat a)
{
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGFloat comps[4] = { r, g, b, a };
    CGColorRef col = CGColorCreate(cs, comps);
    CTLineRef line = create_line_utf8(utf8, font, col);
    if (line) {
        CGContextSetRGBFillColor(ctx, r, g, b, a);
        CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
        CGContextSetTextPosition(ctx, x, y);
        CTLineDraw(line, ctx);
        CFRelease(line);
    }
    CGColorRelease(col);
    CGColorSpaceRelease(cs);
}

static void fill_rounded_rect(CGContextRef ctx, CGRect rect, CGFloat radius,
                              CGFloat r, CGFloat g, CGFloat b, CGFloat a)
{
    CGFloat x0 = rect.origin.x;
    CGFloat y0 = rect.origin.y;
    CGFloat x1 = x0 + rect.size.width;
    CGFloat y1 = y0 + rect.size.height;
    if (radius > rect.size.width * 0.5)  radius = rect.size.width * 0.5;
    if (radius > rect.size.height * 0.5) radius = rect.size.height * 0.5;

    CGContextSaveGState(ctx);
    CGContextSetRGBFillColor(ctx, r, g, b, a);
    CGContextBeginPath(ctx);
    CGContextMoveToPoint(ctx, x0 + radius, y0);
    CGContextAddLineToPoint(ctx, x1 - radius, y0);
    CGContextAddArcToPoint(ctx, x1, y0, x1, y0 + radius, radius);
    CGContextAddLineToPoint(ctx, x1, y1 - radius);
    CGContextAddArcToPoint(ctx, x1, y1, x1 - radius, y1, radius);
    CGContextAddLineToPoint(ctx, x0 + radius, y1);
    CGContextAddArcToPoint(ctx, x0, y1, x0, y1 - radius, radius);
    CGContextAddLineToPoint(ctx, x0, y0 + radius);
    CGContextAddArcToPoint(ctx, x0, y0, x0 + radius, y0, radius);
    CGContextClosePath(ctx);
    CGContextFillPath(ctx);
    CGContextRestoreGState(ctx);
}

static void stroke_rounded_rect(CGContextRef ctx, CGRect rect, CGFloat radius,
                                CGFloat lw, CGFloat r, CGFloat g, CGFloat b, CGFloat a)
{
    CGFloat x0 = rect.origin.x;
    CGFloat y0 = rect.origin.y;
    CGFloat x1 = x0 + rect.size.width;
    CGFloat y1 = y0 + rect.size.height;
    if (radius > rect.size.width * 0.5)  radius = rect.size.width * 0.5;
    if (radius > rect.size.height * 0.5) radius = rect.size.height * 0.5;

    CGContextSaveGState(ctx);
    CGContextSetRGBStrokeColor(ctx, r, g, b, a);
    CGContextSetLineWidth(ctx, lw);
    CGContextBeginPath(ctx);
    CGContextMoveToPoint(ctx, x0 + radius, y0);
    CGContextAddLineToPoint(ctx, x1 - radius, y0);
    CGContextAddArcToPoint(ctx, x1, y0, x1, y0 + radius, radius);
    CGContextAddLineToPoint(ctx, x1, y1 - radius);
    CGContextAddArcToPoint(ctx, x1, y1, x1 - radius, y1, radius);
    CGContextAddLineToPoint(ctx, x0 + radius, y1);
    CGContextAddArcToPoint(ctx, x0, y1, x0, y1 - radius, radius);
    CGContextAddLineToPoint(ctx, x0, y0 + radius);
    CGContextAddArcToPoint(ctx, x0, y0, x0 + radius, y0, radius);
    CGContextClosePath(ctx);
    CGContextStrokePath(ctx);
    CGContextRestoreGState(ctx);
}

/* ------------------------------------------------------------------------- */
/* Quantitative Image Metrics (BGRA Premultiplied Little-Endian)             */
/* ------------------------------------------------------------------------- */

static inline double pixel_luma(const uint8_t *buf, int w, int x, int y)
{
    const uint8_t *p = buf + ((size_t)y * (size_t)w + (size_t)x) * 4;
    return 0.2126 * p[2] + 0.7152 * p[1] + 0.0722 * p[0];
}

/* Compute total ink coverage (normalized luma contrast vs background) */
static double measure_ink_density(const uint8_t *buf, int w, int h, double bg_luma,
                                  int *out_min_y, int *out_max_y, int *out_ink_px)
{
    double sum = 0.0;
    int min_y = h, max_y = -1, cnt = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            double d = fabs(pixel_luma(buf, w, x, y) - bg_luma) / 255.0;
            if (d > 0.05) {
                sum += d;
                cnt++;
                if (y < min_y) min_y = y;
                if (y > max_y) max_y = y;
            }
        }
    }
    if (out_min_y) *out_min_y = min_y;
    if (out_max_y) *out_max_y = max_y;
    if (out_ink_px) *out_ink_px = cnt;
    return sum;
}

/* Mean Sobel edge magnitude over active ink neighborhood */
static double measure_sobel_sharpness(const uint8_t *buf, int w, int h, double bg_luma)
{
    double sum = 0.0;
    int cnt = 0;
    for (int y = 1; y < h - 1; y++) {
        for (int x = 1; x < w - 1; x++) {
            double l00 = pixel_luma(buf, w, x - 1, y - 1);
            double l10 = pixel_luma(buf, w, x,     y - 1);
            double l20 = pixel_luma(buf, w, x + 1, y - 1);
            double l01 = pixel_luma(buf, w, x - 1, y);
            double l11 = pixel_luma(buf, w, x,     y);
            double l21 = pixel_luma(buf, w, x + 1, y);
            double l02 = pixel_luma(buf, w, x - 1, y + 1);
            double l12 = pixel_luma(buf, w, x,     y + 1);
            double l22 = pixel_luma(buf, w, x + 1, y + 1);
            double gx = -l00 + l20 - 2.0 * l01 + 2.0 * l21 - l02 + l22;
            double gy = -l00 - 2.0 * l10 - l20 + l02 + 2.0 * l12 + l22;
            double mag = sqrt(gx * gx + gy * gy);
            if (fabs(l11 - bg_luma) > 12.0 || mag > 40.0) {
                sum += mag;
                cnt++;
            }
        }
    }
    return cnt > 0 ? (sum / (double)cnt) : 0.0;
}

/* Nearest/bilinear 2x upscale of a 1x bitmap for 2x vs upscaled-1x sharpness test */
static uint8_t *upscale_2x_bilinear(const uint8_t *src, int sw, int sh)
{
    int dw = sw * 2, dh = sh * 2;
    uint8_t *dst = (uint8_t *)calloc((size_t)dw * (size_t)dh, 4);
    if (!dst) return NULL;
    for (int y = 0; y < dh; y++) {
        double sy = ((double)y + 0.5) * 0.5 - 0.5;
        int y0 = (int)floor(sy);
        double fy = sy - y0;
        if (y0 < 0) { y0 = 0; fy = 0.0; }
        int y1 = (y0 + 1 < sh) ? (y0 + 1) : (sh - 1);
        for (int x = 0; x < dw; x++) {
            double sx = ((double)x + 0.5) * 0.5 - 0.5;
            int x0 = (int)floor(sx);
            double fx = sx - x0;
            if (x0 < 0) { x0 = 0; fx = 0.0; }
            int x1 = (x0 + 1 < sw) ? (x0 + 1) : (sw - 1);
            const uint8_t *p00 = src + ((size_t)y0 * (size_t)sw + (size_t)x0) * 4;
            const uint8_t *p10 = src + ((size_t)y0 * (size_t)sw + (size_t)x1) * 4;
            const uint8_t *p01 = src + ((size_t)y1 * (size_t)sw + (size_t)x0) * 4;
            const uint8_t *p11 = src + ((size_t)y1 * (size_t)sw + (size_t)x1) * 4;
            uint8_t *out = dst + ((size_t)y * (size_t)dw + (size_t)x) * 4;
            for (int c = 0; c < 4; c++) {
                double top = p00[c] * (1.0 - fx) + p10[c] * fx;
                double bot = p01[c] * (1.0 - fx) + p11[c] * fx;
                double v = top * (1.0 - fy) + bot * fy;
                out[c] = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : (int)lround(v)));
            }
        }
    }
    return dst;
}

static double render_string_ink(const char *utf8, CTFontRef font, int scale,
                                int dark, int smooth_style,
                                int *out_min_y, int *out_max_y, int *out_ink_px)
{
    int lw = 360, lh = 48;
    int pw = lw * scale, ph = lh * scale;
    uint8_t *buf = NULL;
    CGContextRef ctx = create_bgra_bitmap(pw, ph, &buf);
    if (!ctx) return 0.0;

    CGFloat bg = dark ? 0.11 : 0.96;
    CGFloat fg = dark ? 0.95 : 0.09;
    CGContextSetRGBFillColor(ctx, bg, bg, bg, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, pw, ph));

    CGContextSaveGState(ctx);
    CGContextScaleCTM(ctx, (CGFloat)scale, (CGFloat)scale);
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, smooth_style != 0);
    CGContextSetShouldSmoothFonts(ctx, smooth_style != 0);
    CGContextSetFontSmoothingStyle(ctx, smooth_style);

    draw_text_utf8(ctx, 12.0, 14.0, utf8, font, fg, fg, fg, 1.0);
    CGContextRestoreGState(ctx);

    double bg_luma = bg * 255.0;
    double ink = measure_ink_density(buf, pw, ph, bg_luma, out_min_y, out_max_y, out_ink_px);
    CGContextRelease(ctx);
    free(buf);
    return ink;
}

/* ------------------------------------------------------------------------- */
/* Self-Test Suite                                                           */
/* ------------------------------------------------------------------------- */

static int run_self_test(void)
{
    int fails = 0;
    printf("=== HB-P7-font-visual-diff-probe --self-test ===\n");

    /* 1. Canonical macOS UI Font Hierarchy & Weight Fidelity */
    const CGFloat weights[4] = { 0.0, 0.23, 0.30, 0.40 };
    const char *wlabels[4]   = { "Regular(400)", "Medium(500)", "Semibold(600)", "Bold(700)" };
    double light_ink[4] = { 0 }, dark_ink[4] = { 0 };
    int weights_ok = 1;

    for (int i = 0; i < 4; i++) {
        CTFontRef f = create_system_font_with_weight(13.0, weights[i]);
        if (!f) { weights_ok = 0; continue; }
        CFStringRef ps = CTFontCopyPostScriptName(f);
        char psbuf[128] = "(null)";
        if (ps) {
            CFStringGetCString(ps, psbuf, sizeof(psbuf), kCFStringEncodingUTF8);
            CFRelease(ps);
        }
        light_ink[i] = render_string_ink("Hamburgerfontsiv 1234567890", f, 2, 0, 16, NULL, NULL, NULL);
        dark_ink[i]  = render_string_ink("Hamburgerfontsiv 1234567890", f, 2, 1, 16, NULL, NULL, NULL);
        printf("  WEIGHT %s: ps=%s light_ink=%.1f dark_ink=%.1f\n",
               wlabels[i], psbuf, light_ink[i], dark_ink[i]);
        CFRelease(f);
    }

    int mono_light = (light_ink[0] > 50.0 && light_ink[0] < light_ink[1] &&
                      light_ink[1] < light_ink[2] && light_ink[2] < light_ink[3]);
    int mono_dark  = (dark_ink[0]  > 50.0 && dark_ink[0]  < dark_ink[1]  &&
                      dark_ink[1]  < dark_ink[2]  && dark_ink[2]  < dark_ink[3]);
    if (weights_ok && mono_light && mono_dark) {
        printf("CHECK WEIGHT_MONOTONIC_400_700: PASS (light=%.1f<%.1f<%.1f<%.1f dark=%.1f<%.1f<%.1f<%.1f)\n",
               light_ink[0], light_ink[1], light_ink[2], light_ink[3],
               dark_ink[0], dark_ink[1], dark_ink[2], dark_ink[3]);
    } else {
        printf("CHECK WEIGHT_MONOTONIC_400_700: FAIL (light=%.1f,%.1f,%.1f,%.1f dark=%.1f,%.1f,%.1f,%.1f)\n",
               light_ink[0], light_ink[1], light_ink[2], light_ink[3],
               dark_ink[0], dark_ink[1], dark_ink[2], dark_ink[3]);
        fails++;
    }

    /* 2. Dark-Mode vs Light-Mode Stroke-Weight Balance (13pt Regular & 11pt Caption) */
    CTFontRef f11 = create_system_font_with_weight(11.0, 0.0);
    double l11 = render_string_ink("Menu Bar Sidebar Typography 11pt", f11, 2, 0, 16, NULL, NULL, NULL);
    double d11 = render_string_ink("Menu Bar Sidebar Typography 11pt", f11, 2, 1, 16, NULL, NULL, NULL);
    CFRelease(f11);

    double ratio13 = (light_ink[0] > 0.0) ? (dark_ink[0] / light_ink[0]) : 0.0;
    double ratio11 = (l11 > 0.0) ? (d11 / l11) : 0.0;
    if (ratio13 >= 0.85 && ratio13 <= 1.25 && ratio11 >= 0.85 && ratio11 <= 1.25) {
        printf("CHECK DARK_LIGHT_STROKE_BALANCE: PASS (13pt=%.3f 11pt=%.3f)\n", ratio13, ratio11);
    } else {
        printf("CHECK DARK_LIGHT_STROKE_BALANCE: FAIL (13pt=%.3f 11pt=%.3f; want 0.85..1.25)\n", ratio13, ratio11);
        fails++;
    }

    /* 3. CGContextSetFontSmoothingStyle Roundtrip & Visual Effect (style 0 vs 1 vs 2 vs 3) */
    CTFontRef f13 = create_system_font_with_weight(13.0, 0.0);
    uint8_t *tmpb = NULL;
    CGContextRef tctx = create_bgra_bitmap(64, 64, &tmpb);
    CGContextSetFontSmoothingStyle(tctx, 2);
    int s_got2 = CGContextGetFontSmoothingStyle(tctx);
    CGContextSetFontSmoothingStyle(tctx, 3);
    int s_got3 = CGContextGetFontSmoothingStyle(tctx);
    CGContextRelease(tctx);
    free(tmpb);

    double sm_d0 = render_string_ink("Stem darkening verification", f13, 2, 1, 0, NULL, NULL, NULL);
    double sm_d1 = render_string_ink("Stem darkening verification", f13, 2, 1, 1, NULL, NULL, NULL);
    double sm_d2 = render_string_ink("Stem darkening verification", f13, 2, 1, 2, NULL, NULL, NULL);
    double sm_d3 = render_string_ink("Stem darkening verification", f13, 2, 1, 3, NULL, NULL, NULL);
    if (s_got2 == 2 && s_got3 == 3 && sm_d0 < sm_d1 && sm_d1 < sm_d2 && sm_d2 < sm_d3) {
        printf("CHECK FONT_SMOOTHING_STYLE: PASS (roundtrip=2,3 dark_ink: s0=%.1f < s1=%.1f < s2=%.1f < s3=%.1f)\n",
               sm_d0, sm_d1, sm_d2, sm_d3);
    } else {
        printf("CHECK FONT_SMOOTHING_STYLE: FAIL (roundtrip=%d,%d dark_ink: s0=%.1f s1=%.1f s2=%.1f s3=%.1f)\n",
               s_got2, s_got3, sm_d0, sm_d1, sm_d2, sm_d3);
        fails++;
    }

    /* 4. 2x Retina vs Upscaled 1x Sobel Edge Sharpness (>= 1.7x) */
    {
        int lw = 320, lh = 44;
        uint8_t *b1 = NULL, *b2 = NULL;
        CGContextRef c1 = create_bgra_bitmap(lw, lh, &b1);
        CGContextRef c2 = create_bgra_bitmap(lw * 2, lh * 2, &b2);

        CGContextSetRGBFillColor(c1, 0.96, 0.96, 0.96, 1.0);
        CGContextFillRect(c1, CGRectMake(0, 0, lw, lh));
        draw_text_utf8(c1, 10.0, 14.0, "Retina 2x Typography Sharpness 13pt", f13, 0.08, 0.08, 0.08, 1.0);

        CGContextSetRGBFillColor(c2, 0.96, 0.96, 0.96, 1.0);
        CGContextFillRect(c2, CGRectMake(0, 0, lw * 2, lh * 2));
        CGContextScaleCTM(c2, 2.0, 2.0);
        draw_text_utf8(c2, 10.0, 14.0, "Retina 2x Typography Sharpness 13pt", f13, 0.08, 0.08, 0.08, 1.0);

        uint8_t *b1_up = upscale_2x_bilinear(b1, lw, lh);
        double s1 = measure_sobel_sharpness(b1_up, lw * 2, lh * 2, 0.96 * 255.0);
        double s2 = measure_sobel_sharpness(b2, lw * 2, lh * 2, 0.96 * 255.0);
        double ratio = (s1 > 0.0) ? (s2 / s1) : 0.0;
        if (ratio >= 1.70) {
            printf("CHECK HIDPI_2X_SOBEL_SHARPNESS: PASS (2x=%.1f up1x=%.1f ratio=%.2fx >= 1.70x)\n",
                   s2, s1, ratio);
        } else {
            printf("CHECK HIDPI_2X_SOBEL_SHARPNESS: FAIL (2x=%.1f up1x=%.1f ratio=%.2fx < 1.70x)\n",
                   s2, s1, ratio);
            fails++;
        }
        free(b1_up);
        CGContextRelease(c1); free(b1);
        CGContextRelease(c2); free(b2);
    }

    /* 5. Zero .notdef tofu boxes across ASCII + Box-Drawing + Mac Symbols + Color Emoji */
    {
        CTFontRef fmono  = create_family_font("Menlo", 13.0);
        CTFontRef fserif = create_family_font("Liberation Serif", 13.0);
        const char *samples[4] = {
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789",
            "\xE2\x8C\x98 \xE2\x8C\xA5 \xE2\x8C\x83 \xE2\x87\xA7 \xE2\x8C\xAB \xE2\x8F\x8E \xE2\x8E\x8B \xE2\x9C\x93 \xE2\x80\xA2 \xE2\x96\xB8", /* ⌘ ⌥ ⌃ ⇧ ⌫ ⏎ ⎋ ✓ • ▸ */
            "\xE2\x94\x8C\xE2\x94\x80\xE2\x94\xAC\xE2\x94\x90\xE2\x94\x82\xE2\x94\x94\xE2\x94\xB4\xE2\x94\x98", /* ┌─┬┐│└┴┘ */
            "\xF0\x9F\x8D\x8E \xF0\x9F\x94\xA5 \xE2\x9C\xA8 \xF0\x9F\x9A\x80" /* 🍎 🔥 ✨ 🚀 */
        };
        CTFontRef sfonts[4] = { f13, f13, fmono ? fmono : f13, f13 };
        int notdef_total = 0;
        int glyph_total = 0;
        for (int s = 0; s < 4; s++) {
            CTLineRef line = create_line_utf8(samples[s], sfonts[s], NULL);
            if (!line) { notdef_total++; continue; }
            CFArrayRef runs = CTLineGetGlyphRuns(line);
            CFIndex rc = runs ? CFArrayGetCount(runs) : 0;
            for (CFIndex r = 0; r < rc; r++) {
                CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, r);
                CFIndex gc = CTRunGetGlyphCount(run);
                CGGlyph *gl = (CGGlyph *)calloc((size_t)gc, sizeof(CGGlyph));
                CTRunGetGlyphs(run, CFRangeMake(0, gc), gl);
                for (CFIndex g = 0; g < gc; g++) {
                    glyph_total++;
                    if (gl[g] == 0) notdef_total++;
                }
                free(gl);
            }
            CFRelease(line);
        }
        int families_ok = (fmono != NULL && fserif != NULL);
        if (families_ok && notdef_total == 0 && glyph_total >= 80) {
            printf("CHECK ZERO_NOTDEF_GLYPHS: PASS (glyphs=%d notdef=%d mono=%d serif=%d)\n",
                   glyph_total, notdef_total, fmono != NULL, fserif != NULL);
        } else {
            printf("CHECK ZERO_NOTDEF_GLYPHS: FAIL (glyphs=%d notdef=%d mono=%d serif=%d)\n",
                   glyph_total, notdef_total, fmono != NULL, fserif != NULL);
            fails++;
        }
        if (fmono) CFRelease(fmono);
        if (fserif) CFRelease(fserif);
    }

    /* 6. Vertical Cap-Height Centering (<= 1.0px) & Zero Clipped Descenders at 1x and 2x */
    {
        int center_ok = 1;
        double err1x = 99.0, err2x = 99.0;
        int clip1x = 1, clip2x = 1;
        CGFloat capH = CTFontGetCapHeight(f13);
        for (int scale = 1; scale <= 2; scale++) {
            int lw = 240, lh = 32;
            int pw = lw * scale, ph = lh * scale;
            CGFloat baseline = ((CGFloat)lh - capH) * 0.5;

            /* Cap-height centering with uppercase "HHMM" */
            uint8_t *bcap = NULL;
            CGContextRef ccap = create_bgra_bitmap(pw, ph, &bcap);
            CGContextSetRGBFillColor(ccap, 1.0, 1.0, 1.0, 1.0);
            CGContextFillRect(ccap, CGRectMake(0, 0, pw, ph));
            CGContextScaleCTM(ccap, (CGFloat)scale, (CGFloat)scale);
            draw_text_utf8(ccap, 20.0, baseline, "HHMM", f13, 0.0, 0.0, 0.0, 1.0);
            int miny = ph, maxy = -1, ink = 0;
            measure_ink_density(bcap, pw, ph, 255.0, &miny, &maxy, &ink);
            double mid = 0.5 * (double)(miny + maxy);
            double target_mid = 0.5 * (double)(ph - 1);
            double err = fabs(mid - target_mid);
            if (scale == 1) err1x = err; else err2x = err;
            CGContextRelease(ccap); free(bcap);

            /* Descender non-clipping with "gjpqy" */
            uint8_t *bdesc = NULL;
            CGContextRef cdesc = create_bgra_bitmap(pw, ph, &bdesc);
            CGContextSetRGBFillColor(cdesc, 1.0, 1.0, 1.0, 1.0);
            CGContextFillRect(cdesc, CGRectMake(0, 0, pw, ph));
            CGContextScaleCTM(cdesc, (CGFloat)scale, (CGFloat)scale);
            draw_text_utf8(cdesc, 20.0, baseline, "gjpqy", f13, 0.0, 0.0, 0.0, 1.0);
            int dminy = ph, dmaxy = -1, dink = 0;
            measure_ink_density(bdesc, pw, ph, 255.0, &dminy, &dmaxy, &dink);
            int clipped = (dink == 0 || dminy <= 0 || dmaxy >= ph - 1);
            if (scale == 1) clip1x = clipped; else clip2x = clipped;
            CGContextRelease(cdesc); free(bdesc);

            if (err > 1.05 || clipped) center_ok = 0;
        }
        if (center_ok) {
            printf("CHECK CENTERING_AND_DESCENDERS: PASS (1x_err=%.2fpx 2x_err=%.2fpx clip1x=%d clip2x=%d)\n",
                   err1x, err2x, clip1x, clip2x);
        } else {
            printf("CHECK CENTERING_AND_DESCENDERS: FAIL (1x_err=%.2fpx 2x_err=%.2fpx clip1x=%d clip2x=%d)\n",
                   err1x, err2x, clip1x, clip2x);
            fails++;
        }
    }

    /* 7. Optical Kerning / Tracking (AV / To tighter than unkerned sum) */
    {
        CTFontRef f28 = create_system_font_with_weight(28.0, 0.40);
        CTLineRef lA  = create_line_utf8("A", f28, NULL);
        CTLineRef lV  = create_line_utf8("V", f28, NULL);
        CTLineRef lAV = create_line_utf8("AV", f28, NULL);
        CTLineRef lT  = create_line_utf8("T", f28, NULL);
        CTLineRef lo  = create_line_utf8("o", f28, NULL);
        CTLineRef lTo = create_line_utf8("To", f28, NULL);
        double wA = lA ? CTLineGetTypographicBounds(lA, NULL, NULL, NULL) : 0;
        double wV = lV ? CTLineGetTypographicBounds(lV, NULL, NULL, NULL) : 0;
        double wAV = lAV ? CTLineGetTypographicBounds(lAV, NULL, NULL, NULL) : 0;
        double wT = lT ? CTLineGetTypographicBounds(lT, NULL, NULL, NULL) : 0;
        double wo = lo ? CTLineGetTypographicBounds(lo, NULL, NULL, NULL) : 0;
        double wTo = lTo ? CTLineGetTypographicBounds(lTo, NULL, NULL, NULL) : 0;
        double kernAV = (wA + wV) - wAV;
        double kernTo = (wT + wo) - wTo;
        if (kernAV > 0.25 && kernTo > 0.15) {
            printf("CHECK OPTICAL_KERNING: PASS (AV_kern=-%.2fpt To_kern=-%.2fpt)\n", kernAV, kernTo);
        } else {
            printf("CHECK OPTICAL_KERNING: FAIL (AV_kern=-%.2fpt To_kern=-%.2fpt)\n", kernAV, kernTo);
            fails++;
        }
        if (lA) CFRelease(lA); if (lV) CFRelease(lV); if (lAV) CFRelease(lAV);
        if (lT) CFRelease(lT); if (lo) CFRelease(lo); if (lTo) CFRelease(lTo);
        if (f28) CFRelease(f28);
    }

    CFRelease(f13);
    printf("=== SELF_TEST SUMMARY: FAILS=%d %s ===\n", fails, fails == 0 ? "PASS" : "FAIL");
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

/* ------------------------------------------------------------------------- */
/* 2x Retina Typography Specimen Renderer (Side-by-Side Light + Dark)        */
/* ------------------------------------------------------------------------- */

static void draw_specimen_panel(CGContextRef ctx, CGFloat ox, CGFloat pw, CGFloat ph, int dark)
{
    /* Panel palette matching macOS Sequoia Light / Dark semantic tokens */
    CGFloat bgR = dark ? 0.110 : 0.961;
    CGFloat bgG = dark ? 0.114 : 0.961;
    CGFloat bgB = dark ? 0.125 : 0.969;

    CGFloat cardR = dark ? 0.157 : 1.000;
    CGFloat cardG = dark ? 0.161 : 1.000;
    CGFloat cardB = dark ? 0.176 : 1.000;

    CGFloat barR = dark ? 0.180 : 0.922;
    CGFloat barG = dark ? 0.184 : 0.925;
    CGFloat barB = dark ? 0.196 : 0.937;

    CGFloat fgR = dark ? 0.945 : 0.086;
    CGFloat fgG = dark ? 0.949 : 0.090;
    CGFloat fgB = dark ? 0.961 : 0.102;

    CGFloat secR = dark ? 0.635 : 0.400;
    CGFloat secG = dark ? 0.647 : 0.412;
    CGFloat secB = dark ? 0.678 : 0.439;

    CGFloat rimR = dark ? 1.0 : 0.0;
    CGFloat rimA = dark ? 0.12 : 0.10;

    /* Background */
    CGContextSetRGBFillColor(ctx, bgR, bgG, bgB, 1.0);
    CGContextFillRect(ctx, CGRectMake(ox, 0, pw, ph));

    /* Fonts */
    CTFontRef f_disp28   = create_system_font_with_weight(28.0, 0.40);
    CTFontRef f_hdr20    = create_system_font_with_weight(20.0, 0.30);
    CTFontRef f_sec15    = create_system_font_with_weight(15.0, 0.23);
    CTFontRef f_body13   = create_system_font_with_weight(13.0, 0.00);
    CTFontRef f_med13    = create_system_font_with_weight(13.0, 0.23);
    CTFontRef f_semi13   = create_system_font_with_weight(13.0, 0.30);
    CTFontRef f_bold13   = create_system_font_with_weight(13.0, 0.40);
    CTFontRef f_cap11    = create_system_font_with_weight(11.0, 0.00);
    CTFontRef f_cap11s   = create_system_font_with_weight(11.0, 0.30);
    CTFontRef f_mono11   = create_family_font("Menlo", 11.0);
    CTFontRef f_serif13  = create_family_font("Liberation Serif", 13.0);

    /* Top Menu Bar (22pt) -- CGContext origin is bottom-left! */
    CGFloat mbH = 22.0;
    CGFloat mbY = ph - mbH;
    CGContextSetRGBFillColor(ctx, barR, barG, barB, 1.0);
    CGContextFillRect(ctx, CGRectMake(ox, mbY, pw, mbH));
    CGContextSetRGBFillColor(ctx, rimR, rimR, rimR, rimA);
    CGContextFillRect(ctx, CGRectMake(ox, mbY, pw, 0.5));

    CGFloat mbCap = CTFontGetCapHeight(f_body13);
    CGFloat mbBase = mbY + (mbH - mbCap) * 0.5;
    draw_text_utf8(ctx, ox + 10.0, mbBase, "Finder", f_semi13, fgR, fgG, fgB, 1.0);
    draw_text_utf8(ctx, ox + 58.0, mbBase, "File   Edit   View   Go   Window", f_body13, fgR, fgG, fgB, 0.92);
    draw_text_utf8(ctx, ox + pw - 56.0, mbBase, dark ? "Dark 2x" : "Light 2x", f_cap11s, 0.04, 0.52, 1.0, 1.0);

    /* Simulated macOS Window Card */
    CGRect win = CGRectMake(ox + 8.0, 8.0, pw - 16.0, ph - mbH - 16.0);
    fill_rounded_rect(ctx, win, 10.0, cardR, cardG, cardB, 1.0);
    stroke_rounded_rect(ctx, win, 10.0, 0.75, rimR, rimR, rimR, rimA);

    /* Window Titlebar (24pt) */
    CGFloat tbH = 24.0;
    CGFloat tbY = win.origin.y + win.size.height - tbH;
    /* Traffic lights */
    CGFloat dotY = tbY + tbH * 0.5;
    CGFloat dotCols[3][3] = { { 1.0, 0.37, 0.34 }, { 1.0, 0.74, 0.18 }, { 0.16, 0.78, 0.25 } };
    for (int d = 0; d < 3; d++) {
        fill_rounded_rect(ctx, CGRectMake(win.origin.x + 10.0 + d * 14.0, dotY - 4.0, 8.0, 8.0),
                          4.0, dotCols[d][0], dotCols[d][1], dotCols[d][2], 1.0);
    }
    CGFloat tbBase = tbY + (tbH - CTFontGetCapHeight(f_semi13)) * 0.5;
    draw_text_utf8(ctx, win.origin.x + 60.0, tbBase,
                   dark ? "Typography — Dark Mode" : "Typography — Light Mode",
                   f_semi13, fgR, fgG, fgB, 1.0);
    CGContextSetRGBFillColor(ctx, rimR, rimR, rimR, rimA);
    CGContextFillRect(ctx, CGRectMake(win.origin.x, tbY, win.size.width, 0.5));

    /* Type Ramp & Kerning Section */
    CGFloat x = win.origin.x + 12.0;
    CGFloat y = tbY - 30.0;
    draw_text_utf8(ctx, x, y, "Display 28pt AV To", f_disp28, fgR, fgG, fgB, 1.0);

    y -= 24.0;
    draw_text_utf8(ctx, x, y, "20pt Semibold Header — fi fl", f_hdr20, fgR, fgG, fgB, 1.0);

    y -= 20.0;
    draw_text_utf8(ctx, x, y, "15pt Section Medium — Tracking", f_sec15, fgR, fgG, fgB, 1.0);

    y -= 18.0;
    draw_text_utf8(ctx, x, y, "13pt Body — Quick zephyrs blow, vexing Jim.", f_body13, fgR, fgG, fgB, 1.0);

    y -= 15.0;
    draw_text_utf8(ctx, x, y, "11pt Caption — Crisp 2x Retina legibility & stems", f_cap11, secR, secG, secB, 1.0);

    /* Weight Ladder Strip (400 / 500 / 600 / 700) -- cleanly spaced */
    y -= 24.0;
    CGRect wbox = CGRectMake(x - 2.0, y - 5.0, win.size.width - 20.0, 22.0);
    fill_rounded_rect(ctx, wbox, 6.0, bgR, bgG, bgB, 1.0);
    CTFontRef fw400 = create_system_font_with_weight(11.0, 0.00);
    CTFontRef fw500 = create_system_font_with_weight(11.0, 0.23);
    CTFontRef fw600 = create_system_font_with_weight(11.0, 0.30);
    CTFontRef fw700 = create_system_font_with_weight(11.0, 0.40);
    CGFloat wbase = wbox.origin.y + (wbox.size.height - CTFontGetCapHeight(fw400)) * 0.5;
    draw_text_utf8(ctx, wbox.origin.x + 8.0,   wbase, "400 Regular",  fw400, fgR, fgG, fgB, 1.0);
    draw_text_utf8(ctx, wbox.origin.x + 76.0,  wbase, "500 Medium",   fw500, fgR, fgG, fgB, 1.0);
    draw_text_utf8(ctx, wbox.origin.x + 146.0, wbase, "600 Semibold", fw600, fgR, fgG, fgB, 1.0);
    draw_text_utf8(ctx, wbox.origin.x + 225.0, wbase, "700 Bold",     fw700, fgR, fgG, fgB, 1.0);
    CFRelease(fw400); CFRelease(fw500); CFRelease(fw600); CFRelease(fw700);

    /* Sidebar + Descenders (g j p q y) & Serif / Symbols / Emoji */
    y -= 26.0;
    CGRect sideBox = CGRectMake(x - 2.0, y - 66.0, 112.0, 82.0);
    fill_rounded_rect(ctx, sideBox, 7.0, bgR, bgG, bgB, 1.0);
    fill_rounded_rect(ctx, CGRectMake(sideBox.origin.x + 4.0, sideBox.origin.y + 58.0,
                                      sideBox.size.width - 8.0, 20.0),
                      5.0, 0.04, 0.52, 1.0, dark ? 0.85 : 0.92);
    const char *sideItems[4] = { "Typography", "Packaging", "Quickly jump", "glyphs gjpqy" };
    for (int i = 0; i < 4; i++) {
        CGFloat rowY = sideBox.origin.y + 58.0 - i * 19.0;
        CGFloat rBase = rowY + (20.0 - CTFontGetCapHeight(f_body13)) * 0.5;
        if (i == 0)
            draw_text_utf8(ctx, sideBox.origin.x + 10.0, rBase, sideItems[i], f_med13, 1.0, 1.0, 1.0, 1.0);
        else
            draw_text_utf8(ctx, sideBox.origin.x + 10.0, rBase, sideItems[i], f_body13, fgR, fgG, fgB, 0.92);
    }

    /* Right column beside sidebar: Serif + Shortcuts + Color Emoji */
    CGFloat rx = sideBox.origin.x + sideBox.size.width + 10.0;
    draw_text_utf8(ctx, rx, sideBox.origin.y + 62.0, "Serif: Typography gjpqy", f_serif13 ? f_serif13 : f_body13, fgR, fgG, fgB, 1.0);
    draw_text_utf8(ctx, rx, sideBox.origin.y + 42.0,
                   "Keys: \xE2\x8C\x98 \xE2\x8C\xA5 \xE2\x8C\x83 \xE2\x87\xA7 \xE2\x8C\xAB \xE2\x8F\x8E \xE2\x8E\x8B",
                   f_body13, fgR, fgG, fgB, 1.0);
    draw_text_utf8(ctx, rx, sideBox.origin.y + 22.0,
                   "UI: \xE2\x9C\x93 Done  \xE2\x80\xA2 Active  \xE2\x96\xB8 Next",
                   f_cap11, secR, secG, secB, 1.0);
    draw_text_utf8(ctx, rx, sideBox.origin.y + 4.0,
                   "Emoji: \xF0\x9F\x8D\x8E \xF0\x9F\x94\xA5 \xE2\x9C\xA8 \xF0\x9F\x9A\x80",
                   f_body13, fgR, fgG, fgB, 1.0);

    /* Monospace Code Block with Box-Drawing Glyphs (exact 35-char aligned box) */
    CGRect codeBox = CGRectMake(x - 2.0, win.origin.y + 10.0, win.size.width - 20.0, 62.0);
    fill_rounded_rect(ctx, codeBox, 7.0,
                      dark ? 0.075 : 0.935, dark ? 0.080 : 0.940, dark ? 0.092 : 0.952, 1.0);
    stroke_rounded_rect(ctx, codeBox, 7.0, 0.5, rimR, rimR, rimR, rimA);
    CTFontRef fm = f_mono11 ? f_mono11 : f_cap11;
    draw_text_utf8(ctx, codeBox.origin.x + 8.0, codeBox.origin.y + 44.0,
                   "\xE2\x94\x8C\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80 CoreText 2x Retina \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x90",
                   fm, secR, secG, secB, 1.0);
    draw_text_utf8(ctx, codeBox.origin.x + 8.0, codeBox.origin.y + 28.0,
                   "\xE2\x94\x82 const char *s = \"gjpqy 0O 1lI\"; \xE2\x94\x82",
                   fm, fgR, fgG, fgB, 1.0);
    draw_text_utf8(ctx, codeBox.origin.x + 8.0, codeBox.origin.y + 12.0,
                   "\xE2\x94\x94\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80 gamma=linear  stem=dark \xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x80\xE2\x94\x98",
                   fm, secR, secG, secB, 1.0);

    CFRelease(f_disp28); CFRelease(f_hdr20); CFRelease(f_sec15);
    CFRelease(f_body13); CFRelease(f_med13); CFRelease(f_semi13);
    CFRelease(f_bold13); CFRelease(f_cap11); CFRelease(f_cap11s);
    if (f_mono11) CFRelease(f_mono11);
    if (f_serif13) CFRelease(f_serif13);
}

static int run_scene(const char *scene_mode, int hold_sec, const char *ready_file)
{
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    CGSConnectionID cid = 0;
    if (SLSNewConnection(0, &cid) != 0 || cid == 0) {
        fprintf(stderr, "FONT_DIFF_SCENE:FAIL SLSNewConnection\n");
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

    IOSurfaceRef surf = create_bgra_surface((int)dispW, (int)dispH);
    if (!surf) {
        fprintf(stderr, "FONT_DIFF_SCENE:FAIL create_bgra_surface\n");
        return 1;
    }

    if (IOSurfaceLock(surf, 0, NULL) != KERN_SUCCESS) {
        CFRelease(surf);
        fprintf(stderr, "FONT_DIFF_SCENE:FAIL IOSurfaceLock\n");
        return 1;
    }

    uint8_t *base = (uint8_t *)IOSurfaceGetBaseAddress(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        base, dispW, dispH, 8, bpr, cs,
        kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(cs);

    if (ctx) {
        /* Render at true 2x Retina backing scale factor (logical 640x400pt -> 1280x800px) */
        CGFloat logW = (CGFloat)dispW * 0.5;
        CGFloat logH = (CGFloat)dispH * 0.5;
        CGContextScaleCTM(ctx, 2.0, 2.0);
        CGContextSetAllowsAntialiasing(ctx, true);
        CGContextSetShouldAntialias(ctx, true);
        CGContextSetAllowsFontSmoothing(ctx, true);
        CGContextSetShouldSmoothFonts(ctx, true);
        CGContextSetFontSmoothingStyle(ctx, 16);

        if (strcmp(scene_mode, "light") == 0) {
            draw_specimen_panel(ctx, 0.0, logW, logH, 0);
        } else if (strcmp(scene_mode, "dark") == 0) {
            draw_specimen_panel(ctx, 0.0, logW, logH, 1);
        } else {
            /* Default: side-by-side Light (left) & Dark (right) at 2x Retina */
            CGFloat halfW = logW * 0.5;
            draw_specimen_panel(ctx, 0.0, halfW, logH, 0);
            draw_specimen_panel(ctx, halfW, halfW, logH, 1);
            /* Crisp 1px center divider */
            CGContextSetRGBFillColor(ctx, 0.5, 0.5, 0.55, 0.5);
            CGContextFillRect(ctx, CGRectMake(halfW - 0.5, 0, 1.0, logH));
        }
        CGContextFlush(ctx);
        CGContextRelease(ctx);
    }
    IOSurfaceUnlock(surf, 0, NULL);

    CGRect rect = CGRectMake(0, 0, (CGFloat)dispW, (CGFloat)dispH);
    CGSRegionRef rgn = NULL;
    if (SLSNewRegionWithRect(&rect, &rgn) != 0 || !rgn) {
        CFRelease(surf);
        return 1;
    }
    CGSWindowID wid = 0;
    if (SLSNewWindow(cid, 2, 0.0f, 0.0f, rgn, &wid) != 0 || wid == 0) {
        SLSReleaseRegion(rgn);
        CFRelease(surf);
        return 1;
    }
    SLSReleaseRegion(rgn);
    SLSSetWindowLevel(cid, wid, 25); /* Above menu bar / desktop for full-screen specimen */
    SLSSetWindowSurface(cid, wid, surf);
    SLSOrderWindow(cid, wid, 1, 0);

    unsigned int pw2 = 0, ph2 = 0;
    float sc2 = 1.0f;
    uint32_t pseq0 = 0, pseq1 = 0, dfr2 = 0;
    SLSGetDisplayProperties(0, &pw2, &ph2, &sc2, &pseq0, &dfr2);
    SLSFlushWindow(cid, wid, NULL, rect);
    for (int i = 0; i < 200; i++) {
        usleep(100000);
        if (SLSGetDisplayProperties(0, &pw2, &ph2, &sc2, &pseq1, &dfr2) == 0 && pseq1 > pseq0)
            break;
    }
    usleep(150000);

    if (ready_file && ready_file[0]) {
        FILE *f = fopen(ready_file, "w");
        if (f) {
            fprintf(f, "scene=%s disp=%ux%u\n", scene_mode, dispW, dispH);
            fclose(f);
        }
    }
    printf("FONT_DIFF_SCENE_READY:%s disp=%ux%u\n", scene_mode, dispW, dispH);
    fflush(stdout);

    int elapsed_ms = 0;
    while (!g_stop && (hold_sec <= 0 || elapsed_ms < hold_sec * 1000)) {
        usleep(50000);
        elapsed_ms += 50;
    }

    SLSReleaseWindow(cid, wid);
    CFRelease(surf);
    return 0;
}

int main(int argc, char **argv)
{
    int self_test = 0;
    const char *scene = NULL;
    int hold_sec = 30;
    const char *ready_file = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--self-test") == 0) {
            self_test = 1;
        } else if (strcmp(argv[i], "--scene") == 0 && i + 1 < argc) {
            scene = argv[++i];
        } else if (strcmp(argv[i], "--hold") == 0 && i + 1 < argc) {
            hold_sec = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--ready-file") == 0 && i + 1 < argc) {
            ready_file = argv[++i];
        }
    }

    if (self_test)
        return run_self_test();
    if (scene)
        return run_scene(scene, hold_sec, ready_file);

    fprintf(stderr, "usage: %s --self-test | --scene side-by-side|light|dark [--hold N] [--ready-file PATH]\n", argv[0]);
    return 2;
}
