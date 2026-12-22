/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C305: libsystem_info breadth 21 parity probe.
 *
 * Successor of C296.  New families, all host-pinned:
 *   A  lookup module caches and file-first paths: getpwuid/getgrgid for
 *      known and unknown ids below and above 500, pointer stability,
 *      interleaved lookups, getpw*_r/getgr*_r buffer matrices.
 *   B  netdb _r iteration: getpwent_r/getgrent_r self consistency,
 *      errno preservation, iterator vs named lookup.
 *   C  getaddrinfo hints matrix: AI_ADDRCONFIG/V4MAPPED/AI_NUMERICSERV,
 *      service string forms, scope ids, passive null node.
 *   D  getnameinfo salen corners, short buffers, family mismatches,
 *      AF_LINK and AF_UNIX forms.
 *   E  netgroup parsing: misses, empty and long names, iterator state.
 *   F  dnsinfo/mdns presence APIs (guest lacks configd and mDNSResponder,
 *      so those lines are notes, never silent passes).
 *   G  getifaddrs/getifmaddrs/if_nameindex edges: AF_LINK sockaddr_dl
 *      invariants, NULL buffers, case and length boundaries.
 *   H  ns_* name API corners: pton/ntop escapes, unpack compression,
 *      pack/rollback, makecanon/samename, ttl format/parse, hnok family,
 *      res_nopt room edges and res_nmkquery opcode/class forms.
 *   I  uuid leftovers: parse/unparse forms, generated version/variant,
 *      compare; rhosts-family presence.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/ethernet.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <resolv.h>
#include <grp.h>
#include <pwd.h>
#include <uuid/uuid.h>
#include <dlfcn.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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
		fprintf(stderr, "C305: out of memory\n");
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
	static char bufs[8][1024];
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

static const char *
hex(const void *p, size_t n)
{
	static char bufs[8][1024];
	static int idx;
	char *b = bufs[idx++ & 7];
	const unsigned char *q = p;
	size_t i, o = 0;

	for (i = 0; i < n && o + 3 < sizeof(bufs[0]); i++)
		o += snprintf(b + o, sizeof(bufs[0]) - o, "%02x", q[i]);
	b[o] = '\0';
	return b;
}

static unsigned long
fnv(unsigned long h, const char *s)
{
	if (h == 0) h = 2166136261UL;
	while (*s != '\0') {
		h ^= (unsigned char)*s++;
		h *= 16777619UL;
	}
	return h;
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
		alarm(60);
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

static void
sym_one(const char *label, const char *name)
{
	void *p;

	dlerror();
	p = dlsym(RTLD_DEFAULT, name);
	emit("%s %s=%d", label, name, p != NULL);
}

/*
 * A: lookup module caches and file-first paths.
 */

static void
pw_show(const char *label, uid_t u)
{
	struct passwd *pw = getpwuid(u);

	emit("%s u=%u ok=%d name=%s uid=%d gid=%d", label, (unsigned)u,
	    pw != NULL, pw != NULL ? tok(pw->pw_name) : "-",
	    pw != NULL ? (int)pw->pw_uid : -999,
	    pw != NULL ? (int)pw->pw_gid : -999);
}

static void
gr_show(const char *label, gid_t g)
{
	struct group *gr = getgrgid(g);

	emit("%s g=%u ok=%d name=%s gid=%d", label, (unsigned)g, gr != NULL,
	    gr != NULL ? tok(gr->gr_name) : "-",
	    gr != NULL ? (int)gr->gr_gid : -999);
}

static void
pwuid_r_one(const char *label, uid_t u, size_t sz)
{
	struct passwd pw, *out = NULL;
	char buf[4096];
	int rc;

	memset(&pw, 0xAA, sizeof(pw));
	memset(buf, 0xAA, sz < sizeof(buf) ? sz : sizeof(buf));
	out = (struct passwd *)0x1;
	errno = 0;
	rc = getpwuid_r(u, &pw, buf, sz, &out);
	emit("%s u=%u sz=%zu rc=%d out=%d errno=%d", label, (unsigned)u, sz,
	    rc, out != NULL, errno);
}

static void
grgid_r_one2(const char *label, gid_t g, size_t sz)
{
	struct group gr, *out = NULL;
	char buf[4096];
	int rc;

	memset(&gr, 0xAA, sizeof(gr));
	memset(buf, 0xAA, sz < sizeof(buf) ? sz : sizeof(buf));
	out = (struct group *)0x1;
	errno = 0;
	rc = getgrgid_r(g, &gr, buf, sz, &out);
	emit("%s g=%u sz=%zu rc=%d out=%d errno=%d", label, (unsigned)g, sz,
	    rc, out != NULL, errno);
}

static void
lookup_paths(void)
{
	struct passwd *p1, *p2, *p3;
	struct group *g1, *g2;
	char keep[64] = "-";
	int content_kept;

	pw_show("A0pw-root", 0);
	pw_show("A1pw-nobody", (uid_t)-2);
	pw_show("A2pw-max", (uid_t)-1);
	pw_show("A3pw-unknown-hi", 4000000000u);
	gr_show("A4gr-root", 0);
	gr_show("A5gr-staff", 20);
	gr_show("A7gr-unknown-hi", 4000000000u);

	p1 = getpwuid(0);
	p2 = getpwuid(0);
	emit("A10pw-root-ptr same=%d", p1 == p2);
	g1 = getgrgid(0);
	g2 = getgrgid(0);
	emit("A11gr-root-ptr same=%d", g1 == g2);

	p1 = getpwuid((uid_t)-1);
	p2 = getpwuid((uid_t)-1);
	emit("A12pw-max-ptr null=%d same=%d", p1 == NULL, p1 == p2);

	p1 = getpwuid(0);
	if (p1 != NULL) snprintf(keep, sizeof(keep), "%s", p1->pw_name);
	p2 = getpwuid((uid_t)-2);
	content_kept = p1 != NULL && strcmp(keep, p1->pw_name) == 0;
	emit("A13pw-interleave same=%d content_kept=%d", p1 == p2, content_kept);

	p1 = getpwuid(0);
	p2 = getpwnam("root");
	p3 = getpwuid(0);
	emit("A14pw-name-id same=%d again=%d uid=%d", p1 == p2, p1 == p3,
	    p3 != NULL ? (int)p3->pw_uid : -999);

	g1 = getgrgid(0);
	g2 = getgrgid(20);
	emit("A15gr-interleave same=%d gid0=%d gid20=%d", g1 == g2,
	    g1 != NULL ? (int)g1->gr_gid : -999,
	    g2 != NULL ? (int)g2->gr_gid : -999);

	{
		uid_t u = getuid();
		struct passwd *pw = getpwuid(u);
		struct passwd *rt = pw != NULL ? getpwnam(pw->pw_name) : NULL;
		struct group *gr = pw != NULL ? getgrgid(pw->pw_gid) : NULL;

		emit("A20self ok=%d uid_eq=%d name_rt=%d gr_ok=%d", pw != NULL,
		    pw != NULL && pw->pw_uid == u,
		    rt != NULL && rt->pw_uid == u, gr != NULL);
	}
	{
		gid_t g = getgid();
		struct group *gr = getgrgid(g);
		struct group *rt = gr != NULL ? getgrnam(gr->gr_name) : NULL;

		emit("A21self-gr ok=%d gid_eq=%d rt=%d", gr != NULL,
		    gr != NULL && gr->gr_gid == g, rt != NULL && rt->gr_gid == g);
	}
	{
		const char *u0 = user_from_uid(0, 0);
		const char *u0copy = u0 != NULL ? strdup(u0) : NULL;
		const char *u2 = user_from_uid((uid_t)-2, 0);
		const char *u0b = user_from_uid(0, 0);
		const char *ux1, *ux2;

		(void)u2;
		emit("A50ufu-repeat-after-other same=%d content=%d", u0 == u0b,
		    u0b != NULL && u0copy != NULL && strcmp(u0b, u0copy) == 0);
		free((void *)u0copy);
		ux1 = user_from_uid(4000000000u, 0);
		ux2 = user_from_uid(987654321u, 0);
		emit("A51ufu-unknown-shared same=%d content-second=%d", ux1 == ux2,
		    ux1 != NULL && strcmp(ux1, "987654321") == 0);
	}
	{
		const char *g0 = group_from_gid(0, 0);
		char *g0copy = g0 != NULL ? strdup(g0) : NULL;
		const char *g20 = group_from_gid(20, 0);
		const char *g0b = group_from_gid(0, 0);
		const char *gx1, *gx2;

		(void)g20;
		emit("A52gfg-repeat-after-other same=%d content=%d", g0 == g0b,
		    g0b != NULL && g0copy != NULL && strcmp(g0b, g0copy) == 0);
		free(g0copy);
		gx1 = group_from_gid(111111111u, 0);
		gx2 = group_from_gid(222222222u, 0);
		emit("A53gfg-unknown-shared same=%d content-second=%d", gx1 == gx2,
		    gx1 != NULL && strcmp(gx1, "222222222") == 0);
	}
	{
		struct passwd *pw = getpwuid(0);
		const char *u = user_from_uid(0, 0);
		struct group *gr = getgrgid(0);
		const char *g = group_from_gid(0, 0);

		emit("A54ufu-vs-pw same=%d", pw != NULL && u == pw->pw_name);
		emit("A55gfg-vs-gr same=%d", gr != NULL && g == gr->gr_name);
	}

	pwuid_r_one("A30pwuid-r-root-0", 0, 0);
	pwuid_r_one("A31pwuid-r-root-1", 0, 1);
	pwuid_r_one("A32pwuid-r-root-8", 0, 8);
	pwuid_r_one("A33pwuid-r-root-1024", 0, 1024);
	pwuid_r_one("A34pwuid-r-root-4096", 0, 4096);
	pwuid_r_one("A35pwuid-r-nobody-1024", (uid_t)-2, 1024);
	pwuid_r_one("A36pwuid-r-max-1024", (uid_t)-1, 1024);
	pwuid_r_one("A37pwuid-r-unknown-1024", 4000000000u, 1024);
	pwuid_r_one("A38pwuid-r-unknown-0", 4000000000u, 0);

	grgid_r_one2("A40grgid-r-root-0", 0, 0);
	grgid_r_one2("A41grgid-r-root-1", 0, 1);
	grgid_r_one2("A42grgid-r-root-8", 0, 8);
	grgid_r_one2("A43grgid-r-root-4096", 0, 4096);
	grgid_r_one2("A44grgid-r-unknown-1024", 4000000000u, 1024);
}

/*
 * B: netdb _r iteration and errno edges.
 */

static void
iter_interleave(void)
{
	struct passwd pw, *out = NULL;
	struct group gr, *gout = NULL;
	char buf[1024];
	uid_t clean2 = 0, mixed2 = 0;
	gid_t gclean2 = 0, gmixed2 = 0;
	int rc;

	setpwent();
	(void)getpwent();
	setpwent();
	(void)getpwent();
	{
		struct passwd *p = getpwent();

		clean2 = p != NULL ? p->pw_uid : (uid_t)-12345;
	}
	endpwent();

	setpwent();
	(void)getpwent();
	out = NULL;
	rc = getpwnam_r("root", &pw, buf, sizeof(buf), &out);
	{
		struct passwd *p = getpwent();

		mixed2 = p != NULL ? p->pw_uid : (uid_t)-12345;
	}
	endpwent();
	emit("B0pwent-interleave same=%d rc=%d out=%d", clean2 == mixed2, rc,
	    out != NULL);

	setgrent();
	(void)getgrent();
	setgrent();
	(void)getgrent();
	{
		struct group *g = getgrent();

		gclean2 = g != NULL ? g->gr_gid : (gid_t)-12345;
	}
	endgrent();

	setgrent();
	(void)getgrent();
	gout = NULL;
	rc = getgrgid_r(0, &gr, buf, sizeof(buf), &gout);
	{
		struct group *g = getgrent();

		gmixed2 = g != NULL ? g->gr_gid : (gid_t)-12345;
	}
	endgrent();
	emit("B1grent-interleave same=%d rc=%d out=%d", gclean2 == gmixed2, rc,
	    gout != NULL);

	setpwent();
	errno = EDOM;
	while (getpwent() != NULL) ;
	emit("B2pwent-end-errno %d", errno);
	endpwent();
}

static void
netdb_iter_more(void)
{
	struct servent *se;
	struct protoent *pe;
	struct netent *ne;
	unsigned long h1, h2;
	int n1, n2;

	h1 = h2 = 0;
	n1 = n2 = 0;
	setservent(0);
	while ((se = getservent()) != NULL) {
		h1 = fnv(h1, se->s_name);
		n1++;
	}
	endservent();
	setservent(0);
	while ((se = getservent()) != NULL) {
		h2 = fnv(h2, se->s_name);
		n2++;
	}
	endservent();
	emit("B10servent repeat=%d nonempty=%d", n1 == n2 && h1 == h2, n1 > 0);

	h1 = h2 = 0;
	n1 = n2 = 0;
	setprotoent(0);
	while ((pe = getprotoent()) != NULL) {
		h1 = fnv(h1, pe->p_name);
		n1++;
	}
	endprotoent();
	setprotoent(0);
	while ((pe = getprotoent()) != NULL) {
		h2 = fnv(h2, pe->p_name);
		n2++;
	}
	endprotoent();
	emit("B11protoent repeat=%d nonempty=%d", n1 == n2 && h1 == h2, n1 > 0);

	h1 = h2 = 0;
	n1 = n2 = 0;
	setnetent(0);
	while ((ne = getnetent()) != NULL) {
		h1 = fnv(h1, ne->n_name);
		n1++;
	}
	endnetent();
	setnetent(0);
	while ((ne = getnetent()) != NULL) {
		h2 = fnv(h2, ne->n_name);
		n2++;
	}
	endnetent();
	emit("B12netent repeat=%d", n1 == n2 && h1 == h2);

	setservent(0);
	errno = EDOM;
	while (getservent() != NULL) ;
	emit("B13servent-end-errno %d", errno);
	endservent();
	setprotoent(0);
	errno = EDOM;
	while (getprotoent() != NULL) ;
	emit("B14protoent-end-errno %d", errno);
	endprotoent();
}

static void
netdb_r_errno(void)
{
	struct passwd pw, *out = NULL;
	struct group gr, *gout = NULL;
	char buf[1024];
	int rc;
	char first[64] = "-", first_r[64] = "-";
	struct passwd *p;

	setpwent();
	p = getpwent();
	if (p != NULL) snprintf(first, sizeof(first), "%s", p->pw_name);
	endpwent();
	setpwent();
	out = NULL;
	p = getpwent();
	if (p != NULL) snprintf(first_r, sizeof(first_r), "%s", p->pw_name);
	endpwent();
	emit("B2pwent-first eq=%d", strcmp(first, first_r) == 0);

	errno = EDOM;
	out = NULL;
	rc = getpwnam_r("root", &pw, buf, sizeof(buf), &out);
	emit("B3pwnam-r-errno rc=%d out=%d errno=%d", rc, out != NULL, errno);

	errno = ERANGE;
	out = NULL;
	rc = getpwnam_r("no-such-user-c305", &pw, buf, sizeof(buf), &out);
	emit("B4pwnam-r-miss rc=%d out=%d errno=%d", rc, out != NULL, errno);

	errno = EDOM;
	gout = NULL;
	rc = getgrgid_r(0, &gr, buf, sizeof(buf), &gout);
	emit("B5grgid-r-errno rc=%d out=%d errno=%d", rc, gout != NULL, errno);

	out = NULL;
	rc = getpwnam_r("root", &pw, buf, 1, &out);
	emit("B6pwnam-r-1 rc=%d out=%d", rc, out != NULL);

	gout = NULL;
	rc = getgrnam_r("wheel", &gr, buf, 1, &gout);
	emit("B7grnam-r-1 rc=%d out=%d", rc, gout != NULL);
}

/*
 * C: getaddrinfo hints matrix.
 */

static void
gai_one(const char *label, const char *node, const char *serv, int family,
    int socktype, int protocol, int flags)
{
	struct addrinfo hints, *res = NULL;
	int rc, n = -1, fam0 = -1, port0 = -1, canon = 0, scope = 0;
	struct sockaddr_in *s4;
	struct sockaddr_in6 *s6;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = protocol;
	hints.ai_flags = flags;
	rc = getaddrinfo(node, serv, &hints, &res);
	if (rc == 0) {
		struct addrinfo *p;

		n = 0;
		for (p = res; p != NULL && n < 8; p = p->ai_next) {
			if (n == 0) {
				fam0 = p->ai_family;
				if (p->ai_addr != NULL) {
					if (p->ai_family == AF_INET) {
						s4 = (struct sockaddr_in *)p->ai_addr;
						port0 = ntohs(s4->sin_port);
					} else if (p->ai_family == AF_INET6) {
						s6 = (struct sockaddr_in6 *)p->ai_addr;
						port0 = ntohs(s6->sin6_port);
						scope = s6->sin6_scope_id != 0;
					}
				}
				canon = p->ai_canonname != NULL;
			}
			n++;
		}
	}
	emit("%s rc=%d n=%d fam0=%d port0=%d canon=%d scope=%d", label, rc, n,
	    fam0, port0, canon, scope);
	if (res != NULL) freeaddrinfo(res);
}

static void
gai_hints(void)
{
	gai_one("C0numserv-http", "127.0.0.1", "http", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICSERV);
	gai_one("C1numserv-080", "127.0.0.1", "080", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICSERV);
	gai_one("C2numserv-hex", "127.0.0.1", "0x50", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICSERV);
	gai_one("C3svc-lead-space", "127.0.0.1", " 80", AF_INET, 0, 0, 0);
	gai_one("C4svc-trail-space", "127.0.0.1", "80 ", AF_INET, 0, 0, 0);
	gai_one("C5svc-plus", "127.0.0.1", "+80", AF_INET, 0, 0, 0);
	gai_one("C6svc-0080", "127.0.0.1", "0080", AF_INET, 0, 0, 0);
	gai_one("C7passive-null-v6", NULL, "80", AF_INET6, 0, 0, AI_PASSIVE);
	gai_one("C8passive-null-unspec", NULL, "80", AF_UNSPEC, 0, 0, AI_PASSIVE);
	gai_one("C9all-alone", "127.0.0.1", "80", AF_INET6, 0, 0, AI_ALL);
	gai_one("C10addrconfig-v4", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_ADDRCONFIG);
	gai_one("C11canon-num", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_CANONNAME | AI_NUMERICHOST);
	gai_one("C12v4node-v6fam", "127.0.0.1", "80", AF_INET6, SOCK_STREAM, 0, 0);
	gai_one("C13mapped-unspec", "::ffff:127.0.0.1", "80", AF_UNSPEC, 0, 0, 0);
	gai_one("C14scope-lo", "fe80::1%lo0", "80", AF_INET6, 0, 0,
	    AI_NUMERICHOST);
	gai_one("C15scope-bad", "fe80::1%no-such-if0", "80", AF_INET6, 0, 0,
	    AI_NUMERICHOST);
	gai_one("C16null-null-passive", NULL, NULL, AF_INET, 0, 0, AI_PASSIVE);
	gai_one("C17raw-icmp", "127.0.0.1", "icmp", AF_INET, SOCK_RAW, 0, 0);
	gai_one("C18tcp-proto", "127.0.0.1", "80", AF_INET, 0, IPPROTO_TCP, 0);
	gai_one("C19svc-dash", "127.0.0.1", "-", AF_INET, 0, 0, 0);
	gai_one("C20all-flags", "127.0.0.1", "80", AF_INET, 0, 0, 0x7fffffff);
	gai_one("C21numhost-passive-node", "127.0.0.1", "80", AF_INET, 0, 0,
	    AI_NUMERICHOST | AI_PASSIVE);
	gai_one("C22v6-num-noflags", "::1", "80", AF_INET6, 0, 0, 0);
	gai_one("C23null-node-numeric", NULL, "80", AF_INET, 0, 0, 0);
}

/*
 * D: getnameinfo salen and short-buffer corners.
 */

union gni_sa {
	struct sockaddr sa;
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;
	struct sockaddr_dl sdl;
	struct sockaddr_un sun;
	char pad[256];
};

static void
gni_one(const char *label, const void *sap, socklen_t salen, int flags,
    int hlen, int slen)
{
	const struct sockaddr *sa = sap;
	char host[128], serv[128];
	int rc;

	memset(host, 0xAA, sizeof(host));
	memset(serv, 0xAA, sizeof(serv));
	errno = 0;
	rc = getnameinfo(sa, salen, hlen ? host : NULL, (socklen_t)hlen,
	    slen ? serv : NULL, (socklen_t)slen, flags);
	emit("%s rc=%d host=%s serv=%s errno=%d", label, rc,
	    rc == 0 && hlen ? tok(host) : "-", rc == 0 && slen ? tok(serv) : "-",
	    errno);
}

static void
gni_corners(void)
{
	union gni_sa u;

	memset(&u, 0, sizeof(u));
	u.sin.sin_len = sizeof(u.sin);
	u.sin.sin_family = AF_INET;
	u.sin.sin_port = htons(80);
	inet_pton(AF_INET, "127.0.0.1", &u.sin.sin_addr);

	gni_one("D0salen0", &u, 0, NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_one("D1salen1", &u, 1, NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_one("D2salen4", &u, offsetof(struct sockaddr_in, sin_addr),
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_one("D3salen8", &u, offsetof(struct sockaddr_in, sin_addr) + 4,
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_one("D4salen15", &u, sizeof(u.sin) - 1,
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_one("D5salen16", &u, sizeof(u.sin),
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_one("D6salen64", &u, 64, NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_one("D7host-exact", &u, sizeof(u.sin), NI_NUMERICHOST, 10, 128);
	gni_one("D8host-short", &u, sizeof(u.sin), NI_NUMERICHOST, 9, 128);
	gni_one("D9serv-exact", &u, sizeof(u.sin), NI_NUMERICSERV, 128, 3);
	gni_one("D10serv-short", &u, sizeof(u.sin), NI_NUMERICSERV, 128, 2);
	gni_one("D11both-one", &u, sizeof(u.sin),
	    NI_NUMERICHOST | NI_NUMERICSERV, 1, 1);
	gni_one("D12badflags", &u, sizeof(u.sin), 0x40000000, 128, 128);
	gni_one("D13null-both", &u, sizeof(u.sin), 0, 0, 0);
	gni_one("D14namereqd", &u, sizeof(u.sin), NI_NAMEREQD, 128, 128);
	{
		union gni_sa p53 = u, p0 = u;

		p53.sin.sin_port = htons(53);
		gni_one("D15dgram-53", &p53, sizeof(p53.sin),
		    NI_DGRAM | NI_NUMERICHOST, 128, 128);
		gni_one("D16dgram-53-stream", &p53, sizeof(p53.sin),
		    NI_NUMERICHOST, 128, 128);
		p0.sin.sin_port = 0;
		gni_one("D17port0", &p0, sizeof(p0.sin), NI_NUMERICHOST, 128, 128);
	}

	{
		union gni_sa v6fam_in_v4 = u;

		v6fam_in_v4.sin.sin_family = AF_INET6;
		gni_one("D20v6fam-v4sock", &v6fam_in_v4, sizeof(u.sin),
		    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	}
	{
		union gni_sa v4fam_in_v6;

		memset(&v4fam_in_v6, 0, sizeof(v4fam_in_v6));
		v4fam_in_v6.sin6.sin6_len = sizeof(v4fam_in_v6.sin6);
		v4fam_in_v6.sin6.sin6_family = AF_INET;
		v4fam_in_v6.sin6.sin6_port = htons(80);
		inet_pton(AF_INET6, "::1", &v4fam_in_v6.sin6.sin6_addr);
		gni_one("D21v4fam-v6sock", &v4fam_in_v6, sizeof(v4fam_in_v6.sin6),
		    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	}
	{
		union gni_sa v6;

		memset(&v6, 0, sizeof(v6));
		v6.sin6.sin6_len = sizeof(v6.sin6);
		v6.sin6.sin6_family = AF_INET6;
		v6.sin6.sin6_port = htons(80);
		inet_pton(AF_INET6, "::1", &v6.sin6.sin6_addr);
		gni_one("D22v6-short-salen", &v6, sizeof(v6.sin),
		    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
		gni_one("D23v6-full", &v6, sizeof(v6.sin6),
		    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	}
	{
		union gni_sa l;

		memset(&l, 0, sizeof(l));
		l.sdl.sdl_len = sizeof(l.sdl);
		l.sdl.sdl_family = AF_LINK;
		l.sdl.sdl_nlen = 3;
		memcpy(l.sdl.sdl_data, "lo0", 3);
		l.sdl.sdl_alen = 6;
		gni_one("D24link-numeric", &l, sizeof(l.sdl), NI_NUMERICHOST, 128,
		    128);
		gni_one("D25link-namereqd", &l, sizeof(l.sdl), NI_NAMEREQD, 128,
		    128);
		l.sdl.sdl_nlen = 0;
		l.sdl.sdl_len = offsetof(struct sockaddr_dl, sdl_data);
		gni_one("D26link-min", &l, sizeof(l.sdl), NI_NUMERICHOST, 128,
		    128);
	}
	{
		union gni_sa un;

		memset(&un, 0, sizeof(un));
		un.sun.sun_len = sizeof(un.sun);
		un.sun.sun_family = AF_UNIX;
		strlcpy(un.sun.sun_path, "/tmp/x", sizeof(un.sun.sun_path));
		gni_one("D27unix", &un, sizeof(un.sun), 0, 128, 128);
	}
}

/*
 * E: netgroup parsing.
 */

static void
netgroup_state(void)
{
	char *host = NULL, *user = NULL, *domain = NULL;
	char longname[4096];
	int rc;

	emit("E0file present=%d", access("/etc/netgroup", R_OK) == 0);

	rc = getnetgrent(&host, &user, &domain);
	emit("E1no-set rc=%d host=%s", rc, tok(host));
	endnetgrent();
	endnetgrent();
	emit("E2double-end survived=1");

	setnetgrent("");
	host = user = domain = NULL;
	rc = getnetgrent(&host, &user, &domain);
	emit("E3empty-group rc=%d host=%s", rc, tok(host));
	endnetgrent();

	setnetgrent("no-such-netgroup-c305");
	host = user = domain = NULL;
	rc = getnetgrent(&host, &user, &domain);
	emit("E4miss rc=%d host=%s", rc, tok(host));
	emit("E5innetgr-miss %d",
	    innetgr("no-such-netgroup-c305", "h", "u", "d"));
	endnetgrent();

	emit("E6innetgr-empty %d", innetgr("", "", "", ""));
	emit("E7innetgr-root-ish %d", innetgr("no-such-netgroup-c305", NULL,
	    NULL, NULL));

	memset(longname, 'n', sizeof(longname) - 1);
	longname[sizeof(longname) - 1] = '\0';
	setnetgrent(longname);
	host = user = domain = NULL;
	rc = getnetgrent(&host, &user, &domain);
	emit("E8long rc=%d host_null=%d", rc, host == NULL);
	endnetgrent();

	setnetgrent("a/b.c-d_e");
	host = user = domain = NULL;
	rc = getnetgrent(&host, &user, &domain);
	emit("E9punct rc=%d", rc);
	endnetgrent();
}

/*
 * F: dnsinfo/mdns presence.
 */

static void
dns_presence(void)
{
	sym_one("F0sym", "dns_configuration_copy");
	sym_one("F1sym", "dns_configuration_free");
	sym_one("F2sym", "dns_configuration_notify_key");
	sym_one("F3sym", "mdns_addrinfo");
}

/*
 * G: ifaddrs/if_nameindex edges.
 */

static void
if_edges2(void)
{
	unsigned int idx = if_nametoindex("lo0");
	char name[IF_NAMESIZE];
	char *r;
	struct if_nameindex *a, *b, *e, *f;
	int same = 1, term = 1, n = 0;

	errno = 0;
	r = if_indextoname(idx, name);
	emit("G0lo idx_nonzero=%d ok=%d name_lo=%d errno=%d", idx != 0,
	    r != NULL, r != NULL && strcmp(name, "lo0") == 0, errno);
	emit("G3upper idx=%u", if_nametoindex("LO0"));
	emit("G4trail-space idx=%u", if_nametoindex("lo0 "));
	emit("G5long16 idx=%u", if_nametoindex("0123456789abcdef"));
	emit("G6long17 idx=%u", if_nametoindex("0123456789abcdefg"));

	a = if_nameindex();
	b = if_nameindex();
	if (a != NULL && b != NULL) {
		e = a;
		f = b;
		while ((e->if_index != 0 || e->if_name != NULL) &&
		    (f->if_index != 0 || f->if_name != NULL)) {
			if (e->if_index != f->if_index ||
			    e->if_name == NULL || f->if_name == NULL ||
			    strcmp(e->if_name, f->if_name) != 0)
				same = 0;
			n++;
			e++;
			f++;
		}
		if ((e->if_index != 0 || e->if_name != NULL) ||
		    (f->if_index != 0 || f->if_name != NULL))
			term = 0;
	}
	emit("G7nameindex-repeat same=%d term=%d nonempty=%d", same, term, n > 0);
	if (a != NULL) if_freenameindex(a);
	if (b != NULL) if_freenameindex(b);
}

static void
ifaddrs_edges(void)
{
	struct ifaddrs *ifa = NULL, *p;
	int link_ok = 1, link_data = 1, link_flags = 1, inet4_mask = 1;
	int lo_up = 1, nlink = 0, lo_alen = -1;

	if (getifaddrs(&ifa) != 0) {
		emit("G10ifaddrs fail errno=%d", errno);
		return;
	}
	for (p = ifa; p != NULL; p = p->ifa_next) {
		if (p->ifa_addr != NULL && p->ifa_addr->sa_family == AF_LINK) {
			struct sockaddr_dl *sdl = (struct sockaddr_dl *)p->ifa_addr;

			nlink++;
			if (sdl->sdl_len < offsetof(struct sockaddr_dl, sdl_data) ||
			    sdl->sdl_len < offsetof(struct sockaddr_dl, sdl_data) +
			    sdl->sdl_nlen)
				link_ok = 0;
			if (p->ifa_name != NULL && sdl->sdl_nlen != strlen(p->ifa_name))
				link_ok = 0;
			if (p->ifa_data == NULL) link_data = 0;
			if (strcmp(p->ifa_name, "lo0") == 0) {
				lo_alen = sdl->sdl_alen;
				if ((p->ifa_flags & (IFF_UP | IFF_LOOPBACK)) !=
				    (IFF_UP | IFF_LOOPBACK))
					link_flags = 0;
			}
		}
		if (p->ifa_addr != NULL && p->ifa_addr->sa_family == AF_INET &&
		    p->ifa_netmask != NULL) {
			struct sockaddr_in *m = (struct sockaddr_in *)p->ifa_netmask;
			struct in_addr expect;

			inet_pton(AF_INET, "255.0.0.0", &expect);
			if (strcmp(p->ifa_name, "lo0") == 0 &&
			    m->sin_addr.s_addr != expect.s_addr)
				inet4_mask = 0;
		}

		if (p->ifa_name != NULL && strcmp(p->ifa_name, "lo0") == 0) {
			if ((p->ifa_flags & IFF_UP) == 0) lo_up = 0;
		}
	}
	emit("G11ifaddrs link_ok=%d data=%d flags=%d v4mask=%d up=%d nlink_pos=%d lo_alen=%d",
	    link_ok, link_data, link_flags, inet4_mask, lo_up, nlink > 0, lo_alen);
	freeifaddrs(ifa);
}

static void
ifmaddrs_edges(void)
{
	struct ifmaddrs *a = NULL, *b = NULL, *p;
	int n1 = 0, n2 = 0, fam_ok = 1, name_ok = 1, repeated = 1;

	if (getifmaddrs(&a) != 0) {
		emit("G20ifmaddrs fail errno=%d", errno);
		return;
	}
	if (getifmaddrs(&b) != 0) {
		emit("G21ifmaddrs second fail errno=%d", errno);
		freeifmaddrs(a);
		return;
	}
	for (p = a; p != NULL; p = p->ifma_next) {
		int fam;

		n1++;
		fam = p->ifma_addr != NULL ? p->ifma_addr->sa_family : -1;
		if (fam != AF_LINK && fam != AF_INET && fam != AF_INET6)
			fam_ok = 0;
		if (p->ifma_name == NULL || p->ifma_name->sa_family != AF_LINK)
			name_ok = 0;
	}
	for (p = b; p != NULL; p = p->ifma_next) n2++;
	repeated = n1 == n2;
	emit("G22ifmaddrs nonempty=%d repeat=%d fam=%d name=%d", n1 > 0,
	    repeated, fam_ok, name_ok);
	freeifmaddrs(a);
	freeifmaddrs(b);
}

/*
 * H: ns_* name API corners.
 */

static void
npton_one(const char *label, const char *s)
{
	unsigned char buf[NS_MAXCDNAME];
	char out[NS_MAXDNAME];
	int rc, rc2;

	memset(buf, 0xAA, sizeof(buf));
	errno = 0;
	rc = ns_name_pton(s, buf, sizeof(buf));
	if (rc < 0)
		emit("%s rc=%d errno=%d", label, rc, errno);
	else {
		memset(out, 0, sizeof(out));
		rc2 = ns_name_ntop(buf, out, sizeof(out));
		emit("%s rc=%d nt_rc=%d nt=%s", label, rc, rc2,
		    rc2 >= 0 ? tok(out) : "-");
	}
}

static void
nn_unpack(const char *label, const unsigned char *msg, int msglen, int off,
    int bufsize)
{
	unsigned char buf[300];
	char out[600];
	int rc, rc2;

	memset(buf, 0xAA, sizeof(buf));
	errno = 0;
	rc = ns_name_unpack(msg, msg + msglen, msg + off, buf, bufsize);
	if (rc < 0) {
		emit("%s rc=%d errno=%d", label, rc, errno);
		return;
	}
	memset(out, 0, sizeof(out));
	rc2 = ns_name_ntop(buf, out, sizeof(out));
	emit("%s rc=%d nt_rc=%d nt=%s", label, rc, rc2,
	    rc2 >= 0 ? tok(out) : "-");
}

static void
ns_names(void)
{
	static const unsigned char msg[] = {
		3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e',
		3, 'c', 'o', 'm', 0,
		1, 'a', 0xc0, 0x00,
		0xc0, 0x02, 1, 'a', 0,
		0xc0, 0x20,
		0x40, 0, 0
	};
	unsigned char packbuf[300];
	const unsigned char *dnptrs[8];
	unsigned char name[64];
	int nlen;

	npton_one("H0esc-dot", "a\\.b");
	npton_one("H1dec-A", "\\065");
	npton_one("H2dec-256", "\\256");
	npton_one("H3trail-bs", "a\\");
	npton_one("H4bs-only", "\\");
	npton_one("H5root", ".");
	npton_one("H6empty", "");
	npton_one("H7double-dot", "..");
	npton_one("H8mid-empty", "a..b");
	npton_one("H9dot-lead", ".a");
	npton_one("H10trail-dot", "a.");
	npton_one("H11high", "\\200");
	npton_one("H12hexlike", "a\\x1");
	{
		char lab64[66], lab63[65];

		memset(lab63, 'a', 63);
		lab63[63] = '\0';
		memset(lab64, 'a', 64);
		lab64[64] = '\0';
		npton_one("H13label63", lab63);
		npton_one("H14label64", lab64);
	}

	nn_unpack("H20plain", msg, sizeof(msg), 0, 300);
	nn_unpack("H21plain-exact", msg, sizeof(msg), 0, 16);
	nn_unpack("H22plain-short", msg, sizeof(msg), 0, 15);
	nn_unpack("H23ptr-zero", msg, sizeof(msg), 18, 300);
	nn_unpack("H24ptr-forward", msg, sizeof(msg), 20, 300);
	nn_unpack("H25ptr-mid", msg, sizeof(msg), 28, 300);
	nn_unpack("H26ptr-far", msg, sizeof(msg), 26, 300);
	nn_unpack("H27bad-label", msg, sizeof(msg), 30, 300);
	nn_unpack("H28offset-end", msg, sizeof(msg), sizeof(msg), 300);

	memset(packbuf, 0xAA, sizeof(packbuf));
	dnptrs[0] = packbuf;
	dnptrs[1] = NULL;
	ns_name_pton("www.example.com", name, sizeof(name));
	nlen = ns_name_pack(name, packbuf, sizeof(packbuf), dnptrs, dnptrs + 1);
	emit("H30pack rc=%d len=%d b=%s", nlen, nlen,
	    nlen > 0 ? hex(packbuf, (size_t)nlen) : "-");

	memset(packbuf, 0xAA, sizeof(packbuf));
	dnptrs[0] = NULL;
	ns_name_pton("www.example.com", name, sizeof(name));
	nlen = ns_name_pack(name, packbuf, sizeof(packbuf), dnptrs, dnptrs + 1);
	emit("H31pack-null rc=%d len=%d b=%s", nlen, nlen,
	    nlen > 0 ? hex(packbuf, (size_t)nlen) : "-");

	memset(packbuf, 0xAA, sizeof(packbuf));
	dnptrs[0] = packbuf;
	dnptrs[1] = NULL;
	ns_name_pton("a.b.c", name, sizeof(name));
	nlen = ns_name_pack(name, packbuf, 4, dnptrs, dnptrs + 1);
	emit("H32pack-short rc=%d", nlen);

	memset(packbuf, 0xAA, sizeof(packbuf));
	dnptrs[0] = packbuf;
	dnptrs[1] = NULL;
	ns_name_pton("a.b", name, sizeof(name));
	nlen = ns_name_pack(name, packbuf, sizeof(packbuf), dnptrs, dnptrs + 1);
	{
		const unsigned char *e = packbuf + (nlen > 0 ? nlen : 0);

		ns_name_rollback(packbuf, dnptrs, dnptrs + 1);
		emit("H33rollback end_after_null=%d n0=%d", *e == 0xAA,
		    dnptrs[0] == packbuf + 2);
	}
	memset(packbuf, 0xAA, sizeof(packbuf));
	ns_name_rollback(packbuf, dnptrs, dnptrs);
	emit("H34rollback-empty ok=%d", packbuf[0] == 0xAA);

	{
		char canon[NS_MAXDNAME];

		memset(canon, 0, sizeof(canon));
		errno = 0;
		nlen = ns_makecanon("a.b", canon, sizeof(canon));
		emit("H40canon rc=%d s=%s", nlen, nlen >= 0 ? tok(canon) : "-");
		nlen = ns_makecanon("a.b.", canon, sizeof(canon));
		emit("H41canon-dot rc=%d s=%s", nlen, nlen >= 0 ? tok(canon) : "-");
		nlen = ns_makecanon("", canon, sizeof(canon));
		emit("H42canon-empty rc=%d s=%s", nlen, nlen >= 0 ? tok(canon) : "-");
		nlen = ns_makecanon("a.", canon, 3);
		emit("H43canon-short rc=%d", nlen);
	}
	emit("H50same case=%d", ns_samename("a.b", "A.B"));
	emit("H51same dot=%d", ns_samename("a.b", "a.b."));
	emit("H52same esc=%d", ns_samename("a\\.b", "a\\.b"));
	emit("H53same diff=%d", ns_samename("a.b", "a.c"));

	{
		char ttl[64];
		unsigned long v = 0;
		int rc;

		rc = ns_format_ttl(0, ttl, sizeof(ttl));
		emit("H60ttl-0 rc=%d s=%s", rc, rc > 0 ? tok(ttl) : "-");
		rc = ns_format_ttl(3600, ttl, sizeof(ttl));
		emit("H61ttl-3600 rc=%d s=%s", rc, rc > 0 ? tok(ttl) : "-");
		rc = ns_format_ttl(604800, ttl, sizeof(ttl));
		emit("H62ttl-1w rc=%d s=%s", rc, rc > 0 ? tok(ttl) : "-");
		rc = ns_format_ttl(90061, ttl, sizeof(ttl));
		emit("H63ttl-mix rc=%d s=%s", rc, rc > 0 ? tok(ttl) : "-");
		rc = ns_format_ttl(0x7fffffffUL, ttl, sizeof(ttl));
		emit("H64ttl-max rc=%d s=%s", rc, rc > 0 ? tok(ttl) : "-");
		rc = ns_parse_ttl("1w2d3h4m5s", &v);
		emit("H65parse-mix rc=%d v=%lu", rc, v);
		rc = ns_parse_ttl("0", &v);
		emit("H66parse-0 rc=%d v=%lu", rc, v);
		rc = ns_parse_ttl("1x", &v);
		emit("H67parse-bad rc=%d", rc);
		rc = ns_parse_ttl("-1", &v);
		emit("H68parse-neg rc=%d", rc);
	}

	emit("H70hnok-a %d", res_hnok("a"));
	emit("H71hnok-dot %d", res_hnok("a.b"));
	emit("H72hnok-lead %d", res_hnok("-a"));
	emit("H73hnok-trail %d", res_hnok("a-"));
	emit("H74hnok-empty %d", res_hnok("a..b"));
	emit("H75dnok-at %d", res_dnok("@"));
	emit("H76mailok-at %d", res_mailok("a@b"));
	emit("H77ownok-bs %d", res_ownok("a\\@b"));
}

static void
nopt2_one(const char *label, int n0, int buflen)
{
	u_char buf[600];
	int n;

	memset(buf, 0xAA, sizeof(buf));
	res_init();
	n = res_nopt(&_res, n0, buf, buflen, 0);
	if (n < 0)
		emit("%s n0=%d bl=%d rc=%d errno=%d", label, n0, buflen, n,
		    errno);
	else
		emit("%s n0=%d bl=%d rc=%d tail=%s", label, n0, buflen, n,
		    hex(buf + n0, (size_t)(n - n0)));
}

static void
mkq2_one(const char *label, int opcode, const char *name, int type, int cls,
    int rd)
{
	u_char buf[600];
	int len, saved;

	memset(buf, 0xAA, sizeof(buf));
	res_init();
	saved = _res.options;
	if (rd) _res.options |= RES_RECURSE;
	else _res.options &= ~RES_RECURSE;
	errno = 0;
	len = res_mkquery(opcode, name, cls, type, NULL, 0, NULL, buf,
	    (int)sizeof(buf));
	_res.options = saved;
	if (len < 0) {
		emit("%s len=%d errno=%d", label, len, errno);
		return;
	}
	buf[0] = buf[1] = 0;
	emit("%s len=%d b=%s", label, len,
	    hex(buf, (size_t)len > 40 ? 40 : (size_t)len));
}

static void
ns_more(void)
{
	int qlen;

	res_init();
	qlen = res_mkquery(ns_o_query, "example.com", ns_c_in, ns_t_a, NULL, 0,
	    NULL, (u_char *)0, 0);
	nopt2_one("H80opt-exact", 29, 40);
	nopt2_one("H81opt-short1", 29, 39);
	nopt2_one("H82opt-zero", 0, 11);
	nopt2_one("H83opt-n0-max", 599, 600);

	mkq2_one("H90iq", ns_o_iquery, "example.com", ns_t_a, ns_c_in, 1);
	mkq2_one("H91notify", ns_o_notify, "example.com", ns_t_soa, ns_c_in, 1);
	mkq2_one("H92update", ns_o_update, "example.com", ns_t_a, ns_c_in, 1);
	mkq2_one("H93chaos", ns_o_query, "version.bind", ns_t_txt, ns_c_chaos, 1);
	mkq2_one("H94root", ns_o_query, "", ns_t_ns, ns_c_in, 0);
	mkq2_one("H95rd-off", ns_o_query, "example.com", ns_t_a, ns_c_in, 0);
	(void)qlen;
}

/*
 * I: uuid leftovers and rhosts presence.
 */

static void
uuid_more2(void)
{
	uuid_t a, b;
	uuid_string_t s;
	int rc;

	memset(a, 0xAA, sizeof(a));
	rc = uuid_parse("{01000000-0000-0000-0000-000000000000}", a);
	emit("I0braces rc=%d", rc);
	memset(a, 0xAA, sizeof(a));
	rc = uuid_parse("01000000-0000-0000-0000-000000000000x", a);
	emit("I1trailing rc=%d", rc);
	memset(a, 0xAA, sizeof(a));
	rc = uuid_parse("01000000000000000000000000000000", a);
	emit("I2nohyphen rc=%d", rc);
	memset(a, 0xAA, sizeof(a));
	rc = uuid_parse("01000000-0000-0000-0000-00000000000", a);
	emit("I3short rc=%d", rc);
	memset(a, 0xAA, sizeof(a));
	rc = uuid_parse("01000000-0000-0000-0000-0000000000000", a);
	emit("I4long rc=%d", rc);
	memset(a, 0xAA, sizeof(a));
	rc = uuid_parse("01000000-0000-0000-0000-00000000000g", a);
	emit("I5nonhex rc=%d", rc);
	memset(a, 0xAA, sizeof(a));
	rc = uuid_parse("01000000-0000-0000-0000-0000000000-0", a);
	emit("I6hyphen rc=%d", rc);

	uuid_generate(a);
	uuid_generate(b);
	uuid_unparse_lower(a, s);
	emit("I10gen version=%c rfc-variant=%d differ=%d nonnull=%d", s[14],
	    s[19] == '8' || s[19] == '9' || s[19] == 'a' || s[19] == 'b',
	    memcmp(a, b, sizeof(a)) != 0, !uuid_is_null(a));
	uuid_generate_random(a);
	uuid_unparse_lower(a, s);
	emit("I11gen-random version=%c rfc-variant=%d", s[14],
	    s[19] == '8' || s[19] == '9' || s[19] == 'a' || s[19] == 'b');
	uuid_generate_time(a);
	uuid_unparse_lower(a, s);
	emit("I12gen-time version=%c rfc-variant=%d", s[14],
	    s[19] == '8' || s[19] == '9' || s[19] == 'a' || s[19] == 'b');

	uuid_clear(a);
	uuid_clear(b);
	emit("I20cmp-eq %d", uuid_compare(a, b));
	memset(b, 0xff, sizeof(b));
	emit("I21cmp-nil-ff sign=%d", uuid_compare(a, b) < 0 ? -1 :
	    uuid_compare(a, b) > 0 ? 1 : 0);
}

static void
rhosts_presence(void)
{
	sym_one("I30sym", "ruserok");
	sym_one("I31sym", "rresvport");
	sym_one("I32sym", "iruserok");
	sym_one("I33sym", "hosts_ctl");
	sym_one("I34sym", "request_init");
	sym_one("I35sym", "request_set");
	sym_one("I36sym", "hostfile_read");
}

/*
 * Comparison.
 */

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

	if (want('A')) fork_run("A", lookup_paths);
	if (want('B')) fork_run("B", iter_interleave);
	if (want('B')) fork_run("B1", netdb_iter_more);
	if (want('B')) fork_run("B2", netdb_r_errno);
	if (want('C')) fork_run("C", gai_hints);
	if (want('D')) fork_run("D", gni_corners);
	if (want('E')) fork_run("E", netgroup_state);
	if (want('F')) fork_run("F", dns_presence);
	if (want('G')) fork_run("G", if_edges2);
	if (want('G')) fork_run("G1", ifaddrs_edges);
	if (want('G')) fork_run("G2", ifmaddrs_edges);
	if (want('H')) fork_run("H", ns_names);
	if (want('H')) fork_run("H8", ns_more);
	if (want('I')) fork_run("I", uuid_more2);
	if (want('I')) fork_run("I3", rhosts_presence);

	if (golden == NULL) {
		for (i = 0; i < nlines; i++) printf("%s\n", lines[i]);
		return 0;
	}

	{
		FILE *f = fopen(golden, "r");
		char *line = NULL;
		size_t cap = 0, n = 0;
		int bad = 0;
		char ids[512] = "";

		if (f == NULL) {
			fprintf(stderr, "C305: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C305-CHECK FAIL extra golden line %zu\n", n + 1);
				strlcat(ids, bad ? ",extra" : "extra", sizeof(ids));
				bad++;
				break;
			}
			if (strcmp(line, lines[n]) != 0) {
				char id[48];
				size_t k = 0;

				while (line[k] != '\0' && line[k] != ' ' && k + 1 < sizeof(id)) {
					id[k] = line[k];
					k++;
				}
				id[k] = '\0';
				if (bad < 20)
					fprintf(stderr, "C305-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				if (strlen(ids) + strlen(id) + 2 < sizeof(ids)) {
					if (ids[0] != '\0') strlcat(ids, ",", sizeof(ids));
					strlcat(ids, id, sizeof(ids));
				}
				bad++;
			}
			n++;
		}
		free(line);
		fclose(f);
		if (bad == 0 && n != nlines) {
			fprintf(stderr, "C305-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			strlcat(ids, bad ? ",count" : "count", sizeof(ids));
			bad = 1;
		}
		if (bad) {
			printf("C305-CHECK FAIL n=%d ids=%s\n", bad, ids);
			return 1;
		}
		printf("C305-CHECK PASS %zu\n", n);
	}
	return 0;
}
