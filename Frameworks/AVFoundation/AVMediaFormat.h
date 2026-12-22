/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVMEDIAFORMAT_H
#define EDEN_AVFOUNDATION_AVMEDIAFORMAT_H

#import <Foundation/Foundation.h>

#ifndef AVF_EXPORT
#define AVF_EXPORT extern __attribute__((visibility("default")))
#endif

AVF_EXPORT NSString *const AVFoundationErrorDomain;

typedef NSString *AVMediaType;
typedef NSString *AVVideoCodecType;

AVF_EXPORT AVMediaType const AVMediaTypeVideo;
AVF_EXPORT AVMediaType const AVMediaTypeAudio;
AVF_EXPORT AVMediaType const AVMediaTypeText;
AVF_EXPORT AVMediaType const AVMediaTypeClosedCaption;
AVF_EXPORT AVMediaType const AVMediaTypeSubtitle;
AVF_EXPORT AVMediaType const AVMediaTypeTimecode;
AVF_EXPORT AVMediaType const AVMediaTypeMetadata;
AVF_EXPORT AVMediaType const AVMediaTypeMuxed;

AVF_EXPORT NSString *const AVVideoCodecKey;
AVF_EXPORT AVVideoCodecType const AVVideoCodecTypeJPEG;
AVF_EXPORT AVVideoCodecType const AVVideoCodecTypeH264;
AVF_EXPORT AVVideoCodecType const AVVideoCodecTypeHEVC;
AVF_EXPORT NSString *const AVVideoWidthKey;
AVF_EXPORT NSString *const AVVideoHeightKey;
AVF_EXPORT NSString *const AVVideoScalingModeKey;
AVF_EXPORT NSString *const AVVideoScalingModeFit;
AVF_EXPORT NSString *const AVVideoScalingModeResize;
AVF_EXPORT NSString *const AVVideoScalingModeResizeAspect;
AVF_EXPORT NSString *const AVVideoScalingModeResizeAspectFill;

#endif /* EDEN_AVFOUNDATION_AVMEDIAFORMAT_H */
