/* SPDX-License-Identifier: MPL-2.0
 * SLBackdropBlur.c -- SkyLightServer real separable backdrop blur, vibrancy,
 * two-layer soft window shadows, AA SDF rounded corners, and 1px specular
 * inner rim rendering engine (Phase 7 P7-VF1).
 */
#include "SLBackdropBlur.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Canonical EdenOS Harmony NSVisualEffectMaterial presets
 * Warm parchment/stone (Light) & warm obsidian charcoal (Dark), calibrated
 * for Harmony Modern (default) and Harmony Classic (opt-in).
 * ------------------------------------------------------------------------- */

static int g_harmony_theme_family = SL_HARMONY_THEME_MODERN;
static int g_harmony_high_contrast = 0;

void sl_backdrop_set_harmony_style(int theme_family, int high_contrast) {
    g_harmony_theme_family = (theme_family == SL_HARMONY_THEME_CLASSIC) ? SL_HARMONY_THEME_CLASSIC
                                                                        : SL_HARMONY_THEME_MODERN;
    g_harmony_high_contrast = high_contrast ? 1 : 0;
}

int sl_backdrop_get_harmony_theme_family(void) {
    return g_harmony_theme_family;
}

int sl_backdrop_get_harmony_high_contrast(void) {
    return g_harmony_high_contrast;
}

void sl_backdrop_get_preset(int32_t material, sl_backdrop_preset_t *out) {
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    int classic = (g_harmony_theme_family == SL_HARMONY_THEME_CLASSIC);
    switch (material) {
    case SL_BACKDROP_MATERIAL_TITLEBAR:
        out->blur_radius = 14.0f;
        out->saturation = 1.16f;
        out->corner_radius = classic ? 6.0f : 10.0f;
        out->light_r = classic ? 220 : 239;
        out->light_g = classic ? 215 : 236;
        out->light_b = classic ? 204 : 229;
        out->light_tint_alpha = classic ? 0.80f : 0.72f;
        out->dark_r = classic ? 43 : 33;
        out->dark_g = classic ? 40 : 31;
        out->dark_b = classic ? 36 : 28;
        out->dark_tint_alpha = classic ? 0.78f : 0.70f;
        break;
    case SL_BACKDROP_MATERIAL_MENU:
        out->blur_radius = 22.0f;
        out->saturation = 1.24f;
        out->corner_radius = classic ? 5.0f : 9.0f;
        out->light_r = classic ? 244 : 250;
        out->light_g = classic ? 241 : 247;
        out->light_b = classic ? 234 : 242;
        out->light_tint_alpha = classic ? 0.68f : 0.56f;
        out->dark_r = classic ? 40 : 35;
        out->dark_g = classic ? 37 : 33;
        out->dark_b = classic ? 33 : 30;
        out->dark_tint_alpha = classic ? 0.68f : 0.58f;
        break;
    case SL_BACKDROP_MATERIAL_POPOVER:
        out->blur_radius = 24.0f;
        out->saturation = 1.24f;
        out->corner_radius = classic ? 6.0f : 10.0f;
        out->light_r = classic ? 244 : 250;
        out->light_g = classic ? 241 : 247;
        out->light_b = classic ? 234 : 242;
        out->light_tint_alpha = classic ? 0.66f : 0.54f;
        out->dark_r = classic ? 40 : 35;
        out->dark_g = classic ? 37 : 33;
        out->dark_b = classic ? 33 : 30;
        out->dark_tint_alpha = classic ? 0.66f : 0.56f;
        break;
    case SL_BACKDROP_MATERIAL_SIDEBAR:
        out->blur_radius = 20.0f;
        out->saturation = 1.20f;
        out->corner_radius = classic ? 6.0f : 10.0f;
        out->light_r = classic ? 221 : 235;
        out->light_g = classic ? 216 : 230;
        out->light_b = classic ? 205 : 220;
        out->light_tint_alpha = classic ? 0.72f : 0.62f;
        out->dark_r = classic ? 24 : 21;
        out->dark_g = classic ? 22 : 20;
        out->dark_b = classic ? 20 : 18;
        out->dark_tint_alpha = classic ? 0.72f : 0.64f;
        break;
    case SL_BACKDROP_MATERIAL_HUD_WINDOW:
        out->blur_radius = 26.0f;
        out->saturation = 1.26f;
        out->corner_radius = classic ? 8.0f : 14.0f;
        out->light_r = classic ? 244 : 250;
        out->light_g = classic ? 241 : 247;
        out->light_b = classic ? 234 : 242;
        out->light_tint_alpha = classic ? 0.62f : 0.52f;
        out->dark_r = classic ? 40 : 35;
        out->dark_g = classic ? 37 : 33;
        out->dark_b = classic ? 33 : 30;
        out->dark_tint_alpha = classic ? 0.62f : 0.54f;
        break;
    case SL_BACKDROP_MATERIAL_DOCK:
        out->blur_radius = 26.0f;
        out->saturation = 1.28f;
        out->corner_radius = classic ? 6.0f : 16.0f;
        out->light_r = classic ? 233 : 245;
        out->light_g = classic ? 229 : 242;
        out->light_b = classic ? 220 : 236;
        out->light_tint_alpha = classic ? 0.62f : 0.48f;
        out->dark_r = classic ? 34 : 28;
        out->dark_g = classic ? 32 : 27;
        out->dark_b = classic ? 29 : 25;
        out->dark_tint_alpha = classic ? 0.62f : 0.52f;
        break;
    case SL_BACKDROP_MATERIAL_FULLSCREEN_UI:
        out->blur_radius = 28.0f;
        out->saturation = 1.20f;
        out->corner_radius = 0.0f;
        out->light_r = 245;
        out->light_g = 242;
        out->light_b = 236;
        out->light_tint_alpha = 0.54f;
        out->dark_r = 16;
        out->dark_g = 18;
        out->dark_b = 26;
        out->dark_tint_alpha = 0.58f;
        break;
    case SL_BACKDROP_MATERIAL_NONE:
    default:
        break;
    }
}

float sl_backdrop_resolve_corner_radius(int32_t material, float corner_override, int titled,
                                        float scale) {
    if (scale < 1.0f)
        scale = 1.0f;
    if (corner_override >= 0.0f)
        return corner_override * scale;
    if (material > SL_BACKDROP_MATERIAL_NONE && material <= SL_BACKDROP_MATERIAL_FULLSCREEN_UI) {
        sl_backdrop_preset_t p;
        sl_backdrop_get_preset(material, &p);
        return p.corner_radius * scale;
    }
    if (titled) {
        float base_r = (g_harmony_theme_family == SL_HARMONY_THEME_CLASSIC) ? 6.0f : 10.0f;
        return base_r * scale;
    }
    return 0.0f;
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
    uint8_t *buf_a; /* 3 bytes per pixel (R, G, B) */
    uint8_t *buf_b; /* 3 bytes per pixel (R, G, B) */
    size_t cap;
} sl_backdrop_cache_entry_t;

static sl_backdrop_cache_entry_t g_bd_cache[SL_BACKDROP_CACHE_SLOTS];
static uint64_t g_bd_lru_clock = 1;
static int g_bd_blur_override = -1; /* -1 = read EDEN_BACKDROP_BLUR (default OFF) */

int sl_backdrop_blur_is_enabled(void) {
    if (g_bd_blur_override >= 0)
        return g_bd_blur_override != 0;
    const char *env = getenv("EDEN_BACKDROP_BLUR");
    if (env != NULL && (strcmp(env, "1") == 0 || strcmp(env, "true") == 0 ||
                        strcmp(env, "yes") == 0 || strcmp(env, "on") == 0))
        return 1;
    return 0; /* OFF by default (performance-first EdenOS policy) */
}

void sl_backdrop_set_blur_enabled(int enabled) {
    g_bd_blur_override = enabled ? 1 : 0;
    if (!enabled) {
        for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
            free(g_bd_cache[i].buf_a);
            free(g_bd_cache[i].buf_b);
            memset(&g_bd_cache[i], 0, sizeof(g_bd_cache[i]));
        }
    }
}

size_t sl_backdrop_blur_buffer_bytes(void) {
    size_t total = 0;
    for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
        if (g_bd_cache[i].buf_a != NULL)
            total += g_bd_cache[i].cap;
        if (g_bd_cache[i].buf_b != NULL)
            total += g_bd_cache[i].cap;
    }
    return total;
}

static sl_backdrop_cache_entry_t *bd_cache_acquire(uint32_t key, size_t need_bytes) {
    /* Never allow a single slot (2 buffers) to breach the 16 MB global cap. */
    size_t want_alloc = need_bytes + (need_bytes / 8) + 4096;
    if (want_alloc * 2u > SL_BACKDROP_CACHE_MAX_BYTES)
        return NULL;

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
    }
    e->lru_tick = ++g_bd_lru_clock;
    if (e->cap < need_bytes) {
        /* Enforce hard <= 16 MB global cache budget by evicting oldest LRU slots. */
        size_t new_slot_bytes = want_alloc * 2u;
        size_t cur_slot_bytes = (e->buf_a ? e->cap : 0) + (e->buf_b ? e->cap : 0);
        while (sl_backdrop_blur_buffer_bytes() - cur_slot_bytes + new_slot_bytes >
               SL_BACKDROP_CACHE_MAX_BYTES) {
            sl_backdrop_cache_entry_t *evict = NULL;
            for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
                if (&g_bd_cache[i] == e)
                    continue;
                if (g_bd_cache[i].buf_a == NULL && g_bd_cache[i].buf_b == NULL)
                    continue;
                if (evict == NULL || g_bd_cache[i].lru_tick < evict->lru_tick)
                    evict = &g_bd_cache[i];
            }
            if (evict == NULL)
                break;
            free(evict->buf_a);
            free(evict->buf_b);
            memset(evict, 0, sizeof(*evict));
        }

        uint8_t *na = (uint8_t *)realloc(e->buf_a, want_alloc);
        uint8_t *nb = (uint8_t *)realloc(e->buf_b, want_alloc);
        if (na == NULL || nb == NULL) {
            if (na != NULL)
                e->buf_a = na;
            if (nb != NULL)
                e->buf_b = nb;
            return NULL;
        }
        e->buf_a = na;
        e->buf_b = nb;
        e->cap = want_alloc;
        e->src_hash = 0;
    }
    return e;
}

/* Fast strided 64-bit FNV-1a hash of the padded framebuffer ROI. */
static uint64_t hash_fb_roi(const uint8_t *base, uint32_t stride, int32_t rx0, int32_t ry0,
                            int32_t rx1, int32_t ry1, int32_t rad_half) {
    uint64_t h = 14695981039346656037ULL;
    h ^= (uint64_t)(uint32_t)rx0;
    h *= 1099511628211ULL;
    h ^= (uint64_t)(uint32_t)ry0;
    h *= 1099511628211ULL;
    h ^= (uint64_t)(uint32_t)rx1;
    h *= 1099511628211ULL;
    h ^= (uint64_t)(uint32_t)ry1;
    h *= 1099511628211ULL;
    h ^= (uint64_t)(uint32_t)rad_half;
    h *= 1099511628211ULL;

    int32_t step_y = ((ry1 - ry0) > 64) ? 4 : 2;
    int32_t step_x = ((rx1 - rx0) > 64) ? 4 : 2;
    for (int32_t y = ry0; y < ry1; y += step_y) {
        const uint32_t *row = (const uint32_t *)(base + (size_t)y * stride);
        for (int32_t x = rx0; x < rx1; x += step_x) {
            h ^= (uint64_t)row[x];
            h *= 1099511628211ULL;
        }
    }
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
        for (int32_t dx = 0; dx < dw; dx++) {
            int32_t sx0 = rx0 + dx * 4;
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

/* O(1)-per-pixel edge-clamped separable vertical box blur pass. */
static void box_blur_v_rgb(const uint8_t *src, uint8_t *dst, int32_t w, int32_t h, int32_t rad) {
    if (rad <= 0 || h <= 1) {
        memcpy(dst, src, (size_t)w * (size_t)h * 3);
        return;
    }
    uint32_t diam = (uint32_t)(2 * rad + 1);
    uint32_t inv = (1u << 16) / diam;
    size_t row_bytes = (size_t)w * 3;
    for (int32_t x = 0; x < w; x++) {
        size_t xoff = (size_t)x * 3;
        const uint8_t *p0 = src + xoff;
        uint32_t sr = (uint32_t)p0[0] * (uint32_t)(rad + 1);
        uint32_t sg = (uint32_t)p0[1] * (uint32_t)(rad + 1);
        uint32_t sb = (uint32_t)p0[2] * (uint32_t)(rad + 1);
        for (int32_t k = 1; k <= rad; k++) {
            int32_t ky = k < h ? k : h - 1;
            const uint8_t *pk = src + (size_t)ky * row_bytes + xoff;
            sr += pk[0];
            sg += pk[1];
            sb += pk[2];
        }
        for (int32_t y = 0; y < h; y++) {
            uint8_t *o = dst + (size_t)y * row_bytes + xoff;
            o[0] = (uint8_t)((sr * inv + 32768u) >> 16);
            o[1] = (uint8_t)((sg * inv + 32768u) >> 16);
            o[2] = (uint8_t)((sb * inv + 32768u) >> 16);
            int32_t y_add = y + rad + 1;
            if (y_add >= h)
                y_add = h - 1;
            int32_t y_sub = y - rad;
            if (y_sub < 0)
                y_sub = 0;
            const uint8_t *pa = src + (size_t)y_add * row_bytes + xoff;
            const uint8_t *ps = src + (size_t)y_sub * row_bytes + xoff;
            sr += pa[0] - ps[0];
            sg += pa[1] - ps[1];
            sb += pa[2] - ps[2];
        }
    }
}

void sl_backdrop_apply_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                            sl_clip_rect_t dirty, uint32_t cache_key, int32_t wx, int32_t wy,
                            int32_t ww, int32_t wh, int32_t material, int dark_mode,
                            float blur_radius_override, float corner_radius,
                            float tint_opacity_override, float window_alpha, float scale) {
    if (base == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.0f)
        return;
    if (material <= SL_BACKDROP_MATERIAL_NONE || material > SL_BACKDROP_MATERIAL_FULLSCREEN_UI)
        return;

    sl_clip_rect_t screen = {0, 0, (int32_t)fb_w, (int32_t)fb_h};
    sl_clip_rect_t wrect = {wx, wy, wx + ww, wy + wh};
    sl_clip_rect_t vis = sl_clip_intersect(sl_clip_intersect(dirty, wrect), screen);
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
        } else {
            /* Menu / Popover / HUD / Dock: crisp 95-98% elevated surface */
            tint_a = (g_harmony_theme_family == SL_HARMONY_THEME_CLASSIC)
                         ? 0.98f
                         : (dark_mode ? 0.95f : 0.96f);
        }
        if (g_harmony_high_contrast && material != SL_BACKDROP_MATERIAL_FULLSCREEN_UI)
            tint_a = 1.0f;
        float eff_a = sl_clampf(tint_a, 0.0f, 1.0f) * sl_clampf(window_alpha, 0.0f, 1.0f);
        uint32_t tr = (uint32_t)(dark_mode ? preset.dark_r : preset.light_r);
        uint32_t tg = (uint32_t)(dark_mode ? preset.dark_g : preset.light_g);
        uint32_t tb = (uint32_t)(dark_mode ? preset.dark_b : preset.light_b);
        uint32_t a_u8 = (uint32_t)lroundf(eff_a * 255.0f);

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

    float blur_r = (blur_radius_override > 0.0f) ? blur_radius_override : preset.blur_radius;
    blur_r = sl_clampf(blur_r * scale, 2.0f, 64.0f);
    /* Quarter-resolution (4x downsampled) separable box blur radius */
    int32_t rad_qtr = (int32_t)lroundf(blur_r * 0.22f);
    if (rad_qtr < 1)
        rad_qtr = 1;
    if (rad_qtr > 20)
        rad_qtr = 20;

    int32_t pad = (int32_t)ceilf(blur_r * 1.5f);
    if (pad < 8)
        pad = 8;
    if (pad > 72)
        pad = 72;

    /* Padded source ROI clamped strictly to framebuffer (zero edge bleed). */
    int32_t rx0 = vis.x0 - pad;
    if (rx0 < 0)
        rx0 = 0;
    int32_t ry0 = vis.y0 - pad;
    if (ry0 < 0)
        ry0 = 0;
    int32_t rx1 = vis.x1 + pad;
    if (rx1 > (int32_t)fb_w)
        rx1 = (int32_t)fb_w;
    int32_t ry1 = vis.y1 + pad;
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
    size_t need = (size_t)dw * (size_t)dh * 3;
    sl_backdrop_cache_entry_t *ce = bd_cache_acquire(cache_key, need);
    if (ce == NULL)
        return;

    uint64_t h = hash_fb_roi(base, stride, rx0, ry0, rx1, ry1, rad_qtr);
    int cache_hit =
        (cache_key != 0 && ce->src_hash == h && ce->rx0 == rx0 && ce->ry0 == ry0 && ce->rw == rw &&
         ce->rh == rh && ce->dw == dw && ce->dh == dh && ce->rad_half == rad_qtr);

    if (!cache_hit) {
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
    }

    const uint8_t *blurred = ce->buf_a;
    float sat = preset.saturation;
    float tint_a = (tint_opacity_override >= 0.0f)
                       ? sl_clampf(tint_opacity_override, 0.0f, 1.0f)
                       : (dark_mode ? preset.dark_tint_alpha : preset.light_tint_alpha);
    float tr = (float)(dark_mode ? preset.dark_r : preset.light_r);
    float tg = (float)(dark_mode ? preset.dark_g : preset.light_g);
    float tb = (float)(dark_mode ? preset.dark_b : preset.light_b);
    float inv_tint = 1.0f - tint_a;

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

    /* Bilinear upsample (4x) + vibrancy saturation + warm Harmony tint + AA SDF clip. */
    for (int32_t py = vis.y0; py < vis.y1; py++) {
        float fy = (float)(py - ry0) * 0.25f - 0.375f;
        if (fy < 0.0f)
            fy = 0.0f;
        if (fy > (float)(dh - 1))
            fy = (float)(dh - 1);
        int32_t iy0 = (int32_t)fy;
        int32_t iy1 = (iy0 + 1 < dh) ? (iy0 + 1) : (dh - 1);
        float wy_f = fy - (float)iy0;
        int32_t wy_i = (int32_t)lroundf(wy_f * 256.0f);
        int32_t wy_inv = 256 - wy_i;

        const uint8_t *br0 = blurred + (size_t)iy0 * (size_t)dw * 3;
        const uint8_t *br1 = blurred + (size_t)iy1 * (size_t)dw * 3;
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);

        int in_y_corner = (cr_band > 0) && ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);

        for (int32_t px = vis.x0; px < vis.x1; px++) {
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

            float fx = (float)(px - rx0) * 0.25f - 0.375f;
            if (fx < 0.0f)
                fx = 0.0f;
            if (fx > (float)(dw - 1))
                fx = (float)(dw - 1);
            int32_t ix0 = (int32_t)fx;
            int32_t ix1 = (ix0 + 1 < dw) ? (ix0 + 1) : (dw - 1);
            int32_t wx_i = (int32_t)lroundf((fx - (float)ix0) * 256.0f);
            int32_t wx_inv = 256 - wx_i;

            const uint8_t *p00 = br0 + (size_t)ix0 * 3;
            const uint8_t *p10 = br0 + (size_t)ix1 * 3;
            const uint8_t *p01 = br1 + (size_t)ix0 * 3;
            const uint8_t *p11 = br1 + (size_t)ix1 * 3;

            int32_t r_top = p00[0] * wx_inv + p10[0] * wx_i;
            int32_t r_bot = p01[0] * wx_inv + p11[0] * wx_i;
            float r = (float)((r_top * wy_inv + r_bot * wy_i + 32768) >> 16);

            int32_t g_top = p00[1] * wx_inv + p10[1] * wx_i;
            int32_t g_bot = p01[1] * wx_inv + p11[1] * wx_i;
            float g = (float)((g_top * wy_inv + g_bot * wy_i + 32768) >> 16);

            int32_t b_top = p00[2] * wx_inv + p10[2] * wx_i;
            int32_t b_bot = p01[2] * wx_inv + p11[2] * wx_i;
            float b = (float)((b_top * wy_inv + b_bot * wy_i + 32768) >> 16);

            /* Vibrancy saturation boost (keeps colors lush, not muddy grey). */
            float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            r = luma + (r - luma) * sat;
            g = luma + (g - luma) * sat;
            b = luma + (b - luma) * sat;

            /* Subtle appearance luminance calibration before tint overlay. */
            if (dark_mode) {
                r *= 0.90f;
                g *= 0.90f;
                b *= 0.92f;
            } else {
                r = r * 0.95f + 12.0f;
                g = g * 0.95f + 12.0f;
                b = b * 0.95f + 13.0f;
            }

            r = sl_clampf(r, 0.0f, 255.0f);
            g = sl_clampf(g, 0.0f, 255.0f);
            b = sl_clampf(b, 0.0f, 255.0f);

            /* Translucent material tint overlay. */
            uint32_t or_ = (uint32_t)sl_clamp_u8_i((int)lroundf(r * inv_tint + tr * tint_a));
            uint32_t og = (uint32_t)sl_clamp_u8_i((int)lroundf(g * inv_tint + tg * tint_a));
            uint32_t ob = (uint32_t)sl_clamp_u8_i((int)lroundf(b * inv_tint + tb * tint_a));

            if (eff_a >= 255) {
                drow[px] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
            } else {
                drow[px] = blend_straight_over_bgra(drow[px], or_, og, ob, (uint32_t)eff_a);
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

#define SL_SHADOW_CACHE_SLOTS 4
#define SL_SHADOW_MAX_PATCH 400

typedef struct sl_shadow_key {
    int64_t stdev_m;
    int64_t cr_m;
    int64_t ox_m;
    int64_t oy_m;
    int64_t rim_m;
    int64_t inner_m;
    int32_t ml, mr, mt, mb;
} sl_shadow_key_t;

typedef struct sl_shadow_cache_entry {
    int used;
    uint64_t stamp;
    sl_shadow_key_t key;
    int32_t patch;
    sl_shadow_sample_t *corner[4];
    sl_shadow_sample_t *top;
    sl_shadow_sample_t *bottom;
    sl_shadow_sample_t *left;
    sl_shadow_sample_t *right;
    sl_shadow_sample_t center;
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
        free(e->corner[i]);
        e->corner[i] = NULL;
    }
    free(e->top);
    e->top = NULL;
    free(e->bottom);
    e->bottom = NULL;
    free(e->left);
    e->left = NULL;
    free(e->right);
    e->right = NULL;
    e->used = 0;
}

static int sl_shadow_key_match(const sl_shadow_key_t *a, const sl_shadow_key_t *b) {
    return a->stdev_m == b->stdev_m && a->cr_m == b->cr_m && a->ox_m == b->ox_m &&
           a->oy_m == b->oy_m && a->rim_m == b->rim_m && a->inner_m == b->inner_m &&
           a->ml == b->ml && a->mr == b->mr && a->mt == b->mt && a->mb == b->mb;
}

static sl_shadow_cache_entry_t *sl_shadow_cache_acquire(const sl_shadow_key_t *key, int32_t patch,
                                                        const sl_shadow_geom_t *geom) {
    if (patch <= 0 || patch > SL_SHADOW_MAX_PATCH)
        return NULL;
    sl_shadow_cache_entry_t *slot = NULL;
    for (int i = 0; i < SL_SHADOW_CACHE_SLOTS; i++) {
        if (g_shadow_cache[i].used && sl_shadow_key_match(&g_shadow_cache[i].key, key) &&
            g_shadow_cache[i].patch == patch) {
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
    size_t corner_count = (size_t)patch * (size_t)patch;
    for (int i = 0; i < 4; i++) {
        slot->corner[i] = (sl_shadow_sample_t *)malloc(corner_count * sizeof(sl_shadow_sample_t));
        if (slot->corner[i] == NULL) {
            sl_shadow_cache_free(slot);
            return NULL;
        }
    }
    slot->top = (sl_shadow_sample_t *)malloc((size_t)patch * sizeof(sl_shadow_sample_t));
    slot->bottom = (sl_shadow_sample_t *)malloc((size_t)patch * sizeof(sl_shadow_sample_t));
    slot->left = (sl_shadow_sample_t *)malloc((size_t)patch * sizeof(sl_shadow_sample_t));
    slot->right = (sl_shadow_sample_t *)malloc((size_t)patch * sizeof(sl_shadow_sample_t));
    if (slot->top == NULL || slot->bottom == NULL || slot->left == NULL || slot->right == NULL) {
        sl_shadow_cache_free(slot);
        return NULL;
    }

    int32_t W = patch * 4;
    int32_t H = patch * 4;
    int32_t wx = key->ml, wy = key->mt;
    int32_t ew = W + key->ml + key->mr;
    int32_t eh = H + key->mt + key->mb;
    sl_shadow_geom_t cg = *geom;
    cg.cx = (float)wx + (float)W * 0.5f;
    cg.cy = (float)wy + (float)H * 0.5f;
    cg.hw = (float)W * 0.5f;
    cg.hh = (float)H * 0.5f;
    cg.cr = sl_clampf(geom->cr, 0.0f, cg.hw < cg.hh ? cg.hw : cg.hh);
    float mid_x = (float)wx + (float)W * 0.5f + 0.5f;
    float mid_y = (float)wy + (float)H * 0.5f + 0.5f;

    for (int32_t iy = 0; iy < patch; iy++) {
        for (int32_t ix = 0; ix < patch; ix++) {
            float lx = (float)ix + 0.5f;
            float rx = (float)(ew - 1 - ix) + 0.5f;
            float ty = (float)iy + 0.5f;
            float by = (float)(eh - 1 - iy) + 0.5f;
            slot->corner[0][iy * patch + ix] = sl_shadow_eval_sample(lx, ty, &cg);
            slot->corner[1][iy * patch + ix] = sl_shadow_eval_sample(rx, ty, &cg);
            slot->corner[2][iy * patch + ix] = sl_shadow_eval_sample(lx, by, &cg);
            slot->corner[3][iy * patch + ix] = sl_shadow_eval_sample(rx, by, &cg);
        }
        slot->top[iy] = sl_shadow_eval_sample(mid_x, (float)iy + 0.5f, &cg);
        slot->bottom[iy] = sl_shadow_eval_sample(mid_x, (float)(eh - 1 - iy) + 0.5f, &cg);
        slot->left[iy] = sl_shadow_eval_sample((float)iy + 0.5f, mid_y, &cg);
        slot->right[iy] = sl_shadow_eval_sample((float)(ew - 1 - iy) + 0.5f, mid_y, &cg);
    }
    slot->center = sl_shadow_eval_sample(mid_x, mid_y, &cg);
    slot->key = *key;
    slot->patch = patch;
    slot->stamp = g_shadow_cache_clock++;
    slot->used = 1;
    g_shadow_cache_misses++;
    return slot;
}

static void sl_shadow_sample_premul(const sl_shadow_sample_t *smp, float win_a,
                                    const sl_shadow_params_t *p, uint32_t *out_a, uint32_t *out_b,
                                    uint32_t *out_g, uint32_t *out_r) {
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
    int32_t patch = (int32_t)ceilf(cr) + pad + (int32_t)ceilf(inner_w);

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
    int use_cache =
        (patch > 0 && patch <= SL_SHADOW_MAX_PATCH && ew >= patch * 2 && eh >= patch * 2);
    sl_shadow_cache_entry_t *cache = NULL;
    if (use_cache) {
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
        cache = sl_shadow_cache_acquire(&key, patch, &geom);
    }

    for (int32_t py = vis.y0; py < vis.y1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        if (cache != NULL) {
            int32_t ry = py - expanded.y0;
            for (int32_t px = vis.x0; px < vis.x1; px++) {
                int32_t rx = px - expanded.x0;
                const sl_shadow_sample_t *smp = NULL;
                if (ry < patch) {
                    if (rx < patch)
                        smp = &cache->corner[0][ry * patch + rx];
                    else if (rx >= ew - patch)
                        smp = &cache->corner[1][ry * patch + (ew - 1 - rx)];
                    else
                        smp = &cache->top[ry];
                } else if (ry >= eh - patch) {
                    int32_t iy = eh - 1 - ry;
                    if (rx < patch)
                        smp = &cache->corner[2][iy * patch + rx];
                    else if (rx >= ew - patch)
                        smp = &cache->corner[3][iy * patch + (ew - 1 - rx)];
                    else
                        smp = &cache->bottom[iy];
                } else if (rx < patch) {
                    smp = &cache->left[rx];
                } else if (rx >= ew - patch) {
                    smp = &cache->right[ew - 1 - rx];
                } else {
                    smp = &cache->center;
                }
                if (smp->r == 0 && smp->g == 0 &&
                    (smp->s == 0 || (win_a >= 0.999f && smp->cov == 255)))
                    continue;
                sl_shadow_blend_pixel(drow, px, smp, win_a, &p);
            }
        } else {
            float fpy = (float)py + 0.5f;
            for (int32_t px = vis.x0; px < vis.x1; px++) {
                sl_shadow_sample_t smp = sl_shadow_eval_sample((float)px + 0.5f, fpy, &geom);
                if (smp.r == 0 && smp.g == 0 && (smp.s == 0 || (win_a >= 0.999f && smp.cov == 255)))
                    continue;
                sl_shadow_blend_pixel(drow, px, &smp, win_a, &p);
            }
        }
    }
}

/* -------------------------------------------------------------------------
 * Content-alpha shape shadows/rims for transparent borderless windows
 * (NSPopover arrows, other non-rectangular content).  The visible alpha
 * silhouette is blurred with a separable Gaussian and cached until the
 * content revision or geometry changes.
 * ------------------------------------------------------------------------- */

#define SL_ALPHA_SHADOW_CACHE_SLOTS 4
#define SL_ALPHA_SHADOW_MAX_PIXELS 4000000

typedef struct sl_alpha_shadow_key {
    uint32_t shape_id;
    uint32_t content_key;
    int32_t ww, wh;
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
    sl_shadow_sample_t *samples;
} sl_alpha_shadow_entry_t;

static sl_alpha_shadow_entry_t g_alpha_shadow[SL_ALPHA_SHADOW_CACHE_SLOTS];
static uint64_t g_alpha_shadow_clock = 1;
static uint64_t g_alpha_shadow_hits = 0;
static uint64_t g_alpha_shadow_misses = 0;

static int sl_alpha_key_match(const sl_alpha_shadow_key_t *a, const sl_alpha_shadow_key_t *b) {
    return a->shape_id == b->shape_id && a->content_key == b->content_key && a->ww == b->ww &&
           a->wh == b->wh && a->ml == b->ml && a->mr == b->mr && a->mt == b->mt && a->mb == b->mb &&
           a->stdev_m == b->stdev_m && a->ox_m == b->ox_m && a->oy_m == b->oy_m &&
           a->rim_m == b->rim_m && a->inner_m == b->inner_m;
}

static inline float sl_alpha_at(const uint8_t *window_bgra, uint32_t stride, int32_t ww, int32_t wh,
                                int32_t ix, int32_t iy) {
    if (window_bgra == NULL || ix < 0 || iy < 0 || ix >= ww || iy >= wh)
        return 0.0f;
    return (float)window_bgra[(size_t)iy * stride + (size_t)ix * 4u + 3u] / 255.0f;
}

static inline float sl_alpha_grid_at(const float *grid, int32_t gw, int32_t gh, int32_t x,
                                     int32_t y) {
    if (x < 0 || y < 0 || x >= gw || y >= gh)
        return 0.0f;
    return grid[(size_t)y * (size_t)gw + (size_t)x];
}

static sl_shadow_sample_t *sl_alpha_shadow_build(const sl_alpha_shadow_key_t *key, float stdev,
                                                 float ox, float oy, float outer_w, float inner_w,
                                                 const uint8_t *window_bgra,
                                                 uint32_t window_stride) {
    int32_t ww = key->ww, wh = key->wh;
    int32_t ml = key->ml, mr = key->mr, mt = key->mt, mb = key->mb;
    int32_t ew = ww + ml + mr;
    int32_t eh = wh + mt + mb;
    if (ew <= 0 || eh <= 0)
        return NULL;
    size_t count = (size_t)ew * (size_t)eh;
    sl_shadow_sample_t *samples = (sl_shadow_sample_t *)calloc(count, sizeof(*samples));
    if (samples == NULL)
        return NULL;

    float *grid = NULL;
    int32_t gw = 0, gh = 0, rad = 0;
    if (stdev > 0.001f) {
        rad = (int32_t)ceilf(4.0f * stdev);
        if (rad < 1)
            rad = 1;
        int32_t pad = rad + 2;
        gw = ww + pad * 2;
        gh = wh + pad * 2;
        float *g0 = (float *)calloc((size_t)gw * (size_t)gh, sizeof(float));
        float *g1 = (float *)calloc((size_t)gw * (size_t)gh, sizeof(float));
        float *weights = (float *)malloc((size_t)(rad * 2 + 1) * sizeof(float));
        if (g0 == NULL || g1 == NULL || weights == NULL) {
            free(g0);
            free(g1);
            free(weights);
            free(samples);
            return NULL;
        }
        double sumw = 0.0;
        for (int32_t k = -rad; k <= rad; k++) {
            float v = expf(-0.5f * (float)(k * k) / (stdev * stdev));
            weights[k + rad] = v;
            sumw += (double)v;
        }
        if (sumw > 0.0) {
            for (int32_t k = 0; k <= rad * 2; k++)
                weights[k] = (float)(weights[k] / sumw);
        }
        for (int32_t y = 0; y < wh; y++) {
            for (int32_t x = 0; x < ww; x++)
                g0[(size_t)(y + pad) * gw + (size_t)(x + pad)] =
                    (float)window_bgra[(size_t)y * window_stride + (size_t)x * 4u + 3u] / 255.0f;
        }
        for (int32_t y = pad; y < pad + wh; y++) {
            const float *srow = g0 + (size_t)y * gw;
            float *drow = g1 + (size_t)y * gw;
            for (int32_t x = 0; x < gw; x++) {
                float acc = 0.0f;
                int32_t k0 = -rad;
                if (x + k0 < 0)
                    k0 = -x;
                int32_t k1 = rad;
                if (x + k1 >= gw)
                    k1 = gw - 1 - x;
                for (int32_t k = k0; k <= k1; k++)
                    acc += srow[x + k] * weights[k + rad];
                drow[x] = acc;
            }
        }
        for (int32_t y = 0; y < gh; y++) {
            float *drow = g0 + (size_t)y * gw;
            int32_t k0 = -rad;
            if (y + k0 < 0)
                k0 = -y;
            int32_t k1 = rad;
            if (y + k1 >= gh)
                k1 = gh - 1 - y;
            for (int32_t x = 0; x < gw; x++) {
                float acc = 0.0f;
                for (int32_t k = k0; k <= k1; k++)
                    acc += g1[(size_t)(y + k) * gw + (size_t)x] * weights[k + rad];
                drow[x] = acc;
            }
        }
        free(g1);
        free(weights);
        grid = g0;
    }

    int outer_r = (int)lroundf(outer_w);
    if (outer_r < 0)
        outer_r = 0;
    int inner_r = (int)lroundf(inner_w);
    if (inner_r < 0)
        inner_r = 0;
    float pad_off = (stdev > 0.001f) ? (float)(rad + 2) : 0.0f;
    int32_t x_origin = -ml;
    int32_t y_origin = -mt;
    for (int32_t iy = 0; iy < eh; iy++) {
        int32_t py = y_origin + iy;
        float fy_center = (float)py + 0.5f;
        for (int32_t ix = 0; ix < ew; ix++) {
            int32_t px = x_origin + ix;
            float fx_center = (float)px + 0.5f;
            float qx = fx_center - ox;
            float qy = fy_center - oy;
            float shadow;
            if (stdev > 0.001f && grid != NULL) {
                float gx = qx + pad_off - 0.5f;
                float gy = qy + pad_off - 0.5f;
                int32_t x0 = (int32_t)floorf(gx);
                int32_t y0 = (int32_t)floorf(gy);
                float tx = gx - (float)x0;
                float ty = gy - (float)y0;
                float v00 = sl_alpha_grid_at(grid, gw, gh, x0, y0);
                float v10 = sl_alpha_grid_at(grid, gw, gh, x0 + 1, y0);
                float v01 = sl_alpha_grid_at(grid, gw, gh, x0, y0 + 1);
                float v11 = sl_alpha_grid_at(grid, gw, gh, x0 + 1, y0 + 1);
                float top = v00 + (v10 - v00) * tx;
                float bot = v01 + (v11 - v01) * tx;
                shadow = top + (bot - top) * ty;
            } else {
                int32_t sx = (int32_t)floorf(qx);
                int32_t sy = (int32_t)floorf(qy);
                shadow = sl_alpha_at(window_bgra, window_stride, ww, wh, sx, sy);
            }
            float cov = sl_alpha_at(window_bgra, window_stride, ww, wh, px, py);
            float outer = 0.0f;
            if (outer_r > 0) {
                float max_s = cov;
                for (int32_t dy = -outer_r; dy <= outer_r; dy++) {
                    for (int32_t dx = -outer_r; dx <= outer_r; dx++) {
                        if (dx * dx + dy * dy > outer_r * outer_r)
                            continue;
                        float s = sl_alpha_at(window_bgra, window_stride, ww, wh, px + dx, py + dy);
                        if (s > max_s)
                            max_s = s;
                    }
                }
                outer = sl_clampf(max_s - cov, 0.0f, 1.0f);
            }
            float inner = 0.0f;
            if (inner_r > 0 && cov > 0.0f) {
                float min_s = cov;
                for (int32_t dy = -inner_r; dy <= inner_r; dy++) {
                    for (int32_t dx = -inner_r; dx <= inner_r; dx++) {
                        if (dx * dx + dy * dy > inner_r * inner_r)
                            continue;
                        float s = sl_alpha_at(window_bgra, window_stride, ww, wh, px + dx, py + dy);
                        if (s < min_s)
                            min_s = s;
                    }
                }
                inner = sl_clampf(cov - min_s, 0.0f, 1.0f);
            }
            sl_shadow_sample_t *smp = &samples[(size_t)iy * (size_t)ew + (size_t)ix];
            smp->cov = (uint8_t)lroundf(sl_clampf(cov, 0.0f, 1.0f) * 255.0f);
            smp->s = (uint16_t)lroundf(sl_clampf(shadow, 0.0f, 1.0f) * 65535.0f);
            smp->r = (uint16_t)lroundf(outer * 65535.0f);
            smp->g = (uint16_t)lroundf(inner * 65535.0f);
        }
    }
    free(grid);
    return samples;
}

static sl_shadow_sample_t *sl_alpha_shadow_samples(const sl_alpha_shadow_key_t *key, float stdev,
                                                   float ox, float oy, float outer_w, float inner_w,
                                                   const uint8_t *window_bgra,
                                                   uint32_t window_stride, int32_t ew, int32_t eh,
                                                   int *out_cached) {
    *out_cached = 1;
    sl_alpha_shadow_entry_t *slot = NULL;
    for (int i = 0; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
        sl_alpha_shadow_entry_t *e = &g_alpha_shadow[i];
        if (e->used && e->ew == ew && e->eh == eh && sl_alpha_key_match(&e->key, key)) {
            e->stamp = g_alpha_shadow_clock++;
            g_alpha_shadow_hits++;
            return e->samples;
        }
        if (!e->used && slot == NULL)
            slot = e;
    }
    size_t pixels = (size_t)ew * (size_t)eh;
    sl_shadow_sample_t *samples =
        sl_alpha_shadow_build(key, stdev, ox, oy, outer_w, inner_w, window_bgra, window_stride);
    if (samples == NULL)
        return NULL;
    if (pixels > SL_ALPHA_SHADOW_MAX_PIXELS) {
        *out_cached = 0;
        return samples; /* caller frees large one-off shadow layers */
    }
    if (slot == NULL) {
        slot = &g_alpha_shadow[0];
        for (int i = 1; i < SL_ALPHA_SHADOW_CACHE_SLOTS; i++) {
            if (g_alpha_shadow[i].stamp < slot->stamp)
                slot = &g_alpha_shadow[i];
        }
        free(slot->samples);
        slot->samples = NULL;
        slot->used = 0;
    }
    slot->used = 1;
    slot->stamp = g_alpha_shadow_clock++;
    slot->key = *key;
    slot->ew = ew;
    slot->eh = eh;
    slot->samples = samples;
    g_alpha_shadow_misses++;
    return samples;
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
                                      uint32_t window_stride, uint32_t content_key,
                                      uint32_t shape_id) {
    if (base == NULL || window_bgra == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.001f)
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
    sl_alpha_shadow_key_t key;
    memset(&key, 0, sizeof(key));
    key.shape_id = shape_id;
    key.content_key = content_key;
    key.ww = ww;
    key.wh = wh;
    key.ml = ml;
    key.mr = mr;
    key.mt = mt;
    key.mb = mb;
    key.stdev_m = (int64_t)llroundf(stdev * 1000.0f);
    key.ox_m = (int64_t)llroundf(ox * 1000.0f);
    key.oy_m = (int64_t)llroundf(oy * 1000.0f);
    key.rim_m = (int64_t)llroundf(outer_w * 1000.0f);
    key.inner_m = (int64_t)llroundf(inner_w * 1000.0f);
    int cached = 1;
    sl_shadow_sample_t *samples = sl_alpha_shadow_samples(
        &key, stdev, ox, oy, outer_w, inner_w, window_bgra, window_stride, ew, eh, &cached);
    if (samples == NULL)
        return;

    int32_t x0 = wx - ml;
    int32_t y0 = wy - mt;
    sl_clip_rect_t expanded = {x0, y0, x0 + ew, y0 + eh};
    sl_clip_rect_t screen = {0, 0, (int32_t)fb_w, (int32_t)fb_h};
    sl_clip_rect_t vis = sl_clip_intersect(sl_clip_intersect(dirty, expanded), screen);
    if (p.flags & SL_SHADOW_FLAG_CLIP_TOP) {
        if (vis.y0 < wy)
            vis.y0 = wy;
    }
    if (vis.x0 < vis.x1 && vis.y0 < vis.y1) {
        float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
        for (int32_t py = vis.y0; py < vis.y1; py++) {
            uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
            const sl_shadow_sample_t *srow =
                samples + (size_t)(py - y0) * (size_t)ew + (size_t)(vis.x0 - x0);
            for (int32_t px = vis.x0; px < vis.x1; px++) {
                const sl_shadow_sample_t *smp = srow + (px - vis.x0);
                if (smp->r == 0 && smp->g == 0 &&
                    (smp->s == 0 || (win_a >= 0.999f && smp->cov == 255)))
                    continue;
                sl_shadow_blend_pixel(drow, px, smp, win_a, &p);
            }
        }
    }
    if (!cached)
        free(samples);
}

int sl_render_window_shadow_alpha_layer(int32_t ww, int32_t wh, const sl_shadow_params_t *params,
                                        float window_alpha, float scale, const uint8_t *window_bgra,
                                        uint32_t window_stride, uint32_t content_key,
                                        uint32_t shape_id, uint32_t **out_bgra, int32_t *out_w,
                                        int32_t *out_h, int32_t *out_ml, int32_t *out_mt) {
    if (out_bgra == NULL || out_w == NULL || out_h == NULL || out_ml == NULL || out_mt == NULL)
        return 0;
    *out_bgra = NULL;
    if (window_bgra == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.001f)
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
    key.shape_id = shape_id;
    key.content_key = content_key;
    key.ww = ww;
    key.wh = wh;
    key.ml = ml;
    key.mr = mr;
    key.mt = mt;
    key.mb = mb;
    key.stdev_m = (int64_t)llroundf(stdev * 1000.0f);
    key.ox_m = (int64_t)llroundf(ox * 1000.0f);
    key.oy_m = (int64_t)llroundf(oy * 1000.0f);
    key.rim_m = (int64_t)llroundf(outer_w * 1000.0f);
    key.inner_m = (int64_t)llroundf(inner_w * 1000.0f);
    int cached = 1;
    sl_shadow_sample_t *samples = sl_alpha_shadow_samples(
        &key, stdev, ox, oy, outer_w, inner_w, window_bgra, window_stride, ew, eh, &cached);
    if (samples == NULL)
        return 0;
    size_t count = (size_t)ew * (size_t)eh;
    uint32_t *layer = (uint32_t *)calloc(count, sizeof(uint32_t));
    if (layer == NULL) {
        if (!cached)
            free(samples);
        return 0;
    }
    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    for (size_t i = 0; i < count; i++) {
        uint32_t sa = 0, sb = 0, sg = 0, sr = 0;
        sl_shadow_sample_premul(&samples[i], win_a, &p, &sa, &sb, &sg, &sr);
        if (sa > 0u)
            layer[i] = (sa << 24) | (sr << 16) | (sg << 8) | sb;
    }
    if (!cached)
        free(samples);
    *out_bgra = layer;
    *out_w = ew;
    *out_h = eh;
    *out_ml = ml;
    *out_mt = mt;
    return 1;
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
     * Warm subtle outer hairline + specular inner top rim; crisper in Classic/HighContrast. */
    int classic = (g_harmony_theme_family == SL_HARMONY_THEME_CLASSIC);
    float hc_boost = (g_harmony_high_contrast || classic) ? 1.35f : 1.0f;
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
