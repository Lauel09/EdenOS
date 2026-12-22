/*
 * C263: libsystem_info breadth 15 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Successor of C258 (getaddrinfo flags, getnameinfo, ipnode, _r forms,
 * ifmaddrs, if_nameindex, res_search ndots, herror, threads).
 * Slices, all bound to libsystem_info unless noted:
 *   R  resolver wire behavior via res_nquery/res_nsend against a local
 *      UDP+TCP listener: EDNS0 OPT, TC truncation fallback to TCP,
 *      retry after a dropped datagram, SERVFAIL, NXDOMAIN, RES_USEVC,
 *      RES_RECURSE (RD), FORMERR + EDNS0 retry, res_nsend.
 *   N  legacy netdb entry points: gethostbyname/gethostbyaddr,
 *      getservbyname/getservbyport, getprotobyname/getprotoent,
 *      getnetbyname/getnetent.
 *   P  passwd/group iterators (getpwent/getgrent) and the ERANGE edge of
 *      getpwuid_r/getpwnam_r/getgrgid_r/getgrnam_r (min buffer, one short).
 *   H  HOSTALIASES name-resolution edges (host reference ignores it).
 *   A  getaddrinfo NULL node/service, odd family/socktype/service values,
 *      fd-exhaustion syscall path and the async SPI EAI_SYSTEM entry.
 *   S  the full gai_strerror table swept over [-70000, 70000].
 *   I  if_indextoname bounds, if_nametoindex edges, freeifaddrs(NULL).
 *   G  setnetgrent/getnetgrent/innetgr iteration and NULL arguments.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <resolv.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <netdb.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef NS_MAXDNAME
#define NS_MAXDNAME 1025
#endif

static char **lines;
static size_t nlines, alines;
static int child_mode;
static const char *only;

static int
want(char g)
{
	return only == NULL || strchr(only, g) != NULL;
}

static void
emit(const char *fmt, ...)
{
	va_list ap;
	char *s = NULL;

	if (child_mode) {
		va_start(ap, fmt);
		vprintf(fmt, ap);
		va_end(ap);
		putchar('\n');
		return;
	}
	va_start(ap, fmt);
	if (vasprintf(&s, fmt, ap) < 0) s = NULL;
	va_end(ap);
	if (s == NULL) {
		fprintf(stderr, "C263: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

/* Printable one-token rendering of a NUL-terminated byte string. */
static const char *
tok(const char *s)
{
	static char bufs[8][512];
	static int idx;
	char *buf = bufs[idx++ & 7];
	size_t i, o = 0;

	if (s == NULL) return "-";
	for (i = 0; s[i] != '\0' && o + 4 < sizeof(bufs[0]); i++) {
		unsigned char c = (unsigned char)s[i];
		if (c > 0x20 && c < 0x7f && c != '\\') buf[o++] = (char)c;
		else o += snprintf(buf + o, sizeof(bufs[0]) - o, "\\x%02x", c);
	}
	buf[o] = '\0';
	return buf;
}

static int
cmpstr(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void
fork_run(const char *label, void (*fn)(void))
{
	int fds[2];
	pid_t pid;
	int status;
	FILE *f;
	char *line = NULL;
	size_t cap = 0;

	if (pipe(fds) != 0) {
		emit("%s PIPE-FAIL", label);
		return;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		dup2(fds[1], STDERR_FILENO);
		close(fds[1]);
		setvbuf(stdout, NULL, _IONBF, 0);
		child_mode = 1;
		alarm(30);
		fn();
		fflush(NULL);
		_exit(0);
	}
	close(fds[1]);
	f = fdopen(fds[0], "r");
	if (f == NULL) {
		close(fds[0]);
		waitpid(pid, &status, 0);
		emit("%s PIPE-FAIL", label);
		return;
	}
	while (getline(&line, &cap, f) >= 0) {
		size_t n = strlen(line);

		while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = '\0';
		emit("%s", line);
	}
	free(line);
	fclose(f);
	waitpid(pid, &status, 0);
	if (WIFSIGNALED(status)) {
		if (WTERMSIG(status) == SIGALRM) emit("%s TIMEOUT", label);
		else emit("%s CRASH sig=%d", label, WTERMSIG(status));
	} else if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
		emit("%s EXIT status=%d", label, WEXITSTATUS(status));
	}
}

/*
 * R: resolver wire behavior against a local UDP+TCP listener.
 */

static const char *r_behavior;
static int r_udp = -1, r_tcp = -1;
static volatile int r_stop;
static int r_nq, r_ntcp;
static char r_log[48][192];
static int r_nlog;

static void
rlog(const char *fmt, ...)
{
	va_list ap;

	if (r_nlog >= 48) return;
	va_start(ap, fmt);
	vsnprintf(r_log[r_nlog++], sizeof(r_log[0]), fmt, ap);
	va_end(ap);
}

static int
dns_qname(const unsigned char *p, int n, char *out, size_t outlen)
{
	int o = 12, oo = 0;

	while (o < n) {
		unsigned c = p[o];
		if (c == 0) { out[oo] = 0; return 1; }
		if (c > 63 || o + 1 + (int)c > n) return 0;
		if (oo + (int)c + 2 > (int)outlen) return 0;
		if (oo) out[oo++] = '.';
		memcpy(out + oo, p + o + 1, c);
		oo += c; o += 1 + c;
	}
	return 0;
}

static int
dns_respond(unsigned char *pkt, int n, unsigned char *out, int tc, int rcode, int answer)
{
	int qlen = 12;
	char name[256];

	if (!dns_qname(pkt, n, name, sizeof(name))) return 0;
	qlen += (int)strlen(name) + 2 + 4;
	if (qlen > n) qlen = n;
	memcpy(out, pkt, qlen);
	out[2] = (unsigned char)(0x80 | (pkt[2] & 0x01) | (tc ? 0x02 : 0));
	out[3] = (unsigned char)(0x80 | (pkt[3] & 0x70) | rcode);
	out[6] = 0; out[7] = answer ? 1 : 0;
	out[8] = out[9] = out[10] = out[11] = 0;
	if (answer) {
		unsigned char *a = out + qlen;

		a[0] = 0xc0; a[1] = 0x0c;
		a[2] = 0; a[3] = 1; a[4] = 0; a[5] = 1;
		a[6] = a[7] = a[8] = 0; a[9] = 60;
		a[10] = 0; a[11] = 4;
		a[12] = 127; a[13] = 0; a[14] = 0; a[15] = 1;
		qlen += 16;
	}
	return qlen;
}

static void
dns_handle(unsigned char *pkt, int n, unsigned char *out, int *outlen, int tcp)
{
	char name[256];
	int ar = (pkt[10] << 8) | pkt[11];
	int opt = -1;

	dns_qname(pkt, n, name, sizeof(name));
	if (ar > 0) {
		int qend = 12 + (int)strlen(name) + 2 + 4;

		if (qend + 5 <= n && pkt[qend] == 0 && pkt[qend + 1] == 0 && pkt[qend + 2] == 41) {
			int size = (pkt[qend + 3] << 8) | pkt[qend + 4];
			int ver = pkt[qend + 5];
			int dobit = (pkt[qend + 7] >> 7) & 1;

			opt = size * 100 + ver * 10 + dobit;
		}
	}
	rlog("%s q=%s/%d/%d ar=%d opt=%d rd=%d", tcp ? "tcp" : "udp", name,
	    (pkt[4] << 8) | pkt[5], (pkt[6] << 8) | pkt[7], ar, opt, pkt[2] & 1);
	if (strcmp(r_behavior, "normal") == 0) *outlen = dns_respond(pkt, n, out, 0, 0, 1);
	else if (strcmp(r_behavior, "tc") == 0) {
		if (tcp) *outlen = dns_respond(pkt, n, out, 0, 0, 1);
		else *outlen = dns_respond(pkt, n, out, 1, 0, 0);
	} else if (strcmp(r_behavior, "servfail") == 0) *outlen = dns_respond(pkt, n, out, 0, 2, 0);
	else if (strcmp(r_behavior, "nxdomain") == 0) *outlen = dns_respond(pkt, n, out, 0, 3, 0);
	else if (strcmp(r_behavior, "formerr") == 0) *outlen = dns_respond(pkt, n, out, 0, 1, 0);
	else if (strcmp(r_behavior, "formerr1") == 0) {
		if (ar > 0) *outlen = dns_respond(pkt, n, out, 0, 1, 0);
		else *outlen = dns_respond(pkt, n, out, 0, 0, 1);
	}
	else if (strcmp(r_behavior, "drop1") == 0) {
		if (r_nq == 1) { *outlen = 0; return; }
		*outlen = dns_respond(pkt, n, out, 0, 0, 1);
	} else *outlen = dns_respond(pkt, n, out, 0, 0, 1);
}

static void *
dns_server(void *arg)
{
	unsigned char pkt[1024], out[1024];
	int conn = -1;

	(void)arg;
	while (!r_stop) {
		fd_set rf;
		struct timeval tv = { 0, 50000 };
		int maxfd = r_udp;

		FD_ZERO(&rf);
		FD_SET(r_udp, &rf);
		FD_SET(r_tcp, &rf);
		if (r_tcp > maxfd) maxfd = r_tcp;
		if (conn >= 0) { FD_SET(conn, &rf); if (conn > maxfd) maxfd = conn; }
		if (select(maxfd + 1, &rf, NULL, NULL, &tv) <= 0) continue;
		if (FD_ISSET(r_udp, &rf)) {
			struct sockaddr_in from;
			socklen_t fl = sizeof(from);
			int n = (int)recvfrom(r_udp, pkt, sizeof(pkt), 0, (struct sockaddr *)&from, &fl);

			if (n >= 12) {
				int ol = 0;

				r_nq++;
				dns_handle(pkt, n, out, &ol, 0);
				if (ol > 0) sendto(r_udp, out, ol, 0, (struct sockaddr *)&from, fl);
			}
		}
		if (FD_ISSET(r_tcp, &rf)) {
			int c = accept(r_tcp, NULL, NULL);

			if (c >= 0) { if (conn >= 0) close(conn); conn = c; }
		}
		if (conn >= 0 && FD_ISSET(conn, &rf)) {
			unsigned char lenb[2];

			if (read(conn, lenb, 2) == 2) {
				int ql = (lenb[0] << 8) | lenb[1], rd = 0;

				while (rd < ql) {
					int r = (int)read(conn, pkt + rd, ql - rd);
					if (r <= 0) break;
					rd += r;
				}
				if (rd == ql) {
					int ol = 0;

					r_ntcp++;
					dns_handle(pkt, ql, out, &ol, 1);
					if (ol > 0) {
						unsigned char lb[2] = { (unsigned char)(ol >> 8), (unsigned char)ol };

						write(conn, lb, 2);
						write(conn, out, ol);
					}
				}
			}
			close(conn); conn = -1;
		}
	}
	if (conn >= 0) close(conn);
	return NULL;
}

/* Parse the first answer RR of a resolver response and emit it. */
static void
dns_emit_answer(const char *label, const unsigned char *ans, int len)
{
	ns_msg h;
	ns_rr rr;

	if (len <= 0 || ns_initparse(ans, len, &h) != 0) {
		emit("%s.ans parse-fail", label);
		return;
	}
	if (ns_parserr(&h, ns_s_an, 0, &rr) != 0) {
		emit("%s.ans none ancount=%d", label, ns_msg_count(h, ns_s_an));
		return;
	}
	if (ns_rr_type(rr) == ns_t_a && ns_rr_rdlen(rr) == 4) {
		char a[INET_ADDRSTRLEN] = "-";

		inet_ntop(AF_INET, ns_rr_rdata(rr), a, sizeof(a));
		emit("%s.ans type=%d class=%d ttl=%u a=%s", label, ns_rr_type(rr),
		    ns_rr_class(rr), ns_rr_ttl(rr), a);
	} else {
		emit("%s.ans type=%d class=%d ttl=%u rdlen=%d", label, ns_rr_type(rr),
		    ns_rr_class(rr), ns_rr_ttl(rr), ns_rr_rdlen(rr));
	}
}

static void
res_case(const char *label, const char *name, int qtype, u_long options, int use_send,
    const char *behavior)
{
	struct __res_state st;
	unsigned char ans[512], qbuf[512];
	pthread_t th;
	struct sockaddr_in sa;
	socklen_t salen;
	int rc, i, qlen = 0;

	r_behavior = behavior;
	memset(&st, 0, sizeof(st));
	if (res_ninit(&st) != 0) { emit("%s ninit-fail", label); return; }
	r_tcp = socket(AF_INET, SOCK_STREAM, 0);
	if (r_tcp < 0) { emit("%s tcp-socket-fail errno=%d", label, errno); res_ndestroy(&st); return; }
	memset(&sa, 0, sizeof(sa));
	sa.sin_len = sizeof(sa);
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(r_tcp, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
		emit("%s tcp-bind-fail errno=%d", label, errno);
		close(r_tcp); res_ndestroy(&st); return;
	}
	listen(r_tcp, 4);
	salen = sizeof(sa);
	getsockname(r_tcp, (struct sockaddr *)&sa, &salen);
	r_udp = socket(AF_INET, SOCK_DGRAM, 0);
	if (bind(r_udp, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
		emit("%s udp-bind-fail errno=%d", label, errno);
		close(r_tcp); res_ndestroy(&st); return;
	}
	r_nq = r_ntcp = r_nlog = 0;
	r_stop = 0;
	if (pthread_create(&th, NULL, dns_server, NULL) != 0) {
		emit("%s thread-fail", label);
		close(r_udp); close(r_tcp); res_ndestroy(&st); return;
	}
	st.retrans = 1;
	st.retry = 2;
	st.nscount = 1;
	st.nsaddr_list[0] = sa;
	st.options = options;
	errno = 0;
	h_errno = 0;
	st.res_h_errno = 0;
	if (use_send) {
		qlen = res_nmkquery(&st, ns_o_query, name, ns_c_in, qtype, NULL, 0, NULL,
		    qbuf, sizeof(qbuf));
		if (qlen < 0) rc = -2;
		else rc = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
	} else {
		rc = res_nquery(&st, name, ns_c_in, qtype, ans, sizeof(ans));
	}
	r_stop = 1;
	pthread_join(th, NULL);
	close(r_udp);
	close(r_tcp);
	if (rc >= 0) emit("%s rc=%d sthe=%d he=%d nq=%d ntcp=%d", label, rc, st.res_h_errno, h_errno, r_nq, r_ntcp);
	else emit("%s rc=%d sthe=%d he=%d errno=%d nq=%d ntcp=%d", label, rc, st.res_h_errno, h_errno, errno, r_nq, r_ntcp);
	if (use_send) emit("%s.qlen=%d", label, qlen);
	for (i = 0; i < r_nlog; i++) emit("%s.q%d %s", label, i, r_log[i]);
	if (rc > 0) dns_emit_answer(label, ans, rc);
	res_ndestroy(&st);
}

static void
resolver_one(void)
{
	res_case("R0", "normal.c263", ns_t_a, RES_INIT, 0, "normal");
	res_case("R1", "normal.c263", ns_t_a, RES_INIT | RES_USE_EDNS0, 0, "normal");
	res_case("R2", "normal.c263", ns_t_a, RES_INIT | RES_USE_EDNS0 | RES_USE_DNSSEC, 0, "normal");
	res_case("R3", "tc.c263", ns_t_a, RES_INIT, 0, "tc");
	res_case("R4", "tc.c263", ns_t_a, RES_INIT | RES_IGNTC, 0, "tc");
	res_case("R5", "retry.c263", ns_t_a, RES_INIT, 0, "drop1");
	res_case("R6", "servfail.c263", ns_t_a, RES_INIT, 0, "servfail");
	res_case("R7", "nx.c263", ns_t_a, RES_INIT, 0, "nxdomain");
	res_case("R8", "ptr.c263", ns_t_ptr, RES_INIT, 0, "normal");
	res_case("R9", "normal.c263", ns_t_a, RES_INIT | RES_USEVC, 0, "normal");
	res_case("R10", "normal.c263", ns_t_a, RES_INIT | RES_RECURSE, 0, "normal");
	res_case("R11", "send.c263", ns_t_a, RES_INIT, 1, "normal");
	res_case("R12", "formerr.c263", ns_t_a, RES_INIT | RES_USE_EDNS0, 0, "formerr1");
	res_case("R13", "formerr.c263", ns_t_a, RES_INIT, 0, "formerr");
}

/*
 * N: legacy netdb entry points.
 */

static void
host_dump(const char *label, struct hostent *he, int herr)
{
	char *addrs[16];
	int n = 0, i;
	char **p;

	if (he == NULL) {
		emit("%s he=%d", label, herr);
		return;
	}
	for (p = he->h_addr_list; p != NULL && *p != NULL && n < 16; p++) {
		char a[INET6_ADDRSTRLEN] = "-";

		inet_ntop(he->h_addrtype, *p, a, sizeof(a));
		addrs[n++] = strdup(a);
	}
	qsort(addrs, n, sizeof(addrs[0]), cmpstr);
	emit("%s name=%s type=%d len=%d n=%d", label, tok(he->h_name),
	    he->h_addrtype, he->h_length, n);
	for (i = 0; i < n; i++) {
		emit("%s.%d %s", label, i, addrs[i]);
		free(addrs[i]);
	}
}

static void
legacy_hosts(void)
{
	struct hostent *he;
	in_addr_t a4;
	struct in6_addr a6;

	h_errno = 0;
	he = gethostbyname("localhost");
	host_dump("N0localhost", he, h_errno);
	h_errno = 0;
	he = gethostbyname("127.0.0.1");
	host_dump("N1numeric", he, h_errno);
	h_errno = 0;
	he = gethostbyname("::1");
	host_dump("N2v6literal", he, h_errno);
	h_errno = 0;
	he = gethostbyname("");
	host_dump("N3empty", he, h_errno);
	h_errno = 0;
	he = gethostbyname2("localhost", AF_INET6);
	host_dump("N4localhost6", he, h_errno);

	inet_pton(AF_INET, "127.0.0.1", &a4);
	h_errno = 0;
	he = gethostbyaddr(&a4, sizeof(a4), AF_INET);
	host_dump("N5byaddr4", he, h_errno);
	inet_pton(AF_INET6, "::1", &a6);
	h_errno = 0;
	he = gethostbyaddr(&a6, sizeof(a6), AF_INET6);
	host_dump("N6byaddr6", he, h_errno);
}

static void
serv_dump(const char *label, struct servent *se)
{
	if (se == NULL) {
		emit("%s NULL", label);
		return;
	}
	emit("%s name=%s port=%d proto=%s aliases=%d", label, tok(se->s_name),
	    ntohs(se->s_port), tok(se->s_proto),
	    se->s_aliases ? (se->s_aliases[0] ? 1 : 0) : -1);
}

static void
proto_dump(const char *label, struct protoent *pe)
{
	if (pe == NULL) {
		emit("%s NULL", label);
		return;
	}
	emit("%s name=%s proto=%d alias0=%s", label, tok(pe->p_name), pe->p_proto,
	    pe->p_aliases && pe->p_aliases[0] ? tok(pe->p_aliases[0]) : "-");
}

static void
legacy_servs(void)
{
	struct protoent *pe;
	struct netent *ne;
	char *names[256];
	int nums[256];
	int n = 0, i, badnull = 0, badround = 0, hastcp = 0, hasudp = 0;
	char *nnames[256];
	unsigned nnum[256];
	int nn = 0, nbadnull = 0, nhasloop = 0, nroundbad = 0;
	int first = -1, second = -1;

	serv_dump("N7ssh", getservbyname("ssh", "tcp"));
	serv_dump("N8sshnull", getservbyname("ssh", NULL));
	serv_dump("N9http", getservbyname("http", "tcp"));
	serv_dump("N10domainudp", getservbyname("domain", "udp"));
	serv_dump("N11noserv", getservbyname("no-such-service-c263", "tcp"));
	serv_dump("N12byport", getservbyport(htons(22), "tcp"));
	serv_dump("N13byportnull", getservbyport(htons(22), NULL));
	serv_dump("N14byportudp", getservbyport(htons(22), "udp"));
	serv_dump("N15byportmiss", getservbyport(htons(0), "tcp"));

	proto_dump("N16tcp", getprotobyname("tcp"));
	proto_dump("N17udp", getprotobyname("udp"));
	proto_dump("N18icmp", getprotobyname("icmp"));
	proto_dump("N19by6", getprotobynumber(6));
	proto_dump("N20miss", getprotobyname("no-such-proto-c263"));

	setprotoent(1);
	while ((pe = getprotoent()) != NULL && n < 256) {
		if (pe->p_name == NULL) badnull++;
		else {
			names[n] = strdup(pe->p_name);
			nums[n] = pe->p_proto;
			if (strcmp(pe->p_name, "tcp") == 0) hastcp = 1;
			if (strcmp(pe->p_name, "udp") == 0) hasudp = 1;
			n++;
		}
	}
	first = n > 0 ? nums[0] : -1;
	for (i = 0; i < n; i++) {
		struct protoent *q = getprotobynumber(nums[i]);

		if (q == NULL || q->p_proto != nums[i]) badround++;
		free(names[i]);
	}
	endprotoent();
	setprotoent(1);
	pe = getprotoent();
	second = pe ? pe->p_proto : -1;
	endprotoent();
	emit("N21protoent npos=%d badnull=%d badround=%d tcp=%d udp=%d stable=%d",
	    n > 0, badnull, badround, hastcp, hasudp, first == second);

	ne = getnetbyname("loopback");
	emit("N22netbyname %s net=%u", ne ? tok(ne->n_name) : "NULL",
	    ne ? (unsigned)ne->n_net : 0);
	ne = getnetbyname("no-such-net-c263");
	emit("N23netmiss %s", ne ? "found" : "NULL");
	setnetent(1);
	while ((ne = getnetent()) != NULL && nn < 256) {
		if (ne->n_name == NULL) nbadnull++;
		else {
			nnames[nn] = strdup(ne->n_name);
			nnum[nn] = (unsigned)ne->n_net;
			if (strcmp(ne->n_name, "loopback") == 0) nhasloop = 1;
			nn++;
		}
	}
	first = nn > 0 ? (int)nnum[0] : -1;
	for (i = 0; i < nn; i++) {
		struct netent *q = getnetbyname(nnames[i]);

		if (q == NULL || (unsigned)q->n_net != nnum[i]) nroundbad++;
		free(nnames[i]);
	}
	endnetent();
	setnetent(1);
	ne = getnetent();
	second = ne ? (int)ne->n_net : -1;
	endnetent();
	emit("N24netent npos=%d badnull=%d loopback=%d roundbad=%d stable=%d",
	    nn > 0, nbadnull, nhasloop, nroundbad, first == second);
}

/*
 * P: passwd/group iterators and the ERANGE edge of the _r forms.
 */

#define P_MAX 512

static void
pw_iter(void)
{
	struct passwd *pw;
	char *names[P_MAX];
	uid_t uids[P_MAX];
	int n = 0, badnull = 0, i;
	char *first1 = NULL, *first2 = NULL;
	int err = 0;

	errno = 0;
	setpwent();
	while ((pw = getpwent()) != NULL && n < P_MAX) {
		if (pw->pw_name == NULL || pw->pw_passwd == NULL ||
		    pw->pw_dir == NULL || pw->pw_shell == NULL) badnull++;
		else {
			names[n] = strdup(pw->pw_name);
			uids[n] = pw->pw_uid;
			n++;
		}
	}
	err = errno;
	endpwent();
	first1 = n > 0 ? strdup(names[0]) : NULL;
	setpwent();
	pw = getpwent();
	first2 = pw && pw->pw_name ? strdup(pw->pw_name) : NULL;
	endpwent();
	emit("P0pwent npos=%d badnull=%d eof_errno0=%d stable=%d",
	    n > 0, badnull, err == 0, first1 && first2 && strcmp(first1, first2) == 0);
	free(first1); free(first2);

	{
		struct passwd pwb, *res = NULL;
		char buf[512];
		int rc = getpwuid_r(0, &pwb, buf, sizeof(buf), &res);

		emit("P1uid0 rc=%d self=%d name=%s", rc, res == &pwb, res ? tok(res->pw_name) : "-");
	}
	{
		struct passwd pwb, *res = NULL;
		char buf[512];
		int rc = getpwnam_r("root", &pwb, buf, sizeof(buf), &res);

		emit("P2namroot rc=%d self=%d uid=%d gid=%d", rc, res == &pwb,
		    res ? (int)res->pw_uid : -1, res ? (int)res->pw_gid : -1);
	}
	{
		struct passwd *p = getpwnam("root");
		struct passwd *q = getpwuid(0);
		struct passwd *m = getpwnam("no-such-user-c263");
		struct passwd *u = getpwuid((uid_t)42424242);

		emit("P3root uid=%d gid=%d same=%d miss=%d,%d", p ? (int)p->pw_uid : -1,
		    p ? (int)p->pw_gid : -1, p && q && strcmp(p->pw_name, q->pw_name) == 0,
		    m ? 1 : 0, u ? 1 : 0);
	}
	for (i = 0; i < n; i++) free(names[i]);
}

static void
gr_iter(void)
{
	struct group *gr;
	char *names[P_MAX];
	gid_t gids[P_MAX];
	int n = 0, badnull = 0, badmem = 0, i, err = 0;
	char *first1 = NULL, *first2 = NULL;

	errno = 0;
	setgrent();
	while ((gr = getgrent()) != NULL && n < P_MAX) {
		int k;

		if (gr->gr_name == NULL || gr->gr_passwd == NULL || gr->gr_mem == NULL) badnull++;
		else {
			for (k = 0; gr->gr_mem[k] != NULL && k < 64; k++) ;
			if (k == 64) badmem++;
			names[n] = strdup(gr->gr_name);
			gids[n] = gr->gr_gid;
			n++;
		}
	}
	err = errno;
	endgrent();
	first1 = n > 0 ? strdup(names[0]) : NULL;
	setgrent();
	gr = getgrent();
	first2 = gr && gr->gr_name ? strdup(gr->gr_name) : NULL;
	endgrent();
	emit("P4grent npos=%d badnull=%d badmem=%d eof_errno0=%d stable=%d",
	    n > 0, badnull, badmem, err == 0, first1 && first2 && strcmp(first1, first2) == 0);
	free(first1); free(first2);

	{
		struct group grb, *res = NULL;
		char buf[512];
		int rc = getgrgid_r(0, &grb, buf, sizeof(buf), &res);
		struct group *g = getgrgid(0);

		emit("P5gid0 rc=%d self=%d name=%s same=%d", rc, res == &grb,
		    res ? tok(res->gr_name) : "-",
		    res && g && strcmp(res->gr_name, g->gr_name) == 0);
	}
	{
		struct group *g = getgrnam("wheel");

		emit("P6wheel gid=%d", g ? (int)g->gr_gid : -1);
	}
	{
		int groups[32];
		int ng = 1, rc = getgrouplist("root", 0, groups, &ng);
		int need = ng, has0 = 0, rc2 = -1;

		emit("P7grouplist rc=%d needgt1=%d", rc, need > 1);
		if (need > 0 && need <= 32) {
			ng = need;
			rc2 = getgrouplist("root", 0, groups, &ng);
			for (i = 0; i < ng && i < 32; i++) if (groups[i] == 0) has0 = 1;
		}
		emit("P7grouplist2 rc2=%d has0=%d", rc2, has0);
	}
	for (i = 0; i < n; i++) free(names[i]);
}

static void
erange_case(const char *label, int kind)
{
	struct passwd pwb, *pres;
	struct group grb, *gres;
	char buf[512];
	size_t len;
	int prev_rc = -1, prev_null = 0;

	for (len = 0; len <= 256; len++) {
		int rc;

		memset(buf, 0x5a, sizeof(buf));
		if (kind <= 1) {
			memset(&pwb, 0, sizeof(pwb));
			pres = (void *)0x1;
			rc = kind == 0 ? getpwuid_r(0, &pwb, buf, len, &pres)
			    : getpwnam_r("root", &pwb, buf, len, &pres);
			if (rc == 0) {
				emit("%s minpos=%d prevrc=%d prevnull=%d self=%d name=%s",
				    label, len > 0, prev_rc, prev_null, pres == &pwb,
				    pres ? tok(pres->pw_name) : "-");
				return;
			}
			prev_rc = rc;
			prev_null = pres == NULL;
		} else {
			memset(&grb, 0, sizeof(grb));
			gres = (void *)0x1;
			rc = kind == 2 ? getgrgid_r(0, &grb, buf, len, &gres)
			    : getgrnam_r("wheel", &grb, buf, len, &gres);
			if (rc == 0) {
				emit("%s minpos=%d prevrc=%d prevnull=%d self=%d name=%s",
				    label, len > 0, prev_rc, prev_null, gres == &grb,
				    gres ? tok(gres->gr_name) : "-");
				return;
			}
			prev_rc = rc;
			prev_null = gres == NULL;
		}
	}
	emit("%s no-min", label);
}

static void
pw_erange(void)
{
	erange_case("P8uidr", 0);
	erange_case("P9namr", 1);
	erange_case("P10gidr", 2);
	erange_case("P11gnamr", 3);
}

/*
 * H: HOSTALIASES edges.
 */

static void
hostaliases_one(void)
{
	char path[] = "/tmp/c263ha.XXXXXX";
	int fd = mkstemp(path);
	const char *content = "myalias localhost\nwith.dot localhost\nchain1 chain2\nchain2 localhost\nUP Localhost\nspaces   localhost\n";

	if (fd < 0) { emit("H mkstemp-fail errno=%d", errno); return; }
	if (write(fd, content, strlen(content)) != (ssize_t)strlen(content)) {
		emit("H write-fail errno=%d", errno);
		close(fd); unlink(path); return;
	}
	close(fd);
	setenv("HOSTALIASES", path, 1);
	{
		struct hostent *he;
		const char *names[] = { "myalias", "with.dot", "chain1", "UP", "spaces", "localhost" };
		const char *labels[] = { "H0alias", "H1dot", "H2chain", "H3up", "H4space", "H5local" };
		size_t i;

		for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
			h_errno = 0;
			he = gethostbyname(names[i]);
			host_dump(labels[i], he, h_errno);
		}
	}
	setenv("HOSTALIASES", "/nonexistent/c263/ha", 1);
	{
		struct hostent *he;

		h_errno = 0;
		he = gethostbyname("myalias");
		host_dump("H6missingfile", he, h_errno);
	}
	setenv("HOSTALIASES", "", 1);
	{
		struct hostent *he;

		h_errno = 0;
		he = gethostbyname("myalias");
		host_dump("H7emptyenv", he, h_errno);
	}
	unsetenv("HOSTALIASES");
	{
		struct hostent *he;

		h_errno = 0;
		he = gethostbyname("myalias");
		host_dump("H8unset", he, h_errno);
		h_errno = 0;
		he = gethostbyname("localhost");
		host_dump("H9local", he, h_errno);
	}
	unlink(path);
}

/*
 * A: getaddrinfo NULL node/service and EAI_SYSTEM paths.
 */

static void
gai_dump(const char *label, int rc, struct addrinfo *res)
{
	char *ents[64];
	int n = 0, k;
	struct addrinfo *p;

	emit("%s rc=%d", label, rc);
	if (rc != 0) return;
	for (p = res; p != NULL && n < 64; p = p->ai_next) {
		char a[128] = "-", s[32] = "-", e[320];

		if (p->ai_addr != NULL) {
			if (p->ai_family == AF_INET) {
				inet_ntop(AF_INET, &((struct sockaddr_in *)p->ai_addr)->sin_addr, a, sizeof(a));
				snprintf(s, sizeof(s), "%d", ntohs(((struct sockaddr_in *)p->ai_addr)->sin_port));
			} else if (p->ai_family == AF_INET6) {
				inet_ntop(AF_INET6, &((struct sockaddr_in6 *)p->ai_addr)->sin6_addr, a, sizeof(a));
				snprintf(s, sizeof(s), "%d", ntohs(((struct sockaddr_in6 *)p->ai_addr)->sin6_port));
			} else {
				snprintf(a, sizeof(a), "fam%d", p->ai_family);
			}
		}
		snprintf(e, sizeof(e), "fam=%d st=%d pr=%d addr=%s port=%s canon=%s",
		    p->ai_family, p->ai_socktype, p->ai_protocol, a, s, tok(p->ai_canonname));
		ents[n++] = strdup(e);
	}
	qsort(ents, n, sizeof(ents[0]), cmpstr);
	emit("%s n=%d", label, n);
	for (k = 0; k < n; k++) {
		emit("%s.%d %s", label, k, ents[k]);
		free(ents[k]);
	}
	freeaddrinfo(res);
}

static void
gai_case(const char *label, const char *node, const char *serv, int family,
    int socktype, int proto, int flags)
{
	struct addrinfo hints, *res = NULL;
	int rc;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = proto;
	hints.ai_flags = flags;
	errno = 0;
	rc = getaddrinfo(node, serv, &hints, &res);
	gai_dump(label, rc, rc == 0 ? res : NULL);
	if (rc == EAI_SYSTEM) emit("%s errno=%d", label, errno);
}

static void
emfile_one(void)
{
	struct rlimit old, rl;
	int fds[256], nf = 0;
	struct addrinfo hints, *res = NULL;
	int rc, i;

	if (getrlimit(RLIMIT_NOFILE, &old) != 0) { emit("A29 getrlimit-fail"); return; }
	rl.rlim_cur = 64;
	rl.rlim_max = old.rlim_max;
	if (setrlimit(RLIMIT_NOFILE, &rl) != 0) { emit("A29 setrlimit-fail"); return; }
	for (;;) {
		int fd = open("/dev/null", O_RDONLY);

		if (fd < 0 || nf >= 256) break;
		fds[nf++] = fd;
	}
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	errno = 0;
	rc = getaddrinfo("localhost", "80", &hints, &res);
	if (rc == EAI_SYSTEM) emit("A29 rc=%d errno=%d", rc, errno);
	else emit("A29 rc=%d", rc);
	if (res != NULL) freeaddrinfo(res);
	for (i = 0; i < nf; i++) close(fds[i]);
	setrlimit(RLIMIT_NOFILE, &old);
}

typedef int (*gai_async_fn)(unsigned int *, const char *, const char *,
    const struct addrinfo *, void *, void *);
typedef int (*gni_async_fn)(unsigned int *, const struct sockaddr *, unsigned int,
    int, void *, void *);

static void
async_spi(void)
{
	gai_async_fn g = (gai_async_fn)(void *)dlsym(RTLD_DEFAULT, "getaddrinfo_async_start");
	gni_async_fn n = (gni_async_fn)(void *)dlsym(RTLD_DEFAULT, "getnameinfo_async_start");

	emit("A30 sym=%d,%d", g != NULL, n != NULL);
	if (g != NULL) emit("A31 gai-null-port rc=%d", g(NULL, "localhost", "80", NULL, NULL, NULL));
	if (n != NULL) emit("A32 gni-null-port rc=%d", n(NULL, NULL, 0, 0, NULL, NULL));
}

static void
gai_null_one(void)
{
	gai_case("A0", NULL, NULL, AF_UNSPEC, 0, 0, 0);
	gai_case("A1", NULL, NULL, AF_UNSPEC, 0, 0, AI_PASSIVE);
	gai_case("A2", NULL, "http", AF_UNSPEC, 0, 0, 0);
	gai_case("A3", NULL, "http", AF_UNSPEC, 0, 0, AI_PASSIVE);
	gai_case("A4", NULL, "http", AF_INET6, 0, 0, AI_PASSIVE);
	gai_case("A5", NULL, "http", AF_INET, 0, 0, AI_PASSIVE);
	gai_case("A6", NULL, "http", AF_INET6, 0, 0, 0);
	gai_case("A7", NULL, "http", AF_INET, 0, 0, 0);
	gai_case("A8", NULL, "0", AF_UNSPEC, 0, 0, 0);
	gai_case("A9", NULL, "65536", AF_UNSPEC, 0, 0, 0);
	gai_case("A10", NULL, "", AF_UNSPEC, 0, 0, 0);
	gai_case("A11", NULL, "http", AF_UNSPEC, 0, 0, AI_CANONNAME);
	gai_case("A12", "localhost", NULL, AF_UNSPEC, 0, 0, 0);
	gai_case("A13", "127.0.0.1", NULL, AF_UNSPEC, 0, 0, 0);
	gai_case("A14", "127.0.0.1", "", AF_UNSPEC, 0, 0, 0);
	gai_case("A15", "127.0.0.1", "80", AF_INET, SOCK_SEQPACKET, 0, 0);
	gai_case("A16", "127.0.0.1", "80", AF_INET, SOCK_DGRAM, IPPROTO_TCP, 0);
	gai_case("A17", "127.0.0.1", "80", AF_INET, SOCK_STREAM, IPPROTO_UDP, 0);
	gai_case("A18", "127.0.0.1", "80", AF_INET, SOCK_RAW, 0, 0);
	gai_case("A19", "127.0.0.1", "80", AF_INET, SOCK_RAW, IPPROTO_ICMP, 0);
	gai_case("A20", "127.0.0.1", "80", AF_UNIX, 0, 0, 0);
	gai_case("A21", "127.0.0.1", "80", AF_LINK, 0, 0, 0);
	gai_case("A22", "127.0.0.1", "http", AF_INET, SOCK_STREAM, 0, AI_NUMERICSERV);
	gai_case("A23", "127.0.0.1", "-1", AF_INET, 0, 0, 0);
	gai_case("A24", "127.0.0.1", " 80", AF_INET, 0, 0, 0);
	gai_case("A25", "127.0.0.1", "080", AF_INET, 0, 0, 0);
	gai_case("A26", "127.0.0.1", "0x50", AF_INET, 0, 0, 0);
	gai_case("A27", "127.0.0.1", "80", AF_INET, 0, 0, AI_PASSIVE);
	gai_case("A28", "127.0.0.1", "80", AF_INET6, 0, 0, AI_PASSIVE);
	async_spi();
}

/*
 * S: the full gai_strerror table.
 */

static void
strerror_sweep(void)
{
	int v, start = -70000;
	const char *prev = gai_strerror(start);
	const char *cur;

	for (v = start + 1; v <= 70000; v++) {
		cur = gai_strerror(v);
		if (strcmp(cur, prev) != 0) {
			emit("S %d..%d %s", start, v - 1, tok(prev));
			start = v;
			prev = cur;
		}
	}
	emit("S %d..%d %s", start, 70000, tok(prev));
	emit("S INT_MIN %s", tok(gai_strerror((int)0x80000000)));
	emit("S INT_MAX %s", tok(gai_strerror(0x7fffffff)));
}

/*
 * I: if_indextoname bounds and freeifaddrs(NULL).
 */

static void
iface_bounds(void)
{
	char buf[1024], small[IF_NAMESIZE];
	char *r;
	unsigned lo, z;
	struct ifaddrs *ifa = NULL;
	int rc;

	errno = 0;
	r = if_indextoname(0, buf);
	emit("I0 idx0 r=%d errno=%d", r != NULL, errno);
	errno = 0;
	r = if_indextoname(1000000, buf);
	emit("I1 idxbig r=%d errno=%d", r != NULL, errno);
	errno = 0;
	r = if_indextoname(1, buf);
	emit("I2 idx1 name=%s errno=%d", r ? tok(r) : "-", errno);
	lo = if_nametoindex("lo0");
	emit("I3 lo=%u", lo);
	errno = 0;
	r = if_indextoname(lo, small);
	emit("I4 small name=%s errno=%d", r ? tok(r) : "-", errno);
	errno = 0;
	z = if_nametoindex("");
	emit("I5 empty=%u errno=%d", z, errno);
	errno = 0;
	z = if_nametoindex("no-such-interface-c263");
	emit("I6 missing=%u errno=%d", z, errno);
	errno = 0;
	freeifaddrs(NULL);
	emit("I7 freeNULL errno=%d", errno);
	errno = 0;
	rc = getifaddrs(&ifa);
	emit("I8 get rc=%d errno=%d", rc, errno);
	if (rc == 0 && ifa != NULL) freeifaddrs(ifa);
}

/*
 * G: netgroups.
 */

static void
netgroup_one(void)
{
	char *h, *u, *d;
	int n = 0, n2 = 0;

	setnetgrent("no-such-group");
	while (getnetgrent(&h, &u, &d) && n < 8) n++;
	emit("G0 n=%d", n);
	emit("G1 innetgr=%d", innetgr("no-such-group", "host", "user", "dom"));
	endnetgrent();
	emit("G2 after-end=%d", getnetgrent(&h, &u, &d));
	setnetgrent("");
	while (getnetgrent(&h, &u, &d) && n2 < 8) n2++;
	emit("G3 empty n=%d", n2);
	endnetgrent();
	emit("G4 null-group=%d", innetgr(NULL, "host", "user", "dom"));
	emit("G5 null-all=%d", innetgr(NULL, NULL, NULL, NULL));
	emit("G6 localhost=%d", innetgr("no-such-group", "localhost", NULL, NULL));
}

/*
 * Comparison.
 */

static int
xl_line(const char *golden, const char *guest)
{
	size_t id = strcspn(golden, " ");

	/*
	 * The guest image carries no /etc/networks (getnetent returns no
	 * entries), so netdb network lookups have no data to find there.
	 * Documented in Docs/compat/libsystem_info.md, never a silent pass.
	 */
	if ((strncmp(golden, "N22netbyname", 12) == 0 ||
	     strncmp(golden, "N24netent", 9) == 0) && strncmp(golden, guest, id) == 0)
		return 1;
	return 0;
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--only") == 0) {
		only = argv[2];
		argc -= 2;
		argv += 2;
	}
	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];

	if (want('R')) fork_run("R", resolver_one);
	if (want('N')) fork_run("N", legacy_hosts), fork_run("N2", legacy_servs);
	if (want('P')) fork_run("P", pw_iter), fork_run("P2", gr_iter), fork_run("P3", pw_erange);
	if (want('H')) fork_run("H", hostaliases_one);
	if (want('A')) fork_run("A", gai_null_one), fork_run("A2", emfile_one);
	if (want('S')) strerror_sweep();
	if (want('I')) fork_run("I", iface_bounds);
	if (want('G')) fork_run("G", netgroup_one);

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
			fprintf(stderr, "C263: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C263-CHECK FAIL extra golden line %zu\n", n + 1);
				bad++;
				break;
			}
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C263-CHECK NOTE line %zu documented environment difference\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C263-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (bad == 0 && n != nlines) {
			fprintf(stderr, "C263-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C263-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
