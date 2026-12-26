/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSStepperTouchBarItem — Touch Bar item presenting a numeric stepper. */
#ifndef EDEN_NS_STEPPER_TOUCH_BAR_ITEM_H
#define EDEN_NS_STEPPER_TOUCH_BAR_ITEM_H

#import <Foundation/Foundation.h>
#import <AppKit/NSTouchBar.h>

NS_ASSUME_NONNULL_BEGIN

@class NSFormatter;

@interface NSStepperTouchBarItem : NSTouchBarItem

+ (instancetype)stepperTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                         formatter:(NSFormatter *)formatter;
+ (instancetype)stepperTouchBarItemWithIdentifier:(NSTouchBarItemIdentifier)identifier
                                    drawingHandler:(void (^)(NSRect rect, double value))drawingHandler;

@property (nullable, readonly, strong) NSFormatter *formatter;
@property double maxValue;
@property double minValue;
@property double increment;
@property double value;
@property (nullable, weak) id target;
@property SEL action;
@property (copy) NSString *customizationLabel;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_STEPPER_TOUCH_BAR_ITEM_H */
