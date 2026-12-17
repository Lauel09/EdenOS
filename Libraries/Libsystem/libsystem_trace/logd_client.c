/* SPDX-License-Identifier: MPL-2.0 */
/* Thin non-blocking C client bridge from libsystem_trace to /var/run/logd.sock.
 * Encodes ELOG v1 binary frames (80-byte LE header + variable UTF-8 fields + CRC32).
 * Zero crash if logd is not yet running; callers fall back to stderr during early boot.
 */

#include <stdarg.h>
#include "log_internal.h"
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define ELOG_VERSION 1
#define ELOG_HEADER_SIZE 80
#define ELOG_TRAILER_SIZE 4
#define ELOG_MAX_SUB 255
#define ELOG_MAX_CAT 255
#define ELOG_MAX_PROC 255
#define ELOG_MAX_MSG 4096
#define ELOG_DEFAULT_SOCK "/var/run/logd.sock"

static int g_logd_fd = -1;
static pthread_mutex_t g_logd_lock = PTHREAD_MUTEX_INITIALIZER;

static uint32_t elog_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint32_t)data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

static void put_u16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void put_u64_le(uint8_t *p, uint64_t v) {
    put_u32_le(p, (uint32_t)(v & 0xFFFFFFFFu));
    put_u32_le(p + 4, (uint32_t)(v >> 32));
}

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
            __atomic_store_n(&g_logd_fd, fd, __ATOMIC_RELEASE);
        }
    }
    pthread_mutex_unlock(&g_logd_lock);
    return fd;
}

static int g_nslog_hooked = 0;
static void try_install_nslog_hook(void);

__attribute__((visibility("hidden")))
bool
_libtrace_logd_send(uint8_t source, uint8_t level, uint64_t activity_id,
    uint64_t signpost_id, const char *subsystem, const char *category,
    const char *msg)
{
    if (!__atomic_load_n(&g_nslog_hooked, __ATOMIC_RELAXED))
        try_install_nslog_hook();
    int saved_errno = errno;
    int fd = ensure_logd_socket();
    if (fd < 0) {
        errno = saved_errno;
        return false;
    }

    const char *proc = getprogname();
    if (!proc)
        proc = "unknown";
    if (!subsystem)
        subsystem = proc;
    if (!category)
        category = "default";
    if (!msg)
        msg = "";

    size_t sub_len = strnlen(subsystem, ELOG_MAX_SUB);
    size_t cat_len = strnlen(category, ELOG_MAX_CAT);
    size_t proc_len = strnlen(proc, ELOG_MAX_PROC);
    size_t msg_len = strnlen(msg, ELOG_MAX_MSG);
    size_t payload_end = ELOG_HEADER_SIZE + sub_len + cat_len + proc_len + msg_len;
    size_t total_len = payload_end + ELOG_TRAILER_SIZE;

    uint8_t frame[ELOG_HEADER_SIZE + ELOG_MAX_SUB + ELOG_MAX_CAT + ELOG_MAX_PROC + ELOG_MAX_MSG + ELOG_TRAILER_SIZE];
    frame[0] = 0x45; /* 'E' */
    frame[1] = 0x4C; /* 'L' */
    frame[2] = 0x4F; /* 'O' */
    frame[3] = 0x47; /* 'G' */
    frame[4] = ELOG_VERSION;
    frame[5] = 0;
    frame[6] = source;
    frame[7] = level;

    put_u64_le(frame + 8, 0);               /* boot_id (stamped by logd) */
    put_u64_le(frame + 16, 0);              /* seq (stamped by logd) */
    put_u64_le(frame + 24, get_mono_ns());
    put_u64_le(frame + 32, get_wall_ns());
    put_u32_le(frame + 40, (uint32_t)getpid());
    put_u64_le(frame + 44, get_tid_u64());
    put_u32_le(frame + 52, (uint32_t)geteuid());
    put_u64_le(frame + 56, activity_id);
    put_u64_le(frame + 64, signpost_id);
    put_u16_le(frame + 72, (uint16_t)sub_len);
    put_u16_le(frame + 74, (uint16_t)cat_len);
    put_u16_le(frame + 76, (uint16_t)proc_len);
    put_u16_le(frame + 78, (uint16_t)msg_len);

    size_t off = ELOG_HEADER_SIZE;
    memcpy(frame + off, subsystem, sub_len); off += sub_len;
    memcpy(frame + off, category, cat_len); off += cat_len;
    memcpy(frame + off, proc, proc_len); off += proc_len;
    memcpy(frame + off, msg, msg_len); off += msg_len;

    uint32_t crc = elog_crc32(frame, payload_end);
    put_u32_le(frame + payload_end, crc);

    const char *sock_path = getenv("EDEN_LOGD_SOCK");
    if (!sock_path || !*sock_path)
        sock_path = ELOG_DEFAULT_SOCK;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, sock_path, sizeof(addr.sun_path) - 1);

    ssize_t sent = sendto(fd, frame, total_len, MSG_DONTWAIT,
        (struct sockaddr *)&addr, (socklen_t)sizeof(addr));
    errno = saved_errno;
    return sent == (ssize_t)total_len;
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
        (void)_libtrace_logd_send(1 /* os_log */, 2 /* default */, 0, 0,
            getprogname(), "NSLog", buf);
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
