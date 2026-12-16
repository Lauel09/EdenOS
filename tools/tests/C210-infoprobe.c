/*
 * C210: libresolv breadth-6 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice (successor of C204, which covered ns_parse/sprintrr basics,
 * name helpers, EDNS0 variants and search corners):
 *   D  debug/print helpers: p_option, p_secstodate,
 *      dn_count_labels, res_queriesmatch
 *   S  rcode -> h_errno matrix for single queries and res_nsearch
 *      (incl. the C204-noted REFUSED search gap), mixed-rcodes sequences
 *   M  sequential queries on one res_state: RES_ROTATE start order
 *   N3 name codec edges: ntop escapes, pton escapes, expand pointers,
 *      dn_comp seeded at offset with small dst sizes
 *   A2 HOSTALIASES file parsing through res_hostalias
 *   P2 ns_sprintrrf with malformed rdata per RR type
 *   G3 getaddrinfo hints matrix (socktype/protocol/family/flags)
 *   E3 hstrerror/gai_strerror out-of-range codes
 *
 * Each survey case runs in its own child process, so a crash or hang is a
 * pinned line instead of killing the probe.  Lines are "ID key=value ...";
 * --check compares them byte for byte with the host golden.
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

/*
 * The R cases compare environment parsing against the host golden, and the
 * host probe process has no usable dnsinfo.  Define the symbol so the
 * resolver takes the resolv.conf path on both sides: with dnsinfo present,
 * Apple's resolver ignores LOCALDOMAIN and RES_OPTIONS (res_init.c
 * __res_vinit_from_dns), which is not the path the host exercises.
 */
void *
dns_configuration_copy(void)
{
	return (NULL);
}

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
		fprintf(stderr, "C210: out of memory\n");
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
	SC_OPT_EXT, SC_OPT_AN, SC_SEQ,
};

struct srvcfg {
	int scenario;
	const char *target;	/* SC_ANSWER_TARGET: only this name is answered */
	int ext_rcode;		/* SC_OPT_EXT: OPT extended rcode */
	int optver;		/* SC_OPT_EXT: OPT version */
	int dobit;		/* SC_OPT_EXT: OPT DO bit */
	int hdr_rcode;		/* SC_OPT_EXT: header rcode (0 = noerror) */
	int seq[4];		/* SC_SEQ: rcode per query index (-1: answer) */
	int want;		/* stop after this many queries (0: scenario) */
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
	case SC_OPT_EXT:
		if (c->hdr_rcode) rh->rcode = c->hdr_rcode;
		rh->ancount = htons(1);
		ro = append_a(r, ro, rsize, a4(192, 0, 2, 240), 300);
		rh->arcount = htons(1);
		if (ro + 11 <= rsize) {
			r[ro++] = 0;
			ns_put16(ns_t_opt, r + ro); ro += 2;
			ns_put16(4096, r + ro); ro += 2;
			ns_put32(((uint32_t)c->ext_rcode << 24) |
			    ((uint32_t)c->optver << 16) |
			    (c->dobit ? 0x8000u : 0), r + ro); ro += 4;
			ns_put16(0, r + ro); ro += 2;
		}
		break;
	case SC_OPT_AN:
		rh->ancount = htons(1);
		if (ro + 11 <= rsize) {
			r[ro++] = 0;
			ns_put16(ns_t_opt, r + ro); ro += 2;
			ns_put16(4096, r + ro); ro += 2;
			ns_put32(((uint32_t)c->ext_rcode << 24) |
			    ((uint32_t)c->optver << 16) |
			    (c->dobit ? 0x8000u : 0), r + ro); ro += 4;
			ns_put16(0, r + ro); ro += 2;
		}
		break;
	case SC_SEQ: {
		int rc = c->seq[qidx < 4 ? qidx : 3];

		if (rc < 0) {
			rh->ancount = htons(1);
			ro = append_a(r, ro, rsize, a4(192, 0, 2, 250), 300);
		} else {
			rh->rcode = (unsigned short)rc;
		}
		break;
	}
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
	if (c->want > 0) return handled >= c->want;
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
	int edns0;		/* RES_USE_EDNS0 */
	int dnssec;		/* RES_USE_DNSSEC */
	const char *dom[4];	/* search list (NULL-terminated) */
	int ext_rcode, optver, dobit;	/* reply OPT contents */
	int hdr_rcode;		/* header rcode for SC_OPT_EXT (0 = noerror) */
	int qclass_set, qclass_val;	/* override query class */
	int seq[4];		/* SC_SEQ rcodes per query index */
	int want;		/* server: queries to handle before exit */
};

static void summarize_opt(const unsigned char *, int, char *, size_t);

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

		memset(&sc, 0, sizeof(sc));
		sc.scenario = c->scenario;
		sc.target = c->target;
		sc.ext_rcode = c->ext_rcode;
		sc.optver = c->optver;
		sc.dobit = c->dobit;
		sc.hdr_rcode = c->hdr_rcode;
		memcpy(sc.seq, c->seq, sizeof(sc.seq));
		sc.want = c->want;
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
	if (c->edns0) st.options |= RES_USE_EDNS0;
	if (c->dnssec) st.options |= RES_USE_DNSSEC;
	if (c->ignore_tc) st.options |= RES_IGNTC;
	if (c->usevc) st.options |= RES_USEVC;
	if (c->no_defnames) st.options &= ~RES_DEFNAMES;
	if (c->no_dnsrch) st.options &= ~RES_DNSRCH;
	if (c->search) {
		int d;

		st.ndots = c->ndots;
		for (d = 0; d < 3 && c->dom[d] != NULL; d++)
			st.dnsrch[d] = (char *)c->dom[d];
		st.dnsrch[d] = NULL;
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
	{
		int effclass = c->qclass_set ? c->qclass_val : C_IN;

	if (c->raw_pad > 0) {
		unsigned char q[1024];
		int qn;

		qn = res_nmkquery(&st, ns_o_query, c->name, effclass, c->type,
		    NULL, 0, NULL, q, sizeof(q));
		if (qn > 0 && qn + c->raw_pad <= (int)sizeof(q)) {
			memset(q + qn, 0, c->raw_pad);
			qn += c->raw_pad;
		}
		ret = res_nsend(&st, q, qn, ans, c->anslen);
	} else if (c->search) {
		ret = res_nsearch(&st, c->name, effclass, c->type, ans, c->anslen);
	} else if (c->querydomain) {
		ret = res_nquerydomain(&st, c->name, c->target, effclass, c->type,
		    ans, c->anslen);
	} else {
		ret = res_nquery(&st, c->name, effclass, c->type, ans, c->anslen);
	}
	}
	e = errno;
	he = h_errno;
	rhe = st.res_h_errno;
	kill(srv, SIGKILL);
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
	{
		char optsum[128], hsum[16];

		/* h_errno after a successful query depends on one-time
		 * process state on the host, not on the query; pin it only
		 * where the API contract defines it (failures). */
		if (ret > 0) snprintf(hsum, sizeof(hsum), "-");
		else snprintf(hsum, sizeof(hsum), "%d", he);
		summarize_opt(ans, ret, optsum, sizeof(optsum));
		snprintf(line + o, sizeof(line) - (size_t)o,
		    " ret=%d errno=%d h=%s rhe=%d %s%s", ret, e, hsum, rhe, sum,
		    optsum);
	}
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

static const char *
errstr(int r)
{
	static char b[32];

	if (r >= 0) return "err=-";
	snprintf(b, sizeof(b), "err=%d", errno);
	return b;
}

static int
wirelen(const unsigned char *p)
{
	const unsigned char *s = p;

	while (*p != 0) p += 1 + *p;
	return (int)(p - s) + 1;
}

/* ------------------------------------------------------------------ */
/* C210 sections: I env-init deep, S rcode/search matrix, M rotate,   */
/* N3 name codec edges, A2 HOSTALIASES file,                          */
/* P2 sprintrrf malformed rdata, G3 gai hints, E3 error strings.      */

static void
summarize_opt(const unsigned char *ans, int ret, char *out, size_t olen)
{
	ns_msg m;
	ns_rr rr;
	int s, i, o = 0;

	out[0] = '\0';
	if (ret <= 0 || ns_initparse(ans, ret, &m) < 0) return;
	for (s = ns_s_qd; s < ns_s_max; s++) {
		int cnt = ns_msg_count(m, s);

		for (i = 0; i < cnt; i++) {
			unsigned long ttl;

			if (ns_parserr(&m, s, i, &rr) < 0) break;
			if (ns_rr_type(rr) != ns_t_opt) continue;
			ttl = ns_rr_ttl(rr);
			o += snprintf(out + o, olen - (size_t)o,
			    " opt@s%d=%lu/%lu/%lu/%u", s,
			    (ttl >> 24) & 0xff, (ttl >> 16) & 0xff,
			    (ttl >> 15) & 1,
			    (unsigned)ns_rr_class(rr));
		}
	}
}

/* D: debug/print helpers (p_option, p_secstodate,
 * dn_count_labels, res_queriesmatch) - deterministic on both paths. */

static void
case_dbghelp(void)
{
	static const unsigned long optvals[] = {
		0, RES_DEBUG, RES_USEVC, RES_DEFNAMES | RES_DNSRCH,
		RES_DEBUG | RES_USEVC | RES_ROTATE | RES_USE_EDNS0,
		0x80000000UL, 0xffffffffUL, RES_NOCHECKNAME,
	};
	static const unsigned long dates[] = {
		0, 1, 59, 300, 3661, 2147483647UL, 4294967295UL,
		4294967296UL,
	};
	static const char *labels[] = {
		"", ".", "a", "a.b", "a.b.", ".a..b.", "a..b",
	};
	union res_sockaddr_union u;
	char buf[128];
	size_t i;
	int r;

	for (i = 0; i < sizeof(optvals) / sizeof(optvals[0]); i++)
		printf("D%02d p_option(%lu)=[%s]\n", (int)i + 1, optvals[i],
		    p_option(optvals[i]));
	for (i = 0; i < sizeof(dates) / sizeof(dates[0]); i++)
		printf("D%02d p_secstodate(%lu)=[%s]\n", (int)i + 9, dates[i],
		    p_secstodate(dates[i]));
	for (i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
		printf("D%02d dn_count_labels([%s])=%d\n", (int)i + 17,
		    labels[i], dn_count_labels(labels[i]));

	(void)u;
	(void)buf;
	{
		struct __res_state st;
		unsigned char q1[512], q2[512];
		int n1, n2;

		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		n1 = res_nmkquery(&st, ns_o_query, "example.test", C_IN, T_A,
		    NULL, 0, NULL, q1, sizeof(q1));
		memcpy(q2, q1, (size_t)n1);
		r = res_queriesmatch(q1, q1 + n1, q2, q2 + n1);
		printf("D24 qmatch same=%d\n", r);
		q2[0] ^= 0xff;
		r = res_queriesmatch(q1, q1 + n1, q2, q2 + n1);
		printf("D25 qmatch diffid=%d\n", r);
		q2[0] = q1[0];
		q2[13] ^= 0x01;
		r = res_queriesmatch(q1, q1 + n1, q2, q2 + n1);
		printf("D26 qmatch diffname=%d\n", r);
		q2[13] = q1[13];
		r = res_queriesmatch(q1, q1 + n1 - 1, q2, q2 + n1);
		printf("D27 qmatch short1=%d\n", r);
		r = res_queriesmatch(q1, q1 + n1, q2, q2 + n1 - 1);
		printf("D28 qmatch short2=%d\n", r);
		r = res_queriesmatch(q1, q1, q2, q2);
		printf("D29 qmatch zero=%d\n", r);
		n2 = res_nmkquery(&st, ns_o_query, "example.test", C_IN, T_AAAA,
		    NULL, 0, NULL, q2, sizeof(q2));
		r = res_queriesmatch(q1, q1 + n1, q2, q2 + n2);
		printf("D30 qmatch difftype=%d\n", r);
		res_ndestroy(&st);
	}
}

static void
probe_debug_helpers(void)
{
	cur_id = 1;
	fork_label = "DBGHELP";
	forked(case_dbghelp);
}

/* S: single-query and search rcode -> h_errno matrix (REFUSED gap). */

static void
probe_rcode_cases(void)
{
	NET_RUN(1, .scenario = SC_FORMERR, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(2, .scenario = SC_SERVFAIL, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(3, .scenario = SC_NOTIMP, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(4, .scenario = SC_REFUSED, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(5, .scenario = SC_NXDOMAIN, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(6, .scenario = SC_EMPTY, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(7, .scenario = SC_FORMERR, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	NET_RUN(8, .scenario = SC_SERVFAIL, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	NET_RUN(9, .scenario = SC_NOTIMP, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	NET_RUN(10, .scenario = SC_REFUSED, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	NET_RUN(11, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	NET_RUN(12, .scenario = SC_EMPTY, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	NET_RUN(13, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_nxdomain, ns_r_refused, ns_r_refused, ns_r_refused });
	NET_RUN(14, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_refused, ns_r_refused, ns_r_nxdomain, ns_r_nxdomain });
	NET_RUN(15, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_servfail, ns_r_servfail, ns_r_nxdomain, ns_r_nxdomain });
	NET_RUN(16, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_noerror, ns_r_refused, ns_r_refused, ns_r_refused });
	NET_RUN(17, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_nxdomain, ns_r_servfail, ns_r_servfail, ns_r_servfail });
	NET_RUN(18, .scenario = SC_REFUSED, .name = "x.y", .type = T_A,
	    .search = 1, .ndots = 2, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	NET_RUN(19, .scenario = SC_REFUSED, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test" }, .want = 8);
	NET_RUN(20, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_formerr, ns_r_nxdomain, ns_r_nxdomain, -1 });
}

/* M: multi-query RES_ROTATE start-server order across sequential calls. */

struct mcase {
	int rotate;
	int blast;
	int nq;
};

static struct mcase mc;

static void
serve2(int *fds, int nfds)
{
	unsigned char buf[2048], rep[2048];
	struct timeval start, now;
	int i;

	gettimeofday(&start, NULL);
	for (;;) {
		struct pollfd pfd[2];
		int pr, elapsed;

		gettimeofday(&now, NULL);
		elapsed = (int)((now.tv_sec - start.tv_sec) * 1000 +
		    (now.tv_usec - start.tv_usec) / 1000);
		if (elapsed >= 15000) break;
		for (i = 0; i < 2; i++) {
			pfd[i].fd = i < nfds ? fds[i] : -1;
			pfd[i].events = POLLIN;
			pfd[i].revents = 0;
		}
		pr = poll(pfd, 2, 500);
		if (pr <= 0) continue;
		for (i = 0; i < 2 && i < nfds; i++) {
			struct sockaddr_storage from;
			socklen_t fl = sizeof(from);
			int n, rl, ro;
			HEADER *rh;
			struct srvcfg scfg;

			if (!(pfd[i].revents & POLLIN)) continue;
			n = recvfrom(fds[i], buf, sizeof(buf), 0,
			    (struct sockaddr *)&from, &fl);
			if (n <= 0) continue;
			memset(&scfg, 0, sizeof(scfg));
			scfg.scenario = SC_ANSWER;
			rl = build_reply(buf, n, rep, sizeof(rep), &scfg, 10 + i, 0);
			ro = rl;
			(void)ro;
			if (rl > 0) {
				/* low byte already 11+i from qidx 10+i */
				rh = (HEADER *)rep;
				(void)rh;
				sendto(fds[i], rep, rl, 0,
				    (struct sockaddr *)&from, fl);
			}
		}
	}
	_exit(0);
}

static void
case_multi(void)
{
	int fds[2], ports[2], i, q;
	struct __res_state st;
	union res_sockaddr_union u[2];
	pid_t srv;
	int status;

	for (i = 0; i < 2; i++) {
		fds[i] = srv_socket(AF_INET, SOCK_DGRAM, 0);
		if (fds[i] < 0) {
			printf("M%02d setup-fail\n", cur_id);
			return;
		}
		ports[i] = srv_port(fds[i]);
	}
	fflush(stdout);
	srv = fork();
	if (srv == 0) serve2(fds, 2);
	close(fds[0]);
	close(fds[1]);
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	for (i = 0; i < 2; i++) {
		memset(&u[i], 0, sizeof(u[i]));
		u[i].sin.sin_family = AF_INET;
		u[i].sin.sin_port = htons((unsigned short)ports[i]);
		u[i].sin.sin_addr.s_addr = htonl(0x7f000001);
	}
	res_setservers(&st, u, 2);
	st.retry = 1;
	st.retrans = 1;
	if (mc.rotate) st.options |= RES_ROTATE;
	if (mc.blast) st.options |= RES_BLAST;
	printf("M%02d rot=%d blast=%d", cur_id, mc.rotate, mc.blast);
	for (q = 0; q < mc.nq; q++) {
		unsigned char ans[512];
		char ab[INET_ADDRSTRLEN] = "-";
		int ret, he, rhe;
		unsigned char *p = ans + 12;
		int n;

		memset(ans, 0, sizeof(ans));
		errno = 0;
		ret = res_nquery(&st, "example.test", C_IN, T_A, ans,
		    sizeof(ans));
		he = h_errno;
		rhe = st.res_h_errno;
		n = ret >= 12 ? dn_skipname(p, ans + ret) : -1;
		if (n > 0 && ret >= 12 + n + 16) {
			unsigned char *rd = p + n + 4 + 2 + 2 + 2 + 4 + 2;

			if (ret >= (int)(rd - ans) + 4)
				inet_ntop(AF_INET, rd, ab, sizeof(ab));
		}
		printf(" q%d=ret%d:%s/%d/%d ord=", q, ret, ab, he, rhe);
		for (i = 0; i < st.nscount && i < MAXNS; i++) {
			int port = ntohs(st.nsaddr_list[i].sin_port);
			int idx = port == ports[0] ? 0 : port == ports[1] ? 1 : -1;

			printf("%s%d", i ? "," : "", idx);
		}
	}
	printf("\n");
	kill(srv, 9);
	waitpid(srv, &status, 0);
	res_ndestroy(&st);
}

static void
probe_multi(void)
{
	static const struct mcase cases[] = {
		{ 0, 0, 3 },
		{ 1, 0, 3 },
		{ 1, 0, 4 },
		{ 0, 0, 1 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		mc = cases[i];
		cur_id = (int)i + 1;
		fork_label = "MULTI2";
		forked(case_multi);
	}
}

/* N3: name packet edges beyond C194/C210 slices. */

enum {
	N3_EXPAND, N3_NTOP, N3_PTON, N3_SKIP, N3_COMP
};

struct n3case {
	int kind;
	const char *s;
	const unsigned char *msg;
	int msglen, off, dstsz, flag;
};

static struct n3case n3c;

static const unsigned char w_esc1[] =
	{ 4, 'a', '.', 'b', '\\', 3, 'a', ' ', 'b', 0 };
static const unsigned char w_esc2[] =
	{ 3, 0x01, 0x7f, 0xff, 3, '"', '(', ')', 2, ';', ' ', 0 };
static const unsigned char w_ptr_fwd[] =
	{ 0xc0, 0x05, 3, 'f', 'o', 'o', 1, 'x', 0 };
static const unsigned char w_ptr_mid[] =
	{ 3, 'w', 'w', 'w', 0xc0, 0x01 };
static const unsigned char w_ptr_chain[] =
	{ 3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 0,
	  0xc0, 0x00, 0xc0, 0x0d };
static const unsigned char w_loop2[] =
	{ 0xc0, 0x02, 0xc0, 0x00 };
static const unsigned char w_len64[] = { 0x40, 'a', 'b', 0 };
static const unsigned char w_ptr_trunc[] = { 0xc0 };
static const unsigned char w_after_root[] =
	{ 1, 'a', 0, 1, 'b', 0 };
static const unsigned char w_ptr_self[] = { 0xc0, 0x00 };

static void
case_n3(void)
{
	unsigned char buf[1024];
	char out[1200];
	int r;

	memset(buf, 0, sizeof(buf));
	memset(out, 0, sizeof(out));
	errno = 0;
	switch (n3c.kind) {
	case N3_EXPAND:
		r = dn_expand(n3c.msg, n3c.msg + n3c.msglen,
		    n3c.msg + n3c.off, out, (size_t)n3c.dstsz);
		printf("N%02d expand r=%d %s out=%s\n", cur_id, r, errstr(r),
		    r >= 0 ? out : "-");
		return;
	case N3_NTOP:
		r = ns_name_ntop(n3c.msg, out, (size_t)n3c.dstsz);
		printf("N%02d ntop r=%d %s out=%s\n", cur_id, r, errstr(r),
		    r >= 0 ? out : "-");
		return;
	case N3_SKIP:
		r = dn_skipname(n3c.msg + n3c.off, n3c.msg + n3c.msglen);
		printf("N%02d skipname r=%d %s\n", cur_id, r, errstr(r));
		return;
	case N3_PTON:
		r = ns_name_pton(n3c.s, buf, (size_t)n3c.dstsz);
		printf("N%02d pton s=[%s] r=%d %s hex=%s\n", cur_id, n3c.s, r,
		    errstr(r), r >= 0 ? hexstr(buf, wirelen(buf)) : "-");
		return;
	case N3_COMP: {
		unsigned char *dnptrs[8];
		int nd = 0, seedlen;
		unsigned char *seedbuf = buf + 12;

		dnptrs[nd++] = seedbuf;
		dnptrs[1] = NULL;
		seedlen = dn_comp("example.test", seedbuf,
		    sizeof(buf) - 12, dnptrs, dnptrs + 1);
		dnptrs[nd++] = seedbuf + seedlen;
		dnptrs[nd] = NULL;
		errno = 0;
		r = dn_comp(n3c.s, seedbuf + seedlen, (size_t)n3c.dstsz,
		    dnptrs, dnptrs + nd);
		printf("N%02d dn_comp s=%s dstsz=%d seed=%d r=%d %s hex=%s\n",
		    cur_id, n3c.s, n3c.dstsz, seedlen, r, errstr(r),
		    hexstr(seedbuf, seedlen + (r > 0 ? r : 0)));
		return;
	}
	}
}

static void
probe_n3(void)
{
	static unsigned char lab63[80], lab64s[90];
	static const struct n3case cases[] = {
		{ N3_EXPAND, NULL, w_esc1, (int)sizeof(w_esc1), 0, 256, 0 },
		{ N3_EXPAND, NULL, w_esc2, (int)sizeof(w_esc2), 0, 256, 0 },
		{ N3_NTOP, NULL, w_esc1, (int)sizeof(w_esc1), 0, 256, 0 },
		{ N3_NTOP, NULL, w_esc2, (int)sizeof(w_esc2), 0, 256, 0 },
		{ N3_NTOP, NULL, w_esc1, (int)sizeof(w_esc1), 0, 6, 0 },
		{ N3_EXPAND, NULL, w_ptr_fwd, (int)sizeof(w_ptr_fwd), 0, 256, 0 },
		{ N3_EXPAND, NULL, w_ptr_mid, (int)sizeof(w_ptr_mid), 0, 256, 0 },
		{ N3_EXPAND, NULL, w_ptr_chain, (int)sizeof(w_ptr_chain), 15, 256, 0 },
		{ N3_EXPAND, NULL, w_loop2, (int)sizeof(w_loop2), 0, 256, 0 },
		{ N3_EXPAND, NULL, w_len64, (int)sizeof(w_len64), 0, 256, 0 },
		{ N3_EXPAND, NULL, w_ptr_trunc, (int)sizeof(w_ptr_trunc), 0, 256, 0 },
		{ N3_EXPAND, NULL, w_after_root, (int)sizeof(w_after_root), 0, 256, 0 },
		{ N3_EXPAND, NULL, w_ptr_self, (int)sizeof(w_ptr_self), 0, 256, 0 },
		{ N3_EXPAND, NULL, w_esc1, (int)sizeof(w_esc1), 0, 4, 0 },
		{ N3_SKIP, NULL, w_ptr_mid, (int)sizeof(w_ptr_mid), 0, 0, 0 },
		{ N3_SKIP, NULL, w_ptr_fwd, (int)sizeof(w_ptr_fwd), 0, 0, 0 },
		{ N3_SKIP, NULL, w_len64, (int)sizeof(w_len64), 0, 0, 0 },
		{ N3_PTON, "a\\.b.test", NULL, 0, 0, 256, 0 },
		{ N3_PTON, "a\\\\b.test", NULL, 0, 0, 256, 0 },
		{ N3_PTON, "\\032space.test", NULL, 0, 0, 256, 0 },
		{ N3_PTON, "\\256x.test", NULL, 0, 0, 256, 0 },
		{ N3_PTON, "\\99x.test", NULL, 0, 0, 256, 0 },
		{ N3_PTON, "\\", NULL, 0, 0, 256, 0 },
		{ N3_PTON, "\\.", NULL, 0, 0, 256, 0 },
		{ N3_PTON, "a\\032b", NULL, 0, 0, 256, 0 },
		{ N3_PTON, "x\\;y", NULL, 0, 0, 256, 0 },
		{ N3_COMP, "www.example.test", NULL, 0, 0, 256, 0 },
		{ N3_COMP, "other.test", NULL, 0, 0, 256, 0 },
		{ N3_COMP, "example.test", NULL, 0, 0, 20, 0 },
		{ N3_COMP, "www.example.test", NULL, 0, 0, 8, 0 },
		{ N3_COMP, "a\\.b.example.test", NULL, 0, 0, 256, 0 },
	};
	size_t i;
	int j;

	memset(lab63, 'a', 63);
	lab63[63] = '\0';
	memset(lab64s, 'b', 64);
	lab64s[64] = '\0';
	/* appended dynamically below via two extra cases handled inline */
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]) + 2; i++) {
		cur_id = (int)i + 1;
		fork_label = "N3";
		if (i < sizeof(cases) / sizeof(cases[0])) {
			n3c = cases[i];
		} else if (i == sizeof(cases) / sizeof(cases[0])) {
			n3c = (struct n3case){ N3_PTON, (const char *)lab63,
			    NULL, 0, 0, 256, 0 };
		} else {
			n3c = (struct n3case){ N3_PTON, (const char *)lab64s,
			    NULL, 0, 0, 256, 0 };
		}
		(void)j;
		forked(case_n3);
	}
}

/* A2: HOSTALIASES file parsing via res_hostalias. */

struct acase {
	const char *file_content;	/* NULL: missing file */
	const char *name;
	int noaliases;
	int env_empty;
};

static struct acase acc;

static void
case_alias2(void)
{
	struct __res_state st;
	char dst[1024];
	const char *rp, *td;
	char hp[300];
	FILE *hf = NULL;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	if (acc.noaliases) st.options |= RES_NOALIASES;
	td = getenv("TMPDIR");
	snprintf(hp, sizeof(hp), "%s/C210-hostaliases-%ld",
	    td != NULL ? td : "/tmp", (long)getpid());
	if (acc.env_empty) {
		setenv("HOSTALIASES", "", 1);
	} else if (acc.file_content == NULL) {
		setenv("HOSTALIASES", "/nonexistent-c210-hostaliases", 1);
	} else {
		hf = fopen(hp, "w");
		if (hf != NULL) {
			fputs(acc.file_content, hf);
			fclose(hf);
		}
		setenv("HOSTALIASES", hp, 1);
	}
	memset(dst, 0, sizeof(dst));
	errno = 0;
	rp = res_hostalias(&st, acc.name, dst, sizeof(dst));
	printf("A%02d name=[%s] noalias=%d envempty=%d ret=%s dst=[%s]\n",
	    cur_id, acc.name, acc.noaliases, acc.env_empty,
	    rp == NULL ? "null" : rp == dst ? "dst" : "other",
	    rp != NULL ? dst : "-");
	if (hf != NULL) unlink(hp);
	res_ndestroy(&st);
}

static void
probe_alias2(void)
{
	static const struct acase cases[] = {
		{ "myalias foo.example.test\n", "myalias", 0, 0 },
		{ "# comment\nmyalias foo.example.test\n", "myalias", 0, 0 },
		{ "\n\nmyalias\tfoo.example.test\n", "myalias", 0, 0 },
		{ "  myalias foo.example.test\n", "myalias", 0, 0 },
		{ "myalias foo.example.test extra tokens\n", "myalias", 0, 0 },
		{ "myalias FIRST.test\nmyalias SECOND.test\n", "myalias", 0, 0 },
		{ "MyAlias foo.example.test\n", "myalias", 0, 0 },
		{ "myalias foo.example.test.\n", "myalias", 0, 0 },
		{ "myalias foo.example.test", "myalias", 0, 0 },
		{ "myalias\n", "myalias", 0, 0 },
		{ NULL, "myalias", 0, 0 },
		{ "myalias foo.example.test\n", "myalias", 0, 1 },
		{ "myalias foo.example.test\n", "myalias", 1, 0 },
		{ "myalias foo.example.test\r\n", "myalias", 0, 0 },
		{ "myalias foo.example.test\n", "MYALIAS", 0, 0 },
		{ "myalias foo.example.test\n", "myalias.", 0, 0 },
		{ "myalias foo.example.test\n", "foo.myalias", 0, 0 },
		{ "myalias foo.example.test\n", "", 0, 0 },
		{ "   \nmyalias foo.example.test\n", "myalias", 0, 0 },
		{ "other a.test\nmyalias foo.example.test\n", "myalias", 0, 0 },
		{ "myaliasx foo.example.test\n", "myalias", 0, 0 },
		{ "myalias foo.example.test\n", "myaliasx", 0, 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		acc = cases[i];
		cur_id = (int)i + 1;
		fork_label = "ALIAS2";
		forked(case_alias2);
	}
}


static int
put_wire(unsigned char *p, const char *dotted)
{
	const char *s = dotted;
	unsigned char *start = p;

	if (*s == '\0' || (*s == '.' && s[1] == '\0')) {
		*p++ = 0;
		return (int)(p - start);
	}
	while (*s != '\0') {
		unsigned char *lenp = p++;
		int n = 0;

		while (*s != '\0' && *s != '.') {
			*p++ = (unsigned char)*s++;
			n++;
		}
		*lenp = (unsigned char)n;
		if (*s == '.') s++;
	}
	*p++ = 0;
	return (int)(p - start);
}

/* P2: ns_sprintrrf with malformed rdata per type. */

struct p2case {
	int type;
	const unsigned char *rdata;
	int rdlen;
};

static struct p2case p2c;

static void
case_sprint2(void)
{
	static unsigned char m[512];
	static unsigned char rd[64];
	static const unsigned char a4_[4] = { 192, 0, 2, 1 };
	static const unsigned char a3_[3] = { 192, 0, 2 };
	static const unsigned char a5_[5] = { 192, 0, 2, 1, 9 };
	static const unsigned char aaaa15[15] = { 0x20, 0x01, 0x0d, 0xb8 };
	static const unsigned char aaaa17[17] = { 0x20, 0x01, 0x0d, 0xb8,
	    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	static const unsigned char mx1[1] = { 0 };
	static const unsigned char mx2[2] = { 0, 10 };
	static const unsigned char srv5[8] = { 0, 5, 0, 10, 0x13, 0xc4, 1, 'x' };
	static const unsigned char srv6[7] = { 0, 5, 0, 10, 0x13, 0xc4, 0 };
	static const unsigned char txt_over[3] = { 5, 'h', 'i' };
	static const unsigned char txt2[4] = { 0, 2, 'h', 'i' };
	static const unsigned char soa_part[16] = {
	    0xc0, 0x0c, 0xc0, 0x0c, 0, 0, 0, 1, 0, 0 };
	static const unsigned char optdata[6] = { 0, 1, 0, 4, 'a', 'b' };
	static const unsigned char optdata2[4] = { 0, 1, 0, 9 };
	static const unsigned char cname_trunc[3] = { 3, 'a', 'b' };
	static const unsigned char cname_badptr[2] = { 0xc0, 0xff };
	static const unsigned char unk0[1] = { 0 };
	char buf[1024];
	int len, r;

	(void)rd;
	memset(m, 0, sizeof(m));
	memset(buf, 0, sizeof(buf));
	m[2] = 0x85; m[3] = 0x80;
	ns_put16(1, m + 4);
	len = 12;
	len += put_wire(m + len, "example.test");
	ns_put16(T_A, m + len); len += 2;
	ns_put16(C_IN, m + len); len += 2;
	errno = 0;
	r = ns_sprintrrf(m, len, "example.test", C_IN,
	    (unsigned short)p2c.type, 300, p2c.rdata,
	    (unsigned short)p2c.rdlen, NULL, NULL, buf, sizeof(buf));
	printf("P2-%02d type=%d rdlen=%d r=%d %s out=[%s]\n", cur_id, p2c.type,
	    p2c.rdlen, r, errstr(r), r >= 0 ? buf : "-");
	(void)a4_; (void)a3_; (void)a5_; (void)aaaa15; (void)aaaa17;
	(void)mx1; (void)mx2; (void)srv5; (void)srv6; (void)txt_over;
	(void)txt2; (void)soa_part; (void)optdata; (void)optdata2;
	(void)cname_trunc; (void)cname_badptr; (void)unk0;
}

static void
probe_sprint2(void)
{
	static const unsigned char a4d[4] = { 192, 0, 2, 1 };
	static const unsigned char a3d[3] = { 192, 0, 2 };
	static const unsigned char a5d[5] = { 192, 0, 2, 1, 9 };
	static const unsigned char aaaa15d[15] = { 0x20, 0x01, 0x0d, 0xb8 };
	static const unsigned char aaaa17d[17] = { 0x20, 0x01, 0x0d, 0xb8,
	    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	static const unsigned char mx1d[1] = { 0 };
	static const unsigned char mx2d[2] = { 0, 10 };
	static const unsigned char mx3d[3] = { 0, 10, 0 };
	static const unsigned char srv5d[5] = { 0, 5, 0, 10, 0x13 };
	static const unsigned char srv6d[7] = { 0, 5, 0, 10, 0x13, 0xc4, 0 };
	static const unsigned char srv7d[8] = { 0, 5, 0, 10, 0x13, 0xc4, 1, 'x' };
	static const unsigned char txt_overd[3] = { 5, 'h', 'i' };
	static const unsigned char txt0d[1] = { 0 };
	static const unsigned char txt2d[4] = { 0, 2, 'h', 'i' };
	static const unsigned char soa1d[2] = { 0xc0, 0x0c };
	static const unsigned char soa2d[10] = { 0xc0, 0x0c, 0xc0, 0x0c,
	    0, 0, 0, 1, 0, 0 };
	static const unsigned char optd[6] = { 0, 1, 0, 4, 'a', 'b' };
	static const unsigned char optd2[4] = { 0, 1, 0, 9 };
	static const unsigned char cnam1d[3] = { 3, 'a', 'b' };
	static const unsigned char cnam2d[2] = { 0xc0, 0xff };
	static const unsigned char rootd[1] = { 0 };
	static const struct p2case cases[] = {
		{ T_A, a4d, 4 }, { T_A, a3d, 3 }, { T_A, a5d, 5 },
		{ T_A, a4d, 0 },
		{ T_AAAA, aaaa15d, 15 }, { T_AAAA, aaaa17d, 17 },
		{ T_AAAA, aaaa17d, 0 },
		{ T_MX, mx1d, 1 }, { T_MX, mx2d, 2 }, { T_MX, mx3d, 3 },
		{ T_SRV, srv5d, 5 }, { T_SRV, srv6d, 7 }, { T_SRV, srv7d, 8 },
		{ T_TXT, txt_overd, 3 }, { T_TXT, txt0d, 1 }, { T_TXT, txt2d, 4 },
		{ T_SOA, soa1d, 2 }, { T_SOA, soa2d, 10 },
		{ ns_t_opt, optd, 6 }, { ns_t_opt, optd2, 4 },
		{ T_CNAME, cnam1d, 3 }, { T_CNAME, cnam2d, 2 },
		{ T_NS, rootd, 1 }, { T_NS, rootd, 0 },
		{ 65280, a4d, 0 }, { 65280, a4d, 4 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		p2c = cases[i];
		cur_id = (int)i + 1;
		fork_label = "SPRINT2";
		forked(case_sprint2);
	}
}

/* G3: getaddrinfo hints matrix (no errno side effects pinned). */

struct g3case {
	const char *node, *serv;
	int family, socktype, protocol, flags, nullhints;
};

static struct g3case g3c;

static void
case_gai3(void)
{
	struct addrinfo hints, *ai = NULL, *p;
	int r;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = g3c.family;
	hints.ai_socktype = g3c.socktype;
	hints.ai_protocol = g3c.protocol;
	hints.ai_flags = g3c.flags;
	r = getaddrinfo(g3c.node, g3c.serv,
	    g3c.nullhints ? NULL : &hints, &ai);
	printf("G%02d gai=%d", cur_id, r);
	if (r == 0) {
		for (p = ai; p != NULL; p = p->ai_next) {
			char h[256] = "-", s[64] = "-";

			getnameinfo(p->ai_addr, p->ai_addrlen, h, sizeof(h), s,
			    sizeof(s), NI_NUMERICHOST | NI_NUMERICSERV);
			printf(" [fam=%d %s:%s st=%d pr=%d", p->ai_family, h, s,
			    p->ai_socktype, p->ai_protocol);
			if (p->ai_canonname != NULL)
				printf(" canon=%s", p->ai_canonname);
			printf("]");
		}
		freeaddrinfo(ai);
	} else {
		printf(" err=%s", gai_strerror(r));
	}
	printf("\n");
}

static void
probe_gai3(void)
{
	static const struct g3case cases[] = {
		{ "127.0.0.1", "80", AF_UNSPEC, SOCK_STREAM, IPPROTO_UDP, 0, 0 },
		{ "127.0.0.1", "80", AF_UNSPEC, SOCK_DGRAM, IPPROTO_TCP, 0, 0 },
		{ "127.0.0.1", "80", AF_UNSPEC, SOCK_RAW, 0, 0, 0 },
		{ "127.0.0.1", "80", AF_UNSPEC, 999, 0, 0, 0 },
		{ "127.0.0.1", "80", 999, 0, 0, 0, 0 },
		{ "127.0.0.1", "80", AF_INET6, 0, 0, 0, 0 },
		{ "::1", "80", AF_INET, 0, 0, 0, 0 },
		{ "localhost", "80", AF_UNSPEC, 0, 0, AI_NUMERICHOST, 0 },
		{ "127.0.0.1", "http", AF_UNSPEC, 0, 0, AI_NUMERICSERV, 0 },
		{ "127.0.0.1", "80x", AF_UNSPEC, 0, 0, 0, 0 },
		{ "127.0.0.1", "-1", AF_UNSPEC, 0, 0, 0, 0 },
		{ "127.0.0.1", "0x50", AF_UNSPEC, 0, 0, 0, 0 },
		{ NULL, "80", AF_UNSPEC, 0, 0, 0, 0 },
		{ NULL, "80", AF_UNSPEC, 0, 0, AI_PASSIVE, 0 },
		{ "", "80", AF_UNSPEC, 0, 0, 0, 0 },
		{ "", "80", AF_UNSPEC, 0, 0, AI_PASSIVE, 0 },
		{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME, 0 },
		{ "localhost", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME, 0 },
		{ "127.0.0.1", NULL, AF_INET6, 0, 0, AI_V4MAPPED | AI_ALL, 0 },
		{ "::1", NULL, AF_INET, 0, 0, AI_V4MAPPED, 0 },
		{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_ADDRCONFIG, 0 },
		{ "::1", NULL, AF_UNSPEC, 0, 0, AI_ADDRCONFIG, 0 },
		{ "127.0.0.1", "80", 0, 0, 0, 0, 1 },
		{ "256.256.256.256", "80", AF_UNSPEC, 0, 0, 0, 0 },
		{ "127.0.0.1", "80", AF_UNSPEC, SOCK_STREAM, IPPROTO_ICMP, 0, 0 },
		{ "localhost", "80", AF_UNSPEC, 0, 0, AI_V4MAPPED | AI_ALL, 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		g3c = cases[i];
		cur_id = (int)i + 1;
		fork_label = "GAI3";
		forked(case_gai3);
	}
}

/* E3: error strings for out-of-range codes. */

static void
case_err3(void)
{
	static const int codes[] = { -1, 6, 99, -100 };
	int i, c;

	for (i = 0; i < 4; i++) {
		c = codes[i];
		printf("E%02d hstrerror(%d)=[%s]\n", i + 1, c, hstrerror(c));
	}
	for (i = 0; i < 4; i++) {
		c = codes[i];
		printf("E%02d gai_strerror(%d)=[%s]\n", i + 5, c,
		    gai_strerror(c));
	}
#ifdef EAI_BADFLAGS
	printf("E09 gai BADFLAGS=%d [%s]\n", EAI_BADFLAGS,
	    gai_strerror(EAI_BADFLAGS));
#endif
#ifdef EAI_FAMILY
	printf("E10 gai FAMILY=%d [%s]\n", EAI_FAMILY, gai_strerror(EAI_FAMILY));
#endif
#ifdef EAI_SOCKTYPE
	printf("E11 gai SOCKTYPE=%d [%s]\n", EAI_SOCKTYPE,
	    gai_strerror(EAI_SOCKTYPE));
#endif
#ifdef EAI_SERVICE
	printf("E12 gai SERVICE=%d [%s]\n", EAI_SERVICE,
	    gai_strerror(EAI_SERVICE));
#endif
#ifdef EAI_MEMORY
	printf("E13 gai MEMORY=%d [%s]\n", EAI_MEMORY, gai_strerror(EAI_MEMORY));
#endif
#ifdef EAI_NODATA
	printf("E14 gai NODATA=%d [%s]\n", EAI_NODATA, gai_strerror(EAI_NODATA));
#endif
#ifdef EAI_SYSTEM
	printf("E15 gai SYSTEM=%d [%s]\n", EAI_SYSTEM, gai_strerror(EAI_SYSTEM));
#endif
}

static void
probe_err3(void)
{
	cur_id = 1;
	fork_label = "ERR3";
	forked(case_err3);
}

/* ------------------------------------------------------------------ */

static int
xl_line(const char *golden, const char *guest)
{
	(void)golden;
	(void)guest;
	return 0;
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];
	if (getenv("OBJC_DISABLE_INITIALIZE_FORK_SAFETY") == NULL) {
		setenv("OBJC_DISABLE_INITIALIZE_FORK_SAFETY", "YES", 1);
		execvp(argv[0], argv);
	}

	probe_debug_helpers();
	probe_rcode_cases();
	probe_multi();
	probe_n3();
	probe_alias2();
	probe_sprint2();
	probe_gai3();
	probe_err3();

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
			fprintf(stderr, "C210: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C210-CHECK NOTE line %zu documented out-of-lane difference\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C210-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C210-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C210-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
