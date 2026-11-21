/*
 * Y0 operations gate: exercise close, key/main appearance, API move and
 * resize on two titled AppKit windows.  Each phase prints a marker that the
 * host keys a screendump on.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

@interface Y0GreenView : NSView
@end
@implementation Y0GreenView
- (void)drawRect:(NSRect)r {
    [[NSColor colorWithCalibratedRed:0.0 green:1.0 blue:0.0 alpha:1.0] setFill];
    NSRectFill(r);
}
@end

@interface Y0BlueView : NSView
@end
@implementation Y0BlueView
- (void)drawRect:(NSRect)r {
    [[NSColor colorWithCalibratedRed:0.0 green:0.0 blue:1.0 alpha:1.0] setFill];
    NSRectFill(r);
}
@end

/* The monitor's screendump takes several seconds to be serviced; give each
 * phase enough time that the dump is captured before the next phase starts. */
#define MARK(s) do { printf("%s\n", (s)); fflush(stdout); \
    [[NSRunLoop currentRunLoop] runUntilDate: \
        [NSDate dateWithTimeIntervalSinceNow:8]]; } while (0)

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        NSWindow *a = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(100, 300, 300, 200)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered defer:NO];
        [a setContentView:[[Y0GreenView alloc] initWithFrame:NSMakeRect(0,0,300,200)]];
        [a setTitle:@"Window A"];
        [a makeKeyAndOrderFront:nil];
        [a display];

        NSWindow *b = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(500, 300, 300, 200)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered defer:NO];
        [b setContentView:[[Y0BlueView alloc] initWithFrame:NSMakeRect(0,0,300,200)]];
        /* Apple: under ARC the app owns the window; releasedWhenClosed must
         * be NO or -close's autorelease balances the strong local twice. */
        [b setReleasedWhenClosed:NO];
        [b setTitle:@"Window B"];
        [b makeKeyAndOrderFront:nil];
        [b display];

        MARK("Y0-OPS-BASE");     /* A inactive (gray buttons), B active */

        [a setFrameOrigin:NSMakePoint(100, 100)];
        [a display];
        MARK("Y0-OPS-MOVED");    /* A moved down */

        [b setFrame:NSMakeRect(500, 300, 400, 260) display:YES];
        MARK("Y0-OPS-RESIZED");  /* B enlarged */

        [b performClose:nil];
        MARK("Y0-OPS-CLOSED");   /* B gone, background repainted */

        printf("Y0-OPS-DONE\n"); fflush(stdout);
        [[NSRunLoop currentRunLoop] runUntilDate:
            [NSDate dateWithTimeIntervalSinceNow:2]];
        printf("Y0-POST-FINAL-RUN\n"); fflush(stdout);
    }
    return 0;
}
