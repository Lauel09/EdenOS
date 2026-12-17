/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * nc -- TCP/UDP/Unix client and server for loopback diagnostics.
 * Clean-room implementation of Apple nc(1)'s commonly used surface.
 * Apple's open-source netcat depends on private Network.framework headers,
 * so this uses only public sockets.  host probe macOS 26.0: `nc -l <port>`
 * serves one connection, `-k` keeps listening; `nc host port` connects and
 * copies stdin/stdout; `-z` connects with no data transfer; `-v` writes
 * connection progress to stderr; `-4/-6` force the address family; `-u`
 * selects UDP; `-U` selects a Unix socket; port ranges `lo-hi` are scanned.
 */
#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

static int verbose = 0, zeromode = 0, keepmode = 0;
static int crlf = 0, numeric = 0, udp = 0, unixsock = 0;
static int no_stdin = 0;
static int family = AF_UNSPEC;
static int interval = 0, timeout = 0, boundif = 0;
static const char *source = NULL;

static void pump(int fd);

static void
usage(void)
{
	fprintf(stderr, "usage: nc [-46cdklnuUvz] [-p source_port] [host] port\n");
	exit(1);
}

static const char *
optarg_next(int argc, char **argv, int *i, const char *p)
{
	if (p[1] != '\0')
		return p + 1;
	if (*i + 1 >= argc)
		usage();
	return argv[++*i];
}

/* Host nc cast the strtol result to int and rejects trailing junk and
 * negative results with the same message. */
static int
parse_secs(const char *s, const char *msg)
{
	char *end;
	long v;

	errno = 0;
	v = strtol(s, &end, 10);
	if (*end != '\0' || (int)v < 0)
		errx(1, "%s", msg);
	return (int)v;
}

static const char *
proto_name(void)
{
	return udp ? "udp" : "tcp";
}

static struct addrinfo *
source_for(int fam)
{
	struct addrinfo hints, *res;
	int rc;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = fam;
	hints.ai_socktype = udp ? SOCK_DGRAM : SOCK_STREAM;
	hints.ai_flags = AI_ADDRCONFIG;
	if ((rc = getaddrinfo(source, NULL, &hints, &res)) != 0)
		errx(1, "getaddrinfo: %s", gai_strerror(rc));
	return res;
}

static int
bind_interface(int s, int fam)
{
	int idx = boundif;

	if (boundif == 0)
		return 0;
#ifdef IP_BOUND_IF
	if (fam == AF_INET6)
		return setsockopt(s, IPPROTO_IPV6, IPV6_BOUND_IF, &idx,
		    sizeof(idx));
	return setsockopt(s, IPPROTO_IP, IP_BOUND_IF, &idx, sizeof(idx));
#else
	return 0;
#endif
}

static int
connect_timeout(int s, const struct sockaddr *sa, socklen_t len)
{
	struct timeval tv;
	fd_set w;
	int err = 0, flags, rc;
	socklen_t el;

	if (timeout == 0)
		return connect(s, sa, len);
	flags = fcntl(s, F_GETFL);
	if (flags < 0 || fcntl(s, F_SETFL, flags | O_NONBLOCK) < 0)
		return connect(s, sa, len);
	rc = connect(s, sa, len);
	if (rc < 0 && errno == EINPROGRESS) {
		FD_ZERO(&w);
		FD_SET(s, &w);
		tv.tv_sec = timeout;
		tv.tv_usec = 0;
		if (select(s + 1, NULL, &w, NULL, &tv) > 0) {
			el = sizeof(err);
			if (getsockopt(s, SOL_SOCKET, SO_ERROR, &err, &el) < 0)
				err = errno;
			if (err == 0)
				rc = 0;
			else
				errno = err, rc = -1;
		} else {
			errno = ETIMEDOUT;
			rc = -1;
		}
	}
	fcntl(s, F_SETFL, flags);
	return rc;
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

/* Returns 1 when s is lo-hi, 0 for a single port.  A reversed range parses
 * and then scans nothing, as the host does. */
static int
parse_range(const char *s, int *lo, int *hi)
{
	const char *d;
	char *end;
	long a, b;

	d = strchr(s, '-');
	if (d == NULL) {
		check_port(s);
		*lo = *hi = (int)strtol(s, NULL, 10);
		return 0;
	}
	errno = 0;
	a = strtol(s, &end, 10);
	if (end != d || errno != 0 || a < 1 || a > 65535)
		errx(1, "port range not valid");
	errno = 0;
	b = strtol(d + 1, &end, 10);
	if (*end != '\0' || errno != 0 || b < 1 || b > 65535)
		errx(1, "port range not valid");
	*lo = (int)a;
	*hi = (int)b;
	return 1;
}

static const char *
servname(const char *portstr)
{
	struct servent *se;
	char *end;
	long p;

	errno = 0;
	p = strtol(portstr, &end, 10);
	if (portstr[0] == '\0' || *end != '\0' || errno != 0 ||
	    p < 1 || p > 65535)
		return "*";
	se = getservbyport(htons((unsigned short)p), proto_name());
	return se != NULL ? se->s_name : "*";
}

static int
bind_source(int s, int fam, unsigned short sport)
{
	union {
		struct sockaddr_in in;
		struct sockaddr_in6 in6;
	} a;
	socklen_t len;

	memset(&a, 0, sizeof(a));
	if (fam == AF_INET6) {
		a.in6.sin6_family = AF_INET6;
		a.in6.sin6_port = htons(sport);
		a.in6.sin6_addr = in6addr_any;
		len = sizeof(a.in6);
	} else {
		a.in.sin_family = AF_INET;
		a.in.sin_port = htons(sport);
		a.in.sin_addr.s_addr = htonl(INADDR_ANY);
		len = sizeof(a.in);
	}
	return bind(s, (struct sockaddr *)&a, len);
}

static int
connect_one(const char *host, const char *portstr, unsigned short sport)
{
	struct addrinfo hints, *res = NULL, *ai;
	int s = -1, rc, saved = 0;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = udp ? SOCK_DGRAM : SOCK_STREAM;
	if (numeric)
		hints.ai_flags |= AI_NUMERICHOST;
	if (family == AF_INET6)
		hints.ai_flags |= AI_V4MAPPED;
	if ((rc = getaddrinfo(host, portstr, &hints, &res)) != 0)
		errx(1, "getaddrinfo: %s", gai_strerror(rc));
	for (ai = res; ai != NULL; ai = ai->ai_next) {
		s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
		if (s < 0) {
			saved = errno;
			continue;
		}
		if (bind_interface(s, ai->ai_family) < 0)
			err(1, "setsockopt(IP_BOUND_IF)");
		if (source != NULL) {
			struct addrinfo *sr = source_for(ai->ai_family);

			if (bind(s, sr->ai_addr, sr->ai_addrlen) < 0) {
				saved = errno;
				freeaddrinfo(sr);
				close(s);
				s = -1;
				continue;
			}
			freeaddrinfo(sr);
		}
		if (sport != 0 &&
		    bind_source(s, ai->ai_family, sport) < 0)
			err(1, "bind source");
		if (connect_timeout(s, ai->ai_addr, ai->ai_addrlen) == 0)
			break;
		saved = errno;
		close(s);
		s = -1;
	}
	freeaddrinfo(res);
	if (s < 0) {
		if (verbose)
			fprintf(stderr, "nc: connectx to %s port %s (%s) "
			    "failed: %s\n", host, portstr, proto_name(),
			    strerror(saved));
		return -1;
	}
	if (verbose || zeromode)
		fprintf(stderr, "Connection to %s port %s [%s/%s] "
		    "succeeded!\n", host, portstr, proto_name(),
		    servname(portstr));
	return s;
}

static int
connect_mode(const char *host, const char *portstr, unsigned short sport)
{
	int lo, hi, p, fd, any = 0;
	char pbuf[8];

	(void)parse_range(portstr, &lo, &hi);
	for (p = lo; p <= hi; p++) {
		snprintf(pbuf, sizeof(pbuf), "%d", p);
		fd = connect_one(host, pbuf, sport);
		if (fd < 0)
			continue;
		any = 1;
		if (!zeromode)
			return fd;
		close(fd);
	}
	if (!any)
		exit(1);
	return -1;
}

static int
listen_mode(const char *host, const char *portstr)
{
	int ls, as;
	struct addrinfo hints, *res = NULL;
	int rc;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = udp ? SOCK_DGRAM : SOCK_STREAM;
	hints.ai_flags = AI_PASSIVE;
	/* host probe: plain -l accepts v4 clients; an AF_UNSPEC wildcard
	 * would land on :: and v6-only sockets refuse v4 on some kernels. */
	if (host == NULL && family == AF_UNSPEC)
		hints.ai_family = AF_INET;
	if (numeric && host != NULL)
		hints.ai_flags |= AI_NUMERICHOST;
	if ((rc = getaddrinfo(host, portstr, &hints, &res)) != 0)
		errx(1, "getaddrinfo: %s", gai_strerror(rc));
	ls = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
	if (ls < 0)
		err(1, "socket");
	if (setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &(int){1}, sizeof(int)) < 0)
		warn("SO_REUSEADDR");
	if (bind(ls, res->ai_addr, res->ai_addrlen) < 0)
		err(1, "bind");
	freeaddrinfo(res);
	if (udp)
		return ls;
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
unix_sockaddr(struct sockaddr_un *sun, const char *path)
{
	memset(sun, 0, sizeof(*sun));
	sun->sun_family = AF_UNIX;
	if (strlcpy(sun->sun_path, path, sizeof(sun->sun_path)) >=
	    sizeof(sun->sun_path))
		errx(1, "socket path too long");
}

static int
unix_connect(const char *path)
{
	int s;
	struct sockaddr_un sun;

	unix_sockaddr(&sun, path);
	s = socket(AF_UNIX, SOCK_STREAM, 0);
	if (s < 0)
		err(1, "socket");
	if (connect(s, (struct sockaddr *)&sun, sizeof(sun)) < 0)
		exit(1);
	return s;
}

static int
unix_listen(const char *path)
{
	int ls, as;
	struct sockaddr_un sun;

	unix_sockaddr(&sun, path);
	ls = socket(AF_UNIX, SOCK_STREAM, 0);
	if (ls < 0)
		err(1, "socket");
	if (bind(ls, (struct sockaddr *)&sun, sizeof(sun)) < 0)
		err(1, NULL);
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
pump(int fd)
{
	char buf[4096];
	fd_set r;
	struct timeval tv;
	/* A listen-mode server inherits the guest's serial console as stdin;
	 * select() reports it readable but read() would block forever waiting
	 * for a keystroke, so only copy stdin when it is a pipe/regular file. */
	int stdin_open = !isatty(STDIN_FILENO) && !no_stdin;

	while (1) {
		int n, max;
		FD_ZERO(&r);
		FD_SET(fd, &r);
		max = fd;
		if (stdin_open) {
			FD_SET(STDIN_FILENO, &r);
			if (STDIN_FILENO > max) max = STDIN_FILENO;
		}
		tv.tv_sec = timeout;
		tv.tv_usec = 0;
		n = select(max + 1, &r, NULL, NULL,
		    timeout > 0 ? &tv : NULL);
		if (n < 0) {
			if (errno == EINTR) continue;
			err(1, "select");
		}
		if (n == 0)
			break;
		if (FD_ISSET(fd, &r)) {
			n = read(fd, buf, sizeof(buf));
			if (n <= 0) break;
			if (fwrite(buf, 1, (size_t)n, stdout) != (size_t)n)
				err(1, "write stdout");
			fflush(stdout);
			if (interval > 0)
				sleep((unsigned)interval);
		}
		if (stdin_open && FD_ISSET(STDIN_FILENO, &r)) {
			n = read(STDIN_FILENO, buf, sizeof(buf));
			if (n <= 0) {
				stdin_open = 0;
				shutdown(fd, SHUT_WR);
			} else if (crlf && buf[n - 1] == '\n') {
				/* host probe: a chunk's final LF becomes CRLF */
				if (n > 1 && write(fd, buf, (size_t)n - 1) !=
				    (ssize_t)n - 1)
					break;
				if (write(fd, "\r\n", 2) != 2)
					break;
			} else if (write(fd, buf, (size_t)n) != n) {
				break;
			}
			if (interval > 0)
				sleep((unsigned)interval);
		}
	}
}

int
main(int argc, char **argv)
{
	int i, lmode = 0, fd;
	unsigned short sport = 0;
	const char *host = NULL, *portstr = NULL, *path = NULL;
	const char *sportstr = NULL;
	const char *arg, *pos[2];
	int npos = 0;

	for (i = 1; i < argc; i++) {
		const char *a = argv[i];
		if (a[0] == '-' && a[1]) {
			const char *p;
			if (strcmp(a, "-p") == 0) {
				if (++i >= argc) usage();
				sportstr = argv[i];
				continue;
			}
			for (p = a + 1; *p; p++) {
				switch (*p) {
				case '4': family = AF_INET; break;
				case '6': family = AF_INET6; break;
				case 'c': crlf = 1; break;
				case 'd': no_stdin = 1; break;
				case 'k': keepmode = 1; break;
				case 'l': lmode = 1; break;
				case 'n': numeric = 1; break;
				case 'u': udp = 1; break;
				case 'U': unixsock = 1; break;
				case 'v': verbose = 1; break;
				case 'z': zeromode = 1; break;
				case 'i':
					interval = parse_secs(optarg_next(argc,
					    argv, &i, p),
					    "interval cannot be negative");
					goto next;
				case 'w':
					timeout = parse_secs(optarg_next(argc,
					    argv, &i, p),
					    "timeout cannot be negative");
					goto next;
				case 'b':
					boundif = (int)if_nametoindex(
					    optarg_next(argc, argv, &i, p));
					if (boundif == 0)
						errx(1, "bad interface name");
					goto next;
				case 'X':
					arg = optarg_next(argc, argv, &i, p);
					if (strcmp(arg, "4") != 0 &&
					    strcmp(arg, "5") != 0 &&
					    strcmp(arg, "connect") != 0)
						errx(1,
						    "unsupported proxy protocol");
					goto next;
				case 's':
					source = optarg_next(argc, argv, &i, p);
					goto next;
				default: usage();
				}
			}
next:
			continue;
		}
		if (npos < 2)
			pos[npos++] = a;
		else
			usage();
	}
	if (source != NULL && lmode)
		errx(1, "cannot use -s and -l");
	if (sportstr != NULL && lmode)
		errx(1, "cannot use -p and -l");
	if (zeromode && lmode)
		errx(1, "cannot use -z and -l");
	if (unixsock) {
		if (npos != 1)
			usage();
		path = pos[0];
	} else if (lmode) {
		if (npos == 1) {
			portstr = pos[0];
		} else if (npos == 2) {
			host = pos[0];
			portstr = pos[1];
		} else
			usage();
	} else {
		if (npos == 1) {
			portstr = pos[0];
		} else if (npos == 2) {
			host = pos[0];
			portstr = pos[1];
		} else
			usage();
	}

	if (keepmode && !lmode)
		errx(1, "must use -l with -k");

	if (unixsock) {
		if (zeromode) {
			close(unix_connect(path));
			return 0;
		}
		fd = lmode ? unix_listen(path) : unix_connect(path);
	} else {
		if (portstr == NULL)
			usage();
		if (sportstr != NULL) {
			struct addrinfo hints, *res;
			int rc;

			memset(&hints, 0, sizeof(hints));
			hints.ai_family = AF_UNSPEC;
			hints.ai_socktype = SOCK_STREAM;
			hints.ai_flags = AI_PASSIVE;
			rc = getaddrinfo(NULL, sportstr, &hints, &res);
			if (rc != 0)
				errx(1, "getaddrinfo: %s", gai_strerror(rc));
			if (res->ai_family == AF_INET6)
				sport = ntohs(((struct sockaddr_in6 *)
				    res->ai_addr)->sin6_port);
			else
				sport = ntohs(((struct sockaddr_in *)
				    res->ai_addr)->sin_port);
			freeaddrinfo(res);
		}
		if (zeromode) {
			connect_mode(host != NULL ? host : "127.0.0.1",
			    portstr, sport);
			return 0;
		}
		fd = lmode ? listen_mode(host, portstr) :
		    connect_mode(host != NULL ? host : "127.0.0.1",
		    portstr, sport);
	}
	pump(fd);
	close(fd);
	return 0;
}
