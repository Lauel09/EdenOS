/* SPDX-License-Identifier: MPL-2.0
 * C49 differential probe: libresolv / resolver API surface used by
 * unmodified macOS arm64 binaries. One deterministic line per check,
 * host golden vs guest compared by --check.
 */
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <dlfcn.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <resolv.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef NS_MAXNNAME
/* The ravynOS SDK's <arpa/nameser.h> predates the ns_rr2 API; mirror the
 * BIND declaration ns_parse.c builds against. */
typedef struct __ns_rr2 {
	u_char		nname[256];
	size_t		nnamel;
	int		type;
	int		rr_class;
	u_int		ttl;
	int		rdlength;
	const u_char *	rdata;
} ns_rr2;
int	ns_parserr2(ns_msg *, ns_sect, int, ns_rr2 *);
int	ns_name_pton2(const char *, u_char *, size_t, size_t *);
int	ns_name_unpack2(const u_char *, const u_char *, const u_char *,
	    u_char *, size_t, size_t *);
#endif

static int nchecks;
static char outbuf[131072];
static size_t outlen;
static int check_mode;
static const char *golden_path;
static const char *variants_path;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(outbuf + outlen, sizeof(outbuf) - outlen, fmt, ap);
	va_end(ap);
	if (n > 0) {
		outlen += (size_t)n < sizeof(outbuf) - outlen ?
		    (size_t)n : sizeof(outbuf) - outlen - 1;
	}
}

static void
line(const char *name, const char *fmt, ...)
{
	va_list ap;
	char tmp[512];
	emit("c49.%s=", name);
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

static const char *
ip4(struct in_addr in, char *buf)
{
	return inet_ntop(AF_INET, &in, buf, 16);
}

static void
hexline(const char *name, const char *prefix, const unsigned char *p, size_t n)
{
	emit("c49.%s=%s", name, prefix);
	for (size_t i = 0; i < n; i++) {
		emit("%02x", p[i]);
	}
	emit("\n");
	nchecks++;
}

static uint64_t
fnv1a(uint64_t h, const void *p, size_t n)
{
	const unsigned char *s = p;
	for (size_t i = 0; i < n; i++) {
		h ^= s[i];
		h *= 1099511628211ULL;
	}
	return h;
}

/* ---------- local test DNS responder ---------- */

static int responder_fd = -1;
static int responder_port;
static pthread_t responder_thread;
static pthread_mutex_t seen_lock = PTHREAD_MUTEX_INITIALIZER;
static char seen[16][256];
static int nseen;
static volatile int responder_stop;

struct reply {
	const char *qname;
	const char *addr;
	int rcode;
};

static const struct reply replies[] = {
	{ "ok.test", "192.0.2.7", 0 },
	{ "foo.search2.test", "192.0.2.8", 0 },
	{ "nx.test", NULL, 3 },
};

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
		if (n < (ssize_t)(12 + 4))
			continue;
		ns_msg h;
		char name[256] = "?";
		int qtype = 0, qclass = 0;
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
		pthread_mutex_lock(&seen_lock);
		if (nseen < 16) {
			snprintf(seen[nseen++], sizeof seen[0], "%s", name);
		}
		pthread_mutex_unlock(&seen_lock);

		const struct reply *r = NULL;
		for (size_t i = 0; i < sizeof replies / sizeof replies[0]; i++) {
			if (strcmp(replies[i].qname, name) == 0) {
				r = &replies[i];
				break;
			}
		}
		int rcode = r ? r->rcode : 3;
		int have_addr = r && r->addr != NULL;

		memcpy(a, q, 12);
		a[0] = q[0];
		a[1] = q[1];
		a[2] = (unsigned char)(0x81);
		a[3] = (unsigned char)(0x80 | rcode);
		a[4] = 0; a[5] = 1;			/* qdcount */
		a[6] = 0; a[7] = have_addr ? 1 : 0;	/* ancount */
		a[8] = 0; a[9] = 0;
		a[10] = 0; a[11] = 0;
		size_t qlen = 12;
		while (qlen < (size_t)n && q[qlen] != 0) {
			qlen += q[qlen] + 1;
		}
		qlen += 1 + 4;				/* root + type + class */
		if (qlen > (size_t)n)
			qlen = (size_t)n;
		memcpy(a + 12, q + 12, qlen - 12);
		size_t alen = qlen;
		if (have_addr) {
			a[alen++] = 0xc0; a[alen++] = 0x0c;
			a[alen++] = (unsigned char)(qtype >> 8);
			a[alen++] = (unsigned char)qtype;
			a[alen++] = (unsigned char)(qclass >> 8);
			a[alen++] = (unsigned char)qclass;
			a[alen++] = 0; a[alen++] = 0; a[alen++] = 0;
			a[alen++] = 60;
			a[alen++] = 0; a[alen++] = 4;
			struct in_addr in;
			inet_pton(AF_INET, r->addr, &in);
			memcpy(a + alen, &in, 4);
			alen += 4;
		}
		sendto(responder_fd, a, alen, 0,
		    (struct sockaddr *)&from, fl);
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
	sin.sin_port = 0;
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
clear_seen(void)
{
	pthread_mutex_lock(&seen_lock);
	nseen = 0;
	pthread_mutex_unlock(&seen_lock);
}

static void
print_seen(const char *tag)
{
	char buf[1024] = "";
	pthread_mutex_lock(&seen_lock);
	for (int i = 0; i < nseen; i++) {
		if (i)
			strncat(buf, ",", sizeof buf - strlen(buf) - 1);
		strncat(buf, seen[i], sizeof buf - strlen(buf) - 1);
	}
	pthread_mutex_unlock(&seen_lock);
	line(tag, "%s", buf);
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
answer_summary(const char *tag, const unsigned char *ans, int n)
{
	ns_msg h;
	if (n <= 0 || ns_initparse(ans, n, &h) != 0) {
		line(tag, "parse=0");
		return;
	}
	char buf[256];
	snprintf(buf, sizeof buf, "rcode=%d ancount=%d", ns_msg_getflag(h, ns_f_rcode),
	    ns_msg_count(h, ns_s_an));
	for (int i = 0; i < ns_msg_count(h, ns_s_an); i++) {
		ns_rr rr;
		if (ns_parserr(&h, ns_s_an, i, &rr) != 0)
			continue;
		char tmp[128];
		if (ns_rr_type(rr) == ns_t_a && ns_rr_rdlen(rr) == 4) {
			struct in_addr in;
			memcpy(&in, ns_rr_rdata(rr), 4);
			snprintf(tmp, sizeof tmp, " a%d=%s", i, inet_ntoa(in));
		} else {
			snprintf(tmp, sizeof tmp, " a%d=type%d/len%d", i,
			    ns_rr_type(rr), ns_rr_rdlen(rr));
		}
		strncat(buf, tmp, sizeof buf - strlen(buf) - 1);
	}
	line(tag, "%s", buf);
}

/* ---------- checks ---------- */

static void
checks_init(void)
{
	line("init.res_init", "%d", res_init());
	b("init.options_init", (_res.options & RES_INIT) != 0);
	b("init.state_identity", __res_state() == &_res);
	line("init.vcsock", "%d", _res._vcsock);

	struct __res_state st;
	memset(&st, 0, sizeof st);
	line("init.res_ninit", "%d", res_ninit(&st));
	b("init.ninit_options_init", (st.options & RES_INIT) != 0);
	b("init.ninit_ext", st._u._ext.ext != NULL);
	line("init.ninit_h_errno", "%d", st.res_h_errno);

	h_errno = 123;				/* reset before the next check */
	__h_errno_set(&st, 42);
	line("h_errno.set", "ret=%d/%d", st.res_h_errno, h_errno);
	res_nclose(&st);
	if (st._u._ext.ext)
		free(st._u._ext.ext);
}

static void
checks_symbols(void)
{
	static const char *names[] = {
		"res_9_init", "res_9_ninit", "res_9_query", "res_9_search",
		"res_9_nquery", "res_9_nsearch", "res_9_nsend", "res_9_send",
		"res_9_ns_initparse", "res_9_ns_parserr", "res_9_ns_name_pton",
		"res_9_ns_name_ntop", "res_9_ns_name_unpack", "res_9_ns_name_pack",
		"res_9_setservers", "res_9_getservers", "res_9_nrandomid",
		"res_9_nopt", "res_9_nopt_rdata", "res_9_ns_name_pton2",
		"res_9_ns_name_unpack2", "res_9_ns_parserr2",
		"__res_9_state", "__res_9_p_type_syms", "__res_9_p_class_syms",
	};
	for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
		char tag[64];
		snprintf(tag, sizeof tag, "sym.%s", names[i]);
		b(tag, dlsym(RTLD_DEFAULT, names[i]) != NULL);
	}
}

static void
checks_tables(void)
{
	const struct res_sym *tabs[] = {
		__p_class_syms, __p_rcode_syms, __p_type_syms,
		__p_key_syms, __p_cert_syms,
	};
	static const char *tags[] = { "class", "rcode", "type", "key", "cert" };
	for (size_t t = 0; t < sizeof tabs / sizeof tabs[0]; t++) {
		uint64_t h = 1469598103934665603ULL;
		int n = 0;
		for (int i = 0; i < 512 && tabs[t][i].name != NULL; i++) {
			h = fnv1a(h, &tabs[t][i].number, sizeof tabs[t][i].number);
			h = fnv1a(h, tabs[t][i].name, strlen(tabs[t][i].name) + 1);
			if (tabs[t][i].humanname)
				h = fnv1a(h, tabs[t][i].humanname,
				    strlen(tabs[t][i].humanname) + 1);
			n++;
		}
		line(tags[t], "n=%d hash=%016llx", n, (unsigned long long)h);
	}
	line("p_class.1", "%s", p_class(ns_c_in));
	line("p_class.3", "%s", p_class(ns_c_chaos));
	line("p_type.1", "%s", p_type(ns_t_a));
	line("p_type.28", "%s", p_type(ns_t_aaaa));
	line("p_rcode.3", "%s", p_rcode(ns_r_nxdomain));
	line("p_rcode.5", "%s", p_rcode(ns_r_refused));
}

static void
checks_names(void)
{
	unsigned char b[64];
	char txt[NS_MAXDNAME];
	memset(b, 0, sizeof b);
	int r = ns_name_pton("www.example.com", b, sizeof b);
	hexline("name.pton.rel", r == 0 ? "ret=0 hex=" : "ret=? hex=", b, 17);
	memset(b, 0, sizeof b);
	r = ns_name_pton("www.example.com.", b, sizeof b);
	line("name.pton.fqdn", "%d", r);
	r = ns_name_ntop(b, txt, sizeof txt);
	line("name.ntop", "ret=%d txt=%s", r, txt);
	errno = 0;
	r = ns_name_pton("bad..name", b, sizeof b);
	line("name.pton.badlabel", "ret=%d errno=%d", r, errno);
	errno = 0;
	r = ns_name_pton("www.example.com", b, 4);
	line("name.pton.small", "ret=%d errno=%d", r, errno);

	size_t l = 999;
	memset(b, 0, sizeof b);
	r = ns_name_pton2("www.example.com", b, 16, &l);
	line("name.pton2.small", "ret=%d len=%zu", r, l);
	l = 999;
	memset(b, 0, sizeof b);
	r = ns_name_pton2("www.example.com", b, sizeof b, &l);
	hexline("name.pton2.ok", r == 0 ? "ret=0 len=17 hex=" : "ret=? hex=", b, 17);
	line("name.pton2.len", "len=%zu", l);
	l = 999;
	memset(b, 0, sizeof b);
	r = ns_name_pton2("bad..name", b, sizeof b, &l);
	line("name.pton2.bad", "ret=%d len=%zu", r, l);

	/* compressed message: question www.example.com A IN */
	static const unsigned char msg[] = {
		0x12, 0x34, 0x81, 0x80, 0x00, 0x01, 0x00, 0x00,
		0x00, 0x00, 0x00, 0x00,
		3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e',
		3, 'c', 'o', 'm', 0, 0, 1, 0, 1
	};
	unsigned char out[64];
	l = 999;
	memset(out, 0, sizeof out);
	r = ns_name_unpack2(msg, msg + sizeof msg, msg + 12, out, sizeof out, &l);
	hexline("name.unpack2", r == 17 ? "ret=17 len=17 hex=" : "ret=? hex=",
	    out, 17);
	line("name.unpack2.len", "len=%zu", l);
	line("name.unpack", "%d",
	    ns_name_unpack(msg, msg + sizeof msg, msg + 12, out, sizeof out));
}

static void
checks_parse(void)
{
	/* response: qd www.example.com A IN, an www.example.com A 192.0.2.9 */
	static const unsigned char msg[] = {
		0x12, 0x34, 0x81, 0x80, 0x00, 0x01, 0x00, 0x01,
		0x00, 0x00, 0x00, 0x00,
		3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e',
		3, 'c', 'o', 'm', 0, 0, 1, 0, 1,
		0xc0, 0x0c, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00,
		0x00, 0x3c, 0x00, 0x04, 192, 0, 2, 9
	};
	ns_msg h;
	errno = 0;
	int r = ns_initparse(msg, sizeof msg, &h);
	line("parse.init", "ret=%d errno=%d", r, errno);
	line("parse.counts", "qd=%d an=%d ns=%d ar=%d", ns_msg_count(h, ns_s_qd),
	    ns_msg_count(h, ns_s_an), ns_msg_count(h, ns_s_ns),
	    ns_msg_count(h, ns_s_ar));
	ns_rr rr;
	r = ns_parserr(&h, ns_s_qd, 0, &rr);
	line("parse.qd", "ret=%d name=%s type=%d class=%d rdlen=%d", r,
	    ns_rr_name(rr), ns_rr_type(rr), ns_rr_class(rr), ns_rr_rdlen(rr));
	r = ns_parserr(&h, ns_s_an, 0, &rr);
	struct in_addr in;
	memcpy(&in, ns_rr_rdata(rr), 4);
	line("parse.an", "ret=%d name=%s type=%d ttl=%u len=%d addr=%s", r,
	    ns_rr_name(rr), ns_rr_type(rr), ns_rr_ttl(rr), ns_rr_rdlen(rr),
	    inet_ntoa(in));
	errno = 0;
	r = ns_parserr(&h, ns_s_qd, 5, &rr);
	line("parse.badrr", "ret=%d errno=%d", r, errno);
	errno = 0;
	r = ns_initparse(msg, 13, &h);
	line("parse.trunc", "ret=%d errno=%d", r, errno);

	if (ns_initparse(msg, sizeof msg, &h) == 0) {
		ns_rr2 rr2;
		memset(&rr2, 0, sizeof rr2);
		r = ns_parserr2(&h, ns_s_qd, 0, &rr2);
		line("parse.rr2.qd", "ret=%d nnamel=%zu type=%d class=%d ttl=%u rdlen=%d rdata=%d",
		    r, rr2.nnamel, rr2.type, rr2.rr_class, rr2.ttl, rr2.rdlength,
		    rr2.rdata != NULL);
		hexline("parse.rr2.nname", "", rr2.nname, rr2.nnamel);
		memset(&rr2, 0, sizeof rr2);
		r = ns_parserr2(&h, ns_s_an, 0, &rr2);
		line("parse.rr2.an", "ret=%d nnamel=%zu type=%d rdlen=%d",
		    r, rr2.nnamel, rr2.type, rr2.rdlength);
	}
}

static void
checks_mkquery(void)
{
	struct __res_state st;
	memset(&st, 0, sizeof st);
	st.options = RES_INIT | RES_RECURSE;
	st.retrans = 5;
	st.retry = 2;
	unsigned char buf[512];
	memset(buf, 0, sizeof buf);
	int n = res_nmkquery(&st, ns_o_query, "www.example.com", ns_c_in, ns_t_a,
	    NULL, 0, NULL, buf, sizeof buf);
	buf[0] = buf[1] = 0;			/* random id out of the compare */
	hexline("mkquery.a", "", buf, n > 0 ? (size_t)n : 0);
	line("mkquery.a.len", "%d", n);
	memset(buf, 0, sizeof buf);
	n = res_nmkquery(&st, ns_o_query, "www.example.com", ns_c_in, ns_t_mx,
	    (const unsigned char *)"\x05hello", 6, NULL, buf, sizeof buf);
	buf[0] = buf[1] = 0;
	hexline("mkquery.mx", "", buf, n > 0 ? (size_t)n : 0);
	line("mkquery.mx.len", "%d", n);
	line("mkquery.badop", "%d",
	    res_nmkquery(&st, 99, "x", ns_c_in, ns_t_a, NULL, 0, NULL, buf,
		sizeof buf));

	memset(buf, 0, sizeof buf);
	struct dns_header { u_int16_t id, flags, qdcount, ancount, nscount, arcount; } *hp = (void *)buf;
	hp->arcount = htons(0);
	int n0 = 12;
	int n1 = res_nopt(&st, n0, buf, sizeof buf, 512);
	line("opt.nopt", "ret=%d arcount=%d", n1, ntohs(hp->arcount));
	int n2 = res_nopt_rdata(&st, n1, buf, sizeof buf, buf + n1, 8, 4,
	    (unsigned char *)"\xde\xad\xbe\xef");
	line("opt.rdata", "ret=%d rdlen=%d", n2,
	    n2 > 0 ? (int)((buf[n1 - 2] << 8) | buf[n1 - 1]) : -1);
	hexline("opt.buf", "", buf, n2 > 0 ? (size_t)n2 : 0);
	line("opt.rdata.bad", "%d",
	    res_nopt_rdata(&st, n1, buf, sizeof buf, NULL, 8, 4,
		(unsigned char *)"\xde\xad\xbe\xef"));
}

static void
checks_servers(void)
{
	struct __res_state st;
	memset(&st, 0, sizeof st);
	res_ninit(&st);

	union res_sockaddr_union set[4];
	memset(set, 0, sizeof set);
	inet_pton(AF_INET, "192.0.2.1", &set[0].sin.sin_addr);
	set[0].sin.sin_family = AF_INET;
	set[0].sin.sin_port = htons(53);
	inet_pton(AF_INET, "192.0.2.2", &set[1].sin.sin_addr);
	set[1].sin.sin_family = AF_INET;
	set[1].sin.sin_port = htons(5353);
	inet_pton(AF_INET, "192.0.2.3", &set[2].sin.sin_addr);
	set[2].sin.sin_family = AF_INET;
	set[2].sin.sin_port = htons(53);
	res_setservers(&st, set, 3);
	line("servers.set", "nscount=%d ext_nscount=%d", st.nscount,
	    st._u._ext.nscount);

	union res_sockaddr_union back[4];
	memset(back, 0, sizeof back);
	char a0[16], a1[16], a2[16], b0[16], b1[16];
	int n = res_getservers(&st, back, 4);
	line("servers.get", "n=%d a0=%s p0=%d a1=%s p1=%d a2=%s", n,
	    ip4(back[0].sin.sin_addr, a0), ntohs(back[0].sin.sin_port),
	    ip4(back[1].sin.sin_addr, a1), ntohs(back[1].sin.sin_port),
	    ip4(back[2].sin.sin_addr, a2));
	memset(back, 0, sizeof back);
	n = res_getservers(&st, back, 1);
	line("servers.get.cnt1", "n=%d a0=%s a1=%s", n,
	    ip4(back[0].sin.sin_addr, b0), ip4(back[1].sin.sin_addr, b1));
	memset(back, 0, sizeof back);
	union res_sockaddr_union v6;
	memset(&v6, 0, sizeof v6);
	v6.sin6.sin6_family = AF_INET6;
	v6.sin6.sin6_port = htons(53);
	inet_pton(AF_INET6, "2001:db8::1", &v6.sin6.sin6_addr);
	res_setservers(&st, &v6, 1);
	char c0[64];
	n = res_getservers(&st, back, 1);
	line("servers.get.v6", "n=%d fam=%d a0=%s", n, back[0].sin.sin_family,
	    inet_ntop(AF_INET6, &back[0].sin6.sin6_addr, c0, sizeof c0));
	res_setservers(&st, set, 0);
	res_setservers(&st, set, 0);
	line("servers.set0", "nscount=%d", st.nscount);
	res_nclose(&st);
	if (st._u._ext.ext)
		free(st._u._ext.ext);
}

static void
checks_random(void)
{
	struct __res_state st;
	memset(&st, 0, sizeof st);
	res_ninit(&st);
	uint32_t vals[64], acc = 0;
	int dups = 0;
	for (int i = 0; i < 64; i++) {
		vals[i] = res_nrandomid(&st);
		acc |= vals[i];
		for (int j = 0; j < i; j++) {
			if (vals[j] == vals[i])
				dups++;
		}
	}
	line("nrandomid", "dups=%d highbits=%d", dups != 0,
	    (acc >> 16) != 0);
	acc = 0;
	for (int i = 0; i < 64; i++)
		acc |= res_nrandomid(NULL);
	line("nrandomid.null", "highbits=%d", (acc >> 16) != 0);
	res_nclose(&st);
	if (st._u._ext.ext)
		free(st._u._ext.ext);
}

static void
checks_edges(void)
{
	/* The host resolver crashes on a NULL qname; pin the observable exit. */
	struct __res_state st;
	memset(&st, 0, sizeof st);
	res_ninit(&st);
	set_one_server(&st, 1);			/* closed port */
	st.retrans = 1;
	st.retry = 1;

	fflush(NULL);
	pid_t pid = fork();
	int status = 0;
	if (pid == 0) {
		unsigned char a[64];
		res_nquery(&st, NULL, ns_c_in, ns_t_a, a, sizeof a);
		_exit(0);
	}
	waitpid(pid, &status, 0);
	line("edge.null_name", "status=%d", WIFSIGNALED(status) ?
	    128 + WTERMSIG(status) : WEXITSTATUS(status));
	res_nclose(&st);
	if (st._u._ext.ext)
		free(st._u._ext.ext);
}

static void
checks_net(void)
{
	int port = responder_start();
	line("net.responder", "%d", port > 0);

	struct __res_state st;
	memset(&st, 0, sizeof st);
	res_ninit(&st);
	set_one_server(&st, port);
	st.retrans = 1;
	st.retry = 1;
	st.options |= RES_RECURSE;
	st.options &= ~RES_USEVC;

	unsigned char ans[512];
	clear_seen();
	int r = res_nquery(&st, "ok.test", ns_c_in, ns_t_a, ans, sizeof ans);
	line("net.query.ok.ret", "%d", r);
	answer_summary("net.query.ok", ans, r);
	print_seen("net.query.ok.seen");

	clear_seen();
	r = res_nquery(&st, "nx.test", ns_c_in, ns_t_a, ans, sizeof ans);
	line("net.query.nx", "ret=%d h_errno=%d", r, h_errno);
	print_seen("net.query.nx.seen");

	h_errno = 0;
	r = res_nquery(&st, "", ns_c_in, ns_t_a, ans, sizeof ans);
	line("net.query.empty", "ret=%d h_errno=%d", r, h_errno);

	st.ndots = 1;
	st.dnsrch[0] = (char *)"search1.test";
	st.dnsrch[1] = (char *)"search2.test";
	st.dnsrch[2] = NULL;
	st.options |= RES_DNSRCH;
	clear_seen();
	r = res_nsearch(&st, "ok.test", ns_c_in, ns_t_a, ans, sizeof ans);
	line("net.search.asis.ret", "%d", r);
	answer_summary("net.search.asis", ans, r);
	print_seen("net.search.asis.seen");
	clear_seen();
	r = res_nsearch(&st, "foo", ns_c_in, ns_t_a, ans, sizeof ans);
	line("net.search.list.ret", "%d", r);
	answer_summary("net.search.list", ans, r);
	print_seen("net.search.list.seen");

	h_errno = 0;
	clear_seen();
	r = res_nsearch(&st, "zzz", ns_c_in, ns_t_a, ans, sizeof ans);
	line("net.search.miss", "ret=%d h_errno=%d", r, h_errno);
	print_seen("net.search.miss.seen");

	res_nclose(&st);
	if (st._u._ext.ext)
		free(st._u._ext.ext);
	responder_finish();
}

static void
checks_legacy(void)
{
	int port = responder_start();
	line("legacy.responder", "%d", port > 0);
	res_init();
	set_one_server(__res_state(), port);
	__res_state()->retrans = 1;
	__res_state()->retry = 1;
	__res_state()->options |= RES_RECURSE;
	__res_state()->options &= ~RES_USEVC;
	unsigned char ans[512];
	clear_seen();
	int r = res_query("ok.test", ns_c_in, ns_t_a, ans, sizeof ans);
	line("legacy.query.ret", "%d", r);
	answer_summary("legacy.query", ans, r);
	clear_seen();
	r = res_search("ok.test", ns_c_in, ns_t_a, ans, sizeof ans);
	line("legacy.search.ret", "%d", r);
	print_seen("legacy.search.seen");
	responder_finish();
}

static char *
read_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	char *buf = malloc((size_t)n + 1);
	if (buf && n >= 0 && fread(buf, 1, (size_t)n, f) == (size_t)n) {
		buf[n] = 0;
	} else {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	return buf;
}

static int
split_lines(char *buf, char **lines, int max)
{
	int n = 0;
	char *p = buf;
	while (p && *p && n < max) {
		char *nl = strchr(p, '\n');
		if (nl)
			*nl = 0;
		size_t l = strlen(p);
		if (l && p[l - 1] == '\r')
			p[l - 1] = 0;
		if (*p)
			lines[n++] = p;
		p = nl ? nl + 1 : NULL;
	}
	return n;
}

static int
check_output(void)
{
	int diffs = 0, variants = 0, matched = 0;
	char *gbuf = read_file(golden_path);
	if (!gbuf) {
		printf("C49-CHECK FAIL cannot read golden %s\n", golden_path);
		return 1;
	}
	char *vbuf = variants_path ? read_file(variants_path) : NULL;
	static char *gold[4096];
	static char *got[4096];
	static char *var[1024];
	int ng = split_lines(gbuf, gold, 4096);
	int no = split_lines(outbuf, got, 4096);
	int nv = vbuf ? split_lines(vbuf, var, 1024) : 0;
	for (int i = 0; i < ng; i++) {
		for (int j = 0; j < no; j++) {
			if (gold[i] && got[j] && strcmp(gold[i], got[j]) == 0) {
				gold[i] = got[j] = NULL;
				matched++;
				break;
			}
		}
	}
	for (int j = 0; j < no; j++) {
		if (!got[j])
			continue;
		bool is_variant = false;
		for (int k = 0; k < nv; k++) {
			if (var[k][0] != '#' && strcmp(var[k], got[j]) == 0) {
				is_variant = true;
				break;
			}
		}
		if (is_variant) {
			char *eq = strchr(got[j], '=');
			int len = eq ? (int)(eq - got[j]) : (int)strlen(got[j]);
			for (int i = 0; i < ng; i++) {
				if (gold[i] && strncmp(gold[i], got[j], (size_t)len) == 0 &&
				    gold[i][len] == '=') {
					gold[i] = NULL;
					break;
				}
			}
			printf("C49-VARIANT %s\n", got[j]);
			variants++;
			continue;
		}
		printf("C49-DIFF extra=%s\n", got[j]);
		diffs++;
	}
	for (int i = 0; i < ng; i++) {
		if (gold[i]) {
			printf("C49-DIFF missing=%s\n", gold[i]);
			diffs++;
		}
	}
	if (diffs) {
		printf("C49-CHECK FAIL n=%d matched=%d diffs=%d variants=%d\n", ng,
		    matched, diffs, variants);
		return 1;
	}
	printf("C49-CHECK PASS n=%d matched=%d variants=%d\n", ng, matched,
	    variants);
	return 0;
}

int
main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--check") == 0 && i + 1 < argc) {
			check_mode = 1;
			golden_path = argv[++i];
			if (i + 1 < argc && strncmp(argv[i + 1], "--", 2) != 0)
				variants_path = argv[++i];
		} else {
			fprintf(stderr, "usage: %s [--check golden [variants]]\n",
			    argv[0]);
			return 2;
		}
	}
	checks_init();
	checks_symbols();
	checks_tables();
	checks_names();
	checks_parse();
	checks_mkquery();
	checks_servers();
	checks_random();
	checks_edges();
	checks_net();
	checks_legacy();
	fputs(outbuf, stdout);
	return check_mode ? check_output() : 0;
}
