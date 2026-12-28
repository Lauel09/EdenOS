/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_LAYOUT_H
#define DOCK_LAYOUT_H

void dock_update_metrics_locked(dock_state_t *dock);
void dock_sync_window_bounds(dock_state_t *dock);
void dock_compute_layout_locked(dock_state_t *dock);
int dock_in_band_locked(const dock_state_t *dock, int sx, int sy);
int dock_hit_tile_locked(const dock_state_t *dock, int sx, int sy);
const char *dock_tile_type_str(dock_tile_type_t t, int is_pinned);
size_t dock_json_append_escaped(char *dst, size_t pos, size_t cap, const char *s);
void dock_emit_layout_log_locked(const dock_state_t *dock);
uint64_t dock_fnv1a_u64(uint64_t h, uint64_t v);
uint64_t dock_layout_hash_locked(const dock_state_t *dock);

#endif /* DOCK_LAYOUT_H */
