/* Copyright (c) 2006-2007 Christopher J. W. Lloyd <cjwl@objc.net>
                 2010 Markus Hitter <mah@jump-ing.de>

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <AppKit/NSEvent_mouse.h>

static NSInteger _defaultButtonNumberForMouseType(NSEventType type) {
        switch (type) {
                case NSRightMouseDown:
                case NSRightMouseUp:
                case NSRightMouseDragged:
                        return 1;
                case NSOtherMouseDown:
                case NSOtherMouseUp:
                case NSOtherMouseDragged:
                        return 2;
                default:
                        return 0;
        }
}

@implementation NSEvent_mouse

-initWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)modifierFlags window:(NSWindow *)window clickCount:(NSInteger)clickCount deltaX:(CGFloat)deltaX deltaY:(CGFloat)deltaY {
        self = [super initWithType:type location:location modifierFlags:modifierFlags window:window];
        if (self != nil) {
                _clickCount = clickCount;
                _deltaX = deltaX;
                _deltaY = deltaY;
                _buttonNumber = _defaultButtonNumberForMouseType(type);
        }
        return self;
}

- (NSInteger)clickCount {
        return _clickCount;
}

- (NSInteger)buttonNumber {
        return _buttonNumber;
}

-initWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSEventModifierFlags)modifierFlags window:(NSWindow *)window deltaY:(CGFloat)deltaY {
        self = [super initWithType:type location:location modifierFlags:modifierFlags window:window];
        if (self != nil) {
                _deltaY = deltaY;
                _buttonNumber = _defaultButtonNumberForMouseType(type);
        }
        return self;
}

-initWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSUInteger)modifierFlags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNumber context:(NSGraphicsContext*)context eventNumber:(NSInteger)eventNumber trackingNumber:(NSInteger)tracking userData:(void *)userData {
   (void)context;
   (void)eventNumber;
   self=[super initWithType:type location:location modifierFlags:modifierFlags window:nil];
   if(self!=nil){
    _timestamp=timestamp;
    _windowNumber=windowNumber;
    _buttonNumber=0;
    _trackingNumber=tracking;
    _userData=userData;
   }
   return self;
}

-initWithType:(NSEventType)type location:(NSPoint)location modifierFlags:(NSUInteger)modifierFlags timestamp:(NSTimeInterval)timestamp windowNumber:(NSInteger)windowNumber context:(NSGraphicsContext*)context eventNumber:(NSInteger)eventNumber clickCount:(NSInteger)clickCount pressure:(float)pressure {
   (void)context;
   (void)eventNumber;
   (void)pressure;
   self=[super initWithType:type location:location modifierFlags:modifierFlags window:nil];
   if(self!=nil){
    _timestamp=timestamp;
    _windowNumber=windowNumber;
    _buttonNumber=0;
    _clickCount=clickCount;
   }
   return self;
}

- (CGFloat)deltaX {
        return _deltaX;
}

- (CGFloat)deltaY {
        return _deltaY;
}

-(CGFloat)deltaZ {
        return 0.0;
}

/* SDK NSEvent.h: a discrete wheel event is not "precise" (no trackpad pixel
 * deltas), its scrolling deltas equal deltaX/deltaY, and it has no gesture
 * phase.  Returning these from the mouse subclass keeps unmodified binaries
 * that call scrollingDeltaY/hasPreciseScrollingDeltas/phase working. */
- (BOOL)hasPreciseScrollingDeltas {
        return NO;
}

- (double)scrollingDeltaX {
        return (double)_deltaX;
}

- (double)scrollingDeltaY {
        return (double)_deltaY;
}

- (NSEventPhase)phase {
        return NSEventPhaseNone;
}

- (NSEventPhase)momentumPhase {
        return NSEventPhaseNone;
}

// Apple's documentation is a bit confusing here. NSEvent exposes no API to pass a
// NSTrackingArea object on creation, yet they expose API to get that pointer.
// Additionally, they state -trackingArea would deliver meaningful returns only
// if the area was created with the NSTrackingArea API.
//
// On the other hand, NSTrackingArea's docs explicitely state a pointer to a
// NSTrackingArea is now substitute for NSTrackingRectTags, which are in turn
// "trackingNumbers". See "Compatibility Issues", there.
//
// Accordingly, it's unclear wether there's a difference between -trackingArea and
// -trackingNumber at all (as of 10.6 docs). Let's assume they are the same.
-(NSTrackingArea *)trackingArea {
   return (NSTrackingArea *)_trackingNumber;
}

-(NSInteger)trackingNumber {
   return _trackingNumber;
}

-(void *)userData {
   if(_type!=NSMouseEntered && _type!=NSMouseExited){
    [NSException raise:NSInternalInconsistencyException format:@"-[%@ userData] not valid for type %d",[self class],_type];
    return NULL;
   }

   return _userData;
}

-(void)setSerialNumber:(NSInteger)serial {
    _serial = serial;
}

-(NSInteger)serialNumber {
    return _serial;
}


@end

@implementation NSEvent_scroll

- initWithLocation:(NSPoint)location
     modifierFlags:(NSUInteger)flags
            window:(NSWindow *)window
            deltaX:(CGFloat)deltaX
            deltaY:(CGFloat)deltaY
    scrollingDeltaX:(CGFloat)scrollingDeltaX
    scrollingDeltaY:(CGFloat)scrollingDeltaY
   preciseScrolling:(BOOL)precise
             phase:(NSEventPhase)phase
     momentumPhase:(NSEventPhase)momentumPhase
 directionInverted:(BOOL)directionInverted {
    self = [super initWithType:NSScrollWheel
                      location:location
                 modifierFlags:flags
                        window:window
                    clickCount:0
                        deltaX:deltaX
                        deltaY:deltaY];
    if (self != nil) {
        _scrollingDeltaX = scrollingDeltaX;
        _scrollingDeltaY = scrollingDeltaY;
        _hasPreciseScrollingDeltas = precise;
        _scrollPhase = phase;
        _scrollMomentumPhase = momentumPhase;
        _directionInvertedFromDevice = directionInverted;
    }
    return self;
}

- (BOOL)hasPreciseScrollingDeltas {
    return _hasPreciseScrollingDeltas;
}

- (double)scrollingDeltaX {
    return _scrollingDeltaX;
}

- (double)scrollingDeltaY {
    return _scrollingDeltaY;
}

- (NSEventPhase)phase {
    return _scrollPhase;
}

- (NSEventPhase)momentumPhase {
    return _scrollMomentumPhase;
}

- (BOOL)isDirectionInvertedFromDevice {
    return _directionInvertedFromDevice;
}

@end

NSEvent *EdenNSEventCreateScrollEvent(NSPoint location, NSUInteger modifierFlags, NSWindow *window,
                                       CGFloat deltaX, CGFloat deltaY, CGFloat scrollingDeltaX,
                                       CGFloat scrollingDeltaY, BOOL precise, NSEventPhase phase,
                                       NSEventPhase momentumPhase, BOOL directionInverted) {
    NSEvent_scroll *event = [[NSEvent_scroll alloc] initWithLocation:location
                                                       modifierFlags:modifierFlags
                                                              window:window
                                                              deltaX:deltaX
                                                              deltaY:deltaY
                                                      scrollingDeltaX:scrollingDeltaX
                                                      scrollingDeltaY:scrollingDeltaY
                                                     preciseScrolling:precise
                                                               phase:phase
                                                       momentumPhase:momentumPhase
                                                    directionInverted:directionInverted];
    return [event autorelease];
}
