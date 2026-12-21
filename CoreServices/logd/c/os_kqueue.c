/* SPDX-License-Identifier: MPL-2.0 */
/* Non-blocking kqueue + AF_UNIX + /dev/klog + /var/run/syslog transport for EdenOS logd.
 * Wire decoding, CRC32, O(1) 16 MiB circular ring, klog/syslog parsing, and stats
 * live in strict Denim (CoreServices/logd/src/); zstd-blocked segments, SQLite WAL
 * Bloom index, and /var/run/logd.policy live in elog_store.c.
 */

#define main denim_logd_selftest_main
#include "logd_denim.c"
#undef main

#include "elog_wire.h"
#include "elog_store.h"

#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/event.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define MAX_CLIENTS       64
#define CLIENT_Q_MAX      (2 * 1024 * 1024)
#define KLOG_BUF_SIZE     8192
#define DGRAM_BUF_SIZE    65536
#define SYSLOG_BUF_SIZE   8192

typedef struct {
    int fd;
    bool is_stream;
    bool close_after_flush;
    bool write_armed;
    uint8_t *qbuf;
    size_t qcap;
    size_t qhead;
    size_t qtail;
    uint32_t dropped_since_marker;
} client_t;

static client_t g_clients[MAX_CLIENTS];
static int g_kq = -1;

static uint64_t now_mono_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static uint64_t now_wall_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void set_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0)
        (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

static void clear_nonblock(int fd) {
    int fl = fcntl(fd, F_GETFL, 0);
    if (fl >= 0 && (fl & O_NONBLOCK))
        (void)fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
}

static uint64_t load_or_create_boot_id(const char *path) {
    FILE *f = fopen(path, "r");
    if (f) {
        unsigned long long v = 0;
        if (fscanf(f, "%llx", &v) == 1 && v != 0) {
            fclose(f);
            return (uint64_t)v;
        }
        fclose(f);
    }
    uint64_t id = now_wall_ns() ^ ((uint64_t)getpid() << 32) ^ 0x4544454E4C4F47ULL;
    if (id == 0)
        id = 1;
    f = fopen(path, "w");
    if (f) {
        fprintf(f, "%016llx\n", (unsigned long long)id);
        fclose(f);
    }
    return id;
}

static int bind_unix_socket(const char *sock_path, int sock_type) {
    int fd = socket(AF_UNIX, sock_type, 0);
    if (fd < 0)
        return -1;

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(sock_path) >= sizeof(addr.sun_path)) {
        close(fd);
        return -1;
    }
    strncpy(addr.sun_path, sock_path, sizeof(addr.sun_path) - 1);
    (void)unlink(sock_path);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    (void)chmod(sock_path, 0666);

    if (sock_type == SOCK_DGRAM) {
        int rcv = 524288;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcv, sizeof(rcv));
    } else if (sock_type == SOCK_STREAM) {
        if (listen(fd, 32) != 0) {
            close(fd);
            return -1;
        }
    }
    set_nonblock(fd);
    return fd;
}

/* ---- Non-blocking EVFILT_WRITE client queue ---- */

static void clients_init(void) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        g_clients[i].fd = -1;
    }
}

static void client_arm_write(client_t *c, bool arm) {
    if (c->fd < 0 || c->write_armed == arm || g_kq < 0)
        return;
    struct kevent ev;
    EV_SET(&ev, (uintptr_t)c->fd, EVFILT_WRITE,
           arm ? (EV_ADD | EV_ENABLE) : EV_DELETE, 0, 0, c);
    if (kevent(g_kq, &ev, 1, NULL, 0, NULL) == 0 || !arm) {
        c->write_armed = arm;
    }
}

static void client_close(client_t *c) {
    if (!c || c->fd < 0)
        return;
    client_arm_write(c, false);
    close(c->fd);
    free(c->qbuf);
    memset(c, 0, sizeof(*c));
    c->fd = -1;
}

static client_t *client_alloc(int fd, bool is_stream, bool close_after_flush) {
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].fd < 0) {
            client_t *c = &g_clients[i];
            memset(c, 0, sizeof(*c));
            c->fd = fd;
            c->is_stream = is_stream;
            c->close_after_flush = close_after_flush;
            return c;
        }
    }
    return NULL;
}

static void client_flush_nonblock(client_t *c) {
    if (!c || c->fd < 0)
        return;
    while (c->qhead < c->qtail) {
        ssize_t n = send(c->fd, c->qbuf + c->qhead, c->qtail - c->qhead, MSG_DONTWAIT);
        if (n > 0) {
            c->qhead += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            client_arm_write(c, true);
            return;
        } else {
            client_close(c);
            return;
        }
    }
    c->qhead = 0;
    c->qtail = 0;
    client_arm_write(c, false);
    if (c->close_after_flush) {
        client_close(c);
    }
}

static bool client_enqueue_raw(client_t *c, const uint8_t *data, size_t len) {
    if (!c || c->fd < 0 || len == 0)
        return false;

    /* Fast path: queue empty, try direct non-blocking send first (< 5ms p99) */
    if (c->qhead == c->qtail) {
        ssize_t n = send(c->fd, data, len, MSG_DONTWAIT);
        if (n == (ssize_t)len) {
            if (c->close_after_flush)
                client_close(c);
            return true;
        }
        if (n > 0) {
            data += (size_t)n;
            len -= (size_t)n;
        } else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            client_close(c);
            return false;
        }
    }

    /* Compact head if needed */
    if (c->qhead > 0 && c->qtail + len > c->qcap) {
        size_t rem = c->qtail - c->qhead;
        memmove(c->qbuf, c->qbuf + c->qhead, rem);
        c->qhead = 0;
        c->qtail = rem;
    }

    size_t pending = c->qtail - c->qhead;
    if (c->is_stream && pending + len > CLIENT_Q_MAX) {
        return false;
    }
    if (c->qtail + len > c->qcap) {
        size_t ncap = c->qcap ? c->qcap * 2 : 16384;
        while (ncap < c->qtail + len)
            ncap *= 2;
        uint8_t *nb = (uint8_t *)realloc(c->qbuf, ncap);
        if (!nb)
            return false;
        c->qbuf = nb;
        c->qcap = ncap;
    }
    memcpy(c->qbuf + c->qtail, data, len);
    c->qtail += len;
    client_arm_write(c, true);
    return true;
}

static size_t build_dropped_marker_frame(uint8_t *out, uint64_t boot_id, uint32_t dropped) {
    char msg[96];
    int mlen = snprintf(msg, sizeof(msg), "DROPPED %u messages (slow reader)", dropped);
    if (mlen < 0) mlen = 0;
    const char *sub = "com.apple.logd";
    const char *cat = "stream";
    const char *proc = "logd";
    uint16_t sub_len = (uint16_t)strlen(sub);
    uint16_t cat_len = (uint16_t)strlen(cat);
    uint16_t proc_len = (uint16_t)strlen(proc);
    uint16_t msg_len = (uint16_t)mlen;
    size_t payload_end = ELOG_HEADER_SIZE_V2 + sub_len + cat_len + proc_len + msg_len;

    out[0] = ELOG_MAGIC_0;
    out[1] = ELOG_MAGIC_1;
    out[2] = ELOG_MAGIC_2;
    out[3] = ELOG_MAGIC_3;
    out[4] = ELOG_VERSION_V2;
    out[5] = ELOG_FLAG_DROPPED_BEFORE;
    out[6] = ELOG_SOURCE_OS_LOG;
    out[7] = ELOG_LEVEL_ERROR;
    elog_put_u64_le(out + 8, boot_id);
    elog_put_u64_le(out + 16, 0);
    elog_put_u64_le(out + 24, now_mono_ns());
    elog_put_u64_le(out + 32, now_wall_ns());
    elog_put_u32_le(out + 40, (uint32_t)getpid());
    elog_put_u64_le(out + 44, 0);
    elog_put_u32_le(out + 52, 0);
    elog_put_u64_le(out + 56, 0);
    elog_put_u64_le(out + 64, 0);
    elog_put_u16_le(out + 72, sub_len);
    elog_put_u16_le(out + 74, cat_len);
    elog_put_u16_le(out + 76, proc_len);
    elog_put_u16_le(out + 78, msg_len);
    out[80] = 0;
    out[81] = 0;
    elog_put_u16_le(out + 82, dropped > 65535u ? 65535u : (uint16_t)dropped);
    elog_put_u64_le(out + 84, 0);
    elog_put_u16_le(out + 92, 0);

    size_t off = ELOG_HEADER_SIZE_V2;
    memcpy(out + off, sub, sub_len); off += sub_len;
    memcpy(out + off, cat, cat_len); off += cat_len;
    memcpy(out + off, proc, proc_len); off += proc_len;
    memcpy(out + off, msg, msg_len); off += msg_len;
    elog_put_u32_le(out + payload_end, elog_crc32_c(out, payload_end));
    return payload_end + ELOG_TRAILER_SIZE;
}

static void broadcast_frame(uint64_t boot_id, const uint8_t *frame, size_t len) {
    if (!frame || len == 0)
        return;
    uint8_t packet[4 + ELOG_MAX_FRAME_SIZE];
    if (len > ELOG_MAX_FRAME_SIZE)
        return;
    elog_put_u32_le(packet, (uint32_t)len);
    memcpy(packet + 4, frame, len);
    size_t plen = 4 + len;

    for (int i = 0; i < MAX_CLIENTS; i++) {
        client_t *c = &g_clients[i];
        if (c->fd < 0 || !c->is_stream)
            continue;
        if (c->dropped_since_marker > 0 && (c->qtail - c->qhead) < CLIENT_Q_MAX / 2) {
            uint8_t mframe[512];
            size_t mlen = build_dropped_marker_frame(mframe, boot_id, c->dropped_since_marker);
            uint8_t mpkt[4 + 512];
            elog_put_u32_le(mpkt, (uint32_t)mlen);
            memcpy(mpkt + 4, mframe, mlen);
            if (client_enqueue_raw(c, mpkt, 4 + mlen))
                c->dropped_since_marker = 0;
        }
        if (!client_enqueue_raw(c, packet, plen)) {
            if (c->fd >= 0)
                c->dropped_since_marker++;
        }
    }
}

static void on_ingested_frame(elog_store_t *store, uint64_t boot_id,
                              const uint8_t *frame, size_t len) {
    if (!frame || len == 0)
        return;
    if (store)
        elog_store_append(store, frame, len);
    broadcast_frame(boot_id, frame, len);
}

/* ---- /dev/klog & proc_kmsgbuf ---- */

static void drain_klog(int kfd, denim_ty_logd_Engine *eng, elog_store_t *store,
                       char *kbuf, size_t *klen) {
    if (kfd < 0)
        return;
    for (;;) {
        if (*klen >= KLOG_BUF_SIZE - 1)
            *klen = 0;
        ssize_t n = read(kfd, kbuf + *klen, KLOG_BUF_SIZE - 1 - *klen);
        if (n <= 0)
            break;
        *klen += (size_t)n;
        kbuf[*klen] = '\0';

        char *start = kbuf;
        char *nl = NULL;
        while ((nl = strchr(start, '\n')) != NULL) {
            size_t line_len = (size_t)(nl - start);
            if (line_len > 0) {
                denim_rt_str line = { .data = start, .len = (intptr_t)line_len, .alloc = NULL };
                denim_rt_list_u8 out = denim_fn_logd_engine_ingest_klog(
                    eng, line, now_mono_ns(), now_wall_ns());
                if (out.len > 0 && out.data != NULL) {
                    on_ingested_frame(store, eng->f_boot_id, out.data, (size_t)out.len);
                }
                denim_rt_drop_list_u8(&out);
            }
            start = nl + 1;
        }
        size_t rem = (size_t)((kbuf + *klen) - start);
        if (rem > 0 && start != kbuf)
            memmove(kbuf, start, rem);
        *klen = rem;
    }
}

extern int proc_kmsgbuf(void *buffer, uint32_t buffersize);

static void ingest_kmsgbuf_snapshot(denim_ty_logd_Engine *eng, elog_store_t *store) {
    if (eng->f_stats.f_src_kernel > 0)
        return;
    uint32_t cap = 65536;
    char *buf = (char *)malloc(cap + 1);
    if (!buf)
        return;
    int n = proc_kmsgbuf(buf, cap);
    if (n > 0) {
        if ((uint32_t)n > cap)
            n = (int)cap;
        buf[n] = '\0';
        char *start = buf;
        char *end = buf + n;
        while (start < end) {
            char *nl = (char *)memchr(start, '\n', (size_t)(end - start));
            size_t line_len = nl ? (size_t)(nl - start) : (size_t)(end - start);
            if (line_len > 0) {
                denim_rt_str line = { .data = start, .len = (intptr_t)line_len, .alloc = NULL };
                denim_rt_list_u8 out = denim_fn_logd_engine_ingest_klog(
                    eng, line, now_mono_ns(), now_wall_ns());
                if (out.len > 0 && out.data != NULL) {
                    on_ingested_frame(store, eng->f_boot_id, out.data, (size_t)out.len);
                }
                denim_rt_drop_list_u8(&out);
            }
            if (!nl)
                break;
            start = nl + 1;
        }
    }
    free(buf);
}

/* ---- /var/run/syslog RFC 3164 datagram parser ---- */

static void ingest_syslog_datagram(denim_ty_logd_Engine *eng, elog_store_t *store,
                                   const char *raw, size_t len) {
    while (len > 0 && (raw[len - 1] == '\n' || raw[len - 1] == '\r' || raw[len - 1] == '\0'))
        len--;
    if (len == 0)
        return;

    uint8_t pri = 13; /* user.notice */
    const char *p = raw;
    const char *end = raw + len;

    if (p < end && *p == '<') {
        const char *q = p + 1;
        unsigned int val = 0;
        while (q < end && isdigit((unsigned char)*q) && val < 256) {
            val = val * 10u + (unsigned int)(*q - '0');
            q++;
        }
        if (q < end && *q == '>') {
            pri = (uint8_t)(val & 0xFFu);
            p = q + 1;
        }
    }

    /* Skip optional RFC 3164 timestamp "Mmm dd HH:MM:SS " (16 chars) */
    if ((size_t)(end - p) >= 16 &&
        isalpha((unsigned char)p[0]) && isalpha((unsigned char)p[1]) && isalpha((unsigned char)p[2]) &&
        p[3] == ' ' && p[6] == ' ' && p[9] == ':' && p[12] == ':' && p[15] == ' ') {
        p += 16;
    }

    while (p < end && *p == ' ')
        p++;

    /* Extract tag[pid]: message */
    char proc_name[64];
    proc_name[0] = '\0';
    uint32_t pid = 0;
    const char *colon = (const char *)memchr(p, ':', (size_t)(end - p));
    const char *msg = p;
    if (colon && (size_t)(colon - p) < 64) {
        const char *lb = (const char *)memchr(p, '[', (size_t)(colon - p));
        const char *tag_end = lb ? lb : colon;
        size_t tlen = (size_t)(tag_end - p);
        if (tlen >= sizeof(proc_name)) tlen = sizeof(proc_name) - 1;
        memcpy(proc_name, p, tlen);
        proc_name[tlen] = '\0';
        if (lb && lb + 1 < colon) {
            pid = (uint32_t)strtoul(lb + 1, NULL, 10);
        }
        msg = colon + 1;
        while (msg < end && *msg == ' ')
            msg++;
    }
    if (!proc_name[0])
        snprintf(proc_name, sizeof(proc_name), "syslog");

    denim_rt_str dproc = { .data = proc_name, .len = (intptr_t)strlen(proc_name), .alloc = NULL };
    denim_rt_str dmsg  = { .data = (char *)msg, .len = (intptr_t)(end - msg), .alloc = NULL };
    denim_rt_list_u8 out = denim_fn_logd_engine_ingest_syslog(
        eng, pri, pid, dproc, dmsg, now_mono_ns(), now_wall_ns());
    if (out.len > 0 && out.data != NULL) {
        on_ingested_frame(store, eng->f_boot_id, out.data, (size_t)out.len);
    }
    denim_rt_drop_list_u8(&out);
}

static void drain_syslog(int sfd, denim_ty_logd_Engine *eng, elog_store_t *store) {
    char buf[SYSLOG_BUF_SIZE];
    for (;;) {
        ssize_t n = recv(sfd, buf, sizeof(buf) - 1, 0);
        if (n <= 0)
            break;
        buf[n] = '\0';
        ingest_syslog_datagram(eng, store, buf, (size_t)n);
    }
}

/* ---- /var/run/logd.sock (supports single and batched multi-frame datagrams) ---- */

static void drain_dgram(int dfd, denim_ty_logd_Engine *eng, elog_store_t *store) {
    static uint8_t buf[DGRAM_BUF_SIZE];
    for (;;) {
        ssize_t n = recv(dfd, buf, sizeof(buf), 0);
        if (n <= 0)
            break;
        size_t off = 0;
        size_t total = (size_t)n;
        while (off < total) {
            size_t flen = elog_frame_expected_len(buf + off, total - off);
            if (flen == 0) {
                /* Fallback: pass remaining bytes to Denim decoder so drop stats update */
                denim_rt_view_u8 view = { .data = buf + off, .len = (intptr_t)(total - off) };
                denim_rt_list_u8 out = denim_fn_logd_engine_ingest_frame(
                    eng, view, now_mono_ns(), now_wall_ns());
                if (out.len > 0 && out.data != NULL)
                    on_ingested_frame(store, eng->f_boot_id, out.data, (size_t)out.len);
                denim_rt_drop_list_u8(&out);
                break;
            }
            denim_rt_view_u8 view = { .data = buf + off, .len = (intptr_t)flen };
            denim_rt_list_u8 out = denim_fn_logd_engine_ingest_frame(
                eng, view, now_mono_ns(), now_wall_ns());
            if (out.len > 0 && out.data != NULL)
                on_ingested_frame(store, eng->f_boot_id, out.data, (size_t)out.len);
            denim_rt_drop_list_u8(&out);
            off += flen;
        }
    }
}

/* ---- /var/run/logd.stream.sock (RING / STAT / STRM / FLSH / CONF) ---- */

static void handle_stream_accept(int lfd, denim_ty_logd_Engine *eng, elog_store_t *store) {
    for (;;) {
        int cfd = accept(lfd, NULL, NULL);
        if (cfd < 0)
            break;

        /* BSD/Darwin accept() inherits O_NONBLOCK from lfd; clear it so
         * SO_RCVTIMEO + MSG_WAITALL waits for the 4-byte command header. */
        clear_nonblock(cfd);
        struct timeval tv;
        tv.tv_sec = 5;
        tv.tv_usec = 0;
        (void)setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        char cmd[4];
        ssize_t n = recv(cfd, cmd, 4, MSG_WAITALL);

        if (n == 4 && memcmp(cmd, "RING", 4) == 0) {
            set_nonblock(cfd);
            denim_rt_list_u8 ring = denim_fn_logd_engine_dump_ring(*eng);
            client_t *c = client_alloc(cfd, false, true);
            if (c && ring.len > 0 && ring.data != NULL) {
                (void)client_enqueue_raw(c, ring.data, (size_t)ring.len);
            } else {
                if (c) client_close(c); else close(cfd);
            }
            denim_rt_drop_list_u8(&ring);
        } else if (n == 4 && memcmp(cmd, "STAT", 4) == 0) {
            set_nonblock(cfd);
            uint64_t scnt = 0, sbytes = 0;
            elog_store_get_totals(store, &scnt, &sbytes);
            eng->f_stats.f_segment_count = scnt;
            eng->f_stats.f_segment_bytes = sbytes;
            denim_rt_list_u8 st = denim_fn_logd_engine_dump_stats(*eng);
            client_t *c = client_alloc(cfd, false, true);
            if (c && st.len > 0 && st.data != NULL) {
                (void)client_enqueue_raw(c, st.data, (size_t)st.len);
            } else {
                if (c) client_close(c); else close(cfd);
            }
            denim_rt_drop_list_u8(&st);
        } else if (n == 4 && memcmp(cmd, "FLSH", 4) == 0) {
            set_nonblock(cfd);
            elog_store_flush(store, true);
            client_t *c = client_alloc(cfd, false, true);
            if (c) {
                (void)client_enqueue_raw(c, (const uint8_t *)"OK\n", 3);
            } else {
                close(cfd);
            }
        } else if (n == 4 && memcmp(cmd, "CONF", 4) == 0) {
            uint8_t lenbuf[4];
            char req[512];
            req[0] = '\0';
            if (recv(cfd, lenbuf, 4, MSG_WAITALL) == 4) {
                uint32_t rlen = elog_get_u32_le(lenbuf);
                if (rlen > 0 && rlen < sizeof(req)) {
                    if (recv(cfd, req, rlen, MSG_WAITALL) == (ssize_t)rlen)
                        req[rlen] = '\0';
                }
            }
            set_nonblock(cfd);
            char reply[2048];
            size_t rsz = elog_store_handle_config(store, req, reply, sizeof(reply));
            client_t *c = client_alloc(cfd, false, true);
            if (c && rsz > 0) {
                (void)client_enqueue_raw(c, (const uint8_t *)reply, rsz);
            } else {
                if (c) client_close(c); else close(cfd);
            }
        } else if (n == 4 && memcmp(cmd, "STRM", 4) == 0) {
            /* "STRM" live subscriber */
            set_nonblock(cfd);
            client_t *c = client_alloc(cfd, true, false);
            if (!c) {
                close(cfd);
            }
        } else {
            close(cfd);
        }
    }
}

static volatile sig_atomic_t g_stop = 0;

static void on_term_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

int main(int argc, char **argv) {
    const char *journal_dir = ELOG_DIAG_DIR;
    const char *dgram_path = ELOG_SOCK_PATH;
    const char *stream_path = ELOG_STREAM_SOCK_PATH;
    const char *syslog_path = ELOG_SYSLOG_SOCK_PATH;
    const char *policy_path = ELOG_POLICY_PATH;
    const char *conf_path = ELOG_CONF_PATH;
    const char *klog_path = "/dev/klog";
    const char *boot_id_path = "/var/run/logd.boot_id";

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--selftest") == 0) {
            return denim_logd_selftest_main(argc, argv);
        } else if (strcmp(argv[i], "-j") == 0 && i + 1 < argc) {
            journal_dir = argv[++i];
        } else if (strcmp(argv[i], "-s") == 0 && i + 1 < argc) {
            dgram_path = argv[++i];
        } else if (strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
            stream_path = argv[++i];
        } else if (strcmp(argv[i], "-k") == 0 && i + 1 < argc) {
            klog_path = argv[++i];
        } else if (strcmp(argv[i], "-b") == 0 && i + 1 < argc) {
            boot_id_path = argv[++i];
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            policy_path = argv[++i];
        }
    }

    denim_rt_ignore_sigpipe();
    denim_rt_ctx_init();
    denim_rt_argv_init(argc, argv);
    clients_init();

    (void)mkdir("/var/run", 0755);
    (void)mkdir("/var/db", 0755);
    (void)mkdir(journal_dir, 0755);

    uint64_t boot_id = load_or_create_boot_id(boot_id_path);
    denim_rt_str jdir = { .data = journal_dir, .len = (intptr_t)strlen(journal_dir), .alloc = NULL };
    denim_ty_logd_Engine eng = denim_fn_logd_engine_init(jdir, boot_id);
    elog_store_t *store = elog_store_open(journal_dir, boot_id, policy_path, conf_path);

    int dfd = bind_unix_socket(dgram_path, SOCK_DGRAM);
    if (dfd < 0) {
        fprintf(stderr, "logd: failed to bind %s: %s\n", dgram_path, strerror(errno));
        return 1;
    }
    int lfd = bind_unix_socket(stream_path, SOCK_STREAM);
    if (lfd < 0) {
        fprintf(stderr, "logd: failed to bind %s: %s\n", stream_path, strerror(errno));
        close(dfd);
        return 1;
    }
    int sfd = bind_unix_socket(syslog_path, SOCK_DGRAM);
    /* Non-fatal if running in an unprivileged test sandbox without /var/run/syslog */

    int kfd = open(klog_path, O_RDONLY | O_NONBLOCK);
    g_kq = kqueue();
    if (g_kq < 0) {
        fprintf(stderr, "logd: kqueue failed: %s\n", strerror(errno));
        close(dfd);
        close(lfd);
        if (sfd >= 0) close(sfd);
        if (kfd >= 0) close(kfd);
        return 1;
    }

    struct kevent ev;
    EV_SET(&ev, (uintptr_t)dfd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
    (void)kevent(g_kq, &ev, 1, NULL, 0, NULL);
    EV_SET(&ev, (uintptr_t)lfd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
    (void)kevent(g_kq, &ev, 1, NULL, 0, NULL);
    if (sfd >= 0) {
        EV_SET(&ev, (uintptr_t)sfd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
        (void)kevent(g_kq, &ev, 1, NULL, 0, NULL);
    }

    bool klog_polled = false;
    if (kfd >= 0) {
        EV_SET(&ev, (uintptr_t)kfd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
        if (kevent(g_kq, &ev, 1, NULL, 0, NULL) < 0) {
            klog_polled = true;
        }
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_term_signal;
    sigemptyset(&sa.sa_mask);
    (void)sigaction(SIGTERM, &sa, NULL);
    (void)sigaction(SIGINT, &sa, NULL);

    char kbuf[KLOG_BUF_SIZE];
    size_t klen = 0;

    /* Initial boot-drain from /dev/klog + proc_kmsgbuf() fallback */
    drain_klog(kfd, &eng, store, kbuf, &klen);
    if (eng.f_stats.f_src_kernel == 0) {
        ingest_kmsgbuf_snapshot(&eng, store);
    }
    elog_store_flush(store, true);

    struct kevent out_evs[32];
    while (!g_stop) {
        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = 250000000L; /* 250ms tick for periodic zstd block flush & klog poll */
        int n = kevent(g_kq, NULL, 0, out_evs, 32, &ts);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        for (int i = 0; i < n; i++) {
            int fd = (int)out_evs[i].ident;
            if (out_evs[i].filter == EVFILT_WRITE) {
                client_t *c = (client_t *)out_evs[i].udata;
                if (c) client_flush_nonblock(c);
            } else if (fd == kfd) {
                drain_klog(kfd, &eng, store, kbuf, &klen);
            } else if (fd == dfd) {
                drain_dgram(dfd, &eng, store);
            } else if (fd == sfd) {
                drain_syslog(sfd, &eng, store);
            } else if (fd == lfd) {
                handle_stream_accept(lfd, &eng, store);
            }
        }
        if (klog_polled && kfd >= 0) {
            drain_klog(kfd, &eng, store, kbuf, &klen);
        }
        elog_store_tick(store, now_mono_ns());
    }

    for (int i = 0; i < MAX_CLIENTS; i++)
        client_close(&g_clients[i]);
    elog_store_close(store);
    if (kfd >= 0) close(kfd);
    if (sfd >= 0) close(sfd);
    close(dfd);
    close(lfd);
    close(g_kq);
    denim_rt_ctx_cleanup();
    denim_rt_argv_cleanup();
    return 0;
}
