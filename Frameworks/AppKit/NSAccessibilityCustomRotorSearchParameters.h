/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomRotorSearchParameters — search request value object. */
#ifndef EDEN_NS_ACCESSIBILITY_CUSTOM_ROTOR_SEARCH_PARAMETERS_H
#define EDEN_NS_ACCESSIBILITY_CUSTOM_ROTOR_SEARCH_PARAMETERS_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class NSAccessibilityCustomRotorItemResult;

typedef NS_ENUM(NSInteger, NSAccessibilityCustomRotorSearchDirection) {
    NSAccessibilityCustomRotorSearchDirectionPrevious = 0,
    NSAccessibilityCustomRotorSearchDirectionNext = 1,
};

@interface NSAccessibilityCustomRotorSearchParameters : NSObject

@property (nullable, strong) NSAccessibilityCustomRotorItemResult *currentItem;
@property NSAccessibilityCustomRotorSearchDirection searchDirection;
@property (copy) NSString *filterString;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_ACCESSIBILITY_CUSTOM_ROTOR_SEARCH_PARAMETERS_H */
