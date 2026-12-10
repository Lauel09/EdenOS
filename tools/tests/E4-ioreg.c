/* E4-ioreg: guest probe for the E4 load gates.  Uses only public IOKit APIs:
 *   KextManagerCopyLoadedKextInfo()  -- kextstat's data source
 *   IOServiceGetMatchingService(IOServiceMatching(class)) -- IORegistry class
 *
 * Usage: E4-ioreg [class NAME | kext BUNDLEID] ...
 * Prints one line per query:  E4K <bundleid> YES|NO ; E4C <class> YES|NO
 * and a final  E4-DONE <queries>  marker.  Installed to /usr/local/bin.
 *
 * This file is probe glue written for ravynOS; it is not Apple source.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/kext/KextManager.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    CFDictionaryRef loaded = KextManagerCopyLoadedKextInfo(NULL, NULL);
    int queries = 0;

    for (int i = 1; i + 1 < argc; i += 2) {
        const char *kind = argv[i], *name = argv[i + 1];
        if (strcmp(kind, "kext") == 0) {
            int found = 0;
            if (loaded != NULL) {
                CFStringRef key = CFStringCreateWithCString(NULL, name,
                    kCFStringEncodingUTF8);
                if (key != NULL) {
                    found = CFDictionaryContainsKey(loaded, key);
                    CFRelease(key);
                }
            }
            printf("E4K %s %s\n", name, found ? "YES" : "NO");
        } else if (strcmp(kind, "class") == 0) {
            io_object_t obj = IOServiceGetMatchingService(kIOMasterPortDefault,
                IOServiceMatching(name));
            printf("E4C %s %s\n", name, obj ? "YES" : "NO");
            if (obj) IOObjectRelease(obj);
        } else {
            printf("E4? %s\n", kind);
        }
        queries++;
    }
    printf("E4-DONE %d\n", queries);
    fflush(stdout);
    if (loaded != NULL) CFRelease(loaded);
    return 0;
}
