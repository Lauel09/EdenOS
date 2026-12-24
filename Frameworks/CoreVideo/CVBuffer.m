/* SPDX-License-Identifier: MPL-2.0 */
/* CVBuffer: the CF object shared by CoreVideo image buffers, with the
   propagated / non-propagated attachment dictionaries CoreVideo clients use
   to carry color space, clean aperture and movie timing metadata. */
#import "CVBufferInternal.h"
#import <CoreVideo/CVImageBuffer.h>

const CFStringRef kCVBufferPropagatedAttachmentsKey = CFSTR("PropagatedAttachments");
const CFStringRef kCVBufferNonPropagatedAttachmentsKey = CFSTR("NonPropagatedAttachments");
const CFStringRef kCVBufferMovieTimeKey = CFSTR("QTMovieTime");
const CFStringRef kCVBufferTimeValueKey = CFSTR("TimeValue");
const CFStringRef kCVBufferTimeScaleKey = CFSTR("TimeScale");

const CFStringRef kCVImageBufferCGColorSpaceKey = CFSTR("CGColorSpace");
const CFStringRef kCVImageBufferYCbCrMatrixKey = CFSTR("CVImageBufferYCbCrMatrix");
const CFStringRef kCVImageBufferYCbCrMatrix_ITU_R_601_4 = CFSTR("ITU_R_601_4");
const CFStringRef kCVImageBufferYCbCrMatrix_ITU_R_709_2 = CFSTR("ITU_R_709_2");
const CFStringRef kCVImageBufferYCbCrMatrix_ITU_R_2020 = CFSTR("ITU_R_2020");
const CFStringRef kCVImageBufferYCbCrMatrix_SMPTE_240M_1995 = CFSTR("SMPTE_240M_1995");

const CFStringRef kCVImageBufferColorPrimariesKey = CFSTR("CVImageBufferColorPrimaries");
const CFStringRef kCVImageBufferColorPrimaries_ITU_R_709_2 = CFSTR("ITU_R_709_2");
const CFStringRef kCVImageBufferColorPrimaries_ITU_R_2020 = CFSTR("ITU_R_2020");
const CFStringRef kCVImageBufferColorPrimaries_P3_D65 = CFSTR("P3_D65");
const CFStringRef kCVImageBufferColorPrimaries_SMPTE_C = CFSTR("SMPTE_C");
const CFStringRef kCVImageBufferColorPrimaries_DCI_P3 = CFSTR("DCI_P3");
const CFStringRef kCVImageBufferColorPrimaries_EBU_3213 = CFSTR("EBU_3213");
const CFStringRef kCVImageBufferColorPrimaries_P22 = CFSTR("P22");

const CFStringRef kCVImageBufferTransferFunctionKey = CFSTR("CVImageBufferTransferFunction");
const CFStringRef kCVImageBufferTransferFunction_ITU_R_709_2 = CFSTR("ITU_R_709_2");
const CFStringRef kCVImageBufferTransferFunction_ITU_R_2020 = CFSTR("ITU_R_2020");
const CFStringRef kCVImageBufferTransferFunction_ITU_R_2100_HLG = CFSTR("ITU_R_2100_HLG");
const CFStringRef kCVImageBufferTransferFunction_Linear = CFSTR("Linear");
const CFStringRef kCVImageBufferTransferFunction_SMPTE_240M_1995 = CFSTR("SMPTE_240M_1995");
const CFStringRef kCVImageBufferTransferFunction_SMPTE_ST_2084_PQ = CFSTR("SMPTE_ST_2084_PQ");
const CFStringRef kCVImageBufferTransferFunction_SMPTE_ST_428_1 = CFSTR("SMPTE_ST_428_1");
const CFStringRef kCVImageBufferTransferFunction_UseGamma = CFSTR("UseGamma");
const CFStringRef kCVImageBufferTransferFunction_sRGB = CFSTR("IEC_sRGB");

const CFStringRef kCVImageBufferChromaLocationTopFieldKey = CFSTR("CVImageBufferChromaLocationTopField");
const CFStringRef kCVImageBufferChromaLocationBottomFieldKey = CFSTR("CVImageBufferChromaLocationBottomField");
const CFStringRef kCVImageBufferChromaLocation_Left = CFSTR("Left");
const CFStringRef kCVImageBufferChromaLocation_Bottom = CFSTR("Bottom");
const CFStringRef kCVImageBufferChromaLocation_BottomLeft = CFSTR("BottomLeft");
const CFStringRef kCVImageBufferChromaLocation_Center = CFSTR("Center");
const CFStringRef kCVImageBufferChromaLocation_DV420 = CFSTR("DV 4:2:0");
const CFStringRef kCVImageBufferChromaLocation_Top = CFSTR("Top");
const CFStringRef kCVImageBufferChromaLocation_TopLeft = CFSTR("TopLeft");
const CFStringRef kCVImageBufferChromaSubsamplingKey = CFSTR("CVImageBufferChromaSubsampling");

const CFStringRef kCVImageBufferPixelAspectRatioKey = CFSTR("CVPixelAspectRatio");
const CFStringRef kCVImageBufferPixelAspectRatioHorizontalSpacingKey = CFSTR("HorizontalSpacing");
const CFStringRef kCVImageBufferPixelAspectRatioVerticalSpacingKey = CFSTR("VerticalSpacing");
const CFStringRef kCVImageBufferCleanApertureKey = CFSTR("CVCleanAperture");
const CFStringRef kCVImageBufferCleanApertureWidthKey = CFSTR("Width");
const CFStringRef kCVImageBufferCleanApertureHeightKey = CFSTR("Height");
const CFStringRef kCVImageBufferCleanApertureHorizontalOffsetKey = CFSTR("HorizontalOffset");
const CFStringRef kCVImageBufferCleanApertureVerticalOffsetKey = CFSTR("VerticalOffset");
const CFStringRef kCVImageBufferContentLightLevelInfoKey = CFSTR("ContentLightLevelInfo");
const CFStringRef kCVImageBufferMasteringDisplayColorVolumeKey = CFSTR("MasteringDisplayColorVolume");
const CFStringRef kCVImageBufferAmbientViewingEnvironmentKey = CFSTR("AmbientViewingEnvironment");
const CFStringRef kCVImageBufferGammaLevelKey = CFSTR("CVImageBufferGammaLevel");

CFMutableDictionaryRef CVAttachmentsForMode(CVBufferRef b, CVAttachmentMode mode, int create) {
    CVBufferStorage *s = CVStorage(b);
    int idx = mode == kCVAttachmentMode_ShouldPropagate ? 1 : 0;
    if (!s->attachments[idx] && create) {
        s->attachments[idx] = CFDictionaryCreateMutable(
            kCFAllocatorDefault, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    }
    return s->attachments[idx];
}

static void cvRemoveFromOppositeMode(CVBufferRef buffer, CFStringRef key, CVAttachmentMode mode) {
    CVBufferStorage *s = CVStorage(buffer);
    int opp = (mode == kCVAttachmentMode_ShouldPropagate) ? 0 : 1;
    if (s->attachments[opp]) {
        CFDictionaryRemoveValue(s->attachments[opp], key);
    }
}

CVBufferRef CVBufferRetain(CVBufferRef buffer) {
    if (!buffer) return NULL;
    CFRetain(buffer);
    return buffer;
}

void CVBufferRelease(CVBufferRef buffer) {
    if (buffer) CFRelease(buffer);
}

void CVBufferSetAttachment(CVBufferRef buffer, CFStringRef key, CFTypeRef value, CVAttachmentMode mode) {
    if (!buffer || !key) return;
    if (!value) {
        CVBufferRemoveAttachment(buffer, key);
        return;
    }
    cvRemoveFromOppositeMode(buffer, key, mode);
    CFMutableDictionaryRef d = CVAttachmentsForMode(buffer, mode, 1);
    if (!d) return;
    CFDictionarySetValue(d, key, value);
}

CFTypeRef CVBufferGetAttachment(CVBufferRef buffer, CFStringRef key, CVAttachmentMode *mode) {
    if (!buffer || !key) return NULL;
    CVBufferStorage *s = CVStorage(buffer);
    for (int idx = 1; idx >= 0; idx--) {
        if (!s->attachments[idx]) continue;
        CFTypeRef v = CFDictionaryGetValue(s->attachments[idx], key);
        if (v) {
            if (mode) *mode = idx ? kCVAttachmentMode_ShouldPropagate : kCVAttachmentMode_ShouldNotPropagate;
            return v;
        }
    }
    return NULL;
}

void CVBufferRemoveAttachment(CVBufferRef buffer, CFStringRef key) {
    if (!buffer || !key) return;
    CVBufferStorage *s = CVStorage(buffer);
    for (int idx = 0; idx < 2; idx++)
        if (s->attachments[idx]) CFDictionaryRemoveValue(s->attachments[idx], key);
}

void CVBufferRemoveAllAttachments(CVBufferRef buffer) {
    if (!buffer) return;
    CVBufferStorage *s = CVStorage(buffer);
    for (int idx = 0; idx < 2; idx++)
        if (s->attachments[idx]) CFDictionaryRemoveAllValues(s->attachments[idx]);
}

CFDictionaryRef CVBufferGetAttachments(CVBufferRef buffer, CVAttachmentMode mode) {
    if (!buffer) return NULL;
    return CVAttachmentsForMode(buffer, mode, 1);
}

void CVBufferSetAttachments(CVBufferRef buffer, CFDictionaryRef attachments, CVAttachmentMode mode) {
    if (!buffer || !attachments) return;
    CFMutableDictionaryRef d = CVAttachmentsForMode(buffer, mode, 1);
    if (!d) return;
    CFIndex n = CFDictionaryGetCount(attachments);
    if (n <= 0) return;
    const void **keys = malloc(sizeof(void *) * (size_t)n);
    const void **vals = malloc(sizeof(void *) * (size_t)n);
    if (!keys || !vals) { free(keys); free(vals); return; }
    CFDictionaryGetKeysAndValues(attachments, keys, vals);
    for (CFIndex i = 0; i < n; i++) {
        cvRemoveFromOppositeMode(buffer, (CFStringRef)keys[i], mode);
        CFDictionarySetValue(d, keys[i], vals[i]);
    }
    free(keys);
    free(vals);
}

CFDictionaryRef CVBufferCopyAttachments(CVBufferRef buffer, CVAttachmentMode mode) {
    CFDictionaryRef d = CVBufferGetAttachments(buffer, mode);
    return d ? CFDictionaryCreateCopy(kCFAllocatorDefault, d) : NULL;
}

CFTypeRef CVBufferCopyAttachment(CVBufferRef buffer, CFStringRef key, CVAttachmentMode *mode) {
    CFTypeRef v = CVBufferGetAttachment(buffer, key, mode);
    return v ? CFRetain(v) : NULL;
}

Boolean CVBufferHasAttachment(CVBufferRef buffer, CFStringRef key) {
    CVAttachmentMode mode;
    return CVBufferGetAttachment(buffer, key, &mode) != NULL;
}

void CVBufferPropagateAttachments(CVBufferRef source, CVBufferRef destination) {
    if (!source || !destination) return;
    CFDictionaryRef src = CVAttachmentsForMode(source, kCVAttachmentMode_ShouldPropagate, 0);
    if (!src) return;
    CFMutableDictionaryRef dst = CVAttachmentsForMode(destination, kCVAttachmentMode_ShouldPropagate, 1);
    if (!dst) return;
    CFIndex n = CFDictionaryGetCount(src);
    if (n <= 0) return;
    const void **keys = malloc(sizeof(void *) * (size_t)n);
    const void **vals = malloc(sizeof(void *) * (size_t)n);
    if (!keys || !vals) { free(keys); free(vals); return; }
    CFDictionaryGetKeysAndValues(src, keys, vals);
    for (CFIndex i = 0; i < n; i++) {
        cvRemoveFromOppositeMode(destination, (CFStringRef)keys[i], kCVAttachmentMode_ShouldPropagate);
        CFDictionarySetValue(dst, keys[i], vals[i]);
    }
    free(keys);
    free(vals);
}

static int cvDictGetDouble(CFDictionaryRef d, CFStringRef key, double *out) {
    if (!d || !key || !out) return 0;
    CFTypeRef v = CFDictionaryGetValue(d, key);
    if (!v || CFGetTypeID(v) != CFNumberGetTypeID()) return 0;
    return CFNumberGetValue((CFNumberRef)v, kCFNumberDoubleType, out) ? 1 : 0;
}

CGSize CVImageBufferGetEncodedSize(CVImageBufferRef imageBuffer) {
    CGSize s = {0, 0};
    if (!imageBuffer) return s;
    s.width = CVStorage(imageBuffer)->width;
    s.height = CVStorage(imageBuffer)->height;
    return s;
}

CGRect CVImageBufferGetCleanRect(CVImageBufferRef imageBuffer) {
    CGRect r = {{0, 0}, {0, 0}};
    if (!imageBuffer) return r;
    double encW = (double)CVStorage(imageBuffer)->width;
    double encH = (double)CVStorage(imageBuffer)->height;
    r.size.width = encW;
    r.size.height = encH;

    CFTypeRef clapObj = CVBufferGetAttachment(imageBuffer, kCVImageBufferCleanApertureKey, NULL);
    if (clapObj && CFGetTypeID(clapObj) == CFDictionaryGetTypeID()) {
        CFDictionaryRef clap = (CFDictionaryRef)clapObj;
        double cw = 0.0, ch = 0.0, cho = 0.0, cvo = 0.0;
        if (cvDictGetDouble(clap, kCVImageBufferCleanApertureWidthKey, &cw) &&
            cvDictGetDouble(clap, kCVImageBufferCleanApertureHeightKey, &ch) &&
            cw > 0.0 && ch > 0.0) {
            (void)cvDictGetDouble(clap, kCVImageBufferCleanApertureHorizontalOffsetKey, &cho);
            (void)cvDictGetDouble(clap, kCVImageBufferCleanApertureVerticalOffsetKey, &cvo);
            r.origin.x = (encW - cw) * 0.5 + cho;
            r.origin.y = (encH - ch) * 0.5 - cvo;
            r.size.width = cw;
            r.size.height = ch;
        }
    }
    return r;
}

CGSize CVImageBufferGetDisplaySize(CVImageBufferRef imageBuffer) {
    CGSize s = {0, 0};
    if (!imageBuffer) return s;
    CGRect clean = CVImageBufferGetCleanRect(imageBuffer);
    s = clean.size;

    CFTypeRef parObj = CVBufferGetAttachment(imageBuffer, kCVImageBufferPixelAspectRatioKey, NULL);
    if (parObj && CFGetTypeID(parObj) == CFDictionaryGetTypeID()) {
        CFDictionaryRef par = (CFDictionaryRef)parObj;
        double h = 0.0, v = 0.0;
        if (cvDictGetDouble(par, kCVImageBufferPixelAspectRatioHorizontalSpacingKey, &h) &&
            cvDictGetDouble(par, kCVImageBufferPixelAspectRatioVerticalSpacingKey, &v) &&
            h > 0.0 && v > 0.0) {
            s.width = s.width * (h / v);
        }
    }
    return s;
}

Boolean CVImageBufferIsFlipped(CVImageBufferRef imageBuffer) {
    (void)imageBuffer;
    return false;
}
