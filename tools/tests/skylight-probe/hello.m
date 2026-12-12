#import <AppKit/AppKit.h>
#include <stdio.h>
#include <dlfcn.h>

extern int SLSMainConnectionID(void);
typedef int (*SLSNewConnection_fn)(int, int *);

static int g_clicked;

@interface ClickTarget : NSObject
@end

@implementation ClickTarget
- (void)onClick:(id)sender {
    (void)sender;
    fprintf(stderr, "HELLO-CLICKED\n");
    g_clicked = 1;
}
@end

int main(void) {
    @autoreleasepool {
        fprintf(stderr, "HELLO SLSMainConnectionID=%d\n", SLSMainConnectionID());
        void *sky = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
        if (sky) {
            SLSNewConnection_fn newConn = (SLSNewConnection_fn)dlsym(sky, "SLSNewConnection");
            if (newConn) {
                int cid2 = -1;
                int kr = newConn(0, &cid2);
                fprintf(stderr, "HELLO SLSNewConnection kr=%d cid=%d\n", kr, cid2);
            }
        }
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        ClickTarget *target = [[ClickTarget alloc] init];
        NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@""];
        NSMenuItem *appItem = [[NSMenuItem alloc] init];
        NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"Hello"];
        [appMenu addItemWithTitle:@"About Hello" action:@selector(onClick:) keyEquivalent:@""];
        [appMenu addItemWithTitle:@"Quit Hello" action:@selector(terminate:) keyEquivalent:@"q"];
        [appItem setSubmenu:appMenu];
        [mainMenu addItem:appItem];
        NSMenuItem *fileItem = [[NSMenuItem alloc] init];
        NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"File"];
        NSMenuItem *probeItem = [fileMenu addItemWithTitle:@"Probe Item" action:@selector(onClick:) keyEquivalent:@""];
        [probeItem setTarget:target];
        [fileItem setSubmenu:fileMenu];
        [mainMenu addItem:fileItem];
        [NSApp setMainMenu:mainMenu];
        NSRect rect = NSMakeRect(200, 200, 420, 320);
        NSWindow *win = [[NSWindow alloc] initWithContentRect:rect
            styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
            backing:NSBackingStoreBuffered defer:NO];
        [win setTitle:@"SkyLight Probe Hello"];
        NSButton *button = [[NSButton alloc] initWithFrame:NSMakeRect(150, 130, 120, 40)];
        [button setTitle:@"Click Me"];
        [button setTarget:target];
        [button setAction:@selector(onClick:)];
        [[win contentView] addSubview:button];
        [NSApp activateIgnoringOtherApps:YES];
        [win makeKeyAndOrderFront:nil];
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        fprintf(stderr, "HELLO window ordered wid=%u\n", (unsigned)[win windowNumber]);
        NSPoint center = NSMakePoint(NSMidX([button frame]), NSMidY([button frame]));
        NSTimeInterval ts = [NSDate timeIntervalSinceReferenceDate];
        NSEvent *down = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
            location:center modifierFlags:0 timestamp:ts
            windowNumber:[win windowNumber] context:nil eventNumber:1 clickCount:1 pressure:1];
        NSEvent *up = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
            location:center modifierFlags:0 timestamp:ts + 0.05
            windowNumber:[win windowNumber] context:nil eventNumber:2 clickCount:1 pressure:0];
        [NSApp sendEvent:down];
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
        [NSApp sendEvent:up];
        NSDate *until = [NSDate dateWithTimeIntervalSinceNow:6.0];
        while (!g_clicked && [[NSDate date] compare:until] == NSOrderedAscending) {
            [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
        }
        fprintf(stderr, "HELLO done clicked=%d\n", g_clicked);
        [win orderOut:nil];
        return g_clicked ? 0 : 2;
    }
}
