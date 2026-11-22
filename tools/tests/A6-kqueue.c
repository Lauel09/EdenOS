/*
 * A6-kqueue.c - extended kqueue flag parity probe (backlog item 3).
 *
 * Covers EVFILT_TIMER NOTE_SECONDS / NOTE_USECONDS / NOTE_ABSOLUTE,
 * EVFILT_PROC NOTE_EXIT / NOTE_FORK, and EVFILT_VNODE NOTE_WRITE.
 * Clean-room: public <sys/event.h> API only.  Apple: kqueue(2), kevent(2),
 * xnu bsd/kern/kern_event.c.  Output contains only deterministic booleans
 * and return codes so host and guest can be compared line by line.
 */
#include <sys/types.h>
#include <sys/event.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <mach/mach_time.h>

static int wait_filter(int kq, short want, struct kevent *out, int secs)
{
	struct timespec tm = { secs, 0 };
	int n = kevent(kq, NULL, 0, out, 1, &tm);
	if (n == 1 && out->filter == want)
		return 1;
	return 0;
}

int main(void)
{
	struct kevent ev, ch;
	int kq, fd, rc, got, status;
	pid_t child;
	const char *vpath = "/tmp/a6-kq-vnode";

	kq = kqueue();
	printf("KQUEUE-OPEN=%d\n", kq >= 0 ? 1 : 0);
	if (kq < 0)
		return 0;

	/* EVFILT_TIMER / NOTE_SECONDS */
	memset(&ev, 0, sizeof(ev));
	EV_SET(&ev, 81, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_SECONDS, 1, NULL);
	rc = kevent(kq, &ev, 1, NULL, 0, NULL);
	got = wait_filter(kq, EVFILT_TIMER, &ch, 4);
	printf("TIMER-SEC rc=%d FIRED=%d\n", rc, got);

	/* EVFILT_TIMER / NOTE_USECONDS (50 ms) */
	EV_SET(&ev, 82, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_USECONDS, 50000, NULL);
	rc = kevent(kq, &ev, 1, NULL, 0, NULL);
	got = wait_filter(kq, EVFILT_TIMER, &ch, 4);
	printf("TIMER-USEC rc=%d FIRED=%d\n", rc, got);

	/* EVFILT_TIMER / NOTE_ABSOLUTE: a deadline already in the past. */
	/* 1 is always in the past in mach-absolute-time units on both hosts. */
	EV_SET(&ev, 83, EVFILT_TIMER, EV_ADD | EV_ONESHOT, NOTE_ABSOLUTE, 1, NULL);
	rc = kevent(kq, &ev, 1, NULL, 0, NULL);
	got = wait_filter(kq, EVFILT_TIMER, &ch, 4);
	printf("TIMER-ABS rc=%d FIRED=%d\n", rc, got);

	/* EVFILT_VNODE / NOTE_WRITE */
	unlink(vpath);
	fd = open(vpath, O_CREAT | O_RDWR, 0600);
	if (fd >= 0) {
		EV_SET(&ev, fd, EVFILT_VNODE, EV_ADD | EV_ONESHOT,
		    NOTE_WRITE, 0, NULL);
		rc = kevent(kq, &ev, 1, NULL, 0, NULL);
		write(fd, "y", 1);
		got = wait_filter(kq, EVFILT_VNODE, &ch, 3);
		printf("VNODE-WRITE rc=%d FIRED=%d FLAG=%d\n", rc, got,
		    got ? (ch.fflags & NOTE_WRITE) ? 1 : 0 : 0);
		close(fd);
		unlink(vpath);
	} else {
		printf("VNODE-WRITE rc=-1 FIRED=0 FLAG=0\n");
	}

	/* EVFILT_PROC / NOTE_EXIT (keep the child alive until attached). */
	fflush(stdout);
	child = fork();
	if (child == 0) {
		usleep(200000);
		_exit(0);
	}
	EV_SET(&ev, child, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, NULL);
	rc = kevent(kq, &ev, 1, NULL, 0, NULL);
	got = wait_filter(kq, EVFILT_PROC, &ch, 4);
	printf("PROC-EXIT rc=%d FIRED=%d FLAG=%d\n", rc, got,
	    got ? (ch.fflags & NOTE_EXIT) ? 1 : 0 : 0);
	waitpid(child, &status, 0);

	/* EVFILT_PROC / NOTE_FORK registered on self. */
	EV_SET(&ev, getpid(), EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_FORK, 0, NULL);
	rc = kevent(kq, &ev, 1, NULL, 0, NULL);
	child = fork();
	if (child == 0) {
		usleep(200000);
		_exit(0);
	}
	got = wait_filter(kq, EVFILT_PROC, &ch, 4);
	printf("PROC-FORK rc=%d FIRED=%d FLAG=%d CHILD=%d\n", rc, got,
	    got ? (ch.fflags & NOTE_FORK) ? 1 : 0 : 0,
	    got ? (ch.data == (intptr_t)child) ? 1 : 0 : 0);
	waitpid(child, &status, 0);

	close(kq);
	printf("KQUEUE-DONE=%d\n", (6 * 7));
	return 0;
}
