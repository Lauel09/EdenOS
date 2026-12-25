/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#import <Foundation/Foundation.h>
#include <HarmonyShellUI/HarmonyShellUI.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "DockSurfaceDraw.h"

/* Base class stub so real PrivateFrameworks/CoreUI/CoreUISymbols.m links on host. */
@interface CUICatalog : NSObject
@end
@implementation CUICatalog
@end

static int g_fails = 0;

#define CHECK(cond, fmt, ...)                                                                      \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL [%s:%d]: " fmt "\n", __FILE__, __LINE__, ##__VA_ARGS__);         \
            g_fails++;                                                                             \
        }                                                                                          \
    } while (0)

typedef struct img_buf {
    uint8_t *px;
    int w;
    int h;
    size_t bpr;
    double scale;
    HSUICanvas canvas;
} img_buf_t;

static img_buf_t img_alloc(double w_pt, double h_pt, double scale) {
    img_buf_t b;
    memset(&b, 0, sizeof(b));
    b.scale = hm_clamp_scale(scale);
    b.w = hm_pt_to_px(w_pt, b.scale);
    b.h = hm_pt_to_px(h_pt, b.scale);
    if (b.w < 1)
        b.w = 1;
    if (b.h < 1)
        b.h = 1;
    b.bpr = (size_t)b.w * 4u;
    b.px = (uint8_t *)calloc((size_t)b.h, b.bpr);
    if (b.px)
        (void)HSUICanvasInit(&b.canvas, b.px, b.w, b.h, b.bpr, b.scale);
    return b;
}

static void img_free(img_buf_t *b) {
    free(b->px);
    memset(b, 0, sizeof(*b));
}

static uint8_t px_alpha(const img_buf_t *b, int x, int y) {
    if (!b || !b->px || x < 0 || y < 0 || x >= b->w || y >= b->h)
        return 0;
    return b->px[(size_t)y * b->bpr + (size_t)x * 4u + 3u];
}

static void check_premul_and_corners(const img_buf_t *b, const char *label, bool expect_round) {
    CHECK(b->px != NULL && b->w > 4 && b->h > 4, "%s: valid surface", label);
    if (!b->px)
        return;

    int bad_premul = 0;
    int non_empty = 0;
    for (int y = 0; y < b->h; y++) {
        const uint8_t *row = b->px + (size_t)y * b->bpr;
        for (int x = 0; x < b->w; x++) {
            uint8_t bl = row[x * 4 + 0];
            uint8_t gr = row[x * 4 + 1];
            uint8_t rd = row[x * 4 + 2];
            uint8_t al = row[x * 4 + 3];
            if (bl > al || gr > al || rd > al)
                bad_premul++;
            if (al > 0)
                non_empty++;
        }
    }
    CHECK(bad_premul == 0, "%s: premultiplied BGRA invariant violated (%d px)", label, bad_premul);
    CHECK(non_empty > (b->w * b->h) / 4, "%s: surface should have visible content (%d/%d px)",
          label, non_empty, b->w * b->h);

    if (expect_round) {
        CHECK(px_alpha(b, 0, 0) == 0, "%s: top-left corner must be transparent (a=%u)", label,
              px_alpha(b, 0, 0));
        CHECK(px_alpha(b, b->w - 1, 0) == 0, "%s: top-right corner must be transparent (a=%u)",
              label, px_alpha(b, b->w - 1, 0));
        CHECK(px_alpha(b, 0, b->h - 1) == 0, "%s: bottom-left corner must be transparent (a=%u)",
              label, px_alpha(b, 0, b->h - 1));
        CHECK(px_alpha(b, b->w - 1, b->h - 1) == 0,
              "%s: bottom-right corner must be transparent (a=%u)", label,
              px_alpha(b, b->w - 1, b->h - 1));
    }
}

/* Build a 64x64 premultiplied BGRA test icon with a 10px transparent margin
 * around a teal rounded disc so any unwanted grey tile box behind it is caught. */
static void make_transparent_margin_icon(uint32_t *out, int dim) {
    memset(out, 0, (size_t)dim * (size_t)dim * sizeof(uint32_t));
    double cx = (double)dim * 0.5;
    double cy = (double)dim * 0.5;
    double rad = (double)dim * 0.30;
    for (int y = 0; y < dim; y++) {
        for (int x = 0; x < dim; x++) {
            double dx = (double)x + 0.5 - cx;
            double dy = (double)y + 0.5 - cy;
            double d = sqrt(dx * dx + dy * dy);
            if (d <= rad) {
                uint8_t a = 255;
                uint8_t r = 34;
                uint8_t g = 166;
                uint8_t b = 184;
                out[y * dim + x] =
                    ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
            }
        }
    }
}

static void composite_over(img_buf_t *dst, const img_buf_t *src, int ox, int oy) {
    for (int y = 0; y < src->h; y++) {
        int dy = oy + y;
        if (dy < 0 || dy >= dst->h)
            continue;
        for (int x = 0; x < src->w; x++) {
            int dx = ox + x;
            if (dx < 0 || dx >= dst->w)
                continue;
            const uint8_t *sp = src->px + (size_t)y * src->bpr + (size_t)x * 4u;
            uint8_t *dp = dst->px + (size_t)dy * dst->bpr + (size_t)dx * 4u;
            uint32_t sa = sp[3];
            if (sa == 0)
                continue;
            uint32_t inv = 255u - sa;
            dp[0] = (uint8_t)(sp[0] + (dp[0] * inv + 127u) / 255u);
            dp[1] = (uint8_t)(sp[1] + (dp[1] * inv + 127u) / 255u);
            dp[2] = (uint8_t)(sp[2] + (dp[2] * inv + 127u) / 255u);
            dp[3] = (uint8_t)(sa + (dp[3] * inv + 127u) / 255u);
        }
    }
}

static void fill_wallpaper(img_buf_t *sheet, bool dark) {
    for (int y = 0; y < sheet->h; y++) {
        double t = (sheet->h > 1) ? ((double)y / (double)(sheet->h - 1)) : 0.0;
        uint8_t r = dark ? (uint8_t)(22 + t * 18) : (uint8_t)(164 + t * 44);
        uint8_t g = dark ? (uint8_t)(30 + t * 24) : (uint8_t)(194 + t * 34);
        uint8_t b = dark ? (uint8_t)(48 + t * 32) : (uint8_t)(224 + t * 22);
        uint8_t *row = sheet->px + (size_t)y * sheet->bpr;
        for (int x = 0; x < sheet->w; x++) {
            row[x * 4 + 0] = b;
            row[x * 4 + 1] = g;
            row[x * 4 + 2] = r;
            row[x * 4 + 3] = 255;
        }
    }
}

static bool write_ppm(const char *path, const img_buf_t *img) {
    FILE *fp = fopen(path, "wb");
    if (!fp)
        return false;
    fprintf(fp, "P6\n%d %d\n255\n", img->w, img->h);
    for (int y = 0; y < img->h; y++) {
        const uint8_t *row = img->px + (size_t)y * img->bpr;
        for (int x = 0; x < img->w; x++) {
            uint8_t rgb[3] = {row[x * 4 + 2], row[x * 4 + 1], row[x * 4 + 0]};
            if (fwrite(rgb, 1, 3, fp) != 3) {
                fclose(fp);
                return false;
            }
        }
    }
    fclose(fp);
    return true;
}

static void run_config(double scale, bool dark, CUIHarmonyThemeFamily family, const char *out_dir) {
    char tag[64];
    snprintf(tag, sizeof(tag), "%s_%s_%.1fx", dark ? "dark" : "light",
             (family == CUIHarmonyThemeFamilyClassic) ? "classic" : "modern", scale);

    CUIHarmonyAppearance app = dark ? CUIHarmonyAppearanceDark : CUIHarmonyAppearanceLight;
    HSUITheme theme;
    memset(&theme, 0, sizeof(theme));
    bool loaded = HSUIThemeLoadFor(family, app, CUIHarmonyAccentTeal, false, false, &theme);
    if (!loaded || !theme.valid) {
        dock_surface_fallback_theme(&theme, dark ? 1 : 0, (uint32_t)family, 0);
    }
    CHECK(theme.valid, "%s: valid theme", tag);

    /* 1. Dock pill surface */
    double pill_w_pt = 360.0;
    double pill_h_pt = (family == CUIHarmonyThemeFamilyClassic) ? 56.0 : 62.0;
    img_buf_t pill = img_alloc(pill_w_pt, pill_h_pt, scale);
    dock_surface_draw_pill(&pill.canvas, &theme);
    check_premul_and_corners(&pill, tag, true);

    /* 2. Icon overlay surface (checks transparent margin / no grey tile box) */
    img_buf_t icons = img_alloc(pill_w_pt, pill_h_pt + 24.0, scale);
    uint32_t test_icon[64 * 64];
    make_transparent_margin_icon(test_icon, 64);

    HSUIRectPt icon0 = HSUIRectMake(18.0, 28.0, 44.0, 44.0);
    dock_surface_draw_icon_pixels(&icons.canvas, icon0, test_icon, 64, 64, false,
                                  family == CUIHarmonyThemeFamilyClassic);
    /* Top-left corner of icon0 is inside the transparent margin: MUST stay alpha == 0 */
    int m_x = hm_pt_to_px(icon0.x + 1.0, scale);
    int m_y = hm_pt_to_px(icon0.y + 1.0, scale);
    CHECK(px_alpha(&icons, m_x, m_y) == 0,
          "%s: icon transparent margin must have no grey box (a=%u at %d,%d)", tag,
          px_alpha(&icons, m_x, m_y), m_x, m_y);
    /* Center of icon0 MUST be opaque */
    int c_x = hm_pt_to_px(icon0.x + 22.0, scale);
    int c_y = hm_pt_to_px(icon0.y + 22.0, scale);
    CHECK(px_alpha(&icons, c_x, c_y) > 200, "%s: icon center must be visible (a=%u)", tag,
          px_alpha(&icons, c_x, c_y));

    /* Additional squircle icons, separator, running dots, and badge */
    static const dock_squircle_style_t styles[4] = {
        {52, 134, 246, 30, 86, 206, 255, 255, 255, "globe", 0},
        {42, 46, 54, 22, 24, 30, 232, 240, 248, "terminal", 0},
        {142, 148, 160, 102, 108, 120, 255, 255, 255, "gear", 0},
        {78, 168, 250, 40, 118, 222, 255, 255, 255, "folder", 0},
    };
    dock_surface_draw_running_dot(&icons.canvas, &theme, icon0.x + 22.0, pill_h_pt + 24.0 - 4.0);
    double cursor_x = 76.0;
    double hovered_cx_pt = 158.0;
    for (int i = 0; i < 4; i++) {
        if (i == 3) {
            dock_surface_draw_separator(&icons.canvas, &theme, cursor_x + 3.0, 32.0, 36.0);
            cursor_x += 14.0;
        }
        double sz = (i == 1) ? 56.0 : 44.0;
        double iy = (i == 1) ? 16.0 : 28.0;
        HSUIRectPt ir = HSUIRectMake(cursor_x, iy, sz, sz);
        dock_surface_draw_squircle_icon(&icons.canvas, &theme, ir, i == 2, &styles[i]);
        if (i == 1) {
            hovered_cx_pt = ir.x + ir.width * 0.5;
            dock_surface_draw_running_dot(&icons.canvas, &theme, hovered_cx_pt,
                                          pill_h_pt + 24.0 - 4.0);
            dock_surface_draw_badge(&icons.canvas, &theme, "3", ir.x + ir.width, ir.y);
        }
        cursor_x += sz + 10.0;
    }
    check_premul_and_corners(&icons, tag, false);

    /* 3. Tooltip surface */
    const char *tip_str = "System Settings";
    double tip_w_pt = dock_surface_measure_tooltip_pt(tip_str, &theme, scale);
    double tip_h_pt = 28.0;
    CHECK(tip_w_pt >= 56.0 && tip_w_pt <= 280.0, "%s: tooltip width %.1fpt in bounds", tag,
          tip_w_pt);
    img_buf_t tip = img_alloc(tip_w_pt, tip_h_pt, scale);
    CHECK(dock_surface_draw_tooltip(&tip.canvas, &theme, tip_str),
          "%s: tooltip '%s' must fit without truncation (w=%.1fpt)", tag, tip_str, tip_w_pt);
    check_premul_and_corners(&tip, tag, true);

    /* 4. Context menu surface + HSUIControlsHitTest */
    HSUIPopoverItem items[4];
    memset(items, 0, sizeof(items));
    items[0].kind = HSUIControlKindMenuRow;
    items[0].itemId = 1;
    items[0].label = "Open";
    items[0].enabled = true;
    items[1].kind = HSUIControlKindSeparator;
    items[1].itemId = 2;
    items[1].enabled = false;
    items[2].kind = HSUIControlKindMenuRow;
    items[2].itemId = 3;
    items[2].label = "Keep in Dock";
    items[2].enabled = true;
    items[3].kind = HSUIControlKindMenuRow;
    items[3].itemId = 4;
    items[3].label = "Quit";
    items[3].enabled = true;

    HSUILayoutResult layout;
    memset(&layout, 0, sizeof(layout));
    CHECK(HSUIPopoverLayoutCompute(&theme, HM_SHELL_SURFACE_MENU, 224.0, items, 4, &layout),
          "%s: popover layout compute", tag);
    HSUIControlsState st;
    HSUIControlsStateInit(&st);
    st.hoveredIndex = 0;

    img_buf_t menu = img_alloc(layout.widthPt, layout.totalHeightPt, scale);
    CHECK(dock_surface_draw_ctx_menu(&menu.canvas, &theme, items, &layout, &st),
          "%s: draw ctx menu", tag);
    check_premul_and_corners(&menu, tag, true);

    for (int i = 0; i < 4; i++) {
        HSUIPointPt mid = {layout.items[i].framePt.x + layout.items[i].framePt.width * 0.5,
                           layout.items[i].framePt.y + layout.items[i].framePt.height * 0.5};
        int hit = HSUIControlsHitTest(&layout, mid);
        if (i == 1) {
            CHECK(hit == -1, "%s: separator must not hit (got %d)", tag, hit);
        } else {
            CHECK(hit == i, "%s: menu item %d hit mismatch (got %d)", tag, i, hit);
        }
    }

    /* 5. Stack popover surface */
    double stack_w_pt = 280.0;
    double stack_h_pt = 148.0;
    img_buf_t stack = img_alloc(stack_w_pt, stack_h_pt, scale);
    dock_surface_draw_stack_chrome(&stack.canvas, &theme, "Applications", 3, 14.0, 10.0, 34.0,
                                   84.0);
    const char *stack_names[3] = {"Alacritty", "Settings", "Terminal"};
    for (int i = 0; i < 3; i++) {
        HSUIRectPt cell = HSUIRectMake(14.0 + (double)i * 84.0, 44.0, 80.0, 84.0);
        dock_surface_draw_stack_cell_bg(&stack.canvas, &theme, cell, i == 1);
        HSUIRectPt icon_r = HSUIRectMake(cell.x + 18.0, cell.y + 6.0, 44.0, 44.0);
        dock_surface_draw_squircle_icon(&stack.canvas, &theme, icon_r, false, &styles[i]);
        HSUIRectPt lbl_r = HSUIRectMake(cell.x + 2.0, cell.y + 56.0, cell.width - 4.0, 20.0);
        dock_surface_draw_stack_cell_label(&stack.canvas, &theme, lbl_r, stack_names[i], i == 1);
    }
    check_premul_and_corners(&stack, tag, true);

    /* Optional visual inspection sheet */
    if (out_dir && out_dir[0] != '\0') {
        img_buf_t sheet = img_alloc(560.0, 310.0, scale);
        fill_wallpaper(&sheet, dark);

        /* Top-left: context menu; Top-right: stack popover */
        composite_over(&sheet, &menu, hm_pt_to_px(20.0, scale), hm_pt_to_px(16.0, scale));
        composite_over(&sheet, &stack, hm_pt_to_px(264.0, scale), hm_pt_to_px(16.0, scale));

        /* Bottom-center: tooltip above pill + icons */
        int pill_ox = (sheet.w - pill.w) / 2;
        int pill_oy = sheet.h - pill.h - hm_pt_to_px(12.0, scale);
        int icon_oy = pill_oy - hm_pt_to_px(24.0, scale);
        int tip_ox = pill_ox + hm_pt_to_px(hovered_cx_pt, scale) - tip.w / 2;
        int tip_oy = icon_oy - tip.h - hm_pt_to_px(4.0, scale);
        composite_over(&sheet, &pill, pill_ox, pill_oy);
        composite_over(&sheet, &icons, pill_ox, icon_oy);
        composite_over(&sheet, &tip, tip_ox, tip_oy);

        char path[512];
        snprintf(path, sizeof(path), "%s/dock_%s.ppm", out_dir, tag);
        CHECK(write_ppm(path, &sheet), "%s: write %s", tag, path);
        img_free(&sheet);
    }

    img_free(&pill);
    img_free(&icons);
    img_free(&tip);
    img_free(&menu);
    img_free(&stack);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        const char *out_dir = getenv("DOCK_RENDER_OUT_DIR");
        for (int i = 1; i < argc; i++) {
            if (strcmp(argv[i], "--out-dir") == 0 && i + 1 < argc) {
                out_dir = argv[++i];
            }
        }

        static const double scales[3] = {1.0, 1.5, 2.0};
        static const bool darks[2] = {false, true};
        static const CUIHarmonyThemeFamily families[2] = {
            CUIHarmonyThemeFamilyModern,
            CUIHarmonyThemeFamilyClassic,
        };

        int total = 0;
        for (int s = 0; s < 3; s++) {
            for (int d = 0; d < 2; d++) {
                for (int f = 0; f < 2; f++) {
                    run_config(scales[s], darks[d], families[f], out_dir);
                    total++;
                }
            }
        }

        if (g_fails == 0) {
            printf("PASS: dock_render_surface_test (%d configs: 1x/1.5x/2x x light/dark x "
                   "modern/classic)\n",
                   total);
            return 0;
        }
        fprintf(stderr, "FAIL: dock_render_surface_test (%d failures across %d configs)\n", g_fails,
                total);
        return 1;
    }
}
