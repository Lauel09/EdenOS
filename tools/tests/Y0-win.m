/*
 * Y0 window gate app: reproduce the titled-window crash, check the main
 * display ID, and exercise title text / close / key / move / resize.
 * Prints markers on the serial console so xnu-boot can key screendumps on them.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#import <CoreGraphics/CGDirectDisplay.h>
#include <stdio.h>
#include <unistd.h>

@interface Y0ColorView : NSView
@end
@implementation Y0ColorView
- (void)drawRect:(NSRect)r {
    [[NSColor colorWithCalibratedRed:0.0 green:1.0 blue:0.0 alpha:1.0] setFill];
    NSRectFill(r);
}
@end

static void dumpDisplays(void) {
    CGDirectDisplayID main = CGMainDisplayID();
    printf("Y0-MAIN-DISPLAY=%u\n", (unsigned)main);
    CGDirectDisplayID list[8];
    uint32_t count = 0;
    CGError e = CGGetOnlineDisplayList(8, list, &count);
    printf("Y0-DISPLAY-LIST err=%d count=%u", (int)e, (unsigned)count);
    for (uint32_t i = 0; i < count && i < 8; ++i)
        printf(" %u", (unsigned)list[i]);
    printf("\n");
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        dumpDisplays();

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(450, 300, 300, 200)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if (win == nil) { printf("Y0-WIN-FAIL nil\n"); fflush(stdout); return 1; }
        Y0ColorView *view = [[Y0ColorView alloc]
            initWithFrame:NSMakeRect(0, 0, 300, 200)];
        [win setContentView:view];

        /* Item 0a: the known SIGSEGV happens after setTitle:'s modify RPC.
         * Print around it so a crash is unambiguous. */
        [win setTitle:@"Y0 Window"];
        printf("Y0-TITLE-SET\n"); fflush(stdout);

        printf("Y0-PRE-KEY\n"); fflush(stdout);
        [win makeKeyAndOrderFront:nil];
        printf("Y0-POST-KEY\n"); fflush(stdout);
        [win display];
        printf("Y0-POST-DISPLAY\n"); fflush(stdout);
        printf("Y0-APPKIT-WIN-OK\n"); fflush(stdout);
        sleep(6);
        printf("Y0-APPKIT-WIN-DONE\n"); fflush(stdout);
    }
    return 0;
}
