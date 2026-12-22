/*
 * D6 leg 2: guest-side IORegistry facts probe for the platform layer.
 *
 * Prints the name and selected properties of every IOPlatformExpertDevice
 * (the platform expert and its platform-device children).  The expected
 * values are supplied by the gate from the Apple source / ACPI spec; this
 * program only reports what the guest registry contains.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>

static void print_cf(CFTypeRef obj)
{
    if (!obj) { printf("null"); return; }
    if (CFGetTypeID(obj) == CFStringGetTypeID()) {
        char buf[256];
        if (CFStringGetCString((CFStringRef)obj, buf, sizeof(buf),
                               kCFStringEncodingUTF8))
            printf("%s", buf);
        else
            printf("<string>");
    } else if (CFGetTypeID(obj) == CFNumberGetTypeID()) {
        long long v = 0;
        if (CFNumberGetValue((CFNumberRef)obj, kCFNumberLongLongType, &v))
            printf("%lld", v);
        else
            printf("<number>");
    } else if (CFGetTypeID(obj) == CFDataGetTypeID()) {
        CFIndex n = CFDataGetLength((CFDataRef)obj);
        const UInt8 *p = CFDataGetBytePtr((CFDataRef)obj);
        printf("data[%ld]:", (long)n);
        for (CFIndex i = 0; i < n && i < 32; ++i)
            printf("%02x", p[i]);
    } else if (CFGetTypeID(obj) == CFArrayGetTypeID()) {
        printf("array[%ld]", (long)CFArrayGetCount((CFArrayRef)obj));
    } else if (CFGetTypeID(obj) == CFDictionaryGetTypeID()) {
        printf("dict[%ld]", (long)CFDictionaryGetCount((CFDictionaryRef)obj));
    } else {
        printf("<%u>", (unsigned)CFGetTypeID(obj));
    }
}

int main(void)
{
    io_iterator_t iter = IO_OBJECT_NULL;
    io_object_t obj;

    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
            IOServiceMatching("IOPlatformExpertDevice"), &iter) != KERN_SUCCESS) {
        printf("D6PLATERR no platform services\n");
        return 1;
    }
    while ((obj = IOIteratorNext(iter))) {
        char name[128] = "?";
        io_name_t iname;
        if (IORegistryEntryGetName(obj, iname) == KERN_SUCCESS)
            snprintf(name, sizeof(name), "%s", iname);
        printf("D6PLATNODE %s", name);

        CFMutableDictionaryRef props = NULL;
        if (IORegistryEntryCreateCFProperties(obj, &props,
                kCFAllocatorDefault, 0) == KERN_SUCCESS && props) {
            CFIndex count = CFDictionaryGetCount(props);
            CFTypeRef *keys = malloc(sizeof(*keys) * (count ? count : 1));
            CFTypeRef *vals = malloc(sizeof(*vals) * (count ? count : 1));
            CFDictionaryGetKeysAndValues(props, (const void **)keys,
                                         (const void **)vals);
            for (CFIndex i = 0; i < count; ++i) {
                char key[128] = "?";
                if (CFGetTypeID(keys[i]) == CFStringGetTypeID())
                    CFStringGetCString((CFStringRef)keys[i], key, sizeof(key),
                                       kCFStringEncodingUTF8);
                printf(" %s=", key);
                print_cf(vals[i]);
            }
            free(keys);
            free(vals);
            CFRelease(props);
        }
        printf("\n");
        IOObjectRelease(obj);
    }
    IOObjectRelease(iter);
    printf("D6PLATEND\n");
    return 0;
}
