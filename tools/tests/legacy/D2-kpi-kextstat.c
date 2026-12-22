/* D2-kpi-kextstat: kextstat-equivalent guest probe using the public
 * KextManagerCopyLoadedKextInfo() API (the same data kextstat prints).
 * Prints one line per loaded kext:  D2K <bundle-id> <CFBundleVersion>
 * and a final  D2K-DONE <count>  marker.  Installed to /usr/local/bin.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/kext/KextManager.h>
#include <stdio.h>
#include <string.h>

static void cstr(CFStringRef s, char *buf, size_t n)
{
    if (s == NULL || CFGetTypeID(s) != CFStringGetTypeID()) {
        buf[0] = '\0';
        return;
    }
    if (!CFStringGetCString(s, buf, n, kCFStringEncodingUTF8)) buf[0] = '\0';
}

int main(void)
{
    CFDictionaryRef info = KextManagerCopyLoadedKextInfo(NULL, NULL);
    if (info == NULL) {
        printf("D2K-NODICT\n");
        return 2;
    }
    CFIndex count = CFDictionaryGetCount(info);
    CFStringRef *keys = (CFStringRef *)malloc(sizeof(*keys) * (size_t)(count ? count : 1));
    CFDictionaryRef *vals = (CFDictionaryRef *)malloc(sizeof(*vals) * (size_t)(count ? count : 1));
    CFDictionaryGetKeysAndValues(info, (const void **)keys, (const void **)vals);

    for (CFIndex i = 0; i < count; i++) {
        char id[512] = "", ver[256] = "";
        cstr(keys[i], id, sizeof(id));
        if (vals[i] != NULL && CFGetTypeID(vals[i]) == CFDictionaryGetTypeID()) {
            cstr((CFStringRef)CFDictionaryGetValue(vals[i],
                    CFSTR("CFBundleVersion")), ver, sizeof(ver));
        }
        printf("D2K %s %s\n", id, ver);
    }
    printf("D2K-DONE %ld\n", (long)count);
    fflush(stdout);
    free(keys);
    free(vals);
    CFRelease(info);
    return 0;
}
