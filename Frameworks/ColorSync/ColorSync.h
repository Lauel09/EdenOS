/* SPDX-License-Identifier: MPL-2.0 */
/* Public ColorSync surface implemented by this framework.  Names, types and
   signatures follow the ColorSync headers shipped in the macOS SDK. */
#ifndef __COLORSYNC_MAIN_HEADER__
#define __COLORSYNC_MAIN_HEADER__

#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define COLORSYNC_API_VERSION 0x1A010000L

typedef const struct ColorSyncProfile *ColorSyncProfileRef;
typedef struct ColorSyncProfile *ColorSyncMutableProfileRef;
typedef struct ColorSyncTransform *ColorSyncTransformRef;

typedef struct { uint8_t digest[16]; } ColorSyncMD5;

/* SDK: ColorSyncTransform.h */
enum ColorSyncDataDepth {
    kColorSync1BitGamut = 1,
    kColorSync8BitInteger = 2,
    kColorSync16BitInteger = 3,
    kColorSync16BitFloat = 4,
    kColorSync32BitInteger = 5,
    kColorSync32BitNamedColorIndex = 6,
    kColorSync32BitFloat = 7,
    kColorSync10BitInteger = 8
};
typedef enum ColorSyncDataDepth ColorSyncDataDepth;

enum ColorSyncAlphaInfo {
    kColorSyncAlphaNone = 0,
    kColorSyncAlphaPremultipliedLast = 1,
    kColorSyncAlphaPremultipliedFirst = 2,
    kColorSyncAlphaLast = 3,
    kColorSyncAlphaFirst = 4,
    kColorSyncAlphaNoneSkipLast = 5,
    kColorSyncAlphaNoneSkipFirst = 6,
};
typedef enum ColorSyncAlphaInfo ColorSyncAlphaInfo;

enum {
    kColorSyncAlphaInfoMask = 0x1F,
    kColorSyncByteOrderMask = 0x7000,
    kColorSyncByteOrderDefault = (0 << 12),
    kColorSyncByteOrder16Little = (1 << 12),
    kColorSyncByteOrder32Little = (2 << 12),
    kColorSyncByteOrder16Big = (3 << 12),
    kColorSyncByteOrder32Big = (4 << 12)
};
typedef uint32_t ColorSyncDataLayout;

extern uint32_t ColorSyncAPIVersion(void);

/* Profile */
extern CFStringRef kColorSyncGenericGrayProfile;
extern CFStringRef kColorSyncGenericGrayGamma22Profile;
extern CFStringRef kColorSyncGenericRGBProfile;
extern CFStringRef kColorSyncGenericCMYKProfile;
extern CFStringRef kColorSyncDisplayP3Profile;
extern CFStringRef kColorSyncSRGBProfile;

extern CFTypeID ColorSyncProfileGetTypeID(void);
extern ColorSyncProfileRef ColorSyncProfileCreate(CFDataRef data, CFErrorRef *error);
extern ColorSyncProfileRef ColorSyncProfileCreateWithName(CFStringRef name);
extern CFDataRef ColorSyncProfileCopyData(ColorSyncProfileRef prof, CFErrorRef *error);
extern CFDataRef ColorSyncProfileCopyHeader(ColorSyncProfileRef prof);
extern CFStringRef ColorSyncProfileCopyDescriptionString(ColorSyncProfileRef prof);
extern CFArrayRef ColorSyncProfileCopyTagSignatures(ColorSyncProfileRef prof);
extern bool ColorSyncProfileContainsTag(ColorSyncProfileRef prof, CFStringRef signature);
extern CFDataRef ColorSyncProfileCopyTag(ColorSyncProfileRef prof, CFStringRef signature);
extern ColorSyncMD5 ColorSyncProfileGetMD5(ColorSyncProfileRef prof);
extern bool ColorSyncProfileVerify(ColorSyncProfileRef prof, CFErrorRef *errors, CFErrorRef *warnings);
extern bool ColorSyncProfileIsMatrixBased(ColorSyncProfileRef prof);

/* Transform */
extern CFTypeID ColorSyncTransformGetTypeID(void);
extern ColorSyncTransformRef ColorSyncTransformCreate(CFArrayRef profileSequence, CFDictionaryRef options);
extern bool ColorSyncTransformConvert(ColorSyncTransformRef transform, size_t width, size_t height,
                                      void *dst, ColorSyncDataDepth dstDepth, ColorSyncDataLayout dstLayout, size_t dstBytesPerRow,
                                      const void *src, ColorSyncDataDepth srcDepth, ColorSyncDataLayout srcLayout, size_t srcBytesPerRow,
                                      CFDictionaryRef options);
extern CFArrayRef ColorSyncTransformGetProfileSequence(ColorSyncTransformRef transform);
extern CFTypeRef ColorSyncTransformCopyProperty(ColorSyncTransformRef transform, CFTypeRef key, CFDictionaryRef options);

/* Transform keys */
extern CFStringRef kColorSyncProfile;
extern CFStringRef kColorSyncRenderingIntent;
extern CFStringRef kColorSyncRenderingIntentPerceptual;
extern CFStringRef kColorSyncRenderingIntentRelative;
extern CFStringRef kColorSyncRenderingIntentSaturation;
extern CFStringRef kColorSyncRenderingIntentAbsolute;
extern CFStringRef kColorSyncRenderingIntentUseProfileHeader;
extern CFStringRef kColorSyncTransformTag;
extern CFStringRef kColorSyncTransformDeviceToPCS;
extern CFStringRef kColorSyncTransformPCSToDevice;
extern CFStringRef kColorSyncTransformDeviceToDevice;
extern CFStringRef kColorSyncTransformPCSToPCS;
extern CFStringRef kColorSyncTransformGamutCheck;
extern CFStringRef kColorSyncBlackPointCompensation;
extern CFStringRef kColorSyncExtendedRange;
extern CFStringRef kColorSyncConvertUseExtendedRange;
extern CFStringRef kColorSyncConvertQuality;
extern CFStringRef kColorSyncBestQuality;
extern CFStringRef kColorSyncNormalQuality;
extern CFStringRef kColorSyncDraftQuality;

/* Display & EDID profile synthesis (for P8-UX-2 multi-monitor integration) */
extern ColorSyncProfileRef ColorSyncProfileCreateWithDisplayID(uint32_t displayID);
extern ColorSyncProfileRef ColorSyncProfileCreateFromEDIDPrimaries(
    double redX, double redY,
    double greenX, double greenY,
    double blueX, double blueY,
    double whiteX, double whiteY,
    double gamma,
    CFStringRef description);

/* GPU compositor export API (3x3 linear matrix + 33^3 FP16 3D LUT) */
typedef enum {
    kColorSyncEOTFUnknown = 0,
    kColorSyncEOTFLinear  = 1,
    kColorSyncEOTFSRGB    = 2,
    kColorSyncEOTFGamma   = 3,
    kColorSyncEOTFPQ      = 4,
    kColorSyncEOTFHLG     = 5,
} ColorSyncEOTF;

typedef struct {
    ColorSyncEOTF srcEOTF;
    float srcGamma;
    ColorSyncEOTF dstEOTF;
    float dstGamma;
    float matrix3x3[9]; /* row-major: dstLinear = matrix3x3 * srcLinear */
} ColorSyncLinearMatrix3x3;

extern bool ColorSyncTransformGetLinearMatrix3x3(ColorSyncTransformRef transform,
                                                 ColorSyncLinearMatrix3x3 *outMatrix);
extern CFDataRef ColorSyncTransformCopyGPULUT(ColorSyncTransformRef transform,
                                              size_t gridSize,
                                              CFDictionaryRef options);

/* Profile info keys */
extern CFStringRef kColorSyncProfileHeader;
extern CFStringRef kColorSyncProfileClass;
extern CFStringRef kColorSyncProfileColorSpace;
extern CFStringRef kColorSyncProfilePCS;
extern CFStringRef kColorSyncProfileURL;
extern CFStringRef kColorSyncProfileDescription;
extern CFStringRef kColorSyncProfileMD5Digest;
extern CFStringRef kColorSyncProfileIsValid;
extern CFStringRef kColorSyncTransformInfo;
extern CFStringRef kColorSyncTransformCreator;
extern CFStringRef kColorSyncTransformSrcSpace;
extern CFStringRef kColorSyncTransformDstSpace;

/* ICC tag signatures */
extern CFStringRef kColorSyncSigAToB0Tag;
extern CFStringRef kColorSyncSigAToB1Tag;
extern CFStringRef kColorSyncSigAToB2Tag;
extern CFStringRef kColorSyncSigBToA0Tag;
extern CFStringRef kColorSyncSigBToA1Tag;
extern CFStringRef kColorSyncSigBToA2Tag;
extern CFStringRef kColorSyncSigCmykData;
extern CFStringRef kColorSyncSigGrayData;
extern CFStringRef kColorSyncSigLabData;
extern CFStringRef kColorSyncSigRgbData;
extern CFStringRef kColorSyncSigXYZData;
extern CFStringRef kColorSyncSigAbstractClass;
extern CFStringRef kColorSyncSigBlueTRCTag;
extern CFStringRef kColorSyncSigBlueColorantTag;
extern CFStringRef kColorSyncSigCopyrightTag;
extern CFStringRef kColorSyncSigProfileDescriptionTag;
extern CFStringRef kColorSyncSigDeviceModelDescTag;
extern CFStringRef kColorSyncSigDeviceMfgDescTag;
extern CFStringRef kColorSyncSigGreenTRCTag;
extern CFStringRef kColorSyncSigGreenColorantTag;
extern CFStringRef kColorSyncSigGamutTag;
extern CFStringRef kColorSyncSigGrayTRCTag;
extern CFStringRef kColorSyncSigLinkClass;
extern CFStringRef kColorSyncSigDisplayClass;
extern CFStringRef kColorSyncSigNamedColor2Tag;
extern CFStringRef kColorSyncSigNamedColorClass;
extern CFStringRef kColorSyncSigPreview0Tag;
extern CFStringRef kColorSyncSigPreview1Tag;
extern CFStringRef kColorSyncSigPreview2Tag;
extern CFStringRef kColorSyncSigOutputClass;
extern CFStringRef kColorSyncSigProfileSequenceDescTag;
extern CFStringRef kColorSyncSigRedTRCTag;
extern CFStringRef kColorSyncSigRedColorantTag;
extern CFStringRef kColorSyncSigInputClass;
extern CFStringRef kColorSyncSigColorSpaceClass;
extern CFStringRef kColorSyncSigTechnologyTag;
extern CFStringRef kColorSyncSigViewingConditionsTag;
extern CFStringRef kColorSyncSigViewingCondDescTag;
extern CFStringRef kColorSyncSigMediaWhitePointTag;
extern CFStringRef kColorSyncSigMediaBlackPointTag;

#endif
