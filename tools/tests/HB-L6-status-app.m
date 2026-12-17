/* SPDX-License-Identifier: MPL-2.0
 * HB-L6-status-app.m -- Stock-SDK macOS Cocoa app verifying:
 *   1. Real .app bundle launched from Dock.app via LaunchServices
 *   2. NSDockTile badge update -> com.apple.dock.server
 *   3. NSStatusBar / NSStatusItem creation & click callback -> com.apple.systemuiserver
 */
#import <Cocoa/Cocoa.h>
#include <stdio.h>

@interface StatusAppDelegate : NSObject <NSApplicationDelegate> {
    NSWindow *_window;
    NSStatusItem *_statusItem;
    int _clicks;
}
@end

@implementation StatusAppDelegate

- (void)onStatusClick:(id)sender {
    (void)sender;
    _clicks++;
    printf("HB-L6-STATUS-ITEM-CLICKED count=%d\n", _clicks);
    fflush(stdout);
}

- (void)applicationDidFinishLaunching:(NSNotification *)note {
    (void)note;
    NSRect frame = NSMakeRect(220, 260, 360, 220);
    _window = [[NSWindow alloc] initWithContentRect:frame
                                          styleMask:(NSWindowStyleMaskTitled |
                                                     NSWindowStyleMaskClosable |
                                                     NSWindowStyleMaskMiniaturizable)
                                            backing:NSBackingStoreBuffered
                                              defer:NO];
    [_window setTitle:@"HBStatusApp"];
    [_window makeKeyAndOrderFront:nil];

    /* 1. Exercise NSDockTile badge IPC */
    [[NSApp dockTile] setBadgeLabel:@"3"];
    [[NSApp dockTile] display];
    printf("HB-L6-DOCK-BADGE-SET badge=3\n");
    fflush(stdout);

    /* 2. Exercise NSStatusBar / NSStatusItem IPC */
    _statusItem = [[[NSStatusBar systemStatusBar] statusItemWithLength:NSVariableStatusItemLength] retain];
    [_statusItem setTitle:@"Eden"];
    [_statusItem setTarget:self];
    [_statusItem setAction:@selector(onStatusClick:)];
    printf("HB-L6-STATUS-ITEM-ADDED title=Eden\n");
    fflush(stdout);
}

@end

int main(int argc, const char **argv) {
    (void)argc; (void)argv;
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    NSApplication *app = [NSApplication sharedApplication];
    StatusAppDelegate *del = [[StatusAppDelegate alloc] init];
    [app setDelegate:del];
    [app run];
    [pool release];
    return 0;
}
