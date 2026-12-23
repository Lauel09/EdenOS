/* SPDX-License-Identifier: MPL-2.0
 * p1_live54_initial_display_test.m
 *
 * Host-macOS-first differential parity test for P1-LIVE-54 (QA-117):
 *   Hex Fiend 2.18.1 blank initial/reopen body pane caused by NSView setFrame:
 *   not delegating to setFrameOrigin: and setFrameSize:.
 *
 * Verifies the exact AppKit NSView frame-mutation and initial-layout contract:
 *   1. setFrame: delegates to setFrameOrigin: then setFrameSize:, coalescing
 *      NSViewFrameDidChangeNotification to 1 when both origin and size change,
 *      1 when only origin or only size changes, and 0 on a no-op frame.
 *   2. Direct setFrameSize: and setFrameOrigin: never call setFrame: (avoiding
 *      infinite recursion in subclasses) and post 1 notification on change, 0 on no-op.
 *   3. Parent setFrame: resizing an autoresized subview still delivers
 *      setFrameSize: and NSViewFrameDidChangeNotification to the child.
 *   4. A layout container positioning a child via setFrame: (the exact
 *      HFLayoutRepresenter -> HFRepresenterTextView pattern) triggers the
 *      child's setFrameSize: override so initial drawRect: renders populated
 *      content immediately without needing a subsequent edit.
 */

#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, BOOL ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok) {
        g_fails++;
    }
}

@interface Live54ProbeView : NSView
@property (nonatomic, assign) int setFrameCalls;
@property (nonatomic, assign) int setFrameSizeCalls;
@property (nonatomic, assign) int setFrameOriginCalls;
@property (nonatomic, assign) int notifCount;
@property (nonatomic, retain) NSMutableArray *events;
- (void)resetCounters;
@end

@implementation Live54ProbeView

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        _events = [[NSMutableArray alloc] init];
        [self setPostsFrameChangedNotifications:YES];
        [[NSNotificationCenter defaultCenter] addObserver:self
                                                 selector:@selector(onFrameChanged:)
                                                     name:NSViewFrameDidChangeNotification
                                                   object:self];
    }
    return self;
}

- (void)dealloc {
    [[NSNotificationCenter defaultCenter] removeObserver:self];
    [_events release];
    [super dealloc];
}

- (void)resetCounters {
    _setFrameCalls = 0;
    _setFrameSizeCalls = 0;
    _setFrameOriginCalls = 0;
    _notifCount = 0;
    [_events removeAllObjects];
}

- (void)onFrameChanged:(NSNotification *)note {
    (void)note;
    _notifCount++;
    [_events addObject:@"notif"];
}

- (void)setFrame:(NSRect)frame {
    _setFrameCalls++;
    [_events addObject:@"setFrame"];
    [super setFrame:frame];
}

- (void)setFrameSize:(NSSize)size {
    _setFrameSizeCalls++;
    [_events addObject:@"setFrameSize"];
    [super setFrameSize:size];
}

- (void)setFrameOrigin:(NSPoint)origin {
    _setFrameOriginCalls++;
    [_events addObject:@"setFrameOrigin"];
    [super setFrameOrigin:origin];
}

@end

/* Models HFRepresenterTextView: populates visible line/data range inside
 * setFrameSize: when laid out by a parent container calling setFrame:. */
@interface Live54DataPaneView : NSView
@property (nonatomic, assign) NSUInteger dataLen;
@property (nonatomic, assign) NSUInteger drawnDataLen;
@property (nonatomic, assign) int drawCalls;
@property (nonatomic, assign) int setFrameSizeCalls;
@end

@implementation Live54DataPaneView

- (BOOL)isOpaque {
    return YES;
}

- (void)setFrameSize:(NSSize)newSize {
    NSSize oldSize = [self frame].size;
    [super setFrameSize:newSize];
    _setFrameSizeCalls++;
    if (!NSEqualSizes(oldSize, newSize) && newSize.width >= 64.0 && newSize.height >= 32.0) {
        _dataLen = (NSUInteger)((int)(newSize.height / 16.0) * 16);
        [self setNeedsDisplay:YES];
    }
}

- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor whiteColor] setFill];
    NSRectFill(dirtyRect);
    _drawCalls++;
    _drawnDataLen = _dataLen;
}

@end

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];

    Live54ProbeView *v = [[Live54ProbeView alloc] initWithFrame:NSMakeRect(0, 0, 10, 10)];

    /* 1. setFrame: changing both origin and size */
    [v resetCounters];
    [v setFrame:NSMakeRect(12, 24, 100, 80)];
    check("setFrame_both_calls_origin_and_size",
          v.setFrameCalls == 1 && v.setFrameOriginCalls == 1 && v.setFrameSizeCalls == 1);
    check("setFrame_both_coalesces_notif_once", v.notifCount == 1);
    check("setFrame_both_order",
          [[v.events componentsJoinedByString:@","]
              isEqualToString:@"setFrame,setFrameOrigin,setFrameSize,notif"]);
    check("setFrame_both_rect_matches", NSEqualRects([v frame], NSMakeRect(12, 24, 100, 80)));

    /* 2. setFrame: no-op */
    [v resetCounters];
    [v setFrame:NSMakeRect(12, 24, 100, 80)];
    check("setFrame_noop_posts_zero_notifs", v.setFrameCalls == 1 && v.setFrameOriginCalls == 1 &&
                                                 v.setFrameSizeCalls == 1 && v.notifCount == 0);

    /* 3. setFrame: size-only change */
    [v resetCounters];
    [v setFrame:NSMakeRect(12, 24, 140, 90)];
    check("setFrame_size_only_notif_and_order",
          v.notifCount == 1 && [[v.events componentsJoinedByString:@","]
                                   isEqualToString:@"setFrame,setFrameOrigin,setFrameSize,notif"]);

    /* 4. setFrame: origin-only change */
    [v resetCounters];
    [v setFrame:NSMakeRect(30, 40, 140, 90)];
    check("setFrame_origin_only_notif_and_order",
          v.notifCount == 1 && [[v.events componentsJoinedByString:@","]
                                   isEqualToString:@"setFrame,setFrameOrigin,notif,setFrameSize"]);

    /* 5. Direct setFrameSize: does NOT call setFrame: */
    [v resetCounters];
    [v setFrameSize:NSMakeSize(200, 120)];
    check("direct_setFrameSize_no_setFrame_and_one_notif",
          v.setFrameCalls == 0 && v.setFrameOriginCalls == 0 && v.setFrameSizeCalls == 1 &&
              v.notifCount == 1 && NSEqualSizes([v frame].size, NSMakeSize(200, 120)));

    [v resetCounters];
    [v setFrameSize:NSMakeSize(200, 120)];
    check("direct_setFrameSize_noop_zero_notifs",
          v.setFrameCalls == 0 && v.setFrameSizeCalls == 1 && v.notifCount == 0);

    /* 6. Direct setFrameOrigin: does NOT call setFrame: */
    [v resetCounters];
    [v setFrameOrigin:NSMakePoint(50, 60)];
    check("direct_setFrameOrigin_no_setFrame_and_one_notif",
          v.setFrameCalls == 0 && v.setFrameSizeCalls == 0 && v.setFrameOriginCalls == 1 &&
              v.notifCount == 1 && NSEqualPoints([v frame].origin, NSMakePoint(50, 60)));

    [v resetCounters];
    [v setFrameOrigin:NSMakePoint(50, 60)];
    check("direct_setFrameOrigin_noop_zero_notifs",
          v.setFrameCalls == 0 && v.setFrameOriginCalls == 1 && v.notifCount == 0);

    /* 7. Autoresized child still receives setFrameSize: and notif during parent setFrame: */
    Live54ProbeView *parent = [[Live54ProbeView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    [parent setAutoresizesSubviews:YES];
    Live54ProbeView *child = [[Live54ProbeView alloc] initWithFrame:NSMakeRect(0, 0, 100, 100)];
    [child setAutoresizingMask:(NSViewWidthSizable | NSViewHeightSizable)];
    [parent addSubview:child];
    [parent resetCounters];
    [child resetCounters];

    [parent setFrame:NSMakeRect(10, 20, 240, 180)];
    check("parent_setFrame_resizes_child_and_notifies_both",
          parent.notifCount == 1 && child.setFrameSizeCalls >= 1 && child.notifCount == 1 &&
              NSEqualSizes([child frame].size, NSMakeSize(240, 180)));

    /* 8. Initial layout via setFrame: populates data pane before first drawRect: */
    NSWindow *win =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(80, 80, 420, 320)
                                    styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                               NSWindowStyleMaskResizable)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    [win setReleasedWhenClosed:NO];
    NSView *content = [win contentView];
    Live54DataPaneView *pane = [[Live54DataPaneView alloc] initWithFrame:NSMakeRect(0, 0, 1, 1)];
    [content addSubview:pane];
    [pane setNeedsDisplay:NO];
    [pane setFrame:NSMakeRect(98, 20, 240, 256)];

    check("layout_setFrame_triggers_pane_setFrameSize", pane.setFrameSizeCalls == 1);
    check("layout_setFrame_populates_data_before_draw", pane.dataLen == 256);
    check("layout_setFrame_marks_pane_needs_display", [pane needsDisplay] == YES);

    [win close];
    [pane release];
    [win release];
    [child release];
    [parent release];
    [v release];

    printf("FAILS=%d\n", g_fails);
    printf("P1-LIVE-54-INITIAL-DISPLAY-PROBE-DONE\n");
    fflush(stdout);
    [pool drain];
    return g_fails == 0 ? 0 : 1;
}
