/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSSliderAccessoryBehavior — behavior object for NSSliderAccessory. */
#ifndef EDEN_NS_SLIDER_ACCESSORY_BEHAVIOR_H
#define EDEN_NS_SLIDER_ACCESSORY_BEHAVIOR_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class NSSliderAccessory;

@interface NSSliderAccessoryBehavior : NSObject <NSCoding, NSCopying>

+ (instancetype)automaticBehavior;
+ (instancetype)valueStepBehavior;
+ (instancetype)valueResetBehavior;
+ (instancetype)behaviorWithTarget:(nullable id)target action:(SEL)action;
+ (instancetype)behaviorWithHandler:(void (^)(NSSliderAccessory *accessory))handler;

- (BOOL)repeatsOnLongPressForAccessory:(NSSliderAccessory *)accessory;
- (void)handleAction:(nullable NSSliderAccessory *)accessory;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_SLIDER_ACCESSORY_BEHAVIOR_H */
