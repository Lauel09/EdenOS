/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live52_stress_watchdog.c -- Dual-arch EdenOS desktop stress watchdog &
 * HDA ioctl load probe for P2-LIVE-52 (and P1-LIVE-58 regression coverage).
 *
 * Modes:
 *   --selftest (or no args): host/guest unit self-test covering PID-table
 *       diffing, vanished & respawned shell process detection, .ips crash
 *       delta detection, live sysctl process polling, and graceful skip when
 *       /dev/edenaudio0 is absent.
 *   --run [--duration <sec>] [--interval <ms>] [--no-hda] [--crash-dir <dir>]:
 *       Polls required desktop shell processes (SkyLightServer, Dock,
 *       SystemUIServer, loginwindow, hidd), counts .ips/.crash reports in
 *       /Library/Logs/DiagnosticReports, optionally hammers /dev/edenaudio0
 *       status/info ioctls, and prints parseable STRESS_* status lines.
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>

#include "IOAudioTypes.h"

#define WD_NAME_LEN 32
#define WD_SHELL_COUNT 5
#define WD_DEFAULT_CRASH_DIR "/Library/Logs/DiagnosticReports"
#define WD_HDA_BURST_ITERS 16
#define WD_STARTUP_GRACE_MS 30000ULL

static const char *const kRequiredShellProcs[WD_SHELL_COUNT] = {
    "SkyLightServer", "Dock", "SystemUIServer", "loginwindow", "hidd",
};

typedef struct wd_proc_entry {
    char name[WD_NAME_LEN];
    pid_t pid;
} wd_proc_entry_t;

typedef struct wd_shell_slot {
    char name[WD_NAME_LEN];
    int seen_ever;
    int alive;
    pid_t last_pid;
} wd_shell_slot_t;

static volatile sig_atomic_t g_stop = 0;

static void wd_handle_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static uint64_t wd_now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static void wd_shell_state_init(wd_shell_slot_t *slots, size_t count, const char *const *names) {
    memset(slots, 0, count * sizeof(*slots));
    for (size_t i = 0; i < count; i++) {
        snprintf(slots[i].name, sizeof(slots[i].name), "%s", names[i]);
    }
}

/*
 * Compares the current process table against tracked shell slots.
 * Reports a slot as lost if it was previously observed and either vanished or
 * respawned with a different PID.
 */
static size_t wd_diff_procs(wd_shell_slot_t *slots, size_t n_slots, const wd_proc_entry_t *procs,
                            size_t n_procs, char lost_names[][WD_NAME_LEN], size_t max_lost) {
    size_t lost = 0;
    for (size_t i = 0; i < n_slots; i++) {
        pid_t found_pid = 0;
        for (size_t j = 0; j < n_procs; j++) {
            if (strcmp(slots[i].name, procs[j].name) == 0) {
                found_pid = procs[j].pid;
                break;
            }
        }
        if (found_pid > 0) {
            if (slots[i].seen_ever && slots[i].alive && slots[i].last_pid != found_pid) {
                if (lost < max_lost) {
                    snprintf(lost_names[lost], WD_NAME_LEN, "%s", slots[i].name);
                }
                lost++;
            }
            slots[i].seen_ever = 1;
            slots[i].alive = 1;
            slots[i].last_pid = found_pid;
        } else {
            if (slots[i].seen_ever && slots[i].alive) {
                if (lost < max_lost) {
                    snprintf(lost_names[lost], WD_NAME_LEN, "%s", slots[i].name);
                }
                lost++;
            }
            slots[i].alive = 0;
        }
    }
    return lost;
}

static size_t wd_find_never_started(const wd_shell_slot_t *slots, size_t n_slots,
                                    char missing_names[][WD_NAME_LEN], size_t max_missing) {
    size_t missing = 0;
    for (size_t i = 0; i < n_slots; i++) {
        if (!slots[i].seen_ever) {
            if (missing < max_missing) {
                snprintf(missing_names[missing], WD_NAME_LEN, "%s", slots[i].name);
            }
            missing++;
        }
    }
    return missing;
}

static int wd_poll_sysctl_procs(wd_proc_entry_t **out_procs, size_t *out_count) {
    int mib[3] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL};
    size_t buf_len = 0;
    struct kinfo_proc *kbuf = NULL;
    int ok = 0;

    for (int attempt = 0; attempt < 4; attempt++) {
        if (sysctl(mib, 3, NULL, &buf_len, NULL, 0) != 0) {
            free(kbuf);
            return -1;
        }
        buf_len += buf_len / 4 + sizeof(struct kinfo_proc) * 16;
        struct kinfo_proc *nbuf = realloc(kbuf, buf_len);
        if (!nbuf) {
            free(kbuf);
            return -1;
        }
        kbuf = nbuf;
        if (sysctl(mib, 3, kbuf, &buf_len, NULL, 0) == 0) {
            ok = 1;
            break;
        }
        if (errno != ENOMEM) {
            free(kbuf);
            return -1;
        }
    }
    if (!ok) {
        free(kbuf);
        return -1;
    }

    size_t count = buf_len / sizeof(struct kinfo_proc);
    wd_proc_entry_t *entries = calloc(count > 0 ? count : 1, sizeof(*entries));
    if (!entries) {
        free(kbuf);
        return -1;
    }
    for (size_t i = 0; i < count; i++) {
        entries[i].pid = kbuf[i].kp_proc.p_pid;
        snprintf(entries[i].name, sizeof(entries[i].name), "%s", kbuf[i].kp_proc.p_comm);
    }
    free(kbuf);
    *out_procs = entries;
    *out_count = count;
    return 0;
}

static bool wd_has_crash_suffix(const char *name) {
    size_t len = strlen(name);
    if (len > 4 && strcmp(name + len - 4, ".ips") == 0) {
        return true;
    }
    if (len > 6 && strcmp(name + len - 6, ".crash") == 0) {
        return true;
    }
    return false;
}

static int wd_count_ips_dir(const char *dir_path) {
    DIR *dp = opendir(dir_path);
    if (!dp) {
        return 0;
    }
    int count = 0;
    struct dirent *de = NULL;
    while ((de = readdir(dp)) != NULL) {
        if (de->d_name[0] == '.') {
            continue;
        }
        if (wd_has_crash_suffix(de->d_name)) {
            count++;
        }
    }
    closedir(dp);
    return count;
}

static int wd_check_crash_delta(int baseline, int current) {
    return current > baseline ? (current - baseline) : 0;
}

static int wd_hda_open_path(const char *path, eden_audio_info_t *out_info) {
    int fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) {
        return -1;
    }
    if (out_info) {
        memset(out_info, 0, sizeof(*out_info));
        (void)ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, out_info);
    }
    return fd;
}

static int wd_hda_open_default(eden_audio_info_t *out_info) {
    char candidate[64];
    for (unsigned i = 0; i < 4; i++) {
        snprintf(candidate, sizeof(candidate), "/dev/edenaudio%u", i);
        int fd = wd_hda_open_path(candidate, out_info);
        if (fd >= 0) {
            return fd;
        }
    }
    return -1;
}

static void wd_hda_pulse(int fd, uint64_t *ops_out, uint64_t *errs_out) {
    if (fd < 0) {
        return;
    }
    eden_audio_status_t st;
    eden_audio_status_v1_t st_v1;
    eden_audio_info_t info;
    for (int i = 0; i < WD_HDA_BURST_ITERS; i++) {
        memset(&st, 0, sizeof(st));
        memset(&st_v1, 0, sizeof(st_v1));
        memset(&info, 0, sizeof(info));
        int r1 = ioctl(fd, EDEN_AUDIO_IOC_GET_STATUS, &st);
        int r2 = ioctl(fd, EDEN_AUDIO_IOC_GET_INFO, &info);
        int r3 = ioctl(fd, EDEN_AUDIO_IOC_GET_STATUS_V1, &st_v1);
        if (r1 == 0 && r2 == 0 && r3 == 0) {
            (*ops_out) += 3;
        } else {
            (*errs_out)++;
        }
    }
}

static int run_selftest(void) {
    int fails = 0;
    wd_shell_slot_t slots[WD_SHELL_COUNT];
    char lost_names[WD_SHELL_COUNT][WD_NAME_LEN];

    /* 1. Clean PID table across two snapshots */
    wd_shell_state_init(slots, WD_SHELL_COUNT, kRequiredShellProcs);
    const wd_proc_entry_t full_snap[WD_SHELL_COUNT] = {
        {"SkyLightServer", 101}, {"Dock", 102}, {"SystemUIServer", 103},
        {"loginwindow", 104},    {"hidd", 105},
    };
    size_t l0 =
        wd_diff_procs(slots, WD_SHELL_COUNT, full_snap, WD_SHELL_COUNT, lost_names, WD_SHELL_COUNT);
    size_t l1 =
        wd_diff_procs(slots, WD_SHELL_COUNT, full_snap, WD_SHELL_COUNT, lost_names, WD_SHELL_COUNT);
    if (l0 == 0 && l1 == 0) {
        printf("CHECK watchdog-pid-table-clean: PASS\n");
    } else {
        printf("CHECK watchdog-pid-table-clean: FAIL l0=%zu l1=%zu\n", l0, l1);
        fails++;
    }

    /* 2. Vanished shell process detection */
    const wd_proc_entry_t missing_dock[4] = {
        {"SkyLightServer", 101},
        {"SystemUIServer", 103},
        {"loginwindow", 104},
        {"hidd", 105},
    };
    size_t l2 = wd_diff_procs(slots, WD_SHELL_COUNT, missing_dock, 4, lost_names, WD_SHELL_COUNT);
    if (l2 == 1 && strcmp(lost_names[0], "Dock") == 0) {
        printf("CHECK watchdog-lost-proc-detect: PASS lost=%s\n", lost_names[0]);
    } else {
        printf("CHECK watchdog-lost-proc-detect: FAIL lost=%zu name=%s\n", l2,
               l2 > 0 ? lost_names[0] : "none");
        fails++;
    }

    /* 3. PID respawn detection */
    wd_shell_state_init(slots, WD_SHELL_COUNT, kRequiredShellProcs);
    (void)wd_diff_procs(slots, WD_SHELL_COUNT, full_snap, WD_SHELL_COUNT, lost_names,
                        WD_SHELL_COUNT);
    wd_proc_entry_t respawn_snap[WD_SHELL_COUNT];
    memcpy(respawn_snap, full_snap, sizeof(full_snap));
    respawn_snap[0].pid = 201; /* SkyLightServer respawned */
    size_t l3 = wd_diff_procs(slots, WD_SHELL_COUNT, respawn_snap, WD_SHELL_COUNT, lost_names,
                              WD_SHELL_COUNT);
    if (l3 == 1 && strcmp(lost_names[0], "SkyLightServer") == 0) {
        printf("CHECK watchdog-respawn-detect: PASS lost=%s\n", lost_names[0]);
    } else {
        printf("CHECK watchdog-respawn-detect: FAIL lost=%zu\n", l3);
        fails++;
    }

    /* 4. .ips crash-count delta detection */
    char tmp_dir[] = "/tmp/eden-p2-live52-ips.XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        printf("CHECK watchdog-ips-delta: FAIL mkdtemp errno=%d\n", errno);
        fails++;
    } else {
        int base = wd_count_ips_dir(tmp_dir);
        char ips_file[160];
        snprintf(ips_file, sizeof(ips_file), "%s/DemoApp-2026-12-23.ips", tmp_dir);
        int fd = open(ips_file, O_CREAT | O_WRONLY | O_TRUNC, 0600);
        if (fd >= 0) {
            const char *payload = "{\"bug_type\":\"309\"}\n";
            (void)write(fd, payload, strlen(payload));
            close(fd);
        }
        int after = wd_count_ips_dir(tmp_dir);
        int delta = wd_check_crash_delta(base, after);
        (void)unlink(ips_file);
        (void)rmdir(tmp_dir);
        if (base == 0 && after == 1 && delta == 1) {
            printf("CHECK watchdog-ips-delta: PASS base=%d after=%d delta=%d\n", base, after,
                   delta);
        } else {
            printf("CHECK watchdog-ips-delta: FAIL base=%d after=%d delta=%d\n", base, after,
                   delta);
            fails++;
        }
    }

    /* 5. Live sysctl process polling finds self PID */
    wd_proc_entry_t *live_procs = NULL;
    size_t live_count = 0;
    pid_t self_pid = getpid();
    bool found_self = false;
    if (wd_poll_sysctl_procs(&live_procs, &live_count) == 0 && live_count > 0) {
        for (size_t i = 0; i < live_count; i++) {
            if (live_procs[i].pid == self_pid) {
                found_self = true;
                break;
            }
        }
    }
    free(live_procs);
    if (found_self) {
        printf("CHECK watchdog-sysctl-live: PASS procs=%zu self_pid=%d\n", live_count,
               (int)self_pid);
    } else {
        printf("CHECK watchdog-sysctl-live: FAIL procs=%zu self_pid=%d\n", live_count,
               (int)self_pid);
        fails++;
    }

    /* 6. HDA ioctl graceful skip when device node is absent */
    eden_audio_info_t info;
    int missing_fd = wd_hda_open_path("/dev/edenaudio99_nonexistent", &info);
    uint64_t ops = 0;
    uint64_t errs = 0;
    wd_hda_pulse(missing_fd, &ops, &errs);
    if (missing_fd < 0 && ops == 0 && errs == 0) {
        printf("CHECK watchdog-hda-graceful-skip: PASS fd=%d ops=%llu errs=%llu\n", missing_fd,
               (unsigned long long)ops, (unsigned long long)errs);
    } else {
        printf("CHECK watchdog-hda-graceful-skip: FAIL fd=%d ops=%llu errs=%llu\n", missing_fd,
               (unsigned long long)ops, (unsigned long long)errs);
        if (missing_fd >= 0) {
            close(missing_fd);
        }
        fails++;
    }

    /* 7. Never-started shell processes (alive=0/5) must be detected as missing */
    wd_shell_state_init(slots, WD_SHELL_COUNT, kRequiredShellProcs);
    size_t l_empty = wd_diff_procs(slots, WD_SHELL_COUNT, NULL, 0, lost_names, WD_SHELL_COUNT);
    size_t never_started = wd_find_never_started(slots, WD_SHELL_COUNT, lost_names, WD_SHELL_COUNT);
    (void)wd_diff_procs(slots, WD_SHELL_COUNT, full_snap, WD_SHELL_COUNT, lost_names,
                        WD_SHELL_COUNT);
    size_t after_start = wd_find_never_started(slots, WD_SHELL_COUNT, lost_names, WD_SHELL_COUNT);
    if (l_empty == 0 && never_started == WD_SHELL_COUNT && after_start == 0) {
        printf("CHECK watchdog-never-started-detect: PASS missing=%zu after_start=%zu\n",
               never_started, after_start);
    } else {
        printf("CHECK watchdog-never-started-detect: FAIL l_empty=%zu missing=%zu "
               "after_start=%zu\n",
               l_empty, never_started, after_start);
        fails++;
    }

    printf("WATCHDOG_SELFTEST=%s FAILS=%d\n", fails == 0 ? "PASS" : "FAIL", fails);
    return fails == 0 ? 0 : 1;
}

static int run_watchdog(int duration_s, int interval_ms, bool use_hda, const char *crash_dir) {
    signal(SIGINT, wd_handle_signal);
    signal(SIGTERM, wd_handle_signal);

    wd_shell_slot_t slots[WD_SHELL_COUNT];
    wd_shell_state_init(slots, WD_SHELL_COUNT, kRequiredShellProcs);

    int hda_fd = -1;
    eden_audio_info_t hda_info;
    memset(&hda_info, 0, sizeof(hda_info));
    if (use_hda) {
        hda_fd = wd_hda_open_default(&hda_info);
    }

    int baseline_ips = wd_count_ips_dir(crash_dir);
    uint64_t start_ms = wd_now_ms();
    uint64_t end_ms = start_ms + (uint64_t)duration_s * 1000ULL;
    uint64_t ticks = 0;
    uint64_t total_lost = 0;
    uint64_t total_new_crashes = 0;
    uint64_t hda_ops = 0;
    uint64_t hda_errs = 0;
    bool startup_checked = false;

    printf("STRESS_WATCHDOG_START duration=%d interval_ms=%d hda=%s baseline_ips=%d\n", duration_s,
           interval_ms, hda_fd >= 0 ? "active" : "skip", baseline_ips);
    fflush(stdout);

    while (!g_stop && wd_now_ms() < end_ms) {
        wd_proc_entry_t *procs = NULL;
        size_t n_procs = 0;
        char lost_names[WD_SHELL_COUNT][WD_NAME_LEN];

        if (wd_poll_sysctl_procs(&procs, &n_procs) == 0) {
            size_t lost =
                wd_diff_procs(slots, WD_SHELL_COUNT, procs, n_procs, lost_names, WD_SHELL_COUNT);
            for (size_t i = 0; i < lost && i < WD_SHELL_COUNT; i++) {
                printf("STRESS_LOST_PROC %s\n", lost_names[i]);
                total_lost++;
            }
            free(procs);
        }

        if (!startup_checked && (wd_now_ms() - start_ms) >= WD_STARTUP_GRACE_MS) {
            size_t missing =
                wd_find_never_started(slots, WD_SHELL_COUNT, lost_names, WD_SHELL_COUNT);
            for (size_t i = 0; i < missing && i < WD_SHELL_COUNT; i++) {
                printf("STRESS_LOST_PROC %s\n", lost_names[i]);
                total_lost++;
            }
            startup_checked = true;
        }

        int cur_ips = wd_count_ips_dir(crash_dir);
        int delta = wd_check_crash_delta(baseline_ips, cur_ips);
        if (delta > 0) {
            printf("STRESS_NEW_CRASH %d\n", delta);
            total_new_crashes += (uint64_t)delta;
            baseline_ips = cur_ips;
        }

        wd_hda_pulse(hda_fd, &hda_ops, &hda_errs);

        int alive = 0;
        for (size_t i = 0; i < WD_SHELL_COUNT; i++) {
            if (slots[i].alive) {
                alive++;
            }
        }
        ticks++;
        uint64_t elapsed_s = (wd_now_ms() - start_ms) / 1000ULL;
        printf("STRESS_TICK t=%llu alive=%d/%d ips=%d hda_ops=%llu hda_errs=%llu\n",
               (unsigned long long)elapsed_s, alive, WD_SHELL_COUNT, cur_ips,
               (unsigned long long)hda_ops, (unsigned long long)hda_errs);
        fflush(stdout);

        usleep((useconds_t)interval_ms * 1000U);
    }

    if (!startup_checked) {
        char missing_names[WD_SHELL_COUNT][WD_NAME_LEN];
        size_t missing =
            wd_find_never_started(slots, WD_SHELL_COUNT, missing_names, WD_SHELL_COUNT);
        for (size_t i = 0; i < missing && i < WD_SHELL_COUNT; i++) {
            printf("STRESS_LOST_PROC %s\n", missing_names[i]);
            total_lost++;
        }
    }

    if (hda_fd >= 0) {
        close(hda_fd);
    }

    printf("STRESS_WATCHDOG_DONE ticks=%llu lost=%llu new_crashes=%llu hda_ops=%llu\n",
           (unsigned long long)ticks, (unsigned long long)total_lost,
           (unsigned long long)total_new_crashes, (unsigned long long)hda_ops);
    fflush(stdout);
    return (total_lost == 0 && total_new_crashes == 0) ? 0 : 1;
}

int main(int argc, char **argv) {
    bool selftest = (argc == 1);
    bool run_mode = false;
    int duration_s = 600;
    int interval_ms = 2000;
    bool use_hda = true;
    const char *crash_dir = WD_DEFAULT_CRASH_DIR;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--selftest") == 0 || strcmp(argv[i], "--self-test") == 0) {
            selftest = true;
        } else if (strcmp(argv[i], "--run") == 0) {
            run_mode = true;
        } else if (strcmp(argv[i], "--duration") == 0 && i + 1 < argc) {
            duration_s = atoi(argv[++i]);
            if (duration_s < 1) {
                duration_s = 1;
            }
        } else if (strcmp(argv[i], "--interval") == 0 && i + 1 < argc) {
            interval_ms = atoi(argv[++i]);
            if (interval_ms < 50) {
                interval_ms = 50;
            }
        } else if (strcmp(argv[i], "--no-hda") == 0) {
            use_hda = false;
        } else if (strcmp(argv[i], "--crash-dir") == 0 && i + 1 < argc) {
            crash_dir = argv[++i];
        } else {
            fprintf(stderr,
                    "Usage: %s [--selftest | --run --duration <sec> --interval <ms> "
                    "[--no-hda] [--crash-dir <dir>]]\n",
                    argv[0]);
            return 2;
        }
    }

    if (selftest) {
        return run_selftest();
    }
    if (run_mode) {
        return run_watchdog(duration_s, interval_ms, use_hda, crash_dir);
    }
    return run_selftest();
}
