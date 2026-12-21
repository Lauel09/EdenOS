/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTDECOMPRESSIONSESSION_H
#define EDEN_VIDEOTOOLBOX_VTDECOMPRESSIONSESSION_H

#include <VideoToolbox/VTBase.h>
#include <VideoToolbox/VTErrors.h>
#include <VideoToolbox/VTSession.h>
#include <VideoToolbox/VTDecompressionProperties.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OpaqueVTDecompressionSession *VTDecompressionSessionRef;

typedef void (*VTDecompressionOutputCallback)(
    void *decompressionOutputRefCon,
    void *sourceFrameRefCon,
    OSStatus status,
    VTDecodeInfoFlags infoFlags,
    CVImageBufferRef imageBuffer,
    CMTime presentationTimeStamp,
    CMTime presentationDuration);

struct VTDecompressionOutputCallbackRecord {
    VTDecompressionOutputCallback decompressionOutputCallback;
    void *decompressionOutputRefCon;
};
typedef struct VTDecompressionOutputCallbackRecord VTDecompressionOutputCallbackRecord;

#if __BLOCKS__
typedef void (^VTDecompressionOutputHandler)(
    OSStatus status,
    VTDecodeInfoFlags infoFlags,
    CVImageBufferRef imageBuffer,
    CMTime presentationTimeStamp,
    CMTime presentationDuration);
#endif

VT_EXPORT CFTypeID VTDecompressionSessionGetTypeID(void);

VT_EXPORT OSStatus VTDecompressionSessionCreate(
    CFAllocatorRef allocator,
    CMVideoFormatDescriptionRef videoFormatDescription,
    CFDictionaryRef videoDecoderSpecification,
    CFDictionaryRef destinationImageBufferAttributes,
    const VTDecompressionOutputCallbackRecord *outputCallback,
    VTDecompressionSessionRef *decompressionSessionOut);

VT_EXPORT void VTDecompressionSessionInvalidate(VTDecompressionSessionRef session);

VT_EXPORT OSStatus VTDecompressionSessionDecodeFrame(
    VTDecompressionSessionRef session,
    CMSampleBufferRef sampleBuffer,
    VTDecodeFrameFlags decodeFlags,
    void *sourceFrameRefCon,
    VTDecodeInfoFlags *infoFlagsOut);

#if __BLOCKS__
VT_EXPORT OSStatus VTDecompressionSessionDecodeFrameWithOutputHandler(
    VTDecompressionSessionRef session,
    CMSampleBufferRef sampleBuffer,
    VTDecodeFrameFlags decodeFlags,
    VTDecodeInfoFlags *infoFlagsOut,
    VTDecompressionOutputHandler outputHandler);
#endif

VT_EXPORT OSStatus VTDecompressionSessionFinishDelayedFrames(VTDecompressionSessionRef session);
VT_EXPORT OSStatus VTDecompressionSessionWaitForAsynchronousFrames(VTDecompressionSessionRef session);
VT_EXPORT Boolean VTDecompressionSessionCanAcceptFormatDescription(
    VTDecompressionSessionRef session,
    CMFormatDescriptionRef newFormatDesc);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTDECOMPRESSIONSESSION_H */
