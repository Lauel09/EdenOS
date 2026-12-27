/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>

@class DUDiskItem;

typedef NS_ENUM(NSInteger, DUIconKind) {
    DUIconKindInternalDrive = 0,
    DUIconKindExternalDrive = 1,
    DUIconKindVolume = 2,
    DUIconKindDiskImage = 3,
    DUIconKindToolbarViewMenu = 10,
    DUIconKindToolbarVolumeAdd = 11,
    DUIconKindToolbarVolumeRemove = 12,
    DUIconKindToolbarFirstAid = 13,
    DUIconKindToolbarPartition = 14,
    DUIconKindToolbarErase = 15,
    DUIconKindToolbarRestore = 16,
    DUIconKindToolbarUnmount = 17,
    DUIconKindToolbarMount = 18,
    DUIconKindToolbarInfo = 19,
    DUIconKindInlineEject = 20,
};

DUIconKind DUIconKindForDiskItem(DUDiskItem *item);

@interface DUIconFactory : NSObject

+ (NSImage *)iconForKind:(DUIconKind)kind size:(CGFloat)pointSize;
+ (NSImage *)iconForKind:(DUIconKind)kind size:(CGFloat)pointSize dark:(BOOL)dark;
+ (NSImage *)iconForDiskItem:(DUDiskItem *)item size:(CGFloat)pointSize dark:(BOOL)dark;
+ (NSImage *)viewMenuToolbarIcon;

@end
