/* SPDX-License-Identifier: MPL-2.0 */
#ifndef EDEN_AVFOUNDATION_AVMEDIAFORMAT_H
#define EDEN_AVFOUNDATION_AVMEDIAFORMAT_H

#import <Foundation/Foundation.h>

#ifndef AVF_EXPORT
#define AVF_EXPORT extern __attribute__((visibility("default")))
#endif

typedef NSString *AVMediaType;

AVF_EXPORT AVMediaType const AVMediaTypeVideo;
AVF_EXPORT AVMediaType const AVMediaTypeAudio;
AVF_EXPORT AVMediaType const AVMediaTypeText;
AVF_EXPORT AVMediaType const AVMediaTypeClosedCaption;
AVF_EXPORT AVMediaType const AVMediaTypeSubtitle;
AVF_EXPORT AVMediaType const AVMediaTypeTimecode;
AVF_EXPORT AVMediaType const AVMediaTypeMetadata;
AVF_EXPORT AVMediaType const AVMediaTypeMuxed;

#endif /* EDEN_AVFOUNDATION_AVMEDIAFORMAT_H */
