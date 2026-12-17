/* SPDX-License-Identifier: MPL-2.0 */
/* Thin POSIX/Darwin kqueue + AF_UNIX + /dev/klog transport for EdenOS logd.
 * All wire decoding, CRC32, ring buffer, klog parsing, journal rotation,
 * torn-tail recovery, and stats live in strict Denim (CoreServices/logd/src/).
 */

#define main denim_logd_selftest_main
#include "logd_denim.c"
#undef main

#include <arpa/inet.h>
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

#define MAX_SUBSCRIBERS 32
#define KLOG_BUF_SIZE 8192
#define DGRAM_BUF_SIZE 8192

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
        int rcv = 262144;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &rcv, sizeof(rcv));
    } else if (sock_type == SOCK_STREAM) {
        if (listen(fd, 16) != 0) {
            close(fd);
            return -1;
        }
    }
    set_nonblock(fd);
    return fd;
}

static bool write_all_fd(int fd, const uint8_t *buf, size_t len) {
    size_t off = 0;
    int retries = 0;
    while (off < len) {
        ssize_t n = send(fd, buf + off, len - off, 0);
        if (n > 0) {
            off += (size_t)n;
            retries = 0;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (++retries > 50)
                return false;
            usleep(1000);
        } else {
            return false;
        }
    }
    return true;
}

static void broadcast_frame(int *subs, int *sub_count, const uint8_t *frame, size_t len) {
    if (!frame || len == 0 || *sub_count == 0)
        return;
    uint8_t hdr[4];
    uint32_t flen = (uint32_t)len;
    hdr[0] = (uint8_t)(flen & 0xFF);
    hdr[1] = (uint8_t)((flen >> 8) & 0xFF);
    hdr[2] = (uint8_t)((flen >> 16) & 0xFF);
    hdr[3] = (uint8_t)((flen >> 24) & 0xFF);

    int out = 0;
    for (int i = 0; i < *sub_count; i++) {
        int cfd = subs[i];
        if (write_all_fd(cfd, hdr, 4) && write_all_fd(cfd, frame, len)) {
            subs[out++] = cfd;
        } else {
            close(cfd);
        }
    }
    *sub_count = out;
}

static void drain_klog(int kfd, denim_ty_logd_Engine *eng, char *kbuf, size_t *klen,
                       int *subs, int *sub_count) {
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
                    broadcast_frame(subs, sub_count, out.data, (size_t)out.len);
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

static void ingest_kmsgbuf_snapshot(denim_ty_logd_Engine *eng, int *subs, int *sub_count) {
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
                    broadcast_frame(subs, sub_count, out.data, (size_t)out.len);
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

static void drain_dgram(int dfd, denim_ty_logd_Engine *eng, int *subs, int *sub_count) {
    uint8_t buf[DGRAM_BUF_SIZE];
    for (;;) {
        ssize_t n = recv(dfd, buf, sizeof(buf), 0);
        if (n <= 0)
            break;
        denim_rt_view_u8 view = { .data = buf, .len = (intptr_t)n };
        denim_rt_list_u8 out = denim_fn_logd_engine_ingest_frame(
            eng, view, now_mono_ns(), now_wall_ns());
        if (out.len > 0 && out.data != NULL) {
            broadcast_frame(subs, sub_count, out.data, (size_t)out.len);
        }
        denim_rt_drop_list_u8(&out);
    }
}

static void handle_stream_accept(int lfd, denim_ty_logd_Engine *eng, int *subs, int *sub_count) {
    for (;;) {
        int cfd = accept(lfd, NULL, NULL);
        if (cfd < 0)
            break;

        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        (void)setsockopt(cfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

        char cmd[4];
        ssize_t n = recv(cfd, cmd, 4, MSG_WAITALL);
        set_nonblock(cfd);

        if (n == 4 && memcmp(cmd, "RING", 4) == 0) {
            denim_rt_list_u8 ring = denim_fn_logd_engine_dump_ring(*eng);
            if (ring.len > 0 && ring.data != NULL)
                (void)write_all_fd(cfd, ring.data, (size_t)ring.len);
            denim_rt_drop_list_u8(&ring);
            close(cfd);
        } else if (n == 4 && memcmp(cmd, "STAT", 4) == 0) {
            denim_rt_list_u8 st = denim_fn_logd_engine_dump_stats(*eng);
            if (st.len > 0 && st.data != NULL)
                (void)write_all_fd(cfd, st.data, (size_t)st.len);
            denim_rt_drop_list_u8(&st);
            close(cfd);
        } else {
            /* "STRM" or legacy live subscriber */
            if (*sub_count < MAX_SUBSCRIBERS) {
                subs[(*sub_count)++] = cfd;
            } else {
                close(cfd);
            }
        }
    }
}

static volatile sig_atomic_t g_stop = 0;

static void on_term_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

int main(int argc, char **argv) {
    const char *journal_dir = "/var/db/diagnostics";
    const char *dgram_path = "/var/run/logd.sock";
    const char *stream_path = "/var/run/logd.stream.sock";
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
        }
    }

    denim_rt_ignore_sigpipe();
    denim_rt_ctx_init();
    denim_rt_argv_init(argc, argv);

    (void)mkdir("/var/run", 0755);
    (void)mkdir("/var/db", 0755);
    (void)mkdir(journal_dir, 0755);

    uint64_t boot_id = load_or_create_boot_id(boot_id_path);
    denim_rt_str jdir = { .data = journal_dir, .len = (intptr_t)strlen(journal_dir), .alloc = NULL };
    denim_ty_logd_Engine eng = denim_fn_logd_engine_init(jdir, boot_id);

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

    int kfd = open(klog_path, O_RDONLY | O_NONBLOCK);
    int kq = kqueue();
    if (kq < 0) {
        fprintf(stderr, "logd: kqueue failed: %s\n", strerror(errno));
        close(dfd);
        close(lfd);
        if (kfd >= 0) close(kfd);
        return 1;
    }

    struct kevent ev;
    EV_SET(&ev, (uintptr_t)dfd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
    if (kevent(kq, &ev, 1, NULL, 0, NULL) < 0) {
        fprintf(stderr, "logd: kevent register dfd failed: %s\n", strerror(errno));
        return 1;
    }
    EV_SET(&ev, (uintptr_t)lfd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
    if (kevent(kq, &ev, 1, NULL, 0, NULL) < 0) {
        fprintf(stderr, "logd: kevent register lfd failed: %s\n", strerror(errno));
        return 1;
    }

    bool klog_polled = false;
    if (kfd >= 0) {
        EV_SET(&ev, (uintptr_t)kfd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, NULL);
        if (kevent(kq, &ev, 1, NULL, 0, NULL) < 0) {
            /* Some XNU /dev/klog builds do not implement kqfilter; poll cleanly. */
            klog_polled = true;
        }
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_term_signal;
    sigemptyset(&sa.sa_mask);
    (void)sigaction(SIGTERM, &sa, NULL);
    (void)sigaction(SIGINT, &sa, NULL);

    int subs[MAX_SUBSCRIBERS];
    int sub_count = 0;
    char kbuf[KLOG_BUF_SIZE];
    size_t klen = 0;

    /* Immediately drain any buffered kernel boot messages from /dev/klog,
     * falling back to proc_kmsgbuf() if /dev/klog was EBUSY or already drained. */
    drain_klog(kfd, &eng, kbuf, &klen, subs, &sub_count);
    if (eng.f_stats.f_src_kernel == 0) {
        ingest_kmsgbuf_snapshot(&eng, subs, &sub_count);
    }

    struct kevent out_evs[16];
    while (!g_stop) {
        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = 250000000L;
        int n = kevent(kq, NULL, 0, out_evs, 16, klog_polled ? &ts : NULL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        for (int i = 0; i < n; i++) {
            int fd = (int)out_evs[i].ident;
            if (fd == kfd) {
                drain_klog(kfd, &eng, kbuf, &klen, subs, &sub_count);
            } else if (fd == dfd) {
                drain_dgram(dfd, &eng, subs, &sub_count);
            } else if (fd == lfd) {
                handle_stream_accept(lfd, &eng, subs, &sub_count);
            }
        }
        if (klog_polled && kfd >= 0) {
            drain_klog(kfd, &eng, kbuf, &klen, subs, &sub_count);
        }
    }

    for (int i = 0; i < sub_count; i++)
        close(subs[i]);
    if (kfd >= 0) close(kfd);
    close(dfd);
    close(lfd);
    close(kq);
    denim_rt_ctx_cleanup();
    denim_rt_argv_cleanup();
    return 0;
}
