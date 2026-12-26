/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import "HSUITheme.h"

#include <CoreFoundation/CoreFoundation.h>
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

void HSUIThemeGetClassicBevelColors(const HSUITheme *theme, HSUIColor *outTopHighlight,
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
    double s =
        (theme->metrics.classicBevelStrength > 0.0) ? theme->metrics.classicBevelStrength : 1.0;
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
    return CUIHarmonyThemeDefaultBackdropBlur();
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
    bool blurOptIn = false; /* Always OFF by default unless user explicitly opts in. */
    bool reduceMotion = false;
    CUIHarmonyThemeFamily family = CUIHarmonyThemeFamilyModern;
    CUIHarmonyAccent accent = CUIHarmonyAccentTeal;

    CFStringRef harmonyDomain = CFSTR("org.edenos.Harmony");
    CFPreferencesAppSynchronize(harmonyDomain);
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

    uint32_t rawFamily = 0;
    if (hsui_cf_read_uint32(CFSTR("ThemeFamily"), harmonyDomain, &rawFamily)) {
        family = hsui_sanitize_family(rawFamily);
    } else {
        CFPropertyListRef famStr = CFPreferencesCopyAppValue(CFSTR("ThemeFamily"), harmonyDomain);
        if (famStr) {
            if (CFGetTypeID(famStr) == CFStringGetTypeID() &&
                CFStringCompare((CFStringRef)famStr, CFSTR("Classic"), kCFCompareCaseInsensitive) ==
                    kCFCompareEqualTo) {
                family = CUIHarmonyThemeFamilyClassic;
            }
            CFRelease(famStr);
        }
    }

    uint32_t rawAccent = 0;
    if (hsui_cf_read_uint32(CFSTR("AccentColor"), harmonyDomain, &rawAccent)) {
        accent = hsui_sanitize_accent(rawAccent);
    }

    (void)hsui_cf_read_bool(CFSTR("EnableBackdropBlur"), harmonyDomain, &blurOptIn);
    (void)hsui_cf_read_bool(CFSTR("ReduceMotion"), harmonyDomain, &reduceMotion);
    (void)hsui_cf_read_bool(CFSTR("IncreaseContrast"), harmonyDomain, &highContrast);

#if !defined(HSUI_HOST_TEST)
    SLHarmonyPreferences hp;
    memset(&hp, 0, sizeof(hp));
    CGSConnectionID cid = SLSMainConnectionID();
    if (cid != 0 && SLSGetHarmonyPreferences(cid, &hp) == 0) {
        family = hsui_sanitize_family(hp.theme_family);
        accent = hsui_sanitize_accent(hp.accent_color);
        blurOptIn = (hp.enable_backdrop_blur != 0);
        reduceMotion = (hp.reduce_motion != 0);
        highContrast = (hp.increase_contrast != 0);
    }
#endif

    outPrefs->family = family;
    outPrefs->appearance = hsui_resolve_appearance(dark, highContrast);
    outPrefs->accent = accent;
    outPrefs->backdropBlurEnabled = blurOptIn;
    outPrefs->reduceMotion = reduceMotion;
    return true;
}

bool HSUIThemeLoadWithProvider(const HSUIThemePreferences *prefs,
                               const HSUIThemeTokenProvider *provider, HSUITheme *outTheme) {
    if (!prefs || !outTheme) {
        return false;
    }

    const HSUIThemeTokenProvider *p = provider ? provider : &kDefaultCoreUIProvider;
    CUIHarmonyThemeFamily fam = hsui_sanitize_family((uint32_t)prefs->family);
    CUIHarmonyAppearance app = prefs->appearance;
    if (app < CUIHarmonyAppearanceLight || app > CUIHarmonyAppearanceHighContrastDark) {
        app = CUIHarmonyAppearanceLight;
    }
    CUIHarmonyAccent acc = hsui_sanitize_accent((uint32_t)prefs->accent);

    HSUITheme tmp;
    memset(&tmp, 0, sizeof(tmp));
    tmp.family = fam;
    tmp.appearance = app;
    tmp.accent = acc;
    tmp.dark = (app == CUIHarmonyAppearanceDark || app == CUIHarmonyAppearanceHighContrastDark);
    tmp.highContrast = (app == CUIHarmonyAppearanceHighContrastLight ||
                        app == CUIHarmonyAppearanceHighContrastDark);
    tmp.classicBevel = p->supportsClassicBevel ? p->supportsClassicBevel(fam, p->ctx)
                                               : (fam == CUIHarmonyThemeFamilyClassic);

    /* Blur is OFF by default; only enabled if caller/user explicitly opted in. */
    bool defaultBlur = p->defaultBackdropBlur ? p->defaultBackdropBlur(p->ctx) : false;
    tmp.backdropBlurEnabled = prefs->backdropBlurEnabled ? true : defaultBlur;
    tmp.reduceMotion = prefs->reduceMotion;

    /* Load all semantic colors strictly from CoreUI. */
    if (!hsui_load_color_token(p, fam, app, acc, "windowBackgroundColor",
                               &tmp.palette.windowBackground) ||
        !hsui_load_color_token(p, fam, app, acc, "underPageBackgroundColor",
                               &tmp.palette.underPageBackground) ||
        !hsui_load_color_token(p, fam, app, acc, "controlBackgroundColor",
                               &tmp.palette.controlBackground) ||
        !hsui_load_color_token(p, fam, app, acc, "titlebarBackgroundColor",
                               &tmp.palette.titlebarBackground) ||
        !hsui_load_color_token(p, fam, app, acc, "titlebarBottomColor",
                               &tmp.palette.titlebarBottom) ||
        !hsui_load_color_token(p, fam, app, acc, "menuBackgroundColor",
                               &tmp.palette.menuBackground) ||
        !hsui_load_color_token(p, fam, app, acc, "labelColor", &tmp.palette.label) ||
        !hsui_load_color_token(p, fam, app, acc, "secondaryLabelColor",
                               &tmp.palette.secondaryLabel) ||
        !hsui_load_color_token(p, fam, app, acc, "tertiaryLabelColor",
                               &tmp.palette.tertiaryLabel) ||
        !hsui_load_color_token(p, fam, app, acc, "separatorColor", &tmp.palette.separator) ||
        !hsui_load_color_token(p, fam, app, acc, "controlAccentColor", &tmp.palette.accent) ||
        !hsui_load_color_token(p, fam, app, acc, "selectedContentBackgroundColor",
                               &tmp.palette.selectedContentBackground) ||
        !hsui_load_color_token(p, fam, app, acc, "unemphasizedSelectedContentBackgroundColor",
                               &tmp.palette.unemphasizedSelectedContentBackground) ||
        !hsui_load_color_token(p, fam, app, acc, "keyboardFocusIndicatorColor",
                               &tmp.palette.keyboardFocusIndicator) ||
        !hsui_load_color_token(p, fam, app, acc, "linkColor", &tmp.palette.link) ||
        !hsui_load_color_token(p, fam, app, acc, "systemRedColor", &tmp.palette.systemRed) ||
        !hsui_load_color_token(p, fam, app, acc, "systemOrangeColor", &tmp.palette.systemOrange) ||
        !hsui_load_color_token(p, fam, app, acc, "systemGreenColor", &tmp.palette.systemGreen) ||
        !hsui_load_color_token(p, fam, app, acc, "systemBlueColor", &tmp.palette.systemBlue)) {
        return false;
    }

    double tr = 0.0, tg = 0.0, tb = 0.0, ta = 0.0;
    if (!p->getAccentColor || !p->getAccentColor(acc, app, false, &tr, &tg, &tb, &ta, p->ctx)) {
        fprintf(stderr, "HSUITheme: failed to load CoreUI accent text color\n");
        return false;
    }
    tmp.palette.accentText = hsui_make_color(tr, tg, tb, ta);

    /* Load all scalar metrics strictly from CoreUI. */
    if (!hsui_load_metric_token(p, fam, "windowCornerRadius", &tmp.metrics.windowCornerRadius) ||
        !hsui_load_metric_token(p, fam, "controlCornerRadius", &tmp.metrics.controlCornerRadius) ||
        !hsui_load_metric_token(p, fam, "cardCornerRadius", &tmp.metrics.cardCornerRadius) ||
        !hsui_load_metric_token(p, fam, "menuCornerRadius", &tmp.metrics.menuCornerRadius) ||
        !hsui_load_metric_token(p, fam, "spacingUnit", &tmp.metrics.spacingUnit) ||
        !hsui_load_metric_token(p, fam, "cardInset", &tmp.metrics.cardInset) ||
        !hsui_load_metric_token(p, fam, "borderWidth", &tmp.metrics.borderWidth) ||
        !hsui_load_metric_token(p, fam, "classicBevelStrength",
                                &tmp.metrics.classicBevelStrength) ||
        !hsui_load_metric_token(p, fam, "ambientShadowRadius", &tmp.metrics.ambientShadowRadius) ||
        !hsui_load_metric_token(p, fam, "contactShadowRadius", &tmp.metrics.contactShadowRadius) ||
        !hsui_load_metric_token(p, fam, "titlebarFontSize", &tmp.metrics.titlebarFontSize) ||
        !hsui_load_metric_token(p, fam, "bodyFontSize", &tmp.metrics.bodyFontSize) ||
        !hsui_load_metric_token(p, fam, "captionFontSize", &tmp.metrics.captionFontSize)) {
        return false;
    }

    tmp.valid = true;
    *outTheme = tmp;
    return true;
}

bool HSUIThemeLoadFor(CUIHarmonyThemeFamily family, CUIHarmonyAppearance appearance,
                      CUIHarmonyAccent accent, bool backdropBlurOptIn, bool reduceMotion,
                      HSUITheme *outTheme) {
    HSUIThemePreferences prefs;
    prefs.family = family;
    prefs.appearance = appearance;
    prefs.accent = accent;
    prefs.backdropBlurEnabled = backdropBlurOptIn;
    prefs.reduceMotion = reduceMotion;
    return HSUIThemeLoadWithProvider(&prefs, NULL, outTheme);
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
