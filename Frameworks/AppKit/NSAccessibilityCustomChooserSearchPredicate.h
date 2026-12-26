/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomChooserSearchPredicate — custom chooser search request. */
#ifndef EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_SEARCH_PREDICATE_H
#define EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_SEARCH_PREDICATE_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@class NSAccessibilityCustomChooserItemResult;

typedef NS_ENUM(NSInteger, NSAccessibilityCustomChooserSearchDirection) {
    NSAccessibilityCustomChooserSearchDirectionPrevious = 0,
    NSAccessibilityCustomChooserSearchDirectionNext = 1,
};

@interface NSAccessibilityCustomChooserSearchPredicate : NSObject

@property (nullable, strong)
    NSAccessibilityCustomChooserItemResult *currentItem;
@property NSAccessibilityCustomChooserSearchDirection searchDirection;
@property (copy) NSString *filterText;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_SEARCH_PREDICATE_H */
