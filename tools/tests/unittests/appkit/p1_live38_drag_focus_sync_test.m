/* SPDX-License-Identifier: MPL-2.0
 * Regression & unit test for P1-LIVE-38 (NSWindow post-drag SkyLight frame sync,
 * zero snap-back & accurate hitboxes at 1x and 2x HiDPI) and P2-LIVE-10
 * (cross-process focus resign / restore with subview repaint).
 */

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <SkyLight/SkyLight.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

extern void _appkit_window_logical_to_skylight_origin(NSRect logicalFrame, double physScreenH,
                                                      double backingScale, float *outSlX,
                                                      float *outSlY);
extern void _appkit_skylight_origin_to_logical_origin(double slX, double slY, NSSize logicalSize,
                                                      double physScreenH, double backingScale,
                                                      NSPoint *outOrigin);
extern void _appkit_hid_physical_to_logical_window_point(double physX, double physY,
                                                         double physWinX, double physWinY,
                                                         double physWinH, double backingScale,
                                                         NSPoint *outWinPt);
extern void _appkit_reconcile_external_focus(uint32_t focusedWid, BOOL (^ownsWid)(uint32_t wid),
                                             uint32_t currentKeyWid, uint32_t currentMainWid,
                                             BOOL *outShouldResign, uint32_t *outShouldFocusWid);

@interface NSWindow (P1Live38Private)
- (BOOL)_syncOriginFromSkyLightX:(double)slX
                               y:(double)slY
                    screenHeight:(double)physScreenH
                    backingScale:(double)scale;
- (BOOL)_syncFrameFromSkyLight;
- (CGFloat)_slsScreenHeight;
- (int)_slsConnection;
- (unsigned int)_slsWindowID;
@end

@interface NSApplication (P2Live10Private)
- (void)_reconcileSkyLightFocus:(uint32_t)focusedWid;
@end

static int g_fails = 0;

static int approx(double a, double b) {
    return fabs(a - b) < 1e-2;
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

@interface FocusSyncObserver : NSObject {
  @public
    int didMoveCount;
    int didResignKeyCount;
    int didResignMainCount;
    int didBecomeKeyCount;
    int didBecomeMainCount;
    int appWillResignCount;
    int appDidResignCount;
    int appWillBecomeCount;
    int appDidBecomeCount;
    BOOL keyWasNilDuringResign;
    BOOL mainWasNilDuringResign;
}
@end

@implementation FocusSyncObserver
- (void)onWindowDidMove:(NSNotification *)n {
    (void)n;
    didMoveCount++;
}
- (void)onWindowDidResignKey:(NSNotification *)n {
    (void)n;
    didResignKeyCount++;
    keyWasNilDuringResign = ([NSApp keyWindow] == nil);
}
- (void)onWindowDidResignMain:(NSNotification *)n {
    (void)n;
    didResignMainCount++;
    mainWasNilDuringResign = ([NSApp mainWindow] == nil);
}
- (void)onWindowDidBecomeKey:(NSNotification *)n {
    (void)n;
    didBecomeKeyCount++;
}
- (void)onWindowDidBecomeMain:(NSNotification *)n {
    (void)n;
    didBecomeMainCount++;
}
- (void)onAppWillResign:(NSNotification *)n {
    (void)n;
    appWillResignCount++;
}
- (void)onAppDidResign:(NSNotification *)n {
    (void)n;
    appDidResignCount++;
}
- (void)onAppWillBecome:(NSNotification *)n {
    (void)n;
    appWillBecomeCount++;
}
- (void)onAppDidBecome:(NSNotification *)n {
    (void)n;
    appDidBecomeCount++;
}
@end

@interface DirtyTrackView : NSView {
  @public
    int markedDirtyCount;
}
@end

@implementation DirtyTrackView
- (void)setNeedsDisplay:(BOOL)flag {
    if (flag)
        markedDirtyCount++;
    [super setNeedsDisplay:flag];
}
@end

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

    /* 1. Round-trip logical <-> SkyLight physical origin at 1x (1280x800@1x) */
    {
        NSRect f1 = NSMakeRect(140.0, 90.0, 640.0, 420.0);
        float slX = 0.0f, slY = 0.0f;
        _appkit_window_logical_to_skylight_origin(f1, 800.0, 1.0, &slX, &slY);
        NSPoint back = NSZeroPoint;
        _appkit_skylight_origin_to_logical_origin((double)slX, (double)slY, f1.size, 800.0, 1.0,
                                                  &back);
        check_cond(approx(back.x, 140.0) && approx(back.y, 90.0), "1x_roundtrip_origin");

        /* Drag +300,+80 in SkyLight physical coords at 1x */
        NSPoint dragged = NSZeroPoint;
        _appkit_skylight_origin_to_logical_origin((double)slX + 300.0, (double)slY + 80.0, f1.size,
                                                  800.0, 1.0, &dragged);
        check_cond(approx(dragged.x, 440.0) && approx(dragged.y, 10.0), "1x_drag_delta_origin");
    }

    /* 2. Round-trip & +300,+80 drag at 2x HiDPI (2560x1600@2x) */
    {
        NSRect f2 = NSMakeRect(316.0, 138.0, 960.0, 620.0);
        float slX = 0.0f, slY = 0.0f;
        _appkit_window_logical_to_skylight_origin(f2, 1600.0, 2.0, &slX, &slY);
        check_cond(approx(slX, 632.0) && approx(slY, 84.0), "2x_forward_origin");

        /* Dragged +300pt X (+600px), +80pt down (+160px) */
        double draggedSlX = (double)slX + 600.0;
        double draggedSlY = (double)slY + 160.0;
        NSPoint dragged = NSZeroPoint;
        _appkit_skylight_origin_to_logical_origin(draggedSlX, draggedSlY, f2.size, 1600.0, 2.0,
                                                  &dragged);
        check_cond(approx(dragged.x, 616.0) && approx(dragged.y, 58.0), "2x_drag_delta_origin");

        /* Pointer click 50pt right, 40pt down from dragged window top-left */
        NSPoint winPt = NSZeroPoint;
        _appkit_hid_physical_to_logical_window_point(draggedSlX + 100.0, draggedSlY + 80.0,
                                                     draggedSlX, draggedSlY, 620.0 * 2.0, 2.0,
                                                     &winPt);
        check_cond(approx(winPt.x, 50.0) && approx(winPt.y, 580.0), "2x_post_drag_hitbox_point");
    }

    /* 3. Pure decision matrix for _appkit_reconcile_external_focus */
    {
        BOOL (^owns42)(uint32_t) = ^BOOL(uint32_t wid) {
            return (wid == 42u);
        };
        BOOL resign = NO;
        uint32_t focus = 0;

        _appkit_reconcile_external_focus(99u, owns42, 42u, 42u, &resign, &focus);
        check_cond(resign == YES && focus == 0u, "reconcile_external_wid_resigns");

        _appkit_reconcile_external_focus(0u, owns42, 42u, 42u, &resign, &focus);
        check_cond(resign == YES && focus == 0u, "reconcile_zero_wid_resigns");

        _appkit_reconcile_external_focus(99u, owns42, 0u, 0u, &resign, &focus);
        check_cond(resign == NO && focus == 0u, "reconcile_already_resigned_idempotent");

        _appkit_reconcile_external_focus(42u, owns42, 0u, 0u, &resign, &focus);
        check_cond(resign == NO && focus == 42u, "reconcile_focus_returns_to_owned");

        _appkit_reconcile_external_focus(42u, owns42, 42u, 42u, &resign, &focus);
        check_cond(resign == NO && focus == 0u, "reconcile_already_focused_noop");
    }

    /* 4. Live NSWindow post-drag sync (zero snap-back) & P2-LIVE-10 focus resign/restore */
    [NSApplication sharedApplication];
    NSRect startRect = NSMakeRect(316.0, 138.0, 640.0, 420.0);
    NSWindow *win = [[NSWindow alloc]
        initWithContentRect:startRect
                  styleMask:(NSTitledWindowMask | NSClosableWindowMask | NSResizableWindowMask)
                    backing:NSBackingStoreBuffered
                      defer:NO];
    [win setTitle:@"DragFocusTest"];

    DirtyTrackView *sidebarChild =
        [[[DirtyTrackView alloc] initWithFrame:NSMakeRect(10.0, 10.0, 160.0, 200.0)] autorelease];
    [[win contentView] addSubview:sidebarChild];

    FocusSyncObserver *obs = [[[FocusSyncObserver alloc] init] autorelease];
    NSNotificationCenter *nc = [NSNotificationCenter defaultCenter];
    [nc addObserver:obs
           selector:@selector(onWindowDidMove:)
               name:NSWindowDidMoveNotification
             object:win];
    [nc addObserver:obs
           selector:@selector(onWindowDidResignKey:)
               name:NSWindowDidResignKeyNotification
             object:win];
    [nc addObserver:obs
           selector:@selector(onWindowDidResignMain:)
               name:NSWindowDidResignMainNotification
             object:win];
    [nc addObserver:obs
           selector:@selector(onWindowDidBecomeKey:)
               name:NSWindowDidBecomeKeyNotification
             object:win];
    [nc addObserver:obs
           selector:@selector(onWindowDidBecomeMain:)
               name:NSWindowDidBecomeMainNotification
             object:win];
    [nc addObserver:obs
           selector:@selector(onAppWillResign:)
               name:NSApplicationWillResignActiveNotification
             object:NSApp];
    [nc addObserver:obs
           selector:@selector(onAppDidResign:)
               name:NSApplicationDidResignActiveNotification
             object:NSApp];
    [nc addObserver:obs
           selector:@selector(onAppWillBecome:)
               name:NSApplicationWillBecomeActiveNotification
             object:NSApp];
    [nc addObserver:obs
           selector:@selector(onAppDidBecome:)
               name:NSApplicationDidBecomeActiveNotification
             object:NSApp];

    [win makeKeyAndOrderFront:nil];
    NSRect initialFrame = [win frame];
    int movesBeforeDrag = obs->didMoveCount;

    /* Simulate SkyLightServer dragging the window +300pt X, +80pt down.
     * When SkyLightServer is live, actually move the compositor window via
     * SLSMoveWindow so _syncFrameFromSkyLight queries real compositor bounds
     * and we verify zero snap-back in BOTH AppKit and SkyLightServer. */
    double liveScreenH = (double)[win _slsScreenHeight];
    double liveScale = (double)[win backingScaleFactor];
    if (liveScale < 1.0)
        liveScale = 1.0;
    float origSlX = 0.0f, origSlY = 0.0f;
    _appkit_window_logical_to_skylight_origin(initialFrame, liveScreenH, liveScale, &origSlX,
                                              &origSlY);
    double movedSlX = (double)origSlX + 300.0 * liveScale;
    double movedSlY = (double)origSlY + 80.0 * liveScale;

    CGSConnectionID cid = (CGSConnectionID)[win _slsConnection];
    CGSWindowID wid = (CGSWindowID)[win _slsWindowID];
    BOOL didSync = NO;
    if (cid != 0 && wid != 0) {
        CGPoint movedPt = CGPointMake((CGFloat)movedSlX, (CGFloat)movedSlY);
        SLSMoveWindow(cid, wid, &movedPt);
        didSync = [win _syncFrameFromSkyLight];
    } else {
        didSync = [win _syncOriginFromSkyLightX:movedSlX
                                              y:movedSlY
                                   screenHeight:liveScreenH
                                   backingScale:liveScale];
    }

    NSRect afterSyncFrame = [win frame];
    check_cond(didSync == YES, "sync_origin_reports_change");
    check_cond(approx(afterSyncFrame.origin.x, initialFrame.origin.x + 300.0) &&
                   approx(afterSyncFrame.origin.y, initialFrame.origin.y - 80.0),
               "sync_origin_updates_frame");
    check_cond(obs->didMoveCount == movesBeforeDrag + 1, "sync_origin_posts_did_move");

    /* Sub-0.5pt jitter should be ignored */
    BOOL jitterSync = [win _syncOriginFromSkyLightX:movedSlX + 0.2
                                                  y:movedSlY + 0.2
                                       screenHeight:liveScreenH
                                       backingScale:liveScale];
    check_cond(jitterSync == NO, "sync_origin_ignores_subpixel_jitter");

    /* Subsequent non-move operations must NOT snap _frame or SkyLight back */
    [win setTitle:@"DragFocusTest Updated"];
    [win setLevel:NSNormalWindowLevel];
    [win flushWindow];
    NSRect afterOpsFrame = [win frame];
    BOOL slNoSnapBack = YES;
    if (cid != 0 && wid != 0) {
        CGRect slBounds = CGRectZero;
        if (SLSGetWindowBounds(cid, wid, &slBounds) == kSLSErrorSuccess) {
            slNoSnapBack = approx((double)slBounds.origin.x, movedSlX) &&
                           approx((double)slBounds.origin.y, movedSlY);
        }
    }
    check_cond(approx(afterOpsFrame.origin.x, afterSyncFrame.origin.x) &&
                   approx(afterOpsFrame.origin.y, afterSyncFrame.origin.y) && slNoSnapBack,
               "post_drag_zero_snapback_after_ops");

    /* P2-LIVE-10: Cross-process focus shifts to external window ID 999999 */
    check_cond([win isKeyWindow] && [win isMainWindow] && [NSApp isActive],
               "initial_key_main_active");
    int dirtyBeforeResign = sidebarChild->markedDirtyCount;
    [NSApp _reconcileSkyLightFocus:999999u];

    check_cond(![win isKeyWindow] && [NSApp keyWindow] == nil, "resign_clears_key_window");
    check_cond(![win isMainWindow] && [NSApp mainWindow] == nil, "resign_clears_main_window");
    check_cond(![NSApp isActive], "resign_deactivates_app");
    check_cond(obs->didResignKeyCount >= 1 && obs->keyWasNilDuringResign,
               "resign_key_notification_after_clear");
    check_cond(obs->didResignMainCount >= 1 && obs->mainWasNilDuringResign,
               "resign_main_notification_after_clear");
    check_cond(obs->appWillResignCount >= 1 && obs->appDidResignCount >= 1,
               "app_resign_active_notifications");
    check_cond(sidebarChild->markedDirtyCount > dirtyBeforeResign,
               "resign_marks_subviews_dirty_for_unfocused_repaint");

    /* Focus returns to our window */
    int becomeKeyBefore = obs->didBecomeKeyCount;
    int becomeMainBefore = obs->didBecomeMainCount;
    [NSApp _reconcileSkyLightFocus:(uint32_t)[win windowNumber]];
    check_cond([win isKeyWindow] && [win isMainWindow] && [NSApp isActive],
               "restore_focus_key_main_active");
    check_cond(obs->didBecomeKeyCount == becomeKeyBefore + 1 &&
                   obs->didBecomeMainCount == becomeMainBefore + 1,
               "restore_focus_posts_become_notifications");
    check_cond(obs->appWillBecomeCount >= 1 && obs->appDidBecomeCount >= 1,
               "restore_focus_app_active_notifications");

    [nc removeObserver:obs];
    [win close];
    [pool release];

    printf("PROBE_DONE FAILS=%d\n", g_fails);
    return (g_fails == 0) ? 0 : 1;
}
