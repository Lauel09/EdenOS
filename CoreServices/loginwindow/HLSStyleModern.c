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

#include <eden/HarmonyMetrics.h>

/*
 * HarmonyLoginShell Modern (Golden Gate / Sequoia-inspired) style:
 *  - Clean full-bleed desktop wallpaper (subtle vignette only on Lock Screen)
 *  - Minimal top-right status cluster (Wi-Fi, battery, keyboard layout)
 *  - Top-center day & date ABOVE a large translucent bold clock (~96pt)
 *  - Bottom-center two-state authentication flow (middle wallpaper unobstructed):
 *      State 1 (User Switcher): vertical stack of circular avatars + usernames
 *      State 2 (Password Prompt): centered circular avatar, compact dark frosted
 *      glass capsule password pill, and subtle hint / status below
 *  - Power buttons (Sleep / Restart / Shut Down) omitted from the main screen
 */

static void hls_modern_compute_layout(int disp_w, int disp_h, int is_lock, int user_count,
                                      hls_layout_t *out) {
    (void)is_lock;
    int W = disp_w;
    int H = disp_h;
    int cx = W / 2;

    out->r_card = (hls_rect_t){0, 0, W, H};
    out->r_inset = (hls_rect_t){0, 0, 0, 0};

    /* Top-center day/date above large bold clock */
    int clock_w = (W >= 560) ? 520 : (W - 2 * (int)HM_SPACING_LG_PT);
    int clock_y = (H * 7) / 100;
    if (clock_y < 42)
        clock_y = 42;
    out->r_clock = (hls_rect_t){cx - clock_w / 2, clock_y, clock_w, 152};

    /* State 2: bottom-center circular avatar + compact dark frosted password pill */
    int avatar_d = 54;
    int pill_w = 186;
    int pill_h = 30;
    int status_h = 26;
    int bottom_margin = 44;

    int status_y = H - bottom_margin - status_h;
    int pill_y = status_y - 10 - pill_h;
    int avatar_y = pill_y - 16 - avatar_d;
    if (avatar_y < clock_y + 168) {
        avatar_y = clock_y + 168;
        pill_y = avatar_y + avatar_d + 16;
        status_y = pill_y + pill_h + 10;
    }

    out->r_avatar = (hls_rect_t){cx - avatar_d / 2, avatar_y, avatar_d, avatar_d};
    out->r_pass = (hls_rect_t){cx - pill_w / 2, pill_y, pill_w, pill_h};
    out->r_submit = (hls_rect_t){out->r_pass.x + pill_w - 27, pill_y + 3, 24, 24};

    int status_w = (W >= 420) ? 380 : (W - 2 * (int)HM_SPACING_LG_PT);
    out->r_status = (hls_rect_t){cx - status_w / 2, status_y, status_w, status_h};

    /* State 1: bottom-center vertical user switcher list */
    int n = user_count;
    if (n < 0)
        n = 0;
    if (n > HLS_MAX_USERS)
        n = HLS_MAX_USERS;
    out->user_row_count = n;

    int row_w = 216;
    int row_h = 56;
    int stack_h = n * row_h;
    int stack_y = H - 48 - stack_h;
    if (stack_y < clock_y + 168)
        stack_y = clock_y + 168;
    int row_x = cx - 78;
    if (row_x < (int)HM_SPACING_LG_PT)
        row_x = (int)HM_SPACING_LG_PT;
    if (row_x + row_w > W - (int)HM_SPACING_LG_PT)
        row_x = W - (int)HM_SPACING_LG_PT - row_w;

    for (int i = 0; i < n; i++) {
        out->r_user_rows[i] = (hls_rect_t){row_x, stack_y + i * row_h, row_w, row_h};
    }

    /* Power buttons omitted from Modern main screen */
    out->r_sleep = (hls_rect_t){0, 0, 0, 0};
    out->r_restart = (hls_rect_t){0, 0, 0, 0};
    out->r_shutdown = (hls_rect_t){0, 0, 0, 0};
}

static void hls_modern_bake_status_cluster(hls_ctx_t *ctx, const hls_frame_params_t *p) {
    uint8_t *base = (uint8_t *)ctx->static_buf;
    size_t bpr = (size_t)ctx->surf_w * 4;
    int W_px = ctx->surf_w;
    int H_px = ctx->surf_h;
    int s = ctx->scale;

    int cy_pt = 22;
    int rx = p->disp_w - 20;

    /* Wi-Fi */
    rx -= 10;
    (void)hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, rx, cy_pt, "wifi", 15.0, 255, 255,
                                      255, 232, 1);
    rx -= 24;

    /* Battery */
    (void)hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, rx, cy_pt, "battery.100", 16.0,
                                      255, 255, 255, 232, 1);
    rx -= 26;

    /* Keyboard layout pill */
    int kb_w = 24, kb_h = 16;
    rx -= kb_w;
    hls_draw_aa_rrect_glass_px(base, bpr, W_px, H_px, (float)rx * (float)s,
                               (float)(cy_pt - kb_h / 2) * (float)s, (float)kb_w * (float)s,
                               (float)kb_h * (float)s, 3.5f * (float)s, 1.0f * (float)s, 255, 255,
                               255, 24, 255, 255, 255, 132, 92);
    hls_draw_text_pt(ctx, base, bpr, W_px, H_px, HLS_FONT_HINT, "US", rx, cy_pt - kb_h / 2, kb_w,
                     kb_h, 1, 0, 255, 255, 255, 232);
}

static void hls_modern_bake_static(hls_ctx_t *ctx, const hls_frame_params_t *p) {
    if (!ctx || !ctx->static_buf || !p)
        return;

    int loaded = hls_load_desktop_wallpaper(p->username, ctx->static_buf, (uint32_t)ctx->surf_w,
                                            (uint32_t)ctx->surf_h);
    if (loaded) {
        if (ctx->is_lock) {
            hls_apply_lock_vignette(ctx->static_buf, (uint32_t)ctx->surf_w, (uint32_t)ctx->surf_h);
        }
    } else if (ctx->is_lock) {
        hls_bake_lock_scrim(ctx->static_buf, (uint32_t)ctx->surf_w, (uint32_t)ctx->surf_h);
    } else {
        hls_bake_twilight_wallpaper(ctx->static_buf, (uint32_t)ctx->surf_w, (uint32_t)ctx->surf_h);
    }

    hls_modern_bake_status_cluster(ctx, p);
}

static void hls_modern_draw_avatar_circle(hls_ctx_t *ctx, uint8_t *base, size_t bpr, int W_px,
                                          int H_px, int cx_pt, int cy_pt, int rad_pt,
                                          int highlighted) {
    int s = ctx->scale;
    float acx = (float)cx_pt * (float)s;
    float acy = (float)cy_pt * (float)s;
    float arad = (float)rad_pt * (float)s;

    hls_draw_aa_circle_shadow_px(base, bpr, W_px, H_px, acx, acy + 3.0f * (float)s,
                                 arad - 1.0f * (float)s, 10.0f * (float)s, 92);

    int x0 = (int)floorf(acx - arad - 1.5f);
    int x1 = (int)ceilf(acx + arad + 1.5f);
    int y0 = (int)floorf(acy - arad - 1.5f);
    int y1 = (int)ceilf(acy + arad + 1.5f);
    if (x0 < 0)
        x0 = 0;
    if (y0 < 0)
        y0 = 0;
    if (x1 > W_px)
        x1 = W_px;
    if (y1 > H_px)
        y1 = H_px;

    float hi_cx = acx - arad * 0.28f;
    float hi_cy = acy - arad * 0.34f;

    for (int py = y0; py < y1; py++) {
        float fy = (float)py + 0.5f;
        float dy = fy - acy;
        float ny = hls_clampf((dy / arad) * 0.5f + 0.5f, 0.0f, 1.0f);
        for (int px = x0; px < x1; px++) {
            float fx = (float)px + 0.5f;
            float dx = fx - acx;
            float d = sqrtf(dx * dx + dy * dy);
            float cov = hls_clampf(arad - d + 0.5f, 0.0f, 1.0f);
            if (cov <= 0.0f)
                continue;

            float hdx = fx - hi_cx;
            float hdy = fy - hi_cy;
            float hd = sqrtf(hdx * hdx + hdy * hdy) / (arad * 1.45f);
            float glow = hls_clampf(1.0f - hd, 0.0f, 1.0f);
            glow = glow * glow;

            float gr = hls_lerpf(62.0f, 34.0f, ny) + glow * 44.0f;
            float gg = hls_lerpf(74.0f, 44.0f, ny) + glow * 48.0f;
            float gb = hls_lerpf(108.0f, 70.0f, ny) + glow * 56.0f;
            uint8_t ga = (uint8_t)(cov * (highlighted ? 220.0f : 196.0f) + 0.5f);

            hls_put_px(base, bpr, W_px, H_px, px, py, (uint8_t)hls_clampf(gr + 0.5f, 0.0f, 255.0f),
                       (uint8_t)hls_clampf(gg + 0.5f, 0.0f, 255.0f),
                       (uint8_t)hls_clampf(gb + 0.5f, 0.0f, 255.0f), ga);
        }
    }

    hls_draw_aa_ring_specular_px(base, bpr, W_px, H_px, acx, acy, arad,
                                 (highlighted ? 1.6f : 1.15f) * (float)s, 255, 255, 255,
                                 highlighted ? 224 : 158, highlighted ? 120 : 68);

    double sym_pt = (double)rad_pt * 1.08;
    if (!hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, cx_pt, cy_pt, "person.fill",
                                     sym_pt, 255, 255, 255, 240, 1)) {
        (void)hls_draw_symbol_centered_pt(ctx, base, bpr, W_px, H_px, cx_pt, cy_pt, "person.circle",
                                          sym_pt * 1.12, 255, 255, 255, 236, 1);
    }
}

static void hls_modern_render_switcher(hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr,
                                       int surf_w_px, int surf_h_px, const hls_frame_params_t *p,
                                       int ry0, int ry1) {
    int s = ctx->scale;
    int n = p->user_count;
    if (n > p->layout.user_row_count)
        n = p->layout.user_row_count;
    if (n > HLS_MAX_USERS)
        n = HLS_MAX_USERS;

    for (int i = 0; i < n; i++) {
        hls_rect_t r = p->layout.r_user_rows[i];
        if (ry1 <= r.y - 8 || ry0 >= r.y + r.h + 8)
            continue;

        int is_hover = (i == p->hover_user);
        int is_sel = (i == p->selected_user);

        if (is_hover) {
            hls_draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                       (float)r.x * (float)s, (float)(r.y + 3) * (float)s,
                                       (float)r.w * (float)s, (float)(r.h - 6) * (float)s,
                                       (float)((r.h - 6) / 2) * (float)s, 1.0f * (float)s, 255, 255,
                                       255, 28, 255, 255, 255, 92, 46);
        }

        int acx = r.x + 28;
        int acy = r.y + r.h / 2;
        hls_modern_draw_avatar_circle(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, acx, acy, 21,
                                      is_hover || is_sel);

        const char *label = "User";
        if (p->users && p->users[i].display_name && p->users[i].display_name[0])
            label = p->users[i].display_name;
        else if (p->users && p->users[i].username && p->users[i].username[0])
            label = p->users[i].username;

        hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_USERNAME, label,
                         r.x + 60, r.y, r.w - 66, r.h, 0, 1, 255, 255, 255, is_hover ? 255 : 242);
    }
}

static void hls_modern_render_password_prompt(hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr,
                                              int surf_w_px, int surf_h_px,
                                              const hls_frame_params_t *p, int ry0, int ry1) {
    int s = ctx->scale;
    int cx = p->disp_w / 2;

    /* 1. Centered circular user avatar */
    hls_rect_t ra = p->layout.r_avatar;
    if (ry0 < ra.y + ra.h + 14 && ry1 > ra.y - 14) {
        hls_modern_draw_avatar_circle(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px,
                                      ra.x + ra.w / 2, ra.y + ra.h / 2, ra.w / 2, 0);
    }

    /* 2. Compact dark frosted glass capsule password pill */
    int fx = p->layout.r_pass.x + p->shake_dx;
    int fy = p->layout.r_pass.y;
    int fw = p->layout.r_pass.w;
    int fh = p->layout.r_pass.h;
    if (ry0 < fy + fh + 14 && ry1 > fy - 14) {
        float fx_px = (float)fx * (float)s;
        float fy_px = (float)fy * (float)s;
        float fw_px = (float)fw * (float)s;
        float fh_px = (float)fh * (float)s;
        float fr_px = fh_px * 0.5f;

        hls_draw_aa_rrect_shadow_px(surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px,
                                    fy_px + 2.5f * (float)s, fw_px, fh_px, fr_px, 8.0f * (float)s,
                                    72);

        hls_draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px, fx_px, fy_px, fw_px,
                                   fh_px, fr_px, 1.0f * (float)s, 26, 28, 34, 128, 255, 255, 255,
                                   78, 34);

        int caret_x_pt = fx + 14;
        if (p->pass_len == 0) {
            hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_PLACEHOLDER,
                             "Enter Password", fx + 14, fy, fw - 38, fh, 0, 0, 255, 255, 255, 148);
            caret_x_pt = fx + 12;
        } else {
            size_t dots = p->pass_len > 14 ? 14 : p->pass_len;
            float dot_cy = (float)(fy + fh / 2) * (float)s;
            float dot_r = 3.0f * (float)s;
            for (size_t i = 0; i < dots; i++) {
                float dot_cx = (float)(fx + 16 + (int)i * 9) * (float)s;
                hls_draw_aa_circle_px(surf_base, surf_bpr, surf_w_px, surf_h_px, dot_cx, dot_cy,
                                      dot_r, 255, 255, 255, 246);
            }
            caret_x_pt = fx + 16 + ((int)dots - 1) * 9 + 5;
        }

        if (p->pass_focused && p->caret_visible && caret_x_pt < fx + fw - 32) {
            hls_draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                       (float)caret_x_pt * (float)s, (float)(fy + 7) * (float)s,
                                       1.8f * (float)s, (float)(fh - 14) * (float)s,
                                       0.9f * (float)s, 0.0f, 255, 255, 255, 240, 0, 0, 0, 0, 0);
        }

        if (p->pass_len > 0 || p->hover_submit) {
            int scx_pt = fx + fw - 15;
            int scy_pt = fy + fh / 2;
            float scx = (float)scx_pt * (float)s;
            float scy = (float)scy_pt * (float)s;
            float srad = 10.5f * (float)s;
            uint8_t bg_a = p->hover_submit ? 148 : 96;
            hls_draw_aa_circle_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy, srad, 255,
                                  255, 255, bg_a);
            hls_draw_aa_ring_specular_px(surf_base, surf_bpr, surf_w_px, surf_h_px, scx, scy, srad,
                                         1.0f * (float)s, 255, 255, 255, 184, 92);
            (void)hls_draw_symbol_centered_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px,
                                              scx_pt, scy_pt, "arrow.right", 11.0, 255, 255, 255,
                                              252, 0);
        }
    }

    /* 3. Subtle prompt / inline status below pill */
    if (ry0 < p->layout.r_status.y + p->layout.r_status.h + 10 && ry1 > p->layout.r_status.y - 6) {
        if (p->status_msg && p->status_msg[0]) {
            int tw = (int)ceil(hls_measure_text_pt(ctx, HLS_FONT_STATUS, p->status_msg));
            int pw = tw + 24;
            if (pw > p->layout.r_status.w)
                pw = p->layout.r_status.w;
            int ph = 22;
            int px = cx - pw / 2;
            int py = p->layout.r_status.y + 2;

            hls_draw_aa_rrect_shadow_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                        (float)px * (float)s, (float)(py + 2) * (float)s,
                                        (float)pw * (float)s, (float)ph * (float)s,
                                        (float)(ph / 2) * (float)s, 6.0f * (float)s, 54);
            if (p->status_is_err) {
                hls_draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                           (float)px * (float)s, (float)py * (float)s,
                                           (float)pw * (float)s, (float)ph * (float)s,
                                           (float)(ph / 2) * (float)s, 1.0f * (float)s, 218, 52, 58,
                                           198, 255, 175, 178, 150, 82);
            } else {
                hls_draw_aa_rrect_glass_px(surf_base, surf_bpr, surf_w_px, surf_h_px,
                                           (float)px * (float)s, (float)py * (float)s,
                                           (float)pw * (float)s, (float)ph * (float)s,
                                           (float)(ph / 2) * (float)s, 1.0f * (float)s, 42, 162, 92,
                                           192, 185, 255, 205, 140, 76);
            }
            hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_STATUS,
                             p->status_msg, px, py, pw, ph, 1, 0, 255, 255, 255, 252);
        } else {
            const char *hint = p->is_lock ? "Enter Password to Unlock" : "Enter Password";
            hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_HINT, hint,
                             p->layout.r_status.x, p->layout.r_status.y + 2, p->layout.r_status.w,
                             20, 1, 1, 255, 255, 255, 224);
        }
    }
}

static void hls_modern_render_region(hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr,
                                     int surf_w_px, int surf_h_px, const hls_frame_params_t *p,
                                     int rx0, int ry0, int rx1, int ry1) {
    if (!ctx || !ctx->static_buf || !surf_base || !p)
        return;

    int W = p->disp_w;
    int H = p->disp_h;

    hls_blit_static_region(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, W, H, rx0, ry0, rx1,
                           ry1);

    /* 1. Top-center day & date ABOVE large bold translucent clock */
    if (ry0 < p->layout.r_clock.y + p->layout.r_clock.h && ry1 > p->layout.r_clock.y) {
        if (p->date_str && p->date_str[0]) {
            hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_DATE,
                             p->date_str, p->layout.r_clock.x, p->layout.r_clock.y + 4,
                             p->layout.r_clock.w, 26, 1, 1, 255, 255, 255, 242);
        }
        if (p->time_str && p->time_str[0]) {
            hls_draw_text_pt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, HLS_FONT_CLOCK,
                             p->time_str, p->layout.r_clock.x, p->layout.r_clock.y + 30,
                             p->layout.r_clock.w, 108, 1, 2, 245, 248, 255, 226);
        }
    }

    /* 2. Bottom-center: State 1 (User Switcher) vs State 2 (Password Prompt) */
    if (!p->show_password && !p->is_lock && p->user_count > 0) {
        hls_modern_render_switcher(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, p, ry0, ry1);
    } else {
        hls_modern_render_password_prompt(ctx, surf_base, surf_bpr, surf_w_px, surf_h_px, p, ry0,
                                          ry1);
    }
}

static void hls_modern_dirty_input(const hls_layout_t *layout, int *x0, int *y0, int *x1, int *y1) {
    int lx0 = layout->r_pass.x - 40;
    int lx1 = layout->r_pass.x + layout->r_pass.w + 40;
    int ly0 = layout->r_avatar.y - 16;
    int ly1 = layout->r_status.y + layout->r_status.h + 24;

    if (layout->r_status.x - 16 < lx0)
        lx0 = layout->r_status.x - 16;
    if (layout->r_status.x + layout->r_status.w + 16 > lx1)
        lx1 = layout->r_status.x + layout->r_status.w + 16;

    for (int i = 0; i < layout->user_row_count && i < HLS_MAX_USERS; i++) {
        hls_rect_t r = layout->r_user_rows[i];
        if (r.w <= 0 || r.h <= 0)
            continue;
        if (r.x - 16 < lx0)
            lx0 = r.x - 16;
        if (r.x + r.w + 16 > lx1)
            lx1 = r.x + r.w + 16;
        if (r.y - 16 < ly0)
            ly0 = r.y - 16;
        if (r.y + r.h + 16 > ly1)
            ly1 = r.y + r.h + 16;
    }

    *x0 = lx0;
    *y0 = ly0;
    *x1 = lx1;
    *y1 = ly1;
}

static void hls_modern_dirty_power(const hls_layout_t *layout, int disp_w, int disp_h, int *x0,
                                   int *y0, int *x1, int *y1) {
    (void)layout;
    (void)disp_w;
    (void)disp_h;
    *x0 = 0;
    *y0 = 0;
    *x1 = 0;
    *y1 = 0;
}

const HLSStyleOps kHLSStyleModern = {
    .name = "modern",
    .computeLayout = hls_modern_compute_layout,
    .bakeStatic = hls_modern_bake_static,
    .renderRegion = hls_modern_render_region,
    .dirtyRectForInput = hls_modern_dirty_input,
    .dirtyRectForPowerBar = hls_modern_dirty_power,
};
