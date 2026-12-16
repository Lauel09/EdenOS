/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * nc -- TCP client/server for loopback diagnostics.  Clean-room implementation
 * of Apple nc(1)'s commonly used surface.  Apple's open-source netcat depends
 * on private Network.framework headers, so this uses only public sockets.
 * host probe macOS 26.0: `nc -l <port>` serves one connection, `-k` keeps
 * listening; `nc host port` connects and copies stdin/stdout; `-z` connects
 * with no data transfer; `-v` writes connection progress to stderr.
 */
#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

static int verbose = 0, zeromode = 0, keepmode = 0;

static void pump(int fd);

static void
usage(void)
{
	fprintf(stderr, "usage: nc [-klvz] [-p source_port] [host] port\n");
	exit(2);
}

static int
listen_mode(const char *portstr)
{
	int ls, as;
	struct addrinfo hints, *res = NULL;
	int rc;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_flags = AI_PASSIVE;
	if ((rc = getaddrinfo(NULL, portstr, &hints, &res)) != 0)
		errx(1, "getaddrinfo: %s", gai_strerror(rc));
	ls = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
	if (ls < 0)
		err(1, "socket");
	if (setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int)) < 0)
		warn("SO_REUSEADDR");
	if (bind(ls, res->ai_addr, res->ai_addrlen) < 0)
		err(1, "bind");
	freeaddrinfo(res);
	if (listen(ls, 1) < 0)
		err(1, "listen");
	if (keepmode) {
		for (;;) {
			as = accept(ls, NULL, NULL);
			if (as < 0) {
				if (errno == EINTR)
					continue;
				err(1, "accept");
			}
			pump(as);
			close(as);
		}
	}
	as = accept(ls, NULL, NULL);
	if (as < 0)
		err(1, "accept");
	close(ls);
	return as;
}

static void
check_port(const char *s)
{
	char *end;
	unsigned long v;

	errno = 0;
	v = strtoul(s, &end, 10);
	if (s[0] < '0' || s[0] > '9' || *end != '\0' || errno != 0 ||
	    v < 1 || v > 65535)
		errx(1, "port range not valid");
}

static int
connect_mode(const char *host, const char *portstr, unsigned short sport)
{
	int s = -1;
	struct addrinfo hints, *res = NULL, *ai;
	const char *h = host ? host : "127.0.0.1";
	int rc, saved = 0;

	check_port(portstr);
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	if ((rc = getaddrinfo(h, portstr, &hints, &res)) != 0)
		errx(1, "getaddrinfo: %s", gai_strerror(rc));
	for (ai = res; ai != NULL; ai = ai->ai_next) {
		s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
		if (s < 0) {
			saved = errno;
			continue;
		}
		if (sport) {
			struct sockaddr_in local;

			memset(&local, 0, sizeof(local));
			local.sin_family = AF_INET;
			local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
			local.sin_port = htons(sport);
			if (bind(s, (struct sockaddr *)&local,
			    sizeof(local)) < 0)
				err(1, "bind source");
		}
		if (connect(s, ai->ai_addr, ai->ai_addrlen) == 0)
			break;
		saved = errno;
		close(s);
		s = -1;
	}
	freeaddrinfo(res);
	if (s < 0) {
		if (verbose)
			fprintf(stderr, "nc: connectx to %s port %s (tcp) "
			    "failed: %s\n", h, portstr, strerror(saved));
		exit(1);
	}
	if (verbose || zeromode)
		fprintf(stderr, "Connection to %s port %s [tcp/*] succeeded!\n",
		    h, portstr);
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
	unsigned short sport = 0;
	const char *host = NULL, *portstr = NULL;
	const char *pos[2];
	int npos = 0;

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
				case 'k': keepmode = 1; break;
				case 'l': lmode = 1; break;
				case 'v': verbose = 1; break;
				case 'z': zeromode = 1; break;
				default: usage();
				}
			}
			continue;
		}
		if (npos < 2)
			pos[npos++] = a;
		else
			usage();
	}
	if (lmode) {
		if (npos == 1) {
			portstr = pos[0];
		} else if (npos == 2) {
			host = pos[0];
			portstr = pos[1];
		}
	} else {
		if (npos == 1) {
			portstr = pos[0];
		} else if (npos == 2) {
			host = pos[0];
			portstr = pos[1];
		}
	}
	if (portstr == NULL)
		usage();

	int fd = lmode ? listen_mode(portstr) :
	    connect_mode(host, portstr, sport);
	if (zeromode) {
		close(fd);
		return 0;
	}
	pump(fd);
	close(fd);
	return 0;
}
