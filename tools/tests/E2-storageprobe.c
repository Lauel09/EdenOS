/*
 * E2: guest-side storage-chain facts probe.
 *
 * Reports, for every class in the Apple IOKit storage stack, the object name,
 * registry location and the properties that IOMediaBSDClient / IOBlockStorageDriver
 * consume (Apple: IOStorageFamily/IOMediaBSDClient.cpp:505-605,
 * IOStorageFamily/IOBlockStorageDriver.cpp:1179-1371, 1389-1482).  It never
 * changes state.  The gate compares per-check with an expected-values file
 * built from those Apple source citations, not with a guessed value.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_cf(CFTypeRef obj)
{
    if (!obj) { printf("null"); return; }
    if (CFGetTypeID(obj) == CFStringGetTypeID()) {
        char buf[128];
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
    } else if (CFGetTypeID(obj) == CFBooleanGetTypeID()) {
        printf("%s", CFBooleanGetValue((CFBooleanRef)obj) ? "true" : "false");
    } else if (CFGetTypeID(obj) == CFDataGetTypeID()) {
        printf("data[%ld]", (long)CFDataGetLength((CFDataRef)obj));
    } else if (CFGetTypeID(obj) == CFArrayGetTypeID()) {
        printf("array[%ld]", (long)CFArrayGetCount((CFArrayRef)obj));
    } else if (CFGetTypeID(obj) == CFDictionaryGetTypeID()) {
        printf("dict[%ld]", (long)CFDictionaryGetCount((CFDictionaryRef)obj));
    } else {
        printf("<%u>", (unsigned)CFGetTypeID(obj));
    }
}

/* Properties whose presence/value decides whether the chain continues. */
static const char *interesting[] = {
    "device-type", "Whole", "Content", "Content Hint", "Size",
    "Preferred Block Size", "BSD Name", "BSD Unit", "BSD Major", "BSD Minor",
    "Writable", "Removable", "Ejectable", "Location", "Media Name"
};

static void print_prop(CFMutableDictionaryRef props, const char *key)
{
    CFStringRef k = CFStringCreateWithCString(kCFAllocatorDefault, key,
                                              kCFStringEncodingUTF8);
    if (!k) return;
    CFTypeRef v = CFDictionaryGetValue(props, k);
    if (v) {
        printf(" %s=", key);
        print_cf(v);
    }
    CFRelease(k);
}

static void dump_class(const char *cls)
{
    io_iterator_t iter = IO_OBJECT_NULL;
    io_object_t obj;
    int count = 0;

    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
            IOServiceMatching(cls), &iter) != KERN_SUCCESS) {
        printf("E2S CLASS %s COUNT=ERR\n", cls);
        return;
    }
    while ((obj = IOIteratorNext(iter))) {
        char name[128] = "?";
        io_name_t iname;
        char path[512] = "?";
        if (IORegistryEntryGetName(obj, iname) == KERN_SUCCESS)
            snprintf(name, sizeof(name), "%s", iname);
        if (IORegistryEntryGetPath(obj, kIOServicePlane, path) != KERN_SUCCESS)
            snprintf(path, sizeof(path), "?");
        printf("E2S NODE %s name=%s path=%s", cls, name, path);
        CFMutableDictionaryRef props = NULL;
        if (IORegistryEntryCreateCFProperties(obj, &props,
                kCFAllocatorDefault, 0) == KERN_SUCCESS && props) {
            for (unsigned i = 0; i < sizeof(interesting)/sizeof(interesting[0]); i++)
                print_prop(props, interesting[i]);
            CFRelease(props);
        }
        printf("\n");
        count++;
        IOObjectRelease(obj);
    }
    IOObjectRelease(iter);
    printf("E2S CLASS %s COUNT=%d\n", cls, count);
}

static void list_dev_disks(void)
{
    DIR *d = opendir("/dev");
    struct dirent *e;
    char names[1024] = "";
    if (!d) { printf("E2S DEV ERR\n"); return; }
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, "disk", 4) == 0 ||
            strncmp(e->d_name, "rdisk", 5) == 0) {
            if (strlen(names) + strlen(e->d_name) + 2 < sizeof(names)) {
                strlcat(names, e->d_name, sizeof(names));
                strlcat(names, " ", sizeof(names));
            }
        }
    }
    closedir(d);
    printf("E2S DEV %s\n", names);
}

int main(void)
{
    static const char *classes[] = {
        "RavynAHCIPort", "RavynXHCIPort",
        "IOBlockStorageDevice", "IOBlockStorageDriver",
        "IOMedia", "IOMediaBSDClient"
    };
    for (unsigned i = 0; i < sizeof(classes)/sizeof(classes[0]); i++)
        dump_class(classes[i]);
    list_dev_disks();
    printf("E2S END\n");
    return 0;
}
