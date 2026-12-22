/*
 * E9-window-hostcap -- host-side reference for the d5appkit window.
 * Draws exactly what tools/tests/D5-hostbin/d5appkit.m draws (green NSView,
 * same content rect), but prints its CG window number so screencapture -l can
 * capture the window on the host.  Built with Apple's SDK only; never staged
 * into the guest and never committed as a binary.
 */
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface E9View : NSView
@end
@implementation E9View
- (void)drawRect:(NSRect)r
{
    [[NSColor greenColor] setFill];
    NSRectFill(r);
}
@end

@interface E9Delegate : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) NSWindow *window;
@end
@implementation E9Delegate
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    (void)note;
    NSRect frame = NSMakeRect(450, 300, 300, 200);
    self.window = [[NSWindow alloc] initWithContentRect:frame
                                               styleMask:NSWindowStyleMaskTitled
                                                 backing:NSBackingStoreBuffered
                                                   defer:NO];
    E9View *v = [[E9View alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
    [self.window setContentView:v];
    [self.window makeKeyAndOrderFront:nil];
    [self.window display];
    printf("E9-HOST-WINID=%lu\n", (unsigned long)[self.window windowNumber]);
    fflush(stdout);
    [self performSelector:@selector(e9quit) withObject:nil afterDelay:20.0];
}
- (void)e9quit
{
    [NSApp terminate:nil];
}
@end

int main(void)
{
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        E9Delegate *delegate = [E9Delegate new];
        [app setDelegate:delegate];
        [app activateIgnoringOtherApps:YES];
        [app run];
    }
    return 0;
}
