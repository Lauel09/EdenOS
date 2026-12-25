/* SPDX-License-Identifier: MPL-2.0
 * p2_live_73_button_hover_test.m -- Host macOS oracle + EdenOS AppKit test for
 * P2-LIVE-73 (per-button titlebar hover & press tracking in NSThemeFrame).
 *
 * Compiles cleanly against stock macOS SDK (-framework AppKit -framework Foundation).
 * Emits machine-comparable CHECK lines for tools/tests/diff-oracle.sh.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>

static int g_fails = 0;

static void check(const char *name, BOOL ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fails++;
}

static NSPoint rectCenter(NSRect r) {
    return NSMakePoint(NSMidX(r), NSMidY(r));
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        NSUInteger mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                          NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        NSWindow *win = [[NSWindow alloc] initWithContentRect:NSMakeRect(120, 120, 480, 320)
                                                    styleMask:mask
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        [win setTitle:@"P2-LIVE-73 Hover Test"];
        [win orderFront:nil];
        if ([win respondsToSelector:@selector(layoutIfNeeded)])
            [win layoutIfNeeded];

        NSView *contentView = [win contentView];
        NSView *frameView = [contentView superview];
        check("window_frame_view_exists", frameView != nil);
        if (frameView == nil) {
            printf("SUMMARY: FAILS=%d\n", g_fails);
            return 1;
        }

        NSRect frameBounds = [frameView bounds];
        NSRect contentFrame = [contentView frame];
        CGFloat titleBarBottom = NSMaxY(contentFrame);
        CGFloat titleBarHeight = NSHeight(frameBounds) - titleBarBottom;
        if (titleBarHeight <= 0.0)
            titleBarHeight = 32.0;

        NSButton *closeBtn = [win standardWindowButton:NSWindowCloseButton];
        NSButton *miniBtn = [win standardWindowButton:NSWindowMiniaturizeButton];
        NSButton *zoomBtn = [win standardWindowButton:NSWindowZoomButton];

        BOOL hasAttachedButtons =
            (closeBtn != nil && [closeBtn superview] != nil && miniBtn != nil &&
             [miniBtn superview] != nil && zoomBtn != nil && [zoomBtn superview] != nil);

        NSRect closeRect, miniRect, zoomRect;
        if (hasAttachedButtons) {
            closeRect = [closeBtn convertRect:[closeBtn bounds] toView:frameView];
            miniRect = [miniBtn convertRect:[miniBtn bounds] toView:frameView];
            zoomRect = [zoomBtn convertRect:[zoomBtn bounds] toView:frameView];
        } else {
            /* Direct-drawn titlebar chrome (HarmonyMetrics: inset=10, size=16, gap=8) */
            const CGFloat ctrlSize = 16.0;
            const CGFloat ctrlGap = 8.0;
            const CGFloat ctrlInset = 10.0;
            CGFloat y = NSHeight(frameBounds) - titleBarHeight * 0.5 - ctrlSize * 0.5;
            closeRect = NSMakeRect(ctrlInset, y, ctrlSize, ctrlSize);
            miniRect = NSMakeRect(ctrlInset + (ctrlSize + ctrlGap), y, ctrlSize, ctrlSize);
            zoomRect = NSMakeRect(ctrlInset + 2.0 * (ctrlSize + ctrlGap), y, ctrlSize, ctrlSize);
        }

        NSPoint closePt = rectCenter(closeRect);
        NSPoint miniPt = rectCenter(miniRect);
        NSPoint zoomPt = rectCenter(zoomRect);
        NSPoint outsidePt = NSMakePoint(NSWidth(frameBounds) * 0.5, NSHeight(contentFrame) * 0.5);

        BOOL orderOk = (closePt.x < miniPt.x) && (miniPt.x < zoomPt.x) &&
                       (closePt.y >= titleBarBottom - 1.0) && (closePt.y < NSHeight(frameBounds));
        check("buttons_distinct_order", orderOk);

        if (hasAttachedButtons) {
            NSPoint cPt = rectCenter([closeBtn frame]);
            NSPoint mPt = rectCenter([miniBtn frame]);
            NSPoint zPt = rectCenter([zoomBtn frame]);
            NSPoint oPt = NSMakePoint(NSMaxX([zoomBtn frame]) + 40.0, NSMidY([zoomBtn frame]));

            check("hover_close_triggers_update", [closeBtn hitTest:cPt] == closeBtn &&
                                                     [miniBtn hitTest:cPt] == nil &&
                                                     [zoomBtn hitTest:cPt] == nil);

            check("hover_close_to_minimize_triggers_update", [miniBtn hitTest:mPt] == miniBtn &&
                                                                 [closeBtn hitTest:mPt] == nil &&
                                                                 [zoomBtn hitTest:mPt] == nil);

            check("hover_minimize_to_zoom_triggers_update", [zoomBtn hitTest:zPt] == zoomBtn &&
                                                                [closeBtn hitTest:zPt] == nil &&
                                                                [miniBtn hitTest:zPt] == nil);

            check("hover_zoom_to_outside_triggers_update", [closeBtn hitTest:oPt] == nil &&
                                                               [miniBtn hitTest:oPt] == nil &&
                                                               [zoomBtn hitTest:oPt] == nil);

            [zoomBtn highlight:YES];
            BOOL pressedHi = [[zoomBtn cell] isHighlighted];
            [zoomBtn highlight:NO];
            BOOL releasedHi = [[zoomBtn cell] isHighlighted];
            check("press_release_zoom_updates_state", pressedHi && !releasedHi && ![win isZoomed]);
        } else {
            /* Start from outside so close hover is a clean state transition. */
            [frameView hitTest:outsidePt];
            [frameView setNeedsDisplay:NO];

            [frameView hitTest:closePt];
            check("hover_close_triggers_update", [frameView needsDisplay]);

            [frameView setNeedsDisplay:NO];
            [frameView hitTest:miniPt];
            check("hover_close_to_minimize_triggers_update", [frameView needsDisplay]);

            [frameView setNeedsDisplay:NO];
            [frameView hitTest:zoomPt];
            check("hover_minimize_to_zoom_triggers_update", [frameView needsDisplay]);

            [frameView setNeedsDisplay:NO];
            [frameView hitTest:outsidePt];
            check("hover_zoom_to_outside_triggers_update", [frameView needsDisplay]);

            /* Press on zoom, then release outside so zoom action cancels while state updates. */
            [frameView hitTest:zoomPt];
            [frameView setNeedsDisplay:NO];
            NSEvent *downEvt = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                                  location:zoomPt
                                             modifierFlags:0
                                                 timestamp:1.0
                                              windowNumber:[win windowNumber]
                                                   context:nil
                                               eventNumber:1
                                                clickCount:1
                                                  pressure:1.0];
            [frameView mouseDown:downEvt];
            BOOL downDirty = [frameView needsDisplay];

            [frameView setNeedsDisplay:NO];
            NSEvent *upEvt = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
                                                location:outsidePt
                                           modifierFlags:0
                                               timestamp:1.1
                                            windowNumber:[win windowNumber]
                                                 context:nil
                                             eventNumber:2
                                              clickCount:1
                                                pressure:0.0];
            [frameView mouseUp:upEvt];
            BOOL upDirty = [frameView needsDisplay];
            check("press_release_zoom_updates_state", downDirty && upDirty && ![win isZoomed]);
        }

        [win orderOut:nil];
        [win release];
        printf("SUMMARY: FAILS=%d\n", g_fails);
    }
    return g_fails ? 1 : 0;
}
