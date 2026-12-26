/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSRotationGestureRecognizer implementation. */
#import "NSRotationGestureRecognizer.h"

@implementation NSRotationGestureRecognizer {
    CGFloat _rotation;
}

- (CGFloat)rotation {
    return _rotation;
}

- (void)setRotation:(CGFloat)rotation {
    _rotation = rotation;
}

@end
