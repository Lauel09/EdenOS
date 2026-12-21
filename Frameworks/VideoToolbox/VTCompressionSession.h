/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTCOMPRESSIONSESSION_H
#define EDEN_VIDEOTOOLBOX_VTCOMPRESSIONSESSION_H

#include <VideoToolbox/VTBase.h>
#include <VideoToolbox/VTErrors.h>
#include <VideoToolbox/VTSession.h>
#include <VideoToolbox/VTCompressionProperties.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OpaqueVTCompressionSession *VTCompressionSessionRef;

typedef void (*VTCompressionOutputCallback)(
    void *outputCallbackRefCon,
    void *sourceFrameRefCon,
    OSStatus status,
    VTEncodeInfoFlags infoFlags,
    CMSampleBufferRef sampleBuffer);

#if __BLOCKS__
typedef void (^VTCompressionOutputHandler)(
    OSStatus status,
    VTEncodeInfoFlags infoFlags,
    CMSampleBufferRef sampleBuffer);
#endif

VT_EXPORT const CFStringRef kVTVideoEncoderSpecification_EncoderID;

VT_EXPORT CFTypeID VTCompressionSessionGetTypeID(void);

VT_EXPORT OSStatus VTCompressionSessionCreate(
    CFAllocatorRef allocator,
    int32_t width,
    int32_t height,
    CMVideoCodecType codecType,
    CFDictionaryRef encoderSpecification,
    CFDictionaryRef sourceImageBufferAttributes,
    CFAllocatorRef compressedDataAllocator,
    VTCompressionOutputCallback outputCallback,
    void *outputCallbackRefCon,
    VTCompressionSessionRef *compressionSessionOut);

VT_EXPORT void VTCompressionSessionInvalidate(VTCompressionSessionRef session);

VT_EXPORT CVPixelBufferPoolRef VTCompressionSessionGetPixelBufferPool(
    VTCompressionSessionRef session);

VT_EXPORT OSStatus VTCompressionSessionPrepareToEncodeFrames(
    VTCompressionSessionRef session);

VT_EXPORT OSStatus VTCompressionSessionEncodeFrame(
    VTCompressionSessionRef session,
    CVImageBufferRef imageBuffer,
    CMTime presentationTimeStamp,
    CMTime duration,
    CFDictionaryRef frameProperties,
    void *sourceFrameRefCon,
    VTEncodeInfoFlags *infoFlagsOut);

#if __BLOCKS__
VT_EXPORT OSStatus VTCompressionSessionEncodeFrameWithOutputHandler(
    VTCompressionSessionRef session,
    CVImageBufferRef imageBuffer,
    CMTime presentationTimeStamp,
    CMTime duration,
    CFDictionaryRef frameProperties,
    VTEncodeInfoFlags *infoFlagsOut,
    VTCompressionOutputHandler outputHandler);
#endif

VT_EXPORT OSStatus VTCompressionSessionCompleteFrames(
    VTCompressionSessionRef session,
    CMTime completeUntilPresentationTimeStamp);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTCOMPRESSIONSESSION_H */
