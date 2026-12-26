/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSButtonTouchBarItem — Touch Bar item presenting a button. */
#ifndef EDEN_NS_BUTTON_TOUCH_BAR_ITEM_H
#define EDEN_NS_BUTTON_TOUCH_BAR_ITEM_H

#import <Foundation/Foundation.h>
#import <AppKit/NSTouchBar.h>

NS_ASSUME_NONNULL_BEGIN

@class NSImage, NSColor;

@interface NSButtonTouchBarItem : NSTouchBarItem

+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                           title:(nullable NSString *)title
                                          target:(nullable id)target
                                          action:(nullable SEL)action;
+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                           image:(nullable NSImage *)image
                                          target:(nullable id)target
                                          action:(nullable SEL)action;
+ (instancetype)buttonTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                           title:(nullable NSString *)title
                                           image:(nullable NSImage *)image
                                          target:(nullable id)target
                                          action:(nullable SEL)action;

@property (copy) NSString *title;
@property (nullable, strong) NSImage *image;
@property (nullable, copy) NSColor *bezelColor;
@property (nullable, weak) id target;
@property SEL action;
@property (getter=isEnabled) BOOL enabled;
@property (copy) NSString *customizationLabel;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_BUTTON_TOUCH_BAR_ITEM_H */
