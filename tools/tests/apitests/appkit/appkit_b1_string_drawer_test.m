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

static int g_checks = 0;
static int g_fails = 0;

static void check_cond(const char *name, int cond) {
    g_checks++;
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

    /* ---- 5. Per-paragraph tail truncation (multiline & trailing newline) ---- */
    NSRect multiRect = NSMakeRect(20.0, 10.0, 120.0, 60.0);
    int mrLeftPx = (int)(multiRect.origin.x * scale);
    int mrRightPx = (int)((multiRect.origin.x + multiRect.size.width) * scale);
    NSDictionary *multiAttrs = make_attrs(NSTextAlignmentLeft, NSLineBreakByTruncatingTail);

    for (int asAttr = 0; asAttr <= 1; asAttr++) {
        const char *kind = asAttr ? "attr" : "str";

        /* Helper lambda-style measurement via NSBitmapImageRep horizontal bands. */
        NSString *cases[3] = {@"Wide first paragraph that definitely overflows\nSecond line",
                              @"First line\nWide second paragraph that definitely overflows",
                              @"Wide first paragraph that definitely overflows\n"};
        const char *cnames[3] = {"wide1_line2", "line1_wide2", "wide1_trailnl"};
        int expectedBands[3] = {2, 2, 1};

        for (int ci = 0; ci < 3; ci++) {
            NSBitmapImageRep *mrep = make_white_canvas(200, 80, scale);
            NSGraphicsContext *mctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:mrep];
            [NSGraphicsContext saveGraphicsState];
            [NSGraphicsContext setCurrentContext:mctx];
            CGContextScaleCTM([mctx CGContext], (CGFloat)scale, (CGFloat)scale);
            if (asAttr) {
                NSAttributedString *as =
                    [[[NSAttributedString alloc] initWithString:cases[ci]
                                                     attributes:multiAttrs] autorelease];
                [as drawInRect:multiRect];
            } else {
                [cases[ci] drawInRect:multiRect withAttributes:multiAttrs];
            }
            [mctx flushGraphics];
            [NSGraphicsContext restoreGraphicsState];

            InkBox mbox = measure_ink(mrep, multiRect, scale);
            int w = (int)[mrep pixelsWide];
            int h = (int)[mrep pixelsHigh];
            int bpr = (int)[mrep bytesPerRow];
            const uint8_t *base = [mrep bitmapData];
            const uint8_t *bg = base;

            int bandCount = 0;
            int bandInk[8] = {0};
            int bandMinX[8] = {0};
            int bandMaxX[8] = {0};
            int inBand = 0;
            int blankGap = 0;
            for (int row = 0; row < h; row++) {
                const uint8_t *rp = base + (size_t)row * (size_t)bpr;
                int rowInk = 0;
                int rMinX = 1 << 20, rMaxX = -1;
                for (int x = 0; x < w; x++) {
                    int dr = abs((int)rp[x * 4 + 0] - (int)bg[0]);
                    int dg = abs((int)rp[x * 4 + 1] - (int)bg[1]);
                    int db = abs((int)rp[x * 4 + 2] - (int)bg[2]);
                    int d = dr > dg ? (dr > db ? dr : db) : (dg > db ? dg : db);
                    if (d > 24) {
                        rowInk++;
                        if (x < rMinX)
                            rMinX = x;
                        if (x > rMaxX)
                            rMaxX = x;
                    }
                }
                if (rowInk > 0) {
                    if (!inBand) {
                        if (bandCount < 8) {
                            bandInk[bandCount] = 0;
                            bandMinX[bandCount] = 1 << 20;
                            bandMaxX[bandCount] = -1;
                        }
                        inBand = 1;
                    }
                    blankGap = 0;
                    if (bandCount < 8) {
                        bandInk[bandCount] += rowInk;
                        if (rMinX < bandMinX[bandCount])
                            bandMinX[bandCount] = rMinX;
                        if (rMaxX > bandMaxX[bandCount])
                            bandMaxX[bandCount] = rMaxX;
                    }
                } else if (inBand) {
                    blankGap++;
                    if (blankGap >= 2 * scale) {
                        bandCount++;
                        inBand = 0;
                        blankGap = 0;
                    }
                }
            }
            if (inBand)
                bandCount++;

            printf(
                "INFO multi_%s_%s: bands=%d outside=%d b0=(ink=%d x=%d..%d) b1=(ink=%d x=%d..%d)\n",
                kind, cnames[ci], bandCount, mbox.outsideInk, bandCount > 0 ? bandInk[0] : 0,
                bandCount > 0 ? bandMinX[0] : -1, bandCount > 0 ? bandMaxX[0] : -1,
                bandCount > 1 ? bandInk[1] : 0, bandCount > 1 ? bandMinX[1] : -1,
                bandCount > 1 ? bandMaxX[1] : -1);

            char key[96];
            snprintf(key, sizeof(key), "multi_%s_%s_band_count", kind, cnames[ci]);
            check_cond(key, bandCount == expectedBands[ci] && mbox.outsideInk == 0);
            snprintf(key, sizeof(key), "multi_%s_%s_line1_in_rect", kind, cnames[ci]);
            check_cond(key, bandCount >= 1 && bandInk[0] > 20 && bandMinX[0] >= mrLeftPx - 2 &&
                                bandMaxX[0] <= mrRightPx + 2);
            if (expectedBands[ci] == 2) {
                snprintf(key, sizeof(key), "multi_%s_%s_line2_in_rect", kind, cnames[ci]);
                check_cond(key, bandCount >= 2 && bandInk[1] > 20 && bandMinX[1] >= mrLeftPx - 2 &&
                                    bandMaxX[1] <= mrRightPx + 2);
            }
            [mrep release];
        }
    }

    /* ---- 6. Never cut inside a composed character (emoji, flags, combining accents) ---- */
    {
        NSDictionary *tAttrs = make_attrs(NSTextAlignmentLeft, NSLineBreakByTruncatingTail);
        NSDictionary *cAttrs = make_attrs(NSTextAlignmentLeft, NSLineBreakByClipping);

        struct ClusterCase {
            const char *name;
            NSString *fullStr;
            NSArray *validPrefixes;
            NSArray *invalidMidCuts;
        };

        /* Prefix each cluster with a visible ASCII letter so the string always has
         * positive advance width even on fonts without color emoji glyphs, while still
         * exercising NSStringDrawer's grapheme-cluster truncation across every cluster. */
        NSString *emojiStr = @"A\U0001F600B\U0001F600C\U0001F600D\U0001F600E\U0001F600F\U0001F600"
                             @"G\U0001F600H\U0001F600";
        NSMutableArray *emojiValid = [NSMutableArray array];
        NSMutableArray *emojiInvalid = [NSMutableArray array];
        [emojiValid addObject:@""];
        for (NSUInteger i = 0; i < [emojiStr length]; i += 3) {
            [emojiValid addObject:[emojiStr substringToIndex:i + 1]]; /* after ASCII */
            if (i + 3 < [emojiStr length])
                [emojiValid addObject:[emojiStr substringToIndex:i + 3]]; /* after emoji */
            [emojiInvalid addObject:[emojiStr substringToIndex:i + 2]];   /* split surrogate pair */
        }

        NSString *skinStr = @"A\U0001F44D\U0001F3FDB\U0001F44D\U0001F3FDC\U0001F44D\U0001F3FD"
                            @"D\U0001F44D\U0001F3FDE\U0001F44D\U0001F3FDF\U0001F44D\U0001F3FD";
        NSMutableArray *skinValid = [NSMutableArray array];
        NSMutableArray *skinInvalid = [NSMutableArray array];
        [skinValid addObject:@""];
        for (NSUInteger i = 0; i < [skinStr length]; i += 5) {
            [skinValid addObject:[skinStr substringToIndex:i + 1]];
            if (i + 5 < [skinStr length])
                [skinValid addObject:[skinStr substringToIndex:i + 5]];
            [skinInvalid
                addObject:[skinStr substringToIndex:i + 3]]; /* bare thumbs-up without skin tone */
            [skinInvalid addObject:[skinStr substringToIndex:i + 2]]; /* unpaired high surrogate */
        }

        NSString *flagStr = @"A\U0001F1FA\U0001F1F8B\U0001F1EC\U0001F1E7C\U0001F1EF\U0001F1F5"
                            @"D\U0001F1EB\U0001F1F7E\U0001F1E9\U0001F1EAF\U0001F1E8\U0001F1E6";
        NSMutableArray *flagValid = [NSMutableArray array];
        NSMutableArray *flagInvalid = [NSMutableArray array];
        [flagValid addObject:@""];
        for (NSUInteger i = 0; i < [flagStr length]; i += 5) {
            [flagValid addObject:[flagStr substringToIndex:i + 1]];
            if (i + 5 < [flagStr length])
                [flagValid addObject:[flagStr substringToIndex:i + 5]];
            [flagInvalid addObject:[flagStr substringToIndex:i + 3]]; /* lone regional indicator */
            [flagInvalid addObject:[flagStr substringToIndex:i + 2]]; /* unpaired high surrogate */
            [flagInvalid
                addObject:[flagStr substringToIndex:i + 4]]; /* RI + unpaired high surrogate */
        }

        NSString *accentStr =
            @"e\u0301a\u0308o\u0302u\u0300n\u0303c\u0327e\u0301a\u0308o\u0302u\u0300";
        NSMutableArray *accentValid = [NSMutableArray array];
        NSMutableArray *accentInvalid = [NSMutableArray array];
        for (NSUInteger i = 0; i < [accentStr length]; i += 2) {
            [accentValid addObject:[accentStr substringToIndex:i]];
            [accentInvalid
                addObject:[accentStr
                              substringToIndex:i + 1]]; /* bare base without combining accent */
        }

        /* Verify Foundation's composed character sequence boundaries directly as well. */
        check_cond("composed_range_emoji_surrogate",
                   NSEqualRanges([emojiStr rangeOfComposedCharacterSequenceAtIndex:1],
                                 NSMakeRange(1, 2)) &&
                       NSEqualRanges([emojiStr rangeOfComposedCharacterSequenceAtIndex:2],
                                     NSMakeRange(1, 2)));
        check_cond(
            "composed_range_emoji_skintone",
            NSEqualRanges([skinStr rangeOfComposedCharacterSequenceAtIndex:1], NSMakeRange(1, 4)) &&
                NSEqualRanges([skinStr rangeOfComposedCharacterSequenceAtIndex:3],
                              NSMakeRange(1, 4)));
        check_cond(
            "composed_range_flags_ri",
            NSEqualRanges([flagStr rangeOfComposedCharacterSequenceAtIndex:1], NSMakeRange(1, 4)) &&
                NSEqualRanges([flagStr rangeOfComposedCharacterSequenceAtIndex:3],
                              NSMakeRange(1, 4)));
        check_cond("composed_range_combining_accent",
                   NSEqualRanges([accentStr rangeOfComposedCharacterSequenceAtIndex:0],
                                 NSMakeRange(0, 2)) &&
                       NSEqualRanges([accentStr rangeOfComposedCharacterSequenceAtIndex:1],
                                     NSMakeRange(0, 2)));

        struct ClusterCase ccases[4] = {
            {"emoji_surrogate", emojiStr, emojiValid, emojiInvalid},
            {"emoji_skintone", skinStr, skinValid, skinInvalid},
            {"flags_ri", flagStr, flagValid, flagInvalid},
            {"combining_accents", accentStr, accentValid, accentInvalid},
        };

        for (int ci = 0; ci < 4; ci++) {
            CGFloat fullW = [ccases[ci].fullStr sizeWithAttributes:cAttrs].width;
            int sweepSteps = 0;
            int badSteps = 0;
            int outsideAny = 0;
            int worstValidDiff = 0;
            CGFloat step = (fullW > 40.0) ? ((fullW - 24.0) / 10.0) : 3.0;
            if (step < 2.0)
                step = 2.0;

            for (CGFloat w = 22.0; w < fullW - 2.0; w += step) {
                sweepSteps++;
                NSRect tRect = NSMakeRect(10.0, 6.0, w, 26.0);
                NSBitmapImageRep *tr = make_white_canvas(240, 38, scale);
                NSGraphicsContext *tc = [NSGraphicsContext graphicsContextWithBitmapImageRep:tr];
                [NSGraphicsContext saveGraphicsState];
                [NSGraphicsContext setCurrentContext:tc];
                CGContextScaleCTM([tc CGContext], (CGFloat)scale, (CGFloat)scale);
                [ccases[ci].fullStr drawInRect:tRect withAttributes:tAttrs];
                [tc flushGraphics];
                [NSGraphicsContext restoreGraphicsState];

                InkBox tb = measure_ink(tr, tRect, scale);
                if (tb.outsideInk > 0)
                    outsideAny++;

                size_t nBytes = (size_t)[tr bytesPerRow] * (size_t)[tr pixelsHigh];
                const uint8_t *pTr = [tr bitmapData];

                int bestV = 1 << 30;
                for (NSUInteger vi = 0; vi < [ccases[ci].validPrefixes count]; vi++) {
                    NSString *cand = [[ccases[ci].validPrefixes objectAtIndex:vi]
                        stringByAppendingString:@"\u2026"];
                    NSBitmapImageRep *vr = make_white_canvas(240, 38, scale);
                    NSGraphicsContext *vc =
                        [NSGraphicsContext graphicsContextWithBitmapImageRep:vr];
                    [NSGraphicsContext saveGraphicsState];
                    [NSGraphicsContext setCurrentContext:vc];
                    CGContextScaleCTM([vc CGContext], (CGFloat)scale, (CGFloat)scale);
                    [cand drawInRect:tRect withAttributes:cAttrs];
                    [vc flushGraphics];
                    [NSGraphicsContext restoreGraphicsState];

                    int d = 0;
                    const uint8_t *pV = [vr bitmapData];
                    for (size_t bi = 0; bi < nBytes; bi += 4) {
                        if (abs((int)pTr[bi] - (int)pV[bi]) > 24 ||
                            abs((int)pTr[bi + 1] - (int)pV[bi + 1]) > 24 ||
                            abs((int)pTr[bi + 2] - (int)pV[bi + 2]) > 24)
                            d++;
                    }
                    if (d < bestV)
                        bestV = d;
                    [vr release];
                }

                int bestInv = 1 << 30;
                for (NSUInteger ii = 0; ii < [ccases[ci].invalidMidCuts count]; ii++) {
                    NSString *cand = [[ccases[ci].invalidMidCuts objectAtIndex:ii]
                        stringByAppendingString:@"\u2026"];
                    NSBitmapImageRep *ir = make_white_canvas(240, 38, scale);
                    NSGraphicsContext *ic =
                        [NSGraphicsContext graphicsContextWithBitmapImageRep:ir];
                    [NSGraphicsContext saveGraphicsState];
                    [NSGraphicsContext setCurrentContext:ic];
                    CGContextScaleCTM([ic CGContext], (CGFloat)scale, (CGFloat)scale);
                    [cand drawInRect:tRect withAttributes:cAttrs];
                    [ic flushGraphics];
                    [NSGraphicsContext restoreGraphicsState];

                    int d = 0;
                    const uint8_t *pI = [ir bitmapData];
                    for (size_t bi = 0; bi < nBytes; bi += 4) {
                        if (abs((int)pTr[bi] - (int)pI[bi]) > 24 ||
                            abs((int)pTr[bi + 1] - (int)pI[bi + 1]) > 24 ||
                            abs((int)pTr[bi + 2] - (int)pI[bi + 2]) > 24)
                            d++;
                    }
                    if (d < bestInv)
                        bestInv = d;
                    [ir release];
                }

                if (bestV > worstValidDiff)
                    worstValidDiff = bestV;
                if (bestV > 0 && bestInv <= bestV) {
                    printf("INFO cluster_%s_mismatch: w=%.1f bestValid=%d bestInvalid=%d\n",
                           ccases[ci].name, (double)w, bestV, bestInv);
                    badSteps++;
                }
                [tr release];
            }

            printf("INFO cluster_%s: steps=%d badSteps=%d outside=%d worstValidDiff=%d\n",
                   ccases[ci].name, sweepSteps, badSteps, outsideAny, worstValidDiff);
            char key[96];
            snprintf(key, sizeof(key), "cluster_%s_never_splits", ccases[ci].name);
            check_cond(key,
                       sweepSteps > 0 && badSteps == 0 && outsideAny == 0 && worstValidDiff <= 120);
        }
    }

    printf("CHECKS=%d\nFAILS=%d\nAPPKIT-B1-STRING-DRAWER-PROBE-DONE\n", g_checks, g_fails);
    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
