/*
 * Z0 text-editing gate: an editable NSTextField is the first responder.
 * QMP-injected keys go through the NSDisplay event queue and AppKit's field
 * editor; the app prints the resulting stringValue and keyDown markers.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

@interface Z0TextPump : NSObject {
    NSTextField *_field;
}
@end
@implementation Z0TextPump
- (id)initWithField:(NSTextField *)field {
    self = [super init];
    _field = field;
    return self;
}
- (void)pump:(NSTimer *)t {
    NSEvent *e;
    while((e = [NSApp nextEventMatchingMask:NSAnyEventMask
                                  untilDate:[NSDate date]
                                     inMode:NSDefaultRunLoopMode
                                    dequeue:YES]) != nil) {
        if([e type] == NSKeyDown) {
            printf("Z0-TEXT-KEY chars=%s\n", [[e characters] UTF8String] ?: "");
            fflush(stdout);
        }
        [NSApp sendEvent:e];
    }
}
- (void)report:(NSTimer *)t {
    NSString *v = [_field stringValue];
    printf("\nZ0-TEXT-VALUE=%s\n", v ? [v UTF8String] : "(nil)");
    fflush(stdout);
}
- (void)stop:(NSTimer *)t {
    printf("Z0-TEXT-DONE\n");
    fflush(stdout);
    exit(0);
}
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(340, 300, 360, 140)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if(win == nil) { printf("Z0-TEXT-WIN-FAIL\n"); fflush(stdout); return 1; }
        [win setTitle:@"Z0 Text"];

        NSTextField *field = [[NSTextField alloc] initWithFrame:NSMakeRect(20, 55, 320, 32)];
        [field setBezeled:YES];
        [field setEditable:YES];
        [field setSelectable:YES];
        [field setStringValue:@""];
        [[win contentView] addSubview:field];
        [win makeFirstResponder:field];
        [win makeKeyAndOrderFront:nil];
        [win display];

        printf("Z0-TEXT-READY\n"); fflush(stdout);

        Z0TextPump *pump = [[Z0TextPump alloc] initWithField:field];
        [NSTimer scheduledTimerWithTimeInterval:0.05 target:pump
            selector:@selector(pump:) userInfo:nil repeats:YES];
        [NSTimer scheduledTimerWithTimeInterval:12 target:pump
            selector:@selector(report:) userInfo:nil repeats:NO];
        [NSTimer scheduledTimerWithTimeInterval:16 target:pump
            selector:@selector(stop:) userInfo:nil repeats:NO];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:20]];
    }
    return 0;
}
