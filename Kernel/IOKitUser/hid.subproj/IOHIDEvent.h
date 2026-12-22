/*
 * Original implementation of IOHIDEvent
 *
 * Copyright (C) 2026 Zoe Knox. All rights reserved.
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

#ifndef _IOHIDEvent_H_
#define _IOHIDEvent_H_

#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFRuntime.h>
#include <IOKit/hidobjc/hidobjcbase.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include "IOHIDElement.h"

__BEGIN_DECLS

struct IOHIDEvent { // FIXME: is this the right order??
    CFRuntimeBase base;
    uint32_t type;
    IOHIDEventData *data;
    CFMutableArrayRef children;
    struct IOHIDEvent *parent;
    size_t capacity;
    AbsoluteTime timeStamp;
    uint64_t senderID;
    uint64_t typeMask;
    IOOptionBits options;
    uint32_t eventCount;

    IOHIDElementCookie elementCookie;
    void *longValue;
    uint32_t longValueSize;
    int32_t value;
};

IOHIDEventType IOHIDEventGetType(IOHIDEventRef event);
uint64_t IOHIDEventGetTimeStamp(IOHIDEventRef event);
void IOHIDEventSetTimeStamp(IOHIDEventRef event, uint64_t timeStamp);
uint64_t IOHIDEventGetSenderID(IOHIDEventRef event);
void IOHIDEventSetSenderID(IOHIDEventRef event, uint64_t senderID);
IOOptionBits IOHIDEventGetEventFlags(IOHIDEventRef event);
void IOHIDEventSetEventFlags(IOHIDEventRef event, IOOptionBits flags);
Boolean IOHIDEventConformsTo(IOHIDEventRef event, IOHIDEventType type);
CFIndex IOHIDEventGetIntegerValue(IOHIDEventRef event, IOHIDEventField key);
void IOHIDEventSetIntegerValue(IOHIDEventRef event, IOHIDEventField key, CFIndex value);
double IOHIDEventGetDoubleValue(IOHIDEventRef event, IOHIDEventField key);
void IOHIDEventSetDoubleValue(IOHIDEventRef event, IOHIDEventField key, double value);
IOHIDFloat IOHIDEventGetFloatValue(IOHIDEventRef event, IOHIDEventField key);
CFArrayRef IOHIDEventGetChildren(IOHIDEventRef event);

void IOHIDEventGetVendorDefinedData(IOHIDEventRef event,
	uint8_t **data,
        uint32_t *length);

void IOHIDEventAppendEvent(IOHIDEventRef event,
        IOHIDEventRef childEvent,
	uint32_t flags __unused);

IOHIDEventRef IOHIDEventCreateKeyboardEvent(CFAllocatorRef allocator,
    uint64_t timeStamp,
    uint32_t usagePage,
    uint32_t usage,
    Boolean down,
    IOOptionBits options);

IOHIDEventRef IOHIDEventCreateRelativePointerEvent(CFAllocatorRef allocator,
    uint64_t timeStamp,
    IOHIDFloat x,
    IOHIDFloat y,
    IOHIDFloat z,
    uint32_t buttonState,
    IOOptionBits options);

IOHIDEventRef IOHIDEventCreateMouseEvent(CFAllocatorRef allocator,
    uint64_t timeStamp,
    IOHIDFloat x,
    IOHIDFloat y,
    IOHIDFloat z,
    uint32_t buttonMask,
    IOOptionBits options);

IOHIDEventRef IOHIDEventCreateScrollEvent(CFAllocatorRef allocator,
    uint64_t timeStamp,
    IOHIDFloat x,
    IOHIDFloat y,
    IOHIDFloat z,
    IOOptionBits options);

IOHIDEventRef IOHIDEventCreateVendorDefinedEvent(CFAllocatorRef allocator,
    AbsoluteTime timeStamp,
    uint16_t usagePage,
    uint16_t usage,
    uint32_t version,
    const uint8_t *data,
    CFIndex length,
    IOHIDEventOptionBits options);

CFStringRef IOHIDEventCopyDescription(IOHIDEventRef event);


__END_DECLS

#endif /* _IOHIDEvent_H_ */
