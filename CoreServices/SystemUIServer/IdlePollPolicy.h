/* SPDX-License-Identifier: MPL-2.0
 * CoreServices/SystemUIServer/IdlePollPolicy.h
 *
 * Pure-C idle runloop wait & poll-gating policy shared by SystemUIServer and
 * loginwindow (P2-LIVE-63).
 *
 * Eliminates unconditional 4 Hz (SystemUIServer) and 20 Hz (loginwindow) idle
 * wakeups, Mach IPCs, and plist re-reads while keeping clock minute boundaries,
 * lock/unlock, theme switches, active menus/popovers, and SIGCHLD restarts
 * immediate.
 */
#ifndef EDEN_SYSTEMUISERVER_IDLE_POLL_POLICY_H
#define EDEN_SYSTEMUISERVER_IDLE_POLL_POLICY_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>

#ifdef __cplusplus
extern "C" {
#endif

/* SystemUIServer idle/active runloop wait intervals (seconds). */
#define SUI_IDLE_WAIT_MAX_S 1.0
#define SUI_IDLE_WAIT_ACTIVE_S 0.05
#define SUI_IDLE_WAIT_MIN_S 0.01

/* SystemUIServer fallback poll intervals (milliseconds). */
#define SUI_IDLE_COMP_FALLBACK_MS 1000LL
#define SUI_IDLE_MENU_FALLBACK_MS 5000LL

/* loginwindow Phase 2 idle/active runloop wait intervals (seconds). */
#define LW_IDLE_WAIT_MAX_S 1.0
#define LW_IDLE_WAIT_ACTIVE_S 0.05

typedef struct sui_plist_stat {
    int valid;
    int64_t mtime_sec;
    int64_t mtime_nsec;
    int64_t size;
} sui_plist_stat_t;

typedef struct sui_idle_policy_state {
    int has_comp_query;
    int64_t last_comp_query_ms;

    int has_harmony_sync;
    sui_plist_stat_t last_plist_stat;

    int has_menu_query;
    int has_focused_wid;
    uint32_t last_focused_wid;
    int64_t last_menu_query_ms;
} sui_idle_policy_state_t;

static inline void sui_idle_policy_init(sui_idle_policy_state_t *st) {
    if (!st)
        return;
    memset(st, 0, sizeof(*st));
}

static inline int sui_plist_stat_from_path(const char *path, sui_plist_stat_t *out) {
    if (!out)
        return 0;
    memset(out, 0, sizeof(*out));
    if (!path || !path[0])
        return 0;
    struct stat sb;
    if (stat(path, &sb) != 0)
        return 0;
    out->valid = 1;
    out->size = (int64_t)sb.st_size;
#if defined(__APPLE__)
    out->mtime_sec = (int64_t)sb.st_mtimespec.tv_sec;
    out->mtime_nsec = (int64_t)sb.st_mtimespec.tv_nsec;
#else
    out->mtime_sec = (int64_t)sb.st_mtim.tv_sec;
    out->mtime_nsec = (int64_t)sb.st_mtim.tv_nsec;
#endif
    return 1;
}

static inline int sui_plist_stat_changed(const sui_plist_stat_t *prev,
                                         const sui_plist_stat_t *cur) {
    if (!prev || !cur)
        return 0;
    if (prev->valid != cur->valid)
        return 1;
    if (!cur->valid)
        return 0;
    return (prev->mtime_sec != cur->mtime_sec || prev->mtime_nsec != cur->mtime_nsec ||
            prev->size != cur->size)
               ? 1
               : 0;
}

/* Compute SystemUIServer CFRunLoopRunInMode wait slice (seconds).
 * Clamps to secs_to_min near the minute boundary; uses 0.05s only when a menu,
 * popover, or animation is active, and 1.0s at idle. */
static inline double sui_idle_compute_wait_s(double secs_to_min, int menu_open, int popover_open,
                                             int anim_active) {
    if (secs_to_min <= 0.0 || secs_to_min > 60.0)
        secs_to_min = 60.0;
    double wait_s =
        (menu_open || popover_open || anim_active) ? SUI_IDLE_WAIT_ACTIVE_S : SUI_IDLE_WAIT_MAX_S;
    if (secs_to_min < wait_s)
        wait_s = secs_to_min;
    if (wait_s < SUI_IDLE_WAIT_MIN_S)
        wait_s = SUI_IDLE_WAIT_MIN_S;
    return wait_s;
}

/* Gate sui_query_comp_state() on lock/harmony notifications or >= 1s fallback. */
static inline int sui_idle_should_query_comp_state(const sui_idle_policy_state_t *st,
                                                   int lock_notified, int harmony_notified,
                                                   int64_t now_ms) {
    if (!st || !st->has_comp_query)
        return 1;
    if (lock_notified || harmony_notified)
        return 1;
    if (now_ms < st->last_comp_query_ms ||
        (now_ms - st->last_comp_query_ms) >= SUI_IDLE_COMP_FALLBACK_MS)
        return 1;
    return 0;
}

static inline void sui_idle_note_comp_queried(sui_idle_policy_state_t *st, int64_t now_ms) {
    if (!st)
        return;
    st->has_comp_query = 1;
    st->last_comp_query_ms = now_ms;
}

/* Gate sui_sync_harmony_prefs() on harmony_notified, SkyLight dark-mode flip,
 * or .GlobalPreferences.plist stat() mtime/size change. */
static inline int sui_idle_should_sync_harmony_prefs(const sui_idle_policy_state_t *st,
                                                     int harmony_notified,
                                                     const sui_plist_stat_t *cur_stat, int sls_dark,
                                                     int cur_dark) {
    if (!st || !st->has_harmony_sync)
        return 1;
    if (harmony_notified)
        return 1;
    if (sls_dark >= 0 && sls_dark != cur_dark)
        return 1;
    if (cur_stat != NULL && sui_plist_stat_changed(&st->last_plist_stat, cur_stat))
        return 1;
    return 0;
}

static inline void sui_idle_note_harmony_synced(sui_idle_policy_state_t *st,
                                                const sui_plist_stat_t *cur_stat) {
    if (!st)
        return;
    st->has_harmony_sync = 1;
    if (cur_stat != NULL)
        st->last_plist_stat = *cur_stat;
}

/* Gate sui_query_wm_active_menu() on focused-window change (via
 * SLSGetFocusedWindowIDCached()) or slow >= 2s (5s) safety fallback. */
static inline int sui_idle_should_query_wm_menu(const sui_idle_policy_state_t *st,
                                                int focus_query_ok, uint32_t focused_wid,
                                                int64_t now_ms) {
    if (!st || !st->has_menu_query)
        return 1;
    if (focus_query_ok && (!st->has_focused_wid || focused_wid != st->last_focused_wid))
        return 1;
    if (now_ms < st->last_menu_query_ms ||
        (now_ms - st->last_menu_query_ms) >= SUI_IDLE_MENU_FALLBACK_MS)
        return 1;
    return 0;
}

static inline void sui_idle_note_menu_queried(sui_idle_policy_state_t *st, int focus_query_ok,
                                              uint32_t focused_wid, int64_t now_ms) {
    if (!st)
        return;
    st->has_menu_query = 1;
    st->last_menu_query_ms = now_ms;
    if (focus_query_ok) {
        st->has_focused_wid = 1;
        st->last_focused_wid = focused_wid;
    }
}

/* Compute loginwindow Phase 2 CFRunLoopRunInMode wait slice (seconds).
 * Uses 1.0s at idle (waking immediately on SIGCHLD/control-socket/HID) and
 * 0.05s only when a transition or action is pending. */
static inline double lw_idle_compute_wait_s(int pending_transition) {
    return pending_transition ? LW_IDLE_WAIT_ACTIVE_S : LW_IDLE_WAIT_MAX_S;
}

#ifdef __cplusplus
}
#endif

#endif /* EDEN_SYSTEMUISERVER_IDLE_POLL_POLICY_H */
