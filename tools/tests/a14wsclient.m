/*
 * a14wsclient — tiny AppKit client for the A14 WindowServer draw gate.
 *
 * Proves the client connection contract on arm64: bootstrap_look_up of
 * com.ravynos.WindowServer, app registration, kWSWindowCreate with a client
 * shm surface, and a window that the compositor draws. The content view
 * fills one solid green rect so the host screendump can identify it.
 *
 * Markers (stdout -> serial console):
 *   A14-WSAPP-APP-FAIL       sharedApplication failed (WS not reachable)
 *   A14-WSAPP-WIN-FAIL       NSWindow creation failed
 *   A14-WSAPP-CONTENT-DRAW   content view drew into its surface
 *   A14-WSAPP-WINDOW-OK      window ordered front, stays in the run loop
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface A14ClientView : NSView
@end

@implementation A14ClientView
- (void)drawRect:(NSRect)r
{
    static int logged = 0;
    [[NSColor colorWithCalibratedRed:0.0 green:0.75 blue:0.10 alpha:1.0] setFill];
    NSRectFill(r);
    if (!logged) {
        logged = 1;
        printf("A14-WSAPP-CONTENT-DRAW\n");
        fflush(stdout);
    }
}
@end

int main(void)
{
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        if (app == nil) {
            printf("A14-WSAPP-APP-FAIL\n");
            fflush(stdout);
            return 1;
        }

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(260, 140, 360, 240)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if (win == nil) {
            printf("A14-WSAPP-WIN-FAIL\n");
            fflush(stdout);
            return 1;
        }
        [win setTitle:@"A14 Client"];

        A14ClientView *content = [[A14ClientView alloc]
            initWithFrame:NSMakeRect(0, 0, 360, 240)];
        [win setContentView:content];
        [win makeKeyAndOrderFront:nil];
        [win display];

        printf("A14-WSAPP-WINDOW-OK\n");
        fflush(stdout);
        [app run];
    }
    return 0;
}
