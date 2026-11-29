/* E3 stretch: load one in-tree kext from the guest shell using Apple's public
 * KextManagerLoadKextWithURL() (the API kextload uses; SDK KextManager.h:107).
 * Prints the observed OSReturn and whether the bundle appears in the loaded
 * kext info afterwards.  Installed to /usr/local/bin, never an Apple path.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <libkern/OSReturn.h>
#include <IOKit/kext/KextManager.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("E3KL usage: %s /path/to/X.kext [bundle-id]\n", argv[0]);
        return 2;
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault,
        (const UInt8 *)argv[1], (CFIndex)strlen(argv[1]), false);
    if (!url) {
        printf("E3KL-URL-FAIL\n");
        return 2;
    }
    CFArrayRef deps = NULL;
    if (argc > 3) {
        CFURLRef dir = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault,
            (const UInt8 *)argv[3], (CFIndex)strlen(argv[3]), true);
        if (dir) {
            deps = CFArrayCreate(kCFAllocatorDefault, (const void **)&dir, 1,
                &kCFTypeArrayCallBacks);
            CFRelease(dir);
        }
    }
    OSReturn rc = KextManagerLoadKextWithURL(url, deps);
    if (deps) CFRelease(deps);
    printf("E3KL rc=%d\n", (int)rc);
    if (argc > 2) {
        CFStringRef ident = CFStringCreateWithCString(kCFAllocatorDefault,
            argv[2], kCFStringEncodingUTF8);
        CFArrayRef want = CFArrayCreate(kCFAllocatorDefault,
            (const void **)&ident, 1, &kCFTypeArrayCallBacks);
        CFDictionaryRef info = KextManagerCopyLoadedKextInfo(want, NULL);
        printf("E3KL-LOADED %d\n", info ? (int)CFDictionaryGetCount(info) : -1);
        if (info) CFRelease(info);
        CFRelease(want);
        CFRelease(ident);
    }
    CFRelease(url);
    return rc == kOSReturnSuccess ? 0 : 1;
}
