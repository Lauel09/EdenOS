/*
 * Z6-kqueue.c - kqueue filter semantics probe.
 *
 * Clean-room probe using only public <sys/event.h> APIs.  Compiled for the
 * macOS host and the ravynOS guest; output is compared line by line.  Apple:
 * kqueue(2)/kevent(2), EVFILT_READ/WRITE, EVFILT_TIMER, EVFILT_PROC, EVFILT_VNODE.
 */
#include <sys/types.h>
#include <sys/event.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <signal.h>

static int wait_filter(int kq, short want, struct kevent *out)
{
	struct timespec tm = { 2, 0 };
	int n = kevent(kq, NULL, 0, out, 1, &tm);
	if (n == 1 && out->filter == want)
		return 1;
	return 0;
}

int main(void)
{
	struct kevent ev, ch;
	int kq, p[2], rc, fd, got;
	pid_t pid;
	int status;
	const char *vpath = "/tmp/z6-kq-vnode";

	kq = kqueue();
	printf("KQUEUE-OPEN=%d\n", kq >= 0 ? 1 : 0);
	if (kq < 0)
		return 0;

	/* EVFILT_READ on a pipe */
	if (pipe(p) == 0) {
		EV_SET(&ev, p[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
		rc = kevent(kq, &ev, 1, NULL, 0, NULL);
		printf("PIPE-ADD rc=%d\n", rc);
		write(p[1], "x", 1);
		got = wait_filter(kq, EVFILT_READ, &ch);
		printf("PIPE-READ-FIRED=%d data=%d\n", got, got ? (int)ch.data : -1);
		close(p[0]); close(p[1]);
	} else printf("PIPE-ADD rc=-1\n");

	/* EVFILT_READ/WRITE on a socketpair */
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, p) == 0) {
		EV_SET(&ev, p[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
		rc = kevent(kq, &ev, 1, NULL, 0, NULL);
		EV_SET(&ev, p[0], EVFILT_WRITE, EV_ADD | EV_ONESHOT, 0, 0, NULL);
		rc |= kevent(kq, &ev, 1, NULL, 0, NULL);
		printf("SOCK-ADD rc=%d\n", rc);
		got = wait_filter(kq, EVFILT_WRITE, &ch);
		printf("SOCK-WRITE-FIRED=%d\n", got);
		write(p[1], "z", 1);
		got = wait_filter(kq, EVFILT_READ, &ch);
		printf("SOCK-READ-FIRED=%d data=%d\n", got, got ? (int)ch.data : -1);
		close(p[0]); close(p[1]);
	} else printf("SOCK-ADD rc=-1\n");

	/* EVFILT_TIMER (milliseconds) */
	EV_SET(&ev, 77, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, 30, NULL);
	rc = kevent(kq, &ev, 1, NULL, 0, NULL);
	printf("TIMER-ADD rc=%d\n", rc);
	got = wait_filter(kq, EVFILT_TIMER, &ch);
	printf("TIMER-FIRED=%d\n", got);

	/* EVFILT_VNODE NOTE_WRITE */
	unlink(vpath);
	fd = open(vpath, O_CREAT | O_RDWR, 0600);
	if (fd >= 0) {
		EV_SET(&ev, fd, EVFILT_VNODE, EV_ADD | EV_ONESHOT,
		    NOTE_WRITE, 0, NULL);
		rc = kevent(kq, &ev, 1, NULL, 0, NULL);
		printf("VNODE-ADD rc=%d\n", rc);
		write(fd, "y", 1);
		got = wait_filter(kq, EVFILT_VNODE, &ch);
		printf("VNODE-FIRED=%d write=%d\n", got,
		    got ? (ch.fflags & NOTE_WRITE) ? 1 : 0 : 0);
		close(fd); unlink(vpath);
	} else printf("VNODE-ADD rc=-1\n");

	/* EVFILT_PROC NOTE_EXIT */
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		/* stay alive until the parent has registered EVFILT_PROC */
		usleep(200000);
		_exit(0);
	}
	EV_SET(&ev, pid, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, NULL);
	errno = 0;
	rc = kevent(kq, &ev, 1, NULL, 0, NULL);
	printf("PROC-ADD rc=%d errno=%d\n", rc, rc < 0 ? errno : 0);
	/* EVFILT_PROC on self (always alive): attach must succeed on Apple */
	EV_SET(&ev, getpid(), EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, NULL);
	errno = 0;
	rc = kevent(kq, &ev, 1, NULL, 0, NULL);
	printf("PROC-SELF-ADD rc=%d errno=%d\n", rc, rc < 0 ? errno : 0);
	got = wait_filter(kq, EVFILT_PROC, &ch);
	printf("PROC-EXIT-FIRED=%d exit=%d\n", got,
	    got ? (ch.fflags & NOTE_EXIT) ? 1 : 0 : 0);
	waitpid(pid, &status, 0);

	close(kq);
	return 0;
}
