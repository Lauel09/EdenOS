/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_TRASH_H
#define DOCK_TRASH_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Resolve the user's Trash directory ($HOME/.Trash), creating it if needed. */
bool dock_trash_dir_path(char *out, size_t out_sz);

/* Count items currently in trash_dir (excluding ".", "..", and ".DS_Store").
 * Returns 0 when empty or inaccessible. */
int dock_trash_count_items(const char *trash_dir);

/* Safely move src_path into dst_dir (never deletes directly, never overwrites
 * an existing entry — appends " 2", " 3", ... before the file extension on
 * collision). Handles EXDEV via copy-then-remove fallback. */
bool dock_move_item_to_dir(const char *src_path, const char *dst_dir, char *out_dest,
                           size_t out_dest_sz);

/* Move src_path into trash_dir (never deletes directly). */
bool dock_trash_move_item(const char *src_path, const char *trash_dir, char *out_dest,
                          size_t out_dest_sz);

/* Permanently erase all items inside trash_dir. MUST ONLY be called after
 * explicit user confirmation in the Empty Trash dialog. Never removes trash_dir itself. */
bool dock_trash_empty_dir(const char *trash_dir);

/* True when path is an existing .app bundle directory. */
bool dock_trash_path_is_app_bundle(const char *path);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_TRASH_H */
