/* Copyright (c) 2006-2007 Christopher J. W. Lloyd
                 2010 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSEvent.h>
#import <AppKit/NSEvent_mouse.h>
#import <AppKit/NSEvent_keyboard.h>
#import <AppKit/NSEvent_periodic.h>
#import <AppKit/NSEvent_other.h>
#import <AppKit/NSApplication.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSDisplay.h>
#import <CoreGraphics/CGEvent.h>
#import <Foundation/NSDate.h>
#import <Foundation/NSException.h>
#import <Foundation/NSUserDefaults.h>
#import <os/lock.h>

@interface _EdenEventMonitor : NSObject {
@public
    NSEventMask _mask;
    BOOL _isGlobal;
    NSEvent *(^_localHandler)(NSEvent *event);
    void (^_globalHandler)(NSEvent *event);
}
@end

@implementation _EdenEventMonitor
- (void)dealloc {
    [_localHandler release];
    [_globalHandler release];
    [super dealloc];
}
@end

static os_unfair_lock sEventMonitorLock = OS_UNFAIR_LOCK_INIT;
static NSMutableArray *sLocalEventMonitors = nil;
static NSMutableArray *sGlobalEventMonitors = nil;
static BOOL sMouseCoalescingEnabled = YES;

@interface _EdenCGEvent : NSEvent {
    CGEventRef _cgEvent;
}
- (id)initWithCGEventRef:(CGEventRef)cgEvent;
@end

@implementation _EdenCGEvent

- (id)initWithCGEventRef:(CGEventRef)cgEvent {
    if (cgEvent == NULL) {
        [self release];
        return nil;
    }
    CGEventType cgType = CGEventGetType(cgEvent);
    CGPoint loc = CGEventGetLocation(cgEvent);
    CGEventFlags flags = CGEventGetFlags(cgEvent);
    self = [super initWithType:(NSEventType)cgType
                      location:NSMakePoint(loc.x, loc.y)
                 modifierFlags:(unsigned)flags
                        window:nil];
    if (self != nil) {
        CFRetain(cgEvent);
        _cgEvent = cgEvent;
        CGEventTimestamp ts = CGEventGetTimestamp(cgEvent);
        if (ts != 0) {
            _timestamp = (NSTimeInterval)ts / 1000000000.0;
        }
    }
    return self;
}

- (void)dealloc {
    if (_cgEvent != NULL) {
        CFRelease(_cgEvent);
        _cgEvent = NULL;
    }
    [super dealloc];
}

- (struct __CGEvent *)CGEvent {
    return _cgEvent;
}

- (BOOL)hasPreciseScrollingDeltas {
    if (_type != NSScrollWheel || _cgEvent == NULL) {
        return NO;
    }
    return CGEventGetIntegerValueField(_cgEvent, kCGScrollWheelEventIsContinuous) != 0;
}

- (double)scrollingDeltaX {
    if (_type != NSScrollWheel || _cgEvent == NULL) {
        return 0.0;
    }
    if ([self hasPreciseScrollingDeltas]) {
        return (double)CGEventGetIntegerValueField(_cgEvent, kCGScrollWheelEventPointDeltaAxis2);
    }
    return (double)CGEventGetIntegerValueField(_cgEvent, kCGScrollWheelEventDeltaAxis2);
}

- (double)scrollingDeltaY {
    if (_type != NSScrollWheel || _cgEvent == NULL) {
        return 0.0;
    }
    if ([self hasPreciseScrollingDeltas]) {
        return (double)CGEventGetIntegerValueField(_cgEvent, kCGScrollWheelEventPointDeltaAxis1);
    }
    return (double)CGEventGetIntegerValueField(_cgEvent, kCGScrollWheelEventDeltaAxis1);
}

- (CGFloat)deltaX {
    if (_cgEvent == NULL) {
        return 0.0;
    }
    if (_type == NSScrollWheel) {
        return (CGFloat)CGEventGetDoubleValueField(_cgEvent, kCGScrollWheelEventDeltaAxis2);
    }
    return (CGFloat)CGEventGetDoubleValueField(_cgEvent, kCGMouseEventDeltaX);
}

- (CGFloat)deltaY {
    if (_cgEvent == NULL) {
        return 0.0;
    }
    if (_type == NSScrollWheel) {
        return (CGFloat)CGEventGetDoubleValueField(_cgEvent, kCGScrollWheelEventDeltaAxis1);
    }
    return (CGFloat)CGEventGetDoubleValueField(_cgEvent, kCGMouseEventDeltaY);
}

- (NSEventPhase)phase {
    if (_type != NSScrollWheel || _cgEvent == NULL) {
        return NSEventPhaseNone;
    }
    return (NSEventPhase)CGEventGetIntegerValueField(_cgEvent, kCGScrollWheelEventScrollPhase);
}

- (NSEventPhase)momentumPhase {
    if (_type != NSScrollWheel || _cgEvent == NULL) {
        return NSEventPhaseNone;
    }
    return (NSEventPhase)CGEventGetIntegerValueField(_cgEvent, kCGScrollWheelEventMomentumPhase);
}

- (NSInteger)clickCount {
    if (_cgEvent == NULL) {
        return 0;
    }
    return (NSInteger)CGEventGetIntegerValueField(_cgEvent, kCGMouseEventClickState);
}

- (NSInteger)buttonNumber {
    if (_cgEvent == NULL) {
        return [super buttonNumber];
    }
    return (NSInteger)CGEventGetIntegerValueField(_cgEvent, kCGMouseEventButtonNumber);
}

- (unsigned short)keyCode {
    if (_cgEvent == NULL) {
        return 0xFFFF;
    }
    return (unsigned short)CGEventGetIntegerValueField(_cgEvent, kCGKeyboardEventKeycode);
}

- (BOOL)isARepeat {
    if (_cgEvent == NULL) {
        return NO;
    }
    return CGEventGetIntegerValueField(_cgEvent, kCGKeyboardEventAutorepeat) != 0;
}

- (NSString *)characters {
    if (_cgEvent == NULL || (_type != NSKeyDown && _type != NSKeyUp)) {
        return nil;
    }
    UniChar buf[16];
    UniCharCount actual = 0;
    CGEventKeyboardGetUnicodeString(_cgEvent, 16, &actual, buf);
    if (actual == 0) {
        return @"";
    }
    return [NSString stringWithCharacters:buf length:(NSUInteger)actual];
}

- (NSString *)charactersIgnoringModifiers {
    return [self characters];
}

@end

@implementation NSEvent

+(NSPoint)mouseLocation {
   return [[NSDisplay currentDisplay] mouseLocation];
}

+(NSUInteger)modifierFlags {
   return [[NSDisplay currentDisplay] currentModifierFlags];
}

-(id)initWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(unsigned)modifierFlags window:(NSWindow *)window {
   _type=type;
   _timestamp=[NSDate timeIntervalSinceReferenceDate];
   _locationInWindow=location;
   _modifierFlags=modifierFlags;
   _windowNumber=[window windowNumber];
   return self;
}

-(void)dealloc {
   [super dealloc];
}

+(NSEvent *)mouseEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)modifierFlags window:(NSWindow *)window clickCount:(NSInteger)clickCount deltaX:(CGFloat)deltaX deltaY:(CGFloat)deltaY{
   return [[[NSEvent_mouse alloc] initWithType:type location:location modifierFlags:modifierFlags window:window clickCount:clickCount deltaX:deltaX deltaY:deltaY] autorelease];
}

+(NSEvent *)mouseEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)modifierFlags window:(NSWindow *)window deltaY:(CGFloat)deltaY {
   return [[[NSEvent_mouse alloc] initWithType:type location:location modifierFlags:modifierFlags window:window deltaY:deltaY] autorelease];
}

+(NSEvent *)enterExitEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSUInteger)flags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNumber context:(NSGraphicsContext *)context eventNumber:(NSInteger)eventNumber trackingNumber:(NSInteger)tracking userData:(void *)userData {
 return [[[NSEvent_mouse alloc] initWithType:type location:location modifierFlags:flags timestamp:timestamp windowNumber:windowNumber context:context eventNumber:eventNumber trackingNumber:tracking userData:userData] autorelease];
}

+(NSEvent *)mouseEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSUInteger)modifierFlags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNumber context:(NSGraphicsContext*)context eventNumber:(NSInteger)eventNumber clickCount:(NSInteger)clickCount pressure:(float)pressure {
   return [[[NSEvent_mouse alloc] initWithType:type location:location modifierFlags:modifierFlags timestamp:timestamp windowNumber:windowNumber context:context eventNumber:eventNumber clickCount:clickCount pressure:pressure] autorelease];
}

+(NSEvent *)keyEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(unsigned)modifierFlags window:(NSWindow *)window characters:(NSString *)characters charactersIgnoringModifiers:(NSString *)charactersIgnoringModifiers isARepeat:(BOOL)isARepeat keyCode:(unsigned short)keyCode {
   return [[[NSEvent_keyboard alloc] initWithType:type location:location modifierFlags:modifierFlags window:window characters:characters charactersIgnoringModifiers:charactersIgnoringModifiers isARepeat:isARepeat keyCode:keyCode] autorelease];
}

+(NSEvent *)keyEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)modifierFlags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNumber context:(NSGraphicsContext *)context characters:(NSString *)characters charactersIgnoringModifiers:(NSString *)charactersIgnoringModifiers isARepeat:(BOOL)isARepeat keyCode:(unsigned short)keyCode {   
   return [[[NSEvent_keyboard alloc] initWithType:type location:location modifierFlags:modifierFlags window:[NSApp windowWithWindowNumber:windowNumber] characters:characters charactersIgnoringModifiers:charactersIgnoringModifiers isARepeat:isARepeat keyCode:keyCode] autorelease];
}

+(NSEvent *)otherEventWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSUInteger)flags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNum context:(NSGraphicsContext *)context subtype:(short)subtype data1:(NSInteger)data1 data2:(NSInteger)data2 {
   return [[NSEvent_other alloc] initWithType:type location:location modifierFlags:flags timestamp:timestamp windowNumber:windowNum context:context subtype:subtype data1:data1 data2:data2];
}


-(id)copyWithZone:(NSZone *)zone {
   return [self retain];
}

-(NSEventType)type {
   return _type;
}

-(NSTimeInterval)timestamp {
   return _timestamp;
}

-(NSPoint)locationInWindow {
   return _locationInWindow;
}

-(NSEventModifierFlags)modifierFlags {
   return _modifierFlags;
}

-(NSWindow *)window {
   return [NSApp windowWithWindowNumber:[self windowNumber]];
}

-(NSInteger)windowNumber {
    return _windowNumber;
}

-(NSInteger)clickCount {
   return 0;
}

-(CGFloat)deltaX {
   return 0.0;
}

-(CGFloat)deltaY {
   return 0.0;
}

-(CGFloat)deltaZ {
   return 0.0;
}

-(BOOL)hasPreciseScrollingDeltas {
   return NO;
}

-(double)scrollingDeltaX {
   return 0;
}

-(double)scrollingDeltaY {
   return 0;
}

-(NSEventPhase)phase {
   return NSEventPhaseNone;
}

- (NSEventPhase)momentumPhase {
    return NSEventPhaseNone;
}

- (BOOL)isDirectionInvertedFromDevice {
    return NO;
}

- (double)magnification {
    return 0.0;
}

- (float)rotation {
    return 0.0f;
}

- (double)stageTransition {
    return 0.0;
}

- (NSPressureBehavior)pressureBehavior {
    return NSPressureBehaviorUnknown;
}

- (void)trackSwipeEventWithOptions:(NSEventSwipeTrackingOptions)options
          dampenAmountThresholdMin:(double)minDampenThreshold
                               max:(double)maxDampenThreshold
                      usingHandler:(void (^)(double gestureAmount,
                                             NSEventPhase phase,
                                             BOOL isComplete,
                                             BOOL *stop))trackingHandler {
    (void)options;
    (void)minDampenThreshold;
    (void)maxDampenThreshold;
    if (trackingHandler != NULL) {
        BOOL stop = NO;
        trackingHandler(0.0, NSEventPhaseEnded, YES, &stop);
    }
}

- (NSSet *)touchesMatchingPhase:(NSUInteger)phase inView:(NSView *)view {
    (void)phase;
    (void)view;
    return [NSSet set];
}

- (NSSet *)allTouches {
    return [self touchesMatchingPhase:0xFFFFFFFFUL inView:nil];
}

- (NSSet *)touchesForView:(NSView *)view {
    return [self touchesMatchingPhase:0xFFFFFFFFUL inView:view];
}

- (NSArray *)coalescedTouchesForTouch:(id)touch {
    if (touch != nil) {
        return [NSArray arrayWithObject:touch];
    }
    return [NSArray array];
}

+ (NSEvent *)eventWithCGEvent:(struct __CGEvent *)cgEvent {
    if (cgEvent == NULL) {
        [NSException raise:NSInternalInconsistencyException
                    format:@"eventWithCGEvent: was called with a NULL CGEventRef"];
        return nil;
    }
    return [[[_EdenCGEvent alloc] initWithCGEventRef:cgEvent] autorelease];
}

- (struct __CGEvent *)CGEvent {
    return NULL;
}

-(NSString *)characters {
   return nil;
}

-(NSString *)charactersIgnoringModifiers {
   return nil;
}

-(unsigned short)keyCode {
   return 0xFFFF;
}

-(BOOL)isARepeat {
   return NO;
}

-(NSString *)charactersByApplyingModifiers:(NSUInteger)modifiers {
   return (modifiers == 0) ? [self charactersIgnoringModifiers] : [self characters];
}

-(NSInteger)buttonNumber {
   if(_type == NSRightMouseDown || _type == NSRightMouseUp || _type == NSRightMouseDragged)
      return 1;
   if((int)_type == 25 || (int)_type == 26 || (int)_type == 27)
      return 2;
   return 0;
}

-(NSInteger)eventNumber {
   return 0;
}

-(float)pressure {
   return (_type == NSLeftMouseDown || _type == NSRightMouseDown || (int)_type == 25) ? 1.0f : 0.0f;
}

-(NSInteger)stage {
   return 0;
}

-(NSUInteger)associatedEventsMask {
   return 0;
}

+ (NSUInteger)pressedMouseButtons {
    return 0;
}

+ (BOOL)isSwipeTrackingFromScrollEventsEnabled {
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    id val = [defaults objectForKey:@"AppleEnableSwipeNavigateWithScrolls"];
    if (val != nil && [val respondsToSelector:@selector(boolValue)]) {
        return [val boolValue];
    }
    return YES;
}

+ (BOOL)isMouseCoalescingEnabled {
    os_unfair_lock_lock(&sEventMonitorLock);
    BOOL enabled = sMouseCoalescingEnabled;
    os_unfair_lock_unlock(&sEventMonitorLock);
    return enabled;
}

+ (void)setMouseCoalescingEnabled:(BOOL)flag {
    os_unfair_lock_lock(&sEventMonitorLock);
    sMouseCoalescingEnabled = flag;
    os_unfair_lock_unlock(&sEventMonitorLock);
}

+ (NSTimeInterval)doubleClickInterval {
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    id val = [defaults objectForKey:@"com.apple.mouse.doubleClickThreshold"];
    if (val != nil && [val respondsToSelector:@selector(doubleValue)]) {
        double d = [val doubleValue];
        if (d > 0.0) {
            return d;
        }
    }
    return 0.5;
}

+ (NSTimeInterval)keyRepeatDelay {
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    id val = [defaults objectForKey:@"InitialKeyRepeat"];
    if (val != nil && [val respondsToSelector:@selector(doubleValue)]) {
        double ticks = [val doubleValue];
        if (ticks > 0.0) {
            return ticks * 0.015;
        }
    }
    return 0.5;
}

+ (NSTimeInterval)keyRepeatInterval {
    NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
    id val = [defaults objectForKey:@"KeyRepeat"];
    if (val != nil && [val respondsToSelector:@selector(doubleValue)]) {
        double ticks = [val doubleValue];
        if (ticks > 0.0) {
            return ticks * 0.015;
        }
    }
    return 0.08333333333333333;
}

-(NSString *)description {
    return [NSString stringWithFormat:@"<NSEvent: type=%d loc=(%f,%f) time=%f flags=0x%X win=%p winNum=%d",[self type], [self locationInWindow].x, [self locationInWindow].y, [self timestamp], [self modifierFlags], [self window], [self windowNumber]];
}


static NSTimer *_periodicTimer=nil;

+(void)_periodicDelay:(NSTimer *)timer {
   NSTimeInterval period=[[timer userInfo] doubleValue];

   [_periodicTimer invalidate];
   [_periodicTimer release];

   _periodicTimer=[[NSTimer timerWithTimeInterval:period
     target:self selector:@selector(_periodicEvent:) userInfo:nil
     repeats:YES] retain];

   [[NSRunLoop currentRunLoop] addTimer:_periodicTimer forMode:NSEventTrackingRunLoopMode];
}

+(void)_periodicEvent:(NSTimer *)timer {
   NSEvent *event=[[[NSEvent_periodic alloc] initWithType:NSPeriodic location:NSMakePoint(0,0) modifierFlags:0 window:nil] autorelease];

   [[NSDisplay currentDisplay] postEvent:event atStart:NO];
   [[NSDisplay currentDisplay] discardEventsMatchingMask:NSPeriodicMask beforeEvent:event];
}


+(void)startPeriodicEventsAfterDelay:(NSTimeInterval)delay withPeriod:(NSTimeInterval)period {
   NSNumber *userInfo=[NSNumber numberWithDouble:period];

   if(_periodicTimer!=nil)
     [NSException raise:NSInternalInconsistencyException format:@"periodic events already enabled"];

   _periodicTimer=[[NSTimer timerWithTimeInterval:delay
     target:self selector:@selector(_periodicDelay:) userInfo:userInfo
     repeats:NO] retain];

   [[NSRunLoop currentRunLoop] addTimer:_periodicTimer forMode:NSEventTrackingRunLoopMode];
}

+(void)stopPeriodicEvents {
   [_periodicTimer invalidate];
   [_periodicTimer release];
   _periodicTimer=nil;
}

+ (id)addGlobalMonitorForEventsMatchingMask:(NSEventMask)mask handler:(void (^)(NSEvent *event))block {
    if (block == NULL)
        return nil;
    _EdenEventMonitor *mon = [[_EdenEventMonitor alloc] init];
    if (mon == nil)
        return nil;
    mon->_mask = mask;
    mon->_isGlobal = YES;
    mon->_globalHandler = [block copy];
    os_unfair_lock_lock(&sEventMonitorLock);
    if (sGlobalEventMonitors == nil)
        sGlobalEventMonitors = [[NSMutableArray alloc] init];
    [sGlobalEventMonitors addObject:mon];
    os_unfair_lock_unlock(&sEventMonitorLock);
    return [mon autorelease];
}

+ (id)addLocalMonitorForEventsMatchingMask:(NSEventMask)mask handler:(NSEvent *(^)(NSEvent *event))block {
    if (block == NULL)
        return nil;
    _EdenEventMonitor *mon = [[_EdenEventMonitor alloc] init];
    if (mon == nil)
        return nil;
    mon->_mask = mask;
    mon->_isGlobal = NO;
    mon->_localHandler = [block copy];
    os_unfair_lock_lock(&sEventMonitorLock);
    if (sLocalEventMonitors == nil)
        sLocalEventMonitors = [[NSMutableArray alloc] init];
    [sLocalEventMonitors addObject:mon];
    os_unfair_lock_unlock(&sEventMonitorLock);
    return [mon autorelease];
}

+ (void)removeMonitor:(id)eventMonitor {
    if (eventMonitor == nil)
        return;
    os_unfair_lock_lock(&sEventMonitorLock);
    if (sLocalEventMonitors != nil)
        [sLocalEventMonitors removeObjectIdenticalTo:eventMonitor];
    if (sGlobalEventMonitors != nil)
        [sGlobalEventMonitors removeObjectIdenticalTo:eventMonitor];
    os_unfair_lock_unlock(&sEventMonitorLock);
}

+ (NSEvent *)_dispatchLocalMonitorsForEvent:(NSEvent *)event {
    if (event == nil)
        return nil;
    os_unfair_lock_lock(&sEventMonitorLock);
    NSArray *monitors = (sLocalEventMonitors != nil && [sLocalEventMonitors count] > 0)
        ? [sLocalEventMonitors copy]
        : nil;
    os_unfair_lock_unlock(&sEventMonitorLock);
    if (monitors == nil)
        return event;

    NSEvent *current = event;
    for (_EdenEventMonitor *mon in monitors) {
        if (current == nil)
            break;
        NSEventType t = [current type];
        NSEventMask bit = (t >= 0 && t < 64) ? (1ULL << (unsigned)t) : 0ULL;
        if ((mon->_mask & bit) != 0 && mon->_localHandler != NULL) {
            current = mon->_localHandler(current);
        }
    }
    [monitors release];
    return current;
}

-(short)subtype {
   [NSException raise:NSInternalInconsistencyException format:@"No event subtype in %@",[self class]];
   return 0;
}

-(NSInteger)data1 {
   [NSException raise:NSInternalInconsistencyException format:@"No event data1 in %@",[self class]];
   return 0;
}

-(NSInteger)data2 {
   [NSException raise:NSInternalInconsistencyException format:@"No event data2 in %@",[self class]];
   return 0;
}

-(void *)userData {
	[NSException raise:NSInternalInconsistencyException format:@"No userData in %@",[self class]];
	return 0;
}

-(NSInteger)trackingNumber {
	[NSException raise:NSInternalInconsistencyException format:@"No trackingNumber in %@",[self class]];
	return 0;
}

-(NSTrackingArea *)trackingArea {
	[NSException raise:NSInternalInconsistencyException format:@"No trackingArea in %@",[self class]];
    return nil;
}

@end

unsigned NSEventMaskFromType(NSEventType type){
   return 1<<type;
}

@implementation NSTouch

- (id)init {
    self = [super init];
    if (self != nil) {
        _identity = [[NSNumber numberWithUnsignedLongLong:(unsigned long long)(uintptr_t)self] retain];
        _phase = NSTouchPhaseStationary;
        _normalizedPosition = NSZeroPoint;
        _resting = NO;
        _device = nil;
        _deviceSize = NSZeroSize;
        _type = NSTouchTypeIndirect;
        _location = NSZeroPoint;
        _previousLocation = NSZeroPoint;
    }
    return self;
}

- (void)dealloc {
    [_identity release];
    [_device release];
    [super dealloc];
}

- (id)copyWithZone:(NSZone *)zone {
    NSTouch *copy = [[NSTouch allocWithZone:zone] init];
    if (copy != nil) {
        [copy->_identity release];
        copy->_identity = [_identity copyWithZone:zone];
        copy->_phase = _phase;
        copy->_normalizedPosition = _normalizedPosition;
        copy->_resting = _resting;
        copy->_device = [_device retain];
        copy->_deviceSize = _deviceSize;
        copy->_type = _type;
        copy->_location = _location;
        copy->_previousLocation = _previousLocation;
    }
    return copy;
}

- (id<NSObject, NSCopying>)identity {
    return _identity;
}

- (NSTouchPhase)phase {
    return _phase;
}

- (NSPoint)normalizedPosition {
    return _normalizedPosition;
}

- (BOOL)isResting {
    return _resting;
}

- (id)device {
    return _device;
}

- (NSSize)deviceSize {
    return _deviceSize;
}

- (NSInteger)type {
    return _type;
}

- (NSPoint)locationInView:(NSView *)view {
    if (view == nil)
        return _location;
    NSRect bounds = [view bounds];
    if (_location.x != 0.0 || _location.y != 0.0)
        return _location;
    return NSMakePoint(bounds.origin.x + _normalizedPosition.x * bounds.size.width,
                       bounds.origin.y + _normalizedPosition.y * bounds.size.height);
}

- (NSPoint)previousLocationInView:(NSView *)view {
    if (view == nil)
        return _previousLocation;
    if (_previousLocation.x != 0.0 || _previousLocation.y != 0.0)
        return _previousLocation;
    return [self locationInView:view];
}

@end

