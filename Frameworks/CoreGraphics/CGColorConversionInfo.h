/* SPDX-License-Identifier: MPL-2.0 */
/* SDK: CGColorConversionInfo.h.  Minimal declaration set for the buffer
   conversion entry points (macOS 10.12 create, macOS 15 convert). */
#ifndef CG_COLOR_CONVERSION_INFO_H
#define CG_COLOR_CONVERSION_INFO_H

#import <CoreGraphics/CoreGraphicsExport.h>
#import <CoreFoundation/CFBase.h>
#import <CoreGraphics/CGColorSpace.h>
#import <CoreGraphics/CGImage.h>

typedef struct CGColorConversionInfo *CGColorConversionInfoRef;

typedef CF_ENUM(uint32_t, CGColorConversionInfoTransformType) {
    kCGColorConversionTransformFromSpace = 0,
    kCGColorConversionTransformToSpace,
    kCGColorConversionTransformApplySpace,
};

typedef struct {
    uint32_t version;
    CGBitmapInfo bitmapInfo;
    size_t bitsPerComponent;
    size_t bitsPerPixel;
    size_t bytesPerRow;
} CGColorBufferFormat;

COREGRAPHICS_EXPORT CGColorConversionInfoRef CGColorConversionInfoCreate(CGColorSpaceRef src, CGColorSpaceRef dst);
COREGRAPHICS_EXPORT CFTypeID CGColorConversionInfoGetTypeID(void);
COREGRAPHICS_EXPORT bool CGColorConversionInfoConvertData(CGColorConversionInfoRef info, size_t width, size_t height, void *dst_data, CGColorBufferFormat dst_format, const void *src_data, CGColorBufferFormat src_format, CFDictionaryRef options);

#endif
