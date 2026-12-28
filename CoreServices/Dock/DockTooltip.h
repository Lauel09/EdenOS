/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_TOOLTIP_H
#define DOCK_TOOLTIP_H

void dock_update_tooltip(dock_state_t *dock, int show, const char *text, int anchor_local_x,
                         int icon_top_local);

#endif /* DOCK_TOOLTIP_H */
