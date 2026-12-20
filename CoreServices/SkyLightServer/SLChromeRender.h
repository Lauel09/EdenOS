/* SPDX-License-Identifier: MPL-2.0
 * SLChromeRender.h -- SkyLightServer UI-only visual polish helpers:
 *   - Procedural atmospheric twilight mountain wallpaper (cached per resolution)
 *   - Cached Retina CoreText/CoreGraphics typography (zero per-frame shaping)
 *   - Modern macOS AA traffic-light orbs + SDF vector hover glyphs
 *   - Frosted Cmd+Tab app switcher HUD with CoreUI vector symbols
 */
#ifndef _SL_CHROME_RENDER_H_
#define _SL_CHROME_RENDER_H_

#include <stdint.h>
#include <stddef.h>
#include "CARenderServerCore.h"
#include "SLBackdropBlur.h"

typedef enum sl_text_style {
    SL_TEXT_STYLE_TITLEBAR_FOCUSED   = 0, /* 13pt SemiBold */
    SL_TEXT_STYLE_TITLEBAR_UNFOCUSED = 1, /* 13pt SemiBold (muted color) */
    SL_TEXT_STYLE_HUD_SELECTED       = 2, /* 12.5pt SemiBold */
    SL_TEXT_STYLE_HUD_REGULAR        = 3, /* 12.5pt Medium */
    SL_TEXT_STYLE_MENUBAR_BOLD       = 4, /* 13pt SemiBold */
    SL_TEXT_STYLE_MENUBAR_REGULAR    = 5, /* 13pt Medium */
} sl_text_style_t;

typedef enum sl_text_align {
    SL_TEXT_ALIGN_LEFT   = 0,
    SL_TEXT_ALIGN_CENTER = 1,
    SL_TEXT_ALIGN_RIGHT  = 2,
} sl_text_align_t;

/* Pre-warm CoreText fonts and CoreUI vector symbols once at server startup so
 * steady-state composited frames incur zero cold-load stalls (p99 < 16ms). */
void sl_chrome_warmup(void);

/* Bake the atmospheric twilight mountain horizon wallpaper into a w*h BGRA
 * buffer (matches /Users/ariya/eden-os/desktop-mockup.jpeg, zero banding). */
void sl_chrome_bake_twilight_wallpaper(uint32_t *dst_bgra, uint32_t w, uint32_t h);

/* Draw cached Retina CoreText text vertically centered in [box_y, box_y+box_h]
 * and horizontally aligned within [box_x, box_x+box_w], with automatic
 * ellipsis truncation and zero per-frame CoreText shaping on cache hits.
 * Returns the rendered text advance width in pixels. */
int sl_chrome_draw_text_bgra(uint8_t *base, uint32_t stride, sl_clip_rect_t clip,
                             const char *utf8, sl_text_style_t style,
                             int box_x, int box_y, int box_w, int box_h,
                             sl_text_align_t align,
                             uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                             float backing_scale);

/* Draw an anti-aliased 12pt macOS traffic-light orb with 1px darker outer
 * stroke, subtle inner top specular highlight, and optional crisp SDF vector
 * hover glyph (glyph_kind: 0=none, 1=close 'x', 2=minimize '-', 3=zoom '+'). */
void sl_chrome_draw_traffic_light_bgra(uint8_t *base, uint32_t stride,
                                       sl_clip_rect_t clip,
                                       int cx, int cy,
                                       int active_color, int dark_mode,
                                       int button_kind, int show_glyph);

/* Draw the frosted Cmd+Tab app switcher HUD with SLBackdropMaterialHUDWindow,
 * 19pt AA rounded corners, 1px specular rim, two-layer drop shadow, rounded
 * squircle app tiles with CoreUI vector symbols, macOS selection pill, and
 * cached CoreText app labels. */
void sl_chrome_draw_app_switcher_bgra(uint8_t *base, uint32_t w, uint32_t h,
                                      uint32_t stride, sl_clip_rect_t clip,
                                      const ca_desktop_snapshot_t *desk,
                                      float backing_scale);

#endif /* _SL_CHROME_RENDER_H_ */
