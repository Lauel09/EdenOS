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
    int d = dark ? 1 : 0;
    const uint8_t *top = td->menu_bar_top[d];
    const uint8_t *bot = td->menu_bar_bottom[d];
    const uint8_t *sep = td->menu_bar_separator[d];
    int span = bar_h > 1 ? bar_h - 1 : 1;
    for (int y = y0; y < y1; y++) {
        int t = y < span ? y : span;
        uint8_t r = sl_mb_lerp_u8(top[0], bot[0], t, span);
        uint8_t g = sl_mb_lerp_u8(top[1], bot[1], t, span);
        uint8_t b = sl_mb_lerp_u8(top[2], bot[2], t, span);
        if (y == 0 && !dark) {
            r = sl_mb_blend_u8(r, 255, 185);
            g = sl_mb_blend_u8(g, 255, 185);
            b = sl_mb_blend_u8(b, 255, 185);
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
