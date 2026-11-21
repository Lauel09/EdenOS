/*
 * Y2 item 3 gate: the observable one-space surface.  Compiled unchanged for
 * host and guest; every line is a deterministic key/type/value observation.
 * Machine-specific UUID strings are deliberately not printed.  Signatures
 * and dictionary shapes came from host probes Y2-spaces-explore{,2,3}.c and
 * exported names from CoreGraphics.tbd -- no binary was disassembled.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>

extern int CGSMainConnectionID(void);
extern unsigned long long CGSGetActiveSpace(int cid);
extern CFArrayRef CGSCopySpaces(int cid, unsigned int mask);
extern unsigned long long CGSManagedDisplayGetCurrentSpace(int cid, CFStringRef display);
extern CFArrayRef CGSCopyManagedDisplaySpaces(int cid);

static const char *type_of(CFTypeRef v)
{
    if (v == NULL) return "null";
    if (CFGetTypeID(v) == CFNumberGetTypeID()) return "number";
    if (CFGetTypeID(v) == CFStringGetTypeID()) return "string";
    if (CFGetTypeID(v) == CFArrayGetTypeID()) return "array";
    if (CFGetTypeID(v) == CFDictionaryGetTypeID()) return "dict";
    return "other";
}

static long long num(CFTypeRef v)
{
    long long n = -1;
    if (v && CFGetTypeID(v) == CFNumberGetTypeID())
        CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &n);
    return n;
}

static int cmpkeys(const void *a, const void *b)
{
    char ka[128] = {0}, kb[128] = {0};
    CFStringGetCString((CFStringRef)*(const void *const *)a, ka, sizeof(ka), kCFStringEncodingUTF8);
    CFStringGetCString((CFStringRef)*(const void *const *)b, kb, sizeof(kb), kCFStringEncodingUTF8);
    return strcmp(ka, kb);
}

static void dump_space_dict(const char *prefix, CFDictionaryRef d)
{
    CFIndex n = CFDictionaryGetCount(d);
    printf("%s_COUNT=%ld\n", prefix, n);
    CFStringRef *keys = malloc((size_t)(n ? n : 1) * sizeof(CFStringRef));
    CFDictionaryGetKeysAndValues(d, (const void **)keys, NULL);
    qsort(keys, (size_t)n, sizeof(CFStringRef), cmpkeys);
    for (CFIndex i = 0; i < n; i++) {
        char kb[128] = {0};
        CFStringGetCString(keys[i], kb, sizeof(kb), kCFStringEncodingUTF8);
        CFTypeRef v = CFDictionaryGetValue(d, keys[i]);
        printf("%s_KEY_%s=%s\n", prefix, kb, type_of(v));
        if (CFGetTypeID(v) == CFNumberGetTypeID())
            printf("%s_VAL_%s=%lld\n", prefix, kb, num(v));
    }
    free(keys);
}

int main(void)
{
    printf("Y2SP-BEGIN\n");
    int cid = CGSMainConnectionID();
    printf("SP_ACTIVE=%llu\n", CGSGetActiveSpace(cid));
    printf("SP_ACTIVE_BAD=%llu\n", CGSGetActiveSpace(0));

    CFArrayRef s0 = CGSCopySpaces(cid, 0), s1 = CGSCopySpaces(cid, 1);
    printf("SP_COPY0_TYPE=%s COUNT=%ld\n", type_of(s0), CFArrayGetCount(s0));
    printf("SP_COPY1_TYPE=%s COUNT=%ld\n", type_of(s1), CFArrayGetCount(s1));
    printf("SP_MANAGED_MAIN=%llu\n", CGSManagedDisplayGetCurrentSpace(cid, CFSTR("Main")));
    printf("SP_MANAGED_BAD=%llu\n",
           CGSManagedDisplayGetCurrentSpace(cid, CFSTR("no.such.display")));

    CFArrayRef a = CGSCopyManagedDisplaySpaces(cid);
    printf("SP_MDS_TYPE=%s COUNT=%ld\n", type_of(a), CFArrayGetCount(a));
    CFDictionaryRef disp = (CFDictionaryRef)CFArrayGetValueAtIndex(a, 0);
    printf("SP_DISP_TYPE=%s\n", type_of(disp));
    dump_space_dict("SP_DISP", disp);

    CFDictionaryRef cur = (CFDictionaryRef)CFDictionaryGetValue(disp, CFSTR("Current Space"));
    dump_space_dict("SP_CUR", cur);
    CFArrayRef spaces = (CFArrayRef)CFDictionaryGetValue(disp, CFSTR("Spaces"));
    printf("SP_SPACES_TYPE=%s COUNT=%ld\n", type_of(spaces), CFArrayGetCount(spaces));
    dump_space_dict("SP_SP0", (CFDictionaryRef)CFArrayGetValueAtIndex(spaces, 0));
    dump_space_dict("SP_SP1", (CFDictionaryRef)CFArrayGetValueAtIndex(spaces, 1));
    printf("Y2SP-END\n");
    return 0;
}
