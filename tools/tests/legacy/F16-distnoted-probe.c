// SPDX-License-Identifier: BSD-2-Clause
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const char *notif_name = "com.eden.f16probe.Notification";
static volatile int g_observed = 0;

static void utf8(CFStringRef s, char *buf, size_t sz) {
    buf[0] = 0;
    if (s && CFGetTypeID(s) == CFStringGetTypeID())
        CFStringGetCString(s, buf, (CFIndex)sz, kCFStringEncodingUTF8);
}

static void on_notif(CFNotificationCenterRef center, void *observer,
                     CFStringRef name, const void *object, CFDictionaryRef userInfo) {
    (void)center; (void)observer;
    char nbuf[256], obuf[256];
    utf8(name, nbuf, sizeof(nbuf));
    if (object && CFGetTypeID((CFTypeRef)object) == CFStringGetTypeID())
        utf8((CFStringRef)object, obuf, sizeof(obuf));
    else if (object)
        snprintf(obuf, sizeof(obuf), "<type %lu>", (unsigned long)CFGetTypeID((CFTypeRef)object));
    else
        snprintf(obuf, sizeof(obuf), "NULL");
    const char *ui = "NULL";
    char uibuf[256];
    if (userInfo) {
        CFTypeRef v = CFDictionaryGetValue(userInfo, CFSTR("F16ProbeUserInfoKey"));
        if (v && CFGetTypeID(v) == CFStringGetTypeID()) {
            utf8((CFStringRef)v, uibuf, sizeof(uibuf));
            ui = uibuf;
        } else ui = "<other>";
    }
    printf("OBSERVED name=%s object=%s userinfo=%s\n", nbuf, obuf, ui);
    fflush(stdout);
    g_observed = 1;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "observe") == 0) {
        printf("STEP observe-begin\n"); fflush(stdout);
        CFNotificationCenterRef c = CFNotificationCenterGetDistributedCenter();
        CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, notif_name, kCFStringEncodingUTF8);
        CFNotificationCenterAddObserver(c, NULL, on_notif, name, NULL,
                                        CFNotificationSuspensionBehaviorDeliverImmediately);
        printf("STEP observe-registered\n"); fflush(stdout);
        double deadline = CFAbsoluteTimeGetCurrent() + 6.0;
        while (!g_observed && CFAbsoluteTimeGetCurrent() < deadline) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.5, true);
        }
        printf("OBSERVE-DONE observed=%d\n", g_observed ? 1 : 0);
        return g_observed ? 0 : 3;
    } else if (argc > 1 && strcmp(argv[1], "post") == 0) {
        printf("STEP post-begin\n"); fflush(stdout);
        CFNotificationCenterRef c = CFNotificationCenterGetDistributedCenter();
        CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, notif_name, kCFStringEncodingUTF8);
        CFStringRef obj = CFSTR("com.eden.f16poster");
        CFStringRef ukey = CFSTR("F16ProbeUserInfoKey");
        CFStringRef uval = CFSTR("f16-payload");
        CFDictionaryRef ui = CFDictionaryCreate(kCFAllocatorDefault,
            (const void *[]){ukey}, (const void *[]){uval}, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFNotificationCenterPostNotificationWithOptions(c, name, obj, ui,
            kCFNotificationDeliverImmediately);
        if (ui) CFRelease(ui);
        printf("POSTED\n");
        fflush(stdout);
        double deadline = CFAbsoluteTimeGetCurrent() + 1.0;
        while (CFAbsoluteTimeGetCurrent() < deadline)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, true);
        return 0;
    }
    fprintf(stderr, "usage: %s observe|post\n", argv[0]);
    return 2;
}
