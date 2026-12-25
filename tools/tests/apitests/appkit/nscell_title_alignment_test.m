/* SPDX-License-Identifier: MPL-2.0
 * nscell_title_alignment_test.m -- Differential pixel test for NSButton, NSSegmentedControl,
 * and NSPopUpButton title alignment (left/center/right, truncated/untruncated, 1x/2x).
 * Regression guard for P1-LIVE-81 (blank centered titles in System Settings, Pulse, Atlas).
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int g_fails = 0;

static void check_cond(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

typedef struct {
    int inkPixels;
    int minX;
    int maxX;
    int minY;
    int maxY;
    double centerX;
    uint32_t crc;
    int pxW;
    int pxH;
} InkMetrics;

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static NSWindow *g_hostWin = nil;

static NSBitmapImageRep *render_view_bitmap(NSView *view, int ptW, int ptH, int scale) {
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
    memset([rep bitmapData], 0, (size_t)(pxW *pxH * 4));

    /* Attach to shared offscreen window BEFORE pushing bitmap graphics context */
    [view setFrame:NSMakeRect(0, 0, (CGFloat)ptW, (CGFloat)ptH)];
    if (g_hostWin) {
        [[g_hostWin contentView] addSubview:view];
        if ([view respondsToSelector:@selector(layoutSubtreeIfNeeded)]) {
            [view layoutSubtreeIfNeeded];
        }
    }

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];

    CGContextRef cg = [ctx CGContext];
    CGContextSaveGState(cg);
    if (scale > 1) {
        CGContextScaleCTM(cg, (CGFloat)scale, (CGFloat)scale);
    }

    /* Fill solid white background so antialiasing diffs are deterministic */
    [[NSColor whiteColor] setFill];
    NSRectFill(NSMakeRect(0, 0, (CGFloat)ptW, (CGFloat)ptH));

    if ([view isKindOfClass:[NSSegmentedControl class]]) {
        [view displayRectIgnoringOpacity:[view bounds] inContext:ctx];
    } else if ([view isKindOfClass:[NSControl class]]) {
        NSControl *ctrl = (NSControl *)view;
        [[ctrl cell] drawWithFrame:[ctrl bounds] inView:ctrl];
    } else {
        [view drawRect:[view bounds]];
    }

    CGContextRestoreGState(cg);
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];

    if (g_hostWin) {
        [view removeFromSuperview];
    }
    return rep;
}

static InkMetrics diff_bitmaps_region(NSBitmapImageRep *fg, NSBitmapImageRep *bg, int x0, int x1,
                                      int y0, int y1) {
    InkMetrics m;
    memset(&m, 0, sizeof(m));
    m.minX = 1 << 20;
    m.maxX = -1;
    m.minY = 1 << 20;
    m.maxY = -1;
    m.pxW = (int)[fg pixelsWide];
    m.pxH = (int)[fg pixelsHigh];

    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > m.pxW)
        x1 = m.pxW;
    if (y1 > m.pxH)
        y1 = m.pxH;

    const uint8_t *pFg = [fg bitmapData];
    const uint8_t *pBg = [bg bitmapData];
    int bpr = (int)[fg bytesPerRow];
    uint32_t crc = 0;

    for (int y = y0; y < y1; y++) {
        const uint8_t *rFg = pFg + (size_t)y * (size_t)bpr;
        const uint8_t *rBg = pBg + (size_t)y * (size_t)bpr;
        for (int x = x0; x < x1; x++) {
            int dr = abs((int)rFg[x * 4 + 0] - (int)rBg[x * 4 + 0]);
            int dg = abs((int)rFg[x * 4 + 1] - (int)rBg[x * 4 + 1]);
            int db = abs((int)rFg[x * 4 + 2] - (int)rBg[x * 4 + 2]);
            int da = abs((int)rFg[x * 4 + 3] - (int)rBg[x * 4 + 3]);
            int d = dr;
            if (dg > d)
                d = dg;
            if (db > d)
                d = db;
            if (da > d)
                d = da;
            uint8_t bit = (d > 16) ? 1 : 0;
            if (bit) {
                m.inkPixels++;
                if (x < m.minX)
                    m.minX = x;
                if (x > m.maxX)
                    m.maxX = x;
                if (y < m.minY)
                    m.minY = y;
                if (y > m.maxY)
                    m.maxY = y;
                crc = crc32_update(crc, &bit, 1);
            }
        }
    }
    if (m.inkPixels > 0) {
        m.centerX = 0.5 * ((double)m.minX + (double)m.maxX);
        m.crc = crc;
    } else {
        m.minX = -1;
        m.minY = -1;
        m.centerX = -1.0;
        m.crc = 0;
    }
    return m;
}

static NSButton *make_button(NSString *title, NSTextAlignment align, NSLineBreakMode lbm, int ptW,
                             int ptH) {
    NSButton *btn = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, (CGFloat)ptW, (CGFloat)ptH)];
    [btn setBezelStyle:NSBezelStyleRounded];
    [btn setBordered:YES];
    [btn setFont:[NSFont systemFontOfSize:13.0]];
    [btn setAlignment:align];
    [[btn cell] setLineBreakMode:lbm];
    [btn setTitle:title];
    return btn;
}

static InkMetrics measure_button(NSString *title, NSTextAlignment align, NSLineBreakMode lbm,
                                 int ptW, int ptH, int scale, uint32_t *outSecondCrc) {
    NSButton *bgBtn = make_button(@"", align, lbm, ptW, ptH);
    NSButton *fgBtn = make_button(title, align, lbm, ptW, ptH);

    NSBitmapImageRep *bgRep = render_view_bitmap(bgBtn, ptW, ptH, scale);
    NSBitmapImageRep *fgRep1 = render_view_bitmap(fgBtn, ptW, ptH, scale);
    InkMetrics m = diff_bitmaps_region(fgRep1, bgRep, 0, ptW * scale, 0, ptH * scale);

    if (outSecondCrc) {
        NSBitmapImageRep *fgRep2 = render_view_bitmap(fgBtn, ptW, ptH, scale);
        InkMetrics m2 = diff_bitmaps_region(fgRep2, bgRep, 0, ptW * scale, 0, ptH * scale);
        *outSecondCrc = m2.crc;
        [fgRep2 release];
    }

    [bgRep release];
    [fgRep1 release];
    [bgBtn release];
    [fgBtn release];
    return m;
}

static NSSegmentedControl *make_segmented(NSString *lbl0, NSString *lbl1, int ptW, int ptH) {
    NSSegmentedControl *seg =
        [[NSSegmentedControl alloc] initWithFrame:NSMakeRect(0, 0, (CGFloat)ptW, (CGFloat)ptH)];
    [seg setSegmentCount:2];
    [seg setSegmentStyle:NSSegmentStyleRounded];
    [seg setFont:[NSFont systemFontOfSize:13.0]];
    [seg setWidth:(CGFloat)(ptW / 2) forSegment:0];
    [seg setWidth:(CGFloat)(ptW / 2) forSegment:1];
    [seg setLabel:lbl0 forSegment:0];
    [seg setLabel:lbl1 forSegment:1];
    [seg setSelectedSegment:0];
    return seg;
}

static NSPopUpButton *make_popup(NSString *title, NSTextAlignment align, NSLineBreakMode lbm,
                                 int ptW, int ptH) {
    NSPopUpButton *pop =
        [[NSPopUpButton alloc] initWithFrame:NSMakeRect(0, 0, (CGFloat)ptW, (CGFloat)ptH)
                                   pullsDown:NO];
    [pop setFont:[NSFont systemFontOfSize:13.0]];
    [pop setAlignment:align];
    [[pop cell] setLineBreakMode:lbm];
    [pop addItemWithTitle:title];
    [pop selectItemAtIndex:0];
    return pop;
}

static InkMetrics measure_popup(NSString *title, NSTextAlignment align, NSLineBreakMode lbm,
                                int ptW, int ptH, int scale) {
    NSPopUpButton *bgPop = make_popup(@"", align, lbm, ptW, ptH);
    NSPopUpButton *fgPop = make_popup(title, align, lbm, ptW, ptH);

    NSBitmapImageRep *bgRep = render_view_bitmap(bgPop, ptW, ptH, scale);
    NSBitmapImageRep *fgRep = render_view_bitmap(fgPop, ptW, ptH, scale);
    /* Exclude rightmost 20pt where the popup disclosure arrows sit */
    int contentMaxX = (ptW - 20) * scale;
    InkMetrics m = diff_bitmaps_region(fgRep, bgRep, 0, contentMaxX, 0, ptH * scale);

    [bgRep release];
    [fgRep release];
    [bgPop release];
    [fgPop release];
    return m;
}

static void run_scale_suite(int scale) {
    const char *stag = (scale == 2) ? "2x" : "1x";
    char name[128];

    /* Resolve platform ABI values for Center vs Right from default NSButton alignment
     * (arm64 macOS uses iOS enum values 1/2, x86_64 macOS & Cocotron use 2/1). */
    NSButton *probeBtn = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 100, 28)];
    NSTextAlignment alignLeft = NSTextAlignmentLeft;
    NSTextAlignment alignCenter = [probeBtn alignment];
    NSTextAlignment alignRight =
        (alignCenter == (NSTextAlignment)1) ? (NSTextAlignment)2 : (NSTextAlignment)1;
    [probeBtn release];

    /* 1. NSButton untruncated: Left / Center / Right */
    const int btnW = 200;
    const int btnH = 28;
    const double pxW = (double)(btnW * scale);
    uint32_t crc2 = 0;

    InkMetrics bL =
        measure_button(@"OK", alignLeft, NSLineBreakByTruncatingTail, btnW, btnH, scale, NULL);
    InkMetrics bC =
        measure_button(@"OK", alignCenter, NSLineBreakByTruncatingTail, btnW, btnH, scale, &crc2);
    InkMetrics bR =
        measure_button(@"OK", alignRight, NSLineBreakByTruncatingTail, btnW, btnH, scale, NULL);

    fprintf(stderr,
            "INFO [%s] NSButton untrunc: L(ink=%d x=[%d..%d] cx=%.1f crc=%08x) "
            "C(ink=%d x=[%d..%d] cx=%.1f crc=%08x/%08x) R(ink=%d x=[%d..%d] cx=%.1f crc=%08x)\n",
            stag, bL.inkPixels, bL.minX, bL.maxX, bL.centerX, bL.crc, bC.inkPixels, bC.minX,
            bC.maxX, bC.centerX, bC.crc, crc2, bR.inkPixels, bR.minX, bR.maxX, bR.centerX, bR.crc);

    snprintf(name, sizeof(name), "nsbutton_untrunc_left_%s", stag);
    check_cond(name, bL.inkPixels > 0 && bL.crc != 0 && bL.centerX < pxW * 0.40);

    snprintf(name, sizeof(name), "nsbutton_untrunc_center_%s", stag);
    check_cond(name, bC.inkPixels > 0 && bC.crc != 0 && bC.crc == crc2 &&
                         bC.centerX >= pxW * 0.35 && bC.centerX <= pxW * 0.65);

    snprintf(name, sizeof(name), "nsbutton_untrunc_right_%s", stag);
    check_cond(name, bR.inkPixels > 0 && bR.crc != 0 && bR.centerX > pxW * 0.60);

    snprintf(name, sizeof(name), "nsbutton_untrunc_order_%s", stag);
    check_cond(name, bL.inkPixels > 0 && bC.inkPixels > 0 && bR.inkPixels > 0 &&
                         (bC.centerX - bL.centerX) > 20.0 * scale &&
                         (bR.centerX - bC.centerX) > 20.0 * scale);

    /* 2. NSButton truncated: Left / Center / Right */
    const int tBtnW = 110;
    const double tPxW = (double)(tBtnW * scale);
    NSString *longTitle = @"Very Long Button Title That Must Truncate Cleanly";

    InkMetrics btL =
        measure_button(longTitle, alignLeft, NSLineBreakByTruncatingTail, tBtnW, btnH, scale, NULL);
    InkMetrics btC = measure_button(longTitle, alignCenter, NSLineBreakByTruncatingTail, tBtnW,
                                    btnH, scale, NULL);
    InkMetrics btR = measure_button(longTitle, alignRight, NSLineBreakByTruncatingTail, tBtnW, btnH,
                                    scale, NULL);

    fprintf(stderr,
            "INFO [%s] NSButton trunc: L(ink=%d x=[%d..%d] crc=%08x) "
            "C(ink=%d x=[%d..%d] crc=%08x) R(ink=%d x=[%d..%d] crc=%08x)\n",
            stag, btL.inkPixels, btL.minX, btL.maxX, btL.crc, btC.inkPixels, btC.minX, btC.maxX,
            btC.crc, btR.inkPixels, btR.minX, btR.maxX, btR.crc);

    snprintf(name, sizeof(name), "nsbutton_trunc_left_%s", stag);
    check_cond(name, btL.inkPixels > 0 && btL.crc != 0 && btL.minX >= 0 && btL.maxX < (int)tPxW &&
                         (btL.maxX - btL.minX) >= (int)(tPxW * 0.40));

    snprintf(name, sizeof(name), "nsbutton_trunc_center_%s", stag);
    check_cond(name, btC.inkPixels > 0 && btC.crc != 0 && btC.minX >= 0 && btC.maxX < (int)tPxW &&
                         (btC.maxX - btC.minX) >= (int)(tPxW * 0.40));

    snprintf(name, sizeof(name), "nsbutton_trunc_right_%s", stag);
    check_cond(name, btR.inkPixels > 0 && btR.crc != 0 && btR.minX >= 0 && btR.maxX < (int)tPxW &&
                         (btR.maxX - btR.minX) >= (int)(tPxW * 0.40));

    /* 3. NSSegmentedControl untruncated (2 segments, centered) */
    const int segW = 220;
    const int segH = 28;
    const int halfPx = (segW / 2) * scale;
    NSSegmentedControl *segBg = make_segmented(@"", @"", segW, segH);
    NSSegmentedControl *segFg = make_segmented(@"Alpha", @"Beta", segW, segH);
    NSBitmapImageRep *segBgRep = render_view_bitmap(segBg, segW, segH, scale);
    NSBitmapImageRep *segFgRep = render_view_bitmap(segFg, segW, segH, scale);
    InkMetrics s0 = diff_bitmaps_region(segFgRep, segBgRep, 0, halfPx, 0, segH * scale);
    InkMetrics s1 = diff_bitmaps_region(segFgRep, segBgRep, halfPx, segW * scale, 0, segH * scale);

    fprintf(stderr,
            "INFO [%s] NSSegmentedControl untrunc: seg0(ink=%d x=[%d..%d] cx=%.1f crc=%08x) "
            "seg1(ink=%d x=[%d..%d] cx=%.1f crc=%08x)\n",
            stag, s0.inkPixels, s0.minX, s0.maxX, s0.centerX, s0.crc, s1.inkPixels, s1.minX,
            s1.maxX, s1.centerX, s1.crc);

    snprintf(name, sizeof(name), "nssegmented_untrunc_seg0_%s", stag);
    check_cond(name, s0.inkPixels > 0 && s0.crc != 0 && s0.centerX >= halfPx * 0.20 &&
                         s0.centerX <= halfPx * 0.80);

    snprintf(name, sizeof(name), "nssegmented_untrunc_seg1_%s", stag);
    check_cond(name, s1.inkPixels > 0 && s1.crc != 0 && s1.centerX >= halfPx + halfPx * 0.20 &&
                         s1.centerX <= halfPx + halfPx * 0.80);

    [segBgRep release];
    [segFgRep release];
    [segBg release];
    [segFg release];

    /* 4. NSSegmentedControl truncated (2 narrow segments) */
    const int tSegW = 160;
    const int tHalfPx = (tSegW / 2) * scale;
    NSSegmentedControl *tSegBg = make_segmented(@"", @"", tSegW, segH);
    NSSegmentedControl *tSegFg =
        make_segmented(@"LongFirstSegmentTitle", @"LongSecondSegmentTitle", tSegW, segH);
    NSBitmapImageRep *tSegBgRep = render_view_bitmap(tSegBg, tSegW, segH, scale);
    NSBitmapImageRep *tSegFgRep = render_view_bitmap(tSegFg, tSegW, segH, scale);
    InkMetrics ts0 = diff_bitmaps_region(tSegFgRep, tSegBgRep, 0, tHalfPx, 0, segH * scale);
    InkMetrics ts1 =
        diff_bitmaps_region(tSegFgRep, tSegBgRep, tHalfPx, tSegW * scale, 0, segH * scale);

    fprintf(stderr,
            "INFO [%s] NSSegmentedControl trunc: seg0(ink=%d x=[%d..%d] crc=%08x) "
            "seg1(ink=%d x=[%d..%d] crc=%08x)\n",
            stag, ts0.inkPixels, ts0.minX, ts0.maxX, ts0.crc, ts1.inkPixels, ts1.minX, ts1.maxX,
            ts1.crc);

    snprintf(name, sizeof(name), "nssegmented_trunc_seg0_%s", stag);
    check_cond(name,
               ts0.inkPixels > 0 && ts0.crc != 0 && (ts0.maxX - ts0.minX) >= (int)(tHalfPx * 0.35));

    snprintf(name, sizeof(name), "nssegmented_trunc_seg1_%s", stag);
    check_cond(name,
               ts1.inkPixels > 0 && ts1.crc != 0 && (ts1.maxX - ts1.minX) >= (int)(tHalfPx * 0.35));

    [tSegBgRep release];
    [tSegFgRep release];
    [tSegBg release];
    [tSegFg release];

    /* 5. NSPopUpButton untruncated + truncated: Left / Center / Right */
    const int popW = 200;
    const int popH = 28;
    const double popContentW = (double)((popW - 20) * scale);

    InkMetrics pL =
        measure_popup(@"Item", alignLeft, NSLineBreakByTruncatingTail, popW, popH, scale);
    InkMetrics pC =
        measure_popup(@"Item", alignCenter, NSLineBreakByTruncatingTail, popW, popH, scale);
    InkMetrics pR =
        measure_popup(@"Item", alignRight, NSLineBreakByTruncatingTail, popW, popH, scale);

    fprintf(
        stderr,
        "INFO [%s] NSPopUpButton untrunc: L(ink=%d cx=%.1f) C(ink=%d cx=%.1f) R(ink=%d cx=%.1f)\n",
        stag, pL.inkPixels, pL.centerX, pC.inkPixels, pC.centerX, pR.inkPixels, pR.centerX);

    snprintf(name, sizeof(name), "nspopup_untrunc_left_%s", stag);
    check_cond(name, pL.inkPixels > 0 && pL.crc != 0 && pL.centerX < popContentW * 0.45);

    snprintf(name, sizeof(name), "nspopup_untrunc_center_%s", stag);
    check_cond(name, pC.inkPixels > 0 && pC.crc != 0 && pC.centerX >= popContentW * 0.25 &&
                         pC.centerX <= popContentW * 0.75);

    snprintf(name, sizeof(name), "nspopup_untrunc_right_%s", stag);
    check_cond(name, pR.inkPixels > 0 && pR.crc != 0 && pR.centerX > popContentW * 0.55);

    const int tPopW = 120;
    NSString *longPop = @"Very Long PopUp Menu Item Title Truncation";
    InkMetrics ptL =
        measure_popup(longPop, alignLeft, NSLineBreakByTruncatingTail, tPopW, popH, scale);
    InkMetrics ptC =
        measure_popup(longPop, alignCenter, NSLineBreakByTruncatingTail, tPopW, popH, scale);
    InkMetrics ptR =
        measure_popup(longPop, alignRight, NSLineBreakByTruncatingTail, tPopW, popH, scale);

    fprintf(stderr,
            "INFO [%s] NSPopUpButton trunc: L(ink=%d x=[%d..%d]) C(ink=%d x=[%d..%d]) R(ink=%d "
            "x=[%d..%d])\n",
            stag, ptL.inkPixels, ptL.minX, ptL.maxX, ptC.inkPixels, ptC.minX, ptC.maxX,
            ptR.inkPixels, ptR.minX, ptR.maxX);

    snprintf(name, sizeof(name), "nspopup_trunc_left_%s", stag);
    check_cond(name, ptL.inkPixels > 0 && ptL.crc != 0);

    snprintf(name, sizeof(name), "nspopup_trunc_center_%s", stag);
    check_cond(name, ptC.inkPixels > 0 && ptC.crc != 0);

    snprintf(name, sizeof(name), "nspopup_trunc_right_%s", stag);
    check_cond(name, ptR.inkPixels > 0 && ptR.crc != 0);
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp finishLaunching];

        g_hostWin = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 64)
                                                styleMask:NSWindowStyleMaskBorderless
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
        [g_hostWin setReleasedWhenClosed:NO];

        run_scale_suite(1);
        run_scale_suite(2);

        [g_hostWin close];
        [g_hostWin release];
        g_hostWin = nil;

        printf("SUMMARY: FAILS=%d\n", g_fails);
        fflush(stdout);
    }
    return g_fails ? 1 : 0;
}
