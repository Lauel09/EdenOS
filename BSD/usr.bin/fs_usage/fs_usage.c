// SPDX-License-Identifier: MPL-2.0
// BSD/usr.bin/fs_usage/fs_usage.c
// Live filesystem, syscall, VM, and network activity tracer over ktrace.framework.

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
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static _Atomic bool g_stop = false;

static void on_sig(int sig) {
    (void)sig;
    atomic_store(&g_stop, true);
}

static void usage(void) {
    fprintf(stderr,
        "usage: fs_usage [-w] [-e] [-t seconds] [-f filesys|network|pathname|cachehit] [pid|proc ...]\n");
}

static bool is_numeric(const char *s) {
    if (!s || !*s) return false;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9') return false;
    }
    return true;
}

int main(int argc, char **argv) {
    bool wide = false;
    bool exclude_mode = false;
    bool filt_filesys = false;
    bool filt_network = false;
    bool filt_pathname = false;
    bool filt_cachehit = false;
    bool any_mode_filter = false;
    int duration_sec = 0;

    int ch;
    while ((ch = getopt(argc, argv, "wef:t:h")) != -1) {
        switch (ch) {
        case 'w':
            wide = true;
            break;
        case 'e':
            exclude_mode = true;
            break;
        case 'f':
            any_mode_filter = true;
            if (strcmp(optarg, "filesys") == 0) filt_filesys = true;
            else if (strcmp(optarg, "network") == 0) filt_network = true;
            else if (strcmp(optarg, "pathname") == 0) filt_pathname = true;
            else if (strcmp(optarg, "cachehit") == 0) filt_cachehit = true;
            else {
                fprintf(stderr, "fs_usage: unknown filter mode '%s'\n", optarg);
                return 2;
            }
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

    if (!any_mode_filter) {
        filt_filesys = true;
        filt_network = true;
        filt_pathname = true;
    }

    ktrace_session_t s = ktrace_session_create();
    if (!s) {
        fprintf(stderr, "fs_usage: failed to create ktrace session\n");
        return 1;
    }

    /* Exclude ourselves by default if in exclude mode or unfiltered */
    if (exclude_mode || optind == argc) {
        ktrace_exclude_pid(s, getpid());
    }

    for (int i = optind; i < argc; i++) {
        const char *arg = argv[i];
        if (is_numeric(arg)) {
            pid_t pid = (pid_t)atoi(arg);
            if (exclude_mode) ktrace_exclude_pid(s, pid);
            else ktrace_filter_pid(s, pid);
        } else {
            if (exclude_mode) ktrace_exclude_process(s, arg);
            else ktrace_filter_process(s, arg);
        }
    }

    __block uint64_t ev_count = 0;
    __block uint64_t prev_ns = 0;

    void (^cb)(ktrace_event_t) = ^(ktrace_event_t ev) {
        uint64_t ns = 0;
        ktrace_convert_timestamp_to_nanoseconds(s, ev->timestamp, &ns);
        uint64_t delta_us = (prev_ns && ns > prev_ns) ? ((ns - prev_ns) / 1000ULL) : 0;
        prev_ns = ns;

        struct tm tm_buf;
        time_t sec = ev->walltime.tv_sec;
        localtime_r(&sec, &tm_buf);

        const char *name = ev->debugname ? ev->debugname : "kdebug_event";
        const char *cmd = ev->command ? ev->command : "kernel";

        if (wide) {
            printf("%02d:%02d:%02d.%06d  %-28s 0x%08x  a1=0x%llx a2=0x%llx a3=0x%llx  %6llu.%03llu us  %s.%llu\n",
                   tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec, (int)ev->walltime.tv_usec,
                   name, ev->debugid,
                   (unsigned long long)ev->arg1, (unsigned long long)ev->arg2,
                   (unsigned long long)ev->arg3,
                   (unsigned long long)delta_us, (unsigned long long)((ns % 1000ULL)),
                   cmd, (unsigned long long)ev->threadid);
        } else {
            printf("%02d:%02d:%02d.%06d  %-22.22s 0x%08x  0x%-8llx  %6llu us  %s.%llu\n",
                   tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec, (int)ev->walltime.tv_usec,
                   name, ev->debugid, (unsigned long long)ev->arg1,
                   (unsigned long long)delta_us,
                   cmd, (unsigned long long)ev->threadid);
        }
        ev_count++;
        if ((ev_count & 63) == 0) fflush(stdout);
    };

    if (filt_filesys || filt_pathname || filt_cachehit) {
        ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_FSYSTEM, 0),
                            KDBG_CLASS_ENCODE(DBG_FSYSTEM + 1, 0), cb);
        ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_BSD, DBG_BSD_EXCP_SC),
                            KDBG_CLASS_ENCODE(DBG_BSD, DBG_BSD_EXCP_SC + 1), cb);
        ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_VM),
                            KDBG_CLASS_ENCODE(DBG_MACH, DBG_MACH_VM + 1), cb);
    }
    if (filt_network) {
        ktrace_events_range(s, KDBG_CLASS_ENCODE(DBG_NETWORK, 0),
                            KDBG_CLASS_ENCODE(DBG_NETWORK + 1, 0), cb);
    }

    int rc = ktrace_start(s, NULL);
    if (rc != 0) {
        fprintf(stderr, "fs_usage: ktrace_start failed: %s (%d)\n", strerror(rc), rc);
        ktrace_session_destroy(s);
        return 1;
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    if (duration_sec > 0) {
        for (int i = 0; i < duration_sec * 10 && !atomic_load(&g_stop); i++) {
            usleep(100000);
        }
    } else {
        while (!atomic_load(&g_stop)) {
            usleep(100000);
        }
    }

    ktrace_end(s, 1);
    fflush(stdout);
    ktrace_session_destroy(s);
    return 0;
}
