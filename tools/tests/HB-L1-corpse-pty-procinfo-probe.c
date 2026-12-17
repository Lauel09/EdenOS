/* SPDX-License-Identifier: MPL-2.0
 *
 * HB-L1-corpse-pty-procinfo-probe.c: Dual-arch (arm64 + amd64) in-guest probe.
 * Verifies:
 *   (a) Deliberate SIGSEGV child produces a symbolicated .crash report in
 *       /Library/Logs/DiagnosticReports/ with signal, faulting address,
 *       arch registers, and backtrace.
 *   (b) proc_pidinfo / proc_pidfdinfo (PROC_PIDLISTFDS, PROC_PIDFDVNODEPATHINFO,
 *       PROC_PIDFDSOCKETINFO, PROC_PIDTASKALLINFO, PROC_PIDVNODEPATHINFO,
 *       PROC_PIDFDPIPEINFO, PROC_PIDPATHINFO, __proc_info_extended_id).
 *   (c) Nested PTY (openpty+setsid+TIOCSCTTY -> forkpty -> foreground job)
 *       delivers tcsetpgrp/tcgetpgrp, TIOCSWINSZ/TIOCGWINSZ->SIGWINCH,
 *       Ctrl-C (SIGINT), and Ctrl-Z (SIGTSTP)/SIGCONT cleanly.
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
    if (child < 0) { perror("fork"); return 1; }
    if (child == 0) {
        volatile uint64_t *bad = (volatile uint64_t *)0x0000000dead00000ULL;
        *bad = 0x42;
        _exit(0);
    }

    int st = 0;
    if (waitpid(child, &st, 0) != child) { perror("waitpid"); return 1; }
    if (!WIFSIGNALED(st) || WTERMSIG(st) != SIGSEGV) {
        fprintf(stderr, "FAIL: child status=0x%x (expected SIGSEGV)\n", st);
        return 1;
    }

    char pid_suffix[32];
    snprintf(pid_suffix, sizeof(pid_suffix), "-%d.crash", (int)child);
    size_t sfx_len = strlen(pid_suffix);

    char found_path[512] = {0};
    for (int tries = 0; tries < 80 && !found_path[0]; tries++) {
        DIR *d = opendir("/Library/Logs/DiagnosticReports");
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL) {
                size_t nlen = strlen(de->d_name);
                if (nlen >= sfx_len && strcmp(de->d_name + nlen - sfx_len, pid_suffix) == 0) {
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
    bool ok_far = (strstr(text, "dead00000") != NULL);
#if defined(__aarch64__) || defined(__arm64__)
    bool ok_reg = (strstr(text, "pc:") != NULL && strstr(text, "sp:") != NULL && strstr(text, "fp:") != NULL);
    bool ok_os  = (strstr(text, "EdenOS (ARM64)") != NULL);
#elif defined(__x86_64__)
    bool ok_reg = (strstr(text, "rip:") != NULL && strstr(text, "rsp:") != NULL && strstr(text, "rbp:") != NULL);
    bool ok_os  = (strstr(text, "EdenOS (x86_64)") != NULL);
#else
    bool ok_reg = true;
    bool ok_os  = true;
#endif
    bool ok_bt  = (strstr(text, "Thread 0 Crashed") != NULL);
    if (!ok_sig || !ok_far || !ok_reg || !ok_bt || !ok_os) {
        fprintf(stderr, "FAIL: crash report %s missing fields (sig=%d far=%d reg=%d bt=%d os=%d)\n",
                found_path, ok_sig, ok_far, ok_reg, ok_bt, ok_os);
        fprintf(stderr, "--- report head ---\n%.900s\n", text);
        free(text);
        return 1;
    }

    printf("CORPSE_PASS: %s (pid=%d, sig+far+regs+bt+os verified)\n", found_path, (int)child);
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
    if (plen <= 0 || strstr(pathbuf, "HB-L1-corpse-pty-procinfo-probe") == NULL) {
        fprintf(stderr, "FAIL: proc_pidpath returned %d ('%s')\n", plen, pathbuf);
        return 1;
    }

    /* 2. PROC_PIDTASKALLINFO */
    struct proc_taskallinfo tall;
    memset(&tall, 0, sizeof(tall));
    int tr = proc_pidinfo(me, PROC_PIDTASKALLINFO, 0, &tall, sizeof(tall));
    if (tr != (int)sizeof(tall) || (pid_t)tall.pbsd.pbi_pid != me || tall.ptinfo.pti_threadnum < 1) {
        fprintf(stderr, "FAIL: PROC_PIDTASKALLINFO ret=%d pid=%d thr=%d\n",
                tr, tall.pbsd.pbi_pid, tall.ptinfo.pti_threadnum);
        return 1;
    }

    /* 3. PROC_PIDVNODEPATHINFO (cwd + rootdir) */
    struct proc_vnodepathinfo vpi;
    memset(&vpi, 0, sizeof(vpi));
    char cwd_buf[1024] = {0};
    (void)getcwd(cwd_buf, sizeof(cwd_buf));
    int vpr = proc_pidinfo(me, PROC_PIDVNODEPATHINFO, 0, &vpi, sizeof(vpi));
    if (vpr != (int)sizeof(vpi) || vpi.pvi_cdir.vip_path[0] != '/' ||
        (cwd_buf[0] != '\0' && strcmp(vpi.pvi_cdir.vip_path, cwd_buf) != 0)) {
        fprintf(stderr, "FAIL: PROC_PIDVNODEPATHINFO ret=%d cdir='%s' cwd='%s'\n",
                vpr, vpi.pvi_cdir.vip_path, cwd_buf);
        return 1;
    }

    /* 4. __proc_info_extended_id */
    struct proc_bsdinfo bsd_ext;
    memset(&bsd_ext, 0, sizeof(bsd_ext));
    int er = __proc_info_extended_id(PROC_INFO_CALL_PIDINFO, me, PROC_PIDTBSDINFO,
                                     0, 0, 0, &bsd_ext, sizeof(bsd_ext));
    if (er != (int)sizeof(bsd_ext) || (pid_t)bsd_ext.pbi_pid != me) {
        fprintf(stderr, "FAIL: __proc_info_extended_id ret=%d errno=%d\n", er, errno);
        return 1;
    }

    /* 5. PROC_PIDLISTFDS (full + tight buffer < sparse_fd slots) */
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

    /* 6. PROC_PIDFDVNODEPATHINFO */
    struct vnode_fdinfowithpath vfi;
    memset(&vfi, 0, sizeof(vfi));
    int vr = proc_pidfdinfo(me, vfd, PROC_PIDFDVNODEPATHINFO, &vfi, sizeof(vfi));
    if (vr != (int)sizeof(vfi) || strstr(vfi.pvip.vip_path, "hb-l1-procinfo-test.txt") == NULL) {
        fprintf(stderr, "FAIL: PROC_PIDFDVNODEPATHINFO ret=%d path='%s'\n", vr, vfi.pvip.vip_path);
        return 1;
    }

    /* 7. PROC_PIDFDPIPEINFO */
    struct pipe_fdinfo pfi;
    memset(&pfi, 0, sizeof(pfi));
    int pr = proc_pidfdinfo(me, pfd[0], PROC_PIDFDPIPEINFO, &pfi, sizeof(pfi));
    if (pr != (int)sizeof(pfi) || pfi.pipeinfo.pipe_handle == 0) {
        fprintf(stderr, "FAIL: PROC_PIDFDPIPEINFO ret=%d handle=%llu\n",
                pr, (unsigned long long)pfi.pipeinfo.pipe_handle);
        return 1;
    }

    /* 8. PROC_PIDFDSOCKETINFO (AF_UNIX and AF_INET) */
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

    printf("PROCINFO_PASS: path+taskall+vnodepath+ext_id+listfds(%d)+fdvnode+pipe+sock(unix/inet)+sparse42\n", nfds);
    return 0;
}

struct pty_stream {
    int fd;
    char buf[2048];
    size_t used;
};

static bool
wait_token(struct pty_stream *st, const char *tok, int timeout_ms)
{
    size_t tlen = strlen(tok);
    int elapsed = 0;
    while (elapsed < timeout_ms) {
        char *hit = strstr(st->buf, tok);
        if (hit != NULL) {
            size_t consume = (size_t)(hit - st->buf) + tlen;
            memmove(st->buf, st->buf + consume, st->used - consume);
            st->used -= consume;
            st->buf[st->used] = '\0';
            return true;
        }
        struct pollfd p = { .fd = st->fd, .events = POLLIN };
        int r = poll(&p, 1, 50);
        if (r > 0 && (p.revents & POLLIN)) {
            char tmp[128];
            ssize_t n = read(st->fd, tmp, sizeof(tmp));
            if (n > 0) {
                size_t copy = (size_t)n;
                if (st->used + copy >= sizeof(st->buf)) {
                    size_t drop = (st->used + copy) - sizeof(st->buf) + 1;
                    if (drop < st->used) {
                        memmove(st->buf, st->buf + drop, st->used - drop);
                        st->used -= drop;
                    } else {
                        st->used = 0;
                    }
                }
                memcpy(st->buf + st->used, tmp, copy);
                st->used += copy;
                st->buf[st->used] = '\0';
            }
        }
        elapsed += 50;
    }
    fprintf(stderr, "FAIL: timeout waiting for '%s' (got '%s')\n", tok, st->buf);
    return false;
}

static int
run_nested_pty_inner(void)
{
    int ctty = open("/dev/tty", O_RDWR);
    if (ctty < 0) {
        fprintf(stderr, "FAIL: outer child cannot open /dev/tty: %s\n", strerror(errno));
        return 1;
    }
    close(ctty);

    struct winsize ws = { .ws_row = 24, .ws_col = 80 };
    int inner_m = -1;
    pid_t inner = forkpty(&inner_m, NULL, NULL, &ws);
    if (inner < 0) { perror("inner forkpty"); return 1; }
    if (inner == 0) {
        signal(SIGTTOU, SIG_IGN);
        signal(SIGTTIN, SIG_IGN);
        signal(SIGTSTP, SIG_IGN);

        int ic = open("/dev/tty", O_RDWR);
        if (ic < 0) _exit(10);
        close(ic);

        pid_t job = fork();
        if (job < 0) _exit(12);
        if (job == 0) {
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

            for (int i = 0; i < 400 && tcgetpgrp(STDIN_FILENO) != getpgrp(); i++) {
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

            while (!g_got_cont) usleep(10000);
            write(STDOUT_FILENO, "CONT_OK\n", 8);
            _exit(0);
        }

        (void)setpgid(job, job);
        if (tcsetpgrp(STDIN_FILENO, job) != 0) _exit(14);

        int jst = 0;
        if (waitpid(job, &jst, WUNTRACED) != job ||
            !WIFSTOPPED(jst) || WSTOPSIG(jst) != SIGTSTP) {
            _exit(15);
        }
        write(STDOUT_FILENO, "TSTP_STOPPED\n", 13);

        if (tcsetpgrp(STDIN_FILENO, job) != 0) _exit(16);
        if (kill(-job, SIGCONT) != 0) _exit(17);

        if (waitpid(job, &jst, 0) != job || !WIFEXITED(jst) || WEXITSTATUS(jst) != 0) {
            _exit(18);
        }
        _exit(0);
    }

    struct pty_stream ps;
    memset(&ps, 0, sizeof(ps));
    ps.fd = inner_m;

    if (!wait_token(&ps, "INNER_READY", 6000)) return 1;

    struct winsize ws2 = { .ws_row = 44, .ws_col = 132 };
    if (ioctl(inner_m, TIOCSWINSZ, &ws2) != 0) { perror("TIOCSWINSZ"); return 1; }
    if (!wait_token(&ps, "WINCH_OK", 6000)) return 1;

    char ctrl_c = 0x03;
    if (write(inner_m, &ctrl_c, 1) != 1) return 1;
    if (!wait_token(&ps, "INT_OK", 6000)) return 1;

    char ctrl_z = 0x1a;
    if (write(inner_m, &ctrl_z, 1) != 1) return 1;
    if (!wait_token(&ps, "TSTP_STOPPED", 6000)) return 1;
    if (!wait_token(&ps, "CONT_OK", 6000)) return 1;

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
    printf("=== TEST C: Nested PTY (openpty+setsid+TIOCSCTTY -> forkpty) ===\n");
    struct winsize ws = { .ws_row = 24, .ws_col = 80 };
    int outer_m = -1, outer_s = -1;
    if (openpty(&outer_m, &outer_s, NULL, NULL, &ws) != 0) {
        perror("openpty");
        return 1;
    }
    pid_t outer = fork();
    if (outer < 0) { perror("fork outer"); close(outer_m); close(outer_s); return 1; }
    if (outer == 0) {
        close(outer_m);
        if (setsid() < 0) _exit(20);
        if (ioctl(outer_s, TIOCSCTTY, 0) != 0) _exit(21);
        dup2(outer_s, STDIN_FILENO);
        dup2(outer_s, STDOUT_FILENO);
        dup2(outer_s, STDERR_FILENO);
        if (outer_s > 2) close(outer_s);
        if (tcgetpgrp(STDIN_FILENO) != getpgrp()) _exit(22);
        int rc = run_nested_pty_inner();
        _exit(rc);
    }
    close(outer_s);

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
    printf("PTY_PASS: openpty+setsid+TIOCSCTTY -> forkpty + TIOCSWINSZ->SIGWINCH + Ctrl-C + Ctrl-Z/SIGCONT\n");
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
        printf("HB-L1-CORPSE-PTY-PROCINFO-PROBE: ALL PASS\n");
    } else {
        printf("HB-L1-CORPSE-PTY-PROCINFO-PROBE: FAIL\n");
    }
    return rc;
}
