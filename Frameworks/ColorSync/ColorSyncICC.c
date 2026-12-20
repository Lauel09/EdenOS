/* SPDX-License-Identifier: MPL-2.0 */
/* ICC header/tag directory parsing and LittleCMS 2 (MIT) context helpers.
   All color-conversion math, LUT evaluation, chromatic adaptation, and
   ICC v2/v4.4 tag decoding are delegated to upstream LittleCMS 2. */
#include "ColorSyncInternal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

bool CSReadU32(const uint8_t *p, uint32_t *out) {
    *out = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
    return true;
}

bool CSReadU16(const uint8_t *p, uint16_t *out) {
    *out = (uint16_t)((uint16_t)p[0] << 8 | (uint16_t)p[1]);
    return true;
}

double CSReadS15Fixed16(const uint8_t *p) {
    int32_t v = (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3]);
    return (double)v / 65536.0;
}

uint32_t CSICCComponentCount(uint32_t dataSpace) {
    switch (dataSpace) {
    case CS_SPACE_RGB:
        return 3;
    case CS_SPACE_CMYK:
        return 4;
    case CS_SPACE_GRAY:
        return 1;
    case CS_SPACE_LAB:
    case CS_SPACE_XYZ:
        return 3;
    default:
        return 0;
    }
}

bool CSICCParseBytes(const uint8_t *bytes, size_t length, CSICCProfile *icc) {
    if (bytes == NULL || length < 132)
        return false;
    memset(icc, 0, sizeof *icc);
    icc->bytes = bytes;
    icc->length = length;
    icc->declaredSize = (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 |
                        (uint32_t)bytes[2] << 8 | (uint32_t)bytes[3];
    if (icc->declaredSize < 132 || (size_t)icc->declaredSize > length)
        return false;
    if (memcmp(bytes + 36, "acsp", 4) != 0)
        return false;
    icc->version = (uint32_t)bytes[8] << 24 | (uint32_t)bytes[9] << 16 |
                   (uint32_t)bytes[10] << 8 | (uint32_t)bytes[11];
    icc->deviceClass = (uint32_t)bytes[12] << 24 | (uint32_t)bytes[13] << 16 |
                       (uint32_t)bytes[14] << 8 | (uint32_t)bytes[15];
    icc->dataSpace = (uint32_t)bytes[16] << 24 | (uint32_t)bytes[17] << 16 |
                     (uint32_t)bytes[18] << 8 | (uint32_t)bytes[19];
    icc->pcs = (uint32_t)bytes[20] << 24 | (uint32_t)bytes[21] << 16 |
               (uint32_t)bytes[22] << 8 | (uint32_t)bytes[23];
    icc->headerIntent = (uint32_t)bytes[64] << 24 | (uint32_t)bytes[65] << 16 |
                        (uint32_t)bytes[66] << 8 | (uint32_t)bytes[67];
    for (int i = 0; i < 3; i++)
        icc->illuminant[i] = CSReadS15Fixed16(bytes + 68 + 4 * i);

    uint32_t rawTagCount = (uint32_t)bytes[128] << 24 | (uint32_t)bytes[129] << 16 |
                           (uint32_t)bytes[130] << 8 | (uint32_t)bytes[131];
    if (rawTagCount > CS_MAX_TAGS)
        return false;
    if (132 + (size_t)rawTagCount * 12 > (size_t)icc->declaredSize)
        return false;
    icc->tagCount = (int)rawTagCount;
    for (int i = 0; i < icc->tagCount; i++) {
        const uint8_t *p = bytes + 132 + 12 * i;
        uint32_t sig = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
        uint32_t off = (uint32_t)p[4] << 24 | (uint32_t)p[5] << 16 | (uint32_t)p[6] << 8 | (uint32_t)p[7];
        uint32_t sz  = (uint32_t)p[8] << 24 | (uint32_t)p[9] << 16 | (uint32_t)p[10] << 8 | (uint32_t)p[11];
        if (sz < 8 || (size_t)off > (size_t)icc->declaredSize ||
            (size_t)sz > (size_t)icc->declaredSize - (size_t)off)
            return false;
        icc->tags[i].signature = sig;
        icc->tags[i].offset = off;
        icc->tags[i].size = sz;
    }
    return true;
}

bool CSICCParse(CFDataRef data, CSICCProfile *icc) {
    if (data == NULL)
        return false;
    if (!CSICCParseBytes((const uint8_t *)CFDataGetBytePtr(data), (size_t)CFDataGetLength(data), icc))
        return false;
    icc->data = (CFDataRef)CFRetain(data);
    return true;
}

void CSICCRelease(CSICCProfile *icc) {
    if (icc->data != NULL)
        CFRelease(icc->data);
    memset(icc, 0, sizeof *icc);
}

const CSTag *CSICCFindTag(const CSICCProfile *icc, uint32_t signature) {
    for (int i = 0; i < icc->tagCount; i++)
        if (icc->tags[i].signature == signature)
            return &icc->tags[i];
    return NULL;
}

static void csLcmsSilentErrorHandler(cmsContext ContextID, cmsUInt32Number ErrorCode, const char *Text) {
    (void)ContextID;
    (void)ErrorCode;
    (void)Text;
}

cmsContext CSCreateLCMSContext(void) {
    cmsContext ctx = cmsCreateContext(NULL, NULL);
    if (ctx != NULL)
        cmsSetLogErrorHandlerTHR(ctx, csLcmsSilentErrorHandler);
    return ctx;
}

bool CSValidateLcmsProfile(cmsHPROFILE h) {
    if (h == NULL)
        return false;
    static const cmsTagSignature kCheckTags[] = {
        cmsSigAToB0Tag, cmsSigAToB1Tag, cmsSigAToB2Tag,
        cmsSigBToA0Tag, cmsSigBToA1Tag, cmsSigBToA2Tag,
        cmsSigRedTRCTag, cmsSigGreenTRCTag, cmsSigBlueTRCTag,
        cmsSigGrayTRCTag,
    };
    for (size_t i = 0; i < sizeof(kCheckTags) / sizeof(kCheckTags[0]); i++) {
        if (cmsIsTag(h, kCheckTags[i]) && cmsReadTag(h, kCheckTags[i]) == NULL)
            return false;
    }
    return true;
}

cmsHPROFILE CSProfileOpenLCMS(cmsContext ctx, ColorSyncProfileRef prof) {
    if (ctx == NULL || prof == NULL)
        return NULL;
    CFDataRef data = CSProfileGetData(prof);
    if (data == NULL)
        return NULL;
    CFIndex len = CFDataGetLength(data);
    if (len < 128 || len > (1 << 26))
        return NULL;
    cmsHPROFILE h = cmsOpenProfileFromMemTHR(ctx, CFDataGetBytePtr(data), (cmsUInt32Number)len);
    if (h == NULL)
        return NULL;
    if (!CSValidateLcmsProfile(h)) {
        cmsCloseProfile(h);
        return NULL;
    }

    /* macOS ColorSync parity overrides for built-in Apple ICC profiles:
       1. Apple sRGB v2 (MD5 1d3fda2edb4a89ab60a23c5f7c7d81dd) ships a 1024-entry
          'curv' table that LittleCMS clamps to [0,1] in float/extended transforms.
          Replacing its in-memory TRC with an analytical ICC v4 'para' type 3
          sRGB curve preserves [0,1] precision while matching macOS unbounded
          extended-range extrapolation (e.g. linear 1.5 -> 1.194177).
       2. Apple ITUR_2020 (MD5 2079cdbd29117eb20f40a62df68bbe69) is evaluated by
          macOS ColorSync with the ITU-R BT.1886 display EOTF (pure gamma 2.4). */
    static const uint8_t kAppleSRGBMD5[16] = {
        0x1d, 0x3f, 0xda, 0x2e, 0xdb, 0x4a, 0x89, 0xab,
        0x60, 0xa2, 0x3c, 0x5f, 0x7c, 0x7d, 0x81, 0xdd
    };
    static const uint8_t kAppleRec2020MD5[16] = {
        0x20, 0x79, 0xcd, 0xbd, 0x29, 0x11, 0x7e, 0xb2,
        0x0f, 0x40, 0xa6, 0x2d, 0xf6, 0x8b, 0xbe, 0x69
    };
    ColorSyncMD5 md5 = ColorSyncProfileGetMD5(prof);
    if (memcmp(md5.digest, kAppleSRGBMD5, 16) == 0) {
        static const cmsFloat64Number srgbParams[5] = {
            2.4, 1.0 / 1.055, 0.055 / 1.055, 1.0 / 12.92, 0.04045
        };
        cmsToneCurve *tc = cmsBuildParametricToneCurve(ctx, 4, srgbParams);
        if (tc != NULL) {
            cmsWriteTag(h, cmsSigRedTRCTag, tc);
            cmsWriteTag(h, cmsSigGreenTRCTag, tc);
            cmsWriteTag(h, cmsSigBlueTRCTag, tc);
            cmsFreeToneCurve(tc);
        }
    } else if (memcmp(md5.digest, kAppleRec2020MD5, 16) == 0) {
        cmsToneCurve *tc = cmsBuildGamma(ctx, 2.4);
        if (tc != NULL) {
            cmsWriteTag(h, cmsSigRedTRCTag, tc);
            cmsWriteTag(h, cmsSigGreenTRCTag, tc);
            cmsWriteTag(h, cmsSigBlueTRCTag, tc);
            cmsFreeToneCurve(tc);
        }
    }
    return h;
}

/* IEEE 754 binary16 <-> binary32 */
float CSHalfToFloat(uint16_t h) {
    uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
    uint32_t exp  = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x03FFu;
    uint32_t bits;

    if (exp == 0) {
        if (mant == 0) {
            bits = sign;
        } else {
            exp = 1;
            while ((mant & 0x0400u) == 0) {
                mant <<= 1;
                exp--;
            }
            mant &= 0x03FFu;
            bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (mant << 13);
    } else {
        bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
    }
    float out;
    memcpy(&out, &bits, sizeof out);
    return out;
}

uint16_t CSFloatToHalf(float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    uint32_t sign = (bits >> 16) & 0x8000u;
    int32_t  exp  = (int32_t)((bits >> 23) & 0xFFu) - 127 + 15;
    uint32_t mant = bits & 0x007FFFFFu;

    if (((bits >> 23) & 0xFFu) == 0xFFu) {
        /* Inf or NaN */
        if (mant != 0)
            return (uint16_t)(sign | 0x7E00u | (mant >> 13));
        return (uint16_t)(sign | 0x7C00u);
    }
    if (exp <= 0) {
        if (exp < -10)
            return (uint16_t)sign;
        mant |= 0x00800000u;
        uint32_t shift = (uint32_t)(14 - exp);
        uint32_t roundBit = 1u << (shift - 1);
        return (uint16_t)(sign | ((mant + roundBit) >> shift));
    }
    if (exp >= 31)
        return (uint16_t)(sign | 0x7C00u);
    uint32_t rounded = mant + 0x00001000u;
    if (rounded & 0x00800000u) {
        rounded = 0;
        exp++;
        if (exp >= 31)
            return (uint16_t)(sign | 0x7C00u);
    }
    return (uint16_t)(sign | ((uint32_t)exp << 10) | (rounded >> 13));
}
