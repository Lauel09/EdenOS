/*
 * CGWindow public API on top of the SkyLight/CGS boundary (W4 item 6).
 *
 * Clean room: the dictionary keys and their string values are observed from
 * the macOS host with tools/tests/w4-windowinfo-probe.m (public CoreGraphics
 * headers + CFStringGetCString on the exported constants).  No closed binary
 * was disassembled.  Window data comes from SkyLight's SLS* entry points,
 * which in turn use the existing rpc.h wire format.
 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#include <unistd.h>
#include <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CGWindow.h>
#import <CoreGraphics/CGGeometry.h>
#import <CoreGraphics/CGColorSpace.h>
#import <CoreGraphics/CGBitmapContext.h>
#import <CoreGraphics/CGDirectDisplay.h>
#import <CoreGraphics/CGImage.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;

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
    CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    bool only_relative =
        (option & kCGWindowListOptionIncludingWindow) != 0 &&
        (option & (kCGWindowListOptionOnScreenOnly |
                   kCGWindowListOptionOnScreenAboveWindow |
                   kCGWindowListOptionOnScreenBelowWindow)) == 0;
    if (only_relative && relativeToWindow == kCGNullWindowID) {
        return out;
    }

    CGSWindowID ids[256];
    int count = 0;
    SLSGetOnScreenWindowList(SLSMainConnectionID(), 0, 256, ids, &count);
    for (int i = 0; i < count; i++) {
        CGWindowID wid = ids[i];
        if (only_relative) {
            if (wid != relativeToWindow)
                continue;
        } else {
            if (option & kCGWindowListOptionOnScreenAboveWindow) {
                if (wid == 0 || wid >= relativeToWindow)
                    continue;
            }
            if (option & kCGWindowListOptionOnScreenBelowWindow) {
                if (wid <= relativeToWindow)
                    continue;
            }
            if (wid == relativeToWindow && !(option & kCGWindowListOptionIncludingWindow))
                continue;
        }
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

static bool cg_extract_window_id(CFTypeRef value, CGWindowID *out_wid)
{
    if (value == NULL || out_wid == NULL)
        return false;
    uintptr_t raw = (uintptr_t)value;
    if (raw <= 0xFFFFFFFFu) {
        if (raw == 0)
            return false;
        *out_wid = (CGWindowID)raw;
        return true;
    }
    if (CFGetTypeID(value) != CFNumberGetTypeID())
        return false;
    int32_t w = 0;
    if (!CFNumberGetValue((CFNumberRef)value, kCFNumberSInt32Type, &w) || w <= 0)
        return false;
    *out_wid = (CGWindowID)w;
    return true;
}

static CGRect cg_resolve_capture_bounds(CGRect screenBounds, CFArrayRef windowArray)
{
    if (CGRectIsInfinite(screenBounds)) {
        CGRect disp = CGDisplayBounds(CGMainDisplayID());
        if (!CGRectIsEmpty(disp) && !CGRectIsNull(disp) && !CGRectIsInfinite(disp))
            return disp;
        return CGRectMake(0.0, 0.0, 1024.0, 768.0);
    }

    bool use_window_union = CGRectIsNull(screenBounds);
    if (!use_window_union) {
        if (isnan(screenBounds.origin.x) || isnan(screenBounds.origin.y) ||
            isnan(screenBounds.size.width) || isnan(screenBounds.size.height) ||
            isinf(screenBounds.origin.x) || isinf(screenBounds.origin.y) ||
            isinf(screenBounds.size.width) || isinf(screenBounds.size.height))
            return CGRectNull;

        CGRect std = CGRectStandardize(screenBounds);
        if (std.size.width > 0.0 && std.size.height > 0.0)
            return std;
        /* macOS treats CGRectZero / empty screenBounds like CGRectNull (tight union
         * of matched windows' bounds). */
        use_window_union = true;
    }

    CGRect acc = CGRectNull;
    if (windowArray != NULL) {
        CFIndex count = CFArrayGetCount(windowArray);
        CGSConnectionID cid = SLSMainConnectionID();
        for (CFIndex i = 0; i < count; i++) {
            CGWindowID wid = kCGNullWindowID;
            if (!cg_extract_window_id(CFArrayGetValueAtIndex(windowArray, i), &wid))
                continue;
            double b[4] = {0.0, 0.0, 0.0, 0.0};
            if (SLSGetWindowBounds(cid, (CGSWindowID)wid, b) == 0 && b[2] > 0.0 && b[3] > 0.0) {
                CGRect wr = CGRectMake(b[0], b[1], b[2], b[3]);
                acc = CGRectIsNull(acc) ? wr : CGRectUnion(acc, wr);
            }
        }
    }
    return acc;
}

static CGImageRef cg_create_window_capture_image(CGRect captureRect,
                                                 CGWindowImageOption imageOption)
{
    if (CGRectIsNull(captureRect) || CGRectIsEmpty(captureRect) || CGRectIsInfinite(captureRect))
        return NULL;
    if (captureRect.size.width <= 0.0 || captureRect.size.height <= 0.0)
        return NULL;

    double cw = ceil(captureRect.size.width);
    double ch = ceil(captureRect.size.height);
    if (cw < 1.0 || ch < 1.0 || cw > 16384.0 || ch > 16384.0)
        return NULL;

    size_t w = (size_t)cw;
    size_t h = (size_t)ch;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs == NULL)
        return NULL;

    CGContextRef ctx = CGBitmapContextCreate(NULL, w, h, 8, w * 4, cs,
                                             kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (ctx == NULL)
        return NULL;

    if (imageOption & kCGWindowImageShouldBeOpaque) {
        CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(ctx, CGRectMake(0.0, 0.0, (CGFloat)w, (CGFloat)h));
    }

    CGImageRef image = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    return image;
}

CGImageRef CGWindowListCreateImage(CGRect screenBounds,
                                   CGWindowListOption listOption,
                                   CGWindowID windowID,
                                   CGWindowImageOption imageOption)
{
    CFArrayRef ids = window_ids(listOption, windowID);
    CGRect bounds = cg_resolve_capture_bounds(screenBounds, ids);
    if (ids != NULL)
        CFRelease(ids);

    return cg_create_window_capture_image(bounds, imageOption);
}

CGImageRef CGWindowListCreateImageFromArray(CGRect screenBounds,
                                            CFArrayRef windowArray,
                                            CGWindowImageOption imageOption)
{
    if (windowArray == NULL)
        return NULL;

    /* On macOS with a live WindowServer, an empty windowArray with CGRectNull
     * or CGRectZero produces a valid composite CGImage rather than NULL. */
    if (CFArrayGetCount(windowArray) == 0) {
        CGRect bounds = cg_resolve_capture_bounds(screenBounds, NULL);
        if (CGRectIsNull(bounds) &&
            (CGRectIsNull(screenBounds) ||
             (screenBounds.size.width == 0.0 && screenBounds.size.height == 0.0 &&
              !isnan(screenBounds.origin.x) && !isnan(screenBounds.origin.y)))) {
            bounds = CGRectMake(0.0, 0.0, 1.0, 1.0);
        }
        return cg_create_window_capture_image(bounds, imageOption);
    }

    CGRect bounds = cg_resolve_capture_bounds(screenBounds, windowArray);
    return cg_create_window_capture_image(bounds, imageOption);
}
