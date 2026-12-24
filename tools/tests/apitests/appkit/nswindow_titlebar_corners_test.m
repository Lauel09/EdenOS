/* SPDX-License-Identifier: MPL-2.0 */
/*
 * nswindow_titlebar_corners_test.m -- Stock-SDK AppKit titled window probe
 * for APP-SUBLIME-TEXT-12 (verifies rounded titlebar corners blend transparently
 * over the desktop wallpaper with zero opaque black triangular corner artifacts).
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <stdio.h>
#include <unistd.h>

@interface CornersProbeView : NSView
@end

@implementation CornersProbeView
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    [[NSColor colorWithSRGBRed:0.18 green:0.35 blue:0.55 alpha:1.0] setFill];
    NSRectFill([self bounds]);
}
@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];

        NSUInteger mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                          NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable;
        /* Placed at (240, 120, 800, 560) in AppKit bottom-left coordinates.
         * On a 1280x800 display this places the window frame at top-down
         * x=[240..1040), y=[120..680), cleanly below the menu bar and centered. */
        NSRect frame = NSMakeRect(240.0, 120.0, 800.0, 560.0);
        NSWindow *win = [[NSWindow alloc] initWithContentRect:frame
                                                    styleMask:mask
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        [win setTitle:@"APP-SUBLIME-TEXT-12 Corners Probe"];
        [win setFrame:frame display:NO];
        CornersProbeView *v = [[CornersProbeView alloc] initWithFrame:[[win contentView] bounds]];
        [v setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
        [win setContentView:v];
        [win makeKeyAndOrderFront:nil];
        [app activateIgnoringOtherApps:YES];
        [win display];

        NSRect actual = [win frame];
        printf("APP-SUBLIME-TEXT-12-WINDOW-READY x=%d y=%d w=%d h=%d\n", (int)actual.origin.x,
               (int)actual.origin.y, (int)actual.size.width, (int)actual.size.height);
        fflush(stdout);

        NSDate *deadline = [NSDate dateWithTimeIntervalSinceNow:25.0];
        while ([deadline timeIntervalSinceNow] > 0.0) {
            NSEvent *ev = [app nextEventMatchingMask:NSEventMaskAny
                                           untilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]
                                              inMode:NSDefaultRunLoopMode
                                             dequeue:YES];
            if (ev != nil) {
                [app sendEvent:ev];
            }
            [app updateWindows];
        }
        [win close];
    }
    return 0;
}
