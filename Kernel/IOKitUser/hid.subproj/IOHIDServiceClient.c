/*
 * eden W2: minimal IOHIDServiceClient objects served by the hidd client
 * library. Properties mirror what hidd reports for each IOHIDEventService
 * (usage pair, product). SetProperty stores client-local values.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <CoreFoundation/CFRuntime.h>
#include <IOKit/hidsystem/IOHIDServiceClient.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include "IOHIDEvent.h"
#include <pthread.h>
#include <string.h>
#include <stdio.h>

struct __IOHIDServiceClient {
    CFRuntimeBase base;
    uint64_t registryID;
    uint32_t usagePage;
    uint32_t usage;
    uint32_t vendorID;
    uint32_t productID;
    CFStringRef product;
    CFMutableDictionaryRef props;
};

extern IOHIDServiceClientRef _W2ServiceClientCreate(CFAllocatorRef allocator,
    uint64_t registryID, uint32_t usagePage, uint32_t usage,
    uint32_t vendorID, uint32_t productID, const char *product);

static void __svcRelease(CFTypeRef object)
{
    struct __IOHIDServiceClient *s = (struct __IOHIDServiceClient *)object;
    if (s->product) CFRelease(s->product);
    if (s->props) CFRelease(s->props);
}

static const CFRuntimeClass __svcClass = {
    0, "IOHIDServiceClient", NULL, NULL, __svcRelease, NULL, NULL, NULL, NULL, NULL, NULL
};
static CFTypeID __svcTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t __svcInit = PTHREAD_ONCE_INIT;
static void __svcRegister(void) { __svcTypeID = _CFRuntimeRegisterClass(&__svcClass); }

static CFTypeID __W2SvcGetTypeID(void)
{
    pthread_once(&__svcInit, __svcRegister);
    return __svcTypeID;
}

IOHIDServiceClientRef _W2ServiceClientCreate(CFAllocatorRef allocator,
    uint64_t registryID, uint32_t usagePage, uint32_t usage,
    uint32_t vendorID, uint32_t productID, const char *product)
{
    struct __IOHIDServiceClient *s = (struct __IOHIDServiceClient *)_CFRuntimeCreateInstance(
        allocator, __W2SvcGetTypeID(),
        sizeof(struct __IOHIDServiceClient) - sizeof(CFRuntimeBase), NULL);
    if (!s) return NULL;
    s->registryID = registryID;
    s->usagePage = usagePage;
    s->usage = usage;
    s->vendorID = vendorID;
    s->productID = productID;
    s->product = product ? CFStringCreateWithCString(allocator, product, kCFStringEncodingUTF8) : NULL;
    s->props = CFDictionaryCreateMutable(allocator, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    return (IOHIDServiceClientRef)s;
}

Boolean IOHIDServiceClientSetProperty(IOHIDServiceClientRef service, CFStringRef key, CFTypeRef property)
{
    struct __IOHIDServiceClient *s = (struct __IOHIDServiceClient *)service;
    if (!s || !key || !property) return false;
    if (!s->props)
        s->props = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(s->props, key, property);
    return true;
}

CFTypeRef IOHIDServiceClientCopyProperty(IOHIDServiceClientRef service, CFStringRef key)
{
    struct __IOHIDServiceClient *s = (struct __IOHIDServiceClient *)service;
    if (!s || !key) return NULL;
    if (s->props) {
        CFTypeRef v = CFDictionaryGetValue(s->props, key);
        if (v) { CFRetain(v); return v; }
    }
    char buf[64];
    if (CFStringGetCString(key, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        if (!strcmp(buf, "DeviceUsagePage") || !strcmp(buf, "PrimaryUsagePage")) {
            uint32_t v = s->usagePage;
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &v);
        }
        if (!strcmp(buf, "DeviceUsage") || !strcmp(buf, "PrimaryUsage")) {
            uint32_t v = s->usage;
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &v);
        }
        if (!strcmp(buf, "Product")) {
            if (s->product) { CFRetain(s->product); return s->product; }
            return CFStringCreateWithCString(kCFAllocatorDefault, "", kCFStringEncodingUTF8);
        }
        if (!strcmp(buf, "VendorID")) {
            uint32_t v = s->vendorID;
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &v);
        }
        if (!strcmp(buf, "ProductID")) {
            uint32_t v = s->productID;
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt32Type, &v);
        }
        if (!strcmp(buf, "RegistryID")) {
            uint64_t v = s->registryID;
            return CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &v);
        }
        if (!strcmp(buf, "Transport")) {
            return CFStringCreateWithCString(kCFAllocatorDefault, "VirtIO", kCFStringEncodingUTF8);
        }
    }
    return NULL;
}

boolean_t IOHIDServiceClientConformsTo(IOHIDServiceClientRef service, uint32_t usagePage, uint32_t usage)
{
    struct __IOHIDServiceClient *s = (struct __IOHIDServiceClient *)service;
    if (!s) return false;
    return s->usagePage == usagePage && s->usage == usage;
}

CFStringRef IOHIDServiceClientCopyDescription(IOHIDServiceClientRef service)
{
    struct __IOHIDServiceClient *s = (struct __IOHIDServiceClient *)service;
    if (!s) return CFStringCreateWithCString(kCFAllocatorDefault, "<IOHIDServiceClient NULL>", kCFStringEncodingUTF8);
    return CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
        CFSTR("<IOHIDServiceClient page=%u usage=%u product=%@>"),
        s->usagePage, s->usage, s->product ? s->product : CFSTR(""));
}

IOHIDEventRef IOHIDServiceClientCopyEvent(IOHIDServiceClientRef service,
    IOHIDEventType type, IOHIDEventRef matching, IOOptionBits options)
{
    (void)type;
    (void)matching;
    (void)options;
    if (!service)
        return NULL;
    return NULL;
}

void _IOHIDServiceClientReleasePrivate(IOHIDServiceClientRef service)
{
    if (!service) return;
    __svcRelease(service);
    struct __IOHIDServiceClient *s = (struct __IOHIDServiceClient *)service;
    s->product = NULL;
    s->props = NULL;
}
