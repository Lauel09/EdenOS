/*
 * C5-pipe-pty.c - CANON Phase 1 host/guest differential probe for
 * pipes/pty/termios: blocking and non-blocking pipe I/O, pipe size,
 * SIGPIPE/EPIPE, poll; pty master/slave, raw mode, winsize, ttyname.
 * Fixed output only. <2s.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

static int
readable(int fd, int ms)
{
	struct pollfd pfd;

	pfd.fd = fd;
	pfd.events = POLLIN;
	pfd.revents = 0;
	return poll(&pfd, 1, ms);
}

int
main(void)
{
	int p[2], rc, flags;
	char buf[65536];
	ssize_t n;
	size_t total, got;

	alarm(10);
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C5PTY-BEGIN\n");

	pipe(p);
	write(p[1], "hello", 5);
	memset(buf, 0, sizeof(buf));
	n = read(p[0], buf, sizeof(buf));
	printf("C5PTY pipe-read n=%zd match=%d\n", n,
	    strcmp(buf, "hello") == 0);
	close(p[1]);
	n = read(p[0], buf, sizeof(buf));
	printf("C5PTY pipe-eof n=%zd\n", n);
	close(p[0]);

	pipe(p);
	flags = fcntl(p[0], F_GETFL);
	fcntl(p[0], F_SETFL, flags | O_NONBLOCK);
	errno = 0;
	n = read(p[0], buf, 1);
	printf("C5PTY pipe-empty-nonblock n=%zd errno=%d eagain=%d\n", n,
	    errno, errno == EAGAIN);

	flags = fcntl(p[1], F_GETFL);
	fcntl(p[1], F_SETFL, flags | O_NONBLOCK);
	total = 0;
	for (;;) {
		n = write(p[1], buf, sizeof(buf));
		if (n > 0) {
			total += (size_t)n;
			continue;
		}
		break;
	}
	printf("C5PTY pipe-fill capacity=%zu errno=%d eagain=%d\n",
	    total, errno, errno == EAGAIN);
	got = 0;
	while ((n = read(p[0], buf, sizeof(buf))) > 0)
		got += (size_t)n;
	printf("C5PTY pipe-drain match=%d\n", got == total);

	errno = 0;
	n = write(p[0], "x", 1);
	printf("C5PTY pipe-write-read-end n=%zd errno=%d ebadf=%d\n", n,
	    errno, errno == EBADF);
	errno = 0;
	n = read(p[1], buf, 1);
	printf("C5PTY pipe-read-write-end n=%zd errno=%d ebadf=%d\n", n,
	    errno, errno == EBADF);

	signal(SIGPIPE, SIG_IGN);
	close(p[0]);
	errno = 0;
	n = write(p[1], "x", 1);
	printf("C5PTY pipe-sigpipe n=%zd errno=%d epipe=%d\n", n, errno,
	    errno == EPIPE);
	close(p[1]);
	signal(SIGPIPE, SIG_DFL);

	pipe(p);
	write(p[1], "z", 1);
	{
		struct pollfd pfd;

		pfd.fd = p[0];
		pfd.events = POLLIN;
		pfd.revents = 0;
		rc = poll(&pfd, 1, 100);
		printf("C5PTY poll read rc=%d revents_in=%d\n", rc,
		    (pfd.revents & POLLIN) != 0);
		pfd.fd = p[1];
		pfd.events = POLLOUT;
		pfd.revents = 0;
		rc = poll(&pfd, 1, 100);
		printf("C5PTY poll write rc=%d revents_out=%d\n", rc,
		    (pfd.revents & POLLOUT) != 0);
	}
	close(p[0]);
	close(p[1]);

	{
		int mfd, sfd;
		char *sn;
		struct termios t;
		struct winsize ws, gw;
		char ttybuf[128];

		mfd = posix_openpt(O_RDWR | O_NOCTTY);
		printf("C5PTY pty-open fd_ok=%d\n", mfd >= 0);
		if (mfd < 0) {
			printf("C5PTY pty-skipped\n");
			goto pty_done;
		}
		rc = grantpt(mfd);
		printf("C5PTY pty-grantpt rc=%d\n", rc);
		rc = unlockpt(mfd);
		printf("C5PTY pty-unlockpt rc=%d\n", rc);
		sn = ptsname(mfd);
		printf("C5PTY pty-ptsname prefix_dev=%d\n",
		    sn != NULL && strncmp(sn, "/dev/", 5) == 0);
		if (sn == NULL) {
			printf("C5PTY pty-skipped\n");
			close(mfd);
			goto pty_done;
		}
		sfd = open(sn, O_RDWR | O_NOCTTY);
		printf("C5PTY pty-slave-open fd_ok=%d\n", sfd >= 0);
		printf("C5PTY isatty master=%d slave=%d\n", isatty(mfd),
		    isatty(sfd));

		rc = tcgetattr(sfd, &t);
		printf("C5PTY termios-get rc=%d icanon=%d echo=%d\n", rc,
		    (t.c_lflag & ICANON) != 0, (t.c_lflag & ECHO) != 0);
		cfmakeraw(&t);
		rc = tcsetattr(sfd, TCSANOW, &t);
		tcgetattr(sfd, &t);
		printf("C5PTY termios-raw rc=%d icanon=%d echo=%d\n", rc,
		    (t.c_lflag & ICANON) != 0, (t.c_lflag & ECHO) != 0);

		write(mfd, "hello\n", 6);
		rc = readable(sfd, 1000);
		memset(buf, 0, sizeof(buf));
		n = read(sfd, buf, sizeof(buf));
		printf("C5PTY pty-m2s poll=%d n=%zd match=%d\n", rc, n,
		    strcmp(buf, "hello\n") == 0);
		write(sfd, "world", 5);
		rc = readable(mfd, 1000);
		memset(buf, 0, sizeof(buf));
		n = read(mfd, buf, sizeof(buf));
		printf("C5PTY pty-s2m poll=%d n=%zd match=%d\n", rc, n,
		    strcmp(buf, "world") == 0);

		memset(&ws, 0, sizeof(ws));
		ws.ws_row = 24;
		ws.ws_col = 80;
		rc = ioctl(sfd, TIOCSWINSZ, &ws);
		memset(&gw, 0, sizeof(gw));
		ioctl(sfd, TIOCGWINSZ, &gw);
		printf("C5PTY winsize rc=%d rows=%d cols=%d\n", rc, gw.ws_row,
		    gw.ws_col);
		printf("C5PTY ttyname matches_ptsname=%d\n",
		    ttyname(sfd) != NULL && sn != NULL &&
		    strcmp(ttyname(sfd), sn) == 0);
		memset(ttybuf, 0, sizeof(ttybuf));
		printf("C5PTY ctermid is_dev_tty=%d\n",
		    ctermid(ttybuf) != NULL &&
		    strcmp(ctermid(ttybuf), "/dev/tty") == 0);

		{
			int q[2];

			pipe(q);
			errno = 0;
			rc = tcgetattr(q[0], &t);
			printf("C5PTY termios-on-pipe rc=%d errno=%d enotty=%d\n",
			    rc, errno, errno == ENOTTY);
			close(q[0]);
			close(q[1]);
		}
		close(sfd);
		close(mfd);
	}
pty_done:
	printf("C5PTY-END\n");
	return 0;
}
