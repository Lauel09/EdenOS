/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSPanGestureRecognizer.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSEvent.h>
#import <Foundation/NSCoder.h>

@implementation NSPanGestureRecognizer

- (instancetype)initWithTarget:(id)target action:(SEL)action {
    self = [super initWithTarget:target action:action];
    if (self != nil) {
        _buttonMask = 0x1;
        _numberOfTouchesRequired = 1;
        _initialLocationInWindow = NSZeroPoint;
        _translationInWindow = NSZeroPoint;
        _velocityInWindow = NSZeroPoint;
        _lastEventTimestamp = 0.0;
        _trackingPan = NO;
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil && [coder allowsKeyedCoding]) {
        _buttonMask = [coder containsValueForKey:@"NSButtonMask"]
                          ? (NSUInteger)[coder decodeIntegerForKey:@"NSButtonMask"]
                          : 0x1;
        _numberOfTouchesRequired =
            [coder containsValueForKey:@"NSNumberOfTouchesRequired"]
                ? [coder decodeIntegerForKey:@"NSNumberOfTouchesRequired"]
                : 1;
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        [coder encodeInteger:(NSInteger)_buttonMask forKey:@"NSButtonMask"];
        [coder encodeInteger:_numberOfTouchesRequired forKey:@"NSNumberOfTouchesRequired"];
    }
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

- (void)setNumberOfTouchesRequired:(NSInteger)count {
    _numberOfTouchesRequired = count;
}

- (NSPoint)translationInView:(NSView *)view {
    if (view == nil) {
        return _translationInWindow;
    }
    NSPoint originInView = [view convertPoint:NSZeroPoint fromView:nil];
    NSPoint deltaInView = [view convertPoint:_translationInWindow fromView:nil];
    return NSMakePoint(deltaInView.x - originInView.x, deltaInView.y - originInView.y);
}

- (void)setTranslation:(NSPoint)translation inView:(NSView *)view {
    if (view == nil) {
        _translationInWindow = translation;
        return;
    }
    NSPoint originInWin = [view convertPoint:NSZeroPoint toView:nil];
    NSPoint deltaInWin = [view convertPoint:translation toView:nil];
    _translationInWindow = NSMakePoint(deltaInWin.x - originInWin.x, deltaInWin.y - originInWin.y);
}

- (NSPoint)velocityInView:(NSView *)view {
    if (view == nil) {
        return _velocityInWindow;
    }
    NSPoint originInView = [view convertPoint:NSZeroPoint fromView:nil];
    NSPoint velInView = [view convertPoint:_velocityInWindow fromView:nil];
    return NSMakePoint(velInView.x - originInView.x, velInView.y - originInView.y);
}

- (void)_dispatchAction {
    if (_action == NULL) {
        return;
    }
    if (NSApp != nil) {
        [NSApp sendAction:_action to:_target from:self];
    } else if (_target != nil && [_target respondsToSelector:_action]) {
        [_target performSelector:_action withObject:self];
    }
}

- (void)_handleDown:(NSEvent *)event maskBit:(NSUInteger)bit {
    if (!_enabled || (_buttonMask & bit) == 0) {
        return;
    }
    if ([_delegate respondsToSelector:@selector(gestureRecognizerShouldBegin:)]) {
        if (![_delegate gestureRecognizerShouldBegin:self]) {
            _state = NSGestureRecognizerStateFailed;
            return;
        }
    }
    NSPoint loc = (event != nil) ? [event locationInWindow] : NSZeroPoint;
    _initialLocationInWindow = loc;
    _lastLocationInWindow = loc;
    _translationInWindow = NSZeroPoint;
    _velocityInWindow = NSZeroPoint;
    _lastEventTimestamp = (event != nil) ? [event timestamp] : 0.0;
    _trackingPan = YES;
}

- (void)_handleDragged:(NSEvent *)event maskBit:(NSUInteger)bit {
    if (!_enabled || (_buttonMask & bit) == 0 || !_trackingPan) {
        return;
    }
    NSPoint loc = (event != nil) ? [event locationInWindow] : _lastLocationInWindow;
    CGFloat dx = loc.x - _lastLocationInWindow.x;
    CGFloat dy = loc.y - _lastLocationInWindow.y;
    _translationInWindow.x += dx;
    _translationInWindow.y += dy;

    NSTimeInterval ts = (event != nil) ? [event timestamp] : _lastEventTimestamp;
    NSTimeInterval dt = ts - _lastEventTimestamp;
    if (dt > 1e-6) {
        _velocityInWindow = NSMakePoint(dx / (CGFloat)dt, dy / (CGFloat)dt);
    }
    _lastLocationInWindow = loc;
    _lastEventTimestamp = ts;

    if (_state == NSGestureRecognizerStatePossible) {
        _state = NSGestureRecognizerStateBegan;
    } else {
        _state = NSGestureRecognizerStateChanged;
    }
    [self _dispatchAction];
}

- (void)_handleUp:(NSEvent *)event maskBit:(NSUInteger)bit {
    if (!_enabled || (_buttonMask & bit) == 0 || !_trackingPan) {
        return;
    }
    _trackingPan = NO;
    if (event != nil) {
        _lastLocationInWindow = [event locationInWindow];
    }
    if (_state == NSGestureRecognizerStateBegan || _state == NSGestureRecognizerStateChanged) {
        _state = NSGestureRecognizerStateEnded;
        [self _dispatchAction];
    } else {
        _state = NSGestureRecognizerStatePossible;
    }
}

- (void)mouseDown:(NSEvent *)event {
    [self _handleDown:event maskBit:0x1];
}

- (void)mouseDragged:(NSEvent *)event {
    [self _handleDragged:event maskBit:0x1];
}

- (void)mouseUp:(NSEvent *)event {
    [self _handleUp:event maskBit:0x1];
}

- (void)rightMouseDown:(NSEvent *)event {
    [self _handleDown:event maskBit:0x2];
}

- (void)rightMouseDragged:(NSEvent *)event {
    [self _handleDragged:event maskBit:0x2];
}

- (void)rightMouseUp:(NSEvent *)event {
    [self _handleUp:event maskBit:0x2];
}

- (void)otherMouseDown:(NSEvent *)event {
    [self _handleDown:event maskBit:0x4];
}

- (void)otherMouseDragged:(NSEvent *)event {
    [self _handleDragged:event maskBit:0x4];
}

- (void)otherMouseUp:(NSEvent *)event {
    [self _handleUp:event maskBit:0x4];
}

- (void)reset {
    [super reset];
    _trackingPan = NO;
    _initialLocationInWindow = NSZeroPoint;
    _translationInWindow = NSZeroPoint;
    _velocityInWindow = NSZeroPoint;
    _lastEventTimestamp = 0.0;
}

@end
