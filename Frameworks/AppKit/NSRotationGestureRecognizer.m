/* SPDX-License-Identifier: MPL-2.0 */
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
