/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_CONTEXT_MENU_H
#define DOCK_CONTEXT_MENU_H

void dock_render_ctx(dock_state_t *dock);
void dock_close_ctx(dock_state_t *dock);
void dock_render_submenu(dock_state_t *dock);
void dock_open_position_submenu(dock_state_t *dock, int parent_row_idx);
void dock_close_submenu(dock_state_t *dock);
void dock_open_ctx(dock_state_t *dock, int tile_idx);
void dock_open_divider_ctx(dock_state_t *dock, int anchor_x, int anchor_y);
void dock_execute_ctx_action(dock_state_t *dock, int action, const dock_tile_t *target);

#endif /* DOCK_CONTEXT_MENU_H */
