/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * MediaAccessibility caption appearance public C API for EdenOS.
 */

#ifndef MediaAccessibility_MACaptionAppearance_h
#define MediaAccessibility_MACaptionAppearance_h

#include "MADefinitions.h"
#include <CoreFoundation/CoreFoundation.h>
#include <stdbool.h>

#ifdef __OBJC__
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#else
#ifndef CGFLOAT_DEFINED
#if defined(__LP64__) && __LP64__
typedef double CGFloat;
#else
typedef float CGFloat;
#endif
#define CGFLOAT_DEFINED 1
#endif
typedef struct O2Color *CGColorRef;
typedef const struct __CTFontDescriptor *CTFontDescriptorRef;
#endif

MA_EXTERN_C_BEGIN

MA_EXPORT const CFStringRef kMACaptionAppearanceSettingsChangedNotification;

typedef CF_ENUM(CFIndex, MACaptionAppearanceDomain) {
    kMACaptionAppearanceDomainDefault = 0,
    kMACaptionAppearanceDomainUser = 1,
};

typedef CF_ENUM(CFIndex, MACaptionAppearanceDisplayType) {
    kMACaptionAppearanceDisplayTypeForcedOnly = 0,
    kMACaptionAppearanceDisplayTypeAutomatic = 1,
    kMACaptionAppearanceDisplayTypeAlwaysOn = 2,
};

typedef CF_ENUM(CFIndex, MACaptionAppearanceBehavior) {
    kMACaptionAppearanceBehaviorUseValue = 0,
    kMACaptionAppearanceBehaviorUseContentIfAvailable = 1,
};

typedef CF_ENUM(CFIndex, MACaptionAppearanceFontStyle) {
    kMACaptionAppearanceFontStyleDefault = 0,
    kMACaptionAppearanceFontStyleMonospacedWithSerif = 1,
    kMACaptionAppearanceFontStyleProportionalWithSerif = 2,
    kMACaptionAppearanceFontStyleMonospacedWithoutSerif = 3,
    kMACaptionAppearanceFontStyleProportionalWithoutSerif = 4,
    kMACaptionAppearanceFontStyleCasual = 5,
    kMACaptionAppearanceFontStyleCursive = 6,
    kMACaptionAppearanceFontStyleSmallCapital = 7,
};

typedef CF_ENUM(CFIndex, MACaptionAppearanceTextEdgeStyle) {
    kMACaptionAppearanceTextEdgeStyleUndefined = 0,
    kMACaptionAppearanceTextEdgeStyleNone = 1,
    kMACaptionAppearanceTextEdgeStyleRaised = 2,
    kMACaptionAppearanceTextEdgeStyleDepressed = 3,
    kMACaptionAppearanceTextEdgeStyleUniform = 4,
    kMACaptionAppearanceTextEdgeStyleDropShadow = 5,
};

MA_EXPORT CFStringRef const MAMediaCharacteristicDescribesMusicAndSoundForAccessibility;
MA_EXPORT CFStringRef const MAMediaCharacteristicTranscribesSpokenDialogForAccessibility;

MA_EXPORT void MACaptionAppearanceDidDisplayCaptions(CFArrayRef strings);

MA_EXPORT bool MACaptionAppearanceAddSelectedLanguage(MACaptionAppearanceDomain domain,
                                                      CFStringRef language);
MA_EXPORT CFArrayRef MACaptionAppearanceCopySelectedLanguages(MACaptionAppearanceDomain domain);

MA_EXPORT MACaptionAppearanceDisplayType MACaptionAppearanceGetDisplayType(MACaptionAppearanceDomain domain);
MA_EXPORT void MACaptionAppearanceSetDisplayType(MACaptionAppearanceDomain domain,
                                                 MACaptionAppearanceDisplayType displayType);

MA_EXPORT CFArrayRef MACaptionAppearanceCopyPreferredCaptioningMediaCharacteristics(
    MACaptionAppearanceDomain domain);

MA_EXPORT bool MACaptionAppearanceIsCustomized(MACaptionAppearanceDomain domain);

MA_EXPORT CGColorRef MACaptionAppearanceCopyForegroundColor(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);
MA_EXPORT CGColorRef MACaptionAppearanceCopyBackgroundColor(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);
MA_EXPORT CGColorRef MACaptionAppearanceCopyWindowColor(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);

MA_EXPORT CGFloat MACaptionAppearanceGetForegroundOpacity(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);
MA_EXPORT CGFloat MACaptionAppearanceGetBackgroundOpacity(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);
MA_EXPORT CGFloat MACaptionAppearanceGetWindowOpacity(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);

MA_EXPORT CGFloat MACaptionAppearanceGetWindowRoundedCornerRadius(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);

MA_EXPORT CTFontDescriptorRef MACaptionAppearanceCopyFontDescriptorForStyle(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior,
    MACaptionAppearanceFontStyle fontStyle);

MA_EXPORT CGFloat MACaptionAppearanceGetRelativeCharacterSize(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);

MA_EXPORT MACaptionAppearanceTextEdgeStyle MACaptionAppearanceGetTextEdgeStyle(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior);

MA_EXTERN_C_END

#endif /* MediaAccessibility_MACaptionAppearance_h */
