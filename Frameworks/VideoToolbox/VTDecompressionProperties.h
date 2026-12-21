/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTDECOMPRESSIONPROPERTIES_H
#define EDEN_VIDEOTOOLBOX_VTDECOMPRESSIONPROPERTIES_H

#include <VideoToolbox/VTBase.h>

#ifdef __cplusplus
extern "C" {
#endif

VT_EXPORT const CFStringRef kVTDecompressionPropertyKey_RealTime;
VT_EXPORT const CFStringRef kVTDecompressionPropertyKey_ThreadCount;
VT_EXPORT const CFStringRef kVTDecompressionPropertyKey_UsingHardwareAcceleratedVideoDecoder;
VT_EXPORT const CFStringRef kVTDecompressionPropertyKey_PixelBufferPool;
VT_EXPORT const CFStringRef kVTVideoDecoderSpecification_EnableHardwareAcceleratedVideoDecoder;
VT_EXPORT const CFStringRef kVTVideoDecoderSpecification_RequireHardwareAcceleratedVideoDecoder;

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTDECOMPRESSIONPROPERTIES_H */
