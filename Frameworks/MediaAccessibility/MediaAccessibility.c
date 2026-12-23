/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Clean-room MediaAccessibility.framework implementation for EdenOS.
 */

#include "Headers/MACaptionAppearance.h"

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>

extern CGColorRef CGColorCreateGenericRGB(CGFloat r, CGFloat g, CGFloat b, CGFloat a);
extern CTFontDescriptorRef CTFontDescriptorCreateWithNameAndSize(CFStringRef name, CGFloat size);

const CFStringRef kMACaptionAppearanceSettingsChangedNotification =
    CFSTR("com.apple.mediaaccessibility.captionAppearanceSettingsChanged");

CFStringRef const MAMediaCharacteristicDescribesMusicAndSoundForAccessibility =
    CFSTR("public.accessibility.describes-music-and-sound");

CFStringRef const MAMediaCharacteristicTranscribesSpokenDialogForAccessibility =
    CFSTR("public.accessibility.transcribes-spoken-dialog");

static pthread_mutex_t g_ma_lock = PTHREAD_MUTEX_INITIALIZER;
static MACaptionAppearanceDisplayType g_user_display_type =
    kMACaptionAppearanceDisplayTypeAutomatic;
static CFMutableArrayRef g_user_languages = NULL;

static void ma_post_settings_changed(void) {
    CFNotificationCenterRef center = CFNotificationCenterGetLocalCenter();
    if (center != NULL) {
        CFNotificationCenterPostNotification(
            center, kMACaptionAppearanceSettingsChangedNotification, NULL, NULL, true);
    }
}

static void ma_set_behavior(MACaptionAppearanceBehavior *behavior,
                            MACaptionAppearanceDomain domain,
                            MACaptionAppearanceBehavior user_behavior) {
    if (behavior == NULL) {
        return;
    }
    if (domain == kMACaptionAppearanceDomainDefault) {
        *behavior = kMACaptionAppearanceBehaviorUseValue;
    } else {
        *behavior = user_behavior;
    }
}

void MACaptionAppearanceDidDisplayCaptions(CFArrayRef strings) {
    (void)strings;
}

bool MACaptionAppearanceAddSelectedLanguage(MACaptionAppearanceDomain domain,
                                            CFStringRef language) {
    if (language == NULL) {
        return false;
    }
    if (domain == kMACaptionAppearanceDomainDefault) {
        return true;
    }
    if (CFStringGetLength(language) == 0) {
        return true;
    }

    pthread_mutex_lock(&g_ma_lock);
    if (g_user_languages == NULL) {
        g_user_languages = CFArrayCreateMutable(
            kCFAllocatorDefault, 0, &kCFTypeArrayCallBacks);
        if (g_user_languages == NULL) {
            pthread_mutex_unlock(&g_ma_lock);
            return false;
        }
    }

    CFIndex count = CFArrayGetCount(g_user_languages);
    for (CFIndex i = 0; i < count; i++) {
        CFStringRef existing =
            (CFStringRef)CFArrayGetValueAtIndex(g_user_languages, i);
        if (existing != NULL && CFEqual(existing, language)) {
            CFArrayRemoveValueAtIndex(g_user_languages, i);
            break;
        }
    }
    CFArrayInsertValueAtIndex(g_user_languages, 0, language);
    pthread_mutex_unlock(&g_ma_lock);

    ma_post_settings_changed();
    return true;
}

CFArrayRef MACaptionAppearanceCopySelectedLanguages(MACaptionAppearanceDomain domain) {
    if (domain == kMACaptionAppearanceDomainDefault) {
        const void *default_langs[1] = { CFSTR("en") };
        return CFArrayCreate(
            kCFAllocatorDefault, default_langs, 1, &kCFTypeArrayCallBacks);
    }

    pthread_mutex_lock(&g_ma_lock);
    CFArrayRef result = NULL;
    if (g_user_languages != NULL && CFArrayGetCount(g_user_languages) > 0) {
        result = CFArrayCreateCopy(kCFAllocatorDefault, g_user_languages);
    } else {
        const void *default_langs[1] = { CFSTR("en") };
        result = CFArrayCreate(
            kCFAllocatorDefault, default_langs, 1, &kCFTypeArrayCallBacks);
    }
    pthread_mutex_unlock(&g_ma_lock);
    return result;
}

MACaptionAppearanceDisplayType MACaptionAppearanceGetDisplayType(
    MACaptionAppearanceDomain domain) {
    if (domain == kMACaptionAppearanceDomainDefault) {
        return kMACaptionAppearanceDisplayTypeAutomatic;
    }

    pthread_mutex_lock(&g_ma_lock);
    MACaptionAppearanceDisplayType value = g_user_display_type;
    pthread_mutex_unlock(&g_ma_lock);
    return value;
}

void MACaptionAppearanceSetDisplayType(MACaptionAppearanceDomain domain,
                                       MACaptionAppearanceDisplayType displayType) {
    if (domain == kMACaptionAppearanceDomainDefault) {
        return;
    }
    if (displayType != kMACaptionAppearanceDisplayTypeForcedOnly &&
        displayType != kMACaptionAppearanceDisplayTypeAutomatic &&
        displayType != kMACaptionAppearanceDisplayTypeAlwaysOn) {
        return;
    }

    bool changed = false;
    pthread_mutex_lock(&g_ma_lock);
    if (g_user_display_type != displayType) {
        g_user_display_type = displayType;
        changed = true;
    }
    pthread_mutex_unlock(&g_ma_lock);

    if (changed) {
        ma_post_settings_changed();
    }
}

CFArrayRef MACaptionAppearanceCopyPreferredCaptioningMediaCharacteristics(
    MACaptionAppearanceDomain domain) {
    (void)domain;
    return CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
}

bool MACaptionAppearanceIsCustomized(MACaptionAppearanceDomain domain) {
    (void)domain;
    return false;
}

CGColorRef MACaptionAppearanceCopyForegroundColor(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseContentIfAvailable);
    return CGColorCreateGenericRGB(1.0, 1.0, 1.0, 1.0);
}

CGColorRef MACaptionAppearanceCopyBackgroundColor(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseValue);
    return CGColorCreateGenericRGB(0.0, 0.0, 0.0, 1.0);
}

CGColorRef MACaptionAppearanceCopyWindowColor(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseContentIfAvailable);
    return CGColorCreateGenericRGB(0.0, 0.0, 0.0, 1.0);
}

CGFloat MACaptionAppearanceGetForegroundOpacity(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseContentIfAvailable);
    return (CGFloat)1.0;
}

CGFloat MACaptionAppearanceGetBackgroundOpacity(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseValue);
    return (CGFloat)0.0;
}

CGFloat MACaptionAppearanceGetWindowOpacity(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseValue);
    return (CGFloat)0.5;
}

CGFloat MACaptionAppearanceGetWindowRoundedCornerRadius(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseValue);
    return (CGFloat)8.0;
}

CTFontDescriptorRef MACaptionAppearanceCopyFontDescriptorForStyle(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior,
    MACaptionAppearanceFontStyle fontStyle) {
    CFStringRef font_name = CFSTR("Helvetica");
    switch (fontStyle) {
    case kMACaptionAppearanceFontStyleMonospacedWithSerif:
        font_name = CFSTR("Courier");
        break;
    case kMACaptionAppearanceFontStyleProportionalWithSerif:
        font_name = CFSTR("Times");
        break;
    case kMACaptionAppearanceFontStyleMonospacedWithoutSerif:
        font_name = CFSTR("Menlo");
        break;
    case kMACaptionAppearanceFontStyleProportionalWithoutSerif:
        font_name = CFSTR("Helvetica");
        break;
    case kMACaptionAppearanceFontStyleCasual:
        font_name = CFSTR("Marker Felt");
        break;
    case kMACaptionAppearanceFontStyleCursive:
        font_name = CFSTR("Snell Roundhand");
        break;
    case kMACaptionAppearanceFontStyleSmallCapital:
        font_name = CFSTR("Copperplate");
        break;
    case kMACaptionAppearanceFontStyleDefault:
    default:
        font_name = CFSTR("Helvetica");
        break;
    }

    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseContentIfAvailable);
    return CTFontDescriptorCreateWithNameAndSize(font_name, (CGFloat)0.0);
}

CGFloat MACaptionAppearanceGetRelativeCharacterSize(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseContentIfAvailable);
    return (CGFloat)1.0;
}

MACaptionAppearanceTextEdgeStyle MACaptionAppearanceGetTextEdgeStyle(
    MACaptionAppearanceDomain domain,
    MACaptionAppearanceBehavior *behavior) {
    ma_set_behavior(behavior, domain, kMACaptionAppearanceBehaviorUseContentIfAvailable);
    return kMACaptionAppearanceTextEdgeStyleNone;
}
