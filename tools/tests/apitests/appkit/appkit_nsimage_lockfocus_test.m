/*
 * Copyright (c) 2026 EdenOS Contributors.
 * SPDX-License-Identifier: MIT
 */

#import <AppKit/AppKit.h>
#import <math.h>
#import <stdio.h>
#import <stdlib.h>

static int g_pass = 0;
static int g_fail = 0;

static void check_cond(const char *name, int cond) {
    if (cond) {
        printf("PASS %s\n", name);
        g_pass++;
    } else {
        printf("FAIL %s\n", name);
        g_fail++;
    }
}

typedef struct {
    unsigned char c[4];
} Pixel4;

static NSBitmapImageRep *make_canvas(int ptW, int ptH, int scale) {
    NSBitmapImageRep *rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                pixelsWide:ptW * scale
                                                pixelsHigh:ptH * scale
                                             bitsPerSample:8
                                           samplesPerPixel:4
                                                  hasAlpha:YES
                                                  isPlanar:NO
                                            colorSpaceName:NSCalibratedRGBColorSpace
                                               bytesPerRow:0
                                              bitsPerPixel:32];
    return rep;
}

static Pixel4 sample_pt(NSBitmapImageRep *rep, int scale, int ptX, int ptY) {
    int pixW = (int)[rep pixelsWide];
    int pixH = (int)[rep pixelsHigh];
    int bpr = (int)[rep bytesPerRow];
    int bpp = (int)[rep bitsPerPixel] / 8;
    int px = ptX * scale;
    int py = pixH - 1 - (ptY * scale);
    if (px < 0)
        px = 0;
    if (px >= pixW)
        px = pixW - 1;
    if (py < 0)
        py = 0;
    if (py >= pixH)
        py = pixH - 1;

    Pixel4 out = {{0, 0, 0, 0}};
    unsigned char *data = [rep bitmapData];
    if (data != NULL && bpp >= 3) {
        unsigned char *p = data + (py * bpr) + (px * bpp);
        out.c[0] = p[0];
        out.c[1] = p[1];
        out.c[2] = p[2];
        out.c[3] = (bpp >= 4) ? p[3] : 255;
    }
    return out;
}

static int pixel_matches(Pixel4 a, Pixel4 b, int tol) {
    for (int i = 0; i < 3; i++) {
        int d = (int)a.c[i] - (int)b.c[i];
        if (d < 0)
            d = -d;
        if (d > tol)
            return 0;
    }
    return 1;
}

static Pixel4 blend_over_white(Pixel4 fg, double frac) {
    Pixel4 out;
    for (int i = 0; i < 3; i++) {
        double v = (double)fg.c[i] * frac + 255.0 * (1.0 - frac);
        if (v < 0.0)
            v = 0.0;
        if (v > 255.0)
            v = 255.0;
        out.c[i] = (unsigned char)(v + 0.5);
    }
    out.c[3] = 255;
    return out;
}

@interface VectorDrawDelegate : NSObject
- (void)drawOverlap:(NSCustomImageRep *)rep;
- (void)drawRightHalf:(NSCustomImageRep *)rep;
@end

@implementation VectorDrawDelegate
- (void)drawOverlap:(NSCustomImageRep *)rep {
    NSSize sz = [rep size];
    [[NSColor redColor] setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, sz.width * 0.75, sz.height));
    [[NSColor blueColor] setFill];
    NSRectFill(NSMakeRect(sz.width * 0.25, 0.0, sz.width * 0.75, sz.height));
}

- (void)drawRightHalf:(NSCustomImageRep *)rep {
    NSSize sz = [rep size];
    [[NSColor redColor] setFill];
    NSRectFill(NSMakeRect(sz.width * 0.5, 0.0, sz.width * 0.5, sz.height));
}
@end

static NSBitmapImageRep *render_block_clear(int ptW, int ptH, int scale, void (^block)(void)) {
    NSBitmapImageRep *rep = make_canvas(ptW, ptH, scale);
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    CGContextRef cg = [ctx CGContext];
    CGContextClearRect(cg, CGRectMake(0.0, 0.0, (CGFloat)(ptW * scale), (CGFloat)(ptH * scale)));
    if (scale != 1)
        CGContextScaleCTM(cg, (CGFloat)scale, (CGFloat)scale);
    block();
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}

static Pixel4 calibrate_color(NSColor *color) {
    NSBitmapImageRep *rep = make_canvas(16, 16, 1);
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    [color setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, 16.0, 16.0));
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    Pixel4 px = sample_pt(rep, 1, 8, 8);
    [rep release];
    return px;
}

static NSBitmapImageRep *render_block(int ptW, int ptH, int scale, void (^block)(void)) {
    NSBitmapImageRep *rep = make_canvas(ptW, ptH, scale);
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    CGContextRef cg = [ctx CGContext];
    CGContextSaveGState(cg);
    if (scale > 1)
        CGContextScaleCTM(cg, (CGFloat)scale, (CGFloat)scale);
    [[NSColor whiteColor] setFill];
    NSRectFill(NSMakeRect(0.0, 0.0, (CGFloat)ptW, (CGFloat)ptH));
    block();
    CGContextRestoreGState(cg);
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}

static NSData *make_minimal_vector_pdf(void) {
    /* Valid minimal PDF 1.4: 16x16 page, blue full rect + red lower-right triangle. */
    const char *stream = "0 0 1 rg 0 0 16 16 re f 1 0 0 rg 0 0 m 16 0 l 16 16 l h f\n";
    NSMutableData *d = [NSMutableData data];
    unsigned long off[5];
    [d appendBytes:"%PDF-1.4\n" length:9];
    off[1] = (unsigned long)[d length];
    const char *o1 = "1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
    [d appendBytes:o1 length:strlen(o1)];
    off[2] = (unsigned long)[d length];
    const char *o2 = "2 0 obj\n<< /Type /Pages /Kids [3 0 R] /Count 1 >>\nendobj\n";
    [d appendBytes:o2 length:strlen(o2)];
    off[3] = (unsigned long)[d length];
    const char *o3 =
        "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 16 16] /Contents 4 0 R >>\nendobj\n";
    [d appendBytes:o3 length:strlen(o3)];
    off[4] = (unsigned long)[d length];
    char o4hdr[128];
    snprintf(o4hdr, sizeof(o4hdr), "4 0 obj\n<< /Length %lu >>\nstream\n",
             (unsigned long)strlen(stream));
    [d appendBytes:o4hdr length:strlen(o4hdr)];
    [d appendBytes:stream length:strlen(stream)];
    const char *o4end = "endstream\nendobj\n";
    [d appendBytes:o4end length:strlen(o4end)];
    unsigned long xrefOff = (unsigned long)[d length];
    char xref[256];
    snprintf(xref, sizeof(xref),
             "xref\n0 5\n0000000000 65535 f \n%010lu 00000 n \n%010lu 00000 n \n"
             "%010lu 00000 n \n%010lu 00000 n \ntrailer\n<< /Size 5 /Root 1 0 R >>\n"
             "startxref\n%lu\n%%%%EOF\n",
             off[1], off[2], off[3], off[4], xrefOff);
    [d appendBytes:xref length:strlen(xref)];
    return d;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    Pixel4 whitePx = calibrate_color([NSColor whiteColor]);
    Pixel4 redPx = calibrate_color([NSColor redColor]);
    Pixel4 greenPx = calibrate_color([NSColor greenColor]);
    Pixel4 bluePx = calibrate_color([NSColor blueColor]);
    printf("INFO calibrated: white=(%u,%u,%u) red=(%u,%u,%u) green=(%u,%u,%u) blue=(%u,%u,%u)\n",
           whitePx.c[0], whitePx.c[1], whitePx.c[2], redPx.c[0], redPx.c[1], redPx.c[2],
           greenPx.c[0], greenPx.c[1], greenPx.c[2], bluePx.c[0], bluePx.c[1], bluePx.c[2]);
    check_cond("calibrated_colors_distinct",
               !pixel_matches(whitePx, redPx, 40) && !pixel_matches(redPx, greenPx, 40) &&
                   !pixel_matches(greenPx, bluePx, 40) && !pixel_matches(bluePx, whitePx, 40));

    /* ---- Case 1: Flipped NSImage drawn via lockFocus -> drawInRect: ---- */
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
        NSBitmapImageRep *rep = render_block(80, 80, s, ^{
            [flippedImg drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                          fromRect:NSZeroRect
                         operation:NSCompositingOperationSourceOver
                          fraction:1.0];
        });
        Pixel4 tl = sample_pt(rep, s, 24, 56);
        Pixel4 tr = sample_pt(rep, s, 56, 56);
        Pixel4 bl = sample_pt(rep, s, 24, 24);
        Pixel4 br = sample_pt(rep, s, 56, 24);
        /* Also check bottom-left sub-quadrants (independent of @2x backing scale). */
        Pixel4 blSub = sample_pt(rep, s, 16, 16);
        Pixel4 tlSub = sample_pt(rep, s, 16, 36);
        char key[80];
        printf("INFO case1_flipped_lockfocus_%dx: tl=(%u,%u,%u) tr=(%u,%u,%u) bl=(%u,%u,%u) "
               "br=(%u,%u,%u) blSub=(%u,%u,%u) tlSub=(%u,%u,%u)\n",
               s, tl.c[0], tl.c[1], tl.c[2], tr.c[0], tr.c[1], tr.c[2], bl.c[0], bl.c[1], bl.c[2],
               br.c[0], br.c[1], br.c[2], blSub.c[0], blSub.c[1], blSub.c[2], tlSub.c[0],
               tlSub.c[1], tlSub.c[2]);
        snprintf(key, sizeof(key), "case1_flipped_lockfocus_%dx_nonblank", s);
        check_cond(key, !pixel_matches(bl, whitePx, 20) || !pixel_matches(blSub, whitePx, 20));
        snprintf(key, sizeof(key), "case1_flipped_lockfocus_%dx_top_green", s);
        check_cond(key, pixel_matches(tl, greenPx, 20) && pixel_matches(tr, greenPx, 20));
        snprintf(key, sizeof(key), "case1_flipped_lockfocus_%dx_bot_blue", s);
        check_cond(key, pixel_matches(bl, bluePx, 20) && pixel_matches(br, bluePx, 20));
        [rep release];
    }
    [flippedImg release];

    /* ---- Case 2: NSBitmapImageRep + setFlipped:YES -> drawInRect: ---- */
    NSBitmapImageRep *bmpFlip = make_canvas(64, 64, 1);
    {
        NSGraphicsContext *c = [NSGraphicsContext graphicsContextWithBitmapImageRep:bmpFlip];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:c];
        [[NSColor blueColor] setFill];
        NSRectFill(NSMakeRect(0.0, 0.0, 64.0, 32.0));
        [[NSColor redColor] setFill];
        NSRectFill(NSMakeRect(0.0, 32.0, 64.0, 32.0));
        [c flushGraphics];
        [NSGraphicsContext restoreGraphicsState];
    }
    NSImage *bmpFlipImg = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
    [bmpFlipImg addRepresentation:bmpFlip];
    [bmpFlip release];
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    [bmpFlipImg setFlipped:YES];
#pragma clang diagnostic pop

    for (int s = 1; s <= 2; s++) {
        NSBitmapImageRep *rep = render_block(80, 80, s, ^{
            [bmpFlipImg drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                          fromRect:NSZeroRect
                         operation:NSCompositingOperationSourceOver
                          fraction:1.0];
        });
        Pixel4 tl = sample_pt(rep, s, 24, 56);
        Pixel4 tr = sample_pt(rep, s, 56, 56);
        Pixel4 bl = sample_pt(rep, s, 24, 24);
        Pixel4 br = sample_pt(rep, s, 56, 24);
        char key[80];
        printf("INFO case2_bmp_setflipped_%dx: tl=(%u,%u,%u) tr=(%u,%u,%u) bl=(%u,%u,%u) "
               "br=(%u,%u,%u)\n",
               s, tl.c[0], tl.c[1], tl.c[2], tr.c[0], tr.c[1], tr.c[2], bl.c[0], bl.c[1], bl.c[2],
               br.c[0], br.c[1], br.c[2]);
        snprintf(key, sizeof(key), "case2_bmp_setflipped_%dx_top_blue", s);
        check_cond(key, pixel_matches(tl, bluePx, 20) && pixel_matches(tr, bluePx, 20));
        snprintf(key, sizeof(key), "case2_bmp_setflipped_%dx_bot_red", s);
        check_cond(key, pixel_matches(bl, redPx, 20) && pixel_matches(br, redPx, 20));
        [rep release];
    }
    [bmpFlipImg release];

    /* ---- Case 3: lockFocus on an existing NSBitmapImageRep-backed NSImage ---- */
    NSBitmapImageRep *seedRep = make_canvas(64, 64, 1);
    {
        NSGraphicsContext *c = [NSGraphicsContext graphicsContextWithBitmapImageRep:seedRep];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:c];
        [[NSColor blueColor] setFill];
        NSRectFill(NSMakeRect(0.0, 0.0, 64.0, 64.0));
        [c flushGraphics];
        [NSGraphicsContext restoreGraphicsState];
    }
    NSImage *existingBmpImg = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
    [existingBmpImg addRepresentation:seedRep];
    [seedRep release];

    [existingBmpImg lockFocus];
    [[NSColor redColor] setFill];
    NSRectFill(NSMakeRect(0.0, 32.0, 64.0, 32.0));
    [existingBmpImg unlockFocus];

    NSUInteger repCountAfterLock = [[existingBmpImg representations] count];
    printf("INFO case3_existing_bmp_reps_count: %lu\n", (unsigned long)repCountAfterLock);
    check_cond("case3_existing_bmp_replaces_stale_rep", repCountAfterLock == 1);

    for (int s = 1; s <= 2; s++) {
        NSBitmapImageRep *rep = render_block(80, 80, s, ^{
            [existingBmpImg drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                              fromRect:NSZeroRect
                             operation:NSCompositingOperationSourceOver
                              fraction:1.0];
        });
        Pixel4 tl = sample_pt(rep, s, 24, 56);
        Pixel4 tr = sample_pt(rep, s, 56, 56);
        Pixel4 bl = sample_pt(rep, s, 24, 24);
        Pixel4 br = sample_pt(rep, s, 56, 24);
        char key[80];
        printf("INFO case3_existing_bmp_%dx: tl=(%u,%u,%u) tr=(%u,%u,%u) bl=(%u,%u,%u) "
               "br=(%u,%u,%u)\n",
               s, tl.c[0], tl.c[1], tl.c[2], tr.c[0], tr.c[1], tr.c[2], bl.c[0], bl.c[1], bl.c[2],
               br.c[0], br.c[1], br.c[2]);
        snprintf(key, sizeof(key), "case3_existing_bmp_%dx_top_red", s);
        check_cond(key, pixel_matches(tl, redPx, 20) && pixel_matches(tr, redPx, 20));
        snprintf(key, sizeof(key), "case3_existing_bmp_%dx_bot_blue", s);
        check_cond(key, pixel_matches(bl, bluePx, 20) && pixel_matches(br, bluePx, 20));
        [rep release];
    }
    [existingBmpImg release];

    /* ---- Case 4: Vector images (NSCustomImageRep + NSPDFImageRep):
     * draw 1x -> TIFFRepresentation -> verify original rep kept -> draw 4x crisp ---- */
    {
        /* 4a: NSCustomImageRep (imageWithSize:flipped:drawingHandler:) */
        NSImage *vecImg =
            [NSImage imageWithSize:NSMakeSize(16.0, 16.0)
                           flipped:NO
                    drawingHandler:^BOOL(NSRect dstRect) {
                        [[NSColor blueColor] setFill];
                        NSRectFill(dstRect);
                        NSBezierPath *tri = [NSBezierPath bezierPath];
                        [tri moveToPoint:NSMakePoint(NSMinX(dstRect), NSMinY(dstRect))];
                        [tri lineToPoint:NSMakePoint(NSMaxX(dstRect), NSMinY(dstRect))];
                        [tri lineToPoint:NSMakePoint(NSMaxX(dstRect), NSMaxY(dstRect))];
                        [tri closePath];
                        [[NSColor redColor] setFill];
                        [tri fill];
                        return YES;
                    }];
        NSBitmapImageRep *vec1x = render_block(16, 16, 1, ^{
            [vecImg drawInRect:NSMakeRect(0.0, 0.0, 16.0, 16.0)
                      fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver
                      fraction:1.0];
        });
        [vec1x release];
        NSData *vecTiff = [vecImg TIFFRepresentation];
        NSArray *vecRepsAfter = [vecImg representations];
        BOOL hasCustomRepAfter = NO;
        for (NSImageRep *r in vecRepsAfter) {
            if ([r isKindOfClass:[NSCustomImageRep class]])
                hasCustomRepAfter = YES;
        }
        printf("INFO case4_custom: tiffBytes=%lu repsCount=%lu hasCustomRep=%d\n",
               (unsigned long)[vecTiff length], (unsigned long)[vecRepsAfter count],
               hasCustomRepAfter ? 1 : 0);
        check_cond("case4_custom_tiff_nonempty", vecTiff != nil && [vecTiff length] > 0);
        check_cond("case4_custom_keeps_rep", hasCustomRepAfter && [vecRepsAfter count] == 1);

        NSBitmapImageRep *vec4x = render_block(64, 64, 1, ^{
            [vecImg drawInRect:NSMakeRect(0.0, 0.0, 64.0, 64.0)
                      fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver
                      fraction:1.0];
        });
        Pixel4 vRedNear = sample_pt(vec4x, 1, 34, 30);
        Pixel4 vBlueNear = sample_pt(vec4x, 1, 30, 34);
        printf("INFO case4_custom_4x: redNear=(%u,%u,%u) blueNear=(%u,%u,%u)\n", vRedNear.c[0],
               vRedNear.c[1], vRedNear.c[2], vBlueNear.c[0], vBlueNear.c[1], vBlueNear.c[2]);
        check_cond("case4_custom_4x_vector_crisp",
                   pixel_matches(vRedNear, redPx, 30) && pixel_matches(vBlueNear, bluePx, 30));
        [vec4x release];
        fflush(stdout);

        /* ---- Case 5: Vector rep transparency layer (fraction < 1, Copy, SourceAtop)
         * Tested at 1x and 2x for both NSCustomImageRep drawSelector and drawingHandler. ---- */
        VectorDrawDelegate *vdel = [[VectorDrawDelegate alloc] init];
        Pixel4 redHalf = blend_over_white(redPx, 0.5);
        Pixel4 blueHalf = blend_over_white(bluePx, 0.5);

        NSImage *overlapSelImg = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
        NSCustomImageRep *overlapSelRep =
            [[NSCustomImageRep alloc] initWithDrawSelector:@selector(drawOverlap:) delegate:vdel];
        [overlapSelRep setSize:NSMakeSize(64.0, 64.0)];
        [overlapSelImg addRepresentation:overlapSelRep];
        [overlapSelRep release];

        NSImage *overlapBlockImg = [NSImage
             imageWithSize:NSMakeSize(64.0, 64.0)
                   flipped:NO
            drawingHandler:^BOOL(NSRect dstRect) {
                [[NSColor redColor] setFill];
                NSRectFill(NSMakeRect(NSMinX(dstRect), NSMinY(dstRect), NSWidth(dstRect) * 0.75,
                                      NSHeight(dstRect)));
                [[NSColor blueColor] setFill];
                NSRectFill(NSMakeRect(NSMinX(dstRect) + NSWidth(dstRect) * 0.25, NSMinY(dstRect),
                                      NSWidth(dstRect) * 0.75, NSHeight(dstRect)));
                return YES;
            }];

        NSImage *halfSelImg = [[NSImage alloc] initWithSize:NSMakeSize(64.0, 64.0)];
        NSCustomImageRep *halfSelRep =
            [[NSCustomImageRep alloc] initWithDrawSelector:@selector(drawRightHalf:) delegate:vdel];
        [halfSelRep setSize:NSMakeSize(64.0, 64.0)];
        [halfSelImg addRepresentation:halfSelRep];
        [halfSelRep release];

        NSImage *halfBlockImg = [NSImage
             imageWithSize:NSMakeSize(64.0, 64.0)
                   flipped:NO
            drawingHandler:^BOOL(NSRect dstRect) {
                [[NSColor redColor] setFill];
                NSRectFill(NSMakeRect(NSMinX(dstRect) + NSWidth(dstRect) * 0.5, NSMinY(dstRect),
                                      NSWidth(dstRect) * 0.5, NSHeight(dstRect)));
                return YES;
            }];

        NSImage *overlapImgs[2] = {overlapSelImg, overlapBlockImg};
        NSImage *halfImgs[2] = {halfSelImg, halfBlockImg};
        const char *kindNames[2] = {"selector", "handler"};

        for (int k = 0; k < 2; k++) {
            NSImage *curOverlap = overlapImgs[k];
            NSImage *curHalf = halfImgs[k];
            for (int s = 1; s <= 2; s++) {
                char key[96];

                /* 5a: Overlapping shapes at fraction=0.5 on white must fade as one image */
                NSBitmapImageRep *fRep = render_block(80, 80, s, ^{
                    [curOverlap drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                                  fromRect:NSZeroRect
                                 operation:NSCompositingOperationSourceOver
                                  fraction:0.5];
                });
                Pixel4 pRed = sample_pt(fRep, s, 16, 40);
                Pixel4 pMid = sample_pt(fRep, s, 40, 40);
                Pixel4 pBlue = sample_pt(fRep, s, 64, 40);
                printf("INFO case5_frac_%s_%dx: red=(%u,%u,%u) mid=(%u,%u,%u) blue=(%u,%u,%u)\n",
                       kindNames[k], s, pRed.c[0], pRed.c[1], pRed.c[2], pMid.c[0], pMid.c[1],
                       pMid.c[2], pBlue.c[0], pBlue.c[1], pBlue.c[2]);
                snprintf(key, sizeof(key), "case5_frac_%s_%dx_red", kindNames[k], s);
                check_cond(key, pixel_matches(pRed, redHalf, 16));
                snprintf(key, sizeof(key), "case5_frac_%s_%dx_overlap_no_bleed", kindNames[k], s);
                check_cond(key, pixel_matches(pMid, blueHalf, 16));
                snprintf(key, sizeof(key), "case5_frac_%s_%dx_blue", kindNames[k], s);
                check_cond(key, pixel_matches(pBlue, blueHalf, 16));
                [fRep release];

                /* 5b: Copy operation on opaque green canvas clears transparent half of image */
                NSBitmapImageRep *cRep = render_block_clear(80, 80, s, ^{
                    [[NSColor greenColor] setFill];
                    NSRectFill(NSMakeRect(0.0, 0.0, 80.0, 80.0));
                    [curHalf drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                               fromRect:NSZeroRect
                              operation:NSCompositingOperationCopy
                               fraction:1.0];
                });
                Pixel4 cLeft = sample_pt(cRep, s, 24, 40);
                Pixel4 cRight = sample_pt(cRep, s, 56, 40);
                Pixel4 cOut = sample_pt(cRep, s, 2, 40);
                printf("INFO case5_copy_%s_%dx: left=(%u,%u,%u,%u) right=(%u,%u,%u,%u) "
                       "out=(%u,%u,%u,%u)\n",
                       kindNames[k], s, cLeft.c[0], cLeft.c[1], cLeft.c[2], cLeft.c[3], cRight.c[0],
                       cRight.c[1], cRight.c[2], cRight.c[3], cOut.c[0], cOut.c[1], cOut.c[2],
                       cOut.c[3]);
                snprintf(key, sizeof(key), "case5_copy_%s_%dx_clears_left", kindNames[k], s);
                check_cond(key, cLeft.c[3] <= 10);
                snprintf(key, sizeof(key), "case5_copy_%s_%dx_paints_right", kindNames[k], s);
                check_cond(key, cRight.c[3] >= 245 && pixel_matches(cRight, redPx, 20));
                snprintf(key, sizeof(key), "case5_copy_%s_%dx_keeps_outside", kindNames[k], s);
                check_cond(key, cOut.c[3] >= 245 && pixel_matches(cOut, greenPx, 20));
                [cRep release];

                /* 5c: SourceAtop onto half-transparent canvas keeps top transparent and paints
                 * bottom with group-composited vector image */
                NSBitmapImageRep *aRep = render_block_clear(80, 80, s, ^{
                    [[NSColor greenColor] setFill];
                    NSRectFill(NSMakeRect(0.0, 0.0, 80.0, 40.0));
                    [curOverlap drawInRect:NSMakeRect(8.0, 8.0, 64.0, 64.0)
                                  fromRect:NSZeroRect
                                 operation:NSCompositingOperationSourceAtop
                                  fraction:1.0];
                });
                Pixel4 aTopMid = sample_pt(aRep, s, 40, 56);
                Pixel4 aBotRed = sample_pt(aRep, s, 16, 24);
                Pixel4 aBotMid = sample_pt(aRep, s, 40, 24);
                printf("INFO case5_atop_%s_%dx: topMid=(%u,%u,%u,%u) botRed=(%u,%u,%u,%u) "
                       "botMid=(%u,%u,%u,%u)\n",
                       kindNames[k], s, aTopMid.c[0], aTopMid.c[1], aTopMid.c[2], aTopMid.c[3],
                       aBotRed.c[0], aBotRed.c[1], aBotRed.c[2], aBotRed.c[3], aBotMid.c[0],
                       aBotMid.c[1], aBotMid.c[2], aBotMid.c[3]);
                snprintf(key, sizeof(key), "case5_atop_%s_%dx_top_clear", kindNames[k], s);
                check_cond(key, aTopMid.c[3] <= 10);
                snprintf(key, sizeof(key), "case5_atop_%s_%dx_bot_red", kindNames[k], s);
                check_cond(key, aBotRed.c[3] >= 245 && pixel_matches(aBotRed, redPx, 20));
                snprintf(key, sizeof(key), "case5_atop_%s_%dx_bot_overlap_blue", kindNames[k], s);
                check_cond(key, aBotMid.c[3] >= 245 && pixel_matches(aBotMid, bluePx, 20));
                [aRep release];
            }
        }
        [overlapSelImg release];
        [halfSelImg release];
        [vdel release];
        fflush(stdout);

        /* 4b: NSPDFImageRep */
        NSData *pdfData = make_minimal_vector_pdf();
        NSPDFImageRep *pdfRep = [NSPDFImageRep imageRepWithData:pdfData];
        NSImage *pdfImg = [[NSImage alloc] initWithSize:NSMakeSize(16.0, 16.0)];
        if (pdfRep != nil)
            [pdfImg addRepresentation:pdfRep];

        /* Draw at 1x */
        NSBitmapImageRep *pdf1x = render_block(16, 16, 1, ^{
            [pdfImg drawInRect:NSMakeRect(0.0, 0.0, 16.0, 16.0)
                      fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver
                      fraction:1.0];
        });
        [pdf1x release];

        /* Call TIFFRepresentation and verify NSPDFImageRep is preserved */
        NSData *pdfTiff = [pdfImg TIFFRepresentation];
        NSArray *pdfRepsAfter = [pdfImg representations];
        BOOL hasPdfRepAfter = NO;
        for (NSImageRep *r in pdfRepsAfter) {
            if ([r isKindOfClass:[NSPDFImageRep class]])
                hasPdfRepAfter = YES;
        }
        printf("INFO case4_pdf: tiffBytes=%lu repsCount=%lu hasPdfRep=%d\n",
               (unsigned long)[pdfTiff length], (unsigned long)[pdfRepsAfter count],
               hasPdfRepAfter ? 1 : 0);
        check_cond("case4_pdf_tiff_nonempty", pdfTiff != nil && [pdfTiff length] > 0);
        check_cond("case4_pdf_keeps_pdf_rep", hasPdfRepAfter && [pdfRepsAfter count] == 1);

        /* Draw at 4x (64x64) and verify diagonal sharpness 1px off the 4x diagonal */
        NSBitmapImageRep *pdf4x = render_block(64, 64, 1, ^{
            [pdfImg drawInRect:NSMakeRect(0.0, 0.0, 64.0, 64.0)
                      fromRect:NSZeroRect
                     operation:NSCompositingOperationSourceOver
                      fraction:1.0];
        });
        Pixel4 pRedNear = sample_pt(pdf4x, 1, 34, 30);
        Pixel4 pBlueNear = sample_pt(pdf4x, 1, 30, 34);
        Pixel4 pRedFar = sample_pt(pdf4x, 1, 48, 16);
        Pixel4 pBlueFar = sample_pt(pdf4x, 1, 16, 48);
        printf("INFO case4_pdf_4x: redNear=(%u,%u,%u) blueNear=(%u,%u,%u) redFar=(%u,%u,%u) "
               "blueFar=(%u,%u,%u)\n",
               pRedNear.c[0], pRedNear.c[1], pRedNear.c[2], pBlueNear.c[0], pBlueNear.c[1],
               pBlueNear.c[2], pRedFar.c[0], pRedFar.c[1], pRedFar.c[2], pBlueFar.c[0],
               pBlueFar.c[1], pBlueFar.c[2]);
        check_cond("case4_pdf_4x_vector_crisp",
                   pixel_matches(pRedNear, redPx, 30) && pixel_matches(pBlueNear, bluePx, 30) &&
                       pixel_matches(pRedFar, redPx, 30) && pixel_matches(pBlueFar, bluePx, 30));
        [pdf4x release];
        [pdfImg release];
    }

    printf("CHECKS=%d\nFAILS=%d\nAPPKIT-NSIMAGE-LOCKFOCUS-PROBE-DONE\n", g_pass + g_fail, g_fail);
    [pool release];
    return g_fail == 0 ? 0 : 1;
}
