/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C112 tty/pty probe: openpty/posix_openpt pairs, isatty/ttyname/ttyname_r,
 * ptsname/ptsname_r, grantpt/unlockpt, ctermid, ttyslot with and without a
 * controlling terminal, login_tty and forkpty in children, and daemon()
 * nochdir/noclose combinations verified through a pipe in the grandchild.
 * Pty device numbers differ per run, so names are pinned by relationship
 * (ttyname == ptsname == openpty name) and prefix, never by number.
 */
#include "C112-probe.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>
#include <util.h>

static int
read_all_poll(int fd, char *buf, size_t cap, int timeout_ms)
{
	size_t got = 0;
	int waited = 0;

	while (got < cap - 1 && waited < timeout_ms) {
		struct pollfd pfd = { .fd = fd, .events = POLLIN };
		int r = poll(&pfd, 1, 100);
		ssize_t n;
		if (r < 0)
			break;
		if (r == 0) {
			waited += 100;
			continue;
		}
		n = read(fd, buf + got, cap - 1 - got);
		if (n <= 0)
			break;
		got += (size_t)n;
		buf[got] = 0;
	}
	buf[got] = 0;
	return (int)got;
}

static void
daemon_case(int nochdir, int noclose, const char *tmpdir,
    const char *tmp_real, const char *tag)
{
	int pfd[2], st;
	pid_t pid;
	char buf[1024];
	int n;

	if (pipe(pfd) != 0) {
		line(tag, "pipefail");
		return;
	}
	pid = fork();
	if (pid == 0) {
		int reg, r, isn0, isn1, isn2, tty1;
		char cwd[PATH_MAX];
		struct stat s0, s1, s2, sn;

		close(pfd[0]);
		alarm(5);
		reg = open("/tmp/C112-daemon-fdlog", O_RDWR | O_CREAT | O_TRUNC, 0644);
		if (reg < 0)
			_exit(90);
		dup2(reg, 0);
		dup2(reg, 1);
		dup2(reg, 2);
		if (reg > 2)
			close(reg);
		if (chdir(tmpdir) != 0)
			_exit(91);
		r = daemon(nochdir, noclose);
		stat("/dev/null", &sn);
		fstat(0, &s0);
		fstat(1, &s1);
		fstat(2, &s2);
		isn0 = s0.st_rdev == sn.st_rdev && S_ISCHR(s0.st_mode);
		isn1 = s1.st_rdev == sn.st_rdev && S_ISCHR(s1.st_mode);
		isn2 = s2.st_rdev == sn.st_rdev && S_ISCHR(s2.st_mode);
		tty1 = isatty(1);
		if (getcwd(cwd, sizeof cwd) == NULL)
			snprintf(cwd, sizeof cwd, "?");
		dprintf(pfd[1],
		    "r=%d cwd_root=%d cwd_tmp=%d null012=%d%d%d tty1=%d",
		    r, strcmp(cwd, "/") == 0, strcmp(cwd, tmp_real) == 0,
		    isn0, isn1, isn2, tty1);
		_exit(0);
	}
	close(pfd[1]);
	buf[0] = 0;
	n = read_all_poll(pfd[0], buf, sizeof buf, 8000);
	(void)n;
	close(pfd[0]);
	waitpid(pid, &st, 0);
	line(tag, "sig=%d %s", WIFSIGNALED(st) ? WTERMSIG(st) : 0, buf);
}

static void
ctty_child(const char *tag)
{
	int pfd[2], st;
	pid_t pid;
	char buf[512];

	if (pipe(pfd) != 0)
		return;
	pid = fork();
	if (pid == 0) {
		int m = -1, s = -1, slot_noctty, slot_ctty, lr, ia;
		char nm[128];
		const char *tn;

		close(pfd[0]);
		alarm(3);
		setsid();
		slot_noctty = ttyslot();
		if (openpty(&m, &s, nm, NULL, NULL) != 0)
			_exit(80);
		grantpt(m);
		unlockpt(m);
		lr = login_tty(s);
		ia = isatty(0);
		tn = ttyname(0);
		slot_ctty = ttyslot();
		dprintf(pfd[1],
		    "noctty_slot=%d loginrc=%d isatty0=%d ttyname0eq=%d slot=%d",
		    slot_noctty, lr, ia,
		    tn != NULL && strcmp(tn, nm) == 0, slot_ctty);
		_exit(0);
	}
	close(pfd[1]);
	buf[0] = 0;
	read_all_poll(pfd[0], buf, sizeof buf, 8000);
	close(pfd[0]);
	waitpid(pid, &st, 0);
	line(tag, "sig=%d %s", WIFSIGNALED(st) ? WTERMSIG(st) : 0, buf);
}

int
main(int argc, char **argv)
{
	int m = -1, s = -1, nullfd, regfd, pipefd[2];
	char namebuf[128], tbuf[256], pbuf[256];
	struct termios tio, got;
	struct winsize ws, gws;
	const char *tn, *pn;
	int rc, e;

	memset(&tio, 0, sizeof tio);
	tio.c_iflag = BRKINT;
	tio.c_oflag = OPOST;
	tio.c_cflag = CS8 | CREAD;
	tio.c_lflag = ICANON | ECHO;
	memset(&ws, 0, sizeof ws);
	ws.ws_row = 33;
	ws.ws_col = 111;
	rc = openpty(&m, &s, namebuf, &tio, &ws);
	line("openpty.rc", "%d", rc);
	line("openpty.name_prefix", "%d",
	    strncmp(namebuf, "/dev/tty", 8) == 0);
	line("pty.isatty_m", "%d", isatty(m));
	line("pty.isatty_s", "%d", isatty(s));
	tn = ttyname(s);
	pn = ptsname(m);
	line("pty.ttyname_eq_openpty", "%d", tn && strcmp(tn, namebuf) == 0);
	line("pty.ptsname_eq_openpty", "%d", pn && strcmp(pn, namebuf) == 0);
	line("pty.ttyname_eq_ptsname", "%d", tn && pn && strcmp(tn, pn) == 0);
	memset(&gws, 0, sizeof gws);
	line("pty.winsz_rc", "%d", ioctl(s, TIOCGWINSZ, &gws));
	line("pty.winsz_row", "%d", gws.ws_row);
	line("pty.winsz_col", "%d", gws.ws_col);
	memset(&got, 0, sizeof got);
	line("pty.tcgetattr_rc", "%d", tcgetattr(s, &got));
	line("pty.termios_icanon", "%d", (got.c_lflag & ICANON) != 0);
	line("pty.termios_echo", "%d", (got.c_lflag & ECHO) != 0);
	line("pty.termios_cs8", "%d", (got.c_cflag & CSIZE) == CS8);

	errno = 0;
	tn = ttyname(m);
	e = errno;
	line("ttyname.master_null", "%d", tn == NULL);
	line("ttyname.master_errno", "%d", e);
	errno = 0;
	tn = ttyname(-1);
	e = errno;
	line("ttyname.badfd_null", "%d", tn == NULL);
	line("ttyname.badfd_errno", "%d", e);
	nullfd = open("/dev/null", O_RDWR);
	errno = 0;
	tn = ttyname(nullfd);
	e = errno;
	line("ttyname.null_null", "%d", tn == NULL);
	line("ttyname.null_errno", "%d", e);
	line("ttyname.null_isatty", "%d", isatty(nullfd));
	rc = ttyname_r(s, tbuf, sizeof tbuf);
	line("ttyname_r.slave.rc", "%d", rc);
	line("ttyname_r.slave.eq", "%d", strcmp(tbuf, namebuf) == 0);
	rc = ttyname_r(s, tbuf, 8);
	line("ttyname_r.small.rc", "%d", rc);
	rc = ttyname_r(nullfd, tbuf, sizeof tbuf);
	line("ttyname_r.null.rc", "%d", rc);
	rc = ttyname_r(m, tbuf, sizeof tbuf);
	line("ttyname_r.master.rc", "%d", rc);
	rc = ttyname_r(-1, tbuf, sizeof tbuf);
	line("ttyname_r.badfd.rc", "%d", rc);

	errno = 0;
	pn = ptsname(s);
	e = errno;
	line("ptsname.slave_null", "%d", pn == NULL);
	line("ptsname.slave_errno", "%d", e);
	errno = 0;
	pn = ptsname(nullfd);
	e = errno;
	line("ptsname.null_null", "%d", pn == NULL);
	line("ptsname.null_errno", "%d", e);
	errno = 0;
	rc = ptsname_r(m, pbuf, sizeof pbuf);
	e = errno;
	line("ptsname_r.master.rc", "%d", rc);
	line("ptsname_r.master.eq", "%d", strcmp(pbuf, namebuf) == 0);
	errno = 0;
	rc = ptsname_r(m, pbuf, 4);
	e = errno;
	line("ptsname_r.small.rc", "%d", rc);
	line("ptsname_r.small.errno", "%d", e);
	memset(pbuf, 0, sizeof pbuf);
	errno = 0;
	rc = ptsname_r(s, pbuf, sizeof pbuf);
	e = errno;
	line("ptsname_r.slave.rc", "%d", rc);
	line("ptsname_r.slave.errno", "%d", e);
	errno = 0;
	rc = ptsname_r(nullfd, pbuf, sizeof pbuf);
	e = errno;
	line("ptsname_r.null.rc", "%d", rc);
	line("ptsname_r.null.errno", "%d", e);

	line("grantpt.master", "%d", grantpt(m));
	line("unlockpt.master", "%d", unlockpt(m));
	errno = 0;
	rc = grantpt(s);
	line("grantpt.slave.rc", "%d", rc);
	line("grantpt.slave.errno", "%d", errno);
	errno = 0;
	rc = unlockpt(s);
	line("unlockpt.slave.rc", "%d", rc);
	line("unlockpt.slave.errno", "%d", errno);

	errno = 0;
	rc = isatty(-1);
	e = errno;
	line("isatty.badfd", "%d", rc);
	line("isatty.badfd_errno", "%d", e);
	regfd = open("/tmp/C112-isatty-reg", O_RDWR | O_CREAT | O_TRUNC, 0644);
	line("isatty.regfile", "%d", isatty(regfd));
	if (pipe(pipefd) == 0) {
		line("isatty.pipe_r", "%d", isatty(pipefd[0]));
		line("isatty.pipe_w", "%d", isatty(pipefd[1]));
		close(pipefd[0]);
		close(pipefd[1]);
	}
	close(regfd);
	unlink("/tmp/C112-isatty-reg");

	{
		char cbuf[64];
		char *r = ctermid(cbuf);
		line("ctermid.buf_content_eq_static", "%d",
		    r != NULL && strcmp(cbuf, ctermid(NULL)) == 0);
		line_str("ctermid.val", cbuf);
		line("ctermid.static", "%d",
		    ctermid(NULL) != NULL &&
		    strcmp(ctermid(NULL), "/dev/tty") == 0);
	}

	{
		int pm = posix_openpt(O_RDWR | O_NOCTTY);
		line("posix_openpt.nonneg", "%d", pm >= 0);
		if (pm >= 0) {
			const char *pp = ptsname(pm);
			line("posix_openpt.ptsname_prefix", "%d",
			    pp && strncmp(pp, "/dev/tty", 8) == 0);
			line("posix_openpt.grant", "%d", grantpt(pm));
			line("posix_openpt.unlock", "%d", unlockpt(pm));
			close(pm);
		}
		line("posix_openpt.badflags", "%d",
		    posix_openpt(O_WRONLY | O_NOCTTY) >= 0);
	}

	ctty_child("ctty.login_tty");

	{
		int fm = -1, st;
		pid_t pid = forkpty(&fm, NULL, NULL, NULL);
		line("forkpty.parent_nonneg", "%d", pid >= 0);
		if (pid == 0) {
			alarm(3);
			printf("child-isatty=%d-ttyname0=%d\n", isatty(0),
			    ttyname(0) != NULL);
			fflush(stdout);
			_exit(7);
		}
		if (pid > 0) {
			char buf[512];
			read_all_poll(fm, buf, sizeof buf, 5000);
			line("forkpty.child_report", "%s",
			    strstr(buf, "child-isatty=1-ttyname0=1") ? "ok" : "bad");
			waitpid(pid, &st, 0);
			line("forkpty.child_exit", "%d",
			    WIFEXITED(st) ? WEXITSTATUS(st) : -1);
			close(fm);
		}
	}

	{
		char tmpl[] = "/tmp/C112-daemonXXXXXX";
		char *td = mkdtemp(tmpl);
		char real[PATH_MAX];
		line("daemon.mkdtemp_ok", "%d", td != NULL);
		if (td && realpath(td, real) != NULL) {
			daemon_case(1, 1, td, real, "daemon.11");
			daemon_case(0, 0, td, real, "daemon.00");
			daemon_case(0, 1, td, real, "daemon.01");
			daemon_case(1, 0, td, real, "daemon.10");
			daemon_case(5, 7, td, real, "daemon.57");
		}
		if (td) {
			rmdir(td);
			unlink("/tmp/C112-daemon-fdlog");
		}
	}

	if (m >= 0)
		close(m);
	if (s >= 0)
		close(s);
	close(nullfd);
	return c112_finish(argc, argv, "C112-T");
}
