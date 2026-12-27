/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * scroll_event_phase_test.m -- macOS/EdenOS parity test for NSEventPhase,
 * IOHID scroll decode fields, NSScrollView default line scroll and distance.
 */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CGEvent.h>
#import <objc/runtime.h>
#include <eden/ScrollEvent.h>
#include <math.h>
#include <stdio.h>

static int g_fail;
static void check(const char *name, int ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok)
        g_fail++;
}
static int near(double a, double b, double eps) {
    return fabs(a - b) < eps;
}
static double runCase(NSScrollView *sv, double startY, int dy) {
    [[sv contentView] scrollToPoint:NSMakePoint(0, startY)];
    [sv reflectScrolledClipView:[sv contentView]];
    double before = [[sv contentView] bounds].origin.y;
    CGEventRef cg = CGEventCreateScrollWheelEvent(NULL, kCGScrollEventUnitLine, 1, (int32_t)dy);
    NSEvent *event = [NSEvent eventWithCGEvent:cg];
    if (cg)
        CFRelease(cg);
    [sv scrollWheel:event];
    return [[sv contentView] bounds].origin.y - before;
}

int main(void) {
    @autoreleasepool {
        check("phase-none", EDEN_SCROLL_PHASE_NONE == NSEventPhaseNone);
        check("phase-began", EDEN_SCROLL_PHASE_BEGAN == NSEventPhaseBegan);
        check("phase-stationary", EDEN_SCROLL_PHASE_STATIONARY == NSEventPhaseStationary);
        check("phase-changed", EDEN_SCROLL_PHASE_CHANGED == NSEventPhaseChanged);
        check("phase-ended", EDEN_SCROLL_PHASE_ENDED == NSEventPhaseEnded);
        check("phase-cancelled", EDEN_SCROLL_PHASE_CANCELLED == NSEventPhaseCancelled);
        check("phase-may-begin", EDEN_SCROLL_PHASE_MAY_BEGIN == NSEventPhaseMayBegin);

        eden_scroll_event_fields_t f;
        eden_scroll_decode(0.0, -1.0, 0, 0, &f);
        check("discrete-no-precise", f.has_precise_deltas == 0);
        check("discrete-fields",
              near(f.scrolling_delta_y, -1.0, 1e-6) && near(f.delta_y, -1.0, 1e-6));
        check("discrete-no-phase",
              f.phase == NSEventPhaseNone && f.momentum_phase == NSEventPhaseNone);

        uint32_t opts =
            ((uint32_t)EDEN_SCROLL_IOHID_PHASE_CHANGED << EDEN_SCROLL_IOHID_PHASE_SHIFT);
        eden_scroll_decode(-12.0, 30.5, 1, opts, &f);
        check("precise-flag", f.has_precise_deltas == 1);
        check("precise-scroll",
              near(f.scrolling_delta_x, -12.0, 1e-6) && near(f.scrolling_delta_y, 30.5, 1e-6));
        check("precise-delta", near(f.delta_x, -1.2, 1e-6) && near(f.delta_y, 3.05, 1e-6));
        check("precise-phase", f.phase == NSEventPhaseChanged);

        opts = ((uint32_t)EDEN_SCROLL_IOHID_MOMENTUM_START << EDEN_SCROLL_IOHID_MOMENTUM_SHIFT);
        eden_scroll_decode(0.0, 4.0, 1, opts, &f);
        check("momentum-phase", f.momentum_phase == NSEventPhaseBegan);

        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyProhibited];
        NSWindow *window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 320, 200)
                                                       styleMask:NSWindowStyleMaskTitled
                                                         backing:NSBackingStoreBuffered
                                                           defer:NO];
        NSScrollView *sv = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 320, 200)];
        [sv setHasVerticalScroller:YES];
        [sv setDocumentView:[[NSView alloc] initWithFrame:NSMakeRect(0, 0, 320, 2000)]];
        [window setContentView:sv];
        [window makeKeyAndOrderFront:nil];
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];

        Method dx = class_getInstanceMethod([NSEvent class], @selector(deltaX));
        Method dy = class_getInstanceMethod([NSEvent class], @selector(deltaY));
        Method dz = class_getInstanceMethod([NSEvent class], @selector(deltaZ));
        check("deltaX-abi-cgfloat", dx && method_getTypeEncoding(dx)[0] == 'd');
        check("deltaY-abi-cgfloat", dy && method_getTypeEncoding(dy)[0] == 'd');
        check("deltaZ-abi-cgfloat", dz && method_getTypeEncoding(dz)[0] == 'd');
        check("line-scroll-10", near([sv lineScroll], 10.0, 1e-3));
        check("vertical-line-scroll-10", near([sv verticalLineScroll], 10.0, 1e-3));
        check("horizontal-line-scroll-10", near([sv horizontalLineScroll], 10.0, 1e-3));
        check("dy-minus-3-moves-30pt", near(runCase(sv, 500.0, -3), -30.0, 1e-3));
        check("dy-minus-5-moves-50pt", near(runCase(sv, 500.0, -5), -50.0, 1e-3));
        check("dy-plus-4-moves-40pt", near(runCase(sv, 500.0, 4), 40.0, 1e-3));

        printf("SCROLL_EVENT_PHASE_CHECK=%s FAILS=%d\n", g_fail == 0 ? "PASS" : "FAIL", g_fail);
        printf("SCROLL_WHEEL_DISTANCE_CHECK=%s FAILS=%d\n", g_fail == 0 ? "PASS" : "FAIL", g_fail);
        return g_fail == 0 ? 0 : 1;
    }
}
