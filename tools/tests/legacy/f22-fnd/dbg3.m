// SPDX-License-Identifier: MPL-2.0
// F22 isolation probe: CF allocator/bridging and timezone lookup steps.
#import <Foundation/Foundation.h>
#import <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static void step(const char *s) { printf("DBG3 %s\n", s); fflush(stdout); }

int main(void) {
    step("start");
    NSString *n = [NSString stringWithFormat:@"GMT %@%02d%02d", @"+", 0, 0];
    printf("DBG3 n=[%s] len=%ld\n", [n UTF8String], (long)[n length]); fflush(stdout);
    CFAllocatorRef a = CFGetAllocator((CFStringRef)n);
    printf("DBG3 alloc=%p sysdef=%p\n", (void *)a, (void *)kCFAllocatorSystemDefault); fflush(stdout);
    CFStringRef copy = CFStringCreateMutableCopy(a, 0, (CFStringRef)n);
    printf("DBG3 copy=%p\n", (void *)copy); fflush(stdout);
    if (copy) {
        char buf[64];
        printf("DBG3 copy=[%s]\n", CFStringGetCString(copy, buf, sizeof buf, kCFStringEncodingUTF8) ? buf : "?");
        fflush(stdout);
        CFRelease(copy);
    }
    step("escape");
    CFStringRef e = CFURLCreateStringByAddingPercentEscapes(NULL, (CFStringRef)n, NULL, CFSTR(";?"), kCFStringEncodingUTF8);
    printf("DBG3 esc=%p\n", (void *)e); fflush(stdout);
    if (e) {
        char buf[64];
        printf("DBG3 esc=[%s]\n", CFStringGetCString(e, buf, sizeof buf, kCFStringEncodingUTF8) ? buf : "?");
        fflush(stdout);
        CFRelease(e);
    }
    step("abbrev");
    CFDictionaryRef d = CFTimeZoneCopyAbbreviationDictionary();
    printf("DBG3 abbr count=%ld\n", (long)CFDictionaryGetCount(d)); fflush(stdout);
    CFStringRef v = CFDictionaryGetValue(d, CFSTR("UTC"));
    printf("DBG3 utc=%p\n", (void *)v); fflush(stdout);
    if (v) {
        char buf[64];
        printf("DBG3 utc type=%lu len=%ld\n", (unsigned long)CFGetTypeID(v), (long)CFStringGetLength(v)); fflush(stdout);
        if (CFStringGetCString(v, buf, sizeof buf, kCFStringEncodingUTF8)) printf("DBG3 utc=[%s]\n", buf);
        fflush(stdout);
    }
    step("tz");
    CFTimeZoneRef tz = CFTimeZoneCreateWithName(NULL, CFSTR("UTC"), true);
    printf("DBG3 tz=%p\n", (void *)tz); fflush(stdout);
    step("DONE");
    return 0;
}
