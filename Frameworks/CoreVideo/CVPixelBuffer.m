/* SPDX-License-Identifier: MPL-2.0 */
/* CVPixelBuffer: IOSurface-backed and heap-backed image buffers with planar
   and packed layouts, lock/base-address accounting, CVPixelBufferPool
   recycling, and CVBuffer attachments. */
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
const CFStringRef kCVPixelBufferOpenGLCompatibilityKey = CFSTR("OpenGLCompatibility");
const CFStringRef kCVPixelBufferIOSurfaceOpenGLTextureCompatibilityKey = CFSTR("IOSurfaceOpenGLTextureCompatibility");
const CFStringRef kCVPixelBufferIOSurfaceOpenGLFBOCompatibilityKey = CFSTR("IOSurfaceOpenGLFBOCompatibility");
const CFStringRef kCVPixelBufferIOSurfaceCoreAnimationCompatibilityKey = CFSTR("IOSurfaceCoreAnimationCompatibility");

typedef void (*CVPoolRecycleFn)(void *poolState, IOSurfaceRef surface, void *heapBuf, size_t dataSize);

typedef struct {
    OSType pf;
    uint8_t planes;
    uint8_t bpp;       /* plane 0 bytes per pixel/element */
    uint8_t chromaBpe; /* chroma plane(s) bytes per element: 2 for NV12 (CbCr), 1 for YUV420P */
    uint8_t subsW;
    uint8_t subsH;
} CVFormatInfo;

static const CVFormatInfo kFormats[] = {
    { 'BGRA', 1, 4, 0, 1, 1 },
    { 'RGBA', 1, 4, 0, 1, 1 },
    { 'ABGR', 1, 4, 0, 1, 1 },
    { 0x00000020, 1, 4, 0, 1, 1 }, /* 32ARGB */
    { 'L008', 1, 1, 0, 1, 1 },
    { '2vuy', 1, 2, 0, 1, 1 },
    { 'yuvs', 1, 2, 0, 1, 1 },
    { '420v', 2, 1, 2, 2, 2 },     /* NV12 video range: Y (1 B/px) + CbCr (2 B/chroma-sample) */
    { '420f', 2, 1, 2, 2, 2 },     /* NV12 full range */
    { 'y420', 3, 1, 1, 2, 2 },     /* I420 planar: Y + U + V (1 B/sample each) */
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
    size_t planeBpe[4];
    size_t planeBpr[4];
    size_t planeOffset[4];
    void *planeBaseAddress[4];
    int hasPlanarBaseAddresses;
    void *planarDataPtr;
    int lockCount;
    CVPixelBufferLockFlags lockFlags;
    int ownsMemory;
    void (*releaseCallback)(void *releaseRefCon, const void *baseAddress);
    CVPixelBufferReleasePlanarBytesCallback releasePlanarCallback;
    void *releaseRefCon;
    void *poolState;
    CVPoolRecycleFn poolRecycleFn;
    OSType pixelFormat;
    pthread_mutex_t lock;
} CVPixelBufferStorage;

static pthread_once_t cvOnce = PTHREAD_ONCE_INIT;
static CFTypeID cvTypeID = _kCFRuntimeNotATypeID;

static void cvFinalize(CFTypeRef cf) {
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)(uintptr_t)cf;
    if (pb->poolRecycleFn) {
        IOSurfaceRef s = pb->iosurface;
        void *heap = pb->ownsMemory ? pb->baseAddress : NULL;
        size_t dsz = pb->dataSize;
        pb->iosurface = NULL;
        pb->baseAddress = NULL;
        pb->ownsMemory = 0;
        pb->poolRecycleFn(pb->poolState, s, heap, dsz);
    } else {
        if (pb->iosurface) CFRelease(pb->iosurface);
        if (pb->releasePlanarCallback) {
            const void *planeAddrs[4];
            int n = pb->planeCount < 4 ? pb->planeCount : 4;
            for (int i = 0; i < n; i++) planeAddrs[i] = pb->planeBaseAddress[i];
            pb->releasePlanarCallback(pb->releaseRefCon, pb->planarDataPtr,
                                      pb->dataSize, (size_t)pb->planeCount, planeAddrs);
        } else if (pb->releaseCallback) {
            pb->releaseCallback(pb->releaseRefCon, pb->baseAddress);
        } else if (pb->ownsMemory) {
            free(pb->baseAddress);
        }
    }
    for (int i = 0; i < 2; i++)
        if (pb->buf.attachments[i]) CFRelease(pb->buf.attachments[i]);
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

static size_t alignUp(size_t v, size_t a) {
    if (a < 64) a = 64;
    return (v + a - 1) & ~(a - 1);
}

static size_t requestedAlignment(CFDictionaryRef attrs) {
    size_t align = 64;
    if (attrs) {
        CFTypeRef v = CFDictionaryGetValue(attrs, kCVPixelBufferBytesPerRowAlignmentKey);
        if (v && CFGetTypeID(v) == CFNumberGetTypeID()) {
            long long av = 0;
            if (CFNumberGetValue((CFNumberRef)v, kCFNumberLongLongType, &av) && av > 64) {
                size_t u = (size_t)av;
                /* Round up to power of two if needed */
                if ((u & (u - 1)) == 0 && u <= 4096) align = u;
            }
        }
    }
    return align;
}

static void computeGeometry(CVPixelBufferStorage *pb, const CVFormatInfo *fi, size_t w, size_t h, size_t align) {
    pb->planeCount = fi->planes;
    size_t off = 0;
    for (int i = 0; i < fi->planes; i++) {
        size_t pw = i ? (w + fi->subsW - 1) / fi->subsW : w;
        size_t ph = i ? (h + fi->subsH - 1) / fi->subsH : h;
        size_t bpe = i ? (size_t)fi->chromaBpe : (size_t)fi->bpp;
        size_t bpr = alignUp(pw * bpe, align);
        pb->planeWidth[i] = pw;
        pb->planeHeight[i] = ph;
        pb->planeBpe[i] = bpe;
        pb->planeBpr[i] = bpr;
        pb->planeOffset[i] = off;
        off = alignUp(off + bpr * ph, 64);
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
            setint(pd, kIOSurfacePlaneBytesPerElement, (long long)pb->planeBpe[i]);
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

static void syncGeometryFromIOSurface(CVPixelBufferStorage *pb, IOSurfaceRef surface, const CVFormatInfo *fi) {
    size_t sp = IOSurfaceGetPlaneCount(surface);
    if (sp > 1 && sp <= 4) {
        pb->planeCount = (int)sp;
        for (size_t i = 0; i < sp; i++) {
            pb->planeWidth[i] = IOSurfaceGetWidthOfPlane(surface, i);
            pb->planeHeight[i] = IOSurfaceGetHeightOfPlane(surface, i);
            pb->planeBpe[i] = IOSurfaceGetBytesPerElementOfPlane(surface, i);
            pb->planeBpr[i] = IOSurfaceGetBytesPerRowOfPlane(surface, i);
            pb->planeOffset[i] = IOSurfaceGetOffsetOfPlane(surface, i);
        }
        pb->bytesPerRow = pb->planeBpr[0];
        pb->dataSize = IOSurfaceGetAllocSize(surface);
    } else if (fi && fi->planes > 1) {
        /* Fallback if surface has planar pixel format without plane dicts */
        computeGeometry(pb, fi, IOSurfaceGetWidth(surface), IOSurfaceGetHeight(surface), 64);
    } else {
        pb->planeCount = 1;
        pb->planeWidth[0] = IOSurfaceGetWidth(surface);
        pb->planeHeight[0] = IOSurfaceGetHeight(surface);
        pb->planeBpe[0] = IOSurfaceGetBytesPerElement(surface);
        pb->planeBpr[0] = IOSurfaceGetBytesPerRow(surface);
        pb->planeOffset[0] = 0;
        pb->bytesPerRow = pb->planeBpr[0];
        pb->dataSize = pb->bytesPerRow * pb->planeHeight[0];
    }
}

CVReturn _CVPixelBufferCreateWithRecycledBacking(
    size_t width, size_t height, OSType pf, CFDictionaryRef attrs,
    int wantIOSurface, IOSurfaceRef recycledSurface, void *recycledHeap, size_t recycledHeapSize,
    void *poolState, CVPoolRecycleFn recycleFn, CVPixelBufferRef *out)
{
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
    computeGeometry(pb, fi, width, height, requestedAlignment(attrs));
    if (wantIOSurface) {
        IOSurfaceRef s = recycledSurface ? recycledSurface : createIOSurface(pb, attrs, width, height, pf, fi);
        if (!s) { CFRelease(pb); return kCVReturnAllocationFailed; }
        pb->iosurface = s;
        pb->baseAddress = IOSurfaceGetBaseAddress(s);
        syncGeometryFromIOSurface(pb, s, fi);
    } else {
        if (recycledHeap && recycledHeapSize >= pb->dataSize) {
            pb->baseAddress = recycledHeap;
        } else {
            if (recycledHeap) free(recycledHeap);
            pb->baseAddress = calloc(1, pb->dataSize ? pb->dataSize : 1);
            if (!pb->baseAddress) { CFRelease(pb); return kCVReturnAllocationFailed; }
        }
        pb->ownsMemory = 1;
    }
    pb->poolState = poolState;
    pb->poolRecycleFn = recycleFn;
    *out = (CVPixelBufferRef)pb;
    return kCVReturnSuccess;
}

static CVReturn cvCreateCommon(size_t width, size_t height, OSType pf, CFDictionaryRef attrs,
                               int wantIOSurface, CVPixelBufferRef *out) {
    return _CVPixelBufferCreateWithRecycledBacking(
        width, height, pf, attrs, wantIOSurface, NULL, NULL, 0, NULL, NULL, out);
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
    if (width == 0 || height == 0 || !baseAddress || bytesPerRow == 0)
        return kCVReturnInvalidArgument;
    CVPixelBufferStorage *pb = cvAlloc();
    if (!pb) return kCVReturnAllocationFailed;
    pb->pixelFormat = pixelFormatType;
    pb->buf.width = (int32_t)width;
    pb->buf.height = (int32_t)height;
    pb->planeCount = 1;
    pb->planeWidth[0] = width;
    pb->planeHeight[0] = height;
    pb->planeBpe[0] = fi->bpp;
    pb->planeBpr[0] = bytesPerRow;
    pb->bytesPerRow = bytesPerRow;
    pb->dataSize = bytesPerRow * height;
    pb->baseAddress = baseAddress;
    pb->releaseCallback = releaseCallback;
    pb->releaseRefCon = releaseRefCon;
    *pixelBufferOut = (CVPixelBufferRef)pb;
    return kCVReturnSuccess;
}

CVReturn CVPixelBufferCreateWithPlanarBytes(CFAllocatorRef allocator, size_t width, size_t height,
                                            OSType pixelFormatType, void *dataPtr, size_t dataSize,
                                            size_t numberOfPlanes, void *planeBaseAddress[],
                                            size_t planeWidth[], size_t planeHeight[],
                                            size_t planeBytesPerRow[],
                                            CVPixelBufferReleasePlanarBytesCallback releaseCallback,
                                            void *releaseRefCon, CFDictionaryRef pixelBufferAttributes,
                                            CVPixelBufferRef *pixelBufferOut) {
    (void)allocator; (void)pixelBufferAttributes;
    if (!pixelBufferOut) return kCVReturnInvalidArgument;
    *pixelBufferOut = NULL;
    if (width == 0 || height == 0 || numberOfPlanes == 0 || numberOfPlanes > 4)
        return kCVReturnInvalidArgument;
    if (!planeBaseAddress || !planeWidth || !planeHeight || !planeBytesPerRow)
        return kCVReturnInvalidArgument;
    for (size_t i = 0; i < numberOfPlanes; i++) {
        if (!planeBaseAddress[i] || planeWidth[i] == 0 || planeHeight[i] == 0 || planeBytesPerRow[i] == 0)
            return kCVReturnInvalidArgument;
    }
    CVPixelBufferStorage *pb = cvAlloc();
    if (!pb) return kCVReturnAllocationFailed;
    pb->pixelFormat = pixelFormatType;
    pb->buf.width = (int32_t)width;
    pb->buf.height = (int32_t)height;
    pb->planeCount = (int)numberOfPlanes;
    pb->hasPlanarBaseAddresses = 1;
    pb->planarDataPtr = dataPtr;
    pb->baseAddress = dataPtr ? dataPtr : planeBaseAddress[0];
    pb->dataSize = dataSize;
    pb->bytesPerRow = planeBytesPerRow[0];
    for (size_t i = 0; i < numberOfPlanes; i++) {
        pb->planeBaseAddress[i] = planeBaseAddress[i];
        pb->planeWidth[i] = planeWidth[i];
        pb->planeHeight[i] = planeHeight[i];
        pb->planeBpr[i] = planeBytesPerRow[i];
        pb->planeBpe[i] = 1;
        pb->planeOffset[i] = 0;
    }
    pb->releasePlanarCallback = releaseCallback;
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
    if (!fi) return kCVReturnInvalidPixelFormat;
    CVPixelBufferStorage *pb = cvAlloc();
    if (!pb) return kCVReturnAllocationFailed;
    pb->pixelFormat = pf;
    pb->buf.width = (int32_t)w;
    pb->buf.height = (int32_t)h;
    CFRetain(surface);
    pb->iosurface = surface;
    pb->baseAddress = IOSurfaceGetBaseAddress(surface);
    syncGeometryFromIOSurface(pb, surface, fi);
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
            pb->baseAddress = IOSurfaceGetBaseAddress(pb->iosurface);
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
    if (pb->lockCount <= 0) {
        pthread_mutex_unlock(&pb->lock);
        return kCVReturnError;
    }
    pb->lockCount--;
    if (pb->lockCount == 0 && pb->iosurface) {
        uint32_t seed = 0;
        IOSurfaceLockOptions o = (pb->lockFlags & kCVPixelBufferLock_ReadOnly) ? kIOSurfaceLockReadOnly : 0;
        IOSurfaceUnlock(pb->iosurface, o, &seed);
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
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    return pb->planeCount > 1 || pb->hasPlanarBaseAddresses;
}
size_t CVPixelBufferGetPlaneCount(CVPixelBufferRef pixelBuffer) {
    if (!pixelBuffer) return 0;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    return (pb->planeCount > 1 || pb->hasPlanarBaseAddresses) ? (size_t)pb->planeCount : 0;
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
    if (pb->hasPlanarBaseAddresses) return pb->planeBaseAddress[planeIndex];
    return (char *)pb->baseAddress + pb->planeOffset[planeIndex];
}
size_t CVPixelBufferGetBytesPerRowOfPlane(CVPixelBufferRef pixelBuffer, size_t planeIndex) {
    if (!pixelBuffer) return 0;
    CVPixelBufferStorage *pb = (CVPixelBufferStorage *)pixelBuffer;
    return planeIndex < (size_t)pb->planeCount ? pb->planeBpr[planeIndex] : 0;
}
