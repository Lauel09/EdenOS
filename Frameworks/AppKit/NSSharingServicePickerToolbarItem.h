/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSSharingServicePickerToolbarItem — toolbar Share button item. */
#ifndef EDEN_NS_SHARING_SERVICE_PICKER_TOOLBAR_ITEM_H
#define EDEN_NS_SHARING_SERVICE_PICKER_TOOLBAR_ITEM_H

#import <Foundation/Foundation.h>
#import <AppKit/NSToolbarItem.h>
#import <AppKit/NSSharingService.h>

NS_ASSUME_NONNULL_BEGIN

@class NSSharingServicePickerToolbarItem;

@protocol NSSharingServicePickerToolbarItemDelegate <NSSharingServicePickerDelegate>
@required
- (NSArray *)itemsForSharingServicePickerToolbarItem:(NSSharingServicePickerToolbarItem *)pickerToolbarItem;
@optional
- (BOOL)validateToolbarItem:(NSToolbarItem *)item;
@end

@interface NSSharingServicePickerToolbarItem : NSToolbarItem

@property (nullable, weak) id<NSSharingServicePickerToolbarItemDelegate> delegate;
@property (readonly, getter=isShowing) BOOL showing;

- (void)share:(nullable id)sender;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_SHARING_SERVICE_PICKER_TOOLBAR_ITEM_H */
