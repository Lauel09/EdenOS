/* SPDX-License-Identifier: MPL-2.0 */
/*
 * HB-P8-FS-3-fsevents-probe.c - On-guest verification probe for P8-FS-3:
 *   1. fseventsd daemon & IPC availability (/var/run/fseventsd.sock)
 *   2. 2,000-file tree watch with < 10 client FDs and 0 FD leaks
 *   3. Live create/modify/rename/delete delivery (< 100 ms) + extended fileID
 *   4. Historical sinceWhen replay from SQLite WAL journal before HistoryDone
 *   5. Clean unmount(mnt, 0) while FSEventStream is actively watching (0 EBUSY)
 */

#include <CoreFoundation/CoreFoundation.h>
#include <FSEvents.h>
#include <dispatch/dispatch.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static double
now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int
count_open_fds(void)
{
    int count = 0;
    for (int fd = 0; fd < 4096; fd++) {
        if (fcntl(fd, F_GETFD) != -1 || errno != EBADF)
            count++;
    }
    return count;
}

static int
write_small_file(const char *path, const char *data)
{
    int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0644);
    if (fd < 0)
        return -1;
    size_t len = strlen(data);
    ssize_t n = write(fd, data, len);
    close(fd);
    return (n == (ssize_t)len) ? 0 : -1;
}

static void
rm_rf_tree(const char *path)
{
    DIR *d = opendir(path);
    if (!d) {
        unlink(path);
        return;
    }
    struct dirent *de;
    char child[PATH_MAX];
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        snprintf(child, sizeof(child), "%s/%s", path, de->d_name);
        struct stat st;
        if (lstat(child, &st) == 0 && S_ISDIR(st.st_mode))
            rm_rf_tree(child);
        else
            unlink(child);
    }
    closedir(d);
    rmdir(path);
}

/* =========================================================================
 * Test 1: 2,000-file tree watch with < 10 client FDs
 * ========================================================================= */
static void
noop_cb(ConstFSEventStreamRef streamRef, void *info, size_t numEvents,
        void *eventPaths, const FSEventStreamEventFlags eventFlags[],
        const FSEventStreamEventId eventIds[])
{
    (void)streamRef;
    (void)info;
    (void)numEvents;
    (void)eventPaths;
    (void)eventFlags;
    (void)eventIds;
}

static int
test_2000_files_fd_count(void)
{
    const char *root = "/tmp/p8fs3-tree";
    rm_rf_tree(root);
    if (mkdir(root, 0755) != 0) {
        fprintf(stderr, "P8FS3-FD-FAIL mkdir %s: %s\n", root, strerror(errno));
        return 1;
    }

    char dirp[PATH_MAX], filep[PATH_MAX];
    for (int d = 0; d < 20; d++) {
        snprintf(dirp, sizeof(dirp), "%s/d%02d", root, d);
        if (mkdir(dirp, 0755) != 0) {
            fprintf(stderr, "P8FS3-FD-FAIL mkdir %s: %s\n", dirp, strerror(errno));
            return 1;
        }
        for (int f = 0; f < 100; f++) {
            snprintf(filep, sizeof(filep), "%s/f%03d.txt", dirp, f);
            int fd = open(filep, O_CREAT | O_WRONLY | O_TRUNC, 0644);
            if (fd < 0) {
                fprintf(stderr, "P8FS3-FD-FAIL create %s: %s\n", filep, strerror(errno));
                return 1;
            }
            close(fd);
        }
    }

    int fds_before = count_open_fds();

    CFStringRef cf_root = CFStringCreateWithCString(NULL, root, kCFStringEncodingUTF8);
    CFArrayRef paths = CFArrayCreate(NULL, (const void **)&cf_root, 1, &kCFTypeArrayCallBacks);
    FSEventStreamRef s = FSEventStreamCreate(
        NULL, noop_cb, NULL, paths, kFSEventStreamEventIdSinceNow, 0.02,
        kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagUseCFTypes);
    CFRelease(paths);
    CFRelease(cf_root);

    if (!s) {
        fprintf(stderr, "P8FS3-FD-FAIL FSEventStreamCreate returned NULL\n");
        return 1;
    }

    dispatch_queue_t q = dispatch_queue_create("p8fs3.fd.q", DISPATCH_QUEUE_SERIAL);
    FSEventStreamSetDispatchQueue(s, q);
    if (!FSEventStreamStart(s)) {
        fprintf(stderr, "P8FS3-FD-FAIL FSEventStreamStart failed\n");
        FSEventStreamInvalidate(s);
        FSEventStreamRelease(s);
        dispatch_release(q);
        return 1;
    }

    usleep(50000);
    int fds_during = count_open_fds();

    FSEventStreamStop(s);
    FSEventStreamInvalidate(s);
    FSEventStreamRelease(s);
    dispatch_release(q);

    usleep(20000);
    int fds_after = count_open_fds();
    rm_rf_tree(root);

    int delta = fds_during - fds_before;
    int leak = fds_after - fds_before;
    if (fds_during >= 10 || leak != 0) {
        printf("P8FS3-FD-FAIL files=2000 fds_before=%d fds_during=%d fds_after=%d delta=%d leak=%d\n",
               fds_before, fds_during, fds_after, delta, leak);
        return 1;
    }
    printf("P8FS3-FD-PASS files=2000 fds_before=%d fds_during=%d fds_after=%d delta=%d leak=%d\n",
           fds_before, fds_during, fds_after, delta, leak);
    return 0;
}

/* =========================================================================
 * Test 2: Live delivery latency (< 100 ms) + create/modify/rename/delete
 * ========================================================================= */
typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    bool got_create;
    bool got_modify;
    bool got_rename_src;
    bool got_rename_dst;
    bool got_delete;
    bool got_file_id;
    uint64_t expected_ino;
    double t_create_rx;
    double t_modify_rx;
    double t_rename_rx;
    double t_delete_rx;
    FSEventStreamEventId last_id;
} live_state_t;

static void
live_cb(ConstFSEventStreamRef streamRef, void *info, size_t numEvents,
        void *eventPaths, const FSEventStreamEventFlags eventFlags[],
        const FSEventStreamEventId eventIds[])
{
    (void)streamRef;
    live_state_t *st = (live_state_t *)info;
    CFArrayRef arr = (CFArrayRef)eventPaths;
    double t_now = now_ms();

    pthread_mutex_lock(&st->mu);
    for (size_t i = 0; i < numEvents; i++) {
        CFDictionaryRef dict = (CFDictionaryRef)CFArrayGetValueAtIndex(arr, (CFIndex)i);
        if (!dict || CFGetTypeID(dict) != CFDictionaryGetTypeID())
            continue;
        CFStringRef path_cf = (CFStringRef)CFDictionaryGetValue(dict, kFSEventStreamEventExtendedDataPathKey);
        if (!path_cf)
            continue;
        char path[PATH_MAX];
        if (!CFStringGetCString(path_cf, path, sizeof(path), kCFStringEncodingUTF8))
            continue;

        CFNumberRef fid_cf = (CFNumberRef)CFDictionaryGetValue(dict, kFSEventStreamEventExtendedFileIDKey);
        if (fid_cf) {
            int64_t fid = 0;
            if (CFNumberGetValue(fid_cf, kCFNumberSInt64Type, &fid) &&
                st->expected_ino != 0 && (uint64_t)fid == st->expected_ino) {
                st->got_file_id = true;
            }
        }

        FSEventStreamEventFlags fl = eventFlags[i];
        if (eventIds[i] > st->last_id)
            st->last_id = eventIds[i];

        if (strstr(path, "live_a.txt")) {
            if ((fl & kFSEventStreamEventFlagItemCreated) && !st->got_create) {
                st->got_create = true;
                st->t_create_rx = t_now;
            }
            if ((fl & kFSEventStreamEventFlagItemModified) && st->got_create && !st->got_modify) {
                st->got_modify = true;
                st->t_modify_rx = t_now;
            }
            if ((fl & kFSEventStreamEventFlagItemRenamed) && !st->got_rename_src) {
                st->got_rename_src = true;
            }
        }
        if (strstr(path, "live_b.txt")) {
            if ((fl & kFSEventStreamEventFlagItemRenamed) && !st->got_rename_dst) {
                st->got_rename_dst = true;
                st->t_rename_rx = t_now;
            }
            if ((fl & kFSEventStreamEventFlagItemRemoved) && !st->got_delete) {
                st->got_delete = true;
                st->t_delete_rx = t_now;
            }
        }
    }
    pthread_cond_broadcast(&st->cv);
    pthread_mutex_unlock(&st->mu);
}

static bool
wait_flag(live_state_t *st, const bool *flag, int timeout_ms)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += timeout_ms / 1000;
    ts.tv_nsec += (timeout_ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&st->mu);
    while (!*flag) {
        if (pthread_cond_timedwait(&st->cv, &st->mu, &ts) == ETIMEDOUT)
            break;
    }
    bool ok = *flag;
    pthread_mutex_unlock(&st->mu);
    return ok;
}

static int
test_live_delivery(void)
{
    const char *dir = "/tmp/p8fs3-live";
    rm_rf_tree(dir);
    if (mkdir(dir, 0755) != 0) {
        printf("P8FS3-LIVE-FAIL mkdir: %s\n", strerror(errno));
        return 1;
    }

    struct stat dir_st;
    if (stat(dir, &dir_st) != 0) {
        printf("P8FS3-LIVE-FAIL stat: %s\n", strerror(errno));
        return 1;
    }

    /* Check device UUID & current event ID APIs */
    CFUUIDRef vol_uuid = FSEventsCopyUUIDForDevice(dir_st.st_dev);
    FSEventStreamEventId cur_id = FSEventsGetCurrentEventId();
    if (!vol_uuid || cur_id == 0) {
        printf("P8FS3-LIVE-FAIL uuid=%p cur_id=%llu\n", (void *)vol_uuid, (unsigned long long)cur_id);
        if (vol_uuid) CFRelease(vol_uuid);
        return 1;
    }
    CFRelease(vol_uuid);

    live_state_t st;
    memset(&st, 0, sizeof(st));
    pthread_mutex_init(&st.mu, NULL);
    pthread_cond_init(&st.cv, NULL);

    FSEventStreamContext ctx = { 0, &st, NULL, NULL, NULL };
    CFStringRef cf_dir = CFStringCreateWithCString(NULL, dir, kCFStringEncodingUTF8);
    CFArrayRef paths = CFArrayCreate(NULL, (const void **)&cf_dir, 1, &kCFTypeArrayCallBacks);
    FSEventStreamRef s = FSEventStreamCreate(
        NULL, live_cb, &ctx, paths, kFSEventStreamEventIdSinceNow, 0.01,
        kFSEventStreamCreateFlagFileEvents |
        kFSEventStreamCreateFlagUseCFTypes |
        kFSEventStreamCreateFlagUseExtendedData);
    CFRelease(paths);
    CFRelease(cf_dir);

    if (!s) {
        printf("P8FS3-LIVE-FAIL create stream\n");
        return 1;
    }

    dispatch_queue_t q = dispatch_queue_create("p8fs3.live.q", DISPATCH_QUEUE_SERIAL);
    FSEventStreamSetDispatchQueue(s, q);
    if (!FSEventStreamStart(s)) {
        printf("P8FS3-LIVE-FAIL start stream\n");
        FSEventStreamInvalidate(s);
        FSEventStreamRelease(s);
        dispatch_release(q);
        return 1;
    }
    /* Let subscription settle */
    usleep(50000);

    char path_a[PATH_MAX], path_b[PATH_MAX];
    snprintf(path_a, sizeof(path_a), "%s/live_a.txt", dir);
    snprintf(path_b, sizeof(path_b), "%s/live_b.txt", dir);

    /* 1. Create */
    double t_create = now_ms();
    write_small_file(path_a, "hello-p8-fs-3\n");
    struct stat fa;
    if (stat(path_a, &fa) == 0) {
        pthread_mutex_lock(&st.mu);
        st.expected_ino = (uint64_t)fa.st_ino;
        pthread_mutex_unlock(&st.mu);
    }
    bool ok_create = wait_flag(&st, &st.got_create, 2000);

    /* 2. Modify */
    usleep(30000);
    pthread_mutex_lock(&st.mu);
    st.got_modify = false;
    pthread_mutex_unlock(&st.mu);
    double t_modify = now_ms();
    int fd = open(path_a, O_WRONLY | O_APPEND);
    if (fd >= 0) {
        (void)write(fd, "more-data\n", 10);
        close(fd);
    }
    bool ok_modify = wait_flag(&st, &st.got_modify, 2000);

    /* 3. Rename */
    usleep(30000);
    double t_rename = now_ms();
    rename(path_a, path_b);
    bool ok_rename = wait_flag(&st, &st.got_rename_dst, 2000);

    /* 4. Delete */
    usleep(30000);
    double t_delete = now_ms();
    unlink(path_b);
    bool ok_delete = wait_flag(&st, &st.got_delete, 2000);

    double lat_create = ok_create ? (st.t_create_rx - t_create) : -1.0;
    double lat_modify = ok_modify ? (st.t_modify_rx - t_modify) : -1.0;
    double lat_rename = ok_rename ? (st.t_rename_rx - t_rename) : -1.0;
    double lat_delete = ok_delete ? (st.t_delete_rx - t_delete) : -1.0;
    double max_lat = lat_create;
    if (lat_modify > max_lat) max_lat = lat_modify;
    if (lat_rename > max_lat) max_lat = lat_rename;
    if (lat_delete > max_lat) max_lat = lat_delete;

    FSEventStreamEventId checkpoint_id = FSEventsGetCurrentEventId();
    if (st.last_id > checkpoint_id)
        checkpoint_id = st.last_id;

    FSEventStreamStop(s);
    FSEventStreamInvalidate(s);
    FSEventStreamRelease(s);
    dispatch_release(q);

    bool live_ok = ok_create && ok_modify && ok_rename && ok_delete &&
                   st.got_rename_src && st.got_file_id && (max_lat < 100.0);
    printf("P8FS3-LIVE-%s create=%d(%.1fms) mod=%d(%.1fms) ren_src=%d ren_dst=%d(%.1fms) del=%d(%.1fms) file_id=%d max_ms=%.1f\n",
           live_ok ? "PASS" : "FAIL",
           ok_create, lat_create, ok_modify, lat_modify,
           st.got_rename_src, ok_rename, lat_rename,
           ok_delete, lat_delete, st.got_file_id, max_lat);

    pthread_cond_destroy(&st.cv);
    pthread_mutex_destroy(&st.mu);
    rm_rf_tree(dir);
    return live_ok ? 0 : 1;
}

typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    bool got_h1;
    bool got_h2;
    bool got_h3;
    bool all_before_done;
    bool got_history_done;
} hist_state_t;

static void
hist_cb(ConstFSEventStreamRef streamRef, void *info, size_t numEvents,
        void *eventPaths, const FSEventStreamEventFlags eventFlags[],
        const FSEventStreamEventId eventIds[])
{
    (void)streamRef;
    (void)eventIds;
    hist_state_t *hs = (hist_state_t *)info;
    char **paths = (char **)eventPaths;

    pthread_mutex_lock(&hs->mu);
    for (size_t i = 0; i < numEvents; i++) {
        if (eventFlags[i] & kFSEventStreamEventFlagHistoryDone) {
            hs->all_before_done = (hs->got_h1 && hs->got_h2 && hs->got_h3);
            hs->got_history_done = true;
            continue;
        }
        if (paths[i]) {
            if (strstr(paths[i], "hist_1.txt")) hs->got_h1 = true;
            if (strstr(paths[i], "hist_2.txt")) hs->got_h2 = true;
            if (strstr(paths[i], "hist_3.txt")) hs->got_h3 = true;
        }
    }
    pthread_cond_broadcast(&hs->cv);
    pthread_mutex_unlock(&hs->mu);
}

static int
test_history_replay(void)
{
    const char *dir = "/tmp/p8fs3-hist";
    rm_rf_tree(dir);
    if (mkdir(dir, 0755) != 0) {
        printf("P8FS3-HIST-FAIL mkdir: %s\n", strerror(errno));
        return 1;
    }

    struct stat dir_st;
    if (stat(dir, &dir_st) != 0) {
        printf("P8FS3-HIST-FAIL stat: %s\n", strerror(errno));
        return 1;
    }

    /* Record checkpoint before creating historical files */
    FSEventStreamEventId checkpoint_id = FSEventsGetCurrentEventId();

    char h1[PATH_MAX], h2[PATH_MAX], h3[PATH_MAX];
    snprintf(h1, sizeof(h1), "%s/hist_1.txt", dir);
    snprintf(h2, sizeof(h2), "%s/hist_2.txt", dir);
    snprintf(h3, sizeof(h3), "%s/hist_3.txt", dir);
    write_small_file(h1, "h1\n");
    write_small_file(h2, "h2\n");
    write_small_file(h3, "h3\n");

    /* Allow fseventsd to ingest from /dev/fsevents and commit WAL batch */
    usleep(500000);

    int sqlite_files = 0;
    DIR *jdir = opendir("/var/db/fseventsd");
    if (jdir) {
        struct dirent *de;
        while ((de = readdir(jdir)) != NULL) {
            if (strstr(de->d_name, ".sqlite"))
                sqlite_files++;
        }
        closedir(jdir);
    }

    hist_state_t hs;
    memset(&hs, 0, sizeof(hs));
    pthread_mutex_init(&hs.mu, NULL);
    pthread_cond_init(&hs.cv, NULL);

    FSEventStreamContext ctx = { 0, &hs, NULL, NULL, NULL };
    CFStringRef cf_dir = CFStringCreateWithCString(NULL, dir, kCFStringEncodingUTF8);
    CFArrayRef paths = CFArrayCreate(NULL, (const void **)&cf_dir, 1, &kCFTypeArrayCallBacks);
    FSEventStreamRef s = FSEventStreamCreate(
        NULL, hist_cb, &ctx, paths, checkpoint_id, 0.01,
        kFSEventStreamCreateFlagFileEvents);
    CFRelease(paths);
    CFRelease(cf_dir);

    if (!s) {
        printf("P8FS3-HIST-FAIL create stream\n");
        return 1;
    }

    dispatch_queue_t q = dispatch_queue_create("p8fs3.hist.q", DISPATCH_QUEUE_SERIAL);
    FSEventStreamSetDispatchQueue(s, q);
    if (!FSEventStreamStart(s)) {
        printf("P8FS3-HIST-FAIL start stream\n");
        FSEventStreamInvalidate(s);
        FSEventStreamRelease(s);
        dispatch_release(q);
        return 1;
    }

    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += 3;
    pthread_mutex_lock(&hs.mu);
    while (!hs.got_history_done) {
        if (pthread_cond_timedwait(&hs.cv, &hs.mu, &ts) == ETIMEDOUT)
            break;
    }
    pthread_mutex_unlock(&hs.mu);

    FSEventStreamStop(s);
    FSEventStreamInvalidate(s);
    FSEventStreamRelease(s);
    dispatch_release(q);

    /* Test device time query & purge APIs */
    CFAbsoluteTime future = CFAbsoluteTimeGetCurrent() + 60.0;
    FSEventStreamEventId before_id = FSEventsGetLastEventIdForDeviceBeforeTime(dir_st.st_dev, future);
    int purge_rc = FSEventsPurgeEventsForDeviceUpToEventId(dir_st.st_dev, checkpoint_id);

    rm_rf_tree(dir);
    pthread_cond_destroy(&hs.cv);
    pthread_mutex_destroy(&hs.mu);

    bool ok = (sqlite_files > 0) && hs.got_history_done && hs.all_before_done &&
              (before_id >= checkpoint_id) && (purge_rc == 0);
    printf("P8FS3-HIST-%s sqlite_files=%d h1=%d h2=%d h3=%d before_done=%d done=%d before_id=%llu purge_rc=%d\n",
           ok ? "PASS" : "FAIL",
           sqlite_files, hs.got_h1, hs.got_h2, hs.got_h3,
           hs.all_before_done, hs.got_history_done,
           (unsigned long long)before_id, purge_rc);
    return ok ? 0 : 1;
}

/* =========================================================================
 * Test 4: Clean unmount(mnt, 0) while FSEventStream is actively watching
 * ========================================================================= */
typedef struct {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    bool got_vol_event;
} vol_state_t;

static void
vol_cb(ConstFSEventStreamRef streamRef, void *info, size_t numEvents,
       void *eventPaths, const FSEventStreamEventFlags eventFlags[],
       const FSEventStreamEventId eventIds[])
{
    (void)streamRef;
    (void)eventFlags;
    (void)eventIds;
    vol_state_t *vs = (vol_state_t *)info;
    char **paths = (char **)eventPaths;

    pthread_mutex_lock(&vs->mu);
    for (size_t i = 0; i < numEvents; i++) {
        if (paths[i] && strstr(paths[i], "vol_probe.txt"))
            vs->got_vol_event = true;
    }
    pthread_cond_broadcast(&vs->cv);
    pthread_mutex_unlock(&vs->mu);
}

static int
test_clean_unmount(const char *mnt_path)
{
    vol_state_t vs;
    memset(&vs, 0, sizeof(vs));
    pthread_mutex_init(&vs.mu, NULL);
    pthread_cond_init(&vs.cv, NULL);

    FSEventStreamContext ctx = { 0, &vs, NULL, NULL, NULL };
    CFStringRef cf_mnt = CFStringCreateWithCString(NULL, mnt_path, kCFStringEncodingUTF8);
    CFArrayRef paths = CFArrayCreate(NULL, (const void **)&cf_mnt, 1, &kCFTypeArrayCallBacks);
    FSEventStreamRef s = FSEventStreamCreate(
        NULL, vol_cb, &ctx, paths, kFSEventStreamEventIdSinceNow, 0.01,
        kFSEventStreamCreateFlagFileEvents);
    CFRelease(paths);
    CFRelease(cf_mnt);

    if (!s) {
        printf("P8FS3-UNMOUNT-FAIL create stream\n");
        return 1;
    }

    dispatch_queue_t q = dispatch_queue_create("p8fs3.vol.q", DISPATCH_QUEUE_SERIAL);
    FSEventStreamSetDispatchQueue(s, q);
    if (!FSEventStreamStart(s)) {
        printf("P8FS3-UNMOUNT-FAIL start stream\n");
        FSEventStreamInvalidate(s);
        FSEventStreamRelease(s);
        dispatch_release(q);
        return 1;
    }
    usleep(50000);

    char fpath[PATH_MAX];
    snprintf(fpath, sizeof(fpath), "%s/vol_probe.txt", mnt_path);
    if (write_small_file(fpath, "unmount-test\n") != 0) {
        printf("P8FS3-UNMOUNT-FAIL write %s: %s\n", fpath, strerror(errno));
        FSEventStreamStop(s);
        FSEventStreamInvalidate(s);
        FSEventStreamRelease(s);
        dispatch_release(q);
        return 1;
    }

    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += 2;
    pthread_mutex_lock(&vs.mu);
    while (!vs.got_vol_event) {
        if (pthread_cond_timedwait(&vs.cv, &vs.mu, &ts) == ETIMEDOUT)
            break;
    }
    pthread_mutex_unlock(&vs.mu);

    /* Unmount WHILE FSEventStream is STILL ACTIVE (no MNT_FORCE!) */
    int urc = unmount(mnt_path, 0);
    int uerr = (urc != 0) ? errno : 0;

    FSEventStreamStop(s);
    FSEventStreamInvalidate(s);
    FSEventStreamRelease(s);
    dispatch_release(q);
    pthread_cond_destroy(&vs.cv);
    pthread_mutex_destroy(&vs.mu);

    bool ok = vs.got_vol_event && (urc == 0);
    printf("P8FS3-UNMOUNT-%s vol_event=%d unmount_rc=%d errno=%d\n",
           ok ? "PASS" : "FAIL", vs.got_vol_event, urc, uerr);
    return ok ? 0 : 1;
}

int
main(int argc, char **argv)
{
    int fds_start = count_open_fds();
    int fails = 0;

    /* Check /var/run/fseventsd.sock */
    struct stat sst;
    if (stat("/var/run/fseventsd.sock", &sst) != 0) {
        printf("P8FS3-DAEMON-FAIL /var/run/fseventsd.sock missing: %s\n", strerror(errno));
        return 1;
    }
    printf("P8FS3-DAEMON-PASS sock=/var/run/fseventsd.sock\n");

    fails += test_2000_files_fd_count();
    fails += test_live_delivery();
    fails += test_history_replay();
    if (argc >= 2 && argv[1][0] == '/') {
        fails += test_clean_unmount(argv[1]);
    } else {
        printf("P8FS3-UNMOUNT-FAIL missing mount path argument\n");
        fails++;
    }

    usleep(50000);
    int fds_end = count_open_fds();
    int total_leak = fds_end - fds_start;
    if (total_leak != 0)
        fails++;

    printf("P8FS3-PROBE-%s fails=%d fd_leak=%d\n",
           fails == 0 ? "PASS" : "FAIL", fails, total_leak);
    return fails == 0 ? 0 : 1;
}
