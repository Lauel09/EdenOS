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
#include <stdio.h>
#include <signal.h>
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

	return 0;
}
