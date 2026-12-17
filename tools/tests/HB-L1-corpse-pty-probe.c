/* SPDX-License-Identifier: MPL-2.0
 *
 * HB-L1-corpse-pty-probe.c: In-guest verification probe for HB-L1-corpse-pty-procinfo.
 * Verifies:
 *   (a) Intentional SIGSEGV child produces a real .crash report in
 *       /Library/Logs/DiagnosticReports/ with faulting address, signal,
 *       ARM64 register state, and backtrace/images.
 *   (b) proc_pidinfo / proc_pidfdinfo / proc_pidpath / __proc_info_extended_id
 *       enumerate vnode, pipe, socket, and sparse FDs accurately.
 *   (c) Nested forkpty session delivers TIOCSWINSZ->SIGWINCH, Ctrl-C (SIGINT),
 *       and Ctrl-Z / SIGCONT (SIGTSTP / SIGCONT) cleanly.
 */

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/proc_info.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

extern int proc_pidinfo(int pid, int flavor, uint64_t arg, void *buffer, int buffersize);
extern int proc_pidfdinfo(int pid, int fd, int flavor, void *buffer, int buffersize);
extern int proc_pidpath(int pid, void *buffer, uint32_t buffersize);
#ifndef PROC_INFO_CALL_PIDINFO
#define PROC_INFO_CALL_PIDINFO 0x2
#endif

extern int __proc_info_extended_id(int32_t callnum, int32_t pid, uint32_t flavor,
    uint64_t flags, uint64_t ext_id, uint64_t arg, void *buffer, int32_t buffersize);

static volatile sig_atomic_t g_got_winch = 0;
static volatile sig_atomic_t g_got_int = 0;
static volatile sig_atomic_t g_got_cont = 0;

static void on_winch(int s) { (void)s; g_got_winch = 1; }
static void on_int(int s)   { (void)s; g_got_int = 1; }
static void on_cont(int s)  { (void)s; g_got_cont = 1; }

static int
read_file_text(const char *path, char *buf, size_t bufsz)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    ssize_t n = read(fd, buf, bufsz - 1);
    close(fd);
    if (n < 0) return -1;
    buf[n] = '\0';
    return (int)n;
}

static int
test_corpse_crash_report(void)
{
    printf("=== TEST A: EXC_CORPSE_NOTIFY & Crash Report ===\n");
    pid_t child = fork();
    if (child < 0) {
        perror("fork");
        return 1;
    }
    if (child == 0) {
        volatile uint64_t *bad = (volatile uint64_t *)0x0000deadbeef0000ULL;
        *bad = 0x42;
        _exit(0);
    }

    int st = 0;
    if (waitpid(child, &st, 0) != child) {
        perror("waitpid");
        return 1;
    }
    if (!WIFSIGNALED(st) || WTERMSIG(st) != SIGSEGV) {
        fprintf(stderr, "FAIL: child status=0x%x (expected SIGSEGV)\n", st);
        return 1;
    }

    char pid_suffix[32];
    snprintf(pid_suffix, sizeof(pid_suffix), "-%d.crash", (int)child);

    char found_path[512] = {0};
    for (int tries = 0; tries < 50 && !found_path[0]; tries++) {
        DIR *d = opendir("/Library/Logs/DiagnosticReports");
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL) {
                if (strstr(de->d_name, pid_suffix) != NULL) {
                    snprintf(found_path, sizeof(found_path),
                             "/Library/Logs/DiagnosticReports/%s", de->d_name);
                    break;
                }
            }
            closedir(d);
        }
        if (!found_path[0]) usleep(100000);
    }

    if (!found_path[0]) {
        fprintf(stderr, "FAIL: no crash report matching *%s in /Library/Logs/DiagnosticReports\n", pid_suffix);
        return 1;
    }

    char *text = calloc(1, 32768);
    if (!text) return 1;
    if (read_file_text(found_path, text, 32768) <= 0) {
        fprintf(stderr, "FAIL: could not read %s\n", found_path);
        free(text);
        return 1;
    }

    bool ok_sig = (strstr(text, "SIGSEGV") != NULL || strstr(text, "EXC_BAD_ACCESS") != NULL);
    bool ok_far = (strstr(text, "deadbeef0000") != NULL);
    bool ok_reg = (strstr(text, "pc:") != NULL && strstr(text, "sp:") != NULL && strstr(text, "fp:") != NULL);
    bool ok_bt  = (strstr(text, "Thread 0 Crashed") != NULL);
    if (!ok_sig || !ok_far || !ok_reg || !ok_bt) {
        fprintf(stderr, "FAIL: crash report %s missing fields (sig=%d far=%d reg=%d bt=%d)\n",
                found_path, ok_sig, ok_far, ok_reg, ok_bt);
        fprintf(stderr, "--- report head ---\n%.800s\n", text);
        free(text);
        return 1;
    }

    printf("CORPSE_PASS: %s (pid=%d, sig+far+regs+bt verified)\n", found_path, (int)child);
    free(text);
    return 0;
}

static int
test_proc_pidinfo_and_fds(void)
{
    printf("=== TEST B: proc_pidinfo / proc_pidfdinfo ===\n");
    const char *vnode_path = "/tmp/hb-l1-procinfo-test.txt";
    int vfd = open(vnode_path, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (vfd < 0) { perror("open vnode"); return 1; }
    (void)write(vfd, "hello\n", 6);

    int pfd[2];
    if (pipe(pfd) != 0) { perror("pipe"); return 1; }

    int ufd[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, ufd) != 0) { perror("socketpair"); return 1; }

    int tfd = socket(AF_INET, SOCK_STREAM, 0);
    if (tfd < 0) { perror("socket AF_INET"); return 1; }

    int sparse_fd = 42;
    if (dup2(vfd, sparse_fd) != sparse_fd) { perror("dup2 sparse"); return 1; }

    pid_t me = getpid();

    /* 1. PROC_PIDPATHINFO & proc_pidpath */
    char pathbuf[PROC_PIDPATHINFO_MAXSIZE];
    memset(pathbuf, 0, sizeof(pathbuf));
    int plen = proc_pidpath(me, pathbuf, sizeof(pathbuf));
    if (plen <= 0 || strstr(pathbuf, "HB-L1-corpse-pty-probe") == NULL) {
        fprintf(stderr, "FAIL: proc_pidpath returned %d ('%s')\n", plen, pathbuf);
        return 1;
    }

    /* 2. PROC_PIDTASKALLINFO */
    struct proc_taskallinfo tall;
    memset(&tall, 0, sizeof(tall));
    int tr = proc_pidinfo(me, PROC_PIDTASKALLINFO, 0, &tall, sizeof(tall));
    if (tr != (int)sizeof(tall) || (pid_t)tall.pbsd.pbi_pid != me) {
        fprintf(stderr, "FAIL: PROC_PIDTASKALLINFO ret=%d pid=%d (expected %d)\n",
                tr, tall.pbsd.pbi_pid, (int)me);
        return 1;
    }

    /* 3. __proc_info_extended_id */
    struct proc_bsdinfo bsd_ext;
    memset(&bsd_ext, 0, sizeof(bsd_ext));
    int er = __proc_info_extended_id(PROC_INFO_CALL_PIDINFO, me, PROC_PIDTBSDINFO,
                                     0, 0, 0, &bsd_ext, sizeof(bsd_ext));
    if (er != (int)sizeof(bsd_ext) || (pid_t)bsd_ext.pbi_pid != me) {
        fprintf(stderr, "FAIL: __proc_info_extended_id ret=%d errno=%d\n", er, errno);
        return 1;
    }

    /* 4. PROC_PIDLISTFDS (including sparse_fd=42 with a tight buffer!) */
    int sz = proc_pidinfo(me, PROC_PIDLISTFDS, 0, NULL, 0);
    if (sz <= 0) {
        fprintf(stderr, "FAIL: PROC_PIDLISTFDS size query returned %d\n", sz);
        return 1;
    }
    struct proc_fdinfo *fds = calloc(1, (size_t)sz);
    int got = proc_pidinfo(me, PROC_PIDLISTFDS, 0, fds, sz);
    if (got <= 0) {
        fprintf(stderr, "FAIL: PROC_PIDLISTFDS returned %d\n", got);
        free(fds);
        return 1;
    }
    int nfds = got / (int)sizeof(struct proc_fdinfo);
    bool seen_vnode = false, seen_pipe = false, seen_unix = false, seen_tcp = false, seen_sparse = false;
    for (int i = 0; i < nfds; i++) {
        if (fds[i].proc_fd == vfd && fds[i].proc_fdtype == PROX_FDTYPE_VNODE) seen_vnode = true;
        if (fds[i].proc_fd == pfd[0] && fds[i].proc_fdtype == PROX_FDTYPE_PIPE) seen_pipe = true;
        if (fds[i].proc_fd == ufd[0] && fds[i].proc_fdtype == PROX_FDTYPE_SOCKET) seen_unix = true;
        if (fds[i].proc_fd == tfd && fds[i].proc_fdtype == PROX_FDTYPE_SOCKET) seen_tcp = true;
        if (fds[i].proc_fd == sparse_fd && fds[i].proc_fdtype == PROX_FDTYPE_VNODE) seen_sparse = true;
    }
    free(fds);

    /* Also test tight buffer (< sparse_fd slots) still finds sparse_fd=42 */
    struct proc_fdinfo tight[24];
    int tgot = proc_pidinfo(me, PROC_PIDLISTFDS, 0, tight, sizeof(tight));
    bool tight_sparse = false;
    for (int i = 0; i < tgot / (int)sizeof(struct proc_fdinfo); i++) {
        if (tight[i].proc_fd == sparse_fd) tight_sparse = true;
    }

    if (!seen_vnode || !seen_pipe || !seen_unix || !seen_tcp || !seen_sparse || !tight_sparse) {
        fprintf(stderr, "FAIL: PROC_PIDLISTFDS missing FDs (v=%d p=%d u=%d t=%d sp=%d tight=%d)\n",
                seen_vnode, seen_pipe, seen_unix, seen_tcp, seen_sparse, tight_sparse);
        return 1;
    }

    /* 5. PROC_PIDFDVNODEPATHINFO */
    struct vnode_fdinfowithpath vfi;
    memset(&vfi, 0, sizeof(vfi));
    int vr = proc_pidfdinfo(me, vfd, PROC_PIDFDVNODEPATHINFO, &vfi, sizeof(vfi));
    if (vr != (int)sizeof(vfi) || strstr(vfi.pvip.vip_path, "hb-l1-procinfo-test.txt") == NULL) {
        fprintf(stderr, "FAIL: PROC_PIDFDVNODEPATHINFO ret=%d path='%s'\n", vr, vfi.pvip.vip_path);
        return 1;
    }

    /* 6. PROC_PIDFDPIPEINFO */
    struct pipe_fdinfo pfi;
    memset(&pfi, 0, sizeof(pfi));
    int pr = proc_pidfdinfo(me, pfd[0], PROC_PIDFDPIPEINFO, &pfi, sizeof(pfi));
    if (pr != (int)sizeof(pfi) || pfi.pipeinfo.pipe_handle == 0) {
        fprintf(stderr, "FAIL: PROC_PIDFDPIPEINFO ret=%d handle=%llu\n",
                pr, (unsigned long long)pfi.pipeinfo.pipe_handle);
        return 1;
    }

    /* 7. PROC_PIDFDSOCKETINFO (AF_UNIX and AF_INET) */
    struct socket_fdinfo sfi_u, sfi_t;
    memset(&sfi_u, 0, sizeof(sfi_u));
    memset(&sfi_t, 0, sizeof(sfi_t));
    int sr_u = proc_pidfdinfo(me, ufd[0], PROC_PIDFDSOCKETINFO, &sfi_u, sizeof(sfi_u));
    int sr_t = proc_pidfdinfo(me, tfd, PROC_PIDFDSOCKETINFO, &sfi_t, sizeof(sfi_t));
    if (sr_u != (int)sizeof(sfi_u) || sfi_u.psi.soi_family != AF_UNIX ||
        sr_t != (int)sizeof(sfi_t) || sfi_t.psi.soi_family != AF_INET) {
        fprintf(stderr, "FAIL: PROC_PIDFDSOCKETINFO u=(%d,fam=%d) t=(%d,fam=%d)\n",
                sr_u, sfi_u.psi.soi_family, sr_t, sfi_t.psi.soi_family);
        return 1;
    }

    close(sparse_fd); close(tfd); close(ufd[0]); close(ufd[1]);
    close(pfd[0]); close(pfd[1]); close(vfd);
    unlink(vnode_path);

    printf("PROCINFO_PASS: path+taskall+ext_id+listfds(%d)+vnode+pipe+sock(unix/inet)+sparse42\n", nfds);
    return 0;
}

static bool
wait_token(int fd, const char *tok, int timeout_ms)
{
    char acc[1024];
    size_t used = 0;
    acc[0] = '\0';
    int elapsed = 0;
    while (elapsed < timeout_ms) {
        struct pollfd p = { .fd = fd, .events = POLLIN };
        int r = poll(&p, 1, 50);
        if (r > 0 && (p.revents & POLLIN)) {
            char tmp[128];
            ssize_t n = read(fd, tmp, sizeof(tmp));
            if (n > 0) {
                size_t copy = (size_t)n;
                if (used + copy >= sizeof(acc)) {
                    size_t drop = (used + copy) - sizeof(acc) + 1;
                    if (drop < used) {
                        memmove(acc, acc + drop, used - drop);
                        used -= drop;
                    } else {
                        used = 0;
                    }
                }
                memcpy(acc + used, tmp, copy);
                used += copy;
                acc[used] = '\0';
                if (strstr(acc, tok) != NULL) return true;
            }
        }
        elapsed += 50;
    }
    fprintf(stderr, "FAIL: timeout waiting for '%s' (got '%s')\n", tok, acc);
    return false;
}

static int
run_nested_pty_inner(void)
{
    /* Verify outer PTY gave us a real controlling terminal */
    int ctty = open("/dev/tty", O_RDWR);
    if (ctty < 0) {
        fprintf(stderr, "FAIL: outer child cannot open /dev/tty: %s\n", strerror(errno));
        return 1;
    }
    close(ctty);

    struct winsize ws = { .ws_row = 24, .ws_col = 80 };
    int inner_m = -1;
    pid_t inner = forkpty(&inner_m, NULL, NULL, &ws);
    if (inner < 0) {
        perror("inner forkpty");
        return 1;
    }
    if (inner == 0) {
        /* Inner nested session leader (acts like a shell inside tmux) */
        signal(SIGTTOU, SIG_IGN);
        signal(SIGTTIN, SIG_IGN);
        signal(SIGTSTP, SIG_IGN);

        int ic = open("/dev/tty", O_RDWR);
        if (ic < 0) _exit(10);
        close(ic);

        pid_t job = fork();
        if (job < 0) _exit(12);
        if (job == 0) {
            /* Foreground child job in its own process group (pg_jobc == 1) */
            setpgid(0, 0);
            struct sigaction sa;
            memset(&sa, 0, sizeof(sa));
            sa.sa_handler = on_winch;
            sigaction(SIGWINCH, &sa, NULL);
            sa.sa_handler = on_int;
            sigaction(SIGINT, &sa, NULL);
            sa.sa_handler = on_cont;
            sigaction(SIGCONT, &sa, NULL);
            signal(SIGTSTP, SIG_DFL);

            /* Wait until shell hands us the foreground pgrp */
            for (int i = 0; i < 200 && tcgetpgrp(STDIN_FILENO) != getpgrp(); i++) {
                usleep(5000);
            }
            if (tcgetpgrp(STDIN_FILENO) != getpgrp()) _exit(13);

            write(STDOUT_FILENO, "INNER_READY\n", 12);

            while (!g_got_winch) usleep(10000);
            struct winsize cur;
            memset(&cur, 0, sizeof(cur));
            if (ioctl(STDIN_FILENO, TIOCGWINSZ, &cur) != 0 || cur.ws_row != 44 || cur.ws_col != 132) {
                _exit(11);
            }
            write(STDOUT_FILENO, "WINCH_OK\n", 9);

            while (!g_got_int) usleep(10000);
            write(STDOUT_FILENO, "INT_OK\n", 7);

            /* Wait for SIGTSTP (default stop) + SIGCONT (resumed by fg) */
            while (!g_got_cont) usleep(10000);
            write(STDOUT_FILENO, "CONT_OK\n", 8);
            _exit(0);
        }

        /* Put child job in its own pgrp and hand it foreground control */
        (void)setpgid(job, job);
        if (tcsetpgrp(STDIN_FILENO, job) != 0) _exit(14);

        /* Wait for job to stop on Ctrl-Z (SIGTSTP) */
        int jst = 0;
        if (waitpid(job, &jst, WUNTRACED) != job ||
            !WIFSTOPPED(jst) || WSTOPSIG(jst) != SIGTSTP) {
            _exit(15);
        }
        write(STDOUT_FILENO, "TSTP_STOPPED\n", 13);

        /* Perform fg: restore foreground pgrp and send SIGCONT */
        if (tcsetpgrp(STDIN_FILENO, job) != 0) _exit(16);
        if (kill(-job, SIGCONT) != 0) _exit(17);

        if (waitpid(job, &jst, 0) != job || !WIFEXITED(jst) || WEXITSTATUS(jst) != 0) {
            _exit(18);
        }
        _exit(0);
    }

    if (!wait_token(inner_m, "INNER_READY", 3000)) return 1;

    /* 1. TIOCSWINSZ -> SIGWINCH */
    struct winsize ws2 = { .ws_row = 44, .ws_col = 132 };
    if (ioctl(inner_m, TIOCSWINSZ, &ws2) != 0) {
        perror("TIOCSWINSZ");
        return 1;
    }
    if (!wait_token(inner_m, "WINCH_OK", 3000)) return 1;

    /* 2. Ctrl-C -> SIGINT */
    char ctrl_c = 0x03;
    if (write(inner_m, &ctrl_c, 1) != 1) return 1;
    if (!wait_token(inner_m, "INT_OK", 3000)) return 1;

    /* 3. Ctrl-Z -> SIGTSTP (foreground job stops), then shell fg -> SIGCONT */
    char ctrl_z = 0x1a;
    if (write(inner_m, &ctrl_z, 1) != 1) return 1;
    if (!wait_token(inner_m, "TSTP_STOPPED", 3000)) return 1;
    if (!wait_token(inner_m, "CONT_OK", 3000)) return 1;

    int st = 0;
    if (waitpid(inner, &st, 0) != inner || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        fprintf(stderr, "FAIL: inner child exit status=0x%x\n", st);
        return 1;
    }
    close(inner_m);
    return 0;
}

static int
test_nested_pty_job_control(void)
{
    printf("=== TEST C: Nested forkpty & Job Control ===\n");
    struct winsize ws = { .ws_row = 24, .ws_col = 80 };
    int outer_m = -1;
    pid_t outer = forkpty(&outer_m, NULL, NULL, &ws);
    if (outer < 0) {
        perror("outer forkpty");
        return 1;
    }
    if (outer == 0) {
        int rc = run_nested_pty_inner();
        _exit(rc);
    }

    /* Drain outer master while waiting for outer child */
    int st = 0;
    for (;;) {
        struct pollfd p = { .fd = outer_m, .events = POLLIN };
        if (poll(&p, 1, 50) > 0 && (p.revents & POLLIN)) {
            char drain[256];
            ssize_t n = read(outer_m, drain, sizeof(drain));
            if (n > 0) (void)fwrite(drain, 1, (size_t)n, stdout);
        }
        pid_t w = waitpid(outer, &st, WNOHANG);
        if (w == outer) break;
    }
    close(outer_m);

    if (!WIFEXITED(st) || WEXITSTATUS(st) != 0) {
        fprintf(stderr, "FAIL: nested PTY outer child failed (st=0x%x)\n", st);
        return 1;
    }
    printf("PTY_PASS: nested forkpty + TIOCSCTTY + TIOCSWINSZ->SIGWINCH + Ctrl-C + Ctrl-Z/SIGCONT\n");
    return 0;
}

int
main(void)
{
    int rc = 0;
    rc |= test_corpse_crash_report();
    rc |= test_proc_pidinfo_and_fds();
    rc |= test_nested_pty_job_control();
    if (rc == 0) {
        printf("HB-L1-CORPSE-PTY-PROBE: ALL PASS\n");
    } else {
        printf("HB-L1-CORPSE-PTY-PROBE: FAIL\n");
    }
    return rc;
}
