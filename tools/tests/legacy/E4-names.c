/* E4-names: print the registry names of services of a given class.
 * Usage: E4-names CLASS
 * Uses only public IOKit APIs. Probe glue written for ravynOS.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc < 2) { printf("E4N usage\n"); return 2; }
    io_iterator_t iter;
    kern_return_t kr = IOServiceGetMatchingServices(kIOMasterPortDefault,
        IOServiceMatching(argv[1]), &iter);
    if (kr != KERN_SUCCESS) { printf("E4N-ERR %x\n", kr); return 2; }
    io_object_t obj;
    while ((obj = IOIteratorNext(iter))) {
        char name[256] = "";
        IORegistryEntryGetName(obj, name);
        printf("E4N %s %s\n", argv[1], name);
        IOObjectRelease(obj);
    }
    IOObjectRelease(iter);
    printf("E4N-DONE\n");
    return 0;
}
