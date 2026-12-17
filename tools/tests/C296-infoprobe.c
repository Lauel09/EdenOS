/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C296: libsystem_info breadth 19 parity probe.
 *
 * Successor of C281.  New families, all host-pinned:
 *   A  getaddrinfo EAI_* error matrix (bad family/socktype/protocol/flags,
 *      AI_NUMERICHOST/AI_NUMERICSERV misses, service clashes) and a few
 *      getnameinfo EAI_* entries.
 *   B  netdb _r variants: which are exported, getgrgid_r/getpwnam_r edges.
 *   C  getpwent/getgrent iteration invariants: repeat, endpwent restart,
 *      setpwent reset, getpwuid interleave, root and self round trips,
 *      unknown and empty names.
 *   D  getgrouplist capacity matrix.
 *   E  user_from_uid/group_from_gid caches: known, unknown, nouser forms,
 *      stability across calls and after an iterator walk.
 *   F  if_nameindex invariant: repeatable, ascending, round trip.
 *   G  inet_* conversion edges: pton/ntop for v4/v6, short buffers, bad
 *      families, aton/addr/network legacy forms, makeaddr/lnaof/netof,
 *      inet_neta, inet_net_pton/ntop.
 *   H  hstrerror full range and herror output forms.
 *   I  dn_expand: truncated names, bad label types, pointer loops, forward
 *      and out-of-range pointers, exact/short buffers, 255/256-byte names.
 *   J  resolver: res_mkquery encodings under RES_* option changes,
 *      res_nopt EDNS0 append and room edges, ns_initparse/ns_skiprr/
 *      ns_parserr on a crafted response and malformed variants.
 *   K  netdb files: hosts, services and protocols lookups and misses.
 *   L  ether_* error paths: invalid strings, ether_line forms, ethers miss.
 *   M  uuid parsing edges: valid/upper/nil, braces, length, misplaced
 *      hyphen, non-hex, unparse lower/upper, compare, null, clear/copy.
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
		fprintf(stderr, "C296: out of memory\n");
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

static int
alist(char **l)
{
	int n = 0;

	if (l == NULL) return -1;
	while (l[n] != NULL) n++;
	return n;
}

/*
 * A: getaddrinfo EAI_* error matrix and getnameinfo EAI_* entries.
 */

static void
gai_err(const char *label, const char *node, const char *serv, int family,
    int socktype, int protocol, int flags)
{
	struct addrinfo hints, *res = NULL;
	int rc, n = -1;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = protocol;
	hints.ai_flags = flags;
	rc = getaddrinfo(node, serv, &hints, &res);
	if (rc == 0) {
		struct addrinfo *p;

		n = 0;
		for (p = res; p != NULL && n < 8; p = p->ai_next) n++;
	}
	emit("%s rc=%d n=%d", label, rc, n);
	if (res != NULL) freeaddrinfo(res);
}

static void
gni_err(const char *label, const struct sockaddr *sa, socklen_t salen,
    int flags, int hlen, int slen)
{
	char host[128], serv[128];
	int rc;

	memset(host, 0xAA, sizeof(host));
	memset(serv, 0xAA, sizeof(serv));
	errno = 0;
	rc = getnameinfo(sa, salen, hlen ? host : NULL, (socklen_t)hlen,
	    slen ? serv : NULL, (socklen_t)slen, flags);
	emit("%s rc=%d host=%s serv=%s", label, rc,
	    rc == 0 && hlen ? tok(host) : "-", rc == 0 && slen ? tok(serv) : "-");
}

static void
gai_errors(void)
{
	struct sockaddr_in sin;
	struct sockaddr_un sun;

	gai_err("A0badfam", "127.0.0.1", "80", 12345, 0, 0, 0);
	gai_err("A1badsocktype", "127.0.0.1", "80", AF_INET, 12345, 0, 0);
	gai_err("A2badproto", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 12345, 0);
	gai_err("A3numhost-name", "localhost", "80", AF_INET, 0, 0, AI_NUMERICHOST);
	gai_err("A4numhost-num", "127.0.0.1", "80", AF_INET, 0, 0, AI_NUMERICHOST);
	gai_err("A5numserv-name", "127.0.0.1", "http", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICSERV);
	gai_err("A6numserv-num", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICSERV);
	gai_err("A7badsvc", "127.0.0.1", "no-such-service-c289", AF_INET,
	    SOCK_STREAM, 0, 0);
	gai_err("A8svc-overflow", "127.0.0.1", "65536", AF_INET, SOCK_STREAM, 0, 0);
	gai_err("A9svc-neg", "127.0.0.1", "-1", AF_INET, SOCK_STREAM, 0, 0);
	gai_err("A10svc-empty", "127.0.0.1", "", AF_INET, SOCK_STREAM, 0, 0);
	gai_err("A11raw-ssh", "127.0.0.1", "ssh", AF_INET, SOCK_RAW, 0, 0);
	gai_err("A12stream-udp", "127.0.0.1", "80", AF_INET, SOCK_STREAM,
	    IPPROTO_UDP, 0);
	gai_err("A13bad-node", "1.2.3.4.5", "80", AF_INET, SOCK_STREAM, 0, 0);
	gai_err("A14empty-node", "", "80", AF_INET, SOCK_STREAM, 0, 0);
	gai_err("A15null-node", NULL, "80", AF_INET, SOCK_STREAM, 0, 0);
	gai_err("A16v6-node-v4fam", "::1", "80", AF_INET, SOCK_STREAM, 0, 0);
	gai_err("A17canon-num", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_CANONNAME);
	gai_err("A18bad-flag", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    0x40000000);
	gai_err("A19v6-numhost", "::1", "80", AF_INET6, 0, 0, AI_NUMERICHOST);
	gai_err("A20pass-numhost", NULL, "80", AF_INET, 0, 0,
	    AI_PASSIVE | AI_NUMERICHOST);
	gai_err("A21proto-icmp", "127.0.0.1", "80", AF_INET, 0, IPPROTO_ICMP, 0);
	gai_err("A22fam-unix", "127.0.0.1", "80", AF_UNIX, 0, 0, 0);
	gai_err("A23serv0", "127.0.0.1", "0", AF_INET, 0, 0, 0);

	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_port = htons(80);
	inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);
	gni_err("N0badfam", (struct sockaddr *)&sin, sizeof(sin),
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	{
		struct sockaddr_in bad = sin;

		bad.sin_family = 200;
		gni_err("N1fam200", (struct sockaddr *)&bad, sizeof(bad),
		    NI_NUMERICHOST, 128, 128);
	}
	gni_err("N2salen0", (struct sockaddr *)&sin, 0, NI_NUMERICHOST, 128, 128);
	gni_err("N3host-short", (struct sockaddr *)&sin, sizeof(sin),
	    NI_NUMERICHOST | NI_NUMERICSERV, 1, 128);
	gni_err("N4serv-short", (struct sockaddr *)&sin, sizeof(sin),
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 1);
	gni_err("N5bad-flag", (struct sockaddr *)&sin, sizeof(sin), 0x40000000,
	    128, 128);
	gni_err("N6namereqd", (struct sockaddr *)&sin, sizeof(sin),
	    NI_NAMEREQD | NI_NUMERICSERV, 128, 128);
	memset(&sun, 0, sizeof(sun));
	sun.sun_family = AF_UNIX;
	strlcpy(sun.sun_path, "/tmp/x", sizeof(sun.sun_path));
	gni_err("N7unix", (struct sockaddr *)&sun, sizeof(sun), 0, 128, 128);
}

/*
 * B: netdb _r variants exported, getgrgid_r/getpwnam_r edges.
 */

static void
sym_one(const char *label, const char *name)
{
	void *p;

	dlerror();
	p = dlsym(RTLD_DEFAULT, name);
	emit("%s %s=%d", label, name, p != NULL);
}

static void
grgid_r_one(const char *label, gid_t g, size_t sz)
{
	struct group gr, *out = NULL;
	char buf[1024];
	int rc;

	memset(&gr, 0xAA, sizeof(gr));
	memset(buf, 0xAA, sz < sizeof(buf) ? sz : sizeof(buf));
	out = (struct group *)0x1;
	errno = 0;
	rc = getgrgid_r(g, &gr, buf, sz, &out);
	emit("%s g=%u sz=%zu rc=%d out=%d errno=%d", label, (unsigned)g, sz, rc,
	    out != NULL, errno);
}

static void
pwnam_r_one(const char *label, const char *name, size_t sz)
{
	struct passwd pw, *out = NULL;
	char buf[1024];
	int rc;

	memset(&pw, 0xAA, sizeof(pw));
	memset(buf, 0xAA, sz < sizeof(buf) ? sz : sizeof(buf));
	out = (struct passwd *)0x1;
	errno = 0;
	rc = getpwnam_r(name, &pw, buf, sz, &out);
	emit("%s sz=%zu rc=%d out=%d errno=%d", label, sz, rc, out != NULL, errno);
}

static void
netdb_r_variants(void)
{
	sym_one("B0sym", "gethostent_r");
	sym_one("B1sym", "getnetent_r");
	sym_one("B2sym", "getprotoent_r");
	sym_one("B3sym", "getservent_r");
	sym_one("B4sym", "getpwent_r");
	sym_one("B5sym", "getgrent_r");
	sym_one("B6sym", "ether_aton_r");
	sym_one("B7sym", "ether_ntoa_r");

	grgid_r_one("B10grgid-r-ok", 0, 1024);
	grgid_r_one("B11grgid-r-short", 0, 1);
	grgid_r_one("B12grgid-r-zero", 0, 0);
	grgid_r_one("B13grgid-r-unknown", 4000000000u, 1024);
	grgid_r_one("B14grgid-r-64", 0, 64);

	pwnam_r_one("B20pwnam-r-root", "root", 1024);
	pwnam_r_one("B21pwnam-r-short", "root", 1);
	pwnam_r_one("B22pwnam-r-zero", "root", 0);
	pwnam_r_one("B23pwnam-r-unknown", "no-such-user-c289", 1024);
	pwnam_r_one("B24pwnam-r-empty", "", 1024);
}

/*
 * C: getpwent/getgrent iteration invariants.
 */

static void
pw_iter(void)
{
	struct passwd *p;
	uid_t u2, ux, s1, s2, first_after;
	unsigned long h1 = 0, h2 = 0;
	int n1 = 0, n2 = 0;

	setpwent();
	while ((p = getpwent()) != NULL && n1 < 100000) {
		h1 = fnv(h1, p->pw_name);
		n1++;
	}
	endpwent();
	setpwent();
	while ((p = getpwent()) != NULL && n2 < 100000) {
		h2 = fnv(h2, p->pw_name);
		n2++;
	}
	endpwent();
	emit("C0pwent-repeat n_eq=%d h_eq=%d nonempty=%d", n1 == n2,
	    n1 == n2 && h1 == h2, n1 > 0);

	p = getpwent();
	first_after = p != NULL ? p->pw_uid : (uid_t)-12345;
	endpwent();
	setpwent();
	p = getpwent();
	emit("C1pwent-after-end eq=%d", p != NULL && p->pw_uid == first_after);
	endpwent();

	setpwent();
	p = getpwent();
	s1 = p != NULL ? p->pw_uid : (uid_t)-12345;
	setpwent();
	p = getpwent();
	s2 = p != NULL ? p->pw_uid : (uid_t)-12345;
	endpwent();
	emit("C2pwent-setpwent-reset same=%d", s1 == s2);

	setpwent();
	p = getpwent();
	p = getpwent();
	u2 = p != NULL ? p->pw_uid : 0;
	endpwent();
	setpwent();
	getpwent();
	getpwuid(0);
	p = getpwent();
	ux = p != NULL ? p->pw_uid : 0;
	endpwent();
	emit("C3pwent-getpwuid-interleave same=%d", u2 == ux);

	{
		struct passwd *pw = getpwuid(0);
		struct passwd *rt = pw != NULL ? getpwnam(pw->pw_name) : NULL;

		emit("C4pwuid0 ok=%d uid=%u roundtrip=%d", pw != NULL,
		    pw != NULL ? (unsigned)pw->pw_uid : 0,
		    rt != NULL && rt->pw_uid == 0);
	}
	{
		struct passwd *pw = getpwuid(getuid());

		emit("C5pwuid-self ok=%d uid_eq=%d", pw != NULL,
		    pw != NULL && pw->pw_uid == getuid());
	}
	{
		struct group *gr = getgrgid(0);
		struct group *rt = gr != NULL ? getgrnam(gr->gr_name) : NULL;

		emit("C6grgid0 ok=%d gid=%u roundtrip=%d", gr != NULL,
		    gr != NULL ? (unsigned)gr->gr_gid : 0,
		    rt != NULL && rt->gr_gid == 0);
	}
	{
		struct group *gr = getgrgid(getgid());

		emit("C7grgid-self ok=%d gid_eq=%d", gr != NULL,
		    gr != NULL && gr->gr_gid == getgid());
	}
	{
		struct passwd *pw;
		char longname[301];

		errno = 0;
		pw = getpwnam("no-such-user-c289");
		emit("C8pwnam-unknown null=%d errno=%d", pw == NULL, errno);
		errno = 0;
		pw = getpwnam("");
		emit("C9pwnam-empty null=%d errno=%d", pw == NULL, errno);
		memset(longname, 'x', sizeof(longname) - 1);
		longname[sizeof(longname) - 1] = '\0';
		pw = getpwnam(longname);
		emit("C10pwnam-long null=%d", pw == NULL);
		pw = getpwuid(4000000000u);
		emit("C11pwuid-unknown null=%d", pw == NULL);
	}
	{
		struct group *gr;

		gr = getgrnam("no-such-group-c289");
		emit("C12grnam-unknown null=%d", gr == NULL);
		gr = getgrgid(4000000000u);
		emit("C13grgid-unknown null=%d", gr == NULL);
	}
}

static void
gr_iter(void)
{
	struct group *g;
	gid_t g2, gx, s1, s2, first_after;
	unsigned long h1 = 0, h2 = 0;
	int n1 = 0, n2 = 0;

	setgrent();
	while ((g = getgrent()) != NULL && n1 < 100000) {
		h1 = fnv(h1, g->gr_name);
		n1++;
	}
	endgrent();
	setgrent();
	while ((g = getgrent()) != NULL && n2 < 100000) {
		h2 = fnv(h2, g->gr_name);
		n2++;
	}
	endgrent();
	emit("C20grent-repeat n_eq=%d h_eq=%d nonempty=%d", n1 == n2,
	    n1 == n2 && h1 == h2, n1 > 0);

	g = getgrent();
	first_after = g != NULL ? g->gr_gid : (gid_t)-12345;
	endgrent();
	setgrent();
	g = getgrent();
	emit("C21grent-after-end eq=%d", g != NULL && g->gr_gid == first_after);
	endgrent();

	setgrent();
	g = getgrent();
	s1 = g != NULL ? g->gr_gid : (gid_t)-12345;
	setgrent();
	g = getgrent();
	s2 = g != NULL ? g->gr_gid : (gid_t)-12345;
	endgrent();
	emit("C22grent-setgrent-reset same=%d", s1 == s2);

	setgrent();
	g = getgrent();
	g = getgrent();
	g2 = g != NULL ? g->gr_gid : 0;
	endgrent();
	setgrent();
	getgrent();
	getgrgid(0);
	g = getgrent();
	gx = g != NULL ? g->gr_gid : 0;
	endgrent();
	emit("C23grent-getgrgid-interleave same=%d", g2 == gx);
}

/*
 * D: getgrouplist capacity matrix.
 */

static void
grouplist_one(const char *label, const char *user, int basegid, int cap)
{
	int buf[64], n = cap, rc, i, has = 0;

	for (i = 0; i < 64; i++) buf[i] = -12345;
	rc = getgrouplist(user, basegid, buf, &n);
	for (i = 0; i < n && i < 64; i++)
		if (buf[i] == basegid) has = 1;
	emit("%s rc=%d npos=%d first=%d hasbase=%d", label, rc, n > 0,
	    (rc == 0 && n > 0) ? buf[0] : -99999, has);
}

static void
groups_matrix(void)
{
	grouplist_one("D0root-64", "root", 0, 64);
	grouplist_one("D1root-1", "root", 0, 1);
	grouplist_one("D2root-0", "root", 0, 0);
	grouplist_one("D3nobody-64", "nobody", -2, 64);
	grouplist_one("D4unknown-64", "no-such-user-c289", 0, 64);
	grouplist_one("D5root-base20", "root", 20, 64);

}

/*
 * E: user_from_uid/group_from_gid caches.
 */

static void
ufu_one(const char *label, uid_t u, int nu)
{
	const char *a = user_from_uid(u, nu);
	const char *b = user_from_uid(u, nu);
	char ac[128] = "-";

	if (a != NULL) snprintf(ac, sizeof(ac), "%s", a);
	emit("%s u=%u nu=%d s=%s rep=%d", label, (unsigned)u, nu, tok(ac),
	    a != NULL && b != NULL && strcmp(a, b) == 0);
}

static void
gfg_one(const char *label, gid_t g, int nu)
{
	const char *a = group_from_gid(g, nu);
	const char *b = group_from_gid(g, nu);
	char ac[128] = "-";

	if (a != NULL) snprintf(ac, sizeof(ac), "%s", a);
	emit("%s g=%u nu=%d s=%s rep=%d", label, (unsigned)g, nu, tok(ac),
	    a != NULL && b != NULL && strcmp(a, b) == 0);
}

static void
id_cache_stability(void)
{
	const char *a, *g;
	char acopy[128] = "-", gcopy[128] = "-";
	struct passwd *p;
	struct group *gr;
	uid_t other = (uid_t)-1;
	gid_t otherg = (gid_t)-1;
	int stable;

	a = user_from_uid(0, 0);
	if (a != NULL) snprintf(acopy, sizeof(acopy), "%s", a);
	setpwent();
	while ((p = getpwent()) != NULL) {
		if (p->pw_uid != 0) {
			other = p->pw_uid;
			break;
		}
	}
	endpwent();
	if (other != (uid_t)-1) (void)getpwuid(other);
	stable = a != NULL && strcmp(acopy, "-") != 0 && strcmp(a, acopy) == 0;
	emit("E30cache-pw other=%d stable=%d", other != (uid_t)-1, stable);

	g = group_from_gid(0, 0);
	if (g != NULL) snprintf(gcopy, sizeof(gcopy), "%s", g);
	setgrent();
	while ((gr = getgrent()) != NULL) {
		if (gr->gr_gid != 0) {
			otherg = gr->gr_gid;
			break;
		}
	}
	endgrent();
	if (otherg != (gid_t)-1) (void)getgrgid(otherg);
	stable = g != NULL && strcmp(gcopy, "-") != 0 && strcmp(g, gcopy) == 0;
	emit("E31cache-gr other=%d stable=%d", otherg != (gid_t)-1, stable);
}

static void
id_caches(void)
{
	ufu_one("E0root", 0, 0);
	ufu_one("E1root-nouser", 0, 1);
	{
		struct passwd *pw = getpwuid(getuid());
		const char *a = user_from_uid(getuid(), 0);
		emit("E2self ok=%d eq=%d", pw != NULL, a != NULL && pw != NULL && strcmp(a, pw->pw_name) == 0);
	}
	ufu_one("E3unknown", 4000000000u, 0);
	ufu_one("E4unknown-nouser", 4000000000u, 1);
	ufu_one("E5max", (uid_t)-1, 0);
	ufu_one("E6max-nouser", (uid_t)-1, 1);

	gfg_one("E10root", 0, 0);
	gfg_one("E11root-nogroup", 0, 1);
	{
		struct group *gr = getgrgid(getgid());
		const char *a = group_from_gid(getgid(), 0);
		emit("E12self ok=%d eq=%d", gr != NULL, a != NULL && gr != NULL && strcmp(a, gr->gr_name) == 0);
	}
	gfg_one("E13unknown", 4000000000u, 0);
	gfg_one("E14unknown-nogroup", 4000000000u, 1);

	setpwent();
	while (getpwent() != NULL) ;
	endpwent();
	{
		const char *c = user_from_uid(0, 0);
		struct passwd *pw = getpwuid(0);

		emit("E20cache-after-iter eq=%d",
		    c != NULL && pw != NULL && strcmp(c, pw->pw_name) == 0);
	}
	id_cache_stability();
}

/*
 * F: if_nameindex invariants.
 */

static void
if_invariants(void)
{
	struct if_nameindex *a = if_nameindex(), *b, *e, *f;
	char name[IF_NAMESIZE + 1];
	int nonempty = 0, asc = 1, round = 1, same = 1;
	unsigned int prev = 0;

	if (a == NULL) {
		emit("F0nameindex null=1");
		return;
	}
	b = if_nameindex();
	for (e = a; e->if_index != 0 && e->if_name != NULL; e++) {
		nonempty = 1;
		if (prev != 0 && e->if_index <= prev) asc = 0;
		prev = e->if_index;
		if (if_nametoindex(e->if_name) != e->if_index) round = 0;
		if (if_indextoname(e->if_index, name) == NULL ||
		    strcmp(name, e->if_name) != 0) round = 0;
	}
	if (b == NULL) {
		same = 0;
	} else {
		e = a;
		f = b;
		while ((e->if_index != 0 || e->if_name != NULL) &&
		    (f->if_index != 0 || f->if_name != NULL)) {
			if (e->if_index != f->if_index || e->if_name == NULL ||
			    f->if_name == NULL ||
			    strcmp(e->if_name, f->if_name) != 0) same = 0;
			e++;
			f++;
		}
		if ((e->if_index != 0 || e->if_name != NULL) ||
		    (f->if_index != 0 || f->if_name != NULL)) same = 0;
	}
	emit("F0nameindex nonempty=%d asc=%d roundtrip=%d repeat=%d",
	    nonempty, asc, round, same);
	if_freenameindex(a);
	if (b != NULL) if_freenameindex(b);
}

/*
 * G: inet_* conversion edges.
 */

static void
pton4(const char *label, const char *s)
{
	struct in_addr a;
	int rc;

	memset(&a, 0xAA, sizeof(a));
	errno = 0;
	rc = inet_pton(AF_INET, s, &a);
	emit("%s s=%s rc=%d a=%s errno=%d", label, tok(s), rc,
	    rc == 1 ? hex(&a, 4) : "-", errno);
}

static void
pton6(const char *label, const char *s)
{
	struct in6_addr a;
	int rc;

	memset(&a, 0xAA, sizeof(a));
	errno = 0;
	rc = inet_pton(AF_INET6, s, &a);
	emit("%s s=%s rc=%d a=%s errno=%d", label, tok(s), rc,
	    rc == 1 ? hex(&a, 16) : "-", errno);
}

static void
pton_bad(const char *label, int af)
{
	unsigned char a[16];
	int rc;

	memset(a, 0xAA, sizeof(a));
	errno = 0;
	rc = inet_pton(af, "1.2.3.4", a);
	emit("%s af=%d rc=%d errno=%d", label, af, rc, errno);
}

static void
ntop4(const char *label, uint32_t v, size_t sz)
{
	struct in_addr a;
	char buf[64];
	const char *r;

	a.s_addr = htonl(v);
	memset(buf, 'X', sizeof(buf));
	errno = 0;
	r = inet_ntop(AF_INET, &a, buf, sz);
	emit("%s sz=%zu rc=%d s=%s errno=%d", label, sz, r != NULL,
	    r != NULL ? tok(buf) : "-", errno);
}

static void
ntop6(const char *label, const char *s, size_t sz)
{
	struct in6_addr a;
	char buf[128];
	const char *r;

	inet_pton(AF_INET6, s, &a);
	memset(buf, 'X', sizeof(buf));
	errno = 0;
	r = inet_ntop(AF_INET6, &a, buf, sz);
	emit("%s sz=%zu rc=%d s=%s errno=%d", label, sz, r != NULL,
	    r != NULL ? tok(buf) : "-", errno);
}

static void
ntop_bad(const char *label, int af)
{
	struct in_addr a;
	char buf[64];

	memset(&a, 0, sizeof(a));
	errno = 0;
	emit("%s af=%d rc=%d errno=%d", label, af,
	    inet_ntop(af, &a, buf, sizeof(buf)) != NULL, errno);
}

static void
aton_one(const char *label, const char *s)
{
	struct in_addr a;
	int rc;

	memset(&a, 0xAA, sizeof(a));
	errno = 0;
	rc = inet_aton(s, &a);
	emit("%s s=%s rc=%d a=%s errno=%d", label, tok(s), rc,
	    rc ? hex(&a, 4) : "-", errno);
}

static void
addr_one(const char *label, const char *s)
{
	in_addr_t v;

	errno = 0;
	v = inet_addr(s);
	emit("%s s=%s v=0x%08x none=%d errno=%d", label, tok(s),
	    (unsigned)v, v == INADDR_NONE, errno);
}

static void
network_one(const char *label, const char *s)
{
	in_addr_t v;

	errno = 0;
	v = inet_network(s);
	emit("%s s=%s v=0x%08x errno=%d", label, tok(s), (unsigned)v, errno);
}

static void
mkn_one(const char *label, uint32_t net, uint32_t host)
{
	struct in_addr a = inet_makeaddr(net, host);

	emit("%s addr=%s lnaof=0x%x netof=0x%x", label, inet_ntoa(a),
	    (unsigned)inet_lnaof(a), (unsigned)inet_netof(a));
}

static void
neta_one(const char *label, uint32_t v, size_t sz)
{
	char buf[64];
	const char *r;

	memset(buf, 'X', sizeof(buf));
	errno = 0;
	r = inet_neta(v, buf, sz);
	emit("%s sz=%zu rc=%d s=%s errno=%d", label, sz, r != NULL,
	    r != NULL ? tok(buf) : "-", errno);
}

static void
netpt_one(const char *label, int af, const char *s, size_t sz)
{
	unsigned char buf[32];
	int rc;

	memset(buf, 0xAA, sizeof(buf));
	errno = 0;
	rc = inet_net_pton(af, s, buf, sz);
	emit("%s s=%s rc=%d b=%s errno=%d", label, tok(s), rc,
	    rc > 0 ? hex(buf, (size_t)(rc + 7) / 8) : "-", errno);
}

static void
netnt_one(const char *label, int af, const void *src, int bits, size_t sz)
{
	char buf[64];
	const char *r;

	memset(buf, 'X', sizeof(buf));
	errno = 0;
	r = inet_net_ntop(af, src, bits, buf, sz);
	emit("%s bits=%d sz=%zu rc=%d s=%s errno=%d", label, bits, sz,
	    r != NULL, r != NULL ? tok(buf) : "-", errno);
}

static void
inet_edges(void)
{
	struct in_addr a4;
	struct in6_addr a6;

	pton4("G0p4-zero", "0.0.0.0");
	pton4("G1p4-max", "255.255.255.255");
	pton4("G2p4-five", "1.2.3.4.5");
	pton4("G3p4-three", "1.2.3");
	pton4("G4p4-lead0", "01.2.3.4");
	pton4("G5p4-tail0", "1.2.3.04");
	pton4("G6p4-256", "1.2.3.256");
	pton4("G7p4-neg", "1.2.3.-1");
	pton4("G8p4-space", " 1.2.3.4");
	pton4("G9p4-trailspace", "1.2.3.4 ");
	pton4("G10p4-hex", "0x7f.0.0.1");
	pton4("G11p4-short", "127.1");
	pton4("G12p4-empty", "");
	pton4("G13p4-plus", "+1.2.3.4");
	pton4("G14p4-4digit", "1000.2.3.4");

	pton6("G20p6-any", "::");
	pton6("G21p6-lo", "::1");
	pton6("G22p6-front", "1::");
	pton6("G23p6-mapped", "::ffff:1.2.3.4");
	pton6("G24p6-full", "1:2:3:4:5:6:7:8");
	pton6("G25p6-nine", "1:2:3:4:5:6:7:8:9");
	pton6("G26p6-double", "1::2::3");
	pton6("G27p6-triple", ":::");
	pton6("G28p6-scope", "::1%lo0");
	pton6("G29p6-trail", "::1x");
	pton6("G30p6-upper", "ABCD::EF");
	pton6("G31p6-badv4", "::ffff:1.2.3.04.5");
	pton6("G32p6-5digit", "12345::");
	pton6("G33p6-empty", "");

	pton_bad("G40p-badfam", 12345);
	pton_bad("G41p-unix", AF_UNIX);

	ntop4("G50n4-lo", 0x7f000001, 64);
	ntop4("G51n4-exact", 0x7f000001, 10);
	ntop4("G52n4-short", 0x7f000001, 9);
	ntop4("G53n4-zero", 0, 64);
	ntop6("G55n6-lo", "::1", 64);
	ntop6("G56n6-exact", "::1", 4);
	ntop6("G57n6-short", "::1", 3);
	ntop6("G58n6-mapped", "::ffff:1.2.3.4", 64);
	ntop_bad("G60n-badfam", 12345);
	ntop_bad("G61n-unix", AF_UNIX);

	aton_one("G70a-dot", "1.2.3.4");
	aton_one("G71a-short", "127.1");
	aton_one("G72a-hex", "0x7f.1");
	aton_one("G73a-five", "1.2.3.4.5");
	aton_one("G74a-space", " 1.2.3.4");
	aton_one("G75a-256", "1.2.3.256");
	aton_one("G76a-empty", "");
	aton_one("G77a-hexmax", "0xffffffff");
	aton_one("G78a-dec-max", "4294967295");
	aton_one("G79a-dec-over", "4294967296");
	aton_one("G80a-oct", "0377.0.0.1");

	addr_one("G85addr-dot", "1.2.3.4");
	addr_one("G86addr-short", "127.1");
	addr_one("G87addr-bad", "1.2.3.256");
	addr_one("G88addr-empty", "");
	addr_one("G89addr-space", " 1.2.3.4");

	network_one("G90net-short", "127.1");
	network_one("G91net-hex", "0x10");
	network_one("G92net-dot", "1.2.3.4");
	network_one("G93net-five", "1.2.3.4.5");
	network_one("G94net-three", "1.2.3");
	network_one("G95net-space", " 1");
	network_one("G96net-256", "256.1");

	mkn_one("G100mkn-lo", 127, 1);
	mkn_one("G101mkn-a", 10, 0x010203);
	mkn_one("G102mkn-b", 0xac10, 0x0504);
	mkn_one("G103mkn-c", 0xc0a8, 0x0102);
	mkn_one("G104mkn-zero", 0, 0);
	mkn_one("G105mkn-max", 0, 0xffffffff);

	neta_one("G110neta-lo", 0x7f000001, 64);
	neta_one("G111neta-exact", 0x7f000001, 10);
	neta_one("G112neta-short", 0x7f000001, 9);
	neta_one("G113neta-zero", 0, 64);
	neta_one("G114neta-ff", 0xff, 64);
	neta_one("G115neta-max", 0xffffffff, 64);

	inet_pton(AF_INET, "192.168.1.0", &a4);
	inet_pton(AF_INET6, "2001:db8::", &a6);
	netpt_one("G120netpt-3", AF_INET, "192.168.1", sizeof(a4));
	netpt_one("G121netpt-24", AF_INET, "192.168.1.0/24", sizeof(a4));
	netpt_one("G122netpt-8", AF_INET, "10/8", sizeof(a4));
	netpt_one("G123netpt-33", AF_INET, "10.1.2.3/33", sizeof(a4));
	netpt_one("G124netpt-bad", AF_INET, "1.2.3.4.5", sizeof(a4));
	netpt_one("G125netpt-short", AF_INET, "192.168.1.0", 2);
	netpt_one("G126netpt-v6", AF_INET6, "2001:db8::/32", sizeof(a6));
	netpt_one("G127netpt-v6full", AF_INET6, "::1", sizeof(a6));
	netnt_one("G130netnt-24", AF_INET, &a4, 24, 64);
	netnt_one("G131netnt-16", AF_INET, &a4, 16, 64);
	netnt_one("G132netnt-32", AF_INET, &a4, 32, 64);
	netnt_one("G133netnt-0", AF_INET, &a4, 0, 64);
	netnt_one("G134netnt-short", AF_INET, &a4, 24, 9);
	netnt_one("G135netnt-v6", AF_INET6, &a6, 32, 64);
	netnt_one("G136netnt-v6-128", AF_INET6, &a6, 128, 64);
}

/*
 * H: hstrerror and herror.
 */

static void
hstr_all(void)
{
	int codes[] = { -2, -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 42, 1000 };
	size_t i;

	for (i = 0; i < sizeof(codes) / sizeof(codes[0]); i++)
		emit("H0code%d %s", codes[i], tok(hstrerror(codes[i])));
}

static void
herror_one(int code, const char *prefix)
{
	emit("H1%d%s", code, prefix == NULL ? "-null" : prefix[0] == '\0' ? "-empty" : "-pfx");
	h_errno = code;
	errno = 0;
	herror(prefix);
}

static void
herr_forms(void)
{
	herror_one(1, "pfx");
	herror_one(3, "");
	herror_one(3, NULL);
	herror_one(77, "x");
}

/*
 * I: dn_expand malformed and truncated packets.
 */

static void
dnx(const char *label, const unsigned char *msg, int msglen, int off,
    int bufsize)
{
	char buf[300];
	int rc;

	memset(buf, 'X', sizeof(buf));
	errno = 0;
	rc = dn_expand(msg, msg + msglen, msg + off, buf, bufsize);
	if (rc >= 0)
		emit("%s rc=%d s=%s", label, rc, tok(buf));
	else
		emit("%s rc=%d errno=%d", label, rc, errno);
}

static void
dn_edges(void)
{
	static const unsigned char basic[] = {
		3, 'w', 'w', 'w', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e',
		3, 'c', 'o', 'm', 0
	};
	static const unsigned char root[] = { 0 };
	static const unsigned char rootg[] = { 0, 0xff, 0xff };
	static const unsigned char loop[] = { 0xc0, 0x00 };
	static const unsigned char chain[] = { 0xc0, 0x02, 1, 'a', 0 };
	static const unsigned char fwd[] = { 0xc0, 0x04, 0, 1, 'c', 0 };
	static const unsigned char farp[] = { 0xc0, 0x40, 0 };
	static const unsigned char ext40[] = { 0x40, 0, 0 };
	static const unsigned char ext80[] = { 0x80, 0, 0 };
	static const unsigned char trunc[] = { 3, 'w', 'w', 0 };
	static const unsigned char trunc2[] = { 5, 'a', 0 };
	static const unsigned char binary[] = { 2, 1, 2, 0 };
	static const unsigned char complab[] = {
		1, 'a', 0xc0, 0x04, 1, 'b', 0
	};
	static const unsigned char shorta[] = { 1, 'a', 0 };
	unsigned char n255[255], n256[257];
	int o = 0, i;

	for (i = 0; i < 3; i++) {
		n255[o++] = 63;
		memset(n255 + o, 'a' + i, 63);
		o += 63;
	}
	n255[o++] = 61;
	memset(n255 + o, 'd', 61);
	o += 61;
	n255[o++] = 0;
	o = 0;
	for (i = 0; i < 4; i++) {
		n256[o++] = 63;
		memset(n256 + o, 'a' + i, 63);
		o += 63;
	}
	n256[o++] = 0;

	dnx("I0basic", basic, sizeof(basic), 0, 300);
	dnx("I1exact", basic, sizeof(basic), 0, 16);
	dnx("I2short", basic, sizeof(basic), 0, 15);
	dnx("I3one", basic, sizeof(basic), 0, 1);
	dnx("I4trunc", trunc, sizeof(trunc), 0, 300);
	dnx("I5trunc2", trunc2, sizeof(trunc2), 0, 300);
	dnx("I6empty", basic, 0, 0, 300);
	dnx("I7root", root, sizeof(root), 0, 300);
	dnx("I8root-garbage", rootg, sizeof(rootg), 0, 300);
	dnx("I9self-loop", loop, sizeof(loop), 0, 300);
	dnx("I10chain", chain, sizeof(chain), 0, 300);
	dnx("I11forward", fwd, sizeof(fwd), 0, 300);
	dnx("I12far-pointer", farp, sizeof(farp), 0, 300);
	dnx("I13ext40", ext40, sizeof(ext40), 0, 300);
	dnx("I14ext80", ext80, sizeof(ext80), 0, 300);
	dnx("I15binary", binary, sizeof(binary), 0, 300);
	dnx("I16offset4", basic, sizeof(basic), 4, 300);
	dnx("I17comp-lab", complab, sizeof(complab), 0, 300);
	dnx("I18short-a", shorta, sizeof(shorta), 0, 2);
	dnx("I19name255", n255, sizeof(n255), 0, 256);
	dnx("I20name256", n256, 257, 0, 300);
}

/*
 * J: resolver encodings and ns_initparse.
 */

static void
mkq_one(const char *label, int opcode, const char *name, int type,
    int optset, int optclear)
{
	u_char buf[600];
	int len, saved;

	memset(buf, 0xAA, sizeof(buf));
	res_init();
	saved = _res.options;
	_res.options |= optset;
	_res.options &= ~optclear;
	errno = 0;
	len = res_mkquery(opcode, name, ns_c_in, type, NULL, 0, NULL, buf,
	    (int)sizeof(buf));
	_res.options = saved;
	if (len < 0) {
		emit("%s len=%d errno=%d", label, len, errno);
		return;
	}
	buf[0] = buf[1] = 0;
	emit("%s len=%d b=%s", label, len, hex(buf, (size_t)len > 40 ? 40 : (size_t)len));
}

static void
nopt_one(const char *label, int extra)
{
	u_char buf[600];
	int len, n;

	memset(buf, 0xAA, sizeof(buf));
	res_init();
	len = res_mkquery(ns_o_query, "example.com", ns_c_in, ns_t_a, NULL, 0,
	    NULL, buf, (int)sizeof(buf));
	errno = 0;
	n = res_nopt(&_res, len, buf, len + extra, 0);
	if (n < 0)
		emit("%s rc=%d errno=%d", label, n, errno);
	else
		emit("%s rc=%d len=%d tail=%s", label, n >= 0, n, hex(buf + len, (size_t)(n - len)));
}

static const unsigned char R_GOOD[] = {
	0x12, 0x34, 0x81, 0x80, 0, 1, 0, 1, 0, 0, 0, 0,
	7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1,
	0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 1, 2, 3, 4
};
static const unsigned char R_LOOPQ[] = {
	0x12, 0x34, 0x81, 0x80, 0, 1, 0, 0, 0, 0, 0, 0,
	0xc0, 0x0c, 0, 1, 0, 1
};
static const unsigned char R_TRUNCQ[] = {
	0x12, 0x34, 0x81, 0x80, 0, 1, 0, 0, 0, 0, 0, 0,
	7, 'e', 'x', 'a', 'm'
};
static const unsigned char R_BADRD[] = {
	0x12, 0x34, 0x81, 0x80, 0, 1, 0, 1, 0, 0, 0, 0,
	7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1,
	0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 60, 0, 8, 1, 2, 3, 4
};

static void
nsp(const char *label, const u_char *msg, int len)
{
	ns_msg h;
	int rc;

	memset(&h, 0xAA, sizeof(h));
	errno = 0;
	rc = ns_initparse(msg, len, &h);
	if (rc != 0) {
		emit("%s rc=%d errno=%d", label, rc, errno);
		return;
	}
	emit("%s rc=0 id=%d qr=%d aa=%d tc=%d rd=%d ra=%d ad=%d cd=%d qd=%d an=%d ns=%d ar=%d size=%d",
	    label, ns_msg_id(h), ns_msg_getflag(h, ns_f_qr),
	    ns_msg_getflag(h, ns_f_aa), ns_msg_getflag(h, ns_f_tc),
	    ns_msg_getflag(h, ns_f_rd), ns_msg_getflag(h, ns_f_ra),
	    ns_msg_getflag(h, ns_f_ad), ns_msg_getflag(h, ns_f_cd),
	    ns_msg_count(h, ns_s_qd), ns_msg_count(h, ns_s_an),
	    ns_msg_count(h, ns_s_ns), ns_msg_count(h, ns_s_ar),
	    ns_msg_size(h));
}

static void
ns_edges(void)
{
	ns_msg h;
	ns_rr rr;
	int rc;

	mkq_one("J0q-a", ns_o_query, "example.com", ns_t_a, RES_RECURSE, 0);
	mkq_one("J1q-a-norec", ns_o_query, "example.com", ns_t_a, 0, RES_RECURSE);
	mkq_one("J2q-aaaa", ns_o_query, "example.com", ns_t_aaaa, RES_RECURSE, 0);
	mkq_one("J3q-ptr", ns_o_query, "1.0.0.127.in-addr.arpa", ns_t_ptr,
	    RES_RECURSE, 0);
	mkq_one("J4q-root", ns_o_query, "", ns_t_a, RES_RECURSE, 0);
	{
		char longname[257];

		memset(longname, 'a', 255);
		longname[255] = '\0';
		mkq_one("J5q-255", ns_o_query, longname, ns_t_a, 0, 0);
		longname[255] = 'a';
		longname[256] = '\0';
		mkq_one("J6q-256", ns_o_query, longname, ns_t_a, 0, 0);
	}
	mkq_one("J7q-notify", ns_o_notify, "example.com", ns_t_a, 0, 0);

	nopt_one("J10opt-11", 11);
	nopt_one("J11opt-10", 10);
	nopt_one("J12opt-0", 0);

	nsp("J20good", R_GOOD, sizeof(R_GOOD));
	nsp("J21len11", R_GOOD, 11);
	nsp("J22len12", R_GOOD, 12);
	nsp("J23trunc-q", R_TRUNCQ, sizeof(R_TRUNCQ));
	nsp("J24loop-q", R_LOOPQ, sizeof(R_LOOPQ));
	nsp("J25bad-rdlen", R_BADRD, sizeof(R_BADRD));
	nsp("J26empty", R_GOOD, 0);
	{
		unsigned char extra[sizeof(R_GOOD) + 1];

		memcpy(extra, R_GOOD, sizeof(R_GOOD));
		extra[sizeof(R_GOOD)] = 0xaa;
		nsp("J27extra-byte", extra, sizeof(extra));
	}

	rc = ns_initparse(R_GOOD, sizeof(R_GOOD), &h);
	emit("J30parse rc=%d", rc);
	if (rc == 0) {
		rc = ns_skiprr(ns_msg_base(h) + NS_HFIXEDSZ, ns_msg_end(h), ns_s_qd,
		    ns_msg_count(h, ns_s_qd));
		emit("J31skip-qd rc=%d", rc);
		memset(&rr, 0xAA, sizeof(rr));
		rc = ns_parserr(&h, ns_s_an, 0, &rr);
		emit("J32ans rc=%d name=%s type=%d class=%d ttl=%u rdlen=%d rdata=%s",
		    rc, rc == 0 ? tok(ns_rr_name(rr)) : "-",
		    rc == 0 ? ns_rr_type(rr) : -1,
		    rc == 0 ? ns_rr_class(rr) : -1,
		    rc == 0 ? ns_rr_ttl(rr) : 0,
		    rc == 0 ? ns_rr_rdlen(rr) : -1,
		    rc == 0 ? hex(ns_rr_rdata(rr), ns_rr_rdlen(rr)) : "-");
		errno = 0;
		rc = ns_parserr(&h, ns_s_an, 1, &rr);
		emit("J33ans-oob rc=%d errno=%d", rc, errno);
	}
}

/*
 * K: netdb file parsing for hosts, services and protocols.
 */

static void
host_one(const char *label, const char *name, int fam)
{
	struct hostent *h;
	char a0[INET6_ADDRSTRLEN] = "-";
	int n = -1;

	h_errno = 0;
	h = gethostbyname2(name, fam);
	if (h != NULL) {
		n = alist(h->h_addr_list);
		if (n > 0 && h->h_addr_list[0] != NULL)
			inet_ntop(h->h_addrtype, h->h_addr_list[0], a0,
			    sizeof(a0));
	}
	emit("%s fam=%d rc=%d hn=%s ht=%d n=%d a0=%s he=%d", label, fam,
	    h != NULL, h != NULL ? tok(h->h_name) : "-",
	    h != NULL ? h->h_addrtype : -1, n, tok(a0), h_errno);
}

static void
serv_one(const char *label, const char *name, const char *proto, int port)
{
	struct servent *s;

	s = port >= 0 ? getservbyport(htons((uint16_t)port), proto)
	    : getservbyname(name, proto);
	emit("%s found=%d name=%s port=%d proto=%s", label, s != NULL,
	    s != NULL ? tok(s->s_name) : "-",
	    s != NULL ? ntohs((uint16_t)s->s_port) : -1,
	    s != NULL && proto != NULL ? tok(s->s_proto) : "-");
}

static void
proto_one(const char *label, const char *name, int num)
{
	struct protoent *p;

	p = num >= 0 ? getprotobynumber(num) : getprotobyname(name);
	emit("%s found=%d name=%s proto=%d", label, p != NULL,
	    p != NULL ? tok(p->p_name) : "-", p != NULL ? p->p_proto : -1);
}

static void
netdb_files(void)
{
	host_one("K0host-lh4", "localhost", AF_INET);
	host_one("K1host-lh6", "localhost", AF_INET6);
	serv_one("K10serv-ssh-tcp", "ssh", "tcp", -1);
	serv_one("K11serv-ssh-any", "ssh", NULL, -1);
	serv_one("K12serv-domain-udp", "domain", "udp", -1);
	serv_one("K13serv-http-tcp", "http", "tcp", -1);
	serv_one("K14serv-SSH", "SSH", "tcp", -1);
	serv_one("K16serv-unknown", "no-such-service-c289", "tcp", -1);
	serv_one("K17serv-port22-tcp", NULL, "tcp", 22);
	serv_one("K18serv-port53-udp", NULL, "udp", 53);
	proto_one("K30proto-tcp", "tcp", -1);
	proto_one("K31proto-icmp", "icmp", -1);
	proto_one("K32proto-UDP", "UDP", -1);
	proto_one("K33proto-unknown", "no-such-proto-c289", -1);
	proto_one("K34proto-6", NULL, 6);
	proto_one("K35proto-1", NULL, 1);
	proto_one("K36proto-17", NULL, 17);
	proto_one("K37proto-250", NULL, 250);
}

/*
 * L: ether_* error paths.
 */

static void
ether_one(const char *label, const char *s)
{
	struct ether_addr *ea = ether_aton(s);
	char out[64] = "-";

	if (ea != NULL) snprintf(out, sizeof(out), "%s", ether_ntoa(ea));
	emit("%s s=%s rc=%d a=%s", label, tok(s), ea != NULL, out);
}

static void
etherline_one(const char *label, const char *s)
{
	struct ether_addr ea;
	char host[128];
	int rc;

	memset(&ea, 0xAA, sizeof(ea));
	memset(host, 0, sizeof(host));
	errno = 0;
	rc = ether_line(s, &ea, host);
	emit("%s s=%s rc=%d a=%s host=%s errno=%d", label, tok(s), rc,
	    rc == 0 ? hex(&ea, 6) : "-", rc == 0 ? tok(host) : "-", errno);
}

static void
ethers_errors(void)
{
	struct ether_addr ea;
	char name[128];
	int rc;

	ether_one("L0aton-valid", "0:1:2:3:4:5");
	ether_one("L1aton-pad", "00:01:02:03:04:05");
	ether_one("L2aton-zz", "zz:zz");
	ether_one("L3aton-empty", "");
	ether_one("L4aton-3", "1:2:3");
	ether_one("L5aton-7", "1:2:3:4:5:6:7");
	ether_one("L6aton-trail", "1:2:3:4:5:6 ");
	ether_one("L7aton-lead", " 1:2:3:4:5:6");
	ether_one("L8aton-shortgroup", "1:2:3:4:5:6x");

	etherline_one("L10line-host", "0:1:2:3:4:5 somehost");
	etherline_one("L11line-nohost", "0:1:2:3:4:5");
	etherline_one("L12line-bad", "garbage");
	etherline_one("L13line-extra", "0:1:2:3:4:5 host extra");

	memset(&ea, 0, sizeof(ea));
	rc = ether_hostton("no-such-host-c289", &ea);
	emit("L20hostton-none rc=%d", rc);
	rc = ether_hostton("localhost", &ea);
	emit("L21hostton-lh rc=%d", rc);
	memset(&ea, 1, sizeof(ea));
	memset(name, 0, sizeof(name));
	rc = ether_ntohost(name, &ea);
	emit("L22ntohost-none rc=%d name=%s", rc, rc == 0 ? tok(name) : "-");
}

/*
 * M: uuid parsing edges.
 */

static void
uparse_one(const char *label, const char *s)
{
	uuid_t uu;
	uuid_string_t out;
	int rc;

	memset(uu, 0xAA, sizeof(uu));
	memset(out, 0, sizeof(out));
	rc = uuid_parse((char *)s, uu);
	if (rc == 0) {
		uuid_unparse(uu, out);
		emit("%s rc=0 u=%s", label, tok(out));
	} else {
		emit("%s rc=%d", label, rc);
	}
}

static void
uuid_edges(void)
{
	uuid_t a, b, c;
	uuid_string_t lo, up;
	int v;

	uparse_one("M0lower", "12345678-1234-5678-9abc-def012345678");
	uparse_one("M1upper", "12345678-1234-5678-9ABC-DEF012345678");
	uparse_one("M2nil", "00000000-0000-0000-0000-000000000000");
	uparse_one("M3allf", "ffffffff-ffff-ffff-ffff-ffffffffffff");
	uparse_one("M4braces", "{12345678-1234-5678-9abc-def012345678}");
	uparse_one("M5short", "12345678-1234-5678-9abc-def01234567");
	uparse_one("M6long", "12345678-1234-5678-9abc-def012345678x");
	uparse_one("M7hyphen", "1234567-81234-5678-9abc-def012345678");
	uparse_one("M8nonhex", "g2345678-1234-5678-9abc-def012345678");
	uparse_one("M9empty", "");
	uparse_one("M10nohyph", "12345678123456789abcdef012345678");
	uparse_one("M11trailspace", "12345678-1234-5678-9abc-def012345678 ");

	uuid_parse("12345678-1234-5678-9abc-def012345678", a);
	uuid_unparse_lower(a, lo);
	uuid_unparse_upper(a, up);
	emit("M12lower %s", tok(lo));
	emit("M13upper %s", tok(up));

	uuid_parse("00000000-0000-0000-0000-000000000001", b);
	v = uuid_compare(a, b);
	emit("M14cmp %d", v < 0 ? -1 : v > 0 ? 1 : 0);
	v = uuid_compare(a, a);
	emit("M15cmp-self %d", v < 0 ? -1 : v > 0 ? 1 : 0);

	uuid_clear(c);
	emit("M16clear-null %d", uuid_is_null(c));
	uuid_copy(c, a);
	emit("M17copy-eq %d null=%d", uuid_compare(c, a) == 0, uuid_is_null(c));
}

/*
 * N: remaining _r buffer matrices and errno behavior.
 */

static void
pwuid_r_one(const char *label, uid_t u, size_t sz)
{
	struct passwd pw, *out = NULL;
	char buf[1024];
	int rc;

	memset(&pw, 0xAA, sizeof(pw));
	memset(buf, 0xAA, sz < sizeof(buf) ? sz : sizeof(buf));
	out = (struct passwd *)0x1;
	errno = 0;
	rc = getpwuid_r(u, &pw, buf, sz, &out);
	emit("%s u=%u sz=%zu rc=%d out=%d errno=%d", label, (unsigned)u, sz, rc,
	    out != NULL, errno);
}

static void
grnam_r_one(const char *label, const char *name, size_t sz)
{
	struct group gr, *out = NULL;
	char buf[1024];
	int rc;

	memset(&gr, 0xAA, sizeof(gr));
	memset(buf, 0xAA, sz < sizeof(buf) ? sz : sizeof(buf));
	out = (struct group *)0x1;
	errno = 0;
	rc = getgrnam_r(name, &gr, buf, sz, &out);
	emit("%s sz=%zu rc=%d out=%d errno=%d", label, sz, rc, out != NULL,
	    errno);
}

static void
rr_errno(void)
{
	struct passwd pw, *out = NULL;
	struct group gr, *gout = NULL;
	char buf[1024];
	int rc;

	errno = 12345;
	rc = getpwuid_r(0, &pw, buf, sizeof(buf), &out);
	emit("N9pwuid-r-hit-errno rc=%d out=%d errno=%d", rc, out != NULL, errno);
	errno = 12345;
	out = (struct passwd *)0x1;
	rc = getpwuid_r(4000000000u, &pw, buf, sizeof(buf), &out);
	emit("N10pwuid-r-miss-errno rc=%d out=%d errno=%d", rc, out != NULL,
	    errno);
	errno = 12345;
	gout = (struct group *)0x1;
	rc = getgrgid_r(4000000000u, &gr, buf, sizeof(buf), &gout);
	emit("N11grgid-r-miss-errno rc=%d out=%d errno=%d", rc, gout != NULL,
	    errno);
}

static void
netdb_r_more(void)
{
	struct group *gr = getgrgid(0);
	char gname[64];

	snprintf(gname, sizeof(gname), "%s", gr != NULL ? gr->gr_name : "wheel");
	pwuid_r_one("N0pwuid-r-zero", 0, 0);
	pwuid_r_one("N1pwuid-r-one", 0, 1);
	pwuid_r_one("N2pwuid-r-1024", 0, 1024);
	pwuid_r_one("N3pwuid-r-unknown", 4000000000u, 1024);
	pwuid_r_one("N4pwuid-r-max", (uid_t)-1, 1024);
	grnam_r_one("N5grnam-r-short", gname, 1);
	grnam_r_one("N6grnam-r-ok", gname, 1024);
	pwnam_r_one("N7pwnam-r-8", "root", 8);
	grgid_r_one("N8grgid-r-8", 0, 8);
	rr_errno();
}

/*
 * O: getaddrinfo/getnameinfo service and flag corners.
 */

static void
gai_full(const char *label, const char *node, const char *serv, int family,
    int socktype, int protocol, int flags)
{
	struct addrinfo hints, *res = NULL;
	int rc, n = -1;
	const char *canon = "-";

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
			if (p->ai_canonname != NULL) canon = p->ai_canonname;
			n++;
		}
	}
	emit("%s rc=%d n=%d canon=%s", label, rc, n, tok(canon));
	if (res != NULL) freeaddrinfo(res);
}

static void
gni_full(const char *label, const struct sockaddr *sa, socklen_t salen,
    int flags, int hlen, int slen)
{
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
gai_gni_corners(void)
{
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;

	gai_full("O0canon-num", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_CANONNAME);
	gai_full("O1canon-lh", "localhost", "80", AF_INET, SOCK_STREAM, 0,
	    AI_CANONNAME);
	gai_full("O2v4mapped-v4fam", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_V4MAPPED);
	gai_full("O3v4mapped-v6fam", "127.0.0.1", "80", AF_INET6, 0, 0,
	    AI_V4MAPPED);
	gai_full("O4v4mapped-all", "127.0.0.1", "80", AF_INET6, 0, 0,
	    AI_V4MAPPED | AI_ALL);
	gai_full("O5http-stream", "127.0.0.1", "http", AF_INET, SOCK_STREAM, 0, 0);
	gai_full("O6http-dgram", "127.0.0.1", "http", AF_INET, SOCK_DGRAM, 0, 0);
	gai_full("O7http-any", "127.0.0.1", "http", AF_INET, 0, 0, 0);
	gai_full("O8domain-dgram", "127.0.0.1", "domain", AF_INET, SOCK_DGRAM, 0, 0);
	gai_full("O9passive-null", NULL, "80", AF_INET, 0, 0, AI_PASSIVE);
	gai_full("O10null-serv", "127.0.0.1", NULL, AF_INET, SOCK_STREAM, 0, 0);
	gai_full("O11passive-node", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_PASSIVE);
	gai_full("O12seqpacket", "127.0.0.1", "80", AF_INET, SOCK_SEQPACKET, 0, 0);
	gai_full("O13port-max", "127.0.0.1", "65535", AF_INET, 0, 0, 0);
	gai_full("O14v6-udp", "::1", "80", AF_INET6, SOCK_DGRAM, IPPROTO_UDP, 0);
	gai_full("O15v4-tcp", "127.0.0.1", "80", AF_INET, SOCK_STREAM,
	    IPPROTO_TCP, 0);
	gai_full("O16numhost-canon", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICHOST | AI_CANONNAME);
	gai_full("O17unspec-http", "127.0.0.1", "http", AF_UNSPEC, SOCK_STREAM, 0,
	    0);

	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_port = htons(80);
	inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);
	gni_full("O20plain", (struct sockaddr *)&sin, sizeof(sin), 0, 128, 128);
	gni_full("O21nofqdn", (struct sockaddr *)&sin, sizeof(sin), NI_NOFQDN,
	    128, 128);
	gni_full("O22dgram", (struct sockaddr *)&sin, sizeof(sin), NI_DGRAM, 128,
	    128);
	gni_full("O23numeric", (struct sockaddr *)&sin, sizeof(sin),
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	gni_full("O24host-short", (struct sockaddr *)&sin, sizeof(sin),
	    NI_NUMERICHOST, 1, 128);
	gni_full("O25serv-zero", (struct sockaddr *)&sin, sizeof(sin),
	    NI_NUMERICSERV, 128, 0);
	gni_full("O26host-zero", (struct sockaddr *)&sin, sizeof(sin),
	    NI_NUMERICHOST, 0, 128);
	gni_full("O27salen-minus1", (struct sockaddr *)&sin, sizeof(sin) - 1,
	    NI_NUMERICHOST, 128, 128);
	gni_full("O28salen-plus4", (struct sockaddr *)&sin, sizeof(sin) + 4,
	    NI_NUMERICHOST, 128, 128);
	memset(&sin6, 0, sizeof(sin6));
	sin6.sin6_family = AF_INET6;
	sin6.sin6_port = htons(80);
	inet_pton(AF_INET6, "::1", &sin6.sin6_addr);
	gni_full("O29v6-numeric", (struct sockaddr *)&sin6, sizeof(sin6),
	    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	inet_pton(AF_INET6, "fe80::1", &sin6.sin6_addr);
	sin6.sin6_scope_id = 0xdeadbeef;
	gni_full("O30v6-scope", (struct sockaddr *)&sin6, sizeof(sin6),
	    NI_NUMERICHOST, 128, 128);
}

/*
 * P: netdb file parsing, aliases and malformed lookups.
 */

static void
serv_alias(const char *label, const char *name, const char *proto)
{
	struct servent *s = getservbyname(name, proto);
	unsigned long h = 0;
	int n = 0, www = 0, wwwhttp = 0;

	if (s != NULL) {
		char **a;

		for (a = s->s_aliases; a != NULL && *a != NULL; a++) {
			h = fnv(h, *a);
			n++;
			if (strcmp(*a, "www") == 0) www = 1;
			if (strcmp(*a, "www-http") == 0) wwwhttp = 1;
		}
	}
	emit("%s found=%d name=%s port=%d proto=%s naliases=%d h=%lx www=%d wwwhttp=%d",
	    label, s != NULL, s != NULL ? tok(s->s_name) : "-",
	    s != NULL ? ntohs((uint16_t)s->s_port) : -1,
	    s != NULL ? tok(s->s_proto) : "-", n, h, www, wwwhttp);
}

static void
serv_port(const char *label, int port, const char *proto)
{
	struct servent *s = getservbyport(htons((uint16_t)port), proto);

	emit("%s found=%d name=%s proto=%s", label, s != NULL,
	    s != NULL ? tok(s->s_name) : "-", s != NULL ? tok(s->s_proto) : "-");
}

static void
proto_alias(const char *label, const char *name)
{
	struct protoent *p = getprotobyname(name);
	unsigned long h = 0;
	int n = 0;

	if (p != NULL) {
		char **a;

		for (a = p->p_aliases; a != NULL && *a != NULL; a++) {
			h = fnv(h, *a);
			n++;
		}
	}
	emit("%s found=%d name=%s proto=%d naliases=%d h=%lx", label,
	    p != NULL, p != NULL ? tok(p->p_name) : "-",
	    p != NULL ? p->p_proto : -1, n, h);
}

static void
host_full(const char *label, const char *name, int fam)
{
	struct hostent *h;
	char a0[INET6_ADDRSTRLEN] = "-";
	int n = -1;

	h_errno = 0;
	h = gethostbyname2(name, fam);
	if (h != NULL) {
		n = alist(h->h_addr_list);
		if (n > 0 && h->h_addr_list[0] != NULL)
			inet_ntop(h->h_addrtype, h->h_addr_list[0], a0, sizeof(a0));
	}
	emit("%s ok=%d name=%s fam=%d n=%d a0=%s he=%d",
	    label, h != NULL, h != NULL ? tok(h->h_name) : "-",
	    h != NULL ? h->h_addrtype : -1, n, tok(a0), h_errno);
}

static void
host_byaddr(const char *label, const char *s, int fam)
{
	struct in6_addr a6;
	struct in_addr a4;
	const void *ap = NULL;
	socklen_t alen = 0;
	struct hostent *h;

	if (fam == AF_INET && inet_pton(AF_INET, s, &a4) == 1) {
		ap = &a4;
		alen = sizeof(a4);
	} else if (fam == AF_INET6 && inet_pton(AF_INET6, s, &a6) == 1) {
		ap = &a6;
		alen = sizeof(a6);
	}
	h_errno = 0;
	h = ap != NULL ? gethostbyaddr(ap, alen, fam) : NULL;
	emit("%s ok=%d name=%s he=%d", label, h != NULL,
	    h != NULL ? tok(h->h_name) : "-", h_errno);
}

static void
netdb_aliases(void)
{
	serv_alias("P0www-tcp", "www", "tcp");
	serv_alias("P1www-http-udp", "www-http", "udp");
	serv_alias("P2http-tcp", "http", "tcp");
	serv_alias("P3nameserver-tcp", "nameserver", "tcp");
	serv_port("P4port80-udp", 80, "udp");
	serv_port("P5port80-tcp", 80, "tcp");
	serv_port("P6port42-tcp", 42, "tcp");
	serv_port("P7port22-udp", 22, "udp");
	serv_alias("P8http-space", "http ", "tcp");
	serv_alias("P9HTTP-upper", "HTTP", "tcp");
	proto_alias("P10tcp", "tcp");
	proto_alias("P11udp", "udp");
	proto_alias("P12icmp", "icmp");
	proto_alias("P13tcp-space", "tcp ");
	proto_alias("P15TCP-upper", "TCP");
	serv_alias("P16WWW-upper", "WWW", "tcp");
	{
		struct protoent *p = getprotobynumber(6);
		int n = 0;

		if (p != NULL) {
			char **a;

			for (a = p->p_aliases; a != NULL && *a != NULL; a++) n++;
		}
		emit("P14number6 found=%d name=%s proto=%d naliases=%d",
		    p != NULL, p != NULL ? tok(p->p_name) : "-",
		    p != NULL ? p->p_proto : -1, n);
	}
	host_full("P20localhost4", "localhost", AF_INET);
	host_full("P21localhost6", "localhost", AF_INET6);
	host_full("P22broadcasthost", "broadcasthost", AF_INET);
	host_byaddr("P24addr4-lo", "127.0.0.1", AF_INET);
	host_byaddr("P25addr6-lo", "::1", AF_INET6);
	host_byaddr("P26addr4-broadcast", "255.255.255.255", AF_INET);
}

static void
host_iter(void)
{
	struct hostent *a, *b, *c;

	sethostent(0);
	a = gethostent();
	b = gethostent();
	endhostent();
	c = gethostent();
	emit("P30hostent a=%d b=%d after-end=%d", a != NULL, b != NULL,
	    c != NULL);
}

/*
 * Q: getifaddrs and if_nameindex round trips.
 */

static void
if_roundtrip(void)
{
	struct ifaddrs *ifa = NULL, *p;
	struct if_nameindex *ni, *e;
	int rc, nlink = 0, nni = 0;
	int name_ok = 1, idx_ok = 1, mask_ok = 1, len4_ok = 1, match = 1;

	rc = getifaddrs(&ifa);
	if (rc != 0) {
		emit("Q0getifaddrs rc=%d errno=%d", rc, errno);
		return;
	}
	for (p = ifa; p != NULL; p = p->ifa_next) {
		if (p->ifa_name == NULL) name_ok = 0;
		if (p->ifa_addr != NULL &&
		    (p->ifa_addr->sa_family == AF_INET ||
		    p->ifa_addr->sa_family == AF_INET6)) {
			if (p->ifa_name == NULL || if_nametoindex(p->ifa_name) == 0)
				idx_ok = 0;
			if (p->ifa_netmask == NULL ||
			    p->ifa_netmask->sa_family != p->ifa_addr->sa_family)
				mask_ok = 0;
			if (p->ifa_addr->sa_family == AF_INET &&
			    p->ifa_addr->sa_len != sizeof(struct sockaddr_in))
				len4_ok = 0;
		}
		if (p->ifa_addr != NULL && p->ifa_addr->sa_family == AF_LINK)
			nlink++;
	}
	ni = if_nameindex();
	if (ni != NULL) {
		for (e = ni; e->if_index != 0 || e->if_name != NULL; e++) {
			struct ifaddrs *q;
			int found = 0;

			nni++;
			for (q = ifa; q != NULL; q = q->ifa_next)
				if (q->ifa_name != NULL && e->if_name != NULL &&
				    strcmp(q->ifa_name, e->if_name) == 0)
					found = 1;
			if (!found) match = 0;
		}
		if_freenameindex(ni);
	}
	emit("Q0ifaddrs rc=0 name_ok=%d idx_ok=%d mask_ok=%d len4_ok=%d nlink_eq=%d names_match=%d",
	    name_ok, idx_ok, mask_ok, len4_ok, nlink == nni, match);
	freeifaddrs(ifa);
}

static void
if_edges(void)
{
	char name[IF_NAMESIZE];
	char *r;
	unsigned int idx;

	errno = 0;
	r = if_indextoname(0, name);
	emit("Q1indextoname-0 ok=%d errno=%d", r != NULL, errno);
	errno = 0;
	r = if_indextoname(0x7fffffff, name);
	emit("Q2indextoname-max ok=%d errno=%d", r != NULL, errno);
	errno = 0;
	idx = if_nametoindex("");
	emit("Q3nametoindex-empty idx=%u errno=%d", idx, errno);
	errno = 0;
	idx = if_nametoindex("no-such-if0");
	emit("Q4nametoindex-none idx=%u errno=%d", idx, errno);
	if_freenameindex(NULL);
	emit("Q5freenameindex-null survived=1");
	freeifaddrs(NULL);
	emit("Q6freeifaddrs-null survived=1");
}

/*
 * R: remaining inet_* conversions.
 */

static void
ln_one(const char *label, const char *s)
{
	struct in_addr a;

	if (inet_pton(AF_INET, s, &a) != 1) {
		emit("%s parse-fail", label);
		return;
	}
	emit("%s lnaof=0x%x netof=0x%x", label, (unsigned)inet_lnaof(a),
	    (unsigned)inet_netof(a));
}

static void
ntoa_ptr(void)
{
	struct in_addr a, b;
	const char *s1, *s2;
	char first[32];

	inet_pton(AF_INET, "10.1.2.3", &a);
	inet_pton(AF_INET, "192.168.1.2", &b);
	s1 = inet_ntoa(a);
	snprintf(first, sizeof(first), "%s", s1);
	s2 = inet_ntoa(b);
	emit("R90toa ptr_same=%d first_changed=%d now=%s", s1 == s2,
	    strcmp(first, s2) != 0, tok(s2));
}

static void
inet_more(void)
{
	struct in_addr a4;
	struct in6_addr a6;

	pton6("R0p6-trail-scope", "fe80::1%");
	pton6("R1p6-bare-scope", "::%");
	pton6("R2p6-zero", "0::0");
	pton6("R3p6-v4last", "1:2:3:4:5:6:1.2.3.4");
	pton6("R4p6-v4only", "::1.2.3.4");
	pton6("R5p6-v4front", "1.2.3.4::");
	pton6("R6p6-v4short", "::ffff:1.2.3");
	pton6("R7p6-gggg", "gggg::");
	pton6("R8p6-v4mid", "::ffff:0:1.2.3.4");
	pton6("R9p6-seven-dcolon", "1:2:3:4:5:6:7::");
	pton6("R10p6-dcolon-eight", "::2:3:4:5:6:7:8");
	pton6("R11p6-eight-dcolon", "1:2:3:4:5:6:7:8::");

	ntop4("R20n4-max-15", 0xffffffff, 15);
	ntop4("R21n4-max-16", 0xffffffff, 16);
	ntop6("R22n6-full-39", "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff", 39);
	ntop6("R23n6-full-40", "ffff:ffff:ffff:ffff:ffff:ffff:ffff:ffff", 40);
	ntop6("R24n6-mapped-22", "::ffff:255.255.255.255", 22);
	ntop6("R25n6-mapped-21", "::ffff:255.255.255.255", 21);

	aton_one("R30a-hex32", "0x7f000001");
	aton_one("R31a-two", "127.0.1");
	aton_one("R32a-trailx", "1.2.3.4x");
	aton_one("R33a-part-over", "1.2.3.0x100");
	aton_one("R34a-hex-empty", "0x");
	aton_one("R35a-mid-hex", "1.2.0x100.4");
	aton_one("R36a-spaces", "  ");

	addr_one("R40addr-hex32", "0x7f000001");
	addr_one("R41addr-two", "127.0.1");
	addr_one("R42addr-trailx", "1.2.3.4x");

	network_one("R50net-oct", "010");
	network_one("R51net-mixhex", "10.0x1");
	network_one("R52net-hexempty", "0x");
	network_one("R53net-trailx", "1.2.3.4x");
	network_one("R54net-maxhex", "0xffffffff");

	ln_one("R60ln-lo", "127.0.0.1");
	ln_one("R61ln-a", "10.1.2.3");
	ln_one("R62ln-b", "192.168.1.2");
	ln_one("R63ln-mcast", "224.0.0.1");
	ln_one("R64ln-broadcast", "255.255.255.255");
	ln_one("R65ln-zero", "0.0.0.0");
	ln_one("R66ln-c", "172.16.5.4");

	mkn_one("R70mkn-host-max", 127, 0xffffff);
	mkn_one("R71mkn-net-max", 0xffffffff, 1);
	mkn_one("R72mkn-classb", 0x8000, 0xffff);
	mkn_one("R73mkn-classc", 0xc0a8, 0xff);

	neta_one("R80neta-1", 0x7f000001, 1);
	neta_one("R81neta-2", 0x7f000001, 2);
	neta_one("R82neta-ff00", 0xff00, 64);

	inet_pton(AF_INET, "192.168.1.0", &a4);
	inet_pton(AF_INET6, "2001:db8::", &a6);
	netpt_one("R90netpt-0", AF_INET, "0/0", sizeof(a4));
	netpt_one("R91netpt-mixed", AF_INET, "10.1/8", sizeof(a4));
	netpt_one("R92netpt-24", AF_INET, "10.1.2.3/24", sizeof(a4));
	netpt_one("R93netpt-32", AF_INET, "10.1.2.3/32", sizeof(a4));
	netpt_one("R94netpt-hex", AF_INET, "0x10/8", sizeof(a4));
	netpt_one("R95netpt-0bits", AF_INET, "10/0", sizeof(a4));
	netnt_one("R96netnt-1", AF_INET, &a4, 1, 64);
	netnt_one("R97netnt-7", AF_INET, &a4, 7, 64);
	netnt_one("R98netnt-9", AF_INET, &a4, 9, 64);
	netnt_one("R99netnt-31", AF_INET, &a4, 31, 64);
	netnt_one("R100netnt-33", AF_INET, &a4, 33, 64);
	netnt_one("R101netnt-v6-1", AF_INET6, &a6, 1, 64);
	netnt_one("R102netnt-v6-127", AF_INET6, &a6, 127, 64);
	netnt_one("R103netnt-v6-129", AF_INET6, &a6, 129, 64);
	netnt_one("R104netnt-v6-short", AF_INET6, &a6, 32, 2);
	ntoa_ptr();
}

/*
 * S: resolver ns_* parsing corners.
 */

static const unsigned char S_HDRONLY[] = {
	0x12, 0x34, 0x81, 0x80, 0, 0, 0, 0, 0, 0, 0, 0
};
static const unsigned char S_FFFF[] = {
	0xab, 0xcd, 0xff, 0xff, 0, 0, 0, 0, 0, 0, 0, 0
};
static const unsigned char S_QONLY[] = {
	0x12, 0x34, 0x01, 0x00, 0, 1, 0, 0, 0, 0, 0, 0,
	7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0, 0, 1, 0, 1
};
static const unsigned char S_NSREC[] = {
	0x12, 0x34, 0x81, 0x80, 0, 0, 0, 0, 0, 1, 0, 0,
	2, 'n', 's', 7, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 3, 'c', 'o', 'm', 0,
	0, 2, 0, 1, 0, 0, 0, 60, 0, 5, 2, 'n', 's', 0xc0, 0x0c
};

static void
ns_flag_edges(void)
{
	ns_msg h;
	int rc = ns_initparse(S_FFFF, sizeof(S_FFFF), &h);

	if (rc != 0) {
		emit("S0flags rc=%d errno=%d", rc, errno);
		return;
	}
	emit("S0flags qr=%d opcode=%d aa=%d tc=%d rd=%d ra=%d z=%d ad=%d cd=%d rcode=%d",
	    ns_msg_getflag(h, ns_f_qr), ns_msg_getflag(h, ns_f_opcode),
	    ns_msg_getflag(h, ns_f_aa), ns_msg_getflag(h, ns_f_tc),
	    ns_msg_getflag(h, ns_f_rd), ns_msg_getflag(h, ns_f_ra),
	    ns_msg_getflag(h, ns_f_z), ns_msg_getflag(h, ns_f_ad),
	    ns_msg_getflag(h, ns_f_cd), ns_msg_getflag(h, ns_f_rcode));
}

static void
ns_parser_edges(void)
{
	ns_msg h;
	ns_rr rr;
	const u_char *cp;
	int rc;

	rc = ns_initparse(S_QONLY, sizeof(S_QONLY), &h);
	emit("S10parse-q rc=%d qd=%d", rc,
	    rc == 0 ? ns_msg_count(h, ns_s_qd) : -1);
	if (rc == 0) {
		memset(&rr, 0xAA, sizeof(rr));
		rc = ns_parserr(&h, ns_s_qd, 0, &rr);
		emit("S11rr-q rc=%d name=%s type=%d class=%d ttl=%u rdlen=%d",
		    rc, rc == 0 ? tok(ns_rr_name(rr)) : "-",
		    rc == 0 ? ns_rr_type(rr) : -1,
		    rc == 0 ? ns_rr_class(rr) : -1,
		    rc == 0 ? ns_rr_ttl(rr) : 0,
		    rc == 0 ? ns_rr_rdlen(rr) : -1);
		errno = 0;
		rc = ns_parserr(&h, ns_s_qd, 1, &rr);
		emit("S12rr-q-oob rc=%d errno=%d", rc, errno);
		cp = ns_msg_base(h) + NS_HFIXEDSZ;
		rc = ns_name_skip(&cp, ns_msg_end(h));
		emit("S13skip-q rc=%d off=%d", rc,
		    (int)(cp - ns_msg_base(h)));
		cp = ns_msg_base(h) + NS_HFIXEDSZ;
		errno = 0;
		rc = ns_name_skip(&cp, ns_msg_base(h) + 16);
		emit("S14skip-trunc rc=%d errno=%d", rc, errno);
		rc = ns_skiprr(ns_msg_base(h) + NS_HFIXEDSZ, ns_msg_end(h),
		    ns_s_qd, 1);
		emit("S15skiprr-1 rc=%d", rc);
		errno = 0;
		rc = ns_skiprr(ns_msg_base(h) + NS_HFIXEDSZ, ns_msg_end(h),
		    ns_s_qd, 2);
		emit("S16skiprr-2 rc=%d errno=%d", rc, errno);
	}
	rc = ns_initparse(S_NSREC, sizeof(S_NSREC), &h);
	emit("S20parse-ns rc=%d ns=%d", rc,
	    rc == 0 ? ns_msg_count(h, ns_s_ns) : -1);
	if (rc == 0) {
		memset(&rr, 0xAA, sizeof(rr));
		rc = ns_parserr(&h, ns_s_ns, 0, &rr);
		emit("S21rr-ns rc=%d name=%s type=%d rdlen=%d rdata=%s",
		    rc, rc == 0 ? tok(ns_rr_name(rr)) : "-",
		    rc == 0 ? ns_rr_type(rr) : -1,
		    rc == 0 ? ns_rr_rdlen(rr) : -1,
		    rc == 0 ? hex(ns_rr_rdata(rr), ns_rr_rdlen(rr)) : "-");
	}
	rc = ns_initparse(S_HDRONLY, sizeof(S_HDRONLY), &h);
	emit("S30parse-empty rc=%d", rc);
	errno = 0;
	rc = ns_initparse(S_QONLY, 11, &h);
	emit("S31parse-11 rc=%d errno=%d", rc, errno);
	rc = ns_initparse(S_QONLY, 12, &h);
	emit("S32parse-12 rc=%d", rc);
}

static void
res_opt_more(void)
{
	nopt_one("S40opt-8", 8);
	nopt_one("S41opt-9", 9);
	nopt_one("S42opt-12", 12);
}

/*
 * T: hosts_access/netgroup presence, uuid and id cache pointer edges.
 */

static void
wrap_presence(void)
{
	sym_one("T0sym", "host_access");
	sym_one("T1sym", "hosts_ctl");
	sym_one("T2sym", "request_init");
	sym_one("T3sym", "request_set");
	sym_one("T4sym", "setnetgrent");
	sym_one("T5sym", "innetgr");
	sym_one("T6sym", "getnetgrent");
	sym_one("T7sym", "uuid_generate");
	sym_one("T8sym", "uuid_generate_time");
}

static void
netgroup_miss(void)
{
	char *host = NULL, *user = NULL, *domain = NULL;
	int rc;

	setnetgrent("no-such-netgroup-c296");
	rc = getnetgrent(&host, &user, &domain);
	emit("T10netgrent-miss rc=%d host=%s", rc, tok(host));
	endnetgrent();
	emit("T11innetgr-miss %d", innetgr("no-such-netgroup-c296", "h", "u", "d"));
}

static void
uuid_more(void)
{
	uuid_t nil, ff, a, b, c;
	uuid_string_t s;
	int v;

	uuid_clear(nil);
	memset(ff, 0xff, sizeof(ff));
	uuid_unparse_lower(nil, s);
	emit("T20nil-lower %s", tok(s));
	uuid_unparse_upper(nil, s);
	emit("T21nil-upper %s", tok(s));
	uuid_unparse_lower(ff, s);
	emit("T22ff-lower %s", tok(s));
	uuid_unparse_upper(ff, s);
	emit("T23ff-upper %s", tok(s));
	uuid_parse("01000000-0000-0000-0000-000000000000", a);
	uuid_parse("00000000-0000-0000-0000-000000000001", b);
	v = uuid_compare(a, b);
	emit("T24cmp-first-vs-last %d", v < 0 ? -1 : v > 0 ? 1 : 0);
	uuid_copy(c, ff);
	emit("T25copy-ff eq=%d null=%d", uuid_compare(c, ff) == 0,
	    uuid_is_null(c));
}

static void
id_cache_ptrs(void)
{
	const char *a = user_from_uid(0, 0);
	const char *b = user_from_uid(0, 0);
	const char *n = user_from_uid(0, 1);
	const char *x = user_from_uid(123456789u, 0);
	const char *y = user_from_uid(987654321u, 0);
	const char *g1 = group_from_gid(0, 0);
	const char *g2 = group_from_gid(0, 0);
	const char *gx = group_from_gid(111111111u, 0);
	const char *gy = group_from_gid(222222222u, 0);

	emit("T30ufu-ptr-known same=%d nou-same=%d", a == b, a == n);
	emit("T31ufu-ptr-unknown same=%d content-second=%d", x == y,
	    x != NULL && strcmp(x, "987654321") == 0);
	emit("T32gfg-ptr-known same=%d", g1 == g2);
	emit("T33gfg-ptr-unknown same=%d content-second=%d", gx == gy,
	    gx != NULL && strcmp(gx, "222222222") == 0);
}

/*
 * U: malformed passwd/group lookups.
 */

static void
pw_malformed(void)
{
	struct passwd *pw;
	struct group *gr;
	char tmp[128];

	pw = getpwnam("root:");
	emit("U0colon null=%d", pw == NULL);
	pw = getpwnam("root ");
	emit("U1space null=%d", pw == NULL);
	pw = getpwnam("ROOT");
	emit("U2upper null=%d", pw == NULL);
	pw = getpwuid((uid_t)-1);
	emit("U3uid-max null=%d", pw == NULL);
	gr = getgrgid(0);
	snprintf(tmp, sizeof(tmp), "%s ", gr != NULL ? gr->gr_name : "wheel");
	gr = getgrnam(tmp);
	emit("U5gr-space null=%d", gr == NULL);
	pw = getpwnam("root");
	emit("U6root ok=%d uid=%u", pw != NULL,
	    pw != NULL ? (unsigned)pw->pw_uid : 0);
	pw = getpwnam("rootx");
	emit("U7rootx null=%d", pw == NULL);
	pw = getpwnam("root\n");
	emit("U8newline null=%d", pw == NULL);
	pw = getpwnam("Root");
	emit("U9mixed-case null=%d", pw == NULL);
	gr = getgrgid(0);
	if (gr != NULL) {
		size_t i;

		snprintf(tmp, sizeof(tmp), "%s", gr->gr_name);
		for (i = 0; tmp[i] != '\0'; i++)
			if (tmp[i] >= 'a' && tmp[i] <= 'z')
				tmp[i] = (char)(tmp[i] - 'a' + 'A');
		gr = getgrnam(tmp);
		emit("U10gr-upper null=%d", gr == NULL);
	}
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

	if (want('A')) fork_run("A", gai_errors);
	if (want('B')) fork_run("B", netdb_r_variants);
	if (want('C')) fork_run("C", pw_iter);
	if (want('C')) fork_run("C", gr_iter);
	if (want('D')) fork_run("D", groups_matrix);
	if (want('E')) fork_run("E", id_caches);
	if (want('F')) fork_run("F", if_invariants);
	if (want('G')) fork_run("G", inet_edges);
	if (want('H')) fork_run("H", hstr_all);
	if (want('H')) fork_run("H20herror", herr_forms);
	if (want('I')) fork_run("I", dn_edges);
	if (want('J')) fork_run("J", ns_edges);
	if (want('K')) fork_run("K", netdb_files);
	if (want('L')) fork_run("L", ethers_errors);
	if (want('M')) fork_run("M", uuid_edges);
	if (want('N')) fork_run("N", netdb_r_more);
	if (want('O')) fork_run("O", gai_gni_corners);
	if (want('P')) fork_run("P", netdb_aliases);
	if (want('P')) fork_run("P30", host_iter);
	if (want('Q')) fork_run("Q", if_roundtrip);
	if (want('Q')) fork_run("Q40", if_edges);
	if (want('R')) fork_run("R", inet_more);
	if (want('S')) fork_run("S", ns_flag_edges);
	if (want('S')) fork_run("S10", ns_parser_edges);
	if (want('S')) fork_run("S40", res_opt_more);
	if (want('T')) fork_run("T", wrap_presence);
	if (want('T')) fork_run("T1", netgroup_miss);
	if (want('T')) fork_run("T2", uuid_more);
	if (want('T')) fork_run("T3", id_cache_ptrs);
	if (want('U')) fork_run("U", pw_malformed);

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
			fprintf(stderr, "C296: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C296-CHECK FAIL extra golden line %zu\n", n + 1);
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
					fprintf(stderr, "C296-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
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
			fprintf(stderr, "C296-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			strlcat(ids, bad ? ",count" : "count", sizeof(ids));
			bad = 1;
		}
		if (bad) {
			printf("C296-CHECK FAIL n=%d ids=%s\n", bad, ids);
			return 1;
		}
		printf("C296-CHECK PASS %zu\n", n);
	}
	return 0;
}
