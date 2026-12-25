/* SPDX-License-Identifier: MPL-2.0 */
/* shadow_parity_demo.m -- Stock-SDK Cocoa scene for shadow-parity screenshots:
 * white background with active and inactive titled windows, an NSPopover and
 * a context menu. Built on the host against Apple's SDK and launched unchanged.
 */
#import <Cocoa/Cocoa.h>
#include <stdio.h>

@interface ShadowDemoDelegate : NSObject <NSApplicationDelegate>
@property(nonatomic, strong) NSWindow *background;
@property(nonatomic, strong) NSWindow *left;
@property(nonatomic, strong) NSWindow *right;
@property(nonatomic, strong) NSPopover *popover;
@property(nonatomic, strong) NSButton *popoverButton;
@property(nonatomic, strong) NSButton *menuButton;
@end

@implementation ShadowDemoDelegate

- (NSButton *)buttonWithTitle:(NSString *)title frame:(NSRect)frame action:(SEL)action {
    NSButton *b = [[NSButton alloc] initWithFrame:frame];
    [b setTitle:title];
    [b setTarget:self];
    [b setAction:action];
    return b;
}

- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    NSRect sf = [[NSScreen mainScreen] frame];
    CGFloat sw = sf.size.width > 0 ? sf.size.width : 1280.0;
    CGFloat sh = sf.size.height > 0 ? sf.size.height : 800.0;

    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
    NSMenuItem *appItem = [[NSMenuItem alloc] initWithTitle:@"ShadowDemo" action:NULL keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"ShadowDemo"];
    [appMenu addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"];
    [appItem setSubmenu:appMenu];
    [mainMenu addItem:appItem];
    [NSApp setMainMenu:mainMenu];

    /* Opaque white background under the menu bar so shadows have a clean white field. */
    NSRect bgRect = NSMakeRect(0.0, 0.0, sw, sh > 26.0 ? sh - 26.0 : sh);
    _background = [[NSWindow alloc] initWithContentRect:bgRect
                                              styleMask:NSBorderlessWindowMask
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    [_background setBackgroundColor:[NSColor whiteColor]];
    [_background setOpaque:YES];
    [_background setHasShadow:NO];
    [_background setLevel:NSNormalWindowLevel];
    [_background setIgnoresMouseEvents:YES];
    [_background setReleasedWhenClosed:NO];
    [_background orderBack:nil];

    NSUInteger style = NSTitledWindowMask | NSClosableWindowMask | NSMiniaturizableWindowMask;
    _left = [[NSWindow alloc] initWithContentRect:NSMakeRect(140.0, 300.0, 360.0, 220.0)
                                        styleMask:style
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
    [_left setTitle:@"Active Window"];
    [_left setBackgroundColor:[NSColor whiteColor]];
    [_left setOpaque:YES];
    [_left setReleasedWhenClosed:NO];
    _popoverButton = [self buttonWithTitle:@"Popover" frame:NSMakeRect(24.0, 160.0, 150.0, 32.0)
                                    action:@selector(togglePopover:)];
    _menuButton = [self buttonWithTitle:@"Context Menu" frame:NSMakeRect(186.0, 160.0, 150.0, 32.0)
                                 action:@selector(showContextMenu:)];
    [[_left contentView] addSubview:_popoverButton];
    [[_left contentView] addSubview:_menuButton];

    _right = [[NSWindow alloc] initWithContentRect:NSMakeRect(780.0, 300.0, 360.0, 220.0)
                                         styleMask:style
                                           backing:NSBackingStoreBuffered
                                             defer:NO];
    [_right setTitle:@"Inactive Window"];
    [_right setBackgroundColor:[NSColor whiteColor]];
    [_right setOpaque:YES];
    [_right setReleasedWhenClosed:NO];
    NSTextField *label = [[NSTextField alloc] initWithFrame:NSMakeRect(28.0, 96.0, 304.0, 28.0)];
    [label setStringValue:@"Inactive shadow reference"];
    [label setEditable:NO];
    [label setBezeled:NO];
    [label setDrawsBackground:NO];
    [[_right contentView] addSubview:label];

    [_left makeKeyAndOrderFront:nil];
    [_right orderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    fprintf(stderr, "SHADOWDEMO ready %dx%d\n", (int)sw, (int)sh);
    fflush(stderr);
}

- (void)togglePopover:(id)sender {
    if (_popover != nil && [_popover isShown]) {
        [_popover close];
        return;
    }
    if (_popover == nil) {
        _popover = [[NSPopover alloc] init];
        [_popover setBehavior:NSPopoverBehaviorApplicationDefined];
        NSViewController *vc = [[NSViewController alloc] init];
        NSView *view = [[NSView alloc] initWithFrame:NSMakeRect(0.0, 0.0, 240.0, 140.0)];
        NSTextField *text = [[NSTextField alloc] initWithFrame:NSMakeRect(24.0, 54.0, 192.0, 28.0)];
        [text setStringValue:@"NSPopover content"];
        [text setEditable:NO];
        [text setBezeled:NO];
        [text setDrawsBackground:NO];
        [view addSubview:text];
        [vc setView:view];
        [_popover setContentViewController:vc];
    }
    [_popover showRelativeToRect:[_popoverButton bounds]
                          ofView:_popoverButton
                   preferredEdge:NSMinYEdge];
}

- (void)menuAction:(id)sender {
    (void)sender;
}

- (void)showContextMenu:(id)sender {
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Context"];
    [menu addItemWithTitle:@"Copy" action:@selector(menuAction:) keyEquivalent:@"c"];
    [menu addItemWithTitle:@"Paste" action:@selector(menuAction:) keyEquivalent:@"v"];
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItemWithTitle:@"Inspect" action:@selector(menuAction:) keyEquivalent:@""];
    [menu popUpMenuPositioningItem:nil atLocation:NSMakePoint(96.0, 96.0) inView:(NSView *)sender];
}

@end

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        ShadowDemoDelegate *delegate = [[ShadowDemoDelegate alloc] init];
        [app setDelegate:delegate];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app run];
    }
    return 0;
}
