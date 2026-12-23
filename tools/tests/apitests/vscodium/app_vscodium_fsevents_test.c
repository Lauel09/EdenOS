/* SPDX-License-Identifier: MPL-2.0 */
/*
 * app_vscodium_fsevents_test.c
 *
 * Host-first differential parity probe for APP-VSCODIUM-FSEVENTS-1:
 * Exercises the CoreServices/FSEvents surface used by @parcel/watcher in
 * VSCodium 1.143.17232 (and shared with Sublime Text, Firefox, and CotEditor):
 *   - FSEventStreamCreate (FileEvents | NoDefer | UseCFTypes, UseExtendedData,
 *     IgnoreSelf)
 *   - FSEventStreamSetExclusionPaths return value and path suppression
 *   - FSEventStreamScheduleWithRunLoop + dedicated thread CFRunLoopRun /
 *     CFRunLoopStop + UnscheduleFromRunLoop / Stop / Invalidate / Release
 *   - File create, modify, rename, delete, subdirectory, and symlink flags
 *   - UseCFTypes CFArrayRef<CFStringRef> and UseExtendedData
 *     CFArrayRef<CFDictionaryRef> ("path" + "fileID" == st_ino)
 *   - Monotonic FSEventsGetCurrentEventId() and callback eventIds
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
#include <sys/wait.h>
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
    uint64_t file_id;
    int had_cfstring;
    int had_cfdict;
    int had_file_id;
} captured_ev_t;

#define MAX_CAPTURED 256

typedef struct {
    pthread_mutex_t lock;
    captured_ev_t events[MAX_CAPTURED];
    size_t count;
    int ext_mode;
    int type_errors;
    int id_non_monotonic;
    FSEventStreamEventId last_id;
    pthread_t callback_tid;
    int callback_on_expected_thread;
    pthread_t expected_tid;
    int check_thread;
} capture_ctx_t;

static void capture_init(capture_ctx_t *ctx, int ext_mode) {
    memset(ctx, 0, sizeof(*ctx));
    pthread_mutex_init(&ctx->lock, NULL);
    ctx->ext_mode = ext_mode;
}

static void capture_destroy(capture_ctx_t *ctx) {
    pthread_mutex_destroy(&ctx->lock);
}

static void capture_callback(ConstFSEventStreamRef streamRef, void *clientCallBackInfo,
                             size_t numEvents, void *eventPaths,
                             const FSEventStreamEventFlags eventFlags[],
                             const FSEventStreamEventId eventIds[]) {
    (void)streamRef;
    capture_ctx_t *ctx = (capture_ctx_t *)clientCallBackInfo;
    if (!ctx || !eventPaths)
        return;

    pthread_mutex_lock(&ctx->lock);
    if (ctx->check_thread) {
        ctx->callback_tid = pthread_self();
        if (pthread_equal(ctx->callback_tid, ctx->expected_tid))
            ctx->callback_on_expected_thread = 1;
    }

    if (CFGetTypeID(eventPaths) != CFArrayGetTypeID()) {
        ctx->type_errors++;
        pthread_mutex_unlock(&ctx->lock);
        return;
    }
    CFArrayRef arr = (CFArrayRef)eventPaths;
    if ((size_t)CFArrayGetCount(arr) != numEvents) {
        ctx->type_errors++;
    }

    for (size_t i = 0; i < numEvents; i++) {
        CFTypeRef item = CFArrayGetValueAtIndex(arr, (CFIndex)i);
        CFStringRef path_str = NULL;
        uint64_t fid = 0;
        int had_str = 0;
        int had_dict = 0;
        int had_fid = 0;

        if (ctx->ext_mode) {
            if (item && CFGetTypeID(item) == CFDictionaryGetTypeID()) {
                had_dict = 1;
                CFDictionaryRef d = (CFDictionaryRef)item;
                CFTypeRef pv = CFDictionaryGetValue(d, kFSEventStreamEventExtendedDataPathKey);
                if (pv && CFGetTypeID(pv) == CFStringGetTypeID()) {
                    path_str = (CFStringRef)pv;
                    had_str = 1;
                } else {
                    ctx->type_errors++;
                }
                CFTypeRef fv = CFDictionaryGetValue(d, kFSEventStreamEventExtendedFileIDKey);
                if (fv && CFGetTypeID(fv) == CFNumberGetTypeID()) {
                    int64_t val = 0;
                    if (CFNumberGetValue((CFNumberRef)fv, kCFNumberSInt64Type, &val) && val > 0) {
                        fid = (uint64_t)val;
                        had_fid = 1;
                    }
                }
            } else {
                ctx->type_errors++;
            }
        } else {
            if (item && CFGetTypeID(item) == CFStringGetTypeID()) {
                path_str = (CFStringRef)item;
                had_str = 1;
            } else {
                ctx->type_errors++;
            }
        }

        if (eventIds[i] != 0) {
            if (ctx->last_id != 0 && eventIds[i] < ctx->last_id)
                ctx->id_non_monotonic = 1;
            if (eventIds[i] > ctx->last_id)
                ctx->last_id = eventIds[i];
        }

        if (ctx->count < MAX_CAPTURED) {
            captured_ev_t *ev = &ctx->events[ctx->count++];
            memset(ev, 0, sizeof(*ev));
            if (path_str) {
                CFStringGetFileSystemRepresentation(path_str, ev->path, sizeof(ev->path));
            }
            ev->flags = eventFlags[i];
            ev->event_id = eventIds[i];
            ev->file_id = fid;
            ev->had_cfstring = had_str;
            ev->had_cfdict = had_dict;
            ev->had_file_id = had_fid;
        }
    }
    pthread_mutex_unlock(&ctx->lock);
}

static int find_event_flags(capture_ctx_t *ctx, const char *suffix,
                            FSEventStreamEventFlags *out_or_flags, uint64_t *out_file_id,
                            int *out_had_fid) {
    FSEventStreamEventFlags combined = 0;
    uint64_t fid = 0;
    int had_fid = 0;
    int found = 0;

    pthread_mutex_lock(&ctx->lock);
    for (size_t i = 0; i < ctx->count; i++) {
        size_t plen = strlen(ctx->events[i].path);
        size_t slen = strlen(suffix);
        if (plen >= slen && strcmp(ctx->events[i].path + (plen - slen), suffix) == 0) {
            found = 1;
            combined |= ctx->events[i].flags;
            if (ctx->events[i].had_file_id) {
                fid = ctx->events[i].file_id;
                had_fid = 1;
            }
        }
    }
    pthread_mutex_unlock(&ctx->lock);

    if (out_or_flags)
        *out_or_flags = combined;
    if (out_file_id)
        *out_file_id = fid;
    if (out_had_fid)
        *out_had_fid = had_fid;
    return found;
}

static int wait_for_suffix(FSEventStreamRef stream, capture_ctx_t *ctx, const char *suffix,
                           int flush_on_main, int max_iters) {
    for (int i = 0; i < max_iters; i++) {
        if (find_event_flags(ctx, suffix, NULL, NULL, NULL))
            return 1;
        if (flush_on_main && stream) {
            FSEventStreamFlushSync(stream);
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        } else {
            usleep(50000);
        }
    }
    return find_event_flags(ctx, suffix, NULL, NULL, NULL);
}

static FSEventStreamRef make_stream(const char *dir_path, capture_ctx_t *ctx,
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

    FSEventStreamRef stream =
        FSEventStreamCreate(kCFAllocatorDefault, capture_callback, &sctx, paths,
                            kFSEventStreamEventIdSinceNow, 0.05, flags);
    CFRelease(paths);
    return stream;
}

/* =========================================================================
 * Background CFRunLoop thread matching @parcel/watcher's FSEventsBackend
 * ========================================================================= */
typedef struct {
    FSEventStreamRef stream;
    capture_ctx_t *ctx;
    pthread_mutex_t mu;
    pthread_cond_t cv;
    CFRunLoopRef rl;
    int started;
    int start_ok;
    int exited;
} rl_thread_state_t;

static void *runloop_watcher_thread(void *arg) {
    rl_thread_state_t *st = (rl_thread_state_t *)arg;
    CFRunLoopRef rl = CFRunLoopGetCurrent();

    pthread_mutex_lock(&st->ctx->lock);
    st->ctx->expected_tid = pthread_self();
    st->ctx->check_thread = 1;
    pthread_mutex_unlock(&st->ctx->lock);

    FSEventStreamScheduleWithRunLoop(st->stream, rl, kCFRunLoopDefaultMode);
    Boolean ok = FSEventStreamStart(st->stream);

    pthread_mutex_lock(&st->mu);
    st->rl = (CFRunLoopRef)CFRetain(rl);
    st->start_ok = ok ? 1 : 0;
    st->started = 1;
    pthread_cond_signal(&st->cv);
    pthread_mutex_unlock(&st->mu);

    if (ok) {
        CFRunLoopRun();
    }

    FSEventStreamStop(st->stream);
    FSEventStreamUnscheduleFromRunLoop(st->stream, rl, kCFRunLoopDefaultMode);
    FSEventStreamInvalidate(st->stream);

    pthread_mutex_lock(&st->mu);
    st->exited = 1;
    pthread_mutex_unlock(&st->mu);
    return NULL;
}

static void rm_rf_simple(const char *base) {
    char cmd[PATH_MAX + 32];
    if (snprintf(cmd, sizeof(cmd), "%s/created.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/existing.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/src_ren.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/dst_ren.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/to_delete.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/link.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/sub/nested.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/sub", base) < (int)sizeof(cmd))
        rmdir(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/excluded/ignored.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/excluded", base) < (int)sizeof(cmd))
        rmdir(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/after_excl.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/ext_file.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/self_write.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    if (snprintf(cmd, sizeof(cmd), "%s/child_write.txt", base) < (int)sizeof(cmd))
        unlink(cmd);
    rmdir(base);
}

int main(void) {
    signal(SIGALRM, on_alarm);
    alarm(30);

    char raw_dir[] = "/tmp/app_vscodium_fse_XXXXXX";
    if (!mkdtemp(raw_dir)) {
        printf("FAIL: mkdtemp errno=%d\n", errno);
        return 1;
    }
    char base[PATH_MAX];
    if (!realpath(raw_dir, base)) {
        snprintf(base, sizeof(base), "%s", raw_dir);
    }

    /* Pre-populate fixtures that must exist before stream starts. */
    char p_existing[PATH_MAX], p_src_ren[PATH_MAX], p_dst_ren[PATH_MAX];
    char p_to_del[PATH_MAX], p_excl_dir[PATH_MAX];
    snprintf(p_existing, sizeof(p_existing), "%s/existing.txt", base);
    snprintf(p_src_ren, sizeof(p_src_ren), "%s/src_ren.txt", base);
    snprintf(p_dst_ren, sizeof(p_dst_ren), "%s/dst_ren.txt", base);
    snprintf(p_to_del, sizeof(p_to_del), "%s/to_delete.txt", base);
    snprintf(p_excl_dir, sizeof(p_excl_dir), "%s/excluded", base);

    if (write_file(p_existing, "initial\n", O_CREAT | O_WRONLY | O_TRUNC) != 0 ||
        write_file(p_src_ren, "rename_me\n", O_CREAT | O_WRONLY | O_TRUNC) != 0 ||
        write_file(p_to_del, "delete_me\n", O_CREAT | O_WRONLY | O_TRUNC) != 0 ||
        mkdir(p_excl_dir, 0755) != 0) {
        printf("FAIL: fixture setup errno=%d\n", errno);
        rm_rf_simple(base);
        return 1;
    }
    usleep(100000);

    /* =====================================================================
     * Phase 1: @parcel/watcher core stream on background CFRunLoop thread
     *   Flags: FileEvents | NoDefer | UseCFTypes + ExclusionPaths
     * ===================================================================== */
    FSEventStreamEventId id_before = FSEventsGetCurrentEventId();

    capture_ctx_t ctx1;
    capture_init(&ctx1, 0);
    FSEventStreamRef s1 =
        make_stream(base, &ctx1,
                    kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer |
                        kFSEventStreamCreateFlagUseCFTypes);

    /* Test FSEventStreamSetExclusionPaths return value & exclusion setup. */
    CFStringRef cf_excl =
        CFStringCreateWithCString(kCFAllocatorDefault, p_excl_dir, kCFStringEncodingUTF8);
    CFArrayRef excl_arr =
        CFArrayCreate(kCFAllocatorDefault, (const void **)&cf_excl, 1, &kCFTypeArrayCallBacks);
    CFRelease(cf_excl);
    Boolean excl_ok = s1 ? FSEventStreamSetExclusionPaths(s1, excl_arr) : false;
    CFRelease(excl_arr);
    record_check("exclusion_paths_api", excl_ok ? 1 : 0);

    rl_thread_state_t rl_st;
    memset(&rl_st, 0, sizeof(rl_st));
    rl_st.stream = s1;
    rl_st.ctx = &ctx1;
    pthread_mutex_init(&rl_st.mu, NULL);
    pthread_cond_init(&rl_st.cv, NULL);

    pthread_t tid;
    int t_ok = (s1 && pthread_create(&tid, NULL, runloop_watcher_thread, &rl_st) == 0);
    if (t_ok) {
        pthread_mutex_lock(&rl_st.mu);
        while (!rl_st.started)
            pthread_cond_wait(&rl_st.cv, &rl_st.mu);
        pthread_mutex_unlock(&rl_st.mu);
    }
    record_check("runloop_stream_start", (t_ok && rl_st.start_ok) ? 1 : 0);

    /* Crucial @parcel/watcher parity: CFRunLoopRun() must STAY running (not exit immediately). */
    usleep(150000);
    pthread_mutex_lock(&rl_st.mu);
    int still_running = (rl_st.start_ok && !rl_st.exited) ? 1 : 0;
    pthread_mutex_unlock(&rl_st.mu);
    record_check("runloop_stays_alive", still_running);

    /* Trigger all core filesystem operations while background RunLoop is running. */
    char p_created[PATH_MAX], p_sub[PATH_MAX], p_nested[PATH_MAX];
    char p_link[PATH_MAX], p_excl_file[PATH_MAX], p_after_excl[PATH_MAX];
    snprintf(p_created, sizeof(p_created), "%s/created.txt", base);
    snprintf(p_sub, sizeof(p_sub), "%s/sub", base);
    snprintf(p_nested, sizeof(p_nested), "%s/sub/nested.txt", base);
    snprintf(p_link, sizeof(p_link), "%s/link.txt", base);
    snprintf(p_excl_file, sizeof(p_excl_file), "%s/excluded/ignored.txt", base);
    snprintf(p_after_excl, sizeof(p_after_excl), "%s/after_excl.txt", base);

    (void)write_file(p_created, "hello\n", O_CREAT | O_WRONLY | O_TRUNC);
    (void)write_file(p_existing, "appended\n", O_WRONLY | O_APPEND);
    (void)rename(p_src_ren, p_dst_ren);
    (void)unlink(p_to_del);
    (void)mkdir(p_sub, 0755);
    (void)write_file(p_nested, "nested\n", O_CREAT | O_WRONLY | O_TRUNC);
    (void)symlink(p_existing, p_link);
    (void)write_file(p_excl_file, "should_be_ignored\n", O_CREAT | O_WRONLY | O_TRUNC);
    (void)write_file(p_after_excl, "sentinel\n", O_CREAT | O_WRONLY | O_TRUNC);

    if (still_running) {
        wait_for_suffix(NULL, &ctx1, "/after_excl.txt", 0, 60);
        usleep(100000);
    }

    FSEventStreamEventFlags fl = 0;
    int ok_create = find_event_flags(&ctx1, "/created.txt", &fl, NULL, NULL) &&
                    (fl & kFSEventStreamEventFlagItemCreated) &&
                    (fl & kFSEventStreamEventFlagItemIsFile);
    record_check("event_file_create", ok_create ? 1 : 0);

    fl = 0;
    int ok_modify = find_event_flags(&ctx1, "/existing.txt", &fl, NULL, NULL) &&
                    (fl & kFSEventStreamEventFlagItemModified) &&
                    (fl & kFSEventStreamEventFlagItemIsFile);
    record_check("event_file_modify", ok_modify ? 1 : 0);

    fl = 0;
    FSEventStreamEventFlags fl_src = 0;
    int seen_dst = find_event_flags(&ctx1, "/dst_ren.txt", &fl, NULL, NULL);
    int seen_src = find_event_flags(&ctx1, "/src_ren.txt", &fl_src, NULL, NULL);
    int ok_rename = (seen_dst && (fl & kFSEventStreamEventFlagItemRenamed)) ||
                    (seen_src && (fl_src & kFSEventStreamEventFlagItemRenamed));
    record_check("event_file_rename", ok_rename ? 1 : 0);

    fl = 0;
    int ok_delete = find_event_flags(&ctx1, "/to_delete.txt", &fl, NULL, NULL) &&
                    (fl & kFSEventStreamEventFlagItemRemoved);
    record_check("event_file_delete", ok_delete ? 1 : 0);

    fl = 0;
    FSEventStreamEventFlags fl_nest = 0;
    int ok_subdir = find_event_flags(&ctx1, "/sub", &fl, NULL, NULL) &&
                    (fl & kFSEventStreamEventFlagItemIsDir) &&
                    (fl & kFSEventStreamEventFlagItemCreated) &&
                    find_event_flags(&ctx1, "/sub/nested.txt", &fl_nest, NULL, NULL) &&
                    (fl_nest & kFSEventStreamEventFlagItemIsFile) &&
                    (fl_nest & kFSEventStreamEventFlagItemCreated);
    record_check("event_subdir_and_nested", ok_subdir ? 1 : 0);

    fl = 0;
    int ok_symlink = find_event_flags(&ctx1, "/link.txt", &fl, NULL, NULL) &&
                     (fl & kFSEventStreamEventFlagItemIsSymlink) &&
                     (fl & kFSEventStreamEventFlagItemCreated);
    record_check("event_symlink_create", ok_symlink ? 1 : 0);

    int saw_excluded = find_event_flags(&ctx1, "/excluded/ignored.txt", NULL, NULL, NULL);
    int saw_sentinel = find_event_flags(&ctx1, "/after_excl.txt", NULL, NULL, NULL);
    record_check("exclusion_paths_suppressed", (!saw_excluded && saw_sentinel) ? 1 : 0);

    pthread_mutex_lock(&ctx1.lock);
    int ok_cftypes = (ctx1.count > 0 && ctx1.type_errors == 0 && !ctx1.id_non_monotonic &&
                      ctx1.callback_on_expected_thread)
                         ? 1
                         : 0;
    pthread_mutex_unlock(&ctx1.lock);
    record_check("use_cftypes_and_runloop_thread", ok_cftypes);

    /* Stop background CFRunLoop cleanly and join thread. */
    if (t_ok) {
        if (rl_st.rl)
            CFRunLoopStop(rl_st.rl);
        pthread_join(tid, NULL);
        if (rl_st.rl)
            CFRelease(rl_st.rl);
    }
    if (s1)
        FSEventStreamRelease(s1);
    pthread_mutex_destroy(&rl_st.mu);
    pthread_cond_destroy(&rl_st.cv);
    record_check("runloop_clean_teardown", (t_ok && rl_st.exited) ? 1 : 0);
    capture_destroy(&ctx1);

    /* =====================================================================
     * Phase 2: UseExtendedData (CFDictionaryRef with "path" + "fileID")
     * ===================================================================== */
    capture_ctx_t ctx2;
    capture_init(&ctx2, 1);
    FSEventStreamRef s2 = make_stream(
        base, &ctx2,
        kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer |
            kFSEventStreamCreateFlagUseCFTypes | kFSEventStreamCreateFlagUseExtendedData);
    int s2_ok = 0;
    if (s2) {
        FSEventStreamScheduleWithRunLoop(s2, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        s2_ok = FSEventStreamStart(s2) ? 1 : 0;
    }

    char p_ext[PATH_MAX];
    snprintf(p_ext, sizeof(p_ext), "%s/ext_file.txt", base);
    (void)write_file(p_ext, "extended\n", O_CREAT | O_WRONLY | O_TRUNC);
    struct stat st_ext;
    uint64_t expected_ino = (lstat(p_ext, &st_ext) == 0) ? (uint64_t)st_ext.st_ino : 0;

    if (s2_ok)
        wait_for_suffix(s2, &ctx2, "/ext_file.txt", 1, 30);

    uint64_t got_fid = 0;
    int had_fid = 0;
    int found_ext = find_event_flags(&ctx2, "/ext_file.txt", NULL, &got_fid, &had_fid);
    pthread_mutex_lock(&ctx2.lock);
    int ext_type_err = ctx2.type_errors;
    pthread_mutex_unlock(&ctx2.lock);
    int ok_ext = (s2_ok && found_ext && ext_type_err == 0 && had_fid && expected_ino != 0 &&
                  got_fid == expected_ino);
    record_check("use_extended_data_fileid", ok_ext ? 1 : 0);

    if (s2) {
        FSEventStreamStop(s2);
        FSEventStreamUnscheduleFromRunLoop(s2, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        FSEventStreamInvalidate(s2);
        FSEventStreamRelease(s2);
    }
    capture_destroy(&ctx2);

    /* =====================================================================
     * Phase 3: IgnoreSelf (suppress own PID, deliver child PID)
     * ===================================================================== */
    capture_ctx_t ctx3;
    capture_init(&ctx3, 0);
    FSEventStreamRef s3 =
        make_stream(base, &ctx3,
                    kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer |
                        kFSEventStreamCreateFlagUseCFTypes | kFSEventStreamCreateFlagIgnoreSelf);
    int s3_ok = 0;
    if (s3) {
        FSEventStreamScheduleWithRunLoop(s3, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        s3_ok = FSEventStreamStart(s3) ? 1 : 0;
    }

    char p_self[PATH_MAX], p_child[PATH_MAX];
    snprintf(p_self, sizeof(p_self), "%s/self_write.txt", base);
    snprintf(p_child, sizeof(p_child), "%s/child_write.txt", base);

    (void)write_file(p_self, "from_self\n", O_CREAT | O_WRONLY | O_TRUNC);
    pid_t pid = fork();
    if (pid == 0) {
        (void)write_file(p_child, "from_child\n", O_CREAT | O_WRONLY | O_TRUNC);
        _exit(0);
    } else if (pid > 0) {
        int status = 0;
        (void)waitpid(pid, &status, 0);
    }

    if (s3_ok)
        wait_for_suffix(s3, &ctx3, "/child_write.txt", 1, 30);

    int saw_self = find_event_flags(&ctx3, "/self_write.txt", NULL, NULL, NULL);
    int saw_child = find_event_flags(&ctx3, "/child_write.txt", NULL, NULL, NULL);
    record_check("ignore_self_flag", (s3_ok && !saw_self && saw_child) ? 1 : 0);

    if (s3) {
        FSEventStreamStop(s3);
        FSEventStreamUnscheduleFromRunLoop(s3, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode);
        FSEventStreamInvalidate(s3);
        FSEventStreamRelease(s3);
    }
    capture_destroy(&ctx3);

    /* =====================================================================
     * Phase 4: Monotonic FSEventsGetCurrentEventId
     * ===================================================================== */
    FSEventStreamEventId id_after = FSEventsGetCurrentEventId();
    int ok_id = (id_after > 0 && id_after >= id_before && (id_before == 0 || id_after > id_before));
    record_check("monotonic_current_event_id", ok_id ? 1 : 0);

    rm_rf_simple(base);

    alarm(0);
    printf("FAILS=%d\n", g_fails);
    printf("APP-VSCODIUM-FSEVENTS-1-PROBE-DONE\n");
    fflush(stdout);
    return (g_fails == 0) ? 0 : 1;
}
