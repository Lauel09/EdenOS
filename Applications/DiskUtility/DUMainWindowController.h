/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>
#import "DUDiskModel.h"

@interface DUMainWindowController
    : NSWindowController <DUDiskManagerDelegate, NSOutlineViewDataSource, NSOutlineViewDelegate,
                          NSSplitViewDelegate, NSToolbarDelegate, NSWindowDelegate>

@property (nonatomic, readonly) DUDiskManager *diskManager;
@property (nonatomic, readonly) DUDiskItem *selectedItem;
@property (nonatomic, readonly) BOOL isSidebarHidden;

- (instancetype)initWithDiskManager:(DUDiskManager *)diskManager;

- (void)showOnlyVolumes:(id)sender;
- (void)showAllDevices:(id)sender;
- (void)toggleSidebar:(id)sender;
- (void)showInfoPanel:(id)sender;
- (void)refreshDisks:(id)sender;
- (void)mountOrUnmountSelectedItem:(id)sender;
- (void)mountSelectedItem:(id)sender;
- (void)unmountSelectedItem:(id)sender;
- (void)ejectSelectedItem:(id)sender;
- (void)refreshAppearance;

@end
