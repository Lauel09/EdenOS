/*
 * C224: libresolv breadth-9 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice (successor of C220; C194/C204/C210/C215/C220 slices not redone):
 *   Q fp_query/p_query remaining printing (fp_nquery was C220 F)
 *   O res_nisourserver/res_isourserver, res_nclose/res_ndestroy state
 *     effects, res_get_nibblesuffix2/res_get_bitstringsuffix,
 *     __h_errno_set direct edges
 *   T ns_find_tsig/ns_verify (NULL key), res_nsendsigned bad-alg
 *   D dns_util class/type string+number, dns_parse_packet/question/
 *     resource_record and dns_print_* (deprecated SDK API, no network)
 *   P res_protocolname/res_servicename + build/destroy list edges
 *   N ns_get16/32 + ns_put16/32 wire bytes, dn_expand/dn_skipname/
 *     ns_name_unpack leftover boundary combos
 *   R dretrans re-probe of the C220 I18 nscount note (not assumed)
 *   Z res_findzonecut/res_findzonecut2 against a scripted local server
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
#include <sys/un.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#include <netdb.h>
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
		fprintf(stderr, "C224: out of memory\n");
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

static const char *
errstr(int r)
{
	static char b[32];

	if (r >= 0) return "err=-";
	snprintf(b, sizeof(b), "err=%d", errno);
	return b;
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
}

/* Capture a FILE* print function into a sanitized one-line suffix. */
static void
print_capture(char *dst, size_t dstsz, void (*fn)(FILE *, void *), void *arg)
{
	char *buf = NULL;
	size_t sz = 0;
	FILE *ms = open_memstream(&buf, &sz);

	if (ms == NULL) {
		snprintf(dst, dstsz, "memstream-fail");
		return;
	}
	fn(ms, arg);
	fclose(ms);
	if (buf != NULL) {
		sanitize(buf);
		snprintf(dst, dstsz, "%s", buf);
		free(buf);
	} else {
		snprintf(dst, dstsz, "");
	}
}

/* ------------------------------------------------------------------ */
/* Q: fp_query/p_query. fp_query passes NS_PACKETSZ as the length.    */

static unsigned char *
build_msg(unsigned char *m, int kind, int *len)
{
	HEADER *h = (HEADER *)m;
	unsigned char *p;

	memset(m, 0, 512);
	h->id = htons(4660);
	switch (kind) {
	case 0:		/* header only */
		h->rd = 1;
		*len = 12;
		return m;
	case 1:		/* plain query */
		h->rd = 1;
		h->qdcount = htons(1);
		p = m + 12;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 4; memcpy(p, "test", 4); p += 4;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		*len = (int)(p - m);
		return m;
	case 2:		/* answer + OPT additional */
		h->qr = 1; h->rd = 1; h->ra = 1;
		h->qdcount = htons(1);
		h->ancount = htons(1);
		h->arcount = htons(1);
		p = m + 12;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 4; memcpy(p, "test", 4); p += 4;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		*p++ = 0xc0; *p++ = 0x0c;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(300, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 1; p += 4;
		*p++ = 0;
		ns_put16(ns_t_opt, p); p += 2;
		ns_put16(4096, p); p += 2;
		ns_put32(0, p); p += 4;
		ns_put16(0, p); p += 2;
		*len = (int)(p - m);
		return m;
	case 3:		/* lying qdcount, no question bytes (zero padded) */
		h->qdcount = htons(1);
		*len = 12;
		return m;
	case 4:		/* bad qname label byte 64 */
		h->qdcount = htons(1);
		m[12] = 64;
		memset(m + 13, 'a', 20);
		*len = 33;
		return m;
	default:	/* UPDATE-like: opcode 5, zone+update sections */
		h->opcode = 5;
		h->qdcount = htons(1);
		h->ancount = htons(1);
		p = m + 12;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 4; memcpy(p, "test", 4); p += 4;
		*p++ = 0;
		ns_put16(T_SOA, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(0, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 9; p += 4;
		*len = (int)(p - m);
		return m;
	}
}

static void
case_fpq(void)
{
	unsigned char msg[512];
	int len = 0;
	char *buf = NULL;
	size_t sz = 0;
	FILE *ms;
	struct __res_state *g;

	switch (cur_id) {
	case 1: build_msg(msg, 1, &len); break;
	case 2: build_msg(msg, 0, &len); break;
	case 3: build_msg(msg, 2, &len); break;
	case 4: build_msg(msg, 3, &len); break;
	case 5: build_msg(msg, 4, &len); break;
	case 6: build_msg(msg, 1, &len); break;
	case 7: build_msg(msg, 2, &len); break;
	case 8: build_msg(msg, 1, &len); break;
	case 9: build_msg(msg, 1, &len); break;
	case 10: build_msg(msg, 2, &len); break;
	case 11: build_msg(msg, 1, &len); break;
	case 12: build_msg(msg, 1, &len); break;
	case 13: build_msg(msg, 5, &len); break;
	case 14: build_msg(msg, 1, &len); break;
	case 15: build_msg(msg, 2, &len); break;
	default: build_msg(msg, 1, &len); break;
	}
	if (cur_id == 10) {	/* p_query prints to stdout (the pipe) */
		p_query(msg);
		return;
	}
	if (cur_id == 11) {	/* fp_query NULL msg */
		fp_query(NULL, stdout);
		printf("Q11 survived\n");
		return;
	}
	if (cur_id == 12) {	/* fp_query NULL file */
		fp_query(msg, NULL);
		printf("Q12 survived\n");
		return;
	}
	if (cur_id != 13) {
		res_init();
		g = __res_state();
		if (cur_id == 6) g->pfcode = RES_PRF_HEADX;
		if (cur_id == 7) g->pfcode = 0xffffffffU;
		if (cur_id == 14) g->pfcode = RES_PRF_QUES;
		if (cur_id == 15) g->pfcode = RES_PRF_REPLY;
	}
	ms = open_memstream(&buf, &sz);
	if (ms == NULL) {
		printf("Q%02d memstream-fail\n", cur_id);
		return;
	}
	if (cur_id == 8)	/* fp_nquery negative length */
		fp_nquery(msg, -5, ms);
	else if (cur_id == 9)	/* fp_nquery truncated header */
		fp_nquery(msg, 5, ms);
	else if (cur_id == 14)	/* fp_nquery len past question, pfcode QUES */
		fp_nquery(msg, 512, ms);
	else
		fp_query(msg, ms);
	fclose(ms);
	if (buf != NULL) {
		sanitize(buf);
		printf("Q%02d len=%d [%s]\n", cur_id, len, buf);
		free(buf);
	} else {
		printf("Q%02d len=%d []\n", cur_id, len);
	}
}

static void
probe_fpq(void)
{
	int i;

	for (i = 1; i <= 15; i++) {
		cur_id = i;
		fork_label = "Q";
		forked(case_fpq);
	}
}

/* ------------------------------------------------------------------ */
/* O: ourserver, close/destroy, suffix getters, __h_errno_set.       */

static void
case_suffix(void)
{
	struct __res_state st;

	memset(&st, 0, sizeof(st));
	switch (cur_id) {
	case 1:		/* zeroed state: ext NULL fallbacks */
		printf("O01 zero nib=[%s] suf2=[%s] bit=[%s]\n",
		    res_get_nibblesuffix(&st), res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st));
		break;
	case 2:		/* after res_ninit */
		res_ninit(&st);
		printf("O02 init nib=[%s] suf2=[%s] bit=[%s] nsc=%d\n",
		    res_get_nibblesuffix(&st), res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st), st.nscount);
		break;
	case 3:		/* after res_ndestroy of an inited state */
		res_ninit(&st);
		res_ndestroy(&st);
		printf("O03 dest nib=[%s] suf2=[%s] bit=[%s] initbit=%d "
		    "extnull=%d vc=%d\n",
		    res_get_nibblesuffix(&st), res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st),
		    (st.options & RES_INIT) != 0,
		    st._u._ext.ext == NULL, st._vcsock);
		break;
	case 4:		/* ndestroy on zeroed _pad=0 state */
		st.options = RES_INIT | RES_DEBUG;
		st._vcsock = -1;
		st._pad = 0;
		res_ndestroy(&st);
		printf("O04 pad0 opt=0x%lx pad=%u extnull=%d suf2=[%s] bit=[%s]\n",
		    (unsigned long)st.options, st._pad,
		    st._u._ext.ext == NULL, res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st));
		break;
	case 5:		/* ndestroy on zeroed _pad=9 state */
		st.options = RES_INIT | RES_DEBUG;
		st._vcsock = -1;
		st._pad = 9;
		res_ndestroy(&st);
		printf("O05 pad9 opt=0x%lx pad=%u extnull=%d suf2=[%s] bit=[%s]\n",
		    (unsigned long)st.options, st._pad,
		    st._u._ext.ext == NULL, res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st));
		break;
	case 6:		/* ndestroy with _pad forced 0 after ninit */
		res_ninit(&st);
		st._pad = 0;
		res_ndestroy(&st);
		printf("O06 pad0init nib=[%s] suf2=[%s] bit=[%s] extnull=%d pad=%u\n",
		    res_get_nibblesuffix(&st), res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st), st._u._ext.ext == NULL,
		    st._pad);
		break;
	case 7:		/* double ndestroy */
		res_ninit(&st);
		res_ndestroy(&st);
		res_ndestroy(&st);
		printf("O07 dbl nib=[%s] extnull=%d initbit=%d\n",
		    res_get_nibblesuffix(&st), st._u._ext.ext == NULL,
		    (st.options & RES_INIT) != 0);
		break;
	case 8:		/* getter with ext nulled (no destroy) */
		res_ninit(&st);
		st._u._ext.ext = NULL;
		printf("O08 extnull nib=[%s] suf2=[%s] bit=[%s] initbit=%d\n",
		    res_get_nibblesuffix(&st), res_get_nibblesuffix2(&st),
		    res_get_bitstringsuffix(&st),
		    (st.options & RES_INIT) != 0);
		break;
	case 9:		/* getter NULL state crashes */
		printf("O09 [%s]\n", res_get_nibblesuffix2(NULL));
		break;
	case 10:	/* bitstring getter NULL state crashes */
		printf("O10 [%s]\n", res_get_bitstringsuffix(NULL));
		break;
	default:
		break;
	}
}

static void
case_close(void)
{
	struct __res_state st;
	int fds1[2], fds2[2];
	int k, vcclosed, s0closed, flags_after;

	memset(&st, 0, sizeof(st));
	st._vcsock = -1;
	for (k = 0; k < MAXNS; k++) st._u._ext.nssocks[k] = -1;
	switch (cur_id) {
	case 1:		/* nclose closes _vcsock and clears flags */
		res_ninit(&st);
		if (pipe(fds1) != 0 || pipe(fds2) != 0) break;
		st._vcsock = fds1[0];
		st._flags = RES_F_VC | RES_F_CONN | 0x40;
		st._pad = 9;
		st._u._ext.nssocks[0] = fds2[0];
		if (st.nscount > 1)
			st._u._ext.nssocks[1] = fds1[1];
		res_nclose(&st);
		vcclosed = fcntl(fds1[0], F_GETFD) == -1 && errno == EBADF;
		s0closed = fcntl(fds2[0], F_GETFD) == -1 && errno == EBADF;
		flags_after = (int)st._flags;
		printf("O11 close vc=%d s0=%d flags=0x%x vcfield=%d "
		    "nsc=%d optinit=%d\n", vcclosed, s0closed, flags_after,
		    st._vcsock, st.nscount, (st.options & RES_INIT) != 0);
		close(fds1[1]);
		if (st.nscount > 1) {
			/* fds1[1] was closed as nssocks[1] if set */
		} else {
			close(fds2[1]);
		}
		break;
	case 2:		/* nclose twice is a no-op the second time */
		res_ninit(&st);
		if (pipe(fds1) != 0) break;
		st._vcsock = fds1[0];
		st._flags = RES_F_VC;
		res_nclose(&st);
		res_nclose(&st);
		printf("O12 dblclose vcfield=%d flags=0x%x\n",
		    st._vcsock, (int)st._flags);
		break;
	case 3:		/* nclose on zeroed state changes nothing */
		st._pad = 0;
		st._flags = 0x1234;
		st.options = RES_DEBUG;
		res_nclose(&st);
		printf("O13 zero flags=0x%x vcfield=%d opt=0x%lx\n",
		    (int)st._flags, st._vcsock, (unsigned long)st.options);
		break;
	case 4:		/* nclose NULL crashes */
		res_nclose(NULL);
		printf("O14 survived\n");
		break;
	case 5:		/* ndestroy NULL crashes */
		res_ndestroy(NULL);
		printf("O15 survived\n");
		break;
	case 6:		/* nclose with _pad<9 skips nssocks loop */
		res_ninit(&st);
		if (pipe(fds1) != 0) break;
		st._pad = 0;
		st._u._ext.nssocks[0] = fds1[0];
		st._vcsock = -1;
		res_nclose(&st);
		s0closed = fcntl(fds1[0], F_GETFD) != -1;
		printf("O16 pad0socks s0open=%d sock0fd=%d\n",
		    s0closed, st._u._ext.nssocks[0] == fds1[0]);
		close(fds1[0]);
		close(fds1[1]);
		break;
	default:
		break;
	}
}

static void
case_herrnoset(void)
{
	static const int vals[5] = { 0, 1, -5, 999, 2147483647 };
	struct __res_state st;
	int v;

	if (cur_id == 6) {
		__h_errno_set(NULL, 3);
		printf("O21 survived\n");
		return;
	}
	v = vals[cur_id - 1];
	memset(&st, 0, sizeof(st));
	st.ndots = 5;
	h_errno = 77;
	st.res_h_errno = 88;
	__h_errno_set(&st, v);
	printf("O%02d set(%d) h=%d rhe=%d ndots=%d\n", 16 + cur_id, v,
	    h_errno, st.res_h_errno, st.ndots);
}

static void
setup_two_servers(struct __res_state *st, int v6second)
{
	union res_sockaddr_union u[2];

	memset(u, 0, sizeof(*u) * 2);
	u[0].sin.sin_family = AF_INET;
	u[0].sin.sin_port = htons(15353);
	u[0].sin.sin_addr.s_addr = htonl(0x7f000001);
	res_setservers(st, u, 1);
	if (v6second) {
		union res_sockaddr_union u2[2];

		memcpy(u2, u, sizeof(u2));
		u2[1].sin6.sin6_family = AF_INET6;
		u2[1].sin6.sin6_port = htons(15353);
		memset(&u2[1].sin6.sin6_addr, 0, sizeof(u2[1].sin6.sin6_addr));
		u2[1].sin6.sin6_addr.s6_addr[15] = 1;
		res_setservers(st, u2, 2);
	}
}

static void
case_ourserver(void)
{
	struct __res_state st;
	struct sockaddr_in q4;
	struct sockaddr_in6 q6;
	struct sockaddr_un qu;
	int r = -99, r2 = -99;

	memset(&st, 0, sizeof(st));
	memset(&q4, 0, sizeof(q4));
	q4.sin_family = AF_INET;
	q4.sin_port = htons(15353);
	q4.sin_addr.s_addr = htonl(0x7f000001);
	memset(&q6, 0, sizeof(q6));
	q6.sin6_family = AF_INET6;
	q6.sin6_port = htons(15353);
	q6.sin6_addr.s6_addr[15] = 1;
	memset(&qu, 0, sizeof(qu));
	qu.sun_family = AF_UNIX;
	switch (cur_id) {
	case 1:
		res_ninit(&st);
		setup_two_servers(&st, 0);
		r = res_nisourserver(&st, &q4);
		printf("O22 exact=%d nsc=%d\n", r, st.nscount);
		break;
	case 2:
		res_ninit(&st);
		setup_two_servers(&st, 0);
		q4.sin_port = htons(54);
		r = res_nisourserver(&st, &q4);
		printf("O23 port54=%d\n", r);
		break;
	case 3:
		res_ninit(&st);
		setup_two_servers(&st, 0);
		q4.sin_addr.s_addr = htonl(0x7f000002);
		r = res_nisourserver(&st, &q4);
		printf("O24 addr2=%d\n", r);
		break;
	case 4: {	/* server addr ANY matches any query addr */
		union res_sockaddr_union u;

		res_ninit(&st);
		memset(&u, 0, sizeof(u));
		u.sin.sin_family = AF_INET;
		u.sin.sin_port = htons(15353);
		u.sin.sin_addr.s_addr = 0;
		res_setservers(&st, &u, 1);
		q4.sin_addr.s_addr = htonl(0x0a000009);
		r = res_nisourserver(&st, &q4);
		printf("O25 anysrv=%d\n", r);
		break;
	}
	case 5:
		res_ninit(&st);
		setup_two_servers(&st, 1);
		r = res_nisourserver(&st, (struct sockaddr_in *)&q6);
		r2 = res_nisourserver(&st, &q4);
		printf("O26 v6=%d v4=%d nsc=%d\n", r, r2, st.nscount);
		break;
	case 6:
		res_ninit(&st);
		setup_two_servers(&st, 1);
		q6.sin6_addr.s6_addr[15] = 2;
		r = res_nisourserver(&st, (struct sockaddr_in *)&q6);
		printf("O27 v6addr2=%d\n", r);
		break;
	case 7:		/* v6 query against v4-only server list */
		res_ninit(&st);
		setup_two_servers(&st, 0);
		r = res_nisourserver(&st, (struct sockaddr_in *)&q6);
		printf("O28 v6vs4=%d\n", r);
		break;
	case 8:
		res_ninit(&st);
		setup_two_servers(&st, 1);
		r = res_nisourserver(&st, (struct sockaddr_in *)&qu);
		printf("O29 unix=%d\n", r);
		break;
	case 9:		/* family 0 query */
		res_ninit(&st);
		setup_two_servers(&st, 1);
		q4.sin_family = 0;
		r = res_nisourserver(&st, &q4);
		printf("O30 fam0=%d\n", r);
		break;
	case 10:	/* nscount forced 0 */
		res_ninit(&st);
		setup_two_servers(&st, 0);
		st.nscount = 0;
		if (st._u._ext.ext != NULL) st._u._ext.nscount = 0;
		r = res_nisourserver(&st, &q4);
		printf("O31 nsc0=%d getnsc=%d\n", r, st.nscount);
		break;
	case 11:	/* global res_isourserver after res_init+setservers */
		res_init();
		{
			struct __res_state *g = __res_state();

			setup_two_servers(g, 0);
			r = res_isourserver(&q4);
			q4.sin_port = htons(54);
			r2 = res_isourserver(&q4);
			printf("O32 glob exact=%d port54=%d\n", r, r2);
		}
		break;
	case 12:	/* NULL statp crashes */
		setup_two_servers(&st, 0);
		r = res_nisourserver(NULL, &q4);
		printf("O33 survived r=%d\n", r);
		break;
	case 13:	/* NULL inp crashes */
		res_ninit(&st);
		setup_two_servers(&st, 0);
		r = res_nisourserver(&st, NULL);
		printf("O34 survived r=%d\n", r);
		break;
	default:
		break;
	}
}

static void
probe_o(void)
{
	int i;

	for (i = 1; i <= 10; i++) {
		cur_id = i;
		fork_label = "O";
		forked(case_suffix);
	}
	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "O";
		forked(case_close);
	}
	for (i = 1; i <= 6; i++) {
		cur_id = i;
		fork_label = "O";
		forked(case_herrnoset);
	}
	for (i = 1; i <= 13; i++) {
		cur_id = i;
		fork_label = "O";
		forked(case_ourserver);
	}
}

/* ------------------------------------------------------------------ */
/* T: TSIG find/verify (NULL key) and sendsigned bad-alg.            */

struct tsigspec {
	int siglen;
	int errfield;
	const char *alg;
	int rdlen_delta;
	int have_tsig;
	int arcount;
	int second_is_tsig;
};

static int
build_tsig_msg(unsigned char *m, const struct tsigspec *sp, int32_t timesigned)
{
	HEADER *h = (HEADER *)m;
	unsigned char *p;
	unsigned char *lenp, *rdata;
	int i;

	memset(m, 0, 512);
	h->id = htons(0x1234);
	h->qr = 1;
	h->qdcount = htons(1);
	h->arcount = htons(sp->arcount);
	p = m + 12;
	*p++ = 3; memcpy(p, "www", 3); p += 3;
	*p++ = 7; memcpy(p, "example", 7); p += 7;
	*p++ = 3; memcpy(p, "com", 3); p += 3;
	*p++ = 0;
	ns_put16(T_A, p); p += 2;
	ns_put16(C_IN, p); p += 2;
	if (!sp->have_tsig) {
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(60, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 1; p += 4;
		return (int)(p - m);
	}
	if (!sp->second_is_tsig) {
		/* TSIG is the only/last additional here unless arcount=2
		 * with a leading OPT, handled by the caller order below */
	}
	if (sp->arcount >= 2) {
		/* leading OPT additional, then TSIG */
		*p++ = 0;
		ns_put16(ns_t_opt, p); p += 2;
		ns_put16(1232, p); p += 2;
		ns_put32(0, p); p += 4;
		ns_put16(0, p); p += 2;
	}
	*p++ = 4; memcpy(p, "key1", 4); p += 4;
	*p++ = 3; memcpy(p, "com", 3); p += 3;
	*p++ = 0;
	ns_put16(ns_t_tsig, p); p += 2;
	ns_put16(255, p); p += 2;
	ns_put32(0, p); p += 4;
	lenp = p;
	ns_put16(0, p); p += 2;
	rdata = p;
	{
		const char *alg = sp->alg;
		size_t al = strlen(alg);
		size_t off = 0;

		while (off < al) {
			const char *dot = strchr(alg + off, '.');
			size_t ll = dot ? (size_t)(dot - (alg + off))
			    : strlen(alg + off);

			*p++ = (unsigned char)ll;
			memcpy(p, alg + off, ll);
			p += ll;
			off += ll + (dot != NULL);
		}
		*p++ = 0;
	}
	ns_put16(0, p); p += 2;
	ns_put32((uint32_t)timesigned, p); p += 4;
	ns_put16(300, p); p += 2;
	ns_put16((uint16_t)sp->siglen, p); p += 2;
	for (i = 0; i < sp->siglen; i++) *p++ = (unsigned char)i;
	ns_put16(0x1234, p); p += 2;
	ns_put16((uint16_t)sp->errfield, p); p += 2;
	ns_put16(0, p); p += 2;
	ns_put16((uint16_t)((p - rdata) + sp->rdlen_delta), lenp);
	if (sp->arcount >= 2 && sp->second_is_tsig == 0) {
		/* unreachable in current cases */
	}
	return (int)(p - m);
}

static const char *
find_desc(unsigned char *m, int len)
{
	static char b[64];
	u_char *r = ns_find_tsig(m, m + len);

	if (r == NULL) snprintf(b, sizeof(b), "null");
	else snprintf(b, sizeof(b), "off=%ld", (long)(r - m));
	return b;
}

static void
case_tsig(void)
{
	unsigned char msg[512];
	struct tsigspec sp;
	int len, ml, r, siglen;
	time_t now = time(NULL);
	time_t ts;
	u_char sigb[64];

	memset(&sp, 0, sizeof(sp));
	sp.alg = "hmac-md5.sig-alg.reg.int";
	sp.arcount = 1;
	sp.have_tsig = 1;
	switch (cur_id) {
	case 1:		/* find, siglen16 */
		sp.siglen = 16;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		printf("T01 find %s len=%d\n", find_desc(msg, len), len);
		break;
	case 2:		/* find, no tsig */
		sp.have_tsig = 0;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		printf("T02 find %s\n", find_desc(msg, len));
		break;
	case 3:		/* find, TSIG second after OPT */
		sp.siglen = 16;
		sp.arcount = 2;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		printf("T03 find %s len=%d\n", find_desc(msg, len), len);
		break;
	case 4:		/* find, eom truncated inside TSIG name */
		sp.siglen = 16;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		printf("T04 find %s\n", find_desc(msg, len - 20));
		break;
	case 5:		/* find NULL/eom edges */
		sp.siglen = 16;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		printf("T05 nulls %d %d %d\n",
		    ns_find_tsig(NULL, msg + len) == NULL,
		    ns_find_tsig(msg, NULL) == NULL,
		    ns_find_tsig(msg, msg - 1) == NULL);
		break;
	case 6:		/* verify NULL key, siglen0, nostrip0 */
		sp.siglen = 0;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = len; ts = 0; siglen = sizeof(sigb);
		memset(sigb, 0xaa, sizeof(sigb));
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, &ts, 0);
		printf("T06 r=%d ml=%d siglen=%d tsnow=%d ar=%d find=%s\n",
		    r, ml, siglen, ts == now, ntohs(((HEADER *)msg)->arcount),
		    find_desc(msg, len));
		break;
	case 7:		/* verify NULL key, siglen0, nostrip1 */
		sp.siglen = 0;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = len; ts = 0; siglen = sizeof(sigb);
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, &ts, 1);
		printf("T07 r=%d ml=%d siglen=%d ar=%d\n", r, ml, siglen,
		    ntohs(((HEADER *)msg)->arcount));
		break;
	case 8:		/* verify NULL key, siglen16 -> FORMERR */
		sp.siglen = 16;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = len; ts = 0; siglen = sizeof(sigb);
		memset(sigb, 0xaa, sizeof(sigb));
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, &ts, 0);
		printf("T08 r=%d ml=%d siglen=%d sig0=%02x ar=%d\n", r, ml,
		    siglen, sigb[0], ntohs(((HEADER *)msg)->arcount));
		break;
	case 9:		/* verify badtime (siglen0, old time) */
		sp.siglen = 0;
		len = build_tsig_msg(msg, &sp, (int32_t)(now - 100000));
		ml = len; ts = 0; siglen = sizeof(sigb);
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, &ts, 0);
		printf("T09 r=%d ml=%d ar=%d\n", r, ml,
		    ntohs(((HEADER *)msg)->arcount));
		break;
	case 10:	/* verify error field = badsig(16) */
		sp.siglen = 0;
		sp.errfield = 16;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = len; ts = 0; siglen = sizeof(sigb);
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, &ts, 0);
		printf("T10 r=%d ml=%d ar=%d\n", r, ml,
		    ntohs(((HEADER *)msg)->arcount));
		break;
	case 11:	/* verify alg hmac-sha1 -> -badkey */
		sp.siglen = 0;
		sp.alg = "hmac-sha1";
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = len; ts = 0; siglen = sizeof(sigb);
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, &ts, 0);
		printf("T11 r=%d ml=%d\n", r, ml);
		break;
	case 12:	/* verify rdlen mismatch -> FORMERR */
		sp.siglen = 0;
		sp.rdlen_delta = 1;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = len; ts = 0; siglen = sizeof(sigb);
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, &ts, 0);
		printf("T12 r=%d ml=%d\n", r, ml);
		break;
	case 13:	/* verify bad params */
		sp.siglen = 0;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = -1;
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, &ts, 0);
		printf("T13 neglen r=%d nullmsg=%d nulllen=%d\n", r,
		    ns_verify(NULL, &ml, NULL, NULL, 0, NULL, NULL, &ts, 0),
		    ns_verify(msg, NULL, NULL, NULL, 0, NULL, NULL, &ts, 0));
		break;
	case 14:	/* verify timesigned NULL crashes */
		sp.siglen = 0;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = len; siglen = sizeof(sigb);
		r = ns_verify(msg, &ml, NULL, NULL, 0, sigb, &siglen, NULL, 0);
		printf("T14 survived r=%d\n", r);
		break;
	case 15:	/* res_nsendsigned bad alg, no network */
	{
		struct __res_state st;
		ns_tsig_key key;
		unsigned char ans[512];

		memset(&st, 0, sizeof(st));
		res_ninit(&st);
		memset(&key, 0, sizeof(key));
		strcpy(key.name, "k");
		strcpy(key.alg, "hmac-sha1");
		key.data = (unsigned char *)"secretsecret";
		key.len = 12;
		sp.siglen = 16;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		errno = 0;
		r = res_nsendsigned(&st, msg, len, &key, ans, sizeof(ans));
		printf("T15 r=%d errno=%d\n", r, errno);
		break;
	}
	case 16:	/* res_sendsigned (global) bad alg */
	{
		ns_tsig_key key;
		unsigned char ans[512];

		memset(&key, 0, sizeof(key));
		strcpy(key.name, "k");
		strcpy(key.alg, "hmac-sha256");
		key.data = (unsigned char *)"secretsecret";
		key.len = 12;
		sp.siglen = 16;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		errno = 0;
		r = res_sendsigned(msg, len, &key, ans, sizeof(ans));
		printf("T16 r=%d errno=%d %s\n", r, errno, errstr(r));
		break;
	}
	case 17:	/* verify sig/siglen NULL with siglen0 wire */
		sp.siglen = 0;
		len = build_tsig_msg(msg, &sp, (int32_t)now);
		ml = len; ts = 0;
		r = ns_verify(msg, &ml, NULL, NULL, 0, NULL, NULL, &ts, 0);
		printf("T17 r=%d ml=%d\n", r, ml);
		break;
	default:
		break;
	}
}

static void
probe_tsig(void)
{
	int i;

	for (i = 1; i <= 17; i++) {
		cur_id = i;
		fork_label = "T";
		forked(case_tsig);
	}
}

/* ------------------------------------------------------------------ */
/* D: dns_util string/number + parse/print (no network).             */

static void
case_dnsutil_str(void)
{
	static const uint16_t cvals[] = { 0, 1, 2, 3, 4, 255, 254, 65280 };
	static const uint16_t tvals[] = {
		0, 1, 2, 5, 6, 12, 15, 16, 28, 33, 35, 39, 41, 42, 43, 46,
		47, 48, 50, 51, 52, 59, 99, 249, 250, 251, 252, 255, 256, 65280
	};
	static const char *cnums[] = {
		"IN", "in", "CS", "CH", "Hs", "NONE", "any", "bogus", "", "IN "
	};
	static const char *tnums[] = {
		"A", "a", "MX", "OPT", "TSIG", "ANY", "IXFR", "AXFR",
		"bogus", "", "123", "TYPE1", "*"
	};
	uint16_t n;
	int i, r;
	char acc[1024];
	size_t o;

	if (cur_id >= 1 && cur_id <= 8) {
		uint16_t c = cvals[cur_id - 1];

		printf("D%02d class_string(%u)=[%s]\n", cur_id, c,
		    dns_class_string(c));
		return;
	}
	if (cur_id >= 9 && cur_id <= 18) {
		const char *s = cnums[cur_id - 9];

		n = 777;
		r = dns_class_number(s, &n);
		printf("D%02d class_number([%s]) r=%d n=%u\n", cur_id, s, r, n);
		return;
	}
	if (cur_id == 19 || cur_id == 20) {
		o = 0;
		acc[0] = '\0';
		for (i = 0; i < (int)(sizeof(tvals) / sizeof(tvals[0])); i++) {
			if (cur_id == 19 && i >= 15) break;
			if (cur_id == 20 && i < 15) continue;
			o += (size_t)snprintf(acc + o, sizeof(acc) - o, "%u=[%s] ",
			    tvals[i], dns_type_string(tvals[i]));
		}
		printf("D%02d type_string %s\n", cur_id, acc);
		return;
	}
	/* 21..33 type_number */
	{
		const char *s = tnums[cur_id - 21];

		n = 777;
		r = dns_type_number(s, &n);
		printf("D%02d type_number([%s]) r=%d n=%u\n", cur_id, s, r, n);
	}
}

static int
build_answer_msg(unsigned char *m)
{
	/* query + A answer + NS authority + TXT additional */
	HEADER *h = (HEADER *)m;
	unsigned char *p;
	unsigned char rd[64];
	int n;

	memset(m, 0, 512);
	h->id = htons(777);
	h->qr = 1; h->aa = 1; h->rd = 1; h->ra = 1;
	h->qdcount = htons(1);
	h->ancount = htons(1);
	h->nscount = htons(1);
	h->arcount = htons(1);
	p = m + 12;
	*p++ = 3; memcpy(p, "www", 3); p += 3;
	*p++ = 7; memcpy(p, "example", 7); p += 7;
	*p++ = 3; memcpy(p, "com", 3); p += 3;
	*p++ = 0;
	ns_put16(T_A, p); p += 2;
	ns_put16(C_IN, p); p += 2;
	/* A answer, owner pointer to qname */
	*p++ = 0xc0; *p++ = 0x0c;
	ns_put16(T_A, p); p += 2;
	ns_put16(C_IN, p); p += 2;
	ns_put32(300, p); p += 4;
	ns_put16(4, p); p += 2;
	p[0] = 192; p[1] = 0; p[2] = 2; p[3] = 7; p += 4;
	/* NS authority, owner = example.com via pointer+label trick:
	 * use full wire name */
	*p++ = 7; memcpy(p, "example", 7); p += 7;
	*p++ = 3; memcpy(p, "com", 3); p += 3;
	*p++ = 0;
	ns_put16(T_NS, p); p += 2;
	ns_put16(C_IN, p); p += 2;
	ns_put32(3600, p); p += 4;
	ns_put16(16, p); p += 2;
	rd[0] = 2; memcpy(rd + 1, "ns", 2); rd[3] = 7;
	memcpy(rd + 4, "example", 7); rd[11] = 3;
	memcpy(rd + 12, "com", 3); rd[15] = 0;
	memcpy(p, rd, 16); p += 16;
	/* TXT additional */
	*p++ = 0xc0; *p++ = 0x0c;
	ns_put16(T_TXT, p); p += 2;
	ns_put16(C_IN, p); p += 2;
	ns_put32(60, p); p += 4;
	ns_put16(6, p); p += 2;
	*p++ = 5; memcpy(p, "hello", 5); p += 5;
	(void)n;
	return (int)(p - m);
}

static void
print_reply_adapter(FILE *f, void *arg)
{
	dns_reply_t *r = arg;

	dns_print_reply(r, f, DNS_PRINT_XID | DNS_PRINT_QR | DNS_PRINT_RCODE |
	    DNS_PRINT_QUESTION | DNS_PRINT_ANSWER | DNS_PRINT_AUTHORITY |
	    DNS_PRINT_ADDITIONAL);
}

static void
case_dnsutil_parse(void)
{
	unsigned char msg[512];
	int len;
	dns_reply_t *rep;
	dns_question_t *dq;
	dns_resource_record_t *rr;
	char out[2048];
	unsigned char wireq[256];
	unsigned char wirerr[256];
	int wn, rn;
	unsigned char *p;

	len = build_answer_msg(msg);
	switch (cur_id) {
	case 1:		/* parse_packet valid answer */
		rep = dns_parse_packet((const char *)msg, len);
		if (rep == NULL) {
			printf("D34 parse null\n");
			break;
		}
		printf("D34 parse status=%u xid=%u qd=%u an=%u ns=%u ar=%u "
		    "qn=[%s] qt=%u qc=%u a0n=[%s] a0t=%u a0ttl=%u "
		    "a0addr=%s n0t=%u t0t=%u\n", rep->status,
		    rep->header->xid, rep->header->qdcount,
		    rep->header->ancount, rep->header->nscount,
		    rep->header->arcount,
		    rep->question && rep->question[0] ?
			rep->question[0]->name : "-",
		    rep->question && rep->question[0] ?
			rep->question[0]->dnstype : 0,
		    rep->question && rep->question[0] ?
			rep->question[0]->dnsclass : 0,
		    rep->answer && rep->answer[0] ? rep->answer[0]->name : "-",
		    rep->answer && rep->answer[0] ? rep->answer[0]->dnstype : 0,
		    rep->answer && rep->answer[0] ? rep->answer[0]->ttl : 0,
		    rep->answer && rep->answer[0] && rep->answer[0]->data.A ?
			inet_ntoa(rep->answer[0]->data.A->addr) : "-",
		    rep->authority && rep->authority[0] ?
			rep->authority[0]->dnstype : 0,
		    rep->additional && rep->additional[0] ?
			rep->additional[0]->dnstype : 0);
		dns_free_reply(rep);
		break;
	case 2:		/* print_reply of parsed packet */
		rep = dns_parse_packet((const char *)msg, len);
		print_capture(out, sizeof(out), print_reply_adapter, rep);
		printf("D35 print [%s]\n", out);
		dns_free_reply(rep);
		break;
	case 3:		/* print_reply NULL */
		print_capture(out, sizeof(out), print_reply_adapter, NULL);
		printf("D36 printnull [%s]\n", out);
		break;
	case 4:		/* print_reply mask 0 */
		rep = dns_parse_packet((const char *)msg, len);
		{
			char *buf = NULL;
			size_t sz = 0;
			FILE *ms = open_memstream(&buf, &sz);

			if (ms != NULL) {
				dns_print_reply(rep, ms, 0);
				fclose(ms);
				sanitize(buf != NULL ? buf : (char *)"");
				printf("D37 mask0 [%s]\n", buf != NULL ? buf : "");
				free(buf);
			}
		}
		dns_free_reply(rep);
		break;
	case 5:		/* parse_packet invalid inputs */
		printf("D38 bad null=%d len5=%d len0=%d len11=%d\n",
		    dns_parse_packet(NULL, len) == NULL,
		    dns_parse_packet((const char *)msg, 5) == NULL,
		    dns_parse_packet((const char *)msg, 0) == NULL,
		    dns_parse_packet((const char *)msg, 11) == NULL);
		break;
	case 6:		/* parse_packet truncated mid-answer */
		printf("D39 trunc=%d full=%d\n",
		    dns_parse_packet((const char *)msg, len - 3) == NULL,
		    dns_parse_packet((const char *)msg, len) != NULL);
		break;
	case 7:		/* parse_question wire format */
		memset(wireq, 0, sizeof(wireq));
		p = wireq;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3;
		*p++ = 0;
		ns_put16(T_AAAA, p); p += 2;
		ns_put16(ns_c_chaos, p); p += 2;
		wn = (int)(p - wireq);
		dq = dns_parse_question((const char *)wireq, wn);
		printf("D40 wireq=%d name=[%s] type=%u class=%u\n", dq != NULL,
		    dq ? dq->name : "-", dq ? dq->dnstype : 0,
		    dq ? dq->dnsclass : 0);
		dns_free_question(dq);
		break;
	case 8:		/* parse_question text / truncated / empty */
		printf("D41 textnull=%d truncnull=%d emptynull=%d nullnull=%d\n",
		    dns_parse_question("www.example.com",
			strlen("www.example.com")) == NULL,
		    dns_parse_question((const char *)wireq, 5) == NULL,
		    dns_parse_question("", 0) == NULL,
		    dns_parse_question(NULL, 0) == NULL);
		break;
	case 9:		/* parse_question + print_question */
		memset(wireq, 0, sizeof(wireq));
		p = wireq;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3;
		*p++ = 0;
		ns_put16(T_MX, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		wn = (int)(p - wireq);
		dq = dns_parse_question((const char *)wireq, wn);
		{
			char *buf = NULL;
			size_t sz = 0;
			FILE *ms = open_memstream(&buf, &sz);

			if (ms != NULL && dq != NULL) {
				dns_print_question(dq, ms);
				fclose(ms);
				sanitize(buf != NULL ? buf : (char *)"");
				printf("D42 printq [%s]\n", buf != NULL ? buf : "");
				free(buf);
			} else {
				printf("D42 printq null\n");
			}
		}
		dns_free_question(dq);
		break;
	case 10:	/* parse_resource_record direct (full msg RR) */
		rep = dns_parse_packet((const char *)msg, len);
		if (rep != NULL && rep->answer != NULL && rep->answer[0] != NULL) {
			rr = rep->answer[0];
			{
				char *buf = NULL;
				size_t sz = 0;
				FILE *ms = open_memstream(&buf, &sz);

				if (ms != NULL) {
					dns_print_resource_record(rr, ms);
					fclose(ms);
					sanitize(buf != NULL ? buf : (char *)"");
					printf("D43 printrr [%s]\n",
					    buf != NULL ? buf : "");
					free(buf);
				}
			}
		} else {
			printf("D43 printrr null\n");
		}
		dns_free_reply(rep);
		break;
	case 11:	/* free NULLs are safe */
		dns_free_reply(NULL);
		dns_free_question(NULL);
		dns_free_resource_record(NULL);
		printf("D44 freenull ok\n");
		break;
	case 12:	/* parse_resource_record wire RR */
		memset(wirerr, 0, sizeof(wirerr));
		p = wirerr;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3;
		*p++ = 0;
		ns_put16(T_A, p); p += 2;
		ns_put16(C_IN, p); p += 2;
		ns_put32(123, p); p += 4;
		ns_put16(4, p); p += 2;
		p[0] = 203; p[1] = 0; p[2] = 113; p[3] = 4; p += 4;
		rn = (int)(p - wirerr);
		rr = dns_parse_resource_record((const char *)wirerr, rn);
		printf("D45 wirerr=%d name=[%s] t=%u c=%u ttl=%u addr=%s\n",
		    rr != NULL, rr ? rr->name : "-", rr ? rr->dnstype : 0,
		    rr ? rr->dnsclass : 0, rr ? rr->ttl : 0,
		    rr && rr->data.A ? inet_ntoa(rr->data.A->addr) : "-");
		dns_free_resource_record(rr);
		/* truncated variant */
		rr = dns_parse_resource_record((const char *)wirerr, rn - 2);
		printf("D46 wirerrtrunc null=%d\n", rr == NULL);
		dns_free_resource_record(rr);
		break;
	case 13:	/* dns_open nonexistent path + NULL handle queries */
		{
			dns_handle_t hnd;

			hnd = dns_open("/nonexistent-c224-dir/resolv.conf");
			printf("D47 openbad null=%d count=%u buf=%u domnull=%d\n",
			    hnd == NULL, dns_search_list_count(NULL),
			    dns_get_buffer_size(NULL),
			    dns_search_list_domain(NULL, 0) == NULL);
			dns_free(hnd);
		}
		break;
	case 14:	/* dns_open(NULL) buffer size set/get (super client) */
		{
			dns_handle_t hnd = dns_open(NULL);
			uint32_t before, after0, after2048;

			before = dns_get_buffer_size(hnd);
			dns_set_buffer_size(hnd, 2048);
			after2048 = dns_get_buffer_size(hnd);
			dns_set_buffer_size(hnd, 0);
			after0 = dns_get_buffer_size(hnd);
			printf("D48 super null=%d before=%u set2048=%u set0=%u\n",
			    hnd == NULL, before, after2048, after0);
			dns_set_debug(hnd, 0);
			dns_free(hnd);
		}
		break;
	case 15:	/* dns_set_debug/size on NULL handle */
		dns_set_debug(NULL, 1);
		dns_set_buffer_size(NULL, 4096);
		printf("D49 nullhandle ok buf=%u\n", dns_get_buffer_size(NULL));
		break;
	case 16:	/* print_handle NULL to memstream */
		{
			char *buf = NULL;
			size_t sz = 0;
			FILE *ms = open_memstream(&buf, &sz);
			int nullok = 0;

			if (ms != NULL) {
				dns_print_handle(NULL, ms);
				nullok = fclose(ms) == 0;
				sanitize(buf != NULL ? buf : (char *)"");
				printf("D50 printhandle nullok=%d [%s]\n",
				    nullok, buf != NULL ? buf : "");
				free(buf);
				break;
			}
			printf("D50 printhandle memfail\n");
		}
		break;
	default:
		break;
	}
}

static void
probe_dnsutil(void)
{
	int i;

	for (i = 1; i <= 33; i++) {
		cur_id = i;
		fork_label = "D";
		forked(case_dnsutil_str);
	}
	for (i = 1; i <= 16; i++) {
		cur_id = i;
		fork_label = "D";
		forked(case_dnsutil_parse);
	}
}

/* ------------------------------------------------------------------ */
/* P: protocol/service names.                                        */

static void
case_protosvc(void)
{
	const char *a, *b;

	switch (cur_id) {
	case 1:
		printf("P01 proto1=[%s] proto6=[%s] proto17=[%s] proto0=[%s]\n",
		    res_protocolname(1), res_protocolname(6),
		    res_protocolname(17), res_protocolname(0));
		break;
	case 2:
		printf("P02 proto41=[%s] proto255=[%s] proto999=[%s] "
		    "proto-1=[%s]\n", res_protocolname(41),
		    res_protocolname(255), res_protocolname(999),
		    res_protocolname(-1));
		break;
	case 3:		/* static buffer aliasing: first ptr sees second value */
		a = res_protocolname(999);
		b = res_protocolname(998);
		printf("P03 alias a=[%s] b=[%s] sameptr=%d\n", a, b, a == b);
		break;
	case 4:
		printf("P04 svc53tcp=[%s] svc53udp=[%s] svc80tcp=[%s] "
		    "svc9999tcp=[%s]\n", res_servicename(53, "tcp"),
		    res_servicename(53, "udp"), res_servicename(80, "tcp"),
		    res_servicename(9999, "tcp"));
		break;
	case 5:
		printf("P05 svc0tcp=[%s] svc53UDP=[%s] svc9998tcp=[%s] "
		    "svc53bogus=[%s]\n", res_servicename(0, "tcp"),
		    res_servicename(53, "UDP"), res_servicename(9998, "tcp"),
		    res_servicename(53, "bogusproto"));
		break;
	case 6:		/* svc static buffer aliasing */
		a = res_servicename(9998, "tcp");
		b = res_servicename(9997, "tcp");
		printf("P06 alias a=[%s] b=[%s] sameptr=%d\n", a, b, a == b);
		break;
	case 7:		/* build twice then destroy twice, name rebuilds */
	{
		char abuf[64];

		res_buildprotolist();
		res_buildprotolist();
		a = res_protocolname(6);
		snprintf(abuf, sizeof(abuf), "%s", a ? a : "(null)");
		res_destroyprotolist();
		res_destroyprotolist();
		b = res_protocolname(6);
		printf("P07 built=[%s] rebuilt=[%s]\n", abuf, b);
	}
		break;
	case 8:		/* destroy service list, next lookup rebuilds */
	{
		char abuf[64];

		a = res_servicename(53, "tcp");
		snprintf(abuf, sizeof(abuf), "%s", a ? a : "(null)");
		res_destroyservicelist();
		res_destroyservicelist();
		b = res_servicename(53, "tcp");
		printf("P08 svc=[%s] rebuilt=[%s]\n", abuf, b);
	}
		break;
	case 9:
		printf("P09 proto2=[%s] proto3=[%s] svc22tcp=[%s] "
		    "svc25tcp=[%s]\n", res_protocolname(2),
		    res_protocolname(3), res_servicename(22, "tcp"),
		    res_servicename(25, "tcp"));
		break;
	default:
		break;
	}
}

static void
probe_protosvc(void)
{
	int i;

	for (i = 1; i <= 9; i++) {
		cur_id = i;
		fork_label = "P";
		forked(case_protosvc);
	}
}

/* ------------------------------------------------------------------ */
/* N: ns_get/put wire bytes and dn leftover boundaries.              */

static void
case_netint(void)
{
	unsigned char b[8];
	static const uint16_t v16[] = { 0, 1, 0x8000, 0xffff, 0x1234 };
	static const uint32_t v32[] = {
		0, 1, 0x80000000U, 0xffffffffU, 0xdeadbeefU, 0x01020304U
	};
	int i;
	unsigned char msg[256];
	unsigned char exp[256];
	char name[256];
	int r, wl;
	unsigned char *p;

	switch (cur_id) {
	case 1:
		for (i = 0; i < 5; i++) {
			memset(b, 0xaa, sizeof(b));
			ns_put16(v16[i], b);
			printf("N01 put16 %u=[%s] get=%u\n", v16[i],
			    hexstr(b, 2), ns_get16(b));
		}
		break;
	case 2:
		for (i = 0; i < 6; i++) {
			memset(b, 0xaa, sizeof(b));
			ns_put32(v32[i], b);
			printf("N02 put32 %08x=[%s] get=%08x\n", v32[i],
			    hexstr(b, 4), (unsigned)ns_get32(b));
		}
		break;
	case 3:
		/* put32 truncates a >32-bit u_long on this ABI */
		memset(b, 0xaa, sizeof(b));
		ns_put32(0x100000001UL, b);
		printf("N03 put32big=[%s] get=%08x\n", hexstr(b, 4),
		    (unsigned)ns_get32(b));
		break;
	case 4:		/* get16/get32 on all-ones and zero bytes */
		memset(b, 0xff, sizeof(b));
		printf("N04 ff get16=%u get32=%08x\n", ns_get16(b),
		    (unsigned)ns_get32(b));
		memset(b, 0x00, sizeof(b));
		printf("N05 zero get16=%u get32=%08x\n", ns_get16(b),
		    (unsigned)ns_get32(b));
		break;
	case 5:		/* dn_expand pointer into header bytes (offset 4) */
		memset(msg, 0, sizeof(msg));
		msg[0] = 0x12; msg[1] = 0x34;
		msg[4] = 3; memcpy(msg + 5, "abc", 3); msg[8] = 0;
		msg[12] = 0xc0; msg[13] = 0x04;
		r = dn_expand(msg, msg + 14, msg + 12, name, sizeof(name));
		printf("N06 hdrptr r=%d name=[%s]\n", r, r >= 0 ? name : "-");
		break;
	case 6:		/* dn_expand 3-deep pointer chain */
		memset(msg, 0, sizeof(msg));
		p = msg + 12;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 7; memcpy(p, "example", 7); p += 7;
		*p++ = 3; memcpy(p, "com", 3); p += 3; *p++ = 0;
		/* at 29: ptr->12 ; at 31: ptr->29 ; at 33: ptr->31 */
		{
			int o1 = (int)(p - msg);

			*p++ = 0xc0; *p++ = 12;
			*p++ = 0xc0; *p++ = (unsigned char)o1;
			*p++ = 0xc0; *p++ = (unsigned char)(o1 + 2);
			r = dn_expand(msg, p, p - 2, name, sizeof(name));
			printf("N07 chain3 r=%d name=[%s]\n", r,
			    r >= 0 ? name : "-");
		}
		break;
	case 7:		/* dn_expand dstsz = exact text len (no NUL room) */
		memset(msg, 0, sizeof(msg));
		p = msg + 12;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 3; memcpy(p, "com", 3); p += 3; *p++ = 0;
		r = dn_expand(msg, p, msg + 12, name, 7); /* "www.com"=7 */
		printf("N08 dst7 r=%d %s name=[%s]\n", r, errstr(r),
		    r >= 0 ? name : "-");
		r = dn_expand(msg, p, msg + 12, name, 8);
		printf("N09 dst8 r=%d name=[%s]\n", r, r >= 0 ? name : "-");
		r = dn_expand(msg, p, msg + 12, name, 1);
		printf("N10 dst1 r=%d %s\n", r, errstr(r));
		r = dn_expand(msg, p, msg + 12, name, 0);
		printf("N11 dst0 r=%d %s\n", r, errstr(r));
		break;
	case 8:		/* dn_skipname pointer-only name ending exactly at eom */
		memset(msg, 0, sizeof(msg));
		msg[12] = 0xc0; msg[13] = 0x0c;
		r = dn_skipname(msg + 12, msg + 14);
		printf("N12 skipptr-eom r=%d %s\n", r, errstr(r));
		break;
	case 9:		/* dn_skipname label ending at eom without root */
		memset(msg, 0, sizeof(msg));
		msg[12] = 3; memcpy(msg + 13, "www", 3);
		r = dn_skipname(msg + 12, msg + 16);
		printf("N13 skipdangling r=%d %s\n", r, errstr(r));
		break;
	case 10:	/* ns_name_unpack dstsz boundaries (wire 9 bytes) */
		memset(msg, 0, sizeof(msg));
		p = msg;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 3; memcpy(p, "com", 3); p += 3; *p++ = 0;
		wl = (int)(p - msg);	/* 9 */
		r = ns_name_unpack(msg, msg + wl, msg, exp, wl);
		printf("N14 unpack full=%d hex=%s\n", r, hexstr(exp, wl));
		r = ns_name_unpack(msg, msg + wl, msg, exp, wl - 1);
		printf("N15 unpack-1 r=%d %s\n", r, errstr(r));
		r = ns_name_unpack(msg, msg + wl, msg, exp, 1);
		printf("N16 unpack1 r=%d %s\n", r, errstr(r));
		r = ns_name_unpack(msg, msg + wl, msg, exp, 0);
		printf("N17 unpack0 r=%d %s\n", r, errstr(r));
		break;
	case 11:	/* ns_name_uncompress dstsz off-by-ones */
		memset(msg, 0, sizeof(msg));
		p = msg;
		*p++ = 3; memcpy(p, "www", 3); p += 3;
		*p++ = 3; memcpy(p, "com", 3); p += 3; *p++ = 0;
		wl = (int)(p - msg);
		r = ns_name_uncompress(msg, msg + wl, msg, name, 8);
		printf("N18 uncomp8 r=%d %s\n", r, errstr(r));
		r = ns_name_uncompress(msg, msg + wl, msg, name, 7);
		printf("N19 uncomp7 r=%d %s\n", r, errstr(r));
		break;
	default:
		break;
	}
}

static void
probe_netint(void)
{
	int i;

	for (i = 1; i <= 11; i++) {
		cur_id = i;
		fork_label = "N";
		forked(case_netint);
	}
}

/* ------------------------------------------------------------------ */
/* R: dretrans re-probe (C220 I18). Formula in the host dnsinfo path: */
/* retrans total = send_timeout*retry*nscount.                        */

static void
case_dretrans(void)
{
	struct __res_state st;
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
	printf("R01 r=%d dretry=%+d dretrans=%+d bnsc=%d nsc=%d\n", r,
	    st.retry - bretry, st.retrans - btrans, bnsc, st.nscount);
	res_ndestroy(&st);
}

static void
probe_dretrans(void)
{
	cur_id = 1;
	fork_label = "R";
	forked(case_dretrans);
}

/* ------------------------------------------------------------------ */
/* Z: res_findzonecut(2) against a scripted UDP server.              */

static int zputname(unsigned char *p, const char *s)
{
	int n = 0;

	if (s == NULL || *s == '\0') {
		*p++ = 0;
		return 1;
	}
	while (1) {
		const char *dot = strchr(s, '.');
		int l = dot ? (int)(dot - s) : (int)strlen(s);

		*p++ = (unsigned char)l;
		memcpy(p, s, l);
		p += l;
		n += 1 + l;
		if (dot == NULL) break;
		s = dot + 1;
		if (*s == '\0') break;
	}
	*p++ = 0;
	return n + 1;
}

static int zputrr(unsigned char *p, const char *owner, int type, int cls,
    unsigned ttl, const unsigned char *rdata, int rdlen)
{
	int n = 0;

	if (owner != NULL && strcmp(owner, "@") == 0) {
		*p++ = 0xc0; *p++ = 0x0c;
		n += 2;
	} else {
		n += zputname(p, owner);
		p += n;
	}
	ns_put16(type, p); p += 2;
	ns_put16(cls, p); p += 2;
	ns_put32(ttl, p); p += 4;
	ns_put16((uint16_t)rdlen, p); p += 2;
	memcpy(p, rdata, rdlen);
	return n + 10 + rdlen;
}

static int
suffix_of(const char *name, const char *suffix)
{
	size_t nl = strlen(name), sl = strlen(suffix);

	if (nl < sl) return 0;
	if (nl > sl && name[nl - sl - 1] != '.') return 0;
	return strcmp(name + nl - sl, suffix) == 0;
}

static void
zserve(int fd, int tracefd)
{
	unsigned char q[2048], r[2048];
	unsigned char soard[512], nsrd[256], ard[4];
	char qn[256];
	struct sockaddr_in from;
	socklen_t fl;
	int n, ql, qt, qc, qend;
	unsigned char *p;
	HEADER *rh;
	int sn, nsn;
	uint32_t a = htonl(0xc0000235);
	char tline[320];
	int tl;

	memset(soard, 0, sizeof(soard));
	sn = zputname(soard, "ns1.example.test");
	sn += zputname(soard + sn, "hostmaster.example.test");
	ns_put32(20260101, soard + sn); sn += 4;
	ns_put32(7200, soard + sn); sn += 4;
	ns_put32(3600, soard + sn); sn += 4;
	ns_put32(1209600, soard + sn); sn += 4;
	ns_put32(300, soard + sn); sn += 4;
	nsn = zputname(nsrd, "ns1.example.test");
	memcpy(ard, &a, 4);
	for (;;) {
		fl = sizeof(from);
		n = recvfrom(fd, q, sizeof(q), 0, (struct sockaddr *)&from, &fl);
		if (n < 12) continue;
		ql = dn_expand(q, q + n, q + 12, qn, sizeof(qn));
		if (ql < 0) continue;
		qt = ns_get16(q + 12 + ql);
		qc = ns_get16(q + 12 + ql + 2);
		qend = 12 + ql + 4;
		tl = snprintf(tline, sizeof(tline), "%s/%d/%d\n",
		    qn[0] ? qn : ".", qt, qc);
		if (tracefd >= 0)
			(void)!write(tracefd, tline, (size_t)tl);
		memcpy(r, q, (size_t)qend);
		rh = (HEADER *)r;
		rh->qr = 1; rh->aa = 1; rh->ra = 1; rh->tc = 0;
		rh->rcode = 0;
		rh->ancount = 0; rh->nscount = 0; rh->arcount = 0;
		p = r + qend;
		if (qt == T_SOA && strcmp(qn, "example.test") == 0) {
			rh->ancount = htons(1);
			p += zputrr(p, "@", T_SOA, qc, 300, soard, sn);
			rh->nscount = htons(1);
			p += zputrr(p, "example.test", T_NS, qc, 300, nsrd, nsn);
			rh->arcount = htons(1);
			p += zputrr(p, "ns1.example.test", T_A, qc, 300, ard, 4);
		} else if (qt == T_SOA && suffix_of(qn, "example.test")) {
			rh->nscount = htons(1);
			p += zputrr(p, "example.test", T_SOA, qc, 300, soard, sn);
		} else if (qt == T_NS && strcmp(qn, "example.test") == 0) {
			rh->ancount = htons(1);
			p += zputrr(p, "@", T_NS, qc, 300, nsrd, nsn);
			rh->arcount = htons(1);
			p += zputrr(p, "ns1.example.test", T_A, qc, 300, ard, 4);
		} else if (qt == T_A && strcmp(qn, "ns1.example.test") == 0) {
			rh->ancount = htons(1);
			p += zputrr(p, "@", T_A, qc, 300, ard, 4);
		} else {
			rh->rcode = ns_r_nxdomain;
			rh->nscount = htons(1);
			p += zputrr(p, qn, T_SOA, qc, 300, soard, sn);
		}
		(void)!sendto(fd, r, (size_t)(p - r), 0,
		    (struct sockaddr *)&from, fl);
	}
}

static void
case_zcut(void)
{
	int fd, tp[2];
	pid_t srv;
	struct sockaddr_in a;
	socklen_t al;
	struct __res_state st;
	union res_sockaddr_union u;
	union res_sockaddr_union addrs[4];
	struct in_addr addrs4[4];
	char zname[256];
	char trace[1024];
	int r, e, savedout, selferr, devnull;
	const char *dname = "www.example.test";
	int opts = 0, naddrs = 4;
	size_t zsize = sizeof(zname);
	int use_v1 = 0;
	int ti;
	ssize_t tr;

	switch (cur_id) {
	case 1: dname = "www.example.test"; break;
	case 2: dname = "example.test"; break;
	case 3: dname = "deep.sub.example.test"; break;
	case 4: dname = "other.test"; break;
	case 5: dname = "www.example.test"; naddrs = 0; break;
	case 6: dname = "www.example.test"; naddrs = 1; break;
	case 7: dname = "www.example.test"; opts = RES_EXHAUSTIVE; break;
	case 8: dname = "www.example.test"; zsize = 5; break;
	case 9: dname = "."; break;
	case 10: dname = "www.example.test"; use_v1 = 1; naddrs = 2; break;
	case 11: dname = "www.example.test";
		/* CH class handled by passing class below */
		break;
	default: break;
	}
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (fd < 0 || pipe(tp) != 0) {
		printf("Z%02d setup-fail\n", cur_id);
		return;
	}
	memset(&a, 0, sizeof(a));
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(0x7f000001);
	if (bind(fd, (struct sockaddr *)&a, sizeof(a)) != 0) {
		printf("Z%02d bind-fail\n", cur_id);
		return;
	}
	al = sizeof(a);
	getsockname(fd, (struct sockaddr *)&a, &al);
	srv = fork();
	if (srv == 0) {
		close(tp[0]);
		zserve(fd, tp[1]);
		_exit(0);
	}
	close(tp[1]);
	close(fd);
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	memset(&u, 0, sizeof(u));
	u.sin.sin_family = AF_INET;
	u.sin.sin_addr.s_addr = htonl(0x7f000001);
	u.sin.sin_port = a.sin_port;
	res_setservers(&st, &u, 1);
	st.retry = 1;
	st.retrans = 1;
	st.options &= ~(unsigned long)RES_DEBUG;
	st.pfcode = 0x1234;
	memset(zname, 'X', sizeof(zname));
	memset(addrs, 0, sizeof(addrs));
	memset(addrs4, 0, sizeof(addrs4));
	/* findzonecut forces pfcode print bits; silence stdout/stderr */
	savedout = dup(STDOUT_FILENO);
	selferr = dup(STDERR_FILENO);
	devnull = open("/dev/null", O_WRONLY);
	if (devnull >= 0) {
		dup2(devnull, STDOUT_FILENO);
		dup2(devnull, STDERR_FILENO);
	}
	errno = 0;
	if (use_v1) {
		r = res_findzonecut(&st, dname,
		    cur_id == 11 ? ns_c_chaos : ns_c_in, 0, zname, zsize,
		    addrs4, naddrs);
	} else {
		r = res_findzonecut2(&st, dname,
		    cur_id == 11 ? ns_c_chaos : ns_c_in, opts, zname, zsize,
		    addrs, naddrs);
	}
	e = errno;
	fflush(stdout);
	fflush(stderr);
	if (devnull >= 0) {
		dup2(savedout, STDOUT_FILENO);
		dup2(selferr, STDERR_FILENO);
		close(devnull);
	}
	close(savedout);
	close(selferr);
	kill(srv, SIGKILL);
	waitpid(srv, NULL, 0);
	ti = 0;
	trace[0] = '\0';
	while ((tr = read(tp[0], trace + ti, sizeof(trace) - 1 - (size_t)ti)) > 0) {
		ti += (int)tr;
		trace[ti] = '\0';
	}
	close(tp[0]);
	sanitize(trace);
	if (zsize < sizeof(zname)) zname[zsize] = '\0';
	if (use_v1) {
		printf("Z%02d v1 r=%d errno=%d z=[%s] pf=%lx a0=%s trace=[%s]\n",
		    cur_id, r, e, zname, (unsigned long)st.pfcode,
		    r > 0 ? inet_ntoa(addrs4[0]) : "-", trace);
	} else {
		printf("Z%02d r=%d errno=%d z=[%s] pf=%lx fam=%d a0=%s:%u "
		    "trace=[%s]\n", cur_id, r, e, zname,
		    (unsigned long)st.pfcode, addrs[0].sin.sin_family,
		    r > 0 ? inet_ntoa(addrs[0].sin.sin_addr) : "-",
		    r > 0 ? ntohs(addrs[0].sin.sin_port) : 0, trace);
	}
	res_ndestroy(&st);
}

static void
probe_zcut(void)
{
	int i;

	for (i = 1; i <= 11; i++) {
		cur_id = i;
		fork_label = "Z";
		forked(case_zcut);
	}
}

/* ------------------------------------------------------------------ */

/* Documented xl patterns: see Docs/compat/C224.md. */
static int
xl_line(const char *golden, const char *guest)
{
	int id = 0;

	if (sscanf(golden, "R%d", &id) == 1 && id == 1) {
		/* dretrans depends on image nscount (C220 I18 note). */
		if (strstr(guest, "dretrans=-") != NULL)
			return 1;
	}
	if (sscanf(golden, "O%d", &id) == 1 && id == 11) {
		/* nscount depends on image resolv.conf (see R01). */
		if (strstr(golden, "nsc=2") != NULL &&
		    strstr(guest, "nsc=1") != NULL)
			return 1;
	}
	if (sscanf(golden, "O%d", &id) == 1 && id == 2) {
		/* bsuffix default differs dnsinfo vs resolv.conf path. */
		if (strstr(golden, "bit=[]") != NULL &&
		    strstr(guest, "bit=[ip6.arpa]") != NULL)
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
	if (getenv("OBJC_DISABLE_INITIALIZE_FORK_SAFETY") == NULL) {
		setenv("OBJC_DISABLE_INITIALIZE_FORK_SAFETY", "YES", 1);
		execvp(argv[0], argv);
	}
	env_clear();

	probe_fpq();
	probe_o();
	probe_tsig();
	probe_dnsutil();
	probe_protosvc();
	probe_netint();
	probe_dretrans();
	probe_zcut();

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
			fprintf(stderr, "C224: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C224-CHECK NOTE line %zu documented diff\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C224-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C224-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C224-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
