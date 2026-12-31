/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>
#import <locale.h>
#import "VesperStagehand.h"
#import "VesperLoom.h"
#import "VesperConduit.h"

@interface VesperPerch : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) VesperStagehand *stagehand;
@end

@implementation VesperPerch

static NSMenuItem *vesperInstallMenuItem(NSMenu *roster, NSString *caption, SEL deed, NSString *chord, NSEventModifierFlags chordMask) {
    NSMenuItem *entry = [[NSMenuItem alloc] initWithTitle:caption action:deed keyEquivalent:chord];
    if (chord.length > 0) entry.keyEquivalentModifierMask = chordMask;
    entry.target = nil; // responder chain (first responder = VesperLoom)
    [roster addItem:entry];
    return entry;
}

static NSMenu *vesperCraftSubmenu(NSString *caption) {
    NSMenu *roster = [[NSMenu alloc] initWithTitle:caption];
    roster.autoenablesItems = YES;
    return roster;
}

- (void)assembleRoster {
    NSMenu *masterRoster = [[NSMenu alloc] initWithTitle:@"Main Menu"];

    // Application menu
    NSString *productLabel = [[NSBundle mainBundle] objectForInfoDictionaryKey:@"CFBundleName"] ?: @"Terminal";
    NSMenu *appRoster = vesperCraftSubmenu(productLabel);
    vesperInstallMenuItem(appRoster, [@"About " stringByAppendingString:productLabel], @selector(orderFrontStandardAboutPanel:), @"", 0);
    [appRoster addItem:[NSMenuItem separatorItem]];
    vesperInstallMenuItem(appRoster, [@"Hide " stringByAppendingString:productLabel], @selector(hide:), @"h", NSEventModifierFlagCommand);
    vesperInstallMenuItem(appRoster, @"Hide Others", @selector(hideOtherApplications:), @"h",
              NSEventModifierFlagCommand | NSEventModifierFlagOption);
    vesperInstallMenuItem(appRoster, @"Show All", @selector(unhideAllApplications:), @"", 0);
    [appRoster addItem:[NSMenuItem separatorItem]];
    vesperInstallMenuItem(appRoster, [@"Quit " stringByAppendingString:productLabel], @selector(terminate:), @"q", NSEventModifierFlagCommand);
    NSMenuItem *appEntry = [[NSMenuItem alloc] initWithTitle:productLabel action:nil keyEquivalent:@""];
    appEntry.submenu = appRoster;
    [masterRoster addItem:appEntry];

    // Edit menu
    NSMenu *editRoster = vesperCraftSubmenu(@"Edit");
    vesperInstallMenuItem(editRoster, @"Copy", @selector(harvestClip:), @"c", NSEventModifierFlagCommand);
    vesperInstallMenuItem(editRoster, @"Paste", @selector(sowClip:), @"v", NSEventModifierFlagCommand);
    vesperInstallMenuItem(editRoster, @"Select All", @selector(gatherEverything:), @"a", NSEventModifierFlagCommand);
    NSMenuItem *editEntry = [[NSMenuItem alloc] initWithTitle:@"Edit" action:nil keyEquivalent:@""];
    editEntry.submenu = editRoster;
    [masterRoster addItem:editEntry];

    // View menu: the only "settings" are transient font size and clear buffer.
    NSMenu *viewRoster = vesperCraftSubmenu(@"View");
    vesperInstallMenuItem(viewRoster, @"Bigger", @selector(swellTypeSize:), @"+", NSEventModifierFlagCommand);
    vesperInstallMenuItem(viewRoster, @"Smaller", @selector(shrinkTypeSize:), @"-", NSEventModifierFlagCommand);
    vesperInstallMenuItem(viewRoster, @"Actual Size", @selector(restoreTypeSize:), @"0", NSEventModifierFlagCommand);
    [viewRoster addItem:[NSMenuItem separatorItem]];
    vesperInstallMenuItem(viewRoster, @"Clear Buffer", @selector(drainLedger:), @"k", NSEventModifierFlagCommand);
    NSMenuItem *viewEntry = [[NSMenuItem alloc] initWithTitle:@"View" action:nil keyEquivalent:@""];
    viewEntry.submenu = viewRoster;
    [masterRoster addItem:viewEntry];

    // Window menu
    NSMenu *windowRoster = vesperCraftSubmenu(@"Window");
    vesperInstallMenuItem(windowRoster, @"Minimize", @selector(performMiniaturize:), @"m", NSEventModifierFlagCommand);
    vesperInstallMenuItem(windowRoster, @"Zoom", @selector(performZoom:), @"", 0);
    [windowRoster addItem:[NSMenuItem separatorItem]];
    vesperInstallMenuItem(windowRoster, @"Bring All to Front", @selector(arrangeInFront:), @"", 0);
    NSMenuItem *windowEntry = [[NSMenuItem alloc] initWithTitle:@"Window" action:nil keyEquivalent:@""];
    windowEntry.submenu = windowRoster;
    [masterRoster addItem:windowEntry];

    [NSApp setMainMenu:masterRoster];
    [NSApp setWindowsMenu:windowRoster];
}

- (void)applicationDidFinishLaunching:(NSNotification *)dispatchNote {
    [self assembleRoster];
    self.stagehand = [[VesperStagehand alloc] init];
    [self.stagehand showWindow:nil];
    [self.stagehand.window makeKeyAndOrderFront:nil];
    [self.stagehand.window makeFirstResponder:self.stagehand.loom];
    if (@available(macOS 14.0, *)) {
        [NSApp activate];
    } else {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        [NSApp activateIgnoringOtherApps:YES];
#pragma clang diagnostic pop
    }
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)originator {
    return YES;
}

- (void)applicationWillTerminate:(NSNotification *)dispatchNote {
    [self.stagehand.conduit quench];
}

@end

int main(int argumentTally, const char *argumentVector[]) {
    @autoreleasepool {
        // wcwidth() is used for cell widths. Force a UTF-8 LC_CTYPE even when
        // the app is launched from Finder with no LANG set.
        if (!setlocale(LC_CTYPE, "en_US.UTF-8")) setlocale(LC_CTYPE, "UTF-8");

        NSApplication *orchestrator = [NSApplication sharedApplication];
        [orchestrator setActivationPolicy:NSApplicationActivationPolicyRegular];
        VesperPerch *herald = [[VesperPerch alloc] init];
        orchestrator.delegate = herald;
        [orchestrator run];
    }
    return 0;
}
