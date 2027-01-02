// SPDX-License-Identifier: MPL-2.0
// HB-P8-font1-onyx2d-probe.m -- P8-FONT-1 dual-arch Onyx2D + CoreGraphics
// glyph rasterizer, 4-way cache, anisotropic stem darkening, and dual-polarity
// opaque + frosted-glass blitter verification probe.
//
// Compiles cleanly on both host macOS (reference baseline) and EdenOS
// (arm64 + amd64, zero AppKit dependency).

#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__EDENOS__) || defined(__RAVYNOS__)
typedef unsigned long uLong;
typedef unsigned long uLongf;
typedef unsigned int  uInt;
#define Z_OK 0
extern uLong compressBound(uLong sourceLen);
extern int   compress2(uint8_t *dest, uLongf *destLen, const uint8_t *source, uLong sourceLen, int level);
extern uLong crc32(uLong crc, const uint8_t *buf, uInt len);
#else
#include <zlib.h>
#endif

#if defined(__EDENOS__) || defined(__RAVYNOS__)
extern uint64_t O2FontFreeTypeUniqueID(void *font);
extern uint32_t O2FontFreeTypeVariationHash(void *font);
extern size_t   O2GlyphCacheCurrentBytes(void);
extern void     CGContextSetFontSmoothingBackgroundColor(CGContextRef ctx, CGColorRef color);
extern void     CGContextSetFontSmoothingStyle(CGContextRef ctx, int style);
#endif

static int gFails = 0;

static void report_check(const char *name, int ok, const char *detail) {
    printf("CHECK %s: %s (%s)\n", name, ok ? "PASS" : "FAIL", detail);
    if (!ok) gFails++;
}

static const char *find_inter_variable_path(void) {
    const char *candidates[] = {
        "/System/Library/Fonts/InterVariable.ttf",
        "/Users/ariya/eden-os/EdenOS/SystemLibrary/Fonts/TTF/InterVariable.ttf",
        "/Users/ariya/eden-os/build/sysroot-arm64/System/Library/Fonts/InterVariable.ttf",
        NULL
    };
    for (int i = 0; candidates[i]; i++) {
        FILE *f = fopen(candidates[i], "rb");
        if (f) {
            fclose(f);
            return candidates[i];
        }
    }
    return NULL;
}

static CGFontRef load_cgfont_from_path(const char *path) {
    CGDataProviderRef prov = CGDataProviderCreateWithFilename(path);
    if (!prov) return NULL;
    CGFontRef font = CGFontCreateWithDataProvider(prov);
    CGDataProviderRelease(prov);
    return font;
}

static void ascii_to_glyphs_and_positions(CGFontRef cgFont, CTFontRef ctFont,
                                          const char *text, CGFloat ptSize,
                                          CGFloat startX, CGFloat baselineY,
                                          CGGlyph *outGlyphs, CGPoint *outPositions,
                                          size_t *outCount) {
    size_t len = strlen(text);
    UniChar *uchars = (UniChar *)calloc(len, sizeof(UniChar));
    for (size_t i = 0; i < len; i++) uchars[i] = (UniChar)(unsigned char)text[i];

    CTFontGetGlyphsForCharacters(ctFont, uchars, outGlyphs, (CFIndex)len);
    int *advUnits = (int *)calloc(len, sizeof(int));
    CGFontGetGlyphAdvances(cgFont, outGlyphs, len, advUnits);
    int upem = CGFontGetUnitsPerEm(cgFont);
    if (upem <= 0) upem = 2048;

    CGFloat x = startX;
    for (size_t i = 0; i < len; i++) {
        outPositions[i] = CGPointMake(x, baselineY);
        x += ((CGFloat)advUnits[i] / (CGFloat)upem) * ptSize;
    }
    *outCount = len;
    free(advUnits);
    free(uchars);
}

static CGContextRef create_rgba_bitmap(int pxW, int pxH, uint8_t **outBuf) {
    uint8_t *buf = (uint8_t *)calloc((size_t)pxW * (size_t)pxH * 4u, 1);
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        buf, (size_t)pxW, (size_t)pxH, 8, (size_t)pxW * 4u, cs,
        (CGBitmapInfo)(kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big));
    CGColorSpaceRelease(cs);
    *outBuf = buf;
    return ctx;
}

static void fill_solid_rgba(uint8_t *buf, int pxW, int pxH,
                            uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    size_t n = (size_t)pxW * (size_t)pxH;
    for (size_t i = 0; i < n; i++) {
        buf[i*4 + 0] = r;
        buf[i*4 + 1] = g;
        buf[i*4 + 2] = b;
        buf[i*4 + 3] = a;
    }
}

/* Composite premultiplied RGBA src over opaque backdrop (bgR, bgG, bgB) using
   exact SkyLightServer / CARenderServerCore premultiplied sRGB SrcOver. */
static void composite_premul_over_bg(uint8_t *buf, int pxW, int pxH,
                                     uint8_t bgR, uint8_t bgG, uint8_t bgB) {
    size_t n = (size_t)pxW * (size_t)pxH;
    for (size_t i = 0; i < n; i++) {
        uint32_t sr = buf[i*4 + 0];
        uint32_t sg = buf[i*4 + 1];
        uint32_t sb = buf[i*4 + 2];
        uint32_t sa = buf[i*4 + 3];
        uint32_t inv = 255u - sa;
        uint32_t outR = sr + (bgR * inv + 127u) / 255u;
        uint32_t outG = sg + (bgG * inv + 127u) / 255u;
        uint32_t outB = sb + (bgB * inv + 127u) / 255u;
        if (outR > 255u) outR = 255u;
        if (outG > 255u) outG = 255u;
        if (outB > 255u) outB = 255u;
        buf[i*4 + 0] = (uint8_t)outR;
        buf[i*4 + 1] = (uint8_t)outG;
        buf[i*4 + 2] = (uint8_t)outB;
        buf[i*4 + 3] = 255u;
    }
}

static void set_smoothing_bg_if_available(CGContextRef ctx, CGFloat r, CGFloat g, CGFloat b) {
    typedef void (*SetBgFn)(CGContextRef, CGColorRef);
    static SetBgFn fn = NULL;
    static int resolved = 0;
    if (!resolved) {
        fn = (SetBgFn)dlsym(RTLD_DEFAULT, "CGContextSetFontSmoothingBackgroundColor");
        resolved = 1;
    }
    if (fn) {
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGFloat comps[4] = { r, g, b, 1.0 };
        CGColorRef c = CGColorCreate(cs, comps);
        fn(ctx, c);
        CGColorRelease(c);
        CGColorSpaceRelease(cs);
    }
}

static void set_smoothing_style_if_available(CGContextRef ctx, int style) {
    typedef void (*SetStyleFn)(CGContextRef, int);
    static SetStyleFn fn = NULL;
    static int resolved = 0;
    if (!resolved) {
        fn = (SetStyleFn)dlsym(RTLD_DEFAULT, "CGContextSetFontSmoothingStyle");
        resolved = 1;
    }
    if (fn) fn(ctx, style);
}

/* Measure average FWHM stem width (in device pixels) of vertical stems in an
   "HHHHHHHHHH" render. Finds ink bounding box vertically, samples rows strictly
   in the upper stem band [22%..36%] and lower stem band [64%..78%] (avoiding the
   horizontal crossbar), averages across those rows, and measures FWHM of every
   detected vertical stem peak with linear subpixel crossing interpolation. */
static double measure_H_fwhm(const uint8_t *rgba, int pxW, int pxH,
                             uint8_t bgR, uint8_t bgG, uint8_t bgB,
                             int *outStemCount) {
    double bgL = 0.2126 * bgR + 0.7152 * bgG + 0.0722 * bgB;
    int yMin = pxH, yMax = -1;
    for (int y = 0; y < pxH; y++) {
        for (int x = 0; x < pxW; x++) {
            const uint8_t *p = rgba + ((size_t)y * pxW + x) * 4u;
            double l = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            if (fabs(l - bgL) > 25.0) {
                if (y < yMin) yMin = y;
                if (y > yMax) yMax = y;
            }
        }
    }
    if (yMax <= yMin + 4) {
        if (outStemCount) *outStemCount = 0;
        return 0.0;
    }

    int gh = yMax - yMin + 1;
    int r1a = yMin + (int)floor(gh * 0.20);
    int r1b = yMin + (int)floor(gh * 0.34);
    int r2a = yMin + (int)floor(gh * 0.66);
    int r2b = yMin + (int)floor(gh * 0.80);

    double *prof = (double *)calloc((size_t)pxW, sizeof(double));
    int rowCount = 0;
    for (int y = yMin; y <= yMax; y++) {
        if (!((y >= r1a && y <= r1b) || (y >= r2a && y <= r2b))) continue;
        for (int x = 0; x < pxW; x++) {
            const uint8_t *p = rgba + ((size_t)y * pxW + x) * 4u;
            double l = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            prof[x] += fabs(l - bgL);
        }
        rowCount++;
    }
    if (rowCount == 0) {
        free(prof);
        if (outStemCount) *outStemCount = 0;
        return 0.0;
    }
    double maxVal = 0.0;
    for (int x = 0; x < pxW; x++) {
        prof[x] /= (double)rowCount;
        if (prof[x] > maxVal) maxVal = prof[x];
    }
    if (maxVal < 30.0) {
        free(prof);
        if (outStemCount) *outStemCount = 0;
        return 0.0;
    }

    double halfMax = maxVal * 0.5;
    double sumW = 0.0;
    int stems = 0;
    int x = 1;
    while (x < pxW - 1) {
        if (prof[x] >= halfMax && prof[x - 1] < halfMax) {
            double denomL = prof[x] - prof[x - 1];
            double xL = (denomL > 1e-6) ? ((x - 1) + (halfMax - prof[x - 1]) / denomL) : (double)x;
            int xr = x;
            while (xr < pxW - 1 && prof[xr] >= halfMax) xr++;
            double denomR = prof[xr - 1] - prof[xr];
            double xR = (denomR > 1e-6) ? ((xr - 1) + (prof[xr - 1] - halfMax) / denomR) : (double)xr;
            double w = xR - xL;
            if (w > 0.5 && w < 20.0) {
                sumW += w;
                stems++;
            }
            x = xr;
        } else {
            x++;
        }
    }
    free(prof);
    if (outStemCount) *outStemCount = stems;
    return (stems > 0) ? (sumW / (double)stems) : 0.0;
}

static double render_and_measure_H(CGFontRef cgFont, CTFontRef ctFont,
                                   CGFloat ptSize, int isDark, int isGlass,
                                   int *outStems) {
    int pxW = 480, pxH = 96;
    uint8_t *buf = NULL;
    CGContextRef ctx = create_rgba_bitmap(pxW, pxH, &buf);
    uint8_t bgR = isDark ? 0x1C : 0xF5;
    uint8_t bgG = isDark ? 0x1C : 0xF5;
    uint8_t bgB = isDark ? 0x1E : 0xF7;
    CGFloat fgR = isDark ? (0xF5 / 255.0) : (0x1D / 255.0);
    CGFloat fgG = isDark ? (0xF5 / 255.0) : (0x1D / 255.0);
    CGFloat fgB = isDark ? (0xF7 / 255.0) : (0x1F / 255.0);

    if (!isGlass) {
        fill_solid_rgba(buf, pxW, pxH, bgR, bgG, bgB, 255);
    } else {
        memset(buf, 0, (size_t)pxW * (size_t)pxH * 4u);
        set_smoothing_bg_if_available(ctx, bgR / 255.0, bgG / 255.0, bgB / 255.0);
    }

    CGContextScaleCTM(ctx, 2.0, 2.0);
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, true);
    set_smoothing_style_if_available(ctx, 2);
    CGContextSetAllowsFontSubpixelPositioning(ctx, true);
    CGContextSetShouldSubpixelPositionFonts(ctx, true);
    CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, ptSize);
    CGContextSetRGBFillColor(ctx, fgR, fgG, fgB, 1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);

    CGGlyph glyphs[32];
    CGPoint positions[32];
    size_t count = 0;
    ascii_to_glyphs_and_positions(cgFont, ctFont, "HHHHHHHHHH", ptSize, 12.0, 12.0,
                                  glyphs, positions, &count);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);

    if (isGlass) {
        composite_premul_over_bg(buf, pxW, pxH, bgR, bgG, bgB);
    }

    double fwhm = measure_H_fwhm(buf, pxW, pxH, bgR, bgG, bgB, outStems);
    CGContextRelease(ctx);
    free(buf);
    return fwhm;
}

/* Check 2: Fractional 1/4-px subpixel spacing on "iiiiiiiiiiiiiiii" at 13pt @ 2x. */
static void run_subpixel_spacing_check(CGFontRef cgFont, CTFontRef ctFont) {
    int pxW = 360, pxH = 72;
    uint8_t *buf = NULL;
    CGContextRef ctx = create_rgba_bitmap(pxW, pxH, &buf);
    fill_solid_rgba(buf, pxW, pxH, 0xF5, 0xF5, 0xF7, 255);

    CGContextScaleCTM(ctx, 2.0, 2.0);
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, true);
    set_smoothing_style_if_available(ctx, 2);
    CGContextSetAllowsFontSubpixelPositioning(ctx, true);
    CGContextSetShouldSubpixelPositionFonts(ctx, true);
    CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, 13.0);
    CGContextSetRGBFillColor(ctx, 0x1D / 255.0, 0x1D / 255.0, 0x1F / 255.0, 1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);

    CGGlyph glyphs[32];
    CGPoint positions[32];
    size_t count = 0;
    ascii_to_glyphs_and_positions(cgFont, ctFont, "iiiiiiiiiiiiiiii", 13.0, 16.0, 10.0,
                                  glyphs, positions, &count);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);

    /* Find vertical ink range, sample lower stem band [55%..85%] of glyph height (below the dot). */
    double bgL = 0.2126 * 0xF5 + 0.7152 * 0xF5 + 0.0722 * 0xF7;
    int yMin = pxH, yMax = -1;
    for (int y = 0; y < pxH; y++) {
        for (int x = 0; x < pxW; x++) {
            const uint8_t *p = buf + ((size_t)y * pxW + x) * 4u;
            double l = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            if (fabs(l - bgL) > 25.0) {
                if (y < yMin) yMin = y;
                if (y > yMax) yMax = y;
            }
        }
    }
    int gh = yMax - yMin + 1;
    int rA = yMin + (int)floor(gh * 0.55);
    int rB = yMin + (int)floor(gh * 0.85);

    double *prof = (double *)calloc((size_t)pxW, sizeof(double));
    for (int y = rA; y <= rB; y++) {
        for (int x = 0; x < pxW; x++) {
            const uint8_t *p = buf + ((size_t)y * pxW + x) * 4u;
            double l = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            prof[x] += fabs(l - bgL);
        }
    }
    double maxVal = 0.0;
    for (int x = 0; x < pxW; x++) {
        if (prof[x] > maxVal) maxVal = prof[x];
    }

    double centroids[32];
    int nBlobs = 0;
    double thresh = maxVal * 0.15;
    int x = 0;
    while (x < pxW && nBlobs < 32) {
        if (prof[x] > thresh) {
            double num = 0.0, den = 0.0;
            while (x < pxW && prof[x] > thresh) {
                num += (double)x * prof[x];
                den += prof[x];
                x++;
            }
            if (den > 0.0) centroids[nBlobs++] = num / den;
        } else {
            x++;
        }
    }

    double meanGap = 0.0, maxDev = 999.0;
    if (nBlobs == 16) {
        double gaps[15];
        double sum = 0.0;
        for (int i = 0; i < 15; i++) {
            gaps[i] = centroids[i + 1] - centroids[i];
            sum += gaps[i];
        }
        meanGap = sum / 15.0;
        maxDev = 0.0;
        for (int i = 0; i < 15; i++) {
            double d = fabs(gaps[i] - meanGap);
            if (d > maxDev) maxDev = d;
        }
    }
    char detail[160];
    snprintf(detail, sizeof(detail), "blobs=%d mean_gap=%.4fpx max_dev=%.4fpx (limit <=0.20px)",
             nBlobs, meanGap, maxDev);
    printf("  SUBPIXEL_SPACING_13PT_2X blobs=%d mean=%.4f max_dev=%.4f\n", nBlobs, meanGap, maxDev);
    report_check("SUBPIXEL_SPACING_13PT_2X", nBlobs == 16 && maxDev <= 0.20, detail);

    free(prof);
    CGContextRelease(ctx);
    free(buf);
}

/* Check 3: Concurrent CGFontCreateCopyWithVariations cache isolation & <= 32 MiB cap. */
typedef struct {
    CGFontRef font;
    CTFontRef ctFont;
    int       tid;
} VarThreadArg;

static void *var_worker(void *arg) {
    VarThreadArg *a = (VarThreadArg *)arg;
    int pxW = 240, pxH = 64;
    uint8_t *buf = NULL;
    CGContextRef ctx = create_rgba_bitmap(pxW, pxH, &buf);
    CGContextScaleCTM(ctx, 2.0, 2.0);
    CGContextSetFont(ctx, a->font);
    CGContextSetRGBFillColor(ctx, 0.1, 0.1, 0.1, 1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);

    const char *sample = "HHHminimum123";
    for (int iter = 0; iter < 60; iter++) {
        CGFloat sz = 11.0 + (CGFloat)(iter % 14);
        CGContextSetFontSize(ctx, sz);
        CGGlyph glyphs[32];
        CGPoint positions[32];
        size_t count = 0;
        ascii_to_glyphs_and_positions(a->font, a->ctFont, sample, sz, 4.0, 8.0,
                                      glyphs, positions, &count);
        CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);
    }
    CGContextRelease(ctx);
    free(buf);
    return NULL;
}

static void run_variation_cache_check(CGFontRef baseFont) {
    CFStringRef wghtKey = CFSTR("Weight");
    double v300 = 300.0, v700 = 700.0;
    CFNumberRef n300 = CFNumberCreate(NULL, kCFNumberDoubleType, &v300);
    CFNumberRef n700 = CFNumberCreate(NULL, kCFNumberDoubleType, &v700);
    CFDictionaryRef d300 = CFDictionaryCreate(NULL, (const void **)&wghtKey, (const void **)&n300, 1,
                                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionaryRef d700 = CFDictionaryCreate(NULL, (const void **)&wghtKey, (const void **)&n700, 1,
                                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CGFontRef f300 = CGFontCreateCopyWithVariations(baseFont, d300);
    CGFontRef f700 = CGFontCreateCopyWithVariations(baseFont, d700);
    CFRelease(n300); CFRelease(n700); CFRelease(d300); CFRelease(d700);

    CTFontRef ct300 = CTFontCreateWithGraphicsFont(f300, 13.0, NULL, NULL);
    CTFontRef ct700 = CTFontCreateWithGraphicsFont(f700, 13.0, NULL, NULL);

    /* Concurrent rendering stress */
    pthread_t th[4];
    VarThreadArg args[4] = {
        { f300, ct300, 0 }, { f700, ct700, 1 },
        { f300, ct300, 2 }, { f700, ct700, 3 }
    };
    for (int i = 0; i < 4; i++) pthread_create(&th[i], NULL, var_worker, &args[i]);
    for (int i = 0; i < 4; i++) pthread_join(th[i], NULL);

    int stems300 = 0, stems700 = 0;
    double fwhm300 = render_and_measure_H(f300, ct300, 13.0, 0, 0, &stems300);
    double fwhm700 = render_and_measure_H(f700, ct700, 13.0, 0, 0, &stems700);

    int idsOk = 1;
    size_t cacheBytes = 0;
    uint64_t id300 = 0, id700 = 0;
    uint32_t h300 = 0, h700 = 0;
#if defined(__EDENOS__) || defined(__RAVYNOS__)
    id300 = O2FontFreeTypeUniqueID((void *)f300);
    id700 = O2FontFreeTypeUniqueID((void *)f700);
    h300  = O2FontFreeTypeVariationHash((void *)f300);
    h700  = O2FontFreeTypeVariationHash((void *)f700);
    idsOk = (id300 != 0 && id700 != 0 && id300 != id700 && h300 != h700);
    cacheBytes = O2GlyphCacheCurrentBytes();
#endif
    int capOk = (cacheBytes <= 32u * 1024u * 1024u);
    int weightOk = (stems300 >= 16 && stems700 >= 16 && fwhm700 > fwhm300 + 0.50);

    char detail[220];
    snprintf(detail, sizeof(detail),
             "fwhm300=%.3fpx fwhm700=%.3fpx id=(%llu,%llu) hash=(0x%x,0x%x) cacheBytes=%zu",
             fwhm300, fwhm700, (unsigned long long)id300, (unsigned long long)id700,
             h300, h700, cacheBytes);
    printf("  VARIATION_CACHE %s\n", detail);
    report_check("VARIATION_CACHE_ISOLATION", idsOk && weightOk && capOk, detail);

    CFRelease(ct300); CFRelease(ct700);
    CGFontRelease(f300); CGFontRelease(f700);
}

/* Check 4: Batched CGContextShowGlyphsAtPositions non-zero y offset + ABI exports. */
static void run_batched_positions_and_abi_check(CGFontRef cgFont, CTFontRef ctFont) {
    int pxW = 240, pxH = 160;
    uint8_t *buf = NULL;
    CGContextRef ctx = create_rgba_bitmap(pxW, pxH, &buf);
    fill_solid_rgba(buf, pxW, pxH, 0xFF, 0xFF, 0xFF, 255);

    CGContextScaleCTM(ctx, 2.0, 2.0);
    CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, 14.0);
    CGContextSetRGBFillColor(ctx, 0.0, 0.0, 0.0, 1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);

    UniChar ch[2] = { 'H', 'H' };
    CGGlyph glyphs[2] = { 0, 0 };
    CTFontGetGlyphsForCharacters(ctFont, ch, glyphs, 2);
    CGPoint positions[2] = { CGPointMake(16.0, 18.0), CGPointMake(64.0, 34.0) }; /* dy = +16pt = 32px @ 2x */
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, 2);

    /* Measure vertical centroid in left half [0..119] vs right half [120..239]. */
    double cyL = 0.0, wL = 0.0, cyR = 0.0, wR = 0.0;
    for (int y = 0; y < pxH; y++) {
        for (int x = 0; x < pxW; x++) {
            const uint8_t *p = buf + ((size_t)y * pxW + x) * 4u;
            double ink = 255.0 - (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]);
            if (ink > 20.0) {
                if (x < pxW / 2) { cyL += y * ink; wL += ink; }
                else             { cyR += y * ink; wR += ink; }
            }
        }
    }
    double dyPx = (wL > 0 && wR > 0) ? fabs((cyR / wR) - (cyL / wL)) : 0.0;
    int posOk = (wL > 100.0 && wR > 100.0 && fabs(dyPx - 32.0) <= 1.5);

    int abiOk = 1;
    const char *missingSym = "none";
#if defined(__EDENOS__) || defined(__RAVYNOS__)
    const char *syms[] = {
        "CGContextSetFontSmoothingBackgroundColor",
        "CGContextSetAllowsFontSmoothing",
        "CGContextSetShouldSmoothFonts",
        "CGContextSetFontSmoothingStyle",
        "CGContextSetShouldSubpixelPositionFonts",
        "CGContextShowGlyphsAtPositions",
        NULL
    };
    for (int i = 0; syms[i]; i++) {
        if (!dlsym(RTLD_DEFAULT, syms[i])) {
            abiOk = 0;
            missingSym = syms[i];
            break;
        }
    }
#endif
    char detail[180];
    snprintf(detail, sizeof(detail), "dy_measured=%.2fpx (expect 32.0px) abi_ok=%d missing=%s",
             dyPx, abiOk, missingSym);
    report_check("BATCHED_POSITIONS_AND_ABI", posOk && abiOk, detail);

    CGContextRelease(ctx);
    free(buf);
}

/* Base64 helper for transferring RGBA / PNG buffers cleanly over serial. */
static void print_base64(const uint8_t *data, size_t len) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char line[77];
    int col = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = ((uint32_t)data[i]) << 16;
        if (i + 1 < len) v |= ((uint32_t)data[i + 1]) << 8;
        if (i + 2 < len) v |= ((uint32_t)data[i + 2]);
        line[col++] = tbl[(v >> 18) & 63];
        line[col++] = tbl[(v >> 12) & 63];
        line[col++] = (i + 1 < len) ? tbl[(v >> 6) & 63] : '=';
        line[col++] = (i + 2 < len) ? tbl[v & 63] : '=';
        if (col >= 76) {
            line[col] = '\0';
            printf("B64:%s\n", line);
            col = 0;
        }
    }
    if (col > 0) {
        line[col] = '\0';
        printf("B64:%s\n", line);
    }
}

/* Check 5: Canonical 512x160 @ 2x RGBA buffer for arm64 vs amd64 bit-exactness. */
static void dump_canonical_rgba_zlib(CGFontRef cgFont, CTFontRef ctFont) {
    int pxW = 512, pxH = 160;
    uint8_t *buf = NULL;
    CGContextRef ctx = create_rgba_bitmap(pxW, pxH, &buf);

    /* Top half: Light opaque; Bottom half: Dark opaque. */
    for (int y = 0; y < pxH; y++) {
        uint8_t r = (y < pxH / 2) ? 0xF5 : 0x1C;
        uint8_t g = (y < pxH / 2) ? 0xF5 : 0x1C;
        uint8_t b = (y < pxH / 2) ? 0xF7 : 0x1E;
        for (int x = 0; x < pxW; x++) {
            uint8_t *p = buf + ((size_t)y * pxW + x) * 4u;
            p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
        }
    }
    CGContextScaleCTM(ctx, 2.0, 2.0);
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, true);
    set_smoothing_style_if_available(ctx, 2);
    CGContextSetAllowsFontSubpixelPositioning(ctx, true);
    CGContextSetShouldSubpixelPositionFonts(ctx, true);
    CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, 13.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);

    CGGlyph glyphs[64];
    CGPoint positions[64];
    size_t count = 0;

    /* Light opaque (top half in CG coords: y = 52pt) */
    CGContextSetRGBFillColor(ctx, 0x1D / 255.0, 0x1D / 255.0, 0x1F / 255.0, 1.0);
    ascii_to_glyphs_and_positions(cgFont, ctFont, "HHHH minimum il1I iiiiiiii", 13.0, 8.0, 52.0,
                                  glyphs, positions, &count);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);

    /* Dark opaque (bottom half in CG coords: y = 14pt) */
    CGContextSetRGBFillColor(ctx, 0xF5 / 255.0, 0xF5 / 255.0, 0xF7 / 255.0, 1.0);
    ascii_to_glyphs_and_positions(cgFont, ctFont, "HHHH minimum il1I iiiiiiii", 13.0, 8.0, 14.0,
                                  glyphs, positions, &count);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);

    size_t rawLen = (size_t)pxW * (size_t)pxH * 4u;
    uLongf compLen = compressBound((uLong)rawLen);
    uint8_t *comp = (uint8_t *)malloc((size_t)compLen);
    if (compress2(comp, &compLen, buf, (uLong)rawLen, 6) == Z_OK) {
        printf("---BEGIN_RGBA_ZLIB %dx%d---\n", pxW, pxH);
        print_base64(comp, (size_t)compLen);
        printf("---END_RGBA_ZLIB---\n");
    }
    free(comp);
    CGContextRelease(ctx);
    free(buf);
}

/* Minimal PNG writer using zlib (for 2x Retina Vision-Critique contact sheet). */
static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)(v);
}

static uint8_t *encode_rgba_to_png(const uint8_t *rgba, int w, int h, size_t *outLen) {
    size_t rowBytes = (size_t)w * 3u;
    size_t rawLen = (rowBytes + 1u) * (size_t)h;
    uint8_t *raw = (uint8_t *)malloc(rawLen);
    for (int y = 0; y < h; y++) {
        uint8_t *dst = raw + (size_t)y * (rowBytes + 1u);
        dst[0] = 0;
        const uint8_t *src = rgba + (size_t)y * (size_t)w * 4u;
        for (int x = 0; x < w; x++) {
            dst[1 + x*3 + 0] = src[x*4 + 0];
            dst[1 + x*3 + 1] = src[x*4 + 1];
            dst[1 + x*3 + 2] = src[x*4 + 2];
        }
    }
    uLongf zLen = compressBound((uLong)rawLen);
    uint8_t *zBuf = (uint8_t *)malloc((size_t)zLen);
    compress2(zBuf, &zLen, raw, (uLong)rawLen, 6);
    free(raw);

    size_t total = 8 + (12 + 13) + (12 + (size_t)zLen) + 12;
    uint8_t *png = (uint8_t *)malloc(total);
    size_t pos = 0;
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    memcpy(png + pos, sig, 8); pos += 8;

    /* IHDR */
    uint8_t ihdr[13];
    put_be32(ihdr + 0, (uint32_t)w);
    put_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    put_be32(png + pos, 13); pos += 4;
    memcpy(png + pos, "IHDR", 4);
    memcpy(png + pos + 4, ihdr, 13);
    uLong crc = crc32(0, png + pos, 17);
    pos += 17;
    put_be32(png + pos, (uint32_t)crc); pos += 4;

    /* IDAT */
    put_be32(png + pos, (uint32_t)zLen); pos += 4;
    memcpy(png + pos, "IDAT", 4);
    memcpy(png + pos + 4, zBuf, (size_t)zLen);
    crc = crc32(0, png + pos, (uInt)(4 + zLen));
    pos += 4 + (size_t)zLen;
    put_be32(png + pos, (uint32_t)crc); pos += 4;
    free(zBuf);

    /* IEND */
    put_be32(png + pos, 0); pos += 4;
    memcpy(png + pos, "IEND", 4);
    crc = crc32(0, png + pos, 4);
    pos += 4;
    put_be32(png + pos, (uint32_t)crc); pos += 4;

    *outLen = pos;
    return png;
}

static void draw_quadrant(uint8_t *sheet, int sheetW, int sheetH,
                          int qx, int qy, int qw, int qh,
                          CGFontRef cgFont, CTFontRef ctFont,
                          int isDark, int isGlass) {
    uint8_t *qbuf = NULL;
    CGContextRef ctx = create_rgba_bitmap(qw, qh, &qbuf);
    uint8_t bgR = isDark ? 0x1C : 0xF5;
    uint8_t bgG = isDark ? 0x1C : 0xF5;
    uint8_t bgB = isDark ? 0x1E : 0xF7;
    CGFloat fgR = isDark ? (0xF5 / 255.0) : (0x1D / 255.0);
    CGFloat fgG = isDark ? (0xF5 / 255.0) : (0x1D / 255.0);
    CGFloat fgB = isDark ? (0xF7 / 255.0) : (0x1F / 255.0);

    if (!isGlass) {
        fill_solid_rgba(qbuf, qw, qh, bgR, bgG, bgB, 255);
    } else {
        memset(qbuf, 0, (size_t)qw * (size_t)qh * 4u);
        set_smoothing_bg_if_available(ctx, bgR / 255.0, bgG / 255.0, bgB / 255.0);
    }

    CGContextScaleCTM(ctx, 2.0, 2.0);
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, true);
    set_smoothing_style_if_available(ctx, 2);
    CGContextSetAllowsFontSubpixelPositioning(ctx, true);
    CGContextSetShouldSubpixelPositionFonts(ctx, true);
    CGContextSetFont(ctx, cgFont);
    CGContextSetRGBFillColor(ctx, fgR, fgG, fgB, 1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);

    const char *title = isGlass ? (isDark ? "DARK FROSTED GLASS (d.a==0)" : "LIGHT FROSTED GLASS (d.a==0)")
                                : (isDark ? "DARK OPAQUE (#1C1C1E)" : "LIGHT OPAQUE (#F5F5F7)");
    CGGlyph glyphs[128];
    CGPoint positions[128];
    size_t count = 0;

    CGFloat ptSizes[4] = { 11.0, 13.0, 17.0, 24.0 };
    CGFloat yPts[4]    = { 155.0, 125.0, 90.0, 48.0 };

    CGContextSetFontSize(ctx, 11.0);
    ascii_to_glyphs_and_positions(cgFont, ctFont, title, 11.0, 14.0, 182.0, glyphs, positions, &count);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);

    for (int i = 0; i < 4; i++) {
        char line[96];
        if (i == 3)
            snprintf(line, sizeof(line), "%dpt: HHHHHH  minimum il1I", (int)ptSizes[i]);
        else
            snprintf(line, sizeof(line), "%dpt: HHHHHHHHHH  minimum il1I", (int)ptSizes[i]);
        CGContextSetFontSize(ctx, ptSizes[i]);
        ascii_to_glyphs_and_positions(cgFont, ctFont, line, ptSizes[i], 14.0, yPts[i],
                                      glyphs, positions, &count);
        CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);
    }

    /* Also render "iiiiiiiiiiiiiiii" at 13pt near bottom of quadrant */
    CGContextSetFontSize(ctx, 13.0);
    ascii_to_glyphs_and_positions(cgFont, ctFont, "13pt subpixel: iiiiiiiiiiiiiiii", 13.0, 14.0, 16.0,
                                  glyphs, positions, &count);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);

    if (isGlass) {
        composite_premul_over_bg(qbuf, qw, qh, bgR, bgG, bgB);
    }

    for (int y = 0; y < qh && (qy + y) < sheetH; y++) {
        memcpy(sheet + ((size_t)(qy + y) * (size_t)sheetW + (size_t)qx) * 4u,
               qbuf + (size_t)y * (size_t)qw * 4u,
               (size_t)qw * 4u);
    }
    CGContextRelease(ctx);
    free(qbuf);
}

static void render_4x_crop(uint8_t *sheet, int sheetW, int sheetH,
                           int dstX, int dstY, int srcW, int srcH,
                           CGFontRef cgFont, CTFontRef ctFont,
                           const char *text, int isDark, int isGlass) {
    uint8_t *sbuf = NULL;
    CGContextRef ctx = create_rgba_bitmap(srcW, srcH, &sbuf);
    uint8_t bgR = isDark ? 0x1C : 0xF5;
    uint8_t bgG = isDark ? 0x1C : 0xF5;
    uint8_t bgB = isDark ? 0x1E : 0xF7;
    CGFloat fgR = isDark ? (0xF5 / 255.0) : (0x1D / 255.0);
    CGFloat fgG = isDark ? (0xF5 / 255.0) : (0x1D / 255.0);
    CGFloat fgB = isDark ? (0xF7 / 255.0) : (0x1F / 255.0);

    if (!isGlass) {
        fill_solid_rgba(sbuf, srcW, srcH, bgR, bgG, bgB, 255);
    } else {
        memset(sbuf, 0, (size_t)srcW * (size_t)srcH * 4u);
        set_smoothing_bg_if_available(ctx, bgR / 255.0, bgG / 255.0, bgB / 255.0);
    }
    CGContextScaleCTM(ctx, 2.0, 2.0);
    CGContextSetAllowsAntialiasing(ctx, true);
    CGContextSetShouldAntialias(ctx, true);
    CGContextSetAllowsFontSmoothing(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, true);
    set_smoothing_style_if_available(ctx, 2);
    CGContextSetAllowsFontSubpixelPositioning(ctx, true);
    CGContextSetShouldSubpixelPositionFonts(ctx, true);
    CGContextSetFont(ctx, cgFont);
    CGContextSetFontSize(ctx, 13.0);
    CGContextSetRGBFillColor(ctx, fgR, fgG, fgB, 1.0);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);

    CGGlyph glyphs[64];
    CGPoint positions[64];
    size_t count = 0;
    ascii_to_glyphs_and_positions(cgFont, ctFont, text, 13.0, 4.0, 6.0, glyphs, positions, &count);
    CGContextShowGlyphsAtPositions(ctx, glyphs, positions, count);
    if (isGlass) composite_premul_over_bg(sbuf, srcW, srcH, bgR, bgG, bgB);

    /* Nearest-neighbor 4x zoom into contact sheet */
    for (int y = 0; y < srcH; y++) {
        for (int x = 0; x < srcW; x++) {
            const uint8_t *sp = sbuf + ((size_t)y * srcW + x) * 4u;
            for (int dy = 0; dy < 4; dy++) {
                int ty = dstY + y * 4 + dy;
                if (ty < 0 || ty >= sheetH) continue;
                for (int dx = 0; dx < 4; dx++) {
                    int tx = dstX + x * 4 + dx;
                    if (tx < 0 || tx >= sheetW) continue;
                    uint8_t *dp = sheet + ((size_t)ty * sheetW + tx) * 4u;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = 255;
                }
            }
        }
    }
    CGContextRelease(ctx);
    free(sbuf);
}

static void generate_contact_sheet(CGFontRef cgFont, CTFontRef ctFont,
                                   const char *outPath, int dumpBase64) {
    int W = 1600, H = 1120;
    uint8_t *sheet = (uint8_t *)malloc((size_t)W * (size_t)H * 4u);
    fill_solid_rgba(sheet, W, H, 0x80, 0x80, 0x86, 255);

    /* 4 quadrants (each 796x400 @ 2x) */
    draw_quadrant(sheet, W, H, 0,   0,   798, 400, cgFont, ctFont, 0, 0); /* Light Opaque */
    draw_quadrant(sheet, W, H, 802, 0,   798, 400, cgFont, ctFont, 1, 0); /* Dark Opaque */
    draw_quadrant(sheet, W, H, 0,   404, 798, 400, cgFont, ctFont, 0, 1); /* Light Glass */
    draw_quadrant(sheet, W, H, 802, 404, 798, 400, cgFont, ctFont, 1, 1); /* Dark Glass */

    /* Bottom zoomed 4x strip (y = 812..1116):
       4x zoomed "minimum il1I HHH" (Light Opaque, Dark Opaque, Light Glass, Dark Glass)
       + 4x zoomed "iiiiiiiiiiiiiiii" (Light Opaque, Dark Opaque). */
    render_4x_crop(sheet, W, H,   0, 812, 200, 36, cgFont, ctFont, "minimum il1I HHH", 0, 0);
    render_4x_crop(sheet, W, H, 802, 812, 200, 36, cgFont, ctFont, "minimum il1I HHH", 1, 0);
    render_4x_crop(sheet, W, H,   0, 964, 200, 36, cgFont, ctFont, "minimum il1I HHH", 0, 1);
    render_4x_crop(sheet, W, H, 802, 964, 200, 36, cgFont, ctFont, "iiiiiiiiiiiiiiii", 1, 1);

    size_t pngLen = 0;
    uint8_t *png = encode_rgba_to_png(sheet, W, H, &pngLen);
    if (outPath && outPath[0]) {
        FILE *f = fopen(outPath, "wb");
        if (f) {
            fwrite(png, 1, pngLen, f);
            fclose(f);
            printf("CONTACT_SHEET_WRITTEN: %s (%zu bytes)\n", outPath, pngLen);
        }
    }
    if (dumpBase64) {
        printf("---BEGIN_CONTACT_SHEET_PNG---\n");
        print_base64(png, pngLen);
        printf("---END_CONTACT_SHEET_PNG---\n");
    }
    free(png);
    free(sheet);
}

int main(int argc, char **argv) {
    int dumpRgba = 0;
    int dumpSheetB64 = 0;
    const char *sheetPath = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--dump-rgba") == 0) dumpRgba = 1;
        else if (strcmp(argv[i], "--contact-sheet-b64") == 0) dumpSheetB64 = 1;
        else if (strcmp(argv[i], "--contact-sheet") == 0 && i + 1 < argc) sheetPath = argv[++i];
    }

    const char *fontPath = find_inter_variable_path();
    if (!fontPath) {
        printf("CHECK FONT_LOAD: FAIL (InterVariable.ttf not found)\n");
        printf("=== SUMMARY: FAILS=1 FAIL ===\n");
        return 1;
    }

    CGFontRef cgFont = load_cgfont_from_path(fontPath);
    if (!cgFont) {
        printf("CHECK FONT_LOAD: FAIL (CGFontCreateWithDataProvider failed for %s)\n", fontPath);
        printf("=== SUMMARY: FAILS=1 FAIL ===\n");
        return 1;
    }
    CTFontRef ctFont = CTFontCreateWithGraphicsFont(cgFont, 13.0, NULL, NULL);

    printf("=== HB-P8-font1-onyx2d-probe (font=%s) ===\n", fontPath);

    /* 1. Dual-Polarity Opaque & Frosted-Glass FWHM Symmetry at 11, 13, 17, 24pt @ 2x */
    CGFloat sizes[4] = { 11.0, 13.0, 17.0, 24.0 };
    double fwhm13_ol = 0, fwhm13_od = 0, fwhm13_gl = 0, fwhm13_gd = 0;
    for (int i = 0; i < 4; i++) {
        int sOL = 0, sOD = 0, sGL = 0, sGD = 0;
        double fOL = render_and_measure_H(cgFont, ctFont, sizes[i], 0, 0, &sOL);
        double fOD = render_and_measure_H(cgFont, ctFont, sizes[i], 1, 0, &sOD);
        double fGL = render_and_measure_H(cgFont, ctFont, sizes[i], 0, 1, &sGL);
        double fGD = render_and_measure_H(cgFont, ctFont, sizes[i], 1, 1, &sGD);
        printf("  FWHM_%dPT_2X opaque_light=%.4f opaque_dark=%.4f opaque_delta=%.4f glass_light=%.4f glass_dark=%.4f glass_delta=%.4f stems=(%d,%d,%d,%d)\n",
               (int)sizes[i], fOL, fOD, fabs(fOL - fOD), fGL, fGD, fabs(fGL - fGD), sOL, sOD, sGL, sGD);
        if (i == 1) {
            fwhm13_ol = fOL; fwhm13_od = fOD;
            fwhm13_gl = fGL; fwhm13_gd = fGD;
        }
    }
    char d1[200];
    double opDelta = fabs(fwhm13_ol - fwhm13_od);
    double glDelta = fabs(fwhm13_gl - fwhm13_gd);
    snprintf(d1, sizeof(d1), "13pt@2x opaque_delta=%.4fpx glass_delta=%.4fpx (limit <=0.25px)",
             opDelta, glDelta);
    report_check("DUAL_POLARITY_FWHM_SYMMETRY",
                 fwhm13_ol > 1.0 && fwhm13_od > 1.0 && opDelta <= 0.25 && glDelta <= 0.25, d1);

    /* 2. Fractional 1/4-px Subpixel Spacing */
    run_subpixel_spacing_check(cgFont, ctFont);

    /* 3. CGFontCreateCopyWithVariations Concurrent Cache Isolation & <= 32 MiB Cap */
    run_variation_cache_check(cgFont);

    /* 4. Batched CGContextShowGlyphsAtPositions & ABI Exports */
    run_batched_positions_and_abi_check(cgFont, ctFont);

    /* 5. Optional RGBA zlib dump for arm64 vs amd64 bit-exactness */
    if (dumpRgba) {
        dump_canonical_rgba_zlib(cgFont, ctFont);
    }

    /* 6. Optional 2x Retina Contact Sheet for Vision-Critique */
    if (sheetPath || dumpSheetB64) {
        generate_contact_sheet(cgFont, ctFont, sheetPath, dumpSheetB64);
    }

    CFRelease(ctFont);
    CGFontRelease(cgFont);

    printf("=== SUMMARY: FAILS=%d %s ===\n", gFails, gFails == 0 ? "PASS" : "FAIL");
    return gFails == 0 ? 0 : 1;
}
