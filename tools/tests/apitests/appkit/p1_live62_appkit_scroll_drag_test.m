/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <math.h>
#import <stdio.h>

static int gFails = 0;
static int gScrollerActionCount = 0;
static double gLastScrollerValue = -1.0;

static void check_cond(const char *name, int ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
    if (!ok) {
        gFails++;
    }
}

@interface P1Live62FlippedView : NSView
@end

@implementation P1Live62FlippedView
- (BOOL)isFlipped {
    return YES;
}
@end

@interface P1Live62ScrollerTarget : NSObject
- (void)scrollerMoved:(id)sender;
@end

@implementation P1Live62ScrollerTarget
- (void)scrollerMoved:(id)sender {
    gScrollerActionCount++;
    if ([sender isKindOfClass:[NSScroller class]]) {
        gLastScrollerValue = [(NSScroller *)sender doubleValue];
    }
}
@end

static void drain_all_events(void) {
    for (int i = 0; i < 4096; i++) {
        NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate distantPast]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev == nil) {
            break;
        }
    }
}

static NSEvent *make_mouse_event(NSEventType type, NSPoint loc, NSWindow *win, NSTimeInterval ts,
                                 NSInteger evNum) {
    return [NSEvent
        mouseEventWithType:type
                  location:loc
             modifierFlags:0
                 timestamp:ts
              windowNumber:[win windowNumber]
                   context:nil
               eventNumber:evNum
                clickCount:1
                  pressure:(type == NSEventTypeLeftMouseUp || type == NSEventTypeRightMouseUp ||
                            type == NSEventTypeOtherMouseUp || type == NSEventTypeMouseMoved)
                               ? 0.0f
                               : 1.0f];
}

static NSEvent *make_key_event(NSWindow *win, NSTimeInterval ts) {
    return [NSEvent keyEventWithType:NSEventTypeKeyDown
                            location:NSMakePoint(10, 10)
                       modifierFlags:0
                           timestamp:ts
                        windowNumber:[win windowNumber]
                             context:nil
                          characters:@"a"
         charactersIgnoringModifiers:@"a"
                           isARepeat:NO
                             keyCode:0];
}

static void test_app_mouse_coalescing(NSWindow *win1, NSWindow *win2) {
    check_cond("coalesce_enabled_default", [NSEvent isMouseCoalescingEnabled] == YES);
    [NSEvent setMouseCoalescingEnabled:YES];
    drain_all_events();

    /* 1. Burst of 50 NSLeftMouseDragged followed by NSLeftMouseUp */
    const int burst = 50;
    for (int i = 0; i < burst; i++) {
        NSEvent *e = make_mouse_event(NSEventTypeLeftMouseDragged, NSMakePoint(10.0 + i, 50.0),
                                      win1, 10.0 + i * 0.001, 100 + i);
        [NSApp postEvent:e atStart:NO];
    }
    [NSApp
        postEvent:make_mouse_event(NSEventTypeLeftMouseUp, NSMakePoint(60.0, 50.0), win1, 10.1, 200)
          atStart:NO];

    int dragCount = 0;
    double lastDragX = -1.0;
    int sawUp = 0;
    double upX = -1.0;
    int orderOk = 1;
    for (int i = 0; i < 256; i++) {
        NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate distantPast]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev == nil) {
            break;
        }
        if ([ev type] == NSEventTypeLeftMouseDragged) {
            if (sawUp) {
                orderOk = 0;
            }
            dragCount++;
            lastDragX = [ev locationInWindow].x;
        } else if ([ev type] == NSEventTypeLeftMouseUp) {
            sawUp++;
            upX = [ev locationInWindow].x;
        }
    }

    check_cond("coalesce_left_drag_delivered", dragCount >= 1 && dragCount <= burst);
    check_cond("coalesce_left_drag_latest_pos", fabs(lastDragX - (10.0 + (burst - 1))) < 0.5);
    check_cond("coalesce_left_drag_preserves_mouseup",
               sawUp == 1 && fabs(upX - 60.0) < 0.5 && orderOk);

    /* 2. Right-drag, Other-drag, and MouseMoved bursts with boundary events */
    const NSEventType extraTypes[3] = {
        NSEventTypeRightMouseDragged,
        NSEventTypeOtherMouseDragged,
        NSEventTypeMouseMoved,
    };
    const NSEventType stopTypes[3] = {
        NSEventTypeRightMouseUp,
        NSEventTypeOtherMouseUp,
        NSEventTypeLeftMouseDown,
    };
    int extraLatestOk = 1;
    int extraBoundaryOk = 1;
    for (int t = 0; t < 3; t++) {
        drain_all_events();
        for (int i = 0; i < 30; i++) {
            NSEvent *e = make_mouse_event(extraTypes[t], NSMakePoint(20.0 + i, 40.0), win1,
                                          20.0 + t + i * 0.001, 300 + t * 50 + i);
            [NSApp postEvent:e atStart:NO];
        }
        [NSApp postEvent:make_mouse_event(stopTypes[t], NSMakePoint(99.0, 40.0), win1, 20.5 + t,
                                          399 + t * 50)
                 atStart:NO];
        int cnt = 0;
        double lx = -1.0;
        int stopCnt = 0;
        int ord = 1;
        for (int i = 0; i < 128; i++) {
            NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                             untilDate:[NSDate distantPast]
                                                inMode:NSDefaultRunLoopMode
                                               dequeue:YES];
            if (ev == nil) {
                break;
            }
            if ([ev type] == extraTypes[t]) {
                if (stopCnt) {
                    ord = 0;
                }
                cnt++;
                lx = [ev locationInWindow].x;
            } else if ([ev type] == stopTypes[t]) {
                stopCnt++;
            }
        }
        if (!(cnt >= 1 && cnt <= 30 && fabs(lx - 49.0) < 0.5)) {
            extraLatestOk = 0;
        }
        if (!(stopCnt == 1 && ord)) {
            extraBoundaryOk = 0;
        }
    }
    check_cond("coalesce_right_other_moved_latest", extraLatestOk);
    check_cond("coalesce_right_other_moved_boundary", extraBoundaryOk);

    /* 3. KeyDown boundary between two drag bursts must not be skipped */
    drain_all_events();
    for (int i = 0; i < 10; i++) {
        [NSApp postEvent:make_mouse_event(NSEventTypeLeftMouseDragged, NSMakePoint(10.0 + i, 30.0),
                                          win1, 30.0 + i * 0.001, 500 + i)
                 atStart:NO];
    }
    [NSApp postEvent:make_key_event(win1, 30.05) atStart:NO];
    for (int i = 0; i < 10; i++) {
        [NSApp postEvent:make_mouse_event(NSEventTypeLeftMouseDragged, NSMakePoint(50.0 + i, 30.0),
                                          win1, 30.1 + i * 0.001, 520 + i)
                 atStart:NO];
    }

    int beforeKeyDrags = 0;
    double beforeKeyX = -1.0;
    int sawKey = 0;
    int afterKeyDrags = 0;
    double afterKeyX = -1.0;
    for (int i = 0; i < 128; i++) {
        NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate distantPast]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev == nil) {
            break;
        }
        if ([ev type] == NSEventTypeKeyDown) {
            sawKey++;
        } else if ([ev type] == NSEventTypeLeftMouseDragged) {
            if (!sawKey) {
                beforeKeyDrags++;
                beforeKeyX = [ev locationInWindow].x;
            } else {
                afterKeyDrags++;
                afterKeyX = [ev locationInWindow].x;
            }
        }
    }
    check_cond("coalesce_preserves_keydown_boundary",
               sawKey == 1 && beforeKeyDrags >= 1 && beforeKeyDrags <= 10 &&
                   fabs(beforeKeyX - 19.0) < 0.5 && afterKeyDrags >= 1 && afterKeyDrags <= 10 &&
                   fabs(afterKeyX - 59.0) < 0.5);

    /* 4. Window boundary: drag burst on wn1 followed by drag burst on wn2 */
    drain_all_events();
    NSInteger wn1 = [win1 windowNumber];
    NSInteger wn2 = [win2 windowNumber];
    if (wn1 <= 0 || wn2 <= 0 || wn1 == wn2) {
        wn1 = 1001;
        wn2 = 1002;
    }
    for (int i = 0; i < 10; i++) {
        NSEvent *e = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                        location:NSMakePoint(15.0 + i, 25.0)
                                   modifierFlags:0
                                       timestamp:40.0 + i * 0.001
                                    windowNumber:wn1
                                         context:nil
                                     eventNumber:600 + i
                                      clickCount:1
                                        pressure:1.0f];
        [NSApp postEvent:e atStart:NO];
    }
    for (int i = 0; i < 10; i++) {
        NSEvent *e = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                        location:NSMakePoint(80.0 + i, 25.0)
                                   modifierFlags:0
                                       timestamp:40.1 + i * 0.001
                                    windowNumber:wn2
                                         context:nil
                                     eventNumber:620 + i
                                      clickCount:1
                                        pressure:1.0f];
        [NSApp postEvent:e atStart:NO];
    }
    int w1Count = 0;
    double w1X = -1.0;
    int w2Count = 0;
    double w2X = -1.0;
    for (int i = 0; i < 128; i++) {
        NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate distantPast]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev == nil) {
            break;
        }
        if ([ev type] == NSEventTypeLeftMouseDragged) {
            if ([ev windowNumber] == wn1) {
                w1Count++;
                w1X = [ev locationInWindow].x;
            } else if ([ev windowNumber] == wn2) {
                w2Count++;
                w2X = [ev locationInWindow].x;
            }
        }
    }
    check_cond("coalesce_preserves_window_boundary", w1Count >= 1 && w1Count <= 10 &&
                                                         fabs(w1X - 24.0) < 0.5 && w2Count >= 1 &&
                                                         w2Count <= 10 && fabs(w2X - 89.0) < 0.5);

    /* 5. Disabling mouse coalescing delivers every drag event */
    drain_all_events();
    [NSEvent setMouseCoalescingEnabled:NO];
    for (int i = 0; i < 10; i++) {
        [NSApp postEvent:make_mouse_event(NSEventTypeLeftMouseDragged, NSMakePoint(30.0 + i, 20.0),
                                          win1, 50.0 + i * 0.001, 700 + i)
                 atStart:NO];
    }
    int uncoalescedCount = 0;
    for (int i = 0; i < 64; i++) {
        NSEvent *ev = [NSApp nextEventMatchingMask:NSEventMaskAny
                                         untilDate:[NSDate distantPast]
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES];
        if (ev == nil) {
            break;
        }
        if ([ev type] == NSEventTypeLeftMouseDragged) {
            uncoalescedCount++;
        }
    }
    [NSEvent setMouseCoalescingEnabled:YES];
    check_cond("coalesce_disabled_delivers_all", uncoalescedCount == 10);
}

static void test_scroller_track_knob_burst(NSWindow *win) {
    [NSEvent setMouseCoalescingEnabled:YES];
    drain_all_events();

    NSScroller *scroller = [[NSScroller alloc] initWithFrame:NSMakeRect(280, 10, 15, 220)];
    [scroller setScrollerStyle:NSScrollerStyleLegacy];
    [scroller setEnabled:YES];
    [scroller setKnobProportion:0.25];
    [scroller setDoubleValue:0.0];

    P1Live62ScrollerTarget *target = [[P1Live62ScrollerTarget alloc] init];
    [scroller setTarget:target];
    [scroller setAction:@selector(scrollerMoved:)];
    [[win contentView] addSubview:scroller];

    NSPoint startLocal = NSMakePoint(7.5, 35.0);
    CGFloat travel = 90.0;

    NSPoint startWin = [scroller convertPoint:startLocal toView:nil];
    NSEvent *downEv = make_mouse_event(NSEventTypeLeftMouseDown, startWin, win, 60.0, 800);

    const int burst = 60;
    for (int i = 1; i <= burst; i++) {
        CGFloat frac = (CGFloat)i / (CGFloat)burst;
        NSPoint localPt = NSMakePoint(startLocal.x, startLocal.y + travel * frac);
        NSPoint winPt = [scroller convertPoint:localPt toView:nil];
        [NSApp postEvent:make_mouse_event(NSEventTypeLeftMouseDragged, winPt, win, 60.0 + i * 0.001,
                                          800 + i)
                 atStart:NO];
    }
    NSPoint endLocal = NSMakePoint(startLocal.x, startLocal.y + travel);
    NSPoint endWin = [scroller convertPoint:endLocal toView:nil];
    [NSApp postEvent:make_mouse_event(NSEventTypeLeftMouseUp, endWin, win, 60.1, 900) atStart:NO];

    gScrollerActionCount = 0;
    gLastScrollerValue = -1.0;
    [scroller mouseDown:downEv];

    NSEvent *leftover = [NSApp nextEventMatchingMask:NSEventMaskAny
                                           untilDate:[NSDate distantPast]
                                              inMode:NSDefaultRunLoopMode
                                             dequeue:YES];

    check_cond("scroller_track_knob_coalesced_actions",
               gScrollerActionCount >= 1 && gScrollerActionCount <= (burst / 2));
    check_cond("scroller_track_knob_settled_value",
               [scroller doubleValue] >= 0.45 && [scroller doubleValue] <= 0.85);
    check_cond("scroller_track_knob_mouseup_consumed", leftover == nil);

    [scroller removeFromSuperview];
    [scroller release];
    [target release];
}

static void test_scroll_wheel_delivery(NSWindow *win) {
    NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(10, 10, 260, 220)];
    [sv setHasVerticalScroller:YES];
    [sv setHasHorizontalScroller:NO];
    [[sv verticalScroller] setScrollerStyle:NSScrollerStyleLegacy];

    P1Live62FlippedView *doc =
        [[P1Live62FlippedView alloc] initWithFrame:NSMakeRect(0, 0, 240, 1200)];
    [sv setDocumentView:doc];
    [[win contentView] addSubview:sv];
    [sv layoutSubtreeIfNeeded];

    NSClipView *clip = [sv contentView];
    [clip scrollToPoint:NSMakePoint(0, 0)];
    [sv reflectScrolledClipView:clip];
    [win displayIfNeeded];

    CGFloat y0 = [clip bounds].origin.y;

    CGEventRef cgDown = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, -5);
    NSEvent *evDown = cgDown ? [NSEvent eventWithCGEvent:cgDown] : nil;
    if (evDown != nil) {
        [doc scrollWheel:evDown];
    }
    if (cgDown != NULL) {
        CFRelease(cgDown);
    }
    CGFloat yAfterDown = [clip bounds].origin.y;

    CGEventRef cgUp = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, 100);
    NSEvent *evUp = cgUp ? [NSEvent eventWithCGEvent:cgUp] : nil;
    if (evUp != nil) {
        [doc scrollWheel:evUp];
    }
    if (cgUp != NULL) {
        CFRelease(cgUp);
    }
    CGFloat yAfterUp = [clip bounds].origin.y;

    check_cond("scroll_wheel_moves_clip_origin_down", y0 == 0.0 && yAfterDown > 0.0);
    check_cond("scroll_wheel_clamps_to_top_origin", fabs(yAfterUp) < 0.5);

    NSScroller *vs = [sv verticalScroller];
    [clip scrollToPoint:NSMakePoint(0, 0)];
    [sv reflectScrolledClipView:clip];
    CGEventRef cgSc = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, -4);
    NSEvent *evSc = cgSc ? [NSEvent eventWithCGEvent:cgSc] : nil;
    if (evSc != nil && vs != nil) {
        [vs scrollWheel:evSc];
    }
    if (cgSc != NULL) {
        CFRelease(cgSc);
    }
    check_cond("scroll_wheel_scroller_updates_value", vs != nil && [vs doubleValue] > 0.0);

    [sv removeFromSuperview];
    [doc release];
    [sv release];
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp finishLaunching];

    NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable;
    NSWindow *win1 = [[NSWindow alloc] initWithContentRect:NSMakeRect(80, 80, 320, 260)
                                                 styleMask:style
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    [win1 setReleasedWhenClosed:NO];
    [win1 orderFront:nil];

    NSWindow *win2 = [[NSWindow alloc] initWithContentRect:NSMakeRect(420, 80, 320, 260)
                                                 styleMask:style
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    [win2 setReleasedWhenClosed:NO];
    [win2 orderFront:nil];

    test_app_mouse_coalescing(win1, win2);
    test_scroller_track_knob_burst(win1);
    test_scroll_wheel_delivery(win1);

    [win2 close];
    [win2 release];
    [win1 close];
    [win1 release];

    printf("SUMMARY: FAILS=%d\n", gFails);
    fflush(stdout);
    [pool drain];
    return gFails == 0 ? 0 : 1;
}
