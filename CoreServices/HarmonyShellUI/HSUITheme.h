/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef EDEN_HSUI_THEME_H
#define EDEN_HSUI_THEME_H

#include <CoreUI/HarmonyTheme.h>
#include <dispatch/dispatch.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Notification topic posted when Harmony theme family, accent, appearance,
 * contrast, or blur preferences change.
 */
#define HSUI_THEME_CHANGED_NOTIFICATION "org.edenos.harmony.themeChanged"

/*
 * Straight-alpha RGBA color loaded live from CoreUI HarmonyTheme.car.
 * All components in [0.0, 1.0] (and pre-quantized 8-bit equivalents).
 */
typedef struct HSUIColor {
    double r;
    double g;
    double b;
    double a;
    uint8_t r8;
    uint8_t g8;
    uint8_t b8;
    uint8_t a8;
} HSUIColor;

/* Semantic palette populated strictly from CoreUI tokens (no hardcoded colors). */
typedef struct HSUIThemePalette {
    HSUIColor windowBackground;
    HSUIColor underPageBackground;
    HSUIColor controlBackground;
    HSUIColor titlebarBackground;
    HSUIColor titlebarBottom;
    HSUIColor menuBackground;

    HSUIColor label;
    HSUIColor secondaryLabel;
    HSUIColor tertiaryLabel;
    HSUIColor separator;

    HSUIColor accent;
    HSUIColor accentText;
    HSUIColor selectedContentBackground;
    HSUIColor unemphasizedSelectedContentBackground;
    HSUIColor keyboardFocusIndicator;
    HSUIColor link;

    HSUIColor systemRed;
    HSUIColor systemOrange;
    HSUIColor systemGreen;
    HSUIColor systemBlue;

    HSUIColor sidebarBackground;
    HSUIColor controlButtonTop;
    HSUIColor controlButtonBottom;
    HSUIColor controlButtonBorder;
    HSUIColor controlButtonAccentTop;
    HSUIColor controlButtonAccentBottom;
    HSUIColor controlButtonAccentBorder;
    HSUIColor controlFocusGlowInner;
    HSUIColor controlFocusGlowOuter;
    HSUIColor menuSelectionTop;
    HSUIColor menuSelectionBottom;
    HSUIColor menuBarTop;
    HSUIColor menuBarBottom;
    HSUIColor menuBarSeparator;
    HSUIColor menuBarCrown;
    HSUIColor menuBarShadow;
    HSUIColor menuBarSelectionTop;
    HSUIColor menuBarSelectionBottom;
    HSUIColor menuBarSelectionText;
    HSUIColor menuBarSelectionBorderTop;
    HSUIColor menuBarSelectionBorderBottom;
    HSUIColor menuBarTextEmboss;
    HSUIColor controlSwitchOffTrackTop;
    HSUIColor controlSwitchThumbTop;
} HSUIThemePalette;

/* Scalar metrics populated strictly from CoreUI HarmonyTheme.car. */
typedef struct HSUIThemeMetrics {
    double windowCornerRadius;
    double controlCornerRadius;
    double cardCornerRadius;
    double menuCornerRadius;
    double menuSurfaceCornerRadius;
    double popoverCornerRadius;
    double dockCornerRadius;
    double tooltipCornerRadius;
    double dockTooltipCornerRadius;
    double stackCornerRadius;
    double titlebarHeight;
    double menuBarHeight;
    double menuBarSelectionRadius;
    double menuBarSelectionInsetY;
    double spacingUnit;
    double cardInset;
    double borderWidth;
    double bevelStrength;
    double ambientShadowRadius;
    double contactShadowRadius;
    double titlebarFontSize;
    double bodyFontSize;
    double captionFontSize;
    double dockEdgeMargin;
    double dockOuterPad;
    double dockPillExtraCross;
    double dockBaselineInset;
    double dockBorderAlphaLight;
    double dockBorderAlphaDark;
} HSUIThemeMetrics;

/* Part style identifiers loaded from the active theme file. */
typedef struct HSUIThemeStyles {
    char dockShape[CUI_HARMONY_STYLE_NAME_MAX];
    char dockIndicator[CUI_HARMONY_STYLE_NAME_MAX];
    char dockReflection[CUI_HARMONY_STYLE_NAME_MAX];
    char dockSeparator[CUI_HARMONY_STYLE_NAME_MAX];
    char dockTooltip[CUI_HARMONY_STYLE_NAME_MAX];
    char dockBadge[CUI_HARMONY_STYLE_NAME_MAX];
    char menuStyle[CUI_HARMONY_STYLE_NAME_MAX];
    char menuBarStyle[CUI_HARMONY_STYLE_NAME_MAX];
    char popoverStyle[CUI_HARMONY_STYLE_NAME_MAX];
    char buttonStyle[CUI_HARMONY_STYLE_NAME_MAX];
    char tooltipStyle[CUI_HARMONY_STYLE_NAME_MAX];
    char windowStyle[CUI_HARMONY_STYLE_NAME_MAX];
} HSUIThemeStyles;

/* User preference snapshot driving live theme resolution. */
typedef struct HSUIThemePreferences {
    char themeId[CUI_HARMONY_THEME_ID_MAX];
    CUIHarmonyThemeFamily family;
    CUIHarmonyAppearance appearance;
    CUIHarmonyAccent accent;
    bool backdropBlurEnabled; /* Strictly false by default (opt-in only). */
    bool reduceMotion;
} HSUIThemePreferences;

/* Immutable snapshot of resolved live theme tokens and metrics. */
typedef struct HSUITheme {
    bool valid;
    char themeId[CUI_HARMONY_THEME_ID_MAX];
    char themeName[CUI_HARMONY_THEME_NAME_MAX];
    CUIHarmonyThemeFamily family;
    CUIHarmonyAppearance appearance;
    CUIHarmonyAccent accent;
    bool dark;
    bool highContrast;
    bool backdropBlurEnabled;
    bool reduceMotion;
    HSUIThemePalette palette;
    HSUIThemeMetrics metrics;
    HSUIThemeStyles styles;
} HSUITheme;

/*
 * Optional token-lookup provider used by HSUIThemeLoadWithProvider (defaults to
 * live CoreUI CUIHarmonyThemeCopyColor / GetAccentColor / GetMetric). Exposed
 * so unit tests can verify refresh-failure recovery deterministically.
 */
typedef struct HSUIThemeTokenProvider {
    bool (*copyColor)(CUIHarmonyThemeFamily family, CUIHarmonyAppearance appearance,
                      CUIHarmonyAccent accent, const char *tokenName, double *outR, double *outG,
                      double *outB, double *outA, void *ctx);
    bool (*getAccentColor)(CUIHarmonyAccent accent, CUIHarmonyAppearance appearance, bool isFill,
                           double *outR, double *outG, double *outB, double *outA, void *ctx);
    bool (*getMetric)(CUIHarmonyThemeFamily family, const char *metricName, double *outValue,
                      void *ctx);
    bool (*supportsClassicBevel)(CUIHarmonyThemeFamily family, void *ctx);
    bool (*defaultBackdropBlur)(void *ctx);
    void *ctx;
} HSUIThemeTokenProvider;

/* Optional preference reader hook for HSUIThemeObserver (NULL = live system prefs). */
typedef bool (*HSUIThemePrefReaderFn)(HSUIThemePreferences *outPrefs, void *ctx);

/*
 * Theme-change callback.
 * Queue contract: ALL callbacks registered with HSUIThemeObserver run strictly
 * on the single dispatch_queue_t supplied to HSUIThemeObserverCreate().
 */
typedef void (*HSUIThemeChangedCallback)(const HSUITheme *theme, void *ctx);

typedef struct HSUIThemeObserver HSUIThemeObserver;

/* Return a copy of c with its alpha replaced (clamped to [0.0, 1.0]). */
HSUIColor HSUIColorWithAlpha(HSUIColor c, double alpha);

/*
 * Choose the higher-contrast semantic ink color from theme->palette for drawing
 * text or glyphs over the given background color (never hardcodes RGB values).
 */
HSUIColor HSUIThemeContrastingInk(const HSUITheme *theme, HSUIColor background);

/*
 * Compute the semantic top-highlight and bottom-shadow colors for raised bevels
 * from theme->palette and theme->metrics.bevelStrength.
 */
void HSUIThemeGetBevelColors(const HSUITheme *theme, HSUIColor *outTopHighlight,
                             HSUIColor *outBottomShadow);
void HSUIThemeGetClassicBevelColors(const HSUITheme *theme, HSUIColor *outTopHighlight,
                                    HSUIColor *outBottomShadow);

/* Resolve surface corner radius in logical points strictly from theme metrics. */
static inline double HSUIThemeCornerRadiusForSurface(const HSUITheme *theme, uint32_t surfaceKind) {
    if (!theme || !theme->valid) {
        switch (surfaceKind) {
        case 0u: /* HM_SHELL_SURFACE_DOCK */
            return 21.0;
        case 2u: /* HM_SHELL_SURFACE_MENU */
            return 9.0;
        case 3u: /* HM_SHELL_SURFACE_TOOLTIP */
            return 8.0;
        case 4u: /* HM_SHELL_SURFACE_STACK */
        case 1u: /* HM_SHELL_SURFACE_POPOVER */
        default:
            return 12.0;
        }
    }
    switch (surfaceKind) {
    case 0u: /* HM_SHELL_SURFACE_DOCK */
        return theme->metrics.dockCornerRadius > 0.0 ? theme->metrics.dockCornerRadius : 21.0;
    case 2u: /* HM_SHELL_SURFACE_MENU */
        return theme->metrics.menuSurfaceCornerRadius > 0.0 ? theme->metrics.menuSurfaceCornerRadius
                                                            : theme->metrics.menuCornerRadius;
    case 3u: /* HM_SHELL_SURFACE_TOOLTIP */
        return theme->metrics.tooltipCornerRadius > 0.0 ? theme->metrics.tooltipCornerRadius : 8.0;
    case 4u: /* HM_SHELL_SURFACE_STACK */
        return theme->metrics.stackCornerRadius > 0.0 ? theme->metrics.stackCornerRadius
                                                      : theme->metrics.popoverCornerRadius;
    case 1u: /* HM_SHELL_SURFACE_POPOVER */
    default:
        return theme->metrics.popoverCornerRadius > 0.0 ? theme->metrics.popoverCornerRadius : 12.0;
    }
}

/* Populate a valid HSUITheme from the built-in Modern fallback when live load fails. */
bool HSUIThemeLoadFallback(HSUITheme *outTheme, bool dark, bool backdropBlurOptIn);

/* Load a theme snapshot from live CoreUI by theme id ("modern", "classic", or custom). */
bool HSUIThemeLoadForId(const char *themeId, CUIHarmonyAppearance appearance,
                        CUIHarmonyAccent accent, bool backdropBlurOptIn, bool reduceMotion,
                        HSUITheme *outTheme);

/*
 * Read current system Harmony preferences (SkyLight + org.edenos.Harmony prefs).
 * Always initializes backdropBlurEnabled to false unless explicitly opted in.
 */
bool HSUIThemeReadSystemPreferences(HSUIThemePreferences *outPrefs);

/*
 * Load a theme snapshot from live CoreUI for the specified family, appearance,
 * accent, and opt-in flags.
 *
 * Failure contract: if CoreUI cannot load the catalog or any required token or
 * metric is missing, logs an error, leaves *outTheme untouched (preserving any
 * prior valid theme), and returns false.
 */
bool HSUIThemeLoadFor(CUIHarmonyThemeFamily family, CUIHarmonyAppearance appearance,
                      CUIHarmonyAccent accent, bool backdropBlurOptIn, bool reduceMotion,
                      HSUITheme *outTheme);

/*
 * Load a theme snapshot using a custom token provider (NULL = live CoreUI).
 * Same failure contract as HSUIThemeLoadFor().
 */
bool HSUIThemeLoadWithProvider(const HSUIThemePreferences *prefs,
                               const HSUIThemeTokenProvider *provider, HSUITheme *outTheme);

/* Load a theme snapshot from current system preferences via live CoreUI. */
bool HSUIThemeLoadCurrent(HSUITheme *outTheme);

/*
 * Create an event-driven theme observer subscribed to
 * HSUI_THEME_CHANGED_NOTIFICATION via notify_register_dispatch (zero polling).
 *
 * Queue contract: `queue` MUST be non-NULL. All invocations of `callback`
 * (including manual refresh notifications) execute strictly on `queue`.
 *
 * Failure contract: if initial theme load fails, returns NULL (never produces
 * an empty palette). If a subsequent refresh fails, logs an error, preserves
 * the last valid theme, and does not invoke `callback` with an invalid theme.
 */
HSUIThemeObserver *HSUIThemeObserverCreate(dispatch_queue_t queue,
                                           HSUIThemeChangedCallback callback, void *ctx);

/*
 * Extended constructor allowing custom preference reader and token provider
 * (both optional; pass NULL to use live system/CoreUI defaults).
 * If `registerNotifyd` is false, caller drives refreshes via
 * HSUIThemeObserverRefreshNow() (useful for isolated unit tests).
 */
HSUIThemeObserver *
HSUIThemeObserverCreateWithHooks(dispatch_queue_t queue, HSUIThemeChangedCallback callback,
                                 void *ctx, HSUIThemePrefReaderFn prefReader, void *prefReaderCtx,
                                 const HSUIThemeTokenProvider *provider, bool registerNotifyd);

/*
 * Copy the last valid theme snapshot into *outTheme.
 * Returns false only if observer is NULL or has never loaded a valid theme.
 */
bool HSUIThemeObserverGetCurrent(HSUIThemeObserver *observer, HSUITheme *outTheme);

/*
 * Trigger a refresh on the observer's queue. Safe to call both off-queue and
 * on the observer's queue (including from inside the theme callback). When
 * called on the observer's queue it runs inline and invokes the theme callback
 * synchronously, so a callback that calls RefreshNow must guard against
 * unconditional recursion.
 * Returns true if the refresh succeeded, false if it failed (in which case the
 * last valid theme is kept intact and an error is logged).
 */
bool HSUIThemeObserverRefreshNow(HSUIThemeObserver *observer);

/*
 * Cancel notifyd subscription and release the observer (and its retained queue).
 * Safe to call both off-queue and on the observer's queue (including from
 * inside the theme callback). Marks the observer inactive immediately so no
 * new callbacks start, and defers final release onto the observer's queue.
 * When called off the observer's queue, a callback already running on that
 * queue may still finish, so `ctx` must stay valid until the queue has
 * drained. Safe on NULL.
 */
void HSUIThemeObserverDestroy(HSUIThemeObserver *observer);

#ifdef __cplusplus
}
#endif

#endif /* EDEN_HSUI_THEME_H */
