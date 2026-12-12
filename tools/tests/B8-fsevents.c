/*
 * B8 FSEvents differential probe.
 *
 * Runs the same checks on the macOS host (Apple FSEvents) and in the guest
 * (EdenOS FSEvents); the per-check PASS/FAIL lines must match.  Kept short
 * (<2s when passing): each operation waits for its event with a 500ms cap.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>

#ifdef EDEN_NO_CORESERVICES_UMBRELLA
#include "FSEvents.h"
#else
#include <CoreServices/CoreServices.h>
#endif

#define MAXEV 256

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cond = PTHREAD_COND_INITIALIZER;
static struct {
    char path[1024];
    uint32_t flags;
} g_ev[MAXEV];
static int g_nev;

static void
callback(ConstFSEventStreamRef stream, void *info, size_t num, void *paths,
    const FSEventStreamEventFlags flags[], const FSEventStreamEventId ids[])
{
    char **p = paths;
    (void)stream;
    (void)info;
    (void)ids;
    pthread_mutex_lock(&g_lock);
    for (size_t i = 0; i < num && g_nev < MAXEV; i++) {
        snprintf(g_ev[g_nev].path, sizeof(g_ev[0].path), "%s", p[i] ? p[i] : "");
        g_ev[g_nev].flags = flags[i];
        g_nev++;
    }
    pthread_cond_broadcast(&g_cond);
    pthread_mutex_unlock(&g_lock);
}

static int
wait_for(const char *suffix, uint32_t flag, int timeout_ms)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += timeout_ms / 1000;
    ts.tv_nsec += (long)(timeout_ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000000000L;
    }

    pthread_mutex_lock(&g_lock);
    for (;;) {
        for (int i = 0; i < g_nev; i++) {
            size_t l = strlen(g_ev[i].path), sl = strlen(suffix);
            if (l >= sl && strcmp(g_ev[i].path + l - sl, suffix) == 0 &&
                (g_ev[i].flags & flag) == flag) {
                pthread_mutex_unlock(&g_lock);
                return 1;
            }
        }
        if (pthread_cond_timedwait(&g_cond, &g_lock, &ts) != 0)
            break;
    }
    pthread_mutex_unlock(&g_lock);
    return 0;
}

static int g_fail;

static void
report(const char *name, int ok)
{
    if (!ok)
        g_fail++;
    printf("%s %s\n", name, ok ? "PASS" : "FAIL");
}

int
main(void)
{
    char tmpl[] = "/tmp/b8f.XXXXXX";
    char *dir = mkdtemp(tmpl);
    if (!dir) {
        perror("mkdtemp");
        return 1;
    }
    printf("B8-FSEVENTS 1\n");

    CFStringRef path = CFStringCreateWithCString(NULL, dir, kCFStringEncodingUTF8);
    CFArrayRef arr = CFArrayCreate(NULL, (const void **)&path, 1,
        &kCFTypeArrayCallBacks);
    FSEventStreamContext ctx = { 0, NULL, NULL, NULL, NULL };
    FSEventStreamRef stream = FSEventStreamCreate(NULL, callback, &ctx, arr,
        kFSEventStreamEventIdSinceNow, 0.01,
        kFSEventStreamCreateFlagFileEvents | kFSEventStreamCreateFlagNoDefer);

    report("create", stream != NULL);

    CFArrayRef copied = stream ? FSEventStreamCopyPathsBeingWatched(stream) : NULL;
    int paths_ok = copied && CFArrayGetCount(copied) == 1;
    if (paths_ok) {
        char buf[1024], got[1024], want[1024];
        CFStringRef s = CFArrayGetValueAtIndex(copied, 0);
        paths_ok = CFStringGetFileSystemRepresentation(s, buf, sizeof(buf)) &&
            realpath(buf, got) != NULL && realpath(dir, want) != NULL &&
            strcmp(got, want) == 0;
    }
    report("copy-paths", paths_ok);
    if (copied)
        CFRelease(copied);

    dispatch_queue_t q = dispatch_queue_create("b8.probe", NULL);
    if (stream)
        FSEventStreamSetDispatchQueue(stream, q);

    int started = stream && FSEventStreamStart(stream);
    report("start", started);
    if (started) {
        FSEventStreamStop(stream);
        report("restart", FSEventStreamStart(stream));
    }

    char f1[1200], f2[1200], sub[1200], f3[1200];
    snprintf(f1, sizeof(f1), "%s/f1", dir);
    snprintf(f2, sizeof(f2), "%s/f2", dir);
    snprintf(sub, sizeof(sub), "%s/sub", dir);
    snprintf(f3, sizeof(f3), "%s/sub/f3", dir);

    int fd = open(f1, O_CREAT | O_WRONLY, 0644);
    if (fd >= 0) {
        write(fd, "hello", 5);
        close(fd);
    }
    report("create-event", wait_for("/f1", kFSEventStreamEventFlagItemCreated, 500));
    report("create-is-file", wait_for("/f1", kFSEventStreamEventFlagItemIsFile, 500));

    fd = open(f1, O_WRONLY | O_APPEND);
    if (fd >= 0) {
        write(fd, "more", 4);
        close(fd);
    }
    report("modify-event", wait_for("/f1", kFSEventStreamEventFlagItemModified, 500));

    rename(f1, f2);
    report("rename-event", wait_for("/f2", kFSEventStreamEventFlagItemRenamed, 500));

    unlink(f2);
    report("delete-event", wait_for("/f2", kFSEventStreamEventFlagItemRemoved, 500));

    mkdir(sub, 0755);
    report("mkdir-event", wait_for("/sub", kFSEventStreamEventFlagItemCreated, 500));
    report("mkdir-is-dir", wait_for("/sub", kFSEventStreamEventFlagItemIsDir, 500));

    fd = open(f3, O_CREAT | O_WRONLY, 0644);
    if (fd >= 0) {
        write(fd, "x", 1);
        close(fd);
    }
    report("recursive-event", wait_for("/sub/f3", kFSEventStreamEventFlagItemCreated, 500));

    struct stat st;
    int have_dev = stat(dir, &st) == 0;
    CFUUIDRef uuid1 = have_dev ? FSEventsCopyUUIDForDevice(st.st_dev) : NULL;
    CFUUIDRef uuid2 = have_dev ? FSEventsCopyUUIDForDevice(st.st_dev) : NULL;
    report("uuid", uuid1 && uuid2 && CFEqual(uuid1, uuid2));
    if (uuid1)
        CFRelease(uuid1);
    if (uuid2)
        CFRelease(uuid2);

    FSEventStreamEventId before = FSEventsGetCurrentEventId();
    fd = open(f1, O_CREAT | O_WRONLY, 0644);
    if (fd >= 0)
        close(fd);
    report("event-id", FSEventsGetCurrentEventId() >= before);

    if (started)
        FSEventStreamStop(stream);
    if (stream) {
        FSEventStreamInvalidate(stream);
        FSEventStreamRelease(stream);
    }
    dispatch_release(q);
    CFRelease(arr);
    CFRelease(path);
    unlink(f1);
    unlink(f3);
    rmdir(sub);
    rmdir(dir);

    printf(g_fail ? "B8-FSEVENTS-FAIL\n" : "B8-FSEVENTS-OK\n");
    return g_fail ? 1 : 0;
}
