/*
 * B2-scrollapp - guest probe for AppKit scroll-wheel routing.
 *
 * A bare NSRunLoop does not drain NSDisplay; pump nextEventMatchingMask: ->
 * sendEvent: explicitly (the AppKit dispatch path).  The custom view logs
 * every scrollWheel: it receives, including the SDK 10.7 scroll API
 * (scrollingDeltaY, hasPreciseScrollingDeltas, phase).  Build with the ravyn
 * toolchain (B2-build-scrollapp.sh) and boot with B2-scroll.sh, which injects
 * QMP wheel-up/wheel-down and checks the sign against the host (A2: wheel-up
 * -> +deltaY).
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface B2ScrollView : NSView
@end

@implementation B2ScrollView
- (void)scrollWheel:(NSEvent *)event
{
    printf("scrollWheel deltaY=%+.1f deltaX=%+.1f precise=%d phase=%lu "
           "sdY=%.1f sdX=%.1f type=%d\n",
           [event deltaY], [event deltaX],
           (int)[event hasPreciseScrollingDeltas],
           (unsigned long)[event phase],
           [event scrollingDeltaY], [event scrollingDeltaX],
           (int)[event type]);
    fflush(stdout);
}
- (BOOL)acceptsFirstResponder { return YES; }
@end

@interface B2Pump : NSObject
@end

@implementation B2Pump
- (void)pump:(NSTimer *)t
{
    NSEvent *e;
    static int logged = 0;
    if (!logged) {
        printf("B2PUMP main=%p key=%p\n", [NSApp mainWindow], [NSApp keyWindow]);
        fflush(stdout);
        logged = 1;
    }
    while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask
                                   untilDate:[NSDate date]
                                      inMode:NSDefaultRunLoopMode
                                     dequeue:YES]) != nil) {
        printf("B2PUMP type=%d win=%ld\n", (int)[e type], (long)[e windowNumber]);
        fflush(stdout);
        [NSApp sendEvent:e];
    }
}
- (void)stop:(NSTimer *)t
{
    printf("B2SCROLL-DONE\n");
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
        B2ScrollView *view = [[B2ScrollView alloc]
            initWithFrame:NSMakeRect(0, 0, 400, 300)];
        [win setContentView:view];
        [win makeFirstResponder:view];
        [win makeKeyAndOrderFront:nil];
        [win display];

        printf("B2SCROLL-READY\n");
        fflush(stdout);

        B2Pump *pump = [[B2Pump alloc] init];
        [NSTimer scheduledTimerWithTimeInterval:0.05 target:pump
            selector:@selector(pump:) userInfo:nil repeats:YES];
        [NSTimer scheduledTimerWithTimeInterval:75 target:pump
            selector:@selector(stop:) userInfo:nil repeats:NO];
        [[NSRunLoop currentRunLoop]
            runUntilDate:[NSDate dateWithTimeIntervalSinceNow:80]];
        printf("B2SCROLL-DONE\n");
        fflush(stdout);
    }
    return 0;
}
