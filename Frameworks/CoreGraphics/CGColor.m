/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGColor.h>
#import <ColorSync/ColorSync.h>
#import <Onyx2D/O2Color.h>
#import <Onyx2D/O2ColorSpace.h>
#import <CoreFoundation/CFArray.h>
#import <CoreFoundation/CFDictionary.h>
#import <CoreFoundation/CFString.h>
#include <math.h>
#include <pthread.h>

CGColorRef CGColorRetain(CGColorRef self) {
   return O2ColorRetain(self);
}

void CGColorRelease(CGColorRef self) {
   O2ColorRelease(self);
}

CGColorRef CGColorCreate(CGColorSpaceRef colorSpace,const CGFloat *components) {
   /* Apple: components is a CGFloat (double on LP64) array.  Convert
      element-by-element; casting the pointer to O2Float* reads the low 32 bits
      of each double (1.0 -> 0.0f). */
   return O2ColorCreateWithCGFloatComponents(colorSpace,components);
}

CGColorRef CGColorCreateGenericGray(CGFloat gray,CGFloat a) {
   /* Host: the color's space is kCGColorSpaceGenericGray, not DeviceGray
      (F143 probe: csColorGray prints name=kCGColorSpaceGenericGray). */
   CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceGenericGray);
   CGColorRef result = CGColorCreate(space, (CGFloat[]){ gray, a });
   CGColorSpaceRelease(space);
   return result;
}

CGColorRef CGColorCreateGenericRGB(CGFloat r,CGFloat g,CGFloat b,CGFloat a) {
    return O2ColorCreateGenericRGBWithCGFloat(r,g,b,a);
}

CGColorRef CGColorCreateGenericCMYK(CGFloat c,CGFloat m,CGFloat y,CGFloat k,CGFloat a) {
   return O2ColorCreateGenericCMYKWithCGFloat(c,m,y,k,a);
}

CGColorRef CGColorCreateWithPattern(CGColorSpaceRef colorSpace,CGPatternRef pattern,const CGFloat *components) {
   return O2ColorCreateWithCGFloatComponentsAndPattern(colorSpace,pattern,components);
}

CGColorRef CGColorCreateCopy(CGColorRef self) {
   return O2ColorCreateCopy(self);
}

CGColorRef CGColorCreateCopyWithAlpha(CGColorRef self,CGFloat a) {
   return O2ColorCreateCopyWithAlphaCGFloat(self,a);
}

bool CGColorEqualToColor(CGColorRef self,CGColorRef other) {
   /* Host (F86): colors in different named spaces are not equal even with
      identical components (sRGB vs Generic RGB).  O2 equality is by model
      only, so also require the same space name when both spaces have one. */
   if (self != NULL && other != NULL) {
       CGColorSpaceRef s1 = CGColorGetColorSpace(self);
       CGColorSpaceRef s2 = CGColorGetColorSpace(other);
       if (s1 != s2) {
           CFStringRef n1 = s1 ? CGColorSpaceGetName(s1) : NULL;
           CFStringRef n2 = s2 ? CGColorSpaceGetName(s2) : NULL;
           if (n1 != NULL && n2 != NULL && !CFEqual(n1, n2))
               return false;
           if ((n1 == NULL) != (n2 == NULL))
               return false;
       }
   }
   return O2ColorEqualToColor(self,other);
}

CGColorSpaceRef CGColorGetColorSpace(CGColorRef self) {
   return O2ColorGetColorSpace(self);
}

size_t CGColorGetNumberOfComponents(CGColorRef self) {
   return O2ColorGetNumberOfComponents(self);
}

const CGFloat *CGColorGetComponents(CGColorRef self) {
   /* Apple returns a const CGFloat* array valid until the color is released. */
   return O2ColorGetCGFloatComponents(self);
}

CGFloat CGColorGetAlpha(CGColorRef self) {
   return O2ColorGetAlphaCGFloat(self);
}

CGPatternRef CGColorGetPattern(CGColorRef self) {
   return O2ColorGetPattern(self);
}

const CFStringRef kCGColorWhite = CFSTR("kCGColorWhite");
const CFStringRef kCGColorBlack = CFSTR("kCGColorBlack");
const CFStringRef kCGColorClear = CFSTR("kCGColorClear");

static CGColorRef sWhite, sBlack, sClear;
static pthread_once_t sOnce = PTHREAD_ONCE_INIT;

static void createConstantColors(void) {
    sWhite = O2ColorCreateGenericGrayWithCGFloat(1, 1);
    sBlack = O2ColorCreateGenericGrayWithCGFloat(0, 1);
    sClear = O2ColorCreateGenericGrayWithCGFloat(0, 0);
}

CGColorRef CGColorGetConstantColor(CFStringRef name) {
    pthread_once(&sOnce, createConstantColors);
    if (name == NULL)
        return NULL;
    if (CFEqual(name, kCGColorWhite))
        return sWhite;
    if (CFEqual(name, kCGColorBlack))
        return sBlack;
    if (CFEqual(name, kCGColorClear))
        return sClear;
    return NULL;
}

CGColorRef CGColorCreateSRGB(CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGColorRef result = CGColorCreate(space, (CGFloat[]){ r, g, b, a });
    CGColorSpaceRelease(space);
    return result;
}

CGColorRef CGColorCreateGenericGrayGamma2_2(CGFloat gray, CGFloat a) {
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceGenericGrayGamma2_2);
    CGColorRef result = CGColorCreate(space, (CGFloat[]){ gray, a });
    CGColorSpaceRelease(space);
    return result;
}

/* Host-measured: every SDR color reports headroom 1; only HDR spaces carry
   more, and ravyn has none. */
float CGColorGetContentHeadroom(CGColorRef self) {
    return self != NULL ? 1.0f : 0.0f;
}

CGColorRef CGColorCreateWithContentHeadroom(float headroom, CGColorSpaceRef space,
        CGFloat r, CGFloat g, CGFloat b, CGFloat a) {
    if (space == NULL || headroom > 1.0f)
        return NULL; /* the host rejects HDR headroom on an SDR space */
    return CGColorCreate(space, (CGFloat[]){ r, g, b, a });
}

static CFStringRef cgColorSyncIntent(CGColorRenderingIntent intent) {
    switch (intent) {
    case kCGRenderingIntentAbsoluteColorimetric:
        return kColorSyncRenderingIntentAbsolute;
    case kCGRenderingIntentRelativeColorimetric:
        return kColorSyncRenderingIntentRelative;
    case kCGRenderingIntentSaturation:
        return kColorSyncRenderingIntentSaturation;
    case kCGRenderingIntentPerceptual:
    case kCGRenderingIntentDefault:
    default:
        return kColorSyncRenderingIntentPerceptual;
    }
}

static bool cgColorSpacesMatch(CGColorSpaceRef a, CGColorSpaceRef b) {
    if (a == b)
        return true;
    if (a == NULL || b == NULL)
        return false;
    CFStringRef na = CGColorSpaceGetName(a);
    CFStringRef nb = CGColorSpaceGetName(b);
    if (na != NULL && nb != NULL)
        return CFEqual(na, nb);
    return false;
}

static bool cgConvertViaColorSync(CGColorSpaceRef srcSpace, CGColorSpaceRef dstSpace,
                                  CGColorRenderingIntent intent, const CGFloat *srcComps,
                                  size_t srcN, CGFloat *dstComps, size_t dstN) {
    if (srcN == 0 || dstN == 0 || srcN > 4 || dstN > 4)
        return false;
    CFDataRef srcICC = CGColorSpaceCopyICCData(srcSpace);
    CFDataRef dstICC = CGColorSpaceCopyICCData(dstSpace);
    if (srcICC == NULL || dstICC == NULL) {
        if (srcICC != NULL) CFRelease(srcICC);
        if (dstICC != NULL) CFRelease(dstICC);
        return false;
    }
    ColorSyncProfileRef srcProf = ColorSyncProfileCreate(srcICC, NULL);
    ColorSyncProfileRef dstProf = ColorSyncProfileCreate(dstICC, NULL);
    CFRelease(srcICC);
    CFRelease(dstICC);
    if (srcProf == NULL || dstProf == NULL) {
        if (srcProf != NULL) CFRelease(srcProf);
        if (dstProf != NULL) CFRelease(dstProf);
        return false;
    }

    CFStringRef csIntent = cgColorSyncIntent(intent);
    const void *srcKeys[3] = {kColorSyncProfile, kColorSyncRenderingIntent, kColorSyncTransformTag};
    const void *srcVals[3] = {srcProf, csIntent, kColorSyncTransformDeviceToPCS};
    CFDictionaryRef srcDict = CFDictionaryCreate(kCFAllocatorDefault, srcKeys, srcVals, 3,
                                                 &kCFTypeDictionaryKeyCallBacks,
                                                 &kCFTypeDictionaryValueCallBacks);
    const void *dstKeys[3] = {kColorSyncProfile, kColorSyncRenderingIntent, kColorSyncTransformTag};
    const void *dstVals[3] = {dstProf, csIntent, kColorSyncTransformPCSToDevice};
    CFDictionaryRef dstDict = CFDictionaryCreate(kCFAllocatorDefault, dstKeys, dstVals, 3,
                                                 &kCFTypeDictionaryKeyCallBacks,
                                                 &kCFTypeDictionaryValueCallBacks);
    CFRelease(srcProf);
    CFRelease(dstProf);
    if (srcDict == NULL || dstDict == NULL) {
        if (srcDict != NULL) CFRelease(srcDict);
        if (dstDict != NULL) CFRelease(dstDict);
        return false;
    }

    const void *seqVals[2] = {srcDict, dstDict};
    CFArrayRef seq = CFArrayCreate(kCFAllocatorDefault, seqVals, 2, &kCFTypeArrayCallBacks);
    CFRelease(srcDict);
    CFRelease(dstDict);
    if (seq == NULL)
        return false;

    ColorSyncTransformRef xform = ColorSyncTransformCreate(seq, NULL);
    CFRelease(seq);
    if (xform == NULL)
        return false;

    float srcBuf[4] = {0, 0, 0, 0};
    float dstBuf[4] = {0, 0, 0, 0};
    for (size_t i = 0; i < srcN; i++)
        srcBuf[i] = (float)srcComps[i];

    bool ok = ColorSyncTransformConvert(xform, 1, 1,
                                        dstBuf, kColorSync32BitFloat, kColorSyncAlphaNone,
                                        dstN * sizeof(float),
                                        srcBuf, kColorSync32BitFloat, kColorSyncAlphaNone,
                                        srcN * sizeof(float), NULL);
    CFRelease(xform);
    if (!ok)
        return false;
    for (size_t i = 0; i < dstN; i++)
        dstComps[i] = (CGFloat)dstBuf[i];
    return true;
}

static CGFloat cgSRGBToLinear(CGFloat v) {
    if (v <= 0.0)
        return 0.0;
    if (v <= 0.04045)
        return v / 12.92;
    return pow((v + 0.055) / 1.055, 2.4);
}

CGColorRef CGColorCreateCopyByMatchingToColorSpace(CGColorSpaceRef space,
                                                   CGColorRenderingIntent intent,
                                                   CGColorRef color,
                                                   CFDictionaryRef options) {
    (void)options;
    if (space == NULL || color == NULL)
        return NULL;

    CGColorSpaceRef srcSpace = CGColorGetColorSpace(color);
    if (srcSpace == NULL)
        return NULL;

    size_t dstN = CGColorSpaceGetNumberOfComponents(space);
    size_t srcN = CGColorSpaceGetNumberOfComponents(srcSpace);
    if (dstN == 0 || dstN > 8)
        return NULL;

    const CGFloat *srcComps = CGColorGetComponents(color);
    if (srcComps == NULL)
        return NULL;
    CGFloat alpha = CGColorGetAlpha(color);

    CGFloat outComps[9];
    memset(outComps, 0, sizeof(outComps));

    if (cgColorSpacesMatch(srcSpace, space) && srcN == dstN) {
        for (size_t i = 0; i < dstN; i++)
            outComps[i] = srcComps[i];
        outComps[dstN] = alpha;
        return CGColorCreate(space, outComps);
    }

    if (cgConvertViaColorSync(srcSpace, space, intent, srcComps, srcN, outComps, dstN)) {
        outComps[dstN] = alpha;
        return CGColorCreate(space, outComps);
    }

    /* Analytical fallback for device spaces or spaces without ICC profiles. */
    CGColorSpaceModel srcModel = CGColorSpaceGetModel(srcSpace);
    CGColorSpaceModel dstModel = CGColorSpaceGetModel(space);
    CGFloat r = 0.0, g = 0.0, b = 0.0;

    if (srcModel == kCGColorSpaceModelMonochrome && srcN >= 1) {
        r = g = b = srcComps[0];
    } else if (srcModel == kCGColorSpaceModelRGB && srcN >= 3) {
        r = srcComps[0];
        g = srcComps[1];
        b = srcComps[2];
    } else if (srcModel == kCGColorSpaceModelCMYK && srcN >= 4) {
        CGFloat k = srcComps[3];
        r = (1.0 - srcComps[0]) * (1.0 - k);
        g = (1.0 - srcComps[1]) * (1.0 - k);
        b = (1.0 - srcComps[2]) * (1.0 - k);
    } else if (srcN == dstN) {
        for (size_t i = 0; i < dstN; i++)
            outComps[i] = srcComps[i];
        outComps[dstN] = alpha;
        return CGColorCreate(space, outComps);
    } else {
        return NULL;
    }

    if (dstModel == kCGColorSpaceModelMonochrome && dstN >= 1) {
        if (fabs(r - g) < 1e-6 && fabs(g - b) < 1e-6) {
            outComps[0] = r;
        } else {
            CGFloat lum = 0.2126 * cgSRGBToLinear(r) + 0.7152 * cgSRGBToLinear(g) +
                          0.0722 * cgSRGBToLinear(b);
            if (lum < 0.0)
                lum = 0.0;
            outComps[0] = pow(lum, 1.0 / 2.2);
        }
    } else if (dstModel == kCGColorSpaceModelRGB && dstN >= 3) {
        outComps[0] = r;
        outComps[1] = g;
        outComps[2] = b;
    } else if (dstModel == kCGColorSpaceModelCMYK && dstN >= 4) {
        CGFloat maxC = fmax(r, fmax(g, b));
        CGFloat k = 1.0 - maxC;
        if (k >= 1.0 - 1e-6) {
            outComps[0] = 0.0;
            outComps[1] = 0.0;
            outComps[2] = 0.0;
            outComps[3] = 1.0;
        } else {
            outComps[0] = (1.0 - r - k) / (1.0 - k);
            outComps[1] = (1.0 - g - k) / (1.0 - k);
            outComps[2] = (1.0 - b - k) / (1.0 - k);
            outComps[3] = k;
        }
    } else {
        return NULL;
    }

    outComps[dstN] = alpha;
    return CGColorCreate(space, outComps);
}
