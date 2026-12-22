/*
 * A0 item 4 probe: drive the public CoreGraphics cursor entry points and
 * report their return codes plus when each state is settled, so a gate can
 * screendump hidden / warped / shown states.  Apple: CGDirectDisplay.h
 * CGDisplayHideCursor, CGDisplayShowCursor, CGWarpMouseCursorPosition.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static void say(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    printf("\n"); fflush(stdout);
}

@interface A0Probe : NSObject {
    NSWindow *_win;
    CGDirectDisplayID _display;
    NSTimer *_timer;
    int _step;
}
@end

@implementation A0Probe
- (id)initWithWindow:(NSWindow *)w {
    self = [super init];
    if(self) {
        _win = w;
        _display = CGMainDisplayID();
        _step = 0;
    }
    return self;
}
- (void)setTimer:(NSTimer *)t { _timer = t; }

- (void)tick:(NSTimer *)t {
    CGError ret;
    switch(_step++) {
        case 0:
            ret = CGDisplayHideCursor(_display);
            say("A0P-HIDE-RET=%d", (int)ret);
            break;
        case 1:
            say("A0P-HIDDEN");
            break;
        case 2:
            ret = CGWarpMouseCursorPosition(CGPointMake(900, 600));
            say("A0P-WARP-RET=%d", (int)ret);
            break;
        case 3:
            say("A0P-WARPED");
            break;
        case 4:
            ret = CGDisplayShowCursor(_display);
            say("A0P-SHOW-RET=%d", (int)ret);
            break;
        case 5:
            say("A0P-SHOWN");
            break;
        default:
            say("A0P-DONE");
            [_timer invalidate];
            exit(0);
    }
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(60, 60, 240, 180)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered defer:NO];
        [win setTitle:@"A0 cursor probe"];
        [win makeKeyAndOrderFront:nil];
        [win display];

        A0Probe *p = [[A0Probe alloc] initWithWindow:win];
        [p setTimer:[NSTimer scheduledTimerWithTimeInterval:2.0 target:p
                        selector:@selector(tick:) userInfo:nil repeats:YES]];
        say("A0P-READY");
        [NSApp run];
    }
    return 0;
}
