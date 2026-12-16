/* SPDX-License-Identifier: MPL-2.0 */
/*
 * B103-hold: create a fixed set of loopback sockets (tcp4/tcp6 listen +
 * established pairs on 27991/27992, udp4 bound 27993 + connected, udp6
 * bound 27994, unix stream listen + bound client pair, unix dgram bound),
 * write "<sockpath>.ready", then sleep forever. Probe cleanup kills it.
 * Usage: B103-hold <unix-sockpath>
 */
#include <sys/socket.h>
#include <sys/un.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int keep[32];
static int nkeep;

static void die(const char *what)
{
	fprintf(stderr, "B103-hold: %s: %s\n", what, strerror(errno));
	exit(1);
}

static void hold1(int fd, const char *what)
{
	if (fd < 0)
		die(what);
	if (nkeep >= 32)
		die("too many sockets");
	keep[nkeep++] = fd;
}

static int tcp4_listen(int port)
{
	struct sockaddr_in a;
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	int one = 1;

	if (fd < 0)
		die("socket tcp4");
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons(port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("bind tcp4");
	if (listen(fd, 5) < 0)
		die("listen tcp4");
	hold1(fd, "tcp4 listen");
	return fd;
}

static void tcp4_pair(int lfd, int port)
{
	struct sockaddr_in a;
	int c = socket(AF_INET, SOCK_STREAM, 0);
	int s;

	if (c < 0)
		die("socket tcp4 client");
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons(port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (connect(c, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("connect tcp4");
	hold1(c, "tcp4 client");
	s = accept(lfd, NULL, NULL);
	hold1(s, "tcp4 accept");
}

static int tcp6_listen(int port)
{
	struct sockaddr_in6 a;
	int fd = socket(AF_INET6, SOCK_STREAM, 0);
	int one = 1;

	if (fd < 0)
		die("socket tcp6");
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&a, 0, sizeof(a));
	a.sin6_family = AF_INET6;
	a.sin6_port = htons(port);
	a.sin6_addr = in6addr_loopback;
	if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("bind tcp6");
	if (listen(fd, 5) < 0)
		die("listen tcp6");
	hold1(fd, "tcp6 listen");
	return fd;
}

static void tcp6_pair(int lfd, int port)
{
	struct sockaddr_in6 a;
	int c = socket(AF_INET6, SOCK_STREAM, 0);
	int s;

	if (c < 0)
		die("socket tcp6 client");
	memset(&a, 0, sizeof(a));
	a.sin6_family = AF_INET6;
	a.sin6_port = htons(port);
	a.sin6_addr = in6addr_loopback;
	if (connect(c, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("connect tcp6");
	hold1(c, "tcp6 client");
	s = accept(lfd, NULL, NULL);
	hold1(s, "tcp6 accept");
}

static int udp4_bound(int port)
{
	struct sockaddr_in a;
	int fd = socket(AF_INET, SOCK_DGRAM, 0);

	if (fd < 0)
		die("socket udp4");
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons(port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("bind udp4");
	hold1(fd, "udp4 bound");
	return fd;
}

static void udp4_connect(int port)
{
	struct sockaddr_in a;
	int fd = socket(AF_INET, SOCK_DGRAM, 0);

	if (fd < 0)
		die("socket udp4 client");
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_port = htons(port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (connect(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("connect udp4");
	hold1(fd, "udp4 connected");
}

static int udp6_bound(int port)
{
	struct sockaddr_in6 a;
	int fd = socket(AF_INET6, SOCK_DGRAM, 0);

	if (fd < 0)
		die("socket udp6");
	memset(&a, 0, sizeof(a));
	a.sin6_family = AF_INET6;
	a.sin6_port = htons(port);
	a.sin6_addr = in6addr_loopback;
	if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("bind udp6");
	hold1(fd, "udp6 bound");
	return fd;
}

static void un_path(struct sockaddr_un *a, const char *path)
{
	memset(a, 0, sizeof(*a));
	a->sun_family = AF_UNIX;
	strlcpy(a->sun_path, path, sizeof(a->sun_path));
}

static void unix_pair(const char *path, const char *cpath)
{
	struct sockaddr_un a;
	int l = socket(AF_UNIX, SOCK_STREAM, 0);
	int c, s;

	if (l < 0)
		die("socket unix");
	unlink(path);
	unlink(cpath);
	un_path(&a, path);
	if (bind(l, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("bind unix listen");
	if (listen(l, 5) < 0)
		die("listen unix");
	hold1(l, "unix listen");

	c = socket(AF_UNIX, SOCK_STREAM, 0);
	if (c < 0)
		die("socket unix client");
	un_path(&a, cpath);
	if (bind(c, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("bind unix client");
	un_path(&a, path);
	if (connect(c, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("connect unix");
	hold1(c, "unix client");
	s = accept(l, NULL, NULL);
	hold1(s, "unix accept");
}

static void unix_dgram(const char *path)
{
	struct sockaddr_un a;
	int fd = socket(AF_UNIX, SOCK_DGRAM, 0);

	if (fd < 0)
		die("socket unix dgram");
	unlink(path);
	un_path(&a, path);
	if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
		die("bind unix dgram");
	hold1(fd, "unix dgram");
}

int
main(int argc, char *argv[])
{
	char ready[108], cpath[108], dpath[108];
	FILE *f;
	int l4, l6;

	if (argc != 2) {
		fprintf(stderr, "usage: B103-hold <unix-sockpath>\n");
		return 2;
	}
	l4 = tcp4_listen(27991);
	tcp4_pair(l4, 27991);
	l6 = tcp6_listen(27992);
	tcp6_pair(l6, 27992);
	udp4_bound(27993);
	udp4_connect(27993);
	udp6_bound(27994);
	snprintf(cpath, sizeof(cpath), "%sc", argv[1]);
	snprintf(dpath, sizeof(dpath), "%s2", argv[1]);
	unix_pair(argv[1], cpath);
	unix_dgram(dpath);

	snprintf(ready, sizeof(ready), "%s.ready", argv[1]);
	f = fopen(ready, "w");
	if (f == NULL)
		die("ready file");
	fputs("ok\n", f);
	fclose(f);
	for (;;)
		pause();
	return 0;
}
