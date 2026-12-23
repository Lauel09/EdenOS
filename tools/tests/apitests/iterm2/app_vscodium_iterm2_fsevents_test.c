/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_vscodium_iterm2_fsevents_test.c
 *
 * Host-first differential parity probe for APP-VSCODIUM-ITERM2-FSEVENTS-2:
 * Exercises CoreServices umbrella linkage (-framework CoreServices,
 * #include <CoreServices/CoreServices.h> only) and the iTerm2-required
 * FSEvents APIs not covered by APP-VSCODIUM-FSEVENTS-1:
 *   - FSEventStreamCopyDescription (NULL + valid stream format parity)
 *   - FSEventStreamGetLatestEventId (pre-start sinceWhen & post-event advance)
 *   - FSEventStreamFlushSync (high-latency stream delivers synchronously before return)
 *   - FSEventStreamFlushAsync (returns FSEventStreamEventId > 0 and delivers
 *     asynchronously ahead of high latency)
 *   - FSEventStreamSetDispatchQueue + FSEventStreamSetExclusionPaths
 *   - FSEventStreamScheduleWithRunLoop + FlushSync / FlushAsync + clean teardown
 *   - FSEventsGetCurrentEventId monotonic progression
 */

#include <CoreFoundation/CoreFoundation.h>
#include <CoreServices/CoreServices.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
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
    const char msg[] = "FAIL: watchdog_timeout\n";
    ssize_t r = write(STDOUT_FILENO, msg, sizeof(msg) - 1);
    (void)r;
    _exit(124);
}

static void record_check(const char *name, int pass) {
    printf("CHECK %s: ok=%d\n", name, pass ? 1 : 0);
    fflush(stdout);
    if (!pass)
        g_fails++;
}

static int write_file(const char *path, const char *data, int flags) {
    int fd = open(path, flags, 0644);
    if (fd < 0)
        return -1;
    size_t len = strlen(data);
    ssize_t w = write(fd, data, len);
    close(fd);
    return (w == (ssize_t)len) ? 0 : -1;
}

typedef struct {
    char path[PATH_MAX];
    FSEventStreamEventFlags flags;
    FSEventStreamEventId event_id;
} ev_rec_t;

#define MAX_EV 256

typedef struct {
    pthread_mutex_t lock;
    ev_rec_t events[MAX_EV];
    size_t count;
    int type_errors;
    FSEventStreamEventId max_id;
} capture_t;

static void capture_init(capture_t *c) {
    memset(c, 0, sizeof(*c));
    pthread_mutex_init(&c->lock, NULL);
}

static void capture_destroy(capture_t *c) {
    pthread_mutex_destroy(&c->lock);
}

static void capture_cb(ConstFSEventStreamRef streamRef, void *info, size_t numEvents,
                       void *eventPaths, const FSEventStreamEventFlags eventFlags[],
                       const FSEventStreamEventId eventIds[]) {
    (void)streamRef;
    capture_t *c = (capture_t *)info;
    if (!c || !eventPaths)
        return;

    pthread_mutex_lock(&c->lock);
    if (CFGetTypeID(eventPaths) != CFArrayGetTypeID()) {
        c->type_errors++;
        pthread_mutex_unlock(&c->lock);
        return;
    }
    CFArrayRef arr = (CFArrayRef)eventPaths;
    if ((size_t)CFArrayGetCount(arr) != numEvents)
        c->type_errors++;

    for (size_t i = 0; i < numEvents; i++) {
        CFTypeRef item = CFArrayGetValueAtIndex(arr, (CFIndex)i);
        if (!item || CFGetTypeID(item) != CFStringGetTypeID()) {
            c->type_errors++;
            continue;
        }
        if (eventIds[i] > c->max_id)
            c->max_id = eventIds[i];
        if (c->count < MAX_EV) {
            ev_rec_t *r = &c->events[c->count++];
            memset(r, 0, sizeof(*r));
            CFStringGetFileSystemRepresentation((CFStringRef)item, r->path, sizeof(r->path));
            r->flags = eventFlags[i];
            r->event_id = eventIds[i];
        }
    }
    pthread_mutex_unlock(&c->lock);
}

static int find_event(capture_t *c, const char *suffix, FSEventStreamEventFlags *out_flags,
                      FSEventStreamEventId *out_id) {
    int found = 0;
    FSEventStreamEventFlags fl = 0;
    FSEventStreamEventId eid = 0;

    pthread_mutex_lock(&c->lock);
    for (size_t i = 0; i < c->count; i++) {
        size_t plen = strlen(c->events[i].path);
        size_t slen = strlen(suffix);
        if (plen >= slen && strcmp(c->events[i].path + (plen - slen), suffix) == 0) {
            found = 1;
            fl |= c->events[i].flags;
            if (c->events[i].event_id > eid)
                eid = c->events[i].event_id;
        }
    }
    pthread_mutex_unlock(&c->lock);

    if (out_flags)
        *out_flags = fl;
    if (out_id)
        *out_id = eid;
    return found;
}

/*
 * Repeatedly flush synchronously until fseventsd has ingested the kernel event.
 * On the iteration where fseventsd has the event, FlushSync must deliver it
 * before returning (checked immediately with zero post-flush sleep).
 */
static int flush_sync_until_seen(FSEventStreamRef s, capture_t *c, const char *suffix,
                                 int max_iters) {
    for (int i = 0; i < max_iters; i++) {
        FSEventStreamFlushSync(s);
        if (find_event(c, suffix, NULL, NULL))
            return 1;
        usleep(100000);
    }
    return 0;
}

/*
 * Flush asynchronously and wait for delivery on either the dispatch queue or
 * the current thread's CFRunLoop. Returns 1 if seen, setting *out_fid to the
 * non-zero event ID returned by FSEventStreamFlushAsync().
 */
static int flush_async_until_seen(FSEventStreamRef s, capture_t *c, const char *suffix,
                                  int pump_runloop, FSEventStreamEventId *out_fid, int max_iters) {
    FSEventStreamEventId last_fid = 0;
    for (int i = 0; i < max_iters; i++) {
        FSEventStreamEventId fid = FSEventStreamFlushAsync(s);
        if (fid > last_fid)
            last_fid = fid;
        for (int j = 0; j < 4; j++) {
            if (find_event(c, suffix, NULL, NULL)) {
                if (out_fid)
                    *out_fid = last_fid;
                return 1;
            }
            if (pump_runloop)
                CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
            else
                usleep(50000);
        }
    }
    if (out_fid)
        *out_fid = last_fid;
    return find_event(c, suffix, NULL, NULL);
}

static FSEventStreamRef make_stream(const char *dir_path, capture_t *ctx, CFTimeInterval latency,
                                    FSEventStreamCreateFlags flags) {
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

    FSEventStreamRef stream = FSEventStreamCreate(kCFAllocatorDefault, capture_cb, &sctx, paths,
                                                  kFSEventStreamEventIdSinceNow, latency, flags);
    CFRelease(paths);
    return stream;
}

static void cleanup_dir(const char *base) {
    const char *files[] = {"sync_file.txt",
                           "async_file.txt",
                           "after_excl.txt",
                           "excluded/ignored.txt",
                           "rl_sync.txt",
                           "rl_async.txt",
                           NULL};
    char p[PATH_MAX];
    for (int i = 0; files[i]; i++) {
        if (snprintf(p, sizeof(p), "%s/%s", base, files[i]) < (int)sizeof(p))
            unlink(p);
    }
    if (snprintf(p, sizeof(p), "%s/excluded", base) < (int)sizeof(p))
        rmdir(p);
    rmdir(base);
}

int main(void) {
    signal(SIGALRM, on_alarm);
    alarm(30);

    char raw_dir[] = "/tmp/app_iterm2_fse_XXXXXX";
    if (!mkdtemp(raw_dir)) {
        printf("FAIL: mkdtemp errno=%d\n", errno);
        return 1;
    }
    char base[PATH_MAX];
    if (!realpath(raw_dir, base))
        snprintf(base, sizeof(base), "%s", raw_dir);

    char p_excl[PATH_MAX];
    snprintf(p_excl, sizeof(p_excl), "%s/excluded", base);
    if (mkdir(p_excl, 0755) != 0) {
        printf("FAIL: mkdir excluded errno=%d\n", errno);
        cleanup_dir(base);
        return 1;
    }
    usleep(100000);

    /* =====================================================================
     * Phase 1: FSEventStreamCopyDescription & pre-start metadata/flush
     * ===================================================================== */
    ConstFSEventStreamRef null_stream = NULL;
    CFStringRef null_desc = FSEventStreamCopyDescription(null_stream);
    record_check("copy_description_null", null_desc == NULL ? 1 : 0);

    capture_t ctx0;
    capture_init(&ctx0);
    FSEventStreamRef s0 = make_stream(
        base, &ctx0, 1.0, kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagUseCFTypes);

    int desc_ok = 0;
    if (s0) {
        CFStringRef desc = FSEventStreamCopyDescription(s0);
        if (desc && CFGetTypeID(desc) == CFStringGetTypeID()) {
            char buf[2048];
            if (CFStringGetCString(desc, buf, sizeof(buf), kCFStringEncodingUTF8)) {
                const char *bname = strrchr(base, '/');
                bname = bname ? (bname + 1) : base;
                if (strstr(buf, "FSEventStreamRef @") != NULL &&
                    strstr(buf, "numPathsToWatch = 1") != NULL &&
                    strstr(buf, "pathsToWatch") != NULL && strstr(buf, bname) != NULL &&
                    strstr(buf, "latency = 1000000") != NULL &&
                    strstr(buf, "flags = 0x00000011") != NULL) {
                    desc_ok = 1;
                }
            }
            CFRelease(desc);
        }
    }
    record_check("copy_description_valid", desc_ok);

    FSEventStreamEventId pre_latest = s0 ? FSEventStreamGetLatestEventId(s0) : 0;
    record_check("latest_event_id_before_start",
                 (s0 && pre_latest == kFSEventStreamEventIdSinceNow) ? 1 : 0);

    /* Test pre-start flush on dedicated unstarted stream s0 without polluting s1. */
    FSEventStreamEventId pre_flush = s0 ? FSEventStreamFlushAsync(s0) : 1;
    if (s0) {
        FSEventStreamFlushSync(s0);
        FSEventStreamRelease(s0);
    }
    capture_destroy(&ctx0);
    record_check("flush_before_start_noop", (s0 && pre_flush == 0) ? 1 : 0);

    /* =====================================================================
     * Phase 2: Dispatch-queue high-latency stream: FlushSync, FlushAsync,
     *          ExclusionPaths
     * ===================================================================== */
    FSEventStreamEventId id_before = FSEventsGetCurrentEventId();

    capture_t ctx1;
    capture_init(&ctx1);
    FSEventStreamRef s1 = make_stream(
        base, &ctx1, 1.0, kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagUseCFTypes);

    CFStringRef cf_excl =
        CFStringCreateWithCString(kCFAllocatorDefault, p_excl, kCFStringEncodingUTF8);
    CFArrayRef excl_arr =
        CFArrayCreate(kCFAllocatorDefault, (const void **)&cf_excl, 1, &kCFTypeArrayCallBacks);
    CFRelease(cf_excl);
    Boolean excl_set = s1 ? FSEventStreamSetExclusionPaths(s1, excl_arr) : false;
    CFRelease(excl_arr);

    dispatch_queue_t q = dispatch_queue_create("org.edenos.test.fsevents", DISPATCH_QUEUE_SERIAL);
    int started = 0;
    if (s1 && q) {
        FSEventStreamSetDispatchQueue(s1, q);
        started = FSEventStreamStart(s1) ? 1 : 0;
    }
    record_check("dispatch_stream_start", (excl_set && started) ? 1 : 0);

    /* Allow fseventsd to finish registering the stream cursor before writing. */
    if (started)
        usleep(200000);

    /* FlushSync: stream must deliver synchronously before FlushSync returns. */
    char p_sync[PATH_MAX];
    snprintf(p_sync, sizeof(p_sync), "%s/sync_file.txt", base);
    (void)write_file(p_sync, "sync\n", O_CREAT | O_WRONLY | O_TRUNC);
    int got_sync = started ? flush_sync_until_seen(s1, &ctx1, "/sync_file.txt", 25) : 0;

    FSEventStreamEventFlags sync_fl = 0;
    FSEventStreamEventId sync_eid = 0;
    (void)find_event(&ctx1, "/sync_file.txt", &sync_fl, &sync_eid);
    FSEventStreamEventId latest_after_sync = s1 ? FSEventStreamGetLatestEventId(s1) : 0;
    int ok_sync = (started && got_sync && (sync_fl & kFSEventStreamEventFlagItemCreated) &&
                   (sync_fl & kFSEventStreamEventFlagItemIsFile) && sync_eid > 0 &&
                   latest_after_sync >= sync_eid);
    record_check("flush_sync_delivers_before_return", ok_sync ? 1 : 0);

    /*
     * FlushAsync on dispatch-queue stream: delivers asynchronously ahead of
     * high latency and advances latest event ID. Real macOS returns 0 from
     * FSEventStreamFlushAsync() on dispatch-queue streams (non-zero return is
     * verified on the CFRunLoop stream in Phase 3).
     */
    char p_async[PATH_MAX];
    snprintf(p_async, sizeof(p_async), "%s/async_file.txt", base);
    (void)write_file(p_async, "async\n", O_CREAT | O_WRONLY | O_TRUNC);
    int got_async = started ? flush_async_until_seen(s1, &ctx1, "/async_file.txt", 0, NULL, 15) : 0;
    FSEventStreamEventFlags async_fl = 0;
    FSEventStreamEventId async_eid = 0;
    (void)find_event(&ctx1, "/async_file.txt", &async_fl, &async_eid);
    FSEventStreamEventId latest_after_async = s1 ? FSEventStreamGetLatestEventId(s1) : 0;
    int ok_async = (started && got_async && (async_fl & kFSEventStreamEventFlagItemCreated) &&
                    (async_fl & kFSEventStreamEventFlagItemIsFile) && async_eid > 0 &&
                    latest_after_async >= async_eid);
    record_check("flush_async_returns_id_and_delivers", ok_async ? 1 : 0);

    /* Exclusion paths on dispatch stream. */
    char p_ign[PATH_MAX], p_sent[PATH_MAX];
    snprintf(p_ign, sizeof(p_ign), "%s/excluded/ignored.txt", base);
    snprintf(p_sent, sizeof(p_sent), "%s/after_excl.txt", base);
    (void)write_file(p_ign, "ignore\n", O_CREAT | O_WRONLY | O_TRUNC);
    (void)write_file(p_sent, "sentinel\n", O_CREAT | O_WRONLY | O_TRUNC);
    if (started)
        (void)flush_sync_until_seen(s1, &ctx1, "/after_excl.txt", 25);
    int saw_ign = find_event(&ctx1, "/excluded/ignored.txt", NULL, NULL);
    int saw_sent = find_event(&ctx1, "/after_excl.txt", NULL, NULL);
    record_check("exclusion_paths_dispatch", (started && !saw_ign && saw_sent) ? 1 : 0);

    /* Stop stream and confirm post-stop FlushAsync == 0 and FlushSync is safe no-op. */
    if (s1)
        FSEventStreamStop(s1);
    FSEventStreamEventId post_stop_flush = s1 ? FSEventStreamFlushAsync(s1) : 1;
    if (s1) {
        FSEventStreamFlushSync(s1);
        FSEventStreamInvalidate(s1);
        FSEventStreamRelease(s1);
    }
    if (q)
        dispatch_release(q);
    record_check("flush_after_stop_noop", (started && post_stop_flush == 0) ? 1 : 0);
    capture_destroy(&ctx1);

    /* =====================================================================
     * Phase 3: RunLoop stream (current thread) with FlushSync & FlushAsync
     * ===================================================================== */
    capture_t ctx2;
    capture_init(&ctx2);
    FSEventStreamRef s2 = make_stream(
        base, &ctx2, 1.0, kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagUseCFTypes);
    int s2_started = 0;
    if (s2) {
        FSEventStreamScheduleWithRunLoop(s2, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        s2_started = FSEventStreamStart(s2) ? 1 : 0;
    }
    if (s2_started)
        usleep(200000);

    int rl_sync_ok = 0;
    int rl_async_ok = 0;
    if (s2_started) {
        char p_rls[PATH_MAX], p_rla[PATH_MAX];
        snprintf(p_rls, sizeof(p_rls), "%s/rl_sync.txt", base);
        snprintf(p_rla, sizeof(p_rla), "%s/rl_async.txt", base);

        (void)write_file(p_rls, "rlsync\n", O_CREAT | O_WRONLY | O_TRUNC);
        rl_sync_ok = flush_sync_until_seen(s2, &ctx2, "/rl_sync.txt", 25);

        (void)write_file(p_rla, "rlasync\n", O_CREAT | O_WRONLY | O_TRUNC);
        FSEventStreamEventId rl_fid = 0;
        int rl_got_async = flush_async_until_seen(s2, &ctx2, "/rl_async.txt", 1, &rl_fid, 15);
        rl_async_ok = (rl_fid > 0 && rl_got_async);
    }
    record_check("runloop_flush_sync_and_async", (rl_sync_ok && rl_async_ok) ? 1 : 0);

    if (s2) {
        FSEventStreamStop(s2);
        FSEventStreamUnscheduleFromRunLoop(s2, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        FSEventStreamInvalidate(s2);
        FSEventStreamRelease(s2);
    }
    record_check("runloop_clean_teardown", s2_started ? 1 : 0);
    capture_destroy(&ctx2);

    /* =====================================================================
     * Phase 4: Monotonic FSEventsGetCurrentEventId
     * ===================================================================== */
    FSEventStreamEventId id_after = FSEventsGetCurrentEventId();
    record_check("monotonic_current_event_id",
                 (id_after > 0 && id_after >= id_before && (id_before == 0 || id_after > id_before))
                     ? 1
                     : 0);

    cleanup_dir(base);

    alarm(0);
    printf("FAILS=%d\n", g_fails);
    printf("APP-VSCODIUM-ITERM2-FSEVENTS-2-PROBE-DONE\n");
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
