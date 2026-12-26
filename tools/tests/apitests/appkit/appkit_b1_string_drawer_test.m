/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

/* appkit_b1_string_drawer_test.m -- Differential pixel test for NSStringDrawer
 * tail truncation (U+2026 ellipsis) and left/center/right alignment in normal
 * and narrow rectangles for both NSString and NSAttributedString.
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

typedef struct {
    int inkCount;
    int minX;
    int maxX;
    int minY;
    int maxY;
    int outsideInk;
} InkBox;

static NSBitmapImageRep *make_white_canvas(int ptW, int ptH, int scale) {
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
    if (!rep)
        return nil;
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    CGContextRef cg = [ctx CGContext];
    CGContextSaveGState(cg);
    if (scale > 1)
        CGContextScaleCTM(cg, (CGFloat)scale, (CGFloat)scale);
    [[NSColor whiteColor] setFill];
    NSRectFill(NSMakeRect(0, 0, (CGFloat)ptW, (CGFloat)ptH));
    CGContextRestoreGState(cg);
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];
    return rep;
}

static InkBox measure_ink(NSBitmapImageRep *rep, NSRect allowedPtRect, int scale) {
    InkBox box;
    box.inkCount = 0;
    box.minX = 1 << 20;
    box.maxX = -1;
    box.minY = 1 << 20;
    box.maxY = -1;
    box.outsideInk = 0;

    int w = (int)[rep pixelsWide];
    int h = (int)[rep pixelsHigh];
    int bpr = (int)[rep bytesPerRow];
    const uint8_t *base = [rep bitmapData];

    /* White background pixel at (0,0) top-left corner */
    const uint8_t *bg = base;

    int allowX0 = (int)floor(allowedPtRect.origin.x * scale) - 1;
    int allowX1 = (int)ceil((allowedPtRect.origin.x + allowedPtRect.size.width) * scale) + 1;
    int allowY0 = (int)floor(allowedPtRect.origin.y * scale) - 1;
    int allowY1 = (int)ceil((allowedPtRect.origin.y + allowedPtRect.size.height) * scale) + 1;

    for (int row = 0; row < h; row++) {
        int py = (h - 1) - row; /* bottom-left pixel y */
        const uint8_t *rp = base + (size_t)row * (size_t)bpr;
        for (int x = 0; x < w; x++) {
            int dr = abs((int)rp[x * 4 + 0] - (int)bg[0]);
            int dg = abs((int)rp[x * 4 + 1] - (int)bg[1]);
            int db = abs((int)rp[x * 4 + 2] - (int)bg[2]);
            int d = dr > dg ? (dr > db ? dr : db) : (dg > db ? dg : db);
            if (d > 24) {
                box.inkCount++;
                if (x < box.minX)
                    box.minX = x;
                if (x > box.maxX)
                    box.maxX = x;
                if (py < box.minY)
                    box.minY = py;
                if (py > box.maxY)
                    box.maxY = py;
                if (x < allowX0 || x > allowX1 || py < allowY0 || py > allowY1) {
                    box.outsideInk++;
                }
            }
        }
    }
    return box;
}

static NSDictionary *make_attrs(NSTextAlignment align, NSLineBreakMode lbm) {
    NSMutableParagraphStyle *ps = [[[NSMutableParagraphStyle alloc] init] autorelease];
    [ps setAlignment:align];
    [ps setLineBreakMode:lbm];
    SEL tightSel = NSSelectorFromString(@"setTighteningFactorForTruncation:");
    if ([ps respondsToSelector:tightSel]) {
        void (*fn)(id, SEL, float) = (void (*)(id, SEL, float))[ps methodForSelector:tightSel];
        fn(ps, tightSel, 0.0f);
    }
    return [NSDictionary dictionaryWithObjectsAndKeys:[NSFont systemFontOfSize:13.0],
                                                      NSFontAttributeName, [NSColor blackColor],
                                                      NSForegroundColorAttributeName, ps,
                                                      NSParagraphStyleAttributeName, nil];
}

static InkBox render_string_in_rect(NSString *str, NSDictionary *attrs, NSRect rect,
                                    BOOL asAttributed, int canvasW, int canvasH, int scale) {
    NSBitmapImageRep *rep = make_white_canvas(canvasW, canvasH, scale);
    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];
    CGContextRef cg = [ctx CGContext];
    CGContextSaveGState(cg);
    if (scale > 1)
        CGContextScaleCTM(cg, (CGFloat)scale, (CGFloat)scale);
    if (asAttributed) {
        NSAttributedString *as = [[[NSAttributedString alloc] initWithString:str
                                                                  attributes:attrs] autorelease];
        [as drawInRect:rect];
    } else {
        [str drawInRect:rect withAttributes:attrs];
    }
    CGContextRestoreGState(cg);
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];

    InkBox box = measure_ink(rep, rect, scale);
    [rep release];
    return box;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    int scale = 2;
    NSRect rect = NSMakeRect(20.0, 10.0, 160.0, 22.0);
    int rLeftPx = (int)(rect.origin.x * scale);
    int rRightPx = (int)((rect.origin.x + rect.size.width) * scale);
    int rMidPx = (rLeftPx + rRightPx) / 2;

    /* ---- 1. Short string fitting in rect: left, center, right ---- */
    NSString *shortStr = @"256 GB";
    for (int asAttr = 0; asAttr <= 1; asAttr++) {
        const char *kind = asAttr ? "attr" : "str";
        InkBox bL = render_string_in_rect(
            shortStr, make_attrs(NSTextAlignmentLeft, NSLineBreakByTruncatingTail), rect, asAttr,
            220, 44, scale);
        InkBox bC = render_string_in_rect(
            shortStr, make_attrs(NSTextAlignmentCenter, NSLineBreakByTruncatingTail), rect, asAttr,
            220, 44, scale);
        InkBox bR = render_string_in_rect(
            shortStr, make_attrs(NSTextAlignmentRight, NSLineBreakByTruncatingTail), rect, asAttr,
            220, 44, scale);

        printf("INFO fit_%s_left: ink=%d minX=%d maxX=%d outside=%d (rect=%d..%d)\n", kind,
               bL.inkCount, bL.minX, bL.maxX, bL.outsideInk, rLeftPx, rRightPx);
        printf("INFO fit_%s_center: ink=%d minX=%d maxX=%d outside=%d (mid=%d)\n", kind,
               bC.inkCount, bC.minX, bC.maxX, bC.outsideInk, rMidPx);
        printf("INFO fit_%s_right: ink=%d minX=%d maxX=%d outside=%d (rect=%d..%d)\n", kind,
               bR.inkCount, bR.minX, bR.maxX, bR.outsideInk, rLeftPx, rRightPx);

        char key[80];
        snprintf(key, sizeof(key), "fit_%s_left_flush", kind);
        check_cond(key, bL.inkCount > 0 && bL.minX < rLeftPx + 20 && bL.maxX < rMidPx &&
                            bL.outsideInk == 0);
        snprintf(key, sizeof(key), "fit_%s_center_centered", kind);
        int cMid = (bC.minX + bC.maxX) / 2;
        check_cond(key, bC.inkCount > 0 && abs(cMid - rMidPx) <= 12 && bC.outsideInk == 0);
        snprintf(key, sizeof(key), "fit_%s_right_flush", kind);
        check_cond(key, bR.inkCount > 0 && bR.maxX > rRightPx - 20 && bR.minX > rMidPx &&
                            bR.outsideInk == 0);
    }

    /* ---- 2. Long overflowing string with NSLineBreakByTruncatingTail ---- */
    NSString *longStr =
        @"Macintosh HD - Extraordinarily Long Volume Description That Must Truncate Cleanly";
    for (int asAttr = 0; asAttr <= 1; asAttr++) {
        const char *kind = asAttr ? "attr" : "str";
        InkBox bL = render_string_in_rect(
            longStr, make_attrs(NSTextAlignmentLeft, NSLineBreakByTruncatingTail), rect, asAttr,
            220, 44, scale);
        InkBox bC = render_string_in_rect(
            longStr, make_attrs(NSTextAlignmentCenter, NSLineBreakByTruncatingTail), rect, asAttr,
            220, 44, scale);
        InkBox bR = render_string_in_rect(
            longStr, make_attrs(NSTextAlignmentRight, NSLineBreakByTruncatingTail), rect, asAttr,
            220, 44, scale);

        printf("INFO trunc_%s_left: ink=%d minX=%d maxX=%d outside=%d\n", kind, bL.inkCount,
               bL.minX, bL.maxX, bL.outsideInk);
        printf("INFO trunc_%s_center: ink=%d minX=%d maxX=%d outside=%d\n", kind, bC.inkCount,
               bC.minX, bC.maxX, bC.outsideInk);
        printf("INFO trunc_%s_right: ink=%d minX=%d maxX=%d outside=%d\n", kind, bR.inkCount,
               bR.minX, bR.maxX, bR.outsideInk);

        char key[80];
        snprintf(key, sizeof(key), "trunc_%s_left_visible_and_clipped", kind);
        check_cond(key, bL.inkCount > 20 && bL.minX >= rLeftPx - 2 && bL.maxX <= rRightPx + 2 &&
                            bL.outsideInk == 0);
        snprintf(key, sizeof(key), "trunc_%s_center_visible_and_clipped", kind);
        check_cond(key, bC.inkCount > 20 && bC.minX >= rLeftPx - 2 && bC.maxX <= rRightPx + 2 &&
                            bC.outsideInk == 0);
        snprintf(key, sizeof(key), "trunc_%s_right_visible_and_clipped", kind);
        check_cond(key, bR.inkCount > 20 && bR.minX >= rLeftPx - 2 && bR.maxX <= rRightPx + 2 &&
                            bR.outsideInk == 0);
    }

    /* ---- 3. Very narrow rect (smaller than ellipsis width) ---- */
    NSRect narrowRect = NSMakeRect(20.0, 10.0, 6.0, 22.0);
    for (int asAttr = 0; asAttr <= 1; asAttr++) {
        const char *kind = asAttr ? "attr" : "str";
        InkBox bL = render_string_in_rect(
            @"Volume", make_attrs(NSTextAlignmentLeft, NSLineBreakByTruncatingTail), narrowRect,
            asAttr, 220, 44, scale);
        InkBox bR = render_string_in_rect(
            @"Volume", make_attrs(NSTextAlignmentRight, NSLineBreakByTruncatingTail), narrowRect,
            asAttr, 220, 44, scale);
        printf("INFO narrow_%s_left: ink=%d outside=%d | right: ink=%d outside=%d\n", kind,
               bL.inkCount, bL.outsideInk, bR.inkCount, bR.outsideInk);
        char key[80];
        snprintf(key, sizeof(key), "narrow_%s_left_no_overflow", kind);
        check_cond(key, bL.outsideInk == 0);
        snprintf(key, sizeof(key), "narrow_%s_right_no_overflow", kind);
        check_cond(key, bR.outsideInk == 0);
    }

    /* ---- 4. Ellipsis width check: U+2026 vs ASCII "..." ---- */
    NSDictionary *plainAttrs = make_attrs(NSTextAlignmentLeft, NSLineBreakByClipping);
    CGFloat wUnicode = [@"\u2026" sizeWithAttributes:plainAttrs].width;
    CGFloat wAscii = [@"..." sizeWithAttributes:plainAttrs].width;
    printf("INFO ellipsis_width: unicode=%.2f ascii=%.2f\n", (double)wUnicode, (double)wAscii);

    /* Render a truncated "MMMMMMMMMMMMMMMM" into a tight rect, then compare against
     * explicit "M...M\u2026" vs "M...M..." across prefix lengths k=1..8 so differences
     * in lineFragmentPadding between macOS and EdenOS do not skew the glyph comparison. */
    NSString *baseStr = @"MMMMMMMMMMMMMMMM";
    CGFloat prefix4W =
        [[@"MMMM" stringByAppendingString:@"\u2026"] sizeWithAttributes:plainAttrs].width;
    NSRect tightRect = NSMakeRect(20.0, 10.0, ceil(prefix4W) + 2.0, 22.0);
    NSRect refRect = NSMakeRect(20.0, 10.0, ceil(prefix4W) + 40.0, 22.0);
    NSBitmapImageRep *repTrunc = make_white_canvas(220, 44, scale);
    {
        NSDictionary *tAttrs = make_attrs(NSTextAlignmentLeft, NSLineBreakByTruncatingTail);
        NSGraphicsContext *c1 = [NSGraphicsContext graphicsContextWithBitmapImageRep:repTrunc];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:c1];
        CGContextScaleCTM([c1 CGContext], scale, scale);
        [baseStr drawInRect:tightRect withAttributes:tAttrs];
        [c1 flushGraphics];
        [NSGraphicsContext restoreGraphicsState];
    }
    int bestDiffUni = 1 << 30;
    int bestDiffAsc = 1 << 30;
    int bestKUni = 0;
    int bestKAsc = 0;
    size_t totalBytes = (size_t)[repTrunc bytesPerRow] * (size_t)[repTrunc pixelsHigh];
    const uint8_t *pT = [repTrunc bitmapData];
    for (int k = 1; k <= 8; k++) {
        NSMutableString *prefix = [NSMutableString stringWithCapacity:(NSUInteger)k];
        for (int j = 0; j < k; j++)
            [prefix appendString:@"M"];

        NSBitmapImageRep *repUni = make_white_canvas(220, 44, scale);
        NSGraphicsContext *c2 = [NSGraphicsContext graphicsContextWithBitmapImageRep:repUni];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:c2];
        CGContextScaleCTM([c2 CGContext], scale, scale);
        [[prefix stringByAppendingString:@"\u2026"] drawInRect:refRect withAttributes:plainAttrs];
        [c2 flushGraphics];
        [NSGraphicsContext restoreGraphicsState];

        NSBitmapImageRep *repAsc = make_white_canvas(220, 44, scale);
        NSGraphicsContext *c3 = [NSGraphicsContext graphicsContextWithBitmapImageRep:repAsc];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:c3];
        CGContextScaleCTM([c3 CGContext], scale, scale);
        [[prefix stringByAppendingString:@"..."] drawInRect:refRect withAttributes:plainAttrs];
        [c3 flushGraphics];
        [NSGraphicsContext restoreGraphicsState];

        int diffUni = 0, diffAsc = 0;
        const uint8_t *pU = [repUni bitmapData];
        const uint8_t *pA = [repAsc bitmapData];
        for (size_t i = 0; i < totalBytes; i += 4) {
            if (abs((int)pT[i] - (int)pU[i]) > 24)
                diffUni++;
            if (abs((int)pT[i] - (int)pA[i]) > 24)
                diffAsc++;
        }
        if (diffUni < bestDiffUni) {
            bestDiffUni = diffUni;
            bestKUni = k;
        }
        if (diffAsc < bestDiffAsc) {
            bestDiffAsc = diffAsc;
            bestKAsc = k;
        }
        [repUni release];
        [repAsc release];
    }
    printf("INFO ellipsis_match: best_unicode=%d (k=%d) best_ascii=%d (k=%d)\n", bestDiffUni,
           bestKUni, bestDiffAsc, bestKAsc);
    check_cond("trunc_uses_unicode_ellipsis", bestDiffUni == 0 && bestDiffUni < bestDiffAsc);

    [repTrunc release];

    printf("SUMMARY: fails=%d\n", g_fails);
    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
