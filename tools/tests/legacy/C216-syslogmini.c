// SPDX-License-Identifier: MPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <syslog.h>
#include <unistd.h>

static void
vlog(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsyslog(LOG_ERR, fmt, ap);
	va_end(ap);
}

static int
redirect(const char *path)
{
	int saved = dup(2);
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);

	if (saved < 0 || fd < 0)
		return -1;
	dup2(fd, 2);
	close(fd);
	return saved;
}

static void
child(int step)
{
	int saved;

	switch (step) {
	case 0:
		openlog("C216", LOG_PERROR, LOG_USER);
		syslog(LOG_ERR, "hello0");
		closelog();
		break;
	case 1:
		saved = redirect("slmini1.txt");
		openlog("C216", LOG_PERROR, LOG_USER);
		syslog(LOG_ERR, "hello1");
		closelog();
		if (saved >= 0)
			dup2(saved, 2);
		break;
	case 2: {
		struct iovec iov[2];

		saved = redirect("slmini2.txt");
		iov[0].iov_base = "direct2";
		iov[0].iov_len = 7;
		iov[1].iov_base = "\n";
		iov[1].iov_len = 1;
		(void)writev(2, iov, 2);
		if (saved >= 0)
			dup2(saved, 2);
		break;
	}
	case 3:
		saved = redirect("slmini3.txt");
		openlog("C216", LOG_PERROR, LOG_USER);
		vlog("hello %d", 3);
		closelog();
		if (saved >= 0)
			dup2(saved, 2);
		break;
	case 4:
		saved = redirect("slmini4.txt");
		openlog("C216", LOG_PERROR, LOG_USER);
		errno = ENOENT;
		syslog(LOG_ERR, "err %m end");
		closelog();
		if (saved >= 0)
			dup2(saved, 2);
		break;
	case 5:
		(void)setlogmask(LOG_UPTO(LOG_DEBUG));
		openlog("C216", LOG_PID | LOG_NDELAY, LOG_USER);
		syslog(LOG_ERR, "hello5");
		closelog();
		break;
	case 6: {
		char b[256];
		FILE *f = fopen("slmini1.txt", "r");
		size_t n = 0;

		if (f) {
			n = fread(b, 1, sizeof(b) - 1, f);
			fclose(f);
		}
		b[n] = 0;
		printf("file1_has_hello1=%d len=%zu\n",
		    strstr(b, "hello1") != NULL, n);
		break;
	}
	case 7:
		printf("step7_stderr_nonnull=%d fileno=%d\n",
		    stderr != NULL, fileno(stderr));
		break;
	case 8:
		fprintf(stderr, "mini8-stderr\n");
		fflush(stderr);
		break;
	default:
		break;
	}
	fflush(stdout);
	_exit(0);
}

int
main(void)
{
	int step;

	printf("syslogmini-start\n");
	fflush(stdout);
	for (step = 0; step <= 8; step++) {
		pid_t pid = fork();
		int st = 0;

		if (pid == 0)
			child(step);
		waitpid(pid, &st, 0);
		if (WIFSIGNALED(st))
			printf("step%d=sig%d\n", step, WTERMSIG(st));
		else
			printf("step%d=ok%d\n", step, WEXITSTATUS(st));
		fflush(stdout);
	}
	printf("syslogmini-done\n");
	return 0;
}
