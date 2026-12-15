/* Copyright (c) 2008 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */

#import <CoreText/CTFont.h>
#import <CoreText/CTInternal.h>
#import "KTFont.h"
#import <Onyx2D/O2Font.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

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

CFTypeID CTFontGetTypeID(void) { return (CFTypeID)_EdenCTFontTypeID; }

BOOL _EdenCTFontIsFont(CFTypeRef obj) {
    return obj != NULL && [(id)obj isKindOfClass:[KTFont class]];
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

CTFontSymbolicTraits CTFontGetSymbolicTraits(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return 0;
    CGFontRef cg = [kt cgFont];
    unsigned short weight = 400, fsSelection = 0, familyClass = 0;
    _EdenOS2(cg, &weight, NULL, &fsSelection, &familyClass, NULL);
    CTFontSymbolicTraits traits = (CTFontSymbolicTraits)((familyClass >> 8) << 28);
    if (weight >= 600) traits |= kCTFontTraitBold;
    if ((fsSelection & (1 << 0)) || (_EdenMacStyle(cg) & (1 << 1))) traits |= kCTFontTraitItalic;
    if (_EdenPostFixedPitch(cg)) traits |= kCTFontTraitMonoSpace;
    return traits;
}

/* Normalized weight trait, measured on the host per OS/2 weight class. */
static double _EdenWeightTrait(unsigned weight) {
    static const struct { unsigned weight; double value; } table[] = {
        { 50, -0.75 }, { 100, -0.6 }, { 200, -0.4 }, { 300, -0.23 }, { 400, 0.0 },
        { 500, 0.2 }, { 600, 0.3 }, { 700, 0.4 }, { 800, 0.6 }, { 900, 0.8 }, { 1000, 1.0 },
    };
    const int count = sizeof(table) / sizeof(table[0]);
    if (weight <= table[0].weight) return table[0].value;
    for (int i = 1; i < count; i++) {
        if (weight <= table[i].weight) {
            double span = (double)(table[i].weight - table[i - 1].weight);
            double t = (weight - table[i - 1].weight) / span;
            return table[i - 1].value + t * (table[i].value - table[i - 1].value);
        }
    }
    return table[count - 1].value;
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

/* ---- creation ---- */

CTFontRef CTFontCreateWithGraphicsFont(CGFontRef cgFont, CGFloat size, CGAffineTransform *xform, id attributes) {
    (void)xform; (void)attributes;
    if (cgFont == NULL) return NULL;
    return [[KTFont alloc] initWithFont:cgFont size:size];
}

CTFontRef CTFontCreateWithName(CFStringRef name, CGFloat size, CGAffineTransform *matrix) {
    return CTFontCreateWithNameAndOptions(name, size, matrix, 0);
}

CTFontRef CTFontCreateWithNameAndOptions(CFStringRef name, CGFloat size, CGAffineTransform *matrix, CTFontOptions options) {
    (void)matrix;
    if (name == NULL) return NULL;
    if (options != 0) {
        static int warned = 0;
        if (!warned) { warned = 1; fprintf(stderr, "[EDEN-UNIMPL] CTFontCreateWithNameAndOptions options=0x%x ignored\n", (unsigned)options); }
    }
    CGFontRef cgFont = _EdenCTFontManagerCopyFontForName(name);
    if (cgFont == NULL) cgFont = CGFontCreateWithFontName(name);
    if (cgFont == NULL) return NULL;
    CTFontRef font = [[KTFont alloc] initWithFont:cgFont size:size];
    CGFontRelease(cgFont);
    return font;
}

CTFontRef CTFontCreateWithFontDescriptor(CTFontDescriptorRef descriptor, CGFloat size, CGAffineTransform *matrix) {
    return CTFontCreateWithFontDescriptorAndOptions(descriptor, size, matrix, 0);
}

CTFontRef CTFontCreateWithFontDescriptorAndOptions(CTFontDescriptorRef descriptor, CGFloat size, CGAffineTransform *matrix, CTFontOptions options) {
    (void)matrix;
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
    CTFontRef font = NULL;
    /* A descriptor copied from a font denotes that exact font, even when
       it is not installed under its PostScript name (data-provider fonts). */
    if ([desc sourceCGFont] != nil)
        font = [[KTFont alloc] initWithFont:(CGFontRef)[desc sourceCGFont] size:size];
    else {
        id name = [desc attributeForKey:kCTFontNameAttribute];
        if (name == nil) name = [desc attributeForKey:kCTFontFamilyNameAttribute];
        if (name == nil) name = [desc attributeForKey:kCTFontDisplayNameAttribute];
        if (![name isKindOfClass:[NSString class]]) name = @"Helvetica";
        font = CTFontCreateWithName((CFStringRef)name, size, NULL);
    }
    id variation = [desc attributeForKey:kCTFontVariationAttribute];
    if (font != NULL && [variation isKindOfClass:[NSDictionary class]]) [(KTFont *)font setVariation:variation];
    return font;
}

CTFontRef CTFontCreateUIFontForLanguage(CTFontUIFontType uiFontType, CGFloat size, NSString *language) {
    return [[KTFont alloc] initWithUIFontType:uiFontType size:size language:language];
}

CTFontRef CTFontCreateCopyWithAttributes(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CTFontDescriptorRef attributes) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    CGFloat useSize = size > 0 ? size : CTFontGetSize(font);
    /* No name override: clone the underlying CGFont directly. Going through
       CGFontCreateWithFontName fails for data-provider fonts, which are not
       installed under their PostScript name (host probe: font-copy-size). */
    _EdenCTFontDescriptor *attrDesc = (_EdenCTFontDescriptor *)attributes;
    id overrideName = attrDesc ? [attrDesc attributeForKey:kCTFontNameAttribute] : nil;
    id overrideFamily = attrDesc ? [attrDesc attributeForKey:kCTFontFamilyNameAttribute] : nil;
    if (overrideName == nil && overrideFamily == nil) {
        CGFontRef cg = [kt cgFont];
        if (cg != NULL) {
            (void)matrix;
            KTFont *copy = [[KTFont alloc] initWithFont:cg size:useSize];
            NSDictionary *variation = [kt variation];
            id add = attrDesc ? [attrDesc attributeForKey:kCTFontVariationAttribute] : nil;
            if ([add isKindOfClass:[NSDictionary class]]) {
                NSMutableDictionary *merged = [NSMutableDictionary dictionary];
                if ([variation isKindOfClass:[NSDictionary class]]) [merged addEntriesFromDictionary:variation];
                [merged addEntriesFromDictionary:add];
                variation = merged;
            }
            if ([variation isKindOfClass:[NSDictionary class]]) [copy setVariation:variation];
            return copy;
        }
    }
    CTFontDescriptorRef base = CTFontCopyFontDescriptor(font);
    if (base == NULL) return NULL;
    CFDictionaryRef attrs = attributes ? CTFontDescriptorCopyAttributes(attributes) : NULL;
    CTFontDescriptorRef merged = attrs ? CTFontDescriptorCreateCopyWithAttributes(base, attrs) : (CTFontDescriptorRef)CFRetain(base);
    if (attrs) CFRelease(attrs);
    CFRelease(base);
    if (merged == NULL) return NULL;
    CTFontRef result = CTFontCreateWithFontDescriptor(merged, useSize, matrix);
    CFRelease(merged);
    return result;
}

CTFontRef CTFontCreateCopyWithSymbolicTraits(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CTFontSymbolicTraits symTraitValue, CTFontSymbolicTraits symTraitMask) {
    if (font == NULL) return NULL;
    CTFontSymbolicTraits have = CTFontGetSymbolicTraits(font);
    if ((have & symTraitMask) != (symTraitValue & symTraitMask)) return NULL;
    return CTFontCreateCopyWithAttributes(font, size, matrix, NULL);
}

CTFontRef CTFontCreateCopyWithFamily(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CFStringRef family) {
    if (font == NULL || family == NULL) return NULL;
    return CTFontCreateWithName(family, size > 0 ? size : CTFontGetSize(font), matrix);
}

CTFontRef CTFontCreateForString(CTFontRef currentFont, CFStringRef string, CFRange range) {
    return CTFontCreateForStringWithLanguage(currentFont, string, range, NULL);
}

CTFontRef CTFontCreateForStringWithLanguage(CTFontRef currentFont, CFStringRef string, CFRange range, CFStringRef language) {
    if (currentFont == NULL || string == NULL) return NULL;
    CFIndex length = CFStringGetLength(string);
    if (range.location < 0) range.location = 0;
    if (range.length <= 0 || range.location + range.length > length) range.length = length - range.location;
    /* Use the font's cascade list first (the documented fallback order). */
    CTFontDescriptorRef desc = CTFontCopyFontDescriptor(currentFont);
    CFArrayRef cascade = desc ? (CFArrayRef)CTFontDescriptorCopyAttribute(desc, kCTFontCascadeListAttribute) : NULL;
    if (desc) CFRelease(desc);
    if (cascade && CFGetTypeID(cascade) == CFArrayGetTypeID()) {
        for (CFIndex i = 0; i < CFArrayGetCount(cascade); i++) {
            CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(cascade, i);
            CTFontRef candidate = CTFontCreateWithFontDescriptor(d, CTFontGetSize(currentFont), NULL);
            if (candidate == NULL) continue;
            bool covers = true;
            for (CFIndex j = 0; j < range.length && covers; j++) {
                UniChar u = CFStringGetCharacterAtIndex(string, range.location + j);
                CGGlyph g = 0;
                if (!CTFontGetGlyphsForCharacters(candidate, &u, &g, 1) || g == 0) covers = false;
            }
            if (covers) { if (cascade) CFRelease(cascade); return candidate; }
            CFRelease(candidate);
        }
    }
    if (cascade) CFRelease(cascade);
    (void)language;
    return (CTFontRef)CFRetain(currentFont);
}

/* ---- descriptor interop ---- */

CTFontDescriptorRef CTFontCopyFontDescriptor(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
    CFStringRef ps = CTFontCopyPostScriptName(font);
    if (ps) { [attrs setObject:(id)ps forKey:(id)kCTFontNameAttribute]; CFRelease(ps); }
    [attrs setObject:[NSNumber numberWithDouble:CTFontGetSize(font)] forKey:(id)kCTFontSizeAttribute];
    NSDictionary *variation = [kt variation];
    if ([variation isKindOfClass:[NSDictionary class]]) [attrs setObject:variation forKey:(id)kCTFontVariationAttribute];
    _EdenCTFontDescriptor *result = [[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)attrs];
    [result setSourceCGFont:[kt cgFont]];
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
    for (size_t i = 0; i < count; i++) if (glyphs[i] == 0) return false;
    return true;
}
CGRect CTFontGetBoundingBox(CTFontRef self) { return [self boundingRect]; }
CGFloat CTFontGetUnderlinePosition(CTFontRef self) { return [self underlinePosition]; }
CGFloat CTFontGetUnderlineThickness(CTFontRef self) { return [self underlineThickness]; }
CGFloat CTFontGetAscent(CTFontRef self) { return [self ascender]; }
CGFloat CTFontGetDescent(CTFontRef self) { return [self descender]; }
CGFloat CTFontGetLeading(CTFontRef self) { return [self leading]; }
CGFloat CTFontGetSlantAngle(CTFontRef self) { return [self italicAngle]; }
CGFloat CTFontGetXHeight(CTFontRef self) { return [self xHeight]; }
CGFloat CTFontGetCapHeight(CTFontRef self) { return [self capHeight]; }
CGPathRef CTFontCreatePathForGlyph(CTFontRef self, CGGlyph glyph, CGAffineTransform *xform) {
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
    (void)font;
    return CGAffineTransformIdentity;
}

CFCharacterSetRef CTFontCopyCharacterSet(CTFontRef font) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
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
    return (CFCharacterSetRef)result;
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
    CTFontDescriptorRef desc = CTFontCopyFontDescriptor(font);
    CFArrayRef cascade = desc ? (CFArrayRef)CTFontDescriptorCopyAttribute(desc, kCTFontCascadeListAttribute) : NULL;
    if (desc) CFRelease(desc);
    if (cascade) return cascade;
    return CFArrayCreate(NULL, NULL, 0, &kCFTypeArrayCallBacks);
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

CGRect CTFontGetBoundingRectsForGlyphs(CTFontRef font, CTFontOrientation orientation, const CGGlyph *glyphs, CGRect *boundingRects, CFIndex count) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || glyphs == NULL || count <= 0) return CGRectNull;
    CGFloat size = CTFontGetSize(font);
    CGFloat upem = CTFontGetUnitsPerEm(font);
    CGRect unionRect = CGRectNull;
    for (CFIndex i = 0; i < count; i++) {
        CGRect r = [kt inkBoundsForGlyph:glyphs[i]];
        if (upem > 0) {
            r.origin.x = r.origin.x * size / upem;
            r.origin.y = r.origin.y * size / upem;
            r.size.width = r.size.width * size / upem;
            r.size.height = r.size.height * size / upem;
        }
        if (boundingRects) boundingRects[i] = r;
        unionRect = CGRectIsNull(unionRect) ? r : CGRectUnion(unionRect, r);
    }
    (void)orientation;
    return unionRect;
}

CGRect CTFontGetOpticalBoundsForGlyphs(CTFontRef font, const CGGlyph *glyphs, CGRect *boundingRects, CFIndex count, CFOptionFlags options) {
    (void)options;
    return CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, glyphs, boundingRects, count);
}

double CTFontGetAdvancesForGlyphs(CTFontRef self, CTFontOrientation orientation, const CGGlyph *glyphs, CGSize *advances, size_t count) {
    KTFont *kt = (KTFont *)self;
    if (kt == NULL) return 0;
    if (orientation == kCTFontOrientationVertical) {
        CGFloat sum = 0;
        for (size_t i = 0; i < count; i++) {
            CGSize a = CGSizeZero;
            [kt getAdvancements:&a forGlyphs:&glyphs[i] count:1];
            if (advances) advances[i] = CGSizeMake(0, a.width);
            sum += a.width;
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
    if (translations == NULL || glyphs == NULL) return;
    CGFloat ascent = CTFontGetAscent(font);
    CGFloat descent = CTFontGetDescent(font);
    for (CFIndex i = 0; i < count; i++) {
        CGSize advance = CGSizeZero;
        [font getAdvancements:&advance forGlyphs:&glyphs[i] count:1];
        translations[i] = CGSizeMake(-advance.width / 2, -(ascent + descent) / 2);
    }
}

CGFontRef CTFontCopyGraphicsFont(CTFontRef font, CTFontDescriptorRef *attributes) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL) return NULL;
    if (attributes) *attributes = CTFontCopyFontDescriptor(font);
    return CGFontRetain([kt cgFont]);
}

void CTFontDrawGlyphs(CTFontRef font, const CGGlyph *glyphs, const CGPoint *positions, size_t count, CGContextRef context) {
    KTFont *kt = (KTFont *)font;
    if (kt == NULL || context == NULL || glyphs == NULL || positions == NULL) return;
    CGContextSaveGState(context);
    CGContextSetFont(context, [kt cgFont]);
    CGContextSetFontSize(context, CTFontGetSize(font));
    for (size_t i = 0; i < count; i++) {
        CGContextSetTextPosition(context, positions[i].x, positions[i].y);
        CGContextShowGlyphs(context, &glyphs[i], 1);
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

CFArrayRef CTFontCopyFeatures(CTFontRef font) {
    CTFontDescriptorRef desc = CTFontCopyFontDescriptor(font);
    if (desc == NULL) return NULL;
    CFArrayRef features = (CFArrayRef)CTFontDescriptorCopyAttribute(desc, kCTFontFeaturesAttribute);
    CFRelease(desc);
    return features;
}

CFArrayRef CTFontCopyFeatureSettings(CTFontRef font) {
    CTFontDescriptorRef desc = CTFontCopyFontDescriptor(font);
    if (desc == NULL) return NULL;
    CFArrayRef settings = (CFArrayRef)CTFontDescriptorCopyAttribute(desc, kCTFontFeatureSettingsAttribute);
    CFRelease(desc);
    return settings;
}

uint32_t CTGetCoreTextVersion(void) {
    return 0x000d0000;
}
