// SPDX-License-Identifier: MPL-2.0
// Contributor name: Siddharth Upadhyay
// Contributor email: siddharthu333@gmail.com
// Year: 2026
// fsref_registry_thread_test.c
// Multithreaded stress test for the CoreFoundation/CoreServices FSRef registry:
// multiple threads concurrently call FSPathMakeRef and CFURLCreateFromFSRef on
// shared hot paths (forcing dictionary overwrites) and distinct paths (forcing
// dictionary growth/rehashes), starting together at a spin barrier so lazy
// initialization is also raced.

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define NUM_THREADS 8
#define NUM_SHARED 4
#define NUM_DISTINCT_PER_THREAD 32
#define ITERATIONS 2000

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, int ok) {
    g_checks++;
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        g_fails++;
        printf("CHECK %s: FAIL\n", name);
    }
}

typedef struct {
    int tid;
    const char *sharedPaths[NUM_SHARED];
    const char *sharedCanon[NUM_SHARED];
    char distinctPaths[NUM_DISTINCT_PER_THREAD][PATH_MAX];
    char distinctCanon[NUM_DISTINCT_PER_THREAD][PATH_MAX];
    _Atomic int *ready;
    _Atomic int *go;
    int nullCount;
    int mismatchCount;
    int makeRefFails;
} ThreadCtx;

static int cfurl_matches(CFURLRef url, const char *expected) {
    if (!url || !expected)
        return 0;
    char buf[PATH_MAX];
    buf[0] = '\0';
    if (!CFURLGetFileSystemRepresentation(url, true, (UInt8 *)buf, (CFIndex)sizeof(buf)))
        return 0;
    return strcmp(buf, expected) == 0;
}

static void *worker(void *arg) {
    ThreadCtx *ctx = (ThreadCtx *)arg;
    atomic_fetch_add(ctx->ready, 1);
    while (atomic_load(ctx->go) == 0) {
        /* spin until all threads are ready */
    }

    for (int i = 0; i < ITERATIONS; i++) {
        int s = (i + ctx->tid) % NUM_SHARED;
        FSRef ref;
        Boolean isDir = false;
        memset(&ref, 0, sizeof(ref));
        if (FSPathMakeRef((const UInt8 *)ctx->sharedPaths[s], &ref, &isDir) != 0) {
            ctx->makeRefFails++;
            continue;
        }
        CFURLRef url = CFURLCreateFromFSRef(kCFAllocatorDefault, &ref);
        if (!url) {
            ctx->nullCount++;
        } else {
            if (!cfurl_matches(url, ctx->sharedCanon[s]))
                ctx->mismatchCount++;
            CFRelease(url);
        }

        int d = i % NUM_DISTINCT_PER_THREAD;
        memset(&ref, 0, sizeof(ref));
        if (FSPathMakeRef((const UInt8 *)ctx->distinctPaths[d], &ref, &isDir) != 0) {
            ctx->makeRefFails++;
            continue;
        }
        url = CFURLCreateFromFSRef(kCFAllocatorDefault, &ref);
        if (!url) {
            ctx->nullCount++;
        } else {
            if (!cfurl_matches(url, ctx->distinctCanon[d]))
                ctx->mismatchCount++;
            CFRelease(url);
        }
    }
    return NULL;
}

int main(void) {
    char root[PATH_MAX];
    snprintf(root, sizeof(root), "/tmp/eden-fsref-thread-%d", (int)getpid());
    check("tmpdir_created", mkdir(root, 0755) == 0);

    char sharedPaths[NUM_SHARED][PATH_MAX];
    char sharedCanon[NUM_SHARED][PATH_MAX];
    int setupOk = 1;
    for (int s = 0; s < NUM_SHARED; s++) {
        snprintf(sharedPaths[s], sizeof(sharedPaths[s]), "%s/shared_%d", root, s);
        int fd = open(sharedPaths[s], O_CREAT | O_RDWR, 0644);
        if (fd < 0) {
            setupOk = 0;
        } else {
            close(fd);
            if (!realpath(sharedPaths[s], sharedCanon[s]))
                setupOk = 0;
        }
    }

    static ThreadCtx ctxs[NUM_THREADS];
    _Atomic int ready = 0;
    _Atomic int go = 0;

    for (int t = 0; t < NUM_THREADS; t++) {
        memset(&ctxs[t], 0, sizeof(ctxs[t]));
        ctxs[t].tid = t;
        ctxs[t].ready = &ready;
        ctxs[t].go = &go;
        for (int s = 0; s < NUM_SHARED; s++) {
            ctxs[t].sharedPaths[s] = sharedPaths[s];
            ctxs[t].sharedCanon[s] = sharedCanon[s];
        }
        for (int d = 0; d < NUM_DISTINCT_PER_THREAD; d++) {
            snprintf(ctxs[t].distinctPaths[d], sizeof(ctxs[t].distinctPaths[d]), "%s/t%d_d%d", root,
                     t, d);
            int fd = open(ctxs[t].distinctPaths[d], O_CREAT | O_RDWR, 0644);
            if (fd < 0) {
                setupOk = 0;
            } else {
                close(fd);
                if (!realpath(ctxs[t].distinctPaths[d], ctxs[t].distinctCanon[d]))
                    setupOk = 0;
            }
        }
    }
    check("files_created", setupOk);

    pthread_t threads[NUM_THREADS];
    int started = 0;
    for (int t = 0; t < NUM_THREADS; t++) {
        if (pthread_create(&threads[t], NULL, worker, &ctxs[t]) == 0)
            started++;
    }
    check("threads_started", started == NUM_THREADS);

    while (atomic_load(&ready) < started) {
        sched_yield();
    }
    atomic_store(&go, 1);

    for (int t = 0; t < started; t++) {
        pthread_join(threads[t], NULL);
    }

    int totalMakeRefFails = 0;
    int totalNulls = 0;
    int totalMismatches = 0;
    for (int t = 0; t < NUM_THREADS; t++) {
        totalMakeRefFails += ctxs[t].makeRefFails;
        totalNulls += ctxs[t].nullCount;
        totalMismatches += ctxs[t].mismatchCount;
    }

    check("makeref_no_failures", totalMakeRefFails == 0);
    check("cfurl_no_nulls", totalNulls == 0);
    check("cfurl_no_mismatches", totalMismatches == 0);

    for (int s = 0; s < NUM_SHARED; s++)
        unlink(sharedPaths[s]);
    for (int t = 0; t < NUM_THREADS; t++) {
        for (int d = 0; d < NUM_DISTINCT_PER_THREAD; d++)
            unlink(ctxs[t].distinctPaths[d]);
    }
    rmdir(root);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("CORESERVICES-FSREF-THREAD-PROBE-DONE\n");
    return g_fails == 0 ? 0 : 1;
}
