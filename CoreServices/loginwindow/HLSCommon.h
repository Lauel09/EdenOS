/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

#ifndef HARMONY_LOGIN_SHELL_COMMON_H
#define HARMONY_LOGIN_SHELL_COMMON_H

#include "HLSStyle.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HLS_FONT_CLOCK = 0,        /* 78pt Bold (Modern Golden Gate clock) */
    HLS_FONT_DATE,             /* 19pt SemiBold (Modern date above clock) */
    HLS_FONT_USERNAME,         /* 18pt SemiBold (Modern user display name) */
    HLS_FONT_PLACEHOLDER,      /* 13pt Medium (password placeholder) */
    HLS_FONT_STATUS,           /* 12.5pt Medium (error / status pill) */
    HLS_FONT_ACTION,           /* 12pt Medium (Sleep / Restart / Shut Down) */
    HLS_FONT_HINT,             /* 11.5pt Medium (top-right cluster & hint) */
    HLS_FONT_CLASSIC_TITLE,    /* 26pt Bold (Classic "EdenOS" title) */
    HLS_FONT_CLASSIC_SUBTITLE, /* 13pt Regular (Classic hostname subtitle) */
    HLS_FONT_CLASSIC_USER,     /* 16pt SemiBold (Classic inset user name) */
    HLS_FONT_COUNT
} hls_font_id_t;

#define HLS_SYM_CACHE_CAP 32

typedef struct hls_sym_entry {
    int used;
    char key[96];
    int w;
    int h;
    uint32_t *pixels; /* premultiplied BGRA8 */
} hls_sym_entry_t;

struct hls_ctx {
    int disp_w;
    int disp_h;
    int scale;
    int surf_w;
    int surf_h;
    int is_lock;
    const HLSStyleOps *style;
    uint32_t *static_buf; /* surf_w * surf_h premultiplied BGRA8 */
    void *rgb_cs;
    const void *fonts[HLS_FONT_COUNT];
    hls_sym_entry_t syms[HLS_SYM_CACHE_CAP];
};

/* Math & pixel blending helpers */
float hls_clampf(float v, float lo, float hi);
float hls_lerpf(float a, float b, float t);
float hls_smoothstepf(float e0, float e1, float x);

void hls_put_px_premul(uint8_t *base, size_t bpr, int W, int H, int x, int y, uint8_t sr,
                       uint8_t sg, uint8_t sb, uint8_t sa);
void hls_put_px(uint8_t *base, size_t bpr, int W, int H, int x, int y, uint8_t r, uint8_t g,
                uint8_t b, uint8_t a);

/* Anti-aliased SDF shape primitives (pixel space) */
void hls_draw_aa_circle_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy, float rad,
                           uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void hls_draw_aa_circle_shadow_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
                                  float rad, float blur, uint8_t max_a);
void hls_draw_aa_ring_specular_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
                                  float rad, float thick, uint8_t r, uint8_t g, uint8_t b,
                                  uint8_t top_a, uint8_t bot_a);
void hls_draw_aa_rrect_shadow_px(uint8_t *base, size_t bpr, int W, int H, float rx, float ry,
                                 float rw, float rh, float rad, float blur, uint8_t max_a);
void hls_draw_aa_rrect_glass_px(uint8_t *base, size_t bpr, int W, int H, float rx, float ry,
                                float rw, float rh, float rad, float rim_px, uint8_t fr, uint8_t fg,
                                uint8_t fb, uint8_t fa, uint8_t br, uint8_t bg, uint8_t bb,
                                uint8_t top_ba, uint8_t bot_ba);
void hls_draw_aa_rrect_vgrad_px(uint8_t *base, size_t bpr, int W, int H, float rx, float ry,
                                float rw, float rh, float rad, uint8_t tr, uint8_t tg, uint8_t tb,
                                uint8_t br, uint8_t bg, uint8_t bb, uint8_t alpha);
void hls_draw_aa_circle_vgrad_px(uint8_t *base, size_t bpr, int W, int H, float cx, float cy,
                                 float rad, uint8_t tr, uint8_t tg, uint8_t tb, uint8_t br,
                                 uint8_t bg, uint8_t bb, uint8_t alpha);

/* Copy cached static backdrop into surf_base for logical region [rx0,ry0)..[rx1,ry1). */
void hls_blit_static_region(const hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr,
                            int surf_w_px, int surf_h_px, int disp_w, int disp_h, int rx0, int ry0,
                            int rx1, int ry1);

/* Desktop wallpaper loader and twilight fallback */
int hls_load_desktop_wallpaper(const char *username, uint32_t *dst_bgra, uint32_t w, uint32_t h);
void hls_apply_lock_vignette(uint32_t *bgra, uint32_t w, uint32_t h);
void hls_bake_twilight_wallpaper(uint32_t *dst_bgra, uint32_t w, uint32_t h);
void hls_bake_lock_scrim(uint32_t *dst_bgra, uint32_t w, uint32_t h);

/* CoreText typography */
double hls_measure_text_pt(hls_ctx_t *ctx, hls_font_id_t fid, const char *utf8);
void hls_draw_text_pt(hls_ctx_t *ctx, uint8_t *base, size_t bpr, int W_px, int H_px,
                      hls_font_id_t fid, const char *utf8, int x_pt, int box_y_pt, int box_w_pt,
                      int box_h_pt, int align, int shadow_strength, uint8_t cr, uint8_t cg,
                      uint8_t cb, uint8_t ca);

/* CoreUI vector symbols and metallic Eden leaf emblem */
int hls_draw_symbol_centered_pt(hls_ctx_t *ctx, uint8_t *base, size_t bpr, int W_px, int H_px,
                                int cx_pt, int cy_pt, const char *sym_name, double pt_size,
                                uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca, int with_shadow);
int hls_draw_eden_emblem_metallic_pt(hls_ctx_t *ctx, uint8_t *base, size_t bpr, int W_px, int H_px,
                                     int cx_pt, int cy_pt, double pt_size);

#ifdef __cplusplus
}
#endif

#endif /* HARMONY_LOGIN_SHELL_COMMON_H */
