/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTFontDescriptor.h>
#import <CoreText/CTFont.h>
#import <CoreText/CTInternal.h>
#import <CoreGraphics/CGFont.h>
#import "KTFont.h"

const CFStringRef kCTFontURLAttribute = (CFStringRef)@"NSCTFontFileURLAttribute";
const CFStringRef kCTFontNameAttribute = (CFStringRef)@"NSFontNameAttribute";
const CFStringRef kCTFontDisplayNameAttribute = (CFStringRef)@"NSFontVisibleNameAttribute";
const CFStringRef kCTFontFamilyNameAttribute = (CFStringRef)@"NSFontFamilyAttribute";
const CFStringRef kCTFontStyleNameAttribute = (CFStringRef)@"NSFontFaceAttribute";
const CFStringRef kCTFontTraitsAttribute = (CFStringRef)@"NSCTFontTraitsAttribute";
const CFStringRef kCTFontVariationAttribute = (CFStringRef)@"NSCTFontVariationAttribute";
const CFStringRef kCTFontVariationAxesAttribute = (CFStringRef)@"NSCTFontVariationAxesAttribute";
const CFStringRef kCTFontSizeAttribute = (CFStringRef)@"NSFontSizeAttribute";
const CFStringRef kCTFontMatrixAttribute = (CFStringRef)@"NSFontMatrixAttribute";
const CFStringRef kCTFontCascadeListAttribute = (CFStringRef)@"NSCTFontCascadeListAttribute";
const CFStringRef kCTFontCharacterSetAttribute = (CFStringRef)@"NSCTFontCharacterSetAttribute";
const CFStringRef kCTFontLanguagesAttribute = (CFStringRef)@"NSCTFontLanguagesAttribute";
const CFStringRef kCTFontBaselineAdjustAttribute = (CFStringRef)@"NSCTFontBaselineAdjustAttribute";
const CFStringRef kCTFontMacintoshEncodingsAttribute = (CFStringRef)@"NSCTFontMacintoshEncodingsAttribute";
const CFStringRef kCTFontFeaturesAttribute = (CFStringRef)@"NSCTFontFeaturesAttribute";
const CFStringRef kCTFontFeatureSettingsAttribute = (CFStringRef)@"NSCTFontFeatureSettingsAttribute";
const CFStringRef kCTFontFixedAdvanceAttribute = (CFStringRef)@"NSCTFontFixedAdvanceAttribute";
const CFStringRef kCTFontOrientationAttribute = (CFStringRef)@"NSCTFontOrientationAttribute";
const CFStringRef kCTFontFormatAttribute = (CFStringRef)@"NSCTFontFormatAttribute";
const CFStringRef kCTFontRegistrationScopeAttribute = (CFStringRef)@"NSCTFontRegistrationScopeAttribute";
const CFStringRef kCTFontPriorityAttribute = (CFStringRef)@"NSCTFontPriorityAttribute";
const CFStringRef kCTFontEnabledAttribute = (CFStringRef)@"NSCTFontEnabledAttribute";
const CFStringRef kCTFontDownloadableAttribute = (CFStringRef)@"NSCTFontDownloadableAttribute";
const CFStringRef kCTFontDownloadedAttribute = (CFStringRef)@"NSCTFontDownloadedAttribute";
const CFStringRef kCTFontOpticalSizeAttribute = (CFStringRef)@"NSCTFontOpticalSizeAttribute";

const CFStringRef kCTFontDescriptorMatchingSourceDescriptor = (CFStringRef)@"CTFontDescriptorMatchingSourceDescriptor";
const CFStringRef kCTFontDescriptorMatchingDescriptors = (CFStringRef)@"CTFontDescriptorMatchingDescriptors";
const CFStringRef kCTFontDescriptorMatchingResult = (CFStringRef)@"CTFontDescriptorMatchingResult";
const CFStringRef kCTFontDescriptorMatchingPercentage = (CFStringRef)@"CTFontDescriptorMatchingPercentage";
const CFStringRef kCTFontDescriptorMatchingCurrentAssetSize = (CFStringRef)@"CTFontDescriptorMatchingCurrentAssetSize";
const CFStringRef kCTFontDescriptorMatchingTotalDownloadedSize = (CFStringRef)@"CTFontDescriptorMatchingTotalDownloadedSize";
const CFStringRef kCTFontDescriptorMatchingTotalAssetSize = (CFStringRef)@"CTFontDescriptorMatchingTotalAssetSize";
const CFStringRef kCTFontDescriptorMatchingError = (CFStringRef)@"CTFontDescriptorMatchingError";

@implementation _EdenCTFontDescriptor {
    BOOL _isSystemUIFont;
}
- initWithAttributes:(CFDictionaryRef)attributes {
    self = [super init];
    _attributes = attributes ? [(NSDictionary *)attributes mutableCopy] : [[NSMutableDictionary alloc] init];
    _format = -1;
    _isSystemUIFont = NO;
    return self;
}
- (void)dealloc {
    [_attributes release];
    if (_sourceCGFont) CFRelease(_sourceCGFont);
    if (_url) CFRelease(_url);
    [super dealloc];
}
- (void)setSourceCGFont:(CFTypeRef)font {
    if (font) CFRetain(font);
    if (_sourceCGFont) CFRelease(_sourceCGFont);
    _sourceCGFont = font;
}
- (CFTypeRef)sourceCGFont { return _sourceCGFont; }
- (void)setURL:(CFURLRef)url {
    if (url) CFRetain(url);
    if (_url) CFRelease(_url);
    _url = url;
}
- (CFURLRef)url { return _url; }
- (void)setFormat:(int)format { _format = format; }
- (int)format { return _format; }
- (void)setIsSystemUIFont:(BOOL)isSystemUIFont { _isSystemUIFont = isSystemUIFont; }
- (BOOL)isSystemUIFont { return _isSystemUIFont; }
- (NSDictionary *)attributes { return _attributes; }
- (id)attributeForKey:(CFStringRef)key { return key ? [_attributes objectForKey:(id)key] : nil; }
- (void)setAttribute:(id)value forKey:(CFStringRef)key { if (key && value) [_attributes setObject:value forKey:(id)key]; }
- (void)removeAttributeForKey:(CFStringRef)key { if (key) [_attributes removeObjectForKey:(id)key]; }
@end

CFTypeID CTFontDescriptorGetTypeID(void) { return (CFTypeID)_EdenCTFontDescriptorTypeID; }

CTFontDescriptorRef CTFontDescriptorCreateWithNameAndSize(CFStringRef name, CGFloat size) {
    if (name == NULL) return NULL;
    NSMutableDictionary *attrs = [NSMutableDictionary dictionary];
    [attrs setObject:(id)name forKey:(id)kCTFontNameAttribute];
    [attrs setObject:[NSNumber numberWithDouble:size] forKey:(id)kCTFontSizeAttribute];
    return (CTFontDescriptorRef)[[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)attrs];
}

CTFontDescriptorRef CTFontDescriptorCreateWithAttributes(CFDictionaryRef attributes) {
    if (attributes == NULL) return NULL;
    return (CTFontDescriptorRef)[[_EdenCTFontDescriptor alloc] initWithAttributes:attributes];
}

CTFontDescriptorRef CTFontDescriptorCreateCopyWithAttributes(CTFontDescriptorRef original, CFDictionaryRef attributes) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)original;
    if (desc == NULL) return NULL;
    _EdenCTFontDescriptor *copy = [[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)[desc attributes]];
    [copy setURL:[desc url]];
    [copy setFormat:[desc format]];
    [copy setIsSystemUIFont:[desc isSystemUIFont]];
    if (attributes) {
        NSDictionary *add = (NSDictionary *)attributes;
        for (id key in add) [[copy attributes] setValue:[add objectForKey:key] forKey:key];
        /* A name/family override denotes a different font; drop the source. */
        if ([add objectForKey:(id)kCTFontNameAttribute] == nil &&
            [add objectForKey:(id)kCTFontFamilyNameAttribute] == nil)
            [copy setSourceCGFont:[desc sourceCGFont]];
    } else {
        [copy setSourceCGFont:[desc sourceCGFont]];
    }
    return (CTFontDescriptorRef)copy;
}

/* Host probe: the family copy is the matched descriptor of the family with the
   original font's style, carrying only the PostScript name; NULL when the
   family has no such face. */
CTFontDescriptorRef CTFontDescriptorCreateCopyWithFamily(CTFontDescriptorRef original, CFStringRef family) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)original;
    if (desc == NULL || family == NULL) return NULL;
    CTFontRef font = CTFontCreateWithFontDescriptor(original, 0, NULL);
    if (font == NULL) return NULL;
    CTFontRef copy = CTFontCreateCopyWithFamily(font, 0, NULL, family);
    CFRelease(font);
    if (copy == NULL) return NULL;
    CFStringRef name = CTFontCopyPostScriptName(copy);
    CFRelease(copy);
    if (name == NULL) return NULL;
    NSDictionary *attrs = [NSDictionary dictionaryWithObject:(id)name forKey:(id)kCTFontNameAttribute];
    CFRelease(name);
    _EdenCTFontDescriptor *result = [[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)attrs];
    [result setURL:[desc url]];
    [result setFormat:[desc format]];
    return (CTFontDescriptorRef)result;
}

/* Host probe: the original attributes are kept and the PostScript name of the
   face with the wanted traits replaces the name; NULL when no such face. */
CTFontDescriptorRef CTFontDescriptorCreateCopyWithSymbolicTraits(CTFontDescriptorRef original, CTFontSymbolicTraits symTraitValue, CTFontSymbolicTraits symTraitMask) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)original;
    if (desc == NULL) return NULL;
    CTFontRef font = CTFontCreateWithFontDescriptor(original, 0, NULL);
    if (font == NULL) return NULL;
    CTFontRef copy = CTFontCreateCopyWithSymbolicTraits(font, 0, NULL, symTraitValue, symTraitMask);
    CFRelease(font);
    if (copy == NULL) return NULL;
    CFStringRef name = CTFontCopyPostScriptName(copy);
    CFRelease(copy);
    if (name == NULL) return NULL;
    NSDictionary *attrs = [NSDictionary dictionaryWithObject:(id)name forKey:(id)kCTFontNameAttribute];
    CFRelease(name);
    return CTFontDescriptorCreateCopyWithAttributes(original, (CFDictionaryRef)attrs);
}

CTFontDescriptorRef CTFontDescriptorCreateCopyWithVariation(CTFontDescriptorRef original, CFNumberRef variationIdentifier, CGFloat variationValue) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)original;
    if (desc == NULL || variationIdentifier == NULL) return NULL;
    NSMutableDictionary *variation = [NSMutableDictionary dictionary];
    id existing = [desc attributeForKey:kCTFontVariationAttribute];
    if ([existing isKindOfClass:[NSDictionary class]]) [variation addEntriesFromDictionary:existing];
    [variation setObject:[NSNumber numberWithDouble:variationValue] forKey:(id)variationIdentifier];
    NSDictionary *attrs = [NSDictionary dictionaryWithObject:variation forKey:(id)kCTFontVariationAttribute];
    return CTFontDescriptorCreateCopyWithAttributes(original, (CFDictionaryRef)attrs);
}

CTFontDescriptorRef CTFontDescriptorCreateCopyWithFeature(CTFontDescriptorRef original, CFNumberRef featureTypeIdentifier, CFNumberRef featureSelectorIdentifier) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)original;
    if (desc == NULL || featureTypeIdentifier == NULL || featureSelectorIdentifier == NULL) return NULL;
    NSMutableArray *settings = [NSMutableArray array];
    id existing = [desc attributeForKey:kCTFontFeatureSettingsAttribute];
    if ([existing isKindOfClass:[NSArray class]]) [settings addObjectsFromArray:existing];
    NSDictionary *feature = [NSDictionary dictionaryWithObjectsAndKeys:
        (id)featureTypeIdentifier, (id)kCTFontFeatureTypeIdentifierKey,
        (id)featureSelectorIdentifier, (id)kCTFontFeatureSelectorIdentifierKey, nil];
    [settings addObject:feature];
    NSDictionary *attrs = [NSDictionary dictionaryWithObject:settings forKey:(id)kCTFontFeatureSettingsAttribute];
    return CTFontDescriptorCreateCopyWithAttributes(original, (CFDictionaryRef)attrs);
}

static CTFontFormat _EdenFontFormatForCGFont(CGFontRef font) {
    CFDataRef table = CGFontCopyTableForTag(font, 'glyf');
    if (table) { CFRelease(table); return kCTFontFormatOpenTypeTrueType; }
    table = CGFontCopyTableForTag(font, 'CFF ');
    if (table) { CFRelease(table); return kCTFontFormatOpenTypePostScript; }
    return kCTFontFormatUnrecognized;
}

/* The font backend resolves a name to a font (PostScript name first, then
   family/display name as the SDK documents); the matched descriptor carries
   the attributes Apple derives from the resolved font. */
CTFontDescriptorRef _EdenCTFontDescriptorCreateMatching(CTFontDescriptorRef descriptor) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc == NULL) return NULL;
    CTFontRef font = CTFontCreateWithFontDescriptor(descriptor, 12, NULL);
    if (font == NULL) return NULL;
    NSMutableDictionary *attrs = [NSMutableDictionary dictionaryWithDictionary:[desc attributes]];
    CFStringRef value = CTFontCopyPostScriptName(font);
    if (value) { [attrs setObject:(id)value forKey:(id)kCTFontNameAttribute]; CFRelease(value); }
    value = CTFontCopyFamilyName(font);
    if (value) { [attrs setObject:(id)value forKey:(id)kCTFontFamilyNameAttribute]; CFRelease(value); }
    value = CTFontCopyFullName(font);
    if (value) { [attrs setObject:(id)value forKey:(id)kCTFontDisplayNameAttribute]; CFRelease(value); }
    BOOL isSystemUI = [(KTFont *)font isUIFont];
    CGFontRef cg = CTFontCopyGraphicsFont(font, NULL);
    int format = -1;
    if (cg) {
        format = (int)_EdenFontFormatForCGFont(cg);
        [attrs setObject:[NSNumber numberWithInt:format] forKey:(id)kCTFontFormatAttribute];
    }
    CFRelease(font);
    _EdenCTFontDescriptor *result = [[_EdenCTFontDescriptor alloc] initWithAttributes:(CFDictionaryRef)attrs];
    [result setFormat:format];
    [result setIsSystemUIFont:isSystemUI];
    if (cg) { [result setSourceCGFont:cg]; CGFontRelease(cg); }
    [result setURL:[desc url]];
    return (CTFontDescriptorRef)result;
}

CFArrayRef CTFontDescriptorCreateMatchingFontDescriptors(CTFontDescriptorRef descriptor, CFSetRef mandatoryAttributes) {
    (void)mandatoryAttributes;
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc == NULL) return NULL;
    return _EdenCTFontManagerCreateMatchingDescriptors((CFDictionaryRef)[desc attributes]);
}

CTFontDescriptorRef CTFontDescriptorCreateMatchingFontDescriptor(CTFontDescriptorRef descriptor, CFSetRef mandatoryAttributes) {
    (void)mandatoryAttributes;
    return _EdenCTFontDescriptorCreateMatching(descriptor);
}

bool CTFontDescriptorMatchFontDescriptorsWithProgressHandler(CFArrayRef descriptors, CFSetRef mandatoryAttributes, CTFontDescriptorProgressHandler progressBlock) {
    if (descriptors == NULL) return false;
    NSMutableArray *results = [NSMutableArray array];
    for (CFIndex i = 0; i < CFArrayGetCount(descriptors); i++) {
        CTFontDescriptorRef d = (CTFontDescriptorRef)CFArrayGetValueAtIndex(descriptors, i);
        CTFontDescriptorRef m = CTFontDescriptorCreateMatchingFontDescriptor(d, mandatoryAttributes);
        if (m) { [results addObject:(id)m]; CFRelease(m); }
    }
    if (progressBlock) {
        NSDictionary *begin = [NSDictionary dictionaryWithObject:(id)descriptors forKey:(id)kCTFontDescriptorMatchingSourceDescriptor];
        progressBlock(kCTFontDescriptorMatchingWillBeginQuerying, (CFDictionaryRef)begin);
        progressBlock(kCTFontDescriptorMatchingDidBegin, (CFDictionaryRef)begin);
        NSDictionary *matched = [NSDictionary dictionaryWithObjectsAndKeys:
            (id)descriptors, (id)kCTFontDescriptorMatchingSourceDescriptor,
            results, (id)kCTFontDescriptorMatchingDescriptors, nil];
        progressBlock(kCTFontDescriptorMatchingDidMatch, (CFDictionaryRef)matched);
        NSDictionary *done = [NSDictionary dictionaryWithObjectsAndKeys:
            (id)descriptors, (id)kCTFontDescriptorMatchingSourceDescriptor,
            results, (id)kCTFontDescriptorMatchingResult,
            [NSNumber numberWithInt:100], (id)kCTFontDescriptorMatchingPercentage, nil];
        progressBlock(kCTFontDescriptorMatchingDidFinish, (CFDictionaryRef)done);
    }
    return YES;
}

CFDictionaryRef CTFontDescriptorCopyAttributes(CTFontDescriptorRef descriptor) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc == NULL) return NULL;
    return (CFDictionaryRef)[[NSDictionary alloc] initWithDictionary:[desc attributes]];
}

CFTypeRef CTFontDescriptorCopyAttribute(CTFontDescriptorRef descriptor, CFStringRef attribute) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc == NULL || attribute == NULL) return NULL;
    id value = [desc attributeForKey:attribute];
    if (value != nil) return (CFTypeRef)[value retain];
    if (CFEqual(attribute, kCTFontURLAttribute)) {
        CFURLRef url = [desc url];
        return url ? (CFTypeRef)CFRetain(url) : NULL;
    }
    if (CFEqual(attribute, kCTFontFormatAttribute))
        return [desc format] >= 0 ? (CFTypeRef)[[NSNumber numberWithInt:[desc format]] retain] : NULL;
    if (CFEqual(attribute, kCTFontRegistrationScopeAttribute))
        return (CFTypeRef)[[NSNumber numberWithInt:0] retain];
    if (CFEqual(attribute, kCTFontEnabledAttribute))
        return (CFTypeRef)[[NSNumber numberWithBool:YES] retain];
    if (CFEqual(attribute, kCTFontPriorityAttribute))
        return (CFTypeRef)[[NSNumber numberWithInt:60000] retain];
    /* Values Apple derives from the font itself. */
    bool fontDerived = CFEqual(attribute, kCTFontFamilyNameAttribute) ||
        CFEqual(attribute, kCTFontDisplayNameAttribute) || CFEqual(attribute, kCTFontStyleNameAttribute) ||
        CFEqual(attribute, kCTFontTraitsAttribute) || CFEqual(attribute, kCTFontVariationAxesAttribute) ||
        CFEqual(attribute, kCTFontCharacterSetAttribute) || CFEqual(attribute, kCTFontLanguagesAttribute);
    if (!fontDerived) return NULL;
    CTFontRef font = CTFontCreateWithFontDescriptor(descriptor, 12, NULL);
    CFTypeRef result = NULL;
    if (font != NULL) {
        if (CFEqual(attribute, kCTFontFamilyNameAttribute)) result = CTFontCopyFamilyName(font);
        else if (CFEqual(attribute, kCTFontDisplayNameAttribute)) result = CTFontCopyDisplayName(font);
        else if (CFEqual(attribute, kCTFontStyleNameAttribute)) result = CTFontCopyName(font, kCTFontStyleNameKey);
        else if (CFEqual(attribute, kCTFontTraitsAttribute)) result = CTFontCopyTraits(font);
        else if (CFEqual(attribute, kCTFontVariationAxesAttribute)) result = CTFontCopyVariationAxes(font);
        else if (CFEqual(attribute, kCTFontCharacterSetAttribute)) result = CTFontCopyCharacterSet(font);
        else if (CFEqual(attribute, kCTFontLanguagesAttribute)) result = CTFontCopySupportedLanguages(font);
        CFRelease(font);
    }
    if (result == NULL && CFEqual(attribute, kCTFontStyleNameAttribute)) {
        NSString *ps = (NSString *)[desc attributeForKey:kCTFontNameAttribute];
        NSString *low = ps ? [ps lowercaseString] : @"";
        BOOL isBold = [low rangeOfString:@"bold"].location != NSNotFound;
        BOOL isItalic = ([low rangeOfString:@"italic"].location != NSNotFound ||
                         [low rangeOfString:@"oblique"].location != NSNotFound);
        NSString *fallback = (isBold && isItalic) ? @"Bold Italic"
                           : isBold ? @"Bold"
                           : isItalic ? @"Italic"
                           : @"Regular";
        result = (CFTypeRef)[fallback retain];
    }
    return result;
}

CFTypeRef CTFontDescriptorCopyLocalizedAttribute(CTFontDescriptorRef descriptor, CFStringRef attribute, CFStringRef *language) {
    bool localizable = attribute && (CFEqual(attribute, kCTFontNameAttribute) ||
        CFEqual(attribute, kCTFontFamilyNameAttribute) || CFEqual(attribute, kCTFontDisplayNameAttribute) ||
        CFEqual(attribute, kCTFontStyleNameAttribute));
    if (!localizable) {
        if (language) *language = NULL;
        return NULL;
    }
    CFTypeRef value = CTFontDescriptorCopyAttribute(descriptor, attribute);
    if (language) *language = value ? (CFStringRef)[@"en" retain] : NULL;
    return value;
}

CTFontSymbolicTraits CTFontDescriptorGetSymbolicTraits(CTFontDescriptorRef descriptor) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc == NULL) return 0;
    id traits = [desc attributeForKey:kCTFontTraitsAttribute];
    if ([traits isKindOfClass:[NSDictionary class]]) {
        id symbolic = [(NSDictionary *)traits objectForKey:(id)kCTFontSymbolicTrait];
        if ([symbolic isKindOfClass:[NSNumber class]])
            return (CTFontSymbolicTraits)[symbolic unsignedIntValue];
    }
    CTFontRef font = CTFontCreateWithFontDescriptor(descriptor, 0, NULL);
    if (font == NULL) return 0;
    CTFontSymbolicTraits result = CTFontGetSymbolicTraits(font);
    CFRelease(font);
    return result;
}

void _EdenCTFontDescriptorSetSystemUIFont(CTFontDescriptorRef descriptor, BOOL isSystemUIFont) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc != NULL) [desc setIsSystemUIFont:isSystemUIFont];
}

bool CTFontDescriptorIsSystemUIFont(CTFontDescriptorRef descriptor) {
    _EdenCTFontDescriptor *desc = (_EdenCTFontDescriptor *)descriptor;
    if (desc == NULL) return false;
    return [desc isSystemUIFont] ? true : false;
}
