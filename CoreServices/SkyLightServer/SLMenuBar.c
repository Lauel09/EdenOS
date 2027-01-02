/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */
#include "SLMenuBar.h"

#include <stddef.h>

static inline uint8_t sl_mb_lerp_u8(uint8_t a, uint8_t b, int t, int span) {
    if (span <= 0)
        return a;
    int v = (int)a + (((int)b - (int)a) * t) / span;
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return (uint8_t)v;
}

static inline uint8_t sl_mb_blend_u8(uint8_t dst, uint8_t src, uint8_t alpha) {
    int v = ((int)src * (int)alpha + (int)dst * (255 - (int)alpha) + 127) / 255;
    if (v < 0)
        return 0;
    if (255 < v)
        return 255;
    return (uint8_t)v;
}

void sl_menubar_draw_classic_bgra(uint8_t *base, uint32_t stride, int clip_x0, int clip_y0,
                                  int clip_x1, int clip_y1, int bar_w, int bar_h,
                                  const sl_harmony_theme_data_t *td, int dark) {
    if (base == NULL || td == NULL || bar_w <= 0 || bar_h <= 0)
        return;
    int x0 = clip_x0 < 0 ? 0 : clip_x0;
    int y0 = clip_y0 < 0 ? 0 : clip_y0;
    int x1 = clip_x1 > bar_w ? bar_w : clip_x1;
    int y1 = clip_y1 > bar_h ? bar_h : clip_y1;
    if (x0 >= x1 || y0 >= y1)
        return;
    int app = (td->high_contrast ? 2 : 0) + (dark ? 1 : 0);
    const uint8_t *top = td->menu_bar_top[app];
    const uint8_t *bot = td->menu_bar_bottom[app];
    const uint8_t *sep = td->menu_bar_separator[app];
    const uint8_t *crown = td->menu_bar_crown[app];
    int span = bar_h > 1 ? bar_h - 1 : 1;
    for (int y = y0; y < y1; y++) {
        int t = y < span ? y : span;
        uint8_t r = sl_mb_lerp_u8(top[0], bot[0], t, span);
        uint8_t g = sl_mb_lerp_u8(top[1], bot[1], t, span);
        uint8_t b = sl_mb_lerp_u8(top[2], bot[2], t, span);
        if (y == 0 && crown[3] > 0) {
            r = sl_mb_blend_u8(r, crown[0], crown[3]);
            g = sl_mb_blend_u8(g, crown[1], crown[3]);
            b = sl_mb_blend_u8(b, crown[2], crown[3]);
        }
        if (y == bar_h - 1 && sep[3] > 0) {
            r = sl_mb_blend_u8(r, sep[0], sep[3]);
            g = sl_mb_blend_u8(g, sep[1], sep[3]);
            b = sl_mb_blend_u8(b, sep[2], sep[3]);
        }
        uint32_t *row = (uint32_t *)(base + (size_t)y * (size_t)stride);
        uint32_t px = (255u << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        for (int x = x0; x < x1; x++)
            row[x] = px;
    }
}

void sl_menubar_draw_shadow_bgra(uint8_t *base, uint32_t stride, int clip_x0, int clip_y0,
                                 int clip_x1, int clip_y1, int fb_w, int fb_h, int bar_h,
                                 int shadow_h, const sl_harmony_theme_data_t *td, int dark) {
    if (base == NULL || td == NULL || fb_w <= 0 || fb_h <= 0 || bar_h < 0 || shadow_h <= 0)
        return;
    int app = (td->high_contrast ? 2 : 0) + (dark ? 1 : 0);
    const uint8_t *sh = td->menu_bar_shadow[app];
    if (sh[3] == 0)
        return;
    int sy0 = bar_h;
    int sy1 = bar_h + shadow_h;
    if (sy1 > fb_h)
        sy1 = fb_h;
    int x0 = clip_x0 < 0 ? 0 : clip_x0;
    int y0 = clip_y0 < sy0 ? sy0 : clip_y0;
    int x1 = clip_x1 > fb_w ? fb_w : clip_x1;
    int y1 = clip_y1 > sy1 ? sy1 : clip_y1;
    if (x0 >= x1 || y0 >= y1)
        return;
    for (int y = y0; y < y1; y++) {
        int dy = y - sy0;
        int alpha = ((int)sh[3] * (shadow_h - dy) + shadow_h / 2) / shadow_h;
        if (alpha <= 0)
            continue;
        if (alpha > 255)
            alpha = 255;
        uint8_t a8 = (uint8_t)alpha;
        uint32_t *row = (uint32_t *)(base + (size_t)y * (size_t)stride);
        for (int x = x0; x < x1; x++) {
            uint32_t dst = row[x];
            uint8_t dr = (uint8_t)((dst >> 16) & 0xFFu);
            uint8_t dg = (uint8_t)((dst >> 8) & 0xFFu);
            uint8_t db = (uint8_t)(dst & 0xFFu);
            uint8_t rr = sl_mb_blend_u8(dr, sh[0], a8);
            uint8_t rg = sl_mb_blend_u8(dg, sh[1], a8);
            uint8_t rb = sl_mb_blend_u8(db, sh[2], a8);
            row[x] =
                (dst & 0xFF000000u) | ((uint32_t)rr << 16) | ((uint32_t)rg << 8) | (uint32_t)rb;
        }
    }
}
