/*
 * E5 step 2: guest-side probe of XNU's IOPlatformUUID contract.
 *
 * Apple: xnu-10.15.6/iokit/Kernel/IOPlatformExpert.cpp:1410-1414 sets
 * kIOPlatformUUIDKey on the platform expert's provider and publishes it as an
 * IOResources entry; IOBSDGetPlatformUUID() waits for that resource.  This
 * probe only reports what the guest registry contains; the gate compares it
 * against the QEMU -uuid fixture in E5-uuid.host.txt.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <string.h>

static void print_string_prop(io_object_t obj, const char *key,
                              const char *label)
{
    CFStringRef cfkey = CFStringCreateWithCString(kCFAllocatorDefault, key,
                                                   kCFStringEncodingUTF8);
    CFTypeRef val = cfkey ? IORegistryEntryCreateCFProperty(obj, cfkey,
                                    kCFAllocatorDefault, 0) : NULL;
    char buf[128] = "";
    if (val && CFGetTypeID(val) == CFStringGetTypeID())
        CFStringGetCString((CFStringRef)val, buf, sizeof(buf),
                           kCFStringEncodingUTF8);
    printf("%s=%s\n", label, buf);
    if (val) CFRelease(val);
    if (cfkey) CFRelease(cfkey);
}

int main(void)
{
    io_iterator_t iter = IO_OBJECT_NULL;
    io_object_t obj;
    int found = 0;

    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
            IOServiceMatching("IOPlatformExpertDevice"), &iter) == KERN_SUCCESS) {
        while ((obj = IOIteratorNext(iter))) {
            io_name_t name;
            if (IORegistryEntryGetName(obj, name) != KERN_SUCCESS)
                strcpy(name, "?");
            printf("E5UUID node=%s ", name);
            print_string_prop(obj, "IOPlatformUUID", "prop");
            ++found;
            IOObjectRelease(obj);
        }
        IOObjectRelease(iter);
    }
    if (!found) printf("E5UUID node=none prop=\n");

    /* IOResources: IOBSDGetPlatformUUID waits for this exact resource. */
    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
            IOServiceMatching("IOResources"), &iter) == KERN_SUCCESS) {
        int seen = 0;
        while ((obj = IOIteratorNext(iter))) {
            CFMutableDictionaryRef props = NULL;
            if (IORegistryEntryCreateCFProperties(obj, &props,
                    kCFAllocatorDefault, 0) == KERN_SUCCESS && props) {
                if (CFDictionaryGetValue(props, CFSTR("IOPlatformUUID"))) {
                    print_string_prop(obj, "IOPlatformUUID", "E5UUID resource");
                    seen = 1;
                }
                CFRelease(props);
            }
            IOObjectRelease(obj);
        }
        IOObjectRelease(iter);
        if (!seen) printf("E5UUID resource=\n");
    } else {
        printf("E5UUID resource=\n");
    }
    printf("E5UUIDEND\n");
    return 0;
}
