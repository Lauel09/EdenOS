/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C311: libsystem_info breadth 22 parity probe.
 *
 * Successor of C305.  New families, all host-pinned:
 *   A  passwd/group enumeration: setpwent/getpwent/endpwent, rewind,
 *      getpwent after endpwent, getgrnam self consistency, gr_mem.
 *   B  getgrouplist buffer edges and membership uuid round trips.
 *   C  netdb named lookups (protocol/service) and pwd/grp _r buffers.
 *   D  netent/protoent/servent iteration: stayopen continuation, named
 *      lookup keeps the iterator position, setservent rewinds, after end.
 *   E  getaddrinfo flag corners not pinned by C305.
 *   F  gethostbyname2/gethostbyaddr family and hostent edges.
 *   G  netgroup long names and post-end state.
 *   H  dnsinfo/mdns presence.
 *   I  ifaddrs/if_nameindex churn and fork consistency.
 *   J  fork safety of the pwent/service iterators and lookups.
 *   K  concurrent lookups across threads equal to the serial reference.
 *   L  uuid/ether_addr leftovers.
 *   M  symbol presence matrix.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/ethernet.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <grp.h>
#include <pwd.h>
#include <uuid/uuid.h>
#include <membership.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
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
		fprintf(stderr, "C311: out of memory\n");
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

static void
sym_one(const char *label, const char *name)
{
	void *p;

	dlerror();
	p = dlsym(RTLD_DEFAULT, name);
	emit("%s %s=%d", label, name, p != NULL);
}

/*
 * A: passwd/group enumeration.
 */

static char pw_names[512][64];
static char gr_names[256][64];

static void
pwent_enum(void)
{
	struct passwd *p;
	unsigned long h1 = 0, h2 = 0;
	int n1 = 0, n2 = 0, names_ok = 1, lookups_ok = 1, i;
	int after_end = -1, after_same = -1;

	setpwent();
	while ((p = getpwent()) != NULL && n1 < 512) {
		if (p->pw_name == NULL || p->pw_name[0] == '\0') {
			names_ok = 0;
		} else {
			snprintf(pw_names[n1], sizeof(pw_names[0]), "%s", p->pw_name);
			h1 = fnv(h1, p->pw_name);
			n1++;
			continue;
		}
		n1++;
	}
	endpwent();
	p = getpwent();
	after_end = p != NULL;
	if (p != NULL && n1 > 0)
		after_same = strcmp(p->pw_name, pw_names[0]) == 0;
	endpwent();
	setpwent();
	while ((p = getpwent()) != NULL && n2 < 512) {
		h2 = fnv(h2, p->pw_name);
		n2++;
	}
	endpwent();
	for (i = 0; i < n1; i++) {
		struct passwd *q = getpwnam(pw_names[i]);

		if (q == NULL || q->pw_name == NULL ||
		    strcmp(q->pw_name, pw_names[i]) != 0)
			lookups_ok = 0;
	}
	emit("A0pwent count_gt0=%d rewind_same=%d names_ok=%d lookups_ok=%d after_end_restart=%d first_same=%d",
	    n1 > 0, n1 == n2 && h1 == h2, names_ok, lookups_ok, after_end,
	    after_same);
}

static void
grent_enum(void)
{
	struct group *g;
	unsigned long h1 = 0, h2 = 0;
	int n1 = 0, n2 = 0, names_ok = 1, mem_ok = 1, lookups_ok = 1, i;

	setgrent();
	while ((g = getgrent()) != NULL && n1 < 256) {
		if (g->gr_name == NULL || g->gr_name[0] == '\0') {
			names_ok = 0;
		} else {
			snprintf(gr_names[n1], sizeof(gr_names[0]), "%s", g->gr_name);
			h1 = fnv(h1, g->gr_name);
		}
		if (g->gr_mem == NULL) {
			mem_ok = 0;
		} else {
			int k, last = -1;

			for (k = 0; g->gr_mem[k] != NULL && k < 100000; k++) {
				if (g->gr_mem[k][0] == '\0') mem_ok = 0;
				last = k;
			}
			if (last > 100000) mem_ok = 0;
		}
		n1++;
	}
	endgrent();
	setgrent();
	(void)getgrent();
	(void)getgrent();
	(void)getgrent();
	setgrent();
	while ((g = getgrent()) != NULL && n2 < 256) {
		h2 = fnv(h2, g->gr_name);
		n2++;
	}
	endgrent();
	for (i = 0; i < n1; i++) {
		struct group *q = getgrnam(gr_names[i]);

		if (q == NULL || q->gr_name == NULL ||
		    strcmp(q->gr_name, gr_names[i]) != 0)
			lookups_ok = 0;
	}
	emit("A1grent count_gt0=%d rewind_same=%d names_ok=%d mem_ok=%d lookups_ok=%d",
	    n1 > 0, n1 == n2 && h1 == h2, names_ok, mem_ok, lookups_ok);
}

static void
pwent_grent_interleave(void)
{
	struct passwd *p1;
	struct group *g1;

	setpwent();
	p1 = getpwent();
	setgrent();
	g1 = getgrent();
	endgrent();
	endpwent();
	emit("A2interleave p1=%d g1=%d", p1 != NULL, g1 != NULL);
}

/*
 * B: getgrouplist and membership.
 */

static int
gid_in(const gid_t *b, int n, gid_t g)
{
	int i;

	for (i = 0; i < n; i++)
		if (b[i] == g) return 1;
	return 0;
}

static void
grouplist_edges(void)
{
	gid_t buf[128], b0[2];
	int n, rc, has0, hasbase;

	n = 128;
	rc = getgrouplist("root", 0, buf, &n);
	has0 = gid_in(buf, n < 128 ? n : 128, 0);
	emit("B0root rc=%d n_ge1=%d has0=%d fits=%d", rc, n >= 1, has0,
	    n <= 128);
	n = 1;
	rc = getgrouplist("root", 0, buf, &n);
	emit("B1small rc=%d n_ge1=%d", rc, n >= 1);
	n = 0;
	rc = getgrouplist("root", 0, b0, &n);
	emit("B2zero rc=%d n_ge1=%d", rc, n >= 1);
	n = 128;
	rc = getgrouplist("no-such-user-c311", 4242, buf, &n);
	hasbase = gid_in(buf, n < 128 ? n : 128, 4242);
	emit("B3unknown rc=%d has4242=%d", rc, hasbase);
	n = 128;
	rc = getgrouplist("root", 12345, buf, &n);
	emit("B4basegid rc=%d has12345=%d has0=%d", rc,
	    gid_in(buf, n < 128 ? n : 128, 12345), gid_in(buf, n < 128 ? n : 128, 0));
}

static void
membership_edges(void)
{
	uuid_t u, u2, g, g2, syn;
	id_t id = -1;
	int type = -1, rc, ismem = -1;

	memset(u, 0, sizeof(u));
	rc = mbr_uid_to_uuid(0, u);
	rc |= mbr_uid_to_uuid(0, u2);
	emit("B10uid rc=%d same=%d nonnull=%d", rc, memcmp(u, u2, 16) == 0,
	    !uuid_is_null(u));
	rc = mbr_uuid_to_id(u, &id, &type);
	emit("B11uuid-id rc=%d id0=%d type_uid=%d", rc, id == 0,
	    type == ID_TYPE_UID);
	rc = mbr_gid_to_uuid(0, g);
	rc |= mbr_check_membership(u, g, &ismem);
	emit("B12member rc=%d ismem=%d", rc, ismem);
	memset(syn, 0xAB, sizeof(syn));
	rc = mbr_gid_to_uuid((gid_t)4000000000u, syn);
	ismem = -1;
	rc |= mbr_check_membership(u, syn, &ismem);
	emit("B13unknown rc=%d ismem=%d", rc, ismem);
	rc = mbr_gid_to_uuid(0, g2);
	emit("B14gid-repeat rc=%d same=%d", rc, memcmp(g, g2, 16) == 0);
}

/*
 * C: netdb named lookups and _r buffers.
 */

static void
netdb_named(void)
{
	struct protoent *pe;
	struct servent *se;
	struct passwd pw, *out;
	struct group gr, *gout;
	char buf[1024];
	size_t szs[] = { 2, 64, 128, 256 };
	size_t i;

	pe = getprotobyname("tcp");
	emit("C0proto-tcp ok=%d num6=%d", pe != NULL,
	    pe != NULL && pe->p_proto == 6);
	pe = getprotobynumber(6);
	emit("C1proto-6 ok=%d name_tcp=%d", pe != NULL,
	    pe != NULL && strcmp(pe->p_name, "tcp") == 0);
	pe = getprotobyname("udp");
	emit("C2proto-udp ok=%d num17=%d", pe != NULL,
	    pe != NULL && pe->p_proto == 17);
	pe = getprotobyname("no-such-proto-c311");
	emit("C3proto-miss null=%d", pe == NULL);
	pe = getprotobynumber(-1);
	emit("C4proto-neg null=%d", pe == NULL);
	se = getservbyname("domain", "udp");
	emit("C5serv-domain ok=%d port53=%d udp=%d", se != NULL,
	    se != NULL && ntohs(se->s_port) == 53,
	    se != NULL && strcmp(se->s_proto, "udp") == 0);
	se = getservbyport(htons(53), "udp");
	emit("C6serv-53 ok=%d domain=%d", se != NULL,
	    se != NULL && strcmp(se->s_name, "domain") == 0);
	se = getservbyname("http", NULL);
	emit("C7serv-http-noproto ok=%d", se != NULL);
	se = getservbyname("no-such-service-c311", "tcp");
	emit("C8serv-miss null=%d", se == NULL);
	for (i = 0; i < sizeof(szs) / sizeof(szs[0]); i++) {
		out = (struct passwd *)0x1;
		errno = 0;
		int rc = getpwnam_r("root", &pw, buf, szs[i], &out);

		emit("C10pwnam-r-%zu rc=%d out=%d errno=%d", szs[i], rc,
		    out != NULL, errno);
	}
	gout = (struct group *)0x1;
	errno = 0;
	emit("C11grnam-r-2 rc=%d out=%d errno=%d",
	    getgrnam_r("wheel", &gr, buf, 2, &gout), gout != NULL, errno);
	gout = (struct group *)0x1;
	errno = 0;
	emit("C12grnam-r-64 rc=%d out=%d errno=%d",
	    getgrnam_r("wheel", &gr, buf, 64, &gout), gout != NULL, errno);
}

/*
 * D: netdb iteration.
 */

static char serv_names[512][64];
static int serv_n;

static int
serv_collect(void)
{
	struct servent *se;

	serv_n = 0;
	setservent(0);
	while ((se = getservent()) != NULL && serv_n < 512) {
		snprintf(serv_names[serv_n], sizeof(serv_names[0]), "%s", se->s_name);
		serv_n++;
	}
	endservent();
	return serv_n;
}

static void
netdb_iter(void)
{
	struct servent *se;
	struct protoent *pe;
	int n;

	n = serv_collect();
	setservent(0);
	(void)getservent();
	(void)getservbyname("domain", "udp");
	se = getservent();
	emit("D0serv-named-keeps-pos same=%d", se != NULL && n > 1 &&
	    strcmp(se->s_name, serv_names[1]) == 0);
	endservent();

	setservent(1);
	(void)getservent();
	endservent();
	se = getservent();
	emit("D1serv-stayopen continues=%d", se != NULL);
	endservent();

	setservent(0);
	(void)getservent();
	setservent(0);
	se = getservent();
	emit("D2serv-set-rewinds same=%d", se != NULL && n > 0 &&
	    strcmp(se->s_name, serv_names[0]) == 0);
	endservent();

	setservent(0);
	(void)getservent();
	endservent();
	se = getservent();
	emit("D3serv-after-end restarts=%d same_first=%d", se != NULL,
	    se != NULL && n > 0 && strcmp(se->s_name, serv_names[0]) == 0);
	endservent();

	setprotoent(1);
	(void)getprotoent();
	endprotoent();
	pe = getprotoent();
	emit("D4proto-stayopen continues=%d", pe != NULL);
	endprotoent();
}

/*
 * E: getaddrinfo corners.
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
gai_corners(void)
{
	struct addrinfo hints, *res = NULL;

	gai_one("E0numhost-name", "localhost", "80", AF_INET, 0, 0,
	    AI_NUMERICHOST);
	gai_one("E1numhost-num", "127.0.0.1", "80", AF_INET, 0, 0,
	    AI_NUMERICHOST);
	gai_one("E2numserv-name", "127.0.0.1", "http", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICSERV);
	gai_one("E3mapped-alone", "127.0.0.1", "80", AF_INET6, 0, 0,
	    AI_V4MAPPED);
	gai_one("E4all-alone", "127.0.0.1", "80", AF_INET6, 0, 0, AI_ALL);
	gai_one("E5unix-family", "127.0.0.1", "80", AF_UNIX, 0, 0, 0);
	gai_one("E6null-node-nopassive", NULL, "80", AF_INET, 0, 0, 0);
	gai_one("E7null-node-unspec", NULL, "80", AF_UNSPEC, 0, 0, 0);
	gai_one("E8serv-65536", "127.0.0.1", "65536", AF_INET, 0, 0, 0);
	gai_one("E9serv-neg", "127.0.0.1", "-1", AF_INET, 0, 0, 0);
	gai_one("E10canon-hostname", "localhost", "80", AF_INET, SOCK_STREAM, 0,
	    AI_CANONNAME);
	gai_one("E11raw-icmp-null", "127.0.0.1", NULL, AF_INET, SOCK_RAW,
	    IPPROTO_ICMP, 0);
	gai_one("E12v6node-v4fam", "::1", "80", AF_INET, SOCK_STREAM, 0, 0);
	gai_one("E13both-numeric", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	gai_one("E14zero-flags-v6", "::1", "80", AF_INET6, SOCK_DGRAM,
	    IPPROTO_UDP, 0);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_flags = AI_CANONNAME | AI_NUMERICHOST;
	if (getaddrinfo("192.0.2.1", "80", &hints, &res) == 0) {
		emit("E20canon-text %s", tok(res->ai_canonname));
		freeaddrinfo(res);
	} else {
		emit("E20canon-text rc-fail");
	}
}

/*
 * F: gethostbyname2 and hostent edges.
 */

static void
host_one(const char *label, const char *name, int af, int with_errno)
{
	struct hostent *h = gethostbyname2(name, af);
	int alias_term = -1, addr_term = -1, naddr = -1, k;

	if (h != NULL) {
		alias_term = h->h_aliases != NULL;
		if (alias_term)
			for (k = 0; h->h_aliases[k] != NULL; k++) ;
		addr_term = h->h_addr_list != NULL;
		if (addr_term) {
			for (k = 0; h->h_addr_list[k] != NULL; k++) ;
			naddr = k;
		}
	}
	emit("%s ok=%d type=%d len=%d naddr=%d alias_term=%d name=%s herr=%d",
	    label, h != NULL, h != NULL ? h->h_addrtype : -1,
	    h != NULL ? h->h_length : -1, naddr, alias_term,
	    h != NULL ? tok(h->h_name) : "-", h == NULL ? h_errno : -1);
}

static void
addr_one(const char *label, const void *addr, socklen_t len, int af)
{
	struct hostent *h = gethostbyaddr(addr, len, af);
	int k, naddr = -1;

	if (h != NULL) {
		for (k = 0; h->h_addr_list[k] != NULL; k++) ;
		naddr = k;
	}
	emit("%s ok=%d type=%d len=%d naddr=%d name_nonempty=%d", label,
	    h != NULL, h != NULL ? h->h_addrtype : -1,
	    h != NULL ? h->h_length : -1, naddr,
	    h != NULL && h->h_name != NULL && h->h_name[0] != '\0');
}

static void
host_edges(void)
{
	struct in_addr a4;
	struct in6_addr a6;
	char longname[300];
	int i;

	host_one("F0localhost-v4", "localhost", AF_INET, 0);
	host_one("F1localhost-v6", "localhost", AF_INET6, 0);
	host_one("F2localhost-unspec", "localhost", AF_UNSPEC, 1);
	host_one("F3num-v4", "127.0.0.1", AF_INET, 0);
	host_one("F4num-v6", "::1", AF_INET6, 0);
	host_one("F5num-v4-v6fam", "127.0.0.1", AF_INET6, 1);
	host_one("F6localhost-link", "localhost", AF_LINK, 1);
	host_one("F7empty", "", AF_INET, 1);
	host_one("F8upper", "LOCALHOST", AF_INET, 1);
	for (i = 0; i < 250; i++) longname[i] = 'a' + (i % 26);
	longname[250] = '\0';
	host_one("F10long250", longname, AF_INET, 1);
	longname[255] = '\0';
	host_one("F11long255", longname, AF_INET, 1);
	longname[256] = '\0';
	host_one("F12long256", longname, AF_INET, 1);

	inet_pton(AF_INET, "127.0.0.1", &a4);
	inet_pton(AF_INET6, "::1", &a6);
	addr_one("F20addr-v4", &a4, 4, AF_INET);
	addr_one("F21addr-v4-short", &a4, 2, AF_INET);
	addr_one("F22addr-v6", &a6, 16, AF_INET6);
	addr_one("F23addr-v4-v6fam", &a4, 4, AF_INET6);
}

/*
 * G: netgroup long names.
 */

static void
netgroup_long(void)
{
	char lng[1025];
	char *host = NULL, *user = NULL, *domain = NULL;
	int rc;

	memset(lng, 'a', sizeof(lng) - 1);
	lng[sizeof(lng) - 1] = '\0';
	emit("G0innetgr-long %d", innetgr(lng, lng, lng, lng));
	setnetgrent("no-such-netgroup-c311");
	host = user = domain = NULL;
	rc = getnetgrent(&host, &user, &domain);
	emit("G1miss rc=%d all_null=%d", rc,
	    host == NULL && user == NULL && domain == NULL);
	endnetgrent();
	rc = getnetgrent(&host, &user, &domain);
	emit("G2after-end rc=%d", rc);
	endnetgrent();
	emit("G3innetgr-null-host %d", innetgr("no-such-netgroup-c311", NULL,
	    "u", "d"));
}

/*
 * H: dnsinfo/mdns presence.
 */

static void
dns_presence(void)
{
	sym_one("H0sym", "dns_configuration_copy");
	sym_one("H1sym", "dns_configuration_free");
	sym_one("H2sym", "dns_configuration_notify_key");
	sym_one("H3sym", "mdns_addrinfo");
}

/*
 * I: ifaddrs/if_nameindex churn.
 */

static unsigned long
ifa_hash(struct ifaddrs *ifa, int *count)
{
	struct ifaddrs *p;
	unsigned long h = 0;
	int n = 0;

	for (p = ifa; p != NULL; p = p->ifa_next) {
		char fam[16];

		snprintf(fam, sizeof(fam), "|%d|%x|", p->ifa_addr != NULL ?
		    p->ifa_addr->sa_family : -1, (unsigned)p->ifa_flags);
		h = fnv(h, p->ifa_name != NULL ? p->ifa_name : "-");
		h = fnv(h, fam);
		n++;
	}
	*count = n;
	return h;
}

static void
if_churn(void)
{
	struct ifaddrs *a;
	unsigned long h[8];
	int n[8], i, same = 1, ok = 1;
	struct if_nameindex *x, *y;
	unsigned int idx;
	int stable = 1;

	for (i = 0; i < 8; i++) {
		a = NULL;
		if (getifaddrs(&a) != 0) {
			ok = 0;
			h[i] = 0;
			n[i] = 0;
			continue;
		}
		h[i] = ifa_hash(a, &n[i]);
		freeifaddrs(a);
	}
	for (i = 1; i < 8; i++)
		if (h[i] != h[0] || n[i] != n[0]) same = 0;
	emit("I0ifaddrs churn_same=%d ok=%d nonempty=%d", same, ok, n[0] > 0);

	x = if_nameindex();
	y = if_nameindex();
	{
		int eq = 1, term = 1;
		struct if_nameindex *e, *f;

		if (x != NULL && y != NULL) {
			e = x;
			f = y;
			while ((e->if_index != 0 || e->if_name != NULL) &&
			    (f->if_index != 0 || f->if_name != NULL)) {
				if (e->if_index != f->if_index ||
				    e->if_name == NULL || f->if_name == NULL ||
				    strcmp(e->if_name, f->if_name) != 0)
					eq = 0;
				e++;
				f++;
			}
			if ((e->if_index != 0 || e->if_name != NULL) ||
			    (f->if_index != 0 || f->if_name != NULL))
				term = 0;
		}
		emit("I1nameindex interleaved_same=%d term=%d", eq, term);
	}
	if (x != NULL) if_freenameindex(x);
	if (y != NULL) if_freenameindex(y);

	idx = if_nametoindex("lo0");
	for (i = 0; i < 100; i++)
		if (if_nametoindex("lo0") != idx) stable = 0;
	emit("I2nametoindex stable=%d nonzero=%d", stable, idx != 0);
}

/*
 * J: fork safety.
 */

static void
fork_safety(void)
{
	struct passwd *p1, *p2;
	struct servent *s1, *s2;
	pid_t pid;
	int st, child_ok = 0, parent_ok = 0;

	setpwent();
	p1 = getpwent();
	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		p2 = getpwent();

		_exit(p2 != NULL && p1 != NULL &&
		    strcmp(p1->pw_name, p2->pw_name) != 0 ? 0 : 1);
	}
	waitpid(pid, &st, 0);
	child_ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
	p2 = getpwent();
	parent_ok = p2 != NULL && p1 != NULL &&
	    strcmp(p1->pw_name, p2->pw_name) != 0;
	endpwent();
	emit("J0fork-pwent child_advances=%d parent_advances=%d", child_ok,
	    parent_ok);

	setservent(0);
	s1 = getservent();
	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		s2 = getservent();
		_exit(s2 != NULL && s1 != NULL &&
		    strcmp(s1->s_name, s2->s_name) != 0 ? 0 : 1);
	}
	waitpid(pid, &st, 0);
	child_ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
	s2 = getservent();
	parent_ok = s2 != NULL && s1 != NULL &&
	    strcmp(s1->s_name, s2->s_name) != 0;
	endservent();
	emit("J1fork-servent child_advances=%d parent_advances=%d", child_ok,
	    parent_ok);

	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		struct passwd *c = getpwnam("root");

		_exit(c != NULL && c->pw_uid == 0 ? 0 : 1);
	}
	waitpid(pid, &st, 0);
	{
		struct passwd *n = getpwnam("nobody");
		struct passwd *r = getpwnam("root");

		emit("J2fork-lookup child_ok=%d parent_ok=%d",
		    WIFEXITED(st) && WEXITSTATUS(st) == 0,
		    n != NULL && r != NULL && r->pw_uid == 0);
	}
}

/*
 * K: concurrent lookups.
 */

static void *
thread_pw(void *arg)
{
	int i, bad = 0;

	(void)arg;
	for (i = 0; i < 200; i++) {
		struct passwd *p = getpwnam("root");

		if (p == NULL || p->pw_uid != 0 || strcmp(p->pw_name, "root") != 0)
			bad++;
	}
	return (void *)(long)bad;
}

static void *
thread_gai(void *arg)
{
	struct addrinfo hints, *res;
	int i, bad = 0;
	struct sockaddr_in *s4;

	(void)arg;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	for (i = 0; i < 100; i++) {
		res = NULL;
		if (getaddrinfo("127.0.0.1", "80", &hints, &res) != 0 ||
		    res == NULL) {
			bad++;
			continue;
		}
		s4 = (struct sockaddr_in *)res->ai_addr;
		if (ntohs(s4->sin_port) != 80 || res->ai_family != AF_INET ||
		    res->ai_next != NULL)
			bad++;
		freeaddrinfo(res);
	}
	return (void *)(long)bad;
}

static void *
thread_serv(void *arg)
{
	int i, bad = 0;

	(void)arg;
	for (i = 0; i < 200; i++) {
		struct servent *s = getservbyname("domain", "udp");

		if (s == NULL || ntohs(s->s_port) != 53)
			bad++;
	}
	return (void *)(long)bad;
}

static void
concurrent(void)
{
	pthread_t t[6];
	int i, bad = 0;
	void *r;

	for (i = 0; i < 2; i++)
		pthread_create(&t[i], NULL, thread_pw, NULL);
	for (i = 2; i < 5; i++)
		pthread_create(&t[i], NULL, thread_gai, NULL);
	pthread_create(&t[5], NULL, thread_serv, NULL);
	for (i = 0; i < 6; i++) {
		pthread_join(t[i], &r);
		bad += (int)(long)r;
	}
	emit("K0threads bad=%d", bad);
}

/*
 * L: uuid/ether_addr leftovers.
 */

static void
uuid_ether(void)
{
	uuid_t a, b;
	uuid_string_t lo, up;
	struct ether_addr ea, *ep;
	char name[64];
	int rc, v;

	uuid_clear(a);
	emit("L0clear null=%d", uuid_is_null(a));
	uuid_generate_random(a);
	uuid_unparse_lower(a, lo);
	uuid_unparse_upper(a, up);
	rc = uuid_parse(lo, b);
	emit("L1random lower_rt=%d upper_rt=%d same=%d", rc == 0,
	    uuid_parse(up, b) == 0, uuid_compare(a, b) == 0);
	uuid_copy(b, a);
	emit("L2copy same=%d", uuid_compare(a, b) == 0);
	uuid_generate_time(a);
	v = ((unsigned char *)a)[6] >> 4;
	emit("L3time version=%d", v);
	uuid_unparse(a, lo);
	emit("L4unparse len16=%d", strlen(lo) == 36);

	ep = ether_aton("0:1:2:3:4:5");
	emit("L10aton ok=%d ntoa=%s", ep != NULL,
	    ep != NULL ? tok(ether_ntoa(ep)) : "-");
	ep = ether_aton("00:11:22:33:44:55");
	emit("L11aton2 ok=%d ntoa=%s", ep != NULL,
	    ep != NULL ? tok(ether_ntoa(ep)) : "-");
	emit("L12aton-bad zz=%d empty=%d short=%d long=%d",
	    ether_aton("zz") == NULL, ether_aton("") == NULL,
	    ether_aton("1:2:3") == NULL, ether_aton("1:2:3:4:5:6:7") == NULL);
	memset(&ea, 0, sizeof(ea));
	rc = ether_hostton("localhost", &ea);
	emit("L13hostton rc_nonzero=%d", rc != 0);
	rc = ether_line("0:1:2:3:4:5 myhost", &ea, name);
	emit("L14line rc=%d name=%s", rc, tok(name));
}

/*
 * M: symbol presence.
 */

static const char *sym_pw[] = {
	"getpwent", "setpwent", "endpwent", "getpwuid", "getpwnam",
	"getpwuid_r", "getpwnam_r", "getpwuuid", "getpwuuid_r", NULL
};
static const char *sym_gr[] = {
	"getgrent", "setgrent", "endgrent", "getgrgid", "getgrnam",
	"getgrgid_r", "getgrnam_r", "getgruuid", "getgruuid_r", NULL
};
static const char *sym_netdb[] = {
	"getnetent", "setnetent", "endnetent", "getnetbyname", "getnetbyaddr",
	"getprotoent", "setprotoent", "endprotoent", "getprotobyname",
	"getprotobynumber", "getservent", "setservent", "endservent",
	"getservbyname", "getservbyport", "gethostent", "sethostent",
	"endhostent", "gethostbyname", "gethostbyname2", "gethostbyaddr",
	"getaddrinfo", "freeaddrinfo", "gai_strerror", "getnameinfo",
	"getipnodebyname", "getipnodebyaddr", "freehostent", NULL
};
static const char *sym_netgr[] = {
	"setnetgrent", "getnetgrent", "endnetgrent", "innetgr", NULL
};
static const char *sym_grp[] = {
	"getgrouplist", "initgroups", NULL
};
static const char *sym_if[] = {
	"getifaddrs", "freeifaddrs", "getifmaddrs", "freeifmaddrs",
	"if_nameindex", "if_freenameindex", "if_nametoindex", "if_indextoname",
	NULL
};
static const char *sym_uuid[] = {
	"uuid_generate", "uuid_generate_random", "uuid_generate_time",
	"uuid_parse", "uuid_unparse", "uuid_unparse_lower", "uuid_unparse_upper",
	"uuid_compare", "uuid_copy", "uuid_clear", "uuid_is_null", NULL
};
static const char *sym_ether[] = {
	"ether_aton", "ether_ntoa", "ether_hostton", "ether_line",
	"ether_ntohost", NULL
};
static const char *sym_dns[] = {
	"dns_configuration_copy", "dns_configuration_free",
	"dns_configuration_notify_key", "mdns_addrinfo", NULL
};
static const char *sym_mbr[] = {
	"mbr_uid_to_uuid", "mbr_gid_to_uuid", "mbr_uuid_to_id",
	"mbr_check_membership", "mbr_check_membership_by_id", NULL
};
static const char *sym_absent[] = {
	"getpwent_r", "getgrent_r", "getnetent_r", "getprotoent_r",
	"getservent_r", "getservbyname_r", "getservbyport_r",
	"getprotobyname_r", "getprotobynumber_r", "getnetbyname_r",
	"getnetbyaddr_r", "gethostbyname2_r", NULL
};

static void
sym_matrix(void)
{
	const char *const *v;
	int i;

	for (v = sym_pw, i = 0; *v != NULL; v++, i++) sym_one("M0pw", *v);
	for (v = sym_gr, i = 0; *v != NULL; v++, i++) sym_one("M1gr", *v);
	for (v = sym_netdb, i = 0; *v != NULL; v++, i++) sym_one("M2netdb", *v);
	for (v = sym_netgr, i = 0; *v != NULL; v++, i++) sym_one("M3netgr", *v);
	for (v = sym_grp, i = 0; *v != NULL; v++, i++) sym_one("M4grp", *v);
	for (v = sym_if, i = 0; *v != NULL; v++, i++) sym_one("M5if", *v);
	for (v = sym_uuid, i = 0; *v != NULL; v++, i++) sym_one("M6uuid", *v);
	for (v = sym_ether, i = 0; *v != NULL; v++, i++) sym_one("M7ether", *v);
	for (v = sym_dns, i = 0; *v != NULL; v++, i++) sym_one("M8dns", *v);
	for (v = sym_mbr, i = 0; *v != NULL; v++, i++) sym_one("M9mbr", *v);
	for (v = sym_absent, i = 0; *v != NULL; v++, i++) sym_one("M10abs", *v);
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

	if (want('A')) fork_run("A", pwent_enum);
	if (want('A')) fork_run("A1", grent_enum);
	if (want('A')) fork_run("A2", pwent_grent_interleave);
	if (want('B')) fork_run("B", grouplist_edges);
	if (want('B')) fork_run("B1", membership_edges);
	if (want('C')) fork_run("C", netdb_named);
	if (want('D')) fork_run("D", netdb_iter);
	if (want('E')) fork_run("E", gai_corners);
	if (want('F')) fork_run("F", host_edges);
	if (want('G')) fork_run("G", netgroup_long);
	if (want('H')) fork_run("H", dns_presence);
	if (want('I')) fork_run("I", if_churn);
	if (want('J')) fork_run("J", fork_safety);
	if (want('K')) fork_run("K", concurrent);
	if (want('L')) fork_run("L", uuid_ether);
	if (want('M')) fork_run("M", sym_matrix);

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
			fprintf(stderr, "C311: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C311-CHECK FAIL extra golden line %zu\n", n + 1);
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
					fprintf(stderr, "C311-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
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
			fprintf(stderr, "C311-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			strlcat(ids, bad ? ",count" : "count", sizeof(ids));
			bad = 1;
		}
		if (bad) {
			printf("C311-CHECK FAIL n=%d ids=%s\n", bad, ids);
			return 1;
		}
		printf("C311-CHECK PASS %zu\n", n);
	}
	return 0;
}
