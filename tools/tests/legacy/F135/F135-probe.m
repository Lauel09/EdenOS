// SPDX-License-Identifier: MPL-2.0
// F135 probe: CGContext stroke geometry on offscreen bitmap contexts
// (widths, caps, joins + miter limit, dash patterns/phases, CTM scaling).
// Deterministic output, compared line by line against the macOS host.
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CoreFoundation.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define W 16
#define H 10

static CGColorSpaceRef srgb(void) {
    return CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
}

static CGContextRef newCtx(void) {
    CGColorSpaceRef s = srgb();
    CGContextRef c = CGBitmapContextCreate(NULL, W, H, 8, 0, s,
                                          (CGBitmapInfo)kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(s);
    CGContextSetRGBStrokeColor(c, 1, 0, 0, 1);
    CGContextSetShouldAntialias(c, true);
    return c;
}

static void dump(CGContextRef c, const char *name) {
    unsigned char *d = CGBitmapContextGetData(c);
    size_t bpr = CGBitmapContextGetBytesPerRow(c);
    int x, y;
    printf("sec %s\n", name);
    for (y = 0; y < H; y++) {
        printf("r%d", y);
        for (x = 0; x < W; x++) {
            unsigned char *p = d + y * bpr + x * 4;
            printf(" %02x%02x%02x%02x", p[0], p[1], p[2], p[3]);
        }
        printf("\n");
    }
}

static void line(CGContextRef c, CGFloat x0, CGFloat y0, CGFloat x1, CGFloat y1) {
    CGContextMoveToPoint(c, x0, y0);
    CGContextAddLineToPoint(c, x1, y1);
}

/* widths ------------------------------------------------------------------ */

static void widthCase(const char *name, CGFloat width, CGFloat y) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, width);
    line(c, 2, y, 14, y);
    CGContextStrokePath(c);
    dump(c, name);
    CGContextRelease(c);
}

/* caps -------------------------------------------------------------------- */

static void capCase(const char *name, CGLineCap cap, CGFloat x1, CGFloat y1) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 3);
    CGContextSetLineCap(c, cap);
    line(c, 4, 5, x1, y1);
    CGContextStrokePath(c);
    dump(c, name);
    CGContextRelease(c);
}

/* joins ------------------------------------------------------------------- */

static void joinCase(const char *name, CGLineJoin join, CGFloat miter,
                     CGFloat ax, CGFloat ay) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 3);
    CGContextSetLineJoin(c, join);
    CGContextSetMiterLimit(c, miter);
    CGContextMoveToPoint(c, 3, 5);
    CGContextAddLineToPoint(c, 8, 5);
    CGContextAddLineToPoint(c, ax, ay);
    CGContextStrokePath(c);
    dump(c, name);
    CGContextRelease(c);
}

static void sharpCase(const char *name, CGFloat miter) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 2);
    CGContextSetLineJoin(c, kCGLineJoinMiter);
    CGContextSetMiterLimit(c, miter);
    CGContextMoveToPoint(c, 2, 4);
    CGContextAddLineToPoint(c, 10, 5);
    CGContextAddLineToPoint(c, 2, 6);
    CGContextStrokePath(c);
    dump(c, name);
    CGContextRelease(c);
}

/* dashes ------------------------------------------------------------------ */

static void dashCase(const char *name, CGFloat phase, const CGFloat *pat,
                     size_t n, CGLineCap cap, CGFloat width) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, width);
    CGContextSetLineCap(c, cap);
    CGContextSetLineDash(c, phase, pat, n);
    line(c, 2, 5.5, 14, 5.5);
    CGContextStrokePath(c);
    dump(c, name);
    CGContextRelease(c);
}

static void dashClosed(const char *name, CGFloat phase, const CGFloat *pat,
                       size_t n, CGLineCap cap, CGLineJoin join, CGFloat width) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, width);
    CGContextSetLineCap(c, cap);
    CGContextSetLineJoin(c, join);
    CGContextSetLineDash(c, phase, pat, n);
    CGContextAddRect(c, CGRectMake(3, 2, 10, 6));
    CGContextStrokePath(c);
    dump(c, name);
    CGContextRelease(c);
}

static void dashClear(void) {
    CGContextRef c = newCtx();
    CGFloat pat[2] = {2, 2};
    CGContextSetLineWidth(c, 1);
    CGContextSetLineDash(c, 0, pat, 2);
    CGContextSetLineDash(c, 0, NULL, 0);
    line(c, 2, 5.5, 14, 5.5);
    CGContextStrokePath(c);
    dump(c, "dash-clear");
    CGContextRelease(c);
}

static void dashScale2(void) {
    CGContextRef c = newCtx();
    CGFloat pat[2] = {2, 2};
    CGContextSetLineWidth(c, 1);
    CGContextSetLineDash(c, 0, pat, 2);
    CGContextScaleCTM(c, 2, 2);
    line(c, 1, 2.75, 7, 2.75);
    CGContextStrokePath(c);
    dump(c, "dash-scale2");
    CGContextRelease(c);
}

/* CTM --------------------------------------------------------------------- */

static void ctmCase(const char *name, CGFloat sx, CGFloat sy) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 1);
    CGContextScaleCTM(c, sx, sy);
    line(c, 2, 5, 13, 5);
    CGContextStrokePath(c);
    dump(c, name);
    CGContextRelease(c);
}

static void ctmRot45(void) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 2);
    CGContextTranslateCTM(c, 8, 5);
    CGContextRotateCTM(c, M_PI / 4);
    line(c, -4, 0, 4, 0);
    CGContextStrokePath(c);
    dump(c, "ctm-rot45");
    CGContextRelease(c);
}

/* other stroke entry points ---------------------------------------------- */

static void strokeRect(void) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 1.5);
    CGContextStrokeRect(c, CGRectMake(3, 2, 10, 6));
    dump(c, "stroke-rect");
    CGContextRelease(c);
}

static void strokeRectW3(void) {
    CGContextRef c = newCtx();
    CGContextStrokeRectWithWidth(c, CGRectMake(3, 2, 10, 6), 3);
    dump(c, "stroke-rect-w3");
    CGContextRelease(c);
}

static void strokeEllipse(void) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 1.5);
    CGContextStrokeEllipseInRect(c, CGRectMake(3, 2, 10, 6));
    dump(c, "stroke-ellipse");
    CGContextRelease(c);
}

static void strokeSegments(void) {
    CGContextRef c = newCtx();
    CGPoint pts[4] = {{2, 2}, {6, 6}, {10, 2}, {14, 6}};
    CGContextSetLineWidth(c, 1.5);
    CGContextStrokeLineSegments(c, pts, 4);
    dump(c, "stroke-segments");
    CGContextRelease(c);
}

/* degenerate --------------------------------------------------------------- */

static void zeroWidth(void) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 0);
    line(c, 2, 5.5, 14, 5.5);
    CGContextStrokePath(c);
    dump(c, "width-zero");
    CGContextRelease(c);
}

static void dotCase(const char *name, CGLineCap cap) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 4);
    CGContextSetLineCap(c, cap);
    CGContextMoveToPoint(c, 8, 5);
    CGContextAddLineToPoint(c, 8, 5);
    CGContextStrokePath(c);
    dump(c, name);
    CGContextRelease(c);
}

/* graphics state ---------------------------------------------------------- */

static void stateSaveRestore(void) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 2);
    CGContextSetLineCap(c, kCGLineCapButt);
    CGContextSaveGState(c);
    CGContextSetLineWidth(c, 6);
    CGContextSetLineCap(c, kCGLineCapRound);
    CGContextSetLineJoin(c, kCGLineJoinRound);
    CGContextSetMiterLimit(c, 3);
    CGContextRestoreGState(c);
    line(c, 3, 5.5, 13, 5.5);
    CGContextStrokePath(c);
    dump(c, "state-restore");
    CGContextRelease(c);
}

static void miterLow(void) {
    CGContextRef c = newCtx();
    CGContextSetLineWidth(c, 3);
    CGContextSetLineJoin(c, kCGLineJoinMiter);
    CGContextSetMiterLimit(c, 0.5);
    CGContextMoveToPoint(c, 3, 5);
    CGContextAddLineToPoint(c, 8, 5);
    CGContextAddLineToPoint(c, 8, 2);
    CGContextStrokePath(c);
    dump(c, "miter-low");
    CGContextRelease(c);
}

int main(void) {
    widthCase("w1-h", 1, 5.5);
    widthCase("w2-h", 2, 5.5);
    widthCase("w3-h", 3, 5.5);
    widthCase("w05-h", 0.5, 5.5);
    widthCase("w15-h", 1.5, 5.5);
    widthCase("w25-h", 2.5, 5.5);

    capCase("cap-butt", kCGLineCapButt, 11, 5);
    capCase("cap-round", kCGLineCapRound, 11, 5);
    capCase("cap-square", kCGLineCapSquare, 11, 5);
    capCase("cap-butt-diag", kCGLineCapButt, 12, 7);
    capCase("cap-round-diag", kCGLineCapRound, 12, 7);
    capCase("cap-square-diag", kCGLineCapSquare, 12, 7);

    joinCase("join-miter-90", kCGLineJoinMiter, 10, 8, 2);
    joinCase("join-bevel-90", kCGLineJoinBevel, 10, 8, 2);
    joinCase("join-round-90", kCGLineJoinRound, 10, 8, 2);
    sharpCase("join-sharp-m10", 10);
    sharpCase("join-sharp-m8", 8);
    sharpCase("join-sharp-m4", 4);

    {
        CGFloat p22[2] = {2, 2};
        CGFloat p113[3] = {1, 1, 3};
        CGFloat p02[2] = {0, 2};
        dashCase("dash-22", 0, p22, 2, kCGLineCapButt, 1);
        dashCase("dash-22-p1", 1, p22, 2, kCGLineCapButt, 1);
        dashCase("dash-22-p5", 5, p22, 2, kCGLineCapButt, 1);
        dashCase("dash-odd-113", 0, p113, 3, kCGLineCapButt, 1);
        dashCase("dash-zero-round", 0, p02, 2, kCGLineCapRound, 3);
        dashCase("dash-zero-butt", 0, p02, 2, kCGLineCapButt, 3);
        dashCase("dash-round", 0, p22, 2, kCGLineCapRound, 3);
        dashClosed("dash-closed", 1, p113, 3, kCGLineCapButt, kCGLineJoinMiter, 1.5);
        dashClosed("dash-closed-round", 0, p22, 2, kCGLineCapRound, kCGLineJoinRound, 2);
    }
    dashClear();
    dashScale2();

    ctmCase("ctm-s2", 2, 2);
    ctmCase("ctm-s2-1", 2, 1);
    ctmCase("ctm-s05", 0.5, 0.5);
    ctmRot45();

    strokeRect();
    strokeRectW3();
    strokeEllipse();
    strokeSegments();

    zeroWidth();
    dotCase("dot-round", kCGLineCapRound);
    dotCase("dot-square", kCGLineCapSquare);
    dotCase("dot-butt", kCGLineCapButt);

    stateSaveRestore();
    miterLow();
    return 0;
}
