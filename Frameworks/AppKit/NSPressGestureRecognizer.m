/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSPressGestureRecognizer implementation. */
#import "NSPressGestureRecognizer.h"

@implementation NSPressGestureRecognizer {
    NSTimeInterval _minimumPressDuration;
    CGFloat _allowableMovement;
    NSUInteger _buttonMask;
    NSInteger _numberOfTouchesRequired;
}

- (instancetype)initWithTarget:(id)target action:(SEL)action {
    self = [super initWithTarget:target action:action];
    if (self != nil) {
        _minimumPressDuration = 0.5;
        _allowableMovement = 5.0;
        _buttonMask = 0x1;
        _numberOfTouchesRequired = 1;
    }
    return self;
}

- (NSTimeInterval)minimumPressDuration {
    return _minimumPressDuration;
}

- (void)setMinimumPressDuration:(NSTimeInterval)minimumPressDuration {
    _minimumPressDuration = minimumPressDuration;
}

- (CGFloat)allowableMovement {
    return _allowableMovement;
}

- (void)setAllowableMovement:(CGFloat)allowableMovement {
    _allowableMovement = allowableMovement;
}

- (NSUInteger)buttonMask {
    return _buttonMask;
}

- (void)setButtonMask:(NSUInteger)buttonMask {
    _buttonMask = buttonMask;
}

- (NSInteger)numberOfTouchesRequired {
    return _numberOfTouchesRequired;
}

- (void)setNumberOfTouchesRequired:(NSInteger)numberOfTouchesRequired {
    _numberOfTouchesRequired = numberOfTouchesRequired;
}

@end
