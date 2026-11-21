/*
 * Z0 resize gate: a resizable green window.  QMP presses the bottom-right
 * grip, drags it out, and the app reports its final frame so the gate can
 * prove the mouse resize reached AppKit through WindowServer.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

@interface Z0ResizeView : NSView
@end
@implementation Z0ResizeView
- (void)drawRect:(NSRect)r {
    [[NSColor colorWithCalibratedRed:0 green:1 blue:0 alpha:1] setFill];
    NSRectFill(r);
}
- (void)mouseDown:(NSEvent *)e {
    NSPoint p=[e locationInWindow];
    printf("\nZ0-RESIZE-MOUSEDOWN=%.0f,%.0f\n", p.x, p.y); fflush(stdout);
}
- (void)mouseDragged:(NSEvent *)e {
    NSPoint p=[e locationInWindow];
    printf("Z0-RESIZE-DRAG=%.0f,%.0f\n", p.x, p.y); fflush(stdout);
}
@end

@interface Z0ResizePump : NSObject { NSWindow *_win; }
@end
@implementation Z0ResizePump
- (id)initWithWindow:(NSWindow *)w { self=[super init]; _win=w; return self; }
- (void)pump:(NSTimer *)t {
    NSEvent *e;
    while((e=[NSApp nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate date]
                    inMode:NSDefaultRunLoopMode dequeue:YES]) != nil)
        [NSApp sendEvent:e];
}
- (void)report:(NSTimer *)t {
    NSRect f=[_win frame];
    printf("\nZ0-RESIZE-FRAME=%.0f,%.0f,%.0f,%.0f\n", NSMinX(f), NSMinY(f),
           NSWidth(f), NSHeight(f));
    fflush(stdout);
}
- (void)stop:(NSTimer *)t { printf("Z0-RESIZE-DONE\n"); fflush(stdout); exit(0); }
@end

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(99, 63, 200, 200)
                      styleMask:NSTitledWindowMask | NSResizableWindowMask
                        backing:NSBackingStoreBuffered defer:NO];
        if(win == nil) { printf("Z0-RESIZE-WIN-FAIL\n"); fflush(stdout); return 1; }
        [win setTitle:@"Z0 Resize"];
        Z0ResizeView *view = [[Z0ResizeView alloc] initWithFrame:NSMakeRect(0,0,300,200)];
        [win setContentView:view];
        [win makeKeyAndOrderFront:nil];
        [win display];
        printf("Z0-RESIZE-READY\n"); fflush(stdout);

        Z0ResizePump *p=[[Z0ResizePump alloc] initWithWindow:win];
        [NSTimer scheduledTimerWithTimeInterval:0.05 target:p selector:@selector(pump:)
            userInfo:nil repeats:YES];
        [NSTimer scheduledTimerWithTimeInterval:14 target:p selector:@selector(report:)
            userInfo:nil repeats:NO];
        [NSTimer scheduledTimerWithTimeInterval:18 target:p selector:@selector(stop:)
            userInfo:nil repeats:NO];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:22]];
    }
    return 0;
}
