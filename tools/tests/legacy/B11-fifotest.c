/*
 * FIFO open/EOF semantics probe for B11 (Homebrew gate, process substitution).
 * Each scenario runs in a supervised child with an alarm so a broken kernel
 * cannot hang the probe; one FIFOTEST line per observation, host vs guest
 * output compared line by line.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static char fifo_path[256];

static long long
now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static int
mkfifo_at(const char *name)
{
	snprintf(fifo_path, sizeof(fifo_path), "/tmp/B11-fifo-%s-%d", name, (int)getpid());
	unlink(fifo_path);
	if (mkfifo(fifo_path, 0600) != 0) {
		printf("FIFOTEST %s MKFIFO-ERR errno=%d\n", name, errno);
		return -1;
	}
	return 0;
}

static void
rm_fifo(void)
{
	unlink(fifo_path);
}

/* Writer opens first (blocking); a blocking reader arrives ~1s later. */
static void
scen_writer_first(void)
{
	pid_t pid;

	if (mkfifo_at("wfirst") != 0) {
		return;
	}
	pid = fork();
	if (pid == 0) {
		long long w0 = now_ms();
		int fd;

		fd = open(fifo_path, O_WRONLY);
		if (fd < 0) {
			printf("FIFOTEST wfirst W-OPEN-ERR errno=%d\n", errno);
			_exit(1);
		}
		printf("FIFOTEST wfirst W-OPEN-OK ms=%lld\n", now_ms() - w0);
		write(fd, "x", 1);
		close(fd);
		_exit(0);
	}
	usleep(1000 * 1000);
	{
		long long r0 = now_ms();
		int rfd = open(fifo_path, O_RDONLY);
		char c = 0;
		ssize_t n;

		printf("FIFOTEST wfirst R-OPEN-OK ms=%lld\n", now_ms() - r0);
		n = read(rfd, &c, 1);
		printf("FIFOTEST wfirst R-READ n=%ld c=%c\n", (long)n, n == 1 ? c : '?');
		n = read(rfd, &c, 1);
		printf("FIFOTEST wfirst R-EOF n=%ld\n", (long)n);
		close(rfd);
	}
	waitpid(pid, NULL, 0);
	rm_fifo();
}

/* Reader opens first (blocking); the writer arrives ~1s later. */
static void
scen_reader_first(void)
{
	pid_t pid;

	if (mkfifo_at("rfirst") != 0) {
		return;
	}
	pid = fork();
	if (pid == 0) {
		int fd;

		usleep(1000 * 1000);
		fd = open(fifo_path, O_WRONLY);
		if (fd < 0) {
			printf("FIFOTEST rfirst W-OPEN-ERR errno=%d\n", errno);
			_exit(1);
		}
		printf("FIFOTEST rfirst W-OPEN-OK\n");
		write(fd, "y", 1);
		close(fd);
		_exit(0);
	}
	{
		long long r0 = now_ms();
		int rfd = open(fifo_path, O_RDONLY);
		char c = 0;
		ssize_t n;

		printf("FIFOTEST rfirst R-OPEN-OK ms=%lld\n", now_ms() - r0);
		waitpid(pid, NULL, 0);
		n = read(rfd, &c, 1);
		printf("FIFOTEST rfirst R-READ n=%ld c=%c\n", (long)n, n == 1 ? c : '?');
		n = read(rfd, &c, 1);
		printf("FIFOTEST rfirst R-EOF n=%ld\n", (long)n);
		close(rfd);
	}
	rm_fifo();
}

/* Reader open first, then writer writes and closes: EOF must be delivered. */
static void
scen_eof_after_close(void)
{
	int rfd, wfd;
	ssize_t n;
	char c = 0;

	if (mkfifo_at("eofclose") != 0) {
		return;
	}
	rfd = open(fifo_path, O_RDONLY | O_NONBLOCK);
	printf("FIFOTEST eofclose R-OPEN %s errno=%d\n", rfd < 0 ? "ERR" : "OK",
	    rfd < 0 ? errno : 0);
	if (rfd < 0) {
		rm_fifo();
		return;
	}
	wfd = open(fifo_path, O_WRONLY);
	if (wfd < 0) {
		printf("FIFOTEST eofclose W-OPEN-ERR errno=%d\n", errno);
		close(rfd);
		rm_fifo();
		return;
	}
	write(wfd, "q", 1);
	close(wfd);
	n = read(rfd, &c, 1);
	printf("FIFOTEST eofclose R-READ n=%ld c=%c\n", (long)n, n == 1 ? c : '?');
	n = read(rfd, &c, 1);
	printf("FIFOTEST eofclose R-EOF n=%ld errno=%d\n", (long)n, n < 0 ? errno : 0);
	close(rfd);
	rm_fifo();
}

/* O_WRONLY|O_NONBLOCK with no reader must fail ENXIO. */
static void
scen_nonblock_write(void)
{
	int fd;

	if (mkfifo_at("nbwrite") != 0) {
		return;
	}
	fd = open(fifo_path, O_WRONLY | O_NONBLOCK);
	if (fd < 0) {
		printf("FIFOTEST nbwrite W-OPEN-ERR errno=%d\n", errno);
	} else {
		printf("FIFOTEST nbwrite W-OPEN-OK\n");
		close(fd);
	}
	rm_fifo();
}

/* Control: a plain pipe delivers data and EOF. */
static void
scen_pipe(void)
{
	int p[2];
	char c = 0;
	ssize_t n;

	if (pipe(p) != 0) {
		printf("FIFOTEST pipe PIPE-ERR errno=%d\n", errno);
		return;
	}
	write(p[1], "v", 1);
	close(p[1]);
	n = read(p[0], &c, 1);
	printf("FIFOTEST pipe R-READ n=%ld c=%c\n", (long)n, n == 1 ? c : '?');
	n = read(p[0], &c, 1);
	printf("FIFOTEST pipe R-EOF n=%ld\n", (long)n);
	close(p[0]);
}

/* AF_UNIX SOCK_STREAM pair: data + EOF (the FIFO's backing transport). */
static void
scen_unixpair(void)
{
	int sv[2];
	char c = 0;
	ssize_t n;

	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
		printf("FIFOTEST unixpair SOCKETPAIR-ERR errno=%d\n", errno);
		return;
	}
	write(sv[0], "u", 1);
	close(sv[0]);
	n = read(sv[1], &c, 1);
	printf("FIFOTEST unixpair R-READ n=%ld c=%c\n", (long)n, n == 1 ? c : '?');
	n = read(sv[1], &c, 1);
	printf("FIFOTEST unixpair R-EOF n=%ld\n", (long)n);
	close(sv[1]);
}

static int
supervise(const char *name, void (*fn)(void))
{
	pid_t pid;
	int st;

	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		alarm(8);
		fn();
		fflush(stdout);
		_exit(0);
	}
	waitpid(pid, &st, 0);
	if (WIFSIGNALED(st)) {
		printf("FIFOTEST %s SUPERVISOR sig=%d\n", name, WTERMSIG(st));
		return 1;
	}
	printf("FIFOTEST %s SUPERVISOR rc=%d\n", name, WEXITSTATUS(st));
	return 0;
}

int
main(int argc, char **argv)
{
	const char *which = argc > 1 ? argv[1] : "all";

	printf("FIFOTEST start %s\n", which);
	if (!strcmp(which, "all") || !strcmp(which, "wfirst")) {
		supervise("wfirst", scen_writer_first);
	}
	if (!strcmp(which, "all") || !strcmp(which, "rfirst")) {
		supervise("rfirst", scen_reader_first);
	}
	if (!strcmp(which, "all") || !strcmp(which, "eofclose")) {
		supervise("eofclose", scen_eof_after_close);
	}
	if (!strcmp(which, "all") || !strcmp(which, "nbwrite")) {
		supervise("nbwrite", scen_nonblock_write);
	}
	if (!strcmp(which, "all") || !strcmp(which, "pipe")) {
		supervise("pipe", scen_pipe);
	}
	if (!strcmp(which, "all") || !strcmp(which, "unixpair")) {
		supervise("unixpair", scen_unixpair);
	}
	printf("FIFOTEST DONE\n");
	return 0;
}
