/* SPDX-License-Identifier: MPL-2.0 */
/*
 * O2ColorTransformCache.c -- Thread-safe 3-tier color transform cache for Onyx2D.
 */
#include <Onyx2D/O2ColorTransformCache.h>

#include <lcms2.h>
#include <math.h>
#include <os/lock.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

/* Integer constants mirroring O2ColorSpace.h enums (kept in sync). */
enum {
    O2CT_MODEL_MONOCHROME = 0,
    O2CT_MODEL_RGB = 1,
    O2CT_MODEL_CMYK = 2,
    O2CT_MODEL_LAB = 3,
    O2CT_MODEL_DEVICEN = 4,
    O2CT_MODEL_INDEXED = 5,
    O2CT_MODEL_PATTERN = 6,
    O2CT_MODEL_XYZ = 7,
};

enum {
    O2CT_PROFILE_UNKNOWN = 0,
    O2CT_PROFILE_SRGB = 1,
    O2CT_PROFILE_LINEAR_SRGB = 2,
    O2CT_PROFILE_DISPLAY_P3 = 3,
    O2CT_PROFILE_LINEAR_DISPLAY_P3 = 4,
    O2CT_PROFILE_GRAY = 5,
    O2CT_PROFILE_GRAY_GAMMA22 = 6,
    O2CT_PROFILE_LINEAR_GRAY = 7,
};

enum {
    O2CT_INTENT_DEFAULT = 0,
    O2CT_INTENT_ABSOLUTE_COLORIMETRIC = 1,
    O2CT_INTENT_RELATIVE_COLORIMETRIC = 2,
    O2CT_INTENT_PERCEPTUAL = 3,
    O2CT_INTENT_SATURATION = 4,
};

#define O2CT_CACHE_CAPACITY 64
#define O2CT_LUT_ENCODE_SIZE 4096

/* D65 linear-light 3x3 conversion matrices between sRGB and Display P3. */
static const float kSRGBToP3Linear[9] = {
    0.8224619687f, 0.1775380313f, 0.0f,
    0.0331941989f, 0.9668058011f, 0.0f,
    0.0170826307f, 0.0723974407f, 0.9105199286f,
};

static const float kP3ToSRGBLinear[9] = {
    1.2249401763f, -0.2249401763f, 0.0f,
    -0.0420569547f, 1.0420569547f, 0.0f,
    -0.0196375546f, -0.0786360456f, 1.0982736001f,
};

static const float kIdentity3x3[9] = {
    1.0f, 0.0f, 0.0f,
    0.0f, 1.0f, 0.0f,
    0.0f, 0.0f, 1.0f,
};

typedef struct {
    int srcModel;
    int dstModel;
    int srcProfile;
    int dstProfile;
    int intent;
    uint64_t srcIccHash;
    size_t srcIccLen;
    uint8_t *srcIccCopy;
    uint64_t dstIccHash;
    size_t dstIccLen;
    uint8_t *dstIccCopy;
} O2CTCacheKey;

struct O2ColorTransform {
    _Atomic int32_t refCount;
    bool isSingleton;
    O2ColorTransformTier tier;
    O2CTCacheKey key;
    size_t srcComponents;
    size_t dstComponents;

    /* Tier-1 parameters */
    bool srcIsLinear;
    bool dstIsLinear;
    bool hasMatrix;
    float matrix[9];

    /* Tier-2 lcms2 handles */
    cmsHTRANSFORM floatTransform;
    cmsHTRANSFORM rgb8Transform;
    cmsHTRANSFORM cmyk8ToRgb8Transform;
};

static struct O2ColorTransform sIdentitySingleton = {
    .refCount = 1,
    .isSingleton = true,
    .tier = kO2ColorTransformTier0Identity,
};

typedef struct {
    bool inUse;
    uint64_t lastUse;
    O2ColorTransformRef xform;
} O2CTCacheSlot;

static os_unfair_lock sCacheLock = OS_UNFAIR_LOCK_INIT;
static O2CTCacheSlot sCacheSlots[O2CT_CACHE_CAPACITY];
static uint64_t sCacheClock = 0;

/* Precomputed Tier-1 LUTs (initialized once under sCacheLock). */
static bool sLutsInitialized = false;
static float sSrgbDecode8[256];
static uint8_t sSrgbEncode12[O2CT_LUT_ENCODE_SIZE];

static float decodeSRGBFloat(float v) {
    float sign = v < 0.0f ? -1.0f : 1.0f;
    float a = fabsf(v);
    if (a <= 0.04045f) {
        return sign * (a / 12.92f);
    }
    return sign * powf((a + 0.055f) / 1.055f, 2.4f);
}

static float encodeSRGBFloat(float v) {
    float sign = v < 0.0f ? -1.0f : 1.0f;
    float a = fabsf(v);
    if (a <= 0.0031308f) {
        return sign * (a * 12.92f);
    }
    return sign * (1.055f * powf(a, 1.0f / 2.4f) - 0.055f);
}

static float clamp01(float v) {
    if (v < 0.0f) {
        return 0.0f;
    }
    if (v > 1.0f) {
        return 1.0f;
    }
    return v;
}

static void initLutsLocked(void) {
    if (sLutsInitialized) {
        return;
    }
    for (int i = 0; i < 256; i++) {
        sSrgbDecode8[i] = decodeSRGBFloat((float)i / 255.0f);
    }
    for (int i = 0; i < O2CT_LUT_ENCODE_SIZE; i++) {
        float lin = (float)i / (float)(O2CT_LUT_ENCODE_SIZE - 1);
        float enc = encodeSRGBFloat(lin);
        int q = (int)(enc * 255.0f + 0.5f);
        if (q < 0) {
            q = 0;
        }
        if (q > 255) {
            q = 255;
        }
        sSrgbEncode12[i] = (uint8_t)q;
    }
    sLutsInitialized = true;
}

static uint64_t fnv1a64(const void *data, size_t len) {
    if (data == NULL || len == 0) {
        return 0;
    }
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static size_t componentsForModel(int model) {
    switch (model) {
    case O2CT_MODEL_MONOCHROME:
        return 1;
    case O2CT_MODEL_RGB:
    case O2CT_MODEL_LAB:
    case O2CT_MODEL_XYZ:
        return 3;
    case O2CT_MODEL_CMYK:
        return 4;
    default:
        return 0;
    }
}

static bool profileIsStandardRGB(int profile) {
    return profile == O2CT_PROFILE_SRGB || profile == O2CT_PROFILE_LINEAR_SRGB ||
           profile == O2CT_PROFILE_DISPLAY_P3 || profile == O2CT_PROFILE_LINEAR_DISPLAY_P3;
}

static bool profileIsLinearRGB(int profile) {
    return profile == O2CT_PROFILE_LINEAR_SRGB || profile == O2CT_PROFILE_LINEAR_DISPLAY_P3;
}

static bool profileIsP3(int profile) {
    return profile == O2CT_PROFILE_DISPLAY_P3 || profile == O2CT_PROFILE_LINEAR_DISPLAY_P3;
}

static int normalizeIntent(int intent) {
    switch (intent) {
    case O2CT_INTENT_ABSOLUTE_COLORIMETRIC:
    case O2CT_INTENT_RELATIVE_COLORIMETRIC:
    case O2CT_INTENT_PERCEPTUAL:
    case O2CT_INTENT_SATURATION:
        return intent;
    default:
        return O2CT_INTENT_RELATIVE_COLORIMETRIC;
    }
}

static cmsUInt32Number lcmsIntentFromO2(int intent) {
    switch (intent) {
    case O2CT_INTENT_ABSOLUTE_COLORIMETRIC:
        return INTENT_ABSOLUTE_COLORIMETRIC;
    case O2CT_INTENT_PERCEPTUAL:
        return INTENT_PERCEPTUAL;
    case O2CT_INTENT_SATURATION:
        return INTENT_SATURATION;
    case O2CT_INTENT_RELATIVE_COLORIMETRIC:
    default:
        return INTENT_RELATIVE_COLORIMETRIC;
    }
}

static cmsUInt32Number lcmsFloatFormatForModel(int model) {
    switch (model) {
    case O2CT_MODEL_MONOCHROME:
        return TYPE_GRAY_FLT;
    case O2CT_MODEL_RGB:
        return TYPE_RGB_FLT;
    case O2CT_MODEL_CMYK:
        return TYPE_CMYK_FLT;
    case O2CT_MODEL_LAB:
        return TYPE_Lab_FLT;
    case O2CT_MODEL_XYZ:
        return TYPE_XYZ_FLT;
    default:
        return 0;
    }
}

static cmsHPROFILE createDisplayP3Profile(bool isLinear) {
    static const cmsCIExyY d65 = {0.3127, 0.3290, 1.0};
    static const cmsCIExyYTRIPLE p3Primaries = {
        {0.680, 0.320, 1.0},
        {0.265, 0.690, 1.0},
        {0.150, 0.060, 1.0},
    };
    cmsToneCurve *curve = NULL;
    if (isLinear) {
        curve = cmsBuildGamma(NULL, 1.0);
    } else {
        cmsFloat64Number params[5] = {2.4, 1.0 / 1.055, 0.055 / 1.055, 1.0 / 12.92, 0.04045};
        curve = cmsBuildParametricToneCurve(NULL, 4, params);
    }
    if (curve == NULL) {
        return NULL;
    }
    cmsToneCurve *curves[3] = {curve, curve, curve};
    cmsHPROFILE profile = cmsCreateRGBProfile(&d65, &p3Primaries, curves);
    cmsFreeToneCurve(curve);
    return profile;
}

static cmsHPROFILE createLinearSRGBProfile(void) {
    static const cmsCIExyY d65 = {0.3127, 0.3290, 1.0};
    static const cmsCIExyYTRIPLE srgbPrimaries = {
        {0.6400, 0.3300, 1.0},
        {0.3000, 0.6000, 1.0},
        {0.1500, 0.0600, 1.0},
    };
    cmsToneCurve *curve = cmsBuildGamma(NULL, 1.0);
    if (curve == NULL) {
        return NULL;
    }
    cmsToneCurve *curves[3] = {curve, curve, curve};
    cmsHPROFILE profile = cmsCreateRGBProfile(&d65, &srgbPrimaries, curves);
    cmsFreeToneCurve(curve);
    return profile;
}

static cmsHPROFILE openLcmsProfile(const O2ColorTransformSpaceDesc *desc) {
    if (desc->iccBytes != NULL && desc->iccLength > 0) {
        return cmsOpenProfileFromMem(desc->iccBytes, (cmsUInt32Number)desc->iccLength);
    }
    switch (desc->profile) {
    case O2CT_PROFILE_SRGB:
        return cmsCreate_sRGBProfile();
    case O2CT_PROFILE_LINEAR_SRGB:
        return createLinearSRGBProfile();
    case O2CT_PROFILE_DISPLAY_P3:
        return createDisplayP3Profile(false);
    case O2CT_PROFILE_LINEAR_DISPLAY_P3:
        return createDisplayP3Profile(true);
    case O2CT_PROFILE_GRAY:
    case O2CT_PROFILE_GRAY_GAMMA22:
    case O2CT_PROFILE_LINEAR_GRAY: {
        cmsFloat64Number g = 1.8;
        if (desc->profile == O2CT_PROFILE_GRAY_GAMMA22) {
            g = 2.2;
        } else if (desc->profile == O2CT_PROFILE_LINEAR_GRAY) {
            g = 1.0;
        }
        cmsToneCurve *tc = cmsBuildGamma(NULL, g);
        if (tc == NULL) {
            return NULL;
        }
        cmsHPROFILE prof = cmsCreateGrayProfile(cmsD50_xyY(), tc);
        cmsFreeToneCurve(tc);
        return prof;
    }
    default:
        break;
    }

    switch (desc->model) {
    case O2CT_MODEL_RGB:
        return cmsCreate_sRGBProfile();
    case O2CT_MODEL_MONOCHROME: {
        cmsToneCurve *tc = cmsBuildGamma(NULL, 1.8);
        if (tc == NULL) {
            return NULL;
        }
        cmsHPROFILE prof = cmsCreateGrayProfile(cmsD50_xyY(), tc);
        cmsFreeToneCurve(tc);
        return prof;
    }
    case O2CT_MODEL_LAB:
        return cmsCreateLab4Profile(NULL);
    case O2CT_MODEL_XYZ:
        return cmsCreateXYZProfile();
    default:
        return NULL;
    }
}

static bool keysEqual(const O2CTCacheKey *a, const O2CTCacheKey *b) {
    if (a->srcModel != b->srcModel || a->dstModel != b->dstModel ||
        a->srcProfile != b->srcProfile || a->dstProfile != b->dstProfile ||
        a->intent != b->intent || a->srcIccHash != b->srcIccHash ||
        a->srcIccLen != b->srcIccLen || a->dstIccHash != b->dstIccHash ||
        a->dstIccLen != b->dstIccLen) {
        return false;
    }
    if (a->srcIccLen > 0 && memcmp(a->srcIccCopy, b->srcIccCopy, a->srcIccLen) != 0) {
        return false;
    }
    if (a->dstIccLen > 0 && memcmp(a->dstIccCopy, b->dstIccCopy, a->dstIccLen) != 0) {
        return false;
    }
    return true;
}

static bool isIdentityPair(const O2ColorTransformSpaceDesc *src,
                           const O2ColorTransformSpaceDesc *dst) {
    if (src->iccLength > 0 || dst->iccLength > 0) {
        if (src->iccLength == dst->iccLength && src->iccBytes != NULL && dst->iccBytes != NULL &&
            memcmp(src->iccBytes, dst->iccBytes, src->iccLength) == 0) {
            return true;
        }
        return false;
    }
    if (src->model != dst->model) {
        return false;
    }
    if (src->profile == dst->profile) {
        return true;
    }
    return false;
}

static void destroyTransform(O2ColorTransformRef xform) {
    if (xform == NULL || xform->isSingleton) {
        return;
    }
    if (xform->floatTransform != NULL) {
        cmsDeleteTransform(xform->floatTransform);
    }
    if (xform->rgb8Transform != NULL) {
        cmsDeleteTransform(xform->rgb8Transform);
    }
    if (xform->cmyk8ToRgb8Transform != NULL) {
        cmsDeleteTransform(xform->cmyk8ToRgb8Transform);
    }
    free(xform->key.srcIccCopy);
    free(xform->key.dstIccCopy);
    free(xform);
}

O2ColorTransformRef O2ColorTransformRetain(O2ColorTransformRef xform) {
    if (xform == NULL || xform->isSingleton) {
        return xform;
    }
    atomic_fetch_add_explicit(&xform->refCount, 1, memory_order_relaxed);
    return xform;
}

void O2ColorTransformRelease(O2ColorTransformRef xform) {
    if (xform == NULL || xform->isSingleton) {
        return;
    }
    if (atomic_fetch_sub_explicit(&xform->refCount, 1, memory_order_acq_rel) == 1) {
        destroyTransform(xform);
    }
}

O2ColorTransformTier O2ColorTransformGetTier(O2ColorTransformRef xform) {
    if (xform == NULL) {
        return kO2ColorTransformTier0Identity;
    }
    return xform->tier;
}

bool O2ColorTransformIsIdentity(O2ColorTransformRef xform) {
    return xform == NULL || xform->tier == kO2ColorTransformTier0Identity;
}

static O2ColorTransformRef buildTransform(const O2ColorTransformSpaceDesc *src,
                                          const O2ColorTransformSpaceDesc *dst, int intent,
                                          uint64_t srcHash, uint64_t dstHash) {
    size_t srcComp = componentsForModel(src->model);
    size_t dstComp = componentsForModel(dst->model);
    if (srcComp == 0 || dstComp == 0) {
        return NULL;
    }

    O2ColorTransformRef xform = (O2ColorTransformRef)calloc(1, sizeof(struct O2ColorTransform));
    if (xform == NULL) {
        return NULL;
    }
    atomic_init(&xform->refCount, 1);
    xform->srcComponents = srcComp;
    xform->dstComponents = dstComp;
    xform->key.srcModel = src->model;
    xform->key.dstModel = dst->model;
    xform->key.srcProfile = src->profile;
    xform->key.dstProfile = dst->profile;
    xform->key.intent = intent;
    xform->key.srcIccHash = srcHash;
    xform->key.srcIccLen = src->iccLength;
    xform->key.dstIccHash = dstHash;
    xform->key.dstIccLen = dst->iccLength;

    if (src->iccLength > 0 && src->iccBytes != NULL) {
        xform->key.srcIccCopy = (uint8_t *)malloc(src->iccLength);
        if (xform->key.srcIccCopy == NULL) {
            destroyTransform(xform);
            return NULL;
        }
        memcpy(xform->key.srcIccCopy, src->iccBytes, src->iccLength);
    }
    if (dst->iccLength > 0 && dst->iccBytes != NULL) {
        xform->key.dstIccCopy = (uint8_t *)malloc(dst->iccLength);
        if (xform->key.dstIccCopy == NULL) {
            destroyTransform(xform);
            return NULL;
        }
        memcpy(xform->key.dstIccCopy, dst->iccBytes, dst->iccLength);
    }

    /* Tier-1: Fast sRGB <-> Display P3 3x3 linear matrix + LUT path. */
    if (src->iccLength == 0 && dst->iccLength == 0 && profileIsStandardRGB(src->profile) &&
        profileIsStandardRGB(dst->profile)) {
        xform->tier = kO2ColorTransformTier1MatrixLUT;
        xform->srcIsLinear = profileIsLinearRGB(src->profile);
        xform->dstIsLinear = profileIsLinearRGB(dst->profile);
        bool srcP3 = profileIsP3(src->profile);
        bool dstP3 = profileIsP3(dst->profile);
        if (srcP3 != dstP3) {
            xform->hasMatrix = true;
            memcpy(xform->matrix, dstP3 ? kSRGBToP3Linear : kP3ToSRGBLinear,
                   sizeof(xform->matrix));
        } else {
            xform->hasMatrix = false;
            memcpy(xform->matrix, kIdentity3x3, sizeof(xform->matrix));
        }
        return xform;
    }

    /* Tier-2: Cached LittleCMS 2 (lcms2) transform. */
    cmsHPROFILE hSrc = openLcmsProfile(src);
    cmsHPROFILE hDst = openLcmsProfile(dst);
    if (hSrc == NULL || hDst == NULL) {
        if (hSrc != NULL) {
            cmsCloseProfile(hSrc);
        }
        if (hDst != NULL) {
            cmsCloseProfile(hDst);
        }
        destroyTransform(xform);
        return NULL;
    }

    cmsUInt32Number lcmsIntent = lcmsIntentFromO2(intent);
    cmsUInt32Number flags =
        (lcmsIntent == INTENT_ABSOLUTE_COLORIMETRIC) ? 0 : cmsFLAGS_BLACKPOINTCOMPENSATION;

    cmsUInt32Number srcFltFmt = lcmsFloatFormatForModel(src->model);
    cmsUInt32Number dstFltFmt = lcmsFloatFormatForModel(dst->model);
    if (srcFltFmt != 0 && dstFltFmt != 0) {
        xform->floatTransform =
            cmsCreateTransform(hSrc, srcFltFmt, hDst, dstFltFmt, lcmsIntent, flags);
    }

    if (src->model == O2CT_MODEL_RGB && dst->model == O2CT_MODEL_RGB) {
        xform->rgb8Transform =
            cmsCreateTransform(hSrc, TYPE_RGB_8, hDst, TYPE_RGB_8, lcmsIntent, flags);
    } else if (src->model == O2CT_MODEL_CMYK && dst->model == O2CT_MODEL_RGB) {
        xform->cmyk8ToRgb8Transform =
            cmsCreateTransform(hSrc, TYPE_CMYK_8, hDst, TYPE_RGB_8, lcmsIntent, flags);
    }

    cmsCloseProfile(hSrc);
    cmsCloseProfile(hDst);

    if (xform->floatTransform == NULL && xform->rgb8Transform == NULL &&
        xform->cmyk8ToRgb8Transform == NULL) {
        destroyTransform(xform);
        return NULL;
    }

    xform->tier = kO2ColorTransformTier2LCMS;
    return xform;
}

O2ColorTransformRef O2ColorTransformCacheGet(const O2ColorTransformSpaceDesc *src,
                                             const O2ColorTransformSpaceDesc *dst,
                                             int renderingIntent) {
    if (src == NULL || dst == NULL) {
        return NULL;
    }

    /* Tier-0: Identity bypass (lock-free). */
    if (isIdentityPair(src, dst)) {
        return &sIdentitySingleton;
    }

    int normIntent = normalizeIntent(renderingIntent);
    uint64_t srcHash = fnv1a64(src->iccBytes, src->iccLength);
    uint64_t dstHash = fnv1a64(dst->iccBytes, dst->iccLength);

    O2CTCacheKey lookupKey = {
        .srcModel = src->model,
        .dstModel = dst->model,
        .srcProfile = src->profile,
        .dstProfile = dst->profile,
        .intent = normIntent,
        .srcIccHash = srcHash,
        .srcIccLen = src->iccLength,
        .srcIccCopy = (uint8_t *)src->iccBytes,
        .dstIccHash = dstHash,
        .dstIccLen = dst->iccLength,
        .dstIccCopy = (uint8_t *)dst->iccBytes,
    };

    os_unfair_lock_lock(&sCacheLock);
    initLutsLocked();

    for (size_t i = 0; i < O2CT_CACHE_CAPACITY; i++) {
        if (sCacheSlots[i].inUse && keysEqual(&sCacheSlots[i].xform->key, &lookupKey)) {
            sCacheSlots[i].lastUse = ++sCacheClock;
            O2ColorTransformRef hit = O2ColorTransformRetain(sCacheSlots[i].xform);
            os_unfair_lock_unlock(&sCacheLock);
            return hit;
        }
    }
    os_unfair_lock_unlock(&sCacheLock);

    /* Construct outside the lock so lcms2 profile parsing does not stall readers. */
    O2ColorTransformRef created = buildTransform(src, dst, normIntent, srcHash, dstHash);
    if (created == NULL) {
        return NULL;
    }

    O2ColorTransformRef evicted = NULL;
    os_unfair_lock_lock(&sCacheLock);
    size_t targetSlot = O2CT_CACHE_CAPACITY;
    uint64_t oldestUse = UINT64_MAX;

    for (size_t i = 0; i < O2CT_CACHE_CAPACITY; i++) {
        if (sCacheSlots[i].inUse && keysEqual(&sCacheSlots[i].xform->key, &created->key)) {
            sCacheSlots[i].lastUse = ++sCacheClock;
            O2ColorTransformRef winner = O2ColorTransformRetain(sCacheSlots[i].xform);
            os_unfair_lock_unlock(&sCacheLock);
            O2ColorTransformRelease(created);
            return winner;
        }
        if (!sCacheSlots[i].inUse && targetSlot == O2CT_CACHE_CAPACITY) {
            targetSlot = i;
        } else if (sCacheSlots[i].inUse && sCacheSlots[i].lastUse < oldestUse) {
            oldestUse = sCacheSlots[i].lastUse;
            if (targetSlot == O2CT_CACHE_CAPACITY || sCacheSlots[targetSlot].inUse) {
                targetSlot = i;
            }
        }
    }

    if (targetSlot < O2CT_CACHE_CAPACITY) {
        if (sCacheSlots[targetSlot].inUse) {
            evicted = sCacheSlots[targetSlot].xform;
        }
        sCacheSlots[targetSlot].inUse = true;
        sCacheSlots[targetSlot].lastUse = ++sCacheClock;
        sCacheSlots[targetSlot].xform = O2ColorTransformRetain(created);
    }
    os_unfair_lock_unlock(&sCacheLock);

    if (evicted != NULL) {
        O2ColorTransformRelease(evicted);
    }
    return created;
}

void O2ColorTransformCacheClear(void) {
    O2ColorTransformRef toRelease[O2CT_CACHE_CAPACITY];
    size_t count = 0;

    os_unfair_lock_lock(&sCacheLock);
    for (size_t i = 0; i < O2CT_CACHE_CAPACITY; i++) {
        if (sCacheSlots[i].inUse) {
            toRelease[count++] = sCacheSlots[i].xform;
            sCacheSlots[i].inUse = false;
            sCacheSlots[i].lastUse = 0;
            sCacheSlots[i].xform = NULL;
        }
    }
    os_unfair_lock_unlock(&sCacheLock);

    for (size_t i = 0; i < count; i++) {
        O2ColorTransformRelease(toRelease[i]);
    }
}

static void applyTier1FloatRGB(O2ColorTransformRef xform, const float inRgb[3], float outRgb[3]) {
    float lin[3];
    if (xform->srcIsLinear) {
        lin[0] = inRgb[0];
        lin[1] = inRgb[1];
        lin[2] = inRgb[2];
    } else {
        lin[0] = decodeSRGBFloat(inRgb[0]);
        lin[1] = decodeSRGBFloat(inRgb[1]);
        lin[2] = decodeSRGBFloat(inRgb[2]);
    }

    float mapped[3];
    if (xform->hasMatrix) {
        const float *m = xform->matrix;
        mapped[0] = m[0] * lin[0] + m[1] * lin[1] + m[2] * lin[2];
        mapped[1] = m[3] * lin[0] + m[4] * lin[1] + m[5] * lin[2];
        mapped[2] = m[6] * lin[0] + m[7] * lin[1] + m[8] * lin[2];
    } else {
        mapped[0] = lin[0];
        mapped[1] = lin[1];
        mapped[2] = lin[2];
    }

    if (xform->dstIsLinear) {
        outRgb[0] = mapped[0];
        outRgb[1] = mapped[1];
        outRgb[2] = mapped[2];
    } else {
        outRgb[0] = encodeSRGBFloat(mapped[0]);
        outRgb[1] = encodeSRGBFloat(mapped[1]);
        outRgb[2] = encodeSRGBFloat(mapped[2]);
    }
}

bool O2ColorTransformApplyComponents(O2ColorTransformRef xform, const float *src, size_t srcCount,
                                     float *dst, size_t dstCount) {
    if (xform == NULL || src == NULL || dst == NULL) {
        return false;
    }

    if (xform->tier == kO2ColorTransformTier0Identity) {
        size_t n = srcCount < dstCount ? srcCount : dstCount;
        for (size_t i = 0; i < n; i++) {
            dst[i] = src[i];
        }
        return true;
    }

    bool hasAlpha = srcCount > xform->srcComponents;
    if (srcCount < xform->srcComponents || dstCount < xform->dstComponents + (hasAlpha ? 1 : 0)) {
        return false;
    }

    if (xform->tier == kO2ColorTransformTier1MatrixLUT) {
        applyTier1FloatRGB(xform, src, dst);
        if (hasAlpha) {
            dst[3] = src[3];
        }
        return true;
    }

    if (xform->floatTransform == NULL) {
        return false;
    }

    /* lcms2 TYPE_CMYK_FLT uses [0.0, 100.0] percentages while CoreGraphics uses [0.0, 1.0]. */
    float inBuf[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float outBuf[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (size_t i = 0; i < xform->srcComponents; i++) {
        inBuf[i] = (xform->key.srcModel == O2CT_MODEL_CMYK) ? (src[i] * 100.0f) : src[i];
    }

    cmsDoTransform(xform->floatTransform, inBuf, outBuf, 1);

    for (size_t i = 0; i < xform->dstComponents; i++) {
        dst[i] = (xform->key.dstModel == O2CT_MODEL_CMYK) ? (outBuf[i] / 100.0f) : outBuf[i];
    }
    if (hasAlpha) {
        dst[xform->dstComponents] = src[xform->srcComponents];
    }
    return true;
}

static inline uint8_t encodeLinToByte(float lin, bool dstIsLinear) {
    float clamped = clamp01(lin);
    if (dstIsLinear) {
        return (uint8_t)(clamped * 255.0f + 0.5f);
    }
    int idx = (int)(clamped * (float)(O2CT_LUT_ENCODE_SIZE - 1) + 0.5f);
    return sSrgbEncode12[idx];
}

void O2ColorTransformApplyARGB8uSpan(O2ColorTransformRef xform, O2argb8u *span, int length) {
    if (xform == NULL || span == NULL || length <= 0 ||
        xform->tier == kO2ColorTransformTier0Identity) {
        return;
    }

    if (xform->tier == kO2ColorTransformTier1MatrixLUT) {
        const float *m = xform->matrix;
        const bool srcLin = xform->srcIsLinear;
        const bool dstLin = xform->dstIsLinear;
        const bool hasMat = xform->hasMatrix;

        for (int i = 0; i < length; i++) {
            uint8_t a = span[i].a;
            if (a == 0) {
                continue;
            }
            float lr, lg, lb;
            if (a == 255) {
                if (srcLin) {
                    lr = (float)span[i].r * (1.0f / 255.0f);
                    lg = (float)span[i].g * (1.0f / 255.0f);
                    lb = (float)span[i].b * (1.0f / 255.0f);
                } else {
                    lr = sSrgbDecode8[span[i].r];
                    lg = sSrgbDecode8[span[i].g];
                    lb = sSrgbDecode8[span[i].b];
                }
            } else {
                float invA = 1.0f / (float)a;
                float ur = clamp01((float)span[i].r * invA);
                float ug = clamp01((float)span[i].g * invA);
                float ub = clamp01((float)span[i].b * invA);
                if (srcLin) {
                    lr = ur;
                    lg = ug;
                    lb = ub;
                } else {
                    lr = decodeSRGBFloat(ur);
                    lg = decodeSRGBFloat(ug);
                    lb = decodeSRGBFloat(ub);
                }
            }

            float dr, dg, db;
            if (hasMat) {
                dr = m[0] * lr + m[1] * lg + m[2] * lb;
                dg = m[3] * lr + m[4] * lg + m[5] * lb;
                db = m[6] * lr + m[7] * lg + m[8] * lb;
            } else {
                dr = lr;
                dg = lg;
                db = lb;
            }

            uint8_t or8 = encodeLinToByte(dr, dstLin);
            uint8_t og8 = encodeLinToByte(dg, dstLin);
            uint8_t ob8 = encodeLinToByte(db, dstLin);

            if (a == 255) {
                span[i].r = or8;
                span[i].g = og8;
                span[i].b = ob8;
            } else {
                span[i].r = O2Image_8u_mul_8u_div_255(or8, a);
                span[i].g = O2Image_8u_mul_8u_div_255(og8, a);
                span[i].b = O2Image_8u_mul_8u_div_255(ob8, a);
            }
        }
        return;
    }

    /* Tier-2 lcms2 RGB8 -> RGB8 batched span path. */
    if (xform->rgb8Transform != NULL) {
        uint8_t rgbBuf[64 * 3];
        int offset = 0;
        while (offset < length) {
            int chunk = length - offset;
            if (chunk > 64) {
                chunk = 64;
            }
            for (int i = 0; i < chunk; i++) {
                O2argb8u px = span[offset + i];
                if (px.a == 255) {
                    rgbBuf[i * 3 + 0] = px.r;
                    rgbBuf[i * 3 + 1] = px.g;
                    rgbBuf[i * 3 + 2] = px.b;
                } else if (px.a == 0) {
                    rgbBuf[i * 3 + 0] = 0;
                    rgbBuf[i * 3 + 1] = 0;
                    rgbBuf[i * 3 + 2] = 0;
                } else {
                    unsigned ur = ((unsigned)px.r * 255u + (px.a >> 1)) / px.a;
                    unsigned ug = ((unsigned)px.g * 255u + (px.a >> 1)) / px.a;
                    unsigned ub = ((unsigned)px.b * 255u + (px.a >> 1)) / px.a;
                    rgbBuf[i * 3 + 0] = (uint8_t)(ur > 255u ? 255u : ur);
                    rgbBuf[i * 3 + 1] = (uint8_t)(ug > 255u ? 255u : ug);
                    rgbBuf[i * 3 + 2] = (uint8_t)(ub > 255u ? 255u : ub);
                }
            }

            cmsDoTransform(xform->rgb8Transform, rgbBuf, rgbBuf, (cmsUInt32Number)chunk);

            for (int i = 0; i < chunk; i++) {
                uint8_t a = span[offset + i].a;
                if (a == 255) {
                    span[offset + i].r = rgbBuf[i * 3 + 0];
                    span[offset + i].g = rgbBuf[i * 3 + 1];
                    span[offset + i].b = rgbBuf[i * 3 + 2];
                } else if (a > 0) {
                    span[offset + i].r = O2Image_8u_mul_8u_div_255(rgbBuf[i * 3 + 0], a);
                    span[offset + i].g = O2Image_8u_mul_8u_div_255(rgbBuf[i * 3 + 1], a);
                    span[offset + i].b = O2Image_8u_mul_8u_div_255(rgbBuf[i * 3 + 2], a);
                }
            }
            offset += chunk;
        }
        return;
    }

    /* Fallback for non-RGB Tier-2 (e.g. Gray ICC -> RGB) via float transform. */
    if (xform->floatTransform != NULL && xform->dstComponents == 3) {
        for (int i = 0; i < length; i++) {
            uint8_t a = span[i].a;
            if (a == 0) {
                continue;
            }
            float invA = (a == 255) ? (1.0f / 255.0f) : (1.0f / (float)a);
            float inC[3] = {
                clamp01((float)span[i].r * invA),
                clamp01((float)span[i].g * invA),
                clamp01((float)span[i].b * invA),
            };
            float outC[3] = {0.0f, 0.0f, 0.0f};
            cmsDoTransform(xform->floatTransform, inC, outC, 1);
            uint8_t or8 = (uint8_t)(clamp01(outC[0]) * 255.0f + 0.5f);
            uint8_t og8 = (uint8_t)(clamp01(outC[1]) * 255.0f + 0.5f);
            uint8_t ob8 = (uint8_t)(clamp01(outC[2]) * 255.0f + 0.5f);
            if (a == 255) {
                span[i].r = or8;
                span[i].g = og8;
                span[i].b = ob8;
            } else {
                span[i].r = O2Image_8u_mul_8u_div_255(or8, a);
                span[i].g = O2Image_8u_mul_8u_div_255(og8, a);
                span[i].b = O2Image_8u_mul_8u_div_255(ob8, a);
            }
        }
    }
}

void O2ColorTransformApplyARGB32fSpan(O2ColorTransformRef xform, float *argbSpan, int length) {
    if (xform == NULL || argbSpan == NULL || length <= 0 ||
        xform->tier == kO2ColorTransformTier0Identity) {
        return;
    }

    for (int i = 0; i < length; i++) {
        float *px = argbSpan + (size_t)i * 4;
        float a = px[0];
        if (a <= 0.0f) {
            continue;
        }
        float invA = (a < 1.0f) ? (1.0f / a) : 1.0f;
        float inRgb[3] = {px[1] * invA, px[2] * invA, px[3] * invA};
        float outRgb[3] = {inRgb[0], inRgb[1], inRgb[2]};

        if (xform->tier == kO2ColorTransformTier1MatrixLUT) {
            applyTier1FloatRGB(xform, inRgb, outRgb);
            outRgb[0] = clamp01(outRgb[0]);
            outRgb[1] = clamp01(outRgb[1]);
            outRgb[2] = clamp01(outRgb[2]);
        } else if (xform->floatTransform != NULL && xform->dstComponents == 3) {
            cmsDoTransform(xform->floatTransform, inRgb, outRgb, 1);
            outRgb[0] = clamp01(outRgb[0]);
            outRgb[1] = clamp01(outRgb[1]);
            outRgb[2] = clamp01(outRgb[2]);
        }

        px[1] = outRgb[0] * a;
        px[2] = outRgb[1] * a;
        px[3] = outRgb[2] * a;
    }
}

bool O2ColorTransformApplyCMYK8ToARGB8uSpan(O2ColorTransformRef xform, const uint8_t *cmykBytes,
                                            O2argb8u *dstSpan, int length) {
    if (xform == NULL || cmykBytes == NULL || dstSpan == NULL || length <= 0 ||
        xform->cmyk8ToRgb8Transform == NULL) {
        return false;
    }

    uint8_t rgbBuf[64 * 3];
    int offset = 0;
    while (offset < length) {
        int chunk = length - offset;
        if (chunk > 64) {
            chunk = 64;
        }
        cmsDoTransform(xform->cmyk8ToRgb8Transform, cmykBytes + (size_t)offset * 4, rgbBuf,
                       (cmsUInt32Number)chunk);
        for (int i = 0; i < chunk; i++) {
            dstSpan[offset + i].r = rgbBuf[i * 3 + 0];
            dstSpan[offset + i].g = rgbBuf[i * 3 + 1];
            dstSpan[offset + i].b = rgbBuf[i * 3 + 2];
            dstSpan[offset + i].a = 255;
        }
        offset += chunk;
    }
    return true;
}
