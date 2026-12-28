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
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#import <CoreFoundation/CFMachPort.h>
#import <CoreFoundation/CFRuntime.h>
#import <CoreGraphics/CGGeometry.h>
#import <CoreGraphics/CGEvent.h>
#include "CGEventScrollMath.h"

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
    CGEventTimestamp timestamp;
    CGEventFlags flags;
    UniChar *unicodeString;
    UniCharCount unicodeLength;
    UniCharCount unicodeCapacity;
    int64_t mouseNumber;
    int64_t mouseClickState;
    double mousePressure;
    int64_t mouseButtonNumber;
    int64_t mouseDeltaX;
    int64_t mouseDeltaY;
    int64_t mouseInstantMouser;
    int64_t mouseSubtype;
    int64_t keyboardAutorepeat;
    int64_t keyboardType;
    int64_t targetUnixProcessID;
    int64_t sourceUnixProcessID;
    int64_t sourceUserData;
    int64_t sourceStateID;
    cg_scroll_state_t scroll;
};

/* Apple: private sources start at the physical keyboard type reported by
 * LMGetKbdType(); 40 is the USB ANSI layout used on the reference host. */
#define Y1_DEFAULT_KEYBOARD_TYPE 40
#define CG_EVENT_MAX_UNICODE_LEN 65536u
#define CG_EVENT_WIRE_MAGIC 0x45564E54u
#define CG_EVENT_WIRE_VERSION 1u

typedef struct cg_event_wire_v1 {
    uint32_t magic;
    uint32_t version;
    uint32_t type;
    uint32_t virtualKey;
    uint64_t timestamp;
    uint64_t flags;
    double locX;
    double locY;
    int64_t mouseNumber;
    int64_t mouseClickState;
    double mousePressure;
    int64_t mouseButtonNumber;
    int64_t mouseDeltaX;
    int64_t mouseDeltaY;
    int64_t mouseInstantMouser;
    int64_t mouseSubtype;
    int64_t keyboardAutorepeat;
    int64_t keyboardType;
    int64_t targetUnixProcessID;
    int64_t sourceUnixProcessID;
    int64_t sourceUserData;
    int64_t sourceStateID;
    cg_scroll_state_t scroll;
    uint32_t unicodeLength;
    uint32_t reserved;
} cg_event_wire_v1_t;

static void cgEventFinalize(CFTypeRef cf) {
    struct __CGEvent *ev = (struct __CGEvent *)cf;
    if (ev->source != NULL) {
        CFRelease(ev->source);
        ev->source = NULL;
    }
    if (ev->unicodeString != NULL) {
        free(ev->unicodeString);
        ev->unicodeString = NULL;
        ev->unicodeLength = 0;
        ev->unicodeCapacity = 0;
    }
}

static void cgEventSourceFinalize(CFTypeRef cf) {
    (void)cf;
}

static const CFRuntimeClass kCGEventClass = {
    .version = 0,
    .className = "CGEvent",
    .finalize = cgEventFinalize,
};

static const CFRuntimeClass kCGEventSourceClass = {
    .version = 0,
    .className = "CGEventSource",
    .finalize = cgEventSourceFinalize,
};

static CFTypeID sCGEventTypeID = _kCFRuntimeNotATypeID;
static CFTypeID sCGEventSourceTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t sCGEventTypeOnce = PTHREAD_ONCE_INIT;
static pthread_once_t sCGEventSourceTypeOnce = PTHREAD_ONCE_INIT;

static void cgEventRegisterClass(void) {
    sCGEventTypeID = _CFRuntimeRegisterClass(&kCGEventClass);
}

static void cgEventSourceRegisterClass(void) {
    sCGEventSourceTypeID = _CFRuntimeRegisterClass(&kCGEventSourceClass);
}

CFTypeID CGEventGetTypeID(void) {
    pthread_once(&sCGEventTypeOnce, cgEventRegisterClass);
    return sCGEventTypeID;
}

CFTypeID CGEventSourceGetTypeID(void) {
    pthread_once(&sCGEventSourceTypeOnce, cgEventSourceRegisterClass);
    return sCGEventSourceTypeID;
}

static double cgEventMonotonicSeconds(void) {
    struct timespec ts;
#ifdef CLOCK_UPTIME_RAW
    if (clock_gettime(CLOCK_UPTIME_RAW, &ts) == 0) {
        return (double)ts.tv_sec + ((double)ts.tv_nsec / 1e9);
    }
#endif
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (double)ts.tv_sec + ((double)ts.tv_nsec / 1e9);
    }
    return 0.0;
}

static pthread_mutex_t sIdleTimeLock = PTHREAD_MUTEX_INITIALIZER;
static double sLastInputEventSec = -1.0;

static void cgEventRecordActivity(void) {
    double now = cgEventMonotonicSeconds();
    pthread_mutex_lock(&sIdleTimeLock);
    sLastInputEventSec = now;
    pthread_mutex_unlock(&sIdleTimeLock);
}

static struct __CGEvent *cgEventAlloc(CFAllocatorRef allocator) {
    CFTypeID typeID = CGEventGetTypeID();
    if (typeID == _kCFRuntimeNotATypeID) {
        return NULL;
    }
    CFAllocatorRef alloc = (allocator != NULL) ? allocator : kCFAllocatorDefault;
    struct __CGEvent *ev = (struct __CGEvent *)_CFRuntimeCreateInstance(
        alloc, typeID, sizeof(struct __CGEvent) - sizeof(CFRuntimeBase), NULL);
    if (ev == NULL) {
        return NULL;
    }
    memset((uint8_t *)ev + sizeof(CFRuntimeBase), 0,
           sizeof(struct __CGEvent) - sizeof(CFRuntimeBase));
    return ev;
}

CGEventRef CGEventCreate(CGEventSourceRef source) {
    struct __CGEvent *ev = cgEventAlloc(kCFAllocatorDefault);
    if (ev == NULL) {
        return NULL;
    }
    ev->type = kCGEventNull;
    ev->source = source ? (CGEventSourceRef)CFRetain(source) : NULL;
    ev->sourceUnixProcessID = (int64_t)getpid();
    if (source != NULL) {
        struct __CGEventSource *src = (struct __CGEventSource *)source;
        ev->keyboardType = (int64_t)src->keyboardType;
        ev->sourceUserData = src->userData;
        ev->sourceStateID = (int64_t)src->stateID;
    } else {
        ev->keyboardType = Y1_DEFAULT_KEYBOARD_TYPE;
        ev->sourceUserData = 0;
        ev->sourceStateID = (int64_t)kCGEventSourceStateCombinedSessionState;
    }
    double ppl =
        source ? ((struct __CGEventSource *)source)->pixelsPerLine : CG_SCROLL_DEFAULT_PPL;
    cg_scroll_state_reset(&ev->scroll, ppl);
    return (CGEventRef)ev;
}

void CGEventSetSource(CGEventRef event, CGEventSourceRef source) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL) {
        return;
    }
    if (ev->source != NULL) {
        CFRelease(ev->source);
    }
    ev->source = source ? (CGEventSourceRef)CFRetain(source) : NULL;
    if (source != NULL) {
        struct __CGEventSource *src = (struct __CGEventSource *)source;
        ev->keyboardType = (int64_t)src->keyboardType;
        ev->sourceUserData = src->userData;
        ev->sourceStateID = (int64_t)src->stateID;
        cg_scroll_state_set_pixels_per_line(&ev->scroll, src->pixelsPerLine);
    }
}

CGEventSourceRef CGEventCreateSourceFromEvent(CGEventRef event) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL || ev->source == NULL) {
        return NULL;
    }
    return (CGEventSourceRef)CFRetain(ev->source);
}

CGEventRef CGEventCreateCopy(CGEventRef event) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL) {
        return NULL;
    }
    struct __CGEvent *copy = cgEventAlloc(kCFAllocatorDefault);
    if (copy == NULL) {
        return NULL;
    }
    memcpy((uint8_t *)copy + sizeof(CFRuntimeBase), (const uint8_t *)ev + sizeof(CFRuntimeBase),
           sizeof(struct __CGEvent) - sizeof(CFRuntimeBase));
    copy->unicodeString = NULL;
    copy->unicodeLength = 0;
    copy->unicodeCapacity = 0;
    if (copy->source != NULL) {
        CFRetain(copy->source);
    }
    if (ev->unicodeLength > 0 && ev->unicodeString != NULL) {
        size_t bytes = (size_t)ev->unicodeLength * sizeof(UniChar);
        UniChar *ubuf = (UniChar *)malloc(bytes);
        if (ubuf == NULL) {
            CFRelease(copy);
            return NULL;
        }
        memcpy(ubuf, ev->unicodeString, bytes);
        copy->unicodeString = ubuf;
        copy->unicodeLength = ev->unicodeLength;
        copy->unicodeCapacity = ev->unicodeLength;
    }
    return (CGEventRef)copy;
}

CGEventRef CGEventCreateKeyboardEvent(CGEventSourceRef source, CGKeyCode virtualKey,
                                      bool keyDown) {
    struct __CGEvent *ev = (struct __CGEvent *)CGEventCreate(source);
    if (ev == NULL) {
        return NULL;
    }
    ev->type = keyDown ? kCGEventKeyDown : kCGEventKeyUp;
    ev->virtualKey = virtualKey;
    ev->flags = 0;
    return (CGEventRef)ev;
}

CGEventRef CGEventCreateMouseEvent(CGEventSourceRef source, CGEventType mouseType,
                                   CGPoint mouseCursorPosition, CGMouseButton mouseButton) {
    struct __CGEvent *ev = (struct __CGEvent *)CGEventCreate(source);
    if (ev == NULL) {
        return NULL;
    }
    ev->type = mouseType;
    ev->location = mouseCursorPosition;
    ev->mouseButtonNumber = (int64_t)mouseButton;
    switch (mouseType) {
    case kCGEventLeftMouseDown:
    case kCGEventLeftMouseUp:
    case kCGEventRightMouseDown:
    case kCGEventRightMouseUp:
    case kCGEventOtherMouseDown:
    case kCGEventOtherMouseUp:
        ev->mouseClickState = 1;
        break;
    default:
        break;
    }
    return (CGEventRef)ev;
}

static CGEventRef cg_create_scroll_wheel_event_internal(CGEventSourceRef source,
                                                        CGScrollEventUnit units,
                                                        uint32_t wheelCount,
                                                        const int32_t wheel[3]) {
    if (wheelCount == 0) {
        return NULL;
    }
    struct __CGEvent *ev = (struct __CGEvent *)CGEventCreate(source);
    if (ev == NULL) {
        return NULL;
    }
    ev->type = kCGEventScrollWheel;
    double ppl =
        source ? ((struct __CGEventSource *)source)->pixelsPerLine : CG_SCROLL_DEFAULT_PPL;
    if (!cg_scroll_state_init(&ev->scroll, (uint32_t)units, ppl, wheelCount, wheel)) {
        CFRelease(ev);
        return NULL;
    }
    return (CGEventRef)ev;
}

CGEventRef CGEventCreateScrollWheelEvent(CGEventSourceRef source, CGScrollEventUnit units,
                                         uint32_t wheelCount, int32_t wheel1, ...) {
    if (wheelCount == 0) {
        return NULL;
    }
    int32_t wheel[3] = {wheel1, 0, 0};
    va_list ap;
    va_start(ap, wheel1);
    for (uint32_t i = 1; i < 3 && i < wheelCount; i++) {
        wheel[i] = va_arg(ap, int32_t);
    }
    va_end(ap);
    return cg_create_scroll_wheel_event_internal(source, units, wheelCount, wheel);
}

CGEventRef CGEventCreateScrollWheelEvent2(CGEventSourceRef source, CGScrollEventUnit units,
                                          uint32_t wheelCount, int32_t wheel1, int32_t wheel2,
                                          int32_t wheel3) {
    int32_t wheel[3] = {wheel1, wheel2, wheel3};
    return cg_create_scroll_wheel_event_internal(source, units, wheelCount, wheel);
}

bool CGPreflightListenEventAccess(void) {
    return true;
}

bool CGPreflightPostEventAccess(void) {
    return true;
}

bool CGRequestPostEventAccess(void) {
    return true;
}

bool CGPreflightScreenCaptureAccess(void) {
    return true;
}

bool CGRequestScreenCaptureAccess(void) {
    return true;
}

CGEventType CGEventGetType(CGEventRef event) {
    if (event == NULL) {
        return kCGEventNull;
    }
    return ((struct __CGEvent *)event)->type;
}

void CGEventSetType(CGEventRef event, CGEventType type) {
    if (event == NULL) {
        return;
    }
    ((struct __CGEvent *)event)->type = type;
}

CGEventTimestamp CGEventGetTimestamp(CGEventRef event) {
    if (event == NULL) {
        return 0;
    }
    return ((struct __CGEvent *)event)->timestamp;
}

void CGEventSetTimestamp(CGEventRef event, CGEventTimestamp timestamp) {
    if (event == NULL) {
        return;
    }
    ((struct __CGEvent *)event)->timestamp = timestamp;
}

CGPoint CGEventGetLocation(CGEventRef event) {
    if (event == NULL) {
        return CGPointZero;
    }
    return ((struct __CGEvent *)event)->location;
}

CGPoint CGEventGetUnflippedLocation(CGEventRef event) {
    if (event == NULL) {
        return CGPointZero;
    }
    return ((struct __CGEvent *)event)->location;
}

void CGEventSetLocation(CGEventRef event, CGPoint location) {
    if (event == NULL) {
        return;
    }
    ((struct __CGEvent *)event)->location = location;
}

CGEventFlags CGEventGetFlags(CGEventRef event) {
    if (event == NULL) {
        return 0;
    }
    return ((struct __CGEvent *)event)->flags;
}

void CGEventSetFlags(CGEventRef event, CGEventFlags flags) {
    if (event == NULL) {
        return;
    }
    ((struct __CGEvent *)event)->flags = flags;
}

void CGEventKeyboardGetUnicodeString(CGEventRef event, UniCharCount maxStringLength,
                                     UniCharCount *actualStringLength, UniChar *unicodeString) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL) {
        return;
    }
    if (maxStringLength == 0 || unicodeString == NULL) {
        if (actualStringLength != NULL) {
            *actualStringLength = ev->unicodeLength;
        }
        return;
    }
    UniCharCount copyLen =
        (ev->unicodeLength < maxStringLength) ? ev->unicodeLength : maxStringLength;
    if (copyLen > 0 && ev->unicodeString != NULL) {
        memcpy(unicodeString, ev->unicodeString, (size_t)copyLen * sizeof(UniChar));
    }
    if (actualStringLength != NULL) {
        *actualStringLength = copyLen;
    }
}

void CGEventKeyboardSetUnicodeString(CGEventRef event, UniCharCount stringLength,
                                     const UniChar *unicodeString) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL || unicodeString == NULL) {
        return;
    }
    if (stringLength == 0) {
        ev->unicodeLength = 0;
        return;
    }
    if (stringLength > CG_EVENT_MAX_UNICODE_LEN) {
        stringLength = CG_EVENT_MAX_UNICODE_LEN;
    }
    if (stringLength > ev->unicodeCapacity) {
        UniChar *grown =
            (UniChar *)realloc(ev->unicodeString, (size_t)stringLength * sizeof(UniChar));
        if (grown == NULL) {
            return;
        }
        ev->unicodeString = grown;
        ev->unicodeCapacity = stringLength;
    }
    memcpy(ev->unicodeString, unicodeString, (size_t)stringLength * sizeof(UniChar));
    ev->unicodeLength = stringLength;
}

int64_t CGEventGetIntegerValueField(CGEventRef event, CGEventField field) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL) {
        return 0;
    }
    switch (field) {
    case kCGMouseEventNumber:
        return ev->mouseNumber;
    case kCGMouseEventClickState:
        return ev->mouseClickState;
    case kCGMouseEventPressure:
        return (int64_t)llround(ev->mousePressure);
    case kCGMouseEventButtonNumber:
        return ev->mouseButtonNumber;
    case kCGMouseEventDeltaX:
        return ev->mouseDeltaX;
    case kCGMouseEventDeltaY:
        return ev->mouseDeltaY;
    case kCGMouseEventInstantMouser:
        return ev->mouseInstantMouser;
    case kCGMouseEventSubtype:
        return ev->mouseSubtype;
    case kCGKeyboardEventAutorepeat:
        return ev->keyboardAutorepeat;
    case kCGKeyboardEventKeycode:
        return (int64_t)ev->virtualKey;
    case kCGKeyboardEventKeyboardType:
        return ev->keyboardType;
    case kCGEventTargetUnixProcessID:
        return ev->targetUnixProcessID;
    case kCGEventSourceUnixProcessID:
        return ev->sourceUnixProcessID;
    case kCGEventSourceUserData:
        return ev->sourceUserData;
    case kCGEventSourceStateID:
        return ev->sourceStateID;
    default:
        break;
    }
    int64_t scrollVal = 0;
    if (cg_scroll_state_get_int(&ev->scroll, (uint32_t)field, &scrollVal)) {
        return scrollVal;
    }
    return 0;
}

void CGEventSetIntegerValueField(CGEventRef event, CGEventField field, int64_t value) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL) {
        return;
    }
    switch (field) {
    case kCGMouseEventNumber:
        ev->mouseNumber = value;
        return;
    case kCGMouseEventClickState:
        ev->mouseClickState = value;
        return;
    case kCGMouseEventPressure:
        ev->mousePressure = (double)value;
        return;
    case kCGMouseEventButtonNumber:
        ev->mouseButtonNumber = value;
        return;
    case kCGMouseEventDeltaX:
        ev->mouseDeltaX = value;
        return;
    case kCGMouseEventDeltaY:
        ev->mouseDeltaY = value;
        return;
    case kCGMouseEventInstantMouser:
        ev->mouseInstantMouser = value;
        return;
    case kCGMouseEventSubtype:
        ev->mouseSubtype = value;
        return;
    case kCGKeyboardEventAutorepeat:
        ev->keyboardAutorepeat = value;
        return;
    case kCGKeyboardEventKeycode:
        ev->virtualKey = (CGKeyCode)value;
        return;
    case kCGKeyboardEventKeyboardType:
        ev->keyboardType = value;
        return;
    case kCGEventTargetUnixProcessID:
        ev->targetUnixProcessID = value;
        return;
    case kCGEventSourceUnixProcessID:
        ev->sourceUnixProcessID = value;
        return;
    case kCGEventSourceUserData:
        ev->sourceUserData = value;
        return;
    case kCGEventSourceStateID:
        ev->sourceStateID = value;
        return;
    default:
        break;
    }
    (void)cg_scroll_state_set_int(&ev->scroll, (uint32_t)field, value);
}

double CGEventGetDoubleValueField(CGEventRef event, CGEventField field) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL) {
        return 0.0;
    }
    if (field == kCGMouseEventPressure) {
        return ev->mousePressure;
    }
    double scrollVal = 0.0;
    if (cg_scroll_state_get_double(&ev->scroll, (uint32_t)field, &scrollVal)) {
        return scrollVal;
    }
    switch (field) {
    case kCGMouseEventNumber:
    case kCGMouseEventClickState:
    case kCGMouseEventButtonNumber:
    case kCGMouseEventDeltaX:
    case kCGMouseEventDeltaY:
    case kCGMouseEventInstantMouser:
    case kCGMouseEventSubtype:
    case kCGKeyboardEventAutorepeat:
    case kCGKeyboardEventKeycode:
    case kCGKeyboardEventKeyboardType:
    case kCGEventTargetUnixProcessID:
    case kCGEventSourceUnixProcessID:
    case kCGEventSourceUserData:
    case kCGEventSourceStateID:
        return (double)CGEventGetIntegerValueField(event, field);
    default:
        return 0.0;
    }
}

void CGEventSetDoubleValueField(CGEventRef event, CGEventField field, double value) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL) {
        return;
    }
    if (field == kCGMouseEventPressure) {
        ev->mousePressure = isfinite(value) ? value : 0.0;
        return;
    }
    if (cg_scroll_state_set_double(&ev->scroll, (uint32_t)field, value)) {
        return;
    }
    switch (field) {
    case kCGMouseEventNumber:
    case kCGMouseEventClickState:
    case kCGMouseEventButtonNumber:
    case kCGMouseEventDeltaX:
    case kCGMouseEventDeltaY:
    case kCGMouseEventInstantMouser:
    case kCGMouseEventSubtype:
    case kCGKeyboardEventAutorepeat:
    case kCGKeyboardEventKeycode:
    case kCGKeyboardEventKeyboardType:
    case kCGEventTargetUnixProcessID:
    case kCGEventSourceUnixProcessID:
    case kCGEventSourceUserData:
    case kCGEventSourceStateID:
        if (isfinite(value)) {
            CGEventSetIntegerValueField(event, field, (int64_t)llround(value));
        }
        return;
    default:
        return;
    }
}

CFDataRef CGEventCreateData(CFAllocatorRef allocator, CGEventRef event) {
    struct __CGEvent *ev = (struct __CGEvent *)event;
    if (ev == NULL) {
        return NULL;
    }
    uint32_t ulen = (ev->unicodeLength <= CG_EVENT_MAX_UNICODE_LEN) ? (uint32_t)ev->unicodeLength
                                                                    : CG_EVENT_MAX_UNICODE_LEN;
    size_t ubytes = (size_t)ulen * sizeof(UniChar);
    size_t totalBytes = sizeof(cg_event_wire_v1_t) + ubytes;
    uint8_t *buf = (uint8_t *)malloc(totalBytes);
    if (buf == NULL) {
        return NULL;
    }

    cg_event_wire_v1_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = CG_EVENT_WIRE_MAGIC;
    hdr.version = CG_EVENT_WIRE_VERSION;
    hdr.type = (uint32_t)ev->type;
    hdr.virtualKey = (uint32_t)ev->virtualKey;
    hdr.timestamp = (uint64_t)ev->timestamp;
    hdr.flags = (uint64_t)ev->flags;
    hdr.locX = (double)ev->location.x;
    hdr.locY = (double)ev->location.y;
    hdr.mouseNumber = ev->mouseNumber;
    hdr.mouseClickState = ev->mouseClickState;
    hdr.mousePressure = ev->mousePressure;
    hdr.mouseButtonNumber = ev->mouseButtonNumber;
    hdr.mouseDeltaX = ev->mouseDeltaX;
    hdr.mouseDeltaY = ev->mouseDeltaY;
    hdr.mouseInstantMouser = ev->mouseInstantMouser;
    hdr.mouseSubtype = ev->mouseSubtype;
    hdr.keyboardAutorepeat = ev->keyboardAutorepeat;
    hdr.keyboardType = ev->keyboardType;
    hdr.targetUnixProcessID = ev->targetUnixProcessID;
    hdr.sourceUnixProcessID = ev->sourceUnixProcessID;
    hdr.sourceUserData = ev->sourceUserData;
    hdr.sourceStateID = ev->sourceStateID;
    hdr.scroll = ev->scroll;
    hdr.unicodeLength = ulen;

    memcpy(buf, &hdr, sizeof(hdr));
    if (ulen > 0 && ev->unicodeString != NULL) {
        memcpy(buf + sizeof(hdr), ev->unicodeString, ubytes);
    }

    CFAllocatorRef alloc = (allocator != NULL) ? allocator : kCFAllocatorDefault;
    CFDataRef out = CFDataCreate(alloc, buf, (CFIndex)totalBytes);
    free(buf);
    return out;
}

CGEventRef CGEventCreateFromData(CFAllocatorRef allocator, CFDataRef data) {
    if (data == NULL) {
        return NULL;
    }
    CFIndex len = CFDataGetLength(data);
    if (len < (CFIndex)sizeof(cg_event_wire_v1_t)) {
        return NULL;
    }
    const uint8_t *bytes = CFDataGetBytePtr(data);
    if (bytes == NULL) {
        return NULL;
    }

    cg_event_wire_v1_t hdr;
    memcpy(&hdr, bytes, sizeof(hdr));
    if (hdr.magic != CG_EVENT_WIRE_MAGIC || hdr.version != CG_EVENT_WIRE_VERSION ||
        hdr.unicodeLength > CG_EVENT_MAX_UNICODE_LEN) {
        return NULL;
    }
    size_t expectedBytes = sizeof(cg_event_wire_v1_t) + (size_t)hdr.unicodeLength * sizeof(UniChar);
    if ((size_t)len != expectedBytes) {
        return NULL;
    }

    struct __CGEvent *ev = cgEventAlloc(allocator);
    if (ev == NULL) {
        return NULL;
    }
    ev->type = (CGEventType)hdr.type;
    ev->virtualKey = (CGKeyCode)hdr.virtualKey;
    ev->timestamp = (CGEventTimestamp)hdr.timestamp;
    ev->flags = (CGEventFlags)hdr.flags;
    ev->location = CGPointMake((CGFloat)hdr.locX, (CGFloat)hdr.locY);
    ev->mouseNumber = hdr.mouseNumber;
    ev->mouseClickState = hdr.mouseClickState;
    ev->mousePressure = hdr.mousePressure;
    ev->mouseButtonNumber = hdr.mouseButtonNumber;
    ev->mouseDeltaX = hdr.mouseDeltaX;
    ev->mouseDeltaY = hdr.mouseDeltaY;
    ev->mouseInstantMouser = hdr.mouseInstantMouser;
    ev->mouseSubtype = hdr.mouseSubtype;
    ev->keyboardAutorepeat = hdr.keyboardAutorepeat;
    ev->keyboardType = hdr.keyboardType;
    ev->targetUnixProcessID = hdr.targetUnixProcessID;
    ev->sourceUnixProcessID = hdr.sourceUnixProcessID;
    ev->sourceUserData = hdr.sourceUserData;
    ev->sourceStateID = hdr.sourceStateID;
    ev->scroll = hdr.scroll;

    if (hdr.unicodeLength > 0) {
        size_t ubytes = (size_t)hdr.unicodeLength * sizeof(UniChar);
        UniChar *ubuf = (UniChar *)malloc(ubytes);
        if (ubuf == NULL) {
            CFRelease(ev);
            return NULL;
        }
        memcpy(ubuf, bytes + sizeof(hdr), ubytes);
        ev->unicodeString = ubuf;
        ev->unicodeLength = hdr.unicodeLength;
        ev->unicodeCapacity = hdr.unicodeLength;
    }
    return (CGEventRef)ev;
}

/* In-process Quartz event taps and event posting.  Taps observe events
 * delivered through this process's CoreGraphics (CGEventPost /
 * CGEventPostToPid / CGEventTapPostEvent) and callbacks execute with the
 * documented tap options, masks, enable state and tap list metadata. */
typedef struct cg_tap_entry {
    CFMachPortRef       port;
    pid_t               pid;
    CGEventTapOptions   options;
    CGEventMask         mask;
    CGEventTapCallBack  callback;
    void               *userInfo;
    bool                enabled;
    uint32_t            tapID;
    struct cg_tap_entry *next;
} cg_tap_entry_t;

static pthread_mutex_t sTapLock = PTHREAD_MUTEX_INITIALIZER;
static cg_tap_entry_t *sTapList = NULL;
static uint32_t sNextTapID = 1;

static void cgTapPortCallout(CFMachPortRef port, void *msg, CFIndex size, void *info) {
    (void)port; (void)msg; (void)size; (void)info;
}

static void cgTapPruneLocked(void) {
    cg_tap_entry_t **pp = &sTapList;
    while (*pp != NULL) {
        cg_tap_entry_t *e = *pp;
        if (!CFMachPortIsValid(e->port) || CFGetRetainCount((CFTypeRef)e->port) <= 1) {
            *pp = e->next;
            if (CFMachPortIsValid(e->port)) {
                CFMachPortInvalidate(e->port);
            }
            CFRelease(e->port);
            free(e);
        } else {
            pp = &e->next;
        }
    }
}

static CFMachPortRef cgTapCreateInternal(pid_t pid, CGEventTapPlacement place,
                                         CGEventTapOptions options,
                                         CGEventMask eventsOfInterest,
                                         CGEventTapCallBack callback, void *userInfo) {
    (void)place;
    if (callback == NULL) {
        return NULL;
    }
    if (options != kCGEventTapOptionDefault && options != kCGEventTapOptionListenOnly) {
        return NULL;
    }
    CFMachPortRef port = CFMachPortCreate(kCFAllocatorDefault, cgTapPortCallout,
                                          NULL, NULL);
    if (port == NULL) {
        return NULL;
    }
    cg_tap_entry_t *entry = (cg_tap_entry_t *)calloc(1, sizeof(*entry));
    if (entry == NULL) {
        CFRelease(port);
        return NULL;
    }
    entry->port = CFRetain(port);
    entry->pid = pid;
    entry->options = options;
    entry->mask = eventsOfInterest;
    entry->callback = callback;
    entry->userInfo = userInfo;
    entry->enabled = true;
    pthread_mutex_lock(&sTapLock);
    cgTapPruneLocked();
    entry->tapID = sNextTapID++;
    entry->next = sTapList;
    sTapList = entry;
    pthread_mutex_unlock(&sTapLock);
    return port;
}

CFMachPortRef CGEventTapCreate(CGEventTapLocation tap, CGEventTapPlacement place,
                               CGEventTapOptions options, CGEventMask eventsOfInterest,
                               CGEventTapCallBack callback, void *userInfo) {
    (void)tap;
    return cgTapCreateInternal(0, place, options, eventsOfInterest, callback, userInfo);
}

CFMachPortRef CGEventTapCreateForPSN(void *processSerialNumber, CGEventTapPlacement place,
                                     CGEventTapOptions options, CGEventMask eventsOfInterest,
                                     CGEventTapCallBack callback, void *userInfo) {
    if (processSerialNumber == NULL) {
        return NULL;
    }
    const uint32_t *psn = (const uint32_t *)processSerialNumber;
    if (psn[0] != 0 || psn[1] == 0) {
        return NULL;
    }
    return CGEventTapCreateForPid((pid_t)psn[1], place, options,
                                  eventsOfInterest, callback, userInfo);
}

CFMachPortRef CGEventTapCreateForPid(pid_t pid, CGEventTapPlacement place,
                                     CGEventTapOptions options, CGEventMask eventsOfInterest,
                                     CGEventTapCallBack callback, void *userInfo) {
    if (pid <= 0) {
        return NULL;
    }
    return cgTapCreateInternal(pid, place, options, eventsOfInterest, callback, userInfo);
}

void CGEventTapEnable(CFMachPortRef tap, bool enable) {
    if (tap == NULL) {
        return;
    }
    pthread_mutex_lock(&sTapLock);
    cgTapPruneLocked();
    for (cg_tap_entry_t *e = sTapList; e != NULL; e = e->next) {
        if (e->port == tap) {
            e->enabled = enable ? true : false;
            break;
        }
    }
    pthread_mutex_unlock(&sTapLock);
}

bool CGEventTapIsEnabled(CFMachPortRef tap) {
    if (tap == NULL) {
        return false;
    }
    bool result = false;
    pthread_mutex_lock(&sTapLock);
    cgTapPruneLocked();
    for (cg_tap_entry_t *e = sTapList; e != NULL; e = e->next) {
        if (e->port == tap) {
            result = e->enabled;
            break;
        }
    }
    pthread_mutex_unlock(&sTapLock);
    return result;
}

static void cgDeliverEventToTaps(CGEventRef event, pid_t pid, cg_tap_entry_t *skip) {
    if (event == NULL) {
        return;
    }
    struct __CGEvent *ev = (struct __CGEvent *)event;
    CGEventType type = ev->type;
    pthread_mutex_lock(&sTapLock);
    cgTapPruneLocked();
    size_t count = 0;
    for (cg_tap_entry_t *e = sTapList; e != NULL; e = e->next) {
        count++;
    }
    if (count == 0) {
        pthread_mutex_unlock(&sTapLock);
        return;
    }
    cg_tap_entry_t **snap = (cg_tap_entry_t **)calloc(count, sizeof(*snap));
    if (snap == NULL) {
        pthread_mutex_unlock(&sTapLock);
        return;
    }
    size_t n = 0;
    for (cg_tap_entry_t *e = sTapList; e != NULL && n < count; e = e->next) {
        if (e == skip) continue;
        if (e->enabled && (e->mask & ((CGEventMask)1 << (unsigned)type)) != 0) {
            snap[n++] = e;
        }
    }
    for (size_t i = 0; i < n; i++) {
        CFRetain(snap[i]->port);
    }
    pthread_mutex_unlock(&sTapLock);

    for (size_t i = 0; i < n; i++) {
        cg_tap_entry_t *e = snap[i];
        if (e->pid != 0 && pid != 0 && e->pid != pid) {
            CFRelease(e->port);
            continue;
        }
        CGEventRef replacement = e->callback((CGEventTapProxy)e, type, event,
                                             e->userInfo);
        if (replacement != NULL && e->options == kCGEventTapOptionDefault &&
            replacement != event) {
            /* Active taps may replace the event; copy its fields onto the
             * event being delivered to later observers. */
            CGEventSetType(event, CGEventGetType(replacement));
            CGEventSetFlags(event, CGEventGetFlags(replacement));
            CGEventSetLocation(event, CGEventGetLocation(replacement));
            CGEventSetIntegerValueField(event, kCGKeyboardEventKeycode,
                CGEventGetIntegerValueField(replacement, kCGKeyboardEventKeycode));
        }
        CFRelease(e->port);
    }
    free(snap);
}

void CGEventTapPostEvent(CGEventTapProxy proxy, CGEventRef event) {
    if (event != NULL) {
        cgEventRecordActivity();
        cgDeliverEventToTaps(event, (pid_t)0, (cg_tap_entry_t *)proxy);
    }
}

void CGEventPost(CGEventTapLocation tap, CGEventRef event) {
    (void)tap;
    if (event != NULL) {
        cgEventRecordActivity();
        pid_t target = (pid_t)((struct __CGEvent *)event)->targetUnixProcessID;
        cgDeliverEventToTaps(event, target, NULL);
    }
}

void CGEventPostToPSN(void *processSerialNumber, CGEventRef event) {
    if (processSerialNumber == NULL || event == NULL) {
        return;
    }
    const uint32_t *psn = (const uint32_t *)processSerialNumber;
    if (psn[0] != 0 || psn[1] == 0) {
        return;
    }
    CGEventPostToPid((pid_t)psn[1], event);
}

void CGEventPostToPid(pid_t pid, CGEventRef event) {
    if (event == NULL || pid <= 0) {
        return;
    }
    struct __CGEvent *ev = (struct __CGEvent *)event;
    ev->targetUnixProcessID = (int64_t)pid;
    cgEventRecordActivity();
    cgDeliverEventToTaps(event, pid, NULL);
}

CGError CGGetEventTapList(uint32_t maxNumberOfTaps, CGEventTapInformation *tapList,
                          uint32_t *eventTapCount) {
    uint32_t total = 0;
    pthread_mutex_lock(&sTapLock);
    cgTapPruneLocked();
    for (cg_tap_entry_t *e = sTapList; e != NULL; e = e->next) {
        if (tapList == NULL || total >= maxNumberOfTaps) {
            total++;
            continue;
        }
        CGEventTapInformation info;
        memset(&info, 0, sizeof(info));
        info.avgUsecLatency = 0;
        info.enabled = e->enabled;
        info.eventTapID = e->tapID;
        info.eventsOfInterest = e->mask;
        info.maxUsecLatency = 0;
        info.minUsecLatency = 0;
        info.options = e->options;
        info.processBeingTapped = e->pid;
        info.tapPoint = kCGSessionEventTap;
        info.tappingProcess = getpid();
        tapList[total] = info;
        total++;
    }
    pthread_mutex_unlock(&sTapLock);
    if (eventTapCount != NULL) {
        *eventTapCount = total;
    }
    return kCGErrorSuccess;
}

CGEventSourceRef CGEventSourceCreate(CGEventSourceStateID stateID) {
    CFTypeID typeID = CGEventSourceGetTypeID();
    if (typeID == _kCFRuntimeNotATypeID) {
        return NULL;
    }
    struct __CGEventSource *src = (struct __CGEventSource *)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, typeID, sizeof(struct __CGEventSource) - sizeof(CFRuntimeBase), NULL);
    if (src == NULL) {
        return NULL;
    }
    memset((uint8_t *)src + sizeof(CFRuntimeBase), 0,
           sizeof(struct __CGEventSource) - sizeof(CFRuntimeBase));
    src->stateID = stateID;
    src->keyboardType = Y1_DEFAULT_KEYBOARD_TYPE;
    /* SDK/host probe: CGEventSourceGetPixelsPerLine() defaults to 10.0. */
    src->pixelsPerLine = 10.0;
    return (CGEventSourceRef)src;
}

CGEventSourceKeyboardType CGEventSourceGetKeyboardType(CGEventSourceRef source) {
    if (source == NULL) {
        return Y1_DEFAULT_KEYBOARD_TYPE;
    }
    return ((struct __CGEventSource *)source)->keyboardType;
}

void CGEventSourceSetKeyboardType(CGEventSourceRef source,
                                  CGEventSourceKeyboardType keyboardType) {
    if (source == NULL) {
        return;
    }
    ((struct __CGEventSource *)source)->keyboardType = keyboardType;
}

CGEventSourceStateID CGEventSourceGetSourceStateID(CGEventSourceRef source) {
    struct __CGEventSource *src = (struct __CGEventSource *)source;
    if (src == NULL) {
        return kCGEventSourceStatePrivate;
    }
    return src->stateID;
}

bool CGEventSourceButtonState(CGEventSourceStateID stateID, CGMouseButton button) {
    (void)stateID;
    (void)button;
    return false;
}

bool CGEventSourceKeyState(CGEventSourceStateID stateID, CGKeyCode key) {
    (void)stateID;
    (void)key;
    return false;
}

CGEventFlags CGEventSourceFlagsState(CGEventSourceStateID stateID) {
    (void)stateID;
    return 0;
}

CFTimeInterval CGEventSourceSecondsSinceLastEventType(CGEventSourceStateID stateID,
                                                      CGEventType eventType) {
    (void)eventType;
    if (stateID != kCGEventSourceStateCombinedSessionState &&
        stateID != kCGEventSourceStateHIDSystemState && stateID != kCGEventSourceStatePrivate) {
        return 0.0;
    }
    double now = cgEventMonotonicSeconds();
    pthread_mutex_lock(&sIdleTimeLock);
    if (sLastInputEventSec < 0.0) {
        sLastInputEventSec = now;
    }
    double delta = now - sLastInputEventSec;
    pthread_mutex_unlock(&sIdleTimeLock);
    if (!isfinite(delta) || delta < 0.0) {
        return 0.0;
    }
    return (CFTimeInterval)delta;
}

uint32_t CGEventSourceCounterForEventType(CGEventSourceStateID stateID, CGEventType eventType) {
    (void)stateID;
    (void)eventType;
    return 0;
}

int64_t CGEventSourceGetUserData(CGEventSourceRef source) {
    if (source == NULL) {
        return 0;
    }
    return ((struct __CGEventSource *)source)->userData;
}

void CGEventSourceSetUserData(CGEventSourceRef source, int64_t userData) {
    if (source == NULL) {
        return;
    }
    ((struct __CGEventSource *)source)->userData = userData;
}

CGEventFilterMask CGEventSourceGetLocalEventsFilterDuringSuppressionState(
    CGEventSourceRef source, CGEventSuppressionState state) {
    (void)source;
    (void)state;
    return 0;
}

void CGEventSourceSetLocalEventsFilterDuringSuppressionState(CGEventSourceRef source,
                                                             CGEventFilterMask filter,
                                                             CGEventSuppressionState state) {
    (void)source;
    (void)filter;
    (void)state;
}

CFTimeInterval CGEventSourceGetLocalEventsSuppressionInterval(CGEventSourceRef source) {
    (void)source;
    return 0.0;
}

void CGEventSourceSetLocalEventsSuppressionInterval(CGEventSourceRef source,
                                                    CFTimeInterval seconds) {
    (void)source;
    (void)seconds;
}

double CGEventSourceGetPixelsPerLine(CGEventSourceRef source) {
    struct __CGEventSource *src = (struct __CGEventSource *)source;
    return src ? src->pixelsPerLine : 10.0;
}

void CGEventSourceSetPixelsPerLine(CGEventSourceRef source, double pixelsPerLine) {
    struct __CGEventSource *src = (struct __CGEventSource *)source;
    if (src != NULL && pixelsPerLine > 0.0) {
        src->pixelsPerLine = pixelsPerLine;
    }
}
