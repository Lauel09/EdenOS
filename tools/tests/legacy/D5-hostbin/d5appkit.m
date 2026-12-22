/*
 * d5appkit.m -- the AppKit member of the D5 host-binary suite.
 * Built on the host with Apple's SDK for x86_64 and run unchanged in the
 * guest as /Applications/D5HostApp.app.  Opens a real NSWindow with a green
 * NSView (checkable with tools/fbcheck.py) and terminates itself after 6 s
 * so a single boot can capture the framebuffer.
 */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface D5View : NSView
@end
@implementation D5View
- (void)drawRect:(NSRect)r
{
    [[NSColor greenColor] setFill];
    NSRectFill(r);
}
@end

@interface D5Delegate : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) NSWindow *window;
@end
@implementation D5Delegate
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    (void)note;
    printf("D5P:appkit:launch\n"); fflush(stdout);
    NSRect frame = NSMakeRect(450, 300, 300, 200);
    self.window = [[NSWindow alloc] initWithContentRect:frame
                                              styleMask:NSWindowStyleMaskTitled
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    D5View *v = [[D5View alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
    [self.window setContentView:v];
    [self.window makeKeyAndOrderFront:nil];
    [self.window display];
    printf("D5P:appkit:window-ok\n"); fflush(stdout);
    [self performSelector:@selector(d5quit) withObject:nil afterDelay:6.0];
}
- (void)d5quit
{
    printf("D5P:appkit:quit\n"); fflush(stdout);
    [NSApp terminate:nil];
}
@end

int main(void)
{
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        D5Delegate *delegate = [D5Delegate new];
        [app setDelegate:delegate];
        [app run];
        printf("D5P:appkit:exit\n"); fflush(stdout);
    }
    return 0;
}
