// SPDX-License-Identifier: MPL-2.0
// app_iterm2_server_probe.c -- Differential oracle for APP-ITERM2-1.
// Tests unmodified iTerm2 3.7.10 `ShellLauncher` and `iTermServer`:
//   - ShellLauncher launching /bin/sh cleanly (SHELL= arg & env modes, -sh argv0)
//   - iTermServer two concurrent PTY shell tabs (forkpty + posix_spawn_file_actions_addchdir_np
//     + addinherit_np + AF_UNIX accept + SCM_RIGHTS pipe & PTY-master FD passing over
//     sendmsg/recvmsg)
//   - Distinct /dev/ttys* slave devices, TIOCSWINSZ/TIOCGWINSZ resize + SIGWINCH delivery
//   - Independent command I/O on both tabs
//   - Clean SIGHUP/close teardown with 0 zombies

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check_eq_int(const char *key, int got, int expected) {
    g_checks++;
    if (got != expected) {
        g_fails++;
    }
    printf("CHECK %s: %d\n", key, got);
}

static void check_bool(const char *key, bool ok) {
    g_checks++;
    if (!ok) {
        g_fails++;
    }
    printf("CHECK %s: %s\n", key, ok ? "PASS" : "FAIL");
}

// ---------------------------------------------------------------------------
// Wire protocol helpers matching iTermServer 3.7.10 (iTermMultiServerProtocol)
// ---------------------------------------------------------------------------

typedef struct {
    uint8_t *data;
    size_t len;
    size_t cap;
} wire_buf_t;

static void wire_buf_init(wire_buf_t *b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static void wire_buf_free(wire_buf_t *b) {
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static bool wire_buf_append(wire_buf_t *b, const void *src, size_t n) {
    if (b->len + n > b->cap) {
        size_t next = b->cap == 0 ? 256 : b->cap * 2;
        while (next < b->len + n) {
            next *= 2;
        }
        uint8_t *p = realloc(b->data, next);
        if (p == NULL) {
            return false;
        }
        b->data = p;
        b->cap = next;
    }
    memcpy(b->data + b->len, src, n);
    b->len += n;
    return true;
}

static bool wire_encode_tagged_i32(wire_buf_t *b, int32_t tag, int32_t val) {
    uint64_t sz = 4;
    return wire_buf_append(b, &tag, 4) && wire_buf_append(b, &sz, 8) && wire_buf_append(b, &val, 4);
}

static bool wire_encode_tagged_i64(wire_buf_t *b, int32_t tag, int64_t val) {
    uint64_t sz = 8;
    return wire_buf_append(b, &tag, 4) && wire_buf_append(b, &sz, 8) && wire_buf_append(b, &val, 8);
}

static bool wire_encode_tagged_str(wire_buf_t *b, int32_t tag, const char *s) {
    uint64_t slen = strlen(s);
    return wire_buf_append(b, &tag, 4) && wire_buf_append(b, &slen, 8) &&
           wire_buf_append(b, s, (size_t)slen);
}

static bool wire_encode_tagged_str_array(wire_buf_t *b, int32_t tag, const char *const *arr,
                                         int32_t count) {
    if (!wire_buf_append(b, &tag, 4) || !wire_buf_append(b, &count, 4)) {
        return false;
    }
    for (int32_t i = 0; i < count; i++) {
        if (!wire_encode_tagged_str(b, 0, arr[i])) {
            return false;
        }
    }
    return true;
}

static bool write_all_timeout(int fd, const void *buf, size_t len, int timeout_ms) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    int elapsed = 0;
    while (off < len && elapsed < timeout_ms) {
        struct pollfd pfd = {.fd = fd, .events = POLLOUT, .revents = 0};
        int rc = poll(&pfd, 1, 50);
        if (rc < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (rc == 0) {
            elapsed += 50;
            continue;
        }
        ssize_t n = write(fd, p + off, len - off);
        if (n > 0) {
            off += (size_t)n;
        } else if (n < 0 && (errno == EINTR || errno == EAGAIN)) {
            continue;
        } else {
            return false;
        }
    }
    return off == len;
}

static bool send_wire_msg(int write_fd, const wire_buf_t *b) {
    uint64_t len64 = (uint64_t)b->len;
    return write_all_timeout(write_fd, &len64, 8, 5000) &&
           write_all_timeout(write_fd, b->data, b->len, 5000);
}

static bool read_all_timeout(int fd, void *buf, size_t len, int timeout_ms) {
    uint8_t *p = (uint8_t *)buf;
    size_t off = 0;
    int elapsed = 0;
    while (off < len && elapsed < timeout_ms) {
        struct pollfd pfd = {.fd = fd, .events = POLLIN | POLLHUP, .revents = 0};
        int rc = poll(&pfd, 1, 50);
        if (rc < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (rc == 0) {
            elapsed += 50;
            continue;
        }
        ssize_t n = read(fd, p + off, len - off);
        if (n > 0) {
            off += (size_t)n;
        } else if (n == 0) {
            return false;
        } else if (errno == EINTR || errno == EAGAIN) {
            continue;
        } else {
            return false;
        }
    }
    return off == len;
}

static bool recv_wire_msg(int sock, uint8_t **payload_out, size_t *len_out, int *fd_out,
                          int timeout_ms) {
    *payload_out = NULL;
    *len_out = 0;
    if (fd_out != NULL) {
        *fd_out = -1;
    }

    uint64_t len64 = 0;
    if (!read_all_timeout(sock, &len64, 8, timeout_ms)) {
        return false;
    }
    if (len64 == 0 || len64 > 1024 * 1024) {
        return false;
    }

    uint8_t *buf = malloc((size_t)len64);
    if (buf == NULL) {
        return false;
    }

    size_t off = 0;
    int elapsed = 0;
    int got_fd = -1;

    while (off < (size_t)len64 && elapsed < timeout_ms) {
        struct pollfd pfd = {.fd = sock, .events = POLLIN | POLLHUP, .revents = 0};
        int rc = poll(&pfd, 1, 50);
        if (rc < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (rc == 0) {
            elapsed += 50;
            continue;
        }

        struct iovec iov = {.iov_base = buf + off, .iov_len = (size_t)len64 - off};
        union {
            char buf[CMSG_SPACE(sizeof(int))];
            struct cmsghdr align;
        } cmsg_u;
        memset(&cmsg_u, 0, sizeof(cmsg_u));

        struct msghdr mh;
        memset(&mh, 0, sizeof(mh));
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = cmsg_u.buf;
        mh.msg_controllen = sizeof(cmsg_u.buf);

        ssize_t n = recvmsg(sock, &mh, 0);
        if (n > 0) {
            off += (size_t)n;
            for (struct cmsghdr *cm = CMSG_FIRSTHDR(&mh); cm != NULL; cm = CMSG_NXTHDR(&mh, cm)) {
                if (cm->cmsg_level == SOL_SOCKET && cm->cmsg_type == SCM_RIGHTS &&
                    cm->cmsg_len >= CMSG_LEN(sizeof(int))) {
                    int rfd = -1;
                    memcpy(&rfd, CMSG_DATA(cm), sizeof(int));
                    if (got_fd < 0) {
                        got_fd = rfd;
                    } else if (rfd >= 0) {
                        close(rfd);
                    }
                }
            }
        } else if (n == 0) {
            break;
        } else if (errno == EINTR || errno == EAGAIN) {
            continue;
        } else {
            break;
        }
    }

    if (off != (size_t)len64) {
        free(buf);
        if (got_fd >= 0) {
            close(got_fd);
        }
        return false;
    }

    *payload_out = buf;
    *len_out = (size_t)len64;
    if (fd_out != NULL) {
        *fd_out = got_fd;
    } else if (got_fd >= 0) {
        close(got_fd);
    }
    return true;
}

typedef struct {
    const uint8_t *buf;
    size_t len;
    size_t off;
} wire_parser_t;

static bool parse_tagged_i32(wire_parser_t *p, int32_t expected_tag, int32_t *out) {
    if (p->len - p->off < 16) {
        return false;
    }
    int32_t tag = 0;
    uint64_t sz = 0;
    int32_t val = 0;
    memcpy(&tag, p->buf + p->off, 4);
    memcpy(&sz, p->buf + p->off + 4, 8);
    if (tag != expected_tag || sz != 4) {
        return false;
    }
    memcpy(&val, p->buf + p->off + 12, 4);
    p->off += 16;
    *out = val;
    return true;
}

static bool parse_tagged_i64(wire_parser_t *p, int32_t expected_tag, int64_t *out) {
    if (p->len - p->off < 20) {
        return false;
    }
    int32_t tag = 0;
    uint64_t sz = 0;
    int64_t val = 0;
    memcpy(&tag, p->buf + p->off, 4);
    memcpy(&sz, p->buf + p->off + 4, 8);
    if (tag != expected_tag || sz != 8) {
        return false;
    }
    memcpy(&val, p->buf + p->off + 12, 8);
    p->off += 20;
    *out = val;
    return true;
}

static bool parse_tagged_str(wire_parser_t *p, int32_t expected_tag, char *out, size_t out_cap) {
    if (p->len - p->off < 12) {
        return false;
    }
    int32_t tag = 0;
    uint64_t slen = 0;
    memcpy(&tag, p->buf + p->off, 4);
    memcpy(&slen, p->buf + p->off + 4, 8);
    if (expected_tag >= 0 && tag != expected_tag) {
        return false;
    }
    if (p->len - (p->off + 12) < slen) {
        return false;
    }
    if (out != NULL && out_cap > 0) {
        size_t copy_n = (size_t)slen < out_cap - 1 ? (size_t)slen : out_cap - 1;
        memcpy(out, p->buf + p->off + 12, copy_n);
        out[copy_n] = '\0';
    }
    p->off += 12 + (size_t)slen;
    return true;
}

static bool skip_tagged_str_array(wire_parser_t *p, int32_t expected_tag) {
    if (p->len - p->off < 8) {
        return false;
    }
    int32_t tag = 0;
    int32_t count = 0;
    memcpy(&tag, p->buf + p->off, 4);
    memcpy(&count, p->buf + p->off + 4, 4);
    if (tag != expected_tag || count < 0 || count > 4096) {
        return false;
    }
    p->off += 8;
    for (int32_t i = 0; i < count; i++) {
        if (!parse_tagged_str(p, -1, NULL, 0)) {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Generic process / PTY helpers
// ---------------------------------------------------------------------------

static int wait_child_timeout(pid_t pid, int *status_out, int timeout_ms) {
    int elapsed = 0;
    const int step_ms = 20;
    while (elapsed < timeout_ms) {
        pid_t r = waitpid(pid, status_out, WNOHANG);
        if (r == pid) {
            return 0;
        }
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        usleep((useconds_t)(step_ms * 1000));
        elapsed += step_ms;
    }
    return 1;
}

static size_t read_until_token(int fd, char *buf, size_t cap, const char *stop_token,
                               int timeout_ms) {
    size_t used = 0;
    buf[0] = '\0';
    int elapsed = 0;
    const int step_ms = 40;

    while (used + 1 < cap && elapsed < timeout_ms) {
        struct pollfd pfd = {.fd = fd, .events = POLLIN | POLLHUP, .revents = 0};
        int rc = poll(&pfd, 1, step_ms);
        if (rc < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (rc == 0) {
            elapsed += step_ms;
            continue;
        }
        if (pfd.revents & POLLIN) {
            ssize_t n = read(fd, buf + used, cap - 1 - used);
            if (n > 0) {
                used += (size_t)n;
                buf[used] = '\0';
                if (stop_token != NULL && strstr(buf, stop_token) != NULL) {
                    break;
                }
            } else if (n == 0) {
                break;
            } else if (errno == EINTR || errno == EAGAIN) {
                continue;
            } else {
                break;
            }
        } else if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) {
            break;
        }
    }
    return used;
}

// ---------------------------------------------------------------------------
// Part 1: ShellLauncher tests
// ---------------------------------------------------------------------------

static void run_shell_launcher_tests(const char *shell_launcher) {
    // Test A: SHELL=/bin/sh passed as argv[2]
    {
        int pfd[2];
        if (pipe(pfd) != 0) {
            check_bool("sl_arg_mode_ok", false);
            return;
        }
        pid_t pid = fork();
        if (pid == 0) {
            close(pfd[0]);
            dup2(pfd[1], STDOUT_FILENO);
            dup2(pfd[1], STDERR_FILENO);
            close(pfd[1]);
            unsetenv("SHELL");
            char *argv_exec[] = {(char *)shell_launcher,
                                 "--",
                                 "SHELL=/bin/sh",
                                 "-c",
                                 "echo ARGV0=$0 SHELL=$SHELL EDEN_SL_ARG_OK",
                                 NULL};
            execv(shell_launcher, argv_exec);
            _exit(127);
        }
        close(pfd[1]);
        char out[2048];
        read_until_token(pfd[0], out, sizeof(out), NULL, 5000);
        close(pfd[0]);
        int st = 0;
        int wrc = wait_child_timeout(pid, &st, 5000);
        int rc = (wrc == 0 && WIFEXITED(st)) ? WEXITSTATUS(st) : -1;
        if (wrc != 0) {
            kill(pid, SIGKILL);
            waitpid(pid, &st, 0);
        }

        check_eq_int("sl_arg_exit_code", rc, 0);
        check_bool("sl_arg_argv0_login_sh", strstr(out, "ARGV0=-sh") != NULL);
        check_bool("sl_arg_token_ok", strstr(out, "EDEN_SL_ARG_OK") != NULL);
        if (rc != 0 || strstr(out, "ARGV0=-sh") == NULL || strstr(out, "EDEN_SL_ARG_OK") == NULL) {
            fprintf(stderr, "ShellLauncher arg test failed: rc=%d out=[%s]\n", rc, out);
        }
    }

    // Test B: "-" as argv[2] inheriting SHELL=/bin/sh from environment
    {
        int pfd[2];
        if (pipe(pfd) != 0) {
            check_bool("sl_env_mode_ok", false);
            return;
        }
        pid_t pid = fork();
        if (pid == 0) {
            close(pfd[0]);
            dup2(pfd[1], STDOUT_FILENO);
            dup2(pfd[1], STDERR_FILENO);
            close(pfd[1]);
            setenv("SHELL", "/bin/sh", 1);
            char *argv_exec[] = {(char *)shell_launcher,
                                 "--",
                                 "-",
                                 "-c",
                                 "echo ARGV0=$0 SHELL=$SHELL EDEN_SL_ENV_OK",
                                 NULL};
            execv(shell_launcher, argv_exec);
            _exit(127);
        }
        close(pfd[1]);
        char out[2048];
        read_until_token(pfd[0], out, sizeof(out), NULL, 5000);
        close(pfd[0]);
        int st = 0;
        int wrc = wait_child_timeout(pid, &st, 5000);
        int rc = (wrc == 0 && WIFEXITED(st)) ? WEXITSTATUS(st) : -1;
        if (wrc != 0) {
            kill(pid, SIGKILL);
            waitpid(pid, &st, 0);
        }

        check_eq_int("sl_env_exit_code", rc, 0);
        check_bool("sl_env_argv0_login_sh", strstr(out, "ARGV0=-sh") != NULL);
        check_bool("sl_env_shell_env", strstr(out, "SHELL=/bin/sh") != NULL);
        check_bool("sl_env_token_ok", strstr(out, "EDEN_SL_ENV_OK") != NULL);
        if (rc != 0 || strstr(out, "ARGV0=-sh") == NULL || strstr(out, "EDEN_SL_ENV_OK") == NULL) {
            fprintf(stderr, "ShellLauncher env test failed: rc=%d out=[%s]\n", rc, out);
        }
    }
}

// ---------------------------------------------------------------------------
// Part 2: iTermServer two-tab PTY + AF_UNIX accept + SCM_RIGHTS test
// ---------------------------------------------------------------------------

static bool do_recv_hello(int read_sock, int *write_pipe_out) {
    uint8_t *resp = NULL;
    size_t rlen = 0;
    int pfd = -1;
    if (!recv_wire_msg(read_sock, &resp, &rlen, &pfd, 5000)) {
        return false;
    }
    wire_parser_t p = {.buf = resp, .len = rlen, .off = 0};
    int32_t mtype = -1;
    bool parsed = parse_tagged_i32(&p, 0, &mtype) && mtype == 5;
    free(resp);
    if (!parsed || pfd < 0) {
        if (pfd >= 0) {
            close(pfd);
        }
        return false;
    }
    *write_pipe_out = pfd;
    return true;
}

static bool do_handshake(int read_sock, int write_fd, int32_t *proto_ver_out,
                         int32_t *num_children_out) {
    wire_buf_t req;
    wire_buf_init(&req);
    bool ok = wire_encode_tagged_i32(&req, 0, 0) && wire_encode_tagged_i32(&req, 1, 2);
    if (!ok || !send_wire_msg(write_fd, &req)) {
        wire_buf_free(&req);
        return false;
    }
    wire_buf_free(&req);

    uint8_t *resp = NULL;
    size_t rlen = 0;
    if (!recv_wire_msg(read_sock, &resp, &rlen, NULL, 5000)) {
        return false;
    }
    wire_parser_t p = {.buf = resp, .len = rlen, .off = 0};
    int32_t mtype = -1;
    int32_t pver = -1;
    int32_t nchild = -1;
    bool parsed = parse_tagged_i32(&p, 0, &mtype) && mtype == 0 && parse_tagged_i32(&p, 2, &pver) &&
                  parse_tagged_i32(&p, 3, &nchild);
    free(resp);
    if (!parsed) {
        return false;
    }
    *proto_ver_out = pver;
    *num_children_out = nchild;
    return true;
}

static bool do_launch_tab(int read_sock, int write_fd, const char *cwd, int32_t cols, int32_t rows,
                          int64_t unique_id, const char *sh_script, int32_t *status_out,
                          int32_t *pid_out, int *master_fd_out, char *tty_out, size_t tty_cap) {
    const char *argv_arr[] = {"/bin/sh", "-c", sh_script};
    const char *envp_arr[] = {"PATH=/usr/bin:/bin", "TERM=xterm-256color", "SHELL=/bin/sh"};

    wire_buf_t req;
    wire_buf_init(&req);
    bool ok = wire_encode_tagged_i32(&req, 0, 1) && wire_encode_tagged_str(&req, 5, "/bin/sh") &&
              wire_encode_tagged_str_array(&req, 6, argv_arr, 3) &&
              wire_encode_tagged_str_array(&req, 7, envp_arr, 3) &&
              wire_encode_tagged_i32(&req, 8, cols) && wire_encode_tagged_i32(&req, 9, rows) &&
              wire_encode_tagged_i32(&req, 10, cols * 8) &&
              wire_encode_tagged_i32(&req, 11, rows * 16) && wire_encode_tagged_i32(&req, 12, 1) &&
              wire_encode_tagged_str(&req, 13, cwd) && wire_encode_tagged_i64(&req, 14, unique_id);
    if (!ok || !send_wire_msg(write_fd, &req)) {
        wire_buf_free(&req);
        return false;
    }
    wire_buf_free(&req);

    uint8_t *resp = NULL;
    size_t rlen = 0;
    int rfd = -1;
    if (!recv_wire_msg(read_sock, &resp, &rlen, &rfd, 8000)) {
        return false;
    }

    wire_parser_t p = {.buf = resp, .len = rlen, .off = 0};
    int32_t mtype = -1;
    int32_t status = -1;
    int32_t cpid = -1;
    int64_t uid = -1;
    tty_out[0] = '\0';
    bool parsed = parse_tagged_i32(&p, 0, &mtype) && mtype == 1 &&
                  parse_tagged_i32(&p, 0x14, &status) && parse_tagged_i32(&p, 0x15, &cpid) &&
                  parse_tagged_i64(&p, 0x16, &uid) &&
                  parse_tagged_str(&p, 0x17, tty_out, tty_cap) && uid == unique_id;
    free(resp);
    if (!parsed) {
        if (rfd >= 0) {
            close(rfd);
        }
        return false;
    }
    *status_out = status;
    *pid_out = cpid;
    *master_fd_out = rfd;
    return true;
}

static bool do_read_report_child(int read_sock, int32_t *is_last_out, int32_t *pid_out, int *fd_out,
                                 char *tty_out, size_t tty_cap) {
    uint8_t *resp = NULL;
    size_t rlen = 0;
    int rfd = -1;
    if (!recv_wire_msg(read_sock, &resp, &rlen, &rfd, 5000)) {
        return false;
    }
    wire_parser_t p = {.buf = resp, .len = rlen, .off = 0};
    int32_t mtype = -1;
    int32_t is_last = -1;
    int32_t cpid = -1;
    int32_t is_utf8 = 0;
    int32_t terminated = 0;
    bool parsed = parse_tagged_i32(&p, 0, &mtype) && mtype == 3 &&
                  parse_tagged_i32(&p, 0x18, &is_last) && parse_tagged_i32(&p, 0x19, &cpid) &&
                  parse_tagged_str(&p, 0x1a, NULL, 0) && skip_tagged_str_array(&p, 0x1b) &&
                  skip_tagged_str_array(&p, 0x1c) && parse_tagged_i32(&p, 0x1e, &is_utf8) &&
                  parse_tagged_str(&p, 0x1d, NULL, 0) && parse_tagged_i32(&p, 0x1f, &terminated) &&
                  parse_tagged_str(&p, 0x20, tty_out, tty_cap);
    free(resp);
    if (!parsed) {
        if (rfd >= 0) {
            close(rfd);
        }
        return false;
    }
    *is_last_out = is_last;
    *pid_out = cpid;
    *fd_out = rfd;
    return true;
}

static bool do_wait_child(int read_sock, int write_fd, int32_t cpid, int32_t *result_type_out) {
    wire_buf_t req;
    wire_buf_init(&req);
    bool ok = wire_encode_tagged_i32(&req, 0, 2) && wire_encode_tagged_i32(&req, 15, cpid) &&
              wire_encode_tagged_i32(&req, 16, 0);
    if (!ok || !send_wire_msg(write_fd, &req)) {
        wire_buf_free(&req);
        return false;
    }
    wire_buf_free(&req);

    // Server may emit Termination (type=4) notifications before WaitResponse (type=2).
    for (int tries = 0; tries < 6; tries++) {
        uint8_t *resp = NULL;
        size_t rlen = 0;
        if (!recv_wire_msg(read_sock, &resp, &rlen, NULL, 5000)) {
            return false;
        }
        wire_parser_t p = {.buf = resp, .len = rlen, .off = 0};
        int32_t mtype = -1;
        if (!parse_tagged_i32(&p, 0, &mtype)) {
            free(resp);
            return false;
        }
        if (mtype == 4) {
            free(resp);
            continue;
        }
        if (mtype == 2) {
            int32_t rpid = -1;
            int32_t status = -1;
            int32_t rtype = -1;
            bool parsed = parse_tagged_i32(&p, 0x11, &rpid) &&
                          parse_tagged_i32(&p, 0x12, &status) &&
                          parse_tagged_i32(&p, 0x13, &rtype) && rpid == cpid;
            free(resp);
            if (parsed) {
                *result_type_out = rtype;
            }
            return parsed;
        }
        free(resp);
        return false;
    }
    return false;
}

static void run_iterm_server_two_tab_test(const char *iterm_server, const char *workdir) {
    char cwd1[PATH_MAX];
    char cwd2[PATH_MAX];
    snprintf(cwd1, sizeof(cwd1), "%s/tab1", workdir);
    snprintf(cwd2, sizeof(cwd2), "%s/tab2", workdir);
    mkdir(cwd1, 0755);
    mkdir(cwd2, 0755);

    char sock_path[100];
    snprintf(sock_path, sizeof(sock_path), "%s/srv.sock", workdir);
    unlink(sock_path);

    int listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        fprintf(stderr, "socket(AF_UNIX) failed: %s\n", strerror(errno));
        check_bool("srv_listen_socket", false);
        return;
    }
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", sock_path);
    if (bind(listen_fd, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(listen_fd, 8) != 0) {
        fprintf(stderr, "bind/listen(%s) failed: %s\n", sock_path, strerror(errno));
        close(listen_fd);
        check_bool("srv_listen_socket", false);
        return;
    }
    check_bool("srv_listen_socket", true);

    int sp[2] = {-1, -1};
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sp) != 0) {
        fprintf(stderr, "socketpair failed: %s\n", strerror(errno));
        close(listen_fd);
        check_bool("srv_spawn", false);
        return;
    }

    pid_t srv_pid = fork();
    if (srv_pid < 0) {
        close(sp[0]);
        close(sp[1]);
        close(listen_fd);
        check_bool("srv_spawn", false);
        return;
    }

    if (srv_pid == 0) {
        close(sp[0]);
        int devnull = open("/dev/null", O_RDWR);
        if (devnull < 0) {
            _exit(120);
        }
        // Move listen_fd and sp[1] above 3 so dup2 to 0..3 cannot clobber them.
        int lfd_hi = fcntl(listen_fd, F_DUPFD, 10);
        int cfd_hi = fcntl(sp[1], F_DUPFD, 11);
        if (lfd_hi < 0 || cfd_hi < 0) {
            _exit(121);
        }
        close(listen_fd);
        close(sp[1]);
        if (dup2(lfd_hi, 0) < 0 || dup2(cfd_hi, 1) < 0 || dup2(devnull, 2) < 0 ||
            dup2(cfd_hi, 3) < 0) {
            _exit(122);
        }
        close(lfd_hi);
        close(cfd_hi);
        if (devnull > 3) {
            close(devnull);
        }
        // Exercise posix_spawn + posix_spawn_file_actions_addchdir_np + addinherit_np + forkpty
        setenv("ITERM_FDMS_USE_SPAWN", "1", 1);
        unsetenv("ITERM_FDMS_DISCLAIM");
        char *argv_exec[] = {(char *)iterm_server, sock_path, NULL};
        execv(iterm_server, argv_exec);
        _exit(127);
    }

    close(listen_fd);
    close(sp[1]);
    int client_sock = sp[0];
    check_bool("srv_spawn", true);

    // 1. Handshake on initial connection (FD 1 write / FD 3 read)
    int32_t proto_ver = -1;
    int32_t num_children = -1;
    bool hs1_ok = do_handshake(client_sock, client_sock, &proto_ver, &num_children);
    check_bool("srv_handshake1_ok", hs1_ok && proto_ver >= 1);
    check_eq_int("srv_handshake1_children", num_children, 0);

    // 2. Launch Tab 1 (80x24, cwd1) and receive PTY master FD over SCM_RIGHTS
    const char *tab1_script = "trap 'echo TAB1_WINCH_OK' WINCH; "
                              "echo TAB1_READY PWD=$(pwd); "
                              "while IFS= read -r cmd; do [ -n \"$cmd\" ] && eval \"$cmd\"; done";
    int32_t l1_status = -1;
    int32_t pid1 = -1;
    int mfd1 = -1;
    char tty1[128];
    bool launch1_ok = do_launch_tab(client_sock, client_sock, cwd1, 80, 24, 1001, tab1_script,
                                    &l1_status, &pid1, &mfd1, tty1, sizeof(tty1));
    check_bool("tab1_launch_ok", launch1_ok && l1_status == 0 && pid1 > 0);
    check_bool("tab1_scm_rights_fd_valid", mfd1 >= 0 && isatty(mfd1));
    check_bool("tab1_tty_path_valid", strncmp(tty1, "/dev/ttys", 9) == 0);

    // Verify initial winsize 80x24 on received Tab 1 master FD
    struct winsize ws1;
    memset(&ws1, 0, sizeof(ws1));
    bool ws1_init_ok =
        (mfd1 >= 0 && ioctl(mfd1, TIOCGWINSZ, &ws1) == 0 && ws1.ws_col == 80 && ws1.ws_row == 24);
    check_bool("tab1_initial_winsize_80x24", ws1_init_ok);

    char buf1[4096];
    read_until_token(mfd1, buf1, sizeof(buf1), "TAB1_READY", 8000);
    char resolved_cwd1[PATH_MAX];
    const char *exp_cwd1 = realpath(cwd1, resolved_cwd1) != NULL ? resolved_cwd1 : cwd1;
    check_bool("tab1_ready_and_cwd_ok",
               strstr(buf1, "TAB1_READY") != NULL && strstr(buf1, exp_cwd1) != NULL);

    // 3. Disconnect initial socketpair and reconnect via AF_UNIX connect() -> exercises accept(0)!
    //    After accept(), iTermServer sends Hello (type=5) + SCM_RIGHTS write-pipe FD.
    close(client_sock);
    client_sock = -1;
    usleep(100000);

    int af_sock = -1;
    int write_pipe = -1;
    bool conn_ok = false;
    bool hello_ok = false;
    for (int attempt = 0; attempt < 15; attempt++) {
        af_sock = socket(AF_UNIX, SOCK_STREAM, 0);
        if (af_sock < 0) {
            break;
        }
        if (connect(af_sock, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
            conn_ok = true;
            if (do_recv_hello(af_sock, &write_pipe)) {
                hello_ok = true;
                break;
            }
        }
        close(af_sock);
        af_sock = -1;
        usleep(100000);
    }
    check_bool("srv_unix_accept_connect_ok", conn_ok);
    check_bool("srv_hello_pipe_fd_valid", hello_ok && write_pipe >= 0);

    int32_t proto_ver2 = -1;
    int32_t num_children2 = -1;
    bool hs2_ok = hello_ok && do_handshake(af_sock, write_pipe, &proto_ver2, &num_children2);
    check_bool("srv_handshake2_ok", hs2_ok && proto_ver2 >= 1);
    check_eq_int("srv_handshake2_children", num_children2, 1);

    // Read ReportChild for Tab 1 (includes a dup'd SCM_RIGHTS PTY master FD)
    int32_t rc_last = -1;
    int32_t rc_pid = -1;
    int rc_fd = -1;
    char rc_tty[128];
    bool report_ok =
        hs2_ok && do_read_report_child(af_sock, &rc_last, &rc_pid, &rc_fd, rc_tty, sizeof(rc_tty));
    check_bool("srv_report_child_ok", report_ok && rc_last == 1 && rc_pid == pid1 && rc_fd >= 0 &&
                                          isatty(rc_fd) && strcmp(rc_tty, tty1) == 0);
    if (rc_fd >= 0) {
        close(rc_fd);
    }

    // 4. Launch Tab 2 (100x30, cwd2) over the accepted AF_UNIX connection
    const char *tab2_script = "trap 'echo TAB2_WINCH_OK' WINCH; "
                              "echo TAB2_READY PWD=$(pwd); "
                              "while IFS= read -r cmd; do [ -n \"$cmd\" ] && eval \"$cmd\"; done";
    int32_t l2_status = -1;
    int32_t pid2 = -1;
    int mfd2 = -1;
    char tty2[128];
    bool launch2_ok = hs2_ok && do_launch_tab(af_sock, write_pipe, cwd2, 100, 30, 1002, tab2_script,
                                              &l2_status, &pid2, &mfd2, tty2, sizeof(tty2));
    check_bool("tab2_launch_ok", launch2_ok && l2_status == 0 && pid2 > 0 && pid2 != pid1);
    check_bool("tab2_scm_rights_fd_valid", mfd2 >= 0 && isatty(mfd2));
    check_bool("tab2_tty_distinct", strncmp(tty2, "/dev/ttys", 9) == 0 && strcmp(tty1, tty2) != 0);

    struct winsize ws2;
    memset(&ws2, 0, sizeof(ws2));
    bool ws2_init_ok =
        (mfd2 >= 0 && ioctl(mfd2, TIOCGWINSZ, &ws2) == 0 && ws2.ws_col == 100 && ws2.ws_row == 30);
    check_bool("tab2_initial_winsize_100x30", ws2_init_ok);

    char buf2[4096];
    read_until_token(mfd2, buf2, sizeof(buf2), "TAB2_READY", 8000);
    char resolved_cwd2[PATH_MAX];
    const char *exp_cwd2 = realpath(cwd2, resolved_cwd2) != NULL ? resolved_cwd2 : cwd2;
    check_bool("tab2_ready_and_cwd_ok",
               strstr(buf2, "TAB2_READY") != NULL && strstr(buf2, exp_cwd2) != NULL);

    // 5. Resize both tabs (TIOCSWINSZ / TIOCGWINSZ) and verify SIGWINCH delivery
    struct winsize new1 = {.ws_row = 40, .ws_col = 120, .ws_xpixel = 960, .ws_ypixel = 640};
    struct winsize got1;
    memset(&got1, 0, sizeof(got1));
    bool r1_ok = (mfd1 >= 0 && ioctl(mfd1, TIOCSWINSZ, &new1) == 0 &&
                  ioctl(mfd1, TIOCGWINSZ, &got1) == 0 && got1.ws_col == 120 && got1.ws_row == 40);
    check_bool("tab1_resize_120x40", r1_ok);

    struct winsize new2 = {.ws_row = 43, .ws_col = 132, .ws_xpixel = 1056, .ws_ypixel = 688};
    struct winsize got2;
    memset(&got2, 0, sizeof(got2));
    bool r2_ok = (mfd2 >= 0 && ioctl(mfd2, TIOCSWINSZ, &new2) == 0 &&
                  ioctl(mfd2, TIOCGWINSZ, &got2) == 0 && got2.ws_col == 132 && got2.ws_row == 43);
    check_bool("tab2_resize_132x43", r2_ok);

    // Send a newline so POSIX /bin/sh processes any pending trap after read returns.
    if (mfd1 >= 0) {
        (void)write_all_timeout(mfd1, "\n", 1, 1000);
    }
    if (mfd2 >= 0) {
        (void)write_all_timeout(mfd2, "\n", 1, 1000);
    }

    char wbuf1[2048];
    char wbuf2[2048];
    read_until_token(mfd1, wbuf1, sizeof(wbuf1), "TAB1_WINCH_OK", 4000);
    read_until_token(mfd2, wbuf2, sizeof(wbuf2), "TAB2_WINCH_OK", 4000);
    check_bool("tab1_sigwinch_delivered", strstr(wbuf1, "TAB1_WINCH_OK") != NULL);
    check_bool("tab2_sigwinch_delivered", strstr(wbuf2, "TAB2_WINCH_OK") != NULL);

    // 6. Independent concurrent command I/O on both tabs
    const char *cmd1 = "echo TAB1_IO_ALPHA_111\n";
    const char *cmd2 = "echo TAB2_IO_BETA_222\n";
    bool wr1 = (mfd1 >= 0) && write_all_timeout(mfd1, cmd1, strlen(cmd1), 2000);
    bool wr2 = (mfd2 >= 0) && write_all_timeout(mfd2, cmd2, strlen(cmd2), 2000);

    char io1[2048];
    char io2[2048];
    read_until_token(mfd1, io1, sizeof(io1), "TAB1_IO_ALPHA_111", 5000);
    read_until_token(mfd2, io2, sizeof(io2), "TAB2_IO_BETA_222", 5000);
    bool io_ok = wr1 && wr2 && strstr(io1, "TAB1_IO_ALPHA_111") != NULL &&
                 strstr(io1, "TAB2_IO_BETA_222") == NULL &&
                 strstr(io2, "TAB2_IO_BETA_222") != NULL &&
                 strstr(io2, "TAB1_IO_ALPHA_111") == NULL;
    check_bool("two_tab_independent_io", io_ok);

    // 7. Clean SIGHUP / close teardown + WaitRequest + 0 zombies
    if (pid1 > 0) {
        if (kill(-pid1, SIGHUP) != 0) {
            kill(pid1, SIGHUP);
        }
    }
    if (pid2 > 0) {
        if (kill(-pid2, SIGHUP) != 0) {
            kill(pid2, SIGHUP);
        }
    }
    if (mfd1 >= 0) {
        close(mfd1);
    }
    if (mfd2 >= 0) {
        close(mfd2);
    }

    int32_t rt1 = -1;
    int32_t rt2 = -1;
    bool w1_ok = false;
    bool w2_ok = false;
    for (int tries = 0; tries < 60 && !w1_ok; tries++) {
        if (af_sock >= 0 && write_pipe >= 0 && pid1 > 0 &&
            do_wait_child(af_sock, write_pipe, pid1, &rt1) && rt1 == 0) {
            w1_ok = true;
            break;
        }
        usleep(50000);
    }
    for (int tries = 0; tries < 60 && !w2_ok; tries++) {
        if (af_sock >= 0 && write_pipe >= 0 && pid2 > 0 &&
            do_wait_child(af_sock, write_pipe, pid2, &rt2) && rt2 == 0) {
            w2_ok = true;
            break;
        }
        usleep(50000);
    }
    check_bool("tab1_wait_reaped", w1_ok);
    check_bool("tab2_wait_reaped", w2_ok);

    if (write_pipe >= 0) {
        close(write_pipe);
    }
    if (af_sock >= 0) {
        close(af_sock);
    }

    int srv_st = 0;
    int srv_wrc = wait_child_timeout(srv_pid, &srv_st, 6000);
    // Upstream iTermServer main() calls CleanUp() and returns 1 when all children are reaped.
    int srv_exit_code = (srv_wrc == 0 && WIFEXITED(srv_st)) ? WEXITSTATUS(srv_st) : -1;
    bool srv_clean = (srv_wrc == 0 && WIFEXITED(srv_st) && srv_exit_code == 1);
    if (srv_wrc != 0) {
        kill(srv_pid, SIGKILL);
        waitpid(srv_pid, &srv_st, 0);
    }
    check_eq_int("srv_exit_code", srv_exit_code, 1);
    check_bool("srv_clean_exit", srv_clean);

    int zst = 0;
    pid_t zpid = waitpid(-1, &zst, WNOHANG);
    check_bool("teardown_zero_zombies", zpid <= 0 && (zpid == 0 || errno == ECHILD));

    unlink(sock_path);
    rmdir(cwd1);
    rmdir(cwd2);
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);

    const char *iterm_server = NULL;
    const char *shell_launcher = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--iterm-server") == 0 && i + 1 < argc) {
            iterm_server = argv[++i];
        } else if (strcmp(argv[i], "--shell-launcher") == 0 && i + 1 < argc) {
            shell_launcher = argv[++i];
        } else {
            fprintf(stderr, "Usage: %s --iterm-server <path> --shell-launcher <path>\n", argv[0]);
            return 2;
        }
    }

    if (iterm_server == NULL || shell_launcher == NULL) {
        fprintf(stderr, "Usage: %s --iterm-server <path> --shell-launcher <path>\n", argv[0]);
        return 2;
    }

    char tmp_template[] = "/tmp/it2-XXXXXX";
    char *workdir = mkdtemp(tmp_template);
    if (workdir == NULL) {
        fprintf(stderr, "mkdtemp failed: %s\n", strerror(errno));
        return 1;
    }

    run_shell_launcher_tests(shell_launcher);
    run_iterm_server_two_tab_test(iterm_server, workdir);

    rmdir(workdir);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-ITERM2-1-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
