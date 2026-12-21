/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREVIDEO_CVPIXELBUFFERPOOL_H
#define EDEN_COREVIDEO_CVPIXELBUFFERPOOL_H

#import <CoreVideo/CVBase.h>
#import <CoreVideo/CVReturn.h>
#import <CoreVideo/CVPixelBuffer.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct __CVPixelBufferPool *CVPixelBufferPoolRef;

COREVIDEO_EXPORT const CFStringRef kCVPixelBufferPoolMinimumBufferCountKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferPoolMaximumBufferAgeKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferPoolAllocationThresholdKey;
COREVIDEO_EXPORT const CFStringRef kCVPixelBufferPoolFreeBufferNotification;

typedef CF_OPTIONS(CVOptionFlags, CVPixelBufferPoolFlushFlags) {
    kCVPixelBufferPoolFlushExcessBuffers = 1,
};

COREVIDEO_EXPORT CFTypeID CVPixelBufferPoolGetTypeID(void);
COREVIDEO_EXPORT CVPixelBufferPoolRef CVPixelBufferPoolRetain(CVPixelBufferPoolRef pixelBufferPool);
COREVIDEO_EXPORT void CVPixelBufferPoolRelease(CVPixelBufferPoolRef pixelBufferPool);

COREVIDEO_EXPORT CVReturn CVPixelBufferPoolCreate(
    CFAllocatorRef allocator,
    CFDictionaryRef poolAttributes,
    CFDictionaryRef pixelBufferAttributes,
    CVPixelBufferPoolRef *poolOut);

COREVIDEO_EXPORT CFDictionaryRef CVPixelBufferPoolGetAttributes(CVPixelBufferPoolRef pool);
COREVIDEO_EXPORT CFDictionaryRef CVPixelBufferPoolGetPixelBufferAttributes(CVPixelBufferPoolRef pool);

COREVIDEO_EXPORT CVReturn CVPixelBufferPoolCreatePixelBuffer(
    CFAllocatorRef allocator,
    CVPixelBufferPoolRef pixelBufferPool,
    CVPixelBufferRef *pixelBufferOut);

COREVIDEO_EXPORT CVReturn CVPixelBufferPoolCreatePixelBufferWithAuxAttributes(
    CFAllocatorRef allocator,
    CVPixelBufferPoolRef pixelBufferPool,
    CFDictionaryRef auxAttributes,
    CVPixelBufferRef *pixelBufferOut);

COREVIDEO_EXPORT void CVPixelBufferPoolFlush(
    CVPixelBufferPoolRef pool,
    CVPixelBufferPoolFlushFlags options);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREVIDEO_CVPIXELBUFFERPOOL_H */
