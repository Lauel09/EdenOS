/* SPDX-License-Identifier: MPL-2.0 */
/* F70 CoreGraphics offscreen breadth 2 differential probe: bitmap context
   formats and layout invariants, path fill/stroke with AA off and on,
   clipping, transforms, dashes, shadows, gradients and CGImage PNG
   round-trips.  Every line must match the macOS host golden exactly. */
#include <CoreGraphics/CoreGraphics.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFData.h>
#include <CoreFoundation/CFDictionary.h>
#include <CoreFoundation/CFString.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

#if __has_include(<CoreGraphics/CGImageDestination.h>)
#include <CoreGraphics/CGImageDestination.h>
#include <CoreGraphics/CGImageSource.h>
#else
#include <ImageIO/CGImageDestination.h>
#include <ImageIO/CGImageSource.h>
#endif

/* Public on macOS, exported by the guest framework, missing from the guest
   header: declare rather than guess the ABI elsewhere. */
extern CGColorSpaceModel CGColorSpaceGetModel(CGColorSpaceRef);
extern size_t CGColorSpaceGetNumberOfComponents(CGColorSpaceRef);
extern CGRect CGContextGetClipBoundingBox(CGContextRef);

#define W 17
#define H 13

static uint32_t fnv(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    return h;
}

static CGColorSpaceRef devRGB(void) { return CGColorSpaceCreateDeviceRGB(); }

static CGContextRef mkctx(size_t w, size_t h, size_t bpc, CGColorSpaceRef cs, CGBitmapInfo bi) {
    return CGBitmapContextCreate(NULL, w, h, bpc, 0, cs, bi);
}

/* Fresh transparent RGBA8 premultipliedLast 32Big canvas. */
static CGContextRef canvas(void) {
    CGColorSpaceRef cs = devRGB();
    CGContextRef c = mkctx(W, H, 8, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (c) CGContextClearRect(c, CGRectMake(0, 0, W, H));
    return c;
}

static const char *statsPrefix = "";
static const char *statsReason = "";

static void variantBegin(const char *why) { statsPrefix = "var "; statsReason = why; }
static void variantEnd(void) { statsPrefix = ""; statsReason = ""; }

static void stats_geom(const char *name, CGContextRef c) {
    const uint8_t *d = CGBitmapContextGetData(c);
    size_t w = CGBitmapContextGetWidth(c), h = CGBitmapContextGetHeight(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int nz = 0, op = 0, pa = 0, minx = 999, maxx = -1, miny = 999, maxy = -1;
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) {
            uint8_t a = d[y * bpr + x * 4 + 3];
            if (!a) continue;
            nz++;
            if (a == 255) op++; else pa++;
            if ((int)x < minx) minx = (int)x;
            if ((int)x > maxx) maxx = (int)x;
            if ((int)y < miny) miny = (int)y;
            if ((int)y > maxy) maxy = (int)y;
        }
    if (!nz) { minx = maxx = miny = maxy = -1; }
    printf("%s%s nz=%d opaque=%d partial=%d bbox=%d,%d,%d,%d%s%s\n",
           statsPrefix, name, nz, op, pa, minx, miny, maxx, maxy,
           statsReason[0] ? " reason=" : "", statsReason);
}

static void stats_rgba(const char *name, CGContextRef c) {
    const uint8_t *d = CGBitmapContextGetData(c);
    size_t w = CGBitmapContextGetWidth(c), h = CGBitmapContextGetHeight(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int nz = 0, op = 0, pa = 0, minx = 999, maxx = -1, miny = 999, maxy = -1;
    uint32_t asum = 0;
    for (size_t y = 0; y < h; y++)
        for (size_t x = 0; x < w; x++) {
            uint8_t a = d[y * bpr + x * 4 + 3];
            if (!a) continue;
            nz++;
            asum += a;
            if (a == 255) op++; else pa++;
            if ((int)x < minx) minx = (int)x;
            if ((int)x > maxx) maxx = (int)x;
            if ((int)y < miny) miny = (int)y;
            if ((int)y > maxy) maxy = (int)y;
        }
    if (!nz) { minx = maxx = miny = maxy = -1; }
    printf("%s%s digest=%08x nz=%d opaque=%d partial=%d asum=%u bbox=%d,%d,%d,%d%s%s\n",
           statsPrefix, name, fnv(d, bpr * h), nz, op, pa, asum, minx, miny, maxx, maxy,
           statsReason[0] ? " reason=" : "", statsReason);
}

static void digest_only(const char *name, CGContextRef c) {
    printf("%s digest=%08x\n", name,
           fnv(CGBitmapContextGetData(c), CGBitmapContextGetBytesPerRow(c) * CGBitmapContextGetHeight(c)));
}

static void hexbytes(const char *name, const void *p, size_t n) {
    const uint8_t *b = p;
    printf("%s hex=", name);
    for (size_t i = 0; i < n; i++) printf("%02x", b[i]);
    printf("\n");
}

static CGImageRef image_from(CGContextRef c) { return CGBitmapContextCreateImage(c); }

static uint32_t digest_image(CGImageRef img) {
    size_t w = CGImageGetWidth(img), h = CGImageGetHeight(img);
    CGColorSpaceRef cs = devRGB();
    CGContextRef c = mkctx(w, h, 8, cs, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    CGColorSpaceRelease(cs);
    if (!c) return 0;
    CGContextDrawImage(c, CGRectMake(0, 0, w, h), img);
    uint32_t d = fnv(CGBitmapContextGetData(c), CGBitmapContextGetBytesPerRow(c) * h);
    CGContextRelease(c);
    return d;
}

/* ---------------------------------------------------------------- formats */

static void fmt_case_bpr(const char *name, size_t w, size_t h, size_t bpc, size_t bpr,
                         CGColorSpaceRef cs, CGBitmapInfo bi, void *ext) {
    CGContextRef c = CGBitmapContextCreate(ext, w, h, bpc, bpr, cs, bi);
    printf("fmt %s ctx=%d", name, c != NULL);
    if (c) {
        void *d = CGBitmapContextGetData(c);
        printf(" w=%zu h=%zu bpc=%zu bpp=%zu bpr=%zu al=%zu ai=%u bi=0x%x cs=%d/%zu data=%d ext=%d",
               CGBitmapContextGetWidth(c), CGBitmapContextGetHeight(c),
               CGBitmapContextGetBitsPerComponent(c), CGBitmapContextGetBitsPerPixel(c),
               CGBitmapContextGetBytesPerRow(c), CGBitmapContextGetBytesPerRow(c) % 32,
               (unsigned)CGBitmapContextGetAlphaInfo(c),
               (unsigned)CGBitmapContextGetBitmapInfo(c),
               (int)CGColorSpaceGetModel(CGBitmapContextGetColorSpace(c)),
               CGColorSpaceGetNumberOfComponents(CGBitmapContextGetColorSpace(c)),
               d != NULL, ext != NULL && d == ext);
        CGContextRelease(c);
    }
    printf("\n");
}
static void fmt_case(const char *name, size_t w, size_t h, size_t bpc,
                     CGColorSpaceRef cs, CGBitmapInfo bi, void *ext) {
    fmt_case_bpr(name, w, h, bpc, 0, cs, bi, ext);
}

static void formats(void) {
    CGColorSpaceRef rgb = devRGB();
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef cmyk = CGColorSpaceCreateDeviceCMYK();
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorSpaceRef p3 = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
    CGColorSpaceRef lin = CGColorSpaceCreateWithName(kCGColorSpaceLinearSRGB);

    fmt_case("rgb8-plast-32big", W, H, 8, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("rgb8-pfirst-32little", W, H, 8, rgb, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little, NULL);
    fmt_case("rgb8-nskipfirst-32little", W, H, 8, rgb, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little, NULL);
    fmt_case("rgb8-nskiplast-default", W, H, 8, rgb, kCGImageAlphaNoneSkipLast, NULL);
    fmt_case("rgb8-none-32big", W, H, 8, rgb, kCGImageAlphaNone | kCGBitmapByteOrder32Big, NULL);
    fmt_case("rgb8-alphalast-32big", W, H, 8, rgb, kCGImageAlphaLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("gray8-none", W, H, 8, gray, kCGImageAlphaNone, NULL);
    fmt_case("gray8-only", W, H, 8, gray, kCGImageAlphaOnly, NULL);
    fmt_case("gray8-plast", W, H, 8, gray, kCGImageAlphaPremultipliedLast, NULL);
    fmt_case("cmyk8-none", W, H, 8, cmyk, kCGImageAlphaNone, NULL);
    fmt_case("srgb8-plast-32big", W, H, 8, srgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("p3-8-plast-32big", W, H, 8, p3, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("linrgb8-plast-32big", W, H, 8, lin, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("rgb8-odd13x1", 13, 1, 8, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("rgb8-odd-bpr64", 13, 5, 8, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);

    fmt_case("rgb8-pfirst-32big", W, H, 8, rgb, kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Big, NULL);
    fmt_case("rgb8-plast-32little", W, H, 8, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Little, NULL);
    fmt_case("rgb8-nskiplast-32little", W, H, 8, rgb, kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Little, NULL);
    fmt_case_bpr("rgb8-odd-bpr128", 17, 3, 8, 128, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);
    {
        static uint8_t ext[64 * 8];
        memset(ext, 0, sizeof(ext));
        fmt_case_bpr("rgb8-external-bpr0", 8, 4, 8, 0, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, ext);
        fmt_case_bpr("rgb8-external-bpr64", 8, 4, 8, 64, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, ext);
    }
    fmt_case("rgb8-only", W, H, 8, rgb, kCGImageAlphaOnly, NULL);
    fmt_case("rgb8-floatflag", W, H, 8, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents, NULL);
    fmt_case("gray8-skiplast-32big", W, H, 8, gray, kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("gray8-skiplast-16little", W, H, 8, gray, kCGImageAlphaNoneSkipLast | kCGBitmapByteOrder16Little, NULL);
    fmt_case("rgb8-plast-16little", W, H, 8, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder16Little, NULL);
    /* invalid requests must be refused, not silently accepted */
    fmt_case("bad-bpc7", W, H, 7, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("bad-gray-alphaFirst", W, H, 8, gray, kCGImageAlphaFirst, NULL);

    /* 16 bits per component */
    fmt_case("rgb16-plast-default", W, H, 16, rgb, kCGImageAlphaPremultipliedLast, NULL);
    fmt_case("rgb16-plast-16big", W, H, 16, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder16Big, NULL);
    fmt_case("rgb16-plast-16little", W, H, 16, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder16Little, NULL);
    fmt_case("rgb16-plast-32big", W, H, 16, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, NULL);
    fmt_case("rgb16-none-default", W, H, 16, rgb, kCGImageAlphaNone, NULL);
    fmt_case("rgb16-nskipfirst-16big", W, H, 16, rgb, kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder16Big, NULL);
    fmt_case("gray16-none", W, H, 16, gray, kCGImageAlphaNone, NULL);
    fmt_case("gray16-only", W, H, 16, gray, kCGImageAlphaOnly, NULL);
    fmt_case("gray16-plast", W, H, 16, gray, kCGImageAlphaPremultipliedLast, NULL);
    fmt_case("cmyk16-none", W, H, 16, cmyk, kCGImageAlphaNone, NULL);
    fmt_case("srgb16-plast-16big", W, H, 16, srgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder16Big, NULL);
    fmt_case("rgb16-pfirst-default", W, H, 16, rgb, kCGImageAlphaPremultipliedFirst, NULL);
    fmt_case("rgb16-nskiplast-default", W, H, 16, rgb, kCGImageAlphaNoneSkipLast, NULL);
    fmt_case("rgb16-nskipfirst-default", W, H, 16, rgb, kCGImageAlphaNoneSkipFirst, NULL);
    fmt_case("rgb16-alphalast-default", W, H, 16, rgb, kCGImageAlphaLast, NULL);
    fmt_case("gray16-nskiplast", W, H, 16, gray, kCGImageAlphaNoneSkipLast, NULL);
    fmt_case("gray16-16little", W, H, 16, gray, kCGImageAlphaNone | kCGBitmapByteOrder16Little, NULL);

    /* 32-bit float components */
    fmt_case("gray32f-none", W, H, 32, gray, kCGImageAlphaNone | kCGBitmapFloatComponents, NULL);
    fmt_case("gray32f-only", W, H, 32, gray, kCGImageAlphaOnly | kCGBitmapFloatComponents, NULL);
    fmt_case("gray32f-plast", W, H, 32, gray, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents, NULL);
    fmt_case("rgb32f-none", W, H, 32, rgb, kCGImageAlphaNone | kCGBitmapFloatComponents, NULL);
    fmt_case("rgb32f-plast-default", W, H, 32, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents, NULL);
    fmt_case("rgb32f-plast-32big", W, H, 32, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents | kCGBitmapByteOrder32Big, NULL);
    fmt_case("rgb32f-plast-32little", W, H, 32, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents | kCGBitmapByteOrder32Little, NULL);
    fmt_case("cmyk32f-none", W, H, 32, cmyk, kCGImageAlphaNone | kCGBitmapFloatComponents, NULL);
    fmt_case("rgb32f-nskiplast", W, H, 32, rgb, kCGImageAlphaNoneSkipLast | kCGBitmapFloatComponents, NULL);
    fmt_case("rgb32f-pfirst", W, H, 32, rgb, kCGImageAlphaPremultipliedFirst | kCGBitmapFloatComponents, NULL);
    fmt_case("gray32f-ga", W, H, 32, gray, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents, NULL);
    fmt_case("rgb32f-plast-16little", W, H, 32, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents | kCGBitmapByteOrder16Little, NULL);
    fmt_case("bad-16bpc-float", W, H, 16, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents, NULL);

    CGColorSpaceRelease(rgb); CGColorSpaceRelease(gray); CGColorSpaceRelease(cmyk);
    CGColorSpaceRelease(srgb); CGColorSpaceRelease(p3); CGColorSpaceRelease(lin);
}

/* ------------------------------------------------------- layout invariants */

static void layout_case(const char *name, CGBitmapInfo bi, size_t expect_alpha_off) {
    CGColorSpaceRef cs = devRGB();
    CGContextRef c = mkctx(4, 3, 8, cs, bi);
    CGColorSpaceRelease(cs);
    printf("layout %s ctx=%d\n", name, c != NULL);
    if (!c) return;
    CGContextClearRect(c, CGRectMake(0, 0, 4, 3));
    CGContextSetShouldAntialias(c, false);
    CGContextSetAllowsAntialiasing(c, false);
    /* bottom-left origin: y=0 is the last memory row */
    CGContextSetRGBFillColor(c, 1, 0, 0, 1); CGContextFillRect(c, CGRectMake(0, 0, 1, 1));
    CGContextSetRGBFillColor(c, 0, 1, 0, 1); CGContextFillRect(c, CGRectMake(1, 0, 1, 1));
    CGContextSetRGBFillColor(c, 0, 0, 1, 1); CGContextFillRect(c, CGRectMake(2, 0, 1, 1));
    CGContextSetRGBFillColor(c, 0, 0, 0, 1); CGContextFillRect(c, CGRectMake(0, 1, 1, 1));
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    const uint8_t *d = CGBitmapContextGetData(c);
    hexbytes(name, d + bpr * 2, 16);
    hexbytes(name, d + bpr * 1, 16);
    printf("layout-bpr %s bpr=%zu stable=%d\n", name, bpr, CGBitmapContextGetData(c) == d);
    (void)expect_alpha_off;
    CGContextRelease(c);
}

static void layouts(void) {
    layout_case("rgba8-last-32big", kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, 3);
    layout_case("bgra8-first-32little", kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little, 3);
    layout_case("rgba8-none-32big", kCGImageAlphaNone | kCGBitmapByteOrder32Big, 99);
    layout_case("argb8-first-32big", kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Big, 0);
    layout_case("rgb8-none", kCGImageAlphaNone, 99);
}

/* ------------------------------------------------------------ path drawing */

static void path_setup(CGContextRef c) {
    CGContextSetShouldAntialias(c, false);
    CGContextSetAllowsAntialiasing(c, false);
    CGContextSetRGBStrokeColor(c, 0, 0, 0, 1);
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextSetLineWidth(c, 1);
}

static void path_aaoff(void) {
    CGContextRef c = canvas();
    if (!c) { printf("path-aaoff ctx=0\n"); return; }
    path_setup(c);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(2, 2, 8, 6));
    stats_rgba("aaoff-rect-fill", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 3, 3); CGContextAddLineToPoint(c, 14, 3); CGContextAddLineToPoint(c, 3, 11);
    CGContextClosePath(c);
    CGContextSetRGBFillColor(c, 0, 0.5, 1, 1);
    variantBegin("64-sample-coverage-of-slanted-edge");
    CGContextFillPath(c);
    stats_rgba("aaoff-tri-fill", c);
    variantEnd();
    CGContextRelease(c);

    /* self-intersecting pentagram-ish path: nonzero vs even-odd differ */
    c = canvas(); path_setup(c);
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(1, 1, 2, 12));
    CGContextFillRect(c, CGRectMake(10, 1, 2, 12));
    CGContextFillRect(c, CGRectMake(1, 1, 12, 2));
    stats_rgba("aaoff-overlap-nonzero", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextBeginPath(c);
    CGContextAddRect(c, CGRectMake(1, 1, 6, 6));
    CGContextAddRect(c, CGRectMake(4, 4, 6, 6));
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextFillPath(c);
    stats_rgba("aaoff-nested-nonzero", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextBeginPath(c);
    CGContextAddRect(c, CGRectMake(1, 1, 6, 6));
    CGContextAddRect(c, CGRectMake(4, 4, 6, 6));
    CGContextEOFillPath(c);
    stats_rgba("aaoff-nested-evenodd", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSetLineWidth(c, 1);
    CGContextMoveToPoint(c, 1, 3.5); CGContextAddLineToPoint(c, 15, 3.5);
    CGContextStrokePath(c);
    stats_rgba("aaoff-stroke-hline", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSetLineWidth(c, 3);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinRound);
    CGContextMoveToPoint(c, 4, 4); CGContextAddLineToPoint(c, 12, 4); CGContextAddLineToPoint(c, 12, 10);
    variantBegin("round-cap-arc-polygon-approx");
    CGContextStrokePath(c);
    stats_rgba("aaoff-stroke-l3-round", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSetLineWidth(c, 2);
    CGContextSetLineJoin(c, kCGLineJoinMiter);
    CGContextSetMiterLimit(c, 4);
    CGContextMoveToPoint(c, 3, 9); CGContextAddLineToPoint(c, 8, 3); CGContextAddLineToPoint(c, 13, 9);
    variantBegin("64-sample-coverage-of-slanted-edge");
    CGContextStrokePath(c);
    stats_rgba("aaoff-stroke-miter", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextBeginPath(c);
    CGContextAddEllipseInRect(c, CGRectMake(2, 2, 12, 8));
    CGContextSetRGBFillColor(c, 0.2, 0.4, 0.6, 1);
    variantBegin("ellipse-flattening+64-sample-coverage");
    CGContextFillPath(c);
    stats_rgba("aaoff-ellipse-fill", c);
    variantEnd();
    CGContextRelease(c);
}

static void path_aaon(void) {
    CGContextRef c = canvas();
    if (!c) { printf("path-aaon ctx=0\n"); return; }
    CGContextSetAllowsAntialiasing(c, true);
    CGContextSetShouldAntialias(c, true);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(2.3, 2.7, 8.2, 6.1));
    stats_geom("aaon-rect-fill", c);
    CGContextRelease(c);

    c = canvas();
    CGContextSetAllowsAntialiasing(c, true);
    CGContextSetShouldAntialias(c, true);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 3.2, 3.4); CGContextAddLineToPoint(c, 14.1, 3.4); CGContextAddLineToPoint(c, 3.2, 11.3);
    CGContextClosePath(c);
    CGContextSetRGBFillColor(c, 0, 0.5, 1, 1);
    variantBegin("64-sample-coverage-of-slanted-edge");
    CGContextFillPath(c);
    stats_geom("aaon-tri-fill", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas();
    CGContextSetAllowsAntialiasing(c, true);
    CGContextSetShouldAntialias(c, true);
    CGContextSetLineWidth(c, 1.5);
    CGContextMoveToPoint(c, 1.5, 6.5); CGContextAddCurveToPoint(c, 5.2, 1.1, 10.7, 12.3, 15.5, 6.5);
    variantBegin("curve-flattening+64-sample-coverage");
    CGContextStrokePath(c);
    stats_geom("aaon-curve-stroke", c);
    variantEnd();
    CGContextRelease(c);
}

/* ---------------------------------------------------------------- clipping */

static void clipping(void) {
    CGContextRef c = canvas();
    if (!c) { printf("clip ctx=0\n"); return; }
    path_setup(c);
    CGContextClipToRect(c, CGRectMake(4, 4, 4, 4));
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip-rect", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 2, 2); CGContextAddLineToPoint(c, 15, 2); CGContextAddLineToPoint(c, 2, 11);
    CGContextClosePath(c);
    CGContextClip(c);
    CGContextSetRGBFillColor(c, 0, 0, 1, 1);
    variantBegin("64-sample-coverage-of-slanted-edge");
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip-path", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextBeginPath(c);
    CGContextAddRect(c, CGRectMake(1, 1, 10, 10));
    CGContextAddRect(c, CGRectMake(4, 4, 10, 10));
    CGContextEOClip(c);
    CGContextSetRGBFillColor(c, 0, 0.5, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip-evenodd", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSaveGState(c);
    CGContextClipToRect(c, CGRectMake(0, 0, 3, 3));
    CGContextRestoreGState(c);
    CGContextSetRGBFillColor(c, 1, 0.5, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip-restore", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextClipToRect(c, CGRectMake(2.5, 2.5, 5, 5));
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    stats_rgba("clip-rect-frac", c);
    {
        CGRect bb = CGContextGetClipBoundingBox(c);
        printf("clip-bbox %.1f,%.1f,%.1f,%.1f\n", bb.origin.x, bb.origin.y, bb.size.width, bb.size.height);
    }
    CGContextRelease(c);
}

/* -------------------------------------------------------------- transforms */

static void transforms(void) {
    CGContextRef c = canvas();
    if (!c) { printf("xf ctx=0\n"); return; }
    path_setup(c);
    CGContextTranslateCTM(c, 3, 2);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, 4, 3));
    stats_rgba("xf-translate", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextScaleCTM(c, 2, 3);
    CGContextFillRect(c, CGRectMake(1, 1, 3, 2));
    stats_rgba("xf-scale", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextTranslateCTM(c, 8, 6);
    CGContextRotateCTM(c, M_PI / 2);
    CGContextTranslateCTM(c, -8, -6);
    CGContextFillRect(c, CGRectMake(2, 2, 6, 3));
    stats_rgba("xf-rotate90", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextTranslateCTM(c, 4, 3);
    CGContextScaleCTM(c, 1.5, 2);
    CGContextTranslateCTM(c, -2, -1);
    CGContextFillRect(c, CGRectMake(2, 1, 3, 2));
    stats_rgba("xf-chain", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSaveGState(c);
    CGContextTranslateCTM(c, 10, 10);
    CGContextRestoreGState(c);
    CGContextFillRect(c, CGRectMake(0, 0, 2, 2));
    stats_rgba("xf-restore", c);
    CGContextRelease(c);
}

/* ------------------------------------------------------------------ dashes */

static void dashes(void) {
    CGContextRef c = canvas();
    if (!c) { printf("dash ctx=0\n"); return; }
    path_setup(c);
    CGFloat p1[] = { 4, 2 };
    CGContextSetLineDash(c, 0, p1, 2);
    CGContextMoveToPoint(c, 1, 3.5); CGContextAddLineToPoint(c, 16, 3.5);
    CGContextStrokePath(c);
    stats_rgba("dash-4-2", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSetLineDash(c, 1, p1, 2);
    CGContextMoveToPoint(c, 1, 3.5); CGContextAddLineToPoint(c, 16, 3.5);
    CGContextStrokePath(c);
    stats_rgba("dash-phase1", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSetLineWidth(c, 3);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineDash(c, 0, p1, 2);
    CGContextMoveToPoint(c, 2, 6); CGContextAddLineToPoint(c, 15, 6);
    variantBegin("round-cap-arc-polygon-approx");
    CGContextStrokePath(c);
    stats_rgba("dash-w3-round", c);
    variantEnd();
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSetLineDash(c, 0, p1, 2);
    CGContextSetLineDash(c, 0, NULL, 0);
    CGContextMoveToPoint(c, 1, 3.5); CGContextAddLineToPoint(c, 16, 3.5);
    CGContextStrokePath(c);
    stats_rgba("dash-reset", c);
    CGContextRelease(c);
}

/* ----------------------------------------------------------------- shadows */

static void shadows(void) {
    CGContextRef c = canvas();
    path_setup(c);
    CGContextSetShadow(c, CGSizeMake(6, 0), 0);
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(3, 4, 4, 3));
    stats_rgba("shadow-offset6-blur0", c);
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSetShadow(c, CGSizeMake(2, -2), 2);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(4, 5, 4, 3));
    {
        const uint8_t *d = CGBitmapContextGetData(c);
        size_t bpr = CGBitmapContextGetBytesPerRow(c);
        int a1 = d[bpr * 8 + 10 * 4 + 3];   /* just outside the rect */
        int a2 = d[bpr * 9 + 11 * 4 + 3];   /* farther out */
        int a3 = d[bpr * 10 + 12 * 4 + 3];  /* farther still */
        int a_center = d[bpr * 7 + 6 * 4 + 3]; /* rect centre */
        printf("shadow-blur2 spreads=%d ordered=%d center=%d\n",
               a1 > 0 && a3 >= 0, a1 >= a2 && a2 >= a3 && a1 > 0, a_center == 255);
    }
    CGContextRelease(c);

    c = canvas(); path_setup(c);
    CGContextSetShadowWithColor(c, CGSizeMake(2, 2), 0,
        CGColorCreate(devRGB(), (const CGFloat[]){ 0, 0, 1, 0.5 }));
    CGContextSetRGBFillColor(c, 0, 1, 0, 1);
    CGContextFillRect(c, CGRectMake(5, 3, 5, 4));
    stats_rgba("shadow-color-alpha", c);
    CGContextRelease(c);
}

/* --------------------------------------------------------------- gradients */

static void gradients(void) {
    CGColorSpaceRef rgb = devRGB();
    CGFloat red2[] = { 1, 0, 0, 1,  1, 0, 0, 1 };
    CGFloat locs[] = { 0, 1 };
    CGGradientRef gconst = CGGradientCreateWithColorComponents(rgb, red2, locs, 2);

    CGContextRef c = canvas();
    printf("grad const-create=%d ctx=%d\n", gconst != NULL, c != NULL);
    if (c && gconst) {
        CGContextDrawLinearGradient(c, gconst, CGPointMake(0, 0), CGPointMake(W, 0), 0);
        const uint8_t *d = CGBitmapContextGetData(c);
        size_t bpr = CGBitmapContextGetBytesPerRow(c);
        hexbytes("grad-const-lin-p0", d + bpr * 6, 4);
        hexbytes("grad-const-lin-p16", d + bpr * 6 + 16 * 4, 4);
        digest_only("grad-const-lin", c);
    }
    if (c) CGContextRelease(c);

    c = canvas();
    if (c && gconst) {
        CGContextDrawRadialGradient(c, gconst, CGPointMake(8, 6), 0, CGPointMake(8, 6), 6, 0);
        const uint8_t *d = CGBitmapContextGetData(c);
        size_t bpr = CGBitmapContextGetBytesPerRow(c);
        hexbytes("grad-const-rad-c", d + bpr * 6 + 8 * 4, 4);
        hexbytes("grad-const-rad-r3", d + bpr * 6 + 11 * 4, 4);
        hexbytes("grad-const-rad-r6", d + bpr * 6 + 14 * 4, 4);
    }
    if (c) CGContextRelease(c);
    if (gconst) CGGradientRelease(gconst);

    CGFloat mix[] = { 1, 0, 0, 1,  0, 0, 1, 1 };
    CGGradientRef g = CGGradientCreateWithColorComponents(rgb, mix, locs, 2);
    printf("grad mix-create=%d\n", g != NULL);
    if (g) {
        c = canvas();
        CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(W, 0), 0);
        const uint8_t *d = CGBitmapContextGetData(c);
        size_t bpr = CGBitmapContextGetBytesPerRow(c);
        int monoR = 1, monoB = 1, prevR = 256, prevB = -1;
        for (int x = 0; x < (int)W; x++) {
            int r = d[bpr * 6 + x * 4], b = d[bpr * 6 + x * 4 + 2];
            if (r > prevR) monoR = 0;
            if (b < prevB) monoB = 0;
            prevR = r; prevB = b;
        }
        printf("grad-lin ends=%c%c mono=%d%d alpha-ff=%d\n",
               d[bpr * 6] > d[bpr * 6 + 2] ? 'R' : 'B',
               d[bpr * 6 + 16 * 4] > d[bpr * 6 + 16 * 4 + 2] ? 'B' : 'R',
               monoR, monoB, d[bpr * 6 + 8 * 4 + 3] == 255);
        CGContextRelease(c);

        c = canvas();
        CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(W - 1, 0),
                                    kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
        d = CGBitmapContextGetData(c);
        bpr = CGBitmapContextGetBytesPerRow(c);
        printf("grad-lin-ext %c%c\n",
               d[bpr * 6] > d[bpr * 6 + 2] ? 'R' : 'B',
               d[bpr * 6 + 16 * 4] > d[bpr * 6 + 16 * 4 + 2] ? 'R' : 'B');
        CGContextRelease(c);

        c = canvas();
        CGContextDrawRadialGradient(c, g, CGPointMake(8, 6), 0, CGPointMake(8, 6), 6, 0);
        d = CGBitmapContextGetData(c);
        bpr = CGBitmapContextGetBytesPerRow(c);
        printf("grad-rad-dir c=%c r3=%c r5=%c r6=%s\n",
               d[bpr * 6 + 8 * 4] > d[bpr * 6 + 8 * 4 + 2] ? 'R' : 'B',
               d[bpr * 6 + 11 * 4] > d[bpr * 6 + 11 * 4 + 2] ? 'R' : 'B',
               d[bpr * 6 + 13 * 4] > d[bpr * 6 + 13 * 4 + 2] ? 'R' : 'B',
               d[bpr * 6 + 14 * 4 + 3] == 0 ? "none" : "painted");
        CGContextRelease(c);
        CGGradientRelease(g);
    }
    CGColorSpaceRelease(rgb);
}

/* ------------------------------------------------------------- image / PNG */

static void img_roundtrip(void) {
    CGContextRef c = canvas();
    if (!c) { printf("img ctx=0\n"); return; }
    path_setup(c);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1); CGContextFillRect(c, CGRectMake(1, 1, 6, 5));
    CGContextSetRGBFillColor(c, 0, 1, 0, 1); CGContextFillRect(c, CGRectMake(5, 4, 7, 6));
    CGContextSetRGBFillColor(c, 0.2, 0.4, 0.8, 1);
    CGContextFillRect(c, CGRectMake(2, 2, 11, 8));
    CGImageRef img = image_from(c);
    printf("img src=%d w=%zu h=%zu bpc=%zu bpp=%zu ai=%u bi=0x%x\n", img != NULL,
           img ? CGImageGetWidth(img) : 0, img ? CGImageGetHeight(img) : 0,
           img ? CGImageGetBitsPerComponent(img) : 0, img ? CGImageGetBitsPerPixel(img) : 0,
           img ? (unsigned)CGImageGetAlphaInfo(img) : 0, img ? (unsigned)CGImageGetBitmapInfo(img) : 0);
    uint32_t src_digest = img ? digest_image(img) : 0;
    printf("img src-digest=%08x\n", src_digest);

    if (img) {
        CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
        CGImageDestinationRef dst = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
        bool fin = false;
        if (dst) {
            CGImageDestinationAddImage(dst, img, NULL);
            fin = CGImageDestinationFinalize(dst);
            CFRelease(dst);
        }
        printf("img png-enc dst=%d fin=%d data=%d\n", dst != NULL, fin, CFDataGetLength(md) > 0);
        CGImageSourceRef src = CGImageSourceCreateWithData(md, NULL);
        printf("img png-src=%d count=%zu\n", src != NULL, src ? CGImageSourceGetCount(src) : 0);
        uint32_t dec_digest = 0;
        if (src) {
            CGImageRef dec = CGImageSourceCreateImageAtIndex(src, 0, NULL);
            printf("img png-dec=%d w=%zu h=%zu bpc=%zu bpp=%zu\n", dec != NULL,
                   dec ? CGImageGetWidth(dec) : 0, dec ? CGImageGetHeight(dec) : 0,
                   dec ? CGImageGetBitsPerComponent(dec) : 0, dec ? CGImageGetBitsPerPixel(dec) : 0);
            if (dec) {
                dec_digest = digest_image(dec);
                printf("img png-roundtrip=%08x same=%d\n", dec_digest, dec_digest == src_digest);
                CFRelease(dec);
            }
            CGImageSourceRef src2 = CGImageSourceCreateWithData(md, NULL);
            CGImageRef dec2 = src2 ? CGImageSourceCreateImageAtIndex(src2, 0, NULL) : NULL;
            if (dec2) {
                uint32_t again = digest_image(dec2);
                printf("img png-again=%08x deterministic=%d\n", again, again == dec_digest);
                CFRelease(dec2);
            }
            if (src2) CFRelease(src2);
            CFRelease(src);
        }
        CFRelease(md);
        CFRelease(img);
    }
    CGContextRelease(c);

    /* semi-transparent round-trip: alpha must survive PNG */
    {
        CGColorSpaceRef cs = devRGB();
        CGContextRef t = CGBitmapContextCreate(NULL, 9, 5, 8, 0, cs,
            kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(cs);
        if (t) {
            CGContextClearRect(t, CGRectMake(0, 0, 9, 5));
            CGContextSetRGBFillColor(t, 0.5, 0.25, 0.75, 0.5);
            CGContextFillRect(t, CGRectMake(1, 1, 6, 3));
            CGContextSetRGBFillColor(t, 1, 0, 0, 0.25);
            CGContextFillRect(t, CGRectMake(4, 2, 4, 2));
            CGImageRef ti = image_from(t);
            uint32_t td = ti ? digest_image(ti) : 0;
            CFMutableDataRef md = CFDataCreateMutable(NULL, 0);
            CGImageDestinationRef dst = CGImageDestinationCreateWithData(md, CFSTR("public.png"), 1, NULL);
            bool fin = false;
            if (dst && ti) { CGImageDestinationAddImage(dst, ti, NULL); fin = CGImageDestinationFinalize(dst); }
            if (dst) CFRelease(dst);
            CGImageSourceRef src = fin ? CGImageSourceCreateWithData(md, NULL) : NULL;
            CGImageRef dec = src ? CGImageSourceCreateImageAtIndex(src, 0, NULL) : NULL;
            printf("img alpha-rt src=%08x dec=%08x same=%d\n", td, dec ? digest_image(dec) : 0,
                   dec && digest_image(dec) == td);
            if (dec) CFRelease(dec);
            if (src) CFRelease(src);
            CFRelease(md);
            if (ti) CFRelease(ti);
            CGContextRelease(t);
        }
    }

    /* image sees the context pixels at creation; later context writes must
       not leak into it (copy-on-write snapshot) */
    c = canvas();
    if (c) {
        CGContextSetRGBFillColor(c, 1, 0, 0, 1);
        CGContextFillRect(c, CGRectMake(2, 2, 3, 3));
        CGImageRef snap = image_from(c);
        CGContextSetRGBFillColor(c, 0, 0, 1, 1);
        CGContextFillRect(c, CGRectMake(2, 2, 3, 3));
        uint32_t before = snap ? digest_image(snap) : 0;
        CGImageRef snap2 = image_from(c);
        printf("img snapshot=%08x after-write=%08x changed=%d\n",
               before, snap2 ? digest_image(snap2) : 0,
               before != (snap2 ? digest_image(snap2) : 0));
        if (snap) CFRelease(snap);
        if (snap2) CFRelease(snap2);
        CGContextRelease(c);
    }
}

/* ------------------------------------------- 16-bit / float deep drawing */

static void deep_case(const char *name, size_t bpc, CGColorSpaceRef cs, CGBitmapInfo bi) {
    CGContextRef c = mkctx(5, 3, bpc, cs, bi);
    if (!c) { printf("deep %s ctx=0\n", name); return; }
    CGContextClearRect(c, CGRectMake(0, 0, 5, 3));
    CGContextSetShouldAntialias(c, false);
    CGContextSetAllowsAntialiasing(c, false);
    CGContextSetRGBFillColor(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(0, 0, 2, 2));
    CGContextSetRGBFillColor(c, 0, 1, 0, 0.5);
    CGContextFillRect(c, CGRectMake(2, 1, 2, 1));
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    printf("deep %s bpr=%zu bpp=%zu ai=%u\n", name, bpr, CGBitmapContextGetBitsPerPixel(c),
           (unsigned)CGBitmapContextGetAlphaInfo(c));
    hexbytes(name, CGBitmapContextGetData(c), bpr < 24 ? bpr : 24);
    hexbytes(name, CGBitmapContextGetData(c) + bpr, bpr < 24 ? bpr : 24);
    hexbytes(name, CGBitmapContextGetData(c) + bpr * 2, bpr < 24 ? bpr : 24);
    CGImageRef img = image_from(c);
    printf("deep %s img=%d digest=%08x\n", name, img != NULL, img ? digest_image(img) : 0);
    if (img) {
        printf("deep %s imgfmt bpc=%zu bpp=%zu ai=%u bi=0x%x\n", name,
               CGImageGetBitsPerComponent(img), CGImageGetBitsPerPixel(img),
               (unsigned)CGImageGetAlphaInfo(img), (unsigned)CGImageGetBitmapInfo(img));
        CFRelease(img);
    }
    CGContextRelease(c);
}

static void deep_formats(void) {
    CGColorSpaceRef rgb = devRGB();
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    deep_case("rgba16-16big", 16, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder16Big);
    deep_case("rgba16-default", 16, rgb, kCGImageAlphaPremultipliedLast);
    deep_case("rgba16-16little", 16, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder16Little);
    deep_case("rgba32f-32big", 32, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents | kCGBitmapByteOrder32Big);
    deep_case("rgba32f-32little", 32, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapFloatComponents | kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(rgb);
    CGColorSpaceRelease(gray);
}

/* ------------------------------------------- drawing-time colour conversion */

static void fill_red_and_hex(const char *name, CGColorSpaceRef ctxSpace, CGColorRef color) {
    CGContextRef c = mkctx(2, 2, 8, ctxSpace,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (!c) { printf("conv %s ctx=0\n", name); return; }
    CGContextClearRect(c, CGRectMake(0, 0, 2, 2));
    CGContextSetShouldAntialias(c, false);
    CGContextSetFillColorWithColor(c, color);
    CGContextFillRect(c, CGRectMake(0, 0, 2, 2));
    hexbytes(name, CGBitmapContextGetData(c), 4);
    CGContextRelease(c);
}

static void fill_hex_gray(const char *name, CGColorSpaceRef ctxSpace, CGColorRef color) {
    CGContextRef c = mkctx(2, 2, 8, ctxSpace, kCGImageAlphaNone);
    if (!c) { printf("conv %s ctx=0\n", name); return; }
    CGContextClearRect(c, CGRectMake(0, 0, 2, 2));
    CGContextSetShouldAntialias(c, false);
    CGContextSetFillColorWithColor(c, color);
    CGContextFillRect(c, CGRectMake(0, 0, 2, 2));
    hexbytes(name, CGBitmapContextGetData(c), 4);
    CGContextRelease(c);
}

static void color_conversion(void) {
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorSpaceRef p3 = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
    CGColorSpaceRef lin = CGColorSpaceCreateWithName(kCGColorSpaceLinearSRGB);
    CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef devrgb = devRGB();
    CGFloat red[4] = {1, 0, 0, 1};
    CGFloat mid[4] = {0.25, 0.5, 0.75, 1};
    CGColorRef redSRGB = CGColorCreate(srgb, red);
    CGColorRef redP3 = CGColorCreate(p3, red);
    CGColorRef midSRGB = CGColorCreate(srgb, mid);
    CGColorRef grayHalf = CGColorCreate(gray, (CGFloat[]){0.5, 1});

    fill_red_and_hex("srgb-red-in-p3", p3, redSRGB);
    fill_red_and_hex("p3-red-in-srgb", srgb, redP3);
    fill_red_and_hex("srgb-mid-in-p3", p3, midSRGB);
    fill_red_and_hex("srgb-mid-in-srgb", srgb, midSRGB);
    fill_red_and_hex("srgb-mid-in-linear", lin, midSRGB);
    fill_red_and_hex("gray-half-in-srgb", srgb, grayHalf);
    fill_red_and_hex("srgb-red-in-devrgb", devrgb, redSRGB);
    fill_red_and_hex("p3-red-in-devrgb", devrgb, redP3);
    fill_hex_gray("gray-half-in-gray8", gray, grayHalf);

    CGColorRelease(redSRGB); CGColorRelease(redP3); CGColorRelease(midSRGB); CGColorRelease(grayHalf);
    CGColorSpaceRelease(srgb); CGColorSpaceRelease(p3); CGColorSpaceRelease(lin); CGColorSpaceRelease(gray);
    CGColorSpaceRelease(devrgb);
}

/* ------------------------------------------------------ gradient dithering */

static void gradient_row(const char *name, const CGFloat *comps, size_t ncomp, size_t stops) {
    CGColorSpaceRef rgb = devRGB();
    CGContextRef c = mkctx(17, 1, 8, rgb, kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
    if (!c) { printf("grad %s ctx=0\n", name); CGColorSpaceRelease(rgb); return; }
    CGContextClearRect(c, CGRectMake(0, 0, 17, 1));
    CGFloat locations[4] = {0, 1, 0, 0};
    if (stops == 3) { locations[1] = 0.5; locations[2] = 1; }
    CGGradientRef g = CGGradientCreateWithColorComponents(rgb, comps, locations, stops);
    printf("grad %s g=%d\n", name, g != NULL);
    if (g) {
        CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(17, 0), 0);
        const uint8_t *d = CGBitmapContextGetData(c);
        int monoR = 1, monoG = 1, monoB = 1;
        int prevR = -1, prevG = -1, prevB = -1;
        for (int x = 0; x < 17; x++) {
            int r = d[x * 4], gg = d[x * 4 + 1], b = d[x * 4 + 2];
            if (r < prevR) monoR = 0;
            if (gg < prevG) monoG = 0;
            if (b < prevB) monoB = 0;
            prevR = r; prevG = gg; prevB = b;
        }
        printf("grad %s mono=%d%d%d alpha-ff=%d\n", name, monoR, monoG, monoB, d[8 * 4 + 3] == 255);
        printf("var grad %s ends=%02x%02x%02x-%02x%02x%02x reason=host-gradient-dither\n", name,
               d[0], d[1], d[2], d[16 * 4], d[16 * 4 + 1], d[16 * 4 + 2]);
        CGGradientRelease(g);
    }
    (void)ncomp;
    CGContextRelease(c);
    CGColorSpaceRelease(rgb);
}

static void gradient_dither(void) {
    const CGFloat bw[8] = {0, 0, 0, 1, 1, 1, 1, 1};
    const CGFloat ramp[12] = {0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 1};
    gradient_row("bw", bw, 4, 2);
    gradient_row("ramp3", ramp, 4, 3);
}

/* --------------------------------------------------- provider/image breadth */

static size_t prov_get_bytes(void *info, void *buffer, size_t count) {
    size_t *state = info;
    size_t n = *state < count ? *state : count;
    memset(buffer, 0x23, n);
    *state -= n;
    return n;
}
static off_t prov_skip(void *info, off_t count) { (void)info; return count; }
static void prov_rewind(void *info) { *(size_t *)info = 4; }
static int gReleased = 0;
static void prov_release(void *info) { (void)info; gReleased = 1; }

static const void *prov_byte_pointer(void *info) { return info; }
static void prov_release_byte_pointer(void *info, const void *p) { (void)info; (void)p; }
static size_t prov_bytes_at(void *info, void *buffer, off_t position, size_t count) {
    memcpy(buffer, (const char *)info + position, count);
    return count;
}
static void prov_release_info(void *info) { (void)info; gReleased = 1; }

static void api_breadth(void) {
    static const uint8_t pixels[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    CFDataRef data = CFDataCreate(NULL, pixels, sizeof pixels);
    CGDataProviderRef dp = CGDataProviderCreateWithCFData(data);
    CFDataRef copy = dp ? CGDataProviderCopyData(dp) : NULL;
    printf("api provider-cfdata dp=%d len=%ld copy=%d same=%d\n", dp != NULL,
           copy ? (long)CFDataGetLength(copy) : -1L, copy != NULL,
           copy != NULL && memcmp(CFDataGetBytePtr(copy), pixels, sizeof pixels) == 0);
    if (copy) CFRelease(copy);
    if (dp) CGDataProviderRelease(dp);
    CFRelease(data);

    static const uint8_t direct_data[8] = {10, 20, 30, 40, 50, 60, 70, 80};
    CGDataProviderDirectCallbacks dcb = {0, prov_byte_pointer, prov_release_byte_pointer, prov_bytes_at, prov_release_info};
    CGDataProviderRef direct = CGDataProviderCreateDirect((void *)direct_data, 8, &dcb);
    printf("api provider-direct dp=%d info=%d\n", direct != NULL, direct ? CGDataProviderGetInfo(direct) == direct_data : 0);
    if (direct) {
        CFDataRef dcopy = CGDataProviderCopyData(direct);
        printf("api provider-direct copy=%ld first=%u\n", dcopy ? (long)CFDataGetLength(dcopy) : -1L,
               dcopy && CFDataGetLength(dcopy) ? CFDataGetBytePtr(dcopy)[0] : 0);
        if (dcopy) CFRelease(dcopy);
        CGDataProviderRelease(direct);
    }
    printf("api provider-direct released=%d\n", gReleased);

    size_t left = 4;
    gReleased = 0;
    CGDataProviderSequentialCallbacks scb = {0, prov_get_bytes, prov_skip, prov_rewind, prov_release};
    CGDataProviderRef seq = CGDataProviderCreateSequential(&left, &scb);
    printf("api provider-seq dp=%d info=%d\n", seq != NULL, seq ? CGDataProviderGetInfo(seq) == &left : 0);
    if (seq) {
        CFDataRef scopy = CGDataProviderCopyData(seq);
        printf("api provider-seq copy=%ld all=%u\n", scopy ? (long)CFDataGetLength(scopy) : -1L,
               scopy && CFDataGetLength(scopy) == 4 && CFDataGetBytePtr(scopy)[3] == 0x23);
        if (scopy) CFRelease(scopy);
        CGDataProviderRelease(seq);
    }
    printf("api provider-seq released=%d\n", gReleased);

    CGColorSpaceRef rgb = devRGB();
    CGDataProviderRef imgdp = CGDataProviderCreateWithCFData(CFDataCreate(NULL, pixels, 16));
    CGImageRef img = CGImageCreate(2, 2, 8, 32, 8, rgb,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big, imgdp, NULL, false, kCGRenderingIntentSaturation);
    printf("api image img=%d w=%zu h=%zu bpr=%zu dec=%d interp=%d intent=%d mask=%d\n",
           img != NULL, img ? CGImageGetWidth(img) : 0, img ? CGImageGetHeight(img) : 0,
           img ? CGImageGetBytesPerRow(img) : 0, img && CGImageGetDecode(img) != NULL,
           img ? CGImageGetShouldInterpolate(img) : 0, img ? CGImageGetRenderingIntent(img) : 0,
           img ? CGImageIsMask(img) : 0);
    if (img) {
        printf("api image dp-same=%d cs=%d digest=%08x\n", CGImageGetDataProvider(img) == imgdp,
               CGImageGetColorSpace(img) == rgb, digest_image(img));
        CGImageRef crop = CGImageCreateWithImageInRect(img, CGRectMake(0, 0, 1, 1));
        printf("api crop=%d w=%zu h=%zu\n", crop != NULL, crop ? CGImageGetWidth(crop) : 0,
               crop ? CGImageGetHeight(crop) : 0);
        CGImageRef dup = CGImageCreateCopy(img);
        printf("api copy=%d same-dp=%d\n", dup != NULL, dup ? CGImageGetDataProvider(dup) == imgdp : 0);
        CGImageRef recolored = CGImageCreateCopyWithColorSpace(img, rgb);
        printf("api recolored=%d cs=%d\n", recolored != NULL, recolored ? CGImageGetColorSpace(recolored) == rgb : 0);
        if (crop) CFRelease(crop);
        if (dup) CFRelease(dup);
        if (recolored) CFRelease(recolored);
        CFRelease(img);
    }
    if (imgdp) CGDataProviderRelease(imgdp);
    CGColorSpaceRelease(rgb);

    CGColorSpaceRef named = CGColorSpaceCreateWithName(kCGColorSpaceExtendedSRGB);
    CFStringRef nm = named ? CGColorSpaceCopyName(named) : NULL;
    char buf[128] = {0};
    if (nm) CFStringGetCString(nm, buf, sizeof buf, kCFStringEncodingUTF8);
    printf("api named=%d name=%s model=%d comps=%zu ext=%d\n", named != NULL, buf,
           named ? (int)CGColorSpaceGetModel(named) : -1,
           named ? CGColorSpaceGetNumberOfComponents(named) : 0,
           named ? (int)CGColorSpaceUsesExtendedRange(named) : 0);
    if (nm) CFRelease(nm);
    if (named) CGColorSpaceRelease(named);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("F70-CGPROBE v1\n");
    formats();
    layouts();
    path_aaoff();
    path_aaon();
    clipping();
    transforms();
    dashes();
    shadows();
    gradients();
    deep_formats();
    color_conversion();
    gradient_dither();
    api_breadth();
    img_roundtrip();
    printf("F70-CGPROBE done\n");
    return 0;
}
