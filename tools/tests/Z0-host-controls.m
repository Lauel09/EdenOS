/*
 * Host probe for Z0 controls: show a real window with the same control set on
 * the host, capture it with CGWindowListCreateImage, and write a PNG for
 * comparison against the guest screendump from Z0-controls.
 */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

@interface Z0HostView : NSView
@end
@implementation Z0HostView
- (void)drawRect:(NSRect)r { [[NSColor whiteColor] setFill]; NSRectFill(r); }
@end

static void place(NSView *c, NSView *v) { [c addSubview:v]; }

int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(100, 100, 360, 400)
                      styleMask:NSWindowStyleMaskTitled
                        backing:NSBackingStoreBuffered defer:NO];
        [win setTitle:@"Z0 Controls (host reference)"];
        Z0HostView *content = [[Z0HostView alloc] initWithFrame:NSMakeRect(0,0,360,360)];
        [win setContentView:content];

        NSButton *push = [[NSButton alloc] initWithFrame:NSMakeRect(20,300,130,30)];
        [push setTitle:@"Push Me"]; [push setButtonType:NSButtonTypeMomentaryPushIn];
        place(content,push);
        NSButton *check = [[NSButton alloc] initWithFrame:NSMakeRect(20,255,150,24)];
        [check setTitle:@"Checkbox"]; [check setButtonType:NSButtonTypeSwitch]; [check setState:NSControlStateValueOn];
        place(content,check);
        NSButton *radio = [[NSButton alloc] initWithFrame:NSMakeRect(20,220,150,24)];
        [radio setTitle:@"Radio"]; [radio setButtonType:NSButtonTypeRadio]; [radio setState:NSControlStateValueOn];
        place(content,radio);
        NSTextField *label = [[NSTextField alloc] initWithFrame:NSMakeRect(20,180,130,22)];
        [label setStringValue:@"Static label"]; [label setBezeled:NO]; [label setEditable:NO];
        [label setDrawsBackground:NO]; place(content,label);
        NSTextField *edit = [[NSTextField alloc] initWithFrame:NSMakeRect(160,180,160,22)];
        [edit setStringValue:@"editable"]; [edit setBezeled:YES]; [edit setEditable:YES];
        place(content,edit);
        NSSlider *slider = [[NSSlider alloc] initWithFrame:NSMakeRect(20,125,240,24)];
        [slider setMinValue:0]; [slider setMaxValue:100]; [slider setDoubleValue:50];
        place(content,slider);
        NSProgressIndicator *prog = [[NSProgressIndicator alloc] initWithFrame:NSMakeRect(20,80,240,22)];
        [prog setStyle:NSProgressIndicatorStyleBar]; [prog setIndeterminate:NO];
        [prog setMinValue:0]; [prog setMaxValue:100]; [prog setDoubleValue:60];
        place(content,prog);

        [win makeKeyAndOrderFront:nil];
        [app activateIgnoringOtherApps:YES];
        [win display];
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        [win displayIfNeeded];

        NSBitmapImageRep *rep = [content bitmapImageRepForCachingDisplayInRect:[content frame]];
        [content cacheDisplayInRect:[content frame] toBitmapImageRep:rep];
        NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        NSString *out = @"/tmp/Z0-host-controls.png";
        [png writeToFile:out atomically:YES];
        printf("Z0 host controls written to %s (%lu bytes)\n", [out UTF8String], (unsigned long)[png length]);
    }
    return 0;
}
