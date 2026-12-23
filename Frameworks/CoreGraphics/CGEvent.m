/*
 * Quartz Event Services
 * Copyright (C) 2024-2026 Zoe Knox <zoe@ravynsoft.com>
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include <TargetConditionals.h>
#include <math.h>
#include <stdarg.h>
#import <CoreFoundation/CFRuntime.h>
#import <CoreFoundation/CFMachPort.h>
#import <CoreGraphics/CGGeometry.h>
#import <CoreGraphics/CGEvent.h>

struct __CGEventSource {
    CFRuntimeBase _base;
    CGEventSourceStateID stateID;
    CGEventSourceKeyboardType keyboardType;
    int64_t userData;
    double pixelsPerLine;
};

struct __CGEvent {
    CFRuntimeBase _base;
    CGEventSourceRef source;
    CGEventType type;
    CGPoint location;
    CGKeyCode virtualKey;
    CGScrollEventUnit scrollUnits;
    CGEventTimestamp timestamp;
    CGEventFlags flags;
    /* P2-LIVE-27: Host-verified macOS scroll-wheel fields.
     * - scrollDelta[3]: integer line delta (DeltaAxis1..3)
     * - scrollFixedPt[3]: 16.16 fixed-point line delta (int = lines*65536, dbl = lines)
     * - scrollPointDelta[3]: point/pixel delta (PointDeltaAxis1..3)
     * - scrollIsContinuous: 0 for UnitLine, 1 for UnitPixel (mutable)
     * - phase / momentum / count / instantMouser / accelerated / raw fields */
    int64_t scrollDelta[3];
    int64_t scrollFixedPt[3];
    double scrollPointDelta[3];
    int64_t scrollIsContinuous;
    int64_t scrollPhase;
    int64_t scrollMomentumPhase;
    int64_t scrollMomentumOptionPhase;
    int64_t scrollCount;
    int64_t scrollInstantMouser;
    int64_t scrollAccelDelta[2];
    int64_t scrollRawDelta[2];
    double pixelsPerLine;
};

/* Apple: private sources start at the physical keyboard type reported by
 * LMGetKbdType(); 40 is the USB ANSI layout used on the reference host. */
#define Y1_DEFAULT_KEYBOARD_TYPE 40
#define CG_SCROLL_FIXED_SCALE 65536.0
#define CG_SCROLL_FIXED_UNIT 65536LL
#define CG_SCROLL_DEFAULT_PPL 10.0
#define CG_SCROLL_SET_DELTA_PPL 8.0

CFTypeID CGEventGetTypeID(void) {
    return (CFTypeID)1;
}

CFTypeID CGEventSourceGetTypeID(void) {
    return (CFTypeID)2;
}

CGEventRef CGEventCreate(CGEventSourceRef source) {
    struct __CGEvent *ev = calloc(sizeof(struct __CGEvent), 1);
    if(ev == NULL)
        return NULL;
    ev->type = kCGEventNull;
    ev->source = source ? (CGEventSourceRef)CFRetain(source) : NULL;
    double ppl = source ? ((struct __CGEventSource *)source)->pixelsPerLine : CG_SCROLL_DEFAULT_PPL;
    ev->pixelsPerLine = (ppl > 0.0) ? ppl : CG_SCROLL_DEFAULT_PPL;
    return (CGEventRef)ev;
}

void CGEventSetSource(CGEventRef event, CGEventSourceRef source) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if(ev == NULL)
        return;
    if(ev->source)
        CFRelease(ev->source);
    ev->source = source ? (CGEventSourceRef)CFRetain(source) : NULL;
    if(source != NULL && ((struct __CGEventSource *)source)->pixelsPerLine > 0.0)
        ev->pixelsPerLine = ((struct __CGEventSource *)source)->pixelsPerLine;
}

CGEventSourceRef CGEventCreateSourceFromEvent(CGEventRef event) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if(ev == NULL || ev->source == NULL)
        return NULL;
    return (CGEventSourceRef)CFRetain(ev->source);
}

CGEventRef CGEventCreateCopy(CGEventRef event) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if(ev == NULL)
        return NULL;
    struct __CGEvent *copy = malloc(sizeof(*copy));
    if(copy == NULL)
        return NULL;
    memcpy(copy, ev, sizeof(*copy));
    if(copy->source)
        CFRetain(copy->source);
    return (CGEventRef)copy;
}

CGEventRef CGEventCreateKeyboardEvent(CGEventSourceRef source, CGKeyCode virtualKey, bool keyDown) {
    struct __CGEvent *ev = (struct __CGEvent *)CGEventCreate(source);
    if(ev == NULL)
        return NULL;
    ev->type = keyDown ? kCGEventKeyDown : kCGEventKeyUp;
    ev->virtualKey = virtualKey;
    ev->flags = 0;
    return (CGEventRef)ev;
}

CGEventRef CGEventCreateMouseEvent(CGEventSourceRef source, CGEventType mouseType, CGPoint mouseCursorPosition, CGMouseButton mouseButton) {
    struct __CGEvent *ev = (struct __CGEvent *)CGEventCreate(source);
    if(ev == NULL)
        return NULL;
    ev->type = mouseType;
    ev->location = mouseCursorPosition;
    return (CGEventRef)ev;
}

static CGEventRef cg_create_scroll_wheel_event_internal(CGEventSourceRef source,
                                                        CGScrollEventUnit units,
                                                        uint32_t wheelCount,
                                                        const int32_t wheel[3]) {
    if(wheelCount == 0)
        return NULL;
    struct __CGEvent *ev = (struct __CGEvent *)CGEventCreate(source);
    if(ev == NULL)
        return NULL;
    ev->type = kCGEventScrollWheel;
    ev->scrollUnits = units;
    ev->scrollIsContinuous = (units == kCGScrollEventUnitPixel) ? 1 : 0;
    double ppl = source ? ((struct __CGEventSource *)source)->pixelsPerLine : CG_SCROLL_DEFAULT_PPL;
    ev->pixelsPerLine = (ppl > 0.0) ? ppl : CG_SCROLL_DEFAULT_PPL;

    /* Host macOS probe:
     * - UnitLine wheel1=1: Delta=1, FixedPt=65536 (1.0), Point=10 (10.0), IsContinuous=0
     * - UnitLine wheel1=3: Delta=3, FixedPt=196608 (3.0), Point=30 (30.0), IsContinuous=0
     * - UnitPixel wheel1=25: Delta=2, FixedPt=163840 (2.5), Point=25 (25.0), IsContinuous=1
     * - UnitPixel wheel1=-5: Delta=-1, FixedPt=-32768 (-0.5), Point=-5 (-5.0), IsContinuous=1 */
    uint32_t active = wheelCount > 3 ? 3 : wheelCount;
    for(uint32_t i = 0; i < 3; i++) {
        int32_t v = (i < active) ? wheel[i] : 0;
        if(units == kCGScrollEventUnitLine) {
            ev->scrollDelta[i] = (int64_t)v;
            ev->scrollFixedPt[i] = (int64_t)v * CG_SCROLL_FIXED_UNIT;
            ev->scrollPointDelta[i] = (double)v * ev->pixelsPerLine;
        } else {
            double lines = (double)v / ev->pixelsPerLine;
            int64_t d = (int64_t)lines;
            if(d == 0 && v != 0)
                d = (v > 0) ? 1 : -1;
            ev->scrollDelta[i] = d;
            ev->scrollFixedPt[i] = (int64_t)llround(lines * CG_SCROLL_FIXED_SCALE);
            ev->scrollPointDelta[i] = (double)v;
        }
    }
    return (CGEventRef)ev;
}

CGEventRef CGEventCreateScrollWheelEvent(CGEventSourceRef source, CGScrollEventUnit units, uint32_t wheelCount, int32_t wheel1, ...) {
    if(wheelCount == 0)
        return NULL;
    int32_t wheel[3] = { wheel1, 0, 0 };
    va_list ap;
    va_start(ap, wheel1);
    for(uint32_t i = 1; i < 3 && i < wheelCount; i++)
        wheel[i] = va_arg(ap, int32_t);
    va_end(ap);
    return cg_create_scroll_wheel_event_internal(source, units, wheelCount, wheel);
}

CGEventRef CGEventCreateScrollWheelEvent2(CGEventSourceRef source, CGScrollEventUnit units, uint32_t wheelCount, int32_t wheel1, int32_t wheel2, int32_t wheel3) {
    int32_t wheel[3] = { wheel1, wheel2, wheel3 };
    return cg_create_scroll_wheel_event_internal(source, units, wheelCount, wheel);
}

bool CGPreflightListenEventAccess(void) {
    return true;
}

bool CGPreflightScreenCaptureAccess(void) {
    return true;
}

bool CGRequestScreenCaptureAccess(void) {
    return true;
}

CGEventType CGEventGetType(CGEventRef event) {
    return ((struct __CGEvent *)event)->type;
}

void CGEventSetType(CGEventRef event, CGEventType type) {
    ((struct __CGEvent *)event)->type = type;
}

CGEventTimestamp CGEventGetTimestamp(CGEventRef event) {
    return ((struct __CGEvent *)event)->timestamp;
}

void CGEventSetTimestamp(CGEventRef event, CGEventTimestamp timestamp) {
    ((struct __CGEvent *)event)->timestamp = timestamp;
}

CGPoint CGEventGetLocation(CGEventRef event) {
    return ((struct __CGEvent *)event)->location;
}

CGPoint CGEventGetUnflippedLocation(CGEventRef event) {
    return ((struct __CGEvent *)event)->location;
}

void CGEventSetLocation(CGEventRef event, CGPoint location) {
    ((struct __CGEvent *)event)->location = location;
}

CGEventFlags CGEventGetFlags(CGEventRef event) {
    return ((struct __CGEvent *)event)->flags;
}

void CGEventSetFlags(CGEventRef event, CGEventFlags flags) {
    ((struct __CGEvent *)event)->flags = flags;
}

void CGEventKeyboardGetUnicodeString(CGEventRef event, UniCharCount maxStringLength, UniCharCount *actualStringLength, UniChar *unicodeString) {
    if(actualStringLength)
        *actualStringLength = 0;
}

void CGEventKeyboardSetUnicodeString(CGEventRef event, UniCharCount stringLength, const UniChar *unicodeString) {
}

/* Map a kCGScrollWheelEventDeltaAxisN field to its axis index, or -1. */
static int
cg_scroll_axis(CGEventField field)
{
    switch(field) {
        case kCGScrollWheelEventDeltaAxis1:
        case kCGScrollWheelEventFixedPtDeltaAxis1:
        case kCGScrollWheelEventPointDeltaAxis1:
            return 0;
        case kCGScrollWheelEventDeltaAxis2:
        case kCGScrollWheelEventFixedPtDeltaAxis2:
        case kCGScrollWheelEventPointDeltaAxis2:
            return 1;
        case kCGScrollWheelEventDeltaAxis3:
        case kCGScrollWheelEventFixedPtDeltaAxis3:
        case kCGScrollWheelEventPointDeltaAxis3:
            return 2;
        default:
            return -1;
    }
}

int64_t CGEventGetIntegerValueField(CGEventRef event, CGEventField field) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if(ev == NULL)
        return 0;
    switch(field) {
        case kCGKeyboardEventKeycode:
            return ev->virtualKey;
        case kCGKeyboardEventKeyboardType:
            return Y1_DEFAULT_KEYBOARD_TYPE;
        case kCGScrollWheelEventIsContinuous:
            return ev->scrollIsContinuous ? 1 : 0;
        case kCGScrollWheelEventScrollPhase:
            return ev->scrollPhase;
        case kCGScrollWheelEventMomentumPhase:
            return ev->scrollMomentumPhase;
        case kCGScrollWheelEventMomentumOptionPhase:
            return ev->scrollMomentumOptionPhase;
        case kCGScrollWheelEventScrollCount:
            return ev->scrollCount;
        case kCGScrollWheelEventInstantMouser:
            return ev->scrollInstantMouser;
        case kCGScrollWheelEventAcceleratedDeltaAxis1:
            return ev->scrollAccelDelta[0];
        case kCGScrollWheelEventAcceleratedDeltaAxis2:
            return ev->scrollAccelDelta[1];
        case kCGScrollWheelEventRawDeltaAxis1:
            return ev->scrollRawDelta[0];
        case kCGScrollWheelEventRawDeltaAxis2:
            return ev->scrollRawDelta[1];
        default:
            break;
    }
    int axis = cg_scroll_axis(field);
    if(axis < 0)
        return 0;
    switch(field) {
        case kCGScrollWheelEventDeltaAxis1:
        case kCGScrollWheelEventDeltaAxis2:
        case kCGScrollWheelEventDeltaAxis3:
            return ev->scrollDelta[axis];
        case kCGScrollWheelEventFixedPtDeltaAxis1:
        case kCGScrollWheelEventFixedPtDeltaAxis2:
        case kCGScrollWheelEventFixedPtDeltaAxis3:
            return ev->scrollFixedPt[axis];
        case kCGScrollWheelEventPointDeltaAxis1:
        case kCGScrollWheelEventPointDeltaAxis2:
        case kCGScrollWheelEventPointDeltaAxis3:
            return (int64_t)llround(ev->scrollPointDelta[axis]);
        default:
            return 0;
    }
}

void CGEventSetIntegerValueField(CGEventRef event, CGEventField field, int64_t value) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if(ev == NULL)
        return;
    switch(field) {
        case kCGKeyboardEventKeycode:
            ev->virtualKey = (CGKeyCode)value;
            return;
        case kCGKeyboardEventKeyboardType:
            return;
        case kCGScrollWheelEventIsContinuous:
            ev->scrollIsContinuous = value ? 1 : 0;
            ev->scrollUnits = value ? kCGScrollEventUnitPixel : kCGScrollEventUnitLine;
            return;
        case kCGScrollWheelEventScrollPhase:
            ev->scrollPhase = value;
            return;
        case kCGScrollWheelEventMomentumPhase:
            ev->scrollMomentumPhase = value;
            return;
        case kCGScrollWheelEventMomentumOptionPhase:
            ev->scrollMomentumOptionPhase = value;
            return;
        case kCGScrollWheelEventScrollCount:
            ev->scrollCount = value;
            return;
        case kCGScrollWheelEventInstantMouser:
            ev->scrollInstantMouser = value;
            return;
        case kCGScrollWheelEventAcceleratedDeltaAxis1:
            ev->scrollAccelDelta[0] = value;
            return;
        case kCGScrollWheelEventAcceleratedDeltaAxis2:
            ev->scrollAccelDelta[1] = value;
            return;
        case kCGScrollWheelEventRawDeltaAxis1:
            ev->scrollRawDelta[0] = value;
            return;
        case kCGScrollWheelEventRawDeltaAxis2:
            ev->scrollRawDelta[1] = value;
            return;
        default:
            break;
    }
    int axis = cg_scroll_axis(field);
    if(axis < 0)
        return;
    switch(field) {
        case kCGScrollWheelEventDeltaAxis1:
        case kCGScrollWheelEventDeltaAxis2:
        case kCGScrollWheelEventDeltaAxis3:
            ev->scrollDelta[axis] = value;
            ev->scrollFixedPt[axis] = value * CG_SCROLL_FIXED_UNIT;
            ev->scrollPointDelta[axis] = (double)value * CG_SCROLL_SET_DELTA_PPL;
            break;
        case kCGScrollWheelEventFixedPtDeltaAxis1:
        case kCGScrollWheelEventFixedPtDeltaAxis2:
        case kCGScrollWheelEventFixedPtDeltaAxis3:
            ev->scrollFixedPt[axis] = value;
            break;
        case kCGScrollWheelEventPointDeltaAxis1:
        case kCGScrollWheelEventPointDeltaAxis2:
        case kCGScrollWheelEventPointDeltaAxis3:
            ev->scrollPointDelta[axis] = (double)value;
            break;
        default:
            break;
    }
}

double CGEventGetDoubleValueField(CGEventRef event, CGEventField field) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if(ev == NULL)
        return 0.0;
    switch(field) {
        case kCGScrollWheelEventIsContinuous:
            return ev->scrollIsContinuous ? 1.0 : 0.0;
        case kCGScrollWheelEventScrollPhase:
            return (double)ev->scrollPhase;
        case kCGScrollWheelEventMomentumPhase:
            return (double)ev->scrollMomentumPhase;
        case kCGScrollWheelEventMomentumOptionPhase:
            return (double)ev->scrollMomentumOptionPhase;
        case kCGScrollWheelEventScrollCount:
            return (double)ev->scrollCount;
        case kCGScrollWheelEventInstantMouser:
            return (double)ev->scrollInstantMouser;
        case kCGScrollWheelEventAcceleratedDeltaAxis1:
            return (double)ev->scrollAccelDelta[0];
        case kCGScrollWheelEventAcceleratedDeltaAxis2:
            return (double)ev->scrollAccelDelta[1];
        case kCGScrollWheelEventRawDeltaAxis1:
            return (double)ev->scrollRawDelta[0];
        case kCGScrollWheelEventRawDeltaAxis2:
            return (double)ev->scrollRawDelta[1];
        default:
            break;
    }
    int axis = cg_scroll_axis(field);
    if(axis < 0)
        return 0.0;
    switch(field) {
        case kCGScrollWheelEventDeltaAxis1:
        case kCGScrollWheelEventDeltaAxis2:
        case kCGScrollWheelEventDeltaAxis3:
            return (double)ev->scrollDelta[axis];
        case kCGScrollWheelEventFixedPtDeltaAxis1:
        case kCGScrollWheelEventFixedPtDeltaAxis2:
        case kCGScrollWheelEventFixedPtDeltaAxis3:
            return (double)ev->scrollFixedPt[axis] / CG_SCROLL_FIXED_SCALE;
        case kCGScrollWheelEventPointDeltaAxis1:
        case kCGScrollWheelEventPointDeltaAxis2:
        case kCGScrollWheelEventPointDeltaAxis3:
            return ev->scrollPointDelta[axis];
        default:
            return 0.0;
    }
}

void CGEventSetDoubleValueField(CGEventRef event, CGEventField field, double value) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if(ev == NULL)
        return;
    switch(field) {
        case kCGScrollWheelEventIsContinuous:
            ev->scrollIsContinuous = (value != 0.0) ? 1 : 0;
            ev->scrollUnits = (value != 0.0) ? kCGScrollEventUnitPixel : kCGScrollEventUnitLine;
            return;
        case kCGScrollWheelEventScrollPhase:
            ev->scrollPhase = (int64_t)llround(value);
            return;
        case kCGScrollWheelEventMomentumPhase:
            ev->scrollMomentumPhase = (int64_t)llround(value);
            return;
        case kCGScrollWheelEventMomentumOptionPhase:
            ev->scrollMomentumOptionPhase = (int64_t)llround(value);
            return;
        case kCGScrollWheelEventScrollCount:
            ev->scrollCount = (int64_t)llround(value);
            return;
        case kCGScrollWheelEventInstantMouser:
            ev->scrollInstantMouser = (int64_t)llround(value);
            return;
        case kCGScrollWheelEventAcceleratedDeltaAxis1:
            ev->scrollAccelDelta[0] = (int64_t)llround(value);
            return;
        case kCGScrollWheelEventAcceleratedDeltaAxis2:
            ev->scrollAccelDelta[1] = (int64_t)llround(value);
            return;
        case kCGScrollWheelEventRawDeltaAxis1:
            ev->scrollRawDelta[0] = (int64_t)llround(value);
            return;
        case kCGScrollWheelEventRawDeltaAxis2:
            ev->scrollRawDelta[1] = (int64_t)llround(value);
            return;
        default:
            break;
    }
    int axis = cg_scroll_axis(field);
    if(axis < 0)
        return;
    switch(field) {
        case kCGScrollWheelEventDeltaAxis1:
        case kCGScrollWheelEventDeltaAxis2:
        case kCGScrollWheelEventDeltaAxis3:
            ev->scrollDelta[axis] = (int64_t)value;
            ev->scrollFixedPt[axis] = (int64_t)llround(value * CG_SCROLL_FIXED_SCALE);
            ev->scrollPointDelta[axis] = value * CG_SCROLL_SET_DELTA_PPL;
            break;
        case kCGScrollWheelEventFixedPtDeltaAxis1:
        case kCGScrollWheelEventFixedPtDeltaAxis2:
        case kCGScrollWheelEventFixedPtDeltaAxis3:
            ev->scrollFixedPt[axis] = (int64_t)llround(value * CG_SCROLL_FIXED_SCALE);
            break;
        case kCGScrollWheelEventPointDeltaAxis1:
        case kCGScrollWheelEventPointDeltaAxis2:
        case kCGScrollWheelEventPointDeltaAxis3:
            ev->scrollPointDelta[axis] = value;
            break;
        default:
            break;
    }
}

CFDataRef CGEventCreateData(CFAllocatorRef allocator, CGEventRef event) {
    return NULL;
}

CGEventRef CGEventCreateFromData(CFAllocatorRef allocator, CFDataRef data) {
    return NULL;
}

CFMachPortRef CGEventTapCreate(CGEventTapLocation tap, CGEventTapPlacement place, CGEventTapOptions options, CGEventMask eventsOfInterest, CGEventTapCallBack callback, void *userInfo) {
    return NULL;
}

CFMachPortRef CGEventTapCreateForPSN(void *processSerialNumber, CGEventTapPlacement place, CGEventTapOptions options, CGEventMask eventsOfInterest, CGEventTapCallBack callback, void *userInfo) {
    return NULL;
}

void CGEventTapEnable(CFMachPortRef tap, bool enable) {
}

bool CGEventTapIsEnabled(CFMachPortRef tap) {
    return false;
}

void CGEventTapPostEvent(CGEventTapProxy proxy, CGEventRef event) {
}

void CGEventPost(CGEventTapLocation tap, CGEventRef event) {
}

void CGEventPostToPSN(void *processSerialNumber, CGEventRef event) {
}

CGError CGGetEventTapList(uint32_t maxNumberOfTaps, CGEventTapInformation *tapList, uint32_t *eventTapCount) {
    if(eventTapCount)
        *eventTapCount = 0;
    return kCGErrorSuccess;
}

CGEventSourceRef CGEventSourceCreate(CGEventSourceStateID stateID) {
    struct __CGEventSource *src = calloc(sizeof(struct __CGEventSource), 1);
    if(src == NULL)
        return NULL;
    src->stateID = stateID;
    src->keyboardType = Y1_DEFAULT_KEYBOARD_TYPE;
    /* SDK/host probe: CGEventSourceGetPixelsPerLine() defaults to 10.0. */
    src->pixelsPerLine = 10.0;
    return (CGEventSourceRef)src;
}

CGEventSourceKeyboardType CGEventSourceGetKeyboardType(CGEventSourceRef source) {
    return ((struct __CGEventSource *)source)->keyboardType;
}

void CGEventSourceSetKeyboardType(CGEventSourceRef source, CGEventSourceKeyboardType keyboardType) {
    ((struct __CGEventSource *)source)->keyboardType = keyboardType;
}

CGEventSourceStateID CGEventSourceGetSourceStateID(CGEventSourceRef source) {
    struct __CGEventSource *src = (struct __CGEventSource *)source;
    if(src == NULL)
        return kCGEventSourceStatePrivate;
    return src->stateID;
}

bool CGEventSourceButtonState(CGEventSourceStateID stateID, CGMouseButton button) {
    return false;
}

bool CGEventSourceKeyState(CGEventSourceStateID stateID, CGKeyCode key) {
    return false;
}

CGEventFlags CGEventSourceFlagsState(CGEventSourceStateID stateID) {
    return 0;
}

CFTimeInterval CGEventSourceSecondsSinceLastEventType(CGEventSourceStateID stateID, CGEventType eventType) {
    return -1.0;
}

uint32_t CGEventSourceCounterForEventType(CGEventSourceStateID stateID, CGEventType eventType) {
    return 0;
}

int64_t CGEventSourceGetUserData(CGEventSourceRef source) {
    return ((struct __CGEventSource *)source)->userData;
}

void CGEventSourceSetUserData(CGEventSourceRef source, int64_t userData) {
    ((struct __CGEventSource *)source)->userData = userData;
}

CGEventFilterMask CGEventSourceGetLocalEventsFilterDuringSuppressionState(CGEventSourceRef source, CGEventSuppressionState state) {
    return 0;
}

void CGEventSourceSetLocalEventsFilterDuringSuppressionState(CGEventSourceRef source, CGEventFilterMask filter, CGEventSuppressionState state) {
}

CFTimeInterval CGEventSourceGetLocalEventsSuppressionInterval(CGEventSourceRef source) {
    return 0.0;
}

void CGEventSourceSetLocalEventsSuppressionInterval(CGEventSourceRef source, CFTimeInterval seconds) {
}

double CGEventSourceGetPixelsPerLine(CGEventSourceRef source) {
    struct __CGEventSource *src = (struct __CGEventSource *)source;
    return src ? src->pixelsPerLine : 10.0;
}

void CGEventSourceSetPixelsPerLine(CGEventSourceRef source, double pixelsPerLine) {
    struct __CGEventSource *src = (struct __CGEventSource *)source;
    if(src != NULL && pixelsPerLine > 0.0)
        src->pixelsPerLine = pixelsPerLine;
}
