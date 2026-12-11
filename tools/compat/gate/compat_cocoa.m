// compat_cocoa -- A15 host-SDK-built Cocoa app (window gate shared with A14).
//
// Same API surface as A14's a14wsclient (which is built against our SDK),
// but compiled here with the real macOS SDK so every class/selector the
// binary needs is Apple's. The compositor must draw the green content view.
// Markers: A15-COCOA-APP-OK, A15-COCOA-WIN-OK, A15-COCOA-DRAW-OK,
// A15-COCOA-WINDOW-OK (ordered front, entering the run loop).
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface A15ClientView : NSView
@end

@implementation A15ClientView
- (void)drawRect:(NSRect)r
{
    static int logged = 0;
    [[NSColor colorWithCalibratedRed:0.05 green:0.75 blue:0.15 alpha:1.0]
        setFill];
    NSRectFill(r);
    if (!logged) {
        logged = 1;
        printf("A15-COCOA-DRAW-OK\n");
        fflush(stdout);
    }
}
@end

int main(void)
{
    @autoreleasepool {
        printf("A15-COCOA-START\n");
        fflush(stdout);
        NSApplication *app = [NSApplication sharedApplication];
        if (app == nil) {
            printf("A15-COCOA-APP-FAIL\n");
            fflush(stdout);
            return 1;
        }
        printf("A15-COCOA-APP-OK\n");
        fflush(stdout);

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(300, 160, 320, 220)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if (win == nil) {
            printf("A15-COCOA-WIN-FAIL\n");
            fflush(stdout);
            return 1;
        }
        [win setTitle:@"A15 Cocoa"];
        printf("A15-COCOA-WIN-OK\n");
        fflush(stdout);

        A15ClientView *content =
            [[A15ClientView alloc] initWithFrame:NSMakeRect(0, 0, 320, 220)];
        [win setContentView:content];
        [win makeKeyAndOrderFront:nil];
        [win display];

        printf("A15-COCOA-WINDOW-OK\n");
        fflush(stdout);
        [app run];
    }
    return 0;
}
