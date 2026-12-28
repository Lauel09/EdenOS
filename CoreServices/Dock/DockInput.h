/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_INPUT_H
#define DOCK_INPUT_H

#include <stdbool.h>
#include <stdint.h>

int dock_query_cursor(dock_state_t *dock, int *out_x, int *out_y);
bool dock_process_pointer_frame(dock_state_t *dock, int qx, int qy, uint64_t now_ns);
void dock_hid_cb(void *target, void *refcon, void *sender, IOHIDEventRef event);

#endif /* DOCK_INPUT_H */
