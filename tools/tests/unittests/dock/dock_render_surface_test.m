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

#include "DockLayoutMath.h"
#include "DockSurfaceDraw.h"
#include "DockStyle.h"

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
 * around an anti-aliased teal medallion so any unwanted grey tile box behind
 * it is caught while the fixture renders cleanly at 1x/1.5x/2x. */
static void make_transparent_margin_icon(uint32_t *out, int dim) {
    memset(out, 0, (size_t)dim * (size_t)dim * sizeof(uint32_t));
    double cx = (double)dim * 0.5;
    double cy = (double)dim * 0.5;
    double rad = (double)dim * 0.32;
    for (int y = 0; y < dim; y++) {
        double ty = ((double)y + 0.5 - (cy - rad)) / (rad * 2.0);
        if (ty < 0.0)
            ty = 0.0;
        if (ty > 1.0)
            ty = 1.0;
        double r0 = 56.0 + (18.0 - 56.0) * ty;
        double g0 = 194.0 + (132.0 - 194.0) * ty;
        double b0 = 204.0 + (146.0 - 204.0) * ty;
        for (int x = 0; x < dim; x++) {
            double dx = (double)x + 0.5 - cx;
            double dy = (double)y + 0.5 - cy;
            double d = sqrt(dx * dx + dy * dy);
            double cov = (rad + 0.75 - d) / 1.5;
            if (cov <= 0.0)
                continue;
            if (cov > 1.0)
                cov = 1.0;
            uint8_t a = (uint8_t)(cov * 255.0 + 0.5);
            uint8_t r = (uint8_t)((r0 * (double)a + 127.0) / 255.0);
            uint8_t g = (uint8_t)((g0 * (double)a + 127.0) / 255.0);
            uint8_t b = (uint8_t)((b0 * (double)a + 127.0) / 255.0);
            out[y * dim + x] =
                ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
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
        (void)HSUIThemeLoadFallback(&theme, dark, false);
    }
    CHECK(theme.valid, "%s: valid theme", tag);

    /* 1. Dock pill surface (tightly fitted to 6 tiles + separator with symmetric 16pt padding) */
    bool is_classic = (family == CUIHarmonyThemeFamilyClassic);
    double pill_w_pt = is_classic ? 362.0 : 372.0;
    double pill_h_pt = is_classic ? 56.0 : 62.0;
    double overlay_top_pt = 24.0;
    double baseline_y_pt = overlay_top_pt + pill_h_pt - (is_classic ? 9.0 : 11.0);
    double dot_y_pt = overlay_top_pt + pill_h_pt - (is_classic ? 4.5 : 5.5);
    double sep_y_pt = overlay_top_pt + (is_classic ? 9.0 : 10.0);
    double sep_h_pt = pill_h_pt - 24.0;

    img_buf_t pill = img_alloc(pill_w_pt, pill_h_pt, scale);
    dock_surface_draw_pill(&pill.canvas, &theme);
    if (is_classic) {
        /* Classic Mavericks bottom shelf: sloped top corners are transparent,
         * bottom front lip spans full width and touches the screen edge. */
        check_premul_and_corners(&pill, tag, false);
        CHECK(px_alpha(&pill, 0, 0) == 0, "%s: shelf top-left must be transparent (a=%u)", tag,
              px_alpha(&pill, 0, 0));
        CHECK(px_alpha(&pill, pill.w - 1, 0) == 0,
              "%s: shelf top-right must be transparent (a=%u)", tag,
              px_alpha(&pill, pill.w - 1, 0));
        CHECK(px_alpha(&pill, 0, pill.h - 1) > 150,
              "%s: shelf bottom-left front lip must be visible (a=%u)", tag,
              px_alpha(&pill, 0, pill.h - 1));
        CHECK(px_alpha(&pill, pill.w - 1, pill.h - 1) > 150,
              "%s: shelf bottom-right front lip must be visible (a=%u)", tag,
              px_alpha(&pill, pill.w - 1, pill.h - 1));
    } else {
        check_premul_and_corners(&pill, tag, true);
    }

    if (!is_classic) {
        /* Verify the Modern top rim highlight fades smoothly down both left and
         * right edges without an abrupt brightness cliff partway down. */
        double rad_pt = dock_surface_corner_radius_pt(HM_SHELL_SURFACE_DOCK, &theme);
        int inset_px = (int)ceil(1.0 * scale);
        if (inset_px < 1)
            inset_px = 1;
        int y_start = (int)ceil(rad_pt * scale) + 1;
        int y_end = pill.h - (int)ceil(rad_pt * scale) - 2;
        if (y_end > y_start + 2) {
            int cols[2] = {inset_px, pill.w - 1 - inset_px};
            for (int c = 0; c < 2; c++) {
                int x = cols[c];
                double max_step = 0.0;
                double prev_lum = -1.0;
                double top_lum = 0.0;
                double bot_lum = 0.0;
                for (int y = y_start; y <= y_end; y++) {
                    const uint8_t *p = pill.px + (size_t)y * pill.bpr + (size_t)x * 4u;
                    double lum = ((double)p[2] + (double)p[1] + (double)p[0]) / 3.0;
                    if (y == y_start)
                        top_lum = lum;
                    if (y == y_end)
                        bot_lum = lum;
                    if (prev_lum >= 0.0) {
                        double step = fabs(lum - prev_lum);
                        if (step > max_step)
                            max_step = step;
                    }
                    prev_lum = lum;
                }
                CHECK(max_step <= 8.0,
                      "%s: Modern %s rim edge has abrupt cliff (max_step=%.2f top=%.1f bot=%.1f)",
                      tag, c == 0 ? "left" : "right", max_step, top_lum, bot_lum);
                CHECK(top_lum >= bot_lum - 0.5,
                      "%s: Modern %s rim should fade downward (top=%.1f bot=%.1f)", tag,
                      c == 0 ? "left" : "right", top_lum, bot_lum);
            }
        }
    }

    /* 2. Icon overlay surface (checks transparent margin / no grey tile box) */
    img_buf_t icons = img_alloc(pill_w_pt, pill_h_pt + overlay_top_pt, scale);
    uint32_t test_icon[64 * 64];
    make_transparent_margin_icon(test_icon, 64);

    double icon_sz = is_classic ? 42.0 : 44.0;
    double cursor_x = 16.0;
    HSUIRectPt icon0 = HSUIRectMake(cursor_x, baseline_y_pt - icon_sz, icon_sz, icon_sz);
    dock_surface_draw_icon_pixels(&icons.canvas, icon0, test_icon, 64, 64, false,
                                  is_classic ? (1.0 / 6.0) : 0.22);
    /* Top-left corner of icon0 is inside the transparent margin: MUST stay alpha == 0 */
    int m_x = hm_pt_to_px(icon0.x + 1.0, scale);
    int m_y = hm_pt_to_px(icon0.y + 1.0, scale);
    CHECK(px_alpha(&icons, m_x, m_y) == 0,
          "%s: icon transparent margin must have no grey box (a=%u at %d,%d)", tag,
          px_alpha(&icons, m_x, m_y), m_x, m_y);
    /* Center of icon0 MUST be opaque */
    int c_x = hm_pt_to_px(icon0.x + icon_sz * 0.5, scale);
    int c_y = hm_pt_to_px(icon0.y + icon_sz * 0.5, scale);
    CHECK(px_alpha(&icons, c_x, c_y) > 200, "%s: icon center must be visible (a=%u)", tag,
          px_alpha(&icons, c_x, c_y));
    dock_surface_draw_running_dot(&icons.canvas, &theme, icon0.x + icon_sz * 0.5, dot_y_pt);
    cursor_x += icon_sz + 10.0;

    /* Additional squircle icons: Beacon, Alacritty (hovered+badge), Settings (pressed),
     * separator, Minimized window tile, Applications stack. */
    static const dock_squircle_style_t styles[5] = {
        {52, 134, 246, 30, 86, 206, 255, 255, 255, "globe", 0},
        {42, 46, 54, 22, 24, 30, 232, 240, 248, "terminal", 0},
        {142, 148, 160, 102, 108, 120, 255, 255, 255, "gear", 0},
        {126, 136, 154, 64, 72, 86, 246, 250, 255, "app.badge", 1},
        {78, 168, 250, 40, 118, 222, 255, 255, 255, "folder", 0},
    };
    double hovered_cx_pt = 158.0;
    double min_cx_pt = 0.0;
    static const dock_tile_type_t tile_kinds[5] = {
        DOCK_TILE_APP, DOCK_TILE_APP, DOCK_TILE_APP, DOCK_TILE_MINIMIZED, DOCK_TILE_FOLDER,
    };
    for (int i = 0; i < 5; i++) {
        if (i == 3) {
            dock_surface_draw_separator(&icons.canvas, &theme, cursor_x + 2.0, sep_y_pt, sep_h_pt);
            cursor_x += 14.0;
        }
        double sz = (i == 1) ? 56.0 : icon_sz;
        double iy = baseline_y_pt - sz + ((i == 2) ? 2.0 : ((i == 1) ? -2.0 : 0.0));
        HSUIRectPt ir = HSUIRectMake(cursor_x, iy, sz, sz);
        dock_surface_draw_squircle_icon(&icons.canvas, &theme, ir, i == 2, &styles[i]);
        double cx_pt = ir.x + ir.width * 0.5;
        if (i == 1) {
            hovered_cx_pt = cx_pt;
            if (dock_layout_tile_shows_running_dot(tile_kinds[i], 1))
                dock_surface_draw_running_dot(&icons.canvas, &theme, cx_pt, dot_y_pt);
            dock_surface_draw_badge(&icons.canvas, &theme, "3", ir.x + ir.width, ir.y);
        } else if (i == 3) {
            min_cx_pt = cx_pt;
            /* Minimized tile with is_running=1 must NOT render a running dot. */
            if (dock_layout_tile_shows_running_dot(tile_kinds[i], 1))
                dock_surface_draw_running_dot(&icons.canvas, &theme, cx_pt, dot_y_pt);
        }
        cursor_x += sz + 10.0;
    }
    int dot_y_px = hm_pt_to_px(dot_y_pt, scale);
    CHECK(px_alpha(&icons, hm_pt_to_px(hovered_cx_pt, scale), dot_y_px) > 100,
          "%s: running app tile must draw its running dot (a=%u)", tag,
          px_alpha(&icons, hm_pt_to_px(hovered_cx_pt, scale), dot_y_px));
    CHECK(px_alpha(&icons, hm_pt_to_px(min_cx_pt, scale), dot_y_px) == 0,
          "%s: minimized window tile must NOT draw a running dot (a=%u)", tag,
          px_alpha(&icons, hm_pt_to_px(min_cx_pt, scale), dot_y_px));
    check_premul_and_corners(&icons, tag, false);

    /* 3. Tooltip surface (matches hovered Alacritty icon) */
    const char *tip_str = "Alacritty";
    double tip_w_pt = dock_surface_measure_tooltip_pt(tip_str, &theme, scale);
    double tip_h_pt = 28.0;
    CHECK(tip_w_pt >= 56.0 && tip_w_pt <= 280.0, "%s: tooltip width %.1fpt in bounds", tag,
          tip_w_pt);
    img_buf_t tip = img_alloc(tip_w_pt, tip_h_pt, scale);
    CHECK(dock_surface_draw_tooltip(&tip.canvas, &theme, tip_str),
          "%s: tooltip '%s' must fit without truncation (w=%.1fpt)", tag, tip_str, tip_w_pt);
    check_premul_and_corners(&tip, tag, true);

    /* 4. Context menu surface + HSUIControlsHitTest (includes disabled row) */
    HSUIPopoverItem items[5];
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
    items[3].label = "Hide";
    items[3].enabled = false;
    items[4].kind = HSUIControlKindMenuRow;
    items[4].itemId = 5;
    items[4].label = "Quit";
    items[4].enabled = true;

    HSUILayoutResult layout;
    memset(&layout, 0, sizeof(layout));
    CHECK(HSUIPopoverLayoutCompute(&theme, HM_SHELL_SURFACE_MENU, 224.0, items, 5, &layout),
          "%s: popover layout compute", tag);
    HSUIControlsState st;
    HSUIControlsStateInit(&st);
    st.hoveredIndex = 0;

    img_buf_t menu = img_alloc(layout.widthPt, layout.totalHeightPt, scale);
    CHECK(dock_surface_draw_ctx_menu(&menu.canvas, &theme, items, &layout, &st),
          "%s: draw ctx menu", tag);
    check_premul_and_corners(&menu, tag, true);

    for (int i = 0; i < 5; i++) {
        HSUIPointPt mid = {layout.items[i].framePt.x + layout.items[i].framePt.width * 0.5,
                           layout.items[i].framePt.y + layout.items[i].framePt.height * 0.5};
        int hit = HSUIControlsHitTest(&layout, mid);
        if (i == 1) {
            CHECK(hit == -1, "%s: separator must not hit (got %d)", tag, hit);
        } else if (i == 3) {
            HSUIControlsState dis_st;
            HSUIControlsStateInit(&dis_st);
            HSUIControlEvent ev;
            (void)HSUIControlsHandlePointerDown(&layout, items, &dis_st, mid, &ev);
            CHECK(ev.kind == HSUIControlEventNone, "%s: disabled row down must not fire", tag);
            (void)HSUIControlsHandlePointerUp(&layout, items, &dis_st, mid, &ev);
            CHECK(ev.kind == HSUIControlEventNone, "%s: disabled row up must not activate", tag);
        } else {
            CHECK(hit == i, "%s: menu item %d hit mismatch (got %d)", tag, i, hit);
        }
    }

    /* 5. Stack popover surface (balanced 10pt top and bottom grid padding, matching icon/label) */
    double stack_w_pt = 280.0;
    double stack_h_pt = 138.0;
    img_buf_t stack = img_alloc(stack_w_pt, stack_h_pt, scale);
    dock_surface_draw_stack_chrome(&stack.canvas, &theme, "Applications", 3, 14.0, 10.0, 34.0,
                                   84.0);
    const char *stack_names[3] = {"Beacon", "Alacritty", "Settings"};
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

/* Issue #101: Adding/removing transient apps changes Dock pill width rapidly.
 * Verify that across 1x/2x x light/dark x modern/classic, resizing the pill
 * across multiple widths always keeps all 4 corner pixels transparent (alpha=0)
 * and premultiplied BGRA valid. */
static void test_dock_styles_hit_reflection_and_mag(void) {
    HSUITheme mod_t, cls_t;
    (void)HSUIThemeLoadForId("modern", CUIHarmonyAppearanceLight, CUIHarmonyAccentTeal, true, false,
                             &mod_t);
    (void)HSUIThemeLoadForId("classic", CUIHarmonyAppearanceLight, CUIHarmonyAccentTeal, true,
                             false, &cls_t);
    if (!mod_t.valid)
        (void)HSUIThemeLoadFallback(&mod_t, false, false);
    if (!cls_t.valid) {
        (void)HSUIThemeLoadFallback(&cls_t, false, false);
        snprintf(cls_t.styles.dockShape, sizeof(cls_t.styles.dockShape), "shelf");
        snprintf(cls_t.styles.dockReflection, sizeof(cls_t.styles.dockReflection), "shelf");
    }

    const dock_style_ops_t *pill = dock_style_resolve("pill");
    const dock_style_ops_t *shelf = dock_style_resolve("shelf");
    HSUIRectPt b = HSUIRectMake(0.0, 0.0, 400.0, 52.0);

    /* Modern pill hit_shape excludes outer rounded corner and includes center. */
    CHECK(!pill->hit_shape(&mod_t, DOCK_ORIENT_BOTTOM, b, 1.0, 1.0),
          "modern pill: (1,1) outside rounded corner");
    CHECK(pill->hit_shape(&mod_t, DOCK_ORIENT_BOTTOM, b, 200.0, 26.0),
          "modern pill: center inside");

    /* Classic shelf bottom hit_shape excludes sloped top corner, includes center & front lip. */
    CHECK(!shelf->hit_shape(&cls_t, DOCK_ORIENT_BOTTOM, b, 2.0, 2.0),
          "classic shelf: (2,2) outside sloped top-left corner");
    CHECK(shelf->hit_shape(&cls_t, DOCK_ORIENT_BOTTOM, b, 200.0, 26.0),
          "classic shelf: center inside trapezoid");
    CHECK(shelf->hit_shape(&cls_t, DOCK_ORIENT_BOTTOM, b, 2.0, 50.0),
          "classic shelf: front lip corner inside");

    /* Classic left/right flat strip: outer screen edge square, inner corners rounded. */
    HSUIRectPt vb = HSUIRectMake(0.0, 0.0, 62.0, 320.0);
    CHECK(shelf->hit_shape(&cls_t, DOCK_ORIENT_LEFT, vb, 1.0, 1.0),
          "classic left strip: outer screen edge corner inside");
    CHECK(!shelf->hit_shape(&cls_t, DOCK_ORIENT_LEFT, vb, 61.0, 1.0),
          "classic left strip: outside rounded inner top-right corner");
    CHECK(shelf->hit_shape(&cls_t, DOCK_ORIENT_RIGHT, vb, 61.0, 1.0),
          "classic right strip: outer screen edge corner inside");
    CHECK(!shelf->hit_shape(&cls_t, DOCK_ORIENT_RIGHT, vb, 1.0, 1.0),
          "classic right strip: outside rounded inner top-left corner");

    /* Classic shelf reflection produces visible premul pixels below icon, clipped above lip. */
    img_buf_t rcv = img_alloc(100.0, 80.0, 2.0);
    uint32_t icon_px[64 * 64];
    make_transparent_margin_icon(icon_px, 64);
    shelf->draw_reflection(&rcv.canvas, &cls_t, DOCK_ORIENT_BOTTOM,
                           HSUIRectMake(24.0, 6.0, 52.0, 52.0), icon_px, 64, 64);
    int refl_non_empty = 0;
    for (int y = hm_pt_to_px(58.0, 2.0); y < hm_pt_to_px(75.0, 2.0); y++) {
        for (int x = hm_pt_to_px(24.0, 2.0); x < hm_pt_to_px(76.0, 2.0); x++) {
            if (px_alpha(&rcv, x, y) > 0)
                refl_non_empty++;
        }
    }
    CHECK(refl_non_empty > 200, "classic shelf: reflection must draw pixels (%d)", refl_non_empty);
    CHECK(px_alpha(&rcv, hm_pt_to_px(50.0, 2.0), rcv.h - 1) == 0,
          "classic shelf: reflection must clip above front lip");
    img_free(&rcv);

    /* Modern pill height does not change with magnification boost. */
    dock_style_layout_metrics_t sm;
    pill->layout_metrics(&mod_t, DOCK_ORIENT_BOTTOM, &sm);
    dock_layout_metrics_t m0, m1;
    dock_layout_compute_metrics_orient(DOCK_ORIENT_BOTTOM, 2560, 1600, 2.0, &sm, 8, 1, 52.0, 0.0f,
                                       &m0);
    dock_layout_compute_metrics_orient(DOCK_ORIENT_BOTTOM, 2560, 1600, 2.0, &sm, 8, 1, 52.0, 0.65f,
                                       &m1);
    CHECK(m0.pill_thick_px == m1.pill_thick_px,
          "modern pill: height unchanged by magnification (%d vs %d)", m0.pill_thick_px,
          m1.pill_thick_px);

    /* Classic shelf bounce dirty rect must cover the full 18pt reflection strip
     * at both rest and bounced positions so partial redraws leave zero stale pixels. */
    dock_style_layout_metrics_t csm;
    shelf->layout_metrics(&cls_t, DOCK_ORIENT_BOTTOM, &csm);
    dock_layout_metrics_t cm;
    dock_layout_compute_metrics_orient(DOCK_ORIENT_BOTTOM, 2560, 1600, 2.0, &csm, 6, 1, 52.0, 0.0f,
                                       &cm);
    int groups[6] = {0, 0, 0, 0, 2, 2};
    dock_layout_tile_t ltiles[6];
    dock_layout_rect_t pill_r, rest_r;
    dock_layout_compute_tiles_anim(&cm, groups, 6, 0.0f, -1.0f, ltiles, &pill_r, &rest_r);
    dock_layout_rect_t vr_rest =
        dock_layout_tile_visual_rect_with_reflection(&cm, &ltiles[1], 0, 0, 0.0, 0, 18.0);
    dock_layout_rect_t vr_bounce =
        dock_layout_tile_visual_rect_with_reflection(&cm, &ltiles[1], 0, 0, -14.0, 0, 18.0);
    dock_layout_rect_t dirty = dock_layout_rect_union(vr_rest, vr_bounce);

    double sc = cm.backing_scale;
    double pill_y_pt = (double)cm.pill_cross_local / sc;
    double pill_h_pt = (double)cm.pill_thick_px / sc;
    double base_y_pt = pill_y_pt + pill_h_pt - cm.baseline_inset_pt;
    double sz_pt = (double)ltiles[1].draw_size / sc;
    int refl_bot_rest_px = (int)ceil((base_y_pt + 18.0) * sc);
    if (refl_bot_rest_px > cm.dock_h)
        refl_bot_rest_px = cm.dock_h;
    CHECK(dirty.y + dirty.h >= refl_bot_rest_px,
          "classic shelf bounce dirty rect covers rest reflection bottom (%d >= %d)",
          dirty.y + dirty.h, refl_bot_rest_px);

    /* Render reflection at rest, then clear+redraw only the dirty rect at bounce=-14pt
     * and confirm no stale reflection pixels remain below the bounced reflection. */
    img_buf_t bcv = img_alloc((double)cm.dock_w / sc, (double)cm.dock_h / sc, sc);
    double tx_pt = (double)ltiles[1].local_x / sc - sz_pt * 0.5;
    double ty_rest_pt = base_y_pt - sz_pt;
    double ty_bounce_pt = ty_rest_pt - 14.0;
    shelf->draw_reflection(&bcv.canvas, &cls_t, DOCK_ORIENT_BOTTOM,
                           HSUIRectMake(tx_pt, ty_rest_pt, sz_pt, sz_pt), icon_px, 64, 64);
    int rest_refl_y = hm_pt_to_px(ty_rest_pt + sz_pt + 10.0, sc);
    int rest_refl_x = hm_pt_to_px(tx_pt + sz_pt * 0.5, sc);
    CHECK(rest_refl_y < bcv.h && px_alpha(&bcv, rest_refl_x, rest_refl_y) > 0,
          "classic shelf bounce test: rest reflection visible before partial redraw");
    /* Simulate partial redraw: clear only dirty rect, redraw bounced reflection. */
    for (int y = dirty.y; y < dirty.y + dirty.h && y < bcv.h; y++) {
        for (int x = dirty.x; x < dirty.x + dirty.w && x < bcv.w; x++) {
            memset(bcv.px + (size_t)y * bcv.bpr + (size_t)x * 4u, 0, 4u);
        }
    }
    shelf->draw_reflection(&bcv.canvas, &cls_t, DOCK_ORIENT_BOTTOM,
                           HSUIRectMake(tx_pt, ty_bounce_pt, sz_pt, sz_pt), icon_px, 64, 64);
    CHECK(px_alpha(&bcv, rest_refl_x, rest_refl_y) == 0,
          "classic shelf bounce test: no stale reflection pixels after partial redraw (a=%u)",
          px_alpha(&bcv, rest_refl_x, rest_refl_y));
    img_free(&bcv);
}

static void test_pill_resize_preserves_rounded_corners(void) {
    static const double widths_pt[] = {320.0, 384.0, 448.0, 560.0, 412.0, 320.0};
    static const double scales[] = {1.0, 2.0};
    static const bool darks[] = {false, true};

    for (size_t si = 0; si < 2; si++) {
        for (size_t di = 0; di < 2; di++) {
            HSUITheme theme;
            (void)HSUIThemeLoadFallback(&theme, darks[di], false);
            for (size_t wi = 0; wi < sizeof(widths_pt) / sizeof(widths_pt[0]); wi++) {
                img_buf_t b = img_alloc(widths_pt[wi], 62.0, scales[si]);
                dock_surface_draw_pill(&b.canvas, &theme);
                check_premul_and_corners(&b, "issue101_pill_resize", true);
                img_free(&b);
            }
        }
    }
}

static void test_small_pill_height_clamps_radius(void) {
    static const double heights[] = {16.0, 24.0, 32.0};
    HSUITheme theme;
    (void)HSUIThemeLoadFallback(&theme, false, false);
    for (size_t i = 0; i < sizeof(heights) / sizeof(heights[0]); i++) {
        img_buf_t b = img_alloc(120.0, heights[i], 2.0);
        dock_surface_draw_pill(&b.canvas, &theme);
        char label[64];
        snprintf(label, sizeof(label), "small_pill_h%.0f", heights[i]);
        check_premul_and_corners(&b, label, true);
        int mid = b.h / 2;
        CHECK(px_alpha(&b, 0, mid) > 0, "%s: left edge midpoint visible (a=%u)", label,
              px_alpha(&b, 0, mid));
        CHECK(px_alpha(&b, b.w - 1, mid) > 0, "%s: right edge midpoint visible (a=%u)", label,
              px_alpha(&b, b.w - 1, mid));
        img_free(&b);
    }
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
        test_pill_resize_preserves_rounded_corners();
        test_small_pill_height_clamps_radius();
        test_dock_styles_hit_reflection_and_mag();

        if (g_fails == 0) {
            printf("PASS: dock_render_surface_test (%d configs: 1x/1.5x/2x x light/dark x "
                   "modern/classic + #101 resize corners)\n",
                   total);
            return 0;
        }
        fprintf(stderr, "FAIL: dock_render_surface_test (%d failures across %d configs)\n", g_fails,
                total);
        return 1;
    }
}
