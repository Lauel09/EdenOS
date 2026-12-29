/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef SUI_APPEARANCE_POPOVER_H
#define SUI_APPEARANCE_POPOVER_H

#include "SUIPopoverHost.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SUI_APPEARANCE_POPOVER_WIDTH_PT 272.0
#define SUI_APPEAR_MAX_THEMES 8u

typedef enum SUIAppearanceTarget {
    SUI_APPEAR_TARGET_NONE = -1,
    SUI_APPEAR_TARGET_LIGHT = 0,
    SUI_APPEAR_TARGET_DARK = 1,
    SUI_APPEAR_TARGET_MODERN = 2,
    SUI_APPEAR_TARGET_CLASSIC = 3,
    SUI_APPEAR_TARGET_BLUR = 4,
    SUI_APPEAR_TARGET_SETTINGS = 5,
    SUI_APPEAR_TARGET_COUNT = 6,
    SUI_APPEAR_TARGET_THEME_BASE = 100
} SUIAppearanceTarget;

/*
 * Injectable appearance backend vtable. NULL fields fall back to live
 * SystemUIServer Harmony preferences + SkyLight + System Settings.
 */
typedef struct SUIAppearanceBackendOps {
    void *ctx;
    void (*getState)(void *ctx, bool *outDark, uint32_t *outFamily, bool *outBlur);
    void (*setDarkMode)(void *ctx, bool dark);
    void (*setThemeFamily)(void *ctx, uint32_t family);
    void (*setThemeId)(void *ctx, const char *themeId);
    void (*setBackdropBlur)(void *ctx, bool enabled);
    void (*openAppearanceSettings)(void *ctx);
} SUIAppearanceBackendOps;

typedef struct SUIAppearancePopoverConfig {
    const SUIAppearanceBackendOps *backend; /* NULL = live Harmony prefs */
    bool initialDark;
    uint32_t initialFamily; /* CUIHarmonyThemeFamilyModern / Classic */
    bool initialBlur;       /* MUST default to false (opt-in only) */
} SUIAppearancePopoverConfig;

/*
 * Single-pass layout result shared between drawing and hit-testing.
 * Every card, switch, and footer row's drawn rect and hit rect come from here.
 */
typedef struct SUIAppearanceLayout {
    bool valid;
    double widthPt;
    double totalHeightPt;
    double cornerRadiusPt;
    double paddingXPt;
    double paddingYPt;

    HSUIRectPt headerRectPt;
    double headerSepYPt;

    HSUIRectPt modeCards[2]; /* [0] = Light, [1] = Dark */
    HSUIRectPt styleHeaderPt;
    HSUIRectPt styleCards[2]; /* [0] = Modern, [1] = Classic (aliases of themeCards[0..1]) */
    uint32_t themeCount;
    char themeIds[SUI_APPEAR_MAX_THEMES][CUI_HARMONY_THEME_ID_MAX];
    char themeNames[SUI_APPEAR_MAX_THEMES][CUI_HARMONY_THEME_NAME_MAX];
    HSUIRectPt themeCards[SUI_APPEAR_MAX_THEMES];

    bool showBlurOption;
    double blurSepYPt;
    HSUIRectPt blurRowRectPt;
    HSUIRectPt blurSwitchRectPt;

    double footerSepYPt;
    HSUIRectPt settingsRowRectPt;

    /* Unified hit-test table indexed by SUIAppearanceTarget. */
    HSUIRectPt targetRectsPt[SUI_APPEAR_TARGET_COUNT];
} SUIAppearanceLayout;

typedef struct SUIAppearancePopover SUIAppearancePopover;

SUIAppearancePopover *SUIAppearancePopoverCreate(const SUIAppearancePopoverConfig *config);
void SUIAppearancePopoverDestroy(SUIAppearancePopover *popover);

SUIPopoverProvider SUIAppearancePopoverMakeProvider(SUIAppearancePopover *popover);

/* State & layout inspection (for unit tests and offscreen render harness). */
bool SUIAppearancePopoverIsDark(const SUIAppearancePopover *popover);
uint32_t SUIAppearancePopoverGetFamily(const SUIAppearancePopover *popover);
bool SUIAppearancePopoverIsBackdropBlurEnabled(const SUIAppearancePopover *popover);
bool SUIAppearancePopoverGetLastLayout(const SUIAppearancePopover *popover,
                                       SUIAppearanceLayout *outLayout);

#ifdef __cplusplus
}
#endif

#endif /* SUI_APPEARANCE_POPOVER_H */
