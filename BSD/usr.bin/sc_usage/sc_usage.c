// SPDX-License-Identifier: MPL-2.0
// BSD/usr.bin/sc_usage/sc_usage.c
// System call, Mach trap, IPC, and scheduler usage statistics over ktrace.framework.

#include <ktrace/session.h>
#include <errno.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/kdebug.h>
#include <unistd.h>

static _Atomic bool g_stop = false;

static void on_sig(int sig) {
    (void)sig;
    atomic_store(&g_stop, true);
}

static void usage(void) {
    fprintf(stderr, "usage: sc_usage [-c codefile] [-l] [-t seconds] [pid|proc]\n");
}

static bool is_numeric(const char *s) {
    if (!s || !*s) return false;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9') return false;
    }
    return true;
}

typedef struct {
    uint32_t eventid;
    char name[48];
    uint64_t count;
    uint64_t total_ns;
} sc_stat_t;

typedef struct {
    uint64_t tid;
    uint32_t eventid;
    uint64_t start_ns;
} inflight_t;

#define MAX_STATS 512
#define MAX_INFLIGHT 256

static int cmp_stat_desc(const void *a, const void *b) {
    const sc_stat_t *sa = (const sc_stat_t *)a;
    const sc_stat_t *sb = (const sc_stat_t *)b;
    if (sb->count > sa->count) return 1;
    if (sb->count < sa->count) return -1;
    return 0;
}

int main(int argc, char **argv) {
    const char *codefile = NULL;
    bool log_mode = false;
    int duration_sec = 0;

    int ch;
    while ((ch = getopt(argc, argv, "c:lt:h")) != -1) {
        switch (ch) {
        case 'c':
            codefile = optarg;
            break;
        case 'l':
            log_mode = true;
            break;
        case 't':
            duration_sec = atoi(optarg);
            if (duration_sec < 0) duration_sec = 0;
            break;
        case 'h':
        default:
            usage();
            return (ch == 'h') ? 0 : 2;
        }
    }
    (void)codefile;

    ktrace_session_t s = ktrace_session_create();
    if (!s) {
        fprintf(stderr, "sc_usage: failed to create ktrace session\n");
        return 1;
    }

    if (optind < argc) {
        const char *target = argv[optind];
        if (is_numeric(target)) {
            ktrace_filter_pid(s, (pid_t)atoi(target));
        } else {
            ktrace_filter_process(s, target);
        }
    } else {
        ktrace_exclude_pid(s, getpid());
    }

    sc_stat_t *stats = calloc(MAX_STATS, sizeof(sc_stat_t));
    inflight_t *inflight = calloc(MAX_INFLIGHT, sizeof(inflight_t));
    __block size_t stat_count = 0;
    __block uint64_t total_events = 0;
    __block uint64_t sched_switches = 0;
    __block uint64_t ipc_events = 0;

    void (^cb)(ktrace_event_t) = ^(ktrace_event_t ev) {
        uint32_t eventid = ev->debugid & 0xfffffffcU;
        uint32_t func = ev->debugid & (DBG_FUNC_START | DBG_FUNC_END);
        uint32_t cls = KDBG_EXTRACT_CLASS(ev->debugid);
        uint32_t sub = KDBG_EXTRACT_SUBCLASS(ev->debugid);

        total_events++;
        if (cls == DBG_MACH && sub == DBG_MACH_SCHED) {
            sched_switches++;
            return;
        }
        if (cls == DBG_MACH && sub == DBG_MACH_IPC) {
            ipc_events++;
        }

        uint64_t ns = 0;
        ktrace_convert_timestamp_to_nanoseconds(s, ev->timestamp, &ns);

        if (func == DBG_FUNC_START) {
            size_t slot = (size_t)(ev->threadid % MAX_INFLIGHT);
            inflight[slot].tid = ev->threadid;
            inflight[slot].eventid = eventid;
            inflight[slot].start_ns = ns;
            return;
        }

        uint64_t elapsed_ns = 0;
        if (func == DBG_FUNC_END) {
            size_t slot = (size_t)(ev->threadid % MAX_INFLIGHT);
            if (inflight[slot].tid == ev->threadid && inflight[slot].eventid == eventid &&
                ns >= inflight[slot].start_ns) {
                elapsed_ns = ns - inflight[slot].start_ns;
                inflight[slot].tid = 0;
            }
        }

        /* Find or insert stat entry */
        size_t idx = stat_count;
        for (size_t i = 0; i < stat_count; i++) {
            if (stats[i].eventid == eventid) {
                idx = i;
                break;
            }
        }
        if (idx == stat_count) {
            if (stat_count >= MAX_STATS) return;
            idx = stat_count++;
            stats[idx].eventid = eventid;
            if (ev->debugname && ev->debugname[0]) {
                strlcpy(stats[idx].name, ev->debugname, sizeof(stats[idx].name));
            } else {
                snprintf(stats[idx].name, sizeof(stats[idx].name), "0x%08x", eventid);
            }
        }
        stats[idx].count++;
        stats[idx].total_ns += elapsed_ns;
    };

    ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_BSD, DBG_BSD_EXCP_SC),
                        KDBG_CLASS_ENCODE(DBG_BSD, DBG_BSD_EXCP_SC + 1), cb);
    ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_EXCP_SC),
                        KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_EXCP_SC + 1), cb);
    ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_IPC),
                        KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_IPC + 1), cb);
    ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_SCHED),
                        KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_SCHED + 1), cb);

    int rc = ktrace_start(s, NULL);
    if (rc != 0) {
        fprintf(stderr, "sc_usage: ktrace_start failed: %s (%d)\n", strerror(rc), rc);
        free(stats);
        free(inflight);
        ktrace_session_destroy(s);
        return 1;
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    int wait_steps = (duration_sec > 0) ? duration_sec * 10 : 10;
    for (int i = 0; i < wait_steps && !atomic_load(&g_stop); i++) {
        usleep(100000);
        if (duration_sec == 0 && !log_mode) {
            i = 0;
        }
    }

    ktrace_end(s, 1);

    if (stat_count > 1) {
        qsort(stats, stat_count, sizeof(sc_stat_t), cmp_stat_desc);
    }

    printf("%-32s %12s %14s\n", "TYPE", "NUMBER", "CPU_TIME(us)");
    printf("%-32s %12s %14s\n", "--------------------------------", "------------", "--------------");
    size_t limit = stat_count < 40 ? stat_count : 40;
    for (size_t i = 0; i < limit; i++) {
        printf("%-32.32s %12llu %14.1f\n",
               stats[i].name,
               (unsigned long long)stats[i].count,
               (double)stats[i].total_ns / 1000.0);
    }
    printf("\nTOTAL_EVENTS=%llu SCHED_EVENTS=%llu IPC_EVENTS=%llu DISTINCT_CALLS=%zu\n",
           (unsigned long long)total_events,
           (unsigned long long)sched_switches,
           (unsigned long long)ipc_events,
           stat_count);
    fflush(stdout);

    free(stats);
    free(inflight);
    ktrace_session_destroy(s);
    return 0;
}
