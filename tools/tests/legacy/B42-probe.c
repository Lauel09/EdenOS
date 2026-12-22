/* SPDX-License-Identifier: MPL-2.0
 * B42 differential probe: DNS resolver breadth for unmodified macOS
 * binaries. One deterministic line per check; the host golden and the guest
 * output are compared per line by B42-gate. Lines starting with B42-INFO
 * record host-dependent environment and are excluded from the diff.
 */
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <dlfcn.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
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
#include <sys/wait.h>
#include <unistd.h>

#include "dnsinfo.h"
#include "dns.h"
#include "B42-syms.h"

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
	emit("B42.%s=", name);
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("%s\n", tmp);
	nchecks++;
}

static void
b(const char *name, bool v)
{
	line(name, "%d", v ? 1 : 0);
}

static void
info(const char *name, const char *fmt, ...)
{
	va_list ap;
	char tmp[1024];
	emit("B42-INFO %s=", name);
	va_start(ap, fmt);
	vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	emit("%s\n", tmp);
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
			snprintf(buf, sizeof buf, "4:%s", a);
		} else if (ai->ai_family == AF_INET6 && ai->ai_addrlen >= sizeof(struct sockaddr_in6)) {
			const struct sockaddr_in6 *sin6 = (const void *)ai->ai_addr;
			char a[INET6_ADDRSTRLEN];
			inet_ntop(AF_INET6, &sin6->sin6_addr, a, sizeof a);
			snprintf(buf, sizeof buf, "6:%s", a);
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

static void
check_gai(const char *tag, const char *node, const char *serv, int family,
    int socktype, int proto, int flags)
{
	struct addrinfo hints, *ai = NULL;
	char addrs[32][64], buf[1024];

	memset(&hints, 0, sizeof hints);
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = proto;
	hints.ai_flags = flags;
	int rc = getaddrinfo(node, serv, &hints, &ai);
	if (rc == 0) {
		int n = gai_collect(ai, addrs, 32);
		gai_fmt(addrs, n, buf, sizeof buf);
		line(tag, "rc=0 n=%d %s", n, buf);
		freeaddrinfo(ai);
	} else {
		line(tag, "rc=%d", rc);
	}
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
	line(tag, "name=%s af=%d len=%d n=%d %s", he->h_name, he->h_addrtype,
	    he->h_length, n, buf);
}

static void
ghba_check(const char *tag, const char *text, int af)
{
	char addrs[16][64], buf[512];
	int n = 0;

	h_errno = 0;
	unsigned char raw[16];
	if (inet_pton(af, text, raw) != 1) {
		line(tag, "bad-input");
		return;
	}
	struct hostent *he = gethostbyaddr(raw, af == AF_INET ? 4 : 16, af);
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
	line(tag, "name=%s n=%d %s", he->h_name, n, buf);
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
	size_t o = 0;
	if (arg->kind == 0) {
		struct addrinfo hints, *ai = NULL;
		memset(&hints, 0, sizeof hints);
		hints.ai_family = AF_UNSPEC;
		int rc = getaddrinfo(arg->name, NULL, &hints, &ai);
		snprintf(buf, sizeof buf, "rc=%d", rc);
		if (ai)
			freeaddrinfo(ai);
	} else if (arg->kind == 1) {
		h_errno = 0;
		struct hostent *he = gethostbyname(arg->name);
		snprintf(buf, sizeof buf, "he=%d herr=%d", he != NULL, h_errno);
	} else {
		dns_handle_t d = dns_open(NULL);
		o += (size_t)snprintf(buf + o, sizeof buf - o, "open_null=%d\n",
		    d != NULL);
		if (d != NULL) {
			int n = dns_search_list_count(d);
			o += (size_t)snprintf(buf + o, sizeof buf - o,
			    "search_list_count=%d\n", n);
			dns_free(d);
			o += (size_t)snprintf(buf + o, sizeof buf - o, "free=1\n");
		} else {
			o += (size_t)snprintf(buf + o, sizeof buf - o, "free=0\n");
		}
		dns_handle_t m = dns_open("*MDNS*");
		o += (size_t)snprintf(buf + o, sizeof buf - o, "open_mdns=%d\n",
		    m != NULL);
		if (m != NULL)
			dns_free(m);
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
	check_gai("gai.literal4", "127.0.0.1", NULL, AF_UNSPEC, 0, 0, 0);
	check_gai("gai.literal4.num", "127.0.0.1", NULL, AF_INET, 0, 0, AI_NUMERICHOST);
	check_gai("gai.literal6", "::1", NULL, AF_UNSPEC, 0, 0, 0);
	check_gai("gai.literal6.num6", "::1", NULL, AF_INET6, 0, 0, AI_NUMERICHOST);
	check_gai("gai.literal4.as6", "127.0.0.1", NULL, AF_INET6, 0, 0, 0);
	check_gai("gai.literal4.v4mapped", "127.0.0.1", NULL, AF_INET6, 0, 0, AI_V4MAPPED);
	check_gai("gai.localhost.unspec", "localhost", NULL, AF_UNSPEC, 0, 0, 0);
	check_gai("gai.localhost4", "localhost", NULL, AF_INET, 0, 0, 0);
	check_gai("gai.localhost6", "localhost", NULL, AF_INET6, 0, 0, 0);
	check_gai("gai.hosts.broadcasthost", "broadcasthost", NULL, AF_UNSPEC, 0, 0, 0);
	check_gai("gai.bad.numeric", "999.1.1.1", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST);
	check_gai("gai.name.numeric", "no-such-name-b42.invalid", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST);
	check_gai("gai.empty", "", NULL, AF_UNSPEC, 0, 0, 0);
	check_gai("gai.null.passive", NULL, NULL, AF_UNSPEC, SOCK_STREAM, 0, AI_PASSIVE);
	check_gai("gai.serv.num", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	check_gai("gai.serv.bad", "127.0.0.1", "99999", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICHOST);
	check_gai("gai.hints.bad", "127.0.0.1", NULL, AF_INET, SOCK_STREAM,
	    IPPROTO_UDP, AI_NUMERICHOST);

	ghbn_common("ghbn.localhost", "localhost", AF_INET);
	ghbn_common("ghbn2.localhost6", "localhost", AF_INET6);
	ghbn_common("ghbn.broadcasthost", "broadcasthost", AF_INET);
	ghbn_common("ghbn.literal", "127.0.0.1", AF_INET);
	ghbn_common("ghbn2.literal6", "::1", AF_INET6);
	ghba_check("ghba.loopback", "127.0.0.1", AF_INET);
	ghba_check("ghba.loopback6", "::1", AF_INET6);

	line("hstrerror.1", "%s", hstrerror(1));
	line("hstrerror.2", "%s", hstrerror(2));
	line("hstrerror.3", "%s", hstrerror(3));
	line("hstrerror.4", "%s", hstrerror(4));

	char text[512];
	run_bounded(0, "no-such-name-b42.invalid", 20, text, sizeof text);
	info("gai.bogus.dns", "%s", text);
	run_bounded(1, "no-such-name-b42.invalid", 20, text, sizeof text);
	info("ghbn.bogus.dns", "%s", text);
	char longlabel[300];
	memset(longlabel, 'a', 64);
	longlabel[64] = 0;
	strncat(longlabel, ".invalid", sizeof longlabel - strlen(longlabel) - 1);
	run_bounded(0, longlabel, 20, text, sizeof text);
	line("gai.bogus.longlabel", "%s", text);

	/* /etc/hosts self-consistency: every listed name resolves to its
	 * listed address, independent of what this machine's file holds. */
	FILE *f = fopen("/etc/hosts", "r");
	if (f == NULL) {
		line("hosts.file", "open=0");
		return;
	}
	char ln[512];
	int entries = 0, mism = 0;
	while (fgets(ln, sizeof ln, f) != NULL && entries < 32) {
		char *hash = strchr(ln, '#');
		if (hash)
			*hash = 0;
		char *save = NULL;
		char *ip = strtok_r(ln, " \t\r\n", &save);
		if (ip == NULL)
			continue;
		struct in_addr w4;
		struct in6_addr w6;
		int fam = 0;
		if (inet_pton(AF_INET, ip, &w4) == 1)
			fam = AF_INET;
		else if (inet_pton(AF_INET6, ip, &w6) == 1)
			fam = AF_INET6;
		else
			continue;
		char *nm;
		while ((nm = strtok_r(NULL, " \t\r\n", &save)) != NULL) {
			struct addrinfo hints, *ai = NULL;
			memset(&hints, 0, sizeof hints);
			hints.ai_family = fam;
			int hit = 0;
			if (getaddrinfo(nm, NULL, &hints, &ai) == 0) {
				for (struct addrinfo *p = ai; p; p = p->ai_next) {
					if (fam == AF_INET) {
						const struct sockaddr_in *s = (const void *)p->ai_addr;
						if (memcmp(&s->sin_addr, &w4, 4) == 0)
							hit = 1;
					} else {
						const struct sockaddr_in6 *s = (const void *)p->ai_addr;
						if (memcmp(&s->sin6_addr, &w6, 16) == 0)
							hit = 1;
					}
				}
				freeaddrinfo(ai);
			}
			entries++;
			if (!hit)
				mism++;
		}
	}
	fclose(f);
	line("hosts.file", "open=1 entries=%d mismatch=%d", entries, mism);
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
	{ "foo.search2.test", ns_t_a, "192.0.2.8", 0 },
	{ "nx.test", ns_t_a, NULL, 3 },
	{ "fail.test", ns_t_a, NULL, 2 },
	{ "refused.test", ns_t_a, NULL, 5 },
};

static int responder_fd = -1;
static int responder_port;
static pthread_t responder_thread;
static volatile int responder_stop;
static pthread_mutex_t seen_lock = PTHREAD_MUTEX_INITIALIZER;
static char seen[32][128];
static int nseen;

static void
seen_reset(void)
{
	pthread_mutex_lock(&seen_lock);
	nseen = 0;
	pthread_mutex_unlock(&seen_lock);
}

static void
seen_print(const char *tag)
{
	char buf[4096] = "";
	pthread_mutex_lock(&seen_lock);
	for (int i = 0; i < nseen; i++) {
		if (i)
			strncat(buf, ",", sizeof buf - strlen(buf) - 1);
		strncat(buf, seen[i], sizeof buf - strlen(buf) - 1);
	}
	pthread_mutex_unlock(&seen_lock);
	line(tag, "%s", buf);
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
		if (nseen < 32)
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
checks_res(void)
{
	line("res.init", "%d", res_init());
	b("res.state_identity", __res_state() == &_res);
	line("res.options", "0x%x", _res.options);
	line("res.retrans", "%d", _res.retrans);
	line("res.retry", "%d", _res.retry);
	line("res.ndots", "%d", _res.ndots);
	info("res.nscount", "%d", _res.nscount);
	for (int i = 0; i < _res.nscount && i < 3; i++) {
		char nm[32];
		snprintf(nm, sizeof nm, "res.ns%d.family", i);
		info(nm, "%d", _res.nsaddr_list[i].sin_family);
	}

	int port = responder_start();
	line("res.responder", "ok=%d", port > 0 ? 1 : 0);
	if (port <= 0)
		return;

	struct __res_state st;
	memset(&st, 0, sizeof st);
	res_ninit(&st);
	set_one_server(&st, port);

	unsigned char ans[2048];
	seen_reset();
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

	st.res_h_errno = 0;
	n = res_nquery(&st, "refused.test", ns_c_in, ns_t_a, ans, sizeof ans);
	answer_summary("res.refused", ans, n, st.res_h_errno);

	st.dnsrch[0] = (char *)"search2.test";
	st.dnsrch[1] = NULL;
	line("res.search.state", "ndots=%d options=0x%x", st.ndots, st.options);
	st.res_h_errno = 0;
	n = res_nsearch(&st, "foo", ns_c_in, ns_t_a, ans, sizeof ans);
	line("res.search.ok", "rc=%d ok=%d", n, n > 0);

	st.res_h_errno = 0;
	n = res_nsearch(&st, "miss.test", ns_c_in, ns_t_a, ans, sizeof ans);
	answer_summary("res.search.miss", ans, n, st.res_h_errno);

	st.res_h_errno = 0;
	n = res_nquery(&st, "ok.test", ns_c_in, ns_t_mx, ans, sizeof ans);
	answer_summary("res.mx.none", ans, n, st.res_h_errno);
	seen_print("res.queries.seen");

	res_nclose(&st);
	if (st._u._ext.ext)
		free(st._u._ext.ext);
	responder_finish();
}

/* ---------- dnsinfo / dns_open ---------- */

static void
checks_dnsinfo(void)
{
	dns_config_t *cfg = dns_configuration_copy();
	if (cfg == NULL) {
		line("dnsinfo.copy", "NULL");
	} else {
		dns_resolver_t *r = cfg->n_resolver > 0 ? cfg->resolver[0] : NULL;
		line("dnsinfo.copy", "n_resolver_gt0=%d res0=%d",
		    cfg->n_resolver > 0, r != NULL);
		if (r != NULL) {
			line("dnsinfo.res0.port", "%d", r->port);
			line("dnsinfo.res0.ns_gt0", "%d", r->n_nameserver > 0);
			if (r->n_nameserver > 0 && r->nameserver[0] != NULL) {
				const struct sockaddr *sa = r->nameserver[0];
				line("dnsinfo.res0.ns0", "family=%d len=%d",
				    sa->sa_family, sa->sa_len);
			} else {
				line("dnsinfo.res0.ns0", "none");
			}
			info("dnsinfo.res0.timeout", "%d", r->timeout);
			info("dnsinfo.res0.search_order", "%d", r->search_order);
			info("dnsinfo.res0.n_search", "%d", r->n_search);
			info("dnsinfo.res0.n_nameserver", "%d", r->n_nameserver);
			info("dnsinfo.res0.domain_set", "%d", r->domain != NULL);
		}
		dns_configuration_free(cfg);
		line("dnsinfo.free", "ok");
	}
	line("dnsinfo.notify_key", "%s", dns_configuration_notify_key());

	char text[1024];
	if (run_bounded(2, NULL, 20, text, sizeof text) == 0 && text[0] != 0) {
		char *save = NULL;
		for (char *ln = strtok_r(text, "\n", &save); ln != NULL;
		    ln = strtok_r(NULL, "\n", &save)) {
			char *eq = strchr(ln, '=');
			if (eq == NULL)
				continue;
			*eq = 0;
			char nm[64];
			snprintf(nm, sizeof nm, "dns.%s", ln);
			line(nm, "%s", eq + 1);
		}
	} else {
		line("dns.child", "no-output");
	}
}

/* ---------- API surface ---------- */

static void
check_lib(const char *tag, const char *path, const char *const *names, int count,
    int use_default)
{
	void *h = dlopen(path, RTLD_LAZY | RTLD_LOCAL);
	if (h == NULL && !use_default) {
		line(tag, "dlopen=0 count=%d", count);
		return;
	}
	char missing[8192] = "";
	int nmiss = 0;
	for (int i = 0; i < count; i++) {
		void *sym = use_default ? dlsym(RTLD_DEFAULT, names[i]) :
		    dlsym(h, names[i]);
		if (sym != NULL)
			continue;
		if (nmiss)
			strncat(missing, ",", sizeof missing - strlen(missing) - 1);
		strncat(missing, names[i], sizeof missing - strlen(missing) - 1);
		nmiss++;
	}
	line(tag, "dlopen=%d count=%d missing=%d %s", h != NULL, count, nmiss,
	    missing);
	if (h != NULL)
		dlclose(h);
}

static void
checks_symbols(void)
{
	check_lib("sym.resolv", "/usr/lib/libresolv.9.dylib",
	    b42_resolv_syms, b42_resolv_nsyms, 0);
	check_lib("sym.dnssd", "/usr/lib/system/libsystem_dnssd.dylib",
	    b42_dnssd_syms, b42_dnssd_nsyms, 0);
	check_lib("sym.configuration.dns",
	    "/usr/lib/system/libsystem_configuration.dylib",
	    b42_config_dns_syms, b42_config_dns_nsyms, 1);
}

int
main(void)
{
	checks_hosts();
	checks_res();
	checks_dnsinfo();
	checks_symbols();
	fwrite(outbuf, 1, outlen, stdout);
	return 0;
}
