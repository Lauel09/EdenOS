/*
 * A13-kextload: load a kext bundle from an arbitrary path (A13 input gate).
 *
 * The guest has no /sbin/kextload. KextManagerLoadKextWithURL is the public
 * IOKit API (SDK: IOKit/kext/KextManager.h) and takes the bundle path, so a
 * kext staged outside System/Library/Extensions can be loaded on demand.
 *
 * Usage: A13-kextload /path/to/Foo.kext
 * Exit: 0 loaded, 1 API error, 2 usage.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/kext/KextManager.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s PATH.kext\n", argv[0]);
        return 2;
    }
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(kCFAllocatorDefault,
        (const UInt8 *)argv[1], (CFIndex)strlen(argv[1]), true);
    if (!url) {
        fprintf(stderr, "A13-kextload: cannot make URL for %s\n", argv[1]);
        return 1;
    }
    OSReturn rc = KextManagerLoadKextWithURL(url, NULL);
    CFRelease(url);
    printf("A13-kextload %s rc=%d\n", argv[1], (int)rc);
    return rc == kOSReturnSuccess ? 0 : 1;
}
