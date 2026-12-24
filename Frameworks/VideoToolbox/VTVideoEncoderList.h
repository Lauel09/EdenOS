/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTVIDEOENCODERLIST_H
#define EDEN_VIDEOTOOLBOX_VTVIDEOENCODERLIST_H

#include <VideoToolbox/VTBase.h>
#include <VideoToolbox/VTErrors.h>

#ifdef __cplusplus
extern "C" {
#endif

VT_EXPORT OSStatus VTCopyVideoEncoderList(
    CFDictionaryRef options,
    CFArrayRef *listOfVideoEncodersOut);

VT_EXPORT const CFStringRef kVTVideoEncoderListOption_IncludeStandardDefinitionDVEncoders;
VT_EXPORT const CFStringRef kVTVideoEncoderList_CodecType;
VT_EXPORT const CFStringRef kVTVideoEncoderList_EncoderID;
VT_EXPORT const CFStringRef kVTVideoEncoderList_CodecName;
VT_EXPORT const CFStringRef kVTVideoEncoderList_EncoderName;
VT_EXPORT const CFStringRef kVTVideoEncoderList_DisplayName;
VT_EXPORT const CFStringRef kVTVideoEncoderList_IsHardwareAccelerated;
VT_EXPORT const CFStringRef kVTVideoEncoderList_SupportsFrameReordering;

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTVIDEOENCODERLIST_H */
