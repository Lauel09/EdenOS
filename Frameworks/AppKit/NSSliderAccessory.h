/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSSliderAccessory — accessory view object for a slider. */
#ifndef EDEN_NS_SLIDER_ACCESSORY_H
#define EDEN_NS_SLIDER_ACCESSORY_H

#import <Foundation/Foundation.h>
#import <AppKit/NSSliderAccessoryBehavior.h>

NS_ASSUME_NONNULL_BEGIN

@class NSImage, NSSlider;

@interface NSSliderAccessory : NSObject <NSCoding>

+ (instancetype)accessoryWithImage:(NSImage *)image;

@property (copy) NSSliderAccessoryBehavior *behavior;
@property (getter=isEnabled) BOOL enabled;
@property (nullable, weak) NSSlider *enclosingSlider;
@property (readonly) BOOL repeatsOnLongPress;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_SLIDER_ACCESSORY_H */
