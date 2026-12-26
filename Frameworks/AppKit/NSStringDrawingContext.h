/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSStringDrawingContext — inputs and outputs for extended string drawing. */
#ifndef EDEN_NS_STRING_DRAWING_CONTEXT_H
#define EDEN_NS_STRING_DRAWING_CONTEXT_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>

NS_ASSUME_NONNULL_BEGIN

@interface NSStringDrawingContext : NSObject

@property CGFloat minimumScaleFactor;
@property CGFloat minimumTrackingAdjustment;
@property NSUInteger maximumNumberOfLines;

@property (readonly) CGFloat actualScaleFactor;
@property (readonly) CGFloat actualTrackingAdjustment;
@property (readonly) CGRect totalBounds;

- (void)_setActualScaleFactor:(CGFloat)scale totalBounds:(CGRect)bounds;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_STRING_DRAWING_CONTEXT_H */
