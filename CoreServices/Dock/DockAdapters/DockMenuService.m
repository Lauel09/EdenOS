/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockMenuService.m -- AppKit NSMenu, used only while a menu is on screen.
 *
 * DockCore builds the menu as plain value objects; this service converts
 * them to NSMenu/NSMenuItem on demand, runs the modal tracking loop and
 * reports the chosen command back.  Nothing here runs on hover, magnification
 * or any per-frame path.
 */

#import "DockMenuService.h"
#import <AppKit/NSMenu.h>
#import <AppKit/NSMenuItem.h>
#import <AppKit/NSCell.h>
#import <AppKit/NSScreen.h>

@implementation DockMenuEntry

+ (instancetype)entryWithTitle:(NSString *)title command:(NSInteger)command {
    DockMenuEntry *e = [[DockMenuEntry alloc] init];
    e.title = title != nil ? title : @"";
    e.command = command;
    e.isEnabled = YES;
    e.keyEquivalent = @"";
    return e;
}

+ (instancetype)separatorEntry {
    DockMenuEntry *e = [[DockMenuEntry alloc] init];
    e.title = @"";
    e.isSeparator = YES;
    e.isEnabled = NO;
    e.keyEquivalent = @"";
    return e;
}

+ (instancetype)entryWithTitle:(NSString *)title
                       command:(NSInteger)command
                       checked:(BOOL)checked
                       enabled:(BOOL)enabled {
    DockMenuEntry *e = [self entryWithTitle:title command:command];
    e.isChecked = checked;
    e.isEnabled = enabled;
    return e;
}

@end

@interface DockMenuService () {
    NSInteger _selectedCommand;
    __weak NSMenu *_activeMenu;
}
- (NSMenu *)buildMenuForEntries:(NSArray<DockMenuEntry *> *)entries;
- (void)dockMenuItemSelected:(NSMenuItem *)sender;
@end

@implementation DockMenuService

+ (instancetype)sharedService {
    static DockMenuService *shared = nil;
    if (shared == nil) {
        shared = [[DockMenuService alloc] init];
    }
    return shared;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _selectedCommand = -1;
    }
    return self;
}

+ (DockSize)estimatedSizeForEntries:(NSArray<DockMenuEntry *> *)entries {
    CGFloat width = 190.0;
    CGFloat rows = 0.0;
    for (DockMenuEntry *e in entries) {
        rows += 1.0;
        if (e.isSeparator) {
            continue;
        }
        CGFloat w = 46.0 + (e.isChecked ? 18.0 : 0.0) + (e.submenu.count > 0 ? 20.0 : 0.0) +
                    (CGFloat)[e.title length] * 7.2;
        if (w > width) {
            width = w;
        }
    }
    if (width > 440.0) {
        width = 440.0;
    }
    DockSize size;
    size.width = ceil(width);
    size.height = rows * 24.0 + 12.0;
    return size;
}

- (NSMenu *)buildMenuForEntries:(NSArray<DockMenuEntry *> *)entries {
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Dock"];
    [menu setAutoenablesItems:NO];
    for (DockMenuEntry *e in entries) {
        if (e.isSeparator) {
            [menu addItem:[NSMenuItem separatorItem]];
            continue;
        }
        NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:(e.title != nil ? e.title : @"")
                                                      action:@selector(dockMenuItemSelected:)
                                               keyEquivalent:(e.keyEquivalent != nil ? e.keyEquivalent : @"")];
        item.target = self;
        item.tag = e.command;
        item.enabled = e.isEnabled;
        item.state = e.isChecked ? NSOnState : NSOffState;
        if (e.submenu.count > 0) {
            NSMenu *sub = [self buildMenuForEntries:e.submenu];
            [item setSubmenu:sub];
        }
        [menu addItem:item];
    }
    return menu;
}

- (void)dockMenuItemSelected:(NSMenuItem *)sender {
    _selectedCommand = [sender tag];
}

- (void)popUpEntries:(NSArray<DockMenuEntry *> *)entries
     atScreenTopLeft:(DockPoint)screenTopLeft
             handler:(void (^)(NSInteger command))handler {
    _selectedCommand = -1;
    NSMenu *menu = [self buildMenuForEntries:entries];
    CGFloat screenH = 0.0;
    NSScreen *mainScreen = [NSScreen mainScreen];
    if (mainScreen != nil) {
        screenH = [mainScreen frame].size.height;
    }
    CGFloat appKitY = (screenH > 0.0) ? (screenH - (CGFloat)screenTopLeft.y)
                                      : (CGFloat)screenTopLeft.y;
    _activeMenu = menu;
    [menu popUpMenuPositioningItem:nil
                        atLocation:NSMakePoint((CGFloat)screenTopLeft.x, appKitY)
                            inView:nil];
    _activeMenu = nil;
    NSInteger command = _selectedCommand;
    _selectedCommand = -1;
    if (handler != nil) {
        handler(command);
    }
}

- (void)cancelActiveMenu {
    NSMenu *menu = _activeMenu;
    if (menu != nil) {
        [menu cancelTracking];
    }
}

@end
