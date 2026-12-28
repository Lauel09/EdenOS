/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_STACK_POPOVER_H
#define DOCK_STACK_POPOVER_H

void dock_render_stack(dock_state_t *dock);
void dock_close_stack(dock_state_t *dock);
void dock_open_stack_for_tile(dock_state_t *dock, int tile_idx);

#endif /* DOCK_STACK_POPOVER_H */
