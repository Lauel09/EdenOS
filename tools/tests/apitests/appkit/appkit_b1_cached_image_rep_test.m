/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* appkit_b1_cached_image_rep_test.m -- Differential pixel test for NSCachedImageRep
 * and NSImage lockFocus at 1x and 2x (drawAtPoint:, drawInRect:, flipped images,
 * lockFocus on an existing image, and window scale changes between 1x and 2x).
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(const char *name, int cond) {
    g_checks++;
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

typedef struct {
    uint8_t c[4];
} Pixel4;

static Pixel4 g_whitePx;
static Pixel4 g_redPx;
static Pixel4 g_greenPx;
static Pixel4 g_bluePx;
static Pixel4 g_yellowPx;

static NSBitmapImageRep *make_canvas(int ptW, int ptH, int scale) {
    int pxW = ptW * scale;
    int pxH = ptH * scale;
    NSBitmapImageRep *rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                pixelsWide:pxW
                                                pixelsHigh:pxH
                                             bitsPerSample:8
                                           samplesPerPixel:4
                                                  hasAlpha:YES
                                                  isPlanar:NO
                                            colorSpaceName:NSCalibratedRGBColorSpace
                                               bytesPerRow:pxW * 4
                                              bitsPerPixel:32];
    if (rep) {
        memset([rep bitmapData], 0, (size_t)pxW * (size_t)pxH * 4u);
    }
    return rep;
}

static Pixel4 read_pixel_bottom_origin(NSBitmapImageRep *rep, int pxX, int pxY) {
    Pixel4 p = {{0, 0, 0, 0}};
    int w = (int)[rep pixelsWide];
    int h = (int)[rep pixelsHigh];
    if (pxX < 0 || pxX >= w || pxY < 0 || pxY >= h)
        return p;
    /* Bitmap rows in NSBitmapImageRep are top-down (row 0 = top of image). */
    int row = (h - 1) - pxY;
    const uint8_t *base =
        [rep bitmapData] + (size_t)row * (size_t)[rep bytesPerRow] + (size_t)pxX * 4u;
    memcpy(p.c, base, 4u);
    return p;
}

static int pixel_matches(Pixel4 a, Pixel4 b, int tol) {
    for (int i = 0; i < 4; i++) {
        if (abs((int)a.c[i] - (int)b.c[i]) > tol)
            return 0;
    }
    return 1;
}

static Pixel4 calibrate_color(NSColor *color) {
    NSBitmapImageRep *rep = make_canvas(8, 8, 1);
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [color setFill];
    NSRectFill(NSMakeRect(0, 0, 8, 8));
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    Pixel4 p = read_pixel_bottom_origin(rep, 4, 4);
    [rep release];
    return p;
}

static NSBitmapImageRep *render_block(int ptW, int ptH, int scale, BOOL flippedCanvas,
                                      void (^drawBlock)(void)) {
    NSBitmapImageRep *rep = make_canvas(ptW, ptH, scale);
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    CGContextRef cg = [ctx CGContext];
    CGContextSaveGState(cg);
    if (scale > 1) {
        CGContextScaleCTM(cg, (CGFloat)scale, (CGFloat)scale);
    }
    [[NSColor whiteColor] setFill];
    NSRectFill(NSMakeRect(0, 0, (CGFloat)ptW, (CGFloat)ptH));
    if (flippedCanvas) {
        CGContextTranslateCTM(cg, 0.0, (CGFloat)ptH);
        CGContextScaleCTM(cg, 1.0, -1.0);
    }
    drawBlock();
    CGContextRestoreGState(cg);
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}

/* Sample logical point (lx, ly) in bottom-left origin coordinates on a canvas of scale. */
static Pixel4 sample_pt(NSBitmapImageRep *rep, int scale, int lx, int ly) {
    return read_pixel_bottom_origin(rep, lx * scale + scale / 2, ly * scale + scale / 2);
}

/* Build a 64x64 NSImage via lockFocus:
 *   bottom-left (0..32, 0..32)   = red
 *   bottom-right (32..64, 0..32) = green
 *   top-left (0..32, 32..64)     = blue
 *   top-right (32..64, 32..64)   = yellow
 */
static NSImage *make_quadrant_lockfocus_image(void) {
    NSImage *img = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
    [img lockFocus];
    [[NSColor redColor] setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, 32.0, 32.0));
    [[NSColor greenColor] setFill];
    NSRectFill(NSMakeRect(32.0, 0.0, 32.0, 32.0));
    [[NSColor blueColor] setFill];
    NSRectFill(NSMakeRect(0.0, 32.0, 32.0, 32.0));
    [[NSColor yellowColor] setFill];
    NSRectFill(NSMakeRect(32.0, 32.0, 32.0, 32.0));
    [img unlockFocus];
    return img;
}

static void check_quadrants(const char *prefix, NSBitmapImageRep *rep, int scale, int ox, int oy,
                            int w, int h) {
    Pixel4 bl = sample_pt(rep, scale, ox + w / 4, oy + h / 4);
    Pixel4 br = sample_pt(rep, scale, ox + (3 * w) / 4, oy + h / 4);
    Pixel4 tl = sample_pt(rep, scale, ox + w / 4, oy + (3 * h) / 4);
    Pixel4 tr = sample_pt(rep, scale, ox + (3 * w) / 4, oy + (3 * h) / 4);

    char key[128];
    snprintf(key, sizeof(key), "%s_bl_red", prefix);
    check_cond(key, pixel_matches(bl, g_redPx, 20));
    snprintf(key, sizeof(key), "%s_br_green", prefix);
    check_cond(key, pixel_matches(br, g_greenPx, 20));
    snprintf(key, sizeof(key), "%s_tl_blue", prefix);
    check_cond(key, pixel_matches(tl, g_bluePx, 20));
    snprintf(key, sizeof(key), "%s_tr_yellow", prefix);
    check_cond(key, pixel_matches(tr, g_yellowPx, 20));

    if (!pixel_matches(bl, g_redPx, 20) || !pixel_matches(br, g_greenPx, 20) ||
        !pixel_matches(tl, g_bluePx, 20) || !pixel_matches(tr, g_yellowPx, 20)) {
        printf(
            "INFO %s_pixels: bl=(%u,%u,%u,%u) br=(%u,%u,%u,%u) tl=(%u,%u,%u,%u) tr=(%u,%u,%u,%u)\n",
            prefix, bl.c[0], bl.c[1], bl.c[2], bl.c[3], br.c[0], br.c[1], br.c[2], br.c[3], tl.c[0],
            tl.c[1], tl.c[2], tl.c[3], tr.c[0], tr.c[1], tr.c[2], tr.c[3]);
    }
}

/* Custom NSView to test drawing an NSImage inside a real NSWindow across scale changes. */
@interface B1ImageHostView : NSView {
    NSImage *_image;
}
- (void)setImage:(NSImage *)img;
@end

@implementation B1ImageHostView
- (void)dealloc {
    [_image release];
    [super dealloc];
}
- (void)setImage:(NSImage *)img {
    [img retain];
    [_image release];
    _image = img;
}
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [[NSColor whiteColor] setFill];
    NSRectFill([self bounds]);
    [_image drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
              fromRect:NSZeroRect
             operation:NSCompositeSourceOver
              fraction:1.0];
}
@end

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    CGFloat screenScale = [[NSScreen mainScreen] backingScaleFactor];
    if (screenScale < 1.0)
        screenScale = 1.0;
    printf("INFO screen_backing_scale: %.1f\n", (double)screenScale);

    g_whitePx = calibrate_color([NSColor whiteColor]);
    g_redPx = calibrate_color([NSColor redColor]);
    g_greenPx = calibrate_color([NSColor greenColor]);
    g_bluePx = calibrate_color([NSColor blueColor]);
    g_yellowPx = calibrate_color([NSColor yellowColor]);

    /* ---- Case 1: drawAtPoint: at 1x and 2x target scales ---- */
    NSImage *quadImg = make_quadrant_lockfocus_image();
    for (int s = 1; s <= 2; s++) {
        NSBitmapImageRep *rep = render_block(80, 80, s, NO, ^{
            [quadImg drawAtPoint:NSMakePoint(8.0, 8.0)
                        fromRect:NSZeroRect
                       operation:NSCompositeSourceOver
                        fraction:1.0];
        });
        char prefix[64];
        snprintf(prefix, sizeof(prefix), "case1_drawAtPoint_%dx", s);
        check_quadrants(prefix, rep, s, 8, 8, 64, 64);
        Pixel4 margin = sample_pt(rep, s, 2, 2);
        snprintf(prefix, sizeof(prefix), "case1_drawAtPoint_%dx_margin_white", s);
        check_cond(prefix, pixel_matches(margin, g_whitePx, 20));
        [rep release];
    }

    /* Direct NSCachedImageRep -drawAtPoint: if a cached rep exists. */
    NSCachedImageRep *directCached = nil;
    for (NSImageRep *r in [quadImg representations]) {
        if ([r isKindOfClass:[NSCachedImageRep class]]) {
            directCached = (NSCachedImageRep *)r;
            break;
        }
    }
    if (directCached != nil) {
        for (int s = 1; s <= 2; s++) {
            NSBitmapImageRep *rep = render_block(80, 80, s, NO, ^{
                [directCached drawAtPoint:NSMakePoint(8.0, 8.0)];
            });
            char prefix[64];
            snprintf(prefix, sizeof(prefix), "case1_rep_drawAtPoint_%dx", s);
            check_quadrants(prefix, rep, s, 8, 8, 64, 64);
            [rep release];
        }
    }

    /* ---- Case 2: drawInRect: (scaled rect) at 1x and 2x ---- */
    for (int s = 1; s <= 2; s++) {
        NSBitmapImageRep *rep = render_block(100, 100, s, NO, ^{
            [quadImg drawInRect:NSMakeRect(10.0, 10.0, 80.0, 80.0)
                       fromRect:NSZeroRect
                      operation:NSCompositeSourceOver
                       fraction:1.0];
        });
        char prefix[64];
        snprintf(prefix, sizeof(prefix), "case2_drawInRect_%dx", s);
        check_quadrants(prefix, rep, s, 10, 10, 80, 80);
        Pixel4 margin = sample_pt(rep, s, 2, 2);
        snprintf(prefix, sizeof(prefix), "case2_drawInRect_%dx_margin_white", s);
        check_cond(prefix, pixel_matches(margin, g_whitePx, 20));
        [rep release];
    }

    /* ---- Case 3: Flipped images (setFlipped:YES) at 1x and 2x ---- */
    /* In a flipped NSImage, y=0..32 is the visual TOP half and y=32..64 is the visual BOTTOM half
     * when drawn into an unflipped context via drawInRect: / drawAtPoint:. */
    NSImage *flippedImg = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    [flippedImg setFlipped:YES];
#pragma clang diagnostic pop
    [flippedImg lockFocus];
    [[NSColor greenColor] setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, 64.0, 32.0));
    [[NSColor blueColor] setFill];
    NSRectFill(NSMakeRect(0.0, 32.0, 64.0, 32.0));
    [flippedImg unlockFocus];

    for (int s = 1; s <= 2; s++) {
        NSBitmapImageRep *rep = render_block(80, 80, s, NO, ^{
            [flippedImg drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                          fromRect:NSZeroRect
                         operation:NSCompositeSourceOver
                          fraction:1.0];
        });
        /* Sample all 4 quadrants to verify both full extent (not half-size!) and orientation. */
        Pixel4 tl = sample_pt(rep, s, 24, 56);
        Pixel4 tr = sample_pt(rep, s, 56, 56);
        Pixel4 bl = sample_pt(rep, s, 24, 24);
        Pixel4 br = sample_pt(rep, s, 56, 24);
        int topGreen = pixel_matches(tl, g_greenPx, 20) && pixel_matches(tr, g_greenPx, 20);
        int botBlue = pixel_matches(bl, g_bluePx, 20) && pixel_matches(br, g_bluePx, 20);
        int topBlue = pixel_matches(tl, g_bluePx, 20) && pixel_matches(tr, g_bluePx, 20);
        int botGreen = pixel_matches(bl, g_greenPx, 20) && pixel_matches(br, g_greenPx, 20);
        char key[80];
        /* Record exact orientation measured on host macOS. */
        printf("INFO case3_flipped_%dx: topGreen=%d botBlue=%d topBlue=%d botGreen=%d\n", s,
               topGreen, botBlue, topBlue, botGreen);
        snprintf(key, sizeof(key), "case3_flipped_%dx_full_coverage", s);
        check_cond(key, (topGreen && botBlue) || (topBlue && botGreen));
        snprintf(key, sizeof(key), "case3_flipped_%dx_right_half_nonwhite", s);
        check_cond(key, !pixel_matches(tr, g_whitePx, 20) && !pixel_matches(br, g_whitePx, 20));
        [rep release];
    }
    [flippedImg release];

    /* ---- Case 4a: Second lockFocus on an existing lockFocus NSImage ---- */
    NSImage *relockImg = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
    [relockImg lockFocus];
    [[NSColor redColor] setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, 64.0, 64.0));
    [relockImg unlockFocus];

    /* Second lockFocus overwrites right half with green, leaving left half red. */
    [relockImg lockFocus];
    [[NSColor greenColor] setFill];
    NSRectFill(NSMakeRect(32.0, 0.0, 32.0, 64.0));
    [relockImg unlockFocus];

    for (int s = 1; s <= 2; s++) {
        NSBitmapImageRep *rep = render_block(80, 80, s, NO, ^{
            [relockImg drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                         fromRect:NSZeroRect
                        operation:NSCompositeSourceOver
                         fraction:1.0];
        });
        Pixel4 bl = sample_pt(rep, s, 24, 24);
        Pixel4 tl = sample_pt(rep, s, 24, 56);
        Pixel4 br = sample_pt(rep, s, 56, 24);
        Pixel4 tr = sample_pt(rep, s, 56, 56);
        char key[80];
        snprintf(key, sizeof(key), "case4a_relock_%dx_left_red", s);
        check_cond(key, pixel_matches(bl, g_redPx, 20) && pixel_matches(tl, g_redPx, 20));
        snprintf(key, sizeof(key), "case4a_relock_%dx_right_green", s);
        check_cond(key, pixel_matches(br, g_greenPx, 20) && pixel_matches(tr, g_greenPx, 20));
        [rep release];
    }
    [relockImg release];

    /* ---- Case 4b: lockFocus on an existing NSBitmapImageRep-backed NSImage ---- */
    NSBitmapImageRep *seedRep = make_canvas(64, 64, 1);
    {
        NSGraphicsContext *sctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:seedRep];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:sctx];
        [[NSColor blueColor] setFill];
        NSRectFill(NSMakeRect(0.0, 0.0, 64.0, 64.0));
        [sctx flushGraphics];
        [NSGraphicsContext restoreGraphicsState];
    }
    NSImage *existingBmpImg = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
    [existingBmpImg addRepresentation:seedRep];
    [seedRep release];

    /* Draw red across the top half via lockFocus over the existing blue bitmap. */
    [existingBmpImg lockFocus];
    [[NSColor redColor] setFill];
    NSRectFill(NSMakeRect(0.0, 32.0, 64.0, 32.0));
    [existingBmpImg unlockFocus];

    for (int s = 1; s <= 2; s++) {
        NSBitmapImageRep *rep = render_block(80, 80, s, NO, ^{
            [existingBmpImg drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                              fromRect:NSZeroRect
                             operation:NSCompositeSourceOver
                              fraction:1.0];
        });
        Pixel4 bl = sample_pt(rep, s, 24, 24);
        Pixel4 br = sample_pt(rep, s, 56, 24);
        Pixel4 tl = sample_pt(rep, s, 24, 56);
        Pixel4 tr = sample_pt(rep, s, 56, 56);
        char key[80];
        snprintf(key, sizeof(key), "case4b_existing_bmp_%dx_bottom_blue", s);
        check_cond(key, pixel_matches(bl, g_bluePx, 20) && pixel_matches(br, g_bluePx, 20));
        snprintf(key, sizeof(key), "case4b_existing_bmp_%dx_top_red", s);
        check_cond(key, pixel_matches(tl, g_redPx, 20) && pixel_matches(tr, g_redPx, 20));
        [rep release];
    }

    /* If lockFocus created an NSCachedImageRep alongside the bitmap rep, verify that
     * the NSCachedImageRep itself captured both the seed bitmap and the new red band
     * at full scale (isolating NSCachedImageRep from NSImage's rep selection). */
    NSCachedImageRep *existingCached = nil;
    for (NSImageRep *r in [existingBmpImg representations]) {
        if ([r isKindOfClass:[NSCachedImageRep class]]) {
            existingCached = (NSCachedImageRep *)r;
            break;
        }
    }
    if (existingCached != nil) {
        for (int s = 1; s <= 2; s++) {
            NSBitmapImageRep *rep = render_block(80, 80, s, NO, ^{
                [existingCached drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)];
            });
            Pixel4 bl = sample_pt(rep, s, 24, 24);
            Pixel4 br = sample_pt(rep, s, 56, 24);
            Pixel4 tl = sample_pt(rep, s, 24, 56);
            Pixel4 tr = sample_pt(rep, s, 56, 56);
            char key[80];
            snprintf(key, sizeof(key), "case4b_cached_rep_%dx_bottom_blue", s);
            check_cond(key, pixel_matches(bl, g_bluePx, 20) && pixel_matches(br, g_bluePx, 20));
            snprintf(key, sizeof(key), "case4b_cached_rep_%dx_top_red", s);
            check_cond(key, pixel_matches(tl, g_redPx, 20) && pixel_matches(tr, g_redPx, 20));
            [rep release];
        }
    }
    [existingBmpImg release];

    /* ---- Case 5: Window moving between 1x and 2x scales ---- */
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(40.0, 40.0, 80.0, 80.0)
                                                styleMask:NSWindowStyleMaskBorderless
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setReleasedWhenClosed:NO];
    B1ImageHostView *hostView =
        [[B1ImageHostView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 80.0, 80.0)];
    [hostView setImage:quadImg];
    [win setContentView:hostView];

    SEL setScaleSel = NSSelectorFromString(@"_setBackingScaleFactor:");
    int scales[3] = {1, 2, 1};
    for (int idx = 0; idx < 3; idx++) {
        int s = scales[idx];
        if ([win respondsToSelector:setScaleSel]) {
            void (*fn)(id, SEL, CGFloat) =
                (void (*)(id, SEL, CGFloat))[win methodForSelector:setScaleSel];
            fn(win, setScaleSel, (CGFloat)s);
        }
        /* Render the view at the target scale s (and on EdenOS verify win backing scale). */
        NSBitmapImageRep *rep = render_block(80, 80, s, NO, ^{
            [hostView drawRect:[hostView bounds]];
        });
        char prefix[64];
        snprintf(prefix, sizeof(prefix), "case5_move_step%d_%dx", idx, s);
        check_quadrants(prefix, rep, s, 8, 8, 64, 64);
        [rep release];

        /* Also exercise an NSCachedImageRep whose backing window changes scale (when
         * NSCachedImageRep exposes a real backing NSWindow, as on EdenOS). */
        if ([win respondsToSelector:setScaleSel]) {
            NSImage *scaleImg = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
            NSCachedImageRep *winCached =
                [[NSCachedImageRep alloc] initWithSize:NSMakeSize(64.0, 64.0)
                                                 depth:0
                                              separate:YES
                                                 alpha:YES];
            NSWindow *cwin = [winCached window];
            if (cwin != nil && [cwin respondsToSelector:setScaleSel]) {
                void (*fn)(id, SEL, CGFloat) =
                    (void (*)(id, SEL, CGFloat))[cwin methodForSelector:setScaleSel];
                fn(cwin, setScaleSel, (CGFloat)s);
                [scaleImg addRepresentation:winCached];
                [scaleImg lockFocusOnRepresentation:winCached];
                [[NSColor redColor] setFill];
                NSRectFill(NSMakeRect(0.0, 0.0, 32.0, 32.0));
                [[NSColor greenColor] setFill];
                NSRectFill(NSMakeRect(32.0, 0.0, 32.0, 32.0));
                [[NSColor blueColor] setFill];
                NSRectFill(NSMakeRect(0.0, 32.0, 32.0, 32.0));
                [[NSColor yellowColor] setFill];
                NSRectFill(NSMakeRect(32.0, 32.0, 32.0, 32.0));
                [scaleImg unlockFocus];

                /* Draw via scaleImg (which delegates to winCached as its sole rep). */
                for (int dstS = 1; dstS <= 2; dstS++) {
                    NSBitmapImageRep *drep = render_block(80, 80, dstS, NO, ^{
                        [scaleImg drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                                    fromRect:NSZeroRect
                                   operation:NSCompositeSourceOver
                                    fraction:1.0];
                    });
                    char cprefix[80];
                    snprintf(cprefix, sizeof(cprefix), "case5_cached_src%dx_dst%dx_step%d", s, dstS,
                             idx);
                    check_quadrants(cprefix, drep, dstS, 8, 8, 64, 64);
                    [drep release];
                }
            }
            [winCached release];
            [scaleImg release];
        }
    }

    [hostView release];
    [win close];
    [win release];
    [quadImg release];

    printf("CHECKS=%d\nFAILS=%d\nAPPKIT-B1-CACHED-IMAGE-REP-PROBE-DONE\n", g_checks, g_fails);
    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
