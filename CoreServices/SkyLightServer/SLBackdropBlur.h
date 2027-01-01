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
#include <eden/HarmonyMetrics.h>

#define SL_SHADOW_FLAG_NO_RIM 0x1u
#define SL_SHADOW_FLAG_NO_INNER_RIM 0x2u
#define SL_SHADOW_FLAG_CLIP_TOP 0x4u
#define SL_SHADOW_FLAG_CONTENT_AWARE 0x8u

typedef struct sl_clip_rect {
    int32_t x0, y0, x1, y1;
} sl_clip_rect_t;

typedef struct sl_backdrop_preset {
    float blur_radius;   /* Gaussian equivalent blur radius in px */
    float saturation;    /* Vibrancy saturation multiplier (e.g. 1.25f) */
    float corner_radius; /* Default corner radius in pt/px */
    uint8_t light_r, light_g, light_b;
    float light_tint_alpha;
    uint8_t dark_r, dark_g, dark_b;
    float dark_tint_alpha;
} sl_backdrop_preset_t;

typedef enum sl_shadow_style {
    SL_SHADOW_STYLE_NONE = 0,
    SL_SHADOW_STYLE_TITLED = 1,
    SL_SHADOW_STYLE_BORDERLESS_PANEL = 2
} sl_shadow_style_t;

typedef struct sl_shadow_params {
    int focused;
    int custom;
    int style; /* sl_shadow_style_t */
    float std_dev;
    float density;
    int32_t offset_x;
    int32_t offset_y;
    int32_t flags;
    float rim_density;
    float rim_radius;
    float inner_rim_density;
    float inner_rim_radius;
    uint32_t rim_color;
    uint32_t inner_rim_color;
    int rim_style;
    int clip_top;
    int content_aware;
} sl_shadow_params_t;

/* Floor and ceiling for the screen-sized CPU backdrop blur cache budget.
 * Default is 16 MB; larger displays (e.g. 2560x1600@2x) scale up to 2x screen
 * bytes (capped at 64 MB) via sl_backdrop_set_display_size(). */
#define SL_BACKDROP_CACHE_MAX_BYTES (16u * 1024u * 1024u)
#define SL_BACKDROP_CACHE_UPPER_CAP_BYTES (64u * 1024u * 1024u)

/* Query canonical material preset parameters (Harmony Modern or Classic). */
void sl_backdrop_get_preset(int32_t material, sl_backdrop_preset_t *out);

/* Opt-in / theme-owned backdrop blur and 3-stop glass level (0=Clear, 1=Frosted, 2=Tinted). */
int sl_backdrop_blur_is_enabled(void);
int sl_backdrop_theme_supports_blur(void);
void sl_backdrop_set_blur_enabled(int enabled);
int sl_backdrop_get_glass_level(void);
void sl_backdrop_set_glass_level(int level);
void sl_backdrop_set_display_size(uint32_t width_px, uint32_t height_px);
size_t sl_backdrop_cache_max_bytes(void);
size_t sl_backdrop_blur_buffer_bytes(void);

/* Cached theme materials and window colors loaded once per theme change. */
typedef struct sl_harmony_theme_data {
    char theme_id[SL_HARMONY_THEME_ID_MAX];
    uint32_t theme_gen;
    int high_contrast;
    int supports_backdrop_blur;
    int window_controls_glossy;
    int window_style_classic;
    float window_corner_radius_pt;
    float bevel_strength;
    float hud_corner_radius_pt;
    float hud_sel_radius_pt;
    float rim_contrast_boost;
    float glass_tinted_lift;
    float no_blur_tint_alpha[2]; /* [0]=light, [1]=dark */
    sl_backdrop_preset_t materials[9];
    uint8_t titlebar_top_focused[2][3];
    uint8_t titlebar_bot_focused[2][3];
    uint8_t titlebar_top_unfocused[2][3];
    uint8_t titlebar_bot_unfocused[2][3];
    uint8_t titlebar_wash_focused[4];
    uint8_t titlebar_wash_unfocused[4];
    uint8_t titlebar_crown_focused_a[2];
    uint8_t titlebar_crown_unfocused_a[2];
    uint8_t titlebar_sep[2][3];
    uint8_t control_fill[4][3][3];   /* [app: 0=L,1=D,2=HCL,3=HCD][0=close,1=min,2=zoom] */
    uint8_t control_stroke[4][3][3]; /* [app: 0=L,1=D,2=HCL,3=HCD][0=close,1=min,2=zoom] */
    int menu_bar_classic;
    float menu_bar_height_pt;
    float menu_bar_selection_radius_pt;
    float menu_bar_selection_inset_y_pt;
    float menu_bar_shadow_height_pt;
    uint8_t menu_bar_top[4][4];       /* [app: 0=L,1=D,2=HCL,3=HCD] */
    uint8_t menu_bar_bottom[4][4];    /* [app: 0=L,1=D,2=HCL,3=HCD] */
    uint8_t menu_bar_separator[4][4]; /* [app: 0=L,1=D,2=HCL,3=HCD] */
    uint8_t menu_bar_crown[4][4];     /* [app: 0=L,1=D,2=HCL,3=HCD] */
    uint8_t menu_bar_shadow[4][4];    /* [app: 0=L,1=D,2=HCL,3=HCD] */
    uint8_t menu_bar_selection_top[4][4];
    uint8_t menu_bar_selection_bottom[4][4];
} sl_harmony_theme_data_t;

/* Load theme materials and window colors from CoreUI once per theme change. */
void sl_backdrop_set_harmony_theme(const char *theme_id, int high_contrast);
const sl_harmony_theme_data_t *sl_backdrop_get_theme_data(void);

/* Legacy shim forwarding to sl_backdrop_set_harmony_theme. */
void sl_backdrop_set_harmony_style(int theme_family, int high_contrast);
int sl_backdrop_get_harmony_high_contrast(void);

/* Resolve effective corner radius in backing pixels for a window given
 * material & override. corner_override >= 0 is already in backing pixels;
 * material presets and default titled radii are points and scale here. */
float sl_backdrop_resolve_corner_radius(int32_t material, float corner_override, int titled,
                                        float scale);

/* Resolve effective blur radius in backing pixels for a window/material.
 * blur_radius_override > 0 is already in backing pixels; otherwise the
 * material preset radius scales from points. Clamped to [2, 64] px. */
float sl_backdrop_resolve_blur_radius(int32_t material, float blur_radius_override, float scale);
/* Quarter-resolution separable box blur radius and source padding for a
 * resolved blur radius. Shared by the CPU and Vulkan compositors. */
int32_t sl_backdrop_blur_quarter_radius(float blur_r);
int32_t sl_backdrop_blur_pad(float blur_r);

/* Compute full visual shadow padding for dirty-rect invalidation. */
void sl_shadow_get_margins(int focused, int custom, float std_dev, int offset_x, int offset_y,
                           float scale, int32_t *out_l, int32_t *out_r, int32_t *out_t,
                           int32_t *out_b);

/* Apply real 2x-downsampled 3-pass separable Gaussian backdrop blur + vibrancy
 * saturation boost + Light/Dark translucent tint inside a rounded rectangle,
 * strictly bounded to (dirty ∩ window_rect ∩ screen) with edge-clamped
 * sampling (zero edge bleed) and per-window backdrop hash caching. */
void sl_backdrop_apply_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                            sl_clip_rect_t dirty, uint32_t cache_key, int32_t wx, int32_t wy,
                            int32_t ww, int32_t wh, int32_t material, int dark_mode,
                            float blur_radius_override, float corner_radius,
                            float tint_opacity_override, float window_alpha, float scale);

void sl_shadow_default_params(int focused, sl_shadow_params_t *out);
void sl_shadow_default_params_style(int style, int focused, sl_shadow_params_t *out);
int sl_shadow_resolve_window(int focused, int titled, int opaque, int has_backdrop, int custom,
                             float std_dev, float density, int32_t offset_x, int32_t offset_y,
                             int32_t flags, sl_shadow_params_t *out);
void sl_shadow_get_margins_params(const sl_shadow_params_t *params, float scale, int32_t *out_l,
                                  int32_t *out_r, int32_t *out_t, int32_t *out_b);
float sl_shadow_support_extent_px(const sl_shadow_params_t *params, float scale);
void sl_shadow_bounds(const sl_shadow_params_t *params, float scale, int32_t wx, int32_t wy,
                      int32_t ww, int32_t wh, sl_clip_rect_t *out);
void sl_shadow_get_cache_stats(uint64_t *out_hits, uint64_t *out_misses);
void sl_shadow_merge_override(sl_shadow_params_t *dst, const sl_shadow_params_t *src,
                              uint32_t field_mask);
int32_t sl_shadow_radius_px(float std_dev, float scale);
float sl_shadow_sigma_px(float std_dev, float scale);
float sl_shadow_outer_rim_width_px(float scale);
float sl_shadow_inner_rim_width_px(float scale);

/* Non-opaque borderless windows take their shadow/rim silhouette from the
 * content alpha channel.  Shell popovers and Dock menus publish a known
 * corner radius (backdrop material or corner override) and keep the rounded
 * rectangle path instead. */
static inline int sl_shadow_uses_alpha_shape(int titled, int opaque, int has_backdrop,
                                             float backdrop_corner_override, float resolved_cr) {
    if (titled || opaque)
        return 0;
    if (has_backdrop || backdrop_corner_override > 0.5f || resolved_cr > 0.5f)
        return 0;
    return 1;
}

void sl_draw_window_shadow_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                                sl_clip_rect_t dirty, int32_t wx, int32_t wy, int32_t ww,
                                int32_t wh, float corner_radius, const sl_shadow_params_t *params,
                                float window_alpha, float scale);

/* Hash of the surface alpha channel used as the alpha-shape cache key.  RGB
 * changes (typing, blinking caret) keep the same hash; alpha-shape changes
 * produce a different hash. */
uint64_t sl_alpha_shape_hash(const uint8_t *surface_bgra, uint32_t surface_stride,
                             int32_t surface_w, int32_t surface_h);

/* Alpha-shadow cache lifecycle and memory accounting.  At most one entry per
 * window id; closed/unshown windows are evicted with the live id list; total
 * payload is capped at 96 MB with oldest-first eviction while the entry being
 * used remains valid even if it alone exceeds the limit. */
#define SL_ALPHA_SHADOW_CACHE_LIMIT_BYTES (96u * 1024u * 1024u)
size_t sl_alpha_shadow_cache_bytes(void);
size_t sl_alpha_shadow_cache_entry_count(void);
void sl_alpha_shadow_cache_evict_except(const uint32_t *live_wids, size_t live_count);
void sl_alpha_shadow_cache_drop_layer(uint32_t shape_id, uint64_t shape_hash);

/* Shape-following shadow + rim drawn from a BGRA window surface's alpha
 * channel (alpha byte at offset 3).  surface_w/surface_h are the actual
 * IOSurface dimensions and are mapped onto the window rectangle exactly like
 * the content blit.  The blurred mask/rim cache is keyed by the alpha-shape
 * hash (not content_rev), window geometry, surface size and shadow parameters.
 * Returns without work when no shadow pixel intersects dirty and the screen. */
void sl_draw_window_shadow_alpha_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                                      sl_clip_rect_t dirty, int32_t wx, int32_t wy, int32_t ww,
                                      int32_t wh, const sl_shadow_params_t *params,
                                      float window_alpha, float scale, const uint8_t *window_bgra,
                                      uint32_t window_stride, int32_t surface_w, int32_t surface_h,
                                      uint32_t shape_id);

/* Build the premultiplied BGRA shadow+rim layer for the Vulkan compositor.
 * Returns 1 and a caller-freed buffer covering the expanded shadow bounds;
 * out_ml/out_mt are the left/top distances from the window origin.  shape_hash
 * is sl_alpha_shape_hash() of the same surface; the cached layer is reused
 * while the alpha shape and blending parameters are unchanged. */
int sl_render_window_shadow_alpha_layer(int32_t ww, int32_t wh, const sl_shadow_params_t *params,
                                        float window_alpha, float scale, const uint8_t *window_bgra,
                                        uint32_t window_stride, int32_t surface_w,
                                        int32_t surface_h, uint64_t shape_hash, uint32_t shape_id,
                                        uint32_t **out_bgra, int32_t *out_w, int32_t *out_h,
                                        int32_t *out_ml, int32_t *out_mt);

/* Vulkan upload path: build the premultiplied layer without retaining a full
 * CPU copy in the alpha-shadow cache after return.  The caller frees the
 * returned layer after uploading it to the shadow texture. */
int sl_render_window_shadow_alpha_layer_transient(
    int32_t ww, int32_t wh, const sl_shadow_params_t *params, float window_alpha, float scale,
    const uint8_t *window_bgra, uint32_t window_stride, int32_t surface_w, int32_t surface_h,
    uint64_t shape_hash, uint32_t shape_id, uint32_t **out_bgra, int32_t *out_w, int32_t *out_h,
    int32_t *out_ml, int32_t *out_mt);

/* Premultiplied-safe BGRA IOSurface blitter with smooth sub-pixel AA SDF
 * rounded corner clipping (zero dark corner halos). */
void sl_blit_iosurface_rounded_bgra(uint8_t *dst_base, uint32_t dst_stride, sl_clip_rect_t clip,
                                    int32_t rx0, int32_t ry0, int32_t rw, int32_t rh,
                                    IOSurfaceRef src, float opacity, float corner_radius,
                                    int clip_top_corners, int clip_bottom_corners);

/* Render crisp 1px specular inner rim highlight + subtle outer hairline along
 * a rounded rectangle contour (Light & Dark calibrated, 1x/2x Retina aware). */
void sl_draw_specular_rim_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                               sl_clip_rect_t dirty, int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                               float corner_radius, int dark_mode, int focused, float window_alpha,
                               float scale);

#endif /* _SL_BACKDROP_BLUR_H_ */
