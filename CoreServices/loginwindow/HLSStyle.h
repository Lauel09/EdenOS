/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2027
 */

#ifndef HARMONY_LOGIN_SHELL_STYLE_H
#define HARMONY_LOGIN_SHELL_STYLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HLS_MAX_USERS 8

typedef struct hls_rect {
    int x, y, w, h;
} hls_rect_t;

typedef struct hls_user_entry {
    const char *username;
    const char *display_name;
} hls_user_entry_t;

typedef struct hls_layout {
    hls_rect_t r_card;     /* Centered card bounds (Classic) or full screen (Modern) */
    hls_rect_t r_inset;    /* Recessed user box (Classic) or zero rect (Modern) */
    hls_rect_t r_clock;    /* Top clock region (Modern) or zero rect (Classic) */
    hls_rect_t r_avatar;   /* Clickable user avatar (Modern State 2) or zero rect */
    hls_rect_t r_pass;     /* Password input box */
    hls_rect_t r_submit;   /* Password submit button */
    hls_rect_t r_sleep;    /* Sleep button (Classic) or zero rect (Modern) */
    hls_rect_t r_restart;  /* Restart button (Classic) or zero rect (Modern) */
    hls_rect_t r_shutdown; /* Shut Down button (Classic) or zero rect (Modern) */
    hls_rect_t r_status;   /* Inline status / error region */
    hls_rect_t r_user_rows[HLS_MAX_USERS]; /* Clickable rows in Modern user switcher */
    int user_row_count;
} hls_layout_t;

typedef struct hls_ctx hls_ctx_t;

typedef struct hls_frame_params {
    int disp_w;
    int disp_h;
    int scale;
    int is_lock;
    const char *display_name;
    const char *username;
    const char *hostname;
    const char *time_str;
    const char *date_str;
    const hls_user_entry_t *users;
    int user_count;
    int selected_user;
    int show_password; /* 0 = Modern user switcher, 1 = password prompt */
    int hover_user;    /* -1 = none, 0..user_count-1 = hovered switcher row */
    size_t pass_len;
    int pass_focused;
    int caret_visible;
    int shake_dx;
    const char *status_msg;
    int status_is_err;
    int hover_submit;
    int hover_sleep;
    int hover_restart;
    int hover_shutdown;
    hls_layout_t layout;
} hls_frame_params_t;

/*
 * Stateless HarmonyLoginShell (HLS) style interface.
 *
 * Each theme supplies a style name via the HarmonyTheme catalog key
 * "loginScreen.style" ("modern" | "classic"). Styles compute layout and
 * perform drawing only; they keep no mutable global state.
 */
typedef struct HLSStyleOps {
    const char *name;

    /* Compute layout rectangles in logical points for the display dimensions. */
    void (*computeLayout)(int disp_w, int disp_h, int is_lock, int user_count, hls_layout_t *out);

    /* Bake the static backdrop layer (wallpaper, chrome, branding, avatar) once. */
    void (*bakeStatic)(hls_ctx_t *ctx, const hls_frame_params_t *p);

    /* Composite dynamic regions onto the IOSurface BGRA8 buffer for [rx0,ry0)..[rx1,ry1). */
    void (*renderRegion)(hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr, int surf_w_px,
                         int surf_h_px, const hls_frame_params_t *p, int rx0, int ry0, int rx1,
                         int ry1);

    /* Dirty rectangle in logical points to redraw when password/caret/status changes. */
    void (*dirtyRectForInput)(const hls_layout_t *layout, int *x0, int *y0, int *x1, int *y1);

    /* Dirty rectangle in logical points to redraw when power-button hover changes. */
    void (*dirtyRectForPowerBar)(const hls_layout_t *layout, int disp_w, int disp_h, int *x0,
                                 int *y0, int *x1, int *y1);
} HLSStyleOps;

extern const HLSStyleOps kHLSStyleModern;
extern const HLSStyleOps kHLSStyleClassic;

/* Resolve a login-screen style by name ("modern" | "classic"). Falls back to modern. */
const HLSStyleOps *HLSStyleResolve(const char *styleName);

/* Resolve the active user's Harmony theme and its "loginScreen.style" via SkyLight /
 * org.edenos.Harmony.plist and CoreUI. Never hardcodes theme checks in callers. */
const HLSStyleOps *HLSResolveStyleForUser(uint32_t cid, const char *username, char *outThemeId,
                                          size_t themeIdCap, char *outStyleName,
                                          size_t styleNameCap);

/* Lifecycle & dispatch helpers. */
hls_ctx_t *hls_create(int disp_w, int disp_h, int scale, int is_lock, const HLSStyleOps *style);
void hls_destroy(hls_ctx_t *ctx);
const HLSStyleOps *hls_get_style(const hls_ctx_t *ctx);
void hls_compute_layout(const HLSStyleOps *style, int disp_w, int disp_h, int is_lock,
                        int user_count, hls_layout_t *out);
void hls_bake_static(hls_ctx_t *ctx, const hls_frame_params_t *p);
void hls_render_region(hls_ctx_t *ctx, uint8_t *surf_base, size_t surf_bpr, int surf_w_px,
                       int surf_h_px, const hls_frame_params_t *p, int rx0, int ry0, int rx1,
                       int ry1);

#ifdef __cplusplus
}
#endif

#endif /* HARMONY_LOGIN_SHELL_STYLE_H */
