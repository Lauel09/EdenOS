/* Host-only clean-room exploration of the one-space CGS/SLS surface. */
#include <stdio.h>
#include <stdlib.h>
#include <CoreFoundation/CoreFoundation.h>

extern int CGSMainConnectionID(void);
extern unsigned long long CGSGetActiveSpace(int cid);
extern CFArrayRef CGSCopySpaces(int cid, unsigned int mask);
extern unsigned long long CGSManagedDisplayGetCurrentSpace(int cid, CFStringRef display);
extern CFDictionaryRef SLSCopyManagedDisplaySpaces(int cid);

static void describe(CFTypeRef v, const char *label)
{
    if (v == NULL) { printf("%s=NULL\n", label); return; }
    printf("%s_TYPE=%s\n", label,
        CFGetTypeID(v) == CFArrayGetTypeID() ? "array" :
        CFGetTypeID(v) == CFDictionaryGetTypeID() ? "dict" :
        CFGetTypeID(v) == CFStringGetTypeID() ? "string" :
        CFGetTypeID(v) == CFNumberGetTypeID() ? "number" : "other");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    int cid = CGSMainConnectionID();
    printf("CID_VALID=%d\n", cid != 0);

    unsigned long long active = CGSGetActiveSpace(cid);
    printf("ACTIVE=%llu\n", active);
    printf("ACTIVE_INVALID=%llu\n", CGSGetActiveSpace(0));

    CFArrayRef spaces = CGSCopySpaces(cid, 0);
    describe(spaces, "SPACES0");
    if (spaces) {
        printf("SPACES0_COUNT=%ld\n", CFArrayGetCount(spaces));
        for (long i = 0; i < CFArrayGetCount(spaces) && i < 8; i++) {
            CFTypeRef x = CFArrayGetValueAtIndex(spaces, i);
            char buf[64] = {0};
            if (x && CFGetTypeID(x) == CFNumberGetTypeID()) {
                long long lv = 0; CFNumberGetValue((CFNumberRef)x, kCFNumberLongLongType, &lv);
                snprintf(buf, sizeof(buf), "%lld", lv);
            }
            printf("SPACES0_%ld=%s type=%s\n", i, buf,
                   x && CFGetTypeID(x) == CFNumberGetTypeID() ? "number" : "other");
        }
    }
    CFArrayRef all = CGSCopySpaces(cid, 1);
    describe(all, "SPACES1");
    if (all) printf("SPACES1_COUNT=%ld\n", CFArrayGetCount(all));

    unsigned long long cur = CGSManagedDisplayGetCurrentSpace(cid, CFSTR("Main"));
    printf("MANAGED_MAIN=%llu\n", cur);
    printf("MANAGED_BAD=%llu\n", CGSManagedDisplayGetCurrentSpace(cid, CFSTR("no.such.display")));

    CFDictionaryRef d = SLSCopyManagedDisplaySpaces(cid);
    describe(d, "MDS");
    if (d) {
        printf("MDS_COUNT=%ld\n", CFDictionaryGetCount(d));
        CFIndex n = CFDictionaryGetCount(d);
        CFStringRef *keys = (CFStringRef *)malloc((size_t)n * sizeof(CFStringRef));
        CFDictionaryGetKeysAndValues(d, (const void **)keys, NULL);
        for (CFIndex i = 0; i < n; i++) {
            char kb[128] = {0};
            if (keys[i] && CFGetTypeID(keys[i]) == CFStringGetTypeID())
                CFStringGetCString(keys[i], kb, sizeof(kb), kCFStringEncodingUTF8);
            CFTypeRef val = CFDictionaryGetValue(d, keys[i]);
            printf("MDS_KEY_%ld=%s\n", i, kb);
            describe(val, "MDS_VAL");
            if (val && CFGetTypeID(val) == CFArrayGetTypeID()) {
                printf("MDS_VAL_COUNT=%ld\n", CFArrayGetCount((CFArrayRef)val));
                if (CFArrayGetCount((CFArrayRef)val) > 0) {
                    CFTypeRef e0 = CFArrayGetValueAtIndex((CFArrayRef)val, 0);
                    describe(e0, "MDS_ELEM0");
                    if (e0 && CFGetTypeID(e0) == CFDictionaryGetTypeID()) {
                        CFIndex m = CFDictionaryGetCount((CFDictionaryRef)e0);
                        CFStringRef *ks = malloc((size_t)m * sizeof(CFStringRef));
                        CFDictionaryGetKeysAndValues((CFDictionaryRef)e0, (const void**)ks, NULL);
                        for (CFIndex j = 0; j < m; j++) {
                            char k2[128] = {0};
                            if (ks[j] && CFGetTypeID(ks[j]) == CFStringGetTypeID())
                                CFStringGetCString(ks[j], k2, sizeof(k2), kCFStringEncodingUTF8);
                            printf("MDS_ELEM0_KEY_%ld=%s\n", j, k2);
                            describe(CFDictionaryGetValue((CFDictionaryRef)e0, ks[j]), "MDS_ELEM0_VAL");
                        }
                        free(ks);
                    }
                }
            }
        }
        free(keys);
    }
    return 0;
}
