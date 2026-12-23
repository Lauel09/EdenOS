/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * Differential parity test for MediaAccessibility.framework (APP-VSCODIUM-MEDIAACCESSIBILITY-1).
 * Strictly macOS-clean; compiles and runs identically on host macOS and EdenOS.
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <MediaAccessibility/MediaAccessibility.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, bool ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static bool cfstr_equals_cstr(CFStringRef s, const char *expected) {
    char buf[512];
    if (s == NULL || expected == NULL) {
        return false;
    }
    if (!CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8)) {
        return false;
    }
    return strcmp(buf, expected) == 0;
}

static bool near_f(CGFloat a, double b) {
    return fabs((double)a - b) < 1e-4;
}

static bool color_matches_rgba(CGColorRef c, double r, double g, double b, double a) {
    if (c == NULL) {
        return false;
    }
    if (CGColorGetNumberOfComponents(c) != 4) {
        return false;
    }
    const CGFloat *comps = CGColorGetComponents(c);
    if (comps == NULL) {
        return false;
    }
    return near_f(comps[0], r) && near_f(comps[1], g) && near_f(comps[2], b) && near_f(comps[3], a);
}

int main(void) {
    /* 1. Exported CFStringRef constants */
    check("const_settings_changed_notification",
          cfstr_equals_cstr(kMACaptionAppearanceSettingsChangedNotification,
                            "com.apple.mediaaccessibility.captionAppearanceSettingsChanged"));
    check("const_media_char_music_and_sound",
          cfstr_equals_cstr(MAMediaCharacteristicDescribesMusicAndSoundForAccessibility,
                            "public.accessibility.describes-music-and-sound"));
    check("const_media_char_spoken_dialog",
          cfstr_equals_cstr(MAMediaCharacteristicTranscribesSpokenDialogForAccessibility,
                            "public.accessibility.transcribes-spoken-dialog"));

    /* 2. DisplayType (Default immutability + User roundtrip with restore) */
    MACaptionAppearanceDisplayType def_dt =
        MACaptionAppearanceGetDisplayType(kMACaptionAppearanceDomainDefault);
    check("default_display_type_automatic", def_dt == kMACaptionAppearanceDisplayTypeAutomatic);

    MACaptionAppearanceSetDisplayType(kMACaptionAppearanceDomainDefault,
                                      kMACaptionAppearanceDisplayTypeAlwaysOn);
    check("default_display_type_immutable",
          MACaptionAppearanceGetDisplayType(kMACaptionAppearanceDomainDefault) ==
              kMACaptionAppearanceDisplayTypeAutomatic);

    MACaptionAppearanceDisplayType orig_user_dt =
        MACaptionAppearanceGetDisplayType(kMACaptionAppearanceDomainUser);
    check("user_display_type_valid", orig_user_dt == kMACaptionAppearanceDisplayTypeForcedOnly ||
                                         orig_user_dt == kMACaptionAppearanceDisplayTypeAutomatic ||
                                         orig_user_dt == kMACaptionAppearanceDisplayTypeAlwaysOn);

    /* Calling SetDisplayType on User domain must not crash and must leave a valid enum. */
    MACaptionAppearanceSetDisplayType(kMACaptionAppearanceDomainUser, orig_user_dt);
    MACaptionAppearanceDisplayType after_user_dt =
        MACaptionAppearanceGetDisplayType(kMACaptionAppearanceDomainUser);
    check("user_display_type_after_set_valid",
          after_user_dt == kMACaptionAppearanceDisplayTypeForcedOnly ||
              after_user_dt == kMACaptionAppearanceDisplayTypeAutomatic ||
              after_user_dt == kMACaptionAppearanceDisplayTypeAlwaysOn);

    /* 3. Selected languages & preferred media characteristics */
    CFArrayRef def_langs =
        MACaptionAppearanceCopySelectedLanguages(kMACaptionAppearanceDomainDefault);
    check("default_selected_languages_nonnull",
          def_langs != NULL && CFArrayGetCount(def_langs) >= 1);
    if (def_langs != NULL) {
        CFRelease(def_langs);
    }

    CFArrayRef user_langs =
        MACaptionAppearanceCopySelectedLanguages(kMACaptionAppearanceDomainUser);
    check("user_selected_languages_nonnull", user_langs != NULL);
    if (user_langs != NULL) {
        CFRelease(user_langs);
    }

    check("add_selected_language_default",
          MACaptionAppearanceAddSelectedLanguage(kMACaptionAppearanceDomainDefault, CFSTR("en")));

    CFArrayRef def_chars = MACaptionAppearanceCopyPreferredCaptioningMediaCharacteristics(
        kMACaptionAppearanceDomainDefault);
    check("default_preferred_media_chars_nonnull", def_chars != NULL);
    if (def_chars != NULL) {
        CFRelease(def_chars);
    }

    CFArrayRef user_chars = MACaptionAppearanceCopyPreferredCaptioningMediaCharacteristics(
        kMACaptionAppearanceDomainUser);
    check("user_preferred_media_chars_nonnull", user_chars != NULL);
    if (user_chars != NULL) {
        CFRelease(user_chars);
    }

    /* 4. Relative character size & text edge style */
    MACaptionAppearanceBehavior beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    CGFloat rel_size =
        MACaptionAppearanceGetRelativeCharacterSize(kMACaptionAppearanceDomainDefault, &beh);
    check("default_rel_char_size",
          near_f(rel_size, 1.0) && beh == kMACaptionAppearanceBehaviorUseValue);
    check("null_behavior_rel_char_size", near_f(MACaptionAppearanceGetRelativeCharacterSize(
                                                    kMACaptionAppearanceDomainDefault, NULL),
                                                1.0));

    beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    MACaptionAppearanceTextEdgeStyle edge =
        MACaptionAppearanceGetTextEdgeStyle(kMACaptionAppearanceDomainDefault, &beh);
    check("default_text_edge_style", edge == kMACaptionAppearanceTextEdgeStyleNone &&
                                         beh == kMACaptionAppearanceBehaviorUseValue);

    /* 5. Foreground, background, and window colors */
    beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    CGColorRef fg = MACaptionAppearanceCopyForegroundColor(kMACaptionAppearanceDomainDefault, &beh);
    check("default_fg_color", color_matches_rgba(fg, 1.0, 1.0, 1.0, 1.0) &&
                                  beh == kMACaptionAppearanceBehaviorUseValue);
    if (fg != NULL) {
        CGColorRelease(fg);
    }

    beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    CGColorRef bg = MACaptionAppearanceCopyBackgroundColor(kMACaptionAppearanceDomainDefault, &beh);
    check("default_bg_color", color_matches_rgba(bg, 0.0, 0.0, 0.0, 1.0) &&
                                  beh == kMACaptionAppearanceBehaviorUseValue);
    if (bg != NULL) {
        CGColorRelease(bg);
    }

    beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    CGColorRef win = MACaptionAppearanceCopyWindowColor(kMACaptionAppearanceDomainDefault, &beh);
    check("default_window_color", color_matches_rgba(win, 0.0, 0.0, 0.0, 1.0) &&
                                      beh == kMACaptionAppearanceBehaviorUseValue);
    if (win != NULL) {
        CGColorRelease(win);
    }

    /* 6. Opacities and window corner radius */
    beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    CGFloat fg_op =
        MACaptionAppearanceGetForegroundOpacity(kMACaptionAppearanceDomainDefault, &beh);
    check("default_fg_opacity", near_f(fg_op, 1.0) && beh == kMACaptionAppearanceBehaviorUseValue);

    beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    CGFloat bg_op =
        MACaptionAppearanceGetBackgroundOpacity(kMACaptionAppearanceDomainDefault, &beh);
    check("default_bg_opacity", near_f(bg_op, 0.0) && beh == kMACaptionAppearanceBehaviorUseValue);

    beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    CGFloat win_op = MACaptionAppearanceGetWindowOpacity(kMACaptionAppearanceDomainDefault, &beh);
    check("default_window_opacity",
          near_f(win_op, 0.5) && beh == kMACaptionAppearanceBehaviorUseValue);

    beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
    CGFloat radius =
        MACaptionAppearanceGetWindowRoundedCornerRadius(kMACaptionAppearanceDomainDefault, &beh);
    check("default_window_corner_radius",
          near_f(radius, 8.0) && beh == kMACaptionAppearanceBehaviorUseValue);

    /* 7. Font descriptors for all 8 font styles */
    bool all_fonts_ok = true;
    for (CFIndex s = kMACaptionAppearanceFontStyleDefault;
         s <= kMACaptionAppearanceFontStyleSmallCapital; s++) {
        beh = kMACaptionAppearanceBehaviorUseContentIfAvailable;
        CTFontDescriptorRef fd = MACaptionAppearanceCopyFontDescriptorForStyle(
            kMACaptionAppearanceDomainDefault, &beh, (MACaptionAppearanceFontStyle)s);
        if (fd == NULL || beh != kMACaptionAppearanceBehaviorUseValue) {
            all_fonts_ok = false;
        }
        if (fd != NULL) {
            CFRelease(fd);
        }
    }
    check("default_font_descriptors_all_styles", all_fonts_ok);

    /* 8. DidDisplayCaptions no-op safety */
    CFArrayRef empty_captions = CFArrayCreate(kCFAllocatorDefault, NULL, 0, &kCFTypeArrayCallBacks);
    if (empty_captions != NULL) {
        MACaptionAppearanceDidDisplayCaptions(empty_captions);
        CFRelease(empty_captions);
    }
    check("did_display_captions_safe", empty_captions != NULL);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("HB-APP-VSCODIUM-MEDIAACCESSIBILITY-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
