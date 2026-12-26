/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSComboButton — push button with a primary action and a pull-down menu. */
#ifndef EDEN_NS_COMBO_BUTTON_H
#define EDEN_NS_COMBO_BUTTON_H

#import <Foundation/Foundation.h>
#import <AppKit/NSControl.h>

NS_ASSUME_NONNULL_BEGIN

@class NSMenu, NSImage;

typedef NS_ENUM(NSInteger, NSComboButtonStyle) {
    NSComboButtonStyleSplit = 0,
    NSComboButtonStyleUnified = 1,
};

@interface NSComboButton : NSControl

+ (instancetype)comboButtonWithTitle:(NSString *)title
                                menu:(nullable NSMenu *)menu
                              target:(nullable id)target
                              action:(nullable SEL)action;
+ (instancetype)comboButtonWithImage:(NSImage *)image
                                menu:(nullable NSMenu *)menu
                              target:(nullable id)target
                              action:(nullable SEL)action;
+ (instancetype)comboButtonWithTitle:(NSString *)title
                               image:(nullable NSImage *)image
                                menu:(nullable NSMenu *)menu
                              target:(nullable id)target
                              action:(nullable SEL)action;

@property (nullable, copy) NSString *title;
@property (nullable, strong) NSImage *image;
@property NSImageScaling imageScaling;
@property (nullable, strong) NSMenu *menu;
@property NSComboButtonStyle style;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_COMBO_BUTTON_H */
