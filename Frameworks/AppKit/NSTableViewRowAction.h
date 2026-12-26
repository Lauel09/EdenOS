/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTableViewRowAction — swipe action descriptor for a table row. */
#ifndef EDEN_NS_TABLE_VIEW_ROW_ACTION_H
#define EDEN_NS_TABLE_VIEW_ROW_ACTION_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, NSTableViewRowActionStyle) {
    NSTableViewRowActionStyleRegular = 0,
    NSTableViewRowActionStyleDestructive = 1,
};

@class NSTableViewRowAction;
typedef void (^NSTableViewRowActionHandler)(NSTableViewRowAction *action, NSInteger row);

@interface NSTableViewRowAction : NSObject <NSCopying>

+ (instancetype)rowActionWithStyle:(NSTableViewRowActionStyle)style
                             title:(nullable NSString *)title
                           handler:(NSTableViewRowActionHandler)handler;

@property (readonly) NSTableViewRowActionStyle style;
@property (nullable, copy) NSString *title;
@property (nullable, readonly, copy) NSTableViewRowActionHandler handler;
@property (nullable, strong) id backgroundColor;
@property (nullable, strong) id image;
@property BOOL allowsFullSwipe;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TABLE_VIEW_ROW_ACTION_H */
