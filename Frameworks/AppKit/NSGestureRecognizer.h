/* SPDX-License-Identifier: MPL-2.0 */
#import <Foundation/NSObject.h>
#import <Foundation/NSGeometry.h>
#import <AppKit/AppKitExport.h>
#import <AppKit/NSView.h>

@class NSEvent, NSCoder;

enum {
    NSGestureRecognizerStatePossible = 0,
    NSGestureRecognizerStateBegan = 1,
    NSGestureRecognizerStateChanged = 2,
    NSGestureRecognizerStateEnded = 3,
    NSGestureRecognizerStateCancelled = 4,
    NSGestureRecognizerStateFailed = 5,
    NSGestureRecognizerStateRecognized = NSGestureRecognizerStateEnded,
};
typedef NSInteger NSGestureRecognizerState;

@protocol NSGestureRecognizerDelegate <NSObject>
@optional
- (BOOL)gestureRecognizerShouldBegin:(id)gestureRecognizer;
@end

@interface NSGestureRecognizer : NSObject <NSCoding> {
    id _target;
    SEL _action;
    NSGestureRecognizerState _state;
    id<NSGestureRecognizerDelegate> _delegate;
    BOOL _enabled;
    NSView *_view;
    BOOL _delaysPrimaryMouseButtonEvents;
    BOOL _delaysSecondaryMouseButtonEvents;
    BOOL _delaysOtherMouseButtonEvents;
    BOOL _delaysKeyEvents;
    BOOL _delaysMagnificationEvents;
    BOOL _delaysRotationEvents;
    NSPoint _lastLocationInWindow;
}

- (instancetype)initWithTarget:(id)target action:(SEL)action;

- (id)target;
- (void)setTarget:(id)target;
- (SEL)action;
- (void)setAction:(SEL)action;

- (NSGestureRecognizerState)state;
- (void)setState:(NSGestureRecognizerState)state;

- (id<NSGestureRecognizerDelegate>)delegate;
- (void)setDelegate:(id<NSGestureRecognizerDelegate>)delegate;

- (BOOL)isEnabled;
- (void)setEnabled:(BOOL)enabled;

- (NSView *)view;
- (void)_setView:(NSView *)view;

- (BOOL)delaysPrimaryMouseButtonEvents;
- (void)setDelaysPrimaryMouseButtonEvents:(BOOL)flag;
- (BOOL)delaysSecondaryMouseButtonEvents;
- (void)setDelaysSecondaryMouseButtonEvents:(BOOL)flag;
- (BOOL)delaysOtherMouseButtonEvents;
- (void)setDelaysOtherMouseButtonEvents:(BOOL)flag;
- (BOOL)delaysKeyEvents;
- (void)setDelaysKeyEvents:(BOOL)flag;
- (BOOL)delaysMagnificationEvents;
- (void)setDelaysMagnificationEvents:(BOOL)flag;
- (BOOL)delaysRotationEvents;
- (void)setDelaysRotationEvents:(BOOL)flag;

- (NSPoint)locationInView:(NSView *)view;
- (void)reset;

- (void)mouseDown:(NSEvent *)event;
- (void)mouseDragged:(NSEvent *)event;
- (void)mouseUp:(NSEvent *)event;
- (void)rightMouseDown:(NSEvent *)event;
- (void)rightMouseDragged:(NSEvent *)event;
- (void)rightMouseUp:(NSEvent *)event;
- (void)otherMouseDown:(NSEvent *)event;
- (void)otherMouseDragged:(NSEvent *)event;
- (void)otherMouseUp:(NSEvent *)event;

@end

@interface NSView (NSGestureRecognizer)
- (NSArray *)gestureRecognizers;
- (void)setGestureRecognizers:(NSArray *)gestureRecognizers;
- (void)addGestureRecognizer:(NSGestureRecognizer *)gestureRecognizer;
- (void)removeGestureRecognizer:(NSGestureRecognizer *)gestureRecognizer;
@end

@interface NSMagnificationGestureRecognizer : NSGestureRecognizer {
    CGFloat _magnification;
}

- (CGFloat)magnification;
- (void)setMagnification:(CGFloat)magnification;

@end

@interface NSPressGestureRecognizer : NSGestureRecognizer {
    NSUInteger _buttonMask;
    NSTimeInterval _minimumPressDuration;
    CGFloat _allowableMovement;
    NSInteger _numberOfTouchesRequired;
}

- (NSUInteger)buttonMask;
- (void)setButtonMask:(NSUInteger)buttonMask;

- (NSTimeInterval)minimumPressDuration;
- (void)setMinimumPressDuration:(NSTimeInterval)minimumPressDuration;

- (CGFloat)allowableMovement;
- (void)setAllowableMovement:(CGFloat)allowableMovement;

- (NSInteger)numberOfTouchesRequired;
- (void)setNumberOfTouchesRequired:(NSInteger)numberOfTouchesRequired;

@end
