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

CM_EXPORT CMVideoDimensions CMVideoFormatDescriptionGetDimensions(
    CMVideoFormatDescriptionRef videoDesc);

CM_EXPORT CMMediaType CMFormatDescriptionGetMediaType(CMFormatDescriptionRef desc);
CM_EXPORT FourCharCode CMFormatDescriptionGetMediaSubType(CMFormatDescriptionRef desc);
CM_EXPORT CFDictionaryRef CMFormatDescriptionGetExtensions(CMFormatDescriptionRef desc);
CM_EXPORT CFPropertyListRef CMFormatDescriptionGetExtension(CMFormatDescriptionRef desc, CFStringRef extensionKey);
CM_EXPORT Boolean CMFormatDescriptionEqual(CMFormatDescriptionRef formatDescription, CMFormatDescriptionRef otherFormatDescription);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_COREMEDIA_CMFORMATDESCRIPTION_H */
