/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C281: libsystem_info breadth 18 parity probe.
 *
 * Successor of C272 (ethers, IPv6 ext headers, herror text, BIND name API,
 * netdb iterators, fsent/rpc, getnameinfo, ifaddrs cross-entry, gai flags,
 * servent/protoent, netdb _r ERANGE, pwuuid/gruuid, resolver wire).
 * Slices:
 *   G  getaddrinfo AI_* corners: AF_UNSPEC, socktype/protocol pairings,
 *      AI_V4MAPPED/AI_ALL combinations, AI_ADDRCONFIG, service clashes.
 *   B  gethostbyname2 family matrix and gethostbyaddr argument edges.
 *   P  netdb _r buffer edges (size 0/1/64/1024) and errno, iterator ends.
 *   M  getpwnam/getgrnam edges plus mbr uuid conversions and membership.
 *   I  ifaddrs invariants: loopback address/netmask, AF_LINK lengths,
 *      netmask family, flags/address agreement, freeifaddrs(NULL).
 *   R  resolver search-domain walk against a local UDP listener
 *      (res_nsearch order, ndots, trailing dot, RES_DNSRCH, overlong name).
 *   D  dn_comp/dn_skipname boundaries: compression, 63/64-byte labels,
 *      255-byte limits, short buffers, malformed input.
 *   H  herror remaining codes: NETDB_INTERNAL with errno, out-of-range
 *      h_errno, empty prefix.
 *   S  servent/protoent iteration edges and lookup/iterator interaction.
 *   E  ethers edges: ether_line whitespace/overlong host, _r-free forms.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#define __APPLE_USE_RFC_3542 1
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/ethernet.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <resolv.h>
#include <grp.h>
#include <pwd.h>
#include <membership.h>
#include <uuid/uuid.h>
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
		fprintf(stderr, "C281: out of memory\n");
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
 * G: getaddrinfo AI_* corners.
 */

static void
gai_list(const char *label, const char *node, const char *serv, int family,
    int socktype, int protocol, int flags)
{
	struct addrinfo hints, *res = NULL, *p;
	char list[1024] = "";
	const char *canon = "-";
	int rc, n = 0;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = protocol;
	hints.ai_flags = flags;
	rc = getaddrinfo(node, serv, &hints, &res);
	if (rc == 0) {
		if (res != NULL && res->ai_canonname != NULL) canon = tok(res->ai_canonname);
		for (p = res; p != NULL && n < 10; p = p->ai_next) {
			char host[NI_MAXHOST] = "-", port[NI_MAXSERV] = "-";
			char one[160];

			if (p->ai_addr != NULL)
				getnameinfo(p->ai_addr, p->ai_addrlen, host,
				    sizeof(host), port, sizeof(port),
				    NI_NUMERICHOST | NI_NUMERICSERV);
			snprintf(one, sizeof(one), "%s%d/%d/%d/%s/%s",
			    n ? "," : "", p->ai_family, p->ai_socktype,
			    p->ai_protocol, host, port);
			strlcat(list, one, sizeof(list));
			n++;
		}
	}
	emit("%s rc=%d n=%d canon=%s %s", label, rc, n, canon, tok(list));
	if (res != NULL) freeaddrinfo(res);
}

static void
gai_corners(void)
{
	gai_list("G0unspec4", "127.0.0.1", "80", AF_UNSPEC, 0, 0, 0);
	gai_list("G1unspec6", "::1", "80", AF_UNSPEC, 0, 0, 0);
	gai_list("G2unspechost", "localhost", "80", AF_UNSPEC, SOCK_STREAM, 0, 0);
	gai_list("G3pass-null", NULL, "80", AF_UNSPEC, 0, 0, AI_PASSIVE);
	gai_list("G4pass-stream", NULL, "80", AF_UNSPEC, SOCK_STREAM, 0, AI_PASSIVE);
	gai_list("G5pass-dgram6", NULL, "80", AF_INET6, SOCK_DGRAM, 0, AI_PASSIVE);
	gai_list("G6v4mapped", "127.0.0.1", "80", AF_INET6, 0, 0, AI_V4MAPPED);
	gai_list("G7all-only", "127.0.0.1", "80", AF_INET6, 0, 0, AI_ALL);
	gai_list("G8v4mapped-v4", "127.0.0.1", "80", AF_INET, 0, 0, AI_V4MAPPED);
	gai_list("G9lh-v4mapped", "localhost", "80", AF_INET6, 0, 0, AI_V4MAPPED);
	gai_list("G10lh-all", "localhost", "80", AF_INET6, 0, 0, AI_ALL);
	gai_list("G11domain-stream", "127.0.0.1", "domain", AF_INET, SOCK_STREAM, 0, 0);
	gai_list("G12domain-dgram", "127.0.0.1", "domain", AF_INET, SOCK_DGRAM, 0, 0);
	gai_list("G13domain-raw", "127.0.0.1", "domain", AF_INET, SOCK_RAW, 0, 0);
	gai_list("G14ssh-dgram", "127.0.0.1", "ssh", AF_INET, SOCK_DGRAM, 0, 0);
	gai_list("G15ssh-tcp-udp", "127.0.0.1", "ssh", AF_INET, SOCK_STREAM,
	    IPPROTO_UDP, 0);
	gai_list("G16proto-tcp", "127.0.0.1", "80", AF_INET, 0, IPPROTO_TCP, 0);
	gai_list("G17serv0", "127.0.0.1", "0", AF_INET, SOCK_STREAM, 0, 0);
	gai_list("G18servnull", "127.0.0.1", NULL, AF_INET, SOCK_STREAM, 0, 0);
	gai_list("G19null-null-pass", NULL, NULL, AF_INET, 0, 0, AI_PASSIVE);
	gai_list("G20numserv-svc", "127.0.0.1", "http", AF_INET, 0, 0,
	    AI_NUMERICSERV);
	gai_list("G21v6-v4-nomap", "127.0.0.1", "80", AF_INET6, 0, 0, 0);
	gai_list("G22short4", "127.1", "80", AF_UNSPEC, 0, 0, 0);
	gai_list("G23mappedtext", "::ffff:127.0.0.1", "80", AF_UNSPEC, 0, 0, 0);
	gai_list("G24pass-node", "127.0.0.1", "80", AF_INET, 0, 0, AI_PASSIVE);
	gai_list("G25addrconfig4", "127.0.0.1", "80", AF_INET, 0, 0, AI_ADDRCONFIG);
	gai_list("G26stream-proto-dgram", "127.0.0.1", "80", AF_INET, SOCK_STREAM,
	    IPPROTO_UDP, 0);
	gai_list("G27canon-host", "localhost", NULL, AF_INET, SOCK_STREAM, 0,
	    AI_CANONNAME);
	gai_list("G28lh-dgram", "localhost", NULL, AF_INET6, SOCK_DGRAM, 0, 0);
	gai_list("G29badfam", "127.0.0.1", "80", 12345, 0, 0, 0);
}

/*
 * B: gethostbyname2 family matrix and gethostbyaddr edges.
 */

static void
ghbn2_one(const char *label, const char *name, int fam)
{
	struct hostent *h;
	char a0[INET6_ADDRSTRLEN] = "-";
	int n = -1;

	h_errno = 0;
	errno = 0;
	h = gethostbyname2(name, fam);
	if (h != NULL) {
		n = alist(h->h_addr_list);
		if (n > 0 && h->h_addr_list[0] != NULL)
			inet_ntop(h->h_addrtype, h->h_addr_list[0], a0, sizeof(a0));
	}
	emit("%s fam=%d rc=%d hn=%s ht=%d hl=%d n=%d a0=%s he=%d errno=%d",
	    label, fam, h != NULL, h ? tok(h->h_name) : "-",
	    h ? h->h_addrtype : -1, h ? h->h_length : -1, n, tok(a0),
	    h_errno, errno);
}

static void
ghba_one(const char *label, const void *addr, socklen_t len, int fam)
{
	struct hostent *h;
	char a0[INET6_ADDRSTRLEN] = "-";
	int n = -1;

	h_errno = 0;
	errno = 0;
	h = gethostbyaddr(addr, len, fam);
	if (h != NULL) {
		n = alist(h->h_addr_list);
		if (n > 0 && h->h_addr_list[0] != NULL)
			inet_ntop(h->h_addrtype, h->h_addr_list[0], a0, sizeof(a0));
	}
	emit("%s fam=%d rc=%d hn=%s ht=%d hl=%d n=%d a0=%s he=%d errno=%d",
	    label, fam, h != NULL, h ? tok(h->h_name) : "-",
	    h ? h->h_addrtype : -1, h ? h->h_length : -1, n, tok(a0),
	    h_errno, errno);
}

static void
host_matrix(void)
{
	struct in_addr a4;
	struct in6_addr a6;
	uint32_t zero = 0;

	inet_pton(AF_INET, "127.0.0.1", &a4);
	inet_pton(AF_INET6, "::1", &a6);
	ghbn2_one("B0lh4", "localhost", AF_INET);
	ghbn2_one("B1lh6", "localhost", AF_INET6);
	ghbn2_one("B2lh0", "localhost", AF_UNSPEC);
	ghbn2_one("B3n4", "127.0.0.1", AF_INET);
	ghbn2_one("B4n6", "::1", AF_INET6);
	ghbn2_one("B5n4-6", "127.0.0.1", AF_INET6);
	ghbn2_one("B6n6-4", "::1", AF_INET);
	ghbn2_one("B7empty", "", AF_INET);
	ghbn2_one("B8unix", "localhost", AF_UNIX);
	ghbn2_one("B9dot", "localhost.", AF_INET);
	ghbn2_one("B10bcast", "255.255.255.255", AF_INET);
	ghbn2_one("B11zero", "0.0.0.0", AF_INET);
	ghbn2_one("B12num", "1.2.3.4", AF_INET);
	ghbn2_one("B13short", "1.2.3", AF_INET);
	ghbn2_one("B14hex", "0x7f.1", AF_INET);
	ghba_one("B20lo4", &a4, sizeof(a4), AF_INET);
	ghba_one("B21lo6", &a6, sizeof(a6), AF_INET6);
	ghba_one("B22lo4-6", &a4, sizeof(a4), AF_INET6);
	ghba_one("B23lo6-4", &a6, sizeof(a6), AF_INET);
	ghba_one("B24len0", &a4, 0, AF_INET);
	ghba_one("B25len3", &a4, 3, AF_INET);
	ghba_one("B26unix", &a4, sizeof(a4), AF_UNIX);
	ghba_one("B27zeroaddr", &zero, 4, AF_INET);
}

/*
 * P: netdb _r buffer edges and iterator ends.
 */

static void
netdb_r_edges(void)
{
	struct passwd pw, *pwr;
	struct group gr, *grr;
	char buf[1024];
	char *first1 = NULL, *first2 = NULL;
	int rc;

#define PRE_PW() do { memset(&pw, 0x5a, sizeof(pw)); memset(buf, 0x5a, sizeof(buf)); pwr = NULL; errno = 0; } while (0)
#define PRE_GR() do { memset(&gr, 0x5a, sizeof(gr)); memset(buf, 0x5a, sizeof(buf)); grr = NULL; errno = 0; } while (0)

	PRE_PW();
	rc = getpwnam_r("root", &pw, buf, 0, &pwr);
	emit("P0 pwnam-0 rc=%d res=%d errno=%d", rc, pwr != NULL, errno);
	PRE_PW();
	rc = getpwnam_r("root", &pw, buf, 1, &pwr);
	emit("P1 pwnam-1 rc=%d res=%d errno=%d", rc, pwr != NULL, errno);
	PRE_PW();
	rc = getpwnam_r("root", &pw, buf, 64, &pwr);
	emit("P2 pwnam-64 rc=%d res=%d errno=%d", rc, pwr != NULL, errno);
	PRE_PW();
	rc = getpwnam_r("root", &pw, buf, sizeof(buf), &pwr);
	emit("P3 pwnam-full rc=%d res=%d name=%s uid=%d errno=%d", rc,
	    pwr != NULL, pwr ? tok(pwr->pw_name) : "-", pwr ? pwr->pw_uid : -1,
	    errno);
	PRE_PW();
	rc = getpwuid_r(0, &pw, buf, 1, &pwr);
	emit("P4 pwuid-1 rc=%d res=%d errno=%d", rc, pwr != NULL, errno);
	PRE_PW();
	rc = getpwuid_r(0, &pw, buf, sizeof(buf), &pwr);
	emit("P5 pwuid-full rc=%d res=%d name=%s errno=%d", rc, pwr != NULL,
	    pwr ? tok(pwr->pw_name) : "-", errno);
	PRE_PW();
	rc = getpwuid_r((uid_t)-1, &pw, buf, sizeof(buf), &pwr);
	emit("P6 pwuid-neg rc=%d res=%d errno=%d", rc, pwr != NULL, errno);
	PRE_PW();
	rc = getpwuid_r(999999, &pw, buf, sizeof(buf), &pwr);
	emit("P7 pwuid-miss rc=%d res=%d errno=%d", rc, pwr != NULL, errno);
	PRE_PW();
	rc = getpwnam_r("no-such-user-c281", &pw, buf, sizeof(buf), &pwr);
	emit("P8 pwnam-miss rc=%d res=%d errno=%d", rc, pwr != NULL, errno);
	PRE_PW();
	rc = getpwnam_r(NULL, &pw, buf, sizeof(buf), &pwr);
	emit("P9 pwnam-null rc=%d res=%d errno=%d", rc, pwr != NULL, errno);
	PRE_GR();
	rc = getgrnam_r("wheel", &gr, buf, 1, &grr);
	emit("P10 grnam-1 rc=%d res=%d errno=%d", rc, grr != NULL, errno);
	PRE_GR();
	rc = getgrnam_r("wheel", &gr, buf, sizeof(buf), &grr);
	emit("P11 grnam-full rc=%d res=%d gid=%d errno=%d", rc, grr != NULL,
	    grr ? grr->gr_gid : -1, errno);
	PRE_GR();
	rc = getgrgid_r(0, &gr, buf, 1, &grr);
	emit("P12 grgid-1 rc=%d res=%d errno=%d", rc, grr != NULL, errno);
	PRE_GR();
	rc = getgrgid_r(0, &gr, buf, sizeof(buf), &grr);
	emit("P13 grgid-full rc=%d res=%d name=%s errno=%d", rc, grr != NULL,
	    grr ? tok(grr->gr_name) : "-", errno);
	PRE_GR();
	rc = getgrnam_r("no-such-group-c281", &gr, buf, sizeof(buf), &grr);
	emit("P14 grnam-miss rc=%d res=%d errno=%d", rc, grr != NULL, errno);
	PRE_GR();
	rc = getgrnam_r(NULL, &gr, buf, sizeof(buf), &grr);
	emit("P16 grnam-null rc=%d res=%d errno=%d", rc, grr != NULL, errno);

	setpwent();
	while (getpwent() != NULL) ;
	errno = 0;
	emit("P17 pw-end null=%d errno=%d", getpwent() == NULL, errno);
	endpwent();
	emit("P18 pw-after-end %d", getpwent() != NULL);
	endpwent();
	setpwent();
	{
		struct passwd *q = getpwent();

		first1 = (q != NULL && q->pw_name != NULL) ? strdup(q->pw_name) : NULL;
	}
	endpwent();
	setpwent();
	{
		struct passwd *q = getpwent();

		first2 = (q != NULL && q->pw_name != NULL) ? strdup(q->pw_name) : NULL;
	}
	endpwent();
	emit("P19 pw-restart %d", (first1 != NULL && first2 != NULL &&
	    strcmp(first1, first2) == 0) || (first1 == NULL && first2 == NULL));
	free(first1);
	free(first2);

	setgrent();
	while (getgrent() != NULL) ;
	errno = 0;
	emit("P20 gr-end null=%d errno=%d", getgrent() == NULL, errno);
	endgrent();
	emit("P21 gr-after-end %d", getgrent() != NULL);
	endgrent();
}

/*
 * M: getpwnam/getgrnam edges and mbr uuid conversions.
 */

static void
pwgr_uuid(void)
{
	struct passwd *pw;
	struct group *gr;
	uuid_t u0, g0, nil, ff, rnd, cu, cg;
	id_t id;
	int type, rc, mem;

	pw = getpwnam("root");
	emit("M0pwnam %d name=%s uid=%d gid=%d shell=%d dir=%d",
	    pw != NULL, pw ? tok(pw->pw_name) : "-", pw ? pw->pw_uid : -1,
	    pw ? pw->pw_gid : -1,
	    pw && pw->pw_shell != NULL && pw->pw_shell[0] != 0,
	    pw && pw->pw_dir != NULL && pw->pw_dir[0] != 0);
	pw = getpwuid(0);
	emit("M1pwuid %d name=%s", pw != NULL, pw ? tok(pw->pw_name) : "-");
	pw = getpwnam("no-such-user-c281");
	emit("M2miss %d", pw != NULL);
	pw = getpwnam("root ");
	emit("M3space %d", pw != NULL);
	pw = getpwnam("");
	emit("M4empty %d", pw != NULL);
	gr = getgrnam("wheel");
	emit("M5grnam %d name=%s gid=%d", gr != NULL,
	    gr ? tok(gr->gr_name) : "-", gr ? gr->gr_gid : -1);
	gr = getgrgid(0);
	emit("M6grgid %d name=%s", gr != NULL, gr ? tok(gr->gr_name) : "-");
	gr = getgrnam("no-such-group-c281");
	emit("M7grmiss %d", gr != NULL);

	memset(u0, 0, sizeof(u0));
	memset(g0, 0, sizeof(g0));
	rc = mbr_uid_to_uuid(0, u0);
	emit("M8uid0 rc=%d u=%s", rc, hex(u0, sizeof(u0)));
	rc = mbr_gid_to_uuid(0, g0);
	emit("M9gid0 rc=%d u=%s", rc, hex(g0, sizeof(g0)));
	uuid_clear(nil);
	memset(ff, 0xff, sizeof(ff));
	uuid_parse("00112233-4455-6677-8899-aabbccddeeff", rnd);
	id = -1;
	type = -1;
	rc = mbr_uuid_to_id(u0, &id, &type);
	emit("M10uuid0 rc=%d id=%d type=%d", rc, (int)id, type);
	id = -1;
	type = -1;
	rc = mbr_uuid_to_id(g0, &id, &type);
	emit("M11uuidg0 rc=%d id=%d type=%d", rc, (int)id, type);
	id = -1;
	type = -1;
	rc = mbr_uuid_to_id(nil, &id, &type);
	emit("M12nil rc=%d id=%d type=%d", rc, (int)id, type);
	id = -1;
	type = -1;
	rc = mbr_uuid_to_id(ff, &id, &type);
	emit("M13ff rc=%d id=%d type=%d", rc, (int)id, type);
	id = -1;
	type = -1;
	rc = mbr_uuid_to_id(rnd, &id, &type);
	emit("M14rnd rc=%d id=%d type=%d", rc, (int)id, type);
	uuid_copy(cu, u0);
	uuid_copy(cg, g0);
	mem = -1;
	rc = mbr_check_membership(cu, cg, &mem);
	emit("M15mem00 rc=%d m=%d", rc, mem);
	mem = -1;
	rc = mbr_check_membership(cu, nil, &mem);
	emit("M16mem0nil rc=%d m=%d", rc, mem);
	mem = -1;
	rc = mbr_check_membership(nil, cg, &mem);
	emit("M17memNil0 rc=%d m=%d", rc, mem);
	memset(u0, 0xaa, sizeof(u0));
	rc = mbr_uid_to_uuid(999999, u0);
	emit("M18uid999999 rc=%d u=%s", rc, hex(u0, sizeof(u0)));
	memset(g0, 0xaa, sizeof(g0));
	rc = mbr_gid_to_uuid(999999, g0);
	emit("M19gid999999 rc=%d u=%s", rc, hex(g0, sizeof(g0)));
}

/*
 * I: getifaddrs invariants.
 */

static void
ifaddr_invariants(void)
{
	struct ifaddrs *ifa = NULL, *p;
	int rc, n = 0, nlo = 0, nlo4 = 0;
	int bad = 0, badlo = 0, badlink = 0, badmask = 0, lo4ok = 0, lo4mask = 0;

	rc = getifaddrs(&ifa);
	emit("I0 rc=%d pos=%d", rc, ifa != NULL);
	for (p = ifa; p != NULL && n < 4096; p = p->ifa_next, n++) {
		if (p->ifa_name == NULL || p->ifa_name[0] == '\0') bad++;
		if (p->ifa_flags & IFF_LOOPBACK) nlo++;
		if (p->ifa_addr == NULL) continue;
		if (p->ifa_addr->sa_family == AF_LINK) {
			struct sockaddr_dl *sdl = (struct sockaddr_dl *)p->ifa_addr;

			if (sdl->sdl_len < offsetof(struct sockaddr_dl, sdl_data) ||
			    sdl->sdl_nlen > IFNAMSIZ ||
			    sdl->sdl_len < offsetof(struct sockaddr_dl, sdl_data) + sdl->sdl_nlen ||
			    (p->ifa_name != NULL &&
			    strncmp(sdl->sdl_data, p->ifa_name, sdl->sdl_nlen) != 0))
				badlink++;
		}
		if (p->ifa_addr->sa_family == AF_INET) {
			struct sockaddr_in *sin = (struct sockaddr_in *)p->ifa_addr;
			int islo = (ntohl(sin->sin_addr.s_addr) >> 24) == 127;

			if (islo != ((p->ifa_flags & IFF_LOOPBACK) != 0)) badlo++;
			if (islo) {
				nlo4++;
				if (sin->sin_addr.s_addr == htonl(0x7f000001)) lo4ok = 1;
				if (p->ifa_netmask != NULL &&
				    p->ifa_netmask->sa_family == AF_INET &&
				    ((struct sockaddr_in *)p->ifa_netmask)->sin_addr.s_addr ==
				    htonl(0xff000000))
					lo4mask = 1;
			}
		}
		if ((p->ifa_addr->sa_family == AF_INET ||
		    p->ifa_addr->sa_family == AF_INET6) &&
		    p->ifa_netmask != NULL &&
		    p->ifa_netmask->sa_family != p->ifa_addr->sa_family)
			badmask++;
	}
	emit("I1 any=%d lo=%d lo4=%d bad=%d badlo=%d badlink=%d badmask=%d lo4ok=%d lo4mask=%d",
	    n > 0, nlo > 0, nlo4 > 0, bad > 0, badlo > 0, badlink > 0,
	    badmask > 0, lo4ok, lo4mask);
	if (ifa != NULL) freeifaddrs(ifa);
	freeifaddrs(NULL);
	emit("I2 free-null ok");
}

/*
 * R: res_nsearch search-domain walk against a local UDP listener.
 */

static void
dns_server(int fd, int wfd)
{
	u_char q[1024], r[1024];
	struct sockaddr_in peer;
	socklen_t plen;
	struct timeval tv = { 2, 0 };
	int n;

	setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	for (;;) {
		char name[300];
		char line[320];
		int qn, len;

		plen = sizeof(peer);
		n = recvfrom(fd, q, sizeof(q), 0, (struct sockaddr *)&peer, &plen);
		if (n < 12) break;
		qn = dn_expand(q, q + n, q + 12, name, sizeof(name));
		if (qn < 0) snprintf(name, sizeof(name), "<bad>");
		len = snprintf(line, sizeof(line), "%s\n", name);
		if (write(wfd, line, len) < 0) break;
		memcpy(r, q, n);
		r[2] = (q[2] & 0x01) | 0x80;
		r[3] = (q[3] & 0xf0) | 3;
		r[6] = r[7] = r[8] = r[9] = r[10] = r[11] = 0;
		sendto(fd, r, n, 0, (struct sockaddr *)&peer, plen);
	}
	_exit(0);
}

static void
res_search_case(const char *label, const char *name, int ndots, int dnsrch_on)
{
	struct __res_state st;
	struct sockaddr_in sa;
	socklen_t salen = sizeof(sa);
	int fd, pfd[2], port, rc, status, i;
	pid_t pid;
	u_char ans[1024];
	char seq[4096], chunk[1024];
	size_t sl = 0;
	ssize_t n;

	memset(&st, 0, sizeof(st));
	if (res_ninit(&st) != 0) {
		emit("%s init-fail", label);
		return;
	}
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	memset(&sa, 0, sizeof(sa));
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = htonl(0x7f000001);
	if (fd < 0 || bind(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0 ||
	    getsockname(fd, (struct sockaddr *)&sa, &salen) != 0) {
		emit("%s bind-fail", label);
		if (fd >= 0) close(fd);
		return;
	}
	port = ntohs(sa.sin_port);
	if (pipe(pfd) != 0) {
		emit("%s pipe-fail", label);
		close(fd);
		return;
	}
	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		close(pfd[0]);
		dns_server(fd, pfd[1]);
	}
	close(pfd[1]);
	close(fd);

	st.nscount = 1;
	st.nsaddr_list[0].sin_family = AF_INET;
	st.nsaddr_list[0].sin_addr.s_addr = htonl(0x7f000001);
	st.nsaddr_list[0].sin_port = htons(port);
	st.options = RES_INIT | RES_RECURSE | (dnsrch_on ? RES_DNSRCH : 0);
	st.ndots = ndots;
	st.retrans = 1;
	st.retry = 1;
	strlcpy(st.defdname, "example.test", sizeof(st.defdname));
	st.dnsrch[0] = "sub.example.test";
	st.dnsrch[1] = "example.test";
	for (i = 2; i <= MAXDNSRCH; i++) st.dnsrch[i] = NULL;

	errno = 0;
	h_errno = 0;
	rc = res_nsearch(&st, name, C_IN, T_A, ans, sizeof(ans));
	emit("%s rc=%d he=%d errno=%d", label, rc, h_errno, errno);
	kill(pid, SIGKILL);
	waitpid(pid, &status, 0);
	while ((n = read(pfd[0], chunk, sizeof(chunk))) > 0) {
		if (sl + (size_t)n >= sizeof(seq)) n = (ssize_t)(sizeof(seq) - sl - 1);
		if (n <= 0) break;
		memcpy(seq + sl, chunk, (size_t)n);
		sl += (size_t)n;
	}
	close(pfd[0]);
	seq[sl] = '\0';
	for (i = 0; seq[i] != '\0'; i++)
		if (seq[i] == '\n') seq[i] = ',';
	emit("%s q=%s", label, tok(seq));
}

static void
res_search_walk(void)
{
	char longname[300];
	int i, o = 0;

	for (i = 0; i < 4; i++) {
		int k, len = i == 3 ? 48 : 63;

		for (k = 0; k < len; k++) longname[o++] = 'x';
		if (i < 3) longname[o++] = '.';
	}
	longname[o] = '\0';
	res_search_case("R0one", "host", 1, 1);
	res_search_case("R1dot", "a.b", 1, 1);
	res_search_case("R2two", "a.b.c", 1, 1);
	res_search_case("R3trail", "host.", 1, 1);
	res_search_case("R4ndots2", "a.b", 2, 1);
	res_search_case("R5nodnsrch", "host", 1, 0);
	res_search_case("R6root", ".", 1, 1);
	res_search_case("R7long", longname, 1, 1);
}

/*
 * D: dn_comp/dn_skipname boundaries.
 */

static void
dn_edges(void)
{
	u_char msg[512], buf[512];
	u_char *dnptrs[4];
	u_char ptr2[2] = { 0xc0, 0x00 };
	u_char trunc[3] = { 5, 'a', 'b' };
	u_char inval[2] = { 0x40, 0 };
	u_char lab63[65];
	char long63[80], long64[80], name255[300], name256[300];
	int rc, rc0;

	memset(msg, 0, sizeof(msg));
	rc0 = dn_comp("example.com", msg, sizeof(msg), NULL, NULL);
	emit("D0 %d %s", rc0, rc0 > 0 ? hex(msg, (size_t)rc0) : "-");
	emit("D1skip %d", rc0 > 0 ? dn_skipname(msg, msg + rc0) : -99);

	memset(buf, 0, sizeof(buf));
	rc0 = dn_comp("example.com", buf, sizeof(buf), NULL, NULL);
	dnptrs[0] = buf;
	dnptrs[1] = buf + (rc0 > 0 ? rc0 : 0);
	dnptrs[2] = NULL;
	dnptrs[3] = NULL;
	memset(buf + (rc0 > 0 ? rc0 : 0), 0, 128);
	rc = dn_comp("www.example.com", buf + (rc0 > 0 ? rc0 : 0),
	    sizeof(buf) - (size_t)(rc0 > 0 ? rc0 : 0), dnptrs, dnptrs + 2);
	emit("D2 %d %d %s", rc0, rc, rc >= 0 ? hex(buf, (size_t)(rc0 + rc)) : "-");

	memset(buf, 0, sizeof(buf));
	rc = dn_comp("", buf, sizeof(buf), NULL, NULL);
	emit("D3empty %d %s", rc, rc > 0 ? hex(buf, (size_t)rc) : "-");
	memset(buf, 0, sizeof(buf));
	rc = dn_comp(".", buf, sizeof(buf), NULL, NULL);
	emit("D4root %d %s", rc, rc > 0 ? hex(buf, (size_t)rc) : "-");

	memset(long63, 'a', 63);
	long63[63] = '.';
	strcpy(long63 + 64, "com");
	memset(long64, 'a', 64);
	long64[64] = '.';
	strcpy(long64 + 65, "com");
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = dn_comp(long63, buf, sizeof(buf), NULL, NULL);
	emit("D5lab63 %d errno=%d", rc, errno);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = dn_comp(long64, buf, sizeof(buf), NULL, NULL);
	emit("D6lab64 %d errno=%d", rc, errno);

	{
		int o = 0;

		memset(name255, 0, sizeof(name255));
		memset(name256, 0, sizeof(name256));
		for (rc0 = 0; rc0 < 4; rc0++) {
			int len = rc0 == 3 ? 61 : 63;
			int k;

			for (k = 0; k < len; k++) name255[o++] = 'b';
			if (rc0 < 3) name255[o++] = '.';
		}
		name255[o] = '\0';
		strcpy(name256, name255);
		strcat(name256, ".c");
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = dn_comp(name255, buf, 400, NULL, NULL);
		emit("D7len255 %d errno=%d", rc, errno);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = dn_comp(name256, buf, 400, NULL, NULL);
		emit("D8len256 %d errno=%d", rc, errno);
	}

	{
		int need;

		memset(buf, 0, sizeof(buf));
		need = dn_comp("a.b.c", buf, sizeof(buf), NULL, NULL);
		memset(buf, 0, sizeof(buf));
		rc = dn_comp("a.b.c", buf, (size_t)need, NULL, NULL);
		emit("D9exact %d %d", need, rc);
		memset(buf, 0, sizeof(buf));
		errno = 0;
		rc = dn_comp("a.b.c", buf, (size_t)need - 1, NULL, NULL);
		emit("D10short %d errno=%d", rc, errno);
		errno = 0;
		rc = dn_comp("a.b.c", buf, 0, NULL, NULL);
		emit("D11zero %d errno=%d", rc, errno);
	}

	memset(lab63, 0, sizeof(lab63));
	lab63[0] = 63;
	memset(lab63 + 1, 'a', 63);
	lab63[64] = 0;
	emit("D12skip63 %d", dn_skipname(lab63, lab63 + sizeof(lab63)));
	{
		u_char one[1] = { 0 };

		emit("D13skiproot %d", dn_skipname(one, one + 1));
		emit("D17skipend %d", dn_skipname(one + 1, one + 1));
	}
	emit("D14skipptr %d", dn_skipname(ptr2, ptr2 + 2));
	emit("D15skiptrunc %d", dn_skipname(trunc, trunc + 3));
	emit("D16skipinval %d", dn_skipname(inval, inval + 2));
	{
		u_char ok[16] = { 3, 'w', 'w', 'w', 0 };

		emit("D18skipok %d", dn_skipname(ok, ok + sizeof(ok)));
	}
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = dn_comp("a..b", buf, sizeof(buf), NULL, NULL);
	emit("D19emptylabel %d errno=%d", rc, errno);
	memset(buf, 0, sizeof(buf));
	errno = 0;
	rc = dn_comp(".a", buf, sizeof(buf), NULL, NULL);
	emit("D20leadingdot %d errno=%d", rc, errno);
}

/*
 * H: herror remaining codes.
 */

static void
herr_rest(void)
{
	static const int errs[] = { 0, ENOENT, EACCES, ECONNREFUSED };
	static const int hs[] = { 6, 7, 8, 42, 999, -1 };
	char b[64];
	int i;

	for (i = 0; i < (int)(sizeof(errs) / sizeof(errs[0])); i++) {
		h_errno = NETDB_INTERNAL;
		errno = errs[i];
		snprintf(b, sizeof(b), "hi%d", i);
		herror(b);
		emit("H0.%d he=%d errno=%d", i, h_errno, errno);
	}
	for (i = 0; i < (int)(sizeof(hs) / sizeof(hs[0])); i++) {
		h_errno = hs[i];
		herror("hr");
		emit("H1.%d he=%d", i, h_errno);
	}
	h_errno = NO_DATA;
	errno = 0;
	herror("");
	emit("H2empty he=%d", h_errno);
	h_errno = NETDB_SUCCESS;
	errno = 0;
	herror("ok");
	emit("H3success he=%d", h_errno);
}

/*
 * S: servent/protoent iteration edges.
 */

static void
servproto_iter(void)
{
	struct servent *s, *a, *b;
	struct protoent *p;
	char *first1 = NULL, *first2 = NULL, *pf1 = NULL, *pf2 = NULL;
	int i, bad = 0, n = 0;

	endservent();
	s = getservent();
	emit("S0after-end %d", s != NULL);
	endservent();
	setservent(0);
	for (i = 0; i < 16 && (s = getservent()) != NULL; i++) {
		int k;

		if (s->s_name == NULL || s->s_name[0] == 0 || s->s_proto == NULL ||
		    s->s_proto[0] == 0)
			bad++;
		for (k = 0; s->s_aliases != NULL && s->s_aliases[k] != NULL && k < 64; k++) ;
		if (k == 64) bad++;
		n++;
	}
	emit("S1scan bad=%d any=%d", bad > 0, n > 0);
	endservent();
	setservent(1);
	s = getservent();
	if (s != NULL && s->s_name != NULL) first1 = strdup(s->s_name);
	endservent();
	setservent(1);
	s = getservent();
	if (s != NULL && s->s_name != NULL) first2 = strdup(s->s_name);
	endservent();
	emit("S2stable %d", (first1 != NULL && first2 != NULL &&
	    strcmp(first1, first2) == 0) || (first1 == NULL && first2 == NULL));
	free(first1);
	free(first2);

	s = getservbyport(htons(53), NULL);
	emit("S3port53-null %d name=%s proto=%s", s != NULL,
	    s ? tok(s->s_name) : "-", s ? tok(s->s_proto) : "-");
	s = getservbyport(htons(53), "tcp");
	emit("S4port53-tcp %d name=%s", s != NULL, s ? tok(s->s_name) : "-");
	s = getservbyport(htons(53), "udp");
	emit("S5port53-udp %d name=%s", s != NULL, s ? tok(s->s_name) : "-");
	s = getservbyname("domain", NULL);
	emit("S6domain-null %d port=%d proto=%s", s != NULL,
	    s ? ntohs(s->s_port) : -1, s ? tok(s->s_proto) : "-");
	s = getservbyname("www", "tcp");
	emit("S7www-tcp %d port=%d", s != NULL, s ? ntohs(s->s_port) : -1);
	s = getservbyname("www", NULL);
	emit("S8www-null %d port=%d", s != NULL, s ? ntohs(s->s_port) : -1);
	a = getservbyname("ssh", "tcp");
	b = getservbyname("domain", "udp");
	emit("S9reuse same=%d a-name-after=%s b=%s", a == b,
	    a ? tok(a->s_name) : "-", b ? tok(b->s_name) : "-");

	endprotoent();
	p = getprotoent();
	emit("S10after-end %d", p != NULL);
	setprotoent(0);
	p = getprotoent();
	emit("S11first %s/%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	endprotoent();
	setprotoent(0);
	p = getprotoent();
	if (p != NULL && p->p_name != NULL) pf1 = strdup(p->p_name);
	endprotoent();
	setprotoent(0);
	p = getprotoent();
	if (p != NULL && p->p_name != NULL) pf2 = strdup(p->p_name);
	endprotoent();
	emit("S12stable %d", (pf1 != NULL && pf2 != NULL &&
	    strcmp(pf1, pf2) == 0) || (pf1 == NULL && pf2 == NULL));
	free(pf1);
	free(pf2);
	p = getprotobyname("udp");
	emit("S13udp %d num=%d", p != NULL, p ? p->p_proto : -1);
	p = getprotobynumber(1);
	emit("S14num1 %d name=%s", p != NULL, p ? tok(p->p_name) : "-");
	p = getprotobynumber(17);
	emit("S15num17 %d name=%s", p != NULL, p ? tok(p->p_name) : "-");
}

/*
 * E: ethers edges.
 */

static void
ethers_edges(void)
{
	static const char *elines[] = {
		"aa:bb:cc:dd:ee:ff",
		"aa:bb:cc:dd:ee:ff ",
		"aa:bb:cc:dd:ee:ff\t",
		"aa:bb:cc:dd:ee:ff host",
		"aa:bb:cc:dd:ee:ff  host",
		"aa:bb:cc:dd:ee:ff\thost\t",
		"aa:bb:cc:dd:ee:ff host extra",
		"AA:BB:CC:DD:EE:FF host",
		"aa:bb:cc:dd:ee:ff host#comment",
		"#aa:bb:cc:dd:ee:ff host",
		" aa:bb:cc:dd:ee:ff host",
		"aa:bb:cc:dd:ee:ff 0123456789012345678901234567890123456789",
	};
	struct ether_addr ea;
	char host[512];
	size_t i;

	for (i = 0; i < sizeof(elines) / sizeof(elines[0]); i++) {
		int rc;

		memset(&ea, 0x5a, sizeof(ea));
		memset(host, 0x5a, sizeof(host));
		host[0] = '\0';
		rc = ether_line(elines[i], &ea, host);
		emit("E0.%zu rc=%d a=%s h=%s", i, rc,
		    rc == 0 ? tok(ether_ntoa(&ea)) : "-", rc == 0 ? tok(host) : "-");
	}
	errno = 0;
	memset(&ea, 0, sizeof(ea));
	emit("E1hostton-localhost rc=%d errno=%d", ether_hostton("localhost", &ea),
	    errno);
	errno = 0;
	memset(&ea, 0, sizeof(ea));
	emit("E2hostton-empty rc=%d errno=%d", ether_hostton("", &ea), errno);
	errno = 0;
	memset(host, 0, sizeof(host));
	memset(&ea, 0xff, sizeof(ea));
	emit("E3ntohost-bcast rc=%d errno=%d h=%s", ether_ntohost(host, &ea),
	    errno, tok(host));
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

	if (want('G')) fork_run("G", gai_corners);
	if (want('B')) fork_run("B", host_matrix);
	if (want('P')) fork_run("P", netdb_r_edges);
	if (want('M')) fork_run("M", pwgr_uuid);
	if (want('I')) fork_run("I", ifaddr_invariants);
	if (want('R')) fork_run("R", res_search_walk);
	if (want('D')) fork_run("D", dn_edges);
	if (want('H')) fork_run("H", herr_rest);
	if (want('S')) fork_run("S", servproto_iter);
	if (want('E')) fork_run("E", ethers_edges);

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
			fprintf(stderr, "C281: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C281-CHECK FAIL extra golden line %zu\n", n + 1);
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
					fprintf(stderr, "C281-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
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
			fprintf(stderr, "C281-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			strlcat(ids, bad ? ",count" : "count", sizeof(ids));
			bad = 1;
		}
		if (bad) {
			printf("C281-CHECK FAIL n=%d ids=%s\n", bad, ids);
			return 1;
		}
		printf("C281-CHECK PASS %zu\n", n);
	}
	return 0;
}
