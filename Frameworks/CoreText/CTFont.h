/* Copyright (c) 2007 Christopher J. W. Lloyd

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files(the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE. */
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#import <CoreText/CoreTextExport.h>
#import <CoreText/CTFontDescriptor.h>
#import <CoreGraphics/CGAffineTransform.h>
#import <CoreGraphics/CGFont.h>
#import <CoreGraphics/CGPath.h>
#import <CoreGraphics/CGContext.h>

@class KTFont;

typedef KTFont *CTFontRef;

typedef enum {
    kCTFontSystemFontType = 2,
    kCTFontEmphasizedSystemFontType = 3,
    kCTFontSmallSystemFontType = 4,
    kCTFontSmallEmphasizedSystemFontType = 5,
    kCTFontMiniSystemFontType = 6,
    kCTFontMiniEmphasizedSystemFontType = 7,
    kCTFontViewsFontType = 8,
    kCTFontApplicationFontType = 9,
    kCTFontLabelFontType = 10,
    kCTFontMenuTitleFontType = 11,
    kCTFontMenuItemFontType = 12,
    kCTFontMenuItemMarkFontType = 13,
    kCTFontMenuItemCmdKeyFontType = 14,
    kCTFontWindowTitleFontType = 15,
    kCTFontPushButtonFontType = 16,
    kCTFontUtilityWindowTitleFontType = 17,
    kCTFontAlertHeaderFontType = 18,
    kCTFontSystemDetailFontType = 19,
    kCTFontEmphasizedSystemDetailFontType = 20,
    kCTFontToolbarFontType = 21,
    kCTFontSmallToolbarFontType = 22,
    kCTFontMessageFontType = 23,
    kCTFontPaletteFontType = 24,
    kCTFontToolTipFontType = 25,
    kCTFontControlContentFontType = 26
} CTFontUIFontType;

typedef enum {
    kCTFontOrientationDefault = 0,
    kCTFontOrientationHorizontal = 1,
    kCTFontOrientationVertical = 2
} CTFontOrientation;

typedef uint32_t CTFontOptions;
enum {
    kCTFontOptionsDefault = 0,
    kCTFontOptionsPreventAutoActivation = (1 << 0),
    kCTFontOptionsPreferSystemFont = (1 << 1)
};

CORETEXT_EXPORT const CFStringRef kCTFontCopyrightNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontFamilyNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontSubFamilyNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontStyleNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontUniqueNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontFullNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontVersionNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontPostScriptNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontTrademarkNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontManufacturerNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontDesignerNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptionNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontVendorURLNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontDesignerURLNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontLicenseNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontLicenseURLNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontSampleTextNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontPostScriptCIDNameKey;

CORETEXT_EXPORT const CFStringRef kCTFontVariationAxisIdentifierKey;
CORETEXT_EXPORT const CFStringRef kCTFontVariationAxisMinimumValueKey;
CORETEXT_EXPORT const CFStringRef kCTFontVariationAxisMaximumValueKey;
CORETEXT_EXPORT const CFStringRef kCTFontVariationAxisDefaultValueKey;
CORETEXT_EXPORT const CFStringRef kCTFontVariationAxisNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontVariationAxisHiddenKey;

CORETEXT_EXPORT const CFStringRef kCTFontFeatureTypeIdentifierKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureTypeNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureTypeExclusiveKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureTypeSelectorsKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureSelectorIdentifierKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureSelectorNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureSelectorDefaultKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureSelectorSettingKey;
CORETEXT_EXPORT const CFStringRef kCTFontOpenTypeFeatureTag;
CORETEXT_EXPORT const CFStringRef kCTFontOpenTypeFeatureValue;

CORETEXT_EXPORT const CFStringRef kCTBaselineClassRoman;
CORETEXT_EXPORT const CFStringRef kCTBaselineClassIdeographicCentered;
CORETEXT_EXPORT const CFStringRef kCTBaselineClassIdeographicLow;
CORETEXT_EXPORT const CFStringRef kCTBaselineClassIdeographicHigh;
CORETEXT_EXPORT const CFStringRef kCTBaselineClassHanging;
CORETEXT_EXPORT const CFStringRef kCTBaselineClassMath;
CORETEXT_EXPORT const CFStringRef kCTBaselineReferenceFont;
CORETEXT_EXPORT const CFStringRef kCTBaselineOriginalFont;

CORETEXT_EXPORT CFTypeID CTFontGetTypeID(void);
CORETEXT_EXPORT CTFontRef CTFontCreateWithGraphicsFont(CGFontRef cgFont, CGFloat size, CGAffineTransform *xform, id attributes);
CORETEXT_EXPORT CTFontRef CTFontCreateWithName(CFStringRef name, CGFloat size, CGAffineTransform *matrix);
CORETEXT_EXPORT CTFontRef CTFontCreateWithNameAndOptions(CFStringRef name, CGFloat size, CGAffineTransform *matrix, CTFontOptions options);
CORETEXT_EXPORT CTFontRef CTFontCreateWithFontDescriptor(CTFontDescriptorRef descriptor, CGFloat size, CGAffineTransform *matrix);
CORETEXT_EXPORT CTFontRef CTFontCreateWithFontDescriptorAndOptions(CTFontDescriptorRef descriptor, CGFloat size, CGAffineTransform *matrix, CTFontOptions options);
CORETEXT_EXPORT CTFontRef CTFontCreateUIFontForLanguage(CTFontUIFontType uiFontType, CGFloat size, NSString *language);
CORETEXT_EXPORT CTFontRef CTFontCreateCopyWithAttributes(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CTFontDescriptorRef attributes);
CORETEXT_EXPORT CTFontRef CTFontCreateCopyWithSymbolicTraits(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CTFontSymbolicTraits symTraitValue, CTFontSymbolicTraits symTraitMask);
CORETEXT_EXPORT CTFontRef CTFontCreateCopyWithFamily(CTFontRef font, CGFloat size, CGAffineTransform *matrix, CFStringRef family);
CORETEXT_EXPORT CTFontRef CTFontCreateForString(CTFontRef currentFont, CFStringRef string, CFRange range);
CORETEXT_EXPORT CTFontRef CTFontCreateForStringWithLanguage(CTFontRef currentFont, CFStringRef string, CFRange range, CFStringRef language);

CORETEXT_EXPORT CTFontDescriptorRef CTFontCopyFontDescriptor(CTFontRef font);
CORETEXT_EXPORT CFTypeRef CTFontCopyAttribute(CTFontRef font, CFStringRef attribute);
CORETEXT_EXPORT CFStringRef CTFontCopyPostScriptName(CTFontRef self);
CORETEXT_EXPORT CFStringRef CTFontCopyFamilyName(CTFontRef font);
CORETEXT_EXPORT CFStringRef CTFontCopyFullName(CTFontRef self);
CORETEXT_EXPORT CFStringRef CTFontCopyDisplayName(CTFontRef font);
CORETEXT_EXPORT CFStringRef CTFontCopyName(CTFontRef font, CFStringRef nameKey);
CORETEXT_EXPORT CFStringRef CTFontCopyLocalizedName(CTFontRef font, CFStringRef nameKey, CFStringRef *actualLanguage);

CORETEXT_EXPORT CGFloat CTFontGetSize(CTFontRef self);
CORETEXT_EXPORT CGAffineTransform CTFontGetMatrix(CTFontRef font);
CORETEXT_EXPORT CTFontSymbolicTraits CTFontGetSymbolicTraits(CTFontRef font);
CORETEXT_EXPORT CFDictionaryRef CTFontCopyTraits(CTFontRef font);
CORETEXT_EXPORT CFArrayRef CTFontCopyDefaultCascadeListForLanguages(CTFontRef font, CFArrayRef languagePrefList);
CORETEXT_EXPORT CFCharacterSetRef CTFontCopyCharacterSet(CTFontRef font);
CORETEXT_EXPORT CFStringEncoding CTFontGetStringEncoding(CTFontRef font);
CORETEXT_EXPORT CFArrayRef CTFontCopySupportedLanguages(CTFontRef font);

CORETEXT_EXPORT unsigned CTFontGetUnitsPerEm(CTFontRef font);
CORETEXT_EXPORT size_t CTFontGetGlyphCount(CTFontRef self);
CORETEXT_EXPORT bool CTFontGetGlyphsForCharacters(CTFontRef self, const unichar *characters, CGGlyph *glyphs, size_t count);
CORETEXT_EXPORT CGGlyph CTFontGetGlyphWithName(CTFontRef font, CFStringRef glyphName);
CORETEXT_EXPORT CFStringRef CTFontCopyNameForGlyph(CTFontRef font, CGGlyph glyph);
CORETEXT_EXPORT CGRect CTFontGetBoundingBox(CTFontRef self);
CORETEXT_EXPORT CGRect CTFontGetBoundingRectsForGlyphs(CTFontRef font, CTFontOrientation orientation, const CGGlyph *glyphs, CGRect *boundingRects, CFIndex count);
CORETEXT_EXPORT CGRect CTFontGetOpticalBoundsForGlyphs(CTFontRef font, const CGGlyph *glyphs, CGRect *boundingRects, CFIndex count, CFOptionFlags options);
CORETEXT_EXPORT double CTFontGetAdvancesForGlyphs(CTFontRef self, CTFontOrientation orientation, const CGGlyph *glyphs, CGSize *advances, size_t count);
CORETEXT_EXPORT void CTFontGetVerticalTranslationsForGlyphs(CTFontRef font, const CGGlyph *glyphs, CGSize *translations, CFIndex count);
CORETEXT_EXPORT CGPathRef CTFontCreatePathForGlyph(CTFontRef self, CGGlyph glyph, CGAffineTransform *xform);
CORETEXT_EXPORT CGFontRef CTFontCopyGraphicsFont(CTFontRef font, CTFontDescriptorRef *attributes);
CORETEXT_EXPORT void CTFontDrawGlyphs(CTFontRef font, const CGGlyph *glyphs, const CGPoint *positions, size_t count, CGContextRef context);

CORETEXT_EXPORT CGFloat CTFontGetUnderlinePosition(CTFontRef self);
CORETEXT_EXPORT CGFloat CTFontGetUnderlineThickness(CTFontRef self);
CORETEXT_EXPORT CGFloat CTFontGetAscent(CTFontRef self);
CORETEXT_EXPORT CGFloat CTFontGetDescent(CTFontRef self);
CORETEXT_EXPORT CGFloat CTFontGetLeading(CTFontRef self);
CORETEXT_EXPORT CGFloat CTFontGetSlantAngle(CTFontRef self);
CORETEXT_EXPORT CGFloat CTFontGetXHeight(CTFontRef self);
CORETEXT_EXPORT CGFloat CTFontGetCapHeight(CTFontRef self);

typedef uint32_t CTFontTableTag;
typedef uint32_t CTFontTableOptions;
enum {
    kCTFontTableOptionNoOptions = 0,
    kCTFontTableOptionExcludeSynthetic = (1 << 0)
};

CORETEXT_EXPORT CFDataRef CTFontCopyTable(CTFontRef font, CTFontTableTag tag, CTFontTableOptions options);
CORETEXT_EXPORT CFArrayRef CTFontCopyAvailableTables(CTFontRef font, CTFontTableOptions options);
CORETEXT_EXPORT bool CTFontHasTable(CTFontRef font, CTFontTableTag tag);

CORETEXT_EXPORT CFArrayRef CTFontCopyVariationAxes(CTFontRef font);
CORETEXT_EXPORT CFDictionaryRef CTFontCopyVariation(CTFontRef font);
CORETEXT_EXPORT CFArrayRef CTFontCopyFeatures(CTFontRef font);
CORETEXT_EXPORT CFArrayRef CTFontCopyFeatureSettings(CTFontRef font);
CORETEXT_EXPORT bool CTFontHasFeatureWithTypeAndSelector(CTFontRef font, uint32_t featureType, uint32_t featureSelector);
CORETEXT_EXPORT bool CTFontHasFeatureSettingWithTypeAndSelector(CTFontRef font, uint32_t featureType, uint32_t featureSelector);
CORETEXT_EXPORT CFIndex CTFontGetLigatureCaretPositions(CTFontRef font, CGGlyph glyph, CGFloat *positions, CFIndex maxPositions);
CORETEXT_EXPORT CFDictionaryRef CTFontCopyVariantsOfGlyph(CTFontRef font, CGGlyph glyph);

CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignTrait;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignDefault;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignSerif;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignAlternate;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignRounded;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignMonospaced;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryXS;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryS;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryM;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryL;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryXL;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryXXL;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryXXXL;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryAccessibilityM;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryAccessibilityL;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryAccessibilityXL;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryAccessibilityXXL;
CORETEXT_EXPORT const CFStringRef kCTFontContentSizeCategoryAccessibilityXXXL;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureSampleTextKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureTooltipTextKey;
CORETEXT_EXPORT const CFStringRef kCTImposedGlyphAttributeName;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorLanguageAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontDesignLanguagesAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontMarketingNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontPreferredFamilyNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontPreferredSubFamilyNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontSyntheticFamilyNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontSyntheticNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontPaletteAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontPaletteColorsAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontLangSysListAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontOpticalPointSizesAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontAllowCellularDownloadAttribute;
CORETEXT_EXPORT const CGFloat kCTFontWeightUltraLight;
CORETEXT_EXPORT const CGFloat kCTFontWeightThin;
CORETEXT_EXPORT const CGFloat kCTFontWeightLight;
CORETEXT_EXPORT const CGFloat kCTFontWeightRegular;
CORETEXT_EXPORT const CGFloat kCTFontWeightMedium;
CORETEXT_EXPORT const CGFloat kCTFontWeightSemibold;
CORETEXT_EXPORT const CGFloat kCTFontWeightBold;
CORETEXT_EXPORT const CGFloat kCTFontWeightHeavy;
CORETEXT_EXPORT const CGFloat kCTFontWeightBlack;
CORETEXT_EXPORT const CGFloat kCTFontWidthUltraCompressed;
CORETEXT_EXPORT const CGFloat kCTFontWidthExtraCompressed;
CORETEXT_EXPORT const CGFloat kCTFontWidthCompressed;
CORETEXT_EXPORT const CGFloat kCTFontWidthCondensed;
CORETEXT_EXPORT const CGFloat kCTFontWidthSemiCondensed;
CORETEXT_EXPORT const CGFloat kCTFontWidthStandard;
CORETEXT_EXPORT const CGFloat kCTFontWidthSemiExpanded;
CORETEXT_EXPORT const CGFloat kCTFontWidthExpanded;
CORETEXT_EXPORT const CGFloat kCTFontWidthExtraExpanded;
CORETEXT_EXPORT const CGFloat kCTFontWidthUltraExpanded;
