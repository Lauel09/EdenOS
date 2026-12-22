/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREMEDIA_CMSAMPLEBUFFER_H
#define EDEN_COREMEDIA_CMSAMPLEBUFFER_H

#include <CoreMedia/CMBase.h>
#include <CoreMedia/CMAttachment.h>
#include <CoreMedia/CMTime.h>
#include <CoreMedia/CMBlockBuffer.h>
#include <CoreMedia/CMFormatDescription.h>
#include <CoreVideo/CVImageBuffer.h>
#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 4)

enum {
    kCMSampleBufferError_AllocationFailed            = -12730,
    kCMSampleBufferError_RequiredParameterMissing    = -12731,
    kCMSampleBufferError_AlreadyHasDataBuffer        = -12732,
    kCMSampleBufferError_BufferNotReady              = -12733,
    kCMSampleBufferError_SampleIndexOutOfRange       = -12734,
    kCMSampleBufferError_BufferHasNoSampleSizes      = -12735,
    kCMSampleBufferError_BufferHasNoSampleTimingInfo = -12736,
    kCMSampleBufferError_ArrayTooSmall               = -12737,
    kCMSampleBufferError_InvalidEntryCount           = -12738,
    kCMSampleBufferError_CannotSubdivide             = -12739,
    kCMSampleBufferError_SampleTimingInfoInvalid     = -12740,
    kCMSampleBufferError_InvalidMediaTypeForOperation = -12741,
    kCMSampleBufferError_InvalidSampleData           = -12742,
    kCMSampleBufferError_InvalidMediaFormat          = -12743,
    kCMSampleBufferError_Invalidated                 = -12744,
    kCMSampleBufferError_DataFailed                  = -16750,
    kCMSampleBufferError_DataCanceled                = -16751
};

enum {
    kCMSampleBufferFlag_AudioBufferList_Assure16ByteAlignment = (1U << 0)
};

typedef struct opaqueCMSampleBuffer *CMSampleBufferRef;

typedef struct {
    CMTime duration;
    CMTime presentationTimeStamp;
    CMTime decodeTimeStamp;
} CMSampleTimingInfo;

CM_EXPORT const CMSampleTimingInfo kCMTimingInfoInvalid;

typedef OSStatus (*CMSampleBufferMakeDataReadyCallback)(
    CMSampleBufferRef sbuf,
    void *makeDataReadyRefcon);

#pragma pack(pop)

CM_EXPORT CFTypeID CMSampleBufferGetTypeID(void);

CM_EXPORT OSStatus CMSampleBufferCreate(
    CFAllocatorRef allocator,
    CMBlockBufferRef dataBuffer,
    Boolean dataReady,
    CMSampleBufferMakeDataReadyCallback makeDataReadyCallback,
    void *makeDataReadyRefcon,
    CMFormatDescriptionRef formatDescription,
    CMItemCount numSamples,
    CMItemCount numSampleTimingEntries,
    const CMSampleTimingInfo *sampleTimingArray,
    CMItemCount numSampleSizeEntries,
    const size_t *sampleSizeArray,
    CMSampleBufferRef *sampleBufferOut);

CM_EXPORT OSStatus CMSampleBufferCreateReady(
    CFAllocatorRef allocator,
    CMBlockBufferRef dataBuffer,
    CMFormatDescriptionRef formatDescription,
    CMItemCount numSamples,
    CMItemCount numSampleTimingEntries,
    const CMSampleTimingInfo *sampleTimingArray,
    CMItemCount numSampleSizeEntries,
    const size_t *sampleSizeArray,
    CMSampleBufferRef *sampleBufferOut);

CM_EXPORT OSStatus CMSampleBufferCreateForImageBuffer(
    CFAllocatorRef allocator,
    CVImageBufferRef imageBuffer,
    Boolean dataReady,
    CMSampleBufferMakeDataReadyCallback makeDataReadyCallback,
    void *makeDataReadyRefcon,
    CMVideoFormatDescriptionRef formatDescription,
    const CMSampleTimingInfo *sampleTiming,
    CMSampleBufferRef *sampleBufferOut);

CM_EXPORT OSStatus CMSampleBufferCreateReadyWithImageBuffer(
    CFAllocatorRef allocator,
    CVImageBufferRef imageBuffer,
    CMVideoFormatDescriptionRef formatDescription,
    const CMSampleTimingInfo *sampleTiming,
    CMSampleBufferRef *sampleBufferOut);

CM_EXPORT OSStatus CMSampleBufferGetAudioBufferListWithRetainedBlockBuffer(
    CMSampleBufferRef sbuf,
    size_t *bufferListSizeNeededOut,
    AudioBufferList *bufferListOut,
    size_t bufferListSize,
    CFAllocatorRef blockBufferStructureAllocator,
    CFAllocatorRef blockBufferBlockAllocator,
    uint32_t flags,
    CMBlockBufferRef *blockBufferOut);

CM_EXPORT CMBlockBufferRef CMSampleBufferGetDataBuffer(CMSampleBufferRef sbuf);
CM_EXPORT CVImageBufferRef CMSampleBufferGetImageBuffer(CMSampleBufferRef sbuf);
CM_EXPORT CMFormatDescriptionRef CMSampleBufferGetFormatDescription(CMSampleBufferRef sbuf);
CM_EXPORT CMItemCount CMSampleBufferGetNumSamples(CMSampleBufferRef sbuf);
CM_EXPORT CMTime CMSampleBufferGetPresentationTimeStamp(CMSampleBufferRef sbuf);
CM_EXPORT CMTime CMSampleBufferGetDuration(CMSampleBufferRef sbuf);
CM_EXPORT CMTime CMSampleBufferGetOutputDuration(CMSampleBufferRef sbuf);
CM_EXPORT CMTime CMSampleBufferGetDecodeTimeStamp(CMSampleBufferRef sbuf);
CM_EXPORT size_t CMSampleBufferGetTotalSampleSize(CMSampleBufferRef sbuf);
CM_EXPORT size_t CMSampleBufferGetSampleSize(CMSampleBufferRef sbuf, CMItemIndex sampleIndex);
CM_EXPORT OSStatus CMSampleBufferGetSampleTimingInfo(
    CMSampleBufferRef sbuf,
    CMItemIndex sampleIndex,
    CMSampleTimingInfo *timingInfoOut);
CM_EXPORT Boolean CMSampleBufferIsValid(CMSampleBufferRef sbuf);
CM_EXPORT OSStatus CMSampleBufferInvalidate(CMSampleBufferRef sbuf);
CM_EXPORT Boolean CMSampleBufferDataIsReady(CMSampleBufferRef sbuf);
CM_EXPORT OSStatus CMSampleBufferSetDataReady(CMSampleBufferRef sbuf);

CM_EXPORT CFArrayRef CMSampleBufferGetSampleAttachmentsArray(
    CMSampleBufferRef sbuf,
    Boolean createIfNecessary);

CM_EXPORT const CFStringRef kCMSampleAttachmentKey_NotSync;
CM_EXPORT const CFStringRef kCMSampleAttachmentKey_PartialSync;
CM_EXPORT const CFStringRef kCMSampleAttachmentKey_HasRedundantCoding;
CM_EXPORT const CFStringRef kCMSampleAttachmentKey_IsDependedOnByOthers;
CM_EXPORT const CFStringRef kCMSampleAttachmentKey_DependsOnOthers;
CM_EXPORT const CFStringRef kCMSampleAttachmentKey_EarlierDisplayTimesAllowed;
CM_EXPORT const CFStringRef kCMSampleAttachmentKey_DisplayImmediately;
CM_EXPORT const CFStringRef kCMSampleAttachmentKey_DoNotDisplay;
CM_EXPORT const CFStringRef kCMSampleBufferAttachmentKey_ResetDecoderBeforeDecoding;

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMSAMPLEBUFFER_H */
