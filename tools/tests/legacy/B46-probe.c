/* SPDX-License-Identifier: MPL-2.0
 * B46 differential probe: DNS/mDNS breadth 3 for unmodified macOS binaries.
 * One deterministic line per check; the host golden and the guest output are
 * compared per line by B46-gate. Lines starting with B46-INFO record
 * host-dependent environment and are excluded from the diff.
 *
 * Modes:
 *   (none)          full parity probe
 *   --iface-addrs   print the daemon's current A-record address set for
 *                   <hostname>.local (used by the gate around an interface
 *                   alias add/remove)
 */
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <dns_sd.h>
#include <errno.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <notify.h>
#include <poll.h>
#include <pthread.h>
#include <resolv.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <net/route.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "dnsinfo.h"
#include "dns.h"

static int nchecks;
static char outbuf[262144];
static size_t outlen;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0)
		outlen += (size_t)n < sizeof(outbuf) - outlen ?
		    (size_t)n : sizeof(outbuf) - outlen - 1;
}

static void
line(const char *name, const char *fmt, ...)
{
	va_list ap;
	char tmp[1024];
	emit("B46.%s=", name);
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("%s\n", tmp);
	nchecks++;
}

static void
info(const char *name, const char *fmt, ...)
{
	va_list ap;
	char tmp[1024];
	emit("B46-INFO %s=", name);
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("%s\n", tmp);
}

static long
elapsed_ms(const struct timespec *a, const struct timespec *b)
{
	return (long)((b->tv_sec - a->tv_sec) * 1000 +
	    (b->tv_nsec - a->tv_nsec) / 1000000);
}

/* ---------- getaddrinfo / gethostbyname ---------- */

static int
cmp_str(const void *a, const void *b)
{
	return strcmp(a, b);
}

static int
gai_collect(const struct addrinfo *ai, char addrs[][64], int max)
{
	int n = 0;
	for (; ai != NULL && n < max; ai = ai->ai_next) {
		char buf[64];
		if (ai->ai_family == AF_INET && ai->ai_addrlen >= sizeof(struct sockaddr_in)) {
			const struct sockaddr_in *sin = (const void *)ai->ai_addr;
			char a[INET_ADDRSTRLEN];
			inet_ntop(AF_INET, &sin->sin_addr, a, sizeof a);
			snprintf(buf, sizeof buf, "4:%s/%d", a, ntohs(sin->sin_port));
		} else if (ai->ai_family == AF_INET6 && ai->ai_addrlen >= sizeof(struct sockaddr_in6)) {
			const struct sockaddr_in6 *sin6 = (const void *)ai->ai_addr;
			char a[INET6_ADDRSTRLEN];
			inet_ntop(AF_INET6, &sin6->sin6_addr, a, sizeof a);
			snprintf(buf, sizeof buf, "6:%s/%d", a, ntohs(sin6->sin6_port));
		} else {
			continue;
		}
		int dup = 0;
		for (int i = 0; i < n; i++)
			if (strcmp(addrs[i], buf) == 0)
				dup = 1;
		if (!dup)
			snprintf(addrs[n++], 64, "%s", buf);
	}
	qsort(addrs, (size_t)n, 64, cmp_str);
	return n;
}

static void
gai_fmt(char addrs[][64], int n, char *buf, size_t len)
{
	size_t o = 0;
	buf[0] = 0;
	for (int i = 0; i < n; i++) {
		int r = snprintf(buf + o, len - o, "%s%s", i ? "," : "", addrs[i]);
		if (r < 0 || (size_t)r >= len - o)
			break;
		o += (size_t)r;
	}
}

/* proto=-1 leaves ai_protocol 0. */
static int
check_gai(const char *tag, const char *node, const char *serv, int family,
    int socktype, int proto, int flags)
{
	struct addrinfo hints, *ai = NULL;
	char addrs[32][64], buf[1024];

	memset(&hints, 0, sizeof hints);
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = proto > 0 ? proto : 0;
	hints.ai_flags = flags;
	int rc = getaddrinfo(node, serv, &hints, &ai);
	if (rc == 0) {
		int n = gai_collect(ai, addrs, 32);
		gai_fmt(addrs, n, buf, sizeof buf);
		line(tag, "rc=0 n=%d %s", n, buf);
		if (flags & AI_CANONNAME)
			info("gai.canonname", "%s=%s", tag,
			    ai != NULL && ai->ai_canonname ? ai->ai_canonname : "-");
		freeaddrinfo(ai);
	} else {
		line(tag, "rc=%d", rc);
	}
	return rc;
}

static void
check_gni(const char *tag, const char *addr, int flags, int family,
    int scope, int port)
{
	struct sockaddr_storage ss;
	socklen_t sl;
	char host[NI_MAXHOST] = "", serv[NI_MAXSERV] = "";

	memset(&ss, 0, sizeof ss);
	if (family == AF_INET) {
		struct sockaddr_in *sin = (void *)&ss;
		sin->sin_family = AF_INET;
		sin->sin_len = sizeof *sin;
		sin->sin_port = htons((uint16_t)port);
		inet_pton(AF_INET, addr, &sin->sin_addr);
		sl = sizeof *sin;
	} else {
		struct sockaddr_in6 *sin6 = (void *)&ss;
		sin6->sin6_family = AF_INET6;
		sin6->sin6_len = sizeof *sin6;
		sin6->sin6_port = htons((uint16_t)port);
		sin6->sin6_scope_id = (unsigned)scope;
		inet_pton(AF_INET6, addr, &sin6->sin6_addr);
		sl = sizeof *sin6;
	}
	int rc = getnameinfo((struct sockaddr *)&ss, sl, host, sizeof host,
	    serv, sizeof serv, flags);
	line(tag, "rc=%d host=%s serv=%s", rc, rc == 0 ? host : "-",
	    rc == 0 ? serv : "-");
}

static void
ghbn_common(const char *tag, const char *name, int af)
{
	char addrs[16][64], buf[512];
	int n = 0;

	h_errno = 0;
	struct hostent *he = af == AF_INET ? gethostbyname(name) :
	    gethostbyname2(name, af);
	if (he == NULL) {
		line(tag, "NULL herr=%d", h_errno);
		return;
	}
	for (; he->h_addr_list[n] != NULL && n < 16; n++) {
		char a[INET6_ADDRSTRLEN];
		if (inet_ntop(he->h_addrtype, he->h_addr_list[n], a, sizeof a) == NULL)
			snprintf(a, sizeof a, "?");
		snprintf(addrs[n], 64, "%d:%s", he->h_addrtype == AF_INET ? 4 : 6, a);
	}
	qsort(addrs, (size_t)n, 64, cmp_str);
	gai_fmt(addrs, n, buf, sizeof buf);
	line(tag, "name=%s af=%d n=%d %s", he->h_name, he->h_addrtype, n, buf);
}

/* Bounded lookup: a name miss may wait on mDNSResponder in the guest. */
struct bounded_arg {
	int kind;			/* 0 gai, 1 ghbn */
	const char *name;
};

static void
bounded_child(const struct bounded_arg *arg, int wfd)
{
	char buf[1024];
	if (arg->kind == 0) {
		struct addrinfo hints, *ai = NULL;
		memset(&hints, 0, sizeof hints);
		hints.ai_family = AF_UNSPEC;
		int rc = getaddrinfo(arg->name, NULL, &hints, &ai);
		snprintf(buf, sizeof buf, "rc=%d", rc);
		if (ai)
			freeaddrinfo(ai);
	} else {
		h_errno = 0;
		struct hostent *he = gethostbyname(arg->name);
		snprintf(buf, sizeof buf, "he=%d herr=%d", he != NULL, h_errno);
	}
	if (write(wfd, buf, strlen(buf)) < 0)
		_exit(2);
	_exit(0);
}

static int
run_bounded(int kind, const char *name, int seconds, char *text, size_t len)
{
	int pfd[2];
	pid_t pid;
	time_t end;

	text[0] = 0;
	if (pipe(pfd) != 0)
		return -1;
	pid = fork();
	if (pid < 0) {
		close(pfd[0]);
		close(pfd[1]);
		return -1;
	}
	if (pid == 0) {
		struct bounded_arg arg = { kind, name };
		close(pfd[0]);
		bounded_child(&arg, pfd[1]);
		_exit(0);
	}
	close(pfd[1]);
	end = time(NULL) + seconds;
	for (;;) {
		struct pollfd p = { pfd[0], POLLIN, 0 };
		int pr = poll(&p, 1, 200);
		time_t now = time(NULL);
		if (pr > 0)
			break;
		if (pr == 0 && now >= end) {
			kill(pid, SIGKILL);
			close(pfd[0]);
			waitpid(pid, NULL, 0);
			snprintf(text, len, "timeout");
			return 1;
		}
	}
	ssize_t n = read(pfd[0], text, len - 1);
	if (n < 0)
		n = 0;
	text[n] = 0;
	close(pfd[0]);
	waitpid(pid, NULL, 0);
	return 0;
}

static void
checks_hosts(void)
{
	/* Breadth 3: AI_* flag combinations that stay local (no DNS). */
	check_gai("gai.localhost4", "localhost", NULL, AF_INET, 0, 0, 0);
	check_gai("gai.localhost6", "localhost", NULL, AF_INET6, 0, 0, 0);
	check_gai("gai.localhost.dot4", "localhost.", NULL, AF_INET, 0, 0, 0);
	check_gai("gai.localhost.dot6", "localhost.", NULL, AF_INET6, 0, 0, 0);
	check_gai("gai.localhost.dot.unspec", "localhost.", NULL, AF_UNSPEC, 0, 0, 0);
	check_gai("gai.broadcasthost.dot", "broadcasthost.", NULL, AF_UNSPEC,
	    0, 0, 0);
	check_gai("gai.numhost.numserv", "127.0.0.1", "80", AF_INET,
	    SOCK_STREAM, 0, AI_NUMERICHOST | AI_NUMERICSERV);
	check_gai("gai.numhost.servname", "127.0.0.1", "http", AF_INET,
	    SOCK_STREAM, 0, AI_NUMERICHOST);
	check_gai("gai.numhost.servname.numserv", "127.0.0.1", "http", AF_INET,
	    SOCK_STREAM, 0, AI_NUMERICHOST | AI_NUMERICSERV);
	check_gai("gai.numhost.udp", "127.0.0.1", "domain", AF_INET,
	    SOCK_DGRAM, 0, AI_NUMERICHOST);
	check_gai("gai.numhost.stream.udpproto", "127.0.0.1", "domain", AF_INET,
	    SOCK_STREAM, 0, AI_NUMERICHOST);
	check_gai("gai.v4mapped.only", "127.0.0.1", NULL, AF_INET6, 0, 0,
	    AI_V4MAPPED);
	check_gai("gai.v4mapped.all", "127.0.0.1", NULL, AF_INET6, 0, 0,
	    AI_V4MAPPED | AI_ALL);
	check_gai("gai.v4mapped.v6host", "::1", NULL, AF_INET6, 0, 0,
	    AI_V4MAPPED);
	check_gai("gai.addrconfig.v6loop", "::1", NULL, AF_INET6, 0, 0,
	    AI_ADDRCONFIG);
	check_gai("gai.addrconfig.num", "127.0.0.1", NULL, AF_INET, 0, 0,
	    AI_ADDRCONFIG | AI_NUMERICHOST);
	check_gai("gai.v6.scope.lo0", "fe80::1%lo0", NULL, AF_INET6, 0, 0,
	    AI_NUMERICHOST);
	check_gai("gai.v6.scope.bad", "fe80::1%99999", NULL, AF_INET6, 0, 0,
	    AI_NUMERICHOST);
	check_gai("gai.v6.scope.dgram", "fe80::1%lo0", "80", AF_INET6,
	    SOCK_DGRAM, 0, AI_NUMERICHOST | AI_NUMERICSERV);
	check_gai("gai.canon.num", "127.0.0.1", NULL, AF_INET, 0, 0,
	    AI_CANONNAME | AI_NUMERICHOST);
	check_gai("gai.canon.localhost", "localhost", NULL, AF_INET, 0, 0,
	    AI_CANONNAME);
	check_gai("gai.passive.unspec", NULL, NULL, AF_UNSPEC, 0, 0, AI_PASSIVE);
	check_gai("gai.passive.node", "127.0.0.1", NULL, AF_INET, SOCK_STREAM, 0,
	    AI_PASSIVE | AI_NUMERICHOST);
	check_gai("gai.passive.servname", NULL, "http", AF_INET, SOCK_STREAM, 0,
	    AI_PASSIVE);
	check_gai("gai.socktype.raw", "127.0.0.1", NULL, AF_INET, SOCK_RAW,
	    IPPROTO_ICMP, AI_NUMERICHOST);
	check_gai("gai.socktype.bad", "127.0.0.1", NULL, AF_INET, 12345, 0,
	    AI_NUMERICHOST);
	check_gai("gai.proto.mismatch", "127.0.0.1", "80", AF_INET,
	    SOCK_STREAM, IPPROTO_UDP, AI_NUMERICHOST);
	check_gai("gai.empty.node.serv", "", "80", AF_INET, SOCK_STREAM, 0, 0);
	check_gai("gai.space.node", " ", NULL, AF_UNSPEC, 0, 0, 0);

	/* getnameinfo service names and scoped addresses. */
	check_gni("gni.serv.http", "127.0.0.1", 0, AF_INET, 0, 80);
	check_gni("gni.serv.http.num", "127.0.0.1", NI_NUMERICSERV, AF_INET, 0, 80);
	check_gni("gni.serv.https", "127.0.0.1", 0, AF_INET, 0, 443);
	check_gni("gni.serv.ssh", "127.0.0.1", 0, AF_INET, 0, 22);
	check_gni("gni.serv.exec", "127.0.0.1", 0, AF_INET, 0, 512);
	check_gni("gni.serv.biff.dgram", "127.0.0.1", NI_DGRAM, AF_INET, 0, 512);
	check_gni("gni.serv.zero", "127.0.0.1", 0, AF_INET, 0, 0);
	check_gni("gni.serv.max", "127.0.0.1", 0, AF_INET, 0, 65535);
	check_gni("gni.serv.unknown", "127.0.0.1", 0, AF_INET, 0, 4242);
	check_gni("gni.nofqdn", "127.0.0.1", NI_NOFQDN, AF_INET, 0, 80);
	check_gni("gni.namereqd", "127.0.0.1", NI_NAMEREQD, AF_INET, 0, 80);
	check_gni("gni.namereqd.numhost", "127.0.0.1",
	    NI_NAMEREQD | NI_NUMERICHOST, AF_INET, 0, 80);
	check_gni("gni.v6.scope.lo0", "fe80::1", NI_NUMERICHOST, AF_INET6, 1, 80);
	check_gni("gni.v6.scope.bad", "fe80::1", NI_NUMERICHOST, AF_INET6, 99999, 80);
	check_gni("gni.v6.scope.none", "fe80::1", NI_NUMERICHOST, AF_INET6, 0, 80);
	check_gni("gni.v6.mapped", "::ffff:127.0.0.1", NI_NUMERICHOST, AF_INET6, 0, 80);
	check_gni("gni.v6.global.scope", "2001:db8::1", NI_NUMERICHOST, AF_INET6, 1, 80);
	check_gni("gni.v6.mc.scope", "ff02::fb", NI_NUMERICHOST, AF_INET6, 1, 80);
	check_gni("gni.serv.http.plain", "127.0.0.1", 0, AF_INET, 0, 80);

	ghbn_common("ghbn.localhost.dot", "localhost.", AF_INET);
	ghbn_common("ghbn2.localhost.dot6", "localhost.", AF_INET6);
	ghbn_common("ghbn.broadcasthost.dot", "broadcasthost.", AF_INET);

	/* Bogus names still answer promptly (B43 daemon fix). */
	char text[512];
	struct timespec t0, t1;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	int bounded = run_bounded(0, "no-such-name-b46.invalid", 5, text,
	    sizeof text);
	clock_gettime(CLOCK_MONOTONIC, &t1);
	line("gai.bogus.dns", "%s under2=%d", text,
	    bounded == 0 && elapsed_ms(&t0, &t1) < 2000);
}

/* ---------- local test DNS responder ---------- */

struct reply {
	const char *qname;
	int qtype;
	const char *addr;
	int rcode;
};

static const struct reply replies[] = {
	{ "ok.test", ns_t_a, "192.0.2.7", 0 },
	{ "ok6.test", ns_t_aaaa, "2001:db8::7", 0 },
	{ "s1.test", ns_t_a, "192.0.2.9", 0 },
	{ "nx.test", ns_t_a, NULL, 3 },
	{ "fail.test", ns_t_a, NULL, 2 },
};

static int responder_fd = -1;
static int responder_port;
static pthread_t responder_thread;
static volatile int responder_stop;
static pthread_mutex_t seen_lock = PTHREAD_MUTEX_INITIALIZER;
static char seen[64][128];
static int nseen;

static void
seen_reset(void)
{
	pthread_mutex_lock(&seen_lock);
	nseen = 0;
	pthread_mutex_unlock(&seen_lock);
}

static void
seen_str(char *buf, size_t len)
{
	buf[0] = 0;
	pthread_mutex_lock(&seen_lock);
	for (int i = 0; i < nseen; i++) {
		if (i)
			strncat(buf, ",", len - strlen(buf) - 1);
		strncat(buf, seen[i], len - strlen(buf) - 1);
	}
	pthread_mutex_unlock(&seen_lock);
}

static void *
responder_main(void *arg)
{
	(void)arg;
	unsigned char q[1024], a[1024];
	for (;;) {
		struct sockaddr_in from;
		socklen_t fl = sizeof from;
		ssize_t n = recvfrom(responder_fd, q, sizeof q, 0,
		    (struct sockaddr *)&from, &fl);
		if (responder_stop)
			return NULL;
		if (n < 16)
			continue;
		char name[256] = "?";
		int qtype = 0, qclass = 0;
		ns_msg h;
		if (ns_initparse(q, (int)n, &h) == 0) {
			ns_rr rr;
			if (ns_parserr(&h, ns_s_qd, 0, &rr) == 0) {
				snprintf(name, sizeof name, "%s", ns_rr_name(rr));
				size_t nl = strlen(name);
				if (nl > 1 && name[nl - 1] == '.')
					name[nl - 1] = 0;
				qtype = ns_rr_type(rr);
				qclass = ns_rr_class(rr);
			}
		}
		const struct reply *r = NULL;
		for (size_t i = 0; i < sizeof replies / sizeof replies[0]; i++) {
			if (replies[i].qtype == qtype &&
			    strcmp(replies[i].qname, name) == 0) {
				r = &replies[i];
				break;
			}
		}
		int rcode = r ? r->rcode : 3;
		int have_addr = r && r->addr != NULL;
		pthread_mutex_lock(&seen_lock);
		if (nseen < 64)
			snprintf(seen[nseen++], sizeof seen[0], "%s/%d", name,
			    qtype);
		pthread_mutex_unlock(&seen_lock);
		memcpy(a, q, 12);
		a[2] = 0x81;
		a[3] = (unsigned char)(0x80 | rcode);
		a[4] = 0; a[5] = 1;
		a[6] = 0; a[7] = have_addr ? 1 : 0;
		a[8] = 0; a[9] = 0;
		a[10] = 0; a[11] = 0;
		size_t qlen = 12;
		while (qlen < (size_t)n && q[qlen] != 0)
			qlen += q[qlen] + 1;
		qlen += 1 + 4;
		if (qlen > (size_t)n)
			qlen = (size_t)n;
		memcpy(a + 12, q + 12, qlen - 12);
		size_t alen = qlen;
		if (have_addr) {
			unsigned char rdata[16];
			int rdlen = 4;
			if (qtype == ns_t_aaaa) {
				rdlen = 16;
				inet_pton(AF_INET6, r->addr, rdata);
			} else {
				inet_pton(AF_INET, r->addr, rdata);
			}
			a[alen++] = 0xc0; a[alen++] = 0x0c;
			a[alen++] = (unsigned char)(qtype >> 8);
			a[alen++] = (unsigned char)qtype;
			a[alen++] = (unsigned char)(qclass >> 8);
			a[alen++] = (unsigned char)qclass;
			a[alen++] = 0; a[alen++] = 0; a[alen++] = 0;
			a[alen++] = 60;
			a[alen++] = 0; a[alen++] = (unsigned char)rdlen;
			memcpy(a + alen, rdata, (size_t)rdlen);
			alen += (size_t)rdlen;
		}
		sendto(responder_fd, a, alen, 0, (struct sockaddr *)&from, fl);
	}
}

static int
responder_start(void)
{
	responder_stop = 0;
	responder_fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (responder_fd < 0)
		return -1;
	struct sockaddr_in sin;
	memset(&sin, 0, sizeof sin);
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(responder_fd, (struct sockaddr *)&sin, sizeof sin) < 0)
		return -1;
	socklen_t sl = sizeof sin;
	if (getsockname(responder_fd, (struct sockaddr *)&sin, &sl) < 0)
		return -1;
	responder_port = ntohs(sin.sin_port);
	if (pthread_create(&responder_thread, NULL, responder_main, NULL) != 0)
		return -1;
	return responder_port;
}

static void
responder_finish(void)
{
	responder_stop = 1;
	struct sockaddr_in sin;
	memset(&sin, 0, sizeof sin);
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = htons((uint16_t)responder_port);
	sendto(responder_fd, "x", 1, 0, (struct sockaddr *)&sin, sizeof sin);
	pthread_join(responder_thread, NULL);
	close(responder_fd);
	responder_fd = -1;
}

static void
set_one_server(struct __res_state *st, int port)
{
	union res_sockaddr_union u;
	memset(&u, 0, sizeof u);
	u.sin.sin_family = AF_INET;
	u.sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	u.sin.sin_port = htons((uint16_t)port);
	res_setservers(st, &u, 1);
}

static void
state_free(struct __res_state *st)
{
	res_nclose(st);
	if (st->_u._ext.ext)
		free(st->_u._ext.ext);
	memset(st, 0, sizeof *st);
}

/* ---------- resolver state and queries ---------- */

static void
answer_summary(const char *tag, const unsigned char *ans, int n, int herr)
{
	ns_msg h;
	if (n <= 0 || ns_initparse(ans, n, &h) != 0) {
		line(tag, "rc=%d herr=%d", n, herr);
		return;
	}
	char buf[512];
	int o = snprintf(buf, sizeof buf, "rc=%d rcode=%d an=%d herr=%d",
	    n, ns_msg_getflag(h, ns_f_rcode), ns_msg_count(h, ns_s_an), herr);
	for (int i = 0; i < ns_msg_count(h, ns_s_an) && o < (int)sizeof buf; i++) {
		ns_rr rr;
		if (ns_parserr(&h, ns_s_an, i, &rr) != 0)
			continue;
		if (ns_rr_type(rr) == ns_t_a && ns_rr_rdlen(rr) == 4) {
			struct in_addr in;
			memcpy(&in, ns_rr_rdata(rr), 4);
			o += snprintf(buf + o, sizeof buf - (size_t)o, " a%d=%s",
			    i, inet_ntoa(in));
		} else {
			o += snprintf(buf + o, sizeof buf - (size_t)o,
			    " a%d=type%d/len%d", i, ns_rr_type(rr),
			    ns_rr_rdlen(rr));
		}
	}
	line(tag, "%s", buf);
}

static void
search_case(const char *tag, int ndots, const char *name, int search)
{
	struct __res_state st;
	unsigned char ans[2048];
	char seenbuf[2048];

	memset(&st, 0, sizeof st);
	res_ninit(&st);
	set_one_server(&st, responder_port);
	st.ndots = ndots;
	st.dnsrch[0] = (char *)"s1.test";
	st.dnsrch[1] = (char *)"s2.test";
	st.dnsrch[2] = NULL;
	if (search)
		st.options |= RES_DNSRCH;
	else
		st.options &= ~RES_DNSRCH;
	seen_reset();
	st.res_h_errno = 0;
	int n = res_nsearch(&st, name, ns_c_in, ns_t_a, ans, sizeof ans);
	seen_str(seenbuf, sizeof seenbuf);
	line(tag, "ok=%d herr=%d seen=%s", n > 0, st.res_h_errno, seenbuf);
	state_free(&st);
}

static void
checks_res(void)
{
	line("res.init", "%d", res_init());

	int port = responder_start();
	line("res.responder", "ok=%d", port > 0 ? 1 : 0);
	if (port <= 0)
		return;

	/* RES_OPTIONS applies only on the resolv.conf path; with dnsinfo the
	 * state comes from dnsinfo instead. Record both shapes and check that
	 * whichever path ran is internally consistent. */
	dns_config_t *cfg = dns_configuration_copy();
	int have_dnsinfo = cfg != NULL && cfg->n_resolver > 0;
	if (cfg != NULL)
		dns_configuration_free(cfg);

	struct __res_state base;
	memset(&base, 0, sizeof base);
	res_ninit(&base);
	int base_ndots = base.ndots, base_retrans = base.retrans,
	    base_retry = base.retry, base_rotate = !!(base.options & RES_ROTATE);

	const char *envs[] = {
		"ndots:3 timeout:7 attempts:5 rotate",
		"ndots:0",
		"ndots:99 timeout:99 attempts:99",
		"inet6 edns0 no-check-names no_tld_query",
	};
	for (size_t i = 0; i < sizeof envs / sizeof envs[0]; i++) {
		setenv("RES_OPTIONS", envs[i], 1);
		struct __res_state st;
		memset(&st, 0, sizeof st);
		int r = res_ninit(&st);
		char tag[32];
		snprintf(tag, sizeof tag, "res.env%d", (int)i);
		info(tag, "init=%d ndots=%d retrans=%d retry=%d rotate=%d inet6=%d edns0=%d nocheck=%d notld=%d",
		    r, st.ndots, st.retrans, st.retry, !!(st.options & RES_ROTATE),
		    !!(st.options & RES_USE_INET6),
		    !!(st.options & RES_USE_EDNS0),
		    !!(st.options & RES_NOCHECKNAME),
		    !!(st.options & RES_NOTLDQUERY));
		unsetenv("RES_OPTIONS");
		int changed = st.ndots != base_ndots || st.retrans != base_retrans ||
		    st.retry != base_retry ||
		    !!(st.options & RES_ROTATE) != base_rotate;
		/* dnsinfo path: RES_OPTIONS is ignored; file path: applied. */
		info("res.env.applied", "dnsinfo=%d changed=%d consistent=%d",
		    have_dnsinfo, changed,
		    changed ? !have_dnsinfo : 1);
		state_free(&st);
	}

	/* ndots / search-order matrix through the local responder. */
	for (int ndots = 0; ndots <= 3; ndots++) {
		static const char *const names[] = { "a", "a.b", "a.b.c", "a.b." };
		for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
			char tag[48];
			snprintf(tag, sizeof tag, "res.search.n%d.%s", ndots,
			    names[i]);
			/* ':' keeps the tag line-shaped */
			for (char *p = tag; *p; p++)
				if (*p == '.')
					*p = '_';
			search_case(tag, ndots, names[i], 1);
		}
	}
	search_case("res.search.nosrch", 1, "a.b", 0);
	{
		struct __res_state st;
		unsigned char ans[2048];
		memset(&st, 0, sizeof st);
		res_ninit(&st);
		set_one_server(&st, port);
		st.dnsrch[0] = NULL;
		seen_reset();
		st.res_h_errno = 0;
		int n = res_nsearch(&st, "a.b", ns_c_in, ns_t_a, ans, sizeof ans);
		char seenbuf[1024];
		seen_str(seenbuf, sizeof seenbuf);
		line("res.search.empty", "ok=%d herr=%d seen=%s", n > 0,
		    st.res_h_errno, seenbuf);
		state_free(&st);
	}

	struct __res_state st;
	memset(&st, 0, sizeof st);
	res_ninit(&st);
	set_one_server(&st, port);

	unsigned char ans[2048];
	st.res_h_errno = 0;
	int n = res_nquery(&st, "ok.test", ns_c_in, ns_t_a, ans, sizeof ans);
	answer_summary("res.a.ok", ans, n, st.res_h_errno);

	st.res_h_errno = 0;
	n = res_nquery(&st, "ok6.test", ns_c_in, ns_t_aaaa, ans, sizeof ans);
	answer_summary("res.aaaa.ok6", ans, n, st.res_h_errno);

	st.res_h_errno = 0;
	n = res_nquery(&st, "nx.test", ns_c_in, ns_t_a, ans, sizeof ans);
	answer_summary("res.nx", ans, n, st.res_h_errno);

	st.res_h_errno = 0;
	n = res_nquery(&st, "fail.test", ns_c_in, ns_t_a, ans, sizeof ans);
	answer_summary("res.servfail", ans, n, st.res_h_errno);

	/* IPv6 server round trip. */
	union res_sockaddr_union sv[2], got[4];
	memset(sv, 0, sizeof sv);
	sv[0].sin6.sin6_len = sizeof(struct sockaddr_in6);
	sv[0].sin6.sin6_family = AF_INET6;
	sv[0].sin6.sin6_addr = in6addr_loopback;
	sv[0].sin6.sin6_port = htons(5302);
	sv[1].sin.sin_len = sizeof(struct sockaddr_in);
	sv[1].sin.sin_family = AF_INET;
	sv[1].sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sv[1].sin.sin_port = htons(5303);
	res_setservers(&st, sv, 2);
	memset(got, 0, sizeof got);
	int ns = res_getservers(&st, got, 4);
	line("res.servers.v6", "n=%d f0=%d p0=%d f1=%d p1=%d", ns,
	    ns > 0 ? got[0].sin6.sin6_family : -1,
	    ns > 0 ? ntohs(got[0].sin6.sin6_port) : -1,
	    ns > 1 ? got[1].sin.sin_family : -1,
	    ns > 1 ? ntohs(got[1].sin.sin_port) : -1);
	set_one_server(&st, port);

	/* Query builder edge cases. */
	unsigned char q[2048];
	int qlen = res_nmkquery(&st, ns_o_query, "ok.test", ns_c_in, ns_t_a,
	    NULL, 0, NULL, q, sizeof q);
	line("res.mkquery", "len_gt12=%d", qlen > 12);
	int nlen = res_nmkquery(&st, ns_o_notify, "ok.test", ns_c_in, ns_t_a,
	    NULL, 0, NULL, q, sizeof q);
	line("res.mkquery.notify", "positive=%d", nlen > 12);
	int ulen = res_nmkquery(&st, ns_o_update, "ok.test", ns_c_in, ns_t_a,
	    NULL, 0, NULL, q, sizeof q);
	line("res.mkquery.update", "%d", ulen);

	char longname[300];
	memset(longname, 'a', 64);
	longname[64] = '.';
	strcpy(longname + 65, "invalid");
	qlen = res_nmkquery(&st, ns_o_query, longname, ns_c_in, ns_t_a, NULL,
	    0, NULL, q, sizeof q);
	line("res.mkquery.long", "%d", qlen);

	qlen = res_nmkquery(&st, ns_o_query, "ok.test", ns_c_in, ns_t_a,
	    NULL, 0, NULL, q, sizeof q);
	int olen = res_nopt(&st, qlen, q, sizeof q, 4096);
	line("res.nopt", "grew=%d", olen > qlen);
	unsigned char small[16];
	int slen = res_nopt(&st, qlen, small, sizeof small, 4096);
	line("res.nopt.small", "%d", slen);

	/* compress / expand / skip */
	unsigned char dn[256];
	char expand[256] = "";
	int dl = dn_comp("ok.test", dn, sizeof dn, NULL, NULL);
	int de = dl > 0 ? dn_expand(dn, dn + dl, dn, expand, sizeof expand) : -1;
	int ds = dl > 0 ? dn_skipname(dn, dn + dl) : -1;
	line("res.dn", "comp=%d expand=%d skip=%d name=%s", dl, de, ds, expand);

	unsigned char pkt[256];
	memset(pkt, 0, 12);
	memcpy(pkt + 12, dn, (size_t)dl);
	pkt[12 + dl] = 0xc0;
	pkt[12 + dl + 1] = 0x0c;
	const unsigned char *pp = pkt + 12 + dl;
	int us = ns_name_uncompress(pkt, pkt + 12 + dl + 2, pp, expand,
	    sizeof expand);
	line("res.uncompress.ptr", "rc=%d name=%s", us, expand);
	pp = pkt + 12;
	int sk = ns_name_skip(&pp, pkt + 12 + dl + 2);
	line("res.name_skip", "rc=%d advanced=%d", sk, pp == pkt + 12 + dl);

	/* nameinquery / queriesmatch */
	qlen = res_nmkquery(&st, ns_o_query, "ok.test", ns_c_in, ns_t_a,
	    NULL, 0, NULL, q, sizeof q);
	line("res.nameinquery.hit", "%d",
	    res_nameinquery("ok.test", ns_c_in, ns_t_a, q, q + qlen));
	line("res.nameinquery.miss", "%d",
	    res_nameinquery("no.test", ns_c_in, ns_t_a, q, q + qlen));
	unsigned char q2[2048];
	int q2len = res_nmkquery(&st, ns_o_query, "ok.test", ns_c_in, ns_t_a,
	    NULL, 0, NULL, q2, sizeof q2);
	line("res.queriesmatch.same", "%d",
	    res_queriesmatch(q, q + qlen, q2, q2 + q2len));
	q2len = res_nmkquery(&st, ns_o_query, "no.test", ns_c_in, ns_t_a,
	    NULL, 0, NULL, q2, sizeof q2);
	line("res.queriesmatch.diff", "%d",
	    res_queriesmatch(q, q + qlen, q2, q2 + q2len));

	/* isourserver against a manually filled nsaddr_list */
	struct sockaddr_in sin;
	memset(&sin, 0, sizeof sin);
	sin.sin_len = sizeof sin;
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	sin.sin_port = htons(5304);
	st.nscount = 1;
	st.nsaddr_list[0] = sin;
	line("res.isourserver.hit", "%d", res_nisourserver(&st, &sin));
	sin.sin_port = htons(5305);
	line("res.isourserver.miss", "%d", res_nisourserver(&st, &sin));
	set_one_server(&st, port);

	/* hostalias */
	{
		char path[] = "/tmp/B46-hostalias.XXXXXX";
		int fd = mkstemp(path);
		if (fd >= 0) {
			char tmpl[128];
			int tl = snprintf(tmpl, sizeof tmpl, "myalias ok.test\n");
			if (write(fd, tmpl, (size_t)tl) < 0) { /* ignore */ }
			close(fd);
			setenv("HOSTALIASES", path, 1);
			char alias[256] = "";
			const char *r = res_hostalias(&st, "myalias", alias,
			    sizeof alias);
			line("res.hostalias.hit", "%s", r ? r : "-");
			r = res_hostalias(&st, "noalias", alias, sizeof alias);
			line("res.hostalias.miss", "%s", r ? r : "-");
			unsetenv("HOSTALIASES");
			unlink(path);
		} else {
			line("res.hostalias.hit", "mkstemp-fail");
			line("res.hostalias.miss", "mkstemp-fail");
		}
	}

	/* pure name predicates */
	{
		static const char *const names[] = {
			"", ".", "a", "a.b", "a..b", "-a", "a-", "a_b",
			"1.2.3.4", "a b", "A.B.", "a\\032b",
		};
		char buf[512];
		int o = 0;
		for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
			o += snprintf(buf + o, sizeof buf - (size_t)o,
			    "%s%d%d%d%d", i ? ";" : "", res_hnok(names[i]),
			    res_dnok(names[i]), res_mailok(names[i]),
			    res_ownok(names[i]));
		line("res.namepred", "%s", buf);
	}

	int succ = 0;
	line("res.nametoclass", "%d",
	    res_nametoclass("IN", &succ));
	line("res.nametoclass.bad", "%d", res_nametoclass("XX", &succ));
	line("res.nametotype", "%d", res_nametotype("A", &succ));
	line("res.nametotype.bad", "%d", res_nametotype("ZZ", &succ));
	line("res.randomid", "highzero=%d", (res_randomid() & ~0xffff) == 0);

	state_free(&st);
	state_free(&base);
	responder_finish();
}

/* ---------- dnsinfo / dns_open / notify ---------- */

static void
checks_dnsinfo(void)
{
	dns_config_t *cfg = dns_configuration_copy();
	if (cfg == NULL) {
		info("dnsinfo.copy", "NULL");
	} else {
		info("dnsinfo.copy", "n_resolver_gt0=%d", cfg->n_resolver > 0);
		if (cfg->n_resolver > 0 && cfg->resolver[0] != NULL) {
			dns_resolver_t *r = cfg->resolver[0];
			info("dnsinfo.res0", "n_nameserver=%d n_search=%d timeout=%d order=%d",
			    r->n_nameserver, r->n_search, r->timeout,
			    r->search_order);
		}
		dns_configuration_free(cfg);
	}

	const char *k1 = dns_configuration_notify_key();
	const char *k2 = dns_configuration_notify_key();
	line("dnsinfo.notify.key", "%s", k1 ? k1 : "-");
	line("dnsinfo.notify.stable", "%d",
	    k1 != NULL && k2 != NULL && strcmp(k1, k2) == 0);
	int token = -1;
	int nr = k1 ? notify_register_check(k1, &token) : -1;
	line("dnsinfo.notify.register", "rc=%d token=%d", nr,
	    nr == NOTIFY_STATUS_OK && token >= 0);
	if (nr == NOTIFY_STATUS_OK && token >= 0) {
		uint64_t state = 0;
		int gr = notify_get_state(token, &state);
		info("dnsinfo.notify.state", "rc=%d state=%llu", gr,
		    (unsigned long long)state);
		notify_cancel(token);
	}

	dns_handle_t d = dns_open(NULL);
	line("dns.open", "%d", d != NULL);
	if (d != NULL) {
		uint32_t n = dns_search_list_count(d);
		info("dns.search_count", "%u", n);
		for (uint32_t i = 0; i < n && i < 8; i++) {
			char *dom = dns_search_list_domain(d, i);
			info("dns.search_domain", "%s", dom ? dom : "-");
		}
		dns_free(d);
	}
}

/* ---------- mDNSResponder daemon (dns_sd) ---------- */

struct ds_addrs {
	int err;
	int n;
	char addr[16][64];
	int ifindex[16];
};

static void DNSSD_API
ds_a_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
    DNSServiceErrorType err, const char *fullname, uint16_t rrtype,
    uint16_t rrclass, uint16_t rdlen, const void *rdata, uint32_t ttl,
    void *ctx)
{
	struct ds_addrs *r = ctx;
	(void)ref; (void)fullname; (void)rrclass; (void)ttl;
	(void)ifindex;
	if (err != kDNSServiceErr_NoError) {
		r->err = err;
		return;
	}
	if (rrtype != kDNSServiceType_A || rdlen != 4)
		return;
	struct in_addr a;
	memcpy(&a, rdata, 4);
	char s[INET_ADDRSTRLEN];
	inet_ntop(AF_INET, &a, s, sizeof s);
	if (flags & kDNSServiceFlagsAdd) {
		int dup = 0;
		for (int i = 0; i < r->n; i++)
			if (strcmp(r->addr[i], s) == 0)
				dup = 1;
		if (!dup && r->n < 16) {
			snprintf(r->addr[r->n], sizeof r->addr[0], "%s", s);
			r->ifindex[r->n] = (int)ifindex;
			r->n++;
		}
	} else {
		for (int i = 0; i < r->n; i++) {
			if (strcmp(r->addr[i], s) == 0) {
				memmove(r->addr[i], r->addr[r->n - 1],
				    sizeof r->addr[0]);
				r->ifindex[i] = r->ifindex[r->n - 1];
				r->n--;
				break;
			}
		}
	}
}

static void
hostname_label(char *buf, size_t len)
{
	char hn[256] = "";
	gethostname(hn, sizeof hn - 1);
	size_t l = strlen(hn);
	if (l > 6 && strcmp(hn + l - 6, ".local") == 0)
		hn[l - 6] = 0;
	for (size_t i = 0; hn[i] && i + 1 < len; i++)
		buf[i] = (hn[i] == ' ' || hn[i] == '.') ? '-' : hn[i];
	snprintf(buf, len, "%s", hn);
}

/* The daemon registers its own host label; gethostname() at probe time may
 * differ from it (init sets the name after launchd starts the daemon), so
 * try the plausible labels and let the answering one identify itself. */
static int
hostname_candidates(char list[][300], int max)
{
	char lab[256];
	int n = 0;

	hostname_label(lab, sizeof lab);
	if (lab[0])
		snprintf(list[n++], 300, "%s.local.", lab);
	snprintf(list[n++], 300, "localhost.local.");
	snprintf(list[n++], 300, "ravynOS.local.");
	snprintf(list[n++], 300, "Computer.local.");
	return n;
}

/* Wait up to ms for the callback to satisfy done(). */
static void
ds_wait(DNSServiceRef ref, int ms, int (*done)(void *), void *ctx)
{
	int fd = DNSServiceRefSockFD(ref);
	struct timespec t0, t1;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (;;) {
		if (done(ctx))
			return;
		struct pollfd p = { fd, POLLIN, 0 };
		int pr = poll(&p, 1, 100);
		if (pr > 0)
			DNSServiceProcessResult(ref);
		clock_gettime(CLOCK_MONOTONIC, &t1);
		if (elapsed_ms(&t0, &t1) >= ms)
			return;
	}
}

static int
ds_a_done(void *ctx)
{
	struct ds_addrs *r = ctx;
	return r->n > 0 || r->err != 0;
}

static void
daemon_a_query_name(const char *qname, int ms, struct ds_addrs *r)
{
	memset(r, 0, sizeof *r);
	DNSServiceRef ref = NULL;
	DNSServiceErrorType err = DNSServiceQueryRecord(&ref, 0, 0, qname,
	    kDNSServiceType_A, kDNSServiceClass_IN, ds_a_cb, r);
	if (err != kDNSServiceErr_NoError) {
		r->err = err;
		return;
	}
	ds_wait(ref, ms, ds_a_done, r);
	DNSServiceRefDeallocate(ref);
}

static void
daemon_a_query_all(struct ds_addrs *out)
{
	char names[8][300];
	int n = hostname_candidates(names, 8);

	memset(out, 0, sizeof *out);
	for (int i = 0; i < n; i++) {
		struct ds_addrs r;
		daemon_a_query_name(names[i], 500, &r);
		if (r.err != 0)
			out->err = r.err;
		for (int j = 0; j < r.n && out->n < 16; j++) {
			int dup = 0;
			for (int k = 0; k < out->n; k++)
				if (strcmp(out->addr[k], r.addr[j]) == 0 &&
				    out->ifindex[k] == r.ifindex[j])
					dup = 1;
			if (!dup) {
				snprintf(out->addr[out->n], 64, "%s",
				    r.addr[j]);
				out->ifindex[out->n] = r.ifindex[j];
				out->n++;
			}
		}
	}
	for (int i = 1; i < out->n; i++) {
		char ta[64];
		int ti = out->ifindex[i];
		int j = i - 1;
		strcpy(ta, out->addr[i]);
		while (j >= 0 && (strcmp(out->addr[j], ta) > 0 ||
		    (strcmp(out->addr[j], ta) == 0 && out->ifindex[j] > ti))) {
			strcpy(out->addr[j + 1], out->addr[j]);
			out->ifindex[j + 1] = out->ifindex[j];
			j--;
		}
		strcpy(out->addr[j + 1], ta);
		out->ifindex[j + 1] = ti;
	}
}

struct ds_reg {
	int err;
	char name[128];
	int found;
};

static void DNSSD_API
ds_reg_cb(DNSServiceRef ref, DNSServiceFlags flags, DNSServiceErrorType err,
    const char *name, const char *regtype, const char *domain, void *ctx)
{
	struct ds_reg *r = ctx;
	(void)ref; (void)flags; (void)regtype; (void)domain;
	if (err != kDNSServiceErr_NoError)
		r->err = err;
	if (name != NULL)
		snprintf(r->name, sizeof r->name, "%s", name);
}

static void DNSSD_API
ds_browse_cb(DNSServiceRef ref, DNSServiceFlags flags, uint32_t ifindex,
    DNSServiceErrorType err, const char *serviceName, const char *regtype,
    const char *replyDomain, void *ctx)
{
	struct ds_reg *r = ctx;
	(void)ref; (void)ifindex; (void)serviceName; (void)regtype;
	(void)replyDomain;
	if (err != kDNSServiceErr_NoError) {
		r->err = err;
		return;
	}
	if (flags & kDNSServiceFlagsAdd)
		r->found++;
}

static int
ds_reg_done(void *ctx)
{
	struct ds_reg *r = ctx;
	return r->err != 0 || r->name[0] != 0;
}

static int
ds_browse_done(void *ctx)
{
	struct ds_reg *r = ctx;
	return r->err != 0 || r->found > 0;
}

static void
checks_daemon(void)
{
	struct ds_addrs a;
	daemon_a_query_all(&a);
	line("ds.a.err", "%d", a.err == 0);
	info("ds.a.answers", "%d", a.n > 0);
	if (a.n > 0) {
		char buf[512] = "";
		for (int i = 0; i < a.n; i++) {
			char t[96];
			snprintf(t, sizeof t, "%s%s@%d", i ? "," : "",
			    a.addr[i], a.ifindex[i]);
			strncat(buf, t, sizeof buf - strlen(buf) - 1);
		}
		info("ds.a.addrs", "%s", buf);
	}

	struct ds_reg reg;
	memset(&reg, 0, sizeof reg);
	DNSServiceRef ref = NULL;
	DNSServiceErrorType err = DNSServiceRegister(&ref, 0, 0, "B46Check",
	    "_b46check._udp", NULL, NULL, htons(9), 0, NULL, ds_reg_cb, &reg);
	if (err == kDNSServiceErr_NoError)
		ds_wait(ref, 2000, ds_reg_done, &reg);
	line("ds.reg", "err0=%d named=%d", err == kDNSServiceErr_NoError,
	    reg.name[0] != 0);
	info("ds.reg.name", "%s", reg.name);

	struct ds_reg br;
	memset(&br, 0, sizeof br);
	DNSServiceRef bref = NULL;
	DNSServiceErrorType berr = DNSServiceBrowse(&bref, 0, 0,
	    "_b46check._udp", NULL, ds_browse_cb, &br);
	if (berr == kDNSServiceErr_NoError)
		ds_wait(bref, 3000, ds_browse_done, &br);
	line("ds.browse", "err0=%d found=%d", berr == kDNSServiceErr_NoError,
	    br.found > 0);
	if (bref != NULL)
		DNSServiceRefDeallocate(bref);
	if (ref != NULL)
		DNSServiceRefDeallocate(ref);
}

static int
route_watch_mode(int ms)
{
	int fd = socket(AF_ROUTE, SOCK_RAW, 0);
	struct timespec t0, t1;
	char buf[1024];
	int nmsg = 0;

	if (fd < 0) {
		printf("route=open-fail\n");
		return 1;
	}
	printf("route=ready\n");
	fflush(stdout);
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (;;) {
		struct pollfd p = { fd, POLLIN, 0 };
		int pr = poll(&p, 1, 500);
		if (pr > 0) {
			ssize_t n = read(fd, buf, sizeof buf);
			if (n >= 4) {
				unsigned type = (unsigned char)buf[3];
				int len = ((unsigned char)buf[0] << 8) |
				    (unsigned char)buf[1];
				printf("route%d=%u@%d", nmsg, type, len);
				nmsg++;
				printf("%s", nmsg < 16 ? "," : "\n");
			}
		}
		clock_gettime(CLOCK_MONOTONIC, &t1);
		if (elapsed_ms(&t0, &t1) >= ms)
			break;
	}
	close(fd);
	printf("routeN=%d\n", nmsg);
	return 0;
}

static int
iface_addrs_mode(void)
{
	struct ds_addrs a;
	char buf[512] = "";
	const char *ifn = getenv("B46_IFACE");
	unsigned want = ifn ? if_nametoindex(ifn) : 0;
	int printed = 0;

	daemon_a_query_all(&a);
	for (int i = 0; i < a.n; i++) {
		if (want != 0 && (unsigned)a.ifindex[i] != want)
			continue;
		char t[96];
		snprintf(t, sizeof t, "%s%s@%d", printed ? "," : "",
		    a.addr[i], a.ifindex[i]);
		strncat(buf, t, sizeof buf - strlen(buf) - 1);
		printed++;
	}
	printf("addrs=%s\n", buf);
	return 0;
}

int
main(int argc, char **argv)
{
	if (argc > 1 && strcmp(argv[1], "--iface-addrs") == 0)
		return iface_addrs_mode();
	if (argc > 2 && strcmp(argv[1], "--route-watch") == 0)
		return route_watch_mode(atoi(argv[2]));
	checks_hosts();
	checks_res();
	checks_dnsinfo();
	checks_daemon();
	fwrite(outbuf, 1, outlen, stdout);
	return 0;
}
