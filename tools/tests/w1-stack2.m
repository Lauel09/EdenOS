/* W1 gate 2 app B: solid-blue window overlapping app A, moved mid-run. */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface W1BlueView : NSView
@end
@implementation W1BlueView
- (void)drawRect:(NSRect)r {
    [[NSColor colorWithCalibratedRed:0 green:0 blue:1 alpha:1] setFill];
    NSRectFill(r);
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(450, 300, 300, 200)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered defer:NO];
        if (win == nil) { printf("W1S2-FAIL\n"); return 1; }
        W1BlueView *v = [[W1BlueView alloc] initWithFrame:NSMakeRect(0,0,300,200)];
        [win setContentView:v];
        [win makeKeyAndOrderFront:nil];
        [win display];
        printf("W1S2-READY\n"); fflush(stdout);
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:22]];
        [win setFrameOrigin:NSMakePoint(820, 300)];
        printf("W1S2-MOVED\n"); fflush(stdout);
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:28]];
        printf("W1S2-DONE\n"); fflush(stdout);
    }
    return 0;
}
