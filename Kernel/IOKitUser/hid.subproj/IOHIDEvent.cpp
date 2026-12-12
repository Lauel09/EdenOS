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

#include <stdatomic.h>
#include <pthread.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "IOHIDEvent.h"
#include <IOKit/hid/IOHIDEventStructDefs.h>
#include <IOKit/hid/IOHIDEventData.h>
#include <IOKit/hid/IOHIDEventTypes.h>

extern "C" IOHIDEventRef _IOHIDEventCreateWithQueueElement(CFAllocatorRef allocator,
    const void *bytes, uint32_t length);

static void __IOHIDEventRelease(CFTypeRef object);

static const CFRuntimeClass __IOHIDEventClass = {
    0, "IOHIDEvent", NULL, NULL, __IOHIDEventRelease, NULL, NULL, NULL, NULL, NULL, NULL
};

static CFTypeID __eventTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t __eventTypeInit = PTHREAD_ONCE_INIT;

static void __IOHIDEventRegister(void)
{
    __eventTypeID = _CFRuntimeRegisterClass(&__IOHIDEventClass);
}

static CFTypeID __W2EventGetTypeID(void)
{
    pthread_once(&__eventTypeInit, __IOHIDEventRegister);
    return __eventTypeID;
}

static void __IOHIDEventRelease(CFTypeRef object)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)object;
    if (s->data) free(s->data);
    if (s->children) CFRelease(s->children);
}

static struct IOHIDEvent *
__eventAlloc(CFAllocatorRef allocator, uint32_t dataSize, IOHIDEventType type)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)_CFRuntimeCreateInstance(
        allocator, __W2EventGetTypeID(),
        sizeof(struct IOHIDEvent) - sizeof(CFRuntimeBase), NULL);
    if (!s) return NULL;
    s->type = type;
    s->data = (IOHIDEventData *)calloc(1, dataSize ? dataSize : sizeof(IOHIDEventData));
    if (!s->data) { CFRelease(s); return NULL; }
    s->data->size = dataSize;
    s->data->type = type;
    s->children = CFArrayCreateMutable(allocator, 0, &kCFTypeArrayCallBacks);
    return s;
}

static IOHIDEventRef
__W2EventCreate(CFAllocatorRef allocator, CFIndex dataSize,
                  IOHIDEventType type, uint64_t timeStamp, IOOptionBits options)
{
    struct IOHIDEvent *s = __eventAlloc(allocator, (uint32_t)dataSize, type);
    if (s) {
        s->timeStamp = *(AbsoluteTime *)&timeStamp;
        s->options = options;
    }
    return (IOHIDEventRef)s;
}

static IOHIDEventRef
__eventFromData(CFAllocatorRef allocator, const IOHIDEventData *data,
                uint64_t timeStamp, uint64_t senderID, IOOptionBits options)
{
    struct IOHIDEvent *s = __eventAlloc(allocator, data->size, data->type);
    if (!s) return NULL;
    memcpy(s->data, data, data->size);
    s->timeStamp = *(AbsoluteTime *)&timeStamp;
    s->senderID = senderID;
    s->options = options;
    return (IOHIDEventRef)s;
}

extern "C" IOHIDEventRef
_IOHIDEventCreateWithQueueElement(CFAllocatorRef allocator, const void *bytes, uint32_t length)
{
    const uint8_t *p = (const uint8_t *)bytes;
    uint64_t timeStamp, senderID;
    uint32_t options, count, offset;
    IOHIDEventRef event;

    if (!bytes || length < 28 + sizeof(IOHIDEventData)) return NULL;
    memcpy(&timeStamp, p + 0, 8);
    memcpy(&senderID, p + 8, 8);
    memcpy(&options, p + 16, 4);
    memcpy(&count, p + 24, 4);
    (void)count;
    const IOHIDEventData *data = (const IOHIDEventData *)(p + 28);
    if (data->size < sizeof(IOHIDEventData) || 28 + data->size > length) return NULL;
    event = __eventFromData(allocator, data, timeStamp, senderID, options);
    if (!event) return NULL;
    struct IOHIDEvent *parent = (struct IOHIDEvent *)event;
    offset = 28 + data->size;
    while (offset + sizeof(IOHIDEventData) <= length) {
        const IOHIDEventData *child = (const IOHIDEventData *)(p + offset);
        if (child->size < sizeof(IOHIDEventData) || offset + child->size > length) break;
        IOHIDEventRef c = __eventFromData(allocator, child, timeStamp, senderID, options);
        if (c) {
            ((struct IOHIDEvent *)c)->parent = parent;
            CFArrayAppendValue(parent->children, c);
            CFRelease(c);
        }
        offset += child->size;
    }
    return event;
}

OS_EXPORT
IOHIDEventType IOHIDEventGetType(IOHIDEventRef event)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    return s ? s->type : kIOHIDEventTypeNULL;
}

extern "C" uint64_t IOHIDEventGetTimeStamp(IOHIDEventRef event)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    return s ? *(uint64_t *)&s->timeStamp : 0;
}

extern "C" uint64_t IOHIDEventGetSenderID(IOHIDEventRef event)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    return s ? s->senderID : 0;
}

extern "C" CFArrayRef IOHIDEventGetChildren(IOHIDEventRef event)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    return s && s->children ? s->children : CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
}

extern "C" double IOHIDEventGetDoubleValue(IOHIDEventRef event, IOHIDEventField key);

static struct IOHIDEvent *
__eventForType(struct IOHIDEvent *s, IOHIDEventType type)
{
    if (!s) return NULL;
    if (type == kIOHIDEventTypeNULL || type == s->type) return s;
    CFIndex i, n = s->children ? CFArrayGetCount(s->children) : 0;
    for (i = 0; i < n; i++) {
        struct IOHIDEvent *c = (struct IOHIDEvent *)CFArrayGetValueAtIndex(s->children, i);
        if (c && c->type == type) return c;
    }
    return NULL;
}

static int __unimplLogged = 0;
static void __logUnimpl(const char *what, uint32_t a, uint32_t b)
{
    if (!__atomic_exchange_n(&__unimplLogged, 1, __ATOMIC_RELAXED))
        fprintf(stderr, "[EDEN-UNIMPL] IOHIDEvent %s %u %u\n", what, a, b);
}

extern "C" CFIndex
IOHIDEventGetIntegerValue(IOHIDEventRef event, IOHIDEventField key)
{
    struct IOHIDEvent *s0 = (struct IOHIDEvent *)event;
    IOHIDEventType ftype = (key >> 16) & 0xffff;
    uint32_t off = key & 0xffff;
    struct IOHIDEvent *s = __eventForType(s0, ftype);
    if (!s || !s->data) return 0;
    IOHIDEventData *d = s->data;

    switch (s->type) {
    case kIOHIDEventTypeKeyboard: {
        IOHIDKeyboardEventData *k = (IOHIDKeyboardEventData *)d;
        switch (off) {
        case 0: return k->usagePage;
        case 1: return k->usage;
        case 2: return k->down ? 1 : 0;
        case 3: return k->options.repeat ? 1 : 0;
        case 4: return k->pressCount;
        }
        break;
    }
    case kIOHIDEventTypePointer: {
        IOHIDPointerEventData *p = (IOHIDPointerEventData *)d;
        switch (off) {
        case 0: return (int32_t)(p->position.x >> 16);
        case 1: return (int32_t)(p->position.y >> 16);
        case 2: return (int32_t)(p->position.z >> 16);
        case 3: return p->button.mask;
        }
        break;
    }
    case kIOHIDEventTypeButton: {
        switch (off) {
        case 0: return *(uint32_t *)((uint8_t *)d + 16);
        case 2: return *(uint32_t *)((uint8_t *)d + 20);
        case 3: return *(uint32_t *)((uint8_t *)d + 24);
        }
        break;
    }
    case kIOHIDEventTypeVendorDefined: {
        IOHIDVendorDefinedEventData *v = (IOHIDVendorDefinedEventData *)d;
        switch (off) {
        case 0: return v->usagePage;
        case 1: return v->usage;
        case 2: return v->version;
        case 3: return v->length;
        }
        break;
    }
    default:
        break;
    }
    __logUnimpl("GetIntegerValue", s->type, off);
    return 0;
}

extern "C" double
IOHIDEventGetDoubleValue(IOHIDEventRef event, IOHIDEventField key)
{
    struct IOHIDEvent *s0 = (struct IOHIDEvent *)event;
    IOHIDEventType ftype = (key >> 16) & 0xffff;
    uint32_t off = key & 0xffff;
    struct IOHIDEvent *s = __eventForType(s0, ftype);
    if (!s || !s->data) return 0;
    if (s->type == kIOHIDEventTypePointer) {
        IOHIDPointerEventData *p = (IOHIDPointerEventData *)s->data;
        if (off == 0) return p->position.x / 65536.0;
        if (off == 1) return p->position.y / 65536.0;
        if (off == 2) return p->position.z / 65536.0;
    }
    if (s->type == kIOHIDEventTypeTranslation) {
        IOHIDAxisEventData *a = (IOHIDAxisEventData *)s->data;
        if (off == 0) return a->position.x / 65536.0;
        if (off == 1) return a->position.y / 65536.0;
        if (off == 2) return a->position.z / 65536.0;
    }
    return (double)IOHIDEventGetIntegerValue(event, key);
}

extern "C" Boolean
IOHIDEventConformsTo(IOHIDEventRef event, IOHIDEventType type)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    if (!s) return false;
    if (type == kIOHIDEventTypeNULL || type == s->type) return true;
    return __eventForType(s, type) != NULL;
}

extern "C" void
IOHIDEventGetVendorDefinedData(IOHIDEventRef event, uint8_t **data, uint32_t *length)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    if (!s || s->type != kIOHIDEventTypeVendorDefined) {
        if (data) *data = NULL;
        if (length) *length = 0;
        return;
    }
    IOHIDVendorDefinedEventData *v = (IOHIDVendorDefinedEventData *)s->data;
    if (data) *data = v->data;
    if (length) *length = v->length;
}

extern "C" void
IOHIDEventAppendEvent(IOHIDEventRef event, IOHIDEventRef childEvent, uint32_t flags)
{
    (void)flags;
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    struct IOHIDEvent *c = (struct IOHIDEvent *)childEvent;
    if (!s || !c) return;
    if (!s->children)
        s->children = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    c->parent = s;
    CFArrayAppendValue(s->children, c);
}

extern "C" IOHIDEventRef
IOHIDEventCreateVendorDefinedEvent(CFAllocatorRef allocator, AbsoluteTime timeStamp,
    uint16_t usagePage, uint16_t usage, uint32_t version,
    const uint8_t *data, CFIndex length, IOHIDEventOptionBits options)
{
    uint32_t size = (uint32_t)(sizeof(IOHIDVendorDefinedEventData) + (length > 0 ? length : 0));
    IOHIDEventRef event = __W2EventCreate(allocator, size, kIOHIDEventTypeVendorDefined,
        *(uint64_t *)&timeStamp, options);
    if (!event) return NULL;
    IOHIDVendorDefinedEventData *v = (IOHIDVendorDefinedEventData *)((struct IOHIDEvent *)event)->data;
    v->usagePage = usagePage;
    v->usage = usage;
    v->version = version;
    v->length = (uint32_t)length;
    if (data && length > 0) memcpy(v->data, data, length);
    return event;
}

extern "C" CFStringRef
IOHIDEventCopyDescription(IOHIDEventRef event)
{
    struct IOHIDEvent *s = (struct IOHIDEvent *)event;
    if (!s) return CFStringCreateWithCString(kCFAllocatorDefault, "<IOHIDEvent NULL>", kCFStringEncodingUTF8);
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
        CFSTR("<IOHIDEvent type=%u sender=%llu ts=%llu>"),
        s->type, (unsigned long long)s->senderID,
        (unsigned long long)*(uint64_t *)&s->timeStamp);
}
