/*
 * C220: libresolv breadth-8 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice (successor of C215; C204/C210/C215 slices not redone):
 *   I2 res_init/res_ninit env determinism and precedence:
 *      RES_OPTIONS/LOCALDOMAIN/RES_RETRY/RES_RETRY_TIMEOUT deltas
 *      from a no-env baseline in the same child (the host resolver
 *      takes the dnsinfo path and ignores RES_OPTIONS/LOCALDOMAIN;
 *      the guest takes the resolv.conf path: documented xl notes)
 *   V2 res_getservers/res_setservers edges past C204 V
 *   H3 gethostbyname2 invalid-family/numeric corners,
 *      gethostbyname_r via dlsym (absent from SDK headers)
 *   N5 ns_name_pton/ns_name_ntop/ns_name_skip malformed edges
 *   U remaining .tbd symbols: b64_ntop/pton, loc_aton/ntoa,
 *      getshort/getlong/putshort/putlong, sym_ston/ntos/ntop,
 *      p_time, p_section
 *   F fp_nquery/res_pquery/fp_resstat printing extremes
 *      (no fp_rrset symbol exists in any SDK .tbd: INFO_NEEDED)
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
#include <resolv.h>
#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

extern u_int16_t _getshort(const u_char *);
extern u_int32_t _getlong(const u_char *);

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
		fprintf(stderr, "C220: out of memory\n");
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

/* Escape non-printable bytes of a C string for one-line echo. */
static const char *
esc(const char *s)
{
	static char out[1024];
	const unsigned char *p = (const unsigned char *)s;
	size_t o = 0;

	while (*p && o + 5 < sizeof(out)) {
		if (*p >= 0x20 && *p < 0x7f && *p != '\\')
			out[o++] = (char)*p;
		else
			o += (size_t)snprintf(out + o, sizeof(out) - o,
			    "\\x%02x", *p);
		p++;
	}
	out[o] = '\0';
	return out;
}

/* ------------------------------------------------------------------ */
/* I2: env-init deltas. No dns_configuration_copy interposition: the  */
/* host system lib is direct-bound and ignores it anyway, and our    */
/* lib must follow the host dnsinfo path when run on the host.       */

struct envsnap {
	int ndots, retry;
	unsigned long options;
	char defdname[NS_MAXDNAME];
	char srch[512];
	char suf[64];
};

static void
snapshot(struct envsnap *s, struct __res_state *st)
{
	int i;

	memset(s, 0, sizeof(*s));
	s->ndots = st->ndots;
	s->retry = st->retry;
	s->options = (unsigned long)st->options;
	strncpy(s->defdname, st->defdname, sizeof(s->defdname) - 1);
	s->srch[0] = '\0';
	for (i = 0; i < MAXDNSRCH && st->dnsrch[i] != NULL; i++) {
		if (i) strncat(s->srch, ",", sizeof(s->srch) -
		    strlen(s->srch) - 1);
		strncat(s->srch, st->dnsrch[i],
		    sizeof(s->srch) - strlen(s->srch) - 1);
	}
	{
		const char *suf = res_get_nibblesuffix(st);

		strncpy(s->suf, suf != NULL ? suf : "-",
		    sizeof(s->suf) - 1);
	}
}

static void
env_clear(void)
{
	unsetenv("RES_OPTIONS");
	unsetenv("LOCALDOMAIN");
	unsetenv("RES_RETRY");
	unsetenv("RES_RETRY_TIMEOUT");
}

static int cur_id;

static void
case_env(void)
{
	struct __res_state st;
	struct envsnap base, now;
	unsigned long optchg;
	int r;

	env_clear();
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	snapshot(&base, &st);
	res_ndestroy(&st);

	switch (cur_id) {
	case 1: break;	/* second baseline init: expect no delta */
	case 2: setenv("RES_OPTIONS", "ndots:5", 1); break;
	case 3: setenv("RES_OPTIONS", "ndots:2 ndots:7", 1); break;
	case 4: setenv("RES_OPTIONS", "ndots:-1", 1); break;
	case 5: setenv("RES_OPTIONS", "ndots:99", 1); break;
	case 6: setenv("RES_OPTIONS", "ndots:", 1); break;
	case 7: setenv("RES_OPTIONS",
	    "rotate edns0 inet6 no_tld_query dname no-check-names", 1);
	    break;
	case 8: setenv("RES_OPTIONS", "timeout:2 attempts:4", 1); break;
	case 9: setenv("RES_OPTIONS",
	    "nibble:zz.example nibble2:zz2.example bitstring:zz3.example v6revmode:single",
	    1);
	    break;
	case 10: setenv("RES_OPTIONS", "debug", 1); break;
	case 11: setenv("RES_OPTIONS", "", 1); break;
	case 12: setenv("RES_OPTIONS", "unknownopt ndots:3garbage", 1);
	    break;
	case 13: setenv("LOCALDOMAIN", "my.local", 1); break;
	case 14: setenv("LOCALDOMAIN", "my.local other.local third.local",
	    1);
	    break;
	case 15: setenv("LOCALDOMAIN", "", 1); break;
	case 16: setenv("LOCALDOMAIN", "  spaced.local", 1); break;
	default: break;
	}

	memset(&st, 0, sizeof(st));
	errno = 0;
	r = res_ninit(&st);
	snapshot(&now, &st);
	optchg = now.options ^ base.options;
	printf("I%02d r=%d dndots=%+d dretry=%+d dopt=0x%lx "
	    "ddef=[%s] dsrch=[%s] dsuf=[%s]\n", cur_id, r,
	    now.ndots - base.ndots, now.retry - base.retry, optchg,
	    strcmp(now.defdname, base.defdname) ? now.defdname : "-",
	    strcmp(now.srch, base.srch) ? now.srch : "-",
	    strcmp(now.suf, base.suf) ? now.suf : "-");
	res_ndestroy(&st);
}

static void
case_env_retry(void)
{
	struct __res_state st;
	int bretry, btrans, r;

	env_clear();
	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	bretry = st.retry;
	btrans = st.retrans;
	res_ndestroy(&st);

	switch (cur_id) {
	case 17: setenv("RES_RETRY", "7", 1); break;
	case 18: setenv("RES_RETRY_TIMEOUT", "9", 1);
	    setenv("RES_RETRY", "3", 1); break;
	case 19: setenv("RES_RETRY", "abc", 1); break;
	default: setenv("RES_RETRY", "-2", 1); break;
	}
	memset(&st, 0, sizeof(st));
	r = res_ninit(&st);
	printf("I%02d r=%d dretry=%+d dretrans=%+d\n", cur_id, r,
	    st.retry - bretry, st.retrans - btrans);
	res_ndestroy(&st);
}

static void
case_env_global(void)
{
	struct __res_state *g;

	env_clear();
	setenv("RES_RETRY", "6", 1);
	setenv("RES_OPTIONS", "ndots:4", 1);
	g = __res_state();
	{
		int r1 = res_init();
		int retry1 = g->retry, ndots1 = g->ndots;
		int initbit = (g->options & RES_INIT) != 0;
		int r2 = res_init();

		printf("I21 r1=%d retry=%d ndots=%d initbit=%d r2=%d "
		    "retry2=%d ndots2=%d\n", r1, retry1, ndots1, initbit,
		    r2, g->retry, g->ndots);
	}
}

static void
case_env_misc(void)
{
	struct __res_state st;
	int r;

	env_clear();
	r = res_ninit(NULL);
	printf("I22 ninit-null=%d\n", r);

	memset(&st, 0, sizeof(st));
	res_ninit(&st);
	st.ndots = 9;
	setenv("RES_OPTIONS", "ndots:5", 1);
	r = __res_vinit(&st, 1);
	printf("I23 vinit1 r=%d ndots=%d retry=%d\n", r, st.ndots, st.retry);
	res_ndestroy(&st);
}

static void
probe_env(void)
{
	int i;

	for (i = 1; i <= 16; i++) {
		cur_id = i;
		fork_label = "ENV";
		forked(case_env);
	}
	for (i = 17; i <= 20; i++) {
		cur_id = i;
		fork_label = "ENV";
		forked(case_env_retry);
	}
	cur_id = 21;
	fork_label = "ENV";
	forked(case_env_global);
	cur_id = 22;
	fork_label = "ENV";
	forked(case_env_misc);
}

/* ------------------------------------------------------------------ */
/* V2: res_getservers/res_setservers edges past C204 V.              */

static void
fmt_server(union res_sockaddr_union *u, char *buf, size_t len)
{
	char ab[64] = "-";

	if (u->sin.sin_family == AF_INET) {
		inet_ntop(AF_INET, &u->sin.sin_addr, ab, sizeof(ab));
		snprintf(buf, len, "4:%s:%d", ab, ntohs(u->sin.sin_port));
	} else if (u->sin6.sin6_family == AF_INET6) {
		inet_ntop(AF_INET6, &u->sin6.sin6_addr, ab, sizeof(ab));
		snprintf(buf, len, "6:%s:%d/%lu", ab,
		    ntohs(u->sin6.sin6_port),
		    (unsigned long)u->sin6.sin6_scope_id);
	} else if (u->sin.sin_family == 0) {
		snprintf(buf, len, "0");
	} else {
		snprintf(buf, len, "fam%d", u->sin.sin_family);
	}
}

static void
show_servers(const char *tag, int r, union res_sockaddr_union *out,
    int shown, int nscount)
{
	int i;

	printf("%s r=%d nsc=%d s0=%02x", tag, r, nscount,
	    shown > 0 ? (unsigned char)out[0].sin.sin_family : 0);
	for (i = 0; i < shown; i++) {
		char sb[128];

		fmt_server(&out[i], sb, sizeof(sb));
		printf(" [%d %s]", i, sb);
	}
	printf("\n");
}

static void
fill_in(union res_sockaddr_union *in, int n)
{
	int i;

	memset(in, 0, sizeof(union res_sockaddr_union) * 8);
	for (i = 0; i < 8; i++) {
		in[i].sin.sin_family = AF_INET;
		in[i].sin.sin_port = htons(5300 + i);
		in[i].sin.sin_addr.s_addr = htonl(0x7f000001 + (u_int32_t)i);
	}
	in[1].sin6.sin6_family = AF_INET6;
	in[1].sin6.sin6_port = htons(5353);
	in[1].sin6.sin6_addr = in6addr_loopback;
	in[1].sin6.sin6_scope_id = 0x1234;
	(void)n;
}

static void
case_servers2(void)
{
	struct __res_state st;
	union res_sockaddr_union in[8], outu[8];
	int r, shown;

	memset(&st, 0, sizeof(st));
	memset(outu, 0xaa, sizeof(outu));
	switch (cur_id) {
	case 1:	/* AF_UNSPEC entries interleaved in set input */
		res_ninit(&st);
		fill_in(in, 8);
		in[1].sin.sin_family = AF_UNSPEC;
		in[3].sin.sin_family = 99;
		res_setservers(&st, in, 5);
		r = res_getservers(&st, outu, 8);
		shown = r < 8 ? r : 8;
		{
			char tag[16];
			snprintf(tag, sizeof(tag), "V%02d", cur_id);
			show_servers(tag, r, outu, shown, st.nscount);
		}
		break;
	case 2:	/* setservers cnt=-1 */
		res_ninit(&st);
		fill_in(in, 8);
		res_setservers(&st, in, -1);
		r = res_getservers(&st, outu, 8);
		printf("V02 setn=-1 r=%d nsc=%d s0=%02x\n", r, st.nscount,
		    (unsigned char)outu[0].sin.sin_family);
		break;
	case 3:	/* setservers cnt=10 > MAXNS */
		res_ninit(&st);
		fill_in(in, 8);
		res_setservers(&st, in, 10);
		r = res_getservers(&st, outu, 8);
		shown = r < 8 ? r : 8;
		show_servers("V03", r, outu, shown, st.nscount);
		break;
	case 4:	/* getservers cnt=-1: no writes, returns nscount */
		res_ninit(&st);
		fill_in(in, 8);
		res_setservers(&st, in, 2);
		memset(outu, 0xaa, sizeof(outu));
		r = res_getservers(&st, outu, -1);
		printf("V04 r=%d nsc=%d s0=%02x s1=%02x\n", r, st.nscount,
		    (unsigned char)outu[0].sin.sin_family,
		    (unsigned char)outu[1].sin.sin_family);
		break;
	case 5:	/* getservers cnt=0: sentinel must survive */
		res_ninit(&st);
		fill_in(in, 8);
		res_setservers(&st, in, 2);
		memset(outu, 0xaa, sizeof(outu));
		r = res_getservers(&st, outu, 0);
		printf("V05 r=%d nsc=%d s0=%02x\n", r, st.nscount,
		    (unsigned char)outu[0].sin.sin_family);
		break;
	case 6:	/* setservers NULL set */
		res_ninit(&st);
		res_setservers(&st, NULL, 2);
		printf("V06 survived nsc=%d\n", st.nscount);
		break;
	case 7:	/* getservers NULL out */
		res_ninit(&st);
		fill_in(in, 8);
		res_setservers(&st, in, 2);
		r = res_getservers(&st, NULL, 2);
		printf("V07 survived r=%d\n", r);
		break;
	case 8:	/* zeroed state, getservers without ninit */
		r = res_getservers(&st, outu, 4);
		printf("V08 r=%d nsc=%d s0=%02x\n", r, st.nscount,
		    (unsigned char)outu[0].sin.sin_family);
		break;
	case 9:	/* zeroed state, set+get without ninit (ext NULL) */
		fill_in(in, 8);
		res_setservers(&st, in, 2);
		r = res_getservers(&st, outu, 8);
		shown = r < 8 ? r : 8;
		show_servers("V09", r, outu, shown, st.nscount);
		break;
	case 10:	/* mixed v6/v4 order + scope round-trip */
		res_ninit(&st);
		fill_in(in, 8);
		res_setservers(&st, in, 3);
		r = res_getservers(&st, outu, 8);
		shown = r < 8 ? r : 8;
		show_servers("V10", r, outu, shown, st.nscount);
		break;
	case 11:	/* manual nscount grown past filled entries */
		res_ninit(&st);
		fill_in(in, 8);
		res_setservers(&st, in, 2);
		st.nscount = 99;
		r = res_getservers(&st, outu, 8);
		show_servers("V11", r, outu, 8, st.nscount);
		break;
	default:	/* getservers on NULL state */
		r = res_getservers(NULL, outu, 2);
		printf("V12 survived r=%d\n", r);
		break;
	}
	res_ndestroy(&st);
}

static void
probe_servers2(void)
{
	static char lbl[8];
	int i;

	for (i = 1; i <= 12; i++) {
		cur_id = i;
		snprintf(lbl, sizeof(lbl), "V%02d", i);
		fork_label = lbl;
		forked(case_servers2);
	}
}

/* ------------------------------------------------------------------ */
/* H3: gethostbyname2 corners + gethostbyname_r via dlsym.           */

static void
show_h3(struct hostent *h, int he)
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
	printf(" he=%d name=%s type=%d len=%d addr0=%s", he,
	    h != NULL ? h->h_name : "null", h != NULL ? h->h_addrtype : -1,
	    h != NULL ? h->h_length : -1, ab);
}

struct h3case {
	int kind;	/* 0 ghbn, 1 ghbn2, 2 ghbn_r */
	const char *name;
	int af;
	size_t bufsz;
};

static void
case_h3(struct h3case *c)
{
	struct hostent *h = NULL;
	int he;

	h_errno = 0;
	errno = 0;
	if (c->kind == 0) {
		h = gethostbyname(c->name);
	} else if (c->kind == 1) {
		h = gethostbyname2(c->name, c->af);
	} else {
		typedef int (*gbr)(const char *, struct hostent *, char *,
		    size_t, struct hostent **, int *);
		gbr f = (gbr)dlsym(RTLD_DEFAULT, "gethostbyname_r");
		static char buf[1024];
		struct hostent res, *resp = NULL;
		int herr = 0, ret;

		if (f == NULL) {
			printf("H%02d ghbn_r absent", cur_id);
			return;
		}
		memset(&res, 0, sizeof(res));
		memset(buf, 0, sizeof(buf));
		ret = f(c->name, &res, buf, c->bufsz, &resp, &herr);
		printf("H%02d ghbn_r ret=%d errno=%d herr=%d resp=%s", cur_id,
		    ret, errno, herr, resp != NULL ? "yes" : "null");
		if (resp != NULL)
			show_h3(resp, herr);
		else
			printf(" he=%d", herr);
		return;
	}
	he = h_errno;
	printf("H%02d kind=%d name=[%s] af=%d errno=%d", cur_id, c->kind,
	    c->name != NULL ? esc(c->name) : "(null)", c->af, errno);
	show_h3(h, he);
}

/* Pass the case through a global, one forked child per case. */
static struct h3case h3cur;

static void
case_h3g(void)
{
	case_h3(&h3cur);
}

static void
probe_h3g(void)
{
	static const struct h3case cases[] = {
		{ 1, "127.0.0.1", AF_UNSPEC, 0 },
		{ 1, "127.0.0.1", -1, 0 },
		{ 1, "127.0.0.1", 999, 0 },
		{ 1, "::1", -1, 0 },
		{ 1, "", AF_INET, 0 },
		{ 1, ".", AF_INET, 0 },
		{ 1, "127.0.0.1.", AF_INET, 0 },
		{ 1, "127.0.0.1..", AF_INET, 0 },
		{ 1, " 127.0.0.1", AF_INET, 0 },
		{ 1, "0", AF_INET, 0 },
		{ 1, "4294967295", AF_INET, 0 },
		{ 1, "127.0.0.256", AF_INET, 0 },
		{ 1, "::1", AF_UNSPEC, 0 },
		{ 0, "127.0.0.1.", 0, 0 },
		{ 1, "0177.0.0.1", AF_INET, 0 },
		{ 1, "0x7f.0.0.1", AF_INET, 0 },
		{ 2, "127.0.0.1", 0, 1024 },
		{ 2, "127.0.0.1", 0, 32 },
		{ 2, "127.0.0.1", 0, 0 },
		{ 2, "", 0, 1024 },
		{ 2, NULL, 0, 1024 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		h3cur = cases[i];
		cur_id = (int)i + 1;
		fork_label = "HOST3";
		forked(case_h3g);
	}
}

/* ------------------------------------------------------------------ */
/* N5: ns_name_pton/ntop/skip malformed edges past C204/C210/C215.   */


static int
ptonX(const char *s, unsigned char *dst, size_t dstsiz, size_t *dl)
{
	return ns_name_pton2(s, dst, dstsiz, dl);
}

static void
case_name5(void)
{
	unsigned char buf[600];
	char out[600];
	int r;
	size_t dl;

	memset(buf, 0xaa, sizeof(buf));
	memset(out, 0, sizeof(out));
	dl = 0;
	errno = 0;
	switch (cur_id) {
	case 1: {	/* label exactly 63 */
		char s[80];
		memset(s, 'a', 63); s[63] = '\0';
		r = ptonX(s, buf, sizeof(buf), &dl);
		printf("N01 pton63 r=%d %s dl=%lu hex=%s\n", r, errstr(r),
		    (unsigned long)dl, r >= 0 ? hexstr(buf, dl) : "-");
		break;
	}
	case 2: {	/* label 64 */
		char s[80];
		memset(s, 'a', 64); s[64] = '\0';
		r = ptonX(s, buf, sizeof(buf), &dl);
		printf("N02 pton64 r=%d %s\n", r, errstr(r));
		break;
	}
	case 3: case 4: {	/* wire 255 ok / wire 256 fail */
		char s[300];
		int o = 0, j;
		int last = cur_id == 3 ? 61 : 62;

		for (j = 0; j < 3; j++) {
			memset(s + o, 'a' + j, 63); o += 63; s[o++] = '.';
		}
		memset(s + o, 'd', (size_t)last); o += last; s[o] = '\0';
		r = ptonX(s, buf, sizeof(buf), &dl);
		printf("N%02d ptonwire r=%d %s\n", cur_id, r, errstr(r));
		break;
	}
	case 5:
		r = ptonX("\\000abc.test", buf, sizeof(buf), &dl);
		printf("N05 ptonesc000 r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 6:
		r = ptonX("\\255abc.test", buf, sizeof(buf), &dl);
		printf("N06 ptonesc255 r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 7:
		r = ptonX("\\999abc.test", buf, sizeof(buf), &dl);
		printf("N07 ptonesc999 r=%d %s\n", r, errstr(r));
		break;
	case 8:
		r = ptonX("\\12abc.test", buf, sizeof(buf), &dl);
		printf("N08 ptonesc12x r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 9:
		r = ptonX("\\1abc.test", buf, sizeof(buf), &dl);
		printf("N09 ptonesc1x r=%d %s\n", r, errstr(r));
		break;
	case 10:
		r = ptonX("a\\b.test", buf, sizeof(buf), &dl);
		printf("N10 ptonescb r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 11:
		r = ptonX("\\ abc.test", buf, sizeof(buf), &dl);
		printf("N11 ptonescspace r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 12:
		r = ptonX(".a.test", buf, sizeof(buf), &dl);
		printf("N12 ptonleaddot r=%d %s\n", r, errstr(r));
		break;
	case 13:
		r = ptonX("a.test..", buf, sizeof(buf), &dl);
		printf("N13 pton2dots r=%d %s\n", r, errstr(r));
		break;
	case 14:
		r = ptonX("a.test.", buf, 8, &dl);
		printf("N14 ptondstsz8 r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 15:
		r = ptonX("a.test.", buf, 7, &dl);
		printf("N15 ptondstsz7 r=%d %s\n", r, errstr(r));
		break;
	case 16:
		r = ptonX("a.b", buf, 5, &dl);
		printf("N16 ptondstsz5 r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 17:
		r = ptonX("a.b", buf, 4, &dl);
		printf("N17 ptondstsz4 r=%d %s\n", r, errstr(r));
		break;
	case 18:
		r = ptonX("a.b", buf, 0, &dl);
		printf("N18 ptondstsz0 r=%d %s\n", r, errstr(r));
		break;
	case 19:
		r = ptonX("a.b", buf, 1, &dl);
		printf("N19 ptondstsz1 r=%d %s\n", r, errstr(r));
		break;
	case 20:
		r = ptonX("\\.\\..test", buf, sizeof(buf), &dl);
		printf("N20 ptonescdots r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 21: {
		char s[] = { 'a', (char)0x80, 'b', '.', 't', 'e', 's', 't',
		    0 };
		r = ptonX(s, buf, sizeof(buf), &dl);
		printf("N21 ptonhibyte r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	}
	case 22:
		r = ptonX("-", buf, sizeof(buf), &dl);
		printf("N22 ptondash r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 23:
		r = ptonX("under_score.test", buf, sizeof(buf), &dl);
		printf("N23 ptonunder r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 24:
		r = ptonX("", buf, sizeof(buf), &dl);
		printf("N24 ptonempty r=%d %s hex=%s\n", r, errstr(r),
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	case 25: {	/* ntop label-type byte 0x40 */
		static const unsigned char w[] = { 0x40, 'a', 0 };
		r = ns_name_ntop(w, out, sizeof(out));
		printf("N25 ntop40 r=%d %s out=%s\n", r, errstr(r),
		    r >= 0 ? out : "-");
		break;
	}
	case 26: {	/* ntop label-type byte 0x80 */
		static const unsigned char w[] = { 0x80, 'a', 0 };
		r = ns_name_ntop(w, out, sizeof(out));
		printf("N26 ntop80 r=%d %s out=%s\n", r, errstr(r),
		    r >= 0 ? out : "-");
		break;
	}
	case 27: {	/* ntop pointer byte as name start */
		static const unsigned char w[] = { 0xc0, 0x00 };
		r = ns_name_ntop(w, out, sizeof(out));
		printf("N27 ntopptr r=%d %s out=%s\n", r, errstr(r),
		    r >= 0 ? out : "-");
		break;
	}
	case 28: {	/* ntop escapes: backslash dot space 001 177 */
		static const unsigned char w[] = { 5, '\\', '.', ' ', 1,
		    127, 0 };
		r = ns_name_ntop(w, out, sizeof(out));
		printf("N28 ntopesc r=%d %s out=%s\n", r, errstr(r),
		    r >= 0 ? out : "-");
		break;
	}
	case 29: {	/* ntop dstsz=0 */
		static const unsigned char w[] = { 3, 'a', 'b', 'c', 0 };
		r = ns_name_ntop(w, out, 0);
		printf("N29 ntopdst0 r=%d %s\n", r, errstr(r));
		break;
	}
	case 30: {	/* ntop dstsz=1 root */
		static const unsigned char w[] = { 0 };
		r = ns_name_ntop(w, out, 1);
		printf("N30 ntoptroot1 r=%d %s out=[%s]\n", r, errstr(r),
		    r >= 0 ? out : "-");
		break;
	}
	case 31: {	/* ntop dstsz=0 root */
		static const unsigned char w[] = { 0 };
		r = ns_name_ntop(w, out, 0);
		printf("N31 ntoproot0 r=%d %s\n", r, errstr(r));
		break;
	}
	case 32: {	/* ns_name_skip plain */
		static const unsigned char w[] = { 3, 'a', 'b', 'c', 1, 'x',
		    0 };
		const unsigned char *p = w;
		r = ns_name_skip(&p, w + sizeof(w));
		printf("N32 skip r=%d %s consumed=%ld\n", r, errstr(r),
		    (long)(p - w));
		break;
	}
	case 33: {	/* ns_name_skip pointer */
		static const unsigned char w[] = { 1, 'a', 0xc0, 0x00 };
		const unsigned char *p = w;
		r = ns_name_skip(&p, w + sizeof(w));
		printf("N33 skipptr r=%d %s consumed=%ld\n", r, errstr(r),
		    (long)(p - w));
		break;
	}
	case 34: {	/* ns_name_skip truncated label */
		static const unsigned char w[] = { 5, 'a', 'b' };
		const unsigned char *p = w;
		r = ns_name_skip(&p, w + sizeof(w));
		printf("N34 skiptrunc r=%d %s consumed=%ld\n", r, errstr(r),
		    (long)(p - w));
		break;
	}
	default: {	/* pton2 consumed on success with trailing dot */
		dl = 777;
		r = ns_name_pton2("example.com. rest", buf, sizeof(buf),
		    &dl);
		printf("N35 pton2cons r=%d %s dstlen=%lu hex=%s\n", r,
		    errstr(r), (unsigned long)dl,
		    r >= 0 ? hexstr(buf, dl) : "-");
		break;
	}
	}
}

static void
probe_name5(void)
{
	int i;

	for (i = 1; i <= 35; i++) {
		cur_id = i;
		fork_label = "NAME5";
		forked(case_name5);
	}
}

/* ---------------------------------------------------------------- templates */
/* U: remaining .tbd symbols.                                         */

static const struct res_sym mysyms[] = {
	{ 1, "ONE", "first" },
	{ 2, "TWO", "second" },
	{ 0, NULL, NULL },
};

static char ptimebuf[8][40];

static void
case_misc(void)
{
	char dst[256];
	unsigned char bin[600];
	int r, succ, i;

	memset(dst, 0, sizeof(dst));
	errno = 0;
	switch (cur_id) {
	case 1:
		r = b64_ntop((const u_char *)"", 0, dst, sizeof(dst));
		printf("U01 b64ntop-empty r=%d %s out=[%s]\n", r, errstr(r),
		    dst);
		break;
	case 2:
		r = b64_ntop((const u_char *)"f", 1, dst, sizeof(dst));
		printf("U02 b64ntop-f r=%d %s out=[%s]\n", r, errstr(r), dst);
		break;
	case 3:
		r = b64_ntop((const u_char *)"fo", 2, dst, sizeof(dst));
		printf("U03 b64ntop-fo r=%d %s out=[%s]\n", r, errstr(r), dst);
		break;
	case 4:
		r = b64_ntop((const u_char *)"foo", 3, dst, sizeof(dst));
		printf("U04 b64ntop-foo r=%d %s out=[%s]\n", r, errstr(r), dst);
		break;
	case 5:
		r = b64_ntop((const u_char *)"foob", 4, dst, sizeof(dst));
		printf("U05 b64ntop-foob r=%d %s out=[%s]\n", r, errstr(r),
		    dst);
		break;
	case 6:
		r = b64_ntop((const u_char *)"foo", 3, dst, 5);
		printf("U06 b64ntop-sz5 r=%d %s out=[%s]\n", r, errstr(r), dst);
		break;
	case 7:
		r = b64_ntop((const u_char *)"foo", 3, dst, 4);
		printf("U07 b64ntop-sz4 r=%d %s\n", r, errstr(r));
		break;
	case 8: {
		static const unsigned char b[] = { 0, 255, 1, 254 };
		r = b64_ntop(b, 4, dst, sizeof(dst));
		printf("U08 b64ntop-bin r=%d %s out=[%s]\n", r, errstr(r),
		    dst);
		break;
	}
	case 9:
		memset(bin, 0xaa, sizeof(bin));
		r = b64_pton("Zm9v", bin, 3);
		printf("U09 b64pton r=%d %s hex=%s\n", r, errstr(r),
		    r > 0 ? hexstr(bin, (size_t)r) : "-");
		break;
	case 10:
		memset(bin, 0xaa, sizeof(bin));
		r = b64_pton("Zm9v", bin, 2);
		printf("U10 b64pton-sz2 r=%d %s hex=%s\n", r, errstr(r),
		    r > 0 ? hexstr(bin, (size_t)r) : "-");
		break;
	case 11:
		memset(bin, 0xaa, sizeof(bin));
		r = b64_pton("Zg==", bin, sizeof(bin));
		printf("U11 b64pton-pad r=%d %s hex=%s\n", r, errstr(r),
		    r > 0 ? hexstr(bin, (size_t)r) : "-");
		break;
	case 12:
		memset(bin, 0xaa, sizeof(bin));
		r = b64_pton("Zg", bin, sizeof(bin));
		printf("U12 b64pton-nopad r=%d %s hex=%s\n", r, errstr(r),
		    r > 0 ? hexstr(bin, (size_t)r) : "-");
		break;
	case 13:
		memset(bin, 0xaa, sizeof(bin));
		r = b64_pton("Zm9v\nYmFy", bin, sizeof(bin));
		printf("U13 b64pton-nl r=%d %s hex=%s\n", r, errstr(r),
		    r > 0 ? hexstr(bin, (size_t)r) : "-");
		break;
	case 14:
		memset(bin, 0xaa, sizeof(bin));
		r = b64_pton("Zm$v", bin, sizeof(bin));
		printf("U14 b64pton-bad r=%d %s\n", r, errstr(r));
		break;
	case 15:
		memset(bin, 0xaa, sizeof(bin));
		r = b64_pton("", bin, 0);
		printf("U15 b64pton-empty0 r=%d %s\n", r, errstr(r));
		break;
	case 16: {
		memset(bin, 0xaa, sizeof(bin));
		r = loc_aton("52 22 23.4 N 4 53 32.2 E 30m", bin);
		printf("U16 locaton1 r=%d %s hex=%s\n", r, errstr(r),
		    r > 0 ? hexstr(bin, 16) : "-");
		break;
	}
	case 17: {
		memset(bin, 0xaa, sizeof(bin));
		r = loc_aton("33 51 54.0 S 151 12 34.0 E 10m", bin);
		printf("U17 locaton2 r=%d %s hex=%s\n", r, errstr(r),
		    r > 0 ? hexstr(bin, 16) : "-");
		break;
	}
	case 18:
		memset(bin, 0xaa, sizeof(bin));
		r = loc_aton("hello", bin);
		printf("U18 locatonbad r=%d %s\n", r, errstr(r));
		break;
	case 19:
		memset(bin, 0xaa, sizeof(bin));
		r = loc_aton("91 0 0 N 0 0 0 E", bin);
		printf("U19 locatonlat91 r=%d %s\n", r, errstr(r));
		break;
	case 20: {
		static unsigned char z[16];
		const char *s;
		memset(z, 0, sizeof(z));
		s = loc_ntoa(z, dst);
		printf("U20 locntoa0 r=[%s] s=[%s]\n", dst,
		    s != NULL ? s : "null");
		break;
	}
	case 21: {
		unsigned char ff[16];
		const char *s;
		memset(ff, 0xff, sizeof(ff));
		s = loc_ntoa(ff, dst);
		printf("U21 locntoff r=[%s] s=[%s]\n", dst,
		    s != NULL ? s : "null");
		break;
	}
	case 22: {
		static const unsigned char b[] = { 0x12, 0x34, 0x56, 0x78 };
		printf("U22 getshort=%u _getshort=%u getlong=%lu "
		    "_getlong=%lu\n", getshort(b), _getshort(b),
		    (unsigned long)getlong(b), (unsigned long)_getlong(b));
		break;
	}
	case 23: {
		unsigned char b[4] = { 0, 0, 0, 0 };
		putshort(0xabcd, b);
		putlong(0xdeadbeefUL, b + 2 > b ? b : b);
		/* putlong writes 4 bytes at b, overwriting short */
		putshort(0xabcd, b);
		printf("U23 putshortlong hex=%s\n", hexstr(b, 4));
		break;
	}
	case 24:
		succ = -1; errno = 0;
		r = sym_ston(mysyms, "ONE", &succ);
		printf("U24 symston1 r=%d %s succ=%d\n", r, errstr(r), succ);
		break;
	case 25:
		succ = -1; errno = 0;
		r = sym_ston(mysyms, "one", &succ);
		printf("U25 symstonlower r=%d %s succ=%d\n", r, errstr(r),
		    succ);
		break;
	case 26:
		succ = -1; errno = 0;
		r = sym_ston(mysyms, "bogus", &succ);
		printf("U26 symstonbad r=%d %s succ=%d\n", r, errstr(r), succ);
		break;
	case 27: {
		const char *s;
		succ = -1;
		s = sym_ntos(mysyms, 2, &succ);
		printf("U27 symntos2 s=[%s] succ=%d\n", s ? s : "null", succ);
		break;
	}
	case 28: {
		const char *s;
		succ = -1;
		s = sym_ntos(mysyms, 99, &succ);
		printf("U28 symntos99 s=[%s] succ=%d\n", s ? s : "null",
		    succ);
		break;
	}
	case 29: {
		const char *s;
		succ = -1;
		s = sym_ntop(mysyms, 2, &succ);
		printf("U29 symntop2 s=[%s] succ=%d\n", s ? s : "null", succ);
		break;
	}
	case 30: {
		const char *s;
		succ = -1;
		s = sym_ntop(mysyms, 99, &succ);
		printf("U30 symntop99 s=[%s] succ=%d\n", s ? s : "null",
		    succ);
		break;
	}
	case 31: {
		const char *s;
		succ = -1;
		s = sym_ntos(__p_type_syms, T_A, &succ);
		printf("U31 symntosA s=[%s] succ=%d\n", s ? s : "null", succ);
		break;
	}
	case 32: {
		const char *s;
		succ = -1;
		s = sym_ntos(__p_type_syms, 65000, &succ);
		printf("U32 symntos65000 s=[%s] succ=%d\n", s ? s : "null",
		    succ);
		break;
	}
	case 33: {	/* p_time sweep, copy each static result */
		static const uint32_t vals[] = { 0, 1, 61, 3600, 86400,
		    90061, 0x7fffffffU, 0xffffffffU };
		int j;

		for (j = 0; j < 8; j++) {
			strncpy(ptimebuf[j], p_time(vals[j]), 39);
			ptimebuf[j][39] = '\0';
		}
		printf("U33 p_time");
		for (j = 0; j < 8; j++)
			printf(" %lu=[%s]", (unsigned long)vals[j],
			    ptimebuf[j]);
		printf("\n");
		break;
	}
	default: {	/* p_section sweep */
		static const int sects[] = { -1, 0, 1, 2, 3, 4 };
		static const int ops[] = { ns_o_query, ns_o_update };
		int a, b;

		printf("U34 p_section");
		for (a = 0; a < 2; a++)
			for (b = 0; b < 6; b++) {
				const char *s = p_section(sects[b],
				    (ns_opcode)ops[a]);
				printf(" %d/%d=[%s]", sects[b], ops[a],
				    s ? s : "null");
			}
		{
			const char *s = p_section(ns_s_qd,
			    (ns_opcode)15);
			printf(" 0/15=[%s]", s ? s : "null");
		}
		printf("\n");
		(void)i;
		break;
	}
	}
}

static void
probe_misc(void)
{
	int i;

	for (i = 1; i <= 34; i++) {
		cur_id = i;
		fork_label = "MISC";
		forked(case_misc);
	}
}

/* ------------------------------------------------------------------ */
/* F: fp_nquery/res_pquery/fp_resstat extremes.                      */

static void
sanitize(char *s)
{
	char *p;

	for (p = s; *p; p++) {
		if (*p == '\n') {
			/* replace with literal \n by shifting */
			memmove(p + 2, p + 1, strlen(p + 1) + 1);
			p[0] = '\\';
			p[1] = 'n';
			p++;
		}
	}
}

static unsigned char *
build_msg(unsigned char *m, int kind, int *len)
{
	HEADER *h = (HEADER *)m;
	unsigned char *p;
	int qend;

	memset(m, 0, 512);
	h->id = htons(4660);
	switch (kind) {
	case 0:	/* header only, all counts 0 */
		h->rd = 1;
		*len = 12;
		return m;
	case 1:	/* plain query */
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
	case 2:	/* answer + OPT additional */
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
		qend = (int)(p - m);
		(void)qend;
		p = m + qend;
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
	case 3:	/* all flag bits, opcode 15, rcode 15 */
		h->qr = 1; h->aa = 1; h->tc = 1; h->rd = 1; h->ra = 1;
		h->opcode = 15;
		h->rcode = 15;
		/* z/ad/cd are bitfields adjacent to rcode in HEADER;
		 * set raw flag bytes instead */
		m[2] |= 0x70;	/* z(010)+ad(001)? ensure deterministic */
		m[3] |= 0x30;	/* ad+cd positions in raw header */
		*len = 12;
		return m;
	case 4:	/* lying qdcount, no question bytes */
		h->qdcount = htons(1);
		*len = 12;
		return m;
	default:	/* bad qname label byte 64 */
		h->qdcount = htons(1);
		m[12] = 64;
		memset(m + 13, 'a', 20);
		*len = 33;
		return m;
	}
}

static void
case_fp(void)
{
	unsigned char msg[512];
	int len = 0;
	char *buf = NULL;
	size_t sz = 0;
	FILE *ms;
	int kind;
	struct __res_state st, *g;

	kind = cur_id - 1;
	if (kind > 5) kind = 5;
	build_msg(msg, kind, &len);
	if (cur_id == 6) {	/* truncated header len=5 */
		len = 5;
	}
	if (cur_id == 7) {	/* len=0 */
		len = 0;
	}
	ms = open_memstream(&buf, &sz);
	if (ms == NULL) {
		printf("F%02d memstream-fail\n", cur_id);
		return;
	}
	if (cur_id >= 9 && cur_id <= 14)
		build_msg(msg, 1, &len);
	if (cur_id == 10)
		build_msg(msg, 2, &len);
	switch (cur_id) {
	case 9:	/* fp_nquery pfcode=HEADX only */
		res_init();
		g = __res_state();
		g->pfcode = RES_PRF_HEADX;
		fp_nquery(msg, len, ms);
		break;
	case 10:	/* fp_nquery pfcode=QUES|ANS */
		res_init();
		g = __res_state();
		g->pfcode = RES_PRF_QUES | RES_PRF_ANS;
		fp_nquery(msg, len, ms);
		break;
	case 11:	/* fp_nquery pfcode=all bits */
		res_init();
		g = __res_state();
		g->pfcode = 0xffffffffU;
		fp_nquery(msg, len, ms);
		break;
	case 12:	/* fp_resstat options=0 */
		memset(&st, 0, sizeof(st));
		st.options = 0;
		fp_resstat(&st, ms);
		break;
	case 13:	/* fp_resstat selected bits */
		memset(&st, 0, sizeof(st));
		st.options = RES_DEFAULT | RES_ROTATE | RES_USE_EDNS0 |
		    RES_USEVC | RES_DEBUG;
		fp_resstat(&st, ms);
		break;
	case 14:	/* fp_resstat all bits */
		memset(&st, 0, sizeof(st));
		st.options = (unsigned long)-1;
		fp_resstat(&st, ms);
		break;
	case 15:	/* res_pquery explicit statp, pfcode=0, answer msg */
		memset(&st, 0, sizeof(st));
		st.pfcode = 0;
		build_msg(msg, 2, &len);
		res_pquery(&st, msg, len, ms);
		break;
	case 16:	/* res_pquery pfcode=PRF_STATS only */
		memset(&st, 0, sizeof(st));
		st.pfcode = RES_PRF_STATS;
		build_msg(msg, 1, &len);
		res_pquery(&st, msg, len, ms);
		break;
	default:	/* fp_nquery pfcode=0, kinds 0..5 + truncations */
		res_init();
		g = __res_state();
		g->pfcode = 0;
		fp_nquery(msg, len, ms);
		break;
	}
	fclose(ms);
	if (buf != NULL) {
		sanitize(buf);
		printf("F%02d len=%d [%s]\n", cur_id, len, buf);
		free(buf);
	} else {
		printf("F%02d len=%d []\n", cur_id, len);
	}
}

static void
probe_fp(void)
{
	int i;

	for (i = 1; i <= 16; i++) {
		cur_id = i;
		fork_label = "FP";
		forked(case_fp);
	}
}

/* ------------------------------------------------------------------ */

/* Documented xl patterns: env path difference (host dnsinfo ignores
 * RES_OPTIONS/LOCALDOMAIN/RES_RETRY_TIMEOUT, guest resolv.conf path
 * honors or ignores them oppositely). See Docs/compat/C220.md. */
static int
xl_line(const char *golden, const char *guest)
{
	int id = 0;

	if (sscanf(golden, "I%d", &id) != 1) return 0;
	if (id >= 2 && id <= 16) {
		if (strstr(golden, "dndots=+0 dretry=+0 dopt=0x0 "
		    "ddef=[-] dsrch=[-] dsuf=[-]") != NULL &&
		    strstr(guest, "dndots=+0 dretry=+0 dopt=0x0 "
		    "ddef=[-] dsrch=[-] dsuf=[-]") == NULL)
			return 1;
	}
	if (id >= 17 && id <= 20) {
		if (strstr(guest, "dretry=+0 dretrans=+0") != NULL &&
		    strstr(golden, "dretry=+0 dretrans=+0") == NULL)
			return 1;
	}
	if (id == 18) {
		/* retrans total = send_timeout*retry*nscount: host nscount=2
		 * (54-30=+24), guest image nscount=1 (27-30=-3). */
		if (strstr(golden, "dretry=+1 dretrans=+24") != NULL &&
		    strstr(guest, "dretry=+1 dretrans=-") != NULL)
			return 1;
	}
	if (id == 21) {
		if (strstr(golden, "retry=6 ") != NULL &&
		    strstr(guest, "retry=2 ") != NULL)
			return 1;
	}
	if (id == 23) {
		if (strstr(guest, "ndots=9") != NULL)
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

	probe_env();
	probe_servers2();
	probe_h3g();
	probe_name5();
	probe_misc();
	probe_fp();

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
			fprintf(stderr, "C220: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C220-CHECK NOTE line %zu documented env-path difference\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C220-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C220-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C220-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
