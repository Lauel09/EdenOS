/* SPDX-License-Identifier: MPL-2.0 */
/* ColorSyncTransform: LittleCMS 2-backed ICC color conversion pipeline and
   GPU compositor export (3x3 linear matrix + 33^3 RGBA16F 3D LUT). */
#include "ColorSyncInternal.h"
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define CS_MAX_TRANSFORM_CACHE 4
#define CS_GPU_LUT_CACHE_SIZE  32

typedef struct {
    cmsUInt32Number srcFmt;
    cmsUInt32Number dstFmt;
    cmsUInt32Number flags;
    cmsHTRANSFORM hTransform;
} CSCachedTransform;

typedef struct {
    CFRuntimeBase base;
    CFArrayRef profileSequence;
    cmsContext ctx;
    cmsHPROFILE *lcmsProfiles;
    ColorSyncProfileRef *csProfiles;
    cmsUInt32Number *intents;
    cmsBool *bpcFlags;
    size_t profileCount;      /* number of entries in lcmsProfiles */
    size_t seqCount;          /* number of profiles in original sequence */
    uint32_t srcSpace;        /* ICC colorSpace sig of input */
    uint32_t dstSpace;        /* ICC colorSpace sig of output */
    cmsUInt32Number baseIntent;
    cmsUInt32Number baseFlags;
    bool extendedRange;
    bool bpc;
    ColorSyncMD5 srcMD5;
    ColorSyncMD5 dstMD5;
    pthread_mutex_t lock;
    CSCachedTransform cache[CS_MAX_TRANSFORM_CACHE];
    size_t cacheNext;
} __ColorSyncTransform;

static CFTypeID sTransformTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t sTransformOnce = PTHREAD_ONCE_INIT;

static void transformFinalize(CFTypeRef cf) {
    __ColorSyncTransform *t = (__ColorSyncTransform *)cf;
    for (size_t i = 0; i < CS_MAX_TRANSFORM_CACHE; i++) {
        if (t->cache[i].hTransform != NULL) {
            cmsDeleteTransform(t->cache[i].hTransform);
            t->cache[i].hTransform = NULL;
        }
    }
    if (t->lcmsProfiles != NULL) {
        for (size_t i = 0; i < t->profileCount; i++) {
            if (t->lcmsProfiles[i] != NULL)
                cmsCloseProfile(t->lcmsProfiles[i]);
        }
        free(t->lcmsProfiles);
        t->lcmsProfiles = NULL;
    }
    if (t->csProfiles != NULL) {
        for (size_t i = 0; i < t->seqCount; i++) {
            if (t->csProfiles[i] != NULL)
                CFRelease(t->csProfiles[i]);
        }
        free(t->csProfiles);
        t->csProfiles = NULL;
    }
    free(t->intents);
    free(t->bpcFlags);
    if (t->ctx != NULL) {
        cmsDeleteContext(t->ctx);
        t->ctx = NULL;
    }
    if (t->profileSequence != NULL) {
        CFRelease(t->profileSequence);
        t->profileSequence = NULL;
    }
    pthread_mutex_destroy(&t->lock);
}

static CFStringRef transformCopyDebugDesc(CFTypeRef cf) {
    return CFStringCreateWithFormat(NULL, NULL, CFSTR("<ColorSyncTransform %p>"), cf);
}

static void transformRegister(void) {
    static const CFRuntimeClass klass = {
        .version = 0,
        .className = "ColorSyncTransform",
        .init = NULL,
        .copy = NULL,
        .finalize = transformFinalize,
        .equal = NULL,
        .hash = NULL,
        .copyFormattingDesc = NULL,
        .copyDebugDesc = transformCopyDebugDesc,
    };
    sTransformTypeID = _CFRuntimeRegisterClass(&klass);
}

CFTypeID ColorSyncTransformGetTypeID(void) {
    pthread_once(&sTransformOnce, transformRegister);
    return sTransformTypeID;
}

static cmsUInt32Number intentFromString(CFStringRef intent, cmsHPROFILE hProfile) {
    if (intent == NULL)
        return INTENT_PERCEPTUAL;
    if (CFEqual(intent, kColorSyncRenderingIntentRelative))
        return INTENT_RELATIVE_COLORIMETRIC;
    if (CFEqual(intent, kColorSyncRenderingIntentSaturation))
        return INTENT_SATURATION;
    if (CFEqual(intent, kColorSyncRenderingIntentAbsolute))
        return INTENT_ABSOLUTE_COLORIMETRIC;
    if (CFEqual(intent, kColorSyncRenderingIntentPerceptual))
        return INTENT_PERCEPTUAL;
    if (CFEqual(intent, kColorSyncRenderingIntentUseProfileHeader) && hProfile != NULL) {
        cmsUInt32Number hIntent = cmsGetHeaderRenderingIntent(hProfile);
        return hIntent <= 3 ? hIntent : INTENT_PERCEPTUAL;
    }
    return INTENT_PERCEPTUAL;
}

static bool dictBoolValue(CFDictionaryRef dict, CFTypeRef key, bool *outVal) {
    if (dict == NULL || key == NULL)
        return false;
    CFTypeRef val = CFDictionaryGetValue(dict, key);
    if (val == NULL)
        return false;
    if (CFGetTypeID(val) == CFBooleanGetTypeID()) {
        *outVal = CFBooleanGetValue((CFBooleanRef)val);
        return true;
    }
    return false;
}

static void parseTransformOptions(CFDictionaryRef options, bool *bpc, bool *extended, cmsUInt32Number *qualityFlags) {
    if (options == NULL || CFGetTypeID(options) != CFDictionaryGetTypeID())
        return;
    bool flag = false;
    if (dictBoolValue(options, kColorSyncBlackPointCompensation, &flag))
        *bpc = flag;
    if (dictBoolValue(options, kColorSyncExtendedRange, &flag))
        *extended = flag;
    if (dictBoolValue(options, kColorSyncConvertUseExtendedRange, &flag))
        *extended = flag;
    CFTypeRef q = CFDictionaryGetValue(options, kColorSyncConvertQuality);
    if (q != NULL && CFGetTypeID(q) == CFStringGetTypeID()) {
        if (CFEqual(q, kColorSyncBestQuality))
            *qualityFlags = cmsFLAGS_HIGHRESPRECALC;
        else if (CFEqual(q, kColorSyncDraftQuality))
            *qualityFlags = cmsFLAGS_LOWRESPRECALC;
        else
            *qualityFlags = 0;
    }
}

static cmsHPROFILE createPCSProfile(cmsContext ctx, uint32_t pcsSig) {
    if (pcsSig == CS_SPACE_XYZ)
        return cmsCreateXYZProfileTHR(ctx);
    return cmsCreateLab4ProfileTHR(ctx, NULL);
}

ColorSyncTransformRef ColorSyncTransformCreate(CFArrayRef profileSequence, CFDictionaryRef options) {
    if (profileSequence == NULL || CFGetTypeID(profileSequence) != CFArrayGetTypeID())
        return NULL;
    CFIndex count = CFArrayGetCount(profileSequence);
    if (count < 1 || count > 16)
        return NULL;

    CFTypeID type = ColorSyncTransformGetTypeID();
    if (type == _kCFRuntimeNotATypeID)
        return NULL;

    __ColorSyncTransform *t = (__ColorSyncTransform *)_CFRuntimeCreateInstance(
        kCFAllocatorDefault, type,
        sizeof(__ColorSyncTransform) - sizeof(CFRuntimeBase), NULL);
    if (t == NULL)
        return NULL;

    memset((uint8_t *)t + sizeof(CFRuntimeBase), 0, sizeof(__ColorSyncTransform) - sizeof(CFRuntimeBase));
    pthread_mutex_init(&t->lock, NULL);
    t->profileSequence = (CFArrayRef)CFRetain(profileSequence);
    t->ctx = CSCreateLCMSContext();
    if (t->ctx == NULL)
        goto fail;

    cmsUInt32Number qualityFlags = 0;
    parseTransformOptions(options, &t->bpc, &t->extendedRange, &qualityFlags);
    t->baseFlags = qualityFlags;
    if (t->bpc)
        t->baseFlags |= cmsFLAGS_BLACKPOINTCOMPENSATION;
    if (t->extendedRange)
        t->baseFlags |= cmsFLAGS_NOOPTIMIZE;

    t->seqCount = (size_t)count;
    size_t maxProfiles = (count == 1) ? 2 : (size_t)count;
    t->lcmsProfiles = (cmsHPROFILE *)calloc(maxProfiles, sizeof(cmsHPROFILE));
    t->csProfiles = (ColorSyncProfileRef *)calloc(t->seqCount, sizeof(ColorSyncProfileRef));
    t->intents = (cmsUInt32Number *)calloc(maxProfiles, sizeof(cmsUInt32Number));
    t->bpcFlags = (cmsBool *)calloc(maxProfiles, sizeof(cmsBool));
    if (!t->lcmsProfiles || !t->csProfiles || !t->intents || !t->bpcFlags)
        goto fail;

    if (count == 1) {
        CFDictionaryRef entry = (CFDictionaryRef)CFArrayGetValueAtIndex(profileSequence, 0);
        if (entry == NULL || CFGetTypeID(entry) != CFDictionaryGetTypeID())
            goto fail;
        ColorSyncProfileRef prof = (ColorSyncProfileRef)CFDictionaryGetValue(entry, kColorSyncProfile);
        if (prof == NULL)
            goto fail;
        CFStringRef intentStr = (CFStringRef)CFDictionaryGetValue(entry, kColorSyncRenderingIntent);
        CFStringRef tag = (CFStringRef)CFDictionaryGetValue(entry, kColorSyncTransformTag);

        cmsHPROFILE hProf = CSProfileOpenLCMS(t->ctx, prof);
        if (hProf == NULL)
            goto fail;

        cmsUInt32Number intent = intentFromString(intentStr, hProf);
        uint32_t dataSpace = (uint32_t)cmsGetColorSpace(hProf);
        uint32_t pcsSpace = (uint32_t)cmsGetPCS(hProf);
        cmsHPROFILE hPCS = createPCSProfile(t->ctx, pcsSpace);
        if (hPCS == NULL) {
            cmsCloseProfile(hProf);
            goto fail;
        }

        t->csProfiles[0] = (ColorSyncProfileRef)CFRetain(prof);
        t->srcMD5 = ColorSyncProfileGetMD5(prof);
        t->dstMD5 = t->srcMD5;
        t->baseIntent = intent;

        bool isPCSToDevice = (tag != NULL && CFEqual(tag, kColorSyncTransformPCSToDevice));
        if (isPCSToDevice) {
            t->lcmsProfiles[0] = hPCS;
            t->lcmsProfiles[1] = hProf;
            t->srcSpace = pcsSpace;
            t->dstSpace = dataSpace;
        } else {
            t->lcmsProfiles[0] = hProf;
            t->lcmsProfiles[1] = hPCS;
            t->srcSpace = dataSpace;
            t->dstSpace = pcsSpace;
        }
        t->profileCount = 2;
        t->intents[0] = intent;
        t->intents[1] = intent;
        t->bpcFlags[0] = t->bpc ? TRUE : FALSE;
        t->bpcFlags[1] = t->bpc ? TRUE : FALSE;
    } else {
        for (CFIndex i = 0; i < count; i++) {
            CFDictionaryRef entry = (CFDictionaryRef)CFArrayGetValueAtIndex(profileSequence, i);
            if (entry == NULL || CFGetTypeID(entry) != CFDictionaryGetTypeID())
                goto fail;
            ColorSyncProfileRef prof = (ColorSyncProfileRef)CFDictionaryGetValue(entry, kColorSyncProfile);
            if (prof == NULL)
                goto fail;
            CFStringRef intentStr = (CFStringRef)CFDictionaryGetValue(entry, kColorSyncRenderingIntent);
            cmsHPROFILE hProf = CSProfileOpenLCMS(t->ctx, prof);
            if (hProf == NULL)
                goto fail;
            t->lcmsProfiles[i] = hProf;
            t->csProfiles[i] = (ColorSyncProfileRef)CFRetain(prof);
            t->intents[i] = intentFromString(intentStr, hProf);
            t->bpcFlags[i] = t->bpc ? TRUE : FALSE;
            if (i == 0) {
                t->srcSpace = (uint32_t)cmsGetColorSpace(hProf);
                t->srcMD5 = ColorSyncProfileGetMD5(prof);
                t->baseIntent = t->intents[i];
            }
            if (i == count - 1) {
                t->dstSpace = (uint32_t)cmsGetColorSpace(hProf);
                t->dstMD5 = ColorSyncProfileGetMD5(prof);
            }
        }
        t->profileCount = (size_t)count;
    }

    /* Validate that lcms2 can build a transform for this profile sequence. */
    cmsUInt32Number testSrcFmt = 0, testDstFmt = 0;
    cmsUInt32Number srcCh = (cmsUInt32Number)CSICCComponentCount(t->srcSpace);
    cmsUInt32Number dstCh = (cmsUInt32Number)CSICCComponentCount(t->dstSpace);
    if (srcCh == 0 || dstCh == 0)
        goto fail;

    cmsUInt32Number srcPT = _cmsLCMScolorSpace((cmsColorSpaceSignature)t->srcSpace);
    cmsUInt32Number dstPT = _cmsLCMScolorSpace((cmsColorSpaceSignature)t->dstSpace);
    testSrcFmt = FLOAT_SH(1) | COLORSPACE_SH(srcPT) | CHANNELS_SH(srcCh) | BYTES_SH(4);
    testDstFmt = FLOAT_SH(1) | COLORSPACE_SH(dstPT) | CHANNELS_SH(dstCh) | BYTES_SH(4);

    cmsHTRANSFORM probe = cmsCreateMultiprofileTransformTHR(
        t->ctx, t->lcmsProfiles, (cmsUInt32Number)t->profileCount,
        testSrcFmt, testDstFmt, t->baseIntent, t->baseFlags);
    if (probe == NULL)
        goto fail;

    t->cache[0].srcFmt = testSrcFmt;
    t->cache[0].dstFmt = testDstFmt;
    t->cache[0].flags = t->baseFlags;
    t->cache[0].hTransform = probe;
    t->cacheNext = 1 % CS_MAX_TRANSFORM_CACHE;

    return (ColorSyncTransformRef)t;

fail:
    CFRelease(t);
    return NULL;
}

static cmsHTRANSFORM getOrCreateTransform(__ColorSyncTransform *t,
                                          cmsUInt32Number srcFmt,
                                          cmsUInt32Number dstFmt,
                                          cmsUInt32Number flags) {
    pthread_mutex_lock(&t->lock);
    for (size_t i = 0; i < CS_MAX_TRANSFORM_CACHE; i++) {
        if (t->cache[i].hTransform != NULL &&
            t->cache[i].srcFmt == srcFmt &&
            t->cache[i].dstFmt == dstFmt &&
            t->cache[i].flags == flags) {
            cmsHTRANSFORM h = t->cache[i].hTransform;
            pthread_mutex_unlock(&t->lock);
            return h;
        }
    }

    cmsHTRANSFORM h = cmsCreateMultiprofileTransformTHR(
        t->ctx, t->lcmsProfiles, (cmsUInt32Number)t->profileCount,
        srcFmt, dstFmt, t->baseIntent, flags);
    if (h != NULL) {
        size_t slot = t->cacheNext;
        if (t->cache[slot].hTransform != NULL)
            cmsDeleteTransform(t->cache[slot].hTransform);
        t->cache[slot].srcFmt = srcFmt;
        t->cache[slot].dstFmt = dstFmt;
        t->cache[slot].flags = flags;
        t->cache[slot].hTransform = h;
        t->cacheNext = (slot + 1) % CS_MAX_TRANSFORM_CACHE;
    }
    pthread_mutex_unlock(&t->lock);
    return h;
}

/* ---- Pixel layout & format helpers ---- */

typedef struct {
    int colorChannels;
    int totalChannels;
    int alphaPos;      /* -1 if none, 0 if first, colorChannels if last */
    bool hasAlpha;     /* true if real alpha (not Skip/None) */
    bool premul;       /* true if premultiplied */
    bool swapRGB;      /* true for ByteOrder32Little on 8-bit 4-ch or BGRA */
    bool bigEndian;    /* true for 16Big / 32Big */
    size_t pixelBytes;
} CSFormatInfo;

static bool describeFormat(uint32_t spaceSig, ColorSyncDataDepth depth, ColorSyncDataLayout layout, CSFormatInfo *out) {
    memset(out, 0, sizeof(*out));
    int ch = (int)CSICCComponentCount(spaceSig);
    if (ch <= 0 || ch > 4)
        return false;
    out->colorChannels = ch;
    out->alphaPos = -1;

    uint32_t alphaInfo = layout & kColorSyncAlphaInfoMask;
    uint32_t byteOrder = layout & kColorSyncByteOrderMask;

    switch (alphaInfo) {
    case kColorSyncAlphaNone:
        out->totalChannels = ch;
        out->alphaPos = -1;
        out->hasAlpha = false;
        out->premul = false;
        break;
    case kColorSyncAlphaPremultipliedLast:
        out->totalChannels = ch + 1;
        out->alphaPos = ch;
        out->hasAlpha = true;
        out->premul = true;
        break;
    case kColorSyncAlphaLast:
        out->totalChannels = ch + 1;
        out->alphaPos = ch;
        out->hasAlpha = true;
        out->premul = false;
        break;
    case kColorSyncAlphaNoneSkipLast:
        out->totalChannels = ch + 1;
        out->alphaPos = ch;
        out->hasAlpha = false;
        out->premul = false;
        break;
    case kColorSyncAlphaPremultipliedFirst:
        out->totalChannels = ch + 1;
        out->alphaPos = 0;
        out->hasAlpha = true;
        out->premul = true;
        break;
    case kColorSyncAlphaFirst:
        out->totalChannels = ch + 1;
        out->alphaPos = 0;
        out->hasAlpha = true;
        out->premul = false;
        break;
    case kColorSyncAlphaNoneSkipFirst:
        out->totalChannels = ch + 1;
        out->alphaPos = 0;
        out->hasAlpha = false;
        out->premul = false;
        break;
    default:
        return false;
    }

    if (depth == kColorSync10BitInteger) {
        if (ch != 3)
            return false;
        out->pixelBytes = 4;
        out->bigEndian = (byteOrder == kColorSyncByteOrder32Big);
        return true;
    }

    size_t compBytes = 0;
    switch (depth) {
    case kColorSync8BitInteger:
        compBytes = 1;
        if (byteOrder == kColorSyncByteOrder32Little && out->totalChannels == 4)
            out->swapRGB = true;
        break;
    case kColorSync16BitInteger:
    case kColorSync16BitFloat:
        compBytes = 2;
        out->bigEndian = (byteOrder == kColorSyncByteOrder16Big);
        break;
    case kColorSync32BitInteger:
    case kColorSync32BitFloat:
        compBytes = 4;
        out->bigEndian = (byteOrder == kColorSyncByteOrder32Big);
        break;
    default:
        return false;
    }

    out->pixelBytes = (size_t)out->totalChannels * compBytes;
    return true;
}

static uint16_t readU16(const uint8_t *p, bool bigEndian) {
    if (bigEndian)
        return (uint16_t)((uint16_t)p[0] << 8 | (uint16_t)p[1]);
    uint16_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static void writeU16(uint8_t *p, uint16_t v, bool bigEndian) {
    if (bigEndian) {
        p[0] = (uint8_t)(v >> 8);
        p[1] = (uint8_t)v;
    } else {
        memcpy(p, &v, sizeof(v));
    }
}

static uint32_t readU32(const uint8_t *p, bool bigEndian) {
    if (bigEndian)
        return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static void writeU32(uint8_t *p, uint32_t v, bool bigEndian) {
    if (bigEndian) {
        p[0] = (uint8_t)(v >> 24);
        p[1] = (uint8_t)(v >> 16);
        p[2] = (uint8_t)(v >> 8);
        p[3] = (uint8_t)v;
    } else {
        memcpy(p, &v, sizeof(v));
    }
}

static float clamp01f(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

/* Unpack a single pixel into linear-index color channels (in lcms2 float range) + alpha (0..1). */
static void unpackPixel(const uint8_t *sp, uint32_t spaceSig, ColorSyncDataDepth depth,
                        const CSFormatInfo *fi, float *outColor, float *outAlpha) {
    float alpha = 1.0f;
    int ch = fi->colorChannels;

    if (depth == kColorSync10BitInteger) {
        uint32_t w = readU32(sp, fi->bigEndian);
        if (fi->alphaPos == 0) {
            /* ARGB2101010 (A in 30..31, R in 20..29, G in 10..19, B in 0..9) */
            alpha = (float)((w >> 30) & 0x3u) / 3.0f;
            outColor[0] = (float)((w >> 20) & 0x3FFu) / 1023.0f;
            outColor[1] = (float)((w >> 10) & 0x3FFu) / 1023.0f;
            outColor[2] = (float)(w & 0x3FFu) / 1023.0f;
        } else {
            /* RGB10A2 (R in 0..9, G in 10..19, B in 20..29, A in 30..31) */
            outColor[0] = (float)(w & 0x3FFu) / 1023.0f;
            outColor[1] = (float)((w >> 10) & 0x3FFu) / 1023.0f;
            outColor[2] = (float)((w >> 20) & 0x3FFu) / 1023.0f;
            alpha = (float)((w >> 30) & 0x3u) / 3.0f;
        }
    } else {
        float raw[5] = {0, 0, 0, 0, 0};
        for (int i = 0; i < fi->totalChannels; i++) {
            switch (depth) {
            case kColorSync8BitInteger:
                raw[i] = (float)sp[i] / 255.0f;
                break;
            case kColorSync16BitInteger:
                raw[i] = (float)readU16(sp + i * 2, fi->bigEndian) / 65535.0f;
                break;
            case kColorSync16BitFloat:
                raw[i] = CSHalfToFloat(readU16(sp + i * 2, fi->bigEndian));
                break;
            case kColorSync32BitInteger: {
                uint32_t u = readU32(sp + i * 4, fi->bigEndian);
                raw[i] = (float)(int32_t)u / 2147483648.0f;
                break;
            }
            case kColorSync32BitFloat: {
                uint32_t u = readU32(sp + i * 4, fi->bigEndian);
                float f;
                memcpy(&f, &u, sizeof(f));
                raw[i] = f;
                break;
            }
            default:
                raw[i] = 0.0f;
                break;
            }
        }

        if (fi->swapRGB && fi->totalChannels == 4) {
            /* ByteOrder32Little reverses the 4 bytes of a 32-bit word:
               alphaPos == 0 (ARGB -> BGRA in memory): [B, G, R, A]
               alphaPos == 3 (RGBA -> ABGR in memory): [A, B, G, R] */
            float rev[4] = {raw[3], raw[2], raw[1], raw[0]};
            memcpy(raw, rev, sizeof(rev));
        }

        if (fi->alphaPos == 0) {
            alpha = raw[0];
            for (int c = 0; c < ch; c++)
                outColor[c] = raw[c + 1];
        } else if (fi->alphaPos == ch) {
            for (int c = 0; c < ch; c++)
                outColor[c] = raw[c];
            alpha = raw[ch];
        } else {
            for (int c = 0; c < ch; c++)
                outColor[c] = raw[c];
        }
    }

    if (fi->premul && fi->hasAlpha && alpha > 1e-6f) {
        float invA = 1.0f / alpha;
        for (int c = 0; c < ch; c++)
            outColor[c] *= invA;
    }

    /* Scale to lcms2 float convention */
    if (spaceSig == CS_SPACE_CMYK) {
        for (int c = 0; c < ch; c++)
            outColor[c] *= 100.0f;
    } else if (spaceSig == CS_SPACE_LAB) {
        outColor[0] *= 100.0f;
        outColor[1] = outColor[1] * 255.0f - 128.0f;
        outColor[2] = outColor[2] * 255.0f - 128.0f;
    }

    *outAlpha = fi->hasAlpha ? alpha : 1.0f;
}

static void packPixel(uint8_t *dp, uint32_t spaceSig, ColorSyncDataDepth depth,
                      const CSFormatInfo *fi, const float *inColor, float alpha) {
    int ch = fi->colorChannels;
    float color[4] = {0, 0, 0, 0};

    for (int c = 0; c < ch; c++)
        color[c] = inColor[c];

    /* Unscale from lcms2 float convention */
    if (spaceSig == CS_SPACE_CMYK) {
        for (int c = 0; c < ch; c++)
            color[c] /= 100.0f;
    } else if (spaceSig == CS_SPACE_LAB) {
        color[0] /= 100.0f;
        color[1] = (color[1] + 128.0f) / 255.0f;
        color[2] = (color[2] + 128.0f) / 255.0f;
    }

    if (fi->premul && fi->hasAlpha) {
        for (int c = 0; c < ch; c++)
            color[c] *= alpha;
    }

    if (depth == kColorSync10BitInteger) {
        uint32_t r = (uint32_t)(clamp01f(color[0]) * 1023.0f + 0.5f);
        uint32_t g = (uint32_t)(clamp01f(color[1]) * 1023.0f + 0.5f);
        uint32_t b = (uint32_t)(clamp01f(color[2]) * 1023.0f + 0.5f);
        uint32_t a = (uint32_t)(clamp01f(fi->hasAlpha ? alpha : 1.0f) * 3.0f + 0.5f);
        uint32_t w;
        if (fi->alphaPos == 0)
            w = (a << 30) | (r << 20) | (g << 10) | b;
        else
            w = (a << 30) | (b << 20) | (g << 10) | r;
        writeU32(dp, w, fi->bigEndian);
        return;
    }

    float raw[5] = {0, 0, 0, 0, 0};
    if (fi->alphaPos == 0) {
        raw[0] = fi->hasAlpha ? alpha : 1.0f;
        for (int c = 0; c < ch; c++)
            raw[c + 1] = color[c];
    } else if (fi->alphaPos == ch) {
        for (int c = 0; c < ch; c++)
            raw[c] = color[c];
        raw[ch] = fi->hasAlpha ? alpha : 1.0f;
    } else {
        for (int c = 0; c < ch; c++)
            raw[c] = color[c];
    }

    if (fi->swapRGB && fi->totalChannels == 4) {
        float rev[4] = {raw[3], raw[2], raw[1], raw[0]};
        memcpy(raw, rev, sizeof(rev));
    }

    for (int i = 0; i < fi->totalChannels; i++) {
        switch (depth) {
        case kColorSync8BitInteger:
            dp[i] = (uint8_t)(clamp01f(raw[i]) * 255.0f + 0.5f);
            break;
        case kColorSync16BitInteger:
            writeU16(dp + i * 2, (uint16_t)(clamp01f(raw[i]) * 65535.0f + 0.5f), fi->bigEndian);
            break;
        case kColorSync16BitFloat:
            writeU16(dp + i * 2, CSFloatToHalf(raw[i]), fi->bigEndian);
            break;
        case kColorSync32BitInteger: {
            int32_t v = (int32_t)(raw[i] * 2147483648.0f);
            writeU32(dp + i * 4, (uint32_t)v, fi->bigEndian);
            break;
        }
        case kColorSync32BitFloat: {
            uint32_t u;
            memcpy(&u, &raw[i], sizeof(u));
            writeU32(dp + i * 4, u, fi->bigEndian);
            break;
        }
        default:
            break;
        }
    }
}

/* Try to map a non-premultiplied 8-bit/32-bit-float format directly to a native
   LittleCMS 2 format descriptor for fast single-pass scanline conversion. */
static bool tryDirectLCMSFormat(uint32_t spaceSig, ColorSyncDataDepth depth,
                                const CSFormatInfo *fi, cmsUInt32Number *outFmt) {
    if (fi->premul)
        return false;
    if (depth != kColorSync8BitInteger && depth != kColorSync32BitFloat)
        return false;
    if (depth == kColorSync32BitFloat && (fi->bigEndian || spaceSig == CS_SPACE_CMYK || spaceSig == CS_SPACE_LAB))
        return false;

    cmsUInt32Number pt = _cmsLCMScolorSpace((cmsColorSpaceSignature)spaceSig);
    if (pt == 0)
        return false;

    cmsUInt32Number extra = (fi->alphaPos >= 0) ? 1 : 0;
    cmsUInt32Number swapFirst = (fi->alphaPos == 0) ? 1 : 0;
    cmsUInt32Number doswap = 0;

    if (fi->swapRGB && fi->totalChannels == 4) {
        /* LittleCMS DOSWAP reverses all 4 bytes (RGBA -> ABGR).
           - alphaPos==0 (BGRA in memory: [B,G,R,A]): TYPE_BGRA_8 = DOSWAP | SWAPFIRST
           - alphaPos==3 (ABGR in memory: [A,B,G,R]): TYPE_ABGR_8 = DOSWAP */
        doswap = 1;
        swapFirst = (fi->alphaPos == 0) ? 1 : 0;
    }

    cmsUInt32Number isFloat = (depth == kColorSync32BitFloat) ? 1 : 0;
    cmsUInt32Number bytes = (depth == kColorSync32BitFloat) ? 4 : 1;

    *outFmt = FLOAT_SH(isFloat) | COLORSPACE_SH(pt) | CHANNELS_SH((cmsUInt32Number)fi->colorChannels) |
              EXTRA_SH(extra) | SWAPFIRST_SH(swapFirst) | DOSWAP_SH(doswap) | BYTES_SH(bytes);
    return true;
}

bool ColorSyncTransformConvert(ColorSyncTransformRef transform, size_t width, size_t height,
                               void *dst, ColorSyncDataDepth dstDepth, ColorSyncDataLayout dstLayout, size_t dstBytesPerRow,
                               const void *src, ColorSyncDataDepth srcDepth, ColorSyncDataLayout srcLayout, size_t srcBytesPerRow,
                               CFDictionaryRef options) {
    if (transform == NULL || dst == NULL || src == NULL || width == 0 || height == 0)
        return false;

    __ColorSyncTransform *t = (__ColorSyncTransform *)transform;
    CSFormatInfo srcFI, dstFI;
    if (!describeFormat(t->srcSpace, srcDepth, srcLayout, &srcFI))
        return false;
    if (!describeFormat(t->dstSpace, dstDepth, dstLayout, &dstFI))
        return false;

    if (srcBytesPerRow == 0)
        srcBytesPerRow = width * srcFI.pixelBytes;
    if (dstBytesPerRow == 0)
        dstBytesPerRow = width * dstFI.pixelBytes;

    bool bpc = t->bpc;
    bool extended = t->extendedRange;
    cmsUInt32Number qualityFlags = t->baseFlags & (cmsFLAGS_HIGHRESPRECALC | cmsFLAGS_LOWRESPRECALC);
    parseTransformOptions(options, &bpc, &extended, &qualityFlags);

    cmsUInt32Number flags = qualityFlags;
    if (bpc)
        flags |= cmsFLAGS_BLACKPOINTCOMPENSATION | cmsFLAGS_NOOPTIMIZE;
    if (t->srcSpace == CS_SPACE_CMYK || t->dstSpace == CS_SPACE_CMYK)
        flags |= cmsFLAGS_NOOPTIMIZE;
    if (extended || srcDepth == kColorSync16BitFloat || dstDepth == kColorSync16BitFloat ||
        srcDepth == kColorSync32BitFloat || dstDepth == kColorSync32BitFloat)
        flags |= cmsFLAGS_NOOPTIMIZE;

    /* Fast path: direct lcms2 scanline transform for non-premultiplied 8-bit/32-bit-float */
    cmsUInt32Number directSrcFmt = 0, directDstFmt = 0;
    if (tryDirectLCMSFormat(t->srcSpace, srcDepth, &srcFI, &directSrcFmt) &&
        tryDirectLCMSFormat(t->dstSpace, dstDepth, &dstFI, &directDstFmt) &&
        (!srcFI.hasAlpha || dstFI.hasAlpha || dstFI.alphaPos < 0)) {
        cmsUInt32Number directFlags = flags;
        if (srcFI.hasAlpha && dstFI.hasAlpha && srcDepth == dstDepth)
            directFlags |= cmsFLAGS_COPY_ALPHA;

        cmsHTRANSFORM h = getOrCreateTransform(t, directSrcFmt, directDstFmt, directFlags);
        if (h != NULL) {
            for (size_t y = 0; y < height; y++) {
                const uint8_t *srcRow = (const uint8_t *)src + y * srcBytesPerRow;
                uint8_t *dstRow = (uint8_t *)dst + y * dstBytesPerRow;
                cmsDoTransform(h, srcRow, dstRow, (cmsUInt32Number)width);

                /* If dst has an alpha/skip channel and COPY_ALPHA wasn't active, set opaque */
                if (dstFI.alphaPos >= 0 && !(directFlags & cmsFLAGS_COPY_ALPHA)) {
                    int dstAlphaMemPos = dstFI.alphaPos;
                    if (dstFI.swapRGB && dstFI.totalChannels == 4)
                        dstAlphaMemPos = (dstFI.alphaPos == 0) ? 3 : 0;
                    if (dstDepth == kColorSync8BitInteger) {
                        for (size_t x = 0; x < width; x++)
                            dstRow[x * dstFI.pixelBytes + (size_t)dstAlphaMemPos] = 255;
                    } else if (dstDepth == kColorSync32BitFloat) {
                        float one = 1.0f;
                        for (size_t x = 0; x < width; x++)
                            memcpy(dstRow + x * dstFI.pixelBytes + (size_t)dstAlphaMemPos * 4, &one, 4);
                    }
                }
            }
            return true;
        }
    }

    /* General path: float scanline staging through lcms2 */
    cmsUInt32Number srcPT = _cmsLCMScolorSpace((cmsColorSpaceSignature)t->srcSpace);
    cmsUInt32Number dstPT = _cmsLCMScolorSpace((cmsColorSpaceSignature)t->dstSpace);
    cmsUInt32Number srcFloatFmt = FLOAT_SH(1) | COLORSPACE_SH(srcPT) |
                                  CHANNELS_SH((cmsUInt32Number)srcFI.colorChannels) | BYTES_SH(4);
    cmsUInt32Number dstFloatFmt = FLOAT_SH(1) | COLORSPACE_SH(dstPT) |
                                  CHANNELS_SH((cmsUInt32Number)dstFI.colorChannels) | BYTES_SH(4);

    cmsHTRANSFORM h = getOrCreateTransform(t, srcFloatFmt, dstFloatFmt, flags);
    if (h == NULL)
        return false;

    float *srcBuf = (float *)malloc(width * (size_t)srcFI.colorChannels * sizeof(float));
    float *dstBuf = (float *)malloc(width * (size_t)dstFI.colorChannels * sizeof(float));
    float *alphaBuf = (float *)malloc(width * sizeof(float));
    if (!srcBuf || !dstBuf || !alphaBuf) {
        free(srcBuf);
        free(dstBuf);
        free(alphaBuf);
        return false;
    }

    for (size_t y = 0; y < height; y++) {
        const uint8_t *srcRow = (const uint8_t *)src + y * srcBytesPerRow;
        uint8_t *dstRow = (uint8_t *)dst + y * dstBytesPerRow;

        for (size_t x = 0; x < width; x++) {
            unpackPixel(srcRow + x * srcFI.pixelBytes, t->srcSpace, srcDepth, &srcFI,
                        srcBuf + x * (size_t)srcFI.colorChannels, &alphaBuf[x]);
        }

        cmsDoTransform(h, srcBuf, dstBuf, (cmsUInt32Number)width);

        for (size_t x = 0; x < width; x++) {
            packPixel(dstRow + x * dstFI.pixelBytes, t->dstSpace, dstDepth, &dstFI,
                      dstBuf + x * (size_t)dstFI.colorChannels, alphaBuf[x]);
        }
    }

    free(srcBuf);
    free(dstBuf);
    free(alphaBuf);
    return true;
}

CFArrayRef ColorSyncTransformGetProfileSequence(ColorSyncTransformRef transform) {
    if (transform == NULL)
        return NULL;
    CFArrayRef sequence = ((__ColorSyncTransform *)transform)->profileSequence;
    return sequence != NULL ? (CFArrayRef)CFRetain(sequence) : NULL;
}

CFTypeRef ColorSyncTransformCopyProperty(ColorSyncTransformRef transform, CFTypeRef key, CFDictionaryRef options) {
    (void)options;
    if (transform == NULL || key == NULL)
        return NULL;
    __ColorSyncTransform *t = (__ColorSyncTransform *)transform;
    if (CFEqual(key, kColorSyncTransformInfo)) {
        CFMutableDictionaryRef info = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (info == NULL)
            return NULL;
        CFDictionarySetValue(info, kColorSyncTransformCreator, CFSTR("Eden ColorSync (LittleCMS 2)"));
        char srcTag[5] = {
            (char)((t->srcSpace >> 24) & 0xFF),
            (char)((t->srcSpace >> 16) & 0xFF),
            (char)((t->srcSpace >> 8) & 0xFF),
            (char)(t->srcSpace & 0xFF),
            '\0'
        };
        CFStringRef srcStr = CFStringCreateWithCString(kCFAllocatorDefault, srcTag, kCFStringEncodingASCII);
        if (srcStr != NULL) {
            CFDictionarySetValue(info, kColorSyncTransformSrcSpace, srcStr);
            CFRelease(srcStr);
        }
        char dstTag[5] = {
            (char)((t->dstSpace >> 24) & 0xFF),
            (char)((t->dstSpace >> 16) & 0xFF),
            (char)((t->dstSpace >> 8) & 0xFF),
            (char)(t->dstSpace & 0xFF),
            '\0'
        };
        CFStringRef dstStr = CFStringCreateWithCString(kCFAllocatorDefault, dstTag, kCFStringEncodingASCII);
        if (dstStr != NULL) {
            CFDictionarySetValue(info, kColorSyncTransformDstSpace, dstStr);
            CFRelease(dstStr);
        }
        return info;
    }
    return NULL;
}

/* ---- GPU compositor export API ---- */

static ColorSyncEOTF classifyToneCurve(const cmsToneCurve *trc, float *outGamma) {
    *outGamma = 1.0f;
    if (trc == NULL)
        return kColorSyncEOTFUnknown;
    if (cmsIsToneCurveLinear(trc)) {
        *outGamma = 1.0f;
        return kColorSyncEOTFLinear;
    }

    /* Check if curve matches standard sRGB EOTF (IEC 61966-2-1) within 0.002 */
    bool matchesSRGB = true;
    static const float testPts[7] = {0.02f, 0.04045f, 0.1f, 0.25f, 0.5f, 0.75f, 0.9f};
    for (int i = 0; i < 7; i++) {
        float x = testPts[i];
        float expected = (x <= 0.04045f) ? (x / 12.92f) : powf((x + 0.055f) / 1.055f, 2.4f);
        float actual = cmsEvalToneCurveFloat(trc, x);
        if (fabsf(actual - expected) > 0.003f) {
            matchesSRGB = false;
            break;
        }
    }
    if (matchesSRGB) {
        *outGamma = 2.4f;
        return kColorSyncEOTFSRGB;
    }

    cmsFloat64Number g = cmsEstimateGamma(trc, 0.02);
    if (g > 0.0) {
        *outGamma = (float)g;
        return kColorSyncEOTFGamma;
    }
    return kColorSyncEOTFUnknown;
}

static bool invert3x3Double(const double m[3][3], double inv[3][3]) {
    double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
                 m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                 m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (fabs(det) < 1e-12)
        return false;
    double invDet = 1.0 / det;
    inv[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) * invDet;
    inv[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * invDet;
    inv[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * invDet;
    inv[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) * invDet;
    inv[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * invDet;
    inv[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * invDet;
    inv[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) * invDet;
    inv[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * invDet;
    inv[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * invDet;
    return true;
}

bool ColorSyncTransformGetLinearMatrix3x3(ColorSyncTransformRef transform,
                                          ColorSyncLinearMatrix3x3 *outMatrix) {
    if (transform == NULL || outMatrix == NULL)
        return false;
    __ColorSyncTransform *t = (__ColorSyncTransform *)transform;
    if (t->profileCount != 2 || t->srcSpace != CS_SPACE_RGB || t->dstSpace != CS_SPACE_RGB)
        return false;

    cmsHPROFILE srcP = t->lcmsProfiles[0];
    cmsHPROFILE dstP = t->lcmsProfiles[1];
    if (!cmsIsMatrixShaper(srcP) || !cmsIsMatrixShaper(dstP))
        return false;
    if (cmsIsCLUT(srcP, t->baseIntent, LCMS_USED_AS_INPUT) ||
        cmsIsCLUT(dstP, t->baseIntent, LCMS_USED_AS_OUTPUT))
        return false;

    const cmsCIEXYZ *sR = (const cmsCIEXYZ *)cmsReadTag(srcP, cmsSigRedColorantTag);
    const cmsCIEXYZ *sG = (const cmsCIEXYZ *)cmsReadTag(srcP, cmsSigGreenColorantTag);
    const cmsCIEXYZ *sB = (const cmsCIEXYZ *)cmsReadTag(srcP, cmsSigBlueColorantTag);
    const cmsCIEXYZ *dR = (const cmsCIEXYZ *)cmsReadTag(dstP, cmsSigRedColorantTag);
    const cmsCIEXYZ *dG = (const cmsCIEXYZ *)cmsReadTag(dstP, cmsSigGreenColorantTag);
    const cmsCIEXYZ *dB = (const cmsCIEXYZ *)cmsReadTag(dstP, cmsSigBlueColorantTag);
    if (!sR || !sG || !sB || !dR || !dG || !dB)
        return false;

    double mSrc[3][3] = {
        {sR->X, sG->X, sB->X},
        {sR->Y, sG->Y, sB->Y},
        {sR->Z, sG->Z, sB->Z}
    };
    double mDst[3][3] = {
        {dR->X, dG->X, dB->X},
        {dR->Y, dG->Y, dB->Y},
        {dR->Z, dG->Z, dB->Z}
    };
    double mDstInv[3][3];
    if (!invert3x3Double(mDst, mDstInv))
        return false;

    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) {
            double sum = mDstInv[r][0] * mSrc[0][c] +
                         mDstInv[r][1] * mSrc[1][c] +
                         mDstInv[r][2] * mSrc[2][c];
            outMatrix->matrix3x3[r * 3 + c] = (float)sum;
        }
    }

    const cmsToneCurve *sTRC = (const cmsToneCurve *)cmsReadTag(srcP, cmsSigRedTRCTag);
    const cmsToneCurve *dTRC = (const cmsToneCurve *)cmsReadTag(dstP, cmsSigRedTRCTag);
    outMatrix->srcEOTF = classifyToneCurve(sTRC, &outMatrix->srcGamma);
    outMatrix->dstEOTF = classifyToneCurve(dTRC, &outMatrix->dstGamma);
    return true;
}

typedef struct {
    ColorSyncMD5 srcMD5;
    ColorSyncMD5 dstMD5;
    cmsUInt32Number intent;
    cmsUInt32Number flags;
    size_t gridSize;
    CFDataRef lutData;
    uint64_t stamp;
} CSGPULUTCacheEntry;

static pthread_mutex_t sLUTCacheLock = PTHREAD_MUTEX_INITIALIZER;
static CSGPULUTCacheEntry sLUTCache[CS_GPU_LUT_CACHE_SIZE];
static uint64_t sLUTCacheClock = 0;

CFDataRef ColorSyncTransformCopyGPULUT(ColorSyncTransformRef transform,
                                       size_t gridSize,
                                       CFDictionaryRef options) {
    if (transform == NULL)
        return NULL;
    if (gridSize == 0)
        gridSize = 33;
    if (gridSize < 2 || gridSize > 65)
        return NULL;

    __ColorSyncTransform *t = (__ColorSyncTransform *)transform;
    if (CSICCComponentCount(t->srcSpace) != 3 || CSICCComponentCount(t->dstSpace) != 3)
        return NULL;

    bool bpc = t->bpc;
    bool extended = t->extendedRange;
    cmsUInt32Number qualityFlags = t->baseFlags & (cmsFLAGS_HIGHRESPRECALC | cmsFLAGS_LOWRESPRECALC);
    parseTransformOptions(options, &bpc, &extended, &qualityFlags);

    cmsUInt32Number flags = qualityFlags | cmsFLAGS_NOOPTIMIZE;
    if (bpc)
        flags |= cmsFLAGS_BLACKPOINTCOMPENSATION;

    /* Cache lookup for 2-profile transforms */
    bool cacheable = (t->profileCount == 2);
    if (cacheable) {
        pthread_mutex_lock(&sLUTCacheLock);
        for (size_t i = 0; i < CS_GPU_LUT_CACHE_SIZE; i++) {
            CSGPULUTCacheEntry *e = &sLUTCache[i];
            if (e->lutData != NULL &&
                e->gridSize == gridSize &&
                e->intent == t->baseIntent &&
                e->flags == flags &&
                memcmp(e->srcMD5.digest, t->srcMD5.digest, 16) == 0 &&
                memcmp(e->dstMD5.digest, t->dstMD5.digest, 16) == 0) {
                e->stamp = ++sLUTCacheClock;
                CFDataRef hit = (CFDataRef)CFRetain(e->lutData);
                pthread_mutex_unlock(&sLUTCacheLock);
                return hit;
            }
        }
        pthread_mutex_unlock(&sLUTCacheLock);
    }

    cmsUInt32Number srcPT = _cmsLCMScolorSpace((cmsColorSpaceSignature)t->srcSpace);
    cmsUInt32Number dstPT = _cmsLCMScolorSpace((cmsColorSpaceSignature)t->dstSpace);
    cmsUInt32Number srcFmt = FLOAT_SH(1) | COLORSPACE_SH(srcPT) | CHANNELS_SH(3) | BYTES_SH(4);
    cmsUInt32Number dstFmt = FLOAT_SH(1) | COLORSPACE_SH(dstPT) | CHANNELS_SH(3) | BYTES_SH(4);

    cmsHTRANSFORM h = getOrCreateTransform(t, srcFmt, dstFmt, flags);
    if (h == NULL)
        return NULL;

    size_t totalTexels = gridSize * gridSize * gridSize;
    size_t rowFloats = gridSize * 3;
    float *inRow = (float *)malloc(rowFloats * sizeof(float));
    float *outRow = (float *)malloc(rowFloats * sizeof(float));
    uint16_t *lutPixels = (uint16_t *)malloc(totalTexels * 4 * sizeof(uint16_t));
    if (!inRow || !outRow || !lutPixels) {
        free(inRow);
        free(outRow);
        free(lutPixels);
        return NULL;
    }

    const float denom = (float)(gridSize - 1);
    const uint16_t oneHalf = CSFloatToHalf(1.0f);

    for (size_t b = 0; b < gridSize; b++) {
        float bf = (float)b / denom;
        for (size_t g = 0; g < gridSize; g++) {
            float gf = (float)g / denom;
            for (size_t r = 0; r < gridSize; r++) {
                inRow[r * 3 + 0] = (float)r / denom;
                inRow[r * 3 + 1] = gf;
                inRow[r * 3 + 2] = bf;
            }
            cmsDoTransform(h, inRow, outRow, (cmsUInt32Number)gridSize);
            uint16_t *dstTex = lutPixels + ((b * gridSize + g) * gridSize) * 4;
            for (size_t r = 0; r < gridSize; r++) {
                dstTex[r * 4 + 0] = CSFloatToHalf(outRow[r * 3 + 0]);
                dstTex[r * 4 + 1] = CSFloatToHalf(outRow[r * 3 + 1]);
                dstTex[r * 4 + 2] = CSFloatToHalf(outRow[r * 3 + 2]);
                dstTex[r * 4 + 3] = oneHalf;
            }
        }
    }

    free(inRow);
    free(outRow);

    CFDataRef data = CFDataCreate(kCFAllocatorDefault, (const UInt8 *)lutPixels,
                                  (CFIndex)(totalTexels * 4 * sizeof(uint16_t)));
    free(lutPixels);
    if (data == NULL)
        return NULL;

    if (cacheable) {
        pthread_mutex_lock(&sLUTCacheLock);
        size_t victim = 0;
        uint64_t oldest = UINT64_MAX;
        for (size_t i = 0; i < CS_GPU_LUT_CACHE_SIZE; i++) {
            if (sLUTCache[i].lutData == NULL) {
                victim = i;
                break;
            }
            if (sLUTCache[i].stamp < oldest) {
                oldest = sLUTCache[i].stamp;
                victim = i;
            }
        }
        if (sLUTCache[victim].lutData != NULL)
            CFRelease(sLUTCache[victim].lutData);
        sLUTCache[victim].srcMD5 = t->srcMD5;
        sLUTCache[victim].dstMD5 = t->dstMD5;
        sLUTCache[victim].intent = t->baseIntent;
        sLUTCache[victim].flags = flags;
        sLUTCache[victim].gridSize = gridSize;
        sLUTCache[victim].lutData = (CFDataRef)CFRetain(data);
        sLUTCache[victim].stamp = ++sLUTCacheClock;
        pthread_mutex_unlock(&sLUTCacheLock);
    }

    return data;
}
