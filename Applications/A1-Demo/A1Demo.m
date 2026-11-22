/*
 * A1-Demo — a long-running Cocoa/AppKit demo for ravynOS.
 *
 * Opens one window containing the standard Aqua controls and a proper main
 * menu (app menu with About/Quit).  It stays up until the user quits it:
 * there is no auto-exit timer.  Markers on the serial console let the gate
 * key screendumps and verify Cmd+Q termination.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>

/* Private AppKit method used to refresh the global menu bar after adding the
 * About item; not in the public headers. */
@interface NSApplication (A1Private)
- (void)sendMenusToWindowServer;
@end

@interface A1DemoDelegate : NSObject <NSApplicationDelegate>
@end
@implementation A1DemoDelegate
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
    printf("A1DEMO-SHOULD-TERMINATE\n"); fflush(stdout);
    return NSTerminateNow;
}
- (void)applicationWillTerminate:(NSNotification *)note {
    printf("A1DEMO-QUIT-OK\n"); fflush(stdout);
}
@end

@interface A1ContentView : NSView
@end
@implementation A1ContentView
- (void)drawRect:(NSRect)r {
    [[NSColor whiteColor] setFill];
    NSRectFill(r);
}
@end

static void addControl(NSView *content, NSView *v, const char *label) {
    [content addSubview:v];
    printf("A1DEMO-CTL %s frame=(%.0f,%.0f %.0fx%.0f)\n", label,
           [v frame].origin.x, [v frame].origin.y,
           [v frame].size.width, [v frame].size.height);
    fflush(stdout);
}

int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        A1DemoDelegate *delegate = [[A1DemoDelegate alloc] init];
        [app setDelegate:delegate];

        /* Global menu bar: app-name menu (auto-created, with Quit) plus the
         * standard top-level titles.  Add "About A1-Demo" to the app menu. */
        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
        [menu addItemWithTitle:@"File" action:NULL keyEquivalent:@""];
        [menu addItemWithTitle:@"Edit" action:NULL keyEquivalent:@""];
        [menu addItemWithTitle:@"View" action:NULL keyEquivalent:@""];
        [app setMainMenu:menu];
        NSMenuItem *appItem = [menu itemAtIndex:0];
        NSMenu *appMenu = [appItem submenu];
        if (appMenu != nil &&
            [appMenu itemWithTitle:@"About A1-Demo"] == nil) {
            NSMenuItem *about = [[NSMenuItem alloc]
                initWithTitle:@"About A1-Demo"
                       action:@selector(orderFrontStandardAboutPanel:)
                keyEquivalent:@""];
            [appMenu insertItem:about atIndex:0];
        }
        [app sendMenusToWindowServer];
        printf("A1DEMO-MENU-OK\n"); fflush(stdout);

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(300, 150, 440, 420)
                      styleMask:NSTitledWindowMask | NSClosableWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if (win == nil) { printf("A1DEMO-WIN-FAIL\n"); fflush(stdout); return 1; }
        [win setTitle:@"A1 Demo"];

        A1ContentView *content = [[A1ContentView alloc]
            initWithFrame:NSMakeRect(0, 0, 440, 420)];
        [win setContentView:content];

        NSButton *push = [[NSButton alloc] initWithFrame:NSMakeRect(20, 360, 130, 30)];
        [push setTitle:@"Push Me"];
        [push setButtonType:NSMomentaryPushInButton];
        addControl(content, push, "push");

        NSButton *check = [[NSButton alloc] initWithFrame:NSMakeRect(20, 315, 150, 24)];
        [check setTitle:@"Checkbox"];
        [check setButtonType:NSSwitchButton];
        [check setState:NSOnState];
        addControl(content, check, "checkbox");

        NSButton *radio = [[NSButton alloc] initWithFrame:NSMakeRect(20, 280, 150, 24)];
        [radio setTitle:@"Radio"];
        [radio setButtonType:NSRadioButton];
        [radio setState:NSOnState];
        addControl(content, radio, "radio");

        NSTextField *label = [[NSTextField alloc] initWithFrame:NSMakeRect(20, 245, 130, 22)];
        [label setStringValue:@"Static label"];
        [label setBezeled:NO];
        [label setEditable:NO];
        [label setDrawsBackground:NO];
        addControl(content, label, "label");

        NSTextField *edit = [[NSTextField alloc] initWithFrame:NSMakeRect(160, 245, 180, 22)];
        [edit setStringValue:@"editable"];
        [edit setBezeled:YES];
        [edit setEditable:YES];
        addControl(content, edit, "edit");

        NSSlider *slider = [[NSSlider alloc] initWithFrame:NSMakeRect(20, 190, 300, 24)];
        [slider setMinValue:0.0];
        [slider setMaxValue:100.0];
        [slider setDoubleValue:50.0];
        addControl(content, slider, "slider");

        NSProgressIndicator *prog = [[NSProgressIndicator alloc]
            initWithFrame:NSMakeRect(20, 145, 300, 22)];
        [prog setStyle:NSProgressIndicatorBarStyle];
        [prog setIndeterminate:NO];
        [prog setMinValue:0.0];
        [prog setMaxValue:100.0];
        [prog setDoubleValue:60.0];
        addControl(content, prog, "progress");

        [win makeKeyAndOrderFront:nil];
        [win display];
        printf("A1DEMO-READY\n"); fflush(stdout);

        /* No auto-exit: run the real AppKit event loop until Cmd+Q / Quit. */
        [app run];
    }
    return 0;
}
