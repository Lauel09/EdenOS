/* SPDX-License-Identifier: MPL-2.0 */
/* Non-blocking batched ELOG v2 client transport + lock-free 64 KiB MPSC ring
 * + /var/run/logd.policy mmap reader for libsystem_trace.
 */

#include <stdarg.h>
#include "log_internal.h"
#include "logd_flusher_wake.h"
#include "../../../CoreServices/logd/c/elog_wire.h"
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define MPSC_RING_SIZE   65536u
#define MPSC_RING_MASK   (MPSC_RING_SIZE - 1u)
#define MPSC_BATCH_MAX   32768u
#define MPSC_SLOT_WRAP   0xFFFFFFFFu

/* Lock-free 64 KiB MPSC ring buffer:
 * Producers atomically reserve space using `tail` (monotonic u32) against `head`.
 * Each entry starts with a 4-byte _Atomic uint32_t header (0 = writing, len = ready,
 * MPSC_SLOT_WRAP = skip to offset 0). Only one consumer (protected by try-lock)
 * drains from `head` and sends batched datagrams up to 32 KiB via sendmsg().
 */
static uint8_t g_ring[MPSC_RING_SIZE];
static _Atomic uint32_t g_head = 0;
static _Atomic uint32_t g_tail = 0;
static _Atomic uint32_t g_dropped_count = 0;
static _Atomic int g_flusher_started = 0;
static _Atomic int g_flusher_stop = 0;
static _Atomic int g_atexit_registered = 0;
static logd_flusher_wake_t g_flusher_wake = LOGD_FLUSHER_WAKE_INIT;
static pthread_mutex_t g_consume_lock = PTHREAD_MUTEX_INITIALIZER;

static int g_logd_fd = -1;
static pthread_mutex_t g_logd_lock = PTHREAD_MUTEX_INITIALIZER;

/* Policy page mmap state (/var/run/logd.policy) */
static _Atomic(const elog_policy_page_t *) g_policy = NULL;
static _Atomic uint32_t g_policy_probe_cnt = 0;
static pthread_mutex_t g_policy_lock = PTHREAD_MUTEX_INITIALIZER;

static uint64_t get_mono_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static uint64_t get_wall_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static uint64_t get_tid_u64(void) {
    uint64_t tid = 0;
    if (pthread_threadid_np(NULL, &tid) == 0 && tid != 0)
        return tid;
    return (uint64_t)(uintptr_t)pthread_self();
}

static const elog_policy_page_t *ensure_policy_mapped(void) {
    const elog_policy_page_t *p = atomic_load_explicit(&g_policy, memory_order_acquire);
    if (p)
        return p;
    /* Avoid opening on every single call if logd hasn't created the policy file yet */
    uint32_t c = atomic_fetch_add_explicit(&g_policy_probe_cnt, 1, memory_order_relaxed);
    if ((c & 15u) != 0)
        return NULL;
    if (pthread_mutex_trylock(&g_policy_lock) != 0)
        return NULL;
    p = atomic_load_explicit(&g_policy, memory_order_acquire);
    if (!p) {
        const char *ppath = getenv("EDEN_LOGD_POLICY");
        if (!ppath || !*ppath)
            ppath = ELOG_POLICY_PATH;
        int fd = open(ppath, O_RDONLY | O_CLOEXEC);
        if (fd >= 0) {
            void *m = mmap(NULL, sizeof(elog_policy_page_t), PROT_READ, MAP_SHARED, fd, 0);
            close(fd);
            if (m != MAP_FAILED) {
                const elog_policy_page_t *mp = (const elog_policy_page_t *)m;
                if (mp->magic == ELOG_POLICY_MAGIC && mp->version == ELOG_POLICY_VERSION) {
                    atomic_store_explicit(&g_policy, mp, memory_order_release);
                    p = mp;
                } else {
                    munmap(m, sizeof(elog_policy_page_t));
                }
            }
        }
    }
    pthread_mutex_unlock(&g_policy_lock);
    return p;
}

__attribute__((visibility("hidden")))
bool _libtrace_show_private(const char *subsystem) {
    if (_libtrace_dt_mode())
        return true;
    const elog_policy_page_t *p = ensure_policy_mapped();
    if (!p)
        return false;
    uint32_t sc = __atomic_load_n(&p->sub_count, __ATOMIC_ACQUIRE);
    if (sc > 0 && subsystem && *subsystem) {
        for (uint32_t i = 0; i < ELOG_POLICY_MAX_SUB; i++) {
            if (p->subs[i].in_use && strcmp(p->subs[i].subsystem, subsystem) == 0) {
                uint8_t sp = __atomic_load_n(&p->subs[i].private_data, __ATOMIC_ACQUIRE);
                if (sp != ELOG_POLICY_INHERIT)
                    return sp != 0;
                break;
            }
        }
    }
    return __atomic_load_n(&p->private_data, __ATOMIC_ACQUIRE) != 0;
}

__attribute__((visibility("hidden")))
bool _libtrace_policy_debug_enabled(const char *subsystem) {
    const elog_policy_page_t *p = ensure_policy_mapped();
    if (!p)
        return false;
    uint32_t sc = __atomic_load_n(&p->sub_count, __ATOMIC_ACQUIRE);
    if (sc > 0 && subsystem && *subsystem) {
        for (uint32_t i = 0; i < ELOG_POLICY_MAX_SUB; i++) {
            if (p->subs[i].in_use && strcmp(p->subs[i].subsystem, subsystem) == 0) {
                uint8_t lv = __atomic_load_n(&p->subs[i].level, __ATOMIC_ACQUIRE);
                if (lv != ELOG_POLICY_INHERIT)
                    return lv == ELOG_LEVEL_DEBUG;
                break;
            }
        }
    }
    return __atomic_load_n(&p->default_level, __ATOMIC_ACQUIRE) == ELOG_LEVEL_DEBUG;
}

static int ensure_logd_socket(void) {
    int fd = __atomic_load_n(&g_logd_fd, __ATOMIC_ACQUIRE);
    if (fd >= 0)
        return fd;
    pthread_mutex_lock(&g_logd_lock);
    fd = g_logd_fd;
    if (fd < 0) {
        fd = socket(AF_UNIX, SOCK_DGRAM, 0);
        if (fd >= 0) {
            int fl = fcntl(fd, F_GETFL, 0);
            if (fl >= 0)
                (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
            int fdfl = fcntl(fd, F_GETFD, 0);
            if (fdfl >= 0)
                (void)fcntl(fd, F_SETFD, fdfl | FD_CLOEXEC);
            int snd = 131072;
            (void)setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &snd, sizeof(snd));
            __atomic_store_n(&g_logd_fd, fd, __ATOMIC_RELEASE);
        }
    }
    pthread_mutex_unlock(&g_logd_lock);
    return fd;
}

static void get_sock_addr(struct sockaddr_un *addr) {
    const char *sock_path = getenv("EDEN_LOGD_SOCK");
    if (!sock_path || !*sock_path)
        sock_path = ELOG_SOCK_PATH;
    memset(addr, 0, sizeof(*addr));
    addr->sun_family = AF_UNIX;
    strncpy(addr->sun_path, sock_path, sizeof(addr->sun_path) - 1);
}

/* Drain ring into batched sendmsg() datagrams (up to 32 KiB per syscall).
 * Never blocks; on EAGAIN/ENOBUFS records exact dropped frame count. */
static void drain_ring_once(bool try_only) {
    if (try_only) {
        if (pthread_mutex_trylock(&g_consume_lock) != 0)
            return;
    } else {
        pthread_mutex_lock(&g_consume_lock);
    }

    int fd = ensure_logd_socket();
    if (fd < 0) {
        pthread_mutex_unlock(&g_consume_lock);
        return;
    }

    struct sockaddr_un addr;
    get_sock_addr(&addr);

    struct iovec iovs[64];
    uint32_t head = atomic_load_explicit(&g_head, memory_order_relaxed);
    uint32_t tail = atomic_load_explicit(&g_tail, memory_order_acquire);

    while (head != tail) {
        int iov_cnt = 0;
        size_t batch_bytes = 0;
        uint32_t scan = head;
        uint32_t frames_in_batch = 0;

        while (scan != tail && iov_cnt < 64) {
            uint32_t off = scan & MPSC_RING_MASK;
            _Atomic uint32_t *hdr = (_Atomic uint32_t *)(void *)(g_ring + off);
            uint32_t rlen = atomic_load_explicit(hdr, memory_order_acquire);
            if (rlen == 0) {
                /* Producer still copying this record; stop batch here */
                break;
            }
            if (rlen == MPSC_SLOT_WRAP) {
                uint32_t rem = MPSC_RING_SIZE - off;
                if (iov_cnt > 0)
                    break;
                /* Clear wrap marker and advance head to start of ring */
                atomic_store_explicit(hdr, 0, memory_order_relaxed);
                scan += rem;
                head = scan;
                atomic_store_explicit(&g_head, head, memory_order_release);
                continue;
            }
            if (batch_bytes > 0 && batch_bytes + rlen > MPSC_BATCH_MAX)
                break;
            uint32_t aligned = (4u + rlen + 7u) & ~7u;
            iovs[iov_cnt].iov_base = g_ring + off + 4u;
            iovs[iov_cnt].iov_len = rlen;
            iov_cnt++;
            batch_bytes += rlen;
            frames_in_batch++;
            scan += aligned;
        }

        if (iov_cnt == 0)
            break;

        struct msghdr mh;
        memset(&mh, 0, sizeof(mh));
        mh.msg_name = &addr;
        mh.msg_namelen = (socklen_t)sizeof(addr);
        mh.msg_iov = iovs;
        mh.msg_iovlen = iov_cnt;

        ssize_t sent = sendmsg(fd, &mh, MSG_DONTWAIT);
        if (sent < 0) {
            atomic_fetch_add_explicit(&g_dropped_count, frames_in_batch, memory_order_relaxed);
        }

        /* Zero slot headers before releasing head */
        uint32_t clr = head;
        while (clr != scan) {
            uint32_t off = clr & MPSC_RING_MASK;
            _Atomic uint32_t *hdr = (_Atomic uint32_t *)(void *)(g_ring + off);
            uint32_t rlen = atomic_load_explicit(hdr, memory_order_relaxed);
            uint32_t aligned = (4u + rlen + 7u) & ~7u;
            atomic_store_explicit(hdr, 0, memory_order_relaxed);
            clr += aligned;
        }
        head = scan;
        atomic_store_explicit(&g_head, head, memory_order_release);
        tail = atomic_load_explicit(&g_tail, memory_order_acquire);
    }

    pthread_mutex_unlock(&g_consume_lock);
}

static bool flusher_has_work_or_stop(void *ctx) {
    (void)ctx;
    if (atomic_load_explicit(&g_flusher_stop, memory_order_acquire) != 0)
        return true;
    uint32_t head = atomic_load_explicit(&g_head, memory_order_acquire);
    uint32_t tail = atomic_load_explicit(&g_tail, memory_order_acquire);
    return head != tail;
}

static void *flusher_thread_main(void *arg) {
    (void)arg;
    logd_flusher_backoff_t backoff = LOGD_FLUSHER_BACKOFF_INIT;
    while (!atomic_load_explicit(&g_flusher_stop, memory_order_acquire)) {
        uint32_t head = atomic_load_explicit(&g_head, memory_order_acquire);
        uint32_t tail = atomic_load_explicit(&g_tail, memory_order_acquire);
        if (head != tail) {
            drain_ring_once(true);
            uint32_t head_after = atomic_load_explicit(&g_head, memory_order_acquire);
            if (head_after != head) {
                logd_flusher_backoff_reset(&backoff);
            } else if (head_after != atomic_load_explicit(&g_tail, memory_order_acquire) &&
                       !atomic_load_explicit(&g_flusher_stop, memory_order_acquire)) {
                logd_flusher_backoff_sleep(&backoff);
            }
            continue;
        }
        logd_flusher_backoff_reset(&backoff);
        (void)logd_flusher_wake_park_if_idle(&g_flusher_wake, flusher_has_work_or_stop, NULL);
    }
    drain_ring_once(false);
    return NULL;
}

static void on_process_exit(void) {
    atomic_store_explicit(&g_flusher_stop, 1, memory_order_release);
    (void)logd_flusher_wake_notify(&g_flusher_wake);
    drain_ring_once(false);
}

/* Called directly by Libsystem's libSystem_atfork_child() (init.c) on both
 * fork(2) and vfork(2) without lazy atfork registration. */
extern void _libtrace_fork_child(void);
__attribute__((visibility("default")))
void _libtrace_fork_child(void) {
    atomic_store_explicit(&g_flusher_started, 0, memory_order_relaxed);
    atomic_store_explicit(&g_flusher_stop, 0, memory_order_relaxed);
    atomic_store_explicit(&g_head, 0, memory_order_relaxed);
    atomic_store_explicit(&g_tail, 0, memory_order_relaxed);
    atomic_store_explicit(&g_dropped_count, 0, memory_order_relaxed);
    memset(g_ring, 0, sizeof(g_ring));
    logd_flusher_wake_reset_after_fork(&g_flusher_wake);
    pthread_mutex_init(&g_consume_lock, NULL);
    pthread_mutex_init(&g_logd_lock, NULL);
    pthread_mutex_init(&g_policy_lock, NULL);
}

static void ensure_flusher_started(void) {
    if (atomic_load_explicit(&g_flusher_started, memory_order_acquire))
        return;
    int expected = 0;
    if (atomic_compare_exchange_strong(&g_flusher_started, &expected, 1)) {
        int atexit_exp = 0;
        if (atomic_compare_exchange_strong(&g_atexit_registered, &atexit_exp, 1)) {
            atexit(on_process_exit);
        }
        (void)logd_flusher_wake_init(&g_flusher_wake);
        pthread_t tid;
        pthread_attr_t attr;
        if (pthread_attr_init(&attr) == 0) {
            pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
            (void)pthread_create(&tid, &attr, flusher_thread_main, NULL);
            pthread_attr_destroy(&attr);
        }
    }
}

__attribute__((visibility("hidden")))
void _libtrace_logd_flush(void) {
    int saved_errno = errno;
    drain_ring_once(false);
    errno = saved_errno;
}

/* Lock-free MPSC enqueue into 64 KiB ring. Never blocks, never sleeps. */
static bool mpsc_enqueue(const uint8_t *frame, uint32_t frame_len) {
    uint32_t aligned = (4u + frame_len + 7u) & ~7u;
    if (aligned >= MPSC_RING_SIZE - 8u)
        return false;

    for (;;) {
        uint32_t tail = atomic_load_explicit(&g_tail, memory_order_relaxed);
        uint32_t head = atomic_load_explicit(&g_head, memory_order_acquire);
        uint32_t used = tail - head;
        uint32_t off = tail & MPSC_RING_MASK;
        uint32_t rem = MPSC_RING_SIZE - off;

        if (rem < aligned) {
            /* Need wrap padding at end of ring */
            if (used + rem + aligned > MPSC_RING_SIZE) {
                atomic_fetch_add_explicit(&g_dropped_count, 1, memory_order_relaxed);
                return false;
            }
            if (atomic_compare_exchange_weak_explicit(
                    &g_tail, &tail, tail + rem,
                    memory_order_acq_rel, memory_order_relaxed)) {
                _Atomic uint32_t *whdr = (_Atomic uint32_t *)(void *)(g_ring + off);
                atomic_store_explicit(whdr, MPSC_SLOT_WRAP, memory_order_release);
            }
            continue;
        }

        if (used + aligned > MPSC_RING_SIZE) {
            atomic_fetch_add_explicit(&g_dropped_count, 1, memory_order_relaxed);
            return false;
        }

        if (atomic_compare_exchange_weak_explicit(
                &g_tail, &tail, tail + aligned,
                memory_order_acq_rel, memory_order_relaxed)) {
            memcpy(g_ring + off + 4u, frame, frame_len);
            _Atomic uint32_t *hdr = (_Atomic uint32_t *)(void *)(g_ring + off);
            atomic_store_explicit(hdr, frame_len, memory_order_release);
            (void)logd_flusher_wake_notify(&g_flusher_wake);
            return true;
        }
    }
}

static int g_nslog_hooked = 0;
static void try_install_nslog_hook(void);

__attribute__((visibility("hidden")))
bool
_libtrace_logd_send_v2(uint8_t source, uint8_t level, uint64_t activity_id,
    uint64_t parent_activity_id, uint64_t signpost_id, uint8_t signpost_type,
    uint8_t signpost_scope, const char *signpost_name, const char *subsystem,
    const char *category, const char *msg)
{
    if (!__atomic_load_n(&g_nslog_hooked, __ATOMIC_RELAXED))
        try_install_nslog_hook();
    int saved_errno = errno;
    ensure_flusher_started();

    const char *proc = getprogname();
    if (!proc) proc = "unknown";
    if (!subsystem) subsystem = proc;
    if (!category) category = "default";
    if (!msg) msg = "";
    if (!signpost_name) signpost_name = "";

    size_t sub_len = strnlen(subsystem, ELOG_MAX_SUB);
    size_t cat_len = strnlen(category, ELOG_MAX_CAT);
    size_t proc_len = strnlen(proc, ELOG_MAX_PROC);
    size_t msg_len = strnlen(msg, ELOG_MAX_MSG);
    size_t spn_len = strnlen(signpost_name, ELOG_MAX_SPNAME);
    size_t payload_end = ELOG_HEADER_SIZE_V2 + sub_len + cat_len + proc_len + msg_len + spn_len;
    size_t total_len = payload_end + ELOG_TRAILER_SIZE;

    uint32_t dropped = atomic_exchange_explicit(&g_dropped_count, 0, memory_order_acq_rel);
    uint16_t dropped_u16 = dropped > 65535u ? 65535u : (uint16_t)dropped;
    uint8_t flags = dropped_u16 > 0 ? ELOG_FLAG_DROPPED_BEFORE : 0;

    uint8_t frame[ELOG_HEADER_SIZE_V2 + ELOG_MAX_SUB + ELOG_MAX_CAT + ELOG_MAX_PROC +
                  ELOG_MAX_MSG + ELOG_MAX_SPNAME + ELOG_TRAILER_SIZE];
    frame[0] = ELOG_MAGIC_0;
    frame[1] = ELOG_MAGIC_1;
    frame[2] = ELOG_MAGIC_2;
    frame[3] = ELOG_MAGIC_3;
    frame[4] = ELOG_VERSION_V2;
    frame[5] = flags;
    frame[6] = source;
    frame[7] = level;

    elog_put_u64_le(frame + 8, 0);               /* boot_id (stamped by logd) */
    elog_put_u64_le(frame + 16, 0);              /* seq (stamped by logd) */
    elog_put_u64_le(frame + 24, get_mono_ns());
    elog_put_u64_le(frame + 32, get_wall_ns());
    elog_put_u32_le(frame + 40, (uint32_t)getpid());
    elog_put_u64_le(frame + 44, get_tid_u64());
    elog_put_u32_le(frame + 52, (uint32_t)geteuid());
    elog_put_u64_le(frame + 56, activity_id);
    elog_put_u64_le(frame + 64, signpost_id);
    elog_put_u16_le(frame + 72, (uint16_t)sub_len);
    elog_put_u16_le(frame + 74, (uint16_t)cat_len);
    elog_put_u16_le(frame + 76, (uint16_t)proc_len);
    elog_put_u16_le(frame + 78, (uint16_t)msg_len);

    /* ELOG v2 extension header (80..94) */
    frame[80] = signpost_type;
    frame[81] = signpost_scope;
    elog_put_u16_le(frame + 82, dropped_u16);
    elog_put_u64_le(frame + 84, parent_activity_id);
    elog_put_u16_le(frame + 92, (uint16_t)spn_len);

    size_t off = ELOG_HEADER_SIZE_V2;
    memcpy(frame + off, subsystem, sub_len); off += sub_len;
    memcpy(frame + off, category, cat_len); off += cat_len;
    memcpy(frame + off, proc, proc_len); off += proc_len;
    memcpy(frame + off, msg, msg_len); off += msg_len;
    memcpy(frame + off, signpost_name, spn_len); off += spn_len;

    uint32_t crc = elog_crc32_c(frame, payload_end);
    elog_put_u32_le(frame + payload_end, crc);

    bool ok = mpsc_enqueue(frame, (uint32_t)total_len);
    if (!ok) {
        /* Restore any previously claimed drop count so it is never lost */
        if (dropped > 0)
            atomic_fetch_add_explicit(&g_dropped_count, dropped, memory_order_relaxed);
        /* Do not spam stderr on flood ring overflow when logd socket is active */
        if (__atomic_load_n(&g_logd_fd, __ATOMIC_RELAXED) >= 0)
            ok = true;
    } else if (level >= ELOG_LEVEL_ERROR) {
        /* Immediate non-blocking flush on Error / Fault */
        drain_ring_once(true);
    }

    errno = saved_errno;
    return ok;
}

__attribute__((visibility("hidden")))
bool
_libtrace_logd_send(uint8_t source, uint8_t level, uint64_t activity_id,
    uint64_t signpost_id, const char *subsystem, const char *category,
    const char *msg)
{
    return _libtrace_logd_send_v2(source, level, activity_id, 0, signpost_id,
        0, 0, "", subsystem, category, msg);
}

/* NSLog bridge: transparently hooks Foundation's _NSSetLogCStringFunction when
 * Foundation is loaded into the process, forwarding NSLog messages to logd
 * while preserving Foundation's existing stderr output. */
typedef void (*nslog_cstring_fn_t)(const char *string, unsigned length, signed char withSyslogBanner);
typedef nslog_cstring_fn_t (*get_nslog_fn_t)(void);
typedef void (*set_nslog_fn_t)(nslog_cstring_fn_t proc);

static nslog_cstring_fn_t g_prev_nslog_fn = NULL;

static void
logd_nslog_bridge(const char *string, unsigned length, signed char withSyslogBanner)
{
    if (string && length > 0 && !(os_trace_get_mode() & 256)) {
        char buf[1024];
        size_t n = length < (sizeof(buf) - 1) ? length : (sizeof(buf) - 1);
        memcpy(buf, string, n);
        buf[n] = '\0';
        (void)_libtrace_logd_send_v2(ELOG_SOURCE_OS_LOG, ELOG_LEVEL_DEFAULT, 0, 0, 0,
            0, 0, "", getprogname(), "NSLog", buf);
    }
    if (g_prev_nslog_fn && g_prev_nslog_fn != logd_nslog_bridge) {
        g_prev_nslog_fn(string, length, withSyslogBanner);
    }
}

static void
try_install_nslog_hook(void)
{
    if (__atomic_load_n(&g_nslog_hooked, __ATOMIC_ACQUIRE))
        return;
    get_nslog_fn_t getter = (get_nslog_fn_t)dlsym(RTLD_DEFAULT, "_NSLogCStringFunction");
    set_nslog_fn_t setter = (set_nslog_fn_t)dlsym(RTLD_DEFAULT, "_NSSetLogCStringFunction");
    if (!getter || !setter)
        return;
    if (__atomic_exchange_n(&g_nslog_hooked, 1, __ATOMIC_ACQ_REL) != 0)
        return;
    nslog_cstring_fn_t prev = getter();
    if (prev != logd_nslog_bridge) {
        g_prev_nslog_fn = prev;
        setter(logd_nslog_bridge);
    }
}

static void
on_dyld_image_added(const struct mach_header *mh, intptr_t vmaddr_slide)
{
    (void)mh;
    (void)vmaddr_slide;
    if (!__atomic_load_n(&g_nslog_hooked, __ATOMIC_RELAXED))
        try_install_nslog_hook();
}

static int g_dyld_hook_registered = 0;

__attribute__((visibility("hidden")))
void
_libtrace_install_nslog_hook(void)
{
    try_install_nslog_hook();
    if (!__atomic_load_n(&g_nslog_hooked, __ATOMIC_RELAXED) &&
        __atomic_exchange_n(&g_dyld_hook_registered, 1, __ATOMIC_ACQ_REL) == 0) {
        _dyld_register_func_for_add_image(on_dyld_image_added);
    }
}
