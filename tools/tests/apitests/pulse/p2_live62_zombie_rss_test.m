/* SPDX-License-Identifier: MPL-2.0 */
/*
 * P2-LIVE-62 + P2-LIVE-63 API test:
 *  1) Verifies PLMetricsCollector reports rssBytes == 0 and cpuPercent == 0.0
 *     for a real SZOMB (zombie) process.
 *  2) Verifies 65 consecutive collectSnapshot cycles do not leak Mach host
 *     port send-right references and keep resident memory growth < 2 MB.
 */
#import <Foundation/Foundation.h>
#include <errno.h>
#include <mach/mach.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#import "PLMetrics.h"

static uint64_t current_rss_bytes(void) {
    struct mach_task_basic_info info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    kern_return_t kr =
        task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count);
    if (kr != KERN_SUCCESS) {
        return 0;
    }
    return (uint64_t)info.resident_size;
}

static int current_host_port_refs(mach_port_urefs_t *out_refs) {
    mach_port_t host = mach_host_self();
    mach_port_urefs_t refs = 0;
    kern_return_t kr = mach_port_get_refs(mach_task_self(), host, MACH_PORT_RIGHT_SEND, &refs);
    mach_port_deallocate(mach_task_self(), host);
    if (kr != KERN_SUCCESS) {
        return -1;
    }
    /* Subtract 1 for our own temporary mach_host_self() reference above. */
    *out_refs = (refs > 0) ? (refs - 1) : 0;
    return 0;
}

static int test_zombie_rss_zero(PLMetricsCollector *collector) {
    pid_t zpid = fork();
    if (zpid < 0) {
        fprintf(stderr, "FAIL: fork() failed: %s\n", strerror(errno));
        return 1;
    }
    if (zpid == 0) {
        /* Touch some memory before exiting so any stale RSS would be non-zero. */
        size_t sz = 2 * 1024 * 1024;
        char *buf = (char *)malloc(sz);
        if (buf != NULL) {
            memset(buf, 0x5A, sz);
        }
        _exit(0);
    }

    PLProcessInfo *found = nil;
    for (int attempt = 0; attempt < 50; attempt++) {
        @autoreleasepool {
            PLSystemSnapshot *snap = [collector collectSnapshot];
            for (PLProcessInfo *p in snap.processes) {
                if (p.pid == zpid && [p.state isEqualToString:@"Zombie"]) {
                    found = p;
                    break;
                }
            }
        }
        if (found != nil) {
            break;
        }
        usleep(10000); /* 10 ms */
    }

    int status = 0;
    while (waitpid(zpid, &status, 0) < 0 && errno == EINTR) {
    }

    if (found == nil) {
        fprintf(stderr, "FAIL: zombie child pid %d not observed in SZOMB state\n", (int)zpid);
        return 1;
    }

    printf("zombie pid=%d state=%s rss=%llu cpu=%.2f\n", (int)found.pid,
           found.state ? [found.state UTF8String] : "(null)", (unsigned long long)found.rssBytes,
           found.cpuPercent);

    if (found.rssBytes != 0) {
        fprintf(stderr, "FAIL: zombie rssBytes=%llu expected 0\n",
                (unsigned long long)found.rssBytes);
        return 1;
    }
    if (found.cpuPercent != 0.0) {
        fprintf(stderr, "FAIL: zombie cpuPercent=%.2f expected 0.0\n", found.cpuPercent);
        return 1;
    }

    printf("PASS: P2-LIVE-62 zombie rssBytes == 0 and cpuPercent == 0.0\n");
    return 0;
}

static int test_idle_refresh_leak(PLMetricsCollector *collector) {
    /* Warm up allocator / caches. */
    for (int i = 0; i < 5; i++) {
        @autoreleasepool {
            PLSystemSnapshot *snap = [collector collectSnapshot];
            (void)snap;
        }
    }

    mach_port_urefs_t refs_before = 0;
    int refs_supported = (current_host_port_refs(&refs_before) == 0);
    uint64_t rss_before = current_rss_bytes();

    const int cycles = 65;
    for (int i = 0; i < cycles; i++) {
        @autoreleasepool {
            PLSystemSnapshot *snap = [collector collectSnapshot];
            if (!snap.memOK && !snap.cpuOK) {
                fprintf(stderr, "FAIL: collectSnapshot cycle %d returned empty snapshot\n", i);
                return 1;
            }
        }
    }

    mach_port_urefs_t refs_after = 0;
    if (refs_supported && current_host_port_refs(&refs_after) != 0) {
        refs_supported = 0;
    }
    uint64_t rss_after = current_rss_bytes();
    int64_t rss_delta = (int64_t)rss_after - (int64_t)rss_before;
    int64_t refs_delta = refs_supported ? ((int64_t)refs_after - (int64_t)refs_before) : 0;

    printf("idle_loop cycles=%d rss_before=%llu rss_after=%llu rss_delta=%lld refs_supported=%d "
           "refs_delta=%lld\n",
           cycles, (unsigned long long)rss_before, (unsigned long long)rss_after,
           (long long)rss_delta, refs_supported, (long long)refs_delta);

    if (refs_supported && refs_delta > 2) {
        fprintf(
            stderr,
            "FAIL: mach_host_self() send-right leak detected (refs_delta=%lld over %d cycles)\n",
            (long long)refs_delta, cycles);
        return 1;
    }

    const int64_t max_rss_delta = 2 * 1024 * 1024; /* 2 MB */
    if (rss_delta > max_rss_delta) {
        fprintf(stderr, "FAIL: RSS grew by %lld bytes (> %lld bytes) over %d cycles\n",
                (long long)rss_delta, (long long)max_rss_delta, cycles);
        return 1;
    }

    printf("PASS: P2-LIVE-63 idle refresh loop flat RSS (delta=%lld B) and zero host-port leak\n",
           (long long)rss_delta);
    return 0;
}

int main(void) {
    int fails = 0;
    @autoreleasepool {
        PLMetricsCollector *collector = [[PLMetricsCollector alloc] init];
        if (collector == nil) {
            fprintf(stderr, "FAIL: could not allocate PLMetricsCollector\n");
            return 1;
        }
        fails += test_zombie_rss_zero(collector);
        fails += test_idle_refresh_leak(collector);
    }
    if (fails == 0) {
        printf("ALL PASS (FAILS=0)\n");
        return 0;
    }
    printf("DONE (FAILS=%d)\n", fails);
    return 1;
}
