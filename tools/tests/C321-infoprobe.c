/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C321: libsystem_info breadth 24 parity probe.
 *
 * Successor of C316.  New families, all host-pinned:
 *   A  getpwnam_r/getpwuid_r buffer sizes, ERANGE boundary, miss shapes,
 *      NULL name/buffer in isolated children.
 *   B  getaddrinfo AI_* combinations and more EAI_* returns.
 *   C  presence matrix of the netdb _r family (none is a Darwin export).
 *   D  getservbyport protocol matching and edge ports.
 *   E  getifaddrs flag invariants (lo0 bits, ioctl agreement, family
 *      pairing, link headers, stability).
 *   F  netgroup empty/long/restart/post-end state.
 *   G  mDNS/DNS configuration symbol presence.
 *   H  directory-service edges with the service unreachable: files
 *      fallbacks, unknown ids, case, shared cache items.
 *   I  fork safety (pwent/servent/ifaddrs/membership) and threaded _r,
 *      getnameinfo and mixed lookups against serial references.
 *   J  getusershell/setusershell/endusershell invariants.
 *   K  getlogin/getlogin_r error and consistency invariants.
 *   L  ttyslot without a terminal and after stdin redirection.
 *   M  group membership corners: uuid conversions, mbr_check_membership
 *      and by-id forms for known and unknown ids.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/wait.h>
#include <sys/ioctl.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <grp.h>
#include <pwd.h>
#include <uuid/uuid.h>
#include <membership.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Private membership SPI: exported by libsystem_info, declared only in
 * membershipPriv.h (Libraries/Libsystem/libsystem_info/membership.subproj). */
extern int mbr_user_name_to_uuid(const char *name, uuid_t uu);
extern int mbr_group_name_to_uuid(const char *name, uuid_t uu);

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
		fprintf(stderr, "C321: out of memory\n");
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
sym_p(const char *n)
{
	return dlsym(RTLD_DEFAULT, n) != NULL;
}

/*
 * A: getpwnam_r/getpwuid_r buffer sizes and ERANGE.
 */

static void
pw_r_edges(void)
{
	struct passwd pr, *prr, *q;
	char buf[8192];
	int rc0, rc1, n0, n1, rcbig, eq;
	int lo, hi, mid, rcmin, rcmin1;
	int rcuid0, rcuid1, ru0, ru1, rcuidbig, ueq;
	int rcu, rcu_n, rcl, rcl_n, rcn, rcn_n;
	int err_erange, err_ok;

	prr = (struct passwd *)0x1;
	rc0 = getpwnam_r("root", &pr, buf, 0, &prr);
	n0 = prr == NULL;
	prr = (struct passwd *)0x1;
	errno = 0;
	rc1 = getpwnam_r("root", &pr, buf, 1, &prr);
	n1 = prr == NULL;
	err_erange = errno;
	prr = NULL;
	rcbig = getpwnam_r("root", &pr, buf, sizeof(buf), &prr);
	errno = 0;
	q = getpwnam("root");
	err_ok = errno;
	eq = prr != NULL && q != NULL && prr->pw_uid == q->pw_uid &&
	    prr->pw_gid == q->pw_gid && strcmp(prr->pw_name, q->pw_name) == 0 &&
	    strcmp(prr->pw_dir, q->pw_dir) == 0 &&
	    strcmp(prr->pw_shell, q->pw_shell) == 0;
	emit("A0pw-nam-r rc0=%d rc1=%d n0=%d n1=%d big=%d eq=%d errE=%d errOK=%d",
	    rc0, rc1, n0, n1, rcbig, eq, err_erange, err_ok);

	lo = 1;
	hi = sizeof(buf);
	while (lo < hi) {
		mid = (lo + hi) / 2;
		prr = NULL;
		if (getpwnam_r("root", &pr, buf, mid, &prr) == 0) hi = mid;
		else lo = mid + 1;
	}
	prr = NULL;
	rcmin = getpwnam_r("root", &pr, buf, lo, &prr);
	prr = NULL;
	rcmin1 = lo > 1 ? getpwnam_r("root", &pr, buf, lo - 1, &prr) : -1;
	emit("A1pw-bound min_ok=%d below_eq_erange=%d", rcmin == 0,
	    rcmin1 == ERANGE);

	prr = (struct passwd *)0x1;
	rcuid0 = getpwuid_r(0, &pr, buf, 0, &prr);
	ru0 = prr == NULL;
	prr = (struct passwd *)0x1;
	rcuid1 = getpwuid_r(0, &pr, buf, 1, &prr);
	ru1 = prr == NULL;
	prr = NULL;
	rcuidbig = getpwuid_r(0, &pr, buf, sizeof(buf), &prr);
	q = getpwuid(0);
	ueq = prr != NULL && q != NULL && prr->pw_uid == q->pw_uid &&
	    strcmp(prr->pw_name, q->pw_name) == 0;
	emit("A2pw-uid-r rc0=%d rc1=%d n0=%d n1=%d big=%d eq=%d",
	    rcuid0, rcuid1, ru0, ru1, rcuidbig, ueq);

	prr = NULL;
	rcu = getpwnam_r("nosuchuser4242", &pr, buf, sizeof(buf), &prr);
	rcu_n = prr == NULL;
	prr = NULL;
	rcl = getpwnam_r("", &pr, buf, sizeof(buf), &prr);
	rcl_n = prr == NULL;
	{
		char longn[600];
		memset(longn, 'a', sizeof(longn) - 1);
		longn[sizeof(longn) - 1] = '\0';
		prr = NULL;
		rcn = getpwnam_r(longn, &pr, buf, sizeof(buf), &prr);
		rcn_n = prr == NULL;
	}
	emit("A3pw-miss unknown=%d unull=%d empty=%d enull=%d long=%d lnull=%d",
	    rcu, rcu_n, rcl, rcl_n, rcn, rcn_n);

	prr = (struct passwd *)0x1;
	rcu = getpwuid_r((uid_t)-1, &pr, buf, sizeof(buf), &prr);
	emit("A4pw-uid-dash rc=%d null=%d", rcu, prr == NULL);
}

static void
pw_null_name(void)
{
	struct passwd pr, *prr = (struct passwd *)0x1;
	char buf[1024];
	int rc = getpwnam_r(NULL, &pr, buf, sizeof(buf), &prr);

	emit("A5pw-null-name rc=%d null=%d", rc, prr == NULL);
}

static void
pw_null_buf(void)
{
	struct passwd pr, *prr = (struct passwd *)0x1;
	int rc = getpwnam_r("root", &pr, NULL, 0, &prr);

	emit("A6pw-null-buf rc=%d null=%d", rc, prr == NULL);
}

/*
 * B: getaddrinfo AI_* combinations and EAI_* returns.
 */

static int
ai_count(struct addrinfo *r)
{
	int n = 0;

	for (; r != NULL && n < 1000; r = r->ai_next) n++;
	return n;
}

static int
ai_port0(struct addrinfo *r)
{
	if (r == NULL) return -1;
	if (r->ai_family == AF_INET)
		return ntohs(((struct sockaddr_in *)(void *)r->ai_addr)->sin_port);
	if (r->ai_family == AF_INET6)
		return ntohs(((struct sockaddr_in6 *)(void *)r->ai_addr)->sin6_port);
	return -2;
}

static void
gai_one(const char *label, const char *node, const char *serv, int family,
    int socktype, int proto, int flags)
{
	struct addrinfo hints, *res = NULL;
	int rc;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = proto;
	hints.ai_flags = flags;
	rc = getaddrinfo(node, serv, &hints, &res);
	emit("%s rc=%d n=%d fam0=%d port0=%d", label, rc, ai_count(res),
	    res ? res->ai_family : -1, ai_port0(res));
	if (res) freeaddrinfo(res);
}

static void
gai_flags(void)
{
	gai_one("B0v4mapped-v6fam", "127.0.0.1", "80", AF_INET6, 0, 0, AI_V4MAPPED);
	gai_one("B1v4mapped-v4fam", "127.0.0.1", "80", AF_INET, 0, 0, AI_V4MAPPED);
	gai_one("B2all-alone", "127.0.0.1", "80", AF_INET6, 0, 0, AI_ALL);
	gai_one("B3numhost-canon", "127.0.0.1", "80", AF_UNSPEC, SOCK_STREAM, 0,
	    AI_NUMERICHOST | AI_CANONNAME);
	gai_one("B4passive-node", "127.0.0.1", "80", AF_UNSPEC, SOCK_STREAM, 0,
	    AI_PASSIVE);
	gai_one("B5serv-dgram", "127.0.0.1", "http", AF_UNSPEC, SOCK_DGRAM, 0, 0);
	gai_one("B6badfam", "127.0.0.1", "80", 999, 0, 0, 0);
	gai_one("B7numserv-name", "127.0.0.1", "http", AF_UNSPEC, 0, 0,
	    AI_NUMERICSERV);

	{
		struct sockaddr_un sun;
		struct sockaddr_in6 s6;
		char host[64];
		int rc;

		memset(&sun, 0, sizeof(sun));
		sun.sun_family = AF_UNIX;
		sun.sun_len = sizeof(sun);
		rc = getnameinfo((struct sockaddr *)&sun, sizeof(sun), host,
		    sizeof(host), NULL, 0, NI_NUMERICHOST);
		emit("B8gni-unix rc=%d", rc);
		memset(&s6, 0, sizeof(s6));
		s6.sin6_len = sizeof(s6);
		s6.sin6_family = (sa_family_t)999;
		rc = getnameinfo((struct sockaddr *)&s6, sizeof(s6), host,
		    sizeof(host), NULL, 0, NI_NUMERICHOST);
		emit("B9gni-badfam rc=%d", rc);
	}
}

/*
 * C: netdb _r presence matrix.
 */

static void
r_presence(void)
{
	emit("C0sym gethostbyname2_r=%d", sym_p("gethostbyname2_r"));
	emit("C1sym gethostbyname_r=%d", sym_p("gethostbyname_r"));
	emit("C2sym gethostbyaddr_r=%d", sym_p("gethostbyaddr_r"));
	emit("C3sym gethostent_r=%d", sym_p("gethostent_r"));
	emit("C4sym getnetbyname_r=%d", sym_p("getnetbyname_r"));
	emit("C5sym getservbyport_r=%d", sym_p("getservbyport_r"));
	emit("C6sym getprotobyname_r=%d", sym_p("getprotobyname_r"));
}

/*
 * D: getservbyport protocol matching.
 */

static void
serv_one(const char *label, int port, const char *proto)
{
	struct servent *s = getservbyport(htons((uint16_t)port), proto);

	emit("%s ok=%d name=%s proto=%s port=%d", label, s != NULL,
	    tok(s ? s->s_name : NULL), tok(s ? s->s_proto : NULL),
	    s ? ntohs((uint16_t)s->s_port) : -1);
}

static void
serv_byport(void)
{
	serv_one("D0serv-53-tcp", 53, "tcp");
	serv_one("D1serv-53-udp", 53, "udp");
	serv_one("D2serv-80-tcp", 80, "tcp");
	serv_one("D3serv-80-udp", 80, "udp");
	serv_one("D4serv-53-TCP", 53, "TCP");
	serv_one("D5serv-53-bad", 53, "xyz");
	serv_one("D6serv-65535", 65535, "tcp");
	serv_one("D7serv-0", 0, "tcp");
}

/*
 * E: getifaddrs flag invariants.
 */

static void
if_flags(void)
{
	struct ifaddrs *ifs = NULL, *ifa;
	int n = 0, ioctl_bad = 0, mask_bad = 0, link_bad = 0, loop_bad = 0;
	int lo_up = 0, lo_loop = 0, lo_other = 0;
	unsigned long h1 = 0, h2 = 0;
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	int rc = getifaddrs(&ifs);

	for (ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
		struct ifreq ifr;
		int fam = ifa->ifa_addr ? ifa->ifa_addr->sa_family : -1;
		char f[64];

		n++;
		h1 = fnv(h1, ifa->ifa_name ? ifa->ifa_name : "-");
		snprintf(f, sizeof(f), "|%x|%d", (unsigned)ifa->ifa_flags, fam);
		h1 = fnv(h1, f);
		if (strcmp(ifa->ifa_name ? ifa->ifa_name : "", "lo0") == 0) {
			if (ifa->ifa_flags & IFF_UP) lo_up = 1;
			if (ifa->ifa_flags & IFF_LOOPBACK) lo_loop = 1;
			if (ifa->ifa_flags & (IFF_BROADCAST | IFF_POINTOPOINT)) lo_other = 1;
		}
		if (s >= 0 && ifa->ifa_name != NULL) {
			memset(&ifr, 0, sizeof(ifr));
			strncpy(ifr.ifr_name, ifa->ifa_name, sizeof(ifr.ifr_name) - 1);
			if (ioctl(s, SIOCGIFFLAGS, &ifr) == 0) {
				if ((ifa->ifa_flags & 0xffff) !=
				    (unsigned)(unsigned short)ifr.ifr_flags) ioctl_bad = 1;
			}
		}
		if (ifa->ifa_addr != NULL && ifa->ifa_netmask != NULL &&
		    ifa->ifa_addr->sa_family != ifa->ifa_netmask->sa_family) mask_bad = 1;
		if (fam == AF_LINK && ifa->ifa_addr != NULL) {
			struct sockaddr_dl *dl = (struct sockaddr_dl *)(void *)ifa->ifa_addr;

			if (dl->sdl_family != AF_LINK || dl->sdl_nlen >= IFNAMSIZ)
				link_bad = 1;
		}
		if ((ifa->ifa_flags & IFF_LOOPBACK) &&
		    strncmp(ifa->ifa_name ? ifa->ifa_name : "", "lo", 2) != 0)
			loop_bad = 1;
	}
	if (s >= 0) close(s);
	freeifaddrs(ifs);
	getifaddrs(&ifs);
	for (ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
		char f[64];
		int fam = ifa->ifa_addr ? ifa->ifa_addr->sa_family : -1;

		h2 = fnv(h2, ifa->ifa_name ? ifa->ifa_name : "-");
		snprintf(f, sizeof(f), "|%x|%d", (unsigned)ifa->ifa_flags, fam);
		h2 = fnv(h2, f);
	}
	freeifaddrs(ifs);
	freeifaddrs(NULL);
	emit("E0if-rc rc=%d n_gt0=%d", rc, n > 0);
	emit("E1if-lo up=%d loop=%d bcast_or_pp=%d", lo_up, lo_loop, lo_other);
	emit("E2if-ioctl match=%d", ioctl_bad == 0);
	emit("E3if-mask family_pair=%d", mask_bad == 0);
	emit("E4if-link header=%d", link_bad == 0);
	emit("E5if-loop name=%d", loop_bad == 0);
	emit("E6if-twice same=%d", h1 == h2);
}

/*
 * F: netgroup corners.
 */

static void
netgroup_new(void)
{
	char *host = NULL, *user = NULL, *dom = NULL;
	char lng[1025];

	setnetgrent("");
	emit("F0empty rc=%d", getnetgrent(&host, &user, &dom));
	emit("F1empty-repeat rc=%d", getnetgrent(&host, &user, &dom));
	endnetgrent();
	emit("F2innetgr-empty %d", innetgr("", "", "", ""));
	memset(lng, 'a', sizeof(lng) - 1);
	lng[sizeof(lng) - 1] = '\0';
	emit("F3innetgr-long %d", innetgr(lng, lng, lng, lng));
	setnetgrent(lng);
	emit("F4set-long rc=%d", getnetgrent(&host, &user, &dom));
	endnetgrent();
	emit("F5post-end rc=%d", getnetgrent(&host, &user, &dom));
	endnetgrent();
	setnetgrent("nosuch4242");
	emit("F6restart rc=%d", getnetgrent(&host, &user, &dom));
	endnetgrent();
}

/*
 * G: mDNS/DNS configuration presence.
 */

static void
mdns_presence(void)
{
	emit("G0sym mdns_addrinfo=%d", sym_p("mdns_addrinfo"));
	emit("G1sym DNSServiceQueryRecord=%d", sym_p("DNSServiceQueryRecord"));
	emit("G2sym DNSServiceGetAddrInfo=%d", sym_p("DNSServiceGetAddrInfo"));
	emit("G3sym DNSServiceProcessResult=%d", sym_p("DNSServiceProcessResult"));
	emit("G4sym dns_configuration_copy=%d", sym_p("dns_configuration_copy"));
	emit("G5sym dns_configuration_notify_key=%d",
	    sym_p("dns_configuration_notify_key"));
	emit("G6sym mdns_search=%d", sym_p("mdns_search"));
}

/*
 * H: directory-service edges (service unreachable: files fallbacks).
 */

static void
ds_edges(void)
{
	struct passwd *p = getpwnam("root");
	struct passwd *q = getpwuid(0);
	struct passwd *u, *e, *d, *nb;
	struct group *g0, *gs;
	int un_errno, un_null, e_null, d_null, nb_ok;

	un_errno = 0;
	errno = 0;
	u = getpwnam("nosuchuser4242");
	un_errno = errno;
	un_null = u == NULL;
	e = getpwnam("");
	e_null = e == NULL;
	d = getpwuid((uid_t)-1);
	d_null = d == NULL;
	nb = getpwnam("nobody");
	nb_ok = nb != NULL && nb->pw_uid == (uid_t)-2;
	g0 = getgrgid(0);
	gs = getgrnam("wheel");
	emit("H0ds-root name=%s uid=%d gid=%d", tok(p ? p->pw_name : NULL),
	    p ? p->pw_uid : -1, p ? p->pw_gid : -1);
	emit("H1ds-uid0 name_eq=%d ptr_same=%d", p != NULL && q != NULL &&
	    strcmp(p->pw_name, q->pw_name) == 0, p != NULL && p == q);
	emit("H2ds-unknown null=%d errno=%d", un_null, un_errno);
	emit("H3ds-empty null=%d", e_null);
	emit("H4ds-gr ok=%d bygid=%d byname=%d", g0 != NULL && gs != NULL,
	    g0 != NULL, gs != NULL);
	emit("H5ds-uid-dash null=%d", d_null);
	emit("H6ds-nobody ok=%d gr0=%s", nb_ok, tok(g0 ? g0->gr_name : NULL));
}

/*
 * I: fork safety and concurrency.
 */

static int
fork_probe_child(int what)
{
	int fds[2];
	pid_t pid;
	char c = '0';
	int ok = 0;

	if (pipe(fds) != 0) return -1;
	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		struct passwd *p;
		struct servent *s;
		struct ifaddrs *ifs = NULL;

		close(fds[0]);
		switch (what) {
		case 0:
			p = getpwent();
			ok = p != NULL;
			break;
		case 1:
			s = getservent();
			ok = s != NULL;
			break;
		case 2:
			ok = getifaddrs(&ifs) == 0 && ifs != NULL;
			freeifaddrs(ifs);
			break;
		default:
			{
				uid_t id = -1;
				int type = -1;
				uuid_t r;

				ok = mbr_uid_to_uuid(0, r) == 0 &&
				    mbr_uuid_to_id(r, &id, &type) == 0 &&
				    id == 0 && type == 0;
			}
			break;
		}
		c = ok ? '1' : '0';
		(void)!write(fds[1], &c, 1);
		_exit(0);
	}
	close(fds[1]);
	(void)!read(fds[0], &c, 1);
	close(fds[0]);
	waitpid(pid, NULL, 0);
	return c == '1';
}

static void
fork_conc(void)
{
	int child, parent;
	struct passwd *p;
	struct servent *s;
	struct ifaddrs *ifs = NULL;

	setpwent();
	(void)getpwent();
	child = fork_probe_child(0);
	p = getpwent();
	parent = p != NULL;
	endpwent();
	emit("I0fork-pwent child=%d parent=%d", child, parent);

	setservent(1);
	(void)getservent();
	child = fork_probe_child(1);
	s = getservent();
	parent = s != NULL;
	endservent();
	emit("I1fork-servent child=%d parent=%d", child, parent);

	(void)getifaddrs(&ifs);
	freeifaddrs(ifs);
	child = fork_probe_child(2);
	emit("I2fork-ifaddrs child=%d", child);

	{
		uuid_t r;

		(void)mbr_uid_to_uuid(0, r);
		child = fork_probe_child(3);
		emit("I3fork-mbr child=%d", child);
	}}

struct targ {
	int kind;
	int bad;
};

static void *
thread_fn(void *v)
{
	struct targ *a = v;
	int i;

	for (i = 0; i < 50; i++) {
		if (a->kind == 0) {
			struct passwd pr, *prr = NULL;
			char buf[1024];
			struct group gr, *grr = NULL;
			char gbuf[8192];

			if (getpwnam_r("root", &pr, buf, sizeof(buf), &prr) != 0 ||
			    prr == NULL || prr->pw_uid != 0) a->bad++;
			if (getgrgid_r(0, &gr, gbuf, sizeof(gbuf), &grr) != 0 ||
			    grr == NULL || grr->gr_gid != 0) a->bad++;
		} else if (a->kind == 1) {
			struct sockaddr_in sin;
			char host[64], serv[32];

			memset(&sin, 0, sizeof(sin));
			sin.sin_len = sizeof(sin);
			sin.sin_family = AF_INET;
			sin.sin_port = htons(80);
			sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
			if (getnameinfo((struct sockaddr *)&sin, sizeof(sin), host,
			    sizeof(host), serv, sizeof(serv),
			    NI_NUMERICHOST | NI_NUMERICSERV) != 0 ||
			    strcmp(host, "127.0.0.1") != 0) a->bad++;
		} else {
			struct servent *s = getservbyport(htons(80), "tcp");
			struct hostent *h = gethostbyname2("localhost", AF_INET);

			if (s == NULL || ntohs((uint16_t)s->s_port) != 80) a->bad++;
			if (h == NULL) a->bad++;
		}
	}
	return NULL;
}

static void
threaded_r(void)
{
	pthread_t th[12];
	struct targ args[12];
	int i, bad = 0;

	for (i = 0; i < 12; i++) {
		args[i].kind = i % 3;
		args[i].bad = 0;
		if (pthread_create(&th[i], NULL, thread_fn, &args[i]) != 0) {
			args[i].bad = 1;
			th[i] = (pthread_t)0;
		}
	}
	for (i = 0; i < 12; i++) {
		if (th[i] != (pthread_t)0) pthread_join(th[i], NULL);
		bad += args[i].bad;
	}
	emit("I4threads bad=%d", bad);
}

/*
 * J: getusershell/setusershell/endusershell.
 */

static void
usershell_edges(void)
{
	char list1[64][256], list2[64][256];
	char *s;
	int c1 = 0, c2 = 0, i, j;
	int slash = 1, dup = 0, rewind = 1, same = 1, term;

	setusershell();
	while (c1 < 64 && (s = getusershell()) != NULL)
		snprintf(list1[c1++], sizeof(list1[0]), "%s", s);
	endusershell();
	setusershell();
	while (c2 < 64 && (s = getusershell()) != NULL)
		snprintf(list2[c2++], sizeof(list2[0]), "%s", s);
	endusershell();
	for (i = 0; i < c1; i++)
		if (list1[i][0] != '/') slash = 0;
	for (i = 0; i < c1; i++)
		for (j = i + 1; j < c1; j++)
			if (strcmp(list1[i], list1[j]) == 0) dup = 1;
	setusershell();
	for (i = 0; i < 3 && i < c1; i++) {
		s = getusershell();
		if (s == NULL || strcmp(s, list1[i]) != 0) rewind = 0;
	}
	endusershell();
	if (c1 != c2) same = 0;
	for (i = 0; same && i < c1; i++)
		if (strcmp(list1[i], list2[i]) != 0) same = 0;
	emit("J0shell n_gt0=%d slash=%d dup=%d rewind=%d stable=%d", c1 > 0,
	    slash, dup, rewind, same);

	endusershell();
	s = getusershell();
	emit("J1shell-after-end null=%d", s == NULL);

	setusershell();
	i = 0;
	while (i < 1000 && getusershell() != NULL) i++;
	term = i < 1000;
	emit("J2shell-terminates lt1000=%d", term);
	emit("J3shell-exhausted repeat_null=%d", getusershell() == NULL &&
	    getusershell() == NULL);
	endusershell();

	setusershell();
	setusershell();
	s = getusershell();
	emit("J4shell-double-set first_eq=%d", s != NULL && c1 > 0 &&
	    strcmp(s, list1[0]) == 0);
	endusershell();
	emit("J5shell-after-end-again null=%d", getusershell() == NULL);
	setusershell();
	s = getusershell();
	emit("J6shell-reopen first_eq=%d", s != NULL && c1 > 0 &&
	    strcmp(s, list1[0]) == 0);
	endusershell();
}

/*
 * K: getlogin/getlogin_r invariants.
 */

static void
login_edges(void)
{
	char buf[1024];
	char *l1 = getlogin(), *l2 = getlogin();
	int repeat = (l1 == NULL) == (l2 == NULL) &&
	    (l1 == NULL || strcmp(l1, l2) == 0);
	int r0, r1, rb, r2, rb2, rbig2;
	int consist, err0, consist2;

	errno = 0;
	r0 = getlogin_r(buf, 0);
	err0 = errno;
	r1 = getlogin_r(buf, 1);
	memset(buf, 0x5a, sizeof(buf));
	rb = getlogin_r(buf, sizeof(buf));
	consist = l1 == NULL ? rb != 0 : (rb == 0 && strcmp(buf, l1) == 0);
	r2 = getlogin_r(buf, 2);
	memset(buf, 0x5a, sizeof(buf));
	rb2 = getlogin_r(buf, sizeof(buf));
	rbig2 = getlogin_r(buf, sizeof(buf));
	consist2 = (rb2 == 0) == (rbig2 == 0);
	emit("K0login r0_nonzero=%d r1_nonzero=%d err0=%d", r0 != 0, r1 != 0, err0);
	emit("K1login big_consistent=%d", consist);
	emit("K2login repeat_same=%d", repeat);
	emit("K3login r2_nonzero=%d", r2 != 0);
	emit("K4login rbig_twice_eq=%d", rb2 == rbig2);
	emit("K5login small_then_big=%d", consist2);
}

/*
 * L: ttyslot without a terminal.
 */

static void
ttyslot_edges(void)
{
	int t1 = ttyslot(), t2 = ttyslot();

	emit("L0ttyslot nonneg=%d stable=%d", t1 >= 0, t1 == t2);
	emit("L1ttyslot notty_zero=%d", !isatty(0) ? t1 == 0 : 1);
	emit("L2ttyslot ttyname_consist=%d", (ttyname(0) != NULL) == (isatty(0) != 0));
}

static void
ttyslot_pipe(void)
{
	int fds[2];
	int t;

	if (pipe(fds) != 0) {
		emit("L3ttyslot PIPE-FAIL");
		return;
	}
	dup2(fds[0], STDIN_FILENO);
	t = ttyslot();
	emit("L3ttyslot pipe t=%d isatty=%d", t, isatty(0));
}

static void
ttyslot_devnull(void)
{
	int fd = open("/dev/null", O_RDONLY);
	int t;

	if (fd < 0) {
		emit("L4ttyslot OPEN-FAIL");
		return;
	}
	dup2(fd, STDIN_FILENO);
	t = ttyslot();
	emit("L4ttyslot devnull t=%d isatty=%d", t, isatty(0));
}

/*
 * M: group membership corners.
 */

static void
membership_edges(void)
{
	uuid_t ru, rn, gu, gn, un, ug, ux, neg;
	uid_t id;
	int type;
	int rc1, rc2, rc3, rc4, rc5, rc6;
	int rcu, idu, typeu;
	int rcg, idg, typeg;
	int rcn, idn, typen;
	char rustr[40];

	rc1 = mbr_uid_to_uuid(0, ru);
	rc2 = mbr_user_name_to_uuid("root", rn);
	rc3 = mbr_gid_to_uuid(0, gu);
	rc4 = mbr_group_name_to_uuid("wheel", gn);
	id = (uid_t)-1;
	type = -1;
	rc5 = mbr_uuid_to_id(ru, &id, &type);
	rc6 = mbr_uid_to_uuid(4242, un);
	emit("M0mbr-ids uid_eq=%d gid_eq=%d rc=%d id=%d type=%d unknown_rc=%d",
	    memcmp(ru, rn, 16) == 0, memcmp(gu, gn, 16) == 0, rc5, (int)id,
	    type, rc6);
	emit("M1mbr-rcs uid=%d name=%d gid=%d gname=%d", rc1, rc2, rc3, rc4);
	uuid_unparse_lower(ru, rustr);
	emit("M2mbr-root-uuid %s", rustr);

	id = (uid_t)-1;
	type = -1;
	rcu = mbr_uuid_to_id(un, &id, &type);
	idu = (int)id;
	typeu = type;
	id = (uid_t)-1;
	type = -1;
	rcg = mbr_gid_to_uuid(20, ug);
	rcg = mbr_uuid_to_id(ug, &id, &type);
	idg = (int)id;
	typeg = type;
	rcn = mbr_uid_to_uuid((uid_t)-1, neg);
	id = (uid_t)-1;
	type = -1;
	rcn = mbr_uuid_to_id(neg, &id, &type);
	idn = (int)id;
	typen = type;
	emit("M3mbr-synth rc=%d id=%d type=%d", rcu, idu, typeu);
	emit("M4mbr-gid-round rc=%d id=%d type=%d", rcg, idg, typeg);
	emit("M5mbr-neg-round rc=%d id=%d type=%d", rcn, idn, typen);
	{
		int r = mbr_uuid_to_id(rn, &id, &type);

		emit("M6mbr-name-round rc=%d id=%d type=%d", r, (int)id, type);
	}
	(void)ux;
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

	if (want('A')) fork_run("A0", pw_r_edges);
	if (want('A')) fork_run("A5", pw_null_name);
	if (want('A')) fork_run("A6", pw_null_buf);
	if (want('B')) fork_run("B0", gai_flags);
	if (want('C')) fork_run("C0", r_presence);
	if (want('D')) fork_run("D0", serv_byport);
	if (want('E')) fork_run("E0", if_flags);
	if (want('F')) fork_run("F0", netgroup_new);
	if (want('G')) fork_run("G0", mdns_presence);
	if (want('H')) fork_run("H0", ds_edges);
	if (want('I')) fork_run("I0", fork_conc);
	if (want('I')) fork_run("I4", threaded_r);
	if (want('J')) fork_run("J0", usershell_edges);
	if (want('K')) fork_run("K0", login_edges);
	if (want('L')) fork_run("L0", ttyslot_edges);
	if (want('L')) fork_run("L3", ttyslot_pipe);
	if (want('L')) fork_run("L4", ttyslot_devnull);
	if (want('M')) fork_run("M0", membership_edges);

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
			fprintf(stderr, "C321: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C321-CHECK FAIL extra golden line %zu\n", n + 1);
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
					fprintf(stderr, "C321-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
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
			fprintf(stderr, "C321-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			strlcat(ids, bad ? ",count" : "count", sizeof(ids));
			bad = 1;
		}
		if (bad) {
			printf("C321-CHECK FAIL n=%d ids=%s\n", bad, ids);
			return 1;
		}
		printf("C321-CHECK PASS %zu\n", n);
	}
	return 0;
}
