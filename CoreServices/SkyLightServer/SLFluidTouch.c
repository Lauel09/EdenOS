/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * SLFluidTouch.c -- Parameter-driven FluidTouch optical glass pipeline for
 * SkyLightServer. Implements squircle SDF, quarter-circle bevel refraction,
 * multi-LOD mip blur sampling, 7-tap spectral dispersion, blur-fill, edge
 * bleed, face luma compression + affine color matrix, polynomial ring shadow,
 * opposing-lobe key/fill specular highlight, holding-tone, and clamp limit.
 */

#include "SLFluidTouch.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static const float kFTEpsilon = 0.00010001659393310547f;

/* Supercircle / squircle SDF constants */
static const float kFTSquircleA = 1.5286649465560913f;
static const float kFTSquircleB = 0.5286650061607361f;
static const float kFTSquircleP4 = 0.9260540008544922f;
static const float kFTSquircleP3 = 3.1560099124908447f;
static const float kFTSquircleP2 = 3.6412200927734375f;
static const float kFTSquircleP1 = 1.268030047416687f;
static const float kFTSquircleP0 = 0.2685309946537018f;
static const float kFTSquircleE2A = 0.6541655659675598f;
static const float kFTSquircleE2B = 0.3458344340324402f;

/* Luma & highlight constants */
static const float kFTFaceLumaR = 0.212646484375f;
static const float kFTFaceLumaG = 0.71533203125f;
static const float kFTFaceLumaB = 0.07220458984375f;
static const float kFTBleedLumaR = 0.2125244140625f;
static const float kFTBleedLumaG = 0.71533203125f;
static const float kFTBleedLumaB = 0.07208251953125f;
static const float kFTHighlightComp = 0.300048828125f;

static inline float ft_clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float ft_saturate(float v) {
    return ft_clampf(v, 0.0f, 1.0f);
}

static inline float ft_mix(float a, float b, float t) {
    return a + (b - a) * t;
}

float sl_fluid_touch_bevel(float t) {
    float tc = ft_saturate(t);
    float inner = tc * (2.0f - tc);
    return 1.0f - sqrtf(inner > 0.0f ? inner : 0.0f);
}

float sl_fluid_touch_poly_tail(float x, float scale) {
    float z = ft_clampf(scale * x, -2.0f, 2.0f);
    float z2 = z * z;
    return 0.5f + z * (-0.560546875f +
                       z2 * (0.168212890625f +
                             z2 * (-0.034454345703125f + z2 * 0.0029544830322265625f)));
}

void sl_fluid_touch_squircle_sdf(float px, float py, float half_w, float half_h, float radius,
                                 float corner_weight, float *out_d, float *out_nx, float *out_ny) {
    float ax = fabsf(px);
    float ay = fabsf(py);
    float sx = (px < 0.0f) ? -1.0f : 1.0f;
    float sy = (py < 0.0f) ? -1.0f : 1.0f;

    float k = radius;
    float max_k = (half_w < half_h) ? half_w : half_h;
    if (k > max_k)
        k = max_k;
    if (k < 0.5f) {
        float qx = ax - half_w;
        float qy = ay - half_h;
        float ox = qx > 0.0f ? qx : 0.0f;
        float oy = qy > 0.0f ? qy : 0.0f;
        float m = qx > qy ? qx : qy;
        float d = sqrtf(ox * ox + oy * oy) + (m < 0.0f ? m : 0.0f);
        float nx = 0.0f, ny = 0.0f;
        if (ox > 0.0f || oy > 0.0f) {
            float l = sqrtf(ox * ox + oy * oy);
            nx = (ox / l) * sx;
            ny = (oy / l) * sy;
        } else if (qx > qy) {
            nx = sx;
        } else {
            ny = sy;
        }
        *out_d = d;
        *out_nx = nx;
        *out_ny = ny;
        return;
    }

    float cw = ft_saturate(corner_weight);
    float m = k * (kFTSquircleA - kFTSquircleB * cw);
    if (m > max_k)
        m = max_k;

    float qx = ax - half_w + m;
    float qy = ay - half_h + m;

    float c = kFTSquircleA * k;
    float ux = (ax - half_w + c) / c;
    float uy = (ay - half_h + c) / c;
    if (ux < 0.0f)
        ux = 0.0f;
    if (uy < 0.0f)
        uy = 0.0f;

    float len = sqrtf(ux * ux + uy * uy);
    float max_u = (ux > uy) ? ux : uy;
    float min_u = (ux < uy) ? ux : uy;
    float r = (max_u > kFTEpsilon) ? ft_saturate(min_u / max_u) : 0.0f;

    float poly = kFTSquircleP0 +
                 r * (kFTSquircleP1 +
                      r * (-kFTSquircleP2 + r * (kFTSquircleP3 - r * kFTSquircleP4)));
    float denom = 1.0f - r * r * ft_saturate(len) * poly;
    if (denom < kFTEpsilon)
        denom = kFTEpsilon;
    float est1 = (len + 1.0f) - (1.0f / denom);

    float vx = kFTSquircleA * ux - kFTSquircleB;
    float vy = kFTSquircleA * uy - kFTSquircleB;
    if (vx < 0.0f)
        vx = 0.0f;
    if (vy < 0.0f)
        vy = 0.0f;
    float est2 = kFTSquircleE2A * sqrtf(vx * vx + vy * vy) + kFTSquircleE2B;

    float L = ft_mix(est1, est2, cw);
    float max_q = (qx > qy) ? qx : qy;
    float d;
    if (qx > 0.0f && qy > 0.0f) {
        d = m * (L - 1.0f);
    } else {
        float ox = qx > 0.0f ? qx : 0.0f;
        float oy = qy > 0.0f ? qy : 0.0f;
        d = sqrtf(ox * ox + oy * oy) + (max_q < 0.0f ? max_q : 0.0f) - m;
    }

    float dx = qx > 0.0f ? qx : 0.0f;
    float dy = qy > 0.0f ? qy : 0.0f;
    float nx, ny;
    if (dx > 0.0f || dy > 0.0f) {
        float dl = sqrtf(dx * dx + dy * dy);
        nx = (dx / dl) * sx;
        ny = (dy / dl) * sy;
    } else if (qx > qy) {
        nx = sx;
        ny = 0.0f;
    } else {
        nx = 0.0f;
        ny = sy;
    }
    *out_d = d;
    *out_nx = nx;
    *out_ny = ny;
}

/* 4-level ROI mipmap pyramid for fast trilinear LOD sampling on CPU. */
#define FT_MIP_LEVELS 5

typedef struct ft_mip_pyramid {
    int32_t w[FT_MIP_LEVELS];
    int32_t h[FT_MIP_LEVELS];
    float *rgb[FT_MIP_LEVELS]; /* tightly packed RGB in [0, 1] */
    int levels;
} ft_mip_pyramid_t;

static void ft_mip_free(ft_mip_pyramid_t *pyr) {
    for (int i = 0; i < FT_MIP_LEVELS; i++) {
        free(pyr->rgb[i]);
        pyr->rgb[i] = NULL;
    }
    pyr->levels = 0;
}

typedef struct ft_mip_scratch {
    float *rgb[FT_MIP_LEVELS];
    size_t cap[FT_MIP_LEVELS];
} ft_mip_scratch_t;

static ft_mip_scratch_t g_ft_scratch;

static float *ft_scratch_ensure(int lvl, size_t nfloats) {
    if (g_ft_scratch.cap[lvl] < nfloats) {
        float *nb = (float *)realloc(g_ft_scratch.rgb[lvl], nfloats * sizeof(float));
        if (nb == NULL)
            return NULL;
        g_ft_scratch.rgb[lvl] = nb;
        g_ft_scratch.cap[lvl] = nfloats;
    }
    return g_ft_scratch.rgb[lvl];
}

static int ft_mip_build_scratch(ft_mip_pyramid_t *pyr, const uint8_t *base, uint32_t stride,
                                int32_t sx0, int32_t sy0, int32_t sw, int32_t sh) {
    memset(pyr, 0, sizeof(*pyr));
    if (sw <= 0 || sh <= 0)
        return 0;

    pyr->w[0] = sw;
    pyr->h[0] = sh;
    pyr->rgb[0] = ft_scratch_ensure(0, (size_t)sw * (size_t)sh * 3u);
    if (pyr->rgb[0] == NULL)
        return 0;

    const float inv255 = 1.0f / 255.0f;
    for (int32_t y = 0; y < sh; y++) {
        const uint32_t *srow = (const uint32_t *)(base + (size_t)(sy0 + y) * stride);
        float *drow = pyr->rgb[0] + (size_t)y * (size_t)sw * 3u;
        for (int32_t x = 0; x < sw; x++) {
            uint32_t p = srow[sx0 + x];
            drow[x * 3 + 0] = (float)((p >> 16) & 0xFFu) * inv255;
            drow[x * 3 + 1] = (float)((p >> 8) & 0xFFu) * inv255;
            drow[x * 3 + 2] = (float)(p & 0xFFu) * inv255;
        }
    }
    pyr->levels = 1;

    for (int lvl = 1; lvl < FT_MIP_LEVELS; lvl++) {
        int32_t pw = pyr->w[lvl - 1];
        int32_t ph = pyr->h[lvl - 1];
        if (pw <= 1 && ph <= 1)
            break;
        int32_t nw = (pw + 1) >> 1;
        int32_t nh = (ph + 1) >> 1;
        float *dst = ft_scratch_ensure(lvl, (size_t)nw * (size_t)nh * 3u);
        if (dst == NULL)
            break;
        const float *src = pyr->rgb[lvl - 1];
        for (int32_t y = 0; y < nh; y++) {
            int32_t y0 = y * 2;
            int32_t y1 = (y0 + 1 < ph) ? (y0 + 1) : (ph - 1);
            const float *r0 = src + (size_t)y0 * (size_t)pw * 3u;
            const float *r1 = src + (size_t)y1 * (size_t)pw * 3u;
            float *out = dst + (size_t)y * (size_t)nw * 3u;
            for (int32_t x = 0; x < nw; x++) {
                int32_t x0 = x * 2;
                int32_t x1 = (x0 + 1 < pw) ? (x0 + 1) : (pw - 1);
                const float *p00 = r0 + (size_t)x0 * 3u;
                const float *p10 = r0 + (size_t)x1 * 3u;
                const float *p01 = r1 + (size_t)x0 * 3u;
                const float *p11 = r1 + (size_t)x1 * 3u;
                out[x * 3 + 0] = 0.25f * (p00[0] + p10[0] + p01[0] + p11[0]);
                out[x * 3 + 1] = 0.25f * (p00[1] + p10[1] + p01[1] + p11[1]);
                out[x * 3 + 2] = 0.25f * (p00[2] + p10[2] + p01[2] + p11[2]);
            }
        }
        pyr->w[lvl] = nw;
        pyr->h[lvl] = nh;
        pyr->rgb[lvl] = dst;
        pyr->levels = lvl + 1;
    }
    return 1;
}

#define FT_CACHE_SLOTS 4

typedef struct ft_cache_entry {
    int valid;
    uint64_t stamp;
    int32_t wx, wy, ww, wh;
    int32_t fx0, fy0, fw, fh;
    uint64_t params_hash;
    uint64_t bg_hash;
    uint32_t *pixels;
    size_t cap_pixels;
} ft_cache_entry_t;

static ft_cache_entry_t g_ft_cache[FT_CACHE_SLOTS];
static uint64_t g_ft_cache_clock = 0;

static uint64_t ft_fnv1a(const void *data, size_t len, uint64_t h) {
    const uint8_t *b = (const uint8_t *)data;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)b[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t ft_hash_bg_roi(const uint8_t *base, uint32_t stride, int32_t sx0, int32_t sy0,
                               int32_t sw, int32_t sh) {
    uint64_t h = 14695981039346656037ULL;
    int32_t step_y = (sh > 24) ? (sh / 12) : 2;
    int32_t step_x = (sw > 32) ? (sw / 16) : 2;
    if (step_y < 1)
        step_y = 1;
    if (step_x < 1)
        step_x = 1;
    for (int32_t y = 0; y < sh; y += step_y) {
        const uint32_t *row = (const uint32_t *)(base + (size_t)(sy0 + y) * stride);
        for (int32_t x = 0; x < sw; x += step_x) {
            uint32_t px = row[sx0 + x];
            h ^= (uint64_t)px;
            h *= 1099511628211ULL;
        }
    }
    /* Always include the 4 corners for sensitivity to edge changes. */
    const uint32_t *rtop = (const uint32_t *)(base + (size_t)sy0 * stride);
    const uint32_t *rbot = (const uint32_t *)(base + (size_t)(sy0 + sh - 1) * stride);
    uint32_t corners[4] = {rtop[sx0], rtop[sx0 + sw - 1], rbot[sx0], rbot[sx0 + sw - 1]};
    return ft_fnv1a(corners, sizeof(corners), h);
}

static void ft_blit_cached(uint8_t *base, uint32_t stride, sl_clip_rect_t vis,
                           const ft_cache_entry_t *e) {
    int32_t copy_w = vis.x1 - vis.x0;
    size_t row_bytes = (size_t)copy_w * sizeof(uint32_t);
    int32_t x_off = vis.x0 - e->fx0;
    for (int32_t py = vis.y0; py < vis.y1; py++) {
        uint32_t *drow = (uint32_t *)(base + (size_t)py * stride) + vis.x0;
        const uint32_t *srow = e->pixels + (size_t)(py - e->fy0) * (size_t)e->fw + x_off;
        memcpy(drow, srow, row_bytes);
    }
}

static inline void ft_sample_level(const ft_mip_pyramid_t *pyr, int lvl, float u, float v,
                                   float out[3]) {
    int32_t w = pyr->w[lvl];
    int32_t h = pyr->h[lvl];
    const float *buf = pyr->rgb[lvl];
    float fx = ft_clampf(u * (float)w - 0.5f, 0.0f, (float)(w - 1));
    float fy = ft_clampf(v * (float)h - 0.5f, 0.0f, (float)(h - 1));
    int32_t x0 = (int32_t)fx;
    int32_t y0 = (int32_t)fy;
    int32_t x1 = (x0 + 1 < w) ? (x0 + 1) : x0;
    int32_t y1 = (y0 + 1 < h) ? (y0 + 1) : y0;
    float tx = fx - (float)x0;
    float ty = fy - (float)y0;
    const float *c00 = buf + ((size_t)y0 * (size_t)w + (size_t)x0) * 3u;
    const float *c10 = buf + ((size_t)y0 * (size_t)w + (size_t)x1) * 3u;
    const float *c01 = buf + ((size_t)y1 * (size_t)w + (size_t)x0) * 3u;
    const float *c11 = buf + ((size_t)y1 * (size_t)w + (size_t)x1) * 3u;
    float w00 = (1.0f - tx) * (1.0f - ty);
    float w10 = tx * (1.0f - ty);
    float w01 = (1.0f - tx) * ty;
    float w11 = tx * ty;
    out[0] = c00[0] * w00 + c10[0] * w10 + c01[0] * w01 + c11[0] * w11;
    out[1] = c00[1] * w00 + c10[1] * w10 + c01[1] * w01 + c11[1] * w11;
    out[2] = c00[2] * w00 + c10[2] * w10 + c01[2] * w01 + c11[2] * w11;
}

static inline float ft_lod_from_blur(float b) {
    if (b <= 0.0f)
        return 0.0f;
    float b2 = (b < 2.0f) ? (1.0f + 0.5f * b) : b;
    float lod = log2f(b2);
    return lod > 0.0f ? lod : 0.0f;
}

static inline void ft_sample_lod(const ft_mip_pyramid_t *pyr, float u, float v, float lod,
                                 float out[3]) {
    float max_l = (float)(pyr->levels - 1);
    float cl = ft_clampf(lod, 0.0f, max_l);
    int l0 = (int)floorf(cl);
    int l1 = (l0 + 1 < pyr->levels) ? (l0 + 1) : l0;
    float f = cl - (float)l0;
    if (f < 0.001f || l0 == l1) {
        ft_sample_level(pyr, l0, u, v, out);
        return;
    }
    float c0[3], c1[3];
    ft_sample_level(pyr, l0, u, v, c0);
    ft_sample_level(pyr, l1, u, v, c1);
    out[0] = ft_mix(c0[0], c1[0], f);
    out[1] = ft_mix(c0[1], c1[1], f);
    out[2] = ft_mix(c0[2], c1[2], f);
}

static inline void ft_sample_4tap(const ft_mip_pyramid_t *pyr, float u, float v, float lod,
                                  float qx, float qy, float out[3]) {
    if (lod <= 0.05f) {
        ft_sample_lod(pyr, u, v, lod, out);
        return;
    }
    float ox = qx * lod;
    float oy = qy * lod;
    float s0[3], s1[3], s2[3], s3[3];
    ft_sample_lod(pyr, u + ox, v + oy, lod, s0);
    ft_sample_lod(pyr, u - ox, v + oy, lod, s1);
    ft_sample_lod(pyr, u + ox, v - oy, lod, s2);
    ft_sample_lod(pyr, u - ox, v - oy, lod, s3);
    out[0] = 0.25f * (s0[0] + s1[0] + s2[0] + s3[0]);
    out[1] = 0.25f * (s0[1] + s1[1] + s2[1] + s3[1]);
    out[2] = 0.25f * (s0[2] + s1[2] + s2[2] + s3[2]);
}

/* 7-tap spectral chromatic dispersion along vector (dx, dy). */
static void ft_spectral_sample(const ft_mip_pyramid_t *pyr, float u, float v, float dx, float dy,
                               float lod, float qx, float qy, float out[3]) {
    static const float kOffsets[7] = {1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 0.0f,
                                      -1.0f / 3.0f, -2.0f / 3.0f, -1.0f};
    float s[7][3];
    for (int i = 0; i < 7; i++) {
        ft_sample_4tap(pyr, u + dx * kOffsets[i], v + dy * kOffsets[i], lod, qx, qy, s[i]);
    }
    out[0] = 0.5f * (s[0][0] + (2.0f / 3.0f) * s[1][0] + (1.0f / 3.0f) * s[2][0]);
    out[1] = (1.0f / 3.0f) * ((1.0f / 3.0f) * s[1][1] + (2.0f / 3.0f) * s[2][1] + s[3][1] +
                              (2.0f / 3.0f) * s[4][1] + (1.0f / 3.0f) * s[5][1]);
    out[2] = 0.5f * ((1.0f / 3.0f) * s[4][2] + (2.0f / 3.0f) * s[5][2] + s[6][2]);
}

static inline float ft_blur_lut(const sl_fluid_touch_params_t *p, float x) {
    float w = p->blur_alpha[0];
    for (int i = 0; i < 3; i++) {
        float denom = p->blur_dist[i + 1] - p->blur_dist[i];
        if (fabsf(denom) > kFTEpsilon) {
            w -= p->blur_alpha[i + 1] * ft_saturate((x - p->blur_dist[i]) / denom);
        }
    }
    return ft_saturate(w);
}

static inline void ft_apply_matrix3x4(const float c[3], const float m0[4], const float m1[4],
                                      const float m2[4], float out[3]) {
    out[0] = c[0] * m0[0] + c[1] * m0[1] + c[2] * m0[2] + m0[3];
    out[1] = c[0] * m1[0] + c[1] * m1[1] + c[2] * m1[2] + m1[3];
    out[2] = c[0] * m2[0] + c[1] * m2[1] + c[2] * m2[2] + m2[3];
}

static void ft_build_sat_tint_matrix(float sat, float tr, float tg, float tb, float tint_a,
                                     float gain, float lift, float m0[4], float m1[4],
                                     float m2[4]) {
    float inv_s = 1.0f - sat;
    float inv_t = 1.0f - tint_a;
    float lr = kFTFaceLumaR * inv_s;
    float lg = kFTFaceLumaG * inv_s;
    float lb = kFTFaceLumaB * inv_s;
    float k = gain * inv_t;

    m0[0] = (lr + sat) * k;
    m0[1] = lg * k;
    m0[2] = lb * k;
    m0[3] = tr * tint_a + lift * inv_t;

    m1[0] = lr * k;
    m1[1] = (lg + sat) * k;
    m1[2] = lb * k;
    m1[3] = tg * tint_a + lift * inv_t;

    m2[0] = lr * k;
    m2[1] = lg * k;
    m2[2] = (lb + sat) * k;
    m2[3] = tb * tint_a + lift * inv_t;
}

void sl_fluid_touch_preset_for_material(int32_t material, const sl_backdrop_preset_t *preset,
                                        int dark_mode, int glass_level, float tint_opacity_override,
                                        float scale, sl_fluid_touch_params_t *out) {
    memset(out, 0, sizeof(*out));
    if (scale < 1.0f)
        scale = 1.0f;

    float tr = (float)(dark_mode ? preset->dark_r : preset->light_r) / 255.0f;
    float tg = (float)(dark_mode ? preset->dark_g : preset->light_g) / 255.0f;
    float tb = (float)(dark_mode ? preset->dark_b : preset->light_b) / 255.0f;
    float ta = (tint_opacity_override >= 0.0f)
                   ? ft_saturate(tint_opacity_override)
                   : (dark_mode ? preset->dark_tint_alpha : preset->light_tint_alpha);
    float sat = (preset->saturation > 0.5f) ? preset->saturation : 1.2f;

    out->corner_weight = 0.85f;
    out->disp_mat[0] = 1.0f;
    out->disp_mat[1] = 0.0f;
    out->disp_mat[2] = 0.0f;
    out->disp_mat[3] = 1.0f;

    /* Default 4-knot blur weight ramp (full interior blur, slight rim sharpen) */
    out->blur_alpha[0] = 1.0f;
    out->blur_alpha[1] = 0.0f;
    out->blur_alpha[2] = 0.0f;
    out->blur_alpha[3] = 0.0f;
    out->blur_dist[0] = -24.0f * scale;
    out->blur_dist[1] = -12.0f * scale;
    out->blur_dist[2] = -4.0f * scale;
    out->blur_dist[3] = 0.0f;

    /* Opposing-lobe key/fill rim highlight (subtle, refined FluidTouch strength) */
    out->key_fill_dir[0] = -0.32f;
    out->key_fill_dir[1] = -0.947f;
    out->key_fill_spread = 0.12f;
    out->key_fill_amount = 1.6f;
    out->key_fill_effect_offset = 0.0f;
    out->stroke_mode = 0;
    out->highlight_extension = 0;
    out->wants_highlight_bias_correction = 1;

    out->sdr_white_value = 1.0f;
    out->clamp_limit = 1.0f;
    out->preserve_hue = 1;
    out->edr_scale = 1.0f;

    /* Tuned slightly gentler than macOS Golden Gate (strength slider tracked in issue). */
    if (material == SL_BACKDROP_MATERIAL_DOCK) {
        out->inner_refraction_amount = 6.2f * scale;
        out->inner_refraction_inv_height = 1.0f / (15.0f * scale);
        out->outer_refraction_amount = 2.6f * scale;
        out->outer_refraction_inv_height = 1.0f / (9.0f * scale);
        out->refraction_threshold0 = -10.0f * scale;
        out->refraction_threshold1 = 0.0f;
        out->refraction_opacity = 0.28f;

        /* Clear glass keeps interior crisp (low LOD); Frosted/Tinted increases blur */
        out->blur_radius = (glass_level == 0) ? (1.4f * scale)
                                              : ((glass_level == 1) ? (8.0f * scale)
                                                                    : (11.0f * scale));
        out->blur_alpha[0] = 1.0f;
        out->blur_alpha[1] = 0.35f;

        /* Subtle 7-tap chromatic dispersion along glass bevel */
        out->aberration_amount = 1.15f * scale;
        out->inv_aberration_height = 1.0f / (12.0f * scale);
        out->aberration_offset = 0.0f;
        out->aberration_dir[0] = 1.0f;
        out->aberration_dir[1] = 0.0f;

        out->blur_fill_enabled = 1;
        out->blur_fill_blur_radius = 6.0f * scale;
        out->blur_fill_darken_opacity = dark_mode ? 0.14f : 0.04f;
        out->blur_fill_lighten_opacity = dark_mode ? 0.08f : 0.14f;
        out->blur_fill_normal_opacity = (glass_level == 0) ? 0.06f : 0.18f;

        float gain = dark_mode ? 0.94f : 1.02f;
        float lift = dark_mode ? 0.025f : 0.045f;
        ft_build_sat_tint_matrix(sat, tr, tg, tb, ta, gain, lift, out->face_cm0, out->face_cm1,
                                 out->face_cm2);
        out->face_opacity = 1.0f;
        out->face_max_luma_complement = dark_mode ? 0.12f : 0.08f;

        out->edge_bleed_amount = 4.0f * scale;
        out->edge_bleed_inv_height = 1.0f / (12.0f * scale);
        out->edge_bleed_dist0 = -10.0f * scale;
        out->edge_bleed_dist1 = 0.0f;
        out->edge_bleed_blur_radius = 8.0f * scale;
        out->edge_bleed_opacity = 0.22f;
        ft_build_sat_tint_matrix(1.15f, 1.0f, 1.0f, 1.0f, dark_mode ? 0.10f : 0.18f, 1.0f, 0.02f,
                                 out->bleed_cm0, out->bleed_cm1, out->bleed_cm2);
        out->bleed_darken[0] = 0.35f;
        out->bleed_darken[1] = 0.65f;

        out->ring_shadow_offset[0] = 0.0f;
        out->ring_shadow_offset[1] = 0.5f * scale;
        out->ring_shadow_stroke_width = 1.25f * scale;
        out->ring_shadow_radius = 1.5f * scale;
        out->ring_shadow_opacity = dark_mode ? 0.18f : 0.12f;
        out->ring_shadow_mask = 1.0f;

        out->key_fill_height = 2.6f * scale;
        out->key_fill_color_bias = dark_mode ? 0.24f : 0.28f;
    } else {
        /* Popover, Menu, HUD: refined smooth multi-LOD frosted glass with gentle
         * FluidTouch rim refraction and luminous key/fill specular highlight. */
        out->inner_refraction_amount = 3.2f * scale;
        out->inner_refraction_inv_height = 1.0f / (12.0f * scale);
        out->outer_refraction_amount = 1.2f * scale;
        out->outer_refraction_inv_height = 1.0f / (7.0f * scale);
        out->refraction_threshold0 = -8.0f * scale;
        out->refraction_threshold1 = 0.0f;
        out->refraction_opacity = 0.18f;

        float br = (preset->blur_radius > 4.0f ? preset->blur_radius : 32.0f) * scale;
        out->blur_radius = br * 0.48f;
        out->blur_alpha[0] = 1.0f;
        out->blur_alpha[1] = 0.12f;

        out->aberration_amount = 0.55f * scale;
        out->inv_aberration_height = 1.0f / (9.0f * scale);
        out->aberration_offset = 0.0f;
        out->aberration_dir[0] = 1.0f;
        out->aberration_dir[1] = 0.0f;

        out->blur_fill_enabled = 1;
        out->blur_fill_blur_radius = br * 0.65f;
        out->blur_fill_darken_opacity = dark_mode ? 0.18f : 0.03f;
        out->blur_fill_lighten_opacity = dark_mode ? 0.04f : 0.22f;
        out->blur_fill_normal_opacity = 0.28f;

        float gain = dark_mode ? 0.86f : 0.98f;
        float lift = dark_mode ? 0.0f : 0.065f;
        ft_build_sat_tint_matrix(sat, tr, tg, tb, ta, gain, lift, out->face_cm0, out->face_cm1,
                                 out->face_cm2);
        out->face_opacity = 1.0f;
        out->face_max_luma_complement = dark_mode ? 0.16f : 0.10f;

        out->edge_bleed_opacity = 0.0f;

        out->ring_shadow_offset[0] = 0.0f;
        out->ring_shadow_offset[1] = 0.5f * scale;
        out->ring_shadow_stroke_width = 1.0f * scale;
        out->ring_shadow_radius = 1.25f * scale;
        out->ring_shadow_opacity = dark_mode ? 0.14f : 0.08f;
        out->ring_shadow_mask = 1.0f;

        out->key_fill_height = 2.0f * scale;
        out->key_fill_color_bias = dark_mode ? 0.16f : 0.22f;
    }
}

static inline sl_clip_rect_t ft_clip_intersect(sl_clip_rect_t a, sl_clip_rect_t b) {
    sl_clip_rect_t r;
    r.x0 = (a.x0 > b.x0) ? a.x0 : b.x0;
    r.y0 = (a.y0 > b.y0) ? a.y0 : b.y0;
    r.x1 = (a.x1 < b.x1) ? a.x1 : b.x1;
    r.y1 = (a.y1 < b.y1) ? a.y1 : b.y1;
    return r;
}

static inline uint32_t ft_pack_bgra(float r, float g, float b) {
    uint32_t ri = (uint32_t)(ft_saturate(r) * 255.0f + 0.5f);
    uint32_t gi = (uint32_t)(ft_saturate(g) * 255.0f + 0.5f);
    uint32_t bi = (uint32_t)(ft_saturate(b) * 255.0f + 0.5f);
    return 0xFF000000u | (ri << 16) | (gi << 8) | bi;
}

void sl_fluid_touch_apply_bgra(uint8_t *base, uint32_t fb_w, uint32_t fb_h, uint32_t stride,
                               sl_clip_rect_t dirty, int32_t wx, int32_t wy, int32_t ww, int32_t wh,
                               float corner_radius, float window_alpha, float scale,
                               const sl_fluid_touch_params_t *p) {
    (void)scale;
    if (base == NULL || p == NULL || ww <= 0 || wh <= 0 || window_alpha <= 0.0f)
        return;

    sl_clip_rect_t screen = {0, 0, (int32_t)fb_w, (int32_t)fb_h};
    sl_clip_rect_t wrect = {wx, wy, wx + ww, wy + wh};
    sl_clip_rect_t fvis = ft_clip_intersect(wrect, screen);
    if (fvis.x0 >= fvis.x1 || fvis.y0 >= fvis.y1)
        return;
    sl_clip_rect_t vis = ft_clip_intersect(dirty, fvis);
    if (vis.x0 >= vis.x1 || vis.y0 >= vis.y1)
        return;

    float max_off = p->inner_refraction_amount + p->aberration_amount + p->edge_bleed_amount;
    int32_t pad = (int32_t)ceilf(max_off + p->blur_radius * 0.5f) + 4;
    if (pad > 48)
        pad = 48;
    int32_t fw = fvis.x1 - fvis.x0;
    int32_t fh = fvis.y1 - fvis.y0;
    int32_t full_sx0 = fvis.x0 - pad;
    int32_t full_sy0 = fvis.y0 - pad;
    int32_t full_sx1 = fvis.x1 + pad;
    int32_t full_sy1 = fvis.y1 + pad;
    if (full_sx0 < 0)
        full_sx0 = 0;
    if (full_sy0 < 0)
        full_sy0 = 0;
    if (full_sx1 > (int32_t)fb_w)
        full_sx1 = (int32_t)fb_w;
    if (full_sy1 > (int32_t)fb_h)
        full_sy1 = (int32_t)fb_h;
    int32_t full_sw = full_sx1 - full_sx0;
    int32_t full_sh = full_sy1 - full_sy0;

    uint64_t params_hash = ft_fnv1a(p, sizeof(*p), 14695981039346656037ULL);
    params_hash = ft_fnv1a(&corner_radius, sizeof(corner_radius), params_hash);
    params_hash = ft_fnv1a(&window_alpha, sizeof(window_alpha), params_hash);
    uint64_t bg_hash =
        (full_sw > 0 && full_sh > 0)
            ? ft_hash_bg_roi(base, stride, full_sx0, full_sy0, full_sw, full_sh)
            : 0ULL;

    /* Check LRU cache: when background behind Dock/Menu/Popover is unchanged,
     * blit cached glass pixels directly instead of re-running the shader. */
    int cache_idx = -1;
    int lru_idx = 0;
    for (int i = 0; i < FT_CACHE_SLOTS; i++) {
        ft_cache_entry_t *e = &g_ft_cache[i];
        if (e->valid && e->wx == wx && e->wy == wy && e->ww == ww && e->wh == wh &&
            e->fx0 == fvis.x0 && e->fy0 == fvis.y0 && e->fw == fw && e->fh == fh &&
            e->params_hash == params_hash && e->bg_hash == bg_hash && e->pixels != NULL) {
            e->stamp = ++g_ft_cache_clock;
            ft_blit_cached(base, stride, vis, e);
            return;
        }
        if (!e->valid) {
            lru_idx = i;
        } else if (g_ft_cache[lru_idx].valid && e->stamp < g_ft_cache[lru_idx].stamp) {
            lru_idx = i;
        }
    }

    /* Cache miss: only cache reasonably sized surfaces (<= 2M pixels) when
     * rendering full fvis; otherwise render just vis with persistent scratch. */
    int use_cache = (full_sw > 0 && full_sh > 0 && (size_t)fw * (size_t)fh <= (2u * 1024u * 1024u));
    sl_clip_rect_t render_rect = use_cache ? fvis : vis;
    int32_t sx0 = use_cache ? full_sx0 : (vis.x0 - pad);
    int32_t sy0 = use_cache ? full_sy0 : (vis.y0 - pad);
    int32_t sx1 = use_cache ? full_sx1 : (vis.x1 + pad);
    int32_t sy1 = use_cache ? full_sy1 : (vis.y1 + pad);
    if (sx0 < 0)
        sx0 = 0;
    if (sy0 < 0)
        sy0 = 0;
    if (sx1 > (int32_t)fb_w)
        sx1 = (int32_t)fb_w;
    if (sy1 > (int32_t)fb_h)
        sy1 = (int32_t)fb_h;
    int32_t sw = sx1 - sx0;
    int32_t sh = sy1 - sy0;
    if (sw <= 0 || sh <= 0)
        return;

    ft_cache_entry_t *ce = NULL;
    if (use_cache) {
        cache_idx = lru_idx;
        ce = &g_ft_cache[cache_idx];
        size_t need = (size_t)fw * (size_t)fh;
        if (ce->cap_pixels < need) {
            uint32_t *np = (uint32_t *)realloc(ce->pixels, need * sizeof(uint32_t));
            if (np != NULL) {
                ce->pixels = np;
                ce->cap_pixels = need;
            } else {
                use_cache = 0;
                ce = NULL;
                render_rect = vis;
            }
        }
    }

    ft_mip_pyramid_t pyr;
    if (!ft_mip_build_scratch(&pyr, base, stride, sx0, sy0, sw, sh))
        return;

    float inv_sw = 1.0f / (float)sw;
    float inv_sh = 1.0f / (float)sh;
    float qx = 0.25f * inv_sw;
    float qy = 0.25f * inv_sh;
    float cx = (float)wx + (float)ww * 0.5f;
    float cy = (float)wy + (float)wh * 0.5f;
    float hw = (float)ww * 0.5f;
    float hh = (float)wh * 0.5f;
    float win_a = ft_saturate(window_alpha);

    float lod_fill = p->blur_fill_enabled ? ft_lod_from_blur(p->blur_fill_blur_radius) : 0.0f;
    float lod_bleed =
        (p->edge_bleed_opacity > 0.001f) ? ft_lod_from_blur(p->edge_bleed_blur_radius) : 0.0f;
    float denom_spread = 1.0f - p->key_fill_spread;
    if (denom_spread < kFTEpsilon)
        denom_spread = kFTEpsilon;
    float ring_r = (p->ring_shadow_radius > kFTEpsilon) ? p->ring_shadow_radius : kFTEpsilon;
    float ring_b = p->ring_shadow_stroke_width / ring_r;

    for (int32_t py = render_rect.y0; py < render_rect.y1; py++) {
        uint32_t *drow =
            use_cache ? (ce->pixels + (size_t)(py - fvis.y0) * (size_t)fw - fvis.x0)
                      : (uint32_t *)(base + (size_t)py * stride);
        const uint32_t *sbgrow = (const uint32_t *)(base + (size_t)py * stride);
        float fy = (float)py + 0.5f;
        float ly = fy - cy;
        float src_v = ((float)(py - sy0) + 0.5f) * inv_sh;

        for (int32_t px = render_rect.x0; px < render_rect.x1; px++) {
            float fx = (float)px + 0.5f;
            float lx = fx - cx;

            /* Step 1: Main SDF and AA coverage */
            float d, nx, ny;
            sl_fluid_touch_squircle_sdf(lx, ly, hw, hh, corner_radius, p->corner_weight, &d, &nx,
                                        &ny);
            float coverage = ft_saturate(0.5f - d);
            if (coverage <= 0.001f) {
                if (use_cache)
                    drow[px] = sbgrow[px];
                continue;
            }

            float src_u = ((float)(px - sx0) + 0.5f) * inv_sw;
            float nuv_x = (p->disp_mat[0] * nx + p->disp_mat[1] * ny) * inv_sw;
            float nuv_y = (p->disp_mat[2] * nx + p->disp_mat[3] * ny) * inv_sh;

            /* Step 3: Ring shadow */
            float ring_factor = 0.0f;
            if (p->ring_shadow_opacity > 0.001f) {
                float d_ring, rnx, rny;
                sl_fluid_touch_squircle_sdf(lx + p->ring_shadow_offset[0],
                                            ly + p->ring_shadow_offset[1], hw, hh, corner_radius,
                                            p->corner_weight, &d_ring, &rnx, &rny);
                float a = d_ring / ring_r;
                float ring = ft_saturate(sl_fluid_touch_poly_tail(a, 0.70703125f) -
                                         sl_fluid_touch_poly_tail(a + ring_b, 0.70703125f));
                ring_factor =
                    p->ring_shadow_opacity * ring * ft_mix(1.0f, coverage, p->ring_shadow_mask);
            }

            /* Step 4: Opposing-lobe Key/Fill highlight scalar H */
            float H = 0.0f;
            if (p->key_fill_height > 0.001f) {
                float sd = d + p->key_fill_effect_offset;
                if (sd < 0.5f && -sd < p->key_fill_height + 0.5f) {
                    float f = 1.0f - ft_saturate(-sd / p->key_fill_height);
                    float A = ft_mix(f > 0.0f ? 1.0f : 0.0f, f, 0.75f);
                    float B = ft_saturate(sd + p->key_fill_height + 0.5f);
                    float C = ft_saturate(-sd + 0.5f);
                    float mask = A * B * C;
                    float dir_dot = p->key_fill_dir[0] * nx + p->key_fill_dir[1] * ny;
                    float u_hi = mask * ft_saturate((dir_dot - p->key_fill_spread) / denom_spread);
                    float v_hi = mask * ft_saturate((-dir_dot - p->key_fill_spread) / denom_spread);
                    H = u_hi / (1.0f + p->key_fill_amount * (1.0f - u_hi)) +
                        v_hi / (1.0f + p->key_fill_amount * (1.0f - v_hi));
                }
            }

            /* Step 6a: Inner refraction + optional 7-tap spectral dispersion */
            float t_in = ft_saturate(-d * p->inner_refraction_inv_height);
            float D_in = p->inner_refraction_amount * sl_fluid_touch_bevel(t_in);
            float x_in = d + D_in;
            float br_in = p->blur_radius * ft_blur_lut(p, x_in);
            float lod_in = ft_lod_from_blur(br_in);
            float uv_x = src_u - D_in * nuv_x;
            float uv_y = src_v - D_in * nuv_y;

            float color[3];
            if (p->aberration_amount > 0.001f) {
                float t_ab = ft_saturate((-d - p->aberration_offset) * p->inv_aberration_height);
                float D_ab = p->aberration_amount * sl_fluid_touch_bevel(t_ab);
                if (D_ab > 0.05f) {
                    /* Spectral direction transform (Section 8) */
                    float v0 = p->disp_mat[0] * p->aberration_dir[0] +
                               p->disp_mat[1] * p->aberration_dir[1];
                    float v1 = p->aberration_dir[0] * p->disp_mat[1] -
                               p->aberration_dir[1] * p->disp_mat[0];
                    float v2 = p->disp_mat[2] * p->aberration_dir[0] +
                               p->disp_mat[3] * p->aberration_dir[1];
                    float v3 = p->aberration_dir[0] * p->disp_mat[3] -
                               p->aberration_dir[1] * p->disp_mat[2];
                    float sdx = (v0 * nx + v1 * ny) * D_ab * inv_sw;
                    float sdy = (v2 * nx + v3 * ny) * D_ab * inv_sh;
                    ft_spectral_sample(&pyr, uv_x, uv_y, sdx, sdy, lod_in, qx, qy, color);
                } else {
                    ft_sample_4tap(&pyr, uv_x, uv_y, lod_in, qx, qy, color);
                }
            } else {
                ft_sample_4tap(&pyr, uv_x, uv_y, lod_in, qx, qy, color);
            }

            /* Step 6b: Blur-fill adjustment */
            if (p->blur_fill_enabled) {
                float ox = lod_fill * qx;
                float oy = lod_fill * qy;
                float f0[3], f1[3];
                ft_sample_lod(&pyr, src_u + ox, src_v + oy, lod_fill, f0);
                ft_sample_lod(&pyr, src_u - ox, src_v - oy, lod_fill, f1);
                float dk = p->blur_fill_darken_opacity;
                float lt = p->blur_fill_lighten_opacity;
                float nm = p->blur_fill_normal_opacity;
                float base_w = 1.0f - dk - lt;
                for (int c = 0; c < 3; c++) {
                    float fill = 0.5f * (f0[c] + f1[c]);
                    float lo = (color[c] < fill) ? color[c] : fill;
                    float hi = (color[c] > fill) ? color[c] : fill;
                    float comb = dk * lo + lt * hi + base_w * color[c];
                    color[c] = ft_mix(comb, fill, nm);
                }
            }

            /* Step 6c: Outer refraction sample */
            if (p->refraction_opacity > 0.001f) {
                float t_out = ft_saturate(-d * p->outer_refraction_inv_height);
                float D_out = p->outer_refraction_amount * sl_fluid_touch_bevel(t_out);
                float x_out = d + D_out;
                float denom_t = p->refraction_threshold1 - p->refraction_threshold0;
                float ramp = (fabsf(denom_t) > kFTEpsilon)
                                 ? ft_saturate((x_out - p->refraction_threshold0) / denom_t)
                                 : 0.0f;
                float w_out = p->refraction_opacity * ramp;
                if (w_out > 0.002f) {
                    float lod_out = ft_lod_from_blur(p->blur_radius * ft_blur_lut(p, x_out));
                    float oc[3];
                    ft_sample_lod(&pyr, src_u - D_out * nuv_x, src_v - D_out * nuv_y, lod_out, oc);
                    color[0] = ft_mix(color[0], oc[0], w_out);
                    color[1] = ft_mix(color[1], oc[1], w_out);
                    color[2] = ft_mix(color[2], oc[2], w_out);
                }
            }

            /* Step 6d: Face luma compression & affine color matrix */
            if (p->face_opacity > 0.001f) {
                float work[3] = {color[0], color[1], color[2]};
                if (p->face_max_luma_complement > 0.0001f) {
                    float luma = work[0] * kFTFaceLumaR + work[1] * kFTFaceLumaG +
                                 work[2] * kFTFaceLumaB;
                    float k = ft_saturate(1.0f - luma * p->face_max_luma_complement);
                    float comp = kFTHighlightComp * (1.0f - k);
                    work[0] = k * (work[0] + comp * (work[0] - luma));
                    work[1] = k * (work[1] + comp * (work[1] - luma));
                    work[2] = k * (work[2] + comp * (work[2] - luma));
                }
                float tf[3];
                ft_apply_matrix3x4(work, p->face_cm0, p->face_cm1, p->face_cm2, tf);
                color[0] = ft_mix(color[0], tf[0], p->face_opacity);
                color[1] = ft_mix(color[1], tf[1], p->face_opacity);
                color[2] = ft_mix(color[2], tf[2], p->face_opacity);
            }

            /* Step 6e: Edge bleed */
            if (p->edge_bleed_opacity > 0.001f) {
                float denom_b = p->edge_bleed_dist1 - p->edge_bleed_dist0;
                float ramp = (fabsf(denom_b) > kFTEpsilon)
                                 ? ft_saturate((d - p->edge_bleed_dist0) / denom_b)
                                 : 0.0f;
                if (ramp > 0.002f) {
                    float t_bl = ft_saturate(-d * p->edge_bleed_inv_height);
                    float D_bl = p->edge_bleed_amount * sl_fluid_touch_bevel(t_bl);
                    float bc_raw[3], bc[3];
                    ft_sample_lod(&pyr, src_u - D_bl * nuv_x, src_v - D_bl * nuv_y, lod_bleed,
                                  bc_raw);
                    ft_apply_matrix3x4(bc_raw, p->bleed_cm0, p->bleed_cm1, p->bleed_cm2, bc);
                    float luma = ft_saturate(color[0] * kFTBleedLumaR + color[1] * kFTBleedLumaG +
                                             color[2] * kFTBleedLumaB);
                    float a = p->bleed_darken[0] * luma + p->bleed_darken[1];
                    float a2 = a * a;
                    float w_bl = p->edge_bleed_opacity * (ramp * ramp) * (a2 * a2);
                    color[0] = ft_mix(color[0], bc[0], w_bl);
                    color[1] = ft_mix(color[1], bc[1], w_bl);
                    color[2] = ft_mix(color[2], bc[2], w_bl);
                }
            }

            /* Step 7: Apply ring shadow */
            if (ring_factor > 0.001f) {
                float keep = 1.0f - ring_factor;
                color[0] *= keep;
                color[1] *= keep;
                color[2] *= keep;
            }

            /* Step 8: Specular highlight response (3 - 2 * rgb) */
            if (H > 0.0001f) {
                float bias = p->key_fill_color_bias * H;
                color[0] *= 1.0f + bias * (3.0f - 2.0f * ft_saturate(color[0]));
                color[1] *= 1.0f + bias * (3.0f - 2.0f * ft_saturate(color[1]));
                color[2] *= 1.0f + bias * (3.0f - 2.0f * ft_saturate(color[2]));
            }

            /* Step 9: Holding-tone adjustment */
            if (p->holding_tone_opacity > 0.001f) {
                float tone = ft_saturate((d - p->sdr_shadow_dist0) * p->sdr_shadow_inv);
                float ht_w = p->holding_tone_opacity * (1.0f - tone);
                color[0] = ft_mix(color[0], p->sdr_white_value * color[0], ht_w);
                color[1] = ft_mix(color[1], p->sdr_white_value * color[1], ht_w);
                color[2] = ft_mix(color[2], p->sdr_white_value * color[2], ht_w);
            }

            /* Step 10: Clamp limit */
            if (p->clamp_limit > 0.0f) {
                if (p->preserve_hue) {
                    float m = color[0] > color[1] ? color[0] : color[1];
                    if (color[2] > m)
                        m = color[2];
                    if (m > p->clamp_limit) {
                        float sc = p->clamp_limit / m;
                        color[0] *= sc;
                        color[1] *= sc;
                        color[2] *= sc;
                    }
                } else {
                    color[0] = ft_clampf(color[0], -0.75f, p->clamp_limit);
                    color[1] = ft_clampf(color[1], -0.75f, p->clamp_limit);
                    color[2] = ft_clampf(color[2], -0.75f, p->clamp_limit);
                }
            }

            /* Step 11: EDR scale & AA coverage composite over unshifted backdrop */
            color[0] *= p->edr_scale;
            color[1] *= p->edr_scale;
            color[2] *= p->edr_scale;

            float eff_a = coverage * win_a;
            if (eff_a < 0.999f) {
                const float *bg =
                    pyr.rgb[0] + ((size_t)(py - sy0) * (size_t)sw + (size_t)(px - sx0)) * 3u;
                color[0] = ft_mix(bg[0], color[0], eff_a);
                color[1] = ft_mix(bg[1], color[1], eff_a);
                color[2] = ft_mix(bg[2], color[2], eff_a);
            }
            drow[px] = ft_pack_bgra(color[0], color[1], color[2]);
        }
    }

    if (use_cache && ce != NULL) {
        ce->valid = 1;
        ce->stamp = ++g_ft_cache_clock;
        ce->wx = wx;
        ce->wy = wy;
        ce->ww = ww;
        ce->wh = wh;
        ce->fx0 = fvis.x0;
        ce->fy0 = fvis.y0;
        ce->fw = fw;
        ce->fh = fh;
        ce->params_hash = params_hash;
        ce->bg_hash = bg_hash;
        ft_blit_cached(base, stride, vis, ce);
    }
    (void)ft_mip_free;
}
