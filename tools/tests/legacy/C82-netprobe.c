/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C82-netprobe: differential socket/netdb parity probe (CANON Phase 2).
 *
 * Runs unchanged on the macOS host and in the ravynOS arm64 guest; every
 * "C82 " line must match between the two.  "C82-INFO " lines describe the
 * environment (files, daemon-dependent lookups) and are filtered by
 * C82-gate before the comparison.  No network access: loopback only.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <unistd.h>

static int g_fail;

static void P(const char *fmt, ...)
{
	va_list ap;

	fputs("C82 ", stdout);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	fputc('\n', stdout);
	fflush(stdout);
}

static void INFO(const char *fmt, ...)
{
	va_list ap;

	fputs("C82-INFO ", stdout);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	fputc('\n', stdout);
	fflush(stdout);
}

static void CHK(const char *name, int ok)
{
	if (!ok)
		g_fail++;
	P("CHK %s %s", name, ok ? "PASS" : "FAIL");
}

static const char *en(int e)
{
	switch (e) {
	case 0: return "OK";
	case EAGAIN: return "EAGAIN";
	case EADDRINUSE: return "EADDRINUSE";
	case EADDRNOTAVAIL: return "EADDRNOTAVAIL";
	case EAFNOSUPPORT: return "EAFNOSUPPORT";
	case EBADF: return "EBADF";
	case ECONNREFUSED: return "ECONNREFUSED";
	case EDESTADDRREQ: return "EDESTADDRREQ";
	case EFAULT: return "EFAULT";
	case EINPROGRESS: return "EINPROGRESS";
	case EINVAL: return "EINVAL";
	case EISCONN: return "EISCONN";
	case EMSGSIZE: return "EMSGSIZE";
	case ENOPROTOOPT: return "ENOPROTOOPT";
	case ENOTCONN: return "ENOTCONN";
	case ENOTSOCK: return "ENOTSOCK";
	case EOPNOTSUPP: return "EOPNOTSUPP";
	case EPIPE: return "EPIPE";
	case EPROTONOSUPPORT: return "EPROTONOSUPPORT";
	case ETIMEDOUT: return "ETIMEDOUT";
	default: return "?";
	}
}

static const char *fam_name(int f)
{
	switch (f) {
	case AF_INET: return "AF_INET";
	case AF_INET6: return "AF_INET6";
	case AF_UNIX: return "AF_UNIX";
	case AF_LINK: return "AF_LINK";
	case AF_UNSPEC: return "AF_UNSPEC";
	default: return "AF_OTHER";
	}
}

/* address text only: no ephemeral port ever reaches the output */
static void fmt_addr(const struct sockaddr *sa, char *out, size_t n)
{
	char a[INET6_ADDRSTRLEN] = "-";

	if (!sa) {
		snprintf(out, n, "(null)");
		return;
	}
	switch (sa->sa_family) {
	case AF_INET:
		inet_ntop(AF_INET, &((const struct sockaddr_in *)sa)->sin_addr, a, sizeof a);
		snprintf(out, n, "inet:%s", a);
		break;
	case AF_INET6:
		inet_ntop(AF_INET6, &((const struct sockaddr_in6 *)sa)->sin6_addr, a, sizeof a);
		snprintf(out, n, "inet6:%s", a);
		break;
	case AF_UNIX: {
		const struct sockaddr_un *su = (const struct sockaddr_un *)sa;
		snprintf(out, n, "unix:path=%s", su->sun_path[0] ? su->sun_path : "(empty)");
		break;
	}
	default:
		snprintf(out, n, "fam=%d", sa->sa_family);
		break;
	}
}

static int sin_eq(const struct sockaddr_in *a, const struct sockaddr_in *b)
{
	return a->sin_family == b->sin_family && a->sin_port == b->sin_port &&
	    a->sin_addr.s_addr == b->sin_addr.s_addr;
}

static const char *gai_name(int rc)
{
	switch (rc) {
	case 0: return "OK";
	case EAI_AGAIN: return "EAI_AGAIN";
	case EAI_BADFLAGS: return "EAI_BADFLAGS";
	case EAI_FAIL: return "EAI_FAIL";
	case EAI_FAMILY: return "EAI_FAMILY";
	case EAI_MEMORY: return "EAI_MEMORY";
	case EAI_NODATA: return "EAI_NODATA";
	case EAI_NONAME: return "EAI_NONAME";
	case EAI_SERVICE: return "EAI_SERVICE";
	case EAI_SOCKTYPE: return "EAI_SOCKTYPE";
	case EAI_SYSTEM: return "EAI_SYSTEM";
#ifdef EAI_OVERFLOW
	case EAI_OVERFLOW: return "EAI_OVERFLOW";
#endif
#ifdef EAI_ADDRFAMILY
	case EAI_ADDRFAMILY: return "EAI_ADDRFAMILY";
#endif
#ifdef EAI_BADHINTS
	case EAI_BADHINTS: return "EAI_BADHINTS";
#endif
#ifdef EAI_PROTOCOL
	case EAI_PROTOCOL: return "EAI_PROTOCOL";
#endif
	default: return "EAI_OTHER";
	}
}

static void opt_int(const char *tag, int fd, int level, int opt)
{
	int v = 0, rc, e;
	socklen_t l = sizeof v;

	errno = 0;
	rc = getsockopt(fd, level, opt, &v, &l);
	e = errno;
	P("SOCKOPT %s rc=%d errno=%d:%s val=%d len=%u", tag, rc, e, en(e),
	    rc ? -1 : v, (unsigned)l);
}

static void set_int(const char *tag, int fd, int level, int opt, int val)
{
	int got = 0, rc, rc2 = -1, e2 = -1;
	socklen_t l = sizeof got;

	errno = 0;
	rc = setsockopt(fd, level, opt, &val, sizeof val);
	if (rc == 0) {
		errno = 0;
		rc2 = getsockopt(fd, level, opt, &got, &l);
		e2 = errno;
	}
	P("SETOPT %s setrc=%d getrc=%d geterrno=%d:%s got=%d", tag, rc, rc2,
	    e2, en(e2), got);
}

static void gai_case(const char *tag, const char *node, const char *serv,
    int family, int type, int flags)
{
	struct addrinfo hints, *res = NULL, *ai;
	char *lines[32];
	int n = 0, rc, e, i;

	memset(&hints, 0, sizeof hints);
	hints.ai_family = family;
	hints.ai_socktype = type;
	hints.ai_flags = flags;
	errno = 0;
	rc = getaddrinfo(node, serv, &hints, &res);
	e = errno;
	if (rc == 0)
		P("GAI %s rc=%d gai=%s", tag, rc, gai_name(rc));
	else
		P("GAI %s rc=%d gai=%s errno=%d:%s", tag, rc, gai_name(rc), e, en(e));
	if (rc == 0) {
		for (ai = res; ai && n < 32; ai = ai->ai_next) {
			char addr[128], buf[256];
			const char *canon = ai->ai_canonname ? ai->ai_canonname : "-";
			unsigned port = 0;

			fmt_addr(ai->ai_addr, addr, sizeof addr);
			if (ai->ai_family == AF_INET)
				port = ntohs(((struct sockaddr_in *)ai->ai_addr)->sin_port);
			else if (ai->ai_family == AF_INET6)
				port = ntohs(((struct sockaddr_in6 *)ai->ai_addr)->sin6_port);
			snprintf(buf, sizeof buf, "GAI %s res f=%s t=%d p=%d addr=%s port=%u canon=%s",
			    tag, fam_name(ai->ai_family), ai->ai_socktype,
			    ai->ai_protocol, addr, port, canon);
			lines[n++] = strdup(buf);
		}
		for (i = 0; i < n; i++)
			for (int j = i + 1; j < n; j++)
				if (strcmp(lines[i], lines[j]) > 0) {
					char *t = lines[i];
					lines[i] = lines[j];
					lines[j] = t;
				}
		for (i = 0; i < n; i++) {
			P("%s", lines[i]);
			free(lines[i]);
		}
	}
	if (res)
		freeaddrinfo(res);
}

static void gni_case(const char *tag, const struct sockaddr *sa, socklen_t len,
    int flags, socklen_t hostlen, socklen_t servlen)
{
	char host[128], serv[128];
	int rc, e;

	memset(host, 0, sizeof host);
	memset(serv, 0, sizeof serv);
	errno = 0;
	rc = getnameinfo(sa, len, host, hostlen, serv, servlen, flags);
	e = errno;
	if (rc == 0)
		P("GNI %s rc=%d host=%s serv=%s", tag, rc, host, serv);
	else
		P("GNI %s rc=%d gai=%s errno=%d:%s", tag, rc, gai_name(rc), e, en(e));
}

static void ifaddrs_dump(void)
{
	struct ifaddrs *ifa = NULL, *p;
	char *lines[64];
	int n = 0, rc, e, i;

	errno = 0;
	rc = getifaddrs(&ifa);
	e = errno;
	P("IFADDRS rc=%d errno=%d:%s", rc, e, en(e));
	if (rc != 0)
		return;
	for (p = ifa; p && n < 64; p = p->ifa_next) {
		int fam;
		char a[64] = "-", m[64] = "-", buf[192];

		if (strcmp(p->ifa_name, "lo0") != 0)
			continue;
		fam = p->ifa_addr ? p->ifa_addr->sa_family : -1;
		if (fam != AF_INET && fam != AF_INET6 && fam != AF_LINK)
			continue;
		if (fam == AF_INET || fam == AF_INET6) {
			void *ap = fam == AF_INET ?
			    (void *)&((struct sockaddr_in *)p->ifa_addr)->sin_addr :
			    (void *)&((struct sockaddr_in6 *)p->ifa_addr)->sin6_addr;
			inet_ntop(fam, ap, a, sizeof a);
			if (p->ifa_netmask) {
				void *mp = fam == AF_INET ?
				    (void *)&((struct sockaddr_in *)p->ifa_netmask)->sin_addr :
				    (void *)&((struct sockaddr_in6 *)p->ifa_netmask)->sin6_addr;
				inet_ntop(fam, mp, m, sizeof m);
			}
			snprintf(buf, sizeof buf, "IFADDR lo0 family=%s addr=%s mask=%s flags=0x%x",
			    fam_name(fam), a, m, p->ifa_flags);
		} else {
			struct sockaddr_dl *sdl = (struct sockaddr_dl *)p->ifa_addr;

			snprintf(buf, sizeof buf, "IFADDR lo0 family=AF_LINK type=%u alen=%u flags=0x%x",
			    sdl->sdl_type, sdl->sdl_alen, p->ifa_flags);
		}
		lines[n++] = strdup(buf);
	}
	for (i = 0; i < n; i++)
		for (int j = i + 1; j < n; j++)
			if (strcmp(lines[i], lines[j]) > 0) {
				char *t = lines[i];
				lines[i] = lines[j];
				lines[j] = t;
			}
	for (i = 0; i < n; i++) {
		P("%s", lines[i]);
		free(lines[i]);
	}
	freeifaddrs(ifa);
}

static void unix_pair(void)
{
	int sv[2], rc, v;
	char buf[16];
	struct pollfd pfd;
	struct sockaddr_un su;
	socklen_t sl = sizeof su;

	errno = 0;
	rc = socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	P("UNIX socketpair rc=%d errno=%d:%s", rc, rc ? errno : 0, en(rc ? errno : 0));
	if (rc != 0)
		return;
	opt_int("unix.type", sv[0], SOL_SOCKET, SO_TYPE);
	memset(&su, 0, sizeof su);
	rc = getsockname(sv[0], (struct sockaddr *)&su, &sl);
	P("UNIX getsockname rc=%d family=%s pathempty=%d", rc, fam_name(su.sun_family),
	    su.sun_path[0] == 0);

	P("UNIX write rc=%zd", write(sv[0], "hello", 5));
	memset(buf, 0, sizeof buf);
	rc = (int)recv(sv[1], buf, 5, MSG_PEEK);
	P("UNIX peek rc=%d data=%s", rc, rc > 0 ? buf : "-");
	memset(&pfd, 0, sizeof pfd);
	pfd.fd = sv[1];
	pfd.events = POLLIN;
	rc = poll(&pfd, 1, 0);
	P("UNIX poll-pending rc=%d revents=0x%x", rc, pfd.revents);
	memset(buf, 0, sizeof buf);
	rc = (int)recv(sv[1], buf, 5, 0);
	P("UNIX recv rc=%d data=%s", rc, rc > 0 ? buf : "-");
	errno = 0;
	rc = (int)recv(sv[1], buf, 1, MSG_DONTWAIT);
	P("UNIX recv-empty rc=%d errno=%d:%s", rc, errno, en(errno));
	memset(&pfd, 0, sizeof pfd);
	pfd.fd = sv[1];
	pfd.events = POLLIN;
	rc = poll(&pfd, 1, 0);
	P("UNIX poll-empty rc=%d revents=0x%x", rc, pfd.revents);

	v = fcntl(sv[0], F_GETFL);
	P("UNIX fcntl-getfl nonblock=%d", (v & O_NONBLOCK) != 0);
	fcntl(sv[0], F_SETFL, v | O_NONBLOCK);
	v = fcntl(sv[0], F_GETFL);
	P("UNIX fcntl-setfl nonblock=%d", (v & O_NONBLOCK) != 0);

	shutdown(sv[0], SHUT_WR);
	memset(&pfd, 0, sizeof pfd);
	pfd.fd = sv[1];
	pfd.events = POLLIN;
	rc = poll(&pfd, 1, 0);
	P("UNIX poll-eof rc=%d revents=0x%x", rc, pfd.revents);
	rc = (int)recv(sv[1], buf, 1, 0);
	P("UNIX recv-eof rc=%d", rc);
	errno = 0;
	rc = (int)send(sv[0], "x", 1, 0);
	P("UNIX send-after-shutdown rc=%d errno=%d:%s", rc, errno, en(errno));

	errno = 0;
	rc = getsockopt(-1, SOL_SOCKET, SO_TYPE, &v, &sl);
	P("ERR getsockopt-badfd rc=%d errno=%d:%s", rc, errno, en(errno));
	sl = sizeof v;
	errno = 0;
	rc = getsockopt(sv[1], SOL_SOCKET, 0xdead, &v, &sl);
	P("ERR getsockopt-badopt rc=%d errno=%d:%s", rc, errno, en(errno));
	close(sv[0]);
	close(sv[1]);
}

static void tcp_loopback(void)
{
	struct sockaddr_in la, pa, aa;
	socklen_t l;
	int lfd, cfd, afd, dup, rc, e, v;
	char buf[16];

	memset(&la, 0, sizeof la);
	la.sin_family = AF_INET;
	la.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	la.sin_port = 0;
	lfd = socket(AF_INET, SOCK_STREAM, 0);
	errno = 0;
	rc = bind(lfd, (struct sockaddr *)&la, sizeof la);
	P("TCP bind rc=%d errno=%d:%s", rc, errno, en(errno));
	l = sizeof la;
	getsockname(lfd, (struct sockaddr *)&la, &l);
	{
		char a[64];
		fmt_addr((struct sockaddr *)&la, a, sizeof a);
		P("TCP listener addr=%s", a);
	CHK("tcp.port-nonzero", ntohs(la.sin_port) != 0);
	}

	dup = socket(AF_INET, SOCK_STREAM, 0);
	errno = 0;
	rc = bind(dup, (struct sockaddr *)&la, sizeof la);
	P("TCP bind-again rc=%d errno=%d:%s", rc, errno, en(errno));
	close(dup);

	listen(lfd, 5);
	opt_int("tcp.acceptconn", lfd, SOL_SOCKET, SO_ACCEPTCONN);
	{
		struct pollfd pfd = { .fd = lfd, .events = POLLIN };
		rc = poll(&pfd, 1, 0);
		P("TCP poll-no-conn rc=%d revents=0x%x", rc, pfd.revents);
	}

	cfd = socket(AF_INET, SOCK_STREAM, 0);
	errno = 0;
	rc = connect(cfd, (struct sockaddr *)&la, sizeof la);
	P("TCP connect rc=%d errno=%d:%s", rc, errno, en(errno));
	l = sizeof pa;
	getpeername(cfd, (struct sockaddr *)&pa, &l);
	CHK("tcp.peer-match", sin_eq(&pa, &la));
	afd = accept(lfd, NULL, NULL);
	P("TCP accept fd=%d", afd >= 0);
	l = sizeof aa;
	getsockname(afd, (struct sockaddr *)&aa, &l);
	CHK("tcp.accept-local-match", sin_eq(&aa, &la));

	P("TCP write rc=%zd", write(cfd, "abc", 3));
	memset(buf, 0, sizeof buf);
	rc = (int)read(afd, buf, 3);
	P("TCP read rc=%d data=%s", rc, rc > 0 ? buf : "-");
	close(cfd);
	rc = (int)read(afd, buf, 3);
	P("TCP read-eof rc=%d", rc);

	fcntl(lfd, F_SETFL, fcntl(lfd, F_GETFL) | O_NONBLOCK);
	errno = 0;
	rc = accept(lfd, NULL, NULL);
	P("TCP accept-empty rc=%d errno=%d:%s", rc, errno, en(errno));
	errno = 0;
	rc = listen(afd, 5);
	P("TCP listen-connected rc=%d errno=%d:%s", rc, errno, en(errno));
	l = sizeof pa;
	errno = 0;
	rc = getpeername(lfd, (struct sockaddr *)&pa, &l);
	P("TCP getpeername-listener rc=%d errno=%d:%s", rc, errno, en(errno));

	/* refused connection: a bound-then-closed loopback port */
	{
		struct sockaddr_in ta;
		int tfd = socket(AF_INET, SOCK_STREAM, 0);

		memset(&ta, 0, sizeof ta);
		ta.sin_family = AF_INET;
		ta.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		bind(tfd, (struct sockaddr *)&ta, sizeof ta);
		l = sizeof ta;
		getsockname(tfd, (struct sockaddr *)&ta, &l);
		close(tfd);

		int c2 = socket(AF_INET, SOCK_STREAM, 0);
		errno = 0;
		rc = connect(c2, (struct sockaddr *)&ta, sizeof ta);
		P("TCP refused rc=%d errno=%d:%s", rc, errno, en(errno));
		close(c2);

		int c3 = socket(AF_INET, SOCK_STREAM, 0);
		struct pollfd pfd = { .fd = c3, .events = POLLOUT };
		fcntl(c3, F_SETFL, fcntl(c3, F_GETFL) | O_NONBLOCK);
		errno = 0;
		rc = connect(c3, (struct sockaddr *)&ta, sizeof ta);
		e = errno;
		P("TCP nbconnect rc=%d errno=%d:%s", rc, e, en(e));
		rc = poll(&pfd, 1, 1000);
		P("TCP nbconnect-poll rc=%d revents=0x%x", rc, pfd.revents);
		v = 0;
		l = sizeof v;
		errno = 0;
		rc = getsockopt(c3, SOL_SOCKET, SO_ERROR, &v, &l);
		P("TCP nbconnect-soerror rc=%d errno=%d:%s val=%d:%s", rc,
		    errno, en(errno), v, en(v));
		v = -1;
		l = sizeof v;
		getsockopt(c3, SOL_SOCKET, SO_ERROR, &v, &l);
		P("TCP soerror-cleared val=%d", v);
		close(c3);
	}

	int ufd = socket(AF_INET, SOCK_STREAM, 0);
	errno = 0;
	rc = (int)recv(ufd, buf, 1, 0);
	P("TCP recv-unconnected rc=%d errno=%d:%s", rc, errno, en(errno));
	close(ufd);
	close(afd);
	close(lfd);
}

static void tcp6_loopback(void)
{
	struct sockaddr_in6 la6, aa6;
	socklen_t l = sizeof la6;
	int lfd, cfd, afd, rc;
	char buf[8];

	memset(&la6, 0, sizeof la6);
	la6.sin6_family = AF_INET6;
	la6.sin6_addr = in6addr_loopback;
	la6.sin6_port = 0;
	lfd = socket(AF_INET6, SOCK_STREAM, 0);
	P("TCP6 socket fd=%d", lfd >= 0);
	if (lfd < 0)
		return;
	errno = 0;
	rc = bind(lfd, (struct sockaddr *)&la6, sizeof la6);
	P("TCP6 bind rc=%d errno=%d:%s", rc, errno, en(errno));
	if (rc != 0) {
		close(lfd);
		return;
	}
	getsockname(lfd, (struct sockaddr *)&la6, &l);
	listen(lfd, 5);
	cfd = socket(AF_INET6, SOCK_STREAM, 0);
	errno = 0;
	rc = connect(cfd, (struct sockaddr *)&la6, sizeof la6);
	P("TCP6 connect rc=%d errno=%d:%s", rc, errno, en(errno));
	afd = accept(lfd, NULL, NULL);
	P("TCP6 accept fd=%d", afd >= 0);
	if (afd >= 0) {
		write(cfd, "v6", 2);
		memset(buf, 0, sizeof buf);
		rc = (int)read(afd, buf, 2);
		P("TCP6 read rc=%d data=%s", rc, rc > 0 ? buf : "-");
		memset(&aa6, 0, sizeof aa6);
		l = sizeof aa6;
		getsockname(afd, (struct sockaddr *)&aa6, &l);
		P("TCP6 local addr=inet6:%s", aa6.sin6_addr.s6_addr[15] == 1 &&
		    IN6_IS_ADDR_LOOPBACK(&aa6.sin6_addr) ? "::1" : "other");
		close(afd);
	}
	close(cfd);
	close(lfd);
}

static void udp_loopback(void)
{
	struct sockaddr_in a1, a2, from;
	socklen_t l;
	int u1, u2, rc;
	char buf[16];
	char big[70000];

	u1 = socket(AF_INET, SOCK_DGRAM, 0);
	u2 = socket(AF_INET, SOCK_DGRAM, 0);
	opt_int("udp.type", u1, SOL_SOCKET, SO_TYPE);
	memset(&a1, 0, sizeof a1);
	a1.sin_family = AF_INET;
	a1.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	memset(&a2, 0, sizeof a2);
	a2.sin_family = AF_INET;
	a2.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	bind(u1, (struct sockaddr *)&a1, sizeof a1);
	bind(u2, (struct sockaddr *)&a2, sizeof a2);
	l = sizeof a1;
	getsockname(u1, (struct sockaddr *)&a1, &l);
	l = sizeof a2;
	getsockname(u2, (struct sockaddr *)&a2, &l);

	rc = (int)sendto(u1, "ping", 4, 0, (struct sockaddr *)&a2, sizeof a2);
	P("UDP sendto rc=%d", rc);
	memset(&from, 0, sizeof from);
	l = sizeof from;
	memset(buf, 0, sizeof buf);
	rc = (int)recvfrom(u2, buf, sizeof buf, 0, (struct sockaddr *)&from, &l);
	P("UDP recvfrom rc=%d data=%s", rc, rc > 0 ? buf : "-");
	CHK("udp.from-match", sin_eq(&from, &a1));

	memset(big, 0x5a, sizeof big);
	errno = 0;
	rc = (int)sendto(u1, big, sizeof big, 0, (struct sockaddr *)&a2, sizeof a2);
	P("UDP sendto-big rc=%d errno=%d:%s", rc, errno, en(errno));

	connect(u1, (struct sockaddr *)&a2, sizeof a2);
	rc = (int)send(u1, "pong", 4, 0);
	P("UDP send-connected rc=%d", rc);
	memset(buf, 0, sizeof buf);
	rc = (int)recv(u2, buf, sizeof buf, MSG_PEEK);
	P("UDP peek rc=%d data=%s", rc, rc > 0 ? buf : "-");
	memset(buf, 0, sizeof buf);
	rc = (int)recv(u2, buf, sizeof buf, 0);
	P("UDP recv rc=%d data=%s", rc, rc > 0 ? buf : "-");
	close(u1);
	close(u2);
}

static void sockopts(void)
{
	int fd = socket(AF_INET, SOCK_STREAM, 0);
	struct linger lin = { 1, 7 }, glin = { -1, -1 };
	struct timeval tv = { 1, 500000 }, gtv = { -1, -1 };
	socklen_t l;
	int rc, v;

	opt_int("so.type", fd, SOL_SOCKET, SO_TYPE);
	opt_int("so.acceptconn", fd, SOL_SOCKET, SO_ACCEPTCONN);
	opt_int("so.error", fd, SOL_SOCKET, SO_ERROR);
	opt_int("so.keepalive", fd, SOL_SOCKET, SO_KEEPALIVE);
	opt_int("so.reuseaddr", fd, SOL_SOCKET, SO_REUSEADDR);
	opt_int("so.nosigpipe", fd, SOL_SOCKET, SO_NOSIGPIPE);
	opt_int("tcp.nodelay", fd, IPPROTO_TCP, TCP_NODELAY);
	opt_int("ip.ttl-default", fd, IPPROTO_IP, IP_TTL);
	opt_int("ip.tos-default", fd, IPPROTO_IP, IP_TOS);

	l = sizeof glin;
	rc = getsockopt(fd, SOL_SOCKET, SO_LINGER, &glin, &l);
	P("SOCKOPT so.linger-default rc=%d onoff=%d linger=%d", rc, glin.l_onoff,
	    glin.l_linger);

	set_int("so.keepalive", fd, SOL_SOCKET, SO_KEEPALIVE, 1);
	set_int("so.reuseaddr", fd, SOL_SOCKET, SO_REUSEADDR, 1);
	set_int("so.reuseport", fd, SOL_SOCKET, SO_REUSEPORT, 1);
	set_int("so.nosigpipe", fd, SOL_SOCKET, SO_NOSIGPIPE, 1);
	set_int("so.oobinline", fd, SOL_SOCKET, SO_OOBINLINE, 1);
	set_int("tcp.nodelay", fd, IPPROTO_TCP, TCP_NODELAY, 1);
	set_int("ip.ttl", fd, IPPROTO_IP, IP_TTL, 42);
	set_int("ip.tos", fd, IPPROTO_IP, IP_TOS, 0x10);

	lin.l_onoff = 0;
	lin.l_linger = 0;
	setsockopt(fd, SOL_SOCKET, SO_LINGER, &lin, sizeof lin);
	l = sizeof glin;
	getsockopt(fd, SOL_SOCKET, SO_LINGER, &glin, &l);
	P("SOCKOPT so.linger-zero onoff=%d linger=%d", glin.l_onoff, glin.l_linger);
	lin.l_onoff = 1;
	lin.l_linger = 7;
	setsockopt(fd, SOL_SOCKET, SO_LINGER, &lin, sizeof lin);
	l = sizeof glin;
	getsockopt(fd, SOL_SOCKET, SO_LINGER, &glin, &l);
	P("SOCKOPT so.linger-17 onoff=%d linger=%d", glin.l_onoff, glin.l_linger);

	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
	l = sizeof gtv;
	getsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &gtv, &l);
	P("SOCKOPT so.rcvtimeo sec=%ld usec=%d", (long)gtv.tv_sec, (int)gtv.tv_usec);

	v = 0;
	l = sizeof v;
	getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &v, &l);
	P("SOCKOPT so.rcvbuf-default positive=%d", v > 0);
	v = 65536;
	setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &v, sizeof v);
	v = 0;
	l = sizeof v;
	getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &v, &l);
	CHK("so.rcvbuf-set-ge", v >= 65536);
	v = 0;
	l = sizeof v;
	getsockopt(fd, SOL_SOCKET, SO_SNDBUF, &v, &l);
	P("SOCKOPT so.sndbuf-default positive=%d", v > 0);
	v = 0;
	l = sizeof v;
	rc = getsockopt(fd, IPPROTO_TCP, TCP_MAXSEG, &v, &l);
	P("SOCKOPT tcp.maxseg rc=%d positive=%d", rc, v > 0);
	close(fd);

	errno = 0;
	rc = socket(9999, SOCK_STREAM, 0);
	P("ERR socket-bad-family rc=%d errno=%d:%s", rc, errno, en(errno));
	errno = 0;
	rc = socket(AF_INET, 9999, 0);
	P("ERR socket-bad-type rc=%d errno=%d:%s", rc, errno, en(errno));
	errno = 0;
	rc = socket(AF_INET, 0, 0);
	P("ERR socket-type-0 rc=%d errno=%d:%s", rc, errno, en(errno));
	if (rc >= 0)
		close(rc);
}

static void name_conv(void)
{
	struct in_addr a4;
	struct in6_addr a6;
	char b[INET6_ADDRSTRLEN];

	P("INET addrstlen=%d addr6strlen=%d", INET_ADDRSTRLEN, INET6_ADDRSTRLEN);
	P("INET pton4 rc=%d", inet_pton(AF_INET, "127.0.0.1", &a4));
	P("INET ntop4 %s", inet_ntop(AF_INET, &a4, b, sizeof b));
	P("INET pton4-short rc=%d", inet_pton(AF_INET, "1.2.3", &a4));
	P("INET pton6 rc=%d", inet_pton(AF_INET6, "::1", &a6));
	P("INET ntop6 %s", inet_ntop(AF_INET6, &a6, b, sizeof b));
	P("INET pton6-mapped rc=%d", inet_pton(AF_INET6, "::ffff:1.2.3.4", &a6));
	P("INET ntop6-mapped %s", inet_ntop(AF_INET6, &a6, b, sizeof b));
	P("INET pton6-bad rc=%d", inet_pton(AF_INET6, "::g", &a6));
	P("INET if_nametoindex-lo0 %u", if_nametoindex("lo0"));
}

static void netdb_misc(void)
{
	struct protoent *pe;
	struct servent *se;

	P("NETDB hstrerror-1 %s", hstrerror(HOST_NOT_FOUND));
	P("NETDB hstrerror-2 %s", hstrerror(TRY_AGAIN));
	P("NETDB hstrerror-3 %s", hstrerror(NO_RECOVERY));
	P("NETDB hstrerror-4 %s", hstrerror(NO_DATA));
	P("NETDB gai_strerror-noname %s", gai_strerror(EAI_NONAME));
	P("NETDB gai_strerror-family %s", gai_strerror(EAI_FAMILY));
	P("NETDB gai_strerror-service %s", gai_strerror(EAI_SERVICE));

	INFO("files hosts=%d services=%d protocols=%d resolv=%d",
	    access("/etc/hosts", R_OK) == 0, access("/etc/services", R_OK) == 0,
	    access("/etc/protocols", R_OK) == 0, access("/etc/resolv.conf", R_OK) == 0);
	pe = getprotobyname("tcp");
	INFO("proto-tcp %s %d", pe ? pe->p_name : "(null)", pe ? pe->p_proto : -1);
	se = getservbyname("http", "tcp");
	INFO("serv-http-tcp %s %d", se ? se->s_name : "(null)",
	    se ? ntohs(se->s_port) : -1);
}

int main(void)
{
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;

	signal(SIGPIPE, SIG_IGN);

	/* getaddrinfo contract */
	gai_case("num4-80", "127.0.0.1", "80", AF_UNSPEC, 0, 0);
	gai_case("num6-http", "::1", "http", AF_UNSPEC, 0, 0);
	gai_case("passive-0", NULL, "0", AF_UNSPEC, SOCK_STREAM, AI_PASSIVE);
	gai_case("num4-noserv", "127.0.0.1", NULL, AF_UNSPEC, SOCK_DGRAM, 0);
	gai_case("num4-80-numeric", "127.0.0.1", "80", AF_INET, SOCK_STREAM,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	gai_case("localhost-numerichost", "localhost", "80", AF_UNSPEC, 0,
	    AI_NUMERICHOST);
	gai_case("bad-service", "127.0.0.1", "nosuchserv", AF_UNSPEC, 0, 0);
	gai_case("v6-family-v4-node", "127.0.0.1", "80", AF_INET6, 0, 0);
	gai_case("seqpacket", "127.0.0.1", "80", AF_UNSPEC, SOCK_SEQPACKET, 0);
	gai_case("v4-family-v6-node", "::1", "80", AF_INET, 0, 0);
	gai_case("zero", "0", "0", AF_INET, 0, 0);
	gai_case("canonname", "127.0.0.1", "80", AF_INET, SOCK_STREAM, AI_CANONNAME);
	gai_case("numericserv-http", "127.0.0.1", "http", AF_INET,
	    SOCK_STREAM, AI_NUMERICSERV);

	/* getnameinfo contract */
	memset(&sin, 0, sizeof sin);
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = htons(80);
	gni_case("v4-80", (struct sockaddr *)&sin, sizeof sin,
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	sin.sin_port = 0;
	gni_case("v4-0", (struct sockaddr *)&sin, sizeof sin,
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	memset(&sin6, 0, sizeof sin6);
	sin6.sin6_family = AF_INET6;
	sin6.sin6_addr = in6addr_loopback;
	sin6.sin6_port = htons(80);
	gni_case("v6-80", (struct sockaddr *)&sin6, sizeof sin6,
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_case("v6-hostlen-1", (struct sockaddr *)&sin6, sizeof sin6,
	    NI_NUMERICHOST | NI_NUMERICSERV, 1, 128);
	gni_case("v6-servlen-1", (struct sockaddr *)&sin6, sizeof sin6,
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 1);
	{
		struct sockaddr sa;

		memset(&sa, 0, sizeof sa);
		sa.sa_family = AF_UNSPEC;
		gni_case("unspec", &sa, sizeof sa, NI_NUMERICHOST | NI_NUMERICSERV,
		    128, 128);
		sa.sa_family = 200;
		gni_case("bad-family", &sa, sizeof sa, 0, 128, 128);
	}

	ifaddrs_dump();
	name_conv();
	sockopts();
	unix_pair();
	tcp_loopback();
	tcp6_loopback();
	udp_loopback();
	netdb_misc();

	P("DONE fail=%d", g_fail);
	return g_fail ? 1 : 0;
}
