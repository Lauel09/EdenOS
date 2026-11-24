/*
 * C1-scrollprobe - first-responder scroll-wheel probe.
 *
 * The probe's OWN view implements scrollWheel: and logs the event.  It is made
 * the window's first responder and accepts first responder, so an AppKit
 * sendEvent: dispatch must reach this view directly (B2 next step 3),
 * demonstrating first-responder delivery rather than the pass-up chain.
 * QMP wheel-up/wheel-down deltaY sign is compared with the host (A2: up +).
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

@interface C1ScrollView : NSView
@end

@implementation C1ScrollView
- (void)scrollWheel:(NSEvent *)event
{
    printf("C1SCROLL view scrollWheel deltaY=%+.1f deltaX=%+.1f "
           "precise=%d phase=%lu sdY=%.1f sdX=%.1f type=%d\n",
           [event deltaY], [event deltaX],
           (int)[event hasPreciseScrollingDeltas],
           (unsigned long)[event phase],
           [event scrollingDeltaY], [event scrollingDeltaX],
           (int)[event type]);
    fflush(stdout);
}
- (BOOL)acceptsFirstResponder { return YES; }
@end

@interface C1Pump : NSObject
@end

@implementation C1Pump
- (void)pump:(NSTimer *)t
{
    NSEvent *e;
    while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask
                                   untilDate:[NSDate date]
                                      inMode:NSDefaultRunLoopMode
                                     dequeue:YES]) != nil) {
        [NSApp sendEvent:e];
    }
}
- (void)stop:(NSTimer *)t
{
    printf("C1SCROLL-DONE\n");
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
        C1ScrollView *view = [[C1ScrollView alloc]
            initWithFrame:NSMakeRect(0, 0, 400, 300)];
        [win setContentView:view];
        [win makeKeyAndOrderFront:nil];
        [win makeFirstResponder:view];
        printf("C1SCROLL-FIRST=%s\n",
               [[win firstResponder] isEqual:view] ? "YES" : "NO");

        [win display];
        printf("C1SCROLL-READY\n");
        fflush(stdout);

        C1Pump *pump = [[C1Pump alloc] init];
        [NSTimer scheduledTimerWithTimeInterval:0.05 target:pump
            selector:@selector(pump:) userInfo:nil repeats:YES];
        [NSTimer scheduledTimerWithTimeInterval:75 target:pump
            selector:@selector(stop:) userInfo:nil repeats:NO];
        [[NSRunLoop currentRunLoop]
            runUntilDate:[NSDate dateWithTimeIntervalSinceNow:80]];
        printf("C1SCROLL-DONE\n");
        fflush(stdout);
    }
    return 0;
}
