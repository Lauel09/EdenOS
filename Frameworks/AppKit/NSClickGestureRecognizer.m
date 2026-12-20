/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSClickGestureRecognizer.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSEvent.h>
#import <Foundation/NSCoder.h>

@implementation NSClickGestureRecognizer

- (instancetype)initWithTarget:(id)target action:(SEL)action {
    self = [super initWithTarget:target action:action];
    if (self) {
        _buttonMask = 0x1;
        _numberOfClicksRequired = 1;
        _numberOfTouchesRequired = 1;
        _trackingClick = NO;
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self && [coder allowsKeyedCoding]) {
        _buttonMask = [coder containsValueForKey:@"NSButtonMask"]
            ? (NSUInteger)[coder decodeIntegerForKey:@"NSButtonMask"] : 0x1;
        _numberOfClicksRequired = [coder containsValueForKey:@"NSNumberOfClicksRequired"]
            ? [coder decodeIntegerForKey:@"NSNumberOfClicksRequired"] : 1;
        _numberOfTouchesRequired = [coder containsValueForKey:@"NSNumberOfTouchesRequired"]
            ? [coder decodeIntegerForKey:@"NSNumberOfTouchesRequired"] : 1;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        [coder encodeInteger:(NSInteger)_buttonMask forKey:@"NSButtonMask"];
        [coder encodeInteger:_numberOfClicksRequired forKey:@"NSNumberOfClicksRequired"];
        [coder encodeInteger:_numberOfTouchesRequired forKey:@"NSNumberOfTouchesRequired"];
    }
}

- (NSUInteger)buttonMask { return _buttonMask; }
- (void)setButtonMask:(NSUInteger)buttonMask { _buttonMask = buttonMask; }

- (NSInteger)numberOfClicksRequired { return _numberOfClicksRequired; }
- (void)setNumberOfClicksRequired:(NSInteger)count { _numberOfClicksRequired = count; }

- (NSInteger)numberOfTouchesRequired { return _numberOfTouchesRequired; }
- (void)setNumberOfTouchesRequired:(NSInteger)count { _numberOfTouchesRequired = count; }

- (void)_dispatchAction {
    if (_action == NULL)
        return;
    if (NSApp != nil) {
        [NSApp sendAction:_action to:_target from:self];
    } else if (_target != nil && [_target respondsToSelector:_action]) {
        [_target performSelector:_action withObject:self];
    }
}

- (void)_handleButtonDown:(NSEvent *)event maskBit:(NSUInteger)bit {
    if (!_enabled || (_buttonMask & bit) == 0)
        return;
    if ([_delegate respondsToSelector:@selector(gestureRecognizerShouldBegin:)]) {
        if (![_delegate gestureRecognizerShouldBegin:self]) {
            _state = NSGestureRecognizerStateFailed;
            return;
        }
    }
    if (event != nil)
        _lastLocationInWindow = [event locationInWindow];
    _trackingClick = YES;
    _state = NSGestureRecognizerStateBegan;
}

- (void)_handleButtonUp:(NSEvent *)event maskBit:(NSUInteger)bit {
    if (!_enabled || (_buttonMask & bit) == 0 || !_trackingClick)
        return;
    _trackingClick = NO;
    if (event != nil)
        _lastLocationInWindow = [event locationInWindow];
    NSInteger clicks = (event != nil) ? [event clickCount] : 1;
    if (clicks <= 0) clicks = 1;
    if (clicks >= _numberOfClicksRequired) {
        _state = NSGestureRecognizerStateEnded;
        [self _dispatchAction];
    } else {
        _state = NSGestureRecognizerStatePossible;
    }
}

- (void)mouseDown:(NSEvent *)event {
    [self _handleButtonDown:event maskBit:0x1];
}

- (void)mouseUp:(NSEvent *)event {
    [self _handleButtonUp:event maskBit:0x1];
}

- (void)rightMouseDown:(NSEvent *)event {
    [self _handleButtonDown:event maskBit:0x2];
}

- (void)rightMouseUp:(NSEvent *)event {
    [self _handleButtonUp:event maskBit:0x2];
}

- (void)otherMouseDown:(NSEvent *)event {
    [self _handleButtonDown:event maskBit:0x4];
}

- (void)otherMouseUp:(NSEvent *)event {
    [self _handleButtonUp:event maskBit:0x4];
}

- (void)reset {
    [super reset];
    _trackingClick = NO;
}

@end
