/* SPDX-License-Identifier: MPL-2.0 */
/* Thin AF_UNIX socket transport for EdenOS /usr/bin/log CLI.
 * All CLI parsing, binary decoding, CRC verification, journal scanning,
 * filtering, text/JSON formatting, and stats live in strict Denim (tools/clt/log/src/).
 */

#define main denim_log_cli_standalone_main
#include "log_cli_denim.c"
#undef main

#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

static uint64_t cli_now_wall_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0)
        return 0;
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static int connect_stream_sock(const char *sock_path, int timeout_ms) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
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
    if (timeout_ms > 0) {
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static uint8_t *fetch_oneshot(const char *sock_path, const char cmd[4], size_t *out_len) {
    *out_len = 0;
    int fd = connect_stream_sock(sock_path, 2000);
    if (fd < 0)
        return NULL;
    if (send(fd, cmd, 4, 0) != 4) {
        close(fd);
        return NULL;
    }
    size_t cap = 65536;
    size_t len = 0;
    uint8_t *buf = (uint8_t *)malloc(cap);
    if (!buf) {
        close(fd);
        return NULL;
    }
    for (;;) {
        if (len == cap) {
            if (cap >= 8 * 1024 * 1024)
                break;
            size_t ncap = cap * 2;
            uint8_t *nb = (uint8_t *)realloc(buf, ncap);
            if (!nb)
                break;
            buf = nb;
            cap = ncap;
        }
        ssize_t n = recv(fd, buf + len, cap - len, 0);
        if (n > 0) {
            len += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            break;
        }
    }
    close(fd);
    *out_len = len;
    return buf;
}

static bool read_exact_fd(int fd, uint8_t *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = recv(fd, buf + off, len - off, 0);
        if (n > 0) {
            off += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return false;
        }
    }
    return true;
}

int main(int argc, char **argv) {
    denim_rt_ignore_sigpipe();
    denim_rt_ctx_init();
    denim_rt_argv_init(argc, argv);

    denim_rt_str *arg_strs = (denim_rt_str *)calloc((size_t)(argc > 0 ? argc : 1), sizeof(denim_rt_str));
    if (!arg_strs)
        return 1;
    for (int i = 0; i < argc; i++) {
        arg_strs[i].data = argv[i];
        arg_strs[i].len = (intptr_t)strlen(argv[i]);
        arg_strs[i].alloc = NULL;
    }
    denim_rt_view_str argv_view = { .data = arg_strs, .len = (intptr_t)argc };

    uint64_t now_ns = cli_now_wall_ns();
    denim_ty_log_cli_CliOpts opts = denim_fn_log_cli_parse_cli(argv_view, now_ns);
    if (!opts.f_ok) {
        fprintf(stderr, "%.*s\n", (int)opts.f_err_msg.len, opts.f_err_msg.data ? opts.f_err_msg.data : "");
        free(arg_strs);
        return 2;
    }

    char subcmd[32];
    size_t slen = (size_t)(opts.f_subcmd.len < 31 ? opts.f_subcmd.len : 31);
    memcpy(subcmd, opts.f_subcmd.data ? opts.f_subcmd.data : "", slen);
    subcmd[slen] = '\0';

    char sock_path[256];
    size_t plen = (size_t)(opts.f_sock_path.len < 255 ? opts.f_sock_path.len : 255);
    memcpy(sock_path, opts.f_sock_path.data ? opts.f_sock_path.data : "", plen);
    sock_path[plen] = '\0';

    int rc = 0;
    if (strcmp(subcmd, "-h") == 0 || strcmp(subcmd, "--help") == 0) {
        denim_fn_log_cli_print_usage();
    } else if (strcmp(subcmd, "show") == 0) {
        size_t rlen = 0;
        uint8_t *rbuf = fetch_oneshot(sock_path, "RING", &rlen);
        denim_rt_view_u8 rview = { .data = rbuf ? rbuf : &denim_rt_empty_u8, .len = (intptr_t)rlen };
        rc = (int)denim_fn_log_cli_cli_run_show(argv_view, rview, now_ns);
        free(rbuf);
    } else if (strcmp(subcmd, "stats") == 0) {
        size_t sl = 0;
        uint8_t *sbuf = fetch_oneshot(sock_path, "STAT", &sl);
        denim_rt_view_u8 sview = { .data = sbuf ? sbuf : &denim_rt_empty_u8, .len = (intptr_t)sl };
        rc = (int)denim_fn_log_cli_cli_run_stats(argv_view, sview, now_ns);
        free(sbuf);
    } else if (strcmp(subcmd, "stream") == 0) {
        int fd = connect_stream_sock(sock_path, 0);
        if (fd < 0) {
            fprintf(stderr, "log stream: failed to connect to %s: %s\n", sock_path, strerror(errno));
            free(arg_strs);
            return 1;
        }
        if (send(fd, "STRM", 4, 0) != 4) {
            fprintf(stderr, "log stream: handshake failed\n");
            close(fd);
            free(arg_strs);
            return 1;
        }
        uint8_t hdr[4];
        uint8_t frame[8192];
        while (read_exact_fd(fd, hdr, 4)) {
            uint32_t flen = (uint32_t)hdr[0]
                | ((uint32_t)hdr[1] << 8)
                | ((uint32_t)hdr[2] << 16)
                | ((uint32_t)hdr[3] << 24);
            if (flen < 84 || flen > sizeof(frame))
                break;
            if (!read_exact_fd(fd, frame, flen))
                break;
            denim_rt_view_u8 fview = { .data = frame, .len = (intptr_t)flen };
            int printed = (int)denim_fn_log_cli_cli_stream_frame(argv_view, fview, cli_now_wall_ns());
            if (printed > 0)
                fflush(stdout);
        }
        close(fd);
    }

    fflush(stdout);
    free(arg_strs);
    denim_rt_ctx_cleanup();
    denim_rt_argv_cleanup();
    return rc;
}
