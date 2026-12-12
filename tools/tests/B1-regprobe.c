/*
 * B1-regprobe: dump the IOKit registry state of the network stack to
 * diagnose why en0 does not appear. Prints, for each matching service,
 * the class, registry name and a few properties (IOInterfaceState,
 * IOBSDName, IOMACAddress, IOProviderClass name).
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <stdio.h>

static void print_props(io_registry_entry_t svc)
{
    CFMutableDictionaryRef props = NULL;
    const char *keys[] = { "IOInterfaceState", "IOBSDName",
                           "IOActiveMedium", "IOLinkStatus",
                           "IOUserClientClass", "IOBSD" };
    size_t i;

    if (IORegistryEntryCreateCFProperties(svc, &props, kCFAllocatorDefault,
            0) != KERN_SUCCESS || props == NULL)
        return;
    for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, keys[i],
            kCFStringEncodingUTF8);
        CFTypeRef v = CFDictionaryGetValue(props, k);
        if (v) {
            CFStringRef desc = CFCopyDescription(v);
            char buf[128] = "";
            if (desc) {
                CFStringGetCString(desc, buf, sizeof(buf), kCFStringEncodingUTF8);
                CFRelease(desc);
            }
            printf(" %s=%s", keys[i], buf);
        }
        CFRelease(k);
    }
    CFRelease(props);
}

static int scan(const char *cls)
{
    CFMutableDictionaryRef match = IOServiceMatching(cls);
    io_iterator_t iter = 0;
    io_service_t svc;
    int count = 0;

    if (IOServiceGetMatchingServices(kIOMasterPortDefault, match, &iter) !=
        KERN_SUCCESS)
        return 0;
    while ((svc = IOIteratorNext(iter)) != 0) {
        io_name_t name = "";
        char clsname[64] = "";
        CFTypeRef p;

        IORegistryEntryGetName(svc, name);
        {
            io_registry_entry_t parent = 0;
            io_name_t pname = "";
            if (IORegistryEntryGetParentEntry(svc, kIOServicePlane, &parent) ==
                KERN_SUCCESS && parent) {
                IORegistryEntryGetName(parent, pname);
                IOObjectRelease(parent);
            }
            printf("B1-REG %s count=%d name=%s parent=%s", cls, count, name,
                   pname[0] ? pname : "-");
        }
        p = IORegistryEntryCreateCFProperty(svc, CFSTR("IOClass"),
            kCFAllocatorDefault, 0);
        if (p) {
            if (CFGetTypeID(p) == CFStringGetTypeID())
                CFStringGetCString((CFStringRef)p, clsname, sizeof(clsname),
                    kCFStringEncodingUTF8);
            CFRelease(p);
        }
        printf(" class=%s", clsname[0] ? clsname : cls);
        print_props(svc);
        printf("\n");
        count++;
        IOObjectRelease(svc);
    }
    IOObjectRelease(iter);
    printf("B1-REG-SUMMARY %s total=%d\n", cls, count);
    return count;
}

int main(void)
{
    printf("B1-REG-BEGIN\n");
    scan("RavynVirtIONet");
    scan("IOEthernetController");
    scan("IOEthernetInterface");
    scan("IONetworkInterface");
    scan("IONetworkStack");
    scan("IOResources");
    printf("B1-REG-END\n");
    return 0;
}
