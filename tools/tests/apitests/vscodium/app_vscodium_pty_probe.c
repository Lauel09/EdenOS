// SPDX-License-Identifier: MPL-2.0
// app_vscodium_pty_probe.c -- Differential oracle for APP-VSCODIUM-PTY-1.
// Tests unmodified VSCodium.app 1.143.17232 node-pty `spawn-helper` (Darwin PTY
// lifecycle, controlling tty, cwd, TIOCSWINSZ resize + SIGWINCH, SIGHUP
// teardown) and `@vscode/ripgrep-universal` `rg` workspace search.

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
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

static int run_child_tty_check(void) {
    const char *tname = ttyname(STDIN_FILENO);
    if (!isatty(STDIN_FILENO) || tname == NULL || tname[0] == '\0') {
        fprintf(stderr, "child: not a tty\n");
        return 11;
    }
    pid_t fg = tcgetpgrp(STDIN_FILENO);
    if (fg <= 0) {
        fprintf(stderr, "child: tcgetpgrp failed: fg=%d errno=%s\n", (int)fg, strerror(errno));
        return 12;
    }
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    if (ioctl(STDIN_FILENO, TIOCGWINSZ, &ws) != 0) {
        fprintf(stderr, "child: TIOCGWINSZ failed: %s\n", strerror(errno));
        return 13;
    }
    printf("TTY=%s CTTY=OK WS=%ux%u\n", tname, (unsigned)ws.ws_col, (unsigned)ws.ws_row);
    fflush(stdout);
    return 0;
}

static int open_pty_pair(int *master_out, int *slave_out, char *slave_name_out,
                         size_t slave_name_len, unsigned short cols, unsigned short rows) {
    int master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0) {
        fprintf(stderr, "posix_openpt failed: %s\n", strerror(errno));
        return -1;
    }
    if (grantpt(master) != 0) {
        fprintf(stderr, "grantpt failed: %s\n", strerror(errno));
        close(master);
        return -1;
    }
    if (unlockpt(master) != 0) {
        fprintf(stderr, "unlockpt failed: %s\n", strerror(errno));
        close(master);
        return -1;
    }
    const char *sname = ptsname(master);
    if (sname == NULL || sname[0] == '\0') {
        fprintf(stderr, "ptsname failed: %s\n", strerror(errno));
        close(master);
        return -1;
    }
    snprintf(slave_name_out, slave_name_len, "%s", sname);

    int slave = open(sname, O_RDWR | O_NOCTTY);
    if (slave < 0) {
        fprintf(stderr, "open(%s) failed: %s\n", sname, strerror(errno));
        close(master);
        return -1;
    }

    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ws.ws_col = cols;
    ws.ws_row = rows;
    if (ioctl(master, TIOCSWINSZ, &ws) != 0) {
        fprintf(stderr, "ioctl(TIOCSWINSZ) failed: %s\n", strerror(errno));
        close(slave);
        close(master);
        return -1;
    }

    *master_out = master;
    *slave_out = slave;
    return 0;
}

static size_t read_until_eof_or_token(int fd, char *buf, size_t cap, const char *stop_token,
                                      int timeout_ms) {
    size_t used = 0;
    buf[0] = '\0';
    int elapsed = 0;
    const int step_ms = 50;

    while (used + 1 < cap && elapsed < timeout_ms) {
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN | POLLHUP;
        pfd.revents = 0;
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
            } else if (errno == EAGAIN || errno == EINTR) {
                continue;
            } else {
                // EIO on Darwin PTY master signals slave EOF.
                break;
            }
        } else if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) {
            break;
        }
    }
    return used;
}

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
    return 1; // timed out
}

static int run_pty_oneshot_test(const char *self_path, const char *spawn_helper, const char *cwd) {
    int master = -1;
    int slave = -1;
    char slave_name[128];
    if (open_pty_pair(&master, &slave, slave_name, sizeof(slave_name), 80, 24) != 0) {
        check_bool("pty_open_pair", false);
        return -1;
    }
    check_bool("pty_open_pair", strncmp(slave_name, "/dev/ttys", 9) == 0);

    struct winsize ws_check;
    memset(&ws_check, 0, sizeof(ws_check));
    bool ws_ok = (ioctl(master, TIOCGWINSZ, &ws_check) == 0 && ws_check.ws_col == 80 &&
                  ws_check.ws_row == 24);
    check_bool("pty_initial_winsize_80x24", ws_ok);

    char sh_cmd[PATH_MAX + 128];
    snprintf(sh_cmd, sizeof(sh_cmd),
             "pwd && \"%s\" --child-tty-check && echo EDEN_VSCODIUM_PTY_OK && exit 0", self_path);

    pid_t pid = fork();
    if (pid < 0) {
        fprintf(stderr, "fork failed: %s\n", strerror(errno));
        close(slave);
        close(master);
        check_bool("pty_oneshot_fork", false);
        return -1;
    }

    if (pid == 0) {
        close(master);
        if (setsid() < 0) {
            _exit(120);
        }
        if (dup2(slave, STDIN_FILENO) < 0 || dup2(slave, STDOUT_FILENO) < 0 ||
            dup2(slave, STDERR_FILENO) < 0) {
            _exit(121);
        }
        if (slave > STDERR_FILENO) {
            close(slave);
        }
        char *argv_exec[] = {(char *)spawn_helper, (char *)cwd, "/bin/sh", "-c", sh_cmd, NULL};
        execv(spawn_helper, argv_exec);
        _exit(127);
    }

    close(slave);

    char out[8192];
    read_until_eof_or_token(master, out, sizeof(out), NULL, 10000);

    int status = 0;
    int wrc = wait_child_timeout(pid, &status, 5000);
    close(master);

    int exit_code = -1;
    if (wrc == 0 && WIFEXITED(status)) {
        exit_code = WEXITSTATUS(status);
    } else if (wrc != 0) {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }

    char resolved_cwd[PATH_MAX];
    const char *expected_cwd = cwd;
    if (realpath(cwd, resolved_cwd) != NULL) {
        expected_cwd = resolved_cwd;
    }

    bool has_cwd = (strstr(out, expected_cwd) != NULL);
    bool has_tty = (strstr(out, "TTY=/dev/ttys") != NULL);
    bool has_ctty = (strstr(out, "CTTY=OK") != NULL);
    bool has_child_ws = (strstr(out, "WS=80x24") != NULL);
    bool has_token = (strstr(out, "EDEN_VSCODIUM_PTY_OK") != NULL);

    check_eq_int("pty_oneshot_exit_code", exit_code, 0);
    check_bool("pty_oneshot_cwd_match", has_cwd);
    check_bool("pty_oneshot_tty_nonempty", has_tty);
    check_bool("pty_oneshot_ctty_attached", has_ctty);
    check_bool("pty_oneshot_child_winsize_80x24", has_child_ws);
    check_bool("pty_oneshot_token_ok", has_token);

    if (!has_cwd || !has_tty || !has_ctty || !has_child_ws || !has_token || exit_code != 0) {
        fprintf(stderr, "pty_oneshot failed: exit=%d expected_cwd=%s out=[%s]\n", exit_code,
                expected_cwd, out);
    }
    return 0;
}

static int run_pty_resize_sighup_test(const char *spawn_helper, const char *cwd) {
    int master = -1;
    int slave = -1;
    char slave_name[128];
    if (open_pty_pair(&master, &slave, slave_name, sizeof(slave_name), 80, 24) != 0) {
        check_bool("pty_interactive_open", false);
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(slave);
        close(master);
        check_bool("pty_interactive_fork", false);
        return -1;
    }

    if (pid == 0) {
        close(master);
        if (setsid() < 0) {
            _exit(120);
        }
        if (dup2(slave, STDIN_FILENO) < 0 || dup2(slave, STDOUT_FILENO) < 0 ||
            dup2(slave, STDERR_FILENO) < 0) {
            _exit(121);
        }
        if (slave > STDERR_FILENO) {
            close(slave);
        }
        char *argv_exec[] = {
            (char *)spawn_helper,
            (char *)cwd,
            "/bin/sh",
            "-c",
            "trap 'echo EDEN_SIGWINCH_OK' WINCH; echo EDEN_PTY_READY; while true; do sleep 1; done",
            NULL};
        execv(spawn_helper, argv_exec);
        _exit(127);
    }

    close(slave);

    char out[4096];
    read_until_eof_or_token(master, out, sizeof(out), "EDEN_PTY_READY", 10000);
    bool ready = (strstr(out, "EDEN_PTY_READY") != NULL);
    check_bool("pty_interactive_ready", ready);

    struct winsize ws_new;
    memset(&ws_new, 0, sizeof(ws_new));
    ws_new.ws_col = 120;
    ws_new.ws_row = 40;
    bool resize_set = (ioctl(master, TIOCSWINSZ, &ws_new) == 0);
    struct winsize ws_got;
    memset(&ws_got, 0, sizeof(ws_got));
    bool resize_get =
        (ioctl(master, TIOCGWINSZ, &ws_got) == 0 && ws_got.ws_col == 120 && ws_got.ws_row == 40);
    check_bool("pty_resize_120x40", resize_set && resize_get);

    char winch_buf[1024];
    read_until_eof_or_token(master, winch_buf, sizeof(winch_buf), "EDEN_SIGWINCH_OK", 4000);
    bool winch_ok = (strstr(winch_buf, "EDEN_SIGWINCH_OK") != NULL);
    check_bool("pty_resize_sigwinch_delivered", winch_ok);

    // Send SIGHUP to the child's process group and close master PTY.
    int kill_rc = kill(-pid, SIGHUP);
    if (kill_rc != 0) {
        kill(pid, SIGHUP);
    }
    close(master);

    int status = 0;
    int wrc = wait_child_timeout(pid, &status, 5000);
    bool reaped_clean = (wrc == 0);
    if (!reaped_clean) {
        kill(-pid, SIGKILL);
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
    }

    // Verify 0 zombies remain for this process.
    int zstatus = 0;
    pid_t zpid = waitpid(-1, &zstatus, WNOHANG);
    bool zero_zombies = (zpid <= 0 && (zpid == 0 || errno == ECHILD));

    check_bool("pty_sighup_reaped_clean", reaped_clean);
    check_bool("pty_teardown_zero_zombies", zero_zombies);
    return 0;
}

static int run_cmd_capture(const char *path, char *const argv[], char *out, size_t out_cap,
                           int *exit_code_out) {
    int pipefd[2];
    if (pipe(pipefd) != 0) {
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        return -1;
    }

    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        execv(path, argv);
        _exit(127);
    }

    close(pipefd[1]);
    read_until_eof_or_token(pipefd[0], out, out_cap, NULL, 15000);
    close(pipefd[0]);

    int status = 0;
    int wrc = wait_child_timeout(pid, &status, 10000);
    if (wrc != 0) {
        kill(pid, SIGKILL);
        waitpid(pid, &status, 0);
        *exit_code_out = -1;
        return -1;
    }
    if (WIFEXITED(status)) {
        *exit_code_out = WEXITSTATUS(status);
    } else {
        *exit_code_out = -2;
    }
    return 0;
}

static int write_text_file(const char *path, const char *content) {
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        return -1;
    }
    fputs(content, f);
    if (fclose(f) != 0) {
        return -1;
    }
    return 0;
}

static int run_rg_search_test(const char *rg_path, const char *workdir) {
    char f1[PATH_MAX];
    char f2[PATH_MAX];
    char f3[PATH_MAX];
    snprintf(f1, sizeof(f1), "%s/alpha.txt", workdir);
    snprintf(f2, sizeof(f2), "%s/beta.txt", workdir);
    snprintf(f3, sizeof(f3), "%s/gamma.txt", workdir);

    bool wrote =
        (write_text_file(f1, "line one\nline two\n") == 0 &&
         write_text_file(
             f2, "first line\nsecond line\nfound EDEN_VSCODIUM_SEARCH_TOKEN here\nfourth line\n") ==
             0 &&
         write_text_file(f3, "nothing matching in gamma\n") == 0);
    check_bool("rg_fixture_files_created", wrote);

    char out_hit[4096];
    int rc_hit = -1;
    char *argv_hit[] = {(char *)rg_path, "--no-heading",
                        "--line-number", "EDEN_VSCODIUM_SEARCH_TOKEN",
                        (char *)workdir, NULL};
    run_cmd_capture(rg_path, argv_hit, out_hit, sizeof(out_hit), &rc_hit);

    bool hit_file_line =
        (strstr(out_hit, "beta.txt:3:found EDEN_VSCODIUM_SEARCH_TOKEN here") != NULL);
    bool hit_no_spurious =
        (strstr(out_hit, "alpha.txt") == NULL && strstr(out_hit, "gamma.txt") == NULL);

    check_eq_int("rg_match_exit_code", rc_hit, 0);
    check_bool("rg_match_file_and_line", hit_file_line);
    check_bool("rg_match_no_spurious_files", hit_no_spurious);

    if (rc_hit != 0 || !hit_file_line || !hit_no_spurious) {
        fprintf(stderr, "rg match failed: rc=%d out=[%s]\n", rc_hit, out_hit);
    }

    char out_miss[1024];
    int rc_miss = -1;
    char *argv_miss[] = {(char *)rg_path, "--no-heading",
                         "--line-number", "EDEN_VSCODIUM_NONEXISTENT_TOKEN_9999",
                         (char *)workdir, NULL};
    run_cmd_capture(rg_path, argv_miss, out_miss, sizeof(out_miss), &rc_miss);
    check_eq_int("rg_nomatch_exit_code", rc_miss, 1);
    check_bool("rg_nomatch_empty_output", out_miss[0] == '\0');

    unlink(f1);
    unlink(f2);
    unlink(f3);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--child-tty-check") == 0) {
        return run_child_tty_check();
    }

    const char *spawn_helper = NULL;
    const char *rg_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--spawn-helper") == 0 && i + 1 < argc) {
            spawn_helper = argv[++i];
        } else if (strcmp(argv[i], "--rg") == 0 && i + 1 < argc) {
            rg_path = argv[++i];
        } else {
            fprintf(stderr, "Usage: %s --spawn-helper <path> --rg <path>\n", argv[0]);
            return 2;
        }
    }

    if (spawn_helper == NULL || rg_path == NULL) {
        fprintf(stderr, "Usage: %s --spawn-helper <path> --rg <path>\n", argv[0]);
        return 2;
    }

    char resolved_self[PATH_MAX];
    const char *self_path = argv[0];
    if (realpath(argv[0], resolved_self) != NULL) {
        self_path = resolved_self;
    }

    char tmp_template[] = "/tmp/eden-vscodium-pty-XXXXXX";
    char *workdir = mkdtemp(tmp_template);
    if (workdir == NULL) {
        fprintf(stderr, "mkdtemp failed: %s\n", strerror(errno));
        return 1;
    }

    run_pty_oneshot_test(self_path, spawn_helper, workdir);
    run_pty_resize_sighup_test(spawn_helper, workdir);
    run_rg_search_test(rg_path, workdir);

    rmdir(workdir);

    printf("CHECKS=%d\n", g_checks);
    printf("FAILS=%d\n", g_fails);
    printf("APP-VSCODIUM-PTY-1-PROBE-DONE\n");
    fflush(stdout);
    return g_fails == 0 ? 0 : 1;
}
