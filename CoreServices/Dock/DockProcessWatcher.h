/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_PROCESS_WATCHER_H
#define DOCK_PROCESS_WATCHER_H

#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dock_proc_watcher dock_proc_watcher_t;
typedef void (*dock_proc_exit_cb)(pid_t pid, void *ctx);

/* Process identity snapshot used to distinguish a dead/exiting PID from a
 * newly spawned process that reused the same PID number. */
typedef struct dock_proc_identity {
    int alive; /* 1 if process exists and is not a zombie; 0 if missing/zombie */
    int has_start_time;
    int64_t start_sec;
    int32_t start_usec;
} dock_proc_identity_t;

typedef int (*dock_proc_probe_fn)(pid_t pid, dock_proc_identity_t *out, void *ctx);

/* Creates a background kqueue(EVFILT_PROC | NOTE_EXIT) watcher that monitors
 * arbitrary running application PIDs (including non-child processes that
 * survived a SkyLightServer restart and therefore never deliver SIGCHLD). */
dock_proc_watcher_t *dock_proc_watcher_create(dock_proc_exit_cb cb, void *ctx);

/* Overrides the process identity probe (used by unit tests for deterministic
 * PID reuse testing). Pass NULL to restore the default sysctl(KERN_PROC_PID) probe. */
void dock_proc_watcher_set_probe(dock_proc_watcher_t *w, dock_proc_probe_fn probe, void *ctx);

/* Registers pid for NOTE_EXIT observation. Deduplicates already-watched PIDs.
 * If pid has already exited (ESRCH/zombie), records it in the dead-suppression
 * table and invokes cb(pid, ctx) AT MOST ONCE while its window remains listed,
 * returning 1 on that first notification and 0 on subsequent calls.
 * If a dead PID is later reused by a live process with a new start time,
 * clears suppression and watches the new process normally.
 * Returns 0 when armed or ignored/suppressed, 1 on first dead notification, -1 on error. */
int dock_proc_watcher_watch(dock_proc_watcher_t *w, pid_t pid);

/* Syncs the watcher against the current live window list's running PIDs:
 * prunes dead-suppressed PIDs that are no longer present in the window list
 * (so future PID reuse starts clean) and watches all listed PIDs. */
void dock_proc_watcher_sync_pids(dock_proc_watcher_t *w, const pid_t *pids, int count);

/* Returns 1 if pid is currently tracked in the active watch table. */
int dock_proc_watcher_is_watching(dock_proc_watcher_t *w, pid_t pid);

/* Returns 1 if pid is currently suppressed in the dead table. */
int dock_proc_watcher_is_dead_suppressed(dock_proc_watcher_t *w, pid_t pid);

/* Stops the background thread and releases all resources. */
void dock_proc_watcher_destroy(dock_proc_watcher_t *w);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_PROCESS_WATCHER_H */
