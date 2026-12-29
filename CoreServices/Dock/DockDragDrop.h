/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_DRAG_DROP_H
#define DOCK_DRAG_DROP_H

#include <stdbool.h>
#include <stdint.h>

/* Build dock_drag_tile_ref_t array from dock->tiles under dock->lock. */
int dock_build_drag_tile_refs_locked(const dock_state_t *dock, dock_drag_tile_ref_t *out,
                                     int max_count);

/* Refresh ~/.Trash item count (zero idle polling; called on startup, drops, and Empty Trash). */
void dock_refresh_trash_count(dock_state_t *dock);

/* Floating drag ghost window for internal Dock tile drags (with "Remove" badge). */
void dock_drag_update_ghost(dock_state_t *dock);
void dock_drag_hide_ghost(dock_state_t *dock);

/* Empty Trash Harmony confirmation dialog (never deletes without confirmation). */
void dock_open_empty_trash_confirm(dock_state_t *dock);
void dock_close_empty_trash_confirm(dock_state_t *dock);
void dock_render_confirm(dock_state_t *dock);
int dock_confirm_hit_button_locked(const dock_state_t *dock, int sx, int sy);
void dock_confirm_handle_click(dock_state_t *dock, int sx, int sy);

/* Open a folder (e.g. ~/.Trash) in Atlas, or open dropped file(s) with an app. */
void dock_open_folder_in_atlas(dock_state_t *dock, const char *folder_path);
bool dock_open_files_with_app(dock_state_t *dock, const char *app_path, const char *const *paths,
                              int path_count);

/* Event-driven kqueue/vnode watcher on ~/.Trash (zero polling). */
void dock_trash_watch_start(dock_state_t *dock);
void dock_trash_watch_stop(dock_state_t *dock);

/* SkyLightServer cross-process drag-and-drop receiver (SLSDragRegisterPort). */
void dock_ext_drag_start(dock_state_t *dock);
void dock_ext_drag_stop(dock_state_t *dock);

#endif /* DOCK_DRAG_DROP_H */
