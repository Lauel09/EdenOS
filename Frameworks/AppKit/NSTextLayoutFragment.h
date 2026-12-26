/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSTextLayoutFragment — laid-out geometry for a text element. */
#ifndef EDEN_NS_TEXT_LAYOUT_FRAGMENT_H
#define EDEN_NS_TEXT_LAYOUT_FRAGMENT_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>
#import "NSTextRange.h"

NS_ASSUME_NONNULL_BEGIN

@class NSTextElement, NSTextLayoutManager, NSTextLineFragment;

typedef NS_OPTIONS(NSUInteger, NSTextLayoutFragmentEnumerationOptions) {
    NSTextLayoutFragmentEnumerationOptionsNone = 0,
    NSTextLayoutFragmentEnumerationOptionsReverse = (1 << 0),
    NSTextLayoutFragmentEnumerationOptionsEstimatesSize = (1 << 1),
    NSTextLayoutFragmentEnumerationOptionsEnsuresLayout = (1 << 2),
    NSTextLayoutFragmentEnumerationOptionsEnsuresExtraLineFragment = (1 << 3),
};

typedef NS_ENUM(NSUInteger, NSTextLayoutFragmentState) {
    NSTextLayoutFragmentStateNone = 0,
    NSTextLayoutFragmentStateEstimatedUsageBounds = 1,
    NSTextLayoutFragmentStateCalculatedUsageBounds = 2,
    NSTextLayoutFragmentStateLayoutAvailable = 3,
};

@interface NSTextLayoutFragment : NSObject

- (instancetype)initWithTextElement:(nullable NSTextElement *)textElement
                              range:(nullable NSTextRange *)rangeInElement;

@property (readonly, weak, nullable) NSTextLayoutManager *textLayoutManager;
@property (readonly, weak, nullable) NSTextElement *textElement;
@property (readonly, nullable) NSTextRange *rangeInElement;
@property (readonly, copy, nullable) NSArray<NSTextLineFragment *> *textLineFragments;
@property NSTextLayoutFragmentState state;
@property (readonly) CGRect layoutFragmentFrame;
@property (readonly) CGRect renderingSurfaceBounds;
@property (readonly) CGFloat leadingPadding;
@property (readonly) CGFloat trailingPadding;
@property (readonly) CGFloat topMargin;
@property (readonly) CGFloat bottomMargin;
@property (nullable, strong) NSOperationQueue *layoutQueue;
@property (readonly, copy) NSArray *textAttachmentViewProviders;

- (nullable NSTextLineFragment *)textLineFragmentForVerticalOffset:(CGFloat)verticalOffset
                                                 requiresExactMatch:(BOOL)requiresExactMatch;
- (nullable NSTextLineFragment *)textLineFragmentForTextLocation:(id<NSTextLocation>)textLocation
                                               isUpstreamAffinity:(BOOL)isUpstreamAffinity;
- (void)drawAtPoint:(CGPoint)point inContext:(CGContextRef)context;
- (CGRect)frameForTextAttachmentAtLocation:(id<NSTextLocation>)location;
- (void)invalidateLayout;

/* Engine-facing layout state used by the layout manager and oracles. */
- (void)setTextLayoutManager:(nullable NSTextLayoutManager *)textLayoutManager;
- (void)setTextLineFragments:(nullable NSArray<NSTextLineFragment *> *)textLineFragments;
- (void)setLayoutFragmentFrame:(CGRect)layoutFragmentFrame;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_TEXT_LAYOUT_FRAGMENT_H */
