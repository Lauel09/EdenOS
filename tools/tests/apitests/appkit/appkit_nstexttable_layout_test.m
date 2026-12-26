/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* Layout, drawing, interaction, and speed tests for NSTextTable and NSTextTableBlock (measured on macOS 26.0, Build 25A354). */
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#include <mach/mach_time.h>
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

static NSMutableAttributedString *makeCellText(NSString *str, NSTextTableBlock *cell, NSFont *font,
                                               NSWritingDirection dir) {
    NSMutableParagraphStyle *ps = [[[NSMutableParagraphStyle alloc] init] autorelease];
    [ps setTextBlocks:[NSArray arrayWithObject:cell]];
    if (dir != NSWritingDirectionNatural)
        [ps setBaseWritingDirection:dir];
    NSDictionary *attrs =
        [NSDictionary dictionaryWithObjectsAndKeys:font, NSFontAttributeName, ps,
                                                   NSParagraphStyleAttributeName, nil];
    return [[[NSMutableAttributedString alloc] initWithString:str attributes:attrs] autorelease];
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

static int countColorPixels(NSBitmapImageRep *rep, int tr, int tg, int tb) {
    NSInteger w = [rep pixelsWide];
    NSInteger h = [rep pixelsHigh];
    NSInteger bpr = [rep bytesPerRow];
    const unsigned char *p = [rep bitmapData];
    int count = 0;
    for (NSInteger y = 0; y < h; y++) {
        for (NSInteger x = 0; x < w; x++) {
            const unsigned char *px = p + y * bpr + x * 4;
            if (abs((int)px[0] - tr) <= 4 && abs((int)px[1] - tg) <= 4 && abs((int)px[2] - tb) <= 4)
                count++;
        }
    }
    return count;
}

static double mach_to_ms(uint64_t dt) {
    static mach_timebase_info_data_t tb = {0, 0};
    if (tb.denom == 0)
        mach_timebase_info(&tb);
    return (double)dt * (double)tb.numer / (double)tb.denom / 1e6;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    printClassImage("NSTextTable", [NSTextTable class]);
    printClassImage("NSTextTableBlock", [NSTextTableBlock class]);
    printClassImage("NSLayoutManager", [NSLayoutManager class]);
    printClassImage("NSTypesetter", [NSTypesetter class]);

    NSFont *font = [NSFont fontWithName:@"Helvetica" size:12.0];
    CGFloat lh = measurePlainLineHeight(font);
    printf("INFO plainLineHeight=%.4f\n", (double)lh);

    /* 1. NSTextTableBlock raises NSInternalInconsistencyException without enclosing block */
    {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:2];
        NSTextTableBlock *cell = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                              startingRow:0
                                                                  rowSpan:1
                                                           startingColumn:0
                                                               columnSpan:1] autorelease];
        BOOL threw = NO;
        NSString *exName = nil;
        @try {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonnull"
            (void)[cell rectForLayoutAtPoint:NSZeroPoint
                                      inRect:NSMakeRect(0, 0, 200, 200)
                               textContainer:nil
                              characterRange:NSMakeRange(0, 1)];
#pragma clang diagnostic pop
        } @catch (NSException *ex) {
            threw = YES;
            exName = [ex name];
        }
        check(threw && [exName isEqualToString:NSInternalInconsistencyException],
              "table_block_no_enclosing_raises");
    }

    /* 2. Automatic & Fixed layout with explicit cell width & narrow container */
    for (int alg = 0; alg <= 1; alg++) {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:2];
        [tbl setLayoutAlgorithm:(NSTextTableLayoutAlgorithm)alg];
        [tbl setContentWidth:200.0 type:NSTextBlockAbsoluteValueType];
        NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:0
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:1
                                                             columnSpan:1] autorelease];
        [c0 setContentWidth:60.0 type:NSTextBlockAbsoluteValueType];
        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:makeCellText(@"One\n", c0, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"Two\n", c1, font, NSWritingDirectionNatural)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(300.0, 200.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        NSRect b1 = [lm boundsRectForTextBlock:c1 atIndex:4 effectiveRange:NULL];
        check(rectNear(b0, NSMakeRect(0.0, 0.0, 60.0, lh)),
              alg == 0 ? "auto_explicit_c0" : "fixed_explicit_c0");
        check(rectNear(b1, NSMakeRect(60.0, 0.0, 140.0, lh)),
              alg == 0 ? "auto_explicit_c1" : "fixed_explicit_c1");
    }

    /* Narrow container: two 120pt cells in 150pt container -> 75pt each */
    {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:2];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];
        NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:0
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:1
                                                             columnSpan:1] autorelease];
        [c0 setContentWidth:120.0 type:NSTextBlockAbsoluteValueType];
        [c1 setContentWidth:120.0 type:NSTextBlockAbsoluteValueType];
        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:makeCellText(@"One\n", c0, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"Two\n", c1, font, NSWritingDirectionNatural)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(150.0, 200.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        NSRect b1 = [lm boundsRectForTextBlock:c1 atIndex:4 effectiveRange:NULL];
        check(rectNear(b0, NSMakeRect(0.0, 0.0, 75.0, lh)), "narrow_container_c0");
        check(rectNear(b1, NSMakeRect(75.0, 0.0, 75.0, lh)), "narrow_container_c1");
    }

    /* 3. Separate vs Collapsed borders (m=3, b=2, p=4) */
    for (int collapsed = 0; collapsed <= 1; collapsed++) {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:2];
        [tbl setCollapsesBorders:(collapsed == 1)];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];
        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        NSMutableArray *cells = [NSMutableArray array];
        for (int r = 0; r < 2; r++) {
            for (int c = 0; c < 2; c++) {
                NSTextTableBlock *cell = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                                      startingRow:r
                                                                          rowSpan:1
                                                                   startingColumn:c
                                                                       columnSpan:1] autorelease];
                [cell setWidth:3.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockMargin];
                [cell setWidth:2.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
                [cell setWidth:4.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
                [doc appendAttributedString:makeCellText(
                                                [NSString stringWithFormat:@"R%dC%d\n", r, c], cell,
                                                font, NSWritingDirectionNatural)];
                [cells addObject:cell];
            }
        }
        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200.0, 500.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect l0 = [lm layoutRectForTextBlock:[cells objectAtIndex:0]
                                       atIndex:0
                                effectiveRange:NULL];
        NSRect b0 = [lm boundsRectForTextBlock:[cells objectAtIndex:0]
                                       atIndex:0
                                effectiveRange:NULL];
        NSRect b3 = [lm boundsRectForTextBlock:[cells objectAtIndex:3]
                                       atIndex:15
                                effectiveRange:NULL];
        if (!collapsed) {
            CGFloat rowH = lh + 18.0;
            check(rectNear(l0, NSMakeRect(9.0, 9.0, 82.0, 491.0)), "separate_borders_c0_layout");
            check(rectNear(b0, NSMakeRect(0.0, 0.0, 100.0, rowH)), "separate_borders_c0_bounds");
            check(rectNear(b3, NSMakeRect(100.0, rowH, 100.0, rowH)), "separate_borders_c3_bounds");
        } else {
            CGFloat rowH = lh + 10.0; /* half border 1 + pad 4 on top & bottom */
            check(rectNear(l0, NSMakeRect(5.5, 5.5, 90.0, 495.0)), "collapsed_borders_c0_layout");
            check(rectNear(b0, NSMakeRect(0.5, 0.5, 100.0, rowH)), "collapsed_borders_c0_bounds");
            check(rectNear(b3, NSMakeRect(100.5, 0.5 + rowH, 100.0, rowH)),
                  "collapsed_borders_c3_bounds");
        }
    }

    /* 4. Column span (2) and Row span (2) */
    {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:3];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];
        NSTextTableBlock *c00 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                             startingRow:0
                                                                 rowSpan:1
                                                          startingColumn:0
                                                              columnSpan:2] autorelease];
        NSTextTableBlock *c02 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                             startingRow:0
                                                                 rowSpan:2
                                                          startingColumn:2
                                                              columnSpan:1] autorelease];
        NSTextTableBlock *c10 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                             startingRow:1
                                                                 rowSpan:1
                                                          startingColumn:0
                                                              columnSpan:1] autorelease];
        NSTextTableBlock *c11 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                             startingRow:1
                                                                 rowSpan:1
                                                          startingColumn:1
                                                              columnSpan:1] autorelease];
        NSArray *all = [NSArray arrayWithObjects:c00, c02, c10, c11, nil];
        for (NSUInteger i = 0; i < [all count]; i++) {
            NSTextTableBlock *c = [all objectAtIndex:i];
            [c setWidth:1.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
            [c setWidth:2.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
        }
        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:makeCellText(@"ColSpan2\n", c00, font,
                                                 NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"RowSpan2\n", c02, font,
                                                 NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"R1C0\n", c10, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"R1C1\n", c11, font, NSWritingDirectionNatural)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(300.0, 500.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        CGFloat rowH = lh + 6.0;
        check(rectNear([lm boundsRectForTextBlock:c00 atIndex:0 effectiveRange:NULL],
                       NSMakeRect(0.0, 0.0, 200.0, rowH)),
              "span_col2_bounds");
        check(rectNear([lm boundsRectForTextBlock:c02 atIndex:9 effectiveRange:NULL],
                       NSMakeRect(200.0, 0.0, 100.0, 2.0 *rowH)),
              "span_row2_bounds");
        check(rectNear([lm boundsRectForTextBlock:c10 atIndex:18 effectiveRange:NULL],
                       NSMakeRect(0.0, rowH, 100.0, rowH)),
              "span_r1c0_bounds");
        check(rectNear([lm boundsRectForTextBlock:c11 atIndex:23 effectiveRange:NULL],
                       NSMakeRect(100.0, rowH, 100.0, rowH)),
              "span_r1c1_bounds");
    }

    /* 5. Vertical alignment (Top, Middle, Bottom, Baseline) */
    {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:4];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];
        NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:0
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:1
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c2 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:2
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c3 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:3
                                                             columnSpan:1] autorelease];
        [c0 setVerticalAlignment:NSTextBlockTopAlignment];
        [c1 setVerticalAlignment:NSTextBlockMiddleAlignment];
        [c2 setVerticalAlignment:NSTextBlockBottomAlignment];
        [c3 setVerticalAlignment:NSTextBlockBaselineAlignment];

        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:makeCellText(@"Line1\nLine2\nLine3\n", c0, font,
                                                 NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"Mid\n", c1, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"Bot\n", c2, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"Base\n", c3, font, NSWritingDirectionNatural)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(320.0, 500.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect lTop = [lm lineFragmentRectForGlyphAtIndex:0 effectiveRange:NULL];
        NSRect lMid = [lm lineFragmentRectForGlyphAtIndex:18 effectiveRange:NULL];
        NSRect lBot = [lm lineFragmentRectForGlyphAtIndex:22 effectiveRange:NULL];
        NSRect lBase = [lm lineFragmentRectForGlyphAtIndex:26 effectiveRange:NULL];
        check(nearPt(lTop.origin.y, 0.0), "valign_top_y");
        check(nearPt(lMid.origin.y, lh), "valign_middle_y");
        check(nearPt(lBot.origin.y, 2.0 * lh), "valign_bottom_y");
        check(nearPt(lBase.origin.y, 0.0), "valign_baseline_y");
    }

    /* 6. Empty cells (hidesEmptyCells NO vs YES drawing at 1x and 2x) */
    for (int hide = 0; hide <= 1; hide++) {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:2];
        [tbl setHidesEmptyCells:(hide == 1)];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];
        NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:0
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:1
                                                             columnSpan:1] autorelease];
        [c0 setBackgroundColor:[NSColor colorWithCalibratedRed:1.0 green:0.0 blue:0.0 alpha:1.0]];
        [c1 setBackgroundColor:[NSColor colorWithCalibratedRed:0.0 green:0.0 blue:1.0 alpha:1.0]];

        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:makeCellText(@"Filled\n", c0, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"\n", c1, font, NSWritingDirectionNatural)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200.0, 100.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        for (int scale = 1; scale <= 2; scale++) {
            NSInteger w = 200 * scale, h = 60 * scale;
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
            [rep setSize:NSMakeSize(200.0, 60.0)];
            NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
            [NSGraphicsContext saveGraphicsState];
            [NSGraphicsContext setCurrentContext:ctx];
            CGContextRef cg = [ctx CGContext];
            CGContextSetRGBFillColor(cg, 1.0, 1.0, 1.0, 1.0);
            CGContextFillRect(cg, CGRectMake(0, 0, 200.0, 60.0));
            CGContextTranslateCTM(cg, 0, 60.0);
            CGContextScaleCTM(cg, 1.0, -1.0);
            [lm drawBackgroundForGlyphRange:NSMakeRange(0, [lm numberOfGlyphs])
                                    atPoint:NSZeroPoint];
            [NSGraphicsContext restoreGraphicsState];

            int redPx = countColorPixels(rep, 255, 0, 0);
            int bluePx = countColorPixels(rep, 0, 0, 255);
            char name[64];
            snprintf(name, sizeof(name), "empty_cell_hide%d_%dx", hide, scale);
            check(redPx > 0 && (hide ? (bluePx == 0) : (bluePx > 0)), name);
        }
    }

    /* 7. RTL cells stay left-to-right in column order */
    {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:2];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];
        NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:0
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:1
                                                             columnSpan:1] autorelease];
        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc
            appendAttributedString:makeCellText(@"ABC\n", c0, font, NSWritingDirectionRightToLeft)];
        [doc
            appendAttributedString:makeCellText(@"DEF\n", c1, font, NSWritingDirectionRightToLeft)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200.0, 200.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        NSRect b1 = [lm boundsRectForTextBlock:c1 atIndex:4 effectiveRange:NULL];
        check(nearPt(b0.origin.x, 0.0) && nearPt(b0.size.width, 100.0), "rtl_c0_left_column");
        check(nearPt(b1.origin.x, 100.0) && nearPt(b1.size.width, 100.0), "rtl_c1_right_column");
    }

    /* 8. Selection, hit testing, and editing inside a cell */
    {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:2];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];
        NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:0
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:1
                                                             columnSpan:1] autorelease];
        [c0 setWidth:4.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
        [c1 setWidth:4.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:makeCellText(@"Alpha\n", c0, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"Beta\n", c1, font, NSWritingDirectionNatural)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(200.0, 200.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        unsigned rectCount = 0;
        NSRect *rects = [lm rectArrayForCharacterRange:NSMakeRange(6, 4)
                          withinSelectedCharacterRange:NSMakeRange(6, 4)
                                       inTextContainer:tc
                                             rectCount:(void *)&rectCount];
        check(rectCount >= 1 && rects[0].origin.x >= 100.0 && rects[0].size.width > 5.0,
              "selection_in_cell1");

        float frac = 0.0f;
        NSUInteger hit0 = [lm glyphIndexForPoint:NSMakePoint(10.0, 10.0)
                                 inTextContainer:tc
                  fractionOfDistanceThroughGlyph:(void *)&frac];
        NSUInteger hit1 = [lm glyphIndexForPoint:NSMakePoint(110.0, 10.0)
                                 inTextContainer:tc
                  fractionOfDistanceThroughGlyph:(void *)&frac];
        check(hit0 < 6, "hit_test_cell0");
        check(hit1 >= 6 && hit1 < 11, "hit_test_cell1");

        [ts replaceCharactersInRange:NSMakeRange(0, 5) withString:@"Alpha long text that wraps"];
        [lm ensureLayoutForTextContainer:tc];
        NSRect b0After = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        NSRect b1After = [lm boundsRectForTextBlock:c1 atIndex:[ts length] - 5 effectiveRange:NULL];
        check(b0After.size.height >= 2.0 * lh + 8.0 - 0.01, "edit_cell0_grows_height");
        check(nearPt(b0After.size.height, b1After.size.height), "edit_cell1_matches_row_height");
    }

    /* 9. 1,000-row table speed benchmark */
    {
        uint64_t t0 = mach_absolute_time();
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:2];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];
        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        NSTextTableBlock *firstCell = nil;
        NSTextTableBlock *lastCell = nil;
        NSUInteger lastIdx = 0;
        for (NSInteger r = 0; r < 1000; r++) {
            for (NSInteger c = 0; c < 2; c++) {
                NSTextTableBlock *cell = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                                      startingRow:r
                                                                          rowSpan:1
                                                                   startingColumn:c
                                                                       columnSpan:1] autorelease];
                if (r == 0 && c == 0)
                    firstCell = cell;
                if (r == 999 && c == 1) {
                    lastCell = cell;
                    lastIdx = [doc length];
                }
                [doc appendAttributedString:makeCellText(@"X\n", cell, font,
                                                         NSWritingDirectionNatural)];
            }
        }
        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc = [[[NSTextContainer alloc]
            initWithContainerSize:NSMakeSize(200.0, 100000.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];
        uint64_t t1 = mach_absolute_time();
        double ms = mach_to_ms(t1 - t0);
        printf("BENCH table_1000_rows_ms=%.2f\n", ms);

        NSRect bFirst = [lm boundsRectForTextBlock:firstCell atIndex:0 effectiveRange:NULL];
        NSRect bLast = [lm boundsRectForTextBlock:lastCell atIndex:lastIdx effectiveRange:NULL];
        check(nearPt(bFirst.origin.y, 0.0) && nearPt(bLast.origin.y, 999.0 * lh),
              "table_1000_rows_geometry");
        check(ms < 5000.0, "table_1000_rows_under_5s");
    }

    /* 10. Huge, negative, and overflowing row/column spans and starting indices */
    {
        struct {
            const char *name;
            NSInteger sr;
            NSInteger rs;
            NSInteger sc;
            NSInteger cs;
        } spanCases[] = {
            {"span_huge_row_1e9", 0, 1000000000, 0, 1},
            {"span_overflow_row_1shl61", 0, (NSInteger)(1LL << 61), 0, 1},
            {"span_huge_col_1e9", 0, 1, 0, 1000000000},
            {"span_overflow_col_1shl61", 0, 1, 0, (NSInteger)(1LL << 61)},
            {"span_negative_all", -5, -3, -2, -4},
            {"span_huge_start_row", 1000000000, 1, 0, 1},
            {"span_huge_start_col", 0, 1, 1000000000, 1},
            {"span_max_row_overflow", NSIntegerMax - 2, 10, 0, 1},
            {"span_max_col_overflow", 0, 1, NSIntegerMax - 2, 10},
        };
        for (size_t i = 0; i < sizeof(spanCases) / sizeof(spanCases[0]); i++) {
            NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
            [tbl setNumberOfColumns:2];
            NSTextTableBlock *c0 =
                [[[NSTextTableBlock alloc] initWithTable:tbl
                                             startingRow:spanCases[i].sr
                                                 rowSpan:spanCases[i].rs
                                          startingColumn:spanCases[i].sc
                                              columnSpan:spanCases[i].cs] autorelease];
            NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                                startingRow:0
                                                                    rowSpan:1
                                                             startingColumn:1
                                                                 columnSpan:1] autorelease];
            NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
            [doc appendAttributedString:makeCellText(@"A\n", c0, font, NSWritingDirectionNatural)];
            [doc appendAttributedString:makeCellText(@"B\n", c1, font, NSWritingDirectionNatural)];
            NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
            NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
            NSTextContainer *tc = [[[NSTextContainer alloc]
                initWithContainerSize:NSMakeSize(400.0, 500.0)] autorelease];
            [tc setLineFragmentPadding:0.0];
            [lm addTextContainer:tc];
            [ts addLayoutManager:lm];
            [lm ensureLayoutForTextContainer:tc];
            NSRect b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
            NSRect b1 = [lm boundsRectForTextBlock:c1 atIndex:2 effectiveRange:NULL];
            int ok = isfinite(b0.origin.x) && isfinite(b0.origin.y) && b0.size.width > 0.0 &&
                     b0.size.height >= lh - 0.01 && isfinite(b1.origin.x) &&
                     isfinite(b1.origin.y) && b1.size.width > 0.0 && b1.size.height >= lh - 0.01;
            check(ok, spanCases[i].name);
        }
    }

    /* 11. Percentage and absolute table width minus outer horizontal margins/border/padding */
    {
        for (int isPct = 0; isPct <= 1; isPct++) {
            NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
            [tbl setNumberOfColumns:2];
            [tbl setContentWidth:(isPct ? 80.0 : 200.0)
                            type:(isPct ? NSTextBlockPercentageValueType
                                        : NSTextBlockAbsoluteValueType)];
            [tbl setWidth:10.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockMargin];
            [tbl setWidth:2.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
            [tbl setWidth:4.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
            NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                                startingRow:0
                                                                    rowSpan:1
                                                             startingColumn:0
                                                                 columnSpan:1] autorelease];
            NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                                startingRow:0
                                                                    rowSpan:1
                                                             startingColumn:1
                                                                 columnSpan:1] autorelease];
            NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
            [doc appendAttributedString:makeCellText(@"A\n", c0, font, NSWritingDirectionNatural)];
            [doc appendAttributedString:makeCellText(@"B\n", c1, font, NSWritingDirectionNatural)];
            NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
            NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
            NSTextContainer *tc = [[[NSTextContainer alloc]
                initWithContainerSize:NSMakeSize(400.0, 500.0)] autorelease];
            [tc setLineFragmentPadding:0.0];
            [lm addTextContainer:tc];
            [ts addLayoutManager:lm];
            [lm ensureLayoutForTextContainer:tc];
            NSRect b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
            NSRect b1 = [lm boundsRectForTextBlock:c1 atIndex:2 effectiveRange:NULL];
            CGFloat wantCellW = isPct ? 144.0 : 84.0;
            check(rectNear(b0, NSMakeRect(16.0, 16.0, wantCellW, lh)) &&
                      rectNear(b1, NSMakeRect(16.0 + wantCellW, 16.0, wantCellW, lh)),
                  isPct ? "table_pct_width_minus_outer_insets"
                        : "table_abs_width_minus_outer_insets");
        }
    }

    /* 12. drawGlyphsForGlyphRange: with real text (wrapped, bold, RTL, middle & bottom valign) */
    {
        NSTextTable *tbl = [[[NSTextTable alloc] init] autorelease];
        [tbl setNumberOfColumns:3];
        [tbl setCollapsesBorders:YES];
        [tbl setLayoutAlgorithm:NSTextTableFixedLayoutAlgorithm];

        NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:0
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:1
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c2 = [[[NSTextTableBlock alloc] initWithTable:tbl
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:2
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *cells[3] = {c0, c1, c2};
        for (int i = 0; i < 3; i++) {
            [cells[i] setWidth:1.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
            [cells[i] setWidth:4.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
            [cells[i] setBackgroundColor:[NSColor whiteColor]];
            [cells[i] setBorderColor:[NSColor colorWithCalibratedRed:0.7
                                                               green:0.7
                                                                blue:0.7
                                                               alpha:1.0]];
        }
        [c0 setVerticalAlignment:NSTextBlockTopAlignment];
        [c1 setVerticalAlignment:NSTextBlockMiddleAlignment];
        [c2 setVerticalAlignment:NSTextBlockBottomAlignment];

        NSFont *boldFont = [NSFont fontWithName:@"Helvetica-Bold" size:12.0];
        if (boldFont == nil)
            boldFont = font;

        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:
                 makeCellText(@"Long wrapped bold text that spans multiple lines in column zero\n",
                              c0, boldFont, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"Middle\n", c1, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"RTL Bot\n", c2, font,
                                                 NSWritingDirectionRightToLeft)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(300.0, 200.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        NSInteger w = 300, h = (NSInteger)ceil(b0.size.height) + 10;
        if (h < 60)
            h = 60;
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
        [rep setSize:NSMakeSize((CGFloat)w, (CGFloat)h)];
        NSGraphicsContext *baseCtx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
        CGContextRef cg = [baseCtx CGContext];
        CGContextSetRGBFillColor(cg, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(cg, CGRectMake(0, 0, (CGFloat)w, (CGFloat)h));
        CGContextTranslateCTM(cg, 0, (CGFloat)h);
        CGContextScaleCTM(cg, 1.0, -1.0);
        NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithCGContext:cg flipped:YES];
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:ctx];
        NSRange allGlyphs = NSMakeRange(0, [lm numberOfGlyphs]);
        [lm drawBackgroundForGlyphRange:allGlyphs atPoint:NSZeroPoint];
        [lm drawGlyphsForGlyphRange:allGlyphs atPoint:NSZeroPoint];
        [NSGraphicsContext restoreGraphicsState];

        const unsigned char *px = [rep bitmapData];
        NSInteger bpr = [rep bytesPerRow];
        int inkCol0 = 0, inkCol1Mid = 0, inkCol2BotRight = 0;
        NSInteger rowH = (NSInteger)floor(b0.size.height);
        for (NSInteger y = 3; y < rowH - 3 && y < h; y++) {
            for (NSInteger x = 3; x < 97; x++) {
                const unsigned char *p = px + y * bpr + x * 4;
                if (p[0] < 100 && p[1] < 100 && p[2] < 100)
                    inkCol0++;
            }
            if (y >= rowH / 4 && y <= (rowH * 3) / 4) {
                for (NSInteger x = 103; x < 197; x++) {
                    const unsigned char *p = px + y * bpr + x * 4;
                    if (p[0] < 100 && p[1] < 100 && p[2] < 100)
                        inkCol1Mid++;
                }
            }
            if (y >= (rowH * 2) / 3) {
                for (NSInteger x = 240; x < 297; x++) {
                    const unsigned char *p = px + y * bpr + x * 4;
                    if (p[0] < 100 && p[1] < 100 && p[2] < 100)
                        inkCol2BotRight++;
                }
            }
        }
        check(inkCol0 > 80, "table_draw_glyphs_col0_wrapped_bold");
        check(inkCol1Mid > 15, "table_draw_glyphs_col1_middle");
        check(inkCol2BotRight > 15, "table_draw_glyphs_col2_bottom_rtl");
    }

    /* 11. Column cache invalidation: width, padding, border, column count, and released/reused table */
    {
        /* 11a. Change middle cell width to 150 -> 75 / 150 / 75 */
        NSTextTable *t = [[[NSTextTable alloc] init] autorelease];
        [t setNumberOfColumns:3];
        [t setContentWidth:100.0 type:NSTextBlockPercentageValueType];
        [t setLayoutAlgorithm:NSTextTableAutomaticLayoutAlgorithm];

        NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:t
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:0
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:t
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:1
                                                             columnSpan:1] autorelease];
        NSTextTableBlock *c2 = [[[NSTextTableBlock alloc] initWithTable:t
                                                            startingRow:0
                                                                rowSpan:1
                                                         startingColumn:2
                                                             columnSpan:1] autorelease];

        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:makeCellText(@"A\n", c0, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"B\n", c1, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"C\n", c2, font, NSWritingDirectionNatural)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(300.0, 500.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        NSRect b1 = [lm boundsRectForTextBlock:c1 atIndex:2 effectiveRange:NULL];
        NSRect b2 = [lm boundsRectForTextBlock:c2 atIndex:4 effectiveRange:NULL];
        check(nearPt(b0.size.width, 100.0) && nearPt(b1.size.width, 100.0) &&
                  nearPt(b2.size.width, 100.0),
              "cache_inval_initial_100_100_100");

        [c1 setValue:150.0 type:NSTextBlockAbsoluteValueType forDimension:NSTextBlockWidth];
        NSMutableParagraphStyle *ps1 = [[[NSMutableParagraphStyle alloc] init] autorelease];
        [ps1 setTextBlocks:[NSArray arrayWithObject:c1]];
        [ts addAttribute:NSParagraphStyleAttributeName value:ps1 range:NSMakeRange(2, 2)];
        [lm ensureLayoutForTextContainer:tc];

        b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        b1 = [lm boundsRectForTextBlock:c1 atIndex:2 effectiveRange:NULL];
        b2 = [lm boundsRectForTextBlock:c2 atIndex:4 effectiveRange:NULL];
        check(nearPt(b0.size.width, 75.0) && nearPt(b1.size.width, 150.0) &&
                  nearPt(b2.size.width, 75.0),
              "cache_inval_width_middle_75_150_75");

        /* 11b. Change first cell width to 150 (clear middle) -> 150 / 75 / 75 */
        [c1 setValue:0.0 type:NSTextBlockAbsoluteValueType forDimension:NSTextBlockWidth];
        [c0 setValue:150.0 type:NSTextBlockAbsoluteValueType forDimension:NSTextBlockWidth];
        NSMutableParagraphStyle *ps0 = [[[NSMutableParagraphStyle alloc] init] autorelease];
        [ps0 setTextBlocks:[NSArray arrayWithObject:c0]];
        [ts addAttribute:NSParagraphStyleAttributeName value:ps0 range:NSMakeRange(0, 2)];
        [lm ensureLayoutForTextContainer:tc];

        b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        b1 = [lm boundsRectForTextBlock:c1 atIndex:2 effectiveRange:NULL];
        b2 = [lm boundsRectForTextBlock:c2 atIndex:4 effectiveRange:NULL];
        check(nearPt(b0.size.width, 150.0) && nearPt(b1.size.width, 75.0) &&
                  nearPt(b2.size.width, 75.0),
              "cache_inval_width_first_150_75_75");

        /* 11c. Change padding on first cell -> outer width grows by 2*padding */
        [c0 setValue:80.0 type:NSTextBlockAbsoluteValueType forDimension:NSTextBlockWidth];
        [ts addAttribute:NSParagraphStyleAttributeName value:ps0 range:NSMakeRange(0, 2)];
        [lm ensureLayoutForTextContainer:tc];
        [c0 setWidth:15.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockPadding];
        [ts addAttribute:NSParagraphStyleAttributeName value:ps0 range:NSMakeRange(0, 2)];
        [lm ensureLayoutForTextContainer:tc];

        b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        b1 = [lm boundsRectForTextBlock:c1 atIndex:2 effectiveRange:NULL];
        b2 = [lm boundsRectForTextBlock:c2 atIndex:4 effectiveRange:NULL];
        check(nearPt(b0.size.width, 110.0) && nearPt(b1.size.width, 95.0) &&
                  nearPt(b2.size.width, 95.0),
              "cache_inval_padding_110_95_95");

        /* 11d. Change border on first cell -> outer width grows by 2*border */
        [c0 setWidth:5.0 type:NSTextBlockAbsoluteValueType forLayer:NSTextBlockBorder];
        [ts addAttribute:NSParagraphStyleAttributeName value:ps0 range:NSMakeRange(0, 2)];
        [lm ensureLayoutForTextContainer:tc];

        b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
        b1 = [lm boundsRectForTextBlock:c1 atIndex:2 effectiveRange:NULL];
        b2 = [lm boundsRectForTextBlock:c2 atIndex:4 effectiveRange:NULL];
        check(nearPt(b0.size.width, 120.0) && nearPt(b1.size.width, 90.0) &&
                  nearPt(b2.size.width, 90.0),
              "cache_inval_border_120_90_90");
    }

    {
        /* 11e. Change column count (3 -> 2 while keeping tableStart/End/first/last block identical) */
        NSTextTable *t = [[[NSTextTable alloc] init] autorelease];
        [t setNumberOfColumns:3];
        [t setContentWidth:100.0 type:NSTextBlockPercentageValueType];
        [t setLayoutAlgorithm:NSTextTableAutomaticLayoutAlgorithm];

        NSTextTableBlock *r0c0 = [[[NSTextTableBlock alloc] initWithTable:t
                                                              startingRow:0
                                                                  rowSpan:1
                                                           startingColumn:0
                                                               columnSpan:1] autorelease];
        NSTextTableBlock *r0c1 = [[[NSTextTableBlock alloc] initWithTable:t
                                                              startingRow:0
                                                                  rowSpan:1
                                                           startingColumn:1
                                                               columnSpan:1] autorelease];
        NSTextTableBlock *r0c2 = [[[NSTextTableBlock alloc] initWithTable:t
                                                              startingRow:0
                                                                  rowSpan:1
                                                           startingColumn:2
                                                               columnSpan:1] autorelease];
        NSTextTableBlock *r1c0 = [[[NSTextTableBlock alloc] initWithTable:t
                                                              startingRow:1
                                                                  rowSpan:1
                                                           startingColumn:0
                                                               columnSpan:1] autorelease];
        NSTextTableBlock *r1c1 = [[[NSTextTableBlock alloc] initWithTable:t
                                                              startingRow:1
                                                                  rowSpan:1
                                                           startingColumn:1
                                                               columnSpan:1] autorelease];

        NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
        [doc appendAttributedString:makeCellText(@"A\n", r0c0, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"B\n", r0c1, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"C\n", r0c2, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"D\n", r1c0, font, NSWritingDirectionNatural)];
        [doc appendAttributedString:makeCellText(@"E\n", r1c1, font, NSWritingDirectionNatural)];

        NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
        NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
        NSTextContainer *tc =
            [[[NSTextContainer alloc] initWithContainerSize:NSMakeSize(300.0, 500.0)] autorelease];
        [tc setLineFragmentPadding:0.0];
        [lm addTextContainer:tc];
        [ts addLayoutManager:lm];
        [lm ensureLayoutForTextContainer:tc];

        NSRect b0 = [lm boundsRectForTextBlock:r0c0 atIndex:0 effectiveRange:NULL];
        check(nearPt(b0.size.width, 100.0), "cache_inval_colcount_before_100");

        /* Drop column 2 by reassigning r0c2's paragraph to r0c1 and setting numberOfColumns=2 */
        [t setNumberOfColumns:2];
        NSMutableParagraphStyle *ps1 = [[[NSMutableParagraphStyle alloc] init] autorelease];
        [ps1 setTextBlocks:[NSArray arrayWithObject:r0c1]];
        [ts addAttribute:NSParagraphStyleAttributeName value:ps1 range:NSMakeRange(4, 2)];
        [lm ensureLayoutForTextContainer:tc];

        b0 = [lm boundsRectForTextBlock:r0c0 atIndex:0 effectiveRange:NULL];
        NSRect b1 = [lm boundsRectForTextBlock:r0c1 atIndex:2 effectiveRange:NULL];
        check(nearPt(b0.size.width, 150.0) && nearPt(b1.size.width, 150.0),
              "cache_inval_colcount_after_150_150");
    }

    {
        /* 11f. Released table followed by newly allocated table (heap address reuse) */
        for (int iter = 0; iter < 8; iter++) {
            NSAutoreleasePool *inner = [[NSAutoreleasePool alloc] init];
            NSTextTable *t = [[[NSTextTable alloc] init] autorelease];
            [t setNumberOfColumns:3];
            [t setContentWidth:100.0 type:NSTextBlockPercentageValueType];
            [t setLayoutAlgorithm:NSTextTableAutomaticLayoutAlgorithm];

            NSTextTableBlock *c0 = [[[NSTextTableBlock alloc] initWithTable:t
                                                                startingRow:0
                                                                    rowSpan:1
                                                             startingColumn:0
                                                                 columnSpan:1] autorelease];
            NSTextTableBlock *c1 = [[[NSTextTableBlock alloc] initWithTable:t
                                                                startingRow:0
                                                                    rowSpan:1
                                                             startingColumn:1
                                                                 columnSpan:1] autorelease];
            NSTextTableBlock *c2 = [[[NSTextTableBlock alloc] initWithTable:t
                                                                startingRow:0
                                                                    rowSpan:1
                                                             startingColumn:2
                                                                 columnSpan:1] autorelease];
            if ((iter % 2) == 0) {
                [c0 setValue:150.0 type:NSTextBlockAbsoluteValueType forDimension:NSTextBlockWidth];
            }

            NSMutableAttributedString *doc = [[[NSMutableAttributedString alloc] init] autorelease];
            [doc appendAttributedString:makeCellText(@"A\n", c0, font, NSWritingDirectionNatural)];
            [doc appendAttributedString:makeCellText(@"B\n", c1, font, NSWritingDirectionNatural)];
            [doc appendAttributedString:makeCellText(@"C\n", c2, font, NSWritingDirectionNatural)];

            NSTextStorage *ts = [[[NSTextStorage alloc] initWithAttributedString:doc] autorelease];
            NSLayoutManager *lm = [[[NSLayoutManager alloc] init] autorelease];
            NSTextContainer *tc = [[[NSTextContainer alloc]
                initWithContainerSize:NSMakeSize(300.0, 500.0)] autorelease];
            [tc setLineFragmentPadding:0.0];
            [lm addTextContainer:tc];
            [ts addLayoutManager:lm];
            [lm ensureLayoutForTextContainer:tc];

            NSRect b0 = [lm boundsRectForTextBlock:c0 atIndex:0 effectiveRange:NULL];
            NSRect b1 = [lm boundsRectForTextBlock:c1 atIndex:2 effectiveRange:NULL];
            CGFloat exp0 = ((iter % 2) == 0) ? 150.0 : 100.0;
            CGFloat exp1 = ((iter % 2) == 0) ? 75.0 : 100.0;
            if (!nearPt(b0.size.width, exp0) || !nearPt(b1.size.width, exp1)) {
                check(0, "cache_inval_released_reused_table");
                [inner drain];
                break;
            }
            if (iter == 7) {
                check(1, "cache_inval_released_reused_table");
            }
            [inner drain];
        }
    }

    printf("SUMMARY appkit_nstexttable_layout_test fails=%d\n", g_fails);
    printf("FAILS=%d\n", g_fails);
    printf("APPKIT-NSTEXTTABLE-LAYOUT-PROBE-DONE\n");
    [pool drain];
    return g_fails ? 1 : 0;
}
