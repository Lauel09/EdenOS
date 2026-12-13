/* SPDX-License-Identifier: MPL-2.0 */
/*
 * H10 probe: EDEN_UNIMPL_LOG once-per-site and strict trap, fatal-signal
 * backtrace format.  Built twice: on the host with -DH10_HOST (the header is
 * compiled in and eden_crash.c linked), and for the guest against the
 * installed libSystem.
 */

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef H10_HOST
#include "eden_unimpl.h"
extern void _eden_crash_init(void);
#define H10_STUB_NAME "h10_missing_api"
static long
h10_missing_api(void)
{
	EDEN_UNIMPL_LOG("H10host", h10_missing_api);
	return 0;
}
#else
extern long _dns_configuration_ack(void);
#define H10_STUB_NAME "_dns_configuration_ack"
static long
h10_missing_api(void)
{
	return _dns_configuration_ack();
}
#endif

static int
run_capture(void (*fn)(void), char *buf, size_t bufsz, int *status)
{
	int fds[2];
	pid_t pid;
	size_t n = 0;
	ssize_t r;

	buf[0] = '\0';
	if (pipe(fds) != 0) {
		return -1;
	}
	pid = fork();
	if (pid == 0) {
		dup2(fds[1], STDERR_FILENO);
		close(fds[0]);
		close(fds[1]);
		fn();
		_exit(0);
	}
	close(fds[1]);
	while (n + 1 < bufsz &&
	    (r = read(fds[0], buf + n, bufsz - 1 - n)) > 0) {
		n += (size_t)r;
	}
	buf[n] = '\0';
	close(fds[0]);
	waitpid(pid, status, 0);
	return (int)n;
}

static int
count_tagged(const char *buf, const char *needle)
{
	int count = 0;
	const char *p = buf;

	while ((p = strstr(p, "[EDEN-UNIMPL]")) != NULL) {
		const char *eol = strchr(p, '\n');
		size_t len = eol != NULL ? (size_t)(eol - p) : strlen(p);
		char line[1024];

		if (len >= sizeof(line)) {
			len = sizeof(line) - 1;
		}
		memcpy(line, p, len);
		line[len] = '\0';
		if (strstr(line, needle) != NULL) {
			count++;
		}
		p = eol != NULL ? eol + 1 : p + len;
	}
	return count;
}

static void
child_once(void)
{
	(void)h10_missing_api();
	(void)h10_missing_api();
}

static void
child_strict(void)
{
	setenv("EDEN_STRICT_ABI", "1", 1);
	(void)h10_missing_api();
}

static void
child_segv(void)
{
	volatile int *p = (volatile int *)0;
	*p = 1;
}

static int
check_once(void)
{
	char buf[8192];
	int status = 0;
	int lines;

	run_capture(child_once, buf, sizeof(buf), &status);
	lines = count_tagged(buf, H10_STUB_NAME);
	printf("H10-UNIMPL-ONCE %s lines=%d\n",
	    lines == 1 && WIFEXITED(status) ? "PASS" : "FAIL", lines);
	return lines == 1 && WIFEXITED(status);
}

static int
check_strict(void)
{
	char buf[8192];
	int status = 0;
	int lines;
	int sig;

	run_capture(child_strict, buf, sizeof(buf), &status);
	sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
	lines = count_tagged(buf, H10_STUB_NAME);
	printf("H10-UNIMPL-STRICT %s sig=%d lines=%d\n",
	    lines == 1 && sig == SIGABRT ? "PASS" : "FAIL", sig, lines);
	return lines == 1 && sig == SIGABRT;
}

static int
check_crash(void)
{
	char buf[16384];
	int status = 0;
	int reports = 0;
	int frames = 0;
	int expected = 0;
	int ok = 1;
	char *line;
	char *save = NULL;

	run_capture(child_segv, buf, sizeof(buf), &status);
	if (!WIFSIGNALED(status) || WTERMSIG(status) != SIGSEGV) {
		ok = 0;
	}
	for (line = strtok_r(buf, "\n", &save); line != NULL;
	    line = strtok_r(NULL, "\n", &save)) {
		if (strncmp(line, "[EDEN-FATAL] signal=", 20) == 0) {
			reports++;
			if (strstr(line, "signal=SIGSEGV(11)") == NULL ||
			    strstr(line, "addr=0x") == NULL) {
				ok = 0;
			}
		} else if (strncmp(line, "[EDEN-FATAL] frame ", 19) == 0) {
			int index = atoi(line + 19);

			if (index != expected || strchr(line, '+') == NULL ||
			    strstr(line, "0x") == NULL) {
				ok = 0;
			}
			expected++;
			frames++;
		}
	}
	if (reports != 1 || frames < 3) {
		ok = 0;
	}
	printf("H10-CRASH %s frames=%d reports=%d\n",
	    ok ? "PASS" : "FAIL", frames, reports);
	return ok;
}

int
main(int argc, char **argv)
{
	const char *what = argc > 1 ? argv[1] : "all";
	int ok = 1;

	setvbuf(stdout, NULL, _IONBF, 0);
#ifdef H10_HOST
	_eden_crash_init();
#endif
	struct rlimit nocore = { 0, 0 };
	setrlimit(RLIMIT_CORE, &nocore);
	if (strcmp(what, "once") == 0) {
		ok = check_once();
	} else if (strcmp(what, "strict") == 0) {
		ok = check_strict();
	} else if (strcmp(what, "crash") == 0) {
		ok = check_crash();
	} else {
		ok = check_once() && check_strict() && check_crash();
		if (ok) {
			printf("H10-ALL PASS\n");
		}
	}
	return ok ? 0 : 1;
}
