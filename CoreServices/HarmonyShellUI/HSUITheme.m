/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "HSUITheme.h"

#include <CoreFoundation/CoreFoundation.h>
#include <eden/HarmonyMetrics.h>
#include <math.h>
#include <notify.h>
#include <os/lock.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if !defined(HSUI_HOST_TEST)
#include <SkyLight/SkyLight.h>
#endif

static inline double hsui_clamp01(double v) {
    if (!isfinite(v) || v < 0.0) {
        return 0.0;
    }
    if (v > 1.0) {
        return 1.0;
    }
    return v;
}

static inline uint8_t hsui_quantize8(double v) {
    double c = hsui_clamp01(v);
    long q = llround(c * 255.0);
    if (q < 0) {
        return 0;
    }
    if (q > 255) {
        return 255;
    }
    return (uint8_t)q;
}

static inline HSUIColor hsui_make_color(double r, double g, double b, double a) {
    HSUIColor c;
    c.r = hsui_clamp01(r);
    c.g = hsui_clamp01(g);
    c.b = hsui_clamp01(b);
    c.a = hsui_clamp01(a);
    c.r8 = hsui_quantize8(c.r);
    c.g8 = hsui_quantize8(c.g);
    c.b8 = hsui_quantize8(c.b);
    c.a8 = hsui_quantize8(c.a);
    return c;
}

HSUIColor HSUIColorWithAlpha(HSUIColor c, double alpha) {
    return hsui_make_color(c.r, c.g, c.b, alpha);
}

static double hsui_srgb_channel_linear(double c) {
    double x = hsui_clamp01(c);
    if (x <= 0.04045) {
        return x / 12.92;
    }
    return pow((x + 0.055) / 1.055, 2.4);
}

static double hsui_relative_luminance(HSUIColor c) {
    return 0.2126 * hsui_srgb_channel_linear(c.r) + 0.7152 * hsui_srgb_channel_linear(c.g) +
           0.0722 * hsui_srgb_channel_linear(c.b);
}

static double hsui_contrast_ratio(HSUIColor a, HSUIColor b) {
    double la = hsui_relative_luminance(a);
    double lb = hsui_relative_luminance(b);
    double hi = la > lb ? la : lb;
    double lo = la > lb ? lb : la;
    return (hi + 0.05) / (lo + 0.05);
}

HSUIColor HSUIThemeContrastingInk(const HSUITheme *theme, HSUIColor background) {
    HSUIColor empty = {0};
    if (!theme || !theme->valid) {
        return empty;
    }
    HSUIColor candidates[3] = {
        theme->palette.label,
        theme->palette.controlBackground,
        theme->palette.windowBackground,
    };
    HSUIColor best = candidates[0];
    double bestRatio = hsui_contrast_ratio(best, background);
    for (size_t i = 1; i < 3; i++) {
        double ratio = hsui_contrast_ratio(candidates[i], background);
        if (ratio > bestRatio) {
            bestRatio = ratio;
            best = candidates[i];
        }
    }
    return HSUIColorWithAlpha(best, 1.0);
}

static HSUIColor hsui_scale_color_alpha(HSUIColor c, double factor) {
    if (factor < 0.0) {
        factor = 0.0;
    }
    if (factor > 1.0) {
        factor = 1.0;
    }
    c.a *= factor;
    double a255 = c.a * 255.0 + 0.5;
    if (a255 < 0.0) {
        a255 = 0.0;
    }
    if (a255 > 255.0) {
        a255 = 255.0;
    }
    c.a8 = (uint8_t)a255;
    return c;
}

void HSUIThemeGetBevelColors(const HSUITheme *theme, HSUIColor *outTopHighlight,
                             HSUIColor *outBottomShadow) {
    HSUIColor zero = {0};
    if (!theme) {
        if (outTopHighlight) {
            *outTopHighlight = zero;
        }
        if (outBottomShadow) {
            *outBottomShadow = zero;
        }
        return;
    }
    double s = (theme->metrics.bevelStrength > 0.0) ? theme->metrics.bevelStrength : 1.0;
    HSUIColor topHi = theme->dark
                          ? hsui_scale_color_alpha(theme->palette.label, 0.16 * s)
                          : hsui_scale_color_alpha(theme->palette.controlBackground, 0.70 * s);
    HSUIColor botSh = theme->dark
                          ? hsui_scale_color_alpha(theme->palette.underPageBackground, 0.85 * s)
                          : hsui_scale_color_alpha(theme->palette.separator, 0.70 * s);
    if (outTopHighlight) {
        *outTopHighlight = topHi;
    }
    if (outBottomShadow) {
        *outBottomShadow = botSh;
    }
}

void HSUIThemeGetClassicBevelColors(const HSUITheme *theme, HSUIColor *outTopHighlight,
                                    HSUIColor *outBottomShadow) {
    HSUIThemeGetBevelColors(theme, outTopHighlight, outBottomShadow);
}

/* ---- Default live CoreUI token provider (zero dlopen, direct link) ---- */

static bool hsui_coreui_copy_color(CUIHarmonyThemeFamily family, CUIHarmonyAppearance appearance,
                                   CUIHarmonyAccent accent, const char *tokenName, double *outR,
                                   double *outG, double *outB, double *outA, void *ctx) {
    (void)ctx;
    return CUIHarmonyThemeCopyColor(family, appearance, accent, tokenName, outR, outG, outB, outA);
}

static bool hsui_coreui_get_accent(CUIHarmonyAccent accent, CUIHarmonyAppearance appearance,
                                   bool isFill, double *outR, double *outG, double *outB,
                                   double *outA, void *ctx) {
    (void)ctx;
    return CUIHarmonyThemeGetAccentColor(accent, appearance, isFill, outR, outG, outB, outA);
}

static bool hsui_coreui_get_metric(CUIHarmonyThemeFamily family, const char *metricName,
                                   double *outValue, void *ctx) {
    (void)ctx;
    return CUIHarmonyThemeGetMetric(family, metricName, outValue);
}

static bool hsui_coreui_supports_bevel(CUIHarmonyThemeFamily family, void *ctx) {
    (void)ctx;
    return CUIHarmonyThemeSupportsClassicBevel(family);
}

static bool hsui_coreui_default_blur(void *ctx) {
    (void)ctx;
    return CUIHarmonyThemeDefaultBackdropBlurForId("modern");
}

static const HSUIThemeTokenProvider kDefaultCoreUIProvider = {
    .copyColor = hsui_coreui_copy_color,
    .getAccentColor = hsui_coreui_get_accent,
    .getMetric = hsui_coreui_get_metric,
    .supportsClassicBevel = hsui_coreui_supports_bevel,
    .defaultBackdropBlur = hsui_coreui_default_blur,
    .ctx = NULL,
};

static bool hsui_load_color_token(const HSUIThemeTokenProvider *p, CUIHarmonyThemeFamily family,
                                  CUIHarmonyAppearance appearance, CUIHarmonyAccent accent,
                                  const char *tokenName, HSUIColor *outColor) {
    double r = 0.0, g = 0.0, b = 0.0, a = 0.0;
    if (!p->copyColor ||
        !p->copyColor(family, appearance, accent, tokenName, &r, &g, &b, &a, p->ctx)) {
        fprintf(stderr, "HSUITheme: failed to load CoreUI color token '%s'\n", tokenName);
        return false;
    }
    *outColor = hsui_make_color(r, g, b, a);
    return true;
}

static bool hsui_load_metric_token(const HSUIThemeTokenProvider *p, CUIHarmonyThemeFamily family,
                                   const char *metricName, double *outVal) {
    double v = 0.0;
    if (!p->getMetric || !p->getMetric(family, metricName, &v, p->ctx) || !isfinite(v)) {
        fprintf(stderr, "HSUITheme: failed to load CoreUI metric '%s'\n", metricName);
        return false;
    }
    *outVal = v;
    return true;
}

static CUIHarmonyThemeFamily hsui_sanitize_family(uint32_t raw) {
    return (raw == (uint32_t)CUIHarmonyThemeFamilyClassic) ? CUIHarmonyThemeFamilyClassic
                                                           : CUIHarmonyThemeFamilyModern;
}

static CUIHarmonyAccent hsui_sanitize_accent(uint32_t raw) {
    if (raw <= (uint32_t)CUIHarmonyAccentGraphite) {
        return (CUIHarmonyAccent)raw;
    }
    return CUIHarmonyAccentTeal;
}

static CUIHarmonyAppearance hsui_resolve_appearance(bool dark, bool highContrast) {
    if (highContrast) {
        return dark ? CUIHarmonyAppearanceHighContrastDark : CUIHarmonyAppearanceHighContrastLight;
    }
    return dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
}

static bool hsui_cf_read_bool(CFStringRef key, CFStringRef domain, bool *outVal) {
    CFPropertyListRef val = CFPreferencesCopyAppValue(key, domain);
    if (!val) {
        return false;
    }
    bool found = false;
    if (CFGetTypeID(val) == CFBooleanGetTypeID()) {
        *outVal = CFBooleanGetValue((CFBooleanRef)val) ? true : false;
        found = true;
    } else if (CFGetTypeID(val) == CFNumberGetTypeID()) {
        int n = 0;
        if (CFNumberGetValue((CFNumberRef)val, kCFNumberIntType, &n)) {
            *outVal = (n != 0);
            found = true;
        }
    }
    CFRelease(val);
    return found;
}

static bool hsui_cf_read_uint32(CFStringRef key, CFStringRef domain, uint32_t *outVal) {
    CFPropertyListRef val = CFPreferencesCopyAppValue(key, domain);
    if (!val) {
        return false;
    }
    bool found = false;
    if (CFGetTypeID(val) == CFNumberGetTypeID()) {
        int32_t n = 0;
        if (CFNumberGetValue((CFNumberRef)val, kCFNumberSInt32Type, &n) && n >= 0) {
            *outVal = (uint32_t)n;
            found = true;
        }
    }
    CFRelease(val);
    return found;
}

bool HSUIThemeReadSystemPreferences(HSUIThemePreferences *outPrefs) {
    if (!outPrefs) {
        return false;
    }

    bool dark = false;
    bool highContrast = false;
    bool reduceMotion = false;
    CUIHarmonyThemeFamily family = CUIHarmonyThemeFamilyModern;
    CUIHarmonyAccent accent = CUIHarmonyAccentTeal;
    char themeId[CUI_HARMONY_THEME_ID_MAX] = "modern";
    bool blurEnabled = true;

    CFPreferencesAppSynchronize(kCFPreferencesAnyApplication);
    CFPropertyListRef style =
        CFPreferencesCopyAppValue(CFSTR("AppleInterfaceStyle"), kCFPreferencesAnyApplication);
    if (style) {
        if (CFGetTypeID(style) == CFStringGetTypeID() &&
            CFStringCompare((CFStringRef)style, CFSTR("Dark"), kCFCompareCaseInsensitive) ==
                kCFCompareEqualTo) {
            dark = true;
        }
        CFRelease(style);
    }

    bool gotFromSLS = false;
#if !defined(HSUI_HOST_TEST)
    SLHarmonyPreferences hp;
    memset(&hp, 0, sizeof(hp));
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid != 0 && SLSGetHarmonyPreferences(cid, &hp) == 0) {
        if (hp.theme_id[0] != '\0') {
            snprintf(themeId, sizeof(themeId), "%s", hp.theme_id);
            family = CUIHarmonyThemeLegacyFamilyFromId(themeId);
        } else {
            family = hsui_sanitize_family(hp.theme_family);
            snprintf(themeId, sizeof(themeId), "%s", CUIHarmonyThemeIdFromLegacyFamily(family));
        }
        char resolvedId[CUI_HARMONY_THEME_ID_MAX] = "modern";
        (void)CUIHarmonyThemeResolveId(themeId, resolvedId, sizeof(resolvedId));
        snprintf(themeId, sizeof(themeId), "%s", resolvedId);
        family = CUIHarmonyThemeLegacyFamilyFromId(resolvedId);
        accent = hsui_sanitize_accent(hp.accent_color);
        blurEnabled = (hp.enable_backdrop_blur != 0);
        reduceMotion = (hp.reduce_motion != 0);
        highContrast = (hp.increase_contrast != 0);
        gotFromSLS = true;
    }
#endif

    if (!gotFromSLS) {
        CFStringRef harmonyDomain = CFSTR("org.edenos.Harmony");
        CFPreferencesAppSynchronize(harmonyDomain);

        CFPropertyListRef idStr = CFPreferencesCopyAppValue(CFSTR("ThemeId"), harmonyDomain);
        if (idStr) {
            if (CFGetTypeID(idStr) == CFStringGetTypeID()) {
                char buf[CUI_HARMONY_THEME_ID_MAX] = {0};
                if (CFStringGetCString((CFStringRef)idStr, buf, (CFIndex)sizeof(buf),
                                       kCFStringEncodingUTF8) &&
                    buf[0] != '\0') {
                    snprintf(themeId, sizeof(themeId), "%s", buf);
                    family = CUIHarmonyThemeLegacyFamilyFromId(themeId);
                }
            }
            CFRelease(idStr);
        } else {
            uint32_t rawFamily = 0;
            if (hsui_cf_read_uint32(CFSTR("ThemeFamily"), harmonyDomain, &rawFamily)) {
                family = hsui_sanitize_family(rawFamily);
                snprintf(themeId, sizeof(themeId), "%s", CUIHarmonyThemeIdFromLegacyFamily(family));
            } else {
                CFPropertyListRef famStr =
                    CFPreferencesCopyAppValue(CFSTR("ThemeFamily"), harmonyDomain);
                if (famStr) {
                    if (CFGetTypeID(famStr) == CFStringGetTypeID()) {
                        char buf[CUI_HARMONY_THEME_ID_MAX] = {0};
                        if (CFStringGetCString((CFStringRef)famStr, buf, (CFIndex)sizeof(buf),
                                               kCFStringEncodingUTF8) &&
                            buf[0] != '\0') {
                            snprintf(themeId, sizeof(themeId), "%s", buf);
                            family = CUIHarmonyThemeLegacyFamilyFromId(themeId);
                        }
                    }
                    CFRelease(famStr);
                }
            }
        }

        char resolvedId[CUI_HARMONY_THEME_ID_MAX] = "modern";
        (void)CUIHarmonyThemeResolveId(themeId, resolvedId, sizeof(resolvedId));
        snprintf(themeId, sizeof(themeId), "%s", resolvedId);
        family = CUIHarmonyThemeLegacyFamilyFromId(resolvedId);

        blurEnabled = CUIHarmonyThemeDefaultBackdropBlurForId(resolvedId);

        uint32_t rawAccent = 0;
        if (hsui_cf_read_uint32(CFSTR("AccentColor"), harmonyDomain, &rawAccent)) {
            accent = hsui_sanitize_accent(rawAccent);
        }

        (void)hsui_cf_read_bool(CFSTR("EnableBackdropBlur"), harmonyDomain, &blurEnabled);
        (void)hsui_cf_read_bool(CFSTR("ReduceMotion"), harmonyDomain, &reduceMotion);
        (void)hsui_cf_read_bool(CFSTR("IncreaseContrast"), harmonyDomain, &highContrast);
    }

    if (!CUIHarmonyThemeSupportsOptionForId(themeId, "backdropBlur")) {
        blurEnabled = false;
    }

    snprintf(outPrefs->themeId, sizeof(outPrefs->themeId), "%s", themeId);
    outPrefs->family = family;
    outPrefs->appearance = hsui_resolve_appearance(dark, highContrast);
    outPrefs->accent = accent;
    outPrefs->backdropBlurEnabled = blurEnabled;
    outPrefs->reduceMotion = reduceMotion;
    return true;
}

static void hsui_load_opt_metric(const char *themeId, const HSUIThemeTokenProvider *p,
                                 bool customProvider, CUIHarmonyThemeFamily fam, const char *name,
                                 double fallbackVal, double *outVal) {
    double v = 0.0;
    bool ok = false;
    if (customProvider) {
        ok = (p->getMetric && p->getMetric(fam, name, &v, p->ctx) && isfinite(v));
    } else {
        ok = (CUIHarmonyThemeGetMetricForId(themeId, name, &v) && isfinite(v));
    }
    *outVal = ok ? v : fallbackVal;
}

static void hsui_load_style(const char *themeId, const char *part, const char *fallbackStyle,
                            char *outBuf, size_t cap) {
    if (!CUIHarmonyThemeGetStyleForId(themeId, part, outBuf, cap) || outBuf[0] == '\0') {
        snprintf(outBuf, cap, "%s", fallbackStyle ? fallbackStyle : "modern");
    }
}

bool HSUIThemeLoadWithProvider(const HSUIThemePreferences *prefs,
                               const HSUIThemeTokenProvider *provider, HSUITheme *outTheme) {
    if (!prefs || !outTheme) {
        return false;
    }

    bool customProvider = (provider != NULL);
    const HSUIThemeTokenProvider *p = customProvider ? provider : &kDefaultCoreUIProvider;
    CUIHarmonyThemeFamily fam = hsui_sanitize_family((uint32_t)prefs->family);
    char resolvedId[CUI_HARMONY_THEME_ID_MAX] = {0};
    const char *reqId =
        (prefs->themeId[0] != '\0') ? prefs->themeId : CUIHarmonyThemeIdFromLegacyFamily(fam);
    if (customProvider) {
        snprintf(resolvedId, sizeof(resolvedId), "%s", reqId);
    } else {
        (void)CUIHarmonyThemeResolveId(reqId, resolvedId, sizeof(resolvedId));
        fam = CUIHarmonyThemeLegacyFamilyFromId(resolvedId);
    }

    CUIHarmonyAppearance app = prefs->appearance;
    if (app < CUIHarmonyAppearanceLight || app > CUIHarmonyAppearanceHighContrastDark) {
        app = CUIHarmonyAppearanceLight;
    }
    CUIHarmonyAccent acc = hsui_sanitize_accent((uint32_t)prefs->accent);

    HSUITheme tmp;
    memset(&tmp, 0, sizeof(tmp));
    snprintf(tmp.themeId, sizeof(tmp.themeId), "%s", resolvedId);
    snprintf(tmp.themeName, sizeof(tmp.themeName), "%s", resolvedId);
    if (!customProvider) {
        uint32_t n = CUIHarmonyThemeGetThemeCount();
        for (uint32_t i = 0; i < n; ++i) {
            char tid[CUI_HARMONY_THEME_ID_MAX] = {0};
            char tname[CUI_HARMONY_THEME_NAME_MAX] = {0};
            if (CUIHarmonyThemeGetThemeInfo(i, tid, sizeof(tid), tname, sizeof(tname)) &&
                strcmp(tid, resolvedId) == 0) {
                snprintf(tmp.themeName, sizeof(tmp.themeName), "%s", tname);
                break;
            }
        }
    }
    tmp.family = fam;
    tmp.appearance = app;
    tmp.accent = acc;
    tmp.dark = (app == CUIHarmonyAppearanceDark || app == CUIHarmonyAppearanceHighContrastDark);
    tmp.highContrast = (app == CUIHarmonyAppearanceHighContrastLight ||
                        app == CUIHarmonyAppearanceHighContrastDark);

    /* Blur is active only when the theme declares the "backdropBlur" option
     * and the caller/user preference enables it. */
    bool supportsBlur =
        customProvider ? true : CUIHarmonyThemeSupportsOptionForId(resolvedId, "backdropBlur");
    tmp.backdropBlurEnabled = supportsBlur ? prefs->backdropBlurEnabled : false;
    tmp.reduceMotion = prefs->reduceMotion;

    /* Load all semantic colors strictly from CoreUI (by themeId when live). */
    bool colorOk = true;
#define HSUI_LOAD_COL(tok, dst)                                                                    \
    do {                                                                                           \
        if (customProvider) {                                                                      \
            if (!hsui_load_color_token(p, fam, app, acc, (tok), (dst)))                            \
                colorOk = false;                                                                   \
        } else {                                                                                   \
            double _r = 0, _g = 0, _b = 0, _a = 0;                                                 \
            if (!CUIHarmonyThemeCopyColorForId(resolvedId, app, acc, (tok), &_r, &_g, &_b, &_a)) { \
                fprintf(stderr, "HSUITheme: failed to load CoreUI color token '%s'\n", (tok));     \
                colorOk = false;                                                                   \
            } else {                                                                               \
                *(dst) = hsui_make_color(_r, _g, _b, _a);                                          \
            }                                                                                      \
        }                                                                                          \
    } while (0)

    HSUI_LOAD_COL("windowBackgroundColor", &tmp.palette.windowBackground);
    HSUI_LOAD_COL("underPageBackgroundColor", &tmp.palette.underPageBackground);
    HSUI_LOAD_COL("controlBackgroundColor", &tmp.palette.controlBackground);
    HSUI_LOAD_COL("titlebarBackgroundColor", &tmp.palette.titlebarBackground);
    HSUI_LOAD_COL("titlebarBottomColor", &tmp.palette.titlebarBottom);
    HSUI_LOAD_COL("menuBackgroundColor", &tmp.palette.menuBackground);
    HSUI_LOAD_COL("labelColor", &tmp.palette.label);
    HSUI_LOAD_COL("secondaryLabelColor", &tmp.palette.secondaryLabel);
    HSUI_LOAD_COL("tertiaryLabelColor", &tmp.palette.tertiaryLabel);
    HSUI_LOAD_COL("separatorColor", &tmp.palette.separator);
    HSUI_LOAD_COL("controlAccentColor", &tmp.palette.accent);
    HSUI_LOAD_COL("selectedContentBackgroundColor", &tmp.palette.selectedContentBackground);
    HSUI_LOAD_COL("unemphasizedSelectedContentBackgroundColor",
                  &tmp.palette.unemphasizedSelectedContentBackground);
    HSUI_LOAD_COL("keyboardFocusIndicatorColor", &tmp.palette.keyboardFocusIndicator);
    HSUI_LOAD_COL("linkColor", &tmp.palette.link);
    HSUI_LOAD_COL("systemRedColor", &tmp.palette.systemRed);
    HSUI_LOAD_COL("systemOrangeColor", &tmp.palette.systemOrange);
    HSUI_LOAD_COL("systemGreenColor", &tmp.palette.systemGreen);
    HSUI_LOAD_COL("systemBlueColor", &tmp.palette.systemBlue);
#undef HSUI_LOAD_COL
    if (!colorOk) {
        return false;
    }

    double tr = 0.0, tg = 0.0, tb = 0.0, ta = 0.0;
    if (!p->getAccentColor || !p->getAccentColor(acc, app, false, &tr, &tg, &tb, &ta, p->ctx)) {
        fprintf(stderr, "HSUITheme: failed to load CoreUI accent text color\n");
        return false;
    }
    tmp.palette.accentText = hsui_make_color(tr, tg, tb, ta);

    /* Optional dedicated control tokens (fallback to base palette for custom test providers). */
#define HSUI_LOAD_OPT_COL(cname, fallbackCol, dst)                                                 \
    do {                                                                                           \
        double _r = 0.0, _g = 0.0, _b = 0.0, _a = 0.0;                                             \
        bool _ok = customProvider ? (p->copyColor && p->copyColor(fam, app, acc, (cname), &_r,     \
                                                                  &_g, &_b, &_a, p->ctx))          \
                                  : CUIHarmonyThemeCopyColorForId(resolvedId, app, acc, (cname),   \
                                                                  &_r, &_g, &_b, &_a);             \
        *(dst) = _ok ? hsui_make_color(_r, _g, _b, _a) : (fallbackCol);                            \
    } while (0)

    HSUI_LOAD_OPT_COL("sidebarBackgroundColor", tmp.palette.underPageBackground,
                      &tmp.palette.sidebarBackground);
    HSUI_LOAD_OPT_COL("controlButtonTopColor", tmp.palette.controlBackground,
                      &tmp.palette.controlButtonTop);
    HSUI_LOAD_OPT_COL("controlButtonBottomColor", tmp.palette.controlBackground,
                      &tmp.palette.controlButtonBottom);
    HSUI_LOAD_OPT_COL("controlButtonBorderColor", tmp.palette.separator,
                      &tmp.palette.controlButtonBorder);
    HSUI_LOAD_OPT_COL("controlButtonAccentTopColor", tmp.palette.accent,
                      &tmp.palette.controlButtonAccentTop);
    HSUI_LOAD_OPT_COL("controlButtonAccentBottomColor", tmp.palette.accent,
                      &tmp.palette.controlButtonAccentBottom);
    HSUI_LOAD_OPT_COL("controlButtonAccentBorderColor", tmp.palette.separator,
                      &tmp.palette.controlButtonAccentBorder);
    HSUI_LOAD_OPT_COL("controlFocusGlowInnerColor", tmp.palette.keyboardFocusIndicator,
                      &tmp.palette.controlFocusGlowInner);
    HSUI_LOAD_OPT_COL("controlFocusGlowOuterColor",
                      HSUIColorWithAlpha(tmp.palette.keyboardFocusIndicator,
                                         tmp.palette.keyboardFocusIndicator.a * 0.45),
                      &tmp.palette.controlFocusGlowOuter);
    HSUI_LOAD_OPT_COL("menuSelectionTopColor", tmp.palette.selectedContentBackground,
                      &tmp.palette.menuSelectionTop);
    HSUI_LOAD_OPT_COL("menuSelectionBottomColor", tmp.palette.selectedContentBackground,
                      &tmp.palette.menuSelectionBottom);
    HSUI_LOAD_OPT_COL("menuBarTopColor", tmp.palette.titlebarBackground, &tmp.palette.menuBarTop);
    HSUI_LOAD_OPT_COL("menuBarBottomColor", tmp.palette.titlebarBottom, &tmp.palette.menuBarBottom);
    HSUI_LOAD_OPT_COL("menuBarSeparatorColor", tmp.palette.separator,
                      &tmp.palette.menuBarSeparator);
    HSUI_LOAD_OPT_COL("menuBarCrownColor", hsui_make_color(0, 0, 0, 0), &tmp.palette.menuBarCrown);
    HSUI_LOAD_OPT_COL("menuBarShadowColor", hsui_make_color(0, 0, 0, 0),
                      &tmp.palette.menuBarShadow);
    HSUI_LOAD_OPT_COL("menuBarSelectionTopColor", tmp.palette.menuSelectionTop,
                      &tmp.palette.menuBarSelectionTop);
    HSUI_LOAD_OPT_COL("menuBarSelectionBottomColor", tmp.palette.menuSelectionBottom,
                      &tmp.palette.menuBarSelectionBottom);
    HSUI_LOAD_OPT_COL("menuBarSelectionTextColor", hsui_make_color(255, 255, 255, 255),
                      &tmp.palette.menuBarSelectionText);
    HSUI_LOAD_OPT_COL("menuBarSelectionBorderTopColor", hsui_make_color(0, 0, 0, 0),
                      &tmp.palette.menuBarSelectionBorderTop);
    HSUI_LOAD_OPT_COL("menuBarSelectionBorderBottomColor", hsui_make_color(0, 0, 0, 0),
                      &tmp.palette.menuBarSelectionBorderBottom);
    HSUI_LOAD_OPT_COL("menuBarTextEmbossColor", hsui_make_color(0, 0, 0, 0),
                      &tmp.palette.menuBarTextEmboss);
    HSUI_LOAD_OPT_COL("controlSwitchOffTrackTopColor", tmp.palette.separator,
                      &tmp.palette.controlSwitchOffTrackTop);
    HSUI_LOAD_OPT_COL("controlSwitchThumbTopColor", tmp.palette.controlBackground,
                      &tmp.palette.controlSwitchThumbTop);
#undef HSUI_LOAD_OPT_COL

    /* Load all required scalar metrics strictly from CoreUI. */
    bool metricOk = true;
#define HSUI_LOAD_MET(mname, dst)                                                                  \
    do {                                                                                           \
        if (customProvider) {                                                                      \
            if (!hsui_load_metric_token(p, fam, (mname), (dst)))                                   \
                metricOk = false;                                                                  \
        } else {                                                                                   \
            double _v = 0.0;                                                                       \
            if (!CUIHarmonyThemeGetMetricForId(resolvedId, (mname), &_v) || !isfinite(_v)) {       \
                fprintf(stderr, "HSUITheme: failed to load CoreUI metric '%s'\n", (mname));        \
                metricOk = false;                                                                  \
            } else {                                                                               \
                *(dst) = _v;                                                                       \
            }                                                                                      \
        }                                                                                          \
    } while (0)

    HSUI_LOAD_MET("windowCornerRadius", &tmp.metrics.windowCornerRadius);
    HSUI_LOAD_MET("controlCornerRadius", &tmp.metrics.controlCornerRadius);
    HSUI_LOAD_MET("cardCornerRadius", &tmp.metrics.cardCornerRadius);
    HSUI_LOAD_MET("menuCornerRadius", &tmp.metrics.menuCornerRadius);
    HSUI_LOAD_MET("spacingUnit", &tmp.metrics.spacingUnit);
    HSUI_LOAD_MET("cardInset", &tmp.metrics.cardInset);
    HSUI_LOAD_MET("borderWidth", &tmp.metrics.borderWidth);
    HSUI_LOAD_MET("bevelStrength", &tmp.metrics.bevelStrength);
    HSUI_LOAD_MET("ambientShadowRadius", &tmp.metrics.ambientShadowRadius);
    HSUI_LOAD_MET("contactShadowRadius", &tmp.metrics.contactShadowRadius);
    HSUI_LOAD_MET("titlebarFontSize", &tmp.metrics.titlebarFontSize);
    HSUI_LOAD_MET("bodyFontSize", &tmp.metrics.bodyFontSize);
    HSUI_LOAD_MET("captionFontSize", &tmp.metrics.captionFontSize);
#undef HSUI_LOAD_MET
    if (!metricOk) {
        return false;
    }

    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "menuSurfaceCornerRadius",
                         tmp.metrics.menuCornerRadius, &tmp.metrics.menuSurfaceCornerRadius);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "popoverCornerRadius", 12.0,
                         &tmp.metrics.popoverCornerRadius);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "dockCornerRadius", 16.0,
                         &tmp.metrics.dockCornerRadius);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "tooltipCornerRadius", 8.0,
                         &tmp.metrics.tooltipCornerRadius);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "dockTooltipCornerRadius", 9.0,
                         &tmp.metrics.dockTooltipCornerRadius);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "stackCornerRadius",
                         tmp.metrics.popoverCornerRadius, &tmp.metrics.stackCornerRadius);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "titlebarHeight", 28.0,
                         &tmp.metrics.titlebarHeight);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "menuBarHeight", 30.0,
                         &tmp.metrics.menuBarHeight);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "menuBarSelectionRadius", 12.0,
                         &tmp.metrics.menuBarSelectionRadius);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "menuBarSelectionInsetY", 3.0,
                         &tmp.metrics.menuBarSelectionInsetY);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "dockEdgeMargin", 6.0,
                         &tmp.metrics.dockEdgeMargin);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "dockOuterPad", 4.0,
                         &tmp.metrics.dockOuterPad);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "dockPillExtraCross", 6.0,
                         &tmp.metrics.dockPillExtraCross);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "dockBaselineInset", 12.0,
                         &tmp.metrics.dockBaselineInset);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "dockBorderAlphaLight", 0.16,
                         &tmp.metrics.dockBorderAlphaLight);
    hsui_load_opt_metric(resolvedId, p, customProvider, fam, "dockBorderAlphaDark", 0.20,
                         &tmp.metrics.dockBorderAlphaDark);

    const char *defStyle = (tmp.metrics.bevelStrength > 0.0) ? "classic" : "modern";
    const char *defDockShape = (tmp.metrics.bevelStrength > 0.0) ? "shelf" : "pill";
    const char *defDockInd = (tmp.metrics.bevelStrength > 0.0) ? "glow" : "dot";
    const char *defDockRefl = (tmp.metrics.bevelStrength > 0.0) ? "shelf" : "none";
    const char *defDockSep = (tmp.metrics.bevelStrength > 0.0) ? "shelf" : "hairline";
    const char *defDockTip = (tmp.metrics.bevelStrength > 0.0) ? "classic" : "pill";

    if (customProvider) {
        snprintf(tmp.styles.dockShape, sizeof(tmp.styles.dockShape), "%s", defDockShape);
        snprintf(tmp.styles.dockIndicator, sizeof(tmp.styles.dockIndicator), "%s", defDockInd);
        snprintf(tmp.styles.dockReflection, sizeof(tmp.styles.dockReflection), "%s", defDockRefl);
        snprintf(tmp.styles.dockSeparator, sizeof(tmp.styles.dockSeparator), "%s", defDockSep);
        snprintf(tmp.styles.dockTooltip, sizeof(tmp.styles.dockTooltip), "%s", defDockTip);
        snprintf(tmp.styles.dockBadge, sizeof(tmp.styles.dockBadge), "%s", defDockTip);
        snprintf(tmp.styles.menuStyle, sizeof(tmp.styles.menuStyle), "%s", defStyle);
        snprintf(tmp.styles.menuBarStyle, sizeof(tmp.styles.menuBarStyle), "%s", defStyle);
        snprintf(tmp.styles.popoverStyle, sizeof(tmp.styles.popoverStyle), "%s", defStyle);
        snprintf(tmp.styles.buttonStyle, sizeof(tmp.styles.buttonStyle), "%s", defStyle);
        snprintf(tmp.styles.tooltipStyle, sizeof(tmp.styles.tooltipStyle), "%s", defStyle);
        snprintf(tmp.styles.windowStyle, sizeof(tmp.styles.windowStyle), "%s", defStyle);
    } else {
        hsui_load_style(resolvedId, "dock.shape", defDockShape, tmp.styles.dockShape,
                        sizeof(tmp.styles.dockShape));
        hsui_load_style(resolvedId, "dock.indicator", defDockInd, tmp.styles.dockIndicator,
                        sizeof(tmp.styles.dockIndicator));
        hsui_load_style(resolvedId, "dock.reflection", defDockRefl, tmp.styles.dockReflection,
                        sizeof(tmp.styles.dockReflection));
        hsui_load_style(resolvedId, "dock.separator", defDockSep, tmp.styles.dockSeparator,
                        sizeof(tmp.styles.dockSeparator));
        hsui_load_style(resolvedId, "dock.tooltip", defDockTip, tmp.styles.dockTooltip,
                        sizeof(tmp.styles.dockTooltip));
        hsui_load_style(resolvedId, "dock.badge", defDockTip, tmp.styles.dockBadge,
                        sizeof(tmp.styles.dockBadge));
        hsui_load_style(resolvedId, "menu.style", defStyle, tmp.styles.menuStyle,
                        sizeof(tmp.styles.menuStyle));
        hsui_load_style(resolvedId, "menuBar.style", defStyle, tmp.styles.menuBarStyle,
                        sizeof(tmp.styles.menuBarStyle));
        hsui_load_style(resolvedId, "popover.style", defStyle, tmp.styles.popoverStyle,
                        sizeof(tmp.styles.popoverStyle));
        hsui_load_style(resolvedId, "button.style", defStyle, tmp.styles.buttonStyle,
                        sizeof(tmp.styles.buttonStyle));
        hsui_load_style(resolvedId, "tooltip.style", defStyle, tmp.styles.tooltipStyle,
                        sizeof(tmp.styles.tooltipStyle));
        hsui_load_style(resolvedId, "window.style", defStyle, tmp.styles.windowStyle,
                        sizeof(tmp.styles.windowStyle));
    }

    tmp.valid = true;
    *outTheme = tmp;
    return true;
}

bool HSUIThemeLoadForId(const char *themeId, CUIHarmonyAppearance appearance,
                        CUIHarmonyAccent accent, bool backdropBlurOptIn, bool reduceMotion,
                        HSUITheme *outTheme) {
    HSUIThemePreferences prefs;
    memset(&prefs, 0, sizeof(prefs));
    snprintf(prefs.themeId, sizeof(prefs.themeId), "%s",
             (themeId && themeId[0] != '\0') ? themeId : "modern");
    prefs.family = CUIHarmonyThemeLegacyFamilyFromId(prefs.themeId);
    prefs.appearance = appearance;
    prefs.accent = accent;
    prefs.backdropBlurEnabled = backdropBlurOptIn;
    prefs.reduceMotion = reduceMotion;
    return HSUIThemeLoadWithProvider(&prefs, NULL, outTheme);
}

bool HSUIThemeLoadFallback(HSUITheme *outTheme, bool dark, bool backdropBlurOptIn) {
    return HSUIThemeLoadForId("modern", dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                              CUIHarmonyAccentTeal, backdropBlurOptIn, false, outTheme);
}

bool HSUIThemeLoadFor(CUIHarmonyThemeFamily family, CUIHarmonyAppearance appearance,
                      CUIHarmonyAccent accent, bool backdropBlurOptIn, bool reduceMotion,
                      HSUITheme *outTheme) {
    return HSUIThemeLoadForId(CUIHarmonyThemeIdFromLegacyFamily(family), appearance, accent,
                              backdropBlurOptIn, reduceMotion, outTheme);
}

bool HSUIThemeLoadCurrent(HSUITheme *outTheme) {
    HSUIThemePreferences prefs;
    if (!HSUIThemeReadSystemPreferences(&prefs)) {
        return false;
    }
    return HSUIThemeLoadWithProvider(&prefs, NULL, outTheme);
}

/* ---- Event-driven live theme observer (notify_register_dispatch, zero polling) ---- */

struct HSUIThemeObserver {
    os_unfair_lock lock;
    dispatch_queue_t queue;
    HSUIThemeChangedCallback callback;
    void *callbackCtx;
    HSUIThemePrefReaderFn prefReader;
    void *prefReaderCtx;
    bool hasCustomProvider;
    HSUIThemeTokenProvider customProvider;
    int notifyToken;
    bool notifyRegistered;
    bool alive;
    uint32_t refCount;
    HSUITheme current;
};

static void hsui_observer_release(HSUIThemeObserver *obs) {
    if (!obs) {
        return;
    }
    os_unfair_lock_lock(&obs->lock);
    uint32_t rem = (obs->refCount > 0) ? --obs->refCount : 0;
    dispatch_queue_t q = (rem == 0) ? obs->queue : NULL;
    if (rem == 0) {
        obs->queue = NULL;
    }
    os_unfair_lock_unlock(&obs->lock);

    if (rem == 0) {
        if (q) {
            dispatch_queue_set_specific(q, (const void *)obs, NULL, NULL);
        }
        free(obs);
        if (q) {
            dispatch_release(q);
        }
    }
}

static bool hsui_observer_refresh_on_queue(HSUIThemeObserver *obs, bool invokeCallback) {
    HSUIThemePreferences prefs;
    memset(&prefs, 0, sizeof(prefs));

    bool prefOk = obs->prefReader ? obs->prefReader(&prefs, obs->prefReaderCtx)
                                  : HSUIThemeReadSystemPreferences(&prefs);
    if (!prefOk) {
        fprintf(stderr, "HSUITheme: preference read failed during refresh; keeping last valid "
                        "theme\n");
        return false;
    }

    HSUITheme nextTheme;
    memset(&nextTheme, 0, sizeof(nextTheme));
    const HSUIThemeTokenProvider *provider = obs->hasCustomProvider ? &obs->customProvider : NULL;
    if (!HSUIThemeLoadWithProvider(&prefs, provider, &nextTheme)) {
        fprintf(stderr, "HSUITheme: theme refresh failed; keeping last valid theme\n");
        return false;
    }

    os_unfair_lock_lock(&obs->lock);
    obs->current = nextTheme;
    HSUIThemeChangedCallback cb = obs->callback;
    void *cbCtx = obs->callbackCtx;
    bool alive = obs->alive;
    os_unfair_lock_unlock(&obs->lock);

    if (invokeCallback && alive && cb) {
        cb(&nextTheme, cbCtx);
    }
    return true;
}

HSUIThemeObserver *
HSUIThemeObserverCreateWithHooks(dispatch_queue_t queue, HSUIThemeChangedCallback callback,
                                 void *ctx, HSUIThemePrefReaderFn prefReader, void *prefReaderCtx,
                                 const HSUIThemeTokenProvider *provider, bool registerNotifyd) {
    if (!queue) {
        fprintf(stderr, "HSUITheme: HSUIThemeObserverCreate requires a non-NULL dispatch queue\n");
        return NULL;
    }

    HSUIThemeObserver *obs = (HSUIThemeObserver *)calloc(1, sizeof(HSUIThemeObserver));
    if (!obs) {
        return NULL;
    }

    obs->lock = OS_UNFAIR_LOCK_INIT;
    obs->queue = queue;
    dispatch_retain(obs->queue);
    dispatch_queue_set_specific(obs->queue, (const void *)obs, (void *)obs, NULL);
    obs->callback = callback;
    obs->callbackCtx = ctx;
    obs->prefReader = prefReader;
    obs->prefReaderCtx = prefReaderCtx;
    obs->notifyToken = -1;
    obs->alive = true;
    obs->refCount = 1;
    if (provider) {
        obs->hasCustomProvider = true;
        obs->customProvider = *provider;
    }

    /* Initial load must succeed; never produce an observer with an empty palette. */
    if (!hsui_observer_refresh_on_queue(obs, false)) {
        fprintf(stderr, "HSUITheme: initial theme load failed; refusing to initialize observer\n");
        hsui_observer_release(obs);
        return NULL;
    }

    if (registerNotifyd) {
        int tok = -1;
        uint32_t st =
            notify_register_dispatch(HSUI_THEME_CHANGED_NOTIFICATION, &tok, queue, ^(int t) {
                (void)t;
                os_unfair_lock_lock(&obs->lock);
                bool alive = obs->alive;
                if (alive) {
                    obs->refCount++;
                }
                os_unfair_lock_unlock(&obs->lock);
                if (!alive) {
                    return;
                }
                (void)hsui_observer_refresh_on_queue(obs, true);
                hsui_observer_release(obs);
            });
        if (st == NOTIFY_STATUS_OK) {
            obs->notifyToken = tok;
            obs->notifyRegistered = true;
        } else {
            fprintf(stderr, "HSUITheme: notify_register_dispatch('%s') failed (status=%u)\n",
                    HSUI_THEME_CHANGED_NOTIFICATION, st);
        }
    }

    return obs;
}

HSUIThemeObserver *HSUIThemeObserverCreate(dispatch_queue_t queue,
                                           HSUIThemeChangedCallback callback, void *ctx) {
    return HSUIThemeObserverCreateWithHooks(queue, callback, ctx, NULL, NULL, NULL, true);
}

bool HSUIThemeObserverGetCurrent(HSUIThemeObserver *observer, HSUITheme *outTheme) {
    if (!observer || !outTheme) {
        return false;
    }
    os_unfair_lock_lock(&observer->lock);
    bool valid = observer->current.valid;
    if (valid) {
        *outTheme = observer->current;
    }
    os_unfair_lock_unlock(&observer->lock);
    return valid;
}

bool HSUIThemeObserverRefreshNow(HSUIThemeObserver *observer) {
    if (!observer) {
        return false;
    }

    os_unfair_lock_lock(&observer->lock);
    if (!observer->alive || !observer->queue) {
        os_unfair_lock_unlock(&observer->lock);
        return false;
    }
    observer->refCount++;
    dispatch_queue_t q = observer->queue;
    os_unfair_lock_unlock(&observer->lock);

    bool ok = false;
    if (dispatch_get_specific((const void *)observer) == (void *)observer) {
        ok = hsui_observer_refresh_on_queue(observer, true);
    } else {
        __block bool blockOk = false;
        dispatch_sync(q, ^{
            os_unfair_lock_lock(&observer->lock);
            bool alive = observer->alive;
            os_unfair_lock_unlock(&observer->lock);
            if (alive) {
                blockOk = hsui_observer_refresh_on_queue(observer, true);
            }
        });
        ok = blockOk;
    }

    hsui_observer_release(observer);
    return ok;
}

void HSUIThemeObserverDestroy(HSUIThemeObserver *observer) {
    if (!observer) {
        return;
    }
    os_unfair_lock_lock(&observer->lock);
    if (!observer->alive) {
        os_unfair_lock_unlock(&observer->lock);
        return;
    }
    observer->alive = false;
    bool reg = observer->notifyRegistered;
    int tok = observer->notifyToken;
    observer->notifyRegistered = false;
    observer->notifyToken = -1;
    dispatch_queue_t q = observer->queue;
    os_unfair_lock_unlock(&observer->lock);

    if (reg && tok >= 0) {
        notify_cancel(tok);
    }

    /*
     * Defer dropping the owner reference onto the serial callback queue via
     * dispatch_async (matching HSUIOverlayCoordinatorDestroy): safe both on
     * and off the queue (including inside the theme callback), and any block
     * already queued before notify_cancel() runs ahead in FIFO order and sees
     * alive == false before the observer and retained queue are released.
     */
    if (q) {
        dispatch_async(q, ^{
            hsui_observer_release(observer);
        });
    } else {
        hsui_observer_release(observer);
    }
}
