// SPDX-License-Identifier: BSD-2-Clause
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const char *app_id = "com.eden.f16probe";
static const char *skey = "F16ProbeStringKey";
static const char *nkey = "F16ProbeNumberKey";

static void print_value(const char *tag, CFPropertyListRef v) {
    if (!v) { printf("%s NULL\n", tag); return; }
    CFTypeID t = CFGetTypeID(v);
    if (t == CFStringGetTypeID()) {
        char buf[256];
        if (CFStringGetCString((CFStringRef)v, buf, sizeof(buf), kCFStringEncodingUTF8))
            printf("%s STR %s\n", tag, buf);
        else printf("%s STR-UNPRINTABLE\n", tag);
    } else if (t == CFNumberGetTypeID()) {
        long long n = 0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberSInt64Type, &n);
        printf("%s NUM %lld\n", tag, n);
    } else if (t == CFBooleanGetTypeID()) {
        printf("%s BOOL %d\n", tag, CFBooleanGetValue((CFBooleanRef)v) ? 1 : 0);
    } else {
        printf("%s TYPE %lu\n", tag, (unsigned long)t);
    }
}

static void show(const char *tag) {
    CFPropertyListRef v = CFPreferencesCopyAppValue(CFSTR("F16ProbeStringKey"), CFSTR("com.eden.f16probe"));
    print_value(tag, v);
    if (v) CFRelease(v);
    v = CFPreferencesCopyAppValue(CFSTR("F16ProbeNumberKey"), CFSTR("com.eden.f16probe"));
    print_value(tag, v);
    if (v) CFRelease(v);
}

int main(int argc, char **argv) {
    CFStringRef app = CFStringCreateWithCString(kCFAllocatorDefault, app_id, kCFStringEncodingUTF8);
    if (argc > 1 && strcmp(argv[1], "write") == 0) {
        printf("STEP set-begin\n"); fflush(stdout);
        CFPreferencesSetAppValue(CFSTR("F16ProbeStringKey"), CFSTR("f16-value-42"), app);
        CFNumberRef num = CFNumberCreate(kCFAllocatorDefault, kCFNumberSInt64Type, &(long long){42});
        CFPreferencesSetAppValue(CFSTR("F16ProbeNumberKey"), num, app);
        CFRelease(num);
        printf("STEP set-done\n"); fflush(stdout);
        Boolean ok = CFPreferencesAppSynchronize(app);
        printf("STEP sync-done ok=%d\n", ok ? 1 : 0); fflush(stdout);
        show("VALUE-SELF");
        printf("WRITE-DONE\n");
        return 0;
    } else if (argc > 1 && strcmp(argv[1], "read") == 0) {
        printf("STEP read-begin\n"); fflush(stdout);
        show("VALUE");
        printf("READ-DONE\n");
        return 0;
    } else if (argc > 1 && strcmp(argv[1], "cleanup") == 0) {
        CFPreferencesSetAppValue(CFSTR("F16ProbeStringKey"), NULL, app);
        CFPreferencesSetAppValue(CFSTR("F16ProbeNumberKey"), NULL, app);
        CFPreferencesAppSynchronize(app);
        printf("CLEANUP-DONE\n");
        return 0;
    }
    fprintf(stderr, "usage: %s write|read|cleanup\n", argv[0]);
    return 2;
}
