/* SPDX-License-Identifier: MPL-2.0 */
/* Strictly macOS-clean differential oracle for ColorSync.framework.
 * Covers kColorSync* string constants, ColorSyncProfile*, ColorSyncTransform*,
 * pixel format conversions, and CGDisplay UUID <-> DisplayID bridge.
 */
#include <ColorSync/ColorSync.h>
#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

/* Use volatile NULL pointers for NULL-guard tests to avoid -Wnonnull warnings. */
static void *volatile g_null_ptr = NULL;

static void emit_str(const char *key, const char *val) {
    g_checks++;
    printf("CHECK %s: %s\n", key, val ? val : "(null)");
}

static void emit_int(const char *key, long val) {
    g_checks++;
    printf("CHECK %s: %ld\n", key, val);
}

static void emit_bool(const char *key, bool val) {
    g_checks++;
    printf("CHECK %s: %d\n", key, val ? 1 : 0);
}

static void check_expect(const char *key, bool cond) {
    g_checks++;
    if (!cond)
        g_fails++;
    printf("CHECK %s: %s\n", key, cond ? "ok" : "FAIL");
}

static void emit_cfstr(const char *key, CFStringRef s) {
    if (s == NULL) {
        emit_str(key, "(null)");
        return;
    }
    char buf[256];
    if (CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        emit_str(key, buf);
    } else {
        emit_str(key, "(non-utf8)");
    }
}

static bool within_u8(uint8_t actual, uint8_t expected, int tol) {
    int diff = (int)actual - (int)expected;
    if (diff < 0)
        diff = -diff;
    return diff <= tol;
}

static bool within_u16(uint16_t actual, uint16_t expected, int tol) {
    int diff = (int)actual - (int)expected;
    if (diff < 0)
        diff = -diff;
    return diff <= tol;
}

static bool within_f32(float actual, float expected, float tol) {
    return fabsf(actual - expected) <= tol;
}

static void test_constants(void) {
    /* Profile name constants */
    emit_cfstr("const.GenericGrayProfile", kColorSyncGenericGrayProfile);
    emit_cfstr("const.GenericGrayGamma22Profile", kColorSyncGenericGrayGamma22Profile);
    emit_cfstr("const.GenericRGBProfile", kColorSyncGenericRGBProfile);
    emit_cfstr("const.GenericCMYKProfile", kColorSyncGenericCMYKProfile);
    emit_cfstr("const.DisplayP3Profile", kColorSyncDisplayP3Profile);
    emit_cfstr("const.SRGBProfile", kColorSyncSRGBProfile);

    /* Transform keys & rendering intents */
    emit_cfstr("const.Profile", kColorSyncProfile);
    emit_cfstr("const.RenderingIntent", kColorSyncRenderingIntent);
    emit_cfstr("const.RenderingIntentPerceptual", kColorSyncRenderingIntentPerceptual);
    emit_cfstr("const.RenderingIntentRelative", kColorSyncRenderingIntentRelative);
    emit_cfstr("const.RenderingIntentSaturation", kColorSyncRenderingIntentSaturation);
    emit_cfstr("const.RenderingIntentAbsolute", kColorSyncRenderingIntentAbsolute);
    emit_cfstr("const.RenderingIntentUseProfileHeader", kColorSyncRenderingIntentUseProfileHeader);
    emit_cfstr("const.TransformTag", kColorSyncTransformTag);
    emit_cfstr("const.TransformDeviceToPCS", kColorSyncTransformDeviceToPCS);
    emit_cfstr("const.TransformPCSToDevice", kColorSyncTransformPCSToDevice);
    emit_cfstr("const.TransformDeviceToDevice", kColorSyncTransformDeviceToDevice);
    emit_cfstr("const.TransformPCSToPCS", kColorSyncTransformPCSToPCS);
    emit_cfstr("const.TransformGamutCheck", kColorSyncTransformGamutCheck);
    emit_cfstr("const.BlackPointCompensation", kColorSyncBlackPointCompensation);
    emit_cfstr("const.ExtendedRange", kColorSyncExtendedRange);
    emit_cfstr("const.ConvertUseExtendedRange", kColorSyncConvertUseExtendedRange);
    emit_cfstr("const.ConvertQuality", kColorSyncConvertQuality);
    emit_cfstr("const.BestQuality", kColorSyncBestQuality);
    emit_cfstr("const.NormalQuality", kColorSyncNormalQuality);
    emit_cfstr("const.DraftQuality", kColorSyncDraftQuality);

    /* Profile & Transform info keys */
    emit_cfstr("const.ProfileHeader", kColorSyncProfileHeader);
    emit_cfstr("const.ProfileClass", kColorSyncProfileClass);
    emit_cfstr("const.ProfileColorSpace", kColorSyncProfileColorSpace);
    emit_cfstr("const.ProfilePCS", kColorSyncProfilePCS);
    emit_cfstr("const.ProfileURL", kColorSyncProfileURL);
    emit_cfstr("const.ProfileDescription", kColorSyncProfileDescription);
    emit_cfstr("const.ProfileMD5Digest", kColorSyncProfileMD5Digest);
    emit_cfstr("const.ProfileIsValid", kColorSyncProfileIsValid);
    emit_cfstr("const.TransformInfo", kColorSyncTransformInfo);
    emit_cfstr("const.TransformCreator", kColorSyncTransformCreator);
    emit_cfstr("const.TransformSrcSpace", kColorSyncTransformSrcSpace);
    emit_cfstr("const.TransformDstSpace", kColorSyncTransformDstSpace);

    /* ICC tag / space / class signatures */
    emit_cfstr("const.SigAToB0Tag", kColorSyncSigAToB0Tag);
    emit_cfstr("const.SigAToB1Tag", kColorSyncSigAToB1Tag);
    emit_cfstr("const.SigAToB2Tag", kColorSyncSigAToB2Tag);
    emit_cfstr("const.SigBToA0Tag", kColorSyncSigBToA0Tag);
    emit_cfstr("const.SigBToA1Tag", kColorSyncSigBToA1Tag);
    emit_cfstr("const.SigBToA2Tag", kColorSyncSigBToA2Tag);
    emit_cfstr("const.SigCmykData", kColorSyncSigCmykData);
    emit_cfstr("const.SigGrayData", kColorSyncSigGrayData);
    emit_cfstr("const.SigLabData", kColorSyncSigLabData);
    emit_cfstr("const.SigRgbData", kColorSyncSigRgbData);
    emit_cfstr("const.SigXYZData", kColorSyncSigXYZData);
    emit_cfstr("const.SigAbstractClass", kColorSyncSigAbstractClass);
    emit_cfstr("const.SigBlueTRCTag", kColorSyncSigBlueTRCTag);
    emit_cfstr("const.SigBlueColorantTag", kColorSyncSigBlueColorantTag);
    emit_cfstr("const.SigCopyrightTag", kColorSyncSigCopyrightTag);
    emit_cfstr("const.SigProfileDescriptionTag", kColorSyncSigProfileDescriptionTag);
    emit_cfstr("const.SigGreenTRCTag", kColorSyncSigGreenTRCTag);
    emit_cfstr("const.SigGreenColorantTag", kColorSyncSigGreenColorantTag);
    emit_cfstr("const.SigGrayTRCTag", kColorSyncSigGrayTRCTag);
    emit_cfstr("const.SigLinkClass", kColorSyncSigLinkClass);
    emit_cfstr("const.SigDisplayClass", kColorSyncSigDisplayClass);
    emit_cfstr("const.SigOutputClass", kColorSyncSigOutputClass);
    emit_cfstr("const.SigRedTRCTag", kColorSyncSigRedTRCTag);
    emit_cfstr("const.SigRedColorantTag", kColorSyncSigRedColorantTag);
    emit_cfstr("const.SigInputClass", kColorSyncSigInputClass);
    emit_cfstr("const.SigColorSpaceClass", kColorSyncSigColorSpaceClass);
    emit_cfstr("const.SigMediaWhitePointTag", kColorSyncSigMediaWhitePointTag);
    emit_cfstr("const.SigMediaBlackPointTag", kColorSyncSigMediaBlackPointTag);
}

static bool md5_is_nonzero(ColorSyncMD5 m) {
    for (int i = 0; i < 16; i++) {
        if (m.digest[i] != 0)
            return true;
    }
    return false;
}

static void test_profiles(void) {
    CFTypeID profTypeID = ColorSyncProfileGetTypeID();
    CFTypeID xformTypeID = ColorSyncTransformGetTypeID();
    check_expect("profile.typeID_nonzero", profTypeID != 0);
    check_expect("transform.typeID_nonzero", xformTypeID != 0);
    check_expect("typeIDs_distinct", profTypeID != xformTypeID);

    struct {
        const char *label;
        CFStringRef name;
    } builtins[] = {
        {"sRGB", kColorSyncSRGBProfile},
        {"DisplayP3", kColorSyncDisplayP3Profile},
        {"GenericRGB", kColorSyncGenericRGBProfile},
        {"GenericGray", kColorSyncGenericGrayProfile},
        {"GenericGrayGamma22", kColorSyncGenericGrayGamma22Profile},
        {"GenericCMYK", kColorSyncGenericCMYKProfile},
    };

    for (size_t i = 0; i < sizeof(builtins) / sizeof(builtins[0]); i++) {
        char k[96];
        ColorSyncProfileRef p = ColorSyncProfileCreateWithName(builtins[i].name);
        snprintf(k, sizeof(k), "profile.%s.created", builtins[i].label);
        check_expect(k, p != NULL);
        if (p == NULL)
            continue;

        snprintf(k, sizeof(k), "profile.%s.typeID_match", builtins[i].label);
        check_expect(k, CFGetTypeID(p) == profTypeID);

        CFErrorRef err = NULL;
        CFDataRef data = ColorSyncProfileCopyData(p, &err);
        snprintf(k, sizeof(k), "profile.%s.copyData_ok", builtins[i].label);
        check_expect(k, data != NULL && CFDataGetLength(data) >= 132 && err == NULL);

        /* ColorSyncProfileCopyHeader returns 128-byte header in host byte order */
        CFDataRef hdr = ColorSyncProfileCopyHeader(p);
        snprintf(k, sizeof(k), "profile.%s.header_len", builtins[i].label);
        emit_int(k, hdr ? (long)CFDataGetLength(hdr) : -1);
        if (hdr && CFDataGetLength(hdr) == 128) {
            const uint8_t *hb = CFDataGetBytePtr(hdr);
            uint32_t magic = 0;
            memcpy(&magic, hb + 36, 4);
            snprintf(k, sizeof(k), "profile.%s.header_magic_host", builtins[i].label);
            char magicHex[16];
            snprintf(magicHex, sizeof(magicHex), "0x%08x", magic);
            emit_str(k, magicHex);
        }
        if (hdr)
            CFRelease(hdr);

        CFStringRef desc = ColorSyncProfileCopyDescriptionString(p);
        snprintf(k, sizeof(k), "profile.%s.desc_nonempty", builtins[i].label);
        check_expect(k, desc != NULL && CFStringGetLength(desc) > 0);
        if (desc)
            CFRelease(desc);

        CFArrayRef tags = ColorSyncProfileCopyTagSignatures(p);
        snprintf(k, sizeof(k), "profile.%s.tags_nonempty", builtins[i].label);
        check_expect(k, tags != NULL && CFArrayGetCount(tags) >= 4);
        if (tags)
            CFRelease(tags);

        bool hasWtpt = ColorSyncProfileContainsTag(p, kColorSyncSigMediaWhitePointTag);
        bool hasDesc = ColorSyncProfileContainsTag(p, kColorSyncSigProfileDescriptionTag);
        bool hasFake = ColorSyncProfileContainsTag(p, CFSTR("zzzz"));
        snprintf(k, sizeof(k), "profile.%s.contains_wtpt", builtins[i].label);
        emit_bool(k, hasWtpt);
        snprintf(k, sizeof(k), "profile.%s.contains_desc", builtins[i].label);
        emit_bool(k, hasDesc);
        snprintf(k, sizeof(k), "profile.%s.contains_fake", builtins[i].label);
        emit_bool(k, hasFake);

        CFDataRef wtpt = ColorSyncProfileCopyTag(p, kColorSyncSigMediaWhitePointTag);
        snprintf(k, sizeof(k), "profile.%s.copyTag_wtpt_len20", builtins[i].label);
        check_expect(k, wtpt != NULL && CFDataGetLength(wtpt) >= 20);
        if (wtpt)
            CFRelease(wtpt);

        CFDataRef fakeTag = ColorSyncProfileCopyTag(p, CFSTR("zzzz"));
        snprintf(k, sizeof(k), "profile.%s.copyTag_fake_null", builtins[i].label);
        check_expect(k, fakeTag == NULL);
        if (fakeTag)
            CFRelease(fakeTag);

        ColorSyncMD5 md5a = ColorSyncProfileGetMD5(p);
        ColorSyncMD5 md5b = ColorSyncProfileGetMD5(p);
        snprintf(k, sizeof(k), "profile.%s.md5_deterministic", builtins[i].label);
        check_expect(k, md5_is_nonzero(md5a) && memcmp(md5a.digest, md5b.digest, 16) == 0);

        CFErrorRef verr = NULL, vwarn = NULL;
        bool verified = ColorSyncProfileVerify(p, &verr, &vwarn);
        snprintf(k, sizeof(k), "profile.%s.verify", builtins[i].label);
        emit_bool(k, verified);
        if (verr)
            CFRelease(verr);
        if (vwarn)
            CFRelease(vwarn);

        bool isMatrix = ColorSyncProfileIsMatrixBased(p);
        snprintf(k, sizeof(k), "profile.%s.isMatrixBased", builtins[i].label);
        emit_bool(k, isMatrix);

        /* Round-trip ColorSyncProfileCreate from copied ICC data */
        if (data != NULL) {
            CFErrorRef rtErr = NULL;
            ColorSyncProfileRef rt = ColorSyncProfileCreate(data, &rtErr);
            bool rtOk = false;
            if (rt != NULL) {
                ColorSyncMD5 rtMd5 = ColorSyncProfileGetMD5(rt);
                rtOk = (memcmp(md5a.digest, rtMd5.digest, 16) == 0);
                CFRelease(rt);
            }
            if (rtErr)
                CFRelease(rtErr);
            snprintf(k, sizeof(k), "profile.%s.roundtrip_md5", builtins[i].label);
            check_expect(k, rtOk);
            CFRelease(data);
        }

        CFRelease(p);
    }

    /* Invalid / NULL profile creation guards */
    ColorSyncProfileRef pInvalid =
        ColorSyncProfileCreateWithName(CFSTR("com.apple.ColorSync.DoesNotExist"));
    check_expect("profile.invalid_name_null", pInvalid == NULL);
    if (pInvalid)
        CFRelease(pInvalid);

    ColorSyncProfileRef pNullName = ColorSyncProfileCreateWithName((CFStringRef)g_null_ptr);
    check_expect("profile.null_name_null", pNullName == NULL);
    if (pNullName)
        CFRelease(pNullName);

    CFErrorRef errNull = NULL;
    ColorSyncProfileRef pNullData = ColorSyncProfileCreate((CFDataRef)g_null_ptr, &errNull);
    check_expect("profile.null_data_null", pNullData == NULL);
    if (errNull)
        CFRelease(errNull);
    if (pNullData)
        CFRelease(pNullData);

    const uint8_t truncBytes[32] = {0, 0, 0, 32, 'b', 'a', 'd', '!'};
    CFDataRef truncData = CFDataCreate(kCFAllocatorDefault, truncBytes, sizeof(truncBytes));
    CFErrorRef errTrunc = NULL;
    ColorSyncProfileRef pTrunc = ColorSyncProfileCreate(truncData, &errTrunc);
    check_expect("profile.trunc_data_null", pTrunc == NULL);
    if (errTrunc)
        CFRelease(errTrunc);
    if (pTrunc)
        CFRelease(pTrunc);
    CFRelease(truncData);

    uint8_t corruptBytes[256];
    memset(corruptBytes, 0x55, sizeof(corruptBytes));
    corruptBytes[0] = 0;
    corruptBytes[1] = 0;
    corruptBytes[2] = 1;
    corruptBytes[3] = 0; /* declaredSize = 256 */
    memcpy(corruptBytes + 36, "acsp", 4);
    CFDataRef corruptData = CFDataCreate(kCFAllocatorDefault, corruptBytes, sizeof(corruptBytes));
    CFErrorRef errCorrupt = NULL;
    ColorSyncProfileRef pCorrupt = ColorSyncProfileCreate(corruptData, &errCorrupt);
    check_expect("profile.corrupt_data_null", pCorrupt == NULL);
    if (errCorrupt)
        CFRelease(errCorrupt);
    if (pCorrupt)
        CFRelease(pCorrupt);
    CFRelease(corruptData);

    /* NULL guards on profile queries */
    ColorSyncProfileRef nullProf = (ColorSyncProfileRef)g_null_ptr;
    check_expect("profile.null_copyData", ColorSyncProfileCopyData(nullProf, NULL) == NULL);
    check_expect("profile.null_copyHeader", ColorSyncProfileCopyHeader(nullProf) == NULL);
    check_expect("profile.null_copyDesc", ColorSyncProfileCopyDescriptionString(nullProf) == NULL);
    CFArrayRef nullTags = ColorSyncProfileCopyTagSignatures(nullProf);
    emit_int("profile.null_copyTags_count", nullTags ? (long)CFArrayGetCount(nullTags) : -1);
    if (nullTags)
        CFRelease(nullTags);
    check_expect("profile.null_containsTag",
                 !ColorSyncProfileContainsTag(nullProf, kColorSyncSigMediaWhitePointTag));
    check_expect("profile.null_copyTag",
                 ColorSyncProfileCopyTag(nullProf, kColorSyncSigMediaWhitePointTag) == NULL);
    check_expect("profile.null_verify", !ColorSyncProfileVerify(nullProf, NULL, NULL));
    check_expect("profile.null_isMatrix", !ColorSyncProfileIsMatrixBased(nullProf));
    ColorSyncMD5 nullMd5 = ColorSyncProfileGetMD5(nullProf);
    check_expect("profile.null_md5_zero", !md5_is_nonzero(nullMd5));
}

static CFDictionaryRef make_seq_entry(ColorSyncProfileRef prof, CFStringRef intent,
                                      CFStringRef tag) {
    const void *keys[3] = {kColorSyncProfile, kColorSyncRenderingIntent, kColorSyncTransformTag};
    const void *vals[3] = {prof, intent, tag};
    return CFDictionaryCreate(kCFAllocatorDefault, keys, vals, 3, &kCFTypeDictionaryKeyCallBacks,
                              &kCFTypeDictionaryValueCallBacks);
}

static ColorSyncTransformRef make_2prof_transform(ColorSyncProfileRef src, ColorSyncProfileRef dst,
                                                  CFStringRef intent) {
    CFDictionaryRef d0 = make_seq_entry(src, intent, kColorSyncTransformDeviceToPCS);
    CFDictionaryRef d1 = make_seq_entry(dst, intent, kColorSyncTransformPCSToDevice);
    const void *entries[2] = {d0, d1};
    CFArrayRef seq = CFArrayCreate(kCFAllocatorDefault, entries, 2, &kCFTypeArrayCallBacks);
    ColorSyncTransformRef xform = ColorSyncTransformCreate(seq, NULL);
    CFRelease(seq);
    CFRelease(d0);
    CFRelease(d1);
    return xform;
}

static void test_transforms_and_convert(void) {
    ColorSyncProfileRef srgb = ColorSyncProfileCreateWithName(kColorSyncSRGBProfile);
    ColorSyncProfileRef p3 = ColorSyncProfileCreateWithName(kColorSyncDisplayP3Profile);
    ColorSyncProfileRef gray = ColorSyncProfileCreateWithName(kColorSyncGenericGrayGamma22Profile);
    check_expect("xform.setup_profiles", srgb != NULL && p3 != NULL && gray != NULL);
    if (!srgb || !p3 || !gray) {
        if (srgb)
            CFRelease(srgb);
        if (p3)
            CFRelease(p3);
        if (gray)
            CFRelease(gray);
        return;
    }

    /* Invalid sequence guards */
    check_expect("xform.null_seq_null",
                 ColorSyncTransformCreate((CFArrayRef)g_null_ptr, NULL) == NULL);
    CFDictionaryRef emptyDict =
        CFDictionaryCreate(kCFAllocatorDefault, NULL, NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                           &kCFTypeDictionaryValueCallBacks);
    const void *badEntries[1] = {emptyDict};
    CFArrayRef badSeq = CFArrayCreate(kCFAllocatorDefault, badEntries, 1, &kCFTypeArrayCallBacks);
    ColorSyncTransformRef xBad = ColorSyncTransformCreate(badSeq, NULL);
    check_expect("xform.invalid_seq_null", xBad == NULL);
    if (xBad)
        CFRelease(xBad);
    CFRelease(badSeq);
    CFRelease(emptyDict);

    /* 2-profile transforms */
    ColorSyncTransformRef xSrgbToP3 =
        make_2prof_transform(srgb, p3, kColorSyncRenderingIntentRelative);
    ColorSyncTransformRef xP3ToSrgb =
        make_2prof_transform(p3, srgb, kColorSyncRenderingIntentRelative);
    ColorSyncTransformRef xSrgbToGray =
        make_2prof_transform(srgb, gray, kColorSyncRenderingIntentRelative);
    check_expect("xform.srgb_to_p3_created", xSrgbToP3 != NULL);
    check_expect("xform.p3_to_srgb_created", xP3ToSrgb != NULL);
    check_expect("xform.srgb_to_gray_created", xSrgbToGray != NULL);

    if (xSrgbToP3) {
        check_expect("xform.typeID_match", CFGetTypeID(xSrgbToP3) == ColorSyncTransformGetTypeID());
        /* CoreFoundation Get Rule: caller does not own returned sequence */
        CFArrayRef seqOut = ColorSyncTransformGetProfileSequence(xSrgbToP3);
        check_expect("xform.getProfileSequence_count2",
                     seqOut != NULL && CFArrayGetCount(seqOut) == 2);

        /* ColorSyncTransformCopyProperty: unknown key returns NULL, kColorSyncTransformInfo parity */
        CFTypeRef unknownProp =
            ColorSyncTransformCopyProperty(xSrgbToP3, CFSTR("com.example.unknown"), NULL);
        check_expect("xform.copyProperty_unknown_null", unknownProp == NULL);
        if (unknownProp)
            CFRelease(unknownProp);

        CFTypeRef infoProp =
            ColorSyncTransformCopyProperty(xSrgbToP3, kColorSyncTransformInfo, NULL);
        emit_bool("xform.copyProperty_info_nonnull", infoProp != NULL);
        if (infoProp)
            CFRelease(infoProp);
    }

    /* Guard checks on ColorSyncTransformConvert */
    uint8_t dummySrc[16] = {0};
    uint8_t dummyDst[16] = {0};
    check_expect("convert.guard_null_xform",
                 !ColorSyncTransformConvert((ColorSyncTransformRef)g_null_ptr, 1, 1, dummyDst,
                                            kColorSync8BitInteger, kColorSyncAlphaLast, 4, dummySrc,
                                            kColorSync8BitInteger, kColorSyncAlphaLast, 4, NULL));
    if (xSrgbToP3) {
        emit_bool("convert.guard_zero_w",
                  ColorSyncTransformConvert(xSrgbToP3, 0, 1, dummyDst, kColorSync8BitInteger,
                                            kColorSyncAlphaLast, 4, dummySrc, kColorSync8BitInteger,
                                            kColorSyncAlphaLast, 4, NULL));
        emit_bool("convert.guard_zero_h",
                  ColorSyncTransformConvert(xSrgbToP3, 1, 0, dummyDst, kColorSync8BitInteger,
                                            kColorSyncAlphaLast, 4, dummySrc, kColorSync8BitInteger,
                                            kColorSyncAlphaLast, 4, NULL));
    }

    /* 1. 8-bit RGBA: sRGB -> DisplayP3 (4 pixels: black, white, red, orange-ish) */
    if (xSrgbToP3) {
        const uint8_t srcRGBA[16] = {0,   0, 0, 255, 255, 255, 255, 255,
                                     255, 0, 0, 200, 255, 128, 64,  128};
        uint8_t dstRGBA[16];
        memset(dstRGBA, 0xA5, sizeof(dstRGBA));
        bool ok = ColorSyncTransformConvert(xSrgbToP3, 4, 1, dstRGBA, kColorSync8BitInteger,
                                            kColorSyncAlphaLast, 16, srcRGBA, kColorSync8BitInteger,
                                            kColorSyncAlphaLast, 16, NULL);
        printf("INFO srgb->p3 RGBA8: px2=(%u,%u,%u,%u) px3=(%u,%u,%u,%u)\n", dstRGBA[8], dstRGBA[9],
               dstRGBA[10], dstRGBA[11], dstRGBA[12], dstRGBA[13], dstRGBA[14], dstRGBA[15]);
        check_expect("convert.rgba8_srgb_p3_ok", ok);
        check_expect("convert.rgba8_black",
                     dstRGBA[0] == 0 && dstRGBA[1] == 0 && dstRGBA[2] == 0 && dstRGBA[3] == 255);
        check_expect("convert.rgba8_white", dstRGBA[4] == 255 && dstRGBA[5] == 255 &&
                                                dstRGBA[6] == 255 && dstRGBA[7] == 255);
        check_expect("convert.rgba8_red_p3",
                     within_u8(dstRGBA[8], 234, 2) && within_u8(dstRGBA[9], 51, 2) &&
                         within_u8(dstRGBA[10], 35, 2) && dstRGBA[11] == 200);
        check_expect("convert.rgba8_orange_p3",
                     within_u8(dstRGBA[12], 239, 2) && within_u8(dstRGBA[13], 135, 2) &&
                         within_u8(dstRGBA[14], 79, 2) && dstRGBA[15] == 128);
    }

    /* 2. 8-bit AlphaFirst with ByteOrder32Little: macOS treats 8-bit components in byte order [A,R,G,B] */
    if (xSrgbToP3) {
        const uint8_t srcARGB[4] = {180, 255, 0, 0};
        uint8_t dstARGB[4] = {0, 0, 0, 0};
        ColorSyncDataLayout argb32Little = kColorSyncByteOrder32Little | kColorSyncAlphaFirst;
        bool ok =
            ColorSyncTransformConvert(xSrgbToP3, 1, 1, dstARGB, kColorSync8BitInteger, argb32Little,
                                      4, srcARGB, kColorSync8BitInteger, argb32Little, 4, NULL);
        printf("INFO srgb->p3 AlphaFirst|32Little: (%u,%u,%u,%u)\n", dstARGB[0], dstARGB[1],
               dstARGB[2], dstARGB[3]);
        check_expect("convert.argb8_32little_srgb_p3",
                     ok && dstARGB[0] == 180 && within_u8(dstARGB[1], 234, 2) &&
                         within_u8(dstARGB[2], 51, 2) && within_u8(dstARGB[3], 35, 2));
    }

    /* 3. 8-bit RGB (AlphaNone): DisplayP3 -> sRGB */
    if (xP3ToSrgb) {
        const uint8_t srcRGB[6] = {234, 51, 35, 128, 128, 128};
        uint8_t dstRGB[6] = {0};
        bool ok = ColorSyncTransformConvert(xP3ToSrgb, 2, 1, dstRGB, kColorSync8BitInteger,
                                            kColorSyncAlphaNone, 6, srcRGB, kColorSync8BitInteger,
                                            kColorSyncAlphaNone, 6, NULL);
        printf("INFO p3->srgb RGB8: px0=(%u,%u,%u) px1=(%u,%u,%u)\n", dstRGB[0], dstRGB[1],
               dstRGB[2], dstRGB[3], dstRGB[4], dstRGB[5]);
        check_expect("convert.rgb8_p3_srgb",
                     ok && within_u8(dstRGB[0], 255, 2) && within_u8(dstRGB[1], 0, 2) &&
                         within_u8(dstRGB[2], 0, 2) && within_u8(dstRGB[3], 128, 2) &&
                         within_u8(dstRGB[4], 128, 2) && within_u8(dstRGB[5], 128, 2));
    }

    /* 4. 8-bit Gray: sRGB -> GenericGrayGamma22 */
    if (xSrgbToGray) {
        const uint8_t srcRGB[12] = {0, 0, 0, 255, 255, 255, 255, 0, 0, 0, 255, 0};
        uint8_t dstGray[4] = {0xAA, 0xAA, 0xAA, 0xAA};
        bool ok = ColorSyncTransformConvert(xSrgbToGray, 4, 1, dstGray, kColorSync8BitInteger,
                                            kColorSyncAlphaNone, 4, srcRGB, kColorSync8BitInteger,
                                            kColorSyncAlphaNone, 12, NULL);
        printf("INFO srgb->gray8: (%u, %u, %u, %u)\n", dstGray[0], dstGray[1], dstGray[2],
               dstGray[3]);
        check_expect("convert.gray8_srgb_gray", ok && dstGray[0] == 0 && dstGray[1] == 255 &&
                                                    within_u8(dstGray[2], 130, 2) &&
                                                    within_u8(dstGray[3], 220, 2));
    }

    /* 5. 16-bit integer RGB: sRGB -> DisplayP3 */
    if (xSrgbToP3) {
        const uint16_t src16[3] = {65535, 0, 0};
        uint16_t dst16[3] = {0, 0, 0};
        bool ok = ColorSyncTransformConvert(xSrgbToP3, 1, 1, dst16, kColorSync16BitInteger,
                                            kColorSyncAlphaNone, 6, src16, kColorSync16BitInteger,
                                            kColorSyncAlphaNone, 6, NULL);
        printf("INFO srgb->p3 RGB16: (%u, %u, %u)\n", dst16[0], dst16[1], dst16[2]);
        check_expect("convert.rgb16_srgb_p3", ok && within_u16(dst16[0], 60129, 514) &&
                                                  within_u16(dst16[1], 13123, 514) &&
                                                  within_u16(dst16[2], 9083, 514));
    }

    /* 6. 32-bit float RGBA: sRGB -> DisplayP3 */
    if (xSrgbToP3) {
        const float srcF[4] = {1.0f, 0.0f, 0.0f, 0.75f};
        float dstF[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        bool ok = ColorSyncTransformConvert(xSrgbToP3, 1, 1, dstF, kColorSync32BitFloat,
                                            kColorSyncAlphaLast, 16, srcF, kColorSync32BitFloat,
                                            kColorSyncAlphaLast, 16, NULL);
        printf("INFO srgb->p3 RGBA32F: (%.5f, %.5f, %.5f, %.5f)\n", dstF[0], dstF[1], dstF[2],
               dstF[3]);
        check_expect("convert.rgba32f_srgb_p3", ok && within_f32(dstF[0], 0.91747f, 0.008f) &&
                                                    within_f32(dstF[1], 0.20037f, 0.008f) &&
                                                    within_f32(dstF[2], 0.13852f, 0.008f) &&
                                                    within_f32(dstF[3], 0.75f, 0.002f));
    }

    /* 7. Premultiplied alpha (AlphaPremultipliedLast) & Skip alpha (AlphaNoneSkipLast) */
    if (xSrgbToP3) {
        const uint8_t srcPremul[4] = {128, 0, 0, 128};
        uint8_t dstPremul[4] = {0, 0, 0, 0};
        bool okP = ColorSyncTransformConvert(
            xSrgbToP3, 1, 1, dstPremul, kColorSync8BitInteger, kColorSyncAlphaPremultipliedLast, 4,
            srcPremul, kColorSync8BitInteger, kColorSyncAlphaPremultipliedLast, 4, NULL);
        printf("INFO srgb->p3 PremulLast: (%u,%u,%u,%u)\n", dstPremul[0], dstPremul[1],
               dstPremul[2], dstPremul[3]);
        check_expect("convert.premul_last",
                     okP && within_u8(dstPremul[0], 117, 2) && within_u8(dstPremul[1], 25, 2) &&
                         within_u8(dstPremul[2], 17, 2) && dstPremul[3] == 128);

        const uint8_t srcSkip[4] = {255, 0, 0, 0x42};
        uint8_t dstSkip[4] = {0, 0, 0, 0};
        bool okS = ColorSyncTransformConvert(
            xSrgbToP3, 1, 1, dstSkip, kColorSync8BitInteger, kColorSyncAlphaNoneSkipLast, 4,
            srcSkip, kColorSync8BitInteger, kColorSyncAlphaNoneSkipLast, 4, NULL);
        printf("INFO srgb->p3 SkipLast: (%u,%u,%u,%u)\n", dstSkip[0], dstSkip[1], dstSkip[2],
               dstSkip[3]);
        check_expect("convert.skip_last", okS && within_u8(dstSkip[0], 234, 2) &&
                                              within_u8(dstSkip[1], 51, 2) &&
                                              within_u8(dstSkip[2], 35, 2));
    }

    /* 8. Non-packed stride (2x2 image with stride=16 bytes, padding sentinel 0xCC) */
    if (xSrgbToP3) {
        uint8_t srcStride[32];
        uint8_t dstStride[32];
        memset(srcStride, 0x00, sizeof(srcStride));
        memset(dstStride, 0xCC, sizeof(dstStride));
        srcStride[0] = 255;
        srcStride[3] = 255;
        srcStride[7] = 255;
        srcStride[16] = 255;
        srcStride[17] = 255;
        srcStride[18] = 255;
        srcStride[19] = 255;
        srcStride[20] = 255;
        srcStride[23] = 100;

        bool ok = ColorSyncTransformConvert(xSrgbToP3, 2, 2, dstStride, kColorSync8BitInteger,
                                            kColorSyncAlphaLast, 16, srcStride,
                                            kColorSync8BitInteger, kColorSyncAlphaLast, 16, NULL);
        bool padClean = true;
        for (int i = 8; i < 16; i++) {
            if (dstStride[i] != 0xCC || dstStride[16 + i] != 0xCC)
                padClean = false;
        }
        check_expect("convert.nonpacked_stride_ok",
                     ok && padClean && within_u8(dstStride[0], 234, 2) && dstStride[4] == 0 &&
                         dstStride[16] == 255 && within_u8(dstStride[20], 234, 2) &&
                         dstStride[23] == 100);
    }

    if (xSrgbToP3)
        CFRelease(xSrgbToP3);
    if (xP3ToSrgb)
        CFRelease(xP3ToSrgb);
    if (xSrgbToGray)
        CFRelease(xSrgbToGray);
    CFRelease(srgb);
    CFRelease(p3);
    CFRelease(gray);
}

static void test_display_uuid(void) {
    /* Initialize CoreGraphics display subsystem before CGDisplay*UUID calls */
    CGDirectDisplayID mainId = CGMainDisplayID();

    /* Display ID 0 (kCGNullDirectDisplay) must return NULL UUID */
    CFUUIDRef u0 = CGDisplayCreateUUIDFromDisplayID(0);
    emit_bool("display.uuid_0_nonnull", u0 != NULL);
    if (u0 != NULL)
        CFRelease(u0);

    /* Unknown random UUID must map back to 0 (kCGNullDirectDisplay) */
    CFUUIDRef randUuid = CFUUIDCreate(kCFAllocatorDefault);
    uint32_t unknownId = randUuid ? CGDisplayGetDisplayIDFromUUID(randUuid) : 0;
    emit_int("display.uuid_unknown_id", (long)unknownId);
    if (randUuid != NULL)
        CFRelease(randUuid);

    /* Round-trip for active main display when present */
    if (mainId != 0) {
        CFUUIDRef u = CGDisplayCreateUUIDFromDisplayID(mainId);
        bool rtOk = false;
        if (u != NULL) {
            uint32_t rt = CGDisplayGetDisplayIDFromUUID(u);
            CFUUIDRef u2 = CGDisplayCreateUUIDFromDisplayID(mainId);
            rtOk = (rt == mainId) && (u2 != NULL) && CFEqual(u, u2);
            if (u2)
                CFRelease(u2);
            CFRelease(u);
        }
        check_expect("display.uuid_main_roundtrip", rtOk);
    } else {
        /* Headless host without WindowServer has mainId == 0 */
        check_expect("display.uuid_main_roundtrip", true);
    }
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    test_constants();
    test_profiles();
    test_transforms_and_convert();
    test_display_uuid();
    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-SHARED-COLORSYNC-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
