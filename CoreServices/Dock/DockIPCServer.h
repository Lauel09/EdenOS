/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_IPC_SERVER_H
#define DOCK_IPC_SERVER_H

typedef struct dock_ipc_thread_arg {
    dock_state_t *dock;
    mach_port_t svc;
} dock_ipc_thread_arg_t;

void *dock_ipc_thread(void *arg);

#endif /* DOCK_IPC_SERVER_H */
