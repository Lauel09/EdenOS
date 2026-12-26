/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSMenuItemBadge — menu item badge value with count or custom text. */
#ifndef EDEN_NS_MENU_ITEM_BADGE_H
#define EDEN_NS_MENU_ITEM_BADGE_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, NSMenuItemBadgeType) {
    NSMenuItemBadgeTypeNone = 0,
    NSMenuItemBadgeTypeUpdates = 1,
    NSMenuItemBadgeTypeNewItems = 2,
    NSMenuItemBadgeTypeAlerts = 3,
};

@interface NSMenuItemBadge : NSObject <NSCopying>

+ (instancetype)updatesWithCount:(NSInteger)itemCount;
+ (instancetype)newItemsWithCount:(NSInteger)itemCount;
+ (instancetype)alertsWithCount:(NSInteger)itemCount;
- (instancetype)initWithCount:(NSInteger)itemCount;
- (instancetype)initWithCount:(NSInteger)itemCount type:(NSMenuItemBadgeType)type;
- (instancetype)initWithString:(NSString *)string;

@property (readonly) NSInteger itemCount;
@property (readonly) NSMenuItemBadgeType type;
@property (nullable, readonly, copy) NSString *stringValue;
@property (readonly, getter=isEmpty) BOOL empty;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_MENU_ITEM_BADGE_H */
