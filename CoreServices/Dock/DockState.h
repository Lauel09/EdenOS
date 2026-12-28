/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_STATE_H
#define DOCK_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DOCK_MAX_TILES 32
#define DOCK_MAX_PINNED 24
#define DOCK_MAX_PINNED_OTHERS 8
#define DOCK_MAX_MINIMIZED_CACHE 24

typedef struct dock_min_cache_entry {
    uint32_t wid;
    pid_t pid;
    char app_name[64];
    char win_title[128];
    char bundle_id[64];
    char app_path[256];
} dock_min_cache_entry_t;

/* Percent-decode a file:// URL or path string and strip any trailing slash
 * (except for root "/"). Used when loading com.apple.dock.plist. */
bool dock_decode_file_url_path(const char *url_or_path, char *out_path, size_t out_sz);

/* Save and load session-scoped minimized window metadata so restarting the Dock
 * preserves minimized tiles, icons, titles, and order. */
bool dock_minimized_cache_save(const char *path, const dock_min_cache_entry_t *entries, int count);
int dock_minimized_cache_load(const char *path, dock_min_cache_entry_t *out_entries, int max_count);

/* Mouse press/release tracking: mouse down only shows pressed state; moving off
 * the pressed tile cancels; mouse up over the same uncancelled tile launches. */
typedef struct dock_press_state {
    int active;
    int cancelled;
    int tile_idx;
} dock_press_state_t;

void dock_press_reset(dock_press_state_t *p);
bool dock_press_begin(dock_press_state_t *p, int tile_idx);
bool dock_press_move(dock_press_state_t *p, int hover_tile_idx);
int dock_press_release(dock_press_state_t *p, int release_tile_idx);
int dock_press_visual_idx(const dock_press_state_t *p);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_STATE_H */
