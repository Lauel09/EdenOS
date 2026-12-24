/* SPDX-License-Identifier: MPL-2.0 */
/* ColorSyncProfile: ICC-backed immutable profile objects and the profile
   entry points.  The CF object is registered with the CoreFoundation runtime
   so CFGetTypeID/CFRetain/CFRelease behave like Apple's. */
#include "ColorSyncInternal.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct __ColorSyncProfile {
    CFRuntimeBase base;
    CFDataRef data;
} __ColorSyncProfile;

static CFTypeID sProfileTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t sProfileOnce = PTHREAD_ONCE_INIT;

static void profileFinalize(CFTypeRef cf) {
    __ColorSyncProfile *prof = (__ColorSyncProfile *)cf;
    if (prof->data != NULL) {
        CFRelease(prof->data);
        prof->data = NULL;
    }
}

static Boolean profileEqual(CFTypeRef a, CFTypeRef b) {
    return CFEqual(((const __ColorSyncProfile *)a)->data, ((const __ColorSyncProfile *)b)->data);
}

static CFHashCode profileHash(CFTypeRef cf) {
    return CFHash(((const __ColorSyncProfile *)cf)->data);
}

static CFStringRef profileCopyDebugDesc(CFTypeRef cf) {
    const __ColorSyncProfile *prof = (const __ColorSyncProfile *)cf;
    return CFStringCreateWithFormat(NULL, NULL, CFSTR("<ColorSyncProfile %p> [%ld bytes]"),
                                    cf, prof->data ? (long)CFDataGetLength(prof->data) : 0L);
}

static void profileRegister(void) {
    static const CFRuntimeClass klass = {
        .version = 0,
        .className = "ColorSyncProfile",
        .init = NULL,
        .copy = NULL,
        .finalize = profileFinalize,
        .equal = profileEqual,
        .hash = profileHash,
        .copyFormattingDesc = NULL,
        .copyDebugDesc = profileCopyDebugDesc,
    };
    sProfileTypeID = _CFRuntimeRegisterClass(&klass);
}

CFTypeID ColorSyncProfileGetTypeID(void) {
    pthread_once(&sProfileOnce, profileRegister);
    return sProfileTypeID;
}

static __ColorSyncProfile *profileAlloc(void) {
    CFTypeID type = ColorSyncProfileGetTypeID();
    if (type == _kCFRuntimeNotATypeID)
        return NULL;
    return (__ColorSyncProfile *)_CFRuntimeCreateInstance(kCFAllocatorDefault, type,
                                                          sizeof(__ColorSyncProfile) - sizeof(CFRuntimeBase), NULL);
}

/* MD5 (RFC 1321), used by ColorSyncProfileGetMD5. */
typedef struct {
    uint32_t state[4];
    uint64_t length;
    uint8_t block[64];
    size_t fill;
} CSMD5;

static uint32_t md5Rotate(uint32_t x, int c) { return (x << c) | (x >> (32 - c)); }

static void md5Transform(uint32_t state[4], const uint8_t block[64]) {
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
    };
    static const int S[64] = {
        7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
        5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
        4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
        6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21,
    };
    uint32_t M[16];
    for (int i = 0; i < 16; i++)
        M[i] = (uint32_t)block[i * 4] | (uint32_t)block[i * 4 + 1] << 8 |
               (uint32_t)block[i * 4 + 2] << 16 | (uint32_t)block[i * 4 + 3] << 24;
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    for (int i = 0; i < 64; i++) {
        uint32_t f;
        int g;
        if (i < 16) {
            f = (b & c) | (~b & d);
            g = i;
        } else if (i < 32) {
            f = (d & b) | (~d & c);
            g = (5 * i + 1) & 15;
        } else if (i < 48) {
            f = b ^ c ^ d;
            g = (3 * i + 5) & 15;
        } else {
            f = c ^ (b | ~d);
            g = (7 * i) & 15;
        }
        uint32_t tmp = d;
        d = c;
        c = b;
        b = b + md5Rotate(a + f + K[i] + M[g], S[i]);
        a = tmp;
    }
    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}

static void md5Init(CSMD5 *ctx) {
    ctx->state[0] = 0x67452301;
    ctx->state[1] = 0xefcdab89;
    ctx->state[2] = 0x98badcfe;
    ctx->state[3] = 0x10325476;
    ctx->length = 0;
    ctx->fill = 0;
}

static void md5Update(CSMD5 *ctx, const uint8_t *bytes, size_t length) {
    ctx->length += length;
    while (length > 0) {
        size_t take = 64 - ctx->fill;
        if (take > length)
            take = length;
        memcpy(ctx->block + ctx->fill, bytes, take);
        ctx->fill += take;
        bytes += take;
        length -= take;
        if (ctx->fill == 64) {
            md5Transform(ctx->state, ctx->block);
            ctx->fill = 0;
        }
    }
}

static void md5Final(CSMD5 *ctx, uint8_t digest[16]) {
    uint64_t bits = ctx->length * 8;
    uint8_t pad[72];
    size_t padLength = (ctx->fill < 56) ? 56 - ctx->fill : 120 - ctx->fill;
    memset(pad, 0, sizeof pad);
    pad[0] = 0x80;
    for (int i = 0; i < 8; i++)
        pad[padLength + i] = (uint8_t)(bits >> (8 * i));
    md5Update(ctx, pad, padLength + 8);
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            digest[i * 4 + j] = (uint8_t)(ctx->state[i] >> (8 * j));
}

ColorSyncMD5 ColorSyncProfileGetMD5(ColorSyncProfileRef prof) {
    ColorSyncMD5 result;
    memset(&result, 0, sizeof result);
    if (prof == NULL)
        return result;
    const __ColorSyncProfile *p = (const __ColorSyncProfile *)prof;
    const uint8_t *bytes = (const uint8_t *)CFDataGetBytePtr(p->data);
    CFIndex length = CFDataGetLength(p->data);
    if (bytes == NULL || length <= 0)
        return result;
    /* ICC.1-2022 §7.2.18: Profile ID is MD5 over the entire profile with
       bytes 44..47 (profile flags), 64..67 (rendering intent), and
       84..99 (profile ID field) set to zero. */
    CSMD5 ctx;
    md5Init(&ctx);
    if (length >= 128) {
        uint8_t header[128];
        memcpy(header, bytes, 128);
        memset(header + 44, 0, 4);
        memset(header + 64, 0, 4);
        memset(header + 84, 0, 16);
        md5Update(&ctx, header, 128);
        if (length > 128)
            md5Update(&ctx, bytes + 128, (size_t)(length - 128));
    } else {
        md5Update(&ctx, bytes, (size_t)length);
    }
    md5Final(&ctx, result.digest);
    return result;
}

ColorSyncProfileRef ColorSyncProfileCreate(CFDataRef data, CFErrorRef *error) {
    if (error != NULL)
        *error = NULL;
    if (data == NULL || CFGetTypeID(data) != CFDataGetTypeID())
        return NULL;
    CSICCProfile icc;
    if (!CSICCParse(data, &icc))
        return NULL;
    CSICCRelease(&icc);

    /* Validate the profile with LittleCMS 2 to reject malformed/truncated tags. */
    cmsContext ctx = CSCreateLCMSContext();
    if (ctx == NULL)
        return NULL;
    cmsHPROFILE h = cmsOpenProfileFromMemTHR(ctx, CFDataGetBytePtr(data),
                                             (cmsUInt32Number)CFDataGetLength(data));
    if (h == NULL) {
        cmsDeleteContext(ctx);
        return NULL;
    }
    bool valid = CSValidateLcmsProfile(h);
    cmsCloseProfile(h);
    cmsDeleteContext(ctx);
    if (!valid)
        return NULL;

    __ColorSyncProfile *prof = profileAlloc();
    if (prof == NULL)
        return NULL;
    prof->data = (CFDataRef)CFRetain(data);
    return (ColorSyncProfileRef)prof;
}

#include "ColorSyncBuiltins.inc"

static const CSBuiltinProfile *builtinForName(CFStringRef name) {
    const char *key = NULL;
    if (name == NULL)
        return NULL;
    if (CFEqual(name, kColorSyncSRGBProfile))
        key = "sRGB";
    else if (CFEqual(name, kColorSyncDisplayP3Profile))
        key = "DisplayP3";
    else if (CFEqual(name, kColorSyncGenericGrayProfile))
        key = "GenericGray";
    else if (CFEqual(name, kColorSyncGenericGrayGamma22Profile))
        key = "GenericGrayGamma22";
    else if (CFEqual(name, kColorSyncGenericCMYKProfile))
        key = "GenericCMYK";
    else if (CFEqual(name, kColorSyncGenericRGBProfile))
        key = "sRGB";
    if (key == NULL)
        return NULL;
    for (size_t i = 0; i < sizeof kCSBuiltinProfiles / sizeof kCSBuiltinProfiles[0]; i++)
        if (strcmp(kCSBuiltinProfiles[i].name, key) == 0)
            return &kCSBuiltinProfiles[i];
    return NULL;
}

ColorSyncProfileRef ColorSyncProfileCreateWithName(CFStringRef name) {
    const CSBuiltinProfile *builtin = builtinForName(name);
    if (builtin == NULL)
        return NULL;
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, builtin->data, (CFIndex)builtin->len);
    if (data == NULL)
        return NULL;
    ColorSyncProfileRef prof = ColorSyncProfileCreate(data, NULL);
    CFRelease(data);
    return prof;
}

CFDataRef ColorSyncProfileCopyData(ColorSyncProfileRef prof, CFErrorRef *error) {
    if (error != NULL)
        *error = NULL;
    if (prof == NULL)
        return NULL;
    return (CFDataRef)CFRetain(((const __ColorSyncProfile *)prof)->data);
}

CFDataRef CSProfileGetData(ColorSyncProfileRef prof) {
    return prof != NULL ? ((const __ColorSyncProfile *)prof)->data : NULL;
}

CFDataRef ColorSyncProfileCopyHeader(ColorSyncProfileRef prof) {
    if (prof == NULL)
        return NULL;
    CFDataRef data = ((const __ColorSyncProfile *)prof)->data;
    CFIndex length = CFDataGetLength(data);
    if (length < 128)
        return NULL;
    /* macOS ColorSyncProfileCopyHeader returns the 128-byte ICCHeader in host
     * byte order (big-endian ICC header fields swapped to native endian). */
    const uint8_t *src = CFDataGetBytePtr(data);
    uint8_t hostHdr[128];
    memcpy(hostHdr, src, 128);
    static const size_t kU32Offsets[] = {
        0, 4, 8, 12, 16, 20, 36, 40, 44, 48, 52, 56, 60, 64, 68, 72, 76, 80
    };
    for (size_t i = 0; i < sizeof(kU32Offsets) / sizeof(kU32Offsets[0]); i++) {
        size_t off = kU32Offsets[i];
        uint32_t v = ((uint32_t)src[off] << 24) | ((uint32_t)src[off + 1] << 16) |
                     ((uint32_t)src[off + 2] << 8) | (uint32_t)src[off + 3];
        memcpy(hostHdr + off, &v, sizeof(v));
    }
    for (size_t off = 24; off < 36; off += 2) {
        uint16_t v = (uint16_t)(((uint16_t)src[off] << 8) | (uint16_t)src[off + 1]);
        memcpy(hostHdr + off, &v, sizeof(v));
    }
    return CFDataCreate(kCFAllocatorDefault, hostHdr, 128);
}

static CFStringRef copyStringFromTagPayload(const uint8_t *p, uint32_t size) {
    if (size < 12)
        return NULL;
    uint32_t type = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
    if (type == CSSIG('d', 'e', 's', 'c')) {
        uint32_t length = (uint32_t)p[8] << 24 | (uint32_t)p[9] << 16 | (uint32_t)p[10] << 8 | (uint32_t)p[11];
        if (length > size - 12)
            length = size - 12;
        while (length > 0 && p[12 + length - 1] == 0)
            length--;
        return CFStringCreateWithBytes(kCFAllocatorDefault, p + 12, (CFIndex)length, kCFStringEncodingMacRoman, false);
    }
    if (type == CSSIG('t', 'e', 'x', 't')) {
        uint32_t length = size - 8;
        while (length > 0 && p[8 + length - 1] == 0)
            length--;
        return CFStringCreateWithBytes(kCFAllocatorDefault, p + 8, (CFIndex)length, kCFStringEncodingMacRoman, false);
    }
    if (type == CSSIG('m', 'l', 'u', 'c')) {
        uint32_t count = (uint32_t)p[8] << 24 | (uint32_t)p[9] << 16 | (uint32_t)p[10] << 8 | (uint32_t)p[11];
        uint32_t recordSize = (uint32_t)p[12] << 24 | (uint32_t)p[13] << 16 | (uint32_t)p[14] << 8 | (uint32_t)p[15];
        if (count == 0 || recordSize < 12 || 16 + (size_t)count * recordSize > size)
            return NULL;
        uint32_t bestOffset = 0, bestLength = 0;
        bool found = false;
        for (uint32_t i = 0; i < count; i++) {
            const uint8_t *rec = p + 16 + i * recordSize;
            uint16_t language = (uint16_t)((uint16_t)rec[0] << 8 | rec[1]);
            uint16_t country = (uint16_t)((uint16_t)rec[2] << 8 | rec[3]);
            uint32_t length = (uint32_t)rec[4] << 24 | (uint32_t)rec[5] << 16 | (uint32_t)rec[6] << 8 | (uint32_t)rec[7];
            uint32_t offset = (uint32_t)rec[8] << 24 | (uint32_t)rec[9] << 16 | (uint32_t)rec[10] << 8 | (uint32_t)rec[11];
            if (!found || (language == 0x656e && country == 0x5553)) {
                bestOffset = offset;
                bestLength = length;
                found = true;
                if (language == 0x656e && country == 0x5553)
                    break;
            }
        }
        if (!found || (size_t)bestOffset + bestLength > size)
            return NULL;
        return CFStringCreateWithBytes(kCFAllocatorDefault, p + bestOffset, (CFIndex)bestLength,
                                       kCFStringEncodingUTF16BE, false);
    }
    return NULL;
}

CFStringRef ColorSyncProfileCopyDescriptionString(ColorSyncProfileRef prof) {
    if (prof == NULL)
        return NULL;
    CSICCProfile icc;
    if (!CSICCParse(((const __ColorSyncProfile *)prof)->data, &icc))
        return NULL;
    CFStringRef result = NULL;
    const uint32_t candidates[] = {CS_TAG_DESC, CSSIG('d', 'm', 'd', 'd'), CSSIG('d', 'm', 'n', 'd')};
    for (size_t i = 0; i < sizeof candidates / sizeof candidates[0] && result == NULL; i++) {
        const CSTag *tag = CSICCFindTag(&icc, candidates[i]);
        if (tag != NULL)
            result = copyStringFromTagPayload(icc.bytes + tag->offset, tag->size);
    }
    CSICCRelease(&icc);
    return result;
}

CFArrayRef ColorSyncProfileCopyTagSignatures(ColorSyncProfileRef prof) {
    if (prof == NULL)
        return CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    CSICCProfile icc;
    if (!CSICCParse(((const __ColorSyncProfile *)prof)->data, &icc))
        return NULL;
    CFMutableArrayRef array = CFArrayCreateMutable(kCFAllocatorDefault, icc.tagCount, &kCFTypeArrayCallBacks);
    for (int i = 0; i < icc.tagCount && array != NULL; i++) {
        uint8_t chars[4] = {
            (uint8_t)(icc.tags[i].signature >> 24), (uint8_t)(icc.tags[i].signature >> 16),
            (uint8_t)(icc.tags[i].signature >> 8), (uint8_t)(icc.tags[i].signature),
        };
        CFStringRef s = CFStringCreateWithBytes(kCFAllocatorDefault, chars, 4, kCFStringEncodingASCII, false);
        if (s != NULL) {
            CFArrayAppendValue(array, s);
            CFRelease(s);
        }
    }
    CSICCRelease(&icc);
    return array;
}

static uint32_t tagSignatureFromString(CFStringRef signature) {
    char buffer[8] = {0};
    if (signature == NULL || !CFStringGetCString(signature, buffer, sizeof buffer, kCFStringEncodingASCII))
        return 0;
    if (strlen(buffer) < 4)
        return 0;
    return CSSIG(buffer[0], buffer[1], buffer[2], buffer[3]);
}

bool ColorSyncProfileContainsTag(ColorSyncProfileRef prof, CFStringRef signature) {
    if (prof == NULL)
        return false;
    uint32_t sig = tagSignatureFromString(signature);
    if (sig == 0)
        return false;
    CSICCProfile icc;
    if (!CSICCParse(((const __ColorSyncProfile *)prof)->data, &icc))
        return false;
    bool found = CSICCFindTag(&icc, sig) != NULL;
    CSICCRelease(&icc);
    return found;
}

CFDataRef ColorSyncProfileCopyTag(ColorSyncProfileRef prof, CFStringRef signature) {
    if (prof == NULL)
        return NULL;
    uint32_t sig = tagSignatureFromString(signature);
    if (sig == 0)
        return NULL;
    CSICCProfile icc;
    if (!CSICCParse(((const __ColorSyncProfile *)prof)->data, &icc))
        return NULL;
    CFDataRef result = NULL;
    const CSTag *tag = CSICCFindTag(&icc, sig);
    if (tag != NULL)
        result = CFDataCreate(kCFAllocatorDefault, icc.bytes + tag->offset, (CFIndex)tag->size);
    CSICCRelease(&icc);
    return result;
}

bool ColorSyncProfileIsMatrixBased(ColorSyncProfileRef prof) {
    if (prof == NULL)
        return false;
    CSICCProfile icc;
    if (!CSICCParse(((const __ColorSyncProfile *)prof)->data, &icc))
        return false;
    bool matrix = (icc.dataSpace == CS_SPACE_RGB &&
                   CSICCFindTag(&icc, CS_TAG_RXYZ) && CSICCFindTag(&icc, CS_TAG_GXYZ) && CSICCFindTag(&icc, CS_TAG_BXYZ)) ||
                  (icc.dataSpace == CS_SPACE_GRAY && CSICCFindTag(&icc, CS_TAG_KTRC));
    CSICCRelease(&icc);
    return matrix;
}

bool ColorSyncProfileVerify(ColorSyncProfileRef prof, CFErrorRef *errors, CFErrorRef *warnings) {
    if (errors != NULL)
        *errors = NULL;
    if (warnings != NULL)
        *warnings = NULL;
    if (prof == NULL)
        return false;
    CSICCProfile icc;
    if (!CSICCParse(((const __ColorSyncProfile *)prof)->data, &icc))
        return false;
    bool ok = CSICCComponentCount(icc.dataSpace) != 0;
    CSICCRelease(&icc);
    if (!ok)
        return false;

    cmsContext ctx = CSCreateLCMSContext();
    if (ctx == NULL)
        return false;
    cmsHPROFILE h = CSProfileOpenLCMS(ctx, prof);
    if (h == NULL) {
        cmsDeleteContext(ctx);
        return false;
    }
    bool valid = (cmsGetColorSpace(h) != 0) &&
                 (cmsIsMatrixShaper(h) || cmsIsCLUT(h, INTENT_PERCEPTUAL, LCMS_USED_AS_INPUT) ||
                  cmsIsCLUT(h, INTENT_RELATIVE_COLORIMETRIC, LCMS_USED_AS_INPUT) ||
                  cmsIsCLUT(h, INTENT_PERCEPTUAL, LCMS_USED_AS_OUTPUT) ||
                  cmsGetDeviceClass(h) == cmsSigLinkClass ||
                  cmsGetDeviceClass(h) == cmsSigAbstractClass);
    cmsCloseProfile(h);
    cmsDeleteContext(ctx);
    return valid;
}

ColorSyncProfileRef ColorSyncProfileCreateFromEDIDPrimaries(
    double redX, double redY,
    double greenX, double greenY,
    double blueX, double blueY,
    double whiteX, double whiteY,
    double gamma,
    CFStringRef description) {
    if (redY <= 0.0 || greenY <= 0.0 || blueY <= 0.0 || whiteY <= 0.0)
        return NULL;
    cmsContext ctx = CSCreateLCMSContext();
    if (ctx == NULL)
        return NULL;

    cmsCIExyY whitePoint = { whiteX, whiteY, 1.0 };
    cmsCIExyYTRIPLE primaries = {
        { redX,   redY,   1.0 },
        { greenX, greenY, 1.0 },
        { blueX,  blueY,  1.0 }
    };

    cmsToneCurve *curve = NULL;
    if (gamma <= 0.0) {
        /* sRGB parametric transfer curve (ICC parametricCurveType function 3) */
        const cmsFloat64Number srgbParams[5] = { 2.4, 1.0 / 1.055, 0.055 / 1.055, 1.0 / 12.92, 0.04045 };
        curve = cmsBuildParametricToneCurve(ctx, 4, srgbParams);
    } else {
        curve = cmsBuildGamma(ctx, gamma);
    }
    if (curve == NULL) {
        cmsDeleteContext(ctx);
        return NULL;
    }

    cmsToneCurve *trc[3] = { curve, curve, curve };
    cmsHPROFILE hProf = cmsCreateRGBProfileTHR(ctx, &whitePoint, &primaries, trc);
    cmsFreeToneCurve(curve);
    if (hProf == NULL) {
        cmsDeleteContext(ctx);
        return NULL;
    }

    cmsSetProfileVersion(hProf, 4.3);
    cmsSetDeviceClass(hProf, cmsSigDisplayClass);

    char descBuf[128] = "EdenOS EDID Display Profile";
    if (description != NULL) {
        if (!CFStringGetCString(description, descBuf, sizeof descBuf, kCFStringEncodingASCII))
            snprintf(descBuf, sizeof descBuf, "EdenOS EDID Display Profile");
    }
    cmsMLU *descMLU = cmsMLUalloc(ctx, 1);
    if (descMLU != NULL) {
        cmsMLUsetASCII(descMLU, "en", "US", descBuf);
        cmsWriteTag(hProf, cmsSigProfileDescriptionTag, descMLU);
        cmsMLUfree(descMLU);
    }
    cmsMLU *cprtMLU = cmsMLUalloc(ctx, 1);
    if (cprtMLU != NULL) {
        cmsMLUsetASCII(cprtMLU, "en", "US", "EdenOS ColorSync");
        cmsWriteTag(hProf, cmsSigCopyrightTag, cprtMLU);
        cmsMLUfree(cprtMLU);
    }
    cmsMD5computeID(hProf);

    cmsUInt32Number bytesNeeded = 0;
    ColorSyncProfileRef result = NULL;
    if (cmsSaveProfileToMem(hProf, NULL, &bytesNeeded) && bytesNeeded >= 128) {
        uint8_t *buf = (uint8_t *)malloc(bytesNeeded);
        if (buf != NULL) {
            if (cmsSaveProfileToMem(hProf, buf, &bytesNeeded)) {
                CFDataRef data = CFDataCreate(kCFAllocatorDefault, buf, (CFIndex)bytesNeeded);
                if (data != NULL) {
                    result = ColorSyncProfileCreate(data, NULL);
                    CFRelease(data);
                }
            }
            free(buf);
        }
    }

    cmsCloseProfile(hProf);
    cmsDeleteContext(ctx);
    return result;
}

ColorSyncProfileRef ColorSyncProfileCreateWithDisplayID(uint32_t displayID) {
    (void)displayID;
    /* Default display profile for virtual/uncalibrated displays: Display P3
       with sRGB fallback if unavailable. */
    ColorSyncProfileRef prof = ColorSyncProfileCreateWithName(kColorSyncDisplayP3Profile);
    if (prof == NULL)
        prof = ColorSyncProfileCreateWithName(kColorSyncSRGBProfile);
    return prof;
}
