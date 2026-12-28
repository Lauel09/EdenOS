/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2010 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <Foundation/Foundation.h>
#import <AppKit/AppKitExport.h>

@class NSWindow, NSGraphicsContext, NSTrackingArea, NSView;
struct __CGEvent;

typedef enum {
    NSLeftMouseDown = 1,
    NSLeftMouseUp = 2,
    NSRightMouseDown = 3,
    NSRightMouseUp = 4,
    NSMouseMoved = 5,
    NSLeftMouseDragged = 6,
    NSRightMouseDragged = 7,
    NSMouseEntered = 8,
    NSMouseExited = 9,
    NSKeyDown = 10,
    NSKeyUp = 11,
    NSFlagsChanged = 12,
    NSPeriodic = 13,
    NSCursorUpdate = 14,
    NSPlatformSpecific = 15,
    NSPlatformSpecificDisplayEvent = 16,
    NSAppKitSystem = 17,
    /* SDK: NSEventTypeScrollWheel = 22 (AppKit/NSEvent.h on the reference
     * Mac; host probe: CG scroll event -> NSEvent type 22).  The old ravyn
     * value 18 is NSEventTypeRotate on Apple and broke unmodified binaries
     * that compare event.type against NSScrollWheel. */
    NSScrollWheel = 22,
    NSOtherMouseDown = 25,
    NSOtherMouseUp = 26,
    NSOtherMouseDragged = 27,
    NSApplicationDefined = 19,
    NSAppKitDefined = 20
} NSEventType;

typedef unsigned long long NSEventMask;

enum {
    NSLeftMouseDownMask = 1 << NSLeftMouseDown,
    NSLeftMouseUpMask = 1 << NSLeftMouseUp,
    NSRightMouseDownMask = 1 << NSRightMouseDown,
    NSRightMouseUpMask = 1 << NSRightMouseUp,
    NSMouseMovedMask = 1 << NSMouseMoved,
    NSLeftMouseDraggedMask = 1 << NSLeftMouseDragged,
    NSRightMouseDraggedMask = 1 << NSRightMouseDragged,
    NSMouseEnteredMask = 1 << NSMouseEntered,
    NSMouseExitedMask = 1 << NSMouseExited,
    NSKeyDownMask = 1 << NSKeyDown,
    NSKeyUpMask = 1 << NSKeyUp,
    NSFlagsChangedMask = 1 << NSFlagsChanged,
    NSPeriodicMask = 1 << NSPeriodic,
    NSCursorUpdateMask = 1 << NSCursorUpdate,
    NSScrollWheelMask = 1 << NSScrollWheel,
    NSOtherMouseDownMask = 1 << NSOtherMouseDown,
    NSOtherMouseUpMask = 1 << NSOtherMouseUp,
    NSOtherMouseDraggedMask = 1 << NSOtherMouseDragged,
    NSApplicationDefinedMask = 1 << NSApplicationDefined,
    NSAppKitDefinedMask = 1 << NSAppKitDefined,
    NSAnyEventMask = 0xffffffff,

    NSPlatformSpecificDisplayMask = 1 << NSPlatformSpecificDisplayEvent,
};

typedef NSUInteger NSEventModifierFlags;

enum {
    NSAlphaShiftKeyMask = 1 << 16,
    NSShiftKeyMask = 1 << 17,
    NSControlKeyMask = 1 << 18,
    NSAlternateKeyMask = 1 << 19,
    NSCommandKeyMask = 1 << 20,
    NSNumericPadKeyMask = 1 << 21,
    NSHelpKeyMask = 1 << 22,
    NSFunctionKeyMask = 1 << 23,
    NSDeviceIndependentModifierFlagsMask = 0xffff0000UL
};

/* SDK NSEvent.h: NSEventPhase is NS_OPTIONS(NSUInteger, ...).  A legacy
 * (discrete wheel) scroll event has phase == NSEventPhaseNone. */
typedef NSUInteger NSEventPhase;
enum {
    NSEventPhaseNone = 0,
    NSEventPhaseBegan = 1 << 0,
    NSEventPhaseStationary = 1 << 1,
    NSEventPhaseChanged = 1 << 2,
    NSEventPhaseEnded = 1 << 3,
    NSEventPhaseCancelled = 1 << 4,
    NSEventPhaseMayBegin = 1 << 5,
};

typedef NSInteger NSEventGestureAxis;
enum {
    NSEventGestureAxisNone = 0,
    NSEventGestureAxisHorizontal = 1,
    NSEventGestureAxisVertical = 2,
};

typedef NSUInteger NSEventSwipeTrackingOptions;
enum {
    NSEventSwipeTrackingLockDirection = 1 << 0,
    NSEventSwipeTrackingClampGestureAmount = 1 << 1,
};

typedef NSInteger NSPressureBehavior;
enum {
    NSPressureBehaviorUnknown = -1,
    NSPressureBehaviorPrimaryDefault = 0,
    NSPressureBehaviorPrimaryClick = 1,
    NSPressureBehaviorPrimaryGeneric = 2,
    NSPressureBehaviorPrimaryAccelerator = 3,
    NSPressureBehaviorPrimaryDeepClick = 5,
    NSPressureBehaviorPrimaryDeepDrag = 6,
};

enum {
    NSUpArrowFunctionKey = 0xF700,
    NSDownArrowFunctionKey = 0xF701,
    NSLeftArrowFunctionKey = 0xF702,
    NSRightArrowFunctionKey = 0xF703,
    NSF1FunctionKey = 0xF704,
    NSF2FunctionKey = 0xF705,
    NSF3FunctionKey = 0xF706,
    NSF4FunctionKey = 0xF707,
    NSF5FunctionKey = 0xF708,
    NSF6FunctionKey = 0xF709,
    NSF7FunctionKey = 0xF70A,
    NSF8FunctionKey = 0xF70B,
    NSF9FunctionKey = 0xF70C,
    NSF10FunctionKey = 0xF70D,
    NSF11FunctionKey = 0xF70E,
    NSF12FunctionKey = 0xF70F,
    NSF13FunctionKey = 0xF710,
    NSF14FunctionKey = 0xF711,
    NSF15FunctionKey = 0xF712,
    NSF16FunctionKey = 0xF713,
    NSF17FunctionKey = 0xF714,
    NSF18FunctionKey = 0xF715,
    NSF19FunctionKey = 0xF716,
    NSF20FunctionKey = 0xF717,
    NSF21FunctionKey = 0xF718,
    NSF22FunctionKey = 0xF719,
    NSF23FunctionKey = 0xF71A,
    NSF24FunctionKey = 0xF71B,
    NSF25FunctionKey = 0xF71C,
    NSF26FunctionKey = 0xF71D,
    NSF27FunctionKey = 0xF71E,
    NSF28FunctionKey = 0xF71F,
    NSF29FunctionKey = 0xF720,
    NSF30FunctionKey = 0xF721,
    NSF31FunctionKey = 0xF722,
    NSF32FunctionKey = 0xF723,
    NSF33FunctionKey = 0xF724,
    NSF34FunctionKey = 0xF725,
    NSF35FunctionKey = 0xF726,
    NSInsertFunctionKey = 0xF727,
    NSDeleteFunctionKey = 0xF728,
    NSHomeFunctionKey = 0xF729,
    NSBeginFunctionKey = 0xF72A,
    NSEndFunctionKey = 0xF72B,
    NSPageUpFunctionKey = 0xF72C,
    NSPageDownFunctionKey = 0xF72D,
    NSPrintScreenFunctionKey = 0xF72E,
    NSScrollLockFunctionKey = 0xF72F,
    NSPauseFunctionKey = 0xF730,
    NSSysReqFunctionKey = 0xF731,
    NSBreakFunctionKey = 0xF732,
    NSResetFunctionKey = 0xF733,
    NSStopFunctionKey = 0xF734,
    NSMenuFunctionKey = 0xF735,
    NSUserFunctionKey = 0xF736,
    NSSystemFunctionKey = 0xF737,
    NSPrintFunctionKey = 0xF738,
    NSClearLineFunctionKey = 0xF739,
    NSClearDisplayFunctionKey = 0xF73A,
    NSInsertLineFunctionKey = 0xF73B,
    NSDeleteLineFunctionKey = 0xF73C,
    NSInsertCharFunctionKey = 0xF73D,
    NSDeleteCharFunctionKey = 0xF73E,
    NSPrevFunctionKey = 0xF73F,
    NSNextFunctionKey = 0xF740,
    NSSelectFunctionKey = 0xF741,
    NSExecuteFunctionKey = 0xF742,
    NSUndoFunctionKey = 0xF743,
    NSRedoFunctionKey = 0xF744,
    NSFindFunctionKey = 0xF745,
    NSHelpFunctionKey = 0xF746,
    NSModeSwitchFunctionKey = 0xF747
};

enum {
    NSApplicationActivated = 0,
    NSApplicationDeactivated = 1
};

@interface NSEvent : NSObject {
    int _type;
    NSTimeInterval _timestamp;
    NSPoint _locationInWindow;
    NSUInteger _modifierFlags;
    NSInteger _windowNumber;
}

+ (NSPoint)mouseLocation;
+ (NSUInteger)modifierFlags;

- initWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(unsigned)modifierFlags window:(NSWindow *)window;

// FIXME: get rid of
+ (NSEvent *)mouseEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(unsigned int)modifierFlags window:(NSWindow *)window clickCount:(int)clickCount deltaX:(float)deltaX deltaY:(float)deltaY;

// FIXME: get rid of
+ (NSEvent *)mouseEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(unsigned)modifierFlags window:(NSWindow *)window deltaY:(float)deltaY;

+ (NSEvent *)enterExitEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSUInteger)flags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNumber context:(NSGraphicsContext *)context eventNumber:(NSInteger)eventNumber trackingNumber:(NSInteger)tracking userData:(void *)userData;

+ (NSEvent *)mouseEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSUInteger)flags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNumber context:(NSGraphicsContext *)context eventNumber:(NSInteger)eventNumber clickCount:(NSInteger)clickCount pressure:(float)pressure;

+ (NSEvent *)keyEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(unsigned int)modifierFlags timestamp:(NSTimeInterval)timestamp windowNumber:(int)windowNumber context:(NSGraphicsContext *)context characters:(NSString *)characters charactersIgnoringModifiers:(NSString *)charactersIgnoringModifiers isARepeat:(BOOL)isARepeat keyCode:(unsigned short)keyCode;

+ (NSEvent *)otherEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSUInteger)flags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNum context:(NSGraphicsContext *)context subtype:(short)subtype data1:(NSInteger)data1 data2:(NSInteger)data2;

- (NSEventType)type;
- (NSTimeInterval)timestamp;
- (NSPoint)locationInWindow;
- (unsigned)modifierFlags;
- (NSWindow *)window;
- (NSInteger)windowNumber;

- (int)clickCount;
- (NSInteger)buttonNumber;
/* SDK NSEvent.h: deltaX/Y/Z are CGFloat (double on 64-bit); declared as
 * double here so NSEvent.h need not import CoreGraphics. */
- (double)deltaX;
- (double)deltaY;
- (double)deltaZ;

/* SDK NSEvent.h (10.7+).  scrollingDeltaX/Y are CGFloat (double on 64-bit);
 * declared as double here so NSEvent.h need not import CoreGraphics.  For a
 * discrete wheel event -hasPreciseScrollingDeltas is NO and the scrolling
 * deltas equal deltaX/deltaY (multiply by line/row height to scroll).  A
 * legacy wheel event has phase/momentumPhase == NSEventPhaseNone. */
- (BOOL)hasPreciseScrollingDeltas;
- (double)scrollingDeltaX;
- (double)scrollingDeltaY;
- (NSEventPhase)phase;
- (NSEventPhase)momentumPhase;
- (BOOL)isDirectionInvertedFromDevice;

/* Gesture, pressure, touch, and swipe tracking APIs (macOS 10.5-10.12+). */
- (double)magnification;
- (float)rotation;
- (NSInteger)stage;
- (double)stageTransition;
- (NSUInteger)associatedEventsMask;
- (NSPressureBehavior)pressureBehavior;
- (void)trackSwipeEventWithOptions:(NSEventSwipeTrackingOptions)options
          dampenAmountThresholdMin:(double)minDampenThreshold
                               max:(double)maxDampenThreshold
                      usingHandler:(void (^)(double gestureAmount,
                                             NSEventPhase phase,
                                             BOOL isComplete,
                                             BOOL *stop))trackingHandler;
- (NSSet *)touchesMatchingPhase:(NSUInteger)phase inView:(NSView *)view;
- (NSSet *)allTouches;
- (NSSet *)touchesForView:(NSView *)view;
- (NSArray *)coalescedTouchesForTouch:(id)touch;

/* CoreGraphics CGEventRef bridge (macOS 10.5+). */
+ (NSEvent *)eventWithCGEvent:(struct __CGEvent *)cgEvent;
- (struct __CGEvent *)CGEvent;

/* Class-level swipe, coalescing, and input timing settings (macOS 10.5-10.7+). */
+ (NSUInteger)pressedMouseButtons;
+ (BOOL)isSwipeTrackingFromScrollEventsEnabled;
+ (BOOL)isMouseCoalescingEnabled;
+ (void)setMouseCoalescingEnabled:(BOOL)flag;
+ (NSTimeInterval)doubleClickInterval;
+ (NSTimeInterval)keyRepeatDelay;
+ (NSTimeInterval)keyRepeatInterval;

- (NSString *)characters;
- (NSString *)charactersIgnoringModifiers;
- (unsigned short)keyCode;

+ (void)startPeriodicEventsAfterDelay:(NSTimeInterval)delay withPeriod:(NSTimeInterval)period;
+ (void)stopPeriodicEvents;

+ (id)addGlobalMonitorForEventsMatchingMask:(NSEventMask)mask handler:(void (^)(NSEvent *event))block;
+ (id)addLocalMonitorForEventsMatchingMask:(NSEventMask)mask handler:(NSEvent *(^)(NSEvent *event))block;
+ (void)removeMonitor:(id)eventMonitor;

- (short)subtype;
- (NSInteger)data1;
- (NSInteger)data2;
- (NSInteger)trackingNumber;
- (NSTrackingArea *)trackingArea;
- (void *)userData;

@end

APPKIT_EXPORT unsigned NSEventMaskFromType(NSEventType type);

typedef NS_OPTIONS(NSUInteger, NSTouchPhase) {
    NSTouchPhaseBegan = 1U << 0,
    NSTouchPhaseMoved = 1U << 1,
    NSTouchPhaseStationary = 1U << 2,
    NSTouchPhaseEnded = 1U << 3,
    NSTouchPhaseCancelled = 1U << 4,
    NSTouchPhaseTouching = NSTouchPhaseBegan | NSTouchPhaseMoved | NSTouchPhaseStationary,
    NSTouchPhaseAny = NSUIntegerMax
};

@class NSView;

@interface NSTouch : NSObject <NSCopying> {
    id<NSObject, NSCopying> _identity;
    NSTouchPhase _phase;
    NSPoint _normalizedPosition;
    BOOL _resting;
    id _device;
    NSSize _deviceSize;
    NSInteger _type;
    NSPoint _location;
    NSPoint _previousLocation;
}

@property (readonly, strong) id<NSObject, NSCopying> identity;
@property (readonly) NSTouchPhase phase;
@property (readonly) NSPoint normalizedPosition;
@property (readonly, getter=isResting) BOOL resting;
@property (readonly, strong) id device;
@property (readonly) NSSize deviceSize;
@property (readonly) NSInteger type;

- (NSPoint)locationInView:(NSView *)view;
- (NSPoint)previousLocationInView:(NSView *)view;

@end
