/*
 * Z6-signal.c - signals and process-groups probe.
 *
 * Clean-room probe using only public POSIX APIs.  Compiled for the macOS host
 * and the ravynOS guest; output is compared line by line.  Apple: signal(2),
 * waitpid(2), SIGCHLD/SIGTSTP/SIGCONT/SIGSTOP, job control (WUNTRACED).
 */
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>
#include <stdio.h>
#include <errno.h>

static volatile sig_atomic_t got_chld = 0;
static void on_chld(int sig) { (void)sig; got_chld = 1; }

int main(void)
{
	pid_t pid, r;
	int st;

	printf("SIG-SIGCHLD=%d SIG-SIGTSTP=%d SIG-SIGCONT=%d SIG-SIGSTOP=%d\n",
	    SIGCHLD, SIGTSTP, SIGCONT, SIGSTOP);

	/* SIGCHLD handler is delivered on child exit */
	signal(SIGCHLD, on_chld);
	fflush(stdout);
	pid = fork();
	if (pid == 0)
		_exit(0);
	waitpid(pid, &st, 0);
	usleep(100000);
	printf("SIGCHLD-DELIVERED=%d\n", got_chld ? 1 : 0);

	/* waitpid WNOHANG on a live child returns 0 */
	fflush(stdout);
	pid = fork();
	if (pid == 0) { usleep(400000); _exit(0); }
	usleep(50000);
	r = waitpid(pid, &st, WNOHANG);
	printf("WAITPID-WNOHANG-live=%d\n", r == 0 ? 1 : 0);
	waitpid(pid, &st, 0);

	/* WUNTRACED reports a stopped child; SIGCONT resumes it */
	fflush(stdout);
	pid = fork();
	if (pid == 0) { raise(SIGSTOP); _exit(0); }
	usleep(100000);
	r = waitpid(pid, &st, WUNTRACED);
	printf("WAITPID-WUNTRACED=%d stopped=%d\n",
	    r == pid ? 1 : 0, (r == pid && WIFSTOPPED(st)) ? 1 : 0);
	kill(pid, SIGCONT);
	waitpid(pid, &st, 0);
	printf("SIGCONT-RESUME=1\n");

	/* process groups: child creates its own pgrp, parent killpg()s it */
	{
		int sp[2];
		char c = 0;
		if (pipe(sp) == 0) {
			fflush(stdout);
			pid = fork();
			if (pid == 0) {
				close(sp[0]);
				if (setpgid(0, 0) == 0 && getpgrp() == getpid()) {
					write(sp[1], "R", 1);
					for (;;) pause();
				}
				write(sp[1], "F", 1);
				_exit(3);
			}
			close(sp[1]);
			read(sp[0], &c, 1);
			close(sp[0]);
			printf("SETPGID-CHILD=%d\n", c == 'R' ? 1 : 0);
			printf("GETPGID-CHILD=%d\n", getpgid(pid) == pid ? 1 : 0);
			killpg(pid, SIGTERM);
			waitpid(pid, &st, 0);
			printf("KILLPG-SIGNALED=%d\n", WIFSIGNALED(st) ? 1 : 0);
		} else printf("SETPGID-CHILD=0\n");
	}

	return 0;
}
