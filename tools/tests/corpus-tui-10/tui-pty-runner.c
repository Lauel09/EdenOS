/* SPDX-License-Identifier: MPL-2.0
 * tui-pty-runner.c -- Self-contained POSIX/Darwin PTY corpus runner for CORPUS-TUI-10.
 * Drives 10 real unmodified macOS TUI binaries inside real PTYs (openpty, TIOCSWINSZ,
 * poll, raw keystrokes, SIGWINCH resize, ANSI output verification, and clean exit 0).
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <util.h>

#define MAX_BUF (512 * 1024)

static const char *g_bin_dir = "/usr/bin";
static const char *g_probe_bin = "/usr/local/bin/ncurses-pty-probe";
static int g_pass = 0;
static int g_fail = 0;

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

static void sleep_ms(int ms) {
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

typedef struct {
    int master;
    pid_t pid;
    char *buf;
    size_t len;
    size_t cap;
} PtyProc;

static int pty_spawn(PtyProc *p, int cols, int rows, const char *term,
                     char *const argv[], const char *extra_env_k, const char *extra_env_v) {
    memset(p, 0, sizeof(*p));
    p->cap = MAX_BUF;
    p->buf = calloc(1, p->cap);
    if (!p->buf) return -1;

    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ws.ws_col = (unsigned short)cols;
    ws.ws_row = (unsigned short)rows;

    int master = -1, slave = -1;
    if (openpty(&master, &slave, NULL, NULL, &ws) != 0) {
        perror("openpty");
        free(p->buf);
        return -1;
    }

    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        close(master);
        close(slave);
        free(p->buf);
        return -1;
    }
    if (pid == 0) {
        close(master);
        setsid();
        ioctl(slave, TIOCSCTTY, 0);
        dup2(slave, STDIN_FILENO);
        dup2(slave, STDOUT_FILENO);
        dup2(slave, STDERR_FILENO);
        if (slave > 2) close(slave);

        setenv("TERM", term ? term : "xterm-256color", 1);
        setenv("HOME", "/tmp", 1);
        setenv("LC_ALL", "en_US.UTF-8", 1);
        setenv("LANG", "en_US.UTF-8", 1);
        unsetenv("LESS");
        unsetenv("MORE");
        unsetenv("EXINIT");
        unsetenv("VIMINIT");
        if (extra_env_k && extra_env_v) {
            setenv(extra_env_k, extra_env_v, 1);
        }

        execv(argv[0], argv);
        fprintf(stderr, "execv(%s) failed: %s\n", argv[0], strerror(errno));
        _exit(127);
    }

    close(slave);
    int flags = fcntl(master, F_GETFL, 0);
    if (flags >= 0) fcntl(master, F_SETFL, flags | O_NONBLOCK);
    p->master = master;
    p->pid = pid;
    return 0;
}

static void pty_drain(PtyProc *p, int wait_ms) {
    long long end = now_ms() + wait_ms;
    while (1) {
        long long rem = end - now_ms();
        if (rem < 0) rem = 0;
        struct pollfd pfd = { .fd = p->master, .events = POLLIN };
        int r = poll(&pfd, 1, (int)(rem > 50 ? 50 : rem));
        if (r > 0 && (pfd.revents & POLLIN)) {
            char tmp[4096];
            ssize_t n = read(p->master, tmp, sizeof(tmp));
            if (n > 0) {
                size_t avail = p->cap - 1 - p->len;
                size_t cp = (size_t)n < avail ? (size_t)n : avail;
                if (cp > 0) {
                    memcpy(p->buf + p->len, tmp, cp);
                    p->len += cp;
                    p->buf[p->len] = '\0';
                }
                continue;
            }
        }
        if (now_ms() >= end) break;
    }
}

static int pty_wait_for(PtyProc *p, const char *needle, int timeout_ms) {
    long long end = now_ms() + timeout_ms;
    while (now_ms() < end) {
        pty_drain(p, 50);
        if (needle && strstr(p->buf, needle) != NULL) return 1;
        int st = 0;
        if (waitpid(p->pid, &st, WNOHANG) == p->pid) {
            pty_drain(p, 50);
            p->pid = -1;
            return (needle && strstr(p->buf, needle) != NULL) ? 1 : 0;
        }
    }
    return (needle && strstr(p->buf, needle) != NULL) ? 1 : 0;
}

static void pty_send(PtyProc *p, const char *s, size_t n) {
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(p->master, s + off, n - off);
        if (w > 0) {
            off += (size_t)w;
        } else if (errno == EAGAIN || errno == EINTR) {
            sleep_ms(10);
        } else {
            break;
        }
    }
}

static void pty_send_str(PtyProc *p, const char *s) {
    pty_send(p, s, strlen(s));
}

static int pty_resize(PtyProc *p, int cols, int rows) {
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ws.ws_col = (unsigned short)cols;
    ws.ws_row = (unsigned short)rows;
    return ioctl(p->master, TIOCSWINSZ, &ws);
}

static int pty_finish(PtyProc *p, int timeout_ms) {
    int st = 0;
    int exited = 0;
    if (p->pid > 0) {
        long long end = now_ms() + timeout_ms;
        while (now_ms() < end) {
            pty_drain(p, 50);
            pid_t w = waitpid(p->pid, &st, WNOHANG);
            if (w == p->pid) {
                exited = 1;
                break;
            }
        }
        if (!exited) {
            kill(-p->pid, SIGKILL);
            kill(p->pid, SIGKILL);
            waitpid(p->pid, &st, 0);
            p->pid = -1;
            close(p->master);
            return -1;
        }
        p->pid = -1;
    } else {
        exited = 1;
    }
    pty_drain(p, 50);
    close(p->master);
    if (!exited) return -1;
    if (WIFEXITED(st)) return WEXITSTATUS(st);
    return 128 + WTERMSIG(st);
}

static void pty_free(PtyProc *p) {
    free(p->buf);
    p->buf = NULL;
}

static void bin_path(char *out, size_t sz, const char *name) {
    snprintf(out, sz, "%s/%s", g_bin_dir, name);
}

static int read_file_all(const char *path, char *out, size_t sz) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(out, 1, sz - 1, f);
    out[n] = '\0';
    fclose(f);
    return (int)n;
}

static void report(const char *id, int ok, const char *detail) {
    if (ok) {
        g_pass++;
        printf("TUI10 %s PASS %s\n", id, detail);
    } else {
        g_fail++;
        printf("TUI10 %s FAIL %s\n", id, detail);
    }
    fflush(stdout);
}

/* 01: vim */
static void test_01_vim(void) {
    const char *path = "/tmp/tui10_vim.txt";
    unlink(path);
    char exe[256];
    bin_path(exe, sizeof(exe), "vim");
    char *argv[] = { exe, "-u", "NONE", "-N", "--noplugin", (char *)path, NULL };

    PtyProc p;
    if (pty_spawn(&p, 80, 24, "xterm-256color", argv, NULL, NULL) != 0) {
        report("01-vim", 0, "spawn_failed");
        return;
    }
    pty_drain(&p, 700);
    pty_send_str(&p, "ihello-eden");
    pty_drain(&p, 150);
    pty_send(&p, "\x1b", 1);
    pty_drain(&p, 200);
    pty_send_str(&p, ":wq\r");
    int rc = pty_finish(&p, 8000);

    char content[256] = {0};
    int n = read_file_all(path, content, sizeof(content));
    int has_ansi = (strstr(p.buf, "\x1b[") != NULL);
    int ok = (rc == 0 && n > 0 && strstr(content, "hello-eden") != NULL && has_ansi);
    char det[128];
    snprintf(det, sizeof(det), "rc=%d ansi=%d bytes=%d", rc, has_ansi, n);
    report("01-vim", ok, det);
    pty_free(&p);
    unlink(path);
}

/* 02: less */
static void test_02_less(void) {
    const char *path = "/tmp/tui10_less.txt";
    FILE *f = fopen(path, "w");
    if (!f) { report("02-less", 0, "fopen_failed"); return; }
    for (int i = 1; i <= 60; i++) {
        if (i == 50) fprintf(f, "line %02d EDEN-NEEDLE-42\n", i);
        else fprintf(f, "line %02d padding text for pagination test\n", i);
    }
    fclose(f);

    char exe[256];
    bin_path(exe, sizeof(exe), "less");
    char *argv[] = { exe, (char *)path, NULL };

    PtyProc p;
    if (pty_spawn(&p, 80, 24, "xterm-256color", argv, NULL, NULL) != 0) {
        report("02-less", 0, "spawn_failed");
        return;
    }
    pty_wait_for(&p, "line 01", 5000);
    pty_send_str(&p, "G");
    pty_drain(&p, 300);
    pty_send_str(&p, "g");
    pty_drain(&p, 200);
    pty_send_str(&p, "/EDEN-NEEDLE-42\r");
    int found = pty_wait_for(&p, "EDEN-NEEDLE-42", 5000);
    pty_send_str(&p, "q");
    int rc = pty_finish(&p, 5000);

    int ok = (rc == 0 && found);
    char det[128];
    snprintf(det, sizeof(det), "rc=%d found=%d", rc, found);
    report("02-less", ok, det);
    pty_free(&p);
    unlink(path);
}

static void print_diag(const char *tag, const char *s) {
    if (!s || !*s) return;
    printf("DIAG %s: ", tag);
    int printed = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p && printed < 200; p++) {
        if (*p >= 32 && *p < 127) { putchar(*p); printed++; }
        else if (*p == '\n' || *p == '\r') { putchar(' '); printed++; }
        else if (*p == 0x1b) { fputs("<ESC>", stdout); printed += 5; }
    }
    putchar('\n');
    fflush(stdout);
}

/* 03: mg (Micro GNU Emacs, full-screen ncurses editor) */
static void test_03_mg(void) {
    const char *path = "/tmp/tui10_mg.txt";
    unlink(path);
    char exe[256];
    bin_path(exe, sizeof(exe), "mg");
    char *argv[] = { exe, "-n", (char *)path, NULL };

    PtyProc p;
    if (pty_spawn(&p, 80, 24, "xterm-256color", argv, NULL, NULL) != 0) {
        report("03-mg", 0, "spawn_failed");
        return;
    }
    pty_wait_for(&p, "tui10_mg.txt", 5000);
    pty_drain(&p, 250);
    pty_send_str(&p, "eden-mg-ok\r");
    pty_drain(&p, 250);
    pty_send(&p, "\x18\x13", 2); /* Ctrl-X Ctrl-S save */
    pty_wait_for(&p, "Wrote", 3000);
    pty_drain(&p, 200);
    pty_send(&p, "\x18\x03", 2); /* Ctrl-X Ctrl-C exit */
    int rc = pty_finish(&p, 8000);

    char content[256] = {0};
    int n = read_file_all(path, content, sizeof(content));
    int has_ansi = (strstr(p.buf, "\x1b[") != NULL);
    int ok = (rc == 0 && n > 0 && strstr(content, "eden-mg-ok") != NULL && has_ansi);
    char det[128];
    snprintf(det, sizeof(det), "rc=%d ansi=%d bytes=%d", rc, has_ansi, n);
    report("03-mg", ok, det);
    if (!ok) print_diag("03-mg", p.buf);
    pty_free(&p);
    unlink(path);
}

/* 04: bash interactive PTY shell + SIGWINCH resize (80x24 -> 120x40) */
static void test_04_bash_winch(void) {
    char exe[256];
    bin_path(exe, sizeof(exe), "bash");
    if (access(exe, X_OK) != 0) snprintf(exe, sizeof(exe), "/bin/bash");
    char *argv[] = { exe, "--norc", "--noprofile", "-i", NULL };

    PtyProc p;
    if (pty_spawn(&p, 80, 24, "xterm-256color", argv, "PS1", "EDEN$ ") != 0) {
        report("04-bash-winch", 0, "spawn_failed");
        return;
    }
    int saw_ps1 = pty_wait_for(&p, "EDEN$", 6000);
    pty_send_str(&p, "shopt -s checkwinsize; echo INIT=$LINES:$COLUMNS\r");
    int saw_init = pty_wait_for(&p, "INIT=24:80", 5000);
    pty_resize(&p, 120, 40);
    pty_drain(&p, 250);
    pty_send_str(&p, "true\r");
    pty_drain(&p, 200);
    pty_send_str(&p, "echo AFTER=$LINES:$COLUMNS\r");
    int saw_after = pty_wait_for(&p, "AFTER=40:120", 5000);
    pty_send_str(&p, "exit 0\r");
    int rc = pty_finish(&p, 6000);

    int ok = (rc == 0 && saw_ps1 && saw_init && saw_after);
    char det[128];
    snprintf(det, sizeof(det), "rc=%d ps1=%d init=%d after=%d", rc, saw_ps1, saw_init, saw_after);
    report("04-bash-winch", ok, det);
    if (!ok) print_diag("04-bash-winch", p.buf);
    pty_free(&p);
}

/* 05: tput byte-for-byte hex output */
static int run_tput_hex(const char *term, char *const extra[], int n_extra, char *hex_out, size_t hex_sz) {
    char exe[256];
    bin_path(exe, sizeof(exe), "tput");
    char *argv[10];
    int k = 0;
    argv[k++] = exe;
    argv[k++] = "-T";
    argv[k++] = (char *)term;
    for (int i = 0; i < n_extra && k < 9; i++) argv[k++] = extra[i];
    argv[k] = NULL;

    int pipefd[2];
    if (pipe(pipefd) != 0) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[1]);
        setenv("TERM", term, 1);
        execv(exe, argv);
        _exit(127);
    }
    close(pipefd[1]);
    unsigned char buf[256];
    size_t len = 0;
    ssize_t r;
    while ((r = read(pipefd[0], buf + len, sizeof(buf) - len)) > 0) {
        len += (size_t)r;
        if (len >= sizeof(buf)) break;
    }
    close(pipefd[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) return -1;

    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 2 < hex_sz; i++) {
        pos += (size_t)snprintf(hex_out + pos, hex_sz - pos, "%02x", buf[i]);
    }
    hex_out[pos] = '\0';
    return 0;
}

static void test_05_tput(void) {
    char c_colors[64], c_cols[64], c_lines[64], c_cup[64], c_sgr0[64], c_smcup[64], c_rmcup[64], c_vt100[64];
    char *a_colors[] = { "colors" };
    char *a_cols[]   = { "cols" };
    char *a_lines[]  = { "lines" };
    char *a_cup[]    = { "cup", "2", "3" };
    char *a_sgr0[]   = { "sgr0" };
    char *a_smcup[]  = { "smcup" };
    char *a_rmcup[]  = { "rmcup" };

    int ok = 1;
    if (run_tput_hex("xterm-256color", a_colors, 1, c_colors, sizeof(c_colors)) != 0) ok = 0;
    if (run_tput_hex("xterm-256color", a_cols, 1, c_cols, sizeof(c_cols)) != 0) ok = 0;
    if (run_tput_hex("xterm-256color", a_lines, 1, c_lines, sizeof(c_lines)) != 0) ok = 0;
    if (run_tput_hex("xterm-256color", a_cup, 3, c_cup, sizeof(c_cup)) != 0) ok = 0;
    if (run_tput_hex("xterm-256color", a_sgr0, 1, c_sgr0, sizeof(c_sgr0)) != 0) ok = 0;
    if (run_tput_hex("xterm-256color", a_smcup, 1, c_smcup, sizeof(c_smcup)) != 0) ok = 0;
    if (run_tput_hex("xterm-256color", a_rmcup, 1, c_rmcup, sizeof(c_rmcup)) != 0) ok = 0;
    if (run_tput_hex("vt100", a_cols, 1, c_vt100, sizeof(c_vt100)) != 0) ok = 0;

    char det[512];
    if (ok) {
        snprintf(det, sizeof(det),
                 "colors=%s cols=%s lines=%s cup=%s sgr0=%s smcup=%s rmcup=%s vt100_cols=%s",
                 c_colors, c_cols, c_lines, c_cup, c_sgr0, c_smcup, c_rmcup, c_vt100);
    } else {
        snprintf(det, sizeof(det), "tput_exec_failed");
    }
    report("05-tput", ok, det);
}

/* 06: sqlite3 interactive libedit PTY session */
static void test_06_sqlite3(void) {
    char exe[256];
    bin_path(exe, sizeof(exe), "sqlite3");
    char *argv[] = { exe, ":memory:", NULL };

    PtyProc p;
    if (pty_spawn(&p, 80, 24, "xterm-256color", argv, NULL, NULL) != 0) {
        report("06-sqlite3", 0, "spawn_failed");
        return;
    }
    int prompt = pty_wait_for(&p, "sqlite>", 6000);
    pty_send_str(&p, ".headers on\r");
    pty_drain(&p, 200);
    pty_send_str(&p, "CREATE TABLE t(id INT, name TEXT);\r");
    pty_drain(&p, 200);
    pty_send_str(&p, "INSERT INTO t VALUES(1,'eden'),(2,'tui');\r");
    pty_drain(&p, 200);
    pty_send_str(&p, "SELECT * FROM t;\r");
    int got_rows = pty_wait_for(&p, "2|tui", 5000);
    pty_send_str(&p, ".quit\r");
    int rc = pty_finish(&p, 6000);

    int has_hdr = (strstr(p.buf, "id|name") != NULL);
    int has_r1 = (strstr(p.buf, "1|eden") != NULL);
    int ok = (rc == 0 && prompt && has_hdr && has_r1 && got_rows);
    char det[128];
    snprintf(det, sizeof(det), "rc=%d prompt=%d hdr=%d r1=%d r2=%d", rc, prompt, has_hdr, has_r1, got_rows);
    report("06-sqlite3", ok, det);
    pty_free(&p);
}

/* 07: bc interactive libedit REPL + TIOCSWINSZ resize (80x24 -> 120x40) */
static void test_07_bc_winch(void) {
    char exe[256];
    bin_path(exe, sizeof(exe), "bc");
    char *argv[] = { exe, "-q", NULL };

    PtyProc p;
    if (pty_spawn(&p, 80, 24, "xterm-256color", argv, NULL, NULL) != 0) {
        report("07-bc", 0, "spawn_failed");
        return;
    }
    pty_drain(&p, 400);
    pty_send_str(&p, "6*7\r");
    int got_42 = pty_wait_for(&p, "42", 5000);

    int rrc = pty_resize(&p, 120, 40);
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ioctl(p.master, TIOCGWINSZ, &ws);
    pty_drain(&p, 200);

    pty_send_str(&p, "2^10\r");
    int got_1024 = pty_wait_for(&p, "1024", 5000);
    pty_send_str(&p, "quit\r");
    int rc = pty_finish(&p, 6000);

    int ok = (rc == 0 && got_42 && got_1024 && rrc == 0 && ws.ws_col == 120 && ws.ws_row == 40);
    char det[128];
    snprintf(det, sizeof(det), "rc=%d got42=%d got1024=%d ws=%dx%d",
             rc, got_42, got_1024, (int)ws.ws_col, (int)ws.ws_row);
    report("07-bc", ok, det);
    pty_free(&p);
}

/* 08: screen (Unix-socket detached session, stuff, hardcopy, quit) */
static int run_cmd_wait(char *const argv[], const char *env_k, const char *env_v, char *out, size_t out_sz) {
    int pipefd[2];
    if (pipe(pipefd) != 0) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        setenv("TERM", "xterm-256color", 1);
        setenv("HOME", "/tmp", 1);
        if (env_k && env_v) setenv(env_k, env_v, 1);
        execv(argv[0], argv);
        _exit(127);
    }
    close(pipefd[1]);
    size_t len = 0;
    if (out && out_sz > 0) {
        ssize_t r;
        while ((r = read(pipefd[0], out + len, out_sz - 1 - len)) > 0) {
            len += (size_t)r;
            if (len >= out_sz - 1) break;
        }
        out[len] = '\0';
    }
    close(pipefd[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* 08: infocmp + clear (real ncurses terminfo decompile & screen clear in PTY) */
static void test_08_infocmp_clear(void) {
    char exe_ic[256], exe_cl[256];
    bin_path(exe_ic, sizeof(exe_ic), "infocmp");
    bin_path(exe_cl, sizeof(exe_cl), "clear");

    char out[8192] = {0};
    char *av_ic[] = { exe_ic, "-1", "xterm-256color", NULL };
    int rc_ic = run_cmd_wait(av_ic, NULL, NULL, out, sizeof(out));
    int has_col256 = (strstr(out, "colors#256") != NULL || strstr(out, "colors#0x100") != NULL);
    int has_smcup = (strstr(out, "smcup=\\E[?1049h") != NULL);

    char *av_cl[] = { exe_cl, NULL };
    PtyProc p;
    int rc_cl = -1, has_clr = 0;
    if (pty_spawn(&p, 80, 24, "xterm-256color", av_cl, NULL, NULL) == 0) {
        rc_cl = pty_finish(&p, 5000);
        has_clr = (strstr(p.buf, "\x1b[H") != NULL && strstr(p.buf, "\x1b[2J") != NULL);
        if (!has_clr) print_diag("08-clear", p.buf);
        pty_free(&p);
    }

    int ok = (rc_ic == 0 && has_col256 && has_smcup && rc_cl == 0 && has_clr);
    char det[160];
    snprintf(det, sizeof(det), "ic_rc=%d col256=%d smcup=%d cl_rc=%d clr=%d",
             rc_ic, has_col256, has_smcup, rc_cl, has_clr);
    report("08-infocmp-clear", ok, det);
    if (!ok) print_diag("08-infocmp", out);
}

/* 09: ul + more formatted overstrike pager pipeline */
static void test_09_more_ul(void) {
    const char *inpath = "/tmp/tui10_man.in";
    FILE *f = fopen(inpath, "wb");
    if (!f) { report("09-more-ul", 0, "fopen_failed"); return; }
    fprintf(f, "H\bHe\bel\bll\blo\bo _\bE_\bd_\be_\bn\n");
    for (int i = 1; i <= 40; i++) {
        fprintf(f, "manpage body line %02d\n", i);
    }
    fclose(f);

    char cmd[512];
    snprintf(cmd, sizeof(cmd), "%s/ul -t xterm-256color %s | %s/more", g_bin_dir, inpath, g_bin_dir);
    char *argv[] = { "/bin/sh", "-c", cmd, NULL };

    PtyProc p;
    if (pty_spawn(&p, 80, 24, "xterm-256color", argv, NULL, NULL) != 0) {
        report("09-more-ul", 0, "spawn_failed");
        return;
    }
    int seen = pty_wait_for(&p, "manpage body line 10", 5000);
    pty_drain(&p, 200);
    pty_send_str(&p, "q");
    int rc = pty_finish(&p, 5000);

    int has_sgr = (strstr(p.buf, "\x1b[") != NULL);
    int has_txt = (strstr(p.buf, "Hello") != NULL && strstr(p.buf, "Eden") != NULL);
    int ok = (rc == 0 && seen && has_sgr && has_txt);
    char det[128];
    snprintf(det, sizeof(det), "rc=%d seen=%d sgr=%d txt=%d", rc, seen, has_sgr, has_txt);
    report("09-more-ul", ok, det);
    pty_free(&p);
    unlink(inpath);
}

/* 10: ncurses-pty-probe (colors, box, UTF-8, TIOCSWINSZ -> KEY_RESIZE, endwin) */
static void test_10_ncurses_probe(void) {
    char *argv[] = { (char *)g_probe_bin, NULL };
    PtyProc p;
    if (pty_spawn(&p, 80, 24, "xterm-256color", argv, NULL, NULL) != 0) {
        report("10-ncurses-probe", 0, "spawn_failed");
        return;
    }
    int ready = pty_wait_for(&p, "READY-FOR-RESIZE", 6000);
    pty_drain(&p, 150);
    pty_resize(&p, 120, 40);
    int resized = pty_wait_for(&p, "RESIZED=120x40", 6000);
    pty_drain(&p, 150);
    pty_send_str(&p, "q");
    int rc = pty_finish(&p, 6000);

    int has_summary = (strstr(p.buf, "NCURSES-PROBE-RESULT init=80x24 resized=120x40 got_resize=1 got_quit=1 colors=256 restored=1") != NULL);
    int ok = (rc == 0 && ready && resized && has_summary);
    char det[128];
    snprintf(det, sizeof(det), "rc=%d ready=%d resized=%d summary=%d", rc, ready, resized, has_summary);
    report("10-ncurses-probe", ok, det);
    pty_free(&p);
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--bin-dir") == 0 && i + 1 < argc) {
            g_bin_dir = argv[++i];
        } else if (strcmp(argv[i], "--probe") == 0 && i + 1 < argc) {
            g_probe_bin = argv[++i];
        }
    }

    test_01_vim();
    test_02_less();
    test_03_mg();
    test_04_bash_winch();
    test_05_tput();
    test_06_sqlite3();
    test_07_bc_winch();
    test_08_infocmp_clear();
    test_09_more_ul();
    test_10_ncurses_probe();

    printf("TUI10-SUMMARY pass=%d fail=%d total=%d\n", g_pass, g_fail, g_pass + g_fail);
    fflush(stdout);
    return (g_fail == 0 && g_pass == 10) ? 0 : 1;
}
