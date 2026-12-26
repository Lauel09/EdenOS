/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_LAUNCH_GUARD_H
#define DOCK_LAUNCH_GUARD_H

#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DOCK_LAUNCH_GUARD_SLOTS 16
#define DOCK_LAUNCH_GUARD_PATH_MAX 512
#define DOCK_LAUNCH_GUARD_DEFAULT_WINDOW_MS 300ULL

typedef struct dock_launch_entry {
    char app_path[DOCK_LAUNCH_GUARD_PATH_MAX];
    uint64_t launch_ms;
    uint64_t attempt_token;
    pid_t child_pid;
    int in_flight;
} dock_launch_entry_t;

typedef struct dock_launch_guard {
    dock_launch_entry_t entries[DOCK_LAUNCH_GUARD_SLOTS];
    uint64_t next_token;
    uint64_t window_ms;
} dock_launch_guard_t;

void dock_launch_guard_init(dock_launch_guard_t *g, uint64_t window_ms);

/* Returns 1 if launch attempt is permitted (and writes unique token to *out_token),
 * or 0 if another launch attempt for app_path is already in flight / within cooldown. */
int dock_launch_guard_try_begin(dock_launch_guard_t *g, const char *app_path, uint64_t now_ms,
                                uint64_t *out_token);

/* Completes the launch attempt identified by (app_path, token).
 * On failure (succeeded == 0), immediately clears the entry so a retry is allowed.
 * On success, clears in_flight and binds child_pid (if > 0) for targeted exit clearing. */
void dock_launch_guard_finish(dock_launch_guard_t *g, const char *app_path, uint64_t token,
                              int succeeded, pid_t child_pid);

/* Clears ONLY the entry whose bound child_pid matches exited_pid (unrelated app exits
 * never invalidate another app's launch guard). */
void dock_launch_guard_note_pid_exit(dock_launch_guard_t *g, pid_t exited_pid);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_LAUNCH_GUARD_H */
