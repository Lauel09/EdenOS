/*
 * C215: libresolv breadth-7 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice (successor of C210, which covered p_option basics, the
 * 1-2 domain rcode/search matrix, RES_ROTATE, name escapes,
 * HOSTALIASES, sprintrrf malformed rdata, gai hints and error
 * strings; C204 covered parse/print/name helpers and EDNS0 ext
 * rcodes 0/1/3/15/255):
 *   D2 p_option single-bit sweep (incl. bit23 RES_NSID), p_rcode
 *   S2 search try-order: ndots 0/2/3, saved_h_errno precedence,
 *      trailing dot, 3-domain sequences, retry wire counts,
 *      res_nquerydomain corners
 *   E2x EDNS0 negotiation: BADVERS ext16 fallback, TC->TCP with
 *      OPT, DNSSEC DO-bit only, OPT in answer via search fallback
 *   N4 dn_comp with correct dnptrs usage (pointer bytes pinned),
 *      dn_expand/ns_name_ntop exact dstsz boundaries
 *   Q3 res_nmkquery direct: buffer-size and opcode boundaries,
 *      label/total-length limits
 *   H2 gethostbyname/2 and gethostbyaddr length/type corners
 *      (numeric and localhost forms only, host-deterministic)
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
		fprintf(stderr, "C215: out of memory\n");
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
	SC_OPT_EXT, SC_OPT_AN, SC_SEQ, SC_BADVERS_THEN_OK,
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
	case SC_BADVERS_THEN_OK:
		if (qidx == 0) {
			rh->arcount = htons(1);
			if (ro + 11 <= rsize) {
				r[ro++] = 0;
				ns_put16(ns_t_opt, r + ro); ro += 2;
				ns_put16(4096, r + ro); ro += 2;
				ns_put32((16u << 24), r + ro); ro += 4;
				ns_put16(0, r + ro); ro += 2;
			}
		} else {
			rh->ancount = htons(1);
			ro = append_a(r, ro, rsize, a4(192, 0, 2, 61), 300);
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
	if (c->search || c->querydomain) {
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
/* C215 sections: I env-init deep, S rcode/search matrix, M rotate,   */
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

/* ------------------------------------------------------------------ */
/* C215 sections: D2 option/rcode sweep, S2 search try-order,        */
/* E2x EDNS negotiation, N4 compression boundaries, Q3 mkquery,      */
/* H2 gethostbyname family (numeric/localhost only).                 */

#ifndef RES_NSID
#define RES_NSID 0x00800000UL
#endif

/* D2: p_option single-bit sweep + p_rcode sweep. One debug call per
 * printf: unnamed values share a static buffer on both paths. */
static void
case_dbg2(void)
{
	static const int rcodes[] = { -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
	    10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 99, 255, 256 };
	const char *a, *b;
	size_t i;
	int bit;

	for (bit = 0; bit < 32; bit++)
		printf("D%02d bit=%d [%s]\n", bit + 1, bit,
		    p_option((u_long)(1UL << bit)));
	printf("D33 p_option(nsid)=[%s]\n", p_option((u_long)RES_NSID));
	printf("D34 p_option(nsid|edns0)=[%s]\n",
	    p_option((u_long)(RES_NSID | RES_USE_EDNS0)));
	printf("D35 RES_NSID=0x%lx\n", (unsigned long)RES_NSID);
	a = p_option(0x4000UL);
	printf("D36 unk1=[%s]\n", a);
	b = p_option(0x8000UL);
	printf("D37 unk2=[%s] prev=[%s] sameptr=%d\n", b, a, a == b);
	for (i = 0; i < sizeof(rcodes) / sizeof(rcodes[0]); i++)
		printf("R%02d p_rcode(%d)=[%s]\n", (int)i + 1, rcodes[i],
		    p_rcode(rcodes[i]));
}

static void
probe_dbg2(void)
{
	cur_id = 1;
	fork_label = "DBG2";
	forked(case_dbg2);
}

/* S2: search try-order edges beyond the C215 matrix. */
static void
probe_search2(void)
{
	/* ndots=0: dots(0)>=0, as-is tried first, then search list. */
	NET_RUN(1, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 0, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	NET_RUN(2, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 0, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_noerror, ns_r_servfail, ns_r_servfail,
		ns_r_servfail });
	/* ndots=2, name has 2 dots: as-is first; REFUSED on 1st search. */
	NET_RUN(3, .scenario = SC_SEQ, .name = "a.b.c", .type = T_A,
	    .search = 1, .ndots = 2, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_nxdomain, ns_r_refused, ns_r_refused,
		ns_r_refused });
	/* ndots=3, name has 1 dot: search first, final as-is last. */
	NET_RUN(4, .scenario = SC_EMPTY, .name = "a.b", .type = T_A,
	    .search = 1, .ndots = 3, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	/* Initial as-is EMPTY (saved NO_DATA) beats later SERVFAIL. */
	NET_RUN(5, .scenario = SC_SEQ, .name = "a.b", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_noerror, ns_r_servfail, ns_r_servfail,
		ns_r_servfail });
	/* Initial as-is NXDOMAIN (saved) beats later NO_DATA. */
	NET_RUN(6, .scenario = SC_SEQ, .name = "a.b", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_nxdomain, ns_r_noerror, ns_r_noerror,
		ns_r_noerror });
	/* Initial as-is SERVFAIL (saved) beats later NXDOMAIN. */
	NET_RUN(7, .scenario = SC_SEQ, .name = "a.b", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8,
	    .seq = { ns_r_servfail, ns_r_nxdomain, ns_r_nxdomain,
		ns_r_nxdomain });
	/* Trailing dot: as-is only, no search, no final try. */
	NET_RUN(8, .scenario = SC_NXDOMAIN, .name = "x.", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	/* Three domains: SERVFAIL, EMPTY, NXDOMAIN, final ANSWER. */
	NET_RUN(9, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test",
		"deep.example.test" }, .want = 8,
	    .seq = { ns_r_servfail, ns_r_noerror, ns_r_nxdomain, -1 });
	/* Three domains: REFUSED on the second stops everything. */
	NET_RUN(10, .scenario = SC_SEQ, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test",
		"deep.example.test" }, .want = 8,
	    .seq = { ns_r_nxdomain, ns_r_refused, -1, -1 });
	/* Retry count vs FORMERR/SERVFAIL on the wire (single query). */
	NET_RUN(11, .scenario = SC_FORMERR, .name = "example.test",
	    .type = T_A, .retry = 2, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(12, .scenario = SC_SERVFAIL, .name = "example.test",
	    .type = T_A, .retry = 2, .retrans = 1, .anslen = 512, .want = 8);
	/* res_nquerydomain corners. */
	NET_RUN(13, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .querydomain = 1, .target = "example.test", .ndots = 1,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(14, .scenario = SC_NXDOMAIN, .name = "x.y", .type = T_A,
	    .querydomain = 1, .target = "example.test", .ndots = 1,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(15, .scenario = SC_ANSWER, .name = "", .type = T_A,
	    .querydomain = 1, .target = "example.test", .ndots = 1,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(16, .scenario = SC_ANSWER, .name = ".", .type = T_A,
	    .querydomain = 1, .target = "example.test", .ndots = 1,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	NET_RUN(17, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .querydomain = 1, .target = "example.test", .ndots = 2,
	    .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	/* EDNS FORMERR fallback on first search domain, then ANSWER. */
	NET_RUN(18, .scenario = SC_EDNS_FORMERR, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .edns0 = 1, .retry = 1, .retrans = 1,
	    .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
	/* Three domains, all SERVFAIL: search x3 + final as-is. */
	NET_RUN(19, .scenario = SC_SERVFAIL, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test",
		"deep.example.test" }, .want = 8);
}

/* E2x: EDNS0 negotiation against the pinned server. */
static void
probe_edns2(void)
{
	/* BADVERS (ext 16) to EDNS0 query, then plain ANSWER. */
	NET_RUN(1, .scenario = SC_BADVERS_THEN_OK, .name = "example.test",
	    .type = T_A, .edns0 = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .want = 8);
	/* Same reply shape, but client sent no EDNS0. */
	NET_RUN(2, .scenario = SC_BADVERS_THEN_OK, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512, .want = 8);
	/* ext 16 bundled with an answer record. */
	NET_RUN(3, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .edns0 = 1, .retry = 1, .retrans = 1, .anslen = 512, .want = 8,
	    .ext_rcode = 16);
	/* Header SERVFAIL plus ext 16 OPT plus an answer record. */
	NET_RUN(4, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .edns0 = 1, .retry = 1, .retrans = 1, .anslen = 512, .want = 8,
	    .ext_rcode = 16, .hdr_rcode = ns_r_servfail);
	/* TC over UDP falls back to TCP; EDNS0 OPT rides both wires. */
	NET_RUN(5, .scenario = SC_TC_UDP_FULL_TCP, .name = "example.test",
	    .type = T_A, .edns0 = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .want = 8);
	/* DNSSEC DO bit only (no RES_USE_EDNS0 flag in the case). */
	NET_RUN(6, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .dnssec = 1, .retry = 1, .retrans = 1, .anslen = 512, .want = 8,
	    .ext_rcode = 0, .dobit = 0);
	/* OPT pseudo-RR placed in the answer section, ext 16. */
	NET_RUN(7, .scenario = SC_OPT_AN, .name = "example.test", .type = T_A,
	    .edns0 = 1, .retry = 1, .retrans = 1, .anslen = 512, .want = 8,
	    .ext_rcode = 16);
	/* BADVERS in a search: first domain rejected, fallback answers. */
	NET_RUN(8, .scenario = SC_BADVERS_THEN_OK, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .edns0 = 1, .retry = 1, .retrans = 1,
	    .anslen = 512,
	    .dom = { "example.test", "sub.example.test" }, .want = 8);
}

/* N4: compression-pointer boundaries with correct dnptrs usage. */
enum { N4_COMP, N4_EXPAND, N4_NTOP, N4_CHAIN };
struct n4case {
	int kind;
	const char *s;
	const unsigned char *msg;
	int msglen, off, dstsz;
};
static struct n4case n4c;
static const unsigned char w4_esc[] =
	{ 4, 'a', '.', 'b', '\\', 3, 'a', ' ', 'b', 0 };
static const unsigned char w4_name[] =
	{ 3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 4, 't',
	  'e', 's', 't', 0 };
static const unsigned char w4_ptrbeyond[] = { 0xc0, 0x64 };
static const unsigned char w4_ptrroot[] = { 1, 'a', 0xc0, 0x02 };

static void
case_n4(void)
{
	unsigned char buf[1024];
	char out[300];
	int r;

	memset(buf, 0, sizeof(buf));
	memset(out, 0, sizeof(out));
	errno = 0;
	switch (n4c.kind) {
	case N4_COMP: {
		unsigned char *dnptrs[20];
		int n1;

		dnptrs[0] = buf;
		dnptrs[1] = NULL;
		n1 = dn_comp("example.test", buf + 12, sizeof(buf) - 12,
		    dnptrs, dnptrs + 20);
		errno = 0;
		r = dn_comp(n4c.s, buf + 12 + n1, (size_t)n4c.dstsz, dnptrs,
		    dnptrs + 20);
		printf("N%02d comp s=[%s] dstsz=%d r=%d %s hex=%s\n", cur_id,
		    n4c.s, n4c.dstsz, r, errstr(r),
		    hexstr(buf + 12, n1 + (r > 0 ? r : 0)));
		return;
	}
	case N4_EXPAND:
		r = dn_expand(n4c.msg, n4c.msg + n4c.msglen, n4c.msg + n4c.off,
		    out, (size_t)n4c.dstsz);
		printf("N%02d expand dstsz=%d r=%d %s out=%s\n", cur_id,
		    n4c.dstsz, r, errstr(r), r >= 0 ? out : "-");
		return;
	case N4_CHAIN: {
		unsigned char *dnptrs[20];
		int n1, n2;

		dnptrs[0] = buf;
		dnptrs[1] = NULL;
		n1 = dn_comp("example.test", buf + 12, sizeof(buf) - 12,
		    dnptrs, dnptrs + 20);
		n2 = dn_comp("www.example.test", buf + 12 + n1,
		    sizeof(buf) - 12 - n1, dnptrs, dnptrs + 20);
		errno = 0;
		r = dn_comp("mail.www.example.test", buf + 12 + n1 + n2,
		    sizeof(buf) - 12 - n1 - n2, dnptrs, dnptrs + 20);
		printf("N%02d compchain r=%d %s hex=%s\n", cur_id, r, errstr(r),
		    hexstr(buf + 12, n1 + n2 + (r > 0 ? r : 0)));
		return;
	}
	case N4_NTOP:
		r = ns_name_ntop(n4c.msg, out, (size_t)n4c.dstsz);
		printf("N%02d ntop dstsz=%d r=%d %s out=%s\n", cur_id,
		    n4c.dstsz, r, errstr(r), r >= 0 ? out : "-");
		return;
	}
}

static void
probe_n4(void)
{
	static const struct n4case cases[] = {
		{ N4_COMP, "www.example.test", NULL, 0, 0, 256 },
		{ N4_COMP, "www.example.test", NULL, 0, 0, 6 },
		{ N4_COMP, "www.example.test", NULL, 0, 0, 5 },
		{ N4_COMP, "other.test", NULL, 0, 0, 256 },
		{ N4_COMP, "other.test", NULL, 0, 0, 8 },
		{ N4_COMP, "other.test", NULL, 0, 0, 7 },
		{ N4_COMP, "WWW.EXAMPLE.TEST", NULL, 0, 0, 256 },
		{ N4_COMP, "xample.test", NULL, 0, 0, 256 },
		{ N4_COMP, "example.test", NULL, 0, 0, 256 },
		{ N4_COMP, "example.test", NULL, 0, 0, 2 },
		{ N4_COMP, "example.test", NULL, 0, 0, 1 },
		{ N4_COMP, "test", NULL, 0, 0, 256 },
		{ N4_COMP, "a.b.example.test", NULL, 0, 0, 256 },
		{ N4_COMP, ".", NULL, 0, 0, 256 },
		{ N4_COMP, "", NULL, 0, 0, 256 },
		{ N4_COMP, ".", NULL, 0, 0, 1 },
		{ N4_EXPAND, NULL, w4_esc, (int)sizeof(w4_esc), 0, 13 },
		{ N4_EXPAND, NULL, w4_esc, (int)sizeof(w4_esc), 0, 14 },
		{ N4_EXPAND, NULL, w4_name, (int)sizeof(w4_name), 0, 16 },
		{ N4_EXPAND, NULL, w4_name, (int)sizeof(w4_name), 0, 17 },
		{ N4_EXPAND, NULL, w4_ptrbeyond,
		    (int)sizeof(w4_ptrbeyond), 0, 256 },
		{ N4_EXPAND, NULL, w4_ptrroot, (int)sizeof(w4_ptrroot), 0, 256 },
		{ N4_NTOP, NULL, w4_esc, (int)sizeof(w4_esc), 0, 13 },
		{ N4_NTOP, NULL, w4_esc, (int)sizeof(w4_esc), 0, 14 },
		{ N4_NTOP, NULL, w4_name, (int)sizeof(w4_name), 0, 18 },
		{ N4_CHAIN, NULL, NULL, 0, 0, 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		n4c = cases[i];
		cur_id = (int)i + 1;
		fork_label = "NAME4";
		forked(case_n4);
	}
}

/* Q3: res_nmkquery direct: buffer sizes, opcodes, name boundaries. */
static void
case_mkq(void)
{
	struct __res_state st;
	unsigned char q[512];
	char l63[3][64];
	char name254[256], name255[256];
	int r, i, o;
	static const int ops[] = { 0, 1, 2, 3, 4, 5, 15 };

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	for (i = 0; i < 5; i++) {
		static const int szs[] = { 0, 12, 29, 30, 31 };
		char hx[128];

		memset(q, 0xaa, sizeof(q));
		errno = 0;
		r = res_nmkquery(&st, ns_o_query, "example.test", C_IN, T_A,
		    NULL, 0, NULL, q, szs[i]);
		if (r > 0) q[0] = q[1] = 0;
		printf("Q%02d bufsz=%d r=%d %s hex=%s\n", i + 1, szs[i], r,
		    errstr(r), r > 0 ? hexstr(q, (size_t)r) : "-");
		(void)hx;
	}
	for (i = 0; i < 7; i++) {
		memset(q, 0xaa, sizeof(q));
		errno = 0;
		r = res_nmkquery(&st, ops[i], "example.test", C_IN, T_A,
		    NULL, 0, NULL, q, sizeof(q));
		if (r > 0) q[0] = q[1] = 0;
		printf("Q%02d op=%d r=%d %s hex=%s\n", i + 6, ops[i], r,
		    errstr(r), r > 0 ? hexstr(q, r < 30 ? (size_t)r : 30) : "-");
	}
	{
		char l64[80];

		memset(l64, 'a', 64);
		l64[64] = '\0';
		memset(q, 0xaa, sizeof(q));
		errno = 0;
		r = res_nmkquery(&st, ns_o_query, l64, C_IN, T_A, NULL, 0, NULL,
		    q, sizeof(q));
		printf("Q13 label64 r=%d %s\n", r, errstr(r));
	}
	o = 0;
	for (i = 0; i < 3; i++) {
		memset(l63[i], 'a' + i, 63);
		l63[i][63] = '\0';
		memcpy(name254 + o, l63[i], 63);
		o += 63;
		name254[o++] = '.';
	}
	memset(name254 + o, 'd', 61);
	o += 61;
	name254[o] = '\0';
	memcpy(name255, name254, (size_t)o + 1);
	name255[o] = 'e';
	name255[o + 1] = '\0';
	memset(q, 0xaa, sizeof(q));
	errno = 0;
	r = res_nmkquery(&st, ns_o_query, name254, C_IN, T_A, NULL, 0, NULL,
	    q, sizeof(q));
	printf("Q14 wire255 r=%d %s\n", r, errstr(r));
	memset(q, 0xaa, sizeof(q));
	errno = 0;
	r = res_nmkquery(&st, ns_o_query, name255, C_IN, T_A, NULL, 0, NULL,
	    q, sizeof(q));
	printf("Q15 wire255plus1 r=%d %s\n", r, errstr(r));
	memset(q, 0xaa, sizeof(q));
	errno = 0;
	r = res_nmkquery(&st, ns_o_query, "a b.test", C_IN, T_A, NULL, 0, NULL,
	    q, sizeof(q));
	if (r > 0) q[0] = q[1] = 0;
	printf("Q16 space r=%d %s hex=%s\n", r, errstr(r),
	    r > 0 ? hexstr(q, (size_t)r) : "-");
	memset(q, 0xaa, sizeof(q));
	errno = 0;
	r = res_nmkquery(&st, ns_o_query, "example.test", C_IN, T_SRV,
	    (const unsigned char *)"xy", 2, NULL, q, sizeof(q));
	if (r > 0) q[0] = q[1] = 0;
	printf("Q17 srvdata r=%d %s hex=%s\n", r, errstr(r),
	    r > 0 ? hexstr(q, (size_t)r) : "-");
	memset(q, 0xaa, sizeof(q));
	errno = 0;
	r = res_nmkquery(&st, ns_o_query, "EXAMPLE.TEST", 3, T_A, NULL, 0,
	    NULL, q, sizeof(q));
	if (r > 0) q[0] = q[1] = 0;
	printf("Q18 upperclass3 r=%d %s hex=%s\n", r, errstr(r),
	    r > 0 ? hexstr(q, (size_t)r) : "-");
	memset(q, 0xaa, sizeof(q));
	errno = 0;
	r = res_nmkquery(&st, ns_o_query, "", C_IN, T_A, NULL, 0, NULL, q,
	    sizeof(q));
	if (r > 0) q[0] = q[1] = 0;
	printf("Q19 empty r=%d %s hex=%s\n", r, errstr(r),
	    r > 0 ? hexstr(q, (size_t)r) : "-");
	res_ndestroy(&st);
}

static void
probe_mkq(void)
{
	cur_id = 1;
	fork_label = "MKQ";
	forked(case_mkq);
}

/* H2: gethostbyname family, numeric + localhost forms only. */
enum { H2_NAME, H2_NAME2, H2_ADDR };
struct h2case {
	int kind;
	const char *name;	/* H2_ADDR: numeric text of the address */
	int af;			/* H2_NAME2 family / H2_ADDR family */
	int len;		/* H2_ADDR length argument */
};
static struct h2case h2c;

static void
show_h2(struct hostent *h, int he)
{
	char ab[64] = "-";
	int nal = 0;

	if (h != NULL) {
		int i;

		for (i = 0; h->h_aliases != NULL && h->h_aliases[i] != NULL;
		    i++)
			nal++;
		if (h->h_addr_list != NULL && h->h_addr_list[0] != NULL) {
			if (h->h_addrtype == AF_INET)
				inet_ntop(AF_INET, h->h_addr_list[0], ab,
				    sizeof(ab));
			else if (h->h_addrtype == AF_INET6)
				inet_ntop(AF_INET6, h->h_addr_list[0], ab,
				    sizeof(ab));
		}
	}
	printf("H%02d he=%d name=%s type=%d len=%d addr0=%s aliases=%d\n",
	    cur_id, he, h != NULL ? h->h_name : "null",
	    h != NULL ? h->h_addrtype : -1, h != NULL ? h->h_length : -1, ab,
	    nal);
}

static void
case_h2(void)
{
	struct hostent *h = NULL;
	int he;

	h_errno = 0;
	if (h2c.kind == H2_NAME) {
		h = gethostbyname(h2c.name);
	} else if (h2c.kind == H2_NAME2) {
		h = gethostbyname2(h2c.name, h2c.af);
	} else {
		unsigned char addr[16];
		int fam = strchr(h2c.name, ':') != NULL ? AF_INET6 : AF_INET;

		memset(addr, 0, sizeof(addr));
		if (inet_pton(fam, h2c.name, addr) != 1) {
			printf("H%02d badcase\n", cur_id);
			return;
		}
		h = gethostbyaddr(addr, h2c.len, h2c.af);
	}
	he = h_errno;
	show_h2(h, he);
}

static void
probe_h2(void)
{
	static const struct h2case cases[] = {
		{ H2_NAME, "127.0.0.1", 0, 0 },
		{ H2_NAME, "127.1", 0, 0 },
		{ H2_NAME, "0x7f000001", 0, 0 },
		{ H2_NAME, "017700000001", 0, 0 },
		{ H2_NAME, "::1", 0, 0 },
		{ H2_NAME, "", 0, 0 },
		{ H2_NAME, "localhost", 0, 0 },
		{ H2_NAME, "LOCALHOST", 0, 0 },
		{ H2_NAME2, "127.0.0.1", AF_INET6, 0 },
		{ H2_NAME2, "::1", AF_INET, 0 },
		{ H2_NAME2, "::1", AF_INET6, 0 },
		{ H2_NAME2, "127.0.0.1", AF_UNSPEC, 0 },
		{ H2_NAME2, "localhost", AF_INET, 0 },
		{ H2_ADDR, "127.0.0.1", AF_INET, 0 },
		{ H2_ADDR, "127.0.0.1", AF_INET, 8 },
		{ H2_ADDR, "::1", AF_INET6, 0 },
		{ H2_ADDR, "::1", AF_INET6, 4 },
		{ H2_ADDR, "::1", AF_INET6, 16 },
		{ H2_ADDR, "127.0.0.1", AF_INET6, 4 },
		{ H2_ADDR, "::1", AF_INET, 16 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		h2c = cases[i];
		cur_id = (int)i + 1;
		fork_label = "HOST2";
		forked(case_h2);
	}
}

/* ------------------------------------------------------------------ */

/* Documented out-of-lane difference (C194 H02 precedent): the guest
 * resolves "LOCALHOST" via libsystem_info lookup policy where the
 * host rejects it; the same libresolv matches the host on the host. */
static int
xl_line(const char *golden, const char *guest)
{
	if (strncmp(golden, "H08 he=1 name=null",
	    sizeof("H08 he=1 name=null") - 1) == 0 &&
	    strncmp(guest, "H08 he=0 name=localhost",
	    sizeof("H08 he=0 name=localhost") - 1) == 0)
		return 1;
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

	probe_dbg2();
	probe_search2();
	probe_edns2();
	probe_n4();
	probe_mkq();
	probe_h2();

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
			fprintf(stderr, "C215: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C215-CHECK NOTE line %zu documented out-of-lane difference\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C215-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C215-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C215-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
