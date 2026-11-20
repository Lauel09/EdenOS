/*
 * w2-keyapp - gate 3 probe: log every keyDown: the app receives.
 *
 * Build for the guest with the ravynOS toolchain (w2-build-keyapp.sh) and on
 * the Mac host with clang -framework AppKit.  The two logs of
 *   KEY code=0x.. chars=..
 * must match for the same physical keys (a, Shift+a, Return, Left).
 */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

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

@interface W2AppDelegate : NSObject <NSApplicationDelegate>
{
    NSWindow *_window;
}
@end

@implementation W2AppDelegate
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    _window = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(100, 100, 400, 300)
                  styleMask:NSTitledWindowMask
                    backing:NSBackingStoreBuffered
                      defer:NO];
    W2KeyView *view = [[W2KeyView alloc] initWithFrame:[_window contentRectForFrameRect:[_window frame]]];
    [_window setContentView:view];
    [_window makeKeyAndOrderFront:nil];
    [NSTimer scheduledTimerWithTimeInterval:25.0
                                     target:NSApp
                                   selector:@selector(terminate:)
                                   userInfo:nil
                                    repeats:NO];
    printf("W2KEYAPP-READY\n");
    fflush(stdout);
}
@end

int main(void)
{
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        W2AppDelegate *delegate = [W2AppDelegate new];
        [app setDelegate:delegate];
        [app run];
    }
    return 0;
}
