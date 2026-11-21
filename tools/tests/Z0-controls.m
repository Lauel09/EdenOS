/*
 * Z0 controls gate app: create a window containing a push button, a checkbox,
 * a radio button, a label, an editable text field, a slider and a progress
 * indicator, then hold it so xnu-boot can screendump each control region.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

@interface Z0ControlsView : NSView
@end
@implementation Z0ControlsView
- (void)drawRect:(NSRect)r {
    [[NSColor colorWithCalibratedWhite:1.0 alpha:1.0] setFill];
    NSRectFill(r);
}
@end

static void addControl(NSView *content, NSView *v, const char *label) {
    [content addSubview:v];
    printf("Z0-CTL-ADD %s frame=(%.0f,%.0f %.0fx%.0f)\n", label,
           [v frame].origin.x, [v frame].origin.y,
           [v frame].size.width, [v frame].size.height);
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        [NSApplication sharedApplication];

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(320, 180, 360, 360)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if(win == nil) { printf("Z0-CTL-WIN-FAIL\n"); fflush(stdout); return 1; }
        [win setTitle:@"Z0 Controls"];

        Z0ControlsView *content = [[Z0ControlsView alloc]
            initWithFrame:NSMakeRect(0, 0, 360, 360)];
        [win setContentView:content];

        /* push button */
        NSButton *push = [[NSButton alloc] initWithFrame:NSMakeRect(20, 300, 130, 30)];
        [push setTitle:@"Push Me"];
        [push setButtonType:NSMomentaryPushInButton];
        addControl(content, push, "push");

        /* checkbox */
        NSButton *check = [[NSButton alloc] initWithFrame:NSMakeRect(20, 255, 150, 24)];
        [check setTitle:@"Checkbox"];
        [check setButtonType:NSSwitchButton];
        [check setState:NSOnState];
        addControl(content, check, "checkbox");

        /* radio */
        NSButton *radio = [[NSButton alloc] initWithFrame:NSMakeRect(20, 220, 150, 24)];
        [radio setTitle:@"Radio"];
        [radio setButtonType:NSRadioButton];
        [radio setState:NSOnState];
        addControl(content, radio, "radio");

        /* static label */
        NSTextField *label = [[NSTextField alloc] initWithFrame:NSMakeRect(20, 180, 130, 22)];
        [label setStringValue:@"Static label"];
        [label setBezeled:NO];
        [label setEditable:NO];
        [label setDrawsBackground:NO];
        addControl(content, label, "label");

        /* editable text field */
        NSTextField *edit = [[NSTextField alloc] initWithFrame:NSMakeRect(160, 180, 160, 22)];
        [edit setStringValue:@"editable"];
        [edit setBezeled:YES];
        [edit setEditable:YES];
        addControl(content, edit, "edit");

        /* slider (half way) */
        NSSlider *slider = [[NSSlider alloc] initWithFrame:NSMakeRect(20, 125, 240, 24)];
        [slider setMinValue:0.0];
        [slider setMaxValue:100.0];
        [slider setDoubleValue:50.0];
        addControl(content, slider, "slider");

        /* progress bar (60%) */
        NSProgressIndicator *prog = [[NSProgressIndicator alloc]
            initWithFrame:NSMakeRect(20, 80, 240, 22)];
        [prog setStyle:NSProgressIndicatorBarStyle];
        [prog setIndeterminate:NO];
        [prog setMinValue:0.0];
        [prog setMaxValue:100.0];
        [prog setDoubleValue:60.0];
        addControl(content, prog, "progress");

        printf("Z0-CTL-PRE-KEY\n"); fflush(stdout);
        [win makeKeyAndOrderFront:nil];
        printf("Z0-CTL-POST-KEY\n"); fflush(stdout);
        [win display];
        printf("Z0-CTL-WIN-OK\n"); fflush(stdout);

        sleep(15);
        printf("Z0-CTL-DONE\n"); fflush(stdout);
    }
    return 0;
}
