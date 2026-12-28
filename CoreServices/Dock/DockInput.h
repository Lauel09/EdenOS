/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_INPUT_H
#define DOCK_INPUT_H

int dock_query_cursor(dock_state_t *dock, int *out_x, int *out_y);
void dock_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event);

#endif /* DOCK_INPUT_H */
