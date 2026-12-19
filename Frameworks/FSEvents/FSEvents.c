/*
 * FSEvents.c - FSEventStream implementation for EdenOS.
 *
 * Original implementation of the FSEvents API documented by Apple.  A stream
 * watches its paths with kqueue EVFILT_VNODE on each directory (recursively),
 * keeps a per-directory snapshot to derive file-level events, coalesces the
 * batch for the latency interval and delivers it on the client's dispatch
 * queue or run loop.
 *
 * There is no persistent per-volume event database (fseventsd) in EdenOS:
 * FSEventsCopyUUIDForDevice returns a per-boot UUID and history replay is
 * limited to the HistoryDone sentinel.
 */

#include "FSEvents.h"

#include <sys/event.h>
#include <sys/stat.h>
#include <sys/mount.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>

#if defined(O_EVTONOTE)
#define FS_OPEN_FLAGS (O_RDONLY | O_DIRECTORY | O_EVTONOTE | O_CLOEXEC)
#else
#define FS_OPEN_FLAGS (O_RDONLY | O_DIRECTORY | O_CLOEXEC)
#endif

#define FS_KQ_FLAGS \
    (NOTE_WRITE | NOTE_EXTEND | NOTE_ATTRIB | NOTE_DELETE | NOTE_RENAME | NOTE_LINK)

typedef struct fs_entry_info {
    uint64_t ino;
    int64_t mtime;
    int64_t size;
    uint32_t mode;
} fs_entry_info;

typedef struct fs_dir {
    char *path;
    int fd;
    int is_file;
    uint64_t ino;
    CFMutableDictionaryRef snapshot;
    struct fs_dir *next;
} fs_dir;

#define FS_RENAME_TRACK_MAX 64

struct __FSEventStream {
    CFAllocatorRef allocator;
    FSEventStreamCallback callback;
    FSEventStreamContext context;
    CFArrayRef paths;
    FSEventStreamEventId sinceWhen;
    CFTimeInterval latency;
    FSEventStreamCreateFlags flags;
    dev_t device;
    CFArrayRef exclusionPaths;

    int kq;
    dispatch_source_t kqSource;
    dispatch_semaphore_t kqCancelSem;
    dispatch_queue_t queue;
    dispatch_queue_t privateQueue;
    CFRunLoopRef runloop;
    CFStringRef runloopMode;

    fs_dir *dirs;
    uint64_t renamedInos[FS_RENAME_TRACK_MAX];
    int renamedCount;

    pthread_mutex_t lock;
    pthread_mutex_t dlock;
    CFMutableDictionaryRef pending;
    int timerPending;
    int refcount;
    int started;
    int invalidated;

    FSEventStreamEventId lastEventId;
};

static volatile uint64_t g_fs_event_id;

static FSEventStreamEventId
next_event_id(void)
{
    return (FSEventStreamEventId)__sync_add_and_fetch(&g_fs_event_id, 1);
}

static void deliver(dispatch_queue_t q, void *ctx);
static void queue_delivery(FSEventStreamRef s);

/* ------------------------------------------------------------------ */
/* directory tree                                                      */

static int
path_is_excluded(FSEventStreamRef s, const char *path)
{
    if (!s->exclusionPaths || CFArrayGetCount(s->exclusionPaths) == 0)
        return 0;
    CFIndex i, n = CFArrayGetCount(s->exclusionPaths);
    for (i = 0; i < n; i++) {
        CFStringRef str = CFArrayGetValueAtIndex(s->exclusionPaths, i);
        char buf[PATH_MAX];
        if (!CFStringGetFileSystemRepresentation(str, buf, sizeof(buf)))
            continue;
        size_t elen = strlen(buf);
        if (elen && strncmp(path, buf, elen) == 0 &&
            (path[elen] == '\0' || path[elen] == '/'))
            return 1;
    }
    return 0;
}

static CFMutableDictionaryRef
snapshot_dir(const char *path)
{
    CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    DIR *d = opendir(path);
    if (!d)
        return dict;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char full[PATH_MAX];
        struct stat st;
        if (snprintf(full, sizeof(full), "%s/%s", path, de->d_name) >= (int)sizeof(full))
            continue;
        if (lstat(full, &st) != 0)
            continue;
        fs_entry_info info;
        info.ino = (uint64_t)st.st_ino;
        info.mtime = (int64_t)st.st_mtimespec.tv_sec * 1000000000LL +
            st.st_mtimespec.tv_nsec;
        info.size = (int64_t)st.st_size;
        info.mode = (uint32_t)st.st_mode;
        CFStringRef key = CFStringCreateWithCString(NULL, de->d_name,
            kCFStringEncodingUTF8);
        CFDataRef val = CFDataCreate(NULL, (const UInt8 *)&info, sizeof(info));
        if (key && val)
            CFDictionarySetValue(dict, key, val);
        if (key)
            CFRelease(key);
        if (val)
            CFRelease(val);
    }
    closedir(d);
    return dict;
}

static fs_dir *
find_dir(FSEventStreamRef s, const char *path)
{
    for (fs_dir *d = s->dirs; d; d = d->next)
        if (strcmp(d->path, path) == 0)
            return d;
    return NULL;
}

static int
dirs_contains(FSEventStreamRef s, fs_dir *target)
{
    for (fs_dir *d = s->dirs; d; d = d->next)
        if (d == target)
            return 1;
    return 0;
}

static void remove_dir_tree(FSEventStreamRef s, const char *path);
static void add_dir(FSEventStreamRef s, const char *path, int emit_existing);

static void
normalize_path(const char *in, char *out, size_t sz)
{
    size_t len = strlen(in);
    while (len > 1 && in[len - 1] == '/')
        len--;
    if (len >= sz)
        len = sz - 1;
    memcpy(out, in, len);
    out[len] = '\0';
}

static void
record_renamed_ino(FSEventStreamRef s, uint64_t ino)
{
    if (ino == 0)
        return;
    for (int i = 0; i < s->renamedCount; i++) {
        if (s->renamedInos[i] == ino)
            return;
    }
    if (s->renamedCount < FS_RENAME_TRACK_MAX)
        s->renamedInos[s->renamedCount++] = ino;
}

static int
is_renamed_ino(FSEventStreamRef s, uint64_t ino)
{
    if (ino == 0)
        return 0;
    for (int i = 0; i < s->renamedCount; i++) {
        if (s->renamedInos[i] == ino)
            return 1;
    }
    return 0;
}

static uint32_t
type_flags(uint32_t mode)
{
    if (S_ISDIR(mode))
        return kFSEventStreamEventFlagItemIsDir;
    if (S_ISLNK(mode))
        return kFSEventStreamEventFlagItemIsSymlink;
    if (S_ISREG(mode))
        return kFSEventStreamEventFlagItemIsFile;
    return 0;
}

static void
pending_add(FSEventStreamRef s, const char *path, uint32_t flags);

static int
snap_has_ino(CFDictionaryRef snap, uint64_t ino)
{
    if (!snap || ino == 0)
        return 0;
    CFIndex n = CFDictionaryGetCount(snap);
    if (n <= 0)
        return 0;
    const void **vals = malloc(sizeof(void *) * (size_t)n);
    if (!vals)
        return 0;
    CFDictionaryGetKeysAndValues(snap, NULL, vals);
    int found = 0;
    for (CFIndex i = 0; i < n; i++) {
        const fs_entry_info *e = (const fs_entry_info *)(const void *)CFDataGetBytePtr(vals[i]);
        if (e && e->ino == ino) {
            found = 1;
            break;
        }
    }
    free(vals);
    return found;
}

static void
scan_dir(FSEventStreamRef s, fs_dir *d)
{
    CFMutableDictionaryRef snap = snapshot_dir(d->path);
    const char *sep = (strcmp(d->path, "/") == 0) ? "" : "/";

    if (d->snapshot && (s->flags & kFSEventStreamCreateFlagFileEvents)) {
        CFIndex i, n = CFDictionaryGetCount(d->snapshot);
        const void **keys = malloc(sizeof(void *) * (size_t)(n ? n : 1));
        const void **vals = malloc(sizeof(void *) * (size_t)(n ? n : 1));
        CFDictionaryGetKeysAndValues(d->snapshot, keys, vals);
        char full[PATH_MAX];
        for (i = 0; i < n; i++) {
            CFStringRef name = keys[i];
            const fs_entry_info *old = (const fs_entry_info *)(const void *)CFDataGetBytePtr(vals[i]);
            CFDataRef nv = CFDictionaryGetValue(snap, name);
            const fs_entry_info *cur = nv ? (const fs_entry_info *)(const void *)CFDataGetBytePtr(nv) : NULL;
            char nbuf[PATH_MAX];
            if (!CFStringGetFileSystemRepresentation(name, nbuf, sizeof(nbuf)))
                continue;
            if (snprintf(full, sizeof(full), "%s%s%s", d->path, sep, nbuf) >= (int)sizeof(full))
                continue;
            if (!cur) {
                int renamed = is_renamed_ino(s, old->ino) || snap_has_ino(snap, old->ino);
                if (renamed) {
                    record_renamed_ino(s, old->ino);
                    pending_add(s, full,
                        kFSEventStreamEventFlagItemRenamed | type_flags(old->mode));
                } else {
                    pending_add(s, full,
                        kFSEventStreamEventFlagItemRemoved | type_flags(old->mode));
                }
                remove_dir_tree(s, full);
            } else if (cur->ino != old->ino) {
                pending_add(s, full,
                    kFSEventStreamEventFlagItemRenamed | type_flags(cur->mode));
                remove_dir_tree(s, full);
                if (!path_is_excluded(s, full))
                    add_dir(s, full, 0);
            } else if (cur->mode != old->mode || (cur->mtime != old->mtime &&
                S_ISDIR(cur->mode))) {
                pending_add(s, full,
                    kFSEventStreamEventFlagItemInodeMetaMod |
                    type_flags(cur->mode));
            } else if (cur->mtime != old->mtime || cur->size != old->size) {
                pending_add(s, full,
                    kFSEventStreamEventFlagItemModified | type_flags(cur->mode));
            }
        }
        free(keys);
        free(vals);

        n = CFDictionaryGetCount(snap);
        keys = malloc(sizeof(void *) * (size_t)(n ? n : 1));
        vals = malloc(sizeof(void *) * (size_t)(n ? n : 1));
        CFDictionaryGetKeysAndValues(snap, keys, vals);
        for (i = 0; i < n; i++) {
            CFStringRef name = keys[i];
            const fs_entry_info *cur = (const fs_entry_info *)(const void *)CFDataGetBytePtr(vals[i]);
            if (CFDictionaryGetValue(d->snapshot, name))
                continue;
            char nbuf[PATH_MAX];
            if (!CFStringGetFileSystemRepresentation(name, nbuf, sizeof(nbuf)))
                continue;
            if (snprintf(full, sizeof(full), "%s%s%s", d->path, sep, nbuf) >= (int)sizeof(full))
                continue;
            /* Same inode under a new name (same-dir or cross-dir): rename, not create. */
            uint32_t flag = kFSEventStreamEventFlagItemCreated;
            if (is_renamed_ino(s, cur->ino) || snap_has_ino(d->snapshot, cur->ino))
                flag = kFSEventStreamEventFlagItemRenamed;
            pending_add(s, full, flag | type_flags(cur->mode));
        }
        free(keys);
        free(vals);
    } else if (!(s->flags & kFSEventStreamCreateFlagFileEvents)) {
        pending_add(s, d->path, kFSEventStreamEventFlagNone);
    }

    if (d->snapshot)
        CFRelease(d->snapshot);
    d->snapshot = snap;

    /* Watch new subdirectories and files, emitting events for any children
     * already created inside newly discovered subdirectories. */
    CFIndex i, n = CFDictionaryGetCount(snap);
    const void **keys = malloc(sizeof(void *) * (size_t)(n ? n : 1));
    const void **vals = malloc(sizeof(void *) * (size_t)(n ? n : 1));
    CFDictionaryGetKeysAndValues(snap, keys, vals);
    for (i = 0; i < n; i++) {
        char nbuf[PATH_MAX], full[PATH_MAX];
        (void)vals;
        if (!CFStringGetFileSystemRepresentation(keys[i], nbuf, sizeof(nbuf)))
            continue;
        if (snprintf(full, sizeof(full), "%s%s%s", d->path, sep, nbuf) >= (int)sizeof(full))
            continue;
        if (path_is_excluded(s, full))
            continue;
        if (!find_dir(s, full))
            add_dir(s, full, 1);
    }
    free(keys);
    free(vals);
}

/* Watch one path: a directory (recursively) or a regular file.  File watches
 * exist because a directory's kqueue notes do not fire when a file's contents
 * change in place. */
static void
add_dir(FSEventStreamRef s, const char *raw_path, int emit_existing)
{
    char path[PATH_MAX];
    normalize_path(raw_path, path, sizeof(path));

    struct stat st;
    if (lstat(path, &st) != 0)
        return;
    int is_file = !S_ISDIR(st.st_mode);
    if (is_file && !S_ISREG(st.st_mode))
        return;

    int fd = -1;
    if (is_file) {
#if defined(O_EVTONOTE)
        fd = open(path, O_EVTONOTE | O_CLOEXEC);
#endif
        if (fd < 0)
            fd = open(path, O_RDONLY | O_CLOEXEC);
    } else {
        fd = open(path, FS_OPEN_FLAGS);
        if (fd < 0)
            fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    }
    if (fd < 0)
        return;

    fs_dir *d = calloc(1, sizeof(*d));
    if (!d) {
        close(fd);
        return;
    }
    d->path = strdup(path);
    d->fd = fd;
    d->is_file = is_file;
    d->ino = (uint64_t)st.st_ino;

    struct kevent kev;
    EV_SET(&kev, (uintptr_t)fd, EVFILT_VNODE, EV_ADD | EV_CLEAR, FS_KQ_FLAGS,
        0, d);
    if (kevent(s->kq, &kev, 1, NULL, 0, NULL) != 0) {
        free(d->path);
        free(d);
        close(fd);
        return;
    }

    d->snapshot = (!is_file && (s->flags & kFSEventStreamCreateFlagFileEvents))
        ? snapshot_dir(path) : NULL;
    d->next = s->dirs;
    s->dirs = d;

    if (is_file)
        return;

    /* Recurse into existing entries. */
    DIR *dir = opendir(path);
    if (!dir)
        return;
    const char *sep = (strcmp(path, "/") == 0) ? "" : "/";
    struct dirent *de;
    while ((de = readdir(dir)) != NULL) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        char full[PATH_MAX];
        if (snprintf(full, sizeof(full), "%s%s%s", path, sep, de->d_name) >= (int)sizeof(full))
            continue;
        if (path_is_excluded(s, full))
            continue;
        if (emit_existing) {
            struct stat cst;
            if (lstat(full, &cst) == 0) {
                if (s->flags & kFSEventStreamCreateFlagFileEvents) {
                    uint32_t fl = is_renamed_ino(s, (uint64_t)cst.st_ino)
                        ? kFSEventStreamEventFlagItemRenamed
                        : kFSEventStreamEventFlagItemCreated;
                    pending_add(s, full, fl | type_flags((uint32_t)cst.st_mode));
                } else {
                    pending_add(s, path, kFSEventStreamEventFlagNone);
                }
            }
        }
        if (!find_dir(s, full))
            add_dir(s, full, emit_existing);
    }
    closedir(dir);
}

static void
remove_dir_tree(FSEventStreamRef s, const char *path)
{
    size_t len = strlen(path);
    fs_dir **pp = &s->dirs;
    while (*pp) {
        fs_dir *d = *pp;
        if (strncmp(d->path, path, len) == 0 &&
            (d->path[len] == '\0' || d->path[len] == '/')) {
            *pp = d->next;
            struct kevent kev;
            EV_SET(&kev, (uintptr_t)d->fd, EVFILT_VNODE, EV_DELETE, 0, 0, NULL);
            kevent(s->kq, &kev, 1, NULL, 0, NULL);
            close(d->fd);
            if (d->snapshot)
                CFRelease(d->snapshot);
            free(d->path);
            free(d);
        } else {
            pp = &d->next;
        }
    }
}

static void
free_dirs(FSEventStreamRef s)
{
    while (s->dirs) {
        fs_dir *d = s->dirs;
        s->dirs = d->next;
        close(d->fd);
        if (d->snapshot)
            CFRelease(d->snapshot);
        free(d->path);
        free(d);
    }
}

/* ------------------------------------------------------------------ */
/* pending batch                                                       */

static void
pending_add(FSEventStreamRef s, const char *path, uint32_t flags)
{
    pthread_mutex_lock(&s->lock);
    CFStringRef key = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    if (key) {
        CFNumberRef old = CFDictionaryGetValue(s->pending, key);
        uint32_t merged = flags;
        if (old) {
            CFNumberGetValue(old, kCFNumberSInt32Type, &merged);
            merged |= flags;
        }
        CFNumberRef num = CFNumberCreate(NULL, kCFNumberSInt32Type, &merged);
        if (num) {
            CFDictionarySetValue(s->pending, key, num);
            CFRelease(num);
        }
        CFRelease(key);
    }
    int schedule = !s->timerPending;
    s->timerPending = 1;
    pthread_mutex_unlock(&s->lock);

    if (!schedule)
        return;

    if ((s->flags & kFSEventStreamCreateFlagNoDefer) || s->latency <= 0.0) {
        queue_delivery(s);
        return;
    }

    FSEventStreamRetain(s);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,
        (int64_t)(s->latency * NSEC_PER_SEC)),
        s->privateQueue, ^{
        queue_delivery(s);
        FSEventStreamRelease(s);
    });
}

static void
queue_delivery(FSEventStreamRef s)
{
    FSEventStreamRetain(s);
    if (s->queue)
        dispatch_async(s->queue, ^{ deliver(s->queue, s); FSEventStreamRelease(s); });
    else if (s->runloop && s->runloopMode) {
        CFRunLoopPerformBlock(s->runloop, s->runloopMode, ^{
            deliver(s->privateQueue, s);
            FSEventStreamRelease(s);
        });
        CFRunLoopWakeUp(s->runloop);
    } else {
        dispatch_async(s->privateQueue, ^{
            deliver(s->privateQueue, s);
            FSEventStreamRelease(s);
        });
    }
}

/* ------------------------------------------------------------------ */
/* delivery                                                            */

static void
deliver(dispatch_queue_t q, void *ctx)
{
    FSEventStreamRef s = ctx;
    CFDictionaryRef batch = NULL;

    (void)q;
    pthread_mutex_lock(&s->lock);
    s->timerPending = 0;
    if (CFDictionaryGetCount(s->pending) > 0) {
        batch = CFDictionaryCreateCopy(NULL, s->pending);
        CFDictionaryRemoveAllValues(s->pending);
    }
    pthread_mutex_unlock(&s->lock);

    if (!batch)
        return;

    FSEventStreamRetain(s);

    CFIndex i, n = CFDictionaryGetCount(batch);
    const void **keys = malloc(sizeof(void *) * (size_t)(n ? n : 1));
    const void **vals = malloc(sizeof(void *) * (size_t)(n ? n : 1));
    CFDictionaryGetKeysAndValues(batch, keys, vals);

    FSEventStreamEventFlags *flags = calloc((size_t)(n ? n : 1), sizeof(*flags));
    FSEventStreamEventId *ids = calloc((size_t)(n ? n : 1), sizeof(*ids));
    char **cpaths = calloc((size_t)(n ? n : 1), sizeof(char *));
    CFMutableArrayRef cfpaths = CFArrayCreateMutable(NULL, n,
        &kCFTypeArrayCallBacks);
    int usetypes = (s->flags & kFSEventStreamCreateFlagUseCFTypes) != 0;
    int extdata = usetypes &&
        (s->flags & kFSEventStreamCreateFlagUseExtendedData) != 0;

    for (i = 0; i < n; i++) {
        char buf[PATH_MAX];
        uint32_t f = 0;
        CFNumberGetValue(vals[i], kCFNumberSInt32Type, &f);
        flags[i] = f;
        if (f & kFSEventStreamEventFlagRootChanged) {
            ids[i] = 0;
        } else {
            ids[i] = next_event_id();
            s->lastEventId = ids[i];
        }
        if (!CFStringGetFileSystemRepresentation(keys[i], buf, sizeof(buf)))
            buf[0] = '\0';

        if (extdata) {
            CFStringRef path = keys[i];
            CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            CFDictionarySetValue(dict, kFSEventStreamEventExtendedDataPathKey, path);
            CFArrayAppendValue(cfpaths, dict);
            CFRelease(dict);
        } else if (usetypes) {
            CFArrayAppendValue(cfpaths, keys[i]);
        } else {
            cpaths[i] = strdup(buf);
        }
    }

    void *eventPaths;
    if (usetypes)
        eventPaths = (void *)cfpaths;
    else
        eventPaths = cpaths;

    s->callback(s, s->context.info, (size_t)n, eventPaths, flags, ids);

    for (i = 0; i < n; i++)
        free(cpaths[i]);
    free(cpaths);
    free(flags);
    free(ids);
    CFRelease(cfpaths);
    CFRelease(batch);
    free(keys);
    free(vals);

    FSEventStreamRelease(s);
}

/* ------------------------------------------------------------------ */
/* kqueue source                                                       */

static void
drain_kqueue(FSEventStreamRef s)
{
    struct kevent events[64];

    pthread_mutex_lock(&s->dlock);
    s->renamedCount = 0;
    while (s->kq >= 0) {
        struct timespec zero = { 0, 0 };
        int n = kevent(s->kq, NULL, 0, events, 64, &zero);
        if (n <= 0)
            break;
        /* Pre-scan NOTE_RENAME so parent scan_dir sees renamed inodes first. */
        for (int i = 0; i < n; i++) {
            fs_dir *d = events[i].udata;
            if (d && dirs_contains(s, d) && (events[i].fflags & NOTE_RENAME))
                record_renamed_ino(s, d->ino);
        }
        for (int i = 0; i < n; i++) {
            fs_dir *d = events[i].udata;
            if (!d || !dirs_contains(s, d))
                continue;
            if (d->is_file) {
                uint32_t fl = kFSEventStreamEventFlagItemIsFile;
                if (events[i].fflags & NOTE_RENAME)
                    fl |= kFSEventStreamEventFlagItemRenamed;
                else if (events[i].fflags & NOTE_DELETE)
                    fl |= kFSEventStreamEventFlagItemRemoved;
                if (events[i].fflags & (NOTE_WRITE | NOTE_EXTEND))
                    fl |= kFSEventStreamEventFlagItemModified;
                if (events[i].fflags & (NOTE_ATTRIB | NOTE_LINK))
                    fl |= kFSEventStreamEventFlagItemInodeMetaMod;
                if (s->flags & kFSEventStreamCreateFlagFileEvents) {
                    pending_add(s, d->path, fl);
                } else {
                    char parent[PATH_MAX];
                    char *slash;
                    snprintf(parent, sizeof(parent), "%s", d->path);
                    slash = strrchr(parent, '/');
                    if (slash)
                        *slash = '\0';
                    pending_add(s, parent[0] ? parent : "/", kFSEventStreamEventFlagNone);
                }
                if (events[i].fflags & (NOTE_DELETE | NOTE_RENAME))
                    remove_dir_tree(s, d->path);
                continue;
            }
            if (events[i].fflags & (NOTE_DELETE | NOTE_RENAME)) {
                int isroot = 0;
                CFIndex j, np = CFArrayGetCount(s->paths);
                for (j = 0; j < np; j++) {
                    char raw[PATH_MAX], buf[PATH_MAX];
                    CFStringRef str = CFArrayGetValueAtIndex(s->paths, j);
                    if (CFStringGetFileSystemRepresentation(str, raw, sizeof(raw))) {
                        normalize_path(raw, buf, sizeof(buf));
                        if (strcmp(buf, d->path) == 0) {
                            isroot = 1;
                            break;
                        }
                    }
                }
                if (isroot && (s->flags & kFSEventStreamCreateFlagWatchRoot))
                    pending_add(s, d->path, kFSEventStreamEventFlagRootChanged);
                remove_dir_tree(s, d->path);
            } else {
                scan_dir(s, d);
            }
        }
    }
    pthread_mutex_unlock(&s->dlock);
}

/* ------------------------------------------------------------------ */
/* public API                                                          */

static FSEventStreamRef
stream_create(CFAllocatorRef allocator, FSEventStreamCallback callback,
    FSEventStreamContext *context, dev_t device, CFArrayRef pathsToWatch,
    FSEventStreamEventId sinceWhen, CFTimeInterval latency,
    FSEventStreamCreateFlags flags)
{
    if (!callback || !pathsToWatch || CFArrayGetCount(pathsToWatch) == 0)
        return NULL;

    FSEventStreamRef s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;
    s->allocator = allocator;
    s->callback = callback;
    if (context) {
        s->context = *context;
        if (s->context.retain && s->context.info)
            s->context.info = (void *)s->context.retain(s->context.info);
    }
    s->paths = CFArrayCreateCopy(NULL, pathsToWatch);
    s->sinceWhen = sinceWhen;
    s->latency = latency > 0 ? latency : 0.0;
    s->flags = flags;
    s->device = device;
    s->refcount = 1;
    s->kq = -1;
    s->pending = CFDictionaryCreateMutable(NULL, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    s->privateQueue = dispatch_queue_create("com.eden.fsevents", NULL);
    pthread_mutex_init(&s->lock, NULL);
    pthread_mutex_init(&s->dlock, NULL);
    return s;
}

FSEventStreamRef
FSEventStreamCreate(CFAllocatorRef allocator, FSEventStreamCallback callback,
    FSEventStreamContext *context, CFArrayRef pathsToWatch,
    FSEventStreamEventId sinceWhen, CFTimeInterval latency,
    FSEventStreamCreateFlags flags)
{
    return stream_create(allocator, callback, context, 0, pathsToWatch,
        sinceWhen, latency, flags);
}

static char *
mount_point_for_device(dev_t dev)
{
    struct statfs *mnt = NULL;
    int n = getmntinfo(&mnt, MNT_NOWAIT);
    for (int i = 0; i < n; i++) {
        struct stat st;
        if (stat(mnt[i].f_mntonname, &st) == 0 && st.st_dev == dev)
            return strdup(mnt[i].f_mntonname);
    }
    return NULL;
}

FSEventStreamRef
FSEventStreamCreateRelativeToDevice(CFAllocatorRef allocator,
    FSEventStreamCallback callback, FSEventStreamContext *context,
    dev_t deviceToWatch, CFArrayRef pathsToWatchRelativeToDevice,
    FSEventStreamEventId sinceWhen, CFTimeInterval latency,
    FSEventStreamCreateFlags flags)
{
    char *mount = mount_point_for_device(deviceToWatch);
    if (!mount)
        return NULL;

    CFIndex i, n = CFArrayGetCount(pathsToWatchRelativeToDevice);
    CFMutableArrayRef abs = CFArrayCreateMutable(NULL, n, &kCFTypeArrayCallBacks);
    for (i = 0; i < n; i++) {
        CFStringRef rel = CFArrayGetValueAtIndex(pathsToWatchRelativeToDevice, i);
        char buf[PATH_MAX], full[PATH_MAX];
        if (!CFStringGetFileSystemRepresentation(rel, buf, sizeof(buf)))
            continue;
        if (snprintf(full, sizeof(full), "%s%s%s", mount,
            buf[0] == '/' ? "" : "/", buf) >= (int)sizeof(full))
            continue;
        CFStringRef str = CFStringCreateWithCString(NULL, full, kCFStringEncodingUTF8);
        if (str) {
            CFArrayAppendValue(abs, str);
            CFRelease(str);
        }
    }
    free(mount);

    FSEventStreamRef s = stream_create(allocator, callback, context,
        deviceToWatch, abs, sinceWhen, latency, flags);
    CFRelease(abs);
    return s;
}

void
FSEventStreamRetain(FSEventStreamRef s)
{
    if (s)
        __sync_add_and_fetch(&s->refcount, 1);
}

void
FSEventStreamRelease(FSEventStreamRef s)
{
    if (!s)
        return;
    if (__sync_sub_and_fetch(&s->refcount, 1) > 0)
        return;

    pthread_mutex_lock(&s->dlock);
    free_dirs(s);
    if (s->kq >= 0) {
        close(s->kq);
        s->kq = -1;
    }
    pthread_mutex_unlock(&s->dlock);
    if (s->pending)
        CFRelease(s->pending);
    if (s->paths)
        CFRelease(s->paths);
    if (s->exclusionPaths)
        CFRelease(s->exclusionPaths);
    if (s->runloop)
        CFRelease(s->runloop);
    if (s->runloopMode)
        CFRelease(s->runloopMode);
    if (s->queue)
        dispatch_release(s->queue);
    if (s->privateQueue)
        dispatch_release(s->privateQueue);
    if (s->context.release && s->context.info)
        s->context.release(s->context.info);
    pthread_mutex_destroy(&s->lock);
    pthread_mutex_destroy(&s->dlock);
    free(s);
}

void
FSEventStreamScheduleWithRunLoop(FSEventStreamRef s, CFRunLoopRef runLoop,
    CFStringRef runLoopMode)
{
    if (!s || !runLoop || !runLoopMode)
        return;
    if (s->runloop)
        CFRelease(s->runloop);
    if (s->runloopMode)
        CFRelease(s->runloopMode);
    s->runloop = (CFRunLoopRef)CFRetain(runLoop);
    s->runloopMode = CFStringCreateCopy(NULL, runLoopMode);
}

void
FSEventStreamUnscheduleFromRunLoop(FSEventStreamRef s, CFRunLoopRef runLoop,
    CFStringRef runLoopMode)
{
    (void)runLoop;
    (void)runLoopMode;
    if (!s)
        return;
    if (s->runloop)
        CFRelease(s->runloop);
    s->runloop = NULL;
    if (s->runloopMode)
        CFRelease(s->runloopMode);
    s->runloopMode = NULL;
}

void
FSEventStreamSetDispatchQueue(FSEventStreamRef s, dispatch_queue_t q)
{
    if (!s)
        return;
    if (q)
        dispatch_retain(q);
    if (s->queue)
        dispatch_release(s->queue);
    s->queue = q;
    if (s->runloop) {
        CFRelease(s->runloop);
        s->runloop = NULL;
    }
    if (s->runloopMode) {
        CFRelease(s->runloopMode);
        s->runloopMode = NULL;
    }
}

Boolean
FSEventStreamStart(FSEventStreamRef s)
{
    if (!s || s->invalidated)
        return false;
    if (s->started)
        return true;

    s->kq = kqueue();
    if (s->kq < 0)
        return false;

    pthread_mutex_lock(&s->dlock);
    CFIndex i, n = CFArrayGetCount(s->paths);
    for (i = 0; i < n; i++) {
        char buf[PATH_MAX];
        CFStringRef str = CFArrayGetValueAtIndex(s->paths, i);
        if (!CFStringGetFileSystemRepresentation(str, buf, sizeof(buf)))
            continue;
        if (path_is_excluded(s, buf))
            continue;
        add_dir(s, buf, 0);
    }
    int have_dirs = s->dirs != NULL;
    if (!have_dirs) {
        close(s->kq);
        s->kq = -1;
    }
    pthread_mutex_unlock(&s->dlock);
    if (!have_dirs)
        return false;

    s->kqCancelSem = dispatch_semaphore_create(0);
    s->kqSource = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ,
        (uintptr_t)s->kq, 0, s->privateQueue);
    if (!s->kqSource) {
        if (s->kqCancelSem) {
            dispatch_release(s->kqCancelSem);
            s->kqCancelSem = NULL;
        }
        pthread_mutex_lock(&s->dlock);
        free_dirs(s);
        close(s->kq);
        s->kq = -1;
        pthread_mutex_unlock(&s->dlock);
        return false;
    }
    int kq_fd = s->kq;
    dispatch_semaphore_t cancel_sem = s->kqCancelSem;
    if (cancel_sem)
        dispatch_retain(cancel_sem);
    FSEventStreamRetain(s);
    dispatch_source_set_event_handler(s->kqSource, ^{ drain_kqueue(s); });
    dispatch_source_set_cancel_handler(s->kqSource, ^{
        close(kq_fd);
        if (cancel_sem) {
            dispatch_semaphore_signal(cancel_sem);
            dispatch_release(cancel_sem);
        }
        FSEventStreamRelease(s);
    });
    dispatch_resume(s->kqSource);

    s->started = 1;
    s->lastEventId = s->sinceWhen == kFSEventStreamEventIdSinceNow
        ? next_event_id() : s->sinceWhen;

    if (s->sinceWhen != kFSEventStreamEventIdSinceNow) {
        /* No persistent event database: the historical batch is only the
         * HistoryDone sentinel. */
        pending_add(s, "/", kFSEventStreamEventFlagHistoryDone);
    }
    return true;
}

void
FSEventStreamStop(FSEventStreamRef s)
{
    if (!s || !s->started)
        return;
    s->started = 0;
    pthread_mutex_lock(&s->dlock);
    free_dirs(s);
    s->kq = -1;
    pthread_mutex_unlock(&s->dlock);
    if (s->kqSource) {
        dispatch_source_cancel(s->kqSource);
        dispatch_release(s->kqSource);
        s->kqSource = NULL;
    }
    if (s->kqCancelSem) {
        dispatch_semaphore_wait(s->kqCancelSem,
            dispatch_time(DISPATCH_TIME_NOW, 2LL * NSEC_PER_SEC));
        dispatch_release(s->kqCancelSem);
        s->kqCancelSem = NULL;
    }
}

void
FSEventStreamInvalidate(FSEventStreamRef s)
{
    if (!s || s->invalidated)
        return;
    FSEventStreamStop(s);
    if (s->runloop) {
        CFRelease(s->runloop);
        s->runloop = NULL;
    }
    if (s->runloopMode) {
        CFRelease(s->runloopMode);
        s->runloopMode = NULL;
    }
    if (s->queue) {
        dispatch_release(s->queue);
        s->queue = NULL;
    }
    s->invalidated = 1;
}

void
FSEventStreamFlushAsync(FSEventStreamRef s)
{
    if (!s || !s->started)
        return;
    dispatch_async(s->privateQueue, ^{
        drain_kqueue(s);
        queue_delivery(s);
    });
}

void
FSEventStreamFlushSync(FSEventStreamRef s)
{
    if (!s || !s->started)
        return;
    dispatch_sync(s->privateQueue, ^{ drain_kqueue(s); });
    if (s->queue)
        dispatch_sync(s->queue, ^{ deliver(s->queue, s); });
    else
        deliver(s->privateQueue, s);
}

FSEventStreamEventId
FSEventStreamGetLatestEventId(ConstFSEventStreamRef s)
{
    return s ? s->lastEventId : 0;
}

dev_t
FSEventStreamGetDeviceBeingWatched(ConstFSEventStreamRef s)
{
    return s ? s->device : 0;
}

CFArrayRef
FSEventStreamCopyPathsBeingWatched(ConstFSEventStreamRef s)
{
    return s ? CFArrayCreateCopy(NULL, s->paths) : NULL;
}

void
FSEventStreamSetExclusionPaths(FSEventStreamRef s, CFArrayRef pathsToExclude)
{
    if (!s)
        return;
    if (s->exclusionPaths)
        CFRelease(s->exclusionPaths);
    s->exclusionPaths = pathsToExclude ? CFArrayCreateCopy(NULL, pathsToExclude) : NULL;
}

CFStringRef
FSEventStreamCopyDescription(ConstFSEventStreamRef s)
{
    if (!s)
        return NULL;
    return CFStringCreateWithFormat(NULL, NULL,
        CFSTR("<FSEventStream %p>{paths = %@, latency = %g, flags = 0x%x}"),
        s, s->paths, s->latency, s->flags);
}

void
FSEventStreamShow(ConstFSEventStreamRef s)
{
    CFStringRef desc = FSEventStreamCopyDescription(s);
    if (!desc)
        return;
    char buf[1024];
    if (CFStringGetCString(desc, buf, sizeof(buf), kCFStringEncodingUTF8))
        fprintf(stderr, "%s\n", buf);
    CFRelease(desc);
}

FSEventStreamEventId
FSEventsGetCurrentEventId(void)
{
    return (FSEventStreamEventId)g_fs_event_id;
}

CFUUIDRef
FSEventsCopyUUIDForDevice(dev_t dev)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static CFMutableDictionaryRef uuids;
    CFUUIDRef result = NULL;

    pthread_mutex_lock(&lock);
    if (!uuids)
        uuids = CFDictionaryCreateMutable(NULL, 0,
            &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFNumberRef key = CFNumberCreate(NULL, kCFNumberLongLongType, &(int64_t){ (int64_t)dev });
    if (key) {
        result = (CFUUIDRef)CFDictionaryGetValue(uuids, key);
        if (!result) {
            result = CFUUIDCreate(NULL);
            CFDictionarySetValue(uuids, key, result);
            CFRelease(result);
        }
        CFRetain(result);
        CFRelease(key);
    }
    pthread_mutex_unlock(&lock);
    return result;
}

FSEventStreamEventId
FSEventsGetLastEventIdForDeviceBeforeTime(dev_t dev, CFAbsoluteTime time)
{
    /* No persistent history database: the only conservative answer is the
     * current event id (no earlier events can be replayed). */
    (void)dev;
    (void)time;
    return FSEventsGetCurrentEventId();
}

int
FSEventsPurgeEventsForDeviceUpToEventId(dev_t dev, FSEventStreamEventId eventId)
{
    static int logged;
    (void)dev;
    (void)eventId;
    if (!logged) {
        logged = 1;
        fprintf(stderr, "[EDEN-UNIMPL] fsevents has no persistent event database; "
            "FSEventsPurgeEventsForDeviceUpToEventId is a no-op\n");
    }
    return 0;
}
