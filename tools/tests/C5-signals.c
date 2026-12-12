/*
 * C5-signals.c - CANON Phase 1 host/guest differential probe for signals:
 * sigaction/masks/pending/SIGCHLD/sigwait/sigsuspend/altstack/fork mask.
 * Fixed output only (no pids, addresses, paths or timing). <2s.
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t usr1_hits;
static volatile sig_atomic_t usr2_masked_in_handler;

static void
on_usr1(int sig)
{
	sigset_t cur;

	(void)sig;
	usr1_hits++;
	sigprocmask(SIG_BLOCK, NULL, &cur);
	usr2_masked_in_handler = sigismember(&cur, SIGUSR2);
}

int
main(void)
{
	struct sigaction sa, old, cur;
	sigset_t set, pend, oldmask;
	int rc, err, st;
	pid_t p;

	alarm(10);
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("C5SIG-BEGIN\n");

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = on_usr1;
	sigemptyset(&sa.sa_mask);
	sigaddset(&sa.sa_mask, SIGUSR2);
	sa.sa_flags = 0;
	errno = 0;
	rc = sigaction(SIGUSR1, &sa, &old);
	err = errno;
	printf("C5SIG sigaction rc=%d errno=%d old_dfl=%d\n", rc, rc ? err : 0,
	    old.sa_handler == SIG_DFL);

	rc = sigaction(SIGUSR1, NULL, &cur);
	printf("C5SIG query rc=%d handler_ours=%d flags=%d\n", rc,
	    cur.sa_handler == on_usr1, cur.sa_flags);

	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	sigprocmask(SIG_BLOCK, &set, &oldmask);
	raise(SIGUSR1);
	printf("C5SIG blocked-raise hits=%d\n", (int)usr1_hits);
	sigpending(&pend);
	printf("C5SIG pending usr1=%d usr2=%d\n",
	    sigismember(&pend, SIGUSR1), sigismember(&pend, SIGUSR2));
	sigprocmask(SIG_SETMASK, &oldmask, NULL);
	printf("C5SIG unblock hits=%d usr2_masked_in_handler=%d\n",
	    (int)usr1_hits, (int)usr2_masked_in_handler);

	sigprocmask(SIG_BLOCK, &set, NULL);
	raise(SIGUSR1);
	{
		int sig = 0;

		errno = 0;
		rc = sigwait(&set, &sig);
		printf("C5SIG sigwait rc=%d errno=%d sig=%d hits=%d\n", rc,
		    rc ? errno : 0, sig, (int)usr1_hits);
	}
	sigprocmask(SIG_UNBLOCK, &set, NULL);

	{
		sigset_t empty;

		sigemptyset(&empty);
		sigprocmask(SIG_BLOCK, &set, NULL);
		p = fork();
		if (p == 0) {
			usleep(50000);
			kill(getppid(), SIGUSR1);
			_exit(0);
		}
		errno = 0;
		rc = sigsuspend(&empty);
		err = errno;
		printf("C5SIG sigsuspend rc=%d errno=%d eintr=%d hits=%d\n",
		    rc, err, err == EINTR, (int)usr1_hits);
		waitpid(p, NULL, 0);
		sigprocmask(SIG_SETMASK, &oldmask, NULL);
	}

	rc = sigaction(SIGCHLD, NULL, &cur);
	printf("C5SIG sigchld rc=%d dfl=%d flags=0x%x\n", rc,
	    cur.sa_handler == SIG_DFL, cur.sa_flags);

	p = fork();
	if (p == 0)
		_exit(7);
	st = 0;
	rc = waitpid(p, &st, 0);
	printf("C5SIG wait-exit rc_pos=%d ifexited=%d code=%d ifsig=%d\n", rc > 0,
	    WIFEXITED(st), WEXITSTATUS(st), WIFSIGNALED(st));

	p = fork();
	if (p == 0) {
		signal(SIGTERM, SIG_DFL);
		raise(SIGTERM);
		_exit(0);
	}
	st = 0;
	rc = waitpid(p, &st, 0);
	printf("C5SIG wait-signal rc_pos=%d ifsig=%d term=%d core=%d\n", rc > 0,
	    WIFSIGNALED(st), WTERMSIG(st), WCOREDUMP(st));

	errno = 0;
	rc = kill(getpid(), 0);
	printf("C5SIG kill0 rc=%d errno=%d\n", rc, rc ? errno : 0);
	errno = 0;
	rc = kill(getpid(), 9999);
	printf("C5SIG kill-bad-signal rc=%d errno=%d einval=%d\n", rc, errno,
	    errno == EINVAL);
	errno = 0;
	rc = kill(0, 0);
	printf("C5SIG kill-pgrp0 rc=%d errno=%d\n", rc, rc ? errno : 0);
	errno = 0;
	rc = sigaction(SIGKILL, &sa, NULL);
	printf("C5SIG catch-sigkill rc=%d errno=%d einval=%d\n", rc, errno,
	    errno == EINVAL);

	{
		static char altbuf[262144];
		stack_t ss, got, dis;

		memset(&ss, 0, sizeof(ss));
		ss.ss_sp = altbuf;
		ss.ss_size = sizeof(altbuf);
		ss.ss_flags = 0;
		rc = sigaltstack(&ss, NULL);
		int g = sigaltstack(NULL, &got);
		printf("C5SIG altstack set=%d get=%d size=%d flags=%d\n", rc, g,
		    (int)(got.ss_size == sizeof(altbuf)), got.ss_flags);
		memset(&dis, 0, sizeof(dis));
		dis.ss_flags = SS_DISABLE;
		sigaltstack(&dis, NULL);
	}

	{
		sigset_t s2, child;
		int code = -1;

		sigemptyset(&s2);
		sigaddset(&s2, SIGUSR2);
		sigprocmask(SIG_BLOCK, &s2, NULL);
		p = fork();
		if (p == 0) {
			sigprocmask(SIG_BLOCK, NULL, &child);
			_exit(sigismember(&child, SIGUSR2) ? 1 : 0);
		}
		st = 0;
		waitpid(p, &st, 0);
		if (WIFEXITED(st))
			code = WEXITSTATUS(st);
		printf("C5SIG fork-mask-inherit exited=%d code=%d\n",
		    WIFEXITED(st), code);
		sigprocmask(SIG_UNBLOCK, &s2, NULL);
	}

	printf("C5SIG-END\n");
	return 0;
}
