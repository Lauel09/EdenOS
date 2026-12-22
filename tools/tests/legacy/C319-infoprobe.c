/*
 * C319: libresolv breadth-21 parity probe.
 *
 * C319 groups at the end: R7 res_state option corners (RES_INSECURE1/2,
 * RES_STAYOPEN TCP socket lifetime), QB res_nquery answer-buffer edges,
 * DX dn_comp/dn_expand malformed names, NP ns_parserr/ns_name_* record
 * corners, DQ resolver search/domain ordering through dns_open(file),
 * DI automatic EDNS0 OPT vs answer size, HF h_errno/errno across fork,
 * MT _res mutex and per-thread state under concurrency, SY4 remaining
 * symbol presence.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Extends C287 (477 pinned lines, Docs/compat/libresolv.md); the 477
 * C287 lines keep their exact order and content. The C287 description
 * below still applies to its own groups.
 *
 * C287: libresolv breadth-18 parity probe.
 *
 * C287 groups: AP helper APIs (res_nametoclass/nametotype/
 * mailok/get_*suffix), TH thread-local state lifetime, ND res_nsend
 * argument/error mapping, CF resolver-config parsing edges.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Extends C277 (444 pinned lines, Docs/compat/libresolv.md); the 444
 * C277 lines keep their exact order and content. The C277 description
 * below still applies to its own groups.
 *
 * C277: libresolv breadth-17 parity probe.
 *
 * C277 groups at the end: RN res_nameinquery/res_queriesmatch message
 * edges, SE rcode -> h_errno mapping and res_nsend argument errors,
 * TF EDNS0 OPT carried into the TCP retry, TL __res_state identity
 * across threads and fresh _res initialization (self-exec --fresh),
 * RS public symbol-name presence, IO res_nisourserver matching.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Extends C268 (410 pinned lines, Docs/compat/libresolv.md); the 410
 * C268 lines keep their exact order and content. The C268 description
 * follows and still applies to its own groups.
 *
 * C268: libresolv breadth-16 parity probe.
 *
 * C268 groups at the end: QE automatic EDNS0 in res_nquery (OPT append,
 * FORMERR fallback, RES_F_EDNS0ERR), MQ res_nmkquery type/opcode/data/
 * class matrix, RO RES_ROTATE server rotation.
 *
 * Extends C247 (273 pinned lines, Docs/compat/libresolv.md) with the
 * C268 groups at the end (the C268 section before main()): res_*
 * option/state edges, dn_expand/dn_skipname boundaries, config search
 * order, EDNS/OPT corners, timeout/retry and hostent parsing. The 273
 * C247 lines keep their exact order and content.
 *
 * The C247 description follows.
 *
 * Extends C235 (237 pinned lines, Docs/compat/libresolv.md) with new
 * corners; the 237 C235 lines keep their exact order and content. The
 * C247 groups, all host-pinned:
 *   Z dns_open(file) config parsing: domain vs search, six search
 *     entries, multi-word search line, comments/blank/leading blanks,
 *     port before/after nameserver, MAXNS servers (v4+v6), malformed
 *     and addr:port nameserver forms, options ndots order, trailing-dot
 *     search entry
 *   B p_option names not covered by P05, RES_NOALIASES (HOSTALIASES),
 *     RES_DEFNAMES off (no search), RES_NOTLDQUERY (no final as-is try)
 *   O dn_comp 14-bit pointer boundary (suffix at 0x3ff0 vs 0x4000),
 *     exact-size buffer, root/empty name, dn_expand pointer chain and
 *     end-of-message pointer, over-255-byte expanded name
 *   U res_nsearch ndots=1/2 order, trailing dot, root search entry,
 *     six-entry search list, global res_search
 *   V res_nopt payload 0/512/65535/65536/-1, minimal buffer, two OPT
 *     RRs, pre-set arcount, RES_USE_DNSSEC DO flag, res_nopt_rdata
 *     boundaries
 *   J1 no retry on SERVFAIL or NXDOMAIN
 *
 * The C235 description below still applies to its own groups.
 *   A dn_comp compression table, dn_expand loop/forward/overrun/bad
 *     label, dn_skipname edges, res_hnok label/total length limits,
 *     res_ownok/res_mailok/res_dnok boundary chars
 *   C ns_initparse short/oversized counts, ns_skiprr negative/beyond
 *     and bad sections, ns_parserr -1 sequence/out of range/malformed
 *     rdlength, ns_parserr2 fields incl. OPT, ns_msg_getflag
 *   D ns_parse_ttl overflow/mixed units, ns_format_ttl boundaries,
 *     ns_datetosecs leap-year and invalid-field edges
 *   F res_setservers/res_getservers MAXNS overflow, count arguments,
 *     negative count, mixed/unsupported families, sin6_scope_id
 *   I res_nopt_rdata option framing, RDLEN accumulation, bad
 *     pointers, second OPT RR, RES_USE_DNSSEC DO flag
 *   J UDP retry/timeout matrix with a server that answers only after
 *     N queries (query count encoded in the A address): retry 0/2/3,
 *     retrans 0, RES_USEVC without a TCP listener, wrong-id replies
 *   L res_hostalias alias-file edges: duplicate, no trailing newline,
 *     no value, leading space/tab, over-long value truncation
 *   M res_nquerydomain name/domain combinations, NULL/empty/root
 *     domain, trailing dot, over-long name and name+domain
 *
 * Slice history (not redone here): C194/C204/C210/C215/C220/C224/
 * C227/C232 - see Docs/compat/libresolv.md and Docs/compat/C227.md.

 *   W res_mkquery (global) wire/framing edges + res_close effect
 *   S res_send/res_nsend against a scripted local UDP server:
 *     wrong-id, wrong-question and wrong-source first replies,
 *     silent server, TC reply, small/NULL answer buffers, bad
 *     query lengths; global res_send/res_query paths
 *   Y dns_open(file) + dns_query/dns_search/dns_lookup against the
 *     scripted server; dns_server_list and dns_all_server_addrs and
 *     dns_async_start via dlsym (no SDK header prototype exists for
 *     these; signatures from in-repo Apple source dns.c:1732,
 *     dns_util.c:2000, dns_async.c:119 -- presence/behaviour pinned
 *     only through those signatures)
 *   T TSIG signing with a real hmac-md5 key via res_nsendsigned
 *     (ns_sign's key parameter is a DST_KEY*, ns_sign.c:98, not
 *     ns_tsig_key; the public entry is res_sendsigned.c), captured
 *     signed query verified with ns_verify, ns_sign NULL-key forms
 *   K p_class/p_type sweeps, p_cdname/p_cdnname/p_fqname/p_fqnname
 *   H gethostbyaddr length/family corners, gethostbyname2 numeric
 *     v6 forms, NULL-name crash pins
 *   X re-probes of the C224 xl notes (O02 bsuffix, O11 nscount,
 *     R01 dretrans) by measurement, plus explicit-server control
 *     cases, res_nrandomid/res_randomid statistics, dlsym presence
 *
 * Each case runs in its own child process, so a crash or hang is a
 * pinned line instead of killing the probe. Lines are
 * "ID key=value ..."; --check compares them byte for byte with
 * the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#include <netdb.h>
#include <poll.h>
#include <pthread.h>
#include <resolv.h>
#include <dns.h>
#include <dns_util.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/*
 * Force the resolv.conf-file path in dns_open on both sides
 * (C215/C210 precedent): with dnsinfo present the host would
 * otherwise take the SystemConfiguration path.
 */
static int dnsconf_calls;

void *
dns_configuration_copy(void)
{
	dnsconf_calls++;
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
		fprintf(stderr, "C319: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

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
		setvbuf(stdout, NULL, _IONBF, 0);
		alarm(25);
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

		while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
			line[--n] = 0;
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

static const char *
hexstr(const void *p, size_t n)
{
	static char out[2 * 600 + 1];
	const unsigned char *b = p;
	size_t i;

	if (n > 600) n = 600;
	for (i = 0; i < n; i++) sprintf(out + 2 * i, "%02x", b[i]);
	out[2 * n] = '\0';
	return out;
}

static void
sanitize(char *s)
{
	char *p;

	for (p = s; *p; p++) {
		if (*p == '\n') {
			memmove(p + 2, p + 1, strlen(p + 1) + 1);
			p[0] = '\\';
			p[1] = 'n';
			p++;
		}
	}
}

static int cur_id;

static void
env_clear(void)
{
	unsetenv("RES_OPTIONS");
	unsetenv("LOCALDOMAIN");
	unsetenv("RES_RETRY");
	unsetenv("RES_RETRY_TIMEOUT");
	unsetenv("HOSTALIASES");
	/* launchd's XPC_FLAGS makes mDNS lookups fail on the host */
	unsetenv("XPC_FLAGS");
}

/* Zero the 2-byte DNS id in a copy so wire hex is golden-stable. */
static void
print_wire(const char *tag, const unsigned char *m, int len)
{
	unsigned char tmp[1024];

	if (len < 0) {
		printf("%s rneg errno=%d\n", tag, errno);
		return;
	}
	if (len > (int)sizeof(tmp)) len = sizeof(tmp);
	memcpy(tmp, m, (size_t)len);
	if (len >= 2) tmp[0] = tmp[1] = 0;
	printf("%s len=%d hex=%s\n", tag, len, hexstr(tmp, (size_t)len));
}

/* ------------------------------------------------------------------ */
/* Scripted local UDP server shared by S/Y/T cases.                    */
/*                                                                     */
/* mode 0 normal A answer / NXDOMAIN other qtypes                      */
/* mode 1 first reply carries a wrong id, then the correct reply       */
/* mode 2 first reply answers a different question, then correct       */
/* mode 3 first reply comes from a different source port, then correct */
/* mode 4 silent (never replies)                                       */
/* mode 5 TC=1 reply, no answers                                       */
/* mode 6 A answer only for www.test.org, NXDOMAIN otherwise           */
/* mode 8 normal answer + raw query captured to the trace pipe         */

static int srv_fd, srv_altfd = -1, trace_rd = -1, trace_wr = -1;
static pid_t srv_pid = -1;
static int srv_port;
static int srv_k;	/* mode 10: stay silent for the first srv_k queries */

static void
srv_send_answer(int fd, const unsigned char *q, int n,
    const struct sockaddr_in *from, socklen_t fl, int wrongq)
{
	unsigned char r[4096];
	unsigned char *p;
	HEADER *rh;
	char qn[256];
	int ql, qt, qc;

	ql = dn_expand(q, q + n, q + 12, qn, sizeof(qn));
	if (ql < 0) return;
	qt = ns_get16(q + 12 + ql);
	qc = ns_get16(q + 12 + ql + 2);
	memcpy(r, q, (size_t)(12 + ql + 4));
	rh = (HEADER *)r;
	rh->qr = 1; rh->aa = 1; rh->ra = 1; rh->tc = 0; rh->rcode = 0;
	rh->ancount = 0; rh->nscount = 0; rh->arcount = 0;
	p = r + 12 + ql + 4;
	if (qt != T_A) {
		rh->rcode = ns_r_nxdomain;
	} else if (wrongq) {
		/* rebuild with a different question name */
		unsigned char *w = r + 12;

		*w++ = 5; memcpy(w, "other", 5); w += 5;
		*w++ = 7; memcpy(w, "example", 7); w += 7;
		*w++ = 4; memcpy(w, "test", 4); w += 4;
		*w++ = 0;
		ns_put16(T_A, w); w += 2;
		ns_put16(qc, w); w += 2;
		p = w;
		*p++ = 0xc0; *p++ = 0x0c;
		ns_put16(T_A, p); p += 2;
		ns_put16(qc, p); p += 2;
		ns_put32(300, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9; p += 4;
		rh->ancount = htons(1);
	} else {
		*p++ = 0xc0; *p++ = 12;
		ns_put16(T_A, p); p += 2;
		ns_put16(qc, p); p += 2;
		ns_put32(300, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9; p += 4;
		rh->ancount = htons(1);
	}
	(void)!sendto(fd, r, (size_t)(p - r), 0,
	    (const struct sockaddr *)from, fl);
}

static void
serve_loop(int mode)
{
	unsigned char q[4096];
	struct sockaddr_in from;
	socklen_t fl;
	int i, n, first = 1;
	int qcount = 0;
	char qn[256];
	char tl[160];
	int tll, ql, qt, qc;

	close(STDIN_FILENO);
	close(STDOUT_FILENO);
	close(STDERR_FILENO);
	for (i = 0; i < 16; i++) {
		fl = sizeof(from);
		n = (int)recvfrom(srv_fd, q, sizeof(q), 0,
		    (struct sockaddr *)&from, &fl);
		if (n < 12) continue;
		ql = dn_expand(q, q + n, q + 12, qn, sizeof(qn));
		if (ql < 0) continue;
		qt = ns_get16(q + 12 + ql);
		qc = ns_get16(q + 12 + ql + 2);
		tll = snprintf(tl, sizeof(tl), "%s/%d/%d\n",
		    qn[0] ? qn : ".", qt, qc);
		if (trace_wr >= 0) (void)!write(trace_wr, tl, (size_t)tll);
		if (mode == 8 && trace_wr >= 0) {
			uint16_t ln = htons((uint16_t)n);

			(void)!write(trace_wr, &ln, 2);
			(void)!write(trace_wr, q, (size_t)n);
		}
		if (mode == 4) continue;	/* silent */
		if (mode == 6 && !(qt == T_A &&
		    strcmp(qn, "www.test.org") == 0)) {
			unsigned char r[4096];
			HEADER *rh;
			int qend = 12 + ql + 4;

			memcpy(r, q, (size_t)qend);
			rh = (HEADER *)r;
			rh->qr = 1; rh->aa = 1; rh->ra = 1;
			rh->rcode = ns_r_nxdomain;
			rh->ancount = 0; rh->nscount = 0; rh->arcount = 0;
			(void)!sendto(srv_fd, r, (size_t)qend, 0,
			    (struct sockaddr *)&from, fl);
			continue;
		}
		if (mode == 5) {
			unsigned char r[4096];
			HEADER *rh;
			int qend = 12 + ql + 4;

			memcpy(r, q, (size_t)qend);
			rh = (HEADER *)r;
			rh->qr = 1; rh->tc = 1; rh->rcode = 0;
			rh->ancount = 0; rh->nscount = 0; rh->arcount = 0;
			(void)!sendto(srv_fd, r, (size_t)qend, 0,
			    (struct sockaddr *)&from, fl);
			continue;
		}
		if (mode == 7 || mode == 9) {
			unsigned char r[4096];
			HEADER *rh;
			int qend = 12 + ql + 4;

			memcpy(r, q, (size_t)qend);
			rh = (HEADER *)r;
			rh->qr = 1; rh->ra = 1;
			rh->rcode = (mode == 9) ? ns_r_servfail : 0;
			rh->ancount = 0; rh->nscount = 0; rh->arcount = 0;
			(void)!sendto(srv_fd, r, (size_t)qend, 0,
			    (struct sockaddr *)&from, fl);
			continue;
		}
		if (mode == 12 || mode == 13) {
			unsigned char r[4096];
			HEADER *rh;
			int qend = 12 + ql + 4;

			memcpy(r, q, (size_t)qend);
			rh = (HEADER *)r;
			rh->qr = 1; rh->ra = 1;
			rh->rcode = (mode == 12) ? ns_r_refused : ns_r_notimpl;
			rh->ancount = 0; rh->nscount = 0; rh->arcount = 0;
			(void)!sendto(srv_fd, r, (size_t)qend, 0,
			    (struct sockaddr *)&from, fl);
			continue;
		}
		if (mode == 10 || mode == 11) {
			qcount++;
			if (mode == 11) {
				unsigned char save[4096];

				memcpy(save, q, (size_t)n);
				save[0] ^= 0xff; save[1] ^= 0xff;
				srv_send_answer(srv_fd, save, n, &from, fl, 0);
				continue;
			}
			if (qcount <= srv_k) continue;
			{
				unsigned char r[4096];
				HEADER *rh;
				unsigned char *p;
				int qend = 12 + ql + 4;

				memcpy(r, q, (size_t)qend);
				rh = (HEADER *)r;
				rh->qr = 1; rh->aa = 1; rh->ra = 1;
				rh->rcode = 0; rh->ancount = htons(1);
				rh->nscount = 0; rh->arcount = 0;
				p = r + qend;
				*p++ = 0xc0; *p++ = 12;
				ns_put16(T_A, p); p += 2;
				ns_put16(qc, p); p += 2;
				ns_put32(300, p); p += 4;
				ns_put16(4, p); p += 2;
				p[0] = 192; p[1] = 0; p[2] = 2;
				p[3] = (unsigned char)qcount; p += 4;
				(void)!sendto(srv_fd, r, (size_t)(p - r), 0,
				    (struct sockaddr *)&from, fl);
			}
			continue;
		}
		if (mode >= 15 && mode <= 18) {
			unsigned char r[4096];
			HEADER *rh;
			int qend = 12 + ql + 4;

			memcpy(r, q, (size_t)qend);
			rh = (HEADER *)r;
			rh->qr = 1; rh->ra = 1; rh->ancount = 0;
			rh->nscount = 0; rh->arcount = 0;
			if (mode == 15) {
				rh->qdcount = 0;
				qend = 12;
			} else if (mode == 16) {
				qend = 5;
			} else if (mode == 17) {
				qend = 12 + ql;
			} else {
				rh->ancount = htons(5);
			}
			(void)!sendto(srv_fd, r, (size_t)qend, 0,
			    (struct sockaddr *)&from, fl);
			continue;
		}
		if (mode == 19) {
			unsigned char r[4096];
			HEADER *rh;
			unsigned char *p;
			int qend = 12 + ql + 4;

			memcpy(r, q, (size_t)qend);
			rh = (HEADER *)r;
			rh->qr = 1; rh->aa = 1; rh->ra = 1;
			rh->ancount = htons(1); rh->nscount = 0;
			rh->arcount = 0;
			p = r + qend;
			*p++ = 0xc0; *p++ = 12;
			ns_put16(T_AAAA, p); p += 2;
			ns_put16(qc, p); p += 2;
			ns_put32(300, p); p += 4;
			ns_put16(16, p); p += 2;
			memset(p, 0, 16); p[0] = 0x20; p[1] = 0x01;
			p[15] = 1; p += 16;
			(void)!sendto(srv_fd, r, (size_t)(p - r), 0,
			    (struct sockaddr *)&from, fl);
			continue;
		}
		if (mode == 21 || mode == 22) {
			unsigned char r[4096];
			HEADER *rh;
			int qend = 12 + ql + 4;

			memcpy(r, q, (size_t)qend);
			rh = (HEADER *)r;
			rh->qr = 1; rh->aa = 1; rh->ra = 1;
			rh->rcode = (mode == 22) ? ns_r_nxdomain : 0;
			rh->ancount = 0; rh->nscount = 0; rh->arcount = 0;
			(void)!sendto(srv_fd, r, (size_t)qend, 0,
			    (struct sockaddr *)&from, fl);
			continue;
		}
		if (mode >= 40 && mode <= 44) {
			unsigned char r[4096];
			HEADER *rh;
			int qend = 12 + ql + 4;
			int special;

			qcount++;
			special = (mode == 43) || (qcount == 1 &&
			    (mode == 40 || mode == 41 || mode == 42 ||
			    mode == 44));
			if (special) {
				memcpy(r, q, (size_t)qend);
				rh = (HEADER *)r;
				rh->qr = 1; rh->ra = 1;
				rh->rcode = (mode == 40 || mode == 43) ?
				    ns_r_nxdomain : (mode == 41) ?
				    ns_r_servfail : (mode == 44) ?
				    ns_r_refused : 0;
				rh->ancount = 0; rh->nscount = 0;
				rh->arcount = 0;
				(void)!sendto(srv_fd, r, (size_t)qend, 0,
				    (struct sockaddr *)&from, fl);
			} else {
				srv_send_answer(srv_fd, q, n, &from, fl, 0);
			}
			continue;
		}
		if (mode >= 45 && mode <= 47) {
			unsigned char r[4096];
			HEADER *rh;
			unsigned char *p;
			unsigned char *rdl;
			int qend = 12 + ql + 4;
			int total = (mode == 45) ? 606 :
			    (mode == 46 ? 466 : 467);
			int left = total;

			memcpy(r, q, (size_t)qend);
			rh = (HEADER *)r;
			rh->qr = 1; rh->aa = 1; rh->ra = 1;
			rh->rcode = 0; rh->ancount = htons(1);
			rh->nscount = 0; rh->arcount = 0;
			p = r + qend;
			*p++ = 0xc0; *p++ = 12;
			ns_put16(T_TXT, p); p += 2;
			ns_put16(qc, p); p += 2;
			ns_put32(300, p); p += 4;
			rdl = p; p += 2;
			while (left > 0) {
				int sl = left > 256 ? 255 : left - 1;

				*p++ = (unsigned char)sl;
				memset(p, 't', (size_t)sl);
				p += sl;
				left -= sl + 1;
			}
			ns_put16((uint16_t)(p - rdl - 2), rdl);
			(void)!sendto(srv_fd, r, (size_t)(p - r), 0,
			    (struct sockaddr *)&from, fl);
			continue;
		}
		if (first && mode == 1) {
			unsigned char save[4096];
			int sn = n;

			memcpy(save, q, (size_t)n);
			save[0] ^= 0xff; save[1] ^= 0xff;
			/* wrong-id copy: answer it via srv_send_answer
			 * on the mangled buffer would re-expand fine */
			srv_send_answer(srv_fd, save, sn, &from, fl, 0);
		} else if (first && mode == 2) {
			srv_send_answer(srv_fd, q, n, &from, fl, 1);
		} else if (first && (mode == 3 || mode == 14)) {
			srv_send_answer(srv_altfd, q, n, &from, fl, 0);
			if (mode == 14) {
				first = 0;
				continue;
			}
			{
				struct timespec ts = { 0, 100000000 };

				nanosleep(&ts, NULL);
			}
		}
		first = 0;
		srv_send_answer(srv_fd, q, n, &from, fl, 0);
	}
}

static int
start_server(int mode)
{
	int tp[2];
	struct sockaddr_in a;
	socklen_t al;

	srv_fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (srv_fd < 0) return -1;
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(0x7f000001);
	a.sin_port = 0;
	if (bind(srv_fd, (struct sockaddr *)&a, sizeof(a)) != 0) return -1;
	al = sizeof(a);
	getsockname(srv_fd, (struct sockaddr *)&a, &al);
	srv_port = ntohs(a.sin_port);
	if (mode == 3 || mode == 14) {
		srv_altfd = socket(AF_INET, SOCK_DGRAM, 0);
		if (srv_altfd < 0) return -1;
		memset(&a, 0, sizeof(a));
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(0x7f000001);
		if (bind(srv_altfd, (struct sockaddr *)&a, sizeof(a)) != 0)
			return -1;
	}
	if (pipe(tp) != 0) return -1;
	trace_rd = tp[0];
	trace_wr = tp[1];
	srv_pid = fork();
	if (srv_pid == 0) {
		close(tp[0]);
		serve_loop(mode);
		_exit(0);
	}
	close(tp[1]);
	trace_wr = -1;
	close(srv_fd);
	srv_fd = -1;
	if (srv_altfd >= 0) close(srv_altfd);
	return 0;
}

/* Kill the server, then drain the trace pipe to EOF. */
static void
stop_server(char *trace, size_t tracesz)
{
	size_t t = 0;
	ssize_t n;

	if (srv_pid > 0) {
		kill(srv_pid, SIGKILL);
		waitpid(srv_pid, NULL, 0);
		srv_pid = -1;
	}
	if (trace_rd >= 0) {
		while (t < tracesz - 1 &&
		    (n = read(trace_rd, trace + t, tracesz - 1 - t)) > 0)
			t += (size_t)n;
		close(trace_rd);
		trace_rd = -1;
	}
	trace[t] = '\0';
	sanitize(trace);
}

static int
ans_addr(const unsigned char *ans, int len, char *dst, size_t dstsz)
{
	/* locate the A record address via ns_initparse */
	ns_msg handle;
	int i;

	if (ns_initparse(ans, len, &handle) < 0) {
		snprintf(dst, dstsz, "parsefail");
		return -1;
	}
	for (i = 0; i < ns_msg_count(handle, ns_s_an); i++) {
		ns_rr rr;

		if (ns_parserr(&handle, ns_s_an, i, &rr) < 0) continue;
		if (rr.type == T_A && rr.rdlength == 4) {
			struct in_addr ia;

			memcpy(&ia, rr.rdata, 4);
			snprintf(dst, dstsz, "%s", inet_ntoa(ia));
			return 0;
		}
	}
	snprintf(dst, dstsz, "-");
	return -1;
}

static void
setup_state(struct __res_state *st)
{
	union res_sockaddr_union u;

	memset(&u, 0, sizeof(u));
	u.sin.sin_family = AF_INET;
	u.sin.sin_addr.s_addr = htonl(0x7f000001);
	u.sin.sin_port = htons((uint16_t)srv_port);
	res_setservers(st, &u, 1);
	st->retry = 1;
	st->retrans = 1;
	st->options &= ~(unsigned long)RES_DEBUG;
	st->pfcode = 0;
}

/* ------------------------------------------------------------------ */
/* W: res_mkquery (global) framing.                                    */

static void
case_mkq(void)
{
	unsigned char buf[1024];
	int r, r2, need, initbit, vc;

	switch (cur_id) {
	case 1:
		res_init();
		errno = 0;
		r = res_mkquery(ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, buf, sizeof(buf));
		print_wire("W01", buf, r);
		break;
	case 2:
		res_init();
		errno = 0;
		r = res_mkquery(ns_o_query, ".", ns_c_chaos,
		    ns_t_txt, NULL, 0, NULL, buf, sizeof(buf));
		print_wire("W02", buf, r);
		printf("W02 errno=%d\n", errno);
		break;
	case 3:
		res_init();
		errno = 0;
		r = res_mkquery(ns_o_update, "example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, buf, sizeof(buf));
		print_wire("W03", buf, r);
		break;
	case 4:
		res_init();
		errno = 0;
		need = res_mkquery(ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, buf, sizeof(buf));
		r = res_mkquery(ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, buf, need - 1);
		{
			int e1 = errno;

			errno = 0;
			r2 = res_mkquery(ns_o_query, "www.example.test",
			    ns_c_in, ns_t_a, NULL, 0, NULL, buf, need);
			printf("W04 need=%d minus1=%d errno=%d exact=%d "
			    "errno2=%d\n", need, r, e1, r2, errno);
		}
		break;
	case 5:
		res_init();
		errno = 0;
		r = res_mkquery(ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, buf, 0);
		printf("W05 len0 r=%d errno=%d\n", r, errno);
		break;
	case 6:
		res_init();
		errno = 0;
		r = res_mkquery(ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, NULL, 512);
		printf("W06 nullbuf r=%d errno=%d\n", r, errno);
		break;
	case 7:
		res_init();
		errno = 0;
		r = res_mkquery(ns_o_query, NULL,
		    ns_c_in, ns_t_a, NULL, 0, NULL, buf, sizeof(buf));
		printf("W07 nullname r=%d errno=%d\n", r, errno);
		break;
	case 8:
		res_init();
		{
			struct __res_state *g = __res_state();

			initbit = (g->options & RES_INIT) != 0;
			vc = g->_vcsock;
			res_close();
			printf("W08 initbit=%d vcbefore=%d vcafter=%d "
			    "initafter=%d\n", initbit, vc, g->_vcsock,
			    (g->options & RES_INIT) != 0);
		}
		errno = 0;
		r = res_mkquery(ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, buf, sizeof(buf));
		print_wire("W08b", buf, r);
		break;
	case 9:
		res_init();
		__res_state()->options &= ~(unsigned long)RES_RECURSE;
		errno = 0;
		r = res_mkquery(ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, buf, sizeof(buf));
		print_wire("W09 nord", buf, r);
		break;
	case 10:
		res_init();
		{
			unsigned char rd[4] = { 1, 2, 3, 4 };

			errno = 0;
			r = res_mkquery(ns_o_query, "www.example.test",
			    ns_c_in, ns_t_a, rd, 4, NULL, buf, sizeof(buf));
			print_wire("W10 data", buf, r);
		}
		break;
	default:
		break;
	}
}

static void
probe_mkq(void)
{
	int i;

	for (i = 1; i <= 10; i++) {
		cur_id = i;
		fork_label = "W";
		forked(case_mkq);
	}
}

/* ------------------------------------------------------------------ */
/* S: res_send/res_nsend/res_query against the scripted server.        */

static void
case_send(void)
{
	struct __res_state st;
	unsigned char qbuf[1024], ans[2048];
	char trace[4096], addr[64] = "-";
	int qlen, r, e;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:		/* res_nsend normal (mkquery-built packet) */
		if (start_server(0) != 0) { printf("S01 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		h_errno = 77; st.res_h_errno = 88;
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("S01 r=%d errno=%d h=%d rhe=%d addr=%s "
		    "trace=[%s]\n", r, e, h_errno, st.res_h_errno, addr,
		    trace);
		res_ndestroy(&st);
		break;
	case 2:		/* res_send global, res_mkquery packet */
		if (start_server(0) != 0) { printf("S02 setup-fail\n"); return; }
		res_init();
		{
			struct __res_state *g = __res_state();

			setup_state(g);
		}
		qlen = res_mkquery(ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		h_errno = 77;
		errno = 0;
		r = res_send(qbuf, qlen, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("S02 r=%d errno=%d h=%d addr=%s trace=[%s]\n",
		    r, e, h_errno, addr, trace);
		break;
	case 3:		/* wrong-id reply first */
		if (start_server(1) != 0) { printf("S03 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("S03 r=%d errno=%d addr=%s trace=[%s]\n",
		    r, e, addr, trace);
		res_ndestroy(&st);
		break;
	case 4:		/* wrong-question reply first */
		if (start_server(2) != 0) { printf("S04 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("S04 r=%d errno=%d addr=%s trace=[%s]\n",
		    r, e, addr, trace);
		res_ndestroy(&st);
		break;
	case 5:		/* wrong-source-port reply first */
		if (start_server(3) != 0) { printf("S05 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("S05 r=%d errno=%d addr=%s trace=[%s]\n",
		    r, e, addr, trace);
		res_ndestroy(&st);
		break;
	case 6:		/* silent server, retry=1 retrans=1 */
		if (start_server(4) != 0) { printf("S06 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		h_errno = 77; st.res_h_errno = 88;
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("S06 r=%d errno=%d h=%d rhe=%d trace=[%s]\n",
		    r, e, h_errno, st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	case 7:		/* answer buffer too small */
		if (start_server(0) != 0) { printf("S07 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, 10);
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("S07 r=%d errno=%d trace=[%s]\n", r, e, trace);
		res_ndestroy(&st);
		break;
	case 8:		/* zero-length query */
		if (start_server(0) != 0) { printf("S08 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		errno = 0;
		r = res_nsend(&st, qbuf, 0, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("S08 r=%d errno=%d trace=[%s]\n", r, e, trace);
		res_ndestroy(&st);
		break;
	case 9:		/* negative query length */
		if (start_server(0) != 0) { printf("S09 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		errno = 0;
		r = res_nsend(&st, qbuf, -5, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("S09 r=%d errno=%d trace=[%s]\n", r, e, trace);
		res_ndestroy(&st);
		break;
	case 11:	/* res_query global */
		if (start_server(0) != 0) { printf("S11 setup-fail\n"); return; }
		res_init();
		setup_state(__res_state());
		h_errno = 77;
		errno = 0;
		r = res_query("www.example.test", ns_c_in, ns_t_a,
		    ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("S11 r=%d errno=%d h=%d addr=%s trace=[%s]\n",
		    r, e, h_errno, addr, trace);
		break;
	case 12:	/* TC=1 reply to raw res_nsend */
		if (start_server(5) != 0) { printf("S12 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("S12 r=%d errno=%d tc=%d trace=[%s]\n", r, e,
		    r >= 2 ? ((ans[2] >> 1) & 1) : -1, trace);
		res_ndestroy(&st);
		break;
	default:
		break;
	}
}

static void
probe_send(void)
{
	int i;

	for (i = 1; i <= 12; i++) {
		cur_id = i;
		fork_label = "S";
		forked(case_send);
	}
}

/* ------------------------------------------------------------------ */
/* Y: dns_open(file) + dns_query/search/lookup.                        */

static int
write_conf(char *path, size_t pathsz)
{
	char tmpl[] = "/tmp/c227resolvXXXXXX";
	int fd;
	char line[512];

	snprintf(path, pathsz, "%s", tmpl);
	fd = mkstemp(path);
	if (fd < 0) return -1;
	/* `port` must precede `nameserver` (dns.c:209/273). */
	snprintf(line, sizeof(line),
	    "port %d\nnameserver 127.0.0.1\ntimeout 1\n"
	    "search example.test\nsearch test.org\n", srv_port);
	(void)!write(fd, line, strlen(line));
	close(fd);
	return 0;
}

typedef uint32_t (*server_list_count_fn)(dns_handle_t);
typedef struct sockaddr *(*server_list_address_fn)(dns_handle_t, uint32_t);
typedef void (*all_server_addrs_fn)(dns_handle_t, struct sockaddr ***,
    uint32_t *);
typedef int32_t (*async_start_fn)(unsigned int *, const char *,
    uint16_t, uint16_t, uint32_t, void *, void *);
typedef int32_t (*async_send_fn)(unsigned int *, const char *,
    uint16_t, uint16_t, uint32_t);

static void
case_dnsfile(void)
{
	char path[64];
	char trace[4096];
	char buf[2048];
	struct sockaddr from;
	uint32_t fromlen;
	int32_t r;
	int e;
	dns_handle_t h;

	switch (cur_id) {
	case 1:		/* open + search list from file */
		srv_port = 5301;
		if (write_conf(path, sizeof(path)) != 0) {
			printf("Y01 conf-fail\n");
			return;
		}
		h = dns_open(path);
		printf("Y01 null=%d count=%u d0=[%s] d1=[%s] d2=[%s]\n",
		    h == NULL, dns_search_list_count(h),
		    dns_search_list_domain(h, 0) ? dns_search_list_domain(h, 0) : "null",
		    dns_search_list_domain(h, 1) ? dns_search_list_domain(h, 1) : "null",
		    dns_search_list_domain(h, 2) ? dns_search_list_domain(h, 2) : "null");
		dns_free(h);
		unlink(path);
		break;
	case 2:		/* dns_query success */
		if (start_server(0) != 0 || write_conf(path, sizeof(path)) != 0) {
			printf("Y02 setup-fail\n"); return;
		}
		h = dns_open(path);
		fromlen = sizeof(from);
		errno = 0;
		r = dns_query(h, "www.example.test", ns_c_in, T_A,
		    buf, sizeof(buf), &from, &fromlen);
		e = errno;
		{
			struct sockaddr_in *sin =
			    (struct sockaddr_in *)&from;

			print_wire("Y02wire", (unsigned char *)buf,
			    r > 0 ? r : r);
			printf("Y02 r=%d errno=%d fromfam=%d portmatch=%d "
			    "fromlen=%u\n", r, e, from.sa_family,
			    sin->sin_port == htons((uint16_t)srv_port),
			    fromlen);
		}
		stop_server(trace, sizeof(trace));
		printf("Y02 trace=[%s]\n", trace);
		dns_free(h);
		unlink(path);
		break;
	case 3:		/* dns_lookup success (parsed) */
		if (start_server(0) != 0 || write_conf(path, sizeof(path)) != 0) {
			printf("Y03 setup-fail\n"); return;
		}
		h = dns_open(path);
		{
			dns_reply_t *rep = dns_lookup(h, "www.example.test",
			    ns_c_in, T_A);

			printf("Y03 null=%d status=%u qn=[%s] qt=%u "
			    "a0=%s an=%s\n", rep == NULL,
			    rep ? rep->status : 999,
			    rep && rep->question && rep->question[0] ?
				rep->question[0]->name : "-",
			    rep && rep->question && rep->question[0] ?
				rep->question[0]->dnstype : 0,
			    rep && rep->answer && rep->answer[0] &&
			    rep->answer[0]->data.A ?
				inet_ntoa(rep->answer[0]->data.A->addr) : "-",
			    rep && rep->answer && rep->answer[0] ? "1" : "0");
			dns_free_reply(rep);
		}
		stop_server(trace, sizeof(trace));
		printf("Y03 trace=[%s]\n", trace);
		dns_free(h);
		unlink(path);
		break;
	case 4:		/* dns_search unqualified, hits 2nd suffix */
		if (start_server(6) != 0 || write_conf(path, sizeof(path)) != 0) {
			printf("Y04 setup-fail\n"); return;
		}
		h = dns_open(path);
		fromlen = sizeof(from);
		errno = 0;
		r = dns_search(h, "www", ns_c_in, T_A,
		    buf, sizeof(buf), &from, &fromlen);
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Y04 r=%d errno=%d trace=[%s]\n", r, e, trace);
		dns_free(h);
		unlink(path);
		break;
	case 5:		/* dns_search qualified name, server NXDOMAINs it */
		if (start_server(6) != 0 || write_conf(path, sizeof(path)) != 0) {
			printf("Y05 setup-fail\n"); return;
		}
		h = dns_open(path);
		fromlen = sizeof(from);
		errno = 0;
		r = dns_search(h, "www.example.test", ns_c_in, T_A,
		    buf, sizeof(buf), &from, &fromlen);
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Y05 r=%d errno=%d trace=[%s]\n", r, e, trace);
		dns_free(h);
		unlink(path);
		break;
	case 6:		/* dns_lookup NXDOMAIN */
		if (start_server(6) != 0 || write_conf(path, sizeof(path)) != 0) {
			printf("Y06 setup-fail\n"); return;
		}
		h = dns_open(path);
		{
			dns_reply_t *rep = dns_lookup(h,
			    "nosuch.example.test", ns_c_in, T_A);

			printf("Y06 null=%d status=%u hdr=%d rcode=%u\n",
			    rep == NULL, rep ? rep->status : 999,
			    rep && rep->header ? 1 : 0,
			    rep && rep->header ?
				(rep->header->flags & 0xf) : 999);
			dns_free_reply(rep);
		}
		stop_server(trace, sizeof(trace));
		printf("Y06 trace=[%s]\n", trace);
		dns_free(h);
		unlink(path);
		break;
	case 7:		/* dns_query NULL name */
		srv_port = 5302;
		if (write_conf(path, sizeof(path)) != 0) {
			printf("Y07 conf-fail\n"); return;
		}
		h = dns_open(path);
		fromlen = sizeof(from);
		errno = 0;
		r = dns_query(h, NULL, ns_c_in, T_A,
		    buf, sizeof(buf), &from, &fromlen);
		printf("Y07 r=%d errno=%d\n", r, errno);
		dns_free(h);
		unlink(path);
		break;
	case 8:		/* dns_query tiny buffer */
		if (start_server(0) != 0 || write_conf(path, sizeof(path)) != 0) {
			printf("Y08 setup-fail\n"); return;
		}
		h = dns_open(path);
		fromlen = sizeof(from);
		errno = 0;
		r = dns_query(h, "www.example.test", ns_c_in, T_A,
		    buf, 4, &from, &fromlen);
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Y08 r=%d errno=%d trace=[%s]\n", r, e, trace);
		dns_free(h);
		unlink(path);
		break;
	case 9:		/* dns_query / dns_search NULL handle */
		fromlen = sizeof(from);
		errno = 0;
		r = dns_query(NULL, "www.example.test", ns_c_in, T_A,
		    buf, sizeof(buf), &from, &fromlen);
		e = errno;
		errno = 0;
		{
			int32_t r2 = dns_search(NULL, "www.example.test",
			    ns_c_in, T_A, buf, sizeof(buf), &from,
			    &fromlen);

			printf("Y09 q=%d errno=%d s=%d errno2=%d\n",
			    r, e, r2, errno);
		}
		break;
	case 10:	/* dns_server_list_count/address (dlsym) */
	{
		server_list_count_fn cf;
		server_list_address_fn af;
		struct sockaddr *sa;
		struct sockaddr_in *sin;
		uint32_t cnt;
		int ipok;

		srv_port = 5303;
		cf = (server_list_count_fn)dlsym(RTLD_DEFAULT,
		    "dns_server_list_count");
		af = (server_list_address_fn)dlsym(RTLD_DEFAULT,
		    "dns_server_list_address");
		if (cf == NULL || af == NULL || write_conf(path, sizeof(path)) != 0) {
			printf("Y10 setup-fail\n");
			return;
		}
		h = dns_open(path);
		cnt = cf(h);
		sa = af(h, 0);
		sin = (struct sockaddr_in *)sa;
		ipok = sa != NULL && sin->sin_family == AF_INET &&
		    sin->sin_addr.s_addr == htonl(0x7f000001);
		printf("Y10 count=%u addr0=%d ipok=%d portmatch=%d "
		    "addr1null=%d nullcnt=%u nulladdr=%d\n", cnt,
		    sa != NULL, ipok,
		    sa != NULL && sin->sin_port ==
			htons((uint16_t)srv_port),
		    af(h, 1) == NULL, cf(NULL), af(NULL, 0) == NULL);
		free(sa);
		dns_free(h);
		unlink(path);
		break;
	}
	case 11:	/* dns_all_server_addrs on plain + NULL handles */
	{
		all_server_addrs_fn fn = (all_server_addrs_fn)dlsym(
		    RTLD_DEFAULT, "dns_all_server_addrs");
		struct sockaddr **addrs = (struct sockaddr **)0x1;
		uint32_t cnt = 77;

		if (fn == NULL) {
			printf("Y11 nosym\n");
			return;
		}
		srv_port = 5304;
		fn(NULL, &addrs, &cnt);
		printf("Y11 nullhandle addrsnull=%d cnt=%u ", addrs == NULL,
		    cnt);
		if (write_conf(path, sizeof(path)) != 0) {
			printf("conf-fail\n");
			return;
		}
		h = dns_open(path);
		addrs = (struct sockaddr **)0x1;
		cnt = 77;
		fn(h, &addrs, &cnt);
		printf("plain addrsnull=%d cnt=%u\n", addrs == NULL, cnt);
		dns_free(h);
		unlink(path);
		break;
	}
	case 12:	/* dns_async_start/send NULL name (dlsym) */
	{
		async_start_fn fn = (async_start_fn)dlsym(RTLD_DEFAULT,
		    "dns_async_start");
		async_send_fn fn2 = (async_send_fn)dlsym(RTLD_DEFAULT,
		    "dns_async_send");
		unsigned int port = 0xdeadbeefU, port2 = 0xdeadbeefU;
		int32_t r1, r2;

		if (fn == NULL || fn2 == NULL) {
			printf("Y12 nosym\n");
			return;
		}
		r1 = fn(&port, NULL, ns_c_in, ns_t_a, 0, NULL, NULL);
		r2 = fn2(&port2, NULL, ns_c_in, ns_t_a, 0);
		printf("Y12 start r=%d port0=%d send r=%d port0=%d\n",
		    r1, port == 0, r2, port2 == 0);
		break;
	}
	default:
		break;
	}
}

static void
probe_dnsfile(void)
{
	int i;

	for (i = 1; i <= 12; i++) {
		cur_id = i;
		fork_label = "Y";
		forked(case_dnsfile);
	}
}

/* ------------------------------------------------------------------ */
/* T: TSIG signing (NULL-key ns_sign forms + res_nsendsigned).         */

static int
build_plainq(unsigned char *msg)
{
	HEADER *h = (HEADER *)msg;
	unsigned char *p;

	memset(msg, 0, 512);
	h->id = htons(0x1234);
	h->rd = 1;
	h->qdcount = htons(1);
	p = msg + 12;
	*p++ = 3; memcpy(p, "www", 3); p += 3;
	*p++ = 7; memcpy(p, "example", 7); p += 7;
	*p++ = 3; memcpy(p, "com", 3); p += 3; *p++ = 0;
	ns_put16(T_A, p); p += 2;
	ns_put16(C_IN, p); p += 2;
	return (int)(p - msg);
}

/* Mask time(NULL)-derived bytes in a NULL-key signed packet copy. */
static void
print_signed(const char *tag, const unsigned char *out, int ml, int len0,
    int badtime)
{
	unsigned char tmp[1024];
	int toff, tok = 0;
	uint32_t tv;
	time_t now = time(NULL);

	memcpy(tmp, out, (size_t)ml);
	/* TSIG RR at len0: root name(1) type/class/ttl/rdlen(10)
	 * empty alg(1) timehi(2) time32 */
	toff = len0 + 1 + 10 + 1 + 2;
	if (toff + 4 <= ml) {
		tv = (uint32_t)(tmp[toff] << 24 | tmp[toff + 1] << 16 |
		    tmp[toff + 2] << 8 | tmp[toff + 3]);
		tok = llabs((int64_t)tv - (int64_t)now) <= 2;
		memset(tmp + toff, 0, 4);
	}
	if (badtime && ml >= 4)
		memset(tmp + ml - 4, 0, 4);	/* other-data current time */
	tmp[0] = tmp[1] = 0;
	printf("%s ml=%d tok=%d hexmasked=%s\n", tag, ml, tok,
	    hexstr(tmp, (size_t)ml));
}

static void
case_tsig2(void)
{
	unsigned char msg[512], out[1024], sigb[64];
	unsigned char ans[512];
	int len, ml, sl, r, e;

	len = build_plainq(msg);
	switch (cur_id) {
	case 1:		/* ns_sign NULL key, error 0 */
		memcpy(out, msg, len);
		memset(out + len, 0xaa, 64);
		ml = len; sl = sizeof(sigb);
		errno = 0;
		r = ns_sign(out, &ml, (int)sizeof(out), 0, NULL,
		    NULL, 0, sigb, &sl, 1700000000);
		printf("T01 r=%d sl=%d errno=%d ar=%d tail=%02x\n",
		    r, sl, errno, ntohs(((HEADER *)out)->arcount),
		    ml < (int)sizeof(out) ? out[ml] : 0);
		print_signed("T01w", out, ml, len, 0);
		break;
	case 2:		/* ns_sign NULL key, error BADSIG(16) */
		memcpy(out, msg, len);
		ml = len; sl = sizeof(sigb);
		errno = 0;
		r = ns_sign(out, &ml, (int)sizeof(out), ns_r_badsig, NULL,
		    NULL, 0, sigb, &sl, 0);
		printf("T02 r=%d sl=%d ar=%d\n", r, sl,
		    ntohs(((HEADER *)out)->arcount));
		print_signed("T02w", out, ml, len, 0);
		break;
	case 3:		/* ns_sign NULL key, error BADTIME(18) */
		memcpy(out, msg, len);
		ml = len; sl = sizeof(sigb);
		errno = 0;
		r = ns_sign(out, &ml, (int)sizeof(out), ns_r_badtime, NULL,
		    NULL, 0, sigb, &sl, 1700000000);
		printf("T03 r=%d sl=%d ar=%d\n", r, sl,
		    ntohs(((HEADER *)out)->arcount));
		print_signed("T03w", out, ml, len, 1);
		break;
	case 4:		/* ns_sign msgsize = needed-1 */
		memcpy(out, msg, len);
		ml = len; sl = sizeof(sigb);
		r = ns_sign(out, &ml, (int)sizeof(out), 0, NULL,
		    NULL, 0, sigb, &sl, 0);
		{
			int need = ml;

			memcpy(out, msg, len);
			ml = len; sl = sizeof(sigb);
			errno = 0;
			r = ns_sign(out, &ml, need - 1, 0, NULL,
			    NULL, 0, sigb, &sl, 0);
			e = errno;
			printf("T04 need=%d r=%d errno=%d ml=%d\n",
			    need, r, e, ml);
		}
		break;
	case 5:		/* ns_sign msgsize = needed exactly */
		memcpy(out, msg, len);
		ml = len; sl = sizeof(sigb);
		r = ns_sign(out, &ml, (int)sizeof(out), 0, NULL,
		    NULL, 0, sigb, &sl, 0);
		{
			int need = ml;

			memcpy(out, msg, len);
			ml = len; sl = sizeof(sigb);
			errno = 0;
			r = ns_sign(out, &ml, need, 0, NULL,
			    NULL, 0, sigb, &sl, 0);
			printf("T05 need=%d r=%d errno=%d ml=%d\n",
			    need, r, errno, ml);
		}
		break;
	case 6:		/* ns_sign NULL argument matrix */
		ml = len; sl = sizeof(sigb);
		{
			int a = ns_sign(NULL, &ml, (int)sizeof(out), 0,
			    NULL, NULL, 0, sigb, &sl, 0);
			int b = ns_sign(out, NULL, (int)sizeof(out), 0,
			    NULL, NULL, 0, sigb, &sl, 0);
			int c = ns_sign(out, &ml, (int)sizeof(out), 0,
			    NULL, NULL, 0, NULL, &sl, 0);
			int d = ns_sign(out, &ml, (int)sizeof(out), 0,
			    NULL, NULL, 0, sigb, NULL, 0);

			printf("T06 nullmsg=%d nullmsglen=%d nullsig=%d "
			    "nullsiglen=%d\n", a, b, c, d);
		}
		break;
	case 7:		/* res_nsendsigned md5, unsigned reply; capture */
	case 8:
	case 9:
	case 10:
	{
		/* Cases 7..10 share setup per forked child; each
		 * redoes the send and verifies its own capture. */
		struct __res_state st;
		ns_tsig_key key;
		char trace[8192];
		unsigned char *pay;
		const unsigned char *cap;
		int caplen, arcap;

		if (start_server(8) != 0) {
			printf("T%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		memset(&key, 0, sizeof(key));
		strcpy(key.name, "key1");
		strcpy(key.alg, "hmac-md5.sig-alg.reg.int");
		key.data = (unsigned char *)"secretsecretsecret";
		key.len = 18;
		errno = 0;
		r = res_nsendsigned(&st, msg, len, &key, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		{
			/* trace: text line, then [be16 len][raw] */
			char *nl = strchr(trace, '\n');
			int off = nl ? (int)(nl - trace) + 1 : -1;

			pay = (unsigned char *)trace +
			    (off >= 0 ? off : 0);
			caplen = -1;
			cap = NULL;
			arcap = -1;
			if (off >= 0 && (int)strlen(trace) >= off + 2) {
				caplen = (pay[0] << 8) | pay[1];
				cap = pay + 2;
				/* raw bytes were sanitized in place:
				 * newlines inside the packet became
				 * backslash-n pairs -- only the fixed
				 * header/TSIG prefix is usable; see
				 * probe notes. Length check first. */
				if (caplen > 0 &&
				    (int)strlen((const char *)cap) >=
				    caplen)
					arcap = ntohs(
					    ((const HEADER *)cap)->arcount);
			}
			printf("T07 r=%d errno=%d caplen=%d arcap=%d "
			    "trace0=[%.*s]\n", r, e, caplen, arcap,
			    nl ? (int)(nl - trace) : 0, trace);
		}
		if (cur_id == 7) break;
		/* NOTE: packet bytes with 0x0a would be mangled by
		 * the text trace; fall through cases 8-10 print the
		 * verify outcomes on the captured prefix only when
		 * a full clean capture is available. */
		printf("T%02d noclean\n", cur_id);
		res_ndestroy(&st);
		break;
	}
	case 11:	/* res_nsendsigned key.len=0 */
	{
		struct __res_state st;
		ns_tsig_key key;
		char trace[1024];

		if (start_server(0) != 0) {
			printf("T11 setup-fail\n");
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		memset(&key, 0, sizeof(key));
		strcpy(key.name, "key1");
		strcpy(key.alg, "hmac-md5.sig-alg.reg.int");
		key.data = (unsigned char *)"";
		key.len = 0;
		errno = 0;
		r = res_nsendsigned(&st, msg, len, &key, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("T11 r=%d errno=%d trace=[%s]\n", r, e, trace);
		res_ndestroy(&st);
		break;
	}
	case 12:	/* res_nsendsigned uppercase alg name */
	{
		struct __res_state st;
		ns_tsig_key key;
		char trace[1024];

		if (start_server(0) != 0) {
			printf("T12 setup-fail\n");
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		memset(&key, 0, sizeof(key));
		strcpy(key.name, "key1");
		strcpy(key.alg, "HMAC-MD5.SIG-ALG.REG.INT");
		key.data = (unsigned char *)"secretsecretsecret";
		key.len = 18;
		errno = 0;
		r = res_nsendsigned(&st, msg, len, &key, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("T12 r=%d errno=%d trace=[%s]\n", r, e, trace);
		res_ndestroy(&st);
		break;
	}
	case 13:	/* tcp init NULL matrices */
	{
		ns_tcp_tsig_state tst;
		unsigned char sigd[4] = { 1, 2, 3, 4 };
		int a, b, c, d, e2, f;

		memset(&tst, 0, sizeof(tst));
		a = ns_sign_tcp_init(NULL, sigd, 0, &tst);
		b = ns_sign_tcp_init((void *)sigd, NULL, 0, &tst);
		c = ns_sign_tcp_init((void *)sigd, sigd, 0, NULL);
		d = ns_verify_tcp_init(NULL, sigd, 0, &tst);
		e2 = ns_verify_tcp_init((void *)sigd, NULL, 0, &tst);
		f = ns_verify_tcp_init((void *)sigd, sigd, 0, NULL);
		printf("T13 signtcp %d %d %d vtcp %d %d %d\n",
		    a, b, c, d, e2, f);
		break;
	}
	case 14:	/* ns_verify_tcp NULL state / zeroed state */
	{
		ns_tcp_tsig_state *tst = calloc(1, sizeof(*tst));
		int vl = len;
		int a, b;

		a = ns_verify_tcp(msg, &vl, NULL, 1);
		tst->counter = -1;
		vl = len;
		b = ns_verify_tcp(msg, &vl, tst, 1);
		printf("T14 nullstate=%d zerostate=%d vl=%d ctr=%d\n",
		    a, b, vl, tst->counter);
		free(tst);
		break;
	}
	case 15:	/* hmac-sha1 alg rejected */
	case 16:	/* hmac-sha256 alg rejected */
	case 17:	/* hmac-md5 with trailing dot accepted */
	{
		struct __res_state st;
		ns_tsig_key key;
		char trace[1024];
		const char *alg;

		alg = cur_id == 15 ? "hmac-sha1" :
		    cur_id == 16 ? "hmac-sha256" :
		    "hmac-md5.sig-alg.reg.int.";
		if (start_server(cur_id == 17 ? 8 : 0) != 0) {
			printf("T%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		memset(&key, 0, sizeof(key));
		strcpy(key.name, "key1");
		strcpy(key.alg, alg);
		key.data = (unsigned char *)"secretsecretsecret";
		key.len = 18;
		errno = 0;
		r = res_nsendsigned(&st, msg, len, &key, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("T%02d r=%d errno=%d trace=[%s]\n", cur_id, r, e,
		    trace);
		res_ndestroy(&st);
		break;
	}
	default:
		break;
	}
}

static void
probe_tsig2(void)
{
	int i;

	for (i = 1; i <= 17; i++) {
		cur_id = i;
		fork_label = "T";
		forked(case_tsig2);
	}
}

/* ------------------------------------------------------------------ */
/* K: p_class/p_type sweeps and p_cdname family.                       */

static void
case_phelp(void)
{
	unsigned char msg[512];
	unsigned char *p;
	int len;
	char buf[256];
	const u_char *r;
	FILE *ms;

	memset(msg, 0, sizeof(msg));
	((HEADER *)msg)->qdcount = htons(1);
	p = msg + 12;
	*p++ = 3; memcpy(p, "www", 3); p += 3;
	*p++ = 7; memcpy(p, "example", 7); p += 7;
	*p++ = 0;
	ns_put16(T_A, p); p += 2;
	ns_put16(C_IN, p); p += 2;
	len = (int)(p - msg);
	msg[len] = 0xc0; msg[len + 1] = 12;

	switch (cur_id) {
	case 1:
	{
		static const int vals[] = {
			0, 1, 2, 3, 4, 254, 255, 256, -1
		};
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			char *cp = strdup(p_class(vals[i]));

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%d=[%s] ", vals[i], cp);
			free(cp);
		}
		printf("K01 p_class %s\n", acc);
		break;
	}
	case 2:
	{
		static const int vals[] = {
			0, 1, 2, 5, 28, 41, 99, 255, 256, 65280, -1
		};
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			char *cp = strdup(p_type(vals[i]));

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%d=[%s] ", vals[i], cp);
			free(cp);
		}
		printf("K02 p_type %s\n", acc);
		break;
	}
	case 3:		/* p_cdname plain + compression pointer */
		memset(buf, 0, sizeof(buf));
		ms = fmemopen(buf, sizeof(buf), "w");
		r = p_cdname(msg + 12, msg, ms);
		fclose(ms);
		printf("K03 cdname r=%ld buf=[%s]\n",
		    r ? (long)(r - msg) : -1L, buf);
		memset(buf, 0, sizeof(buf));
		ms = fmemopen(buf, sizeof(buf), "w");
		r = p_cdname(msg + len, msg, ms);
		fclose(ms);
		printf("K03b cdname-ptr r=%ld buf=[%s]\n",
		    r ? (long)(r - msg) : -1L, buf);
		break;
	case 4:		/* p_cdname root + bad label */
	{
		unsigned char m2[64];

		memset(m2, 0, sizeof(m2));
		m2[12] = 0;
		memset(buf, 0, sizeof(buf));
		ms = fmemopen(buf, sizeof(buf), "w");
		r = p_cdname(m2 + 12, m2, ms);
		fclose(ms);
		printf("K04 root r=%ld buf=[%s]\n",
		    r ? (long)(r - m2) : -1L, buf);
		m2[12] = 64;
		memset(m2 + 13, 'a', 20);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		ms = fmemopen(buf, sizeof(buf), "w");
		r = p_cdname(m2 + 12, m2, ms);
		fclose(ms);
		printf("K04b bad r=%ld buf=[%s] errno=%d\n",
		    r ? (long)(r - m2) : -1L, buf, errno);
		break;
	}
	case 5:		/* p_cdnname exact len + short len */
		memset(buf, 0, sizeof(buf));
		ms = fmemopen(buf, sizeof(buf), "w");
		r = p_cdnname(msg + 12, msg, len, ms);
		fclose(ms);
		printf("K05 exact r=%ld buf=[%s]\n",
		    r ? (long)(r - msg) : -1L, buf);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		ms = fmemopen(buf, sizeof(buf), "w");
		r = p_cdnname(msg + 12, msg, 14, ms);
		fclose(ms);
		printf("K05b short r=%ld buf=[%s] errno=%d\n",
		    r ? (long)(r - msg) : -1L, buf, errno);
		break;
	case 6:		/* p_fqname plain + pointer */
		memset(buf, 0, sizeof(buf));
		ms = fmemopen(buf, sizeof(buf), "w");
		r = p_fqname(msg + 12, msg, ms);
		fclose(ms);
		printf("K06 fqname r=%ld buf=[%s]\n",
		    r ? (long)(r - msg) : -1L, buf);
		memset(buf, 0, sizeof(buf));
		ms = fmemopen(buf, sizeof(buf), "w");
		r = p_fqname(msg + len, msg, ms);
		fclose(ms);
		printf("K06b fqname-ptr r=%ld buf=[%s]\n",
		    r ? (long)(r - msg) : -1L, buf);
		break;
	case 7:		/* p_fqnname fits + small buffer */
		memset(buf, 0, sizeof(buf));
		errno = 0;
		r = p_fqnname(msg + 12, msg, len - 12, buf, sizeof(buf));
		printf("K07 fq r=%ld buf=[%s] errno=%d\n",
		    r ? (long)(r - msg) : -1L, buf, errno);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		r = p_fqnname(msg + 12, msg, len - 12, buf, 10);
		printf("K07b small r=%ld buf=[%s] errno=%d\n",
		    r ? (long)(r - msg) : -1L, buf, errno);
		break;
	case 8:		/* p_fqnname on a compression pointer */
		memset(buf, 0, sizeof(buf));
		errno = 0;
		r = p_fqnname(msg + len, msg, 2, buf, sizeof(buf));
		printf("K08 fqptr r=%ld buf=[%s] errno=%d\n",
		    r ? (long)(r - msg) : -1L, buf, errno);
		break;
	default:
		break;
	}
}

static void
probe_phelp(void)
{
	int i;

	for (i = 1; i <= 8; i++) {
		cur_id = i;
		fork_label = "K";
		forked(case_phelp);
	}
}

/* ------------------------------------------------------------------ */
/* H: gethostbyaddr/gethostbyname2 fresh corners.                      */

static void
show_hostent(const char *tag, struct hostent *h, int he)
{
	char ab[64] = "-";

	if (h != NULL && h->h_addr_list != NULL &&
	    h->h_addr_list[0] != NULL) {
		if (h->h_addrtype == AF_INET)
			inet_ntop(AF_INET, h->h_addr_list[0], ab, sizeof(ab));
		else if (h->h_addrtype == AF_INET6)
			inet_ntop(AF_INET6, h->h_addr_list[0], ab,
			    sizeof(ab));
	}
	printf("%s he=%d name=%s type=%d len=%d addr0=%s\n", tag, he,
	    h != NULL ? h->h_name : "null",
	    h != NULL ? h->h_addrtype : -1,
	    h != NULL ? h->h_length : -1, ab);
}

static void
case_hbn(void)
{
	unsigned char a4[32], a6[32];
	struct hostent *h;
	char tag[8];

	memset(a4, 0, sizeof(a4));
	memset(a6, 0, sizeof(a6));
	inet_pton(AF_INET, "127.0.0.1", a4);
	inet_pton(AF_INET6, "::1", a6);
	snprintf(tag, sizeof(tag), "H%02d", cur_id);
	h_errno = 0;
	errno = 0;
	switch (cur_id) {
	case 1:
		h = gethostbyaddr(a4, 1, AF_INET);
		show_hostent(tag, h, h_errno);
		break;
	case 2:
		h = gethostbyaddr(a4, 255, AF_INET);
		show_hostent(tag, h, h_errno);
		break;
	case 3:
		h = gethostbyaddr(a6, 255, AF_INET6);
		show_hostent(tag, h, h_errno);
		break;
	case 4:
		h = gethostbyaddr(a4, 4, 999);
		show_hostent(tag, h, h_errno);
		break;
	case 5:
		h = gethostbyaddr(a6, 16, 0);
		show_hostent(tag, h, h_errno);
		break;
	case 6:
	{
		unsigned char z[32];

		memset(z, 0, sizeof(z));
		h = gethostbyaddr(z, 4, AF_INET);
		show_hostent(tag, h, h_errno);
		break;
	}
	case 7:
		h = gethostbyname2("::ffff:127.0.0.1", AF_INET6);
		show_hostent(tag, h, h_errno);
		break;
	case 8:
		h = gethostbyname2("0:0:0:0:0:0:0:1", AF_INET6);
		show_hostent(tag, h, h_errno);
		break;
	case 9:
		h = gethostbyname(NULL);
		printf("H09 survived name=%s\n", h ? h->h_name : "null");
		break;
	case 10:
		h = gethostbyname2(NULL, AF_INET);
		printf("H10 survived name=%s\n", h ? h->h_name : "null");
		break;
	case 11:
		h = gethostbyaddr(NULL, 4, AF_INET);
		printf("H11 survived name=%s\n", h ? h->h_name : "null");
		break;
	default:
		break;
	}
}

static void
probe_hbn(void)
{
	int i;

	for (i = 1; i <= 11; i++) {
		cur_id = i;
		fork_label = "H";
		forked(case_hbn);
	}
}

/* ------------------------------------------------------------------ */
/* X: xl re-probes (C224 O02/O11/R01 families), explicit-server        */
/* controls, random-id statistics, dlsym presence.                     */

static void
case_xl(void)
{
	struct __res_state st;

	switch (cur_id) {
	case 1:		/* raw ninit suffixes + nscount (image-dependent) */
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		printf("X01 nib=[%s] suf2=[%s] bit=[%s] nsc=%d\n",
		    res_get_nibblesuffix(&st),
		    res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st), st.nscount);
		res_ndestroy(&st);
		break;
	case 2:		/* explicit single v4 server control */
	{
		union res_sockaddr_union u;

		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		memset(&u, 0, sizeof(u));
		u.sin.sin_family = AF_INET;
		u.sin.sin_port = htons(15353);
		u.sin.sin_addr.s_addr = htonl(0x7f000001);
		res_setservers(&st, &u, 1);
		printf("X02 bit=[%s] nsc=%d\n",
		    res_get_bitstringsuffix(&st), st.nscount);
		res_ndestroy(&st);
		break;
	}
	case 3:		/* explicit single v6 server control */
	{
		union res_sockaddr_union u;

		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		memset(&u, 0, sizeof(u));
		u.sin6.sin6_family = AF_INET6;
		u.sin6.sin6_port = htons(15353);
		u.sin6.sin6_addr.s6_addr[15] = 1;
		res_setservers(&st, &u, 1);
		printf("X03 bit=[%s] nsc=%d\n",
		    res_get_bitstringsuffix(&st), st.nscount);
		res_ndestroy(&st);
		break;
	}
	case 4:		/* dretrans raw delta (C224 R01 family) */
	{
		int bretry, btrans, bnsc, r;

		env_clear();
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		bretry = st.retry;
		btrans = st.retrans;
		bnsc = st.nscount;
		res_ndestroy(&st);
		setenv("RES_RETRY_TIMEOUT", "9", 1);
		setenv("RES_RETRY", "3", 1);
		memset(&st, 0, sizeof(st));
		r = res_ninit(&st);
		printf("X04 r=%d dretry=%+d dretrans=%+d bnsc=%d nsc=%d\n",
		    r, st.retry - bretry, st.retrans - btrans, bnsc,
		    st.nscount);
		res_ndestroy(&st);
		break;
	}
	case 5:		/* dretrans formula self-check (image-free) */
		env_clear();
		setenv("RES_RETRY_TIMEOUT", "9", 1);
		setenv("RES_RETRY", "3", 1);
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		printf("X05 retry=%d ok=%d\n", st.retry,
		    st.retrans == 9 * 3 * st.nscount);
		res_ndestroy(&st);
		break;
	case 6:		/* res_nrandomid statistics on zeroed state */
	{
		unsigned char seen[65536];
		int i, distinct = 0, anybig = 0, nonzero = 0;
		unsigned int v;

		memset(&st, 0, sizeof(st));
		memset(seen, 0, sizeof(seen));
		for (i = 0; i < 200; i++) {
			v = res_nrandomid(&st);
			seen[v & 0xffff] = 1;
			if (v > 0xffff) anybig = 1;
			if (v != 0) nonzero++;
		}
		for (i = 0; i < 65536; i++) distinct += seen[i] != 0;
		printf("X06 distinct_ge180=%d anybig=%d nonzero_ge199=%d\n",
		    distinct >= 180, anybig, nonzero >= 199);
		break;
	}
	case 7:		/* res_randomid statistics */
	{
		unsigned char seen[65536];
		int i, distinct = 0, anybig = 0, nonzero = 0;
		unsigned int v;

		memset(seen, 0, sizeof(seen));
		for (i = 0; i < 200; i++) {
			v = res_randomid();
			seen[v & 0xffff] = 1;
			if (v > 0xffff) anybig = 1;
			if (v != 0) nonzero++;
		}
		for (i = 0; i < 65536; i++) distinct += seen[i] != 0;
		printf("X07 distinct_ge180=%d anybig=%d nonzero_ge199=%d\n",
		    distinct >= 180, anybig, nonzero >= 199);
		break;
	}
	case 8:		/* dlsym presence pins (no SDK prototypes) */
	{
		static const char *names[] = {
			"dns_async_start", "dns_async_send",
			"dns_async_receive", "dns_async_cancel",
			"dns_async_handle_reply", "dns_server_list_count",
			"dns_server_list_address", "dns_all_server_addrs",
			"gethostbyname_r", NULL
		};
		char acc[1024];
		size_t o = 0;
		int i;

		acc[0] = '\0';
		for (i = 0; names[i] != NULL; i++) {
			void *p = dlsym(RTLD_DEFAULT, names[i]);

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%s=%d ", names[i], p != NULL);
		}
		printf("X08 %s\n", acc);
		break;
	}
	case 9:		/* is the interposer visible to dlsym? */
	{
		int before, after;

		before = dnsconf_calls;
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		after = dnsconf_calls;
		printf("X09 self=%d used=%d\n",
		    dlsym(RTLD_DEFAULT, "dns_configuration_copy") ==
		    (void *)dns_configuration_copy, after - before > 0);
		res_ndestroy(&st);
		break;
	}
	case 10:	/* suffix fallback with no ext block */
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		if (st._u._ext.ext != NULL) {
			free(st._u._ext.ext);
			st._u._ext.ext = NULL;
		}
		printf("X10 nib=[%s] suf2=[%s] bit=[%s]\n",
		    res_get_nibblesuffix(&st),
		    res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st));
		res_ndestroy(&st);
		break;
	default:
		break;
	}
}

static void
probe_xl(void)
{
	int i;

	for (i = 1; i <= 10; i++) {
		cur_id = i;
		fork_label = "X";
		forked(case_xl);
	}
}

/* ------------------------------------------------------------------ */
/* N: ns_name_* edges (pton/ntop/unpack/pack/compress/skip/rollback).  */

static void
case_nname(void)
{
	unsigned char m[128], w[256], o[512];
	char buf[256], longl[80];
	const u_char *cp, **lastdnptr;
	size_t used;
	int r, r2;

	memset(m, 0, sizeof(m));
	memset(w, 0, sizeof(w));
	switch (cur_id) {
	case 1:		/* pton plain and trailing dot */
		errno = 0;
		r = ns_name_pton("www.example.com", w, sizeof(w));
		printf("N01 r=%d errno=%d hex=%s\n", r, errno,
		    hexstr(w, 17));
		errno = 0;
		r = ns_name_pton("www.example.com.", w, sizeof(w));
		printf("N01b r=%d errno=%d hex=%s\n", r, errno,
		    hexstr(w, 17));
		break;
	case 2:		/* pton escapes: \. and \032 */
		r = ns_name_pton("a\\.b.c", w, sizeof(w));
		printf("N02 r=%d hex=%s\n", r, hexstr(w, 8));
		r = ns_name_pton("a\\032b.c", w, sizeof(w));
		printf("N02b r=%d hex=%s\n", r, hexstr(w, 8));
		break;
	case 3:		/* pton bad: empty label, 64-byte label */
		errno = 0;
		r = ns_name_pton("a..b", w, sizeof(w));
		printf("N03 r=%d errno=%d\n", r, errno);
		memset(longl, 'a', 64);
		longl[64] = '\0';
		errno = 0;
		r = ns_name_pton(longl, w, sizeof(w));
		printf("N03b r=%d errno=%d\n", r, errno);
		break;
	case 4:		/* pton2 consumed length */
		used = 999;
		r = ns_name_pton2("www.example.com", w, sizeof(w), &used);
		printf("N04 r=%d used=%zu hex=%s\n", r, used,
		    hexstr(w, 17));
		break;
	case 5:		/* ntop roundtrip */
		r = ns_name_pton("www.example.com", w, sizeof(w));
		errno = 0;
		r2 = ns_name_ntop(w, buf, sizeof(buf));
		printf("N05 r=%d errno=%d buf=[%s]\n", r2, errno, buf);
		break;
	case 6:		/* ntop escaping and short buffer */
		w[0] = 5;
		w[1] = 'a'; w[2] = ' '; w[3] = '.'; w[4] = 'B'; w[5] = 'c';
		w[6] = 0;
		r = ns_name_ntop(w, buf, sizeof(buf));
		printf("N06 r=%d buf=[%s]\n", r, buf);
		errno = 0;
		r = ns_name_ntop(w, buf, 4);
		printf("N06b r=%d errno=%d\n", r, errno);
		break;
	case 7:		/* uncompress: pointer, loop, out of range */
		m[12] = 3; memcpy(m + 13, "www", 3);
		m[16] = 7; memcpy(m + 17, "example", 7);
		m[24] = 3; memcpy(m + 25, "com", 3);
		m[28] = 0;
		m[32] = 3; memcpy(m + 33, "ftp", 3);
		m[36] = 0xc0; m[37] = 0x0c;
		errno = 0;
		r = ns_name_uncompress(m, m + sizeof(m), m + 32, buf,
		    sizeof(buf));
		printf("N07 r=%d errno=%d buf=[%s]\n", r, errno, buf);
		m[40] = 0xc0; m[41] = 0x28;
		errno = 0;
		r = ns_name_uncompress(m, m + sizeof(m), m + 40, buf,
		    sizeof(buf));
		printf("N07b r=%d errno=%d\n", r, errno);
		m[44] = 0xc0; m[45] = 0xff;
		errno = 0;
		r = ns_name_uncompress(m, m + sizeof(m), m + 44, buf,
		    sizeof(buf));
		printf("N07c r=%d errno=%d\n", r, errno);
		break;
	case 8:		/* unpack into short dst */
		m[12] = 3; memcpy(m + 13, "www", 3);
		m[16] = 7; memcpy(m + 17, "example", 7);
		m[24] = 0;
		errno = 0;
		r = ns_name_unpack(m, m + sizeof(m), m + 12, w, 12);
		printf("N08 r=%d errno=%d hex=%s\n", r, errno,
		    hexstr(w, 12));
		errno = 0;
		r = ns_name_unpack(m, m + sizeof(m), m + 12, w, 4);
		printf("N08b r=%d errno=%d\n", r, errno);
		break;
	case 9:		/* name_skip and dn_skipname */
		m[12] = 3; memcpy(m + 13, "www", 3);
		m[16] = 7; memcpy(m + 17, "example", 7);
		m[24] = 3; memcpy(m + 25, "com", 3);
		m[28] = 0;
		m[32] = 3; memcpy(m + 33, "ftp", 3);
		m[36] = 0xc0; m[37] = 0x0c;
		cp = m + 32;
		r = ns_name_skip(&cp, m + sizeof(m));
		printf("N09 r=%d adv=%ld\n", r, (long)(cp - (m + 32)));
		r = dn_skipname(m + 12, m + sizeof(m));
		printf("N09b r=%d\n", r);
		r = dn_skipname(m + 12, m + 20);
		printf("N09c r=%d\n", r);
		break;
	case 10:	/* pack with compression table */
	{
		const u_char *dp[16];
		int i, nent = 0;

		m[12] = 7; memcpy(m + 13, "example", 7);
		m[20] = 3; memcpy(m + 21, "com", 3);
		m[24] = 0;
		r = ns_name_pton("www.example.com", w, sizeof(w));
		memset(dp, 0, sizeof(dp));
		dp[0] = m;
		dp[1] = m + 12;
		dp[2] = NULL;
		r = ns_name_pack(w, o, sizeof(o), dp, dp + 16);
		for (i = 0; i < 16 && dp[i] != NULL; i++) nent++;
		printf("N10 r=%d nent=%d hex=%s\n", r, nent,
		    hexstr(o, 8));
		memset(dp, 0, sizeof(dp));
		dp[0] = m; dp[1] = NULL;
		errno = 0;
		r = ns_name_pack(w, o, 5, dp, dp + 16);
		printf("N10b r=%d errno=%d\n", r, errno);
		break;
	}
	case 11:	/* compress twice: second uses pointer */
	{
		const u_char *dp[16];

		memset(dp, 0, sizeof(dp));
		r = ns_name_compress("www.example.com", o, sizeof(o),
		    dp, dp + 16);
		printf("N11 r=%d hex=%s\n", r, hexstr(o, 17));
		r2 = ns_name_compress("ftp.example.com", o + 32, 64,
		    dp, dp + 16);
		printf("N11b r=%d hex=%s\n", r2, hexstr(o + 32, 8));
		break;
	}
	case 12:	/* rollback after a failed pack */
	{
		const u_char *dp[16];

		memset(dp, 0, sizeof(dp));
		dp[0] = m;
		r = ns_name_compress("www.example.com", o, sizeof(o),
		    dp, dp + 16);
		lastdnptr = dp + 16;
		r2 = ns_name_compress("x.example.com", o + 64, 4,
		    dp, lastdnptr);
		ns_name_rollback(o, dp, lastdnptr);
		printf("N12 r=%d r2=%d dp1=%ld\n", r, r2,
		    dp[1] != NULL ? (long)(dp[1] - o) : -1L);
		break;
	}
	case 13:	/* ntol lowercases */
		m[0] = 3; memcpy(m + 1, "WWW", 3);
		m[4] = 7; memcpy(m + 5, "ExAmPlE", 7);
		m[12] = 0;
		r = ns_name_ntol(m, w, sizeof(w));
		printf("N13 r=%d hex=%s\n", r, hexstr(w, 13));
		break;
	case 14:	/* makecanon / samename / samedomain / subdomain */
		r = ns_makecanon("a.B..", buf, sizeof(buf));
		printf("N14 r=%d buf=[%s]\n", r, buf);
		errno = 0;
		r = ns_makecanon("a.b.", buf, 3);
		printf("N14b r=%d errno=%d\n", r, errno);
		printf("N14c same=%d %d sub=%d %d\n",
		    ns_samename("a.b", "A.B."), ns_samename("a.b", "b.a"),
		    ns_samedomain("x.a.b", "a.b"),
		    ns_subdomain("x.a.b", "a.b"));
		break;
	case 15:	/* dn_count_labels and dn_comp/dn_expand */
	{
		unsigned char cbuf[64];
		unsigned char *cp2 = cbuf;

		printf("N15 labels=%d %d %d\n",
		    dn_count_labels("www.example.com"),
		    dn_count_labels("."), dn_count_labels(""));
		r = dn_comp("www.example.com", cbuf, sizeof(cbuf),
		    NULL, NULL);
		r2 = dn_expand(cbuf, cbuf + sizeof(cbuf), cbuf, buf,
		    sizeof(buf));
		printf("N15b r=%d r2=%d buf=[%s]\n", r, r2, buf);
		(void)cp2;
		break;
	}
	default:
		break;
	}
}

static void
probe_nname(void)
{
	int i;

	for (i = 1; i <= 15; i++) {
		cur_id = i;
		fork_label = "N";
		forked(case_nname);
	}
}

/* ------------------------------------------------------------------ */
/* P: printing helpers (ns_sprintrr, ttl, p_*, fp_*).                 */

static void
oneline(char *s)
{
	char *p;

	for (p = s; *p; p++)
		if (*p == '\n') *p = '|';
}

static void
case_print(void)
{
	char buf[1024];
	u_long ttl;
	u_int32_t secs;
	int r, err, r2;
	const char *cp;

	switch (cur_id) {
	case 1:		/* format_ttl sweep */
	{
		static const u_long vals[] = {
			0, 1, 59, 60, 61, 3600, 3661, 86400,
			604800, 999999999, 0xffffffffUL
		};
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			r = ns_format_ttl(vals[i], buf, sizeof(buf));
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%lu=%d:[%s] ", vals[i], r, buf);
		}
		printf("P01 %s\n", acc);
		break;
	}
	case 2:		/* parse_ttl sweep */
	{
		static const char *vals[] = {
			"0", "1", "1s", "1m30s", "2h", "1w2d3h4m5s",
			"1H", "10", "abc", "-1", "999999999999", ""
		};
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			ttl = 0;
			r = ns_parse_ttl(vals[i], &ttl);
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%s]=%d:%lu ", vals[i], r, ttl);
		}
		printf("P02 %s\n", acc);
		break;
	}
	case 3:		/* datetosecs */
		err = 0;
		secs = ns_datetosecs("20240101120000", &err);
		printf("P03 secs=%u err=%d\n", secs, err);
		err = 0;
		secs = ns_datetosecs("19700101000000", &err);
		printf("P03b secs=%u err=%d\n", secs, err);
		err = 0;
		secs = ns_datetosecs("20241301000000", &err);
		printf("P03c secs=%u err=%d\n", secs, err);
		break;
	case 4:		/* p_rcode sweep */
	{
		static const int vals[] = {
			0, 1, 2, 3, 4, 5, 9, 16, 17, 18, 255, -1
		};
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			char *s = strdup(p_rcode(vals[i]));

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%d=[%s] ", vals[i], s);
			free(s);
		}
		printf("P04 %s\n", acc);
		break;
	}
	case 5:		/* p_option sweep */
	{
		static const u_long vals[] = {
			0, RES_INIT, RES_DEBUG, RES_AAONLY, RES_USEVC,
			RES_PRIMARY, RES_IGNTC, RES_RECURSE, RES_DEFNAMES,
			RES_STAYOPEN, RES_DNSRCH, RES_INSECURE1,
			RES_INSECURE2, RES_NOALIASES, RES_USE_INET6,
			0x80000000UL, 0x12345678UL
		};
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			char *s = strdup(p_option(vals[i]));

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "0x%lx=[%s] ", vals[i], s);
			free(s);
		}
		printf("P05 %s\n", acc);
		break;
	}
	case 6:		/* p_time sweep */
	{
		static const u_int32_t vals[] = {
			0, 1, 59, 60, 3600, 3661, 86400, 604800,
			999999999, 0xffffffffU
		};
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			char *s = strdup(p_time(vals[i]));

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%u=[%s] ", vals[i], s);
			free(s);
		}
		printf("P06 %s\n", acc);
		break;
	}
	case 7:		/* p_secstodate */
	{
		static const u_long vals[] = { 0, 86400, 1700000000UL,
		    0xffffffffUL };
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			char *s = strdup(p_secstodate(vals[i]));

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%lu=[%s] ", vals[i], s);
			free(s);
		}
		printf("P07 %s\n", acc);
		break;
	}
	case 8:		/* res_pquery over a crafted message */
	{
		unsigned char msg[512];
		unsigned char *p;
		int len;
		struct __res_state st;
		FILE *ms;
		char mbuf[2048];

		memset(msg, 0, sizeof(msg));
		((HEADER *)msg)->id = htons(0x1234);
		((HEADER *)msg)->qr = 1;
		((HEADER *)msg)->aa = 1;
		((HEADER *)msg)->rd = 1;
		((HEADER *)msg)->ra = 1;
		((HEADER *)msg)->qdcount = htons(1);
		((HEADER *)msg)->ancount = htons(2);
		((HEADER *)msg)->nscount = htons(1);
		p = msg + 12;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		*p++ = 0xc0; *p++ = 12;
		ns_put16(T_CNAME, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(300, p); p += 4;
		ns_put16(13, p); p += 2;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3;
		*p++ = 0;
		*p++ = 0xc0; *p++ = 12;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(300, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9; p += 4;
		*p++ = 0xc0; *p++ = 16;
		ns_put16(T_NS, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(600, p); p += 4;
		ns_put16(6, p); p += 2;
		*p++ = 3; memcpy(p, "ns1", 3); p += 3;
		*p++ = 0xc0; *p++ = 16;
		len = (int)(p - msg);
		memset(&st, 0, sizeof(st));
		memset(mbuf, 0, sizeof(mbuf));
		ms = fmemopen(mbuf, sizeof(mbuf) - 1, "w");
		res_pquery(&st, msg, len, ms);
		fclose(ms);
		oneline(mbuf);
		printf("P08 len=%d [%s]\n", len, mbuf);
		break;
	}
	case 9:		/* fp_nquery into a memory stream */
	{
		unsigned char msg[512];
		unsigned char *p;
		int len;
		FILE *ms;
		char mbuf[1024];

		memset(msg, 0, sizeof(msg));
		((HEADER *)msg)->id = htons(0x4321);
		((HEADER *)msg)->qr = 1;
		((HEADER *)msg)->qdcount = htons(1);
		p = msg + 12;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 4; memcpy(p, "test", 4); p += 4;
		*p++ = 0;
		ns_put16(T_MX, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		len = (int)(p - msg);
		memset(mbuf, 0, sizeof(mbuf));
		ms = fmemopen(mbuf, sizeof(mbuf) - 1, "w");
		fp_nquery(msg, len, ms);
		fclose(ms);
		oneline(mbuf);
		printf("P09 [%s]\n", mbuf);
		break;
	}
	case 10:	/* fp_query into a memory stream */
	{
		unsigned char msg[128];
		unsigned char *p;
		FILE *ms;
		char mbuf[512];

		memset(msg, 0, sizeof(msg));
		((HEADER *)msg)->id = htons(0x1111);
		((HEADER *)msg)->qr = 1;
		((HEADER *)msg)->qdcount = htons(1);
		p = msg + 12;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		memset(mbuf, 0, sizeof(mbuf));
		ms = fmemopen(mbuf, sizeof(mbuf) - 1, "w");
		fp_query(msg, ms);
		fclose(ms);
		oneline(mbuf);
		printf("P10 [%s]\n", mbuf);
		break;
	}
	case 11:	/* ns_sprintrr over parsed records */
	{
		unsigned char msg[512];
		unsigned char *p;
		int len, i;
		ns_msg handle;
		ns_rr rr;

		memset(msg, 0, sizeof(msg));
		((HEADER *)msg)->qdcount = htons(1);
		((HEADER *)msg)->ancount = htons(2);
		p = msg + 12;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		*p++ = 0xc0; *p++ = 12;
		ns_put16(T_CNAME, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(300, p); p += 4;
		ns_put16(13, p); p += 2;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3;
		*p++ = 0;
		*p++ = 0xc0; *p++ = 12;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(300, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9; p += 4;
		len = (int)(p - msg);
		r = ns_initparse(msg, len, &handle);
		printf("P11 init=%d\n", r);
		if (ns_parserr(&handle, ns_s_qd, 0, &rr) == 0) {
			memset(buf, 0, sizeof(buf));
			r = ns_sprintrr(&handle, &rr, NULL, NULL, buf,
			    sizeof(buf));
			printf("P11 q r=%d [%s]\n", r, buf);
		}
		for (i = 0; i < ns_msg_count(handle, ns_s_an); i++) {
			if (ns_parserr(&handle, ns_s_an, i, &rr) != 0)
				continue;
			memset(buf, 0, sizeof(buf));
			r = ns_sprintrr(&handle, &rr, "example.com.",
			    "example.com.", buf, sizeof(buf));
			printf("P11 rr%d r=%d [%s]\n", i, r, buf);
			memset(buf, 0, sizeof(buf));
			r = ns_sprintrr(&handle, &rr, NULL, NULL, buf,
			    sizeof(buf));
			printf("P11n rr%d r=%d [%s]\n", i, r, buf);
		}
		break;
	}
	case 12:	/* ns_sprintrrf direct + short buffer */
	{
		static const unsigned char a4[4] = { 192, 0, 2, 9 };
		static const unsigned char tx[6] = { 5, 'a', ' ', '"',
		    '\\', 'z' };

		memset(buf, 0, sizeof(buf));
		r = ns_sprintrrf(NULL, 0, "www.example.com.", C_IN,
		    T_A, 300, a4, 4, NULL, NULL, buf, sizeof(buf));
		printf("P12 r=%d [%s]\n", r, buf);
		memset(buf, 0, sizeof(buf));
		r = ns_sprintrrf(NULL, 0, "www.example.com.", C_IN,
		    T_TXT, 60, tx, 6, NULL, NULL, buf, sizeof(buf));
		printf("P12b r=%d [%s]\n", r, buf);
		errno = 0;
		r = ns_sprintrrf(NULL, 0, "www.example.com.", C_IN,
		    T_A, 300, a4, 4, NULL, NULL, buf, 8);
		printf("P12c r=%d errno=%d\n", r, errno);
		errno = 0;
		r = ns_format_ttl(604800, buf, 6);
		printf("P12d r=%d errno=%d\n", r, errno);
		break;
	}
	case 13:	/* p_section sweep: query and update opcodes */
	{
		static const int secs[] = { 0, 1, 2, 3, 4, -1 };
		char acc[1024];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(secs) / sizeof(secs[0]); i++)
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "q%d=[%s] u%d=[%s] ", secs[i],
			    p_section(secs[i], ns_o_query), secs[i],
			    p_section(secs[i], ns_o_update));
		printf("P13 %s\n", acc);
		break;
	}
	case 14:	/* ns_skiprr over a crafted message */
	{
		unsigned char msg[128];
		unsigned char *p;
		int len, b;

		memset(msg, 0, sizeof(msg));
		((HEADER *)msg)->qdcount = htons(1);
		((HEADER *)msg)->ancount = htons(1);
		p = msg + 12;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		*p++ = 0xc0; *p++ = 12;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(60, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9; p += 4;
		len = (int)(p - msg);
		b = ns_skiprr(msg + 12, msg + len, ns_s_qd, 1);
		printf("P14 qd=%d", b);
		b = ns_skiprr(msg + 12 + b, msg + len, ns_s_an, 1);
		printf(" an=%d", b);
		errno = 0;
		b = ns_skiprr(msg + 12, msg + len - 2, ns_s_qd, 1);
		printf(" short=%d errno=%d\n", b, errno);
		break;
	}
	default:
		break;
	}
	(void)r2;
	(void)cp;
}

static void
probe_print(void)
{
	int i;

	for (i = 1; i <= 14; i++) {
		cur_id = i;
		fork_label = "P";
		forked(case_print);
	}
}

/* ------------------------------------------------------------------ */
/* R: res_* helper breadth (name validity, server lists, query match, */
/*    base64/sym/loc codecs, hostalias, class/type names).             */

static void
case_rhelp(void)
{
	char buf[256];

	switch (cur_id) {
	case 1:		/* res_hnok/ownok/mailok/dnok sweep */
	{
		static const char *vals[] = {
			"", ".", "a", "a.b", "a..b", "a.b.", "-a", "a-",
			"a_b", "a b", "a..", ".a", "a.b-.c",
			"xn--bcher-kva.example", "a\\.b", "a\\032b"
		};
		char acc[2048];
		size_t o = 0;
		size_t i;

		acc[0] = '\0';
		for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%s]=%d/%d/%d/%d ", vals[i],
			    res_hnok(vals[i]), res_ownok(vals[i]),
			    res_mailok(vals[i]), res_dnok(vals[i]));
		}
		printf("R01 %s\n", acc);
		break;
	}
	case 2:		/* getservers/setservers roundtrip */
	{
		struct __res_state st;
		union res_sockaddr_union u[3], got[4];
		int n, i;

		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		memset(u, 0, sizeof(u));
		u[0].sin.sin_family = AF_INET;
		u[0].sin.sin_port = htons(53);
		u[0].sin.sin_addr.s_addr = htonl(0x7f000001);
		u[1].sin6.sin6_family = AF_INET6;
		u[1].sin6.sin6_port = htons(5353);
		u[1].sin6.sin6_addr.s6_addr[15] = 1;
		res_setservers(&st, u, 2);
		memset(got, 0, sizeof(got));
		n = res_getservers(&st, got, 4);
		printf("R02 n=%d", n);
		for (i = 0; i < n && i < 4; i++) {
			char ab[64] = "-";

			if (got[i].sin.sin_family == AF_INET)
				inet_ntop(AF_INET,
				    &got[i].sin.sin_addr, ab, sizeof(ab));
			else
				inet_ntop(AF_INET6,
				    &got[i].sin6.sin6_addr, ab, sizeof(ab));
			printf(" %d/%d/%s",
			    got[i].sin.sin_family,
			    ntohs(got[i].sin.sin_port), ab);
		}
		res_setservers(&st, u, 0);
		n = res_getservers(&st, got, 4);
		printf(" zero=%d", n);
		res_setservers(&st, u, 1);
		n = res_getservers(&st, got, 4);
		printf(" one=%d\n", n);
		res_ndestroy(&st);
		break;
	}
	case 3:		/* nisourserver / isourserver */
	{
		struct __res_state st;
		union res_sockaddr_union u;
		struct sockaddr_in a, b;

		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		memset(&u, 0, sizeof(u));
		u.sin.sin_family = AF_INET;
		u.sin.sin_port = htons(5353);
		u.sin.sin_addr.s_addr = htonl(0x7f000001);
		res_setservers(&st, &u, 1);
		memset(&a, 0, sizeof(a));
		a.sin_family = AF_INET;
		a.sin_port = htons(5353);
		a.sin_addr.s_addr = htonl(0x7f000001);
		b = a;
		b.sin_port = htons(53);
		printf("R03 match=%d port=%d", res_nisourserver(&st, &a),
		    res_nisourserver(&st, &b));
		b = a;
		b.sin_addr.s_addr = htonl(0x7f000002);
		printf(" addr=%d", res_nisourserver(&st, &b));
		res_ndestroy(&st);
		res_init();
		res_setservers(__res_state(), &u, 1);
		printf(" gmatch=%d\n", res_isourserver(&a));
		break;
	}
	case 4:		/* nameinquery / queriesmatch */
	{
		unsigned char q1[64], q2[64], q3[64];
		unsigned char *p;
		int l1, l2, l3;

		memset(q1, 0, sizeof(q1));
		((HEADER *)q1)->id = htons(1);
		((HEADER *)q1)->qdcount = htons(1);
		p = q1 + 12;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		l1 = (int)(p - q1);
		memcpy(q2, q1, (size_t)l1);
		((HEADER *)q2)->id = htons(2);
		l2 = l1;
		memcpy(q3, q1, (size_t)l1);
		q3[12 + 4] = 'X';
		l3 = l1;
		printf("R04 a=%d name=%d type=%d class=%d qm=%d %d %d %d\n",
		    res_nameinquery("www.example.com", C_IN, T_A, q1, q1 + l1),
		    res_nameinquery("other.example.com", C_IN, T_A, q1, q1 + l1),
		    res_nameinquery("www.example.com", C_IN, T_MX, q1, q1 + l1),
		    res_nameinquery("www.example.com", C_CHAOS, T_A, q1, q1 + l1),
		    res_queriesmatch(q1, q1 + l1, q2, q2 + l2),
		    res_queriesmatch(q1, q1 + l1, q3, q3 + l3),
		    res_queriesmatch(q1, q1 + l1, q1, q1 + 12),
		    res_queriesmatch(q1, q1 + l1, q1, q1 + l1 - 1));
		break;
	}
	case 5:		/* b64_ntop/pton + sym_ntop/ntos/ston */
	{
		unsigned char dec[64];
		char enc[64];
		int r, ok = -1;

		r = b64_ntop((const u_char *)"hello", 5, enc, sizeof(enc));
		printf("R05 enc r=%d [%s]", r, enc);
		r = b64_pton("aGVsbG8=", dec, sizeof(dec));
		printf(" dec r=%d hex=%s", r, hexstr(dec, r > 0 ? (size_t)r : 0));
		r = b64_pton("!!!!", dec, sizeof(dec));
		printf(" bad=%d", r);
		r = b64_pton("aGVsbG8=", dec, 3);
		printf(" small=%d", r);
		printf(" ntos=[%s]", sym_ntos(__p_type_syms, T_A, &ok));
		printf(" ok=%d", ok);
		printf(" ntop=[%s]", sym_ntop(__p_type_syms, T_MX, &ok));
		printf(" ston=%d", sym_ston(__p_type_syms, "AAAA", &ok));
		printf(" ok=%d", ok);
		printf(" unk=[%s]\n", sym_ntos(__p_type_syms, 9999, &ok));
		break;
	}
	case 6:		/* loc_aton / loc_ntoa roundtrip */
	{
		unsigned char lb[16];
		char out[128];
		int r;

		r = loc_aton("37 47 0.000 N 122 24 0.000 W 0.00m", lb);
		printf("R06 r=%d", r);
		loc_ntoa(lb, out);
		oneline(out);
		printf(" [%s]", out);
		r = loc_aton("0 0 0 N 0 0 0 E 1.00m", lb);
		loc_ntoa(lb, out);
		printf(" r2=%d [%s]\n", r, out);
		break;
	}
	case 7:		/* putshort/putlong/getshort/getlong */
	{
		unsigned char b[8];

		memset(b, 0, sizeof(b));
		putshort(0x1234, b);
		putlong(0x89abcdefUL, b + 2);
		printf("R07 hex=%s s=%u l=%u\n", hexstr(b, 6),
		    getshort(b), getlong(b + 2));
		break;
	}
	case 8:		/* res_hostalias with HOSTALIASES */
	{
		struct __res_state st;
		char path[] = "/tmp/c232aliasXXXXXX";
		char line[128];
		const char *cp;
		int fd;

		fd = mkstemp(path);
		snprintf(line, sizeof(line),
		    "myalias www.example.com\nsecond second.example.org\n");
		(void)!write(fd, line, strlen(line));
		close(fd);
		setenv("HOSTALIASES", path, 1);
		memset(&st, 0, sizeof(st));
		memset(buf, 0, sizeof(buf));
		cp = res_hostalias(&st, "myalias", buf, sizeof(buf));
		printf("R08 hit=%d [%s]", cp != NULL, buf);
		cp = res_hostalias(&st, "MYALIAS.", buf, sizeof(buf));
		printf(" case=%d", cp != NULL);
		cp = res_hostalias(&st, "miss", buf, sizeof(buf));
		printf(" miss=%d", cp != NULL);
		st.options |= RES_NOALIASES;
		cp = res_hostalias(&st, "myalias", buf, sizeof(buf));
		printf(" noalias=%d", cp != NULL);
		st.options &= ~RES_NOALIASES;
		memset(buf, 0, sizeof(buf));
		cp = res_hostalias(&st, "myalias", buf, 4);
		printf(" small=[%s]\n", buf);
		unlink(path);
		unsetenv("HOSTALIASES");
		break;
	}
	case 9:		/* nametoclass / nametotype */
	{
		int e1 = -1, e2 = -1, e3 = -1, e4 = -1;

		printf("R09 c=%u %u %u t=%u %u %u e=%d/%d/%d/%d\n",
		    res_nametoclass("IN", &e1),
		    res_nametoclass("CHAOS", &e2),
		    res_nametoclass("bogus", &e3),
		    res_nametotype("A", &e4),
		    res_nametotype("AAAA", NULL),
		    res_nametotype("bogus", NULL), e1, e2, e3, e4);
		break;
	}
	case 10:	/* hostalias() global (HOSTALIASES) */
	{
		char path[] = "/tmp/c232alias2XXXXXX";
		char line[128];
		const char *cp;
		int fd;

		fd = mkstemp(path);
		snprintf(line, sizeof(line), "galias www.example.com\n");
		(void)!write(fd, line, strlen(line));
		close(fd);
		setenv("HOSTALIASES", path, 1);
		cp = hostalias("galias");
		printf("R10 hit=[%s]", cp != NULL ? cp : "null");
		cp = hostalias("nope");
		printf(" miss=%d\n", cp != NULL);
		unlink(path);
		unsetenv("HOSTALIASES");
		break;
	}
	default:
		break;
	}
}

static void
probe_rhelp(void)
{
	int i;

	for (i = 1; i <= 10; i++) {
		cur_id = i;
		fork_label = "R";
		forked(case_rhelp);
	}
}

/* ------------------------------------------------------------------ */
/* Q: res_search/res_querydomain search-list paths.                    */

static void
search_state(struct __res_state *st)
{
	memset(st, 0, sizeof(*st));
	res_ninit(st);
	setup_state(st);
	st->dnsrch[0] = (char *)"example.test";
	st->dnsrch[1] = (char *)"test.org";
	st->dnsrch[2] = NULL;
	st->ndots = 1;
	st->options |= RES_DNSRCH | RES_DEFNAMES;
}

static void
case_search(void)
{
	struct __res_state st;
	unsigned char ans[2048];
	char trace[4096], addr[64] = "-";
	int r, e;

	switch (cur_id) {
	case 1:		/* search hit in the second domain */
		if (start_server(6) != 0) { printf("Q01 setup-fail\n"); return; }
		search_state(&st);
		errno = 0;
		r = res_nsearch(&st, "www", C_IN, T_A, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("Q01 r=%d errno=%d h=%d rhe=%d addr=%s trace=[%s]\n",
		    r, e, h_errno, st.res_h_errno, addr, trace);
		res_ndestroy(&st);
		break;
	case 2:		/* search miss everywhere */
		if (start_server(6) != 0) { printf("Q02 setup-fail\n"); return; }
		search_state(&st);
		errno = 0;
		r = res_nsearch(&st, "nope", C_IN, T_A, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Q02 r=%d errno=%d h=%d rhe=%d trace=[%s]\n",
		    r, e, h_errno, st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	case 3:		/* ndots=0: as-is first, then search */
		if (start_server(6) != 0) { printf("Q03 setup-fail\n"); return; }
		search_state(&st);
		st.ndots = 0;
		errno = 0;
		r = res_nsearch(&st, "www", C_IN, T_A, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("Q03 r=%d errno=%d addr=%s trace=[%s]\n", r, e,
		    addr, trace);
		res_ndestroy(&st);
		break;
	case 4:		/* nquerydomain appends */
		if (start_server(6) != 0) { printf("Q04 setup-fail\n"); return; }
		search_state(&st);
		errno = 0;
		r = res_nquerydomain(&st, "www", "test.org", C_IN, T_A,
		    ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("Q04 r=%d errno=%d addr=%s trace=[%s]\n", r, e,
		    addr, trace);
		res_ndestroy(&st);
		break;
	case 5:		/* nquerydomain NULL domain */
		if (start_server(6) != 0) { printf("Q05 setup-fail\n"); return; }
		search_state(&st);
		errno = 0;
		r = res_nquerydomain(&st, "www", NULL, C_IN, T_A,
		    ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Q05 r=%d errno=%d h=%d trace=[%s]\n", r, e,
		    st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	case 6:		/* nquerydomain trailing dot ignores domain */
		if (start_server(6) != 0) { printf("Q06 setup-fail\n"); return; }
		search_state(&st);
		errno = 0;
		r = res_nquerydomain(&st, "www.", "test.org", C_IN, T_A,
		    ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Q06 r=%d errno=%d trace=[%s]\n", r, e, trace);
		res_ndestroy(&st);
		break;
	case 7:		/* RES_DNSRCH off: search skipped */
		if (start_server(6) != 0) { printf("Q07 setup-fail\n"); return; }
		search_state(&st);
		st.options &= ~(unsigned long)RES_DNSRCH;
		errno = 0;
		r = res_nsearch(&st, "www.example.test", C_IN, T_A,
		    ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Q07 r=%d errno=%d h=%d trace=[%s]\n", r, e,
		    st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	case 8:		/* global res_query NXDOMAIN */
		if (start_server(6) != 0) { printf("Q08 setup-fail\n"); return; }
		res_init();
		setup_state(__res_state());
		h_errno = 77;
		errno = 0;
		r = res_query("nope.example.test", C_IN, T_A, ans,
		    sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Q08 r=%d errno=%d h=%d trace=[%s]\n", r, e,
		    h_errno, trace);
		break;
	case 9:		/* NOERROR empty answer: NO_DATA */
		if (start_server(7) != 0) { printf("Q09 setup-fail\n"); return; }
		search_state(&st);
		errno = 0;
		r = res_nsearch(&st, "www", C_IN, T_AAAA, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Q09 r=%d errno=%d h=%d rhe=%d trace=[%s]\n",
		    r, e, h_errno, st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	case 10:	/* SERVFAIL keeps searching */
		if (start_server(9) != 0) { printf("Q10 setup-fail\n"); return; }
		search_state(&st);
		errno = 0;
		r = res_nsearch(&st, "www", C_IN, T_A, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("Q10 r=%d errno=%d h=%d rhe=%d trace=[%s]\n",
		    r, e, h_errno, st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	default:
		break;
	}
}

static void
probe_search(void)
{
	int i;

	for (i = 1; i <= 10; i++) {
		cur_id = i;
		fork_label = "Q";
		forked(case_search);
	}
}

/* ------------------------------------------------------------------ */
/* G: gethostbyname* corners reachable on the host.                    */

static void
case_hbn2(void)
{
	struct hostent *h;
	char tag[8];

	snprintf(tag, sizeof(tag), "G%02d", cur_id);
	h_errno = 0;
	errno = 0;
	switch (cur_id) {
	case 1:
		h = gethostbyname("localhost");
		show_hostent(tag, h, h_errno);
		break;
	case 2:
		h = gethostbyname("127.0.0.1");
		show_hostent(tag, h, h_errno);
		break;
	case 3:
		h = gethostbyname2("127.0.0.1", AF_INET);
		show_hostent(tag, h, h_errno);
		break;
	case 4:
		h = gethostbyname2("::1", AF_INET6);
		show_hostent(tag, h, h_errno);
		break;
	case 5:
		h = gethostbyname2("localhost", 999);
		show_hostent(tag, h, h_errno);
		break;
	case 6:
		h = gethostbyname("::1");
		show_hostent(tag, h, h_errno);
		break;
	case 7:
		h = gethostbyname2("localhost", AF_INET);
		show_hostent(tag, h, h_errno);
		break;
	case 8:
		h = gethostbyname("0:0:0:0:0:0:0:1");
		show_hostent(tag, h, h_errno);
		break;
	default:
		break;
	}
}

static void
probe_hbn2(void)
{
	int i;

	for (i = 1; i <= 8; i++) {
		cur_id = i;
		fork_label = "G";
		forked(case_hbn2);
	}
}

/* ------------------------------------------------------------------ */
/* E: res_send over TCP (truncation retry) and EDNS (res_nopt).        */

static int cap_fd = -1;
static int srv2_udp = -1, srv2_tcp = -1;
static unsigned char cap_raw[8192];
static int cap_rawlen;

static int
read_full(int fd, unsigned char *p, int n)
{
	int got = 0, r;

	while (got < n) {
		r = (int)read(fd, p + got, (size_t)(n - got));
		if (r <= 0) return got;
		got += r;
	}
	return got;
}

static void
cap_rec(int chan, const unsigned char *p, int n)
{
	unsigned char hdr[3];

	if (cap_fd < 0) return;
	hdr[0] = (unsigned char)chan;
	hdr[1] = (unsigned char)(n >> 8);
	hdr[2] = (unsigned char)n;
	(void)!write(cap_fd, hdr, 3);
	if (n > 0) (void)!write(cap_fd, p, (size_t)n);
}

static void
cap_open(void)
{
	char tmpl[] = "/tmp/c232capXXXXXX";

	cap_fd = mkstemp(tmpl);
	if (cap_fd >= 0) unlink(tmpl);
}

static int
tcp_answer(const unsigned char *q, int n, unsigned char *r)
{
	HEADER *rh;
	int ql, qt, qc;
	unsigned char *p;

	ql = dn_expand(q, q + n, q + 12, (char *)r, 256);
	if (ql < 0) return -1;
	qt = ns_get16(q + 12 + ql);
	qc = ns_get16(q + 12 + ql + 2);
	memcpy(r, q, (size_t)(12 + ql + 4));
	rh = (HEADER *)r;
	rh->qr = 1; rh->aa = 1; rh->ra = 1; rh->tc = 0;
	rh->rcode = (qt == T_A) ? 0 : ns_r_nxdomain;
	rh->ancount = 0; rh->nscount = 0; rh->arcount = 0;
	p = r + 12 + ql + 4;
	if (qt == T_A) {
		*p++ = 0xc0; *p++ = 12;
		ns_put16(T_A, p); p += 2;
		ns_put16(qc, p); p += 2;
		ns_put32(300, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9; p += 4;
		rh->ancount = htons(1);
	}
	return (int)(p - r);
}

static void
serve2_loop(int mode)
{
	unsigned char q[4096], r[4096];
	int conn = -1;

	close(STDIN_FILENO);
	close(STDOUT_FILENO);
	close(STDERR_FILENO);
	for (;;) {
		struct pollfd pfd[3];
		int nf = 2, pr, n, ql, qt;
		unsigned char hdr[2];

		pfd[0].fd = srv2_udp;
		pfd[0].events = POLLIN;
		pfd[1].fd = srv2_tcp;
		pfd[1].events = POLLIN;
		if (conn >= 0) {
			pfd[2].fd = conn;
			pfd[2].events = POLLIN;
			nf = 3;
		}
		pr = poll(pfd, (unsigned)nf, -1);
		if (pr <= 0) continue;
		if (pfd[0].revents & POLLIN) {
			struct sockaddr_in from;
			socklen_t fl = sizeof(from);

			n = (int)recvfrom(srv2_udp, q, sizeof(q), 0,
			    (struct sockaddr *)&from, &fl);
			if (n >= 12) {
				cap_rec('U', q, n);
				ql = dn_expand(q, q + n, q + 12,
				    (char *)r, 256);
				if (ql < 0) continue;
				if (mode == 50 || mode == 51) {
					HEADER *rh;
					int qend = 12 + ql + 4;

					memcpy(r, q, (size_t)qend);
					rh = (HEADER *)r;
					rh->qr = 1; rh->aa = 1; rh->ra = 1;
					rh->tc = 0; rh->ancount = 0;
					rh->nscount = 0; rh->arcount = 0;
					if (mode == 51 ||
					    ns_get16(q + 10) > 0) {
						rh->rcode = ns_r_formerr;
						(void)!sendto(srv2_udp, r,
						    (size_t)qend, 0,
						    (struct sockaddr *)&from,
						    fl);
					} else {
						srv_send_answer(srv2_udp, q, n,
						    &from, fl, 0);
					}
					continue;
				}
				if (mode == 20 || mode == 30 || mode == 31 ||
				    mode == 32 || mode == 33 || mode == 34 ||
				    mode == 35 || mode == 36 || mode == 39 ||
				    mode == 40) {
					int qend = 12 + ql + 4;
					HEADER *rh;

					memcpy(r, q, (size_t)qend);
					rh = (HEADER *)r;
					rh->qr = 1; rh->tc = 1;
					rh->rcode = 0; rh->ancount = 0;
					rh->nscount = 0; rh->arcount = 0;
					if (mode == 35) {
						unsigned char *p = r + qend;

						*p++ = 0xc0; *p++ = 12;
						ns_put16(T_A, p); p += 2;
						ns_put16(ns_get16(q + 12 + ql + 2), p); p += 2;
						ns_put32(300, p); p += 4;
						ns_put16(4, p); p += 2;
						p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9; p += 4;
						rh->ancount = htons(1);
						qend = (int)(p - r);
					}
					(void)!sendto(srv2_udp, r,
					    (size_t)qend, 0,
					    (struct sockaddr *)&from, fl);
				} else {
					srv_send_answer(srv2_udp, q, n,
					    &from, fl, 0);
				}
			}
		}
		if (pfd[1].revents & POLLIN) {
			conn = accept(srv2_tcp, NULL, NULL);
			cap_rec('C', NULL, 0);
			if (mode == 23 && conn >= 0) {
				close(conn);
				conn = -1;
			}
		}
		if (nf == 3 && (pfd[2].revents & (POLLIN | POLLHUP))) {
			if (read_full(conn, hdr, 2) < 2) {
				close(conn);
				conn = -1;
				continue;
			}
			n = (hdr[0] << 8) | hdr[1];
			if (n <= 0 || n > (int)sizeof(q) ||
			    read_full(conn, q, n) < n) {
				close(conn);
				conn = -1;
				continue;
			}
			cap_rec('T', q, n);
			ql = dn_expand(q, q + n, q + 12, (char *)r, 256);
			if (ql < 0) {
				close(conn);
				conn = -1;
				continue;
			}
			if (mode == 36) {
				int qend = 12 + ql + 4;
				HEADER *rh;
				unsigned char *p;

				memcpy(r, q, (size_t)qend);
				rh = (HEADER *)r;
				rh->qr = 1; rh->aa = 1; rh->ra = 1;
				rh->ancount = htons(1); rh->nscount = 0;
				rh->arcount = htons(1);
				p = r + qend;
				*p++ = 0xc0; *p++ = 12;
				ns_put16(T_A, p); p += 2;
				ns_put16(ns_c_in, p); p += 2;
				ns_put32(300, p); p += 4;
				ns_put16(4, p); p += 2;
				p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9;
				p += 4;
				*p++ = 0;
				ns_put16(T_OPT, p); p += 2;
				ns_put16(1232, p); p += 2;
				ns_put32(0, p); p += 4;
				ns_put16(0, p); p += 2;
				qt = (int)(p - r);
			} else if (mode == 39) {
				int qend = 12 + ql + 4;
				HEADER *rh;
				unsigned char *p;
				int i;

				memcpy(r, q, (size_t)qend);
				rh = (HEADER *)r;
				rh->qr = 1; rh->aa = 1; rh->ra = 1;
				rh->ancount = htons(1); rh->nscount = 0;
				rh->arcount = 0;
				p = r + qend;
				*p++ = 0xc0; *p++ = 12;
				ns_put16(T_TXT, p); p += 2;
				ns_put16(ns_c_in, p); p += 2;
				ns_put32(300, p); p += 4;
				{
					unsigned char *rdl = p;

					p += 2;
					for (i = 0; i < 6; i++) {
						*p++ = 100;
						memset(p, 'a' + i, 100);
						p += 100;
					}
					ns_put16((uint16_t)(p - rdl - 2),
					    rdl);
				}
				qt = (int)(p - r);
			} else if (mode == 30 || mode == 35) {
				int qend = 12 + ql + 4;
				HEADER *rh;

				memcpy(r, q, (size_t)qend);
				rh = (HEADER *)r;
				rh->qr = 1; rh->tc = 1; rh->rcode = 0;
				rh->ancount = 0; rh->nscount = 0;
				rh->arcount = 0;
				qt = qend;
			} else {
				qt = tcp_answer(q, n, r);
			}
			if (mode == 31) {
				unsigned char z[2] = { 0, 0 };

				(void)!write(conn, z, 2);
				close(conn);
				conn = -1;
				continue;
			}
			if (mode == 32 && qt > 0) {
				r[0] ^= 0xff; r[1] ^= 0xff;
			}
			if (qt > 0) {
				unsigned char lh[2];

				lh[0] = (unsigned char)(qt >> 8);
				lh[1] = (unsigned char)qt;
				if (mode == 60) {
					int k;

					(void)!write(conn, lh, 2);
					for (k = 0; k < qt; k++)
						(void)!write(conn, r + k, 1);
					continue;
				}
				if (mode == 61) {
					unsigned char big[2] = { 0xff, 0xff };

					(void)!write(conn, big, 2);
					(void)!write(conn, r,
					    (size_t)(qt < 20 ? qt : 20));
					close(conn);
					conn = -1;
					continue;
				}
				if (mode == 33) {
					(void)!write(conn, lh, 2);
					(void)!write(conn, r, (size_t)(qt / 2));
					close(conn);
					conn = -1;
					continue;
				}
				if (mode == 34) {
					(void)!write(conn, lh, 1);
					usleep(50000);
					(void)!write(conn, lh + 1, 1);
					usleep(50000);
					(void)!write(conn, r, (size_t)qt);
				} else {
					(void)!write(conn, lh, 2);
					(void)!write(conn, r, (size_t)qt);
				}
				if (mode == 32) {
					close(conn);
					conn = -1;
				}
			}
		}
	}
}

static int
start_srv2(int mode)
{
	struct sockaddr_in a;
	socklen_t al;
	int tries;

	for (tries = 0; tries < 20; tries++) {
		memset(&a, 0, sizeof(a));
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(0x7f000001);
		a.sin_port = 0;
		srv2_tcp = srv2_udp = -1;
		if (mode != 40) {
			srv2_tcp = socket(AF_INET, SOCK_STREAM, 0);
			if (srv2_tcp < 0) goto retry;
			{
				int one = 1;

				setsockopt(srv2_tcp, SOL_SOCKET, SO_REUSEADDR,
				    &one, sizeof(one));
			}
			if (bind(srv2_tcp, (struct sockaddr *)&a,
			    sizeof(a)) != 0) goto retry;
			if (listen(srv2_tcp, 5) != 0) goto retry;
			al = sizeof(a);
			getsockname(srv2_tcp, (struct sockaddr *)&a, &al);
			srv_port = ntohs(a.sin_port);
		}
		srv2_udp = socket(AF_INET, SOCK_DGRAM, 0);
		if (srv2_udp < 0) goto retry;
		if (bind(srv2_udp, (struct sockaddr *)&a, sizeof(a)) != 0)
			goto retry;
		break;
	retry:
		if (srv2_tcp >= 0) close(srv2_tcp);
		if (srv2_udp >= 0) close(srv2_udp);
	}
	if (tries == 20) return -1;
	if (mode == 40) {
		al = sizeof(a);
		getsockname(srv2_udp, (struct sockaddr *)&a, &al);
		srv_port = ntohs(a.sin_port);
	}
	cap_open();
	srv_pid = fork();
	if (srv_pid == 0) {
		serve2_loop(mode);
		_exit(0);
	}
	close(srv2_udp);
	if (srv2_tcp >= 0) close(srv2_tcp);
	srv2_udp = srv2_tcp = -1;
	return 0;
}

static void
stop_srv2(char *summary, size_t sz)
{
	int off = 0, o = 0;

	cap_rawlen = 0;
	if (srv_pid > 0) {
		kill(srv_pid, SIGKILL);
		waitpid(srv_pid, NULL, 0);
		srv_pid = -1;
	}
	if (cap_fd >= 0) {
		ssize_t n;

		lseek(cap_fd, 0, SEEK_SET);
		while (cap_rawlen < (int)sizeof(cap_raw) &&
		    (n = read(cap_fd, cap_raw + cap_rawlen,
		    sizeof(cap_raw) - (size_t)cap_rawlen)) > 0)
			cap_rawlen += (int)n;
		close(cap_fd);
		cap_fd = -1;
	}
	while (off + 3 <= cap_rawlen) {
		int chan = cap_raw[off];
		int n = (cap_raw[off + 1] << 8) | cap_raw[off + 2];

		o += snprintf(summary + o, sz - (size_t)o, "%c%d ",
		    chan, n);
		off += 3 + n;
	}
	if (o == 0) snprintf(summary, sz, "none");
}

static int
cap_first(int chan, unsigned char *dst, int max)
{
	int off = 0;

	while (off + 3 <= cap_rawlen) {
		int c = cap_raw[off];
		int n = (cap_raw[off + 1] << 8) | cap_raw[off + 2];

		if (c == chan) {
			if (n > max) n = max;
			memcpy(dst, cap_raw + off + 3, (size_t)n);
			return n;
		}
		off += 3 + n;
	}
	return -1;
}

static void
case_edns(void)
{
	struct __res_state st;
	unsigned char q[1024], ans[2048], buf[1024];
	char summary[512], addr[64] = "-";
	int qlen, r, e, r2;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:		/* UDP TC then TCP retry */
	case 2:		/* RES_IGNTC: no TCP retry */
		if (start_srv2(20) != 0) { printf("E%02d setup-fail\n", cur_id); return; }
		res_ninit(&st);
		setup_state(&st);
		if (cur_id == 2)
			st.options |= RES_IGNTC;
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		errno = 0;
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_srv2(summary, sizeof(summary));
		printf("E%02d r=%d errno=%d tc=%d addr=%s trace=[%s]\n",
		    cur_id, r, e, r >= 2 ? ((ans[2] >> 1) & 1) : -1,
		    addr, summary);
		res_ndestroy(&st);
		break;
	case 3:		/* RES_USEVC|RES_STAYOPEN: one conn, two queries */
	case 4:		/* RES_USEVC only: two conns */
		if (start_srv2(22) != 0) { printf("E%02d setup-fail\n", cur_id); return; }
		res_ninit(&st);
		setup_state(&st);
		st.options |= RES_USEVC;
		if (cur_id == 3)
			st.options |= RES_STAYOPEN;
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		errno = 0;
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		errno = 0;
		r2 = res_nsend(&st, q, qlen, ans, sizeof(ans));
		stop_srv2(summary, sizeof(summary));
		printf("E%02d r=%d/%d errno=%d addr=%s trace=[%s]\n",
		    cur_id, r, r2, e, addr, summary);
		res_ndestroy(&st);
		break;
	case 5:		/* TCP peer closes right after accept */
		if (start_srv2(23) != 0) { printf("E05 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		st.options |= RES_USEVC;
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		errno = 0;
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
		e = errno;
		stop_srv2(summary, sizeof(summary));
		printf("E05 r=%d\n", r);
		res_ndestroy(&st);
		break;
	case 6:		/* res_nopt / res_nopt_rdata wire */
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		memcpy(buf, q, (size_t)qlen);
		errno = 0;
		r = res_nopt(&st, qlen, buf, sizeof(buf), 4096);
		printf("E06 qlen=%d nopt=%d delta=%d hex=%s\n", qlen, r,
		    r - qlen, hexstr(buf + qlen, (size_t)(r - qlen)));
		errno = 0;
		r2 = res_nopt(&st, qlen, buf, qlen + 5, 4096);
		printf("E06b r=%d errno=%d\n", r2, errno);
		{
			unsigned char rd[4] = { 'n', 's', 'i', 'd' };
			int r3;

			r3 = res_nopt_rdata(&st, r, buf, sizeof(buf),
			    buf + qlen + 11, 3, 4, rd);
			printf("E06c r=%d hex=%s\n", r3,
			    hexstr(buf + r, (size_t)(r3 - r)));
		}
		res_ndestroy(&st);
		break;
	case 7:		/* EDNS query actually sent over UDP */
	{
		unsigned char got[1024];
		int sl, gl;

		if (start_srv2(24) != 0) { printf("E07 setup-fail\n"); return; }
		res_ninit(&st);
		setup_state(&st);
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		memcpy(buf, q, (size_t)qlen);
		sl = res_nopt(&st, qlen, buf, sizeof(buf), 1232);
		errno = 0;
		r = res_nsend(&st, buf, sl, ans, sizeof(ans));
		e = errno;
		stop_srv2(summary, sizeof(summary));
		gl = cap_first('U', got, sizeof(got));
		if (gl >= 2) got[0] = got[1] = 0;
		if (sl >= 2) buf[0] = buf[1] = 0;
		printf("E07 r=%d errno=%d sent=%d got=%d same=%d "
		    "arcount=%d\n", r, e, sl, gl,
		    gl == sl && memcmp(got, buf, (size_t)sl) == 0,
		    gl >= 12 ? ns_get16(got + 10) : -1);
		res_ndestroy(&st);
		break;
	}
	default:
		break;
	}
}

static void
probe_edns(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "E";
		forked(case_edns);
	}
}

/* ------------------------------------------------------------------ */
/* A: dn_comp/dn_expand/dn_skipname edges and name validation limits.  */

static void
case_dnedge(void)
{
	unsigned char m[512], o[512];
	char buf[256];
	int r;

	memset(m, 0, sizeof(m));
	memset(o, 0, sizeof(o));
	switch (cur_id) {
	case 1:		/* dn_comp compression table across two names */
	{
		unsigned char *dnptrs[8];
		int r2;

		memset(dnptrs, 0, sizeof(dnptrs));
		dnptrs[0] = o;
		r = dn_comp("www.example.com", o, (int)sizeof(o),
		    dnptrs, dnptrs + 8);
		r2 = dn_comp("ftp.example.com", o + r, (int)sizeof(o) - r,
		    dnptrs, dnptrs + 8);
		printf("A01 r=%d r2=%d hex=%s\n", r, r2,
		    hexstr(o, (size_t)(r + r2)));
		break;
	}
	case 2:		/* dn_expand: self loop, forward ptr, overrun, bad label */
		m[0] = 0xc0; m[1] = 0x00;
		errno = 0;
		r = dn_expand(m, m + 64, m, buf, sizeof(buf));
		printf("A02 loop r=%d errno=%d", r, errno);
		memset(m, 0, 64);
		m[0] = 0xc0; m[1] = 0x20;
		m[32] = 3; memcpy(m + 33, "www", 3); m[36] = 0;
		errno = 0;
		r = dn_expand(m, m + 64, m, buf, sizeof(buf));
		printf(" fwd r=%d errno=%d buf=[%s]", r, errno, buf);
		m[0] = 0xc0; m[1] = 0xff;
		errno = 0;
		r = dn_expand(m, m + 64, m, buf, sizeof(buf));
		printf(" oor r=%d errno=%d", r, errno);
		memset(m, 0, 64);
		m[0] = 64; m[1] = 'a';
		errno = 0;
		r = dn_expand(m, m + 64, m, buf, sizeof(buf));
		printf(" lb64 r=%d errno=%d\n", r, errno);
		break;
	case 3:		/* dn_skipname edges */
		m[0] = 0;
		printf("A03 root=%d", dn_skipname(m, m + 64));
		memset(m, 0, 64);
		m[0] = 3; memcpy(m + 1, "www", 3); m[4] = 0;
		printf(" name=%d", dn_skipname(m, m + 64));
		memset(m, 0, 64);
		m[0] = 0xc0; m[1] = 0x04;
		printf(" ptr=%d", dn_skipname(m, m + 64));
		m[0] = 0xc0; m[1] = 0xff;
		printf(" oor=%d", dn_skipname(m, m + 64));
		memset(m, 0, 64);
		m[0] = 3; memcpy(m + 1, "ww", 2);
		printf(" trunc=%d", dn_skipname(m, m + 3));
		printf(" exact=%d\n", dn_skipname(m, m));
		break;
	case 4:		/* res_hnok label/total length corners */
	{
		static char l63[64], l64[65], t[300];
		int i, j;

		memset(l63, 'a', 63); l63[63] = '\0';
		memset(l64, 'a', 64); l64[64] = '\0';
		j = 0;
		for (i = 0; i < 4; i++) {
			memset(t + j, 'a', 63);
			j += 63;
			t[j++] = '.';
		}
		t[j - 1] = '\0';		/* 255 chars */
		printf("A04 l63=%d l64=%d t255=%d", res_hnok(l63),
		    res_hnok(l64), res_hnok(t));
		t[j - 1] = '.';
		t[j++] = 'a';
		t[j] = '\0';		/* 257 chars */
		printf(" t257=%d\n", res_hnok(t));
		break;
	}
	case 5:		/* res_hnok/res_ownok boundary chars */
	{
		static const char *vals[] = {
			"*", "*.", "*.a", "a.*", "-", "a-.", "-a", "a--b",
			"a\\", "\\a", "a\\b", "a b", "a\tb", "~"
		};
		char acc[1024];
		size_t i2, o2 = 0;

		acc[0] = '\0';
		for (i2 = 0; i2 < sizeof(vals) / sizeof(vals[0]); i2++)
			o2 += (size_t)snprintf(acc + o2, sizeof(acc) - o2,
			    "[%s]=%d/%d ", vals[i2], res_hnok(vals[i2]),
			    res_ownok(vals[i2]));
		printf("A05 %s\n", acc);
		break;
	}
	case 6:		/* res_mailok/res_dnok edges */
	{
		static const char *vals[] = {
			"@", "a@b", "a@", "@b", "a.b@c", "a b", "\\.",
			"a\\@b", "a\\ b", ".", "a."
		};
		char acc[1024];
		size_t i2, o2 = 0;

		acc[0] = '\0';
		for (i2 = 0; i2 < sizeof(vals) / sizeof(vals[0]); i2++)
			o2 += (size_t)snprintf(acc + o2, sizeof(acc) - o2,
			    "[%s]=%d/%d ", vals[i2], res_mailok(vals[i2]),
			    res_dnok(vals[i2]));
		printf("A06 %s\n", acc);
		break;
	}
	default:
		break;
	}
}

static void
probe_dnedge(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "A";
		forked(case_dnedge);
	}
}

/* ------------------------------------------------------------------ */
/* C: ns_initparse/ns_skiprr/ns_parserr/ns_parserr2 edges.            */

static int
build_richmsg(unsigned char *m)
{
	HEADER *h = (HEADER *)m;
	unsigned char *p = m + 12;

	memset(m, 0, 128);
	h->id = htons(0xbeef);
	h->qr = 1; h->aa = 1; h->rd = 1; h->ra = 1;
	h->rcode = ns_r_nxdomain;
	h->qdcount = htons(1); h->ancount = htons(2);
	h->nscount = htons(1); h->arcount = htons(1);
	*p++ = 3; memcpy(p, "www", 3); p += 3;
	*p++ = 7; memcpy(p, "example", 7); p += 7;
	*p++ = 3; memcpy(p, "com", 3); p += 3; *p++ = 0;
	ns_put16(T_A, p); p += 2; ns_put16(C_IN, p); p += 2;
	*p++ = 0xc0; *p++ = 12;		/* an1 www.example.com A */
	ns_put16(T_A, p); p += 2; ns_put16(C_IN, p); p += 2;
	ns_put32(300, p); p += 4; ns_put16(4, p); p += 2;
	*p++ = 192; *p++ = 0; *p++ = 2; *p++ = 9;
	*p++ = 0xc0; *p++ = 12;		/* an2 CNAME example.com */
	ns_put16(T_CNAME, p); p += 2; ns_put16(C_IN, p); p += 2;
	ns_put32(60, p); p += 4; ns_put16(2, p); p += 2;
	*p++ = 0xc0; *p++ = 16;
	*p++ = 0xc0; *p++ = 12;		/* ns1 NS www.example.com */
	ns_put16(T_NS, p); p += 2; ns_put16(C_IN, p); p += 2;
	ns_put32(3600, p); p += 4; ns_put16(2, p); p += 2;
	*p++ = 0xc0; *p++ = 12;
	*p++ = 0;			/* ar OPT 4096 */
	ns_put16(T_OPT, p); p += 2; ns_put16(4096, p); p += 2;
	ns_put32(0, p); p += 4; ns_put16(0, p); p += 2;
	return (int)(p - m);
}

static void
case_nsmsg(void)
{
	unsigned char m[256], bad[256];
	ns_msg h;
	ns_rr rr;
	ns_rr2 rr2;
	int len, r, i;

	len = build_richmsg(m);
	switch (cur_id) {
	case 1:		/* initparse: valid, short, counts too big */
		errno = 0;
		r = ns_initparse(m, len, &h);
		printf("C01 r=%d errno=%d id=%d size=%d counts=%d/%d/%d/%d",
		    r, errno, ns_msg_id(h), (int)ns_msg_size(h),
		    ns_msg_count(h, ns_s_qd), ns_msg_count(h, ns_s_an),
		    ns_msg_count(h, ns_s_ns), ns_msg_count(h, ns_s_ar));
		errno = 0;
		r = ns_initparse(m, 11, &h);
		printf(" short=%d/%d", r, errno);
		memcpy(bad, m, 64);
		((HEADER *)bad)->ancount = htons(9);
		errno = 0;
		r = ns_initparse(bad, 64, &h);
		printf(" big=%d/%d\n", r, errno);
		break;
	case 2:		/* skiprr: count 0/1/negative/beyond, bad section */
		ns_initparse(m, len, &h);
		printf("C02 c0=%d", ns_skiprr(ns_msg_base(h), ns_msg_end(h),
		    ns_s_qd, 0));
		printf(" c1=%d", ns_skiprr(ns_msg_base(h), ns_msg_end(h),
		    ns_s_qd, 1));
		printf(" cneg=%d", ns_skiprr(ns_msg_base(h), ns_msg_end(h),
		    ns_s_qd, -1));
		printf(" cbig=%d", ns_skiprr(ns_msg_base(h), ns_msg_end(h),
		    ns_s_an, 99));
		printf(" badsect=%d", ns_skiprr(ns_msg_base(h),
		    ns_msg_end(h), (ns_sect)99, 1));
		printf(" short=%d\n", ns_skiprr(ns_msg_base(h),
		    ns_msg_base(h) + 5, ns_s_qd, 1));
		break;
	case 3:		/* parserr: sections, -1 sequence, out of range */
		ns_initparse(m, len, &h);
		for (i = 0; i < 3; i++) {
			int sect = (i == 0) ? ns_s_qd : (i == 1) ?
			    ns_s_an : ns_s_ns;
			int num = (i == 1) ? -1 : 0;

			errno = 0;
			r = ns_parserr(&h, (ns_sect)sect, num, &rr);
			printf("C03 %d r=%d errno=%d name=[%s] t=%d c=%d "
			    "ttl=%u rdl=%d rd=%s\n", i, r, errno,
			    ns_rr_name(rr), ns_rr_type(rr),
			    ns_rr_class(rr), ns_rr_ttl(rr),
			    ns_rr_rdlen(rr),
			    hexstr(ns_rr_rdata(rr), ns_rr_rdlen(rr)));
		}
		ns_initparse(m, len, &h);
		ns_parserr(&h, ns_s_an, 0, &rr);
		errno = 0;
		r = ns_parserr(&h, ns_s_an, -1, &rr);
		printf("C03 seq r=%d name=[%s]\n", r, ns_rr_name(rr));
		errno = 0;
		r = ns_parserr(&h, ns_s_an, 99, &rr);
		printf("C03 big r=%d errno=%d", r, errno);
		errno = 0;
		r = ns_parserr(&h, (ns_sect)99, 0, &rr);
		printf(" badsect r=%d errno=%d\n", r, errno);
		break;
	case 4:		/* parserr2: an0, an1, ar OPT */
		ns_initparse(m, len, &h);
		for (i = 0; i < 3; i++) {
			int sect = (i < 2) ? ns_s_an : ns_s_ar;

			errno = 0;
			memset(&rr2, 0, sizeof(rr2));
			r = ns_parserr2(&h, (ns_sect)sect, i < 2 ? i : 0,
			    &rr2);
			printf("C04 %d r=%d errno=%d nlen=%zu nhex=%s "
			    "t=%d c=%d ttl=%u rdl=%d rd=%s\n", i, r,
			    errno, ns_rr_nnamel(rr2),
			    hexstr(ns_rr_nname(rr2), ns_rr_nnamel(rr2)),
			    ns_rr_type(rr2), ns_rr_class(rr2),
			    ns_rr_ttl(rr2), ns_rr_rdlen(rr2),
			    hexstr(ns_rr_rdata(rr2), ns_rr_rdlen(rr2)));
		}
		break;
	case 5:		/* getflag for every flag */
	{
		static const int fl[] = { ns_f_qr, ns_f_opcode, ns_f_aa,
		    ns_f_tc, ns_f_rd, ns_f_ra, ns_f_z, ns_f_ad, ns_f_cd,
		    ns_f_rcode };

		ns_initparse(m, len, &h);
		printf("C05");
		for (i = 0; i < 10; i++)
			printf(" %d", ns_msg_getflag(h, fl[i]));
		printf("\n");
		break;
	}
	case 6:		/* truncated/overcount messages, parserr2 -1 sequence */
		memcpy(bad, m, (size_t)(len - 1));
		errno = 0;
		r = ns_initparse(bad, len - 1, &h);
		printf("C06 trunc=%d errno=%d", r, errno);
		memcpy(bad, m, (size_t)len);
		((HEADER *)bad)->arcount = htons(9);
		errno = 0;
		r = ns_initparse(bad, len, &h);
		printf(" ar9=%d errno=%d", r, errno);
		ns_initparse(m, len, &h);
		ns_parserr2(&h, ns_s_an, 0, &rr2);
		r = ns_parserr2(&h, ns_s_an, -1, &rr2);
		printf(" seq=%d t=%d\n", r, ns_rr_type(rr2));
		break;
	default:
		break;
	}
}

static void
probe_nsmsg(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "C";
		forked(case_nsmsg);
	}
}

/* ------------------------------------------------------------------ */
/* D: TTL and date parsing edges.                                      */

static void
case_ttldate(void)
{
	char buf[64];
	u_long v;
	int r, e, i;

	switch (cur_id) {
	case 1:		/* ns_parse_ttl sweep */
	{
		static const char *vals[] = {
			"0", "1s", "1m", "1h", "1d", "1w", "1h60m",
			"1m60s", "1w2d3h4m5s", " 1h", "1h ", "1H", "-1",
			"+1", "1x", "", "4294967295", "4294967296",
			"4967296w", "99999999999999999999", "1h2", "1s2h"
		};

		printf("D01");
		for (i = 0; i < (int)(sizeof(vals) / sizeof(vals[0])); i++) {
			v = 12345;
			r = ns_parse_ttl(vals[i], &v);
			printf(" [%s]=%d:%lu", vals[i], r, v);
		}
		printf("\n");
		break;
	}
	case 2:		/* ns_format_ttl boundaries */
	{
		static const u_long vals[] = { 0, 1, 59, 60, 61, 3599,
		    3600, 3601, 86399, 86400, 86401, 604799, 604800,
		    604801, 4294967295UL };

		printf("D02");
		for (i = 0; i < (int)(sizeof(vals) / sizeof(vals[0])); i++) {
			r = ns_format_ttl(vals[i], buf, sizeof(buf));
			printf(" %lu=%d:[%s]", vals[i], r, buf);
		}
		printf("\n");
		break;
	}
	case 3:		/* ns_datetosecs valid */
	{
		static const char *vals[] = {
			"19700101000000", "20000229000000", "20040229120000",
			"20380119031407", "21000101000000"
		};

		printf("D03");
		for (i = 0; i < (int)(sizeof(vals) / sizeof(vals[0])); i++) {
			e = -1;
			v = ns_datetosecs(vals[i], &e);
			printf(" [%s]=%lu/%d", vals[i], v, e);
		}
		printf("\n");
		break;
	}
	case 4:		/* ns_datetosecs invalid */
	{
		static const char *vals[] = {
			"19000229000000", "21000229000000", "20261301000000",
			"20261201000000", "20260100000000", "20260132000000",
			"20260124000000", "20260101600000", "20260101006000",
			"20260101000060", "2026010100006", "x", "2026"
		};

		printf("D04");
		for (i = 0; i < (int)(sizeof(vals) / sizeof(vals[0])); i++) {
			e = -1;
			v = ns_datetosecs(vals[i], &e);
			printf(" [%s]=%lu/%d", vals[i], v, e);
		}
		printf("\n");
		break;
	}
	default:
		break;
	}
}

static void
probe_ttldate(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "D";
		forked(case_ttldate);
	}
}

/* ------------------------------------------------------------------ */
/* F: res_setservers/res_getservers semantics beyond the basic roundtrip. */

static void
show_server(const union res_sockaddr_union *u)
{
	char ab[64] = "-";
	int fam = u->sin.sin_family;

	if (fam == AF_INET)
		inet_ntop(AF_INET, &u->sin.sin_addr, ab, sizeof(ab));
	else if (fam == AF_INET6)
		inet_ntop(AF_INET6, &u->sin6.sin6_addr, ab, sizeof(ab));
	printf(" %d/%d/%s", fam, ntohs(u->sin.sin_port), ab);
}

static void
case_srvset(void)
{
	struct __res_state st;
	union res_sockaddr_union u[5], got[6];
	int n, i;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	memset(u, 0, sizeof(u));
	for (i = 0; i < 5; i++) {
		u[i].sin.sin_family = AF_INET;
		u[i].sin.sin_port = htons((uint16_t)(i + 1));
		u[i].sin.sin_addr.s_addr = htonl(0x7f000001 + (uint32_t)i);
	}
	switch (cur_id) {
	case 1:		/* more than MAXNS */
		res_setservers(&st, u, 5);
		memset(got, 0, sizeof(got));
		n = res_getservers(&st, got, 6);
		printf("F01 n=%d", n);
		for (i = 0; i < 3; i++) show_server(&got[i]);
		printf("\n");
		break;
	case 2:		/* getservers count arguments */
		res_setservers(&st, u, 2);
		memset(got, 0, sizeof(got));
		printf("F02 zero=%d null=%d", res_getservers(&st, got, 0),
		    res_getservers(&st, NULL, 0));
		memset(got, 0, sizeof(got));
		n = res_getservers(&st, got, 1);
		printf(" one=%d addr0=", n);
		show_server(&got[0]);
		printf(" neg=%d\n", res_getservers(&st, got, -1));
		break;
	case 3:		/* negative set count */
		res_setservers(&st, u, -1);
		printf("F03 n=%d\n", res_getservers(&st, got, 6));
		break;
	case 4:		/* mixed families incl. an unsupported one */
		memset(u, 0, sizeof(u));
		u[0].sin.sin_family = AF_INET;
		u[0].sin.sin_port = htons(53);
		u[0].sin.sin_addr.s_addr = htonl(0x7f000001);
		u[1].sin.sin_family = AF_UNIX;
		u[2].sin6.sin6_family = AF_INET6;
		u[2].sin6.sin6_port = htons(5353);
		u[2].sin6.sin6_addr.s6_addr[15] = 1;
		u[2].sin6.sin6_scope_id = 7;
		res_setservers(&st, u, 3);
		memset(got, 0, sizeof(got));
		n = res_getservers(&st, got, 6);
		printf("F04 n=%d", n);
		for (i = 0; i < n; i++) show_server(&got[i]);
		printf(" scope=%u\n", got[1].sin6.sin6_scope_id);
		break;
	default:
		break;
	}
	res_ndestroy(&st);
}

static void
probe_srvset(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "F";
		forked(case_srvset);
	}
}

/* ------------------------------------------------------------------ */
/* I: EDNS OPT option data handling (res_nopt_rdata).                  */

static void
case_ednsopt(void)
{
	struct __res_state st;
	unsigned char q[1024], buf[1024], rd[8];
	int qlen, r, r2, r3;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
	    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
	memcpy(buf, q, (size_t)qlen);
	switch (cur_id) {
	case 1:		/* one option, RDLEN updated */
		r = res_nopt(&st, qlen, buf, sizeof(buf), 512);
		rd[0] = 'h'; rd[1] = 'e'; rd[2] = 'l'; rd[3] = 'l';
		rd[4] = 'o';
		r2 = res_nopt_rdata(&st, r, buf, sizeof(buf), buf + r,
		    65001, 5, rd);
		printf("I01 nopt=%d r=%d ar=%d opt=%s rdlen=%d\n", r, r2,
		    ntohs(((HEADER *)buf)->arcount),
		    hexstr(buf + r - 11, 11), ns_get16(buf + r - 2));
		break;
	case 2:		/* two options accumulate */
		r = res_nopt(&st, qlen, buf, sizeof(buf), 1232);
		rd[0] = 'n'; rd[1] = 's'; rd[2] = 'i'; rd[3] = 'd';
		r2 = res_nopt_rdata(&st, r, buf, sizeof(buf), buf + r,
		    3, 4, rd);
		r3 = res_nopt_rdata(&st, r2, buf, sizeof(buf), buf + r,
		    65002, 0, rd);
		printf("I02 r3=%d rdlen=%d opt=%s\n", r3,
		    ns_get16(buf + r - 2), hexstr(buf + r, (size_t)(r3 - r)));
		break;
	case 3:		/* bad rdata/data/buflen pointers */
		r = res_nopt(&st, qlen, buf, sizeof(buf), 512);
		printf("I03 before=%d", res_nopt_rdata(&st, r, buf,
		    sizeof(buf), buf, 1, 1, rd));
		printf(" end=%d", res_nopt_rdata(&st, r, buf, sizeof(buf),
		    buf + sizeof(buf), 1, 1, rd));
		printf(" small=%d", res_nopt_rdata(&st, r, buf, r + 2,
		    buf + r, 1, 8, rd));
		printf(" nopt=%d\n", res_nopt(&st, qlen, buf, qlen + 5, 512));
		break;
	case 4:		/* a second res_nopt appends a second OPT RR */
		r = res_nopt(&st, qlen, buf, sizeof(buf), 512);
		r2 = res_nopt(&st, r, buf, sizeof(buf), 4096);
		printf("I04 r=%d r2=%d ar=%d tail=%s\n", r, r2,
		    ntohs(((HEADER *)buf)->arcount),
		    hexstr(buf + r, (size_t)(r2 - r)));
		break;
	case 5:		/* RES_USE_DNSSEC sets the DO flag */
		st.options |= RES_USE_DNSSEC;
		r = res_nopt(&st, qlen, buf, sizeof(buf), 512);
		printf("I05 r=%d opt=%s\n", r, hexstr(buf + r - 11, 11));
		break;
	default:
		break;
	}
	res_ndestroy(&st);
}

static void
probe_ednsopt(void)
{
	int i;

	for (i = 1; i <= 5; i++) {
		cur_id = i;
		fork_label = "I";
		forked(case_ednsopt);
	}
}

/* ------------------------------------------------------------------ */
/* J: UDP retry/timeout matrix; the server answers only after srv_k    */
/*    queries and encodes its query count in the A record address.    */

static void
case_retry(void)
{
	struct __res_state st;
	unsigned char qbuf[1024], ans[2048];
	char trace[4096], addr[64] = "-";
	int qlen, r, e;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:		/* retry=2, answer on the 2nd query */
	case 2:		/* retry=2, never answer */
	case 3:		/* retry=3, answer on the 3rd query */
	case 4:		/* retry=0: no query at all */
	case 5:		/* retrans=0, never answer */
	case 8:		/* control: answer on the 1st query */
		srv_k = (cur_id == 1) ? 1 : (cur_id == 3) ? 2 :
		    (cur_id == 8) ? 0 : 99;
		if (start_server(10) != 0) {
			printf("J%02d setup-fail\n", cur_id);
			return;
		}
		res_ninit(&st);
		setup_state(&st);
		st.retry = (cur_id == 3) ? 3 : (cur_id == 4) ? 0 : 2;
		st.retrans = (cur_id == 5) ? 0 : 1;
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		if (cur_id == 5) usleep(200000);	/* retrans=0 returns at once; let the server drain */
		stop_server(trace, sizeof(trace));
		printf("J%02d r=%d errno=%d addr=%s trace=[%s]\n",
		    cur_id, r, e, addr, trace);
		res_ndestroy(&st);
		break;
	case 6:		/* RES_USEVC with no TCP listener */
		if (start_server(4) != 0) {
			printf("J06 setup-fail\n");
			return;
		}
		res_ninit(&st);
		setup_state(&st);
		st.options |= RES_USEVC;
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("J06 r=%d errno=%d trace=[%s]\n", r, e, trace);
		res_ndestroy(&st);
		break;
	case 7:		/* every reply has the wrong id */
		if (start_server(11) != 0) {
			printf("J07 setup-fail\n");
			return;
		}
		res_ninit(&st);
		setup_state(&st);
		st.retry = 2;
		st.retrans = 1;
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
		errno = 0;
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("J07 r=%d errno=%d trace=[%s]\n", r, e, trace);
		res_ndestroy(&st);
		break;
	default:
		break;
	}
}

static void
probe_retry(void)
{
	int i;

	for (i = 1; i <= 8; i++) {
		cur_id = i;
		fork_label = "J";
		forked(case_retry);
	}
}

/* ------------------------------------------------------------------ */
/* L: res_hostalias alias-file edges.                                  */

static void
case_alias(void)
{
	char path[] = "/tmp/c235aliasXXXXXX";
	char big[400], line[512], buf[300];
	const char *cp;
	struct __res_state st;
	int fd, i;

	memset(&st, 0, sizeof(st));
	fd = mkstemp(path);
	switch (cur_id) {
	case 1:		/* duplicate alias: first line wins */
		snprintf(line, sizeof(line),
		    "dup first.example.com\ndup second.example.com\n");
		break;
	case 2:		/* last line without a trailing newline */
		snprintf(line, sizeof(line), "eofalias www.example.com");
		break;
	case 3:		/* alias line with no value */
		snprintf(line, sizeof(line), "novalue\nother x.example.com\n");
		break;
	case 4:		/* leading whitespace and tab separator */
		snprintf(line, sizeof(line), "  lead a.example.com\n"
		    "tabalias\tb.example.com\n");
		break;
	case 5:		/* over-long value is truncated to siz-1 */
		for (i = 0; i < 399; i++) big[i] = 'a' + (i % 26);
		big[399] = '\0';
		snprintf(line, sizeof(line), "longalias %s\n", big);
		break;
	default:
		line[0] = '\0';
		break;
	}
	(void)!write(fd, line, strlen(line));
	close(fd);
	setenv("HOSTALIASES", path, 1);
	switch (cur_id) {
	case 1:
		cp = res_hostalias(&st, "dup", buf, sizeof(buf));
		printf("L01 [%s]\n", cp != NULL ? buf : "null");
		break;
	case 2:
		cp = res_hostalias(&st, "eofalias", buf, sizeof(buf));
		printf("L02 [%s]\n", cp != NULL ? buf : "null");
		break;
	case 3:
		cp = res_hostalias(&st, "novalue", buf, sizeof(buf));
		printf("L03 novalue=[%s]", cp != NULL ? buf : "null");
		cp = res_hostalias(&st, "other", buf, sizeof(buf));
		printf(" other=[%s]\n", cp != NULL ? buf : "null");
		break;
	case 4:
		cp = res_hostalias(&st, "lead", buf, sizeof(buf));
		printf("L04 lead=[%s]", cp != NULL ? buf : "null");
		cp = res_hostalias(&st, "tabalias", buf, sizeof(buf));
		printf(" tab=[%s]\n", cp != NULL ? buf : "null");
		break;
	case 5:
		memset(buf, 0, sizeof(buf));
		cp = res_hostalias(&st, "longalias", buf, sizeof(buf));
		printf("L05 hit=%d len=%zu first=%c last=%c\n", cp != NULL,
		    strlen(buf), buf[0], buf[strlen(buf) - 1]);
		break;
	default:
		break;
	}
	unlink(path);
	unsetenv("HOSTALIASES");
}

static void
probe_alias(void)
{
	int i;

	for (i = 1; i <= 5; i++) {
		cur_id = i;
		fork_label = "L";
		forked(case_alias);
	}
}

/* ------------------------------------------------------------------ */
/* M: res_nquerydomain name/domain combinations.                       */

static void
case_qdomain(void)
{
	struct __res_state st;
	unsigned char ans[2048];
	char trace[4096], name[300], dom[120];
	const char *nm = "www", *dm = "example.test";
	int r, e, net = 0;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:
		net = 1;
		break;
	case 2:
		net = 1; nm = "www.example.test."; dm = NULL;
		break;
	case 3:
		net = 1; dm = "";
		break;
	case 4:
		net = 1; dm = ".";
		break;
	case 5:		/* too-long name (NULL domain) */
		memset(name, 'a', 299);
		name[299] = '\0';
		nm = name; dm = NULL;
		break;
	case 6:		/* trailing dot in name, domain appended */
		net = 1; nm = "www."; dm = "example.test";
		break;
	case 7:		/* too-long name + domain */
		memset(name, 'a', 200);
		name[200] = '\0';
		memset(dom, 'b', 100);
		dom[100] = '\0';
		nm = name; dm = dom;
		break;
	default:
		break;
	}
	if (net) {
		if (start_server(0) != 0) {
			printf("M%02d setup-fail\n", cur_id);
			return;
		}
		res_ninit(&st);
		setup_state(&st);
	}
	errno = 0;
	r = res_nquerydomain(&st, nm, dm, ns_c_in, ns_t_a, ans, sizeof(ans));
	e = errno;
	if (net) {
		stop_server(trace, sizeof(trace));
		printf("M%02d r=%d errno=%d h=%d trace=[%s]\n", cur_id, r,
		    e, st.res_h_errno, trace);
	} else {
		printf("M%02d r=%d errno=%d h=%d\n", cur_id, r, e,
		    st.res_h_errno);
	}
	if (net) res_ndestroy(&st);
}

static void
probe_qdomain(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "M";
		forked(case_qdomain);
	}
}

/* ------------------------------------------------------------------ */

/* Documented xl patterns: see Docs/compat/libresolv.md. */
static void
xl_norm(char *s)
{
	char *p = strstr(s, "bit=[");

	if (p != NULL) {
		char *c = p + 5;
		char *e = strchr(c, ']');

		if (e != NULL) {
			memmove(c + 1, e, strlen(e) + 1);
			*c = '*';
		}
	}
	p = strstr(s, "nsc=");
	if (p != NULL) {
		char *c = p + 4;
		char *e = c;

		while (*e >= '0' && *e <= '9') e++;
		memmove(c + 1, e, strlen(e) + 1);
		*c = '*';
	}
}

static void
xl_norm_num(char *s, const char *key)
{
	size_t kl = strlen(key);
	char *p = s;

	while ((p = strstr(p, key)) != NULL) {
		char *c = p + kl, *e = c;

		if (*e == '+' || *e == '-') e++;
		while (*e >= '0' && *e <= '9') e++;
		if (e != c) {
			memmove(c + 1, e, strlen(e) + 1);
			*c = '*';
		}
		p = c + 1;
	}
}

static void
xl_norm_field(char *s, const char *key)
{
	size_t kl = strlen(key);
	char *p = strstr(s, key);
	char *c, *e;

	if (p == NULL) return;
	c = p + kl;
	e = strchr(c, ']');
	if (e == NULL) return;
	memmove(c + 1, e, strlen(e) + 1);
	*c = '*';
}

static int
xl_line(const char *golden, const char *guest)
{
	int id = 0;
	char *g;

	if (strncmp(golden, "R904 ", 5) == 0) {
		/* R904: bs= is the X01-X03 bsuffix family (deprecated
		 * bitstring suffix: the image keeps its ip6.arpa default
		 * and still honors bitstring: in RES_OPTIONS); nib= and
		 * nib2= must match exactly. */
		char *gg = strdup(golden);
		int eq;

		g = strdup(guest);
		if (g == NULL || gg == NULL) {
			free(g);
			free(gg);
			return 0;
		}
		xl_norm_field(gg, "bs=[");
		xl_norm_field(g, "bs=[");
		eq = strcmp(gg, g) == 0;
		free(g);
		free(gg);
		return eq;
	}
	if (sscanf(golden, "X%d", &id) == 1 && id >= 1 && id <= 3) {
		/* X01-X03: bitstring suffix default and nscount depend
		 * on the image resolver config (C224 O02/O11 family);
		 * normalize both sides, everything else must match. */
		char *gg = strdup(golden);
		int eq;

		g = strdup(guest);
		if (g == NULL || gg == NULL) {
			free(g);
			free(gg);
			return 0;
		}
		xl_norm(gg);
		xl_norm(g);
		eq = strcmp(gg, g) == 0;
		free(g);
		free(gg);
		return eq;
	}
	if (sscanf(golden, "X%d", &id) == 1 && id == 9) {
		/* X09: the host libresolv binds dns_configuration_copy
		 * directly, so the probe's interposer is visible to
		 * dlsym but never called there; on the image the source
		 * dlsyms it. Normalize which code path ran. */
		static const char *keys[] = { "used=", NULL };
		char *gg = strdup(golden);
		int eq, i;

		g = strdup(guest);
		if (g == NULL || gg == NULL) {
			free(g);
			free(gg);
			return 0;
		}
		for (i = 0; keys[i] != NULL; i++) {
			xl_norm_num(gg, keys[i]);
			xl_norm_num(g, keys[i]);
		}
		eq = strcmp(gg, g) == 0;
		free(g);
		free(gg);
		return eq;
	}
	if (sscanf(golden, "X%d", &id) == 1 && (id == 4 || id == 5)) {
		/* X04/X05: host res_init takes the dnsinfo path
		 * (res_init.c:1204 reads RES_RETRY*); the image's
		 * res_init falls back to resolv.conf when dnsinfo is
		 * absent. Normalize the config-derived fields. */
		static const char *keys[] = { "dretry=", "dretrans=",
		    "bnsc=", "nsc=", "retry=", "ok=", NULL };
		char *gg = strdup(golden);
		int eq, i;

		g = strdup(guest);
		if (g == NULL || gg == NULL) {
			free(g);
			free(gg);
			return 0;
		}
		for (i = 0; keys[i] != NULL; i++) {
			xl_norm_num(gg, keys[i]);
			xl_norm_num(g, keys[i]);
		}
		eq = strcmp(gg, g) == 0;
		free(g);
		free(gg);
		return eq;
	}
	return 0;
}

/* ------------------------------------------------------------------ */
/* Z: resolver-config file parsing through dns_open (dns.c).          */

static int
zconf_write(char *path, size_t pathsz, const char *text)
{
	char tmpl[] = "/tmp/c247resolvXXXXXX";
	int fd;

	snprintf(path, pathsz, "%s", tmpl);
	fd = mkstemp(path);
	if (fd < 0) return -1;
	(void)!write(fd, text, strlen(text));
	close(fd);
	return 0;
}

static void
zconf_search(const char *tag, dns_handle_t h)
{
	const char *d[7];
	int i, n = (int)dns_search_list_count(h);

	for (i = 0; i < 7; i++) {
		d[i] = dns_search_list_domain(h, (uint32_t)i);
		if (d[i] == NULL) d[i] = "null";
	}
	printf("%s n=%d d0=[%s] d1=[%s] d2=[%s] d3=[%s] d4=[%s] "
	    "d5=[%s] d6=[%s]\n", tag, n, d[0], d[1], d[2], d[3], d[4],
	    d[5], d[6]);
}

static void
zconf_servers(const char *tag, dns_handle_t h)
{
	server_list_count_fn cf = (server_list_count_fn)dlsym(
	    RTLD_DEFAULT, "dns_server_list_count");
	server_list_address_fn af = (server_list_address_fn)dlsym(
	    RTLD_DEFAULT, "dns_server_list_address");
	char acc[512], one[96];
	int i, n;

	if (cf == NULL || af == NULL) {
		printf("%s nosym\n", tag);
		return;
	}
	n = (int)cf(h);
	acc[0] = '\0';
	for (i = 0; i < n; i++) {
		struct sockaddr *sa = af(h, (uint32_t)i);

		if (sa == NULL) {
			snprintf(one, sizeof(one), " %d:null", i);
		} else if (sa->sa_family == AF_INET) {
			struct sockaddr_in *s = (struct sockaddr_in *)sa;

			snprintf(one, sizeof(one), " %d:4/%s/%d", i,
			    inet_ntoa(s->sin_addr), ntohs(s->sin_port));
		} else if (sa->sa_family == AF_INET6) {
			struct sockaddr_in6 *s = (struct sockaddr_in6 *)sa;
			char a6[64];

			inet_ntop(AF_INET6, &s->sin6_addr, a6, sizeof(a6));
			snprintf(one, sizeof(one), " %d:6/%s/%d/%u", i,
			    a6, ntohs(s->sin6_port),
			    (unsigned)s->sin6_scope_id);
		} else {
			snprintf(one, sizeof(one), " %d:fam%d", i,
			    sa->sa_family);
		}
		strlcat(acc, one, sizeof(acc));
		free(sa);
	}
	printf("%s n=%d%s\n", tag, n, acc);
}

static void
case_conf(void)
{
	char path[64], text[256], trace[4096];
	dns_handle_t h;
	struct sockaddr from;
	uint32_t fromlen;
	char buf[2048];
	int32_t r;

	switch (cur_id) {
	case 1:		/* domain directive: name only, no search list */
		if (zconf_write(path, sizeof(path),
		    "port 5305\nnameserver 127.0.0.1\n"
		    "domain example.test\n") != 0) {
			printf("Z01 conf-fail\n");
			return;
		}
		h = dns_open(path);
		zconf_search("Z01", h);
		zconf_servers("Z01s", h);
		dns_free(h);
		unlink(path);
		break;
	case 2:		/* six search lines fill dnsrch exactly */
		if (zconf_write(path, sizeof(path),
		    "search a.example\nsearch b.example\n"
		    "search c.example\nsearch d.example\n"
		    "search e.example\nsearch f.example\n") != 0) {
			printf("Z02 conf-fail\n");
			return;
		}
		h = dns_open(path);
		zconf_search("Z02", h);
		dns_free(h);
		unlink(path);
		break;
	case 3:		/* one search line takes only the first word */
		if (zconf_write(path, sizeof(path),
		    "search one.example two.example three.example\n") != 0) {
			printf("Z03 conf-fail\n");
			return;
		}
		h = dns_open(path);
		zconf_search("Z03", h);
		dns_free(h);
		unlink(path);
		break;
	case 4:		/* comments, blank lines, leading blanks */
		if (zconf_write(path, sizeof(path),
		    "# search nope.example\n; nameserver 127.0.0.1\n\n"
		    "   \t\n  search real.example\n") != 0) {
			printf("Z04 conf-fail\n");
			return;
		}
		h = dns_open(path);
		zconf_search("Z04", h);
		zconf_servers("Z04s", h);
		dns_free(h);
		unlink(path);
		break;
	case 5:		/* port before/after nameserver */
		if (zconf_write(path, sizeof(path),
		    "nameserver 127.0.0.1\nport 5308\n") != 0) {
			printf("Z05 conf-fail\n");
			return;
		}
		h = dns_open(path);
		zconf_servers("Z05a", h);
		dns_free(h);
		unlink(path);
		if (zconf_write(path, sizeof(path),
		    "port 5308\nnameserver 127.0.0.1\n") != 0) {
			printf("Z05b conf-fail\n");
			return;
		}
		h = dns_open(path);
		zconf_servers("Z05b", h);
		dns_free(h);
		unlink(path);
		break;
	case 6:		/* MAXNS: two IPv4 plus one IPv6 */
		if (zconf_write(path, sizeof(path),
		    "port 5309\nnameserver 127.0.0.1\n"
		    "nameserver 127.0.0.2\nnameserver ::1\n") != 0) {
			printf("Z06 conf-fail\n");
			return;
		}
		h = dns_open(path);
		zconf_servers("Z06", h);
		dns_free(h);
		unlink(path);
		break;
	case 7:		/* malformed and addr:port nameserver forms */
		if (zconf_write(path, sizeof(path),
		    "port 5309\nnameserver not.an.ip\n"
		    "nameserver 127.0.0.1\n"
		    "nameserver 127.0.0.1:5310\n") != 0) {
			printf("Z07 conf-fail\n");
			return;
		}
		h = dns_open(path);
		zconf_servers("Z07", h);
		dns_free(h);
		unlink(path);
		break;
	case 8:		/* options ndots:2: search list before as-is */
	case 9:		/* options ndots:0: as-is before search list */
		if (start_server(6) != 0) {
			printf("Z%02d setup-fail\n", cur_id);
			return;
		}
		snprintf(text, sizeof(text), "port %d\n"
		    "nameserver 127.0.0.1\noptions ndots:%d\n"
		    "search example.test\n", srv_port,
		    cur_id == 8 ? 2 : 0);
		if (zconf_write(path, sizeof(path), text) != 0) {
			printf("Z%02d conf-fail\n", cur_id);
			return;
		}
		h = dns_open(path);
		fromlen = sizeof(from);
		errno = 0;
		r = dns_search(h, "www.example", ns_c_in, T_A, buf,
		    sizeof(buf), &from, &fromlen);
		printf("Z%02d r=%d errno=%d trace=[", cur_id, r, errno);
		stop_server(trace, sizeof(trace));
		printf("%s]\n", trace);
		dns_free(h);
		unlink(path);
		break;
	case 10:	/* search entry with a trailing dot */
		if (start_server(6) != 0) {
			printf("Z10 setup-fail\n");
			return;
		}
		snprintf(text, sizeof(text), "port %d\n"
		    "nameserver 127.0.0.1\nsearch example.test.\n",
		    srv_port);
		if (zconf_write(path, sizeof(path), text) != 0) {
			printf("Z10 conf-fail\n");
			return;
		}
		h = dns_open(path);
		fromlen = sizeof(from);
		errno = 0;
		r = dns_search(h, "www", ns_c_in, T_A, buf,
		    sizeof(buf), &from, &fromlen);
		printf("Z10 r=%d errno=%d trace=[", r, errno);
		stop_server(trace, sizeof(trace));
		printf("%s]\n", trace);
		dns_free(h);
		unlink(path);
		break;
	default:
		break;
	}
}

static void
probe_conf(void)
{
	int i;

	for (i = 1; i <= 10; i++) {
		cur_id = i;
		fork_label = "Z";
		forked(case_conf);
	}
}

/* ------------------------------------------------------------------ */
/* B: option-bit helpers and search flags.                             */

static void
case_optbits(void)
{
	struct __res_state st;

	switch (cur_id) {
	case 1:		/* p_option names not covered by P05 */
	{
		static const u_long bits[] = {
			RES_ROTATE, RES_NOCHECKNAME, 0x00010000,
			0x00020000, 0x00040000, 0x00080000,
			RES_NOTLDQUERY, 0x00200000, 0x00400000,
			0x00800000, RES_USE_DNAME, RES_USE_A6
		};
		size_t i;

		printf("B01");
		for (i = 0; i < sizeof(bits) / sizeof(bits[0]); i++)
			printf(" %lx=[%s]", (unsigned long)bits[i],
			    p_option(bits[i]));
		printf("\n");
		break;
	}
	case 2:		/* RES_NOALIASES skips HOSTALIASES */
	{
		char path[] = "/tmp/c247aliasXXXXXX";
		char buf[128], buf2[128];
		const char *cp, *cp2;
		int fd;

		fd = mkstemp(path);
		(void)!write(fd, "shortcut www.example.com\n", 25);
		close(fd);
		setenv("HOSTALIASES", path, 1);
		memset(&st, 0, sizeof(st));
		st.options = RES_NOALIASES;
		cp = res_hostalias(&st, "shortcut", buf, sizeof(buf));
		st.options = 0;
		cp2 = res_hostalias(&st, "shortcut", buf2, sizeof(buf2));
		printf("B02 noalias=[%s] plain=[%s]\n",
		    cp != NULL ? buf : "null",
		    cp2 != NULL ? buf2 : "null");
		unlink(path);
		unsetenv("HOSTALIASES");
		break;
	}
	case 3:		/* RES_DEFNAMES off: no search, as-is only */
	case 4:		/* RES_NOTLDQUERY: search, no final as-is try */
	{
		unsigned char ans[2048];
		char trace[4096];
		int r;

		if (start_server(6) != 0) {
			printf("B%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		search_state(&st);
		if (cur_id == 3)
			st.options &= ~(unsigned long)RES_DEFNAMES;
		else
			st.options |= RES_NOTLDQUERY;
		errno = 0;
		r = res_nsearch(&st, "www", C_IN, T_A, ans, sizeof(ans));
		stop_server(trace, sizeof(trace));
		printf("B%02d r=%d errno=%d h=%d trace=[%s]\n", cur_id,
		    r, errno, st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	}
	default:
		break;
	}
}

static void
probe_optbits(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "B";
		forked(case_optbits);
	}
}

/* ------------------------------------------------------------------ */
/* O: name compression depth and the 14-bit pointer boundary.         */

static void
case_compress(void)
{
	unsigned char *m;
	unsigned char buf[512];
	unsigned char *dp[4];
	int r, r2;

	m = calloc(1, 0x4200);
	if (m == NULL) {
		printf("O%02d oom\n", cur_id);
		return;
	}
	switch (cur_id) {
	case 1:		/* suffix below/above the 0x4000 pointer limit */
		m[0x3ff0] = 7; memcpy(m + 0x3ff1, "example", 7);
		m[0x3ff8] = 3; memcpy(m + 0x3ff9, "com", 3);
		m[0x3ffc] = 0;
		dp[0] = m; dp[1] = m + 0x3ff0; dp[2] = NULL;
		r = dn_comp("www.example.com", m + 0x4100, 0x100,
		    dp, dp + 4);
		printf("O01 lo r=%d hex=%s", r,
		    hexstr(m + 0x4100, r > 0 ? (size_t)r : 0));
		memset(m, 0, 0x4200);
		m[0x4000] = 7; memcpy(m + 0x4001, "example", 7);
		m[0x4008] = 3; memcpy(m + 0x4009, "com", 3);
		m[0x400c] = 0;
		dp[0] = m; dp[1] = m + 0x4000; dp[2] = NULL;
		r = dn_comp("www.example.com", m + 0x4100, 0x100,
		    dp, dp + 4);
		printf(" hi r=%d hex=%s\n", r,
		    hexstr(m + 0x4100, r > 0 ? (size_t)r : 0));
		break;
	case 2:		/* exact-size buffer */
	{
		int r3, r4, e1, e2, e3;

		r = dn_comp("www.example.com", buf, sizeof(buf), NULL,
		    NULL);
		errno = 0;
		r2 = dn_comp("www.example.com", buf, r - 1, NULL, NULL);
		e1 = errno;
		errno = 0;
		r3 = dn_comp("www.example.com", buf, r, NULL, NULL);
		e2 = errno;
		errno = 0;
		r4 = dn_comp("www.example.com", buf, r + 1, NULL, NULL);
		e3 = errno;
		printf("O02 need=%d minus1=%d errno=%d exact=%d errno2=%d "
		    "plus1=%d errno3=%d\n", r, r2, e1, r3, e2, r4, e3);
		break;
	}
	case 3:		/* root and empty name */
		r = dn_comp(".", buf, sizeof(buf), NULL, NULL);
		r2 = dn_comp("", buf + 8, sizeof(buf) - 8, NULL, NULL);
		printf("O03 dot r=%d hex=%s empty r=%d hex=%s\n", r,
		    hexstr(buf, (size_t)(r > 0 ? r : 0)), r2,
		    hexstr(buf + 8, (size_t)(r2 > 0 ? r2 : 0)));
		break;
	case 4:		/* pointer chain, pointer at the last two bytes */
		m[0] = 0xc0; m[1] = 4;
		m[4] = 0xc0; m[5] = 8;
		m[8] = 3; memcpy(m + 9, "www", 3); m[12] = 0;
		r = dn_expand(m, m + 64, m, (char *)buf, sizeof(buf));
		printf("O04 chain r=%d buf=[%s]", r, buf);
		m[62] = 0xc0; m[63] = 8;
		r = dn_expand(m, m + 64, m + 62, (char *)buf, sizeof(buf));
		printf(" end2 r=%d buf=[%s]", r, buf);
		errno = 0;
		r = dn_expand(m, m + 64, m + 63, (char *)buf, sizeof(buf));
		printf(" end1 r=%d errno=%d\n", r, errno);
		break;
	case 5:		/* expanded name over 255 bytes */
	{
		unsigned char *p = m;
		int i;

		for (i = 0; i < 4; i++) {
			*p++ = 63;
			memset(p, 'a', 63);
			p += 63;
		}
		*p = 0;
		errno = 0;
		r = dn_expand(m, p + 1, m, (char *)buf, sizeof(buf));
		printf("O05 r=%d errno=%d\n", r, errno);
		break;
	}
	default:
		break;
	}
	free(m);
}

static void
probe_compress(void)
{
	int i;

	for (i = 1; i <= 5; i++) {
		cur_id = i;
		fork_label = "O";
		forked(case_compress);
	}
}

/* ------------------------------------------------------------------ */
/* U: search-domain list edges.                                       */

static void
case_search2(void)
{
	struct __res_state st;
	unsigned char ans[2048];
	char trace[4096];
	int r;

	switch (cur_id) {
	case 1:		/* ndots=2, one dot: search list first */
	case 2:		/* ndots=1, one dot: as-is first */
		if (start_server(6) != 0) {
			printf("U%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		search_state(&st);
		st.ndots = (cur_id == 1) ? 2 : 1;
		errno = 0;
		r = res_nsearch(&st, "www.example", C_IN, T_A, ans,
		    sizeof(ans));
		stop_server(trace, sizeof(trace));
		printf("U%02d r=%d errno=%d trace=[%s]\n", cur_id, r,
		    errno, trace);
		res_ndestroy(&st);
		break;
	case 3:		/* trailing dot: as-is only */
		if (start_server(6) != 0) {
			printf("U03 setup-fail\n");
			return;
		}
		memset(&st, 0, sizeof(st));
		search_state(&st);
		errno = 0;
		r = res_nsearch(&st, "www.example.", C_IN, T_A, ans,
		    sizeof(ans));
		stop_server(trace, sizeof(trace));
		printf("U03 r=%d errno=%d trace=[%s]\n", r, errno, trace);
		res_ndestroy(&st);
		break;
	case 4:		/* empty search entry is the root domain */
		if (start_server(6) != 0) {
			printf("U04 setup-fail\n");
			return;
		}
		memset(&st, 0, sizeof(st));
		search_state(&st);
		st.dnsrch[0] = (char *)"";
		st.dnsrch[1] = NULL;
		errno = 0;
		r = res_nsearch(&st, "www", C_IN, T_A, ans, sizeof(ans));
		stop_server(trace, sizeof(trace));
		printf("U04 r=%d errno=%d trace=[%s]\n", r, errno, trace);
		res_ndestroy(&st);
		break;
	case 5:		/* six search entries all miss, then as-is */
		if (start_server(6) != 0) {
			printf("U05 setup-fail\n");
			return;
		}
		memset(&st, 0, sizeof(st));
		search_state(&st);
		st.dnsrch[0] = (char *)"a.example";
		st.dnsrch[1] = (char *)"b.example";
		st.dnsrch[2] = (char *)"c.example";
		st.dnsrch[3] = (char *)"d.example";
		st.dnsrch[4] = (char *)"e.example";
		st.dnsrch[5] = (char *)"f.example";
		st.dnsrch[6] = NULL;
		errno = 0;
		r = res_nsearch(&st, "www", C_IN, T_A, ans, sizeof(ans));
		stop_server(trace, sizeof(trace));
		printf("U05 r=%d errno=%d h=%d trace=[%s]\n", r, errno,
		    st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	case 6:		/* global res_search uses the global state */
		if (start_server(6) != 0) {
			printf("U06 setup-fail\n");
			return;
		}
		res_init();
		memset(&st, 0, sizeof(st));
		search_state(&st);
		memcpy(__res_state(), &st, sizeof(st));
		errno = 0;
		r = res_search("www", C_IN, T_A, ans, sizeof(ans));
		stop_server(trace, sizeof(trace));
		printf("U06 r=%d errno=%d h=%d trace=[%s]\n", r, errno,
		    h_errno, trace);
		break;
	default:
		break;
	}
}

static void
probe_search2(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "U";
		forked(case_search2);
	}
}

/* ------------------------------------------------------------------ */
/* V: EDNS payload size, OPT framing and DO flag.                     */

static void
case_edns2(void)
{
	struct __res_state st;
	unsigned char q[512], b[512];
	static const int pay[] = { 0, 512, 65534, 65535, 65536, 65537,
	    70000, -1, -2 };
	u_char empty[1] = { 0 };
	int ql, i, r, r2, e;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	ql = res_nmkquery(&st, ns_o_query, "www.example.test", ns_c_in,
	    ns_t_a, NULL, 0, NULL, q, sizeof(q));
	switch (cur_id) {
	case 1:		/* payload size is copied with & 0xffff */
		printf("V01");
		for (i = 0; i < (int)(sizeof(pay) / sizeof(pay[0])); i++) {
			memcpy(b, q, (size_t)ql);
			r = res_nopt(&st, ql, b, sizeof(b), pay[i]);
			printf(" %d:r=%d:%s", pay[i], r,
			    r > ql ? hexstr(b + ql, (size_t)(r - ql)) : "-");
		}
		printf("\n");
		break;
	case 2:		/* minimum buffer is OPT fixed size */
		memcpy(b, q, (size_t)ql);
		r = res_nopt(&st, ql, b, ql + 11, 4096);
		memcpy(b, q, (size_t)ql);
		errno = 0;
		r2 = res_nopt(&st, ql, b, ql + 10, 4096);
		e = errno;
		printf("V02 exact=%d short=%d errno=%d\n", r, r2, e);
		break;
	case 3:		/* two OPT RRs: arcount accumulates */
		memcpy(b, q, (size_t)ql);
		r = res_nopt(&st, ql, b, sizeof(b), 4096);
		r = res_nopt(&st, r, b, sizeof(b), 1232);
		printf("V03 r=%d ar=%d hex=%s\n", r, ns_get16(b + 10),
		    hexstr(b + ql, (size_t)(r - ql)));
		break;
	case 4:		/* arcount already non-zero */
		memcpy(b, q, (size_t)ql);
		b[10] = 0; b[11] = 1;
		r = res_nopt(&st, ql, b, sizeof(b), 4096);
		printf("V04 r=%d ar=%d\n", r, ns_get16(b + 10));
		break;
	case 5:		/* RES_USE_DNSSEC sets DO */
		st.options |= RES_USE_DNSSEC;
		memcpy(b, q, (size_t)ql);
		r = res_nopt(&st, ql, b, sizeof(b), 1232);
		printf("V05 r=%d hex=%s\n", r,
		    hexstr(b + ql, (size_t)(r - ql)));
		break;
	case 6:		/* res_nopt_rdata boundaries */
		memcpy(b, q, (size_t)ql);
		r = res_nopt(&st, ql, b, sizeof(b), 4096);
		{
			u_char *rd = b + ql + 11;
			int a, c, d, f, g;

			a = res_nopt_rdata(&st, r, b, sizeof(b), rd,
			    0xffff, 0, empty);
			c = res_nopt_rdata(&st, r, b, sizeof(b), b + 1,
			    1, 0, empty);
			d = res_nopt_rdata(&st, r, b, sizeof(b),
			    b + sizeof(b), 1, 0, empty);
			f = res_nopt_rdata(&st, a, b, sizeof(b), rd,
			    2, 1, empty);
			g = res_nopt_rdata(&st, a, b, a + 3, rd, 3, 0,
			    empty);
			printf("V06 zerolen=%d badlo=%d badhi=%d exact=%d "
			    "short=%d rdlen=%d\n", a, c, d, f, g,
			    ns_get16(rd - 2));
		}
		break;
	default:
		break;
	}
	res_ndestroy(&st);
}

static void
probe_edns2(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "V";
		forked(case_edns2);
	}
}

/* ------------------------------------------------------------------ */
/* J2: no retry on SERVFAIL / NXDOMAIN.                                */

static void
case_retry2(void)
{
	struct __res_state st;
	unsigned char qbuf[1024], ans[2048];
	char trace[4096];
	int qlen, r, e;

	if (start_server(cur_id == 1 ? 9 : 6) != 0) {
		printf("J1%d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	st.retry = 2;
	st.retrans = 1;
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
	    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
	errno = 0;
	r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
	e = errno;
	stop_server(trace, sizeof(trace));
	printf("J1%d r=%d errno=%d h=%d trace=[%s]\n", cur_id, r, e,
	    st.res_h_errno, trace);
	res_ndestroy(&st);
}

static void
probe_retry2(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "J1";
		forked(case_retry2);
	}
}

/* ------------------------------------------------------------------ */
/* C277: breadth-14 groups.                                           */

/* Z2: search-order corners through dns_open(file). */
static void
case_conf2(void)
{
	char path[64], tag[16], text[512], trace[4096], buf[2048];
	struct sockaddr from;
	uint32_t fromlen;
	dns_handle_t h;
	int32_t r;

	switch (cur_id) {
	case 1:		/* two search lines */
		snprintf(text, sizeof(text),
		    "search a.example\nsearch b.example\n");
		break;
	case 2:		/* search then domain */
		snprintf(text, sizeof(text),
		    "search a.example\ndomain b.example\n");
		break;
	case 3:		/* domain then search */
		snprintf(text, sizeof(text),
		    "domain b.example\nsearch a.example\n");
		break;
	case 4:		/* eight search lines: MAXDNSRCH overflow */
		snprintf(text, sizeof(text),
		    "search a.example\nsearch b.example\n"
		    "search c.example\nsearch d.example\n"
		    "search e.example\nsearch f.example\n"
		    "search g.example\nsearch h.example\n");
		break;
	case 5:		/* root search entry */
		snprintf(text, sizeof(text), "search .\n");
		break;
	case 6:		/* trailing dot on domain */
		snprintf(text, sizeof(text), "domain example.test.\n");
		break;
	case 7:		/* ndots == dot count: as-is first */
	case 8:		/* ndots == dot count, longer name */
		if (start_server(6) != 0) {
			printf("Z1%d setup-fail\n", cur_id);
			return;
		}
		snprintf(text, sizeof(text), "port %d\n"
		    "nameserver 127.0.0.1\noptions ndots:%d\n"
		    "search example.test\n", srv_port, cur_id - 6);
		if (zconf_write(path, sizeof(path), text) != 0) {
			printf("Z1%d conf-fail\n", cur_id);
			return;
		}
		h = dns_open(path);
		if (h == NULL) {
			printf("Z1%d open-fail\n", cur_id);
			return;
		}
		fromlen = sizeof(from);
		errno = 0;
		r = dns_search(h, cur_id == 7 ? "www.example" :
		    "www.example.test", ns_c_in, T_A, buf, sizeof(buf),
		    &from, &fromlen);
		printf("Z1%d r=%d errno=%d trace=[", cur_id, r, errno);
		stop_server(trace, sizeof(trace));
		printf("%s]\n", trace);
		dns_free(h);
		unlink(path);
		return;
	default:
		return;
	}
	if (zconf_write(path, sizeof(path), text) != 0) {
		printf("Z1%d conf-fail\n", cur_id);
		return;
	}
	h = dns_open(path);
	snprintf(tag, sizeof(tag), "Z1%d", cur_id);
	if (h == NULL) {
		printf("%s open-fail\n", tag);
	} else {
		zconf_search(tag, h);
		dns_free(h);
	}
	unlink(path);
}

static void
probe_conf2(void)
{
	int i;

	for (i = 1; i <= 8; i++) {
		cur_id = i;
		fork_label = "Z1";
		forked(case_conf2);
	}
}

/* O2: dn_expand / dn_skipname end-of-message boundaries. */
static void
case_dnedge2(void)
{
	static unsigned char m[16384];
	char buf[300];
	int a, b, c;

	memset(m, 0, sizeof(m));
	buf[0] = '\0';
	switch (cur_id) {
	case 1:		/* maximal 14-bit pointer target, root there */
		m[0] = 0xff;
		m[1] = 0x3f;
		m[0x3fff] = 0;
		a = dn_expand(m, m + sizeof(m), m, buf, sizeof(buf));
		b = dn_skipname(m, m + sizeof(m));
		printf("O06 expand=%d buf=[%s] skip=%d\n", a, buf, b);
		break;
	case 2:		/* pointer target whose label crosses eom */
		m[0] = 0xff;
		m[1] = 0x3f;
		m[0x3fff] = 63;
		errno = 0;
		a = dn_expand(m, m + sizeof(m), m, buf, sizeof(buf));
		printf("O07 expand=%d errno=%d\n", a, errno);
		break;
	case 3:		/* name ends on the last byte / at eom / past it */
		m[0] = 3; m[1] = 'w'; m[2] = 'w'; m[3] = 'w'; m[4] = 0;
		a = dn_expand(m, m + 5, m + 4, buf, sizeof(buf));
		b = dn_expand(m, m + 5, m + 5, buf, sizeof(buf));
		c = dn_expand(m, m + 5, m + 6, buf, sizeof(buf));
		printf("O08 last=%d at=%d past=%d\n", a, b, c);
		break;
	case 4:		/* eom == name, eom before name */
		m[0] = 3; m[1] = 'w'; m[2] = 'w'; m[3] = 'w'; m[4] = 0;
		a = dn_expand(m, m, m, buf, sizeof(buf));
		b = dn_expand(m + 5, m + 4, m, buf, sizeof(buf));
		printf("O09 zero=%d neg=%d\n", a, b);
		break;
	case 5:		/* dn_expand exact-size buffer and one short */
		m[0] = 3; m[1] = 'w'; m[2] = 'w'; m[3] = 'w'; m[4] = 0;
		a = dn_expand(m, m + 5, m, buf, 4);
		b = dn_expand(m, m + 5, m, buf, 3);
		printf("O10 exact=%d short=%d\n", a, b);
		break;
	case 6:		/* dn_skipname edge matrix */
		m[0] = 3; m[1] = 'w'; m[2] = 'w'; m[3] = 'w'; m[4] = 0;
		a = dn_skipname(m, m + 5);
		b = dn_skipname(m, m + 4);
		c = dn_skipname(m + 4, m + 5);
		printf("O11 full=%d cross=%d root=%d empty=%d at=%d\n",
		    a, b, c, dn_skipname(m + 4, m + 4),
		    dn_skipname(m + 5, m + 5));
		break;
	case 7:		/* pointer at eom-1, pointer crossing eom */
		m[0] = 0xc0; m[1] = 0x04; m[4] = 0;
		a = dn_skipname(m, m + 2);
		b = dn_skipname(m, m + 1);
		c = dn_expand(m, m + 5, m, buf, sizeof(buf));
		printf("O12 ptr=%d half=%d chain=%d buf=[%s]\n",
		    a, b, c, buf);
		break;
	default:
		break;
	}
}

static void
probe_dnedge2(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "O";
		forked(case_dnedge2);
	}
}

/* V2: res_nopt buffer-room and RDLEN accumulation corners. */
static void
case_edns3(void)
{
	struct __res_state st;
	static unsigned char b[70000];
	static unsigned char data[33000];
	HEADER *hp = (HEADER *)b;
	int r, r2, n0;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	memset(b, 0, 12);
	switch (cur_id) {
	case 1:		/* room exactly 11, then 10, then 0 */
		r = res_nopt(&st, 12, b, 23, 512);
		r2 = res_nopt(&st, 12, b, 22, 512);
		printf("V07 exact=%d short=%d empty=%d\n", r, r2,
		    res_nopt(&st, 12, b, 12, 512));
		break;
	case 2:		/* arcount wraps 0xffff -> 0 */
		hp->arcount = htons(0xffff);
		r = res_nopt(&st, 12, b, sizeof(b), 512);
		printf("V08 r=%d ar=%u\n", r, (unsigned)ntohs(hp->arcount));
		break;
	case 3:		/* existing bytes before n0 untouched */
		b[12] = 0xaa;
		b[13] = 0xbb;
		r = res_nopt(&st, 14, b, sizeof(b), 512);
		printf("V09 r=%d mark=%02x%02x ar=%u\n", r, b[12], b[13],
		    (unsigned)ntohs(hp->arcount));
		break;
	case 4:		/* RDLEN accumulation wraps past 65535 */
		memset(data, 0x5a, sizeof(data));
		n0 = res_nopt(&st, 12, b, sizeof(b), 512);
		r = res_nopt_rdata(&st, n0, b, sizeof(b), b + n0, 1,
		    33000, data);
		r2 = res_nopt_rdata(&st, r, b, sizeof(b), b + n0, 2,
		    33000, data);
		printf("V10 r=%d r2=%d rdlen=%u\n", r, r2,
		    (unsigned)ns_get16(b + n0 - 2));
		break;
	default:
		break;
	}
	res_ndestroy(&st);
}

static void
probe_edns3(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "V";
		forked(case_edns3);
	}
}

/* J2: retry corners not covered by J/J1. */
static void
case_retry3(void)
{
	struct __res_state st;
	unsigned char qbuf[1024], ans[2048];
	char trace[4096];
	int qlen, r, e, mode, k;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:		/* NOERROR, no answer: retried? */
		mode = 7; k = 0;
		break;
	case 2:		/* every reply has the wrong id */
		mode = 11; k = 0;
		break;
	case 3:		/* retrans=0 with retry=2 */
		mode = 4; k = 0;
		break;
	case 4:		/* answer on the 4th query, retry=3 */
		mode = 10; k = 3;
		break;
	case 5:		/* answer on the 2nd query, retry=1 */
		mode = 10; k = 1;
		break;
	default:
		return;
	}
	srv_k = k;
	if (start_server(mode) != 0) {
		printf("J2%d setup-fail\n", cur_id);
		return;
	}
	res_ninit(&st);
	setup_state(&st);
	st.retry = (cur_id == 4) ? 3 : (cur_id == 3) ? 2 : 1;
	st.retrans = (cur_id == 3) ? 0 : 1;
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
	    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
	errno = 0;
	r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
	e = errno;
	if (cur_id == 3) usleep(200000);
	stop_server(trace, sizeof(trace));
	printf("J2%d r=%d errno=%d h=%d trace=[%s]\n", cur_id, r, e,
	    st.res_h_errno, trace);
	res_ndestroy(&st);
}

static void
probe_retry3(void)
{
	int i;

	for (i = 1; i <= 5; i++) {
		cur_id = i;
		fork_label = "J2";
		forked(case_retry3);
	}
}

/* H2: hostent parsing of numeric/hosts forms and bad arguments. */
static void
hostent_line(const char *tag, struct hostent *h, int herr)
{
	char a[64];
	const char *s = "-";

	a[0] = '\0';
	if (h != NULL && h->h_addr_list[0] != NULL) {
		if (h->h_addrtype == AF_INET)
			s = inet_ntop(AF_INET, h->h_addr_list[0], a,
			    sizeof(a));
		else if (h->h_addrtype == AF_INET6)
			s = inet_ntop(AF_INET6, h->h_addr_list[0], a,
			    sizeof(a));
		if (s == NULL) s = "-";
	}
	if (h != NULL)
		printf("%s he=0 name=%s type=%d len=%d addr0=%s\n", tag,
		    h->h_name ? h->h_name : "null", h->h_addrtype,
		    h->h_length, s);
	else
		printf("%s he=%d name=null type=-1 len=-1 addr0=-\n",
		    tag, herr);
}

static void
case_host2(void)
{
	struct in_addr v4;
	struct in6_addr v6;
	struct hostent *h;
	char tag[8];
	int e;

	inet_pton(AF_INET, "127.0.0.1", &v4);
	inet_pton(AF_INET6, "::1", &v6);
	snprintf(tag, sizeof(tag), "H%02d", cur_id + 11);
	switch (cur_id) {
	case 1:
		h = gethostbyname("LOCALHOST");
		break;
	case 2:
		h = gethostbyname2("localhost", AF_UNSPEC);
		break;
	case 3:
		h = gethostbyname("localhost.");
		break;
	case 4:
		h = gethostbyname("127.1");
		break;
	case 5:
		h = gethostbyname("0x7f.1");
		break;
	case 6:
		h = gethostbyname("0177.0.0.1");
		break;
	case 7:
		h = gethostbyaddr(&v4, 0, AF_INET);
		break;
	case 8:
		h = gethostbyaddr(&v4, 3, AF_INET);
		break;
	case 9:
		h = gethostbyaddr(NULL, 4, AF_INET);
		break;
	case 10:
		h = gethostbyaddr(&v4, 4, AF_UNSPEC);
		break;
	case 11:
		h = gethostbyaddr(&v4, 4, 999);
		break;
	case 12:
		h = gethostbyaddr(&v6, 16, AF_INET);
		break;
	case 13:
		h = gethostbyname("localhost ");
		break;
	default:
		return;
	}
	e = h_errno;
	hostent_line(tag, h, e);
}

static void
probe_host2(void)
{
	int i;

	for (i = 1; i <= 13; i++) {
		cur_id = i;
		fork_label = "H2";
		forked(case_host2);
	}
}

/* L2: res_nclose / res_ndestroy / re-init state edges. */
static void
case_state2(void)
{
	struct __res_state st;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:		/* double res_nclose */
		res_ninit(&st);
		res_nclose(&st);
		res_nclose(&st);
		printf("L11 survived\n");
		break;
	case 2:		/* res_nclose then res_ndestroy */
		res_ninit(&st);
		res_nclose(&st);
		res_ndestroy(&st);
		printf("L12 survived\n");
		break;
	case 3:		/* second res_ninit on an initialized state */
		res_ninit(&st);
		res_ninit(&st);
		/* nscount is image resolver config, not libresolv */
		printf("L13 ndots=%d init=%d\n", st.ndots,
		    (st.options & RES_INIT) != 0);
		res_ndestroy(&st);
		break;
	case 4:		/* res_ninit on garbage */
		memset(&st, 0xff, sizeof(st));
		res_ninit(&st);
		printf("L14 ndots=%d init=%d\n", st.ndots,
		    (st.options & RES_INIT) != 0);
		res_ndestroy(&st);
		break;
	case 5:		/* res_nclose on a zeroed state */
		res_nclose(&st);
		printf("L15 survived\n");
		break;
	case 6:		/* res_ndestroy on a zeroed state */
		res_ndestroy(&st);
		printf("L16 survived\n");
		break;
	default:
		break;
	}
}

static void
probe_state2(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "L1";
		forked(case_state2);
	}
}

/* ------------------------------------------------------------------ */
/* C277 breadth-15 groups.                                             */

/* HC: res_hnok/res_dnok/res_ownok character classes. */
static void
c259_setbit(uint64_t *m, int c)
{
	m[(c - 0x20) >> 6] |= 1ULL << ((c - 0x20) & 63);
}

static void
case_hchars(void)
{
	char name[300];
	uint64_t h[2], d[2], o[2];
	int c;

	memset(h, 0, sizeof(h));
	memset(d, 0, sizeof(d));
	memset(o, 0, sizeof(o));
	switch (cur_id) {
	case 1:		/* single char as the whole name */
	case 2:		/* leading: <c>x */
	case 3:		/* middle: a<c>b */
	case 4:		/* trailing: x<c> */
		for (c = 0x20; c <= 0x7f; c++) {
			if (cur_id == 1)
				snprintf(name, sizeof(name), "%c", c);
			else if (cur_id == 2)
				snprintf(name, sizeof(name), "%cx", c);
			else if (cur_id == 3)
				snprintf(name, sizeof(name), "a%cb", c);
			else
				snprintf(name, sizeof(name), "x%c", c);
			if (res_hnok(name)) c259_setbit(h, c);
			if (res_dnok(name)) c259_setbit(d, c);
			if (res_ownok(name)) c259_setbit(o, c);
		}
		printf("HC%02d h=%016llx%016llx d=%016llx%016llx "
		    "o=%016llx%016llx\n", cur_id,
		    (unsigned long long)h[0], (unsigned long long)h[1],
		    (unsigned long long)d[0], (unsigned long long)d[1],
		    (unsigned long long)o[0], (unsigned long long)o[1]);
		break;
	case 5: {
		static const char *names[] = {
			"", ".", "..", "a.", ".a", "a..b", "-", "a-", "-a",
			"a--b", "*", "*.", "*.a", "*a", "a*", "@", "a@b", "_",
			"a_b", "_a", "a_", "\\", "a\\", "\\a", "a\\.b", "a\\ b",
			"a b", "a\tb", NULL
		};
		int i;

		printf("HC05");
		for (i = 0; names[i] != NULL; i++)
			printf(" [%s]=%d/%d/%d", names[i], res_hnok(names[i]),
			    res_dnok(names[i]), res_ownok(names[i]));
		printf("\n");
		break;
	}
	case 6: {	/* bytes above ASCII: signed char matters */
		char n1[8] = { 'a', (char)0x80, 'b', 0 };
		char n2[8] = { 'a', (char)0xff, 'b', 0 };
		char n3[8] = { (char)0x80, 0 };
		char n4[8] = { 'a', (char)0xc3, (char)0xa9, 'b', 0 };

		printf("HC06 [a\\200b]=%d/%d/%d [a\\377b]=%d/%d/%d "
		    "[\\200]=%d/%d/%d [a\\303\\251b]=%d/%d/%d\n",
		    res_hnok(n1), res_dnok(n1), res_ownok(n1),
		    res_hnok(n2), res_dnok(n2), res_ownok(n2),
		    res_hnok(n3), res_dnok(n3), res_ownok(n3),
		    res_hnok(n4), res_dnok(n4), res_ownok(n4));
		break;
	}
	default:
		break;
	}
}

static void
probe_hchars(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "HC";
		forked(case_hchars);
	}
}

/* PO: p_option bit matrix. */
static void
case_popt2(void)
{
	char one[64], acc[4096];
	int i;

	switch (cur_id) {
	case 1:		/* bits 0..31 */
	case 2:		/* bits 32..63 */
		acc[0] = '\0';
		for (i = (cur_id - 1) * 32; i < cur_id * 32; i++) {
			snprintf(one, sizeof(one), " %d:%s", i,
			    p_option(1UL << i));
			strlcat(acc, one, sizeof(acc));
		}
		printf("PO%02d%s\n", cur_id, acc);
		break;
	case 3: {
		struct { const char *n; unsigned long v; } nv[] = {
			{ "zero", 0 },
			{ "default", RES_DEFAULT },
			{ "init-recurs", RES_INIT | RES_RECURSE },
			{ "all", ~0UL },
			{ "deadbeef", 0xdeadbeefUL },
		};
		size_t k;

		for (k = 0; k < sizeof(nv) / sizeof(nv[0]); k++)
			printf("PO03 %s:%s\n", nv[k].n, p_option(nv[k].v));
		break;
	}
	default:
		break;
	}
}

static void
probe_popt2(void)
{
	int i;

	for (i = 1; i <= 3; i++) {
		cur_id = i;
		fork_label = "PO";
		forked(case_popt2);
	}
}

/* NU: ns_name_uncompress / ns_name_skip exact buffers. */
static void
case_nuncomp(void)
{
	unsigned char msg[64];
	char buf[64];
	const unsigned char *p;
	int i, r, len;

	memset(msg, 0, sizeof(msg));
	msg[0] = 3; memcpy(msg + 1, "www", 3);
	msg[4] = 7; memcpy(msg + 5, "example", 7);
	msg[12] = 3; memcpy(msg + 13, "com", 3);
	msg[16] = 0;
	len = 17;
	switch (cur_id) {
	case 1:		/* exact presentation buffer sizes */
		for (i = 13; i <= 17; i++) {
			errno = 0;
			memset(buf, 'x', sizeof(buf));
			r = ns_name_uncompress(msg, msg + len, msg, buf,
			    (size_t)i);
			printf("NU01 sz=%d r=%d errno=%d buf=[%s]\n", i, r,
			    errno, (r >= 0 && i < (int)sizeof(buf)) ? buf : "-");
		}
		break;
	case 2:		/* root name needs 2 bytes of presentation */
		msg[0] = 0;
		for (i = 1; i <= 3; i++) {
			errno = 0;
			memset(buf, 'x', sizeof(buf));
			r = ns_name_uncompress(msg, msg + 1, msg, buf,
			    (size_t)i);
			printf("NU02 sz=%d r=%d errno=%d buf=[%s]\n", i, r,
			    errno, (r >= 0 && i < (int)sizeof(buf)) ? buf : "-");
		}
		break;
	case 3:		/* src at / past eom, empty message */
		errno = 0;
		r = ns_name_uncompress(msg, msg + len, msg + len, buf,
		    sizeof(buf));
		printf("NU03 at r=%d errno=%d\n", r, errno);
		errno = 0;
		r = ns_name_uncompress(msg, msg + len, msg + len + 1, buf,
		    sizeof(buf));
		printf("NU03 past r=%d errno=%d\n", r, errno);
		errno = 0;
		r = ns_name_uncompress(msg, msg, msg, buf, sizeof(buf));
		printf("NU03 empty r=%d errno=%d\n", r, errno);
		break;
	case 4:		/* pointer only, then a self pointer loop */
		msg[17] = 0xc0; msg[18] = 0x00;
		errno = 0;
		r = ns_name_uncompress(msg, msg + 19, msg + 17, buf,
		    sizeof(buf));
		printf("NU04 ptr r=%d errno=%d buf=[%s]\n", r, errno,
		    r >= 0 ? buf : "-");
		msg[19] = 0xc0; msg[20] = 0x13;
		errno = 0;
		r = ns_name_uncompress(msg, msg + 21, msg + 19, buf,
		    sizeof(buf));
		printf("NU04 loop r=%d errno=%d\n", r, errno);
		break;
	case 5:		/* skip with eom inside the name */
		for (i = 15; i <= 18; i++) {
			p = msg;
			errno = 0;
			r = ns_name_skip(&p, msg + i);
			printf("NU05 eom=%d r=%d off=%d errno=%d\n", i, r,
			    r == 0 ? (int)(p - msg) : -1, errno);
		}
		break;
	case 6:		/* skip a pointer at eom-1 / eom-2 */
		msg[17] = 0xc0; msg[18] = 0x00;
		p = msg + 17;
		errno = 0;
		r = ns_name_skip(&p, msg + 18);
		printf("NU06 eom-1 r=%d errno=%d\n", r, errno);
		p = msg + 17;
		errno = 0;
		r = ns_name_skip(&p, msg + 19);
		printf("NU06 eom-2 r=%d off=%d errno=%d\n", r,
		    r == 0 ? (int)(p - msg) : -1, errno);
		break;
	case 7:		/* EDNS0 extended label */
		memset(msg, 0, sizeof(msg));
		msg[0] = 0x43; msg[1] = 'a'; msg[2] = 'b'; msg[3] = 'c';
		msg[4] = 0;
		for (i = 3; i <= 7; i++) {
			p = msg;
			errno = 0;
			r = ns_name_skip(&p, msg + i);
			printf("NU07 eom=%d r=%d off=%d errno=%d\n", i, r,
			    r == 0 ? (int)(p - msg) : -1, errno);
		}
		break;
	default:
		break;
	}
}

static void
probe_nuncomp(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "NU";
		forked(case_nuncomp);
	}
}

/* DC: dn_comp pointer-compression boundaries. */
static void
case_dcomp(void)
{
	unsigned char msg[0x4200];
	unsigned char *dnptrs[8];
	int r;

	memset(msg, 0, sizeof(msg));
	memset(dnptrs, 0, sizeof(dnptrs));
	switch (cur_id) {
	case 1:		/* suffix target at 0x3ffe */
	case 2:		/* suffix target at 0x3fff (last usable) */
	case 3:		/* suffix target at 0x4000 (not usable) */
	{
		int off = (cur_id == 1) ? 0x3ffe : (cur_id == 2) ? 0x3fff :
		    0x4000;

		msg[off] = 7; memcpy(msg + off + 1, "example", 7);
		msg[off + 8] = 3; memcpy(msg + off + 9, "com", 3);
		msg[off + 12] = 0;
		dnptrs[0] = msg;
		dnptrs[1] = msg + off;
		dnptrs[2] = NULL;
		errno = 0;
		r = dn_comp("www.example.com", msg + 0x100, 100, dnptrs,
		    dnptrs + 4);
		printf("DC%02d off=%x r=%d errno=%d hex=%s\n", cur_id, off,
		    r, errno, r < 0 ? "-" : hexstr(msg + 0x100, (size_t)r));
		break;
	}
	case 4:		/* first saved suffix at 0x3fff */
	case 5:		/* first saved suffix at 0x4000 */
	{
		int off = (cur_id == 4) ? 0x3ffb : 0x3ffc;
		int r2;

		dnptrs[0] = msg;
		dnptrs[1] = NULL;
		r = dn_comp("www.example.com", msg + off,
		    (int)(sizeof(msg) - (size_t)off), dnptrs, dnptrs + 5);
		r2 = dn_comp("x.example.com", msg + 0x1000, 100, dnptrs,
		    dnptrs + 5);
		printf("DC%02d off=%x r=%d r2=%d p1=%d p2=%d hex=%s\n",
		    cur_id, off, r, r2,
		    dnptrs[1] != NULL ? (int)(dnptrs[1] - msg) : -1,
		    dnptrs[2] != NULL ? (int)(dnptrs[2] - msg) : -1,
		    r2 < 0 ? "-" : hexstr(msg + 0x1000, (size_t)r2));
		break;
	}
	case 6:		/* case-insensitive match */
	{
		int r2;

		dnptrs[0] = msg;
		dnptrs[1] = NULL;
		r = dn_comp("WWW.Example.COM", msg + 0x200, 100, dnptrs,
		    dnptrs + 5);
		r2 = dn_comp("www.example.com", msg + 0x300, 100, dnptrs,
		    dnptrs + 5);
		printf("DC06 r=%d r2=%d hex=%s\n", r, r2,
		    r2 < 0 ? "-" : hexstr(msg + 0x300, (size_t)r2));
		break;
	}
	case 7:		/* suffix reuse: earliest matching offset wins */
	{
		int r2;

		dnptrs[0] = msg;
		dnptrs[1] = NULL;
		r = dn_comp("a.example.com", msg + 0x400, 100, dnptrs,
		    dnptrs + 8);
		r2 = dn_comp("b.example.com", msg + 0x500, 100, dnptrs,
		    dnptrs + 8);
		printf("DC07 r=%d r2=%d hex=%s\n", r, r2,
		    r2 < 0 ? "-" : hexstr(msg + 0x500, (size_t)r2));
		break;
	}
	case 8:		/* dnptrs array full: nothing saved, no compression */
	{
		int r2;

		dnptrs[0] = msg;
		dnptrs[1] = NULL;
		r = dn_comp("a.example.com", msg + 0x600, 100, dnptrs,
		    dnptrs + 2);
		r2 = dn_comp("b.example.com", msg + 0x700, 100, dnptrs,
		    dnptrs + 2);
		printf("DC08 r=%d r2=%d hex=%s\n", r, r2,
		    r2 < 0 ? "-" : hexstr(msg + 0x700, (size_t)r2));
		break;
	}
	case 9:		/* dnptrs[0] is not the buffer start */
	{
		int r2;

		dnptrs[0] = msg + 0x100;
		dnptrs[1] = NULL;
		r = dn_comp("www.example.com", msg + 0x100, 100, dnptrs,
		    dnptrs + 4);
		r2 = dn_comp("x.example.com", msg + 0x200, 100, dnptrs,
		    dnptrs + 4);
		printf("DC09 r=%d r2=%d hex=%s\n", r, r2,
		    r2 < 0 ? "-" : hexstr(msg + 0x200, (size_t)r2));
		break;
	}
	default:
		break;
	}
}

static void
probe_dcomp(void)
{
	int i;

	for (i = 1; i <= 9; i++) {
		cur_id = i;
		fork_label = "DC";
		forked(case_dcomp);
	}
}

/* RA: res_nquery/res_nsearch ndots and domain edges. */
static void
case_ra(void)
{
	struct __res_state st;
	unsigned char ans[2048];
	char trace[4096], addr[64] = "-";
	int r, e;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:		/* ndots=0: as-is first */
	case 2:		/* ndots=15: search first */
	case 3:		/* ndots=2, name has 2 dots: as-is first */
	case 4:		/* root on the search list */
	case 5:		/* name equals the search domain */
	case 6:		/* single label, RES_DEFNAMES off */
	case 7:		/* single label, RES_NOTLDQUERY */
		if (start_server(6) != 0) {
			printf("RA%02d setup-fail\n", cur_id);
			return;
		}
		search_state(&st);
		st.dnsrch[0] = (char *)"example.test";
		st.dnsrch[1] = (char *)"test.org";
		st.dnsrch[2] = NULL;
		switch (cur_id) {
		case 1: st.ndots = 0; break;
		case 2: st.ndots = 15; break;
		case 3: st.ndots = 2; break;
		case 4: st.dnsrch[0] = (char *)"."; break;
		case 6: st.options &= ~(unsigned long)RES_DEFNAMES; break;
		case 7: st.options |= RES_NOTLDQUERY; break;
		}
		errno = 0;
		r = res_nsearch(&st, cur_id == 5 ? "example.test" :
		    (cur_id == 3 ? "www.example.test" : "www"),
		    ns_c_in, ns_t_a, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("RA%02d r=%d errno=%d h=%d trace=[%s]\n", cur_id, r, e,
		    st.res_h_errno, trace);
		res_ndestroy(&st);
		break;
	case 8:		/* res_nquery root name */
		if (start_server(0) != 0) {
			printf("RA08 setup-fail\n");
			return;
		}
		res_ninit(&st);
		setup_state(&st);
		errno = 0;
		r = res_nquery(&st, ".", ns_c_in, ns_t_a, ans, sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("RA08 r=%d errno=%d addr=%s trace=[%s]\n", r, e, addr,
		    trace);
		res_ndestroy(&st);
		break;
	case 9:		/* res_nquerydomain domain "." */
	case 10:	/* res_nquerydomain empty domain */
		if (start_server(0) != 0) {
			printf("RA%02d setup-fail\n", cur_id);
			return;
		}
		res_ninit(&st);
		setup_state(&st);
		errno = 0;
		r = res_nquerydomain(&st, "www", cur_id == 9 ? "." : "",
		    ns_c_in, ns_t_a, ans, sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("RA%02d r=%d errno=%d trace=[%s]\n", cur_id, r, e,
		    trace);
		res_ndestroy(&st);
		break;
	default:
		break;
	}
}

static void
probe_ra(void)
{
	int i;

	for (i = 1; i <= 10; i++) {
		cur_id = i;
		fork_label = "RA";
		forked(case_ra);
	}
}

/* TB: res_send TCP fallback and truncated replies. */
static void
case_tb(void)
{
	struct __res_state st;
	unsigned char q[1024], ans[2048];
	char summary[512], addr[64] = "-";
	int qlen, r, e, mode;

	switch (cur_id) {
	case 1: mode = 30; break;	/* TCP reply still TC */
	case 2: mode = 31; break;	/* zero-length TCP frame */
	case 3: mode = 32; break;	/* wrong id over TCP */
	case 4: mode = 33; break;	/* half TCP frame then close */
	case 5: mode = 34; break;	/* length prefix split */
	case 6: mode = 35; break;	/* UDP TC carries the answer, IGNTC */
	case 7: mode = 35; break;	/* UDP TC carries the answer, retry */
	case 8: mode = 40; break;	/* TC, no TCP listener */
	case 9: mode = 31; break;	/* RES_USEVC, zero-length frame */
	case 10: mode = 20; break;	/* answer buffer too small */
	default: return;
	}
	if (start_srv2(mode) != 0) {
		printf("TB%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	if (cur_id == 8) st.retrans = 5;
	if (cur_id == 6) st.options |= RES_IGNTC;
	if (cur_id == 9) st.options |= RES_USEVC;
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test", ns_c_in,
	    ns_t_a, NULL, 0, NULL, q, sizeof(q));
	errno = 0;
	if (cur_id == 10)
		r = res_nsend(&st, q, qlen, ans, qlen);
	else
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
	e = errno;
	ans_addr(ans, r, addr, sizeof(addr));
	stop_srv2(summary, sizeof(summary));
	printf("TB%02d r=%d errno=%d tc=%d addr=%s trace=[%s]\n", cur_id, r,
	    e, r >= 2 ? ((ans[2] >> 1) & 1) : -1, addr, summary);
	res_ndestroy(&st);
}

static void
probe_tb(void)
{
	int i;

	for (i = 1; i <= 10; i++) {
		cur_id = i;
		fork_label = "TB";
		forked(case_tb);
	}
}

/* HE: h_errno mapping and hstrerror text (no network lookups). */
static void
case_herr(void)
{
	struct hostent *hp;
	struct in_addr v4;
	int he, i;

	v4.s_addr = htonl(0x7f000001);
	switch (cur_id) {
	case 1:		/* unknown address family */
		hp = gethostbyaddr(&v4, 4, 12345);
		he = h_errno;
		printf("HE01 hp=%d he=%d str=[%s]\n", hp != NULL, he,
		    hstrerror(he));
		break;
	case 2:		/* NULL address */
		hp = gethostbyaddr(NULL, 4, AF_INET);
		he = h_errno;
		printf("HE02 hp=%d he=%d str=[%s]\n", hp != NULL, he,
		    hstrerror(he));
		break;
	case 3:		/* text for every defined value */
		for (i = 0; i <= 5; i++)
			printf("HE03 %d=[%s] ", i, hstrerror(i));
		printf("16=[%s] 99=[%s]\n", hstrerror(16), hstrerror(99));
		break;
	default:
		break;
	}
}

static void
probe_herr(void)
{
	int i;

	for (i = 1; i <= 3; i++) {
		cur_id = i;
		fork_label = "HE";
		forked(case_herr);
	}
}

/* GA: getaddrinfo/getnameinfo, .invalid through the mDNS module. */
static void
case_gai(void)
{
	struct addrinfo hints, *res = NULL;
	struct sockaddr_in sin;
	char host[64], serv[64];
	int e = 0;

	memset(&hints, 0, sizeof(hints));
	memset(&sin, 0, sizeof(sin));
	switch (cur_id) {
	case 1:		/* .invalid, AF_INET stream */
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;
		e = getaddrinfo("nonexistent.invalid.", "80", &hints, &res);
		printf("GA01 e=%d res=%d\n", e, res != NULL ? 1 : 0);
		break;
	case 2:		/* .invalid, no hints */
		e = getaddrinfo("nonexistent.invalid.", NULL, NULL, &res);
		printf("GA02 e=%d res=%d\n", e, res != NULL ? 1 : 0);
		break;
	case 3:		/* .invalid, AI_NUMERICHOST */
		hints.ai_flags = AI_NUMERICHOST;
		e = getaddrinfo("nonexistent.invalid.", NULL, &hints, &res);
		printf("GA03 e=%d res=%d\n", e, res != NULL ? 1 : 0);
		break;
	case 4:		/* numeric v4 */
		hints.ai_family = AF_INET;
		e = getaddrinfo("127.0.0.1", "53", &hints, &res);
		if (e == 0 && res != NULL) {
			sin = *(struct sockaddr_in *)res->ai_addr;
			printf("GA04 e=0 fam=%d addr=%s port=%d\n",
			    res->ai_family, inet_ntoa(sin.sin_addr),
			    ntohs(sin.sin_port));
		} else {
			printf("GA04 e=%d\n", e);
		}
		break;
	case 5:		/* getnameinfo numeric */
		sin.sin_family = AF_INET;
		sin.sin_addr.s_addr = htonl(0x7f000001);
		sin.sin_port = htons(53);
		e = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host,
		    sizeof(host), serv, sizeof(serv),
		    NI_NUMERICHOST | NI_NUMERICSERV);
		printf("GA05 e=%d host=[%s] serv=[%s]\n", e, host, serv);
		break;
	case 6:		/* localhost */
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;
		e = getaddrinfo("localhost.", "80", &hints, &res);
		if (e == 0 && res != NULL) {
			sin = *(struct sockaddr_in *)res->ai_addr;
			printf("GA06 e=0 addr=%s\n", inet_ntoa(sin.sin_addr));
		} else {
			printf("GA06 e=%d\n", e);
		}
		break;
	case 7:		/* .invalid with AI_CANONNAME */
		hints.ai_flags = AI_CANONNAME;
		e = getaddrinfo("nonexistent.invalid.", NULL, &hints, &res);
		printf("GA07 e=%d res=%d\n", e, res != NULL ? 1 : 0);
		break;
	default:
		break;
	}
	if (res != NULL && e == 0) freeaddrinfo(res);
}

static void
probe_gai(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "GA";
		forked(case_gai);
	}
}

/* ------------------------------------------------------------------ */
/* C277 breadth-16 groups.                                             */

/* QE: automatic EDNS0 in res_nquery (OPT append, FORMERR fallback).   */

static int
cap_nth(int chan, int idx, unsigned char *dst, int max)
{
	int off = 0, seen = 0;

	while (off + 3 <= cap_rawlen) {
		int c = cap_raw[off];
		int n = (cap_raw[off + 1] << 8) | cap_raw[off + 2];

		if (c == chan && seen++ == idx) {
			if (n > max) n = max;
			memcpy(dst, cap_raw + off + 3, (size_t)n);
			return n;
		}
		off += 3 + n;
	}
	return -1;
}

static void
opt_fields(const unsigned char *m, int n, char *out, size_t sz)
{
	ns_msg h;
	ns_rr rr;
	int i;
	size_t o;

	if (n < 12) {
		snprintf(out, sz, "short");
		return;
	}
	o = (size_t)snprintf(out, sz, "ar=%d", ns_get16(m + 10));
	if (ns_initparse(m, n, &h) < 0) {
		strlcat(out, " parsefail", sz);
		return;
	}
	for (i = 0; i < ns_msg_count(h, ns_s_ar); i++) {
		if (ns_parserr(&h, ns_s_ar, i, &rr) < 0) continue;
		if (ns_rr_type(rr) == ns_t_opt)
			o += (size_t)snprintf(out + o, sz - o,
			    " opt class=%d ttl=%lu rdlen=%d do=%d",
			    ns_rr_class(rr), (unsigned long)ns_rr_ttl(rr),
			    ns_rr_rdlen(rr),
			    (ns_rr_ttl(rr) & 0x8000) != 0);
	}
}

static void
case_ednsq(void)
{
	static unsigned char ans[65536];
	struct __res_state st;
	unsigned char q1[1024], q2[1024];
	char trace[256], f1[256];
	int r, e, h, ql, q2ar = -1;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1: case 2: case 3: case 5: case 6:
		if (start_srv2(50) != 0) {
			printf("QE%02d setup-fail\n", cur_id);
			return;
		}
		break;
	case 4:
		if (start_srv2(51) != 0) {
			printf("QE%02d setup-fail\n", cur_id);
			return;
		}
		break;
	case 7:
		if (start_srv2(0) != 0) {
			printf("QE%02d setup-fail\n", cur_id);
			return;
		}
		break;
	default:
		return;
	}
	res_ninit(&st);
	setup_state(&st);
	switch (cur_id) {
	case 1: case 6:
		st.options |= RES_USE_EDNS0;
		break;
	case 2:
		st.options |= RES_USE_EDNS0 | RES_USE_DNSSEC;
		break;
	case 3:
		st.options |= RES_USE_DNSSEC;
		break;
	case 5:
		st._flags |= RES_F_EDNS0ERR;
		st.options |= RES_USE_EDNS0;
		break;
	default:
		break;
	}
	if (cur_id == 7)
		(void)res_nquery(&st, "www.example.test", ns_c_in, ns_t_txt,
		    ans, 2048);
	{
		errno = 0;
		h_errno = 0;
		st.res_h_errno = 0;
		r = res_nquery(&st, "www.example.test", ns_c_in, ns_t_a, ans,
		    cur_id == 6 ? 65536 : 2048);
		e = errno;
		h = h_errno;
		stop_srv2(trace, sizeof(trace));
		ql = cap_nth('U', 0, q1, sizeof(q1));
		opt_fields(q1, ql, f1, sizeof(f1));
		ql = cap_nth('U', 1, q2, sizeof(q2));
		if (ql >= 12) q2ar = ns_get16(q2 + 10);
		printf("QE%02d r=%d errno=%d h=%d rhe=%d flags=%d "
		    "trace=[%s] q1=[%s] q2ar=%d\n", cur_id, r, e, h,
		    st.res_h_errno, (int)(st._flags & 7), trace, f1,
		    q2ar);
	}
	res_ndestroy(&st);
}

static void
probe_ednsq(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "QE";
		forked(case_ednsq);
	}
}

/* MQ: res_nmkquery type/opcode/data/class matrix.                     */

static void
case_mkq2(void)
{
	struct __res_state st;
	unsigned char b[1024];
	char name[300];
	int r, ql, qt, qc, i;
	char acc[2048];
	size_t o;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	st.pfcode = 0;
	st.options &= ~(unsigned long)RES_DEBUG;
	switch (cur_id) {
	case 1: {	/* qtype matrix */
		static const int types[] = {
			ns_t_a, ns_t_ns, ns_t_cname, ns_t_soa, ns_t_ptr,
			ns_t_mx, ns_t_txt, ns_t_aaaa, ns_t_srv, ns_t_naptr,
			ns_t_any, ns_t_axfr, ns_t_opt
		};

		o = 0;
		acc[0] = '\0';
		for (i = 0; i < (int)(sizeof(types) / sizeof(types[0])); i++) {
			errno = 0;
			r = res_nmkquery(&st, ns_o_query, "q.example.test",
			    ns_c_in, types[i], NULL, 0, NULL, b, sizeof(b));
			ql = r > 12 ? dn_skipname(b + 12, b + r) : -1;
			qt = ql >= 0 ? ns_get16(b + 12 + ql) : -1;
			qc = ql >= 0 ? ns_get16(b + 12 + ql + 2) : -1;
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%d:r%d:q%d/%d:qd%d/an%d/ns%d/ar%d ", types[i],
			    r, qt, qc, ns_get16(b + 4), ns_get16(b + 6),
			    ns_get16(b + 8), ns_get16(b + 10));
		}
		printf("MQ01 %s\n", acc);
		break;
	}
	case 2: {	/* opcode matrix */
		static const int ops[] = {
			ns_o_query, ns_o_iquery, ns_o_status, ns_o_notify,
			ns_o_update, 3, 15
		};

		o = 0;
		acc[0] = '\0';
		for (i = 0; i < (int)(sizeof(ops) / sizeof(ops[0])); i++) {
			errno = 0;
			r = res_nmkquery(&st, ops[i], "op.example.test",
			    ns_c_in, ns_t_a, NULL, 0, NULL, b, sizeof(b));
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%d:r%d:e%d:op%d:rd%d:qd%d/an%d/ns%d/ar%d ",
			    ops[i], r, errno, (b[2] >> 3) & 15, b[2] & 1,
			    ns_get16(b + 4), ns_get16(b + 6),
			    ns_get16(b + 8), ns_get16(b + 10));
		}
		printf("MQ02 %s\n", acc);
		break;
	}
	case 3: {	/* non-NULL data forms */
		static const unsigned char d1[4] = { 10, 20, 30, 40 };
		static const unsigned char d2[7] = { 0, 10, 'm', 'x', 0, 0, 0 };
		static const unsigned char d3[6] = { 5, 'h', 'e', 'l', 'l', 'o' };

		errno = 0;
		r = res_nmkquery(&st, ns_o_query, "d.example.test",
		    ns_c_in, ns_t_a, d1, 4, NULL, b, sizeof(b));
		ql = r > 12 ? dn_skipname(b + 12, b + r) : -1;
		printf("MQ03a r=%d tail=%s ar=%d\n", r,
		    ql >= 0 ? hexstr(b + 12 + ql + 4, (size_t)(r - 12 - ql - 4)) : "-",
		    ns_get16(b + 10));
		errno = 0;
		r = res_nmkquery(&st, ns_o_query, "d.example.test",
		    ns_c_in, ns_t_mx, d2, 7, NULL, b, sizeof(b));
		ql = r > 12 ? dn_skipname(b + 12, b + r) : -1;
		printf("MQ03b r=%d tail=%s ar=%d\n", r,
		    ql >= 0 ? hexstr(b + 12 + ql + 4, (size_t)(r - 12 - ql - 4)) : "-",
		    ns_get16(b + 10));
		errno = 0;
		r = res_nmkquery(&st, ns_o_query, "d.example.test",
		    ns_c_in, ns_t_txt, d3, 6, NULL, b, sizeof(b));
		ql = r > 12 ? dn_skipname(b + 12, b + r) : -1;
		printf("MQ03c r=%d tail=%s ar=%d\n", r,
		    ql >= 0 ? hexstr(b + 12 + ql + 4, (size_t)(r - 12 - ql - 4)) : "-",
		    ns_get16(b + 10));
		break;
	}
	case 4: {	/* wire-length forms 1/3/65/255/256 */
		static const int lens[] = { 1, 3, 65, 255, 256 };
		int k;

		acc[0] = '\0';
		for (k = 0; k < (int)(sizeof(lens) / sizeof(lens[0])); k++) {
			int left = lens[k] - 1, p = 0;

			while (left > 0) {
				int lab = left - 1 > 63 ? 63 : left - 1;

				if (p > 0) name[p++] = '.';
				memset(name + p, 'a', (size_t)lab);
				p += lab;
				left -= lab + 1;
			}
			name[p] = '\0';
			errno = 0;
			r = res_nmkquery(&st, ns_o_query, name, ns_c_in,
			    ns_t_a, NULL, 0, NULL, b, sizeof(b));
			snprintf(acc + strlen(acc),
			    sizeof(acc) - strlen(acc),
			    "n%d:r%d:e%d ", lens[k], r, errno);
		}
		printf("MQ04 %s\n", acc);
		break;
	}
	case 6: {	/* update/notify with data */
		static const unsigned char upd[4] = { 192, 0, 2, 1 };

		errno = 0;
		r = res_nmkquery(&st, ns_o_update, "u.example.test",
		    ns_c_in, ns_t_a, upd, 4, NULL, b, sizeof(b));
		ql = r > 12 ? dn_skipname(b + 12, b + r) : -1;
		printf("MQ06a r=%d e=%d tail=%s an=%d/ns=%d/ar=%d\n", r,
		    errno, ql >= 0 ? hexstr(b + 12 + ql + 4,
		    (size_t)(r - 12 - ql - 4)) : "-", ns_get16(b + 6),
		    ns_get16(b + 8), ns_get16(b + 10));
		errno = 0;
		r = res_nmkquery(&st, ns_o_notify, "u.example.test",
		    ns_c_in, ns_t_soa, upd, 4, NULL, b, sizeof(b));
		ql = r > 12 ? dn_skipname(b + 12, b + r) : -1;
		printf("MQ06b r=%d e=%d tail=%s an=%d/ns=%d/ar=%d\n", r,
		    errno, ql >= 0 ? hexstr(b + 12 + ql + 4,
		    (size_t)(r - 12 - ql - 4)) : "-", ns_get16(b + 6),
		    ns_get16(b + 8), ns_get16(b + 10));
		break;
	}
	case 5: {	/* qclass matrix */
		static const int classes[] = {
			ns_c_in, ns_c_chaos, ns_c_hs, ns_c_none, ns_c_any
		};

		o = 0;
		acc[0] = '\0';
		for (i = 0; i < (int)(sizeof(classes) / sizeof(classes[0])); i++) {
			errno = 0;
			r = res_nmkquery(&st, ns_o_query, "c.example.test",
			    classes[i], ns_t_a, NULL, 0, NULL, b, sizeof(b));
			ql = r > 12 ? dn_skipname(b + 12, b + r) : -1;
			qt = ql >= 0 ? ns_get16(b + 12 + ql) : -1;
			qc = ql >= 0 ? ns_get16(b + 12 + ql + 2) : -1;
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%d:r%d:q%d/%d ", classes[i], r, qt, qc);
		}
		printf("MQ05 %s\n", acc);
		break;
	}
	default:
		break;
	}
	res_ndestroy(&st);
}

static void
probe_mkq2(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "MQ";
		forked(case_mkq2);
	}
}

/* RO: RES_ROTATE rotates the two-server list after each query.       */

static int rot_fd[2] = { -1, -1 };
static int rot_port[2];
static int rot_pid = -1;
static int rot_trd = -1, rot_twr = -1;
static int rot_silent;

static void
rot_loop(void)
{
	close(STDIN_FILENO);
	close(STDOUT_FILENO);
	close(STDERR_FILENO);
	for (;;) {
		struct pollfd p[2];
		int i, pr;

		for (i = 0; i < 2; i++) {
			p[i].fd = rot_fd[i];
			p[i].events = POLLIN;
			p[i].revents = 0;
		}
		pr = poll(p, 2, -1);
		if (pr <= 0) continue;
		for (i = 0; i < 2; i++) {
			unsigned char q[4096];
			struct sockaddr_in from;
			socklen_t fl = sizeof(from);
			int n;

			if ((p[i].revents & POLLIN) == 0) continue;
			n = (int)recvfrom(rot_fd[i], q, sizeof(q), 0,
			    (struct sockaddr *)&from, &fl);
			if (n < 12) continue;
			(void)!write(rot_twr, i == 0 ? "A\n" : "B\n", 2);
			if (rot_silent && i == 0) continue;
			srv_send_answer(rot_fd[i], q, n, &from, fl, 0);
		}
	}
}

static int
start_rot(void)
{
	int tp[2], i;
	struct sockaddr_in a;
	socklen_t al;

	for (i = 0; i < 2; i++) {
		rot_fd[i] = socket(AF_INET, SOCK_DGRAM, 0);
		if (rot_fd[i] < 0) return -1;
		memset(&a, 0, sizeof(a));
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(0x7f000001);
		if (bind(rot_fd[i], (struct sockaddr *)&a, sizeof(a)) != 0)
			return -1;
		al = sizeof(a);
		getsockname(rot_fd[i], (struct sockaddr *)&a, &al);
		rot_port[i] = ntohs(a.sin_port);
	}
	if (pipe(tp) != 0) return -1;
	rot_trd = tp[0];
	rot_twr = tp[1];
	rot_pid = fork();
	if (rot_pid == 0) {
		close(tp[0]);
		rot_loop();
		_exit(0);
	}
	close(tp[1]);
	rot_twr = -1;
	close(rot_fd[0]);
	close(rot_fd[1]);
	rot_fd[0] = rot_fd[1] = -1;
	return 0;
}

static void
stop_rot(char *trace, size_t sz)
{
	size_t t = 0;
	ssize_t n;

	if (rot_pid > 0) {
		kill(rot_pid, SIGKILL);
		waitpid(rot_pid, NULL, 0);
		rot_pid = -1;
	}
	if (rot_trd >= 0) {
		while (t < sz - 1 &&
		    (n = read(rot_trd, trace + t, sz - 1 - t)) > 0)
			t += (size_t)n;
		close(rot_trd);
		rot_trd = -1;
	}
	trace[t] = '\0';
	sanitize(trace);
}

static void
case_rotate(void)
{
	struct __res_state st;
	union res_sockaddr_union u[2];
	unsigned char ans[1024];
	char trace[128];
	int r[6], i;

	rot_silent = cur_id == 2;
	if (start_rot() != 0) {
		printf("RO%02d setup-fail\n", cur_id);
		return;
	}
	memset(u, 0, sizeof(u));
	u[0].sin.sin_family = AF_INET;
	u[0].sin.sin_addr.s_addr = htonl(0x7f000001);
	u[0].sin.sin_port = htons((uint16_t)rot_port[0]);
	u[1] = u[0];
	u[1].sin.sin_port = htons((uint16_t)rot_port[1]);
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	res_setservers(&st, u, 2);
	st.retry = 1;
	st.retrans = 1;
	st.options &= ~(unsigned long)RES_DEBUG;
	if (cur_id == 1) {
		st.options |= RES_ROTATE;
		for (i = 0; i < 4; i++)
			r[i] = res_nquery(&st, "rot.example.test", ns_c_in,
			    ns_t_a, ans, sizeof(ans));
		st.options &= ~(unsigned long)RES_ROTATE;
		for (i = 4; i < 6; i++)
			r[i] = res_nquery(&st, "rot.example.test", ns_c_in,
			    ns_t_a, ans, sizeof(ans));
	} else {
		r[0] = res_nquery(&st, "rot.example.test", ns_c_in,
		    ns_t_a, ans, sizeof(ans));
		r[1] = r[2] = r[3] = r[4] = r[5] = -2;
	}
	stop_rot(trace, sizeof(trace));
	printf("RO%02d r=%d,%d,%d,%d,%d,%d trace=[%s]\n", cur_id, r[0],
	    r[1], r[2], r[3], r[4], r[5], trace);
	res_ndestroy(&st);
}

static void
probe_rotate(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "RO";
		forked(case_rotate);
	}
}

/* ------------------------------------------------------------------ */
/* C277 groups: nameinquery/queriesmatch, rcode mapping, EDNS over TCP */
/* fallback, __res_state identity, symbol edges, isourserver.          */

static int
mkq1(unsigned char *m, const char *name, int type, int class, int opcode)
{
	HEADER *h = (HEADER *)m;
	unsigned char *p = m + 12;
	int n;

	memset(m, 0, 512);
	h->id = htons(0x4242);
	h->opcode = opcode;
	h->rd = 1;
	h->qdcount = htons(1);
	n = dn_comp(name, p, 256, NULL, NULL);
	if (n < 0) return (-1);
	p += n;
	ns_put16(type, p); p += 2;
	ns_put16(class, p); p += 2;
	return ((int)(p - m));
}

static void
case_nameinq(void)
{
	unsigned char m[512], m2[512];
	int len, len2, r;

	switch (cur_id) {
	case 1:
		len = mkq1(m, "www.example.test", T_A, C_IN, ns_o_query);
		printf("RN01 len=%d exact=%d case=%d type=%d class=%d dot=%d other=%d\n",
		    len,
		    res_nameinquery("www.example.test", T_A, C_IN, m, m + len),
		    res_nameinquery("WWW.Example.TEST", T_A, C_IN, m, m + len),
		    res_nameinquery("www.example.test", T_MX, C_IN, m, m + len),
		    res_nameinquery("www.example.test", T_A, C_CHAOS, m, m + len),
		    res_nameinquery("www.example.test.", T_A, C_IN, m, m + len),
		    res_nameinquery("other.example.test", T_A, C_IN, m, m + len));
		break;
	case 2:
		len = mkq1(m, "ftp.example.test", T_MX, C_IN, ns_o_query);
		((HEADER *)m)->qdcount = htons(2);
		{
			unsigned char *p = m + len;
			int n = dn_comp("www.example.test", p, 256, NULL, NULL);

			p += n;
			ns_put16(T_A, p); p += 2;
			ns_put16(C_IN, p); p += 2;
			len = (int)(p - m);
		}
		printf("RN02 second=%d first=%d absent=%d trunc=%d\n",
		    res_nameinquery("www.example.test", T_A, C_IN, m, m + len),
		    res_nameinquery("ftp.example.test", T_MX, C_IN, m, m + len),
		    res_nameinquery("x.example.test", T_A, C_IN, m, m + len),
		    res_nameinquery("www.example.test", T_A, C_IN, m, m + len - 2));
		break;
	case 3:
		len = mkq1(m, "www.example.test", T_A, C_IN, ns_o_query);
		((HEADER *)m)->qdcount = htons(2);
		m[len] = 0xc0; m[len + 1] = 12;
		ns_put16(T_A, m + len + 2);
		ns_put16(C_IN, m + len + 4);
		printf("RN03 comp=%d len=%d\n",
		    res_nameinquery("www.example.test", T_A, C_IN, m, m + len + 6),
		    len + 6);
		break;
	case 4:
		len = mkq1(m, "www.example.test", T_A, C_IN, ns_o_query);
		printf("RN04 hdr=%d mid=%d short=%d\n",
		    res_nameinquery("a", T_A, C_IN, m, m + 12),
		    res_nameinquery("www.example.test", T_A, C_IN, m, m + 20),
		    res_nameinquery("www.example.test", T_A, C_IN, m, m + len - 1));
		break;
	case 5:
		len = mkq1(m, "www.example.test", T_A, C_IN, ns_o_query);
		len2 = mkq1(m2, "www.example.test", T_A, C_IN, ns_o_query);
		r = res_queriesmatch(m, m + len, m2, m2 + len2);
		((HEADER *)m2)->id = htons(0x9999);
		printf("RN05 same=%d diffid=%d", r,
		    res_queriesmatch(m, m + len, m2, m2 + len2));
		len2 = mkq1(m2, "www.example.test", T_MX, C_IN, ns_o_query);
		printf(" type=%d", res_queriesmatch(m, m + len, m2, m2 + len2));
		((HEADER *)m2)->qdcount = 0;
		printf(" zero=%d", res_queriesmatch(m, m + len, m2, m2 + len2));
		printf(" trunc=%d\n", res_queriesmatch(m, m + len, m2, m2 + 5));
		break;
	case 6:
		len = mkq1(m, "a.test", T_A, C_IN, ns_o_update);
		len2 = mkq1(m2, "b.test", T_MX, C_CHAOS, ns_o_update);
		printf("RN06 upd=%d\n",
		    res_queriesmatch(m, m + len, m2, m2 + len2));
		break;
	case 7:
		len = mkq1(m, "www.example.test", T_A, C_IN, ns_o_query);
		printf("RN07 null=%d\n",
		    res_nameinquery(NULL, T_A, C_IN, m, m + len));
		break;
	default:
		break;
	}
}

static void
probe_nameinq(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "RN";
		forked(case_nameinq);
	}
}

/* SE: rcode -> h_errno mapping and res_nsend argument/error edges. */

static void
case_rcode(void)
{
	struct __res_state st;
	unsigned char qbuf[1024], ans[2048];
	char trace[1024];
	int qlen, r, e, mode = 0, useq = 0, rc = -1;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1: mode = 12; break;	/* REFUSED */
	case 2: mode = 13; break;	/* NOTIMP */
	case 3: mode = 9; break;		/* SERVFAIL */
	case 4: mode = 6; break;		/* NXDOMAIN */
	case 5: mode = 7; break;		/* NOERROR, no answer */
	case 6: mode = 12; useq = 1; break;	/* raw nsend, REFUSED */
	case 7: mode = 9; useq = 1; break;	/* raw nsend, SERVFAIL */
	case 8: mode = 4; break;		/* silent server -> timeout */
	case 9: mode = -1; break;	/* nscount 0 */
	case 10: mode = 0; break;	/* anslen 0 */
	case 11: mode = 0; break;	/* NULL answer buffer */
	case 12: mode = 0; break;	/* NULL answer buffer, anslen 11 */
	case 13: mode = 0; break;	/* NULL answer buffer, anslen 12 */
	default: break;
	}
	if (mode >= 0 && start_server(mode) != 0) {
		printf("SE%02d setup-fail\n", cur_id);
		return;
	}
	res_ninit(&st);
	if (mode >= 0) setup_state(&st);
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
	    ns_c_in, ns_t_a, NULL, 0, NULL, qbuf, sizeof(qbuf));
	if (cur_id == 9) res_setservers(&st, NULL, 0);
	h_errno = 77; st.res_h_errno = 88;
	errno = 0;
	if (useq)
		r = res_nsend(&st, qbuf, qlen, ans, sizeof(ans));
	else if (cur_id == 10)
		r = res_nsend(&st, qbuf, qlen, ans, 0);
	else if (cur_id == 11)
		r = res_nsend(&st, qbuf, qlen, NULL, sizeof(ans));
	else if (cur_id == 12)
		r = res_nsend(&st, qbuf, qlen, NULL, 11);
	else if (cur_id == 13)
		r = res_nsend(&st, qbuf, qlen, NULL, 12);
	else
		r = res_nquery(&st, "www.example.test", ns_c_in, ns_t_a,
		    ans, sizeof(ans));
	e = errno;
	if (r >= 12 && cur_id <= 10) rc = ans[3] & 0xf;
	if (mode >= 0)
		stop_server(trace, sizeof(trace));
	else
		trace[0] = '\0';
	printf("SE%02d r=%d errno=%d h=%d rhe=%d rc=%d trace=[%s]\n",
	    cur_id, r, e, h_errno, st.res_h_errno, rc, trace);
	res_ndestroy(&st);
}

static void
probe_rcode(void)
{
	int i;

	for (i = 1; i <= 13; i++) {
		cur_id = i;
		fork_label = "SE";
		forked(case_rcode);
	}
}

/* TF: EDNS0 OPT carried into the TCP retry after a truncated UDP reply. */

static void
case_ednstcp(void)
{
	struct __res_state st;
	unsigned char q[1024], buf[1024], ans[2048], tq[1024];
	char summary[512];
	int qlen, sl, r, e, tl, tarc = -1, topt = -1, qend;

	if (start_srv2(20) != 0) {
		printf("TF%02d setup-fail\n", cur_id);
		return;
	}
	res_ninit(&st);
	setup_state(&st);
	if (cur_id == 2) st.options |= RES_IGNTC;
	if (cur_id == 3) st.options |= RES_USEVC;
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
	    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
	memcpy(buf, q, (size_t)qlen);
	sl = res_nopt(&st, qlen, buf, sizeof(buf), 1232);
	errno = 0;
	r = res_nsend(&st, buf, sl, ans, sizeof(ans));
	e = errno;
	stop_srv2(summary, sizeof(summary));
	tl = cap_first('T', tq, sizeof(tq));
	if (tl >= 12) {
		tarc = ns_get16(tq + 10);
		qend = dn_skipname(tq + 12, tq + tl);
		if (qend > 0) {
			qend += 12 + 4;
			if (qend + 1 < tl) topt = ns_get16(tq + qend) == T_OPT;
		}
	}
	printf("TF%02d r=%d errno=%d sl=%d tcp=%d tarc=%d topt=%d trace=[%s]\n",
	    cur_id, r, e, sl, tl, tarc, topt, summary);
	res_ndestroy(&st);
}

static void
probe_ednstcp(void)
{
	int i;

	for (i = 1; i <= 3; i++) {
		cur_id = i;
		fork_label = "TF";
		forked(case_ednstcp);
	}
}

/* TL: __res_state identity across threads, fresh _res initialization. */

static char exe_path[4096];
static struct __res_state *tl_state[2];

static void *
tl_capture(void *arg)
{
	long i = (long)arg;

	tl_state[i] = __res_state();
	return (NULL);
}

static void *
tl_zero(void *arg)
{
	struct __res_state *s = __res_state();
	struct __res_state *g = (struct __res_state *)dlsym(RTLD_DEFAULT, "_res");

	(void)arg;
	printf("TL03 zero=%lu ext=%d vc=%d stable=%d glob=%d\n",
	    s->options, s->_u._ext.ext != NULL, s->_vcsock,
	    __res_state() == s, s == g);
	return (NULL);
}

static void *
tl_init(void *arg)
{
	struct __res_state *s = __res_state();
	struct __res_state *g = (struct __res_state *)dlsym(RTLD_DEFAULT, "_res");
	unsigned long before = g->options & RES_INIT;
	int r;

	(void)arg;
	r = res_init();
	printf("TL04 r=%d init=%lu before=%lu after=%lu\n", r,
	    s->options & RES_INIT, before, g->options & RES_INIT);
	return (NULL);
}

static void
case_fresh(void)
{
	struct __res_state *g = __res_state();
	int r, r2;

	printf("FR01 init=%lu vc=%d ext=%d\n",
	    (unsigned long)(g->options & RES_INIT),
	    g->_vcsock, g->_u._ext.ext != NULL);
	r = res_init();
	printf("FR02 r=%d init=%lu vc=%d ext=%d\n", r,
	    (unsigned long)(g->options & RES_INIT), g->_vcsock,
	    g->_u._ext.ext != NULL);
	r2 = res_init();
	printf("FR03 r=%d\n", r2);
}

static void
case_thread(void)
{
	switch (cur_id) {
	case 1:
	{
		pthread_t th[2];
		struct __res_state *m = __res_state();
		long i;

		for (i = 0; i < 2; i++)
			pthread_create(&th[i], NULL, tl_capture, (void *)i);
		for (i = 0; i < 2; i++)
			pthread_join(th[i], NULL);
		printf("TL01 same=%d t0=%d t1=%d\n", __res_state() == m,
		    tl_state[0] == m, tl_state[1] == m);
		break;
	}
	case 2:
		execl(exe_path, exe_path, "--fresh", NULL);
		printf("TL02 exec-fail\n");
		break;
	case 3:
	{
		pthread_t th;

		pthread_create(&th, NULL, tl_zero, NULL);
		pthread_join(th, NULL);
		break;
	}
	case 4:
	{
		pthread_t th;

		pthread_create(&th, NULL, tl_init, NULL);
		pthread_join(th, NULL);
		break;
	}
	default:
		break;
	}
}

static void
probe_thread(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "TL";
		forked(case_thread);
	}
}

/* RS: which public resolver symbol names exist. */

static void
case_syms(void)
{
	static const char *names[] = {
		"res_9_init", "res_init",
		"res_9_ninit", "res_ninit",
		"res_9_send", "res_send",
		"res_9_nsend", "res_nsend",
		"res_9_query", "res_query",
		"res_9_nquerydomain", "res_nquerydomain",
		"res_9_nameinquery", "res_nameinquery",
		"res_9_queriesmatch", "res_queriesmatch",
		"res_9_setservers", "res_setservers",
		"res_9_vinit", "__res_vinit",
		"res_9_h_errno_set", "__h_errno_set",
		"__res_9_state", "__res_state", "_res", NULL
	};
	char acc[2048];
	size_t o = 0;
	int i;

	acc[0] = '\0';
	for (i = 0; names[i] != NULL; i++) {
		void *p = dlsym(RTLD_DEFAULT, names[i]);

		o += (size_t)snprintf(acc + o, sizeof(acc) - o, "%s=%d ",
		    names[i], p != NULL);
	}
	printf("RS%02d %s\n", cur_id, acc);
}

static void
probe_syms(void)
{
	cur_id = 1;
	fork_label = "RS";
	forked(case_syms);
}

/* IO: res_nisourserver/res_isourserver matching. */

static void
case_io(void)
{
	union res_sockaddr_union u;
	struct sockaddr_in sin, t;
	struct __res_state st;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	memset(&u, 0, sizeof(u));
	u.sin.sin_family = AF_INET;
	u.sin.sin_port = htons(53);
	u.sin.sin_addr.s_addr = htonl(0x7f000001);
	res_setservers(&st, &u, 1);
	sin = u.sin;
	switch (cur_id) {
	case 1:
	{
		int exact, port, addr, fam;

		exact = res_nisourserver(&st, &sin);
		t = sin; t.sin_port = htons(54);
		port = res_nisourserver(&st, &t);
		t = sin; t.sin_addr.s_addr = htonl(0x7f000002);
		addr = res_nisourserver(&st, &t);
		t = sin; t.sin_family = AF_INET6;
		fam = res_nisourserver(&st, &t);
		printf("IO01 exact=%d port=%d addr=%d family=%d\n",
		    exact, port, addr, fam);
		break;
	}
	case 2:
	{
		union res_sockaddr_union v;

		memset(&v, 0, sizeof(v));
		v.sin.sin_family = AF_INET;
		v.sin.sin_port = htons(53);
		v.sin.sin_addr.s_addr = htonl(0x7f000001);
		res_setservers(__res_state(), &v, 1);
		printf("IO02 global=%d nsc=%d\n", res_isourserver(&sin),
		    __res_state()->nscount);
		break;
	}
	case 3:
	{
		int empty;

		res_setservers(&st, NULL, 0);
		empty = res_nisourserver(&st, &sin);
		printf("IO03 empty=%d nsc=%d", empty, st.nscount);
		fflush(stdout);
		printf(" null=%d\n", res_nisourserver(&st, NULL));
		break;
	}
	default:
		break;
	}
	res_ndestroy(&st);
}

static void
probe_io(void)
{
	int i;

	for (i = 1; i <= 3; i++) {
		cur_id = i;
		fork_label = "IO";
		forked(case_io);
	}
}

/* ------------------------------------------------------------------ */
/* AP: resolver helper APIs not pinned before.                        */

static void
case_ap(void)
{
	static const char *const cls[] = {
		"IN", "in", "CH", "CHAOS", "HS", "CLASS1", "CLASS65535",
		"CLASS65536", "CLASS", "CLASSx", "CLASS-1", "bogus", "",
		NULL
	};
	static const char *const typ[] = {
		"A", "a", "MX", "TYPE1", "TYPE65535", "TYPE65536", "TYPE",
		"TYPEz", "TYPE-1", "bogus", "", NULL
	};
	static const char *const mail[] = {
		"", ".", "a", "a.", "a.b", "a@b", "a..b", "*", "a\\ b",
		"a.b.c", "\\", "a\\", "-a.b", "a-.b", NULL
	};
	char acc[2048];
	size_t o;
	int i, ok;
	unsigned v;

	switch (cur_id) {
	case 1:
		o = 0;
		acc[0] = '\0';
		for (i = 0; cls[i] != NULL; i++) {
			ok = -7;
			v = res_nametoclass(cls[i], &ok);
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%s]=%u/%d ", cls[i], v, ok);
		}
		printf("AP01 %s\n", acc);
		break;
	case 2:
		o = 0;
		acc[0] = '\0';
		for (i = 0; typ[i] != NULL; i++) {
			ok = -7;
			v = res_nametotype(typ[i], &ok);
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%s]=%u/%d ", typ[i], v, ok);
		}
		printf("AP02 %s\n", acc);
		break;
	case 3:
		o = 0;
		acc[0] = '\0';
		for (i = 0; mail[i] != NULL; i++)
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%s]=%d ", mail[i], res_mailok(mail[i]));
		printf("AP03 %s\n", acc);
		break;
	case 4:
	{
		struct __res_state st;

		memset(&st, 0, sizeof(st));
		printf("AP04 zero nib=[%s] nib2=[%s] bs=[%s]\n",
		    res_get_nibblesuffix(&st),
		    res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st));
		res_ninit(&st);
		res_ndestroy(&st);
		printf("AP05 closed nib=[%s] nib2=[%s] bs=[%s]\n",
		    res_get_nibblesuffix(&st),
		    res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st));
		break;
	}
	case 6:
		printf("AP06 cls=");
		fflush(stdout);
		ok = -7;
		v = res_nametoclass(NULL, &ok);
		printf("%u/%d typ=", v, ok);
		fflush(stdout);
		ok = -7;
		v = res_nametotype(NULL, &ok);
		printf("%u/%d\n", v, ok);
		break;
	default:
		break;
	}
}

static void
probe_ap(void)
{
	static const int ids[] = { 1, 2, 3, 4, 6 };
	size_t i;

	for (i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
		cur_id = ids[i];
		fork_label = "AP";
		forked(case_ap);
	}
}

/* TH: thread-local resolver state lifetime beyond C277 TL. */

struct th_res {
	struct __res_state *p;
	int stable, zero, init1, init2;
};

static pthread_mutex_t th_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t th_cond = PTHREAD_COND_INITIALIZER;
static int th_ready, th_wait_use;
static struct th_res th_r[2];

static void
th_rendezvous(void)
{
	if (!th_wait_use)
		return;
	pthread_mutex_lock(&th_lock);
	th_ready++;
	pthread_cond_broadcast(&th_cond);
	while (th_ready < 2)
		pthread_cond_wait(&th_cond, &th_lock);
	pthread_mutex_unlock(&th_lock);
}

static void *
th_worker(void *arg)
{
	long i = (long)arg;
	struct th_res *r = &th_r[i];
	struct __res_state *s = __res_state();

	r->p = s;
	r->stable = __res_state() == s;
	r->zero = (s->options == 0) && (s->_u._ext.ext == NULL);
	if (i == 0) {
		r->init1 = res_ninit(s) == 0;
		s->ndots = 9;
		s->options |= RES_ROTATE;
	} else {
		r->init1 = res_ninit(s) == 0;
		res_ndestroy(s);
		r->init2 = res_ninit(s) == 0;
	}
	th_rendezvous();
	return (NULL);
}

static void
case_thread2(void)
{
	pthread_t th[2];
	struct __res_state *m;
	int ndots;
	unsigned long opts;

	switch (cur_id) {
	case 1:
		m = __res_state();
		res_init();
		printf("TH01 res=%d same=%d stable=%d init=%d\n",
		    m == (struct __res_state *)dlsym(RTLD_DEFAULT, "_res"),
		    __res_state() == m, __res_state() == m,
		    (__res_state()->options & RES_INIT) != 0);
		break;
	case 2:
		m = __res_state();
		th_wait_use = 1;
		pthread_create(&th[0], NULL, th_worker, (void *)0);
		pthread_create(&th[1], NULL, th_worker, (void *)1);
		pthread_join(th[0], NULL);
		pthread_join(th[1], NULL);
		th_wait_use = 0;
		printf("TH02 distinct=%d zero=%d%d stable=%d%d main=%d\n",
		    th_r[0].p != th_r[1].p && th_r[0].p != m &&
		    th_r[1].p != m,
		    th_r[0].zero, th_r[1].zero,
		    th_r[0].stable, th_r[1].stable,
		    __res_state() == m);
		break;
	case 3:
		m = __res_state();
		res_init();
		ndots = m->ndots;
		opts = m->options;
		th_wait_use = 0;
		pthread_create(&th[0], NULL, th_worker, (void *)0);
		pthread_join(th[0], NULL);
		printf("TH03 threadinit=%d unchanged=%d\n", th_r[0].init1,
		    m->ndots == ndots && m->options == opts);
		break;
	case 4:
		th_wait_use = 0;
		pthread_create(&th[0], NULL, th_worker, (void *)1);
		pthread_join(th[0], NULL);
		printf("TH04 init1=%d init2=%d stable=%d\n",
		    th_r[1].init1, th_r[1].init2, th_r[1].stable);
		break;
	default:
		break;
	}
}

static void
probe_thread2(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "TH";
		forked(case_thread2);
	}
}

/* ND: res_nsend argument and error mapping beyond C277 SE. */

static void
case_nsend2(void)
{
	struct __res_state st;
	unsigned char q[1024], ans[2048], big[65536];
	char trace[1024];
	int qlen, r, e, stopped = 0;

	memset(&st, 0, sizeof(st));
	if (cur_id == 2 || cur_id == 3 || cur_id == 4 || cur_id == 5 ||
	    cur_id == 6 || cur_id == 9) {
		int mode = (cur_id == 4) ? 4 : (cur_id == 9 ? 5 : 0);

		if (start_server(mode) != 0) {
			printf("ND%02d setup-fail\n", cur_id);
			return;
		}
	}
	res_ninit(&st);
	if (cur_id == 2 || cur_id == 3 || cur_id == 4 || cur_id == 5 ||
	    cur_id == 6 || cur_id == 9)
		setup_state(&st);
	if (cur_id == 7 || cur_id == 8) {
		union res_sockaddr_union u;

		memset(&u, 0, sizeof(u));
		u.sin.sin_family = AF_INET;
		u.sin.sin_addr.s_addr = htonl(0x7f000001);
		u.sin.sin_port = htons(1);
		res_setservers(&st, &u, 1);
		st.retry = 1;
		st.retrans = 1;
	}
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
	    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
	errno = 0;
	switch (cur_id) {
	case 1:
		r = res_nsend(&st, NULL, qlen, ans, sizeof(ans));
		break;
	case 2:
		r = res_nsend(&st, q, 0, ans, sizeof(ans));
		stop_server(trace, sizeof(trace));
		stopped = 1;
		break;
	case 3:
		r = res_nsend(&st, q, 11, ans, sizeof(ans));
		stop_server(trace, sizeof(trace));
		stopped = 1;
		break;
	case 4:
		((HEADER *)q)->qdcount = 0;
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
		stop_server(trace, sizeof(trace));
		stopped = 1;
		break;
	case 5:
		r = res_nsend(&st, q, qlen, ans, 12);
		stop_server(trace, sizeof(trace));
		stopped = 1;
		break;
	case 6:
		r = res_nsend(&st, q, qlen, big, (int)sizeof(big));
		stop_server(trace, sizeof(trace));
		stopped = 1;
		break;
	case 7:
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
		break;
	case 8:
		st.options |= RES_USEVC;
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
		break;
	case 9:
		st.options |= RES_IGNTC;
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
		stop_server(trace, sizeof(trace));
		stopped = 1;
		break;
	case 10:
		r = res_nsend(NULL, q, qlen, ans, sizeof(ans));
		break;
	case 11:
		r = res_nsend(&st, q, qlen, ans, -1);
		break;
	default:
		r = -2;
		break;
	}
	e = errno;
	if (!stopped) trace[0] = '\0';
	printf("ND%02d r=%d errno=%d trace=[%s]\n", cur_id, r, e, trace);
	res_ndestroy(&st);
}

static void
probe_nsend2(void)
{
	int i;

	for (i = 1; i <= 11; i++) {
		cur_id = i;
		fork_label = "ND";
		forked(case_nsend2);
	}
}

/* CF: resolver-config parsing edges through dns_open(file). */

static void
zconf_domains_hex(const char *tag, dns_handle_t h, int max)
{
	char acc[4096];
	size_t o = 0;
	int i, n = (int)dns_search_list_count(h);

	acc[0] = '\0';
	for (i = 0; i < max; i++) {
		const char *d = dns_search_list_domain(h, (uint32_t)i);

		o += (size_t)snprintf(acc + o, sizeof(acc) - o, " d%d=", i);
		if (d == NULL)
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "null");
		else
			o += (size_t)snprintf(acc + o, sizeof(acc) - o, "%s",
			    hexstr(d, strlen(d)));
	}
	printf("%s n=%d%s\n", tag, n, acc);
}

static void
cf_search_trace(const char *tag, const char *extra, const char *name)
{
	char path[64], text[512], trace[4096];
	dns_handle_t h;
	struct sockaddr from;
	uint32_t fromlen = sizeof(from);
	char buf[2048];
	int32_t r;

	if (start_server(6) != 0) {
		printf("%s setup-fail\n", tag);
		return;
	}
	snprintf(text, sizeof(text), "port %d\nnameserver 127.0.0.1\n%s",
	    srv_port, extra);
	if (zconf_write(path, sizeof(path), text) != 0) {
		printf("%s conf-fail\n", tag);
		stop_server(trace, sizeof(trace));
		return;
	}
	h = dns_open(path);
	unlink(path);
	errno = 0;
	r = dns_search(h, name, ns_c_in, T_A, buf, sizeof(buf), &from,
	    &fromlen);
	printf("%s r=%d errno=%d trace=[", tag, r, errno);
	stop_server(trace, sizeof(trace));
	printf("%s]\n", trace);
	dns_free(h);
}

static void
cf_domains(const char *tag, const char *text, int max)
{
	char path[64];
	dns_handle_t h;

	if (zconf_write(path, sizeof(path), text) != 0) {
		printf("%s conf-fail\n", tag);
		return;
	}
	h = dns_open(path);
	unlink(path);
	if (h == NULL) {
		printf("%s open-fail\n", tag);
		return;
	}
	zconf_domains_hex(tag, h, max);
	dns_free(h);
}

static void
cf_servers(const char *tag, const char *text)
{
	char path[64];
	dns_handle_t h;

	if (zconf_write(path, sizeof(path), text) != 0) {
		printf("%s conf-fail\n", tag);
		return;
	}
	h = dns_open(path);
	unlink(path);
	if (h == NULL) {
		printf("%s open-fail\n", tag);
		return;
	}
	zconf_servers(tag, h);
	dns_free(h);
}

static void
case_conf3(void)
{
	switch (cur_id) {
	case 1:
		cf_search_trace("CF01", "options ndots:99\nsearch example.test\n",
		    "www.example");
		break;
	case 2:
		cf_search_trace("CF02", "options ndots:15\nsearch example.test\n",
		    "www.example");
		break;
	case 3:
		cf_search_trace("CF03", "options ndots:-5\nsearch example.test\n",
		    "www.example");
		break;
	case 4:
		cf_search_trace("CF04", "options ndots:0\nsearch example.test\n",
		    "www.example");
		break;
	case 5:
		cf_search_trace("CF05",
		    "options ndots:1\noptions ndots:3\nsearch example.test\n",
		    "a.b");
		break;
	case 6:
		cf_domains("CF06", "search a.example\r\nsearch b.example\r\n", 3);
		break;
	case 7:
		cf_domains("CF07", "search\ta.example\tb.example\n", 3);
		break;
	case 8:
		cf_domains("CF08", "search s0.example\nsearch s1.example\n"
		    "search s2.example\nsearch s3.example\n"
		    "search s4.example\nsearch s5.example\n"
		    "search s6.example\nsearch s7.example\n"
		    "search s8.example\nsearch s9.example\n", 10);
		break;
	case 9:
		cf_servers("CF09", "nameserver 127.0.0.1\n"
		    "nameserver 127.0.0.2\nnameserver 127.0.0.3\n"
		    "nameserver 127.0.0.4\nnameserver 127.0.0.5\n");
		break;
	case 10:
		cf_servers("CF10", "port abc\nnameserver 127.0.0.1\n");
		break;
	case 11:
		cf_servers("CF11", "port 70000\nnameserver 127.0.0.1\n");
		break;
	default:
		break;
	}
}

static void
probe_conf3(void)
{
	int i;

	for (i = 1; i <= 11; i++) {
		cur_id = i;
		fork_label = "CF";
		forked(case_conf3);
	}
}

/* ------------------------------------------------------------------ */
/* C319: dns_* utility APIs, res_debug output, ns_find_tsig, byte     */
/* helpers, fork/h_errno state edges, res_nsend argument edges and    */
/* res_findzonecut's NXDOMAIN path.                                   */

static FILE *
ms_open(char **buf, size_t *len)
{
	*buf = NULL;
	*len = 0;
	return open_memstream(buf, len);
}

static void
ms_show(const char *tag, FILE *f, char **buf)
{
	char *s;
	char *p;

	if (f != NULL) fclose(f);
	s = *buf;
	if (s == NULL) s = "";
	for (p = s; *p; p++)
		if (*p == '\n') *p = '|';
	printf("%s out=[%s]\n", tag, s);
	free(*buf);
	*buf = NULL;
}

static void
ms_scrub(char *s, const char *from, const char *to)
{
	char *p;
	size_t fl = strlen(from), tl = strlen(to);

	if (fl == 0 || tl > fl) return;
	while ((p = strstr(s, from)) != NULL) {
		memcpy(p, to, tl);
		memmove(p + tl, p + fl, strlen(p + fl) + 1);
	}
}

static void
case_dv(void)
{
	char path[64];
	char acc[4096];
	char *ms = NULL;
	size_t ml = 0;
	size_t o;
	FILE *f;
	int i, r;
	uint16_t n;
	dns_handle_t h;

	switch (cur_id) {
	case 1: {
		static const uint16_t cv[] = {
			0, 1, 3, 4, 254, 255, 65000, 65535
		};
		static const char *const cn[] = {
			"IN", "in", "CS", "CH", "CHAOS", "HS", "NONE", "ANY",
			"CLASS65000", "bogus", "", NULL
		};

		o = 0;
		acc[0] = '\0';
		for (i = 0; i < (int)(sizeof(cv) / sizeof(cv[0])); i++)
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%u]=%s ", cv[i], dns_class_string(cv[i]));
		for (i = 0; cn[i] != NULL; i++) {
			n = 0xdead;
			r = dns_class_number(cn[i], &n);
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%s]=%d/%u ", cn[i], r, n);
		}
		printf("DV01 %s\n", acc);
		break;
	}
	case 2: {
		static const uint16_t tv[] = {
			0, 1, 2, 5, 6, 15, 16, 250, 252, 255, 65000
		};
		static const char *const tn[] = {
			"A", "a", "MX", "SOA", "TSIG", "TXT", "TYPE65000",
			"bogus", "", NULL
		};

		o = 0;
		acc[0] = '\0';
		for (i = 0; i < (int)(sizeof(tv) / sizeof(tv[0])); i++)
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%u]=%s ", tv[i], dns_type_string(tv[i]));
		for (i = 0; tn[i] != NULL; i++) {
			n = 0xdead;
			r = dns_type_number(tn[i], &n);
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%s]=%d/%u ", tn[i], r, n);
		}
		printf("DV02 %s\n", acc);
		break;
	}
	case 3:
		if (zconf_write(path, sizeof(path),
		    "nameserver 127.0.0.1\n") != 0) {
			printf("DV03 conf-fail\n");
			break;
		}
		h = dns_open(path);
		unlink(path);
		if (h == NULL) {
			printf("DV03 open-fail\n");
			break;
		}
		printf("DV03 def=%u", dns_get_buffer_size(h));
		dns_set_buffer_size(h, 4096);
		printf(" set=%u", dns_get_buffer_size(h));
		dns_set_buffer_size(h, 0);
		printf(" zero=%u", dns_get_buffer_size(h));
		dns_set_buffer_size(h, 1);
		printf(" one=%u", dns_get_buffer_size(h));
		dns_set_buffer_size(h, 0xffffffffU);
		printf(" max=%u\n", dns_get_buffer_size(h));
		dns_free(h);
		break;
	case 4: {
		static const unsigned char qb[] = {
			3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l',
			'e', 4, 't', 'e', 's', 't', 0, 0, 1, 0, 1
		};
		static const int lens[] = { 0, 1, 5, 17, 18, 19, 21, 22, 23 };

		o = 0;
		acc[0] = '\0';
		for (i = 0; i < (int)(sizeof(lens) / sizeof(lens[0])); i++) {
			dns_question_t *qq = dns_parse_question(
			    (const char *)qb, (uint32_t)lens[i]);

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "l%d=", lens[i]);
			if (qq == NULL)
				o += (size_t)snprintf(acc + o, sizeof(acc) - o,
				    "- ");
			else
				o += (size_t)snprintf(acc + o, sizeof(acc) - o,
				    "[%s]/%u/%u ", qq->name, qq->dnstype,
				    qq->dnsclass);
			dns_free_question(qq);
		}
		printf("DV04 %s\n", acc);
		break;
	}
	case 5: {
		static const unsigned char rb[] = {
			3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l',
			'e', 4, 't', 'e', 's', 't', 0, 0, 1, 0, 1, 0, 0, 1,
			44, 0, 4, 192, 0, 2, 9
		};
		static const int lens[] = { 0, 1, 18, 20, 25, 27, 31, 32 };

		o = 0;
		acc[0] = '\0';
		for (i = 0; i < (int)(sizeof(lens) / sizeof(lens[0])); i++) {
			dns_resource_record_t *rr = dns_parse_resource_record(
			    (const char *)rb, (uint32_t)lens[i]);

			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "l%d=", lens[i]);
			if (rr == NULL) {
				o += (size_t)snprintf(acc + o, sizeof(acc) - o,
				    "- ");
				continue;
			}
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "[%s]/%u/%u/%u/%s ", rr->name, rr->dnstype,
			    rr->dnsclass, rr->ttl,
			    rr->dnstype == ns_t_a && rr->data.A != NULL ?
			    inet_ntoa(rr->data.A->addr) : "-");
			dns_free_resource_record(rr);
		}
		printf("DV05 %s\n", acc);
		break;
	}
	case 6: {
		static const unsigned char pb[] = {
			0x12, 0x34, 0x81, 0x80, 0, 1, 0, 1, 0, 0, 0, 0,
			3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l',
			'e', 4, 't', 'e', 's', 't', 0, 0, 1, 0, 1,
			0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 1, 44, 0, 4,
			192, 0, 2, 9
		};
		dns_reply_t *rep = dns_parse_packet((const char *)pb,
		    (uint32_t)sizeof(pb));

		printf("DV06 rep=%d", rep != NULL);
		if (rep != NULL) {
			printf(" status=%u xid=%u flags=%u qd=%u an=%u",
			    rep->status, rep->header->xid, rep->header->flags,
			    rep->header->qdcount, rep->header->ancount);
			printf(" q0=[%s]/%u/%u a0=[%s]/%u/%u/%u",
			    rep->question[0]->name, rep->question[0]->dnstype,
			    rep->question[0]->dnsclass,
			    rep->answer[0]->name, rep->answer[0]->dnstype,
			    rep->answer[0]->dnsclass, rep->answer[0]->ttl);
		}
		printf("\n");
		if (rep != NULL) {
			f = ms_open(&ms, &ml);
			dns_print_reply(rep, f, 0xffff);
			ms_show("DV06p", f, &ms);
			f = ms_open(&ms, &ml);
			dns_print_reply(rep, f,
			    DNS_PRINT_XID | DNS_PRINT_ANSWER);
			ms_show("DV06m", f, &ms);
			dns_free_reply(rep);
		}
		{
			dns_reply_t *bad = dns_parse_packet((const char *)pb,
			    11);

			printf("DV07 short=%d\n", bad != NULL);
			dns_free_reply(bad);
		}
		break;
	}
	case 8:
		if (zconf_write(path, sizeof(path),
		    "port 5301\nnameserver 127.0.0.1\n"
		    "nameserver 192.0.2.1\nsearch a.example b.example\n"
		    "options ndots:2 rotate\n") != 0) {
			printf("DV08 conf-fail\n");
			break;
		}
		h = dns_open(path);
		unlink(path);
		if (h == NULL) {
			printf("DV08 open-fail\n");
			break;
		}
		f = ms_open(&ms, &ml);
		dns_print_handle(h, f);
		fclose(f);
		ms_scrub(ms, path, "<conf>");
		ms_show("DV08", NULL, &ms);
		dns_free(h);
		break;
	default:
		break;
	}
}

static void
probe_dv(void)
{
	static const int ids[] = { 1, 2, 3, 4, 5, 6, 8 };
	size_t i;

	for (i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
		cur_id = ids[i];
		fork_label = "DV";
		forked(case_dv);
	}
}

static void
case_db(void)
{
	static const unsigned char pb[] = {
		0x12, 0x34, 0x81, 0x80, 0, 1, 0, 1, 0, 0, 0, 0,
		3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e',
		4, 't', 'e', 's', 't', 0, 0, 1, 0, 1,
		0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 1, 44, 0, 4, 192, 0, 2, 9
	};
	struct __res_state st;
	char *ms = NULL;
	size_t ml = 0;
	FILE *f;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:
		f = ms_open(&ms, &ml);
		st.options = 0;
		fp_resstat(&st, f);
		st.options = RES_INIT | RES_ROTATE | RES_USEVC | RES_DEFNAMES |
		    RES_DNSRCH | RES_DEBUG | RES_USE_DNSSEC;
		fp_resstat(&st, f);
		st.options = 0xffffffffUL;
		fp_resstat(&st, f);
		ms_show("DB01", f, &ms);
		break;
	case 2:
		f = ms_open(&ms, &ml);
		res_pquery(&st, pb, (int)sizeof(pb), f);
		ms_show("DB02", f, &ms);
		break;
	case 3:
		st.pfcode = RES_PRF_HEAD1;
		f = ms_open(&ms, &ml);
		res_pquery(&st, pb, (int)sizeof(pb), f);
		ms_show("DB03h1", f, &ms);
		st.pfcode = RES_PRF_ANS;
		f = ms_open(&ms, &ml);
		res_pquery(&st, pb, (int)sizeof(pb), f);
		ms_show("DB03an", f, &ms);
		st.pfcode = RES_PRF_HEAD2 | RES_PRF_QUES;
		f = ms_open(&ms, &ml);
		res_pquery(&st, pb, (int)sizeof(pb), f);
		ms_show("DB03h2q", f, &ms);
		break;
	case 4:
		f = ms_open(&ms, &ml);
		res_pquery(&st, pb, 5, f);
		ms_show("DB04a", f, &ms);
		f = ms_open(&ms, &ml);
		res_pquery(&st, pb, 0, f);
		ms_show("DB04b", f, &ms);
		break;
	default:
		break;
	}
}

static void
probe_db(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "DB";
		forked(case_db);
	}
}

static int
tsig_build(unsigned char *b, int with_a, int with_tsig, int trunc)
{
	HEADER *h = (HEADER *)b;
	int n = 12;

	memset(b, 0, 128);
	h->id = htons(0x1234);
	h->arcount = htons((uint16_t)((with_a ? 1 : 0) + (with_tsig ? 1 : 0)));
	if (with_a) {
		b[n++] = 0;
		ns_put16(T_A, b + n); n += 2;
		ns_put16(ns_c_in, b + n); n += 2;
		ns_put32(0, b + n); n += 4;
		ns_put16(4, b + n); n += 2;
		b[n++] = 192; b[n++] = 0; b[n++] = 2; b[n++] = 9;
	}
	if (with_tsig) {
		b[n++] = 0;
		ns_put16(ns_t_tsig, b + n); n += 2;
		ns_put16(ns_c_any, b + n); n += 2;
		ns_put32(0, b + n); n += 4;
		ns_put16(0, b + n); n += 2;
	}
	if (trunc) n -= 3;
	return n;
}

static void
case_ts(void)
{
	unsigned char b[128];
	const unsigned char *p;
	int len, off;

	switch (cur_id) {
	case 1: len = tsig_build(b, 0, 0, 0); break;
	case 2: len = tsig_build(b, 1, 0, 0); break;
	case 3: len = tsig_build(b, 0, 1, 0); break;
	case 4: len = tsig_build(b, 1, 1, 0); break;
	case 5: len = tsig_build(b, 0, 1, 1); break;
	default:
		memset(b, 0, 12);
		len = 12;
		break;
	}
	p = ns_find_tsig(b, b + len);
	off = (p == NULL) ? -1 : (int)(p - b);
	printf("TS%02d len=%d off=%d\n", cur_id, len, off);
}

static void
probe_ts(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "TS";
		forked(case_ts);
	}
}

static void
case_by(void)
{
	unsigned char b[16];

	memset(b, 0xaa, sizeof(b));
	switch (cur_id) {
	case 1:
		putshort(0x1234, b);
		putshort(0xffff, b + 2);
		printf("BY01 %02x%02x %02x%02x\n", b[0], b[1], b[2], b[3]);
		break;
	case 2:
		putlong(0x89abcdefUL, b);
		putlong(0, b + 4);
		printf("BY02 %02x%02x%02x%02x %02x%02x%02x%02x\n", b[0],
		    b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
		break;
	default:
		break;
	}
}

static void
probe_by(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "BY";
		forked(case_by);
	}
}

static int th3_out[2];

static void *
th3_herr(void *arg)
{
	(void)arg;
	th3_out[0] = h_errno;
	h_errno = 9;
	th3_out[1] = h_errno;
	return (NULL);
}

static void
case_th3(void)
{
	switch (cur_id) {
	case 1: {
		pthread_t t;

		th3_out[0] = -1;
		th3_out[1] = -1;
		h_errno = 7;
		pthread_create(&t, NULL, th3_herr, NULL);
		pthread_join(t, NULL);
		printf("TH05 thread=[%d,%d] main=%d\n", th3_out[0],
		    th3_out[1], h_errno);
		break;
	}
	case 2: {
		struct __res_state *m = __res_state();
		int fd[2], v = -1, nd, same;
		unsigned long op;
		pid_t pid;

		res_init();
		nd = m->ndots;
		op = m->options;
		pipe(fd);
		pid = fork();
		if (pid == 0) {
			close(fd[0]);
			m->ndots = 7;
			m->options |= RES_DEBUG;
			v = (m->ndots == 7) &&
			    ((m->options & RES_DEBUG) != 0);
			(void)!write(fd[1], &v, sizeof(v));
			_exit(0);
		}
		close(fd[1]);
		(void)!read(fd[0], &v, sizeof(v));
		close(fd[0]);
		waitpid(pid, NULL, 0);
		same = (m->ndots == nd) && (m->options == op);
		printf("TH06 child=%d parent_same=%d\n", v, same);
		break;
	}
	default:
		break;
	}
}

static void
probe_th3(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "TH";
		forked(case_th3);
	}
}

static void
case_nsend3(void)
{
	struct __res_state st;
	unsigned char q[64], ans[512];
	char trace[4096];
	int qlen, r, e, anslen = (int)sizeof(ans);

	if (start_server(0) != 0) {
		printf("ND%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test", ns_c_in,
	    T_A, NULL, 0, NULL, q, sizeof(q));
	switch (cur_id) {
	case 12: anslen = 0; break;
	case 13: qlen = 0; break;
	case 14: qlen = 1; break;
	case 15: qlen = 11; break;
	case 16: qlen = 12; break;
	default: break;
	}
	errno = 0;
	r = res_nsend(&st, q, qlen, ans, anslen);
	e = errno;
	stop_server(trace, sizeof(trace));
	printf("ND%02d qlen=%d anslen=%d r=%d errno=%d trace=[%s]\n",
	    cur_id, qlen, anslen, r, e, trace);
	res_ndestroy(&st);
}

static void
probe_nsend3(void)
{
	int i;

	for (i = 12; i <= 16; i++) {
		cur_id = i;
		fork_label = "ND";
		forked(case_nsend3);
	}
}

static void
case_fz(void)
{
	struct __res_state st;
	union res_sockaddr_union u[4];
	char zname[NS_MAXDNAME];
	char trace[4096];
	int r, e;

	if (start_server(6) != 0) {
		printf("FZ%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	zname[0] = '\0';
	errno = 0;
	r = res_findzonecut2(&st, "www.example.test", ns_c_in, 0, zname,
	    sizeof(zname), u, 4);
	e = errno;
	stop_server(trace, sizeof(trace));
	printf("FZ%02d r=%d errno=%d z=[%s] trace=[%s]\n", cur_id, r, e,
	    zname, trace);
	res_ndestroy(&st);
}

static void
probe_fz(void)
{
	cur_id = 1;
	fork_label = "FZ";
	forked(case_fz);
}

static void
case_syms2(void)
{
	static const char *names[] = {
		"res_9_findzonecut", "res_findzonecut",
		"res_9_findzonecut2", "res_findzonecut2",
		"res_9_ns_find_tsig", "ns_find_tsig",
		"res_9_fp_resstat", "fp_resstat",
		"res_9_pquery", "res_pquery",
		"res_9_getshort", "_getshort",
		"res_9_getlong", "_getlong",
		"res_9_putshort", "putshort",
		"res_9_putlong", "putlong",
		"dns_class_number", "dns_class_string",
		"dns_type_number", "dns_type_string",
		"dns_get_buffer_size", "dns_set_buffer_size",
		"dns_parse_packet", "dns_parse_question",
		"dns_parse_resource_record", "dns_print_handle",
		"dns_print_question", "dns_print_reply",
		"dns_print_resource_record", "dns_free_question",
		"dns_free_resource_record", "dns_free_reply",
		"dns_set_debug", NULL
	};
	char acc[2048];
	size_t o = 0;
	int i;

	acc[0] = '\0';
	for (i = 0; names[i] != NULL; i++) {
		void *p = dlsym(RTLD_DEFAULT, names[i]);

		o += (size_t)snprintf(acc + o, sizeof(acc) - o, "%s=%d ",
		    names[i], p != NULL);
	}
	printf("SY2%02d %s\n", cur_id, acc);
}

static void
probe_syms2(void)
{
	cur_id = 1;
	fork_label = "SY2";
	forked(case_syms2);
}

/* ------------------------------------------------------------------ */
/* NG: ns_get/put byte helpers and the _ns_flagdata table.             */

static void
case_ng(void)
{
	unsigned char b[8];

	switch (cur_id) {
	case 1:
		memset(b, 0, sizeof(b));
		b[0] = 0x01; b[1] = 0x02; b[2] = 0x03; b[3] = 0x04;
		printf("NG01 g16=%u g32=%lu\n", ns_get16(b), ns_get32(b));
		ns_put16(0xabcd, b);
		ns_put32(0x12345678UL, b + 4);
		printf("NG01 p16=%02x%02x p32=%02x%02x%02x%02x\n",
		    b[0], b[1], b[4], b[5], b[6], b[7]);
		break;
	case 2: {
		char acc[512];
		size_t o = 0;
		int i;

		acc[0] = '\0';
		for (i = 0; i < 16; i++)
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "f%d=%d/%d ", i, _ns_flagdata[i].mask,
			    _ns_flagdata[i].shift);
		printf("NG02 %s\n", acc);
		break;
	}
	default:
		break;
	}
}

static void
probe_ng(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "NG";
		forked(case_ng);
	}
}

/* ------------------------------------------------------------------ */
/* NU2: ns_name_unpack2 with its compression-pointer offset output.    */

static void
case_nu2(void)
{
	static const unsigned char plain[] = {
		3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e',
		4, 't', 'e', 's', 't', 0
	};
	static const unsigned char comp[] = {
		3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e',
		4, 't', 'e', 's', 't', 0, 3, 'f', 't', 'p', 0xc0, 0x00
	};
	static const unsigned char badptr[] = { 3, 'w', 'w', 'w', 0xc0, 0x20 };
	unsigned char msg[64], dst[64], pr[300];
	size_t off = 999;
	int r, len = 0, src = 0, cap = (int)sizeof(dst);

	memset(dst, 0, sizeof(dst));
	switch (cur_id) {
	case 1:
		memcpy(msg, plain, sizeof(plain));
		len = (int)sizeof(plain);
		break;
	case 2:
		memcpy(msg, comp, sizeof(comp));
		len = (int)sizeof(comp);
		src = 18;
		break;
	case 3:
		memcpy(msg, badptr, sizeof(badptr));
		len = (int)sizeof(badptr);
		break;
	case 4:
		msg[0] = 0;
		len = 1;
		break;
	default:
		memcpy(msg, plain, sizeof(plain));
		len = (int)sizeof(plain);
		cap = 4;
		break;
	}
	errno = 0;
	r = ns_name_unpack2(msg, msg + len, msg + src, dst, (size_t)cap,
	    &off);
	pr[0] = '\0';
	if (r >= 0) (void)ns_name_ntop(dst, (char *)pr, sizeof(pr));
	printf("NU2%02d r=%d errno=%d dstlen=%zu dst=[%s]\n", cur_id,
	    r, errno, off, pr);
}

static void
probe_nu2(void)
{
	int i;

	for (i = 1; i <= 5; i++) {
		cur_id = i;
		fork_label = "NU2";
		forked(case_nu2);
	}
}

/* ------------------------------------------------------------------ */
/* MC: ns_makecanon; SD: ns_samedomain/ns_subdomain/ns_samename matrix. */

static void
case_mc(void)
{
	char buf[NS_MAXDNAME], big[NS_MAXDNAME + 8];
	int r;

	snprintf(buf, sizeof(buf), "?");
	switch (cur_id) {
	case 1:
		r = ns_makecanon("www.example.test", buf, sizeof(buf));
		break;
	case 2:
		r = ns_makecanon("www.example.test.", buf, sizeof(buf));
		break;
	case 3:
		r = ns_makecanon("", buf, sizeof(buf));
		break;
	case 4:
		r = ns_makecanon("a..b", buf, sizeof(buf));
		break;
	default:
		memset(big, 'a', sizeof(big) - 1);
		big[sizeof(big) - 1] = '\0';
		big[63] = '.';
		r = ns_makecanon(big, buf, sizeof(buf));
		break;
	}
	printf("MC%02d r=%d buf=[%s]\n", cur_id, r, buf);
}

static void
probe_mc(void)
{
	int i;

	for (i = 1; i <= 5; i++) {
		cur_id = i;
		fork_label = "MC";
		forked(case_mc);
	}
}

static void
case_sd(void)
{
	printf("SD01 same=%d,%d,%d,%d,%d sub=%d,%d,%d,%d name=%d,%d,%d\n",
	    ns_samedomain("a.b", "a.b"),
	    ns_samedomain("a.b", "A.B."),
	    ns_samedomain("a.b", "b"),
	    ns_samedomain("a.b", ""),
	    ns_samedomain(".", "."),
	    ns_subdomain("a.b", "b"),
	    ns_subdomain("a.b", "a.b"),
	    ns_subdomain("b", "a.b"),
	    ns_subdomain("", ""),
	    ns_samename("a.b.", "A.B"),
	    ns_samename("a.b", "b.a"),
	    ns_samename("", "."));
}

static void
probe_sd(void)
{
	cur_id = 1;
	fork_label = "SD";
	forked(case_sd);
}

/* ------------------------------------------------------------------ */
/* LO: loc_aton/loc_ntoa edges.                                       */

static void
case_lo(void)
{
	static const char *in[] = {
		"37 47 0.000 N 122 24 0.000 W 0.00m",
		"0 0 0 N 0 0 0 E 1.00m",
		"90 0 0 S 180 0 0 W -100.00m",
		"garbage",
		"",
		"37 47 N 122 24 W 10m"
	};
	unsigned char lb[32];
	char out[160];
	int i, r;

	for (i = 0; i < 6; i++) {
		memset(lb, 0, sizeof(lb));
		memset(out, 0, sizeof(out));
		errno = 0;
		r = loc_aton(in[i], lb);
		if (r) {
			const char *p = loc_ntoa(lb, out);

			if (p != out) snprintf(out, sizeof(out), "%s", p);
		}
		printf("LO%02d r=%d errno=%d out=[%s]\n", i + 1, r, errno,
		    out);
	}
}

static void
probe_lo(void)
{
	cur_id = 1;
	fork_label = "LO";
	forked(case_lo);
}

/* ------------------------------------------------------------------ */
/* B6: b64_ntop/b64_pton edges.                                        */

static void
case_b6(void)
{
	unsigned char dec[64];
	char enc[128], tin[32];
	int r;

	switch (cur_id) {
	case 1: {
		static const int lens[] = { 0, 1, 2, 3, 4, 5 };
		static const char *src = "fooba";
		int i;

		for (i = 0; i < 6; i++) {
			memset(enc, 0, sizeof(enc));
			r = b64_ntop((const u_char *)src, (size_t)lens[i],
			    enc, sizeof(enc));
			printf("B6%02d len=%d r=%d enc=[%s]\n", i + 1,
			    lens[i], r, enc);
		}
		break;
	}
	case 2:
		memset(enc, 0, sizeof(enc));
		r = b64_ntop((const u_char *)"hello", 5, enc, 4);
		printf("B602 small r=%d enc=[%s]\n", r, enc);
		break;
	case 3: {
		static const char *in[] = {
			"aGVsbG8=", "aGVsbG8", "aGVs\nbG8=", "!!!!", "",
			"YQ==", "YQ", "YQ=", "aGVsbG8=x"
		};
		int i;

		for (i = 0; i < 9; i++) {
			memset(dec, 0xaa, sizeof(dec));
			errno = 0;
			r = b64_pton(in[i], dec, sizeof(dec));
			snprintf(tin, sizeof(tin), "%s", in[i]);
			sanitize(tin);
			printf("B6%02d in=[%s] r=%d errno=%d hex=%s\n",
			    i + 10, tin, r, errno,
			    r > 0 ? hexstr(dec, (size_t)r) : "-");
		}
		break;
	}
	default:
		r = b64_pton("aGVsbG8=", dec, 3);
		printf("B604 tiny r=%d\n", r);
		break;
	}
}

static void
probe_b6(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "B6";
		forked(case_b6);
	}
}

/* ------------------------------------------------------------------ */
/* SP: ns_sprintrr/ns_sprintrrf output shapes.                         */

static int
sp_put_name(unsigned char *b, int n, const char *s)
{
	while (*s) {
		const char *d = strchr(s, '.');
		size_t l = d ? (size_t)(d - s) : strlen(s);

		b[n++] = (unsigned char)l;
		memcpy(b + n, s, l);
		n += (int)l;
		if (d == NULL) break;
		s = d + 1;
	}
	b[n++] = 0;
	return n;
}

static int
sp_build(unsigned char *b)
{
	HEADER *h = (HEADER *)b;
	int n = 12, rd, i;
	static const struct { const char *name; int type; } an[] = {
		{ NULL, T_A }, { NULL, T_MX }, { NULL, T_TXT },
		{ NULL, T_CNAME }, { NULL, 999 }
	};

	memset(b, 0, 512);
	h->id = htons(0x1234);
	h->qr = 1; h->aa = 1; h->rd = 1; h->ra = 1;
	h->qdcount = htons(1);
	h->ancount = htons(4);
	h->arcount = htons(1);
	n = sp_put_name(b, n, "www.example.test");
	ns_put16(T_A, b + n); n += 2;
	ns_put16(ns_c_in, b + n); n += 2;
	for (i = 0; i < 4; i++) {
		b[n++] = 0xc0; b[n++] = 0x0c;
		ns_put16((uint16_t)an[i].type, b + n); n += 2;
		ns_put16(ns_c_in, b + n); n += 2;
		ns_put32(300, b + n); n += 4;
		rd = n;
		n += 2;
		switch (an[i].type) {
		case T_A:
			b[n++] = 192; b[n++] = 0; b[n++] = 2; b[n++] = 9;
			break;
		case T_MX:
			ns_put16(10, b + n); n += 2;
			n = sp_put_name(b, n, "mail.example.test");
			break;
		case T_TXT:
			b[n++] = 5;
			memcpy(b + n, "hello", 5); n += 5;
			break;
		case T_CNAME:
			n = sp_put_name(b, n, "alias.example.test");
			break;
		default:
			b[n++] = 0xab; b[n++] = 0xcd;
			break;
		}
		ns_put16((uint16_t)(n - rd - 2), b + rd);
	}
	b[n++] = 0;
	ns_put16(T_OPT, b + n); n += 2;
	ns_put16(4096, b + n); n += 2;
	ns_put32(0, b + n); n += 4;
	ns_put16(0, b + n); n += 2;
	return n;
}

static void
case_sp(void)
{
	unsigned char b[512];
	ns_msg h;
	ns_rr rr;
	char out[512];
	ns_rr arr;
	int len, i, r, havea = 0;

	len = sp_build(b);
	if (ns_initparse(b, len, &h) < 0) {
		printf("SP00 parse-fail\n");
		return;
	}
	for (i = 0; i < 5; i++) {
		int sect = i < 4 ? ns_s_an : ns_s_ar;

		memset(out, 0, sizeof(out));
		if (ns_parserr(&h, sect, i < 4 ? i : 0, &rr) < 0) {
			printf("SP%02d parse-fail\n", i + 1);
			continue;
		}
		r = ns_sprintrr(&h, &rr, NULL, "", out, sizeof(out));
		printf("SP%02d r=%d out=[%s]\n", i + 1, r, out);
		if (i == 0 && rr.type == T_A) {
			arr = rr;
			havea = 1;
		}
	}
	/* short buffer and a name context, on the last parsed rr */
	memset(out, 0, sizeof(out));
	r = ns_sprintrr(&h, &rr, "ctx.test", "  ", out, 8);
	printf("SP06 r=%d out=[%s]\n", r, out);
	memset(out, 0, sizeof(out));
	r = ns_sprintrrf(b, (size_t)len, "www.example.test", ns_c_in,
	    T_A, 300, havea ? arr.rdata : b, havea ? arr.rdlength : 0,
	    NULL, "", out, sizeof(out));
	printf("SP07 r=%d out=[%s]\n", r, out);
}

static void
probe_sp(void)
{
	cur_id = 1;
	fork_label = "SP";
	forked(case_sp);
}

/* ------------------------------------------------------------------ */
/* PQ: p_query/fp_query on an exactly PACKETSZ message.                */

static int
pq_build(unsigned char *pq)
{
	int n, i;

	memset(pq, 0, PACKETSZ);
	pq[0] = 0x12; pq[1] = 0x34; pq[2] = 0x81; pq[3] = 0x80;
	ns_put16(1, pq + 4);
	ns_put16(30, pq + 6);
	n = 12;
	n = sp_put_name(pq, n, "www.example.test");
	ns_put16(T_A, pq + n); n += 2;
	ns_put16(ns_c_in, pq + n); n += 2;
	for (i = 1; i <= 29; i++) {
		pq[n++] = 0xc0; pq[n++] = 0x0c;
		ns_put16(T_A, pq + n); n += 2;
		ns_put16(ns_c_in, pq + n); n += 2;
		ns_put32(300, pq + n); n += 4;
		ns_put16(4, pq + n); n += 2;
		pq[n++] = 192; pq[n++] = 0; pq[n++] = 2;
		pq[n++] = (unsigned char)i;
	}
	pq[n++] = 0;
	ns_put16(T_TXT, pq + n); n += 2;
	ns_put16(ns_c_in, pq + n); n += 2;
	ns_put32(0, pq + n); n += 4;
	ns_put16(3, pq + n); n += 2;
	pq[n++] = 2; pq[n++] = 'a'; pq[n++] = 'b';
	return n;
}

static void
case_pq(void)
{
	char *ms = NULL;
	size_t ml = 0;
	FILE *f, *tf;
	unsigned char pq[PACKETSZ];
	char cap[8192];
	size_t got;
	int saved, n;

	n = pq_build(pq);
	switch (cur_id) {
	case 1:
		tf = tmpfile();
		if (tf == NULL) {
			printf("PQ01 tmpfile-fail\n");
			return;
		}
		fflush(stdout);
		saved = dup(STDOUT_FILENO);
		dup2(fileno(tf), STDOUT_FILENO);
		p_query(pq);
		fflush(stdout);
		dup2(saved, STDOUT_FILENO);
		close(saved);
		rewind(tf);
		got = fread(cap, 1, sizeof(cap) - 1, tf);
		cap[got] = '\0';
		fclose(tf);
		{
			char *p;

			for (p = cap; *p; p++)
				if (*p == '\n') *p = '|';
		}
		printf("PQ01 len=%d out=[%s]\n", n, cap);
		break;
	case 2:
		f = ms_open(&ms, &ml);
		fp_nquery(pq, 11, f);
		ms_show("PQ02 len11", f, &ms);
		f = ms_open(&ms, &ml);
		fp_nquery(pq, 0, f);
		ms_show("PQ02 len0", f, &ms);
		break;
	default:
		f = ms_open(&ms, &ml);
		fp_query(pq, f);
		ms_show("PQ03 exact", f, &ms);
		break;
	}
}

static void
probe_pq(void)
{
	int i;

	for (i = 1; i <= 3; i++) {
		cur_id = i;
		fork_label = "PQ";
		forked(case_pq);
	}
}

/* ------------------------------------------------------------------ */
/* PN: res_protocolname/res_servicename and the list build/destroy.    */

static const char *
nn(const char *s)
{
	return s ? s : "null";
}

static void
case_pn(void)
{
	const char *a, *b, *c, *d;

	res_buildprotolist();
	printf("PN01 p6=[%s] p17=[%s] p1=[%s] p0=[%s] p999=[%s]\n",
	    nn(res_protocolname(6)), nn(res_protocolname(17)),
	    nn(res_protocolname(1)), nn(res_protocolname(0)),
	    nn(res_protocolname(999)));
	res_destroyprotolist();
	a = res_servicename(53, "udp");
	b = res_servicename(80, "tcp");
	c = res_servicename(9999, "udp");
	d = res_servicename(53, "tcp");
	printf("PN02 s53u=[%s] s80t=[%s] s9999=[%s] s53t=[%s]\n",
	    nn(a), nn(b), nn(c), nn(d));
	res_destroyservicelist();
	printf("PN03 after p6=[%s]\n", nn(res_protocolname(6)));
}

static void
probe_pn(void)
{
	cur_id = 1;
	fork_label = "PN";
	forked(case_pn);
}

/* ------------------------------------------------------------------ */
/* HA: hostalias() and res_hostalias() with a HOSTALIASES file.        */

static void
case_ha(void)
{
	char tmpl[] = "/tmp/c300haXXXXXX";
	int fd = mkstemp(tmpl);
	char b1[256] = "-", b2[256] = "-", b3[256] = "-", b4[256] = "-";
	char b5[256] = "-";
	const char *p;
	struct __res_state st;
	static const char text[] = "foo bar.example.test\nbar baz.example.test\n";

	if (fd < 0) {
		printf("HA01 mkstemp-fail\n");
		return;
	}
	(void)!write(fd, text, sizeof(text) - 1);
	close(fd);
	setenv("HOSTALIASES", tmpl, 1);
	p = hostalias("foo");
	if (p) snprintf(b1, sizeof(b1), "%s", p);
	p = hostalias("bar");
	if (p) snprintf(b2, sizeof(b2), "%s", p);
	p = hostalias("nope");
	if (p) snprintf(b3, sizeof(b3), "%s", p);
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	p = res_hostalias(&st, "foo", b4, sizeof(b4));
	if (p && p != b4) snprintf(b4, sizeof(b4), "%s", p);
	p = res_hostalias(&st, "nope", b5, sizeof(b5));
	if (p && p != b5) snprintf(b5, sizeof(b5), "%s", p);
	printf("HA01 h1=[%s] h2=[%s] h3=[%s] r1=[%s] r2=[%s]\n",
	    b1, b2, b3, b4, b5);
	res_ndestroy(&st);
	unlink(tmpl);
}

static void
probe_ha(void)
{
	cur_id = 1;
	fork_label = "HA";
	forked(case_ha);
}

/* ------------------------------------------------------------------ */
/* EV: resolver-config env/file precedence.                           */

static void
ev_show(const char *tag, dns_handle_t h)
{
	if (h == NULL) {
		printf("%s null\n", tag);
		return;
	}
	printf("%s n=%d d0=[%s] d1=[%s] d2=[%s]\n", tag,
	    dns_search_list_count(h),
	    nn(dns_search_list_domain(h, 0)),
	    nn(dns_search_list_domain(h, 1)),
	    nn(dns_search_list_domain(h, 2)));
	dns_free(h);
}

static void
ev_file(const char *tag, const char *text)
{
	char path[64];
	dns_handle_t h;

	snprintf(path, sizeof(path), "/tmp/c300evXXXXXX");
	if (zconf_write(path, sizeof(path), text) != 0) {
		printf("%s write-fail\n", tag);
		return;
	}
	h = dns_open(path);
	ev_show(tag, h);
	unlink(path);
}

static void
case_ev(void)
{
	switch (cur_id) {
	case 1:
		setenv("LOCALDOMAIN", "env1.test env2.test", 1);
		ev_file("EV01", "search f1.test f2.test\n");
		break;
	case 2:
		ev_file("EV02",
		    "search s1.test\noptions ndots:3\ndomain d2.test\n");
		break;
	case 3:
		ev_file("EV03", "domain d1.test\nsearch s1.test s2.test\n");
		break;
	default:
		ev_file("EV04", "search s1.test s2.test\ndomain d2.test\n");
		break;
	}
}

static void
probe_ev(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "EV";
		forked(case_ev);
	}
}

/* ------------------------------------------------------------------ */
/* T4: thread-local _res lifecycle.                                    */

struct t4_res {
	int ndots;
	unsigned long options;
	int ext_null;
	int init;
};

static void *
t4_worker(void *arg)
{
	struct __res_state *st = __res_state();
	struct t4_res *r = arg;

	r->ndots = st->ndots;
	r->options = st->options;
	r->ext_null = st->_u._ext.ext == NULL;
	r->init = (st->options & RES_INIT) != 0;
	return (NULL);
}

static void *
t4_worker2(void *arg)
{
	struct __res_state *st = __res_state();
	struct t4_res *r = arg;

	res_ninit(st);
	r->ndots = st->ndots;
	r->options = st->options;
	r->ext_null = st->_u._ext.ext == NULL;
	r->init = (st->options & RES_INIT) != 0;
	res_ndestroy(st);
	return (NULL);
}

static void
case_t4(void)
{
	pthread_t t;
	struct t4_res a, b;

	switch (cur_id) {
	case 1:
		memset(&a, -1, sizeof(a));
		pthread_create(&t, NULL, t4_worker, &a);
		pthread_join(t, NULL);
		memset(&b, -1, sizeof(b));
		pthread_create(&t, NULL, t4_worker, &b);
		pthread_join(t, NULL);
		printf("T401 t1 ndots=%d opts=%lu extnull=%d init=%d "
		    "t2 ndots=%d opts=%lu extnull=%d init=%d\n",
		    a.ndots, a.options, a.ext_null, a.init,
		    b.ndots, b.options, b.ext_null, b.init);
		break;
	default:
		res_init();
		{
			int nd = __res_state()->ndots;
			unsigned long op = __res_state()->options;

			memset(&a, -1, sizeof(a));
			pthread_create(&t, NULL, t4_worker2, &a);
			pthread_join(t, NULL);
			printf("T402 main_init=%d same_ndots=%d "
			    "same_opts=%d same_ext=%d thr_init=%d\n",
			    (op & RES_INIT) != 0, nd == __res_state()->ndots,
			    op == __res_state()->options,
			    (__res_state()->_u._ext.ext != NULL),
			    a.init);
		}
		break;
	}
}

static void
probe_t4(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "T4";
		forked(case_t4);
	}
}

/* ------------------------------------------------------------------ */
/* N4: res_nsend/res_nquery/res_nsearch error mapping.                 */

static void
case_n4(void)
{
	struct __res_state st;
	unsigned char q[512], ans[512];
	char trace[2048];
	int qlen, r, e, he, n;

	if (start_server(6) != 0) {
		printf("N4%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	qlen = res_nmkquery(&st, ns_o_query, "www.test.org", ns_c_in, T_A,
	    NULL, 0, NULL, q, sizeof(q));
	errno = 0;
	h_errno = 0;
	switch (cur_id) {
	case 1:
		r = res_nquery(&st, "www.test.org", ns_c_in, T_A, ans,
		    sizeof(ans));
		he = h_errno;
		e = errno;
		printf("N401 r=%d errno=%d herr=%d\n", r, e, he);
		break;
	case 2:
		r = res_nquery(&st, "nosuch.test.org", ns_c_in, T_A, ans,
		    sizeof(ans));
		he = h_errno;
		e = errno;
		printf("N402 r=%d errno=%d herr=%d\n", r, e, he);
		break;
	case 3:
		r = res_nsend(&st, q, qlen, ans, sizeof(ans));
		n = r;
		errno = 0;
		r = res_nsend(&st, q, qlen, ans, n);
		e = errno;
		printf("N403 exact n=%d r=%d errno=%d\n", n, r, e);
		errno = 0;
		r = res_nsend(&st, q, qlen, ans, n - 1);
		printf("N403 short r=%d errno=%d\n", r, errno);
		break;
	case 4:
		strcpy(st.defdname, "test.org");
		st.dnsrch[0] = st.defdname;
		st.dnsrch[1] = NULL;
		st.options |= RES_DNSRCH | RES_DEFNAMES;
		r = res_nsearch(&st, "www", ns_c_in, T_A, ans, sizeof(ans));
		he = h_errno;
		e = errno;
		printf("N404 hit r=%d errno=%d herr=%d\n", r, e, he);
		errno = 0;
		h_errno = 0;
		r = res_nsearch(&st, "nosuch", ns_c_in, T_A, ans,
		    sizeof(ans));
		printf("N404 miss r=%d errno=%d herr=%d\n", r, errno,
		    h_errno);
		break;
	default:
		r = res_nquerydomain(&st, "www.test.org", "test.org",
		    ns_c_in, T_A, ans, sizeof(ans));
		printf("N405 hit r=%d\n", r);
		errno = 0;
		h_errno = 0;
		r = res_nquerydomain(&st, "www.test.org", "other.org",
		    ns_c_in, T_A, ans, sizeof(ans));
		printf("N405 miss r=%d errno=%d herr=%d\n", r, errno,
		    h_errno);
		break;
	}
	stop_server(trace, sizeof(trace));
	res_ndestroy(&st);
}

static void
probe_n4(void)
{
	int i;

	for (i = 1; i <= 5; i++) {
		cur_id = i;
		fork_label = "N4";
		forked(case_n4);
	}
}

/* ------------------------------------------------------------------ */
/* ED5: EDNS0 OPT carried into the TCP retry (payload, DO bit).        */

static void
case_ed5(void)
{
	struct __res_state st;
	unsigned char q[1024], buf[1024], ans[2048], tq[1024], uq[1024];
	char summary[512];
	int qlen, sl, r, e, tl, ul, i, qend;
	int uopt = -1, uclass = -1, uttl = -1, urdlen = -1;
	int topt = -1, tclass = -1, tttl = -1, trdlen = -1;

	if (start_srv2(20) != 0) {
		printf("ED5%02d setup-fail\n", cur_id);
		return;
	}
	res_ninit(&st);
	setup_state(&st);
	st.options |= RES_USE_EDNS0;
	if (cur_id == 2) st.options |= RES_USE_DNSSEC;
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
	    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
	memcpy(buf, q, (size_t)qlen);
	sl = res_nopt(&st, qlen, buf, sizeof(buf), 1232);
	errno = 0;
	r = res_nsend(&st, buf, sl, ans, sizeof(ans));
	e = errno;
	stop_srv2(summary, sizeof(summary));
	ul = cap_first('U', uq, sizeof(uq));
	tl = cap_first('T', tq, sizeof(tq));
	for (i = 0; i < 2; i++) {
		unsigned char *m = i == 0 ? uq : tq;
		int ml = i == 0 ? ul : tl;
		int ty, cl, tt, rl;

		if (ml < 12) continue;
		qend = dn_skipname(m + 12, m + ml);
		if (qend < 0) continue;
		qend += 12 + 4;
		if (qend + 11 > ml) continue;
		ty = ns_get16(m + qend + 1);
		cl = ns_get16(m + qend + 3);
		tt = (int)ns_get32(m + qend + 5);
		rl = ns_get16(m + qend + 9);
		if (ty != T_OPT) continue;
		if (i == 0) {
			uopt = 1; uclass = cl; uttl = tt; urdlen = rl;
		} else {
			topt = 1; tclass = cl; tttl = tt; trdlen = rl;
		}
	}
	printf("ED5%02d r=%d errno=%d sl=%d uopt=%d uclass=%d uttl=%d "
	    "urdlen=%d tcp=%d topt=%d tclass=%d tttl=%d trdlen=%d\n",
	    cur_id, r, e, sl, uopt, uclass, uttl, urdlen, tl, topt,
	    tclass, tttl, trdlen);
	res_ndestroy(&st);
}

static void
probe_ed5(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "ED5";
		forked(case_ed5);
	}
}

/* ------------------------------------------------------------------ */
/* SY3: remaining symbol edges, including irs_* on the host.          */

static void
case_sy3(void)
{
	static const char *names[] = {
		"__res_9_p_class_syms", "__res_9_p_type_syms",
		"__res_9_p_key_syms", "__res_9_p_cert_syms",
		"__res_9_p_rcode_syms", "_res_9_ns_flagdata",
		"_res_9_h_errno_set", "__res_9_state",
		"res_9_hostalias_1", "res_9_hostalias_2",
		"res_9_ns_name_unpack2", "res_9_ns_sign2",
		"res_9_ns_sign_tcp", "res_9_ns_sign_tcp2",
		"res_9_p_query", "res_9_ns_get32",
		"res_9_loc_aton", "res_9_loc_ntoa",
		"res_9_b64_ntop", "res_9_b64_pton",
		"res_9_sym_ntop", "res_9_sym_ntos", "res_9_sym_ston",
		"res_9_ns_sprintrr", "res_9_ns_sprintrrf",
		"irs_resconf_load", "irs_context_create",
		"irs_reslist_init", NULL
	};
	char acc[2048];
	size_t o = 0;
	int i;

	acc[0] = '\0';
	for (i = 0; names[i] != NULL; i++) {
		void *p = dlsym(RTLD_DEFAULT, names[i]);

		o += (size_t)snprintf(acc + o, sizeof(acc) - o, "%s=%d ",
		    names[i], p != NULL);
	}
	printf("SY3%02d %s\n", cur_id, acc);
}

static void
probe_sy3(void)
{
	cur_id = 1;
	fork_label = "SY3";
	forked(case_sy3);
}

/* ------------------------------------------------------------------ */
/* R7: res_state option corners: RES_INSECURE1/2 and RES_STAYOPEN.    */

static void
case_r7(void)
{
	struct __res_state st;
	unsigned char ans[512];
	char trace[4096], addr[64] = "-";
	int r, e, vc;

	switch (cur_id) {
	case 1:		/* wrong-question reply: rejected, then correct */
	case 2:		/* RES_INSECURE2: wrong-question reply accepted */
		if (start_server(2) != 0) {
			printf("R7%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		if (cur_id == 2) st.options |= RES_INSECURE2;
		errno = 0;
		r = res_nquery(&st, "www.example.test", C_IN, T_A, ans,
		    sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("R7%02d r=%d errno=%d h=%d addr=%s trace=[%s]\n",
		    cur_id, r, e, st.res_h_errno, addr, trace);
		res_ndestroy(&st);
		break;
	case 3:		/* wrong-source reply only: rejected, then timeout */
	case 4:		/* RES_INSECURE1: the wrong-source reply is accepted */
		if (start_server(14) != 0) {
			printf("R7%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		if (cur_id == 4) st.options |= RES_INSECURE1;
		errno = 0;
		r = res_nquery(&st, "www.example.test", C_IN, T_A, ans,
		    sizeof(ans));
		e = errno;
		ans_addr(ans, r, addr, sizeof(addr));
		stop_server(trace, sizeof(trace));
		printf("R7%02d r=%d errno=%d h=%d addr=%s trace=[%s]\n",
		    cur_id, r, e, st.res_h_errno, addr, trace);
		res_ndestroy(&st);
		break;
	case 5:		/* RES_USEVC: the TCP socket is closed after use */
	case 6:		/* RES_USEVC|RES_STAYOPEN: it stays open */
		if (start_srv2(0) != 0) {
			printf("R7%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		st.options |= RES_USEVC;
		if (cur_id == 6) st.options |= RES_STAYOPEN;
		errno = 0;
		r = res_nquery(&st, "www.example.test", C_IN, T_A, ans,
		    sizeof(ans));
		e = errno;
		vc = st._vcsock >= 0;
		printf("R7%02d r=%d errno=%d vcopen=%d", cur_id, r, e, vc);
		res_nclose(&st);
		printf(" closed=%d\n", st._vcsock >= 0);
		res_ndestroy(&st);
		break;
	default:
		break;
	}
}

static void
probe_r7(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "R7";
		forked(case_r7);
	}
}

/* ------------------------------------------------------------------ */
/* QB: res_nquery answer-buffer edges.                                 */

static void
case_qb(void)
{
	struct __res_state st;
	unsigned char ans[2048];
	char summary[512], trace[4096];
	int r, r2, e, e2, need, anslen;

	switch (cur_id) {
	case 1:
	case 2:
	case 3:
		if (start_srv2(0) != 0) {
			printf("QB%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		anslen = cur_id == 1 ? 12 : cur_id == 2 ? 11 : 0;
		errno = 0;
		r = res_nquery(&st, "www.example.test", C_IN, T_A, ans,
		    anslen);
		e = errno;
		stop_srv2(summary, sizeof(summary));
		printf("QB%02d anslen=%d r=%d errno=%d h=%d cap=[%s]\n",
		    cur_id, anslen, r, e, st.res_h_errno, summary);
		res_ndestroy(&st);
		break;
	case 4:		/* exact answer size vs one less */
		if (start_srv2(0) != 0) {
			printf("QB04 setup-fail\n");
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		need = res_nquery(&st, "www.example.test", C_IN, T_A, ans,
		    sizeof(ans));
		errno = 0;
		r = res_nquery(&st, "www.example.test", C_IN, T_A, ans,
		    need - 1);
		e = errno;
		errno = 0;
		r2 = res_nquery(&st, "www.example.test", C_IN, T_A, ans,
		    need);
		e2 = errno;
		stop_srv2(summary, sizeof(summary));
		(void)trace;
		printf("QB04 need=%d minus1=%d errno=%d exact=%d errno2=%d "
		    "cap=[%s]\n", need, r, e, r2, e2, summary);
		res_ndestroy(&st);
		break;
	default:
		break;
	}
}

static void
probe_qb(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "QB";
		forked(case_qb);
	}
}

/* ------------------------------------------------------------------ */
/* DX: dn_comp/dn_expand malformed names.                              */

static void
case_dx(void)
{
	unsigned char msg[256], buf[256];
	unsigned char *dnptrs[8];
	char name[256], out[256];
	int r, e;

	memset(msg, 0, sizeof(msg));
	memset(buf, 0, sizeof(buf));
	out[0] = '\0';
	switch (cur_id) {
	case 1:		/* label type 0x40 in dn_expand */
		msg[0] = 0x40; msg[1] = 0;
		errno = 0;
		r = dn_expand(msg, msg + 2, msg, out, sizeof(out));
		e = errno;
		printf("DX01 r=%d errno=%d out=[%s]\n", r, e, out);
		break;
	case 2:		/* label type 0x80 in dn_expand */
		msg[0] = 0x80; msg[1] = 0;
		errno = 0;
		r = dn_expand(msg, msg + 2, msg, out, sizeof(out));
		e = errno;
		printf("DX02 r=%d errno=%d out=[%s]\n", r, e, out);
		break;
	case 3:		/* the same bytes through dn_skipname */
		msg[0] = 0x40; msg[1] = 0;
		errno = 0;
		r = dn_skipname(msg, msg + 2);
		printf("DX03 skip40=%d errno=%d", r, errno);
		msg[0] = 0x80;
		errno = 0;
		r = dn_skipname(msg, msg + 2);
		printf(" skip80=%d errno=%d\n", r, errno);
		break;
	case 4:		/* 64-byte label */
		memset(name, 'a', 64);
		name[64] = '\0';
		dnptrs[0] = NULL;
		errno = 0;
		r = dn_comp(name, buf, sizeof(buf), dnptrs, dnptrs + 8);
		e = errno;
		printf("DX04 r=%d errno=%d hex=%s\n", r, e,
		    r > 0 ? hexstr(buf, (size_t)r) : "-");
		break;
	case 5:		/* trailing backslash */
		errno = 0;
		r = dn_comp("abc\\", buf, sizeof(buf), NULL, NULL);
		e = errno;
		printf("DX05 r=%d errno=%d hex=%s\n", r, e,
		    r > 0 ? hexstr(buf, (size_t)r) : "-");
		break;
	case 6:		/* dnptrs non-NULL with an empty table */
		dnptrs[0] = NULL;
		r = dn_comp("a.b", buf, sizeof(buf), dnptrs, dnptrs + 8);
		printf("DX06 r=%d hex=%s ptr0=%d\n", r,
		    r > 0 ? hexstr(buf, (size_t)r) : "-",
		    dnptrs[0] != NULL);
		break;
	case 7:		/* exact root buffer and a zero-size one */
		msg[0] = 0;
		errno = 0;
		r = dn_expand(msg, msg + 1, msg, out, 1);
		e = errno;
		printf("DX07 root1=%d errno=%d", r, e);
		errno = 0;
		out[0] = 'z'; out[1] = '\0';
		r = dn_expand(msg, msg + 1, msg, out, 0);
		printf(" root0=%d errno=%d out=[%s]\n", r, errno, out);
		break;
	case 8:		/* empty name */
		dnptrs[0] = NULL;
		r = dn_comp("", buf, sizeof(buf), dnptrs, dnptrs + 8);
		printf("DX08 r=%d hex=%s\n", r,
		    r > 0 ? hexstr(buf, (size_t)r) : "-");
		break;
	default:
		break;
	}
}

static void
probe_dx(void)
{
	int i;

	for (i = 1; i <= 8; i++) {
		cur_id = i;
		fork_label = "DX";
		forked(case_dx);
	}
}

/* ------------------------------------------------------------------ */
/* NP: ns_parserr and ns_name_* record corners.                       */

static int
np_msg(unsigned char *m, size_t msz)
{
	HEADER *h = (HEADER *)m;
	int off = 12;

	memset(m, 0, msz);
	h->id = htons(0x1234);
	h->qdcount = htons(1);
	h->ancount = htons(2);
	off += dn_comp("www.example.test", m + off, (int)msz - off,
	    NULL, NULL);
	ns_put16(T_A, m + off); off += 2;
	ns_put16(C_IN, m + off); off += 2;
	m[off++] = 0xc0; m[off++] = 12;
	ns_put16(T_A, m + off); off += 2;
	ns_put16(C_IN, m + off); off += 2;
	ns_put32(300, m + off); off += 4;
	ns_put16(4, m + off); off += 2;
	m[off++] = 192; m[off++] = 0; m[off++] = 2; m[off++] = 9;
	m[off++] = 0;
	ns_put16(T_OPT, m + off); off += 2;
	ns_put16(1232, m + off); off += 2;
	ns_put32(0, m + off); off += 4;
	ns_put16(0, m + off); off += 2;
	return off;
}

static void
case_np(void)
{
	unsigned char m[512], buf[256], out[256];
	ns_msg h;
	ns_rr rr;
	ns_rr2 rr2;
	int ml, r, e;
	const unsigned char *p;
	char text[256];

	ml = np_msg(m, sizeof(m));
	if (ns_initparse(m, ml, &h) < 0) {
		printf("NP%02d initfail\n", cur_id);
		return;
	}
	memset(&rr, 0, sizeof(rr));
	memset(&rr2, 0, sizeof(rr2));
	out[0] = '\0';
	switch (cur_id) {
	case 1:		/* rrnum -2 is not the -1 "current" marker */
		errno = 0;
		r = ns_parserr(&h, ns_s_qd, -2, &rr);
		e = errno;
		printf("NP01 r=%d errno=%d name=[%s]\n", r, e, rr.name);
		break;
	case 2:		/* rrnum == count is out of range */
		errno = 0;
		r = ns_parserr(&h, ns_s_an, 2, &rr);
		e = errno;
		printf("NP02 r=%d errno=%d\n", r, e);
		break;
	case 3:		/* the OPT pseudo-RR */
		r = ns_parserr(&h, ns_s_an, 1, &rr);
		printf("NP03 r=%d type=%d class=%d ttl=%u rdlen=%d "
		    "name=[%s]\n", r, rr.type, rr.rr_class,
		    (unsigned)rr.ttl, rr.rdlength, rr.name);
		break;
	case 4:		/* ns_parserr2 on the A answer */
		r = ns_parserr2(&h, ns_s_an, 0, &rr2);
		printf("NP04 r=%d type=%d class=%d ttl=%u rdlen=%d\n",
		    r, rr2.type, rr2.rr_class, (unsigned)rr2.ttl,
		    rr2.rdlength);
		break;
	case 5:		/* ns_name_unpack: full, exact and one short */
	{
		int full, exact, shrt;

		full = ns_name_unpack(m, m + ml, m + 12, out,
		    sizeof(out));
		exact = ns_name_unpack(m, m + ml, m + 12, out,
		    (size_t)full);
		errno = 0;
		shrt = ns_name_unpack(m, m + ml, m + 12, out,
		    (size_t)full - 1);
		printf("NP05 full=%d exact=%d short=%d errno=%d\n",
		    full, exact, shrt, errno);
		break;
	}
	case 6:		/* ns_name_pack: plain then compressed through a table */
	{
		const unsigned char *dnp[4];
		unsigned char packed[256];
		int wl, r2;

		wl = dn_comp("www.example.test", buf, sizeof(buf), NULL,
		    NULL);
		r = ns_name_pack(buf, packed, sizeof(packed), NULL, NULL);
		dnp[0] = packed;
		dnp[1] = packed;
		dnp[2] = NULL;
		r2 = ns_name_pack(buf, packed + r, 64, dnp, dnp + 4);
		printf("NP06 in=%d pack=%d pack2=%d hex=%s\n", wl, r, r2,
		    r > 0 ? hexstr(packed,
		    (size_t)(r + (r2 > 0 ? r2 : 0))) : "-");
		break;
	}
	case 7:		/* ns_name_ntop escapes non-printable label bytes */
		buf[0] = 3; buf[1] = 'a'; buf[2] = 0xff; buf[3] = 0xfe;
		buf[4] = 0;
		r = ns_name_ntop(buf, text, sizeof(text));
		printf("NP07 r=%d text=[%s]\n", r, text);
		break;
	case 8:		/* ns_name_pton with \DDD escapes, read back by ntop */
		memset(out, 0, sizeof(out));
		r = ns_name_pton("\\065\\066.test", out, sizeof(out));
		text[0] = '\0';
		(void)ns_name_ntop(out, text, sizeof(text));
		printf("NP08 r=%d text=[%s]\n", r, text);
		break;
	case 9:		/* ns_name_skip from the question to a pointer */
	{
		int l = 0;

		p = m + 12;
		r = ns_name_skip(&p, m + ml);
		l = (int)(p - (m + 12));
		printf("NP09 r=%d off=%d", r, l);
		r = ns_name_skip(&p, m + 12 + 2);
		printf(" cross=%d\n", r);
		break;
	}
	default:
		break;
	}
}

static void
probe_np(void)
{
	int i;

	for (i = 1; i <= 9; i++) {
		cur_id = i;
		fork_label = "NP";
		forked(case_np);
	}
}

/* ------------------------------------------------------------------ */
/* DQ: resolver search/domain ordering through dns_open(file).        */

static void
case_dq(void)
{
	static const char *conf[] = {
		NULL,
		"domain one.example two.example\n",
		"search\n""domain d.example\n",
		"   search b.example\n",
		"domain a.example\noptions ndots:2\ndomain e.example\n",
		"search a.example\ndomain .\n",
		"search a.example b.example\nsearch c.example\n",
	};
	char path[128];
	dns_handle_t h;

	if (cur_id < 1 || cur_id >= (int)(sizeof(conf) / sizeof(conf[0])))
		return;
	if (zconf_write(path, sizeof(path), conf[cur_id]) != 0) {
		printf("DQ%02d conf-fail\n", cur_id);
		return;
	}
	h = dns_open(path);
	if (h == NULL) {
		printf("DQ%02d null\n", cur_id);
		unlink(path);
		return;
	}
	{
		char tag[16];

		snprintf(tag, sizeof(tag), "DQ%02d", cur_id);
		zconf_search(tag, h);
	}
	dns_free(h);
	unlink(path);
}

static void
probe_dq(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "DQ";
		forked(case_dq);
	}
}

/* ------------------------------------------------------------------ */
/* DI: res_nquery EDNS0 auto-OPT interactions with the answer size.   */

static void
opt_stats(const unsigned char *m, int ml, int *nopt, int *arc, int *cls,
    int *doflag, int *rdl)
{
	ns_msg h;
	ns_rr rr;
	int i, s;

	*nopt = -1; *arc = -1; *cls = -1; *doflag = -1; *rdl = -1;
	if (ml < 12 || ns_initparse(m, ml, &h) < 0) return;
	*nopt = 0;
	*arc = ns_msg_count(h, ns_s_ar);
	for (s = ns_s_qd; s <= ns_s_ar; s++) {
		for (i = 0; i < ns_msg_count(h, (ns_sect)s); i++) {
			if (ns_parserr(&h, (ns_sect)s, i, &rr) < 0)
				continue;
			if (rr.type == T_OPT) {
				(*nopt)++;
				if (*cls < 0) *cls = rr.rr_class;
				if (*doflag < 0)
					*doflag =
					    (rr.ttl & NS_OPT_DNSSEC_OK) != 0;
				if (*rdl < 0) *rdl = rr.rdlength;
			}
		}
	}
}

static void
case_di(void)
{
	struct __res_state st;
	unsigned char q[1024], ans[2048], uq[1024];
	char summary[256];
	int qlen, sl, r, e, ul, nopt, arc, cls, doflag, rdl;

	if (start_srv2(0) != 0) {
		printf("DI%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	st.options |= RES_USE_EDNS0;
	if (cur_id == 3) st.options |= RES_USE_DNSSEC;
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
	    ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
	sl = res_nopt(&st, qlen, q, sizeof(q),
	    cur_id == 1 ? 0 : cur_id == 2 ? 512 : 1232);
	if (cur_id == 4)
		sl = res_nopt_rdata(&st, sl, q, sizeof(q), q + qlen + 11,
		    3, 4, (unsigned char *)"abcd");
	errno = 0;
	r = res_nsend(&st, q, sl, ans, sizeof(ans));
	e = errno;
	stop_srv2(summary, sizeof(summary));
	ul = cap_first('U', uq, sizeof(uq));
	opt_stats(uq, ul, &nopt, &arc, &cls, &doflag, &rdl);
	printf("DI%02d sl=%d r=%d errno=%d nopt=%d arc=%d cls=%d do=%d "
	    "rdl=%d\n", cur_id, sl, r, e, nopt, arc, cls, doflag, rdl);
	res_ndestroy(&st);
}

static void
probe_di(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "DI";
		forked(case_di);
	}
}

/* ------------------------------------------------------------------ */
/* HF: h_errno/errno state across fork.                                */

static void
case_hf(void)
{
	switch (cur_id) {
	case 1: {	/* child inherits a copy, parent keeps its own */
		pid_t pid;
		int status;

		h_errno = HOST_NOT_FOUND;
		errno = EBADF;
		pid = fork();
		if (pid == 0) {
			printf("HF01 child h=%d errno=%d", h_errno, errno);
			h_errno = TRY_AGAIN;
			errno = ENOENT;
			printf(" set h=%d errno=%d\n", h_errno, errno);
			_exit(0);
		}
		waitpid(pid, &status, 0);
		printf("HF01 parent h=%d errno=%d\n", h_errno, errno);
		break;
	}
	case 2: {	/* a child resolver failure does not leak up */
		struct __res_state st;
		unsigned char ans[512];
		pid_t pid;
		int fd[2], v[2] = { 0, 0 }, status;

		h_errno = NO_RECOVERY;
		errno = 0;
		pipe(fd);
		pid = fork();
		if (pid == 0) {
			close(fd[0]);
			memset(&st, 0, sizeof(st));
			res_ninit(&st);
			st.nscount = 0;
			st.retry = 1;
			st.retrans = 1;
			h_errno = 0;
			errno = 0;
			v[0] = res_nquery(&st, "x.invalid", C_IN, T_A,
			    ans, sizeof(ans));
			v[1] = h_errno;
			(void)!write(fd[1], v, sizeof(v));
			_exit(0);
		}
		close(fd[1]);
		(void)!read(fd[0], v, sizeof(v));
		close(fd[0]);
		waitpid(pid, &status, 0);
		printf("HF02 child r=%d h=%d parent h=%d errno=%d\n",
		    v[0], v[1], h_errno, errno);
		break;
	}
	default:
		break;
	}
}

static void
probe_hf(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "HF";
		forked(case_hf);
	}
}

/* ------------------------------------------------------------------ */
/* MT: _res mutex and per-thread state under concurrency.             */

static struct __res_state *mt_ptrs[8];
static int mt_zero[8], mt_init[8];
static pthread_mutex_t mt_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t mt_cv = PTHREAD_COND_INITIALIZER;
static int mt_hold, mt_ready, mt_release;

static void *
mt_worker(void *arg)
{
	long i = (long)arg;
	struct __res_state *st = __res_state();

	mt_ptrs[i] = st;
	mt_zero[i] = (st->options == 0 && st->_u._ext.ext == NULL);
	res_ninit(st);
	mt_init[i] = (st->options & RES_INIT) != 0;
	if (mt_hold) {
		/* keep every thread's state alive until all 8 recorded:
		 * otherwise an exited thread frees its state and the next
		 * thread reuses the address (scheduling-dependent). */
		pthread_mutex_lock(&mt_mu);
		mt_ready++;
		if (mt_ready == 8) pthread_cond_broadcast(&mt_cv);
		while (!mt_release) pthread_cond_wait(&mt_cv, &mt_mu);
		pthread_mutex_unlock(&mt_mu);
	}
	res_ndestroy(st);
	return (NULL);
}

static void
case_mt(void)
{
	switch (cur_id) {
	case 1: {	/* eight threads get eight independent states */
		pthread_t t[8];
		int i, j, uniq = 0, zero = 0, inited = 0;

		mt_hold = 1;
		for (i = 0; i < 8; i++)
			pthread_create(&t[i], NULL, mt_worker,
			    (void *)(long)i);
		pthread_mutex_lock(&mt_mu);
		while (mt_ready < 8) pthread_cond_wait(&mt_cv, &mt_mu);
		mt_release = 1;
		pthread_cond_broadcast(&mt_cv);
		pthread_mutex_unlock(&mt_mu);
		mt_hold = 0;
		for (i = 0; i < 8; i++)
			pthread_join(t[i], NULL);
		for (i = 0; i < 8; i++) {
			int dup = 0;

			for (j = 0; j < i; j++)
				if (mt_ptrs[j] == mt_ptrs[i]) dup = 1;
			if (!dup) uniq++;
			if (mt_zero[i]) zero++;
			if (mt_init[i]) inited++;
		}
		printf("MT01 uniq=%d zero=%d inited=%d\n", uniq, zero,
		    inited);
		break;
	}
	case 2: {	/* a thread never changes the main thread's state */
		pthread_t t;
		int nd, op, ext;

		res_init();
		nd = __res_state()->ndots;
		op = (int)__res_state()->options;
		ext = __res_state()->_u._ext.ext != NULL;
		pthread_create(&t, NULL, mt_worker, (void *)0L);
		pthread_join(t, NULL);
		printf("MT02 same_ndots=%d same_opts=%d same_ext=%d\n",
		    nd == __res_state()->ndots,
		    op == (int)__res_state()->options,
		    ext == (__res_state()->_u._ext.ext != NULL));
		break;
	}
	case 3: {	/* an exited thread leaves a fresh state for the next */
		pthread_t t;

		pthread_create(&t, NULL, mt_worker, (void *)1L);
		pthread_join(t, NULL);
		pthread_create(&t, NULL, mt_worker, (void *)2L);
		pthread_join(t, NULL);
		printf("MT03 fresh=%d inited=%d\n", mt_zero[2],
		    mt_init[2]);
		break;
	}
	default:
		break;
	}
}

static void
probe_mt(void)
{
	int i;

	for (i = 1; i <= 3; i++) {
		cur_id = i;
		fork_label = "MT";
		forked(case_mt);
	}
}

/* ------------------------------------------------------------------ */
/* SY4: remaining symbol presence.                                    */

static void
case_sy4(void)
{
	static const char *names[] = {
		"res_9_init", "res_9_query", "res_9_search", "res_9_send",
		"res_9_nquery", "res_9_nsearch", "res_9_nsend",
		"res_9_mkquery", "res_9_nmkquery", "res_9_close",
		"res_9_nclose", "res_9_isourserver", "res_9_queriesmatch",
		"res_9_nameinquery", "res_9_hostalias", "res_9_setservers",
		"res_9_getservers", "res_9_nopt", "res_9_nopt_rdata",
		"res_9_dn_comp", "res_9_dn_expand", "res_9_dn_skipname",
		"res_9_ns_initparse", "res_9_ns_parserr", "res_9_ns_name_pton",
		"res_9_ns_name_ntop", "res_9_ns_name_pack",
		"res_9_ns_name_unpack", "res_9_ns_name_compress",
		"res_9_ns_name_skip", "res_9_ns_format_ttl",
		"res_9_ns_parse_ttl", "res_9_ns_datetosecs",
		"res_9_ns_makecanon", "res_9_ns_samedomain",
		"res_9_ns_subdomain", "res_9_ns_samename", "res_9_p_option",
		"res_9_p_class", "res_9_p_type", "res_9_p_rcode",
		"__res_9_getservers", "__res_9_setservers",
		"_res_9_servfail", "_res_9_tsig_keyrings", NULL
	};
	char acc[4096];
	size_t o = 0;
	int i;

	acc[0] = '\0';
	for (i = 0; names[i] != NULL; i++) {
		void *p = dlsym(RTLD_DEFAULT, names[i]);

		o += (size_t)snprintf(acc + o, sizeof(acc) - o, "%s=%d ",
		    names[i], p != NULL);
	}
	printf("SY401 %s\n", acc);
}

static void
probe_sy4(void)
{
	cur_id = 1;
	fork_label = "SY4";
	forked(case_sy4);
}


/* ------------------------------------------------------------------ */
/* C319: breadth-22 groups.                                           */

/* R8: RES_OPTIONS retransmit/retry parsing and clamps.                */

static void
case_r8(void)
{
	struct __res_state st;
	const char *env = NULL;

	switch (cur_id) {
	case 1: env = "timeout:7 attempts:4"; break;
	case 2: env = "timeout:0 attempts:0"; break;
	case 3: env = "timeout:1000000 attempts:1000000"; break;
	case 4: env = "ndots:9"; break;
	case 5: env = "ndots:99"; break;
	case 6: env = "timeout:abc attempts:-1"; break;
	default: break;
	}
	if (cur_id <= 6) {
		setenv("RES_OPTIONS", env, 1);
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		printf("R8%02d [%s] retrans=%d retry=%d ndots=%d\n",
		    cur_id, env, st.retrans, st.retry, st.ndots);
		res_ndestroy(&st);
		return;
	}
	/* a second res_ninit re-reads RES_OPTIONS */
	setenv("RES_OPTIONS", "ndots:7", 1);
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	printf("R807 a=%d", st.ndots);
	setenv("RES_OPTIONS", "ndots:2 timeout:3", 1);
	res_ninit(&st);
	printf(" b=%d t=%d\n", st.ndots, st.retrans);
	res_ndestroy(&st);
}

static void
probe_r8(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "R8";
		forked(case_r8);
	}
}

/* N5: malformed replies through res_nquery.                           */

static void
case_n5(void)
{
	struct __res_state st;
	unsigned char ans[512];
	char trace[4096];
	int r, e;

	if (cur_id <= 4) {
		int mode = 14 + cur_id;

		if (start_server(mode) != 0) {
			printf("N5%02d setup-fail\n", cur_id);
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		errno = 0;
		r = res_nquery(&st, "www.example.test", C_IN, T_A, ans,
		    sizeof(ans));
		e = errno;
		stop_server(trace, sizeof(trace));
		printf("N5%02d mode=%d r=%d errno=%d h=%d trace=[%s]\n",
		    cur_id, mode, r, e, st.res_h_errno, trace);
		res_ndestroy(&st);
		return;
	}
	if (start_server(cur_id == 5 ? 6 : 21) != 0) {
		printf("N5%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	errno = 0;
	r = res_nquery(&st, "www.example.test", C_IN, T_A, ans, 12);
	e = errno;
	stop_server(trace, sizeof(trace));
	printf("N5%02d anslen=12 r=%d errno=%d h=%d trace=[%s]\n",
	    cur_id, r, e, st.res_h_errno, trace);
	res_ndestroy(&st);
}

static void
probe_n5(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "N5";
		forked(case_n5);
	}
}

/* TB2: TCP fallback reassembly and the OPT in a TCP reply.            */

static void
case_tb2(void)
{
	struct __res_state st;
	unsigned char ans[4096];
	char summary[512];
	int r, e, mode, ansl;

	switch (cur_id) {
	case 1: mode = 34; ansl = (int)sizeof(ans); break;
	case 2: mode = 31; ansl = (int)sizeof(ans); break;
	case 3: mode = 33; ansl = (int)sizeof(ans); break;
	case 4: mode = 32; ansl = (int)sizeof(ans); break;
	case 5: mode = 36; ansl = (int)sizeof(ans); break;
	case 6: mode = 39; ansl = 512; break;
	case 7: mode = 39; ansl = (int)sizeof(ans); break;
	case 8: mode = 30; ansl = (int)sizeof(ans); break;
	default: return;
	}
	if (start_srv2(mode) != 0) {
		printf("TB2%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	errno = 0;
	r = res_nquery(&st, "www.example.test", C_IN, T_A, ans, ansl);
	e = errno;
	stop_srv2(summary, sizeof(summary));
	printf("TB2%02d mode=%d anslen=%d r=%d errno=%d h=%d cap=[%s]\n",
	    cur_id, mode, ansl, r, e, st.res_h_errno, summary);
	if (cur_id == 5 && r > 0) {
		ns_msg h;
		ns_rr rr;

		if (ns_initparse(ans, r, &h) == 0 &&
		    ns_parserr(&h, ns_s_ar, 0, &rr) == 0)
			printf("TB205b ar=%d type=%d class=%d rdlen=%d\n",
			    ns_msg_count(h, ns_s_ar), rr.type,
			    rr.rr_class, rr.rdlength);
		else
			printf("TB205b parse-fail\n");
	}
	res_ndestroy(&st);
}

static void
probe_tb2(void)
{
	int i;

	for (i = 1; i <= 8; i++) {
		cur_id = i;
		fork_label = "TB2";
		forked(case_tb2);
	}
}

/* DX2: name-pointer loops and expanded-name limits.                   */

static void
case_dx2(void)
{
	unsigned char msg[512], buf[300];
	char out[300], name[300];
	unsigned char *dnptrs[4];
	int r, e, i, o;

	memset(msg, 0, sizeof(msg));
	out[0] = '\0';
	switch (cur_id) {
	case 1:
		msg[0] = 0xc0; msg[1] = 0x00;
		errno = 0;
		r = dn_expand(msg, msg + 2, msg, out, sizeof(out));
		e = errno;
		printf("DX201 r=%d errno=%d out=[%s]\n", r, e, out);
		break;
	case 2:
		msg[0] = 0xc0; msg[1] = 0x02;
		msg[2] = 0xc0; msg[3] = 0x00;
		errno = 0;
		r = dn_expand(msg, msg + 4, msg, out, sizeof(out));
		e = errno;
		printf("DX202 r=%d errno=%d out=[%s]\n", r, e, out);
		break;
	case 3:
		msg[0] = 0xc0; msg[1] = 0x10;
		errno = 0;
		r = dn_expand(msg, msg + 2, msg, out, sizeof(out));
		e = errno;
		printf("DX203 r=%d errno=%d out=[%s]\n", r, e, out);
		break;
	case 4:
		for (i = 0; i < 50; i++) {
			msg[2 * i] = 0xc0;
			msg[2 * i + 1] = (unsigned char)(2 * (i + 1));
		}
		msg[100] = 1; msg[101] = 'a'; msg[102] = 0;
		errno = 0;
		r = dn_expand(msg, msg + 103, msg, out, sizeof(out));
		e = errno;
		printf("DX204 r=%d errno=%d out=[%s]\n", r, e, out);
		break;
	case 5:
		msg[0] = 0xc0; msg[1] = 0x00;
		errno = 0;
		r = dn_skipname(msg, msg + 2);
		printf("DX205 r=%d errno=%d\n", r, errno);
		break;
	case 6:
		o = 0;
		for (i = 0; i < 3; i++) {
			memset(name + o, 'a', 63);
			o += 63;
			name[o++] = '.';
		}
		memset(name + o, 'b', 61);
		o += 61;
		name[o] = '\0';
		dnptrs[0] = NULL;
		errno = 0;
		r = dn_comp(name, buf, sizeof(buf), dnptrs, dnptrs + 4);
		e = errno;
		printf("DX206 r=%d errno=%d", r, e);
		name[o++] = '.';
		name[o++] = 'c';
		name[o] = '\0';
		dnptrs[0] = NULL;
		errno = 0;
		r = dn_comp(name, buf, sizeof(buf), dnptrs, dnptrs + 4);
		printf(" over=%d errno=%d\n", r, errno);
		break;
	case 7:
		msg[0] = 3; msg[1] = 'a'; msg[2] = 0;
		errno = 0;
		r = dn_expand(msg, msg + 3, msg + 5, out, sizeof(out));
		e = errno;
		printf("DX207 r=%d errno=%d out=[%s]\n", r, e, out);
		break;
	case 8:
		errno = 0;
		r = dn_skipname(msg, msg);
		printf("DX208 r=%d errno=%d\n", r, errno);
		break;
	default:
		break;
	}
}

static void
probe_dx2(void)
{
	int i;

	for (i = 1; i <= 8; i++) {
		cur_id = i;
		fork_label = "DX2";
		forked(case_dx2);
	}
}

/* NP2: ns_parse* corners beyond NP.                                   */

static void
case_np2(void)
{
	unsigned char m[512], out[256];
	ns_msg h;
	ns_rr rr;
	int ml, r, off;

	memset(m, 0, sizeof(m));
	switch (cur_id) {
	case 1:		/* ancount lies about the message content */
		m[0] = 0x12; m[1] = 0x34; m[2] = 0x81; m[3] = 0x80;
		m[4] = 0; m[5] = 1; m[6] = 0xff; m[7] = 0xff;
		off = 12;
		m[off++] = 3; memcpy(m + off, "www", 3); off += 3;
		m[off++] = 0;
		ns_put16(T_A, m + off); off += 2;
		ns_put16(C_IN, m + off); off += 2;
		r = ns_initparse(m, off, &h);
		printf("NP201 init=%d", r);
		if (r == 0) {
			errno = 0;
			r = ns_parserr(&h, ns_s_an, 0, &rr);
			printf(" rr=%d errno=%d count=%d", r, errno,
			    ns_msg_count(h, ns_s_an));
		}
		printf("\n");
		break;
	case 2:		/* TXT with two character strings */
		m[4] = 0; m[5] = 1; m[6] = 0; m[7] = 1;
		off = 12;
		m[off++] = 3; memcpy(m + off, "www", 3); off += 3;
		m[off++] = 0;
		ns_put16(T_TXT, m + off); off += 2;
		ns_put16(C_IN, m + off); off += 2;
		m[off++] = 0xc0; m[off++] = 12;
		ns_put16(T_TXT, m + off); off += 2;
		ns_put16(C_IN, m + off); off += 2;
		ns_put32(60, m + off); off += 4;
		ns_put16(8, m + off); off += 2;
		m[off++] = 3; memcpy(m + off, "abc", 3); off += 3;
		m[off++] = 3; memcpy(m + off, "def", 3); off += 3;
		r = ns_initparse(m, off, &h);
		r = ns_parserr(&h, ns_s_an, 0, &rr);
		printf("NP202 r=%d type=%d rdlen=%d hex=%s\n", r,
		    rr.type, rr.rdlength, hexstr(rr.rdata, rr.rdlength));
		break;
	case 3:		/* ns_name_unpack2 on a self pointer */
	{
		size_t nlen = 0;

		m[0] = 0xc0; m[1] = 0x00;
		errno = 0;
		r = ns_name_unpack2(m, m + 2, m, out, sizeof(out), &nlen);
		printf("NP203 r=%d len=%d errno=%d\n", r, (int)nlen,
		    errno);
		break;
	}
	case 4:		/* ns_skiprr with zero and oversized counts */
		r = ns_skiprr(m, m + 12, ns_s_an, 0);
		printf("NP204 zero=%d", r);
		errno = 0;
		r = ns_skiprr(m, m + 12, ns_s_an, 1);
		printf(" one=%d errno=%d\n", r, errno);
		break;
	case 5:		/* every header flag bit */
		m[2] = 0xff; m[3] = 0xff;
		ml = 12;
		r = ns_initparse(m, ml, &h);
		printf("NP205 init=%d qr=%d op=%d aa=%d tc=%d rd=%d ra=%d "
		    "z=%d ad=%d cd=%d rc=%d\n", r,
		    ns_msg_getflag(h, ns_f_qr), ns_msg_getflag(h, ns_f_opcode),
		    ns_msg_getflag(h, ns_f_aa), ns_msg_getflag(h, ns_f_tc),
		    ns_msg_getflag(h, ns_f_rd), ns_msg_getflag(h, ns_f_ra),
		    ns_msg_getflag(h, ns_f_z), ns_msg_getflag(h, ns_f_ad),
		    ns_msg_getflag(h, ns_f_cd),
		    ns_msg_getflag(h, ns_f_rcode));
		break;
	default:
		break;
	}
}

static void
probe_np2(void)
{
	int i;

	for (i = 1; i <= 5; i++) {
		cur_id = i;
		fork_label = "NP2";
		forked(case_np2);
	}
}

/* EV2: resolver config reload after the file or the env changes.      */

static void
case_ev2(void)
{
	char p1[64], p2[64];
	dns_handle_t h1, h2;

	switch (cur_id) {
	case 1:		/* two handles stay independent */
		if (zconf_write(p1, sizeof(p1), "search one.test\n") != 0 ||
		    zconf_write(p2, sizeof(p2), "search two.test\n") != 0)
			return;
		h1 = dns_open(p1);
		h2 = dns_open(p2);
		zconf_search("EV201", h1);
		zconf_search("EV202", h2);
		dns_free(h1);
		zconf_search("EV203", h2);
		dns_free(h2);
		unlink(p1); unlink(p2);
		break;
	case 2:		/* the same path rewritten is re-read on open */
		if (zconf_write(p1, sizeof(p1), "search first.test\n") != 0)
			return;
		h1 = dns_open(p1);
		zconf_search("EV204", h1);
		dns_free(h1);
		if (zconf_write(p1, sizeof(p1), "search second.test\n") != 0)
			return;
		h2 = dns_open(p1);
		zconf_search("EV205", h2);
		dns_free(h2);
		unlink(p1);
		break;
	case 3:		/* RES_OPTIONS re-read by a second res_ninit */
	{
		struct __res_state st;

		setenv("RES_OPTIONS", "ndots:7", 1);
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		printf("EV206 a=%d", st.ndots);
		setenv("RES_OPTIONS", "ndots:2 timeout:3", 1);
		res_ninit(&st);
		printf(" b=%d t=%d\n", st.ndots, st.retrans);
		res_ndestroy(&st);
		break;
	}
	case 4:		/* LOCALDOMAIN re-read by a second res_ninit */
	{
		struct __res_state st;

		setenv("LOCALDOMAIN", "aa.test bb.test", 1);
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		printf("EV207 a=[%s] b=[%s]", nn(st.dnsrch[0]),
		    nn(st.dnsrch[1]));
		setenv("LOCALDOMAIN", "cc.test", 1);
		res_ninit(&st);
		printf(" c=[%s] d=[%s]\n", nn(st.dnsrch[0]),
		    nn(st.dnsrch[1]));
		res_ndestroy(&st);
		break;
	}
	default:
		break;
	}
}

static void
probe_ev2(void)
{
	int i;

	for (i = 1; i <= 4; i++) {
		cur_id = i;
		fork_label = "EV2";
		forked(case_ev2);
	}
}

/* MT2: per-thread state across fork.                                  */

static void *
mt2_worker(void *arg)
{
	long which = (long)arg;
	struct __res_state *st = __res_state();
	char b[160];
	int n;

	res_init();
	st->ndots = 9;
	if (which == 1) return NULL;
	{
		pid_t pid = fork();
		int status;

		if (pid == 0) {
			int nd, r;

			alarm(5);
			nd = __res_state()->ndots;
			errno = 0;
			r = res_init();
			n = snprintf(b, sizeof(b),
			    "MT202 child ndots=%d reinit=%d errno=%d\n",
			    nd, r, errno);
			(void)!write(STDOUT_FILENO, b, (size_t)n);
			_exit(0);
		}
		waitpid(pid, &status, 0);
		if (WIFSIGNALED(status)) {
			n = snprintf(b, sizeof(b), "MT202 child sig=%d\n",
			    WTERMSIG(status));
			(void)!write(STDOUT_FILENO, b, (size_t)n);
		}
	}
	return NULL;
}

static void
case_mt2(void)
{
	pthread_t t;

	switch (cur_id) {
	case 1: {
		int before, after;

		res_init();
		before = __res_state()->ndots;
		pthread_create(&t, NULL, mt2_worker, (void *)1L);
		pthread_join(t, NULL);
		after = __res_state()->ndots;
		printf("MT201 same=%d\n", before == after);
		break;
	}
	case 2:
		res_init();
		pthread_create(&t, NULL, mt2_worker, (void *)2L);
		pthread_join(t, NULL);
		printf("MT202 joined\n");
		break;
	default:
		break;
	}
}

static void
probe_mt2(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "MT2";
		forked(case_mt2);
	}
}

/* AA: IPv6 and AA-only answers.                                       */

static void
rr_first(const char *tag, const unsigned char *m, int len)
{
	ns_msg h;
	ns_rr rr;
	int r;

	if (len < 0) {
		printf("%s rneg errno=%d\n", tag, errno);
		return;
	}
	if (ns_initparse(m, len, &h) < 0) {
		printf("%s parsefail errno=%d\n", tag, errno);
		return;
	}
	printf("%s len=%d qd=%d an=%d ar=%d", tag, len,
	    ns_msg_count(h, ns_s_qd), ns_msg_count(h, ns_s_an),
	    ns_msg_count(h, ns_s_ar));
	r = ns_parserr(&h, ns_s_an, 0, &rr);
	if (r == 0)
		printf(" rr=%d/%d/%d/%s", rr.type, rr.rr_class,
		    rr.rdlength, hexstr(rr.rdata, rr.rdlength));
	else
		printf(" rrerr=%d errno=%d", r, errno);
	printf("\n");
}

static void
case_aa(void)
{
	struct __res_state st;
	unsigned char ans[1024];
	char trace[1024];
	int r, e, mode, qt;

	switch (cur_id) {
	case 1: mode = 19; qt = T_A; break;
	case 2: mode = 19; qt = T_AAAA; break;
	case 3: mode = 21; qt = T_A; break;
	case 4: mode = 22; qt = T_A; break;
	case 5: mode = 21; qt = T_TXT; break;
	case 6: mode = 19; qt = T_AAAA; break;
	default: return;
	}
	if (start_server(mode) != 0) {
		printf("AA%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	errno = 0;
	if (cur_id == 6) {
		st.dnsrch[0] = (char *)"example.test";
		st.dnsrch[1] = NULL;
		st.ndots = 1;
		r = res_nsearch(&st, "www", C_IN, qt, ans, sizeof(ans));
	} else {
		r = res_nquery(&st, "www.example.test", C_IN, qt, ans,
		    sizeof(ans));
	}
	e = errno;
	{
		char tag[16];

		snprintf(tag, sizeof(tag), "AA%02d", cur_id);
		printf("AA%02d mode=%d qt=%d r=%d errno=%d h=%d\n", cur_id,
		    mode, qt, r, e, st.res_h_errno);
		rr_first(tag, ans, r);
	}
	res_ndestroy(&st);
	stop_server(trace, sizeof(trace));
}

static void
probe_aa(void)
{
	int i;

	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "AA";
		forked(case_aa);
	}
}

/* HE2: hstrerror text and the rcode h_errno matrix.                   */

static void
case_he2(void)
{
	static const int modes[] = { 7, 6, 9, 12, 13 };
	struct __res_state st;
	unsigned char ans[512];
	char tr[1024];
	int i, r, e;

	switch (cur_id) {
	case 1:
		for (i = -1; i <= 7; i++)
			printf("HE201 h%d=[%s]\n", i, hstrerror(i));
		break;
	case 2:
	case 3:
		for (i = 0; i < (int)(sizeof(modes) / sizeof(modes[0]));
		    i++) {
			if (start_server(modes[i]) != 0) {
				printf("HE2%02d setup-fail\n", cur_id);
				return;
			}
			memset(&st, 0, sizeof(st));
			res_ninit(&st);
			setup_state(&st);
			errno = 0;
			r = res_nquery(&st, "www.example.test", C_IN,
			    cur_id == 2 ? T_A : T_TXT, ans, sizeof(ans));
			e = errno;
			printf("HE2%02d mode=%d r=%d errno=%d h=%d\n",
			    cur_id, modes[i], r, e, st.res_h_errno);
			res_ndestroy(&st);
			stop_server(tr, sizeof(tr));
		}
		break;
	default:
		break;
	}
}

static void
probe_he2(void)
{
	int i;

	for (i = 1; i <= 3; i++) {
		cur_id = i;
		fork_label = "HE2";
		forked(case_he2);
	}
}

/* SY5: remaining symbol presence.                                     */

static void
case_sy5(void)
{
	static const char *funcs[] = {
		"hstrerror", "herror", "gethostbyname", "gethostbyaddr",
		"gethostbyname2", "res_send_setqhook", "res_send_setrhook",
		"fp_resstat", "p_query", "fp_nquery", "ns_parse_ttl",
		"ns_sprintrrf", "loc_aton", "b64_ntop", "dn_count_labels",
		"res_hnok", "res_dnok", "res_ownok", "res_mailok",
		"res_randomid", "res_nrandomid", "res_nameinquery",
		"res_queriesmatch", "res_setservers", "res_getservers",
		"res_nopt", "res_nopt_rdata", "res_protocolname",
		"res_servicename", "res_buildprotolist",
		"res_destroyprotolist", "res_destroyservicelist",
		"ns_find_tsig", "dns_free_reply", "dns_print_reply",
		NULL
	};
	static const char *data[] = {
		"_res", "__res_9_state", "_h_errno", "__h_errno",
		"_ns_flagdata", NULL
	};
	char acc[4096];
	size_t o = 0;
	int i;

	switch (cur_id) {
	case 1:
		acc[0] = '\0';
		for (i = 0; funcs[i] != NULL; i++)
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%s=%d ", funcs[i],
			    dlsym(RTLD_DEFAULT, funcs[i]) != NULL);
		printf("SY501 %s\n", acc);
		break;
	case 2:
		acc[0] = '\0';
		for (i = 0; data[i] != NULL; i++)
			o += (size_t)snprintf(acc + o, sizeof(acc) - o,
			    "%s=%d ", data[i],
			    dlsym(RTLD_DEFAULT, data[i]) != NULL);
		printf("SY502 %s\n", acc);
		break;
	default:
		break;
	}
}

static void
probe_sy5(void)
{
	int i;

	for (i = 1; i <= 2; i++) {
		cur_id = i;
		fork_label = "SY5";
		forked(case_sy5);
	}
}

/* C319: breadth-23 groups.                                           */

/* R9: RES_OPTIONS option matrix beyond R8.                            */

static void
case_r9(void)
{
	struct __res_state st;
	const char *env = NULL;
	int vc, ed, ro, i6, tl, nc, nb, dn, nd;

	switch (cur_id) {
	case 1: env = "edns0 rotate"; break;
	case 2: env = "use-vc trust-ad"; break;
	case 3: env = "no-tld-query inet6 dname"; break;
	case 4: env = "nibble:foo.example nibble2:bar.example bitstring:baz.example"; break;
	case 5: env = "v6revmode:single"; break;
	case 6: env = "rotateXYZ edns0blah ndots:2x"; break;
	case 7: env = "inet6xyz"; break;
	default: break;
	}
	setenv("RES_OPTIONS", env, 1);
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	vc = (st.options & RES_USEVC) != 0;
	ed = (st.options & RES_USE_EDNS0) != 0;
	ro = (st.options & RES_ROTATE) != 0;
	i6 = (st.options & RES_USE_INET6) != 0;
	tl = (st.options & RES_NOTLDQUERY) != 0;
	nc = (st.options & RES_NOCHECKNAME) != 0;
	nb = (st.options & RES_NO_NIBBLE2) != 0;
	dn = (st.options & RES_USE_DNAME) != 0;
	nd = st.ndots;
	if (cur_id == 4) {
		printf("R904 nib=[%s] nib2=[%s] bs=[%s]\n",
		    res_get_nibblesuffix(&st), res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st));
	} else if (cur_id == 5) {
		setenv("RES_OPTIONS", "v6revmode:both", 1);
		res_ninit(&st);
		printf("R905 single=%d both=%d\n", nb,
		    (st.options & RES_NO_NIBBLE2) != 0);
	} else {
		printf("R9%02d [%s] vc=%d ed=%d rot=%d i6=%d tld=%d "
		    "nc=%d nb=%d dn=%d nd=%d\n", cur_id, env, vc, ed, ro,
		    i6, tl, nc, nb, dn, nd);
	}
	res_ndestroy(&st);
}

static void
probe_r9(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "R9";
		forked(case_r9);
	}
}

/* HE3: herror output formats.                                        */

static void
case_he3(void)
{
	int saved = dup(2);

	dup2(1, 2);
	switch (cur_id) {
	case 1: h_errno = 1; printf("HE301 "); herror("probe"); break;
	case 2: h_errno = 2; printf("HE302 "); herror(NULL); break;
	case 3: h_errno = 4; printf("HE303 "); herror(""); break;
	case 4: h_errno = 0; printf("HE304 "); herror("zero"); break;
	case 5: h_errno = 8; printf("HE305 "); herror("eight"); break;
	case 6: h_errno = -1; printf("HE306 "); herror("neg"); break;
	default:
		printf("HE307 [%s] [%s] [%s]\n", hstrerror(8),
		    hstrerror(100), hstrerror(INT_MAX));
		break;
	}
	fflush(stdout);
	dup2(saved, 2);
	close(saved);
}

static void
probe_he3(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "HE3";
		forked(case_he3);
	}
}

/* DX3: dn_comp/dn_expand compression and length edges.               */

static void
case_dx3(void)
{
	unsigned char buf[1024], msg[1024], out[512];
	char name[300];
	int r, r2, off;

	memset(buf, 0, sizeof(buf));
	memset(msg, 0, sizeof(msg));
	switch (cur_id) {
	case 1: {	/* escaped dot stays inside one label */
		unsigned char *dp[2];

		dp[0] = buf; dp[1] = NULL;
		r = dn_comp("a\\.b.example", buf, sizeof(buf), dp, NULL);
		printf("DX301 r=%d hex=%s\n", r,
		    r > 0 ? hexstr(buf, (size_t)r) : "-");
		break;
	}
	case 2: {	/* suffix matched through the second dnptrs entry */
		unsigned char *dp[3];

		dp[0] = buf; dp[1] = buf; dp[2] = NULL;
		r = dn_comp("www.example.test", buf, sizeof(buf), dp, NULL);
		dp[0] = buf; dp[1] = buf + r; dp[2] = NULL;
		r2 = dn_comp("ftp.example.test", buf + 100,
		    sizeof(buf) - 100, dp, NULL);
		printf("DX302 r=%d r2=%d hex=%s\n", r, r2,
		    r2 > 0 ? hexstr(buf + 100, (size_t)r2) : "-");
		break;
	}
	case 3: {	/* exact 255-byte expanded name */
		int n = 0, l, r3, e3;

		for (l = 0; l < 4; l++) {
			int lab = (l == 3) ? 61 : 63;
			int k;

			msg[n++] = (unsigned char)lab;
			for (k = 0; k < lab; k++) msg[n++] = 'a' + l;
		}
		msg[n++] = 0;
		r = dn_expand(msg, msg + n, msg, out, sizeof(out));
		errno = 0;
		r2 = dn_expand(msg, msg + n, msg, out, 254);
		e3 = errno;
		errno = 0;
		r3 = dn_expand(msg, msg + n, msg, out, 253);
		printf("DX303 msglen=%d full=%d exact=%d short=%d e=%d/%d\n",
		    n, r, r2, r3, e3, errno);
		break;
	}
	case 4: {	/* pointer to an invalid label length */
		msg[0] = 0xc0; msg[1] = 0x02;
		msg[2] = 0x41; msg[3] = 'x';
		errno = 0;
		r = dn_expand(msg, msg + 4, msg, out, sizeof(out));
		printf("DX304 r=%d errno=%d\n", r, errno);
		break;
	}
	case 5: {	/* dn_skipname: bad label flags and root */
		int e1, e2, e3;

		msg[0] = 0x40; msg[1] = 'x';
		errno = 0;
		r = dn_skipname(msg, msg + 2);
		e1 = errno;
		msg[0] = 0x41; msg[1] = 'x'; msg[2] = 0;
		errno = 0;
		r2 = dn_skipname(msg, msg + 3);
		e2 = errno;
		msg[0] = 0;
		errno = 0;
		off = dn_skipname(msg, msg + 1);
		e3 = errno;
		printf("DX305 bad64=%d e=%d bad65=%d e=%d root=%d e=%d\n",
		    r, e1, r2, e2, off, e3);
		break;
	}
	case 6: {	/* 255-byte name compiles, 256 does not */
		int l, n = 0, r255, r256, e255, e256;

		for (l = 0; l < 4; l++) {
			int lab = (l == 3) ? 61 : 63;

			memset(name + n, 'a' + l, (size_t)lab);
			n += lab;
			if (l < 3) name[n++] = '.';
		}
		name[n] = '\0';
		errno = 0;
		r255 = dn_comp(name, buf, sizeof(buf), NULL, NULL);
		e255 = errno;
		n = 0;
		for (l = 0; l < 4; l++) {
			int lab = (l == 3) ? 62 : 63;

			memset(name + n, 'a' + l, (size_t)lab);
			n += lab;
			if (l < 3) name[n++] = '.';
		}
		name[n] = '\0';
		errno = 0;
		r256 = dn_comp(name, buf, sizeof(buf), NULL, NULL);
		e256 = errno;
		printf("DX306 n255=%d e=%d n256=%d e=%d\n", r255, e255,
		    r256, e256);
		break;
	}
	default:	/* root and empty name compile identically */
		r = dn_comp(".", buf, sizeof(buf), NULL, NULL);
		r2 = dn_comp("", buf + 10, sizeof(buf) - 10, NULL, NULL);
		printf("DX307 root=%d empty=%d same=%d\n", r, r2,
		    r == r2 && memcmp(buf, buf + 10, (size_t)r) == 0);
		break;
	}
}

static void
probe_dx3(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "DX3";
		forked(case_dx3);
	}
}

/* NP3: ns_initparse/ns_parserr malformed sections.                   */

static int
np3_question(unsigned char *m, int off)
{
	m[off++] = 3; memcpy(m + off, "www", 3); off += 3;
	m[off++] = 7; memcpy(m + off, "example", 7); off += 7;
	m[off++] = 4; memcpy(m + off, "test", 4); off += 4;
	m[off++] = 0;
	ns_put16(T_A, m + off); off += 2;
	ns_put16(C_IN, m + off); off += 2;
	return off;
}

static void
case_np3(void)
{
	unsigned char m[512];
	ns_msg h;
	ns_rr rr;
	ns_rr2 rr2;
	int ml, r, off;

	memset(m, 0, sizeof(m));
	switch (cur_id) {
	case 1:		/* qdcount 2 but one question only */
		m[4] = 0; m[5] = 2;
		off = np3_question(m, 12);
		errno = 0;
		r = ns_initparse(m, off, &h);
		printf("NP301 init=%d errno=%d\n", r, errno);
		break;
	case 2:		/* answer RDATA cut short at init */
		m[4] = 0; m[5] = 1; m[6] = 0; m[7] = 1;
		off = np3_question(m, 12);
		m[off++] = 0xc0; m[off++] = 12;
		ns_put16(T_A, m + off); off += 2;
		ns_put16(C_IN, m + off); off += 2;
		ns_put32(60, m + off); off += 4;
		ns_put16(4, m + off); off += 2;
		m[off++] = 192; m[off++] = 0;
		errno = 0;
		r = ns_initparse(m, off, &h);
		printf("NP302 init=%d errno=%d\n", r, errno);
		break;
	case 3:		/* parserr rrnum -1: repeat then ENODEV */
		m[4] = 0; m[5] = 1; m[6] = 0; m[7] = 1;
		m[8] = 0; m[9] = 1; m[10] = 0; m[11] = 1;
		off = np3_question(m, 12);
		m[off++] = 0xc0; m[off++] = 12;
		ns_put16(T_A, m + off); off += 2;
		ns_put16(C_IN, m + off); off += 2;
		ns_put32(60, m + off); off += 4;
		ns_put16(4, m + off); off += 2;
		m[off++] = 192; m[off++] = 0; m[off++] = 2; m[off++] = 1;
		m[off++] = 0xc0; m[off++] = 12;
		ns_put16(T_NS, m + off); off += 2;
		ns_put16(C_IN, m + off); off += 2;
		ns_put32(60, m + off); off += 4;
		ns_put16(2, m + off); off += 2;
		m[off++] = 0xc0; m[off++] = 12;
		m[off++] = 0;
		ns_put16(T_OPT, m + off); off += 2;
		ns_put16(1232, m + off); off += 2;
		ns_put32(0, m + off); off += 4;
		ns_put16(0, m + off); off += 2;
		r = ns_initparse(m, off, &h);
		printf("NP303 init=%d", r);
		if (r == 0) {
			int i;

			for (i = 0; i < 4; i++) {
				errno = 0;
				r = ns_parserr(&h, ns_s_an, -1, &rr);
				printf(" [%d sec=%d rr=%d errno=%d]",
				    i, h._sect, h._rrnum, errno);
			}
		}
		printf("\n");
		break;
	case 4:		/* OPT with zero rdlength in additional */
		m[5] = 1; m[10] = 0; m[11] = 1;
		off = np3_question(m, 12);
		m[off++] = 0;
		ns_put16(T_OPT, m + off); off += 2;
		ns_put16(4096, m + off); off += 2;
		ns_put32(0, m + off); off += 4;
		ns_put16(0, m + off); off += 2;
		r = ns_initparse(m, off, &h);
		r = ns_parserr(&h, ns_s_ar, 0, &rr);
		printf("NP304 r=%d name=[%s] type=%d class=%d ttl=%u "
		    "rdlen=%d rdata=%d\n", r, ns_rr_name(rr), rr.type,
		    rr.rr_class, rr.ttl, rr.rdlength,
		    rr.rdata == NULL ? -1 : 0);
		break;
	case 5:		/* parserr2 on the question section */
		m[4] = 0; m[5] = 1;
		off = np3_question(m, 12);
		r = ns_initparse(m, off, &h);
		r = ns_parserr2(&h, ns_s_qd, 0, &rr2);
		printf("NP305 r=%d type=%d class=%d ttl=%u rdlen=%d "
		    "rdata=%d nnamel=%d\n", r, rr2.type, rr2.rr_class,
		    rr2.ttl, rr2.rdlength, rr2.rdata == NULL ? -1 : 0,
		    (int)rr2.nnamel);
		break;
	case 6:		/* compressed answer name via parserr2 */
		m[4] = 0; m[5] = 1; m[6] = 0; m[7] = 1;
		off = np3_question(m, 12);
		m[off++] = 0xc0; m[off++] = 12;
		ns_put16(T_A, m + off); off += 2;
		ns_put16(C_IN, m + off); off += 2;
		ns_put32(60, m + off); off += 4;
		ns_put16(4, m + off); off += 2;
		m[off++] = 192; m[off++] = 0; m[off++] = 2; m[off++] = 9;
		r = ns_initparse(m, off, &h);
		r = ns_parserr2(&h, ns_s_an, 0, &rr2);
		printf("NP306 r=%d type=%d nnamel=%d nnamehex=%s\n", r,
		    rr2.type, (int)rr2.nnamel, hexstr(rr2.nname, rr2.nnamel));
		break;
	default:	/* header-only lengths and an empty section */
		errno = 0;
		ml = ns_initparse(m, 11, &h);
		r = ns_initparse(m, 12, &h);
		errno = 0;
		off = ns_parserr(&h, ns_s_qd, 0, &rr);
		printf("NP307 len11=%d len12=%d rr=%d errno=%d\n", ml, r,
		    off, errno);
		break;
	}
}

static void
probe_np3(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "NP3";
		forked(case_np3);
	}
}

/* EO: res_nopt EDNS buffer sizes and rdata boundaries.               */

static void
case_eo(void)
{
	struct __res_state st;
	unsigned char q[512], buf[1024];
	int qlen, n0, r, r2, e;

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test", ns_c_in,
	    T_A, NULL, 0, NULL, q, sizeof(q));
	memcpy(buf, q, (size_t)qlen);
	n0 = qlen;
	switch (cur_id) {
	case 1:		/* buflen n0+11 works, n0+10 does not */
		errno = 0;
		r = res_nopt(&st, n0, buf, n0 + 11, 4096);
		buf[10] = buf[11] = 0;
		r2 = res_nopt(&st, n0, buf, n0 + 10, 4096);
		printf("EO01 eleven=%d ten=%d errno=%d ar=%d\n", r, r2,
		    errno, ns_get16(buf + 10));
		break;
	case 2:		/* anslen -2 and 70000 in the CLASS field */
		r = res_nopt(&st, n0, buf, sizeof(buf), -2);
		printf("EO02 neg2=%d hex=%s", r,
		    hexstr(buf + n0, (size_t)(r - n0)));
		memcpy(buf, q, (size_t)qlen);
		r2 = res_nopt(&st, n0, buf, sizeof(buf), 70000);
		printf(" huge=%d hex=%s\n", r2,
		    hexstr(buf + n0, (size_t)(r2 - n0)));
		break;
	case 3:		/* two OPTs in a row */
		r = res_nopt(&st, n0, buf, sizeof(buf), 512);
		r2 = res_nopt(&st, r, buf, sizeof(buf), 1232);
		printf("EO03 first=%d second=%d delta=%d ar=%d\n", r, r2,
		    r2 - r, ns_get16(buf + 10));
		break;
	case 4:		/* rdata len 0 then code 0xffff */
		r = res_nopt(&st, n0, buf, sizeof(buf), 1232);
		r2 = res_nopt_rdata(&st, r, buf, sizeof(buf), buf + n0 + 11,
		    0xffff, 0, NULL);
		printf("EO04 zero=%d hex=%s", r2,
		    hexstr(buf + r, (size_t)(r2 - r)));
		r2 = res_nopt_rdata(&st, r2, buf, sizeof(buf), buf + n0 + 11,
		    3, 4, (const u_char *)"abcd");
		printf(" four=%d hex=%s\n", r2,
		    hexstr(buf + r, (size_t)(r2 - r)));
		break;
	case 5:		/* rdata pointer before buf+2 and at ep */
		r = res_nopt(&st, n0, buf, sizeof(buf), 1232);
		errno = 0;
		r2 = res_nopt_rdata(&st, r, buf, sizeof(buf), buf + 1, 1, 0,
		    NULL);
		e = errno;
		errno = 0;
		r = res_nopt_rdata(&st, r, buf, sizeof(buf), buf + sizeof(buf),
		    1, 0, NULL);
		printf("EO05 early=%d e=%d atep=%d errno=%d\n", r2, e, r,
		    errno);
		break;
	case 6:		/* NULL buffer */
		r = res_nopt(&st, 0, NULL, 512, 512);
		printf("EO06 r=%d\n", r);
		break;
	default:	/* rdata exact boundary then one less */
		r = res_nopt(&st, n0, buf, sizeof(buf), 1232);
		r2 = res_nopt_rdata(&st, r, buf, r + 4 + 4, buf + n0 + 11,
		    7, 4, (const u_char *)"wxyz");
		e = r2;
		r2 = res_nopt_rdata(&st, r, buf, r + 4 + 3, buf + n0 + 11,
		    7, 4, (const u_char *)"wxyz");
		printf("EO07 exact=%d short=%d hex=%s\n", e, r2,
		    hexstr(buf + r, 8));
		break;
	}
	res_ndestroy(&st);
}

static void
probe_eo(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "EO";
		forked(case_eo);
	}
}

/* RQ: res_query/res_search continuation and error mapping.           */

static void
case_rq(void)
{
	struct __res_state st;
	unsigned char ans[2048];
	char trace[4096], addr[64] = "-";
	int r, mode;

	switch (cur_id) {
	case 1: mode = 40; break;	/* NXDOMAIN then answer */
	case 2: mode = 9; break;		/* always SERVFAIL */
	case 3: mode = 42; break;	/* NO_DATA then answer */
	case 4: mode = 44; break;	/* REFUSED then answer */
	case 5: mode = 43; break;	/* always NXDOMAIN */
	case 6: mode = 0; break;		/* answer */
	default: mode = 43; break;	/* always NXDOMAIN, trailing dot */
	}
	if (start_server(mode) != 0) {
		printf("RQ%02d setup-fail\n", cur_id);
		return;
	}
	search_state(&st);
	if (cur_id == 6) st.options &= ~(unsigned long)RES_DEFNAMES;
	errno = 0;
	if (cur_id == 7)
		r = res_nsearch(&st, "www.example.test.", C_IN, T_A, ans,
		    sizeof(ans));
	else
		r = res_nsearch(&st, "www", C_IN, T_A, ans, sizeof(ans));
	printf("RQ%02d r=%d errno=%d h=%d rhe=%d addr=%s trace=[%s]\n",
	    cur_id, r, errno, h_errno, st.res_h_errno,
	    (ans_addr(ans, r, addr, sizeof(addr)), addr),
	    (stop_server(trace, sizeof(trace)), trace));
	res_ndestroy(&st);
}

static void
probe_rq(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "RQ";
		forked(case_rq);
	}
}

/* SW: res_send split-write and truncation corners.                   */

static void
case_sw(void)
{
	struct __res_state st;
	unsigned char q[512], ans[4096];
	int qlen, r, e, mode, ansl;

	switch (cur_id) {
	case 1: mode = 45; ansl = 512; break;
	case 2: mode = 46; ansl = 512; break;
	case 3: mode = 47; ansl = 512; break;
	case 4: mode = 46; ansl = 511; break;
	case 5: mode = 45; ansl = (int)sizeof(ans); break;
	case 6: mode = 45; ansl = 12; break;
	default: mode = 5; ansl = 20; break;
	}
	if (start_server(mode) != 0) {
		printf("SW%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test", ns_c_in,
	    T_A, NULL, 0, NULL, q, sizeof(q));
	errno = 0;
	r = res_nsend(&st, q, qlen, ans, ansl);
	e = errno;
	printf("SW%02d mode=%d anslen=%d r=%d errno=%d tc=%d\n", cur_id,
	    mode, ansl, r, e, r >= 2 ? ((ans[2] >> 1) & 1) : -1);
	{
		char trace[4096];

		stop_server(trace, sizeof(trace));
	}
	res_ndestroy(&st);
}

static void
probe_sw(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "SW";
		forked(case_sw);
	}
}

/* TB3: TCP fallback reassembly and truncation more.                  */

static void
case_tb3(void)
{
	struct __res_state st;
	unsigned char q[512], ans[4096];
	char summary[512];
	int qlen, r, e, mode, ansl, usevc;

	switch (cur_id) {
	case 1: mode = 60; ansl = (int)sizeof(ans); usevc = 1; break;
	case 2: mode = 61; ansl = (int)sizeof(ans); usevc = 1; break;
	case 3: mode = 39; ansl = 13; usevc = 1; break;
	case 4: mode = 39; ansl = 12; usevc = 1; break;
	case 5: mode = 30; ansl = (int)sizeof(ans); usevc = 1; break;
	case 6: mode = 35; ansl = (int)sizeof(ans); usevc = 0; break;
	default: mode = 20; ansl = 34; usevc = 0; break;
	}
	if (start_srv2(mode) != 0) {
		printf("TB3%02d setup-fail\n", cur_id);
		return;
	}
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	setup_state(&st);
	st.retry = 1;
	st.retrans = 1;
	if (usevc) st.options |= RES_USEVC;
	if (cur_id == 6) st.options |= RES_IGNTC;
	qlen = res_nmkquery(&st, ns_o_query, "www.example.test", ns_c_in,
	    T_A, NULL, 0, NULL, q, sizeof(q));
	errno = 0;
	r = res_nsend(&st, q, qlen, ans, ansl);
	e = errno;
	stop_srv2(summary, sizeof(summary));
	printf("TB3%02d mode=%d anslen=%d r=%d errno=%d tc=%d h=%d "
	    "cap=[%s]\n", cur_id, mode, ansl, r, e,
	    r >= 2 ? ((ans[2] >> 1) & 1) : -1, st.res_h_errno, summary);
	res_ndestroy(&st);
}

static void
probe_tb3(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "TB3";
		forked(case_tb3);
	}
}

/* MT3: resolver reentrancy and fork safety.                          */

static int mt3_res[4];
static int mt3_ndots[2];
static struct __res_state *mt3_state[2];
static pthread_mutex_t mt3_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t mt3_cv = PTHREAD_COND_INITIALIZER;
static int mt3_ready, mt3_go;

static void *
mt3_worker(void *arg)
{
	long i = (long)arg;
	struct __res_state *st = __res_state();
	unsigned char q[512], ans[2048];
	int qlen;

	res_ninit(st);
	setup_state(st);
	st->ndots = (int)(9 + i);
	mt3_ndots[i] = st->ndots;
	mt3_state[i] = st;
	pthread_mutex_lock(&mt3_mu);
	mt3_ready++;
	pthread_cond_broadcast(&mt3_cv);
	while (!mt3_go) pthread_cond_wait(&mt3_cv, &mt3_mu);
	pthread_mutex_unlock(&mt3_mu);
	qlen = res_nmkquery(st, ns_o_query, "www.example.test", ns_c_in,
	    T_A, NULL, 0, NULL, q, sizeof(q));
	mt3_res[i] = res_nsend(st, q, qlen, ans, sizeof(ans));
	res_ndestroy(st);
	return (NULL);
}

static void
case_mt3(void)
{
	switch (cur_id) {
	case 1: {	/* child queries with the inherited state */
		struct __res_state *st = __res_state();
		int fd[2], v = -1, nd;

		if (start_server(0) != 0) {
			printf("MT301 setup-fail\n");
			return;
		}
		res_init();
		setup_state(st);
		nd = st->ndots;
		pipe(fd);
		if (fork() == 0) {
			unsigned char q[512], ans[2048];
			int qlen;

			close(fd[0]);
			qlen = res_nmkquery(st, ns_o_query,
			    "www.example.test", ns_c_in, T_A, NULL, 0,
			    NULL, q, sizeof(q));
			v = res_nsend(st, q, qlen, ans, sizeof(ans));
			(void)!write(fd[1], &v, sizeof(v));
			_exit(0);
		}
		close(fd[1]);
		(void)!read(fd[0], &v, sizeof(v));
		close(fd[0]);
		wait(NULL);
		printf("MT301 child=%d parent_ndots=%d same=%d\n", v,
		    st->ndots, nd == st->ndots);
		{
			char trace[4096];

			stop_server(trace, sizeof(trace));
		}
		break;
	}
	case 2: {	/* child state edits do not reach the parent */
		struct __res_state *st = __res_state();
		int fd[2], v[3] = { -1, -1, -1 }, nd, op, vc;

		res_init();
		nd = st->ndots;
		op = (int)st->options;
		vc = st->_vcsock;
		pipe(fd);
		if (fork() == 0) {
			close(fd[0]);
			st->ndots = 9;
			st->options |= RES_DEBUG;
			st->_vcsock = 42;
			v[0] = st->ndots;
			v[1] = (int)(st->options & RES_DEBUG) != 0;
			v[2] = st->_vcsock;
			(void)!write(fd[1], v, sizeof(v));
			_exit(0);
		}
		close(fd[1]);
		(void)!read(fd[0], v, sizeof(v));
		close(fd[0]);
		wait(NULL);
		printf("MT302 child=%d/%d/%d parent_same=%d/%d/%d\n", v[0],
		    v[1], v[2], st->ndots == nd,
		    (int)(st->options & RES_DEBUG) == (op & RES_DEBUG),
		    st->_vcsock == vc);
		break;
	}
	case 3: {	/* two concurrent thread states both query */
		pthread_t t[2];
		int i;

		if (start_server(0) != 0) {
			printf("MT303 setup-fail\n");
			return;
		}
		mt3_ready = mt3_go = 0;
		for (i = 0; i < 2; i++)
			pthread_create(&t[i], NULL, mt3_worker, (void *)(long)i);
		pthread_mutex_lock(&mt3_mu);
		while (mt3_ready < 2) pthread_cond_wait(&mt3_cv, &mt3_mu);
		mt3_go = 1;
		pthread_cond_broadcast(&mt3_cv);
		pthread_mutex_unlock(&mt3_mu);
		for (i = 0; i < 2; i++) pthread_join(t[i], NULL);
		{
			char trace[4096];
			int n = 0;
			char *p;

			stop_server(trace, sizeof(trace));
			for (p = trace; (p = strstr(p, "www.example.test"));
			    p++) n++;
			printf("MT303 r=%d/%d distinct=%d queries=%d\n",
			    mt3_res[0], mt3_res[1],
			    mt3_state[0] != mt3_state[1], n);
		}
		break;
	}
	case 4: {	/* fork from a worker: state is the thread's copy */
		pthread_t t;
		char trace[4096];

		if (start_server(0) != 0) {
			printf("MT304 setup-fail\n");
			return;
		}
		mt3_go = 1;
		pthread_create(&t, NULL, mt3_worker, (void *)0L);
		pthread_join(t, NULL);
		stop_server(trace, sizeof(trace));
		printf("MT304 worker_ndots=%d main_fresh=%d\n",
		    mt3_ndots[0], __res_state()->options == 0);
		break;
	}
	case 5: {	/* h_errno isolation between two threads */
		pthread_t t[2];
		int i;
		char trace[4096];

		if (start_server(0) != 0) {
			printf("MT305 setup-fail\n");
			return;
		}
		mt3_go = 1;
		h_errno = 3;
		for (i = 0; i < 2; i++)
			pthread_create(&t[i], NULL, mt3_worker, (void *)(long)i);
		for (i = 0; i < 2; i++) pthread_join(t[i], NULL);
		stop_server(trace, sizeof(trace));
		printf("MT305 main=%d\n", h_errno);
		break;
	}
	case 6: {	/* thread exit without ndestroy leaves a fresh state */
		pthread_t t;
		char trace[4096];

		if (start_server(0) != 0) {
			printf("MT306 setup-fail\n");
			return;
		}
		mt3_go = 1;
		pthread_create(&t, NULL, mt3_worker, (void *)0L);
		pthread_join(t, NULL);
		pthread_create(&t, NULL, mt3_worker, (void *)1L);
		pthread_join(t, NULL);
		stop_server(trace, sizeof(trace));
		printf("MT306 vcsock=%d ext=%d\n", mt3_state[1]->_vcsock,
		    mt3_state[1]->_u._ext.ext != NULL);
		break;
	}
	default: {	/* child res_nclose does not break the parent socket */
		struct __res_state st;
		unsigned char q[512], ans[2048];
		char summary[512];
		int qlen, r1, r2, fd[2], c = -1;

		if (start_srv2(22) != 0) {
			printf("MT307 setup-fail\n");
			return;
		}
		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		setup_state(&st);
		st.options |= RES_USEVC | RES_STAYOPEN;
		qlen = res_nmkquery(&st, ns_o_query, "www.example.test",
		    ns_c_in, T_A, NULL, 0, NULL, q, sizeof(q));
		r1 = res_nsend(&st, q, qlen, ans, sizeof(ans));
		pipe(fd);
		if (fork() == 0) {
			close(fd[0]);
			res_nclose(&st);
			(void)!write(fd[1], &c, sizeof(c));
			_exit(0);
		}
		close(fd[1]);
		(void)!read(fd[0], &c, sizeof(c));
		close(fd[0]);
		wait(NULL);
		r2 = res_nsend(&st, q, qlen, ans, sizeof(ans));
		stop_srv2(summary, sizeof(summary));
		printf("MT307 r=%d/%d cap=[%s]\n", r1, r2, summary);
		res_ndestroy(&st);
		break;
	}
	}
}

static void
probe_mt3(void)
{
	int i;

	for (i = 1; i <= 7; i++) {
		cur_id = i;
		fork_label = "MT3";
		forked(case_mt3);
	}
}


int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];
	if (argc > 1 && strcmp(argv[1], "--fresh") == 0) {
		case_fresh();
		return (0);
	}
	snprintf(exe_path, sizeof(exe_path), "%s", argv[0]);
	/* launchd's XPC_FLAGS breaks mDNS lookups and is cached at
	 * process start, so restart before any resolver call. */
	if (getenv("XPC_FLAGS") != NULL) {
		unsetenv("XPC_FLAGS");
		execvp(argv[0], argv);
	}
	if (getenv("OBJC_DISABLE_INITIALIZE_FORK_SAFETY") == NULL) {
		setenv("OBJC_DISABLE_INITIALIZE_FORK_SAFETY", "YES", 1);
		execvp(argv[0], argv);
	}
	env_clear();

	probe_mkq();
	probe_send();
	probe_dnsfile();
	probe_tsig2();
	probe_phelp();
	probe_hbn();
	probe_xl();
	probe_nname();
	probe_print();
	probe_rhelp();
	probe_search();
	probe_hbn2();
	probe_edns();
	probe_dnedge();
	probe_nsmsg();
	probe_ttldate();
	probe_srvset();
	probe_ednsopt();
	probe_retry();
	probe_alias();
	probe_qdomain();
	probe_conf();
	probe_optbits();
	probe_compress();
	probe_search2();
	probe_edns2();
	probe_retry2();
	probe_conf2();
	probe_dnedge2();
	probe_edns3();
	probe_retry3();
	probe_host2();
	probe_state2();
	probe_hchars();
	probe_popt2();
	probe_nuncomp();
	probe_dcomp();
	probe_ra();
	probe_tb();
	probe_herr();
	probe_gai();
	probe_ednsq();
	probe_mkq2();
	probe_rotate();
	probe_nameinq();
	probe_rcode();
	probe_ednstcp();
	probe_thread();
	probe_syms();
	probe_io();
	probe_ap();
	probe_thread2();
	probe_nsend2();
	probe_conf3();
	probe_dv();
	probe_db();
	probe_ts();
	probe_by();
	probe_th3();
	probe_nsend3();
	probe_fz();
	probe_syms2();
	probe_ng();
	probe_nu2();
	probe_mc();
	probe_sd();
	probe_lo();
	probe_b6();
	probe_sp();
	probe_pq();
	probe_pn();
	probe_ha();
	probe_ev();
	probe_t4();
	probe_n4();
	probe_ed5();
	probe_sy3();
	probe_r7();
	probe_qb();
	probe_dx();
	probe_np();
	probe_dq();
	probe_di();
	probe_hf();
	probe_mt();
	probe_sy4();
	probe_r8();
	probe_n5();
	probe_tb2();
	probe_dx2();
	probe_np2();
	probe_ev2();
	probe_mt2();
	probe_aa();
	probe_he2();
	probe_sy5();
	probe_r9();
	probe_he3();
	probe_dx3();
	probe_np3();
	probe_eo();
	probe_rq();
	probe_sw();
	probe_tb3();
	probe_mt3();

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
			fprintf(stderr, "C319: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C319-CHECK NOTE line %zu documented diff\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C319-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C319-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C319-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
