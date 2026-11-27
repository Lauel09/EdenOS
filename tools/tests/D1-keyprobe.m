/*
 * D1-keyprobe.m - guest probe for WindowServer NSEvent field parity.
 *
 * Logs codepoints as ASCII hex instead of UTF-8 bytes: the ravyn serial
 * console is 7-bit and mangles bytes >= 0x80, which would hide whether the
 * guest really produced U+00E5 / U+F7xx function-key characters.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

static void hexstring(NSString *s)
{
    NSUInteger n = [s length];
    for (NSUInteger i = 0; i < n; i++)
        printf("%04X", (unsigned)[s characterAtIndex:i]);
    if (n == 0)
        printf("-");
}

@interface D1KeyView : NSView
@end
@implementation D1KeyView
- (void)keyDown:(NSEvent *)event
{
    printf("D1KEY code=0x%02x chars=", (unsigned)[event keyCode]);
    hexstring([event characters]);
    printf(" charsIg=");
    hexstring([event charactersIgnoringModifiers]);
    printf(" mods=0x%lx\n", (unsigned long)[event modifierFlags]);
    fflush(stdout);
}
- (BOOL)acceptsFirstResponder { return YES; }
@end

@interface D1Pump : NSObject
@end
@implementation D1Pump
- (void)pump:(NSTimer *)t
{
    NSEvent *e;
    while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask
                                   untilDate:[NSDate date]
                                      inMode:NSDefaultRunLoopMode
                                     dequeue:YES]) != nil)
        [NSApp sendEvent:e];
}
- (void)stop:(NSTimer *)t
{
    printf("D1KEY-STOP-%d\n", 6 * 7);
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
                        backing:NSBackingStoreBuffered defer:NO];
        D1KeyView *view = [[D1KeyView alloc]
            initWithFrame:NSMakeRect(0, 0, 400, 300)];
        [win setContentView:view];
        [win makeFirstResponder:view];
        [win makeKeyAndOrderFront:nil];
        [win display];
        printf("W2KEYAPP-READY\n");
        fflush(stdout);
        D1Pump *pump = [[D1Pump alloc] init];
        [NSTimer scheduledTimerWithTimeInterval:0.05 target:pump
            selector:@selector(pump:) userInfo:nil repeats:YES];
        /* Sprint 10: the combined gate now covers right modifiers, E0 keys,
         * 12 function keys and the keypad; give the injected stream room to
         * drain under host load before the stop marker. */
        [NSTimer scheduledTimerWithTimeInterval:100 target:pump
            selector:@selector(stop:) userInfo:nil repeats:NO];
        [[NSRunLoop currentRunLoop]
            runUntilDate:[NSDate dateWithTimeIntervalSinceNow:105]];
        printf("D1KEY-STOP-%d\n", 6 * 7);
        fflush(stdout);
    }
    return 0;
}
