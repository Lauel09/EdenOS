/*
 * Copyright (C) 2024-2026 Zoe Knox <zoe@pixin.net>
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#import <mach/mach.h>
#import <sys/types.h>
#import <sys/ipc.h>
#import <sys/shm.h>
#import <sys/mman.h>
#import <CoreGraphics/CGDirectDisplay.h>
#import <CoreGraphics/CGError.h>
#import <ColorSync/ColorSync.h>
#import <Onyx2D/O2Context_builtin.h>
#import <CoreFoundation/CFMachPort.h>
#import <CoreFoundation/CFBundle.h>
#import <CoreFoundation/CFRuntime.h>
#import <WindowServer/message.h>
#import <WindowServer/rpc.h>
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
#include <stddef.h>
#include <pwd.h>
#include <stdlib.h>
#include <unistd.h>

const CFStringRef kCGDisplayStreamSourceRect = CFSTR("kCGDisplayStreamSourceRect");
const CFStringRef kCGDisplayStreamDestinationRect = CFSTR("kCGDisplayStreamDestinationRect");
const CFStringRef kCGDisplayStreamPreserveAspectRatio = CFSTR("kCGDisplayStreamPreserveAspectRatio");
const CFStringRef kCGDisplayStreamColorSpace = CFSTR("kCGDisplayStreamColorSpace");
const CFStringRef kCGDisplayStreamMinimumFrameTime = CFSTR("kCGDisplayStreamMinimumFrameTime");
const CFStringRef kCGDisplayStreamShowCursor = CFSTR("kCGDisplayStreamShowCursor");
const CFStringRef kCGDisplayStreamQueueDepth = CFSTR("kCGDisplayStreamQueueDepth");
const CFStringRef kCGDisplayStreamYCbCrMatrix = CFSTR("kCGDisplayStreamYCbCrMatrix");

const CFStringRef kCGDisplayStreamYCbCrMatrix_ITU_R_709_2 = CFSTR("kCGDisplayStreamYCbCrMatrix_ITU_R_709_2");
const CFStringRef kCGDisplayStreamYCbCrMatrix_ITU_R_601_4 = CFSTR("kCGDisplayStreamYCbCrMatrix_ITU_R_601_4");
const CFStringRef kCGDisplayStreamYCbCrMatrix_SMPTE_240M_1995 = CFSTR("kCGDisplayStreamYCbCrMatrix_SMPTE_240M_1995");

struct _CGDisplayConfig {
    struct _CGDisplayConfigInner *inner;
};

static struct CGDisplayStream {
    uintptr_t cfisa;
};

static struct CGDisplayStreamUpdate {
    uintptr_t cfisa;
};

// dictionary of display contexts
static CFMutableDictionaryRef __displayContexts = NULL;
static const CFDictionaryKeyCallBacks __CGDispCtxKeyCallback = {0}; // all NULL - use defaults
static const CFDictionaryValueCallBacks __CGDispCtxValCallback = {0}; // same

// SkyLight display query functions (CANON Phase 4D: CoreGraphics links
// SkyLight via upward_library; display queries no longer use rpc.h).
extern unsigned int SLMainDisplayID(void);
extern CGRect SLDisplayBounds(unsigned int display);
extern int SLSGetActiveDisplayList(unsigned int maxDisplays, void *list, unsigned int *count);
extern int SLSGetOnlineDisplayList(unsigned int maxDisplays, void *list, unsigned int *count);
extern bool SLDisplayIsMain(unsigned int display);
extern bool SLDisplayIsActive(unsigned int display);
extern bool SLDisplayIsOnline(unsigned int display);
extern int SLSGetDisplayBackingScaleFactor(unsigned int display, double *outScale);
extern int SLSSetDisplayMode(unsigned int display, unsigned int width, unsigned int height);
extern bool SLDisplayIsCaptured(unsigned int display);
extern int SLDisplayBitsPerPixel(unsigned int display);
extern int SLSMainConnectionID(void);
extern int SLSHideCursor(int cid);
extern int SLSShowCursor(int cid);
extern int SLDisplayUnitNumber(unsigned int display);
extern int SLDisplayVendorNumber(unsigned int display);
extern int SLDisplayModelNumber(unsigned int display);
extern int SLDisplaySerialNumber(unsigned int display);

/* Public IOKit display mode flag bits (IOGraphicsTypes.h) */
#define kCGDisplayModeValidFlag 0x00000001u
#define kCGDisplayModeSafeFlag 0x00000002u
#define kCGDisplayModeDefaultFlag 0x00000004u
#define kCGDisplayModeUsableForDesktopGUIFlag 0x02000000u

typedef struct __CGDisplayModeObj {
    CFRuntimeBase base;
    size_t width;
    size_t height;
    size_t pixelWidth;
    size_t pixelHeight;
    uint32_t depth;
    double refresh;
    uint32_t flags;
    int32_t ioDisplayModeID;
} CGDisplayModeObj;

static void cgDisplayModeFinalize(CFTypeRef cf) {
    (void)cf;
}

static const CFRuntimeClass kCGDisplayModeClass = {
    .version = 0,
    .className = "CGDisplayMode",
    .finalize = cgDisplayModeFinalize,
};

static CFTypeID sCGDisplayModeTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t sCGDisplayModeTypeOnce = PTHREAD_ONCE_INIT;

static void cgDisplayModeRegisterClass(void) {
    sCGDisplayModeTypeID = _CFRuntimeRegisterClass(&kCGDisplayModeClass);
}

CFTypeID CGDisplayModeGetTypeID(void) {
    pthread_once(&sCGDisplayModeTypeOnce, cgDisplayModeRegisterClass);
    return sCGDisplayModeTypeID;
}

static int32_t cgDisplayModeIDForSize(size_t width, size_t height) {
    int32_t modeID = (int32_t)(((width & 0x3FFFu) << 16) | (height & 0xFFFFu));
    return (modeID != 0) ? modeID : 1;
}

static CGDisplayModeRef cgDisplayModeCreateWithPixels(size_t width, size_t height,
                                                      size_t pixelWidth, size_t pixelHeight,
                                                      uint32_t depth, double refresh,
                                                      uint32_t flags) {
    if (width == 0 || height == 0) {
        return NULL;
    }
    CFTypeID typeID = CGDisplayModeGetTypeID();
    if (typeID == _kCFRuntimeNotATypeID) {
        return NULL;
    }
    CGDisplayModeObj *mode = (CGDisplayModeObj *)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, typeID, sizeof(CGDisplayModeObj) - sizeof(CFRuntimeBase), NULL);
    if (mode == NULL) {
        return NULL;
    }
    if (pixelWidth < width) {
        pixelWidth = width;
    }
    if (pixelHeight < height) {
        pixelHeight = height;
    }
    mode->width = width;
    mode->height = height;
    mode->pixelWidth = pixelWidth;
    mode->pixelHeight = pixelHeight;
    mode->depth = depth;
    mode->refresh = refresh;
    mode->flags = flags;
    mode->ioDisplayModeID = cgDisplayModeIDForSize(width, height);
    return (CGDisplayModeRef)mode;
}

static CGDisplayModeRef cgDisplayModeCreate(size_t width, size_t height, double scale,
                                            uint32_t depth, double refresh, uint32_t flags) {
    if (!isfinite(scale) || scale <= 0.0) {
        scale = 1.0;
    }
    size_t pixelWidth = (size_t)llround((double)width * scale);
    size_t pixelHeight = (size_t)llround((double)height * scale);
    return cgDisplayModeCreateWithPixels(width, height, pixelWidth, pixelHeight, depth, refresh,
                                         flags);
}

// make a RPC to WindowServer with optional reply (legacy non-display paths)
kern_return_t _windowServerRPC(void *data, size_t len, void *replyBuf, int *replyLen);

#define CG_MAX_DISPLAYS 32

static uint32_t cgOnlineDisplayList(CGDirectDisplayID displays[CG_MAX_DISPLAYS]) {
    uint32_t count = 0;
    if (SLSGetOnlineDisplayList(CG_MAX_DISPLAYS, displays, &count) != kCGErrorSuccess) {
        count = 0;
    }
    if (count > CG_MAX_DISPLAYS) {
        count = CG_MAX_DISPLAYS;
    }
    if (count == 0) {
        CGDirectDisplayID mainID = (CGDirectDisplayID)SLMainDisplayID();
        if (mainID != kCGNullDirectDisplay && SLDisplayIsOnline((unsigned int)mainID)) {
            displays[0] = mainID;
            count = 1;
        }
    }
    return count;
}

static uint32_t cgActiveDisplayList(CGDirectDisplayID displays[CG_MAX_DISPLAYS]) {
    uint32_t count = 0;
    if (SLSGetActiveDisplayList(CG_MAX_DISPLAYS, displays, &count) != kCGErrorSuccess) {
        count = 0;
    }
    if (count > CG_MAX_DISPLAYS) {
        count = CG_MAX_DISPLAYS;
    }
    if (count == 0) {
        CGDirectDisplayID mainID = (CGDirectDisplayID)SLMainDisplayID();
        if (mainID != kCGNullDirectDisplay && SLDisplayIsActive((unsigned int)mainID)) {
            displays[0] = mainID;
            count = 1;
        }
    }
    return count;
}

static int cgOnlineDisplayIndex(CGDirectDisplayID display) {
    if (display == kCGNullDirectDisplay) {
        return -1;
    }
    CGDirectDisplayID list[CG_MAX_DISPLAYS];
    uint32_t count = cgOnlineDisplayList(list);
    for (uint32_t i = 0; i < count; i++) {
        if (list[i] == display) {
            return (int)i;
        }
    }
    return -1;
}

// Finding displays -- backed by SkyLight (/dev/fb runtime geometry)
CGDirectDisplayID CGMainDisplayID(void) {
    return (CGDirectDisplayID)SLMainDisplayID();
}

CGError CGGetDisplayList(uint32_t code, uint32_t maxDisplays, CGDirectDisplayID *displays, uint32_t *displayCount) {
    if(displayCount == NULL)
        return kCGErrorIllegalArgument;
    struct wsRPCBase data = { code, 0 };
    /* host probe (X2-display-probe.c): maxDisplays == 0 returns success and
     * still publishes the display count.  Keep at least one slot in the RPC
     * reply buffer so WindowServer does not reject the undersized reply. */
    int slots = (maxDisplays > 0) ? (int)maxDisplays : 1;
    int replyLen = sizeof(data) + sizeof(CGDirectDisplayID)*slots;
    uint8_t *replyBuf = (uint8_t *)malloc(replyLen);

    if(replyBuf == NULL)
        return kCGErrorFailure;

    _windowServerRPC(&data, sizeof(data), replyBuf, &replyLen);
    if(replyLen < 0) {
        free(replyBuf);
        return kCGErrorFailure;
    }

    memcpy(&data, replyBuf, sizeof(data));
    uint32_t *list = (uint32_t *)(replyBuf + sizeof(data));

    int total = data.len / sizeof(CGDirectDisplayID);
    int count = total;
    if(maxDisplays < count)
        count = maxDisplays;

    if(displays != NULL) {
        for(int i = 0; i < count; i++)
            displays[i] = list[i];
    }
    /* Apple reports the display count even when the caller supplies no
     * storage (maxDisplays == 0); do not clamp it to zero. */
    *displayCount = (uint32_t)((maxDisplays == 0) ? total : count);

    free(replyBuf);
    return kCGErrorSuccess;
}

CGError CGGetOnlineDisplayList(uint32_t maxDisplays, CGDirectDisplayID *onlineDisplays, uint32_t *displayCount) {
    return (CGError)SLSGetOnlineDisplayList(maxDisplays, onlineDisplays, displayCount);
}

CGError CGGetActiveDisplayList(uint32_t maxDisplays, CGDirectDisplayID *activeDisplays, uint32_t *displayCount) {
    return (CGError)SLSGetActiveDisplayList(maxDisplays, activeDisplays, displayCount);
}

CGError CGGetDisplaysWithOpenGLDisplayMask(CGOpenGLDisplayMask mask, uint32_t maxDisplays,
                                           CGDirectDisplayID *displays,
                                           uint32_t *matchingDisplayCount) {
    CGDirectDisplayID list[CG_MAX_DISPLAYS];
    uint32_t count = cgOnlineDisplayList(list);
    uint32_t matched = 0;

    for (uint32_t i = 0; i < count; i++) {
        CGOpenGLDisplayMask bit = (CGOpenGLDisplayMask)(1u << i);
        if ((mask & bit) != 0) {
            if (displays != NULL && maxDisplays > 0 && matched < maxDisplays) {
                displays[matched] = list[i];
            }
            matched++;
        }
    }

    if (matchingDisplayCount != NULL) {
        if (displays != NULL && maxDisplays > 0 && matched > maxDisplays) {
            *matchingDisplayCount = maxDisplays;
        } else {
            *matchingDisplayCount = matched;
        }
    }
    return kCGErrorSuccess;
}

CGError CGGetDisplaysWithPoint(CGPoint point, uint32_t maxDisplays, CGDirectDisplayID *displays,
                               uint32_t *matchingDisplayCount) {
    CGDirectDisplayID list[CG_MAX_DISPLAYS];
    uint32_t count = cgActiveDisplayList(list);
    uint32_t matched = 0;

    for (uint32_t i = 0; i < count; i++) {
        CGRect bounds = SLDisplayBounds((unsigned int)list[i]);
        if (!CGRectIsEmpty(bounds) && CGRectContainsPoint(bounds, point)) {
            if (displays != NULL && maxDisplays > 0 && matched < maxDisplays) {
                displays[matched] = list[i];
            }
            matched++;
        }
    }

    if (matchingDisplayCount != NULL) {
        if (displays != NULL && maxDisplays > 0 && matched > maxDisplays) {
            *matchingDisplayCount = maxDisplays;
        } else {
            *matchingDisplayCount = matched;
        }
    }
    return kCGErrorSuccess;
}

CGError CGGetDisplaysWithRect(CGRect rect, uint32_t maxDisplays, CGDirectDisplayID *displays,
                              uint32_t *matchingDisplayCount) {
    if (CGRectIsNull(rect)) {
        if (matchingDisplayCount != NULL) {
            *matchingDisplayCount = 0;
        }
        return kCGErrorSuccess;
    }

    CGDirectDisplayID list[CG_MAX_DISPLAYS];
    uint32_t count = cgActiveDisplayList(list);
    uint32_t matched = 0;
    CGRect stdRect = CGRectStandardize(rect);

    for (uint32_t i = 0; i < count; i++) {
        CGRect bounds = SLDisplayBounds((unsigned int)list[i]);
        if (CGRectIsEmpty(bounds)) {
            continue;
        }
        bool hit = CGRectIsEmpty(stdRect) ? CGRectContainsPoint(bounds, stdRect.origin)
                                          : CGRectIntersectsRect(bounds, stdRect);
        if (hit) {
            if (displays != NULL && maxDisplays > 0 && matched < maxDisplays) {
                displays[matched] = list[i];
            }
            matched++;
        }
    }

    if (matchingDisplayCount != NULL) {
        if (displays != NULL && maxDisplays > 0 && matched > maxDisplays) {
            *matchingDisplayCount = maxDisplays;
        } else {
            *matchingDisplayCount = matched;
        }
    }
    return kCGErrorSuccess;
}

CGDirectDisplayID CGOpenGLDisplayMaskToDisplayID(CGOpenGLDisplayMask mask) {
    if (mask == 0) {
        return kCGNullDirectDisplay;
    }
    CGDirectDisplayID list[CG_MAX_DISPLAYS];
    uint32_t count = cgOnlineDisplayList(list);
    for (uint32_t i = 0; i < count; i++) {
        if ((mask & (CGOpenGLDisplayMask)(1u << i)) != 0) {
            return list[i];
        }
    }
    return kCGNullDirectDisplay;
}

CGOpenGLDisplayMask CGDisplayIDToOpenGLDisplayMask(CGDirectDisplayID display) {
    if (display == kCGNullDirectDisplay) {
        display = CGMainDisplayID();
    }
    int idx = cgOnlineDisplayIndex(display);
    if (idx < 0 || idx >= CG_MAX_DISPLAYS) {
        return 0;
    }
    return (CGOpenGLDisplayMask)(1u << (uint32_t)idx);
}

// Capturing and Releasing Displays
CGError CGDisplayCapture(CGDirectDisplayID display) {
    return CGDisplayCaptureWithOptions(display, kCGCaptureNoOptions);
}

CGError CGDisplayCaptureWithOptions(CGDirectDisplayID display, CGCaptureOptions options) {
    struct wsRPCSimple data = { kCGDisplayCaptureWithOptions, 8 };
    data.val1 = display;
    data.val2 = options;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return data.val1;
    return kCGErrorFailure;
}

CGError CGDisplayRelease(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplayRelease, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS) {
        if(__displayContexts != NULL) {
            CGContextRef ctx = CFDictionaryGetValue(__displayContexts, [NSNumber numberWithInt:display]);
            if(ctx) {
                void *buffer = [[ctx surface] pixelBytes];
                buffer -= 6*sizeof(int);
                shmdt(buffer);
                CGContextRelease(ctx);
                CFDictionaryRemoveValue(__displayContexts, [NSNumber numberWithInt:display]);
            }
        }
        return data.val1;
    }
    return kCGErrorFailure;
}

CGError CGCaptureAllDisplays(void) {
    return CGCaptureAllDisplaysWithOptions(kCGCaptureNoOptions);
}

CGError CGCaptureAllDisplaysWithOptions(CGCaptureOptions options) {
    struct wsRPCSimple data = { kCGCaptureAllDisplaysWithOptions, 0 };
    data.val1 = options;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return data.val1;
    return kCGErrorFailure;
}

CGError CGReleaseAllDisplays(void) {
    struct wsRPCSimple data = { kCGReleaseAllDisplays, 0 };
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS) {
        if(__displayContexts != NULL) {
            int count = CFDictionaryGetCount(__displayContexts);
            NSNumber *keys[count];
            CGContextRef vals[count];
            CFDictionaryGetKeysAndValues(__displayContexts, &keys, &vals);
            for(int i = 0; i < count; ++i) {
                CGContextRef ctx = vals[i];
                void *buffer = [[ctx surface] pixelBytes];
                buffer -= 6*sizeof(int);
                shmdt(buffer);
                CGContextRelease(ctx);
            }
            CFDictionaryRemoveAllValues(__displayContexts);
        }
        return data.val1;
    }
    return kCGErrorFailure;
}

CGWindowID CGShieldingWindowID(CGDirectDisplayID display) {
    // Not implemented
    return 0;
}

CGWindowLevel CGShieldingWindowLevel(void) {
    // Not implemented
    return 0;
}

CGContextRef CGDisplayGetDrawingContext(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplayGetDrawingContext, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS) {
        if(data.val1 == 0)
            return NULL; // display is not captured
        void *p = shmat(data.val1, NULL, 0);
        if((void *)-1 == p)
            return NULL;
        intptr_t *q = (intptr_t *)p;
        int width = q[0];
        int height = q[1];
        int format = q[2];

        CGContextRef ctx = (CGContextRef)[[[O2Context_builtin alloc]
            initWithBytes:(p+sizeof(int)*6) width:width height:height
            bitsPerComponent:8 bytesPerRow:width*4 colorSpace:CGColorSpaceCreateDeviceRGB()
            bitmapInfo:format releaseCallback:NULL releaseInfo:NULL] retain];

        // cache it so we can release later. we support up to 8 captured displays
        if(__displayContexts == NULL) 
            __displayContexts = CFDictionaryCreateMutable(NULL, 8, &__CGDispCtxKeyCallback, &__CGDispCtxValCallback);
        CFDictionarySetValue(__displayContexts, [NSNumber numberWithInt:display], ctx);
        return ctx;
    }
    return NULL;
}

// Creating Images from the Display
CGImageRef CGDisplayCreateImage(CGDirectDisplayID display) {
    CGRect rect = CGDisplayBounds(display);
    return CGDisplayCreateImageForRect(display, rect);
}

CGImageRef CGDisplayCreateImageForRect(CGDirectDisplayID display, CGRect rect) {
    struct wsRPCSimple data = { {kCGDisplayCreateImageForRect, 12} };
    data.val1 = display;
    // convert floats to int
    int x = rect.origin.x;
    int y = rect.origin.y;
    int w = rect.size.width;
    int h = rect.size.height;
    // and pack them
    data.val2 = (x << 16) | y;
    data.val3 = (w << 16) | h;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS) {
        if(data.val1 == 0)
            return NULL;
        uint8_t *p = shmat(data.val1, NULL, 0);
        CFDataRef cfd = CFDataCreate(NULL, p, h*w*4);
        shmctl(data.val1, IPC_RMID, 0);
        shmdt(p);
        CGDataProviderRef d = CGDataProviderCreateWithCFData(cfd);
        CFRelease(cfd);
        CGImageRef img = CGImageCreate(w, h, 8, 32, w*4, CGColorSpaceCreateDeviceRGB(),
            kCGBitmapByteOrderDefault|kCGImageAlphaPremultipliedFirst, d, NULL, 0, kCGRenderingIntentDefault);
        CFRelease(d);
        return img;
    }
    return NULL;
}

// Configuring Displays
CGError CGBeginDisplayConfiguration(CGDisplayConfigRef *config) {
    if(config == NULL)
        return kCGErrorIllegalArgument;

    *config = calloc(sizeof(struct _CGDisplayConfig), 1);
    if(*config == NULL)
        return kCGErrorFailure;

    (*config)->inner = calloc(sizeof(struct _CGDisplayConfigInner), 1);
    if((*config)->inner == NULL) {
        free(*config);
        return kCGErrorFailure;
    }

    (*config)->inner->length = sizeof(struct _CGDisplayConfigInner);
    return kCGErrorSuccess;
}

CGError CGCancelDisplayConfiguration(CGDisplayConfigRef config) {
    if(config == NULL)
        return kCGErrorIllegalArgument;
    free(config->inner);
    free(config);
    return kCGErrorSuccess;
}

CGError CGCompleteDisplayConfiguration(CGDisplayConfigRef config, CGConfigureOption option) {
    if(config == NULL || config->inner == NULL)
        return kCGErrorIllegalArgument;

    config->inner->rpc.code = kCGCompleteDisplayConfiguration;
    config->inner->rpc.len = config->inner->length - sizeof(config->inner->rpc); // trailing data length
    config->inner->option = option;

    struct wsRPCSimple reply = {0};
    int len = sizeof(reply);

    kern_return_t ret = _windowServerRPC(config->inner, config->inner->length, &reply, &len);
    free(config->inner);
    free(config);

    if(ret == KERN_SUCCESS)
        return reply.val1;
    return kCGErrorFailure;
}

CGError CGConfigureDisplayMirrorOfDisplay(CGDisplayConfigRef config, CGDirectDisplayID display, CGDirectDisplayID primary) {
    if(config == NULL || config->inner == NULL || display == kCGNullDirectDisplay)
        return kCGErrorIllegalArgument;

    void *_inner = realloc(config->inner, config->inner->length + sizeof(struct _CGDispCfgMirror));
    if(_inner == NULL)
        return kCGErrorFailure;
    config->inner = _inner;
    struct _CGDispCfgMirror *op = ((char *)config->inner + config->inner->length); 
    op->opcode = CGDISPCFG_MIRROR;
    op->display = display;
    op->primary = primary;
    config->inner->length += sizeof(struct _CGDispCfgMirror);
    return kCGErrorSuccess;
}

CGError CGConfigureDisplayOrigin(CGDisplayConfigRef config, CGDirectDisplayID display, int32_t x, int32_t y) {
    if(config == NULL || config->inner == NULL || display == kCGNullDirectDisplay)
        return kCGErrorIllegalArgument;

    void *_inner = realloc(config->inner, config->inner->length + sizeof(struct _CGDispCfgOrigin));
    if(_inner == NULL)
        return kCGErrorFailure;
    config->inner = _inner;
    struct _CGDispCfgOrigin *op = ((char *)config->inner + config->inner->length);
    op->opcode = CGDISPCFG_ORIGIN;
    op->display = display;
    op->x = x;
    op->y = y;
    config->inner->length += sizeof(struct _CGDispCfgOrigin);
    return kCGErrorSuccess;
}

void CGRestorePermanentDisplayConfiguration(void) {
    struct wsRPCBase data = { kCGRestorePermanentDisplayConfiguration, 0 };
    _windowServerRPC(&data, sizeof(data), NULL, NULL);
}

CGError CGConfigureDisplayStereoOperation(CGDisplayConfigRef config, CGDirectDisplayID display, boolean_t stereo, boolean_t forceBlueLine) {
    return kCGErrorFailure; // not implemented
}

CGError CGDisplaySetStereoOperation(CGDirectDisplayID display, boolean_t stereo, boolean_t forceBlueLine, CGConfigureOption option) {
    return kCGErrorFailure; // not implemented
}

CGError CGConfigureDisplayMode(CGDisplayConfigRef config, CGDirectDisplayID display, CGDisplayModeRef mode) {
    if (config == NULL || display == kCGNullDirectDisplay || mode == NULL) {
        return kCGErrorIllegalArgument;
    }
    return CGConfigureDisplayWithDisplayMode(config, display, mode, NULL);
}

CFDictionaryRef CGDisplayBestModeForParametersAndRefreshRate(CGDirectDisplayID display,
                                                             size_t bitsPerPixel,
                                                             size_t width,
                                                             size_t height,
                                                             double refreshRate,
                                                             boolean_t *outExactMatch) {
    if (outExactMatch != NULL) {
        *outExactMatch = false;
    }
    CFArrayRef modes = CGDisplayCopyAllDisplayModes(display, NULL);
    if (modes == NULL) {
        return NULL;
    }
    CFIndex count = CFArrayGetCount(modes);
    if (count == 0) {
        CFRelease(modes);
        return NULL;
    }
    CFIndex bestIndex = 0;
    double bestScore = -1e300;
    bool bestExact = false;
    double requestArea = (double)width * (double)height;
    for (CFIndex i = 0; i < count; i++) {
        const CGDisplayModeObj *m =
            (const CGDisplayModeObj *)CFArrayGetValueAtIndex(modes, i);
        if (m == NULL) continue;
        bool dimsExact = ((size_t)m->width == width && (size_t)m->height == height) ||
                         ((size_t)m->pixelWidth == width && (size_t)m->pixelHeight == height);
        bool bppExact = (bitsPerPixel == 0 || (size_t)m->depth == bitsPerPixel);
        bool refreshExact = (refreshRate <= 0.0 || fabs(m->refresh - refreshRate) < 0.5);
        double area = (double)m->width * (double)m->height;
        double score = 0.0;
        if (bppExact) score += 100000.0;
        if (dimsExact) score += 50000.0;
        if (refreshExact) score += 1000.0;
        score -= fabs(area - requestArea) / 1000.0;
        bool exact = dimsExact && bppExact && refreshExact;
        if (score > bestScore) {
            bestScore = score;
            bestIndex = i;
            bestExact = exact;
        }
    }
    const CGDisplayModeObj *m =
        (const CGDisplayModeObj *)CFArrayGetValueAtIndex(modes, bestIndex);
    if (outExactMatch != NULL) {
        *outExactMatch = bestExact ? true : false;
    }
    int32_t mwidth = (int32_t)m->width;
    int32_t mheight = (int32_t)m->height;
    int32_t mbpp = (int32_t)m->depth;
    double mrefresh = m->refresh;
    int32_t mmode = m->ioDisplayModeID;
    CFNumberRef nwidth = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &mwidth);
    CFNumberRef nheight = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &mheight);
    CFNumberRef nbpp = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &mbpp);
    CFNumberRef nrefresh = CFNumberCreate(kCFAllocatorDefault, kCFNumberDoubleType, &mrefresh);
    CFNumberRef nmode = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &mmode);
    const void *keys[5] = { CFSTR("Width"), CFSTR("Height"), CFSTR("BitsPerPixel"),
                            CFSTR("RefreshRate"), CFSTR("Mode") };
    const void *vals[5] = { nwidth, nheight, nbpp, nrefresh, nmode };
    CFDictionaryRef dict = NULL;
    if (nwidth && nheight && nbpp && nrefresh && nmode) {
        dict = CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 5,
                                  &kCFTypeDictionaryKeyCallBacks,
                                  &kCFTypeDictionaryValueCallBacks);
    }
    if (nwidth) CFRelease(nwidth);
    if (nheight) CFRelease(nheight);
    if (nbpp) CFRelease(nbpp);
    if (nrefresh) CFRelease(nrefresh);
    if (nmode) CFRelease(nmode);
    CFRelease(modes);
    return dict;
}

CGError CGConfigureDisplayWithDisplayMode(CGDisplayConfigRef config, CGDirectDisplayID display, CGDisplayModeRef mode, CFDictionaryRef options) {
    (void)options;
    if (config == NULL || config->inner == NULL || display == kCGNullDirectDisplay || mode == NULL) {
        return kCGErrorIllegalArgument;
    }

    const CGDisplayModeObj *m = (const CGDisplayModeObj *)mode;
    struct _CGDispCfgMode op = {
        .opcode = CGDISPCFG_MODE,
        .display = display,
    };
    op.mode.refcount = 1;
    op.mode.width = (uint32_t)m->width;
    op.mode.height = (uint32_t)m->height;
    op.mode.depth = m->depth;
    op.mode.refresh = (float)m->refresh;
    op.mode.flags = m->flags;

    void *_inner = realloc(config->inner, config->inner->length + sizeof(op));
    if(_inner == NULL)
        return kCGErrorFailure;
    config->inner = _inner;
    memcpy((char *)config->inner + config->inner->length, &op, sizeof(op));
    config->inner->length += sizeof(op);
    return kCGErrorSuccess;
}

// Getting the Display Configuration
CGColorSpaceRef CGDisplayCopyColorSpace(CGDirectDisplayID display) {
    if (display == kCGNullDirectDisplay) {
        display = CGMainDisplayID();
    }
    if (display != kCGNullDirectDisplay && SLDisplayIsOnline((unsigned int)display)) {
        ColorSyncProfileRef prof = ColorSyncProfileCreateWithDisplayID((uint32_t)display);
        if (prof != NULL) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithColorSyncProfile(prof, NULL);
            CFRelease(prof);
            if (cs != NULL) {
                return cs;
            }
        }
    }
    /* Host macOS returns a valid RGB fallback color space even for invalid/offline displays. */
    CGColorSpaceRef srgb = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (srgb != NULL) {
        return srgb;
    }
    return CGColorSpaceCreateDeviceRGB();
}

boolean_t CGDisplayIsActive(CGDirectDisplayID display) {
    return SLDisplayIsActive((unsigned int)display) ? TRUE : FALSE;
}

boolean_t CGDisplayIsAlwaysInMirrorSet(CGDirectDisplayID display) {
    (void)display;
    return FALSE;
}

boolean_t CGDisplayIsAsleep(CGDirectDisplayID display) {
    (void)display;
    return FALSE;
}

boolean_t CGDisplayIsBuiltin(CGDirectDisplayID display) {
    (void)display;
    return FALSE;
}

boolean_t CGDisplayIsInHWMirrorSet(CGDirectDisplayID display) {
    (void)display;
    return FALSE;
}

boolean_t CGDisplayIsInMirrorSet(CGDirectDisplayID display) {
    (void)display;
    return FALSE;
}

boolean_t CGDisplayIsMain(CGDirectDisplayID display) {
    return SLDisplayIsMain((unsigned int)display) ? TRUE : FALSE;
}

boolean_t CGDisplayIsOnline(CGDirectDisplayID display) {
    return SLDisplayIsOnline((unsigned int)display) ? TRUE : FALSE;
}

boolean_t CGDisplayIsStereo(CGDirectDisplayID display) {
    (void)display;
    return FALSE; // not implemented
}

CGDirectDisplayID CGDisplayMirrorsDisplay(CGDirectDisplayID display) {
    (void)display;
    return kCGNullDirectDisplay;
}

uint32_t CGDisplayModelNumber(CGDirectDisplayID display) {
    return (uint32_t)SLDisplayModelNumber((unsigned int)display);
}

CGDirectDisplayID CGDisplayPrimaryDisplay(CGDirectDisplayID display) {
    if (display == kCGNullDirectDisplay) {
        return kCGNullDirectDisplay;
    }
    if (!SLDisplayIsOnline((unsigned int)display)) {
        return 0xFFFFFFFFu;
    }
    return display;
}

double CGDisplayRotation(CGDirectDisplayID display) {
    (void)display;
    return 0.0;
}

CGSize CGDisplayScreenSize(CGDirectDisplayID display) {
    if (display == kCGNullDirectDisplay) {
        display = CGMainDisplayID();
    }
    if (display == kCGNullDirectDisplay || !SLDisplayIsOnline((unsigned int)display)) {
        return CGSizeZero;
    }
    CGRect bounds = SLDisplayBounds((unsigned int)display);
    if (bounds.size.width <= 0.0 || bounds.size.height <= 0.0) {
        return CGSizeZero;
    }
    /* Derive physical dimensions in millimeters at standard 96 DPI (25.4 mm/in). */
    const double mmPerPixel = 25.4 / 96.0;
    return CGSizeMake(bounds.size.width * mmPerPixel, bounds.size.height * mmPerPixel);
}

uint32_t CGDisplaySerialNumber(CGDirectDisplayID display) {
    return (uint32_t)SLDisplaySerialNumber((unsigned int)display);
}

uint32_t CGDisplayUnitNumber(CGDirectDisplayID display) {
    return (uint32_t)SLDisplayUnitNumber((unsigned int)display);
}

boolean_t CGDisplayUsesOpenGLAcceleration(CGDirectDisplayID display) {
    (void)display;
    return FALSE; // FIXME: implement with Quartz Extreme
}

bool CGDisplayUsesForceToGray(void) {
    return false;
}

typedef id (*CGMetalCreateDefaultDeviceFn)(void);
static CGMetalCreateDefaultDeviceFn sMetalCreateDefaultDevice = NULL;
static pthread_once_t sMetalResolveOnce = PTHREAD_ONCE_INIT;

static void cgResolveMetalCreateDefaultDevice(void) {
    void *h = dlopen("/System/Library/Frameworks/Metal.framework/Versions/A/Metal", RTLD_LAZY);
    if (h != NULL)
        sMetalCreateDefaultDevice = (CGMetalCreateDefaultDeviceFn)dlsym(h, "MTLCreateSystemDefaultDevice");
}

id CGDirectDisplayCopyCurrentMetalDevice(CGDirectDisplayID display) {
    /* On macOS, kCGNullDirectDisplay (0) resolves to the main/default display's
     * Metal device, whereas invalid non-zero display IDs return nil. */
    if (display == kCGNullDirectDisplay)
        display = CGMainDisplayID();
    if (display == kCGNullDirectDisplay || !CGDisplayIsActive(display))
        return nil;
    pthread_once(&sMetalResolveOnce, cgResolveMetalCreateDefaultDevice);
    if (sMetalCreateDefaultDevice == NULL)
        return nil;
    return sMetalCreateDefaultDevice();
}

uint32_t CGDisplayVendorNumber(CGDirectDisplayID display) {
    return (uint32_t)SLDisplayVendorNumber((unsigned int)display);
}

// Registering for Notification of Config Changes
typedef struct {
    CGDisplayReconfigurationCallBack callback;
    void *userInfo;
} CGReconfigCallbackEntry;

static pthread_mutex_t sReconfigLock = PTHREAD_MUTEX_INITIALIZER;
static CGReconfigCallbackEntry *sReconfigCallbacks = NULL;
static size_t sReconfigCount = 0;
static size_t sReconfigCapacity = 0;

static void cgFireReconfigurationCallbacks(CGDirectDisplayID display,
                                           CGDisplayChangeSummaryFlags flags) {
    CGReconfigCallbackEntry stackBuf[32];
    CGReconfigCallbackEntry *snapshot = stackBuf;
    size_t count = 0;

    pthread_mutex_lock(&sReconfigLock);
    count = sReconfigCount;
    if (count > 0) {
        if (count > 32) {
            snapshot = (CGReconfigCallbackEntry *)malloc(count * sizeof(CGReconfigCallbackEntry));
            if (snapshot == NULL) {
                pthread_mutex_unlock(&sReconfigLock);
                return;
            }
        }
        memcpy(snapshot, sReconfigCallbacks, count * sizeof(CGReconfigCallbackEntry));
    }
    pthread_mutex_unlock(&sReconfigLock);

    for (size_t i = 0; i < count; i++) {
        if (snapshot[i].callback != NULL) {
            snapshot[i].callback(display, flags, snapshot[i].userInfo);
        }
    }

    if (snapshot != stackBuf) {
        free(snapshot);
    }
}

CGError CGDisplayRegisterReconfigurationCallback(CGDisplayReconfigurationCallBack callback,
                                                 void *userInfo) {
    if (callback == NULL) {
        return kCGErrorIllegalArgument;
    }

    pthread_mutex_lock(&sReconfigLock);
    for (size_t i = 0; i < sReconfigCount; i++) {
        if (sReconfigCallbacks[i].callback == callback &&
            sReconfigCallbacks[i].userInfo == userInfo) {
            pthread_mutex_unlock(&sReconfigLock);
            return kCGErrorSuccess;
        }
    }
    if (sReconfigCount == sReconfigCapacity) {
        size_t nextCap = (sReconfigCapacity == 0) ? 8 : (sReconfigCapacity * 2);
        CGReconfigCallbackEntry *grown = (CGReconfigCallbackEntry *)realloc(
            sReconfigCallbacks, nextCap * sizeof(CGReconfigCallbackEntry));
        if (grown == NULL) {
            pthread_mutex_unlock(&sReconfigLock);
            return kCGErrorFailure;
        }
        sReconfigCallbacks = grown;
        sReconfigCapacity = nextCap;
    }
    sReconfigCallbacks[sReconfigCount].callback = callback;
    sReconfigCallbacks[sReconfigCount].userInfo = userInfo;
    sReconfigCount++;
    pthread_mutex_unlock(&sReconfigLock);
    return kCGErrorSuccess;
}

CGError CGDisplayRemoveReconfigurationCallback(CGDisplayReconfigurationCallBack callback,
                                               void *userInfo) {
    /* Verified on host macOS: removing NULL or an absent (callback, userInfo)
     * pair returns kCGErrorSuccess (0). */
    if (callback == NULL) {
        return kCGErrorSuccess;
    }

    pthread_mutex_lock(&sReconfigLock);
    for (size_t i = 0; i < sReconfigCount; i++) {
        if (sReconfigCallbacks[i].callback == callback &&
            sReconfigCallbacks[i].userInfo == userInfo) {
            size_t tail = sReconfigCount - i - 1;
            if (tail > 0) {
                memmove(&sReconfigCallbacks[i], &sReconfigCallbacks[i + 1],
                        tail * sizeof(CGReconfigCallbackEntry));
            }
            sReconfigCount--;
            break;
        }
    }
    pthread_mutex_unlock(&sReconfigLock);
    return kCGErrorSuccess;
}

// Retrieving Display Parameters -- backed by SkyLight (/dev/fb runtime geometry)
CGRect CGDisplayBounds(CGDirectDisplayID display) {
    return SLDisplayBounds((unsigned int)display);
}

size_t CGDisplayPixelsHigh(CGDirectDisplayID display) {
    CGRect rect = CGDisplayBounds(display);
    return rect.size.height;
}

size_t CGDisplayPixelsWide(CGDirectDisplayID display) {
    CGRect rect = CGDisplayBounds(display);
    return rect.size.width;
}

// Creating and Managing Display Modes -- backed by SkyLight
CGDisplayModeRef CGDisplayCopyDisplayMode(CGDirectDisplayID display) {
    if (display == kCGNullDirectDisplay) {
        display = CGMainDisplayID();
    }
    if (display == kCGNullDirectDisplay || !SLDisplayIsOnline((unsigned int)display)) {
        return NULL;
    }
    CGRect bounds = SLDisplayBounds((unsigned int)display);
    if (bounds.size.width <= 0.0 || bounds.size.height <= 0.0) {
        return NULL;
    }
    double scale = 1.0;
    if (SLSGetDisplayBackingScaleFactor((unsigned int)display, &scale) != kCGErrorSuccess ||
        !isfinite(scale) || scale <= 0.0) {
        scale = 1.0;
    }
    /* SLDisplayBounds reports physical framebuffer pixels; convert to logical points
     * for CGDisplayModeGetWidth/Height while keeping exact physical pixel dimensions. */
    size_t physW = (size_t)llround(bounds.size.width);
    size_t physH = (size_t)llround(bounds.size.height);
    size_t width = (size_t)llround((double)physW / scale);
    size_t height = (size_t)llround((double)physH / scale);
    if (width == 0) {
        width = 1;
    }
    if (height == 0) {
        height = 1;
    }
    uint32_t flags = kCGDisplayModeValidFlag | kCGDisplayModeSafeFlag |
                     kCGDisplayModeDefaultFlag | kCGDisplayModeUsableForDesktopGUIFlag;
    return cgDisplayModeCreateWithPixels(width, height, physW, physH, 32u, 60.0, flags);
}

CFArrayRef CGDisplayCopyAllDisplayModes(CGDirectDisplayID display, CFDictionaryRef options) {
    (void)options;
    if (display == kCGNullDirectDisplay) {
        display = CGMainDisplayID();
    }
    if (display == kCGNullDirectDisplay || !SLDisplayIsOnline((unsigned int)display)) {
        return NULL;
    }
    CGDisplayModeRef current = CGDisplayCopyDisplayMode(display);
    if (current == NULL) {
        return NULL;
    }
    const CGDisplayModeObj *curObj = (const CGDisplayModeObj *)current;
    size_t curW = curObj->width;
    size_t curH = curObj->height;
    double scale = 1.0;
    if (SLSGetDisplayBackingScaleFactor((unsigned int)display, &scale) != kCGErrorSuccess ||
        !isfinite(scale) || scale <= 0.0) {
        scale = (curW > 0) ? ((double)curObj->pixelWidth / (double)curW) : 1.0;
    }

    CFMutableArrayRef entries = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
    if (entries == NULL) {
        CGDisplayModeRelease(current);
        return NULL;
    }
    CFArrayAppendValue(entries, current);
    CGDisplayModeRelease(current);

    static const struct {
        size_t w;
        size_t h;
    } kStandardModes[] = {
        {1280, 800},
        {1280, 720},
        {1440, 900},
        {1680, 1050},
        {1920, 1080},
    };
    const uint32_t extraFlags =
        kCGDisplayModeValidFlag | kCGDisplayModeSafeFlag | kCGDisplayModeUsableForDesktopGUIFlag;
    const size_t stdCount = sizeof(kStandardModes) / sizeof(kStandardModes[0]);
    for (size_t i = 0; i < stdCount; i++) {
        if (kStandardModes[i].w == curW && kStandardModes[i].h == curH) {
            continue;
        }
        CGDisplayModeRef extra = cgDisplayModeCreate(kStandardModes[i].w, kStandardModes[i].h,
                                                     scale, 32u, 60.0, extraFlags);
        if (extra != NULL) {
            CFArrayAppendValue(entries, extra);
            CGDisplayModeRelease(extra);
        }
    }
    return entries;
}

CGError CGDisplaySetDisplayMode(CGDirectDisplayID display, CGDisplayModeRef mode,
                                CFDictionaryRef options) {
    (void)options;
    if (mode == NULL || display == kCGNullDirectDisplay ||
        !SLDisplayIsOnline((unsigned int)display)) {
        return kCGErrorIllegalArgument;
    }
    const CGDisplayModeObj *m = (const CGDisplayModeObj *)mode;
    if (m->width == 0 || m->height == 0) {
        return kCGErrorIllegalArgument;
    }
    size_t targetW = (m->pixelWidth > 0) ? m->pixelWidth : m->width;
    size_t targetH = (m->pixelHeight > 0) ? m->pixelHeight : m->height;

    /* macOS delivers kCGDisplayBeginConfigurationFlag before geometry changes so
     * callbacks observe the pre-change mode/bounds, then completion flags after. */
    cgFireReconfigurationCallbacks(display, kCGDisplayBeginConfigurationFlag);

    int rc = SLSSetDisplayMode((unsigned int)display, (unsigned int)targetW,
                               (unsigned int)targetH);
    if (rc != kCGErrorSuccess) {
        return (CGError)rc;
    }

    cgFireReconfigurationCallbacks(display,
                                   kCGDisplaySetModeFlag | kCGDisplayDesktopShapeChangedFlag);
    return kCGErrorSuccess;
}

CGDisplayModeRef CGDisplayModeRetain(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return NULL;
    }
    return (CGDisplayModeRef)CFRetain(mode);
}

void CGDisplayModeRelease(CGDisplayModeRef mode) {
    if (mode != NULL) {
        CFRelease(mode);
    }
}

// Getting Information About a Display Mode
size_t CGDisplayModeGetWidth(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return 0;
    }
    return ((const CGDisplayModeObj *)mode)->width;
}

size_t CGDisplayModeGetHeight(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return 0;
    }
    return ((const CGDisplayModeObj *)mode)->height;
}

size_t CGDisplayModeGetPixelWidth(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return 0;
    }
    return ((const CGDisplayModeObj *)mode)->pixelWidth;
}

size_t CGDisplayModeGetPixelHeight(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return 0;
    }
    return ((const CGDisplayModeObj *)mode)->pixelHeight;
}

double CGDisplayModeGetRefreshRate(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return 0.0;
    }
    return ((const CGDisplayModeObj *)mode)->refresh;
}

uint32_t CGDisplayModeGetIOFlags(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return 0;
    }
    return ((const CGDisplayModeObj *)mode)->flags;
}

int32_t CGDisplayModeGetIODisplayModeID(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return 0;
    }
    return ((const CGDisplayModeObj *)mode)->ioDisplayModeID;
}

bool CGDisplayModeIsUsableForDesktopGUI(CGDisplayModeRef mode) {
    if (mode == NULL) {
        return false;
    }
    const CGDisplayModeObj *m = (const CGDisplayModeObj *)mode;
    return (m->flags & kCGDisplayModeUsableForDesktopGUIFlag) != 0 && m->width >= 640 &&
           m->height >= 480 && m->depth >= 24;
}

// Adjusting the Display Gamma
CGError CGSetDisplayTransferByFormula(CGDirectDisplayID display,
        CGGammaValue redMin, CGGammaValue redMax, CGGammaValue redGamma,
        CGGammaValue greenMin, CGGammaValue greenMax, CGGammaValue greenGamma,
        CGGammaValue blueMin, CGGammaValue blueMax, CGGammaValue blueGamma) {
    if(redMin > redMax || redMin < 0 ||
        greenMin > greenMax || greenMin < 0 ||
        blueMin > blueMax || blueMin < 0 ||
        redMax < redMin || redMax > 1 ||
        greenMax < greenMin || greenMax > 1 ||
        blueMax < blueMin || blueMax > 1)
            return kCGErrorIllegalArgument;

    struct {
        struct wsRPCBase base;
        uint32_t display;
        CGGammaValue vals[9];
    } data;
    data.base.code = kCGSetDisplayTransferByFormula;
    data.base.len = sizeof(data) - sizeof(struct wsRPCBase);
    data.display = display;
    data.vals[0] = redMin;
    data.vals[1] = redMax;
    data.vals[2] = redGamma;
    data.vals[3] = greenMin;
    data.vals[4] = greenMax;
    data.vals[5] = greenGamma;
    data.vals[6] = blueMin;
    data.vals[7] = blueMax;
    data.vals[8] = blueGamma;

    struct wsRPCSimple reply = {0};
    int len = sizeof(reply);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &reply, &len);

    if(ret == KERN_SUCCESS) {
        return reply.val1;
    }
    return kCGErrorFailure;
}

CGError CGGetDisplayTransferByFormula(CGDirectDisplayID display,
        CGGammaValue *redMin, CGGammaValue *redMax, CGGammaValue *redGamma,
        CGGammaValue *greenMin, CGGammaValue *greenMax, CGGammaValue *greenGamma,
        CGGammaValue *blueMin, CGGammaValue *blueMax, CGGammaValue *blueGamma) {
    if(redMin == NULL || redMax == NULL || redGamma == NULL ||
        greenMin == NULL || greenMax == NULL || greenGamma == NULL ||
        blueMin == NULL || blueMax == NULL || blueGamma == NULL)
            return kCGErrorIllegalArgument;

    struct {
        struct wsRPCBase base;
        uint32_t display;
        CGGammaValue vals[9];
    } data;
    data.base.code = kCGGetDisplayTransferByFormula;
    data.base.len = sizeof(data) - sizeof(struct wsRPCBase);
    data.display = display;

    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);

    if(ret == KERN_SUCCESS) {
        *redMin = data.vals[0];
        *redMax = data.vals[1];
        *redGamma = data.vals[2];
        *greenMin = data.vals[3];
        *greenMax = data.vals[4];
        *greenGamma = data.vals[5];
        *blueMin = data.vals[6];
        *blueMax = data.vals[7];
        *blueGamma = data.vals[8];
        return data.display; // actually our return value
    }
    return kCGErrorFailure;
}

/* Per-display gamma table store (thread-safe, bounds-checked).  Used alongside
   WindowServer RPC so transfer table set/get/restore is safe and deterministic
   both with and without a live WindowServer session. */
#define CG_MAX_GAMMA_DISPLAYS 16
#define CG_DEFAULT_GAMMA_CAPACITY 256
#define CG_MAX_GAMMA_CAPACITY 4096

typedef struct {
    bool inUse;
    CGDirectDisplayID display;
    uint32_t tableSize;
    CGGammaValue *red;
    CGGammaValue *green;
    CGGammaValue *blue;
} CGDisplayGammaEntry;

static pthread_mutex_t sGammaLock = PTHREAD_MUTEX_INITIALIZER;
static CGDisplayGammaEntry sGammaEntries[CG_MAX_GAMMA_DISPLAYS];

static CGError storeDisplayGammaTable(CGDirectDisplayID display, uint32_t tableSize,
        const CGGammaValue *redTable, const CGGammaValue *greenTable, const CGGammaValue *blueTable) {
    CGGammaValue *r = (CGGammaValue *)malloc(tableSize * sizeof(CGGammaValue));
    CGGammaValue *g = (CGGammaValue *)malloc(tableSize * sizeof(CGGammaValue));
    CGGammaValue *b = (CGGammaValue *)malloc(tableSize * sizeof(CGGammaValue));
    if (!r || !g || !b) {
        free(r);
        free(g);
        free(b);
        return kCGErrorFailure;
    }
    memcpy(r, redTable, tableSize * sizeof(CGGammaValue));
    memcpy(g, greenTable, tableSize * sizeof(CGGammaValue));
    memcpy(b, blueTable, tableSize * sizeof(CGGammaValue));

    pthread_mutex_lock(&sGammaLock);
    int slot = -1;
    for (int i = 0; i < CG_MAX_GAMMA_DISPLAYS; i++) {
        if (sGammaEntries[i].inUse && sGammaEntries[i].display == display) {
            slot = i;
            break;
        }
        if (!sGammaEntries[i].inUse && slot < 0)
            slot = i;
    }
    if (slot < 0)
        slot = 0;
    free(sGammaEntries[slot].red);
    free(sGammaEntries[slot].green);
    free(sGammaEntries[slot].blue);
    sGammaEntries[slot].inUse = true;
    sGammaEntries[slot].display = display;
    sGammaEntries[slot].tableSize = tableSize;
    sGammaEntries[slot].red = r;
    sGammaEntries[slot].green = g;
    sGammaEntries[slot].blue = b;
    pthread_mutex_unlock(&sGammaLock);
    return kCGErrorSuccess;
}

CGError CGSetDisplayTransferByTable(CGDirectDisplayID display, uint32_t tableSize,
        const CGGammaValue *redTable, const CGGammaValue *greenTable, const CGGammaValue *blueTable) {
    if (redTable == NULL || greenTable == NULL || blueTable == NULL || tableSize > CG_MAX_GAMMA_CAPACITY)
        return kCGErrorIllegalArgument;
    if (tableSize == 0)
        return kCGErrorSuccess;

    CGError storeErr = storeDisplayGammaTable(display, tableSize, redTable, greenTable, blueTable);
    if (storeErr != kCGErrorSuccess)
        return storeErr;

    size_t dataSize = (size_t)3 * tableSize * sizeof(CGGammaValue) + sizeof(struct wsRPCSimple);
    if (dataSize <= 128 * 1024) {
        char *data = (char *)calloc(dataSize, 1);
        if (data != NULL) {
            struct wsRPCSimple *base = (struct wsRPCSimple *)data;
            base->base.code = kCGSetDisplayTransferByTable;
            base->base.len = (uint32_t)(dataSize - sizeof(struct wsRPCBase));
            base->val1 = display;

            CGGammaValue *p = (CGGammaValue *)(data + sizeof(struct wsRPCBase) + sizeof(uint32_t));
            for (uint32_t i = 0; i < tableSize; ++i) {
                *p++ = redTable[i];
                *p++ = greenTable[i];
                *p++ = blueTable[i];
            }

            int len = (int)dataSize;
            kern_return_t ret = _windowServerRPC(data, (int)dataSize, data, &len);
            CGError rpcResult = (ret == KERN_SUCCESS) ? (CGError)base->val1 : kCGErrorSuccess;
            free(data);
            return rpcResult;
        }
    }
    return kCGErrorSuccess;
}


CGError CGGetDisplayTransferByTable(CGDirectDisplayID display, uint32_t capacity,
        CGGammaValue *redTable, CGGammaValue *greenTable, CGGammaValue *blueTable, uint32_t *sampleCount) {
    if (redTable == NULL || greenTable == NULL || blueTable == NULL || sampleCount == NULL || capacity == 0)
        return kCGErrorIllegalArgument;

    /* Check in-process stored table first */
    pthread_mutex_lock(&sGammaLock);
    for (int i = 0; i < CG_MAX_GAMMA_DISPLAYS; i++) {
        if (sGammaEntries[i].inUse && sGammaEntries[i].display == display && sGammaEntries[i].tableSize > 0) {
            uint32_t count = sGammaEntries[i].tableSize < capacity ? sGammaEntries[i].tableSize : capacity;
            memcpy(redTable, sGammaEntries[i].red, count * sizeof(CGGammaValue));
            memcpy(greenTable, sGammaEntries[i].green, count * sizeof(CGGammaValue));
            memcpy(blueTable, sGammaEntries[i].blue, count * sizeof(CGGammaValue));
            *sampleCount = count;
            pthread_mutex_unlock(&sGammaLock);
            return kCGErrorSuccess;
        }
    }
    pthread_mutex_unlock(&sGammaLock);

    /* Try WindowServer RPC with properly sized reply buffer */
    uint32_t reqCap = capacity > CG_MAX_GAMMA_CAPACITY ? CG_MAX_GAMMA_CAPACITY : capacity;
    size_t bufSize = sizeof(struct wsRPCSimple) + (size_t)reqCap * 3 * sizeof(CGGammaValue);
    char *buf = (char *)calloc(bufSize, 1);
    if (buf != NULL) {
        struct wsRPCSimple *req = (struct wsRPCSimple *)buf;
        req->base.code = kCGGetDisplayTransferByTable;
        req->base.len = 4;
        req->val1 = display;
        int len = (int)bufSize;
        kern_return_t ret = _windowServerRPC(buf, sizeof(struct wsRPCSimple), buf, &len);
        if (ret == KERN_SUCCESS && (size_t)len >= sizeof(struct wsRPCBase) + sizeof(uint32_t)) {
            size_t availBytes = req->base.len;
            size_t maxBufBytes = (size_t)len - (sizeof(struct wsRPCBase) + sizeof(uint32_t));
            if (availBytes > maxBufBytes)
                availBytes = maxBufBytes;
            uint32_t samples = (uint32_t)(availBytes / (3 * sizeof(CGGammaValue)));
            if (samples > capacity)
                samples = capacity;
            if (samples > 0) {
                const CGGammaValue *vals = (const CGGammaValue *)(buf + sizeof(struct wsRPCBase) + sizeof(uint32_t));
                for (uint32_t i = 0; i < samples; ++i) {
                    redTable[i] = vals[i * 3 + 0];
                    greenTable[i] = vals[i * 3 + 1];
                    blueTable[i] = vals[i * 3 + 2];
                }
                *sampleCount = samples;
                free(buf);
                return kCGErrorSuccess;
            }
        }
        free(buf);
    }

    /* Fallback: identity linear ramp */
    uint32_t count = capacity < CG_DEFAULT_GAMMA_CAPACITY ? capacity : CG_DEFAULT_GAMMA_CAPACITY;
    float denom = count > 1 ? (float)(count - 1) : 1.0f;
    for (uint32_t i = 0; i < count; ++i) {
        CGGammaValue v = (CGGammaValue)i / denom;
        redTable[i] = v;
        greenTable[i] = v;
        blueTable[i] = v;
    }
    *sampleCount = count;
    return kCGErrorSuccess;
}

CGError CGSetDisplayTransferByByteTable(CGDirectDisplayID display, uint32_t tableSize,
        const uint8_t *redTable, const uint8_t *greenTable, const uint8_t *blueTable) {
    if (redTable == NULL || greenTable == NULL || blueTable == NULL || tableSize > CG_MAX_GAMMA_CAPACITY)
        return kCGErrorIllegalArgument;
    if (tableSize == 0)
        return kCGErrorSuccess;

    CGGammaValue *r = (CGGammaValue *)malloc(tableSize * sizeof(CGGammaValue));
    CGGammaValue *g = (CGGammaValue *)malloc(tableSize * sizeof(CGGammaValue));
    CGGammaValue *b = (CGGammaValue *)malloc(tableSize * sizeof(CGGammaValue));
    if (!r || !g || !b) {
        free(r);
        free(g);
        free(b);
        return kCGErrorFailure;
    }
    for (uint32_t i = 0; i < tableSize; ++i) {
        r[i] = (CGGammaValue)redTable[i] / 255.0f;
        g[i] = (CGGammaValue)greenTable[i] / 255.0f;
        b[i] = (CGGammaValue)blueTable[i] / 255.0f;
    }
    CGError storeErr = storeDisplayGammaTable(display, tableSize, r, g, b);
    free(r);
    free(g);
    free(b);
    if (storeErr != kCGErrorSuccess)
        return storeErr;

    size_t dataSize = (size_t)3 * tableSize + sizeof(struct wsRPCSimple);
    if (dataSize <= 128 * 1024) {
        char *data = (char *)calloc(dataSize, 1);
        if (data != NULL) {
            struct wsRPCSimple *base = (struct wsRPCSimple *)data;
            base->base.code = kCGSetDisplayTransferByByteTable;
            base->base.len = (uint32_t)(dataSize - sizeof(struct wsRPCBase));
            base->val1 = display;

            uint8_t *p = (uint8_t *)(data + sizeof(struct wsRPCBase) + sizeof(uint32_t));
            for (uint32_t i = 0; i < tableSize; ++i) {
                *p++ = redTable[i];
                *p++ = greenTable[i];
                *p++ = blueTable[i];
            }

            int len = (int)dataSize;
            kern_return_t ret = _windowServerRPC(data, (int)dataSize, data, &len);
            CGError rpcResult = (ret == KERN_SUCCESS) ? (CGError)base->val1 : kCGErrorSuccess;
            free(data);
            return rpcResult;
        }
    }
    return kCGErrorSuccess;
}

void CGDisplayRestoreColorSyncSettings(void) {
    pthread_mutex_lock(&sGammaLock);
    for (int i = 0; i < CG_MAX_GAMMA_DISPLAYS; i++) {
        free(sGammaEntries[i].red);
        free(sGammaEntries[i].green);
        free(sGammaEntries[i].blue);
        memset(&sGammaEntries[i], 0, sizeof(sGammaEntries[i]));
    }
    pthread_mutex_unlock(&sGammaLock);

    struct wsRPCBase data = {kCGDisplayRestoreColorSyncSettings, 0};
    _windowServerRPC(&data, sizeof(data), NULL, NULL);
}

uint32_t CGDisplayGammaTableCapacity(CGDirectDisplayID display) {
    struct wsRPCSimple data = { {kCGDisplayGammaTableCapacity, 4}, 0, 0, 0, 0 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);

    if (ret == KERN_SUCCESS && data.val1 > 0) {
        return data.val1;
    }
    return CG_DEFAULT_GAMMA_CAPACITY;
}

// Display Fade Effects
static pthread_mutex_t sDisplayFadeLock = PTHREAD_MUTEX_INITIALIZER;
static CGDisplayFadeReservationToken sNextFadeToken = 1;
static CGDisplayFadeReservationToken sActiveFadeToken = kCGDisplayFadeReservationInvalidToken;

CGError CGConfigureDisplayFadeEffect(CGDisplayConfigRef config, CGDisplayFadeInterval fadeOutSeconds,
        CGDisplayFadeInterval fadeInSeconds, float fadeRed, float fadeGreen, float fadeBlue) {
    (void)fadeOutSeconds;
    (void)fadeInSeconds;
    (void)fadeRed;
    (void)fadeGreen;
    (void)fadeBlue;
    if (config == NULL || config->inner == NULL) {
        return kCGErrorIllegalArgument;
    }
    return kCGErrorSuccess;
}

CGError CGAcquireDisplayFadeReservation(CGDisplayReservationInterval seconds, CGDisplayFadeReservationToken *token) {
    if (token == NULL) {
        return kCGErrorIllegalArgument;
    }
    if (isnan(seconds) || isinf(seconds) || seconds <= 0.0f || seconds > kCGMaxDisplayReservationInterval) {
        *token = kCGDisplayFadeReservationInvalidToken;
        return kCGErrorIllegalArgument;
    }

    pthread_mutex_lock(&sDisplayFadeLock);
    if (sActiveFadeToken != kCGDisplayFadeReservationInvalidToken) {
        *token = kCGDisplayFadeReservationInvalidToken;
        pthread_mutex_unlock(&sDisplayFadeLock);
        return kCGErrorCannotComplete;
    }
    CGDisplayFadeReservationToken next = sNextFadeToken++;
    if (next == kCGDisplayFadeReservationInvalidToken) {
        next = sNextFadeToken++;
    }
    sActiveFadeToken = next;
    *token = next;
    pthread_mutex_unlock(&sDisplayFadeLock);
    return kCGErrorSuccess;
}

CGError CGDisplayFade(CGDisplayFadeReservationToken token, CGDisplayFadeInterval duration,
        CGDisplayBlendFraction startBlend, CGDisplayBlendFraction endBlend,
        float redBlend, float greenBlend, float blueBlend, boolean_t synchronous) {
    (void)synchronous;
    if (token == kCGDisplayFadeReservationInvalidToken) {
        return kCGErrorIllegalArgument;
    }
    if (isnan(duration) || isinf(duration) || duration < 0.0f || duration > kCGMaxDisplayReservationInterval) {
        return kCGErrorIllegalArgument;
    }
    if (isnan(startBlend) || isnan(endBlend) || isnan(redBlend) || isnan(greenBlend) || isnan(blueBlend)) {
        return kCGErrorIllegalArgument;
    }

    pthread_mutex_lock(&sDisplayFadeLock);
    bool valid = (sActiveFadeToken != kCGDisplayFadeReservationInvalidToken && sActiveFadeToken == token);
    pthread_mutex_unlock(&sDisplayFadeLock);
    if (!valid) {
        return kCGErrorIllegalArgument;
    }
    return kCGErrorSuccess;
}

CGError CGReleaseDisplayFadeReservation(CGDisplayFadeReservationToken token) {
    if (token == kCGDisplayFadeReservationInvalidToken) {
        return kCGErrorSuccess;
    }

    pthread_mutex_lock(&sDisplayFadeLock);
    if (sActiveFadeToken == token) {
        sActiveFadeToken = kCGDisplayFadeReservationInvalidToken;
    }
    pthread_mutex_unlock(&sDisplayFadeLock);
    return kCGErrorSuccess;
}

// Controlling the Mouse Cursor -- routed through SkyLight so the server's
// compositor cursor state and hardware cursor stay in sync.
CGError CGDisplayHideCursor(CGDirectDisplayID display) {
    (void)display;
    int rc = SLSHideCursor(SLSMainConnectionID());
    return (rc == kCGErrorSuccess) ? kCGErrorSuccess : (CGError)rc;
}

CGError CGDisplayShowCursor(CGDirectDisplayID display) {
    (void)display;
    int rc = SLSShowCursor(SLSMainConnectionID());
    return (rc == kCGErrorSuccess) ? kCGErrorSuccess : (CGError)rc;
}

boolean_t CGCursorIsVisible(void) {
    /* Deprecated since macOS 10.9 ("No longer supported"): current macOS
     * returns true regardless of hide/show state (host probe). */
    return TRUE;
}

size_t CGDisplayBitsPerPixel(CGDirectDisplayID display) {
    int bpp = SLDisplayBitsPerPixel((unsigned int)display);
    if (bpp <= 0) {
        bpp = 32;
    }
    return (size_t)bpp;
}

boolean_t CGDisplayIsCaptured(CGDirectDisplayID display) {
    return SLDisplayIsCaptured((unsigned int)display) ? TRUE : FALSE;
}

CGError CGDisplayMoveCursorToPoint(CGDirectDisplayID display, CGPoint point) {
    struct wsRPCSimple data = { {kCGDisplayMoveCursorToPoint, 12}, 0, 0, 0, 0};
    data.val1 = display;
    data.val2 = point.x;
    data.val3 = point.y;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);

    if(ret == KERN_SUCCESS) {
        return data.val1;
    }
    return kCGErrorFailure;
}

CGError CGAssociateMouseAndMouseCursorPosition(boolean_t connected) {
    struct wsRPCSimple data = { {kCGAssociateMouseAndMouseCursorPosition, 4}, 0, 0, 0, 0};
    data.val1 = connected;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);

    if(ret == KERN_SUCCESS) {
        return data.val1;
    }
    return kCGErrorFailure;
}

CGError CGWarpMouseCursorPosition(CGPoint newCursorPosition) {
    struct wsRPCSimple data = { {kCGWarpMouseCursorPosition, 8}, 0, 0, 0, 0};
    data.val1 = newCursorPosition.x;
    data.val2 = newCursorPosition.y;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);

    if(ret == KERN_SUCCESS) {
        return data.val1;
    }
    return kCGErrorFailure;
}

void CGGetLastMouseDelta(int32_t *deltaX, int32_t *deltaY) {
    struct wsRPCSimple data = { {kCGGetLastMouseDelta, 0}, 0, 0, 0, 0};
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);

    if(ret == KERN_SUCCESS) {
        // FIXME: these are absolute positions from WS. Compare to last event and
        // return the deltas
        *deltaX = data.val1;
        *deltaY = data.val2;
    }
}


// WindowServer info
CFDictionaryRef CGSessionCopyCurrentDictionary(void) {
    uid_t uid = getuid();
    int uidVal = (int)uid;
    int consoleSetVal = 256;

    struct passwd pwd;
    struct passwd *pw = NULL;
    char pwbuf[1024];
    const char *userName = NULL;
    if (getpwuid_r(uid, &pwd, pwbuf, sizeof(pwbuf), &pw) == 0 &&
        pw != NULL && pw->pw_name != NULL && pw->pw_name[0] != '\0') {
        userName = pw->pw_name;
    } else {
        const char *envUser = getenv("USER");
        if (envUser != NULL && envUser[0] != '\0') {
            userName = envUser;
        } else {
            userName = (uid == 0) ? "root" : "user";
        }
    }

    CFNumberRef uidNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &uidVal);
    CFStringRef userStr = CFStringCreateWithCString(kCFAllocatorDefault, userName, kCFStringEncodingUTF8);
    CFNumberRef consoleSetNum = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &consoleSetVal);
    if (uidNum == NULL || userStr == NULL || consoleSetNum == NULL) {
        if (uidNum != NULL) {
            CFRelease(uidNum);
        }
        if (userStr != NULL) {
            CFRelease(userStr);
        }
        if (consoleSetNum != NULL) {
            CFRelease(consoleSetNum);
        }
        return NULL;
    }

    const void *keys[5] = {
        kCGSessionUserIDKey,
        kCGSessionUserNameKey,
        kCGSessionConsoleSetKey,
        kCGSessionOnConsoleKey,
        kCGSessionLoginDoneKey,
    };
    const void *values[5] = {
        uidNum,
        userStr,
        consoleSetNum,
        kCFBooleanTrue,
        kCFBooleanTrue,
    };

    CFDictionaryRef dict = CFDictionaryCreate(
        kCFAllocatorDefault,
        keys,
        values,
        5,
        &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks);

    CFRelease(uidNum);
    CFRelease(userStr);
    CFRelease(consoleSetNum);
    return dict;
}

// This function resolves the bootstrap service and returns a port with send rights
// for calling WindowServer. The port must not be deallocated or modified!
CFMachPortRef CGWindowServerCFMachPort(void) {
    static CFMachPortRef wsPort = NULL;
    if(wsPort == NULL) {
        mach_port_t p;
        if(bootstrap_look_up(bootstrap_port, WINDOWSERVER_SVC_NAME, &p) == KERN_SUCCESS) {
            Boolean shouldFree;
            CFMachPortContext context = {0};
            wsPort = CFMachPortCreateWithPort(NULL, p, NULL, &context, &shouldFree);
        }
    }
    return wsPort;
}

// Values measured on the host with tools/tests/w4-cgs-probe.c (and an
// all-keys variant): every level constant, plus 0 for an out-of-range key.
// The old table used -INT_MAX/INT_MAX (off by one) and read out of bounds for
// key == kCGNumberOfWindowLevelKeys.
// host probe: tools/tests/w4-cgs-probe.c
CGWindowLevel CGWindowLevelForKey(CGWindowLevelKey key) {
    if(key < 0 || key >= kCGNumberOfWindowLevelKeys)
        return 0;
    const int32_t levels[kCGNumberOfWindowLevelKeys] = {
        INT32_MIN, -2147483643, -2147483623, -20, 0,
        3, 3, 20, 24, 25, 8, 101, 500, 1000,
        2147483631, 102, 200, 19, -2147483603, 2147483630, 1500
    };
    return levels[key];
}

// Streaming the Display Contents -- all stubs for now! (deprecated after 14.4)

CGDisplayStreamRef CGDisplayStreamCreate(CGDirectDisplayID display, size_t outputWidth, size_t outputHeight, int32_t pixelFormat, CFDictionaryRef properties, CGDisplayStreamFrameAvailableHandler handler) {
    return NULL;
}

CGDisplayStreamRef CGDisplayStreamCreateWithDispatchQueue(CGDirectDisplayID display, size_t outputWidth, size_t outputHeight, int32_t pixelFormat, CFDictionaryRef properties, dispatch_queue_t queue, CGDisplayStreamFrameAvailableHandler handler) {
    return NULL;
}

CGError CGDisplayStreamStart(CGDisplayStreamRef displayStream) {
    return kCGErrorFailure;
}

CGError CGDisplayStreamStop(CGDisplayStreamRef displayStream) {
    return kCGErrorSuccess;
}

CFRunLoopSourceRef CGDisplayStreamGetRunLoopSource(CGDisplayStreamRef displayStream) {
    return NULL;
}

const CGRect * CGDisplayStreamUpdateGetRects(CGDisplayStreamUpdateRef updateRef, CGDisplayStreamUpdateRectType rectType, size_t *rectCount) {
    return NULL;
}

CGDisplayStreamUpdateRef CGDisplayStreamUpdateCreateMergedUpdate(CGDisplayStreamUpdateRef firstUpdate, CGDisplayStreamUpdateRef secondUpdate) {
    return NULL;
}

void CGDisplayStreamUpdateGetMovedRectsDelta(CGDisplayStreamUpdateRef updateRef, CGFloat *dx, CGFloat *dy) {
}

size_t CGDisplayStreamUpdateGetDropCount(CGDisplayStreamUpdateRef updateRef) {
    return 0;
}

CFTypeID CGDisplayStreamGetTypeID(void) {
    return 0;
}

CFTypeID CGDisplayStreamUpdateGetTypeID(void) {
    return 0;
}

/* Legacy CGS display-mode description surface used by Classic and older
 * display-switching tools.  Descriptions are derived from the live mode list
 * rather than a fixed table. */
typedef struct cgs_mode_desc_internal {
    uint32_t modeNumber;
    uint32_t flags;
    uint32_t width;
    uint32_t height;
    uint32_t bitsPerComponent;
    uint32_t rowBytes;
    uint32_t bitsPerPixel;
    uint32_t unknown7;
    uint32_t unknown8;
    uint32_t refreshRate;
    uint32_t unknown10;
    uint32_t unknown11;
    char     pixelEncoding[32];
    uint8_t  reserved[16];
} cgs_mode_desc_internal_t;

_Static_assert(offsetof(cgs_mode_desc_internal_t, pixelEncoding) == 48,
               "CGS mode description pixel encoding offset");

int CGSGetNumberOfDisplayModes(CGDirectDisplayID display, int *outCount) {
    if (outCount == NULL) {
        return kCGErrorIllegalArgument;
    }
    *outCount = 0;
    CFArrayRef modes = CGDisplayCopyAllDisplayModes(display, NULL);
    if (modes == NULL) {
        return kCGErrorFailure;
    }
    *outCount = (int)CFArrayGetCount(modes);
    CFRelease(modes);
    return kCGErrorSuccess;
}

int CGSGetDisplayModeDescriptionOfLength(CGDirectDisplayID display, int modeIndex,
                                         void *outDesc, int descLength) {
    if (outDesc == NULL || descLength <= 0) {
        return kCGErrorIllegalArgument;
    }
    CFArrayRef modes = CGDisplayCopyAllDisplayModes(display, NULL);
    if (modes == NULL) {
        return kCGErrorFailure;
    }
    CFIndex count = CFArrayGetCount(modes);
    if (modeIndex < 0 || modeIndex >= count) {
        CFRelease(modes);
        return kCGErrorFailure;
    }
    const CGDisplayModeObj *m =
        (const CGDisplayModeObj *)CFArrayGetValueAtIndex(modes, modeIndex);
    if (m == NULL) {
        CFRelease(modes);
        return kCGErrorFailure;
    }
    cgs_mode_desc_internal_t desc;
    memset(&desc, 0, sizeof(desc));
    desc.modeNumber = (uint32_t)modeIndex;
    desc.flags = m->flags;
    desc.width = (uint32_t)m->width;
    desc.height = (uint32_t)m->height;
    desc.bitsPerComponent = 8;
    size_t pixelW = (m->pixelWidth > 0) ? m->pixelWidth : m->width;
    desc.rowBytes = (uint32_t)(pixelW * 4U);
    desc.bitsPerPixel = m->depth ? m->depth : 32U;
    desc.unknown7 = 10U;
    desc.unknown8 = 3U;
    desc.refreshRate = (uint32_t)llround(m->refresh > 0.0 ? m->refresh : 60.0);
    desc.unknown10 = (desc.rowBytes * 2U + 51U) / 103U;
    desc.unknown11 = desc.unknown10;
    memcpy(desc.pixelEncoding, "--RRRRRRRRRRGGGGGGGGGGBBBBBBBBBB",
           sizeof(desc.pixelEncoding));
    size_t toCopy = (size_t)descLength;
    if (toCopy > sizeof(desc)) toCopy = sizeof(desc);
    memcpy(outDesc, &desc, toCopy);
    CFRelease(modes);
    return kCGErrorSuccess;
}

int CGSConfigureDisplayMode(void *config, CGDirectDisplayID display, int modeIndex) {
    if (config == NULL) {
        return kCGErrorIllegalArgument;
    }
    CFArrayRef modes = CGDisplayCopyAllDisplayModes(display, NULL);
    if (modes == NULL) {
        return kCGErrorFailure;
    }
    CFIndex count = CFArrayGetCount(modes);
    if (modeIndex < 0 || modeIndex >= count) {
        CFRelease(modes);
        return kCGErrorFailure;
    }
    CGDisplayModeRef mode =
        (CGDisplayModeRef)CFArrayGetValueAtIndex(modes, modeIndex);
    CGError err = CGConfigureDisplayWithDisplayMode((CGDisplayConfigRef)config,
                                                    display, mode, NULL);
    CFRelease(modes);
    return (int)err;
}

// Private functions




/*
 * Make a synchronous RPC call to WS.
 *
 * On entry, data must contain necessary function params and len must contain the length of
 * the data block. These do not need to persist beyond the call. If a reply is needed,
 * replyBuf must point to a suitable block of memory and replyLen must contain the size of
 * the buffer.
 *
 * A send request times out after 2500ms. A receive blocks until WS responds. This is to maintain
 * atomicity of requests.
 *
 * Returns KERN_SUCCESS on success or a Mach error code on failure. If a reply is requested and
 * the buffer is too small for the received data, replyLen is set to -1 and replyBuf is unchanged.
 * Otherwise, the reply data is copied into replyBuf and the replyLen is set to the length of the
 * data block.
 */
kern_return_t _windowServerRPC(void *data, size_t len, void *replyBuf, int *replyLen) {
    static mach_port_t replyPort = MACH_PORT_NULL;
    static mach_port_t wsPort = MACH_PORT_NULL;

    // Get WindowServer's service port
    if(wsPort == MACH_PORT_NULL) {
        CFMachPortRef wsCF = CGWindowServerCFMachPort();
        if(wsCF)
            wsPort = CFMachPortGetPort(wsCF);
        if(wsPort == MACH_PORT_NULL)
            return KERN_FAILURE;
    }

    // Create a port with send/receive rights for us to use
    if(replyPort == MACH_PORT_NULL) {
        kern_return_t ret = mach_port_allocate(mach_task_self(), MACH_PORT_RIGHT_RECEIVE, &replyPort);
        if(ret == KERN_SUCCESS)
            ret = mach_port_insert_right(mach_task_self(), replyPort, replyPort, MACH_MSG_TYPE_MAKE_SEND);
        if(ret != KERN_SUCCESS)
            return ret;
    }

    // OK, we seem to have ports set up... do the RPC. This is a blocking call until WS responds.
    PortMessage msg = {0};
    msg.header.msgh_remote_port = wsPort;
    msg.header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, MACH_MSGH_BITS_COMPLEX);
    msg.header.msgh_id = MSG_ID_RPC;
    msg.header.msgh_size = sizeof(msg);
    msg.msgh_descriptor_count = (replyBuf == NULL) ? 0 : 1;
    if(msg.msgh_descriptor_count) {
        msg.descriptor.type = MACH_MSG_PORT_DESCRIPTOR;
        msg.descriptor.name = replyPort;
        msg.descriptor.disposition = MACH_MSG_TYPE_MAKE_SEND;
    }
    msg.pid = getpid();
    /* CoreGraphics identifies its client to WindowServer by the main bundle
     * identifier.  A plain command-line executable has no bundle: Apple sends
     * an empty string and WindowServer keys the client as unix.<pid>
     * (host probe: A3-cursor-probe.c runs unmodified on macOS; WindowServer.m
     * documents the same empty-bundleID fallback).  Use CoreFoundation's
     * public CFBundle API rather than Foundation's NSBundle here: -[NSBundle
     * bundleIdentifier] walks an Info.plist path that is invalid for a
     * CLI tool and faulted in the guest before the first cursor RPC.
     * SDK: CoreFoundation.framework/Headers/CFBundle.h
     *   (CFBundleGetMainBundle, CFBundleGetIdentifier). */
    msg.bundleID[0] = '\0';
    CFBundleRef mainBundle = CFBundleGetMainBundle();
    if(mainBundle != NULL) {
        CFStringRef bundleID = CFBundleGetIdentifier(mainBundle);
        if(bundleID != NULL)
            CFStringGetCString(bundleID, msg.bundleID, sizeof(msg.bundleID),
                               kCFStringEncodingUTF8);
    }

    if(len > sizeof(msg.data))
        return MACH_SEND_TOO_LARGE;
    memmove(msg.data, data, len);
    msg.len = len;

    int flags = 0;
    if(replyBuf != NULL && replyLen != NULL)
        flags = MACH_RCV_MSG;

    kern_return_t ret = KERN_SUCCESS;
    ret = mach_msg((mach_msg_header_t *)&msg, MACH_SEND_MSG|MACH_SEND_TIMEOUT|flags, sizeof(msg),
            sizeof(msg), replyPort, 2000, MACH_PORT_NULL);
    if(ret == KERN_SUCCESS && replyBuf != NULL) {
        Message *rmsg = (Message *)&msg;
        if(*replyLen >= rmsg->len) {
            *replyLen = rmsg->len;
            memmove(replyBuf, rmsg->data, *replyLen);
        } else {
            *replyLen = -1;
        }
    }
    return ret;
}

