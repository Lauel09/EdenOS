/*
 * Z6-fifo.c - mkfifo + reader/writer round-trip probe.
 *
 * Clean-room probe: uses only public POSIX APIs.  Compiled for the macOS host
 * and the ravynOS guest; output is compared line by line.  Apple: HFS+ supports
 * named pipes (mkfifo(2), fifo(7)).
 */
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

int main(void)
{
	const char *path = "/tmp/z6-fifo-probe";
	struct stat st;
	char buf[64];
	ssize_t n;
	int rc, fd;
	pid_t pid;
	int status;

	unlink(path);
	errno = 0;
	rc = mkfifo(path, 0600);
	printf("MKFIFO rc=%d errno=%d %s\n", rc, errno,
	    rc ? strerror(errno) : "ok");
	if (rc != 0) {
		printf("FIFO-ISFIFO=0\n");
		printf("FIFO-ROUNDTRIP=FAIL\n");
		return 0;
	}
	if (stat(path, &st) == 0)
		printf("FIFO-ISFIFO=%d\n", S_ISFIFO(st.st_mode) ? 1 : 0);
	else
		printf("FIFO-STAT-errno=%d\n", errno);

	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		int wfd = open(path, O_WRONLY);
		if (wfd < 0) {
			printf("WRITER-OPEN errno=%d\n", errno);
			_exit(2);
		}
		write(wfd, "hello-fifo", 10);
		close(wfd);
		_exit(0);
	}
	fd = open(path, O_RDONLY);
	printf("READER-OPEN-OK=%d\n", fd >= 0 ? 1 : 0);
	memset(buf, 0, sizeof(buf));
	n = fd < 0 ? -1 : read(fd, buf, sizeof(buf));
	printf("READER-READ n=%zd data=%.*s\n", n, n > 0 ? (int)n : 0, buf);
	if (fd >= 0)
		close(fd);
	waitpid(pid, &status, 0);
	printf("FIFO-ROUNDTRIP=%s\n",
	    (n == 10 && memcmp(buf, "hello-fifo", 10) == 0) ? "PASS" : "FAIL");
	unlink(path);
	return 0;
}
