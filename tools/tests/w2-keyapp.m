/*
 * w2-keyapp - gate 3 probe: log every keyDown: the app receives.
 *
 * Build for the guest with the ravynOS toolchain (w2-build-keyapp.sh) and on
 * the Mac host with clang -framework AppKit.  The two logs of
 *   KEY code=0x.. chars=..
 * must match for the same physical keys (a, Shift+a, Return, Left).
 *
 * Uses W1's NSRunLoop app shape (the merged AppKit's [NSApplication run]
 * delegate path is not what the compositor gate exercises).
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface W2KeyView : NSView
@end

@implementation W2KeyView
- (void)keyDown:(NSEvent *)event
{
    const char *chars = [[event characters] UTF8String];
    printf("KEY code=0x%02x chars=%s\n",
           (unsigned)[event keyCode], chars ? chars : "");
    fflush(stdout);
}

- (BOOL)acceptsFirstResponder
{
    return YES;
}
@end

int main(void)
{
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(100, 100, 400, 300)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        W2KeyView *view = [[W2KeyView alloc] initWithFrame:NSMakeRect(0, 0, 400, 300)];
        [win setContentView:view];
        [win makeKeyAndOrderFront:nil];
        [win display];
        printf("W2KEYAPP-READY\n");
        fflush(stdout);
        [[NSRunLoop currentRunLoop]
            runUntilDate:[NSDate dateWithTimeIntervalSinceNow:45]];
        printf("W2KEYAPP-DONE\n");
        fflush(stdout);
    }
    return 0;
}
