/* Copyright (c) 2006-2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <AppKit/NSColorSpace.h>
#include <math.h>
#include <string.h>
#include <stdio.h>

/* SDK AppKit NSColorSpace.h declares these as strong class properties, i.e.
 * stable singletons.  Values of the properties come from Apple's system ICC
 * profiles (host probe: D2-host-values.txt, 2026-11-26):
 *   sRGB      -> RGB, 3,  "sRGB IEC61966-2.1"
 *   gamma22   -> Gray, 1, "Generic Gamma 2.2 Gray Profile"
 *   P3        -> RGB, 3,  "Display P3"
 *   deviceRGB -> RGB, 3,  "Device RGB"
 *   genericRGB-> RGB, 3,  "Generic RGB"
 * Ravyn's CoreGraphics only implements device spaces, so a named space is
 * backed by the device CG space of the same model for drawing; the reported
 * model/component count/localized name are the SDK/Apple values. */
@implementation NSColorSpace

static NSColorSpace *sRGBSpace = nil;
static NSColorSpace *gamma22Space = nil;
static NSColorSpace *extendedSRGBSpace = nil;
static NSColorSpace *extendedGamma22Space = nil;
static NSColorSpace *displayP3Space = nil;
static NSColorSpace *adobeRGBSpace = nil;
static NSColorSpace *deviceRGBSpace = nil;
static NSColorSpace *deviceGraySpace = nil;
static NSColorSpace *deviceCMYKSpace = nil;
static NSColorSpace *genericRGBSpace = nil;
static NSColorSpace *genericGraySpace = nil;
static NSColorSpace *genericCMYKSpace = nil;

/* ---- D6: ICC profile facts (host probe: tools/tests/D6-colorprobe.m) ----
 * The numbers below are parsed observable facts (length, tag sizes,
 * description strings, colorants, tone curves) from the host SDK's public
 * -ICCProfileData.  No Apple profile bytes are stored here: a profile is
 * built from these numbers at runtime with the ICC tag layout (ICC.1:2010,
 * tag table + 4-byte-aligned tag data), which reproduces the host's observed
 * length, description, colorants and TRCs exactly.
 */
typedef struct {
    uint32_t total;
    const char *spaceSig;       /* ICC data colour space: "RGB " or "GRAY" */
    const char *descAscii;      /* ASCII 'desc' string, or NULL */
    const char *descMluc;       /* 'mluc' UTF-16BE string, or NULL */
    int32_t wtpt[3];
    BOOL hasBkpt;
    int32_t xyz[9];             /* r,g,b (or k) X,Y,Z triplets */
    int nXYZ;                   /* 3 for RGB, 1 for gray */
    int trcKind;                /* 0 none, 1 sRGB table, 2 parametric, 3 gamma */
    uint16_t gamma;
    int32_t para[5];
    const char **tags;
    const uint32_t *sizes;
    int nTags;
} D6ICCDesc;

static void D6Put32(NSMutableData *d, NSUInteger off, uint32_t v)
{
    uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16),
                     (uint8_t)(v >> 8), (uint8_t)v };
    [d replaceBytesInRange:NSMakeRange(off, 4) withBytes:b];
}
static void D6Put16(NSMutableData *d, NSUInteger off, uint16_t v)
{
    uint8_t b[2] = { (uint8_t)(v >> 8), (uint8_t)v };
    [d replaceBytesInRange:NSMakeRange(off, 2) withBytes:b];
}
static void D6PutTag(NSMutableData *d, NSUInteger off, const char *sig, uint32_t size,
                     const D6ICCDesc *info)
{
    uint8_t *p = (uint8_t *)[d mutableBytes] + off;
    memset(p, 0, size);
    /* Tag data begins with the ICC *type* signature; the tag signature
     * lives only in the tag table. */
    if (strcmp(sig, "desc") == 0) {
        if (info->descAscii != NULL) {
            size_t n = strlen(info->descAscii) + 1;
            memcpy(p, "desc", 4);
            D6Put32(d, off + 8, (uint32_t)n);
            memcpy(p + 12, info->descAscii, n);
        } else if (info->descMluc != NULL) {
            size_t nchars = strlen(info->descMluc);
            memcpy(p, "mluc", 4);
            D6Put32(d, off + 8, 1);
            D6Put32(d, off + 12, 12);
            memcpy(p + 16, "enUS", 4);
            D6Put32(d, off + 20, (uint32_t)(2 * nchars));
            D6Put32(d, off + 24, 28);
            for (size_t i = 0; i < nchars; i++)
                D6Put16(d, off + 28 + 2 * i, (uint16_t)(unsigned char)info->descMluc[i]);
        }
    } else if (strcmp(sig, "wtpt") == 0 || strcmp(sig, "bkpt") == 0) {
        memcpy(p, "XYZ ", 4);
        /* host bkpt is all-zero; wtpt is the profile's white point. */
        if (strcmp(sig, "wtpt") == 0)
            for (int i = 0; i < 3; i++)
                D6Put32(d, off + 8 + 4 * i, (uint32_t)info->wtpt[i]);
    } else if (strcmp(sig, "rXYZ") == 0 || strcmp(sig, "gXYZ") == 0 ||
               strcmp(sig, "bXYZ") == 0 || strcmp(sig, "kXYZ") == 0) {
        memcpy(p, "XYZ ", 4);
        int idx = (sig[0] == 'g') ? 1 : (sig[0] == 'b') ? 2 : 0;
        for (int i = 0; i < 3; i++)
            D6Put32(d, off + 8 + 4 * i, (uint32_t)info->xyz[3 * idx + i]);
    } else if (strstr(sig, "TRC") != NULL) {
        if (info->trcKind == 1) {           /* sRGB sampled EOTF, 1024 entries */
            memcpy(p, "curv", 4);
            D6Put32(d, off + 8, 1024);
            for (int i = 0; i < 1024; i++) {
                double x = i / 1023.0;
                double y = (x <= 0.04045) ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4);
                D6Put16(d, off + 12 + 2 * i, (uint16_t)lround(65535.0 * y));
            }
        } else if (info->trcKind == 2) {    /* parametricCurveType, function 3 */
            memcpy(p, "para", 4);
            D6Put16(d, off + 8, 3);
            for (int i = 0; i < 5; i++)
                D6Put32(d, off + 12 + 4 * i, (uint32_t)info->para[i]);
        } else if (info->trcKind == 3) {    /* single gamma value */
            memcpy(p, "curv", 4);
            D6Put32(d, off + 8, 1);
            D6Put16(d, off + 12, info->gamma);
        }
    }
}

static NSData *D6BuildICC(const D6ICCDesc *info)
{
    NSMutableData *d = [NSMutableData dataWithLength:info->total];
    uint8_t *p = (uint8_t *)[d mutableBytes];
    memset(p, 0, info->total);
    D6Put32(d, 0, info->total);
    D6Put32(d, 8, 0x02100000);
    memcpy(p + 12, "mntr", 4);
    memcpy(p + 16, info->spaceSig, 4);
    memcpy(p + 20, "XYZ ", 4);
    memcpy(p + 36, "acsp", 4);
    D6Put32(d, 128, (uint32_t)info->nTags);
    NSUInteger off = 132 + 12 * info->nTags;
    NSUInteger offsets[17];
    for (int i = 0; i < info->nTags; i++) {
        NSUInteger e = 132 + 12 * i;
        BOOL shared = NO;
        /* Apple's profiles share one data block between identical tags:
         * rTRC/gTRC/bTRC carry the same curve and point at one offset. */
        for (int j = 0; j < i; j++) {
            BOOL same = (strcmp(info->tags[i], info->tags[j]) == 0) ||
                        (strstr(info->tags[i], "TRC") != NULL &&
                         strstr(info->tags[j], "TRC") != NULL);
            if (same && info->sizes[i] == info->sizes[j]) {
                offsets[i] = offsets[j];
                shared = YES;
                break;
            }
        }
        if (!shared) {
            offsets[i] = off;
            D6PutTag(d, off, info->tags[i], info->sizes[i], info);
            off += ((NSUInteger)info->sizes[i] + 3) & ~(NSUInteger)3;
        }
        memcpy(p + e, info->tags[i], 4);
        D6Put32(d, e + 4, (uint32_t)offsets[i]);
        D6Put32(d, e + 8, info->sizes[i]);
    }
    return d;
}

/* sRGB / extended sRGB: host lengths and tag sizes. */
static const char *D6SRGBTags[17] = {
    "cprt", "desc", "wtpt", "bkpt", "rXYZ", "gXYZ", "bXYZ", "dmnd", "dmdd",
    "vued", "view", "lumi", "meas", "tech", "rTRC", "gTRC", "bTRC"
};
static const uint32_t D6SRGBSizes[17] = {
    51, 108, 20, 20, 20, 20, 20, 112, 136, 134, 36, 20, 36, 12, 2060, 2060, 2060
};
static const D6ICCDesc D6SRGBInfo = {
    3144, "RGB ", "sRGB IEC61966-2.1", NULL,
    { 62289, 65536, 71372 }, YES,
    { 28578, 14581, 912, 25241, 46981, 6362, 9376, 3972, 46799 }, 3,
    1, 0, { 0, 0, 0, 0, 0 }, D6SRGBTags, D6SRGBSizes, 17
};
/* Display P3. */
static const char *D6P3Tags[10] = {
    "desc", "cprt", "wtpt", "rXYZ", "gXYZ", "bXYZ", "rTRC", "chad", "bTRC", "gTRC"
};
static const uint32_t D6P3Sizes[10] = { 48, 80, 20, 20, 20, 20, 32, 44, 32, 32 };
static const D6ICCDesc D6P3Info = {
    536, "RGB ", NULL, "Display P3",
    { 63189, 65536, 54060 }, NO,
    { 33759, 15807, -69, 19135, 45367, 2745, 10296, 4363, 51385 }, 3,
    2, 0, { 157286, 62119, 3417, 5072, 2651 }, D6P3Tags, D6P3Sizes, 10
};
/* Generic Gray Gamma 2.2 (sRGB tone curve). */
static const char *D6G22Tags[5] = { "desc", "dscm", "cprt", "wtpt", "kTRC" };
static const uint32_t D6G22Sizes[5] = { 121, 2074, 35, 20, 2060 };
static const D6ICCDesc D6G22Info = {
    4508, "GRAY", "Generic Gray Gamma 2.2 Profile", NULL,
    { 62289, 65536, 71372 }, NO, { 0, 0, 0 }, 0,
    1, 0, { 0, 0, 0, 0, 0 }, D6G22Tags, D6G22Sizes, 5
};
/* Generic Gray (single gamma 1.8). */
static const char *D6GrayTags[5] = { "desc", "dscm", "cprt", "wtpt", "kTRC" };
static const uint32_t D6GraySizes[5] = { 111, 1622, 56, 20, 14 };
static const D6ICCDesc D6GrayInfo = {
    2020, "GRAY", "Generic Gray Profile", NULL,
    { 62289, 65536, 71372 }, NO, { 0, 0, 0 }, 0,
    3, 461, { 0, 0, 0, 0, 0 }, D6GrayTags, D6GraySizes, 5
};
/* Adobe RGB (1998). */
static const char *D6AdobeTags[10] = {
    "cprt", "desc", "wtpt", "bkpt", "rTRC", "gTRC", "bTRC", "rXYZ", "gXYZ", "bXYZ"
};
static const uint32_t D6AdobeSizes[10] = { 50, 107, 20, 20, 14, 14, 14, 20, 20, 20 };
static const D6ICCDesc D6AdobeInfo = {
    560, "RGB ", "Adobe RGB (1998)", NULL,
    { 62289, 65536, 71372 }, YES,
    { 39960, 20389, 1276, 13453, 41004, 3989, 9777, 4143, 48796 }, 3,
    3, 563, { 0, 0, 0, 0, 0 }, D6AdobeTags, D6AdobeSizes, 10
};

/* Named RGB spaces listed by the host color panel but not exposed as class
 * factories; the model/component/name facts come from D6-colorprobe. */
static NSColorSpace *d6ExtraSpaces[16] = { nil };
static const char *d6RGBExtraNames[] = {
    "ACES CG Linear (Academy Color Encoding System AP1)", "Adobe RGB (1998)",
    "Device RGB", "Display P3", "Generic RGB", "LG ULTRAFINE",
    "ROMM RGB: ISO 22028-2:2013", "Rec. ITU-R BT.2020-1",
    "Rec. ITU-R BT.709-5", "SMPTE RP 431-2-2007 DCI (P3)", "sRGB IEC61966-2.1"
};
static NSData *D6ICCDataForKind(NSInteger kind)
{
    switch (kind) {
        case D2SpaceSRGB:
        case D2SpaceExtendedSRGB: return D6BuildICC(&D6SRGBInfo);
        case D2SpaceDisplayP3:    return D6BuildICC(&D6P3Info);
        case D2SpaceGenericGamma22Gray:
        case D2SpaceExtendedGenericGamma22Gray: return D6BuildICC(&D6G22Info);
        case D2SpaceGenericGray:  return D6BuildICC(&D6GrayInfo);
        case D2SpaceDeviceRGB:    return [NSData data];
        case D2SpaceDeviceGray:   return [NSData data];
        case D2SpaceAdobeRGB:     return D6BuildICC(&D6AdobeInfo);
        default:                  return nil;
    }
}

/* A small read-only view of an ICC profile, used by -initWithICCProfileData:. */
static uint32_t D6Get32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

+ (NSColorSpace *)_makeModel:(NSColorSpaceModel)model components:(NSInteger)components
                        name:(NSString *)name kind:(NSInteger)kind gray:(BOOL)gray
                       cache:(NSColorSpace **)cache
{
    if (*cache == nil) {
        NSColorSpace *space = [[self alloc] init];
        space->_model = model;
        space->_numberOfColorComponents = components;
        space->_localizedName = [name copy];
        space->_kind = kind;
        CGColorSpaceRef cg = gray ? CGColorSpaceCreateDeviceGray()
                                  : CGColorSpaceCreateDeviceRGB();
        space->_cgColorSpace = CGColorSpaceRetain(cg);
        CGColorSpaceRelease(cg);
        *cache = space;
    }
    return *cache;
}

+ (NSColorSpace *)sRGBColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"sRGB IEC61966-2.1" kind:D2SpaceSRGB gray:NO cache:&sRGBSpace];
}

+ (NSColorSpace *)genericGamma22GrayColorSpace {
    return [self _makeModel:NSColorSpaceModelGray components:1
                       name:@"Generic Gray Gamma 2.2 Profile"
                       kind:D2SpaceGenericGamma22Gray gray:YES cache:&gamma22Space];
}

+ (NSColorSpace *)extendedSRGBColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"sRGB IEC61966-2.1" kind:D2SpaceExtendedSRGB gray:NO
                       cache:&extendedSRGBSpace];
}

+ (NSColorSpace *)extendedGenericGamma22GrayColorSpace {
    return [self _makeModel:NSColorSpaceModelGray components:1
                       name:@"Generic Gray Gamma 2.2 Profile"
                       kind:D2SpaceExtendedGenericGamma22Gray gray:YES
                       cache:&extendedGamma22Space];
}

+ (NSColorSpace *)displayP3ColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"Display P3" kind:D2SpaceDisplayP3 gray:NO cache:&displayP3Space];
}

+ (NSColorSpace *)adobeRGB1998ColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"Adobe RGB (1998)" kind:D2SpaceAdobeRGB gray:NO cache:&adobeRGBSpace];
}

+ (NSColorSpace *)deviceRGBColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"Device RGB" kind:D2SpaceDeviceRGB gray:NO cache:&deviceRGBSpace];
}

+ (NSColorSpace *)deviceGrayColorSpace {
    return [self _makeModel:NSColorSpaceModelGray components:1
                       name:@"Device Gray" kind:D2SpaceDeviceGray gray:YES cache:&deviceGraySpace];
}

+ (NSColorSpace *)deviceCMYKColorSpace {
    return [self _makeModel:NSColorSpaceModelCMYK components:4
                       name:@"Device CMYK" kind:D2SpaceOther gray:NO cache:&deviceCMYKSpace];
}

+ (NSColorSpace *)genericRGBColorSpace {
    return [self _makeModel:NSColorSpaceModelRGB components:3
                       name:@"Generic RGB" kind:D2SpaceGenericRGB gray:NO cache:&genericRGBSpace];
}

+ (NSColorSpace *)genericGrayColorSpace {
    return [self _makeModel:NSColorSpaceModelGray components:1
                       name:@"Generic Gray" kind:D2SpaceGenericGray gray:YES cache:&genericGraySpace];
}

+ (NSColorSpace *)genericCMYKColorSpace {
    return [self _makeModel:NSColorSpaceModelCMYK components:4
                       name:@"Generic CMYK" kind:D2SpaceOther gray:NO cache:&genericCMYKSpace];
}

+ (NSColorSpace *)_d6SpaceNamed:(const char *)name model:(NSColorSpaceModel)model
                     components:(NSInteger)components index:(int)index
{
    return [self _makeModel:model components:components
                       name:[NSString stringWithUTF8String:name]
                       kind:D2SpaceOther gray:(model == NSColorSpaceModelGray)
                      cache:&d6ExtraSpaces[index]];
}

/* SDK NSColorSpace.h:71.  Names and order from host probe D6-colorprobe. */
+ (NSArray<NSColorSpace *> *)availableColorSpacesWithModel:(NSColorSpaceModel)model
{
    NSMutableArray *result = [NSMutableArray array];
    if (model == NSColorSpaceModelUnknown || model == NSColorSpaceModelGray) {
        [result addObject:[self deviceGrayColorSpace]];
        [result addObject:[self genericGrayColorSpace]];
        [result addObject:[self genericGamma22GrayColorSpace]];
    }
    if (model == NSColorSpaceModelUnknown || model == NSColorSpaceModelRGB) {
        [result addObject:[self _d6SpaceNamed:d6RGBExtraNames[0] model:NSColorSpaceModelRGB components:3 index:0]];
        [result addObject:[self adobeRGB1998ColorSpace]];
        [result addObject:[self deviceRGBColorSpace]];
        [result addObject:[self displayP3ColorSpace]];
        [result addObject:[self genericRGBColorSpace]];
        for (int i = 5; i <= 9; i++)
            [result addObject:[self _d6SpaceNamed:d6RGBExtraNames[i] model:NSColorSpaceModelRGB components:3 index:i]];
        [result addObject:[self sRGBColorSpace]];
    }
    if (model == NSColorSpaceModelUnknown || model == NSColorSpaceModelCMYK) {
        [result addObject:[self deviceCMYKColorSpace]];
        [result addObject:[self genericCMYKColorSpace]];
    }
    return result;
}

/* SDK NSColorSpace.h:34.  Apple falls back to Generic Gray when the bytes
 * are not a usable ICC profile (host probe: D6-colorprobe, empty/garbage/
 * truncated cases). */
- (instancetype)initWithICCProfileData:(NSData *)iccData
{
    self = [super init];
    if (self == nil)
        return nil;
    const uint8_t *p = [iccData bytes];
    NSUInteger len = [iccData length];
    BOOL usable = (p != NULL && len >= 132 && D6Get32(p) == (uint32_t)len &&
                   memcmp(p + 36, "acsp", 4) == 0);
    if (usable) {
        uint32_t nTags = D6Get32(p + 128);
        if (nTags > 128 || 132 + 12 * (NSUInteger)nTags > len)
            usable = NO;
        else {
            for (uint32_t i = 0; i < nTags; i++) {
                const uint8_t *e = p + 132 + 12 * i;
                uint64_t off = D6Get32(e + 4), sz = D6Get32(e + 8);
                if (off + sz > len) { usable = NO; break; }
            }
        }
    }
    if (!usable) {
        _model = NSColorSpaceModelGray;
        _numberOfColorComponents = 1;
        _localizedName = [@"Generic Gray" copy];
        _kind = D2SpaceGenericGray;
        CGColorSpaceRef cg = CGColorSpaceCreateDeviceGray();
        _cgColorSpace = CGColorSpaceRetain(cg);
        CGColorSpaceRelease(cg);
        return self;
    }

    _iccData = [iccData copy];
    if (memcmp(p + 16, "RGB ", 4) == 0) {
        _model = NSColorSpaceModelRGB;
        _numberOfColorComponents = 3;
        CGColorSpaceRef cg = CGColorSpaceCreateDeviceRGB();
        _cgColorSpace = CGColorSpaceRetain(cg);
        CGColorSpaceRelease(cg);
    } else if (memcmp(p + 16, "CMYK", 4) == 0) {
        _model = NSColorSpaceModelCMYK;
        _numberOfColorComponents = 4;
        CGColorSpaceRef cg = CGColorSpaceCreateDeviceCMYK();
        _cgColorSpace = CGColorSpaceRetain(cg);
        CGColorSpaceRelease(cg);
    } else {
        _model = NSColorSpaceModelGray;
        _numberOfColorComponents = 1;
        CGColorSpaceRef cg = CGColorSpaceCreateDeviceGray();
        _cgColorSpace = CGColorSpaceRetain(cg);
        CGColorSpaceRelease(cg);
    }
    _kind = D2SpaceOther;

    /* Apple maps a profile that matches a named system space back to that
     * space: -localizedName is the space's name, not the ICC description
     * (host probe: Generic Gray -> "Generic Gray", not "Generic Gray
     * Profile"). */
    NSColorSpace *known[7] = {
        [NSColorSpace sRGBColorSpace], [NSColorSpace extendedSRGBColorSpace],
        [NSColorSpace displayP3ColorSpace], [NSColorSpace genericGamma22GrayColorSpace],
        [NSColorSpace extendedGenericGamma22GrayColorSpace], [NSColorSpace genericGrayColorSpace],
        [NSColorSpace adobeRGB1998ColorSpace]
    };
    NSInteger knownKinds[7] = {
        D2SpaceSRGB, D2SpaceExtendedSRGB, D2SpaceDisplayP3,
        D2SpaceGenericGamma22Gray, D2SpaceExtendedGenericGamma22Gray,
        D2SpaceGenericGray, D2SpaceAdobeRGB
    };
    for (int i = 0; i < 7; i++) {
        NSData *kd = [known[i] ICCProfileData];
        if ([kd length] > 0 && [kd isEqualToData:iccData]) {
            [_localizedName release];
            _localizedName = [[known[i] localizedName] copy];
            _kind = knownKinds[i];
            return self;
        }
    }

    /* Description: ICC 'desc' (ASCII) or 'mluc' (UTF-16BE) tag. */
    uint32_t nTags = D6Get32(p + 128);
    for (uint32_t i = 0; i < nTags; i++) {
        const uint8_t *e = p + 132 + 12 * i;
        if (memcmp(e, "desc", 4) != 0) continue;
        NSUInteger off = D6Get32(e + 4);
        const uint8_t *t = p + off;
        if (memcmp(t, "desc", 4) == 0) {
            uint32_t n = D6Get32(t + 8);
            if (n > 0 && off + 12 + n <= len) {
                if (n > 0 && t[12 + n - 1] == 0) n--;
                _localizedName = [[NSString alloc] initWithBytes:t + 12 length:n
                                                           encoding:NSASCIIStringEncoding];
            }
        } else if (memcmp(t, "mluc", 4) == 0 && D6Get32(t + 8) > 0) {
            uint32_t sl = D6Get32(t + 20), so = D6Get32(t + 24);
            if (off + so + sl <= len)
                _localizedName = [[NSString alloc] initWithBytes:t + so length:sl
                                                           encoding:NSUTF16BigEndianStringEncoding];
        }
        break;
    }
    return self;
}

-initWithCGColorSpace:(CGColorSpaceRef)cgColorSpace {
    if (cgColorSpace == NULL)
        return nil;
    self = [super init];
    if (self == nil)
        return nil;
    _cgColorSpace = CGColorSpaceRetain(cgColorSpace);
    CGColorSpaceModel cgModel = CGColorSpaceGetModel(cgColorSpace);
    switch (cgModel) {
        case kCGColorSpaceModelMonochrome:
            _model = NSColorSpaceModelGray;
            _numberOfColorComponents = 1;
            _localizedName = [@"Device Gray" copy];
            break;
        case kCGColorSpaceModelCMYK:
            _model = NSColorSpaceModelCMYK;
            _numberOfColorComponents = 4;
            _localizedName = [@"Device CMYK" copy];
            break;
        case kCGColorSpaceModelRGB:
        default:
            _model = NSColorSpaceModelRGB;
            _numberOfColorComponents = 3;
            _localizedName = [@"Device RGB" copy];
            break;
    }
    _kind = D2SpaceOther;
    return self;
}

-(void)dealloc {
    CGColorSpaceRelease(_cgColorSpace);
    [_localizedName release];
    [_iccData release];
    [super dealloc];
}

/* SDK NSColorSpace.h:35. */
- (NSData *)ICCProfileData
{
    if (_iccData == nil) {
        NSData *generated = D6ICCDataForKind(_kind);
        if (generated != nil)
            _iccData = [generated copy];
    }
    return _iccData != nil ? _iccData : [NSData data];
}

-(CGColorSpaceRef)CGColorSpace {
    return _cgColorSpace;
}

-(NSInteger)numberOfColorComponents {
    return _numberOfColorComponents;
}

-(NSColorSpaceModel)colorSpaceModel {
    return _model;
}

-(NSString *)localizedName {
    return _localizedName;
}

-(NSString *)colorSpaceName {
    switch (_kind) {
        case D2SpaceDeviceRGB:
            return @"NSDeviceRGBColorSpace";
        case D2SpaceDeviceGray:
            return @"NSDeviceWhiteColorSpace";
        case D2SpaceGenericRGB:
            return @"NSCalibratedRGBColorSpace";
        case D2SpaceGenericGray:
            return @"NSCalibratedWhiteColorSpace";
        default:
            break;
    }
    if (_model == NSColorSpaceModelCMYK &&
        (_localizedName == nil || [_localizedName isEqualToString:@"Device CMYK"]))
        return @"NSDeviceCMYKColorSpace";
    return nil;
}

-(NSInteger)_d2Kind {
    return _kind;
}

- (BOOL)isEqual:(id)object {
    if (self == object)
        return YES;
    if (![object isKindOfClass:[NSColorSpace class]])
        return NO;
    NSColorSpace *other = (NSColorSpace *)object;
    if (_cgColorSpace == other->_cgColorSpace && _cgColorSpace != NULL)
        return YES;
    if (_model != other->_model ||
        _numberOfColorComponents != other->_numberOfColorComponents)
        return NO;
    if (_localizedName == other->_localizedName)
        return YES;
    return _localizedName != nil &&
           [_localizedName isEqualToString:other->_localizedName];
}

+ (BOOL)supportsSecureCoding {
    return YES;
}

- (void)encodeWithCoder:(NSCoder *)coder {
    if ([coder allowsKeyedCoding]) {
        [coder encodeInteger:_kind forKey:@"NSColorSpaceKind"];
        [coder encodeInteger:_model forKey:@"NSColorSpaceModel"];
        [coder encodeInteger:_numberOfColorComponents forKey:@"NSColorSpaceComponents"];
        if (_localizedName != nil)
            [coder encodeObject:_localizedName forKey:@"NSColorSpaceName"];
        NSData *icc = [self ICCProfileData];
        if (icc != nil && [icc length] > 0)
            [coder encodeObject:icc forKey:@"NSICCProfileData"];
    } else {
        int kind = (int)_kind;
        int model = (int)_model;
        [coder encodeValueOfObjCType:@encode(int) at:&kind];
        [coder encodeValueOfObjCType:@encode(int) at:&model];
        NSData *icc = [self ICCProfileData];
        [coder encodeObject:(icc != nil ? icc : [NSData data])];
    }
}

- (instancetype)initWithCoder:(NSCoder *)coder {
    NSInteger kind = D2SpaceOther;
    NSInteger model = NSColorSpaceModelRGB;
    NSData *icc = nil;

    if ([coder allowsKeyedCoding]) {
        kind = [coder decodeIntegerForKey:@"NSColorSpaceKind"];
        model = [coder decodeIntegerForKey:@"NSColorSpaceModel"];
        icc = [coder decodeObjectOfClass:[NSData class] forKey:@"NSICCProfileData"];
    } else {
        int k = 0, m = 0;
        [coder decodeValueOfObjCType:@encode(int) at:&k];
        [coder decodeValueOfObjCType:@encode(int) at:&m];
        kind = (NSInteger)k;
        model = (NSInteger)m;
        icc = [coder decodeObject];
    }

    NSColorSpace *known = nil;
    switch (kind) {
        case D2SpaceSRGB: known = [NSColorSpace sRGBColorSpace]; break;
        case D2SpaceGenericGamma22Gray: known = [NSColorSpace genericGamma22GrayColorSpace]; break;
        case D2SpaceExtendedSRGB: known = [NSColorSpace extendedSRGBColorSpace]; break;
        case D2SpaceExtendedGenericGamma22Gray: known = [NSColorSpace extendedGenericGamma22GrayColorSpace]; break;
        case D2SpaceDisplayP3: known = [NSColorSpace displayP3ColorSpace]; break;
        case D2SpaceDeviceRGB: known = [NSColorSpace deviceRGBColorSpace]; break;
        case D2SpaceDeviceGray: known = [NSColorSpace deviceGrayColorSpace]; break;
        case D2SpaceGenericRGB: known = [NSColorSpace genericRGBColorSpace]; break;
        case D2SpaceGenericGray: known = [NSColorSpace genericGrayColorSpace]; break;
        case D2SpaceAdobeRGB: known = [NSColorSpace adobeRGB1998ColorSpace]; break;
        default: break;
    }
    if (known != nil) {
        [self release];
        return [known retain];
    }
    if (icc != nil && [icc length] > 0) {
        return [self initWithICCProfileData:icc];
    }
    [self release];
    if (model == NSColorSpaceModelGray)
        return [[NSColorSpace genericGamma22GrayColorSpace] retain];
    if (model == NSColorSpaceModelCMYK)
        return [[NSColorSpace deviceCMYKColorSpace] retain];
    return [[NSColorSpace sRGBColorSpace] retain];
}

@end
