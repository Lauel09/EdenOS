/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTCOMPRESSIONPROPERTIES_H
#define EDEN_VIDEOTOOLBOX_VTCOMPRESSIONPROPERTIES_H

#include <VideoToolbox/VTBase.h>

#ifdef __cplusplus
extern "C" {
#endif

VT_EXPORT const CFStringRef kVTCompressionPropertyKey_RealTime;
VT_EXPORT const CFStringRef kVTCompressionPropertyKey_AverageBitRate;
VT_EXPORT const CFStringRef kVTCompressionPropertyKey_MaxKeyFrameInterval;
VT_EXPORT const CFStringRef kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration;
VT_EXPORT const CFStringRef kVTCompressionPropertyKey_ExpectedFrameRate;
VT_EXPORT const CFStringRef kVTCompressionPropertyKey_AllowFrameReordering;
VT_EXPORT const CFStringRef kVTCompressionPropertyKey_ProfileLevel;
VT_EXPORT const CFStringRef kVTCompressionPropertyKey_H264EntropyMode;
VT_EXPORT const CFStringRef kVTCompressionPropertyKey_Quality;
VT_EXPORT const CFStringRef kVTEncodeFrameOptionKey_ForceKeyFrame;

VT_EXPORT const CFStringRef kVTProfileLevel_H264_Baseline_AutoLevel;
VT_EXPORT const CFStringRef kVTProfileLevel_H264_Main_AutoLevel;
VT_EXPORT const CFStringRef kVTProfileLevel_H264_High_AutoLevel;
VT_EXPORT const CFStringRef kVTH264EntropyMode_CAVLC;
VT_EXPORT const CFStringRef kVTH264EntropyMode_CABAC;

#ifdef __cplusplus
}
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTCOMPRESSIONPROPERTIES_H */
