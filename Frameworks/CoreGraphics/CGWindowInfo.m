/*
 * CGWindow public API on top of the SkyLight/CGS boundary (W4 item 6).
 *
 * Clean room: the dictionary keys and their string values are observed from
 * the macOS host with tools/tests/w4-windowinfo-probe.m (public CoreGraphics
 * headers + CFStringGetCString on the exported constants).  No closed binary
 * was disassembled.  Window data comes from SkyLight's SLS* entry points,
 * which in turn use the existing rpc.h wire format.
 */
#include <sys/types.h>
#include <unistd.h>
#include <CoreFoundation/CoreFoundation.h>

typedef unsigned int CGWindowID;
typedef unsigned int CGWindowListOption;
typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;

enum {
    kCGWindowListOptionAll = 0,
    kCGWindowListOptionOnScreenOnly = (1 << 0),
    kCGWindowListOptionOnScreenAboveWindow = (1 << 1),
    kCGWindowListOptionOnScreenBelowWindow = (1 << 2),
    kCGWindowListOptionIncludingWindow = (1 << 3),
    kCGWindowListExcludeDesktopElements = (1 << 4)
};

extern CGSConnectionID SLSMainConnectionID(void);
/* Docs/specs/skylight-abi-audit.md §1: the 2nd argument is a target
 * connection id; 0 = windows of all connections. */
extern int SLSGetOnScreenWindowList(CGSConnectionID, CGSConnectionID, int, CGSWindowID *, int *);
extern int SLSGetWindowLevel(CGSConnectionID, CGSWindowID, int *);
extern int SLSGetWindowBounds(CGSConnectionID, CGSWindowID, void *);
extern int SLSGetWindowOwner(CGSConnectionID, CGSWindowID, CGSConnectionID *);

/* Key strings measured on the host (host probe: w4-windowinfo-probe.m).
 * Initialized in a constructor: this SDK's CFSTR() is not a compile-time
 * constant, so a plain global initializer is rejected. */
CFStringRef kCGWindowNumber, kCGWindowStoreType, kCGWindowLayer,
    kCGWindowBounds, kCGWindowSharingState, kCGWindowAlpha, kCGWindowOwnerPID,
    kCGWindowMemoryUsage, kCGWindowWorkspace, kCGWindowOwnerName, kCGWindowName,
    kCGWindowIsOnscreen, kCGWindowBackingLocationVideoMemory;

__attribute__((constructor))
static void w4_init_window_keys(void)
{
    kCGWindowNumber = CFSTR("kCGWindowNumber");
    kCGWindowStoreType = CFSTR("kCGWindowStoreType");
    kCGWindowLayer = CFSTR("kCGWindowLayer");
    kCGWindowBounds = CFSTR("kCGWindowBounds");
    kCGWindowSharingState = CFSTR("kCGWindowSharingState");
    kCGWindowAlpha = CFSTR("kCGWindowAlpha");
    kCGWindowOwnerPID = CFSTR("kCGWindowOwnerPID");
    kCGWindowMemoryUsage = CFSTR("kCGWindowMemoryUsage");
    kCGWindowWorkspace = CFSTR("kCGWindowWorkspace");
    kCGWindowOwnerName = CFSTR("kCGWindowOwnerName");
    kCGWindowName = CFSTR("kCGWindowName");
    kCGWindowIsOnscreen = CFSTR("kCGWindowIsOnscreen");
    kCGWindowBackingLocationVideoMemory = CFSTR("kCGWindowBackingLocationVideoMemory");
}

static CFNumberRef num_i32(int32_t v)
{
    return CFNumberCreate(NULL, kCFNumberSInt32Type, &v);
}

static CFNumberRef num_i64(int64_t v)
{
    return CFNumberCreate(NULL, kCFNumberSInt64Type, &v);
}

/* CGRect dictionary representation: the four keys are X/Y/Width/Height
 * (host probe: w4-windowinfo-probe.m).  Values are CFNumber doubles. */
static CFDictionaryRef bounds_dict(double x, double y, double w, double h)
{
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef nx = CFNumberCreate(NULL, kCFNumberDoubleType, &x);
    CFNumberRef ny = CFNumberCreate(NULL, kCFNumberDoubleType, &y);
    CFNumberRef nw = CFNumberCreate(NULL, kCFNumberDoubleType, &w);
    CFNumberRef nh = CFNumberCreate(NULL, kCFNumberDoubleType, &h);
    CFDictionarySetValue(d, CFSTR("X"), nx);
    CFDictionarySetValue(d, CFSTR("Y"), ny);
    CFDictionarySetValue(d, CFSTR("Width"), nw);
    CFDictionarySetValue(d, CFSTR("Height"), nh);
    CFRelease(nx); CFRelease(ny); CFRelease(nw); CFRelease(nh);
    return d;
}

static CFArrayRef window_ids(CGWindowListOption option, CGWindowID relativeToWindow)
{
    CGSWindowID ids[256];
    int count = 0;
    SLSGetOnScreenWindowList(SLSMainConnectionID(), 0, 256, ids, &count);
    CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (int i = 0; i < count; i++) {
        CGWindowID wid = ids[i];
        if (option & kCGWindowListOptionOnScreenAboveWindow) {
            if (wid == 0 || wid >= relativeToWindow) continue;
        }
        if (option & kCGWindowListOptionOnScreenBelowWindow) {
            if (wid <= relativeToWindow) continue;
        }
        if (wid == relativeToWindow && !(option & kCGWindowListOptionIncludingWindow))
            continue;
        CFNumberRef n = num_i32((int32_t)wid);
        CFArrayAppendValue(out, n);
        CFRelease(n);
    }
    return out;
}

CFArrayRef CGWindowListCreate(CGWindowListOption option, CGWindowID relativeToWindow)
{
    return window_ids(option, relativeToWindow);
}

static CFDictionaryRef window_description(CGWindowID wid)
{
    int level = 0;
    double b[4] = {0, 0, 0, 0};
    CGSConnectionID owner = 0;
    SLSGetWindowLevel(SLSMainConnectionID(), (CGSWindowID)wid, &level);
    SLSGetWindowBounds(SLSMainConnectionID(), (CGSWindowID)wid, b);
    SLSGetWindowOwner(SLSMainConnectionID(), (CGSWindowID)wid, &owner);

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kCGWindowNumber, num_i32((int32_t)wid));
    CFDictionarySetValue(d, kCGWindowStoreType, num_i32(2)); /* buffered */
    CFDictionarySetValue(d, kCGWindowLayer, num_i32(level));
    CFDictionarySetValue(d, kCGWindowSharingState, num_i32(1)); /* readOnly */
    double alpha = 1.0;
    CFDictionarySetValue(d, kCGWindowAlpha,
                         CFNumberCreate(NULL, kCFNumberDoubleType, &alpha));
    CFDictionarySetValue(d, kCGWindowOwnerPID, num_i32((int32_t)getpid()));
    CFDictionarySetValue(d, kCGWindowMemoryUsage, num_i64(0));
    CFDictionarySetValue(d, kCGWindowIsOnscreen, kCFBooleanTrue);
    CFDictionaryRef bd = bounds_dict(b[0], b[1], b[2], b[3]);
    CFDictionarySetValue(d, kCGWindowBounds, bd);
    CFRelease(bd);
    return d;
}

CFArrayRef CGWindowListCopyWindowInfo(CGWindowListOption option,
                                      CGWindowID relativeToWindow)
{
    CFArrayRef ids = window_ids(option, relativeToWindow);
    CFIndex n = CFArrayGetCount(ids);
    CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < n; i++) {
        CGWindowID wid;
        int32_t w = 0;
        CFNumberGetValue((CFNumberRef)CFArrayGetValueAtIndex(ids, i),
                         kCFNumberSInt32Type, &w);
        wid = (CGWindowID)w;
        CFDictionaryRef desc = window_description(wid);
        CFArrayAppendValue(out, desc);
        CFRelease(desc);
    }
    CFRelease(ids);
    return out;
}

CFArrayRef CGWindowListCreateDescriptionFromArray(CFArrayRef windowArray)
{
    if (windowArray == NULL) return NULL;
    CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < CFArrayGetCount(windowArray); i++) {
        int32_t w = 0;
        CFTypeRef v = CFArrayGetValueAtIndex(windowArray, i);
        if (CFGetTypeID(v) != CFNumberGetTypeID()) continue;
        CFNumberGetValue((CFNumberRef)v, kCFNumberSInt32Type, &w);
        CFDictionaryRef desc = window_description((CGWindowID)w);
        CFArrayAppendValue(out, desc);
        CFRelease(desc);
    }
    return out;
}
