/* SPDX-License-Identifier: MPL-2.0 */
/* ColorSyncTransform: builds a color conversion plan from a profile sequence
   and converts buffers.  The pipeline follows the ICC model: source
   device->PCS, optional PCS encoding conversion (Lab <-> XYZ), destination
   PCS->device. */
#include "ColorSyncInternal.h"
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    CSICCProfile src;
    CSICCProfile dst;
    bool hasSrc;
    bool hasDst;
    int intent;
    bool srcLUT;
    bool dstLUT;
    CSLUT srcLUTData;
    CSLUT dstLUTData;
    bool srcMatrix;
    bool dstMatrix;
    bool srcPCS;
    CSMatrixProfile srcMatrixData;
    CSMatrixProfile dstMatrixData;
    CFArrayRef profileSequence;
} __ColorSyncTransform;

static CFTypeID sTransformTypeID = _kCFRuntimeNotATypeID;
static pthread_once_t sTransformOnce = PTHREAD_ONCE_INIT;

static void transformFinalize(CFTypeRef cf) {
    __ColorSyncTransform *t = (__ColorSyncTransform *)cf;
    if (t->hasSrc)
        CSICCRelease(&t->src);
    if (t->hasDst)
        CSICCRelease(&t->dst);
    if (t->profileSequence != NULL)
        CFRelease(t->profileSequence);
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

static int intentFromString(CFStringRef intent) {
    if (intent == NULL)
        return 0;
    if (CFEqual(intent, kColorSyncRenderingIntentRelative))
        return 1;
    if (CFEqual(intent, kColorSyncRenderingIntentSaturation))
        return 2;
    if (CFEqual(intent, kColorSyncRenderingIntentAbsolute))
        return 3;
    if (CFEqual(intent, kColorSyncRenderingIntentPerceptual))
        return 0;
    return 0;
}

static int intentFromHeader(const CSICCProfile *icc) {
    if (icc->length < 68)
        return 0;
    uint32_t intent = (uint32_t)icc->bytes[64] << 24 | (uint32_t)icc->bytes[65] << 16 |
                      (uint32_t)icc->bytes[66] << 8 | (uint32_t)icc->bytes[67];
    return intent <= 3 ? (int)intent : 0;
}

static uint32_t tagForIntent(const char *prefix, int intent) {
    uint32_t base = CSSIG(prefix[0], prefix[1], prefix[2], '0');
    if (intent >= 1 && intent <= 3)
        return base + (uint32_t)intent;
    return base;
}

static bool profileHasLUTForIntent(const CSICCProfile *icc, const char *prefix, int intent, CSLUT *lut) {
    uint32_t sig = tagForIntent(prefix, intent);
    if (CSLUTFromICC(icc, sig, lut))
        return true;
    return CSLUTFromICC(icc, tagForIntent(prefix, 0), lut);
}

static bool prepareSide(CSICCProfile *icc, const char *prefix, int intent, bool *isLUT, CSLUT *lut,
                        bool *isMatrix, CSMatrixProfile *matrix) {
    *isLUT = profileHasLUTForIntent(icc, prefix, intent, lut);
    if (*isLUT)
        return true;
    if (CSMatrixProfileFromICC(icc, matrix)) {
        *isMatrix = true;
        return true;
    }
    return false;
}

ColorSyncTransformRef ColorSyncTransformCreate(CFArrayRef profileSequence, CFDictionaryRef options) {
    (void)options;
    if (profileSequence == NULL || CFGetTypeID(profileSequence) != CFArrayGetTypeID())
        return NULL;
    CFIndex count = CFArrayGetCount(profileSequence);
    if (count < 1 || count > 2)
        return NULL;
    CFTypeID type = ColorSyncTransformGetTypeID();
    if (type == _kCFRuntimeNotATypeID)
        return NULL;
    __ColorSyncTransform *t = (void *)_CFRuntimeCreateInstance(kCFAllocatorDefault, type,
                                                                sizeof(__ColorSyncTransform) - sizeof(CFRuntimeBase), NULL);
    if (t == NULL)
        return NULL;
    t->profileSequence = (CFArrayRef)CFRetain(profileSequence);
    t->intent = 0;
    for (CFIndex i = 0; i < count; i++) {
        CFDictionaryRef entry = (CFDictionaryRef)CFArrayGetValueAtIndex(profileSequence, i);
        if (entry == NULL || CFGetTypeID(entry) != CFDictionaryGetTypeID())
            goto fail;
        ColorSyncProfileRef prof = (ColorSyncProfileRef)CFDictionaryGetValue(entry, kColorSyncProfile);
        if (prof == NULL)
            goto fail;
        CFStringRef intentString = (CFStringRef)CFDictionaryGetValue(entry, kColorSyncRenderingIntent);
        CFStringRef tag = (CFStringRef)CFDictionaryGetValue(entry, kColorSyncTransformTag);
        CFDataRef data = CSProfileGetData(prof);
        if (data == NULL)
            goto fail;
        CSICCProfile *target = i == 0 ? &t->src : &t->dst;
        if (!CSICCParse(data, target))
            goto fail;
        if (i == 0)
            t->hasSrc = true;
        else
            t->hasDst = true;
        int intent = intentFromString(intentString);
        if (intentString != NULL && CFEqual(intentString, kColorSyncRenderingIntentUseProfileHeader))
            intent = intentFromHeader(target);
        if (i == 0) {
            t->intent = intent;
            bool isLUT = false, isMatrix = false;
            bool deviceSide = tag == NULL || CFEqual(tag, kColorSyncTransformDeviceToPCS);
            if (deviceSide) {
                if (!prepareSide(target, "A2B", intent, &isLUT, &t->srcLUTData, &isMatrix, &t->srcMatrixData))
                    goto fail;
                t->srcLUT = isLUT;
                t->srcMatrix = isMatrix;
            } else if (count == 1) {
                if (!prepareSide(target, "B2A", intent, &isLUT, &t->dstLUTData, &isMatrix, &t->dstMatrixData))
                    goto fail;
                t->dstLUT = isLUT;
                t->dstMatrix = isMatrix;
                t->srcPCS = true;
            }
        } else {
            bool isLUT = false, isMatrix = false;
            bool deviceSide = tag == NULL || CFEqual(tag, kColorSyncTransformPCSToDevice);
            if (deviceSide) {
                if (!prepareSide(target, "B2A", intent, &isLUT, &t->dstLUTData, &isMatrix, &t->dstMatrixData))
                    goto fail;
                t->dstLUT = isLUT;
                t->dstMatrix = isMatrix;
            }
        }
    }
    if (count == 2 && (!t->hasSrc || !t->hasDst))
        goto fail;
    if (!t->srcLUT && !t->srcMatrix && t->hasSrc && !t->srcPCS)
        goto fail;
    if (t->srcPCS && !t->dstLUT && !t->dstMatrix)
        goto fail;
    return (ColorSyncTransformRef)t;
fail:
    CFRelease(t);
    return NULL;
}

/* ---- PCS helpers ---- */

static const double kCSD50[3] = {0.9642, 1.0, 0.8249};

static double labF(double t) {
    const double epsilon = 216.0 / 24389.0;
    const double kappa = 24389.0 / 27.0;
    return t > epsilon ? cbrt(t) : (kappa * t + 16.0) / 116.0;
}

static double labFInverse(double t) {
    const double epsilon = 216.0 / 24389.0;
    const double kappa = 24389.0 / 27.0;
    double t3 = t * t * t;
    return t3 > epsilon ? t3 : (116.0 * t - 16.0) / kappa;
}

static void labToXYZ(const double lab[3], double xyz[3]) {
    double fy = (lab[0] + 16.0) / 116.0;
    double fx = fy + lab[1] / 500.0;
    double fz = fy - lab[2] / 200.0;
    xyz[0] = kCSD50[0] * labFInverse(fx);
    xyz[1] = kCSD50[1] * labFInverse(fy);
    xyz[2] = kCSD50[2] * labFInverse(fz);
}

static void xyzToLab(const double xyz[3], double lab[3]) {
    double fx = labF(xyz[0] / kCSD50[0]);
    double fy = labF(xyz[1] / kCSD50[1]);
    double fz = labF(xyz[2] / kCSD50[2]);
    lab[0] = 116.0 * fy - 16.0;
    lab[1] = 500.0 * (fx - fy);
    lab[2] = 200.0 * (fy - fz);
}

/* Decode a LUT output in PCS encoding (0..1 per channel) into real PCS units. */
static void decodePCSValues(uint32_t pcs, const double *v, int channels, double *out) {
    if (pcs == CS_SPACE_LAB) {
        out[0] = v[0] * 100.0;
        out[1] = v[1] * 255.0 - 128.0;
        out[2] = v[2] * 255.0 - 128.0;
    } else {
        for (int i = 0; i < channels; i++)
            out[i] = v[i] * 65535.0 / 32768.0;
    }
}

static void encodePCSValues(uint32_t pcs, const double *in, int channels, double *v) {
    if (pcs == CS_SPACE_LAB) {
        v[0] = in[0] / 100.0;
        v[1] = (in[1] + 128.0) / 255.0;
        v[2] = (in[2] + 128.0) / 255.0;
    } else {
        for (int i = 0; i < channels; i++)
            v[i] = in[i] * 32768.0 / 65535.0;
    }
}

/* ---- LUT evaluation ---- */

static double tableEntry(const uint8_t *table, int entryBytes, uint32_t index) {
    if (entryBytes == 1)
        return (double)table[index] / 255.0;
    return (double)((uint16_t)table[index * 2] << 8 | table[index * 2 + 1]) / 65535.0;
}

/* mft1/mft2 1D tables are channel-major: all entries of channel 0, then 1... */
static double tableEntryAt(const uint8_t *table, int entryBytes, uint32_t entryCount, int channel, uint32_t index) {
    return tableEntry(table + (size_t)channel * entryCount * entryBytes, entryBytes, index);
}

static void applyTable1D(const uint8_t *table, int entryBytes, int channels, const double *in, double *out) {
    uint32_t count = entryBytes == 1 ? 256 : 65536;
    for (int c = 0; c < channels; c++) {
        double x = in[c];
        if (x < 0)
            x = 0;
        if (x > 1)
            x = 1;
        double u = x * (double)(count - 1);
        uint32_t i = (uint32_t)u;
        if (i >= count - 1) {
            out[c] = tableEntryAt(table, entryBytes, count, c, count - 1);
            continue;
        }
        double f = u - (double)i;
        double a = tableEntryAt(table, entryBytes, count, c, i);
        double b = tableEntryAt(table, entryBytes, count, c, i + 1);
        out[c] = a + (b - a) * f;
    }
}

static void clutInterpolate(const uint8_t *clut, int inChan, int outChan, int grid, int entryBytes,
                            const double *x, double *out) {
    int lo[4], hi[4];
    double frac[4];
    int stride[4];
    stride[inChan - 1] = 1;
    for (int i = inChan - 2; i >= 0; i--)
        stride[i] = stride[i + 1] * grid;
    for (int i = 0; i < inChan; i++) {
        double v = x[i];
        if (v < 0)
            v = 0;
        if (v > 1)
            v = 1;
        double c = v * (double)(grid - 1);
        int base = (int)c;
        if (base >= grid - 1) {
            base = grid - 2 >= 0 ? grid - 2 : 0;
            frac[i] = 1;
            if (grid == 1) {
                base = 0;
                frac[i] = 0;
            }
        } else {
            frac[i] = c - (double)base;
        }
        lo[i] = base;
        hi[i] = base + 1 < grid ? base + 1 : base;
    }
    for (int j = 0; j < outChan; j++)
        out[j] = 0;
    int corners = 1 << inChan;
    for (int corner = 0; corner < corners; corner++) {
        int index = 0;
        double weight = 1.0;
        for (int i = 0; i < inChan; i++) {
            int bit = (corner >> (inChan - 1 - i)) & 1;
            index += (bit ? hi[i] : lo[i]) * stride[i];
            weight *= bit ? frac[i] : 1.0 - frac[i];
        }
        if (weight == 0)
            continue;
        const uint8_t *entry = clut + (size_t)index * outChan * entryBytes;
        for (int j = 0; j < outChan; j++)
            out[j] += weight * tableEntry(entry, entryBytes, j);
    }
}

static const uint8_t *curveSequenceElement(const uint8_t *sequence, int index) {
    const uint8_t *p = sequence;
    for (int i = 0; i < index; i++) {
        size_t size = CSCurvePayloadSize(p);
        size = (size + 3) & ~(size_t)3;
        p += size;
    }
    return p;
}

static void applyCurveSequence(const uint8_t *sequence, int channels, const double *in, double *out) {
    for (int c = 0; c < channels; c++) {
        const uint8_t *element = curveSequenceElement(sequence, c);
        CSCurve curve;
        if (CSCurveFromPayload(element, 0xFFFFFFFF, &curve))
            out[c] = CSCurveEvaluate(&curve, in[c]);
        else
            out[c] = in[c];
    }
}

static void lutEvaluate(const CSLUT *lut, const double *in, double *out) {
    switch (lut->kind) {
    case CSLUTMft1:
    case CSLUTMft2: {
        double afterInput[4];
        applyTable1D(lut->inputTables, lut->entryBytes, lut->inChan, in, afterInput);
        double clutOut[4];
        clutInterpolate(lut->clut, lut->inChan, lut->outChan, lut->grid, lut->entryBytes, afterInput, clutOut);
        applyTable1D(lut->outputTables, lut->entryBytes, lut->outChan, clutOut, out);
        break;
    }
    case CSLUTMAB: {
        double a[4], m[4], b[3];
        applyCurveSequence(lut->aCurves, lut->inChan, in, a);
        clutInterpolate(lut->clut + 1, lut->inChan, lut->outChan, lut->grid, 1, a, m);
        double m2[4];
        if (lut->mCurves)
            applyCurveSequence(lut->mCurves, lut->outChan, m, m2);
        else
            memcpy(m2, m, sizeof m2);
        double bIn[3] = {m2[0], m2[1], m2[2]};
        if (lut->hasMatrix) {
            for (int i = 0; i < 3; i++)
                bIn[i] = lut->matrix[i][0] * m2[0] + lut->matrix[i][1] * m2[1] + lut->matrix[i][2] * m2[2] + lut->matrixOffset[i];
        }
        applyCurveSequence(lut->bCurves, lut->outChan, bIn, b);
        memcpy(out, b, sizeof b);
        break;
    }
    case CSLUTMBA: {
        double b[4], m[4], a[4];
        applyCurveSequence(lut->bCurves, lut->inChan, in, b);
        double mIn[3] = {b[0], b[1], b[2]};
        if (lut->hasMatrix) {
            for (int i = 0; i < 3; i++)
                mIn[i] = lut->matrix[i][0] * b[0] + lut->matrix[i][1] * b[1] + lut->matrix[i][2] * b[2] + lut->matrixOffset[i];
        }
        if (lut->mCurves)
            applyCurveSequence(lut->mCurves, lut->outChan, mIn, m);
        else
            memcpy(m, mIn, sizeof m);
        clutInterpolate(lut->clut + 1, lut->inChan, lut->outChan, lut->grid, 1, m, a);
        applyCurveSequence(lut->aCurves, lut->outChan, a, out);
        break;
    }
    default:
        for (int i = 0; i < lut->outChan; i++)
            out[i] = in[i];
        break;
    }
}

/* ---- device <-> PCS ---- */

static void matrixToPCS(const CSMatrixProfile *mp, const double *in, double *xyz) {
    if (mp->gray) {
        double y = CSCurveEvaluate(&mp->curves[0], in[0]);
        for (int i = 0; i < 3; i++)
            xyz[i] = y * kCSD50[i];
        return;
    }
    double linear[3];
    for (int i = 0; i < 3; i++)
        linear[i] = CSCurveEvaluate(&mp->curves[i], in[i]);
    for (int i = 0; i < 3; i++)
        xyz[i] = mp->matrix[i][0] * linear[0] + mp->matrix[i][1] * linear[1] + mp->matrix[i][2] * linear[2];
}

static void pcsToMatrix(const CSMatrixProfile *mp, const double *xyz, double *out) {
    if (mp->gray) {
        double y = xyz[1];
        out[0] = CSCurveInvert(&mp->curves[0], y);
        return;
    }
    double linear[3];
    for (int i = 0; i < 3; i++)
        linear[i] = mp->inverse[i][0] * xyz[0] + mp->inverse[i][1] * xyz[1] + mp->inverse[i][2] * xyz[2];
    for (int i = 0; i < 3; i++)
        out[i] = CSCurveInvert(&mp->curves[i], linear[i]);
}

/* Device -> PCS as XYZ D50. */
static void deviceToXYZ(const __ColorSyncTransform *t, const double *in, double *xyz) {
    if (t->srcLUT) {
        double lutOut[4];
        lutEvaluate(&t->srcLUTData, in, lutOut);
        double pcs[3];
        decodePCSValues(t->src.pcs, lutOut, t->srcLUTData.outChan, pcs);
        if (t->src.pcs == CS_SPACE_LAB)
            labToXYZ(pcs, xyz);
        else
            memcpy(xyz, pcs, sizeof(double) * 3);
    } else {
        matrixToPCS(&t->srcMatrixData, in, xyz);
    }
}

/* PCS as XYZ D50 -> device. */
static void xyzToDevice(const __ColorSyncTransform *t, const double *xyz, double *out) {
    if (t->dstLUT) {
        double pcs[3] = {xyz[0], xyz[1], xyz[2]};
        if (t->dst.pcs == CS_SPACE_LAB)
            xyzToLab(xyz, pcs);
        double encoded[3];
        encodePCSValues(t->dst.pcs, pcs, 3, encoded);
        double lutOut[4];
        lutEvaluate(&t->dstLUTData, encoded, lutOut);
        memcpy(out, lutOut, sizeof(double) * (size_t)t->dstLUTData.outChan);
    } else {
        pcsToMatrix(&t->dstMatrixData, xyz, out);
    }
}

static int componentCount(const CSICCProfile *icc) {
    if (icc == NULL || !CSICCComponentCount(icc->dataSpace))
        return 3;
    return (int)CSICCComponentCount(icc->dataSpace);
}

static int alphaIndex(uint32_t layout, int components, int *pixelComponents) {
    *pixelComponents = components;
    switch (layout & kColorSyncAlphaInfoMask) {
    case kColorSyncAlphaPremultipliedLast:
    case kColorSyncAlphaLast:
        *pixelComponents = components + 1;
        return components;
    case kColorSyncAlphaPremultipliedFirst:
    case kColorSyncAlphaFirst:
        *pixelComponents = components + 1;
        return 0;
    case kColorSyncAlphaNoneSkipLast:
        *pixelComponents = components + 1;
        return -1;
    case kColorSyncAlphaNoneSkipFirst:
        *pixelComponents = components + 1;
        return -1;
    default:
        return -1;
    }
}

static double readComponent(const uint8_t *p, uint32_t depth, int index) {
    switch (depth) {
    case 2:
        return (double)p[index] / 255.0;
    case 3: {
        uint16_t v = (uint16_t)((uint16_t)p[index * 2] << 8 | p[index * 2 + 1]);
        return (double)v / 65535.0;
    }
    case 5: {
        uint32_t v = (uint32_t)p[index * 4] << 24 | (uint32_t)p[index * 4 + 1] << 16 |
                     (uint32_t)p[index * 4 + 2] << 8 | (uint32_t)p[index * 4 + 3];
        return (double)(int32_t)v / 2147483648.0;
    }
    case 7: {
        float f;
        memcpy(&f, p + index * 4, sizeof f);
        return (double)f;
    }
    default:
        return 0;
    }
}

static void writeComponent(uint8_t *p, uint32_t depth, int index, double value) {
    switch (depth) {
    case 2:
        if (value < 0)
            value = 0;
        if (value > 1)
            value = 1;
        p[index] = (uint8_t)(value * 255.0 + 0.5);
        break;
    case 3: {
        if (value < 0)
            value = 0;
        if (value > 1)
            value = 1;
        uint16_t v = (uint16_t)(value * 65535.0 + 0.5);
        p[index * 2] = (uint8_t)(v >> 8);
        p[index * 2 + 1] = (uint8_t)v;
        break;
    }
    case 5: {
        int32_t v = (int32_t)(value * 2147483648.0);
        p[index * 4] = (uint8_t)((uint32_t)v >> 24);
        p[index * 4 + 1] = (uint8_t)((uint32_t)v >> 16);
        p[index * 4 + 2] = (uint8_t)((uint32_t)v >> 8);
        p[index * 4 + 3] = (uint8_t)v;
        break;
    }
    case 7: {
        float f = (float)value;
        memcpy(p + index * 4, &f, sizeof f);
        break;
    }
    default:
        break;
    }
}

static size_t componentSize(uint32_t depth) {
    switch (depth) {
    case 2:
        return 1;
    case 3:
    case 4:
        return 2;
    case 5:
    case 7:
        return 4;
    default:
        return 0;
    }
}

bool ColorSyncTransformConvert(ColorSyncTransformRef transform, size_t width, size_t height,
                               void *dst, ColorSyncDataDepth dstDepth, ColorSyncDataLayout dstLayout, size_t dstBytesPerRow,
                               const void *src, ColorSyncDataDepth srcDepth, ColorSyncDataLayout srcLayout, size_t srcBytesPerRow,
                               CFDictionaryRef options) {
    (void)options;
    if (transform == NULL || dst == NULL || src == NULL || width == 0 || height == 0)
        return false;
    __ColorSyncTransform *t = (__ColorSyncTransform *)transform;
    size_t srcSize = componentSize(srcDepth);
    size_t dstSize = componentSize(dstDepth);
    if (srcSize == 0 || dstSize == 0)
        return false;
    int srcComponents = t->srcPCS ? 3 : (t->hasSrc ? componentCount(&t->src) : 3);
    int dstComponents = t->srcPCS ? componentCount(&t->src) : (t->hasDst ? componentCount(&t->dst) : 3);
    int srcPixelComponents = 0, dstPixelComponents = 0;
    int srcAlpha = alphaIndex(srcLayout, srcComponents, &srcPixelComponents);
    int dstAlpha = alphaIndex(dstLayout, dstComponents, &dstPixelComponents);
    size_t srcPixelSize = (size_t)srcPixelComponents * srcSize;
    size_t dstPixelSize = (size_t)dstPixelComponents * dstSize;
    if (srcBytesPerRow == 0)
        srcBytesPerRow = width * srcPixelSize;
    if (dstBytesPerRow == 0)
        dstBytesPerRow = width * dstPixelSize;
    for (size_t y = 0; y < height; y++) {
        const uint8_t *srcRow = (const uint8_t *)src + y * srcBytesPerRow;
        uint8_t *dstRow = (uint8_t *)dst + y * dstBytesPerRow;
        for (size_t x = 0; x < width; x++) {
            const uint8_t *sp = srcRow + x * srcPixelSize;
            uint8_t *dp = dstRow + x * dstPixelSize;
            double in[4], xyz[3], out[4];
            for (int c = 0; c < srcComponents; c++)
                in[c] = readComponent(sp, srcDepth, c);
            if (t->srcPCS) {
                double pcs[3];
                decodePCSValues(t->src.pcs, in, 3, pcs);
                if (t->src.pcs == CS_SPACE_LAB)
                    labToXYZ(pcs, xyz);
                else
                    memcpy(xyz, pcs, sizeof xyz);
                xyzToDevice(t, xyz, out);
            } else {
                deviceToXYZ(t, in, xyz);
                if (t->hasDst) {
                    xyzToDevice(t, xyz, out);
                } else if (t->src.pcs == CS_SPACE_LAB) {
                    double lab[3];
                    xyzToLab(xyz, lab);
                    encodePCSValues(CS_SPACE_LAB, lab, 3, out);
                } else {
                    encodePCSValues(CS_SPACE_XYZ, xyz, 3, out);
                }
            }
            for (int c = 0; c < dstComponents; c++)
                writeComponent(dp, dstDepth, c, out[c]);
            if (srcAlpha >= 0 && dstAlpha >= 0) {
                uint8_t alphaBytes[4];
                memcpy(alphaBytes, sp + srcAlpha * srcSize, srcSize);
                memcpy(dp + dstAlpha * dstSize, alphaBytes, dstSize < srcSize ? dstSize : srcSize);
            }
        }
    }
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
        CFMutableDictionaryRef info = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
                                                                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (info == NULL)
            return NULL;
        CFDictionarySetValue(info, kColorSyncTransformCreator, CFSTR("Eden ColorSync"));
        if (t->hasSrc) {
            CFStringRef space = CFStringCreateWithBytes(kCFAllocatorDefault, t->src.bytes + 16, 4, kCFStringEncodingASCII, false);
            if (space != NULL) {
                CFDictionarySetValue(info, kColorSyncTransformSrcSpace, space);
                CFRelease(space);
            }
        }
        if (t->hasDst) {
            CFStringRef space = CFStringCreateWithBytes(kCFAllocatorDefault, t->dst.bytes + 16, 4, kCFStringEncodingASCII, false);
            if (space != NULL) {
                CFDictionarySetValue(info, kColorSyncTransformDstSpace, space);
                CFRelease(space);
            }
        }
        return info;
    }
    return NULL;
}
