/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Pixel and surface-reclaim tests for AppKit window double buffering (#447 PR 1):
 *   1. Hidden window draws A then B, then shows and draws C -> A must not show stale pixels.
 *   2. scrollRect:by: followed by displaying the newly exposed strip in the same flush ->
 *      both the scrolled pixels and the exposed strip must appear.
 *   3. Direct lockFocus..unlockFocus drawing combined with a small displayRectIgnoringOpacity:
 *      in the same flush -> both regions must appear.
 *   4. Back IOSurface is reclaimed on orderOut:, miniaturize:, and ~2s idle without drawing,
 *      and resumes cleanly without stale pixels when drawing restarts.
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <IOSurface/IOSurface.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern kern_return_t IOSurfaceGetKernelStats(uint64_t *outLiveSurfaces,
                                             uint64_t *outCreated,
                                             uint64_t *outDestroyed);

static int g_fails = 0;

static void check_result(const char *name, int ok, const char *detail) {
    fprintf(stderr, "CHECK %s: %s %s\n", name, ok ? "PASS" : "FAIL", detail ? detail : "");
    fflush(stderr);
    if (!ok)
        g_fails++;
}

static void pump_runloop(double sec) {
    NSDate *until = [NSDate dateWithTimeIntervalSinceNow:sec];
    while ([until timeIntervalSinceNow] > 0) {
        NSEvent *ev = [NSApp nextEventMatchingMask:NSAnyEventMask
                                         untilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev)
            [NSApp sendEvent:ev];
    }
}

static IOSurfaceRef window_front_surface(NSWindow *win) {
    Ivar iv = class_getInstanceVariable([NSWindow class], "_ioSurface");
    if (!iv)
        return NULL;
    return *(IOSurfaceRef *)((uint8_t *)(__bridge void *)win + ivar_getOffset(iv));
}

/* Sample pixel from active front IOSurface at Cocoa bottom-left logical coords (lx, ly). */
static int sample_window_rgb(NSWindow *win, CGFloat lx, CGFloat ly,
                             uint8_t *outR, uint8_t *outG, uint8_t *outB) {
    IOSurfaceRef surf = window_front_surface(win);
    if (!surf)
        return 0;
    if (IOSurfaceLock(surf, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return 0;
    size_t w = IOSurfaceGetWidth(surf);
    size_t h = IOSurfaceGetHeight(surf);
    size_t bpr = IOSurfaceGetBytesPerRow(surf);
    const uint8_t *base = (const uint8_t *)IOSurfaceGetBaseAddress(surf);
    double scale = (double)[win backingScaleFactor];
    if (scale < 1.0)
        scale = 1.0;
    CGFloat winH = [win frame].size.height;
    int px = (int)(lx * scale);
    int py = (int)((winH - ly) * scale);
    int ok = 0;
    if (base && px >= 0 && py >= 0 && (size_t)px < w && (size_t)py < h) {
        /* BGRA byte order in IOSurface */
        const uint8_t *p = base + (size_t)py * bpr + (size_t)px * 4u;
        *outB = p[0];
        *outG = p[1];
        *outR = p[2];
        ok = 1;
    }
    IOSurfaceUnlock(surf, kIOSurfaceLockReadOnly, NULL);
    return ok;
}

static int rgb_near(uint8_t r, uint8_t g, uint8_t b, int er, int eg, int eb) {
    return abs((int)r - er) <= 20 && abs((int)g - eg) <= 20 && abs((int)b - eb) <= 20;
}

@interface PatternView : NSView
@property (nonatomic, assign) int mode;
@property (nonatomic, assign) CGFloat fillR;
@property (nonatomic, assign) CGFloat fillG;
@property (nonatomic, assign) CGFloat fillB;
@end

@implementation PatternView
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)dirtyRect {
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    if (!ctx)
        return;
    if (self.mode == 0) {
        CGContextSetRGBFillColor(ctx, self.fillR, self.fillG, self.fillB, 1.0);
        CGContextFillRect(ctx, NSRectToCGRect(dirtyRect));
    } else if (self.mode == 1) {
        /* Top half red, bottom half gray */
        NSRect b = [self bounds];
        CGContextSetRGBFillColor(ctx, 128.0 / 255.0, 128.0 / 255.0, 128.0 / 255.0, 1.0);
        CGContextFillRect(ctx, CGRectMake(0, 0, b.size.width, b.size.height * 0.5));
        CGContextSetRGBFillColor(ctx, 220.0 / 255.0, 30.0 / 255.0, 30.0 / 255.0, 1.0);
        CGContextFillRect(ctx, CGRectMake(0, b.size.height * 0.5, b.size.width, b.size.height * 0.5));
    }
}
@end

static NSWindow *make_test_window(NSRect frame, PatternView **outView) {
    NSWindow *win = [[NSWindow alloc] initWithContentRect:frame
                                                styleMask:NSWindowStyleMaskBorderless
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setOpaque:YES];
    PatternView *v = [[PatternView alloc] initWithFrame:NSMakeRect(0, 0, frame.size.width, frame.size.height)];
    v.mode = 0;
    v.fillR = 128.0 / 255.0;
    v.fillG = 128.0 / 255.0;
    v.fillB = 128.0 / 255.0;
    [win setContentView:v];
    [win orderFront:nil];
    /* Flush twice so front and back surfaces are both allocated and synced to gray. */
    [v displayRectIgnoringOpacity:[v bounds]];
    [v displayRectIgnoringOpacity:[v bounds]];
    pump_runloop(0.05);
    if (outView)
        *outView = v;
    return win;
}

static void test_hidden_window_stale_pixels(void) {
    PatternView *v = nil;
    NSWindow *win = make_test_window(NSMakeRect(120, 120, 300, 200), &v);

    /* Hide window, draw region A (red) then region B (green) while hidden. */
    [win orderOut:nil];
    pump_runloop(0.05);

    v.fillR = 220.0 / 255.0; v.fillG = 30.0 / 255.0; v.fillB = 30.0 / 255.0;
    [v displayRectIgnoringOpacity:NSMakeRect(0, 0, 100, 200)];

    v.fillR = 30.0 / 255.0; v.fillG = 200.0 / 255.0; v.fillB = 40.0 / 255.0;
    [v displayRectIgnoringOpacity:NSMakeRect(100, 0, 100, 200)];

    /* Show window and draw region C (blue) -> triggers swap to back surface. */
    [win orderFront:nil];
    pump_runloop(0.05);

    v.fillR = 30.0 / 255.0; v.fillG = 60.0 / 255.0; v.fillB = 220.0 / 255.0;
    [v displayRectIgnoringOpacity:NSMakeRect(200, 0, 100, 200)];
    pump_runloop(0.05);

    uint8_t ar = 0, ag = 0, ab = 0, br = 0, bg = 0, bb = 0, cr = 0, cg = 0, cb = 0;
    int okA = sample_window_rgb(win, 50, 100, &ar, &ag, &ab) && rgb_near(ar, ag, ab, 220, 30, 30);
    int okB = sample_window_rgb(win, 150, 100, &br, &bg, &bb) && rgb_near(br, bg, bb, 30, 200, 40);
    int okC = sample_window_rgb(win, 250, 100, &cr, &cg, &cb) && rgb_near(cr, cg, cb, 30, 60, 220);

    char msg[192];
    snprintf(msg, sizeof(msg), "A=(%u,%u,%u) B=(%u,%u,%u) C=(%u,%u,%u)",
             ar, ag, ab, br, bg, bb, cr, cg, cb);
    check_result("hidden_draw_a_b_show_c", okA && okB && okC, msg);

    [win close];
    pump_runloop(0.05);
}

static void test_scroll_rect_and_exposed_strip(void) {
    PatternView *v = nil;
    NSWindow *win = make_test_window(NSMakeRect(160, 160, 300, 200), &v);

    /* Initial image: top half (y=100..200) red, bottom half (y=0..100) gray. */
    v.mode = 1;
    [v displayRectIgnoringOpacity:[v bounds]];
    [v displayRectIgnoringOpacity:[v bounds]];
    /* Narrow prevDirtyPx to top half so the bottom half is only copied if
     * scrollRect:by: reports its scrolled pixels. */
    [v displayRectIgnoringOpacity:NSMakeRect(0, 100, 300, 100)];
    pump_runloop(0.05);

    /* In the same flush: scroll top red half down to bottom, then paint exposed top strip blue. */
    [win disableFlushWindow];
    [v scrollRect:NSMakeRect(0, 100, 300, 100) by:NSMakeSize(0, -100)];
    v.mode = 0;
    v.fillR = 30.0 / 255.0; v.fillG = 60.0 / 255.0; v.fillB = 220.0 / 255.0;
    [v displayRectIgnoringOpacity:NSMakeRect(0, 100, 300, 100)];
    [win enableFlushWindow];
    [win flushWindow];
    pump_runloop(0.05);

    uint8_t tr = 0, tg = 0, tb = 0, br = 0, bg = 0, bb = 0;
    int okTop = sample_window_rgb(win, 150, 150, &tr, &tg, &tb) && rgb_near(tr, tg, tb, 30, 60, 220);
    int okBot = sample_window_rgb(win, 150, 50, &br, &bg, &bb) && rgb_near(br, bg, bb, 220, 30, 30);

    char msg[160];
    snprintf(msg, sizeof(msg), "top=(%u,%u,%u) bot=(%u,%u,%u)", tr, tg, tb, br, bg, bb);
    check_result("scroll_rect_and_exposed_strip", okTop && okBot, msg);

    [win close];
    pump_runloop(0.05);
}

static void test_lockfocus_and_small_display(void) {
    PatternView *v = nil;
    NSWindow *win = make_test_window(NSMakeRect(200, 200, 300, 200), &v);

    /* Narrow prevDirtyPx to the right strip so a subsequent flush does not
     * accidentally copy the left half via the previous full-window dirty rect. */
    [v displayRectIgnoringOpacity:NSMakeRect(240, 0, 60, 200)];
    pump_runloop(0.02);

    /* In the same flush: direct lockFocus..unlockFocus green on left half,
     * plus displayRectIgnoringOpacity yellow on right strip. */
    [win disableFlushWindow];
    [v lockFocus];
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    CGContextSetRGBFillColor(ctx, 30.0 / 255.0, 200.0 / 255.0, 40.0 / 255.0, 1.0);
    CGContextFillRect(ctx, CGRectMake(0, 0, 150, 200));
    [v unlockFocus];

    v.mode = 0;
    v.fillR = 230.0 / 255.0; v.fillG = 220.0 / 255.0; v.fillB = 30.0 / 255.0;
    [v displayRectIgnoringOpacity:NSMakeRect(240, 0, 60, 200)];
    [win enableFlushWindow];
    [win flushWindow];
    pump_runloop(0.05);

    uint8_t lr = 0, lg = 0, lb = 0, rr = 0, rg = 0, rb = 0;
    int okL = sample_window_rgb(win, 75, 100, &lr, &lg, &lb) && rgb_near(lr, lg, lb, 30, 200, 40);
    int okR = sample_window_rgb(win, 270, 100, &rr, &rg, &rb) && rgb_near(rr, rg, rb, 230, 220, 30);

    char msg[160];
    snprintf(msg, sizeof(msg), "left=(%u,%u,%u) right=(%u,%u,%u)", lr, lg, lb, rr, rg, rb);
    check_result("lockfocus_and_small_display", okL && okR, msg);

    [win close];
    pump_runloop(0.05);
}

static void test_back_surface_reclaim(void) {
    uint64_t live0 = 0, cr = 0, ds = 0;
    pump_runloop(0.2);
    IOSurfaceGetKernelStats(&live0, &cr, &ds);

    PatternView *v = nil;
    NSWindow *win = make_test_window(NSMakeRect(240, 240, 400, 300), &v);
    uint64_t liveActive = 0;
    IOSurfaceGetKernelStats(&liveActive, &cr, &ds);
    int64_t dActive = (int64_t)liveActive - (int64_t)live0;

    /* 1. Hide releases back surface. */
    [win orderOut:nil];
    pump_runloop(0.2);
    uint64_t liveHidden = 0;
    IOSurfaceGetKernelStats(&liveHidden, &cr, &ds);
    int64_t dHidden = (int64_t)liveHidden - (int64_t)live0;

    /* 2. Show + draw re-allocates back surface; minimize releases it. */
    [win orderFront:nil];
    v.fillR = 220.0 / 255.0; v.fillG = 30.0 / 255.0; v.fillB = 30.0 / 255.0;
    [v displayRectIgnoringOpacity:[v bounds]];
    pump_runloop(0.05);
    uint64_t liveShown = 0;
    IOSurfaceGetKernelStats(&liveShown, &cr, &ds);
    int64_t dShown = (int64_t)liveShown - (int64_t)live0;

    [win miniaturize:nil];
    pump_runloop(0.2);
    uint64_t liveMin = 0;
    IOSurfaceGetKernelStats(&liveMin, &cr, &ds);
    int64_t dMin = (int64_t)liveMin - (int64_t)live0;

    /* 3. Deminiaturize + draw -> wait ~2.6s idle -> back surface reclaimed. */
    [win deminiaturize:nil];
    [win orderFront:nil];
    v.fillR = 30.0 / 255.0; v.fillG = 200.0 / 255.0; v.fillB = 40.0 / 255.0;
    [v displayRectIgnoringOpacity:[v bounds]];
    pump_runloop(0.05);
    uint64_t livePreIdle = 0;
    IOSurfaceGetKernelStats(&livePreIdle, &cr, &ds);
    int64_t dPreIdle = (int64_t)livePreIdle - (int64_t)live0;

    pump_runloop(2.7);
    uint64_t liveIdle = 0;
    IOSurfaceGetKernelStats(&liveIdle, &cr, &ds);
    int64_t dIdle = (int64_t)liveIdle - (int64_t)live0;

    /* 4. Draw small rect after idle reclaim -> full previous green content preserved. */
    v.fillR = 30.0 / 255.0; v.fillG = 60.0 / 255.0; v.fillB = 220.0 / 255.0;
    [v displayRectIgnoringOpacity:NSMakeRect(300, 0, 100, 300)];
    pump_runloop(0.05);
    uint8_t lr = 0, lg = 0, lb = 0, rr = 0, rg = 0, rb = 0;
    int okPix = sample_window_rgb(win, 50, 150, &lr, &lg, &lb) && rgb_near(lr, lg, lb, 30, 200, 40) &&
                sample_window_rgb(win, 350, 150, &rr, &rg, &rb) && rgb_near(rr, rg, rb, 30, 60, 220);

    char msg[224];
    snprintf(msg, sizeof(msg),
             "dActive=%lld dHidden=%lld dShown=%lld dMin=%lld dPreIdle=%lld dIdle=%lld pixL=(%u,%u,%u) pixR=(%u,%u,%u)",
             (long long)dActive, (long long)dHidden, (long long)dShown,
             (long long)dMin, (long long)dPreIdle, (long long)dIdle,
             lr, lg, lb, rr, rg, rb);
    int ok = (dActive == 2 && dHidden == 1 && dShown == 2 && dMin == 1 &&
              dPreIdle == 2 && dIdle == 1 && okPix);
    check_result("back_surface_reclaim_hide_min_idle", ok, msg);

    [win close];
    pump_runloop(0.1);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp finishLaunching];
        test_hidden_window_stale_pixels();
        test_scroll_rect_and_exposed_strip();
        test_lockfocus_and_small_display();
        test_back_surface_reclaim();
        fprintf(stderr, "DBUF_PIXEL_TEST_SUMMARY FAILS=%d\n", g_fails);
        fflush(stderr);
    }
    return g_fails ? 1 : 0;
}
