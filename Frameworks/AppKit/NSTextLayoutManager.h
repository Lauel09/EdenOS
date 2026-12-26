/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLayoutManager — TextKit 2 layout coordinator. */
#ifndef EDEN_NS_TEXT_LAYOUT_MANAGER_H
#define EDEN_NS_TEXT_LAYOUT_MANAGER_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "NSTextRange.h"
#import "NSTextSelectionNavigation.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextContentManager, NSTextContainer, NSTextElement, NSTextLayoutFragment, NSTextViewportLayoutController, NSTextLayoutManager;

@protocol NSTextLayoutManagerDelegate <NSObject>
@optional
- (void)textLayoutManager:(NSTextLayoutManager *)textLayoutManager
       didInvalidateLayout:(NSTextRange *)range;
- (nullable NSTextLayoutFragment *)textLayoutManager:(NSTextLayoutManager *)textLayoutManager
                       textLayoutFragmentForLocation:(id<NSTextLocation>)location
                                      inTextElement:(NSTextElement *)textElement;
@end

@interface NSTextLayoutManager : NSObject <NSTextSelectionDataSource>

@property (nullable, weak) id<NSTextLayoutManagerDelegate> delegate;
@property (readonly, weak, nullable) NSTextContentManager *textContentManager;
@property (nullable, strong) NSTextContainer *textContainer;
@property BOOL usesFontLeading;
@property BOOL limitsLayoutForSuspiciousContents;
@property BOOL usesHyphenation;
@property (nullable, copy) NSArray *textSelections;
@property (nullable, strong) NSTextSelectionNavigation *textSelectionNavigation;
@property (readonly, nullable) NSTextRange *documentRange;
@property (readonly) CGRect usageBoundsForTextContainer;
@property (readonly, strong, nullable) NSTextViewportLayoutController *textViewportLayoutController;
@property (nullable, strong) NSOperationQueue *layoutQueue;

- (void)setTextContentManager:(nullable NSTextContentManager *)textContentManager;
- (void)replaceTextContentManager:(NSTextContentManager *)textContentManager;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_LAYOUT_MANAGER_H */
