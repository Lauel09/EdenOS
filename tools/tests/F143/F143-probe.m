// SPDX-License-Identifier: MPL-2.0
// F143 probe: CoreGraphics offscreen breadth 14 on 16x10 RGBA8 bitmap
// contexts. Fill rules/winding, blend modes, shadows, clipping, gradients,
// images and bitmap contexts, text, path flattening/bbox, colour spaces.
// Fork-per-case so a guest crash in one case does not hide the rest.
// Deterministic output, compared line by line against the macOS host.
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define W 16
#define H 10

/* context helpers -------------------------------------------------------- */

static CGColorSpaceRef srgb(void) {
    return CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
}

static CGContextRef newCtx(void) {
    CGColorSpaceRef s = srgb();
    CGContextRef c = CGBitmapContextCreate(NULL, W, H, 8, 0, s,
                                          (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(s);
    CGContextSetShouldAntialias(c, true);
    return c;
}

static CGContextRef newCtxFmt(size_t w, size_t h, size_t bpc, CGColorSpaceRef cs,
                              CGBitmapInfo info) {
    CGContextRef c = CGBitmapContextCreate(NULL, w, h, bpc, 0, cs, info);
    if (c)
        CGContextSetShouldAntialias(c, true);
    return c;
}

static void setFill(CGContextRef c, CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    CGColorSpaceRef s = srgb();
    CGFloat comps[4] = {r, g, b, a};
    CGColorRef col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetFillColorWithColor(c, col);
    CGColorRelease(col);
}

static void setStroke(CGContextRef c, CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    CGColorSpaceRef s = srgb();
    CGFloat comps[4] = {r, g, b, a};
    CGColorRef col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetStrokeColorWithColor(c, col);
    CGColorRelease(col);
}

static void fillAll(CGContextRef c, CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    setFill(c, r, g, b, a);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
}

/* output helpers --------------------------------------------------------- */

static void dumpRowsN(CGContextRef c, int bpp) {
    unsigned char *d = CGBitmapContextGetData(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int x, y, b;
    if (!d) {
        printf("k data=null\n");
        return;
    }
    for (y = 0; y < H; y++) {
        printf("r%d", y);
        for (x = 0; x < W; x++) {
            unsigned char *p = d + y * bpr + x * bpp;
            printf(" ");
            for (b = 0; b < bpp; b++)
                printf("%02x", p[b]);
        }
        printf("\n");
    }
}

static void dumpRows(CGContextRef c) { dumpRowsN(c, 4); }

static void printRect(const char *key, CGRect r) {
    if (CGRectIsNull(r))
        printf("k %s=null\n", key);
    else if (CGRectIsEmpty(r))
        printf("k %s=empty\n", key);
    else
        printf("k %s=%.3f,%.3f,%.3f,%.3f\n", key, r.origin.x, r.origin.y,
               r.size.width, r.size.height);
}

static void printPoint(const char *key, CGPoint p) {
    printf("k %s=%.3f,%.3f\n", key, p.x, p.y);
}

/* shapes ----------------------------------------------------------------- */

static void addStar(CGContextRef c, CGFloat cx, CGFloat cy, CGFloat ro) {
    int i;
    CGFloat a = -M_PI / 2;
    CGContextMoveToPoint(c, cx + ro * cos(a), cy + ro * sin(a));
    for (i = 1; i <= 5; i++) {
        a = -M_PI / 2 + i * 4 * M_PI / 5;
        CGContextAddLineToPoint(c, cx + ro * cos(a), cy + ro * sin(a));
    }
    CGContextClosePath(c);
}

static void addDonut(CGContextRef c) {
    CGContextAddArc(c, 8, 5, 6, 0, 2 * M_PI, 0);
    CGContextAddArc(c, 8, 5, 3, 0, 2 * M_PI, 1);
}

static void addLoop(CGContextRef c) {
    CGContextMoveToPoint(c, 3, 5);
    CGContextAddCurveToPoint(c, 16, 9, 0, 9, 13, 5);
    CGContextAddCurveToPoint(c, 0, 1, 16, 1, 3, 5);
    CGContextClosePath(c);
}

/* fill rules and winding -------------------------------------------------- */

static void fillStarNz(void) {
    CGContextRef c = newCtx();
    addStar(c, 8, 5, 6);
    setFill(c, 1, 0, 0, 1);
    CGContextFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillStarEo(void) {
    CGContextRef c = newCtx();
    addStar(c, 8, 5, 6);
    setFill(c, 1, 0, 0, 1);
    CGContextEOFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillTwoRectsNz(void) {
    CGContextRef c = newCtx();
    CGContextAddRect(c, CGRectMake(2, 2, 8, 6));
    CGContextAddRect(c, CGRectMake(6, 4, 8, 4));
    setFill(c, 0, 0, 1, 1);
    CGContextFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillTwoRectsRevNz(void) {
    CGContextRef c = newCtx();
    CGContextAddRect(c, CGRectMake(2, 2, 8, 6));
    CGContextMoveToPoint(c, 6, 4);
    CGContextAddLineToPoint(c, 6, 8);
    CGContextAddLineToPoint(c, 14, 8);
    CGContextAddLineToPoint(c, 14, 4);
    CGContextClosePath(c);
    setFill(c, 0, 0, 1, 1);
    CGContextFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillTwoRectsEo(void) {
    CGContextRef c = newCtx();
    CGContextAddRect(c, CGRectMake(2, 2, 8, 6));
    CGContextAddRect(c, CGRectMake(6, 4, 8, 4));
    setFill(c, 0, 0, 1, 1);
    CGContextEOFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillDonutNz(void) {
    CGContextRef c = newCtx();
    addDonut(c);
    setFill(c, 0, 0.5, 0, 1);
    CGContextFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillDonutEo(void) {
    CGContextRef c = newCtx();
    addDonut(c);
    setFill(c, 0, 0.5, 0, 1);
    CGContextEOFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillRectsList(void) {
    CGContextRef c = newCtx();
    CGRect rs[3] = {CGRectMake(1, 1, 6, 5), CGRectMake(5, 3, 6, 5),
                    CGRectMake(9, 1, 6, 5)};
    setFill(c, 0.8, 0.2, 0.1, 1);
    CGContextFillRects(c, rs, 3);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillLoopNz(void) {
    CGContextRef c = newCtx();
    addLoop(c);
    setFill(c, 0.2, 0.2, 0.8, 1);
    CGContextFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillLoopEo(void) {
    CGContextRef c = newCtx();
    addLoop(c);
    setFill(c, 0.2, 0.2, 0.8, 1);
    CGContextEOFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillPathStroke(void) {
    CGContextRef c = newCtx();
    addStar(c, 8, 5, 5);
    setFill(c, 1, 0, 0, 0.7);
    CGContextFillPath(c);
    addStar(c, 8, 5, 5);
    setStroke(c, 0, 0, 1, 1);
    CGContextSetLineWidth(c, 1);
    CGContextStrokePath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void fillCtm(void) {
    CGContextRef c = newCtx();
    CGContextTranslateCTM(c, 3, 2);
    CGContextAddRect(c, CGRectMake(0, 0, 8, 4));
    setFill(c, 1, 0.5, 0, 1);
    CGContextFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

/* blend modes ------------------------------------------------------------ */

static void blendOne(CGBlendMode mode) {
    CGContextRef c = newCtx();
    fillAll(c, 0.8, 0.3, 0.2, 1);
    CGContextSetBlendMode(c, mode);
    setFill(c, 0.3, 0.5, 0.9, 1);
    CGContextFillRect(c, CGRectMake(2, 1, 12, 4));
    CGContextSetAlpha(c, 0.5);
    CGContextFillRect(c, CGRectMake(2, 5, 12, 4));
    dumpRows(c);
    CGContextRelease(c);
}

#define BLEND(name, mode) \
    static void blend_##name(void) { blendOne(kCGBlendMode##mode); }
BLEND(normal, Normal)
BLEND(multiply, Multiply)
BLEND(screen, Screen)
BLEND(overlay, Overlay)
BLEND(darken, Darken)
BLEND(lighten, Lighten)
BLEND(colorDodge, ColorDodge)
BLEND(colorBurn, ColorBurn)
BLEND(softLight, SoftLight)
BLEND(hardLight, HardLight)
BLEND(difference, Difference)
BLEND(exclusion, Exclusion)
BLEND(hue, Hue)
BLEND(saturation, Saturation)
BLEND(color, Color)
BLEND(luminosity, Luminosity)
BLEND(clear, Clear)
BLEND(copy, Copy)
BLEND(sourceIn, SourceIn)
BLEND(sourceOut, SourceOut)
BLEND(sourceAtop, SourceAtop)
BLEND(destOver, DestinationOver)
BLEND(destIn, DestinationIn)
BLEND(destOut, DestinationOut)
BLEND(destAtop, DestinationAtop)
BLEND(xor, XOR)
BLEND(plusDarker, PlusDarker)
BLEND(plusLighter, PlusLighter)

/* shadows ---------------------------------------------------------------- */

static void shadowHardBlack(void) {
    CGContextRef c = newCtx();
    fillAll(c, 0.9, 0.9, 0.9, 1);
    CGContextSetShadow(c, CGSizeMake(2, 1), 0);
    setFill(c, 0, 0, 0.8, 1);
    CGContextFillRect(c, CGRectMake(3, 2, 6, 5));
    dumpRows(c);
    CGContextRelease(c);
}

static void shadowHardColor(void) {
    CGContextRef c = newCtx();
    fillAll(c, 0.9, 0.9, 0.9, 1);
    CGColorSpaceRef s = srgb();
    CGFloat comps[4] = {0, 0, 1, 0.5};
    CGColorRef col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetShadowWithColor(c, CGSizeMake(2, -1), 0, col);
    CGColorRelease(col);
    setFill(c, 1, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(3, 2, 6, 5));
    dumpRows(c);
    CGContextRelease(c);
}

static void shadowBlur2(void) {
    CGContextRef c = newCtx();
    fillAll(c, 0.9, 0.9, 0.9, 1);
    CGContextSetShadow(c, CGSizeMake(1, 1), 2);
    setFill(c, 0, 0.7, 0, 1);
    CGContextFillRect(c, CGRectMake(4, 2, 6, 5));
    dumpRows(c);
    CGContextRelease(c);
}

static void shadowBlur5(void) {
    CGContextRef c = newCtx();
    fillAll(c, 0.9, 0.9, 0.9, 1);
    CGContextSetShadow(c, CGSizeMake(0, 0), 5);
    setFill(c, 0.8, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(5, 3, 5, 4));
    dumpRows(c);
    CGContextRelease(c);
}

static void shadowStroke(void) {
    CGContextRef c = newCtx();
    fillAll(c, 1, 1, 1, 1);
    CGContextSetShadow(c, CGSizeMake(1, 1), 0);
    setStroke(c, 0, 0, 0, 1);
    CGContextSetLineWidth(c, 2);
    CGContextMoveToPoint(c, 2, 2);
    CGContextAddLineToPoint(c, 13, 8);
    CGContextStrokePath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void shadowClipped(void) {
    CGContextRef c = newCtx();
    fillAll(c, 1, 1, 1, 1);
    CGContextClipToRect(c, CGRectMake(0, 0, 10, H));
    CGContextSetShadow(c, CGSizeMake(3, 1), 0);
    setFill(c, 0.2, 0.4, 0.8, 1);
    CGContextFillRect(c, CGRectMake(4, 2, 6, 5));
    dumpRows(c);
    CGContextRelease(c);
}

static void shadowNone(void) {
    CGContextRef c = newCtx();
    fillAll(c, 1, 1, 1, 1);
    CGContextSetShadow(c, CGSizeMake(3, 3), 0);
    CGContextSetShadowWithColor(c, CGSizeMake(0, 0), 0, NULL);
    setFill(c, 0.5, 0, 0.5, 1);
    CGContextFillRect(c, CGRectMake(4, 2, 6, 5));
    dumpRows(c);
    CGContextRelease(c);
}

/* clipping --------------------------------------------------------------- */

static void clipRect(void) {
    CGContextRef c = newCtx();
    CGContextClipToRect(c, CGRectMake(3, 2, 8, 6));
    fillAll(c, 1, 0, 0, 1);
    dumpRows(c);
    CGContextRelease(c);
}

static void clipPath(void) {
    CGContextRef c = newCtx();
    CGContextMoveToPoint(c, 2, 1);
    CGContextAddLineToPoint(c, 13, 2);
    CGContextAddLineToPoint(c, 5, 9);
    CGContextClosePath(c);
    CGContextClip(c);
    fillAll(c, 0, 0.6, 0.2, 1);
    dumpRows(c);
    CGContextRelease(c);
}

static void clipEo(void) {
    CGContextRef c = newCtx();
    addStar(c, 8, 5, 6);
    CGContextEOClip(c);
    fillAll(c, 0, 0.2, 0.8, 1);
    dumpRows(c);
    CGContextRelease(c);
}

static void clipNested(void) {
    CGContextRef c = newCtx();
    CGContextClipToRect(c, CGRectMake(1, 1, 12, 8));
    CGContextClipToRect(c, CGRectMake(5, 0, 8, 7));
    fillAll(c, 0.8, 0.4, 0, 1);
    dumpRows(c);
    CGContextRelease(c);
}

static void clipCtm(void) {
    CGContextRef c = newCtx();
    CGContextTranslateCTM(c, 4, 3);
    CGContextClipToRect(c, CGRectMake(0, 0, 6, 4));
    fillAll(c, 0.5, 0, 0.5, 1);
    dumpRows(c);
    CGContextRelease(c);
}

static void clipSaveRestore(void) {
    CGContextRef c = newCtx();
    CGContextSaveGState(c);
    CGContextClipToRect(c, CGRectMake(0, 0, 8, H));
    fillAll(c, 1, 0, 0, 1);
    CGContextRestoreGState(c);
    setFill(c, 0, 0, 1, 1);
    CGContextFillRect(c, CGRectMake(10, 0, 6, H));
    dumpRows(c);
    CGContextRelease(c);
}

static void clipEmpty(void) {
    CGContextRef c = newCtx();
    CGContextClipToRect(c, CGRectMake(5, 5, 0, 0));
    fillAll(c, 0, 0.8, 0.8, 1);
    dumpRows(c);
    CGContextRelease(c);
}

static CGImageRef grayRampImage(void) {
    static unsigned char px[16 * 10];
    int x, y;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++)
            px[y * W + x] = (unsigned char)(x * 255 / (W - 1));
    CGColorSpaceRef g = CGColorSpaceCreateDeviceGray();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, px, sizeof px, NULL);
    CGImageRef im = CGImageCreate(W, H, 8, 8, W, g, (CGBitmapInfo)kCGImageAlphaNone,
                                 dp, NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(g);
    return im;
}

static void clipMask(void) {
    CGContextRef c = newCtx();
    CGImageRef im = grayRampImage();
    if (!im) {
        printf("k image=null\n");
        CGContextRelease(c);
        return;
    }
    CGContextClipToMask(c, CGRectMake(0, 0, W, H), im);
    fillAll(c, 1, 0, 0, 1);
    dumpRows(c);
    CGImageRelease(im);
    CGContextRelease(c);
}

static void clipBbox(void) {
    CGContextRef c = newCtx();
    CGContextClipToRect(c, CGRectMake(2, 1, 10, 8));
    printRect("bbox1", CGContextGetClipBoundingBox(c));
    CGContextMoveToPoint(c, 4, 0);
    CGContextAddLineToPoint(c, 14, 5);
    CGContextAddLineToPoint(c, 4, 9);
    CGContextClosePath(c);
    CGContextClip(c);
    printRect("bbox2", CGContextGetClipBoundingBox(c));
    CGContextRelease(c);
}

/* gradients -------------------------------------------------------------- */

static CGGradientRef makeGrad(CGColorSpaceRef cs, const CGFloat *comps,
                              const CGFloat *locs, size_t n) {
    return CGGradientCreateWithColorComponents(cs, comps, locs, n);
}

static void gradLin2(void) {
    CGContextRef c = newCtx();
    CGColorSpaceRef s = srgb();
    CGFloat comps[8] = {1, 0, 0, 1, 0, 0, 1, 1};
    CGFloat locs[2] = {0, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 2);
    CGColorSpaceRelease(s);
    CGContextDrawLinearGradient(c, g, CGPointMake(0, 5), CGPointMake(16, 5), 0);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

static void gradLin3(void) {
    CGContextRef c = newCtx();
    CGColorSpaceRef s = srgb();
    CGFloat comps[12] = {1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1};
    CGFloat locs[3] = {0, 0.25, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 3);
    CGColorSpaceRelease(s);
    CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(0, 10), 0);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

static void gradLinOpt(CGGradientDrawingOptions opt) {
    CGContextRef c = newCtx();
    CGColorSpaceRef s = srgb();
    CGFloat comps[8] = {1, 0, 0, 1, 0, 0, 1, 1};
    CGFloat locs[2] = {0, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 2);
    CGColorSpaceRelease(s);
    CGContextDrawLinearGradient(c, g, CGPointMake(4, 5), CGPointMake(12, 5), opt);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

static void gradLinNone(void) { gradLinOpt(0); }
static void gradLinBefore(void) { gradLinOpt(kCGGradientDrawsBeforeStartLocation); }
static void gradLinAfter(void) { gradLinOpt(kCGGradientDrawsAfterEndLocation); }
static void gradLinBoth(void) { gradLinOpt(kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation); }

static void gradRadial(void) {
    CGContextRef c = newCtx();
    CGColorSpaceRef s = srgb();
    CGFloat comps[8] = {1, 1, 0, 1, 0, 0, 0.5, 1};
    CGFloat locs[2] = {0, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 2);
    CGColorSpaceRelease(s);
    CGContextDrawRadialGradient(c, g, CGPointMake(8, 5), 0, CGPointMake(8, 5), 8, 0);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

static void gradRadialInner(void) {
    CGContextRef c = newCtx();
    CGColorSpaceRef s = srgb();
    CGFloat comps[12] = {1, 0, 0, 1, 1, 1, 1, 1, 0, 0, 1, 1};
    CGFloat locs[3] = {0, 0.5, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 3);
    CGColorSpaceRelease(s);
    CGContextDrawRadialGradient(c, g, CGPointMake(6, 4), 2, CGPointMake(8, 5), 8, 0);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

static void gradRadialExt(void) {
    CGContextRef c = newCtx();
    CGColorSpaceRef s = srgb();
    CGFloat comps[8] = {1, 0, 0, 1, 0, 0, 1, 1};
    CGFloat locs[2] = {0, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 2);
    CGColorSpaceRelease(s);
    CGContextDrawRadialGradient(c, g, CGPointMake(8, 5), 2, CGPointMake(8, 5), 4,
                               kCGGradientDrawsBeforeStartLocation |
                                   kCGGradientDrawsAfterEndLocation);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

static void gradGray(void) {
    CGContextRef c = newCtx();
    CGColorSpaceRef s = CGColorSpaceCreateDeviceGray();
    CGFloat comps[4] = {0, 1, 1, 1};
    CGFloat locs[2] = {0, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 2);
    CGColorSpaceRelease(s);
    CGContextDrawLinearGradient(c, g, CGPointMake(2, 0), CGPointMake(2, 10), 0);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

static void gradClipped(void) {
    CGContextRef c = newCtx();
    CGContextMoveToPoint(c, 2, 1);
    CGContextAddLineToPoint(c, 13, 2);
    CGContextAddLineToPoint(c, 5, 9);
    CGContextClosePath(c);
    CGContextClip(c);
    CGColorSpaceRef s = srgb();
    CGFloat comps[8] = {0, 1, 0, 1, 1, 0, 0, 1};
    CGFloat locs[2] = {0, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 2);
    CGColorSpaceRelease(s);
    CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(16, 10), 0);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

static void gradAlpha(void) {
    CGContextRef c = newCtx();
    fillAll(c, 0, 0, 0, 1);
    CGColorSpaceRef s = srgb();
    CGFloat comps[8] = {1, 1, 1, 0.5, 0, 0.5, 1, 1};
    CGFloat locs[2] = {0, 1};
    CGGradientRef g = makeGrad(s, comps, locs, 2);
    CGColorSpaceRelease(s);
    CGContextDrawLinearGradient(c, g, CGPointMake(0, 0), CGPointMake(0, 10), 0);
    CGGradientRelease(g);
    dumpRows(c);
    CGContextRelease(c);
}

/* images and bitmap contexts --------------------------------------------- */

static const unsigned char kImg4[4 * 4 * 4] = {
    255, 0, 0, 255,   128, 0, 0, 128,   0, 255, 0, 255,   0, 128, 0, 128,
    0, 0, 255, 255,   0, 0, 128, 128,   255, 255, 255, 255,  128, 128, 128, 128,
    255, 255, 0, 255,  128, 128, 0, 128,  0, 255, 255, 255,  0, 128, 128, 128,
    255, 0, 255, 255, 128, 0, 128, 128,  64, 64, 64, 255,   0, 0, 0, 0};

static CGImageRef image4x4(void) {
    CGColorSpaceRef s = srgb();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, kImg4, sizeof kImg4, NULL);
    CGImageRef im = CGImageCreate(4, 4, 8, 32, 16, s,
                                 (CGBitmapInfo)kCGImageAlphaPremultipliedLast, dp,
                                 NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(s);
    return im;
}

static void imgDrawWith(CGInterpolationQuality q, CGFloat alpha) {
    CGContextRef c = newCtx();
    CGImageRef im = image4x4();
    if (!im) {
        printf("k image=null\n");
        CGContextRelease(c);
        return;
    }
    if (q >= 0)
        CGContextSetInterpolationQuality(c, q);
    if (alpha >= 0)
        CGContextSetAlpha(c, alpha);
    CGContextDrawImage(c, CGRectMake(2, 1, 12, 8), im);
    CGImageRelease(im);
    dumpRows(c);
    CGContextRelease(c);
}

static void imgDraw(void) { imgDrawWith(-1, -1); }
static void imgInterpNone(void) { imgDrawWith(kCGInterpolationNone, -1); }
static void imgInterpLow(void) { imgDrawWith(kCGInterpolationLow, -1); }
static void imgInterpHigh(void) { imgDrawWith(kCGInterpolationHigh, -1); }
static void imgAlpha(void) { imgDrawWith(-1, 0.5); }

static void imgFlip(void) {
    CGContextRef c = newCtx();
    CGImageRef im = image4x4();
    if (!im) {
        printf("k image=null\n");
        CGContextRelease(c);
        return;
    }
    CGContextTranslateCTM(c, 0, H);
    CGContextScaleCTM(c, 1, -1);
    CGContextDrawImage(c, CGRectMake(2, 1, 12, 8), im);
    CGImageRelease(im);
    dumpRows(c);
    CGContextRelease(c);
}

static void imgRoundtrip(void) {
    CGColorSpaceRef s = srgb();
    CGContextRef a = CGBitmapContextCreate(NULL, 6, 4, 8, 0, s,
                                          (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(s);
    setFill(a, 0.2, 0.7, 0.3, 1);
    CGContextFillRect(a, CGRectMake(0, 0, 3, 4));
    setFill(a, 0.9, 0.1, 0.5, 0.5);
    CGContextFillRect(a, CGRectMake(2, 1, 4, 3));
    CGImageRef im = CGBitmapContextCreateImage(a);
    CGContextRelease(a);
    CGContextRef c = newCtx();
    CGContextDrawImage(c, CGRectMake(1, 0, 12, 8), im);
    CGImageRelease(im);
    dumpRows(c);
    CGContextRelease(c);
}

static void imgAltFormat(CGBitmapInfo info, CGFloat r, CGFloat g, CGFloat b,
                        CGFloat alpha) {
    CGColorSpaceRef s = srgb();
    CGContextRef ac = CGBitmapContextCreate(NULL, 8, 8, 8, 0, s, info);
    CGColorSpaceRelease(s);
    if (!ac) {
        printf("k ctx=null\n");
        return;
    }
    setFill(ac, r, g, b, alpha);
    CGContextFillRect(ac, CGRectMake(0, 0, 8, 8));
    CGImageRef im = CGBitmapContextCreateImage(ac);
    CGContextRelease(ac);
    CGContextRef c = newCtx();
    CGContextDrawImage(c, CGRectMake(0, 0, W, H), im);
    CGImageRelease(im);
    dumpRows(c);
    CGContextRelease(c);
}

static void imgNoSkip(void) {
    imgAltFormat((CGBitmapInfo)kCGImageAlphaNoneSkipLast, 0.8, 0.4, 0.1, 1);
}

static void imgPremulFirst(void) {
    imgAltFormat((CGBitmapInfo)kCGImageAlphaPremultipliedFirst, 0.2, 0.4, 0.9, 0.5);
}

static void imgGray(void) {
    CGColorSpaceRef g = CGColorSpaceCreateDeviceGray();
    CGContextRef c = newCtxFmt(W, H, 8, g, (CGBitmapInfo)kCGImageAlphaNone);
    CGColorSpaceRelease(g);
    if (!c) {
        printf("k ctx=null\n");
        return;
    }
    CGColorSpaceRef s = CGColorSpaceCreateDeviceGray();
    CGFloat comps[2] = {0.25, 1};
    CGColorRef col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetFillColorWithColor(c, col);
    CGColorRelease(col);
    CGContextFillRect(c, CGRectMake(0, 0, 8, H));
    comps[0] = 0.75;
    s = CGColorSpaceCreateDeviceGray();
    col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetFillColorWithColor(c, col);
    CGColorRelease(col);
    CGContextFillRect(c, CGRectMake(8, 2, 8, 4));
    dumpRowsN(c, 1);
    CGContextRelease(c);
}

static void imgCreateData(void) {
    static const unsigned char px[2 * 2 * 4] = {255, 0, 0, 255, 0, 255, 0, 255,
                                                0, 0, 255, 255, 255, 255, 0, 255};
    CGColorSpaceRef s = srgb();
    CGDataProviderRef dp = CGDataProviderCreateWithData(NULL, px, sizeof px, NULL);
    CGImageRef im = CGImageCreate(2, 2, 8, 32, 8, s,
                                 (CGBitmapInfo)kCGImageAlphaPremultipliedLast, dp,
                                 NULL, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(dp);
    CGColorSpaceRelease(s);
    CGContextRef c = newCtx();
    CGContextDrawImage(c, CGRectMake(0, 0, W, H), im);
    CGImageRelease(im);
    dumpRows(c);
    CGContextRelease(c);
}

/* text -------------------------------------------------------------------- */

static void textShow(void) {
    CGContextRef c = newCtx();
    fillAll(c, 1, 1, 1, 1);
    CGContextSelectFont(c, "Helvetica", 12, kCGEncodingMacRoman);
    setFill(c, 0, 0, 0, 1);
    CGContextShowTextAtPoint(c, 1, 3, "Ag", 2);
    dumpRows(c);
    CGContextRelease(c);
}

static void textModeStroke(void) {
    CGContextRef c = newCtx();
    fillAll(c, 1, 1, 1, 1);
    CGContextSelectFont(c, "Helvetica", 12, kCGEncodingMacRoman);
    CGContextSetTextDrawingMode(c, kCGTextStroke);
    CGContextSetLineWidth(c, 0.5);
    setStroke(c, 0, 0, 0, 1);
    CGContextShowTextAtPoint(c, 1, 3, "Hi", 2);
    dumpRows(c);
    CGContextRelease(c);
}

static void textGlyphs(void) {
    CGContextRef c = newCtx();
    fillAll(c, 1, 1, 1, 1);
    CGFontRef f = CGFontCreateWithFontName(CFSTR("Helvetica"));
    if (!f) {
        printf("k font=null\n");
        CGContextRelease(c);
        return;
    }
    CGContextSetFont(c, f);
    CGContextSetFontSize(c, 10);
    CGGlyph gl[2];
    gl[0] = CGFontGetGlyphWithGlyphName(f, CFSTR("A"));
    gl[1] = CGFontGetGlyphWithGlyphName(f, CFSTR("g"));
    printf("k glyphs=%u,%u\n", (unsigned)gl[0], (unsigned)gl[1]);
    setFill(c, 0, 0, 0, 1);
    CGContextShowGlyphsAtPoint(c, 2, 3, gl, 2);
    CGFontRelease(f);
    dumpRows(c);
    CGContextRelease(c);
}

static void textPos(void) {
    CGContextRef c = newCtx();
    CGContextSelectFont(c, "Helvetica", 12, kCGEncodingMacRoman);
    CGContextShowTextAtPoint(c, 2, 3, "abc", 3);
    printPoint("pos1", CGContextGetTextPosition(c));
    CGContextSetTextMatrix(c, CGAffineTransformMakeScale(2, 2));
    CGContextShowTextAtPoint(c, 1, 1, "x", 1);
    printPoint("pos2", CGContextGetTextPosition(c));
    CGContextRelease(c);
}

/* path flattening / bbox --------------------------------------------------- */

static void elemAppend(void *info, const CGPathElement *e) {
    int *count = (int *)info;
    int i, n = 0;
    printf("k e%d type=%d", (*count)++, (int)e->type);
    if (e->type == kCGPathElementAddQuadCurveToPoint)
        n = 2;
    else if (e->type == kCGPathElementAddCurveToPoint)
        n = 3;
    else if (e->type != kCGPathElementCloseSubpath)
        n = 1;
    for (i = 0; i < n; i++)
        printf(" p%d=%.3f,%.3f", i, e->points[i].x, e->points[i].y);
    printf("\n");
}

static void applyPath(CGPathRef p) {
    int n = 0;
    CGPathApply(p, &n, elemAppend);
}

static CGMutablePathRef makeCurvePath(void) {
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 2, 2);
    CGPathAddLineToPoint(p, NULL, 10, 2);
    CGPathAddQuadCurveToPoint(p, NULL, 12, 8, 5, 5);
    CGPathAddCurveToPoint(p, NULL, 1, 9, 14, 9, 8, 6);
    CGPathCloseSubpath(p);
    return p;
}

static void pathBboxLines(void) {
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathMoveToPoint(p, NULL, 2, 3);
    CGPathAddLineToPoint(p, NULL, 12, 3);
    CGPathAddLineToPoint(p, NULL, 5, 8);
    printRect("bbox", CGPathGetBoundingBox(p));
    printRect("pathbbox", CGPathGetPathBoundingBox(p));
    CGPathRelease(p);
}

static void pathBboxCurve(void) {
    CGMutablePathRef p = makeCurvePath();
    printRect("bbox", CGPathGetBoundingBox(p));
    printRect("pathbbox", CGPathGetPathBoundingBox(p));
    CGPathRelease(p);
}

static void pathBboxArc(void) {
    CGContextRef c = newCtx();
    CGContextAddArc(c, 8, 5, 5, 0, 2 * M_PI, 0);
    printRect("ctxbbox", CGContextGetPathBoundingBox(c));
    CGPathRef p = CGContextCopyPath(c);
    printRect("copybbox", CGPathGetBoundingBox(p));
    printRect("copypathbbox", CGPathGetPathBoundingBox(p));
    CGPathRelease(p);
    CGContextRelease(c);
}

static void pathElements(void) {
    CGMutablePathRef p = makeCurvePath();
    applyPath(p);
    CGPathRelease(p);
}

static void pathTransform(void) {
    CGMutablePathRef p = makeCurvePath();
    CGAffineTransform t = CGAffineTransformMakeScale(2, 3);
    t = CGAffineTransformTranslate(t, 1, -1);
    CGPathRef q = CGPathCreateCopyByTransformingPath(p, &t);
    applyPath(q);
    printRect("bbox", CGPathGetBoundingBox(q));
    CGPathRelease(q);
    CGPathRelease(p);
}

static void pathContains(void) {
    CGMutablePathRef p = CGPathCreateMutable();
    CGPathAddRect(p, NULL, CGRectMake(2, 2, 6, 6));
    CGPathAddRect(p, NULL, CGRectMake(6, 4, 8, 4));
    CGPoint pts[5] = {{1, 1}, {3, 3}, {7, 5}, {8, 5}, {12, 6}};
    int i, eo;
    for (eo = 0; eo <= 1; eo++)
        for (i = 0; i < 5; i++) {
            bool in = CGPathContainsPoint(p, NULL, pts[i], eo ? true : false);
            printf("k eo%d p%d=%d\n", eo, i, in ? 1 : 0);
        }
    CGPathRelease(p);
}

static void pathCurrent(void) {
    CGMutablePathRef p = CGPathCreateMutable();
    printPoint("start", CGPathGetCurrentPoint(p));
    CGPathMoveToPoint(p, NULL, 3, 4);
    printPoint("move", CGPathGetCurrentPoint(p));
    CGPathAddLineToPoint(p, NULL, 9, 4);
    printPoint("line", CGPathGetCurrentPoint(p));
    CGPathAddCurveToPoint(p, NULL, 1, 9, 14, 9, 6, 2);
    printPoint("curve", CGPathGetCurrentPoint(p));
    CGPathCloseSubpath(p);
    printPoint("close", CGPathGetCurrentPoint(p));
    CGPathRelease(p);
}

static void pathAddPath(void) {
    CGMutablePathRef a = CGPathCreateMutable();
    CGPathAddRect(a, NULL, CGRectMake(1, 1, 4, 4));
    CGMutablePathRef b = CGPathCreateMutable();
    CGPathAddEllipseInRect(b, NULL, CGRectMake(5, 3, 8, 6));
    CGPathAddPath(a, NULL, b);
    printRect("bbox", CGPathGetBoundingBox(a));
    printRect("pathbbox", CGPathGetPathBoundingBox(a));
    CGPathRelease(a);
    CGPathRelease(b);
}

static void pathEmpty(void) {
    CGMutablePathRef p = CGPathCreateMutable();
    printRect("bbox", CGPathGetBoundingBox(p));
    printRect("pathbbox", CGPathGetPathBoundingBox(p));
    CGPathRelease(p);
    CGContextRef c = newCtx();
    printRect("ctxbbox", CGContextGetPathBoundingBox(c));
    CGContextFillPath(c);
    dumpRows(c);
    CGContextRelease(c);
}

static void pathCtxBbox(void) {
    CGContextRef c = newCtx();
    CGContextMoveToPoint(c, 2, 2);
    CGContextAddLineToPoint(c, 13, 2);
    CGContextAddCurveToPoint(c, 16, 8, 0, 8, 7, 6);
    printRect("ctxbbox", CGContextGetPathBoundingBox(c));
    CGPathRef p = CGContextCopyPath(c);
    applyPath(p);
    printRect("copybbox", CGPathGetBoundingBox(p));
    CGPathRelease(p);
    CGContextRelease(c);
}

/* colour spaces and conversion ------------------------------------------- */

static const char *modelName(CGColorSpaceModel m) {
    switch (m) {
    case kCGColorSpaceModelMonochrome: return "mono";
    case kCGColorSpaceModelRGB: return "rgb";
    case kCGColorSpaceModelCMYK: return "cmyk";
    case kCGColorSpaceModelLab: return "lab";
    case kCGColorSpaceModelDeviceN: return "devicen";
    case kCGColorSpaceModelIndexed: return "indexed";
    case kCGColorSpaceModelPattern: return "pattern";
    case kCGColorSpaceModelXYZ: return "xyz";
    default: return "unknown";
    }
}

static void printSpace(const char *key, CGColorSpaceRef cs) {
    if (!cs) {
        printf("k %s=null\n", key);
        return;
    }
    CFStringRef n = CGColorSpaceCopyName(cs);
    char buf[128] = "-";
    if (n) {
        if (!CFStringGetCString(n, buf, sizeof buf, kCFStringEncodingUTF8))
            snprintf(buf, sizeof buf, "?");
        CFRelease(n);
    }
    printf("k %s name=%s model=%d(%s) comps=%zu out=%d\n", key, buf,
           (int)CGColorSpaceGetModel(cs), modelName(CGColorSpaceGetModel(cs)),
           CGColorSpaceGetNumberOfComponents(cs),
           CGColorSpaceSupportsOutput(cs) ? 1 : 0);
}

static void csModels(void) {
    const struct {
        const char *k;
        CFStringRef name;
    } list[] = {{"srgb", kCGColorSpaceSRGB},
                {"gray22", kCGColorSpaceGenericGrayGamma2_2},
                {"p3", kCGColorSpaceDisplayP3},
                {"cmyk", kCGColorSpaceGenericCMYK},
                {"lab", kCGColorSpaceGenericLab},
                {"xyz", kCGColorSpaceGenericXYZ}};
    size_t i;
    for (i = 0; i < sizeof list / sizeof list[0]; i++) {
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(list[i].name);
        printSpace(list[i].k, cs);
        if (cs)
            CGColorSpaceRelease(cs);
    }
    CGColorSpaceRef d = CGColorSpaceCreateDeviceRGB();
    printSpace("device-rgb", d);
    CGColorSpaceRelease(d);
    d = CGColorSpaceCreateDeviceGray();
    printSpace("device-gray", d);
    CGColorSpaceRelease(d);
    d = CGColorSpaceCreateDeviceCMYK();
    printSpace("device-cmyk", d);
    CGColorSpaceRelease(d);
}

static void csColorSrgb(void) {
    CGColorSpaceRef s = srgb();
    CGFloat comps[4] = {0.1, 0.2, 0.3, 0.4};
    CGColorRef col = CGColorCreate(s, comps);
    printf("k ncomp=%zu\n", CGColorGetNumberOfComponents(col));
    printSpace("space", CGColorGetColorSpace(col));
    CGColorRelease(col);
    CGColorSpaceRelease(s);
}

static void csColorGray(void) {
    CGColorRef col = CGColorCreateGenericGray(0.25, 0.75);
    printf("k ncomp=%zu\n", CGColorGetNumberOfComponents(col));
    printSpace("space", CGColorGetColorSpace(col));
    CGColorRelease(col);
}

static void csGrayDraw(void) {
    CGColorSpaceRef g = CGColorSpaceCreateDeviceGray();
    CGContextRef c = newCtxFmt(W, H, 8, g, (CGBitmapInfo)kCGImageAlphaNone);
    CGColorSpaceRelease(g);
    if (!c) {
        printf("k ctx=null\n");
        return;
    }
    CGFloat comps[2] = {0.25, 1};
    CGColorSpaceRef s = CGColorSpaceCreateDeviceGray();
    CGColorRef col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetFillColorWithColor(c, col);
    CGColorRelease(col);
    CGContextFillRect(c, CGRectMake(0, 0, 5, H));
    comps[0] = 0.5;
    s = CGColorSpaceCreateDeviceGray();
    col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetFillColorWithColor(c, col);
    CGColorRelease(col);
    CGContextFillRect(c, CGRectMake(5, 0, 5, H));
    comps[0] = 1;
    s = CGColorSpaceCreateDeviceGray();
    col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetFillColorWithColor(c, col);
    CGColorRelease(col);
    CGContextFillRect(c, CGRectMake(10, 3, 6, 4));
    dumpRowsN(c, 1);
    CGContextRelease(c);
}

static void csCmykOnRgb(void) {
    CGContextRef c = newCtx();
    CGColorRef col = CGColorCreateGenericCMYK(0.1, 0.5, 0.8, 0.2, 1);
    CGContextSetFillColorWithColor(c, col);
    CGColorRelease(col);
    CGContextFillRect(c, CGRectMake(0, 0, W, H));
    dumpRows(c);
    CGContextRelease(c);
}

static void csIndexed(void) {
    static const unsigned char table[12] = {255, 0, 0, 0, 255, 0, 0, 0, 255,
                                           255, 255, 255};
    CGColorSpaceRef base = CGColorSpaceCreateDeviceRGB();
    CGColorSpaceRef idx = CGColorSpaceCreateIndexed(base, 3, table);
    CGColorSpaceRelease(base);
    printSpace("indexed", idx);
    CGFloat comps[1] = {2};
    CGColorRef col = CGColorCreate(idx, comps);
    printf("k ncomp=%zu\n", CGColorGetNumberOfComponents(col));
    CGColorRelease(col);
    CGColorSpaceRelease(idx);
}

static void csConvertGrayRgb(void) {
    CGColorSpaceRef g = CGColorSpaceCreateDeviceGray();
    CGColorSpaceRef s = srgb();
    CGColorConversionInfoRef info = CGColorConversionInfoCreate(g, s);
    CGColorSpaceRelease(g);
    CGColorSpaceRelease(s);
    if (!info) {
        printf("k info=null\n");
        return;
    }
    unsigned char src[4] = {0, 85, 170, 255};
    unsigned char dst[16];
    memset(dst, 0, sizeof dst);
    CGColorBufferFormat sf = {0, (CGBitmapInfo)kCGImageAlphaNone, 8, 8, 4};
    CGColorBufferFormat df = {0, (CGBitmapInfo)kCGImageAlphaPremultipliedLast, 8, 32, 16};
    bool ok = CGColorConversionInfoConvertData(info, 4, 1, dst, df, src, sf, NULL);
    printf("k ok=%d\n", ok ? 1 : 0);
    printf("k dst=%02x%02x%02x%02x %02x%02x%02x%02x %02x%02x%02x%02x %02x%02x%02x%02x\n",
           dst[0], dst[1], dst[2], dst[3], dst[4], dst[5], dst[6], dst[7], dst[8],
           dst[9], dst[10], dst[11], dst[12], dst[13], dst[14], dst[15]);
    CFRelease(info);
}

static void csConvertInfo(void) {
    CGColorSpaceRef s = srgb();
    CGColorSpaceRef g = CGColorSpaceCreateDeviceGray();
    CGColorConversionInfoRef info = CGColorConversionInfoCreate(s, g);
    CGColorSpaceRelease(s);
    CGColorSpaceRelease(g);
    printf("k info=%d\n", info ? 1 : 0);
    if (info)
        CFRelease(info);
}

/* bitmap context facts ---------------------------------------------------- */

static void bmInfo(void) {
    CGContextRef c = newCtx();
    CGColorSpaceRef cs = CGBitmapContextGetColorSpace(c);
    printf("k w=%zu h=%zu bpc=%zu bpp=%zu bpr=%zu alpha=%d info=%u data=%d\n",
           CGBitmapContextGetWidth(c), CGBitmapContextGetHeight(c),
           CGBitmapContextGetBitsPerComponent(c), CGBitmapContextGetBitsPerPixel(c),
           CGBitmapContextGetBytesPerRow(c), (int)CGBitmapContextGetAlphaInfo(c),
           (unsigned)CGBitmapContextGetBitmapInfo(c),
           CGBitmapContextGetData(c) ? 1 : 0);
    printSpace("space", cs);
    CGContextRelease(c);
}

static void bmImageRoundtrip(void) {
    CGContextRef c = newCtx();
    fillAll(c, 0.5, 0.2, 0.8, 1);
    CGImageRef im = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    printf("k w=%zu h=%zu bpc=%zu bpp=%zu alpha=%d info=%u\n", CGImageGetWidth(im),
           CGImageGetHeight(im), CGImageGetBitsPerComponent(im),
           CGImageGetBitsPerPixel(im), (int)CGImageGetAlphaInfo(im),
           (unsigned)CGImageGetBitmapInfo(im));
    CGContextRef d = newCtx();
    CGContextDrawImage(d, CGRectMake(0, 0, W, H), im);
    CGImageRelease(im);
    dumpRows(d);
    CGContextRelease(d);
}

/* case table -------------------------------------------------------------- */

typedef void (*CaseFn)(void);
typedef struct {
    const char *name;
    CaseFn fn;
} Case;

#define CASE(fn) {#fn, fn}
#define BLENDCASE(name) {"blend-" #name, blend_##name}

static const Case kCases[] = {
    CASE(fillStarNz), CASE(fillStarEo), CASE(fillTwoRectsNz),
    CASE(fillTwoRectsRevNz), CASE(fillTwoRectsEo), CASE(fillDonutNz),
    CASE(fillDonutEo), CASE(fillRectsList), CASE(fillLoopNz), CASE(fillLoopEo),
    CASE(fillPathStroke), CASE(fillCtm),

    BLENDCASE(normal), BLENDCASE(multiply), BLENDCASE(screen), BLENDCASE(overlay),
    BLENDCASE(darken), BLENDCASE(lighten), BLENDCASE(colorDodge),
    BLENDCASE(colorBurn), BLENDCASE(softLight), BLENDCASE(hardLight),
    BLENDCASE(difference), BLENDCASE(exclusion), BLENDCASE(hue),
    BLENDCASE(saturation), BLENDCASE(color), BLENDCASE(luminosity),
    BLENDCASE(clear), BLENDCASE(copy), BLENDCASE(sourceIn),
    BLENDCASE(sourceOut), BLENDCASE(sourceAtop), BLENDCASE(destOver),
    BLENDCASE(destIn), BLENDCASE(destOut), BLENDCASE(destAtop), BLENDCASE(xor),
    BLENDCASE(plusDarker), BLENDCASE(plusLighter),

    CASE(shadowHardBlack), CASE(shadowHardColor), CASE(shadowBlur2),
    CASE(shadowBlur5), CASE(shadowStroke), CASE(shadowClipped),
    CASE(shadowNone),

    CASE(clipRect), CASE(clipPath), CASE(clipEo), CASE(clipNested),
    CASE(clipCtm), CASE(clipSaveRestore), CASE(clipEmpty), CASE(clipMask),
    CASE(clipBbox),

    CASE(gradLin2), CASE(gradLin3), CASE(gradLinNone), CASE(gradLinBefore),
    CASE(gradLinAfter), CASE(gradLinBoth), CASE(gradRadial),
    CASE(gradRadialInner), CASE(gradRadialExt), CASE(gradGray),
    CASE(gradClipped), CASE(gradAlpha),

    CASE(imgDraw), CASE(imgInterpNone), CASE(imgInterpLow),
    CASE(imgInterpHigh), CASE(imgAlpha), CASE(imgFlip), CASE(imgRoundtrip),
    CASE(imgNoSkip), CASE(imgPremulFirst), CASE(imgGray), CASE(imgCreateData),

    CASE(textShow), CASE(textModeStroke), CASE(textGlyphs), CASE(textPos),

    CASE(pathBboxLines), CASE(pathBboxCurve), CASE(pathBboxArc),
    CASE(pathElements), CASE(pathTransform), CASE(pathContains),
    CASE(pathCurrent), CASE(pathAddPath), CASE(pathEmpty), CASE(pathCtxBbox),

    CASE(csModels), CASE(csColorSrgb), CASE(csColorGray), CASE(csGrayDraw),
    CASE(csCmykOnRgb), CASE(csIndexed), CASE(csConvertGrayRgb),
    CASE(csConvertInfo),

    CASE(bmInfo), CASE(bmImageRoundtrip),
};

int main(void) {
    size_t i;
    for (i = 0; i < sizeof kCases / sizeof kCases[0]; i++) {
        pid_t pid;
        int st = 0;
        printf("sec %s\n", kCases[i].name);
        fflush(stdout);
        pid = fork();
        if (pid == 0) {
            alarm(10);
            kCases[i].fn();
            fflush(stdout);
            _exit(0);
        }
        if (pid < 0) {
            printf("CRASH %s fork\n", kCases[i].name);
            continue;
        }
        waitpid(pid, &st, 0);
        if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
            printf("CRASH %s sig=%d rc=%d\n", kCases[i].name,
                   WIFSIGNALED(st) ? WTERMSIG(st) : 0,
                   WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    }
    return 0;
}
