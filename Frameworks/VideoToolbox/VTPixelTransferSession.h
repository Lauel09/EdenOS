/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTPIXELTRANSFERSESSION_H
#define EDEN_VIDEOTOOLBOX_VTPIXELTRANSFERSESSION_H

#include <VideoToolbox/VTBase.h>
#include <VideoToolbox/VTErrors.h>
#include <VideoToolbox/VTSession.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OpaqueVTPixelTransferSession *VTPixelTransferSessionRef;

VT_EXPORT CFTypeID VTPixelTransferSessionGetTypeID(void);

VT_EXPORT OSStatus VTPixelTransferSessionCreate(
    CFAllocatorRef allocator,
    VTPixelTransferSessionRef *pixelTransferSessionOut);

VT_EXPORT void VTPixelTransferSessionInvalidate(
    VTPixelTransferSessionRef session);

VT_EXPORT OSStatus VTPixelTransferSessionTransferImage(
    VTPixelTransferSessionRef session,
    CVPixelBufferRef sourceBuffer,
    CVPixelBufferRef destinationBuffer);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTPIXELTRANSFERSESSION_H */
