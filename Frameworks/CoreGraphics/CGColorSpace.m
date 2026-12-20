/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGColorSpace.h>
#import <ColorSync/ColorSync.h>
#import <Onyx2D/O2ColorSpace.h>
#import <CoreFoundation/CFString.h>
#import <CoreFoundation/CFData.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../Libraries/Libsystem/eden_unimpl.h"

/* Named system color spaces. Onyx2D has device spaces only, so each name
   maps to the device space of the same model; the name, model, component
   count and extended-range flag are the host-measured values
   (tools/tests/F41, golden/f41-cgprobe.host.txt). Colorimetry is the device
   space's, not Apple's ICC profile: recorded as a known limit in
   Docs/compat/F41.md. */

const CFStringRef kCGColorSpaceGenericGray = CFSTR("kCGColorSpaceGenericGray");
const CFStringRef kCGColorSpaceGenericRGB = CFSTR("kCGColorSpaceGenericRGB");
const CFStringRef kCGColorSpaceGenericCMYK = CFSTR("kCGColorSpaceGenericCMYK");
const CFStringRef kCGColorSpaceGenericLab = CFSTR("kCGColorSpaceGenericLab");
const CFStringRef kCGColorSpaceGenericXYZ = CFSTR("kCGColorSpaceGenericXYZ");
const CFStringRef kCGColorSpaceGenericGrayGamma2_2 = CFSTR("kCGColorSpaceGenericGrayGamma2_2");
const CFStringRef kCGColorSpaceGenericRGBLinear = CFSTR("kCGColorSpaceGenericRGBLinear");
const CFStringRef kCGColorSpaceSRGB = CFSTR("kCGColorSpaceSRGB");
const CFStringRef kCGColorSpaceDisplayP3 = CFSTR("kCGColorSpaceDisplayP3");
const CFStringRef kCGColorSpaceLinearSRGB = CFSTR("kCGColorSpaceLinearSRGB");
const CFStringRef kCGColorSpaceExtendedSRGB = CFSTR("kCGColorSpaceExtendedSRGB");
const CFStringRef kCGColorSpaceExtendedGray = CFSTR("kCGColorSpaceExtendedGray");
const CFStringRef kCGColorSpaceLinearGray = CFSTR("kCGColorSpaceLinearGray");
const CFStringRef kCGColorSpaceDisplayP3_PQ = CFSTR("kCGColorSpaceDisplayP3_PQ");
const CFStringRef kCGColorSpaceDisplayP3_HLG = CFSTR("kCGColorSpaceDisplayP3_HLG");
const CFStringRef kCGColorSpaceITUR_709 = CFSTR("kCGColorSpaceITUR_709");
const CFStringRef kCGColorSpaceITUR_2020 = CFSTR("kCGColorSpaceITUR_2020");
const CFStringRef kCGColorSpaceITUR_2020_HLG = CFSTR("kCGColorSpaceITUR_2020_HLG");
const CFStringRef kCGColorSpaceITUR_2020_PQ = CFSTR("kCGColorSpaceITUR_2020_PQ");
const CFStringRef kCGColorSpaceAdobeRGB1998 = CFSTR("kCGColorSpaceAdobeRGB1998");
const CFStringRef kCGColorSpaceDCIP3 = CFSTR("kCGColorSpaceDCIP3");
const CFStringRef kCGColorSpaceACESCGLinear = CFSTR("kCGColorSpaceACESCGLinear");
const CFStringRef kCGColorSpaceCoreMedia709 = CFSTR("kCGColorSpaceCoreMedia709");
const CFStringRef kCGColorSpaceDisplayP3_709OETF = CFSTR("kCGColorSpaceDisplayP3_709OETF");
const CFStringRef kCGColorSpaceDisplayP3_PQ_EOTF = CFSTR("kCGColorSpaceDisplayP3_PQ_EOTF");
const CFStringRef kCGColorSpaceDisplayRGB = CFSTR("kCGColorSpaceDisplayRGB");
const CFStringRef kCGColorSpaceExtendedDisplayP3 = CFSTR("kCGColorSpaceExtendedDisplayP3");
const CFStringRef kCGColorSpaceExtendedITUR_2020 = CFSTR("kCGColorSpaceExtendedITUR_2020");
const CFStringRef kCGColorSpaceExtendedLinearDisplayP3 = CFSTR("kCGColorSpaceExtendedLinearDisplayP3");
const CFStringRef kCGColorSpaceExtendedLinearGray = CFSTR("kCGColorSpaceExtendedLinearGray");
const CFStringRef kCGColorSpaceExtendedLinearITUR_2020 = CFSTR("kCGColorSpaceExtendedLinearITUR_2020");
const CFStringRef kCGColorSpaceExtendedLinearSRGB = CFSTR("kCGColorSpaceExtendedLinearSRGB");
const CFStringRef kCGColorSpaceExtendedRange = CFSTR("kCGColorSpaceExtendedRange");
const CFStringRef kCGColorSpaceGenericExtendedLinearRGB = CFSTR("kCGColorSpaceGenericExtendedLinearRGB");
const CFStringRef kCGColorSpaceGenericHDR = CFSTR("kCGColorSpaceGenericHDR");
const CFStringRef kCGColorSpaceITUR_2020_PQ_EOTF = CFSTR("kCGColorSpaceITUR_2020_PQ_EOTF");
const CFStringRef kCGColorSpaceITUR_2020_sRGBGamma = CFSTR("kCGColorSpaceITUR_2020_sRGBGamma");
const CFStringRef kCGColorSpaceITUR_2100_HLG = CFSTR("kCGColorSpaceITUR_2100_HLG");
const CFStringRef kCGColorSpaceITUR_2100_PQ = CFSTR("kCGColorSpaceITUR_2100_PQ");
const CFStringRef kCGColorSpaceITUR_709_HLG = CFSTR("kCGColorSpaceITUR_709_HLG");
const CFStringRef kCGColorSpaceITUR_709_PQ = CFSTR("kCGColorSpaceITUR_709_PQ");
const CFStringRef kCGColorSpaceLinearDisplayP3 = CFSTR("kCGColorSpaceLinearDisplayP3");
const CFStringRef kCGColorSpaceLinearITUR_2020 = CFSTR("kCGColorSpaceLinearITUR_2020");
const CFStringRef kCGColorSpacePerceptualStandardRGB = CFSTR("kCGColorSpacePerceptualStandardRGB");
const CFStringRef kCGColorSpaceROMMRGB = CFSTR("kCGColorSpaceROMMRGB");
const CFStringRef kCGColorSpaceUncalibratedCMYK = CFSTR("kCGColorSpaceUncalibratedCMYK");
const CFStringRef kCGColorSpaceUncalibratedGray = CFSTR("kCGColorSpaceUncalibratedGray");
const CFStringRef kCGColorSpaceUncalibratedRGB = CFSTR("kCGColorSpaceUncalibratedRGB");
const CFStringRef kCGColorSpace_Attachment_ICC_Data = CFSTR("kCGColorSpace_Attachment_ICC_Data");
const CFStringRef kCGColorSpaceAttachment_CICP_data = CFSTR("kCGColorSpaceAttachment_CICP_data");

/* A space of a model Onyx2D has no creator for (Lab, XYZ). The model is
   what CGColorSpaceGetModel and the conversion code read. */
@interface CGColorSpace_extra : O2ColorSpace
- (id)initWithModel:(O2ColorSpaceModel)model;
@end

@implementation CGColorSpace_extra
- (id)initWithModel:(O2ColorSpaceModel)model {
    self = [super init];
    if (self)
        _type = model;
    return self;
}
@end

/* Pattern spaces keep their base space: the host reports the base's
   component count and returns it from CGColorSpaceGetBaseColorSpace. */
@interface CGColorSpace_pattern : O2ColorSpace {
    O2ColorSpaceRef _base;
}
- (id)initWithBaseSpace:(O2ColorSpaceRef)base;
- (O2ColorSpaceRef)baseColorSpace;
@end

@implementation CGColorSpace_pattern
- (id)initWithBaseSpace:(O2ColorSpaceRef)base {
    self = [super init];
    if (self) {
        _type = kO2ColorSpaceModelPattern;
        _base = base;
    }
    return self;
}
- (void)dealloc {
    O2ColorSpaceRelease(_base);
    [super dealloc];
}
- (O2ColorSpaceRef)baseColorSpace {
    return _base;
}
@end

/* A matrix/transfer-function variant of a named space: extended range,
   linearized, or both. Family members and their names are host-measured
   (tools/tests/F48 golden); operations on spaces outside a family return
   NULL, which is what the host does for device and special spaces. */
@interface CGColorSpace_variant : O2ColorSpace {
    O2ColorSpaceRef _base;
    CFStringRef _name;
    const char *_nameCString;
    const char *_standardName;
    BOOL _extended;
    BOOL _linearized;
}
- (id)initWithBase:(O2ColorSpaceRef)base extended:(BOOL)extended linearized:(BOOL)linearized
              name:(const char *)name standardName:(const char *)standard;
- (O2ColorSpaceRef)baseSpace;
- (CFStringRef)variantName;
- (const char *)nameCString;
- (const char *)standardNameCString;
- (BOOL)isExtended;
- (BOOL)isLinearized;
@end

@implementation CGColorSpace_variant
- (id)initWithBase:(O2ColorSpaceRef)base extended:(BOOL)extended linearized:(BOOL)linearized
              name:(const char *)name standardName:(const char *)standard {
    self = [super init];
    if (self) {
        _type = O2ColorSpaceGetModel(base);
        _base = O2ColorSpaceRetain(base);
        _extended = extended;
        _linearized = linearized;
        _nameCString = name;
        _standardName = standard;
        _name = name != NULL ? CFStringCreateWithCString(NULL, name, kCFStringEncodingUTF8) : NULL;
        O2ColorSpaceProfile profile = O2ColorSpaceGetProfile(base);
        if (linearized) {
            switch (profile) {
            case kO2ColorSpaceProfileSRGB: profile = kO2ColorSpaceProfileLinearSRGB; break;
            case kO2ColorSpaceProfileDisplayP3: profile = kO2ColorSpaceProfileLinearDisplayP3; break;
            case kO2ColorSpaceProfileGray: profile = kO2ColorSpaceProfileLinearGray; break;
            default: break;
            }
        }
        O2ColorSpaceSetProfile(self, profile);
    }
    return self;
}
- (void)dealloc {
    O2ColorSpaceRelease(_base);
    if (_name != NULL)
        CFRelease(_name);
    [super dealloc];
}
- (O2ColorSpaceRef)baseSpace { return _base; }
- (CFStringRef)variantName { return _name; }
- (const char *)nameCString { return _nameCString; }
- (const char *)standardNameCString { return _standardName; }
- (BOOL)isExtended { return _extended; }
- (BOOL)isLinearized { return _linearized; }
@end

/* An ICC-based space keeps the profile bytes: CopyICCData returns them
   unchanged and the property list round trip is the data itself. The model
   comes from the ICC header color space signature. */
@interface CGColorSpace_icc : O2ColorSpace {
    CFDataRef _data;
    size_t _ncomp;
    CGFloat *_range;
    O2ColorSpaceRef _alt;
    BOOL _extended;
}
- (id)initWithData:(CFDataRef)data model:(O2ColorSpaceModel)model components:(size_t)n
             range:(const CGFloat *)range alternate:(O2ColorSpaceRef)alt;
- (CFDataRef)iccData;
- (BOOL)isExtended;
- (void)setExtended:(BOOL)extended;
@end

@implementation CGColorSpace_icc
- (id)initWithData:(CFDataRef)data model:(O2ColorSpaceModel)model components:(size_t)n
             range:(const CGFloat *)range alternate:(O2ColorSpaceRef)alt {
    self = [super init];
    if (self) {
        _type = model;
        _data = (CFDataRef)CFRetain(data);
        _ncomp = n;
        _extended = NO;
        if (range != NULL && n > 0) {
            _range = (CGFloat *)malloc(sizeof(CGFloat) * 2 * n);
            if (_range != NULL)
                memcpy(_range, range, sizeof(CGFloat) * 2 * n);
        }
        _alt = alt != NULL ? O2ColorSpaceRetain(alt) : NULL;
    }
    return self;
}
- (void)dealloc {
    if (_data != NULL)
        CFRelease(_data);
    free(_range);
    if (_alt != NULL)
        O2ColorSpaceRelease(_alt);
    [super dealloc];
}
- (CFDataRef)iccData { return _data; }
- (BOOL)isExtended { return _extended; }
- (void)setExtended:(BOOL)extended { _extended = extended; }
@end

/* ICC.1 header facts: profile size at offset 0, 'acsp' at 36, color space
   signature at 16. Returns the model, -1 for invalid data, -2 for a valid
   profile whose signature this build does not handle. */
static int iccModel(CFDataRef data, size_t *components) {
    if (data == NULL || CFGetTypeID(data) != CFDataGetTypeID())
        return -1;
    CFIndex length = CFDataGetLength(data);
    const UInt8 *bytes = CFDataGetBytePtr(data);
    if (length < 128)
        return -1;
    uint32_t size = ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
                    ((uint32_t)bytes[2] << 8) | bytes[3];
    if (size < 128 || (uint64_t)size > (uint64_t)length)
        return -1;
    if (memcmp(bytes + 36, "acsp", 4) != 0)
        return -1;
    if (memcmp(bytes + 16, "GRAY", 4) == 0) { *components = 1; return kO2ColorSpaceModelMonochrome; }
    if (memcmp(bytes + 16, "RGB ", 4) == 0) { *components = 3; return kO2ColorSpaceModelRGB; }
    if (memcmp(bytes + 16, "CMYK", 4) == 0) { *components = 4; return kO2ColorSpaceModelCMYK; }
    if (memcmp(bytes + 16, "Lab ", 4) == 0) { *components = 3; return kO2ColorSpaceModelLab; }
    if (memcmp(bytes + 16, "XYZ ", 4) == 0) { *components = 3; return kO2ColorSpaceModelXYZ; }
    return -2;
}

typedef struct {
    const CFStringRef *key;
    const char *name;
    int model;
    int comps;
    bool extended;
    bool hdr;
    bool hlg;
    bool pq;
    bool wide;
    bool itur;
    CGColorSpaceRef space;
} CGNamedSpace;

/* Flags are host-measured per name (tools/tests/F48 golden). */
static CGNamedSpace sNamed[] = {
    {&kCGColorSpaceGenericGray, "kCGColorSpaceGenericGray", 0, 1, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceGenericRGB, "kCGColorSpaceGenericRGB", 1, 3, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceGenericCMYK, "kCGColorSpaceGenericCMYK", 2, 4, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceGenericLab, "kCGColorSpaceGenericLab", 3, 3, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceGenericXYZ, "kCGColorSpaceGenericXYZ", 7, 3, true, false, false, false, false, false, NULL},
    {&kCGColorSpaceGenericGrayGamma2_2, "kCGColorSpaceGenericGrayGamma2_2", 0, 1, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceGenericRGBLinear, "kCGColorSpaceGenericRGBLinear", 1, 3, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceSRGB, "kCGColorSpaceSRGB", 1, 3, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceDisplayP3, "kCGColorSpaceDisplayP3", 1, 3, false, false, false, false, true, false, NULL},
    {&kCGColorSpaceLinearSRGB, "kCGColorSpaceLinearSRGB", 1, 3, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceExtendedSRGB, "kCGColorSpaceExtendedSRGB", 1, 3, true, false, false, false, true, false, NULL},
    {&kCGColorSpaceExtendedGray, "kCGColorSpaceExtendedGray", 0, 1, true, false, false, false, false, false, NULL},
    {&kCGColorSpaceLinearGray, "kCGColorSpaceLinearGray", 0, 1, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceDisplayP3_PQ, "kCGColorSpaceDisplayP3_PQ", 1, 3, false, true, false, true, true, true, NULL},
    {&kCGColorSpaceDisplayP3_HLG, "kCGColorSpaceDisplayP3_HLG", 1, 3, false, true, true, false, true, true, NULL},
    {&kCGColorSpaceITUR_709, "kCGColorSpaceITUR_709", 1, 3, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceITUR_2020, "kCGColorSpaceITUR_2020", 1, 3, false, false, false, false, true, false, NULL},
    {&kCGColorSpaceITUR_2020_HLG, "kCGColorSpaceITUR_2100_HLG", 1, 3, false, true, true, false, true, true, NULL},
    {&kCGColorSpaceITUR_2020_PQ, "kCGColorSpaceITUR_2100_PQ", 1, 3, false, true, false, true, true, true, NULL},
    {&kCGColorSpaceAdobeRGB1998, "kCGColorSpaceAdobeRGB1998", 1, 3, false, false, false, false, true, false, NULL},
    {&kCGColorSpaceDCIP3, "kCGColorSpaceDCIP3", 1, 3, false, false, false, false, true, false, NULL},
    {&kCGColorSpaceACESCGLinear, "kCGColorSpaceACESCGLinear", 1, 3, false, false, false, false, true, false, NULL},
    {&kCGColorSpaceCoreMedia709, "kCGColorSpaceCoreMedia709", 1, 3, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceDisplayP3_709OETF, "kCGColorSpaceDisplayP3_709OETF", 1, 3, false, false, false, false, true, false, NULL},
    {&kCGColorSpaceGenericHDR, "kCGColorSpaceGenericExtendedLinearRGB", 1, 3, true, false, false, false, true, false, NULL},
    {&kCGColorSpaceITUR_2020_sRGBGamma, "kCGColorSpaceITUR_2020_sRGBGamma", 1, 3, false, false, false, false, true, false, NULL},
    {&kCGColorSpaceITUR_709_HLG, "kCGColorSpaceITUR_709_HLG", 1, 3, false, true, true, false, false, true, NULL},
    {&kCGColorSpaceITUR_709_PQ, "kCGColorSpaceITUR_709_PQ", 1, 3, false, true, false, true, false, true, NULL},
    {&kCGColorSpacePerceptualStandardRGB, "kCGColorSpacePerceptualStandardRGB", 1, 3, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceROMMRGB, "kCGColorSpaceROMMRGB", 1, 3, false, false, false, false, true, false, NULL},
    {&kCGColorSpaceUncalibratedCMYK, "kCGColorSpaceUncalibratedCMYK", 2, 4, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceUncalibratedGray, "kCGColorSpaceUncalibratedGray", 0, 1, false, false, false, false, false, false, NULL},
    {&kCGColorSpaceUncalibratedRGB, "kCGColorSpaceUncalibratedRGB", 1, 3, false, false, false, false, false, false, NULL},
};

#define CG_NAMED_COUNT (sizeof sNamed / sizeof sNamed[0])

/* Colorimetry of the named spaces Onyx2D can convert between. Names whose
   transfer function is not sRGB's (PQ/HLG/709/...) stay unknown. */
static O2ColorSpaceProfile colorProfileForName(const char *name) {
    if (strcmp(name, "kCGColorSpaceSRGB") == 0 || strcmp(name, "kCGColorSpaceExtendedSRGB") == 0)
        return kO2ColorSpaceProfileSRGB;
    if (strcmp(name, "kCGColorSpaceDisplayP3") == 0 || strcmp(name, "kCGColorSpaceExtendedDisplayP3") == 0)
        return kO2ColorSpaceProfileDisplayP3;
    if (strcmp(name, "kCGColorSpaceLinearSRGB") == 0 || strcmp(name, "kCGColorSpaceExtendedLinearSRGB") == 0)
        return kO2ColorSpaceProfileLinearSRGB;
    if (strcmp(name, "kCGColorSpaceLinearDisplayP3") == 0 || strcmp(name, "kCGColorSpaceExtendedLinearDisplayP3") == 0)
        return kO2ColorSpaceProfileLinearDisplayP3;
    if (strcmp(name, "kCGColorSpaceGenericGrayGamma2_2") == 0)
        return kO2ColorSpaceProfileGrayGamma22;
    if (strcmp(name, "kCGColorSpaceGenericGray") == 0 ||
        strcmp(name, "kCGColorSpaceExtendedGray") == 0)
        return kO2ColorSpaceProfileGray;
    if (strcmp(name, "kCGColorSpaceDeviceRGB") == 0)
        return kO2ColorSpaceProfileSRGB;
    if (strcmp(name, "kCGColorSpaceDeviceGray") == 0)
        return kO2ColorSpaceProfileGray;
    if (strcmp(name, "kCGColorSpaceLinearGray") == 0 || strcmp(name, "kCGColorSpaceExtendedLinearGray") == 0)
        return kO2ColorSpaceProfileLinearGray;
    return kO2ColorSpaceProfileUnknown;
}

static pthread_once_t sOnce = PTHREAD_ONCE_INIT;

static void createNamedSpaces(void) {
    for (size_t i = 0; i < CG_NAMED_COUNT; i++) {
        switch (sNamed[i].model) {
        case 0:
            sNamed[i].space = O2ColorSpaceCreateDeviceGray();
            break;
        case 1:
            sNamed[i].space = O2ColorSpaceCreateDeviceRGB();
            break;
        case 2:
            sNamed[i].space = O2ColorSpaceCreateDeviceCMYK();
            break;
        default:
            sNamed[i].space = [[CGColorSpace_extra alloc] initWithModel:(O2ColorSpaceModel)sNamed[i].model];
            break;
        }
        O2ColorSpaceSetProfile(sNamed[i].space, colorProfileForName(sNamed[i].name));
    }
}

static CGNamedSpace *namedEntry(CGColorSpaceRef space) {
    pthread_once(&sOnce, createNamedSpaces);
    for (size_t i = 0; i < CG_NAMED_COUNT; i++)
        if (sNamed[i].space == space)
            return &sNamed[i];
    return NULL;
}

typedef struct {
    const char *base;
    const char *linear;
    const char *extended;
    const char *extendedLinear;
} CGFamily;

static const CGFamily sFamilies[] = {
    {"kCGColorSpaceSRGB", "kCGColorSpaceLinearSRGB", "kCGColorSpaceExtendedSRGB", "kCGColorSpaceExtendedLinearSRGB"},
    {"kCGColorSpaceDisplayP3", "kCGColorSpaceLinearDisplayP3", "kCGColorSpaceExtendedDisplayP3", "kCGColorSpaceExtendedLinearDisplayP3"},
    {"kCGColorSpaceITUR_2020", "kCGColorSpaceLinearITUR_2020", "kCGColorSpaceExtendedITUR_2020", "kCGColorSpaceExtendedLinearITUR_2020"},
    {"kCGColorSpaceDisplayP3_PQ", "kCGColorSpaceLinearDisplayP3", NULL, "kCGColorSpaceExtendedLinearDisplayP3"},
    {"kCGColorSpaceDisplayP3_HLG", "kCGColorSpaceLinearDisplayP3", NULL, "kCGColorSpaceExtendedLinearDisplayP3"},
    {"kCGColorSpaceGenericGrayGamma2_2", "kCGColorSpaceLinearGray", "kCGColorSpaceExtendedGray", "kCGColorSpaceExtendedLinearGray"},
    {"kCGColorSpaceGenericGray", NULL, NULL, NULL},
    {"kCGColorSpaceAdobeRGB1998", NULL, NULL, NULL},
    {"kCGColorSpaceDCIP3", NULL, NULL, NULL},
    {"kCGColorSpaceGenericRGBLinear", NULL, NULL, NULL},
};

static const char *spaceNameCString(CGColorSpaceRef space) {
    if (space == NULL)
        return NULL;
    if ([space isKindOfClass:[CGColorSpace_variant class]])
        return [(CGColorSpace_variant *)space nameCString];
    CGNamedSpace *entry = namedEntry(space);
    return entry != NULL ? entry->name : NULL;
}

static const CGFamily *familyFor(CGColorSpaceRef space) {
    const char *name = spaceNameCString(space);
    if (name == NULL)
        return NULL;
    for (size_t i = 0; i < sizeof sFamilies / sizeof sFamilies[0]; i++) {
        const CGFamily *f = &sFamilies[i];
        if ((f->base != NULL && strcmp(name, f->base) == 0) ||
            (f->linear != NULL && strcmp(name, f->linear) == 0) ||
            (f->extended != NULL && strcmp(name, f->extended) == 0) ||
            (f->extendedLinear != NULL && strcmp(name, f->extendedLinear) == 0))
            return f;
    }
    return NULL;
}

static int familyRole(const CGFamily *f, const char *name) {
    if (f->extendedLinear != NULL && strcmp(name, f->extendedLinear) == 0)
        return 3;
    if (f->extended != NULL && strcmp(name, f->extended) == 0)
        return 2;
    if (f->linear != NULL && strcmp(name, f->linear) == 0)
        return 1;
    return 0;
}

static CGColorSpaceRef variantCreate(CGColorSpaceRef space, BOOL extended, BOOL linearized) {
    if (space == NULL)
        return NULL;
    const CGFamily *f = familyFor(space);
    if (f == NULL)
        return NULL;
    if (extended && !linearized && CGColorSpaceIsHDR(space))
        return NULL;
    int role = familyRole(f, spaceNameCString(space));
    const char *name = NULL;
    if (extended && linearized)
        name = f->extendedLinear;
    else if (extended)
        name = (role == 0 || role == 2) ? f->extended : f->extendedLinear;
    else if (linearized)
        name = (role == 2 || role == 3) ? f->extendedLinear : f->linear;
    BOOL ext = extended || (linearized && (role == 2 || role == 3));
    return [[CGColorSpace_variant alloc] initWithBase:space extended:ext linearized:linearized
                                                 name:name standardName:f->base];
}

static CFStringRef deviceName(CGColorSpaceRef space) {
    if ([space isKindOfClass:[CGColorSpace_extra class]] ||
        [space isKindOfClass:[CGColorSpace_icc class]])
        return NULL;
    /* Calibrated/Lab/DeviceN spaces have no name on the host (F86 measured:
       CGColorSpaceCreateCalibratedGray/RGB names are (null)), even though
       their models match the device models. */
    if ([space isKindOfClass:[O2ColorSpace_calibrated class]] ||
        [space isKindOfClass:[O2ColorSpace_lab class]] ||
        [space isKindOfClass:[O2ColorSpace_DeviceN class]] ||
        [space isKindOfClass:[O2ColorSpace_indexed class]])
        return NULL;
    switch (O2ColorSpaceGetModel(space)) {
    case 0:
        return CFSTR("kCGColorSpaceDeviceGray");
    case 1:
        return CFSTR("kCGColorSpaceDeviceRGB");
    case 2:
        return CFSTR("kCGColorSpaceDeviceCMYK");
    case 6: /* kCGColorSpaceModelPattern: SDK names (host-measured, F86) */
        return [space baseColorSpace] != nil ? CFSTR("kCGColorSpacePattern")
                                             : CFSTR("kCGColorSpaceColoredPattern");
    default:
        return NULL;
    }
}

CGColorSpaceRef CGColorSpaceRetain(CGColorSpaceRef colorSpace) {
   return O2ColorSpaceRetain(colorSpace);
}

void CGColorSpaceRelease(CGColorSpaceRef colorSpace) {
   O2ColorSpaceRelease(colorSpace);
}

CGColorSpaceRef CGColorSpaceCreateDeviceRGB() {
   return O2ColorSpaceCreateDeviceRGB();
}

CGColorSpaceRef CGColorSpaceCreateDeviceGray() {
   return O2ColorSpaceCreateDeviceGray();
}

CGColorSpaceRef CGColorSpaceCreateDeviceCMYK() {
   return O2ColorSpaceCreateDeviceCMYK();
}

CGColorSpaceRef CGColorSpaceCreatePattern(CGColorSpaceRef baseSpace) {
   return [[CGColorSpace_pattern alloc] initWithBaseSpace:baseSpace];
}

static CGColorSpaceRef namedFromCString(const char *name);

typedef struct {
    const CFStringRef *key;
    const char *canonical;
} CGAlias;

static const CGAlias sAliases[] = {
    {&kCGColorSpaceDisplayRGB, "kCGColorSpaceSRGB"},
    {&kCGColorSpaceDisplayP3_PQ_EOTF, "kCGColorSpaceDisplayP3_PQ"},
    {&kCGColorSpaceITUR_2020_PQ_EOTF, "kCGColorSpaceITUR_2020_PQ"},
    {&kCGColorSpaceITUR_2100_HLG, "kCGColorSpaceITUR_2020_HLG"},
    {&kCGColorSpaceITUR_2100_PQ, "kCGColorSpaceITUR_2020_PQ"},
};

static CGColorSpaceRef createFamilyVariant(const char *name) {
    for (size_t i = 0; i < sizeof sFamilies / sizeof sFamilies[0]; i++) {
        const CGFamily *f = &sFamilies[i];
        BOOL extended = NO, linearized = NO;

        if (f->linear != NULL && strcmp(name, f->linear) == 0)
            linearized = YES;
        else if (f->extended != NULL && strcmp(name, f->extended) == 0)
            extended = YES;
        else if (f->extendedLinear != NULL && strcmp(name, f->extendedLinear) == 0)
            extended = linearized = YES;
        else
            continue;
        CGColorSpaceRef base = namedFromCString(f->base);
        CGColorSpaceRef result = variantCreate(base, extended, linearized);
        if (base != NULL)
            O2ColorSpaceRelease(base);
        return result;
    }
    return NULL;
}

CGColorSpaceRef CGColorSpaceCreateWithName(CFStringRef name) {
    if (name == NULL)
        return NULL;
    pthread_once(&sOnce, createNamedSpaces);
    for (size_t i = 0; i < CG_NAMED_COUNT; i++)
        if (CFEqual(name, *sNamed[i].key))
            return O2ColorSpaceRetain(sNamed[i].space);
    for (size_t i = 0; i < sizeof sAliases / sizeof sAliases[0]; i++)
        if (CFEqual(name, *sAliases[i].key))
            return namedFromCString(sAliases[i].canonical);
    char buffer[256];
    if (CFStringGetCString(name, buffer, sizeof buffer, kCFStringEncodingUTF8))
        return createFamilyVariant(buffer);
    return NULL;
}

CFStringRef CGColorSpaceCopyName(CGColorSpaceRef self) {
    if (self != NULL && [self isKindOfClass:[CGColorSpace_variant class]]) {
        CFStringRef name = [(CGColorSpace_variant *)self variantName];
        return name != NULL ? (CFStringRef)CFRetain(name) : NULL;
    }
    CGNamedSpace *entry = namedEntry(self);
    if (entry != NULL)
        return CFStringCreateWithCString(NULL, entry->name, kCFStringEncodingUTF8);
    CFStringRef name = deviceName(self);
    return name != NULL ? (CFStringRef)CFRetain(name) : NULL;
}

CFStringRef CGColorSpaceGetName(CGColorSpaceRef self) {
    if (self == NULL)
        return NULL;
    if ([self isKindOfClass:[CGColorSpace_variant class]])
        return [(CGColorSpace_variant *)self variantName];
    CGNamedSpace *entry = namedEntry(self);
    if (entry != NULL)
        return CFStringCreateWithCString(NULL, entry->name, kCFStringEncodingUTF8);
    return deviceName(self);
}

CGColorSpaceRef CGColorSpaceCreateIndexed(CGColorSpaceRef baseSpace, size_t lastIndex, const unsigned char *colorTable) {
    if (baseSpace == NULL || colorTable == NULL)
        return NULL;
    return [[O2ColorSpace_indexed alloc] initWithColorSpace:baseSpace hival:(unsigned)lastIndex bytes:colorTable];
}

size_t CGColorSpaceGetColorTableCount(CGColorSpaceRef space) {
    if (space == NULL || O2ColorSpaceGetModel(space) != kO2ColorSpaceModelIndexed)
        return 0;
    return (size_t)[(O2ColorSpace_indexed *)space hival] + 1;
}

void CGColorSpaceGetColorTable(CGColorSpaceRef space, uint8_t *table) {
    if (space == NULL || table == NULL || O2ColorSpaceGetModel(space) != kO2ColorSpaceModelIndexed)
        return;
    O2ColorSpace_indexed *indexed = (O2ColorSpace_indexed *)space;
    unsigned components = (unsigned)O2ColorSpaceGetNumberOfComponents([indexed baseColorSpace]);
    memcpy(table, [indexed paletteBytes], components * ([indexed hival] + 1));
}

CGColorSpaceRef CGColorSpaceGetBaseColorSpace(CGColorSpaceRef space) {
    if (space == NULL)
        return NULL;
    if (O2ColorSpaceGetModel(space) == kO2ColorSpaceModelPattern)
        return [(CGColorSpace_pattern *)space baseColorSpace];
    if (O2ColorSpaceGetModel(space) != kO2ColorSpaceModelIndexed)
        return NULL;
    return [(O2ColorSpace_indexed *)space baseColorSpace];
}

CGColorSpaceRef CGColorSpaceCopyBaseColorSpace(CGColorSpaceRef space) {
    CGColorSpaceRef base = CGColorSpaceGetBaseColorSpace(space);
    return base != NULL ? O2ColorSpaceRetain(base) : NULL;
}

CGColorSpaceModel CGColorSpaceGetModel(CGColorSpaceRef self) {
    CGNamedSpace *entry;
    if (self == NULL)
        return kCGColorSpaceModelUnknown;
    entry = namedEntry(self);
    if (entry != NULL)
        return (CGColorSpaceModel)entry->model;
    return O2ColorSpaceGetModel(self);
}

size_t CGColorSpaceGetNumberOfComponents(CGColorSpaceRef self) {
    CGNamedSpace *entry;
    if (self == NULL)
        return 0;
    entry = namedEntry(self);
    if (entry != NULL)
        return (size_t)entry->comps;
    if (self != NULL && O2ColorSpaceGetModel(self) == kO2ColorSpaceModelPattern) {
        O2ColorSpaceRef base = [(CGColorSpace_pattern *)self baseColorSpace];
        return base != NULL ? O2ColorSpaceGetNumberOfComponents(base) : 0;
    }
    return O2ColorSpaceGetNumberOfComponents(self);
}

bool CGColorSpaceUsesExtendedRange(CGColorSpaceRef self) {
    if (self != NULL && [self isKindOfClass:[CGColorSpace_variant class]])
        return [(CGColorSpace_variant *)self isExtended];
    if (self != NULL && [self isKindOfClass:[CGColorSpace_icc class]])
        return [(CGColorSpace_icc *)self isExtended];
    CGNamedSpace *entry = namedEntry(self);
    return entry != NULL ? entry->extended : false;
}

bool CGColorSpaceSupportsOutput(CGColorSpaceRef self) {
    if (self == NULL)
        return false;
    O2ColorSpaceModel model = O2ColorSpaceGetModel(self);
    return model != kO2ColorSpaceModelPattern && model != kO2ColorSpaceModelIndexed;
}

/* Matrix/transfer flags. Named values are host-measured; variants inherit
   their base's flags unless linearizing drops the transfer function. */
bool CGColorSpaceIsHDR(CGColorSpaceRef self) {
    if (self != NULL && [self isKindOfClass:[CGColorSpace_variant class]]) {
        CGColorSpace_variant *v = (CGColorSpace_variant *)self;
        return [v isLinearized] ? false : CGColorSpaceIsHDR([v baseSpace]);
    }
    CGNamedSpace *entry = namedEntry(self);
    return entry != NULL && entry->hdr;
}

bool CGColorSpaceIsHLGBased(CGColorSpaceRef self) {
    if (self != NULL && [self isKindOfClass:[CGColorSpace_variant class]]) {
        CGColorSpace_variant *v = (CGColorSpace_variant *)self;
        return [v isLinearized] ? false : CGColorSpaceIsHLGBased([v baseSpace]);
    }
    CGNamedSpace *entry = namedEntry(self);
    return entry != NULL && entry->hlg;
}

bool CGColorSpaceIsPQBased(CGColorSpaceRef self) {
    if (self != NULL && [self isKindOfClass:[CGColorSpace_variant class]]) {
        CGColorSpace_variant *v = (CGColorSpace_variant *)self;
        return [v isLinearized] ? false : CGColorSpaceIsPQBased([v baseSpace]);
    }
    CGNamedSpace *entry = namedEntry(self);
    return entry != NULL && entry->pq;
}

bool CGColorSpaceUsesITUR_2100TF(CGColorSpaceRef self) {
    if (self != NULL && [self isKindOfClass:[CGColorSpace_variant class]]) {
        CGColorSpace_variant *v = (CGColorSpace_variant *)self;
        return [v isLinearized] ? false : CGColorSpaceUsesITUR_2100TF([v baseSpace]);
    }
    CGNamedSpace *entry = namedEntry(self);
    return entry != NULL && entry->itur;
}

bool CGColorSpaceIsWideGamutRGB(CGColorSpaceRef self) {
    if (self != NULL && [self isKindOfClass:[CGColorSpace_variant class]]) {
        CGColorSpace_variant *v = (CGColorSpace_variant *)self;
        if (O2ColorSpaceGetModel(self) != kO2ColorSpaceModelRGB)
            return false;
        return [v isExtended] || CGColorSpaceIsWideGamutRGB([v baseSpace]);
    }
    CGNamedSpace *entry = namedEntry(self);
    return entry != NULL && entry->wide;
}

CGColorSpaceRef CGColorSpaceCreateCalibratedGray(const CGFloat whitePoint[3], const CGFloat blackPoint[3], CGFloat gamma) {
    /* Apple stores the colorimetry; conversion uses it (Onyx2D calibrated
       space, F86).  CGFloat (double) arrays convert elementwise to O2Float. */
    O2Float w[3], b[3];
    for (int i = 0; i < 3; i++) { w[i] = (O2Float)(whitePoint ? whitePoint[i] : 0); b[i] = (O2Float)(blackPoint ? blackPoint[i] : 0); }
    return O2ColorSpaceCreateCalibratedGray(w, b, (O2Float)gamma);
}

CGColorSpaceRef CGColorSpaceCreateCalibratedRGB(const CGFloat whitePoint[3], const CGFloat blackPoint[3], const CGFloat gamma[3], const CGFloat matrix[9]) {
    O2Float w[3], b[3], g[3], m[9];
    for (int i = 0; i < 3; i++) {
        w[i] = (O2Float)(whitePoint ? whitePoint[i] : 0);
        b[i] = (O2Float)(blackPoint ? blackPoint[i] : 0);
        g[i] = (O2Float)(gamma ? gamma[i] : 0);
    }
    for (int i = 0; i < 9; i++) m[i] = (O2Float)(matrix ? matrix[i] : 0);
    return O2ColorSpaceCreateCalibratedRGB(w, b, g, m);
}

CGColorSpaceRef CGColorSpaceCreateLab(const CGFloat whitePoint[3], const CGFloat blackPoint[3], const CGFloat range[4]) {
    O2Float w[3], b[3], r[4];
    for (int i = 0; i < 3; i++) { w[i] = (O2Float)(whitePoint ? whitePoint[i] : 0); b[i] = (O2Float)(blackPoint ? blackPoint[i] : 0); }
    for (int i = 0; i < 4; i++) r[i] = (O2Float)(range ? range[i] : 0);
    return O2ColorSpaceCreateLab(w, b, r);
}

static CGColorSpaceRef namedFromCString(const char *name) {
    if (name == NULL)
        return NULL;
    CFStringRef string = CFStringCreateWithCString(NULL, name, kCFStringEncodingUTF8);
    CGColorSpaceRef space = string != NULL ? CGColorSpaceCreateWithName(string) : NULL;
    if (string != NULL)
        CFRelease(string);
    return space;
}

CGColorSpaceRef CGColorSpaceCreateExtended(CGColorSpaceRef space) {
    return variantCreate(space, true, false);
}

CGColorSpaceRef CGColorSpaceCreateExtendedLinearized(CGColorSpaceRef space) {
    return variantCreate(space, true, true);
}

CGColorSpaceRef CGColorSpaceCreateLinearized(CGColorSpaceRef space) {
    return variantCreate(space, false, true);
}

CGColorSpaceRef CGColorSpaceCreateCopyWithStandardRange(CGColorSpaceRef space) {
    if (space == NULL)
        return NULL;
    if ([space isKindOfClass:[CGColorSpace_variant class]]) {
        CGColorSpaceRef named = namedFromCString([(CGColorSpace_variant *)space standardNameCString]);
        return named != NULL ? named : (CGColorSpaceRef)O2ColorSpaceRetain(space);
    }
    const CGFamily *f = familyFor(space);
    if (f != NULL) {
        int role = familyRole(f, spaceNameCString(space));
        if (role == 2 || role == 3) {
            CGColorSpaceRef named = namedFromCString(f->base);
            if (named != NULL)
                return named;
        }
    }
    return (CGColorSpaceRef)O2ColorSpaceRetain(space);
}

CGColorSpaceRef CGColorSpaceCreateWithICCData(CFTypeRef data) {
    size_t components = 0;
    int model = iccModel((CFDataRef)data, &components);
    if (model == -2) {
        EDEN_UNIMPL_LOG("CoreGraphics", CGColorSpaceCreateWithICCData);
        return NULL;
    }
    if (model < 0)
        return NULL;
    /* Validate profile structure via ColorSync (LittleCMS 2) so malformed or
       truncated ICC payloads are rejected cleanly instead of crashing later. */
    ColorSyncProfileRef csProf = ColorSyncProfileCreate((CFDataRef)data, NULL);
    if (csProf == NULL)
        return NULL;
    CFRelease(csProf);
    return [[CGColorSpace_icc alloc] initWithData:(CFDataRef)data model:(O2ColorSpaceModel)model
                                      components:components range:NULL alternate:NULL];
}

CGColorSpaceRef CGColorSpaceCreateWithICCProfile(CFDataRef data) {
    return CGColorSpaceCreateWithICCData(data);
}

CGColorSpaceRef CGColorSpaceCreateICCBased(size_t nComponents, const CGFloat *range, CGDataProviderRef profile, CGColorSpaceRef alternate) {
    O2ColorSpaceModel model;
    switch (nComponents) {
    case 1:
        model = kO2ColorSpaceModelMonochrome;
        break;
    case 3:
        model = kO2ColorSpaceModelRGB;
        break;
    case 4:
        model = kO2ColorSpaceModelCMYK;
        break;
    default:
        return NULL;
    }
    if (profile == NULL)
        return NULL;
    CFDataRef data = CGDataProviderCopyData(profile);
    if (data == NULL)
        return NULL;
    CGColorSpaceRef space = [[CGColorSpace_icc alloc] initWithData:data model:model
                                                       components:nComponents range:range alternate:alternate];
    CFRelease(data);
    return space;
}

CGColorSpaceRef CGColorSpaceCreateWithColorSyncProfile(ColorSyncProfileRef profile, CFDictionaryRef options) {
    if (profile == NULL)
        return NULL;
    CFDataRef data = ColorSyncProfileCopyData(profile, NULL);
    if (data == NULL)
        return NULL;
    CGColorSpaceRef space = CGColorSpaceCreateWithICCData(data);
    CFRelease(data);
    if (space != NULL && options != NULL && [space isKindOfClass:[CGColorSpace_icc class]]) {
        CFTypeRef ext = CFDictionaryGetValue(options, kCGColorSpaceExtendedRange);
        if (ext != NULL && CFGetTypeID(ext) == CFBooleanGetTypeID() &&
            CFBooleanGetValue((CFBooleanRef)ext)) {
            [(CGColorSpace_icc *)space setExtended:YES];
        }
    }
    return space;
}

#include "CGICCProfiles.inc"

/* Host: named and variant spaces return their system ICC profile;
   device, calibrated, uncalibrated and pattern spaces return NULL. */
static CFDataRef iccDataForName(const char *name) {
    if (name == NULL)
        return NULL;
    for (size_t i = 0; i < sizeof kCGICCProfiles / sizeof kCGICCProfiles[0]; i++) {
        if (strcmp(name, kCGICCProfiles[i].name) == 0)
            return CFDataCreate(NULL, kCGICCProfiles[i].data, (CFIndex)kCGICCProfiles[i].len);
    }
    return NULL;
}

CFDataRef CGColorSpaceCopyICCData(CGColorSpaceRef space) {
    if (space == NULL)
        return NULL;
    if ([space isKindOfClass:[CGColorSpace_icc class]])
        return (CFDataRef)CFRetain([(CGColorSpace_icc *)space iccData]);
    if ([space isKindOfClass:[CGColorSpace_variant class]]) {
        const char *name = [(CGColorSpace_variant *)space nameCString];
        CFDataRef data = iccDataForName(name);
        if (data != NULL)
            return data;
        /* Extended (non-linear) variants share the base profile (host). */
        if (name != NULL && strcmp(name, "kCGColorSpaceExtendedSRGB") == 0)
            return iccDataForName("kCGColorSpaceSRGB");
        if (name != NULL && strcmp(name, "kCGColorSpaceExtendedGray") == 0)
            return iccDataForName("kCGColorSpaceGenericGrayGamma2_2");
        if (name != NULL && strcmp(name, "kCGColorSpaceExtendedDisplayP3") == 0)
            return iccDataForName("kCGColorSpaceDisplayP3");
        EDEN_UNIMPL_LOG("CoreGraphics", CGColorSpaceCopyICCData);
        return NULL;
    }
    CGNamedSpace *entry = namedEntry(space);
    if (entry != NULL) {
        CFDataRef data = iccDataForName(entry->name);
        if (data != NULL)
            return data;
        if (strcmp(entry->name, "kCGColorSpaceExtendedSRGB") == 0)
            return iccDataForName("kCGColorSpaceSRGB");
        if (strcmp(entry->name, "kCGColorSpaceExtendedGray") == 0)
            return iccDataForName("kCGColorSpaceGenericGrayGamma2_2");
        if (strcmp(entry->name, "kCGColorSpaceExtendedDisplayP3") == 0)
            return iccDataForName("kCGColorSpaceDisplayP3");
    }
    return NULL;
}

CFDataRef CGColorSpaceCopyICCProfile(CGColorSpaceRef space) {
    return CGColorSpaceCopyICCData(space);
}

CFPropertyListRef CGColorSpaceCopyPropertyList(CGColorSpaceRef space) {
    if (space == NULL)
        return NULL;
    if ([space isKindOfClass:[CGColorSpace_icc class]])
        return (CFPropertyListRef)CFRetain([(CGColorSpace_icc *)space iccData]);
    return (CFPropertyListRef)CGColorSpaceCopyName(space);
}

CGColorSpaceRef CGColorSpaceCreateWithPropertyList(CFPropertyListRef plist) {
    if (plist == NULL)
        return NULL;
    CFTypeID type = CFGetTypeID(plist);
    if (type == CFStringGetTypeID())
        return CGColorSpaceCreateWithName((CFStringRef)plist);
    if (type == CFDataGetTypeID())
        return CGColorSpaceCreateWithICCData(plist);
    return NULL;
}
