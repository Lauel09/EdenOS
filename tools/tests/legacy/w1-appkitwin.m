/*
 * w1-appkitwin — W1 D16 gate: an AppKit app connects to WindowServer, creates
 * a solid-green NSWindow and lets the compositor draw it.  The host gate
 * checks the pixels via --screendump/ fbcheck.  Prints markers on the serial
 * console so xnu-boot can key a screendump on them.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface W1ColorView : NSView
@end
@implementation W1ColorView
- (void)drawRect:(NSRect)r {
    /* Pure green: byte-order symmetric enough for the fbcheck region test. */
    [[NSColor colorWithCalibratedRed:0.0 green:1.0 blue:0.0 alpha:1.0] setFill];
    NSRectFill(r);
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(450, 300, 300, 200)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if (win == nil) {
            printf("W1-APPKIT-WIN-FAIL no window\n");
            return 1;
        }
        W1ColorView *view = [[W1ColorView alloc]
            initWithFrame:NSMakeRect(0, 0, 300, 200)];
        [win setContentView:view];
        [win makeKeyAndOrderFront:nil];
        [win display];
        printf("W1-APPKIT-WIN-OK\n");
        fflush(stdout);
        [[NSRunLoop currentRunLoop]
            runUntilDate:[NSDate dateWithTimeIntervalSinceNow:25]];
        printf("W1-APPKIT-WIN-DONE\n");
        fflush(stdout);
    }
    return 0;
}
