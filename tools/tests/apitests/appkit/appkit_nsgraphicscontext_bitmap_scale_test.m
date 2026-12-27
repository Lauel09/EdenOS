/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Verify NSGraphicsContext bitmap backing scale factor derived from
 * NSBitmapImageRep pixel dimensions vs point size:
 * 1. 1x default (pixels == points): identity CTM and 1x pixel output.
 * 2. 2x HiDPI (pixels == 2 * points): 2x CTM, unflipped and flipped drawing,
 *    and CTM preservation across saveGraphicsState/restoreGraphicsState.
 * 3. Non-uniform horizontal and vertical scales (2x/3x and 0.5x/2x).
 * 4. Invalid inputs (nil rep, zero width or height) return nil. */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <math.h>
#import <stdio.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    if (!cond) {
        printf("CHECK %s: FAIL\n", name);
        g_fails++;
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static int nearVal(CGFloat a, CGFloat b, CGFloat eps) {
    return fabs((double)(a - b)) <= (double)eps;
}

static NSBitmapImageRep *makeRep(NSInteger pw, NSInteger ph, BOOL setPtSize, NSSize ptSize) {
    NSBitmapImageRep *rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                pixelsWide:pw
                                                pixelsHigh:ph
                                             bitsPerSample:8
                                           samplesPerPixel:4
                                                  hasAlpha:YES
                                                  isPlanar:NO
                                            colorSpaceName:NSCalibratedRGBColorSpace
                                              bitmapFormat:0
                                               bytesPerRow:pw * 4
                                              bitsPerPixel:32];
    if (setPtSize) {
        [rep setSize:ptSize];
    }
    return rep;
}

typedef struct {
    NSInteger minX;
    NSInteger maxX;
    NSInteger minY;
    NSInteger maxY;
    NSInteger count;
} PixelBBox;

static PixelBBox findRedPixels(NSBitmapImageRep *rep) {
    NSInteger pw = [rep pixelsWide];
    NSInteger ph = [rep pixelsHigh];
    NSInteger bpr = [rep bytesPerRow];
    unsigned char *data = [rep bitmapData];
    PixelBBox b = {pw, -1, ph, -1, 0};

    for (NSInteger y = 0; y < ph; y++) {
        for (NSInteger x = 0; x < pw; x++) {
            unsigned char *p = data + y * bpr + x * 4;
            if (p[0] > 200 && p[1] < 50 && p[2] < 50) {
                if (x < b.minX)
                    b.minX = x;
                if (x > b.maxX)
                    b.maxX = x;
                if (y < b.minY)
                    b.minY = y;
                if (y > b.maxY)
                    b.maxY = y;
                b.count++;
            }
        }
    }
    return b;
}

static void drawRectInContext(NSGraphicsContext *gc, NSSize ptSize, NSRect rect, BOOL flipped) {
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:gc];
    CGContextRef cg = [gc CGContext];
    CGContextSaveGState(cg);
    CGContextSetRGBFillColor(cg, 1.0, 1.0, 1.0, 1.0);
    CGContextFillRect(cg, CGRectMake(0, 0, ptSize.width, ptSize.height));
    if (flipped) {
        CGContextTranslateCTM(cg, 0, ptSize.height);
        CGContextScaleCTM(cg, 1.0, -1.0);
    }
    CGContextSetRGBFillColor(cg, 1.0, 0.0, 0.0, 1.0);
    CGContextFillRect(cg,
                      CGRectMake(rect.origin.x, rect.origin.y, rect.size.width, rect.size.height));
    CGContextRestoreGState(cg);
    [NSGraphicsContext restoreGraphicsState];
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. 1x default */
    {
        NSBitmapImageRep *rep = makeRep(100, 80, NO, NSZeroSize);
        NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        check(gc != nil, "1x_context_non_nil");
        if (gc != nil) {
            CGAffineTransform ctm = CGContextGetCTM([gc CGContext]);
            check(nearVal(ctm.a, 1.0, 0.001) && nearVal(ctm.d, 1.0, 0.001) &&
                      nearVal(ctm.b, 0.0, 0.001) && nearVal(ctm.c, 0.0, 0.001),
                  "1x_ctm");
            check([gc shouldAntialias] == YES, "1x_should_antialias");
            check([gc isDrawingToScreen] == YES, "1x_is_drawing_to_screen");
            check([gc isFlipped] == NO, "1x_is_flipped");

            drawRectInContext(gc, NSMakeSize(100, 80), NSMakeRect(10, 10, 20, 15), NO);
            PixelBBox u = findRedPixels(rep);
            check(u.minX == 10 && u.maxX == 29 && u.minY == 55 && u.maxY == 69,
                  "1x_unflipped_pixels");

            drawRectInContext(gc, NSMakeSize(100, 80), NSMakeRect(10, 10, 20, 15), YES);
            PixelBBox f = findRedPixels(rep);
            check(f.minX == 10 && f.maxX == 29 && f.minY == 10 && f.maxY == 24,
                  "1x_flipped_pixels");
        }
        [rep release];
    }

    /* 2. 2x HiDPI */
    {
        NSBitmapImageRep *rep = makeRep(200, 160, YES, NSMakeSize(100, 80));
        NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        check(gc != nil, "2x_context_non_nil");
        if (gc != nil) {
            CGContextRef cg = [gc CGContext];
            CGAffineTransform ctm = CGContextGetCTM(cg);
            check(nearVal(ctm.a, 2.0, 0.001) && nearVal(ctm.d, 2.0, 0.001) &&
                      nearVal(ctm.b, 0.0, 0.001) && nearVal(ctm.c, 0.0, 0.001),
                  "2x_ctm");

            drawRectInContext(gc, NSMakeSize(100, 80), NSMakeRect(10, 10, 20, 15), NO);
            PixelBBox u = findRedPixels(rep);
            check(u.minX == 20 && u.maxX == 59 && u.minY == 110 && u.maxY == 139,
                  "2x_unflipped_pixels");

            drawRectInContext(gc, NSMakeSize(100, 80), NSMakeRect(10, 10, 20, 15), YES);
            PixelBBox f = findRedPixels(rep);
            check(f.minX == 20 && f.maxX == 59 && f.minY == 20 && f.maxY == 49,
                  "2x_flipped_pixels");

            [gc saveGraphicsState];
            CGContextScaleCTM(cg, 0.5, 0.5);
            [gc restoreGraphicsState];
            CGAffineTransform after = CGContextGetCTM(cg);
            check(nearVal(after.a, 2.0, 0.001) && nearVal(after.d, 2.0, 0.001),
                  "2x_ctm_restored_after_gstate");
        }
        [rep release];
    }

    /* 3. Anisotropic 2x horizontal, 3x vertical */
    {
        NSBitmapImageRep *rep = makeRep(200, 240, YES, NSMakeSize(100, 80));
        NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        check(gc != nil, "aniso_2x_3x_context_non_nil");
        if (gc != nil) {
            CGAffineTransform ctm = CGContextGetCTM([gc CGContext]);
            check(nearVal(ctm.a, 2.0, 0.001) && nearVal(ctm.d, 3.0, 0.001), "aniso_2x_3x_ctm");

            drawRectInContext(gc, NSMakeSize(100, 80), NSMakeRect(10, 10, 20, 15), NO);
            PixelBBox u = findRedPixels(rep);
            check(u.minX == 20 && u.maxX == 59 && u.minY == 165 && u.maxY == 209,
                  "aniso_2x_3x_unflipped_pixels");

            drawRectInContext(gc, NSMakeSize(100, 80), NSMakeRect(10, 10, 20, 15), YES);
            PixelBBox f = findRedPixels(rep);
            check(f.minX == 20 && f.maxX == 59 && f.minY == 30 && f.maxY == 74,
                  "aniso_2x_3x_flipped_pixels");
        }
        [rep release];
    }

    /* 4. Anisotropic 0.5x horizontal, 2x vertical */
    {
        NSBitmapImageRep *rep = makeRep(50, 160, YES, NSMakeSize(100, 80));
        NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        check(gc != nil, "aniso_0.5x_2x_context_non_nil");
        if (gc != nil) {
            CGAffineTransform ctm = CGContextGetCTM([gc CGContext]);
            check(nearVal(ctm.a, 0.5, 0.001) && nearVal(ctm.d, 2.0, 0.001), "aniso_0.5x_2x_ctm");

            drawRectInContext(gc, NSMakeSize(100, 80), NSMakeRect(10, 10, 20, 15), NO);
            PixelBBox u = findRedPixels(rep);
            check(u.minX == 5 && u.maxX == 14 && u.minY == 110 && u.maxY == 139,
                  "aniso_0.5x_2x_unflipped_pixels");
        }
        [rep release];
    }

    /* 5. Invalid inputs return nil */
    {
        NSBitmapImageRep *nilRep = nil;
        check([NSGraphicsContext graphicsContextWithBitmapImageRep:nilRep] == nil,
              "nil_rep_returns_nil");

        NSBitmapImageRep *zeroRep = makeRep(100, 80, YES, NSZeroSize);
        check([NSGraphicsContext graphicsContextWithBitmapImageRep:zeroRep] == nil,
              "zero_size_returns_nil");
        [zeroRep release];

        NSBitmapImageRep *zeroW = makeRep(100, 80, YES, NSMakeSize(0, 40));
        check([NSGraphicsContext graphicsContextWithBitmapImageRep:zeroW] == nil,
              "zero_width_returns_nil");
        [zeroW release];

        NSBitmapImageRep *zeroH = makeRep(100, 80, YES, NSMakeSize(50, 0));
        check([NSGraphicsContext graphicsContextWithBitmapImageRep:zeroH] == nil,
              "zero_height_returns_nil");
        [zeroH release];
    }

    printf("SUMMARY appkit_nsgraphicscontext_bitmap_scale_test fails=%d\n", g_fails);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSGRAPHICSCONTEXT-BITMAP-SCALE-PROBE-DONE\n");
    [pool release];
    return g_fails ? 1 : 0;
}
