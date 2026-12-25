/* SPDX-License-Identifier: MPL-2.0 */
/* NSTextLayoutManager — TextKit 2 layout coordinator. */
#ifndef EDEN_NS_TEXT_LAYOUT_MANAGER_H
#define EDEN_NS_TEXT_LAYOUT_MANAGER_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "NSTextRange.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextContentManager, NSTextContainer, NSTextSelectionNavigation, NSTextLayoutManager;

@protocol NSTextLayoutManagerDelegate <NSObject>
@optional
- (void)textLayoutManager:(NSTextLayoutManager *)textLayoutManager
       didInvalidateLayout:(NSTextRange *)range;
@end

@interface NSTextLayoutManager : NSObject

@property (nullable, weak) id<NSTextLayoutManagerDelegate> delegate;
@property (readonly, weak, nullable) NSTextContentManager *textContentManager;
@property (nullable, strong) NSTextContainer *textContainer;
@property BOOL usesFontLeading;
@property BOOL limitsLayoutForSuspiciousContents;
@property BOOL usesHyphenation;
@property (nullable, copy) NSArray *textSelections;
@property (readonly, strong, nullable) NSTextSelectionNavigation *textSelectionNavigation;
@property (readonly, nullable) NSTextRange *documentRange;
@property (readonly) CGRect usageBoundsForTextContainer;

- (void)setTextContentManager:(nullable NSTextContentManager *)textContentManager;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_LAYOUT_MANAGER_H */
