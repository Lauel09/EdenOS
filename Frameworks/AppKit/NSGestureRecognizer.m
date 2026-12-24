/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/NSGestureRecognizer.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSEvent.h>
#import <AppKit/NSView.h>
#import <Foundation/NSCoder.h>
#import <Foundation/NSArray.h>
#import <objc/runtime.h>

@implementation NSGestureRecognizer

- (instancetype)initWithTarget:(id)target action:(SEL)action {
    self = [super init];
    if (self) {
        _target = target;
        _action = action;
        _state = NSGestureRecognizerStatePossible;
        _enabled = YES;
        _lastLocationInWindow = NSZeroPoint;
    }
    return self;
}

- (id)init {
    return [self initWithTarget:nil action:NULL];
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [self init];
    if (self && [coder allowsKeyedCoding]) {
        if ([coder containsValueForKey:@"NSEnabled"])
            _enabled = [coder decodeBoolForKey:@"NSEnabled"];
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeBool:_enabled forKey:@"NSEnabled"];
    }
}

- (id)target { return _target; }
- (void)setTarget:(id)target { _target = target; }
- (SEL)action { return _action; }
- (void)setAction:(SEL)action { _action = action; }

- (NSGestureRecognizerState)state { return _state; }
- (void)setState:(NSGestureRecognizerState)state { _state = state; }

- (id<NSGestureRecognizerDelegate>)delegate { return _delegate; }
- (void)setDelegate:(id<NSGestureRecognizerDelegate>)delegate { _delegate = delegate; }

- (BOOL)isEnabled { return _enabled; }
- (void)setEnabled:(BOOL)enabled { _enabled = enabled; }

- (NSView *)view { return _view; }
- (void)_setView:(NSView *)view { _view = view; }

- (BOOL)delaysPrimaryMouseButtonEvents { return _delaysPrimaryMouseButtonEvents; }
- (void)setDelaysPrimaryMouseButtonEvents:(BOOL)flag { _delaysPrimaryMouseButtonEvents = flag; }
- (BOOL)delaysSecondaryMouseButtonEvents { return _delaysSecondaryMouseButtonEvents; }
- (void)setDelaysSecondaryMouseButtonEvents:(BOOL)flag { _delaysSecondaryMouseButtonEvents = flag; }
- (BOOL)delaysOtherMouseButtonEvents { return _delaysOtherMouseButtonEvents; }
- (void)setDelaysOtherMouseButtonEvents:(BOOL)flag { _delaysOtherMouseButtonEvents = flag; }
- (BOOL)delaysKeyEvents { return _delaysKeyEvents; }
- (void)setDelaysKeyEvents:(BOOL)flag { _delaysKeyEvents = flag; }
- (BOOL)delaysMagnificationEvents { return _delaysMagnificationEvents; }
- (void)setDelaysMagnificationEvents:(BOOL)flag { _delaysMagnificationEvents = flag; }
- (BOOL)delaysRotationEvents { return _delaysRotationEvents; }
- (void)setDelaysRotationEvents:(BOOL)flag { _delaysRotationEvents = flag; }

- (NSPoint)locationInView:(NSView *)view {
    if (view != nil)
        return [view convertPoint:_lastLocationInWindow fromView:nil];
    return _lastLocationInWindow;
}

- (void)reset {
    _state = NSGestureRecognizerStatePossible;
}

- (void)mouseDown:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}
- (void)mouseDragged:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}
- (void)mouseUp:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}
- (void)rightMouseDown:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}
- (void)rightMouseDragged:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}
- (void)rightMouseUp:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}
- (void)otherMouseDown:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}
- (void)otherMouseDragged:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}
- (void)otherMouseUp:(NSEvent *)event {
    if (event != nil) _lastLocationInWindow = [event locationInWindow];
}

@end

static char kEdenGestureRecognizersKey;

@implementation NSView (NSGestureRecognizer)

- (NSMutableArray *)_edenGestureRecognizersMutable {
    NSMutableArray *arr = objc_getAssociatedObject(self, &kEdenGestureRecognizersKey);
    if (arr == nil) {
        arr = [NSMutableArray array];
        objc_setAssociatedObject(self, &kEdenGestureRecognizersKey, arr, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    }
    return arr;
}

- (NSArray *)gestureRecognizers {
    NSMutableArray *arr = objc_getAssociatedObject(self, &kEdenGestureRecognizersKey);
    return arr ? [[arr copy] autorelease] : [NSArray array];
}

- (void)setGestureRecognizers:(NSArray *)gestureRecognizers {
    NSMutableArray *arr = [self _edenGestureRecognizersMutable];
    for (NSGestureRecognizer *gr in arr) {
        [gr _setView:nil];
    }
    [arr removeAllObjects];
    for (NSGestureRecognizer *gr in gestureRecognizers) {
        [gr _setView:self];
        [arr addObject:gr];
    }
}

- (void)addGestureRecognizer:(NSGestureRecognizer *)gestureRecognizer {
    if (gestureRecognizer == nil) return;
    NSMutableArray *arr = [self _edenGestureRecognizersMutable];
    if (![arr containsObject:gestureRecognizer]) {
        [gestureRecognizer _setView:self];
        [arr addObject:gestureRecognizer];
    }
}

- (void)removeGestureRecognizer:(NSGestureRecognizer *)gestureRecognizer {
    if (gestureRecognizer == nil) return;
    NSMutableArray *arr = objc_getAssociatedObject(self, &kEdenGestureRecognizersKey);
    if (arr != nil && [arr containsObject:gestureRecognizer]) {
        [gestureRecognizer _setView:nil];
        [arr removeObject:gestureRecognizer];
    }
}

@end

@implementation NSMagnificationGestureRecognizer

- (instancetype)initWithTarget:(id)target action:(SEL)action {
    self = [super initWithTarget:target action:action];
    if (self != nil) {
        _magnification = 0.0;
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        _magnification = 0.0;
    }
    return self;
}

- (void)reset {
    [super reset];
    _magnification = 0.0;
}

- (CGFloat)magnification {
    return _magnification;
}

- (void)setMagnification:(CGFloat)magnification {
    _magnification = magnification;
}

@end

@implementation NSPressGestureRecognizer

- (instancetype)initWithTarget:(id)target action:(SEL)action {
    self = [super initWithTarget:target action:action];
    if (self != nil) {
        _buttonMask = 0x1;
        _minimumPressDuration = 0.5;
        _allowableMovement = 5.0;
        _numberOfTouchesRequired = 1;
    }
    return self;
}

- (id)initWithCoder:(NSCoder *)coder {
    self = [super initWithCoder:coder];
    if (self != nil) {
        _buttonMask = 0x1;
        _minimumPressDuration = 0.5;
        _allowableMovement = 5.0;
        _numberOfTouchesRequired = 1;
        if ([coder allowsKeyedCoding]) {
            if ([coder containsValueForKey:@"NSButtonMask"])
                _buttonMask = (NSUInteger)[coder decodeIntegerForKey:@"NSButtonMask"];
            if ([coder containsValueForKey:@"NSMinimumPressDuration"])
                _minimumPressDuration = [coder decodeDoubleForKey:@"NSMinimumPressDuration"];
            if ([coder containsValueForKey:@"NSAllowableMovement"])
                _allowableMovement = (CGFloat)[coder decodeDoubleForKey:@"NSAllowableMovement"];
            if ([coder containsValueForKey:@"NSNumberOfTouchesRequired"])
                _numberOfTouchesRequired = [coder decodeIntegerForKey:@"NSNumberOfTouchesRequired"];
        }
    }
    return self;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    [super encodeWithCoder:coder];
    if ([coder allowsKeyedCoding]) {
        [coder encodeInteger:(NSInteger)_buttonMask forKey:@"NSButtonMask"];
        [coder encodeDouble:_minimumPressDuration forKey:@"NSMinimumPressDuration"];
        [coder encodeDouble:(double)_allowableMovement forKey:@"NSAllowableMovement"];
        [coder encodeInteger:_numberOfTouchesRequired forKey:@"NSNumberOfTouchesRequired"];
    }
}

- (NSUInteger)buttonMask {
    return _buttonMask;
}

- (void)setButtonMask:(NSUInteger)buttonMask {
    _buttonMask = buttonMask;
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

- (NSInteger)numberOfTouchesRequired {
    return _numberOfTouchesRequired;
}

- (void)setNumberOfTouchesRequired:(NSInteger)numberOfTouchesRequired {
    _numberOfTouchesRequired = numberOfTouchesRequired;
}

@end
