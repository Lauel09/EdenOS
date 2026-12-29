/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HarmonyTheme.h -- EdenOS Harmony Design System theme registry and token engine.
 *
 * Loads HarmonyTheme.car (HTHM v2) from:
 *   /System/Library/CoreServices/SystemAppearance.bundle/Contents/Resources/HarmonyTheme.car
 * (or EDEN_HARMONY_THEME_PATH when set for testing).
 *
 * Falls back to the build-time generated built-in Modern theme blob if the
 * catalog is missing, has a wrong version, or is corrupt.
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

#define CUI_HARMONY_THEME_ID_MAX 64u
#define CUI_HARMONY_THEME_NAME_MAX 64u
#define CUI_HARMONY_STYLE_NAME_MAX 64u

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

typedef enum CUIHarmonyMaterialId {
    CUIHarmonyMaterialTitlebar     = 1,
    CUIHarmonyMaterialMenu         = 2,
    CUIHarmonyMaterialPopover      = 3,
    CUIHarmonyMaterialSidebar      = 4,
    CUIHarmonyMaterialHudWindow    = 5,
    CUIHarmonyMaterialDock         = 6,
    CUIHarmonyMaterialFullscreenUI = 7
} CUIHarmonyMaterialId;

typedef struct CUIHarmonyMaterial {
    uint32_t materialId;
    float blurRadius;
    float saturation;
    float cornerRadius;
    float lightR;
    float lightG;
    float lightB;
    float lightAlpha;
    float darkR;
    float darkG;
    float darkB;
    float darkAlpha;
} CUIHarmonyMaterial;

/* ---- Theme Registry & ID-Based API ---- */

/* Number of valid installed themes in the loaded catalog (always >= 1). */
CUI_THEME_EXTERN uint32_t CUIHarmonyThemeGetThemeCount(void);

/* Query theme metadata by index in [0, CUIHarmonyThemeGetThemeCount()). */
CUI_THEME_EXTERN bool CUIHarmonyThemeGetThemeInfo(uint32_t index,
                                                  char * _Nullable outId,
                                                  size_t idCap,
                                                  char * _Nullable outName,
                                                  size_t nameCap);

/* Returns true iff a valid theme with the given id exists in the registry. */
CUI_THEME_EXTERN bool CUIHarmonyThemeExists(const char * _Nullable themeId);

/* Resolve a requested theme id (accepting legacy "Modern"/"Classic" case-insensitively).
 * If missing or invalid, logs one line and writes "modern" into outResolvedId.
 * Returns true if the requested id matched directly, false if fallback occurred. */
CUI_THEME_EXTERN bool CUIHarmonyThemeResolveId(const char * _Nullable requestedId,
                                               char * _Nonnull outResolvedId,
                                               size_t outCap);

/* Map legacy CUIHarmonyThemeFamily enum to canonical theme id ("modern"/"classic"). */
CUI_THEME_EXTERN const char * _Nonnull CUIHarmonyThemeIdFromLegacyFamily(
    CUIHarmonyThemeFamily family);

/* Map theme id to legacy CUIHarmonyThemeFamily (returns Modern for custom themes). */
CUI_THEME_EXTERN CUIHarmonyThemeFamily CUIHarmonyThemeLegacyFamilyFromId(
    const char * _Nullable themeId);

/* Look up a semantic RGBA color token (in [0.0, 1.0]) by theme id. */
CUI_THEME_EXTERN bool CUIHarmonyThemeCopyColorForId(const char * _Nullable themeId,
                                                    CUIHarmonyAppearance appearance,
                                                    CUIHarmonyAccent accent,
                                                    const char * _Nonnull tokenName,
                                                    double * _Nullable outR,
                                                    double * _Nullable outG,
                                                    double * _Nullable outB,
                                                    double * _Nullable outA);

/* Look up a scalar geometry/shadow/motion metric by theme id. */
CUI_THEME_EXTERN bool CUIHarmonyThemeGetMetricForId(const char * _Nullable themeId,
                                                    const char * _Nonnull metricName,
                                                    double * _Nonnull outValue);

/* Look up a part style identifier (e.g. "dock.shape" -> "pill" | "shelf") by theme id. */
CUI_THEME_EXTERN bool CUIHarmonyThemeGetStyleForId(const char * _Nullable themeId,
                                                   const char * _Nonnull partName,
                                                   char * _Nonnull outStyle,
                                                   size_t outCap);

/* Returns true iff the theme declares support for optionName (e.g. "accent", "backdropBlur"). */
CUI_THEME_EXTERN bool CUIHarmonyThemeSupportsOptionForId(const char * _Nullable themeId,
                                                         const char * _Nonnull optionName);

/* Look up a SkyLight backdrop material specification by theme id and material id (1..7). */
CUI_THEME_EXTERN bool CUIHarmonyThemeGetMaterialForId(const char * _Nullable themeId,
                                                      uint32_t materialId,
                                                      CUIHarmonyMaterial * _Nonnull outMaterial);

/* Returns whether backdrop blur is enabled by default for themeId. */
CUI_THEME_EXTERN bool CUIHarmonyThemeDefaultBackdropBlurForId(const char * _Nullable themeId);

/* Returns a newly retained CGColorRef for the semantic token by theme id. */
CUI_THEME_EXTERN CGColorRef _Nullable CUIHarmonyThemeCreateCGColorForId(
    const char * _Nullable themeId,
    CUIHarmonyAppearance appearance,
    CUIHarmonyAccent accent,
    const char * _Nonnull tokenName);

/* Reload catalog from EDEN_HARMONY_THEME_PATH / default path (for unit tests). */
CUI_THEME_EXTERN void CUIHarmonyThemeReloadForTesting(void);

/* ---- Legacy Family-Based Wrappers (kept for ABI compatibility) ---- */

CUI_THEME_EXTERN bool CUIHarmonyThemeCopyColor(CUIHarmonyThemeFamily family,
                                               CUIHarmonyAppearance appearance,
                                               CUIHarmonyAccent accent,
                                               const char * _Nonnull tokenName,
                                               double * _Nullable outR,
                                               double * _Nullable outG,
                                               double * _Nullable outB,
                                               double * _Nullable outA);

CUI_THEME_EXTERN bool CUIHarmonyThemeGetAccentColor(CUIHarmonyAccent accent,
                                                    CUIHarmonyAppearance appearance,
                                                    bool isFill,
                                                    double * _Nullable outR,
                                                    double * _Nullable outG,
                                                    double * _Nullable outB,
                                                    double * _Nullable outA);

CUI_THEME_EXTERN bool CUIHarmonyThemeGetMetric(CUIHarmonyThemeFamily family,
                                               const char * _Nonnull metricName,
                                               double * _Nonnull outValue);

CUI_THEME_EXTERN bool CUIHarmonyThemeSupportsClassicBevel(CUIHarmonyThemeFamily family);

CUI_THEME_EXTERN bool CUIHarmonyThemeDefaultBackdropBlur(void);

CUI_THEME_EXTERN uint32_t CUIHarmonyThemeGetTokenCount(void);

CUI_THEME_EXTERN uint32_t CUIHarmonyThemeGetMetricCount(void);

CUI_THEME_EXTERN uint32_t CUIHarmonyThemeGetAccentCount(void);

CUI_THEME_EXTERN CGColorRef _Nullable CUIHarmonyThemeCreateCGColor(CUIHarmonyThemeFamily family,
                                                                   CUIHarmonyAppearance appearance,
                                                                   CUIHarmonyAccent accent,
                                                                   const char * _Nonnull tokenName);

#endif /* EDEN_COREUI_HARMONY_THEME_H */
