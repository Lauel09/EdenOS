/* SPDX-License-Identifier: MPL-2.0 */
#include "ColorSync.h"

uint32_t ColorSyncAPIVersion(void) { return (uint32_t)COLORSYNC_API_VERSION; }

CFStringRef kColorSyncGenericGrayProfile = CFSTR("com.apple.ColorSync.GenericGray");
CFStringRef kColorSyncGenericGrayGamma22Profile = CFSTR("com.apple.ColorSync.GenericGrayGamma2.2");
CFStringRef kColorSyncGenericRGBProfile = CFSTR("com.apple.ColorSync.GenericRGB");
CFStringRef kColorSyncGenericCMYKProfile = CFSTR("com.apple.ColorSync.GenericCMYK");
CFStringRef kColorSyncDisplayP3Profile = CFSTR("com.apple.ColorSync.DisplayP3");
CFStringRef kColorSyncSRGBProfile = CFSTR("com.apple.ColorSync.sRGB");

CFStringRef kColorSyncProfile = CFSTR("ColorSyncProfile");
CFStringRef kColorSyncRenderingIntent = CFSTR("ColorSyncRenderingIntent");
CFStringRef kColorSyncRenderingIntentPerceptual = CFSTR("ColorSyncRenderingIntentPerceptual");
CFStringRef kColorSyncRenderingIntentRelative = CFSTR("ColorSyncRenderingIntentRelative");
CFStringRef kColorSyncRenderingIntentSaturation = CFSTR("ColorSyncRenderingIntentSaturation");
CFStringRef kColorSyncRenderingIntentAbsolute = CFSTR("ColorSyncRenderingIntentAbsolute");
CFStringRef kColorSyncRenderingIntentUseProfileHeader = CFSTR("ColorSyncRenderingIntentUseProfileHeader");
CFStringRef kColorSyncTransformTag = CFSTR("ColorSyncTransformTag");
CFStringRef kColorSyncTransformDeviceToPCS = CFSTR("ColorSyncTransformDeviceToPCS");
CFStringRef kColorSyncTransformPCSToDevice = CFSTR("ColorSyncTransformPCSToDevice");
CFStringRef kColorSyncTransformDeviceToDevice = CFSTR("ColorSyncTransformDeviceToDevice");
CFStringRef kColorSyncTransformPCSToPCS = CFSTR("ColorSyncTransformPCSToPCS");
CFStringRef kColorSyncTransformGamutCheck = CFSTR("ColorSyncTransformGamutCheck");
CFStringRef kColorSyncBlackPointCompensation = CFSTR("ColorSyncBlackPointCompensation");
CFStringRef kColorSyncExtendedRange = CFSTR("com.apple.cmm.ExtendedRange");
CFStringRef kColorSyncConvertUseExtendedRange = CFSTR("ColorSyncConvertUseExtendedRange");
CFStringRef kColorSyncConvertQuality = CFSTR("ColorSyncConvertQuality");
CFStringRef kColorSyncBestQuality = CFSTR("ColorSyncBestQuality");
CFStringRef kColorSyncNormalQuality = CFSTR("ColorSyncNormalQuality");
CFStringRef kColorSyncDraftQuality = CFSTR("ColorSyncDraftQuality");

CFStringRef kColorSyncProfileHeader = CFSTR("com.apple.ColorSync.ProfileHeader");
CFStringRef kColorSyncProfileClass = CFSTR("com.apple.ColorSync.ProfileClass");
CFStringRef kColorSyncProfileColorSpace = CFSTR("com.apple.ColorSync.ProfileColorSpace");
CFStringRef kColorSyncProfilePCS = CFSTR("com.apple.ColorSync.PCS");
CFStringRef kColorSyncProfileURL = CFSTR("com.apple.ColorSync.ProfileURL");
CFStringRef kColorSyncProfileDescription = CFSTR("com.apple.ColorSync.ProfileDescription");
CFStringRef kColorSyncProfileMD5Digest = CFSTR("com.apple.ColorSync.ProfileMD5Digest");
CFStringRef kColorSyncProfileIsValid = CFSTR("com.apple.ColorSync.ProfileIsValid");
CFStringRef kColorSyncTransformInfo = CFSTR("ColorSyncTransformInfo");
CFStringRef kColorSyncTransformCreator = CFSTR("ColorSyncTransformCreator");
CFStringRef kColorSyncTransformSrcSpace = CFSTR("ColorSyncTransformSourceSpace");
CFStringRef kColorSyncTransformDstSpace = CFSTR("ColorSyncTransformDestinationSpace");

CFStringRef kColorSyncSigAToB0Tag = CFSTR("A2B0");
CFStringRef kColorSyncSigAToB1Tag = CFSTR("A2B1");
CFStringRef kColorSyncSigAToB2Tag = CFSTR("A2B2");
CFStringRef kColorSyncSigBToA0Tag = CFSTR("B2A0");
CFStringRef kColorSyncSigBToA1Tag = CFSTR("B2A1");
CFStringRef kColorSyncSigBToA2Tag = CFSTR("B2A2");
CFStringRef kColorSyncSigCmykData = CFSTR("CMYK");
CFStringRef kColorSyncSigGrayData = CFSTR("GRAY");
CFStringRef kColorSyncSigLabData = CFSTR("Lab ");
CFStringRef kColorSyncSigRgbData = CFSTR("RGB ");
CFStringRef kColorSyncSigXYZData = CFSTR("XYZ ");
CFStringRef kColorSyncSigAbstractClass = CFSTR("abst");
CFStringRef kColorSyncSigBlueTRCTag = CFSTR("bTRC");
CFStringRef kColorSyncSigBlueColorantTag = CFSTR("bXYZ");
CFStringRef kColorSyncSigCopyrightTag = CFSTR("cprt");
CFStringRef kColorSyncSigProfileDescriptionTag = CFSTR("desc");
CFStringRef kColorSyncSigDeviceModelDescTag = CFSTR("dmdd");
CFStringRef kColorSyncSigDeviceMfgDescTag = CFSTR("dmnd");
CFStringRef kColorSyncSigGreenTRCTag = CFSTR("gTRC");
CFStringRef kColorSyncSigGreenColorantTag = CFSTR("gXYZ");
CFStringRef kColorSyncSigGamutTag = CFSTR("gamt");
CFStringRef kColorSyncSigGrayTRCTag = CFSTR("kTRC");
CFStringRef kColorSyncSigLinkClass = CFSTR("link");
CFStringRef kColorSyncSigDisplayClass = CFSTR("mntr");
CFStringRef kColorSyncSigNamedColor2Tag = CFSTR("ncl2");
CFStringRef kColorSyncSigNamedColorClass = CFSTR("nmcl");
CFStringRef kColorSyncSigPreview0Tag = CFSTR("pre0");
CFStringRef kColorSyncSigPreview1Tag = CFSTR("pre1");
CFStringRef kColorSyncSigPreview2Tag = CFSTR("pre2");
CFStringRef kColorSyncSigOutputClass = CFSTR("prtr");
CFStringRef kColorSyncSigProfileSequenceDescTag = CFSTR("pseq");
CFStringRef kColorSyncSigRedTRCTag = CFSTR("rTRC");
CFStringRef kColorSyncSigRedColorantTag = CFSTR("rXYZ");
CFStringRef kColorSyncSigInputClass = CFSTR("scnr");
CFStringRef kColorSyncSigColorSpaceClass = CFSTR("spac");
CFStringRef kColorSyncSigTechnologyTag = CFSTR("tech");
CFStringRef kColorSyncSigViewingConditionsTag = CFSTR("view");
CFStringRef kColorSyncSigViewingCondDescTag = CFSTR("vued");
CFStringRef kColorSyncSigMediaWhitePointTag = CFSTR("wtpt");
CFStringRef kColorSyncSigMediaBlackPointTag = CFSTR("bkpt");

/* Deterministic CGDirectDisplayID <-> CFUUIDRef bridge (exported by ColorSync
 * and re-exported by ApplicationServices on macOS). */
static const uint8_t kEdenDisplayUUIDPrefix[12] = {
    0xED, 0xE0, 0x5D, 0x15, 0x44, 0x10, 0x40, 0x00,
    0x80, 0x00, 0x00, 0x00
};

CFUUIDRef CGDisplayCreateUUIDFromDisplayID(uint32_t display)
{
    if (display == 0)
        return NULL;
    CFUUIDBytes b = {
        kEdenDisplayUUIDPrefix[0], kEdenDisplayUUIDPrefix[1],
        kEdenDisplayUUIDPrefix[2], kEdenDisplayUUIDPrefix[3],
        kEdenDisplayUUIDPrefix[4], kEdenDisplayUUIDPrefix[5],
        kEdenDisplayUUIDPrefix[6], kEdenDisplayUUIDPrefix[7],
        kEdenDisplayUUIDPrefix[8], kEdenDisplayUUIDPrefix[9],
        kEdenDisplayUUIDPrefix[10], kEdenDisplayUUIDPrefix[11],
        (uint8_t)((display >> 24) & 0xFF),
        (uint8_t)((display >> 16) & 0xFF),
        (uint8_t)((display >> 8) & 0xFF),
        (uint8_t)(display & 0xFF)
    };
    return CFUUIDCreateFromUUIDBytes(kCFAllocatorDefault, b);
}

uint32_t CGDisplayGetDisplayIDFromUUID(CFUUIDRef uuid)
{
    if (uuid == NULL)
        return 0;
    CFUUIDBytes b = CFUUIDGetUUIDBytes(uuid);
    const uint8_t raw[12] = {
        b.byte0, b.byte1, b.byte2, b.byte3,
        b.byte4, b.byte5, b.byte6, b.byte7,
        b.byte8, b.byte9, b.byte10, b.byte11
    };
    for (size_t i = 0; i < sizeof(kEdenDisplayUUIDPrefix); i++) {
        if (raw[i] != kEdenDisplayUUIDPrefix[i])
            return 0;
    }
    return ((uint32_t)b.byte12 << 24) |
           ((uint32_t)b.byte13 << 16) |
           ((uint32_t)b.byte14 << 8)  |
           (uint32_t)b.byte15;
}

