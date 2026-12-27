/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Layout and drawing tests for NSTextBlock (measured on macOS 26.0, Build 25A354). */
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int g_fails = 0;

static void check(int cond, const char *name) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static int nearPt(CGFloat a, CGFloat b) {
    return fabs((double)a - (double)b) <= 0.01;
}

static int rectNear(NSRect a, NSRect b) {
    return nearPt(a.origin.x, b.origin.x) && nearPt(a.origin.y, b.origin.y) &&
           nearPt(a.size.width, b.size.width) && nearPt(a.size.height, b.size.height);
}

static void printClassImage(const char *label, Class cls) {
    const char *img = class_getImageName(cls);
    printf("IMAGE %s (%s) -> %s\n", label, class_getName(cls), img ? img : "(null)");
}

static NSMutableAttributedString *makeBlockText(NSString *str, NSArray *blocks, NSFont *font) {
    NSMutableParagraphStyle *ps = [[[NSMutableParagraphStyle alloc] init] autorelease];
    if (blocks != nil)
        [ps setTextBlocks:blocks];
    NSDictionary *attrs =
        [NSDictionary dictionaryWithObjectsAndKeys:font, NSFontAttributeName, ps,
                                                   NSParagraphStyleAttributeName, nil];
    return [[[NSMutableAttributedString alloc] initWithString:str attributes:attrs] autorelease];
}

static int findColorBounds(NSBitmapImageRep *rep, int tr, int tg, int tb, int scale,
                           NSRect *outPt) {
    NSInteger w = [rep pixelsWide];
    NSInteger h = [rep pixelsHigh];
    NSInteger bpr = [rep bytesPerRow];
    const unsigned char *p = [rep bitmapData];
    NSInteger minX = w, minY = h, maxX = -1, maxY = -1, count = 0;
    for (NSInteger y = 0; y < h; y++) {
        for (NSInteger x = 0; x < w; x++) {
            const unsigned char *px = p + y * bpr + x * 4;
            if (abs((int)px[0] - tr) <= 4 && abs((int)px[1] - tg) <= 4 &&
                abs((int)px[2] - tb) <= 4) {
                if (x < minX)
                    minX = x;
                if (y < minY)
                    minY = y;
                if (x > maxX)
                    maxX = x;
                if (y > maxY)
                    maxY = y;
                count++;
            }
        }
    }
    if (count == 0) {
        if (outPt)
            *outPt = NSZeroRect;
        return 0;
    }
    if (outPt) {
        *outPt = NSMakeRect((CGFloat)minX / (CGFloat)scale, (CGFloat)minY / (CGFloat)scale,
                            (CGFloat)(maxX - minX + 1) / (CGFloat)scale,
                            (CGFloat)(maxY - minY + 1) / (CGFloat)scale);
    }
    return (int)count;
}

static CGFloat measurePlainLineHeight(NSFont *font) {
    NSTextStorage *ts = [[[NSTextStorage alloc] initWithString:@"A\n"] autorelease];
    [ts addAttribute:NSFontAttributeName value:font range:NSMakeRange(0, [ts length])];
    NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
    NSTextContainer *tc =
        [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200.0, 200.0)] autorelease];
    [tc setLineFragmentPadding:0.0];
    [lm addTextContainer:tc];
    [ts addLayoutManager:lm];
    [lm ensureLayoutForTextContainer:tc];
    NSRect lr = [lm lineFragmentRectForGlyphAtIndex:0 effectiveRange:NULL];
    return lr.size.height;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    printClassImage("NSTextBlock", [NSTextBlock class]);
    printClassImage("NSLayoutManager", [NSLayoutManager class]);
    printClassImage("NSTypesetter", [NSTypesetter class]);
    printClassImage("NSATSTypesetter", [NSATSTypesetter class]);

    NSFont *font = [NSFont fontWithName:@"Helvetica" size:12.0];
    CGFloat lh = measurePlainLineHeight(font);
    printf("INFO plainLineHeight=%.4f\n", (double)lh);

    /* 1. Issue #20 baseline: margins, borders, padding per edge + abs/pct width */
    {
        NSTextBlock *b = [[[NSTextBlock alloc] init] autorelease];
        [b setWidth:10.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockMargin
                edge:NSMinXEdge];
        [b setWidth:20.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockMargin
                edge:NSMinYEdge];
        [b setWidth:12.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockMargin
                edge:NSMaxXEdge];
        [b setWidth:24.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockMargin
                edge:NSMaxYEdge];
        [b setWidth:2.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockBorder
                edge:NSMinXEdge];
        [b setWidth:3.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockBorder
                edge:NSMinYEdge];
        [b setWidth:4.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockBorder
                edge:NSMaxXEdge];
        [b setWidth:5.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockBorder
                edge:NSMaxYEdge];
        [b setWidth:6.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockPadding
                edge:NSMinXEdge];
        [b setWidth:7.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockPadding
                edge:NSMinYEdge];
        [b setWidth:8.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockPadding
                edge:NSMaxXEdge];
        [b setWidth:9.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockPadding
                edge:NSMaxYEdge];

        NSRect inRect = NSMakeRect(5.0, 10.0, 400.0, 300.0);
        NSPoint pt = NSMakePoint(15.0, 25.0);

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
        NSRect r0 = [b rectForLayoutAtPoint:pt
                                     inRect:inRect
                              textContainer:nil
                             characterRange:NSMakeRange(0, 1)];
        check(rectNear(r0, NSMakeRect(23.0, 55.0, 0.0, 255.0)),
              "rect_for_layout_default_width_zero");

        [b setContentWidth:120.0 type:NSTextBlockAbsoluteValueType];
        NSRect rAbs = [b rectForLayoutAtPoint:pt
                                       inRect:inRect
                                textContainer:nil
                               characterRange:NSMakeRange(0, 1)];
        check(rectNear(rAbs, NSMakeRect(23.0, 55.0, 120.0, 255.0)),
              "rect_for_layout_abs_width_120");

        [b setContentWidth:50.0 type:NSTextBlockPercentageValueType];
        NSRect rPct = [b rectForLayoutAtPoint:pt
                                       inRect:inRect
                                textContainer:nil
                               characterRange:NSMakeRange(0, 1)];
        check(rectNear(rPct, NSMakeRect(23.0, 55.0, 200.0, 255.0)), "rect_for_layout_pct_width_50");

        NSRect bounds = [b boundsRectForContentRect:NSMakeRect(23.0, 55.0, 100.0, 40.0)
                                             inRect:inRect
                                      textContainer:nil
                                     characterRange:NSMakeRange(0, 1)];
        check(rectNear(bounds, NSMakeRect(5.0, 25.0, 142.0, 108.0)),
              "bounds_rect_expands_all_edges");

        BOOL threw = NO;
        @try {
            [b drawBackgroundWithFrame:NSMakeRect(0, 0, 100, 50)
                                inView:nil
                        characterRange:NSMakeRange(0, 1)
                         layoutManager:nil];
        } @catch (NSException *ex) {
            threw = YES;
        }
        check(!threw, "draw_background_nil_view_and_lm_no_throw");
    }

    /* 2. Height, percentage layers, and narrow container clamping */
    {
        NSRect inRect = NSMakeRect(0.0, 0.0, 400.0, 300.0);

        NSTextBlock *bh = [[[NSTextBlock alloc] init] autorelease];
        [bh setValue:80.0 type:NSTextBlockAbsoluteValueType forDimension:NSTextBlockHeight];
        NSRect bSmall = [bh boundsRectForContentRect:NSMakeRect(0, 0, 100, 20)
                                              inRect:inRect
                                       textContainer:nil
                                      characterRange:NSMakeRange(0, 1)];
        NSRect bTall = [bh boundsRectForContentRect:NSMakeRect(0, 0, 100, 120)
                                             inRect:inRect
                                      textContainer:nil
                                     characterRange:NSMakeRange(0, 1)];
        check(rectNear(bSmall, NSMakeRect(0.0, 0.0, 100.0, 80.0)), "bounds_height_floor_80");
        check(rectNear(bTall, NSMakeRect(0.0, 0.0, 100.0, 120.0)), "bounds_height_exceeds_80");

        NSTextBlock *bpct = [[[NSTextBlock alloc] init] autorelease];
        [bpct setValue:50.0 type:NSTextBlockPercentageValueType forDimension:NSTextBlockHeight];
        [bpct setWidth:10.0
                  type:NSTextBlockPercentageValueType
              forLayer:NSTextBlockMargin
                  edge:NSMinXEdge];
        [bpct setWidth:10.0
                  type:NSTextBlockPercentageValueType
              forLayer:NSTextBlockMargin
                  edge:NSMinYEdge];
        [bpct setWidth:5.0
                  type:NSTextBlockPercentageValueType
              forLayer:NSTextBlockPadding
                  edge:NSMaxXEdge];
        [bpct setWidth:5.0
                  type:NSTextBlockPercentageValueType
              forLayer:NSTextBlockPadding
                  edge:NSMaxYEdge];
        NSRect lPct = [bpct rectForLayoutAtPoint:NSZeroPoint
                                          inRect:inRect
                                   textContainer:nil
                                  characterRange:NSMakeRange(0, 1)];
        NSRect bPct = [bpct boundsRectForContentRect:NSMakeRect(40, 30, 100, 20)
                                              inRect:inRect
                                       textContainer:nil
                                      characterRange:NSMakeRange(0, 1)];
        check(rectNear(lPct, NSMakeRect(40.0, 40.0, 0.0, 260.0)), "rect_for_layout_pct_layers");
        check(rectNear(bPct, NSMakeRect(0.0, -10.0, 160.0, 260.0)),
              "bounds_rect_pct_layers_and_height");

        NSTextBlock *bn = [[[NSTextBlock alloc] init] autorelease];
        [bn setContentWidth:500.0 type:NSTextBlockAbsoluteValueType];
        [bn setWidth:10.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockMargin];
        NSRect lNarrow = [bn rectForLayoutAtPoint:NSZeroPoint
                                           inRect:inRect
                                    textContainer:nil
                                   characterRange:NSMakeRange(0, 1)];
        check(rectNear(lNarrow, NSMakeRect(10.0, 10.0, 380.0, 290.0)),
              "rect_for_layout_narrow_clamped");
#pragma clang diagnostic pop
    }

    /* 3. Offscreen 1x and 2x background + 4-edge border drawing */
    {
        NSTextBlock *b = [[[NSTextBlock alloc] init] autorelease];
        [b setContentWidth:100.0 type:NSTextBlockPercentageValueType];
        [b setWidth:4.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockMargin
                edge:NSMinXEdge];
        [b setWidth:6.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockMargin
                edge:NSMinYEdge];
        [b setWidth:8.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockMargin
                edge:NSMaxXEdge];
        [b setWidth:10.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockMargin
                edge:NSMaxYEdge];
        [b setWidth:2.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockBorder
                edge:NSMinXEdge];
        [b setWidth:3.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockBorder
                edge:NSMinYEdge];
        [b setWidth:4.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockBorder
                edge:NSMaxXEdge];
        [b setWidth:5.0
                type:NSTextBlockAbsoluteValueType
            forLayer:NSTextBlockBorder
                edge:NSMaxYEdge];
        [b setWidth:5.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];

        [b setBackgroundColor:[NSColor colorWithCalibratedRed:0.0 green:1.0 blue:0.0 alpha:1.0]];
        [b setBorderColor:[NSColor colorWithCalibratedRed:1.0 green:0.0 blue:0.0 alpha:1.0]
                  forEdge:NSMinXEdge];
        [b setBorderColor:[NSColor colorWithCalibratedRed:0.0 green:0.0 blue:1.0 alpha:1.0]
                  forEdge:NSMinYEdge];
        [b setBorderColor:[NSColor colorWithCalibratedRed:1.0 green:1.0 blue:0.0 alpha:1.0]
                  forEdge:NSMaxXEdge];
        [b setBorderColor:[NSColor colorWithCalibratedRed:1.0 green:0.0 blue:1.0 alpha:1.0]
                  forEdge:NSMaxYEdge];

        NSTextStorage *ts = [[[NSTextStorage alloc]
            initWithAttributedString:makeBlockText(@"Hello\n", [NSArray arrayWithObject:b], font)]
            autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(120.0, 100.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect lr = [lm layoutRectForTextBlock:b atIndex:0 effectiveRange:NULL];
        NSRect br = [lm boundsRectForTextBlock:b atIndex:0 effectiveRange:NULL];
        CGFloat expectedH = lh + 6.0 + 3.0 + 5.0 + 5.0 + 5.0 + 10.0; /* lh + 34 */
        check(rectNear(lr, NSMakeRect(11.0, 14.0, 92.0, 86.0)), "single_block_lm_layout_rect");
        check(rectNear(br, NSMakeRect(0.0, 0.0, 120.0, expectedH)), "single_block_lm_bounds_rect");

        for (int scale = 1; scale <= 2; scale++) {
            NSInteger w = 140 * scale, h = 100 * scale;
            NSBitmapImageRep *rep =
                [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                         pixelsWide:w
                                                         pixelsHigh:h
                                                      bitsPerSample:8
                                                    samplesPerPixel:4
                                                           hasAlpha:YES
                                                           isPlanar:NO
                                                     colorSpaceName:NSCalibratedRGBColorSpace
                                                       bitmapFormat:0
                                                        bytesPerRow:w * 4
                                                       bitsPerPixel:32] autorelease];
            [rep setSize:NSMakeSize(140.0, 100.0)];
            NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
            [NSGraphicsContext saveGraphicsState];
            [NSGraphicsContext setCurrentContext:ctx];
            CGContextRef cg = [ctx CGContext];
            CGContextSetRGBFillColor(cg, 1.0, 1.0, 1.0, 1.0);
            CGContextFillRect(cg, CGRectMake(0, 0, 140.0, 100.0));
            CGContextTranslateCTM(cg, 0, 100.0);
            CGContextScaleCTM(cg, 1.0, -1.0);
            [lm drawBackgroundForGlyphRange:NSMakeRange(0, [lm numberOfGlyphs])
                                    atPoint:NSMakePoint(10.0, 10.0)];
            [NSGraphicsContext restoreGraphicsState];

            NSRect rBg, rMinX, rMinY, rMaxX, rMaxY;
            int cBg = findColorBounds(rep, 0, 255, 0, scale, &rBg);
            int cMinX = findColorBounds(rep, 255, 0, 0, scale, &rMinX);
            int cMinY = findColorBounds(rep, 0, 0, 255, scale, &rMinY);
            int cMaxX = findColorBounds(rep, 255, 255, 0, scale, &rMaxX);
            int cMaxY = findColorBounds(rep, 255, 0, 255, scale, &rMaxY);

            CGFloat borderH = expectedH - 6.0 - 10.0;
            char name[64];
            snprintf(name, sizeof(name), "draw_bg_bounds_%dx", scale);
            check(cBg > 0 && rectNear(rBg, NSMakeRect(10.0, 10.0, 120.0, expectedH)), name);
            snprintf(name, sizeof(name), "draw_border_minX_%dx", scale);
            check(cMinX > 0 && rectNear(rMinX, NSMakeRect(14.0, 16.0, 2.0, borderH)), name);
            snprintf(name, sizeof(name), "draw_border_minY_%dx", scale);
            check(cMinY > 0 && rectNear(rMinY, NSMakeRect(16.0, 16.0, 102.0, 3.0)), name);
            snprintf(name, sizeof(name), "draw_border_maxX_%dx", scale);
            check(cMaxX > 0 && rectNear(rMaxX, NSMakeRect(118.0, 16.0, 4.0, borderH)), name);
            snprintf(name, sizeof(name), "draw_border_maxY_%dx", scale);
            check(cMaxY > 0 && rectNear(rMaxY, NSMakeRect(16.0, 16.0 + borderH - 5.0, 102.0, 5.0)),
                  name);
        }
    }

    /* 4. Nested blocks (outer + inner with 100% width) */
    {
        NSTextBlock *outer = [[[NSTextBlock alloc] init] autorelease];
        [outer setContentWidth:100.0 type:NSTextBlockPercentageValueType];
        [outer setWidth:10.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockMargin];
        [outer setWidth:2.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
        [outer setWidth:8.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];

        NSTextBlock *inner = [[[NSTextBlock alloc] init] autorelease];
        [inner setContentWidth:100.0 type:NSTextBlockPercentageValueType];
        [inner setWidth:5.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockMargin];
        [inner setWidth:1.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
        [inner setWidth:4.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];

        NSArray *blocks = [NSArray arrayWithObjects:outer, inner, nil];
        NSTextStorage *ts = [[[NSTextStorage alloc]
            initWithAttributedString:makeBlockText(@"Line one in nested.\nLine two in nested.\n",
                                                   blocks, font)] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(300.0, 500.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRange effO = NSMakeRange(0, 0), effI = NSMakeRange(0, 0);
        NSRect ol = [lm layoutRectForTextBlock:outer atIndex:0 effectiveRange:&effO];
        NSRect ob = [lm boundsRectForTextBlock:outer atIndex:0 effectiveRange:NULL];
        NSRect il = [lm layoutRectForTextBlock:inner atIndex:0 effectiveRange:&effI];
        NSRect ib = [lm boundsRectForTextBlock:inner atIndex:0 effectiveRange:NULL];
        NSRect l0 = [lm lineFragmentRectForGlyphAtIndex:0 effectiveRange:NULL];
        NSRect l1 = [lm lineFragmentRectForGlyphAtIndex:20 effectiveRange:NULL];

        check(rectNear(ol, NSMakeRect(20.0, 20.0, 260.0, 480.0)), "nested_outer_layout_rect");
        check(rectNear(ob, NSMakeRect(0.0, 10.0, 300.0, 2.0 * lh + 40.0)),
              "nested_outer_bounds_rect");
        check(rectNear(il, NSMakeRect(30.0, 30.0, 240.0, 470.0)), "nested_inner_layout_rect");
        check(rectNear(ib, NSMakeRect(20.0, 20.0, 260.0, 2.0 * lh + 20.0)),
              "nested_inner_bounds_rect");
        check(rectNear(l0, NSMakeRect(30.0, 30.0, 240.0, lh)), "nested_line0_rect");
        check(rectNear(l1, NSMakeRect(30.0, 30.0 + lh, 240.0, lh)), "nested_line1_rect");
        check(effO.location == 0 && effO.length == [ts length], "nested_outer_effective_range");
        check(effI.location == 0 && effI.length == [ts length], "nested_inner_effective_range");

        /* Multi-paragraph nested block: Outer1 + Inner + After (matches macOS bottom bounds) */
        NSTextBlock *o2 = [[[NSTextBlock alloc] init] autorelease];
        [o2 setContentWidth:100.0 type:NSTextBlockPercentageValueType];
        [o2 setWidth:10.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockMargin];
        [o2 setWidth:2.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
        [o2 setWidth:5.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
        NSTextBlock *i2 = [[[NSTextBlock alloc] init] autorelease];
        [i2 setContentWidth:100.0 type:NSTextBlockPercentageValueType];
        [i2 setWidth:8.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockMargin];
        [i2 setWidth:1.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
        [i2 setWidth:4.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];

        NSMutableAttributedString *ndoc = [[[NSMutableAttributedString alloc] init] autorelease];
        [ndoc
            appendAttributedString:makeBlockText(@"Outer1\n", [NSArray arrayWithObject:o2], font)];
        [ndoc appendAttributedString:makeBlockText(@"Inner\n",
                                                   [NSArray arrayWithObjects:o2, i2, nil], font)];
        [ndoc appendAttributedString:makeBlockText(@"After\n", nil, font)];
        NSTextStorage *ts2 = [[[NSTextStorage alloc] initWithAttributedString:ndoc] autorelease];
        NSLayoutManager *lm2 = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc2 =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(400.0, 500.0)] autorelease];
        [tc2 setLineFragmentPadding:0.0];
        [lm2 addTextContainer:tc2];
        [ts2 addLayoutManager:lm2];
        [lm2 ensureLayoutForTextContainer:tc2];

        NSRect o2b = [lm2 boundsRectForTextBlock:o2 atIndex:0 effectiveRange:NULL];
        NSRect i2b = [lm2 boundsRectForTextBlock:i2 atIndex:7 effectiveRange:NULL];
        NSRect afterLine = [lm2 lineFragmentRectForGlyphAtIndex:13 effectiveRange:NULL];
        check(rectNear(o2b, NSMakeRect(0.0, 0.0, 400.0, 2.0 * lh + 47.0)),
              "nested_multi_outer_bounds_rect");
        check(rectNear(i2b, NSMakeRect(17.0, 17.0 + lh, 366.0, lh + 26.0)),
              "nested_multi_inner_bounds_rect");
        check(nearPt(afterLine.origin.y, 2.0 * lh + 47.0), "nested_multi_after_y");
    }

    /* 5. Real text drawing (drawGlyphsForGlyphRange:) inside a block (wrapped, bold, RTL) */
    {
        NSTextBlock *b = [[[NSTextBlock alloc] init] autorelease];
        [b setContentWidth:100.0 type:NSTextBlockPercentageValueType];
        [b setWidth:6.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
        [b setBackgroundColor:[NSColor colorWithCalibratedRed:0.95 green:0.95 blue:0.95 alpha:1.0]];

        NSFont *boldFont = [NSFont fontWithName:@"Helvetica-Bold" size:12.0];
        if (boldFont == nil)
            boldFont = font;

        NSMutableParagraphStyle *psL = [[[NSMutableParagraphStyle alloc] init] autorelease];
        [psL setTextBlocks:[NSArray arrayWithObject:b]];
        NSMutableParagraphStyle *psR = [[[NSMutableParagraphStyle alloc] init] autorelease];
        [psR setTextBlocks:[NSArray arrayWithObject:b]];
        [psR setBaseWritingDirection:NSWritingDirectionRightToLeft];

        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:
                 [[[NSAttributedString alloc]
                     initWithString:@"Bold wrapped text inside a text block for glyph drawing\n"
                         attributes:[NSDictionary
                                        dictionaryWithObjectsAndKeys:boldFont, NSFontAttributeName,
                                                                     [NSColor blackColor],
                                                                     NSForegroundColorAttributeName,
                                                                     psL,
                                                                     NSParagraphStyleAttributeName,
                                                                     nil]] autorelease]];
        [doc appendAttributedString:[[[NSAttributedString alloc]
                                        initWithString:@"RTL line\n"
                                            attributes:[NSDictionary
                                                           dictionaryWithObjectsAndKeys:
                                                               font, NSFontAttributeName,
                                                               [NSColor blackColor],
                                                               NSForegroundColorAttributeName, psR,
                                                               NSParagraphStyleAttributeName, nil]]
                                        autorelease]];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(160.0, 200.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSInteger w = 160, h = 100;
        NSBitmapImageRep *rep =
            [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                     pixelsWide:w
                                                     pixelsHigh:h
                                                  bitsPerSample:8
                                                samplesPerPixel:4
                                                       hasAlpha:YES
                                                       isPlanar:NO
                                                 colorSpaceName:NSCalibratedRGBColorSpace
                                                   bitmapFormat:0
                                                    bytesPerRow:w * 4
                                                   bitsPerPixel:32] autorelease];
        [rep setSize:NSMakeSize(160.0, 100.0)];
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:ctx];
        CGContextRef cg = [ctx CGContext];
        CGContextSetRGBFillColor(cg, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(cg, CGRectMake(0, 0, 160.0, 100.0));
        CGContextTranslateCTM(cg, 0, 100.0);
        CGContextScaleCTM(cg, 1.0, -1.0);
        NSRange allGlyphs = NSMakeRange(0, [lm numberOfGlyphs]);
        [lm drawBackgroundForGlyphRange:allGlyphs atPoint:NSZeroPoint];
        [lm drawGlyphsForGlyphRange:allGlyphs atPoint:NSZeroPoint];
        [NSGraphicsContext restoreGraphicsState];

        const unsigned char *px = [rep bitmapData];
        NSInteger bpr = [rep bytesPerRow];
        int darkCount = 0;
        for (NSInteger y = 6; y < 80; y++) {
            for (NSInteger x = 6; x < 154; x++) {
                const unsigned char *p = px + y * bpr + x * 4;
                if (p[0] < 120 && p[1] < 120 && p[2] < 120)
                    darkCount++;
            }
        }
        check(darkCount > 50, "block_draw_glyphs_has_ink");
    }

    /* 6. Ordinary paragraph RTL baseWritingDirection alignment parity with macOS */
    {
        NSTextAlignment aligns[4] = {NSTextAlignmentNatural, NSTextAlignmentLeft,
                                     NSTextAlignmentRight, NSTextAlignmentCenter};
        const char *anames[4] = {"natural", "left", "right", "center"};
        for (int dir = 0; dir < 2; dir++) {
            NSWritingDirection wd =
                (dir == 0) ? NSWritingDirectionLeftToRight : NSWritingDirectionRightToLeft;
            for (int a = 0; a < 4; a++) {
                NSMutableParagraphStyle *ps = [[[NSMutableParagraphStyle alloc] init] autorelease];
                [ps setBaseWritingDirection:wd];
                [ps setAlignment:aligns[a]];
                NSDictionary *attrs =
                    [NSDictionary dictionaryWithObjectsAndKeys:font, NSFontAttributeName, ps,
                                                               NSParagraphStyleAttributeName, nil];
                NSTextStorage *ts = [[[NSTextStorage alloc] initWithString:@"Hello"
                                                                attributes:attrs] autorelease];
                NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
                NSTextContainer *tc = [[[NSTextContainer alloc]
                    initWithContainerSize:NSMakeSize(300.0, 100.0)] autorelease];
                [tc setLineFragmentPadding:0.0];
                [lm addTextContainer:tc];
                [ts addLayoutManager:lm];
                [lm ensureLayoutForTextContainer:tc];
                NSRect used = [lm lineFragmentUsedRectForGlyphAtIndex:0 effectiveRange:NULL];
                int ok = 0;
                if (a == 0) {
                    ok = (dir == 0) ? nearPt(used.origin.x, 0.0)
                                    : (used.origin.x > 200.0 && nearPt(NSMaxX(used), 300.0));
                } else if (a == 1) {
                    ok = nearPt(used.origin.x, 0.0);
                } else if (a == 2) {
                    ok = (used.origin.x > 200.0 && nearPt(NSMaxX(used), 300.0));
                } else {
                    ok = (used.origin.x > 100.0 && used.origin.x < 160.0);
                }
                char cname[64];
                snprintf(cname, sizeof(cname), "plain_para_%s_%s", dir == 0 ? "ltr" : "rtl",
                         anames[a]);
                check(ok, cname);
            }
        }
    }

    printf("SUMMARY appkit_nstextblock_layout_test fails=%d\n", g_fails);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSTEXTBLOCK-LAYOUT-PROBE-DONE\n");
    [pool drain];
    return g_fails ? 1 : 0;
}
