#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>

static int counts[8];
static char last_name[128];
static char last_object[128];
static long last_info;

static void cb(CFNotificationCenterRef center, void *observer, CFNotificationName name,
    const void *object, CFDictionaryRef userInfo) {
    int i = (int)(intptr_t)observer;
    counts[i]++;
    last_name[0] = 0;
    last_object[0] = 0;
    if (name) CFStringGetCString(name, last_name, sizeof(last_name), kCFStringEncodingUTF8);
    if (object) CFStringGetCString((CFStringRef)object, last_object, sizeof(last_object), kCFStringEncodingUTF8);
    last_info = userInfo ? (long)CFDictionaryGetCount(userInfo) : -1;
}

static void report(const char *tag, int i) {
    printf("%s c%d=%d name=%s object=%s info=%ld\n", tag, i, counts[i],
        last_name[0] ? last_name : "-", last_object[0] ? last_object : "-", last_info);
}

static void spin(void) {
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false);
}

int main(void) {
    @autoreleasepool {
        CFNotificationCenterRef local = CFNotificationCenterGetLocalCenter();
        printf("local nonnull=%d same=%d\n", local != NULL, local == CFNotificationCenterGetLocalCenter());
        CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
        printf("dist nonnull=%d same=%d distinct=%d\n", dist != NULL,
            dist == CFNotificationCenterGetDistributedCenter(), dist != local);

        CFStringRef n1 = CFStringCreateWithCString(NULL, "diffcf.n1", kCFStringEncodingUTF8);
        CFStringRef n2 = CFStringCreateWithCString(NULL, "diffcf.n2", kCFStringEncodingUTF8);
        CFStringRef obj = CFStringCreateWithCString(NULL, "obj", kCFStringEncodingUTF8);
        CFDictionaryRef info = CFDictionaryCreate(NULL, (const void **)&n1, (const void **)&obj, 1,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

        CFNotificationCenterAddObserver(local, (void *)1, cb, n1, NULL, CFNotificationSuspensionBehaviorCoalesce);
        CFNotificationCenterAddObserver(local, (void *)2, cb, NULL, obj, CFNotificationSuspensionBehaviorDrop);

        CFNotificationCenterPostNotification(local, n1, NULL, NULL, true);
        report("post n1/-", 1); report("post n1/-", 2);
        CFNotificationCenterPostNotification(local, n1, obj, info, true);
        report("post n1/obj", 1); report("post n1/obj", 2);
        CFNotificationCenterPostNotification(local, n2, obj, NULL, true);
        report("post n2/obj", 1); report("post n2/obj", 2);
        CFNotificationCenterPostNotification(local, n2, NULL, NULL, true);
        report("post n2/-", 1); report("post n2/-", 2);

        CFNotificationCenterRemoveObserver(local, (void *)1, n1, NULL);
        CFNotificationCenterPostNotification(local, n1, NULL, NULL, true);
        report("removed1", 1);
        CFNotificationCenterPostNotification(local, n1, obj, NULL, true);
        report("removed1 n1/obj", 2);

        CFNotificationCenterRemoveEveryObserver(local, (void *)2);
        CFNotificationCenterPostNotification(local, n2, obj, NULL, true);
        report("removed2", 2);

        CFNotificationCenterAddObserver(local, (void *)3, cb, n1, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
        CFNotificationCenterPostNotification(local, n1, NULL, NULL, false);
        report("delayed before", 3);
        spin();
        report("delayed after", 3);
        CFNotificationCenterPostNotificationWithOptions(local, n1, NULL, NULL, kCFNotificationDeliverImmediately);
        report("options", 3);
        CFNotificationCenterRemoveEveryObserver(local, (void *)3);

        if (dist) {
            CFNotificationCenterAddObserver(dist, (void *)4, cb, n1, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
            CFNotificationCenterPostNotification(dist, n1, NULL, NULL, true);
            spin();
            report("dist post", 4);
            CFNotificationCenterRemoveEveryObserver(dist, (void *)4);
        }

        CFRelease(info);
        CFRelease(obj);
        CFRelease(n2);
        CFRelease(n1);
    }
    return 0;
}
