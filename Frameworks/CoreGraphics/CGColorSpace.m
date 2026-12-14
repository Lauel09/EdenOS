/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreGraphics/CGColorSpace.h>
#import <Onyx2D/O2ColorSpace.h>
#import <CoreFoundation/CFString.h>
#include <pthread.h>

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

typedef struct {
    const CFStringRef *key;
    const char *name;
    int model;
    int comps;
    bool extended;
    CGColorSpaceRef space;
} CGNamedSpace;

static CGNamedSpace sNamed[] = {
    {&kCGColorSpaceGenericGray, "kCGColorSpaceGenericGray", 0, 1, false, NULL},
    {&kCGColorSpaceGenericRGB, "kCGColorSpaceGenericRGB", 1, 3, false, NULL},
    {&kCGColorSpaceGenericCMYK, "kCGColorSpaceGenericCMYK", 2, 4, false, NULL},
    {&kCGColorSpaceGenericLab, "kCGColorSpaceGenericLab", 3, 3, false, NULL},
    {&kCGColorSpaceGenericXYZ, "kCGColorSpaceGenericXYZ", 7, 3, true, NULL},
    {&kCGColorSpaceGenericGrayGamma2_2, "kCGColorSpaceGenericGrayGamma2_2", 0, 1, false, NULL},
    {&kCGColorSpaceGenericRGBLinear, "kCGColorSpaceGenericRGBLinear", 1, 3, false, NULL},
    {&kCGColorSpaceSRGB, "kCGColorSpaceSRGB", 1, 3, false, NULL},
    {&kCGColorSpaceDisplayP3, "kCGColorSpaceDisplayP3", 1, 3, false, NULL},
    {&kCGColorSpaceLinearSRGB, "kCGColorSpaceLinearSRGB", 1, 3, false, NULL},
    {&kCGColorSpaceExtendedSRGB, "kCGColorSpaceExtendedSRGB", 1, 3, true, NULL},
    {&kCGColorSpaceExtendedGray, "kCGColorSpaceExtendedGray", 0, 1, true, NULL},
    {&kCGColorSpaceLinearGray, "kCGColorSpaceLinearGray", 0, 1, false, NULL},
    {&kCGColorSpaceDisplayP3_PQ, "kCGColorSpaceDisplayP3_PQ", 1, 3, false, NULL},
    {&kCGColorSpaceDisplayP3_HLG, "kCGColorSpaceDisplayP3_HLG", 1, 3, false, NULL},
    {&kCGColorSpaceITUR_709, "kCGColorSpaceITUR_709", 1, 3, false, NULL},
    {&kCGColorSpaceITUR_2020, "kCGColorSpaceITUR_2020", 1, 3, false, NULL},
    {&kCGColorSpaceITUR_2020_HLG, "kCGColorSpaceITUR_2100_HLG", 1, 3, false, NULL},
    {&kCGColorSpaceITUR_2020_PQ, "kCGColorSpaceITUR_2100_PQ", 1, 3, false, NULL},
    {&kCGColorSpaceAdobeRGB1998, "kCGColorSpaceAdobeRGB1998", 1, 3, false, NULL},
    {&kCGColorSpaceDCIP3, "kCGColorSpaceDCIP3", 1, 3, false, NULL},
};

#define CG_NAMED_COUNT (sizeof sNamed / sizeof sNamed[0])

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
    }
}

static CGNamedSpace *namedEntry(CGColorSpaceRef space) {
    pthread_once(&sOnce, createNamedSpaces);
    for (size_t i = 0; i < CG_NAMED_COUNT; i++)
        if (sNamed[i].space == space)
            return &sNamed[i];
    return NULL;
}

static CFStringRef deviceName(CGColorSpaceRef space) {
    switch (O2ColorSpaceGetModel(space)) {
    case 0:
        return CFSTR("kCGColorSpaceDeviceGray");
    case 1:
        return CFSTR("kCGColorSpaceDeviceRGB");
    case 2:
        return CFSTR("kCGColorSpaceDeviceCMYK");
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
   return O2ColorSpaceCreatePattern(baseSpace);
}

CGColorSpaceRef CGColorSpaceCreateWithName(CFStringRef name) {
    if (name == NULL)
        return NULL;
    pthread_once(&sOnce, createNamedSpaces);
    for (size_t i = 0; i < CG_NAMED_COUNT; i++)
        if (CFEqual(name, *sNamed[i].key))
            return O2ColorSpaceRetain(sNamed[i].space);
    return NULL;
}

CFStringRef CGColorSpaceCopyName(CGColorSpaceRef self) {
    CGNamedSpace *entry = namedEntry(self);
    if (entry != NULL)
        return CFStringCreateWithCString(NULL, entry->name, kCFStringEncodingUTF8);
    CFStringRef name = deviceName(self);
    return name != NULL ? (CFStringRef)CFRetain(name) : NULL;
}

CGColorSpaceModel CGColorSpaceGetModel(CGColorSpaceRef self) {
    CGNamedSpace *entry = namedEntry(self);
    if (entry != NULL)
        return (CGColorSpaceModel)entry->model;
    return O2ColorSpaceGetModel(self);
}

size_t CGColorSpaceGetNumberOfComponents(CGColorSpaceRef self) {
    CGNamedSpace *entry = namedEntry(self);
    if (entry != NULL)
        return (size_t)entry->comps;
    return O2ColorSpaceGetNumberOfComponents(self);
}

bool CGColorSpaceUsesExtendedRange(CGColorSpaceRef self) {
    CGNamedSpace *entry = namedEntry(self);
    return entry != NULL ? entry->extended : false;
}

bool CGColorSpaceSupportsOutput(CGColorSpaceRef self) {
    if (self == NULL)
        return false;
    return O2ColorSpaceGetModel(self) != 6;
}
