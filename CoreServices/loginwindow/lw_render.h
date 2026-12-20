/* SPDX-License-Identifier: MPL-2.0
 * lw_render.h -- macOS Sonoma/Sequoia-grade Login & Lock Screen Renderer
 *
 * Pure UI rendering layer for CoreServices/loginwindow:
 *  - Atmospheric dithered twilight mountain wallpaper matching desktop-mockup.jpeg
 *  - Transparent premultiplied BGRA Lock Screen overlay over live SkyLight blur
 *  - Crisp 1x/2x Retina CoreText + CoreGraphics typography (zero 5x7 bitmap text)
 *  - CoreUI vector system symbols (person.circle, arrow.right, moon.fill,
 *    arrow.clockwise, power, wifi, battery.100)
 *  - Anti-aliased frosted glass avatar, capsule password pill, and power buttons
 */
#ifndef _LW_RENDER_H_
#define _LW_RENDER_H_

#include <stdint.h>
#include <stddef.h>

typedef struct lw_rect {
    int x, y, w, h;
} lw_rect_t;

typedef struct lw_render_ctx lw_render_ctx_t;

typedef struct lw_render_frame_params {
    int disp_w;
    int disp_h;
    int scale;
    int is_lock;
    const char *display_name;
    const char *username;
    const char *hostname;
    const char *time_str;
    const char *date_str;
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
    lw_rect_t r_clock;
    lw_rect_t r_pass;
    lw_rect_t r_submit;
    lw_rect_t r_sleep;
    lw_rect_t r_restart;
    lw_rect_t r_shutdown;
    lw_rect_t r_status;
} lw_render_frame_params_t;

/* Create/destroy renderer context (caches fonts, CoreUI symbols, static backdrop). */
lw_render_ctx_t *lw_render_create(int disp_w, int disp_h, int scale, int is_lock);
void lw_render_destroy(lw_render_ctx_t *r);

/* Compute responsive macOS Sonoma/Sequoia layout rectangles in logical points. */
void lw_render_compute_layout(int disp_w, int disp_h,
                              lw_rect_t *r_clock,
                              lw_rect_t *r_pass,
                              lw_rect_t *r_submit,
                              lw_rect_t *r_sleep,
                              lw_rect_t *r_restart,
                              lw_rect_t *r_shutdown,
                              lw_rect_t *r_status);

/* Bake static backdrop layer (wallpaper or Lock Screen subtle scrim + top-right
 * status cluster + frosted avatar badge + user display name) once per screen. */
void lw_render_bake_static(lw_render_ctx_t *r, const lw_render_frame_params_t *p);

/* Composite dynamic regions (clock/date, password pill, error pill, power bar)
 * onto IOSurface BGRA8 buffer for logical dirty rect [rx0,ry0)..[rx1,ry1). */
void lw_render_region(lw_render_ctx_t *r,
                      uint8_t *surf_base, size_t surf_bpr,
                      int surf_w_px, int surf_h_px,
                      const lw_render_frame_params_t *p,
                      int rx0, int ry0, int rx1, int ry1);

#endif /* _LW_RENDER_H_ */
