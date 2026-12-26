/* SPDX-License-Identifier: MPL-2.0 */
/* NSMagnificationGestureRecognizer implementation. */
#import "NSMagnificationGestureRecognizer.h"

@implementation NSMagnificationGestureRecognizer {
    CGFloat _magnification;
}

- (CGFloat)magnification {
    return _magnification;
}

- (void)setMagnification:(CGFloat)magnification {
    _magnification = magnification;
}

@end
