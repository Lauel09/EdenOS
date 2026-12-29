/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_PROCESS_TRACKER_H
#define DOCK_PROCESS_TRACKER_H

void on_sigchld(int sig);
int dock_reap_children(void);
void dock_note_app_pid_exit(pid_t pid);
pid_t dock_find_pid_for_app(dock_state_t *dock, const char *app_name, const char *exec_name,
                            char *out_app_path, size_t out_app_sz);
void dock_save_prefs_locked(const dock_state_t *dock);
void dock_reload_prefs_locked(dock_state_t *dock);
int dock_pid_matches_app_path(dock_state_t *dock, pid_t pid, const char *app_path,
                              const char *exec_name);
int dock_collect_pids_for_app_path(dock_state_t *dock, const char *app_path, const char *exec_name,
                                   int include_all, pid_t *out_pids, int max_pids);
pid_t dock_find_pid_for_app_path(dock_state_t *dock, const char *app_path, const char *exec_name);
void dock_mark_surviving_pinned_tiles_locked(dock_state_t *dock);
void dock_add_pin_path_locked(dock_state_t *dock, const char *path);
int dock_remove_pin_path_locked(dock_state_t *dock, const char *path);
int cmp_cstr(const void *a, const void *b);
int dock_str_has_prefix_ci(const char *s, const char *prefix);
int dock_str_has_suffix_ci(const char *s, const char *suffix);
int dock_is_internal_test_harness(const char *name, const char *bundle_id);
int dock_app_bundle_is_test_harness(const char *app_path, const char *entry_name);
void dock_init_pinned_apps_locked(dock_state_t *dock);
void dock_color_for_name(const char *name, uint8_t *r, uint8_t *g, uint8_t *b);
const char *lookup_badge_locked(const dock_state_t *dock, const char *bundle_id, const char *name);
void populate_tile_from_bundle(dock_tile_t *t, const char *app_path);
void dock_launch_tile_async(dock_state_t *dock, const dock_tile_t *src, int start_bounce);

#endif /* DOCK_PROCESS_TRACKER_H */
