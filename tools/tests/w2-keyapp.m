/*
 * w2-keyapp - gate 3 probe: log every key/mouse/scroll event the app receives.
 *
 * Build for the guest with the ravynOS toolchain (w2-build-keyapp.sh) and on
 * the Mac host with clang -framework AppKit.  The logs must match for the same
 * physical input (a, Shift+a, Return, Left; clicks; wheel).
 *
 * A bare NSRunLoop does not drain the NSDisplay event queue, which is why the
 * earlier probe saw no keyDown:.  [NSApp run] cannot be used here because the
 * guest AppKit's finishLaunching/menu path crashes.  Instead an NSTimer pumps
 * nextEventMatchingMask: -> sendEvent: explicitly, the same dispatch path a
 * real NSApplicationMain app drives.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface W2KeyView : NSView
{
    BOOL didDrag;   /* Z1: keep drag-release distinct from Y1's click markers */
}
@end

@implementation W2KeyView
- (void)keyDown:(NSEvent *)event
{
    const char *chars = [[event characters] UTF8String];
    const char *ig = [[event charactersIgnoringModifiers] UTF8String];
    printf("KEY code=0x%02x chars=%s\n",
           (unsigned)[event keyCode], chars ? chars : "");
    printf("KEYFULL code=0x%02x chars=%s charsIg=%s mods=0x%lx\n",
           (unsigned)[event keyCode], chars ? chars : "", ig ? ig : "",
           (unsigned long)[event modifierFlags]);
    fflush(stdout);
}

- (void)mouseDown:(NSEvent *)event
{
    NSPoint p = [event locationInWindow];
    printf("MOUSE down loc=%.1f,%.1f click=%d\n", p.x, p.y,
           (int)[event clickCount]);
    fflush(stdout);
}

- (void)mouseUp:(NSEvent *)event
{
    NSPoint p = [event locationInWindow];
    printf("MOUSE %s loc=%.1f,%.1f click=%d\n",
           didDrag ? "dragup" : "up", p.x, p.y, (int)[event clickCount]);
    didDrag = NO;
    fflush(stdout);
}

/* Z1: right-click and drag probes (backlog item 3). */
- (void)rightMouseDown:(NSEvent *)event
{
    NSPoint p = [event locationInWindow];
    printf("MOUSE right down loc=%.1f,%.1f click=%d\n", p.x, p.y,
           (int)[event clickCount]);
    fflush(stdout);
}

- (void)rightMouseUp:(NSEvent *)event
{
    NSPoint p = [event locationInWindow];
    printf("MOUSE right up loc=%.1f,%.1f click=%d\n", p.x, p.y,
           (int)[event clickCount]);
    fflush(stdout);
}

- (void)mouseDragged:(NSEvent *)event
{
    NSPoint p = [event locationInWindow];
    didDrag = YES;
    printf("MOUSE drag loc=%.1f,%.1f dx=%.1f dy=%.1f\n", p.x, p.y,
           [event deltaX], [event deltaY]);
    fflush(stdout);
}

- (void)scrollWheel:(NSEvent *)event
{
    printf("SCROLL dx=%.1f dy=%.1f\n", [event deltaX], [event deltaY]);
    fflush(stdout);
}

- (BOOL)acceptsFirstResponder
{
    return YES;
}
@end

@interface W2Pump : NSObject
@end

@implementation W2Pump
- (void)pump:(NSTimer *)t
{
    NSEvent *e;
    static int logged = 0;
    if (!logged) {
        printf("PUMP main=%p key=%p\n", [NSApp mainWindow], [NSApp keyWindow]);
        fflush(stdout);
        logged = 1;
    }
    while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask
                                   untilDate:[NSDate date]
                                      inMode:NSDefaultRunLoopMode
                                     dequeue:YES]) != nil) {
        printf("PUMP type=%d win=%ld\n", (int)[e type], (long)[e windowNumber]);
        fflush(stdout);
        [NSApp sendEvent:e];
    }
}
- (void)stop:(NSTimer *)t
{
    printf("W2KEYAPP-DONE\n");
    fflush(stdout);
    exit(0);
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
        [win makeFirstResponder:view];
        [win makeKeyAndOrderFront:nil];
        [win display];

        printf("W2KEYAPP-READY\n");
        fflush(stdout);

        W2Pump *pump = [[W2Pump alloc] init];
        [NSTimer scheduledTimerWithTimeInterval:0.05 target:pump
            selector:@selector(pump:) userInfo:nil repeats:YES];
        [NSTimer scheduledTimerWithTimeInterval:55 target:pump
            selector:@selector(stop:) userInfo:nil repeats:NO];
        [[NSRunLoop currentRunLoop]
            runUntilDate:[NSDate dateWithTimeIntervalSinceNow:60]];
        printf("W2KEYAPP-DONE\n");
        fflush(stdout);
    }
    return 0;
}
