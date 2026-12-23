/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_sublime_text_5_fsevents_activation_test.c
 *
 * Host-first differential parity probe for APP-SUBLIME-TEXT-5:
 * Verifies that FSEventStreamStart() on a CFRunLoop-scheduled stream (matching
 * Sublime Text's add_watched_dir() startup sequence) returns promptly without
 * deadlocking on lazy fseventsd activation, supports multiple concurrent
 * watched directories, delivers live file creation events on both streams,
 * reports a non-zero current event ID after writes, and tears down cleanly.
 */

#include <CoreServices/CoreServices.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_fails = 0;

static void on_alarm(int sig) {
    (void)sig;
    const char msg[] = "FAIL: watchdog_timeout (deadlocked in FSEvents IPC)\n";
    ssize_t r = write(STDOUT_FILENO, msg, sizeof(msg) - 1);
    (void)r;
    _exit(124);
}

typedef struct {
    const char *needle;
    int event_count;
    int matched_needle;
} stream_ctx_t;

static void fse_callback(ConstFSEventStreamRef streamRef, void *clientCallBackInfo,
                         size_t numEvents, void *eventPaths,
                         const FSEventStreamEventFlags eventFlags[],
                         const FSEventStreamEventId eventIds[]) {
    (void)streamRef;
    (void)eventFlags;
    (void)eventIds;

    stream_ctx_t *ctx = (stream_ctx_t *)clientCallBackInfo;
    if (!ctx || !eventPaths)
        return;

    char **paths = (char **)eventPaths;
    for (size_t i = 0; i < numEvents; i++) {
        ctx->event_count++;
        if (paths[i] && ctx->needle && strstr(paths[i], ctx->needle) != NULL)
            ctx->matched_needle = 1;
    }
}

static FSEventStreamRef create_watch_stream(const char *dir_path, stream_ctx_t *ctx) {
    CFStringRef cf_dir =
        CFStringCreateWithCString(kCFAllocatorDefault, dir_path, kCFStringEncodingUTF8);
    if (!cf_dir)
        return NULL;

    CFArrayRef paths =
        CFArrayCreate(kCFAllocatorDefault, (const void **)&cf_dir, 1, &kCFTypeArrayCallBacks);
    CFRelease(cf_dir);
    if (!paths)
        return NULL;

    FSEventStreamContext sctx;
    memset(&sctx, 0, sizeof(sctx));
    sctx.info = ctx;

    FSEventStreamRef stream = FSEventStreamCreate(
        kCFAllocatorDefault, fse_callback, &sctx, paths, kFSEventStreamEventIdSinceNow, 0.05,
        kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer);
    CFRelease(paths);
    return stream;
}

static int write_test_file(const char *dir_path, const char *name, const char *content) {
    char full[1024];
    if (snprintf(full, sizeof(full), "%s/%s", dir_path, name) >= (int)sizeof(full))
        return -1;
    int fd = open(full, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    size_t len = strlen(content);
    ssize_t w = write(fd, content, len);
    close(fd);
    return (w == (ssize_t)len) ? 0 : -1;
}

static void pump_until_matched(FSEventStreamRef stream, stream_ctx_t *ctx) {
    for (int i = 0; i < 20 && !ctx->matched_needle; i++) {
        FSEventStreamFlushSync(stream);
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.1, false);
    }
}

static void cleanup_dir(const char *dir_path, const char *file_name) {
    char full[1024];
    if (snprintf(full, sizeof(full), "%s/%s", dir_path, file_name) < (int)sizeof(full))
        unlink(full);
    rmdir(dir_path);
}

int main(void) {
    signal(SIGALRM, on_alarm);
    alarm(15);

    char dir1[] = "/tmp/app_st5_d1_XXXXXX";
    char dir2[] = "/tmp/app_st5_d2_XXXXXX";
    if (!mkdtemp(dir1) || !mkdtemp(dir2)) {
        printf("FAIL: mkdtemp errno=%d\n", errno);
        return 1;
    }

    stream_ctx_t ctx1 = {"hello_st5.txt", 0, 0};
    stream_ctx_t ctx2 = {"world_st5.txt", 0, 0};

    FSEventStreamRef s1 = create_watch_stream(dir1, &ctx1);
    int s1_started = 0;
    if (s1) {
        FSEventStreamScheduleWithRunLoop(s1, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        s1_started = FSEventStreamStart(s1) ? 1 : 0;
    }
    printf("CHECK cold_stream_start: started=%d\n", s1_started);
    fflush(stdout);
    if (!s1_started)
        g_fails++;

    /* Querying current event ID should not block or fail. */
    (void)FSEventsGetCurrentEventId();
    printf("CHECK current_event_id_nonblocking: ok=1\n");
    fflush(stdout);

    /* Second concurrent stream (Sublime Text watches multiple roots). */
    FSEventStreamRef s2 = create_watch_stream(dir2, &ctx2);
    int s2_started = 0;
    if (s2) {
        FSEventStreamScheduleWithRunLoop(s2, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        s2_started = FSEventStreamStart(s2) ? 1 : 0;
    }
    printf("CHECK second_stream_start: started=%d\n", s2_started);
    fflush(stdout);
    if (!s2_started)
        g_fails++;

    /* Create files in both watched directories and verify live delivery. */
    int w1 = write_test_file(dir1, "hello_st5.txt", "sublime_5_dir1\n");
    if (s1_started && w1 == 0)
        pump_until_matched(s1, &ctx1);
    int d1_ok = (w1 == 0 && ctx1.event_count > 0 && ctx1.matched_needle) ? 1 : 0;
    printf("CHECK dir1_file_delivery: ok=%d matched=%d\n", d1_ok, ctx1.matched_needle);
    fflush(stdout);
    if (!d1_ok)
        g_fails++;

    int w2 = write_test_file(dir2, "world_st5.txt", "sublime_5_dir2\n");
    if (s2_started && w2 == 0)
        pump_until_matched(s2, &ctx2);
    int d2_ok = (w2 == 0 && ctx2.event_count > 0 && ctx2.matched_needle) ? 1 : 0;
    printf("CHECK dir2_file_delivery: ok=%d matched=%d\n", d2_ok, ctx2.matched_needle);
    fflush(stdout);
    if (!d2_ok)
        g_fails++;

    FSEventStreamEventId cur_id = FSEventsGetCurrentEventId();
    int cur_nonzero = (cur_id > 0) ? 1 : 0;
    printf("CHECK current_event_id_after_writes: nonzero=%d\n", cur_nonzero);
    fflush(stdout);
    if (!cur_nonzero)
        g_fails++;

    if (s1) {
        FSEventStreamStop(s1);
        FSEventStreamInvalidate(s1);
        FSEventStreamRelease(s1);
    }
    if (s2) {
        FSEventStreamStop(s2);
        FSEventStreamInvalidate(s2);
        FSEventStreamRelease(s2);
    }
    printf("CHECK stream_teardown: clean=1\n");
    fflush(stdout);

    cleanup_dir(dir1, "hello_st5.txt");
    cleanup_dir(dir2, "world_st5.txt");

    alarm(0);
    printf("FAILS=%d\n", g_fails);
    printf("APP-SUBLIME-TEXT-5-PROBE-DONE\n");
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
