/*
 * B2 item 3 probe: a NON-frontmost process calls the public CG cursor entry
 * points.  It deliberately does NOT call [NSApplication sharedApplication]:
 * WindowServer makes a newly registered app curApp, so registering would
 * defeat the background test.  Foundation is linked only because CoreGraphics'
 * RPC transport uses NSBundle.  A separate windowed app (w2-keyapp) owns
 * curApp.  Apple (host probe) returns 0 from hide/show regardless.
 */
#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>

static void say(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    printf("\n"); fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        usleep(500000);
        CGDirectDisplayID d = CGMainDisplayID();
        say("B2BG-HIDE-RET=%d", (int)CGDisplayHideCursor(d));
        say("B2BG-WARP-RET=%d", (int)CGWarpMouseCursorPosition(CGPointMake(700, 500)));
        say("B2BG-SHOW-RET=%d", (int)CGDisplayShowCursor(d));
        say("B2BG-DONE");
    }
    return 0;
}
