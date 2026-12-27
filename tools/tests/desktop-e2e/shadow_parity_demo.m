/* SPDX-License-Identifier: MPL-2.0 */
/* shadow_parity_demo.m -- Stock-SDK Cocoa scene for shadow-parity screenshots:
 * white background with active and inactive titled windows, an NSPopover and
 * a context menu. Built on the host against Apple's SDK and launched unchanged.
 */
#import <Cocoa/Cocoa.h>
#include <stdio.h>
#include <stdlib.h>

@interface ShadowPatternView : NSView
@end

@implementation ShadowPatternView
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    CGContextRef ctx = [[NSGraphicsContext currentContext] graphicsPort];
    if (ctx == NULL)
        return;
    static const CGFloat palette[8][3] = {
        {0.92, 0.20, 0.18}, {0.10, 0.55, 0.92}, {0.14, 0.78, 0.35},
        {0.96, 0.78, 0.12}, {0.86, 0.30, 0.72}, {0.08, 0.82, 0.82},
        {0.96, 0.96, 0.94}, {0.06, 0.06, 0.08},
    };
    NSRect b = [self bounds];
    const CGFloat cell = 64.0;
    int cols = (int)ceil(b.size.width / cell) + 1;
    int rows = (int)ceil(b.size.height / cell) + 1;
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < cols; x++) {
            int idx = (x * 7 + y * 13 + ((x * y) % 5) * 3) & 7;
            CGContextSetRGBFillColor(ctx, palette[idx][0], palette[idx][1], palette[idx][2], 1.0);
            CGContextFillRect(ctx, CGRectMake(x * cell, y * cell, cell + 0.5, cell + 0.5));
        }
    }
}
@end

@interface ShadowDemoDelegate : NSObject <NSApplicationDelegate>
@property(nonatomic, strong) NSWindow *background;
@property(nonatomic, strong) NSWindow *left;
@property(nonatomic, strong) NSWindow *right;
@property(nonatomic, strong) NSWindow *blurA;
@property(nonatomic, strong) NSWindow *blurB;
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
    BOOL blurScene = getenv("SHADOWDEMO_BLUR_SCENE") != NULL;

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
    if (blurScene) {
        ShadowPatternView *pattern =
            [[ShadowPatternView alloc] initWithFrame:NSMakeRect(0.0, 0.0, bgRect.size.width, bgRect.size.height)];
        [_background setContentView:pattern];
    }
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
    if (blurScene) {
        _blurA = [self blurWindowWithFrame:NSMakeRect(520.0, 340.0, 220.0, 140.0)
                                  material:NSVisualEffectMaterialPopover];
        _blurB = [self blurWindowWithFrame:NSMakeRect(520.0, 160.0, 220.0, 140.0)
                                  material:NSVisualEffectMaterialHUDWindow];
        [_blurA orderFront:nil];
        [_blurB orderFront:nil];
    }
    [NSApp activateIgnoringOtherApps:YES];
    fprintf(stderr, "SHADOWDEMO ready %dx%d\n", (int)sw, (int)sh);
    fflush(stderr);
}

- (NSWindow *)blurWindowWithFrame:(NSRect)frame material:(NSVisualEffectMaterial)material {
    NSWindow *w = [[NSWindow alloc] initWithContentRect:frame
                                              styleMask:NSBorderlessWindowMask
                                                backing:NSBackingStoreBuffered
                                                  defer:NO];
    [w setOpaque:NO];
    [w setHasShadow:YES];
    [w setBackgroundColor:[NSColor clearColor]];
    [w setReleasedWhenClosed:NO];
    NSVisualEffectView *vev =
        [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0.0, 0.0, frame.size.width, frame.size.height)];
    [vev setMaterial:material];
    [vev setBlendingMode:NSVisualEffectBlendingModeBehindWindow];
    [vev setState:NSVisualEffectStateActive];
    [w setContentView:vev];
    return w;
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
        if (getenv("SHADOWDEMO_BLUR_SCENE") != NULL) {
            CFPreferencesSetAppValue(CFSTR("EnableBackdropBlur"), kCFBooleanTrue,
                                     CFSTR("org.edenos.Harmony"));
            CFPreferencesAppSynchronize(CFSTR("org.edenos.Harmony"));
            [[NSDistributedNotificationCenter defaultCenter]
                postNotificationName:@"AppleInterfaceThemeChangedNotification"
                              object:nil];
        }
        NSApplication *app = [NSApplication sharedApplication];
        ShadowDemoDelegate *delegate = [[ShadowDemoDelegate alloc] init];
        [app setDelegate:delegate];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app run];
    }
    return 0;
}
