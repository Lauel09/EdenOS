/*
 * C204: libresolv breadth-5 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice (successor of C194, which covered the name codec, mkquery/nopt
 * buffers, EDNS0, truncation, search/retry, hostalias and res_init env):
 *   P  ns_parse family: ns_initparse/ns_parserr/ns_parserr2/ns_skiprr/
 *      ns_msg_getflag on malformed messages (counts lying, truncated RR,
 *      rdlen overrun, bad owner names, trailing bytes)
 *   R  ns_sprintrr/ns_sprintrrf presentation format for common RR types,
 *      ns_format_ttl, ns_parse_ttl, ns_datetosecs
 *   N2 name helpers not covered before: ns_name_ntol, ns_name_pton2,
 *      ns_name_unpack2, ns_name_rollback, dn_skipname, res_nameinquery,
 *      res_dnok/hnok/mailok/ownok, res_nametotype/nametoclass,
 *      ns_samedomain/ns_subdomain/ns_samename/ns_makecanon
 *   E2 EDNS0 extended-rcode variants: ext values 0/1/3/15/255, reply OPT
 *      versions 1/2, header rcode combined with ext, OPT in answer section
 *   Q2 query corners: qtype 0/ANY, qclass 0/ANY/CH, empty/root/255- and
 *      256-char names, res_nsearch with empty/root names and ndots=-1
 *   V  res_setservers/res_getservers edges (0, small buffer, v6 entry)
 *   G2 getaddrinfo service/port corners and gethostbyaddr bad lengths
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
		fprintf(stderr, "C204: out of memory\n");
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
	SC_OPT_EXT, SC_OPT_AN,
};

struct srvcfg {
	int scenario;
	const char *target;	/* SC_ANSWER_TARGET: only this name is answered */
	int ext_rcode;		/* SC_OPT_EXT: OPT extended rcode */
	int optver;		/* SC_OPT_EXT: OPT version */
	int dobit;		/* SC_OPT_EXT: OPT DO bit */
	int hdr_rcode;		/* SC_OPT_EXT: header rcode (0 = noerror) */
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
	if (c->want > 0 && handled >= c->want) return 1;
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
/* C204 sections: P parse, R print/ttl/date, N2 name helpers,        */
/* E2 EDNS ext-rcode variants, Q2 query corners, V server list,     */
/* G2 getaddrinfo corners.                                           */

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

/* Message builders for P/R (deterministic, query id zeroed in prints). */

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

static int g_off_an0, g_off_an1, g_off_ns0, g_off_ar0, g_off_an1_rdata;

static int
build_msg1(unsigned char *m)
{
	int o = 12;

	memset(m, 0, 512);
	m[2] = 0x85; m[3] = 0x80;
	ns_put16(1, m + 4); ns_put16(2, m + 6);
	ns_put16(1, m + 8); ns_put16(1, m + 10);
	o += put_wire(m + o, "example.test");
	ns_put16(T_A, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	g_off_an0 = o;
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(T_A, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(300, m + o); o += 4;
	ns_put16(4, m + o); o += 2;
	m[o++] = 192; m[o++] = 0; m[o++] = 2; m[o++] = 1;
	g_off_an1 = o;
	o += put_wire(m + o, "www.example.test");
	ns_put16(T_CNAME, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(60, m + o); o += 4;
	ns_put16(2, m + o); o += 2;
	g_off_an1_rdata = o;
	m[o++] = 0xc0; m[o++] = 0x0c;
	g_off_ns0 = o;
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(T_NS, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(3600, m + o); o += 4;
	{
		int wl = put_wire(m + o + 2, "ns1.example.test");

		ns_put16((u_int)wl, m + o); o += 2 + wl;
	}
	g_off_ar0 = o;
	m[o++] = 0;
	ns_put16(ns_t_opt, m + o); o += 2;
	ns_put16(4096, m + o); o += 2;
	ns_put32((1u << 24) | 0x8000u, m + o); o += 4;
	ns_put16(0, m + o); o += 2;
	return o;
}

static int
build_msg2(unsigned char *m)
{
	int o = 12, wl;

	memset(m, 0, 1024);
	m[2] = 0x81; m[3] = 0x80;
	ns_put16(1, m + 4); ns_put16(7, m + 6);
	o += put_wire(m + o, "example.test");
	ns_put16(T_A, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	/* an0 A */
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(T_A, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(300, m + o); o += 4;
	ns_put16(4, m + o); o += 2;
	m[o++] = 192; m[o++] = 0; m[o++] = 2; m[o++] = 9;
	/* an1 AAAA */
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(T_AAAA, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(300, m + o); o += 4;
	ns_put16(16, m + o); o += 2;
	m[o++] = 0x20; m[o++] = 0x01; m[o++] = 0x0d; m[o++] = 0xb8;
	memset(m + o, 0, 11); o += 11;
	m[o++] = 1;
	/* an2 MX */
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(T_MX, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(600, m + o); o += 4;
	wl = put_wire(m + o + 4, "mail.example.test");
	ns_put16((u_int)(2 + wl), m + o);
	ns_put16(10, m + o + 2);
	o += 4 + wl;
	/* an3 SOA */
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(T_SOA, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(600, m + o); o += 4;
	{
		int rstart = o + 2, q = rstart;

		q += put_wire(m + q, "ns1.example.test");
		q += put_wire(m + q, "hostmaster.example.test");
		ns_put32(2026010101u, m + q); q += 4;
		ns_put32(7200, m + q); q += 4;
		ns_put32(3600, m + q); q += 4;
		ns_put32(604800, m + q); q += 4;
		ns_put32(300, m + q); q += 4;
		ns_put16((u_int)(q - rstart), m + o);
		o = q;
	}
	/* an4 TXT */
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(T_TXT, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(120, m + o); o += 4;
	ns_put16(13, m + o); o += 2;
	m[o++] = 5; memcpy(m + o, "hello", 5); o += 5;
	m[o++] = 6; memcpy(m + o, "world!", 6); o += 6;
	/* an5 SRV */
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(T_SRV, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(120, m + o); o += 4;
	wl = put_wire(m + o + 8, "sip.example.test");
	ns_put16((u_int)(6 + wl), m + o);
	ns_put16(5, m + o + 2);
	ns_put16(10, m + o + 4);
	ns_put16(5060, m + o + 6);
	o += 8 + wl;
	/* an6 unknown 65280 */
	m[o++] = 0xc0; m[o++] = 0x0c;
	ns_put16(65280, m + o); o += 2;
	ns_put16(C_IN, m + o); o += 2;
	ns_put32(99, m + o); o += 4;
	ns_put16(4, m + o); o += 2;
	m[o++] = 0xde; m[o++] = 0xad; m[o++] = 0xbe; m[o++] = 0xef;
	return o;
}

struct pcase {
	int kind;	/* 0 initparse 1 parserr 2 parserr2 3 skiprr 4 flags */
	int mut;
	int lenov;	/* -999: full length */
	int sect, rrnum, off;
	int pattern;
};

static struct pcase pc;
static unsigned char pmsg[1024];

static void
apply_mut(unsigned char *m, int full, int mut)
{
	switch (mut) {
	case 1: ns_put16(3, m + 6); break;
	case 2: ns_put16(100, m + g_off_an0 + 10); break;
	case 3: memset(m + full, 0xde, 5); break;
	case 4: ns_put16(0, m + 4); break;
	case 5: ns_put16(0, m + 6); ns_put16(0, m + 8); ns_put16(0, m + 10); break;
	case 6: m[g_off_an0] = 0x41; m[g_off_an0 + 1] = 'a'; break;
	case 7: m[g_off_an0] = 0xc0;
		m[g_off_an0 + 1] = (unsigned char)g_off_an0; break;
	case 9: ns_put16(2, m + 10); break;
	case 10: ns_put16(2, m + 8); break;
	case 11: m[g_off_an1_rdata] = 0xc0;
		m[g_off_an1_rdata + 1] = 0xff; break;
	}
}

static void
case_parse(void)
{
	ns_msg msg;
	ns_rr rr;
	ns_rr2 rr2;
	int full, len, r, i;
	static const char *flagnames[] = {
		"qr", "opcode", "aa", "tc", "rd", "ra", "z", "ad", "cd", "rcode"
	};

	full = build_msg1(pmsg);
	apply_mut(pmsg, full, pc.mut);
	len = pc.lenov == -999 ? full : pc.lenov;
	if (pc.mut == 3 && pc.lenov == -999) len = full + 5;
	errno = 0;
	memset(&msg, 0, sizeof(msg));
	switch (pc.kind) {
	case 0:
		r = ns_initparse(pmsg, len, &msg);
		printf("P%02d initparse mut=%d len=%d r=%d %s counts=%d,%d,%d,%d flags=",
		    cur_id, pc.mut, len, r, errstr(r),
		    ns_msg_count(msg, ns_s_qd), ns_msg_count(msg, ns_s_an),
		    ns_msg_count(msg, ns_s_ns), ns_msg_count(msg, ns_s_ar));
		for (i = 0; i < ns_f_max; i++)
			printf("%s%d", i ? "/" : "", ns_msg_getflag(msg, i));
		printf("\n");
		return;
	case 4:
		memset(pmsg, 0, 12);
		if (pc.pattern == 1) { pmsg[2] = 0xaf; pmsg[3] = 0xdf; }
		r = ns_initparse(pmsg, 12, &msg);
		printf("P%02d flags pat=%d r=%d %s vals=", cur_id, pc.pattern, r,
		    errstr(r));
		for (i = 0; i < ns_f_max; i++)
			printf("%s%d", i ? "," : "", ns_msg_getflag(msg, i));
		printf(" names");
		for (i = 0; i < 10; i++) (void)flagnames[i];
		printf("\n");
		return;
	case 1:
		r = ns_initparse(pmsg, len, &msg);
		if (r == 0) r = ns_parserr(&msg, pc.sect, pc.rrnum, &rr);
		printf("P%02d parserr sect=%d rr=%d r=%d %s", cur_id, pc.sect,
		    pc.rrnum, r, errstr(r));
		if (r == 0)
			printf(" name=%s type=%d class=%d ttl=%lu rdlen=%d rdataoff=%d rdata=%s",
			    rr.name, rr.type, rr.rr_class,
			    (unsigned long)rr.ttl, rr.rdlength,
			    pc.sect == ns_s_qd ? -1 : (int)(rr.rdata - pmsg),
			    pc.sect == ns_s_qd ? "" :
			    hexstr(rr.rdata, rr.rdlength > 32 ? 32 : rr.rdlength));
		printf("\n");
		return;
	case 2:
		r = ns_initparse(pmsg, len, &msg);
		if (r == 0) r = ns_parserr2(&msg, pc.sect, pc.rrnum, &rr2);
		printf("P%02d parserr2 sect=%d rr=%d r=%d %s", cur_id, pc.sect,
		    pc.rrnum, r, errstr(r));
		if (r == 0) {
			char nh[130], rh[80];

			snprintf(nh, sizeof(nh), "%s",
			    hexstr(rr2.nname, rr2.nnamel > 64 ? 64 : rr2.nnamel));
			snprintf(rh, sizeof(rh), "%s",
			    pc.sect == ns_s_qd ? "" :
			    hexstr(rr2.rdata, rr2.rdlength > 32 ? 32 : rr2.rdlength));
			printf(" nname=%s nnamel=%d type=%d class=%d ttl=%u rdlen=%d rdataoff=%d rdata=%s",
			    nh, (int)rr2.nnamel, rr2.type, rr2.rr_class, rr2.ttl,
			    rr2.rdlength,
			    pc.sect == ns_s_qd ? -1 : (int)(rr2.rdata - pmsg), rh);
		}
		printf("\n");
		return;
	case 3:
		r = ns_skiprr(pmsg + pc.off, pmsg + len, pc.sect, pc.rrnum);
		printf("P%02d skiprr mut=%d off=%d sect=%d count=%d r=%d %s\n",
		    cur_id, pc.mut, pc.off, pc.sect, pc.rrnum, r, errstr(r));
		return;
	}
}

static void
probe_parse(void)
{
	static const struct pcase cases[] = {
		{ 0, 0, -999, 0, 0, 0, 0 },
		{ 0, 0, 0, 0, 0, 0, 0 },
		{ 0, 0, 11, 0, 0, 0, 0 },
		{ 0, 0, 12, 0, 0, 0, 0 },
		{ 0, 0, 20, 0, 0, 0, 0 },
		{ 0, 1, -999, 0, 0, 0, 0 },
		{ 0, 2, -999, 0, 0, 0, 0 },
		{ 0, 3, -999, 0, 0, 0, 0 },
		{ 0, 4, -999, 0, 0, 0, 0 },
		{ 0, 5, -999, 0, 0, 0, 0 },
		{ 0, 6, -999, 0, 0, 0, 0 },
		{ 0, 7, -999, 0, 0, 0, 0 },
		{ 0, 9, -999, 0, 0, 0, 0 },
		{ 0, 10, -999, 0, 0, 0, 0 },
		{ 0, 11, -999, 0, 0, 0, 0 },
		{ 4, 0, -999, 0, 0, 0, 1 },
		{ 4, 0, -999, 0, 0, 0, 0 },
		{ 1, 0, -999, ns_s_qd, 0, 0, 0 },
		{ 1, 0, -999, ns_s_qd, 1, 0, 0 },
		{ 1, 0, -999, ns_s_an, 0, 0, 0 },
		{ 1, 0, -999, ns_s_an, 1, 0, 0 },
		{ 1, 0, -999, ns_s_an, 2, 0, 0 },
		{ 1, 0, -999, ns_s_ns, 0, 0, 0 },
		{ 1, 0, -999, ns_s_ns, 1, 0, 0 },
		{ 1, 0, -999, ns_s_ar, 0, 0, 0 },
		{ 1, 0, -999, ns_s_ar, 1, 0, 0 },
		{ 1, 0, -999, 4, 0, 0, 0 },
		{ 1, 0, -999, -1, 0, 0, 0 },
		{ 1, 0, -999, ns_s_an, -1, 0, 0 },
		{ 1, 2, -999, ns_s_an, 0, 0, 0 },
		{ 1, 11, -999, ns_s_an, 1, 0, 0 },
		{ 2, 0, -999, ns_s_an, 0, 0, 0 },
		{ 2, 0, -999, ns_s_an, 1, 0, 0 },
		{ 2, 0, -999, ns_s_ar, 0, 0, 0 },
		{ 2, 0, -999, ns_s_qd, 0, 0, 0 },
		{ 3, 0, -999, ns_s_qd, 1, 12, 0 },
		{ 3, 0, -999, ns_s_an, 1, 0, 0 },
		{ 3, 0, -999, ns_s_an, 2, 0, 0 },
		{ 3, 0, -999, ns_s_ar, 1, 0, 0 },
		{ 3, 0, -999, 4, 1, 0, 0 },
		{ 3, 0, -999, ns_s_an, 9, 0, 0 },
		{ 3, 0, -999, ns_s_an, 0, 0, 0 },
		{ 3, 2, -999, ns_s_an, 1, 0, 0 },
	};
	size_t i;

	/* skiprr start offsets are builder-dependent; patch at runtime. */
	(void)build_msg1(pmsg);
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		pc = cases[i];
		if (pc.kind == 3 && pc.off == 0) pc.off = g_off_an0;
		if (pc.kind == 3 && pc.sect == ns_s_ar) pc.off = g_off_ar0;
		cur_id = (int)i + 1;
		fork_label = "PARSE";
		forked(case_parse);
	}
}

/* ------------------------------------------------------------------ */
/* R: ns_sprintrr / ns_sprintrrf, ns_format_ttl, ns_parse_ttl,      */
/*    ns_datetosecs                                                  */

struct rrcase {
	int msg;	/* 1 or 2 */
	int sect, rrnum;
	int variant;	/* 0 NULL/NULL 1 ctx=owner,org=example.test
			 * 2 ctx=other,org=example.test 3 NULL/example.test
			 * 4 ctx=owner,org="" */
	int buflen;	/* 0: use 1024 via sprintrr; >0 sprintrrf buflen */
};

static struct rrcase rrc;

static void
case_sprint(void)
{
	static unsigned char m[1024];
	ns_msg msg;
	ns_rr rr;
	char buf[1024];
	const char *ctx = NULL, *origin = NULL;
	int len, r;

	len = rrc.msg == 1 ? build_msg1(m) : build_msg2(m);
	memset(&msg, 0, sizeof(msg));
	r = ns_initparse(m, len, &msg);
	if (r == 0) r = ns_parserr(&msg, rrc.sect, rrc.rrnum, &rr);
	if (r == 0 && rrc.variant == 1) { ctx = rr.name; origin = "example.test"; }
	if (r == 0 && rrc.variant == 2) { ctx = "unrelated.test"; origin = "example.test"; }
	if (r == 0 && rrc.variant == 3) { origin = "example.test"; }
	if (r == 0 && rrc.variant == 4) { ctx = rr.name; origin = ""; }
	memset(buf, 0, sizeof(buf));
	errno = 0;
	if (r == 0 && rrc.buflen > 0)
		r = ns_sprintrrf(m, len, rr.name, ns_rr_class(rr), ns_rr_type(rr),
		    ns_rr_ttl(rr), ns_rr_rdata(rr), ns_rr_rdlen(rr), ctx, origin,
		    buf, (size_t)rrc.buflen);
	else if (r == 0)
		r = ns_sprintrr(&msg, &rr, ctx, origin, buf, sizeof(buf));
	printf("R%02d sprint msg=%d sect=%d rr=%d var=%d buflen=%d r=%d %s out=[%s]\n",
	    cur_id, rrc.msg, rrc.sect, rrc.rrnum, rrc.variant, rrc.buflen, r,
	    errstr(r), r >= 0 ? buf : "-");
}

static void
probe_sprint(void)
{
	static const struct rrcase cases[] = {
		{ 2, ns_s_an, 0, 0, 0 }, { 2, ns_s_an, 1, 0, 0 },
		{ 2, ns_s_an, 2, 0, 0 }, { 2, ns_s_an, 3, 0, 0 },
		{ 2, ns_s_an, 4, 0, 0 }, { 2, ns_s_an, 5, 0, 0 },
		{ 2, ns_s_an, 6, 0, 0 },
		{ 2, ns_s_an, 0, 1, 0 }, { 2, ns_s_an, 0, 2, 0 },
		{ 2, ns_s_an, 4, 3, 0 }, { 2, ns_s_an, 0, 4, 0 },
		{ 1, ns_s_ar, 0, 0, 0 }, { 1, ns_s_an, 1, 0, 0 },
		{ 1, ns_s_ns, 0, 1, 0 },
		{ 2, ns_s_an, 0, 0, 8 }, { 2, ns_s_an, 0, 0, 1 },
		{ 2, ns_s_an, 4, 0, 16 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		rrc = cases[i];
		cur_id = (int)i + 1;
		fork_label = "SPRINT";
		forked(case_sprint);
	}
}

static unsigned long ttl_in;
static const char *str_in;
static int ttl_kind;

static void
case_ttl(void)
{
	char buf[64];
	u_long v = 77777;
	u_int32_t secs;
	int err, r;

	errno = 0;
	if (ttl_kind == 0) {
		memset(buf, 0, sizeof(buf));
		r = ns_format_ttl(ttl_in, buf, sizeof(buf));
		printf("T%02d fmt_ttl in=%lu r=%d %s out=%s\n", cur_id, ttl_in, r,
		    errstr(r), r >= 0 ? buf : "-");
	} else if (ttl_kind == 1) {
		r = ns_parse_ttl(str_in, &v);
		printf("T%02d parse_ttl in=%s r=%d %s ttl=%lu\n", cur_id,
		    str_in, r, errstr(r), (unsigned long)v);
	} else {
		err = 777;
		secs = ns_datetosecs(str_in, &err);
		printf("T%02d datetosecs in=%s secs=%lu err=%d\n", cur_id, str_in,
		    (unsigned long)secs, err);
	}
}

static void
probe_ttl(void)
{
	static const unsigned long fmts[] = {
		0, 1, 59, 60, 61, 3599, 3600, 3661, 86400, 604800,
		2147483647UL, 2147483648UL, 4294967295UL, 4294967296UL,
		18446744073709551615UL
	};
	static const char *parses[] = {
		"0", "1", "60", "1h", "1d", "1w", "1y", "1m", "2h30m", " 60",
		"60 ", "-1", "9999999999", "1x", "h", "", "1H", "1D1H",
		"2147483647", "2147483648", "4294967295", "4294967296",
		"1.5h", "007", "1s", "1m30s", "2w3d4h5m6s", "1mo", "0x10",
		"99999999999999999999"
	};
	static const char *dates[] = {
		"19700101000000", "20261216000000", "20260230000000",
		"20261301000000", "20261216235960", "19691231235959", "",
		"20261216", "99991231235959", "00000101000000",
		"abcdefghijklmn", "20260229000000", "20240229000000",
		"2026121600000", "202612160000000"
	};
	size_t i;
	int id = 1;

	for (i = 0; i < sizeof(fmts) / sizeof(fmts[0]); i++, id++) {
		ttl_kind = 0; ttl_in = fmts[i]; cur_id = id;
		fork_label = "TTL"; forked(case_ttl);
	}
	for (i = 0; i < sizeof(parses) / sizeof(parses[0]); i++, id++) {
		ttl_kind = 1; str_in = parses[i]; cur_id = id;
		fork_label = "TTL"; forked(case_ttl);
	}
	for (i = 0; i < sizeof(dates) / sizeof(dates[0]); i++, id++) {
		ttl_kind = 2; str_in = dates[i]; cur_id = id;
		fork_label = "TTL"; forked(case_ttl);
	}
}

/* ------------------------------------------------------------------ */
/* N2: ns_name_ntol / pton2 / unpack2 / rollback, domain predicates, */
/*     res_dnok family, res_nametotype/class, dn_skipname,           */
/*     res_nameinquery                                               */

enum {
	N2_NTOL, N2_PTON2, N2_UNPACK2, N2_ROLLBACK, N2_SKIPNAME, N2_NAMEINQ,
	N2_VALID, N2_TOC, N2_SAME, N2_SUB, N2_SAMENAME, N2_CANON, N2_HALIAS
};

struct n2case {
	int kind;
	const char *a, *b;
	int num1, num2;
	const unsigned char *msg;
	int msglen, off, outsz;
};

static struct n2case n2c;

static const unsigned char w_upper[] =
	{ 3, 'W', 'W', 'W', 7, 'E', 'X', 'A', 'M', 'P', 'L', 'E', 3, 'C', 'O', 'M', 0 };
static const unsigned char w_ptr[] = { 0xc0, 0x04, 0, 0, 3, 'f', 'o', 'o', 0 };
static const unsigned char w_bad[] = { 0x41, 'a', 0 };
static const unsigned char w_trunc[] = { 5, 'a', 'b' };
static const unsigned char w_root[] = { 0 };
static const unsigned char w_loop[] = { 0xc0, 0x00 };
static const unsigned char w_plain[] =
	{ 3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0 };

static void
case_n2(void)
{
	unsigned char buf[1024], wire[1024];
	char out[1200];
	int r, r2;

	memset(buf, 0, sizeof(buf));
	memset(wire, 0, sizeof(wire));
	memset(out, 0, sizeof(out));
	errno = 0;
	switch (n2c.kind) {
	case N2_NTOL:
		r = ns_name_ntol(n2c.msg, buf, (size_t)n2c.outsz);
		printf("N%02d ntol r=%d %s hex=%s\n", cur_id, r, errstr(r),
		    r > 0 ? hexstr(buf, r) : "-");
		return;
	case N2_PTON2: {
		size_t dl = 9999;

		r = ns_name_pton2(n2c.a, buf, (size_t)n2c.outsz, &dl);
		printf("N%02d pton2 s=%s r=%d %s dstlen=%lu hex=%s\n", cur_id, n2c.a,
		    r, errstr(r), (unsigned long)dl,
		    r >= 0 ? hexstr(buf, wirelen(buf)) : "-");
		return;
	}
	case N2_UNPACK2: {
		size_t dl = 9999;

		r = ns_name_unpack2(n2c.msg, n2c.msg + n2c.msglen,
		    n2c.msg + n2c.off, wire, (size_t)n2c.outsz, &dl);
		printf("N%02d unpack2 r=%d %s dstlen=%lu hex=%s\n", cur_id, r,
		    errstr(r), (unsigned long)dl,
		    r > 0 ? hexstr(wire, r) : "-");
		return;
	}
	case N2_ROLLBACK: {
		unsigned char *bufbase = buf;
		const unsigned char *ptrs[6];
		int i;

		for (i = 0; i < 6; i++) ptrs[i] = NULL;
		ptrs[0] = bufbase + 2;
		ptrs[1] = bufbase + 14;
		ptrs[2] = bufbase + 30;
		ns_name_rollback(bufbase + n2c.off, ptrs, ptrs + n2c.num1);
		printf("N%02d rollback src_off=%d n=%d ptrs=", cur_id, n2c.off,
		    n2c.num1);
		for (i = 0; i < 6; i++)
			printf("%s%s", i ? "," : "",
			    ptrs[i] ? "set" : "null");
		printf(" offs=");
		for (i = 0; i < 6; i++)
			printf("%s%d", i ? "," : "",
			    ptrs[i] ? (int)(ptrs[i] - bufbase) : -1);
		printf("\n");
		return;
	}
	case N2_SKIPNAME:
		r = dn_skipname(n2c.msg + n2c.off, n2c.msg + n2c.msglen);
		printf("N%02d dn_skipname r=%d %s\n", cur_id, r, errstr(r));
		return;
	case N2_NAMEINQ: {
		unsigned char m[512];
		int len = build_msg1(m);

		r = res_nameinquery(n2c.a, n2c.num1, n2c.num2, m, m + len);
		printf("N%02d nameinquery name=%s type=%d class=%d r=%d %s\n",
		    cur_id, n2c.a, n2c.num1, n2c.num2, r, errstr(r));
		return;
	}
	case N2_VALID:
		r = res_dnok(n2c.a);
		r2 = res_hnok(n2c.a);
		printf("N%02d valid s=%s dnok=%d hnok=%d mailok=%d ownok=%d\n",
		    cur_id, n2c.a, r, r2, res_mailok(n2c.a), res_ownok(n2c.a));
		return;
	case N2_TOC: {
		int e1 = 777, e2 = 777;
		int t = res_nametotype(n2c.a, &e1);
		int c = res_nametoclass(n2c.a, &e2);

		printf("N%02d nameto s=%s type=%d terr=%d class=%d cerr=%d\n",
		    cur_id, n2c.a, t, e1, c, e2);
		return;
	}
	case N2_SAME:
		printf("N%02d samedomain a=%s b=%s r=%d\n", cur_id, n2c.a, n2c.b,
		    ns_samedomain(n2c.a, n2c.b));
		return;
	case N2_SUB:
		printf("N%02d subdomain a=%s b=%s r=%d\n", cur_id, n2c.a, n2c.b,
		    ns_subdomain(n2c.a, n2c.b));
		return;
	case N2_SAMENAME:
		printf("N%02d samename a=%s b=%s r=%d\n", cur_id, n2c.a, n2c.b,
		    ns_samename(n2c.a, n2c.b));
		return;
	case N2_HALIAS: {
		struct __res_state st;
		const char *rp;

		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		memset(out, 0, sizeof(out));
		errno = 0;
		rp = res_hostalias(&st, n2c.a, out, sizeof(out));
		printf("N%02d hostalias s=[%s] r=%s dst=[%s] %s\n", cur_id, n2c.a,
		    rp != NULL ? rp : "-", out, errstr(rp != NULL ? 0 : -1));
		res_ndestroy(&st);
		return;
	}
	case N2_CANON:
		r = ns_makecanon(n2c.a, out, (size_t)n2c.outsz);
		printf("N%02d makecanon s=%s r=%d %s out=%s\n", cur_id, n2c.a, r,
		    errstr(r), r >= 0 ? out : "-");
		return;
	}
}

static void
probe_n2(void)
{
	static const struct n2case cases[] = {
		{ N2_NTOL, NULL, NULL, 0, 0, w_upper, (int)sizeof(w_upper), 0, 1024 },
		{ N2_NTOL, NULL, NULL, 0, 0, w_ptr, (int)sizeof(w_ptr), 0, 1024 },
		{ N2_NTOL, NULL, NULL, 0, 0, w_bad, (int)sizeof(w_bad), 0, 1024 },
		{ N2_NTOL, NULL, NULL, 0, 0, w_trunc, (int)sizeof(w_trunc), 0, 1024 },
		{ N2_NTOL, NULL, NULL, 0, 0, w_upper, (int)sizeof(w_upper), 0, 5 },
		{ N2_NTOL, NULL, NULL, 0, 0, w_root, (int)sizeof(w_root), 0, 1024 },
		{ N2_PTON2, "example.com", NULL, 0, 0, NULL, 0, 0, 1024 },
		{ N2_PTON2, "example.com.", NULL, 0, 0, NULL, 0, 0, 1024 },
		{ N2_PTON2, "", NULL, 0, 0, NULL, 0, 0, 1024 },
		{ N2_PTON2, ".", NULL, 0, 0, NULL, 0, 0, 1024 },
		{ N2_PTON2, "a..b", NULL, 0, 0, NULL, 0, 0, 1024 },
		{ N2_PTON2, "abc\\", NULL, 0, 0, NULL, 0, 0, 1024 },
		{ N2_PTON2, "example.com", NULL, 0, 0, NULL, 0, 0, 5 },
		{ N2_UNPACK2, NULL, NULL, 0, 0, w_plain, (int)sizeof(w_plain), 0, 1024 },
		{ N2_UNPACK2, NULL, NULL, 0, 0, w_ptr, (int)sizeof(w_ptr), 0, 1024 },
		{ N2_UNPACK2, NULL, NULL, 0, 0, w_loop, (int)sizeof(w_loop), 0, 1024 },
		{ N2_UNPACK2, NULL, NULL, 0, 0, w_plain, (int)sizeof(w_plain), 0, 4 },
		{ N2_ROLLBACK, NULL, NULL, 3, 0, NULL, 0, 2, 0 },
		{ N2_ROLLBACK, NULL, NULL, 3, 0, NULL, 0, 14, 0 },
		{ N2_ROLLBACK, NULL, NULL, 3, 0, NULL, 0, 15, 0 },
		{ N2_ROLLBACK, NULL, NULL, 3, 0, NULL, 0, 31, 0 },
		{ N2_ROLLBACK, NULL, NULL, 6, 0, NULL, 0, 14, 0 },
		{ N2_ROLLBACK, NULL, NULL, 0, 0, NULL, 0, 14, 0 },
		{ N2_SKIPNAME, NULL, NULL, 0, 0, w_plain, (int)sizeof(w_plain), 0, 0 },
		{ N2_SKIPNAME, NULL, NULL, 0, 0, w_ptr, (int)sizeof(w_ptr), 0, 0 },
		{ N2_SKIPNAME, NULL, NULL, 0, 0, w_loop, (int)sizeof(w_loop), 0, 0 },
		{ N2_SKIPNAME, NULL, NULL, 0, 0, w_trunc, (int)sizeof(w_trunc), 0, 0 },
		{ N2_SKIPNAME, NULL, NULL, 0, 0, w_bad, (int)sizeof(w_bad), 0, 0 },
		{ N2_NAMEINQ, "example.test", NULL, T_A, C_IN, NULL, 0, 0, 0 },
		{ N2_NAMEINQ, "EXAMPLE.TEST", NULL, T_A, C_IN, NULL, 0, 0, 0 },
		{ N2_NAMEINQ, "example.test", NULL, T_AAAA, C_IN, NULL, 0, 0, 0 },
		{ N2_NAMEINQ, "example.test", NULL, T_A, C_CHAOS, NULL, 0, 0, 0 },
		{ N2_NAMEINQ, "other.test", NULL, T_A, C_IN, NULL, 0, 0, 0 },
		{ N2_NAMEINQ, "example.test.", NULL, T_A, C_IN, NULL, 0, 0, 0 },
		{ N2_VALID, "example.test", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, "exa_mple.test", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, "-bad.test", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, "bad-.test", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, "9lives.test", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, "a b.test", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, "", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, ".", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, "a..b", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_VALID, "under_score", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_TOC, "A", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_TOC, "a", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_TOC, "AAAA", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_TOC, "bogus", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_TOC, "", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_TOC, "IN", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_SAME, "example.com", "example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAME, "EXAMPLE.com", "example.COM", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAME, "example.com", "ample.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAME, "badexample.com", "example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAME, "", "", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAME, ".", ".", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAME, "example.com.", "example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SUB, "www.example.com", "example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SUB, "example.com", "example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SUB, "example.com", "www.example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SUB, "badexample.com", "example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SUB, "WWW.EXAMPLE.COM", "example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SUB, "", "example.com", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAMENAME, "example.com", "EXAMPLE.COM", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAMENAME, "example.com", "example.com.", 0, 0, NULL, 0, 0, 0 },
		{ N2_SAMENAME, "a.example", "b.example", 0, 0, NULL, 0, 0, 0 },
		{ N2_CANON, "WWW.Example.COM", NULL, 0, 0, NULL, 0, 0, 256 },
		{ N2_CANON, "a b.test", NULL, 0, 0, NULL, 0, 0, 256 },
		{ N2_CANON, "example.com.", NULL, 0, 0, NULL, 0, 0, 256 },
		{ N2_CANON, "WWW.Example.COM", NULL, 0, 0, NULL, 0, 0, 4 },
		{ N2_HALIAS, "", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_HALIAS, ".", NULL, 0, 0, NULL, 0, 0, 0 },
		{ N2_HALIAS, "x", NULL, 0, 0, NULL, 0, 0, 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		n2c = cases[i];
		cur_id = (int)i + 1;
		fork_label = "N2";
		forked(case_n2);
	}
}

/* ------------------------------------------------------------------ */
/* E2: EDNS extended-rcode / version variants                         */

static void
probe_edns2_cases(void)
{
	NET_RUN(1, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 1, .dobit = 1,
	    .dnssec = 1);
	NET_RUN(2, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 0, .dobit = 1,
	    .dnssec = 1);
	NET_RUN(3, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 0);
	NET_RUN(4, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 3);
	NET_RUN(5, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 15);
	NET_RUN(6, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 255);
	NET_RUN(7, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 1, .optver = 1);
	NET_RUN(8, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 1, .optver = 2);
	NET_RUN(9, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 0, .optver = 1,
	    .dobit = 1, .dnssec = 1);
	NET_RUN(10, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 1,
	    .hdr_rcode = ns_r_servfail);
	NET_RUN(11, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 0,
	    .hdr_rcode = ns_r_nxdomain);
	NET_RUN(12, .scenario = SC_OPT_AN, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 1);
}

/* ------------------------------------------------------------------ */
/* Q2: query name/qtype/qclass corners                                */

static char longname255[300];
static char longname256[300];

static void
build_long_str2(char *p, int last)
{
	int i, j;

	for (i = 0; i < 3; i++) {
		if (i) *p++ = '.';
		for (j = 0; j < 63; j++) *p++ = (char)('a' + i);
	}
	*p++ = '.';
	for (j = 0; j < last; j++) *p++ = 'z';
	*p = 0;
}

static void
probe_query2_cases(void)
{
	build_long_str2(longname255, 61);
	build_long_str2(longname256, 62);
	NET_RUN(1, .scenario = SC_ANSWER, .name = "example.test", .type = 0,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(2, .scenario = SC_ANSWER, .name = "example.test", .type = T_ANY,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(3, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .qclass_set = 1, .qclass_val = C_ANY, .retry = 1, .retrans = 1,
	    .anslen = 512);
	NET_RUN(4, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .qclass_set = 1, .qclass_val = 3, .retry = 1, .retrans = 1,
	    .anslen = 512);
	NET_RUN(5, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .qclass_set = 1, .qclass_val = 0, .retry = 1, .retrans = 1,
	    .anslen = 512);
	NET_RUN(6, .scenario = SC_ANSWER, .name = "", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(7, .scenario = SC_ANSWER, .name = ".", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(8, .scenario = SC_ANSWER, .name = longname255, .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(9, .scenario = SC_ANSWER, .name = longname256, .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(10, .scenario = SC_NXDOMAIN, .name = "", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 3);
	NET_RUN(11, .scenario = SC_NXDOMAIN, .name = ".", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 1);
	NET_RUN(12, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = -1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 3);
	NET_RUN(13, .scenario = SC_NXDOMAIN, .name = "", .target = "example.test",
	    .type = T_A, .querydomain = 1, .retry = 1, .retrans = 1,
	    .anslen = 512, .want = 1);
	NET_RUN(14, .scenario = SC_ANSWER, .name = ".example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(15, .scenario = SC_ANSWER, .name = "..", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512);
}

/* ------------------------------------------------------------------ */
/* V: res_setservers / res_getservers edges                           */

struct vcase {
	int kind;
	int n, bufsz;
};

static struct vcase vc;

static void
fmt_server(const union res_sockaddr_union *u, char *out, size_t olen)
{
	char ab[64] = "-";

	if (u->sin.sin_family == AF_INET)
		inet_ntop(AF_INET, &u->sin.sin_addr, ab, sizeof(ab));
	else if (u->sin.sin_family == AF_INET6)
		inet_ntop(AF_INET6, &u->sin6.sin6_addr, ab, sizeof(ab));
	snprintf(out, olen, "fam=%d port=%d addr=%s", u->sin.sin_family,
	    (int)ntohs(u->sin.sin_port), ab);
}

static void
case_servers(void)
{
	struct __res_state st;
	union res_sockaddr_union in[8], outu[8];
	int r, i;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	memset(in, 0, sizeof(in));
	for (i = 0; i < 8; i++) {
		in[i].sin.sin_family = AF_INET;
		in[i].sin.sin_port = htons(5300 + i);
		in[i].sin.sin_addr.s_addr = htonl(0x7f000001 + (u_int32_t)i);
	}
	in[1].sin6.sin6_family = AF_INET6;
	in[1].sin6.sin6_port = htons(5353);
	in[1].sin6.sin6_addr = in6addr_loopback;
	memset(outu, 0, sizeof(outu));
	if (vc.kind == 1) {
		res_setservers(&st, in, vc.n);
	} else if (vc.kind == 2) {
		/* Known ext list first, then hand-fill nsaddr_list/nscount. */
		res_setservers(&st, in, 3);
		st.nscount = 2;
		for (i = 0; i < 3; i++) st.nsaddr_list[i] = in[i + 2].sin;
	}
	r = res_getservers(&st, outu, vc.bufsz);
	printf("V%02d kind=%d setn=%d bufsz=%d r=%d nscount=%d", cur_id, vc.kind,
	    vc.n, vc.bufsz, r, st.nscount);
	for (i = 0; i < r && i < 8; i++) {
		char sb[128];

		fmt_server(&outu[i], sb, sizeof(sb));
		printf(" [%d %s]", i, sb);
	}
	printf("\n");
	res_ndestroy(&st);
}

static void
probe_servers(void)
{
	static const struct vcase cases[] = {
		{ 1, 0, 8 },	/* setservers 0 */
		{ 1, 1, 8 },
		{ 1, 3, 8 },
		{ 1, 8, 8 },	/* includes a v6 entry at idx1 */
		{ 1, 3, 1 },	/* small output buffer */
		{ 1, 3, 0 },
		{ 2, 0, 8 },	/* manual nsaddr_list, no _ext servers */
		{ 1, 2, 2 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		vc = cases[i];
		cur_id = (int)i + 1;
		fork_label = "SERVERS";
		forked(case_servers);
	}
}

/* ------------------------------------------------------------------ */
/* G2: getaddrinfo / gethostbyname corners (small)                    */

struct g2case {
	const char *node, *serv;
	int family, socktype, protocol, flags;
};

static struct g2case g2c;

static void
case_gai2(void)
{
	struct addrinfo hints, *ai = NULL;
	struct addrinfo *p;
	int r;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = g2c.family;
	hints.ai_socktype = g2c.socktype;
	hints.ai_protocol = g2c.protocol;
	hints.ai_flags = g2c.flags;
	errno = 0;
	r = getaddrinfo(g2c.node, g2c.serv, &hints, &ai);
	printf("G%02d gai=%d", cur_id, r);
	if (r == 0) {
		for (p = ai; p != NULL; p = p->ai_next) {
			char h[256] = "-", s[64] = "-";

			getnameinfo(p->ai_addr, p->ai_addrlen, h, sizeof(h), s,
			    sizeof(s), NI_NUMERICHOST | NI_NUMERICSERV);
			printf(" [fam=%d addr=%s:%s st=%d pr=%d]", p->ai_family, h,
			    s, p->ai_socktype, p->ai_protocol);
		}
		freeaddrinfo(ai);
	} else {
		printf(" err=%s errno=%d", gai_strerror(r), errno);
	}
	printf("\n");
}

struct h2case {
	const char *name;
	int af, addr, len_override;
};

static struct h2case h2c;

static void
case_host2(void)
{
	struct hostent *he;

	errno = 0;
	if (h2c.addr) {
		struct in_addr a4;
		struct in6_addr a6;
		int len = h2c.len_override;

		if (strchr(h2c.name, ':') != NULL) {
			inet_pton(AF_INET6, h2c.name, &a6);
			if (len == 0) len = sizeof(a6);
			he = gethostbyaddr(&a6, (socklen_t)len, AF_INET6);
		} else {
			inet_pton(AF_INET, h2c.name, &a4);
			if (len == 0) len = sizeof(a4);
			he = gethostbyaddr(&a4, (socklen_t)len, AF_INET);
		}
		printf("H%02d ghba=%s len=%d he=%s", cur_id, h2c.name, len,
		    he ? "ok" : "null");
	} else {
		he = gethostbyname2(h2c.name, h2c.af);
		printf("H%02d ghbn2 af=%d name=%s he=%s", cur_id, h2c.af, h2c.name,
		    he ? "ok" : "null");
	}
	if (he != NULL) {
		char b[INET6_ADDRSTRLEN] = "-";

		if (he->h_addr_list && he->h_addr_list[0] != NULL)
			inet_ntop(he->h_addrtype, he->h_addr_list[0], b, sizeof(b));
		printf(" name=%s atype=%d len=%d addr0=%s aliases=%d", he->h_name,
		    he->h_addrtype, he->h_length, b,
		    he->h_aliases && he->h_aliases[0] ? 1 : 0);
	} else {
		printf(" h_errno=%d", h_errno);
	}
	printf("\n");
}

static void
probe_netdb2(void)
{
	static const struct g2case gais[] = {
		{ "127.0.0.1", "http", AF_UNSPEC, SOCK_STREAM, 0, 0 },
		{ "127.0.0.1", "domain", AF_UNSPEC, SOCK_DGRAM, 0, 0 },
		{ "127.0.0.1", "0", AF_UNSPEC, SOCK_STREAM, 0, 0 },
		{ "127.0.0.1", "65535", AF_UNSPEC, SOCK_STREAM, 0, 0 },
		{ "127.0.0.1", "65536", AF_UNSPEC, SOCK_STREAM, 0, 0 },
		{ "127.0.0.1", "99999", AF_UNSPEC, SOCK_STREAM, 0, 0 },
		{ "127.0.0.1", "nosuchsvcxyz", AF_UNSPEC, SOCK_STREAM, 0, 0 },
		{ "127.0.0.1", "", AF_UNSPEC, SOCK_STREAM, 0, 0 },
		{ "127.0.0.1", NULL, AF_INET6, 0, 0, AI_V4MAPPED },
		{ "localhost", NULL, AF_INET6, 0, 0, AI_V4MAPPED | AI_ALL },
		{ "localhost", NULL, AF_UNSPEC, SOCK_STREAM, IPPROTO_UDP, 0 },
		{ "localhost", NULL, AF_UNSPEC, 0, IPPROTO_TCP, 0 },
	};
	static const struct h2case hosts[] = {
		{ "127.0.0.1", 0, 1, 3 },
		{ "::1", 0, 1, 4 },
		{ "127.0.0.1", 0, 1, 16 },
		{ "::1", 0, 1, 16 },
		{ "broadcasthost", AF_INET6, 0, 0 },
		{ "broadcasthost", AF_INET, 0, 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(gais) / sizeof(gais[0]); i++) {
		g2c = gais[i];
		cur_id = (int)i + 1;
		fork_label = "GAI2";
		forked(case_gai2);
	}
	for (i = 0; i < sizeof(hosts) / sizeof(hosts[0]); i++) {
		h2c = hosts[i];
		cur_id = (int)i + 1;
		fork_label = "HOST2";
		forked(case_host2);
	}
}

/* ------------------------------------------------------------------ */

/*
 * Documented out-of-lane differences (libsystem_info lookup), filled in
 * only for lines the guest proves different, C194 pattern.  Initially
 * none: every G2/H line must match the host unless the guest run shows
 * a libsystem_info-policy difference.
 */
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

	probe_parse();
	probe_sprint();
	probe_ttl();
	probe_n2();
	probe_edns2_cases();
	probe_query2_cases();
	probe_servers();
	probe_netdb2();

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
			fprintf(stderr, "C204: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C204-CHECK NOTE line %zu documented out-of-lane difference (libsystem_info lookup)\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C204-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C204-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C204-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
