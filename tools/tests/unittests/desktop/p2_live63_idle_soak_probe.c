/* SPDX-License-Identifier: MPL-2.0 */
/*
 * p2_live63_idle_soak_probe.c -- Dual-arch EdenOS idle desktop CPU (<2%) and
 * 10-minute RSS flatness probe for P2-LIVE-63.
 *
 * Modes:
 *   --selftest (or no args): deterministic unit tests for CPU delta math,
 *       RSS flatness & monotonic growth slope evaluation, .ips/.crash delta
 *       detection, CSV process parsing, and live host process sampling on
 *       getpid() plus a spawned idle child process.
 *   --run [--duration <sec>] [--warmup <sec>] [--interval <sec>]
 *         [--max-cpu <pct>] [--max-rss-kb <kb>] [--procs <csv>]
 *         [--crash-dir <dir>]:
 *       Samples host CPU busy % (via host_statistics HOST_CPU_LOAD_INFO) and
 *       per-target PID, RSS (KiB), and Mach-port count over the soak window,
 *       plus .ips/.crash reports in --crash-dir. Supports EDEN_SOAK_BREAK=cpu
 *       and EDEN_SOAK_BREAK=rss fault injection for negative verification.
 */

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/proc_info.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#if defined(__has_include)
#if __has_include(<libproc.h>)
#include <libproc.h>
#define SOAK_HAS_LIBPROC_H 1
#endif
#endif

#ifndef SOAK_HAS_LIBPROC_H
extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);
#endif

#define SOAK_MAX_TARGETS 16
#define SOAK_NAME_LEN 64
#define SOAK_DEFAULT_DURATION 600
#define SOAK_DEFAULT_WARMUP 30
#define SOAK_DEFAULT_INTERVAL 15
#define SOAK_DEFAULT_MAX_CPU 2.0
#define SOAK_DEFAULT_MAX_RSS_KB 4096LL
#define SOAK_DEFAULT_PROCS "cfprefsd,Pulse,Hex Fiend"
#define SOAK_DEFAULT_CRASH_DIR "/Library/Logs/DiagnosticReports"
#define SOAK_MAX_SAMPLES 1024

typedef struct soak_cpu_ticks {
    uint64_t user;
    uint64_t system;
    uint64_t idle;
    uint64_t nice;
} soak_cpu_ticks_t;

typedef struct soak_rss_sample {
    double t_sec;
    int64_t rss_kb;
} soak_rss_sample_t;

typedef struct soak_rss_eval {
    int64_t initial_kb;
    int64_t warmup_kb;
    int64_t peak_kb;
    int64_t final_kb;
    int64_t delta_kb;
    int64_t peak_delta_kb;
    double slope_kb_per_min;
    int monotonic_increases;
    bool monotonic_leak;
    bool pass;
} soak_rss_eval_t;

typedef struct soak_target {
    char name[SOAK_NAME_LEN];
    pid_t pid;
    bool seen;
    bool exited_or_crashed;
    int64_t initial_kb;
    int64_t warmup_kb;
    bool has_warmup;
    int64_t peak_kb;
    int64_t final_kb;
    int64_t initial_ports;
    int64_t final_ports;
    size_t sample_count;
    soak_rss_sample_t samples[SOAK_MAX_SAMPLES];
} soak_target_t;

typedef struct soak_proc_entry {
    pid_t pid;
    char comm[SOAK_NAME_LEN];
} soak_proc_entry_t;

static volatile sig_atomic_t g_stop = 0;

static void soak_handle_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

static uint64_t soak_now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
}

static int soak_read_cpu_ticks(soak_cpu_ticks_t *out) {
    host_cpu_load_info_data_t info;
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    memset(&info, 0, sizeof(info));
    mach_port_t host = mach_host_self();
    kern_return_t kr = host_statistics(host, HOST_CPU_LOAD_INFO, (host_info_t)&info, &count);
    mach_port_deallocate(mach_task_self(), host);
    if (kr != KERN_SUCCESS) {
        return -1;
    }
    out->user = (uint64_t)info.cpu_ticks[CPU_STATE_USER];
    out->system = (uint64_t)info.cpu_ticks[CPU_STATE_SYSTEM];
    out->idle = (uint64_t)info.cpu_ticks[CPU_STATE_IDLE];
    out->nice = (uint64_t)info.cpu_ticks[CPU_STATE_NICE];
    return 0;
}

static bool soak_compute_cpu_busy_pct_checked(const soak_cpu_ticks_t *prev,
                                              const soak_cpu_ticks_t *curr, double *pct_out,
                                              uint64_t *total_out) {
    uint64_t du = (curr->user >= prev->user) ? (curr->user - prev->user) : 0;
    uint64_t ds = (curr->system >= prev->system) ? (curr->system - prev->system) : 0;
    uint64_t di = (curr->idle >= prev->idle) ? (curr->idle - prev->idle) : 0;
    uint64_t dn = (curr->nice >= prev->nice) ? (curr->nice - prev->nice) : 0;
    uint64_t busy = du + ds + dn;
    uint64_t total = busy + di;
    if (total_out) {
        *total_out = total;
    }
    if (total == 0) {
        if (pct_out) {
            *pct_out = 0.0;
        }
        return false;
    }
    if (pct_out) {
        *pct_out = (100.0 * (double)busy) / (double)total;
    }
    return true;
}

static bool soak_is_complete(bool stopped, uint64_t now_ms, uint64_t end_ms) {
    return (!stopped && now_ms >= end_ms);
}

static soak_rss_eval_t soak_evaluate_rss(const soak_rss_sample_t *samples, size_t count,
                                         int64_t initial_kb, int64_t max_rss_kb) {
    soak_rss_eval_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.initial_kb = initial_kb;

    if (count == 0) {
        ev.pass = false;
        return ev;
    }

    ev.warmup_kb = samples[0].rss_kb;
    ev.peak_kb = samples[0].rss_kb;
    ev.final_kb = samples[count - 1].rss_kb;

    int strict_inc = 0;
    bool any_decrease = false;
    double sum_t = 0.0;
    double sum_r = 0.0;
    for (size_t i = 0; i < count; i++) {
        if (samples[i].rss_kb > ev.peak_kb) {
            ev.peak_kb = samples[i].rss_kb;
        }
        if (i > 0) {
            if (samples[i].rss_kb > samples[i - 1].rss_kb) {
                strict_inc++;
            } else if (samples[i].rss_kb < samples[i - 1].rss_kb) {
                any_decrease = true;
            }
        }
        sum_t += samples[i].t_sec;
        sum_r += (double)samples[i].rss_kb;
    }

    ev.delta_kb = ev.final_kb - ev.warmup_kb;
    ev.peak_delta_kb = ev.peak_kb - ev.warmup_kb;
    ev.monotonic_increases = strict_inc;

    double mean_t = sum_t / (double)count;
    double mean_r = sum_r / (double)count;
    double num = 0.0;
    double den = 0.0;
    for (size_t i = 0; i < count; i++) {
        double dt = samples[i].t_sec - mean_t;
        double dr = (double)samples[i].rss_kb - mean_r;
        num += dt * dr;
        den += dt * dt;
    }
    if (den > 1e-9) {
        ev.slope_kb_per_min = (num / den) * 60.0;
    } else {
        ev.slope_kb_per_min = 0.0;
    }

    /*
     * Flag a monotonic leak when >=4 samples never decrease, have at least 3
     * strict increases, and the extrapolated 10-minute growth exceeds ceiling.
     */
    ev.monotonic_leak = (count >= 4 && !any_decrease && strict_inc >= 3 &&
                         (ev.slope_kb_per_min * 10.0) > (double)max_rss_kb);

    ev.pass = (ev.delta_kb <= max_rss_kb && ev.peak_delta_kb <= max_rss_kb && !ev.monotonic_leak);
    return ev;
}

static bool soak_has_crash_suffix(const char *name) {
    size_t len = strlen(name);
    if (len > 4 && strcmp(name + len - 4, ".ips") == 0) {
        return true;
    }
    if (len > 6 && strcmp(name + len - 6, ".crash") == 0) {
        return true;
    }
    return false;
}

static int soak_count_crash_dir(const char *dir_path) {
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
        if (soak_has_crash_suffix(de->d_name)) {
            count++;
        }
    }
    closedir(dp);
    return count;
}

static int soak_poll_sysctl_procs(soak_proc_entry_t **out_procs, size_t *out_count) {
    int mib[3] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL};
    size_t buf_len = 0;
    struct kinfo_proc *kbuf = NULL;
    bool ok = false;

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
            ok = true;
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
    soak_proc_entry_t *entries = calloc(count > 0 ? count : 1, sizeof(*entries));
    if (!entries) {
        free(kbuf);
        return -1;
    }
    size_t live_count = 0;
    for (size_t i = 0; i < count; i++) {
        if (kbuf[i].kp_proc.p_stat == SZOMB) {
            continue;
        }
        entries[live_count].pid = kbuf[i].kp_proc.p_pid;
        snprintf(entries[live_count].comm, sizeof(entries[live_count].comm), "%s",
                 kbuf[i].kp_proc.p_comm);
        live_count++;
    }
    free(kbuf);
    *out_procs = entries;
    *out_count = live_count;
    return 0;
}

static int soak_sample_pid_rss_and_ports(pid_t pid, int64_t *rss_kb_out, int64_t *ports_out) {
    int64_t rss_kb = -1;
    int64_t ports = -1;

    struct proc_taskinfo pti;
    memset(&pti, 0, sizeof(pti));
    int nbytes = proc_pidinfo((int)pid, PROC_PIDTASKINFO, 0, &pti, (int)sizeof(pti));
    if (nbytes == (int)sizeof(pti) && pti.pti_resident_size > 0) {
        rss_kb = (int64_t)(pti.pti_resident_size / 1024ULL);
    }

    mach_port_t tport = MACH_PORT_NULL;
    if (pid == getpid()) {
        tport = mach_task_self();
    } else {
        if (task_for_pid(mach_task_self(), pid, &tport) != KERN_SUCCESS) {
            tport = MACH_PORT_NULL;
        }
    }

    if (tport != MACH_PORT_NULL) {
        if (rss_kb < 0) {
            struct mach_task_basic_info tinfo;
            mach_msg_type_number_t tcount = MACH_TASK_BASIC_INFO_COUNT;
            memset(&tinfo, 0, sizeof(tinfo));
            if (task_info(tport, MACH_TASK_BASIC_INFO, (task_info_t)&tinfo, &tcount) ==
                    KERN_SUCCESS &&
                tinfo.resident_size > 0) {
                rss_kb = (int64_t)(tinfo.resident_size / 1024ULL);
            }
        }

        mach_port_name_array_t names = NULL;
        mach_msg_type_number_t nnames = 0;
        mach_port_type_array_t types = NULL;
        mach_msg_type_number_t ntypes = 0;
        if (mach_port_names(tport, &names, &nnames, &types, &ntypes) == KERN_SUCCESS) {
            ports = (int64_t)nnames;
            if (names) {
                vm_deallocate(mach_task_self(), (vm_address_t)names, nnames * sizeof(*names));
            }
            if (types) {
                vm_deallocate(mach_task_self(), (vm_address_t)types, ntypes * sizeof(*types));
            }
        }

        if (tport != mach_task_self()) {
            mach_port_deallocate(mach_task_self(), tport);
        }
    }

    if (rss_kb < 0) {
        return -1;
    }

    *rss_kb_out = rss_kb;
    *ports_out = ports;
    return 0;
}

static size_t soak_parse_procs_csv(const char *csv, char out_names[][SOAK_NAME_LEN],
                                   size_t max_names) {
    size_t count = 0;
    const char *p = csv;
    while (p && *p && count < max_names) {
        while (*p == ' ' || *p == '\t' || *p == ',') {
            p++;
        }
        if (!*p) {
            break;
        }
        const char *start = p;
        while (*p && *p != ',') {
            p++;
        }
        const char *end = p;
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) {
            end--;
        }
        if (end - start >= 2 &&
            ((start[0] == '"' && end[-1] == '"') || (start[0] == '\'' && end[-1] == '\''))) {
            start++;
            end--;
        }
        size_t len = (size_t)(end - start);
        if (len > 0) {
            if (len >= SOAK_NAME_LEN) {
                len = SOAK_NAME_LEN - 1;
            }
            memcpy(out_names[count], start, len);
            out_names[count][len] = '\0';
            count++;
        }
        if (*p == ',') {
            p++;
        }
    }
    return count;
}

static pid_t soak_find_target_pid(const char *target_name, const soak_proc_entry_t *procs,
                                  size_t n_procs) {
    if (strcmp(target_name, "self") == 0) {
        return getpid();
    }

    /* Direct match against p_comm (exact or 16-char BSD comm truncation) */
    size_t tlen = strlen(target_name);
    for (size_t i = 0; i < n_procs; i++) {
        if (strcmp(procs[i].comm, target_name) == 0) {
            return procs[i].pid;
        }
        if (tlen > 15 && strlen(procs[i].comm) == 15 &&
            strncmp(procs[i].comm, target_name, 15) == 0) {
            return procs[i].pid;
        }
    }
    return -1;
}

static void soak_sanitize_label(const char *in, char *out, size_t out_sz) {
    size_t j = 0;
    for (size_t i = 0; in[i] != '\0' && j + 1 < out_sz; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '-' || c == '_') {
            out[j++] = (char)c;
        } else {
            out[j++] = '_';
        }
    }
    out[j] = '\0';
}

static int run_selftest(void) {
    int fails = 0;

    /* 1. CPU delta math: clean <2.0% PASS, injected 5.4% FAIL, and zero-tick FAIL */
    soak_cpu_ticks_t c0 = {1000, 500, 10000, 0};
    soak_cpu_ticks_t c_clean = {1006, 502, 10992, 0}; /* 8 busy / 1000 total = 0.8% */
    soak_cpu_ticks_t c_high = {1040, 514, 10946, 0};  /* 54 busy / 1000 total = 5.4% */
    double pct_clean = 0.0;
    double pct_high = 0.0;
    double pct_zero = -1.0;
    uint64_t ticks_clean = 0;
    uint64_t ticks_high = 0;
    uint64_t ticks_zero = 99;
    bool clean_ok = soak_compute_cpu_busy_pct_checked(&c0, &c_clean, &pct_clean, &ticks_clean);
    bool high_ok = soak_compute_cpu_busy_pct_checked(&c0, &c_high, &pct_high, &ticks_high);
    bool zero_ok = soak_compute_cpu_busy_pct_checked(&c0, &c0, &pct_zero, &ticks_zero);

    if (clean_ok && ticks_clean == 1000 && fabs(pct_clean - 0.8) < 0.01 && pct_clean < 2.0) {
        printf("CHECK cpu-delta-clean: PASS pct=%.2f limit=2.00 ticks=%llu\n", pct_clean,
               (unsigned long long)ticks_clean);
    } else {
        printf("CHECK cpu-delta-clean: FAIL ok=%d pct=%.2f ticks=%llu\n", clean_ok ? 1 : 0,
               pct_clean, (unsigned long long)ticks_clean);
        fails++;
    }

    if (high_ok && ticks_high == 1000 && fabs(pct_high - 5.4) < 0.01 && pct_high > 2.0) {
        printf("CHECK cpu-delta-injected-fail: PASS pct=%.2f limit=2.00 detected_over=1\n",
               pct_high);
    } else {
        printf("CHECK cpu-delta-injected-fail: FAIL ok=%d pct=%.2f\n", high_ok ? 1 : 0, pct_high);
        fails++;
    }

    if (!zero_ok && ticks_zero == 0) {
        printf("CHECK cpu-delta-zero-ticks-fail: PASS sampled=0 ticks=0\n");
    } else {
        printf("CHECK cpu-delta-zero-ticks-fail: FAIL sampled=%d ticks=%llu\n", zero_ok ? 1 : 0,
               (unsigned long long)ticks_zero);
        fails++;
    }

    /* 2. RSS flatness evaluator: flat PASS case and injected +12 MiB leak FAIL case */
    const soak_rss_sample_t flat_samples[6] = {
        {30.0, 20480}, {60.0, 20512}, {90.0, 20496}, {120.0, 20544}, {150.0, 20528}, {180.0, 20512},
    };
    soak_rss_eval_t ev_flat = soak_evaluate_rss(flat_samples, 6, 19800, SOAK_DEFAULT_MAX_RSS_KB);
    if (ev_flat.pass && ev_flat.delta_kb == 32 && ev_flat.peak_delta_kb == 64 &&
        !ev_flat.monotonic_leak) {
        printf("CHECK rss-flat-pass: PASS delta_kb=%lld peak_delta_kb=%lld slope=%.1f\n",
               (long long)ev_flat.delta_kb, (long long)ev_flat.peak_delta_kb,
               ev_flat.slope_kb_per_min);
    } else {
        printf("CHECK rss-flat-pass: FAIL pass=%d delta_kb=%lld peak_delta_kb=%lld\n",
               ev_flat.pass ? 1 : 0, (long long)ev_flat.delta_kb, (long long)ev_flat.peak_delta_kb);
        fails++;
    }

    const soak_rss_sample_t leak_samples[6] = {
        {30.0, 20480},  {150.0, 22938}, {270.0, 25396},
        {390.0, 27854}, {510.0, 30312}, {600.0, 32768},
    }; /* +12288 KiB (+12 MiB) monotonic growth */
    soak_rss_eval_t ev_leak = soak_evaluate_rss(leak_samples, 6, 20000, SOAK_DEFAULT_MAX_RSS_KB);
    if (!ev_leak.pass && ev_leak.delta_kb == 12288 && ev_leak.monotonic_leak) {
        printf("CHECK rss-injected-leak-fail: PASS delta_kb=%lld slope=%.1f detected_leak=1\n",
               (long long)ev_leak.delta_kb, ev_leak.slope_kb_per_min);
    } else {
        printf("CHECK rss-injected-leak-fail: FAIL pass=%d delta_kb=%lld mono=%d\n",
               ev_leak.pass ? 1 : 0, (long long)ev_leak.delta_kb, ev_leak.monotonic_leak ? 1 : 0);
        fails++;
    }

    /* 3. CSV parser with quoted spaced process name */
    char parsed[SOAK_MAX_TARGETS][SOAK_NAME_LEN];
    size_t nparsed =
        soak_parse_procs_csv("cfprefsd, Pulse, \"Hex Fiend\"", parsed, SOAK_MAX_TARGETS);
    if (nparsed == 3 && strcmp(parsed[0], "cfprefsd") == 0 && strcmp(parsed[1], "Pulse") == 0 &&
        strcmp(parsed[2], "Hex Fiend") == 0) {
        printf("CHECK csv-procs-parse: PASS count=%zu\n", nparsed);
    } else {
        printf("CHECK csv-procs-parse: FAIL count=%zu\n", nparsed);
        fails++;
    }

    /* 4. Live host CPU ticks readback */
    soak_cpu_ticks_t live_c0, live_c1;
    if (soak_read_cpu_ticks(&live_c0) == 0) {
        usleep(50000);
        if (soak_read_cpu_ticks(&live_c1) == 0) {
            double live_pct = 0.0;
            uint64_t live_ticks = 0;
            bool live_ok =
                soak_compute_cpu_busy_pct_checked(&live_c0, &live_c1, &live_pct, &live_ticks);
            if (live_ok && live_ticks > 0) {
                printf("CHECK live-host-cpu-sample: PASS pct=%.2f ticks=%llu\n", live_pct,
                       (unsigned long long)live_ticks);
            } else {
                printf("CHECK live-host-cpu-sample: FAIL ticks=0\n");
                fails++;
            }
        } else {
            printf("CHECK live-host-cpu-sample: FAIL second_read\n");
            fails++;
        }
    } else {
        printf("CHECK live-host-cpu-sample: FAIL first_read\n");
        fails++;
    }

    /* 5. Live host process sampling on getpid() + spawned idle child */
    int64_t self_rss = -1;
    int64_t self_ports = -1;
    if (soak_sample_pid_rss_and_ports(getpid(), &self_rss, &self_ports) == 0 && self_rss > 0) {
        printf("CHECK live-self-rss-sample: PASS pid=%d rss_kb=%lld ports=%lld\n", (int)getpid(),
               (long long)self_rss, (long long)self_ports);
    } else {
        printf("CHECK live-self-rss-sample: FAIL pid=%d rss_kb=%lld\n", (int)getpid(),
               (long long)self_rss);
        fails++;
    }

    int ready_pipe[2] = {-1, -1};
    int stop_pipe[2] = {-1, -1};
    if (pipe(ready_pipe) != 0 || pipe(stop_pipe) != 0) {
        printf("CHECK live-child-rss-sample: FAIL pipe errno=%d\n", errno);
        fails++;
    } else {
        pid_t child = fork();
        if (child < 0) {
            printf("CHECK live-child-rss-sample: FAIL fork errno=%d\n", errno);
            fails++;
            close(ready_pipe[0]);
            close(ready_pipe[1]);
            close(stop_pipe[0]);
            close(stop_pipe[1]);
        } else if (child == 0) {
            close(ready_pipe[0]);
            close(stop_pipe[1]);
            char b = 'R';
            (void)write(ready_pipe[1], &b, 1);
            close(ready_pipe[1]);
            char s = 0;
            (void)read(stop_pipe[0], &s, 1);
            close(stop_pipe[0]);
            _exit(0);
        } else {
            close(ready_pipe[1]);
            close(stop_pipe[0]);
            char b = 0;
            (void)read(ready_pipe[0], &b, 1);
            close(ready_pipe[0]);

            int64_t child_rss = -1;
            int64_t child_ports = -1;
            int sample_rc = soak_sample_pid_rss_and_ports(child, &child_rss, &child_ports);

            char stop_sig = 'Q';
            (void)write(stop_pipe[1], &stop_sig, 1);
            close(stop_pipe[1]);

            int status = 0;
            pid_t wpid = waitpid(child, &status, 0);
            bool clean_exit = (wpid == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);

            if (sample_rc == 0 && child_rss > 0 && clean_exit) {
                printf("CHECK live-child-rss-sample: PASS child_pid=%d rss_kb=%lld exit=0\n",
                       (int)child, (long long)child_rss);
            } else {
                printf("CHECK live-child-rss-sample: FAIL rc=%d rss_kb=%lld clean_exit=%d\n",
                       sample_rc, (long long)child_rss, clean_exit ? 1 : 0);
                fails++;
            }
        }
    }

    /* 6. Crash report directory delta check */
    char tmp_dir[] = "/tmp/eden-p2-live63-ips.XXXXXX";
    if (!mkdtemp(tmp_dir)) {
        printf("CHECK crash-dir-delta: FAIL mkdtemp errno=%d\n", errno);
        fails++;
    } else {
        int base = soak_count_crash_dir(tmp_dir);
        char ips_path[160];
        snprintf(ips_path, sizeof(ips_path), "%s/Pulse-2026-12-24.ips", tmp_dir);
        int fd = open(ips_path, O_CREAT | O_WRONLY | O_TRUNC, 0600);
        if (fd >= 0) {
            const char *msg = "{\"bug_type\":\"309\"}\n";
            (void)write(fd, msg, strlen(msg));
            close(fd);
        }
        int after = soak_count_crash_dir(tmp_dir);
        (void)unlink(ips_path);
        (void)rmdir(tmp_dir);
        if (base == 0 && after == 1) {
            printf("CHECK crash-dir-delta: PASS base=%d after=%d\n", base, after);
        } else {
            printf("CHECK crash-dir-delta: FAIL base=%d after=%d\n", base, after);
            fails++;
        }
    }

    /* 7. Negative zombie-exit check: unreaped SZOMB child must be excluded from sysctl poll */
    pid_t zchild = fork();
    if (zchild < 0) {
        printf("CHECK zombie-filter-negative: FAIL fork errno=%d\n", errno);
        fails++;
    } else if (zchild == 0) {
        _exit(0);
    } else {
        bool saw_zomb = false;
        for (int w = 0; w < 50; w++) {
            int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, zchild};
            struct kinfo_proc kp;
            size_t klen = sizeof(kp);
            memset(&kp, 0, sizeof(kp));
            if (sysctl(mib, 4, &kp, &klen, NULL, 0) == 0 && klen > 0 &&
                kp.kp_proc.p_stat == SZOMB) {
                saw_zomb = true;
                break;
            }
            usleep(10000);
        }
        soak_proc_entry_t *zprocs = NULL;
        size_t nzprocs = 0;
        bool found_in_poll = false;
        int zrc = soak_poll_sysctl_procs(&zprocs, &nzprocs);
        if (zrc == 0) {
            for (size_t i = 0; i < nzprocs; i++) {
                if (zprocs[i].pid == zchild) {
                    found_in_poll = true;
                    break;
                }
            }
            free(zprocs);
        }
        int zstatus = 0;
        (void)waitpid(zchild, &zstatus, 0);
        if (saw_zomb && zrc == 0 && !found_in_poll) {
            printf("CHECK zombie-filter-negative: PASS zpid=%d filtered=1\n", (int)zchild);
        } else {
            printf("CHECK zombie-filter-negative: FAIL saw_zomb=%d rc=%d found=%d\n",
                   saw_zomb ? 1 : 0, zrc, found_in_poll ? 1 : 0);
            fails++;
        }
    }

    /* 8. Negative incomplete-soak check: g_stop or now_ms < end_ms must fail completion */
    bool inc_sig = soak_is_complete(true, 1000ULL, 1000ULL);
    bool inc_early = soak_is_complete(false, 999ULL, 1000ULL);
    bool inc_done = soak_is_complete(false, 1000ULL, 1000ULL);
    if (!inc_sig && !inc_early && inc_done) {
        printf("CHECK incomplete-soak-negative: PASS sig_blocked=1 early_blocked=1 done=1\n");
    } else {
        printf("CHECK incomplete-soak-negative: FAIL sig=%d early=%d done=%d\n", inc_sig ? 1 : 0,
               inc_early ? 1 : 0, inc_done ? 1 : 0);
        fails++;
    }

    printf("FAILS=%d\n", fails);
    printf("P2-LIVE-63-IDLE-SOAK-SELFTEST-DONE\n");
    return fails == 0 ? 0 : 1;
}

static int run_soak(int duration_s, int warmup_s, int interval_s, double max_cpu_pct,
                    int64_t max_rss_kb, const char *procs_csv, const char *crash_dir) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = soak_handle_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    const char *break_env = getenv("EDEN_SOAK_BREAK");
    bool break_cpu = (break_env && strcmp(break_env, "cpu") == 0);
    bool break_rss = (break_env && strcmp(break_env, "rss") == 0);

    char target_names[SOAK_MAX_TARGETS][SOAK_NAME_LEN];
    size_t n_targets = soak_parse_procs_csv(procs_csv, target_names, SOAK_MAX_TARGETS);
    if (n_targets == 0) {
        fprintf(stderr, "FAIL: no target processes configured\n");
        printf("FAILS=1\nP2-LIVE-63-IDLE-SOAK-DONE\n");
        return 1;
    }

    soak_target_t targets[SOAK_MAX_TARGETS];
    memset(targets, 0, sizeof(targets));
    for (size_t i = 0; i < n_targets; i++) {
        snprintf(targets[i].name, sizeof(targets[i].name), "%s", target_names[i]);
        targets[i].pid = -1;
        targets[i].initial_kb = -1;
        targets[i].warmup_kb = -1;
        targets[i].peak_kb = -1;
        targets[i].final_kb = -1;
        targets[i].initial_ports = -1;
        targets[i].final_ports = -1;
    }

    int baseline_crashes = soak_count_crash_dir(crash_dir);
    uint64_t start_ms = soak_now_ms();
    uint64_t warmup_end_ms = start_ms + (uint64_t)warmup_s * 1000ULL;
    uint64_t end_ms = start_ms + (uint64_t)duration_s * 1000ULL;

    printf("SOAK_START duration=%d warmup=%d interval=%d max_cpu=%.2f max_rss_kb=%lld "
           "targets=%zu baseline_crashes=%d break=%s\n",
           duration_s, warmup_s, interval_s, max_cpu_pct, (long long)max_rss_kb, n_targets,
           baseline_crashes, break_env ? break_env : "none");
    fflush(stdout);

    soak_cpu_ticks_t cpu_win_start;
    soak_cpu_ticks_t cpu_prev;
    bool has_cpu_win_start = false;
    bool has_cpu_prev = (soak_read_cpu_ticks(&cpu_prev) == 0);
    if (warmup_s == 0 && has_cpu_prev) {
        cpu_win_start = cpu_prev;
        has_cpu_win_start = true;
    }

    int sample_idx = 0;
    while (!g_stop) {
        uint64_t now_ms = soak_now_ms();
        double elapsed_s = (double)(now_ms - start_ms) / 1000.0;
        bool post_warmup = (now_ms >= warmup_end_ms);

        soak_cpu_ticks_t cpu_now;
        double interval_cpu = -1.0;
        if (soak_read_cpu_ticks(&cpu_now) == 0) {
            if (has_cpu_prev) {
                double iv_pct = 0.0;
                if (soak_compute_cpu_busy_pct_checked(&cpu_prev, &cpu_now, &iv_pct, NULL)) {
                    interval_cpu = iv_pct;
                }
            }
            if (post_warmup && !has_cpu_win_start) {
                cpu_win_start = cpu_now;
                has_cpu_win_start = true;
            }
            cpu_prev = cpu_now;
            has_cpu_prev = true;
        }

        soak_proc_entry_t *procs = NULL;
        size_t n_procs = 0;
        int poll_rc = soak_poll_sysctl_procs(&procs, &n_procs);

        for (size_t i = 0; i < n_targets; i++) {
            pid_t found = -1;
            if (poll_rc == 0) {
                found = soak_find_target_pid(targets[i].name, procs, n_procs);
            } else if (strcmp(targets[i].name, "self") == 0) {
                found = getpid();
            }

            if (found <= 0) {
                if (targets[i].seen) {
                    targets[i].exited_or_crashed = true;
                }
                continue;
            }

            if (targets[i].seen && targets[i].pid != found) {
                targets[i].exited_or_crashed = true;
            }
            targets[i].pid = found;
            targets[i].seen = true;

            int64_t rss_kb = -1;
            int64_t ports = -1;
            if (soak_sample_pid_rss_and_ports(found, &rss_kb, &ports) == 0 && rss_kb > 0) {
                if (break_rss && i == 0) {
                    /* Inject +12 MiB monotonic growth over the run */
                    rss_kb += (int64_t)(sample_idx * 4096 + 4096);
                }
                if (targets[i].initial_kb < 0) {
                    targets[i].initial_kb = rss_kb;
                    targets[i].initial_ports = ports;
                }
                targets[i].final_kb = rss_kb;
                targets[i].final_ports = ports;
                if (rss_kb > targets[i].peak_kb) {
                    targets[i].peak_kb = rss_kb;
                }
                if (post_warmup) {
                    if (!targets[i].has_warmup) {
                        targets[i].warmup_kb = rss_kb;
                        targets[i].has_warmup = true;
                    }
                    if (targets[i].sample_count < SOAK_MAX_SAMPLES) {
                        targets[i].samples[targets[i].sample_count].t_sec = elapsed_s;
                        targets[i].samples[targets[i].sample_count].rss_kb = rss_kb;
                        targets[i].sample_count++;
                    }
                }
            }
        }
        free(procs);

        printf("SOAK_SAMPLE idx=%d t=%.1f post_warmup=%d cpu_pct=%.2f\n", sample_idx, elapsed_s,
               post_warmup ? 1 : 0, interval_cpu >= 0.0 ? interval_cpu : 0.0);
        fflush(stdout);
        sample_idx++;

        if (now_ms >= end_ms) {
            break;
        }
        uint64_t remain_ms = end_ms - now_ms;
        uint64_t sleep_ms = (uint64_t)interval_s * 1000ULL;
        if (sleep_ms > remain_ms) {
            sleep_ms = remain_ms;
        }
        if (sleep_ms > 0) {
            usleep((useconds_t)(sleep_ms * 1000ULL));
        }
    }

    int fails = 0;

    /* Fail if soak was interrupted or ended before the full duration */
    uint64_t final_now_ms = soak_now_ms();
    if (soak_is_complete(g_stop != 0, final_now_ms, end_ms)) {
        printf("CHECK soak-complete: PASS elapsed_s=%.1f target_s=%d interrupted=0\n",
               (double)(final_now_ms - start_ms) / 1000.0, duration_s);
    } else {
        printf("CHECK soak-complete: FAIL elapsed_s=%.1f target_s=%d interrupted=%d\n",
               (double)(final_now_ms - start_ms) / 1000.0, duration_s, g_stop ? 1 : 0);
        fails++;
    }

    /* Evaluate overall idle CPU % across post-warmup window (require total > 0 ticks) */
    double overall_cpu_pct = 0.0;
    uint64_t overall_cpu_ticks = 0;
    bool cpu_sampled = false;
    soak_cpu_ticks_t cpu_end;
    if (has_cpu_win_start && soak_read_cpu_ticks(&cpu_end) == 0) {
        cpu_sampled = soak_compute_cpu_busy_pct_checked(&cpu_win_start, &cpu_end, &overall_cpu_pct,
                                                        &overall_cpu_ticks);
    }
    if (break_cpu) {
        double injected = max_cpu_pct + 3.4;
        if (injected < 5.4) {
            injected = 5.4;
        }
        overall_cpu_pct = injected;
        cpu_sampled = true;
    }

    if (cpu_sampled && overall_cpu_pct <= max_cpu_pct) {
        printf("CHECK idle-cpu: PASS avg_pct=%.2f max_pct=%.2f ticks=%llu\n", overall_cpu_pct,
               max_cpu_pct, (unsigned long long)overall_cpu_ticks);
    } else {
        printf("CHECK idle-cpu: FAIL avg_pct=%.2f max_pct=%.2f sampled=%d ticks=%llu\n",
               overall_cpu_pct, max_cpu_pct, cpu_sampled ? 1 : 0,
               (unsigned long long)overall_cpu_ticks);
        fails++;
    }

    /* Evaluate per-target RSS flatness and survival */
    for (size_t i = 0; i < n_targets; i++) {
        char label[SOAK_NAME_LEN];
        soak_sanitize_label(targets[i].name, label, sizeof(label));

        if (!targets[i].seen || targets[i].sample_count == 0) {
            printf("CHECK proc-%s: FAIL reason=missing seen=%d samples=%zu\n", label,
                   targets[i].seen ? 1 : 0, targets[i].sample_count);
            fails++;
            continue;
        }

        if (break_rss && i == 0 && targets[i].sample_count >= 1) {
            /* Guarantee injected +12 MiB growth even on very short runs */
            if (targets[i].sample_count < SOAK_MAX_SAMPLES) {
                size_t k = targets[i].sample_count;
                targets[i].samples[k].t_sec =
                    targets[i].samples[k - 1].t_sec + (double)(interval_s > 0 ? interval_s : 1);
                targets[i].samples[k].rss_kb = targets[i].samples[0].rss_kb + 12288LL;
                targets[i].sample_count++;
            } else {
                targets[i].samples[targets[i].sample_count - 1].rss_kb =
                    targets[i].samples[0].rss_kb + 12288LL;
            }
        }

        soak_rss_eval_t ev = soak_evaluate_rss(targets[i].samples, targets[i].sample_count,
                                               targets[i].initial_kb, max_rss_kb);
        int64_t port_delta = (targets[i].initial_ports >= 0 && targets[i].final_ports >= 0)
                                 ? (targets[i].final_ports - targets[i].initial_ports)
                                 : 0;

        bool ok = (!targets[i].exited_or_crashed && ev.pass);
        printf("CHECK proc-%s: %s pid=%d init_kb=%lld warmup_kb=%lld peak_kb=%lld final_kb=%lld "
               "delta_kb=%lld peak_delta_kb=%lld slope_kb_min=%.1f ports=%lld port_delta=%lld "
               "exited=%d samples=%zu\n",
               label, ok ? "PASS" : "FAIL", (int)targets[i].pid, (long long)ev.initial_kb,
               (long long)ev.warmup_kb, (long long)ev.peak_kb, (long long)ev.final_kb,
               (long long)ev.delta_kb, (long long)ev.peak_delta_kb, ev.slope_kb_per_min,
               (long long)targets[i].final_ports, (long long)port_delta,
               targets[i].exited_or_crashed ? 1 : 0, targets[i].sample_count);
        if (!ok) {
            fails++;
        }
    }

    /* Evaluate crash reports delta */
    int final_crashes = soak_count_crash_dir(crash_dir);
    int crash_delta = (final_crashes > baseline_crashes) ? (final_crashes - baseline_crashes) : 0;
    if (crash_delta == 0) {
        printf("CHECK crash-reports: PASS base=%d final=%d delta=0\n", baseline_crashes,
               final_crashes);
    } else {
        printf("CHECK crash-reports: FAIL base=%d final=%d delta=%d\n", baseline_crashes,
               final_crashes, crash_delta);
        fails++;
    }

    printf("FAILS=%d\n", fails);
    printf("P2-LIVE-63-IDLE-SOAK-DONE\n");
    fflush(stdout);
    return fails == 0 ? 0 : 1;
}

int main(int argc, char **argv) {
    bool selftest = (argc == 1);
    bool run_mode = false;
    int duration_s = SOAK_DEFAULT_DURATION;
    int warmup_s = SOAK_DEFAULT_WARMUP;
    int interval_s = SOAK_DEFAULT_INTERVAL;
    double max_cpu_pct = SOAK_DEFAULT_MAX_CPU;
    int64_t max_rss_kb = SOAK_DEFAULT_MAX_RSS_KB;
    const char *procs_csv = SOAK_DEFAULT_PROCS;
    const char *crash_dir = SOAK_DEFAULT_CRASH_DIR;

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
        } else if (strcmp(argv[i], "--warmup") == 0 && i + 1 < argc) {
            warmup_s = atoi(argv[++i]);
            if (warmup_s < 0) {
                warmup_s = 0;
            }
        } else if (strcmp(argv[i], "--interval") == 0 && i + 1 < argc) {
            interval_s = atoi(argv[++i]);
            if (interval_s < 1) {
                interval_s = 1;
            }
        } else if (strcmp(argv[i], "--max-cpu") == 0 && i + 1 < argc) {
            max_cpu_pct = atof(argv[++i]);
            if (max_cpu_pct < 0.0) {
                max_cpu_pct = 0.0;
            }
        } else if (strcmp(argv[i], "--max-rss-kb") == 0 && i + 1 < argc) {
            max_rss_kb = strtoll(argv[++i], NULL, 10);
            if (max_rss_kb < 0) {
                max_rss_kb = 0;
            }
        } else if (strcmp(argv[i], "--procs") == 0 && i + 1 < argc) {
            procs_csv = argv[++i];
        } else if (strcmp(argv[i], "--crash-dir") == 0 && i + 1 < argc) {
            crash_dir = argv[++i];
        } else {
            fprintf(stderr,
                    "Usage: %s [--selftest | --run [--duration <sec>] [--warmup <sec>] "
                    "[--interval <sec>] [--max-cpu <pct>] [--max-rss-kb <kb>] "
                    "[--procs <csv>] [--crash-dir <dir>]]\n",
                    argv[0]);
            return 2;
        }
    }

    if (selftest) {
        return run_selftest();
    }
    if (run_mode) {
        return run_soak(duration_s, warmup_s, interval_s, max_cpu_pct, max_rss_kb, procs_csv,
                        crash_dir);
    }
    return run_selftest();
}
