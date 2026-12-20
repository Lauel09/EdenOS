/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HarmonyTheme.h -- EdenOS Harmony Design System dual-theme token engine.
 *
 * Loads HarmonyTheme.car from:
 *   /System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car
 * (or EDEN_HARMONY_THEME_PATH when set for testing).
 *
 * Supports:
 *   - Theme families: Harmony Modern (default), Harmony Classic
 *   - Appearances:    Light, Dark, HighContrastLight, HighContrastDark
 *   - 6 Eden Accents: Teal (default), Sage, Amber, Terracotta, Indigo, Graphite
 */

#ifndef EDEN_COREUI_HARMONY_THEME_H
#define EDEN_COREUI_HARMONY_THEME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __OBJC__
#import <CoreGraphics/CGColor.h>
#else
typedef struct CGColor *CGColorRef;
#endif

#if defined(__cplusplus)
#define CUI_THEME_EXTERN extern "C" __attribute__((visibility("default")))
#else
#define CUI_THEME_EXTERN extern __attribute__((visibility("default")))
#endif

typedef enum CUIHarmonyThemeFamily {
    CUIHarmonyThemeFamilyModern  = 0,
    CUIHarmonyThemeFamilyClassic = 1
} CUIHarmonyThemeFamily;

typedef enum CUIHarmonyAppearance {
    CUIHarmonyAppearanceLight             = 0,
    CUIHarmonyAppearanceDark              = 1,
    CUIHarmonyAppearanceHighContrastLight = 2,
    CUIHarmonyAppearanceHighContrastDark  = 3
} CUIHarmonyAppearance;

typedef enum CUIHarmonyAccent {
    CUIHarmonyAccentTeal       = 0, /* #0F766E (default) */
    CUIHarmonyAccentSage       = 1, /* #4D7C0F */
    CUIHarmonyAccentAmber      = 2, /* #B45309 */
    CUIHarmonyAccentTerracotta = 3, /* #C2410C */
    CUIHarmonyAccentIndigo     = 4, /* #4338CA */
    CUIHarmonyAccentGraphite   = 5  /* #475569 */
} CUIHarmonyAccent;

/* Look up a semantic RGBA color token (in [0.0, 1.0]) for the given theme family,
 * appearance, and user-selected accent. For accent-driven tokens
 * ("controlAccentColor", "selectedContentBackgroundColor",
 *  "keyboardFocusIndicatorColor", "linkColor"), the selected accent is applied.
 * Returns true if the token exists. */
CUI_THEME_EXTERN bool CUIHarmonyThemeCopyColor(CUIHarmonyThemeFamily family,
                                               CUIHarmonyAppearance appearance,
                                               CUIHarmonyAccent accent,
                                               const char * _Nonnull tokenName,
                                               double * _Nullable outR,
                                               double * _Nullable outG,
                                               double * _Nullable outB,
                                               double * _Nullable outA);

/* Look up a named Eden accent color (fill or text variant) for an appearance. */
CUI_THEME_EXTERN bool CUIHarmonyThemeGetAccentColor(CUIHarmonyAccent accent,
                                                    CUIHarmonyAppearance appearance,
                                                    bool isFill,
                                                    double * _Nullable outR,
                                                    double * _Nullable outG,
                                                    double * _Nullable outB,
                                                    double * _Nullable outA);

/* Look up a scalar geometry/motion metric for a theme family (e.g. "windowCornerRadius",
 * "controlCornerRadius", "borderWidth", "bevelDepth", "defaultBackdropBlur"). */
CUI_THEME_EXTERN bool CUIHarmonyThemeGetMetric(CUIHarmonyThemeFamily family,
                                               const char * _Nonnull metricName,
                                               double * _Nonnull outValue);

/* Returns true iff the theme family renders dimensional bevels (Harmony Classic). */
CUI_THEME_EXTERN bool CUIHarmonyThemeSupportsClassicBevel(CUIHarmonyThemeFamily family);

/* Returns whether backdrop blur is enabled by default (always false on Harmony). */
CUI_THEME_EXTERN bool CUIHarmonyThemeDefaultBackdropBlur(void);

/* Returns the number of loaded color tokens (0 if catalog failed to load). */
CUI_THEME_EXTERN uint32_t CUIHarmonyThemeGetTokenCount(void);

/* Returns the number of loaded metric tokens. */
CUI_THEME_EXTERN uint32_t CUIHarmonyThemeGetMetricCount(void);

/* Returns the number of loaded accent definitions (expected: 6). */
CUI_THEME_EXTERN uint32_t CUIHarmonyThemeGetAccentCount(void);

/* Returns a newly retained CGColorRef for the semantic token (caller releases via CGColorRelease). */
CUI_THEME_EXTERN CGColorRef _Nullable CUIHarmonyThemeCreateCGColor(CUIHarmonyThemeFamily family,
                                                                   CUIHarmonyAppearance appearance,
                                                                   CUIHarmonyAccent accent,
                                                                   const char * _Nonnull tokenName);

#endif /* EDEN_COREUI_HARMONY_THEME_H */
