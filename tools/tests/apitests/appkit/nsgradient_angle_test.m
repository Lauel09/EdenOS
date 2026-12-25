/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * nsgradient_angle_test.m -- Differential pixel test for NSGradient
 * drawInBezierPath:angle: (angle wrapping in square and non-square paths)
 * and drawFromPoint:toPoint:options: (all 4 axial extend option combinations).
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fails = 0;

static void check_cond(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static NSBitmapImageRep *make_canvas(int w, int h) {
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                                    pixelsWide:w
                                                                    pixelsHigh:h
                                                                 bitsPerSample:8
                                                               samplesPerPixel:4
                                                                      hasAlpha:YES
                                                                      isPlanar:NO
                                                                colorSpaceName:NSDeviceRGBColorSpace
                                                                   bytesPerRow:w * 4
                                                                  bitsPerPixel:32];
    if (!rep)
        return nil;
    uint8_t *buf = [rep bitmapData];
    /* Sentinel background: opaque green (0, 255, 0, 255) so any unfilled pixel stands out. */
    for (int i = 0; i < w * h; i++) {
        buf[i * 4 + 0] = 0;
        buf[i * 4 + 1] = 255;
        buf[i * 4 + 2] = 0;
        buf[i * 4 + 3] = 255;
    }
    return rep;
}

static NSGradient *make_red_blue_gradient(void) {
    NSColor *red = [NSColor colorWithDeviceRed:1.0 green:0.0 blue:0.0 alpha:1.0];
    NSColor *blue = [NSColor colorWithDeviceRed:0.0 green:0.0 blue:1.0 alpha:1.0];
    return [[NSGradient alloc] initWithStartingColor:red endingColor:blue];
}

static NSBitmapImageRep *render_path_gradient(NSGradient *grad, int w, int h, CGFloat radius,
                                              CGFloat angle) {
    NSBitmapImageRep *rep = make_canvas(w, h);
    if (!rep)
        return nil;

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];

    NSRect rect = NSMakeRect(0, 0, (CGFloat)w, (CGFloat)h);
    NSBezierPath *path = [NSBezierPath bezierPathWithRoundedRect:rect
                                                         xRadius:radius
                                                         yRadius:radius];
    [grad drawInBezierPath:path angle:angle];

    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}

/* Verify that every interior pixel (away from rounded corners and AA border) matches
 * the analytical linear gradient for the wrapped angle in [0, 360). */
static void verify_path_angle(const char *shapeTag, NSBitmapImageRep *rep, int w, int h,
                              CGFloat radius, CGFloat angle, const char *angleTag) {
    double norm = fmod((double)angle, 360.0);
    if (norm < 0.0)
        norm += 360.0;
    double rad = norm * M_PI / 180.0;
    double ux = cos(rad);
    double uy = sin(rad);

    double corners[4][2] = {{0.0, 0.0}, {(double)w, 0.0}, {0.0, (double)h}, {(double)w, (double)h}};
    double pmin = 1e9, pmax = -1e9;
    for (int i = 0; i < 4; i++) {
        double p = corners[i][0] * ux + corners[i][1] * uy;
        if (p < pmin)
            pmin = p;
        if (p > pmax)
            pmax = p;
    }
    double span = pmax - pmin;

    const uint8_t *data = [rep bitmapData];
    int bpr = (int)[rep bytesPerRow];
    int margin = (int)ceil((double)radius) + 2;
    int maxErr = 0;
    int unfilled = 0;
    int checked = 0;

    for (int row = margin; row < h - margin; row++) {
        /* NSBitmapImageRep row 0 is the top edge (AppKit y = h - 0.5). */
        double y = (double)(h - 1 - row) + 0.5;
        const uint8_t *px = data + (size_t)row * (size_t)bpr;
        for (int col = margin; col < w - margin; col++) {
            double x = (double)col + 0.5;
            double t = ((x * ux + y * uy) - pmin) / span;
            if (t < 0.0)
                t = 0.0;
            if (t > 1.0)
                t = 1.0;

            int expR = (int)llround((1.0 - t) * 255.0);
            int expG = 0;
            int expB = (int)llround(t * 255.0);

            int r = px[col * 4 + 0];
            int g = px[col * 4 + 1];
            int b = px[col * 4 + 2];

            if (g > 32)
                unfilled++;
            int er = abs(r - expR);
            int eg = abs(g - expG);
            int eb = abs(b - expB);
            int e = er;
            if (eg > e)
                e = eg;
            if (eb > e)
                e = eb;
            if (e > maxErr)
                maxErr = e;
            checked++;
        }
    }

    fprintf(stderr, "INFO [%s angle=%s] checked=%d unfilled=%d maxErr=%d\n", shapeTag, angleTag,
            checked, unfilled, maxErr);

    char name[128];
    snprintf(name, sizeof(name), "path_%s_angle_%s", shapeTag, angleTag);
    check_cond(name, checked > 0 && unfilled == 0 && maxErr <= 16);
}

static void verify_bitmap_pair(const char *checkName, NSBitmapImageRep *a, NSBitmapImageRep *b,
                               int w, int h) {
    const uint8_t *pa = [a bitmapData];
    const uint8_t *pb = [b bitmapData];
    int bpr = (int)[a bytesPerRow];
    int maxDiff = 0;

    for (int y = 0; y < h; y++) {
        const uint8_t *ra = pa + (size_t)y * (size_t)bpr;
        const uint8_t *rb = pb + (size_t)y * (size_t)bpr;
        for (int x = 0; x < w * 4; x++) {
            int d = abs((int)ra[x] - (int)rb[x]);
            if (d > maxDiff)
                maxDiff = d;
        }
    }

    fprintf(stderr, "INFO [%s] maxDiff=%d\n", checkName, maxDiff);
    check_cond(checkName, maxDiff <= 2);
}

static void run_path_suite(NSGradient *grad, const char *shapeTag, int w, int h, CGFloat radius) {
    const CGFloat angles[7] = {0.0, 30.0, -65.0, 295.0, -90.0, 270.0, 135.0};
    const char *tags[7] = {"0", "30", "neg65", "295", "neg90", "270", "135"};
    NSBitmapImageRep *reps[7];

    for (int i = 0; i < 7; i++) {
        reps[i] = render_path_gradient(grad, w, h, radius, angles[i]);
        verify_path_angle(shapeTag, reps[i], w, h, radius, angles[i], tags[i]);
    }

    char eqName[128];
    snprintf(eqName, sizeof(eqName), "path_%s_eq_neg65_295", shapeTag);
    verify_bitmap_pair(eqName, reps[2], reps[3], w, h);

    snprintf(eqName, sizeof(eqName), "path_%s_eq_neg90_270", shapeTag);
    verify_bitmap_pair(eqName, reps[4], reps[5], w, h);

    for (int i = 0; i < 7; i++) {
        [reps[i] release];
    }
}

static int pixel_matches(NSBitmapImageRep *rep, int x, int y, int expR, int expG, int expB, int tol,
                         int *outR, int *outG, int *outB) {
    int h = (int)[rep pixelsHigh];
    int row = h - 1 - y;
    const uint8_t *px = [rep bitmapData] + (size_t)row * (size_t)[rep bytesPerRow] + (size_t)x * 4;
    int r = px[0], g = px[1], b = px[2];
    if (outR)
        *outR = r;
    if (outG)
        *outG = g;
    if (outB)
        *outB = b;
    return abs(r - expR) <= tol && abs(g - expG) <= tol && abs(b - expB) <= tol;
}

static void run_extend_options_suite(NSGradient *grad) {
    const int w = 120;
    const int h = 40;
    const NSPoint pStart = NSMakePoint(40.0, 20.0);
    const NSPoint pEnd = NSMakePoint(80.0, 20.0);

    const NSGradientDrawingOptions opts[4] = {
        0,
        NSGradientDrawsBeforeStartingLocation,
        NSGradientDrawsAfterEndingLocation,
        NSGradientDrawsBeforeStartingLocation | NSGradientDrawsAfterEndingLocation,
    };
    const char *names[4] = {"options_none", "options_before", "options_after", "options_both"};

    for (int i = 0; i < 4; i++) {
        NSBitmapImageRep *rep = make_canvas(w, h);
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:ctx];

        [grad drawFromPoint:pStart toPoint:pEnd options:opts[i]];

        [ctx flushGraphics];
        [NSGraphicsContext restoreGraphicsState];

        int extBefore = (opts[i] & NSGradientDrawsBeforeStartingLocation) != 0;
        int extAfter = (opts[i] & NSGradientDrawsAfterEndingLocation) != 0;

        int br, bg, bb, mr, mg, mb, ar, ag, ab;
        int okBefore = extBefore ? pixel_matches(rep, 15, 20, 255, 0, 0, 8, &br, &bg, &bb)
                                 : pixel_matches(rep, 15, 20, 0, 255, 0, 8, &br, &bg, &bb);
        int okMid = pixel_matches(rep, 60, 20, 127, 0, 127, 12, &mr, &mg, &mb);
        int okAfter = extAfter ? pixel_matches(rep, 105, 20, 0, 0, 255, 8, &ar, &ag, &ab)
                               : pixel_matches(rep, 105, 20, 0, 255, 0, 8, &ar, &ag, &ab);

        fprintf(stderr, "INFO [%s] before=(%d,%d,%d) mid=(%d,%d,%d) after=(%d,%d,%d)\n", names[i],
                br, bg, bb, mr, mg, mb, ar, ag, ab);
        check_cond(names[i], okBefore && okMid && okAfter);
        [rep release];
    }
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSGradient *grad = make_red_blue_gradient();

        run_path_suite(grad, "square", 64, 64, 12.0);
        run_path_suite(grad, "nonsquare", 120, 48, 10.0);
        run_extend_options_suite(grad);

        [grad release];
        printf("SUMMARY: FAILS=%d\n", g_fails);
        fflush(stdout);
    }
    return g_fails ? 1 : 0;
}
