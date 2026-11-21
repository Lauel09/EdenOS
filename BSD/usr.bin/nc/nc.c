/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * nc -- TCP client/server for loopback diagnostics.  Clean-room implementation
 * of Apple nc(1)'s commonly used surface.  Apple's open-source netcat depends
 * on private Network.framework headers, so this uses only public sockets.
 * host probe macOS 26.0: `nc -l <port>` serves one connection; `nc host port`
 * connects and copies stdin/stdout; `-z` connects with no data transfer;
 * `-v` writes connection progress to stderr.
 */
#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

static int verbose = 0, zeromode = 0;

static void
usage(void)
{
	fprintf(stderr, "usage: nc [-lvz] [-p source_port] [host] port\n");
	exit(2);
}

static int
listen_mode(unsigned short port)
{
	int ls, as;
	struct sockaddr_in sin;

	ls = socket(AF_INET, SOCK_STREAM, 0);
	if (ls < 0)
		err(1, "socket");
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_ANY);
	sin.sin_port = htons(port);
	if (setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int)) < 0)
		warn("SO_REUSEADDR");
	if (bind(ls, (struct sockaddr *)&sin, sizeof(sin)) < 0)
		err(1, "bind");
	if (listen(ls, 1) < 0)
		err(1, "listen");
	if (verbose)
		fprintf(stderr, "listening on [any] %u ...\n", (unsigned)port);
	as = accept(ls, NULL, NULL);
	if (as < 0)
		err(1, "accept");
	close(ls);
	return as;
}

static int
connect_mode(const char *host, unsigned short port, unsigned short sport)
{
	int s;
	struct sockaddr_in sin;

	s = socket(AF_INET, SOCK_STREAM, 0);
	if (s < 0)
		err(1, "socket");
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_port = htons(port);
	if (sport) {
		struct sockaddr_in local;
		memset(&local, 0, sizeof(local));
		local.sin_family = AF_INET;
		local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		local.sin_port = htons(sport);
		if (bind(s, (struct sockaddr *)&local, sizeof(local)) < 0)
			err(1, "bind source");
	}
	if (inet_pton(AF_INET, host ? host : "127.0.0.1", &sin.sin_addr) != 1)
		errx(1, "nc: bad host %s", host ? host : "127.0.0.1");
	if (connect(s, (struct sockaddr *)&sin, sizeof(sin)) < 0)
		err(1, "connect");
	if (verbose)
		fprintf(stderr, "Connection to %s %u port [tcp/*] succeeded!\n",
		    host ? host : "127.0.0.1", (unsigned)port);
	return s;
}

static void
pump(int fd)
{
	char buf[4096];
	fd_set r;
	/* A listen-mode server inherits the guest's serial console as stdin;
	 * select() reports it readable but read() would block forever waiting
	 * for a keystroke, so only copy stdin when it is a pipe/regular file. */
	int stdin_open = !isatty(STDIN_FILENO);

	while (1) {
		int n, max;
		FD_ZERO(&r);
		FD_SET(fd, &r);
		max = fd;
		if (stdin_open) {
			FD_SET(STDIN_FILENO, &r);
			if (STDIN_FILENO > max) max = STDIN_FILENO;
		}
		if (select(max + 1, &r, NULL, NULL, NULL) < 0) {
			if (errno == EINTR) continue;
			err(1, "select");
		}
		if (FD_ISSET(fd, &r)) {
			n = read(fd, buf, sizeof(buf));
			if (n <= 0) break;
			if (fwrite(buf, 1, (size_t)n, stdout) != (size_t)n)
				err(1, "write stdout");
			fflush(stdout);
		}
		if (stdin_open && FD_ISSET(STDIN_FILENO, &r)) {
			n = read(STDIN_FILENO, buf, sizeof(buf));
			if (n <= 0) {
				stdin_open = 0;
				shutdown(fd, SHUT_WR);
			} else if (write(fd, buf, (size_t)n) != n) {
				break;
			}
		}
	}
}

int
main(int argc, char **argv)
{
	int i, lmode = 0;
	unsigned short port = 0, sport = 0;
	const char *host = NULL;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];
		if (a[0] == '-' && a[1]) {
			const char *p;
			if (strcmp(a, "-p") == 0) {
				if (++i >= argc) usage();
				sport = (unsigned short)atoi(argv[i]);
				continue;
			}
			for (p = a + 1; *p; p++) {
				switch (*p) {
				case 'l': lmode = 1; break;
				case 'v': verbose = 1; break;
				case 'z': zeromode = 1; break;
				default: usage();
				}
			}
			continue;
		}
		if (host == NULL)
			host = a;
		else if (port == 0)
			port = (unsigned short)atoi(a);
		else
			usage();
	}
	if (lmode && port == 0 && host != NULL) {
		port = (unsigned short)atoi(host);
		host = NULL;
	}
	if (port == 0)
		usage();

	int fd = lmode ? listen_mode(port) : connect_mode(host, port, sport);
	if (zeromode) {
		close(fd);
		return 0;
	}
	pump(fd);
	close(fd);
	return 0;
}
