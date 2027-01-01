/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SLFluidTouch.h -- Parameter-driven FluidTouch optical glass pipeline for
 * SkyLightServer (Dock, menus, popovers, and HUD surfaces).
 */

#ifndef SL_FLUID_TOUCH_H
#define SL_FLUID_TOUCH_H

#include "SLBackdropBlur.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sl_fluid_touch_params {
    /* Corner squircle weight: 0 = rounded rect, 1 = continuous supercircle */
    float corner_weight;

    /* 2x2 UV displacement matrix (row-major: xy, zw) */
    float disp_mat[4];

    /* Inner refraction (quarter-circle bevel) */
    float inner_refraction_amount;
    float inner_refraction_inv_height;

    /* Outer refraction */
    float outer_refraction_amount;
    float outer_refraction_inv_height;
    float refraction_threshold0;
    float refraction_threshold1;
    float refraction_opacity;

    /* Blur radius + 4-knot piecewise weight ramp */
    float blur_radius;
    float blur_alpha[4];
    float blur_dist[4];

    /* Blur-fill adjustment */
    int blur_fill_enabled;
    float blur_fill_blur_radius;
    float blur_fill_darken_opacity;
    float blur_fill_lighten_opacity;
    float blur_fill_normal_opacity;

    /* 7-tap spectral chromatic dispersion */
    float aberration_amount;
    float inv_aberration_height;
    float aberration_offset;
    float aberration_dir[2];

    /* Face color transform & luma compression */
    float face_cm0[4];
    float face_cm1[4];
    float face_cm2[4];
    float face_opacity;
    float face_max_luma_complement;

    /* Edge bleed */
    float edge_bleed_amount;
    float edge_bleed_inv_height;
    float edge_bleed_dist0;
    float edge_bleed_dist1;
    float edge_bleed_blur_radius;
    float edge_bleed_opacity;
    float bleed_cm0[4];
    float bleed_cm1[4];
    float bleed_cm2[4];
    float bleed_darken[2];

    /* Ring shadow */
    float ring_shadow_offset[2];
    float ring_shadow_stroke_width;
    float ring_shadow_radius;
    float ring_shadow_opacity;
    float ring_shadow_mask;

    /* Opposing-lobe Key/Fill specular highlight */
    float key_fill_dir[2];
    float key_fill_height;
    float key_fill_spread;
    float key_fill_amount;
    float key_fill_effect_offset;
    float key_fill_color_bias;
    int stroke_mode;
    int highlight_extension;
    int wants_highlight_bias_correction;

    /* Holding-tone, clamp limit, and EDR scale */
    float holding_tone_opacity;
    float sdr_shadow_dist0;
    float sdr_shadow_inv;
    float sdr_white_value;
    float clamp_limit;
    int preserve_hue;
    float edr_scale;
} sl_fluid_touch_params_t;

/* Core FluidTouch math primitives (exposed for unit testing). */
float sl_fluid_touch_bevel(float t);
float sl_fluid_touch_poly_tail(float x, float scale);
void sl_fluid_touch_squircle_sdf(float px, float py, float half_w, float half_h, float radius,
                                 float corner_weight, float *out_d, float *out_nx, float *out_ny);

/* Populate parameter set for a SkyLight backdrop material. */
void sl_fluid_touch_preset_for_material(int32_t material, const sl_backdrop_preset_t *preset,
                                        int dark_mode, int glass_level, float tint_opacity_override,
                                        float scale, sl_fluid_touch_params_t *out);

/* Render FluidTouch optical glass into BGRA framebuffer `base`. */
void sl_fluid_touch_apply_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                               sl_clip_rect_t dirty, int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                               float corner_radius, float window_alpha, float scale,
                               const sl_fluid_touch_params_t *params);

#ifdef __cplusplus
}
#endif

#endif /* SL_FLUID_TOUCH_H */
