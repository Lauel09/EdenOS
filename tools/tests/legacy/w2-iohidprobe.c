/* W2 gate probe: IOHIDEventSystemClient receives keyboard + pointer events.
 * Prints W2IOHID-* markers on stdout (guest serial). Exit 0 iff both a
 * keyboard event (page 7) and a pointer event were received. */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/hid/IOHIDEventTypes.h>
#include <stdio.h>
#include <string.h>
#include <IOKit/hid/IOHIDEventSystemClient.h>
#include "IOHIDEventSystemClientPrivate.h"

extern IOHIDEventType IOHIDEventGetType(IOHIDEventRef event);
extern uint64_t IOHIDEventGetTimeStamp(IOHIDEventRef event);
extern uint64_t IOHIDEventGetSenderID(IOHIDEventRef event);
extern CFIndex IOHIDEventGetIntegerValue(IOHIDEventRef event, IOHIDEventField key);
extern double IOHIDEventGetDoubleValue(IOHIDEventRef event, IOHIDEventField key);

static int gKbd = 0, gPtr = 0;

static void eventCallback(void *target, void *refcon, void *sender, IOHIDEventRef event)
{
    (void)target; (void)refcon; (void)sender;
    IOHIDEventType type = IOHIDEventGetType(event);
    uint64_t ts = IOHIDEventGetTimeStamp(event);
    uint64_t senderID = IOHIDEventGetSenderID(event);
    if (type == kIOHIDEventTypeKeyboard) {
        CFIndex page = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsagePage);
        CFIndex usage = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardUsage);
        CFIndex down = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldKeyboardDown);
        printf("W2IOHID-EVENT type=keyboard ts=%llu sender=%llu page=%lld usage=%lld down=%lld\n",
            (unsigned long long)ts, (unsigned long long)senderID,
            (long long)page, (long long)usage, (long long)down);
        fflush(stdout);
        if (page == 0x07 && usage != 0 && down) gKbd = 1;
    } else if (type == kIOHIDEventTypePointer) {
        double x = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerX);
        double y = IOHIDEventGetDoubleValue(event, kIOHIDEventFieldPointerY);
        CFIndex buttons = IOHIDEventGetIntegerValue(event, kIOHIDEventFieldPointerButtonMask);
        printf("W2IOHID-EVENT type=pointer ts=%llu sender=%llu x=%.1f y=%.1f buttons=%lld\n",
            (unsigned long long)ts, (unsigned long long)senderID, x, y, (long long)buttons);
        fflush(stdout);
        gPtr = 1;
    } else {
        printf("W2IOHID-EVENT type=%u ts=%llu sender=%llu\n",
            type, (unsigned long long)ts, (unsigned long long)senderID);
        fflush(stdout);
    }
}

int main(int argc, char *argv[])
{
    (void)argc; (void)argv;
    setvbuf(stdout, NULL, _IOLBF, 0);

    IOHIDEventSystemClientRef client =
        IOHIDEventSystemClientCreateWithType(kCFAllocatorDefault, kIOHIDEventSystemClientTypePassive, NULL);
    if (!client) {
        printf("W2IOHID-FAIL create client NULL\n");
        return 1;
    }
    printf("W2IOHID-CLIENT created typeid=%u\n", (unsigned)IOHIDEventSystemClientGetTypeID());
    fflush(stdout);

    CFArrayRef services = IOHIDEventSystemClientCopyServices(client);
    CFIndex count = services ? CFArrayGetCount(services) : 0;
    printf("W2IOHID-SERVICES count=%lld\n", (long long)count);
    CFIndex i;
    for (i = 0; services && i < count; i++) {
        IOHIDServiceClientRef svc = (IOHIDServiceClientRef)CFArrayGetValueAtIndex(services, i);
        CFTypeRef page = IOHIDServiceClientCopyProperty(svc, CFSTR("DeviceUsagePage"));
        CFTypeRef usage = IOHIDServiceClientCopyProperty(svc, CFSTR("DeviceUsage"));
        CFTypeRef product = IOHIDServiceClientCopyProperty(svc, CFSTR("Product"));
        int p = -1, u = -1;
        char prod[128] = "";
        if (page) { CFNumberGetValue(page, kCFNumberIntType, &p); CFRelease(page); }
        if (usage) { CFNumberGetValue(usage, kCFNumberIntType, &u); CFRelease(usage); }
        if (product) { CFStringGetCString(product, prod, sizeof(prod), kCFStringEncodingUTF8); CFRelease(product); }
        printf("W2IOHID-SERVICE page=%d usage=%d product=%s\n", p, u, prod);
    }
    fflush(stdout);
    if (services) CFRelease(services);

    IOHIDEventSystemClientRegisterEventCallback(client, eventCallback, NULL, NULL);
    IOHIDEventSystemClientScheduleWithRunLoop(client, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
    printf("W2IOHID-READY services=%lld\n", (long long)count);
    fflush(stdout);

    CFTimeInterval deadline = CFAbsoluteTimeGetCurrent() + 60.0;
    while (CFAbsoluteTimeGetCurrent() < deadline) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 1.0, true);
        if (gKbd && gPtr) break;
    }
    IOHIDEventSystemClientUnscheduleWithRunLoop(client, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);

    if (gKbd && gPtr) {
        printf("W2IOHID-PASS keyboard=1 pointer=1\n");
        fflush(stdout);
        return 0;
    }
    printf("W2IOHID-FAIL keyboard=%d pointer=%d services=%lld\n", gKbd, gPtr, (long long)count);
    fflush(stdout);
    return 1;
}
