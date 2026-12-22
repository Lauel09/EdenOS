/*
 * E6-dtprobe -- guest-side IODeviceTree census probe.
 *
 * Reads tools/tests/E6-dt-census.queries (staged beside this binary in
 * /usr/local/bin) and prints one line per row:
 *   E6DT NODE <path>
 *   E6DT PROP <path> <name> <data|string|number> <value>
 *   E6DT MISSING <path> <name>          (property absent)
 *   E6DT MISSINGNODE <path>             (node absent)
 *
 * This is the guest half of the census gate: `ioreg -p IODeviceTree -l` is
 * not installed in this userland, so the probe asks IOKitLib for the exact
 * same data.  Sources for the queried paths/properties are in
 * tools/tests/E6-dt-census.expected.txt.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_value(const char *path, const char *name, CFTypeRef v)
{
    CFTypeID t = CFGetTypeID(v);
    if (t == CFDataGetTypeID()) {
        printf("E6DT PROP %s %s data %lu\n", path, name,
               (unsigned long)CFDataGetLength((CFDataRef)v));
    } else if (t == CFStringGetTypeID()) {
        CFStringRef s = (CFStringRef)v;
        char buf[1024];
        CFIndex used = 0;
        CFStringGetBytes(s, CFRangeMake(0, CFStringGetLength(s)),
                         kCFStringEncodingUTF8, 0, false,
                         (UInt8 *)buf, sizeof(buf) - 1, &used);
        buf[used < (CFIndex)sizeof(buf) ? used : (CFIndex)sizeof(buf) - 1] = 0;
        printf("E6DT PROP %s %s string \"%s\"\n", path, name, buf);
    } else if (t == CFNumberGetTypeID()) {
        long long n = 0;
        CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &n);
        printf("E6DT PROP %s %s number %lld\n", path, name, n);
    } else {
        printf("E6DT PROP %s %s other\n", path, name);
    }
}

static CFTypeRef prefix_property(io_registry_entry_t entry, const char *prefix)
{
    CFMutableDictionaryRef props = NULL;
    CFTypeRef found = NULL;
    size_t plen = strlen(prefix);
    if (IORegistryEntryCreateCFProperties(entry, &props,
                                          kCFAllocatorDefault, 0) != KERN_SUCCESS ||
        props == NULL)
        return NULL;
    CFIndex n = CFDictionaryGetCount(props);
    CFTypeRef *vals = (CFTypeRef *)malloc((size_t)n * sizeof(*vals));
    CFStringRef *keys = (CFStringRef *)malloc((size_t)n * sizeof(*keys));
    CFDictionaryGetKeysAndValues(props, (const void **)keys, (const void **)vals);
    for (CFIndex i = 0; i < n; i++) {
        char buf[256];
        if (!CFStringGetCString(keys[i], buf, sizeof(buf), kCFStringEncodingASCII))
            continue;
        if (strncmp(buf, prefix, plen) == 0) {
            found = CFRetain(vals[i]);
            break;
        }
    }
    free(vals);
    free(keys);
    CFRelease(props);
    return found;
}

int main(int argc, char **argv)
{
    const char *qpath = argc > 1 ? argv[1] : "/usr/local/bin/E6-dt-census.queries";
    FILE *q = fopen(qpath, "r");
    char line[512];
    if (!q) {
        printf("E6DT FAIL cannot open %s\n", qpath);
        return 1;
    }
    while (fgets(line, sizeof(line), q)) {
        char kind[32], path[256], name[256];
        char iop[320];
        io_registry_entry_t e;
        if (sscanf(line, "%31s %255s %255s", kind, path, name) < 2)
            continue;
        snprintf(iop, sizeof(iop), "IODeviceTree:%s", path);
        e = IORegistryEntryFromPath(kIOMasterPortDefault, iop);
        if (strcmp(kind, "NODE") == 0) {
            if (e)
                printf("E6DT NODE %s\n", path);
            else
                printf("E6DT MISSINGNODE %s\n", path);
        } else if (strcmp(kind, "PROP") == 0) {
            CFStringRef key = NULL;
            CFTypeRef v = NULL;
            size_t nlen = strlen(name);
            if (!e) {
                printf("E6DT MISSING %s %s\n", path, name);
                goto next;
            }
            if (nlen && name[nlen - 1] == '-') {
                v = prefix_property(e, name);
            } else {
                key = CFStringCreateWithCString(kCFAllocatorDefault, name,
                                                kCFStringEncodingASCII);
                v = IORegistryEntryCreateCFProperty(e, key,
                                                    kCFAllocatorDefault, 0);
            }
            if (!v)
                printf("E6DT MISSING %s %s\n", path, name);
            else
                print_value(path, name, v);
            if (v) CFRelease(v);
            if (key) CFRelease(key);
        }
    next:
        if (e) IOObjectRelease(e);
    }
    fclose(q);
    printf("E6DT DONE\n");
    return 0;
}
