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
    kCTFontUIFontUser = 0,
    kCTFontUIFontUserFixedPitch = 1,
    kCTFontUIFontSystem = 2,
    kCTFontUIFontEmphasizedSystem = 3,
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
CORETEXT_EXPORT CGPathRef CTFontCreatePathForGlyph(CTFontRef self, CGGlyph glyph, const CGAffineTransform *xform);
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
CORETEXT_EXPORT const CFStringRef kCTFontAssetFontInfoKey;
CORETEXT_EXPORT const CFStringRef kCTFontAssetType;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilyCursive;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilyEmoji;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilyFangSong;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilyFantasy;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilyMonospace;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilyMonospaceUI;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilyRoundedUI;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilySansSerif;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilySerif;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilySerifUI;
CORETEXT_EXPORT const CFStringRef kCTFontCSSFamilySystemUI;
CORETEXT_EXPORT const CFStringRef kCTFontCSSWeightAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontCSSWidthAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontCacheGlyphImagesAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontCodableVariationAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontCompatibleFullNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontComponentListAttribute;
CORETEXT_EXPORT const CGFloat kCTFontDefaultWeights[];
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingCancelDownloadHandler;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingEstimatedSecondsRemaining;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingLocalizedDescription;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingLocalizedFamilyName;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingProcessedAssetCount;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingTotalAssetCount;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleBlack;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleBlackItalic;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleBold;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleBoldItalic;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleEmphasized;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleEmphasizedOblique;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleHeavy;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleHeavyItalic;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleLight;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleLightItalic;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleMedium;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleMediumItalic;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleOblique;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleRegular;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleSemibold;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleSemiboldItalic;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleThin;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleThinAlways;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleThinItalic;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleUltraLight;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleUltraLightAlways;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorTextStyleUltraLightItalic;
CORETEXT_EXPORT const CFStringRef kCTFontDownloadableStubAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontEmojiMLUpscalingTimeoutAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontFallbackOptionAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureSampleTextNameIDKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureSelectorNameIDKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureTooltipTextNameIDKey;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureTypeNameIDKey;
CORETEXT_EXPORT const CFStringRef kCTFontGradeTrait;
CORETEXT_EXPORT const CFStringRef kCTFontIgnoreLegibilityWeightAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontIgnoreScriptAnalysisAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontLanguageAwareLineHeightRatioAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontLegibilityWeightAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontLineSpacingOverrideAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontPostScriptNameAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontQuickdrawEncodingKey;
CORETEXT_EXPORT const CFStringRef kCTFontQuickdrawFamilyIdentifierKey;
CORETEXT_EXPORT const CFStringRef kCTFontQuickdrawFamilyNameKey;
CORETEXT_EXPORT const CFStringRef kCTFontQuickdrawStyleKey;
CORETEXT_EXPORT const CFStringRef kCTFontReferenceURLAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontRegistrationUserInfoAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontSearchDomainAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontShapingGlyphsAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontSizeCategoryAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternate;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateBlack;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateBlackItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateBold;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateBoldItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateDemi;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateDemiItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateHeavy;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateHeavyItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateLight;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateLightItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateMedium;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateMediumItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateThin;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateThinItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateUltraLight;
CORETEXT_EXPORT const CFStringRef kCTFontSystemAlternateUltraLightItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensed;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensedBlack;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensedBold;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensedDemi;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensedHeavy;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensedLight;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensedMedium;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensedThin;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCondensedUltraLight;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCore;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreBlack;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreBlackItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreBold;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreBoldItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensed;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensedBlack;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensedBold;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensedDemi;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensedHeavy;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensedLight;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensedMedium;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensedThin;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreCondensedUltraLight;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreDemi;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreDemiItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreHeavy;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreHeavyItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreLight;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreLightItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreMedium;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreMediumItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreThin;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreThinItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreUltraLight;
CORETEXT_EXPORT const CFStringRef kCTFontSystemCoreUltraLightItalic;
CORETEXT_EXPORT const CFStringRef kCTFontSystemPreferredSizeBold;
CORETEXT_EXPORT const CFStringRef kCTFontSystemPreferredSizeRegular;
CORETEXT_EXPORT const CFStringRef kCTFontTargetEnvironmentAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontTextStylePlatformAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontTextStyleTraitsAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontTrackAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignCompact;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignCompactRounded;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignCompactSoft;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignCore;
CORETEXT_EXPORT const CFStringRef kCTFontUIFontDesignSoft;
CORETEXT_EXPORT const CFStringRef kCTFontUnscaledTrackingAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontUserInstalledAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontValidationActivationInfo;
CORETEXT_EXPORT const CFStringRef kCTFontValidationFontMD5;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionActivationInfoKeep;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionDynamicActivationInfo;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionDynamicGlyphTests;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionFontSummaryOnly;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionGenerateFontChecksum;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionIgnoreDumpFiles;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionIgnoreErrors;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionRulesList;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionRunDynamic;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOptionSkipDuplicateFontCheck;
CORETEXT_EXPORT const CFStringRef kCTFontValidationOverallResult;
CORETEXT_EXPORT const CFStringRef kCTFontValidationPostScriptName;
CORETEXT_EXPORT const CFStringRef kCTFontValidationResults;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleAuthor;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleComponents;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleCoverage;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleDescription;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleFormat;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleName;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRulePriority;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleResult;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleSeverity;
CORETEXT_EXPORT const CFStringRef kCTFontValidationRuleVersion;
CORETEXT_EXPORT const CFStringRef kCTFontValidationTestsFailed;
CORETEXT_EXPORT const CFStringRef kCTFontValidationTestsPassed;
CORETEXT_EXPORT const CFStringRef kCTFontValidationTestsRun;
CORETEXT_EXPORT const CFStringRef kCTFontValidationTestsWarned;
CORETEXT_EXPORT const CGFloat kCTFontWidthExtraCondensed;
CORETEXT_EXPORT const CFStringRef kCTFontWildcardNameMatchAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontWildcardNameMatchKeyName;
CORETEXT_EXPORT const CFStringRef kCTFontWildcardNameMatchKeyString;
CORETEXT_EXPORT const CFStringRef kCTFontWildcardNameMatchKeyType;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleBody;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleCallout;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleCaption1;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleCaption2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleCaption3;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleEmphasizedBody;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleEmphasizedExtraLargeTitle;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleEmphasizedExtraLargeTitle2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleExtraLargeTitle;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleExtraLargeTitle2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleFootnote;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleFootnote1;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleFootnote2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleHeadline;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleHeadline1;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleHeadline2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleHeadline3;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleItalicBody;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSection1;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSection2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSection3;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleShortBody;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleShortCaption1;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleShortFootnote;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleShortHeadline;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleShortSubhead;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSubhead;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSubhead1;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSubhead2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSubtitle1;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSubtitle2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleSubtitle3;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleTallBody;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleTitle0;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleTitle1;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleTitle2;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleTitle3;
CORETEXT_EXPORT const CFStringRef kCTUIFontTextStyleTitle4;

CORETEXT_EXPORT CFStringRef CTFontCopyStringForGlyph(CTFontRef font, CGGlyph glyph);
CORETEXT_EXPORT CGFloat CTFontGetMaximumAdvance(CTFontRef font);
CORETEXT_EXPORT CFStringRef CTFontGetTextStyle(CTFontRef font);
