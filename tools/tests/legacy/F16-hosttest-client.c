// SPDX-License-Identifier: MPL-2.0
// Host-side differential driver for the F16 distributed-notification client.
// observe|post against the service named by -DF16_DN_SERVICE (host test).

#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>

extern void F16CFDistAddObserver(CFNotificationCenterRef center, const void *observer,
                                 CFNotificationCallback callback, CFStringRef name,
                                 const void *object, CFIndex suspensionBehavior);
extern void F16CFDistPost(CFStringRef name, const void *object, CFDictionaryRef userInfo,
                          CFOptionFlags options);

static const char *notif_name = "com.eden.f16hosttest.Notification";
static volatile int g_observed = 0;

static void utf8(CFStringRef s, char *buf, size_t sz) {
    buf[0] = 0;
    if (s && CFGetTypeID(s) == CFStringGetTypeID())
        CFStringGetCString(s, buf, (CFIndex)sz, kCFStringEncodingUTF8);
}

static void on_notif(CFNotificationCenterRef center, void *observer, CFStringRef name,
                     const void *object, CFDictionaryRef userInfo) {
    (void)center; (void)observer; (void)object;
    char nbuf[256];
    utf8(name, nbuf, sizeof(nbuf));
    const char *ui = "NULL";
    char uibuf[256];
    if (userInfo) {
        CFTypeRef v = CFDictionaryGetValue(userInfo, CFSTR("F16ProbeUserInfoKey"));
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
            utf8((CFStringRef)v, uibuf, sizeof(uibuf));
            ui = uibuf;
        } else ui = "<other>";
    }
    printf("HOST-OBSERVED name=%s userinfo=%s\n", nbuf, ui);
    fflush(stdout);
    g_observed = 1;
}

int main(int argc, char **argv) {
    CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, notif_name,
                                                kCFStringEncodingUTF8);
    if (argc > 1 && strcmp(argv[1], "observe") == 0) {
        F16CFDistAddObserver(NULL, (const void *)0x1, on_notif, name, NULL, 4);
        printf("HOST-STEP registered\n");
        fflush(stdout);
        double deadline = CFAbsoluteTimeGetCurrent() + 6.0;
        while (!g_observed && CFAbsoluteTimeGetCurrent() < deadline)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.5, true);
        printf("HOST-OBSERVE-DONE observed=%d\n", g_observed ? 1 : 0);
        return g_observed ? 0 : 3;
    } else if (argc > 1 && strcmp(argv[1], "post") == 0) {
        CFStringRef ukey = CFSTR("F16ProbeUserInfoKey");
        CFStringRef uval = CFSTR("f16-payload");
        CFDictionaryRef ui = CFDictionaryCreate(kCFAllocatorDefault, (const void *[]){ukey},
                                                (const void *[]){uval}, 1,
                                                &kCFTypeDictionaryKeyCallBacks,
                                                &kCFTypeDictionaryValueCallBacks);
        F16CFDistPost(name, CFSTR("com.eden.f16poster"), ui, kCFNotificationDeliverImmediately);
        if (ui) CFRelease(ui);
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.5, true);
        printf("HOST-POSTED\n");
        return 0;
    }
    fprintf(stderr, "usage: %s observe|post\n", argv[0]);
    return 2;
}
