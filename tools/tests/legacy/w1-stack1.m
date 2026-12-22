/* W1 gate 2 app A: solid-green window, ordered front mid-run. */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface W1GreenView : NSView
@end
@implementation W1GreenView
- (void)drawRect:(NSRect)r {
    [[NSColor colorWithCalibratedRed:0 green:1 blue:0 alpha:1] setFill];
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
        if (win == nil) { printf("W1S1-FAIL\n"); return 1; }
        W1GreenView *v = [[W1GreenView alloc] initWithFrame:NSMakeRect(0,0,300,200)];
        [win setContentView:v];
        [win makeKeyAndOrderFront:nil];
        [win display];
        printf("W1S1-READY\n"); fflush(stdout);
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:14]];
        [win orderFront:nil];
        printf("W1S1-FRONT\n"); fflush(stdout);
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:36]];
        printf("W1S1-DONE\n"); fflush(stdout);
    }
    return 0;
}
