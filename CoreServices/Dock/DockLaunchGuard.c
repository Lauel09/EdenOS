/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */

#include "DockLaunchGuard.h"

#include <string.h>

void dock_launch_guard_init(dock_launch_guard_t *g, uint64_t window_ms) {
    if (!g)
        return;
    memset(g, 0, sizeof(*g));
    g->window_ms = (window_ms > 0) ? window_ms : DOCK_LAUNCH_GUARD_DEFAULT_WINDOW_MS;
}

int dock_launch_guard_try_begin(dock_launch_guard_t *g, const char *app_path, uint64_t now_ms,
                                uint64_t *out_token) {
    if (out_token)
        *out_token = 0;
    if (!g || !app_path || !app_path[0])
        return 1;

    uint64_t window_ms = (g->window_ms > 0) ? g->window_ms : DOCK_LAUNCH_GUARD_DEFAULT_WINDOW_MS;
    int free_slot = -1;
    int oldest_slot = 0;
    uint64_t oldest_ms = UINT64_MAX;

    for (int i = 0; i < DOCK_LAUNCH_GUARD_SLOTS; i++) {
        dock_launch_entry_t *e = &g->entries[i];
        if (e->app_path[0] == '\0') {
            if (free_slot < 0)
                free_slot = i;
            continue;
        }
        if (strcmp(e->app_path, app_path) == 0) {
            int within_window = (now_ms >= e->launch_ms) && ((now_ms - e->launch_ms) < window_ms);
            if (e->in_flight || within_window) {
                return 0;
            }
            uint64_t tok = ++g->next_token;
            if (tok == 0)
                tok = ++g->next_token;
            e->launch_ms = now_ms;
            e->attempt_token = tok;
            e->child_pid = 0;
            e->in_flight = 1;
            if (out_token)
                *out_token = tok;
            return 1;
        }
        if (!e->in_flight && e->launch_ms < oldest_ms) {
            oldest_ms = e->launch_ms;
            oldest_slot = i;
        }
    }

    int slot = (free_slot >= 0) ? free_slot : oldest_slot;
    dock_launch_entry_t *e = &g->entries[slot];
    uint64_t tok = ++g->next_token;
    if (tok == 0)
        tok = ++g->next_token;
    memset(e, 0, sizeof(*e));
    strncpy(e->app_path, app_path, sizeof(e->app_path) - 1);
    e->app_path[sizeof(e->app_path) - 1] = '\0';
    e->launch_ms = now_ms;
    e->attempt_token = tok;
    e->child_pid = 0;
    e->in_flight = 1;
    if (out_token)
        *out_token = tok;
    return 1;
}

void dock_launch_guard_finish(dock_launch_guard_t *g, const char *app_path, uint64_t token,
                              int succeeded, pid_t child_pid) {
    if (!g || !app_path || !app_path[0] || token == 0)
        return;
    for (int i = 0; i < DOCK_LAUNCH_GUARD_SLOTS; i++) {
        dock_launch_entry_t *e = &g->entries[i];
        if (e->app_path[0] == '\0')
            continue;
        if (e->attempt_token == token && strcmp(e->app_path, app_path) == 0) {
            if (!succeeded) {
                memset(e, 0, sizeof(*e));
            } else {
                e->in_flight = 0;
                if (child_pid > 0)
                    e->child_pid = child_pid;
            }
            return;
        }
    }
}

void dock_launch_guard_note_pid_exit(dock_launch_guard_t *g, pid_t exited_pid) {
    if (!g || exited_pid <= 0)
        return;
    for (int i = 0; i < DOCK_LAUNCH_GUARD_SLOTS; i++) {
        dock_launch_entry_t *e = &g->entries[i];
        if (e->app_path[0] != '\0' && e->child_pid == exited_pid) {
            memset(e, 0, sizeof(*e));
        }
    }
}
