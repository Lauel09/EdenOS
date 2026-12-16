/*
 * C194: libresolv breadth-4 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice (successor of C188, which covered the query path, rotation/retry,
 * EDNS0 payload edges, search extras, res_hostalias and getaddrinfo flags):
 *   N  DNS name codec edges: dn_comp/dn_expand and ns_name_*
 *      (compression loops, forward pointers, max length 255/256, escapes,
 *      buffer edges, bad label bits, truncated names)
 *   Q  res_nmkquery / res_nopt / res_nopt_rdata buffer edges (exact fit,
 *      one short, opcodes, qtype/qclass 0, DNSSEC DO bit)
 *   E  EDNS0 DO bit on the wire and extended rcode in the reply OPT
 *   T  truncation: TC bit, RES_IGNTC, RES_USEVC, TCP fallback
 *   S  res_nsearch / res_nquerydomain sequencing with a 3-domain search
 *      list, RES_DNSRCH / RES_DEFNAMES combinations, trailing dot
 *   X  multi-server retry ordering: RES_ROTATE, RES_BLAST over 3 servers
 *   A  res_hostalias / RES_NOALIASES edges
 *   R  res_init environment parsing: LOCALDOMAIN, RES_OPTIONS (deltas from
 *      the process baseline, so /etc/resolv.conf contents do not leak)
 *   H  herror / hstrerror text
 *   G  getaddrinfo / gethostbyname family corners against /etc/hosts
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
	SC_OPT_EXT,
};

struct srvcfg {
	int scenario;
	const char *target;	/* SC_ANSWER_TARGET: only this name is answered */
	int ext_rcode;		/* SC_OPT_EXT: OPT extended rcode */
	int optver;		/* SC_OPT_EXT: OPT version */
	int dobit;		/* SC_OPT_EXT: OPT DO bit */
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

/* ------------------------------------------------------------------ */
/* DNS name codec edges (dn_comp/dn_expand, ns_name_*)                */

static const unsigned char nm_loop[] = { 0xc0, 0x00 };
static const unsigned char nm_fwd[] =
    { 0xc0, 0x04, 0x00, 0x00, 3, 'f', 'o', 'o', 0 };
static const unsigned char nm_chain[] = { 3, 'a', 'b', 'c', 0xc0, 0x00 };
static const unsigned char nm_chain2[] =
    { 3, 'a', 'b', 'c', 0xc0, 0x06, 3, 'x', 'y', 'z', 0 };
static const unsigned char nm_badlabel[] = { 0x41, 'a', 0 };
static const unsigned char nm_trunc[] = { 5, 'a', 'b' };
static const unsigned char nm_noroot[] = { 1, 'a' };
static const unsigned char nm_ptr_end[] = { 0xc0, 0xff };
static const unsigned char nm_esc[] =
    { 5, '.', '\\', ' ', 0x7f, 0xff, 0 };
static const unsigned char nm_root[] = { 0 };
static const unsigned char nm_plain[] =
    { 3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0 };
static const unsigned char nm_emptylabel[] = { 0, 3, 'a', 'b', 'c', 0 };
static unsigned char nm_long255[260], nm_long256[260];
static char nm_longstr255[300], nm_longstr256[300];

static void
build_long_wire(unsigned char *p, int last)
{
	int i, j;

	for (i = 0; i < 3; i++) {
		*p++ = 63;
		for (j = 0; j < 63; j++) *p++ = (unsigned char)('a' + i);
	}
	*p++ = (unsigned char)last;
	for (j = 0; j < last; j++) *p++ = 'z';
	*p = 0;
}

static void
build_long_str(char *p, int last)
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

enum {
	NK_EXPAND, NK_UNCOMP, NK_SKIP, NK_COMP, NK_NCOMP, NK_PTON, NK_NTOP,
	NK_UNPACK, NK_PACK,
};

struct ncase {
	int kind;
	int off;
	int outsz;
	int buflen;
	int seed;
	const char *str;
	const unsigned char *msg;
	int msglen;
};

static struct ncase ncc;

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

static void
case_name(void)
{
	unsigned char buf[1024], wire[1024];
	char out[1200];
	const unsigned char *p;
	const char *detail = "";
	int r = 0;

	memset(buf, 0, sizeof(buf));
	memset(wire, 0, sizeof(wire));
	memset(out, 0, sizeof(out));
	errno = 0;
	switch (ncc.kind) {
	case NK_EXPAND:
		r = dn_expand(ncc.msg, ncc.msg + ncc.msglen,
		    ncc.msg + ncc.off, out, (size_t)ncc.outsz);
		printf("N%02d dn_expand r=%d %s name=%s\n", cur_id, r, errstr(r),
		    r >= 0 ? out : "-");
		return;
	case NK_UNCOMP:
		r = ns_name_uncompress(ncc.msg, ncc.msg + ncc.msglen,
		    ncc.msg + ncc.off, out, (size_t)ncc.outsz);
		printf("N%02d ns_name_uncompress r=%d %s name=%s\n",
		    cur_id, r, errstr(r), r >= 0 ? out : "-");
		return;
	case NK_SKIP:
		p = ncc.msg + ncc.off;
		r = ns_name_skip(&p, ncc.msg + ncc.msglen);
		printf("N%02d ns_name_skip r=%d %s off=%d\n", cur_id, r,
		    errstr(r), (int)(p - ncc.msg));
		return;
	case NK_COMP: {
		unsigned char *dnptrs[8];
		int nd = 0, seedlen = 0;

		dnptrs[nd++] = buf;
		if (ncc.seed) {
			dnptrs[1] = NULL;
			seedlen = dn_comp("www.example.com", buf, sizeof(buf),
			    dnptrs, dnptrs + 1);
			dnptrs[nd++] = buf + seedlen;
		}
		dnptrs[nd] = NULL;
		r = dn_comp(ncc.str, buf + seedlen, ncc.buflen, dnptrs,
		    dnptrs + nd);
		printf("N%02d dn_comp r=%d %s hex=%s\n", cur_id, r,
		    errstr(r), hexstr(buf, seedlen + (r > 0 ? r : 0)));
		return;
	}
	case NK_NCOMP:
		r = ns_name_compress(ncc.str, buf, (size_t)ncc.buflen, NULL,
		    NULL);
		printf("N%02d ns_name_compress r=%d %s hex=%s\n", cur_id,
		    r, errstr(r), hexstr(buf, r > 0 ? r : 0));
		return;
	case NK_PTON:
		r = ns_name_pton(ncc.str, buf, (size_t)ncc.buflen);
		printf("N%02d ns_name_pton r=%d %s hex=%s\n", cur_id, r,
		    errstr(r), r >= 0 ? hexstr(buf, wirelen(buf)) : "-");
		return;
	case NK_NTOP:
		r = ns_name_ntop(ncc.msg, out, (size_t)ncc.outsz);
		printf("N%02d ns_name_ntop r=%d %s name=%s\n", cur_id, r,
		    errstr(r), r >= 0 ? out : "-");
		return;
	case NK_UNPACK:
		r = ns_name_unpack(ncc.msg, ncc.msg + ncc.msglen,
		    ncc.msg + ncc.off, wire, (size_t)ncc.outsz);
		printf("N%02d ns_name_unpack r=%d %s hex=%s\n", cur_id,
		    r, errstr(r), hexstr(wire, r > 0 ? r : 0));
		return;
	case NK_PACK: {
		const unsigned char *dnptrs[2] = { buf, NULL };

		r = ns_name_pack(ncc.msg, buf, ncc.buflen, dnptrs, dnptrs + 1);
		printf("N%02d ns_name_pack r=%d %s hex=%s\n", cur_id, r,
		    errstr(r), hexstr(buf, r > 0 ? r : 0));
		return;
	}
	}
	printf("N%02d kind=%d %s\n", cur_id, ncc.kind, detail);
}

static void
probe_names(void)
{
	struct ncase cases[] = {
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_loop, (int)sizeof(nm_loop) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_fwd, (int)sizeof(nm_fwd) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_chain, (int)sizeof(nm_chain) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_chain2, (int)sizeof(nm_chain2) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_badlabel, (int)sizeof(nm_badlabel) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_trunc, (int)sizeof(nm_trunc) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_noroot, (int)sizeof(nm_noroot) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_ptr_end, (int)sizeof(nm_ptr_end) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_esc, (int)sizeof(nm_esc) },
		{ NK_EXPAND, 0, 8, 0, 0, NULL, nm_esc, (int)sizeof(nm_esc) },
		{ NK_EXPAND, 0, 4, 0, 0, NULL, nm_esc, (int)sizeof(nm_esc) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_root, (int)sizeof(nm_root) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_emptylabel, (int)sizeof(nm_emptylabel) },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_long255, 255 },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_long256, 256 },
		{ NK_EXPAND, 0, 1200, 0, 0, NULL, nm_chain, 2 },
		{ NK_UNCOMP, 0, 1200, 0, 0, NULL, nm_loop, (int)sizeof(nm_loop) },
		{ NK_SKIP, 0, 0, 0, 0, NULL, nm_fwd, (int)sizeof(nm_fwd) },
		{ NK_SKIP, 0, 0, 0, 0, NULL, nm_loop, (int)sizeof(nm_loop) },
		{ NK_SKIP, 0, 0, 0, 0, NULL, nm_trunc, (int)sizeof(nm_trunc) },
		{ NK_SKIP, 0, 0, 0, 0, NULL, nm_noroot, (int)sizeof(nm_noroot) },
		{ NK_COMP, 0, 0, 1024, 0, "example.com", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, "www.example.com", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 1, "www.example.com", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 1, "example.com", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, "", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, ".", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, "a\\.b.example", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, "\\065.example", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, "abc\\", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, "\\256", NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, "a..b", NULL, 0 },
		{ NK_COMP, 0, 0, 255, 0, nm_longstr255, NULL, 0 },
		{ NK_COMP, 0, 0, 254, 0, nm_longstr255, NULL, 0 },
		{ NK_COMP, 0, 0, 1024, 0, nm_longstr256, NULL, 0 },
		{ NK_COMP, 0, 0, 5, 0, "example.com", NULL, 0 },
		{ NK_NCOMP, 0, 0, 1024, 0, "www.example.com", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, "example.com", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, "", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, ".", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, "a\\.b", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, "\\065", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, "..", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, "abc\\", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, "\\256", NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, nm_longstr255, NULL, 0 },
		{ NK_PTON, 0, 0, 1024, 0, nm_longstr256, NULL, 0 },
		{ NK_NTOP, 0, 1200, 0, 0, NULL, nm_esc, (int)sizeof(nm_esc) },
		{ NK_NTOP, 0, 4, 0, 0, NULL, nm_esc, (int)sizeof(nm_esc) },
		{ NK_NTOP, 0, 1200, 0, 0, NULL, nm_root, (int)sizeof(nm_root) },
		{ NK_UNPACK, 0, 1024, 0, 0, NULL, nm_chain2, (int)sizeof(nm_chain2) },
		{ NK_PACK, 0, 0, 1024, 0, NULL, nm_plain, (int)sizeof(nm_plain) },
	};
	size_t i;

	build_long_wire(nm_long255, 61);
	build_long_wire(nm_long256, 62);
	build_long_str(nm_longstr255, 61);
	build_long_str(nm_longstr256, 62);
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		ncc = cases[i];
		cur_id = (int)i + 1;
		fork_label = "NAME";
		forked(case_name);
	}
}

/* ------------------------------------------------------------------ */
/* res_nmkquery / res_nopt / res_nopt_rdata buffer edges              */

struct mqcase {
	int kind;		/* 0 mkquery, 1 nopt, 2 nopt_rdata */
	const char *name;
	int type, class;
	int buflen;
	int anslen;
	int dnssec;
	int n0;			/* kind 1/2: offset fed to res_nopt */
	int rdata_code, rdata_len;
	int rdata_bad;		/* 0 ok, 1 rdata=buf+1, 2 rdata=buf+buflen */
};

static struct mqcase mqc;

static void
case_mkq(void)
{
	struct __res_state st;
	unsigned char buf[1024], rdata[128];
	int r, n0;

	memset(buf, 0xAA, sizeof(buf));
	memset(rdata, 0x5a, sizeof(rdata));
	res_ninit(&st);
	if (mqc.dnssec) st.options |= RES_USE_DNSSEC;
	errno = 0;
	if (mqc.kind == 0) {
		r = res_nmkquery(&st, ns_o_query, mqc.name, mqc.class,
		    mqc.type, NULL, 0, NULL, buf, mqc.buflen);
		if (r >= 2) buf[0] = buf[1] = 0;
		printf("Q%02d mkquery name=%s r=%d errno=%d hex=%s\n", cur_id,
		    mqc.name, r, errno, hexstr(buf, r > 0 ? r : 0));
	} else if (mqc.kind == 1) {
		n0 = res_nmkquery(&st, ns_o_query, "example.test", C_IN, T_A,
		    NULL, 0, NULL, buf, 512);
		if (n0 >= 2) buf[0] = buf[1] = 0;
		r = res_nopt(&st, mqc.n0, buf, mqc.buflen, mqc.anslen);
		if (r >= 2) buf[0] = buf[1] = 0;
		printf("Q%02d nopt n0=%d buflen=%d anslen=%d r=%d errno=%d hex=%s\n",
		    cur_id, mqc.n0, mqc.buflen, mqc.anslen, r, errno,
		    hexstr(buf, r > 0 ? r : mqc.n0));
	} else {
		unsigned char *rd;
		int nopt;

		n0 = res_nmkquery(&st, ns_o_query, "example.test", C_IN, T_A,
		    NULL, 0, NULL, buf, 512);
		nopt = res_nopt(&st, n0, buf, 512, 1232);
		rd = mqc.rdata_bad == 1 ? buf + 1 :
		    mqc.rdata_bad == 2 ? buf + mqc.buflen : buf + nopt;
		r = res_nopt_rdata(&st, nopt, buf, mqc.buflen, rd,
		    (u_short)mqc.rdata_code, (u_short)mqc.rdata_len, rdata);
		if (n0 >= 2) buf[0] = buf[1] = 0;
		printf("Q%02d nopt_rdata n0=%d buflen=%d code=%d len=%d r=%d errno=%d hex=%s\n",
		    cur_id, nopt, mqc.buflen, mqc.rdata_code, mqc.rdata_len, r,
		    errno, hexstr(buf, r > 0 ? r : nopt));
	}
	res_ndestroy(&st);
}

static void
probe_mkq_edges(void)
{
	static const struct mqcase cases[] = {
		{ 0, "a", T_A, C_IN, 15, 0, 0, 0, 0, 0, 0 },
		{ 0, "a", T_A, C_IN, 14, 0, 0, 0, 0, 0, 0 },
		{ 0, "a", T_A, C_IN, 16, 0, 0, 0, 0, 0, 0 },
		{ 0, nm_longstr255, T_A, C_IN, 12 + 255, 0, 0, 0, 0, 0, 0 },
		{ 0, nm_longstr255, T_A, C_IN, 12 + 254, 0, 0, 0, 0, 0, 0 },
		{ 0, "example.test", 0, 0, 512, 0, 0, 0, 0, 0, 0 },
		{ 1, NULL, 0, 0, 34, 512, 0, 23, 0, 0, 0 },
		{ 1, NULL, 0, 0, 33, 512, 0, 23, 0, 0, 0 },
		{ 1, NULL, 0, 0, 512, 512, 0, 501, 0, 0, 0 },
		{ 1, NULL, 0, 0, 512, 512, 0, 502, 0, 0, 0 },
		{ 1, NULL, 0, 0, 512, 512, 1, 23, 0, 0, 0 },
		{ 1, NULL, 0, 0, 35, 512, 0, 23, 0, 0, 0 },
		{ 2, NULL, 0, 0, 512, 0, 0, 0, 8, 4, 0 },
		{ 2, NULL, 0, 0, 512, 0, 0, 0, 12, 0, 0 },
		{ 2, NULL, 0, 0, 512, 0, 0, 0, 3, 6, 0 },
		{ 2, NULL, 0, 0, 109, 0, 0, 0, 10, 64, 0 },
		{ 2, NULL, 0, 0, 108, 0, 0, 0, 10, 64, 0 },
		{ 2, NULL, 0, 0, 512, 0, 0, 0, 8, 4, 1 },
		{ 2, NULL, 0, 0, 512, 0, 0, 0, 8, 4, 2 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		mqc = cases[i];
		cur_id = (int)i + 1;
		fork_label = "MKQ";
		forked(case_mkq);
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

/* ------------------------------------------------------------------ */
/* EDNS0 DO bit / extended rcode, truncation, search, multi-server    */

static void
summarize_opt(const unsigned char *ans, int ret, char *out, size_t olen)
{
	ns_msg m;
	ns_rr rr;
	int i, ar;

	out[0] = '\0';
	if (ret <= 0 || ns_initparse(ans, ret, &m) < 0) return;
	ar = ns_msg_count(m, ns_s_ar);
	for (i = 0; i < ar; i++) {
		unsigned long ttl;

		if (ns_parserr(&m, ns_s_ar, i, &rr) < 0) break;
		if (ns_rr_type(rr) != ns_t_opt) continue;
		ttl = ns_rr_ttl(rr);
		snprintf(out, olen, " opt=%lu/%lu/%lu/%u", (ttl >> 24) & 0xff,
		    (ttl >> 16) & 0xff, (ttl >> 15) & 1, (unsigned)ns_rr_class(rr));
	}
}

static void
probe_edns_cases(void)
{
	NET_RUN(1, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .dnssec = 1);
	NET_RUN(2, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 1232, .dnssec = 1);
	NET_RUN(3, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 1);
	NET_RUN(4, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 1,
	    .optver = 1, .dobit = 1, .dnssec = 1);
	NET_RUN(5, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .ext_rcode = 2);
	NET_RUN(6, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .edns0 = 1);
	NET_RUN(7, .scenario = SC_ANSWER, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 1232, .edns0 = 1);
	NET_RUN(8, .scenario = SC_OPT_EXT, .name = "example.test", .type = T_A,
	    .retry = 1, .retrans = 1, .anslen = 512, .dobit = 1);
}

static void
probe_trunc_cases(void)
{
	NET_RUN(10, .scenario = SC_TC_UDP_FULL_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(11, .scenario = SC_TC_UDP_FULL_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512, .ignore_tc = 1);
	NET_RUN(12, .scenario = SC_TC_UDP_FULL_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512, .usevc = 1);
	NET_RUN(13, .scenario = SC_TC_ALWAYS, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(14, .scenario = SC_TC_NO_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512);
	NET_RUN(15, .scenario = SC_TC_UDP_FULL_TCP, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 20);
	NET_RUN(16, .scenario = SC_TC_ALWAYS, .name = "example.test",
	    .type = T_A, .retry = 1, .retrans = 1, .anslen = 512, .ignore_tc = 1);
}

static void
probe_search_cases(void)
{
	NET_RUN(20, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 4);
	NET_RUN(21, .scenario = SC_ANSWER, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" });
	NET_RUN(22, .scenario = SC_NXDOMAIN, .name = "x.y", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 4);
	NET_RUN(23, .scenario = SC_NXDOMAIN, .name = "x.y", .type = T_A,
	    .search = 1, .ndots = 2, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 4);
	NET_RUN(24, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 0, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 4);
	NET_RUN(25, .scenario = SC_NXDOMAIN, .name = "x.", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 1);
	NET_RUN(26, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .no_dnsrch = 1, .retry = 1, .retrans = 1,
	    .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 3);
	NET_RUN(27, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .no_defnames = 1, .retry = 1, .retrans = 1,
	    .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 4);
	NET_RUN(28, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .no_defnames = 1, .no_dnsrch = 1,
	    .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 1);
	NET_RUN(29, .scenario = SC_ANSWER_TARGET, .target = "x.sub.example.test",
	    .name = "x", .type = T_A, .search = 1, .ndots = 1, .retry = 1,
	    .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 2);
	NET_RUN(30, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "", "example.test" }, .want = 2);
	NET_RUN(31, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test.", "sub.example.test" }, .want = 3);
	NET_RUN(32, .scenario = SC_NXDOMAIN, .name = "x", .type = T_A,
	    .search = 1, .ndots = 5, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test", "sub.example.test", "third.test" },
	    .want = 4);
	NET_RUN(33, .scenario = SC_NXDOMAIN, .name = "x", .target = "example.test",
	    .type = T_A, .querydomain = 1, .retry = 1, .retrans = 1,
	    .anslen = 512, .want = 1);
	NET_RUN(34, .scenario = SC_ANSWER, .name = "x.y", .type = T_A,
	    .search = 1, .ndots = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .dom = { "example.test" });
}

/* ------------------------------------------------------------------ */
/* Multi-server retry ordering                                        */

struct mcase {
	int nserv;
	int scen[3];
	int options;
	int calls;
	int retry, retrans;
	int anslen;
	const char *name;
};

static struct mcase mc;

static void
case_multi(void)
{
	int fd_udp[3], fd_tcp[3], port[3];
	struct trace *tr[3];
	pid_t kid[3];
	struct __res_state st;
	unsigned char ans[1024];
	int prev[3];
	int i, call, r;

	for (i = 0; i < mc.nserv; i++) {
		struct srvcfg sc;

		fd_udp[i] = srv_socket(AF_INET, SOCK_DGRAM, 0);
		port[i] = srv_port(fd_udp[i]);
		fd_tcp[i] = srv_socket(AF_INET, SOCK_STREAM, port[i]);
		tr[i] = mmap(NULL, sizeof(*tr[i]), PROT_READ | PROT_WRITE,
		    MAP_ANON | MAP_SHARED, -1, 0);
		if (tr[i] == MAP_FAILED) {
			printf("X%02d mmap-fail\n", cur_id);
			_exit(0);
		}
		memset(tr[i], 0, sizeof(*tr[i]));
		memset(&sc, 0, sizeof(sc));
		sc.scenario = mc.scen[i];
		kid[i] = fork();
		if (kid[i] == 0) {
			serve(fd_udp[i], fd_tcp[i], tr[i], &sc);
			_exit(0);
		}
		close(fd_udp[i]);
		close(fd_tcp[i]);
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	st.nscount = mc.nserv;
	for (i = 0; i < mc.nserv; i++) {
		memset(&st.nsaddr_list[i], 0, sizeof(st.nsaddr_list[i]));
		st.nsaddr_list[i].sin_family = AF_INET;
		st.nsaddr_list[i].sin_port = htons(port[i]);
		st.nsaddr_list[i].sin_addr.s_addr = htonl(0x7f000001);
	}
	st.retry = mc.retry;
	st.retrans = mc.retrans;
	st.options |= mc.options;
	printf("X%02d", cur_id);
	memset(prev, 0, sizeof(prev));
	for (call = 0; call < mc.calls; call++) {
		errno = 0;
		r = res_nquery(&st, mc.name, C_IN, T_A, ans, mc.anslen);
		printf(" c%d=%d/e%d", call, r, errno);
		for (i = 0; i < mc.nserv; i++) {
			int d = tr[i]->n - prev[i];

			if (d > 0) printf("/s%d+%d", i, d);
			prev[i] = tr[i]->n;
		}
	}
	printf(" tot=");
	for (i = 0; i < mc.nserv; i++) printf("%s%d", i ? "," : "", tr[i]->n);
	printf("\n");
	for (i = 0; i < mc.nserv; i++) waitpid(kid[i], NULL, 0);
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
	MULTI_RUN(1, .nserv = 3, .scen = { SC_ANSWER, SC_ANSWER, SC_ANSWER },
	    .calls = 1, .retry = 1, .retrans = 1, .anslen = 512,
	    .name = "example.test");
	MULTI_RUN(2, .nserv = 3, .scen = { SC_SILENT, SC_ANSWER, SC_ANSWER },
	    .calls = 1, .retry = 1, .retrans = 6, .anslen = 512,
	    .name = "example.test");
	MULTI_RUN(3, .nserv = 3, .scen = { SC_SILENT, SC_ANSWER, SC_ANSWER },
	    .calls = 1, .retry = 1, .retrans = 6, .anslen = 512,
	    .name = "example.test", .options = RES_BLAST);
	MULTI_RUN(4, .nserv = 3, .scen = { SC_ANSWER, SC_ANSWER, SC_ANSWER },
	    .calls = 3, .retry = 1, .retrans = 1, .anslen = 512,
	    .name = "example.test", .options = RES_ROTATE);
	MULTI_RUN(5, .nserv = 3, .scen = { SC_ANSWER, SC_ANSWER, SC_ANSWER },
	    .calls = 1, .retry = 1, .retrans = 6, .anslen = 512,
	    .name = "example.test", .options = RES_BLAST);
	MULTI_RUN(6, .nserv = 3, .scen = { SC_REFUSED, SC_SILENT, SC_ANSWER },
	    .calls = 1, .retry = 2, .retrans = 6, .anslen = 512,
	    .name = "example.test");
}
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

/* ------------------------------------------------------------------ */
/* HOSTALIASES / RES_NOALIASES edges                                  */

struct hacase {
	const char *name;
	int noaliases;
	int mode;	/* 0 file+env, 1 env unset, 2 file missing, 3 env empty */
	int dstsz;
};

static struct hacase hac;

static void
case_hostalias2(void)
{
	struct __res_state st;
	char path[256], dst[512];
	const char *td, *r;
	FILE *hf;

	td = getenv("TMPDIR");
	snprintf(path, sizeof(path), "%s/C194-hostaliases", td != NULL ? td : "/tmp");
	switch (hac.mode) {
	case 0:
		hf = fopen(path, "w");
		if (hf != NULL) {
			fputs("myalias foo.example.test\n"
			    "MYUPPER upper.example.test\n"
			    "dup first.example.test\n"
			    "dup second.example.test\n"
			    "spaced    spaced.example.test\n", hf);
			fprintf(hf, "longalias %s\n", nm_longstr255);
			fclose(hf);
		}
		setenv("HOSTALIASES", path, 1);
		break;
	case 1:
		unsetenv("HOSTALIASES");
		break;
	case 2:
		unlink(path);
		setenv("HOSTALIASES", path, 1);
		break;
	case 3:
		setenv("HOSTALIASES", "", 1);
		break;
	}
	memset(&st, 0, sizeof(st));
	if (hac.noaliases) st.options |= RES_NOALIASES;
	memset(dst, 0, sizeof(dst));
	errno = 0;
	r = res_hostalias(&st, hac.name, dst, (size_t)hac.dstsz);
	printf("A%02d name=%s mode=%d na=%d r=%s errno=%d\n", cur_id,
	    hac.name, hac.mode, hac.noaliases, r != NULL ? r : "-", errno);
}

static void
probe_hostalias(void)
{
	static const struct hacase cases[] = {
		{ "myalias", 0, 0, 512 },
		{ "MYALIAS", 0, 0, 512 },
		{ "MyAlias", 0, 0, 512 },
		{ "unknown", 0, 0, 512 },
		{ "myalias", 1, 0, 512 },
		{ "myalias", 0, 1, 512 },
		{ "myalias", 0, 2, 512 },
		{ "myalias", 0, 3, 512 },
		{ "myalias", 0, 0, 5 },
		{ "dup", 0, 0, 512 },
		{ "spaced", 0, 0, 512 },
		{ "other.bar", 0, 0, 512 },
		{ "longalias", 0, 0, 512 },
		{ "longalias", 0, 0, 16 },
		{ "myalias.", 0, 0, 512 },
		{ "myalias", 0, 0, 1 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		hac = cases[i];
		cur_id = (int)i + 1;
		fork_label = "HOSTALIAS";
		forked(case_hostalias2);
	}
}

/* ------------------------------------------------------------------ */
/* res_init environment parsing (LOCALDOMAIN, RES_OPTIONS)            */

static void
join_search(const struct __res_state *st, char *out, size_t olen)
{
	size_t o = 0;
	int i;

	out[0] = '\0';
	for (i = 0; i < MAXDNSRCH && st->dnsrch[i] != NULL; i++)
		o += snprintf(out + o, olen - o, "%s%s", i ? "," : "",
		    st->dnsrch[i]);
	if (i == 0) snprintf(out, olen, "-");
}

struct optname {
	unsigned int bit;
	const char *name;
};

static const struct optname optnames[] = {
#ifdef RES_INIT
	{ RES_INIT, "INIT" },
#endif
#ifdef RES_DEBUG
	{ RES_DEBUG, "DEBUG" },
#endif
#ifdef RES_USEVC
	{ RES_USEVC, "USEVC" },
#endif
#ifdef RES_IGNTC
	{ RES_IGNTC, "IGNTC" },
#endif
#ifdef RES_RECURSE
	{ RES_RECURSE, "RECURSE" },
#endif
#ifdef RES_DEFNAMES
	{ RES_DEFNAMES, "DEFNAMES" },
#endif
#ifdef RES_STAYOPEN
	{ RES_STAYOPEN, "STAYOPEN" },
#endif
#ifdef RES_DNSRCH
	{ RES_DNSRCH, "DNSRCH" },
#endif
#ifdef RES_INSECURE1
	{ RES_INSECURE1, "INSECURE1" },
#endif
#ifdef RES_INSECURE2
	{ RES_INSECURE2, "INSECURE2" },
#endif
#ifdef RES_NOALIASES
	{ RES_NOALIASES, "NOALIASES" },
#endif
#ifdef RES_ROTATE
	{ RES_ROTATE, "ROTATE" },
#endif
#ifdef RES_NOCHECKNAME
	{ RES_NOCHECKNAME, "NOCHECKNAME" },
#endif
#ifdef RES_BLAST
	{ RES_BLAST, "BLAST" },
#endif
#ifdef RES_NOTLDQUERY
	{ RES_NOTLDQUERY, "NOTLDQUERY" },
#endif
#ifdef RES_USE_DNSSEC
	{ RES_USE_DNSSEC, "DNSSEC" },
#endif
#ifdef RES_USE_EDNS0
	{ RES_USE_EDNS0, "EDNS0" },
#endif
};

static void
optdelta(char *out, size_t olen, unsigned int a, unsigned int b)
{
	size_t o = 0;
	unsigned int seen = 0;
	size_t i;
	int first = 1;

	out[0] = '\0';
	for (i = 0; i < sizeof(optnames) / sizeof(optnames[0]); i++) {
		unsigned int bit = optnames[i].bit;

		seen |= bit;
		if ((a & bit) == (b & bit)) continue;
		o += snprintf(out + o, olen - o, "%s%s%s", first ? "" : ",",
		    (b & bit) ? "+" : "-", optnames[i].name);
		first = 0;
	}
	if (((a ^ b) & ~seen) != 0)
		o += snprintf(out + o, olen - o, "%sx%x", first ? "" : ",",
		    (a ^ b) & ~seen);
	if (first) snprintf(out, olen, "0");
}

struct rcase {
	const char *loc;
	const char *opts;
	int locset;
	int optset;
};

static struct rcase rcc;

static void
case_envinit(void)
{
	struct __res_state base, st;
	char sb[1024], ss[1024], od[512];
	const char *dd;

	memset(&base, 0, sizeof(base));
	memset(&st, 0, sizeof(st));
	unsetenv("LOCALDOMAIN");
	unsetenv("RES_OPTIONS");
	res_ninit(&base);
	if (rcc.locset) setenv("LOCALDOMAIN", rcc.loc, 1);
	if (rcc.optset) setenv("RES_OPTIONS", rcc.opts, 1);
	res_ninit(&st);
	join_search(&base, sb, sizeof(sb));
	join_search(&st, ss, sizeof(ss));
	dd = strcmp(base.defdname, st.defdname) == 0 ? "base" : st.defdname;
	optdelta(od, sizeof(od), (unsigned)base.options, (unsigned)st.options);
	printf("R%02d loc=%s opt=%s search=%s defdname=%s ndots=%+d retrans=%+d retry=%+d opts=%s\n",
	    cur_id, rcc.locset ? rcc.loc : "-", rcc.optset ? rcc.opts : "-",
	    strcmp(sb, ss) == 0 ? "base" : ss, dd, st.ndots - base.ndots,
	    st.retrans - base.retrans, st.retry - base.retry, od);
	res_ndestroy(&base);
	res_ndestroy(&st);
}

static void
probe_envinit(void)
{
	static char many8[] =
	    "d1.test d2.test d3.test d4.test d5.test d6.test d7.test d8.test";
	static char many6[] =
	    "d1.test d2.test d3.test d4.test d5.test d6.test";
	static char longdom[400];
	static const struct rcase cases[] = {
		{ "a.test", NULL, 1, 0 },
		{ "a.test b.test", NULL, 1, 0 },
		{ "", NULL, 1, 0 },
		{ many6, NULL, 1, 0 },
		{ many8, NULL, 1, 0 },
		{ longdom, NULL, 1, 0 },
		{ NULL, "ndots:3", 0, 1 },
		{ NULL, "ndots:0", 0, 1 },
		{ NULL, "ndots:16", 0, 1 },
		{ NULL, "ndots:abc", 0, 1 },
		{ NULL, "ndots:", 0, 1 },
		{ NULL, "timeout:2", 0, 1 },
		{ NULL, "timeout:0", 0, 1 },
		{ NULL, "attempts:1", 0, 1 },
		{ NULL, "attempts:0", 0, 1 },
		{ NULL, "no-tld-query", 0, 1 },
		{ NULL, "tld-query", 0, 1 },
		{ NULL, "edns0", 0, 1 },
		{ NULL, "dnssec", 0, 1 },
		{ NULL, "trust-ad", 0, 1 },
		{ NULL, "rotate", 0, 1 },
		{ NULL, "no-rotate", 0, 1 },
		{ NULL, "stayopen", 0, 1 },
		{ NULL, "ndots:3 timeout:2 attempts:1 rotate", 0, 1 },
		{ NULL, "foo", 0, 1 },
		{ NULL, "ndots:99", 0, 1 },
		{ NULL, "no-edns0", 0, 1 },
		{ "a.test", "ndots:2 rotate", 1, 1 },
	};
	size_t i;

	memset(longdom, 'a', 300);
	strcpy(longdom + 300, ".test");
	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		rcc = cases[i];
		cur_id = (int)i + 1;
		fork_label = "ENVINIT";
		forked(case_envinit);
	}
}

/* ------------------------------------------------------------------ */
/* herror / hstrerror text                                            */

struct herrcase {
	int he;
	int err;
	const char *s;
	int mode;	/* 0 hstrerror, 1 herror */
};

static struct herrcase hrc;

static void
case_herror2(void)
{
	const char *str;

	errno = hrc.err;
	h_errno = hrc.he;
	if (hrc.mode == 0) {
		str = hstrerror(hrc.he);
		printf("H%02d hstr he=%d str=%s\n", cur_id, hrc.he,
		    str != NULL ? str : "-");
	} else {
		dup2(STDOUT_FILENO, STDERR_FILENO);
		printf("H%02d herror he=%d errno=%d s=%s begin\n", cur_id,
		    hrc.he, hrc.err, hrc.s != NULL ? hrc.s : "-");
		fflush(stdout);
		herror(hrc.s);
		printf("H%02d herror end\n", cur_id);
	}
}

static void
probe_herror(void)
{
	static const struct herrcase cases[] = {
		{ 0, 0, NULL, 0 },
		{ 1, 0, NULL, 0 },
		{ 2, 0, NULL, 0 },
		{ 3, 0, NULL, 0 },
		{ 4, 0, NULL, 0 },
		{ 5, 0, NULL, 0 },
		{ 6, 0, NULL, 0 },
		{ 15, 0, NULL, 0 },
		{ -1, 0, NULL, 0 },
		{ 99, 0, NULL, 0 },
		{ 1, 0, "lookup", 1 },
		{ 2, 0, NULL, 1 },
		{ 3, 61, "lookup", 1 },
		{ 4, 0, "lookup", 1 },
		{ 6, 0, NULL, 1 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		hrc = cases[i];
		cur_id = (int)i + 1;
		fork_label = "HERR";
		forked(case_herror2);
	}
}

/* ------------------------------------------------------------------ */
/* getaddrinfo / gethostbyname corners                                 */

static void
probe_netdb2(void)
{
	static const struct gaicase gais[] = {
		{ "localhost", "domain", AF_UNSPEC, SOCK_STREAM, 0, 0, 0 },
		{ "localhost", "65536", AF_UNSPEC, 0, 0, 0, 0 },
		{ "localhost", "-1", AF_UNSPEC, 0, 0, 0, 0 },
		{ "localhost", NULL, AF_UNSPEC, 0, 0,
		    AI_CANONNAME | AI_NUMERICHOST, 0 },
		{ "localhost.", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME, 1 },
		{ "127.1", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "0x7f.1", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "1.2.3.4.5", NULL, AF_UNSPEC, 0, 0, 0, 0 },
		{ "::1", NULL, AF_UNSPEC, 0, 0, AI_ADDRCONFIG, 0 },
		{ "localhost", NULL, AF_INET6, SOCK_RAW, IPPROTO_TCP, 0, 0 },
		{ NULL, NULL, AF_INET6, 0, 0, AI_PASSIVE, 0 },
		{ "broadcasthost", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME, 1 },
		{ "localhost", NULL, AF_UNSPEC, SOCK_DGRAM, IPPROTO_UDP, 0, 0 },
		{ "", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST, 0 },
		{ "255.255.255.255", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME, 1 },
	};
	static const struct hostcase hosts[] = {
		{ "localhost.", 0, 0 },
		{ "LOCALHOST", 0, 0 },
		{ "localhost", AF_INET6, 0 },
		{ "localhost", AF_UNSPEC, 0 },
		{ "localhost", 999, 0 },
		{ "broadcasthost", 0, 0 },
		{ "", 0, 0 },
		{ "127.0.0.1", 0, 0 },
		{ "localhost", AF_INET, 0 },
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

/*
 * Documented out-of-lane differences, all libsystem_info lookup policy:
 * G05 getaddrinfo("localhost.") and H01/H02 gethostbyname("localhost.")/
 * ("LOCALHOST") resolve in the guest where the host rejects them; G08
 * getaddrinfo("1.2.3.4.5") returns the same error but a different errno.
 */
static int
xl_line(const char *golden, const char *guest)
{
	if (strncmp(golden, "G05 gai=8 ", sizeof("G05 gai=8 ") - 1) == 0 &&
	    strncmp(guest, "G05 gai=0 ", sizeof("G05 gai=0 ") - 1) == 0)
		return 1;
	if (strncmp(golden, "G08 gai=8 ", sizeof("G08 gai=8 ") - 1) == 0 &&
	    strncmp(guest, "G08 gai=8 ", sizeof("G08 gai=8 ") - 1) == 0) {
		const char *g = strstr(golden, " errno=");
		const char *u = strstr(guest, " errno=");

		return g != NULL && u != NULL &&
		    (size_t)(g - golden) == (size_t)(u - guest) &&
		    strncmp(golden, guest, (size_t)(g - golden)) == 0;
	}
	if (strncmp(golden, "H01 ghbn=localhost. he=null h_errno=1",
	    sizeof("H01 ghbn=localhost. he=null h_errno=1") - 1) == 0 &&
	    strncmp(guest, "H01 ghbn=localhost. he=ok ",
	    sizeof("H01 ghbn=localhost. he=ok ") - 1) == 0)
		return 1;
	if (strncmp(golden, "H02 ghbn=LOCALHOST he=null h_errno=1",
	    sizeof("H02 ghbn=LOCALHOST he=null h_errno=1") - 1) == 0 &&
	    strncmp(guest, "H02 ghbn=LOCALHOST he=ok ",
	    sizeof("H02 ghbn=LOCALHOST he=ok ") - 1) == 0)
		return 1;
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

	probe_names();
	probe_mkq_edges();
	probe_edns_cases();
	probe_trunc_cases();
	probe_search_cases();
	probe_multi_cases();
	probe_hostalias();
	probe_envinit();
	probe_herror();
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
			fprintf(stderr, "C194: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C194-CHECK NOTE line %zu documented out-of-lane difference (libsystem_info lookup)\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C194-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C194-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C194-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
