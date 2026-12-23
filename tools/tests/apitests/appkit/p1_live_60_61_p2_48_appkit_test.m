/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKit.h>
#import <dlfcn.h>
#import <math.h>
#import <stdio.h>

static int gFails = 0;
static int gActionCount = 0;
static int gDeallocCount = 0;
static int gInMouseDown = 0;
static int gPrematureDeallocCount = 0;
static int gResizeNotifCount = 0;

static void check_cond(const char *name, int ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
    if (!ok) {
        gFails++;
    }
}

@interface P1UnconstrainedWindow : NSWindow
@end

@implementation P1UnconstrainedWindow
- (NSRect)constrainFrameRect:(NSRect)frameRect toScreen:(NSScreen *)screen {
    (void)screen;
    return frameRect;
}
@end

@interface P1SelfDestructCell : NSButtonCell
@end

@implementation P1SelfDestructCell
- (BOOL)trackMouse:(NSEvent *)theEvent
            inRect:(NSRect)cellFrame
            ofView:(NSView *)controlView
      untilMouseUp:(BOOL)flag {
    (void)theEvent;
    (void)cellFrame;
    (void)flag;
    /* On Apple macOS AppKit, NSCell -trackMouse: dispatches the control action;
     * on EdenOS AppKit, NSControl -mouseDown: dispatches sendAction: right after
     * trackMouse: returns YES. */
    if (dlsym(RTLD_DEFAULT, "CGNativeBorderFrameWidthsForStyle") == NULL) {
        [(NSControl *)controlView sendAction:[self action] to:[self target]];
    }
    return YES;
}
@end

@interface P1SelfDestructButton : NSButton
@end

@implementation P1SelfDestructButton
+ (Class)cellClass {
    return [P1SelfDestructCell class];
}
- (void)dealloc {
    if (gInMouseDown) {
        gPrematureDeallocCount++;
    }
    gDeallocCount++;
    [super dealloc];
}
@end

@interface P1ActionTarget : NSObject
- (void)removeSender:(id)sender;
@end

@implementation P1ActionTarget
- (void)removeSender:(id)sender {
    gActionCount++;
    if ([sender isKindOfClass:[NSView class]]) {
        [(NSView *)sender removeFromSuperview];
    }
}
@end

@interface P1ResizeObserver : NSObject
- (void)windowDidResize:(NSNotification *)note;
@end

@implementation P1ResizeObserver
- (void)windowDidResize:(NSNotification *)note {
    (void)note;
    gResizeNotifCount++;
}
@end

typedef void (*border_widths_fn)(unsigned styleMask, CGFloat *top, CGFloat *left, CGFloat *bottom,
                                 CGFloat *right);

static void test_p1_live_60_control_uaf(void) {
    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable;
    NSWindow *win = [[P1UnconstrainedWindow alloc] initWithContentRect:NSMakeRect(80, 80, 320, 200)
                                                             styleMask:style
                                                               backing:NSBackingStoreBuffered
                                                                 defer:NO];
    [win setReleasedWhenClosed:NO];
    [win orderFront:nil];

    P1ActionTarget *target = [[P1ActionTarget alloc] init];
    gActionCount = 0;
    gDeallocCount = 0;
    gPrematureDeallocCount = 0;

    const int iterations = 12;
    for (int i = 0; i < iterations; i++) {
        NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
        P1SelfDestructButton *btn =
            [[P1SelfDestructButton alloc] initWithFrame:NSMakeRect(40, 60, 120, 32)];
        P1SelfDestructCell *cell = [[P1SelfDestructCell alloc] initTextCell:@"Classic"];
        [btn setCell:cell];
        [cell release];
        [btn setTarget:target];
        [btn setAction:@selector(removeSender:)];
        [[win contentView] addSubview:btn];
        /* Superview is now the sole owner of btn. */
        [btn release];

        NSPoint pt = [btn convertPoint:NSMakePoint(60, 16) toView:nil];
        NSEvent *down = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                           location:pt
                                      modifierFlags:0
                                          timestamp:1.0 + i * 0.1
                                       windowNumber:[win windowNumber]
                                            context:nil
                                        eventNumber:100 + i * 2
                                         clickCount:1
                                           pressure:1.0];
        gInMouseDown = 1;
        [btn mouseDown:down];
        gInMouseDown = 0;
        [pool drain];
    }

    check_cond("p1_live_60_actions_fired", gActionCount == iterations);
    check_cond("p1_live_60_no_uaf_dealloc",
               gDeallocCount == iterations && gPrematureDeallocCount == 0);

    [win close];
    [win release];
    [target release];
}

static void test_p1_live_61_window_resize(void) {
    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                       NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSWindow *win =
        [[P1UnconstrainedWindow alloc] initWithContentRect:NSMakeRect(100, 100, 420, 320)
                                                 styleMask:style
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    [win setReleasedWhenClosed:NO];
    NSView *cv = [win contentView];
    NSView *child = [[NSView alloc] initWithFrame:[cv bounds]];
    [child setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
    [cv addSubview:child];
    [win orderFront:nil];

    P1ResizeObserver *obs = [[P1ResizeObserver alloc] init];
    gResizeNotifCount = 0;
    [[NSNotificationCenter defaultCenter] addObserver:obs
                                             selector:@selector(windowDidResize:)
                                                 name:NSWindowDidResizeNotification
                                               object:win];

    NSRect initialFrame = [win frame];
    CGFloat titleH = initialFrame.size.height - [cv frame].size.height;
    check_cond("p1_live_61_initial_titlebar_height", titleH > 0.0 && titleH <= 40.0);

    NSRect targetFrame = NSMakeRect(140, 120, 640, 480);
    [win setFrame:targetFrame display:YES];

    NSRect afterFrame = [win frame];
    NSRect afterContent = [cv frame];
    NSRect afterChild = [child frame];
    NSRect backingRect =
        [win convertRectToBacking:NSMakeRect(0, 0, afterFrame.size.width, afterFrame.size.height)];
    CGFloat scale = [win backingScaleFactor];
    if (scale < 1.0) {
        scale = 1.0;
    }

    int frameOk =
        fabs(afterFrame.size.width - 640.0) < 1.0 && fabs(afterFrame.size.height - 480.0) < 1.0;
    int contentOk = fabs(afterContent.size.width - 640.0) < 1.0 &&
                    fabs(afterContent.size.height - (480.0 - titleH)) < 1.0;
    int childOk = fabs(afterChild.size.width - afterContent.size.width) < 1.0 &&
                  fabs(afterChild.size.height - afterContent.size.height) < 1.0;
    int backingOk = fabs(backingRect.size.width - 640.0 * scale) < 2.0 &&
                    fabs(backingRect.size.height - 480.0 * scale) < 2.0;

    /* On EdenOS, also verify SkyLight bounds-sync propagates width/height resize. */
    SEL syncSel = NSSelectorFromString(@"_syncFrameFromSkyLightBounds:screenHeight:backingScale:");
    int slSyncOk = 1;
    if ([win respondsToSelector:syncSel]) {
        typedef BOOL (*sync_fn)(id, SEL, CGRect, double, double);
        sync_fn fn = (sync_fn)[win methodForSelector:syncSel];
        BOOL changed = fn(win, syncSel, CGRectMake(160.0, 100.0, 700.0, 520.0), 800.0, 1.0);
        NSRect syncedFrame = [win frame];
        NSRect syncedContent = [cv frame];
        NSRect syncedChild = [child frame];
        slSyncOk = changed && fabs(syncedFrame.size.width - 700.0) < 1.0 &&
                   fabs(syncedFrame.size.height - 520.0) < 1.0 &&
                   fabs(syncedContent.size.width - 700.0) < 1.0 &&
                   fabs(syncedChild.size.width - 700.0) < 1.0;
    } else if (dlsym(RTLD_DEFAULT, "CGNativeBorderFrameWidthsForStyle") != NULL) {
        /* Running on EdenOS AppKit before _syncFrameFromSkyLightBounds: exists -> must fail! */
        slSyncOk = 0;
    }

    check_cond("p1_live_61_frame_resized", frameOk);
    check_cond("p1_live_61_content_resized", contentOk);
    check_cond("p1_live_61_subview_layout_resized", childOk);
    check_cond("p1_live_61_backing_resized", backingOk);
    check_cond("p1_live_61_resize_notification", gResizeNotifCount >= 1);
    check_cond("p1_live_61_skylight_bounds_sync", slSyncOk);

    [[NSNotificationCenter defaultCenter] removeObserver:obs];
    [win close];
    [win release];
    [child release];
    [obs release];
}

static void test_p2_live_48_border_strips(void) {
    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                       NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
    NSRect frame = NSMakeRect(0, 0, 500, 400);
    NSRect content = [NSWindow contentRectForFrameRect:frame styleMask:style];

    int insetZeroOk = fabs(content.origin.x) < 0.5 && fabs(content.origin.y) < 0.5 &&
                      fabs(content.size.width - 500.0) < 0.5 && content.size.height > 300.0 &&
                      content.size.height < 400.0;

    border_widths_fn borderFn =
        (border_widths_fn)dlsym(RTLD_DEFAULT, "CGNativeBorderFrameWidthsForStyle");
    int nativeWidthsOk = 1;
    if (borderFn != NULL) {
        CGFloat top = -1, left = -1, bottom = -1, right = -1;
        borderFn((unsigned)style, &top, &left, &bottom, &right);
        nativeWidthsOk =
            (top > 0.0) && fabs(left) < 0.01 && fabs(bottom) < 0.01 && fabs(right) < 0.01;
    }

    NSWindow *win =
        [[P1UnconstrainedWindow alloc] initWithContentRect:NSMakeRect(100, 100, 500, 368)
                                                 styleMask:style
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    [win setReleasedWhenClosed:NO];
    [win setBackgroundColor:[NSColor colorWithCalibratedRed:0.95 green:0.95 blue:0.95 alpha:1.0]];
    NSRect cvFrame = [[win contentView] frame];
    int cvAlignedOk = fabs(cvFrame.origin.x) < 0.5 && fabs(cvFrame.origin.y) < 0.5 &&
                      fabs(cvFrame.size.width - [win frame].size.width) < 0.5;

    check_cond("p2_live_48_content_rect_zero_side_bottom_inset", insetZeroOk);
    check_cond("p2_live_48_native_border_widths_zero_side_bottom", nativeWidthsOk);
    check_cond("p2_live_48_content_view_edge_aligned", cvAlignedOk);

    [win close];
    [win release];
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp finishLaunching];

    test_p1_live_60_control_uaf();
    test_p1_live_61_window_resize();
    test_p2_live_48_border_strips();

    printf("SUMMARY: FAILS=%d\n", gFails);
    fflush(stdout);
    [pool drain];
    return gFails == 0 ? 0 : 1;
}
