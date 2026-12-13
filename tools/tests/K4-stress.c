// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void
on_alarm(int sig)
{
	const char msg[] = "K4C-TIMEOUT\n";
	(void)sig;
	(void)!write(2, msg, sizeof(msg) - 1);
	_exit(99);
}

static int
run_fork_exit(int iters)
{
	int fails = 0;
	int i;

	for (i = 0; i < iters; i++) {
		int want = i % 50;
		int st;
		pid_t pid = fork();

		if (pid == 0)
			_exit(want);
		if (pid < 0 || waitpid(pid, &st, 0) < 0 ||
		    !WIFEXITED(st) || WEXITSTATUS(st) != want)
			fails++;
	}
	printf("K4C-forkexit: fails=%d/%d\n", fails, iters);
	fflush(stdout);
	return fails;
}

static int
run_kill0_poll(const char *dir, int iters)
{
	int fails = 0;
	int i;

	for (i = 0; i < iters; i++) {
		char path[256], expect[64];
		char buf[64];
		int fd, st, n, spins = 0;
		ssize_t got;
		pid_t pid;

		snprintf(path, sizeof(path), "%s/k0-%d.out", dir, i);
		snprintf(expect, sizeof(expect), "MARK%d\n", i);
		pid = fork();
		if (pid == 0) {
			int f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if (f < 0)
				_exit(90);
			if (write(f, expect, strlen(expect)) < 0)
				_exit(91);
			if (close(f) < 0)
				_exit(92);
			usleep(20000);
			_exit(7);
		}
		if (pid < 0) {
			fails++;
			continue;
		}
		{
			int reaped = 0;

			while (spins < 100000 && !reaped) {
				pid_t w = waitpid(pid, &st, WNOHANG);

				if (w == pid)
					reaped = 1;
				else if (w < 0 || kill(pid, 0) != 0)
					break;
				else {
					usleep(1000);
					spins++;
				}
			}
			if (!reaped && waitpid(pid, &st, 0) < 0)
				reaped = -1;
			if (reaped < 0 || !WIFEXITED(st) ||
			    WEXITSTATUS(st) != 7)
				fails++;
		}
		fd = open(path, O_RDONLY);
		if (fd < 0) {
			fails++;
			continue;
		}
		got = read(fd, buf, sizeof(buf) - 1);
		close(fd);
		n = (int)strlen(expect);
		if (got != n || memcmp(buf, expect, n) != 0)
			fails++;
		unlink(path);
	}
	printf("K4C-kill0poll: fails=%d/%d\n", fails, iters);
	fflush(stdout);
	return fails;
}

static int
run_pipe(int iters)
{
	int fails = 0;
	int i;

	for (i = 0; i < iters; i++) {
		int fds[2], st;
		char buf[8192];
		size_t off = 0;
		ssize_t r;
		pid_t pid;

		if (pipe(fds) < 0) {
			fails++;
			continue;
		}
		pid = fork();
		if (pid == 0) {
			size_t j;
			close(fds[0]);
			for (j = 0; j < sizeof(buf); j++)
				buf[j] = (char)(i * 31 + (int)j);
			if (write(fds[1], buf, sizeof(buf)) < 0)
				_exit(80);
			_exit(0);
		}
		if (pid < 0) {
			fails++;
			close(fds[0]);
			close(fds[1]);
			continue;
		}
		close(fds[1]);
		while ((r = read(fds[0], buf + off, sizeof(buf) - off)) > 0)
			off += (size_t)r;
		close(fds[0]);
		if (waitpid(pid, &st, 0) < 0 || !WIFEXITED(st) ||
		    WEXITSTATUS(st) != 0 || off != sizeof(buf))
			fails++;
		else {
			size_t j;
			for (j = 0; j < sizeof(buf); j++)
				if (buf[j] != (char)(i * 31 + (int)j)) {
					fails++;
					break;
				}
		}
	}
	printf("K4C-pipe: fails=%d/%d\n", fails, iters);
	fflush(stdout);
	return fails;
}

static int
run_file(const char *dir, int iters)
{
	int fails = 0;
	int i;

	for (i = 0; i < iters; i++) {
		char path[256];
		char buf[64];
		int fd, st;
		ssize_t got;
		pid_t pid;

		snprintf(path, sizeof(path), "%s/f-%d.out", dir, i);
		pid = fork();
		if (pid == 0) {
			int f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
			char line[64];
			int n = snprintf(line, sizeof(line), "FILE%d\n", i);
			if (f < 0 || write(f, line, n) < 0 || fsync(f) < 0 ||
			    close(f) < 0)
				_exit(70);
			_exit(3);
		}
		if (pid < 0) {
			fails++;
			continue;
		}
		if (waitpid(pid, &st, 0) < 0 || !WIFEXITED(st) ||
		    WEXITSTATUS(st) != 3)
			fails++;
		fd = open(path, O_RDONLY);
		if (fd < 0) {
			fails++;
			continue;
		}
		got = read(fd, buf, sizeof(buf) - 1);
		close(fd);
		unlink(path);
		{
			char expect[64];
			int n = snprintf(expect, sizeof(expect), "FILE%d\n", i);
			if (got != n || memcmp(buf, expect, n) != 0)
				fails++;
		}
	}
	printf("K4C-file: fails=%d/%d\n", fails, iters);
	fflush(stdout);
	return fails;
}

static int
run_exec(int iters)
{
	int fails = 0;
	int i;

	for (i = 0; i < iters; i++) {
		int fds[2], st;
		char buf[64];
		ssize_t off = 0, r;
		pid_t pid;

		if (pipe(fds) < 0) {
			fails++;
			continue;
		}
		pid = fork();
		if (pid == 0) {
			dup2(fds[1], 1);
			close(fds[0]);
			close(fds[1]);
			execl("/bin/sh", "sh", "-c", "echo out-$((40+2))",
			    (char *)0);
			_exit(127);
		}
		if (pid < 0) {
			fails++;
			continue;
		}
		close(fds[1]);
		while ((r = read(fds[0], buf + off, sizeof(buf) - 1 - off)) > 0)
			off += r;
		close(fds[0]);
		buf[off] = '\0';
		if (waitpid(pid, &st, 0) < 0 || !WIFEXITED(st) ||
		    WEXITSTATUS(st) != 0 || strcmp(buf, "out-42\n") != 0)
			fails++;
	}
	printf("K4C-exec: fails=%d/%d\n", fails, iters);
	fflush(stdout);
	return fails;
}

int
main(int argc, char **argv)
{
	int fails = 0;
	const char *dir = argc > 1 ? argv[1] : "/tmp/k4c";

	signal(SIGALRM, on_alarm);
	alarm(180);
	fails += run_fork_exit(100);
	fails += run_kill0_poll(dir, 50);
	fails += run_pipe(50);
	fails += run_file(dir, 50);
	fails += run_exec(20);
	printf("K4C-RESULT: %s\n", fails == 0 ? "PASS" : "FAIL");
	fflush(stdout);
	return fails == 0 ? 0 : 1;
}
