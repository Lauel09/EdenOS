/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_LAYOUT_H
#define DOCK_LAYOUT_H

void dock_update_metrics_locked(void);
void dock_sync_window_bounds(void);
void dock_compute_layout_locked(void);
int dock_in_band_locked(int sx, int sy);
int dock_hit_tile_locked(int sx, int sy);
const char *dock_tile_kind_str(dock_tile_kind_t k);
size_t dock_json_append_escaped(char *dst, size_t pos, size_t cap, const char *s);
void dock_emit_layout_log_locked(void);
uint64_t dock_fnv1a_u64(uint64_t h, uint64_t v);
uint64_t dock_layout_hash_locked(void);

#endif /* DOCK_LAYOUT_H */
