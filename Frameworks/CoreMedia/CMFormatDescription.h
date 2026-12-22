/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_COREMEDIA_CMFORMATDESCRIPTION_H
#define EDEN_COREMEDIA_CMFORMATDESCRIPTION_H

#include <CoreMedia/CMBase.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreVideo/CVImageBuffer.h>
#include <CoreFoundation/CoreFoundation.h>

#ifdef __cplusplus
extern "C" {
#endif

#pragma pack(push, 4)

enum {
    kCMFormatDescriptionError_InvalidParameter = -12710,
    kCMFormatDescriptionError_AllocationFailed = -12711,
    kCMFormatDescriptionError_ValueNotAvailable = -12718
};

typedef const struct opaqueCMFormatDescription *CMFormatDescriptionRef;
typedef CMFormatDescriptionRef CMAudioFormatDescriptionRef;
typedef CMFormatDescriptionRef CMVideoFormatDescriptionRef;

typedef FourCharCode CMMediaType;
enum {
    kCMMediaType_Video         = 'vide',
    kCMMediaType_Audio         = 'soun',
    kCMMediaType_Muxed         = 'muxx',
    kCMMediaType_Text          = 'text',
    kCMMediaType_ClosedCaption = 'clcp',
    kCMMediaType_Subtitle      = 'sbtl',
    kCMMediaType_TimeCode      = 'tmcd',
    kCMMediaType_Metadata      = 'meta'
};

typedef FourCharCode CMVideoCodecType;
enum {
    kCMVideoCodecType_H264 = 'avc1',
    kCMVideoCodecType_HEVC = 'hvc1'
};

typedef struct {
    int32_t width;
    int32_t height;
} CMVideoDimensions;

#pragma pack(pop)

CM_EXPORT CFTypeID CMFormatDescriptionGetTypeID(void);

CM_EXPORT OSStatus CMFormatDescriptionCreate(
    CFAllocatorRef allocator,
    CMMediaType mediaType,
    FourCharCode mediaSubType,
    CFDictionaryRef extensions,
    CMFormatDescriptionRef *formatDescriptionOut);

CM_EXPORT OSStatus CMAudioFormatDescriptionCreate(
    CFAllocatorRef allocator,
    const AudioStreamBasicDescription *asbd,
    size_t layoutSize,
    const AudioChannelLayout *layout,
    size_t magicCookieSize,
    const void *magicCookie,
    CFDictionaryRef extensions,
    CMAudioFormatDescriptionRef *formatDescriptionOut);

CM_EXPORT const AudioStreamBasicDescription *CMAudioFormatDescriptionGetStreamBasicDescription(
    CMAudioFormatDescriptionRef desc);

CM_EXPORT OSStatus CMVideoFormatDescriptionCreate(
    CFAllocatorRef allocator,
    CMVideoCodecType codecType,
    int32_t width,
    int32_t height,
    CFDictionaryRef extensions,
    CMVideoFormatDescriptionRef *formatDescriptionOut);

CM_EXPORT OSStatus CMVideoFormatDescriptionCreateForImageBuffer(
    CFAllocatorRef allocator,
    CVImageBufferRef imageBuffer,
    CMVideoFormatDescriptionRef *formatDescriptionOut);

CM_EXPORT OSStatus CMVideoFormatDescriptionCreateFromH264ParameterSets(
    CFAllocatorRef allocator,
    size_t parameterSetCount,
    const uint8_t *const *parameterSetPointers,
    const size_t *parameterSetSizes,
    int NALUnitHeaderLength,
    CMFormatDescriptionRef *formatDescriptionOut);

CM_EXPORT OSStatus CMVideoFormatDescriptionGetH264ParameterSetAtIndex(
    CMFormatDescriptionRef videoDesc,
    size_t parameterSetIndex,
    const uint8_t **parameterSetPointerOut,
    size_t *parameterSetSizeOut,
    size_t *parameterSetCountOut,
    int *NALUnitHeaderLengthOut);

CM_EXPORT OSStatus CMVideoFormatDescriptionCreateFromHEVCParameterSets(
    CFAllocatorRef allocator,
    size_t parameterSetCount,
    const uint8_t *const *parameterSetPointers,
    const size_t *parameterSetSizes,
    int NALUnitHeaderLength,
    CFDictionaryRef extensions,
    CMFormatDescriptionRef *formatDescriptionOut);

CM_EXPORT OSStatus CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(
    CMFormatDescriptionRef videoDesc,
    size_t parameterSetIndex,
    const uint8_t **parameterSetPointerOut,
    size_t *parameterSetSizeOut,
    size_t *parameterSetCountOut,
    int *NALUnitHeaderLengthOut);

CM_EXPORT CMVideoDimensions CMVideoFormatDescriptionGetDimensions(
    CMVideoFormatDescriptionRef videoDesc);

CM_EXPORT CMMediaType CMFormatDescriptionGetMediaType(CMFormatDescriptionRef desc);
CM_EXPORT FourCharCode CMFormatDescriptionGetMediaSubType(CMFormatDescriptionRef desc);
CM_EXPORT CFDictionaryRef CMFormatDescriptionGetExtensions(CMFormatDescriptionRef desc);
CM_EXPORT CFPropertyListRef CMFormatDescriptionGetExtension(CMFormatDescriptionRef desc, CFStringRef extensionKey);
CM_EXPORT Boolean CMFormatDescriptionEqual(CMFormatDescriptionRef formatDescription, CMFormatDescriptionRef otherFormatDescription);

CM_EXPORT const CFStringRef kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms;
CM_EXPORT const CFStringRef kCMFormatDescriptionExtension_Depth;
CM_EXPORT const CFStringRef kCMFormatDescriptionExtension_FormatName;
CM_EXPORT const CFStringRef kCMFormatDescriptionExtension_FullRangeVideo;

CM_EXPORT const CFStringRef kCMFormatDescriptionColorPrimaries_DCI_P3;
CM_EXPORT const CFStringRef kCMFormatDescriptionColorPrimaries_ITU_R_2020;
CM_EXPORT const CFStringRef kCMFormatDescriptionColorPrimaries_P3_D65;

CM_EXPORT const CFStringRef kCMFormatDescriptionTransferFunction_ITU_R_2020;
CM_EXPORT const CFStringRef kCMFormatDescriptionTransferFunction_ITU_R_2100_HLG;
CM_EXPORT const CFStringRef kCMFormatDescriptionTransferFunction_Linear;
CM_EXPORT const CFStringRef kCMFormatDescriptionTransferFunction_SMPTE_ST_2084_PQ;
CM_EXPORT const CFStringRef kCMFormatDescriptionTransferFunction_SMPTE_ST_428_1;
CM_EXPORT const CFStringRef kCMFormatDescriptionTransferFunction_sRGB;

CM_EXPORT const CFStringRef kCMFormatDescriptionYCbCrMatrix_ITU_R_2020;

CM_EXPORT const CFStringRef kCMMetadataBaseDataType_RawData;

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMFORMATDESCRIPTION_H */
