/* Copyright (c) 2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreText/CTFont.h>
#import <CoreText/CTFontManager.h>
#import <CoreText/CTInternal.h>
#import "KTFont.h"
#import "KTHarfBuzz.h"
#import <Onyx2D/O2Font.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <objc/runtime.h>

extern void _EdenCTFontDescriptorSetSystemUIFont(CTFontDescriptorRef descriptor, BOOL isSystemUIFont);

const CFStringRef kCTFontCopyrightNameKey = (CFStringRef)@"CTFontCopyrightNameKey";
const CFStringRef kCTFontFamilyNameKey = (CFStringRef)@"CTFontFamilyName";
const CFStringRef kCTFontSubFamilyNameKey = (CFStringRef)@"CTFontSubFamilyName";
const CFStringRef kCTFontStyleNameKey = (CFStringRef)@"CTFontSubFamilyName";
const CFStringRef kCTFontUniqueNameKey = (CFStringRef)@"CTFontUniqueNameKey";
const CFStringRef kCTFontFullNameKey = (CFStringRef)@"CTFontFullName";
const CFStringRef kCTFontVersionNameKey = (CFStringRef)@"CTFontVersionNameKey";
const CFStringRef kCTFontPostScriptNameKey = (CFStringRef)@"CTFontPostScriptName";
const CFStringRef kCTFontTrademarkNameKey = (CFStringRef)@"CTFontTrademarkNameKey";
const CFStringRef kCTFontManufacturerNameKey = (CFStringRef)@"CTFontManufacturerNameKey";
const CFStringRef kCTFontDesignerNameKey = (CFStringRef)@"CTFontDesignerNameKey";
const CFStringRef kCTFontDescriptionNameKey = (CFStringRef)@"CTFontDescriptionNameKey";
const CFStringRef kCTFontVendorURLNameKey = (CFStringRef)@"CTFontVendorURLNameKey";
const CFStringRef kCTFontDesignerURLNameKey = (CFStringRef)@"CTFontDesignerURLNameKey";
const CFStringRef kCTFontLicenseNameKey = (CFStringRef)@"CTFontLicenseNameKey";
const CFStringRef kCTFontLicenseURLNameKey = (CFStringRef)@"CTFontLicenseURLNameKey";
const CFStringRef kCTFontSampleTextNameKey = (CFStringRef)@"CTFontSampleTextNameKey";
const CFStringRef kCTFontPostScriptCIDNameKey = (CFStringRef)@"CTFontPostScriptCIDNameKey";

const CFStringRef kCTFontVariationAxisIdentifierKey = (CFStringRef)@"NSCTVariationAxisIdentifier";
const CFStringRef kCTFontVariationAxisMinimumValueKey = (CFStringRef)@"NSCTVariationAxisMinimumValue";
const CFStringRef kCTFontVariationAxisMaximumValueKey = (CFStringRef)@"NSCTVariationAxisMaximumValue";
const CFStringRef kCTFontVariationAxisDefaultValueKey = (CFStringRef)@"NSCTVariationAxisDefaultValue";
const CFStringRef kCTFontVariationAxisNameKey = (CFStringRef)@"NSCTVariationAxisName";
const CFStringRef kCTFontVariationAxisHiddenKey = (CFStringRef)@"NSCTVariationAxisHidden";

const CFStringRef kCTFontFeatureTypeIdentifierKey = (CFStringRef)@"CTFeatureTypeIdentifier";
const CFStringRef kCTFontFeatureTypeNameKey = (CFStringRef)@"CTFeatureTypeName";
const CFStringRef kCTFontFeatureTypeExclusiveKey = (CFStringRef)@"CTFeatureTypeExclusive";
const CFStringRef kCTFontFeatureTypeSelectorsKey = (CFStringRef)@"CTFeatureTypeSelectors";
const CFStringRef kCTFontFeatureSelectorIdentifierKey = (CFStringRef)@"CTFeatureSelectorIdentifier";
const CFStringRef kCTFontFeatureSelectorNameKey = (CFStringRef)@"CTFeatureSelectorName";
const CFStringRef kCTFontFeatureSelectorDefaultKey = (CFStringRef)@"CTFeatureSelectorDefault";
const CFStringRef kCTFontFeatureSelectorSettingKey = (CFStringRef)@"CTFeatureSelectorSetting";
const CFStringRef kCTFontOpenTypeFeatureTag = (CFStringRef)@"CTFeatureOpenTypeTag";
const CFStringRef kCTFontOpenTypeFeatureValue = (CFStringRef)@"CTFeatureOpenTypeValue";

const CFStringRef kCTBaselineClassRoman = (CFStringRef)@"CTBaselineClassRoman";
const CFStringRef kCTBaselineClassIdeographicCentered = (CFStringRef)@"CTBaselineClassIdeographicCentered";
const CFStringRef kCTBaselineClassIdeographicLow = (CFStringRef)@"CTBaselineClassIdeographicLow";
const CFStringRef kCTBaselineClassIdeographicHigh = (CFStringRef)@"CTBaselineClassIdeographicHigh";
const CFStringRef kCTBaselineClassHanging = (CFStringRef)@"CTBaselineClassHanging";
const CFStringRef kCTBaselineClassMath = (CFStringRef)@"CTBaselineClassMath";
const CFStringRef kCTBaselineReferenceFont = (CFStringRef)@"CTBaselineReferenceFont";
const CFStringRef kCTBaselineOriginalFont = (CFStringRef)@"CTBaselineOriginalFont";

const CFStringRef kCTFontUIFontDesignTrait = (CFStringRef)@"NSCTFontUIFontDesignTrait";
const CFStringRef kCTFontUIFontDesignDefault = (CFStringRef)@"NSCTFontUIFontDesignDefault";
const CFStringRef kCTFontUIFontDesignSerif = (CFStringRef)@"NSCTFontUIFontDesignSerif";
const CFStringRef kCTFontUIFontDesignAlternate = (CFStringRef)@"NSCTFontUIFontDesignCompact";
const CFStringRef kCTFontUIFontDesignRounded = (CFStringRef)@"NSCTFontUIFontDesignRounded";
const CFStringRef kCTFontUIFontDesignMonospaced = (CFStringRef)@"NSCTFontUIFontDesignMonospaced";
const CFStringRef kCTFontContentSizeCategoryXS = (CFStringRef)@"UICTContentSizeCategoryXS";
const CFStringRef kCTFontContentSizeCategoryS = (CFStringRef)@"UICTContentSizeCategoryS";
const CFStringRef kCTFontContentSizeCategoryM = (CFStringRef)@"UICTContentSizeCategoryM";
const CFStringRef kCTFontContentSizeCategoryL = (CFStringRef)@"UICTContentSizeCategoryL";
const CFStringRef kCTFontContentSizeCategoryXL = (CFStringRef)@"UICTContentSizeCategoryXL";
const CFStringRef kCTFontContentSizeCategoryXXL = (CFStringRef)@"UICTContentSizeCategoryXXL";
const CFStringRef kCTFontContentSizeCategoryXXXL = (CFStringRef)@"UICTContentSizeCategoryXXXL";
const CFStringRef kCTFontContentSizeCategoryAccessibilityM = (CFStringRef)@"UICTContentSizeCategoryAccessibilityM";
const CFStringRef kCTFontContentSizeCategoryAccessibilityL = (CFStringRef)@"UICTContentSizeCategoryAccessibilityL";
const CFStringRef kCTFontContentSizeCategoryAccessibilityXL = (CFStringRef)@"UICTContentSizeCategoryAccessibilityXL";
const CFStringRef kCTFontContentSizeCategoryAccessibilityXXL = (CFStringRef)@"UICTContentSizeCategoryAccessibilityXXL";
const CFStringRef kCTFontContentSizeCategoryAccessibilityXXXL = (CFStringRef)@"UICTContentSizeCategoryAccessibilityXXXL";
const CFStringRef kCTFontFeatureSampleTextKey = (CFStringRef)@"CTFeatureSampleText";
const CFStringRef kCTFontFeatureTooltipTextKey = (CFStringRef)@"CTFeatureTooltipText";
const CFStringRef kCTImposedGlyphAttributeName = (CFStringRef)@"CTImposedGlyph";
const CFStringRef kCTFontDescriptorLanguageAttribute = (CFStringRef)@"CTFontDescriptorLanguageAttribute";
const CFStringRef kCTFontDesignLanguagesAttribute = (CFStringRef)@"NSCTFontDesignLanguagesAttribute";
const CFStringRef kCTFontMarketingNameKey = (CFStringRef)@"CTFontMarketingName";
const CFStringRef kCTFontPreferredFamilyNameKey = (CFStringRef)@"CTFontPreferredFamilyName";
const CFStringRef kCTFontPreferredSubFamilyNameKey = (CFStringRef)@"CTFontPreferredSubFamilyName";
const CFStringRef kCTFontSyntheticFamilyNameKey = (CFStringRef)@"CTFontSyntheticFamilyName";
const CFStringRef kCTFontSyntheticNameKey = (CFStringRef)@"CTFontSyntheticName";
const CFStringRef kCTFontPaletteAttribute = (CFStringRef)@"CTFontPaletteAttribute";
const CFStringRef kCTFontPaletteColorsAttribute = (CFStringRef)@"CTFontPaletteColorsAttribute";
const CFStringRef kCTFontLangSysListAttribute = (CFStringRef)@"CTFontLangSysListAttribute";
const CFStringRef kCTFontOpticalPointSizesAttribute = (CFStringRef)@"CTFontOpticalPointSizesAttribute";
const CFStringRef kCTFontAllowCellularDownloadAttribute = (CFStringRef)@"CTFontAllowCellularDownloadAttribute";
const CGFloat kCTFontWeightUltraLight = (CGFloat)(float)(-0.8);
const CGFloat kCTFontWeightThin = (CGFloat)(float)(-0.6);
const CGFloat kCTFontWeightLight = (CGFloat)(float)(-0.4);
const CGFloat kCTFontWeightRegular = 0;
const CGFloat kCTFontWeightMedium = (CGFloat)(float)(0.23);
const CGFloat kCTFontWeightSemibold = (CGFloat)(float)(0.3);
const CGFloat kCTFontWeightBold = (CGFloat)(float)(0.4);
const CGFloat kCTFontWeightHeavy = (CGFloat)(float)(0.56);
const CGFloat kCTFontWeightBlack = (CGFloat)(float)(0.62);
const CGFloat kCTFontWidthUltraCompressed = -0.5;
const CGFloat kCTFontWidthExtraCompressed = -0.4;
const CGFloat kCTFontWidthCompressed = -0.3;
const CGFloat kCTFontWidthCondensed = -0.2;
const CGFloat kCTFontWidthSemiCondensed = -0.1;
const CGFloat kCTFontWidthStandard = 0;
const CGFloat kCTFontWidthSemiExpanded = 0.1;
const CGFloat kCTFontWidthExpanded = 0.2;
const CGFloat kCTFontWidthExtraExpanded = 0.3;
const CGFloat kCTFontWidthUltraExpanded = 0.4;

CFTypeID CTFontGetTypeID(void) { return (CFTypeID)_EdenCTFontTypeID; }

BOOL _EdenCTFontIsFont(CFTypeRef obj) {
    if (obj == NULL) return NO;
    if ([(id)obj isKindOfClass:[KTFont class]]) return YES;
    Class nsFontClass = NSClassFromString(@"NSFont");
    return nsFontClass != Nil && [(id)obj isKindOfClass:nsFontClass];
}

/* ---- OpenType name table ---- */

/* Name IDs behind the kCTFont*NameKey constants (Apple name table IDs). */
static unsigned _EdenNameIDForKey(CFStringRef key) {
    if (key == NULL) return 0;
    if (CFEqual(key, kCTFontCopyrightNameKey)) return 0;
    if (CFEqual(key, kCTFontFamilyNameKey)) return _EdenNameIDFamily;
    if (CFEqual(key, kCTFontSubFamilyNameKey)) return _EdenNameIDSubFamily;
    if (CFEqual(key, kCTFontStyleNameKey)) return _EdenNameIDSubFamily;
    if (CFEqual(key, kCTFontUniqueNameKey)) return 3;
    if (CFEqual(key, kCTFontFullNameKey)) return _EdenNameIDFull;
    if (CFEqual(key, kCTFontVersionNameKey)) return 5;
    if (CFEqual(key, kCTFontPostScriptNameKey)) return _EdenNameIDPostScript;
    if (CFEqual(key, kCTFontTrademarkNameKey)) return 7;
    if (CFEqual(key, kCTFontManufacturerNameKey)) return 8;
    if (CFEqual(key, kCTFontDesignerNameKey)) return 9;
    if (CFEqual(key, kCTFontDescriptionNameKey)) return 10;
    if (CFEqual(key, kCTFontVendorURLNameKey)) return 11;
    if (CFEqual(key, kCTFontDesignerURLNameKey)) return 12;
    if (CFEqual(key, kCTFontLicenseNameKey)) return 13;
    if (CFEqual(key, kCTFontLicenseURLNameKey)) return 14;
    if (CFEqual(key, kCTFontSampleTextNameKey)) return 19;
    if (CFEqual(key, kCTFontPostScriptCIDNameKey)) return 20;
    return 0;
}

/* Returns the best English entry for nameID: Windows Unicode beats
   Macintosh Roman beats anything else. Family/subfamily IDs resolve to
   their typographic counterparts first, like the host. */
static CFStringRef _EdenCopyNameEntryRaw(CGFontRef cgFont, unsigned nameID);

static CFStringRef _EdenCopyNameEntry(CGFontRef cgFont, unsigned nameID) {
    if (nameID == _EdenNameIDFamily) {
        CFStringRef typo = _EdenCopyNameEntryRaw(cgFont, _EdenNameIDTypographyFamily);
        if (typo) return typo;
    } else if (nameID == _EdenNameIDSubFamily) {
        CFStringRef typo = _EdenCopyNameEntryRaw(cgFont, _EdenNameIDTypographySubFamily);
        if (typo) return typo;
    }
    return _EdenCopyNameEntryRaw(cgFont, nameID);
}

static CFStringRef _EdenCopyNameEntryRaw(CGFontRef cgFont, unsigned nameID) {
    CFDataRef data = CGFontCopyTableForTag(cgFont, 'name');
    if (data == NULL) return NULL;
    const unsigned char *p = CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);
    CFStringRef result = NULL;
    if (len >= 6) {
        unsigned count = (p[2] << 8) | p[3];
        unsigned stringOffset = (p[4] << 8) | p[5];
        int bestScore = -1;
        for (unsigned i = 0; i < count; i++) {
            const unsigned char *r = p + 6 + i * 12;
            if (r + 12 > p + len) break;
            unsigned platform = (r[0] << 8) | r[1];
            unsigned language = (r[4] << 8) | r[5];
            unsigned id = (r[6] << 8) | r[7];
            unsigned length = (r[8] << 8) | r[9];
            unsigned offset = (r[10] << 8) | r[11];
            if (id != nameID) continue;
            if (stringOffset + offset + length > (unsigned)len) continue;
            int score = 0;
            if (platform == 3 && language == 0x409) score = 3;
            else if (platform == 0) score = 2;
            else if (platform == 1 && language == 0) score = 2;
            else if (platform == 3) score = 1;
            else if (platform == 1) score = 1;
            else continue;
            if (score <= bestScore) continue;
            CFStringRef s = NULL;
            const unsigned char *bytes = p + stringOffset + offset;
            if (platform == 1) {
                char *c = malloc(length + 1);
                if (c) { memcpy(c, bytes, length); c[length] = 0; s = CFStringCreateWithCString(NULL, c, kCFStringEncodingMacRoman); free(c); }
            } else {
                unichar *u = malloc((length / 2 + 1) * sizeof(unichar));
                if (u) {
                    for (unsigned k = 0; k + 1 < length; k += 2) u[k / 2] = (unichar)((bytes[k] << 8) | bytes[k + 1]);
                    s = CFStringCreateWithCharacters(NULL, u, length / 2);
                    free(u);
                }
            }
            if (s) {
                if (result) CFRelease(result);
                result = s;
                bestScore = score;
            }
        }
    }
    CFRelease(data);
    return result;
}

static CFStringRef _EdenCopyNameEntryOr(CGFontRef cgFont, unsigned nameID, CFStringRef fallback) {
    CFStringRef s = _EdenCopyNameEntry(cgFont, nameID);
    if (s) return s;
    return fallback ? (CFStringRef)CFRetain(fallback) : NULL;
}

/* ---- OS/2 and post traits ---- */

static bool _EdenOS2(const CGFontRef cgFont, unsigned short *weight, unsigned short *width,
    unsigned short *fsSelection, unsigned short *familyClass, unsigned char panose[10]) {
    CFDataRef data = CGFontCopyTableForTag(cgFont, 'OS/2');
    if (data == NULL) return false;
    CFIndex len = CFDataGetLength(data);
    const unsigned char *p = CFDataGetBytePtr(data);
    if (len >= 64) {
        if (weight) *weight = (p[4] << 8) | p[5];
        if (width) *width = (p[6] << 8) | p[7];
        if (familyClass) *familyClass = (p[30] << 8) | p[31];
        if (fsSelection) *fsSelection = (p[62] << 8) | p[63];
    }
    if (panose && len >= 42) memcpy(panose, p + 32, 10);
    else if (panose) memset(panose, 0, 10);
    CFRelease(data);
    return len >= 64;
}

static bool _EdenPostFixedPitch(const CGFontRef cgFont) {
    CFDataRef data = CGFontCopyTableForTag(cgFont, 'post');
    if (data == NULL) return false;
    bool fixed = false;
    if (CFDataGetLength(data) >= 16) {
        const unsigned char *p = CFDataGetBytePtr(data);
        fixed = ((p[12] << 24) | (p[13] << 16) | (p[14] << 8) | p[15]) != 0;
    }
    CFRelease(data);
    return fixed;
}

static unsigned _EdenMacStyle(const CGFontRef cgFont) {
    CFDataRef data = CGFontCopyTableForTag(cgFont, 'head');
    if (data == NULL) return 0;
    unsigned style = 0;
    if (CFDataGetLength(data) >= 46) {
        const unsigned char *p = CFDataGetBytePtr(data);
        style = (p[44] << 8) | p[45];
    }
    CFRelease(data);
    return style;
}

CTFontSymbolicTraits _EdenSymbolicTraitsForCGFont(CGFontRef cg) {
    if (cg == NULL) return 0;
    unsigned short weight = 400, fsSelection = 0, familyClass = 0;
    _EdenOS2(cg, &weight, NULL, &fsSelection, &familyClass, NULL);
    CTFontSymbolicTraits traits = (CTFontSymbolicTraits)((familyClass >> 8) << 28);
    if (weight >= 600) traits |= kCTFontTraitBold;
    if ((fsSelection & (1 << 0)) || (_EdenMacStyle(cg) & (1 << 1))) traits |= kCTFontTraitItalic;
    if (_EdenPostFixedPitch(cg)) traits |= kCTFontTraitMonoSpace;
    return traits;
}

CTFontSymbolicTraits CTFontGetSymbolicTraits(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return 0;
    return _EdenSymbolicTraitsForCGFont([kt cgFont]);
}

/* Normalized weight trait, measured on the host per OS/2 weight class. */
double _EdenWeightTrait(unsigned weight) {
    static const struct { unsigned weight; double value; } table[] = {
        { 50, -0.75 }, { 100, -0.6 }, { 200, -0.4 }, { 300, -0.23 }, { 400, 0.0 },
        { 500, 0.2 }, { 600, 0.3 }, { 700, 0.4 }, { 800, 0.6 }, { 900, 0.8 }, { 1000, 1.0 },
    };
    const int count = sizeof(table) / sizeof(table[0]);
    if (weight <= table[0].weight) return (double)(float)table[0].value;
    for (int i = 1; i < count; i++) {
        if (weight <= table[i].weight) {
            double span = (double)(table[i].weight - table[i - 1].weight);
            double t = (weight - table[i - 1].weight) / span;
            return (double)(float)(table[i - 1].value + t * (table[i].value - table[i - 1].value));
        }
    }
    return (double)(float)table[count - 1].value;
}

CFDictionaryRef CTFontCopyTraits(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    CGFontRef cg = [kt cgFont];
    unsigned short weight = 400, width = 5;
    _EdenOS2(cg, &weight, &width, NULL, NULL, NULL);
    CGFloat italicAngle = CGFontGetItalicAngle(cg);
    /* +0 normalizes the negative zero of -0.0/180. */
    double slant = -italicAngle / 180.0 + 0.0;
    NSDictionary *traits = [NSDictionary dictionaryWithObjectsAndKeys:
        [NSNumber numberWithUnsignedInt:(unsigned)CTFontGetSymbolicTraits(font)], (id)kCTFontSymbolicTrait,
        [NSNumber numberWithDouble:_EdenWeightTrait(weight)], (id)kCTFontWeightTrait,
        [NSNumber numberWithDouble:((double)width - 5.0) * 0.1], (id)kCTFontWidthTrait,
        [NSNumber numberWithDouble:slant], (id)kCTFontSlantTrait,
        nil];
    return (CFDictionaryRef)[traits retain];
}

/* Host-measured: GetWeight/GetWidth return the same normalized values as the
   kCTFontWeightTrait/kCTFontWidthTrait entries of CTFontCopyTraits. */
CGFloat CTFontGetWeight(CTFontRef font) {
    CFDictionaryRef traits = CTFontCopyTraits(font);
    if (traits == NULL) return 0;
    NSNumber *weight = (NSNumber *)CFDictionaryGetValue(traits, kCTFontWeightTrait);
    CGFloat value = weight ? (CGFloat)[weight doubleValue] : 0;
    CFRelease(traits);
    return value;
}

CGFloat CTFontGetWidth(CTFontRef font) {
    CFDictionaryRef traits = CTFontCopyTraits(font);
    if (traits == NULL) return 0;
    NSNumber *width = (NSNumber *)CFDictionaryGetValue(traits, kCTFontWidthTrait);
    CGFloat value = width ? (CGFloat)[width doubleValue] : 0;
    CFRelease(traits);
    return value;
}

CFStringRef CTFontCopyStringForGlyph(CTFontRef font, CGGlyph glyph) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return CFStringCreateWithCharacters(NULL, NULL, 0);
    return [kt copyStringForGlyph:glyph];
}

/* Host-measured: the largest advance over every glyph of the font. */
CGFloat CTFontGetMaximumAdvance(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return 0;
    unsigned count = [kt numberOfGlyphs];
    if (count == 0) return 0;
    CGGlyph *glyphs = malloc(count * sizeof(CGGlyph));
    CGSize *advances = malloc(count * sizeof(CGSize));
    if (glyphs == NULL || advances == NULL) { free(glyphs); free(advances); return 0; }
    for (unsigned i = 0; i < count; i++) glyphs[i] = (CGGlyph)i;
    [kt getAdvancements:advances forGlyphs:glyphs count:count];
    CGFloat maximum = 0;
    for (unsigned i = 0; i < count; i++) if (advances[i].width > maximum) maximum = advances[i].width;
    free(glyphs); free(advances);
    return maximum;
}

CFStringRef CTFontGetTextStyle(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    return (CFStringRef)[kt uiUsage];
}

/* ---- creation ---- */

CTFontRef CTFontCreateWithGraphicsFont(CGFontRef cgFont, CGFloat size, CGAffineTransform *xform, id attributes) {
    (void)attributes;
    if (cgFont == NULL) return NULL;
    KTFont *font = [[KTFont alloc] initWithFont:cgFont size:size];
    if (xform != NULL) {
        CGAffineTransform m = *xform;
        m.tx = 0; m.ty = 0;
        [font setMatrix:m];
    }
    return (CTFontRef)font;
}

CTFontRef CTFontCreateWithName(CFStringRef name, CGFloat size, CGAffineTransform *matrix) {
    return CTFontCreateWithNameAndOptions(name, size, matrix, 0);
}

CTFontRef CTFontCreateWithNameAndOptions(CFStringRef name, CGFloat size, CGAffineTransform *matrix, CTFontOptions options) {
    if (name == NULL) return NULL;
    if (options != 0) {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTFontCreateWithNameAndOptions options=0x%x ignored\n", (unsigned)options); }
    }
    CGFontRef cgFont = _EdenCTFontManagerCopyFontForName(name);
    if (cgFont == NULL) cgFont = _EdenCTFontManagerCopyFontForFamilyAndTraits(name, 0, 0.0);
    if (cgFont == NULL) cgFont = CGFontCreateWithFontName(name);
    if (cgFont == NULL) return NULL;
    KTFont *font = [[KTFont alloc] initWithFont:cgFont size:size];
    CGFontRelease(cgFont);
    if (CFStringCompare(name, CFSTR(".AppleSystemUIFont"), 0) == kCFCompareEqualTo)
        [font setIsUIFont:YES];
    if (matrix != NULL) {
        CGAffineTransform m = *matrix;
        m.tx = 0; m.ty = 0;
        [font setMatrix:m];
    }
    return (CTFontRef)font;
}

CTFontRef CTFontCreateWithFontDescriptor(CTFontDescriptorRef descriptor, CGFloat size, CGAffineTransform *matrix) {
    return CTFontCreateWithFontDescriptorAndOptions(descriptor, size, matrix, 0);
}

/* Symbolic bits and weight target carried by a descriptor's traits attribute. */
static void _EdenDescriptorTraits(CTFontDescriptorRef descriptor, CTFontSymbolicTraits *symbolic, double *weight, bool *hasWeight) {
    if (symbolic) *symbolic = 0;
    if (weight) *weight = 0;
    if (hasWeight) *hasWeight = false;
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc == NULL) return;
    id traits = [desc attributeForKey:kCTFontTraitsAttribute];
    if (![traits isKindOfClass:[NSDictionary class]]) return;
    NSDictionary *t = (NSDictionary *)traits;
    id sym = [t objectForKey:(id)kCTFontSymbolicTrait];
    if (sym != nil && symbolic) {
        if (CFGetTypeID((CFTypeRef)sym) == CFNumberGetTypeID()) {
            uint32_t s32 = 0;
            if (CFNumberGetValue((CFNumberRef)sym, kCFNumberSInt32Type, &s32))
                *symbolic = (CTFontSymbolicTraits)s32;
        } else if ([sym isKindOfClass:[NSNumber class]]) {
            *symbolic = (CTFontSymbolicTraits)[sym unsignedIntValue];
        }
    }
    id w = [t objectForKey:(id)kCTFontWeightTrait];
    if (w != nil) {
        double dv = 0.0;
        BOOL got = NO;
        if (CFGetTypeID((CFTypeRef)w) == CFNumberGetTypeID()) {
            got = CFNumberGetValue((CFNumberRef)w, kCFNumberDoubleType, &dv) ? YES : NO;
        } else if ([w isKindOfClass:[NSNumber class]]) {
            dv = [w doubleValue];
            got = YES;
        }
        if (got) {
            if (weight) *weight = dv;
            if (hasWeight) *hasWeight = true;
        }
    }
}

/* Resolves a family request to a face; the caller sets the matrix. */
static CTFontRef _EdenCreateFontForFamily(CFStringRef family, CTFontSymbolicTraits traits, double weight, CGFloat size) {
    CGFontRef cg = _EdenCTFontManagerCopyFontForFamilyAndTraits(family, traits, weight);
    if (cg == NULL) return NULL;
    KTFont *font = [[KTFont alloc] initWithFont:cg size:size];
    CGFontRelease(cg);
    return (CTFontRef)font;
}

static BOOL _EdenDictHasAxis(NSDictionary *dict, uint32_t tag, NSString *nameKey) {
    if (![dict isKindOfClass:[NSDictionary class]])
        return NO;
    if ([dict objectForKey:[NSNumber numberWithUnsignedInt:tag]] != nil)
        return YES;
    if ([dict objectForKey:[NSNumber numberWithInt:(int)tag]] != nil)
        return YES;
    if (nameKey != nil && [dict objectForKey:nameKey] != nil)
        return YES;
    return NO;
}

static BOOL _EdenFontHasFvar(CTFontRef font) {
    if (font == NULL)
        return NO;
    CFDataRef fvar = CGFontCopyTableForTag([(KTFont *)font cgFont], 'fvar');
    if (fvar != NULL) {
        CFRelease(fvar);
        return YES;
    }
    return NO;
}

CTFontRef CTFontCreateWithFontDescriptorAndOptions(CTFontDescriptorRef descriptor, CGFloat size, CGAffineTransform *matrix, CTFontOptions options) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc == NULL) return NULL;
    if (options != 0) {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTFontCreateWithFontDescriptorAndOptions options=0x%x ignored\n", (unsigned)options); }
    }
    if (size <= 0) {
        id s = [desc attributeForKey:kCTFontSizeAttribute];
        size = [s isKindOfClass:[NSNumber class]] ? [s doubleValue] : 12.0;
    }
    CTFontSymbolicTraits symbolic = 0;
    double weight = 0.0;
    bool hasWeight = false;
    _EdenDescriptorTraits(descriptor, &symbolic, &weight, &hasWeight);
    CTFontRef font = NULL;
    /* A descriptor copied from a font denotes that exact font, even when
       it is not installed under its PostScript name (data-provider fonts). */
    if ([desc sourceCGFont] != nil)
        font = [[KTFont alloc] initWithFont:(CGFontRef)[desc sourceCGFont] size:size];
    else {
        id name = [desc attributeForKey:kCTFontNameAttribute];
        if (name == nil) {
            id family = [desc attributeForKey:kCTFontFamilyNameAttribute];
            if (family == nil) family = [desc attributeForKey:kCTFontDisplayNameAttribute];
            if ([family isKindOfClass:[NSString class]]) {
                double resolvedWeight =
                    hasWeight ? weight : ((symbolic & kCTFontTraitBold) ? 0.4 : 0.0);
                font =
                    _EdenCreateFontForFamily((CFStringRef)family, symbolic, resolvedWeight, size);
            }
        }
        if (font == NULL) {
            if (![name isKindOfClass:[NSString class]]) name = @"Helvetica";
            font = CTFontCreateWithName((CFStringRef)name, size, NULL);
        }
    }
    if (font != NULL && matrix != NULL) {
        CGAffineTransform m = *matrix;
        m.tx = 0; m.ty = 0;
        [(KTFont *)font setMatrix:m];
    }
    id variation = [desc attributeForKey:kCTFontVariationAttribute];
    NSDictionary *varDict =
        [variation isKindOfClass:[NSDictionary class]] ? (NSDictionary *)variation : nil;
    if (font != NULL && (hasWeight || (symbolic & kCTFontTraitBold)) && _EdenFontHasFvar(font) &&
        !_EdenDictHasAxis(varDict, 'wght', @"Weight")) {
        double effWeight = hasWeight ? weight : 0.4;
        NSMutableDictionary *merged = [NSMutableDictionary dictionary];
        if (varDict != nil)
            [merged addEntriesFromDictionary:varDict];
        [merged setObject:[NSNumber numberWithDouble:KTWeightTraitToWght(effWeight)]
                   forKey:[NSNumber numberWithUnsignedInt:'wght']];
        varDict = merged;
    }
    if (font != NULL && varDict != nil)
        [(KTFont *)font setVariation:varDict];
    id usage = [desc attributeForKey:kCTFontDescriptorTextStyleAttribute];
    if (font != NULL && [usage isKindOfClass:[NSString class]]) {
        [(KTFont *)font setUIUsage:usage];
        if ([(NSString *)usage length] > 0)
            [(KTFont *)font setIsUIFont:YES];
    }
    if (font != NULL && CTFontDescriptorIsSystemUIFont(descriptor))
        [(KTFont *)font setIsUIFont:YES];
    return font;
}

CTFontRef CTFontCreateUIFontForLanguage(CTFontUIFontType uiFontType, CGFloat size, NSString *language) {
    return [[KTFont alloc] initWithUIFontType:uiFontType size:size language:language];
}

CTFontRef CTFontCreateCopyWithAttributes(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CTFontDescriptorRef attributes) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    CGFloat useSize = size > 0 ? size : CTFontGetSize(font);
    CGAffineTransform m = matrix ? *matrix : [kt matrix];
    m.tx = 0; m.ty = 0;
    /* No name override: clone the underlying CGFont directly. Going through
       CGFontCreateWithFontName fails for data-provider fonts, which are not
       installed under their PostScript name (host probe: font-copy-size). */
    _EdenCTFontDescriptor *attrDesc = (_EdenCTFontDescriptor *)attributes;
    id overrideName = attrDesc ? [attrDesc attributeForKey:kCTFontNameAttribute] : nil;
    id overrideFamily = attrDesc ? [attrDesc attributeForKey:kCTFontFamilyNameAttribute] : nil;
    id overrideTraits = attrDesc ? [attrDesc attributeForKey:kCTFontTraitsAttribute] : nil;
    if (overrideName == nil && overrideFamily == nil && overrideTraits != nil) {
        CTFontSymbolicTraits symbolic = 0;
        double weight = 0.0;
        bool hasWeight = false;
        _EdenDescriptorTraits(attributes, &symbolic, &weight, &hasWeight);
        if (!hasWeight) weight = (symbolic & kCTFontTraitBold) ? 0.4 : CTFontGetWeight(font);
        CFStringRef family = CTFontCopyFamilyName(font);
        CTFontRef resolved = family ? _EdenCreateFontForFamily(family, symbolic, weight, useSize) : NULL;
        if (family) CFRelease(family);
        if (resolved != NULL) {
            [(KTFont *)resolved setMatrix:m];
            if ([kt isUIFont])
                [(KTFont *)resolved setIsUIFont:YES];
            NSDictionary *variation = [kt variation];
            id add = [attrDesc attributeForKey:kCTFontVariationAttribute];
            NSMutableDictionary *merged = [NSMutableDictionary dictionary];
            if ([variation isKindOfClass:[NSDictionary class]])
                [merged addEntriesFromDictionary:variation];
            if ([add isKindOfClass:[NSDictionary class]])
                [merged addEntriesFromDictionary:add];
            if ((hasWeight || (symbolic & kCTFontTraitBold)) && _EdenFontHasFvar(resolved) &&
                !_EdenDictHasAxis(add, 'wght', @"Weight")) {
                [merged setObject:[NSNumber numberWithDouble:KTWeightTraitToWght(weight)]
                           forKey:[NSNumber numberWithUnsignedInt:'wght']];
            }
            if ([kt isUIFont] && _EdenFontHasFvar(resolved) &&
                !_EdenDictHasAxis(add, 'opsz', @"Optical Size")) {
                CGFloat opsz = useSize < 14.0 ? 14.0 : (useSize > 32.0 ? 32.0 : useSize);
                [merged setObject:[NSNumber numberWithDouble:(double)opsz]
                           forKey:[NSNumber numberWithUnsignedInt:'opsz']];
            }
            if ([merged count] > 0)
                [(KTFont *)resolved setVariation:merged];
            NSString *usage = [attrDesc attributeForKey:kCTFontDescriptorTextStyleAttribute];
            if (usage == nil) usage = [kt uiUsage];
            if ([usage isKindOfClass:[NSString class]]) [(KTFont *)resolved setUIUsage:usage];
            return resolved;
        }
    }
    if (overrideName == nil && overrideFamily == nil) {
        CGFontRef cg = [kt cgFont];
        if (cg != NULL) {
            KTFont *copy = [[KTFont alloc] initWithFont:cg size:useSize];
            [copy setMatrix:m];
            if ([kt isUIFont])
                [copy setIsUIFont:YES];
            NSDictionary *variation = [kt variation];
            id add = attrDesc ? [attrDesc attributeForKey:kCTFontVariationAttribute] : nil;
            NSMutableDictionary *merged = [NSMutableDictionary dictionary];
            if ([variation isKindOfClass:[NSDictionary class]])
                [merged addEntriesFromDictionary:variation];
            if ([add isKindOfClass:[NSDictionary class]])
                [merged addEntriesFromDictionary:add];
            if ([kt isUIFont] && _EdenFontHasFvar((CTFontRef)copy) &&
                !_EdenDictHasAxis(add, 'opsz', @"Optical Size")) {
                CGFloat opsz = useSize < 14.0 ? 14.0 : (useSize > 32.0 ? 32.0 : useSize);
                [merged setObject:[NSNumber numberWithDouble:(double)opsz]
                           forKey:[NSNumber numberWithUnsignedInt:'opsz']];
            }
            if ([merged count] > 0)
                [copy setVariation:merged];
            if ([kt uiUsage] != nil)
                [copy setUIUsage:[kt uiUsage]];
            return (CTFontRef)copy;
        }
    }
    CTFontDescriptorRef base = CTFontCopyFontDescriptor(font);
    if (base == NULL) return NULL;
    CFDictionaryRef attrs = attributes ? CTFontDescriptorCopyAttributes(attributes) : NULL;
    CTFontDescriptorRef merged = attrs ? CTFontDescriptorCreateCopyWithAttributes(base, attrs) : (CTFontDescriptorRef)CFRetain(base);
    if (attrs) CFRelease(attrs);
    CFRelease(base);
    if (merged == NULL) return NULL;
    CTFontRef result = CTFontCreateWithFontDescriptor(merged, useSize, &m);
    CFRelease(merged);
    return result;
}

/* Host-measured: the wanted bold/italic bits are applied on top of the font's
   own bits through the mask; a family with no such face gives NULL. */
CTFontRef CTFontCreateCopyWithSymbolicTraits(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CTFontSymbolicTraits symTraitValue, CTFontSymbolicTraits symTraitMask) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    CGFloat useSize = size > 0 ? size : CTFontGetSize(font);
    CTFontSymbolicTraits have = CTFontGetSymbolicTraits(font);
    CTFontSymbolicTraits want = (have & ~symTraitMask) | (symTraitValue & symTraitMask);
    /* Host probe: a trait the family cannot provide (e.g. condensed for Inter)
       makes the copy NULL; only bold/italic are matched to a face. */
    if ((want & ~have & ~(CTFontSymbolicTraits)(kCTFontTraitBold | kCTFontTraitItalic)) != 0) return NULL;
    CTFontRef result = NULL;
    CFStringRef family = CTFontCopyFamilyName(font);
    if (family) {
        double target = (want & kCTFontTraitBold) ? 0.4 : 0.0;
        result = _EdenCreateFontForFamily(family, want, target, useSize);
        CFRelease(family);
    }
    if (result == NULL) {
        if (want != have) return NULL;
        return CTFontCreateCopyWithAttributes(font, useSize, matrix, NULL);
    }
    CGAffineTransform m = matrix ? *matrix : [kt matrix];
    m.tx = 0; m.ty = 0;
    [(KTFont *)result setMatrix:m];
    return result;
}

/* Host-measured: same size and traits as the original font, resolved in the
   named family; NULL when the family or a matching face is absent. */
CTFontRef CTFontCreateCopyWithFamily(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CFStringRef family) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || family == NULL) return NULL;
    CGFloat useSize = size > 0 ? size : CTFontGetSize(font);
    CTFontRef result = _EdenCreateFontForFamily(family, CTFontGetSymbolicTraits(font), CTFontGetWeight(font), useSize);
    if (result == NULL) return NULL;
    CGAffineTransform m = matrix ? *matrix : [kt matrix];
    m.tx = 0; m.ty = 0;
    [(KTFont *)result setMatrix:m];
    return result;
}

/* CTFontCreateForString / WithLanguage are implemented after
   CTFontCopyNameForGlyph (host-pinned cascade semantics). */

/* ---- descriptor interop ---- */

CTFontDescriptorRef CTFontCopyFontDescriptor(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
    CFStringRef ps = CTFontCopyPostScriptName(font);
    CFURLRef url = ps ? _EdenCTFontManagerCopyURLForPostScriptName(ps) : NULL;
    if (ps) { [attrs setObject:(id)ps forKey:(id)kCTFontNameAttribute]; CFRelease(ps); }
    [attrs setObject:[NSNumber numberWithDouble:CTFontGetSize(font)] forKey:(id)kCTFontSizeAttribute];
    NSDictionary *variation = [kt variation];
    if ([variation isKindOfClass:[NSDictionary class]]) [attrs setObject:variation forKey:(id)kCTFontVariationAttribute];
    NSString *usage = [kt uiUsage];
    if (usage) [attrs setObject:usage forKey:(id)kCTFontDescriptorTextStyleAttribute];
    _EdenCTFontDescriptor *result = [[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)attrs];
    if (url) { [result setURL:url]; CFRelease(url); }
    [result setSourceCGFont:[kt cgFont]];
    _EdenCTFontDescriptorSetSystemUIFont((CTFontDescriptorRef)result, [kt isUIFont]);
    return (CTFontDescriptorRef)result;
}

CFTypeRef CTFontCopyAttribute(CTFontRef font, CFStringRef attribute) {
    CTFontDescriptorRef desc = CTFontCopyFontDescriptor(font);
    if (desc == NULL) return NULL;
    CFTypeRef value = CTFontDescriptorCopyAttribute(desc, attribute);
    CFRelease(desc);
    return value;
}

/* ---- naming ---- */

CGFloat CTFontGetSize(CTFontRef self) { return [self pointSize]; }
unsigned CTFontGetUnitsPerEm(CTFontRef font) { return (unsigned)CGFontGetUnitsPerEm([(KTFont *)font cgFont]); }
size_t CTFontGetGlyphCount(CTFontRef self) { return [self numberOfGlyphs]; }
bool CTFontGetGlyphsForCharacters(CTFontRef self, const unichar *characters, CGGlyph *glyphs, size_t count) {
    [self getGlyphs:glyphs forCharacters:characters length:(unsigned)count];
    for (size_t i = 0; i < count; i++) {
        if (glyphs[i] == 0) return false;
        if (characters[i] >= 0xD800 && characters[i] <= 0xDBFF && i + 1 < count &&
            characters[i + 1] >= 0xDC00 && characters[i + 1] <= 0xDFFF) {
            i++; /* low surrogate slot is 0 by CoreText convention */
        }
    }
    return true;
}
CGRect CTFontGetBoundingBox(CTFontRef self) { return [self boundingRect]; }
CGFloat CTFontGetUnderlinePosition(CTFontRef self) { return [self underlinePosition]; }
CGFloat CTFontGetUnderlineThickness(CTFontRef self) { return [self underlineThickness]; }
CGFloat CTFontGetAscent(CTFontRef self) { return [self ascender]; }
CGFloat CTFontGetDescent(CTFontRef self) {
    if (self == NULL) return 0;
    CGFloat d = [self descender];
    /* KTFont -descender returns positive CoreText descent, whereas toll-free
       bridged NSFont -descender returns AppKit's negative descender. */
    return [(id)self isKindOfClass:[KTFont class]] ? d : -d;
}
CGFloat CTFontGetLeading(CTFontRef self) { return [self leading]; }
CGFloat CTFontGetSlantAngle(CTFontRef self) { return [self italicAngle]; }
CGFloat CTFontGetXHeight(CTFontRef self) { return [self xHeight]; }
CGFloat CTFontGetCapHeight(CTFontRef self) { return [self capHeight]; }
CGPathRef CTFontCreatePathForGlyph(CTFontRef self, CGGlyph glyph, const CGAffineTransform *xform) {
    if (self == NULL)
        return NULL;
    return (CGPathRef)[self createPathForGlyph:glyph transform:xform];
}

CFStringRef CTFontCopyPostScriptName(CTFontRef self) {
    KTFont *kt = (KTFont *)self;
    if (kt == NULL) return NULL;
    CFStringRef ps = _EdenCopyNameEntry([kt cgFont], _EdenNameIDPostScript);
    if (ps) return ps;
    CFStringRef full = CTFontCopyFullName(self);
    if (full == NULL) return NULL;
    NSString *s = [(NSString *)full stringByReplacingOccurrencesOfString:@" " withString:@""];
    CFRelease(full);
    return (CFStringRef)[s copy];
}

CFStringRef CTFontCopyFamilyName(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    CFStringRef family = _EdenCopyNameEntry([kt cgFont], _EdenNameIDTypographyFamily);
    if (family) return family;
    return _EdenCopyNameEntry([kt cgFont], _EdenNameIDFamily);
}

CFStringRef CTFontCopyFullName(CTFontRef self) {
    KTFont *kt = (KTFont *)self;
    if (kt == NULL) return NULL;
    CFStringRef full = _EdenCopyNameEntry([kt cgFont], _EdenNameIDFull);
    if (full) return full;
    return [self copyName];
}

CFStringRef CTFontCopyDisplayName(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    CFStringRef display = _EdenCopyNameEntry([kt cgFont], _EdenNameIDFull);
    if (display) return display;
    return CTFontCopyFamilyName(font);
}

CFStringRef CTFontCopyName(CTFontRef font, CFStringRef nameKey) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || nameKey == NULL) return NULL;
    if (CFEqual(nameKey, kCTFontFamilyNameKey)) return CTFontCopyFamilyName(font);
    return _EdenCopyNameEntry([kt cgFont], _EdenNameIDForKey(nameKey));
}

CFStringRef CTFontCopyLocalizedName(CTFontRef font, CFStringRef nameKey, CFStringRef *actualLanguage) {
    CFStringRef value = CTFontCopyName(font, nameKey);
    if (actualLanguage) *actualLanguage = value ? (CFStringRef)CFRetain(CFSTR("en")) : NULL;
    return value;
}

/* ---- metrics ---- */

CGAffineTransform CTFontGetMatrix(CTFontRef font) {
    if (font == NULL || ![(id)font isKindOfClass:[KTFont class]]) return CGAffineTransformIdentity;
    KTFont *kt = (KTFont *)font;
    /* Host probe: the stored matrix without its translation. */
    CGAffineTransform m = [kt matrix];
    m.tx = 0; m.ty = 0;
    return m;
}

CFCharacterSetRef CTFontCopyCharacterSet(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    /* AppKit asks for this on every string it draws and the scan below costs tens
       of ms. Keyed by font object, not name: embedded fonts can share a name. */
    static char sCoverageKey;
    id owner = (id)[kt baseFont];
    id cached = owner != nil ? objc_getAssociatedObject(owner, &sCoverageKey) : nil;
    if (cached != nil) return (CFCharacterSetRef)CFRetain((CFTypeRef)cached);
    CFMutableCharacterSetRef result = CFCharacterSetCreateMutable(NULL);
    if (result == NULL) return NULL;
    /* Coverage via the font's own glyph resolution, chunked: the O2Font
       covered-set NSCharacterSet path returns empty on Eden. */
    unichar start = 0;
    bool inRange = false;
    enum { CHUNK = 4096 };
    unichar chars[CHUNK];
    CGGlyph glyphs[CHUNK];
    for (unsigned base = 0; base < 0x10000; base += CHUNK) {
        for (unsigned i = 0; i < CHUNK; i++) chars[i] = (unichar)(base + i);
        [kt getGlyphs:glyphs forCharacters:chars length:CHUNK];
        for (unsigned i = 0; i < CHUNK; i++) {
            unsigned c = base + i;
            bool member = glyphs[i] != 0;
            if (member && !inRange) { start = (unichar)c; inRange = true; }
            else if (!member && inRange) {
                CFRange r = CFRangeMake(start, c - start);
                CFCharacterSetAddCharactersInRange(result, r);
                inRange = false;
            }
        }
    }
    if (inRange) CFCharacterSetAddCharactersInRange(result, CFRangeMake(start, 0x10000 - start));
    /* Also include SMP emoji/symbol coverage (U+1F000..U+1FAFF). */
    O2Font *o2 = (O2Font *)[kt cgFont];
    if (o2 != nil) {
        uint32_t smpStart = 0;
        bool smpIn = false;
        for (uint32_t cp = 0x1F000u; cp <= 0x1FAFFu; cp++) {
            bool member = [o2 glyphForCodePoint:cp] != 0;
            if (member && !smpIn) { smpStart = cp; smpIn = true; }
            else if (!member && smpIn) {
                CFCharacterSetAddCharactersInRange(result, CFRangeMake((CFIndex)smpStart, (CFIndex)(cp - smpStart)));
                smpIn = false;
            }
        }
        if (smpIn) {
            CFCharacterSetAddCharactersInRange(result, CFRangeMake((CFIndex)smpStart, (CFIndex)(0x1FB00u - smpStart)));
        }
    }
    CFCharacterSetRef coverage = CFCharacterSetCreateCopy(NULL, result);
    CFRelease(result);
    if (owner != nil && coverage != NULL)
        objc_setAssociatedObject(owner, &sCoverageKey, (id)coverage, OBJC_ASSOCIATION_RETAIN);
    return coverage;
}

CFStringEncoding CTFontGetStringEncoding(CTFontRef font) {
    CFCharacterSetRef set = CTFontCopyCharacterSet(font);
    bool hasA = set ? CFCharacterSetIsCharacterMember(set, 'A') : false;
    if (set) CFRelease(set);
    return hasA ? kCFStringEncodingMacRoman : kCFStringEncodingUnicode;
}

CFArrayRef CTFontCopySupportedLanguages(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    CFMutableArrayRef langs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    CFDataRef data = CGFontCopyTableForTag([kt cgFont], 'name');
    if (data) {
        const unsigned char *p = CFDataGetBytePtr(data);
        CFIndex len = CFDataGetLength(data);
        if (len >= 6) {
            unsigned count = (p[2] << 8) | p[3];
            for (unsigned i = 0; i < count; i++) {
                const unsigned char *r = p + 6 + i * 12;
                if (r + 12 > p + len) break;
                unsigned platform = (r[0] << 8) | r[1];
                unsigned language = (r[4] << 8) | r[5];
                const char *code = NULL;
                if (platform == 3 && language == 0x409) code = "en";
                else if (platform == 3 && language == 0x40c) code = "fr";
                else if (platform == 3 && language == 0x407) code = "de";
                else if (platform == 3 && language == 0x40a) code = "es";
                else if (platform == 1 && language == 0) code = "en";
                else if (platform == 1 && language == 1) code = "fr";
                if (code == NULL) continue;
                CFStringRef s = CFStringCreateWithCString(NULL, code, kCFStringEncodingUTF8);
                if (s && !CFArrayContainsValue(langs, CFRangeMake(0, CFArrayGetCount(langs)), s)) CFArrayAppendValue(langs, s);
                if (s) CFRelease(s);
            }
        }
        CFRelease(data);
    }
    if (CFArrayGetCount(langs) == 0) CFArrayAppendValue(langs, CFSTR("en"));
    return langs;
}

CFArrayRef CTFontCopyDefaultCascadeListForLanguages(CTFontRef font, CFArrayRef languagePrefList) {
    (void)languagePrefList;
    CTFontDescriptorRef desc = font ? CTFontCopyFontDescriptor(font) : NULL;
    CFArrayRef cascade = desc ? (CFArrayRef)CTFontDescriptorCopyAttribute(desc, kCTFontCascadeListAttribute) : NULL;
    if (desc) CFRelease(desc);
    if (cascade) return cascade;
    /* Deterministic global fallback cascade shared identically on arm64 and amd64.
       Monospaced parent fonts (e.g. JetBrainsMono) MUST cascade to DejaVuSansMono
       before proportional DejaVuSans so terminal Braille/box-drawing stays fixed-width. */
    static const char *const kProportionalCascade[] = {
        "Inter-Regular",          "LiberationSans-Regular",
        "LiberationSerif-Regular", "DejaVuSans",
        "NotoSansDevanagari-Regular", "NotoSansBengali-Regular",
        "NotoSansTelugu-Regular", "NotoSansTamil-Regular",
        "NotoSansGujarati-Regular", "NotoSansKannada-Regular",
        "NotoSansMalayalam-Regular", "NotoSansGurmukhi-Regular",
        "NotoSansSymbols2-Regular", "Noto Color Emoji",
    };
    static const char *const kMonoCascade[] = {
        "JetBrainsMono-Regular",  "DejaVuSansMono",
        "LiberationMono-Regular", "DejaVuSans",
        "NotoSansDevanagari-Regular", "NotoSansBengali-Regular",
        "NotoSansTelugu-Regular", "NotoSansTamil-Regular",
        "NotoSansGujarati-Regular", "NotoSansKannada-Regular",
        "NotoSansMalayalam-Regular", "NotoSansGurmukhi-Regular",
        "NotoSansSymbols2-Regular", "Noto Color Emoji",
    };
    BOOL isMono = font ? ((CTFontGetSymbolicTraits(font) & kCTFontTraitMonoSpace) != 0) : NO;
    const char *const *cascadeNames = isMono ? kMonoCascade : kProportionalCascade;
    size_t cascadeCount = isMono ? (sizeof(kMonoCascade) / sizeof(kMonoCascade[0]))
                                 : (sizeof(kProportionalCascade) / sizeof(kProportionalCascade[0]));
    CFStringRef selfPS = font ? CTFontCopyPostScriptName(font) : NULL;
    CGFloat sz = font ? CTFontGetSize(font) : 12.0;
    CFMutableArrayRef list =
        CFArrayCreateMutable(NULL, (CFIndex)cascadeCount, &kCFTypeArrayCallBacks);
    for (size_t i = 0; i < cascadeCount; i++) {
        CFStringRef ps = CFStringCreateWithCString(NULL, cascadeNames[i], kCFStringEncodingUTF8);
        if (ps == NULL) continue;
        if (selfPS != NULL && CFEqual(selfPS, ps)) { CFRelease(ps); continue; }
        CTFontDescriptorRef d = CTFontDescriptorCreateWithNameAndSize(ps, sz);
        CFRelease(ps);
        if (d != NULL) {
            CFArrayAppendValue(list, d);
            CFRelease(d);
        }
    }
    if (selfPS) CFRelease(selfPS);
    return list;
}

CGGlyph CTFontGetGlyphWithName(CTFontRef font, CFStringRef glyphName) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || glyphName == NULL) return 0;
    return CGFontGetGlyphWithGlyphName([kt cgFont], glyphName);
}

CFStringRef CTFontCopyNameForGlyph(CTFontRef font, CGGlyph glyph) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    return CGFontCopyGlyphNameForGlyph([kt cgFont], glyph);
}

/* Ligature caret positions from the GDEF LigCaretList (host probe:
   Avestan glyph 72 format-1 caret 906 units returns 906*size/upem; the
   return value is the total caret count even when the buffer is smaller).
   Format 2/3 carets have no host example on this machine and contribute
   their x/value field scaled the same way. */
CFIndex CTFontGetLigatureCaretPositions(CTFontRef font, CGGlyph glyph, CGFloat *positions, CFIndex maxPositions) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || [kt cgFont] == NULL) return 0;
    CGFloat size = CTFontGetSize(font);
    CGFloat upem = CTFontGetUnitsPerEm(font);
    if (upem <= 0) return 0;
    CFDataRef data = CGFontCopyTableForTag([kt cgFont], 'GDEF');
    if (data == NULL) return 0;
    const unsigned char *p = CFDataGetBytePtr(data);
    CFIndex len = CFDataGetLength(data);
    CFIndex result = 0;
    if (len >= 12) {
        unsigned ligOff = (p[8] << 8) | p[9];
        if (ligOff != 0 && (CFIndex)ligOff + 4 <= len) {
            const unsigned char *lig = p + ligOff;
            unsigned covOff = (lig[0] << 8) | lig[1];
            unsigned ligCount = (lig[2] << 8) | lig[3];
            const unsigned char *cov = lig + covOff;
            if (cov >= p && cov + 4 <= p + len) {
                unsigned fmt = (cov[0] << 8) | cov[1];
                CFIndex glyphIndex = -1;
                if (fmt == 1) {
                    unsigned n = (cov[2] << 8) | cov[3];
                    for (unsigned i = 0; i < n && cov + 4 + (CFIndex)i * 2 + 2 <= p + len; i++) {
                        if (((cov[4 + i * 2] << 8) | cov[5 + i * 2]) == glyph) { glyphIndex = i; break; }
                    }
                } else if (fmt == 2) {
                    unsigned nr = (cov[2] << 8) | cov[3];
                    CFIndex idx = 0;
                    for (unsigned i = 0; i < nr; i++) {
                        const unsigned char *r = cov + 4 + (CFIndex)i * 6;
                        if (r + 6 > p + len) break;
                        unsigned a = (r[0] << 8) | r[1], b = (r[2] << 8) | r[3];
                        if (glyph < a) break;
                        if (glyph <= b) { glyphIndex = idx + (glyph - a); break; }
                        idx += b - a + 1;
                    }
                }
                if (glyphIndex >= 0 && glyphIndex < ligCount && lig + 4 + glyphIndex * 2 + 2 <= p + len) {
                    unsigned goff = (lig[4 + glyphIndex * 2] << 8) | lig[5 + glyphIndex * 2];
                    const unsigned char *lg = lig + goff;
                    if (goff != 0 && lg >= p && lg + 2 <= p + len) {
                        unsigned compCount = (lg[0] << 8) | lg[1];
                        for (unsigned i = 0; i < compCount; i++) {
                            const unsigned char *offp = lg + 2 + (CFIndex)i * 2;
                            if (offp + 2 > p + len) break;
                            unsigned coff = (offp[0] << 8) | offp[1];
                            if (coff == 0) continue;
                            const unsigned char *cv = lg + coff;
                            if (cv + 4 > p + len) continue;
                            unsigned cfmt = (cv[0] << 8) | cv[1];
                            int32_t value = 0;
                            if (cfmt == 1) value = (int16_t)((cv[2] << 8) | cv[3]);
                            else if (cfmt == 2 && cv + 6 <= p + len) value = (int16_t)((cv[2] << 8) | cv[3]);
                            else if (cfmt == 3 && cv + 4 <= p + len) value = (int16_t)((cv[2] << 8) | cv[3]);
                            else continue;
                            if (positions && result < maxPositions)
                                positions[result] = value * size / upem;
                            result++;
                        }
                    }
                }
            }
        }
    }
    CFRelease(data);
    return result;
}

static BOOL _EdenFontCoversChars(CTFontRef font, const unichar *chars, CFIndex count) {
    if (font == NULL || chars == NULL || count <= 0) return NO;
    O2Font *o2 = (O2Font *)[(KTFont *)font cgFont];
    if (o2 == nil) return NO;
    for (CFIndex i = 0; i < count; i++) {
        uint32_t cp = chars[i];
        if (cp == 0x0000u || (cp >= 0xFE00u && cp <= 0xFE0Fu) || cp == 0x200Du || cp == 0x20E3u)
            continue;
        if (cp >= 0xD800u && cp <= 0xDBFFu && i + 1 < count) {
            uint32_t lo = chars[i + 1];
            if (lo >= 0xDC00u && lo <= 0xDFFFu) {
                cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                i++;
            }
        }
        if ([o2 glyphForCodePoint:cp] == 0) return NO;
    }
    return YES;
}

/* Host probe: a range the current font covers (including empty) returns
   the current font itself; an out-of-bounds range returns NULL; otherwise
   walk the deterministic global cascade list first, then installed/registered
   fonts, returning the first font covering the whole range (or first cluster).
   When no installed font covers the range (control chars, unmapped PUA,
   noncharacters, unassigned codepoints), macOS never returns NULL — retain
   and return currentFont as the safe fallback without stderr spam. */
static CTFontRef _EdenCreateForString(CTFontRef currentFont, CFStringRef string, CFRange range) {
    if (currentFont == NULL || string == NULL) return NULL;
    CFIndex total = CFStringGetLength(string);
    if (range.location < 0 || range.length < 0 || range.location + range.length > total) return NULL;
    if (range.length == 0) return (CTFontRef)[(id)currentFont retain];
    unichar *chars = malloc((size_t)range.length * sizeof(unichar));
    if (chars == NULL) return NULL;
    CFStringGetCharacters(string, range, chars);
    CFIndex firstClusterLen = 1;
    if (range.length >= 2 && chars[0] >= 0xD800 && chars[0] <= 0xDBFF &&
        chars[1] >= 0xDC00 && chars[1] <= 0xDFFF) {
        firstClusterLen = 2;
    }
    CTFontRef result = NULL;
    if (_EdenFontCoversChars(currentFont, chars, range.length)) {
        result = (CTFontRef)[(id)currentFont retain];
    } else {
        CGFloat size = CTFontGetSize(currentFont);
        BOOL currentCoversFirst = _EdenFontCoversChars(currentFont, chars, firstClusterLen);
        CTFontRef firstCharFont = NULL;
        /* 1. Walk deterministic default cascade list first. */
        CFArrayRef cascade = CTFontCopyDefaultCascadeListForLanguages(currentFont, NULL);
        if (cascade != NULL) {
            for (CFIndex i = 0; i < CFArrayGetCount(cascade) && result == NULL; i++) {
                CTFontDescriptorRef desc = (CTFontDescriptorRef)CFArrayGetValueAtIndex(cascade, i);
                CTFontRef cand = CTFontCreateWithFontDescriptor(desc, size, NULL);
                if (cand == NULL) continue;
                if (_EdenFontCoversChars(cand, chars, range.length)) result = cand;
                else if (!currentCoversFirst && firstCharFont == NULL &&
                         _EdenFontCoversChars(cand, chars, firstClusterLen)) firstCharFont = cand;
                else CFRelease(cand);
            }
            CFRelease(cascade);
        }
        /* 2. Fall back to scanning installed/registered font URLs. */
        if (result == NULL) {
            CFArrayRef urls = CTFontManagerCopyAvailableFontURLs();
            if (urls != NULL) {
                for (CFIndex i = 0; i < CFArrayGetCount(urls) && result == NULL; i++) {
                    CFURLRef url = (CFURLRef)CFArrayGetValueAtIndex(urls, i);
                    CFArrayRef descs = CTFontManagerCreateFontDescriptorsFromURL(url);
                    if (descs == NULL) continue;
                    for (CFIndex d = 0; d < CFArrayGetCount(descs) && result == NULL; d++) {
                        CTFontDescriptorRef desc = (CTFontDescriptorRef)CFArrayGetValueAtIndex(descs, d);
                        CTFontRef cand = CTFontCreateWithFontDescriptor(desc, size, NULL);
                        if (cand == NULL) continue;
                        if (_EdenFontCoversChars(cand, chars, range.length)) result = cand;
                        else if (!currentCoversFirst && firstCharFont == NULL &&
                                 _EdenFontCoversChars(cand, chars, firstClusterLen)) firstCharFont = cand;
                        else CFRelease(cand);
                    }
                    CFRelease(descs);
                }
                CFRelease(urls);
            }
        }
        if (result == NULL) {
            if (currentCoversFirst) {
                result = (CTFontRef)[(id)currentFont retain];
            } else if (firstCharFont != NULL) {
                result = firstCharFont;
                firstCharFont = NULL;
            } else {
                result = (CTFontRef)[(id)currentFont retain];
            }
        }
        if (firstCharFont != NULL) CFRelease(firstCharFont);
    }
    free(chars);
    return result;
}

CTFontRef CTFontCreateForString(CTFontRef currentFont, CFStringRef string, CFRange range) {
    return _EdenCreateForString(currentFont, string, range);
}

CTFontRef CTFontCreateForStringWithLanguage(CTFontRef currentFont, CFStringRef string, CFRange range, CFStringRef language) {
    (void)language;
    return _EdenCreateForString(currentFont, string, range);
}

/* OS/2 sTypoAscender/sTypoDescender in font units, or NO when the table is
   missing. Vertical layout uses them, not the hhea metrics (host probe:
   Tahoma vadv is 1989 units, vtrans.y -1566, while its ascent is 2049). */
static BOOL _EdenTypoMetrics(CGFontRef cg, int16_t *ascender, int16_t *descender) {
    CFDataRef os2 = cg ? CGFontCopyTableForTag(cg, 'OS/2') : NULL;
    if (os2 == NULL) return NO;
    BOOL ok = NO;
    if (CFDataGetLength(os2) >= 72) {
        const uint8_t *p = CFDataGetBytePtr(os2);
        if (ascender) *ascender = (int16_t)((p[68] << 8) | p[69]);
        if (descender) *descender = (int16_t)((p[70] << 8) | p[71]);
        ok = YES;
    }
    CFRelease(os2);
    return ok;
}

static CGFloat _EdenScaleUnits(CGFloat units, CGFloat size, CGFloat upem) {
    return upem > 0 ? units * size / upem : 0;
}

static int _EdenGlyphAdvanceUnits(KTFont *kt, CGGlyph glyph) {
    int advance = 0;
    CGFontGetGlyphAdvances([kt cgFont], &glyph, 1, &advance);
    return advance;
}

/* Vertical origin of a glyph (host probe): an inked glyph is centred on half
   its hmtx advance (integer font units, so 1413/2 is 706) and lifted by the
   OS/2 typo ascender; an empty glyph has no vertical origin at all. */
static CGSize _EdenVerticalTranslation(CTFontRef font, KTFont *kt, CGGlyph glyph) {
    if (CGRectIsEmpty([kt inkBoundsForGlyph:glyph])) return CGSizeZero;
    CGFloat size = CTFontGetSize(font), upem = CTFontGetUnitsPerEm(font);
    int16_t typoAsc = 0, typoDesc = 0;
    CGFloat y = -CTFontGetAscent(font);
    if (_EdenTypoMetrics([kt cgFont], &typoAsc, &typoDesc)) y = -_EdenScaleUnits((CGFloat)typoAsc, size, upem);
    int advance = _EdenGlyphAdvanceUnits(kt, glyph);
    return CGSizeMake(-_EdenScaleUnits((CGFloat)(advance / 2), size, upem), y);
}

CGRect CTFontGetBoundingRectsForGlyphs(CTFontRef font, CTFontOrientation orientation, const CGGlyph *glyphs, CGRect *boundingRects, CFIndex count) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || glyphs == NULL || count <= 0) return CGRectNull;
    CGFloat size = CTFontGetSize(font);
    CGFloat upem = CTFontGetUnitsPerEm(font);
    BOOL vertical = orientation == kCTFontOrientationVertical;
    CGFloat typoAsc = CTFontGetAscent(font);
    if (vertical) {
        int16_t ta = 0, td = 0;
        if (_EdenTypoMetrics([kt cgFont], &ta, &td)) typoAsc = _EdenScaleUnits((CGFloat)ta, size, upem);
    }
    CGRect unionRect = CGRectNull;
    for (CFIndex i = 0; i < count; i++) {
        CGRect r = [kt inkBoundsForGlyph:glyphs[i]];
        if (upem > 0) {
            r.origin.x = r.origin.x * size / upem;
            r.origin.y = r.origin.y * size / upem;
            r.size.width = r.size.width * size / upem;
            r.size.height = r.size.height * size / upem;
        }
        if (vertical) {
            /* Host: the horizontal ink box rotated into vertical layout
               (width/height swapped, x from the typo ascender, y from the
               vertical origin); an empty glyph keeps an empty box. */
            if (CGRectIsEmpty(r)) r = CGRectZero;
            else {
                CGSize t = _EdenVerticalTranslation(font, kt, glyphs[i]);
                r = CGRectMake(typoAsc - (r.origin.y + r.size.height), t.width + r.origin.x,
                               r.size.height, r.size.width);
            }
        }
        if (boundingRects) boundingRects[i] = r;
        if (!CGRectIsEmpty(r)) unionRect = CGRectIsNull(unionRect) ? r : CGRectUnion(unionRect, r);
    }
    return CGRectIsNull(unionRect) ? CGRectZero : unionRect;
}

/* Host: optical bounds are the layout box of each glyph (full advance, the
   ascent-to-descent band), not the ink box, for these TTF fonts. */
CGRect CTFontGetOpticalBoundsForGlyphs(CTFontRef font, const CGGlyph *glyphs, CGRect *boundingRects, CFIndex count, CFOptionFlags options) {
    (void)options;
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || glyphs == NULL || count <= 0) return CGRectNull;
    CGFloat size = CTFontGetSize(font);
    CGFloat upem = CTFontGetUnitsPerEm(font);
    CGFloat ascent = CTFontGetAscent(font), descent = CTFontGetDescent(font);
    CGRect unionRect = CGRectNull;
    for (CFIndex i = 0; i < count; i++) {
        CGRect r = CGRectMake(0, -descent, _EdenScaleUnits((CGFloat)_EdenGlyphAdvanceUnits(kt, glyphs[i]), size, upem),
                              ascent + descent);
        if (boundingRects) boundingRects[i] = r;
        if (!CGRectIsEmpty(r)) unionRect = CGRectIsNull(unionRect) ? r : CGRectUnion(unionRect, r);
    }
    return unionRect;
}

/* Vertical advances are (advance, 0) on the host, not (0, advance): inked
   glyphs use the OS/2 typo height, empty ones their horizontal advance. */
double CTFontGetAdvancesForGlyphs(CTFontRef self, CTFontOrientation orientation, const CGGlyph *glyphs, CGSize *advances, size_t count) {
    KTFont *kt = (KTFont *)self;
    if (kt == NULL) return 0;
    if (orientation == kCTFontOrientationVertical) {
        CGFloat size = CTFontGetSize(self), upem = CTFontGetUnitsPerEm(self);
        int16_t typoAsc = 0, typoDesc = 0;
        BOOL typo = _EdenTypoMetrics([kt cgFont], &typoAsc, &typoDesc);
        CGFloat vheight = typo ? _EdenScaleUnits((CGFloat)(typoAsc - typoDesc), size, upem) : 0;
        CGFloat sum = 0;
        for (size_t i = 0; i < count; i++) {
            CGFloat width;
            if (CGRectIsEmpty([kt inkBoundsForGlyph:glyphs[i]]))
                width = _EdenScaleUnits((CGFloat)_EdenGlyphAdvanceUnits(kt, glyphs[i]), size, upem);
            else width = vheight;
            if (advances) advances[i] = CGSizeMake(width, 0);
            sum += width;
        }
        return sum;
    }
    if (advances) {
        [kt getAdvancements:advances forGlyphs:glyphs count:(unsigned)count];
    }
    double total = 0;
    for (size_t i = 0; i < count; i++) {
        CGSize a = CGSizeZero;
        [kt getAdvancements:&a forGlyphs:&glyphs[i] count:1];
        total += a.width;
    }
    return total;
}

void CTFontGetVerticalTranslationsForGlyphs(CTFontRef font, const CGGlyph *glyphs, CGSize *translations, CFIndex count) {
    KTFont *kt = (KTFont *)font;
    if (translations == NULL || glyphs == NULL || kt == NULL) return;
    for (CFIndex i = 0; i < count; i++) translations[i] = _EdenVerticalTranslation(font, kt, glyphs[i]);
}

CGFontRef CTFontCopyGraphicsFont(CTFontRef font, CTFontDescriptorRef *attributes) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    if (attributes) *attributes = CTFontCopyFontDescriptor(font);
    return CGFontRetain([kt cgFont]);
}

void CTFontDrawGlyphs(CTFontRef font, const CGGlyph *glyphs, const CGPoint *positions, size_t count, CGContextRef context) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || context == NULL || glyphs == NULL || positions == NULL || count == 0)
        return;
    CGContextSaveGState(context);
    CGContextSetFont(context, [kt cgFont]);
    CGContextSetFontSize(context, CTFontGetSize(font));
    if (!KTHarfBuzzFontHasColor(kt)) {
        CGContextShowGlyphsAtPositions(context, glyphs, positions, count);
    } else {
        size_t batchStart = 0;
        for (size_t i = 0; i < count; i++) {
            if (KTHarfBuzzGlyphHasColorPaint(kt, glyphs[i])) {
                if (i > batchStart) {
                    CGContextShowGlyphsAtPositions(context, glyphs + batchStart,
                                                   positions + batchStart, i - batchStart);
                }
                if (!KTHarfBuzzPaintGlyph(kt, glyphs[i], positions[i], context, NULL)) {
                    CGContextShowGlyphsAtPositions(context, &glyphs[i], &positions[i], 1);
                }
                batchStart = i + 1;
            }
        }
        if (batchStart < count) {
            CGContextShowGlyphsAtPositions(context, glyphs + batchStart, positions + batchStart,
                                           count - batchStart);
        }
    }
    CGContextRestoreGState(context);
}

typedef struct {
    unsigned tag;
    double min, def, max;
    unsigned short flags, nameID;
} _EdenVarAxis;

/* Returns the fvar axis count and a malloc'd array, or -1 when there is no fvar. */
static int _EdenReadVarAxes(CGFontRef cgFont, _EdenVarAxis **axesOut) {
    *axesOut = NULL;
    CFDataRef data = CGFontCopyTableForTag(cgFont, 'fvar');
    if (data == NULL) return -1;
    int count = -1;
    CFIndex len = CFDataGetLength(data);
    const unsigned char *p = CFDataGetBytePtr(data);
    if (len >= 16) {
        unsigned offset = (p[4] << 8) | p[5];
        unsigned n = (p[8] << 8) | p[9];
        unsigned size = (p[10] << 8) | p[11];
        if (size < 20) size = 20;
        if (n > 0 && (unsigned long long)offset + (unsigned long long)n * size <= (unsigned long long)len) {
            _EdenVarAxis *axes = calloc(n, sizeof(_EdenVarAxis));
            if (axes) {
                for (unsigned i = 0; i < n; i++) {
                    const unsigned char *r = p + offset + i * size;
                    axes[i].tag = ((unsigned)r[0] << 24) | (r[1] << 16) | (r[2] << 8) | r[3];
                    axes[i].min = (double)(int32_t)(((unsigned)r[4] << 24) | (r[5] << 16) | (r[6] << 8) | r[7]) / 65536.0;
                    axes[i].def = (double)(int32_t)(((unsigned)r[8] << 24) | (r[9] << 16) | (r[10] << 8) | r[11]) / 65536.0;
                    axes[i].max = (double)(int32_t)(((unsigned)r[12] << 24) | (r[13] << 16) | (r[14] << 8) | r[15]) / 65536.0;
                    axes[i].flags = (r[16] << 8) | r[17];
                    axes[i].nameID = (r[18] << 8) | r[19];
                }
                *axesOut = axes;
                count = (int)n;
            }
        }
    }
    CFRelease(data);
    return count;
}

CFArrayRef CTFontCopyVariationAxes(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    _EdenVarAxis *axes = NULL;
    int count = _EdenReadVarAxes([kt cgFont], &axes);
    if (count <= 0) { free(axes); return NULL; }
    CFMutableArrayRef result = CFArrayCreateMutable(NULL, count, &kCFTypeArrayCallBacks);
    for (int i = 0; i < count && result; i++) {
        CFMutableDictionaryRef axis = CFDictionaryCreateMutable(NULL, 6, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        if (axis == NULL) continue;
        CFNumberRef identifier = CFNumberCreate(NULL, kCFNumberSInt32Type, &axes[i].tag);
        CFNumberRef min = CFNumberCreate(NULL, kCFNumberDoubleType, &axes[i].min);
        CFNumberRef def = CFNumberCreate(NULL, kCFNumberDoubleType, &axes[i].def);
        CFNumberRef max = CFNumberCreate(NULL, kCFNumberDoubleType, &axes[i].max);
        CFStringRef name = _EdenCopyNameEntry([kt cgFont], axes[i].nameID);
        if (identifier) { CFDictionarySetValue(axis, kCTFontVariationAxisIdentifierKey, identifier); CFRelease(identifier); }
        if (min) { CFDictionarySetValue(axis, kCTFontVariationAxisMinimumValueKey, min); CFRelease(min); }
        if (def) { CFDictionarySetValue(axis, kCTFontVariationAxisDefaultValueKey, def); CFRelease(def); }
        if (max) { CFDictionarySetValue(axis, kCTFontVariationAxisMaximumValueKey, max); CFRelease(max); }
        if (name) { CFDictionarySetValue(axis, kCTFontVariationAxisNameKey, name); CFRelease(name); }
        if (axes[i].flags & 1) CFDictionarySetValue(axis, kCTFontVariationAxisHiddenKey, kCFBooleanTrue);
        CFArrayAppendValue(result, axis);
        CFRelease(axis);
    }
    free(axes);
    return result;
}

CFDictionaryRef CTFontCopyVariation(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    _EdenVarAxis *axes = NULL;
    int count = _EdenReadVarAxes([kt cgFont], &axes);
    if (count <= 0) { free(axes); return NULL; }
    NSMutableDictionary *result = [NSMutableDictionary dictionary];
    NSDictionary *explicitVariation = [kt variation];
    if ([explicitVariation isKindOfClass:[NSDictionary class]]) [result addEntriesFromDictionary:explicitVariation];
    free(axes);
    return (CFDictionaryRef)[result copy];
}

CFDataRef CTFontCopyTable(CTFontRef font, CTFontTableTag tag, CTFontTableOptions options) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || [kt cgFont] == NULL) return NULL;
    return CGFontCopyTableForTag([kt cgFont], tag);
}

CFArrayRef CTFontCopyAvailableTables(CTFontRef font, CTFontTableOptions options) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || [kt cgFont] == NULL) return NULL;
    NSArray *tags = O2FontCopyTableTags((O2FontRef)[kt cgFont]);
    NSUInteger count = [tags count];
    const void **values = count > 0 ? malloc(count * sizeof(void *)) : NULL;
    if (count > 0 && values == NULL) { [(id)tags release]; return NULL; }
    for (NSUInteger i = 0; i < count; i++)
        values[i] = (const void *)(uintptr_t)[[tags objectAtIndex:i] unsignedIntValue];
    CFArrayRef result = CFArrayCreate(NULL, values, count, NULL);
    free(values);
    [(id)tags release];
    return result;
}

bool CTFontHasTable(CTFontRef font, CTFontTableTag tag) {
    CFDataRef data = CTFontCopyTable(font, tag, kCTFontTableOptionNoOptions);
    if (data == NULL) return false;
    CFRelease(data);
    return true;
}

/* OpenType -> AAT feature derivation for CTFontCopyFeatures, fitted to host
   output across fonts (Inter, SFHebrew, Arial, Times, Verdana, Georgia,
   Courier New, Trebuchet, KefaIII, STIXTwoText): a synthetic type-0 entry
   leads, typed entries follow by type id with selectors sorted by id, then
   untyped entries (cvNN, dnom, numr, salt) in GSUB order. Fonts with an AAT
   'feat' table take Apple's AAT path instead (INFO_NEEDED, see
   Docs/compat/F90.md) and return NULL here. */
typedef struct {
    const unsigned char *p;
    CFIndex len;
} _EdenOTTable;

static unsigned _EdenOTU16(_EdenOTTable t, CFIndex off) {
    if (off < 0 || off + 2 > t.len) return 0;
    return (t.p[off] << 8) | t.p[off + 1];
}

typedef struct {
    uint32_t tag;
    unsigned nameID;
    CFIndex featureOff;
    CFIndex listBase;
} _EdenOTFeature;

static int _EdenReadOTFeatures(_EdenOTTable t, _EdenOTFeature **out) {
    *out = NULL;
    if (t.len < 10) return -1;
    unsigned listOff = _EdenOTU16(t, 6);
    if (listOff + 2 > (unsigned)t.len) return -1;
    unsigned count = _EdenOTU16(t, listOff);
    if (count == 0) return 0;
    _EdenOTFeature *feats = calloc(count, sizeof(_EdenOTFeature));
    if (feats == NULL) return -1;
    CFIndex base = listOff;
    int n = 0;
    for (unsigned i = 0; i < count; i++) {
        CFIndex r = base + 2 + (CFIndex)i * 6;
        if (r + 6 > t.len) break;
        uint32_t tag = ((uint32_t)_EdenOTU16(t, r) << 16) | _EdenOTU16(t, r + 2);
        unsigned foff = _EdenOTU16(t, r + 4);
        CFIndex featPos = base + foff;
        unsigned nameID = 0;
        if (foff != 0 && featPos + 4 <= t.len) {
            unsigned poff = _EdenOTU16(t, featPos);
            if (poff != 0 && featPos + poff + 4 <= t.len)
                nameID = _EdenOTU16(t, featPos + poff + 2);
        }
        feats[n].tag = tag;
        feats[n].nameID = nameID;
        feats[n].featureOff = featPos;
        feats[n].listBase = base;
        n++;
    }
    *out = feats;
    return n;
}

static unsigned _EdenOTCoverageCount(_EdenOTTable t, CFIndex covPos) {
    unsigned fmt = _EdenOTU16(t, covPos);
    if (fmt == 1) return _EdenOTU16(t, covPos + 2);
    if (fmt == 2) {
        unsigned ranges = _EdenOTU16(t, covPos + 2);
        unsigned total = 0;
        for (unsigned i = 0; i < ranges; i++) {
            CFIndex r = covPos + 4 + (CFIndex)i * 6;
            unsigned a = _EdenOTU16(t, r), b = _EdenOTU16(t, r + 2);
            if (b >= a) total += b - a + 1;
        }
        return total;
    }
    return 0;
}

/* Max alternates over the type-3 sets of one lookup, or 0 when not type 3.
   A few fonts carry a glyph-count word before the AlternateSetOffsets
   array; both layouts are tried and the sane one wins. */
static unsigned _EdenOTAlternateMax(_EdenOTTable t, CFIndex subPos) {
    unsigned covOff = _EdenOTU16(t, subPos + 2);
    unsigned glyphs = _EdenOTCoverageCount(t, subPos + covOff);
    if (glyphs == 0 || glyphs > 65535) return 0;
    unsigned best = 0;
    for (int attempt = 0; attempt < 2; attempt++) {
        CFIndex arr = subPos + 4 + attempt * 2;
        unsigned mx = 0;
        BOOL ok = YES;
        for (unsigned g = 0; g < glyphs && ok; g++) {
            unsigned off = _EdenOTU16(t, arr + (CFIndex)g * 2);
            if (off == 0) continue;
            unsigned cnt = _EdenOTU16(t, subPos + off);
            if (cnt == 0 || cnt > 256) ok = NO;
            else if (cnt > mx) mx = cnt;
        }
        if (ok) { best = mx; break; }
    }
    return best;
}

/* Selector count for 'aalt': max alternates across its lookups (type 3),
   or 1 for a plain substitution lookup. */
static unsigned _EdenAaltMaxAlternates(_EdenOTTable gsub, _EdenOTFeature *feats, int nFeats) {
    unsigned best = 0;
    unsigned lookupListOff = _EdenOTU16(gsub, 8);
    if (lookupListOff + 2 > (unsigned)gsub.len) return 1;
    unsigned lookupCount = _EdenOTU16(gsub, lookupListOff);
    for (int i = 0; i < nFeats; i++) {
        if (feats[i].tag != 'aalt') continue;
        CFIndex fp = feats[i].featureOff;
        unsigned nLk = _EdenOTU16(gsub, fp + 2);
        for (unsigned j = 0; j < nLk; j++) {
            unsigned li = _EdenOTU16(gsub, fp + 4 + (CFIndex)j * 2);
            if (li >= lookupCount) continue;
            CFIndex lkPos = (CFIndex)lookupListOff + _EdenOTU16(gsub, lookupListOff + 2 + (CFIndex)li * 2);
            unsigned ltype = _EdenOTU16(gsub, lkPos);
            unsigned nSub = _EdenOTU16(gsub, lkPos + 4);
            if (ltype == 1) { if (best < 1) best = 1; continue; }
            if (ltype != 3) continue;
            for (unsigned s = 0; s < nSub; s++) {
                CFIndex subPos = lkPos + _EdenOTU16(gsub, lkPos + 6 + (CFIndex)s * 2);
                unsigned mx = _EdenOTAlternateMax(gsub, subPos);
                if (mx > best) best = mx;
            }
        }
    }
    return best ? best : 1;
}

static void _EdenFeatAddSel(NSMutableArray *typeSels, uint32_t sel, NSString *name, BOOL isDefault) {
    for (NSDictionary *d in typeSels) {
        if ([[d objectForKey:@"id"] unsignedIntValue] == sel) return;
    }
    NSMutableDictionary *d = [NSMutableDictionary dictionary];
    [d setObject:[NSNumber numberWithUnsignedInt:sel] forKey:@"id"];
    [d setObject:name forKey:@"name"];
    if (isDefault) [d setObject:[NSNumber numberWithBool:YES] forKey:@"def"];
    [typeSels addObject:d];
}

static uint32_t _EdenTag4(const char *a, const char *b, const char *c, const char *d) {
    return ((uint32_t)(unsigned char)a[0] << 24) | ((uint32_t)(unsigned char)b[0] << 16) |
           ((uint32_t)(unsigned char)c[0] << 8) | (unsigned char)d[0];
}
#define EDEN_TAG(s) _EdenTag4(s, s+1, s+2, s+3)

typedef struct {
    uint32_t type;
    const char *name;
    BOOL exclusive;
} _EdenFeatTypeInfo;

static const _EdenFeatTypeInfo _EdenFeatTypes[] = {
    {0, "All Typographic Features", NO},
    {1, "Ligatures", NO},
    {6, "Number Spacing", YES},
    {10, "Vertical Position", YES},
    {11, "Contextual Fractional Forms", YES},
    {14, "Typographic Extras", NO},
    {17, "Alternates", YES},
    {21, "Number Case", YES},
    {22, "Text Spacing", YES},
    {33, "Case-Sensitive Layout", NO},
    {35, "Alternative Stylistic Sets", NO},
    {36, "Contextual Alternates", NO},
    {37, "Lower Case", YES},
    {38, "Upper Case", YES},
};

static const _EdenFeatTypeInfo *_EdenFeatTypeInfoFor(uint32_t type) {
    for (unsigned i = 0; i < sizeof(_EdenFeatTypes) / sizeof(_EdenFeatTypes[0]); i++)
        if (_EdenFeatTypes[i].type == type) return &_EdenFeatTypes[i];
    return NULL;
}

CFArrayRef CTFontCopyFeatures(CTFontRef font) {
    CTFontDescriptorRef desc = CTFontCopyFontDescriptor(font);
    if (desc == NULL) return NULL;
    CFArrayRef attrFeatures = (CFArrayRef)CTFontDescriptorCopyAttribute(desc, kCTFontFeaturesAttribute);
    CFRelease(desc);
    if (attrFeatures != NULL) return attrFeatures;

    KTFont *kt = (KTFont *)font;
    CGFontRef cgFont = kt ? [kt cgFont] : NULL;
    if (cgFont == NULL) return NULL;

    CFDataRef featData = CGFontCopyTableForTag(cgFont, 'feat');
    if (featData != NULL) {
        CFRelease(featData);
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTFontCopyFeatures AAT 'feat' table fonts\n"); }
        return NULL;
    }

    CFDataRef gsubData = CGFontCopyTableForTag(cgFont, 'GSUB');
    CFDataRef gposData = CGFontCopyTableForTag(cgFont, 'GPOS');
    if (gsubData == NULL && gposData == NULL) return NULL;

    _EdenOTTable gsub = {gsubData ? CFDataGetBytePtr(gsubData) : NULL, gsubData ? CFDataGetLength(gsubData) : 0};
    _EdenOTTable gpos = {gposData ? CFDataGetBytePtr(gposData) : NULL, gposData ? CFDataGetLength(gposData) : 0};
    _EdenOTFeature *gFeats = NULL, *pFeats = NULL;
    int nG = gsubData ? _EdenReadOTFeatures(gsub, &gFeats) : 0;
    int nP = gposData ? _EdenReadOTFeatures(gpos, &pFeats) : 0;
    if (nG < 0) nG = 0;
    if (nP < 0) nP = 0;

    NSMutableDictionary *typed = [NSMutableDictionary dictionary];
    NSMutableArray *untyped = [NSMutableArray array];
    NSMutableSet *seenUntyped = [NSMutableSet set];

    void (^addSel)(uint32_t, uint32_t, NSString *, BOOL) = ^(uint32_t type, uint32_t sel, NSString *name, BOOL isDefault) {
        NSNumber *key = [NSNumber numberWithUnsignedInt:type];
        NSMutableArray *sels = [typed objectForKey:key];
        if (sels == nil) { sels = [NSMutableArray array]; [typed setObject:sels forKey:key]; }
        _EdenFeatAddSel(sels, sel, name, isDefault);
    };
    void (^addUntyped)(uint32_t, NSString *) = ^(uint32_t tag, NSString *name) {
        NSNumber *key = [NSNumber numberWithUnsignedInt:tag];
        if ([seenUntyped containsObject:key]) return;
        [seenUntyped addObject:key];
        NSMutableDictionary *e = [NSMutableDictionary dictionary];
        [e setObject:name forKey:@"name"];
        NSMutableArray *sels = [NSMutableArray array];
        _EdenFeatAddSel(sels, 0, @"Off", YES);
        _EdenFeatAddSel(sels, 1, @"On", NO);
        [e setObject:sels forKey:@"sels"];
        [untyped addObject:e];
    };

    unsigned aaltMax = _EdenAaltMaxAlternates(gsub, gFeats, nG);

    for (int pass = 0; pass < 2; pass++) {
        _EdenOTFeature *feats = pass ? pFeats : gFeats;
        int nf = pass ? nP : nG;
        for (int i = 0; i < nf; i++) {
            uint32_t tag = feats[i].tag;
            if (tag == EDEN_TAG("liga")) addSel(1, 2, @"Common Ligatures", YES);
            else if (tag == EDEN_TAG("dlig")) addSel(1, 4, @"Rare Ligatures", NO);
            else if (tag == EDEN_TAG("tnum")) addSel(6, 0, @"Monospaced Numbers", NO);
            else if (tag == EDEN_TAG("pnum")) addSel(6, 1, @"Proportional Numbers", NO);
            else if (tag == EDEN_TAG("sups")) addSel(10, 1, @"Superiors/Superscripts", NO);
            else if (tag == EDEN_TAG("subs")) addSel(10, 2, @"Inferiors/Subscripts", NO);
            else if (tag == EDEN_TAG("ordn")) addSel(10, 3, @"Ordinals", NO);
            else if (tag == EDEN_TAG("sinf")) addSel(10, 4, @"Scientific Inferiors", NO);
            else if (tag == EDEN_TAG("frac")) { addSel(11, 0, @"No Fractional Forms", YES); addSel(11, 2, @"Diagonal", NO); }
            else if (tag == EDEN_TAG("zero")) addSel(14, 4, @"Slashed Zero", NO);
            else if (tag == EDEN_TAG("onum")) addSel(21, 0, @"Old-Style Figures", NO);
            else if (tag == EDEN_TAG("lnum")) addSel(21, 1, @"Lining Figures", NO);
            else if (tag == EDEN_TAG("kern") && pass == 1) { addSel(22, 7, @"Default", YES); addSel(22, 8, @"No Kerning", NO); }
            else if (tag == EDEN_TAG("case")) addSel(33, 0, @"Capital Forms", NO);
            else if (tag == EDEN_TAG("cpsp") && pass == 1) addSel(33, 2, @"Capital Spacing", NO);
            else if (tag == EDEN_TAG("calt")) addSel(36, 0, @"Contextual Alternates", YES);
            else if (tag == EDEN_TAG("smcp")) { addSel(37, 0, @"Default", YES); addSel(37, 1, @"Small Capitals", NO); }
            else if (tag == EDEN_TAG("c2sc")) { addSel(38, 0, @"Default", YES); addSel(38, 1, @"Small Capitals", NO); }
            else if (tag == EDEN_TAG("aalt")) {
                addSel(17, 0, @"No Alternates", YES);
                for (unsigned a = 1; a <= aaltMax; a++)
                    addSel(17, a, [NSString stringWithFormat:@"Alternate %u", a], NO);
            }
            else if (pass == 0 && (tag >> 24) == 'c' && ((tag >> 16) & 0xFF) == 'v' &&
                     ((tag >> 8) & 0xFF) >= '0' && ((tag >> 8) & 0xFF) <= '9' && (tag & 0xFF) >= '0' && (tag & 0xFF) <= '9') {
                /* cvNN untyped entries keep GSUB feature order (host). */
                CFStringRef nm = feats[i].nameID && feats[i].nameID != 0xFFFF ? _EdenCopyNameEntryRaw(cgFont, feats[i].nameID) : NULL;
                NSString *name = nm ? [NSString stringWithString:(NSString *)nm]
                                    : [NSString stringWithFormat:@"Character Variant %u", (unsigned)(((tag >> 8) & 0xFF) - '0') * 10 + ((tag & 0xFF) - '0')];
                if (nm) CFRelease(nm);
                addUntyped(tag, name);
            }
            else if (tag == EDEN_TAG("dnom") && pass == 0) addUntyped(tag, @"Denominators");
            else if (tag == EDEN_TAG("numr") && pass == 0) addUntyped(tag, @"Numerators");
            else if (tag == EDEN_TAG("salt") && pass == 0) addUntyped(tag, @"Stylistic Alternates");
        }
    }
    /* ssNN / cvNN need digit parsing; do a dedicated GSUB pass. */
    for (int i = 0; i < nG; i++) {
        uint32_t tag = gFeats[i].tag;
        unsigned hi = (tag >> 24) & 0xFF, lo = (tag >> 16) & 0xFF;
        unsigned d1 = (tag >> 8) & 0xFF, d2 = tag & 0xFF;
        BOOL digits = d1 >= '0' && d1 <= '9' && d2 >= '0' && d2 <= '9';
        if (!digits) continue;
        unsigned nn = (d1 - '0') * 10 + (d2 - '0');
        if (hi == 's' && lo == 's' && nn >= 1 && nn <= 20) {
            CFStringRef nm = gFeats[i].nameID && gFeats[i].nameID != 0xFFFF ? _EdenCopyNameEntryRaw(cgFont, gFeats[i].nameID) : NULL;
            NSString *name = nm ? [NSString stringWithString:(NSString *)nm] : [NSString stringWithFormat:@"Stylistic Set %u", nn];
            if (nm) CFRelease(nm);
            addSel(35, 2 * nn, name, NO);
        }
        /* cvNN untyped entries are emitted in GSUB order in the main pass. */
    }

    /* Synthetic default selectors on a few types. */
    if ([typed objectForKey:[NSNumber numberWithUnsignedInt:6]])
        addSel(6, 4, @"Default", YES);
    if ([typed objectForKey:[NSNumber numberWithUnsignedInt:10]])
        addSel(10, 0, @"Normal Vertical Position", YES);
    if ([typed objectForKey:[NSNumber numberWithUnsignedInt:21]])
        addSel(21, 2, @"Default", YES);

    CFMutableArrayRef result = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    void (^emitTyped)(uint32_t) = ^(uint32_t type) {
        const _EdenFeatTypeInfo *info = _EdenFeatTypeInfoFor(type);
        NSMutableArray *sels = [typed objectForKey:[NSNumber numberWithUnsignedInt:type]];
        if (sels == nil || info == NULL) return;
        /* Manual insertion sort: Eden NSArray has no sortedArrayUsingComparator:. */
        NSMutableArray *sorted = [NSMutableArray arrayWithArray:sels];
        for (NSUInteger si = 1; si < [sorted count]; si++) {
            id obj = [sorted objectAtIndex:si];
            unsigned ov = [[obj objectForKey:@"id"] unsignedIntValue];
            NSUInteger sj = si;
            while (sj > 0 && [[[sorted objectAtIndex:sj - 1] objectForKey:@"id"] unsignedIntValue] > ov) {
                [sorted replaceObjectAtIndex:sj withObject:[sorted objectAtIndex:sj - 1]];
                sj--;
            }
            [sorted replaceObjectAtIndex:sj withObject:obj];
        }
        CFMutableDictionaryRef entry = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        uint32_t tval = type;
        CFNumberRef tnum = CFNumberCreate(NULL, kCFNumberSInt32Type, &tval);
        if (tnum) { CFDictionarySetValue(entry, kCTFontFeatureTypeIdentifierKey, tnum); CFRelease(tnum); }
        CFStringRef tname = CFStringCreateWithCString(NULL, info->name, kCFStringEncodingUTF8);
        if (tname) { CFDictionarySetValue(entry, kCTFontFeatureTypeNameKey, tname); CFRelease(tname); }
        if (info->exclusive) CFDictionarySetValue(entry, kCTFontFeatureTypeExclusiveKey, kCFBooleanTrue);
        CFMutableArrayRef selArr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (NSDictionary *sd in sorted) {
            CFMutableDictionaryRef sdict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            uint32_t sid = [[sd objectForKey:@"id"] unsignedIntValue];
            CFNumberRef snum = CFNumberCreate(NULL, kCFNumberSInt32Type, &sid);
            if (snum) { CFDictionarySetValue(sdict, kCTFontFeatureSelectorIdentifierKey, snum); CFRelease(snum); }
            CFDictionarySetValue(sdict, kCTFontFeatureSelectorNameKey, (CFStringRef)[sd objectForKey:@"name"]);
            if ([sd objectForKey:@"def"]) CFDictionarySetValue(sdict, kCTFontFeatureSelectorDefaultKey, kCFBooleanTrue);
            CFArrayAppendValue(selArr, sdict);
            CFRelease(sdict);
        }
        CFDictionarySetValue(entry, kCTFontFeatureTypeSelectorsKey, selArr);
        CFRelease(selArr);
        CFArrayAppendValue(result, entry);
        CFRelease(entry);
    };

    /* type 0 is synthetic in the OT derivation path. */
    {
        NSMutableArray *s0 = [NSMutableArray array];
        _EdenFeatAddSel(s0, 0, @"On", YES);
        [typed setObject:s0 forKey:[NSNumber numberWithUnsignedInt:0]];
        emitTyped(0);
    }
    for (unsigned i = 0; i < sizeof(_EdenFeatTypes) / sizeof(_EdenFeatTypes[0]); i++) {
        uint32_t type = _EdenFeatTypes[i].type;
        if (type == 0) continue;
        emitTyped(type);
    }
    for (NSDictionary *e in untyped) {
        CFMutableDictionaryRef entry = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFDictionarySetValue(entry, kCTFontFeatureTypeNameKey, (CFStringRef)[e objectForKey:@"name"]);
        CFDictionarySetValue(entry, kCTFontFeatureTypeExclusiveKey, kCFBooleanTrue);
        CFMutableArrayRef selArr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        for (NSDictionary *sd in [e objectForKey:@"sels"]) {
            CFMutableDictionaryRef sdict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDictionarySetValue(sdict, kCTFontFeatureSelectorNameKey, (CFStringRef)[sd objectForKey:@"name"]);
            if ([sd objectForKey:@"def"]) CFDictionarySetValue(sdict, kCTFontFeatureSelectorDefaultKey, kCFBooleanTrue);
            CFArrayAppendValue(selArr, sdict);
            CFRelease(sdict);
        }
        CFDictionarySetValue(entry, kCTFontFeatureTypeSelectorsKey, selArr);
        CFRelease(selArr);
        CFArrayAppendValue(result, entry);
        CFRelease(entry);
    }

    free(gFeats); free(pFeats);
    if (gsubData) CFRelease(gsubData);
    if (gposData) CFRelease(gposData);
    return result;
}

/* ---- CTFontCopyVariantsOfGlyph (host probe, Inter) ----
   Keys are variant glyph ids reachable from the base glyph through GSUB
   single/alternate substitution lookups (ligature and multiple-subst
   lookups contribute no variants). Each value lists one descriptor per
   modeled feature producing that variant, in GSUB feature order: typed
   features carry CTFeatureTypeIdentifier/SelectorIdentifier, cvNN/dnom/
   numr/salt carry only tag+value, other features (aalt, locl, ...) add the
   glyph with no descriptor. */

static CFIndex _EdenOTCoverageIndex(_EdenOTTable t, CFIndex covPos, unsigned glyph) {
    unsigned fmt = _EdenOTU16(t, covPos);
    if (fmt == 1) {
        unsigned n = _EdenOTU16(t, covPos + 2);
        for (unsigned i = 0; i < n; i++)
            if (_EdenOTU16(t, covPos + 4 + (CFIndex)i * 2) == glyph) return (CFIndex)i;
    } else if (fmt == 2) {
        unsigned nr = _EdenOTU16(t, covPos + 2);
        CFIndex idx = 0;
        for (unsigned i = 0; i < nr; i++) {
            unsigned a = _EdenOTU16(t, covPos + 4 + (CFIndex)i * 6);
            unsigned b = _EdenOTU16(t, covPos + 6 + (CFIndex)i * 6);
            if (glyph < a) break;
            if (glyph <= b) return idx + (glyph - a);
            idx += b - a + 1;
        }
    }
    return -1;
}

static unsigned _EdenOTClassForGlyph(_EdenOTTable t, CFIndex cdPos, unsigned glyph) {
    unsigned fmt = _EdenOTU16(t, cdPos);
    if (fmt == 1) {
        unsigned start = _EdenOTU16(t, cdPos + 2);
        unsigned count = _EdenOTU16(t, cdPos + 4);
        if (glyph >= start && glyph < start + count)
            return _EdenOTU16(t, cdPos + 6 + (CFIndex)(glyph - start) * 2);
    } else if (fmt == 2) {
        unsigned nr = _EdenOTU16(t, cdPos + 2);
        for (unsigned i = 0; i < nr; i++) {
            unsigned a = _EdenOTU16(t, cdPos + 4 + (CFIndex)i * 6);
            unsigned b = _EdenOTU16(t, cdPos + 6 + (CFIndex)i * 6);
            unsigned c = _EdenOTU16(t, cdPos + 8 + (CFIndex)i * 6);
            if (glyph >= a && glyph <= b) return c;
        }
    }
    return 0;
}

/* Outputs of one GSUB lookup for the base glyph (types 1 and 3 only). */
static NSArray *_EdenLookupOutputs(_EdenOTTable gsub, CFIndex lookupPos, unsigned glyph) {
    NSMutableArray *out = [NSMutableArray array];
    if (gsub.p == NULL) return out;
    unsigned ltype = _EdenOTU16(gsub, lookupPos);
    unsigned nSub = _EdenOTU16(gsub, lookupPos + 4);
    for (unsigned s = 0; s < nSub; s++) {
        CFIndex subPos = lookupPos + _EdenOTU16(gsub, lookupPos + 6 + (CFIndex)s * 2);
        if (subPos + 4 > gsub.len) continue;
        unsigned fmt = _EdenOTU16(gsub, subPos);
        CFIndex covIdx = _EdenOTCoverageIndex(gsub, subPos + _EdenOTU16(gsub, subPos + 2), glyph);
        if (covIdx < 0) continue;
        if (ltype == 1) {
            unsigned result = 0;
            BOOL have = NO;
            if (fmt == 1) {
                int16_t delta = (int16_t)_EdenOTU16(gsub, subPos + 4);
                result = (unsigned)((int)glyph + delta) & 0xFFFF;
                have = YES;
            } else if (fmt == 2) {
                /* SingleSubst fmt2: substituteGlyphs[] indexed by coverage index. */
                CFIndex arrPos = subPos + 6 + covIdx * 2;
                if (covIdx < _EdenOTU16(gsub, subPos + 4) && arrPos + 2 <= gsub.len) { result = _EdenOTU16(gsub, arrPos); have = YES; }
            }
            if (have && result != glyph) [out addObject:[NSNumber numberWithUnsignedInt:result]];
        } else if (ltype == 3 && fmt == 1) {
            unsigned covCount = _EdenOTCoverageCount(gsub, subPos + _EdenOTU16(gsub, subPos + 2));
            for (int attempt = 0; attempt < 2; attempt++) {
                CFIndex arr = subPos + 4 + attempt * 2;
                BOOL ok = YES;
                for (unsigned g = 0; g < covCount && ok; g++) {
                    unsigned off = _EdenOTU16(gsub, arr + (CFIndex)g * 2);
                    if (off == 0) continue;
                    unsigned cnt = _EdenOTU16(gsub, subPos + off);
                    if (cnt == 0 || cnt > 256) ok = NO;
                }
                if (!ok) continue;
                unsigned off = _EdenOTU16(gsub, arr + covIdx * 2);
                if (off == 0) break;
                unsigned cnt = _EdenOTU16(gsub, subPos + off);
                for (unsigned k = 0; k < cnt; k++) {
                    unsigned v = _EdenOTU16(gsub, subPos + off + 2 + (CFIndex)k * 2);
                    if (v != glyph) [out addObject:[NSNumber numberWithUnsignedInt:v]];
                }
                break;
            }
        }
    }
    return out;
}

/* Descriptor template per GSUB tag: typed (type+selector), untyped, omit. */
static int _EdenVariantDescriptorKind(uint32_t tag, uint32_t *typeOut, uint32_t *selOut) {
    *typeOut = 0; *selOut = 0;
    if (tag == EDEN_TAG("liga")) { *typeOut = 1; *selOut = 2; return 1; }
    if (tag == EDEN_TAG("dlig")) { *typeOut = 1; *selOut = 4; return 1; }
    if (tag == EDEN_TAG("tnum")) { *typeOut = 6; *selOut = 0; return 1; }
    if (tag == EDEN_TAG("pnum")) { *typeOut = 6; *selOut = 1; return 1; }
    if (tag == EDEN_TAG("sups")) { *typeOut = 10; *selOut = 1; return 1; }
    if (tag == EDEN_TAG("subs")) { *typeOut = 10; *selOut = 2; return 1; }
    if (tag == EDEN_TAG("ordn")) { *typeOut = 10; *selOut = 3; return 1; }
    if (tag == EDEN_TAG("sinf")) { *typeOut = 10; *selOut = 4; return 1; }
    if (tag == EDEN_TAG("frac")) { *typeOut = 11; *selOut = 2; return 1; }
    if (tag == EDEN_TAG("zero")) { *typeOut = 14; *selOut = 4; return 1; }
    if (tag == EDEN_TAG("onum")) { *typeOut = 21; *selOut = 0; return 1; }
    if (tag == EDEN_TAG("lnum")) { *typeOut = 21; *selOut = 1; return 1; }
    if (tag == EDEN_TAG("case")) { *typeOut = 33; *selOut = 0; return 1; }
    if (tag == EDEN_TAG("calt")) { *typeOut = 36; *selOut = 0; return 1; }
    if (tag == EDEN_TAG("smcp")) { *typeOut = 37; *selOut = 1; return 1; }
    if (tag == EDEN_TAG("c2sc")) { *typeOut = 38; *selOut = 1; return 1; }
    unsigned hi = (tag >> 24) & 0xFF, lo = (tag >> 16) & 0xFF;
    unsigned d1 = (tag >> 8) & 0xFF, d2 = tag & 0xFF;
    if (d1 >= '0' && d1 <= '9' && d2 >= '0' && d2 <= '9') {
        unsigned nn = (d1 - '0') * 10 + (d2 - '0');
        if (hi == 's' && lo == 's' && nn >= 1 && nn <= 20) { *typeOut = 35; *selOut = 2 * nn; return 1; }
        if (hi == 'c' && lo == 'v') return 2;
    }
    if (tag == EDEN_TAG("dnom") || tag == EDEN_TAG("numr") || tag == EDEN_TAG("salt")) return 2;
    return 0;
}

CFDictionaryRef CTFontCopyVariantsOfGlyph(CTFontRef font, CGGlyph glyph) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || [kt cgFont] == NULL) return NULL;
    CFMutableDictionaryRef result = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDataRef gsubData = CGFontCopyTableForTag([kt cgFont], 'GSUB');
    if (gsubData == NULL) return result;
    _EdenOTTable gsub = {CFDataGetBytePtr(gsubData), CFDataGetLength(gsubData)};

    unsigned lookupListOff = _EdenOTU16(gsub, 8);
    unsigned lookupCount = _EdenOTU16(gsub, lookupListOff);
    NSMutableArray *lookupOutputs = [NSMutableArray array];
    for (unsigned i = 0; i < lookupCount; i++) {
        CFIndex lp = (CFIndex)lookupListOff + _EdenOTU16(gsub, lookupListOff + 2 + (CFIndex)i * 2);
        [lookupOutputs addObject:_EdenLookupOutputs(gsub, lp, glyph)];
    }

    NSMutableDictionary *variants = [NSMutableDictionary dictionary];
    void (^noteVariant)(NSNumber *) = ^(NSNumber *v) {
        if ([variants objectForKey:v] == nil) [variants setObject:[NSMutableArray array] forKey:v];
    };
    /* Host: only feature-referenced lookups contribute variants; orphan
       lookups are excluded (Inter f->650/651, x->1539 absent on host). */
    unsigned listOff = _EdenOTU16(gsub, 6);
    unsigned featCount = _EdenOTU16(gsub, listOff);

    for (unsigned i = 0; i < featCount; i++) {
        CFIndex rec = (CFIndex)listOff + 2 + (CFIndex)i * 6;
        uint32_t tag = ((uint32_t)_EdenOTU16(gsub, rec) << 16) | _EdenOTU16(gsub, rec + 2);
        CFIndex fp = (CFIndex)listOff + _EdenOTU16(gsub, rec + 4);
        uint32_t dtype = 0, dsel = 0;
        int kind = _EdenVariantDescriptorKind(tag, &dtype, &dsel);
        unsigned nl = _EdenOTU16(gsub, fp + 2);
        for (unsigned j = 0; j < nl; j++) {
            unsigned li = _EdenOTU16(gsub, fp + 4 + (CFIndex)j * 2);
            if (li >= lookupCount) continue;
            for (NSNumber *v in [lookupOutputs objectAtIndex:li]) {
                noteVariant(v);
                if (kind == 0) continue;
                NSMutableArray *descs = [variants objectForKey:v];
                /* Eden stringWithCharacters: mis-decodes in the guest; build via C string. */
                char tagBuf[5] = {(char)(tag >> 24), (char)(tag >> 16), (char)(tag >> 8), (char)tag, 0};
                NSString *tagStr = [(NSString *)CFStringCreateWithCString(NULL, tagBuf, kCFStringEncodingASCII) autorelease];
                BOOL dup = NO;
                for (NSDictionary *d in descs)
                    if ([[d objectForKey:@"tag"] isEqualToString:tagStr]) { dup = YES; break; }
                if (dup) continue;
                NSMutableDictionary *desc = [NSMutableDictionary dictionary];
                [desc setObject:tagStr forKey:@"tag"];
                if (kind == 1) {
                    [desc setObject:[NSNumber numberWithUnsignedInt:dtype] forKey:@"type"];
                    [desc setObject:[NSNumber numberWithUnsignedInt:dsel] forKey:@"sel"];
                }
                [descs addObject:desc];
            }
        }
    }

    for (NSNumber *v in variants) {
        uint32_t gv = [v unsignedIntValue];
        CFNumberRef key = CFNumberCreate(NULL, kCFNumberSInt32Type, &gv);
        CFMutableArrayRef arr = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
        int32_t one = 1;
        CFNumberRef valueOne = CFNumberCreate(NULL, kCFNumberSInt32Type, &one);
        for (NSDictionary *d in [variants objectForKey:v]) {
            CFMutableDictionaryRef desc = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDictionarySetValue(desc, CFSTR("CTFeatureOpenTypeTag"), (CFStringRef)[d objectForKey:@"tag"]);
            CFDictionarySetValue(desc, CFSTR("CTFeatureOpenTypeValue"), valueOne);
            if ([d objectForKey:@"type"]) {
                uint32_t tv = [[d objectForKey:@"type"] unsignedIntValue];
                uint32_t sv = [[d objectForKey:@"sel"] unsignedIntValue];
                CFNumberRef tn = CFNumberCreate(NULL, kCFNumberSInt32Type, &tv);
                CFNumberRef sn = CFNumberCreate(NULL, kCFNumberSInt32Type, &sv);
                if (tn) { CFDictionarySetValue(desc, CFSTR("CTFeatureTypeIdentifier"), tn); CFRelease(tn); }
                if (sn) { CFDictionarySetValue(desc, CFSTR("CTFeatureSelectorIdentifier"), sn); CFRelease(sn); }
            }
            CFArrayAppendValue(arr, desc);
            CFRelease(desc);
        }
        if (valueOne) CFRelease(valueOne);
        if (key) { CFDictionarySetValue(result, key, arr); CFRelease(key); }
        CFRelease(arr);
    }
    CFRelease(gsubData);
    return result;
}

CFArrayRef CTFontCopyFeatureSettings(CTFontRef font) {
    CTFontDescriptorRef desc = CTFontCopyFontDescriptor(font);
    if (desc == NULL) return NULL;
    CFArrayRef settings = (CFArrayRef)CTFontDescriptorCopyAttribute(desc, kCTFontFeatureSettingsAttribute);
    CFRelease(desc);
    return settings;
}

static bool _EdenFeatureListHas(CFArrayRef list, uint32_t type, uint32_t selector, bool typedEntries) {
    if (list == NULL) return false;
    CFIndex count = CFArrayGetCount(list);
    for (CFIndex i = 0; i < count; i++) {
        CFTypeRef item = CFArrayGetValueAtIndex(list, i);
        if (item == NULL || CFGetTypeID(item) != CFDictionaryGetTypeID()) continue;
        CFDictionaryRef d = (CFDictionaryRef)item;
        CFTypeRef tv = CFDictionaryGetValue(d, kCTFontFeatureTypeIdentifierKey);
        uint32_t tval = 0;
        if (tv && CFGetTypeID(tv) == CFNumberGetTypeID()) CFNumberGetValue(tv, kCFNumberSInt32Type, &tval);
        else continue;
        if (tval != type) continue;
        CFTypeRef sv = CFDictionaryGetValue(d, kCTFontFeatureSelectorIdentifierKey);
        if (sv && CFGetTypeID(sv) == CFNumberGetTypeID()) {
            uint32_t sval = 0;
            CFNumberGetValue(sv, kCFNumberSInt32Type, &sval);
            if (sval == selector) return true;
            continue;
        }
        if (!typedEntries) continue;
        CFArrayRef sels = (CFArrayRef)CFDictionaryGetValue(d, kCTFontFeatureTypeSelectorsKey);
        if (sels == NULL) continue;
        for (CFIndex j = 0; j < CFArrayGetCount(sels); j++) {
            CFTypeRef selItem = CFArrayGetValueAtIndex(sels, j);
            if (selItem == NULL || CFGetTypeID(selItem) != CFDictionaryGetTypeID()) continue;
            CFTypeRef idv = CFDictionaryGetValue((CFDictionaryRef)selItem, kCTFontFeatureSelectorIdentifierKey);
            uint32_t sval = 0;
            if (idv && CFGetTypeID(idv) == CFNumberGetTypeID() && CFNumberGetValue(idv, kCFNumberSInt32Type, &sval) && sval == selector)
                return true;
        }
    }
    return false;
}

/* Host probe (dlsym, signature confirmed against CTFontCopyFeatures
   output): searches the font's feature list for a type/selector pair. */
bool CTFontHasFeatureWithTypeAndSelector(CTFontRef font, uint32_t featureType, uint32_t featureSelector) {
    CFArrayRef feats = CTFontCopyFeatures(font);
    bool found = _EdenFeatureListHas(feats, featureType, featureSelector, true);
    if (feats) CFRelease(feats);
    return found;
}

/* Host probe: same search over the font's enabled feature settings. */
bool CTFontHasFeatureSettingWithTypeAndSelector(CTFontRef font, uint32_t featureType, uint32_t featureSelector) {
    CFArrayRef settings = CTFontCopyFeatureSettings(font);
    bool found = _EdenFeatureListHas(settings, featureType, featureSelector, false);
    if (settings) CFRelease(settings);
    return found;
}

uint32_t CTGetCoreTextVersion(void) {
    return 0x000d0000;
}

const CFStringRef kCTFontAssetFontInfoKey = (CFStringRef)@"FontInfo4";
const CFStringRef kCTFontAssetType = (CFStringRef)@"com.apple.MobileAsset.Font8";
const CFStringRef kCTFontCSSFamilyCursive = (CFStringRef)@"cursive";
const CFStringRef kCTFontCSSFamilyEmoji = (CFStringRef)@"emoji";
const CFStringRef kCTFontCSSFamilyFangSong = (CFStringRef)@"fangsong";
const CFStringRef kCTFontCSSFamilyFantasy = (CFStringRef)@"fantasy";
const CFStringRef kCTFontCSSFamilyMonospace = (CFStringRef)@"monospace";
const CFStringRef kCTFontCSSFamilyMonospaceUI = (CFStringRef)@"ui-monospace";
const CFStringRef kCTFontCSSFamilyRoundedUI = (CFStringRef)@"ui-rounded";
const CFStringRef kCTFontCSSFamilySansSerif = (CFStringRef)@"sans-serif";
const CFStringRef kCTFontCSSFamilySerif = (CFStringRef)@"serif";
const CFStringRef kCTFontCSSFamilySerifUI = (CFStringRef)@"ui-serif";
const CFStringRef kCTFontCSSFamilySystemUI = (CFStringRef)@"system-ui";
const CFStringRef kCTFontCSSWeightAttribute = (CFStringRef)@"CTFontCSSWeightAttribute";
const CFStringRef kCTFontCSSWidthAttribute = (CFStringRef)@"CTFontCSSWidthAttribute";
const CFStringRef kCTFontCacheGlyphImagesAttribute = (CFStringRef)@"CTFontCacheGlyphImagesAttribute";
const CFStringRef kCTFontCodableVariationAttribute = (CFStringRef)@"NSCTFontCodableVariationAttribute";
const CFStringRef kCTFontCompatibleFullNameKey = (CFStringRef)@"CTFontCompatibleFullName";
const CFStringRef kCTFontComponentListAttribute = (CFStringRef)@"NSCTFontComponentListAttribute";
const CGFloat kCTFontDefaultWeights[9] = { (CGFloat)(float)(-0.8), (CGFloat)(float)(-0.6), (CGFloat)(float)(-0.4), 0, (CGFloat)(float)(0.23), (CGFloat)(float)(0.3), (CGFloat)(float)(0.4), (CGFloat)(float)(0.56), (CGFloat)(float)(0.62) };
const CFStringRef kCTFontDescriptorMatchingCancelDownloadHandler = (CFStringRef)@"CTFontDescriptorMatchingCancelDownloadHandler";
const CFStringRef kCTFontDescriptorMatchingEstimatedSecondsRemaining = (CFStringRef)@"CTFontDescriptorMatchingEstimatedSecondsRemaining";
const CFStringRef kCTFontDescriptorMatchingLocalizedDescription = (CFStringRef)@"CTFontDescriptorMatchingLocalizedDescription";
const CFStringRef kCTFontDescriptorMatchingLocalizedFamilyName = (CFStringRef)@"CTFontDescriptorMatchingLocalizedFamilyName";
const CFStringRef kCTFontDescriptorMatchingProcessedAssetCount = (CFStringRef)@"CTFontDescriptorMatchingProcessedAssetCount";
const CFStringRef kCTFontDescriptorMatchingTotalAssetCount = (CFStringRef)@"CTFontDescriptorMatchingTotalAssetCount";
const CFStringRef kCTFontDescriptorTextStyleAttribute = (CFStringRef)@"NSCTFontUIUsageAttribute";
const CFStringRef kCTFontDescriptorTextStyleBlack = (CFStringRef)@"CTFontBlackUsage";
const CFStringRef kCTFontDescriptorTextStyleBlackItalic = (CFStringRef)@"CTFontBlackItalicUsage";
const CFStringRef kCTFontDescriptorTextStyleBold = (CFStringRef)@"CTFontBoldUsage";
const CFStringRef kCTFontDescriptorTextStyleBoldItalic = (CFStringRef)@"CTFontBoldItalicUsage";
const CFStringRef kCTFontDescriptorTextStyleEmphasized = (CFStringRef)@"CTFontEmphasizedUsage";
const CFStringRef kCTFontDescriptorTextStyleEmphasizedOblique = (CFStringRef)@"CTFontEmphasizedObliqueUsage";
const CFStringRef kCTFontDescriptorTextStyleHeavy = (CFStringRef)@"CTFontHeavyUsage";
const CFStringRef kCTFontDescriptorTextStyleHeavyItalic = (CFStringRef)@"CTFontHeavyItalicUsage";
const CFStringRef kCTFontDescriptorTextStyleLight = (CFStringRef)@"CTFontLightUsage";
const CFStringRef kCTFontDescriptorTextStyleLightItalic = (CFStringRef)@"CTFontLightItalicUsage";
const CFStringRef kCTFontDescriptorTextStyleMedium = (CFStringRef)@"CTFontMediumUsage";
const CFStringRef kCTFontDescriptorTextStyleMediumItalic = (CFStringRef)@"CTFontMediumItalicUsage";
const CFStringRef kCTFontDescriptorTextStyleOblique = (CFStringRef)@"CTFontObliqueUsage";
const CFStringRef kCTFontDescriptorTextStyleRegular = (CFStringRef)@"CTFontRegularUsage";
const CFStringRef kCTFontDescriptorTextStyleSemibold = (CFStringRef)@"CTFontDemiUsage";
const CFStringRef kCTFontDescriptorTextStyleSemiboldItalic = (CFStringRef)@"CTFontDemiItalicUsage";
const CFStringRef kCTFontDescriptorTextStyleThin = (CFStringRef)@"CTFontThinUsage";
const CFStringRef kCTFontDescriptorTextStyleThinAlways = (CFStringRef)@"CTFontTextStyleThin";
const CFStringRef kCTFontDescriptorTextStyleThinItalic = (CFStringRef)@"CTFontThinItalicUsage";
const CFStringRef kCTFontDescriptorTextStyleUltraLight = (CFStringRef)@"CTFontUltraLightUsage";
const CFStringRef kCTFontDescriptorTextStyleUltraLightAlways = (CFStringRef)@"CTFontTextStyleUltraLight";
const CFStringRef kCTFontDescriptorTextStyleUltraLightItalic = (CFStringRef)@"CTFontUltraLightItalicUsage";
const CFStringRef kCTFontDownloadableStubAttribute = (CFStringRef)@"CTFontDownloadableStubAttribute";
const CFStringRef kCTFontEmojiMLUpscalingTimeoutAttribute = (CFStringRef)@"CTFontEmojiMLUpscalingTimeoutAttribute";
const CFStringRef kCTFontFallbackOptionAttribute = (CFStringRef)@"NSCTFontFallbackOptionAttribute";
const CFStringRef kCTFontFeatureSampleTextNameIDKey = (CFStringRef)@"CTFontFeatureSampleTextNameID";
const CFStringRef kCTFontFeatureSelectorNameIDKey = (CFStringRef)@"CTFeatureSelectorNameID";
const CFStringRef kCTFontFeatureTooltipTextNameIDKey = (CFStringRef)@"CTFontFeatureTooltipTextNameID";
const CFStringRef kCTFontFeatureTypeNameIDKey = (CFStringRef)@"CTFeatureTypeNameID";
const CFStringRef kCTFontGradeTrait = (CFStringRef)@"NSCTFontGradeTrait";
const CFStringRef kCTFontIgnoreLegibilityWeightAttribute = (CFStringRef)@"CTFontIgnoreLegibilityWeightAttribute";
const CFStringRef kCTFontIgnoreScriptAnalysisAttribute = (CFStringRef)@"CTFontIgnoreScriptAnalysisAttribute";
const CFStringRef kCTFontLanguageAwareLineHeightRatioAttribute = (CFStringRef)@"CTFontLanguageAwareLineHeightRatioAttribute";
const CFStringRef kCTFontLegibilityWeightAttribute = (CFStringRef)@"CTFontLegibilityWeightAttribute";
const CFStringRef kCTFontLineSpacingOverrideAttribute = (CFStringRef)@"CTFontLineSpacingOverrideAttribute";
const CFStringRef kCTFontPostScriptNameAttribute = (CFStringRef)@"NSCTFontPostScriptNameAttribute";
const CFStringRef kCTFontQuickdrawEncodingKey = (CFStringRef)@"NSCTFontQuickdrawFamilyEncoding";
const CFStringRef kCTFontQuickdrawFamilyIdentifierKey = (CFStringRef)@"NSCTFontQuickdrawFamilyIdentifier";
const CFStringRef kCTFontQuickdrawFamilyNameKey = (CFStringRef)@"NSCTFontQuickdrawFamilyName";
const CFStringRef kCTFontQuickdrawStyleKey = (CFStringRef)@"NSCTFontQuickdrawFamilyStyle";
const CFStringRef kCTFontReferenceURLAttribute = (CFStringRef)@"NSCTFontReferenceURLAttribute";
const CFStringRef kCTFontRegistrationUserInfoAttribute = (CFStringRef)@"CTFontRegistrationUserInfoAttribute";
const CFStringRef kCTFontSearchDomainAttribute = (CFStringRef)@"NSCTFontDomainAttribute";
const CFStringRef kCTFontShapingGlyphsAttribute = (CFStringRef)@"CTFontShapingGlyphsAttribute";
const CFStringRef kCTFontSizeCategoryAttribute = (CFStringRef)@"NSCTFontSizeCategoryAttribute";
const CFStringRef kCTFontSystemAlternate = (CFStringRef)@"CTFontSystemUIAlternateRegular";
const CFStringRef kCTFontSystemAlternateBlack = (CFStringRef)@"CTFontSystemUIAlternateBlack";
const CFStringRef kCTFontSystemAlternateBlackItalic = (CFStringRef)@"CTFontSystemUIAlternateBlackItalic";
const CFStringRef kCTFontSystemAlternateBold = (CFStringRef)@"CTFontSystemUIAlternateBold";
const CFStringRef kCTFontSystemAlternateBoldItalic = (CFStringRef)@"CTFontSystemUIAlternateBoldItalic";
const CFStringRef kCTFontSystemAlternateDemi = (CFStringRef)@"CTFontSystemUIAlternateSemiBold";
const CFStringRef kCTFontSystemAlternateDemiItalic = (CFStringRef)@"CTFontSystemUIAlternateSemiBoldItalic";
const CFStringRef kCTFontSystemAlternateHeavy = (CFStringRef)@"CTFontSystemUIAlternateHeavy";
const CFStringRef kCTFontSystemAlternateHeavyItalic = (CFStringRef)@"CTFontSystemUIAlternateHeavyItalic";
const CFStringRef kCTFontSystemAlternateItalic = (CFStringRef)@"CTFontSystemUIAlternateItalic";
const CFStringRef kCTFontSystemAlternateLight = (CFStringRef)@"CTFontSystemUIAlternateLight";
const CFStringRef kCTFontSystemAlternateLightItalic = (CFStringRef)@"CTFontSystemUIAlternateLightItalic";
const CFStringRef kCTFontSystemAlternateMedium = (CFStringRef)@"CTFontSystemUIAlternateMedium";
const CFStringRef kCTFontSystemAlternateMediumItalic = (CFStringRef)@"CTFontSystemUIAlternateMediumItalic";
const CFStringRef kCTFontSystemAlternateThin = (CFStringRef)@"CTFontSystemUIAlternateThin";
const CFStringRef kCTFontSystemAlternateThinItalic = (CFStringRef)@"CTFontSystemUIAlternateThinItalic";
const CFStringRef kCTFontSystemAlternateUltraLight = (CFStringRef)@"CTFontSystemUIAlternateUltraLight";
const CFStringRef kCTFontSystemAlternateUltraLightItalic = (CFStringRef)@"CTFontSystemUIAlternateUltraLightItalic";
const CFStringRef kCTFontSystemCondensed = (CFStringRef)@"CTFontSystemUICondensedRegular";
const CFStringRef kCTFontSystemCondensedBlack = (CFStringRef)@"CTFontSystemUICondensedBlack";
const CFStringRef kCTFontSystemCondensedBold = (CFStringRef)@"CTFontSystemUICondensedBold";
const CFStringRef kCTFontSystemCondensedDemi = (CFStringRef)@"CTFontSystemUICondensedSemiBold";
const CFStringRef kCTFontSystemCondensedHeavy = (CFStringRef)@"CTFontSystemUICondensedHeavy";
const CFStringRef kCTFontSystemCondensedLight = (CFStringRef)@"CTFontSystemUICondensedLight";
const CFStringRef kCTFontSystemCondensedMedium = (CFStringRef)@"CTFontSystemUICondensedMedium";
const CFStringRef kCTFontSystemCondensedThin = (CFStringRef)@"CTFontSystemUICondensedThin";
const CFStringRef kCTFontSystemCondensedUltraLight = (CFStringRef)@"CTFontSystemUICondensedUltraLight";
const CFStringRef kCTFontSystemCore = (CFStringRef)@"CTFontSystemUICoreRegular";
const CFStringRef kCTFontSystemCoreBlack = (CFStringRef)@"CTFontSystemUICoreBlack";
const CFStringRef kCTFontSystemCoreBlackItalic = (CFStringRef)@"CTFontSystemUICoreBlackItalic";
const CFStringRef kCTFontSystemCoreBold = (CFStringRef)@"CTFontSystemUICoreBold";
const CFStringRef kCTFontSystemCoreBoldItalic = (CFStringRef)@"CTFontSystemUICoreBoldItalic";
const CFStringRef kCTFontSystemCoreCondensed = (CFStringRef)@"CTFontSystemUICoreCondensedRegular";
const CFStringRef kCTFontSystemCoreCondensedBlack = (CFStringRef)@"CTFontSystemUICoreCondensedBlack";
const CFStringRef kCTFontSystemCoreCondensedBold = (CFStringRef)@"CTFontSystemUICoreCondensedBold";
const CFStringRef kCTFontSystemCoreCondensedDemi = (CFStringRef)@"CTFontSystemUICoreCondensedSemiBold";
const CFStringRef kCTFontSystemCoreCondensedHeavy = (CFStringRef)@"CTFontSystemUICoreCondensedHeavy";
const CFStringRef kCTFontSystemCoreCondensedLight = (CFStringRef)@"CTFontSystemUICoreCondensedLight";
const CFStringRef kCTFontSystemCoreCondensedMedium = (CFStringRef)@"CTFontSystemUICoreCondensedMedium";
const CFStringRef kCTFontSystemCoreCondensedThin = (CFStringRef)@"CTFontSystemUICoreCondensedThin";
const CFStringRef kCTFontSystemCoreCondensedUltraLight = (CFStringRef)@"CTFontSystemUICoreCondensedUltraLight";
const CFStringRef kCTFontSystemCoreDemi = (CFStringRef)@"CTFontSystemUICoreSemiBold";
const CFStringRef kCTFontSystemCoreDemiItalic = (CFStringRef)@"CTFontSystemUICoreSemiBoldItalic";
const CFStringRef kCTFontSystemCoreHeavy = (CFStringRef)@"CTFontSystemUICoreHeavy";
const CFStringRef kCTFontSystemCoreHeavyItalic = (CFStringRef)@"CTFontSystemUICoreHeavyItalic";
const CFStringRef kCTFontSystemCoreItalic = (CFStringRef)@"CTFontSystemUICoreItalic";
const CFStringRef kCTFontSystemCoreLight = (CFStringRef)@"CTFontSystemUICoreLight";
const CFStringRef kCTFontSystemCoreLightItalic = (CFStringRef)@"CTFontSystemUICoreLightItalic";
const CFStringRef kCTFontSystemCoreMedium = (CFStringRef)@"CTFontSystemUICoreMedium";
const CFStringRef kCTFontSystemCoreMediumItalic = (CFStringRef)@"CTFontSystemUICoreMediumItalic";
const CFStringRef kCTFontSystemCoreThin = (CFStringRef)@"CTFontSystemUICoreThin";
const CFStringRef kCTFontSystemCoreThinItalic = (CFStringRef)@"CTFontSystemUICoreThinItalic";
const CFStringRef kCTFontSystemCoreUltraLight = (CFStringRef)@"CTFontSystemUICoreUltraLight";
const CFStringRef kCTFontSystemCoreUltraLightItalic = (CFStringRef)@"CTFontSystemUICoreUltraLightItalic";
const CFStringRef kCTFontSystemPreferredSizeBold = (CFStringRef)@"UICTFontTextStylePreferredSizeBold";
const CFStringRef kCTFontSystemPreferredSizeRegular = (CFStringRef)@"UICTFontTextStylePreferredSizeRegular";
const CFStringRef kCTFontTargetEnvironmentAttribute = (CFStringRef)@"NSCTFontTargetEnvironmentAttribute";
const CFStringRef kCTFontTextStylePlatformAttribute = (CFStringRef)@"NSCTFontTextStylePlatformAttribute";
const CFStringRef kCTFontTextStyleTraitsAttribute = (CFStringRef)@"NSCTFontTextStyleTraitsAttribute";
const CFStringRef kCTFontTrackAttribute = (CFStringRef)@"NSCTFontTrackAttribute";
const CFStringRef kCTFontUIFontDesignCompact = (CFStringRef)@"NSCTFontUIFontDesignCompact";
const CFStringRef kCTFontUIFontDesignCompactRounded = (CFStringRef)@"NSCTFontUIFontDesignCompactRounded";
const CFStringRef kCTFontUIFontDesignCompactSoft = (CFStringRef)@"NSCTFontUIFontDesignCompactSoft";
const CFStringRef kCTFontUIFontDesignCore = (CFStringRef)@"NSCTFontUIFontDesignCore";
const CFStringRef kCTFontUIFontDesignSoft = (CFStringRef)@"NSCTFontUIFontDesignSoft";
const CFStringRef kCTFontUnscaledTrackingAttribute = (CFStringRef)@"NSCTFontUnscaledTrackingAttribute";
const CFStringRef kCTFontUserInstalledAttribute = (CFStringRef)@"NSCTFontUserInstalledAttribute";
const CFStringRef kCTFontValidationActivationInfo = (CFStringRef)@"activationinfo";
const CFStringRef kCTFontValidationFontMD5 = (CFStringRef)@"md5";
const CFStringRef kCTFontValidationOptionActivationInfoKeep = (CFStringRef)@"activationinforetain";
const CFStringRef kCTFontValidationOptionDynamicActivationInfo = (CFStringRef)@"getactivationinto";
const CFStringRef kCTFontValidationOptionDynamicGlyphTests = (CFStringRef)@"performglyphtests";
const CFStringRef kCTFontValidationOptionFontSummaryOnly = (CFStringRef)@"fontsummary";
const CFStringRef kCTFontValidationOptionGenerateFontChecksum = (CFStringRef)@"generatechecksum";
const CFStringRef kCTFontValidationOptionIgnoreDumpFiles = (CFStringRef)@"ignoredumpfiles";
const CFStringRef kCTFontValidationOptionIgnoreErrors = (CFStringRef)@"ignoreerrors";
const CFStringRef kCTFontValidationOptionRulesList = (CFStringRef)@"ruleslist";
const CFStringRef kCTFontValidationOptionRunDynamic = (CFStringRef)@"dynamic";
const CFStringRef kCTFontValidationOptionSkipDuplicateFontCheck = (CFStringRef)@"skipduplicates";
const CFStringRef kCTFontValidationOverallResult = (CFStringRef)@"overallresult";
const CFStringRef kCTFontValidationPostScriptName = (CFStringRef)@"fontname";
const CFStringRef kCTFontValidationResults = (CFStringRef)@"results";
const CFStringRef kCTFontValidationRuleAuthor = (CFStringRef)@"author";
const CFStringRef kCTFontValidationRuleComponents = (CFStringRef)@"components";
const CFStringRef kCTFontValidationRuleCoverage = (CFStringRef)@"coverage";
const CFStringRef kCTFontValidationRuleDescription = (CFStringRef)@"testdescription";
const CFStringRef kCTFontValidationRuleFormat = (CFStringRef)@"format";
const CFStringRef kCTFontValidationRuleName = (CFStringRef)@"testname";
const CFStringRef kCTFontValidationRulePriority = (CFStringRef)@"priority";
const CFStringRef kCTFontValidationRuleResult = (CFStringRef)@"result";
const CFStringRef kCTFontValidationRuleSeverity = (CFStringRef)@"severity";
const CFStringRef kCTFontValidationRuleVersion = (CFStringRef)@"version";
const CFStringRef kCTFontValidationTestsFailed = (CFStringRef)@"fail";
const CFStringRef kCTFontValidationTestsPassed = (CFStringRef)@"pass";
const CFStringRef kCTFontValidationTestsRun = (CFStringRef)@"run";
const CFStringRef kCTFontValidationTestsWarned = (CFStringRef)@"warn";
const CGFloat kCTFontWidthExtraCondensed = -0.3;
const CFStringRef kCTFontWildcardNameMatchAttribute = (CFStringRef)@"CTFontWildcardNameMatchAttribute";
const CFStringRef kCTFontWildcardNameMatchKeyName = (CFStringRef)@"CTFontWildcardNameMatchKeyName";
const CFStringRef kCTFontWildcardNameMatchKeyString = (CFStringRef)@"CTFontWildcardNameMatchKeyString";
const CFStringRef kCTFontWildcardNameMatchKeyType = (CFStringRef)@"CTFontWildcardNameMatchKeyType";
const CFStringRef kCTUIFontTextStyleBody = (CFStringRef)@"UICTFontTextStyleBody";
const CFStringRef kCTUIFontTextStyleCallout = (CFStringRef)@"UICTFontTextStyleCallout";
const CFStringRef kCTUIFontTextStyleCaption1 = (CFStringRef)@"UICTFontTextStyleCaption1";
const CFStringRef kCTUIFontTextStyleCaption2 = (CFStringRef)@"UICTFontTextStyleCaption2";
const CFStringRef kCTUIFontTextStyleCaption3 = (CFStringRef)@"UICTFontTextStyleCaption3";
const CFStringRef kCTUIFontTextStyleEmphasizedBody = (CFStringRef)@"UICTFontTextStyleEmphasizedBody";
const CFStringRef kCTUIFontTextStyleEmphasizedExtraLargeTitle = (CFStringRef)@"UICTFontTextStyleEmphasizedExtraLargeTitle";
const CFStringRef kCTUIFontTextStyleEmphasizedExtraLargeTitle2 = (CFStringRef)@"UICTFontTextStyleEmphasizedExtraLargeTitle2";
const CFStringRef kCTUIFontTextStyleExtraLargeTitle = (CFStringRef)@"UICTFontTextStyleExtraLargeTitle";
const CFStringRef kCTUIFontTextStyleExtraLargeTitle2 = (CFStringRef)@"UICTFontTextStyleExtraLargeTitle2";
const CFStringRef kCTUIFontTextStyleFootnote = (CFStringRef)@"UICTFontTextStyleFootnote";
const CFStringRef kCTUIFontTextStyleFootnote1 = (CFStringRef)@"UICTFontTextStyleFootnote";
const CFStringRef kCTUIFontTextStyleFootnote2 = (CFStringRef)@"UICTFontTextStyleFootnote2";
const CFStringRef kCTUIFontTextStyleHeadline = (CFStringRef)@"UICTFontTextStyleHeadline";
const CFStringRef kCTUIFontTextStyleHeadline1 = (CFStringRef)@"UICTFontTextStyleHeadline1";
const CFStringRef kCTUIFontTextStyleHeadline2 = (CFStringRef)@"UICTFontTextStyleHeadline2";
const CFStringRef kCTUIFontTextStyleHeadline3 = (CFStringRef)@"UICTFontTextStyleHeadline3";
const CFStringRef kCTUIFontTextStyleItalicBody = (CFStringRef)@"UICTFontTextStyleItalicBody";
const CFStringRef kCTUIFontTextStyleSection1 = (CFStringRef)@"UICTFontTextStyleSection1";
const CFStringRef kCTUIFontTextStyleSection2 = (CFStringRef)@"UICTFontTextStyleSection2";
const CFStringRef kCTUIFontTextStyleSection3 = (CFStringRef)@"UICTFontTextStyleSection3";
const CFStringRef kCTUIFontTextStyleShortBody = (CFStringRef)@"UICTFontTextStyleShortBody";
const CFStringRef kCTUIFontTextStyleShortCaption1 = (CFStringRef)@"UICTFontTextStyleShortCaption1";
const CFStringRef kCTUIFontTextStyleShortFootnote = (CFStringRef)@"UICTFontTextStyleShortFootnote";
const CFStringRef kCTUIFontTextStyleShortHeadline = (CFStringRef)@"UICTFontTextStyleShortHeadline";
const CFStringRef kCTUIFontTextStyleShortSubhead = (CFStringRef)@"UICTFontTextStyleShortSubhead";
const CFStringRef kCTUIFontTextStyleSubhead = (CFStringRef)@"UICTFontTextStyleSubhead";
const CFStringRef kCTUIFontTextStyleSubhead1 = (CFStringRef)@"UICTFontTextStyleSubhead1";
const CFStringRef kCTUIFontTextStyleSubhead2 = (CFStringRef)@"UICTFontTextStyleSubhead2";
const CFStringRef kCTUIFontTextStyleSubtitle1 = (CFStringRef)@"UICTFontTextStyleSubtitle1";
const CFStringRef kCTUIFontTextStyleSubtitle2 = (CFStringRef)@"UICTFontTextStyleSubtitle2";
const CFStringRef kCTUIFontTextStyleSubtitle3 = (CFStringRef)@"UICTFontTextStyleSubtitle3";
const CFStringRef kCTUIFontTextStyleTallBody = (CFStringRef)@"UICTFontTextStyleTallBody";
const CFStringRef kCTUIFontTextStyleTitle0 = (CFStringRef)@"UICTFontTextStyleTitle0";
const CFStringRef kCTUIFontTextStyleTitle1 = (CFStringRef)@"UICTFontTextStyleTitle1";
const CFStringRef kCTUIFontTextStyleTitle2 = (CFStringRef)@"UICTFontTextStyleTitle2";
const CFStringRef kCTUIFontTextStyleTitle3 = (CFStringRef)@"UICTFontTextStyleTitle3";
const CFStringRef kCTUIFontTextStyleTitle4 = (CFStringRef)@"UICTFontTextStyleTitle4";
