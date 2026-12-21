/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_VIDEOTOOLBOX_VTBASE_H
#define EDEN_VIDEOTOOLBOX_VTBASE_H

#include <stdint.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CVBase.h>
#include <CoreVideo/CVReturn.h>
#include <CoreVideo/CVBuffer.h>
#include <CoreVideo/CVImageBuffer.h>
#include <CoreVideo/CVPixelBuffer.h>
#include <CoreVideo/CVPixelBufferIOSurface.h>
#include <CoreVideo/CVPixelBufferPool.h>

#ifndef VT_EXPORT
#define VT_EXPORT __attribute__((visibility("default"))) extern
#endif

#ifndef CM_NULLABLE
#define CM_NULLABLE
#endif
#ifndef CM_NONNULL
#define CM_NONNULL
#endif

#ifndef kCMVideoCodecType_H264
#define kCMVideoCodecType_H264          ((CMVideoCodecType)'avc1')
#define kCMVideoCodecType_HEVC          ((CMVideoCodecType)'hvc1')
#define kCMVideoCodecType_VP9           ((CMVideoCodecType)'vp09')
#define kCMVideoCodecType_AV1           ((CMVideoCodecType)'av01')
#define kCMVideoCodecType_JPEG          ((CMVideoCodecType)'jpeg')
#define kCMVideoCodecType_AppleProRes422 ((CMVideoCodecType)'apcn')
#endif

#endif /* EDEN_VIDEOTOOLBOX_VTBASE_H */
