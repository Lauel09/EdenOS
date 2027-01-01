/* SPDX-License-Identifier: MPL-2.0
 * SLBackdropBlur.c -- SkyLightServer real separable backdrop blur, vibrancy,
 * two-layer soft window shadows, AA SDF rounded corners, and 1px specular
 * inner rim rendering engine (Phase 7 P7-VF1).
 */
#include "SLBackdropBlur.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
#if defined(SL_USE_COREUI_THEME)
#include <CoreUI/HarmonyTheme.h>
#endif
#define EDEN_HARMONY_FALLBACK_SL_DATA 1
#if defined(__has_include) && __has_include("HarmonyThemeFallback.h")
#include "HarmonyThemeFallback.h"
#elif defined(__has_include) && __has_include("../../../build/generated/HarmonyThemeFallback.h")
#include "../../../build/generated/HarmonyThemeFallback.h"
#else
#include "HarmonyThemeFallback.h"
#endif

/* -------------------------------------------------------------------------
 * Data-driven Harmony theme cache loaded once per theme change from CoreUI.
 * Zero per-frame lookups, zero polling, zero theme-family branches.
 * ------------------------------------------------------------------------- */

static sl_harmony_theme_data_t g_theme_data;
static int g_theme_data_init = 0;
static int g_bd_glass_level = 0; /* 0 = Clear, 1 = Frosted, 2 = Tinted */

#if defined(SL_USE_COREUI_THEME)
static uint8_t sl_col_u8(double v) {
    if (v <= 0.0)
        return 0;
    if (v >= 1.0)
        return 255;
    return (uint8_t)(v * 255.0 + 0.5);
}
#endif

static void sl_backdrop_init_fallback_theme_data(sl_harmony_theme_data_t *td, int high_contrast) {
    memset(td, 0, sizeof(*td));
    snprintf(td->theme_id, sizeof(td->theme_id), "modern");
    td->high_contrast = high_contrast ? 1 : 0;
    td->supports_backdrop_blur = HARMONY_FALLBACK_SUPPORTS_BLUR;
    td->window_controls_glossy = HARMONY_FALLBACK_WINDOW_CONTROLS_GLOSSY;
    td->window_style_classic = HARMONY_FALLBACK_WINDOW_STYLE_CLASSIC;
    td->window_corner_radius_pt = HARMONY_FALLBACK_WIN_CORNER_RADIUS;
    td->bevel_strength = HARMONY_FALLBACK_BEVEL_STRENGTH;
    td->hud_corner_radius_pt = 16.0f;
    td->hud_sel_radius_pt = 13.0f;
    td->rim_contrast_boost = high_contrast ? 1.35f : 1.0f;
    td->glass_tinted_lift = HARMONY_FALLBACK_GLASS_TINTED_LIFT;
    td->no_blur_tint_alpha[0] = 0.96f;
    td->no_blur_tint_alpha[1] = 0.95f;

    td->materials[SL_BACKDROP_MATERIAL_TITLEBAR] =
        (sl_backdrop_preset_t)HARMONY_FALLBACK_MAT_1_INIT;
    td->materials[SL_BACKDROP_MATERIAL_MENU] = (sl_backdrop_preset_t)HARMONY_FALLBACK_MAT_2_INIT;
    td->materials[SL_BACKDROP_MATERIAL_POPOVER] = (sl_backdrop_preset_t)HARMONY_FALLBACK_MAT_3_INIT;
    td->materials[SL_BACKDROP_MATERIAL_SIDEBAR] = (sl_backdrop_preset_t)HARMONY_FALLBACK_MAT_4_INIT;
    td->materials[SL_BACKDROP_MATERIAL_HUD_WINDOW] =
        (sl_backdrop_preset_t)HARMONY_FALLBACK_MAT_5_INIT;
    td->materials[SL_BACKDROP_MATERIAL_DOCK] = (sl_backdrop_preset_t)HARMONY_FALLBACK_MAT_6_INIT;
    td->materials[SL_BACKDROP_MATERIAL_FULLSCREEN_UI] =
        (sl_backdrop_preset_t)HARMONY_FALLBACK_MAT_7_INIT;
    td->materials[SL_BACKDROP_MATERIAL_MENUBAR] = (sl_backdrop_preset_t)HARMONY_FALLBACK_MAT_8_INIT;

    static const uint8_t kLightTopFoc[3] = HARMONY_FALLBACK_LIGHT_TB_TOP_FOC;
    static const uint8_t kLightBotFoc[3] = HARMONY_FALLBACK_LIGHT_TB_BOT_FOC;
    static const uint8_t kLightTopUnf[3] = HARMONY_FALLBACK_LIGHT_TB_TOP_UNF;
    static const uint8_t kLightBotUnf[3] = HARMONY_FALLBACK_LIGHT_TB_BOT_UNF;
    static const uint8_t kDarkTopFoc[3] = HARMONY_FALLBACK_DARK_TB_TOP_FOC;
    static const uint8_t kDarkBotFoc[3] = HARMONY_FALLBACK_DARK_TB_BOT_FOC;
    static const uint8_t kDarkTopUnf[3] = HARMONY_FALLBACK_DARK_TB_TOP_UNF;
    static const uint8_t kDarkBotUnf[3] = HARMONY_FALLBACK_DARK_TB_BOT_UNF;
    static const uint8_t kWashFoc[4] = HARMONY_FALLBACK_WASH_FOC;
    static const uint8_t kWashUnf[4] = HARMONY_FALLBACK_WASH_UNF;
    memcpy(td->titlebar_top_focused[0], kLightTopFoc, 3);
    memcpy(td->titlebar_bot_focused[0], kLightBotFoc, 3);
    memcpy(td->titlebar_top_unfocused[0], kLightTopUnf, 3);
    memcpy(td->titlebar_bot_unfocused[0], kLightBotUnf, 3);
    memcpy(td->titlebar_top_focused[1], kDarkTopFoc, 3);
    memcpy(td->titlebar_bot_focused[1], kDarkBotFoc, 3);
    memcpy(td->titlebar_top_unfocused[1], kDarkTopUnf, 3);
    memcpy(td->titlebar_bot_unfocused[1], kDarkBotUnf, 3);
    memcpy(td->titlebar_wash_focused, kWashFoc, 4);
    memcpy(td->titlebar_wash_unfocused, kWashUnf, 4);
    static const uint8_t kLightSep[3] = HARMONY_FALLBACK_LIGHT_TB_SEP;
    static const uint8_t kDarkSep[3] = HARMONY_FALLBACK_DARK_TB_SEP;
    static const uint8_t kCloseFill[2][3] = {HARMONY_FALLBACK_LIGHT_CTL_CLOSE_FILL,
                                             HARMONY_FALLBACK_DARK_CTL_CLOSE_FILL};
    static const uint8_t kCloseStroke[2][3] = {HARMONY_FALLBACK_LIGHT_CTL_CLOSE_STROKE,
                                               HARMONY_FALLBACK_DARK_CTL_CLOSE_STROKE};
    static const uint8_t kMinFill[2][3] = {HARMONY_FALLBACK_LIGHT_CTL_MIN_FILL,
                                           HARMONY_FALLBACK_DARK_CTL_MIN_FILL};
    static const uint8_t kMinStroke[2][3] = {HARMONY_FALLBACK_LIGHT_CTL_MIN_STROKE,
                                             HARMONY_FALLBACK_DARK_CTL_MIN_STROKE};
    static const uint8_t kZoomFill[2][3] = {HARMONY_FALLBACK_LIGHT_CTL_ZOOM_FILL,
                                            HARMONY_FALLBACK_DARK_CTL_ZOOM_FILL};
    static const uint8_t kZoomStroke[2][3] = {HARMONY_FALLBACK_LIGHT_CTL_ZOOM_STROKE,
                                              HARMONY_FALLBACK_DARK_CTL_ZOOM_STROKE};
    memcpy(td->titlebar_sep[0], kLightSep, 3);
    memcpy(td->titlebar_sep[1], kDarkSep, 3);
    for (int a = 0; a < 4; ++a) {
        int d = a & 1;
        memcpy(td->control_fill[a][0], kCloseFill[d], 3);
        memcpy(td->control_stroke[a][0], kCloseStroke[d], 3);
        memcpy(td->control_fill[a][1], kMinFill[d], 3);
        memcpy(td->control_stroke[a][1], kMinStroke[d], 3);
        memcpy(td->control_fill[a][2], kZoomFill[d], 3);
        memcpy(td->control_stroke[a][2], kZoomStroke[d], 3);
    }
    td->titlebar_crown_focused_a[0] = HARMONY_FALLBACK_LIGHT_CROWN_FOC_A;
    td->titlebar_crown_unfocused_a[0] = HARMONY_FALLBACK_LIGHT_CROWN_UNF_A;
    td->titlebar_crown_focused_a[1] = HARMONY_FALLBACK_DARK_CROWN_FOC_A;
    td->titlebar_crown_unfocused_a[1] = HARMONY_FALLBACK_DARK_CROWN_UNF_A;
    td->menu_bar_classic = HARMONY_FALLBACK_MENUBAR_STYLE_CLASSIC;
    td->menu_bar_height_pt = HARMONY_FALLBACK_MENUBAR_HEIGHT;
    td->menu_bar_selection_radius_pt = HARMONY_FALLBACK_MENUBAR_SELECTION_RADIUS;
    td->menu_bar_selection_inset_y_pt = HARMONY_FALLBACK_MENUBAR_SELECTION_INSET_Y;
    td->menu_bar_shadow_height_pt = HARMONY_FALLBACK_MENUBAR_SHADOW_HEIGHT;
    static const uint8_t kMbTop[4][4] = {HARMONY_FALLBACK_LIGHT_MB_TOP,
                                         HARMONY_FALLBACK_DARK_MB_TOP, HARMONY_FALLBACK_HCL_MB_TOP,
                                         HARMONY_FALLBACK_HCD_MB_TOP};
    static const uint8_t kMbBottom[4][4] = {
        HARMONY_FALLBACK_LIGHT_MB_BOTTOM, HARMONY_FALLBACK_DARK_MB_BOTTOM,
        HARMONY_FALLBACK_HCL_MB_BOTTOM, HARMONY_FALLBACK_HCD_MB_BOTTOM};
    static const uint8_t kMbSep[4][4] = {
        HARMONY_FALLBACK_LIGHT_MB_SEPARATOR, HARMONY_FALLBACK_DARK_MB_SEPARATOR,
        HARMONY_FALLBACK_HCL_MB_SEPARATOR, HARMONY_FALLBACK_HCD_MB_SEPARATOR};
    static const uint8_t kMbCrown[4][4] = {
        HARMONY_FALLBACK_LIGHT_MB_CROWN, HARMONY_FALLBACK_DARK_MB_CROWN,
        HARMONY_FALLBACK_HCL_MB_CROWN, HARMONY_FALLBACK_HCD_MB_CROWN};
    static const uint8_t kMbShadow[4][4] = {
        HARMONY_FALLBACK_LIGHT_MB_SHADOW, HARMONY_FALLBACK_DARK_MB_SHADOW,
        HARMONY_FALLBACK_HCL_MB_SHADOW, HARMONY_FALLBACK_HCD_MB_SHADOW};
    static const uint8_t kMbSelTop[4][4] = {
        HARMONY_FALLBACK_LIGHT_MB_SELECTION_TOP, HARMONY_FALLBACK_DARK_MB_SELECTION_TOP,
        HARMONY_FALLBACK_HCL_MB_SELECTION_TOP, HARMONY_FALLBACK_HCD_MB_SELECTION_TOP};
    static const uint8_t kMbSelBottom[4][4] = {
        HARMONY_FALLBACK_LIGHT_MB_SELECTION_BOTTOM, HARMONY_FALLBACK_DARK_MB_SELECTION_BOTTOM,
        HARMONY_FALLBACK_HCL_MB_SELECTION_BOTTOM, HARMONY_FALLBACK_HCD_MB_SELECTION_BOTTOM};
    memcpy(td->menu_bar_top, kMbTop, sizeof(kMbTop));
    memcpy(td->menu_bar_bottom, kMbBottom, sizeof(kMbBottom));
    memcpy(td->menu_bar_separator, kMbSep, sizeof(kMbSep));
    memcpy(td->menu_bar_crown, kMbCrown, sizeof(kMbCrown));
    memcpy(td->menu_bar_shadow, kMbShadow, sizeof(kMbShadow));
    memcpy(td->menu_bar_selection_top, kMbSelTop, sizeof(kMbSelTop));
    memcpy(td->menu_bar_selection_bottom, kMbSelBottom, sizeof(kMbSelBottom));
}

#if defined(SL_USE_COREUI_THEME)
static void sl_load_rgb_token(const char *tid, CUIHarmonyAppearance app, const char *tok,
                              uint8_t out_rgb[3]) {
    double r = 0, g = 0, b = 0, a = 1;
    if (CUIHarmonyThemeCopyColorForId(tid, app, CUIHarmonyAccentTeal, tok, &r, &g, &b, &a)) {
        out_rgb[0] = sl_col_u8(r);
        out_rgb[1] = sl_col_u8(g);
        out_rgb[2] = sl_col_u8(b);
    }
}

static void sl_load_rgba_token(const char *tid, CUIHarmonyAppearance app, const char *tok,
                               uint8_t out_rgba[4]) {
    double r = 0, g = 0, b = 0, a = 1;
    if (CUIHarmonyThemeCopyColorForId(tid, app, CUIHarmonyAccentTeal, tok, &r, &g, &b, &a)) {
        out_rgba[0] = sl_col_u8(r);
        out_rgba[1] = sl_col_u8(g);
        out_rgba[2] = sl_col_u8(b);
        out_rgba[3] = sl_col_u8(a);
    }
}
#endif

void sl_backdrop_set_harmony_theme(const char *theme_id, int high_contrast) {
    uint32_t next_gen = g_theme_data.theme_gen + 1u;
    sl_harmony_theme_data_t td;
    sl_backdrop_init_fallback_theme_data(&td, high_contrast);
    td.theme_gen = next_gen;

#if defined(SL_USE_COREUI_THEME)
    char resolved[SL_HARMONY_THEME_ID_MAX] = {0};
    (void)CUIHarmonyThemeResolveId(theme_id ? theme_id : "modern", resolved, sizeof(resolved));
    snprintf(td.theme_id, sizeof(td.theme_id), "%s", resolved);
    td.supports_backdrop_blur =
        CUIHarmonyThemeSupportsOptionForId(resolved, "backdropBlur") ? 1 : 0;
    char style_val[32] = {0};
    if (CUIHarmonyThemeGetStyleForId(resolved, "window.controls", style_val, sizeof(style_val))) {
        td.window_controls_glossy = (strcmp(style_val, "glossy") == 0) ? 1 : 0;
    }
    if (CUIHarmonyThemeGetStyleForId(resolved, "window.style", style_val, sizeof(style_val))) {
        td.window_style_classic = (strcmp(style_val, "classic") == 0) ? 1 : 0;
    }
    if (CUIHarmonyThemeGetStyleForId(resolved, "menuBar.style", style_val, sizeof(style_val))) {
        td.menu_bar_classic = (strcmp(style_val, "classic") == 0) ? 1 : 0;
    }

    double v = 0.0;
    if (CUIHarmonyThemeGetMetricForId(resolved, "windowCornerRadius", &v) && v > 0.0)
        td.window_corner_radius_pt = (float)v;
    if (CUIHarmonyThemeGetMetricForId(resolved, "bevelStrength", &v))
        td.bevel_strength = (float)v;
    if (CUIHarmonyThemeGetMetricForId(resolved, "menuBarHeight", &v) && v > 0.0)
        td.menu_bar_height_pt = (float)v;
    if (CUIHarmonyThemeGetMetricForId(resolved, "menuBarSelectionRadius", &v) && v >= 0.0)
        td.menu_bar_selection_radius_pt = (float)v;
    if (CUIHarmonyThemeGetMetricForId(resolved, "menuBarSelectionInsetY", &v) && v >= 0.0)
        td.menu_bar_selection_inset_y_pt = (float)v;
    if (CUIHarmonyThemeGetMetricForId(resolved, "menuBarShadowHeight", &v) && v >= 0.0)
        td.menu_bar_shadow_height_pt = (float)v;
    if (CUIHarmonyThemeGetMetricForId(resolved, "glassTintedLift", &v) && v >= 0.0)
        td.glass_tinted_lift = (float)v;

    if (td.bevel_strength > 0.0f) {
        td.hud_corner_radius_pt = 8.0f;
        td.hud_sel_radius_pt = 6.0f;
        td.rim_contrast_boost = 1.35f;
        td.no_blur_tint_alpha[0] = 0.98f;
        td.no_blur_tint_alpha[1] = 0.98f;
    } else {
        td.hud_corner_radius_pt = 16.0f;
        td.hud_sel_radius_pt = 13.0f;
        td.rim_contrast_boost = high_contrast ? 1.35f : 1.0f;
        td.no_blur_tint_alpha[0] = 0.96f;
        td.no_blur_tint_alpha[1] = 0.95f;
    }

    if (td.supports_backdrop_blur) {
        for (uint32_t m = SL_BACKDROP_MATERIAL_TITLEBAR; m <= SL_BACKDROP_MATERIAL_MAX; ++m) {
            CUIHarmonyMaterial cm;
            if (CUIHarmonyThemeGetMaterialForId(resolved, m, &cm)) {
                td.materials[m].blur_radius = cm.blurRadius;
                td.materials[m].saturation = cm.saturation;
                td.materials[m].corner_radius = cm.cornerRadius;
                td.materials[m].light_r = sl_col_u8(cm.lightR);
                td.materials[m].light_g = sl_col_u8(cm.lightG);
                td.materials[m].light_b = sl_col_u8(cm.lightB);
                td.materials[m].light_tint_alpha = cm.lightAlpha;
                td.materials[m].dark_r = sl_col_u8(cm.darkR);
                td.materials[m].dark_g = sl_col_u8(cm.darkG);
                td.materials[m].dark_b = sl_col_u8(cm.darkB);
                td.materials[m].dark_tint_alpha = cm.darkAlpha;
            }
        }
    } else {
        memset(td.materials, 0, sizeof(td.materials));
    }

    sl_load_rgb_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarTopFocused",
                      td.titlebar_top_focused[0]);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarBottomFocused",
                      td.titlebar_bot_focused[0]);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarTopUnfocused",
                      td.titlebar_top_unfocused[0]);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarBottomUnfocused",
                      td.titlebar_bot_unfocused[0]);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceDark, "windowTitlebarTopFocused",
                      td.titlebar_top_focused[1]);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceDark, "windowTitlebarBottomFocused",
                      td.titlebar_bot_focused[1]);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceDark, "windowTitlebarTopUnfocused",
                      td.titlebar_top_unfocused[1]);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceDark, "windowTitlebarBottomUnfocused",
                      td.titlebar_bot_unfocused[1]);
    sl_load_rgba_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarBackdropWashFocused",
                       td.titlebar_wash_focused);
    sl_load_rgba_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarBackdropWashUnfocused",
                       td.titlebar_wash_unfocused);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarSeparatorColor",
                      td.titlebar_sep[0]);
    sl_load_rgb_token(resolved, CUIHarmonyAppearanceDark, "windowTitlebarSeparatorColor",
                      td.titlebar_sep[1]);
    static const CUIHarmonyAppearance kCtlApps[4] = {
        CUIHarmonyAppearanceLight,
        CUIHarmonyAppearanceDark,
        CUIHarmonyAppearanceHighContrastLight,
        CUIHarmonyAppearanceHighContrastDark,
    };
    for (int a = 0; a < 4; ++a) {
        sl_load_rgb_token(resolved, kCtlApps[a], "windowControlCloseFill", td.control_fill[a][0]);
        sl_load_rgb_token(resolved, kCtlApps[a], "windowControlCloseStroke",
                          td.control_stroke[a][0]);
        sl_load_rgb_token(resolved, kCtlApps[a], "windowControlMinimizeFill",
                          td.control_fill[a][1]);
        sl_load_rgb_token(resolved, kCtlApps[a], "windowControlMinimizeStroke",
                          td.control_stroke[a][1]);
        sl_load_rgb_token(resolved, kCtlApps[a], "windowControlZoomFill", td.control_fill[a][2]);
        sl_load_rgb_token(resolved, kCtlApps[a], "windowControlZoomStroke",
                          td.control_stroke[a][2]);
    }
    uint8_t crown[4];
    sl_load_rgba_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarCrownHighlightFocused",
                       crown);
    td.titlebar_crown_focused_a[0] = crown[3];
    sl_load_rgba_token(resolved, CUIHarmonyAppearanceLight, "windowTitlebarCrownHighlightUnfocused",
                       crown);
    td.titlebar_crown_unfocused_a[0] = crown[3];
    sl_load_rgba_token(resolved, CUIHarmonyAppearanceDark, "windowTitlebarCrownHighlightFocused",
                       crown);
    td.titlebar_crown_focused_a[1] = crown[3];
    sl_load_rgba_token(resolved, CUIHarmonyAppearanceDark, "windowTitlebarCrownHighlightUnfocused",
                       crown);
    td.titlebar_crown_unfocused_a[1] = crown[3];
    for (int a = 0; a < 4; ++a) {
        sl_load_rgba_token(resolved, kCtlApps[a], "menuBarTopColor", td.menu_bar_top[a]);
        sl_load_rgba_token(resolved, kCtlApps[a], "menuBarBottomColor", td.menu_bar_bottom[a]);
        sl_load_rgba_token(resolved, kCtlApps[a], "menuBarSeparatorColor",
                           td.menu_bar_separator[a]);
        sl_load_rgba_token(resolved, kCtlApps[a], "menuBarCrownColor", td.menu_bar_crown[a]);
        sl_load_rgba_token(resolved, kCtlApps[a], "menuBarShadowColor", td.menu_bar_shadow[a]);
        sl_load_rgba_token(resolved, kCtlApps[a], "menuBarSelectionTopColor",
                           td.menu_bar_selection_top[a]);
        sl_load_rgba_token(resolved, kCtlApps[a], "menuBarSelectionBottomColor",
                           td.menu_bar_selection_bottom[a]);
    }
#else
    (void)theme_id;
#endif

    g_theme_data = td;
    g_theme_data_init = 1;
}

int sl_backdrop_theme_supports_blur(void) {
    return sl_backdrop_get_theme_data()->supports_backdrop_blur ? 1 : 0;
}

void sl_backdrop_set_harmony_style(int theme_family, int high_contrast) {
    sl_backdrop_set_harmony_theme((theme_family == SL_HARMONY_THEME_CLASSIC) ? "classic" : "modern",
                                  high_contrast);
}

const sl_harmony_theme_data_t *sl_backdrop_get_theme_data(void) {
    if (!g_theme_data_init) {
        sl_backdrop_set_harmony_theme("modern", 0);
    }
    return &g_theme_data;
}

int sl_backdrop_get_harmony_high_contrast(void) {
    return sl_backdrop_get_theme_data()->high_contrast;
}

int sl_backdrop_get_glass_level(void) {
    return g_bd_glass_level;
}

void sl_backdrop_set_glass_level(int level) {
    int clamped = (level < 0) ? 0 : (level > 2 ? 2 : level);
    if (g_bd_glass_level != clamped) {
        g_bd_glass_level = clamped;
        g_theme_data.theme_gen++;
    }
}

void sl_backdrop_get_preset(int32_t material, sl_backdrop_preset_t *out) {
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    const sl_harmony_theme_data_t *td = sl_backdrop_get_theme_data();
    if (material > SL_BACKDROP_MATERIAL_NONE && material <= SL_BACKDROP_MATERIAL_MAX) {
        *out = td->materials[material];
        if (g_bd_glass_level >= 2 && !td->high_contrast && td->glass_tinted_lift > 0.0f &&
            (material == SL_BACKDROP_MATERIAL_DOCK || material == SL_BACKDROP_MATERIAL_MENU ||
             material == SL_BACKDROP_MATERIAL_POPOVER ||
             material == SL_BACKDROP_MATERIAL_HUD_WINDOW ||
             material == SL_BACKDROP_MATERIAL_MENUBAR ||
             material == SL_BACKDROP_MATERIAL_TITLEBAR)) {
            float lift = td->glass_tinted_lift;
            if (lift > 1.0f)
                lift = 1.0f;
            out->light_tint_alpha = out->light_tint_alpha + lift * (1.0f - out->light_tint_alpha);
            out->dark_tint_alpha = out->dark_tint_alpha + lift * (1.0f - out->dark_tint_alpha);
            if (out->light_tint_alpha > 1.0f)
                out->light_tint_alpha = 1.0f;
            if (out->dark_tint_alpha > 1.0f)
                out->dark_tint_alpha = 1.0f;
        }
    }
}

float sl_backdrop_resolve_corner_radius(int32_t material, float corner_override, int titled,
                                        float scale) {
    if (scale < 1.0f)
        scale = 1.0f;
    if (corner_override >= 0.0f)
        return corner_override;
    if (material > SL_BACKDROP_MATERIAL_NONE && material <= SL_BACKDROP_MATERIAL_MAX) {
        sl_backdrop_preset_t p;
        sl_backdrop_get_preset(material, &p);
        return p.corner_radius * scale;
    }
    if (titled) {
        return sl_backdrop_get_theme_data()->window_corner_radius_pt * scale;
    }
    return 0.0f;
}

float sl_backdrop_resolve_blur_radius(int32_t material, float blur_radius_override, float scale) {
    if (scale < 1.0f)
        scale = 1.0f;
    /* Blur overrides are backing pixels; presets are in points. Never scale an
     * override twice. */
    float blur_r = blur_radius_override;
    if (!(blur_r > 0.0f)) {
        sl_backdrop_preset_t p;
        sl_backdrop_get_preset(material, &p);
        blur_r = p.blur_radius * scale;
    }
    if (blur_r < 2.0f)
        blur_r = 2.0f;
    if (blur_r > 64.0f)
        blur_r = 64.0f;
    return blur_r;
}

int32_t sl_backdrop_blur_quarter_radius(float blur_r) {
    /* Quarter-resolution (4x downsampled) separable box blur radius */
    int32_t rad_qtr = (int32_t)lroundf(blur_r * 0.22f);
    if (rad_qtr < 1)
        rad_qtr = 1;
    if (rad_qtr > 20)
        rad_qtr = 20;
    return rad_qtr;
}

int32_t sl_backdrop_blur_pad(float blur_r) {
    int32_t pad = (int32_t)ceilf(blur_r * 1.5f);
    if (pad < 8)
        pad = 8;
    if (pad > 72)
        pad = 72;
    return pad;
}

static float sl_shadow_effective_stdev(float std_dev, float scale);

float sl_shadow_outer_rim_width_px(float scale) {
    (void)scale;
    return 1.0f; /* 1 physical pixel dark line immediately outside */
}

float sl_shadow_inner_rim_width_px(float scale) {
    if (!(scale > 1.0f))
        scale = 1.0f;
    float w = floorf(scale + 0.5f); /* 1.0 pt bright band: 1 px at 1x, 2 px at 2x */
    return w < 1.0f ? 1.0f : w;
}

/* Distance in sigma units at which the shadow alpha falls below half an
 * 8-bit level: density * 0.5 * erfc(z) < 0.5 / 255. */
static float sl_shadow_cutoff_sigma_multiplier(float density) {
    if (!(density > 0.0f))
        return 0.0f;
    float target = 1.0f / (255.0f * density);
    if (target >= 1.0f)
        return 0.0f;
    float lo = 0.0f, hi = 8.0f;
    for (int i = 0; i < 32; i++) {
        float mid = 0.5f * (lo + hi);
        if (erfcf(mid) > target)
            lo = mid;
        else
            hi = mid;
    }
    return lo * 1.4142135623730951f;
}

float sl_shadow_support_extent_px(const sl_shadow_params_t *params, float scale) {
    if (params == NULL || params->density <= 0.0f)
        return 0.0f;
    if (!(scale > 1.0f))
        scale = 1.0f;
    float stdev = sl_shadow_effective_stdev(params->std_dev, scale);
    return stdev * sl_shadow_cutoff_sigma_multiplier(params->density);
}

static void sl_shadow_margins_core(const sl_shadow_params_t *params, float scale, int32_t *out_l,
                                   int32_t *out_r, int32_t *out_t, int32_t *out_b) {
    int32_t ml = 0, mr = 0, mt = 0, mb = 0;
    if (!(scale > 1.0f))
        scale = 1.0f;
    if (params != NULL && params->style != SL_SHADOW_STYLE_NONE) {
        int rim = params->rim_density > 0.0f || params->inner_rim_density > 0.0f;
        int32_t outer = rim ? (int32_t)ceilf(sl_shadow_outer_rim_width_px(scale)) : 0;
        int32_t extent = 0;
        if (params->density > 0.0f)
            extent = (int32_t)ceilf(sl_shadow_support_extent_px(params, scale));
        int32_t ox = (int32_t)lroundf((float)params->offset_x * scale);
        int32_t oy = (int32_t)lroundf((float)params->offset_y * scale);
        ml = extent - ox;
        mr = extent + ox;
        mt = extent - oy;
        mb = extent + oy;
        if (ml < outer)
            ml = outer;
        if (mr < outer)
            mr = outer;
        if (mt < outer)
            mt = outer;
        if (mb < outer)
            mb = outer;
    }
    if (out_l)
        *out_l = ml;
    if (out_r)
        *out_r = mr;
    if (out_t)
        *out_t = mt;
    if (out_b)
        *out_b = mb;
}

void sl_shadow_bounds(const sl_shadow_params_t *params, float scale, int32_t wx, int32_t wy,
                      int32_t ww, int32_t wh, sl_clip_rect_t *out) {
    if (out == NULL)
        return;
    int32_t ml, mr, mt, mb;
    sl_shadow_margins_core(params, scale, &ml, &mr, &mt, &mb);
    out->x0 = wx - ml;
    out->y0 = wy - mt;
    out->x1 = wx + ww + mr;
    out->y1 = wy + wh + mb;
}

void sl_shadow_get_margins_params(const sl_shadow_params_t *params, float scale, int32_t *out_l,
                                  int32_t *out_r, int32_t *out_t, int32_t *out_b) {
    sl_shadow_margins_core(params, scale, out_l, out_r, out_t, out_b);
}

void sl_shadow_get_margins(int focused, int custom, float std_dev, int offset_x, int offset_y,
                           float scale, int32_t *out_l, int32_t *out_r, int32_t *out_t,
                           int32_t *out_b) {
    if (scale < 1.0f)
        scale = 1.0f;
    sl_shadow_params_t p;
    sl_shadow_default_params(focused, &p);
    if (custom) {
        if (std_dev <= 0.0f && offset_x == 0 && offset_y == 0) {
            int32_t pad = (int32_t)ceilf(2.0f * scale);
            if (out_l)
                *out_l = pad;
            if (out_r)
                *out_r = pad;
            if (out_t)
                *out_t = pad;
            if (out_b)
                *out_b = pad;
            return;
        }
        p.std_dev = std_dev;
        p.offset_x = offset_x;
        p.offset_y = offset_y;
    }
    sl_shadow_get_margins_params(&p, scale, out_l, out_r, out_t, out_b);
}

/* -------------------------------------------------------------------------
 * Helpers: SDF, clamping, BGRA blending
 * ------------------------------------------------------------------------- */

static inline sl_clip_rect_t sl_clip_intersect(sl_clip_rect_t a, sl_clip_rect_t b) {
    sl_clip_rect_t c;
    c.x0 = a.x0 > b.x0 ? a.x0 : b.x0;
    c.y0 = a.y0 > b.y0 ? a.y0 : b.y0;
    c.x1 = a.x1 < b.x1 ? a.x1 : b.x1;
    c.y1 = a.y1 < b.y1 ? a.y1 : b.y1;
    return c;
}

static inline float sl_clampf(float v, float lo, float hi) {
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static inline uint8_t sl_clamp_u8_i(int v) {
    if (v <= 0)
        return 0;
    if (v >= 255)
        return 255;
    return (uint8_t)v;
}

static inline float rounded_rect_sdf(float px, float py, float cx, float cy, float hw, float hh,
                                     float r) {
    float qx = fabsf(px - cx) - (hw - r);
    float qy = fabsf(py - cy) - (hh - r);
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float outside = (ox > 0.0f && oy > 0.0f) ? sqrtf(ox * ox + oy * oy) : (ox + oy);
    float inside = (qx > qy ? qx : qy);
    if (inside > 0.0f)
        inside = 0.0f;
    return outside + inside - r;
}

static inline uint32_t sl_div255_u32(uint32_t t) {
    return (t + 1u + (t >> 8)) >> 8;
}

static inline uint32_t sl_composite_premul_bgra(uint32_t dst, uint32_t spx, uint32_t op88) {
    if (op88 == 0u)
        return dst;
    if (op88 > 256u)
        op88 = 256u;
    uint32_t sb = spx & 0xffu;
    uint32_t sg = (spx >> 8) & 0xffu;
    uint32_t sr = (spx >> 16) & 0xffu;
    uint32_t sa = (spx >> 24) & 0xffu;
    if (op88 < 256u) {
        sb = (sb * op88) >> 8;
        sg = (sg * op88) >> 8;
        sr = (sr * op88) >> 8;
        sa = (sa * op88) >> 8;
    }
    if (sa == 0u)
        return dst;
    if (sa >= 255u)
        return (255u << 24) | (sr << 16) | (sg << 8) | sb;
    uint32_t inv = 255u - sa;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t ob = sb + sl_div255_u32(db * inv);
    uint32_t og = sg + sl_div255_u32(dg * inv);
    uint32_t or_ = sr + sl_div255_u32(dr * inv);
    if (ob > 255u)
        ob = 255u;
    if (og > 255u)
        og = 255u;
    if (or_ > 255u)
        or_ = 255u;
    return (255u << 24) | (or_ << 16) | (og << 8) | ob;
}

/* Straight-alpha blend of (sr, sg, sb, sa_u8) over opaque BGRA dst. */
static inline uint32_t blend_straight_over_bgra(uint32_t dst, uint32_t sr, uint32_t sg, uint32_t sb,
                                                uint32_t sa) {
    if (sa == 0)
        return dst;
    if (sa >= 255)
        return (255u << 24) | (sr << 16) | (sg << 8) | sb;
    uint32_t inv = 255u - sa;
    uint32_t db = dst & 0xffu;
    uint32_t dg = (dst >> 8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t ob = sl_div255_u32(sb * sa) + sl_div255_u32(db * inv);
    uint32_t og = sl_div255_u32(sg * sa) + sl_div255_u32(dg * inv);
    uint32_t or_ = sl_div255_u32(sr * sa) + sl_div255_u32(dr * inv);
    if (ob > 255u)
        ob = 255u;
    if (og > 255u)
        og = 255u;
    if (or_ > 255u)
        or_ = 255u;
    return (255u << 24) | (or_ << 16) | (og << 8) | ob;
}

/* -------------------------------------------------------------------------
 * Per-window backdrop blur cache + 2x-downsampled 3-pass separable box blur
 * ------------------------------------------------------------------------- */

#define SL_BACKDROP_CACHE_SLOTS 16

typedef struct sl_backdrop_cache_entry {
    uint32_t key;
    uint64_t lru_tick;
    uint64_t src_hash;
    int32_t rx0, ry0, rw, rh;
    int32_t dw, dh;
    int32_t rad_half;
    uint8_t *buf_a; /* 3 bytes per pixel (R, G, B), blurred low-res source */
    uint8_t *buf_b; /* 3 bytes per pixel (R, G, B), blur/tf scratch */
    size_t cap;
    uint8_t *out_buf; /* cached final BGRA output for the full visible frame */
    size_t out_cap;
    int out_valid;
    int32_t out_x0, out_y0, out_w, out_h;
    int32_t out_material;
    int32_t out_dark;
    uint32_t out_theme_gen;
    float out_scale;
    float out_blur_r;
    float out_corner;
    float out_tint;
    float out_alpha;
    int32_t *xmap; /* cached horizontal bilinear taps for out_buf */
    size_t xmap_cap;
    uint8_t *hblock; /* cached horizontally upsampled rows for out_buf */
    size_t hblock_cap;
} sl_backdrop_cache_entry_t;

static sl_backdrop_cache_entry_t g_bd_cache[SL_BACKDROP_CACHE_SLOTS];
static uint64_t g_bd_lru_clock = 1;
static size_t g_bd_cache_max_bytes = SL_BACKDROP_CACHE_MAX_BYTES;
static int g_bd_blur_override = -1; /* -1 = read EDEN_BACKDROP_BLUR (default OFF) */
static uint64_t g_bd_out_hits = 0;
static uint64_t g_bd_out_misses = 0;
static uint64_t g_bd_src_misses = 0;

int sl_backdrop_blur_is_enabled(void) {
    if (g_bd_blur_override >= 0)
        return g_bd_blur_override != 0;
    const char *env = getenv("EDEN_BACKDROP_BLUR");
    if (env != NULL && (strcmp(env, "1") == 0 || strcmp(env, "true") == 0 ||
                        strcmp(env, "yes") == 0 || strcmp(env, "on") == 0))
        return 1;
    return 0; /* OFF by default (performance-first EdenOS policy) */
}

static void bd_cache_entry_free(sl_backdrop_cache_entry_t *e) {
    if (e == NULL)
        return;
    free(e->buf_a);
    free(e->buf_b);
    free(e->out_buf);
    free(e->xmap);
    free(e->hblock);
    memset(e, 0, sizeof(*e));
}

static uint32_t *g_bd_vblur_sums = NULL;
static size_t g_bd_vblur_sums_cap = 0;
static int32_t *g_bd_large_xmap = NULL;
static size_t g_bd_large_xmap_cap = 0;
static uint8_t *g_bd_large_hblock = NULL;
static size_t g_bd_large_hblock_cap = 0;

static void bd_scratch_free_all(void) {
    free(g_bd_vblur_sums);
    g_bd_vblur_sums = NULL;
    g_bd_vblur_sums_cap = 0;
    free(g_bd_large_xmap);
    g_bd_large_xmap = NULL;
    g_bd_large_xmap_cap = 0;
    free(g_bd_large_hblock);
    g_bd_large_hblock = NULL;
    g_bd_large_hblock_cap = 0;
}

void sl_backdrop_set_blur_enabled(int enabled) {
    g_bd_blur_override = enabled ? 1 : 0;
    if (!enabled) {
        for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++)
            bd_cache_entry_free(&g_bd_cache[i]);
        bd_scratch_free_all();
        g_bd_out_hits = 0;
        g_bd_out_misses = 0;
        g_bd_src_misses = 0;
    }
}

static size_t bd_entry_bytes(const sl_backdrop_cache_entry_t *e) {
    size_t total = 0;
    if (e->buf_a != NULL)
        total += e->cap;
    if (e->buf_b != NULL)
        total += e->cap;
    if (e->out_buf != NULL)
        total += e->out_cap;
    if (e->xmap != NULL)
        total += e->xmap_cap;
    if (e->hblock != NULL)
        total += e->hblock_cap;
    return total;
}

size_t sl_backdrop_blur_buffer_bytes(void) {
    size_t total = 0;
    for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++)
        total += bd_entry_bytes(&g_bd_cache[i]);
    return total;
}

size_t sl_backdrop_cache_max_bytes(void) {
    return g_bd_cache_max_bytes;
}

void sl_backdrop_set_display_size(uint32_t width_px, uint32_t height_px) {
    size_t budget = SL_BACKDROP_CACHE_MAX_BYTES;
    if (width_px > 0u && height_px > 0u) {
        uint64_t screen_bytes = (uint64_t)width_px * (uint64_t)height_px * 4ULL;
        uint64_t target = screen_bytes * 2ULL;
        if (target > (uint64_t)SL_BACKDROP_CACHE_UPPER_CAP_BYTES)
            target = (uint64_t)SL_BACKDROP_CACHE_UPPER_CAP_BYTES;
        if (target > (uint64_t)budget)
            budget = (size_t)target;
    }
    g_bd_cache_max_bytes = budget;
    while (sl_backdrop_blur_buffer_bytes() > g_bd_cache_max_bytes) {
        sl_backdrop_cache_entry_t *evict = NULL;
        for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
            if (bd_entry_bytes(&g_bd_cache[i]) == 0)
                continue;
            if (evict == NULL || g_bd_cache[i].lru_tick < evict->lru_tick)
                evict = &g_bd_cache[i];
        }
        if (evict == NULL)
            break;
        bd_cache_entry_free(evict);
    }
}

/* Acquire (or recycle) the per-window cache slot.  The low-resolution source
 * buffers are always budgeted; when the final output/scratch buffers fit in
 * the screen-sized cache cap they are cached as well so an unchanged backdrop
 * does not re-run the transform or bilinear upsample (#149). */
static sl_backdrop_cache_entry_t *bd_cache_acquire(uint32_t key, size_t need_low, size_t need_out,
                                                   size_t need_xmap, size_t need_hblock,
                                                   int *out_enabled) {
    if (out_enabled != NULL)
        *out_enabled = 0;
    size_t max_bytes = g_bd_cache_max_bytes;
    size_t low_alloc = need_low + (need_low / 8u) + 4096u;
    if (low_alloc * 2u > max_bytes)
        return NULL;
    int use_out = (key != 0 && low_alloc * 2u + need_out + need_xmap + need_hblock <= max_bytes);
    if (!use_out)
        need_out = need_xmap = need_hblock = 0;

    sl_backdrop_cache_entry_t *hit = NULL;
    sl_backdrop_cache_entry_t *victim = &g_bd_cache[0];
    for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
        if (g_bd_cache[i].key == key && key != 0) {
            hit = &g_bd_cache[i];
            break;
        }
        if (g_bd_cache[i].lru_tick < victim->lru_tick)
            victim = &g_bd_cache[i];
    }
    sl_backdrop_cache_entry_t *e = hit ? hit : victim;
    if (e != hit) {
        e->key = key;
        e->src_hash = 0;
        e->dw = 0;
        e->dh = 0;
        e->out_valid = 0;
    }
    e->lru_tick = ++g_bd_lru_clock;

    if (!use_out && (e->out_buf != NULL || e->xmap != NULL || e->hblock != NULL)) {
        free(e->out_buf);
        e->out_buf = NULL;
        e->out_cap = 0;
        free(e->xmap);
        e->xmap = NULL;
        e->xmap_cap = 0;
        free(e->hblock);
        e->hblock = NULL;
        e->hblock_cap = 0;
        e->out_valid = 0;
    }
    size_t eff_low = e->cap > low_alloc ? e->cap : low_alloc;
    size_t eff_out = use_out ? (e->out_cap > need_out ? e->out_cap : need_out) : 0;
    size_t eff_xmap = use_out ? (e->xmap_cap > need_xmap ? e->xmap_cap : need_xmap) : 0;
    size_t eff_hblock = use_out ? (e->hblock_cap > need_hblock ? e->hblock_cap : need_hblock) : 0;
    if (use_out && eff_low * 2u + eff_out + eff_xmap + eff_hblock > max_bytes) {
        /* Existing cached scratch buffers are oversized for this window; drop
         * them and allocate exactly what is needed below. */
        free(e->out_buf);
        e->out_buf = NULL;
        e->out_cap = 0;
        free(e->xmap);
        e->xmap = NULL;
        e->xmap_cap = 0;
        free(e->hblock);
        e->hblock = NULL;
        e->hblock_cap = 0;
        e->out_valid = 0;
        eff_out = need_out;
        eff_xmap = need_xmap;
        eff_hblock = need_hblock;
    }
    size_t cur_slot_bytes = bd_entry_bytes(e);
    size_t new_slot_bytes = eff_low * 2u + eff_out + eff_xmap + eff_hblock;
    if (new_slot_bytes > max_bytes)
        return NULL;
    /* Enforce the screen-sized global cache budget by evicting LRU slots. */
    while (sl_backdrop_blur_buffer_bytes() - cur_slot_bytes + new_slot_bytes > max_bytes) {
        sl_backdrop_cache_entry_t *evict = NULL;
        for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
            if (&g_bd_cache[i] == e || bd_entry_bytes(&g_bd_cache[i]) == 0)
                continue;
            if (evict == NULL || g_bd_cache[i].lru_tick < evict->lru_tick)
                evict = &g_bd_cache[i];
        }
        if (evict == NULL)
            break;
        bd_cache_entry_free(evict);
    }

    /* Growing a slot means the cached geometry changed, so the old contents
     * are dead.  Allocate fresh storage instead of realloc-copying megabytes
     * of stale pixels on the first full-screen resize (#149). */
    if (e->cap < low_alloc) {
        uint8_t *na = (uint8_t *)malloc(low_alloc);
        uint8_t *nb = (uint8_t *)malloc(low_alloc);
        if (na == NULL || nb == NULL) {
            free(na);
            free(nb);
            return NULL;
        }
        free(e->buf_a);
        free(e->buf_b);
        e->buf_a = na;
        e->buf_b = nb;
        e->cap = low_alloc;
        e->src_hash = 0;
        e->out_valid = 0;
    }
    if (use_out) {
        if (e->out_cap < need_out) {
            uint8_t *no = (uint8_t *)malloc(need_out);
            if (no == NULL)
                return NULL;
            free(e->out_buf);
            e->out_buf = no;
            e->out_cap = need_out;
            e->out_valid = 0;
        }
        if (e->xmap_cap < need_xmap) {
            int32_t *nx = (int32_t *)malloc(need_xmap);
            if (nx == NULL)
                return NULL;
            free(e->xmap);
            e->xmap = nx;
            e->xmap_cap = need_xmap;
        }
        if (e->hblock_cap < need_hblock) {
            uint8_t *nh = (uint8_t *)malloc(need_hblock);
            if (nh == NULL)
                return NULL;
            free(e->hblock);
            e->hblock = nh;
            e->hblock_cap = need_hblock;
        }
    }
    if (out_enabled != NULL)
        *out_enabled = use_out;
    return e;
}

/* Fast strided 64-bit hash of the padded framebuffer ROI.  Four independent
 * accumulator chains break the FNV dependency chain so cache validation stays
 * cheap even for a full-screen padded ROI (#149). */
static uint64_t hash_fb_roi(const uint8_t *base, uint32_t stride, int32_t rx0, int32_t ry0,
                            int32_t rx1, int32_t ry1, int32_t rad_half) {
    uint64_t seed = 14695981039346656037ULL;
    seed ^= (uint64_t)(uint32_t)rx0 * 0x9E3779B185EBCA87ULL;
    seed ^= (uint64_t)(uint32_t)ry0 * 0xC2B2AE3D27D4EB4FULL;
    seed ^= (uint64_t)(uint32_t)rx1 * 0x165667B19E3779F9ULL;
    seed ^= (uint64_t)(uint32_t)ry1 * 0x85EBCA77C2B2AE63ULL;
    seed ^= (uint64_t)(uint32_t)rad_half * 0x27D4EB2F165667C5ULL;

    int32_t step_y = ((ry1 - ry0) > 64) ? 4 : 2;
    int32_t step_x = ((rx1 - rx0) > 64) ? 4 : 2;
    int32_t macro = step_x * 4;
    uint64_t a0 = seed, a1 = seed ^ 0xA5A5A5A5A5A5A5A5ULL;
    uint64_t a2 = seed ^ 0x5A5A5A5A5A5A5A5AULL, a3 = seed + 0x9E3779B97F4A7C15ULL;
    for (int32_t y = ry0; y < ry1; y += step_y) {
        const uint32_t *row = (const uint32_t *)(base + (size_t)y * stride);
        uint64_t yb = (uint64_t)(uint32_t)y * 0x9E3779B185EBCA87ULL;
        int32_t x = rx0;
        for (; x + 3 * step_x < rx1; x += macro) {
            uint64_t v0 = row[x];
            uint64_t v1 = row[x + step_x];
            uint64_t v2 = row[x + 2 * step_x];
            uint64_t v3 = row[x + 3 * step_x];
            a0 += v0 + yb;
            a1 ^= (v1 << 17) | (v1 >> 47);
            a2 += v2 * 0x9E3779B185EBCA87ULL;
            a3 ^= v3 + yb;
        }
        for (; x < rx1; x += step_x) {
            a0 += row[x] + yb;
        }
    }
    uint64_t h = a0 ^ (a1 * 0x9E3779B185EBCA87ULL) ^ (a2 * 0xC2B2AE3D27D4EB4FULL) ^ (a3 + seed);
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDULL;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ULL;
    h ^= h >> 33;
    return h ? h : 1ULL;
}

/* 4x box downsample from BGRA framebuffer ROI into tightly packed RGB buf.
 * Reduces CPU blur memory & bandwidth by ~4x vs 2x downsample while keeping
 * smooth Gaussian falloff when paired with 2-pass separable box blur. */
static void downsample_4x_rgb(const uint8_t *base, uint32_t stride, int32_t rx0, int32_t ry0,
                              int32_t rx1, int32_t ry1, uint8_t *dst, int32_t dw, int32_t dh) {
    int32_t max_x = rx1 - 1;
    int32_t max_y = ry1 - 1;
    for (int32_t dy = 0; dy < dh; dy++) {
        int32_t sy0 = ry0 + dy * 4;
        int32_t sy1 = sy0 + 1 <= max_y ? sy0 + 1 : max_y;
        int32_t sy2 = sy0 + 2 <= max_y ? sy0 + 2 : max_y;
        int32_t sy3 = sy0 + 3 <= max_y ? sy0 + 3 : max_y;
        const uint32_t *rows[4] = {(const uint32_t *)(base + (size_t)sy0 * stride),
                                   (const uint32_t *)(base + (size_t)sy1 * stride),
                                   (const uint32_t *)(base + (size_t)sy2 * stride),
                                   (const uint32_t *)(base + (size_t)sy3 * stride)};
        uint8_t *out = dst + (size_t)dy * (size_t)dw * 3;
        int full_rows = sy0 + 3 <= max_y;
        for (int32_t dx = 0; dx < dw; dx++) {
            int32_t sx0 = rx0 + dx * 4;
#if defined(__aarch64__)
            if (full_rows && sx0 + 3 <= max_x) {
                uint8x16_t v0 = vld1q_u8((const uint8_t *)(rows[0] + sx0));
                uint8x16_t v1 = vld1q_u8((const uint8_t *)(rows[1] + sx0));
                uint8x16_t v2 = vld1q_u8((const uint8_t *)(rows[2] + sx0));
                uint8x16_t v3 = vld1q_u8((const uint8_t *)(rows[3] + sx0));
                uint16x8_t h0 = vaddl_u8(vget_low_u8(v0), vget_high_u8(v0));
                uint16x8_t h1 = vaddl_u8(vget_low_u8(v1), vget_high_u8(v1));
                uint16x8_t h2 = vaddl_u8(vget_low_u8(v2), vget_high_u8(v2));
                uint16x8_t h3 = vaddl_u8(vget_low_u8(v3), vget_high_u8(v3));
                uint16x4_t s0 = vadd_u16(vget_low_u16(h0), vget_high_u16(h0));
                uint16x4_t s1 = vadd_u16(vget_low_u16(h1), vget_high_u16(h1));
                uint16x4_t s2 = vadd_u16(vget_low_u16(h2), vget_high_u16(h2));
                uint16x4_t s3 = vadd_u16(vget_low_u16(h3), vget_high_u16(h3));
                uint16x4_t sum = vadd_u16(vadd_u16(s0, s1), vadd_u16(s2, s3));
                uint16x4_t avg = vshr_n_u16(vadd_u16(sum, vdup_n_u16(8u)), 4);
                uint8x8_t packed = vmovn_u16(vcombine_u16(avg, vdup_n_u16(0)));
                out[0] = vget_lane_u8(packed, 2);
                out[1] = vget_lane_u8(packed, 1);
                out[2] = vget_lane_u8(packed, 0);
                out += 3;
                continue;
            }
#endif
            int32_t sx1 = sx0 + 1 <= max_x ? sx0 + 1 : max_x;
            int32_t sx2 = sx0 + 2 <= max_x ? sx0 + 2 : max_x;
            int32_t sx3 = sx0 + 3 <= max_x ? sx0 + 3 : max_x;
            uint32_t r = 0, g = 0, b = 0;
            for (int k = 0; k < 4; k++) {
                uint32_t p0 = rows[k][sx0], p1 = rows[k][sx1];
                uint32_t p2 = rows[k][sx2], p3 = rows[k][sx3];
                r += ((p0 >> 16) & 0xffu) + ((p1 >> 16) & 0xffu) + ((p2 >> 16) & 0xffu) +
                     ((p3 >> 16) & 0xffu);
                g += ((p0 >> 8) & 0xffu) + ((p1 >> 8) & 0xffu) + ((p2 >> 8) & 0xffu) +
                     ((p3 >> 8) & 0xffu);
                b += (p0 & 0xffu) + (p1 & 0xffu) + (p2 & 0xffu) + (p3 & 0xffu);
            }
            out[0] = (uint8_t)((r + 8u) >> 4);
            out[1] = (uint8_t)((g + 8u) >> 4);
            out[2] = (uint8_t)((b + 8u) >> 4);
            out += 3;
        }
    }
}

/* O(1)-per-pixel edge-clamped separable horizontal box blur pass. */
static void box_blur_h_rgb(const uint8_t *src, uint8_t *dst, int32_t w, int32_t h, int32_t rad) {
    if (rad <= 0 || w <= 1) {
        memcpy(dst, src, (size_t)w * (size_t)h * 3);
        return;
    }
    uint32_t diam = (uint32_t)(2 * rad + 1);
    uint32_t inv = (1u << 16) / diam;
    for (int32_t y = 0; y < h; y++) {
        const uint8_t *srow = src + (size_t)y * (size_t)w * 3;
        uint8_t *drow = dst + (size_t)y * (size_t)w * 3;
        uint32_t sr = (uint32_t)srow[0] * (uint32_t)(rad + 1);
        uint32_t sg = (uint32_t)srow[1] * (uint32_t)(rad + 1);
        uint32_t sb = (uint32_t)srow[2] * (uint32_t)(rad + 1);
        for (int32_t k = 1; k <= rad; k++) {
            int32_t kx = k < w ? k : w - 1;
            const uint8_t *p = srow + (size_t)kx * 3;
            sr += p[0];
            sg += p[1];
            sb += p[2];
        }
        for (int32_t x = 0; x < w; x++) {
            uint8_t *o = drow + (size_t)x * 3;
            o[0] = (uint8_t)((sr * inv + 32768u) >> 16);
            o[1] = (uint8_t)((sg * inv + 32768u) >> 16);
            o[2] = (uint8_t)((sb * inv + 32768u) >> 16);
            int32_t x_add = x + rad + 1;
            if (x_add >= w)
                x_add = w - 1;
            int32_t x_sub = x - rad;
            if (x_sub < 0)
                x_sub = 0;
            const uint8_t *pa = srow + (size_t)x_add * 3;
            const uint8_t *ps = srow + (size_t)x_sub * 3;
            sr += pa[0] - ps[0];
            sg += pa[1] - ps[1];
            sb += pa[2] - ps[2];
        }
    }
}

/* O(1)-per-pixel edge-clamped separable vertical box blur pass.  Row-major
 * sliding sums keep source/output access contiguous instead of striding one
 * column across the whole low-resolution image for each x (#149). */
static void box_blur_v_rgb(const uint8_t *src, uint8_t *dst, int32_t w, int32_t h, int32_t rad) {
    if (rad <= 0 || h <= 1) {
        memcpy(dst, src, (size_t)w * (size_t)h * 3);
        return;
    }
    uint32_t diam = (uint32_t)(2 * rad + 1);
    uint32_t inv = (1u << 16) / diam;
    size_t row_bytes = (size_t)w * 3;
    size_t need_sums = (size_t)w * 3u * sizeof(uint32_t);
    if (need_sums > g_bd_vblur_sums_cap) {
        uint32_t *nbuf = (uint32_t *)realloc(g_bd_vblur_sums, need_sums);
        if (nbuf == NULL) {
            memcpy(dst, src, (size_t)w * (size_t)h * 3);
            return;
        }
        g_bd_vblur_sums = nbuf;
        g_bd_vblur_sums_cap = need_sums;
    }
    uint32_t *sums = g_bd_vblur_sums;
    uint32_t *sr = sums;
    uint32_t *sg = sums + (size_t)w;
    uint32_t *sb = sums + (size_t)w * 2u;
    const uint8_t *row0 = src;
    for (int32_t x = 0; x < w; x++) {
        sr[x] = (uint32_t)row0[(size_t)x * 3u] * (uint32_t)(rad + 1);
        sg[x] = (uint32_t)row0[(size_t)x * 3u + 1u] * (uint32_t)(rad + 1);
        sb[x] = (uint32_t)row0[(size_t)x * 3u + 2u] * (uint32_t)(rad + 1);
    }
    for (int32_t k = 1; k <= rad; k++) {
        int32_t ky = k < h ? k : h - 1;
        const uint8_t *pk = src + (size_t)ky * row_bytes;
        for (int32_t x = 0; x < w; x++) {
            sr[x] += pk[(size_t)x * 3u];
            sg[x] += pk[(size_t)x * 3u + 1u];
            sb[x] += pk[(size_t)x * 3u + 2u];
        }
    }
    for (int32_t y = 0; y < h; y++) {
        uint8_t *o = dst + (size_t)y * row_bytes;
        int32_t y_add = y + rad + 1;
        if (y_add >= h)
            y_add = h - 1;
        int32_t y_sub = y - rad;
        if (y_sub < 0)
            y_sub = 0;
        const uint8_t *pa = src + (size_t)y_add * row_bytes;
        const uint8_t *ps = src + (size_t)y_sub * row_bytes;
        for (int32_t x = 0; x < w; x++) {
            size_t xo = (size_t)x * 3u;
            uint32_t r = sr[x];
            uint32_t g = sg[x];
            uint32_t b = sb[x];
            o[xo] = (uint8_t)((r * inv + 32768u) >> 16);
            o[xo + 1u] = (uint8_t)((g * inv + 32768u) >> 16);
            o[xo + 2u] = (uint8_t)((b * inv + 32768u) >> 16);
            sr[x] = r + pa[xo] - ps[xo];
            sg[x] = g + pa[xo + 1u] - ps[xo + 1u];
            sb[x] = b + pa[xo + 2u] - ps[xo + 2u];
        }
    }
}

static void sl_blur_transform_lowres(const uint8_t *src, int32_t count,
                                     const sl_backdrop_preset_t *preset, int dark_mode,
                                     float tint_opacity_override, uint8_t *dst) {
    float sat = preset->saturation;
    float tint_a = (tint_opacity_override >= 0.0f)
                       ? sl_clampf(tint_opacity_override, 0.0f, 1.0f)
                       : (dark_mode ? preset->dark_tint_alpha : preset->light_tint_alpha);
    float tr = (float)(dark_mode ? preset->dark_r : preset->light_r);
    float tg = (float)(dark_mode ? preset->dark_g : preset->light_g);
    float tb = (float)(dark_mode ? preset->dark_b : preset->light_b);
    float inv_tint = 1.0f - tint_a;

    /* Collapse saturation, luminance calibration and tint into one fixed-point
     * 16.16 linear transform.  Doing this arithmetic per output pixel in
     * floating point with lroundf() is what made a full-window backdrop
     * recomposite take tens of milliseconds; integer multiplies keep the same
     * image while avoiding float conversions in the upsample loop. */
    float inv_sat = 1.0f - sat;
    float lr = 0.2126f * inv_sat;
    float lg = 0.7152f * inv_sat;
    float lb = 0.0722f * inv_sat;
    float scale_r = dark_mode ? 0.90f : 0.95f;
    float scale_g = dark_mode ? 0.90f : 0.95f;
    float scale_b = dark_mode ? 0.92f : 0.95f;
    /* Fold the colour calibration, intermediate clamp bounds and final tint
     * alpha into the saturation matrix.  Clamping each pre-tint channel to
     * [0, 255] then blending with the tint is the same as clamping the folded
     * output to [tint, 255 * (1 - tint_alpha) + tint]. */
    float kr = (lr + sat) * scale_r;
    float kg = lg * scale_r;
    float kb = lb * scale_r;
    float gr = lr * scale_g;
    float gg = (lg + sat) * scale_g;
    float gb = lb * scale_g;
    float br = lr * scale_b;
    float bg = lg * scale_b;
    float bb = (lb + sat) * scale_b;
    int32_t m_rr = (int32_t)lroundf(kr * inv_tint * 65536.0f);
    int32_t m_rg = (int32_t)lroundf(kg * inv_tint * 65536.0f);
    int32_t m_rb = (int32_t)lroundf(kb * inv_tint * 65536.0f);
    int32_t m_gr = (int32_t)lroundf(gr * inv_tint * 65536.0f);
    int32_t m_gg = (int32_t)lroundf(gg * inv_tint * 65536.0f);
    int32_t m_gb = (int32_t)lroundf(gb * inv_tint * 65536.0f);
    int32_t m_br = (int32_t)lroundf(br * inv_tint * 65536.0f);
    int32_t m_bg = (int32_t)lroundf(bg * inv_tint * 65536.0f);
    int32_t m_bb = (int32_t)lroundf(bb * inv_tint * 65536.0f);
    int32_t tint_r_fp = (int32_t)lroundf(tr * tint_a * 65536.0f);
    int32_t tint_g_fp = (int32_t)lroundf(tg * tint_a * 65536.0f);
    int32_t tint_b_fp = (int32_t)lroundf(tb * tint_a * 65536.0f);
    int32_t off_r_fp =
        (int32_t)lroundf((dark_mode ? 0.0f : 12.0f) * inv_tint * 65536.0f) + tint_r_fp;
    int32_t off_g_fp =
        (int32_t)lroundf((dark_mode ? 0.0f : 12.0f) * inv_tint * 65536.0f) + tint_g_fp;
    int32_t off_b_fp =
        (int32_t)lroundf((dark_mode ? 0.0f : 13.0f) * inv_tint * 65536.0f) + tint_b_fp;
    int32_t lo_r = (tint_r_fp + 32768) >> 16;
    int32_t lo_g = (tint_g_fp + 32768) >> 16;
    int32_t lo_b = (tint_b_fp + 32768) >> 16;
    int32_t hi_r = ((int32_t)lroundf(255.0f * inv_tint * 65536.0f) + tint_r_fp + 32768) >> 16;
    int32_t hi_g = ((int32_t)lroundf(255.0f * inv_tint * 65536.0f) + tint_g_fp + 32768) >> 16;
    int32_t hi_b = ((int32_t)lroundf(255.0f * inv_tint * 65536.0f) + tint_b_fp + 32768) >> 16;

    for (int32_t i = 0; i < count; i++) {
        const uint8_t *sp = src + (size_t)i * 3u;
        int32_t r = sp[0];
        int32_t g = sp[1];
        int32_t b = sp[2];
        int32_t or_ = (m_rr * r + m_rg * g + m_rb * b + off_r_fp + 32768) >> 16;
        int32_t og = (m_gr * r + m_gg * g + m_gb * b + off_g_fp + 32768) >> 16;
        int32_t ob = (m_br * r + m_bg * g + m_bb * b + off_b_fp + 32768) >> 16;
        if (or_ < lo_r)
            or_ = lo_r;
        else if (or_ > hi_r)
            or_ = hi_r;
        if (og < lo_g)
            og = lo_g;
        else if (og > hi_g)
            og = hi_g;
        if (ob < lo_b)
            ob = lo_b;
        else if (ob > hi_b)
            ob = hi_b;
        uint8_t *dp = dst + (size_t)i * 3u;
        dp[0] = (uint8_t)or_;
        dp[1] = (uint8_t)og;
        dp[2] = (uint8_t)ob;
    }
}

/* Precompute horizontal bilinear taps in output pixels, then expand each
 * low-resolution row once.  Every expanded row is reused by the 4 output
 * rows that share it, cutting horizontal upsample work by ~4x. */
static inline void sl_blur_prep_scalar_pixel(uint8_t *dr, uint8_t *dg, uint8_t *db, int32_t x,
                                             const uint8_t *sr, int32_t xi0, int32_t xi1,
                                             int32_t tw) {
    int32_t ti = 256 - tw;
    dr[x] = (uint8_t)((sr[(size_t)xi0 * 3u] * ti + sr[(size_t)xi1 * 3u] * tw + 128) >> 8);
    dg[x] = (uint8_t)((sr[(size_t)xi0 * 3u + 1u] * ti + sr[(size_t)xi1 * 3u + 1u] * tw + 128) >> 8);
    db[x] = (uint8_t)((sr[(size_t)xi0 * 3u + 2u] * ti + sr[(size_t)xi1 * 3u + 2u] * tw + 128) >> 8);
}

/* Precompute horizontal bilinear taps in output pixels, then expand each
 * low-resolution row once.  Every expanded row is reused by the 4 output
 * rows that share it, cutting horizontal upsample work by ~4x.  Interior
 * 4-pixel groups share a fixed fractional phase, so aarch64 expands four
 * output pixels at once with NEON table gathers (#149). */
static void sl_blur_prepare_hblock(const uint8_t *restrict tf, int32_t dw, int32_t dh, int32_t rx0,
                                   int32_t ox, int32_t vw, int32_t *restrict xmap,
                                   uint8_t *restrict hblock) {
    int32_t dw_m1 = (dw > 1) ? (dw - 1) : 0;
    int32_t *xi0 = xmap;
    int32_t *xi1 = xmap + vw;
    int32_t *xw = xmap + (size_t)vw * 2u;
    for (int32_t x = 0; x < vw; x++) {
        int32_t fx8 = (ox + x - rx0) * 2 - 3;
        if (fx8 < 0)
            fx8 = 0;
        int32_t fx8_max = dw_m1 * 8;
        if (fx8 > fx8_max)
            fx8 = fx8_max;
        int32_t ix0 = fx8 >> 3;
        int32_t ix1 = (ix0 + 1 < dw) ? (ix0 + 1) : dw_m1;
        xi0[x] = ix0;
        xi1[x] = ix1;
        xw[x] = (fx8 & 7) << 5;
    }
    size_t plane = (size_t)vw * (size_t)dh;
    uint8_t *hr = hblock;
    uint8_t *hg = hblock + plane;
    uint8_t *hb = hblock + plane * 2u;

    int32_t x_start = 0;
    while (x_start < vw && (ox + x_start - rx0) * 2 - 3 < 0)
        x_start++;
    int32_t blocks = 0;
    int32_t q0 = 0;
#if defined(__aarch64__)
    int32_t phase = 0;
    if (x_start + 4 <= vw) {
        int32_t f0 = (ox + x_start - rx0) * 2 - 3;
        q0 = f0 >> 3;
        phase = f0 & 7;
        int32_t fx8_max = dw_m1 * 8;
        while (x_start + (blocks + 1) * 4 <= vw && f0 + 2 * (4 * blocks + 3) <= fx8_max &&
               (q0 + blocks) * 3 + 16 <= dw * 3)
            blocks++;
    }
    uint8x16_t li = vdupq_n_u8(0);
    uint8x16_t ri = vdupq_n_u8(0);
    uint16x8_t wll = vdupq_n_u16(0), wlh = vdupq_n_u16(0);
    uint16x8_t wrl = vdupq_n_u16(0), wrh = vdupq_n_u16(0);
    const uint16x8_t v128 = vdupq_n_u16(128u);
    if (blocks > 0) {
        uint8_t li_arr[16] = {0};
        uint8_t ri_arr[16] = {0};
        uint16_t wl_arr[16] = {0};
        uint16_t wr_arr[16] = {0};
        for (int32_t k = 0; k < 4; k++) {
            int32_t fk = phase + 2 * k;
            int32_t a = fk >> 3;
            int32_t b = a + 1;
            int32_t tw = (fk & 7) << 5;
            for (int32_t c = 0; c < 3; c++) {
                int32_t lane = c * 4 + k;
                li_arr[lane] = (uint8_t)(a * 3 + c);
                ri_arr[lane] = (uint8_t)(b * 3 + c);
                wl_arr[lane] = (uint16_t)(256 - tw);
                wr_arr[lane] = (uint16_t)tw;
            }
        }
        li = vld1q_u8(li_arr);
        ri = vld1q_u8(ri_arr);
        wll = vld1q_u16(wl_arr);
        wlh = vld1q_u16(wl_arr + 8);
        wrl = vld1q_u16(wr_arr);
        wrh = vld1q_u16(wr_arr + 8);
    }
#endif
    for (int32_t iy = 0; iy < dh; iy++) {
        const uint8_t *restrict sr = tf + (size_t)iy * (size_t)dw * 3u;
        uint8_t *restrict dr = hr + (size_t)iy * (size_t)vw;
        uint8_t *restrict dg = hg + (size_t)iy * (size_t)vw;
        uint8_t *restrict db = hb + (size_t)iy * (size_t)vw;
        int32_t x = 0;
#if defined(__aarch64__)
        for (; x < x_start; x++)
            sl_blur_prep_scalar_pixel(dr, dg, db, x, sr, xi0[x], xi1[x], xw[x]);
        for (int32_t b = 0; b < blocks; b++, x += 4) {
            const uint8_t *sp = sr + (size_t)(q0 + b) * 3u;
            uint8x16_t srcv = vld1q_u8(sp);
            uint8x16_t lv = vqtbl1q_u8(srcv, li);
            uint8x16_t rv = vqtbl1q_u8(srcv, ri);
            uint16x8_t l0 = vmovl_u8(vget_low_u8(lv));
            uint16x8_t r0 = vmovl_u8(vget_low_u8(rv));
            uint16x8_t l1 = vmovl_u8(vget_high_u8(lv));
            uint16x8_t r1 = vmovl_u8(vget_high_u8(rv));
            uint16x8_t s0 =
                vshrq_n_u16(vaddq_u16(vaddq_u16(vmulq_u16(l0, wll), vmulq_u16(r0, wrl)), v128), 8);
            uint16x8_t s1 =
                vshrq_n_u16(vaddq_u16(vaddq_u16(vmulq_u16(l1, wlh), vmulq_u16(r1, wrh)), v128), 8);
            uint8x16_t out = vcombine_u8(vmovn_u16(s0), vmovn_u16(s1));
            uint32x4_t u32 = vreinterpretq_u32_u8(out);
            uint32_t r4 = vgetq_lane_u32(u32, 0);
            uint32_t g4 = vgetq_lane_u32(u32, 1);
            uint32_t b4 = vgetq_lane_u32(u32, 2);
            memcpy(dr + x, &r4, sizeof(r4));
            memcpy(dg + x, &g4, sizeof(g4));
            memcpy(db + x, &b4, sizeof(b4));
        }
#endif
        for (; x < vw; x++)
            sl_blur_prep_scalar_pixel(dr, dg, db, x, sr, xi0[x], xi1[x], xw[x]);
    }
}

/* Render the transformed, bilinear-upsampled and rounded-corner-masked output
 * for a rectangle into a packed BGRA buffer (top byte = coverage*alpha). */
static void sl_blur_render_packed(const uint8_t *restrict hblock, int32_t dh, int32_t ry0,
                                  int32_t ox, int32_t oy, int32_t vw, int32_t vh, int32_t wx,
                                  int32_t wy, int32_t ww, int32_t wh, float corner_radius,
                                  float window_alpha, uint32_t *restrict out, uint8_t *apply_base,
                                  uint32_t apply_stride, sl_clip_rect_t apply_vis) {
    int32_t dh_m1 = (dh > 1) ? (dh - 1) : 0;
    size_t plane = (size_t)vw * (size_t)dh;
    const uint8_t *restrict hr = hblock;
    const uint8_t *restrict hg = hblock + plane;
    const uint8_t *restrict hb = hblock + plane * 2u;
    float cx = (float)wx + (float)ww * 0.5f;
    float cy = (float)wy + (float)wh * 0.5f;
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float cr = corner_radius;
    if (cr < 0.0f)
        cr = 0.0f;
    if (cr > hw)
        cr = hw;
    if (cr > hh)
        cr = hh;
    int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;
    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    int32_t win_a_u8 = (int32_t)lroundf(win_a * 255.0f);

    for (int32_t row = 0; row < vh; row++) {
        int32_t py = oy + row;
        int32_t fy8 = (py - ry0) * 2 - 3;
        if (fy8 < 0)
            fy8 = 0;
        int32_t fy8_max = dh_m1 * 8;
        if (fy8 > fy8_max)
            fy8 = fy8_max;
        int32_t iy0 = fy8 >> 3;
        int32_t iy1 = (iy0 + 1 < dh) ? (iy0 + 1) : dh_m1;
        int32_t wy_i = (fy8 & 7) << 5;
        int32_t wy_inv = 256 - wy_i;

        const uint8_t *restrict r0 = hr + (size_t)iy0 * (size_t)vw;
        const uint8_t *restrict r1 = hr + (size_t)iy1 * (size_t)vw;
        const uint8_t *restrict g0 = hg + (size_t)iy0 * (size_t)vw;
        const uint8_t *restrict g1 = hg + (size_t)iy1 * (size_t)vw;
        const uint8_t *restrict b0 = hb + (size_t)iy0 * (size_t)vw;
        const uint8_t *restrict b1 = hb + (size_t)iy1 * (size_t)vw;
        uint32_t *restrict drow = out + (size_t)row * (size_t)vw;
        int in_y_corner = (cr_band > 0) && ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);
        int apply_row = (apply_base != NULL && py >= apply_vis.y0 && py < apply_vis.y1);
        int32_t ax0 = 0, ax1 = 0;
        uint32_t *abase = NULL;
        if (apply_row) {
            ax0 = apply_vis.x0 > ox ? apply_vis.x0 - ox : 0;
            ax1 = apply_vis.x1 < ox + vw ? apply_vis.x1 - ox : vw;
            if (ax0 >= ax1) {
                apply_row = 0;
            } else {
                abase = (uint32_t *)(apply_base + (size_t)py * apply_stride) + ox;
            }
        }

        if (!in_y_corner && win_a_u8 >= 255) {
            int32_t x = 0;
#if defined(__aarch64__)
            const uint16_t wi = (uint16_t)wy_inv, wj = (uint16_t)wy_i;
            const uint16x8_t v128 = vdupq_n_u16(128u);
            const uint8x16_t va = vdupq_n_u8(255u);
            for (; x + 16 <= vw; x += 16) {
                uint8x16_t vr0 = vld1q_u8(r0 + x), vr1 = vld1q_u8(r1 + x);
                uint8x16_t vg0 = vld1q_u8(g0 + x), vg1 = vld1q_u8(g1 + x);
                uint8x16_t vb0 = vld1q_u8(b0 + x), vb1 = vld1q_u8(b1 + x);
                uint16x8_t rlo = vaddq_u16(vmulq_n_u16(vmovl_u8(vget_low_u8(vr0)), wi),
                                           vmulq_n_u16(vmovl_u8(vget_low_u8(vr1)), wj));
                uint16x8_t rhi = vaddq_u16(vmulq_n_u16(vmovl_u8(vget_high_u8(vr0)), wi),
                                           vmulq_n_u16(vmovl_u8(vget_high_u8(vr1)), wj));
                uint16x8_t glo = vaddq_u16(vmulq_n_u16(vmovl_u8(vget_low_u8(vg0)), wi),
                                           vmulq_n_u16(vmovl_u8(vget_low_u8(vg1)), wj));
                uint16x8_t ghi = vaddq_u16(vmulq_n_u16(vmovl_u8(vget_high_u8(vg0)), wi),
                                           vmulq_n_u16(vmovl_u8(vget_high_u8(vg1)), wj));
                uint16x8_t blo = vaddq_u16(vmulq_n_u16(vmovl_u8(vget_low_u8(vb0)), wi),
                                           vmulq_n_u16(vmovl_u8(vget_low_u8(vb1)), wj));
                uint16x8_t bhi = vaddq_u16(vmulq_n_u16(vmovl_u8(vget_high_u8(vb0)), wi),
                                           vmulq_n_u16(vmovl_u8(vget_high_u8(vb1)), wj));
                uint8x16_t rr = vcombine_u8(vmovn_u16(vshrq_n_u16(vaddq_u16(rlo, v128), 8)),
                                            vmovn_u16(vshrq_n_u16(vaddq_u16(rhi, v128), 8)));
                uint8x16_t gg = vcombine_u8(vmovn_u16(vshrq_n_u16(vaddq_u16(glo, v128), 8)),
                                            vmovn_u16(vshrq_n_u16(vaddq_u16(ghi, v128), 8)));
                uint8x16_t bb = vcombine_u8(vmovn_u16(vshrq_n_u16(vaddq_u16(blo, v128), 8)),
                                            vmovn_u16(vshrq_n_u16(vaddq_u16(bhi, v128), 8)));
                uint8x16x4_t st;
                st.val[0] = bb;
                st.val[1] = gg;
                st.val[2] = rr;
                st.val[3] = va;
                vst4q_u8((uint8_t *)(drow + x), st);
            }
#endif
            for (; x < vw; x++) {
                int32_t rr = (r0[x] * wy_inv + r1[x] * wy_i + 128) >> 8;
                int32_t gg = (g0[x] * wy_inv + g1[x] * wy_i + 128) >> 8;
                int32_t bb = (b0[x] * wy_inv + b1[x] * wy_i + 128) >> 8;
                drow[x] = (255u << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
            }
            if (apply_row)
                memcpy(abase + ax0, drow + ax0, (size_t)(ax1 - ax0) * 4u);
            continue;
        }
        for (int32_t x = 0; x < vw; x++) {
            int32_t px = ox + x;
            int32_t eff_a = win_a_u8;
            if (in_y_corner && ((px - wx) < cr_band || (wx + ww - 1 - px) < cr_band)) {
                float d = rounded_rect_sdf((float)px + 0.5f, (float)py + 0.5f, cx, cy, hw, hh, cr);
                float cov = sl_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f) {
                    drow[x] = 0;
                    continue;
                }
                eff_a = (int32_t)lroundf(cov * win_a * 255.0f);
                if (eff_a <= 0) {
                    drow[x] = 0;
                    continue;
                }
            }
            int32_t rr = (r0[x] * wy_inv + r1[x] * wy_i + 128) >> 8;
            int32_t gg = (g0[x] * wy_inv + g1[x] * wy_i + 128) >> 8;
            int32_t bb = (b0[x] * wy_inv + b1[x] * wy_i + 128) >> 8;
            drow[x] =
                ((uint32_t)eff_a << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
        }
        if (apply_row) {
            for (int32_t ax = ax0; ax < ax1; ax++) {
                uint32_t p = drow[ax];
                uint32_t a = p >> 24;
                if (a == 0u)
                    continue;
                if (a >= 255u)
                    abase[ax] = p;
                else
                    abase[ax] = blend_straight_over_bgra(abase[ax], (p >> 16) & 0xffu,
                                                         (p >> 8) & 0xffu, p & 0xffu, a);
            }
        }
    }
}

/* Apply the cached packed blur output to the damaged sub-rect only. */
static void sl_blur_apply_cached(uint8_t *base, uint32_t stride, const uint32_t *out, int32_t out_w,
                                 int32_t out_x0, int32_t out_y0, sl_clip_rect_t vis, int32_t wy,
                                 int32_t ww, int32_t wh, float corner_radius, float window_alpha) {
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float cr = corner_radius;
    if (cr < 0.0f)
        cr = 0.0f;
    if (cr > hw)
        cr = hw;
    if (cr > hh)
        cr = hh;
    int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;
    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    int32_t win_a_u8 = (int32_t)lroundf(win_a * 255.0f);
    int32_t n = vis.x1 - vis.x0;
    if (n <= 0)
        return;
    for (int32_t py = vis.y0; py < vis.y1; py++) {
        const uint32_t *srow =
            out + (size_t)(py - out_y0) * (size_t)out_w + (size_t)(vis.x0 - out_x0);
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride) + vis.x0;
        int in_y_corner = (cr_band > 0) && ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);
        if (!in_y_corner && win_a_u8 >= 255) {
            memcpy(drow, srow, (size_t)n * 4u);
            continue;
        }
        for (int32_t x = 0; x < n; x++) {
            uint32_t p = srow[x];
            uint32_t a = p >> 24;
            if (a == 0u)
                continue;
            if (a >= 255u) {
                drow[x] = p;
            } else {
                drow[x] = blend_straight_over_bgra(drow[x], (p >> 16) & 0xffu, (p >> 8) & 0xffu,
                                                   p & 0xffu, a);
            }
        }
    }
}

static inline uint32_t sl_sample_bgra_bilinear(const uint32_t *src, int32_t sw, int32_t sh,
                                               float fx, float fy) {
    if (fx < 0.0f)
        fx = 0.0f;
    if (fy < 0.0f)
        fy = 0.0f;
    if (fx > (float)(sw - 1))
        fx = (float)(sw - 1);
    if (fy > (float)(sh - 1))
        fy = (float)(sh - 1);
    int32_t x0 = (int32_t)fx;
    int32_t y0 = (int32_t)fy;
    int32_t x1 = (x0 + 1 < sw) ? (x0 + 1) : x0;
    int32_t y1 = (y0 + 1 < sh) ? (y0 + 1) : y0;
    float tx = fx - (float)x0;
    float ty = fy - (float)y0;
    uint32_t c00 = src[(size_t)y0 * (size_t)sw + (size_t)x0];
    uint32_t c10 = src[(size_t)y0 * (size_t)sw + (size_t)x1];
    uint32_t c01 = src[(size_t)y1 * (size_t)sw + (size_t)x0];
    uint32_t c11 = src[(size_t)y1 * (size_t)sw + (size_t)x1];
    float w00 = (1.0f - tx) * (1.0f - ty);
    float w10 = tx * (1.0f - ty);
    float w01 = (1.0f - tx) * ty;
    float w11 = tx * ty;
    float b = (float)(c00 & 0xFFu) * w00 + (float)(c10 & 0xFFu) * w10 +
              (float)(c01 & 0xFFu) * w01 + (float)(c11 & 0xFFu) * w11;
    float g = (float)((c00 >> 8) & 0xFFu) * w00 + (float)((c10 >> 8) & 0xFFu) * w10 +
              (float)((c01 >> 8) & 0xFFu) * w01 + (float)((c11 >> 8) & 0xFFu) * w11;
    float r = (float)((c00 >> 16) & 0xFFu) * w00 + (float)((c10 >> 16) & 0xFFu) * w10 +
              (float)((c01 >> 16) & 0xFFu) * w01 + (float)((c11 >> 16) & 0xFFu) * w11;
    uint32_t rb = (uint32_t)(b < 0.0f ? 0.0f : (b > 255.0f ? 255.0f : b + 0.5f));
    uint32_t rg = (uint32_t)(g < 0.0f ? 0.0f : (g > 255.0f ? 255.0f : g + 0.5f));
    uint32_t rr = (uint32_t)(r < 0.0f ? 0.0f : (r > 255.0f ? 255.0f : r + 0.5f));
    return 0xFF000000u | (rr << 16) | (rg << 8) | rb;
}

/* Golden Gate Liquid Glass lens refraction for SL_BACKDROP_MATERIAL_DOCK:
 * warps live framebuffer pixels inward along the rounded-pill SDF perimeter
 * meniscus, applies gentle glass vibrancy + low-opacity tint, and adds a
 * subtle top/bottom Fresnel specular rim. */
static void sl_backdrop_dock_liquid_lens_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                                              uint32_t stride, sl_clip_rect_t vis, int32_t wx,
                                              int32_t wy, int32_t ww, int32_t wh,
                                              float corner_radius, uint32_t tr, uint32_t tg,
                                              uint32_t tb, uint32_t a_u8, float sat,
                                              float window_alpha, float scale) {
    float max_disp = 7.5f * scale;
    int32_t pad = (int32_t)ceilf(max_disp) + 2;
    int32_t sx0 = vis.x0 - pad;
    int32_t sy0 = vis.y0 - pad;
    int32_t sx1 = vis.x1 + pad;
    int32_t sy1 = vis.y1 + pad;
    if (sx0 < 0)
        sx0 = 0;
    if (sy0 < 0)
        sy0 = 0;
    if (sx1 > (int32_t)fb_w)
        sx1 = (int32_t)fb_w;
    if (sy1 > (int32_t)fb_h)
        sy1 = (int32_t)fb_h;
    int32_t sw = sx1 - sx0;
    int32_t sh = sy1 - sy0;
    if (sw <= 0 || sh <= 0)
        return;

    uint32_t *snap = (uint32_t *)malloc((size_t)sw * (size_t)sh * sizeof(uint32_t));
    if (snap == NULL)
        return;
    for (int32_t y = 0; y < sh; y++) {
        const uint32_t *srow = (const uint32_t *)(base + (size_t)(sy0 + y) * stride);
        memcpy(snap + (size_t)y * (size_t)sw, srow + sx0, (size_t)sw * sizeof(uint32_t));
    }

    float cx = (float)wx + (float)ww * 0.5f;
    float cy = (float)wy + (float)wh * 0.5f;
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float cr = corner_radius;
    if (cr < 0.0f)
        cr = 0.0f;
    if (cr > hw)
        cr = hw;
    if (cr > hh)
        cr = hh;
    float rim_band = 13.0f * scale;
    if (rim_band > hh * 0.45f)
        rim_band = hh * 0.45f;
    if (rim_band < 4.0f)
        rim_band = 4.0f;
    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    if (sat < 1.0f)
        sat = 1.0f;
    if (sat > 1.6f)
        sat = 1.6f;

    for (int32_t py = vis.y0; py < vis.y1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        float fy = (float)py + 0.5f;
        for (int32_t px = vis.x0; px < vis.x1; px++) {
            float fx = (float)px + 0.5f;
            float d = rounded_rect_sdf(fx, fy, cx, cy, hw, hh, cr);
            if (d >= 0.5f)
                continue;
            float cov = (d > -0.5f) ? (0.5f - d) : 1.0f;
            float eff_cov = cov * win_a;
            if (eff_cov <= 0.002f)
                continue;

            float depth = -d;
            uint32_t bg = snap[(size_t)(py - sy0) * (size_t)sw + (size_t)(px - sx0)];
            uint32_t glass_px = bg;
            float rim_spec = 0.0f;

            if (depth < rim_band) {
                /* Analytic SDF outward normal via central difference (fast & smooth). */
                float gx = rounded_rect_sdf(fx + 0.5f, fy, cx, cy, hw, hh, cr) -
                           rounded_rect_sdf(fx - 0.5f, fy, cx, cy, hw, hh, cr);
                float gy = rounded_rect_sdf(fx, fy + 0.5f, cx, cy, hw, hh, cr) -
                           rounded_rect_sdf(fx, fy - 0.5f, cx, cy, hw, hh, cr);
                float glen = sqrtf(gx * gx + gy * gy);
                if (glen > 1e-4f) {
                    gx /= glen;
                    gy /= glen;
                }
                float u = sl_clampf(1.0f - (depth / rim_band), 0.0f, 1.0f);
                /* Cubic meniscus refraction profile: strongest bend at glass edge. */
                float disp = u * u * (3.0f - 2.0f * u) * max_disp;
                float u_x = (float)(px - sx0) - gx * disp;
                float u_y = (float)(py - sy0) - gy * disp;
                glass_px = sl_sample_bgra_bilinear(snap, sw, sh, u_x, u_y);

                /* Fresnel specular highlight along top/bottom glass rim. */
                float edge_hi = (depth < 2.5f * scale) ? (1.0f - depth / (2.5f * scale)) : 0.0f;
                float dir_boost = (gy < -0.25f) ? 1.0f : ((gy > 0.25f) ? 0.55f : 0.35f);
                rim_spec = edge_hi * edge_hi * dir_boost * 0.26f;
            }

            /* Gentle saturation/vibrancy lift through the glass. */
            float pb = (float)(glass_px & 0xFFu);
            float pg = (float)((glass_px >> 8) & 0xFFu);
            float pr = (float)((glass_px >> 16) & 0xFFu);
            float luma = 0.299f * pr + 0.587f * pg + 0.114f * pb;
            pr = luma + (pr - luma) * sat;
            pg = luma + (pg - luma) * sat;
            pb = luma + (pb - luma) * sat;
            if (rim_spec > 0.001f) {
                pr += (255.0f - pr) * rim_spec;
                pg += (255.0f - pg) * rim_spec;
                pb += (255.0f - pb) * rim_spec;
            }
            uint32_t gr = (uint32_t)(pr < 0.0f ? 0.0f : (pr > 255.0f ? 255.0f : pr + 0.5f));
            uint32_t gg = (uint32_t)(pg < 0.0f ? 0.0f : (pg > 255.0f ? 255.0f : pg + 0.5f));
            uint32_t gb = (uint32_t)(pb < 0.0f ? 0.0f : (pb > 255.0f ? 255.0f : pb + 0.5f));
            uint32_t out_px = 0xFF000000u | (gr << 16) | (gg << 8) | gb;
            if (a_u8 > 0)
                out_px = blend_straight_over_bgra(out_px, tr, tg, tb, a_u8);
            if (eff_cov < 0.999f) {
                uint32_t ca = (uint32_t)lroundf(eff_cov * 255.0f);
                out_px = blend_straight_over_bgra(bg, (out_px >> 16) & 0xFFu,
                                                  (out_px >> 8) & 0xFFu, out_px & 0xFFu, ca);
            }
            drow[px] = out_px;
        }
    }
    free(snap);
}

void sl_backdrop_apply_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                            sl_clip_rect_t dirty, uint32_t cache_key, int32_t wx, int32_t wy,
                            int32_t ww, int32_t wh, int32_t material, int dark_mode,
                            float blur_radius_override, float corner_radius,
                            float tint_opacity_override, float window_alpha, float scale) {
    if (base == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.0f)
        return;
    if (material <= SL_BACKDROP_MATERIAL_NONE || material > SL_BACKDROP_MATERIAL_MAX)
        return;

    sl_clip_rect_t screen = {0, 0, (int32_t)fb_w, (int32_t)fb_h};
    sl_clip_rect_t wrect = {wx, wy, wx + ww, wy + wh};
    sl_clip_rect_t fvis = sl_clip_intersect(wrect, screen);
    if (fvis.x0 >= fvis.x1 || fvis.y0 >= fvis.y1)
        return;
    sl_clip_rect_t vis = sl_clip_intersect(dirty, fvis);
    if (vis.x0 >= vis.x1 || vis.y0 >= vis.y1)
        return;

    sl_backdrop_preset_t preset;
    sl_backdrop_get_preset(material, &preset);
    if (scale < 1.0f)
        scale = 1.0f;

    /* Fast path (DEFAULT): backdrop blur is OFF -> allocate 0 blur bytes and
     * render crisp warm elevated Harmony materials with AA SDF rounded corners. */
    if (!sl_backdrop_blur_is_enabled()) {
        float tint_a;
        if (tint_opacity_override >= 0.0f) {
            tint_a = sl_clampf(tint_opacity_override, 0.0f, 1.0f);
        } else if (material == SL_BACKDROP_MATERIAL_SIDEBAR ||
                   material == SL_BACKDROP_MATERIAL_TITLEBAR) {
            /* Harmony Tier 1: opaque warm elevated surfaces for high WCAG legibility */
            tint_a = 1.0f;
        } else if (material == SL_BACKDROP_MATERIAL_FULLSCREEN_UI) {
            tint_a = dark_mode ? 0.58f : 0.62f;
        } else if (material == SL_BACKDROP_MATERIAL_DOCK || material == SL_BACKDROP_MATERIAL_MENU ||
                   material == SL_BACKDROP_MATERIAL_POPOVER ||
                   material == SL_BACKDROP_MATERIAL_HUD_WINDOW) {
            /* Tahoe / Golden Gate glass: preserve translucent tint from theme material */
            tint_a = dark_mode ? preset.dark_tint_alpha : preset.light_tint_alpha;
        } else if (material == SL_BACKDROP_MATERIAL_MENUBAR) {
            /* Tahoe / Golden Gate top bar: fully transparent when blur is OFF */
            tint_a = 0.0f;
        } else {
            /* Fallback: crisp elevated surface from theme data */
            tint_a = sl_backdrop_get_theme_data()->no_blur_tint_alpha[dark_mode ? 1 : 0];
        }
        if (sl_backdrop_get_harmony_high_contrast() &&
            material != SL_BACKDROP_MATERIAL_FULLSCREEN_UI)
            tint_a = 1.0f;
        float eff_a = sl_clampf(tint_a, 0.0f, 1.0f) * sl_clampf(window_alpha, 0.0f, 1.0f);
        uint32_t tr = (uint32_t)(dark_mode ? preset.dark_r : preset.light_r);
        uint32_t tg = (uint32_t)(dark_mode ? preset.dark_g : preset.light_g);
        uint32_t tb = (uint32_t)(dark_mode ? preset.dark_b : preset.light_b);
        uint32_t a_u8 = (uint32_t)lroundf(eff_a * 255.0f);

        if (material == SL_BACKDROP_MATERIAL_DOCK && !sl_backdrop_get_harmony_high_contrast()) {
            sl_backdrop_dock_liquid_lens_bgra(base, fb_w, fb_h, stride, vis, wx, wy, ww, wh,
                                              corner_radius, tr, tg, tb, a_u8, preset.saturation,
                                              window_alpha, scale);
            return;
        }

        float cx = (float)wx + (float)ww * 0.5f;
        float cy = (float)wy + (float)wh * 0.5f;
        float hw = (float)ww * 0.5f;
        float hh = (float)wh * 0.5f;
        float cr = corner_radius;
        if (cr < 0.0f)
            cr = 0.0f;
        if (cr > hw)
            cr = hw;
        if (cr > hh)
            cr = hh;
        int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;

        for (int32_t py = vis.y0; py < vis.y1; py++) {
            int in_y_corner =
                (cr_band > 0) && ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);
            uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
            for (int32_t px = vis.x0; px < vis.x1; px++) {
                uint32_t pa = a_u8;
                if (in_y_corner && ((px - wx) < cr_band || (wx + ww - 1 - px) < cr_band)) {
                    float d =
                        rounded_rect_sdf((float)px + 0.5f, (float)py + 0.5f, cx, cy, hw, hh, cr);
                    if (d >= 0.5f)
                        continue;
                    if (d > -0.5f) {
                        float cov = 0.5f - d;
                        pa = (uint32_t)lroundf((float)pa * cov);
                        if (pa == 0)
                            continue;
                    }
                }
                drow[px] = blend_straight_over_bgra(drow[px], tr, tg, tb, pa);
            }
        }
        return;
    }

    float blur_r = sl_backdrop_resolve_blur_radius(material, blur_radius_override, scale);
    int32_t rad_qtr = sl_backdrop_blur_quarter_radius(blur_r);
    int32_t pad = sl_backdrop_blur_pad(blur_r);

    /* Padded source ROI around the full visible frame, clamped strictly to the
     * framebuffer (zero edge bleed).  Caching uses the full frame so unchanged
     * backdrops can reuse one complete blurred result across partial clips. */
    int32_t rx0 = fvis.x0 - pad;
    if (rx0 < 0)
        rx0 = 0;
    int32_t ry0 = fvis.y0 - pad;
    if (ry0 < 0)
        ry0 = 0;
    int32_t rx1 = fvis.x1 + pad;
    if (rx1 > (int32_t)fb_w)
        rx1 = (int32_t)fb_w;
    int32_t ry1 = fvis.y1 + pad;
    if (ry1 > (int32_t)fb_h)
        ry1 = (int32_t)fb_h;
    int32_t rw = rx1 - rx0;
    int32_t rh = ry1 - ry0;
    if (rw <= 0 || rh <= 0)
        return;
    int32_t dw = (rw + 3) / 4;
    int32_t dh = (rh + 3) / 4;
    if (dw < 1)
        dw = 1;
    if (dh < 1)
        dh = 1;
    int32_t fvw = fvis.x1 - fvis.x0;
    int32_t fvh = fvis.y1 - fvis.y0;
    size_t need_low = (size_t)dw * (size_t)dh * 3u;
    size_t need_out = (size_t)fvw * (size_t)fvh * 4u;
    size_t need_xmap = (size_t)fvw * 3u * sizeof(int32_t);
    size_t need_hblock = (size_t)fvw * (size_t)dh * 3u;
    int cache_out = 0;
    sl_backdrop_cache_entry_t *ce =
        bd_cache_acquire(cache_key, need_low, need_out, need_xmap, need_hblock, &cache_out);
    if (ce == NULL)
        return;

    uint64_t h = 0;
    int low_hit = 0;
    if (cache_key != 0) {
        h = hash_fb_roi(base, stride, rx0, ry0, rx1, ry1, rad_qtr);
        low_hit = (ce->src_hash == h && ce->rx0 == rx0 && ce->ry0 == ry0 && ce->rw == rw &&
                   ce->rh == rh && ce->dw == dw && ce->dh == dh && ce->rad_half == rad_qtr);
    }
    if (!low_hit) {
        g_bd_src_misses++;
        downsample_4x_rgb(base, stride, rx0, ry0, rx1, ry1, ce->buf_a, dw, dh);
        /* 2-pass separable box blur at 4x downsample (fast & smooth Gaussian approx). */
        int32_t r1 = rad_qtr;
        int32_t r2 = rad_qtr > 1 ? rad_qtr : 1;
        box_blur_h_rgb(ce->buf_a, ce->buf_b, dw, dh, r1);
        box_blur_v_rgb(ce->buf_b, ce->buf_a, dw, dh, r1);
        box_blur_h_rgb(ce->buf_a, ce->buf_b, dw, dh, r2);
        box_blur_v_rgb(ce->buf_b, ce->buf_a, dw, dh, r2);
        ce->src_hash = h;
        ce->rx0 = rx0;
        ce->ry0 = ry0;
        ce->rw = rw;
        ce->rh = rh;
        ce->dw = dw;
        ce->dh = dh;
        ce->rad_half = rad_qtr;
        ce->out_valid = 0;
    }

    uint32_t theme_gen = sl_backdrop_get_theme_data()->theme_gen;
    if (cache_out) {
        int out_hit = (cache_key != 0 && ce->out_valid && ce->out_x0 == fvis.x0 &&
                       ce->out_y0 == fvis.y0 && ce->out_w == fvw && ce->out_h == fvh &&
                       ce->out_material == material && ce->out_dark == dark_mode &&
                       ce->out_theme_gen == theme_gen && ce->out_scale == scale &&
                       ce->out_blur_r == blur_r && ce->out_corner == corner_radius &&
                       ce->out_tint == tint_opacity_override && ce->out_alpha == window_alpha);
        if (!out_hit) {
            g_bd_out_misses++;
            sl_blur_transform_lowres(ce->buf_a, dw * dh, &preset, dark_mode, tint_opacity_override,
                                     ce->buf_b);
            sl_blur_prepare_hblock(ce->buf_b, dw, dh, rx0, fvis.x0, fvw, ce->xmap, ce->hblock);
            sl_blur_render_packed(ce->hblock, dh, ry0, fvis.x0, fvis.y0, fvw, fvh, wx, wy, ww, wh,
                                  corner_radius, window_alpha, (uint32_t *)ce->out_buf, base,
                                  stride, vis);
            ce->out_valid = 1;
            ce->out_x0 = fvis.x0;
            ce->out_y0 = fvis.y0;
            ce->out_w = fvw;
            ce->out_h = fvh;
            ce->out_material = material;
            ce->out_dark = dark_mode;
            ce->out_theme_gen = theme_gen;
            ce->out_scale = scale;
            ce->out_blur_r = blur_r;
            ce->out_corner = corner_radius;
            ce->out_tint = tint_opacity_override;
            ce->out_alpha = window_alpha;
        } else {
            g_bd_out_hits++;
            sl_blur_apply_cached(base, stride, (const uint32_t *)ce->out_buf, fvw, fvis.x0, fvis.y0,
                                 vis, wy, ww, wh, corner_radius, window_alpha);
        }
        if (material == SL_BACKDROP_MATERIAL_DOCK && !sl_backdrop_get_harmony_high_contrast()) {
            sl_backdrop_dock_liquid_lens_bgra(base, fb_w, fb_h, stride, vis, wx, wy, ww, wh,
                                              corner_radius, 0, 0, 0, 0, 1.04f, window_alpha,
                                              scale);
        }
        return;
    }

    /* Very large frames (2x full-screen) exceed the output cache budget: render
     * the transformed blur directly into the damaged rect, like before. */
    sl_blur_transform_lowres(ce->buf_a, dw * dh, &preset, dark_mode, tint_opacity_override,
                             ce->buf_b);
    int32_t ovw = vis.x1 - vis.x0;
    int32_t ovh = vis.y1 - vis.y0;
    size_t large_need_xmap = (size_t)ovw * 3u * sizeof(int32_t);
    size_t plane = (size_t)ovw * (size_t)dh;
    size_t large_need_hblock = plane * 3u;
    if (large_need_xmap > g_bd_large_xmap_cap) {
        int32_t *nx = (int32_t *)realloc(g_bd_large_xmap, large_need_xmap);
        if (nx == NULL)
            return;
        g_bd_large_xmap = nx;
        g_bd_large_xmap_cap = large_need_xmap;
    }
    if (large_need_hblock > g_bd_large_hblock_cap) {
        uint8_t *nh = (uint8_t *)realloc(g_bd_large_hblock, large_need_hblock);
        if (nh == NULL)
            return;
        g_bd_large_hblock = nh;
        g_bd_large_hblock_cap = large_need_hblock;
    }
    int32_t *xmap = g_bd_large_xmap;
    uint8_t *hblock = g_bd_large_hblock;
    sl_blur_prepare_hblock(ce->buf_b, dw, dh, rx0, vis.x0, ovw, xmap, hblock);
    int32_t dh_m1 = (dh > 1) ? (dh - 1) : 0;
    const uint8_t *hr = hblock;
    const uint8_t *hg = hblock + plane;
    const uint8_t *hb = hblock + plane * 2u;
    float cx = (float)wx + (float)ww * 0.5f;
    float cy = (float)wy + (float)wh * 0.5f;
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float cr = corner_radius;
    if (cr < 0.0f)
        cr = 0.0f;
    if (cr > hw)
        cr = hw;
    if (cr > hh)
        cr = hh;
    int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;
    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    int32_t win_a_u8 = (int32_t)lroundf(win_a * 255.0f);
    (void)ovh;
    for (int32_t py = vis.y0; py < vis.y1; py++) {
        int32_t fy8 = (py - ry0) * 2 - 3;
        if (fy8 < 0)
            fy8 = 0;
        int32_t fy8_max = dh_m1 * 8;
        if (fy8 > fy8_max)
            fy8 = fy8_max;
        int32_t iy0 = fy8 >> 3;
        int32_t iy1 = (iy0 + 1 < dh) ? (iy0 + 1) : dh_m1;
        int32_t wy_i = (fy8 & 7) << 5;
        int32_t wy_inv = 256 - wy_i;
        const uint8_t *r0 = hr + (size_t)iy0 * (size_t)ovw;
        const uint8_t *r1 = hr + (size_t)iy1 * (size_t)ovw;
        const uint8_t *g0 = hg + (size_t)iy0 * (size_t)ovw;
        const uint8_t *g1 = hg + (size_t)iy1 * (size_t)ovw;
        const uint8_t *b0 = hb + (size_t)iy0 * (size_t)ovw;
        const uint8_t *b1 = hb + (size_t)iy1 * (size_t)ovw;
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        int in_y_corner = (cr_band > 0) && ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);
        if (!in_y_corner && win_a_u8 >= 255) {
            uint32_t *out = drow + vis.x0;
            for (int32_t x = 0; x < ovw; x++) {
                int32_t rr = (r0[x] * wy_inv + r1[x] * wy_i + 128) >> 8;
                int32_t gg = (g0[x] * wy_inv + g1[x] * wy_i + 128) >> 8;
                int32_t bb = (b0[x] * wy_inv + b1[x] * wy_i + 128) >> 8;
                out[x] = (255u << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
            }
            continue;
        }
        for (int32_t x = 0; x < ovw; x++) {
            int32_t px = vis.x0 + x;
            int32_t eff_a = win_a_u8;
            if (in_y_corner && ((px - wx) < cr_band || (wx + ww - 1 - px) < cr_band)) {
                float d = rounded_rect_sdf((float)px + 0.5f, (float)py + 0.5f, cx, cy, hw, hh, cr);
                float cov = sl_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f)
                    continue;
                eff_a = (int32_t)lroundf(cov * win_a * 255.0f);
                if (eff_a <= 0)
                    continue;
            }
            int32_t rr = (r0[x] * wy_inv + r1[x] * wy_i + 128) >> 8;
            int32_t gg = (g0[x] * wy_inv + g1[x] * wy_i + 128) >> 8;
            int32_t bb = (b0[x] * wy_inv + b1[x] * wy_i + 128) >> 8;
            if (eff_a >= 255) {
                drow[px] = (255u << 24) | ((uint32_t)rr << 16) | ((uint32_t)gg << 8) | (uint32_t)bb;
            } else {
                drow[px] = blend_straight_over_bgra(drow[px], (uint32_t)rr, (uint32_t)gg,
                                                    (uint32_t)bb, (uint32_t)eff_a);
            }
        }
    }
}

/* -------------------------------------------------------------------------
 * Reference window shadow model: gaussian of the rounded window shape with
 * vertical offset, outer rim cut by window alpha, white inner rim and a
 * nine-part cached mask (corners, edges, centre).  Active and inactive sets
 * come from HarmonyMetrics; per-field overrides merge into the active set.
 * ------------------------------------------------------------------------- */

void sl_shadow_default_params_style(int style, int focused, sl_shadow_params_t *out) {
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    out->focused = focused ? 1 : 0;
    out->style = style;
    out->rim_color = 0x000000u;
    out->inner_rim_color = 0xFFFFFFu;
    out->rim_style = 1; /* hard rim */
    out->content_aware = 1;
    if (style == SL_SHADOW_STYLE_BORDERLESS_PANEL) {
        out->std_dev = (float)HM_SHADOW_STDEV_BORDERLESS_PT;
        out->density = (float)HM_SHADOW_DENSITY_BORDERLESS;
        out->offset_x = 0;
        out->offset_y = (int32_t)HM_SHADOW_OFFSET_BORDERLESS_PT;
        out->rim_density = (float)HM_SHADOW_RIM_DENSITY_BORDERLESS;
        out->rim_radius = (float)HM_SHADOW_RIM_RADIUS_BORDERLESS_PT;
        out->inner_rim_density = (float)HM_SHADOW_INNER_RIM_DENSITY_BORDERLESS;
        out->inner_rim_radius = (float)HM_SHADOW_INNER_RIM_RADIUS_BORDERLESS_PT;
        return;
    }
    if (style != SL_SHADOW_STYLE_TITLED) {
        out->style = SL_SHADOW_STYLE_NONE;
        return;
    }
    if (focused) {
        out->std_dev = (float)HM_SHADOW_STDEV_ACTIVE_PT;
        out->density = (float)HM_SHADOW_DENSITY_ACTIVE;
        out->offset_x = 0;
        out->offset_y = (int32_t)HM_SHADOW_OFFSET_ACTIVE_PT;
        out->rim_density = (float)HM_SHADOW_RIM_DENSITY_ACTIVE;
        out->rim_radius = (float)HM_SHADOW_RIM_RADIUS_ACTIVE_PT;
        out->inner_rim_density = (float)HM_SHADOW_INNER_RIM_DENSITY_ACTIVE;
        out->inner_rim_radius = (float)HM_SHADOW_INNER_RIM_RADIUS_ACTIVE_PT;
    } else {
        out->std_dev = (float)HM_SHADOW_STDEV_INACTIVE_PT;
        out->density = (float)HM_SHADOW_DENSITY_INACTIVE;
        out->offset_x = 0;
        out->offset_y = (int32_t)HM_SHADOW_OFFSET_INACTIVE_PT;
        out->rim_density = (float)HM_SHADOW_RIM_DENSITY_INACTIVE;
        out->rim_radius = (float)HM_SHADOW_RIM_RADIUS_INACTIVE_PT;
        out->inner_rim_density = (float)HM_SHADOW_INNER_RIM_DENSITY_INACTIVE;
        out->inner_rim_radius = (float)HM_SHADOW_INNER_RIM_RADIUS_INACTIVE_PT;
    }
}

void sl_shadow_default_params(int focused, sl_shadow_params_t *out) {
    sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, focused, out);
}

/* Resolve a window snapshot's shadow dictionary into concrete parameters.
 * Returns 0 for hasShadow=NO (zero shadow properties) and for untitled
 * windows with no custom/backdrop shadow. */
int sl_shadow_resolve_window(int focused, int titled, int opaque, int has_backdrop, int custom,
                             float std_dev, float density, int32_t offset_x, int32_t offset_y,
                             int32_t flags, sl_shadow_params_t *out) {
    if (out == NULL)
        return 0;
    if (custom && std_dev <= 0.0f && density <= 0.0f) {
        memset(out, 0, sizeof(*out));
        out->focused = focused ? 1 : 0;
        out->style = SL_SHADOW_STYLE_NONE;
        return 0;
    }
    (void)opaque; /* transparent borderless shells now resolve by shape policy */
    int style;
    if (titled)
        style = SL_SHADOW_STYLE_TITLED;
    else if (has_backdrop || custom)
        style = SL_SHADOW_STYLE_BORDERLESS_PANEL;
    else
        return 0; /* hasShadow=NO / no shadow properties */
    int style_focused = focused;
    if (custom && titled) {
        /* AppKit sends the active/inactive titled dictionaries as-is; keep the
         * matching rim set even if server focus is a frame behind. */
        if (fabsf(std_dev - (float)HM_SHADOW_STDEV_INACTIVE_PT) < 0.01f &&
            fabsf(density - (float)HM_SHADOW_DENSITY_INACTIVE) < 0.01f)
            style_focused = 0;
        else if (fabsf(std_dev - (float)HM_SHADOW_STDEV_ACTIVE_PT) < 0.01f &&
                 fabsf(density - (float)HM_SHADOW_DENSITY_ACTIVE) < 0.01f)
            style_focused = 1;
    }
    sl_shadow_default_params_style(style, style_focused, out);
    if (custom) {
        out->custom = 1;
        out->std_dev = std_dev;
        out->density = density;
        out->offset_x = offset_x;
        out->offset_y = offset_y;
        out->flags = flags;
    }
    out->clip_top = (flags & SL_SHADOW_FLAG_CLIP_TOP) ? 1 : 0;
    return 1;
}

void sl_shadow_merge_override(sl_shadow_params_t *dst, const sl_shadow_params_t *src,
                              uint32_t field_mask) {
    if (dst == NULL || src == NULL)
        return;
    if (field_mask & (1u << 0))
        dst->std_dev = src->std_dev;
    if (field_mask & (1u << 1))
        dst->density = src->density;
    if (field_mask & (1u << 2))
        dst->offset_x = src->offset_x;
    if (field_mask & (1u << 3))
        dst->offset_y = src->offset_y;
    if (field_mask & (1u << 4))
        dst->rim_density = src->rim_density;
    if (field_mask & (1u << 5))
        dst->rim_radius = src->rim_radius;
    if (field_mask & (1u << 6))
        dst->inner_rim_density = src->inner_rim_density;
    if (field_mask & (1u << 7))
        dst->inner_rim_radius = src->inner_rim_radius;
    if (field_mask & (1u << 8))
        dst->rim_color = src->rim_color;
    if (field_mask & (1u << 9))
        dst->inner_rim_color = src->inner_rim_color;
    if (field_mask & (1u << 10))
        dst->rim_style = src->rim_style;
    if (field_mask & (1u << 11))
        dst->clip_top = src->clip_top;
    if (field_mask & (1u << 12))
        dst->content_aware = src->content_aware;
}

static float sl_shadow_effective_stdev(float std_dev, float scale) {
    float sd = sl_clampf(std_dev, 0.0f, (float)HM_SHADOW_MAX_STDEV);
    if (!(scale > 1.0f))
        scale = 1.0f;
    sd *= scale;
    if (sd > (float)HM_SHADOW_MAX_STDEV)
        sd = (float)HM_SHADOW_MAX_STDEV;
    return sd;
}

int32_t sl_shadow_radius_px(float std_dev, float scale) {
    return (int32_t)lroundf(sl_shadow_effective_stdev(std_dev, scale) *
                            (float)HM_SHADOW_RADIUS_SCALE);
}

float sl_shadow_sigma_px(float std_dev, float scale) {
    return sl_shadow_effective_stdev(std_dev, scale);
}

typedef struct sl_shadow_sample {
    uint16_t s;
    uint16_t r;
    uint16_t g;
    uint8_t cov;
    uint8_t reserved;
} sl_shadow_sample_t;

typedef struct sl_shadow_geom {
    float cx, cy, hw, hh, cr;
    float stdev, ox, oy, outer_w, inner_w;
} sl_shadow_geom_t;

/* True separable Gaussian blur of a rounded rectangle.  For each row inside
 * the shape the horizontal extent is an interval; blurring that interval with
 * a Gaussian is an error-function difference.  The constant-width middle band
 * integrates vertically in closed form; the top and bottom corner bands are
 * integrated with 12-point Gauss-Legendre quadrature.  Unlike erfc(distance
 * to edge), this has no diagonal crease inside the bottom corners. */
static const float kSlShadowGLNodes[12] = {
    0.981560634f,  0.904117256f,  0.769902674f,  0.587317954f,  0.367831499f,  0.125233409f,
    -0.125233409f, -0.367831499f, -0.587317954f, -0.769902674f, -0.904117256f, -0.981560634f,
};
static const float kSlShadowGLWeights[12] = {
    0.047175336f, 0.106939326f, 0.160078329f, 0.203167427f, 0.233492537f, 0.249147046f,
    0.249147046f, 0.233492537f, 0.203167427f, 0.160078329f, 0.106939326f, 0.047175336f,
};

static inline float sl_shadow_norm_cdf(float z) {
    if (z >= 0.0f)
        return 1.0f - 0.5f * erfcf(z * 0.7071067811865475f);
    return 0.5f * erfcf(-z * 0.7071067811865475f);
}

static inline float sl_shadow_interval_cov(float x, float l, float r, float inv_s) {
    return sl_shadow_norm_cdf((x - l) * inv_s) - sl_shadow_norm_cdf((x - r) * inv_s);
}

static float sl_shadow_gaussian_rrect(float x, float y, float cx, float cy, float hw, float hh,
                                      float r, float s) {
    if (r > hw)
        r = hw;
    if (r > hh)
        r = hh;
    if (r < 0.0f)
        r = 0.0f;
    if (s <= 0.001f) {
        float d = rounded_rect_sdf(x, y, cx, cy, hw, hh, r);
        return sl_clampf(0.5f - d, 0.0f, 1.0f);
    }
    float inv_s = 1.0f / s;
    float y0 = cy - hh;
    float y1 = cy + hh;
    float y0c = y0 + r;
    float y1c = y1 - r;
    float val = 0.0f;
    if (y1c > y0c) {
        float fx = sl_shadow_interval_cov(x, cx - hw, cx + hw, inv_s);
        val += fx * (sl_shadow_norm_cdf((y - y0c) * inv_s) - sl_shadow_norm_cdf((y - y1c) * inv_s));
    }
    if (r > 0.001f) {
        const float inv_norm = 0.3989422804014327f * inv_s;
        for (int band = 0; band < 2; band++) {
            float t0 = (band == 0) ? y0 : y1c;
            float t1 = (band == 0) ? y0c : y1;
            float lo = y - 6.0f * s;
            if (lo < t0)
                lo = t0;
            float hi = y + 6.0f * s;
            if (hi > t1)
                hi = t1;
            if (hi <= lo)
                continue;
            float mid = 0.5f * (lo + hi);
            float half = 0.5f * (hi - lo);
            float acc = 0.0f;
            for (int i = 0; i < 12; i++) {
                float t = mid + half * kSlShadowGLNodes[i];
                float dz = (y - t) * inv_s;
                float g = inv_norm * expf(-0.5f * dz * dz);
                float dy = (band == 0) ? (y0c - t) : (t - y1c);
                float q = r * r - dy * dy;
                if (q < 0.0f)
                    q = 0.0f;
                float inset = r - sqrtf(q);
                float f = sl_shadow_interval_cov(x, cx - hw + inset, cx + hw - inset, inv_s);
                acc += kSlShadowGLWeights[i] * g * f;
            }
            val += acc * half;
        }
    }
    return sl_clampf(val, 0.0f, 1.0f);
}

static sl_shadow_sample_t sl_shadow_eval_sample(float fpx, float fpy, const sl_shadow_geom_t *g) {
    sl_shadow_sample_t out;
    memset(&out, 0, sizeof(out));
    float d = rounded_rect_sdf(fpx, fpy, g->cx, g->cy, g->hw, g->hh, g->cr);
    float cov = sl_clampf(0.5f - d, 0.0f, 1.0f);
    out.cov = (uint8_t)lroundf(cov * 255.0f);

    float ds = rounded_rect_sdf(fpx - g->ox, fpy - g->oy, g->cx, g->cy, g->hw, g->hh, g->cr);
    float shadow = 0.0f;
    if (g->stdev <= 0.001f) {
        shadow = sl_clampf(0.5f - ds, 0.0f, 1.0f);
    } else {
        shadow = sl_shadow_gaussian_rrect(fpx - g->ox, fpy - g->oy, g->cx, g->cy, g->hw, g->hh,
                                          g->cr, g->stdev);
    }

    /* 1-px dark line immediately outside the shape. */
    float rim = 0.0f;
    if (g->outer_w > 0.001f) {
        rim = sl_clampf(0.5f - (d - g->outer_w), 0.0f, 1.0f) - cov;
        if (rim < 0.0f)
            rim = 0.0f;
    }

    /* Hard bright line inside the edge (2 px at 2x, 1 px at 1x). */
    float inner = 0.0f;
    if (g->inner_w > 0.001f) {
        inner = cov - sl_clampf(0.5f - (d + g->inner_w), 0.0f, 1.0f);
        if (inner < 0.0f)
            inner = 0.0f;
    }

    out.s = (uint16_t)lroundf(shadow * 65535.0f);
    out.r = (uint16_t)lroundf(rim * 65535.0f);
    out.g = (uint16_t)lroundf(inner * 65535.0f);
    return out;
}

static sl_shadow_sample_t sl_shadow_eval_sample_fast(float fpx, float fpy,
                                                     const sl_shadow_geom_t *g, float shadow) {
    sl_shadow_sample_t out;
    memset(&out, 0, sizeof(out));
    /* Far outside the rounded rectangle (beyond the outer rim) coverage and
     * both rims are identically zero.  Most of a large corner patch is shadow
     * tail beyond this box, so skip the SDF for it. */
    float far_x = g->hw + g->outer_w + 1.5f;
    float far_y = g->hh + g->outer_w + 1.5f;
    if (fabsf(fpx - g->cx) > far_x || fabsf(fpy - g->cy) > far_y) {
        if (shadow <= 0.0f)
            return out;
        if (shadow > 1.0f)
            shadow = 1.0f;
        out.s = (uint16_t)lroundf(shadow * 65535.0f);
        return out;
    }
    float d = rounded_rect_sdf(fpx, fpy, g->cx, g->cy, g->hw, g->hh, g->cr);
    float cov = sl_clampf(0.5f - d, 0.0f, 1.0f);
    out.cov = (uint8_t)lroundf(cov * 255.0f);
    if (g->stdev <= 0.001f) {
        float ds = rounded_rect_sdf(fpx - g->ox, fpy - g->oy, g->cx, g->cy, g->hw, g->hh, g->cr);
        shadow = sl_clampf(0.5f - ds, 0.0f, 1.0f);
    }
    float rim = 0.0f;
    if (g->outer_w > 0.001f) {
        rim = sl_clampf(0.5f - (d - g->outer_w), 0.0f, 1.0f) - cov;
        if (rim < 0.0f)
            rim = 0.0f;
    }
    float inner = 0.0f;
    if (g->inner_w > 0.001f) {
        inner = cov - sl_clampf(0.5f - (d + g->inner_w), 0.0f, 1.0f);
        if (inner < 0.0f)
            inner = 0.0f;
    }
    out.s = (uint16_t)lroundf(shadow * 65535.0f);
    out.r = (uint16_t)lroundf(rim * 65535.0f);
    out.g = (uint16_t)lroundf(inner * 65535.0f);
    return out;
}

/* Fill one corner sample table with the expensive Gaussian coverage sampled
 * on a coarse grid (step well inside the Gaussian sigma) and bilinearly
 * interpolated, while the sharp coverage/rim masks stay per pixel.  Building
 * these tables with the full 24-node quadrature at every pixel took hundreds
 * of milliseconds per window whenever the theme family changed the corner
 * radius or focus changed the shadow sigma. */
static inline void sl_shadow_sample_premul(const sl_shadow_sample_t *smp, float win_a,
                                           const sl_shadow_params_t *p, uint32_t *out_a,
                                           uint32_t *out_b, uint32_t *out_g, uint32_t *out_r);
static inline uint32_t sl_shadow_pack_premul(uint32_t sa, uint32_t sb, uint32_t sg, uint32_t sr);

/* Fill one corner sample table with the expensive Gaussian coverage sampled on
 * a coarse grid (step well inside the sigma) and bilinearly interpolated,
 * while the sharp coverage/rim masks stay per pixel.  When pl_dst is non-NULL
 * the premultiplied shade table is built in the same pass, avoiding a second
 * full-corner conversion scan on cache misses (#149). */
static void sl_shadow_fill_corner_coarse(sl_shadow_sample_t *dst, uint32_t *pl_dst, int32_t px,
                                         int32_t py, int32_t ew, int32_t eh, int corner,
                                         const sl_shadow_geom_t *cg, const sl_shadow_params_t *p,
                                         float win_a) {
    if (dst == NULL || px <= 0 || py <= 0)
        return;
    float stdev = cg->stdev;
    int32_t step = 1;
    if (stdev > 6.0f) {
        step = (int32_t)lroundf(stdev * 0.25f);
        if (step < 2)
            step = 2;
        if (step > 16)
            step = 16;
    }
    int32_t ngx = (px + step - 1) / step;
    int32_t ngy = (py + step - 1) / step;
    if (ngx < 1)
        ngx = 1;
    if (ngy < 1)
        ngy = 1;
    float *grid = NULL;
    if (step > 1) {
        grid = (float *)malloc((size_t)(ngx + 1) * (size_t)(ngy + 1) * sizeof(float));
        if (grid != NULL) {
            for (int32_t gy = 0; gy <= ngy; gy++) {
                int32_t syi = gy * step;
                if (syi > py - 1)
                    syi = py - 1;
                float sy = (corner == 0 || corner == 1) ? ((float)syi + 0.5f)
                                                        : ((float)(eh - 1 - syi) + 0.5f);
                for (int32_t gx = 0; gx <= ngx; gx++) {
                    int32_t sxi = gx * step;
                    if (sxi > px - 1)
                        sxi = px - 1;
                    float sx = (corner == 0 || corner == 2) ? ((float)sxi + 0.5f)
                                                            : ((float)(ew - 1 - sxi) + 0.5f);
                    float shadow;
                    /* Deep inside the window coverage is 1 and the shadow is
                     * multiplied by (1-W)==0, so grid cells that cannot touch
                     * the edge skip the expensive Gaussian integral (#149). */
                    float interior_margin = (float)step * 2.0f + 4.0f;
                    if (fabsf(sx - cg->cx) <= cg->hw - cg->cr - interior_margin &&
                        fabsf(sy - cg->cy) <= cg->hh - cg->cr - interior_margin) {
                        shadow = 1.0f;
                    } else if (stdev <= 0.001f) {
                        float ds = rounded_rect_sdf(sx - cg->ox, sy - cg->oy, cg->cx, cg->cy,
                                                    cg->hw, cg->hh, cg->cr);
                        shadow = sl_clampf(0.5f - ds, 0.0f, 1.0f);
                    } else {
                        shadow = sl_shadow_gaussian_rrect(sx - cg->ox, sy - cg->oy, cg->cx, cg->cy,
                                                          cg->hw, cg->hh, cg->cr, stdev);
                    }
                    grid[(size_t)gy * (size_t)(ngx + 1) + (size_t)gx] = shadow;
                }
            }
        }
    }
    float inv_step = 1.0f / (float)step;
    for (int32_t iy = 0; iy < py; iy++) {
        int32_t gy = iy / step;
        int32_t gy1 = gy + 1;
        if (gy1 > ngy)
            gy1 = ngy;
        if (gy > ngy - 1)
            gy = ngy - 1;
        float ty = (float)(iy - gy * step) * inv_step;
        if (ty > 1.0f)
            ty = 1.0f;
        float sy =
            (corner == 0 || corner == 1) ? ((float)iy + 0.5f) : ((float)(eh - 1 - iy) + 0.5f);
        for (int32_t ix = 0; ix < px; ix++) {
            float sx =
                (corner == 0 || corner == 2) ? ((float)ix + 0.5f) : ((float)(ew - 1 - ix) + 0.5f);
            float shadow;
            if (grid != NULL) {
                int32_t gx = ix / step;
                int32_t gx1 = gx + 1;
                if (gx1 > ngx)
                    gx1 = ngx;
                if (gx > ngx - 1)
                    gx = ngx - 1;
                float tx = (float)(ix - gx * step) * inv_step;
                if (tx > 1.0f)
                    tx = 1.0f;
                const float *r0 = grid + (size_t)gy * (size_t)(ngx + 1);
                const float *r1 = grid + (size_t)gy1 * (size_t)(ngx + 1);
                float v00 = r0[gx], v10 = r0[gx1];
                float v01 = r1[gx], v11 = r1[gx1];
                float top = v00 + (v10 - v00) * tx;
                float bot = v01 + (v11 - v01) * tx;
                shadow = top + (bot - top) * ty;
            } else if (stdev <= 0.001f) {
                float ds = rounded_rect_sdf(sx - cg->ox, sy - cg->oy, cg->cx, cg->cy, cg->hw,
                                            cg->hh, cg->cr);
                shadow = sl_clampf(0.5f - ds, 0.0f, 1.0f);
            } else {
                shadow = sl_shadow_gaussian_rrect(sx - cg->ox, sy - cg->oy, cg->cx, cg->cy, cg->hw,
                                                  cg->hh, cg->cr, stdev);
            }
            sl_shadow_sample_t smp = sl_shadow_eval_sample_fast(sx, sy, cg, shadow);
            size_t idx = (size_t)iy * (size_t)px + (size_t)ix;
            dst[idx] = smp;
            if (pl_dst != NULL) {
                uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
                sl_shadow_sample_premul(&smp, win_a, p, &sa, &sb, &sg, &sr);
                pl_dst[idx] = sl_shadow_pack_premul(sa, sb, sg, sr);
            }
        }
    }
    free(grid);
}

/* Fill one edge strip (top/bottom/left/right) with the same coarse-grid
 * interpolation used for the corner Gaussian tables.  Without this the four
 * strips evaluate the full 24-node quadrature per entry on every cache miss;
 * sharing the coarse sampling keeps theme/radius changes cheap (#149). */
static void sl_shadow_fill_edge_coarse(sl_shadow_sample_t *dst, uint32_t *pl_dst, int32_t count,
                                       int vary_y, int flip, float fixed_coord, int32_t ew,
                                       int32_t eh, const sl_shadow_geom_t *cg,
                                       const sl_shadow_params_t *p, float win_a) {
    if (dst == NULL || count <= 0)
        return;
    float stdev = cg->stdev;
    int32_t step = 1;
    if (stdev > 6.0f) {
        step = (int32_t)lroundf(stdev * 0.25f);
        if (step < 2)
            step = 2;
        if (step > 16)
            step = 16;
    }
    int32_t ng = (count + step - 1) / step;
    if (ng < 1)
        ng = 1;
    float *grid = NULL;
    if (step > 1) {
        grid = (float *)malloc((size_t)(ng + 1) * sizeof(float));
        if (grid != NULL) {
            for (int32_t gi = 0; gi <= ng; gi++) {
                int32_t si = gi * step;
                if (si > count - 1)
                    si = count - 1;
                float coord =
                    flip ? (float)((vary_y ? eh : ew) - 1 - si) + 0.5f : ((float)si + 0.5f);
                float x = vary_y ? fixed_coord : coord;
                float y = vary_y ? coord : fixed_coord;
                float shadow;
                float interior_margin = (float)step * 2.0f + 4.0f;
                if (fabsf(x - cg->cx) <= cg->hw - cg->cr - interior_margin &&
                    fabsf(y - cg->cy) <= cg->hh - cg->cr - interior_margin) {
                    shadow = 1.0f;
                } else if (stdev <= 0.001f) {
                    float ds = rounded_rect_sdf(x - cg->ox, y - cg->oy, cg->cx, cg->cy, cg->hw,
                                                cg->hh, cg->cr);
                    shadow = sl_clampf(0.5f - ds, 0.0f, 1.0f);
                } else {
                    shadow = sl_shadow_gaussian_rrect(x - cg->ox, y - cg->oy, cg->cx, cg->cy,
                                                      cg->hw, cg->hh, cg->cr, stdev);
                }
                grid[gi] = shadow;
            }
        }
    }
    float inv_step = 1.0f / (float)step;
    for (int32_t i = 0; i < count; i++) {
        float coord = flip ? (float)((vary_y ? eh : ew) - 1 - i) + 0.5f : ((float)i + 0.5f);
        float x = vary_y ? fixed_coord : coord;
        float y = vary_y ? coord : fixed_coord;
        float shadow;
        if (grid != NULL) {
            int32_t gi = i / step;
            int32_t gi1 = gi + 1;
            if (gi1 > ng)
                gi1 = ng;
            if (gi > ng - 1)
                gi = ng - 1;
            float t = (float)(i - gi * step) * inv_step;
            if (t > 1.0f)
                t = 1.0f;
            float v0 = grid[gi], v1 = grid[gi1];
            shadow = v0 + (v1 - v0) * t;
        } else if (stdev <= 0.001f) {
            float ds =
                rounded_rect_sdf(x - cg->ox, y - cg->oy, cg->cx, cg->cy, cg->hw, cg->hh, cg->cr);
            shadow = sl_clampf(0.5f - ds, 0.0f, 1.0f);
        } else {
            shadow = sl_shadow_gaussian_rrect(x - cg->ox, y - cg->oy, cg->cx, cg->cy, cg->hw,
                                              cg->hh, cg->cr, stdev);
        }
        sl_shadow_sample_t smp = sl_shadow_eval_sample_fast(x, y, cg, shadow);
        dst[i] = smp;
        if (pl_dst != NULL) {
            uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
            sl_shadow_sample_premul(&smp, win_a, p, &sa, &sb, &sg, &sr);
            pl_dst[i] = sl_shadow_pack_premul(sa, sb, sg, sr);
        }
    }
    free(grid);
}

#define SL_SHADOW_CACHE_SLOTS 16
#define SL_SHADOW_MAX_PATCH 400

typedef struct sl_shadow_key {
    int64_t stdev_m;
    int64_t cr_m;
    int64_t ox_m;
    int64_t oy_m;
    int64_t rim_m;
    int64_t inner_m;
    int32_t ml, mr, mt, mb;
    int32_t ew, eh;
} sl_shadow_key_t;

typedef struct sl_shadow_cache_entry {
    int used;
    uint64_t stamp;
    sl_shadow_key_t key;
    int32_t patch_x, patch_y;
    sl_shadow_sample_t *corner[4];
    sl_shadow_sample_t *top;
    sl_shadow_sample_t *bottom;
    sl_shadow_sample_t *left;
    sl_shadow_sample_t *right;
    sl_shadow_sample_t center;
    /* Premultiplied shadow colors for the same sample tables.  Rebuilt only
     * when the shadow parameters or window alpha change, so the per-pixel
     * draw loop just blends cached integers. */
    uint32_t *pl_corner[4];
    uint32_t *pl_top;
    uint32_t *pl_bottom;
    uint32_t *pl_left;
    uint32_t *pl_right;
    uint32_t pl_center;
    int pl_valid;
    float pl_density, pl_rim_density, pl_inner_rim_density, pl_win_a;
    uint32_t pl_rim_color, pl_inner_rim_color, pl_flags;
    int corner_sym; /* corner[1]/pl_corner[1] alias [0]; corner[3]/pl_corner[3] alias [2] */
} sl_shadow_cache_entry_t;

static sl_shadow_cache_entry_t g_shadow_cache[SL_SHADOW_CACHE_SLOTS];
static uint64_t g_shadow_cache_clock = 1;
static uint64_t g_shadow_cache_hits = 0;
static uint64_t g_shadow_cache_misses = 0;

void sl_shadow_get_cache_stats(uint64_t *out_hits, uint64_t *out_misses) {
    if (out_hits != NULL)
        *out_hits = g_shadow_cache_hits;
    if (out_misses != NULL)
        *out_misses = g_shadow_cache_misses;
}

static void sl_shadow_cache_free(sl_shadow_cache_entry_t *e) {
    if (e == NULL)
        return;
    for (int i = 0; i < 4; i++) {
        void *ptr = (void *)e->corner[i];
        if (ptr == NULL)
            continue;
        int seen = 0;
        for (int j = 0; j < i; j++) {
            if ((void *)e->corner[j] == ptr)
                seen = 1;
        }
        if (!seen)
            free(ptr);
    }
    for (int i = 0; i < 4; i++)
        e->corner[i] = NULL;
    free(e->top);
    e->top = NULL;
    free(e->bottom);
    e->bottom = NULL;
    free(e->left);
    e->left = NULL;
    free(e->right);
    e->right = NULL;
    for (int i = 0; i < 4; i++) {
        uint32_t *ptr = e->pl_corner[i];
        if (ptr == NULL)
            continue;
        int seen = 0;
        for (int j = 0; j < i; j++) {
            if (e->pl_corner[j] == ptr)
                seen = 1;
        }
        if (!seen)
            free(ptr);
    }
    for (int i = 0; i < 4; i++)
        e->pl_corner[i] = NULL;
    free(e->pl_top);
    e->pl_top = NULL;
    free(e->pl_bottom);
    e->pl_bottom = NULL;
    free(e->pl_left);
    e->pl_left = NULL;
    free(e->pl_right);
    e->pl_right = NULL;
    e->pl_center = 0;
    e->pl_valid = 0;
    e->corner_sym = 0;
    e->used = 0;
}

static int sl_shadow_key_match(const sl_shadow_key_t *a, const sl_shadow_key_t *b) {
    return a->stdev_m == b->stdev_m && a->cr_m == b->cr_m && a->ox_m == b->ox_m &&
           a->oy_m == b->oy_m && a->rim_m == b->rim_m && a->inner_m == b->inner_m &&
           a->ml == b->ml && a->mr == b->mr && a->mt == b->mt && a->mb == b->mb && a->ew == b->ew &&
           a->eh == b->eh;
}

static sl_shadow_cache_entry_t *sl_shadow_cache_acquire(const sl_shadow_key_t *key, int32_t patch_x,
                                                        int32_t patch_y,
                                                        const sl_shadow_geom_t *geom,
                                                        const sl_shadow_params_t *p, float win_a) {
    if (patch_x <= 0 || patch_y <= 0 || patch_x > SL_SHADOW_MAX_PATCH ||
        patch_y > SL_SHADOW_MAX_PATCH)
        return NULL;
    sl_shadow_cache_entry_t *slot = NULL;
    for (int i = 0; i < SL_SHADOW_CACHE_SLOTS; i++) {
        if (g_shadow_cache[i].used && sl_shadow_key_match(&g_shadow_cache[i].key, key) &&
            g_shadow_cache[i].patch_x == patch_x && g_shadow_cache[i].patch_y == patch_y) {
            g_shadow_cache[i].stamp = g_shadow_cache_clock++;
            g_shadow_cache_hits++;
            return &g_shadow_cache[i];
        }
        if (!g_shadow_cache[i].used && slot == NULL)
            slot = &g_shadow_cache[i];
    }
    if (slot == NULL) {
        slot = &g_shadow_cache[0];
        for (int i = 1; i < SL_SHADOW_CACHE_SLOTS; i++) {
            if (g_shadow_cache[i].stamp < slot->stamp)
                slot = &g_shadow_cache[i];
        }
        sl_shadow_cache_free(slot);
    }
    memset(slot, 0, sizeof(*slot));
    size_t corner_count = (size_t)patch_x * (size_t)patch_y;
    int sym = (geom->ox == 0.0f && key->ml == key->mr);
    slot->corner_sym = sym;
    if (sym) {
        slot->corner[0] = (sl_shadow_sample_t *)malloc(corner_count * sizeof(sl_shadow_sample_t));
        slot->corner[2] = (sl_shadow_sample_t *)malloc(corner_count * sizeof(sl_shadow_sample_t));
        slot->pl_corner[0] = (uint32_t *)malloc(corner_count * sizeof(uint32_t));
        slot->pl_corner[2] = (uint32_t *)malloc(corner_count * sizeof(uint32_t));
        if (slot->corner[0] == NULL || slot->corner[2] == NULL || slot->pl_corner[0] == NULL ||
            slot->pl_corner[2] == NULL) {
            sl_shadow_cache_free(slot);
            return NULL;
        }
        slot->corner[1] = slot->corner[0];
        slot->corner[3] = slot->corner[2];
        slot->pl_corner[1] = slot->pl_corner[0];
        slot->pl_corner[3] = slot->pl_corner[2];
    } else {
        for (int i = 0; i < 4; i++) {
            slot->corner[i] =
                (sl_shadow_sample_t *)malloc(corner_count * sizeof(sl_shadow_sample_t));
            slot->pl_corner[i] = (uint32_t *)malloc(corner_count * sizeof(uint32_t));
            if (slot->corner[i] == NULL || slot->pl_corner[i] == NULL) {
                sl_shadow_cache_free(slot);
                return NULL;
            }
        }
    }
    slot->top = (sl_shadow_sample_t *)malloc((size_t)patch_y * sizeof(sl_shadow_sample_t));
    slot->bottom = (sl_shadow_sample_t *)malloc((size_t)patch_y * sizeof(sl_shadow_sample_t));
    slot->left = (sl_shadow_sample_t *)malloc((size_t)patch_x * sizeof(sl_shadow_sample_t));
    slot->right = (sl_shadow_sample_t *)malloc((size_t)patch_x * sizeof(sl_shadow_sample_t));
    slot->pl_top = (uint32_t *)malloc((size_t)patch_y * sizeof(uint32_t));
    slot->pl_bottom = (uint32_t *)malloc((size_t)patch_y * sizeof(uint32_t));
    slot->pl_left = (uint32_t *)malloc((size_t)patch_x * sizeof(uint32_t));
    slot->pl_right = (uint32_t *)malloc((size_t)patch_x * sizeof(uint32_t));
    if (slot->top == NULL || slot->bottom == NULL || slot->left == NULL || slot->right == NULL ||
        slot->pl_top == NULL || slot->pl_bottom == NULL || slot->pl_left == NULL ||
        slot->pl_right == NULL) {
        sl_shadow_cache_free(slot);
        return NULL;
    }

    int32_t ew = key->ew;
    int32_t eh = key->eh;
    int32_t wx_local = key->ml;
    int32_t wy_local = key->mt;
    int32_t ww_local = ew - key->ml - key->mr;
    int32_t wh_local = eh - key->mt - key->mb;
    if (ww_local <= 0)
        ww_local = 1;
    if (wh_local <= 0)
        wh_local = 1;
    sl_shadow_geom_t cg = *geom;
    cg.cx = (float)wx_local + (float)ww_local * 0.5f;
    cg.cy = (float)wy_local + (float)wh_local * 0.5f;
    cg.hw = (float)ww_local * 0.5f;
    cg.hh = (float)wh_local * 0.5f;
    cg.cr = sl_clampf(geom->cr, 0.0f, cg.hw < cg.hh ? cg.hw : cg.hh);
    float mid_x = cg.cx + 0.5f;
    float mid_y = cg.cy + 0.5f;

    if (sym) {
        sl_shadow_fill_corner_coarse(slot->corner[0], slot->pl_corner[0], patch_x, patch_y, ew, eh,
                                     0, &cg, p, win_a);
        sl_shadow_fill_corner_coarse(slot->corner[2], slot->pl_corner[2], patch_x, patch_y, ew, eh,
                                     2, &cg, p, win_a);
    } else {
        for (int c = 0; c < 4; c++)
            sl_shadow_fill_corner_coarse(slot->corner[c], slot->pl_corner[c], patch_x, patch_y, ew,
                                         eh, c, &cg, p, win_a);
    }
    sl_shadow_fill_edge_coarse(slot->top, slot->pl_top, patch_y, 1, 0, mid_x, ew, eh, &cg, p,
                               win_a);
    sl_shadow_fill_edge_coarse(slot->bottom, slot->pl_bottom, patch_y, 1, 1, mid_x, ew, eh, &cg, p,
                               win_a);
    sl_shadow_fill_edge_coarse(slot->left, slot->pl_left, patch_x, 0, 0, mid_y, ew, eh, &cg, p,
                               win_a);
    sl_shadow_fill_edge_coarse(slot->right, slot->pl_right, patch_x, 0, 1, mid_y, ew, eh, &cg, p,
                               win_a);
    slot->center = sl_shadow_eval_sample(mid_x, mid_y, &cg);
    {
        uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
        sl_shadow_sample_premul(&slot->center, win_a, p, &sa, &sb, &sg, &sr);
        slot->pl_center = sl_shadow_pack_premul(sa, sb, sg, sr);
    }
    slot->pl_win_a = win_a;
    slot->pl_density = p->density;
    slot->pl_rim_density = p->rim_density;
    slot->pl_inner_rim_density = p->inner_rim_density;
    slot->pl_rim_color = p->rim_color;
    slot->pl_inner_rim_color = p->inner_rim_color;
    slot->pl_flags = p->flags & (SL_SHADOW_FLAG_NO_RIM | SL_SHADOW_FLAG_NO_INNER_RIM);
    slot->pl_valid = 1;
    slot->key = *key;
    slot->patch_x = patch_x;
    slot->patch_y = patch_y;
    slot->stamp = g_shadow_cache_clock++;
    slot->used = 1;
    g_shadow_cache_misses++;
    return slot;
}

static inline void sl_shadow_sample_premul(const sl_shadow_sample_t *smp, float win_a,
                                           const sl_shadow_params_t *p, uint32_t *out_a,
                                           uint32_t *out_b, uint32_t *out_g, uint32_t *out_r) {
    *out_a = 0u;
    float cov = (float)smp->cov / 255.0f;
    float W = win_a * cov;
    float rim = ((float)smp->r / 65535.0f) * p->rim_density * win_a * (1.0f - W);
    if (p->flags & SL_SHADOW_FLAG_NO_RIM)
        rim = 0.0f;
    float diff = ((float)smp->s / 65535.0f) * p->density * win_a * (1.0f - W) * (1.0f - rim);
    float inner = ((float)smp->g / 65535.0f) * p->inner_rim_density * W;
    if (p->flags & SL_SHADOW_FLAG_NO_INNER_RIM)
        inner = 0.0f;
    float alpha = sl_clampf(rim + diff + inner, 0.0f, 1.0f);
    if (alpha <= 0.0005f)
        return;
    float rr = (float)((p->rim_color >> 16) & 0xffu) / 255.0f;
    float rg = (float)((p->rim_color >> 8) & 0xffu) / 255.0f;
    float rb = (float)(p->rim_color & 0xffu) / 255.0f;
    float ir = (float)((p->inner_rim_color >> 16) & 0xffu) / 255.0f;
    float ig = (float)((p->inner_rim_color >> 8) & 0xffu) / 255.0f;
    float ib = (float)(p->inner_rim_color & 0xffu) / 255.0f;
    uint32_t sa = (uint32_t)lroundf(alpha * 255.0f);
    if (sa == 0u)
        return;
    if (sa > 255u)
        sa = 255u;
    uint32_t sb = (uint32_t)lroundf(sl_clampf(rb * rim + ib * inner, 0.0f, 1.0f) * 255.0f);
    uint32_t sg = (uint32_t)lroundf(sl_clampf(rg * rim + ig * inner, 0.0f, 1.0f) * 255.0f);
    uint32_t sr = (uint32_t)lroundf(sl_clampf(rr * rim + ir * inner, 0.0f, 1.0f) * 255.0f);
    *out_a = sa;
    *out_b = sb;
    *out_g = sg;
    *out_r = sr;
}

static inline uint32_t sl_shadow_pack_premul(uint32_t sa, uint32_t sb, uint32_t sg, uint32_t sr) {
    return (sa << 24) | (sr << 16) | (sg << 8) | sb;
}

static int sl_shadow_cache_ensure_premul(sl_shadow_cache_entry_t *e, const sl_shadow_params_t *p,
                                         float win_a) {
    if (e == NULL || e->patch_x <= 0 || e->patch_y <= 0)
        return 0;
    uint32_t flagmask = SL_SHADOW_FLAG_NO_RIM | SL_SHADOW_FLAG_NO_INNER_RIM;
    if (e->pl_valid && e->pl_win_a == win_a && e->pl_density == p->density &&
        e->pl_rim_density == p->rim_density && e->pl_inner_rim_density == p->inner_rim_density &&
        e->pl_rim_color == p->rim_color && e->pl_inner_rim_color == p->inner_rim_color &&
        e->pl_flags == (p->flags & flagmask))
        return 1;
    int32_t px = e->patch_x;
    int32_t py = e->patch_y;
    size_t cc = (size_t)px * (size_t)py;
    int need_alloc = (e->pl_corner[0] == NULL || e->pl_top == NULL || e->pl_bottom == NULL ||
                      e->pl_left == NULL || e->pl_right == NULL);
    if (need_alloc) {
        for (int i = 0; i < 4; i++) {
            uint32_t *ptr = e->pl_corner[i];
            if (ptr == NULL)
                continue;
            int seen = 0;
            for (int j = 0; j < i; j++) {
                if (e->pl_corner[j] == ptr)
                    seen = 1;
            }
            if (!seen)
                free(ptr);
            e->pl_corner[i] = NULL;
        }
        free(e->pl_top);
        e->pl_top = NULL;
        free(e->pl_bottom);
        e->pl_bottom = NULL;
        free(e->pl_left);
        e->pl_left = NULL;
        free(e->pl_right);
        e->pl_right = NULL;
        if (e->corner_sym) {
            e->pl_corner[0] = (uint32_t *)malloc(cc * sizeof(uint32_t));
            e->pl_corner[2] = (uint32_t *)malloc(cc * sizeof(uint32_t));
            if (e->pl_corner[0] == NULL || e->pl_corner[2] == NULL)
                goto fail;
            e->pl_corner[1] = e->pl_corner[0];
            e->pl_corner[3] = e->pl_corner[2];
        } else {
            for (int i = 0; i < 4; i++) {
                e->pl_corner[i] = (uint32_t *)malloc(cc * sizeof(uint32_t));
                if (e->pl_corner[i] == NULL)
                    goto fail;
            }
        }
        e->pl_top = (uint32_t *)malloc((size_t)py * sizeof(uint32_t));
        e->pl_bottom = (uint32_t *)malloc((size_t)py * sizeof(uint32_t));
        e->pl_left = (uint32_t *)malloc((size_t)px * sizeof(uint32_t));
        e->pl_right = (uint32_t *)malloc((size_t)px * sizeof(uint32_t));
        if (e->pl_top == NULL || e->pl_bottom == NULL || e->pl_left == NULL || e->pl_right == NULL)
            goto fail;
    }
    {
        int unique[4] = {0, 1, 2, 3};
        int nunique = 4;
        if (e->corner_sym) {
            unique[0] = 0;
            unique[1] = 2;
            nunique = 2;
        }
        for (int ui = 0; ui < nunique; ui++) {
            int c = unique[ui];
            for (size_t i = 0; i < cc; i++) {
                uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
                sl_shadow_sample_premul(&e->corner[c][i], win_a, p, &sa, &sb, &sg, &sr);
                e->pl_corner[c][i] = sl_shadow_pack_premul(sa, sb, sg, sr);
            }
        }
    }
    for (int32_t i = 0; i < py; i++) {
        uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
        sl_shadow_sample_premul(&e->top[i], win_a, p, &sa, &sb, &sg, &sr);
        e->pl_top[i] = sl_shadow_pack_premul(sa, sb, sg, sr);
        sa = sb = sg = sr = 0;
        sl_shadow_sample_premul(&e->bottom[i], win_a, p, &sa, &sb, &sg, &sr);
        e->pl_bottom[i] = sl_shadow_pack_premul(sa, sb, sg, sr);
    }
    for (int32_t i = 0; i < px; i++) {
        uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
        sl_shadow_sample_premul(&e->left[i], win_a, p, &sa, &sb, &sg, &sr);
        e->pl_left[i] = sl_shadow_pack_premul(sa, sb, sg, sr);
        sa = sb = sg = sr = 0;
        sl_shadow_sample_premul(&e->right[i], win_a, p, &sa, &sb, &sg, &sr);
        e->pl_right[i] = sl_shadow_pack_premul(sa, sb, sg, sr);
    }
    {
        uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
        sl_shadow_sample_premul(&e->center, win_a, p, &sa, &sb, &sg, &sr);
        e->pl_center = sl_shadow_pack_premul(sa, sb, sg, sr);
    }
    e->pl_win_a = win_a;
    e->pl_density = p->density;
    e->pl_rim_density = p->rim_density;
    e->pl_inner_rim_density = p->inner_rim_density;
    e->pl_rim_color = p->rim_color;
    e->pl_inner_rim_color = p->inner_rim_color;
    e->pl_flags = p->flags & flagmask;
    e->pl_valid = 1;
    return 1;
fail:
    for (int i = 0; i < 4; i++) {
        uint32_t *ptr = e->pl_corner[i];
        if (ptr == NULL)
            continue;
        int seen = 0;
        for (int j = 0; j < i; j++) {
            if (e->pl_corner[j] == ptr)
                seen = 1;
        }
        if (!seen)
            free(ptr);
        e->pl_corner[i] = NULL;
    }
    free(e->pl_top);
    e->pl_top = NULL;
    free(e->pl_bottom);
    e->pl_bottom = NULL;
    free(e->pl_left);
    e->pl_left = NULL;
    free(e->pl_right);
    e->pl_right = NULL;
    return 0;
}

static void sl_shadow_blend_pixel(uint32_t *drow, int32_t px, const sl_shadow_sample_t *smp,
                                  float win_a, const sl_shadow_params_t *p) {
    uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
    sl_shadow_sample_premul(smp, win_a, p, &sa, &sb, &sg, &sr);
    if (sa == 0u)
        return;
    uint32_t dst = drow[px];
    uint32_t inv = 255u - sa;
    uint32_t ob = sb + sl_div255_u32((dst & 0xffu) * inv);
    uint32_t og = sg + sl_div255_u32(((dst >> 8) & 0xffu) * inv);
    uint32_t or_ = sr + sl_div255_u32(((dst >> 16) & 0xffu) * inv);
    if (ob > 255u)
        ob = 255u;
    if (og > 255u)
        og = 255u;
    if (or_ > 255u)
        or_ = 255u;
    drow[px] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
}

static inline void sl_shadow_blend_premul_pixel(uint32_t *drow, int32_t px, uint32_t lp) {
    uint32_t sa = lp >> 24;
    if (sa == 0u)
        return;
    uint32_t inv = 255u - sa;
    uint32_t dst = drow[px];
    uint32_t ob = (lp & 0xffu) + sl_div255_u32((dst & 0xffu) * inv);
    uint32_t og = ((lp >> 8) & 0xffu) + sl_div255_u32(((dst >> 8) & 0xffu) * inv);
    uint32_t or_ = ((lp >> 16) & 0xffu) + sl_div255_u32(((dst >> 16) & 0xffu) * inv);
    if (ob > 255u)
        ob = 255u;
    if (og > 255u)
        og = 255u;
    if (or_ > 255u)
        or_ = 255u;
    drow[px] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
}

/* Blend one constant premultiplied shadow sample across a wide span.  Most
 * visible shadow pixels live in the constant top/bottom/left/right strips;
 * vectorizing this avoids a per-pixel cache-table lookup and branch (#149). */
static inline void sl_shadow_blend_premul_const_span(uint32_t *dst, int32_t n, uint32_t lp) {
    uint32_t sa = lp >> 24;
    if (sa == 0u || n <= 0)
        return;
    int32_t i = 0;
#if defined(__aarch64__)
    static const uint8_t k_alpha_idx[16] = {3, 3, 3, 3, 7, 7, 7, 7, 11, 11, 11, 11, 15, 15, 15, 15};
    const uint8x16_t alpha_tbl = vld1q_u8(k_alpha_idx);
    const uint8x16_t v255 = vdupq_n_u8(255u);
    const uint16x8_t v1 = vdupq_n_u16(1u);
    const uint32x4_t alpha_mask = vdupq_n_u32(0xff000000u);
    const uint8x16_t sv = vreinterpretq_u8_u32(vdupq_n_u32(lp));
    const uint8x16_t sa_vec = vqtbl1q_u8(sv, alpha_tbl);
    const uint8x16_t ia = vsubq_u8(v255, sa_vec);
    const uint8x16_t zero_mask = vceqzq_u8(sa_vec);
    for (; i + 4 <= n; i += 4) {
        uint8x16_t dv = vld1q_u8((const uint8_t *)(dst + i));
        uint16x8_t dlo = vmull_u8(vget_low_u8(dv), vget_low_u8(ia));
        uint16x8_t dhi = vmull_u8(vget_high_u8(dv), vget_high_u8(ia));
        dlo = vshrq_n_u16(vaddq_u16(dlo, vaddq_u16(v1, vshrq_n_u16(dlo, 8))), 8);
        dhi = vshrq_n_u16(vaddq_u16(dhi, vaddq_u16(v1, vshrq_n_u16(dhi, 8))), 8);
        uint8x16_t dscaled = vcombine_u8(vmovn_u16(dlo), vmovn_u16(dhi));
        uint8x16_t out = vqaddq_u8(sv, dscaled);
        out = vreinterpretq_u8_u32(vorrq_u32(vreinterpretq_u32_u8(out), alpha_mask));
        out = vbslq_u8(zero_mask, dv, out);
        vst1q_u8((uint8_t *)(dst + i), out);
    }
#endif
    uint32_t inv = 255u - sa;
    uint32_t sb = lp & 0xffu;
    uint32_t sg = (lp >> 8) & 0xffu;
    uint32_t sr = (lp >> 16) & 0xffu;
    for (; i < n; i++) {
        uint32_t d = dst[i];
        uint32_t ob =
            sb +
            ((sa == 255u) ? 0u : ((((d & 0xffu) * inv) + 1u + (((d & 0xffu) * inv) >> 8)) >> 8));
        uint32_t og =
            sg +
            ((sa == 255u)
                 ? 0u
                 : (((((d >> 8) & 0xffu) * inv) + 1u + ((((d >> 8) & 0xffu) * inv) >> 8)) >> 8));
        uint32_t or_ =
            sr +
            ((sa == 255u)
                 ? 0u
                 : (((((d >> 16) & 0xffu) * inv) + 1u + ((((d >> 16) & 0xffu) * inv) >> 8)) >> 8));
        if (ob > 255u)
            ob = 255u;
        if (og > 255u)
            og = 255u;
        if (or_ > 255u)
            or_ = 255u;
        dst[i] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
    }
}

static int sl_shadow_prepare_params(const sl_shadow_params_t *params, sl_shadow_params_t *p) {
    if (params != NULL) {
        int all_zero = params->std_dev <= 0.0f && params->density <= 0.0f &&
                       params->offset_x == 0 && params->offset_y == 0 &&
                       params->rim_density <= 0.0f && params->inner_rim_density <= 0.0f;
        if (params->custom && all_zero)
            return 0; /* zero property dictionary = hasShadow NO */
        if (params->style == SL_SHADOW_STYLE_TITLED ||
            params->style == SL_SHADOW_STYLE_BORDERLESS_PANEL) {
            *p = *params;
            if (p->inner_rim_color == 0 && p->rim_density > 0.0f)
                p->inner_rim_color = 0xFFFFFFu;
        } else if (params->custom) {
            sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, params->focused, p);
            p->flags = params->flags;
            p->custom = 1;
            p->std_dev = params->std_dev;
            p->density = params->density;
            p->offset_x = params->offset_x;
            p->offset_y = params->offset_y;
            if (params->rim_density > 0.0f)
                p->rim_density = params->rim_density;
            if (params->rim_radius > 0.0f)
                p->rim_radius = params->rim_radius;
            if (params->inner_rim_density > 0.0f)
                p->inner_rim_density = params->inner_rim_density;
            if (params->inner_rim_radius > 0.0f)
                p->inner_rim_radius = params->inner_rim_radius;
            if (params->rim_color != 0)
                p->rim_color = params->rim_color;
            if (params->inner_rim_color != 0)
                p->inner_rim_color = params->inner_rim_color;
            p->rim_style = params->rim_style;
            p->content_aware = params->content_aware;
            if (p->density <= 0.0f && p->rim_density <= 0.0f && p->inner_rim_density <= 0.0f)
                return 0;
        } else if (params->std_dev > 0.0f || params->density > 0.0f || params->rim_density > 0.0f ||
                   params->inner_rim_density > 0.0f) {
            *p = *params;
            if (p->style == SL_SHADOW_STYLE_NONE)
                p->style = SL_SHADOW_STYLE_TITLED;
            if (p->inner_rim_color == 0)
                p->inner_rim_color = 0xFFFFFFu;
        } else {
            sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, params->focused, p);
        }
    } else {
        sl_shadow_default_params_style(SL_SHADOW_STYLE_TITLED, 1, p);
    }
    if (p->style == SL_SHADOW_STYLE_NONE)
        return 0;
    if (p->density <= 0.0f && p->rim_density <= 0.0f && p->inner_rim_density <= 0.0f)
        return 0;
    return 1;
}

void sl_draw_window_shadow_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                                sl_clip_rect_t dirty, int32_t wx, int32_t wy, int32_t ww,
                                int32_t wh, float corner_radius, const sl_shadow_params_t *params,
                                float window_alpha, float scale) {
    if (base == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.001f)
        return;
    if (!(scale > 1.0f))
        scale = 1.0f;
    sl_shadow_params_t p;
    if (!sl_shadow_prepare_params(params, &p))
        return;

    float stdev = sl_shadow_effective_stdev(p.std_dev, scale);
    float cr = sl_clampf(corner_radius, 0.0f, ww < wh ? (float)ww * 0.5f : (float)wh * 0.5f);
    float ox = (float)p.offset_x * scale;
    float oy = (float)p.offset_y * scale;
    float outer_w = sl_shadow_outer_rim_width_px(scale);
    float inner_w = sl_shadow_inner_rim_width_px(scale);
    if (stdev <= 0.001f && p.density > 0.0f)
        stdev = 0.0f;

    sl_clip_rect_t expanded;
    sl_shadow_bounds(&p, scale, wx, wy, ww, wh, &expanded);
    int32_t ml = wx - expanded.x0;
    int32_t mr = expanded.x1 - (wx + ww);
    int32_t mt = wy - expanded.y0;
    int32_t mb = expanded.y1 - (wy + wh);
    int32_t pad = ml;
    if (mr > pad)
        pad = mr;
    if (mt > pad)
        pad = mt;
    if (mb > pad)
        pad = mb;
    if (pad < 1)
        pad = 1;
    /* The cached corner patch must cover the full Gaussian tails from the
     * window edges; otherwise the constant edge strips (left/right/top/bottom)
     * join the corners in a region where the 2D blur is still varying. */
    int32_t tail = (stdev > 0.001f) ? (int32_t)ceilf(stdev * 3.0f) : 0;
    int32_t patch = (int32_t)ceilf(cr) + pad + (int32_t)ceilf(inner_w) + tail;

    sl_clip_rect_t screen = {0, 0, (int32_t)fb_w, (int32_t)fb_h};
    sl_clip_rect_t vis = sl_clip_intersect(sl_clip_intersect(dirty, expanded), screen);
    if (vis.x0 >= vis.x1 || vis.y0 >= vis.y1)
        return;
    if (p.flags & SL_SHADOW_FLAG_CLIP_TOP) {
        if (vis.y0 < wy)
            vis.y0 = wy;
        if (vis.y0 >= vis.y1)
            return;
    }

    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    sl_shadow_geom_t geom;
    geom.cx = (float)wx + hw;
    geom.cy = (float)wy + hh;
    geom.hw = hw;
    geom.hh = hh;
    geom.cr = cr;
    geom.stdev = stdev;
    geom.ox = ox;
    geom.oy = oy;
    geom.outer_w = outer_w;
    geom.inner_w = inner_w;

    int32_t ew = ww + ml + mr;
    int32_t eh = wh + mt + mb;
    /* Clamp each cached corner strip to half the visual bounds so short or
     * thin windows (e.g. the Dock pill and popovers) still use the cached
     * nine-slice path.  Without this, the two corner strips overlap and the
     * renderer fell back to evaluating the Gaussian quadrature per pixel on
     * every frame (hundreds of milliseconds for the Dock shadow). */
    int32_t patch_x = patch;
    if (patch_x > ew / 2)
        patch_x = ew / 2;
    if (patch_x < 1)
        patch_x = 1;
    int32_t patch_y = patch;
    if (patch_y > eh / 2)
        patch_y = eh / 2;
    if (patch_y < 1)
        patch_y = 1;
    sl_shadow_cache_entry_t *cache = NULL;
    if (patch > 0 && patch <= SL_SHADOW_MAX_PATCH) {
        sl_shadow_key_t key;
        memset(&key, 0, sizeof(key));
        key.stdev_m = (int64_t)llroundf(stdev * 1000.0f);
        key.cr_m = (int64_t)llroundf(cr * 1000.0f);
        key.ox_m = (int64_t)llroundf(ox * 1000.0f);
        key.oy_m = (int64_t)llroundf(oy * 1000.0f);
        key.rim_m = (int64_t)llroundf(outer_w * 1000.0f);
        key.inner_m = (int64_t)llroundf(inner_w * 1000.0f);
        key.ml = ml;
        key.mr = mr;
        key.mt = mt;
        key.mb = mb;
        /* Corner samples near a window corner depend only on the local corner
         * geometry once that axis is longer than the blur support, so all such
         * windows (and every intermediate size during a live resize) can share
         * one cache entry.  Canonicalize width and height independently: a
         * short-wide Dock pill keeps its exact height but shares one cached
         * shadow across hover-magnified widths, and tooltips share across text
         * widths.  An axis shorter than the support keeps its exact length. */
        int32_t canon_ww = (int32_t)ceilf(stdev * 4.0f) + ml + mr + (int32_t)ceilf(cr * 2.0f) + 32;
        int32_t canon_wh = (int32_t)ceilf(stdev * 4.0f) + mt + mb + (int32_t)ceilf(cr * 2.0f) + 32;
        key.ew = (ww >= canon_ww) ? (ml + mr + canon_ww) : ew;
        key.eh = (wh >= canon_wh) ? (mt + mb + canon_wh) : eh;
        cache = sl_shadow_cache_acquire(&key, patch_x, patch_y, &geom, &p, win_a);
    }
    int use_premul = 0;
    if (cache != NULL)
        use_premul = sl_shadow_cache_ensure_premul(cache, &p, win_a);

    /* With an opaque window (alpha 1.0), the shadow is completely hidden
     * inside the window body beyond the inner-rim width.  Iterate only the
     * visible ring (shadow bands and inner rim strips) instead of the whole
     * visual bounds; translucent windows still need the interior pass. */
    int32_t inner_keep = (int32_t)ceilf(inner_w) + 2;
    if (inner_keep < 3)
        inner_keep = 3;
    int32_t corner_keep = (int32_t)ceilf(cr) + inner_keep;
    int cull_interior = (win_a >= 0.999f);
    for (int32_t py = vis.y0; py < vis.y1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        int32_t spans[2][2];
        int nspans = 0;
        if (!cull_interior || py < wy + corner_keep || py >= wy + wh - corner_keep) {
            spans[0][0] = vis.x0;
            spans[0][1] = vis.x1;
            nspans = 1;
        } else {
            int32_t raw_lx1 = wx + inner_keep;
            int32_t raw_r0 = wx + ww - inner_keep;
            if (raw_r0 <= raw_lx1) {
                /* Narrow window: the rim strips meet, so the interior cannot be
                 * skipped without splitting (and double-blending) the row. */
                spans[0][0] = vis.x0;
                spans[0][1] = vis.x1;
                nspans = 1;
            } else {
                /* Keep both rim spans strictly inside the visible dirty strip:
                 * [vis.x0, vis.x1). The left span ends at min(raw_lx1, vis.x1)
                 * and the right span starts at max(raw_r0, vis.x0). */
                int32_t lx0 = vis.x0;
                int32_t lx1 = (raw_lx1 < vis.x1) ? raw_lx1 : vis.x1;
                if (lx1 > lx0) {
                    spans[nspans][0] = lx0;
                    spans[nspans][1] = lx1;
                    nspans++;
                }
                int32_t rx0 = (raw_r0 > vis.x0) ? raw_r0 : vis.x0;
                if (vis.x1 > rx0) {
                    spans[nspans][0] = rx0;
                    spans[nspans][1] = vis.x1;
                    nspans++;
                }
            }
        }
        if (use_premul) {
            int32_t ry = py - expanded.y0;
            int top_band = ry < patch_y;
            int bot_band = ry >= eh - patch_y;
            int32_t top_bot_y = top_band ? ry : (bot_band ? (eh - 1 - ry) : 0);
            for (int si = 0; si < nspans; si++) {
                int32_t sx0 = spans[si][0], sx1 = spans[si][1];
                int32_t left_end = expanded.x0 + patch_x;
                int32_t right_start = expanded.x0 + ew - patch_x;
                int32_t px = sx0;
                if (px < left_end) {
                    int32_t e = (left_end < sx1) ? left_end : sx1;
                    for (; px < e; px++) {
                        int32_t rx = px - expanded.x0;
                        uint32_t lp;
                        if (top_band)
                            lp = cache->pl_corner[0][top_bot_y * patch_x + rx];
                        else if (bot_band)
                            lp = cache->pl_corner[2][top_bot_y * patch_x + rx];
                        else
                            lp = cache->pl_left[rx];
                        sl_shadow_blend_premul_pixel(drow, px, lp);
                    }
                }
                if (px < right_start) {
                    int32_t e = (right_start < sx1) ? right_start : sx1;
                    if (e > px) {
                        uint32_t lp;
                        if (top_band)
                            lp = cache->pl_top[ry];
                        else if (bot_band)
                            lp = cache->pl_bottom[top_bot_y];
                        else
                            lp = cache->pl_center;
                        sl_shadow_blend_premul_const_span(drow + px, e - px, lp);
                        px = e;
                    }
                }
                for (; px < sx1; px++) {
                    int32_t rx = px - expanded.x0;
                    uint32_t lp;
                    if (top_band)
                        lp = cache->pl_corner[1][top_bot_y * patch_x + (ew - 1 - rx)];
                    else if (bot_band)
                        lp = cache->pl_corner[3][top_bot_y * patch_x + (ew - 1 - rx)];
                    else
                        lp = cache->pl_right[ew - 1 - rx];
                    sl_shadow_blend_premul_pixel(drow, px, lp);
                }
            }
        } else if (cache != NULL) {
            int32_t ry = py - expanded.y0;
            for (int si = 0; si < nspans; si++) {
                int32_t sx0 = spans[si][0], sx1 = spans[si][1];
                for (int32_t px = sx0; px < sx1; px++) {
                    int32_t rx = px - expanded.x0;
                    const sl_shadow_sample_t *smp;
                    if (ry < patch_y) {
                        if (rx < patch_x)
                            smp = &cache->corner[0][ry * patch_x + rx];
                        else if (rx >= ew - patch_x)
                            smp = &cache->corner[1][ry * patch_x + (ew - 1 - rx)];
                        else
                            smp = &cache->top[ry];
                    } else if (ry >= eh - patch_y) {
                        int32_t iy = eh - 1 - ry;
                        if (rx < patch_x)
                            smp = &cache->corner[2][iy * patch_x + rx];
                        else if (rx >= ew - patch_x)
                            smp = &cache->corner[3][iy * patch_x + (ew - 1 - rx)];
                        else
                            smp = &cache->bottom[iy];
                    } else if (rx < patch_x) {
                        smp = &cache->left[rx];
                    } else if (rx >= ew - patch_x) {
                        smp = &cache->right[ew - 1 - rx];
                    } else {
                        smp = &cache->center;
                    }
                    if (smp->r == 0 && smp->g == 0 &&
                        (smp->s == 0 || (win_a >= 0.999f && smp->cov == 255)))
                        continue;
                    sl_shadow_blend_pixel(drow, px, smp, win_a, &p);
                }
            }
        } else {
            float fpy = (float)py + 0.5f;
            for (int si = 0; si < nspans; si++) {
                int32_t sx0 = spans[si][0], sx1 = spans[si][1];
                for (int32_t px = sx0; px < sx1; px++) {
                    sl_shadow_sample_t smp = sl_shadow_eval_sample((float)px + 0.5f, fpy, &geom);
                    if (smp.r == 0 && smp.g == 0 &&
                        (smp.s == 0 || (win_a >= 0.999f && smp.cov == 255)))
                        continue;
                    sl_shadow_blend_pixel(drow, px, &smp, win_a, &p);
                }
            }
        }
    }
}

/* -------------------------------------------------------------------------
 * Content-alpha shape shadows/rims for transparent borderless windows
 * (NSPopover arrows, other non-rectangular content).
 *
 * The shadow key is derived from the alpha channel only (sl_alpha_shape_hash):
 * RGB-only content changes (typing, blinking caret, focus colours) reuse the
 * cached silhouette.  The blur runs on a downsampled alpha mask while the
 * outer/inner rims stay at full resolution.  Cached full-size layers are
 * retained for large windows too; a window whose shadow has no visible screen
 * pixels skips the lookup/build entirely.
 * ------------------------------------------------------------------------- */

#define SL_ALPHA_SHADOW_CACHE_SLOTS 4

typedef struct sl_alpha_shadow_key {
    uint64_t shape_hash;
    uint32_t shape_id;
    int32_t ww, wh;
    int32_t surf_w, surf_h;
    int32_t ml, mr, mt, mb;
    int64_t stdev_m;
    int64_t ox_m;
    int64_t oy_m;
    int64_t rim_m;
    int64_t inner_m;
} sl_alpha_shadow_key_t;

typedef struct sl_alpha_shadow_entry {
    int used;
    uint64_t stamp;
    sl_alpha_shadow_key_t key;
    int32_t ew, eh;
    int32_t row_words;
    sl_shadow_sample_t *samples;
    uint64_t *active_opaque;
    uint64_t *active_general;
    uint32_t *layer;
    uint64_t *layer_bits;
    uint64_t layer_sig;
} sl_alpha_shadow_entry_t;

static sl_alpha_shadow_entry_t g_alpha_shadow[SL_ALPHA_SHADOW_CACHE_SLOTS];
static size_t g_alpha_shadow_limit_bytes = SL_ALPHA_SHADOW_CACHE_LIMIT_BYTES;
static uint64_t g_alpha_shadow_clock = 1;
static uint64_t g_alpha_shadow_hits = 0;
static uint64_t g_alpha_shadow_misses = 0;

uint64_t sl_alpha_shape_hash(const uint8_t *surface_bgra, uint32_t surface_stride,
                             int32_t surface_w, int32_t surface_h) {
    if (surface_bgra == NULL || surface_w <= 0 || surface_h <= 0 ||
        surface_stride < (uint32_t)surface_w * 4u)
        return 0;
    uint64_t h1 = 14695981039346656037ULL;
    uint64_t h2 = 0x9E3779B97F4A7C15ULL;
    for (int32_t y = 0; y < surface_h; y++) {
        const uint8_t *row = surface_bgra + (size_t)y * (size_t)surface_stride;
        int32_t x = 0;
        /* Two independent FNV lanes, eight alphas per 32 bytes.  Each 8-byte
         * window starts at a pixel alpha byte and reaches RGB of pixel x+8,
         * so the loop requires x+16 < surface_w; the tail uses scalar reads. */
        for (; x + 16 < surface_w; x += 16) {
            const uint8_t *p = row + (size_t)x * 4u + 3u;
            uint64_t w0, w1, w2, w3, w4, w5, w6, w7;
            memcpy(&w0, p, sizeof(w0));
            memcpy(&w1, p + 8, sizeof(w1));
            memcpy(&w2, p + 16, sizeof(w2));
            memcpy(&w3, p + 24, sizeof(w3));
            uint64_t p0 = (w0 & 0xFFu) | (((w0 >> 32) & 0xFFu) << 8) | ((w1 & 0xFFu) << 16) |
                          (((w1 >> 32) & 0xFFu) << 24) | ((w2 & 0xFFu) << 32) |
                          (((w2 >> 32) & 0xFFu) << 40) | ((w3 & 0xFFu) << 48) |
                          (((w3 >> 32) & 0xFFu) << 56);
            h1 = (h1 ^ p0) * 1099511628211ULL;
            h1 ^= h1 >> 32;
            memcpy(&w4, p + 32, sizeof(w4));
            memcpy(&w5, p + 40, sizeof(w5));
            memcpy(&w6, p + 48, sizeof(w6));
            memcpy(&w7, p + 56, sizeof(w7));
            uint64_t p1 = (w4 & 0xFFu) | (((w4 >> 32) & 0xFFu) << 8) | ((w5 & 0xFFu) << 16) |
                          (((w5 >> 32) & 0xFFu) << 24) | ((w6 & 0xFFu) << 32) |
                          (((w6 >> 32) & 0xFFu) << 40) | ((w7 & 0xFFu) << 48) |
                          (((w7 >> 32) & 0xFFu) << 56);
            h2 = (h2 ^ p1) * 1099511628211ULL;
            h2 ^= h2 >> 32;
        }
        for (; x < surface_w; x++) {
            h1 = (h1 ^ (uint64_t)row[(size_t)x * 4u + 3u]) * 1099511628211ULL;
            h1 ^= h1 >> 32;
        }
    }
    /* Full final mix of both lanes (SplitMix64 avalanche, public domain). */
    uint64_t h = h1 ^ (h2 + 0x9E3779B97F4A7C15ULL + (h1 << 6) + (h1 >> 2));
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27;
    h *= 0x94D049BB133111EBULL;
    h ^= h >> 31;
    return h == 0 ? 1ULL : h;
}
static int sl_alpha_key_match(const sl_alpha_shadow_key_t *a, const sl_alpha_shadow_key_t *b) {
    return a->shape_hash == b->shape_hash && a->shape_id == b->shape_id && a->ww == b->ww &&
           a->wh == b->wh && a->surf_w == b->surf_w && a->surf_h == b->surf_h && a->ml == b->ml &&
           a->mr == b->mr && a->mt == b->mt && a->mb == b->mb && a->stdev_m == b->stdev_m &&
           a->ox_m == b->ox_m && a->oy_m == b->oy_m && a->rim_m == b->rim_m &&
           a->inner_m == b->inner_m;
}

static inline void sl_alpha_bits_set(uint64_t *opaque, uint64_t *general, int32_t row_words,
                                     int32_t row, int32_t ix) {
    if (opaque == NULL || general == NULL)
        return;
    size_t off = (size_t)row * (size_t)row_words + (size_t)(ix >> 6);
    uint64_t bit = 1ULL << (ix & 63);
    opaque[off] |= bit;
    general[off] |= bit;
}

static sl_shadow_sample_t *sl_alpha_shadow_build(const sl_alpha_shadow_key_t *key, float stdev,
                                                 float ox, float oy, float outer_w, float inner_w,
                                                 const uint8_t *window_bgra, uint32_t window_stride,
                                                 uint64_t **out_opaque, uint64_t **out_general,
                                                 int32_t *out_row_words) {
    if (out_opaque != NULL)
        *out_opaque = NULL;
    if (out_general != NULL)
        *out_general = NULL;
    if (out_row_words != NULL)
        *out_row_words = 0;
    int32_t ww = key->ww, wh = key->wh;
    int32_t surf_w = key->surf_w, surf_h = key->surf_h;
    int32_t ml = key->ml, mr = key->mr, mt = key->mt, mb = key->mb;
    int32_t ew = ww + ml + mr;
    int32_t eh = wh + mt + mb;
    if (ew <= 0 || eh <= 0 || surf_w <= 0 || surf_h <= 0 || window_stride < (uint32_t)surf_w * 4u)
        return NULL;
    size_t count = (size_t)ew * (size_t)eh;
    sl_shadow_sample_t *samples = (sl_shadow_sample_t *)calloc(count, sizeof(*samples));
    if (samples == NULL)
        return NULL;

    int outer_r = (int)lroundf(outer_w);
    if (outer_r < 0)
        outer_r = 0;
    int inner_r = (int)lroundf(inner_w);
    if (inner_r < 0)
        inner_r = 0;
    int border = outer_r * 2;
    if (inner_r > border)
        border = inner_r;
    if (border < 1)
        border = 1;
    int32_t mw = ww + border * 2;
    int32_t mh = wh + border * 2;
    uint8_t *mask = (uint8_t *)calloc((size_t)mw * (size_t)mh, 1u);
    if (mask == NULL) {
        free(samples);
        return NULL;
    }

    /* Resample the surface alpha into window space exactly like the content
     * blit maps surface texels onto the window rectangle. */
    uint64_t sx_step = ((uint64_t)surf_w << 16) / (uint64_t)ww;
    for (int32_t y = 0; y < wh; y++) {
        int32_t sy = (int32_t)(((int64_t)y * (int64_t)surf_h) / (int64_t)wh);
        if (sy < 0)
            sy = 0;
        if (sy >= surf_h)
            sy = surf_h - 1;
        const uint8_t *srow = window_bgra + (size_t)sy * (size_t)window_stride;
        uint8_t *drow = mask + (size_t)(y + border) * (size_t)mw + (size_t)border;
        uint64_t sx_acc = 0;
        for (int32_t x = 0; x < ww; x++) {
            size_t sx = (size_t)(sx_acc >> 16);
            if (sx >= (size_t)surf_w)
                sx = (size_t)surf_w - 1u;
            drow[x] = srow[sx * 4u + 3u];
            sx_acc += sx_step;
        }
    }

    float *grid = NULL;
    int32_t gw = 0, gh = 0, pad = 0, ds = 1;
    if (stdev > 0.001f) {
        int32_t maxdim = ww > wh ? ww : wh;
        ds = (maxdim + 199) / 200;
        if (ds < 1)
            ds = 1;
        int32_t ds_cap = (int32_t)(stdev / 2.0f);
        if (ds_cap < 1)
            ds_cap = 1;
        if (ds > ds_cap)
            ds = ds_cap;
        int32_t dsw = (ww + ds - 1) / ds;
        int32_t dsh = (wh + ds - 1) / ds;
        float sigma_ds = stdev / (float)ds;
        int32_t rad = (int32_t)ceilf(4.0f * sigma_ds);
        if (rad < 1)
            rad = 1;
        int32_t max_margin = ml;
        if (mr > max_margin)
            max_margin = mr;
        if (mt > max_margin)
            max_margin = mt;
        if (mb > max_margin)
            max_margin = mb;
        int32_t max_off = (int32_t)(fabsf(ox) + fabsf(oy) + 0.5f);
        int32_t need_pad = (max_margin + max_off + ds - 1) / ds + 4;
        pad = rad + 2;
        if (need_pad > pad)
            pad = need_pad;
        gw = dsw + pad * 2;
        gh = dsh + pad * 2;
        float *g0 = (float *)calloc((size_t)gw * (size_t)gh, sizeof(float));
        float *g1 = (float *)calloc((size_t)gw * (size_t)gh, sizeof(float));
        float *weights = (float *)malloc((size_t)(rad * 2 + 1) * sizeof(float));
        if (g0 == NULL || g1 == NULL || weights == NULL) {
            free(g0);
            free(g1);
            free(weights);
            free(mask);
            free(samples);
            return NULL;
        }
        double sumw = 0.0;
        for (int32_t k = -rad; k <= rad; k++) {
            float v = expf(-0.5f * (float)(k * k) / (sigma_ds * sigma_ds));
            weights[k + rad] = v;
            sumw += (double)v;
        }
        if (sumw > 0.0) {
            for (int32_t k = 0; k <= rad * 2; k++)
                weights[k] = (float)(weights[k] / sumw);
        }
        float inv_cell = 1.0f / ((float)ds * (float)ds * 255.0f);
        for (int32_t jy = 0; jy < dsh; jy++) {
            int32_t y0 = jy * ds;
            int32_t y1 = y0 + ds;
            if (y1 > wh)
                y1 = wh;
            for (int32_t jx = 0; jx < dsw; jx++) {
                int32_t x0 = jx * ds;
                int32_t x1 = x0 + ds;
                if (x1 > ww)
                    x1 = ww;
                uint32_t sum = 0;
                for (int32_t y = y0; y < y1; y++) {
                    const uint8_t *row =
                        mask + (size_t)(y + border) * (size_t)mw + (size_t)(border + x0);
                    for (int32_t x = x0; x < x1; x++)
                        sum += row[x - x0];
                }
                g0[(size_t)(jy + pad) * (size_t)gw + (size_t)(jx + pad)] = (float)sum * inv_cell;
            }
        }
        for (int32_t y = pad; y < pad + dsh; y++) {
            const float *srow = g0 + (size_t)y * (size_t)gw;
            float *drow = g1 + (size_t)y * (size_t)gw;
            memset(drow, 0, (size_t)gw * sizeof(float));
            for (int32_t k = -rad; k <= rad; k++) {
                float w = weights[k + rad];
                int32_t x0 = k < 0 ? -k : 0;
                int32_t x1 = k > 0 ? gw - k : gw;
                const float *src = srow + k;
                for (int32_t x = x0; x < x1; x++)
                    drow[x] += src[x] * w;
            }
        }
        for (int32_t y = 0; y < gh; y++) {
            float *drow = g0 + (size_t)y * (size_t)gw;
            memset(drow, 0, (size_t)gw * sizeof(float));
            int32_t k0 = -rad;
            if (y + k0 < 0)
                k0 = -y;
            int32_t k1 = rad;
            if (y + k1 >= gh)
                k1 = gh - 1 - y;
            for (int32_t k = k0; k <= k1; k++) {
                const float *src = g1 + (size_t)(y + k) * (size_t)gw;
                float w = weights[k + rad];
                for (int32_t x = 0; x < gw; x++)
                    drow[x] += src[x] * w;
            }
        }
        free(g1);
        free(weights);
        grid = g0;
    }

    int32_t *odx = NULL, *ody = NULL, *edx = NULL, *edy = NULL;
    int32_t on = 0, en = 0;
    if (outer_r > 0) {
        int32_t side = outer_r * 2 + 1;
        size_t cap = (size_t)side * (size_t)side;
        odx = (int32_t *)malloc(cap * sizeof(int32_t));
        ody = (int32_t *)malloc(cap * sizeof(int32_t));
        if (odx == NULL || ody == NULL) {
            free(odx);
            free(ody);
            free(grid);
            free(mask);
            free(samples);
            return NULL;
        }
        for (int32_t dy = -outer_r; dy <= outer_r; dy++) {
            for (int32_t dx = -outer_r; dx <= outer_r; dx++) {
                if (dx * dx + dy * dy > outer_r * outer_r)
                    continue;
                odx[on] = dx;
                ody[on] = dy;
                on++;
            }
        }
    }
    if (inner_r > 0) {
        int32_t side = inner_r * 2 + 1;
        size_t cap = (size_t)side * (size_t)side;
        edx = (int32_t *)malloc(cap * sizeof(int32_t));
        edy = (int32_t *)malloc(cap * sizeof(int32_t));
        if (edx == NULL || edy == NULL) {
            free(odx);
            free(ody);
            free(edx);
            free(edy);
            free(grid);
            free(mask);
            free(samples);
            return NULL;
        }
        for (int32_t dy = -inner_r; dy <= inner_r; dy++) {
            for (int32_t dx = -inner_r; dx <= inner_r; dx++) {
                if (dx * dx + dy * dy > inner_r * inner_r)
                    continue;
                edx[en] = dx;
                edy[en] = dy;
                en++;
            }
        }
    }

    int32_t *sx0 = NULL, *sy0 = NULL;
    float *stx = NULL, *sty = NULL;
    if (grid != NULL) {
        sx0 = (int32_t *)malloc((size_t)ew * sizeof(int32_t));
        stx = (float *)malloc((size_t)ew * sizeof(float));
        sy0 = (int32_t *)malloc((size_t)eh * sizeof(int32_t));
        sty = (float *)malloc((size_t)eh * sizeof(float));
        if (sx0 == NULL || stx == NULL || sy0 == NULL || sty == NULL) {
            free(sx0);
            free(stx);
            free(sy0);
            free(sty);
            free(odx);
            free(ody);
            free(edx);
            free(edy);
            free(grid);
            free(mask);
            free(samples);
            return NULL;
        }
        float inv_ds = 1.0f / (float)ds;
        for (int32_t ix = 0; ix < ew; ix++) {
            float fx = (float)(-ml + ix) + 0.5f;
            float gx = (fx - ox) * inv_ds - 0.5f + (float)pad;
            float fl = floorf(gx);
            sx0[ix] = (int32_t)fl;
            stx[ix] = gx - fl;
        }
        for (int32_t iy = 0; iy < eh; iy++) {
            float fy = (float)(-mt + iy) + 0.5f;
            float gy = (fy - oy) * inv_ds - 0.5f + (float)pad;
            float fl = floorf(gy);
            sy0[iy] = (int32_t)fl;
            sty[iy] = gy - fl;
        }
    }

    int32_t row_words = (ew + 63) / 64;
    size_t bit_words = (size_t)eh * (size_t)row_words;
    uint64_t *active_opaque = (uint64_t *)calloc(bit_words, sizeof(uint64_t));
    uint64_t *active_general = (uint64_t *)calloc(bit_words, sizeof(uint64_t));
    int have_bits = active_opaque != NULL && active_general != NULL;
    if (!have_bits) {
        free(active_opaque);
        free(active_general);
        active_opaque = NULL;
        active_general = NULL;
        row_words = 0;
    }

    int32_t x_origin = -ml;
    int32_t y_origin = -mt;
    for (int32_t iy = 0; iy < eh; iy++) {
        int32_t py = y_origin + iy;
        int in_y = py >= 0 && py < wh;
        int32_t row_off = (py + border) * mw + border;
        int32_t gy0 = 0;
        float ty = 0.0f;
        const float *g0row = NULL;
        const float *g1row = NULL;
        if (grid != NULL) {
            gy0 = sy0[iy];
            ty = sty[iy];
            g0row = grid + (size_t)gy0 * (size_t)gw;
            g1row = g0row + gw;
        }
        sl_shadow_sample_t *srow = samples + (size_t)iy * (size_t)ew;
        uint64_t *orow = have_bits ? active_opaque + (size_t)iy * (size_t)row_words : NULL;
        uint64_t *grow = have_bits ? active_general + (size_t)iy * (size_t)row_words : NULL;
        for (int32_t ix0 = 0; ix0 < ew; ix0 += 64) {
            int32_t nbits = ew - ix0;
            if (nbits > 64)
                nbits = 64;
            uint64_t wo = 0, wg = 0;
            for (int32_t b = 0; b < nbits; b++) {
                int32_t ix = ix0 + b;
                int32_t px = x_origin + ix;
                int in_x = px >= 0 && px < ww;
                uint8_t cov8 = (in_x && in_y) ? mask[(size_t)(row_off + px)] : 0u;
                float shadow;
                if (grid != NULL) {
                    int32_t x0 = sx0[ix];
                    float tx = stx[ix];
                    float v00 = g0row[x0];
                    float v10 = g0row[x0 + 1];
                    float v01 = g1row[x0];
                    float v11 = g1row[x0 + 1];
                    float top = v00 + (v10 - v00) * tx;
                    float bot = v01 + (v11 - v01) * tx;
                    shadow = top + (bot - top) * ty;
                } else {
                    int32_t sx = (int32_t)floorf((float)px + 0.5f - ox);
                    int32_t sy = (int32_t)floorf((float)py + 0.5f - oy);
                    shadow = (sx >= 0 && sx < ww && sy >= 0 && sy < wh)
                                 ? (float)mask[(size_t)((sy + border) * mw + border + sx)] / 255.0f
                                 : 0.0f;
                }
                if (shadow < 0.0f)
                    shadow = 0.0f;
                else if (shadow > 1.0f)
                    shadow = 1.0f;
                sl_shadow_sample_t *smp = &srow[ix];
                smp->cov = cov8;
                uint16_t s16 = (uint16_t)(shadow * 65535.0f + 0.5f);
                smp->s = s16;
                uint64_t sbit = s16 != 0u ? 1ULL : 0ULL;
                wg |= sbit << b;
                wo |= (sbit & (cov8 != 255u ? 1ULL : 0ULL)) << b;
            }
            if (have_bits) {
                orow[ix0 >> 6] = wo;
                grow[ix0 >> 6] = wg;
            }
        }
    }

    if (outer_r == 1) {
        for (int32_t py = -1; py < wh + 1; py++) {
            int32_t row_off = (py + border) * mw + border;
            int32_t syi = py + mt;
            const uint8_t *mrow = mask + (size_t)row_off;
            const uint8_t *up = mrow - mw;
            const uint8_t *dn = mrow + mw;
            sl_shadow_sample_t *srow = samples + (size_t)syi * (size_t)ew;
            for (int32_t px = -1; px < ww + 1; px++) {
                uint8_t center = mrow[px];
                if (center == 255u)
                    continue;
                uint8_t max_s = center;
                uint8_t s = mrow[px - 1];
                if (s > max_s)
                    max_s = s;
                s = mrow[px + 1];
                if (s > max_s)
                    max_s = s;
                s = up[px];
                if (s > max_s)
                    max_s = s;
                s = dn[px];
                if (s > max_s)
                    max_s = s;
                if (max_s > center) {
                    int32_t ix = px + ml;
                    srow[ix].r = (uint16_t)((uint32_t)(max_s - center) * 257u);
                    sl_alpha_bits_set(active_opaque, active_general, row_words, syi, ix);
                }
            }
        }
    } else if (outer_r > 0 && on > 0) {
        for (int32_t py = -outer_r; py < wh + outer_r; py++) {
            int32_t row_off = (py + border) * mw + border;
            int32_t syi = py + mt;
            for (int32_t px = -outer_r; px < ww + outer_r; px++) {
                uint8_t center = mask[(size_t)(row_off + px)];
                if (center == 255u)
                    continue;
                uint8_t max_s = center;
                for (int32_t k = 0; k < on; k++) {
                    uint8_t s = mask[(size_t)(row_off + px + ody[k] * mw + odx[k])];
                    if (s > max_s)
                        max_s = s;
                }
                if (max_s > center) {
                    int32_t ix = px + ml;
                    samples[(size_t)syi * (size_t)ew + (size_t)ix].r =
                        (uint16_t)((uint32_t)(max_s - center) * 257u);
                    sl_alpha_bits_set(active_opaque, active_general, row_words, syi, ix);
                }
            }
        }
    }

    if (inner_r > 0) {
        uint8_t *h1 = NULL;
        if (inner_r == 2) {
            h1 = (uint8_t *)malloc((size_t)mw * (size_t)mh);
            if (h1 != NULL) {
                for (int32_t y = 0; y < mh; y++) {
                    const uint8_t *mrow = mask + (size_t)y * (size_t)mw;
                    uint8_t *hrow = h1 + (size_t)y * (size_t)mw;
                    hrow[0] = 0;
                    hrow[mw - 1] = 0;
                    for (int32_t x = 1; x < mw - 1; x++) {
                        uint8_t a = mrow[x - 1], b = mrow[x], c = mrow[x + 1];
                        uint8_t mn = a < b ? a : b;
                        if (c < mn)
                            mn = c;
                        hrow[x] = mn;
                    }
                }
                for (int32_t y = 0; y < wh; y++) {
                    int32_t my = y + border;
                    const uint8_t *hrow = h1 + (size_t)my * (size_t)mw;
                    const uint8_t *hup = h1 + (size_t)(my - 1) * (size_t)mw;
                    const uint8_t *hdn = h1 + (size_t)(my + 1) * (size_t)mw;
                    const uint8_t *mrow = mask + (size_t)my * (size_t)mw;
                    const uint8_t *mup = mask + (size_t)(my - 2) * (size_t)mw;
                    const uint8_t *mdn = mask + (size_t)(my + 2) * (size_t)mw;
                    sl_shadow_sample_t *srow = samples + (size_t)(y + mt) * (size_t)ew;
                    for (int32_t x = 0; x < ww; x++) {
                        int32_t mx = x + border;
                        uint8_t cov8 = mrow[mx];
                        if (cov8 == 0u)
                            continue;
                        uint8_t mn = hrow[mx - 1];
                        if (hrow[mx + 1] < mn)
                            mn = hrow[mx + 1];
                        if (hup[mx] < mn)
                            mn = hup[mx];
                        if (hdn[mx] < mn)
                            mn = hdn[mx];
                        if (mup[mx] < mn)
                            mn = mup[mx];
                        if (mdn[mx] < mn)
                            mn = mdn[mx];
                        if (mn < cov8) {
                            srow[x + ml].g = (uint16_t)((uint32_t)(cov8 - mn) * 257u);
                            sl_alpha_bits_set(active_opaque, active_general, row_words, y + mt,
                                              x + ml);
                        }
                    }
                }
            }
            free(h1);
        } else if (inner_r == 1) {
            for (int32_t y = 0; y < wh; y++) {
                int32_t my = y + border;
                const uint8_t *mrow = mask + (size_t)my * (size_t)mw;
                const uint8_t *mup = mask + (size_t)(my - 1) * (size_t)mw;
                const uint8_t *mdn = mask + (size_t)(my + 1) * (size_t)mw;
                sl_shadow_sample_t *srow = samples + (size_t)(y + mt) * (size_t)ew;
                for (int32_t x = 0; x < ww; x++) {
                    int32_t mx = x + border;
                    uint8_t cov8 = mrow[mx];
                    if (cov8 == 0u)
                        continue;
                    uint8_t mn = cov8;
                    if (mrow[mx - 1] < mn)
                        mn = mrow[mx - 1];
                    if (mrow[mx + 1] < mn)
                        mn = mrow[mx + 1];
                    if (mup[mx] < mn)
                        mn = mup[mx];
                    if (mdn[mx] < mn)
                        mn = mdn[mx];
                    if (mn < cov8) {
                        srow[x + ml].g = (uint16_t)((uint32_t)(cov8 - mn) * 257u);
                        sl_alpha_bits_set(active_opaque, active_general, row_words, y + mt, x + ml);
                    }
                }
            }
        } else {
            for (int32_t y = 0; y < wh; y++) {
                int32_t my = y + border;
                int32_t row_off = my * mw + border;
                sl_shadow_sample_t *srow = samples + (size_t)(y + mt) * (size_t)ew;
                for (int32_t x = 0; x < ww; x++) {
                    uint8_t cov8 = mask[(size_t)(row_off + x)];
                    if (cov8 == 0u)
                        continue;
                    uint8_t mn = cov8;
                    for (int32_t k = 0; k < en; k++) {
                        uint8_t s = mask[(size_t)(row_off + x + edy[k] * mw + edx[k])];
                        if (s < mn)
                            mn = s;
                    }
                    if (mn < cov8) {
                        srow[x + ml].g = (uint16_t)((uint32_t)(cov8 - mn) * 257u);
                        sl_alpha_bits_set(active_opaque, active_general, row_words, y + mt, x + ml);
                    }
                }
            }
        }
    }
    free(sx0);
    free(stx);
    free(sy0);
    free(sty);
    free(odx);
    free(ody);
    free(edx);
    free(edy);
    free(grid);
    free(mask);
    if (out_opaque != NULL)
        *out_opaque = active_opaque;
    else
        free(active_opaque);
    if (out_general != NULL)
        *out_general = active_general;
    else
        free(active_general);
    if (out_row_words != NULL)
        *out_row_words = row_words;
    return samples;
}

static void sl_alpha_shadow_entry_clear(sl_alpha_shadow_entry_t *e) {
    free(e->samples);
    free(e->active_opaque);
    free(e->active_general);
    free(e->layer);
    free(e->layer_bits);
    memset(e, 0, sizeof(*e));
}

static size_t sl_alpha_shadow_entry_bytes(const sl_alpha_shadow_entry_t *e) {
    if (!e->used)
        return 0;
    size_t count = (size_t)e->ew * (size_t)e->eh;
    size_t words = (size_t)e->eh * (size_t)e->row_words;
    size_t bytes = 0;
    if (e->samples != NULL)
        bytes += count * sizeof(sl_shadow_sample_t);
    if (e->active_opaque != NULL)
        bytes += words * sizeof(uint64_t);
    if (e->active_general != NULL)
        bytes += words * sizeof(uint64_t);
    if (e->layer != NULL)
        bytes += count * sizeof(uint32_t);
    if (e->layer_bits != NULL)
        bytes += words * sizeof(uint64_t);
    return bytes;
}

static size_t sl_alpha_shadow_total_bytes(void) {
    size_t total = 0;
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++)
        total += sl_alpha_shadow_entry_bytes(&g_alpha_shadow[i]);
    return total;
}

size_t sl_alpha_shadow_cache_bytes(void) {
    return sl_alpha_shadow_total_bytes();
}

size_t sl_alpha_shadow_cache_entry_count(void) {
    size_t n = 0;
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
        if (g_alpha_shadow[i].used)
            n++;
    }
    return n;
}

void sl_alpha_shadow_cache_evict_except(const uint32_t *live_wids, size_t live_count) {
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
        sl_alpha_shadow_entry_t *e = &g_alpha_shadow[i];
        if (!e->used)
            continue;
        int live = 0;
        if (live_wids != NULL) {
            for (size_t j = 0; j < live_count; j++) {
                if (live_wids[j] == e->key.shape_id) {
                    live = 1;
                    break;
                }
            }
        }
        if (!live)
            sl_alpha_shadow_entry_clear(e);
    }
}

void sl_alpha_shadow_cache_drop_layer(uint32_t shape_id, uint64_t shape_hash) {
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
        sl_alpha_shadow_entry_t *e = &g_alpha_shadow[i];
        if (!e->used || e->key.shape_id != shape_id || e->key.shape_hash != shape_hash)
            continue;
        free(e->layer);
        free(e->layer_bits);
        e->layer = NULL;
        e->layer_bits = NULL;
        e->layer_sig = 0;
    }
}

static sl_alpha_shadow_entry_t *
sl_alpha_shadow_acquire(const sl_alpha_shadow_key_t *key, float stdev, float ox, float oy,
                        float outer_w, float inner_w, const uint8_t *window_bgra,
                        uint32_t window_stride, int32_t ew, int32_t eh) {
    int free_idx = -1;
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
        sl_alpha_shadow_entry_t *e = &g_alpha_shadow[i];
        if (!e->used)
            continue;
        if (e->ew == ew && e->eh == eh && sl_alpha_key_match(&e->key, key)) {
            e->stamp = g_alpha_shadow_clock++;
            g_alpha_shadow_hits++;
            return e;
        }
        if (e->key.shape_id == key->shape_id) {
            /* At most one entry per window id: replace its old shape now. */
            sl_alpha_shadow_entry_clear(e);
            if (free_idx < 0)
                free_idx = i;
        }
    }
    if (free_idx < 0) {
        for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
            if (!g_alpha_shadow[i].used) {
                free_idx = i;
                break;
            }
        }
    }
    size_t count = (size_t)ew * (size_t)eh;
    int32_t row_words = (ew + 63) / 64;
    size_t bit_words = (size_t)eh * (size_t)row_words;
    size_t base_bytes = count * sizeof(sl_shadow_sample_t) + 2u * bit_words * sizeof(uint64_t);
    for (;;) {
        size_t used_count = 0;
        size_t total = 0;
        for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
            if (g_alpha_shadow[i].used) {
                used_count++;
                total += sl_alpha_shadow_entry_bytes(&g_alpha_shadow[i]);
            }
        }
        int need_slot = free_idx < 0;
        int need_limit = total + base_bytes > g_alpha_shadow_limit_bytes;
        if (!need_slot && !need_limit)
            break;
        if (used_count == 0)
            break;
        int victim = -1;
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
            sl_alpha_shadow_entry_t *e = &g_alpha_shadow[i];
            if (!e->used)
                continue;
            if (e->stamp < oldest) {
                oldest = e->stamp;
                victim = i;
            }
        }
        if (victim < 0)
            break;
        sl_alpha_shadow_entry_clear(&g_alpha_shadow[victim]);
        if (free_idx < 0)
            free_idx = victim;
    }
    if (free_idx < 0) {
        free_idx = 0;
        sl_alpha_shadow_entry_clear(&g_alpha_shadow[0]);
    }
    uint64_t *active_opaque = NULL, *active_general = NULL;
    int32_t built_row_words = 0;
    sl_shadow_sample_t *samples =
        sl_alpha_shadow_build(key, stdev, ox, oy, outer_w, inner_w, window_bgra, window_stride,
                              &active_opaque, &active_general, &built_row_words);
    if (samples == NULL)
        return NULL;
    sl_alpha_shadow_entry_t *slot = &g_alpha_shadow[free_idx];
    slot->used = 1;
    slot->stamp = g_alpha_shadow_clock++;
    slot->key = *key;
    slot->ew = ew;
    slot->eh = eh;
    slot->row_words = built_row_words;
    slot->samples = samples;
    slot->active_opaque = active_opaque;
    slot->active_general = active_general;
    slot->layer = NULL;
    slot->layer_bits = NULL;
    slot->layer_sig = 0;
    g_alpha_shadow_misses++;
    return slot;
}

static uint64_t sl_alpha_layer_signature(const sl_shadow_params_t *p, float win_a) {
    uint64_t h = 14695981039346656037ULL;
    uint32_t bits = 0;
    memcpy(&bits, &p->density, sizeof(bits));
    h = (h ^ (uint64_t)bits) * 1099511628211ULL;
    h = (h ^ (uint64_t)(uint32_t)p->flags) * 1099511628211ULL;
    memcpy(&bits, &p->rim_density, sizeof(bits));
    h = (h ^ (uint64_t)bits) * 1099511628211ULL;
    memcpy(&bits, &p->inner_rim_density, sizeof(bits));
    h = (h ^ (uint64_t)bits) * 1099511628211ULL;
    h = (h ^ (uint64_t)p->rim_color) * 1099511628211ULL;
    h = (h ^ (uint64_t)p->inner_rim_color) * 1099511628211ULL;
    memcpy(&bits, &win_a, sizeof(bits));
    h = (h ^ (uint64_t)bits) * 1099511628211ULL;
    return h;
}

typedef struct sl_alpha_premul_ctx {
    float win_a;
    float rim_density;
    float density;
    float inner_density;
    float rr, rg, rb;
    float ir, ig, ib;
    int no_rim;
    int no_inner;
} sl_alpha_premul_ctx_t;

static void sl_alpha_premul_ctx_init(sl_alpha_premul_ctx_t *c, const sl_shadow_params_t *p,
                                     float win_a) {
    c->win_a = win_a;
    c->rim_density = p->rim_density;
    c->density = p->density;
    c->inner_density = p->inner_rim_density;
    c->rr = (float)((p->rim_color >> 16) & 0xffu) / 255.0f;
    c->rg = (float)((p->rim_color >> 8) & 0xffu) / 255.0f;
    c->rb = (float)(p->rim_color & 0xffu) / 255.0f;
    c->ir = (float)((p->inner_rim_color >> 16) & 0xffu) / 255.0f;
    c->ig = (float)((p->inner_rim_color >> 8) & 0xffu) / 255.0f;
    c->ib = (float)(p->inner_rim_color & 0xffu) / 255.0f;
    c->no_rim = (p->flags & SL_SHADOW_FLAG_NO_RIM) != 0;
    c->no_inner = (p->flags & SL_SHADOW_FLAG_NO_INNER_RIM) != 0;
}

static inline uint32_t sl_alpha_premul_px(const sl_shadow_sample_t *smp,
                                          const sl_alpha_premul_ctx_t *c) {
    float cov = (float)smp->cov * (1.0f / 255.0f);
    float W = c->win_a * cov;
    float rim = ((float)smp->r * (1.0f / 65535.0f)) * c->rim_density * c->win_a * (1.0f - W);
    if (c->no_rim)
        rim = 0.0f;
    float diff =
        ((float)smp->s * (1.0f / 65535.0f)) * c->density * c->win_a * (1.0f - W) * (1.0f - rim);
    float inner = ((float)smp->g * (1.0f / 65535.0f)) * c->inner_density * W;
    if (c->no_inner)
        inner = 0.0f;
    float alpha = rim + diff + inner;
    if (alpha <= 0.0005f)
        return 0u;
    if (alpha > 1.0f)
        alpha = 1.0f;
    uint32_t sa = (uint32_t)(alpha * 255.0f + 0.5f);
    if (sa == 0u)
        return 0u;
    if (sa > 255u)
        sa = 255u;
    float br = c->rr * rim + c->ir * inner;
    float bg = c->rg * rim + c->ig * inner;
    float bb = c->rb * rim + c->ib * inner;
    if (br < 0.0f)
        br = 0.0f;
    else if (br > 1.0f)
        br = 1.0f;
    if (bg < 0.0f)
        bg = 0.0f;
    else if (bg > 1.0f)
        bg = 1.0f;
    if (bb < 0.0f)
        bb = 0.0f;
    else if (bb > 1.0f)
        bb = 1.0f;
    uint32_t sb = (uint32_t)(bb * 255.0f + 0.5f);
    uint32_t sg = (uint32_t)(bg * 255.0f + 0.5f);
    uint32_t sr = (uint32_t)(br * 255.0f + 0.5f);
    return (sa << 24) | (sr << 16) | (sg << 8) | sb;
}

static void sl_alpha_shadow_fill_layer(const sl_alpha_shadow_entry_t *entry,
                                       const sl_shadow_params_t *p, float win_a, int32_t ew,
                                       int32_t eh, uint32_t *layer, uint64_t *lbits) {
    int32_t row_words = entry->row_words;
    const sl_shadow_sample_t *samples = entry->samples;
    const uint64_t *bits = (win_a >= 0.999f) ? entry->active_opaque : entry->active_general;
    sl_alpha_premul_ctx_t ctx;
    sl_alpha_premul_ctx_init(&ctx, p, win_a);
    if (bits != NULL && row_words > 0) {
        for (int32_t iy = 0; iy < eh; iy++) {
            const uint64_t *brow = bits + (size_t)iy * (size_t)row_words;
            const sl_shadow_sample_t *srow = samples + (size_t)iy * (size_t)ew;
            uint32_t *lrow = layer + (size_t)iy * (size_t)ew;
            uint64_t *lbits_row = lbits != NULL ? lbits + (size_t)iy * (size_t)row_words : NULL;
            for (int32_t w = 0; w < row_words; w++) {
                uint64_t word = brow[w];
                uint64_t out_word = 0;
                while (word) {
                    int b = __builtin_ctzll(word);
                    int32_t ix = (w << 6) + b;
                    uint32_t lp = sl_alpha_premul_px(&srow[ix], &ctx);
                    lrow[ix] = lp;
                    if (lp != 0u)
                        out_word |= 1ULL << b;
                    word &= word - 1ULL;
                }
                if (lbits_row != NULL)
                    lbits_row[w] = out_word;
            }
        }
    } else {
        for (int32_t iy = 0; iy < eh; iy++) {
            const sl_shadow_sample_t *srow = samples + (size_t)iy * (size_t)ew;
            uint32_t *lrow = layer + (size_t)iy * (size_t)ew;
            uint64_t *lbits_row = lbits != NULL ? lbits + (size_t)iy * (size_t)row_words : NULL;
            for (int32_t ix = 0; ix < ew; ix++) {
                uint32_t lp = sl_alpha_premul_px(&srow[ix], &ctx);
                lrow[ix] = lp;
                if (lp != 0u && lbits_row != NULL)
                    lbits_row[ix >> 6] |= 1ULL << (ix & 63);
            }
        }
    }
}

static uint32_t *sl_alpha_shadow_layer_get(sl_alpha_shadow_entry_t *entry,
                                           const sl_shadow_params_t *p, float win_a, int32_t ew,
                                           int32_t eh) {
    uint64_t sig = sl_alpha_layer_signature(p, win_a);
    if (entry->layer != NULL && entry->layer_sig == sig)
        return entry->layer;
    if (entry->layer != NULL || entry->layer_bits != NULL) {
        free(entry->layer);
        free(entry->layer_bits);
        entry->layer = NULL;
        entry->layer_bits = NULL;
        entry->layer_sig = 0;
    }
    size_t count = (size_t)ew * (size_t)eh;
    size_t layer_bytes = count * sizeof(uint32_t);
    size_t bit_words = entry->row_words > 0 ? (size_t)eh * (size_t)entry->row_words : 0u;
    size_t bits_bytes = bit_words * sizeof(uint64_t);
    /* Evict other windows oldest-first so this layer fits; keep the entry in
     * use valid even if it alone exceeds the budget. */
    for (;;) {
        size_t total = sl_alpha_shadow_total_bytes();
        if (total + layer_bytes + bits_bytes <= g_alpha_shadow_limit_bytes)
            break;
        int victim = -1;
        uint64_t oldest = UINT64_MAX;
        for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
            sl_alpha_shadow_entry_t *e = &g_alpha_shadow[i];
            if (!e->used || e == entry)
                continue;
            if (e->stamp < oldest) {
                oldest = e->stamp;
                victim = i;
            }
        }
        if (victim < 0)
            break;
        sl_alpha_shadow_entry_clear(&g_alpha_shadow[victim]);
    }
    uint32_t *layer = (uint32_t *)calloc(count, sizeof(uint32_t));
    if (layer == NULL)
        return NULL;
    uint64_t *lbits = NULL;
    if (bit_words > 0) {
        lbits = (uint64_t *)calloc(bit_words, sizeof(uint64_t));
        if (lbits == NULL) {
            free(layer);
            return NULL;
        }
    }
    sl_alpha_shadow_fill_layer(entry, p, win_a, ew, eh, layer, lbits);
    entry->layer = layer;
    entry->layer_bits = lbits;
    entry->layer_sig = sig;
    return layer;
}

static int sl_shadow_alpha_setup(const sl_shadow_params_t *params, float window_alpha, float scale,
                                 int32_t ww, int32_t wh, sl_shadow_params_t *p, float *out_stdev,
                                 float *out_ox, float *out_oy, float *out_outer, float *out_inner,
                                 int32_t *out_ml, int32_t *out_mr, int32_t *out_mt,
                                 int32_t *out_mb) {
    if (!(scale > 1.0f))
        scale = 1.0f;
    if (!sl_shadow_prepare_params(params, p))
        return 0;
    *out_stdev = sl_shadow_effective_stdev(p->std_dev, scale);
    *out_ox = (float)p->offset_x * scale;
    *out_oy = (float)p->offset_y * scale;
    *out_outer = sl_shadow_outer_rim_width_px(scale);
    *out_inner = sl_shadow_inner_rim_width_px(scale);
    sl_clip_rect_t expanded;
    sl_shadow_bounds(p, scale, 0, 0, ww, wh, &expanded);
    *out_ml = -expanded.x0;
    *out_mr = expanded.x1 - ww;
    *out_mt = -expanded.y0;
    *out_mb = expanded.y1 - wh;
    (void)window_alpha;
    return 1;
}

void sl_draw_window_shadow_alpha_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                                      sl_clip_rect_t dirty, int32_t wx, int32_t wy, int32_t ww,
                                      int32_t wh, const sl_shadow_params_t *params,
                                      float window_alpha, float scale, const uint8_t *window_bgra,
                                      uint32_t window_stride, int32_t surface_w, int32_t surface_h,
                                      uint32_t shape_id) {
    if (base == NULL || window_bgra == NULL || ww <= 0 || wh <= 0 || surface_w <= 0 ||
        surface_h <= 0 || window_stride < (uint32_t)surface_w * 4u || window_alpha <= 0.001f)
        return;
    if (!(scale > 1.0f))
        scale = 1.0f;
    sl_shadow_params_t p;
    float stdev, ox, oy, outer_w, inner_w;
    int32_t ml, mr, mt, mb;
    if (!sl_shadow_alpha_setup(params, window_alpha, scale, ww, wh, &p, &stdev, &ox, &oy, &outer_w,
                               &inner_w, &ml, &mr, &mt, &mb))
        return;
    int32_t ew = ww + ml + mr;
    int32_t eh = wh + mt + mb;
    int32_t x0 = wx - ml;
    int32_t y0 = wy - mt;
    sl_clip_rect_t expanded = {x0, y0, x0 + ew, y0 + eh};
    sl_clip_rect_t screen = {0, 0, (int32_t)fb_w, (int32_t)fb_h};
    sl_clip_rect_t vis = sl_clip_intersect(sl_clip_intersect(dirty, expanded), screen);
    if (p.flags & SL_SHADOW_FLAG_CLIP_TOP) {
        if (vis.y0 < wy)
            vis.y0 = wy;
    }
    if (vis.x0 >= vis.x1 || vis.y0 >= vis.y1)
        return; /* no shadow pixel visible on screen: skip hash and build */

    uint64_t shape_hash = sl_alpha_shape_hash(window_bgra, window_stride, surface_w, surface_h);
    sl_alpha_shadow_key_t key;
    memset(&key, 0, sizeof(key));
    key.shape_hash = shape_hash;
    key.shape_id = shape_id;
    key.ww = ww;
    key.wh = wh;
    key.surf_w = surface_w;
    key.surf_h = surface_h;
    key.ml = ml;
    key.mr = mr;
    key.mt = mt;
    key.mb = mb;
    key.stdev_m = (int64_t)llroundf(stdev * 1000.0f);
    key.ox_m = (int64_t)llroundf(ox * 1000.0f);
    key.oy_m = (int64_t)llroundf(oy * 1000.0f);
    key.rim_m = (int64_t)llroundf(outer_w * 1000.0f);
    key.inner_m = (int64_t)llroundf(inner_w * 1000.0f);
    sl_alpha_shadow_entry_t *entry = sl_alpha_shadow_acquire(&key, stdev, ox, oy, outer_w, inner_w,
                                                             window_bgra, window_stride, ew, eh);
    if (entry == NULL)
        return;
    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    const sl_shadow_sample_t *samples = entry->samples;
    const uint32_t *layer = sl_alpha_shadow_layer_get(entry, &p, win_a, ew, eh);
    const uint64_t *bits = (win_a >= 0.999f) ? entry->active_opaque : entry->active_general;
    if (layer != NULL && entry->layer_bits != NULL && entry->row_words > 0) {
        int32_t row_words = entry->row_words;
        int32_t lx0 = vis.x0 - x0;
        int32_t lx1 = vis.x1 - x0;
        int32_t w0 = lx0 >> 6;
        int32_t w1 = (lx1 - 1) >> 6;
        uint64_t mask0 = ~0ULL << (lx0 & 63);
        uint64_t mask1 = (lx1 & 63) ? ((1ULL << (lx1 & 63)) - 1ULL) : ~0ULL;
        for (int32_t py = vis.y0; py < vis.y1; py++) {
            uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
            int32_t ly = py - y0;
            const uint32_t *lrow = layer + (size_t)ly * (size_t)ew;
            const uint64_t *brow = entry->layer_bits + (size_t)ly * (size_t)row_words;
            for (int32_t w = w0; w <= w1; w++) {
                uint64_t word = brow[w];
                if (w == w0)
                    word &= mask0;
                if (w == w1)
                    word &= mask1;
                while (word) {
                    int b = __builtin_ctzll(word);
                    int32_t ix = (w << 6) + b;
                    sl_shadow_blend_premul_pixel(drow, x0 + ix, lrow[ix]);
                    word &= word - 1ULL;
                }
            }
        }
    } else if (bits != NULL && entry->row_words > 0) {
        int32_t row_words = entry->row_words;
        int32_t lx0 = vis.x0 - x0;
        int32_t lx1 = vis.x1 - x0;
        int32_t w0 = lx0 >> 6;
        int32_t w1 = (lx1 - 1) >> 6;
        uint64_t mask0 = ~0ULL << (lx0 & 63);
        uint64_t mask1 = (lx1 & 63) ? ((1ULL << (lx1 & 63)) - 1ULL) : ~0ULL;
        if (layer != NULL) {
            for (int32_t py = vis.y0; py < vis.y1; py++) {
                uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
                int32_t ly = py - y0;
                const uint32_t *lrow = layer + (size_t)ly * (size_t)ew;
                const uint64_t *brow = bits + (size_t)ly * (size_t)row_words;
                for (int32_t w = w0; w <= w1; w++) {
                    uint64_t word = brow[w];
                    if (w == w0)
                        word &= mask0;
                    if (w == w1)
                        word &= mask1;
                    while (word) {
                        int b = __builtin_ctzll(word);
                        int32_t ix = (w << 6) + b;
                        uint32_t lp = lrow[ix];
                        if ((lp >> 24) != 0u)
                            sl_shadow_blend_premul_pixel(drow, x0 + ix, lp);
                        word &= word - 1ULL;
                    }
                }
            }
        } else {
            for (int32_t py = vis.y0; py < vis.y1; py++) {
                uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
                int32_t ly = py - y0;
                const sl_shadow_sample_t *srow = samples + (size_t)ly * (size_t)ew;
                const uint64_t *brow = bits + (size_t)ly * (size_t)row_words;
                for (int32_t w = w0; w <= w1; w++) {
                    uint64_t word = brow[w];
                    if (w == w0)
                        word &= mask0;
                    if (w == w1)
                        word &= mask1;
                    while (word) {
                        int b = __builtin_ctzll(word);
                        int32_t ix = (w << 6) + b;
                        sl_shadow_blend_pixel(drow, x0 + ix, &srow[ix], win_a, &p);
                        word &= word - 1ULL;
                    }
                }
            }
        }
    } else {
        for (int32_t py = vis.y0; py < vis.y1; py++) {
            uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
            const sl_shadow_sample_t *srow =
                samples + (size_t)(py - y0) * (size_t)ew + (size_t)(vis.x0 - x0);
            for (int32_t px = vis.x0; px < vis.x1; px++) {
                const sl_shadow_sample_t *smp = srow + (px - vis.x0);
                if ((smp->r | smp->g) == 0 && (smp->s == 0 || (win_a >= 0.999f && smp->cov == 255)))
                    continue;
                sl_shadow_blend_pixel(drow, px, smp, win_a, &p);
            }
        }
    }
}

static int sl_render_window_shadow_alpha_layer_impl(
    int32_t ww, int32_t wh, const sl_shadow_params_t *params, float window_alpha, float scale,
    const uint8_t *window_bgra, uint32_t window_stride, int32_t surface_w, int32_t surface_h,
    uint64_t shape_hash, uint32_t shape_id, int transient, uint32_t **out_bgra, int32_t *out_w,
    int32_t *out_h, int32_t *out_ml, int32_t *out_mt) {
    if (out_bgra == NULL || out_w == NULL || out_h == NULL || out_ml == NULL || out_mt == NULL)
        return 0;
    *out_bgra = NULL;
    if (window_bgra == NULL || ww <= 0 || wh <= 0 || surface_w <= 0 || surface_h <= 0 ||
        window_stride < (uint32_t)surface_w * 4u || window_alpha <= 0.001f)
        return 0;
    if (!(scale > 1.0f))
        scale = 1.0f;
    sl_shadow_params_t p;
    float stdev, ox, oy, outer_w, inner_w;
    int32_t ml, mr, mt, mb;
    if (!sl_shadow_alpha_setup(params, window_alpha, scale, ww, wh, &p, &stdev, &ox, &oy, &outer_w,
                               &inner_w, &ml, &mr, &mt, &mb))
        return 0;
    int32_t ew = ww + ml + mr;
    int32_t eh = wh + mt + mb;
    sl_alpha_shadow_key_t key;
    memset(&key, 0, sizeof(key));
    key.shape_hash = shape_hash;
    key.shape_id = shape_id;
    key.ww = ww;
    key.wh = wh;
    key.surf_w = surface_w;
    key.surf_h = surface_h;
    key.ml = ml;
    key.mr = mr;
    key.mt = mt;
    key.mb = mb;
    key.stdev_m = (int64_t)llroundf(stdev * 1000.0f);
    key.ox_m = (int64_t)llroundf(ox * 1000.0f);
    key.oy_m = (int64_t)llroundf(oy * 1000.0f);
    key.rim_m = (int64_t)llroundf(outer_w * 1000.0f);
    key.inner_m = (int64_t)llroundf(inner_w * 1000.0f);
    sl_alpha_shadow_entry_t *entry = sl_alpha_shadow_acquire(&key, stdev, ox, oy, outer_w, inner_w,
                                                             window_bgra, window_stride, ew, eh);
    if (entry == NULL)
        return 0;
    size_t count = (size_t)ew * (size_t)eh;
    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    uint32_t *out = NULL;
    if (transient) {
        /* Vulkan upload path: build one temporary CPU layer and leave only
         * the compact sample/active-bit cache behind. */
        out = (uint32_t *)calloc(count, sizeof(uint32_t));
        if (out == NULL)
            return 0;
        sl_alpha_shadow_fill_layer(entry, &p, win_a, ew, eh, out, NULL);
    } else {
        const uint32_t *layer = sl_alpha_shadow_layer_get(entry, &p, win_a, ew, eh);
        if (layer == NULL)
            return 0;
        out = (uint32_t *)malloc(count * sizeof(uint32_t));
        if (out == NULL)
            return 0;
        memcpy(out, layer, count * sizeof(uint32_t));
    }
    *out_bgra = out;
    *out_w = ew;
    *out_h = eh;
    *out_ml = ml;
    *out_mt = mt;
    return 1;
}

int sl_render_window_shadow_alpha_layer(int32_t ww, int32_t wh, const sl_shadow_params_t *params,
                                        float window_alpha, float scale, const uint8_t *window_bgra,
                                        uint32_t window_stride, int32_t surface_w,
                                        int32_t surface_h, uint64_t shape_hash, uint32_t shape_id,
                                        uint32_t **out_bgra, int32_t *out_w, int32_t *out_h,
                                        int32_t *out_ml, int32_t *out_mt) {
    return sl_render_window_shadow_alpha_layer_impl(
        ww, wh, params, window_alpha, scale, window_bgra, window_stride, surface_w, surface_h,
        shape_hash, shape_id, 0, out_bgra, out_w, out_h, out_ml, out_mt);
}

int sl_render_window_shadow_alpha_layer_transient(
    int32_t ww, int32_t wh, const sl_shadow_params_t *params, float window_alpha, float scale,
    const uint8_t *window_bgra, uint32_t window_stride, int32_t surface_w, int32_t surface_h,
    uint64_t shape_hash, uint32_t shape_id, uint32_t **out_bgra, int32_t *out_w, int32_t *out_h,
    int32_t *out_ml, int32_t *out_mt) {
    return sl_render_window_shadow_alpha_layer_impl(
        ww, wh, params, window_alpha, scale, window_bgra, window_stride, surface_w, surface_h,
        shape_hash, shape_id, 1, out_bgra, out_w, out_h, out_ml, out_mt);
}

/* -------------------------------------------------------------------------
 * Premultiplied-safe BGRA IOSurface blitter with AA SDF rounded corners
 * and optional top-crop (e.g. 32pt NSThemeFrame client titlebar suppression).
 * ------------------------------------------------------------------------- */

void sl_blit_iosurface_rounded_cropped_bgra(uint8_t *dst_base, uint32_t dst_stride,
                                            sl_clip_rect_t clip, int32_t rx0, int32_t ry0,
                                            int32_t rw, int32_t rh, IOSurfaceRef src, float opacity,
                                            float corner_radius, int clip_top_corners,
                                            int clip_bottom_corners, int32_t crop_top_px,
                                            int32_t crop_bottom_px) {
    if (src == NULL || dst_base == NULL || rw <= 0 || rh <= 0 || opacity <= 0.0f)
        return;
    if (clip.x0 >= clip.x1 || clip.y0 >= clip.y1)
        return;
    if (IOSurfaceLock(src, kIOSurfaceLockReadOnly, NULL) != KERN_SUCCESS)
        return;

    const uint8_t *src_base = (const uint8_t *)IOSurfaceGetBaseAddress(src);
    size_t sw = IOSurfaceGetWidth(src);
    size_t sh = IOSurfaceGetHeight(src);
    size_t sbpr = IOSurfaceGetBytesPerRow(src);
    if (src_base == NULL || sw == 0 || sh == 0 || sbpr < sw * 4) {
        IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
        return;
    }

    size_t src_y0 = 0;
    if (crop_top_px > 0) {
        src_y0 = (size_t)(((int64_t)crop_top_px * (int64_t)sh + rh / 2) / rh);
        if (src_y0 >= sh)
            src_y0 = sh - 1;
    }
    size_t src_y_bot = 0;
    if (crop_bottom_px > 0) {
        src_y_bot = (size_t)(((int64_t)crop_bottom_px * (int64_t)sh + rh / 2) / rh);
        if (src_y0 + src_y_bot >= sh)
            src_y_bot = (sh > src_y0 + 1) ? (sh - src_y0 - 1) : 0;
    }

    float hw = (float)rw * 0.5f;
    float hh = (float)rh * 0.5f;
    float cx = (float)rx0 + hw;
    float cy = (float)ry0 + hh;
    float cr = sl_clampf(corner_radius, 0.0f, hw < hh ? hw : hh);
    int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;

    float op = sl_clampf(opacity, 0.0f, 1.0f);
    uint32_t op88 = (op >= 1.0f) ? 256u : (uint32_t)lroundf(op * 256.0f);
    size_t eff_sh = (sh > src_y0 + src_y_bot) ? (sh - src_y0 - src_y_bot) : 1;
    int is_1to1_x = (rw == (int32_t)sw);
    int is_1to1_y = (rh == (int32_t)eff_sh);

    for (int32_t y = clip.y0; y < clip.y1; y++) {
        size_t sy;
        if (is_1to1_y) {
            sy = (size_t)(y - ry0) + src_y0;
        } else {
            sy = src_y0 + (size_t)(((int64_t)(y - ry0) * (int64_t)eff_sh) / rh);
        }
        if (sy >= sh)
            sy = sh - 1;
        const uint32_t *srow = (const uint32_t *)(src_base + sy * sbpr);
        uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * dst_stride);

        int in_top_band = clip_top_corners && cr_band > 0 && (y - ry0) < cr_band;
        int in_bot_band = clip_bottom_corners && cr_band > 0 && (ry0 + rh - 1 - y) < cr_band;
        int in_y_corner = in_top_band || in_bot_band;

        if (!in_y_corner && op88 >= 256u && is_1to1_x) {
            const uint32_t *srow_x = srow + (clip.x0 - rx0);
            uint32_t *drow_x = drow + clip.x0;
            int32_t n = clip.x1 - clip.x0;
            for (int32_t i = 0; i < n; i++)
                drow_x[i] = sl_composite_premul_bgra(drow_x[i], srow_x[i], op88);
            continue;
        }

        uint64_t sx_step = ((uint64_t)sw << 16) / (uint64_t)rw;
        uint64_t sx_acc = (uint64_t)(clip.x0 - rx0) * sx_step;
        for (int32_t x = clip.x0; x < clip.x1; x++, sx_acc += sx_step) {
            uint32_t mask88 = op88;
            if (in_y_corner && ((x - rx0) < cr_band || (rx0 + rw - 1 - x) < cr_band)) {
                float d = rounded_rect_sdf((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, cr);
                float cov = sl_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f)
                    continue;
                mask88 = (uint32_t)lroundf(cov * (float)op88);
                if (mask88 == 0u)
                    continue;
            }

            size_t sx = is_1to1_x ? (size_t)(x - rx0) : (size_t)(sx_acc >> 16);
            if (sx >= sw)
                sx = sw - 1;
            uint32_t spx = srow[sx];
            if ((spx >> 24) == 0u)
                continue;
            drow[x] = sl_composite_premul_bgra(drow[x], spx, mask88);
        }
    }

    IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
}

void sl_blit_iosurface_rounded_bgra(uint8_t *dst_base, uint32_t dst_stride, sl_clip_rect_t clip,
                                    int32_t rx0, int32_t ry0, int32_t rw, int32_t rh,
                                    IOSurfaceRef src, float opacity, float corner_radius,
                                    int clip_top_corners, int clip_bottom_corners) {
    sl_blit_iosurface_rounded_cropped_bgra(dst_base, dst_stride, clip, rx0, ry0, rw, rh, src,
                                           opacity, corner_radius, clip_top_corners,
                                           clip_bottom_corners, 0, 0);
}

/* -------------------------------------------------------------------------
 * Crisp 1px Specular Inner Rim & Subtle Outer Hairline
 * ------------------------------------------------------------------------- */

void sl_draw_specular_rim_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                               sl_clip_rect_t dirty, int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                               float corner_radius, int dark_mode, int focused, float window_alpha,
                               float scale) {
    if (base == NULL || ww <= 2 || wh <= 2 || window_alpha <= 0.01f)
        return;
    if (scale < 1.0f)
        scale = 1.0f;

    /* Physical hairline width: 1px at 1x, 1.5px crisp Retina hairline at 2x */
    float rim_w = (scale >= 1.5f) ? 1.5f : 1.0f;
    int32_t rpad = (int32_t)ceilf(rim_w) + 2;

    sl_clip_rect_t screen = {0, 0, (int32_t)fb_w, (int32_t)fb_h};
    sl_clip_rect_t rbox = {wx - rpad, wy - rpad, wx + ww + rpad, wy + wh + rpad};
    sl_clip_rect_t vis = sl_clip_intersect(sl_clip_intersect(dirty, rbox), screen);
    if (vis.x0 >= vis.x1 || vis.y0 >= vis.y1)
        return;

    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float cx = (float)wx + hw;
    float cy = (float)wy + hh;
    float cr = sl_clampf(corner_radius, 0.0f, hw < hh ? hw : hh);
    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);

    /* Rim alphas calibrated to EdenOS Harmony hairline spec (0.5pt/1px):
     * Warm subtle outer hairline + specular inner top rim from theme data. */
    float hc_boost = sl_backdrop_get_theme_data()->rim_contrast_boost;
    float inner_top_a =
        sl_clampf((dark_mode ? (focused ? 0.34f : 0.20f) : (focused ? 0.72f : 0.48f)) * hc_boost,
                  0.0f, 0.92f);
    float inner_side_a =
        sl_clampf((dark_mode ? (focused ? 0.18f : 0.11f) : (focused ? 0.42f : 0.28f)) * hc_boost,
                  0.0f, 0.75f);
    float outer_a =
        sl_clampf((dark_mode ? (focused ? 0.46f : 0.30f) : (focused ? 0.18f : 0.12f)) * hc_boost,
                  0.0f, 0.80f);

    int32_t cr_i = (int32_t)ceilf(cr) + rpad + 2;
    int32_t skip_x0_cr = wx + cr_i;
    int32_t skip_x1_cr = wx + ww - cr_i;
    int32_t skip_x0_st = wx + rpad + 1;
    int32_t skip_x1_st = wx + ww - rpad - 1;
    int32_t skip_y0 = wy + rpad + 1;
    int32_t skip_y1 = wy + wh - rpad - 1;
    int32_t straight_y0 = wy + cr_i;
    int32_t straight_y1 = wy + wh - cr_i;

    float top_grad_h = cr > (8.0f * scale) ? (cr + 6.0f * scale) : (14.0f * scale);
    float inv_top_grad_h = 1.0f / top_grad_h;
    float out_center = 0.5f * rim_w;
    float out_half = 0.75f * rim_w;
    float inv_out_half = 1.0f / out_half;
    float in_center = -0.55f * rim_w;
    float in_half = 0.85f * rim_w;
    float inv_in_half = 1.0f / in_half;
    float out_scale = outer_a * win_a * 255.0f;

    for (int32_t py = vis.y0; py < vis.y1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        float fpy = (float)py + 0.5f;
        int32_t sx0 = 0, sx1 = 0;
        if (py >= straight_y0 && py < straight_y1 && skip_x1_st > skip_x0_st + 2) {
            sx0 = skip_x0_st;
            sx1 = skip_x1_st;
        } else if (py >= skip_y0 && py < skip_y1 && skip_x1_cr > skip_x0_cr + 2) {
            sx0 = skip_x0_cr;
            sx1 = skip_x1_cr;
        }

        /* Smoothly weight top sheen vs side/bottom rim. */
        float dy_top = (float)(py - wy);
        float top_w =
            (dy_top <= 0.0f) ? 1.0f : sl_clampf(1.0f - dy_top * inv_top_grad_h, 0.0f, 1.0f);
        float in_scale = (inner_side_a + (inner_top_a - inner_side_a) * top_w) * win_a * 255.0f;

        for (int32_t px = vis.x0; px < vis.x1; px++) {
            if (sx1 > sx0 && px >= sx0 && px < sx1) {
                px = sx1 - 1;
                continue;
            }
            float fpx = (float)px + 0.5f;
            float d = rounded_rect_sdf(fpx, fpy, cx, cy, hw, hh, cr);

            /* Outer hairline */
            float do_dist = fabsf(d - out_center);
            if (do_dist < out_half) {
                uint32_t oa = (uint32_t)((1.0f - do_dist * inv_out_half) * out_scale + 0.5f);
                if (oa > 0)
                    drow[px] = blend_straight_over_bgra(drow[px], 0, 0, 0, oa);
            }

            /* Inner 1px specular rim */
            float di_dist = fabsf(d - in_center);
            if (di_dist < in_half) {
                uint32_t ia = (uint32_t)((1.0f - di_dist * inv_in_half) * in_scale + 0.5f);
                if (ia > 0)
                    drow[px] = blend_straight_over_bgra(drow[px], 255, 255, 255, ia);
            }
        }
    }
}
