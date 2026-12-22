// SPDX-License-Identifier: MPL-2.0
// CF-only survey: CFNotificationCenter (local + distributed) and CFPreferences.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>

static int localCounts[4];
static char localLast[128];
static long localInfo;
static int distCount;

static void localCB(CFNotificationCenterRef c, void *observer, CFNotificationName name,
                    const void *object, CFDictionaryRef userInfo) {
    int i = (int)(intptr_t)observer;
    localCounts[i]++;
    localLast[0] = 0;
    if (name) CFStringGetCString(name, localLast, sizeof(localLast), kCFStringEncodingUTF8);
    localInfo = userInfo ? (long)CFDictionaryGetCount(userInfo) : -1;
}
static void distCB(CFNotificationCenterRef c, void *observer, CFNotificationName name,
                   const void *object, CFDictionaryRef userInfo) { distCount++; }

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    CFNotificationCenterRef local = CFNotificationCenterGetLocalCenter();
    printf("local nonnull=%d same=%d\n", local != NULL, local == CFNotificationCenterGetLocalCenter());
    CFStringRef n1 = CFSTR("f115.n1"), n2 = CFSTR("f115.n2"), obj = CFSTR("obj");
    CFStringRef key = CFSTR("k"), val = CFSTR("v");
    CFDictionaryRef info = CFDictionaryCreate(NULL, (const void **)&key, (const void **)&val, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNotificationCenterAddObserver(local, (void *)1, localCB, n1, obj, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(local, (void *)2, localCB, n1, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterAddObserver(local, (void *)3, localCB, NULL, NULL, CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(local, n1, obj, info, true);
    printf("post1 c1=%d c2=%d c3=%d last=%s info=%ld\n", localCounts[1], localCounts[2], localCounts[3], localLast, localInfo);
    CFNotificationCenterPostNotification(local, n1, NULL, NULL, true);
    printf("post2 c1=%d c2=%d c3=%d info=%ld\n", localCounts[1], localCounts[2], localCounts[3], localInfo);
    CFNotificationCenterPostNotification(local, n2, obj, NULL, true);
    printf("post3 c1=%d c2=%d c3=%d\n", localCounts[1], localCounts[2], localCounts[3]);
    CFNotificationCenterRemoveObserver(local, (void *)2, n1, NULL);
    CFNotificationCenterPostNotification(local, n1, NULL, NULL, true);
    printf("post4 c1=%d c2=%d c3=%d\n", localCounts[1], localCounts[2], localCounts[3]);
    CFNotificationCenterRemoveEveryObserver(local, (void *)3);
    CFNotificationCenterPostNotification(local, n1, NULL, NULL, true);
    printf("post5 c1=%d c3=%d\n", localCounts[1], localCounts[3]);
    CFNotificationCenterRemoveEveryObserver(local, (void *)1);

    CFNotificationCenterRef dist = CFNotificationCenterGetDistributedCenter();
    printf("dist nonnull=%d distinct=%d\n", dist != NULL, dist != local);
    CFNotificationCenterAddObserver(dist, (void *)0, distCB, CFSTR("f115.dist"), NULL,
        CFNotificationSuspensionBehaviorDeliverImmediately);
    CFNotificationCenterPostNotification(dist, CFSTR("f115.dist"), NULL, NULL, true);
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.3, false);
    printf("dist delivered=%d\n", distCount);
    CFNotificationCenterRemoveEveryObserver(dist, (void *)0);

    CFStringRef app = CFSTR("com.eden.F115survey");
    CFStringRef pv = CFSTR("pv"); CFStringRef pn = CFSTR("pn");
    int pi = 7; CFNumberRef pnum = CFNumberCreate(NULL, kCFNumberIntType, &pi);
    CFPreferencesSetAppValue(pv, CFSTR("val"), app);
    CFPreferencesSetAppValue(pn, pnum, app);
    Boolean sync = CFPreferencesAppSynchronize(app);
    printf("prefs sync=%d\n", sync);
    CFStringRef rv = (CFStringRef)CFPreferencesCopyAppValue(pv, app);
    CFNumberRef rn = (CFNumberRef)CFPreferencesCopyAppValue(pn, app);
    int rint = 0; if (rn) CFNumberGetValue(rn, kCFNumberIntType, &rint);
    char vb[32] = "(null)";
    if (rv) CFStringGetCString(rv, vb, sizeof(vb), kCFStringEncodingUTF8);
    printf("prefs get str=%s int=%d\n", vb, rint);
    printf("prefs bool=%d int=%ld missingBool=%d missingInt=%ld\n",
        (int)CFPreferencesGetAppBooleanValue(CFSTR("pv"), app, NULL),
        (long)CFPreferencesGetAppIntegerValue(pn, app, NULL),
        (int)CFPreferencesGetAppBooleanValue(CFSTR("nope"), app, NULL),
        (long)CFPreferencesGetAppIntegerValue(CFSTR("nope"), app, NULL));
    CFArrayRef keys = CFPreferencesCopyKeyList(app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("prefs keys count=%ld\n", keys ? (long)CFArrayGetCount(keys) : -1L);
    if (keys) CFRelease(keys);
    CFArrayRef nk = CFArrayCreate(NULL, (const void **)&pv, 1, &kCFTypeArrayCallBacks);
    CFDictionaryRef multi = CFPreferencesCopyMultiple(nk, app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("prefs multi count=%ld\n", multi ? (long)CFDictionaryGetCount(multi) : -1L);
    if (multi) CFRelease(multi);
    CFPreferencesSetAppValue(pv, NULL, app);
    CFPreferencesSetAppValue(pn, NULL, app);
    CFPreferencesAppSynchronize(app);
    CFStringRef gone = (CFStringRef)CFPreferencesCopyAppValue(pv, app);
    printf("prefs afterRemove=%d\n", gone == NULL);
    if (gone) CFRelease(gone);
    if (rv) CFRelease(rv);
    if (rn) CFRelease(rn);
    if (pnum) CFRelease(pnum);
    if (nk) CFRelease(nk);
    printf("home=%s\n", getenv("HOME") ? "set" : "unset");
    return 0;
}
