/* SPDX-License-Identifier: MPL-2.0
 * HB-phase4-cocoa-app.m -- Unmodified stock-SDK macOS arm64 Cocoa .app
 * for the Phase 4 Exit Gate (UNMODIFIED-COCOA-GATE).
 *
 * Compiled on the macOS host strictly against Apple's stock MacOSX SDK
 * (-framework Cocoa) and copied verbatim into EdenOS without ever
 * recompiling against EdenOS headers.
 */
#import <Cocoa/Cocoa.h>
#include <stdio.h>

@interface GateAppDelegate : NSObject <NSApplicationDelegate, NSTextFieldDelegate> {
    NSWindow *_window;
    NSButton *_button;
    NSTextField *_textField;
    NSTextField *_statusLabel;
    int _clickCount;
    int _menuCount;
}
- (void)onButtonClick:(id)sender;
- (void)onMenuAction:(id)sender;
- (void)logTextFieldState;
@end

@implementation GateAppDelegate

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;

    /* 1. Main menu bar: App menu + Actions menu */
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];

    NSMenuItem *appMenuItem = [[NSMenuItem alloc] initWithTitle:@"CocoaGate" action:NULL keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"CocoaGate"];
    [appMenu addItemWithTitle:@"Quit CocoaGate" action:@selector(terminate:) keyEquivalent:@"q"];
    [appMenuItem setSubmenu:appMenu];
    [mainMenu addItem:appMenuItem];

    NSMenuItem *actionsMenuItem = [[NSMenuItem alloc] initWithTitle:@"Actions" action:NULL keyEquivalent:@""];
    NSMenu *actionsMenu = [[NSMenu alloc] initWithTitle:@"Actions"];
    NSMenuItem *triggerItem = [[NSMenuItem alloc] initWithTitle:@"Trigger Action"
                                                         action:@selector(onMenuAction:)
                                                  keyEquivalent:@"t"];
    [triggerItem setTarget:self];
    [actionsMenu addItem:triggerItem];
    [actionsMenuItem setSubmenu:actionsMenu];
    [mainMenu addItem:actionsMenuItem];

    [NSApp setMainMenu:mainMenu];

    /* 2. Visible NSWindow with distinct non-black background */
    NSRect screenFrame = [[NSScreen mainScreen] frame];
    CGFloat sw = screenFrame.size.width > 0 ? screenFrame.size.width : 1280.0;
    CGFloat sh = screenFrame.size.height > 0 ? screenFrame.size.height : 800.0;

    CGFloat winW = 520.0;
    CGFloat winH = 320.0;
    CGFloat winX = (sw - winW) * 0.5;
    CGFloat winY = (sh - winH) * 0.5;
    NSRect contentRect = NSMakeRect(winX, winY, winW, winH);

    NSUInteger style = NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask;
    _window = [[NSWindow alloc] initWithContentRect:contentRect
                                          styleMask:style
                                            backing:NSBackingStoreBuffered
                                              defer:NO];
    [_window setTitle:@"EdenOS Phase 4 Cocoa Gate"];
    [_window setBackgroundColor:[NSColor colorWithCalibratedRed:0.86 green:0.91 blue:0.98 alpha:1.0]];

    NSView *cv = [_window contentView];

    /* 3. Status label */
    _statusLabel = [[NSTextField alloc] initWithFrame:NSMakeRect(30, 250, 460, 32)];
    [_statusLabel setStringValue:@"Ready for Phase 4 Cocoa Gate"];
    [_statusLabel setBezeled:NO];
    [_statusLabel setDrawsBackground:YES];
    [_statusLabel setBackgroundColor:[NSColor colorWithCalibratedRed:0.95 green:0.97 blue:1.0 alpha:1.0]];
    [_statusLabel setEditable:NO];
    [_statusLabel setSelectable:NO];
    [cv addSubview:_statusLabel];

    /* 4. NSButton */
    _button = [[NSButton alloc] initWithFrame:NSMakeRect(30, 170, 200, 48)];
    [_button setTitle:@"Click Me"];
    [_button setButtonType:NSMomentaryPushInButton];
    [_button setBezelStyle:NSRoundedBezelStyle];
    [_button setTarget:self];
    [_button setAction:@selector(onButtonClick:)];
    [cv addSubview:_button];

    /* 5. Editable NSTextField */
    _textField = [[NSTextField alloc] initWithFrame:NSMakeRect(30, 90, 460, 40)];
    [_textField setStringValue:@""];
    [_textField setBezeled:YES];
    [_textField setDrawsBackground:YES];
    [_textField setBackgroundColor:[NSColor whiteColor]];
    [_textField setEditable:YES];
    [_textField setSelectable:YES];
    [_textField setDelegate:self];
    [cv addSubview:_textField];

    [_window makeKeyAndOrderFront:nil];
    [_window display];
    [NSApp activateIgnoringOtherApps:YES];

    /* Emit live screen coordinates (top-left origin) for the QMP input driver */
    NSRect winFrame = [_window frame];
    NSRect btnWin = [_button convertRect:[_button bounds] toView:nil];
    NSRect tfWin = [_textField convertRect:[_textField bounds] toView:nil];

    double btnScreenX = winFrame.origin.x + NSMidX(btnWin);
    double btnScreenY = sh - (winFrame.origin.y + NSMidY(btnWin));
    double tfScreenX = winFrame.origin.x + NSMidX(tfWin);
    double tfScreenY = sh - (winFrame.origin.y + NSMidY(tfWin));

    printf("COCOA-APP-READY sw=%.0f sh=%.0f win=%.0f,%.0f,%.0f,%.0f btn=%.0f,%.0f tf=%.0f,%.0f\n",
           sw, sh,
           winFrame.origin.x, sh - (winFrame.origin.y + winFrame.size.height),
           winFrame.size.width, winFrame.size.height,
           btnScreenX, btnScreenY, tfScreenX, tfScreenY);
    fflush(stdout);
}

- (void)onButtonClick:(id)sender {
    (void)sender;
    _clickCount++;
    NSString *msg = [NSString stringWithFormat:@"Button Clicked (%d)", _clickCount];
    [_button setTitle:msg];
    [_statusLabel setStringValue:msg];
    [_window setBackgroundColor:[NSColor colorWithCalibratedRed:0.84 green:0.96 blue:0.86 alpha:1.0]];
    [_window display];
    printf("COCOA-BUTTON-CLICKED count=%d\n", _clickCount);
    fflush(stdout);
}

- (void)onMenuAction:(id)sender {
    (void)sender;
    _menuCount++;
    NSString *msg = [NSString stringWithFormat:@"Menu Action Fired (%d)", _menuCount];
    [_statusLabel setStringValue:msg];
    [_statusLabel setBackgroundColor:[NSColor colorWithCalibratedRed:0.80 green:0.95 blue:0.82 alpha:1.0]];
    [_window display];
    printf("COCOA-MENU-ACTION-FIRED count=%d\n", _menuCount);
    fflush(stdout);
}

- (void)logTextFieldState {
    NSString *val = [_textField stringValue];
    if (val == nil) val = @"";
    printf("COCOA-TEXTFIELD-VALUE=%s\n", [val UTF8String]);
    fflush(stdout);
    [_window display];
}

- (void)controlTextDidChange:(NSNotification *)notification {
    (void)notification;
    [self logTextFieldState];
}

- (void)controlTextDidEndEditing:(NSNotification *)notification {
    (void)notification;
    [self logTextFieldState];
}

@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        GateAppDelegate *delegate = [[GateAppDelegate alloc] init];
        [app setDelegate:delegate];
        [app run];
    }
    return 0;
}
