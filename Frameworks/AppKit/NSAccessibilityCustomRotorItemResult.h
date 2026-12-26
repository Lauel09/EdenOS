/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomRotorItemResult — one result from a rotor search. */
#ifndef EDEN_NS_ACCESSIBILITY_CUSTOM_ROTOR_ITEM_RESULT_H
#define EDEN_NS_ACCESSIBILITY_CUSTOM_ROTOR_ITEM_RESULT_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@protocol NSAccessibilityElement;

@interface NSAccessibilityCustomRotorItemResult : NSObject

- (instancetype)initWithTargetElement:
    (id<NSAccessibilityElement>)targetElement;
- (instancetype)initWithItemLoadingToken:(id<NSSecureCoding>)itemLoadingToken
                             customLabel:(NSString *)customLabel;

@property (nullable, weak, readonly) id<NSAccessibilityElement> targetElement;
@property (nullable, readonly) id<NSSecureCoding> itemLoadingToken;
@property NSRange targetRange;
@property (nullable, copy) NSString *customLabel;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_ACCESSIBILITY_CUSTOM_ROTOR_ITEM_RESULT_H */
