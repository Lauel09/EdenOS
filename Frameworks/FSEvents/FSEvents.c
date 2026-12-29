/* SPDX-License-Identifier: MPL-2.0 */
/*
 * FSEvents.c - Thin FSEvents.framework client for EdenOS.
 *
 * Connects to /usr/libexec/fseventsd over /var/run/fseventsd.sock.
 * Holds at most 1 UNIX socket FD per active FSEventStream (zero per-file
 * kqueue descriptors, zero volume-unmount blocking).
 */

#include "FSEvents.h"
#include "../../CoreServices/fseventsd/fseventsd_proto.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <CoreFoundation/CoreFoundation.h>

#ifdef HOST_FSEVENTS_TEST
#include <dirent.h>
#include <sys/event.h>
#endif

static const char *
fsed_sock_path(void)
{
    const char *env = getenv("FSEVENTSD_SOCK");
    return (env && env[0]) ? env : FSED_SOCK_PATH_DEFAULT;
}

static int
write_all(int fd, const void *buf, size_t len)
{
    const uint8_t *p = (const uint8_t *)buf;
    while (len > 0) {
        ssize_t w = write(fd, p, len);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (w == 0)
            return -1;
        p += (size_t)w;
        len -= (size_t)w;
    }
    return 0;
}

static int
read_all(int fd, void *buf, size_t len)
{
    uint8_t *p = (uint8_t *)buf;
    while (len > 0) {
        ssize_t r = read(fd, p, len);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (r == 0)
            return -1;
        p += (size_t)r;
        len -= (size_t)r;
    }
    return 0;
}

static int
connect_daemon(void)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
    struct sockaddr_un sun;
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    snprintf(sun.sun_path, sizeof(sun.sun_path), "%s", fsed_sock_path());
    if (connect(fd, (struct sockaddr *)&sun, sizeof(sun)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static int
send_frame(int fd, uint16_t type, uint32_t seq, const void *payload, uint32_t len)
{
    fsed_hdr_t hdr;
    hdr.magic   = FSED_MAGIC;
    hdr.type    = type;
    hdr.version = FSED_VERSION;
    hdr.length  = len;
    hdr.seq     = seq;
    if (write_all(fd, &hdr, sizeof(hdr)) != 0)
        return -1;
    if (len > 0 && payload) {
        if (write_all(fd, payload, len) != 0)
            return -1;
    }
    return 0;
}

static int
recv_frame(int fd, fsed_hdr_t *hdr_out, uint8_t **payload_out)
{
    if (read_all(fd, hdr_out, sizeof(*hdr_out)) != 0)
        return -1;
    if (hdr_out->magic != FSED_MAGIC || hdr_out->length > FSED_MAX_PAYLOAD)
        return -1;
    *payload_out = NULL;
    if (hdr_out->length > 0) {
        uint8_t *buf = malloc(hdr_out->length);
        if (!buf)
            return -1;
        if (read_all(fd, buf, hdr_out->length) != 0) {
            free(buf);
            return -1;
        }
        *payload_out = buf;
    }
    return 0;
}

/* =========================================================================
 * Stream Structure & Delivery
 * ========================================================================= */

typedef struct fse_batch {
    size_t                   count;
    char                   **paths;
    FSEventStreamEventFlags *flags;
    FSEventStreamEventId    *ids;
    uint64_t                *file_ids;
    struct fse_batch        *next;
} fse_batch_t;

#ifdef HOST_FSEVENTS_TEST
typedef struct host_dir {
    char *path;
    int fd;
    int is_file;
    uint64_t ino;
    CFMutableDictionaryRef snapshot;
    struct host_dir *next;
} host_dir_t;
#endif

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

    int sock_fd;
    dispatch_source_t readSource;
    dispatch_semaphore_t cancelSem;
    dispatch_queue_t queue;
    dispatch_queue_t privateQueue;
    CFRunLoopRef runloop;
    CFStringRef runloopMode;
    CFRunLoopSourceRef runloopSource;

    uint32_t nextSeq;
    pthread_mutex_t pending_lock;
    fse_batch_t *pending_head;
    fse_batch_t *pending_tail;
    int refcount;
    int started;
    int invalidated;
    FSEventStreamEventId lastEventId;

#ifdef HOST_FSEVENTS_TEST
    int host_fallback;
    int host_kq;
    host_dir_t *host_dirs;
    pthread_mutex_t host_lock;
#endif
};

static void
batch_free(fse_batch_t *b)
{
    if (!b)
        return;
    for (size_t i = 0; i < b->count; i++)
        free(b->paths[i]);
    free(b->paths);
    free(b->flags);
    free(b->ids);
    free(b->file_ids);
    free(b);
}

static void
fse_runloop_source_perform(void *info)
{
    (void)info;
}

static int
stream_is_started(FSEventStreamRef s)
{
    return __atomic_load_n(&s->started, __ATOMIC_ACQUIRE) != 0;
}

static void
stream_set_started(FSEventStreamRef s, int started)
{
    __atomic_store_n(&s->started, started, __ATOMIC_RELEASE);
}

static void
pending_push(FSEventStreamRef s, fse_batch_t *b)
{
    b->next = NULL;
    pthread_mutex_lock(&s->pending_lock);
    if (s->pending_tail)
        s->pending_tail->next = b;
    else
        s->pending_head = b;
    s->pending_tail = b;
    pthread_mutex_unlock(&s->pending_lock);
}

static fse_batch_t *
pending_pop(FSEventStreamRef s)
{
    pthread_mutex_lock(&s->pending_lock);
    fse_batch_t *b = s->pending_head;
    if (b) {
        s->pending_head = b->next;
        if (!s->pending_head)
            s->pending_tail = NULL;
        b->next = NULL;
    }
    pthread_mutex_unlock(&s->pending_lock);
    return b;
}

static fse_batch_t *
pending_take_all(FSEventStreamRef s)
{
    pthread_mutex_lock(&s->pending_lock);
    fse_batch_t *b = s->pending_head;
    s->pending_head = NULL;
    s->pending_tail = NULL;
    pthread_mutex_unlock(&s->pending_lock);
    return b;
}

static _Thread_local FSEventStreamRef tls_in_callback;

static void
invoke_callback(FSEventStreamRef s, fse_batch_t *b)
{
    if (!s || !b || b->count == 0 || s->invalidated || !stream_is_started(s)) {
        batch_free(b);
        return;
    }

    int usetypes = (s->flags & kFSEventStreamCreateFlagUseCFTypes) != 0;
    int extdata  = usetypes && ((s->flags & kFSEventStreamCreateFlagUseExtendedData) != 0);

    for (size_t i = 0; i < b->count; i++) {
        if (b->ids[i] != 0 &&
            (s->lastEventId == kFSEventStreamEventIdSinceNow || b->ids[i] > s->lastEventId))
            s->lastEventId = b->ids[i];
    }

    if (usetypes) {
        CFMutableArrayRef cfpaths = CFArrayCreateMutable(NULL, (CFIndex)b->count,
                                                         &kCFTypeArrayCallBacks);
        for (size_t i = 0; i < b->count; i++) {
            CFStringRef pstr = CFStringCreateWithCString(NULL, b->paths[i],
                                                         kCFStringEncodingUTF8);
            if (!pstr)
                pstr = CFSTR("");
            if (extdata) {
                CFMutableDictionaryRef dict = CFDictionaryCreateMutable(NULL, 0,
                    &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
                CFDictionarySetValue(dict, kFSEventStreamEventExtendedDataPathKey, pstr);
                if (b->file_ids[i] != 0) {
                    int64_t fid = (int64_t)b->file_ids[i];
                    CFNumberRef num = CFNumberCreate(NULL, kCFNumberSInt64Type, &fid);
                    if (num) {
                        CFDictionarySetValue(dict, kFSEventStreamEventExtendedFileIDKey, num);
                        CFRelease(num);
                    }
                }
                CFArrayAppendValue(cfpaths, dict);
                CFRelease(dict);
            } else {
                CFArrayAppendValue(cfpaths, pstr);
            }
            CFRelease(pstr);
        }
        FSEventStreamRef prev_cb = tls_in_callback;
        tls_in_callback = s;
        s->callback(s, s->context.info, b->count, (void *)cfpaths, b->flags, b->ids);
        tls_in_callback = prev_cb;
        CFRelease(cfpaths);
    } else {
        FSEventStreamRef prev_cb = tls_in_callback;
        tls_in_callback = s;
        s->callback(s, s->context.info, b->count, (void *)b->paths, b->flags, b->ids);
        tls_in_callback = prev_cb;
    }

    batch_free(b);
}

static void
pending_drain(FSEventStreamRef s)
{
    fse_batch_t *b = pending_take_all(s);
    while (b) {
        fse_batch_t *next = b->next;
        invoke_callback(s, b);
        b = next;
    }
}

static void
dispatch_batch(FSEventStreamRef s, fse_batch_t *b)
{
    if (!b || b->count == 0) {
        batch_free(b);
        return;
    }

    if (s->queue) {
        /* FlushSync only pushes daemon events to the target; callbacks run there. */
        FSEventStreamRetain(s);
        dispatch_async(s->queue, ^{
            invoke_callback(s, b);
            FSEventStreamRelease(s);
        });
    } else if (s->runloop && s->runloopMode) {
        pending_push(s, b);
        CFRunLoopRef rl = (CFRunLoopRef)CFRetain(s->runloop);
        CFStringRef mode = CFStringCreateCopy(NULL, s->runloopMode);
        FSEventStreamRetain(s);
        CFRunLoopPerformBlock(rl, mode, ^{
            invoke_callback(s, pending_pop(s));
            FSEventStreamRelease(s);
        });
        CFRunLoopWakeUp(rl);
        CFRelease(mode);
        CFRelease(rl);
    } else {
        invoke_callback(s, b);
    }
}

static fse_batch_t *
decode_event_batch(const uint8_t *payload, uint32_t len)
{
    if (len < sizeof(fsed_event_batch_hdr_t))
        return NULL;
    fsed_event_batch_hdr_t bh;
    memcpy(&bh, payload, sizeof(bh));
    if (bh.count == 0)
        return NULL;

    fse_batch_t *b = calloc(1, sizeof(*b));
    if (!b)
        return NULL;
    b->paths    = calloc(bh.count, sizeof(char *));
    b->flags    = calloc(bh.count, sizeof(FSEventStreamEventFlags));
    b->ids      = calloc(bh.count, sizeof(FSEventStreamEventId));
    b->file_ids = calloc(bh.count, sizeof(uint64_t));
    if (!b->paths || !b->flags || !b->ids || !b->file_ids) {
        batch_free(b);
        return NULL;
    }

    size_t off = sizeof(bh);
    for (uint32_t i = 0; i < bh.count; i++) {
        if (off + sizeof(fsed_event_rec_t) > len)
            break;
        fsed_event_rec_t rec;
        memcpy(&rec, payload + off, sizeof(rec));
        off += sizeof(rec);
        if (off + rec.path_len > len)
            break;

        char *p = malloc((size_t)rec.path_len + 1);
        if (!p)
            break;
        memcpy(p, payload + off, rec.path_len);
        p[rec.path_len] = '\0';
        off += rec.path_len;

        size_t idx = b->count++;
        b->paths[idx]    = p;
        b->flags[idx]    = rec.flags;
        b->ids[idx]      = rec.event_id;
        b->file_ids[idx] = rec.file_id;
    }

    if (b->count == 0) {
        batch_free(b);
        return NULL;
    }
    return b;
}

static void
drain_daemon_socket(FSEventStreamRef s, int wait_for_flush, uint32_t flush_seq)
{
    while (s->sock_fd >= 0) {
        if (!wait_for_flush) {
            /* Check if bytes are available without blocking */
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(s->sock_fd, &rfds);
            struct timeval tv = { 0, 0 };
            if (select(s->sock_fd + 1, &rfds, NULL, NULL, &tv) <= 0)
                break;
        }

        fsed_hdr_t hdr;
        uint8_t *payload = NULL;
        if (recv_frame(s->sock_fd, &hdr, &payload) != 0)
            break;

        if (hdr.type == FSED_MSG_EVENT_BATCH && payload) {
            fse_batch_t *b = decode_event_batch(payload, hdr.length);
            free(payload);
            if (b)
                dispatch_batch(s, b);
        } else if (hdr.type == FSED_RESP_FLUSHED) {
            if (payload && hdr.length >= sizeof(fsed_event_id_resp_t)) {
                fsed_event_id_resp_t resp;
                memcpy(&resp, payload, sizeof(resp));
                if (s->lastEventId == kFSEventStreamEventIdSinceNow ||
                    resp.event_id > s->lastEventId)
                    s->lastEventId = resp.event_id;
            }
            free(payload);
            if (wait_for_flush && hdr.seq == flush_seq)
                break;
        } else {
            free(payload);
        }
    }
}

/* =========================================================================
 * macOS Host-Only Fallback (ONLY compiled under -DHOST_FSEVENTS_TEST when
 * /var/run/fseventsd.sock is absent on a macOS host running unit probes).
 * Never compiled into EdenOS FSEvents.framework!
 * ========================================================================= */
#ifdef HOST_FSEVENTS_TEST
static uint64_t g_host_ev_id = 1;

typedef struct {
    uint64_t ino;
    int64_t  mtime;
    int64_t  size;
    uint32_t mode;
} host_entry_t;

static CFMutableDictionaryRef
host_snapshot_dir(const char *path)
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
        host_entry_t info = {
            .ino   = (uint64_t)st.st_ino,
            .mtime = (int64_t)st.st_mtimespec.tv_sec * 1000000000LL + st.st_mtimespec.tv_nsec,
            .size  = (int64_t)st.st_size,
            .mode  = (uint32_t)st.st_mode
        };
        CFStringRef k = CFStringCreateWithCString(NULL, de->d_name, kCFStringEncodingUTF8);
        CFDataRef v = CFDataCreate(NULL, (const UInt8 *)&info, sizeof(info));
        if (k && v) CFDictionarySetValue(dict, k, v);
        if (k) CFRelease(k);
        if (v) CFRelease(v);
    }
    closedir(d);
    return dict;
}

static void
host_add_node(FSEventStreamRef s, const char *path, int is_file)
{
    int oflags = O_EVTONLY | O_CLOEXEC | (is_file ? 0 : O_DIRECTORY);
    int fd = open(path, oflags);
    if (fd < 0)
        return;
    struct stat st;
    if (fstat(fd, &st) != 0) {
        close(fd);
        return;
    }
    host_dir_t *d = calloc(1, sizeof(*d));
    if (!d) {
        close(fd);
        return;
    }
    d->path = strdup(path);
    d->fd = fd;
    d->is_file = is_file;
    d->ino = (uint64_t)st.st_ino;
    d->snapshot = is_file ? NULL : host_snapshot_dir(path);
    d->next = s->host_dirs;
    s->host_dirs = d;

    struct kevent ev;
    EV_SET(&ev, (uintptr_t)fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
           NOTE_WRITE | NOTE_EXTEND | NOTE_ATTRIB | NOTE_DELETE | NOTE_RENAME | NOTE_LINK,
           0, d);
    kevent(s->host_kq, &ev, 1, NULL, 0, NULL);

    if (!is_file) {
        DIR *dir = opendir(path);
        if (dir) {
            struct dirent *de;
            while ((de = readdir(dir)) != NULL) {
                if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                    continue;
                char full[PATH_MAX];
                struct stat cst;
                if (snprintf(full, sizeof(full), "%s/%s", path, de->d_name) >= (int)sizeof(full))
                    continue;
                if (lstat(full, &cst) == 0) {
                    if (S_ISDIR(cst.st_mode)) host_add_node(s, full, 0);
                    else if (S_ISREG(cst.st_mode)) host_add_node(s, full, 1);
                }
            }
            closedir(dir);
        }
    }
}

static void
host_free_dirs(FSEventStreamRef s)
{
    host_dir_t *d = s->host_dirs;
    while (d) {
        host_dir_t *nx = d->next;
        if (d->fd >= 0) close(d->fd);
        if (d->snapshot) CFRelease(d->snapshot);
        free(d->path);
        free(d);
        d = nx;
    }
    s->host_dirs = NULL;
}

static void
host_emit_one(FSEventStreamRef s, const char *path, FSEventStreamEventFlags fl,
              uint64_t ino)
{
    fse_batch_t *b = calloc(1, sizeof(*b));
    if (!b) return;
    b->count    = 1;
    b->paths    = calloc(1, sizeof(char *));
    b->flags    = calloc(1, sizeof(FSEventStreamEventFlags));
    b->ids      = calloc(1, sizeof(FSEventStreamEventId));
    b->file_ids = calloc(1, sizeof(uint64_t));
    b->paths[0]    = strdup(path);
    b->flags[0]    = fl;
    b->ids[0]      = __sync_add_and_fetch(&g_host_ev_id, 1);
    b->file_ids[0] = ino;
    dispatch_batch(s, b);
}

static void
host_drain_kqueue(FSEventStreamRef s)
{
    struct kevent evs[64];
    pthread_mutex_lock(&s->host_lock);
    while (s->host_kq >= 0) {
        struct timespec zero = { 0, 0 };
        int n = kevent(s->host_kq, NULL, 0, evs, 64, &zero);
        if (n <= 0) break;
        for (int i = 0; i < n; i++) {
            host_dir_t *d = (host_dir_t *)evs[i].udata;
            if (!d) continue;
            if (d->is_file) {
                uint32_t fl = kFSEventStreamEventFlagItemIsFile;
                if (evs[i].fflags & NOTE_RENAME) fl |= kFSEventStreamEventFlagItemRenamed;
                else if (evs[i].fflags & NOTE_DELETE) fl |= kFSEventStreamEventFlagItemRemoved;
                if (evs[i].fflags & (NOTE_WRITE | NOTE_EXTEND)) fl |= kFSEventStreamEventFlagItemModified;
                if (evs[i].fflags & (NOTE_ATTRIB | NOTE_LINK)) fl |= kFSEventStreamEventFlagItemInodeMetaMod;
                host_emit_one(s, d->path, fl, d->ino);
                continue;
            }
            CFMutableDictionaryRef cur = host_snapshot_dir(d->path);
            CFMutableDictionaryRef old = d->snapshot;
            CFIndex nc = CFDictionaryGetCount(cur);
            if (nc > 0) {
                const void **ks = calloc((size_t)nc, sizeof(void *));
                const void **vs = calloc((size_t)nc, sizeof(void *));
                CFDictionaryGetKeysAndValues(cur, ks, vs);
                for (CFIndex j = 0; j < nc; j++) {
                    char name[PATH_MAX], full[PATH_MAX];
                    if (!CFStringGetCString((CFStringRef)ks[j], name, sizeof(name), kCFStringEncodingUTF8))
                        continue;
                    snprintf(full, sizeof(full), "%s/%s", d->path, name);
                    host_entry_t ni;
                    memcpy(&ni, CFDataGetBytePtr((CFDataRef)vs[j]), sizeof(ni));
                    uint32_t tfl = S_ISDIR(ni.mode) ? kFSEventStreamEventFlagItemIsDir
                                                    : kFSEventStreamEventFlagItemIsFile;
                    CFDataRef ov = old ? (CFDataRef)CFDictionaryGetValue(old, ks[j]) : NULL;
                    if (!ov) {
                        /* Check if same inode existed under a different name -> rename */
                        int renamed = 0;
                        if (old) {
                            CFIndex no = CFDictionaryGetCount(old);
                            const void **oks = calloc((size_t)no, sizeof(void *));
                            const void **ovs = calloc((size_t)no, sizeof(void *));
                            CFDictionaryGetKeysAndValues(old, oks, ovs);
                            for (CFIndex k = 0; k < no; k++) {
                                host_entry_t oi;
                                memcpy(&oi, CFDataGetBytePtr((CFDataRef)ovs[k]), sizeof(oi));
                                if (oi.ino == ni.ino && !CFDictionaryContainsKey(cur, oks[k])) {
                                    renamed = 1;
                                    break;
                                }
                            }
                            free(oks); free(ovs);
                        }
                        host_emit_one(s, full,
                            tfl | (renamed ? kFSEventStreamEventFlagItemRenamed : kFSEventStreamEventFlagItemCreated),
                            ni.ino);
                        host_add_node(s, full, S_ISDIR(ni.mode) ? 0 : 1);
                    }
                }
                free(ks); free(vs);
            }
            if (old) CFRelease(old);
            d->snapshot = cur;
        }
    }
    pthread_mutex_unlock(&s->host_lock);
}
#endif

/* =========================================================================
 * Public FSEvents.framework API
 * ========================================================================= */

static FSEventStreamRef
stream_create(CFAllocatorRef allocator, FSEventStreamCallback callback,
              FSEventStreamContext *context, dev_t device,
              CFArrayRef pathsToWatch, FSEventStreamEventId sinceWhen,
              CFTimeInterval latency, FSEventStreamCreateFlags flags)
{
    if (!callback || !pathsToWatch || CFArrayGetCount(pathsToWatch) == 0)
        return NULL;

    FSEventStreamRef s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;
    s->allocator = allocator;
    s->callback  = callback;
    if (context) {
        s->context = *context;
        if (s->context.retain && s->context.info)
            s->context.info = (void *)s->context.retain(s->context.info);
    }
    s->paths        = CFArrayCreateCopy(NULL, pathsToWatch);
    s->sinceWhen    = sinceWhen;
    s->lastEventId  = sinceWhen;
    s->latency      = latency > 0.0 ? latency : 0.0;
    s->flags        = flags;
    s->device       = device;
    s->sock_fd      = -1;
    s->refcount     = 1;
    s->privateQueue = dispatch_queue_create("com.eden.fsevents.client", DISPATCH_QUEUE_SERIAL);
    pthread_mutex_init(&s->pending_lock, NULL);
#ifdef HOST_FSEVENTS_TEST
    s->host_kq      = -1;
    pthread_mutex_init(&s->host_lock, NULL);
#endif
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
        if ((dev_t)mnt[i].f_fsid.val[0] == dev)
            return strdup(mnt[i].f_mntonname);
    }
    for (int i = 0; i < n; i++) {
        struct stat st;
        if (stat(mnt[i].f_mntonname, &st) == 0 && st.st_dev == dev)
            return strdup(mnt[i].f_mntonname);
    }
    return NULL;
}

FSEventStreamRef
FSEventStreamCreateRelativeToDevice(CFAllocatorRef allocator,
                                    FSEventStreamCallback callback,
                                    FSEventStreamContext *context,
                                    dev_t deviceToWatch,
                                    CFArrayRef pathsToWatchRelativeToDevice,
                                    FSEventStreamEventId sinceWhen,
                                    CFTimeInterval latency,
                                    FSEventStreamCreateFlags flags)
{
    char *mount = mount_point_for_device(deviceToWatch);
    if (!mount)
        return NULL;

    CFIndex n = CFArrayGetCount(pathsToWatchRelativeToDevice);
    CFMutableArrayRef abs = CFArrayCreateMutable(NULL, n, &kCFTypeArrayCallBacks);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef rel = (CFStringRef)CFArrayGetValueAtIndex(pathsToWatchRelativeToDevice, i);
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

    if (s->sock_fd >= 0) {
        close(s->sock_fd);
        s->sock_fd = -1;
    }
#ifdef HOST_FSEVENTS_TEST
    pthread_mutex_lock(&s->host_lock);
    host_free_dirs(s);
    if (s->host_kq >= 0) {
        close(s->host_kq);
        s->host_kq = -1;
    }
    pthread_mutex_unlock(&s->host_lock);
    pthread_mutex_destroy(&s->host_lock);
#endif
    if (s->runloopSource) {
        if (s->runloop && s->runloopMode)
            CFRunLoopRemoveSource(s->runloop, s->runloopSource, s->runloopMode);
        CFRunLoopSourceInvalidate(s->runloopSource);
        CFRelease(s->runloopSource);
        s->runloopSource = NULL;
    }
    if (s->paths)          CFRelease(s->paths);
    if (s->exclusionPaths) CFRelease(s->exclusionPaths);
    if (s->runloop)        CFRelease(s->runloop);
    if (s->runloopMode)    CFRelease(s->runloopMode);
    if (s->queue)          dispatch_release(s->queue);
    if (s->privateQueue)   dispatch_release(s->privateQueue);
    fse_batch_t *b;
    while ((b = pending_pop(s)) != NULL)
        batch_free(b);
    pthread_mutex_destroy(&s->pending_lock);
    if (s->context.release && s->context.info)
        s->context.release(s->context.info);
    free(s);
}

void
FSEventStreamScheduleWithRunLoop(FSEventStreamRef s, CFRunLoopRef runLoop,
                                 CFStringRef runLoopMode)
{
    if (!s || !runLoop || !runLoopMode || s->invalidated)
        return;
    if (s->runloop && s->runloopMode && s->runloopSource)
        CFRunLoopRemoveSource(s->runloop, s->runloopSource, s->runloopMode);
    if (s->runloop)     CFRelease(s->runloop);
    if (s->runloopMode) CFRelease(s->runloopMode);
    s->runloop     = (CFRunLoopRef)CFRetain(runLoop);
    s->runloopMode = CFStringCreateCopy(NULL, runLoopMode);
    if (!s->runloopSource) {
        CFRunLoopSourceContext src_ctx;
        memset(&src_ctx, 0, sizeof(src_ctx));
        src_ctx.version = 0;
        src_ctx.info    = s;
        src_ctx.perform = fse_runloop_source_perform;
        s->runloopSource = CFRunLoopSourceCreate(s->allocator, 0, &src_ctx);
    }
    if (s->runloopSource)
        CFRunLoopAddSource(s->runloop, s->runloopSource, s->runloopMode);
}

void
FSEventStreamUnscheduleFromRunLoop(FSEventStreamRef s, CFRunLoopRef runLoop,
                                   CFStringRef runLoopMode)
{
    if (!s)
        return;
    if (s->runloopSource) {
        if (runLoop && runLoopMode)
            CFRunLoopRemoveSource(runLoop, s->runloopSource, runLoopMode);
        if (s->runloop && s->runloopMode)
            CFRunLoopRemoveSource(s->runloop, s->runloopSource, s->runloopMode);
    }
    if (s->runloop)     CFRelease(s->runloop);
    if (s->runloopMode) CFRelease(s->runloopMode);
    s->runloop     = NULL;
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
    if (s->runloop && s->runloopMode && s->runloopSource)
        CFRunLoopRemoveSource(s->runloop, s->runloopSource, s->runloopMode);
    if (s->runloop) {
        CFRelease(s->runloop);
        s->runloop = NULL;
    }
    if (s->runloopMode) {
        CFRelease(s->runloopMode);
        s->runloopMode = NULL;
    }
}

static uint8_t *
build_subscribe_payload(FSEventStreamRef s, uint32_t *out_len)
{
    CFIndex np = s->paths ? CFArrayGetCount(s->paths) : 0;
    CFIndex ne = s->exclusionPaths ? CFArrayGetCount(s->exclusionPaths) : 0;

    size_t cap = sizeof(fsed_subscribe_req_t) + (size_t)(np + ne) * 256 + 64;
    uint8_t *buf = malloc(cap);
    if (!buf)
        return NULL;

    fsed_subscribe_req_t req;
    memset(&req, 0, sizeof(req));
    req.since_when     = s->sinceWhen;
    req.create_flags   = s->flags;
    req.latency_ms     = (uint32_t)(s->latency * 1000.0);
    req.device         = (int32_t)s->device;
    req.client_pid     = (int32_t)getpid();
    req.num_paths      = 0;
    req.num_exclusions = 0;

    size_t off = sizeof(req);
    for (int pass = 0; pass < 2; pass++) {
        CFArrayRef arr = (pass == 0) ? s->paths : s->exclusionPaths;
        CFIndex n = arr ? CFArrayGetCount(arr) : 0;
        for (CFIndex i = 0; i < n; i++) {
            char pbuf[PATH_MAX];
            CFStringRef str = (CFStringRef)CFArrayGetValueAtIndex(arr, i);
            if (!CFStringGetFileSystemRepresentation(str, pbuf, sizeof(pbuf)))
                continue;
            uint16_t plen = (uint16_t)strlen(pbuf);
            if (off + sizeof(plen) + plen > cap) {
                cap = (off + sizeof(plen) + plen) * 2;
                uint8_t *nb = realloc(buf, cap);
                if (!nb) {
                    free(buf);
                    return NULL;
                }
                buf = nb;
            }
            memcpy(buf + off, &plen, sizeof(plen));
            off += sizeof(plen);
            memcpy(buf + off, pbuf, plen);
            off += plen;
            if (pass == 0) req.num_paths++;
            else req.num_exclusions++;
        }
    }

    memcpy(buf, &req, sizeof(req));
    *out_len = (uint32_t)off;
    return buf;
}

Boolean
FSEventStreamStart(FSEventStreamRef s)
{
    if (!s || s->invalidated)
        return false;
    if (stream_is_started(s))
        return true;

    int fd = connect_daemon();
    if (fd < 0) {
#ifdef HOST_FSEVENTS_TEST
        /* Host-only fallback when running macOS host test without EdenOS fseventsd */
        s->host_kq = kqueue();
        if (s->host_kq < 0)
            return false;
        pthread_mutex_lock(&s->host_lock);
        CFIndex n = CFArrayGetCount(s->paths);
        for (CFIndex i = 0; i < n; i++) {
            char pbuf[PATH_MAX];
            CFStringRef str = (CFStringRef)CFArrayGetValueAtIndex(s->paths, i);
            if (CFStringGetFileSystemRepresentation(str, pbuf, sizeof(pbuf)))
                host_add_node(s, pbuf, 0);
        }
        pthread_mutex_unlock(&s->host_lock);
        s->host_fallback = 1;
        s->cancelSem = dispatch_semaphore_create(0);
        s->readSource = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ,
            (uintptr_t)s->host_kq, 0, s->privateQueue);
        int kq_fd = s->host_kq;
        dispatch_semaphore_t csem = s->cancelSem;
        if (csem) dispatch_retain(csem);
        FSEventStreamRetain(s);
        dispatch_source_set_event_handler(s->readSource, ^{ host_drain_kqueue(s); });
        dispatch_source_set_cancel_handler(s->readSource, ^{
            close(kq_fd);
            if (csem) { dispatch_semaphore_signal(csem); dispatch_release(csem); }
            FSEventStreamRelease(s);
        });
        dispatch_resume(s->readSource);
        stream_set_started(s, 1);
        return true;
#else
        return false;
#endif
    }

    uint32_t plen = 0;
    uint8_t *payload = build_subscribe_payload(s, &plen);
    if (!payload) {
        close(fd);
        return false;
    }

    uint32_t seq = ++s->nextSeq;
    int rc = send_frame(fd, FSED_REQ_SUBSCRIBE, seq, payload, plen);
    free(payload);
    if (rc != 0) {
        close(fd);
        return false;
    }

    fsed_hdr_t resp_hdr;
    uint8_t *resp_payload = NULL;
    if (recv_frame(fd, &resp_hdr, &resp_payload) != 0 ||
        resp_hdr.type != FSED_RESP_SUBSCRIBED) {
        free(resp_payload);
        close(fd);
        return false;
    }
    if (resp_payload && resp_hdr.length >= sizeof(fsed_event_id_resp_t)) {
        fsed_event_id_resp_t r;
        memcpy(&r, resp_payload, sizeof(r));
        s->lastEventId = (s->sinceWhen == kFSEventStreamEventIdSinceNow)
            ? r.event_id : s->sinceWhen;
    }
    free(resp_payload);

    s->sock_fd   = fd;
    s->cancelSem = dispatch_semaphore_create(0);
    s->readSource = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ,
        (uintptr_t)s->sock_fd, 0, s->privateQueue);
    if (!s->readSource) {
        if (s->cancelSem) {
            dispatch_release(s->cancelSem);
            s->cancelSem = NULL;
        }
        close(s->sock_fd);
        s->sock_fd = -1;
        return false;
    }

    int sock_fd = s->sock_fd;
    dispatch_semaphore_t csem = s->cancelSem;
    if (csem)
        dispatch_retain(csem);
    FSEventStreamRetain(s);
    dispatch_source_set_event_handler(s->readSource, ^{
        drain_daemon_socket(s, 0, 0);
    });
    dispatch_source_set_cancel_handler(s->readSource, ^{
        close(sock_fd);
        if (csem) {
            dispatch_semaphore_signal(csem);
            dispatch_release(csem);
        }
        FSEventStreamRelease(s);
    });
    dispatch_resume(s->readSource);

    stream_set_started(s, 1);
    return true;
}

void
FSEventStreamStop(FSEventStreamRef s)
{
    if (!s || !stream_is_started(s))
        return;
    stream_set_started(s, 0);

#ifdef HOST_FSEVENTS_TEST
    if (s->host_fallback) {
        pthread_mutex_lock(&s->host_lock);
        host_free_dirs(s);
        s->host_kq = -1;
        pthread_mutex_unlock(&s->host_lock);
        s->host_fallback = 0;
    }
#endif
    s->sock_fd = -1;
    if (s->readSource) {
        dispatch_source_cancel(s->readSource);
        dispatch_release(s->readSource);
        s->readSource = NULL;
    }
    if (s->cancelSem) {
        dispatch_semaphore_wait(s->cancelSem,
            dispatch_time(DISPATCH_TIME_NOW, 2LL * NSEC_PER_SEC));
        dispatch_release(s->cancelSem);
        s->cancelSem = NULL;
    }
}

void
FSEventStreamInvalidate(FSEventStreamRef s)
{
    if (!s || s->invalidated)
        return;
    FSEventStreamStop(s);
    if (s->runloopSource) {
        if (s->runloop && s->runloopMode)
            CFRunLoopRemoveSource(s->runloop, s->runloopSource, s->runloopMode);
        CFRunLoopSourceInvalidate(s->runloopSource);
        CFRelease(s->runloopSource);
        s->runloopSource = NULL;
    }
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

FSEventStreamEventId
FSEventStreamFlushAsync(FSEventStreamRef s)
{
    if (!s || !stream_is_started(s))
        return 0;
    __block FSEventStreamEventId flush_id = 0;
    dispatch_sync(s->privateQueue, ^{
#ifdef HOST_FSEVENTS_TEST
        if (s->host_fallback) {
            host_drain_kqueue(s);
            flush_id = (s->lastEventId == kFSEventStreamEventIdSinceNow) ? 0 : s->lastEventId;
            return;
        }
#endif
        if (s->sock_fd >= 0) {
            uint32_t seq = ++s->nextSeq;
            if (send_frame(s->sock_fd, FSED_REQ_FLUSH, seq, NULL, 0) == 0) {
                drain_daemon_socket(s, 1, seq);
                flush_id = (s->lastEventId == kFSEventStreamEventIdSinceNow) ? 0 : s->lastEventId;
            }
        }
    });
    return flush_id;
}

void
FSEventStreamFlushSync(FSEventStreamRef s)
{
    if (!s || !stream_is_started(s))
        return;
    dispatch_sync(s->privateQueue, ^{
#ifdef HOST_FSEVENTS_TEST
        if (s->host_fallback) {
            host_drain_kqueue(s);
            return;
        }
#endif
        if (s->sock_fd >= 0) {
            uint32_t seq = ++s->nextSeq;
            if (send_frame(s->sock_fd, FSED_REQ_FLUSH, seq, NULL, 0) == 0)
                drain_daemon_socket(s, 1, seq);
        }
    });
    /*
     * On macOS, FlushSync called on the stream's own run-loop thread delivers
     * this stream's pending batches before returning without pumping unrelated
     * run-loop work. Do not re-enter while already inside a callback.
     */
    if (s->runloop && s->runloopMode && !tls_in_callback &&
        CFRunLoopGetCurrent() == s->runloop)
        pending_drain(s);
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

Boolean
FSEventStreamSetExclusionPaths(FSEventStreamRef s, CFArrayRef pathsToExclude)
{
    if (!s || !pathsToExclude)
        return false;
    CFArrayRef copy = CFArrayCreateCopy(NULL, pathsToExclude);
    if (!copy)
        return false;
    if (s->exclusionPaths)
        CFRelease(s->exclusionPaths);
    s->exclusionPaths = copy;
    return true;
}

CFStringRef
FSEventStreamCopyDescription(ConstFSEventStreamRef s)
{
    if (!s)
        return NULL;
    CFIndex n = s->paths ? CFArrayGetCount(s->paths) : 0;
    CFMutableStringRef out = CFStringCreateMutable(s->allocator, 0);
    if (!out)
        return NULL;
    CFStringAppendFormat(out, NULL,
        CFSTR("FSEventStreamRef @ %p:\n"
              "   allocator = %p\n"
              "   callback = %p\n"
              "   context = {%ld, %p, %p, %p, %p}\n"
              "   numPathsToWatch = %ld\n"
              "   pathsToWatch = %p\n"),
        (const void *)s, (const void *)s->allocator, (const void *)s->callback,
        (long)s->context.version, s->context.info, (const void *)s->context.retain,
        (const void *)s->context.release, (const void *)s->context.copyDescription,
        (long)n, (const void *)s->paths);
    for (CFIndex i = 0; i < n; i++) {
        CFStringRef p = (CFStringRef)CFArrayGetValueAtIndex(s->paths, i);
        CFStringAppendFormat(out, NULL,
            CFSTR("        pathsToWatch[%ld] = '%@'\n"), (long)i, p);
    }
    long long lat_us = (long long)(s->latency * 1000000.0);
    CFStringAppendFormat(out, NULL,
        CFSTR("   latestEventId = %lld\n"
              "   latency = %lld (microseconds)\n"
              "   flags = 0x%08x\n"
              "\trunLoop = %p\n"
              "\trunLoopMode = %@\n"),
        (long long)s->lastEventId, lat_us, (unsigned int)s->flags,
        (const void *)s->runloop,
        s->runloopMode ? (const void *)s->runloopMode : (const void *)CFSTR("0x0"));
    return out;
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

/* =========================================================================
 * Device / Global Daemon RPCs
 * ========================================================================= */

FSEventStreamEventId
FSEventsGetCurrentEventId(void)
{
    int fd = connect_daemon();
    if (fd < 0)
        return 0;
    FSEventStreamEventId eid = 0;
    if (send_frame(fd, FSED_REQ_GET_CURRENT_ID, 1, NULL, 0) == 0) {
        fsed_hdr_t hdr;
        uint8_t *payload = NULL;
        if (recv_frame(fd, &hdr, &payload) == 0 &&
            hdr.type == FSED_RESP_EVENT_ID &&
            payload && hdr.length >= sizeof(fsed_event_id_resp_t)) {
            fsed_event_id_resp_t r;
            memcpy(&r, payload, sizeof(r));
            eid = r.event_id;
        }
        free(payload);
    }
    close(fd);
    return eid;
}

CFUUIDRef
FSEventsCopyUUIDForDevice(dev_t dev)
{
    int fd = connect_daemon();
    if (fd < 0)
        return NULL;
    CFUUIDRef result = NULL;
    fsed_dev_req_t req = { (int32_t)dev, 0 };
    if (send_frame(fd, FSED_REQ_GET_DEV_UUID, 1, &req, sizeof(req)) == 0) {
        fsed_hdr_t hdr;
        uint8_t *payload = NULL;
        if (recv_frame(fd, &hdr, &payload) == 0 &&
            hdr.type == FSED_RESP_UUID &&
            payload && hdr.length >= sizeof(fsed_uuid_resp_t)) {
            fsed_uuid_resp_t r;
            memcpy(&r, payload, sizeof(r));
            CFUUIDBytes bytes;
            memcpy(&bytes, r.uuid, 16);
            result = CFUUIDCreateFromUUIDBytes(kCFAllocatorDefault, bytes);
        }
        free(payload);
    }
    close(fd);
    return result;
}

FSEventStreamEventId
FSEventsGetLastEventIdForDeviceBeforeTime(dev_t dev, CFAbsoluteTime time)
{
    int fd = connect_daemon();
    if (fd < 0)
        return 0;
    FSEventStreamEventId eid = 0;
    fsed_time_req_t req;
    req.dev       = (int32_t)dev;
    req.reserved  = 0;
    req.unix_time = time + 978307200.0; /* CFAbsoluteTime (2001) -> Unix epoch (1970) */
    if (send_frame(fd, FSED_REQ_GET_LAST_ID_BEFORE_TIME, 1, &req, sizeof(req)) == 0) {
        fsed_hdr_t hdr;
        uint8_t *payload = NULL;
        if (recv_frame(fd, &hdr, &payload) == 0 &&
            hdr.type == FSED_RESP_EVENT_ID &&
            payload && hdr.length >= sizeof(fsed_event_id_resp_t)) {
            fsed_event_id_resp_t r;
            memcpy(&r, payload, sizeof(r));
            eid = r.event_id;
        }
        free(payload);
    }
    close(fd);
    return eid;
}

int
FSEventsPurgeEventsForDeviceUpToEventId(dev_t dev, FSEventStreamEventId eventId)
{
    int fd = connect_daemon();
    if (fd < 0)
        return -1;
    int status = -1;
    fsed_purge_req_t req;
    req.dev            = (int32_t)dev;
    req.reserved       = 0;
    req.up_to_event_id = eventId;
    if (send_frame(fd, FSED_REQ_PURGE_EVENTS, 1, &req, sizeof(req)) == 0) {
        fsed_hdr_t hdr;
        uint8_t *payload = NULL;
        if (recv_frame(fd, &hdr, &payload) == 0 &&
            hdr.type == FSED_RESP_OK &&
            payload && hdr.length >= sizeof(fsed_status_resp_t)) {
            fsed_status_resp_t r;
            memcpy(&r, payload, sizeof(r));
            status = r.status;
        }
        free(payload);
    }
    close(fd);
    return status;
}
