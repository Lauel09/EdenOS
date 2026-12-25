/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_RENDERER_H
#define DOCK_RENDERER_H

void dock_init_coreui_once(void);
void dock_reload_coretext_fonts(void);
void dock_init_coretext_once(void);
void fill_rrect(uint8_t *base, size_t bpr, int w, int h, int rx, int ry, int rw, int rh, int rad,
                uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void fill_circle(uint8_t *base, size_t bpr, int w, int h, int cx, int cy, float rad, uint8_t r,
                 uint8_t g, uint8_t b, uint8_t a);
double dock_measure_text(const char *utf8, dock_CTFontRef font);
void dock_draw_ct_text(uint8_t *base, size_t bpr, int W, int H, const char *utf8,
                       dock_CTFontRef font, int box_x, int box_y, int box_w, int box_h, int align,
                       double max_width, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
void dock_get_accent_rgb(uint8_t *out_r, uint8_t *out_g, uint8_t *out_b);
int dock_query_sls_dark_mode(void);
int dock_read_global_plist_dark_mode(void);
int dock_sync_harmony_state(int *out_dark, uint32_t *out_family, uint32_t *out_accent,
                            uint32_t *out_blur);
void dock_theme_changed_cb(CFNotificationCenterRef center, void *observer, CFStringRef name,
                           const void *object, CFDictionaryRef userInfo);
IOSurfaceRef dock_create_surface(int w, int h);
void dock_clear_surface(IOSurfaceRef surf);
void dock_set_window_bounds(CGSWindowID wid, int x, int y, int w, int h);
int dock_sls_set_surface(uint32_t wid, IOSurfaceRef surf);
void dock_sls_set_attrs(uint32_t wid, uint32_t mask, int32_t level, uint32_t opaque);
void dock_sls_flush(uint32_t wid, int w, int h);
typedef struct squircle_style {
    uint8_t top_r, top_g, top_b;
    uint8_t bot_r, bot_g, bot_b;
    uint8_t sym_r, sym_g, sym_b;
    const char *symbol;
    int is_generic_app;
} squircle_style_t;

squircle_style_t dock_style_for_app(const char *name, const char *bundle_id, dock_tile_kind_t kind);
void dock_draw_squircle_icon_locked(uint8_t *base, size_t bpr, int W, int H, int tx, int ty, int sz,
                                    int pressed, const squircle_style_t *st);
dock_icon_entry_t *dock_load_icon_locked(const char *app_path);
const char *dock_harmony_icon_id(const char *name, const char *bundle_id);
void dock_draw_app_icon_locked(uint8_t *base, size_t bpr, int W, int H, const char *name,
                               const char *bundle_id, const char *app_path, dock_tile_kind_t kind,
                               int tx, int ty, int sz, int pressed);
void dock_draw_tile_icon_locked(uint8_t *base, size_t bpr, int W, int H, const dock_tile_t *t,
                                int tx, int ty, int sz, int pressed);
int dock_ensure_surface_size(IOSurfaceRef *surf_ptr, int *cur_w, int *cur_h, CGSWindowID wid, int w,
                             int h);
int dock_ensure_popup_window(CGSWindowID *wid_ptr, IOSurfaceRef *surf_ptr, int *surf_w_ptr,
                             int *surf_h_ptr, int init_w, int init_h, int32_t level);
void dock_render_locked(void);

#endif /* DOCK_RENDERER_H */
