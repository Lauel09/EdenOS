/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSAccessibilityCustomChooserItemResult — result item for a custom chooser. */
#ifndef EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_ITEM_RESULT_H
#define EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_ITEM_RESULT_H

#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSAccessibilityCustomChooserItemResult : NSObject

- (instancetype)initWithTargetElement:(nullable id)targetElement
                          targetRange:(nullable NSValue *)targetRange;

@property (nullable, weak) id targetElement;
@property (nullable, strong) NSValue *targetRange;
@property (nullable, copy) NSString *descriptionOverride;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_ACCESSIBILITY_CUSTOM_CHOOSER_ITEM_RESULT_H */
