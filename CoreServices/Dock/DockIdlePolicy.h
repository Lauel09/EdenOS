/* SPDX-License-Identifier: MPL-2.0 */
/*
 * DockIdlePolicy.h — Pure-C idle runloop, plist stat-cache, and SkyLight IPC
 * throttling policy for CoreServices/Dock (P2-LIVE-63).
 *
 * Included directly by both CoreServices/Dock/main.m and the host ASan/UBSan
 * unit test (tools/tests/unittests/dock/p2_live63_dock_idle_test.c).
 */

#ifndef EDEN_DOCK_IDLE_POLICY_H
#define EDEN_DOCK_IDLE_POLICY_H

#include <stdint.h>
#include <string.h>
#include <sys/stat.h>

/* Runloop slice durations (seconds). */
#define DOCK_IDLE_SLICE_ACTIVE_S 0.016
#define DOCK_IDLE_SLICE_IDLE_S 1.0

/* Polling cadences (milliseconds). */
#define DOCK_IDLE_WIN_LIST_POLL_MS 1000ULL
#define DOCK_IDLE_HOVER_POLL_MS 220ULL
#define DOCK_IDLE_DISP_POLL_MS 5000ULL

typedef struct {
    int exists;
    int64_t mtime_sec;
    int64_t mtime_nsec;
    int64_t size;
    uint64_t ino;
} dock_plist_stat_t;

typedef struct {
    int initialized;
    int dark_mode;
    dock_plist_stat_t last_stat;
} dock_plist_cache_t;

typedef struct {
    uint64_t last_win_list_ms;
    uint64_t last_disp_poll_ms;
    int win_list_initialized;
    int disp_poll_initialized;
} dock_idle_policy_state_t;

static inline void dock_plist_stat_from_path(const char *path, dock_plist_stat_t *out) {
    struct stat st;
    memset(out, 0, sizeof(*out));
    if (!path || path[0] == '\0') {
        return;
    }
    if (stat(path, &st) != 0) {
        return;
    }
    out->exists = 1;
#if defined(__APPLE__)
    out->mtime_sec = (int64_t)st.st_mtimespec.tv_sec;
    out->mtime_nsec = (int64_t)st.st_mtimespec.tv_nsec;
#else
    out->mtime_sec = (int64_t)st.st_mtim.tv_sec;
    out->mtime_nsec = (int64_t)st.st_mtim.tv_nsec;
#endif
    out->size = (int64_t)st.st_size;
    out->ino = (uint64_t)st.st_ino;
}

static inline int dock_plist_stat_equal(const dock_plist_stat_t *a, const dock_plist_stat_t *b) {
    if (a->exists != b->exists) {
        return 0;
    }
    if (!a->exists) {
        return 1;
    }
    return a->mtime_sec == b->mtime_sec && a->mtime_nsec == b->mtime_nsec && a->size == b->size &&
           a->ino == b->ino;
}

static inline int dock_idle_plist_needs_parse(const dock_plist_cache_t *cache,
                                              const dock_plist_stat_t *cur) {
    if (!cache->initialized) {
        return 1;
    }
    return !dock_plist_stat_equal(&cache->last_stat, cur);
}

static inline void dock_idle_plist_record(dock_plist_cache_t *cache, const dock_plist_stat_t *cur,
                                          int dark_mode) {
    cache->initialized = 1;
    cache->dark_mode = dark_mode;
    cache->last_stat = *cur;
}

static inline void dock_idle_policy_init(dock_idle_policy_state_t *st, uint64_t now_ms) {
    st->last_win_list_ms = now_ms;
    st->last_disp_poll_ms = now_ms;
    st->win_list_initialized = 1;
    st->disp_poll_initialized = 1;
}

static inline double dock_idle_compute_slice_s(int bounce_active, int hover_render_pending) {
    return (bounce_active || hover_render_pending) ? DOCK_IDLE_SLICE_ACTIVE_S
                                                   : DOCK_IDLE_SLICE_IDLE_S;
}

static inline int dock_idle_should_sync_harmony(int notify_fired, int plist_changed,
                                                int theme_notif_fired) {
    return (notify_fired || plist_changed || theme_notif_fired) ? 1 : 0;
}

static inline int dock_idle_should_poll_win_list(const dock_idle_policy_state_t *st,
                                                 uint64_t now_ms, int bounce_active,
                                                 int hover_active, int focus_changed,
                                                 int force_refresh) {
    uint64_t interval_ms;
    if (!st->win_list_initialized || focus_changed || force_refresh) {
        return 1;
    }
    interval_ms =
        (bounce_active || hover_active) ? DOCK_IDLE_HOVER_POLL_MS : DOCK_IDLE_WIN_LIST_POLL_MS;
    if (now_ms < st->last_win_list_ms) {
        return 1;
    }
    return (now_ms - st->last_win_list_ms) >= interval_ms ? 1 : 0;
}

static inline void dock_idle_note_win_list_polled(dock_idle_policy_state_t *st, uint64_t now_ms) {
    st->last_win_list_ms = now_ms;
    st->win_list_initialized = 1;
}

static inline int dock_idle_should_poll_display(const dock_idle_policy_state_t *st, uint64_t now_ms,
                                                int display_changed) {
    if (!st->disp_poll_initialized || display_changed) {
        return 1;
    }
    if (now_ms < st->last_disp_poll_ms) {
        return 1;
    }
    return (now_ms - st->last_disp_poll_ms) >= DOCK_IDLE_DISP_POLL_MS ? 1 : 0;
}

static inline void dock_idle_note_display_polled(dock_idle_policy_state_t *st, uint64_t now_ms) {
    st->last_disp_poll_ms = now_ms;
    st->disp_poll_initialized = 1;
}

#endif /* EDEN_DOCK_IDLE_POLICY_H */
