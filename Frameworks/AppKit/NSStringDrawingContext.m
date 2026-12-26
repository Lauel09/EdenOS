/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSStringDrawingContext implementation. */
#import "NSStringDrawingContext.h"

@implementation NSStringDrawingContext {
    CGFloat _minimumScaleFactor;
    CGFloat _minimumTrackingAdjustment;
    NSUInteger _maximumNumberOfLines;
    CGFloat _actualScaleFactor;
    CGFloat _actualTrackingAdjustment;
    CGRect _totalBounds;
}

- (instancetype)init {
    self = [super init];
    if (self != nil) {
        _actualScaleFactor = 0.0;
        _totalBounds = CGRectZero;
    }
    return self;
}

- (CGFloat)minimumScaleFactor {
    return _minimumScaleFactor;
}

- (void)setMinimumScaleFactor:(CGFloat)minimumScaleFactor {
    _minimumScaleFactor = minimumScaleFactor;
}

- (CGFloat)minimumTrackingAdjustment {
    return _minimumTrackingAdjustment;
}

- (void)setMinimumTrackingAdjustment:(CGFloat)minimumTrackingAdjustment {
    _minimumTrackingAdjustment = minimumTrackingAdjustment;
}

- (NSUInteger)maximumNumberOfLines {
    return _maximumNumberOfLines;
}

- (void)setMaximumNumberOfLines:(NSUInteger)maximumNumberOfLines {
    _maximumNumberOfLines = maximumNumberOfLines;
}

- (CGFloat)actualScaleFactor {
    return _actualScaleFactor;
}

- (CGFloat)actualTrackingAdjustment {
    return _actualTrackingAdjustment;
}

- (CGRect)totalBounds {
    return _totalBounds;
}

- (void)_setActualScaleFactor:(CGFloat)scale totalBounds:(CGRect)bounds {
    _actualScaleFactor = scale;
    _totalBounds = bounds;
}

@end
