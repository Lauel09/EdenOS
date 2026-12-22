// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static const char *selfpath;
static const char *cxxbin;
static const char *dlbin;
static const char *otoolbin;

static double now_s(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int run_once(int kind, int timeout_s, const char *expect)
{
	int pfd[2];
	if (pipe(pfd) != 0)
		return -1;
	pid_t pid = fork();
	if (pid < 0)
		return -1;
	if (pid == 0) {
		close(pfd[0]);
		dup2(pfd[1], 1);
		dup2(pfd[1], 2);
		close(pfd[1]);
		switch (kind) {
		case 0:
			execl(selfpath, selfpath, "--child-token", (char *)0);
			break;
		case 1:
			execl(cxxbin, cxxbin, (char *)0);
			break;
		case 2:
			execl(dlbin, dlbin, (char *)0);
			break;
		default:
			execl(otoolbin, otoolbin, "-L", selfpath, (char *)0);
			break;
		}
		_exit(127);
	}
	close(pfd[1]);
	int fl = fcntl(pfd[0], F_GETFL, 0);
	if (fl >= 0)
		fcntl(pfd[0], F_SETFL, fl | O_NONBLOCK);
	char buf[8192];
	size_t used = 0;
	double deadline = now_s() + (double)timeout_s;
	int status = 0;
	for (;;) {
		pid_t w = waitpid(pid, &status, WNOHANG);
		if (w == pid)
			break;
		double left = deadline - now_s();
		if (left <= 0) {
			printf("C21-HANG pid=%d kind=%d\n", (int)pid, kind);
			fflush(stdout);
			kill(pid, SIGKILL);
			while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
				;
			close(pfd[0]);
			return -2;
		}
		struct timespec ts = { 0, 20000000 };
		nanosleep(&ts, 0);
	}
	for (;;) {
		ssize_t n = read(pfd[0], buf + used, sizeof(buf) - 1 - used);
		if (n <= 0)
			break;
		used += (size_t)n;
		if (used >= sizeof(buf) - 1)
			break;
	}
	close(pfd[0]);
	buf[used] = 0;
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		printf("C21-execfail kind=%d status=%d used=%zu buf=%.80s\n", kind, status, used, buf);
		fflush(stdout);
		return -3;
	}
	if (expect != 0) {
		if (strstr(buf, expect) == 0)
			return -4;
	} else if (used == 0) {
		printf("C21-execfail kind=%d empty status=%d\n", kind, status);
		fflush(stdout);
		return -4;
	}
	return 0;
}

int main(int argc, char **argv)
{
	if (argc >= 2 && strcmp(argv[1], "--child-token") == 0) {
		printf("C21TOKENOK\n");
		fflush(stdout);
		return 0;
	}
	if (argc < 6) {
		fprintf(stderr, "usage: %s COUNT TIMEOUT CXX DL OTOOL\n", argv[0]);
		return 2;
	}
	selfpath = argv[0];
	int count = atoi(argv[1]);
	int timeout_s = atoi(argv[2]);
	cxxbin = argv[3];
	dlbin = argv[4];
	otoolbin = argv[5];
	char rp[4096];
	if (realpath(argv[0], rp) != 0)
		snprintf(rp, sizeof(rp), "%s", argv[0]);
	static char selfbuf[4096];
	snprintf(selfbuf, sizeof(selfbuf), "%s", rp);
	selfpath = selfbuf;
	int ok = 0, hang = 0, fail = 0;
	for (int i = 0; i < count; i++) {
		int kind = i % 4;
		const char *expect = (kind == 0) ? "C21TOKENOK" :
		    (kind == 1) ? "C21CXXOK" : (kind == 2) ? "C21DLOK" : 0;
		int rc = run_once(kind, timeout_s, expect);
		if (rc == 0)
			ok++;
		else if (rc == -2)
			hang++;
		else
			fail++;
		if (hang > 0 && i - hang > 0) {
		}
	}
	printf("C21-exec ok=%d hang=%d fail=%d total=%d\n", ok, hang, fail, count);
	fflush(stdout);
	return (hang == 0 && fail == 0 && ok == count) ? 0 : 1;
}
