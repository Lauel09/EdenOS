/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * guigate_idle.c -- Terminal-driven idle-CPU check for HB-GUI-interact-gate.sh.
 *
 * Samples host_statistics(HOST_CPU_LOAD_INFO) at the start and end of a short
 * window and reports the busy CPU percentage. An idle EdenOS desktop must stay
 * under the P2-LIVE-63 limit (2%). Runs inside the guest, no window, no pointer.
 *
 * Usage: guigate-idle [seconds] [max_pct]
 */
#include <mach/mach.h>
#include <mach/mach_host.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    uint64_t user;
    uint64_t system;
    uint64_t idle;
    uint64_t nice;
} cpu_ticks_t;

static int read_ticks(cpu_ticks_t *out) {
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

static uint64_t sub_ticks(uint64_t a, uint64_t b) {
    return a >= b ? a - b : 0;
}

int main(int argc, char **argv) {
    long seconds = argc > 1 ? atol(argv[1]) : 5;
    double max_pct = argc > 2 ? atof(argv[2]) : 2.0;
    if (seconds < 1) {
        seconds = 1;
    }
    if (max_pct <= 0.0) {
        max_pct = 2.0;
    }

    cpu_ticks_t a, b;
    if (read_ticks(&a) != 0) {
        printf("GUIGATE-IDLE avg_pct=-1 limit=%.1f ticks=0\n", max_pct);
        return 1;
    }
    struct timespec req = {seconds, 0};
    struct timespec rem;
    while (nanosleep(&req, &rem) != 0) {
        req = rem;
    }
    if (read_ticks(&b) != 0) {
        printf("GUIGATE-IDLE avg_pct=-1 limit=%.1f ticks=0\n", max_pct);
        return 1;
    }

    uint64_t busy = sub_ticks(b.user, a.user) + sub_ticks(b.system, a.system) +
                    sub_ticks(b.nice, a.nice);
    uint64_t idle = sub_ticks(b.idle, a.idle);
    uint64_t total = busy + idle;
    double pct = total > 0 ? (double)busy * 100.0 / (double)total : 0.0;
    int ok = pct <= max_pct;

    printf("GUIGATE-IDLE avg_pct=%.2f limit=%.1f ticks=%llu\n",
           pct, max_pct, (unsigned long long)total);
    return ok ? 0 : 1;
}
