/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * DockMenuService.h -- AppKit NSMenu, used only on demand.
 *
 * Context menus and stack lists are built by DockCore as plain value
 * objects and handed to this service at the moment they are shown.  Nothing
 * here runs on the hover / magnification / animation path.
 */

#ifndef DOCK_MENU_SERVICE_H
#define DOCK_MENU_SERVICE_H

#import <Foundation/Foundation.h>
#import "DockTypes.h"

NS_ASSUME_NONNULL_BEGIN

@interface DockMenuEntry : NSObject
@property (nonatomic, copy) NSString *title;
@property (nonatomic) NSInteger command;
@property (nonatomic) BOOL isSeparator;
@property (nonatomic) BOOL isChecked;
@property (nonatomic) BOOL isEnabled;
@property (nonatomic, copy) NSString *keyEquivalent;
@property (nonatomic, copy) NSArray<DockMenuEntry *> *submenu;
+ (instancetype)entryWithTitle:(NSString *)title command:(NSInteger)command;
+ (instancetype)separatorEntry;
+ (instancetype)entryWithTitle:(NSString *)title
                       command:(NSInteger)command
                       checked:(BOOL)checked
                       enabled:(BOOL)enabled;
@end

@interface DockMenuService : NSObject

+ (instancetype)sharedService;

/* Approximate NSMenu size (points) for a list of entries, used to place the
 * menu on the correct side of the Dock before AppKit lays it out. */
+ (DockSize)estimatedSizeForEntries:(NSArray<DockMenuEntry *> *)entries;

/* Shows the menu modally.  `screenTopLeft` is in AppKit screen coordinates
 * (origin bottom-left), and is the requested top-left corner of the menu.
 * The handler runs on the main queue after tracking ends; `command` is -1
 * when dismissed without a selection. */
- (void)popUpEntries:(NSArray<DockMenuEntry *> *)entries
     atScreenTopLeft:(DockPoint)screenTopLeft
             handler:(void (^)(NSInteger command))handler;

/* Cancels any currently tracking Dock NSMenu (e.g. when a global IOHID click
 * lands outside the menu window). */
- (void)cancelActiveMenu;

@end

NS_ASSUME_NONNULL_END

#endif /* DOCK_MENU_SERVICE_H */
