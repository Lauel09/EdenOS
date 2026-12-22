/*
 * C5-process.c - CANON Phase 1 host/guest differential probe for
 * fork/exec/wait: status macros, stop/continue, exec self and missing
 * binary, wait errno, pipe through fork, rusage. Fixed output. <2s.
 */
#include <errno.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

int
main(int argc, char **argv)
{
	char path[1024];
	uint32_t plen = sizeof(path);
	int st, rc;
	pid_t p, parent = getpid();

	alarm(10);
	setvbuf(stdout, NULL, _IONBF, 0);
	if (argc == 2 && strcmp(argv[1], "-exec-child") == 0) {
		printf("C5PROC exec-child argc=%d\n", argc);
		return 42;
	}
	printf("C5PROC-BEGIN\n");
	printf("C5PROC ids pid_pos=%d ppid_pos=%d pgrp_pos=%d sid_pos=%d\n",
	    getpid() > 0, getppid() > 0, getpgrp() > 0, getsid(0) > 0);

	p = fork();
	if (p == 0)
		_exit(getppid() == parent ? 1 : 0);
	st = 0;
	rc = waitpid(p, &st, 0);
	printf("C5PROC child-ppid rc_pos=%d ifexited=%d code=%d\n", rc > 0,
	    WIFEXITED(st), WEXITSTATUS(st));

	p = fork();
	if (p == 0)
		_exit(42);
	st = 0;
	rc = waitpid(p, &st, 0);
	printf("C5PROC wait-exit rc_pos=%d ifexited=%d code=%d ifsig=%d\n", rc > 0,
	    WIFEXITED(st), WEXITSTATUS(st), WIFSIGNALED(st));

	p = fork();
	if (p == 0) {
		raise(SIGKILL);
		_exit(0);
	}
	st = 0;
	rc = waitpid(p, &st, 0);
	printf("C5PROC wait-killed rc_pos=%d ifsig=%d term=%d core=%d\n", rc > 0,
	    WIFSIGNALED(st), WTERMSIG(st), WCOREDUMP(st));

	p = fork();
	if (p == 0) {
		raise(SIGSTOP);
		_exit(0);
	}
	st = 0;
	rc = waitpid(p, &st, WUNTRACED);
	printf("C5PROC wait-stopped rc_pos=%d ifstopped=%d stopsig=%d\n", rc > 0,
	    WIFSTOPPED(st), WSTOPSIG(st));
	kill(p, SIGCONT);
	st = 0;
	rc = waitpid(p, &st, 0);
	printf("C5PROC wait-continued rc_pos=%d ifexited=%d code=%d\n", rc > 0,
	    WIFEXITED(st), WEXITSTATUS(st));

	{
		struct rusage ru;

		memset(&ru, 0, sizeof(ru));
		p = fork();
		if (p == 0)
			_exit(5);
		st = 0;
		rc = wait4(p, &st, 0, &ru);
		printf("C5PROC wait4 rc_pos=%d code=%d maxrss_pos=%d\n", rc > 0,
		    WEXITSTATUS(st), ru.ru_maxrss > 0);
	}

	errno = 0;
	rc = waitpid(-1, &st, 0);
	printf("C5PROC wait-nochild rc=%d errno=%d echld=%d\n", rc, errno,
	    errno == ECHILD);
	errno = 0;
	rc = waitpid(-1, &st, 0x40000000);
	printf("C5PROC wait-badopts rc=%d errno=%d einval=%d\n", rc, errno,
	    errno == EINVAL);

	{
		int cp[2];
		char buf[8];
		ssize_t r1, r2;

		pipe(cp);
		p = fork();
		if (p == 0) {
			close(cp[0]);
			write(cp[1], "abc", 3);
			close(cp[1]);
			_exit(0);
		}
		close(cp[1]);
		memset(buf, 0, sizeof(buf));
		r1 = read(cp[0], buf, sizeof(buf));
		r2 = read(cp[0], buf, sizeof(buf));
		printf("C5PROC fork-pipe child_n=%zd match=%d eof=%zd\n", r1,
		    strcmp(buf, "abc") == 0, r2);
		close(cp[0]);
		waitpid(p, &st, 0);
	}

	if (_NSGetExecutablePath(path, &plen) == 0) {
		p = fork();
		if (p == 0) {
			char *av[3];

			av[0] = path;
			av[1] = (char *)"-exec-child";
			av[2] = NULL;
			execv(path, av);
			_exit(111);
		}
		st = 0;
		rc = waitpid(p, &st, 0);
		printf("C5PROC exec-self rc_pos=%d ifexited=%d code=%d\n", rc > 0,
		    WIFEXITED(st), WEXITSTATUS(st));

		p = fork();
		if (p == 0) {
			char *av[2];

			av[0] = (char *)"/nonexistent/c5-probe";
			av[1] = NULL;
			execv(av[0], av);
			_exit(errno);
		}
		st = 0;
		rc = waitpid(p, &st, 0);
		printf("C5PROC exec-missing rc_pos=%d code=%d enoent=%d\n", rc > 0,
		    WEXITSTATUS(st), WEXITSTATUS(st) == ENOENT);
	} else {
		printf("C5PROC exec path-unavailable\n");
	}

	printf("C5PROC-END\n");
	return 0;
}
