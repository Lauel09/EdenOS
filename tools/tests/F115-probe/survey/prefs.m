// SPDX-License-Identifier: MPL-2.0
// CF-only survey: CFPreferences domain/key semantics.
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static void showStr(const char *tag, CFStringRef s) {
    if (!s) { printf("%s NULL\n", tag); return; }
    char b[256] = {0};
    Boolean ok = CFStringGetCString(s, b, sizeof(b), kCFStringEncodingUTF8);
    printf("%s ok=%d [%s]\n", tag, ok, ok ? b : "?");
}
static void showVal(const char *tag, CFPropertyListRef v) {
    if (!v) { printf("%s NULL\n", tag); return; }
    printf("%s type=%lu", tag, (unsigned long)CFGetTypeID(v));
    if (CFGetTypeID(v) == CFStringGetTypeID()) {
        char b[256] = {0};
        CFStringGetCString(v, b, sizeof(b), kCFStringEncodingUTF8);
        printf(" [%s]", b);
    } else if (CFGetTypeID(v) == CFNumberGetTypeID()) {
        long n = 0; CFNumberGetValue(v, kCFNumberLongType, &n); printf(" %ld", n);
    } else if (CFGetTypeID(v) == CFArrayGetTypeID()) {
        printf(" count=%ld", (long)CFArrayGetCount(v));
    } else if (CFGetTypeID(v) == CFDictionaryGetTypeID()) {
        printf(" count=%ld", (long)CFDictionaryGetCount(v));
    } else if (CFGetTypeID(v) == CFBooleanGetTypeID()) {
        printf(" %d", CFBooleanGetValue(v) ? 1 : 0);
    }
    printf("\n");
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    CFStringRef app = CFSTR("com.eden.f115.survey");
    CFStringRef key1 = CFSTR("k1"), key2 = CFSTR("k2"), key3 = CFSTR("k3");
    CFStringRef v1 = CFSTR("value1");
    int iv = 42;
    CFNumberRef v2 = CFNumberCreate(NULL, kCFNumberIntType, &iv);

    /* clean slate */
    CFPreferencesSetAppValue(key1, NULL, app);
    CFPreferencesSetAppValue(key2, NULL, app);
    CFPreferencesSetAppValue(key3, NULL, app);
    printf("sync.clean=%d\n", (int)CFPreferencesAppSynchronize(app));

    CFPreferencesSetAppValue(key1, v1, app);
    CFPreferencesSetAppValue(key2, v2, app);
    showVal("get.k1", CFPreferencesCopyAppValue(key1, app));
    showVal("get.missing", CFPreferencesCopyAppValue(key3, app));
    printf("sync.set=%d\n", (int)CFPreferencesAppSynchronize(app));
    showVal("get.k2", CFPreferencesCopyAppValue(key2, app));

    CFArrayRef keys = CFPreferencesCopyKeyList(app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("keylist=%ld\n", keys ? (long)CFArrayGetCount(keys) : -1);
    if (keys) CFRelease(keys);
    CFDictionaryRef dict = CFPreferencesCopyMultiple(NULL, app, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("multi=%ld\n", dict ? (long)CFDictionaryGetCount(dict) : -1);
    if (dict) CFRelease(dict);

    Boolean exists = CFPreferencesGetAppBooleanValue(CFSTR("nobool"), app, NULL);
    Boolean ok = false;
    Boolean b = CFPreferencesGetAppBooleanValue(CFSTR("nobool"), app, &ok);
    printf("bool.missing val=%d ok=%d exists=%d\n", b, ok, exists);
    long n = CFPreferencesGetAppIntegerValue(CFSTR("k2"), app, &ok);
    printf("int.k2=%ld ok=%d\n", n, ok);

    CFPreferencesSetAppValue(key1, NULL, app);
    printf("sync.remove=%d\n", (int)CFPreferencesAppSynchronize(app));
    showVal("get.k1.afterremove", CFPreferencesCopyAppValue(key1, app));
    CFPreferencesSetAppValue(key2, NULL, app);
    CFPreferencesAppSynchronize(app);

    CFStringRef anyApp = CFSTR("com.eden.f115.any");
    CFPreferencesSetValue(CFSTR("global"), CFSTR("gv"), anyApp, kCFPreferencesAnyUser, kCFPreferencesAnyHost);
    printf("sync.any=%d\n", (int)CFPreferencesSynchronize(anyApp, kCFPreferencesAnyUser, kCFPreferencesAnyHost));
    showVal("get.any", CFPreferencesCopyValue(CFSTR("global"), anyApp, kCFPreferencesAnyUser, kCFPreferencesAnyHost));
    CFArrayRef appList = CFPreferencesCopyApplicationList(kCFPreferencesCurrentUser, kCFPreferencesAnyHost);
    printf("applist=%ld\n", appList ? (long)CFArrayGetCount(appList) : -1);
    if (appList) CFRelease(appList);
    CFPreferencesSetValue(CFSTR("global"), NULL, anyApp, kCFPreferencesAnyUser, kCFPreferencesAnyHost);
    CFPreferencesSynchronize(anyApp, kCFPreferencesAnyUser, kCFPreferencesAnyHost);

    CFStringRef curApp = CFPreferencesCopyAppValue(CFSTR("x"), CFSTR("nonexistent.domain.f115"));
    printf("nonexist=%d\n", curApp != NULL);
    if (curApp) CFRelease(curApp);
    CFRelease(v2);
    return 0;
}
