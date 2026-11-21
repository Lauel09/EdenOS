/*
 * Y9-host-appkit.m -- minimal genuine Cocoa app built on the HOST with
 * Apple's SDK/toolchain for x86_64, packaged as a .app with Info.plist and
 * copied into the guest unchanged (M5 item 3).
 *
 * NSApplication, one NSWindow, and a coloured NSView; it prints markers to
 * stdout and terminates itself after 10 seconds so a single boot can capture
 * a screendump.  No ravyn headers, no ravyn SDK.
 */
#import <AppKit/AppKit.h>

#include <stdio.h>

@interface Y9ColoredView : NSView
@end

@implementation Y9ColoredView
- (void)drawRect:(NSRect)dirtyRect
{
    [[NSColor greenColor] setFill];
    NSRectFill(dirtyRect);
}
@end

@interface Y9AppDelegate : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) NSWindow *window;
@end

@implementation Y9AppDelegate
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    (void)note;
    printf("Y9APP-BEGIN-%d\n", 6 * 7);
    fflush(stdout);

    /* W1's known-good green-window region (fbcheck 500,340,120,120). */
    NSRect frame = NSMakeRect(450, 300, 300, 200);
    self.window = [[NSWindow alloc] initWithContentRect:frame
                                              styleMask:NSWindowStyleMaskTitled
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    Y9ColoredView *view = [[Y9ColoredView alloc]
                          initWithFrame:NSMakeRect(0, 0, 300, 200)];
    [self.window setContentView:view];
    [self.window makeKeyAndOrderFront:nil];
    [self.window display];
    printf("Y9APP-WINDOW-OK\n");
    fflush(stdout);

    [self performSelector:@selector(y9quit) withObject:nil afterDelay:10.0];
}

- (void)y9quit
{
    printf("Y9APP-QUIT-%d\n", 4 * 8);
    fflush(stdout);
    [NSApp terminate:nil];
}
@end

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        Y9AppDelegate *delegate = [Y9AppDelegate new];
        [app setDelegate:delegate];
        printf("Y9APP-LAUNCH-%d\n", 3 * 9);
        fflush(stdout);
        [app run];
        printf("Y9APP-EXIT\n");
        fflush(stdout);
    }
    return 0;
}
