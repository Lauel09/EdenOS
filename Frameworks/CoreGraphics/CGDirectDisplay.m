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
#import <WindowServer/message.h>
#import <WindowServer/rpc.h>
#include <dlfcn.h>
#include <math.h>
#include <pthread.h>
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

// make a RPC to WindowServer with optional reply (legacy non-display paths)
kern_return_t _windowServerRPC(void *data, size_t len, void *replyBuf, int *replyLen);
static uint32_t CGDisplayStateFlags(CGDirectDisplayID display);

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

CGError CGGetDisplaysWithOpenGLDisplayMask(CGOpenGLDisplayMask mask, uint32_t maxDisplays, CGDirectDisplayID *displays, uint32_t *matchingDisplayCount) {
    struct wsRPCSimple data = { kCGGetDisplaysWithOpenGLDisplayMask, sizeof(CGOpenGLDisplayMask), mask };
    int replyLen = sizeof(struct wsRPCBase) + sizeof(CGDirectDisplayID)*maxDisplays;
    uint8_t *replyBuf = (uint8_t *)malloc(replyLen);

    if(replyBuf == NULL)
        return kCGErrorFailure;

    _windowServerRPC(&data, sizeof(data), replyBuf, &replyLen);
    if(replyLen < 0) {
        free(replyBuf);
        return kCGErrorFailure;
    }

    struct wsRPCBase *base = (struct wsRPCBase *)replyBuf;
    uint32_t *list = (uint32_t *)(replyBuf + sizeof(struct wsRPCBase));

    int count = base->len / sizeof(CGDirectDisplayID);
    if(maxDisplays < count)
        count = maxDisplays;

    if(displays != NULL) {
        for(int i = 0; i < count; i++) 
            displays[i] = list[i];
    }
    *matchingDisplayCount = count;

    free(replyBuf);
    return kCGErrorSuccess;
}

CGError CGGetDisplaysWithPoint(CGPoint point, uint32_t maxDisplays, CGDirectDisplayID *displays, uint32_t *matchingDisplayCount) {
    struct wsRPCSimple data = { kCGGetDisplaysWithPoint, 8 };
    data.val1 = (uint32_t)point.x;
    data.val2 = (uint32_t)point.y;

    int replyLen = sizeof(struct wsRPCBase) + sizeof(CGDirectDisplayID)*maxDisplays;
    uint8_t *replyBuf = (uint8_t *)malloc(replyLen);

    if(replyBuf == NULL)
        return kCGErrorFailure;

    _windowServerRPC(&data, sizeof(data), replyBuf, &replyLen);
    if(replyLen < 0) {
        free(replyBuf);
        return kCGErrorFailure;
    }

    struct wsRPCBase *base = (struct wsRPCBase *)replyBuf;
    uint32_t *list = (uint32_t *)(replyBuf + sizeof(struct wsRPCBase));

    int count = base->len / sizeof(CGDirectDisplayID);
    if(maxDisplays == 0)
        displays = NULL;
    else if(maxDisplays < count && displays != NULL)
        count = maxDisplays;

    if(displays != NULL) {
        for(int i = 0; i < count; i++) 
            displays[i] = list[i];
    }
    *matchingDisplayCount = count;

    free(replyBuf);
    return kCGErrorSuccess;
}

CGError CGGetDisplaysWithRect(CGRect rect, uint32_t maxDisplays, CGDirectDisplayID *displays, uint32_t *matchingDisplayCount) {
    struct wsRPCSimple data = { kCGGetDisplaysWithPoint, 16 };
    data.val1 = (uint32_t)rect.origin.x;
    data.val2 = (uint32_t)rect.origin.y;
    data.val3 = (uint32_t)rect.size.width;
    data.val4 = (uint32_t)rect.size.height;

    int replyLen = sizeof(struct wsRPCBase) + sizeof(CGDirectDisplayID)*maxDisplays;
    uint8_t *replyBuf = (uint8_t *)malloc(replyLen);

    if(replyBuf == NULL)
        return kCGErrorFailure;

    _windowServerRPC(&data, sizeof(data), replyBuf, &replyLen);
    if(replyLen < 0) {
        free(replyBuf);
        return kCGErrorFailure;
    }

    struct wsRPCBase *base = (struct wsRPCBase *)replyBuf;
    uint32_t *list = (uint32_t *)(replyBuf + sizeof(struct wsRPCBase));

    int count = base->len / sizeof(CGDirectDisplayID);
    if(maxDisplays == 0)
        displays = NULL;
    else if(maxDisplays < count && displays != NULL)
        count = maxDisplays;

    if(displays != NULL) {
        for(int i = 0; i < count; i++) 
            displays[i] = list[i];
    }
    *matchingDisplayCount = count;

    free(replyBuf);
    return kCGErrorSuccess;
}

CGDirectDisplayID CGOpenGLDisplayMaskToDisplayID(CGOpenGLDisplayMask mask) {
    uint32_t display;
    int32_t len = sizeof(display);

    struct wsRPCSimple data = { kCGOpenGLDisplayMaskToDisplayID, 4 };
    data.val1 = mask;

    _windowServerRPC(&data, sizeof(data), &display, &len);
    if(len < 0)
        return kCGNullDirectDisplay;
    return display;
}

CGOpenGLDisplayMask CGDisplayIDToOpenGLDisplayMask(CGDirectDisplayID display) {
    uint32_t mask;
    int32_t len = sizeof(mask);

    struct wsRPCSimple data = { kCGDisplayIDToOpenGLDisplayMask, 4 };
    data.val1 = display;

    _windowServerRPC(&data, sizeof(data), &mask, &len);
    if(len < 0)
        return 0;
    return mask;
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

CGError CGConfigureDisplayWithDisplayMode(CGDisplayConfigRef config, CGDirectDisplayID display, CGDisplayModeRef mode, CFDictionaryRef options) {
    if(config == NULL || config->inner == NULL || display == kCGNullDirectDisplay)
        return kCGErrorIllegalArgument;

    struct _CGDispCfgMode op = {
        .opcode = CGDISPCFG_MODE,
        .display = display,
    };
    memcpy(&op.mode, mode, sizeof(struct CGDisplayMode));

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
    ColorSyncProfileRef prof = ColorSyncProfileCreateWithDisplayID((uint32_t)display);
    if (prof != NULL) {
        CGColorSpaceRef cs = CGColorSpaceCreateWithColorSyncProfile(prof, NULL);
        CFRelease(prof);
        if (cs != NULL)
            return cs;
    }
    CGColorSpaceRef p3 = CGColorSpaceCreateWithName(kCGColorSpaceDisplayP3);
    if (p3 != NULL)
        return p3;
    return CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
}

boolean_t CGDisplayIsActive(CGDirectDisplayID display) {
    return SLDisplayIsActive((unsigned int)display) ? TRUE : FALSE;
}

boolean_t CGDisplayIsAlwaysInMirrorSet(CGDirectDisplayID display) {
    return FALSE;
}

boolean_t CGDisplayIsAsleep(CGDirectDisplayID display) {
    return (CGDisplayStateFlags(display) & kWSDisplaySleeping);
}

boolean_t CGDisplayIsBuiltin(CGDirectDisplayID display) {
    return (CGDisplayStateFlags(display) & kWSDisplayBuiltin);
}

boolean_t CGDisplayIsInHWMirrorSet(CGDirectDisplayID display) {
    return (CGDisplayStateFlags(display) & kWSDisplayHWMirror);
}

boolean_t CGDisplayIsInMirrorSet(CGDirectDisplayID display) {
    return (CGDisplayStateFlags(display) & kWSDisplayMirrored);
}

boolean_t CGDisplayIsMain(CGDirectDisplayID display) {
    return SLDisplayIsMain((unsigned int)display) ? TRUE : FALSE;
}

boolean_t CGDisplayIsOnline(CGDirectDisplayID display) {
    return SLDisplayIsOnline((unsigned int)display) ? TRUE : FALSE;
}

boolean_t CGDisplayIsStereo(CGDirectDisplayID display) {
    return FALSE; // not implemented
}

CGDirectDisplayID CGDisplayMirrorsDisplay(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplayMirrorsDisplay, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return (data.val1 != 0) ? data.val1 : kCGNullDirectDisplay;
    return kCGNullDirectDisplay;
}

uint32_t CGDisplayModelNumber(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplayModelNumber, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return data.val1;
    return 0xFFFFFFFF;
}

uint32_t CGDisplayPrimaryDisplay(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplayPrimaryDisplay, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return data.val1;
    return display;
}

double CGDisplayRotation(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplayRotation, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return (double)(data.val1);
    return 0;
}

CGSize CGDisplayScreenSize(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplayScreenSize, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return NSMakeSize(data.val1, data.val2);
    return NSZeroSize;
}

uint32_t CGDisplaySerialNumber(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplaySerialNumber, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return data.val1;
    return 0xFFFFFFFF;
}

uint32_t CGDisplayUnitNumber(CGDirectDisplayID display) {
    struct wsRPCSimple data = { kCGDisplayUnitNumber, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return data.val1;
    return 0xFFFFFFFF;
}

boolean_t CGDisplayUsesOpenGLAcceleration(CGDirectDisplayID display) {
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
    struct wsRPCSimple data = { kCGDisplayVendorNumber, 4 };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS)
        return data.val1;
    return 0xFFFFFFFF;
}

// Registering for Notification of Config Changes
CGError CGDisplayRegisterReconfigurationCallback(CGDisplayReconfigurationCallBack callback, void *userInfo) {
    return kCGErrorFailure; // FIXME: not yet implemented
}

CGError CGDisplayRemoveReconfigurationCallback(CGDisplayReconfigurationCallBack callback, void *userInfo) {
    return kCGErrorFailure; // FIXME: not yet implemented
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

// Creating and Managing Display Modes
CGDisplayModeRef CGDisplayCopyDisplayMode(CGDirectDisplayID display) {
    struct wsRPCSimple data = { {kCGDisplayCopyDisplayMode, 4} };
    data.val1 = display;
    struct {
        struct wsRPCBase base;
        struct CGDisplayMode mode;
    } reply;
    int len = sizeof(reply);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &reply, &len);
    if(ret == KERN_SUCCESS) {
        if(reply.base.len > 0) {
            struct CGDisplayMode *ret = calloc(sizeof(struct CGDisplayMode), 1);
            if(ret) {
                memcpy(ret, &reply.mode, sizeof(struct CGDisplayMode));
                // we don't retain ret because it already has a refcount from WS
            }
            return ret;
        }
    }
    return NULL;
}

CFArrayRef CGDisplayCopyAllDisplayModes(CGDirectDisplayID display, CFDictionaryRef options) {
    struct wsRPCSimple data = { {kCGDisplayCopyAllDisplayModes, 4} };
    data.val1 = display;
    struct {
        struct wsRPCBase base;
        struct CGDisplayMode mode[32];
    } reply;
    int len = sizeof(reply);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &reply, &len);
    if(ret == KERN_SUCCESS) {
        if(reply.base.len > 0) {
            CFMutableArrayRef entries = CFArrayCreateMutable(NULL, 
                    reply.base.len / sizeof(struct CGDisplayMode), NULL);
            for(int i = 0; i < reply.base.len / sizeof(struct CGDisplayMode); ++i) {
                struct CGDisplayMode *entry = calloc(sizeof(struct CGDisplayMode), 1);
                if(entry) {
                    memcpy(entry, &reply.mode[i], sizeof(struct CGDisplayMode));
                    // we don't retain entry because it already has a refcount from WS
                    CFArrayAppendValue(entries, entry);
                }
            }
            CFRetain(entries);
            return entries;
        }
    }
    return NULL;

}

CGError CGDisplaySetDisplayMode(CGDirectDisplayID display, CGDisplayModeRef mode, CFDictionaryRef options) {
    if(mode == NULL)
        return kCGErrorIllegalArgument;

    struct {
        struct wsRPCBase base;
        uint32_t display;
        struct CGDisplayMode mode;
    } data = {
        .base = { kCGDisplaySetDisplayMode, 4 + sizeof(struct CGDisplayMode) }
    };

    data.display = display;
    memcpy(&data.mode, mode, sizeof(data.mode));

    struct wsRPCSimple reply = {0};
    int len = sizeof(reply);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &reply, &len);

    if(ret == KERN_SUCCESS) {
        return reply.val1;
    }
    return kCGErrorFailure;
}

CGDisplayModeRef CGDisplayModeRetain(CGDisplayModeRef mode) {
    if(mode != NULL) {
        int one = 1;
        __sync_fetch_and_add(&(mode->refcount), one);
    }
    return mode;
}

void CGDisplayModeRelease(CGDisplayModeRef mode) {
    if(mode == NULL)
        return;

    int one = 1;
    int count = __sync_fetch_and_sub(&(mode->refcount), one);

    if(count == 1) // we just released the last ref
        free(mode);
}

// Getting Information About a Display Mode
size_t CGDisplayModeGetWidth(CGDisplayModeRef mode) {
    if(mode == NULL)
        return 0;
    return mode->width;
}

size_t CGDisplayModeGetHeight(CGDisplayModeRef mode) {
    if(mode == NULL)
        return 0;
    return mode->height;
}

double CGDisplayModeGetRefreshRate(CGDisplayModeRef mode) {
    if(mode == NULL)
        return 0;
    return mode->refresh;
}

uint32_t CGDisplayModeGetIOFlags(CGDisplayModeRef mode) {
    if(mode == NULL)
        return 0;
    return mode->flags;
}

int32_t CGDisplayModeGetIODisplayModeID(CGDisplayModeRef mode) {
    return 0;
}

bool CGDisplayModeIsUsableForDesktopGUI(CGDisplayModeRef mode) {
    if(mode == NULL)
        return false;
    if(mode->width >= 1024 && mode->height >= 768 && mode->depth >= 24)
        return true;
    return false;
}

CFTypeID CGDisplayModeGetTypeID(void) {
    return 0; // FIXME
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

// Controlling the Mouse Cursor
CGError CGDisplayHideCursor(CGDirectDisplayID display) {
    struct wsRPCSimple data = { {kCGDisplayHideCursor, 0}, 0, 0, 0, 0 };
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);

    if(ret == KERN_SUCCESS) {
        return data.val1;
    }
    return kCGErrorFailure;
}

CGError CGDisplayShowCursor(CGDirectDisplayID display) {
    struct wsRPCSimple data = { {kCGDisplayShowCursor, 0}, 0, 0, 0, 0 };
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);

    if(ret == KERN_SUCCESS) {
        return data.val1;
    }
    return kCGErrorFailure;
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

// Private functions

static uint32_t CGDisplayStateFlags(CGDirectDisplayID display) {
    struct wsRPCSimple data = { {kCGDisplayStateFlags, 4} };
    data.val1 = display;
    int len = sizeof(data);
    kern_return_t ret = _windowServerRPC(&data, sizeof(data), &data, &len);
    if(ret == KERN_SUCCESS) 
        return data.val1;
    return 0;
}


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

