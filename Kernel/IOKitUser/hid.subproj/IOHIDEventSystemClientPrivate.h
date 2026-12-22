/*
 * Copyright (C) 2026 Zoe Knox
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

#ifndef _IOHIDEventSystemClientPrivate_h
#define _IOHIDEventSystemClientPrivate_h

#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>

typedef struct __IOHIDEvent *IOHIDEventRef;

__BEGIN_DECLS

typedef uint32_t IOHIDEventSystemClientType;
typedef struct __IOHIDEventSystemClient * IOHIDEventSystemClientRef;


extern CF_ENUM(IOHIDEventSystemClientType, _IOHIDEventSystemClientType) {
    kIOHIDEventSystemClientTypeAdmin = 0,
    kIOHIDEventSystemClientTypeMonitor = 1,
    kIOHIDEventSystemClientTypeFilter = 2,
    kIOHIDEventSystemClientTypePassive = 3,
    kIOHIDEventSystemClientTypeRateControlled = 4
};

CF_EXPORT _Nullable
IOHIDEventSystemClientRef IOHIDEventSystemClientCreateWithType(
    CFAllocatorRef _Nullable allocator,
    IOHIDEventSystemClientType type,
    void* _Nullable data);

CF_EXPORT _Nullable
IOHIDEventSystemClientRef IOHIDEventSystemClientCreate(
    CFAllocatorRef _Nullable allocator);

CF_EXPORT _Nullable
CFTypeRef IOHIDServiceClientCopyProperty(
    IOHIDServiceClientRef _Nonnull serviceClient,
    CFStringRef _Nonnull key);

CF_EXPORT _Nullable
IOHIDServiceClientRef IOHIDEventSystemClientCopyServiceForRegistryID(
    IOHIDEventSystemClientRef _Nonnull client,
    CFStringRef _Nonnull entryID);

/* SPI used by IOHIDEventSystemMonitor and the IOHIDFamily unit tests
 * (signatures from those in-tree callers). Implemented in
 * IOHIDEventSystemClient.c over the hidd Mach service. */
typedef void (^IOHIDEventBlock)(void *target, void *refcon, void *_Nullable sender, IOHIDEventRef _Nonnull event);
typedef Boolean (^IOHIDEventFilterBlock)(void *target, void *refcon, void *_Nullable sender, IOHIDEventRef _Nonnull event);
typedef void (*IOHIDEventSystemClientEventCallback)(void *_Nullable target, void *_Nullable refcon, void *_Nullable sender, IOHIDEventRef _Nonnull event);
typedef Boolean (*IOHIDEventSystemClientEventFilterCallback)(void *_Nullable target, void *_Nullable refcon, void *_Nullable sender, IOHIDEventRef _Nonnull event);
typedef void (*IOHIDEventSystemClientResetCallback)(void *_Nullable target, void *_Nullable refcon, IOHIDEventSystemClientRef _Nonnull client);
typedef void (*IOHIDEventSystemClientDeviceMatchingCallback)(void *_Nullable target, void *_Nullable refcon, IOHIDServiceClientRef _Nonnull service);
typedef void (^IOHIDServiceClientBlock)(void *_Nullable target, void *_Nullable refcon, IOHIDServiceClientRef _Nonnull service);

CF_EXPORT void IOHIDEventSystemClientRegisterEventCallback(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventSystemClientEventCallback _Nullable callback, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientUnregisterEventCallback(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventSystemClientEventCallback _Nullable callback, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientRegisterEventBlock(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventBlock _Nullable block, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientUnregisterEventBlock(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventBlock _Nullable block, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientRegisterEventFilterCallback(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventSystemClientEventFilterCallback _Nullable callback, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientUnregisterEventFilterCallback(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventSystemClientEventFilterCallback _Nullable callback, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientRegisterEventFilterBlock(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventFilterBlock _Nullable block, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientRegisterResetCallback(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventSystemClientResetCallback _Nullable callback, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientRegisterDeviceMatchingCallback(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventSystemClientDeviceMatchingCallback _Nullable callback, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientRegisterDeviceMatchingBlock(IOHIDEventSystemClientRef _Nonnull client, IOHIDServiceClientBlock _Nullable block, void *_Nullable target, void *_Nullable refcon);
CF_EXPORT void IOHIDEventSystemClientScheduleWithRunLoop(IOHIDEventSystemClientRef _Nonnull client, CFRunLoopRef _Nonnull runLoop, CFStringRef _Nonnull mode);
CF_EXPORT void IOHIDEventSystemClientUnscheduleWithRunLoop(IOHIDEventSystemClientRef _Nonnull client, CFRunLoopRef _Nonnull runLoop, CFStringRef _Nonnull mode);
CF_EXPORT void IOHIDEventSystemClientScheduleWithDispatchQueue(IOHIDEventSystemClientRef _Nonnull client, dispatch_queue_t _Nonnull queue);
CF_EXPORT void IOHIDEventSystemClientUnscheduleFromDispatchQueue(IOHIDEventSystemClientRef _Nonnull client, dispatch_queue_t _Nonnull queue);
CF_EXPORT void IOHIDEventSystemClientSetMatching(IOHIDEventSystemClientRef _Nonnull client, CFDictionaryRef _Nullable matching);
CF_EXPORT void IOHIDEventSystemClientSetMatchingMultiple(IOHIDEventSystemClientRef _Nonnull client, CFArrayRef _Nullable matching);
CF_EXPORT Boolean IOHIDEventSystemClientDispatchEvent(IOHIDEventSystemClientRef _Nonnull client, IOHIDEventRef _Nonnull event);
CF_EXPORT CFTypeID IOHIDEventSystemClientGetTypeID(void);

__END_DECLS

#endif // _IOHIDEventSystemClientPrivate_h
