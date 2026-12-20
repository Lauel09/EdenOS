/* SPDX-License-Identifier: MPL-2.0 */
/* SDK: CGColorConversionInfo.h.  Backed by ColorSync (LittleCMS 2). */
#import <CoreGraphics/CGColorConversionInfo.h>
#import <ColorSync/ColorSync.h>
#import <Foundation/NSObject.h>
#include <pthread.h>

@interface CGColorConversionInfo : NSObject {
@public
    CGColorSpaceRef _src;
    CGColorSpaceRef _dst;
    ColorSyncTransformRef _transform;
    bool _extended;
}
@end

@implementation CGColorConversionInfo
- (void)dealloc {
    if (_transform != NULL) CFRelease(_transform);
    if (_src != NULL) CFRelease(_src);
    if (_dst != NULL) CFRelease(_dst);
    [super dealloc];
}
@end

/* Host probe (F143): ColorSync returns NULL for a device space (no profile to
   convert from) and for an identity pair (the same space); any other named
   pair returns an info. */
static bool isDeviceSpace(CGColorSpaceRef space) {
    CFStringRef name = CGColorSpaceCopyName(space);
    if (name == NULL) return false;
    bool device = CFStringHasPrefix(name, CFSTR("kCGColorSpaceDevice"));
    CFRelease(name);
    return device;
}

static ColorSyncProfileRef profileForColorSpace(CGColorSpaceRef space) {
    if (space == NULL)
        return NULL;
    CFDataRef icc = CGColorSpaceCopyICCData(space);
    if (icc != NULL) {
        ColorSyncProfileRef prof = ColorSyncProfileCreate(icc, NULL);
        CFRelease(icc);
        return prof;
    }
    return NULL;
}

static ColorSyncTransformRef createTransformForSpaces(CGColorSpaceRef src, CGColorSpaceRef dst, bool *outExtended) {
    ColorSyncProfileRef srcProf = profileForColorSpace(src);
    ColorSyncProfileRef dstProf = profileForColorSpace(dst);
    if (srcProf == NULL || dstProf == NULL) {
        if (srcProf != NULL) CFRelease(srcProf);
        if (dstProf != NULL) CFRelease(dstProf);
        return NULL;
    }

    const void *srcKeys[3] = {kColorSyncProfile, kColorSyncRenderingIntent, kColorSyncTransformTag};
    const void *srcVals[3] = {srcProf, kColorSyncRenderingIntentPerceptual, kColorSyncTransformDeviceToPCS};
    CFDictionaryRef srcDict = CFDictionaryCreate(kCFAllocatorDefault, srcKeys, srcVals, 3,
                                                 &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    const void *dstKeys[3] = {kColorSyncProfile, kColorSyncRenderingIntent, kColorSyncTransformTag};
    const void *dstVals[3] = {dstProf, kColorSyncRenderingIntentPerceptual, kColorSyncTransformPCSToDevice};
    CFDictionaryRef dstDict = CFDictionaryCreate(kCFAllocatorDefault, dstKeys, dstVals, 3,
                                                 &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    CFRelease(srcProf);
    CFRelease(dstProf);

    if (srcDict == NULL || dstDict == NULL) {
        if (srcDict != NULL) CFRelease(srcDict);
        if (dstDict != NULL) CFRelease(dstDict);
        return NULL;
    }

    const void *seqVals[2] = {srcDict, dstDict};
    CFArrayRef seq = CFArrayCreate(kCFAllocatorDefault, seqVals, 2, &kCFTypeArrayCallBacks);
    CFRelease(srcDict);
    CFRelease(dstDict);
    if (seq == NULL)
        return NULL;

    bool extended = CGColorSpaceUsesExtendedRange(src) || CGColorSpaceUsesExtendedRange(dst);
    if (outExtended != NULL)
        *outExtended = extended;

    const void *optKeys[2] = {kColorSyncBlackPointCompensation, kColorSyncExtendedRange};
    const void *optVals[2] = {kCFBooleanTrue, extended ? kCFBooleanTrue : kCFBooleanFalse};
    CFDictionaryRef opts = CFDictionaryCreate(kCFAllocatorDefault, optKeys, optVals, 2,
                                              &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);

    ColorSyncTransformRef transform = ColorSyncTransformCreate(seq, opts);
    CFRelease(seq);
    if (opts != NULL)
        CFRelease(opts);
    return transform;
}

CGColorConversionInfoRef CGColorConversionInfoCreate(CGColorSpaceRef src, CGColorSpaceRef dst) {
    if (src == NULL || dst == NULL) return NULL;
    if (src == dst || isDeviceSpace(src) || isDeviceSpace(dst)) return NULL;
    bool extended = false;
    ColorSyncTransformRef transform = createTransformForSpaces(src, dst, &extended);
    CGColorConversionInfo *self = [[CGColorConversionInfo alloc] init];
    if (self == NULL) {
        if (transform != NULL) CFRelease(transform);
        return NULL;
    }
    self->_src = (CGColorSpaceRef)CFRetain(src);
    self->_dst = (CGColorSpaceRef)CFRetain(dst);
    self->_transform = transform;
    self->_extended = extended;
    return (CGColorConversionInfoRef)self;
}

static bool mapBufferFormat(const CGColorBufferFormat *fmt, ColorSyncDataDepth *outDepth, ColorSyncDataLayout *outLayout) {
    if (fmt == NULL)
        return false;
    bool isFloat = (fmt->bitmapInfo & kCGBitmapFloatComponents) != 0;
    switch (fmt->bitsPerComponent) {
    case 8:
        *outDepth = kColorSync8BitInteger;
        break;
    case 10:
        *outDepth = kColorSync10BitInteger;
        break;
    case 16:
        *outDepth = isFloat ? kColorSync16BitFloat : kColorSync16BitInteger;
        break;
    case 32:
        *outDepth = isFloat ? kColorSync32BitFloat : kColorSync32BitInteger;
        break;
    default:
        return false;
    }

    uint32_t alphaInfo = (uint32_t)(fmt->bitmapInfo & kCGBitmapAlphaInfoMask);
    if (alphaInfo > kColorSyncAlphaNoneSkipFirst)
        return false;

    uint32_t byteOrder = kColorSyncByteOrderDefault;
    switch (fmt->bitmapInfo & kCGBitmapByteOrderMask) {
    case kCGBitmapByteOrder16Little: byteOrder = kColorSyncByteOrder16Little; break;
    case kCGBitmapByteOrder32Little: byteOrder = kColorSyncByteOrder32Little; break;
    case kCGBitmapByteOrder16Big:    byteOrder = kColorSyncByteOrder16Big; break;
    case kCGBitmapByteOrder32Big:    byteOrder = kColorSyncByteOrder32Big; break;
    default:                         byteOrder = kColorSyncByteOrderDefault; break;
    }

    *outLayout = alphaInfo | byteOrder;
    return true;
}

bool CGColorConversionInfoConvertData(CGColorConversionInfoRef info, size_t width, size_t height,
                                      void *dst_data, CGColorBufferFormat dst_format,
                                      const void *src_data, CGColorBufferFormat src_format,
                                      CFDictionaryRef options) {
    if (info == NULL || dst_data == NULL || src_data == NULL || width == 0 || height == 0)
        return false;
    CGColorConversionInfo *self = (CGColorConversionInfo *)info;
    if (self->_transform == NULL)
        return false;

    ColorSyncDataDepth srcDepth = 0, dstDepth = 0;
    ColorSyncDataLayout srcLayout = 0, dstLayout = 0;
    if (!mapBufferFormat(&src_format, &srcDepth, &srcLayout) ||
        !mapBufferFormat(&dst_format, &dstDepth, &dstLayout))
        return false;

    return ColorSyncTransformConvert(self->_transform, width, height,
                                     dst_data, dstDepth, dstLayout, dst_format.bytesPerRow,
                                     src_data, srcDepth, srcLayout, src_format.bytesPerRow,
                                     options);
}
