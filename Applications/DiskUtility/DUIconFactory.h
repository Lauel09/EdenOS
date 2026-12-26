/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Cocoa/Cocoa.h>

typedef NS_ENUM(NSInteger, DUIconKind) {
    DUIconKindInternalDrive = 0,
    DUIconKindExternalDrive,
    DUIconKindVolume,
    DUIconKindDiskImage,
    DUIconKindToolbarSidebar,
    DUIconKindToolbarAddVolume,
    DUIconKindToolbarRemoveVolume,
    DUIconKindToolbarFirstAid,
    DUIconKindToolbarPartition,
    DUIconKindToolbarErase,
    DUIconKindToolbarRestore,
    DUIconKindToolbarUnmount,
    DUIconKindToolbarMount,
    DUIconKindToolbarInfo,
    DUIconKindInlineEject,
};

@interface DUIconFactory : NSObject

+ (NSImage *)iconForKind:(DUIconKind)kind size:(CGFloat)size;

@end
