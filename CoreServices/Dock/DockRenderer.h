/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_RENDERER_H
#define DOCK_RENDERER_H

void dock_init_coreui_once(void);
void dock_load_live_theme(HSUITheme *out_theme);
void dock_apply_theme_to_state_locked(dock_state_t *dock, const HSUITheme *theme);
void dock_theme_changed_cb(CFNotificationCenterRef center, void *observer, CFStringRef name,
                           const void *object, CFDictionaryRef userInfo);

HSUISurfaceWindow *dock_create_surface_window(dock_state_t *dock, uint32_t surface_kind,
                                              int32_t level, int x_px, int y_px, int w_px, int h_px,
                                              double scale, bool is_overlay,
                                              const HSUITheme *theme);

dock_squircle_style_t dock_style_for_app(const char *name, const char *bundle_id,
                                         dock_tile_type_t type, bool dark_mode);
dock_icon_entry_t *dock_load_icon_locked(dock_state_t *dock, const char *app_path);
const char *dock_harmony_icon_id(const char *name, const char *bundle_id);

void dock_draw_app_icon_canvas(dock_state_t *dock, HSUICanvas *canvas, const HSUITheme *theme,
                               const char *name, const char *bundle_id, const char *app_path,
                               dock_tile_type_t type, HSUIRectPt dst_pt, bool pressed);
void dock_draw_tile_icon_canvas(dock_state_t *dock, HSUICanvas *canvas, const HSUITheme *theme,
                                const dock_tile_t *t, HSUIRectPt dst_pt, bool pressed);
void dock_render(dock_state_t *dock);

#endif /* DOCK_RENDERER_H */
