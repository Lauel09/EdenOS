/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPathControlItem — one component item of an NSPathControl path. */
#ifndef EDEN_NS_PATH_CONTROL_ITEM_H
#define EDEN_NS_PATH_CONTROL_ITEM_H

#import <Foundation/Foundation.h>

@class NSImage;

NS_ASSUME_NONNULL_BEGIN

@interface NSPathControlItem : NSObject

@property (copy) NSString *title;
@property (copy) NSAttributedString *attributedTitle;
@property (nullable, strong) NSImage *image;
@property (nullable, strong) NSURL *URL;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_PATH_CONTROL_ITEM_H */
