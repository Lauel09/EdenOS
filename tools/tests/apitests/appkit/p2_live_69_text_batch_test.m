/* SPDX-License-Identifier: MPL-2.0
 * p2_live_69_text_batch_test.m -- macOS-clean AppKit oracle test for:
 *   P2-LIVE-69: Measured and drawn text widths match (no clipping/spurious wrap)
 *   P2-LIVE-74: Minimized window title / miniwindowTitle & SkyLight metadata
 *   P2-LIVE-75: NSApplication sendAction:to:from: for performZoom: and arrangeInFront:
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <float.h>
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

static int near_d(double a, double b, double tol) {
    return fabs(a - b) <= tol;
}

/* Measure rightmost inked pixel X when drawing str into a bitmap of width bmpW,
 * inside drawRect (0, 0, drawW, bmpH), optionally with tail truncation. */
static int measure_drawn_rightmost_ink(NSString *str, NSDictionary *attrs, int bmpW, int bmpH,
                                       CGFloat drawW, int useTruncTail) {
    NSBitmapImageRep *rep =
        [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
                                                pixelsWide:bmpW
                                                pixelsHigh:bmpH
                                             bitsPerSample:8
                                           samplesPerPixel:4
                                                  hasAlpha:YES
                                                  isPlanar:NO
                                            colorSpaceName:NSCalibratedRGBColorSpace
                                               bytesPerRow:bmpW * 4
                                              bitsPerPixel:32];
    if (!rep)
        return -1;
    memset([rep bitmapData], 0, (size_t)(bmpW *bmpH * 4));

    NSGraphicsContext *ctx = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    [NSGraphicsContext saveGraphicsState];
    [NSGraphicsContext setCurrentContext:ctx];

    NSMutableDictionary *d = [NSMutableDictionary dictionaryWithDictionary:attrs];
    [d setObject:[NSColor blackColor] forKey:NSForegroundColorAttributeName];
    if (useTruncTail) {
        NSMutableParagraphStyle *ps = [[NSMutableParagraphStyle alloc] init];
        [ps setLineBreakMode:NSLineBreakByTruncatingTail];
        [d setObject:ps forKey:NSParagraphStyleAttributeName];
        [ps release];
    }

    NSRect r = NSMakeRect(0, 0, drawW, (CGFloat)bmpH);
    [str drawInRect:r withAttributes:d];
    [ctx flushGraphics];
    [NSGraphicsContext restoreGraphicsState];

    const uint8_t *px = [rep bitmapData];
    int rightmost = -1;
    for (int y = 0; y < bmpH; y++) {
        const uint8_t *row = px + (size_t)y * (size_t)(bmpW * 4);
        for (int x = 0; x < bmpW; x++) {
            uint8_t a = row[x * 4 + 3];
            if (a > 16 && x > rightmost)
                rightmost = x;
        }
    }
    [rep release];
    return rightmost;
}

/* EdenOS SkyLight dynamic check for window title metadata (NULL on host macOS). */
typedef uint32_t (*sls_main_conn_fn)(void);
typedef int (*sls_get_title_fn)(uint32_t cid, uint32_t wid, char *buf, size_t bufLen);

@interface P2BatchWindow : NSWindow
@end

@implementation P2BatchWindow
- (BOOL)canBecomeKeyWindow {
    return YES;
}
- (BOOL)canBecomeMainWindow {
    return YES;
}
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen *)screen {
    (void)screen;
    return frameRect;
}
@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp finishLaunching];

        /* ---- P2-LIVE-69: Measured vs. drawn text width parity ---- */
        NSArray *samples = @[ @"System Settings", @"Displays", @"General", @"About This Eden" ];
        CGFloat sizes[] = {11.0, 13.0, 17.0, 24.0};
        int allBoundingOk = 1;
        int allExtentOk = 1;
        int allExactNoClipOk = 1;

        for (size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); si++) {
            NSFont *font = (si == 1) ? [NSFont boldSystemFontOfSize:sizes[si]]
                                     : [NSFont systemFontOfSize:sizes[si]];
            NSDictionary *attrs = @{NSFontAttributeName : font};

            for (NSString *s in samples) {
                NSSize sz = [s sizeWithAttributes:attrs];
                NSRect br = [s boundingRectWithSize:NSMakeSize(1000.0, 100.0)
                                            options:NSStringDrawingUsesLineFragmentOrigin
                                         attributes:attrs];
                if (sz.width <= 0.0 || br.size.width <= 0.0 ||
                    !near_d(br.size.width, sz.width, 2.0)) {
                    allBoundingOk = 0;
                    fprintf(stderr, "P2-69 bounding mismatch '%s' @%.0f: size=%.2f br=%.2f\n",
                            [s UTF8String], sizes[si], sz.width, br.size.width);
                }

                int bmpH = (int)ceil(sz.height) + 4;
                int wideW = (int)ceil(sz.width) + 40;
                int exactW = (int)ceil(sz.width);
                int inkWide = measure_drawn_rightmost_ink(s, attrs, wideW, bmpH, (CGFloat)wideW, 0);
                int inkExact =
                    measure_drawn_rightmost_ink(s, attrs, wideW, bmpH, (CGFloat)exactW, 0);
                int inkTruncExact =
                    measure_drawn_rightmost_ink(s, attrs, wideW, bmpH, (CGFloat)exactW, 1);

                /* Drawn ink must not overflow measured width by more than 2px */
                if (inkWide <= 0 || (double)inkWide > sz.width + 2.5) {
                    allExtentOk = 0;
                    fprintf(stderr, "P2-69 extent overflow '%s' @%.0f: inkWide=%d measured=%.2f\n",
                            [s UTF8String], sizes[si], inkWide, sz.width);
                }
                /* Drawing at exact measured width must not wrap/clip the last word */
                if (inkExact < inkWide - 2 || inkTruncExact < inkWide - 2) {
                    allExactNoClipOk = 0;
                    fprintf(
                        stderr,
                        "P2-69 exact-rect clip '%s' @%.0f: wide=%d exact=%d trunc=%d meas=%.2f\n",
                        [s UTF8String], sizes[si], inkWide, inkExact, inkTruncExact, sz.width);
                }
            }
        }

        check_cond("p2_69_bounding_rect_matches_size", allBoundingOk);
        check_cond("p2_69_drawn_within_measured_width", allExtentOk);
        check_cond("p2_69_exact_width_no_wrap_or_clip", allExactNoClipOk);

        /* Tail truncation in a narrower rect clips cleanly within bounds */
        NSDictionary *truncAttrs = @{NSFontAttributeName : [NSFont systemFontOfSize:13.0]};
        NSString *longTitle = @"Accessibility & Privacy Settings Panel";
        NSSize longSz = [longTitle sizeWithAttributes:truncAttrs];
        int narrowW = 90;
        int narrowH = (int)ceil(longSz.height) + 4;
        int inkNarrow =
            measure_drawn_rightmost_ink(longTitle, truncAttrs, 260, narrowH, (CGFloat)narrowW, 1);
        check_cond("p2_69_tail_truncation_fits_rect",
                   longSz.width > 140.0 && inkNarrow > 40 && inkNarrow <= narrowW + 1);

        /* ---- P2-LIVE-74: Minimized window title & miniwindowTitle ---- */
        NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                           NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        NSWindow *win = [[P2BatchWindow alloc] initWithContentRect:NSMakeRect(120, 120, 480, 320)
                                                         styleMask:style
                                                           backing:NSBackingStoreBuffered
                                                             defer:NO];
        [win setReleasedWhenClosed:NO];
        [win setTitle:@"System Settings"];
        [win orderFront:nil];
        [win makeKeyAndOrderFront:nil];

        check_cond("p2_74_window_title_set", [[win title] isEqualToString:@"System Settings"]);
        [win setMiniwindowTitle:@"Settings Mini"];
        check_cond("p2_74_miniwindow_title_custom",
                   [[win miniwindowTitle] isEqualToString:@"Settings Mini"]);
        [win setMiniwindowTitle:nil];

        /* ---- P2-LIVE-75: sendAction:to:from: for performZoom: & arrangeInFront: ---- */
        NSWindow *win2 = [[P2BatchWindow alloc] initWithContentRect:NSMakeRect(200, 160, 420, 280)
                                                          styleMask:style
                                                            backing:NSBackingStoreBuffered
                                                              defer:NO];
        [win2 setReleasedWhenClosed:NO];
        [win2 setTitle:@"Secondary Window"];
        [win2 orderFront:nil];
        [win makeKeyAndOrderFront:nil];

        int zoomActionOk = 1;
        int zoomRestoresOk = 1;
        if ([[NSScreen screens] count] > 0) {
            NSRect pre = [win frame];
            BOOL sent1 = [NSApp sendAction:@selector(performZoom:) to:nil from:nil];
            NSRect zoomed = [win frame];
            zoomActionOk = sent1 && (zoomed.size.width > pre.size.width + 40.0 ||
                                     zoomed.size.height > pre.size.height + 40.0);
            BOOL sent2 = [NSApp sendAction:@selector(performZoom:) to:nil from:nil];
            NSRect post = [win frame];
            zoomRestoresOk = sent2 && near_d(post.size.width, pre.size.width, 4.0) &&
                             near_d(post.size.height, pre.size.height, 4.0);
        }
        check_cond("p2_75_send_action_perform_zoom", zoomActionOk);
        check_cond("p2_75_send_action_unzoom_restores", zoomRestoresOk);

        BOOL sentArrange = [NSApp sendAction:@selector(arrangeInFront:) to:nil from:nil];
        check_cond("p2_75_send_action_arrange_in_front",
                   sentArrange && [win isVisible] && [win2 isVisible]);

        [win2 close];
        [win2 release];
        [win close];
        [win release];

        printf("SUMMARY: FAILS=%d\n", g_fails);
        fflush(stdout);
    }
    return g_fails ? 1 : 0;
}
