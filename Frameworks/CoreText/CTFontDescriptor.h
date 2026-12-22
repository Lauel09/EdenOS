/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CoreTextExport.h>
#import <CoreText/CTFontTraits.h>
#import <CoreGraphics/CoreGraphics.h>
#import <CoreFoundation/CFDictionary.h>
#import <CoreFoundation/CFArray.h>
#import <CoreFoundation/CFSet.h>
#import <CoreFoundation/CFNumber.h>
#import <CoreFoundation/CFURL.h>
#include <stdbool.h>

typedef const struct __CTFontDescriptor *CTFontDescriptorRef;

CORETEXT_EXPORT const CFStringRef kCTFontURLAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontNameAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontDisplayNameAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontFamilyNameAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontStyleNameAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontTraitsAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontVariationAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontVariationAxesAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontSizeAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontMatrixAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontCascadeListAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontCharacterSetAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontLanguagesAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontBaselineAdjustAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontMacintoshEncodingsAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontFeaturesAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontFeatureSettingsAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontFixedAdvanceAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontOrientationAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontFormatAttribute;

typedef uint32_t CTFontFormat;
enum {
    kCTFontFormatUnrecognized = 0,
    kCTFontFormatOpenTypePostScript = 1,
    kCTFontFormatOpenTypeTrueType = 2,
    kCTFontFormatTrueType = 3,
    kCTFontFormatPostScript = 4,
    kCTFontFormatBitmap = 5
};
CORETEXT_EXPORT const CFStringRef kCTFontRegistrationScopeAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontPriorityAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontEnabledAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontDownloadableAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontDownloadedAttribute;
CORETEXT_EXPORT const CFStringRef kCTFontOpticalSizeAttribute;

CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingSourceDescriptor;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingDescriptors;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingResult;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingPercentage;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingCurrentAssetSize;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingTotalDownloadedSize;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingTotalAssetSize;
CORETEXT_EXPORT const CFStringRef kCTFontDescriptorMatchingError;

typedef CFIndex CTFontDescriptorMatchingState;
enum {
    kCTFontDescriptorMatchingDidBegin = 0,
    kCTFontDescriptorMatchingDidFinish = 1,
    kCTFontDescriptorMatchingWillBeginQuerying = 2,
    kCTFontDescriptorMatchingStalled = 3,
    kCTFontDescriptorMatchingWillBeginDownloading = 4,
    kCTFontDescriptorMatchingDownloading = 5,
    kCTFontDescriptorMatchingDidFinishDownloading = 6,
    kCTFontDescriptorMatchingDidMatch = 7,
    kCTFontDescriptorMatchingDidFailWithError = 8
};
typedef void (^CTFontDescriptorProgressHandler)(CTFontDescriptorMatchingState state, CFDictionaryRef progressDictionary);

CORETEXT_EXPORT CFTypeID CTFontDescriptorGetTypeID(void);
CORETEXT_EXPORT CTFontDescriptorRef CTFontDescriptorCreateWithNameAndSize(CFStringRef name, CGFloat size);
CORETEXT_EXPORT CTFontDescriptorRef CTFontDescriptorCreateWithAttributes(CFDictionaryRef attributes);
CORETEXT_EXPORT CTFontDescriptorRef CTFontDescriptorCreateCopyWithAttributes(CTFontDescriptorRef original, CFDictionaryRef attributes);
CORETEXT_EXPORT CTFontDescriptorRef CTFontDescriptorCreateCopyWithFamily(CTFontDescriptorRef original, CFStringRef family);
CORETEXT_EXPORT CTFontDescriptorRef CTFontDescriptorCreateCopyWithSymbolicTraits(CTFontDescriptorRef original, CTFontSymbolicTraits symTraitValue, CTFontSymbolicTraits symTraitMask);
CORETEXT_EXPORT CTFontDescriptorRef CTFontDescriptorCreateCopyWithVariation(CTFontDescriptorRef original, CFNumberRef variationIdentifier, CGFloat variationValue);
CORETEXT_EXPORT CTFontDescriptorRef CTFontDescriptorCreateCopyWithFeature(CTFontDescriptorRef original, CFNumberRef featureTypeIdentifier, CFNumberRef featureSelectorIdentifier);
CORETEXT_EXPORT CFArrayRef CTFontDescriptorCreateMatchingFontDescriptors(CTFontDescriptorRef descriptor, CFSetRef mandatoryAttributes);
CORETEXT_EXPORT CTFontDescriptorRef CTFontDescriptorCreateMatchingFontDescriptor(CTFontDescriptorRef descriptor, CFSetRef mandatoryAttributes);
CORETEXT_EXPORT bool CTFontDescriptorMatchFontDescriptorsWithProgressHandler(CFArrayRef descriptors, CFSetRef mandatoryAttributes, CTFontDescriptorProgressHandler progressBlock);
CORETEXT_EXPORT CFDictionaryRef CTFontDescriptorCopyAttributes(CTFontDescriptorRef descriptor);
CORETEXT_EXPORT CFTypeRef CTFontDescriptorCopyAttribute(CTFontDescriptorRef descriptor, CFStringRef attribute);
CORETEXT_EXPORT CFTypeRef CTFontDescriptorCopyLocalizedAttribute(CTFontDescriptorRef descriptor, CFStringRef attribute, CFStringRef *language);
CORETEXT_EXPORT CTFontSymbolicTraits CTFontDescriptorGetSymbolicTraits(CTFontDescriptorRef descriptor);
CORETEXT_EXPORT bool CTFontDescriptorIsSystemUIFont(CTFontDescriptorRef descriptor);
