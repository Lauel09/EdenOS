/*
 * C5-kqueue.c - CANON Phase 1 host/guest differential probe for kqueue:
 * read/write/eof/vnode/proc/signal/timer/user filters, oneshot, clear,
 * delete, bad-input errno. Fixed output only. <2s.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/event.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

static int
wait_one(int kq, struct kevent *ev, int ms)
{
	struct timespec ts;

	ts.tv_sec = ms / 1000;
	ts.tv_nsec = (long)(ms % 1000) * 1000000L;
	memset(ev, 0, sizeof(*ev));
	return kevent(kq, NULL, 0, ev, 1, &ts);
}

int
main(void)
{
	struct kevent ev, ch;
	struct timespec zero = { 0, 0 };
	int kq, p[2], n, rc, fd;
	char buf[16];

	alarm(10);
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C5KQ-BEGIN\n");

	kq = kqueue();
	printf("C5KQ kqueue fd_ok=%d\n", kq >= 0);

	if (pipe(p) != 0)
		return 1;
	EV_SET(&ch, p[0], EVFILT_READ, EV_ADD | EV_CLEAR, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	n = kevent(kq, NULL, 0, &ev, 1, &zero);
	printf("C5KQ read-empty n=%d\n", n);
	write(p[1], "abcde", 5);
	n = wait_one(kq, &ev, 1000);
	printf("C5KQ read-data n=%d filter_read=%d data=%lu\n", n,
	    ev.filter == EVFILT_READ, (unsigned long)ev.data);
	read(p[0], buf, 5);
	n = kevent(kq, NULL, 0, &ev, 1, &zero);
	printf("C5KQ read-clear-drained n=%d\n", n);

	EV_SET(&ch, p[1], EVFILT_WRITE, EV_ADD | EV_ONESHOT, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	n = wait_one(kq, &ev, 1000);
	printf("C5KQ write-ready n=%d filter_write=%d data_gt0=%d\n", n,
	    ev.filter == EVFILT_WRITE, ev.data > 0);
	n = kevent(kq, NULL, 0, &ev, 1, &zero);
	printf("C5KQ write-oneshot-gone n=%d\n", n);

	EV_SET(&ch, p[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	write(p[1], "xyz", 3);
	close(p[1]);
	n = wait_one(kq, &ev, 1000);
	printf("C5KQ read-eof-pending n=%d data=%lu eof=%d\n", n,
	    (unsigned long)ev.data, (ev.flags & EV_EOF) != 0);
	read(p[0], buf, 3);
	n = wait_one(kq, &ev, 1000);
	printf("C5KQ read-eof-drained n=%d data=%lu eof=%d\n", n,
	    (unsigned long)ev.data, (ev.flags & EV_EOF) != 0);
	close(p[0]);

	if (pipe(p) != 0)
		return 1;
	EV_SET(&ch, p[0], EVFILT_READ, EV_ADD, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	EV_SET(&ch, p[0], EVFILT_READ, EV_DELETE, 0, 0, NULL);
	rc = kevent(kq, &ch, 1, NULL, 0, NULL);
	write(p[1], "q", 1);
	n = kevent(kq, NULL, 0, &ev, 1, &zero);
	printf("C5KQ delete rc=%d after-delete-n=%d\n", rc, n);
	close(p[0]);
	close(p[1]);

	signal(SIGUSR1, SIG_IGN);
	EV_SET(&ch, SIGUSR1, EVFILT_SIGNAL, EV_ADD, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	kill(getpid(), SIGUSR1);
	n = wait_one(kq, &ev, 1000);
	printf("C5KQ signal n=%d filter_signal=%d ident_match=%d\n", n,
	    ev.filter == EVFILT_SIGNAL, ev.ident == SIGUSR1);
	EV_SET(&ch, SIGUSR1, EVFILT_SIGNAL, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);

	{
		int cpipe[2];
		pid_t child;
		int st;

		pipe(cpipe);
		child = fork();
		if (child == 0) {
			char c;

			close(cpipe[1]);
			read(cpipe[0], &c, 1);
			_exit(3);
		}
		close(cpipe[0]);
		EV_SET(&ch, child, EVFILT_PROC, EV_ADD, NOTE_EXIT, 0, NULL);
		kevent(kq, &ch, 1, NULL, 0, NULL);
		write(cpipe[1], "x", 1);
		close(cpipe[1]);
		n = wait_one(kq, &ev, 2000);
		printf("C5KQ proc n=%d filter_proc=%d ident_match=%d note_exit=%d data=%lu\n",
		    n, ev.filter == EVFILT_PROC, ev.ident == (uintptr_t)child,
		    (ev.fflags & NOTE_EXIT) != 0, (unsigned long)ev.data);
		waitpid(child, &st, 0);
		printf("C5KQ proc wait code=%d\n", WEXITSTATUS(st));
	}

	EV_SET(&ch, 7, EVFILT_TIMER, EV_ADD | EV_ONESHOT, 0, 20, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	n = wait_one(kq, &ev, 1000);
	printf("C5KQ timer n=%d filter_timer=%d fired=%d\n", n,
	    ev.filter == EVFILT_TIMER, ev.data > 0);

	{
		char path[] = "/tmp/c5kq.XXXXXX";
		int wfd = mkstemp(path);

		fcntl(wfd, F_SETFD, FD_CLOEXEC);
		EV_SET(&ch, wfd, EVFILT_VNODE, EV_ADD, NOTE_WRITE, 0, NULL);
		kevent(kq, &ch, 1, NULL, 0, NULL);
		write(wfd, "data", 4);
		n = wait_one(kq, &ev, 1000);
		printf("C5KQ vnode-write n=%d filter_vnode=%d note_write=%d\n",
		    n, ev.filter == EVFILT_VNODE,
		    (ev.fflags & NOTE_WRITE) != 0);
		EV_SET(&ch, wfd, EVFILT_VNODE, EV_DELETE, 0, 0, NULL);
		kevent(kq, &ch, 1, NULL, 0, NULL);
		close(wfd);
		unlink(path);
	}

	EV_SET(&ch, 1, EVFILT_USER, EV_ADD, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	EV_SET(&ch, 1, EVFILT_USER, 0, NOTE_TRIGGER, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);
	n = wait_one(kq, &ev, 1000);
	printf("C5KQ user n=%d filter_user=%d triggered=%d\n", n,
	    ev.filter == EVFILT_USER, (ev.fflags & NOTE_TRIGGER) != 0);
	EV_SET(&ch, 1, EVFILT_USER, EV_DELETE, 0, 0, NULL);
	kevent(kq, &ch, 1, NULL, 0, NULL);

	errno = 0;
	rc = kevent(-1, NULL, 0, &ev, 1, &zero);
	printf("C5KQ bad-kq rc=%d errno=%d ebadf=%d\n", rc, errno,
	    errno == EBADF);
	EV_SET(&ch, 0, 9999, EV_ADD, 0, 0, NULL);
	errno = 0;
	rc = kevent(kq, &ch, 1, NULL, 0, NULL);
	printf("C5KQ bad-filter rc=%d errno=%d einval=%d\n", rc, errno,
	    errno == EINVAL);
	EV_SET(&ch, -1, EVFILT_READ, EV_ADD, 0, 0, NULL);
	errno = 0;
	rc = kevent(kq, &ch, 1, NULL, 0, NULL);
	printf("C5KQ bad-fd rc=%d errno=%d ebadf=%d\n", rc, errno,
	    errno == EBADF);

	{
		struct timespec ts = { 0, 30000000 };

		n = kevent(kq, NULL, 0, &ev, 1, &ts);
		printf("C5KQ timeout-noevent n=%d\n", n);
	}

	fd = kq;
	close(fd);
	printf("C5KQ-END\n");
	return 0;
}
