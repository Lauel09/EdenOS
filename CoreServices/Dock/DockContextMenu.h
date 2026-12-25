/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_CONTEXT_MENU_H
#define DOCK_CONTEXT_MENU_H

void dock_render_ctx_locked(void);
void dock_close_ctx_locked(void);
void dock_open_ctx_locked(int tile_idx);
void dock_execute_ctx_action(int action, const dock_tile_t *target);

#endif /* DOCK_CONTEXT_MENU_H */
