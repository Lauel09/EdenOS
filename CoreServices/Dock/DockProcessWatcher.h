/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#ifndef DOCK_PROCESS_WATCHER_H
#define DOCK_PROCESS_WATCHER_H

#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dock_proc_watcher dock_proc_watcher_t;
typedef void (*dock_proc_exit_cb)(pid_t pid, void *ctx);

/* Creates a background kqueue(EVFILT_PROC | NOTE_EXIT) watcher that monitors
 * arbitrary running application PIDs (including non-child processes that
 * survived a SkyLightServer restart and therefore never deliver SIGCHLD). */
dock_proc_watcher_t *dock_proc_watcher_create(dock_proc_exit_cb cb, void *ctx);

/* Registers pid for NOTE_EXIT observation. Deduplicates already-watched PIDs.
 * If pid has already exited (ESRCH), removes it and invokes cb(pid, ctx)
 * synchronously before returning 1. Returns 0 when armed or ignored, -1 on error. */
int dock_proc_watcher_watch(dock_proc_watcher_t *w, pid_t pid);

/* Returns 1 if pid is currently tracked in the active watch table. */
int dock_proc_watcher_is_watching(dock_proc_watcher_t *w, pid_t pid);

/* Stops the background thread and releases all resources. */
void dock_proc_watcher_destroy(dock_proc_watcher_t *w);

#ifdef __cplusplus
}
#endif

#endif /* DOCK_PROCESS_WATCHER_H */
