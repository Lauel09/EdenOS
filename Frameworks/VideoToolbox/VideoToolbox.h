/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_H
#define EDEN_VIDEOTOOLBOX_H

#include <VideoToolbox/VTBase.h>
#include <VideoToolbox/VTErrors.h>
#include <VideoToolbox/VTSession.h>
#include <VideoToolbox/VTDecompressionProperties.h>
#include <VideoToolbox/VTCompressionProperties.h>
#include <VideoToolbox/VTDecompressionSession.h>
#include <VideoToolbox/VTCompressionSession.h>
#include <VideoToolbox/VTPixelTransferProperties.h>
#include <VideoToolbox/VTPixelTransferSession.h>
#include <VideoToolbox/VTVideoEncoderList.h>

#ifdef __cplusplus
extern "C" {
#endif

VT_EXPORT Boolean VTIsHardwareDecodeSupported(CMVideoCodecType codecType);
VT_EXPORT void VTRegisterSupplementalVideoDecoderIfAvailable(CMVideoCodecType codecType);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_H */
