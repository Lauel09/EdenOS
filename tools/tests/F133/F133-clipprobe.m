// SPDX-License-Identifier: MPL-2.0
// F133 probe: CGContext clipping on offscreen bitmap contexts.
// Deterministic output, compared line by line against the macOS host.
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define SIDE 8

static CGColorSpaceRef srgb(void) {
    return CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
}

static CGContextRef newCtx(void) {
    CGColorSpaceRef s = srgb();
    CGContextRef c = CGBitmapContextCreate(NULL, SIDE, SIDE, 8, 0, s,
                                          kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(s);
    return c;
}

static void fillAll(CGContextRef c, double r, double g, double b, double a) {
    CGColorSpaceRef s = srgb();
    CGFloat comps[4] = {(CGFloat)r, (CGFloat)g, (CGFloat)b, (CGFloat)a};
    CGColorRef col = CGColorCreate(s, comps);
    CGColorSpaceRelease(s);
    CGContextSetFillColorWithColor(c, col);
    CGContextFillRect(c, CGRectMake(0, 0, SIDE, SIDE));
    CGColorRelease(col);
}

static void printBBox(CGContextRef c) {
    CGRect r = CGContextGetClipBoundingBox(c);
    if (CGRectIsNull(r))
        printf("bbox null\n");
    else if (CGRectIsEmpty(r))
        printf("bbox empty %.3f %.3f %.3f %.3f\n", r.origin.x, r.origin.y,
               r.size.width, r.size.height);
    else
        printf("bbox %.3f %.3f %.3f %.3f\n", r.origin.x, r.origin.y,
               r.size.width, r.size.height);
}

static void dump(CGContextRef c, const char *name) {
    unsigned char *d = CGBitmapContextGetData(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int x, y;
    printf("sec %s\n", name);
    printBBox(c);
    for (y = 0; y < SIDE; y++) {
        printf("r%d", y);
        for (x = 0; x < SIDE; x++) {
            unsigned char *p = d + y * bpr + x * 4;
            printf(" %02x%02x%02x%02x", p[0], p[1], p[2], p[3]);
        }
        printf("\n");
    }
}

static void begin(CGContextRef c, const char *name) {
    CGContextResetClip(c);
    CGContextClearRect(c, CGRectMake(0, 0, SIDE, SIDE));
    (void)name;
}

/* sections ---------------------------------------------------------------- */

static void secPlain(void) {
    CGContextRef c = newCtx();
    begin(c, "plain");
    fillAll(c, 1, 0, 0, 1);
    dump(c, "plain");
    CGContextRelease(c);
}

static void secRect(void) {
    CGContextRef c = newCtx();
    begin(c, "rect");
    CGContextClipToRect(c, CGRectMake(2, 2, 4, 4));
    fillAll(c, 1, 0, 0, 1);
    dump(c, "rect");
    CGContextRelease(c);
}

static void secNested(void) {
    CGContextRef c = newCtx();
    begin(c, "nested");
    CGContextClipToRect(c, CGRectMake(2, 2, 4, 4));
    CGContextClipToRect(c, CGRectMake(3, 3, 4, 4));
    fillAll(c, 1, 0, 0, 1);
    dump(c, "nested");
    CGContextRelease(c);
}

static void secSaveRestore(void) {
    CGContextRef c = newCtx();
    begin(c, "save-restore");
    CGContextSaveGState(c);
    CGContextClipToRect(c, CGRectMake(1, 1, 3, 3));
    CGContextRestoreGState(c);
    fillAll(c, 1, 0, 0, 1);
    dump(c, "save-restore");
    CGContextRelease(c);
}

static void secReset(void) {
    CGContextRef c = newCtx();
    begin(c, "reset");
    CGContextClipToRect(c, CGRectMake(1, 1, 3, 3));
    CGContextResetClip(c);
    fillAll(c, 1, 0, 0, 1);
    dump(c, "reset");
    CGContextRelease(c);
}

static void addTriangle(CGContextRef c) {
    CGContextBeginPath(c);
    CGContextMoveToPoint(c, 1, 1);
    CGContextAddLineToPoint(c, 7, 1);
    CGContextAddLineToPoint(c, 1, 7);
    CGContextClosePath(c);
}

static void secPathTriangle(void) {
    CGContextRef c = newCtx();
    begin(c, "path-tri");
    addTriangle(c);
    CGContextClip(c);
    fillAll(c, 1, 0, 0, 1);
    dump(c, "path-tri");
    CGContextRelease(c);
}

static void addDonut(CGContextRef c, int reverse) {
    CGContextBeginPath(c);
    CGContextAddRect(c, CGRectMake(1, 1, 6, 6));
    if (reverse)
        CGContextAddRect(c, CGRectMake(3, 3, 2, 2));
    else
        CGContextAddRect(c, CGRectMake(3, 3, 2, 2));
}

static void secDonut(int evenOdd) {
    CGContextRef c = newCtx();
    const char *name = evenOdd ? "donut-eo" : "donut-nz";
    begin(c, name);
    addDonut(c, 0);
    if (evenOdd)
        CGContextEOClip(c);
    else
        CGContextClip(c);
    fillAll(c, 1, 0, 0, 1);
    dump(c, name);
    CGContextRelease(c);
}

static CGImageRef maskImage(int kind) {
    CGColorSpaceRef s = srgb();
    CGContextRef m = CGBitmapContextCreate(NULL, 4, 4, 8, 0, s,
                                          kCGImageAlphaPremultipliedLast);
    CGImageRef img;
    int x, y;
    CGColorSpaceRelease(s);
    for (y = 0; y < 4; y++)
        for (x = 0; x < 4; x++) {
            CGFloat a = (kind == 0) ? 0.5
                      : ((x < 2 && y < 2) ? 0.5 : 0.125);
            CGFloat comps[4] = {1, 0, 0, a};
            CGColorSpaceRef s2 = srgb();
            CGColorRef col = CGColorCreate(s2, comps);
            CGColorSpaceRelease(s2);
            CGContextSetFillColorWithColor(m, col);
            CGContextFillRect(m, CGRectMake(x, y, 1, 1));
            CGColorRelease(col);
        }
    img = CGBitmapContextCreateImage(m);
    CGContextRelease(m);
    return img;
}

static void secMask(const char *name, CGRect rect, int kind) {
    CGContextRef c = newCtx();
    CGImageRef m = maskImage(kind);
    begin(c, name);
    CGContextClipToMask(c, rect, m);
    fillAll(c, 1, 0, 0, 1);
    if (kind == 0)
        dump(c, name);
    else {
        unsigned char *d = CGBitmapContextGetData(c);
        size_t bpr = CGBitmapContextGetBytesPerRow(c);
        printf("sec %s\n", name);
        printBBox(c);
        /* corners of the rect, away from the quadrant boundary */
        printf("p 1,1=%02x p 1,6=%02x p 6,1=%02x p 6,6=%02x\n",
               d[6 * bpr + 1 * 4 + 3], d[1 * bpr + 1 * 4 + 3],
               d[6 * bpr + 6 * 4 + 3], d[1 * bpr + 6 * 4 + 3]);
    }
    CGImageRelease(m);
    CGContextRelease(c);
}

static void secRects(void) {
    CGContextRef c = newCtx();
    CGRect rs[2];
    begin(c, "rects");
    rs[0] = CGRectMake(1, 1, 4, 4);
    rs[1] = CGRectMake(3, 3, 4, 4);
    CGContextClipToRects(c, rs, 2);
    fillAll(c, 1, 0, 0, 1);
    dump(c, "rects");
    CGContextRelease(c);
}

static void secScaled(void) {
    CGContextRef c = newCtx();
    begin(c, "scaled");
    CGContextScaleCTM(c, 2, 2);
    CGContextClipToRect(c, CGRectMake(1, 1, 2, 2));
    fillAll(c, 1, 0, 0, 1);
    dump(c, "scaled");
    CGContextRelease(c);
}

static void secRot90(void) {
    CGContextRef c = newCtx();
    begin(c, "rot90");
    CGContextTranslateCTM(c, 4, 4);
    CGContextRotateCTM(c, M_PI / 2);
    CGContextClipToRect(c, CGRectMake(-2, -2, 4, 4));
    fillAll(c, 1, 0, 0, 1);
    dump(c, "rot90");
    CGContextRelease(c);
}

static void secEmptyPath(void) {
    CGContextRef c = newCtx();
    begin(c, "empty-path");
    CGContextBeginPath(c);
    CGContextClip(c);
    fillAll(c, 1, 0, 0, 1);
    dump(c, "empty-path");
    CGContextRelease(c);
}

static void secEmptyRect(void) {
    CGContextRef c = newCtx();
    begin(c, "empty-rect");
    CGContextClipToRect(c, CGRectMake(5, 5, 0, 0));
    fillAll(c, 1, 0, 0, 1);
    dump(c, "empty-rect");
    CGContextRelease(c);
}

static void secOutside(void) {
    CGContextRef c = newCtx();
    begin(c, "outside");
    CGContextClipToRect(c, CGRectMake(20, 20, 4, 4));
    fillAll(c, 1, 0, 0, 1);
    dump(c, "outside");
    CGContextRelease(c);
}

static void secClipImage(void) {
    CGContextRef c = newCtx();
    CGImageRef img;
    begin(c, "clip-image");
    /* a small 2x2 image: red, green, blue, white */
    {
        CGColorSpaceRef s = srgb();
        CGContextRef m = CGBitmapContextCreate(NULL, 2, 2, 8, 0, s,
                                              kCGImageAlphaPremultipliedLast);
        CGColorSpaceRelease(s);
        CGContextSetRGBFillColor(m, 1, 0, 0, 1);
        CGContextFillRect(m, CGRectMake(0, 0, 1, 1));
        CGContextSetRGBFillColor(m, 0, 1, 0, 1);
        CGContextFillRect(m, CGRectMake(1, 0, 1, 1));
        CGContextSetRGBFillColor(m, 0, 0, 1, 1);
        CGContextFillRect(m, CGRectMake(0, 1, 1, 1));
        CGContextSetRGBFillColor(m, 1, 1, 1, 1);
        CGContextFillRect(m, CGRectMake(1, 1, 1, 1));
        img = CGBitmapContextCreateImage(m);
        CGContextRelease(m);
    }
    CGContextClipToRect(c, CGRectMake(2, 2, 4, 4));
    CGContextSetInterpolationQuality(c, kCGInterpolationNone);
    CGContextDrawImage(c, CGRectMake(0, 0, SIDE, SIDE), img);
    dump(c, "clip-image");
    CGImageRelease(img);
    CGContextRelease(c);
}

static void secClipStroke(void) {
    CGContextRef c = newCtx();
    begin(c, "clip-stroke");
    CGContextClipToRect(c, CGRectMake(2, 2, 4, 4));
    CGContextSetRGBStrokeColor(c, 0, 0, 1, 1);
    CGContextSetLineWidth(c, 1.0);
    CGContextMoveToPoint(c, 0, 4);
    CGContextAddLineToPoint(c, 8, 4);
    CGContextStrokePath(c);
    dump(c, "clip-stroke");
    CGContextRelease(c);
}

int main(void) {
    secPlain();
    secRect();
    secNested();
    secSaveRestore();
    secReset();
    secPathTriangle();
    secDonut(0);
    secDonut(1);
    secMask("mask-uniform-1to1", CGRectMake(1, 1, 4, 4), 1);
    secMask("mask-uniform-2x", CGRectMake(0, 0, 8, 8), 1);
    secMask("mask-orient", CGRectMake(0, 0, 8, 8), 1);
    secRects();
    secScaled();
    secRot90();
    secEmptyPath();
    secEmptyRect();
    secOutside();
    secClipImage();
    secClipStroke();
    return 0;
}
