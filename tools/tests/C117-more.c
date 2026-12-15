// SPDX-License-Identifier: MPL-2.0
/*
 * C117-more.c - host/guest differential probe for libxpc breadth 7
 * slice 3 (CANON Phase 1): xpc_main direct-run behavior and
 * xpc_activity_copy_criteria in CHECK_IN. Lines are
 * "C117MORE <case> key=value...". Cases run in forked children.
 * The XPC_SERVICE_NAME-set direct run diverges by design (Eden
 * uses the env var as its service-context marker; the host
 * ignores it) and is not pinned.
 */
#include <dispatch/dispatch.h>
#include <mach/mach.h>
#include <xpc/xpc.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern xpc_object_t xpc_activity_copy_criteria(xpc_activity_t);

static void
chk(const char *n, const char *f, ...)
{
	va_list ap;

	printf("C117MORE %s ", n);
	va_start(ap, f);
	vprintf(f, ap);
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static int
wait_ms(dispatch_semaphore_t s, int ms)
{
	return (dispatch_semaphore_wait(s,
	    dispatch_time(DISPATCH_TIME_NOW, (int64_t)ms * NSEC_PER_MSEC)) == 0);
}

static void
main_handler(xpc_connection_t m)
{
	(void)m;
}

/* xpc_main in a grandchild with stderr captured to a file. */
static void
c_main_direct(void)
{
	char path[128];
	const char *expect = "An XPC Service cannot be run directly.\n";
	int fd, status = 0, alive = 0, sig = 0, exact = 0, msg_eq = 0;
	pid_t pid;
	FILE *f;
	char buf[1024];
	size_t n = 0;

	snprintf(path, sizeof(path), "/tmp/c117more-main-%d.txt", (int)getpid());
	fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
	pid = fork();
	if (pid == 0) {
		dup2(fd, 2);
		xpc_main(main_handler);
		_exit(99);
	}
	close(fd);
	for (int i = 0; i < 30; i++) {
		pid_t r = waitpid(pid, &status, WNOHANG);

		if (r == pid)
			break;
		if (i == 29) {
			alive = 1;
			kill(pid, SIGKILL);
			waitpid(pid, &status, 0);
			break;
		}
		usleep(100 * 1000);
	}
	if (!alive && WIFSIGNALED(status))
		sig = WTERMSIG(status);
	f = fopen(path, "r");
	if (f) {
		n = fread(buf, 1, sizeof(buf), f);
		fclose(f);
	}
	unlink(path);
	/* Pin the message prefix + signal only: Eden's fatal-signal
	 * crash reporter (libsystem_c eden_crash.c) appends an
	 * [EDEN-FATAL] dump to stderr for every fatal signal, which
	 * the host does not - documented divergence, tail unpinned. */
	exact = (n == strlen(expect) && memcmp(buf, expect, n) == 0);
	msg_eq = (n >= strlen(expect) && memcmp(buf, expect, strlen(expect)) == 0);
	chk("main_direct", "alive=%d sig=%d msg_eq=%d", alive, sig, msg_eq);
	(void)exact;
}

static void
c_act_criteria(void)
{
	__block xpc_activity_t act = NULL;
	dispatch_semaphore_t sem = dispatch_semaphore_create(0);
	int got;
	xpc_object_t c;

	xpc_activity_register("com.ravynos.c117.crit3", XPC_ACTIVITY_CHECK_IN,
	    ^(xpc_activity_t a) {
		act = a;
		dispatch_semaphore_signal(sem);
	    });
	got = wait_ms(sem, 3000);
	c = act != NULL ? xpc_activity_copy_criteria(act) : NULL;
	chk("act_criteria", "got=%d nonnull=%d", got, c != NULL);
}

struct c117more_case {
	const char *name;
	void (*fn)(void);
};

static struct c117more_case cases[] = {
	{ "main_direct", c_main_direct },
	{ "act_criteria", c_act_criteria },
};

int
main(void)
{
	size_t i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	printf("C117MORE-BEGIN\n");
	fflush(stdout);
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		pid_t pid = fork();
		int st = 0;

		if (pid == 0) {
			alarm(25);
			cases[i].fn();
			fflush(stdout);
			_exit(0);
		}
		while (waitpid(pid, &st, 0) < 0) {
			if (errno != EINTR)
				break;
		}
		if (WIFSIGNALED(st))
			printf("C117MORE %s CRASH sig=%d\n", cases[i].name,
			    WTERMSIG(st));
		else if (!WIFEXITED(st) || WEXITSTATUS(st) != 0)
			printf("C117MORE %s EXIT st=%d\n", cases[i].name, st);
		fflush(stdout);
	}
	printf("C117MORE-DONE\n");
	return (0);
}
