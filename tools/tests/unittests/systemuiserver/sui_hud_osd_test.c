/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host ASan/UBSan unit test for SUIHudOSD (Harmony brightness & volume OSD).
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Popups/SUIHudOSD.h"
#include <CoreGraphics/CoreGraphics.h>

/* Test-only linker hook (sui_render_harness uses real CoreUISymbols.m). */
CGImageRef CUICopyTintedSystemSymbolImage(CFStringRef symbolName, double pointSize, double scale,
                                          double r, double g, double b, double a) {
    (void)symbolName;
    (void)pointSize;
    (void)scale;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    return NULL;
}

static int g_checks = 0;
static int g_fails = 0;

static void check(bool ok, const char *name) {
    g_checks++;
    if (!ok) {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    } else {
        printf("CHECK %s: PASS\n", name);
    }
}

static bool rect_has_nonzero_alpha(const uint8_t *buf, int32_t w, int32_t h, size_t bpr,
                                   HSUIRectPt r) {
    int x0 = (int)floor(r.x);
    int y0 = (int)floor(r.y);
    int x1 = (int)ceil(r.x + r.width);
    int y1 = (int)ceil(r.y + r.height);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > w)
        x1 = w;
    if (y1 > h)
        y1 = h;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            if (buf[(size_t)y * bpr + (size_t)x * 4u + 3u] > 0u)
                return true;
        }
    }
    return false;
}

static void test_render_variant(const char *tag, CUIHarmonyThemeFamily family, bool dark,
                                bool blur) {
    HSUITheme theme;
    memset(&theme, 0, sizeof(theme));
    bool loaded = HSUIThemeLoadFor(family,
                                   dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight,
                                   CUIHarmonyAccentTeal, blur, false, &theme);
    check(loaded && theme.valid, tag);
    if (!loaded || !theme.valid)
        return;

    SUIHudLayout layout;
    SUIHudComputeLayout(&theme, &layout);
    int32_t wPx = (int32_t)llround(layout.widthPt * 2.0);
    int32_t hPx = (int32_t)llround(layout.heightPt * 2.0);
    size_t bpr = (size_t)wPx * 4u;
    uint8_t *pixels = (uint8_t *)calloc((size_t)hPx, bpr);
    check(pixels != NULL, "osd_render_alloc");
    if (!pixels)
        return;

    HSUICanvas canvas;
    check(HSUICanvasInit(&canvas, pixels, wPx, hPx, bpr, 2.0), "osd_canvas_init");

    SUIHudState st;
    SUIHudStateInit(&st, 0);
    SUIHudStateShow(&st, SUI_HUD_VOLUME, 0.5f, false, 1000ULL);
    SUIHudDrawContent(&canvas, &theme, &st, &layout);

    /* Corners outside rounded rect must remain transparent; center + segments must draw. */
    check(pixels[3] == 0u, "osd_rounded_corner_transparent");
    HSUIRectPt segFirstPx = HSUIRectMake(layout.segmentRectsPt[0].x * 2.0,
                                         layout.segmentRectsPt[0].y * 2.0,
                                         layout.segmentRectsPt[0].width * 2.0,
                                         layout.segmentRectsPt[0].height * 2.0);
    HSUIRectPt segLastPx = HSUIRectMake(layout.segmentRectsPt[15].x * 2.0,
                                        layout.segmentRectsPt[15].y * 2.0,
                                        layout.segmentRectsPt[15].width * 2.0,
                                        layout.segmentRectsPt[15].height * 2.0);
    check(rect_has_nonzero_alpha(pixels, wPx, hPx, bpr, segFirstPx), "osd_first_segment_drawn");
    check(rect_has_nonzero_alpha(pixels, wPx, hPx, bpr, segLastPx), "osd_last_segment_drawn");

    /* Verify filled (idx 0) and unfilled (idx 15) segments render distinctly. */
    int fx = (int)llround((layout.segmentRectsPt[0].x + layout.segmentRectsPt[0].width * 0.5) * 2.0);
    int fy = (int)llround((layout.segmentRectsPt[0].y + layout.segmentRectsPt[0].height * 0.5) * 2.0);
    int ux = (int)llround((layout.segmentRectsPt[15].x + layout.segmentRectsPt[15].width * 0.5) * 2.0);
    int uy = (int)llround((layout.segmentRectsPt[15].y + layout.segmentRectsPt[15].height * 0.5) * 2.0);
    bool diff = memcmp(pixels + (size_t)fy * bpr + (size_t)fx * 4u,
                       pixels + (size_t)uy * bpr + (size_t)ux * 4u, 4u) != 0;
    check(diff, "osd_filled_vs_unfilled_distinct");

    free(pixels);
}

int main(void) {
    /* 1. Segment quantization */
    check(SUIHudComputeFilledSegments(0.0f, false) == 0, "seg_zero");
    check(SUIHudComputeFilledSegments(0.5f, false) == 8, "seg_half");
    check(SUIHudComputeFilledSegments(1.0f, false) == 16, "seg_full");
    check(SUIHudComputeFilledSegments(1.5f, false) == 16, "seg_clamp_high");
    check(SUIHudComputeFilledSegments(-0.5f, false) == 0, "seg_clamp_low");
    check(SUIHudComputeFilledSegments(0.8f, true) == 0, "seg_muted_zero");

    /* 2. Real Phosphor symbol selection */
    check(strcmp(SUIHudSymbolForKind(SUI_HUD_DISPLAY_BRIGHTNESS, 0.2f, false), "sun.min.fill") == 0,
          "sym_bright_dim");
    check(strcmp(SUIHudSymbolForKind(SUI_HUD_DISPLAY_BRIGHTNESS, 0.8f, false), "sun.max.fill") == 0,
          "sym_bright_high");
    check(strcmp(SUIHudSymbolForKind(SUI_HUD_KEYBOARD_BRIGHTNESS, 0.5f, false), "keyboard") == 0,
          "sym_kbd");
    check(strcmp(SUIHudSymbolForKind(SUI_HUD_MUTE, 0.5f, false), "speaker.slash.fill") == 0,
          "sym_mute");
    check(strcmp(SUIHudSymbolForKind(SUI_HUD_VOLUME, 0.9f, false), "speaker.wave.3.fill") == 0,
          "sym_vol_high");
    check(strcmp(SUIHudSymbolForKind(SUI_HUD_VOLUME, 0.5f, false), "speaker.wave.2.fill") == 0,
          "sym_vol_mid");
    check(strcmp(SUIHudSymbolForKind(SUI_HUD_VOLUME, 0.1f, false), "speaker.wave.1.fill") == 0,
          "sym_vol_low");
    check(strcmp(SUIHudSymbolForKind(SUI_HUD_VOLUME, 0.0f, false), "speaker.fill") == 0,
          "sym_vol_zero");

    /* 3. Lower-third placement & screen bounds clamping */
    double x = 0.0, y = 0.0;
    SUIHudComputeRectPt(1440, 900, SUI_HUD_WIDTH_PT, SUI_HUD_HEIGHT_PT, &x, &y);
    check(fabs(x - (1440.0 - SUI_HUD_WIDTH_PT) * 0.5) < 1.0, "rect_centered_x");
    check(y > 500.0 && y < 880.0, "rect_lower_third_y");
    SUIHudComputeRectPt(160, 120, SUI_HUD_WIDTH_PT, SUI_HUD_HEIGHT_PT, &x, &y);
    check(x >= 16.0 && y >= 46.0, "rect_clamps_small_display");

    /* 4. Auto-dismiss timeout state machine */
    SUIHudState st;
    SUIHudStateInit(&st, 1500000000ULL);
    check(!st.visible && st.showCount == 0, "state_init_hidden");
    SUIHudStateShow(&st, SUI_HUD_DISPLAY_BRIGHTNESS, 0.25f, false, 1000000000ULL);
    check(st.visible && st.filledSegments == 4 && st.showCount == 1, "state_show_bright");
    check(!SUIHudStateTick(&st, 2000000000ULL) && st.visible, "state_stays_visible_before_timeout");
    /* Rapid press resets deadline */
    SUIHudStateShow(&st, SUI_HUD_DISPLAY_BRIGHTNESS, 0.75f, false, 2200000000ULL);
    check(st.visible && st.filledSegments == 12 && st.showCount == 2, "state_reset_deadline");
    check(!SUIHudStateTick(&st, 3000000000ULL) && st.visible, "state_survives_old_deadline");
    check(SUIHudStateTick(&st, 3700000000ULL) && !st.visible && st.dismissCount == 1,
          "state_dismisses_at_new_deadline");
    check(!SUIHudStateTick(&st, 4000000000ULL) && st.dismissCount == 1, "state_double_tick_noop");

    /* 4b. Clamped 0% / 100% bounds re-show OSD and extend deadline */
    SUIHudStateShow(&st, SUI_HUD_DISPLAY_BRIGHTNESS, 0.0f, false, 5000000000ULL);
    check(st.visible && st.filledSegments == 0 && st.showCount == 3, "state_clamped_zero_show");
    SUIHudStateShow(&st, SUI_HUD_DISPLAY_BRIGHTNESS, 0.0f, false, 6000000000ULL);
    check(st.visible && st.filledSegments == 0 && st.showCount == 4 &&
              st.dismissAtNs == 7500000000ULL,
          "state_clamped_zero_reshow");
    SUIHudStateShow(&st, SUI_HUD_DISPLAY_BRIGHTNESS, 1.0f, false, 7000000000ULL);
    check(st.visible && st.filledSegments == 16 && st.showCount == 5, "state_clamped_full_show");
    SUIHudStateShow(&st, SUI_HUD_DISPLAY_BRIGHTNESS, 1.0f, false, 8000000000ULL);
    check(st.visible && st.filledSegments == 16 && st.showCount == 6 &&
              st.dismissAtNs == 9500000000ULL,
          "state_clamped_full_reshow");

    /* 5. Theme rendering: Modern (translucent) & Classic (solid beveled) */
    test_render_variant("theme_modern_light_loads", CUIHarmonyThemeFamilyModern, false, true);
    test_render_variant("theme_modern_dark_loads", CUIHarmonyThemeFamilyModern, true, true);
    test_render_variant("theme_classic_light_loads", CUIHarmonyThemeFamilyClassic, false, false);
    test_render_variant("theme_classic_dark_loads", CUIHarmonyThemeFamilyClassic, true, false);

    printf("SUMMARY checks=%d fails=%d\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
