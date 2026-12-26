/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "DUAppDelegate.h"
#import "DUDiskModel.h"
#import "DUMainWindowController.h"

@interface DUAppDelegate () {
    DUDiskManager *_diskManager;
    DUMainWindowController *_mainController;
}
@end

@implementation DUAppDelegate

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    (void)notification;

    [self buildMenuBar];

    _diskManager = [[DUDiskManager alloc] init];
    _mainController = [[DUMainWindowController alloc] initWithDiskManager:_diskManager];
    [_mainController showWindow:self];
    [[_mainController window] makeKeyAndOrderFront:self];

    [self registerThemeObservers];
    [_diskManager startMonitoring];
    [NSApp activateIgnoringOtherApps:YES];
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    (void)notification;
    [_diskManager stopMonitoring];
    [[NSDistributedNotificationCenter defaultCenter] removeObserver:self];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

- (void)registerThemeObservers {
    NSDistributedNotificationCenter *dnc = [NSDistributedNotificationCenter defaultCenter];
    [dnc addObserver:self
            selector:@selector(themeDidChange:)
                name:@"AppleInterfaceThemeChangedNotification"
              object:nil];
    [dnc addObserver:self
            selector:@selector(themeDidChange:)
                name:@"org.edenos.harmony.themeChanged"
              object:nil];
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(themeDidChange:)
                                                 name:NSSystemColorsDidChangeNotification
                                               object:nil];
}

- (void)themeDidChange:(NSNotification *)notification {
    (void)notification;
    [_mainController refreshAppearance];
}

#pragma mark - Menu Bar (Public macOS Documentation — Unchecked Against Host Captures)

- (NSMenuItem *)addItemToMenu:(NSMenu *)menu
                        title:(NSString *)title
                       action:(SEL)action
                keyEquivalent:(NSString *)keyEquiv
                    modifiers:(NSEventModifierFlags)modifiers
                       target:(id)target {
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title
                                                  action:action
                                           keyEquivalent:keyEquiv ?: @""];
    if (modifiers != 0) {
        [item setKeyEquivalentModifierMask:modifiers];
    }
    [item setTarget:target];
    [menu addItem:item];
    return item;
}

- (NSMenuItem *)addDisabledItemToMenu:(NSMenu *)menu
                                title:(NSString *)title
                        keyEquivalent:(NSString *)keyEquiv
                            modifiers:(NSEventModifierFlags)modifiers {
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:title
                                                  action:@selector(disabledAction:)
                                           keyEquivalent:keyEquiv ?: @""];
    if (modifiers != 0) {
        [item setKeyEquivalentModifierMask:modifiers];
    }
    [item setTarget:self];
    [item setEnabled:NO];
    [menu addItem:item];
    return item;
}

- (void)buildMenuBar {
    NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@""];
    [NSApp setMainMenu:mainMenu];

    /* Disk Utility (Application menu) */
    NSMenuItem *appMenuItem = [[NSMenuItem alloc] initWithTitle:@"Disk Utility"
                                                         action:NULL
                                                  keyEquivalent:@""];
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"Disk Utility"];
    [self addItemToMenu:appMenu
                  title:@"About Disk Utility"
                 action:@selector(showAbout:)
          keyEquivalent:@""
              modifiers:0
                 target:self];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:appMenu
                  title:@"Hide Disk Utility"
                 action:@selector(hide:)
          keyEquivalent:@"h"
              modifiers:NSEventModifierFlagCommand
                 target:NSApp];
    [self addItemToMenu:appMenu
                  title:@"Hide Others"
                 action:@selector(hideOtherApplications:)
          keyEquivalent:@"h"
              modifiers:NSEventModifierFlagCommand | NSEventModifierFlagOption
                 target:NSApp];
    [self addItemToMenu:appMenu
                  title:@"Show All"
                 action:@selector(unhideAllApplications:)
          keyEquivalent:@""
              modifiers:0
                 target:NSApp];
    [appMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:appMenu
                  title:@"Quit Disk Utility"
                 action:@selector(terminate:)
          keyEquivalent:@"q"
              modifiers:NSEventModifierFlagCommand
                 target:NSApp];
    [appMenuItem setSubmenu:appMenu];
    [mainMenu addItem:appMenuItem];

    /* File menu */
    NSMenuItem *fileMenuItem = [[NSMenuItem alloc] initWithTitle:@"File"
                                                          action:NULL
                                                   keyEquivalent:@""];
    NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"File"];
    [self addDisabledItemToMenu:fileMenu
                          title:@"New Image"
                  keyEquivalent:@"n"
                      modifiers:NSEventModifierFlagCommand];
    [self addDisabledItemToMenu:fileMenu
                          title:@"Open Disk Image..."
                  keyEquivalent:@"o"
                      modifiers:NSEventModifierFlagCommand];
    [self addDisabledItemToMenu:fileMenu title:@"RAID Assistant..." keyEquivalent:@"" modifiers:0];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:fileMenu
                  title:@"Get Info"
                 action:@selector(showInfoPanel:)
          keyEquivalent:@"i"
              modifiers:NSEventModifierFlagCommand
                 target:self];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:fileMenu
                  title:@"Mount"
                 action:@selector(mountSelected:)
          keyEquivalent:@""
              modifiers:0
                 target:self];
    [self addItemToMenu:fileMenu
                  title:@"Unmount"
                 action:@selector(unmountSelected:)
          keyEquivalent:@""
              modifiers:0
                 target:self];
    [self addItemToMenu:fileMenu
                  title:@"Eject"
                 action:@selector(ejectSelected:)
          keyEquivalent:@"e"
              modifiers:NSEventModifierFlagCommand
                 target:self];
    [fileMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:fileMenu
                  title:@"Refresh"
                 action:@selector(refreshDisks:)
          keyEquivalent:@"r"
              modifiers:NSEventModifierFlagCommand
                 target:self];
    [fileMenuItem setSubmenu:fileMenu];
    [mainMenu addItem:fileMenuItem];

    /* Edit menu */
    NSMenuItem *editMenuItem = [[NSMenuItem alloc] initWithTitle:@"Edit"
                                                          action:NULL
                                                   keyEquivalent:@""];
    NSMenu *editMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [self addItemToMenu:editMenu
                  title:@"Copy"
                 action:@selector(copy:)
          keyEquivalent:@"c"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [self addItemToMenu:editMenu
                  title:@"Select All"
                 action:@selector(selectAll:)
          keyEquivalent:@"a"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [editMenu addItem:[NSMenuItem separatorItem]];
    [self addDisabledItemToMenu:editMenu title:@"Add APFS Volume..." keyEquivalent:@"" modifiers:0];
    [self addDisabledItemToMenu:editMenu
                          title:@"Delete APFS Volume..."
                  keyEquivalent:@""
                      modifiers:0];
    [self addDisabledItemToMenu:editMenu title:@"Erase..." keyEquivalent:@"" modifiers:0];
    [self addDisabledItemToMenu:editMenu title:@"Partition..." keyEquivalent:@"" modifiers:0];
    [self addDisabledItemToMenu:editMenu title:@"Restore..." keyEquivalent:@"" modifiers:0];
    [editMenuItem setSubmenu:editMenu];
    [mainMenu addItem:editMenuItem];

    /* View menu */
    NSMenuItem *viewMenuItem = [[NSMenuItem alloc] initWithTitle:@"View"
                                                          action:NULL
                                                   keyEquivalent:@""];
    NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
    [self addItemToMenu:viewMenu
                  title:@"Show Only Volumes"
                 action:@selector(showOnlyVolumes:)
          keyEquivalent:@"1"
              modifiers:NSEventModifierFlagCommand
                 target:self];
    [self addItemToMenu:viewMenu
                  title:@"Show All Devices"
                 action:@selector(showAllDevices:)
          keyEquivalent:@"2"
              modifiers:NSEventModifierFlagCommand
                 target:self];
    [viewMenu addItem:[NSMenuItem separatorItem]];
    [self addDisabledItemToMenu:viewMenu
                          title:@"Show APFS Snapshots"
                  keyEquivalent:@""
                      modifiers:0];
    [viewMenu addItem:[NSMenuItem separatorItem]];
    [self addItemToMenu:viewMenu
                  title:@"Hide Sidebar"
                 action:@selector(toggleSidebar:)
          keyEquivalent:@"s"
              modifiers:NSEventModifierFlagCommand | NSEventModifierFlagControl
                 target:self];
    [viewMenuItem setSubmenu:viewMenu];
    [mainMenu addItem:viewMenuItem];

    /* Images menu (disabled — Step 4) */
    NSMenuItem *imagesMenuItem = [[NSMenuItem alloc] initWithTitle:@"Images"
                                                            action:NULL
                                                     keyEquivalent:@""];
    NSMenu *imagesMenu = [[NSMenu alloc] initWithTitle:@"Images"];
    [self addDisabledItemToMenu:imagesMenu title:@"Convert..." keyEquivalent:@"" modifiers:0];
    [self addDisabledItemToMenu:imagesMenu title:@"Resize..." keyEquivalent:@"" modifiers:0];
    [self addDisabledItemToMenu:imagesMenu title:@"Verify..." keyEquivalent:@"" modifiers:0];
    [self addDisabledItemToMenu:imagesMenu
                          title:@"Scan Image for Restore..."
                  keyEquivalent:@""
                      modifiers:0];
    [imagesMenuItem setSubmenu:imagesMenu];
    [mainMenu addItem:imagesMenuItem];

    /* Window menu */
    NSMenuItem *windowMenuItem = [[NSMenuItem alloc] initWithTitle:@"Window"
                                                            action:NULL
                                                     keyEquivalent:@""];
    NSMenu *windowMenu = [[NSMenu alloc] initWithTitle:@"Window"];
    [self addItemToMenu:windowMenu
                  title:@"Minimize"
                 action:@selector(performMiniaturize:)
          keyEquivalent:@"m"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [self addItemToMenu:windowMenu
                  title:@"Close"
                 action:@selector(performClose:)
          keyEquivalent:@"w"
              modifiers:NSEventModifierFlagCommand
                 target:nil];
    [windowMenuItem setSubmenu:windowMenu];
    [mainMenu addItem:windowMenuItem];
    [NSApp setWindowsMenu:windowMenu];

    /* Help menu */
    NSMenuItem *helpMenuItem = [[NSMenuItem alloc] initWithTitle:@"Help"
                                                          action:NULL
                                                   keyEquivalent:@""];
    NSMenu *helpMenu = [[NSMenu alloc] initWithTitle:@"Help"];
    [self addDisabledItemToMenu:helpMenu
                          title:@"Disk Utility Help"
                  keyEquivalent:@"?"
                      modifiers:NSEventModifierFlagCommand];
    [helpMenuItem setSubmenu:helpMenu];
    [mainMenu addItem:helpMenuItem];
}

#pragma mark - Menu Actions & Validation

- (void)disabledAction:(id)sender {
    (void)sender;
}

- (void)showAbout:(id)sender {
    (void)sender;
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setAlertStyle:NSAlertStyleInformational];
    [alert setMessageText:@"Disk Utility"];
    [alert setInformativeText:@"Inspect, mount, unmount, and eject disks and volumes on EdenOS."];
    [alert addButtonWithTitle:@"OK"];
    [alert runModal];
}

- (void)showOnlyVolumes:(id)sender {
    [_mainController showOnlyVolumes:sender];
}

- (void)showAllDevices:(id)sender {
    [_mainController showAllDevices:sender];
}

- (void)toggleSidebar:(id)sender {
    [_mainController toggleSidebar:sender];
}

- (void)showInfoPanel:(id)sender {
    [_mainController showInfoPanel:sender];
}

- (void)refreshDisks:(id)sender {
    [_mainController refreshDisks:sender];
}

- (void)mountSelected:(id)sender {
    [_mainController mountSelectedItem:sender];
}

- (void)unmountSelected:(id)sender {
    [_mainController unmountSelectedItem:sender];
}

- (void)ejectSelected:(id)sender {
    [_mainController ejectSelectedItem:sender];
}

- (BOOL)validateMenuItem:(NSMenuItem *)menuItem {
    SEL action = [menuItem action];
    if (action == @selector(disabledAction:)) {
        return NO;
    }
    if (action == @selector(showOnlyVolumes:)) {
        [menuItem setState:(_diskManager.viewMode == DUDiskViewModeOnlyVolumes)
                               ? NSControlStateValueOn
                               : NSControlStateValueOff];
        return YES;
    }
    if (action == @selector(showAllDevices:)) {
        [menuItem setState:(_diskManager.viewMode == DUDiskViewModeAllDevices)
                               ? NSControlStateValueOn
                               : NSControlStateValueOff];
        return YES;
    }
    if (action == @selector(toggleSidebar:)) {
        [menuItem setTitle:_mainController.isSidebarHidden ? @"Show Sidebar" : @"Hide Sidebar"];
        return YES;
    }
    if (action == @selector(showInfoPanel:)) {
        return _mainController.selectedItem != nil;
    }
    if (action == @selector(mountSelected:)) {
        return [_diskManager canMountItem:_mainController.selectedItem];
    }
    if (action == @selector(unmountSelected:)) {
        return [_diskManager canUnmountItem:_mainController.selectedItem];
    }
    if (action == @selector(ejectSelected:)) {
        return [_diskManager canEjectItem:_mainController.selectedItem];
    }
    return YES;
}

@end
