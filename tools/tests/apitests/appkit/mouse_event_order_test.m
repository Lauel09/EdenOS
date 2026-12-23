/* SPDX-License-Identifier: MPL-2.0
 * mouse_event_order_test.m -- What an NSWindow delivers to its views for mouse events: type,
 * coordinates, button, click count, modifiers and order. The same source runs on macOS and on
 * EdenOS, and HB-GUI-interact-gate.sh compares the CHECK lines one by one.
 *
 * Events are built in this process and sent to its own window, which is transparent, behind all
 * others and deaf to real input: nothing is injected into the user's session and no permission
 * is asked for.
 *
 * Not covered: the path from hardware to the application's event queue (HID, window server,
 * coalescing, acceleration), choosing among windows, activation and first-mouse clicks,
 * +[NSEvent mouseLocation] and +[NSEvent pressedMouseButtons] (both read the real hardware),
 * and anything about a window that the user can see.
 */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

/* Apple's values. They are spelled here because older headers lack the modern names; the macOS
 * build checks each against the SDK. */
enum {
    L_DOWN = 1,
    L_UP = 2,
    R_DOWN = 3,
    R_UP = 4,
    L_DRAG = 6,
    R_DRAG = 7,
    O_DOWN = 25,
    O_UP = 26,
    O_DRAG = 27,
    MOD_SHIFT = 1 << 17,
    POLICY_PROHIBITED = 2,
};
#define MOD_MASK 0xffff0000UL
#ifndef EDEN_GUEST_BUILD
_Static_assert(L_DOWN == (int)NSEventTypeLeftMouseDown && L_UP == (int)NSEventTypeLeftMouseUp &&
                   R_DOWN == (int)NSEventTypeRightMouseDown &&
                   R_UP == (int)NSEventTypeRightMouseUp &&
                   L_DRAG == (int)NSEventTypeLeftMouseDragged &&
                   R_DRAG == (int)NSEventTypeRightMouseDragged &&
                   O_DOWN == (int)NSEventTypeOtherMouseDown &&
                   O_UP == (int)NSEventTypeOtherMouseUp &&
                   O_DRAG == (int)NSEventTypeOtherMouseDragged,
               "event types");
_Static_assert(MOD_SHIFT == NSEventModifierFlagShift &&
                   MOD_MASK == NSEventModifierFlagDeviceIndependentFlagsMask &&
                   POLICY_PROHIBITED == (int)NSApplicationActivationPolicyProhibited,
               "modifiers and policy");
#endif

static NSWindow *g_window;
static int g_index;

/* One write per line, at once: on EdenOS stdout is the shared serial console, and a crash must
 * show how far the run got. */
static void report(NSString *key, NSString *value) {
    printf("CHECK ns-%s: %s\n", key.UTF8String, value.UTF8String);
    fflush(stdout);
}

@interface ProbeView : NSView
@property (copy) NSString *tag_;
@property BOOL flipped_;
@end

@implementation ProbeView
- (BOOL)isFlipped {
    return self.flipped_;
}
- (BOOL)acceptsFirstMouse:(NSEvent *)e {
    return YES;
}

- (void)record:(NSString *)handler event:(NSEvent *)e {
    NSPoint w = e.locationInWindow;
    NSPoint l = [self convertPoint:w fromView:nil];
    /* Asked by name: a missing -buttonNumber must show as a difference, not abort the run. */
    SEL sel = NSSelectorFromString(@"buttonNumber");
    NSString *button = @"missing";
    if ([e respondsToSelector:sel]) {
        NSInteger (*get)(id, SEL) = (NSInteger (*)(id, SEL))[e methodForSelector:sel];
        button = [NSString stringWithFormat:@"%ld", (long)get(e, sel)];
    }
    report([NSString stringWithFormat:@"%02d", g_index++],
           [NSString stringWithFormat:@"%@.%@ type=%lu window=(%.2f,%.2f) view=(%.2f,%.2f) "
                                      @"button=%@ clicks=%ld mods=0x%lx",
                                      self.tag_, handler, (unsigned long)e.type, w.x, w.y, l.x, l.y,
                                      button, (long)e.clickCount,
                                      (unsigned long)(e.modifierFlags & MOD_MASK)]);
}

- (void)mouseDown:(NSEvent *)e {
    [self record:@"mouseDown" event:e];
}
- (void)mouseDragged:(NSEvent *)e {
    [self record:@"mouseDragged" event:e];
}
- (void)mouseUp:(NSEvent *)e {
    [self record:@"mouseUp" event:e];
}
- (void)rightMouseDown:(NSEvent *)e {
    [self record:@"rightMouseDown" event:e];
}
- (void)rightMouseDragged:(NSEvent *)e {
    [self record:@"rightMouseDragged" event:e];
}
- (void)rightMouseUp:(NSEvent *)e {
    [self record:@"rightMouseUp" event:e];
}
- (void)otherMouseDown:(NSEvent *)e {
    [self record:@"otherMouseDown" event:e];
}
- (void)otherMouseDragged:(NSEvent *)e {
    [self record:@"otherMouseDragged" event:e];
}
- (void)otherMouseUp:(NSEvent *)e {
    [self record:@"otherMouseUp" event:e];
}
@end

static NSEvent *mouse_for(NSInteger window, int type, CGFloat x, CGFloat y, NSInteger clicks,
                          NSEventModifierFlags mods) {
    static NSInteger number;
    return [NSEvent mouseEventWithType:(NSEventType)type
                              location:NSMakePoint(x, y)
                         modifierFlags:mods
                             timestamp:NSProcessInfo.processInfo.systemUptime
                          windowNumber:window
                               context:nil
                           eventNumber:++number
                            clickCount:clicks
                              pressure:(type == L_UP ? 0 : 1)];
}

/* The delivery checks use window number 0 and hand each event to the window themselves, so that
 * they do not depend on the lookup that the last check covers. */
static NSEvent *mouse(int type, CGFloat x, CGFloat y, NSInteger clicks, NSEventModifierFlags mods) {
    return mouse_for(0, type, x, y, clicks, mods);
}

static ProbeView *probe(NSString *tag, NSRect frame, BOOL flipped) {
    ProbeView *v = [[ProbeView alloc] initWithFrame:frame];
    v.tag_ = tag;
    v.flipped_ = flipped;
    return v;
}

int main(void) {
    @autoreleasepool {
        alarm(30);
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:POLICY_PROHIBITED];
        g_window = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 400, 300)
                                               styleMask:NSWindowStyleMaskTitled
                                                 backing:NSBackingStoreBuffered
                                                   defer:NO];
        ProbeView *root = probe(@"root", NSMakeRect(0, 0, 400, 300), NO);
        ProbeView *plain = probe(@"plain", NSMakeRect(20, 20, 160, 120), NO);
        ProbeView *flip = probe(@"flipped", NSMakeRect(200, 100, 160, 120), YES);
        [root addSubview:plain];
        [root addSubview:flip];
        g_window.contentView = root;
        /* AppKit delivers nothing to a window that was never ordered in. A transparent one,
         * behind all others, that takes no real input cannot be seen or clicked. */
        g_window.alphaValue = 0.0;
        g_window.ignoresMouseEvents = YES;
        [g_window orderBack:nil];
        report(@"window-has-number", g_window.windowNumber > 0 ? @"1" : @"0");

        /* A left drag that leaves the view it started in stays with that view. */
        [g_window sendEvent:mouse(L_DOWN, 30, 40, 1, 0)];
        [g_window sendEvent:mouse(L_DRAG, 31, 40, 1, 0)];
        [g_window sendEvent:mouse(L_DRAG, 250, 150, 1, 0)];
        [g_window sendEvent:mouse(L_UP, 250, 150, 1, 0)];
        /* Flipped coordinates, a double click and a modifier. */
        [g_window sendEvent:mouse(L_DOWN, 210.5, 110.25, 1, 0)];
        [g_window sendEvent:mouse(L_UP, 210.5, 110.25, 1, 0)];
        [g_window sendEvent:mouse(L_DOWN, 210.5, 110.25, 2, MOD_SHIFT)];
        [g_window sendEvent:mouse(L_UP, 210.5, 110.25, 2, MOD_SHIFT)];
        /* The right and middle buttons have their own handlers. */
        [g_window sendEvent:mouse(R_DOWN, 190, 10, 1, 0)];
        [g_window sendEvent:mouse(R_DRAG, 30, 30, 1, 0)];
        [g_window sendEvent:mouse(R_UP, 30, 30, 1, 0)];
        [g_window sendEvent:mouse(O_DOWN, 60, 60, 1, 0)];
        [g_window sendEvent:mouse(O_DRAG, 61, 60, 1, 0)];
        [g_window sendEvent:mouse(O_UP, 61, 60, 1, 0)];
        report(@"sent-delivered", [NSString stringWithFormat:@"%d", g_index]);

        /* The application's queue keeps posting order. Only types are compared: macOS rewrites a
         * posted event's location from the window's place on the screen. */
        const int order[] = {L_DOWN, L_DRAG, L_UP, R_DOWN, R_UP};
        for (int i = 0; i < 5; i++)
            [NSApp postEvent:mouse(order[i], 40 + i, 50 + i, 1, 0) atStart:NO];
        NSMutableArray *got = [NSMutableArray array];
        NSDate *until = [NSDate dateWithTimeIntervalSinceNow:2.0];
        NSEventMask mask = (1ULL << L_DOWN) | (1ULL << L_DRAG) | (1ULL << L_UP) | (1ULL << R_DOWN) |
                           (1ULL << R_UP);
        while (got.count < 5) {
            NSEvent *e = [NSApp nextEventMatchingMask:mask
                                            untilDate:until
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES];
            if (!e)
                break;
            [got addObject:[NSString stringWithFormat:@"%lu", (unsigned long)e.type]];
        }
        report(@"queue-order", [got componentsJoinedByString:@","]);

        /* Last: an event made for a window number must know its window. */
        NSEvent *named = mouse_for(g_window.windowNumber, L_DOWN, 30, 40, 1, 0);
        report(@"event-window", named.window == g_window ? @"the window" : @"another");
        report(@"event-window-number",
               named.windowNumber == g_window.windowNumber ? @"same" : @"other");

        printf("NSEVENT-DONE\n");
        fflush(stdout);
    }
    return 0;
}
