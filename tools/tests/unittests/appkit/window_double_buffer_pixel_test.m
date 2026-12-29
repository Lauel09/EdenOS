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
 *   5. A view partly covered by its NSClipView scrolls a rect larger than visibleRect ->
 *      the visible part scrolls and the neighbouring sibling view's pixels stay untouched
 *      (and scrolling away from the neighbour does not copy the neighbour's pixels in).
 *   6. NSCopyBits respects both rectangular and non-rectangular CGContext clips.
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

static IOSurfaceRef window_back_surface(NSWindow *win) {
    SEL sel = NSSelectorFromString(@"_doubleBufferState");
    if (![win respondsToSelector:sel])
        return NULL;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Warc-performSelector-leaks"
    id st = [win performSelector:sel];
#pragma clang diagnostic pop
    if (!st)
        return NULL;
    Ivar iv = class_getInstanceVariable([st class], "backSurface");
    if (!iv)
        return NULL;
    return *(IOSurfaceRef *)((uint8_t *)(__bridge void *)st + ivar_getOffset(iv));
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
    } else if (self.mode == 2) {
        /* Top half blue, bottom half green */
        NSRect b = [self bounds];
        CGContextSetRGBFillColor(ctx, 30.0 / 255.0, 200.0 / 255.0, 40.0 / 255.0, 1.0);
        CGContextFillRect(ctx, CGRectMake(0, 0, b.size.width, b.size.height * 0.5));
        CGContextSetRGBFillColor(ctx, 30.0 / 255.0, 60.0 / 255.0, 220.0 / 255.0, 1.0);
        CGContextFillRect(ctx, CGRectMake(0, b.size.height * 0.5, b.size.width, b.size.height * 0.5));
    } else if (self.mode == 3) {
        /* Top half red, bottom half green */
        NSRect b = [self bounds];
        CGContextSetRGBFillColor(ctx, 30.0 / 255.0, 200.0 / 255.0, 40.0 / 255.0, 1.0);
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
    uint64_t live = 0, cr = 0, ds0 = 0, ds1 = 0, ds2 = 0, ds3 = 0, ds4 = 0, ds5 = 0;
    pump_runloop(0.2);

    PatternView *v = nil;
    NSWindow *win = make_test_window(NSMakeRect(240, 240, 400, 300), &v);
    int hasActive = (window_front_surface(win) != NULL && window_back_surface(win) != NULL);
    IOSurfaceGetKernelStats(&live, &cr, &ds0);

    /* 1. Hide releases back surface. */
    [win orderOut:nil];
    pump_runloop(0.2);
    int hidReleased = (window_front_surface(win) != NULL && window_back_surface(win) == NULL);
    IOSurfaceGetKernelStats(&live, &cr, &ds1);
    int hidDestroyed = (ds1 > ds0);

    /* 2. Show + draw re-allocates back surface; minimize releases it. */
    [win orderFront:nil];
    v.fillR = 220.0 / 255.0; v.fillG = 30.0 / 255.0; v.fillB = 30.0 / 255.0;
    [v displayRectIgnoringOpacity:[v bounds]];
    pump_runloop(0.05);
    int hasShown = (window_front_surface(win) != NULL && window_back_surface(win) != NULL);
    IOSurfaceGetKernelStats(&live, &cr, &ds2);

    [win miniaturize:nil];
    pump_runloop(0.2);
    int minReleased = (window_front_surface(win) != NULL && window_back_surface(win) == NULL);
    IOSurfaceGetKernelStats(&live, &cr, &ds3);
    int minDestroyed = (ds3 > ds2);

    /* 3. Deminiaturize + draw -> wait ~2.7s idle -> back surface reclaimed. */
    [win deminiaturize:nil];
    [win orderFront:nil];
    v.fillR = 30.0 / 255.0; v.fillG = 200.0 / 255.0; v.fillB = 40.0 / 255.0;
    [v displayRectIgnoringOpacity:[v bounds]];
    pump_runloop(0.05);
    int hasPreIdle = (window_front_surface(win) != NULL && window_back_surface(win) != NULL);
    IOSurfaceGetKernelStats(&live, &cr, &ds4);

    pump_runloop(2.7);
    int idleReleased = (window_front_surface(win) != NULL && window_back_surface(win) == NULL);
    IOSurfaceGetKernelStats(&live, &cr, &ds5);
    int idleDestroyed = (ds5 > ds4);

    /* 4. Draw small rect after idle reclaim -> full previous green content preserved. */
    v.fillR = 30.0 / 255.0; v.fillG = 60.0 / 255.0; v.fillB = 220.0 / 255.0;
    [v displayRectIgnoringOpacity:NSMakeRect(300, 0, 100, 300)];
    pump_runloop(0.05);
    uint8_t lr = 0, lg = 0, lb = 0, rr = 0, rg = 0, rb = 0;
    int okPix = sample_window_rgb(win, 50, 150, &lr, &lg, &lb) && rgb_near(lr, lg, lb, 30, 200, 40) &&
                sample_window_rgb(win, 350, 150, &rr, &rg, &rb) && rgb_near(rr, rg, rb, 30, 60, 220);

    char msg[256];
    snprintf(msg, sizeof(msg),
             "active=%d hid=%d(ds+%llu) shown=%d min=%d(ds+%llu) preIdle=%d idle=%d(ds+%llu) pixL=(%u,%u,%u) pixR=(%u,%u,%u)",
             hasActive, hidReleased, (unsigned long long)(ds1 - ds0),
             hasShown, minReleased, (unsigned long long)(ds3 - ds2),
             hasPreIdle, idleReleased, (unsigned long long)(ds5 - ds4),
             lr, lg, lb, rr, rg, rb);
    int ok = (hasActive && hidReleased && hidDestroyed && hasShown &&
              minReleased && minDestroyed && hasPreIdle && idleReleased && idleDestroyed && okPix);
    check_result("back_surface_reclaim_hide_min_idle", ok, msg);

    [win close];
    pump_runloop(0.1);
}

static void test_scroll_rect_clip_view_and_neighbour(void) {
    NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(220, 220, 300, 200)
                                                styleMask:NSWindowStyleMaskBorderless
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setOpaque:YES];

    PatternView *root = [[PatternView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
    root.mode = 0;
    root.fillR = 128.0 / 255.0; root.fillG = 128.0 / 255.0; root.fillB = 128.0 / 255.0;
    [win setContentView:root];

    /* Left half: clip view (150x200) partly covering a wider document view (260x200). */
    NSClipView *clip = [[NSClipView alloc] initWithFrame:NSMakeRect(0, 0, 150, 200)];
    PatternView *doc = [[PatternView alloc] initWithFrame:NSMakeRect(0, 0, 260, 200)];
    doc.mode = 1; /* top red, bottom gray */
    [clip setDocumentView:doc];
    [root addSubview:clip];

    /* Right half: neighbouring sibling view painted solid green. */
    PatternView *neighbour = [[PatternView alloc] initWithFrame:NSMakeRect(150, 0, 150, 200)];
    neighbour.mode = 0;
    neighbour.fillR = 30.0 / 255.0; neighbour.fillG = 200.0 / 255.0; neighbour.fillB = 40.0 / 255.0;
    [root addSubview:neighbour];

    [win orderFront:nil];
    [root displayRectIgnoringOpacity:[root bounds]];
    [root displayRectIgnoringOpacity:[root bounds]];
    pump_runloop(0.05);

    NSRect vis = [doc visibleRect];
    int visOk = (vis.size.width <= 150.5 && vis.size.width >= 149.5 &&
                 vis.size.height <= 200.5 && vis.size.height >= 199.5);

    /* Scroll a rect larger than visibleRect right+down toward the green neighbour. */
    [doc scrollRect:NSMakeRect(0, 100, 260, 100) by:NSMakeSize(40, -100)];
    [win flushWindow];
    pump_runloop(0.05);

    uint8_t sr = 0, sg = 0, sb = 0, n1r = 0, n1g = 0, n1b = 0, n2r = 0, n2g = 0, n2b = 0;
    int okScrolled = sample_window_rgb(win, 90, 50, &sr, &sg, &sb) && rgb_near(sr, sg, sb, 220, 30, 30);
    int okNeighBot = sample_window_rgb(win, 170, 50, &n1r, &n1g, &n1b) && rgb_near(n1r, n1g, n1b, 30, 200, 40);
    int okNeighTop = sample_window_rgb(win, 170, 150, &n2r, &n2g, &n2b) && rgb_near(n2r, n2g, n2b, 30, 200, 40);

    /* Reset, then scroll left so an unclipped source would drag green from neighbour into doc. */
    [root displayRectIgnoringOpacity:[root bounds]];
    [root displayRectIgnoringOpacity:[root bounds]];
    pump_runloop(0.05);

    [doc scrollRect:NSMakeRect(0, 100, 260, 100) by:NSMakeSize(-40, 0)];
    [win flushWindow];
    pump_runloop(0.05);

    uint8_t lr = 0, lg = 0, lb = 0, n3r = 0, n3g = 0, n3b = 0;
    int okNoPullIn = sample_window_rgb(win, 130, 150, &lr, &lg, &lb) && rgb_near(lr, lg, lb, 220, 30, 30);
    int okNeighKeep = sample_window_rgb(win, 170, 150, &n3r, &n3g, &n3b) && rgb_near(n3r, n3g, n3b, 30, 200, 40);

    char msg[256];
    snprintf(msg, sizeof(msg),
             "vis=%.0fx%.0f scrolled=(%u,%u,%u) neighBot=(%u,%u,%u) neighTop=(%u,%u,%u) leftNoPull=(%u,%u,%u) neighKeep=(%u,%u,%u)",
             vis.size.width, vis.size.height, sr, sg, sb, n1r, n1g, n1b, n2r, n2g, n2b,
             lr, lg, lb, n3r, n3g, n3b);
    check_result("scroll_rect_clip_view_and_neighbour",
                 visOk && okScrolled && okNeighBot && okNeighTop && okNoPullIn && okNeighKeep,
                 msg);

    [win close];
    pump_runloop(0.05);
}

static void test_nscopybits_respects_clip(void) {
    PatternView *v = nil;
    NSWindow *win = make_test_window(NSMakeRect(260, 260, 300, 200), &v);

    /* Part A: Rectangular CGContextClipToRect. Top half red, bottom half green. */
    v.mode = 3;
    [v displayRectIgnoringOpacity:[v bounds]];
    [v displayRectIgnoringOpacity:[v bounds]];
    pump_runloop(0.05);

    [v lockFocus];
    CGContextRef ctx = [[NSGraphicsContext currentContext] CGContext];
    CGContextClipToRect(ctx, CGRectMake(50, 20, 100, 60));
    NSCopyBits([v gState], NSMakeRect(0, 100, 300, 100), NSMakePoint(0, 0));
    [v unlockFocus];
    [win flushWindow];
    pump_runloop(0.05);

    uint8_t ir = 0, ig = 0, ib = 0, olr = 0, olg = 0, olb = 0, orr = 0, org = 0, orb = 0;
    int okIn = sample_window_rgb(win, 100, 50, &ir, &ig, &ib) && rgb_near(ir, ig, ib, 220, 30, 30);
    int okOutL = sample_window_rgb(win, 20, 50, &olr, &olg, &olb) && rgb_near(olr, olg, olb, 30, 200, 40);
    int okOutR = sample_window_rgb(win, 200, 50, &orr, &org, &orb) && rgb_near(orr, org, orb, 30, 200, 40);

    /* Part B: Non-rectangular ellipse clip (exercises Tier-1 RLE O2ClipMask).
     * Top half blue, bottom half green. */
    v.mode = 2;
    [v displayRectIgnoringOpacity:[v bounds]];
    [v displayRectIgnoringOpacity:[v bounds]];
    pump_runloop(0.05);

    [v lockFocus];
    ctx = [[NSGraphicsContext currentContext] CGContext];
    CGContextAddEllipseInRect(ctx, CGRectMake(100, 20, 100, 80));
    CGContextClip(ctx);
    NSCopyBits([v gState], NSMakeRect(0, 100, 300, 100), NSMakePoint(0, 0));
    [v unlockFocus];
    [win flushWindow];
    pump_runloop(0.05);

    uint8_t ecr = 0, ecg = 0, ecb = 0, ebr = 0, ebg = 0, ebb = 0;
    int okEllCenter = sample_window_rgb(win, 150, 60, &ecr, &ecg, &ecb) && rgb_near(ecr, ecg, ecb, 30, 60, 220);
    int okEllCorner = sample_window_rgb(win, 104, 24, &ebr, &ebg, &ebb) && rgb_near(ebr, ebg, ebb, 30, 200, 40);

    char msg[256];
    snprintf(msg, sizeof(msg),
             "rectIn=(%u,%u,%u) rectOutL=(%u,%u,%u) rectOutR=(%u,%u,%u) ellCenter=(%u,%u,%u) ellCorner=(%u,%u,%u)",
             ir, ig, ib, olr, olg, olb, orr, org, orb, ecr, ecg, ecb, ebr, ebg, ebb);
    check_result("nscopybits_respects_clip",
                 okIn && okOutL && okOutR && okEllCenter && okEllCorner,
                 msg);

    [win close];
    pump_runloop(0.05);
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
        test_scroll_rect_clip_view_and_neighbour();
        test_nscopybits_respects_clip();
        fprintf(stderr, "DBUF_PIXEL_TEST_SUMMARY FAILS=%d\n", g_fails);
        fflush(stderr);
    }
    return g_fails ? 1 : 0;
}
