/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

#include "HLSCommon.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>

/*
 * HarmonyLoginShell Classic style:
 *  - Full-bleed unblurred desktop wallpaper (Classic never blurs)
 *  - Centered matte light-gray rectangular card (#EDEDED) with soft drop shadow
 *  - Brushed silver-chrome Eden leaf emblem + bold "EdenOS" + muted hostname
 *  - Recessed inner gray user box (#DFDFDF) with square framed user avatar,
 *    display name, classic white recessed password field (Aqua focus ring +
 *    metallic submit arrow), and inline status text
 *  - Bottom row inside card: 3 circular metallic-bezel icon buttons
 *    (Sleep / Restart / Shut Down) with crisp dark labels (Login Screen only)
 */

static void hls_classic_compute_layout(int disp_w, int disp_h, int is_lock, int user_count,
                                       hls_layout_t *out) {
    (void)user_count;
    int W = disp_w;
    int H = disp_h;

    int card_w = 464;
    if (card_w > W - 40)
        card_w = W - 40;
    if (card_w < 340)
        card_w = 340;
    int card_h = is_lock ? 292 : 366;
    if (card_h > H - 40)
        card_h = H - 40;

    int card_x = (W - card_w) / 2;
    int card_y = (H - card_h) / 2;
    out->r_card = (hls_rect_t){card_x, card_y, card_w, card_h};
    out->r_clock = (hls_rect_t){0, 0, 0, 0};

    /* Recessed user container inside the classic card */
    int inset_pad_x = 32;
    int inset_w = card_w - 2 * inset_pad_x;
    int inset_h = 114;
    int inset_x = card_x + inset_pad_x;
    int inset_y = card_y + 150;
    out->r_inset = (hls_rect_t){inset_x, inset_y, inset_w, inset_h};

    /* Password field sits to the right of the 60x60pt framed square avatar inside r_inset */
    int pass_x = inset_x + 106;
    int pass_w = inset_w - 130;
    if (pass_w < 160)
        pass_w = 160;
    int pass_h = 30;
    int pass_y = inset_y + 50;
    out->r_pass = (hls_rect_t){pass_x, pass_y, pass_w, pass_h};
    out->r_submit = (hls_rect_t){pass_x + pass_w - 27, pass_y + 3, 24, 24};
    out->r_status = (hls_rect_t){pass_x, pass_y + pass_h + 6, pass_w, 18};

    /* Bottom 3 metallic circular buttons inside the card (Login Screen) */
    int btn_w = 92;
    int btn_h = 60;
    int gap = 16;
    int total_w = 3 * btn_w + 2 * gap;
    int bx0 = card_x + (card_w - total_w) / 2;
    int btn_y = inset_y + inset_h + 22;
    out->r_sleep = (hls_rect_t){bx0, btn_y, btn_w, btn_h};
    out->r_restart = (hls_rect_t){bx0 + btn_w + gap, btn_y, btn_w, btn_h};
    out->r_shutdown = (hls_rect_t){bx0 + 2 * (btn_w + gap), btn_y, btn_w, btn_h};
}

static void hls_classic_draw_bevel_rect_px(uint8_t *base, size_t bpr, int W, int H, int x, int y,
                                           int w, int h, int s, int thick_pt, uint8_t top_r,
                                           uint8_t top_g, uint8_t top_b, uint8_t side_r,
                                           uint8_t side_g, uint8_t side_b, uint8_t bot_r,
                                           uint8_t bot_g, uint8_t bot_b) {
    int x0 = x * s;
    int y0 = y * s;
    int x1 = (x + w) * s;
    int y1 = (y + h) * s;
    int t = thick_pt * s;
    if (t < 1)
        t = 1;
    /* Top border */
    for (int py = y0; py < y0 + t; py++)
        for (int px = x0; px < x1; px++)
            hls_put_px(base, bpr, W, H, px, py, top_r, top_g, top_b, 255);
    /* Bottom border */
    for (int py = y1 - t; py < y1; py++)
        for (int px = x0; px < x1; px++)
            hls_put_px(base, bpr, W, H, px, py, bot_r, bot_g, bot_b, 255);
    /* Left & right borders */
    for (int py = y0 + t; py < y1 - t; py++) {
        for (int px = x0; px < x0 + t; px++)
            hls_put_px(base, bpr, W, H, px, py, side_r, side_g, side_b, 255);
        for (int px = x1 - t; px < x1; px++)
            hls_put_px(base, bpr, W, H, px, py, side_r, side_g, side_b, 255);
    }
}

static void hls_classic_bake_static(hls_ctx_t *ctx, const hls_frame_params_t *p) {
    if (!ctx || !ctx->static_buf || !p)
        return;

    /* 1. Unblurred desktop wallpaper (Classic never blurs or dims the wallpaper) */
    int loaded = hls_load_desktop_wallpaper(p->username, ctx->static_buf, (uint32_t)ctx->surf_w,
                                            (uint32_t)ctx->surf_h);
    if (!loaded) {
        hls_bake_twilight_wallpaper(ctx->static_buf, (uint32_t)ctx->surf_w, (uint32_t)ctx->surf_h);
    }

    uint8_t *base = (uint8_t *)ctx->static_buf;
    size_t bpr = (size_t)ctx->surf_w * 4;
    int W_px = ctx->surf_w;
    int H_px = ctx->surf_h;
    int s = ctx->scale;

    hls_rect_t card = p->layout.r_card;
    hls_rect_t inset = p->layout.r_inset;

    /* 2. Centered Classic Mavericks brushed-aluminum card with clean subtle drop shadow */
    float cx_px = (float)card.x * (float)s;
    float cy_px = (float)card.y * (float)s;
    float cw_px = (float)card.w * (float)s;
    float ch_px = (float)card.h * (float)s;

    /* Tight, airy OS X window shadow (no muddy black halo) */
    hls_draw_aa_rrect_shadow_px(base, bpr, W_px, H_px, cx_px, cy_px + 4.0f * (float)s, cw_px, ch_px,
                                3.0f * (float)s, 10.0f * (float)s, 52);

    /* Richer brushed-aluminum vertical metallic gradient */
    hls_draw_aa_rrect_vgrad_px(base, bpr, W_px, H_px, cx_px, cy_px, cw_px, ch_px, 3.0f * (float)s,
                               244, 245, 247, 210, 212, 216, 255);
    /* Subtle upper metallic sheen band across top third of card */
    hls_draw_aa_rrect_vgrad_px(base, bpr, W_px, H_px, cx_px + 2.0f * (float)s,
                               cy_px + 2.0f * (float)s, cw_px - 4.0f * (float)s, ch_px * 0.30f,
                               2.0f * (float)s, 255, 255, 255, 245, 246, 248, 42);
    /* Thick 2pt bright inner specular bevel + crisp 1pt dark metallic outer frame */
    hls_classic_draw_bevel_rect_px(base, bpr, W_px, H_px, card.x + 1, card.y + 1, card.w - 2,
                                   card.h - 2, s, 2, 255, 255, 255, 236, 238, 242, 186, 188, 194);
    hls_classic_draw_bevel_rect_px(base, bpr, W_px, H_px, card.x, card.y, card.w, card.h, s, 1, 132,
                                   134, 140, 118, 120, 126, 98, 100, 106);

    /* 3. Branding header: metallic silver-chrome veined EdenOS fig-leaf + "EdenOS" + hostname */
    int card_cx = card.x + card.w / 2;
    if (!hls_draw_eden_emblem_metallic_pt(ctx, base, bpr, W_px, H_px, card_cx, card.y + 48, 62.0)) {
        hls_draw_aa_circle_vgrad_px(base, bpr, W_px, H_px, (float)card_cx * (float)s,
                                    (float)(card.y + 48) * (float)s, 26.0f * (float)s, 244, 245,
                                    247, 176, 180, 186, 255);
    }

    /* Subtle 1pt white letterpress emboss beneath title & hostname */
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_CLASSIC_TITLE, "EdenOS", card.x + 24,
                     card.y + 89, card.w - 48, 32, 1, 0, 255, 255, 255, 190);
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_CLASSIC_TITLE, "EdenOS", card.x + 24,
                     card.y + 88, card.w - 48, 32, 1, 0, 22, 24, 28, 255);

    const char *host = (p->hostname && p->hostname[0]) ? p->hostname : "Eden";
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_CLASSIC_SUBTITLE, host, card.x + 24,
                     card.y + 121, card.w - 48, 20, 1, 0, 255, 255, 255, 180);
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_CLASSIC_SUBTITLE, host, card.x + 24,
                     card.y + 120, card.w - 48, 20, 1, 0, 102, 104, 110, 255);

    /* 4. Deeply engraved metallic recessed user box */
    float ix_px = (float)inset.x * (float)s;
    float iy_px = (float)inset.y * (float)s;
    float iw_px = (float)inset.w * (float)s;
    float ih_px = (float)inset.h * (float)s;

    hls_draw_aa_rrect_vgrad_px(base, bpr, W_px, H_px, ix_px, iy_px, iw_px, ih_px, 4.0f * (float)s,
                               194, 196, 202, 214, 216, 222, 255);
    /* Top inner recessed shadow band inside the engraved well */
    hls_draw_aa_rrect_vgrad_px(base, bpr, W_px, H_px, ix_px + 2.0f * (float)s,
                               iy_px + 2.0f * (float)s, iw_px - 4.0f * (float)s, 8.0f * (float)s,
                               2.0f * (float)s, 112, 114, 120, 194, 196, 202, 68);
    /* Thick 2pt engraved inner bezel + bright white bottom highlight lip */
    hls_classic_draw_bevel_rect_px(base, bpr, W_px, H_px, inset.x, inset.y, inset.w, inset.h, s, 2,
                                   136, 138, 144, 156, 158, 164, 248, 250, 252);
    hls_classic_draw_bevel_rect_px(base, bpr, W_px, H_px, inset.x + 2, inset.y + 2, inset.w - 4,
                                   inset.h - 4, s, 1, 164, 166, 172, 180, 182, 188, 232, 234, 238);

    /* 5. Thick bevelled silver-framed square user avatar (classic Mavericks style) */
    int av_dim = 58;
    int av_x = inset.x + 26;
    int av_y = inset.y + (inset.h - av_dim) / 2;
    float avx_px = (float)av_x * (float)s;
    float avy_px = (float)av_y * (float)s;
    float avw_px = (float)av_dim * (float)s;

    hls_draw_aa_rrect_shadow_px(base, bpr, W_px, H_px, avx_px, avy_px + 2.0f * (float)s, avw_px,
                                avw_px, 3.0f * (float)s, 4.0f * (float)s, 68);
    /* Thick bright metallic outer photo mat (2pt) */
    hls_draw_aa_rrect_vgrad_px(base, bpr, W_px, H_px, avx_px, avy_px, avw_px, avw_px,
                               3.0f * (float)s, 250, 251, 253, 212, 214, 218, 255);
    hls_classic_draw_bevel_rect_px(base, bpr, W_px, H_px, av_x, av_y, av_dim, av_dim, s, 1, 158,
                                   160, 166, 146, 148, 154, 126, 128, 134);
    /* Inner dark glossy portrait well */
    int in_x = av_x + 3;
    int in_y = av_y + 3;
    int in_dim = av_dim - 6;
    float inx_px = (float)in_x * (float)s;
    float iny_px = (float)in_y * (float)s;
    float inw_px = (float)in_dim * (float)s;
    hls_draw_aa_rrect_vgrad_px(base, bpr, W_px, H_px, inx_px, iny_px, inw_px, inw_px,
                               1.5f * (float)s, 78, 86, 98, 28, 32, 40, 255);
    hls_draw_aa_rrect_vgrad_px(base, bpr, W_px, H_px, inx_px + (float)s, iny_px + (float)s,
                               inw_px - 2.0f * (float)s, inw_px * 0.45f, 1.0f * (float)s, 255, 255,
                               255, 255, 255, 255, 34);
    hls_classic_draw_bevel_rect_px(base, bpr, W_px, H_px, in_x, in_y, in_dim, in_dim, s, 1, 34, 38,
                                   44, 42, 46, 52, 66, 70, 78);

    if (!hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, av_x + av_dim / 2,
                                     av_y + av_dim / 2, "person.fill", 30.0, 236, 240, 245, 242,
                                     0)) {
        (void)hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, av_x + av_dim / 2,
                                          av_y + av_dim / 2, "person.circle", 34.0, 236, 240, 245,
                                          242, 0);
    }

    /* 6. User display name beside avatar with subtle letterpress highlight */
    const char *name = (p->display_name && p->display_name[0])
                           ? p->display_name
                           : ((p->username && p->username[0]) ? p->username : "User");
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_CLASSIC_USER, name, p->layout.r_pass.x,
                     inset.y + 21, p->layout.r_pass.w, 24, 0, 0, 255, 255, 255, 175);
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_CLASSIC_USER, name, p->layout.r_pass.x,
                     inset.y + 20, p->layout.r_pass.w, 24, 0, 0, 22, 24, 28, 255);
}

static void hls_classic_draw_power_button(hls_ctx_t *ctx, uint8_t *base, size_t bpr, int W_px,
                                          int H_px, hls_rect_t rect, const char *sym_name,
                                          const char *fallback_sym, const char *label, int hover) {
    int s = ctx->scale;
    int cx_pt = rect.x + rect.w / 2;
    int cy_pt = rect.y + 20;
    float cx = (float)cx_pt * (float)s;
    float cy = (float)cy_pt * (float)s;
    float rad = 18.0f * (float)s;

    /* Crisp contact shadow beneath metallic dome */
    hls_draw_aa_circle_shadow_px(base, bpr, W_px, H_px, cx, cy + 1.5f * (float)s,
                                 rad - 0.5f * (float)s, 3.0f * (float)s, 54);

    /* Thick double-bevel Mavericks brushed-chrome dome */
    uint8_t top_v = hover ? 255 : 250;
    uint8_t bot_v = hover ? 196 : 172;
    hls_draw_aa_circle_vgrad_px(base, bpr, W_px, H_px, cx, cy, rad, top_v, top_v, top_v, bot_v,
                                bot_v, bot_v, 255);

    /* Upper-half glossy specular highlight arc */
    hls_draw_aa_circle_vgrad_px(base, bpr, W_px, H_px, cx, cy - 3.5f * (float)s, rad * 0.72f, 255,
                                255, 255, 255, 255, 255, hover ? 76 : 58);

    /* Thick bright inner chrome specular ring */
    hls_draw_aa_ring_specular_px(base, bpr, W_px, H_px, cx, cy, rad - 1.5f * (float)s,
                                 2.0f * (float)s, 255, 255, 255, 235, 110);

    /* Chunky dark-steel outer bezel stroke */
    hls_draw_aa_ring_specular_px(base, bpr, W_px, H_px, cx, cy, rad, 1.75f * (float)s, 92, 94, 100,
                                 245, 255);

    /* Dark etched symbol inside circle (with 1pt white emboss below) */
    if (!hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, cx_pt, cy_pt + 1, sym_name, 15.0,
                                     255, 255, 255, 165, 0) &&
        fallback_sym) {
        (void)hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, cx_pt, cy_pt + 1,
                                          fallback_sym, 15.0, 255, 255, 255, 165, 0);
    }
    if (!hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, cx_pt, cy_pt, sym_name, 15.0, 36,
                                     38, 42, 248, 0) &&
        fallback_sym) {
        (void)hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, cx_pt, cy_pt, fallback_sym,
                                          15.0, 36, 38, 42, 248, 0);
    }

    /* Dark crisp label beneath button with subtle white letterpress highlight */
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_ACTION, label, rect.x - 6, rect.y + 43,
                     rect.w + 12, 16, 1, 0, 255, 255, 255, 175);
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_ACTION, label, rect.x - 6, rect.y + 42,
                     rect.w + 12, 16, 1, 0, hover ? 10 : 34, hover ? 10 : 34, hover ? 12 : 38, 255);
}

static void hls_classic_render_region(hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr,
                                      int surf_w_px, int surf_h_px, const hls_frame_params_t *p,
                                      int rx0, int ry0, int rx1, int ry1) {
    if (!ctx || !ctx->static_buf || !surf_base || !p)
        return;

    int W = p->disp_w;
    int H = p->disp_h;
    int s = ctx->scale;

    hls_blit_static_region(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, W, H, rx0, ry0, rx1,
                           ry1);

    /* 1. Classic recessed white password text field + Aqua focus ring + submit arrow */
    int fx = p->layout.r_pass.x + p->shake_dx;
    int fy = p->layout.r_pass.y;
    int fw = p->layout.r_pass.w;
    int fh = p->layout.r_pass.h;
    if (ry0 < fy + fh + 12 && ry1 > fy - 12) {
        float fx_px = (float)fx * (float)s;
        float fy_px = (float)fy * (float)s;
        float fw_px = (float)fw * (float)s;
        float fh_px = (float)fh * (float)s;

        /* Classic Aqua blue outer focus glow ring */
        if (p->pass_focused) {
            hls_draw_aa_rrect_glass_px(
                surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px - 3.0f * (float)s,
                fy_px - 3.0f * (float)s, fw_px + 6.0f * (float)s, fh_px + 6.0f * (float)s,
                4.5f * (float)s, 2.0f * (float)s, 0, 0, 0, 0, 140, 188, 238, 150, 130);
            hls_draw_aa_rrect_glass_px(
                surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px - 1.5f * (float)s,
                fy_px - 1.5f * (float)s, fw_px + 3.0f * (float)s, fh_px + 3.0f * (float)s,
                3.0f * (float)s, 1.5f * (float)s, 0, 0, 0, 0, 94, 156, 224, 215, 195);
        }

        /* Crisp white interior + thicker inset top shadow & engraved bezel */
        hls_draw_aa_rrect_vgrad_px(surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px, fy_px, fw_px,
                                   fh_px, 2.5f * (float)s, 242, 243, 246, 255, 255, 255, 255);
        hls_draw_aa_rrect_vgrad_px(surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px + (float)s,
                                   fy_px + (float)s, fw_px - 2.0f * (float)s, 4.0f * (float)s,
                                   1.5f * (float)s, 152, 154, 160, 248, 249, 252, 82);
        hls_classic_draw_bevel_rect_px(surf_base, surf_bpr, surf_w_px, surf_h_px, fx, fy, fw, fh, s,
                                       1, 112, 114, 120, 146, 148, 154, 192, 194, 200);

        int caret_x_pt = fx + 10;
        if (p->pass_len == 0) {
            hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_PLACEHOLDER,
                             "Enter Password", fx + 10, fy, fw - 38, fh, 0, 0, 142, 142, 146, 255);
            caret_x_pt = fx + 9;
        } else {
            size_t max_dots = (size_t)((fw - 42) / 9);
            if (max_dots > 20)
                max_dots = 20;
            size_t dots = p->pass_len > max_dots ? max_dots : p->pass_len;
            float dot_cy = (float)(fy + fh / 2) * (float)s;
            float dot_r = 3.0f * (float)s;
            for (size_t i = 0; i < dots; i++) {
                float dot_cx = (float)(fx + 12 + (int)i * 9) * (float)s;
                hls_draw_aa_circle_px(surf_base, surf_bpr, surf_w_px, surf_h_px, dot_cx, dot_cy,
                                      dot_r, 26, 26, 28, 255);
            }
            caret_x_pt = fx + 12 + ((int)dots - 1) * 9 + 5;
        }

        /* Crisp dark caret when focused */
        if (p->pass_focused && p->caret_visible && caret_x_pt < fx + fw - 30) {
            hls_draw_aa_rrect_vgrad_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                       (float)caret_x_pt * (float)s, (float)(fy + 5) * (float)s,
                                       1.5f * (float)s, (float)(fh - 10) * (float)s, 0.5f, 24, 24,
                                       28, 24, 24, 28, 255);
        }

        /* Bevelled circular submit arrow inside right end of field */
        int scx_pt = fx + fw - 14;
        int scy_pt = fy + fh / 2;
        float scx = (float)scx_pt * (float)s;
        float scy = (float)scy_pt * (float)s;
        float srad = 10.0f * (float)s;
        if (p->pass_len > 0 || p->hover_submit) {
            uint8_t t_r = p->hover_submit ? 116 : 96;
            uint8_t t_g = p->hover_submit ? 178 : 162;
            uint8_t t_b = 246;
            uint8_t b_r = p->hover_submit ? 48 : 38;
            uint8_t b_g = p->hover_submit ? 122 : 108;
            uint8_t b_b = 234;
            hls_draw_aa_circle_vgrad_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy, srad,
                                        t_r, t_g, t_b, b_r, b_g, b_b, 255);
            hls_draw_aa_ring_specular_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy, srad,
                                         1.0f * (float)s, 54, 102, 176, 220, 240);
            (void)hls_draw_symbol_centered_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px,
                                              scx_pt, scy_pt, "arrow.right", 10.5, 255, 255, 255,
                                              255, 0);
        } else {
            hls_draw_aa_circle_vgrad_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy, srad,
                                        244, 244, 244, 212, 212, 212, 255);
            hls_draw_aa_ring_specular_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy, srad,
                                         1.0f * (float)s, 152, 152, 156, 220, 235);
            (void)hls_draw_symbol_centered_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px,
                                              scx_pt, scy_pt, "arrow.right", 10.5, 92, 92, 96, 235,
                                              0);
        }
    }

    /* 2. Inline status / error line beneath password field inside inset box */
    if (ry0 < p->layout.r_status.y + p->layout.r_status.h + 4 && ry1 > p->layout.r_status.y - 4) {
        if (p->status_msg && p->status_msg[0]) {
            uint8_t cr = p->status_is_err ? 180 : 18;
            uint8_t cg = p->status_is_err ? 35 : 107;
            uint8_t cb = p->status_is_err ? 24 : 51;
            hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_HINT,
                             p->status_msg, p->layout.r_status.x, p->layout.r_status.y,
                             p->layout.r_status.w, p->layout.r_status.h, 0, 0, cr, cg, cb, 255);
        } else {
            const char *hint = p->is_lock ? "Enter password to unlock" : "Enter password to log in";
            hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_HINT, hint,
                             p->layout.r_status.x, p->layout.r_status.y, p->layout.r_status.w,
                             p->layout.r_status.h, 0, 0, 108, 108, 112, 255);
        }
    }

    /* 3. Bottom metallic circular Sleep / Restart / Shut Down buttons (Login Screen) */
    if (!p->is_lock && ry0 < p->layout.r_sleep.y + p->layout.r_sleep.h + 8 &&
        ry1 > p->layout.r_sleep.y - 8) {
        hls_classic_draw_power_button(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px,
                                      p->layout.r_sleep, "moon.fill", NULL, "Sleep",
                                      p->hover_sleep);
        hls_classic_draw_power_button(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px,
                                      p->layout.r_restart, "arrow.counterclockwise",
                                      "arrow.clockwise", "Restart", p->hover_restart);
        hls_classic_draw_power_button(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px,
                                      p->layout.r_shutdown, "power", NULL, "Shut Down",
                                      p->hover_shutdown);
    }
}

static void hls_classic_dirty_input(const hls_layout_t *layout, int *x0, int *y0, int *x1,
                                    int *y1) {
    *x0 = layout->r_pass.x - 24;
    *y0 = layout->r_pass.y - 8;
    *x1 = layout->r_pass.x + layout->r_pass.w + 24;
    *y1 = layout->r_status.y + layout->r_status.h + 6;
}

static void hls_classic_dirty_power(const hls_layout_t *layout, int disp_w, int disp_h, int *x0,
                                    int *y0, int *x1, int *y1) {
    (void)disp_w;
    (void)disp_h;
    *x0 = layout->r_card.x + 8;
    *y0 = layout->r_sleep.y - 8;
    *x1 = layout->r_card.x + layout->r_card.w - 8;
    *y1 = layout->r_sleep.y + layout->r_sleep.h + 8;
}

const HLSStyleOps kHLSStyleClassic = {
    .name = "classic",
    .computeLayout = hls_classic_compute_layout,
    .bakeStatic = hls_classic_bake_static,
    .renderRegion = hls_classic_render_region,
    .dirtyRectForInput = hls_classic_dirty_input,
    .dirtyRectForPowerBar = hls_classic_dirty_power,
};
