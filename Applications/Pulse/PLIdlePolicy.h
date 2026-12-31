/* SPDX-License-Identifier: GPL-3.0-only */
/* Additional permission: LICENSES/EdenOS-app-exception.txt */
#ifndef PL_IDLE_POLICY_H
#define PL_IDLE_POLICY_H

#include <stdbool.h>
#include <stdint.h>

typedef struct pl_idle_state {
    bool deferred_refresh;
    uint64_t skipped_redraws;
    uint64_t skipped_unchanged_redraws;
    uint64_t performed_redraws;
} pl_idle_state_t;

typedef struct pl_overview_visual_key {
    bool valid;
    int32_t cpu_total_tenths;
    int32_t cpu_user_tenths;
    int32_t cpu_sys_tenths;
    uint64_t mem_used_mb;
    uint64_t mem_active_mb;
    uint64_t mem_wired_mb;
    uint64_t mem_compressed_mb;
    uint64_t disk_used_mb;
    uint64_t uptime_minutes;
    uint32_t process_count;
    int32_t load1_hundredths;
} pl_overview_visual_key_t;

static inline void pl_idle_state_init(pl_idle_state_t *st) {
    if (!st)
        return;
    st->deferred_refresh = false;
    st->skipped_redraws = 0;
    st->skipped_unchanged_redraws = 0;
    st->performed_redraws = 0;
}

static inline void pl_overview_visual_key_init(pl_overview_visual_key_t *key) {
    if (!key)
        return;
    key->valid = false;
    key->cpu_total_tenths = 0;
    key->cpu_user_tenths = 0;
    key->cpu_sys_tenths = 0;
    key->mem_used_mb = 0;
    key->mem_active_mb = 0;
    key->mem_wired_mb = 0;
    key->mem_compressed_mb = 0;
    key->disk_used_mb = 0;
    key->uptime_minutes = 0;
    key->process_count = 0;
    key->load1_hundredths = 0;
}

static inline int32_t pl_abs_i32_diff(int32_t a, int32_t b) {
    int64_t d = (int64_t)a - (int64_t)b;
    return (int32_t)(d < 0 ? -d : d);
}

static inline uint64_t pl_abs_u64_diff(uint64_t a, uint64_t b) {
    return (a >= b) ? (a - b) : (b - a);
}

/* Periodic timer ticks must not issue synchronous SLSGetWindowBounds IPC or
 * poll cfprefsd; window/tab/theme events and explicit force refreshes handle those. */
static inline bool pl_idle_should_sync_window_on_sample(bool force_refresh) {
    return force_refresh;
}

static inline bool pl_idle_should_poll_theme_on_sample(bool force_refresh) {
    return force_refresh;
}

/* Overview tab only renders process count; skip per-PID proc_pidinfo/rusage
 * enumeration on periodic ticks while Processes tab is hidden. */
static inline bool pl_idle_should_collect_process_details(int active_tab, bool force_refresh) {
    return force_refresh || (active_tab == 1);
}

/* Decide whether the Overview dashboard has visually meaningful changes worth
 * triggering a full view redraw and SkyLight window flush. */
static inline bool pl_overview_visual_needs_redraw(const pl_overview_visual_key_t *prev,
                                                   const pl_overview_visual_key_t *cur) {
    if (!prev || !cur || !prev->valid || !cur->valid)
        return true;
    if (pl_abs_i32_diff(prev->cpu_total_tenths, cur->cpu_total_tenths) >= 20)
        return true;
    if (pl_abs_i32_diff(prev->cpu_user_tenths, cur->cpu_user_tenths) >= 20)
        return true;
    if (pl_abs_i32_diff(prev->cpu_sys_tenths, cur->cpu_sys_tenths) >= 20)
        return true;
    if (pl_abs_u64_diff(prev->mem_used_mb, cur->mem_used_mb) >= 4u)
        return true;
    if (pl_abs_u64_diff(prev->mem_active_mb, cur->mem_active_mb) >= 4u)
        return true;
    if (pl_abs_u64_diff(prev->mem_wired_mb, cur->mem_wired_mb) >= 4u)
        return true;
    if (pl_abs_u64_diff(prev->mem_compressed_mb, cur->mem_compressed_mb) >= 4u)
        return true;
    if (pl_abs_u64_diff(prev->disk_used_mb, cur->disk_used_mb) >= 4u)
        return true;
    if (prev->uptime_minutes != cur->uptime_minutes)
        return true;
    if (prev->process_count != cur->process_count)
        return true;
    if (pl_abs_i32_diff(prev->load1_hundredths, cur->load1_hundredths) >= 25)
        return true;
    return false;
}

static inline bool pl_idle_window_is_drawable(bool has_window, bool is_visible,
                                              bool is_miniaturized) {
    return has_window && is_visible && !is_miniaturized;
}

static inline bool pl_idle_window_is_visible_and_unoccluded(bool has_window, bool is_visible,
                                                            bool is_miniaturized,
                                                            bool is_occluded) {
    return pl_idle_window_is_drawable(has_window, is_visible, is_miniaturized) && !is_occluded;
}

/* Throttle periodic sampling when Pulse is visible but backgrounded/inactive. */
static inline double pl_idle_effective_interval(double base_interval, bool is_active) {
    if (base_interval < 0.5)
        base_interval = 2.0;
    if (is_active)
        return base_interval;
    double throttled = base_interval * 3.0;
    if (throttled < 3.0)
        throttled = 3.0;
    if (throttled > 10.0)
        throttled = 10.0;
    return throttled;
}

/* Only query IOBlockStorageDriver IORegistry stats when the Disk tab or an
 * inspector/forced refresh needs disk I/O counters. */
static inline bool pl_idle_scope_needs_disk_io(int active_tab, bool has_inspectors,
                                               bool force_refresh) {
    return force_refresh || has_inspectors || (active_tab == 3);
}

/* Network tab shows interfaces rather than processes; skip full per-PID walks
 * on periodic ticks while Network tab is active and no inspectors are open. */
static inline bool pl_idle_scope_needs_processes(int active_tab, bool has_inspectors,
                                                 bool force_refresh) {
    return force_refresh || has_inspectors || (active_tab != 4);
}

/* Decide whether _sampleAndUpdateUI should sample and redraw UI now.
 * Periodic timer ticks skip work and mark deferred_refresh when the window is
 * hidden or miniaturized; explicit user actions or launch pass force_redraw. */
static inline bool pl_idle_should_redraw_on_sample(pl_idle_state_t *st, bool has_window,
                                                   bool is_visible, bool is_miniaturized,
                                                   bool force_redraw) {
    if (force_redraw || pl_idle_window_is_drawable(has_window, is_visible, is_miniaturized)) {
        if (st) {
            st->deferred_refresh = false;
            st->performed_redraws++;
        }
        return true;
    }
    if (st) {
        st->deferred_refresh = true;
        st->skipped_redraws++;
    }
    return false;
}

/* Consume a pending deferred refresh when the window becomes visible again. */
static inline bool pl_idle_consume_deferred_on_reveal(pl_idle_state_t *st, bool has_window,
                                                      bool is_visible, bool is_miniaturized) {
    if (!st || !st->deferred_refresh)
        return false;
    if (!pl_idle_window_is_drawable(has_window, is_visible, is_miniaturized))
        return false;
    st->deferred_refresh = false;
    return true;
}

#endif /* PL_IDLE_POLICY_H */
