/*
 * A8CFNotificationCenter.c -- CFNotificationCenter for ravynOS.
 *
 * Clean-room implementation from the public CFNotificationCenter.h
 * interface and host-observed behaviour (probe 29-cfnotificationcenter).
 * The local center delivers synchronously on the posting thread; an
 * observer matches when its name is NULL or equal and its object is NULL
 * or pointer-identical; callbacks run with the registry unlocked.
 *
 * The distributed center delegates to F16CFDistClient.c (distnoted XPC,
 * lane F16). The Darwin notify center is not implemented and says so.
 */

#include "CFInternal.h"
#include <CoreFoundation/CFNotificationCenter.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const void *observer;
    CFNotificationCallback callback;
    CFStringRef name;
    const void *object;
    CFNotificationSuspensionBehavior suspension;
} __CFNCObserver;

struct __CFNotificationCenter {
    CFRuntimeBase base;
    CFLock_t lock;
    __CFNCObserver *observers;
    CFIndex count;
    CFIndex capacity;
    Boolean darwin;
    Boolean distributed;
};

/* Lane F16: distributed center delegates to the distnoted XPC client. */
extern void F16CFDistAddObserver(CFNotificationCenterRef center, const void *observer,
    CFNotificationCallback callback, CFStringRef name, const void *object,
    CFIndex suspensionBehavior);
extern void F16CFDistRemoveObserver(const void *observer, CFStringRef name, const void *object);
extern void F16CFDistRemoveEveryObserver(const void *observer);
extern void F16CFDistPost(CFStringRef name, const void *object, CFDictionaryRef userInfo, CFOptionFlags options);

static CFTypeID __kCFNotificationCenterTypeID = _kCFRuntimeNotATypeID;

static void __CFNCDeallocate(CFTypeRef cf) {
    CFNotificationCenterRef center = (CFNotificationCenterRef)cf;
    for (CFIndex i = 0; i < center->count; i++) {
        if (center->observers[i].name) CFRelease(center->observers[i].name);
    }
    free(center->observers);
}

static const CFRuntimeClass __CFNotificationCenterClass = {
    0,
    "__CFNotificationCenter",
    NULL,
    NULL,
    __CFNCDeallocate,
    NULL,
    NULL,
    NULL,
    NULL,
};

CFTypeID CFNotificationCenterGetTypeID(void) {
    static dispatch_once_t initOnce;
    dispatch_once(&initOnce, ^{
        __kCFNotificationCenterTypeID = _CFRuntimeRegisterClass(&__CFNotificationCenterClass);
    });
    return __kCFNotificationCenterTypeID;
}

static CFNotificationCenterRef __CFNCCreate(Boolean darwin, Boolean distributed) {
    CFIndex size = sizeof(struct __CFNotificationCenter) - sizeof(CFRuntimeBase);
    CFNotificationCenterRef center = (CFNotificationCenterRef)_CFRuntimeCreateInstance(kCFAllocatorSystemDefault, CFNotificationCenterGetTypeID(), size, NULL);
    center->lock = CFLockInit;
    center->darwin = darwin;
    center->distributed = distributed;
    return center;
}

CFNotificationCenterRef CFNotificationCenterGetLocalCenter(void) {
    static CFNotificationCenterRef center = NULL;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ center = __CFNCCreate(false, false); });
    return center;
}

CFNotificationCenterRef CFNotificationCenterGetDistributedCenter(void) {
    static CFNotificationCenterRef center = NULL;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ center = __CFNCCreate(false, true); });
    return center;
}

CFNotificationCenterRef CFNotificationCenterGetDarwinNotifyCenter(void) {
    static CFNotificationCenterRef center = NULL;
    static dispatch_once_t once;
    dispatch_once(&once, ^{ center = __CFNCCreate(true, false); });
    return center;
}

static Boolean __CFNCMatches(__CFNCObserver *entry, CFStringRef name, const void *object) {
    if (entry->name && (!name || !CFEqual(entry->name, name))) return false;
    if (entry->object && entry->object != object) return false;
    return true;
}

void CFNotificationCenterAddObserver(CFNotificationCenterRef center, const void *observer,
    CFNotificationCallback callback, CFStringRef name, const void *object,
    CFNotificationSuspensionBehavior suspensionBehavior) {
    if (center->distributed) {
        F16CFDistAddObserver(center, observer, callback, name, object, suspensionBehavior);
        return;
    }
    if (center->darwin) {
        fprintf(stderr, "CFNotificationCenterAddObserver: Darwin notify center not implemented on ravynOS\n");
    }
    __CFLock(&center->lock);
    if (center->count == center->capacity) {
        CFIndex capacity = center->capacity ? center->capacity * 2 : 8;
        center->observers = realloc(center->observers, capacity * sizeof(__CFNCObserver));
        center->capacity = capacity;
    }
    __CFNCObserver *entry = &center->observers[center->count++];
    entry->observer = observer;
    entry->callback = callback;
    entry->name = name ? (CFStringRef)CFRetain(name) : NULL;
    entry->object = object;
    entry->suspension = suspensionBehavior;
    __CFUnlock(&center->lock);
}

void CFNotificationCenterRemoveObserver(CFNotificationCenterRef center, const void *observer,
    CFNotificationName name, const void *object) {
    if (center->distributed) { F16CFDistRemoveObserver(observer, name, object); return; }
    __CFLock(&center->lock);
    CFIndex out = 0;
    for (CFIndex i = 0; i < center->count; i++) {
        __CFNCObserver *entry = &center->observers[i];
        Boolean match = entry->observer == observer;
        if (match && name) match = entry->name && CFEqual(entry->name, name);
        if (match && object) match = entry->object == object;
        if (match) {
            if (entry->name) CFRelease(entry->name);
        } else if (out != i) {
            center->observers[out++] = *entry;
        } else {
            out++;
        }
    }
    center->count = out;
    __CFUnlock(&center->lock);
}

void CFNotificationCenterRemoveEveryObserver(CFNotificationCenterRef center, const void *observer) {
    if (center->distributed) { F16CFDistRemoveEveryObserver(observer); return; }
    __CFLock(&center->lock);
    CFIndex out = 0;
    for (CFIndex i = 0; i < center->count; i++) {
        __CFNCObserver *entry = &center->observers[i];
        if (entry->observer == observer) {
            if (entry->name) CFRelease(entry->name);
        } else if (out != i) {
            center->observers[out++] = *entry;
        } else {
            out++;
        }
    }
    center->count = out;
    __CFUnlock(&center->lock);
}

static void __CFNCPost(CFNotificationCenterRef center, CFStringRef name, const void *object,
    CFDictionaryRef userInfo) {
    if (center->darwin) {
        fprintf(stderr, "CFNotificationCenterPostNotification: Darwin notify center not implemented on ravynOS\n");
    }
    __CFNCObserver *snapshot = NULL;
    CFIndex count = 0;
    __CFLock(&center->lock);
    for (CFIndex i = 0; i < center->count; i++) {
        __CFNCObserver *entry = &center->observers[i];
        if (!__CFNCMatches(entry, name, object)) continue;
        snapshot = realloc(snapshot, (count + 1) * sizeof(__CFNCObserver));
        snapshot[count] = *entry;
        if (snapshot[count].name) CFRetain(snapshot[count].name);
        count++;
    }
    __CFUnlock(&center->lock);
    for (CFIndex i = 0; i < count; i++) {
        __CFNCObserver *entry = &snapshot[i];
        entry->callback(center, (void *)entry->observer, name, object, userInfo);
    }
    for (CFIndex i = 0; i < count; i++) {
        if (snapshot[i].name) CFRelease(snapshot[i].name);
    }
    free(snapshot);
}

void CFNotificationCenterPostNotification(CFNotificationCenterRef center, CFNotificationName name,
    const void *object, CFDictionaryRef userInfo, Boolean deliverImmediately) {
    if (center->distributed) {
        F16CFDistPost(name, object, userInfo, deliverImmediately ? kCFNotificationDeliverImmediately : 0);
        return;
    }
    __CFNCPost(center, name, object, userInfo);
}

void CFNotificationCenterPostNotificationWithOptions(CFNotificationCenterRef center, CFNotificationName name,
    const void *object, CFDictionaryRef userInfo, CFOptionFlags options) {
    if (center->distributed) {
        F16CFDistPost(name, object, userInfo, options);
        return;
    }
    __CFNCPost(center, name, object, userInfo);
}
