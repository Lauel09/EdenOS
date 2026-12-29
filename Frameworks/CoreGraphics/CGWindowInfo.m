/*
 * CGWindow public API on top of the SkyLight/CGS boundary (W4 item 6,
 * APP-SHARED-CGWINDOW-1).
 *
 * Clean room: the dictionary keys and their string values are observed from
 * the macOS host with tools/tests/w4-windowinfo-probe.m (public CoreGraphics
 * headers + CFStringGetCString on the exported constants).  No closed binary
 * was disassembled.  Window data comes from SkyLight's SLS* entry points.
 */
#include <CoreFoundation/CoreFoundation.h>
#import <CoreGraphics/CGBitmapContext.h>
#import <CoreGraphics/CGColorSpace.h>
#import <CoreGraphics/CGDirectDisplay.h>
#import <CoreGraphics/CGGeometry.h>
#import <CoreGraphics/CGImage.h>
#import <CoreGraphics/CGWindow.h>
#import <CoreGraphics/CGWindowLevel.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

typedef int CGSConnectionID;
typedef unsigned int CGSWindowID;

extern CGSConnectionID SLSMainConnectionID(void);
/* The 2nd argument is a target connection id; 0 = windows of all connections. */
extern int SLSGetOnScreenWindowList(CGSConnectionID, CGSConnectionID, int, CGSWindowID *, int *);
extern int SLSGetWindowList(CGSConnectionID, CGSConnectionID, int, CGSWindowID *, int *);
extern int SLSGetWindowLevel(CGSConnectionID, CGSWindowID, int *);
extern int SLSGetWindowBounds(CGSConnectionID, CGSWindowID, void *);
extern int SLSGetWindowOwner(CGSConnectionID, CGSWindowID, CGSConnectionID *);
extern int SLSConnectionGetPID(CGSConnectionID, int *);
extern int SLSGetWindowAlpha(CGSConnectionID, CGSWindowID, float *);
extern int SLSGetWindowSharingState(CGSConnectionID, CGSWindowID, int *);
extern int SLSCopyWindowProperty(CGSConnectionID, CGSWindowID, const void *, void **);

/* Key strings measured on the host (host probe: w4-windowinfo-probe.m).
 * Initialized in a constructor: this SDK's CFSTR() is not a compile-time
 * constant, so a plain global initializer is rejected. */
CFStringRef kCGWindowNumber, kCGWindowStoreType, kCGWindowLayer, kCGWindowBounds,
    kCGWindowSharingState, kCGWindowAlpha, kCGWindowOwnerPID, kCGWindowMemoryUsage,
    kCGWindowWorkspace, kCGWindowOwnerName, kCGWindowName, kCGWindowIsOnscreen,
    kCGWindowBackingLocationVideoMemory;

__attribute__((constructor)) static void w4_init_window_keys(void) {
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

static void dict_set_i32(CFMutableDictionaryRef d, CFStringRef key, int32_t v) {
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberSInt32Type, &v);
    if (n != NULL) {
        CFDictionarySetValue(d, key, n);
        CFRelease(n);
    }
}

static void dict_set_i64(CFMutableDictionaryRef d, CFStringRef key, int64_t v) {
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberSInt64Type, &v);
    if (n != NULL) {
        CFDictionarySetValue(d, key, n);
        CFRelease(n);
    }
}

static void dict_set_double(CFMutableDictionaryRef d, CFStringRef key, double v) {
    CFNumberRef n = CFNumberCreate(NULL, kCFNumberDoubleType, &v);
    if (n != NULL) {
        CFDictionarySetValue(d, key, n);
        CFRelease(n);
    }
}

static bool cg_extract_window_id(CFTypeRef value, CGWindowID *out_wid) {
    if (value == NULL || out_wid == NULL) {
        return false;
    }
    uintptr_t raw = (uintptr_t)value;
    if (raw <= 0xFFFFFFFFu) {
        if (raw == 0) {
            return false;
        }
        *out_wid = (CGWindowID)raw;
        return true;
    }
    if (CFGetTypeID(value) != CFNumberGetTypeID()) {
        return false;
    }
    int64_t w64 = 0;
    if (!CFNumberGetValue((CFNumberRef)value, kCFNumberSInt64Type, &w64) || w64 <= 0 ||
        w64 > 0xFFFFFFFFLL) {
        return false;
    }
    *out_wid = (CGWindowID)w64;
    return true;
}

static bool cg_is_desktop_element(CGSConnectionID cid, CGWindowID wid) {
    int level = 0;
    if (SLSGetWindowLevel(cid, (CGSWindowID)wid, &level) != 0) {
        return false;
    }
    return level <= CGWindowLevelForKey(kCGDesktopIconWindowLevelKey);
}

static bool cg_window_exists(CGSConnectionID cid, CGWindowID wid) {
    if (wid == kCGNullWindowID) {
        return false;
    }
    CGSConnectionID owner = 0;
    if (SLSGetWindowOwner(cid, (CGSWindowID)wid, &owner) == 0) {
        return true;
    }
    double b[4] = {0.0, 0.0, 0.0, 0.0};
    return SLSGetWindowBounds(cid, (CGSWindowID)wid, b) == 0;
}

static bool cg_window_is_onscreen(CGSConnectionID cid, CGWindowID wid) {
    if (wid == kCGNullWindowID) {
        return false;
    }
    CGSWindowID ids[256];
    int count = 0;
    if (SLSGetOnScreenWindowList(cid, 0, 256, ids, &count) != 0) {
        return false;
    }
    for (int i = 0; i < count; i++) {
        if (ids[i] == (CGSWindowID)wid) {
            return true;
        }
    }
    return false;
}

static CFStringRef copy_owner_name_for_pid(pid_t pid) {
    if (pid <= 0) {
        return NULL;
    }
    if (pid == getpid()) {
        const char *prog = getprogname();
        if (prog != NULL && prog[0] != '\0') {
            return CFStringCreateWithCString(NULL, prog, kCFStringEncodingUTF8);
        }
    }
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid};
    struct kinfo_proc kp;
    memset(&kp, 0, sizeof(kp));
    size_t len = sizeof(kp);
    if (sysctl(mib, 4, &kp, &len, NULL, 0) == 0 && len >= sizeof(kp) &&
        kp.kp_proc.p_comm[0] != '\0') {
        char comm[sizeof(kp.kp_proc.p_comm) + 1];
        memcpy(comm, kp.kp_proc.p_comm, sizeof(kp.kp_proc.p_comm));
        comm[sizeof(kp.kp_proc.p_comm)] = '\0';
        return CFStringCreateWithCString(NULL, comm, kCFStringEncodingUTF8);
    }
    return NULL;
}

static CFArrayRef window_ids(CGWindowListOption option, CGWindowID relativeToWindow) {
    /* On macOS, CGWindowListCreate returns a CFArray of raw CGWindowID values
     * cast to (const void *)(uintptr_t) with NULL callbacks (not CFNumberRef). */
    CFMutableArrayRef out = CFArrayCreateMutable(NULL, 0, NULL);
    if (out == NULL) {
        return NULL;
    }

    const bool want_onscreen = (option & kCGWindowListOptionOnScreenOnly) != 0;
    const bool want_above = (option & kCGWindowListOptionOnScreenAboveWindow) != 0;
    const bool want_below = (option & kCGWindowListOptionOnScreenBelowWindow) != 0;
    const bool want_inc = (option & kCGWindowListOptionIncludingWindow) != 0;
    const bool excl_desktop = (option & kCGWindowListExcludeDesktopElements) != 0;
    const bool only_relative = want_inc && !want_onscreen && !want_above && !want_below;

    CGSConnectionID cid = SLSMainConnectionID();

    if (only_relative) {
        if (relativeToWindow != kCGNullWindowID && cg_window_exists(cid, relativeToWindow) &&
            !(excl_desktop && cg_is_desktop_element(cid, relativeToWindow))) {
            CFArrayAppendValue(out, (const void *)(uintptr_t)relativeToWindow);
        }
        return out;
    }

    CGSWindowID ids[256];
    int count = 0;
    if (want_onscreen || want_above || want_below) {
        if (SLSGetOnScreenWindowList(cid, 0, 256, ids, &count) != 0 || count <= 0) {
            return out;
        }
    } else {
        if (SLSGetWindowList(cid, 0, 256, ids, &count) != 0 || count <= 0) {
            return out;
        }
    }

    if (want_above || want_below) {
        if (relativeToWindow == kCGNullWindowID) {
            return out;
        }
        int rel_idx = -1;
        for (int i = 0; i < count; i++) {
            if (ids[i] == (CGSWindowID)relativeToWindow) {
                rel_idx = i;
                break;
            }
        }
        if (rel_idx < 0) {
            return out;
        }
        for (int i = 0; i < count; i++) {
            bool match = false;
            if (want_above && i < rel_idx) {
                match = true;
            }
            if (want_below && i > rel_idx) {
                match = true;
            }
            if (want_inc && i == rel_idx) {
                match = true;
            }
            if (!match) {
                continue;
            }
            if (excl_desktop && cg_is_desktop_element(cid, (CGWindowID)ids[i])) {
                continue;
            }
            CFArrayAppendValue(out, (const void *)(uintptr_t)ids[i]);
        }
        return out;
    }

    for (int i = 0; i < count; i++) {
        if (excl_desktop && cg_is_desktop_element(cid, (CGWindowID)ids[i])) {
            continue;
        }
        CFArrayAppendValue(out, (const void *)(uintptr_t)ids[i]);
    }
    return out;
}

CFArrayRef CGWindowListCreate(CGWindowListOption option, CGWindowID relativeToWindow) {
    return window_ids(option, relativeToWindow);
}

static CFDictionaryRef window_description(CGWindowID wid, int onscreen_hint) {
    if (wid == kCGNullWindowID) {
        return NULL;
    }

    CGSConnectionID cid = SLSMainConnectionID();
    int level = 0;
    double b[4] = {0.0, 0.0, 0.0, 0.0};
    CGSConnectionID owner = 0;

    int bounds_rc = SLSGetWindowBounds(cid, (CGSWindowID)wid, b);
    int owner_rc = SLSGetWindowOwner(cid, (CGSWindowID)wid, &owner);
    if (bounds_rc != 0 && owner_rc != 0) {
        return NULL;
    }

    SLSGetWindowLevel(cid, (CGSWindowID)wid, &level);

    float alpha_f = 1.0f;
    double alpha = 1.0;
    if (SLSGetWindowAlpha(cid, (CGSWindowID)wid, &alpha_f) == 0 && isfinite(alpha_f)) {
        alpha = (double)alpha_f;
    }

    int sharing = 1; /* kCGWindowSharingReadOnly */
    int sls_sharing = 0;
    if (SLSGetWindowSharingState(cid, (CGSWindowID)wid, &sls_sharing) == 0 && sls_sharing > 0) {
        sharing = sls_sharing;
    }

    int32_t owner_pid = 0;
    if (owner_rc == 0 && owner != 0) {
        int sls_pid = 0;
        if (SLSConnectionGetPID(owner, &sls_pid) == 0 && sls_pid > 0) {
            owner_pid = (int32_t)sls_pid;
        } else {
            owner_pid = (int32_t)getpid();
        }
    }

    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                                         &kCFTypeDictionaryValueCallBacks);
    if (d == NULL) {
        return NULL;
    }

    dict_set_i32(d, kCGWindowNumber, (int32_t)wid);
    dict_set_i32(d, kCGWindowStoreType, 2); /* kCGBackingStoreBuffered */
    dict_set_i32(d, kCGWindowLayer, (int32_t)level);
    dict_set_i32(d, kCGWindowSharingState, (int32_t)sharing);
    dict_set_double(d, kCGWindowAlpha, alpha);
    dict_set_i32(d, kCGWindowOwnerPID, owner_pid);

    int64_t mem_usage = 0;
    if (isfinite(b[2]) && isfinite(b[3]) && b[2] > 0.0 && b[3] > 0.0) {
        mem_usage = (int64_t)ceil(b[2]) * (int64_t)ceil(b[3]) * 4LL;
    }
    dict_set_i64(d, kCGWindowMemoryUsage, mem_usage);

    bool is_onscreen = (onscreen_hint >= 0) ? (onscreen_hint != 0) : cg_window_is_onscreen(cid, wid);
    if (is_onscreen) {
        CFDictionarySetValue(d, kCGWindowIsOnscreen, kCFBooleanTrue);
    }

    CFDictionaryRef bd = CGRectCreateDictionaryRepresentation(CGRectMake(b[0], b[1], b[2], b[3]));
    if (bd != NULL) {
        CFDictionarySetValue(d, kCGWindowBounds, bd);
        CFRelease(bd);
    }

    CFStringRef owner_name = copy_owner_name_for_pid((pid_t)owner_pid);
    if (owner_name != NULL) {
        CFDictionarySetValue(d, kCGWindowOwnerName, owner_name);
        CFRelease(owner_name);
    }

    void *title_val = NULL;
    int title_rc = SLSCopyWindowProperty(cid, (CGSWindowID)wid, CFSTR("kCGSWindowTitle"),
                                         &title_val);
    if (title_rc == 0 && title_val != NULL &&
        CFGetTypeID((CFTypeRef)title_val) == CFStringGetTypeID()) {
        CFDictionarySetValue(d, kCGWindowName, (CFTypeRef)title_val);
    }
    /* Copy rule: SLSCopyWindowProperty returns an owned value on every
     * successful path; release it after the dictionary retains its own copy,
     * and also when it is not a CFString. */
    if (title_val != NULL) {
        CFRelease((CFTypeRef)title_val);
    }

    return d;
}

CFArrayRef CGWindowListCopyWindowInfo(CGWindowListOption option, CGWindowID relativeToWindow) {
    CFArrayRef ids = window_ids(option, relativeToWindow);
    if (ids == NULL) {
        return NULL;
    }
    CFIndex n = CFArrayGetCount(ids);
    CFMutableArrayRef out = CFArrayCreateMutable(NULL, n, &kCFTypeArrayCallBacks);
    if (out == NULL) {
        CFRelease(ids);
        return NULL;
    }
    int onscreen_hint =
        (option & (kCGWindowListOptionOnScreenOnly | kCGWindowListOptionOnScreenAboveWindow |
                   kCGWindowListOptionOnScreenBelowWindow)) != 0
            ? 1
            : -1;
    for (CFIndex i = 0; i < n; i++) {
        CGWindowID wid = kCGNullWindowID;
        if (!cg_extract_window_id(CFArrayGetValueAtIndex(ids, i), &wid)) {
            continue;
        }
        CFDictionaryRef desc = window_description(wid, onscreen_hint);
        if (desc != NULL) {
            CFArrayAppendValue(out, desc);
            CFRelease(desc);
        }
    }
    CFRelease(ids);
    return out;
}

CFArrayRef CGWindowListCreateDescriptionFromArray(CFArrayRef windowArray) {
    if (windowArray == NULL) {
        return NULL;
    }
    CFIndex n = CFArrayGetCount(windowArray);
    CFMutableArrayRef out = CFArrayCreateMutable(NULL, n, &kCFTypeArrayCallBacks);
    if (out == NULL) {
        return NULL;
    }
    for (CFIndex i = 0; i < n; i++) {
        CGWindowID wid = kCGNullWindowID;
        if (!cg_extract_window_id(CFArrayGetValueAtIndex(windowArray, i), &wid)) {
            continue;
        }
        CFDictionaryRef desc = window_description(wid, -1);
        if (desc != NULL) {
            CFArrayAppendValue(out, desc);
            CFRelease(desc);
        }
    }
    return out;
}

static CGRect cg_resolve_capture_bounds(CGRect screenBounds, CFArrayRef windowArray) {
    if (CGRectIsInfinite(screenBounds)) {
        CGRect disp = CGDisplayBounds(CGMainDisplayID());
        if (!CGRectIsEmpty(disp) && !CGRectIsNull(disp) && !CGRectIsInfinite(disp)) {
            return disp;
        }
        return CGRectMake(0.0, 0.0, 1024.0, 768.0);
    }

    bool use_window_union = CGRectIsNull(screenBounds);
    if (!use_window_union) {
        if (isnan(screenBounds.origin.x) || isnan(screenBounds.origin.y) ||
            isnan(screenBounds.size.width) || isnan(screenBounds.size.height) ||
            isinf(screenBounds.origin.x) || isinf(screenBounds.origin.y) ||
            isinf(screenBounds.size.width) || isinf(screenBounds.size.height)) {
            return CGRectNull;
        }

        CGRect std = CGRectStandardize(screenBounds);
        if (std.size.width > 0.0 && std.size.height > 0.0) {
            return std;
        }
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
            if (!cg_extract_window_id(CFArrayGetValueAtIndex(windowArray, i), &wid)) {
                continue;
            }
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
                                                 CGWindowImageOption imageOption) {
    if (CGRectIsNull(captureRect) || CGRectIsEmpty(captureRect) || CGRectIsInfinite(captureRect)) {
        return NULL;
    }
    if (captureRect.size.width <= 0.0 || captureRect.size.height <= 0.0) {
        return NULL;
    }

    double cw = ceil(captureRect.size.width);
    double ch = ceil(captureRect.size.height);
    if (cw < 1.0 || ch < 1.0 || cw > 16384.0 || ch > 16384.0) {
        return NULL;
    }

    size_t w = (size_t)cw;
    size_t h = (size_t)ch;
    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
    if (cs == NULL) {
        return NULL;
    }

    CGContextRef ctx =
        CGBitmapContextCreate(NULL, w, h, 8, w * 4, cs, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(cs);
    if (ctx == NULL) {
        return NULL;
    }

    if (imageOption & kCGWindowImageShouldBeOpaque) {
        CGContextSetRGBFillColor(ctx, 1.0, 1.0, 1.0, 1.0);
        CGContextFillRect(ctx, CGRectMake(0.0, 0.0, (CGFloat)w, (CGFloat)h));
    }

    CGImageRef image = CGBitmapContextCreateImage(ctx);
    CGContextRelease(ctx);
    return image;
}

CGImageRef CGWindowListCreateImage(CGRect screenBounds, CGWindowListOption listOption,
                                   CGWindowID windowID, CGWindowImageOption imageOption) {
    CFArrayRef ids = window_ids(listOption, windowID);
    CGRect bounds = cg_resolve_capture_bounds(screenBounds, ids);
    if (ids != NULL) {
        CFRelease(ids);
    }

    return cg_create_window_capture_image(bounds, imageOption);
}

CGImageRef CGWindowListCreateImageFromArray(CGRect screenBounds, CFArrayRef windowArray,
                                            CGWindowImageOption imageOption) {
    if (windowArray == NULL) {
        return NULL;
    }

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
