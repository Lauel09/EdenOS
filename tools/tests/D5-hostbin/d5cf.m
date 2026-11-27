/*
 * d5cf.m -- CoreFoundation probes for the D5 host-binary suite.
 * Built on the host with Apple's SDK for x86_64, run unchanged in the guest.
 * Select a case with -DCASE_<NAME>.  ASCII-only output.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

static void d5_cstr(CFStringRef s, char *buf, size_t n)
{
    if (!s || !CFStringGetCString(s, buf, n, kCFStringEncodingUTF8))
        snprintf(buf, n, "null");
}

#ifdef CASE_CFSTRING
int main(void)
{
    CFStringRef s = CFStringCreateWithFormat(kCFAllocatorDefault, NULL,
                                             CFSTR("cf-%d"), 6 * 7);
    char buf[64];
    d5_cstr(s, buf, sizeof(buf));
    printf("D5P:cfstring:%s len=%ld\n", buf, (long)CFStringGetLength(s));
    CFRelease(s);
    return 0;
}
#endif

#ifdef CASE_CFARRAY
int main(void)
{
    CFStringRef v[] = { CFSTR("alpha"), CFSTR("beta") };
    CFArrayRef a = CFArrayCreate(kCFAllocatorDefault, (const void **)v, 2,
                                 &kCFTypeArrayCallBacks);
    char buf[64];
    d5_cstr((CFStringRef)CFArrayGetValueAtIndex(a, 0), buf, sizeof(buf));
    printf("D5P:cfarray:count=%ld first=%s\n", (long)CFArrayGetCount(a), buf);
    CFRelease(a);
    return 0;
}
#endif

#ifdef CASE_CFDICT
int main(void)
{
    CFStringRef keys[] = { CFSTR("k") };
    CFStringRef vals[] = { CFSTR("v") };
    CFDictionaryRef d = CFDictionaryCreate(kCFAllocatorDefault,
        (const void **)keys, (const void **)vals, 1,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    char buf[64];
    d5_cstr((CFStringRef)CFDictionaryGetValue(d, CFSTR("k")), buf, sizeof(buf));
    printf("D5P:cfdict:count=%ld val=%s\n", (long)CFDictionaryGetCount(d), buf);
    CFRelease(d);
    return 0;
}
#endif

#ifdef CASE_CFNUMBER
int main(void)
{
    int in = 1234, out = 0;
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &in);
    CFNumberGetValue(n, kCFNumberIntType, &out);
    printf("D5P:cfnumber:value=%d\n", out);
    CFRelease(n);
    return out == in ? 0 : 1;
}
#endif

#ifdef CASE_CFDATA
int main(void)
{
    const UInt8 bytes[] = { 'd', '5' };
    CFDataRef d = CFDataCreate(kCFAllocatorDefault, bytes, 2);
    printf("D5P:cfdata:len=%ld first=%c\n", (long)CFDataGetLength(d),
           (char)CFDataGetBytePtr(d)[0]);
    CFRelease(d);
    return 0;
}
#endif
