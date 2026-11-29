/*
 * E2: load a kext by bundle identifier from userland.  The guest has no
 * /sbin/kextload, so mount_msdos's load_kmod() path cannot run.  IOKit's
 * KextManagerLoadKextWithIdentifier is the public API (SDK:
 * IOKit/kext/KextManager.h) and is present in the staged IOKit framework.
 * Usage: E2-kextload com.apple.filesystems.msdosfs
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/kext/KextManager.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s BUNDLE_ID\n", argv[0]);
        return 2;
    }
    CFStringRef ident = CFStringCreateWithCString(kCFAllocatorDefault, argv[1],
                                                  kCFStringEncodingUTF8);
    if (!ident) return 1;
    SInt32 rc = KextManagerLoadKextWithIdentifier(ident, NULL);
    CFRelease(ident);
    printf("E2-kextload %s rc=%d\n", argv[1], (int)rc);
    return rc == kOSReturnSuccess ? 0 : 1;
}
