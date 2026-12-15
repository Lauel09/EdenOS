/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C99 differential probe: posix_spawn attributes, flag effects and file
 * actions, observed from the spawned child.  Same source runs on the macOS
 * host and in the ravynOS guest; output is deterministic (no pointers,
 * pids, paths or times).
 *   C99-probe                       run every scenario, print check lines
 *   C99-probe --check <golden>       compare against the host golden
 *   C99-probe child <mode>          child helper spawned by the scenarios
 */
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static char self_path[1024];

static int
handler_class(int sig)
{
	struct sigaction sa;

	if (sigaction(sig, NULL, &sa) != 0)
		return -1;
	if (sa.sa_handler == SIG_DFL)
		return 0;
	if (sa.sa_handler == SIG_IGN)
		return 1;
	return 2;
}

static int
child_main(const char *mode)
{
	sigset_t cur;
	char cwd[512];
	int fd, want_cwd;

	setvbuf(stdout, NULL, _IOLBF, 0);
	if (strcmp(mode, "exit7") == 0)
		return 7;
	if (sigprocmask(SIG_SETMASK, NULL, &cur) == 0)
		printf("child.sigmask usr1=%d usr2=%d\n",
		    sigismember(&cur, SIGUSR1), sigismember(&cur, SIGUSR2));
	else
		printf("child.sigmask errno=%d\n", errno);
	printf("child.sigdef usr2=%d\n", handler_class(SIGUSR2));
	want_cwd = strcmp(mode, "chdir") == 0 || strcmp(mode, "fchdir") == 0;
	if (want_cwd) {
		if (getcwd(cwd, sizeof(cwd)) != NULL)
			printf("child.cwd_root %d\n", strcmp(cwd, "/") == 0);
		else
			printf("child.cwd errno=%d\n", errno);
	}
	if (strcmp(mode, "pgroup") == 0)
		printf("child.pgrp leader=%d\n", getpgrp() == getpid());
	printf("child.fd1 open=%d\n", fcntl(1, F_GETFD) != -1);
	for (fd = 5; fd <= 9; fd++)
		printf("child.fd%d open=%d\n", fd, fcntl(fd, F_GETFD) != -1);
	printf("child.marker mode=%s\n", mode);
	return 0;
}

static void
child_argv(char *argv[4], const char *mode)
{
	argv[0] = self_path;
	argv[1] = "child";
	argv[2] = (char *)mode;
	argv[3] = NULL;
}

static int
spawn_wait(const char *label, posix_spawn_file_actions_t *fa,
    posix_spawnattr_t *attr, const char *mode)
{
	char *argv[4];
	pid_t pid = 0;
	int rc, status = 0;

	child_argv(argv, mode);
	printf("-- %s\n", label);
	rc = posix_spawn(&pid, self_path, fa, attr, argv, environ);
	if (rc != 0) {
		printf("%s.rc %d\n", label, rc);
		return rc;
	}
	if (waitpid(pid, &status, 0) != pid) {
		printf("%s.rc 0\n", label);
		printf("%s.wait errno=%d\n", label, errno);
		return -1;
	}
	printf("%s.rc 0\n", label);
	printf("%s.status exited=%d code=%d signaled=%d\n", label,
	    WIFEXITED(status), WIFEXITED(status) ? WEXITSTATUS(status) : -1,
	    WIFSIGNALED(status));
	return 0;
}

static void
run_all(void)
{
	posix_spawnattr_t attr;
	posix_spawn_file_actions_t fa;
	sigset_t set, got;
	short flags = 0;
	pid_t pg = -1;
	int rc, fd, dirfd;
	char *sp;
	char dir[1024], base[256];

	/* deterministic fd 5..9 view in every spawned child */
	for (fd = 5; fd <= 9; fd++)
		close(fd);

	/* --- attribute getters/setters roundtrip --- */
	printf("-- attr-roundtrip\n");
	rc = posix_spawnattr_init(&attr);
	printf("attr.init rc=%d\n", rc);
	rc = posix_spawnattr_getflags(&attr, &flags);
	printf("attr.getflags_default rc=%d flags=%d\n", rc, (int)flags);
	rc = posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK |
	    POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
	printf("attr.setflags rc=%d\n", rc);
	rc = posix_spawnattr_getflags(&attr, &flags);
	printf("attr.getflags rc=%d flags=%d\n", rc, (int)flags);
	rc = posix_spawnattr_setpgroup(&attr, 12);
	printf("attr.setpgroup rc=%d\n", rc);
	rc = posix_spawnattr_getpgroup(&attr, &pg);
	printf("attr.getpgroup rc=%d pg=%d\n", rc, (int)pg);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	rc = posix_spawnattr_setsigmask(&attr, &set);
	printf("attr.setsigmask rc=%d\n", rc);
	sigemptyset(&got);
	rc = posix_spawnattr_getsigmask(&attr, &got);
	printf("attr.getsigmask rc=%d usr1=%d\n", rc, sigismember(&got, SIGUSR1));
	sigemptyset(&set);
	sigaddset(&set, SIGUSR2);
	rc = posix_spawnattr_setsigdefault(&attr, &set);
	printf("attr.setsigdefault rc=%d\n", rc);
	sigemptyset(&got);
	rc = posix_spawnattr_getsigdefault(&attr, &got);
	printf("attr.getsigdefault rc=%d usr2=%d\n", rc, sigismember(&got, SIGUSR2));
	posix_spawnattr_destroy(&attr);

	/* --- plain spawn, no attributes --- */
	spawn_wait("plain", NULL, NULL, "plain");

	/* --- POSIX_SPAWN_SETSIGMASK --- */
	posix_spawnattr_init(&attr);
	sigemptyset(&set);
	sigaddset(&set, SIGUSR1);
	posix_spawnattr_setsigmask(&attr, &set);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK);
	spawn_wait("sigmask", NULL, &attr, "sigmask");
	posix_spawnattr_destroy(&attr);

	/* --- POSIX_SPAWN_SETSIGDEF --- */
	{
		struct sigaction ign, old;

		memset(&ign, 0, sizeof(ign));
		ign.sa_handler = SIG_IGN;
		sigemptyset(&ign.sa_mask);
		sigaction(SIGUSR2, &ign, &old);
		/* control: without SETSIGDEF the ignore is inherited */
		spawn_wait("sigdef_inherit", NULL, NULL, "sigdef_inherit");
		posix_spawnattr_init(&attr);
		sigemptyset(&set);
		sigaddset(&set, SIGUSR2);
		posix_spawnattr_setsigdefault(&attr, &set);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF);
		spawn_wait("sigdef", NULL, &attr, "sigdef");
		posix_spawnattr_destroy(&attr);
		sigaction(SIGUSR2, &old, NULL);
	}

	/* --- POSIX_SPAWN_SETPGROUP with pgroup 0 (new group leader) --- */
	posix_spawnattr_init(&attr);
	posix_spawnattr_setpgroup(&attr, 0);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
	spawn_wait("pgroup", NULL, &attr, "pgroup");
	posix_spawnattr_destroy(&attr);

	/* --- combined SETSIGMASK|SETSIGDEF|SETPGROUP --- */
	{
		struct sigaction ign, old;

		memset(&ign, 0, sizeof(ign));
		ign.sa_handler = SIG_IGN;
		sigemptyset(&ign.sa_mask);
		sigaction(SIGUSR2, &ign, &old);
		posix_spawnattr_init(&attr);
		sigemptyset(&set);
		sigaddset(&set, SIGUSR1);
		posix_spawnattr_setsigmask(&attr, &set);
		sigemptyset(&set);
		sigaddset(&set, SIGUSR2);
		posix_spawnattr_setsigdefault(&attr, &set);
		posix_spawnattr_setpgroup(&attr, 0);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGMASK |
		    POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP);
		spawn_wait("combined", NULL, &attr, "pgroup");
		posix_spawnattr_destroy(&attr);
		sigaction(SIGUSR2, &old, NULL);
	}

	/* --- POSIX_SPAWN_START_SUSPENDED stops the child before exec --- */
	{
		pid_t pid = 0;
		int status = 0, stopped = 0, timed_out = 0;
		char *argv_s[4];

		child_argv(argv_s, "suspended");
		posix_spawnattr_init(&attr);
		posix_spawnattr_setflags(&attr, POSIX_SPAWN_START_SUSPENDED);
		printf("-- start_suspended\n");
		rc = posix_spawn(&pid, self_path, NULL, &attr, argv_s, environ);
		printf("suspended.rc %d\n", rc);
		posix_spawnattr_destroy(&attr);
		if (rc == 0) {
			alarm(5);
			if (waitpid(pid, &status, WUNTRACED) == pid && WIFSTOPPED(status))
				stopped = 1;
			else if (errno == EINTR)
				timed_out = 1;
			alarm(0);
			printf("suspended.stopped %d timed_out=%d\n", stopped, timed_out);
			if (stopped) {
				kill(pid, SIGCONT);
				if (waitpid(pid, &status, 0) == pid)
					printf("suspended.resumed exited=%d code=%d\n",
					    WIFEXITED(status),
					    WIFEXITED(status) ? WEXITSTATUS(status) : -1);
			} else {
				kill(pid, SIGKILL);
				waitpid(pid, &status, 0);
			}
		}
	}

	/* --- POSIX_SPAWN_SETEXEC replaces the calling process --- */
	{
		pid_t pid;
		int status = 0;

		printf("-- setexec\n");
		fflush(NULL);
		pid = fork();
		if (pid == 0) {
			char *argv_e[4];

			child_argv(argv_e, "exit7");
			posix_spawnattr_init(&attr);
			posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETEXEC);
			rc = posix_spawn(&pg, self_path, NULL, &attr, argv_e, environ);
			posix_spawnattr_destroy(&attr);
			printf("setexec.child_returned rc=%d\n", rc);
			_exit(99);
		}
		if (pid > 0 && waitpid(pid, &status, 0) == pid)
			printf("setexec.parent exited=%d code=%d\n", WIFEXITED(status),
			    WIFEXITED(status) ? WEXITSTATUS(status) : -1);
	}

	/* --- fd inheritance: default keeps non-CLOEXEC fds --- */
	fd = open("/dev/null", O_RDONLY);
	printf("fd.open ok=%d\n", fd >= 0);
	if (fd >= 0) {
		dup2(fd, 9);
		close(fd);
	}
	spawn_wait("inherit", NULL, NULL, "inherit");
	close(9);

	/* --- POSIX_SPAWN_CLOEXEC_DEFAULT closes non-CLOEXEC fds --- */
	fd = open("/dev/null", O_RDONLY);
	if (fd >= 0) {
		dup2(fd, 9);
		close(fd);
	}
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
	posix_spawn_file_actions_init(&fa);
	rc = posix_spawn_file_actions_addinherit_np(&fa, 1);
	printf("cloexec.inherit_stdout rc=%d\n", rc);
	spawn_wait("cloexec", &fa, &attr, "cloexec");
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);
	close(9);

	/* --- CLOEXEC_DEFAULT + addinherit_np keeps the named fd --- */
	fd = open("/dev/null", O_RDONLY);
	if (fd >= 0) {
		dup2(fd, 9);
		close(fd);
	}
	posix_spawnattr_init(&attr);
	posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
	posix_spawn_file_actions_init(&fa);
	rc = posix_spawn_file_actions_addinherit_np(&fa, 1);
	printf("cloexec_inherit.stdout rc=%d\n", rc);
	rc = posix_spawn_file_actions_addinherit_np(&fa, 9);
	printf("inherit_np.rc %d\n", rc);
	spawn_wait("cloexec_inherit", &fa, &attr, "cloexec_inherit");
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&attr);
	close(9);

	/* --- file actions: addopen, adddup2, addclose --- */
	posix_spawn_file_actions_init(&fa);
	rc = posix_spawn_file_actions_addopen(&fa, 5, "/dev/null", O_RDONLY, 0);
	printf("fa.addopen rc=%d\n", rc);
	rc = posix_spawn_file_actions_adddup2(&fa, 5, 7);
	printf("fa.adddup2 rc=%d\n", rc);
	rc = posix_spawn_file_actions_addclose(&fa, 5);
	printf("fa.addclose rc=%d\n", rc);
	spawn_wait("factions", &fa, NULL, "factions");
	posix_spawn_file_actions_destroy(&fa);

	/* --- file actions: addchdir_np / addfchdir_np --- */
	posix_spawn_file_actions_init(&fa);
	rc = posix_spawn_file_actions_addchdir_np(&fa, "/");
	printf("fa.addchdir rc=%d\n", rc);
	spawn_wait("chdir", &fa, NULL, "chdir");
	posix_spawn_file_actions_destroy(&fa);

	dirfd = open("/", O_RDONLY | O_DIRECTORY);
	printf("dirfd.open ok=%d\n", dirfd >= 0);
	posix_spawn_file_actions_init(&fa);
	rc = posix_spawn_file_actions_addfchdir_np(&fa, dirfd);
	printf("fa.addfchdir rc=%d\n", rc);
	spawn_wait("fchdir", &fa, NULL, "fchdir");
	posix_spawn_file_actions_destroy(&fa);
	if (dirfd >= 0)
		close(dirfd);

	/* --- preadv/pwritev iovec count boundary (IOV_MAX=1024) --- */
	{
		struct iovec iov[1025];
		char buf[4] = { 0 };
		int nfd = open("/dev/null", O_RDWR);
		int i;
		ssize_t r;

		for (i = 0; i < 1025; i++) {
			iov[i].iov_base = buf;
			iov[i].iov_len = 0;
		}
		printf("-- iovec\n");
		printf("iovec.nfd ok=%d\n", nfd >= 0);
		errno = 0;
		r = preadv(nfd, iov, 1024, 0);
		printf("preadv.max r=%zd errno=%d\n", r, errno);
		errno = 0;
		r = preadv(nfd, iov, 1025, 0);
		printf("preadv.max1 r=%zd errno=%d\n", r, errno);
		errno = 0;
		r = pwritev(nfd, iov, 1025, 0);
		printf("pwritev.max1 r=%zd errno=%d\n", r, errno);
		errno = 0;
		r = preadv(nfd, iov, 0, 0);
		printf("preadv.zero r=%zd errno=%d\n", r, errno);
		if (nfd >= 0)
			close(nfd);
	}

	/* --- error cases --- */
	printf("-- errors\n");
	{
		char *argv_bad[2] = { (char *)"/nonexistent-xyz", NULL };

		rc = posix_spawn(&pg, "/nonexistent-xyz", NULL, NULL, argv_bad, environ);
		printf("err.missing rc=%d\n", rc);
	}
	posix_spawn_file_actions_init(&fa);
	rc = posix_spawn_file_actions_addchdir_np(&fa, "/nonexistent-dir-xyz");
	printf("fa.addchdir_bad rc=%d\n", rc);
	spawn_wait("err.chdir_missing", &fa, NULL, "err");
	posix_spawn_file_actions_destroy(&fa);
	posix_spawn_file_actions_init(&fa);
	rc = posix_spawn_file_actions_addopen(&fa, -1, "/dev/null", O_RDONLY, 0);
	printf("fa.addopen_badfd rc=%d\n", rc);
	rc = posix_spawn_file_actions_adddup2(&fa, -1, 7);
	printf("fa.adddup2_badfd rc=%d\n", rc);
	posix_spawn_file_actions_destroy(&fa);

	/* --- posix_spawnp PATH search --- */
	strlcpy(dir, self_path, sizeof(dir));
	sp = strrchr(dir, '/');
	if (sp != NULL) {
		strlcpy(base, sp + 1, sizeof(base));
		*sp = '\0';
		setenv("PATH", dir, 1);
		posix_spawn_file_actions_init(&fa);
		posix_spawnattr_init(&attr);
		{
			char *argv_p[4] = { base, "child", "spawnp", NULL };
			pid_t pid = 0;
			int status = 0;

			printf("-- spawnp\n");
			rc = posix_spawnp(&pid, base, &fa, &attr, argv_p, environ);
			printf("spawnp.rc %d\n", rc);
			if (rc == 0 && waitpid(pid, &status, 0) == pid)
				printf("spawnp.status exited=%d code=%d\n",
				    WIFEXITED(status),
				    WIFEXITED(status) ? WEXITSTATUS(status) : -1);
		}
		posix_spawnattr_destroy(&attr);
		posix_spawn_file_actions_destroy(&fa);
	}

	/* --- exit status propagation --- */
	spawn_wait("exit7", NULL, NULL, "exit7");
}

static int
check_against(const char *golden)
{
	FILE *g, *a;
	char gline[1024], aline[1024];
	int n = 0, diffs = 0;

	g = fopen(golden, "r");
	if (g == NULL) {
		printf("C99-CHECK ERROR cannot open golden %s\n", golden);
		return 2;
	}
	a = fopen("/tmp/c99-actual.txt", "r");
	if (a == NULL) {
		printf("C99-CHECK ERROR cannot open actual\n");
		fclose(g);
		return 2;
	}
	for (;;) {
		char *gr = fgets(gline, sizeof(gline), g);
		char *ar = fgets(aline, sizeof(aline), a);

		if (gr == NULL && ar == NULL)
			break;
		n++;
		if (gr == NULL || ar == NULL || strcmp(gline, aline) != 0) {
			diffs++;
			if (diffs <= 12) {
				printf("C99-DIFF line %d\n  host:  %s  guest: %s", n,
				    gr != NULL ? gline : "<eof>\n",
				    ar != NULL ? aline : "<eof>\n");
			}
		}
	}
	fclose(g);
	fclose(a);
	if (diffs == 0) {
		printf("C99-CHECK PASS n=%d diffs=0\n", n);
		return 0;
	}
	printf("C99-CHECK FAIL n=%d diffs=%d\n", n, diffs);
	return 1;
}

int
main(int argc, char **argv)
{
	char resolved[1024];
	int check = 0;
	const char *golden = NULL;

	if (argc >= 3 && strcmp(argv[1], "child") == 0)
		return child_main(argv[2]);
	for (int fd = 3; fd < 64; fd++)
		close(fd);
	if (argc >= 3 && strcmp(argv[1], "--check") == 0) {
		check = 1;
		golden = argv[2];
	}
	if (realpath(argv[0], resolved) == NULL) {
		fprintf(stderr, "C99-probe: cannot resolve %s\n", argv[0]);
		return 2;
	}
	strlcpy(self_path, resolved, sizeof(self_path));
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (check) {
		int saved = fcntl(1, F_DUPFD, 20);
		int tfd;

		if (saved < 0)
			return 2;
		tfd = open("/tmp/c99-actual.txt", O_CREAT | O_TRUNC | O_WRONLY, 0644);
		if (tfd < 0)
			return 2;
		dup2(tfd, 1);
		close(tfd);
		run_all();
		fflush(stdout);
		dup2(saved, 1);
		close(saved);
		return check_against(golden);
	}
	run_all();
	return 0;
}
