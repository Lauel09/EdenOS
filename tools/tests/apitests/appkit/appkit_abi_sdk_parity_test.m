/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * macOS-SDK-built ABI parity test for GitHub issue #99.
 * Compiled against the host macOS SDK (arm64) and executed identically on both
 * host macOS and EdenOS arm64 VM.  Tests:
 *   1. Scroll wheel (NSEvent deltaX/deltaY/scrollingDeltaX/scrollingDeltaY,
 *      NSScrollView vertical/horizontal line/page scroll)
 *   2. Paragraph spacing (NSParagraphStyle / NSMutableParagraphStyle)
 *   3. Table selection (NSTableView selectedRow, numberOfSelectedRows,
 *      isRowSelected:, deselectAll: -> -1, gridStyleMask)
 *   4. Print margins (NSPrintInfo top/bottom/left/rightMargin, orientation)
 *   5. Bitmap bytesPerRow (NSBitmapImageRep pixelsWide/High, bitsPerSample,
 *      samplesPerPixel, bytesPerRow, bitsPerPixel, numberOfPlanes, bytesPerPlane)
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <math.h>
#import <stdio.h>

static int g_fails = 0;

static void check_cond(const char *name, BOOL ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fails++;
}

static BOOL approx(CGFloat a, CGFloat b) {
    return fabs((double)a - (double)b) < 1e-4;
}

@interface ParityTableDS : NSObject <NSTableViewDataSource>
@end
@implementation ParityTableDS
- (NSInteger)numberOfRowsInTableView:(NSTableView *)tv {
    (void)tv;
    return 5;
}
- (id)tableView:(NSTableView *)tv
    objectValueForTableColumn:(NSTableColumn *)col
                          row:(NSInteger)row {
    (void)tv;
    (void)col;
    return [NSString stringWithFormat:@"row-%ld", (long)row];
}
@end

int main(void) {
    @autoreleasepool {
        /* 1. Scroll wheel */
        CGEventRef cgScroll = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 2, -3, 2);
        NSEvent *scrollEv = (cgScroll != NULL) ? [NSEvent eventWithCGEvent:cgScroll] : nil;
        CGFloat dy = scrollEv ? [scrollEv deltaY] : 0.0;
        CGFloat dx = scrollEv ? [scrollEv deltaX] : 0.0;
        CGFloat sdy = scrollEv ? [scrollEv scrollingDeltaY] : 0.0;
        CGFloat sdx = scrollEv ? [scrollEv scrollingDeltaX] : 0.0;
        if (cgScroll != NULL)
            CFRelease(cgScroll);

        printf("VAL scroll.deltaY=%.2f\n", (double)dy);
        printf("VAL scroll.deltaX=%.2f\n", (double)dx);
        printf("VAL scroll.scrollingDeltaY=%.2f\n", (double)sdy);
        printf("VAL scroll.scrollingDeltaX=%.2f\n", (double)sdx);
        check_cond("scroll_event_deltaY", approx(dy, -3.0));
        check_cond("scroll_event_deltaX", approx(dx, 2.0));
        check_cond("scroll_event_scrollingDeltaY", approx(sdy, -3.0));
        check_cond("scroll_event_scrollingDeltaX", approx(sdx, 2.0));

        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 200, 150)];
        [sv setVerticalLineScroll:18.5];
        [sv setHorizontalLineScroll:12.25];
        [sv setVerticalPageScroll:24.75];
        [sv setHorizontalPageScroll:16.5];
        CGFloat vls = [sv verticalLineScroll];
        CGFloat hls = [sv horizontalLineScroll];
        CGFloat vps = [sv verticalPageScroll];
        CGFloat hps = [sv horizontalPageScroll];
        printf("VAL scrollview.verticalLineScroll=%.2f\n", (double)vls);
        printf("VAL scrollview.horizontalLineScroll=%.2f\n", (double)hls);
        printf("VAL scrollview.verticalPageScroll=%.2f\n", (double)vps);
        printf("VAL scrollview.horizontalPageScroll=%.2f\n", (double)hps);
        check_cond("scrollview_verticalLineScroll", approx(vls, 18.5));
        check_cond("scrollview_horizontalLineScroll", approx(hls, 12.25));
        check_cond("scrollview_verticalPageScroll", approx(vps, 24.75));
        check_cond("scrollview_horizontalPageScroll", approx(hps, 16.5));

        /* 2. Paragraph spacing */
        NSMutableParagraphStyle *mps = [[NSMutableParagraphStyle alloc] init];
        [mps setParagraphSpacing:14.5];
        [mps setParagraphSpacingBefore:6.25];
        [mps setLineSpacing:3.75];
        [mps setHeadIndent:20.5];
        [mps setFirstLineHeadIndent:10.25];
        [mps setMinimumLineHeight:16.0];
        [mps setMaximumLineHeight:32.5];
        [mps setLineHeightMultiple:1.25];
        [mps setAlignment:NSTextAlignmentCenter];
        NSParagraphStyle *ps = [mps copy];
        printf("VAL para.paragraphSpacing=%.2f\n", (double)[ps paragraphSpacing]);
        printf("VAL para.paragraphSpacingBefore=%.2f\n", (double)[ps paragraphSpacingBefore]);
        printf("VAL para.lineSpacing=%.2f\n", (double)[ps lineSpacing]);
        printf("VAL para.headIndent=%.2f\n", (double)[ps headIndent]);
        printf("VAL para.firstLineHeadIndent=%.2f\n", (double)[ps firstLineHeadIndent]);
        printf("VAL para.minimumLineHeight=%.2f\n", (double)[ps minimumLineHeight]);
        printf("VAL para.maximumLineHeight=%.2f\n", (double)[ps maximumLineHeight]);
        printf("VAL para.lineHeightMultiple=%.2f\n", (double)[ps lineHeightMultiple]);
        printf("VAL para.alignment=%ld\n", (long)[ps alignment]);
        check_cond("para_spacing", approx([ps paragraphSpacing], 14.5));
        check_cond("para_spacingBefore", approx([ps paragraphSpacingBefore], 6.25));
        check_cond("para_lineSpacing", approx([ps lineSpacing], 3.75));
        check_cond("para_headIndent", approx([ps headIndent], 20.5));
        check_cond("para_firstLineHeadIndent", approx([ps firstLineHeadIndent], 10.25));
        check_cond("para_minLineHeight", approx([ps minimumLineHeight], 16.0));
        check_cond("para_maxLineHeight", approx([ps maximumLineHeight], 32.5));
        check_cond("para_lineHeightMultiple", approx([ps lineHeightMultiple], 1.25));
        check_cond("para_alignment", [ps alignment] == NSTextAlignmentCenter);

        /* 3. Table selection */
        NSTableView *tv = [[NSTableView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
        NSTableColumn *col = [[NSTableColumn alloc] initWithIdentifier:@"c0"];
        [tv addTableColumn:col];
        ParityTableDS *ds = [[ParityTableDS alloc] init];
        [tv setDataSource:ds];
        [tv reloadData];
        [tv selectRowIndexes:[NSIndexSet indexSetWithIndex:3] byExtendingSelection:NO];
        NSInteger selRow = [tv selectedRow];
        NSInteger numSel = [tv numberOfSelectedRows];
        BOOL row3 = [tv isRowSelected:3];
        BOOL row1 = [tv isRowSelected:1];
        [tv deselectAll:nil];
        NSInteger emptySel = [tv selectedRow];
        NSUInteger wantGrid =
            NSTableViewSolidVerticalGridLineMask | NSTableViewSolidHorizontalGridLineMask;
        [tv setGridStyleMask:wantGrid];
        NSUInteger gotGrid = [tv gridStyleMask];
        printf("VAL table.selectedRow=%ld\n", (long)selRow);
        printf("VAL table.numberOfSelectedRows=%ld\n", (long)numSel);
        printf("VAL table.isRow3Selected=%d\n", row3 ? 1 : 0);
        printf("VAL table.isRow1Selected=%d\n", row1 ? 1 : 0);
        printf("VAL table.deselectedRow=%ld\n", (long)emptySel);
        printf("VAL table.gridStyleMask=%lu\n", (unsigned long)gotGrid);
        check_cond("table_selectedRow", selRow == 3);
        check_cond("table_numberOfSelectedRows", numSel == 1);
        check_cond("table_isRow3Selected", row3 == YES);
        check_cond("table_isRow1Selected", row1 == NO);
        check_cond("table_deselectedRow_minus1", emptySel == -1);
        check_cond("table_gridStyleMask", gotGrid == wantGrid);

        /* 4. Print margins */
        NSPrintInfo *pi = [[NSPrintInfo alloc] initWithDictionary:@{}];
        [pi setTopMargin:72.5];
        [pi setBottomMargin:54.25];
        [pi setLeftMargin:36.75];
        [pi setRightMargin:48.125];
        [pi setOrientation:NSPaperOrientationLandscape];
        printf("VAL print.topMargin=%.3f\n", (double)[pi topMargin]);
        printf("VAL print.bottomMargin=%.3f\n", (double)[pi bottomMargin]);
        printf("VAL print.leftMargin=%.3f\n", (double)[pi leftMargin]);
        printf("VAL print.rightMargin=%.3f\n", (double)[pi rightMargin]);
        printf("VAL print.orientation=%ld\n", (long)[pi orientation]);
        check_cond("print_topMargin", approx([pi topMargin], 72.5));
        check_cond("print_bottomMargin", approx([pi bottomMargin], 54.25));
        check_cond("print_leftMargin", approx([pi leftMargin], 36.75));
        check_cond("print_rightMargin", approx([pi rightMargin], 48.125));
        check_cond("print_orientation", [pi orientation] == NSPaperOrientationLandscape);

        /* 5. Bitmap bytesPerRow */
        NSBitmapImageRep *rep =
            [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                    pixelsWide:64
                                                    pixelsHigh:32
                                                 bitsPerSample:8
                                               samplesPerPixel:4
                                                      hasAlpha:YES
                                                      isPlanar:NO
                                                colorSpaceName:NSCalibratedRGBColorSpace
                                                   bytesPerRow:256
                                                  bitsPerPixel:32];
        NSInteger pw = [rep pixelsWide];
        NSInteger ph = [rep pixelsHigh];
        NSInteger bps = [rep bitsPerSample];
        NSInteger spp = [rep samplesPerPixel];
        NSInteger bpr = [rep bytesPerRow];
        NSInteger bpp = [rep bitsPerPixel];
        NSInteger planes = [rep numberOfPlanes];
        NSInteger bplane = [rep bytesPerPlane];
        printf("VAL bitmap.pixelsWide=%ld\n", (long)pw);
        printf("VAL bitmap.pixelsHigh=%ld\n", (long)ph);
        printf("VAL bitmap.bitsPerSample=%ld\n", (long)bps);
        printf("VAL bitmap.samplesPerPixel=%ld\n", (long)spp);
        printf("VAL bitmap.bytesPerRow=%ld\n", (long)bpr);
        printf("VAL bitmap.bitsPerPixel=%ld\n", (long)bpp);
        printf("VAL bitmap.numberOfPlanes=%ld\n", (long)planes);
        printf("VAL bitmap.bytesPerPlane=%ld\n", (long)bplane);
        check_cond("bitmap_pixelsWide", pw == 64);
        check_cond("bitmap_pixelsHigh", ph == 32);
        check_cond("bitmap_bitsPerSample", bps == 8);
        check_cond("bitmap_samplesPerPixel", spp == 4);
        check_cond("bitmap_bytesPerRow", bpr == 256);
        check_cond("bitmap_bitsPerPixel", bpp == 32);
        check_cond("bitmap_numberOfPlanes", planes == 1);
        check_cond("bitmap_bytesPerPlane", bplane == 256 * 32);

        printf("SUMMARY appkit_abi_sdk_parity_test fails=%d\n", g_fails);
    }
    return g_fails == 0 ? 0 : 1;
}
