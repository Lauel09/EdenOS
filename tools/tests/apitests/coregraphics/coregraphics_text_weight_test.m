/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: EdenOS Contributors
 * Contributor email: contributors@edenos.org
 * Year: 2026
 *
 * coregraphics_text_weight_test.m -- Text weight/contrast parity against
 * recorded macOS CoreGraphics/CoreText measurements (issue #126).
 *
 * Renders the shipped InterVariable.ttf through the public CoreGraphics/
 * CoreText drawing path with the same optical size and weight on host and
 * EdenOS (Onyx2D), then checks total ink, edge midtone, stem FWHM and line
 * width per pixel size, weight, polarity and font smoothing mode.
 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "text_weight_macos_ref.h"

static const char *kSample = "The quick brown fox jumps over the lazy dog. M";

/* Tolerances derived from the host measurements in text_weight_macos_ref.h
 * and tightened after the issue #173 smoothing refit:
 * ink: fitted smoothing leaves <=5.6% ink deviation on these rows; 7%.
 * width: CoreText/HarfBuzz advance rounding differs by <=0.2 px; 0.25 px.
 * FWHM: refitted stem darkening leaves <=0.25 px on these rows; 0.25 px.
 * edge: midtone coverage noise in a single 8-bit render is <=0.09; 0.10. */
#define INK_REL_TOL 0.07
#define WIDTH_ABS_TOL 0.25
#define FWHM_ABS_TOL 0.25
#define EDGE_ABS_TOL 0.10

static int g_fails = 0;

static CGFontRef load_font(const char *path, int *out_ok) {
    *out_ok = 0;
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fclose(f);
    CGDataProviderRef prov = CGDataProviderCreateWithFilename(path);
    if (!prov)
        return NULL;
    CGFontRef font = CGFontCreateWithDataProvider(prov);
    CGDataProviderRelease(prov);
    if (font)
        *out_ok = 1;
    return font;
}

static CTFontRef make_font(CGFontRef base, double wght, double opsz, int px) {
    CFStringRef keys[2] = {CFSTR("Weight"), CFSTR("Optical size")};
    CFNumberRef vals[2];
    vals[0] = CFNumberCreate(NULL, kCFNumberDoubleType, &wght);
    vals[1] = CFNumberCreate(NULL, kCFNumberDoubleType, &opsz);
    CFDictionaryRef vars =
        CFDictionaryCreate(NULL, (const void **)keys, (const void **)vals, 2,
                           &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFRelease(vals[0]);
    CFRelease(vals[1]);
    CFMutableDictionaryRef attrs = CFDictionaryCreateMutable(
        NULL, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(attrs, kCTFontVariationAttribute, vars);
    CFRelease(vars);
    CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes(attrs);
    CFRelease(attrs);
    CTFontRef baseFont = CTFontCreateWithGraphicsFont(base, (CGFloat)px, NULL, NULL);
    CTFontRef out = CTFontCreateCopyWithAttributes(baseFont, (CGFloat)px, NULL, desc);
    CFRelease(baseFont);
    CFRelease(desc);
    return out;
}

static CTLineRef make_line(CTFontRef font, CGColorRef color, const char *text) {
    CFStringRef str = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    const void *keys[2] = {kCTFontAttributeName, kCTForegroundColorAttributeName};
    const void *vals[2] = {font, color};
    CFDictionaryRef attrs = CFDictionaryCreate(NULL, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(NULL, str, attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CFRelease(as);
    CFRelease(attrs);
    CFRelease(str);
    return line;
}

static void fill_bg(CGContextRef ctx, int w, int h, int dark) {
    double bg = dark ? 0.0 : 1.0;
    CGContextSetRGBFillColor(ctx, bg, bg, bg, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, w, h));
}

static uint8_t *render_text(CGFontRef base, int wght, int px, int dark, int r, int g, int b,
                            int smooth, const char *text, int *out_w, int *out_h, int *out_bpr,
                            double *out_width) {
    double opsz = px < 14 ? 14.0 : (px > 32 ? 32.0 : (double)px);
    CTFontRef font = make_font(base, (double)wght, opsz, px);
    if (!font)
        return NULL;
    CGFloat comps[4] = {r / 255.0, g / 255.0, b / 255.0, 1.0};
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGColorRef fgc = CGColorCreate(cs, comps);
    CTLineRef line = make_line(font, fgc, text);
    if (!line) {
        CGColorRelease(fgc);
        CGColorSpaceRelease(cs);
        CFRelease(font);
        return NULL;
    }
    CGFloat asc = 0, desc = 0, lead = 0;
    double width = (double)CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    int margin = 20;
    int W = (int)ceil(width) + margin * 2 + 8;
    int H = (int)ceil(asc + desc) + margin * 2 + 8;
    size_t bpr = (size_t)W * 4;
    uint8_t *buf = (uint8_t *)calloc((size_t)H, bpr);
    if (!buf) {
        CFRelease(line);
        CGColorRelease(fgc);
        CGColorSpaceRelease(cs);
        CFRelease(font);
        return NULL;
    }
    CGContextRef ctx = CGBitmapContextCreate(
        buf, (size_t)W, (size_t)H, 8, bpr, cs,
        (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big));
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, smooth ? true : false);
    fill_bg(ctx, W, H, dark);
    CGContextSetRGBFillColor(ctx, comps[0], comps[1], comps[2], 1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
    CGContextSetTextPosition(ctx, (CGFloat)margin, (CGFloat)margin + desc + 2.0);
    CTLineDraw(line, ctx);
    CGContextRelease(ctx);
    CFRelease(line);
    CGColorRelease(fgc);
    CGColorSpaceRelease(cs);
    CFRelease(font);
    *out_w = W;
    *out_h = H;
    *out_bpr = (int)bpr;
    if (out_width)
        *out_width = width;
    return buf;
}

static void measure_ink_edge(const uint8_t *buf, int w, int h, int dark, double *out_ink,
                             double *out_edge) {
    double ink = 0.0, mid = 0.0;
    int mid_n = 0;
    for (int i = 0; i < w * h; i++) {
        const uint8_t *p = buf + (size_t)i * 4;
        double l = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
        double cov = dark ? l : (1.0 - l);
        ink += cov;
        if (cov > 0.25 && cov < 0.75) {
            mid += cov;
            mid_n++;
        }
    }
    *out_ink = ink;
    *out_edge = mid_n ? mid / mid_n : 0.0;
}

static double measure_fwhm(CGFontRef base, int wght, int px, int dark, int r, int g, int b,
                           int smooth) {
    int W = 0, H = 0, bpr = 0;
    uint8_t *buf =
        render_text(base, wght, px, dark, r, g, b, smooth, "HHHHHHHHHH", &W, &H, &bpr, NULL);
    if (!buf)
        return 0.0;
    int yMin = H, yMax = -1;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const uint8_t *p = buf + (size_t)y * (size_t)bpr + (size_t)x * 4;
            double l = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
            double cov = dark ? l : (1.0 - l);
            if (cov > 0.15) {
                if (y < yMin)
                    yMin = y;
                if (y > yMax)
                    yMax = y;
            }
        }
    }
    double fwhm = 0.0;
    if (yMax > yMin + 4) {
        int gh = yMax - yMin + 1;
        int r1a = yMin + (int)floor(gh * 0.20), r1b = yMin + (int)floor(gh * 0.34);
        int r2a = yMin + (int)floor(gh * 0.66), r2b = yMin + (int)floor(gh * 0.80);
        double *prof = (double *)calloc((size_t)W, sizeof(double));
        int rows = 0;
        for (int y = yMin; y <= yMax; y++) {
            if (!((y >= r1a && y <= r1b) || (y >= r2a && y <= r2b)))
                continue;
            for (int x = 0; x < W; x++) {
                const uint8_t *p = buf + (size_t)y * (size_t)bpr + (size_t)x * 4;
                double l = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
                prof[x] += dark ? l : (1.0 - l);
            }
            rows++;
        }
        if (rows > 0) {
            for (int x = 0; x < W; x++)
                prof[x] /= rows;
            double maxV = 0.0;
            for (int x = 0; x < W; x++)
                if (prof[x] > maxV)
                    maxV = prof[x];
            double half = maxV * 0.5;
            int in = 0, stems = 0;
            double start = 0.0, sum = 0.0;
            for (int x = 0; x < W; x++) {
                double v = prof[x];
                if (!in && v >= half) {
                    if (x > 0) {
                        double pv = prof[x - 1];
                        start = (pv >= half) ? x : (x - 1 + (half - pv) / (v - pv));
                    } else
                        start = x;
                    in = 1;
                } else if (in && v < half) {
                    double pv = prof[x - 1];
                    double end = x - 1 + (pv - half) / (pv - v);
                    double wid = end - start;
                    if (wid > 0.15 && wid < 20.0) {
                        sum += wid;
                        stems++;
                    }
                    in = 0;
                }
            }
            if (stems > 0)
                fwhm = sum / stems;
        }
        free(prof);
    }
    free(buf);
    return fwhm;
}

/* Hex Fiend large-file regression: CTFontCreateForString returns a KTFont
 * toll-free NSFont bridge; -set and -setInContext: must exist so apps do not
 * abort with NSInvalidArgumentException. */
@interface NSObject (EdenKTFontSetProbe)
- (void)set;
- (void)setInContext:(id)context;
@end

static void check_kfont_set_fallback(void) {
    @autoreleasepool {
        int ok = 0;
        int hasSelectors = 0;
        CTFontRef base = CTFontCreateWithName(CFSTR(".AppleSystemUIFontMonospaced"), 12.0, NULL);
        const UniChar chars[1] = {0x2603};
        CFStringRef string = CFStringCreateWithCharacters(kCFAllocatorDefault, chars, 1);
        if (base != NULL && string != NULL) {
            CTFontRef fallback = CTFontCreateForString(base, string, CFRangeMake(0, 1));
            if (fallback != NULL) {
                id obj = (id)fallback;
                hasSelectors = [obj respondsToSelector:@selector(set)] &&
                               [obj respondsToSelector:@selector(setInContext:)];
                if (hasSelectors) {
#if defined(EDENOS_GUEST)
                    @try {
                        [obj set];
                        [obj setInContext:nil];
                        ok = 1;
                    } @catch (NSException *exception) {
                        (void)exception;
                        ok = 0;
                    }
#else
                    ok = 1;
#endif
                }
                CFRelease(fallback);
            }
        }
        if (string != NULL) {
            CFRelease(string);
        }
        if (base != NULL) {
            CFRelease(base);
        }
        printf("CHECK kfont_set_fallback: %s (selectors=%d)\n", ok ? "PASS" : "FAIL", hasSelectors);
        if (!ok) {
            g_fails++;
        }
    }
}

int main(int argc, char **argv) {
    const char *font_path = argc > 1 ? argv[1] : "/System/Library/Fonts/InterVariable.ttf";
    int ok = 0;
    check_kfont_set_fallback();
    CGFontRef base = load_font(font_path, &ok);
    if (!base) {
        fprintf(stderr, "FAIL: cannot load Inter font at %s\n", font_path);
        printf("PROBE_DONE FAILS=1\n");
        return 1;
    }
    int ink_fail = 0, edge_fail = 0, fwhm_fail = 0, width_fail = 0;
    printf("TEXT_WEIGHT_TEST font=%s rows=%d tolerances ink=%.2f%% width=%.2fpx fwhm=%.2fpx "
           "edge=%.2f\n",
           font_path, kTWRefCount, INK_REL_TOL * 100.0, WIDTH_ABS_TOL, FWHM_ABS_TOL, EDGE_ABS_TOL);
    for (int i = 0; i < kTWRefCount; i++) {
        const TWRefRow *r = &kTWRefRows[i];
        int wght = r->bold ? 700 : 400;
        int W = 0, H = 0, bpr = 0;
        double width = 0.0, ink = 0.0, edge = 0.0;
        uint8_t *buf = render_text(base, wght, r->px, r->dark, r->r, r->g, r->b, r->smooth, kSample,
                                   &W, &H, &bpr, &width);
        if (!buf) {
            printf("CHECK tw_%d_%s_%s_%s: FAIL render\n", r->px, r->bold ? "bold" : "regular",
                   r->fg, r->smooth ? "on" : "off");
            g_fails++;
            continue;
        }
        measure_ink_edge(buf, W, H, r->dark, &ink, &edge);
        free(buf);
        double fwhm = measure_fwhm(base, wght, r->px, r->dark, r->r, r->g, r->b, r->smooth);
        double ink_rel = fabs(ink - r->ink) / r->ink;
        double edge_abs = fabs(edge - r->edge);
        double fwhm_abs = fabs(fwhm - r->fwhm);
        double width_abs = fabs(width - r->width);
        int ink_ok = ink_rel <= INK_REL_TOL;
        int edge_ok = edge_abs <= EDGE_ABS_TOL;
        int fwhm_ok = fwhm_abs <= FWHM_ABS_TOL;
        int width_ok = width_abs <= WIDTH_ABS_TOL;
        if (!ink_ok)
            ink_fail++;
        if (!edge_ok)
            edge_fail++;
        if (!fwhm_ok)
            fwhm_fail++;
        if (!width_ok)
            width_fail++;
        if (!(ink_ok && edge_ok && fwhm_ok && width_ok))
            g_fails++;
        printf("CHECK tw_%d_%s_%s_%s: %s ink=%.1f mac=%.1f rel=%+.2f%% edge=%.3f mac=%.3f "
               "fwhm=%.3f mac=%.3f width=%.2f mac=%.2f\n",
               r->px, r->bold ? "bold" : "regular", r->fg, r->smooth ? "on" : "off",
               (ink_ok && edge_ok && fwhm_ok && width_ok) ? "PASS" : "FAIL", ink, r->ink,
               (ink / r->ink - 1.0) * 100.0, edge, r->edge, fwhm, r->fwhm, width, r->width);
    }
    CGFontRelease(base);
    printf("TEXT_WEIGHT_SUMMARY ink_fail=%d edge_fail=%d fwhm_fail=%d width_fail=%d FAILS=%d\n",
           ink_fail, edge_fail, fwhm_fail, width_fail, g_fails);
    printf("PROBE_DONE FAILS=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
