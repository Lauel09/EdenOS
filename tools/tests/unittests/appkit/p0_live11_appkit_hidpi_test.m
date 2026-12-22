/* SPDX-License-Identifier: MPL-2.0
 * Regression & unit test for P0-LIVE-11 (AppKit 2x HiDPI Window Geometry,
 * Backing Store & Pointer Coordinate Parity across 1280x800@1x, 1920x1080@1x,
 * and 2560x1600@2x on arm64 + amd64):
 * - _appkit_screen_logical_frames (logical frame & visibleFrame vs physical px)
 * - _appkit_window_logical_to_skylight_origin & _local_rect (SkyLight bounds)
 * - _appkit_hid_physical_to_logical_screen_point & _window_point (HID parity)
 * - Live NSScreen / NSWindow backingScaleFactor & CGContext/IOSurface backing size
 * - Preservation of P1-LIVE-19 _appkit_gl_compute_blit_rect (Alacritty 2x GL)
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

extern void _appkit_screen_logical_frames(CGRect physFrame, CGRect physVisFrame, double scale,
                                          CGRect *outFrame, CGRect *outVisFrame);
extern void _appkit_window_logical_to_skylight_origin(NSRect logicalFrame, double physScreenH,
                                                      double backingScale, float *outSlX,
                                                      float *outSlY);
extern CGRect _appkit_window_logical_to_skylight_local_rect(NSSize logicalSize,
                                                            double backingScale);
extern void _appkit_hid_physical_to_logical_screen_point(double physX, double physY,
                                                         double physDispH, double backingScale,
                                                         NSPoint *outScreenPt);
extern void _appkit_hid_physical_to_logical_window_point(double physX, double physY,
                                                         double physWinX, double physWinY,
                                                         double physWinH, double backingScale,
                                                         NSPoint *outWinPt);
extern BOOL _appkit_gl_compute_blit_rect(int surfW, int surfH, int stridePx, unsigned styleMask,
                                         double backingScale, int *outX, int *outY, int *outW,
                                         int *outH);

@interface NSScreen (P0Live11Private)
- (id)initWithFrame:(NSRect)frame visibleFrame:(NSRect)visibleFrame;
- (void)_setBackingScaleFactor:(CGFloat)scale;
@end

@interface NSWindow (P0Live11Private)
- (CGContextRef)cgContext;
- (void)_setBackingScaleFactor:(CGFloat)scale;
@end

static int g_fails = 0;

static int approx(double a, double b) {
    return fabs(a - b) < 1e-3;
}

static void check_cond(int cond, const char *name) {
    if (cond) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        fprintf(stderr, "FAIL: %s\n", name);
        g_fails++;
    }
}

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. NSScreen logical frame / visibleFrame conversion */
    CGRect lf = CGRectZero, lv = CGRectZero;

    _appkit_screen_logical_frames(CGRectMake(0, 0, 1280, 800), CGRectMake(0, 0, 1280, 776), 1.0,
                                  &lf, &lv);
    check_cond(approx(lf.size.width, 1280.0) && approx(lf.size.height, 800.0) &&
                   approx(lv.size.width, 1280.0) && approx(lv.size.height, 776.0),
               "screen_logical_1280x800_1x");

    _appkit_screen_logical_frames(CGRectMake(0, 0, 1920, 1080), CGRectMake(0, 0, 1920, 1056), 1.0,
                                  &lf, &lv);
    check_cond(approx(lf.size.width, 1920.0) && approx(lf.size.height, 1080.0) &&
                   approx(lv.size.width, 1920.0) && approx(lv.size.height, 1056.0),
               "screen_logical_1920x1080_1x");

    _appkit_screen_logical_frames(CGRectMake(0, 0, 2560, 1600), CGRectMake(0, 0, 2560, 1576), 2.0,
                                  &lf, &lv);
    check_cond(approx(lf.size.width, 1280.0) && approx(lf.size.height, 800.0) &&
                   approx(lv.size.width, 1280.0) && approx(lv.size.height, 776.0),
               "screen_logical_2560x1600_2x");

    _appkit_screen_logical_frames(CGRectMake(0, 0, 1280, 800), CGRectMake(0, 0, 1280, 776), 0.0,
                                  &lf, &lv);
    check_cond(approx(lf.size.width, 1280.0) && approx(lf.size.height, 800.0),
               "screen_logical_invalid_scale_clamped");

    /* 2. NSWindow logical -> SkyLight physical origin & local rect */
    float slX = 0.0f, slY = 0.0f;
    CGRect localR = CGRectZero;

    _appkit_window_logical_to_skylight_origin(NSMakeRect(100, 80, 640, 480), 800.0, 1.0, &slX,
                                              &slY);
    localR = _appkit_window_logical_to_skylight_local_rect(NSMakeSize(640, 480), 1.0);
    check_cond(approx(slX, 100.0) && approx(slY, 240.0) && approx(localR.size.width, 640.0) &&
                   approx(localR.size.height, 480.0),
               "window_skylight_1280x800_1x");

    _appkit_window_logical_to_skylight_origin(NSMakeRect(200, 100, 800, 600), 1080.0, 1.0, &slX,
                                              &slY);
    localR = _appkit_window_logical_to_skylight_local_rect(NSMakeSize(800, 600), 1.0);
    check_cond(approx(slX, 200.0) && approx(slY, 380.0) && approx(localR.size.width, 800.0) &&
                   approx(localR.size.height, 600.0),
               "window_skylight_1920x1080_1x");

    _appkit_window_logical_to_skylight_origin(NSMakeRect(100, 80, 640, 480), 1600.0, 2.0, &slX,
                                              &slY);
    localR = _appkit_window_logical_to_skylight_local_rect(NSMakeSize(640, 480), 2.0);
    check_cond(approx(slX, 200.0) && approx(slY, 480.0) && approx(localR.size.width, 1280.0) &&
                   approx(localR.size.height, 960.0),
               "window_skylight_2560x1600_2x");

    localR = _appkit_window_logical_to_skylight_local_rect(NSMakeSize(100.5, 50.25), 2.0);
    check_cond(approx(localR.size.width, 201.0) && approx(localR.size.height, 101.0),
               "window_skylight_fractional_ceil_2x");

    localR = _appkit_window_logical_to_skylight_local_rect(NSMakeSize(0.0, 0.0), 2.0);
    check_cond(approx(localR.size.width, 1.0) && approx(localR.size.height, 1.0),
               "window_skylight_zero_clamps_to_1x1");

    /* 3. HID physical -> AppKit logical screen & window coordinate parity */
    NSPoint s1 = NSZeroPoint, s2 = NSZeroPoint, s1080 = NSZeroPoint;
    NSPoint w1 = NSZeroPoint, w2 = NSZeroPoint, w1080 = NSZeroPoint;

    _appkit_hid_physical_to_logical_screen_point(420.0, 300.0, 800.0, 1.0, &s1);
    _appkit_hid_physical_to_logical_screen_point(840.0, 600.0, 1600.0, 2.0, &s2);
    check_cond(approx(s1.x, 420.0) && approx(s1.y, 500.0) && approx(s2.x, 420.0) &&
                   approx(s2.y, 500.0),
               "hid_screen_point_1x_2x_parity");

    _appkit_hid_physical_to_logical_screen_point(500.0, 480.0, 1080.0, 1.0, &s1080);
    check_cond(approx(s1080.x, 500.0) && approx(s1080.y, 600.0), "hid_screen_point_1920x1080_1x");

    _appkit_hid_physical_to_logical_window_point(420.0, 300.0, 100.0, 240.0, 480.0, 1.0, &w1);
    _appkit_hid_physical_to_logical_window_point(840.0, 600.0, 200.0, 480.0, 960.0, 2.0, &w2);
    check_cond(approx(w1.x, 320.0) && approx(w1.y, 420.0) && approx(w2.x, 320.0) &&
                   approx(w2.y, 420.0),
               "hid_window_point_1x_2x_parity");

    _appkit_hid_physical_to_logical_window_point(500.0, 480.0, 200.0, 380.0, 600.0, 1.0, &w1080);
    check_cond(approx(w1080.x, 300.0) && approx(w1080.y, 500.0), "hid_window_point_1920x1080_1x");

    /* CSD Close button hit-test parity at 1x vs 2x */
    NSPoint csd1 = NSZeroPoint, csd2 = NSZeroPoint;
    _appkit_hid_physical_to_logical_window_point(114.0, 254.0, 100.0, 240.0, 480.0, 1.0, &csd1);
    _appkit_hid_physical_to_logical_window_point(228.0, 508.0, 200.0, 480.0, 960.0, 2.0, &csd2);
    check_cond(approx(csd1.x, 14.0) && approx(csd1.y, 466.0) && approx(csd2.x, 14.0) &&
                   approx(csd2.y, 466.0),
               "hid_csd_close_button_1x_2x_parity");

    /* 4. Live NSScreen / NSWindow backingScaleFactor & CGContext backing size */
    NSScreen *scr1x = [[[NSScreen alloc] initWithFrame:NSMakeRect(0, 0, 1280, 800)
                                          visibleFrame:NSMakeRect(0, 0, 1280, 776)] autorelease];
    [scr1x _setBackingScaleFactor:1.0];

    NSWindow *win1x = [[[NSWindow alloc] initWithContentRect:NSMakeRect(40, 40, 320, 200)
                                                   styleMask:NSBorderlessWindowMask
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO
                                                      screen:scr1x] autorelease];
    [win1x _setBackingScaleFactor:1.0];
    CGContextRef ctx1x = [win1x cgContext];
    size_t bw1x = (ctx1x != NULL) ? CGBitmapContextGetWidth(ctx1x) : 0;
    size_t bh1x = (ctx1x != NULL) ? CGBitmapContextGetHeight(ctx1x) : 0;
    NSRect br1x = [win1x convertRectToBacking:NSMakeRect(0, 0, 320, 200)];
    check_cond(approx([win1x backingScaleFactor], 1.0) && bw1x == 320 && bh1x == 200 &&
                   approx(br1x.size.width, 320.0) && approx(br1x.size.height, 200.0),
               "live_nswindow_backing_store_1x");

    NSScreen *scr2x = [[[NSScreen alloc] initWithFrame:NSMakeRect(0, 0, 1280, 800)
                                          visibleFrame:NSMakeRect(0, 0, 1280, 776)] autorelease];
    [scr2x _setBackingScaleFactor:2.0];

    NSWindow *win2x = [[[NSWindow alloc] initWithContentRect:NSMakeRect(40, 40, 320, 200)
                                                   styleMask:NSBorderlessWindowMask
                                                     backing:NSBackingStoreBuffered
                                                       defer:NO
                                                      screen:scr2x] autorelease];
    [win2x _setBackingScaleFactor:2.0];
    CGContextRef ctx2x = [win2x cgContext];
    size_t bw2x = (ctx2x != NULL) ? CGBitmapContextGetWidth(ctx2x) : 0;
    size_t bh2x = (ctx2x != NULL) ? CGBitmapContextGetHeight(ctx2x) : 0;
    NSRect br2x = [win2x convertRectToBacking:NSMakeRect(0, 0, 320, 200)];
    check_cond(approx([win2x backingScaleFactor], 2.0) && bw2x == 640 && bh2x == 400 &&
                   approx(br2x.size.width, 640.0) && approx(br2x.size.height, 400.0),
               "live_nswindow_backing_store_2x");

    /* 5. P1-LIVE-19 Alacritty OpenGL blit rect preservation at 1x and 2x */
    int bx = 0, by = 0, bw = 0, bh = 0;
    BOOL ok1 =
        _appkit_gl_compute_blit_rect(640, 480, 640, NSTitledWindowMask, 1.0, &bx, &by, &bw, &bh);
    int bx2 = 0, by2 = 0, bw2 = 0, bh2 = 0;
    BOOL ok2 = _appkit_gl_compute_blit_rect(1280, 960, 1280, NSTitledWindowMask, 2.0, &bx2, &by2,
                                            &bw2, &bh2);
    check_cond(ok1 && ok2 && bw == 640 - bx && bh > 400 && bw2 == 1280 - bx2 && bh2 == bh * 2 &&
                   by2 == by * 2,
               "p1_live19_gl_blit_rect_preserved");

    printf("PROBE_DONE FAILS=%d\n", g_fails);
    [pool drain];
    return (g_fails == 0) ? 0 : 1;
}
