/* SPDX-License-Identifier: MPL-2.0 */
/*
 * main.c - Real-time /usr/libexec/fseventsd daemon for EdenOS.
 *
 * Reads XNU's /dev/fsevents via FSEVENTS_CLONE_64, normalizes and coalesces
 * filesystem events, pairs renames by inode, assigns monotonic 64-bit
 * FSEventStreamEventIds, persists per-volume WAL SQLite journals in
 * /var/db/fseventsd/<vol-uuid>.sqlite, and serves FSEvents.framework clients
 * over /var/run/fseventsd.sock.
 */

#include "fseventsd_proto.h"
#include "journal.h"

#include <errno.h>
#include <fcntl.h>
#include <launch.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

/* =========================================================================
 * XNU /dev/fsevents wire protocol constants (matching bsd/sys/fsevents.h)
 * ========================================================================= */

#define FSE_INVALID             -1
#define FSE_CREATE_FILE          0
#define FSE_DELETE               1
#define FSE_STAT_CHANGED         2
#define FSE_RENAME               3
#define FSE_CONTENT_MODIFIED     4
#define FSE_EXCHANGE             5
#define FSE_FINDER_INFO_CHANGED  6
#define FSE_CREATE_DIR           7
#define FSE_CHOWN                8
#define FSE_XATTR_MODIFIED       9
#define FSE_XATTR_REMOVED       10
#define FSE_DOCID_CREATED       11
#define FSE_DOCID_CHANGED       12
#define FSE_UNMOUNT_PENDING     13
#define FSE_CLONE               14
#define FSE_MAX_EVENTS          15
#define FSE_EVENTS_DROPPED     999

#define FSE_TYPE_MASK          0x0fff
#define FSE_FLAG_SHIFT         12
#define FSE_CONTAINS_DROPPED_EVENTS 0x0002

#define FSE_IGNORE    0
#define FSE_REPORT    1

#define FSE_ARG_VNODE    0x0001
#define FSE_ARG_STRING   0x0002
#define FSE_ARG_PATH     0x0003
#define FSE_ARG_INT32    0x0004
#define FSE_ARG_INT64    0x0005
#define FSE_ARG_RAW      0x0006
#define FSE_ARG_INO      0x0007
#define FSE_ARG_UID      0x0008
#define FSE_ARG_DEV      0x0009
#define FSE_ARG_MODE     0x000a
#define FSE_ARG_GID      0x000b
#define FSE_ARG_FINFO    0x000c
#define FSE_ARG_DONE     0xb33f

#define FSE_MODE_HLINK         (1U << 31)
#define FSE_MODE_LAST_HLINK    (1U << 30)
#define FSE_MODE_CLONE         (1U << 27)

typedef struct {
    uint64_t event_list;
    int32_t  num_events;
    int32_t  event_queue_depth;
    uint64_t fd;
} fsed_clone_args64_t;

#define FSEVENTS_CLONE_64           _IOW('s', 1, fsed_clone_args64_t)
#define FSEVENTS_WANT_EXTENDED_INFO _IO('s', 102)

/* FSEvents.h flag values (kept self-contained to avoid CF dependency) */
#define FSE_CF_USE_CFTYPES       0x00000001u
#define FSE_CF_NO_DEFER          0x00000002u
#define FSE_CF_WATCH_ROOT        0x00000004u
#define FSE_CF_IGNORE_SELF       0x00000008u
#define FSE_CF_FILE_EVENTS       0x00000010u
#define FSE_CF_MARK_SELF         0x00000020u

#define FSE_EF_NONE              0x00000000u
#define FSE_EF_MUST_SCAN_SUBDIRS 0x00000001u
#define FSE_EF_USER_DROPPED      0x00000002u
#define FSE_EF_KERNEL_DROPPED    0x00000004u
#define FSE_EF_HISTORY_DONE      0x00000010u
#define FSE_EF_ROOT_CHANGED      0x00000020u
#define FSE_EF_ITEM_CREATED      0x00000100u
#define FSE_EF_ITEM_REMOVED      0x00000200u
#define FSE_EF_ITEM_INODE_META   0x00000400u
#define FSE_EF_ITEM_RENAMED      0x00000800u
#define FSE_EF_ITEM_MODIFIED     0x00001000u
#define FSE_EF_ITEM_FINDER_INFO  0x00002000u
#define FSE_EF_ITEM_CHANGE_OWNER 0x00004000u
#define FSE_EF_ITEM_XATTR_MOD    0x00008000u
#define FSE_EF_ITEM_IS_FILE      0x00010000u
#define FSE_EF_ITEM_IS_DIR       0x00020000u
#define FSE_EF_ITEM_IS_SYMLINK   0x00040000u
#define FSE_EF_OWN_EVENT         0x00080000u
#define FSE_EF_ITEM_IS_HARDLINK  0x00100000u
#define FSE_EF_ITEM_IS_LAST_HL   0x00200000u
#define FSE_EF_ITEM_CLONED       0x00400000u

#define FSE_EVENT_ID_SINCE_NOW   0xFFFFFFFFFFFFFFFFULL

/* =========================================================================
 * Utilities
 * ========================================================================= */

static volatile sig_atomic_t g_running = 1;
static char g_sock_path[PATH_MAX] = FSED_SOCK_PATH_DEFAULT;
static char g_db_dir[PATH_MAX]    = FSED_DB_DIR_DEFAULT;
static fsed_journal_t *g_journal  = NULL;
static uint64_t g_event_id        = 0;
static int g_wakeup_pipe[2]       = { -1, -1 };

static void
handle_signal(int sig)
{
    (void)sig;
    g_running = 0;
    if (g_wakeup_pipe[1] >= 0) {
        char b = 1;
        ssize_t r = write(g_wakeup_pipe[1], &b, 1);
        (void)r;
    }
}

static uint64_t
next_event_id(void)
{
    return __sync_add_and_fetch(&g_event_id, 1);
}

static uint64_t
current_event_id(void)
{
    return __sync_fetch_and_add(&g_event_id, 0);
}

static double
now_unix_sec(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + (double)tv.tv_usec / 1000000.0;
}

static uint64_t
now_mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

static void
normalize_path(const char *in, char *out, size_t out_sz)
{
    if (!in || !in[0]) {
        snprintf(out, out_sz, "/");
        return;
    }
    size_t len = strlen(in);
    while (len > 1 && in[len - 1] == '/')
        len--;
    if (len >= out_sz)
        len = out_sz - 1;
    memcpy(out, in, len);
    out[len] = '\0';
}

static int
path_has_prefix(const char *path, const char *prefix)
{
    if (strcmp(prefix, "/") == 0)
        return path[0] == '/';
    size_t plen = strlen(prefix);
    if (strncmp(path, prefix, plen) != 0)
        return 0;
    return path[plen] == '\0' || path[plen] == '/';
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

/* =========================================================================
 * Subscribers & Per-Subscriber Coalescing
 * ========================================================================= */

typedef struct {
    char raw[PATH_MAX];
    char canon[PATH_MAX];
} watch_path_t;

typedef struct {
    uint64_t event_id;
    uint64_t file_id;
    uint32_t flags;
    int32_t  origin_pid;
    char     path[PATH_MAX];
} pending_ev_t;

typedef struct subscriber {
    int             fd;
    int             subscribed;
    int             dead;
    uint32_t        create_flags;
    uint32_t        latency_ms;
    dev_t           device;
    int32_t         client_pid;

    watch_path_t   *paths;
    size_t          num_paths;
    watch_path_t   *exclusions;
    size_t          num_exclusions;

    pending_ev_t   *pending;
    size_t          pending_count;
    size_t          pending_cap;
    uint64_t        flush_deadline_ms;
    int             has_deadline;

    struct subscriber *next;
} subscriber_t;

static pthread_mutex_t g_subs_lock = PTHREAD_MUTEX_INITIALIZER;
static subscriber_t *g_subs = NULL;

static void
sub_free(subscriber_t *s)
{
    if (!s)
        return;
    if (s->fd >= 0)
        close(s->fd);
    free(s->paths);
    free(s->exclusions);
    free(s->pending);
    free(s);
}

static int
sub_path_excluded(const subscriber_t *s, const char *path)
{
    for (size_t i = 0; i < s->num_exclusions; i++) {
        if (path_has_prefix(path, s->exclusions[i].raw) ||
            (s->exclusions[i].canon[0] && path_has_prefix(path, s->exclusions[i].canon))) {
            return 1;
        }
    }
    return 0;
}

/* Match event path against subscriber's watch paths; if matched via canonical
 * prefix (e.g. /private/tmp/... when watching /tmp/...), rewrite prefix to
 * client's requested watch path. */
static int
sub_match_path(const subscriber_t *s, const char *ev_path,
               char *out_path, size_t out_sz)
{
    for (size_t i = 0; i < s->num_paths; i++) {
        if (path_has_prefix(ev_path, s->paths[i].raw)) {
            snprintf(out_path, out_sz, "%s", ev_path);
            return 1;
        }
        if (s->paths[i].canon[0] &&
            strcmp(s->paths[i].canon, s->paths[i].raw) != 0 &&
            path_has_prefix(ev_path, s->paths[i].canon)) {
            const char *suffix = ev_path + strlen(s->paths[i].canon);
            if (strcmp(s->paths[i].raw, "/") == 0)
                snprintf(out_path, out_sz, "%s", suffix[0] ? suffix : "/");
            else
                snprintf(out_path, out_sz, "%s%s", s->paths[i].raw, suffix);
            return 1;
        }
    }
    return 0;
}

static void
sub_enqueue_locked(subscriber_t *s, const fsed_journal_event_t *ev, uint64_t now_ms)
{
    if (!s->subscribed || s->dead)
        return;
    if (s->device != 0 && ev->dev != 0 && s->device != ev->dev)
        return;
    if ((s->create_flags & FSE_CF_IGNORE_SELF) && ev->pid == s->client_pid)
        return;

    char matched[PATH_MAX];
    if (!sub_match_path(s, ev->path, matched, sizeof(matched)))
        return;
    if (sub_path_excluded(s, matched))
        return;

    uint32_t flags = ev->flags;
    if ((s->create_flags & FSE_CF_MARK_SELF) && ev->pid == s->client_pid)
        flags |= FSE_EF_OWN_EVENT;

    char target[PATH_MAX];
    if (s->create_flags & FSE_CF_FILE_EVENTS) {
        snprintf(target, sizeof(target), "%s", matched);
    } else {
        /* Directory-level granularity: collapse file events to parent dir */
        if (flags & FSE_EF_ITEM_IS_DIR) {
            snprintf(target, sizeof(target), "%s", matched);
        } else {
            snprintf(target, sizeof(target), "%s", matched);
            char *slash = strrchr(target, '/');
            if (slash && slash != target)
                *slash = '\0';
            else if (slash == target)
                target[1] = '\0';
        }
        flags = FSE_EF_NONE;
    }

    /* Coalesce with existing pending entry for the same path */
    for (size_t i = 0; i < s->pending_count; i++) {
        if (strcmp(s->pending[i].path, target) == 0) {
            s->pending[i].flags |= flags;
            if (ev->event_id > s->pending[i].event_id)
                s->pending[i].event_id = ev->event_id;
            if (ev->ino != 0)
                s->pending[i].file_id = ev->ino;
            s->pending[i].origin_pid = ev->pid;
            return;
        }
    }

    if (s->pending_count == s->pending_cap) {
        size_t ncap = s->pending_cap ? s->pending_cap * 2 : 64;
        if (ncap > 16384) {
            /* Overflow protection: mark UserDropped on first slot */
            s->pending[0].flags |= (FSE_EF_USER_DROPPED | FSE_EF_MUST_SCAN_SUBDIRS);
            return;
        }
        pending_ev_t *np = realloc(s->pending, ncap * sizeof(*np));
        if (!np)
            return;
        s->pending = np;
        s->pending_cap = ncap;
    }

    pending_ev_t *pe = &s->pending[s->pending_count++];
    pe->event_id   = ev->event_id;
    pe->file_id    = ev->ino;
    pe->flags      = flags;
    pe->origin_pid = ev->pid;
    snprintf(pe->path, sizeof(pe->path), "%s", target);

    if (!s->has_deadline) {
        s->has_deadline = 1;
        if ((s->create_flags & FSE_CF_NO_DEFER) || s->latency_ms == 0)
            s->flush_deadline_ms = now_ms;
        else
            s->flush_deadline_ms = now_ms + s->latency_ms;
    }
}

static int
send_event_batch(int fd, const pending_ev_t *events, size_t count)
{
    if (count == 0)
        return 0;
    size_t total = sizeof(fsed_event_batch_hdr_t);
    for (size_t i = 0; i < count; i++) {
        size_t plen = strlen(events[i].path);
        if (plen > 65535) plen = 65535;
        total += sizeof(fsed_event_rec_t) + plen;
    }
    if (total > FSED_MAX_PAYLOAD) {
        /* Split recursively if unusually huge */
        size_t half = count / 2;
        if (half == 0)
            return -1;
        if (send_event_batch(fd, events, half) != 0)
            return -1;
        return send_event_batch(fd, events + half, count - half);
    }

    uint8_t *buf = malloc(total);
    if (!buf)
        return -1;

    fsed_event_batch_hdr_t bh;
    bh.count    = (uint32_t)count;
    bh.reserved = 0;
    memcpy(buf, &bh, sizeof(bh));
    size_t off = sizeof(bh);

    for (size_t i = 0; i < count; i++) {
        size_t plen = strlen(events[i].path);
        if (plen > 65535) plen = 65535;
        fsed_event_rec_t rec;
        rec.event_id   = events[i].event_id;
        rec.file_id    = events[i].file_id;
        rec.flags      = events[i].flags;
        rec.origin_pid = events[i].origin_pid;
        rec.path_len   = (uint16_t)plen;
        rec.reserved   = 0;
        memcpy(buf + off, &rec, sizeof(rec));
        off += sizeof(rec);
        memcpy(buf + off, events[i].path, plen);
        off += plen;
    }

    int rc = send_frame(fd, FSED_MSG_EVENT_BATCH, 0, buf, (uint32_t)off);
    free(buf);
    return rc;
}

static void
sub_flush_locked(subscriber_t *s)
{
    if (s->dead || s->pending_count == 0) {
        s->has_deadline = 0;
        return;
    }
    pending_ev_t *items = s->pending;
    size_t count = s->pending_count;
    s->pending = NULL;
    s->pending_count = 0;
    s->pending_cap = 0;
    s->has_deadline = 0;

    int fd = s->fd;
    pthread_mutex_unlock(&g_subs_lock);
    int rc = send_event_batch(fd, items, count);
    free(items);
    pthread_mutex_lock(&g_subs_lock);
    if (rc != 0)
        s->dead = 1;
}

/* =========================================================================
 * Inode Rename Pairing Cache (secondary pairing for non-atomic FS renames)
 * ========================================================================= */

#define RENAME_CACHE_SZ 64

typedef struct {
    dev_t    dev;
    uint64_t ino;
    uint64_t ts_ms;
    int      was_delete;
    char     path[PATH_MAX];
} rename_hint_t;

static rename_hint_t g_rename_cache[RENAME_CACHE_SZ];
static size_t g_rename_idx = 0;

static void
rename_cache_record(dev_t dev, uint64_t ino, uint64_t ts_ms,
                    int was_delete, const char *path)
{
    if (ino == 0)
        return;
    rename_hint_t *h = &g_rename_cache[g_rename_idx++ % RENAME_CACHE_SZ];
    h->dev = dev;
    h->ino = ino;
    h->ts_ms = ts_ms;
    h->was_delete = was_delete;
    snprintf(h->path, sizeof(h->path), "%s", path);
}

static int
rename_cache_match(dev_t dev, uint64_t ino, uint64_t ts_ms, int want_delete)
{
    if (ino == 0)
        return 0;
    for (size_t i = 0; i < RENAME_CACHE_SZ; i++) {
        rename_hint_t *h = &g_rename_cache[i];
        if (h->ino == ino && h->dev == dev &&
            h->was_delete == want_delete &&
            ts_ms >= h->ts_ms && (ts_ms - h->ts_ms) <= 250) {
            h->ino = 0;
            return 1;
        }
    }
    return 0;
}

/* =========================================================================
 * Kernel /dev/fsevents Reader Thread
 * ========================================================================= */

static uint32_t
mode_to_fse_flags(int32_t mode)
{
    uint32_t fl = 0;
    mode_t ft = (mode_t)(mode & S_IFMT);
    if (ft == S_IFREG)
        fl |= FSE_EF_ITEM_IS_FILE;
    else if (ft == S_IFDIR)
        fl |= FSE_EF_ITEM_IS_DIR;
    else if (ft == S_IFLNK)
        fl |= FSE_EF_ITEM_IS_SYMLINK;

    if ((uint32_t)mode & FSE_MODE_HLINK)
        fl |= FSE_EF_ITEM_IS_HARDLINK;
    if ((uint32_t)mode & FSE_MODE_LAST_HLINK)
        fl |= FSE_EF_ITEM_IS_LAST_HL;
    if ((uint32_t)mode & FSE_MODE_CLONE)
        fl |= FSE_EF_ITEM_CLONED;
    return fl;
}

static int
should_ignore_internal_path(const char *path)
{
    if (!path || !path[0])
        return 1;
    if (path_has_prefix(path, g_db_dir))
        return 1;
    if (strcmp(path, g_sock_path) == 0)
        return 1;
    return 0;
}

typedef struct {
    fsed_journal_event_t *items;
    size_t                count;
    size_t                cap;
} ev_batch_t;

static void
ev_batch_push(ev_batch_t *b, dev_t dev, uint64_t ino, uint32_t flags,
              int32_t pid, double ts, const char *path)
{
    if (should_ignore_internal_path(path))
        return;
    if (b->count == b->cap) {
        size_t ncap = b->cap ? b->cap * 2 : 128;
        fsed_journal_event_t *ni = realloc(b->items, ncap * sizeof(*ni));
        if (!ni)
            return;
        b->items = ni;
        b->cap = ncap;
    }
    fsed_journal_event_t *e = &b->items[b->count++];
    e->event_id = next_event_id();
    e->unix_ts  = ts;
    e->dev      = dev;
    e->ino      = ino;
    e->flags    = flags;
    e->pid      = pid;
    normalize_path(path, e->path, sizeof(e->path));
}

static void
parse_kernel_buffer(const uint8_t *buf, size_t len)
{
    size_t off = 0;
    double ts = now_unix_sec();
    uint64_t now_ms = now_mono_ms();
    ev_batch_t batch = { NULL, 0, 0 };

    while (off + sizeof(int32_t) + sizeof(pid_t) <= len) {
        int32_t raw_type = 0;
        pid_t pid = 0;
        memcpy(&raw_type, buf + off, sizeof(raw_type));
        off += sizeof(raw_type);
        memcpy(&pid, buf + off, sizeof(pid));
        off += sizeof(pid);

        int ev_type = raw_type & FSE_TYPE_MASK;
        int ev_ext  = (raw_type >> FSE_FLAG_SHIFT) & 0x0f;

        char     paths[2][PATH_MAX];
        dev_t    devs[2]  = { 0, 0 };
        uint64_t inos[2]  = { 0, 0 };
        int32_t  modes[2] = { 0, 0 };
        int      pidx     = -1;
        paths[0][0] = '\0';
        paths[1][0] = '\0';

        int done = 0;
        while (off + sizeof(uint16_t) <= len) {
            uint16_t arg_type = 0;
            memcpy(&arg_type, buf + off, sizeof(arg_type));
            off += sizeof(arg_type);

            if (arg_type == FSE_ARG_DONE) {
                done = 1;
                break;
            }
            if (off + sizeof(uint16_t) > len)
                break;
            uint16_t arg_len = 0;
            memcpy(&arg_len, buf + off, sizeof(arg_len));
            off += sizeof(arg_len);
            if (off + arg_len > len)
                break;

            const uint8_t *arg_data = buf + off;
            off += arg_len;

            switch (arg_type) {
            case FSE_ARG_STRING:
            case FSE_ARG_PATH:
            case FSE_ARG_VNODE:
                if (pidx < 1) {
                    pidx++;
                    size_t clen = arg_len < (PATH_MAX - 1) ? arg_len : (PATH_MAX - 1);
                    memcpy(paths[pidx], arg_data, clen);
                    paths[pidx][clen] = '\0';
                }
                break;
            case FSE_ARG_DEV:
                if (pidx >= 0 && arg_len >= sizeof(dev_t))
                    memcpy(&devs[pidx], arg_data, sizeof(dev_t));
                break;
            case FSE_ARG_INO:
                if (pidx >= 0 && arg_len >= sizeof(uint64_t))
                    memcpy(&inos[pidx], arg_data, sizeof(uint64_t));
                break;
            case FSE_ARG_MODE:
                if (pidx >= 0 && arg_len >= sizeof(int32_t))
                    memcpy(&modes[pidx], arg_data, sizeof(int32_t));
                break;
            case FSE_ARG_FINFO:
                /* Packed: ino(8), dev(4), mode(4), uid(4), gid(4) */
                if (pidx >= 0 && arg_len >= 16) {
                    memcpy(&inos[pidx], arg_data, 8);
                    memcpy(&devs[pidx], arg_data + 8, 4);
                    memcpy(&modes[pidx], arg_data + 12, 4);
                }
                break;
            default:
                break;
            }
        }

        if (!done)
            break;

        if (ev_type == FSE_EVENTS_DROPPED) {
            ev_batch_push(&batch, 0, 0,
                FSE_EF_KERNEL_DROPPED | FSE_EF_MUST_SCAN_SUBDIRS,
                0, ts, "/");
            continue;
        }

        if (pidx < 0 || !paths[0][0])
            continue;

        uint32_t base_fl = mode_to_fse_flags(modes[0]);
        if (ev_ext & FSE_CONTAINS_DROPPED_EVENTS)
            base_fl |= FSE_EF_KERNEL_DROPPED | FSE_EF_MUST_SCAN_SUBDIRS;

        switch (ev_type) {
        case FSE_CREATE_FILE: {
            uint32_t fl = base_fl | FSE_EF_ITEM_CREATED;
            if (!(fl & (FSE_EF_ITEM_IS_FILE | FSE_EF_ITEM_IS_DIR | FSE_EF_ITEM_IS_SYMLINK)))
                fl |= FSE_EF_ITEM_IS_FILE;
            if (rename_cache_match(devs[0], inos[0], now_ms, 1))
                fl |= FSE_EF_ITEM_RENAMED;
            ev_batch_push(&batch, devs[0], inos[0], fl, (int32_t)pid, ts, paths[0]);
            break;
        }
        case FSE_CREATE_DIR: {
            uint32_t fl = base_fl | FSE_EF_ITEM_CREATED | FSE_EF_ITEM_IS_DIR;
            if (rename_cache_match(devs[0], inos[0], now_ms, 1))
                fl |= FSE_EF_ITEM_RENAMED;
            ev_batch_push(&batch, devs[0], inos[0], fl, (int32_t)pid, ts, paths[0]);
            break;
        }
        case FSE_DELETE: {
            uint32_t fl = base_fl | FSE_EF_ITEM_REMOVED;
            rename_cache_record(devs[0], inos[0], now_ms, 1, paths[0]);
            ev_batch_push(&batch, devs[0], inos[0], fl, (int32_t)pid, ts, paths[0]);
            break;
        }
        case FSE_RENAME: {
            uint32_t fl = base_fl | FSE_EF_ITEM_RENAMED;
            ev_batch_push(&batch, devs[0], inos[0], fl, (int32_t)pid, ts, paths[0]);
            if (pidx >= 1 && paths[1][0]) {
                uint32_t dfl = (modes[1] ? mode_to_fse_flags(modes[1]) : base_fl) | FSE_EF_ITEM_RENAMED;
                dev_t ddev = devs[1] ? devs[1] : devs[0];
                uint64_t dino = inos[1] ? inos[1] : inos[0];
                ev_batch_push(&batch, ddev, dino, dfl, (int32_t)pid, ts, paths[1]);
            }
            break;
        }
        case FSE_CONTENT_MODIFIED:
            ev_batch_push(&batch, devs[0], inos[0], base_fl | FSE_EF_ITEM_MODIFIED,
                          (int32_t)pid, ts, paths[0]);
            break;
        case FSE_STAT_CHANGED:
            ev_batch_push(&batch, devs[0], inos[0], base_fl | FSE_EF_ITEM_INODE_META,
                          (int32_t)pid, ts, paths[0]);
            break;
        case FSE_CHOWN:
            ev_batch_push(&batch, devs[0], inos[0], base_fl | FSE_EF_ITEM_CHANGE_OWNER,
                          (int32_t)pid, ts, paths[0]);
            break;
        case FSE_FINDER_INFO_CHANGED:
            ev_batch_push(&batch, devs[0], inos[0], base_fl | FSE_EF_ITEM_FINDER_INFO,
                          (int32_t)pid, ts, paths[0]);
            break;
        case FSE_XATTR_MODIFIED:
        case FSE_XATTR_REMOVED:
            ev_batch_push(&batch, devs[0], inos[0], base_fl | FSE_EF_ITEM_XATTR_MOD,
                          (int32_t)pid, ts, paths[0]);
            break;
        case FSE_EXCHANGE:
            ev_batch_push(&batch, devs[0], inos[0], base_fl | FSE_EF_ITEM_RENAMED,
                          (int32_t)pid, ts, paths[0]);
            if (pidx >= 1 && paths[1][0]) {
                dev_t ddev = devs[1] ? devs[1] : devs[0];
                uint64_t dino = inos[1] ? inos[1] : inos[0];
                ev_batch_push(&batch, ddev, dino,
                    (modes[1] ? mode_to_fse_flags(modes[1]) : base_fl) | FSE_EF_ITEM_RENAMED,
                    (int32_t)pid, ts, paths[1]);
            }
            break;
        case FSE_CLONE:
            if (pidx >= 1 && paths[1][0]) {
                dev_t ddev = devs[1] ? devs[1] : devs[0];
                uint64_t dino = inos[1] ? inos[1] : inos[0];
                ev_batch_push(&batch, ddev, dino,
                    base_fl | FSE_EF_ITEM_CREATED | FSE_EF_ITEM_CLONED,
                    (int32_t)pid, ts, paths[1]);
            } else {
                ev_batch_push(&batch, devs[0], inos[0],
                    base_fl | FSE_EF_ITEM_CREATED | FSE_EF_ITEM_CLONED,
                    (int32_t)pid, ts, paths[0]);
            }
            break;
        default:
            break;
        }
    }

    if (batch.count > 0) {
        if (g_journal)
            fsed_journal_append_batch(g_journal, batch.items, batch.count);

        pthread_mutex_lock(&g_subs_lock);
        for (subscriber_t *s = g_subs; s != NULL; s = s->next) {
            for (size_t i = 0; i < batch.count; i++)
                sub_enqueue_locked(s, &batch.items[i], now_ms);
        }
        pthread_mutex_unlock(&g_subs_lock);

        if (g_wakeup_pipe[1] >= 0) {
            char b = 1;
            ssize_t r = write(g_wakeup_pipe[1], &b, 1);
            (void)r;
        }
    }
    free(batch.items);
}

static void *
kernel_reader_thread(void *arg)
{
    int clone_fd = *(int *)arg;
    uint8_t *buf = malloc(65536);
    if (!buf)
        return NULL;

    while (g_running) {
        ssize_t n = read(clone_fd, buf, 65536);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN) {
                usleep(5000);
                continue;
            }
            fprintf(stderr, "fseventsd: /dev/fsevents read error: %s\n", strerror(errno));
            break;
        }
        if (n == 0)
            break;
        parse_kernel_buffer(buf, (size_t)n);
    }

    free(buf);
    return NULL;
}

static int
open_kernel_fsevents(void)
{
    int dev_fd = open("/dev/fsevents", O_RDONLY | O_CLOEXEC);
    if (dev_fd < 0) {
        fprintf(stderr, "fseventsd: open(/dev/fsevents) failed: %s\n", strerror(errno));
        return -1;
    }

    int8_t event_list[FSE_MAX_EVENTS];
    memset(event_list, FSE_IGNORE, sizeof(event_list));
    event_list[FSE_CREATE_FILE]         = FSE_REPORT;
    event_list[FSE_DELETE]              = FSE_REPORT;
    event_list[FSE_STAT_CHANGED]        = FSE_REPORT;
    event_list[FSE_RENAME]              = FSE_REPORT;
    event_list[FSE_CONTENT_MODIFIED]    = FSE_REPORT;
    event_list[FSE_EXCHANGE]            = FSE_REPORT;
    event_list[FSE_FINDER_INFO_CHANGED] = FSE_REPORT;
    event_list[FSE_CREATE_DIR]          = FSE_REPORT;
    event_list[FSE_CHOWN]               = FSE_REPORT;
    event_list[FSE_XATTR_MODIFIED]      = FSE_REPORT;
    event_list[FSE_XATTR_REMOVED]       = FSE_REPORT;
    event_list[FSE_CLONE]               = FSE_REPORT;

    int32_t clone_fd = -1;
    fsed_clone_args64_t args;
    memset(&args, 0, sizeof(args));
    args.event_list        = (uint64_t)(uintptr_t)event_list;
    args.num_events        = FSE_MAX_EVENTS;
    args.event_queue_depth = 8192;
    args.fd                = (uint64_t)(uintptr_t)&clone_fd;

    if (ioctl(dev_fd, FSEVENTS_CLONE_64, &args) < 0 || clone_fd < 0) {
        fprintf(stderr, "fseventsd: ioctl(FSEVENTS_CLONE_64) failed: %s\n", strerror(errno));
        close(dev_fd);
        return -1;
    }
    close(dev_fd);

    fcntl(clone_fd, F_SETFD, FD_CLOEXEC);
    (void)ioctl(clone_fd, FSEVENTS_WANT_EXTENDED_INFO, NULL);
    return (int)clone_fd;
}

/* =========================================================================
 * Client Request Handlers
 * ========================================================================= */

typedef struct {
    subscriber_t *sub;
    pending_ev_t *items;
    size_t        count;
    size_t        cap;
} replay_ctx_t;

static int
replay_collect_cb(const fsed_journal_event_t *ev, void *ctx)
{
    replay_ctx_t *rc = (replay_ctx_t *)ctx;
    subscriber_t *s = rc->sub;

    if ((s->create_flags & FSE_CF_IGNORE_SELF) && ev->pid == s->client_pid)
        return 0;

    char matched[PATH_MAX];
    if (!sub_match_path(s, ev->path, matched, sizeof(matched)))
        return 0;
    if (sub_path_excluded(s, matched))
        return 0;

    uint32_t flags = ev->flags;
    if ((s->create_flags & FSE_CF_MARK_SELF) && ev->pid == s->client_pid)
        flags |= FSE_EF_OWN_EVENT;

    char target[PATH_MAX];
    if (s->create_flags & FSE_CF_FILE_EVENTS) {
        snprintf(target, sizeof(target), "%s", matched);
    } else {
        if (flags & FSE_EF_ITEM_IS_DIR) {
            snprintf(target, sizeof(target), "%s", matched);
        } else {
            snprintf(target, sizeof(target), "%s", matched);
            char *slash = strrchr(target, '/');
            if (slash && slash != target)
                *slash = '\0';
            else if (slash == target)
                target[1] = '\0';
        }
        flags = FSE_EF_NONE;
    }

    if (rc->count == rc->cap) {
        size_t ncap = rc->cap ? rc->cap * 2 : 128;
        pending_ev_t *ni = realloc(rc->items, ncap * sizeof(*ni));
        if (!ni)
            return -1;
        rc->items = ni;
        rc->cap = ncap;
    }
    pending_ev_t *pe = &rc->items[rc->count++];
    pe->event_id   = ev->event_id;
    pe->file_id    = ev->ino;
    pe->flags      = flags;
    pe->origin_pid = ev->pid;
    snprintf(pe->path, sizeof(pe->path), "%s", target);
    return 0;
}

static int
parse_path_list(const uint8_t *payload, size_t payload_len, size_t *off,
                uint32_t count, watch_path_t **out_arr)
{
    if (count == 0) {
        *out_arr = NULL;
        return 0;
    }
    if (count > 4096)
        return -1;
    watch_path_t *arr = calloc(count, sizeof(*arr));
    if (!arr)
        return -1;
    for (uint32_t i = 0; i < count; i++) {
        if (*off + sizeof(uint16_t) > payload_len) {
            free(arr);
            return -1;
        }
        uint16_t plen = 0;
        memcpy(&plen, payload + *off, sizeof(plen));
        *off += sizeof(plen);
        if (*off + plen > payload_len) {
            free(arr);
            return -1;
        }
        char raw[PATH_MAX];
        size_t clen = plen < (PATH_MAX - 1) ? plen : (PATH_MAX - 1);
        memcpy(raw, payload + *off, clen);
        raw[clen] = '\0';
        *off += plen;

        normalize_path(raw, arr[i].raw, sizeof(arr[i].raw));
        char resolved[PATH_MAX];
        if (realpath(arr[i].raw, resolved) != NULL)
            normalize_path(resolved, arr[i].canon, sizeof(arr[i].canon));
        else
            snprintf(arr[i].canon, sizeof(arr[i].canon), "%s", arr[i].raw);
    }
    *out_arr = arr;
    return 0;
}

static int
handle_client_message(subscriber_t *s)
{
    fsed_hdr_t hdr;
    if (read_all(s->fd, &hdr, sizeof(hdr)) != 0)
        return -1;
    if (hdr.magic != FSED_MAGIC || hdr.length > FSED_MAX_PAYLOAD)
        return -1;

    uint8_t *payload = NULL;
    if (hdr.length > 0) {
        payload = malloc(hdr.length);
        if (!payload)
            return -1;
        if (read_all(s->fd, payload, hdr.length) != 0) {
            free(payload);
            return -1;
        }
    }

    int rc = 0;
    switch (hdr.type) {
    case FSED_REQ_PING: {
        fsed_status_resp_t resp = { 0, 0 };
        rc = send_frame(s->fd, FSED_RESP_OK, hdr.seq, &resp, sizeof(resp));
        break;
    }

    case FSED_REQ_GET_CURRENT_ID: {
        fsed_event_id_resp_t resp = { current_event_id() };
        rc = send_frame(s->fd, FSED_RESP_EVENT_ID, hdr.seq, &resp, sizeof(resp));
        break;
    }

    case FSED_REQ_GET_DEV_UUID: {
        if (hdr.length < sizeof(fsed_dev_req_t)) {
            rc = -1;
            break;
        }
        fsed_dev_req_t req;
        memcpy(&req, payload, sizeof(req));
        fsed_uuid_resp_t resp;
        memset(&resp, 0, sizeof(resp));
        if (g_journal)
            fsed_journal_get_uuid(g_journal, (dev_t)req.dev, resp.uuid);
        rc = send_frame(s->fd, FSED_RESP_UUID, hdr.seq, &resp, sizeof(resp));
        break;
    }

    case FSED_REQ_GET_LAST_ID_BEFORE_TIME: {
        if (hdr.length < sizeof(fsed_time_req_t)) {
            rc = -1;
            break;
        }
        fsed_time_req_t req;
        memcpy(&req, payload, sizeof(req));
        uint64_t eid = g_journal
            ? fsed_journal_last_id_before_time(g_journal, (dev_t)req.dev, req.unix_time)
            : 0;
        fsed_event_id_resp_t resp = { eid };
        rc = send_frame(s->fd, FSED_RESP_EVENT_ID, hdr.seq, &resp, sizeof(resp));
        break;
    }

    case FSED_REQ_PURGE_EVENTS: {
        if (hdr.length < sizeof(fsed_purge_req_t)) {
            rc = -1;
            break;
        }
        fsed_purge_req_t req;
        memcpy(&req, payload, sizeof(req));
        int st = g_journal
            ? fsed_journal_purge(g_journal, (dev_t)req.dev, req.up_to_event_id)
            : -1;
        fsed_status_resp_t resp = { st, 0 };
        rc = send_frame(s->fd, FSED_RESP_OK, hdr.seq, &resp, sizeof(resp));
        break;
    }

    case FSED_REQ_SUBSCRIBE: {
        if (hdr.length < sizeof(fsed_subscribe_req_t)) {
            rc = -1;
            break;
        }
        fsed_subscribe_req_t req;
        memcpy(&req, payload, sizeof(req));
        size_t off = sizeof(req);
        watch_path_t *paths = NULL;
        watch_path_t *excls = NULL;
        if (parse_path_list(payload, hdr.length, &off, req.num_paths, &paths) != 0 ||
            parse_path_list(payload, hdr.length, &off, req.num_exclusions, &excls) != 0) {
            free(paths);
            free(excls);
            rc = -1;
            break;
        }

        pthread_mutex_lock(&g_subs_lock);
        free(s->paths);
        free(s->exclusions);
        s->paths          = paths;
        s->num_paths      = req.num_paths;
        s->exclusions     = excls;
        s->num_exclusions = req.num_exclusions;
        s->create_flags   = req.create_flags;
        s->latency_ms     = req.latency_ms;
        s->device         = (dev_t)req.device;
        s->client_pid     = req.client_pid;
        s->subscribed     = 1;
        pthread_mutex_unlock(&g_subs_lock);

        fsed_event_id_resp_t resp = { current_event_id() };
        rc = send_frame(s->fd, FSED_RESP_SUBSCRIBED, hdr.seq, &resp, sizeof(resp));

        if (rc == 0 && req.since_when != FSE_EVENT_ID_SINCE_NOW) {
            replay_ctx_t rctx = { s, NULL, 0, 0 };
            if (g_journal)
                fsed_journal_replay(g_journal, s->device, req.since_when,
                                    replay_collect_cb, &rctx);
            /* Append HistoryDone sentinel after all historical events */
            pending_ev_t *ni = realloc(rctx.items, (rctx.count + 1) * sizeof(*ni));
            if (ni) {
                rctx.items = ni;
                pending_ev_t *hd = &rctx.items[rctx.count++];
                hd->event_id   = 0;
                hd->file_id    = 0;
                hd->flags      = FSE_EF_HISTORY_DONE;
                hd->origin_pid = 0;
                snprintf(hd->path, sizeof(hd->path), "/");
            }
            rc = send_event_batch(s->fd, rctx.items, rctx.count);
            free(rctx.items);
        }
        break;
    }

    case FSED_REQ_FLUSH: {
        pthread_mutex_lock(&g_subs_lock);
        sub_flush_locked(s);
        int dead = s->dead;
        pthread_mutex_unlock(&g_subs_lock);
        if (dead) {
            rc = -1;
        } else {
            fsed_event_id_resp_t resp = { current_event_id() };
            rc = send_frame(s->fd, FSED_RESP_FLUSHED, hdr.seq, &resp, sizeof(resp));
        }
        break;
    }

    default: {
        fsed_status_resp_t resp = { EINVAL, 0 };
        rc = send_frame(s->fd, FSED_RESP_ERR, hdr.seq, &resp, sizeof(resp));
        break;
    }
    }

    free(payload);
    return rc;
}

/* =========================================================================
 * Main Daemon Entry Point
 * ========================================================================= */

static int adopt_launchd_listen_socket(void) {
    int *fds = NULL;
    size_t cnt = 0;
    int err = launch_activate_socket("Listeners", &fds, &cnt);
    if (err != 0 || fds == NULL || cnt == 0) {
        free(fds);
        return -1;
    }
    int fd = fds[0];
    for (size_t i = 1; i < cnt; i++) {
        if (fds[i] >= 0)
            close(fds[i]);
    }
    free(fds);
    if (fd < 0)
        return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    return fd;
}

static int setup_listen_socket(const char *path) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);

    unlink(path);
    struct sockaddr_un sun;
    memset(&sun, 0, sizeof(sun));
    sun.sun_family = AF_UNIX;
    snprintf(sun.sun_path, sizeof(sun.sun_path), "%s", path);

    if (bind(fd, (struct sockaddr *)&sun, sizeof(sun)) != 0) {
        fprintf(stderr, "fseventsd: bind(%s) failed: %s\n", path, strerror(errno));
        close(fd);
        return -1;
    }
    chmod(path, 0666);

    if (listen(fd, 64) != 0) {
        fprintf(stderr, "fseventsd: listen(%s) failed: %s\n", path, strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

int main(int argc, char **argv) {
    int custom_sock = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--sock") == 0 && i + 1 < argc) {
            snprintf(g_sock_path, sizeof(g_sock_path), "%s", argv[++i]);
            custom_sock = 1;
        } else if (strcmp(argv[i], "--db-dir") == 0 && i + 1 < argc) {
            snprintf(g_db_dir, sizeof(g_db_dir), "%s", argv[++i]);
        }
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGTERM, handle_signal);
    signal(SIGINT, handle_signal);

    if (pipe(g_wakeup_pipe) != 0) {
        fprintf(stderr, "fseventsd: pipe() failed: %s\n", strerror(errno));
        return 1;
    }
    fcntl(g_wakeup_pipe[0], F_SETFL, O_NONBLOCK);
    fcntl(g_wakeup_pipe[1], F_SETFL, O_NONBLOCK);
    fcntl(g_wakeup_pipe[0], F_SETFD, FD_CLOEXEC);
    fcntl(g_wakeup_pipe[1], F_SETFD, FD_CLOEXEC);

    uint64_t persisted_max_id = 0;
    g_journal = fsed_journal_open(g_db_dir, &persisted_max_id);
    if (!g_journal) {
        fprintf(stderr, "fseventsd: failed to open journal at %s\n", g_db_dir);
        return 1;
    }
    g_event_id = persisted_max_id;

    int clone_fd = open_kernel_fsevents();
    if (clone_fd < 0) {
        fsed_journal_close(g_journal);
        return 1;
    }

    int listen_fd = -1;
    int adopted_socket = 0;
    if (!custom_sock) {
        listen_fd = adopt_launchd_listen_socket();
        if (listen_fd >= 0)
            adopted_socket = 1;
    }
    if (listen_fd < 0)
        listen_fd = setup_listen_socket(g_sock_path);
    if (listen_fd < 0) {
        close(clone_fd);
        fsed_journal_close(g_journal);
        return 1;
    }

    pthread_t reader_tid;
    if (pthread_create(&reader_tid, NULL, kernel_reader_thread, &clone_fd) != 0) {
        fprintf(stderr, "fseventsd: pthread_create failed\n");
        close(listen_fd);
        close(clone_fd);
        fsed_journal_close(g_journal);
        return 1;
    }

    fprintf(stderr, "fseventsd: started (sock=%s db=%s start_id=%llu adopted=%d)\n", g_sock_path,
            g_db_dir, (unsigned long long)g_event_id, adopted_socket);

    while (g_running) {
        /* Compute poll set & nearest coalescing flush deadline */
        size_t nsubs = 0;
        uint64_t now_ms = now_mono_ms();
        int timeout_ms = -1;

        pthread_mutex_lock(&g_subs_lock);
        for (subscriber_t *s = g_subs; s != NULL; s = s->next) {
            if (!s->dead) {
                nsubs++;
                if (s->has_deadline) {
                    int rem = (s->flush_deadline_ms <= now_ms)
                        ? 0 : (int)(s->flush_deadline_ms - now_ms);
                    if (timeout_ms < 0 || rem < timeout_ms)
                        timeout_ms = rem;
                }
            }
        }

        size_t nfds = 2 + nsubs;
        struct pollfd *pfds = calloc(nfds, sizeof(*pfds));
        subscriber_t **pmap = calloc(nfds, sizeof(*pmap));
        if (!pfds || !pmap) {
            free(pfds);
            free(pmap);
            pthread_mutex_unlock(&g_subs_lock);
            usleep(10000);
            continue;
        }

        pfds[0].fd     = listen_fd;
        pfds[0].events = POLLIN;
        pfds[1].fd     = g_wakeup_pipe[0];
        pfds[1].events = POLLIN;

        size_t idx = 2;
        for (subscriber_t *s = g_subs; s != NULL; s = s->next) {
            if (!s->dead && idx < nfds) {
                pfds[idx].fd     = s->fd;
                pfds[idx].events = POLLIN;
                pmap[idx]        = s;
                idx++;
            }
        }
        pthread_mutex_unlock(&g_subs_lock);

        int pr = poll(pfds, (nfds_t)idx, timeout_ms);
        if (pr < 0 && errno != EINTR)
            break;

        /* Drain wakeup pipe */
        if (pr > 0 && (pfds[1].revents & POLLIN)) {
            char drain[64];
            while (read(g_wakeup_pipe[0], drain, sizeof(drain)) > 0) {}
        }

        /* Accept new client connections */
        if (pr > 0 && (pfds[0].revents & POLLIN)) {
            int cfd = accept(listen_fd, NULL, NULL);
            if (cfd >= 0) {
                int one = 1;
                setsockopt(cfd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
                fcntl(cfd, F_SETFD, FD_CLOEXEC);
                subscriber_t *ns = calloc(1, sizeof(*ns));
                if (ns) {
                    ns->fd = cfd;
                    pthread_mutex_lock(&g_subs_lock);
                    ns->next = g_subs;
                    g_subs = ns;
                    pthread_mutex_unlock(&g_subs_lock);
                } else {
                    close(cfd);
                }
            }
        }

        /* Service client requests */
        if (pr > 0) {
            for (size_t i = 2; i < idx; i++) {
                if (pfds[i].revents & (POLLIN | POLLHUP | POLLERR)) {
                    subscriber_t *s = pmap[i];
                    if ((pfds[i].revents & (POLLHUP | POLLERR)) &&
                        !(pfds[i].revents & POLLIN)) {
                        pthread_mutex_lock(&g_subs_lock);
                        s->dead = 1;
                        pthread_mutex_unlock(&g_subs_lock);
                    } else if (handle_client_message(s) != 0) {
                        pthread_mutex_lock(&g_subs_lock);
                        s->dead = 1;
                        pthread_mutex_unlock(&g_subs_lock);
                    }
                }
            }
        }

        free(pfds);
        free(pmap);

        /* Flush any subscribers whose coalescing deadline has elapsed, and
         * reap disconnected clients. */
        now_ms = now_mono_ms();
        pthread_mutex_lock(&g_subs_lock);
        for (subscriber_t *s = g_subs; s != NULL; s = s->next) {
            if (!s->dead && s->has_deadline && s->flush_deadline_ms <= now_ms)
                sub_flush_locked(s);
        }
        subscriber_t **pp = &g_subs;
        while (*pp) {
            subscriber_t *cur = *pp;
            if (cur->dead) {
                *pp = cur->next;
                sub_free(cur);
            } else {
                pp = &cur->next;
            }
        }
        pthread_mutex_unlock(&g_subs_lock);
    }

    close(listen_fd);
    if (!adopted_socket)
        unlink(g_sock_path);
    close(clone_fd);
    pthread_cancel(reader_tid);
    pthread_join(reader_tid, NULL);

    pthread_mutex_lock(&g_subs_lock);
    while (g_subs) {
        subscriber_t *cur = g_subs;
        g_subs = cur->next;
        sub_free(cur);
    }
    pthread_mutex_unlock(&g_subs_lock);

    fsed_journal_close(g_journal);
    close(g_wakeup_pipe[0]);
    close(g_wakeup_pipe[1]);
    return 0;
}
