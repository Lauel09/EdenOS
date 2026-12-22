/*
 * C188: libresolv breadth-3 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice (successor of C181, which covered the basic query path; C176 covered
 * the DNS name codec and resolver configuration parsing):
 *   M  res_nmkquery message framing (header, qname, qtype/qclass, additional
 *      section, opcodes, buffer-size edges), id normalized
 *   N  res_nopt / res_nopt_rdata (EDNS0 OPT pseudo-RR)
 *   C  res_nquery / res_nsend against a pinned UDP+TCP server on 127.0.0.1,
 *      started by the probe itself: what goes on the wire (hex, id zeroed),
 *      what comes back (rcode/ancount/address), errno, h_errno, res_h_errno;
 *      EDNS0 payload edges, RES_INSECURE2, oversized query (TCP), IPv6 and
 *      AF_UNSPEC server addresses
 *   S  res_nsearch / res_nquerydomain search-list sequencing (ndots edges,
 *      empty search domain, RES_NOTLDQUERY, HOSTALIASES)
 *   X  multi-server send: rotation (RES_ROTATE/RES_BLAST), retry across a
 *      silent or refused server, IPv4+IPv6 mix, TCP reuse (RES_STAYOPEN)
 *   A  res_hostalias with and without RES_NOALIASES
 *   G  getaddrinfo/getaddrinfo flags /gethostbyname/gethostbyname2/
 *      gethostbyaddr against /etc/hosts (the request installs the standard
 *      fixture in the guest)
 *
 * Each survey case runs in its own child process, so a crash is pinned as a
 * line instead of killing the probe.  Lines are "ID key=value ..."; --check
 * compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#include <netdb.h>
#include <resolv.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char **lines;
static size_t nlines, alines;

static void
emit(const char *fmt, ...)
{
	va_list ap;
	char *s = NULL;

	va_start(ap, fmt);
	if (vasprintf(&s, fmt, ap) < 0) s = NULL;
	va_end(ap);
	if (s == NULL) {
		fprintf(stderr, "C188: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

/* Run fn in a child, capture its stdout and append every line it printed. */
static const char *fork_label = "?";

static void
forked(void (*fn)(void))
{
	int fds[2];
	pid_t pid;
	int status;
	FILE *f;
	char *line = NULL;
	size_t cap = 0;

	if (pipe(fds) != 0) {
		emit("FORK pipe-fail");
		return;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		close(fds[1]);
		alarm(20);
		fn();
		fflush(stdout);
		_exit(0);
	}
	close(fds[1]);
	f = fdopen(fds[0], "r");
	if (f == NULL) {
		close(fds[0]);
		waitpid(pid, &status, 0);
		return;
	}
	while (getline(&line, &cap, f) >= 0) {
		size_t n = strlen(line);
		char *idp;

		while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
		/* RES_DEBUG chatter prints the random query id. */
		idp = strstr(line, "id: ");
		if (idp != NULL) {
			char *d = idp + 4;

			while (*d >= '0' && *d <= '9') d++;
			memmove(idp + 4, d, strlen(d) + 1);
		}
		emit("%s", line);
	}
	free(line);
	fclose(f);
	waitpid(pid, &status, 0);
	if (WIFSIGNALED(status))
		emit("%s CRASH sig=%d", fork_label, WTERMSIG(status));
	else if (WIFEXITED(status) && WEXITSTATUS(status) != 0)
		emit("%s EXIT status=%d", fork_label, WEXITSTATUS(status));
}

static int cur_id;

static const char *
hexstr(const void *p, size_t n)
{
	static char out[2 * 400 + 1];
	const unsigned char *b = p;
	size_t i;

	if (n > 400) n = 400;
	for (i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", b[i]);
	out[2 * n] = '\0';
	return out;
}

/* ------------------------------------------------------------------ */
/* Pinned server                                                      */

#define MAXQ 8
struct qrec {
	int transport;		/* 0 udp, 1 tcp */
	int len;
	int prefix;		/* TCP two-byte length prefix */
	char name[256];
	int qtype, qclass, arcount;
	int optsz, optver, optflags;
	unsigned char hex[600];
	int hexlen;
};
struct trace {
	int n;
	struct qrec q[MAXQ];
};

enum {
	SC_ANSWER = 0, SC_NXDOMAIN, SC_SERVFAIL, SC_EMPTY, SC_FORMERR,
	SC_REFUSED, SC_NOTIMP, SC_GARBAGE, SC_BADID_THEN_OK, SC_BADQ_THEN_OK,
	SC_TC_UDP_FULL_TCP, SC_TC_ALWAYS, SC_TC_NO_TCP, SC_SILENT,
	SC_OVERSIZE, SC_BADQDCOUNT, SC_EDNS_FORMERR, SC_ANSWER_TARGET,
};

struct srvcfg {
	int scenario;
	const char *target;	/* SC_ANSWER_TARGET: only this name is answered */
};

static void
record(struct trace *t, int transport, const unsigned char *msg, int len,
    int prefix)
{
	struct qrec *q;
	unsigned char *p;
	char nb[NS_MAXDNAME];
	int n, cl;
	HEADER *h;

	if (t->n >= MAXQ || len < 0) return;
	q = &t->q[t->n++];
	memset(q, 0, sizeof(*q));
	q->transport = transport;
	q->len = len;
	q->prefix = prefix;
	cl = len < (int)sizeof(q->hex) ? len : (int)sizeof(q->hex);
	memcpy(q->hex, msg, cl);
	q->hexlen = cl;
	if (cl >= 2) q->hex[0] = q->hex[1] = 0;
	strcpy(q->name, "-");
	if (len < NS_HFIXEDSZ) return;
	h = (HEADER *)msg;
	p = (unsigned char *)msg + NS_HFIXEDSZ;
	n = dn_expand(msg, msg + len, p, nb, sizeof(nb));
	if (n < 0) {
		strcpy(q->name, "?");
	} else {
		strcpy(q->name, nb);
		p += n;
		if (p + 2 * NS_INT16SZ <= msg + len) {
			q->qtype = ns_get16(p);
			q->qclass = ns_get16(p + NS_INT16SZ);
			p += 2 * NS_INT16SZ;
		}
	}
	q->arcount = ntohs(h->arcount);
	if (q->arcount > 0 && p < msg + len) {
		if (*p == 0) {
			p++;
		} else {
			while (p < msg + len && *p) p += 1 + *p;
			if (p < msg + len) p++;
		}
		if (p + 10 <= msg + len && ns_get16(p) == 41) {
			q->optsz = ns_get16(p + 2);
			q->optver = p[5];
			q->optflags = ns_get16(p + 6);
		}
	}
}

static int
append_a(unsigned char *r, int ro, int rsize, uint32_t addr, int ttl)
{
	if (ro + 16 > rsize) return ro;
	r[ro++] = 0xc0;
	r[ro++] = 0x0c;
	ns_put16(T_A, r + ro); ro += 2;
	ns_put16(C_IN, r + ro); ro += 2;
	ns_put32(ttl, r + ro); ro += 4;
	ns_put16(4, r + ro); ro += 2;
	memcpy(r + ro, &addr, 4); ro += 4;
	return ro;
}

static int
append_txt(unsigned char *r, int ro, int rsize, int rdlen, int fill)
{
	int i;

	if (ro + 12 + rdlen > rsize) return ro;
	r[ro++] = 0xc0;
	r[ro++] = 0x0c;
	ns_put16(T_TXT, r + ro); ro += 2;
	ns_put16(C_IN, r + ro); ro += 2;
	ns_put32(60, r + ro); ro += 4;
	ns_put16(rdlen, r + ro); ro += 2;
	for (i = 0; i < rdlen; i++) r[ro++] = (unsigned char)('a' + (i + fill) % 26);
	return ro;
}

static uint32_t
a4(unsigned char a, unsigned char b, unsigned char c, unsigned char d)
{
	struct in_addr in;

	in.s_addr = htonl(((uint32_t)a << 24) | ((uint32_t)b << 16) |
	    ((uint32_t)c << 8) | d);
	return in.s_addr;
}

/* Build the reply for one query; returns its length (0 = send nothing). */
static int
build_reply(const unsigned char *q, int qlen, unsigned char *r, int rsize,
    struct srvcfg *c, int qidx, int transport)
{
	HEADER *qh = (HEADER *)q, *rh;
	unsigned char *p, *ep;
	int qd_end, ro, i;

	if (qlen < NS_HFIXEDSZ) return 0;
	p = (unsigned char *)q + NS_HFIXEDSZ;
	ep = (unsigned char *)q + qlen;
	for (i = 0; i < ntohs(qh->qdcount) && p < ep; i++) {
		int n = dn_skipname(p, ep);
		if (n < 0) { p = ep; break; }
		p += n + 2 * NS_INT16SZ;
	}
	qd_end = p - q;
	if (qd_end > qlen) qd_end = qlen;
	memcpy(r, q, qd_end);
	rh = (HEADER *)r;
	rh->qr = 1;
	rh->aa = 1;
	rh->ra = 1;
	rh->rcode = ns_r_noerror;
	rh->tc = 0;
	rh->qdcount = qh->qdcount;
	rh->ancount = 0;
	rh->nscount = 0;
	rh->arcount = 0;
	ro = qd_end;

	switch (c->scenario) {
	case SC_ANSWER:
		rh->ancount = htons(1);
		ro = append_a(r, ro, rsize, a4(192, 0, 2, qidx + 1), 300);
		break;
	case SC_ANSWER_TARGET: {
		char qn[256];
		int ok = 0;

		if (dn_expand(q, q + qlen, q + NS_HFIXEDSZ, qn, sizeof(qn)) > 0)
			ok = strcmp(qn, c->target) == 0;
		if (ok) {
			rh->ancount = htons(1);
			ro = append_a(r, ro, rsize, a4(192, 0, 2, 99), 300);
		} else {
			rh->rcode = ns_r_nxdomain;
		}
		break;
	}
	case SC_NXDOMAIN:
		rh->rcode = ns_r_nxdomain;
		break;
	case SC_SERVFAIL:
		rh->rcode = ns_r_servfail;
		break;
	case SC_EMPTY:
		break;
	case SC_FORMERR:
		rh->rcode = ns_r_formerr;
		break;
	case SC_REFUSED:
		rh->rcode = ns_r_refused;
		break;
	case SC_NOTIMP:
		rh->rcode = ns_r_notimpl;
		break;
	case SC_GARBAGE:
		return 5;	/* id + 3 garbage bytes: only r[0..4] meaningful */
	case SC_BADID_THEN_OK:
		rh->ancount = htons(1);
		ro = append_a(r, ro, rsize, a4(192, 0, 2, 200), 300);
		if (qidx == 0) rh->id = htons(ntohs(qh->id) + 1);
		break;
	case SC_BADQ_THEN_OK:
		rh->ancount = htons(1);
		ro = append_a(r, ro, rsize, a4(192, 0, 2, 210), 300);
		if (qidx == 0 && qd_end > NS_HFIXEDSZ + 1) r[NS_HFIXEDSZ + 1] ^= 0x01;
		break;
	case SC_TC_UDP_FULL_TCP:
		if (transport == 0) {
			rh->tc = 1;
		} else {
			rh->ancount = htons(1);
			ro = append_a(r, ro, rsize, a4(198, 51, 100, 7), 300);
		}
		break;
	case SC_TC_ALWAYS:
	case SC_TC_NO_TCP:
		rh->tc = 1;
		break;
	case SC_OVERSIZE:
		rh->ancount = htons(8);
		for (i = 0; i < 8; i++) ro = append_txt(r, ro, rsize, 100, i);
		break;
	case SC_BADQDCOUNT:
		rh->qdcount = 0;
		rh->ancount = htons(1);
		ro = append_a(r, ro, rsize, a4(192, 0, 2, 220), 300);
		break;
	case SC_EDNS_FORMERR:
		if (ntohs(qh->arcount) > 0) {
			rh->rcode = ns_r_formerr;
		} else {
			rh->ancount = htons(1);
			ro = append_a(r, ro, rsize, a4(192, 0, 2, 230), 300);
		}
		break;
	}
	return ro;
}

static int
srv_socket(int fam, int type, int port)
{
	int fd, one = 1;
	struct sockaddr_storage ss;
	socklen_t sl;

	fd = socket(fam, type, 0);
	if (fd < 0) return -1;
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
	memset(&ss, 0, sizeof(ss));
	if (fam == AF_INET6) {
		struct sockaddr_in6 *s6 = (struct sockaddr_in6 *)&ss;

		s6->sin6_family = AF_INET6;
		s6->sin6_port = htons(port);
		s6->sin6_addr = in6addr_loopback;
		sl = sizeof(*s6);
	} else {
		struct sockaddr_in *s4 = (struct sockaddr_in *)&ss;

		s4->sin_family = AF_INET;
		s4->sin_port = htons(port);
		s4->sin_addr.s_addr = htonl(0x7f000001);
		sl = sizeof(*s4);
	}
	if (bind(fd, (struct sockaddr *)&ss, sl) < 0 ||
	    (type == SOCK_STREAM && listen(fd, 4) < 0)) {
		close(fd);
		return -1;
	}
	return fd;
}

static int
srv_port(int fd)
{
	struct sockaddr_storage ss;
	socklen_t sl = sizeof(ss);

	if (getsockname(fd, (struct sockaddr *)&ss, &sl) < 0) return -1;
	if (ss.ss_family == AF_INET6)
		return ntohs(((struct sockaddr_in6 *)&ss)->sin6_port);
	return ntohs(((struct sockaddr_in *)&ss)->sin_port);
}

static int
read_full(int fd, void *buf, int len)
{
	int got = 0;

	while (got < len) {
		int n = read(fd, (char *)buf + got, len - got);
		if (n <= 0) return got;
		got += n;
	}
	return got;
}

static int
write_full(int fd, const void *buf, int len)
{
	int put = 0;

	while (put < len) {
		int n = write(fd, (const char *)buf + put, len - put);
		if (n <= 0) return put;
		put += n;
	}
	return put;
}

static int
scenario_done(struct srvcfg *c, int handled, int last_transport, int last_arcount)
{
	switch (c->scenario) {
	case SC_SILENT:
		return 0;
	case SC_TC_UDP_FULL_TCP:
		return handled > 0 && last_transport == 1;
	case SC_TC_ALWAYS:
		/* stay up for the TCP retry after the truncated UDP reply */
		return handled > 0 && last_transport == 1;
	case SC_EDNS_FORMERR:
		return handled >= 2 || (handled == 1 && last_arcount == 0);
	case SC_ANSWER_TARGET:
	case SC_NXDOMAIN:
		/* search sequencing may query several names */
		return handled >= 8;
	default:
		return handled >= 1;
	}
}

static void
serve(int udp, int tcp, struct trace *t, struct srvcfg *c)
{
	unsigned char buf[2048], rep[2048];
	struct timeval start, now;
	int handled = 0, last_t = -1, last_ar = 0;
	int deadline = c->scenario == SC_SILENT ? 1600 : 5000;

	gettimeofday(&start, NULL);
	for (;;) {
		struct pollfd pfd[2];
		int nf = 1, ms, pr, elapsed;

		gettimeofday(&now, NULL);
		elapsed = (int)((now.tv_sec - start.tv_sec) * 1000 +
		    (now.tv_usec - start.tv_usec) / 1000);
		if (elapsed >= deadline) break;
		ms = deadline - elapsed;
		if (scenario_done(c, handled, last_t, last_ar)) break;
		if (handled > 6) break;
		pfd[0].fd = udp; pfd[0].events = POLLIN; pfd[0].revents = 0;
		pfd[1].fd = tcp; pfd[1].events = POLLIN; pfd[1].revents = 0;
		if (tcp >= 0) nf = 2;
		pr = poll(pfd, nf, ms);
		if (pr <= 0) continue;
		if (pfd[0].revents & POLLIN) {
			struct sockaddr_storage from;
			socklen_t fl = sizeof(from);
			int n = recvfrom(udp, buf, sizeof(buf), 0,
			    (struct sockaddr *)&from, &fl);

			if (n > 0) {
				HEADER *h = (HEADER *)buf;
				int rl = build_reply(buf, n, rep, sizeof(rep), c,
				    handled, 0);

				record(t, 0, buf, n, 0);
				if (rl > 0)
					sendto(udp, rep, rl, 0,
					    (struct sockaddr *)&from, fl);
				if ((c->scenario == SC_BADID_THEN_OK ||
				    c->scenario == SC_BADQ_THEN_OK) && handled == 0) {
					rl = build_reply(buf, n, rep, sizeof(rep),
					    c, 1, 0);
					if (rl > 0)
						sendto(udp, rep, rl, 0,
						    (struct sockaddr *)&from, fl);
				}
				last_t = 0;
				last_ar = ntohs(h->arcount);
				handled++;
			}
		}
		if (nf > 1 && (pfd[1].revents & POLLIN)) {
			int fd = accept(tcp, NULL, NULL);

			if (fd >= 0) {
				unsigned char lp[2];

				if (read_full(fd, lp, 2) == 2) {
					int len = (lp[0] << 8) | lp[1];

					if (len > 0 && len <= (int)sizeof(buf) &&
					    read_full(fd, buf, len) == len) {
						HEADER *h = (HEADER *)buf;
						int rl = build_reply(buf, len, rep,
						    sizeof(rep), c, handled, 1);

						record(t, 1, buf, len, len);
						if (rl > 0) {
							unsigned char ol[2] = {
								(unsigned char)(rl >> 8),
								(unsigned char)rl };
							write_full(fd, ol, 2);
							write_full(fd, rep, rl);
						}
						last_t = 1;
						last_ar = ntohs(h->arcount);
						handled++;
					}
				}
				close(fd);
			}
		}
	}
	_exit(0);
}

/* ------------------------------------------------------------------ */
/* Client side                                                        */

struct netcase {
	int scenario;
	const char *target;
	const char *name;
	int type;
	int add_options;	/* OR'd into st.options */
	int ignore_tc;
	int usevc;
	int retry;
	int retrans;
	int anslen;
	int raw_pad;		/* >0: res_nsend with a padded query */
	int search;		/* 1: res_nsearch with a fixed list */
	int ndots;
	int querydomain;	/* 1: res_nquerydomain(name, target) */
	int no_defnames;
	int no_dnsrch;
	int ns6;		/* 0 v4, 1 IPv6 ::1, 2 AF_UNSPEC address */
	int empty_dom;		/* search list starts with "" */
	int hostalias;		/* install a HOSTALIASES file first */
};

static void
summarize_answer(const unsigned char *ans, int ret, char *out, size_t olen)
{
	HEADER *h = (HEADER *)ans;
	int o = 0, n;
	char qn[256];
	unsigned char *p;

	if (ret <= 0) {
		snprintf(out, olen, "-");
		return;
	}
	{
		unsigned char hdr[NS_HFIXEDSZ];

		memcpy(hdr, ans, NS_HFIXEDSZ);
		hdr[0] = hdr[1] = 0;
		o += snprintf(out + o, olen - (size_t)o, "rc=%d an=%d rh=%s",
		    h->rcode, ntohs(h->ancount), hexstr(hdr, NS_HFIXEDSZ));
	}
	if (ret < NS_HFIXEDSZ) return;
	p = (unsigned char *)ans + NS_HFIXEDSZ;
	n = dn_expand(ans, ans + ret, p, qn, sizeof(qn));
	if (n < 0) return;
	p += n + 2 * NS_INT16SZ;
	if (p + 2 * NS_INT16SZ > ans + ret) return;
	if (ntohs(h->ancount) <= 0) return;
	n = dn_expand(ans, ans + ret, p, qn, sizeof(qn));
	if (n < 0) return;
	p += n;
	if (p + 2 * NS_INT16SZ + NS_INT32SZ + NS_INT16SZ > ans + ret) return;
	{
		int type = ns_get16(p);
		int rdlen;

		p += 2 * NS_INT16SZ + NS_INT32SZ;
		rdlen = ns_get16(p);
		p += NS_INT16SZ;
		if (type == T_A && rdlen == 4 && p + 4 <= ans + ret) {
			char ab[INET_ADDRSTRLEN];

			inet_ntop(AF_INET, p, ab, sizeof(ab));
			o += snprintf(out + o, olen - (size_t)o, " a=%s", ab);
		}
	}
}

static void
run_net(struct netcase *c)
{
	int udp, tcp = -1, port, ret, e, he, rhe, status, i, o = 0;
	int fam;
	struct trace *t;
	struct __res_state st;
	unsigned char ans[2048];
	pid_t srv;
	char sum[512];
	char line[4096];

	fam = c->ns6 == 1 ? AF_INET6 : AF_INET;
	udp = -1;
	tcp = -1;
	for (int attempt = 0; attempt < 20; attempt++) {
		udp = srv_socket(fam, SOCK_DGRAM, 0);
		if (udp < 0) continue;
		port = srv_port(udp);
		if (port < 0) {
			close(udp);
			udp = -1;
			continue;
		}
		if (c->scenario == SC_TC_NO_TCP)
			break;
		tcp = srv_socket(fam, SOCK_STREAM, port);
		if (tcp >= 0) break;
		close(udp);
		udp = -1;
	}
	if (udp < 0 || (c->scenario != SC_TC_NO_TCP && tcp < 0)) {
		printf("C%02d setup-fail errno=%d\n", cur_id, errno);
		if (udp >= 0) close(udp);
		if (tcp >= 0) close(tcp);
		return;
	}
	t = mmap(NULL, sizeof(*t), PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	if (t == MAP_FAILED) {
		printf("C%02d mmap-fail\n", cur_id);
		close(udp);
		if (tcp >= 0) close(tcp);
		return;
	}
	memset(t, 0, sizeof(*t));

	fflush(stdout);
	srv = fork();
	if (srv == 0) {
		struct srvcfg sc;

		sc.scenario = c->scenario;
		sc.target = c->target;
		serve(udp, tcp, t, &sc);
		_exit(0);
	}
	close(udp);
	if (tcp >= 0) close(tcp);

	memset(&st, 0, sizeof(st));
	if (c->ns6 == 2) {
		st.nscount = 1;
		st.nsaddr_list[0].sin_family = AF_UNSPEC;
		st._vcsock = -1;
		for (int k = 0; k < MAXNS; k++) st._u._ext.nssocks[k] = -1;
	} else {
		res_ninit(&st);
		if (c->ns6 == 1) {
			union res_sockaddr_union u6;

			memset(&u6, 0, sizeof(u6));
			u6.sin6.sin6_family = AF_INET6;
			u6.sin6.sin6_port = htons(port);
			u6.sin6.sin6_addr = in6addr_loopback;
			res_setservers(&st, &u6, 1);
		} else {
			st.nscount = 1;
			memset(&st.nsaddr_list[0], 0,
			    sizeof(st.nsaddr_list[0]));
			st.nsaddr_list[0].sin_family = AF_INET;
			st.nsaddr_list[0].sin_port = htons(port);
			st.nsaddr_list[0].sin_addr.s_addr = htonl(0x7f000001);
		}
	}
	st.retry = c->retry;
	st.retrans = c->retrans;
	st.options |= c->add_options;
	if (c->ignore_tc) st.options |= RES_IGNTC;
	if (c->usevc) st.options |= RES_USEVC;
	if (c->no_defnames) st.options &= ~RES_DEFNAMES;
	if (c->no_dnsrch) st.options &= ~RES_DNSRCH;
	if (c->search) {
		static char dom1[] = "example.test";
		static char dom2[] = "sub.example.test";
		static char dom0[] = "";

		st.ndots = c->ndots;
		if (c->empty_dom) {
			st.dnsrch[0] = dom0;
			st.dnsrch[1] = dom1;
			st.dnsrch[2] = NULL;
		} else {
			st.dnsrch[0] = dom1;
			st.dnsrch[1] = dom2;
			st.dnsrch[2] = NULL;
		}
	}
	if (c->hostalias) {
		const char *td = getenv("TMPDIR");
		char hp[256];
		FILE *hf;

		snprintf(hp, sizeof(hp), "%s/C188-hostaliases",
		    td != NULL ? td : "/tmp");
		hf = fopen(hp, "w");
		if (hf != NULL) {
			fputs("myalias foo.example.test\n", hf);
			fclose(hf);
			setenv("HOSTALIASES", hp, 1);
		}
	}

	memset(ans, 0xAA, sizeof(ans));
	errno = 0;
	h_errno = 0;
	if (c->raw_pad > 0) {
		unsigned char q[1024];
		int qn;

		qn = res_nmkquery(&st, ns_o_query, c->name, C_IN, c->type,
		    NULL, 0, NULL, q, sizeof(q));
		if (qn > 0 && qn + c->raw_pad <= (int)sizeof(q)) {
			memset(q + qn, 0, c->raw_pad);
			qn += c->raw_pad;
		}
		ret = res_nsend(&st, q, qn, ans, c->anslen);
	} else if (c->search) {
		ret = res_nsearch(&st, c->name, C_IN, c->type, ans, c->anslen);
	} else if (c->querydomain) {
		ret = res_nquerydomain(&st, c->name, c->target, C_IN, c->type,
		    ans, c->anslen);
	} else {
		ret = res_nquery(&st, c->name, C_IN, c->type, ans, c->anslen);
	}
	e = errno;
	he = h_errno;
	rhe = st.res_h_errno;
	waitpid(srv, &status, 0);
	summarize_answer(ans, ret, sum, sizeof(sum));

	o += snprintf(line + o, sizeof(line) - (size_t)o, "C%02d q=%d", cur_id,
	    t->n);
	for (i = 0; i < t->n && o < (int)sizeof(line); i++) {
		struct qrec *q = &t->q[i];

		o += snprintf(line + o, sizeof(line) - (size_t)o,
		    " %d=%s/%d/%s/%d/%d/ar%d/opt%d.%d.%d/%s", i,
		    q->transport ? "tcp" : "udp", q->len, q->name,
		    q->qtype, q->qclass, q->arcount, q->optsz, q->optver,
		    q->optflags, hexstr(q->hex, q->hexlen));
		if (q->transport)
			o += snprintf(line + o, sizeof(line) - (size_t)o,
			    "/pfx%d", q->prefix);
	}
	snprintf(line + o, sizeof(line) - (size_t)o,
	    " ret=%d errno=%d h=%d rhe=%d %s", ret, e, he, rhe, sum);
	printf("%s\n", line);
	munmap(t, sizeof(*t));
	res_ndestroy(&st);
}

static struct netcase nc;

static void
case_net(void)
{
	run_net(&nc);
}

#define NET_RUN(id, ...) do { \
	char _lbl[16]; \
	cur_id = (id); \
	snprintf(_lbl, sizeof(_lbl), "C%02d", (id)); \
	fork_label = _lbl; \
	nc = (struct netcase){ __VA_ARGS__ }; \
	forked(case_net); \
} while (0)

/* ------------------------------------------------------------------ */
/* res_nmkquery / res_nopt                                            */

static void
probe_mkquery(void)
{
	static const struct {
		int op, class, type, buflen, datalen;
		const char *name, *data;
	} cases[] = {
		{ ns_o_query, C_IN, T_A, 512, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_AAAA, 512, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_MX, 512, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_TXT, 512, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_PTR, 512, 0, "1.0.0.127.in-addr.arpa", NULL },
		{ ns_o_query, C_CHAOS, T_A, 512, 0, "example.test", NULL },
		{ ns_o_query, C_HS, T_A, 512, 0, "example.test", NULL },
		{ ns_o_query, C_ANY, T_ANY, 512, 0, "example.test", NULL },
		{ ns_o_query, 0x1234, 12345, 512, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_A, 512, 0, "", NULL },
		{ ns_o_query, C_IN, T_A, 512, 0, ".", NULL },
		{ ns_o_query, C_IN, T_A, 512, 0, "a.b.c.d.e.f", NULL },
		{ ns_o_query, C_IN, T_A, 512, 0, "a\\.b.test", NULL },
		{ ns_o_query, C_IN, T_A, 512, 0,
		  "123456789012345678901234567890123456789012345678901234567890123.456789012345678901234567890123456789012345678901234567890123456.789012345678901234567890123456789012345678901234567890123456789.012345678901234567890123456789012345678901234567890123456789",
		  NULL },
		{ ns_o_query, C_IN, T_A, 512, 0,
		  "123456789012345678901234567890123456789012345678901234567890123.456789012345678901234567890123456789012345678901234567890123456.789012345678901234567890123456789012345678901234567890123456789.0123456789012345678901234567890123456789012345678901234567890",
		  NULL },
		{ ns_o_query, C_IN, T_A, 12, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_A, 13, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_A, 11, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_A, 0, 0, "example.test", NULL },
		{ ns_o_query, C_IN, T_A, 512, 0, "example.test", "extra.test" },
		{ ns_o_notify, C_IN, T_SOA, 512, 0, "example.test", NULL },
		{ ns_o_notify, C_IN, T_SOA, 512, 0, "example.test", "extra.test" },
		{ ns_o_update, C_IN, T_A, 512, 0, "example.test", NULL },
		{ ns_o_update, C_IN, T_A, 512, 0, "example.test", "extra.test" },
		{ ns_o_iquery, C_IN, T_A, 512, 0, "example.test", NULL },
		{ ns_o_iquery, C_IN, T_A, 512, 4, "example.test", "\x01\x02\x03\x04" },
		{ ns_o_iquery, C_IN, T_A, 512, 40, "example.test",
		  "0123456789012345678901234567890123456789" },
		{ ns_o_status, C_IN, T_A, 512, 0, "example.test", NULL },
		{ 9, C_IN, T_A, 512, 0, "example.test", NULL },
	};
	struct __res_state st;
	unsigned char buf[4096];
	size_t i;
	int ret;

	memset(&st, 0, sizeof(st));
	st.options = RES_RECURSE;
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		memset(buf, 0xAA, sizeof(buf));
		errno = 0;
		ret = res_nmkquery(&st, cases[i].op, cases[i].name,
		    cases[i].class, cases[i].type,
		    (const unsigned char *)cases[i].data, cases[i].datalen,
		    NULL, buf, cases[i].buflen);
		if (ret >= 2) buf[0] = buf[1] = 0;
		emit("M%02zu op=%d ret=%d errno=%d hex=%s", i, cases[i].op,
		    ret, errno, ret > 0 ? hexstr(buf, ret) : "-");
	}

	errno = 0;
	ret = res_nmkquery(&st, ns_o_query, "example.test", C_IN, T_A,
	    NULL, 0, NULL, NULL, 512);
	emit("M90 null-buffer ret=%d errno=%d", ret, errno);
}

static void
probe_nopt(void)
{
	static const struct {
		int anslen;
		int dnssec;
		int buflen;
	} cases[] = {
		{ 512, 0, 512 }, { 4096, 0, 4096 }, { 0, 0, 512 },
		{ 65535, 0, 512 }, { 1, 0, 512 }, { 512, 1, 512 },
		{ 4096, 1, 4096 }, { 512, 0, 13 }, { 512, 0, 12 },
	};
	struct __res_state st;
	unsigned char buf[4096];
	size_t i;
	int n0, ret;

	memset(&st, 0, sizeof(st));
	st.options = RES_RECURSE | RES_USE_EDNS0;
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		memset(buf, 0xAA, sizeof(buf));
		n0 = res_nmkquery(&st, ns_o_query, "example.test", C_IN, T_A,
		    NULL, 0, NULL, buf, 512);
		if (n0 >= 2) buf[0] = buf[1] = 0;
		st.options &= ~RES_USE_DNSSEC;
		if (cases[i].dnssec) st.options |= RES_USE_DNSSEC;
		errno = 0;
		ret = res_nopt(&st, n0, buf, cases[i].buflen, cases[i].anslen);
		if (ret >= 2) buf[0] = buf[1] = 0;
		emit("N%02zu n0=%d ret=%d errno=%d hex=%s", i, n0, ret, errno,
		    ret > 0 ? hexstr(buf, ret) : "-");
	}
}

/* ------------------------------------------------------------------ */
/* /etc/hosts and netdb                                               */

static void
probe_hosts_file(void)
{
	FILE *f = fopen("/etc/hosts", "r");
	char line[512];
	int n = 0;

	if (f == NULL) {
		emit("G00 hosts=absent errno=%d", errno);
		return;
	}
	while (fgets(line, sizeof(line), f) != NULL && n < 20) {
		char *p = line, *h, *e;

		while (*p == ' ' || *p == '\t') p++;
		if (*p == '#' || *p == '\n' || *p == '\0') continue;
		h = p;
		while (*p && *p != ' ' && *p != '\t' && *p != '\n') p++;
		if (*p) *p++ = '\0';
		while (*p == ' ' || *p == '\t') p++;
		e = p;
		while (*e && *e != ' ' && *e != '\t' && *e != '\n') e++;
		{
			char sep = *e;

			*e = '\0';
			emit("G00 hosts%d addr=%s name=%s", n, h, p);
			(void)sep;
		}
		n++;
	}
	fclose(f);
	if (n == 0) emit("G00 hosts=empty");
}

struct gaicase {
	const char *node, *serv;
	int family, socktype, protocol, flags;
	int canon;
};

static void
fmt_gai(struct addrinfo *ai)
{
	char out[1024];
	int o = 0;
	struct addrinfo *p;

	for (p = ai; p != NULL && o < (int)sizeof(out); p = p->ai_next) {
		char h[256] = "-", s[64] = "-";

		getnameinfo(p->ai_addr, p->ai_addrlen, h, sizeof(h), s, sizeof(s),
		    NI_NUMERICHOST | NI_NUMERICSERV);
		o += snprintf(out + o, sizeof(out) - (size_t)o,
		    " [fam=%d addr=%s:%s st=%d pr=%d%s]", p->ai_family, h, s,
		    p->ai_socktype, p->ai_protocol,
		    p->ai_canonname ? " canon" : "");
	}
	printf("%s", o ? out : " []");
}

static struct gaicase gc;

static void
case_gai(void)
{
	struct addrinfo hints, *ai = NULL;
	int r;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = gc.family;
	hints.ai_socktype = gc.socktype;
	hints.ai_protocol = gc.protocol;
	hints.ai_flags = gc.flags;
	errno = 0;
	r = getaddrinfo(gc.node, gc.serv, &hints, &ai);
	printf("G%02d gai=%d", cur_id, r);
	if (r == 0) {
		fmt_gai(ai);
		if (gc.canon && ai != NULL)
			printf(" canon=%s", ai->ai_canonname ? ai->ai_canonname : "-");
		freeaddrinfo(ai);
	} else {
		printf(" err=%s errno=%d", gai_strerror(r), errno);
	}
	printf("\n");
}

struct hostcase {
	const char *name;
	int af;		/* 0: gethostbyname, else gethostbyname2 */
	int addr;	/* 1: gethostbyaddr from name */
};

static void
print_hostent(struct hostent *he)
{
	printf(" he=%s", he ? "ok" : "null");
	if (he == NULL) {
		printf(" h_errno=%d", h_errno);
		return;
	}
	printf(" name=%s aliases=%d addrtype=%d len=%d addrs=", he->h_name,
	    he->h_aliases && he->h_aliases[0] ? 1 : 0, he->h_addrtype,
	    he->h_length);
	if (he->h_addr_list) {
		for (char **a = he->h_addr_list; *a; a++) {
			char b[INET6_ADDRSTRLEN] = "-";

			inet_ntop(he->h_addrtype, *a, b, sizeof(b));
			printf("%s%s", a == he->h_addr_list ? "" : ",", b);
		}
	}
}

static struct hostcase hc;

static void
case_host(void)
{
	if (hc.addr) {
		struct in_addr a4;
		struct in6_addr a6;
		struct hostent *he;

		errno = 0;
		if (strchr(hc.name, ':') != NULL) {
			inet_pton(AF_INET6, hc.name, &a6);
			he = gethostbyaddr(&a6, sizeof(a6), AF_INET6);
		} else {
			inet_pton(AF_INET, hc.name, &a4);
			he = gethostbyaddr(&a4, sizeof(a4), AF_INET);
		}
		printf("H%02d ghba=%s", cur_id, hc.name);
		print_hostent(he);
	} else {
		struct hostent *he;

		errno = 0;
		he = hc.af ? gethostbyname2(hc.name, hc.af) : gethostbyname(hc.name);
		printf("H%02d ghbn%s=%s", cur_id,
		    hc.af == AF_INET6 ? "2v6" : hc.af == AF_INET ? "2v4" : "",
		    hc.name);
		print_hostent(he);
	}
	printf("\n");
}

static void
probe_netdb(void)
{
	static const struct gaicase gais[] = {
		{ "localhost", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "localhost", "80", AF_UNSPEC, SOCK_STREAM, 0, 0, 0 },
		{ "localhost", NULL, AF_INET, SOCK_DGRAM, 0, 0, 0 },
		{ "localhost", NULL, AF_INET6, 0, 0, 0, 0 },
		{ "localhost", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST, 0 },
		{ "localhost", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME, 1 },
		{ "broadcasthost", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "::1", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "0.0.0.0", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "255.255.255.255", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "::", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ NULL, "80", AF_UNSPEC, 0, 0, AI_PASSIVE, 0 },
		{ NULL, NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "localhost", NULL, AF_UNSPEC, 0, 0, 0x40000000, 0 },
		{ "localhost", "http", AF_UNSPEC, SOCK_STREAM, 0, 0, 0 },
		{ "127.0.0.1", "80", 999, 0, 0, 0, 0 },
		{ "localhost", NULL, AF_UNSPEC, 0, 0, AI_ADDRCONFIG, 0 },
		{ "localhost", "80", AF_INET, SOCK_STREAM, 0, AI_ADDRCONFIG, 0 },
		{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_ADDRCONFIG, 0 },
		{ "localhost", "80", AF_UNSPEC, 0, 0, AI_NUMERICSERV, 0 },
		{ NULL, "80", AF_INET, SOCK_STREAM, 0, AI_PASSIVE | AI_CANONNAME, 1 },
		{ "localhost", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME | AI_NUMERICHOST, 0 },
		{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME, 1 },
		{ "localhost", NULL, AF_INET6, 0, 0, AI_ADDRCONFIG, 0 },
		{ "localhost", NULL, AF_INET, 0, 0, AI_ADDRCONFIG | AI_CANONNAME, 1 },
	};
	static const struct hostcase hosts[] = {
		{ "localhost", 0, 0 },
		{ "localhost", AF_INET6, 0 },
		{ "localhost", AF_INET, 0 },
		{ "broadcasthost", 0, 0 },
		{ "127.0.0.1", 0, 0 },
		{ "localhost.", 0, 0 },
		{ "", 0, 0 },
		{ "127.0.0.1", 0, 1 },
		{ "::1", 0, 1 },
	};
	size_t i;

	probe_hosts_file();
	for (i = 0; i < sizeof(gais) / sizeof(gais[0]); i++) {
		gc = gais[i];
		cur_id = (int)i + 1;
		fork_label = "GAI";
		forked(case_gai);
	}
	for (i = 0; i < sizeof(hosts) / sizeof(hosts[0]); i++) {
		hc = hosts[i];
		cur_id = (int)i + 1;
		fork_label = "HOST";
		forked(case_host);
	}
}

/* ------------------------------------------------------------------ */
/* Query / send cases                                                 */

static void
probe_query_cases(void)
{
	NET_RUN(1, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(2, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 20);
	NET_RUN(3, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 12);
	NET_RUN(4, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 11);
	NET_RUN(5, .scenario = SC_NXDOMAIN, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(6, .scenario = SC_SERVFAIL, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(7, .scenario = SC_EMPTY, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(8, .scenario = SC_FORMERR, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(9, .scenario = SC_REFUSED, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(10, .scenario = SC_NOTIMP, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(11, .scenario = SC_GARBAGE, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(12, .scenario = SC_BADID_THEN_OK, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(13, .scenario = SC_BADQ_THEN_OK, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(14, .scenario = SC_TC_UDP_FULL_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(15, .scenario = SC_TC_UDP_FULL_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512, .ignore_tc = 1);
	NET_RUN(16, .scenario = SC_TC_ALWAYS, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(17, .scenario = SC_TC_ALWAYS, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512, .usevc = 1);
	NET_RUN(18, .scenario = SC_TC_NO_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(19, .scenario = SC_SILENT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(20, .scenario = SC_SILENT, .name = "example.test", .type = T_A,
	    .retry = 2, .retrans = 1, .anslen = 512);
	NET_RUN(21, .scenario = SC_OVERSIZE, .name = "example.test",
	    .type = T_TXT, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(22, .scenario = SC_OVERSIZE, .name = "example.test",
	    .type = T_TXT, .retry = 1, .retrans = 1, .anslen = 2048);
	NET_RUN(23, .scenario = SC_BADQDCOUNT, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(24, .scenario = SC_EDNS_FORMERR, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .add_options = RES_USE_EDNS0);
	NET_RUN(25, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .add_options = RES_USE_EDNS0);
	NET_RUN(26, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512,
	    .add_options = RES_USE_EDNS0 | RES_USE_DNSSEC);
	NET_RUN(27, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 2048, .raw_pad = 300);
	NET_RUN(28, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .usevc = 1);
	NET_RUN(30, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 0, .retrans = 1, .anslen = 512);
	NET_RUN(31, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512,
	    .add_options = RES_USE_EDNS0);
	NET_RUN(32, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 513,
	    .add_options = RES_USE_EDNS0);
	NET_RUN(33, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 1024,
	    .add_options = RES_USE_EDNS0);
	NET_RUN(34, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 4096,
	    .add_options = RES_USE_EDNS0);
	NET_RUN(35, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 65535,
	    .add_options = RES_USE_EDNS0);
	NET_RUN(36, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 0,
	    .add_options = RES_USE_EDNS0);
	NET_RUN(37, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 4096,
	    .add_options = RES_USE_EDNS0 | RES_USE_DNSSEC);
	NET_RUN(38, .scenario = SC_OVERSIZE, .name = "example.test",
	    .type = T_TXT, .retry = 1, .retrans = 1, .anslen = 4096,
	    .add_options = RES_USE_EDNS0);
	NET_RUN(39, .scenario = SC_BADQ_THEN_OK, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .add_options = RES_INSECURE2);
	NET_RUN(40, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .raw_pad = 600);
	NET_RUN(55, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ns6 = 1);
	NET_RUN(56, .scenario = SC_TC_UDP_FULL_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512, .ns6 = 1);
	NET_RUN(57, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ns6 = 2);
}

/* Search-list sequencing: the target name is the only one answered. */
static void
probe_search_cases(void)
{
	NET_RUN(41, .scenario = SC_ANSWER_TARGET, .target = "foo.sub.example.test",
	    .name = "foo", .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .search = 1, .ndots = 1);
	NET_RUN(42, .scenario = SC_ANSWER_TARGET, .target = "foo.example.test",
	    .name = "foo.example.test", .type = T_A, .retry = 1, .retrans = 1,
	    .anslen = 512, .search = 1, .ndots = 1);
	NET_RUN(43, .scenario = SC_ANSWER_TARGET, .target = "foo.example.test",
	    .name = "foo.example.test", .type = T_A, .retry = 1, .retrans = 1,
	    .anslen = 512, .search = 1, .ndots = 5);
	NET_RUN(44, .scenario = SC_ANSWER_TARGET, .target = "foo.example.test",
	    .name = "foo.example.test.", .type = T_A, .retry = 1, .retrans = 1,
	    .anslen = 512, .search = 1, .ndots = 1);
	NET_RUN(45, .scenario = SC_ANSWER_TARGET, .target = "foo.sub.example.test",
	    .name = "foo", .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .search = 1, .ndots = 1, .no_defnames = 1);
	NET_RUN(46, .scenario = SC_ANSWER_TARGET, .target = "foo.sub.example.test",
	    .name = "a.foo", .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .search = 1, .ndots = 1, .no_dnsrch = 1);
	NET_RUN(47, .scenario = SC_NXDOMAIN, .name = "foo", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .search = 1, .ndots = 1);
	NET_RUN(48, .scenario = SC_EMPTY, .name = "foo", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .search = 1, .ndots = 1);
	NET_RUN(49, .scenario = SC_SERVFAIL, .name = "foo", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .search = 1, .ndots = 1);
	NET_RUN(50, .scenario = SC_REFUSED, .name = "foo", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .search = 1, .ndots = 1);
	NET_RUN(51, .scenario = SC_ANSWER, .name = "foo", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .querydomain = 1,
	    .target = "example.test");
	NET_RUN(52, .scenario = SC_ANSWER, .name = "foo.", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .querydomain = 1);
	NET_RUN(53, .scenario = SC_ANSWER, .name = ".", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .querydomain = 1);
	NET_RUN(54, .scenario = SC_ANSWER, .name = "", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .querydomain = 1);
	NET_RUN(58, .scenario = SC_ANSWER_TARGET, .target = "foo.example.test",
	    .name = "foo", .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .search = 1, .ndots = 0);
	NET_RUN(59, .scenario = SC_ANSWER_TARGET,
	    .target = "a.foo.example.test", .name = "a.foo", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .search = 1, .ndots = 2);
	NET_RUN(60, .scenario = SC_ANSWER_TARGET, .target = "a.foo",
	    .name = "a.foo", .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .search = 1, .ndots = 2);
	NET_RUN(61, .scenario = SC_ANSWER_TARGET, .target = "a.foo",
	    .name = "a.foo", .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .search = 1, .ndots = 1);
	NET_RUN(62, .scenario = SC_ANSWER_TARGET, .target = "foo.example.test",
	    .name = "foo", .type = T_A, .retry = 1, .retrans = 1, .anslen = 512,
	    .search = 1, .ndots = 1, .empty_dom = 1);
	NET_RUN(63, .scenario = SC_NXDOMAIN, .name = "foo", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .search = 1, .ndots = 1,
	    .add_options = RES_NOTLDQUERY);
	NET_RUN(64, .scenario = SC_NXDOMAIN, .name = "foo", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .search = 1, .ndots = 1);
	NET_RUN(65, .scenario = SC_ANSWER_TARGET, .target = "foo.example.test",
	    .name = "myalias", .type = T_A, .retry = 1, .retrans = 1,
	    .anslen = 512, .search = 1, .ndots = 1, .hostalias = 1);
}

/* ------------------------------------------------------------------ */
/* Multi-server send: rotation, retry, IPv6 mix, TCP reuse             */

#define MSC_ANSWER 0
#define MSC_SILENT 1
#define MSC_NXDOMAIN 2
#define MSC_REFUSED 3

struct msrv {
	int qcount;
	int nconn;
};

struct mcase {
	int sc0, sc1;
	int retry, retrans, options;
	int calls;
	int tcp;
	int anslen;
	const char *name;
	int mix6;
};

static void
mserve(int udp, int tcp, struct msrv *m, int scenario)
{
	unsigned char buf[2048], rep[2048];
	struct timeval start, now;
	int deadline = 15000;

	gettimeofday(&start, NULL);
	for (;;) {
		struct pollfd pfd[2];
		int nf = 1, ms, pr, elapsed;

		gettimeofday(&now, NULL);
		elapsed = (int)((now.tv_sec - start.tv_sec) * 1000 +
		    (now.tv_usec - start.tv_usec) / 1000);
		if (elapsed >= deadline) break;
		ms = deadline - elapsed;
		pfd[0].fd = udp; pfd[0].events = POLLIN; pfd[0].revents = 0;
		pfd[1].fd = tcp; pfd[1].events = POLLIN; pfd[1].revents = 0;
		if (tcp >= 0) nf = 2;
		pr = poll(pfd, nf, ms);
		if (pr <= 0) continue;
		if (pfd[0].revents & POLLIN) {
			struct sockaddr_storage from;
			socklen_t fl = sizeof(from);
			int n = recvfrom(udp, buf, sizeof(buf), 0,
			    (struct sockaddr *)&from, &fl);

			if (n > 0) {
				struct srvcfg sc;

				m->qcount++;
				if (scenario != MSC_SILENT) {
					int rl;

					sc.scenario = scenario == MSC_NXDOMAIN ?
					    SC_NXDOMAIN : SC_ANSWER;
					sc.target = NULL;
					rl = build_reply(buf, n, rep, sizeof(rep),
					    &sc, 0, 0);
					if (rl > 0)
						sendto(udp, rep, rl, 0,
						    (struct sockaddr *)&from, fl);
				}
			}
		}
		if (nf > 1 && (pfd[1].revents & POLLIN)) {
			int fd = accept(tcp, NULL, NULL);

			if (fd >= 0) {
				m->nconn++;
				for (;;) {
					unsigned char lp[2];
					int len, rl;

					if (read_full(fd, lp, 2) != 2) break;
					len = (lp[0] << 8) | lp[1];
					if (len <= 0 || len > (int)sizeof(buf) ||
					    read_full(fd, buf, len) != len)
						break;
					m->qcount++;
					{
						struct srvcfg sc;

						sc.scenario = scenario ==
						    MSC_NXDOMAIN ? SC_NXDOMAIN :
						    SC_ANSWER;
						sc.target = NULL;
						rl = build_reply(buf, len, rep,
						    sizeof(rep), &sc, 0, 1);
					}
					if (rl > 0) {
						unsigned char ol[2] = {
							(unsigned char)(rl >> 8),
							(unsigned char)rl };

						write_full(fd, ol, 2);
						write_full(fd, rep, rl);
					}
				}
				close(fd);
			}
		}
	}
	_exit(0);
}

static struct mcase mc;

static void
case_multi(void)
{
	int u[2] = { -1, -1 }, t[2] = { -1, -1 }, port[2] = { 0, 0 };
	struct msrv *m;
	pid_t kid[2] = { -1, -1 };
	struct __res_state st;
	unsigned char ans[2048];
	int k, i, ret, e, he, rhe, o;
	int sc[2];
	char line[1024];

	sc[0] = mc.sc0;
	sc[1] = mc.sc1;

	m = mmap(NULL, 2 * sizeof(*m), PROT_READ | PROT_WRITE,
	    MAP_ANON | MAP_SHARED, -1, 0);
	if (m == MAP_FAILED) {
		printf("X%02d mmap-fail\n", cur_id);
		return;
	}
	memset(m, 0, 2 * sizeof(*m));
	for (k = 0; k < 2; k++) {
		int fam = k == 1 && mc.mix6 ? AF_INET6 : AF_INET;

		u[k] = srv_socket(fam, SOCK_DGRAM, 0);
		if (u[k] < 0) break;
		port[k] = srv_port(u[k]);
		if (mc.tcp) {
			t[k] = srv_socket(fam, SOCK_STREAM, port[k]);
			if (t[k] < 0) break;
		}
	}
	if (k < 2) {
		printf("X%02d setup-fail errno=%d\n", cur_id, errno);
		for (k = 0; k < 2; k++) {
			if (u[k] >= 0) close(u[k]);
			if (t[k] >= 0) close(t[k]);
		}
		return;
	}
	/* free refused ports only after every live server is bound */
	for (k = 0; k < 2; k++)
		if (sc[k] == MSC_REFUSED) {
			close(u[k]);
			u[k] = -1;
			if (t[k] >= 0) {
				close(t[k]);
				t[k] = -1;
			}
		}
	for (k = 0; k < 2; k++) {
		if (sc[k] == MSC_REFUSED) continue;
		fflush(stdout);
		kid[k] = fork();
		if (kid[k] == 0) mserve(u[k], t[k], &m[k], sc[k]);
		close(u[k]);
		u[k] = -1;
		if (t[k] >= 0) {
			close(t[k]);
			t[k] = -1;
		}
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	{
		union res_sockaddr_union su[2];

		memset(su, 0, sizeof(su));
		su[0].sin.sin_family = AF_INET;
		su[0].sin.sin_port = htons(port[0]);
		su[0].sin.sin_addr.s_addr = htonl(0x7f000001);
		if (mc.mix6) {
			su[1].sin6.sin6_family = AF_INET6;
			su[1].sin6.sin6_port = htons(port[1]);
			su[1].sin6.sin6_addr = in6addr_loopback;
		} else {
			su[1].sin.sin_family = AF_INET;
			su[1].sin.sin_port = htons(port[1]);
			su[1].sin.sin_addr.s_addr = htonl(0x7f000001);
		}
		res_setservers(&st, su, 2);
	}
	st.retry = mc.retry;
	st.retrans = mc.retrans;
	st.options |= mc.options;
	for (i = 0; i < mc.calls; i++) {
		memset(ans, 0xAA, sizeof(ans));
		errno = 0;
		h_errno = 0;
		ret = res_nquery(&st, mc.name, C_IN, T_A, ans, mc.anslen);
		e = errno;
		he = h_errno;
		rhe = st.res_h_errno;
		o = snprintf(line, sizeof(line),
		    "X%02d call=%d ret=%d errno=%d h=%d rhe=%d", cur_id, i,
		    ret, e, he, rhe);
		o += snprintf(line + o, sizeof(line) - (size_t)o,
		    " s0=%d/%d s1=%d/%d", m[0].qcount, m[0].nconn,
		    m[1].qcount, m[1].nconn);
		{
			union res_sockaddr_union got[MAXNS];
			int ng = res_getservers(&st, got, MAXNS), j, q;

			o += snprintf(line + o, sizeof(line) - (size_t)o, " ord=");
			for (j = 0; j < ng; j++) {
				unsigned short gp =
				    got[j].sin.sin_port;
				int id = 9;

				for (q = 0; q < 2; q++)
					if (gp == htons(port[q])) id = q;
				o += snprintf(line + o,
				    sizeof(line) - (size_t)o, "%d", id);
			}
		}
		printf("%s\n", line);
	}
	for (k = 0; k < 2; k++)
		if (kid[k] > 0) {
			kill(kid[k], SIGKILL);
			waitpid(kid[k], NULL, 0);
		}
	munmap(m, 2 * sizeof(*m));
	res_ndestroy(&st);
}

#define MULTI_RUN(id, ...) do { \
	char _lbl[16]; \
	cur_id = (id); \
	snprintf(_lbl, sizeof(_lbl), "X%02d", (id)); \
	fork_label = _lbl; \
	mc = (struct mcase){ __VA_ARGS__ }; \
	forked(case_multi); \
} while (0)

static void
probe_multi_cases(void)
{
	MULTI_RUN(1, .sc0 = MSC_ANSWER, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 1, .anslen = 512, .name = "example.test");
	MULTI_RUN(2, .sc0 = MSC_SILENT, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 1, .anslen = 512, .name = "example.test");
	MULTI_RUN(3, .sc0 = MSC_SILENT, .sc1 = MSC_SILENT, .retry = 2,
	    .retrans = 1, .calls = 1, .anslen = 512, .name = "example.test");
	MULTI_RUN(4, .sc0 = MSC_REFUSED, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 1, .anslen = 512, .name = "example.test");
	MULTI_RUN(5, .sc0 = MSC_ANSWER, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 3, .anslen = 512, .name = "example.test",
	    .options = RES_ROTATE);
	MULTI_RUN(6, .sc0 = MSC_ANSWER, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 3, .anslen = 512, .name = "example.test",
	    .options = RES_ROTATE | RES_BLAST);
	MULTI_RUN(7, .sc0 = MSC_SILENT, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 1, .anslen = 512, .name = "example.test",
	    .mix6 = 1);
	MULTI_RUN(8, .sc0 = MSC_ANSWER, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 2, .anslen = 512, .name = "example.test",
	    .tcp = 1, .options = RES_USEVC | RES_STAYOPEN);
	MULTI_RUN(9, .sc0 = MSC_ANSWER, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 2, .anslen = 512, .name = "example.test",
	    .tcp = 1, .options = RES_USEVC);
	MULTI_RUN(10, .sc0 = MSC_REFUSED, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 1, .anslen = 512, .name = "example.test",
	    .tcp = 1, .options = RES_USEVC);
	MULTI_RUN(11, .sc0 = MSC_NXDOMAIN, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 1, .anslen = 512, .name = "example.test");
	MULTI_RUN(12, .sc0 = MSC_ANSWER, .sc1 = MSC_ANSWER, .retry = 1,
	    .retrans = 1, .calls = 1, .anslen = 20, .name = "example.test",
	    .tcp = 1, .options = RES_USEVC);
}

/* ------------------------------------------------------------------ */
/* HOSTALIASES / RES_NOALIASES                                        */

struct hacase {
	const char *name;
	int noaliases;
	int setenv;
	int file_missing;
};

static struct hacase hac;

static void
case_hostalias(void)
{
	struct __res_state st;
	char dst[256];
	const char *td, *r;

	td = getenv("TMPDIR");
	if (hac.setenv) {
		char hp[256];
		FILE *hf;

		snprintf(hp, sizeof(hp), "%s/C188-hostaliases",
		    td != NULL ? td : "/tmp");
		if (hac.file_missing) {
			unlink(hp);
		} else {
			hf = fopen(hp, "w");
			if (hf != NULL) {
				fputs("myalias foo.example.test\n"
				    "other.bar baz.example.test\n", hf);
				fclose(hf);
			}
		}
		setenv("HOSTALIASES", hp, 1);
	} else {
		unsetenv("HOSTALIASES");
	}
	memset(&st, 0, sizeof(st));
	if (hac.noaliases) st.options |= RES_NOALIASES;
	memset(dst, 0, sizeof(dst));
	r = res_hostalias(&st, hac.name, dst, sizeof(dst));
	printf("A%02d name=%s r=%s\n", cur_id, hac.name, r != NULL ? r : "-");
}

static void
probe_hostalias(void)
{
	static const struct hacase cases[] = {
		{ "myalias", 0, 1, 0 },
		{ "MYALIAS", 0, 1, 0 },
		{ "unknown", 0, 1, 0 },
		{ "myalias", 1, 1, 0 },
		{ "myalias", 0, 0, 0 },
		{ "myalias", 0, 1, 1 },
		{ "other.bar", 0, 1, 0 },
		{ "myalias.", 0, 1, 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		hac = cases[i];
		cur_id = (int)i + 1;
		fork_label = "HOSTALIAS";
		forked(case_hostalias);
	}
}

/* ------------------------------------------------------------------ */
/*
 * Documented out-of-lane differences: gethostbyaddr's h_aliases comes from
 * libsystem_info's lookup order (the host's mDNSResponder adds the
 * reverse-arpa name as an alias; the guest's file_module answers first with
 * the /etc/hosts alias list, empty here), not from libresolv.  Only the
 * aliases count may differ on these ids; every other field is still
 * compared.  See Docs/compat/C188.md.
 */
static const char *const xl_alias_ids[] = { "H08", "H09", NULL };

static int
same_except_alias_count(const char *a, const char *b)
{
	static const char key[] = "aliases=";
	const char *pa = strstr(a, key), *pb = strstr(b, key);
	const char *da, *db;

	if (pa == NULL || pb == NULL) return 0;
	da = pa + sizeof(key) - 1;
	db = pb + sizeof(key) - 1;
	while (*da >= '0' && *da <= '9') da++;
	while (*db >= '0' && *db <= '9') db++;
	if ((size_t)(pa - a) != (size_t)(pb - b) ||
	    strncmp(a, b, (size_t)(pa - a)) != 0)
		return 0;
	return strcmp(da, db) == 0;
}

static int
xl_alias_line(const char *golden, const char *guest)
{
	size_t i;

	for (i = 0; xl_alias_ids[i] != NULL; i++) {
		size_t l = strlen(xl_alias_ids[i]);

		if (strncmp(golden, xl_alias_ids[i], l) == 0 &&
		    same_except_alias_count(golden, guest))
			return 1;
	}
	return 0;
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];
	/* The host's ObjC fork-safety check only honours the variable when it
	 * is set before the process starts, so restart once with it set. */
	if (getenv("OBJC_DISABLE_INITIALIZE_FORK_SAFETY") == NULL) {
		setenv("OBJC_DISABLE_INITIALIZE_FORK_SAFETY", "YES", 1);
		execvp(argv[0], argv);
	}

	probe_mkquery();
	probe_nopt();
	probe_query_cases();
	probe_search_cases();
	probe_multi_cases();
	probe_hostalias();
	probe_netdb();

	if (golden == NULL) {
		for (i = 0; i < nlines; i++) printf("%s\n", lines[i]);
		return 0;
	}
	{
		FILE *f = fopen(golden, "r");
		char *line = NULL;
		size_t cap = 0, n = 0;
		int bad = 0, xl = 0;

		if (f == NULL) {
			fprintf(stderr, "C188: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (xl_alias_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C188-CHECK NOTE line %zu documented out-of-lane difference (libsystem_info h_aliases)\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C188-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C188-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C188-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
