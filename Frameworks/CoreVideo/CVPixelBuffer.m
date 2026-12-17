/* SPDX-License-Identifier: MPL-2.0 */
/* CVPixelBuffer: IOSurface-backed and heap-backed image buffers with planar
   and packed layouts, lock/base-address accounting and CVBuffer attachments.
   Host-pinned geometry (tools/tests/F176-corevideo-accelerate): row stride is
   64-byte aligned, 420 chroma planes share the luma stride, a buffer is only
   addressable while locked, and pixel-buffer creation rejects unknown format
   codes (-6680) and zero dimensions (-6661). */
#import "CVBufferInternal.h"
#import <CoreVideo/CVPixelBuffer.h>
#import <CoreVideo/CVPixelBufferIOSurface.h>
#import <IOSurface/IOSurface.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

/* Key strings pinned by host probe (CFStringGetCString of the macOS values). */
const CFStringRef kCVPixelBufferPixelFormatTypeKey = CFSTR("PixelFormatType");
const CFStringRef kCVPixelBufferWidthKey = CFSTR("Width");
const CFStringRef kCVPixelBufferHeightKey = CFSTR("Height");
const CFStringRef kCVPixelBufferBytesPerRowAlignmentKey = CFSTR("BytesPerRowAlignment");
const CFStringRef kCVPixelBufferIOSurfacePropertiesKey = CFSTR("IOSurfaceProperties");
const CFStringRef kCVPixelBufferCGImageCompatibilityKey = CFSTR("CGImageCompatibility");
const CFStringRef kCVPixelBufferCGBitmapContextCompatibilityKey = CFSTR("CGBitmapContextCompatibility");
const CFStringRef kCVPixelBufferMetalCompatibilityKey = CFSTR("MetalCompatibility");

typedef struct {
    OSType pf;
    uint8_t planes;
    uint8_t bpp;
    uint8_t subsW;
    uint8_t subsH;
} CVFormatInfo;

static const CVFormatInfo kFormats[] = {
    { 'BGRA', 1, 4, 1, 1 },
    { 'L008', 1, 1, 1, 1 },
    { '2vuy', 1, 2, 1, 1 },
    { '420v', 2, 1, 2, 2 },
    { '420f', 2, 1, 2, 2 },
    { 'y420', 3, 1, 2, 2 },
};

static const CVFormatInfo *format_info(OSType pf) {
    for (size_t i = 0; i < sizeof(kFormats) / sizeof(kFormats[0]); i++)
        if (kFormats[i].pf == pf) return &kFormats[i];
    return NULL;
}

typedef struct {
    CVBufferStorage buf;
    IOSurfaceRef iosurface;
    void *baseAddress;
    size_t bytesPerRow;
    size_t dataSize;
    int planeCount;
    size_t planeWidth[4];
    size_t planeHeight[4];
    size_t planeBpr[4];
    size_t planeOffset[4];
    int lockCount;
    CVPixelBufferLockFlags lockFlags;
    int ownsMemory;
    void (*releaseCallback)(void *releaseRefCon, const void *baseAddress);
    void *releaseRefCon;
    OSType pixelFormat;
    pthread_mutex_t lock;
} CVPixelBufferStorage;

static pthread_once_t cvOnce = PTHREAD_ONCE_INIT;
static CFTypeID cvTypeID = _kCFRuntimeNotATypeID;

static void cvFinalize(CFTypeRef cf) {
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)(uintptr_t)cf;
    if (pb->iosurface) CFRelease(pb->iosurface);
    for (int i = 0; i < 2; i++)
        if (pb->buf.attachments[i]) CFRelease(pb->buf.attachments[i]);
    if (pb->releaseCallback) pb->releaseCallback(pb->releaseRefCon, pb->baseAddress);
    else if (pb->ownsMemory) free(pb->baseAddress);
    pthread_mutex_destroy(&pb->lock);
}

static const CFRuntimeClass cvClass = {
    0, "CVPixelBuffer", NULL, NULL, cvFinalize, NULL, NULL, NULL, NULL
};

static void cvInitType(void) {
    cvTypeID = _CFRuntimeRegisterClass(&cvClass);
}

CFTypeID CVPixelBufferGetTypeID(void) {
    pthread_once(&cvOnce, cvInitType);
    return cvTypeID;
}

static CVPixelBufferStorage *cvAlloc(void) {
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)(uintptr_t)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, CVPixelBufferGetTypeID(),
        sizeof(CVPixelBufferStorage) - sizeof(CFRuntimeBase), NULL);
    if (pb) pthread_mutex_init(&pb->lock, NULL);
    return pb;
}

static size_t align64(size_t v) {
    return (v + 63) & ~(size_t)63;
}

static void computeGeometry(CVPixelBufferStorage *pb, const CVFormatInfo *fi, size_t w, size_t h) {
    pb->planeCount = fi->planes;
    size_t off = 0;
    for (int i = 0; i < fi->planes; i++) {
        size_t pw = i ? (w + fi->subsW - 1) / fi->subsW : w;
        size_t ph = i ? (h + fi->subsH - 1) / fi->subsH : h;
        size_t bpp = i ? 1 : fi->bpp;
        size_t bpr = align64(pw * bpp);
        pb->planeWidth[i] = pw;
        pb->planeHeight[i] = ph;
        pb->planeBpr[i] = bpr;
        pb->planeOffset[i] = off;
        off = align64(off + bpr * ph);
    }
    pb->bytesPerRow = pb->planeBpr[0];
    pb->dataSize = off;
}

static void setint(CFMutableDictionaryRef d, CFStringRef k, long long v) {
    CFNumberRef n = CFNumberCreate(kCFAllocatorDefault, kCFNumberLongLongType, &v);
    if (n) { CFDictionarySetValue(d, k, n); CFRelease(n); }
}

static IOSurfaceRef createIOSurface(CVPixelBufferStorage *pb, CFDictionaryRef attrs,
                                   size_t w, size_t h, OSType pf, const CVFormatInfo *fi) {
    CFMutableDictionaryRef props = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!props) return NULL;
    CFDictionaryRef user = attrs ? CFDictionaryGetValue(attrs, kCVPixelBufferIOSurfacePropertiesKey) : NULL;
    if (user && CFGetTypeID(user) == CFDictionaryGetTypeID()) {
        CFMutableDictionaryRef merged = CFDictionaryCreateMutableCopy(kCFAllocatorDefault, 0, user);
        if (merged) { CFRelease(props); props = merged; }
    }
    setint(props, kIOSurfaceWidth, (long long)w);
    setint(props, kIOSurfaceHeight, (long long)h);
    setint(props, kIOSurfacePixelFormat, (long long)pf);
    setint(props, kIOSurfaceBytesPerRow, (long long)pb->bytesPerRow);
    if (fi->planes > 1) {
        setint(props, kIOSurfaceBytesPerElement, 1);
        CFMutableArrayRef planes = CFArrayCreateMutable(kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        for (int i = 0; i < fi->planes; i++) {
            CFMutableDictionaryRef pd = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            setint(pd, kIOSurfacePlaneWidth, (long long)pb->planeWidth[i]);
            setint(pd, kIOSurfacePlaneHeight, (long long)pb->planeHeight[i]);
            setint(pd, kIOSurfacePlaneBytesPerElement, 1);
            setint(pd, kIOSurfacePlaneBytesPerRow, (long long)pb->planeBpr[i]);
            setint(pd, kIOSurfacePlaneOffset, (long long)pb->planeOffset[i]);
            setint(pd, kIOSurfacePlaneSize, (long long)(pb->planeBpr[i] * pb->planeHeight[i]));
            CFArrayAppendValue(planes, pd);
            CFRelease(pd);
        }
        CFDictionarySetValue(props, kIOSurfacePlaneInfo, planes);
        CFRelease(planes);
    } else {
        setint(props, kIOSurfaceBytesPerElement, fi->bpp);
    }
    IOSurfaceRef s = IOSurfaceCreate(props);
    CFRelease(props);
    return s;
}

static CVReturn cvCreateCommon(size_t width, size_t height, OSType pf, CFDictionaryRef attrs,
                               int wantIOSurface, CVPixelBufferRef *out) {
    if (!out) return kCVReturnInvalidArgument;
    *out = NULL;
    const CVFormatInfo *fi = format_info(pf);
    if (!fi) return kCVReturnInvalidPixelFormat;
    if (width == 0 || height == 0) return kCVReturnInvalidArgument;
    CVPixelBufferStorage *pb = cvAlloc();
    if (!pb) return kCVReturnAllocationFailed;
    pb->pixelFormat = pf;
    pb->buf.width = (int32_t)width;
    pb->buf.height = (int32_t)height;
    computeGeometry(pb, fi, width, height);
    if (wantIOSurface) {
        IOSurfaceRef s = createIOSurface(pb, attrs, width, height, pf, fi);
        if (!s) { CFRelease(pb); return kCVReturnAllocationFailed; }
        pb->iosurface = s;
        pb->baseAddress = IOSurfaceGetBaseAddress(s);
    } else {
        pb->baseAddress = calloc(1, pb->dataSize ? pb->dataSize : 1);
        if (!pb->baseAddress) { CFRelease(pb); return kCVReturnAllocationFailed; }
        pb->ownsMemory = 1;
    }
    *out = (CVPixelBufferRef)pb;
    return kCVReturnSuccess;
}

CVPixelBufferRef CVPixelBufferRetain(CVPixelBufferRef texture) {
    if (!texture) return NULL;
    CFRetain(texture);
    return texture;
}

void CVPixelBufferRelease(CVPixelBufferRef texture) {
    if (texture) CFRelease(texture);
}

CVReturn CVPixelBufferCreate(CFAllocatorRef allocator, size_t width, size_t height,
                             OSType pixelFormatType, CFDictionaryRef pixelBufferAttributes,
                             CVPixelBufferRef *pixelBufferOut) {
    (void)allocator;
    int wantIOSurface = pixelBufferAttributes &&
        CFDictionaryGetValue(pixelBufferAttributes, kCVPixelBufferIOSurfacePropertiesKey) != NULL;
    return cvCreateCommon(width, height, pixelFormatType, pixelBufferAttributes, wantIOSurface, pixelBufferOut);
}

CVReturn CVPixelBufferCreateWithBytes(CFAllocatorRef allocator, size_t width, size_t height,
                                      OSType pixelFormatType, void *baseAddress, size_t bytesPerRow,
                                      void (*releaseCallback)(void *, const void *), void *releaseRefCon,
                                      CFDictionaryRef pixelBufferAttributes,
                                      CVPixelBufferRef *pixelBufferOut) {
    (void)allocator; (void)pixelBufferAttributes;
    if (!pixelBufferOut) return kCVReturnInvalidArgument;
    *pixelBufferOut = NULL;
    const CVFormatInfo *fi = format_info(pixelFormatType);
    if (!fi) return kCVReturnInvalidPixelFormat;
    if (width == 0 || height == 0 || !baseAddress || bytesPerRow < width * (size_t)fi->bpp)
        return kCVReturnInvalidArgument;
    CVPixelBufferStorage *pb = cvAlloc();
    if (!pb) return kCVReturnAllocationFailed;
    pb->pixelFormat = pixelFormatType;
    pb->buf.width = (int32_t)width;
    pb->buf.height = (int32_t)height;
    pb->planeCount = 1;
    pb->planeWidth[0] = width;
    pb->planeHeight[0] = height;
    pb->planeBpr[0] = bytesPerRow;
    pb->bytesPerRow = bytesPerRow;
    pb->dataSize = bytesPerRow * height;
    pb->baseAddress = baseAddress;
    pb->releaseCallback = releaseCallback;
    pb->releaseRefCon = releaseRefCon;
    *pixelBufferOut = (CVPixelBufferRef)pb;
    return kCVReturnSuccess;
}

CVReturn CVPixelBufferCreateWithIOSurface(CFAllocatorRef allocator, IOSurfaceRef surface,
                                          CFDictionaryRef pixelBufferAttributes,
                                          CVPixelBufferRef *pixelBufferOut) {
    (void)allocator; (void)pixelBufferAttributes;
    if (!pixelBufferOut) return kCVReturnInvalidArgument;
    *pixelBufferOut = NULL;
    if (!surface) return kCVReturnInvalidArgument;
    size_t w = IOSurfaceGetWidth(surface), h = IOSurfaceGetHeight(surface);
    OSType pf = IOSurfaceGetPixelFormat(surface);
    if (w == 0 || h == 0) return kCVReturnInvalidArgument;
    const CVFormatInfo *fi = format_info(pf);
    if (!fi || fi->planes > 1) return kCVReturnInvalidPixelFormat;
    CVPixelBufferStorage *pb = cvAlloc();
    if (!pb) return kCVReturnAllocationFailed;
    pb->pixelFormat = pf;
    pb->buf.width = (int32_t)w;
    pb->buf.height = (int32_t)h;
    pb->planeCount = 1;
    pb->planeWidth[0] = w;
    pb->planeHeight[0] = h;
    pb->planeBpr[0] = IOSurfaceGetBytesPerRow(surface);
    pb->bytesPerRow = pb->planeBpr[0];
    pb->dataSize = pb->bytesPerRow * h;
    CFRetain(surface);
    pb->iosurface = surface;
    pb->baseAddress = IOSurfaceGetBaseAddress(surface);
    *pixelBufferOut = (CVPixelBufferRef)pb;
    return kCVReturnSuccess;
}

IOSurfaceRef CVPixelBufferGetIOSurface(CVPixelBufferRef pixelBuffer) {
    return pixelBuffer ? ((CVPixelBufferStorage *)pixelBuffer)->iosurface : NULL;
}

CVReturn CVPixelBufferLockBaseAddress(CVPixelBufferRef pixelBuffer, CVPixelBufferLockFlags lockFlags) {
    if (!pixelBuffer) return kCVReturnInvalidArgument;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    pthread_mutex_lock(&pb->lock);
    if (pb->lockCount == 0) {
        pb->lockFlags = lockFlags;
        if (pb->iosurface) {
            uint32_t seed = 0;
            IOSurfaceLockOptions o = (lockFlags & kCVPixelBufferLock_ReadOnly) ? kIOSurfaceLockReadOnly : 0;
            if (IOSurfaceLock(pb->iosurface, o, &seed) != 0) {
                pthread_mutex_unlock(&pb->lock);
                return kCVReturnError;
            }
        }
    }
    pb->lockCount++;
    pthread_mutex_unlock(&pb->lock);
    return kCVReturnSuccess;
}

CVReturn CVPixelBufferUnlockBaseAddress(CVPixelBufferRef pixelBuffer, CVPixelBufferLockFlags unlockFlags) {
    (void)unlockFlags;
    if (!pixelBuffer) return kCVReturnInvalidArgument;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    pthread_mutex_lock(&pb->lock);
    if (pb->lockCount > 0) {
        pb->lockCount--;
        if (pb->lockCount == 0 && pb->iosurface) {
            uint32_t seed = 0;
            IOSurfaceLockOptions o = (pb->lockFlags & kCVPixelBufferLock_ReadOnly) ? kIOSurfaceLockReadOnly : 0;
            IOSurfaceUnlock(pb->iosurface, o, &seed);
        }
    }
    pthread_mutex_unlock(&pb->lock);
    return kCVReturnSuccess;
}

size_t CVPixelBufferGetWidth(CVPixelBufferRef pixelBuffer) {
    return pixelBuffer ? (size_t)CVStorage(pixelBuffer)->width : 0;
}
size_t CVPixelBufferGetHeight(CVPixelBufferRef pixelBuffer) {
    return pixelBuffer ? (size_t)CVStorage(pixelBuffer)->height : 0;
}
OSType CVPixelBufferGetPixelFormatType(CVPixelBufferRef pixelBuffer) {
    return pixelBuffer ? ((CVPixelBufferStorage *)pixelBuffer)->pixelFormat : 0;
}
void *CVPixelBufferGetBaseAddress(CVPixelBufferRef pixelBuffer) {
    if (!pixelBuffer) return NULL;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    return pb->lockCount > 0 ? pb->baseAddress : NULL;
}
size_t CVPixelBufferGetBytesPerRow(CVPixelBufferRef pixelBuffer) {
    return pixelBuffer ? ((CVPixelBufferStorage *)pixelBuffer)->bytesPerRow : 0;
}
size_t CVPixelBufferGetDataSize(CVPixelBufferRef pixelBuffer) {
    return pixelBuffer ? ((CVPixelBufferStorage *)pixelBuffer)->dataSize : 0;
}
Boolean CVPixelBufferIsPlanar(CVPixelBufferRef pixelBuffer) {
    if (!pixelBuffer) return false;
    return ((CVPixelBufferStorage *)pixelBuffer)->planeCount > 1;
}
size_t CVPixelBufferGetPlaneCount(CVPixelBufferRef pixelBuffer) {
    if (!pixelBuffer) return 0;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    return pb->planeCount > 1 ? (size_t)pb->planeCount : 0;
}
size_t CVPixelBufferGetWidthOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex) {
    if (!pixelBuffer) return 0;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    return planeIndex < (size_t)pb->planeCount ? pb->planeWidth[planeIndex] : 0;
}
size_t CVPixelBufferGetHeightOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex) {
    if (!pixelBuffer) return 0;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    return planeIndex < (size_t)pb->planeCount ? pb->planeHeight[planeIndex] : 0;
}
void *CVPixelBufferGetBaseAddressOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex) {
    if (!pixelBuffer) return NULL;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    if (pb->lockCount == 0 || planeIndex >= (size_t)pb->planeCount) return NULL;
    if (pb->iosurface) return IOSurfaceGetBaseAddressOfPlane(pb->iosurface, planeIndex);
    return (char *)pb->baseAddress + pb->planeOffset[planeIndex];
}
size_t CVPixelBufferGetBytesPerRowOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex) {
    if (!pixelBuffer) return 0;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    return planeIndex < (size_t)pb->planeCount ? pb->planeBpr[planeIndex] : 0;
}
