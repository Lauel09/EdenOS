/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_WINDOW_TRACKER_H
#define DOCK_WINDOW_TRACKER_H

void dock_owner_record(uint32_t wid, pid_t pid, const char *app_name);
int dock_owner_lookup(uint32_t wid, pid_t *out_pid, char *out_app, size_t out_sz);
void dock_owner_prune(const ca_msg_win_list_rep_t *wl);
int dock_sls_win_list(dock_state_t *dock, ca_msg_win_list_rep_t *out);
int dock_sls_activate(dock_state_t *dock, uint32_t wid, const char *title);
int dock_window_is_aux_or_hidden(const ca_win_info_t *wi);
int dock_title_matches_tile(const char *title, const dock_tile_t *t);
void dock_rebuild_tiles_locked(dock_state_t *dock, const ca_msg_win_list_rep_t *wl);
void dock_write_ready_file_snapshot(dock_state_t *dock);
uint32_t hash_win_list(const ca_msg_win_list_rep_t *wl);

#endif /* DOCK_WINDOW_TRACKER_H */
