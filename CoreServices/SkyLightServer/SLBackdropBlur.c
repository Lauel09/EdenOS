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

void sl_backdrop_set_harmony_style(int theme_family, int high_contrast)
{
    g_harmony_theme_family = (theme_family == SL_HARMONY_THEME_CLASSIC)
        ? SL_HARMONY_THEME_CLASSIC : SL_HARMONY_THEME_MODERN;
    g_harmony_high_contrast = high_contrast ? 1 : 0;
}

int sl_backdrop_get_harmony_theme_family(void)
{
    return g_harmony_theme_family;
}

int sl_backdrop_get_harmony_high_contrast(void)
{
    return g_harmony_high_contrast;
}

void sl_backdrop_get_preset(int32_t material, sl_backdrop_preset_t *out)
{
    if (out == NULL)
        return;
    memset(out, 0, sizeof(*out));
    int classic = (g_harmony_theme_family == SL_HARMONY_THEME_CLASSIC);
    switch (material) {
    case SL_BACKDROP_MATERIAL_TITLEBAR:
        out->blur_radius      = 14.0f;
        out->saturation       = 1.16f;
        out->corner_radius    = classic ? 6.0f : 10.0f;
        out->light_r = classic ? 220 : 239;
        out->light_g = classic ? 215 : 236;
        out->light_b = classic ? 204 : 229;
        out->light_tint_alpha = classic ? 0.80f : 0.72f;
        out->dark_r  = classic ? 43 : 33;
        out->dark_g  = classic ? 40 : 31;
        out->dark_b  = classic ? 36 : 28;
        out->dark_tint_alpha  = classic ? 0.78f : 0.70f;
        break;
    case SL_BACKDROP_MATERIAL_MENU:
        out->blur_radius      = 22.0f;
        out->saturation       = 1.24f;
        out->corner_radius    = classic ? 5.0f : 9.0f;
        out->light_r = classic ? 244 : 250;
        out->light_g = classic ? 241 : 247;
        out->light_b = classic ? 234 : 242;
        out->light_tint_alpha = classic ? 0.68f : 0.56f;
        out->dark_r  = classic ? 40 : 35;
        out->dark_g  = classic ? 37 : 33;
        out->dark_b  = classic ? 33 : 30;
        out->dark_tint_alpha  = classic ? 0.68f : 0.58f;
        break;
    case SL_BACKDROP_MATERIAL_POPOVER:
        out->blur_radius      = 24.0f;
        out->saturation       = 1.24f;
        out->corner_radius    = classic ? 6.0f : 10.0f;
        out->light_r = classic ? 244 : 250;
        out->light_g = classic ? 241 : 247;
        out->light_b = classic ? 234 : 242;
        out->light_tint_alpha = classic ? 0.66f : 0.54f;
        out->dark_r  = classic ? 40 : 35;
        out->dark_g  = classic ? 37 : 33;
        out->dark_b  = classic ? 33 : 30;
        out->dark_tint_alpha  = classic ? 0.66f : 0.56f;
        break;
    case SL_BACKDROP_MATERIAL_SIDEBAR:
        out->blur_radius      = 20.0f;
        out->saturation       = 1.20f;
        out->corner_radius    = classic ? 6.0f : 10.0f;
        out->light_r = classic ? 221 : 235;
        out->light_g = classic ? 216 : 230;
        out->light_b = classic ? 205 : 220;
        out->light_tint_alpha = classic ? 0.72f : 0.62f;
        out->dark_r  = classic ? 24 : 21;
        out->dark_g  = classic ? 22 : 20;
        out->dark_b  = classic ? 20 : 18;
        out->dark_tint_alpha  = classic ? 0.72f : 0.64f;
        break;
    case SL_BACKDROP_MATERIAL_HUD_WINDOW:
        out->blur_radius      = 26.0f;
        out->saturation       = 1.26f;
        out->corner_radius    = classic ? 8.0f : 14.0f;
        out->light_r = classic ? 244 : 250;
        out->light_g = classic ? 241 : 247;
        out->light_b = classic ? 234 : 242;
        out->light_tint_alpha = classic ? 0.62f : 0.52f;
        out->dark_r  = classic ? 40 : 35;
        out->dark_g  = classic ? 37 : 33;
        out->dark_b  = classic ? 33 : 30;
        out->dark_tint_alpha  = classic ? 0.62f : 0.54f;
        break;
    case SL_BACKDROP_MATERIAL_DOCK:
        out->blur_radius      = 26.0f;
        out->saturation       = 1.28f;
        out->corner_radius    = classic ? 6.0f : 16.0f;
        out->light_r = classic ? 233 : 245;
        out->light_g = classic ? 229 : 242;
        out->light_b = classic ? 220 : 236;
        out->light_tint_alpha = classic ? 0.62f : 0.48f;
        out->dark_r  = classic ? 34 : 28;
        out->dark_g  = classic ? 32 : 27;
        out->dark_b  = classic ? 29 : 25;
        out->dark_tint_alpha  = classic ? 0.62f : 0.52f;
        break;
    case SL_BACKDROP_MATERIAL_FULLSCREEN_UI:
        out->blur_radius      = 28.0f;
        out->saturation       = 1.20f;
        out->corner_radius    = 0.0f;
        out->light_r = 245; out->light_g = 242; out->light_b = 236;
        out->light_tint_alpha = 0.54f;
        out->dark_r  = 16;  out->dark_g  = 18;  out->dark_b  = 26;
        out->dark_tint_alpha  = 0.58f;
        break;
    case SL_BACKDROP_MATERIAL_NONE:
    default:
        break;
    }
}

float sl_backdrop_resolve_corner_radius(int32_t material, float corner_override,
                                        int titled, float scale)
{
    if (scale < 1.0f) scale = 1.0f;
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

void sl_shadow_get_margins(int focused, int custom, float std_dev,
                           int offset_x, int offset_y, float scale,
                           int32_t *out_l, int32_t *out_r,
                           int32_t *out_t, int32_t *out_b)
{
    if (scale < 1.0f) scale = 1.0f;
    int32_t amb_r = (int32_t)ceilf((focused ? 38.0f : 28.0f) * scale);
    int32_t ox = 0;
    int32_t oy = (int32_t)ceilf((focused ? 14.0f : 10.0f) * scale);
    if (custom) {
        if (std_dev <= 0.0f) {
            int32_t pad = (int32_t)ceilf(2.0f * scale);
            if (out_l) *out_l = pad;
            if (out_r) *out_r = pad;
            if (out_t) *out_t = pad;
            if (out_b) *out_b = pad;
            return;
        }
        int32_t cr = (int32_t)ceilf(std_dev * 2.2f * scale);
        int32_t min_r = (int32_t)ceilf(8.0f * scale);
        int32_t max_r = (int32_t)ceilf(48.0f * scale);
        if (cr < min_r) cr = min_r;
        if (cr > max_r) cr = max_r;
        amb_r = cr;
        ox = (int32_t)lroundf((float)offset_x * scale);
        oy = (int32_t)lroundf((float)offset_y * scale);
    }
    int32_t extra = (int32_t)ceilf(4.0f * scale);
    int32_t ml = amb_r + (ox < 0 ? -ox : 0) + extra;
    int32_t mr = amb_r + (ox > 0 ?  ox : 0) + extra;
    int32_t mt = amb_r + (oy < 0 ? -oy : 0) + extra;
    int32_t mb = amb_r + (oy > 0 ?  oy : 0) + extra;
    int32_t max_mt = (int32_t)ceilf(32.0f * scale);
    if (mt > max_mt && oy >= 0) mt = max_mt;
    if (out_l) *out_l = ml;
    if (out_r) *out_r = mr;
    if (out_t) *out_t = mt;
    if (out_b) *out_b = mb;
}

/* -------------------------------------------------------------------------
 * Helpers: SDF, clamping, BGRA blending
 * ------------------------------------------------------------------------- */

static inline sl_clip_rect_t sl_clip_intersect(sl_clip_rect_t a, sl_clip_rect_t b)
{
    sl_clip_rect_t c;
    c.x0 = a.x0 > b.x0 ? a.x0 : b.x0;
    c.y0 = a.y0 > b.y0 ? a.y0 : b.y0;
    c.x1 = a.x1 < b.x1 ? a.x1 : b.x1;
    c.y1 = a.y1 < b.y1 ? a.y1 : b.y1;
    return c;
}

static inline float sl_clampf(float v, float lo, float hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static inline uint8_t sl_clamp_u8_i(int v)
{
    if (v <= 0) return 0;
    if (v >= 255) return 255;
    return (uint8_t)v;
}

static inline float rounded_rect_sdf(float px, float py,
                                     float cx, float cy,
                                     float hw, float hh,
                                     float r)
{
    float qx = fabsf(px - cx) - (hw - r);
    float qy = fabsf(py - cy) - (hh - r);
    float ox = qx > 0.0f ? qx : 0.0f;
    float oy = qy > 0.0f ? qy : 0.0f;
    float outside = (ox > 0.0f && oy > 0.0f) ? sqrtf(ox * ox + oy * oy) : (ox + oy);
    float inside = (qx > qy ? qx : qy);
    if (inside > 0.0f) inside = 0.0f;
    return outside + inside - r;
}

/* Straight-alpha blend of (sr, sg, sb, sa_u8) over opaque BGRA dst. */
static inline uint32_t blend_straight_over_bgra(uint32_t dst,
                                                uint32_t sr, uint32_t sg, uint32_t sb,
                                                uint32_t sa)
{
    if (sa == 0)
        return dst;
    if (sa >= 255)
        return (255u << 24) | (sr << 16) | (sg << 8) | sb;
    uint32_t inv = 255u - sa;
    uint32_t db =  dst        & 0xffu;
    uint32_t dg = (dst >>  8) & 0xffu;
    uint32_t dr = (dst >> 16) & 0xffu;
    uint32_t ob  = ((sb * sa + db * inv + 128u) * 257u) >> 16;
    uint32_t og  = ((sg * sa + dg * inv + 128u) * 257u) >> 16;
    uint32_t or_ = ((sr * sa + dr * inv + 128u) * 257u) >> 16;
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
    int32_t  rx0, ry0, rw, rh;
    int32_t  dw, dh;
    int32_t  rad_half;
    uint8_t *buf_a;   /* 3 bytes per pixel (R, G, B) */
    uint8_t *buf_b;   /* 3 bytes per pixel (R, G, B) */
    size_t   cap;
} sl_backdrop_cache_entry_t;

static sl_backdrop_cache_entry_t g_bd_cache[SL_BACKDROP_CACHE_SLOTS];
static uint64_t g_bd_lru_clock = 1;
static int g_bd_blur_override = -1; /* -1 = read EDEN_BACKDROP_BLUR (default OFF) */

int sl_backdrop_blur_is_enabled(void)
{
    if (g_bd_blur_override >= 0)
        return g_bd_blur_override != 0;
    const char *env = getenv("EDEN_BACKDROP_BLUR");
    if (env != NULL && (strcmp(env, "1") == 0 ||
                        strcmp(env, "true") == 0 ||
                        strcmp(env, "yes") == 0 ||
                        strcmp(env, "on") == 0))
        return 1;
    return 0; /* OFF by default (performance-first EdenOS policy) */
}

void sl_backdrop_set_blur_enabled(int enabled)
{
    g_bd_blur_override = enabled ? 1 : 0;
    if (!enabled) {
        for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
            free(g_bd_cache[i].buf_a);
            free(g_bd_cache[i].buf_b);
            memset(&g_bd_cache[i], 0, sizeof(g_bd_cache[i]));
        }
    }
}

size_t sl_backdrop_blur_buffer_bytes(void)
{
    size_t total = 0;
    for (int i = 0; i < SL_BACKDROP_CACHE_SLOTS; i++) {
        if (g_bd_cache[i].buf_a != NULL)
            total += g_bd_cache[i].cap;
        if (g_bd_cache[i].buf_b != NULL)
            total += g_bd_cache[i].cap;
    }
    return total;
}

static sl_backdrop_cache_entry_t *bd_cache_acquire(uint32_t key, size_t need_bytes)
{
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
            if (na != NULL) e->buf_a = na;
            if (nb != NULL) e->buf_b = nb;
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
static uint64_t hash_fb_roi(const uint8_t *base, uint32_t stride,
                            int32_t rx0, int32_t ry0, int32_t rx1, int32_t ry1,
                            int32_t rad_half)
{
    uint64_t h = 14695981039346656037ULL;
    h ^= (uint64_t)(uint32_t)rx0; h *= 1099511628211ULL;
    h ^= (uint64_t)(uint32_t)ry0; h *= 1099511628211ULL;
    h ^= (uint64_t)(uint32_t)rx1; h *= 1099511628211ULL;
    h ^= (uint64_t)(uint32_t)ry1; h *= 1099511628211ULL;
    h ^= (uint64_t)(uint32_t)rad_half; h *= 1099511628211ULL;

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
static void downsample_4x_rgb(const uint8_t *base, uint32_t stride,
                              int32_t rx0, int32_t ry0, int32_t rx1, int32_t ry1,
                              uint8_t *dst, int32_t dw, int32_t dh)
{
    int32_t max_x = rx1 - 1;
    int32_t max_y = ry1 - 1;
    for (int32_t dy = 0; dy < dh; dy++) {
        int32_t sy0 = ry0 + dy * 4;
        int32_t sy1 = sy0 + 1 <= max_y ? sy0 + 1 : max_y;
        int32_t sy2 = sy0 + 2 <= max_y ? sy0 + 2 : max_y;
        int32_t sy3 = sy0 + 3 <= max_y ? sy0 + 3 : max_y;
        const uint32_t *rows[4] = {
            (const uint32_t *)(base + (size_t)sy0 * stride),
            (const uint32_t *)(base + (size_t)sy1 * stride),
            (const uint32_t *)(base + (size_t)sy2 * stride),
            (const uint32_t *)(base + (size_t)sy3 * stride)
        };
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
                r += ((p0 >> 16) & 0xffu) + ((p1 >> 16) & 0xffu) +
                     ((p2 >> 16) & 0xffu) + ((p3 >> 16) & 0xffu);
                g += ((p0 >>  8) & 0xffu) + ((p1 >>  8) & 0xffu) +
                     ((p2 >>  8) & 0xffu) + ((p3 >>  8) & 0xffu);
                b += ( p0        & 0xffu) + ( p1        & 0xffu) +
                     ( p2        & 0xffu) + ( p3        & 0xffu);
            }
            out[0] = (uint8_t)((r + 8u) >> 4);
            out[1] = (uint8_t)((g + 8u) >> 4);
            out[2] = (uint8_t)((b + 8u) >> 4);
            out += 3;
        }
    }
}

/* O(1)-per-pixel edge-clamped separable horizontal box blur pass. */
static void box_blur_h_rgb(const uint8_t *src, uint8_t *dst,
                           int32_t w, int32_t h, int32_t rad)
{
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
            sr += p[0]; sg += p[1]; sb += p[2];
        }
        for (int32_t x = 0; x < w; x++) {
            uint8_t *o = drow + (size_t)x * 3;
            o[0] = (uint8_t)((sr * inv + 32768u) >> 16);
            o[1] = (uint8_t)((sg * inv + 32768u) >> 16);
            o[2] = (uint8_t)((sb * inv + 32768u) >> 16);
            int32_t x_add = x + rad + 1;
            if (x_add >= w) x_add = w - 1;
            int32_t x_sub = x - rad;
            if (x_sub < 0) x_sub = 0;
            const uint8_t *pa = srow + (size_t)x_add * 3;
            const uint8_t *ps = srow + (size_t)x_sub * 3;
            sr += pa[0] - ps[0];
            sg += pa[1] - ps[1];
            sb += pa[2] - ps[2];
        }
    }
}

/* O(1)-per-pixel edge-clamped separable vertical box blur pass. */
static void box_blur_v_rgb(const uint8_t *src, uint8_t *dst,
                           int32_t w, int32_t h, int32_t rad)
{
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
            sr += pk[0]; sg += pk[1]; sb += pk[2];
        }
        for (int32_t y = 0; y < h; y++) {
            uint8_t *o = dst + (size_t)y * row_bytes + xoff;
            o[0] = (uint8_t)((sr * inv + 32768u) >> 16);
            o[1] = (uint8_t)((sg * inv + 32768u) >> 16);
            o[2] = (uint8_t)((sb * inv + 32768u) >> 16);
            int32_t y_add = y + rad + 1;
            if (y_add >= h) y_add = h - 1;
            int32_t y_sub = y - rad;
            if (y_sub < 0) y_sub = 0;
            const uint8_t *pa = src + (size_t)y_add * row_bytes + xoff;
            const uint8_t *ps = src + (size_t)y_sub * row_bytes + xoff;
            sr += pa[0] - ps[0];
            sg += pa[1] - ps[1];
            sb += pa[2] - ps[2];
        }
    }
}

void sl_backdrop_apply_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                            uint32_t stride, sl_clip_rect_t dirty,
                            uint32_t cache_key,
                            int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                            int32_t material, int dark_mode,
                            float blur_radius_override,
                            float corner_radius,
                            float tint_opacity_override,
                            float window_alpha,
                            float scale)
{
    if (base == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.0f)
        return;
    if (material <= SL_BACKDROP_MATERIAL_NONE || material > SL_BACKDROP_MATERIAL_FULLSCREEN_UI)
        return;

    sl_clip_rect_t screen = { 0, 0, (int32_t)fb_w, (int32_t)fb_h };
    sl_clip_rect_t wrect = { wx, wy, wx + ww, wy + wh };
    sl_clip_rect_t vis = sl_clip_intersect(sl_clip_intersect(dirty, wrect), screen);
    if (vis.x0 >= vis.x1 || vis.y0 >= vis.y1)
        return;

    sl_backdrop_preset_t preset;
    sl_backdrop_get_preset(material, &preset);
    if (scale < 1.0f) scale = 1.0f;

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
                ? 0.98f : (dark_mode ? 0.95f : 0.96f);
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
        if (cr < 0.0f) cr = 0.0f;
        if (cr > hw) cr = hw;
        if (cr > hh) cr = hh;
        int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;

        for (int32_t py = vis.y0; py < vis.y1; py++) {
            int in_y_corner = (cr_band > 0) &&
                              ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);
            uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
            for (int32_t px = vis.x0; px < vis.x1; px++) {
                uint32_t pa = a_u8;
                if (in_y_corner &&
                    ((px - wx) < cr_band || (wx + ww - 1 - px) < cr_band)) {
                    float d = rounded_rect_sdf((float)px + 0.5f, (float)py + 0.5f,
                                               cx, cy, hw, hh, cr);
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
    if (rad_qtr < 1) rad_qtr = 1;
    if (rad_qtr > 20) rad_qtr = 20;

    int32_t pad = (int32_t)ceilf(blur_r * 1.5f);
    if (pad < 8) pad = 8;
    if (pad > 72) pad = 72;

    /* Padded source ROI clamped strictly to framebuffer (zero edge bleed). */
    int32_t rx0 = vis.x0 - pad; if (rx0 < 0) rx0 = 0;
    int32_t ry0 = vis.y0 - pad; if (ry0 < 0) ry0 = 0;
    int32_t rx1 = vis.x1 + pad; if (rx1 > (int32_t)fb_w) rx1 = (int32_t)fb_w;
    int32_t ry1 = vis.y1 + pad; if (ry1 > (int32_t)fb_h) ry1 = (int32_t)fb_h;
    int32_t rw = rx1 - rx0;
    int32_t rh = ry1 - ry0;
    if (rw <= 0 || rh <= 0)
        return;

    int32_t dw = (rw + 3) / 4;
    int32_t dh = (rh + 3) / 4;
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    size_t need = (size_t)dw * (size_t)dh * 3;
    sl_backdrop_cache_entry_t *ce = bd_cache_acquire(cache_key, need);
    if (ce == NULL)
        return;

    uint64_t h = hash_fb_roi(base, stride, rx0, ry0, rx1, ry1, rad_qtr);
    int cache_hit = (cache_key != 0 &&
                     ce->src_hash == h &&
                     ce->rx0 == rx0 && ce->ry0 == ry0 &&
                     ce->rw == rw && ce->rh == rh &&
                     ce->dw == dw && ce->dh == dh &&
                     ce->rad_half == rad_qtr);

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
        ce->rx0 = rx0; ce->ry0 = ry0;
        ce->rw = rw; ce->rh = rh;
        ce->dw = dw; ce->dh = dh;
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
    if (cr < 0.0f) cr = 0.0f;
    if (cr > hw) cr = hw;
    if (cr > hh) cr = hh;
    int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;

    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    int32_t win_a_u8 = (int32_t)lroundf(win_a * 255.0f);

    /* Bilinear upsample (4x) + vibrancy saturation + warm Harmony tint + AA SDF clip. */
    for (int32_t py = vis.y0; py < vis.y1; py++) {
        float fy = (float)(py - ry0) * 0.25f - 0.375f;
        if (fy < 0.0f) fy = 0.0f;
        if (fy > (float)(dh - 1)) fy = (float)(dh - 1);
        int32_t iy0 = (int32_t)fy;
        int32_t iy1 = (iy0 + 1 < dh) ? (iy0 + 1) : (dh - 1);
        float wy_f = fy - (float)iy0;
        int32_t wy_i = (int32_t)lroundf(wy_f * 256.0f);
        int32_t wy_inv = 256 - wy_i;

        const uint8_t *br0 = blurred + (size_t)iy0 * (size_t)dw * 3;
        const uint8_t *br1 = blurred + (size_t)iy1 * (size_t)dw * 3;
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);

        int in_y_corner = (cr_band > 0) &&
            ((py - wy) < cr_band || (wy + wh - 1 - py) < cr_band);

        for (int32_t px = vis.x0; px < vis.x1; px++) {
            int32_t eff_a = win_a_u8;
            if (in_y_corner &&
                ((px - wx) < cr_band || (wx + ww - 1 - px) < cr_band)) {
                float d = rounded_rect_sdf((float)px + 0.5f, (float)py + 0.5f,
                                           cx, cy, hw, hh, cr);
                float cov = sl_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f)
                    continue;
                eff_a = (int32_t)lroundf(cov * win_a * 255.0f);
                if (eff_a <= 0)
                    continue;
            }

            float fx = (float)(px - rx0) * 0.25f - 0.375f;
            if (fx < 0.0f) fx = 0.0f;
            if (fx > (float)(dw - 1)) fx = (float)(dw - 1);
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
            uint32_t og  = (uint32_t)sl_clamp_u8_i((int)lroundf(g * inv_tint + tg * tint_a));
            uint32_t ob  = (uint32_t)sl_clamp_u8_i((int)lroundf(b * inv_tint + tb * tint_a));

            if (eff_a >= 255) {
                drow[px] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
            } else {
                drow[px] = blend_straight_over_bgra(drow[px], or_, og, ob, (uint32_t)eff_a);
            }
        }
    }
}

/* -------------------------------------------------------------------------
 * Two-Layer Soft Window Drop Shadow (Wide Ambient + Tight Contact)
 * Precomputed Gaussian falloff LUT; masked strictly outside window contour.
 * ------------------------------------------------------------------------- */

#define SL_SH_LUT_SIZE 256
static float g_sh_gauss_lut[SL_SH_LUT_SIZE];
static int   g_sh_lut_ready = 0;

static void ensure_shadow_lut(void)
{
    if (g_sh_lut_ready)
        return;
    for (int i = 0; i < SL_SH_LUT_SIZE; i++) {
        float t = (float)i / (float)(SL_SH_LUT_SIZE - 1); /* 0..1 */
        /* Smooth Gaussian tail with C1 cubic fade reaching 0 cleanly at t=1. */
        float g = expf(-3.8f * t * t);
        float fade = 1.0f;
        if (t > 0.72f) {
            float u = (1.0f - t) / 0.28f;
            fade = u * u * (3.0f - 2.0f * u);
        }
        g_sh_gauss_lut[i] = g * fade;
    }
    g_sh_lut_ready = 1;
}

static inline float sample_shadow_falloff(float dist, float radius)
{
    if (dist <= 0.0f) return 1.0f;
    if (dist >= radius || radius <= 0.0f) return 0.0f;
    float u = (dist / radius) * (float)(SL_SH_LUT_SIZE - 1);
    int idx = (int)u;
    if (idx >= SL_SH_LUT_SIZE - 1) return 0.0f;
    float frac = u - (float)idx;
    return g_sh_gauss_lut[idx] * (1.0f - frac) + g_sh_gauss_lut[idx + 1] * frac;
}

void sl_draw_two_layer_shadow_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                                   uint32_t stride, sl_clip_rect_t dirty,
                                   int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                                   float corner_radius,
                                   const sl_shadow_params_t *params,
                                   float window_alpha,
                                   float scale)
{
    if (base == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.01f)
        return;
    ensure_shadow_lut();
    if (scale < 1.0f) scale = 1.0f;

    int focused = (params != NULL) ? params->focused : 1;
    int custom  = (params != NULL) ? params->custom  : 0;

    float amb_r = (focused ? 38.0f : 28.0f) * scale;
    float amb_ox = 0.0f;
    float amb_oy = (focused ? 14.0f : 10.0f) * scale;
    float amb_a = focused ? 0.30f : 0.15f;

    float con_r = (focused ? 9.0f : 6.5f) * scale;
    float con_ox = 0.0f;
    float con_oy = (focused ? 3.0f : 2.0f) * scale;
    float con_a = focused ? 0.20f : 0.11f;

    if (custom) {
        if (params->std_dev <= 0.0f || params->density <= 0.0f)
            return;
        float sd = sl_clampf(params->std_dev, 2.0f, 32.0f);
        float dens = sl_clampf(params->density, 0.0f, 1.0f);
        amb_r  = sl_clampf(sd * 2.1f, 8.0f, 46.0f) * scale;
        amb_ox = (float)params->offset_x * scale;
        amb_oy = (float)params->offset_y * scale;
        amb_a  = dens * 0.34f;
        con_r  = sl_clampf(sd * 0.55f, 3.0f, 14.0f) * scale;
        con_ox = (float)params->offset_x * 0.25f * scale;
        con_oy = (float)params->offset_y * 0.25f * scale;
        con_a  = dens * 0.22f;
    }

    int32_t pad_l = (int32_t)ceilf(amb_r + (amb_ox < 0 ? -amb_ox : 0)) + 2;
    int32_t pad_r = (int32_t)ceilf(amb_r + (amb_ox > 0 ?  amb_ox : 0)) + 2;
    int32_t pad_t = (int32_t)ceilf(amb_r + (amb_oy < 0 ? -amb_oy : 0)) + 2;
    int32_t pad_b = (int32_t)ceilf(amb_r + (amb_oy > 0 ?  amb_oy : 0)) + 2;

    sl_clip_rect_t screen = { 0, 0, (int32_t)fb_w, (int32_t)fb_h };
    sl_clip_rect_t sbox = { wx - pad_l, wy - pad_t, wx + ww + pad_r, wy + wh + pad_b };
    sl_clip_rect_t vis = sl_clip_intersect(sl_clip_intersect(dirty, sbox), screen);
    if (vis.x0 >= vis.x1 || vis.y0 >= vis.y1)
        return;

    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float cx = (float)wx + hw;
    float cy = (float)wy + hh;
    float cr = sl_clampf(corner_radius, 0.0f, hw < hh ? hw : hh);

    /* Slight inset for ambient shadow source rect so top/side edges stay airy. */
    float inset = 2.0f * scale;
    float amb_hw = hw > inset ? (hw - inset) : hw;
    float amb_hh = hh > inset ? (hh - inset) : hh;
    float amb_cr = cr > inset ? (cr - inset) : cr;
    float amb_cx = cx + amb_ox;
    float amb_cy = cy + amb_oy;

    float con_cx = cx + con_ox;
    float con_cy = cy + con_oy;

    /* Interior skip bounds (strictly inside window's opaque/rounded body). */
    int32_t cr_i = (int32_t)ceilf(cr) + 2;
    int32_t skip_x0 = wx + cr_i;
    int32_t skip_x1 = wx + ww - cr_i;
    int32_t skip_y0 = wy + cr_i;
    int32_t skip_y1 = wy + wh - cr_i;
    int can_skip_interior = (skip_x1 > skip_x0 + 4 && skip_y1 > skip_y0 + 4);

    float win_a = sl_clampf(window_alpha, 0.0f, 1.0f);
    float inv_amb_r = (amb_r > 0.0f) ? ((float)(SL_SH_LUT_SIZE - 1) / amb_r) : 0.0f;
    float inv_con_r = (con_r > 0.0f) ? ((float)(SL_SH_LUT_SIZE - 1) / con_r) : 0.0f;
    int32_t con_pad = (int32_t)ceilf(con_r) + 1;
    int32_t con_x0 = wx + (int32_t)con_ox - con_pad;
    int32_t con_x1 = wx + ww + (int32_t)con_ox + con_pad;
    int32_t con_y0 = wy + (int32_t)con_oy - con_pad;
    int32_t con_y1 = wy + wh + (int32_t)con_oy + con_pad;
    /* Straight-edge interior skip: between corner bands we can skip all the way to wx+2..wx+ww-2 */
    int32_t mid_skip_x0 = wx + 2;
    int32_t mid_skip_x1 = wx + ww - 2;
    int can_mid_skip = (mid_skip_x1 > mid_skip_x0 + 4 && skip_y1 > skip_y0 + 4);

    for (int32_t py = vis.y0; py < vis.y1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        float fpy = (float)py + 0.5f;
        int row_in_mid = can_mid_skip && (py >= skip_y0 && py < skip_y1);
        int row_in_win = (py >= wy - 1 && py <= wy + wh);
        int row_in_con = (py >= con_y0 && py <= con_y1);

        for (int32_t px = vis.x0; px < vis.x1; px++) {
            if (row_in_mid && px >= mid_skip_x0 && px < mid_skip_x1) {
                px = mid_skip_x1 - 1;
                continue;
            }
            float fpx = (float)px + 0.5f;

            /* Mask out interior of the window so frosted glass is never muddied. */
            float outer_mask = 1.0f;
            if (row_in_win && px >= wx - 1 && px <= wx + ww) {
                float d_win = rounded_rect_sdf(fpx, fpy, cx, cy, hw, hh, cr);
                if (d_win <= -0.5f)
                    continue;
                if (d_win < 0.5f)
                    outer_mask = d_win + 0.5f;
            }

            float d_amb = rounded_rect_sdf(fpx, fpy, amb_cx, amb_cy, amb_hw, amb_hh, amb_cr);
            float a1 = 0.0f;
            if (d_amb < amb_r) {
                if (d_amb <= 0.0f) {
                    a1 = amb_a;
                } else {
                    float u = d_amb * inv_amb_r;
                    int idx = (int)u;
                    if (idx < SL_SH_LUT_SIZE - 1) {
                        float frac = u - (float)idx;
                        a1 = amb_a * (g_sh_gauss_lut[idx] + frac * (g_sh_gauss_lut[idx + 1] - g_sh_gauss_lut[idx]));
                    }
                }
            }

            float a2 = 0.0f;
            if (row_in_con && px >= con_x0 && px <= con_x1) {
                float d_con = rounded_rect_sdf(fpx, fpy, con_cx, con_cy, hw, hh, cr);
                if (d_con < con_r) {
                    if (d_con <= 0.0f) {
                        a2 = con_a;
                    } else {
                        float u = d_con * inv_con_r;
                        int idx = (int)u;
                        if (idx < SL_SH_LUT_SIZE - 1) {
                            float frac = u - (float)idx;
                            a2 = con_a * (g_sh_gauss_lut[idx] + frac * (g_sh_gauss_lut[idx + 1] - g_sh_gauss_lut[idx]));
                        }
                    }
                }
            }

            float a_tot = (a1 + a2 - a1 * a2) * outer_mask * win_a;
            if (a_tot <= 0.002f)
                continue;

            uint32_t sa = (uint32_t)(a_tot * 255.0f + 0.5f);
            if (sa == 0) continue;
            if (sa > 255) sa = 255;
            uint32_t inv = 255u - sa;
            uint32_t dst = drow[px];
            uint32_t db = ((( dst        & 0xffu) * inv + 128u) * 257u) >> 16;
            uint32_t dg = ((((dst >>  8) & 0xffu) * inv + 128u) * 257u) >> 16;
            uint32_t dr = ((((dst >> 16) & 0xffu) * inv + 128u) * 257u) >> 16;
            drow[px] = (255u << 24) | (dr << 16) | (dg << 8) | db;
        }
    }
}

/* -------------------------------------------------------------------------
 * Premultiplied-safe BGRA IOSurface blitter with AA SDF rounded corners
 * and optional top-crop (e.g. 32pt NSThemeFrame client titlebar suppression).
 * ------------------------------------------------------------------------- */

void sl_blit_iosurface_rounded_cropped_bgra(uint8_t *dst_base, uint32_t dst_stride,
                                            sl_clip_rect_t clip,
                                            int32_t rx0, int32_t ry0,
                                            int32_t rw, int32_t rh,
                                            IOSurfaceRef src, float opacity,
                                            float corner_radius,
                                            int clip_top_corners,
                                            int clip_bottom_corners,
                                            int32_t crop_top_px,
                                            int32_t crop_bottom_px)
{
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
        if (src_y0 >= sh) src_y0 = sh - 1;
    }
    size_t src_y_bot = 0;
    if (crop_bottom_px > 0) {
        src_y_bot = (size_t)(((int64_t)crop_bottom_px * (int64_t)sh + rh / 2) / rh);
        if (src_y0 + src_y_bot >= sh) src_y_bot = (sh > src_y0 + 1) ? (sh - src_y0 - 1) : 0;
    }

    float hw = (float)rw * 0.5f;
    float hh = (float)rh * 0.5f;
    float cx = (float)rx0 + hw;
    float cy = (float)ry0 + hh;
    float cr = sl_clampf(corner_radius, 0.0f, hw < hh ? hw : hh);
    int32_t cr_band = (cr > 0.5f) ? ((int32_t)ceilf(cr) + 2) : 0;

    float op = sl_clampf(opacity, 0.0f, 1.0f);
    uint32_t op_u8 = (uint32_t)(op * 255.0f + 0.5f);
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
        if (sy >= sh) sy = sh - 1;
        const uint32_t *srow = (const uint32_t *)(src_base + sy * sbpr);
        uint32_t *drow = (uint32_t *)(dst_base + (size_t)y * dst_stride);

        int in_top_band = clip_top_corners && cr_band > 0 && (y - ry0) < cr_band;
        int in_bot_band = clip_bottom_corners && cr_band > 0 && (ry0 + rh - 1 - y) < cr_band;
        int in_y_corner = in_top_band || in_bot_band;

        if (!in_y_corner && op_u8 >= 255u && is_1to1_x) {
            const uint32_t *srow_x = srow + (clip.x0 - rx0);
            uint32_t *drow_x = drow + clip.x0;
            int32_t n = clip.x1 - clip.x0;
            for (int32_t i = 0; i < n; i++) {
                uint32_t spx = srow_x[i];
                uint32_t sa = spx >> 24;
                if (sa == 255u) {
                    drow_x[i] = spx;
                } else if (sa != 0u) {
                    uint32_t inv = 255u - sa;
                    uint32_t dst = drow_x[i];
                    uint32_t ob = (spx & 0xffu) + ((((dst & 0xffu) * inv + 128u) * 257u) >> 16);
                    uint32_t og = ((spx >> 8) & 0xffu) + (((((dst >> 8) & 0xffu) * inv + 128u) * 257u) >> 16);
                    uint32_t or_ = ((spx >> 16) & 0xffu) + (((((dst >> 16) & 0xffu) * inv + 128u) * 257u) >> 16);
                    if (ob > 255u) ob = 255u;
                    if (og > 255u) og = 255u;
                    if (or_ > 255u) or_ = 255u;
                    drow_x[i] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
                }
            }
            continue;
        }

        uint64_t sx_step = ((uint64_t)sw << 16) / (uint64_t)rw;
        uint64_t sx_acc = (uint64_t)(clip.x0 - rx0) * sx_step;
        for (int32_t x = clip.x0; x < clip.x1; x++, sx_acc += sx_step) {
            uint32_t mask_u8 = op_u8;
            if (in_y_corner &&
                ((x - rx0) < cr_band || (rx0 + rw - 1 - x) < cr_band)) {
                float d = rounded_rect_sdf((float)x + 0.5f, (float)y + 0.5f,
                                           cx, cy, hw, hh, cr);
                float cov = sl_clampf(0.5f - d, 0.0f, 1.0f);
                if (cov <= 0.002f)
                    continue;
                mask_u8 = (uint32_t)(cov * op * 255.0f + 0.5f);
                if (mask_u8 == 0)
                    continue;
            }

            size_t sx = is_1to1_x ? (size_t)(x - rx0) : (size_t)(sx_acc >> 16);
            if (sx >= sw) sx = sw - 1;
            uint32_t spx = srow[sx];
            uint32_t sa = (spx >> 24) & 0xffu;
            if (sa == 0)
                continue;

            /* Source is premultiplied BGRA (CoreGraphics kCGImageAlphaPremultipliedFirst).
             * Scale premultiplied channels by mask_u8/255, then SrcOver onto dst. */
            uint32_t sb =  spx        & 0xffu;
            uint32_t sg = (spx >>  8) & 0xffu;
            uint32_t sr = (spx >> 16) & 0xffu;
            if (mask_u8 < 255u) {
                sb = ((sb * mask_u8 + 128u) * 257u) >> 16;
                sg = ((sg * mask_u8 + 128u) * 257u) >> 16;
                sr = ((sr * mask_u8 + 128u) * 257u) >> 16;
                sa = ((sa * mask_u8 + 128u) * 257u) >> 16;
            }
            if (sa == 0)
                continue;
            if (sa >= 255u) {
                drow[x] = (255u << 24) | (sr << 16) | (sg << 8) | sb;
            } else {
                uint32_t inv = 255u - sa;
                uint32_t dst = drow[x];
                uint32_t db =  dst        & 0xffu;
                uint32_t dg = (dst >>  8) & 0xffu;
                uint32_t dr = (dst >> 16) & 0xffu;
                uint32_t ob = sb + (((db * inv + 128u) * 257u) >> 16);
                uint32_t og = sg + (((dg * inv + 128u) * 257u) >> 16);
                uint32_t or_ = sr + (((dr * inv + 128u) * 257u) >> 16);
                if (ob > 255u) ob = 255u;
                if (og > 255u) og = 255u;
                if (or_ > 255u) or_ = 255u;
                drow[x] = (255u << 24) | (or_ << 16) | (og << 8) | ob;
            }
        }
    }

    IOSurfaceUnlock(src, kIOSurfaceLockReadOnly, NULL);
}

void sl_blit_iosurface_rounded_bgra(uint8_t *dst_base, uint32_t dst_stride,
                                    sl_clip_rect_t clip,
                                    int32_t rx0, int32_t ry0,
                                    int32_t rw, int32_t rh,
                                    IOSurfaceRef src, float opacity,
                                    float corner_radius,
                                    int clip_top_corners,
                                    int clip_bottom_corners)
{
    sl_blit_iosurface_rounded_cropped_bgra(dst_base, dst_stride, clip,
                                           rx0, ry0, rw, rh, src, opacity,
                                           corner_radius, clip_top_corners,
                                           clip_bottom_corners, 0, 0);
}

/* -------------------------------------------------------------------------
 * Crisp 1px Specular Inner Rim & Subtle Outer Hairline
 * ------------------------------------------------------------------------- */

void sl_draw_specular_rim_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h,
                               uint32_t stride, sl_clip_rect_t dirty,
                               int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                               float corner_radius,
                               int dark_mode, int focused,
                               float window_alpha,
                               float scale)
{
    if (base == NULL || ww <= 2 || wh <= 2 || window_alpha <= 0.01f)
        return;
    if (scale < 1.0f) scale = 1.0f;

    /* Physical hairline width: 1px at 1x, 1.5px crisp Retina hairline at 2x */
    float rim_w = (scale >= 1.5f) ? 1.5f : 1.0f;
    int32_t rpad = (int32_t)ceilf(rim_w) + 2;

    sl_clip_rect_t screen = { 0, 0, (int32_t)fb_w, (int32_t)fb_h };
    sl_clip_rect_t rbox = { wx - rpad, wy - rpad, wx + ww + rpad, wy + wh + rpad };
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
    float inner_top_a  = sl_clampf((dark_mode ? (focused ? 0.34f : 0.20f) : (focused ? 0.72f : 0.48f)) * hc_boost, 0.0f, 0.92f);
    float inner_side_a = sl_clampf((dark_mode ? (focused ? 0.18f : 0.11f) : (focused ? 0.42f : 0.28f)) * hc_boost, 0.0f, 0.75f);
    float outer_a      = sl_clampf((dark_mode ? (focused ? 0.46f : 0.30f) : (focused ? 0.18f : 0.12f)) * hc_boost, 0.0f, 0.80f);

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
    float out_half   = 0.75f * rim_w;
    float inv_out_half = 1.0f / out_half;
    float in_center  = -0.55f * rim_w;
    float in_half    = 0.85f * rim_w;
    float inv_in_half = 1.0f / in_half;
    float out_scale  = outer_a * win_a * 255.0f;

    for (int32_t py = vis.y0; py < vis.y1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride);
        float fpy = (float)py + 0.5f;
        int32_t sx0 = 0, sx1 = 0;
        if (py >= straight_y0 && py < straight_y1 && skip_x1_st > skip_x0_st + 2) {
            sx0 = skip_x0_st; sx1 = skip_x1_st;
        } else if (py >= skip_y0 && py < skip_y1 && skip_x1_cr > skip_x0_cr + 2) {
            sx0 = skip_x0_cr; sx1 = skip_x1_cr;
        }

        /* Smoothly weight top sheen vs side/bottom rim. */
        float dy_top = (float)(py - wy);
        float top_w = (dy_top <= 0.0f) ? 1.0f : sl_clampf(1.0f - dy_top * inv_top_grad_h, 0.0f, 1.0f);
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
