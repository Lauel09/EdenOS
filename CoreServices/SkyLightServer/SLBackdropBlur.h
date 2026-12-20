/* SPDX-License-Identifier: MPL-2.0
 * SLBackdropBlur.h -- SkyLightServer real separable backdrop blur, vibrancy,
 * two-layer soft window shadows, AA SDF rounded corners, and 1px specular
 * inner rim rendering engine (Phase 7 P7-VF1).
 */
#ifndef _SL_BACKDROP_BLUR_H_
#define _SL_BACKDROP_BLUR_H_

#include <stdint.h>
#include <stddef.h>
#include <IOSurface/IOSurfaceRef.h>
#include "CARenderProto.h"

typedef struct sl_clip_rect {
    int32_t x0, y0, x1, y1;
} sl_clip_rect_t;

typedef struct sl_backdrop_preset {
    float   blur_radius;      /* Gaussian equivalent blur radius in px */
    float   saturation;       /* Vibrancy saturation multiplier (e.g. 1.25f) */
    float   corner_radius;    /* Default corner radius in pt/px */
    uint8_t light_r, light_g, light_b;
    float   light_tint_alpha;
    uint8_t dark_r, dark_g, dark_b;
    float   dark_tint_alpha;
} sl_backdrop_preset_t;

typedef struct sl_shadow_params {
    int   focused;
    int   custom;
    float std_dev;
    float density;
    int   offset_x;
    int   offset_y;
    int   flags;
} sl_shadow_params_t;

/* Hard upper bound on CPU backdrop blur cache memory (16 MB). */
#define SL_BACKDROP_CACHE_MAX_BYTES (16u * 1024u * 1024u)

/* Query canonical material preset parameters (Harmony Modern or Classic). */
void sl_backdrop_get_preset(int32_t material, sl_backdrop_preset_t *out);

/* Opt-in backdrop blur policy (OFF by default: EnableBackdropBlur=false). */
int    sl_backdrop_blur_is_enabled(void);
void   sl_backdrop_set_blur_enabled(int enabled);
size_t sl_backdrop_blur_buffer_bytes(void);

/* Configure Harmony theme family (0=Modern, 1=Classic) and high-contrast flag. */
void   sl_backdrop_set_harmony_style(int theme_family, int high_contrast);
int    sl_backdrop_get_harmony_theme_family(void);
int    sl_backdrop_get_harmony_high_contrast(void);

/* Resolve effective corner radius for a window given material & override. */
float sl_backdrop_resolve_corner_radius(int32_t material, float corner_override,
                                        int titled, float scale);

/* Compute full visual shadow padding for dirty-rect invalidation. */
void sl_shadow_get_margins(int focused, int custom, float std_dev,
                           int offset_x, int offset_y, float scale,
                           int32_t *out_l, int32_t *out_r,
                           int32_t *out_t, int32_t *out_b);

/* Apply real 2x-downsampled 3-pass separable Gaussian backdrop blur + vibrancy
 * saturation boost + Light/Dark translucent tint inside a rounded rectangle,
 * strictly bounded to (dirty ∩ window_rect ∩ screen) with edge-clamped
 * sampling (zero edge bleed) and per-window backdrop hash caching. */
void sl_backdrop_apply_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                            uint32_t stride, sl_clip_rect_t dirty,
                            uint32_t cache_key,
                            int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                            int32_t material, int dark_mode,
                            float blur_radius_override,
                            float corner_radius,
                            float tint_opacity_override,
                            float window_alpha,
                            float scale);

/* Render genuine macOS two-layer soft drop shadow (wide ambient + tight contact)
 * using precomputed 1D/2D Gaussian falloff LUTs, masked strictly outside the
 * window's rounded contour so translucent frosted glass is never muddied. */
void sl_draw_two_layer_shadow_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                                   uint32_t stride, sl_clip_rect_t dirty,
                                   int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                                   float corner_radius,
                                   const sl_shadow_params_t *params,
                                   float window_alpha,
                                   float scale);

/* Premultiplied-safe BGRA IOSurface blitter with smooth sub-pixel AA SDF
 * rounded corner clipping (zero dark corner halos). */
void sl_blit_iosurface_rounded_bgra(uint8_t *dst_base, uint32_t dst_stride,
                                    sl_clip_rect_t clip,
                                    int32_t rx0, int32_t ry0,
                                    int32_t rw, int32_t rh,
                                    IOSurfaceRef src, float opacity,
                                    float corner_radius,
                                    int clip_top_corners,
                                    int clip_bottom_corners);

/* Render crisp 1px specular inner rim highlight + subtle outer hairline along
 * a rounded rectangle contour (Light & Dark calibrated, 1x/2x Retina aware). */
void sl_draw_specular_rim_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                               uint32_t stride, sl_clip_rect_t dirty,
                               int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                               float corner_radius,
                               int dark_mode, int focused,
                               float window_alpha,
                               float scale);

#endif /* _SL_BACKDROP_BLUR_H_ */
