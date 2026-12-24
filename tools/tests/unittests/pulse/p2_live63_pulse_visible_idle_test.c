/* SPDX-License-Identifier: MPL-2.0 */
/* Host ASan/UBSan unit test for P2-LIVE-63 visible Pulse idle policy:
 * verifies per-tick SkyLight/theme IPC gating, Processes-tab-only per-PID detail
 * collection, and Overview visual-diff redraw suppression. */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "../../../../Applications/Pulse/PLIdlePolicy.h"

static int g_fails = 0;

static void check_cond(const char *name, bool ok, const char *detail) {
    if (ok) {
        printf("CHECK %s: PASS (%s)\n", name, detail ? detail : "ok");
    } else {
        printf("CHECK %s: FAIL (%s)\n", name, detail ? detail : "failed");
        g_fails++;
    }
}

static pl_overview_visual_key_t make_baseline_key(void) {
    pl_overview_visual_key_t k;
    pl_overview_visual_key_init(&k);
    k.valid = true;
    k.cpu_total_tenths = 12; /* 1.2% */
    k.cpu_user_tenths = 8;
    k.cpu_sys_tenths = 4;
    k.mem_used_mb = 512;
    k.mem_active_mb = 256;
    k.mem_wired_mb = 200;
    k.mem_compressed_mb = 56;
    k.disk_used_mb = 2048;
    k.uptime_minutes = 5;
    k.process_count = 32;
    k.load1_hundredths = 45;
    return k;
}

static void test_periodic_ipc_and_proc_gating(void) {
    bool sync_periodic = pl_idle_should_sync_window_on_sample(false);
    bool sync_forced = pl_idle_should_sync_window_on_sample(true);
    check_cond("pulse-skylight-sync-only-on-force", !sync_periodic && sync_forced,
               "periodic ticks skip SLSGetWindowBounds IPC; force refreshes sync");

    bool theme_periodic = pl_idle_should_poll_theme_on_sample(false);
    bool theme_forced = pl_idle_should_poll_theme_on_sample(true);
    check_cond("pulse-theme-poll-only-on-force", !theme_periodic && theme_forced,
               "periodic ticks skip cfprefsd polling; force refreshes check theme");

    bool procs_overview_periodic = pl_idle_should_collect_process_details(0, false);
    bool procs_overview_forced = pl_idle_should_collect_process_details(0, true);
    bool procs_tab_periodic = pl_idle_should_collect_process_details(1, false);
    check_cond("pulse-proc-details-gated-by-tab",
               !procs_overview_periodic && procs_overview_forced && procs_tab_periodic,
               "Overview periodic ticks skip per-PID enumeration; Processes tab & force collect");
}

static void test_overview_visual_diffing(void) {
    pl_overview_visual_key_t empty;
    pl_overview_visual_key_init(&empty);
    pl_overview_visual_key_t base = make_baseline_key();

    check_cond("pulse-visual-cold-triggers-redraw", pl_overview_visual_needs_redraw(&empty, &base),
               "uninitialized baseline forces initial Overview draw");

    /* Small idle jitter within deadbands must NOT trigger redraw */
    pl_overview_visual_key_t jitter = base;
    jitter.cpu_total_tenths = base.cpu_total_tenths + 15; /* +1.5% < 2.0% */
    jitter.cpu_user_tenths = base.cpu_user_tenths + 10;
    jitter.cpu_sys_tenths = base.cpu_sys_tenths + 5;
    jitter.mem_used_mb = base.mem_used_mb + 2;
    jitter.mem_active_mb = base.mem_active_mb + 2;
    jitter.disk_used_mb = base.disk_used_mb + 1;
    jitter.load1_hundredths = base.load1_hundredths + 10;
    check_cond("pulse-visual-idle-jitter-suppressed",
               !pl_overview_visual_needs_redraw(&base, &jitter),
               "sub-threshold CPU/mem/disk/load noise suppresses redundant redraw");

    /* Meaningful CPU spike triggers redraw */
    pl_overview_visual_key_t cpu_spike = base;
    cpu_spike.cpu_total_tenths = base.cpu_total_tenths + 25; /* +2.5% */
    check_cond("pulse-visual-cpu-spike-redraws", pl_overview_visual_needs_redraw(&base, &cpu_spike),
               ">= 2.0% CPU change triggers Overview redraw");

    /* Memory shift >= 4 MiB triggers redraw */
    pl_overview_visual_key_t mem_shift = base;
    mem_shift.mem_used_mb = base.mem_used_mb + 4;
    check_cond("pulse-visual-mem-shift-redraws", pl_overview_visual_needs_redraw(&base, &mem_shift),
               ">= 4 MiB memory change triggers Overview redraw");

    /* Process count change triggers redraw */
    pl_overview_visual_key_t proc_change = base;
    proc_change.process_count = base.process_count + 1;
    check_cond("pulse-visual-proc-count-redraws",
               pl_overview_visual_needs_redraw(&base, &proc_change),
               "process count delta triggers Overview redraw");

    /* Uptime minute rollover triggers redraw */
    pl_overview_visual_key_t uptime_tick = base;
    uptime_tick.uptime_minutes = base.uptime_minutes + 1;
    check_cond("pulse-visual-uptime-minute-redraws",
               pl_overview_visual_needs_redraw(&base, &uptime_tick),
               "uptime minute rollover triggers Overview redraw");

    /* NULL safety */
    check_cond("pulse-visual-null-safe",
               pl_overview_visual_needs_redraw(NULL, &base) &&
                   pl_overview_visual_needs_redraw(&base, NULL),
               "NULL inputs fail-safe to redraw");
}

int main(void) {
    test_periodic_ipc_and_proc_gating();
    test_overview_visual_diffing();

    printf("FAILS=%d\n", g_fails);
    printf("P2-LIVE-63-PULSE-VISIBLE-IDLE-UNIT-%s\n", g_fails == 0 ? "PASS" : "FAIL");
    return g_fails == 0 ? 0 : 1;
}
