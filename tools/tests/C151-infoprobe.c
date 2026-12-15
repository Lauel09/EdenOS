/*
 * C151: libsystem_info breadth 8 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slice: the remaining deterministic surfaces of libsystem_info, using only
 * data files the host and guest share byte for byte (/etc/services,
 * /etc/protocols, /etc/hosts) plus machine-relative properties:
 *   X  the exported in6addr constants against the SDK IN6ADDR_* macros
 *   S  servent: byname/byport/aliases/enumeration, /etc/services driven
 *   P  protoent: byname/bynumber/aliases/enumeration, /etc/protocols driven
 *   N  netent: file-independent edges (the guest image ships no /etc/networks)
 *   H  hostent: /etc/hosts only, numeric and reverse, no live DNS
 *   U  getpw*_r: ERANGE boundary, NULL args, missing entry, field parity
 *   R  getgr*_r: the same for groups
 *   I  if_nametoindex/if_indextoname/if_nameindex relations and errno
 *
 * Each line is "ID key=value ..."; --check compares them byte for byte with
 * the host golden.  Calls that may legitimately crash run in a forked child
 * so the probe always reports every remaining line.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>
#include <errno.h>
#include <grp.h>
#include <netdb.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
		fprintf(stderr, "C151: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

/*
 * Run fn in a child whose stdout is a pipe; report its one-line result, or
 * the signal that killed it.  Keeps a segfault from truncating the probe.
 */
static void
emit_forked(const char *id, void (*fn)(void))
{
	int fds[2];
	pid_t pid;
	char buf[512];
	ssize_t n;
	int status;

	if (pipe(fds) != 0) {
		emit("%s pipe-fail", id);
		return;
	}
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		dup2(fds[1], STDOUT_FILENO);
		close(fds[1]);
		fn();
		fflush(stdout);
		_exit(0);
	}
	close(fds[1]);
	n = read(fds[0], buf, sizeof(buf) - 1);
	close(fds[0]);
	if (n < 0) n = 0;
	buf[n] = '\0';
	while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
	waitpid(pid, &status, 0);
	if (WIFSIGNALED(status)) emit("%s crash sig=%d", id, WTERMSIG(status));
	else emit("%s %s", id, buf);
}

/*
 * X: exported in6addr constants against the SDK macro initializers.
 */

static void
probe_in6addr(void)
{
	const struct in6_addr any = IN6ADDR_ANY_INIT;
	const struct in6_addr loopback = IN6ADDR_LOOPBACK_INIT;
	const struct in6_addr nodelocal = IN6ADDR_NODELOCAL_ALLNODES_INIT;
	const struct in6_addr linklocal = IN6ADDR_LINKLOCAL_ALLNODES_INIT;
	const struct in6_addr linkrouters = IN6ADDR_LINKLOCAL_ALLROUTERS_INIT;
	const struct in6_addr linkv2 = IN6ADDR_LINKLOCAL_ALLV2ROUTERS_INIT;

	emit("X1 any=%d", memcmp(&in6addr_any, &any, sizeof(any)) == 0);
	emit("X2 loopback=%d", memcmp(&in6addr_loopback, &loopback, sizeof(loopback)) == 0);
	emit("X3 nodelocal=%d", memcmp(&in6addr_nodelocal_allnodes, &nodelocal, sizeof(nodelocal)) == 0);
	emit("X4 linklocal=%d", memcmp(&in6addr_linklocal_allnodes, &linklocal, sizeof(linklocal)) == 0);
	emit("X5 linkrouters=%d", memcmp(&in6addr_linklocal_allrouters, &linkrouters, sizeof(linkrouters)) == 0);
	emit("X6 linkv2=%d", memcmp(&in6addr_linklocal_allv2routers, &linkv2, sizeof(linkv2)) == 0);
}

/*
 * /etc/services and /etc/protocols fixture reader: first entries, in file
 * order, with an optional alias.
 */

struct dent {
	char name[64];
	char proto[16];
	char alias[64];
	int port;
};

static int
read_entries(const char *path, struct dent *out, int max, int with_proto)
{
	FILE *f;
	char line[1024];
	int n = 0;

	f = fopen(path, "r");
	if (f == NULL) return 0;
	while (n < max && fgets(line, sizeof(line), f) != NULL) {
		char *hash, *tok[8], *save, *p;
		int nt = 0;

		hash = strchr(line, '#');
		if (hash != NULL) *hash = '\0';
		for (p = strtok_r(line, " \t\r\n", &save); p != NULL && nt < 8;
		    p = strtok_r(NULL, " \t\r\n", &save)) tok[nt++] = p;
		if (nt < 2) continue;
		if (strlen(tok[0]) >= sizeof(out[0].name)) continue;
		strlcpy(out[n].name, tok[0], sizeof(out[n].name));
		out[n].alias[0] = '\0';
		if (with_proto) {
			char *slash = strchr(tok[1], '/');
			if (slash == NULL) continue;
			*slash = '\0';
			strlcpy(out[n].proto, slash + 1, sizeof(out[n].proto));
			out[n].port = atoi(tok[1]);
			if (nt > 2 && strlen(tok[2]) < sizeof(out[n].alias))
				strlcpy(out[n].alias, tok[2], sizeof(out[n].alias));
		} else {
			out[n].proto[0] = '\0';
			out[n].port = atoi(tok[1]);
			if (nt > 2 && strlen(tok[2]) < sizeof(out[n].alias))
				strlcpy(out[n].alias, tok[2], sizeof(out[n].alias));
		}
		n++;
	}
	fclose(f);
	return n;
}

/*
 * S: servent.
 */

static void
probe_services(void)
{
	struct dent d[600];
	int n, i, aliases = 0;

	n = read_entries("/etc/services", d, 600, 1);
	emit("S0 entries=%d", n);
	for (i = 0; i < n && i < 8; i++) {
		struct servent *s = getservbyname(d[i].name, d[i].proto);
		emit("S1 %d found=%d proto=%d name=%d", i, s != NULL,
		    s != NULL && s->s_proto != NULL && strcmp(s->s_proto, d[i].proto) == 0,
		    s != NULL && s->s_name != NULL && strcmp(s->s_name, d[i].name) == 0);
	}
	for (i = 0; i < n && aliases < 4; i++) {
		struct servent *s;
		if (d[i].alias[0] == '\0') continue;
		s = getservbyname(d[i].alias, d[i].proto);
		emit("S2 %d alias-found=%d", i, s != NULL);
		aliases++;
	}
	emit("S2 aliases=%d", aliases);
	for (i = 0; i < n && i < 8; i++) {
		struct servent *s = getservbyport(htons((uint16_t)d[i].port), d[i].proto);
		emit("S3 %d byport=%d port=%d", i, s != NULL,
		    s != NULL && ntohs((uint16_t)s->s_port) == d[i].port);
	}
	emit("S4 wrongproto-name=%d wrongproto-port=%d",
	    getservbyname(d[0].name, "eden-nosuchproto") != NULL,
	    getservbyport(htons((uint16_t)d[0].port), "eden-nosuchproto") != NULL);
	emit("S5 miss=%d", getservbyname("eden-nosuchsvc", "tcp") != NULL);
	emit("S6 port0=%d protoNULL=%d port22NULL=%d",
	    getservbyport(0, "tcp") != NULL,
	    getservbyname(d[0].name, NULL) != NULL,
	    getservbyport(htons(22), NULL) != NULL);

	{
		int good = 0, bad = 0;
		struct servent *s;
		setservent(0);
		while (bad == 0 && good < 8 && (s = getservent()) != NULL) {
			char nm[64], pr[16];
			int port = ntohs((uint16_t)s->s_port);
			strlcpy(nm, s->s_name ? s->s_name : "-", sizeof(nm));
			strlcpy(pr, s->s_proto ? s->s_proto : "-", sizeof(pr));
			if (getservbyname(nm, pr) != NULL &&
			    getservbyport(htons((uint16_t)port), pr) != NULL) good++;
			else bad++;
		}
		endservent();
		emit("S7 enum good=%d bad=%d", good, bad);
	}
	{
		char a[64], b[64];
		struct servent *s;
		setservent(0);
		s = getservent();
		strlcpy(a, s && s->s_name ? s->s_name : "-", sizeof(a));
		setservent(0);
		s = getservent();
		strlcpy(b, s && s->s_name ? s->s_name : "-", sizeof(b));
		emit("S8 rewind same=%d", strcmp(a, b) == 0);
	}
	endservent();
	emit("S9 restart=%d", getservent() != NULL);
	endservent();
}

/*
 * P: protoent.
 */

static void
probe_protocols(void)
{
	struct dent d[16];
	int n, i, aliases = 0;

	n = read_entries("/etc/protocols", d, 8, 0);
	emit("P0 entries=%d", n);
	for (i = 0; i < n; i++) {
		struct protoent *p = getprotobyname(d[i].name);
		emit("P1 %d found=%d num=%d", i, p != NULL,
		    p != NULL && p->p_proto == d[i].port);
	}
	for (i = 0; i < n && aliases < 4; i++) {
		struct protoent *p;
		if (d[i].alias[0] == '\0') continue;
		p = getprotobyname(d[i].alias);
		emit("P2 %d alias-found=%d", i, p != NULL);
		aliases++;
	}
	emit("P2 aliases=%d", aliases);
	for (i = 0; i < n; i++) {
		struct protoent *p = getprotobynumber(d[i].port);
		emit("P3 %d bynum=%d", i, p != NULL);
	}
	emit("P4 miss=%d neg=%d big=%d",
	    getprotobyname("eden-nosuchproto") != NULL,
	    getprotobynumber(-1) != NULL,
	    getprotobynumber(9999) != NULL);

	{
		int good = 0, bad = 0;
		struct protoent *p;
		setprotoent(0);
		while (bad == 0 && good < 8 && (p = getprotoent()) != NULL) {
			if (getprotobyname(p->p_name) != NULL &&
			    getprotobynumber(p->p_proto) != NULL) good++;
			else bad++;
		}
		endprotoent();
		emit("P5 enum good=%d bad=%d", good, bad);
	}
	{
		char a[64], b[64];
		struct protoent *p;
		setprotoent(0);
		p = getprotoent();
		strlcpy(a, p && p->p_name ? p->p_name : "-", sizeof(a));
		setprotoent(0);
		p = getprotoent();
		strlcpy(b, p && p->p_name ? p->p_name : "-", sizeof(b));
		emit("P6 rewind same=%d", strcmp(a, b) == 0);
	}
	endprotoent();
	emit("P7 restart=%d", getprotoent() != NULL);
	endprotoent();
}

/*
 * N: netent, file-independent edges only.  The guest image ships no
 * /etc/networks (host does), so anything reading the file would differ for a
 * data reason, not a parser reason; the generic parser is covered by P.
 */

static void
probe_networks(void)
{
	emit("N1 miss=%d", getnetbyname("eden-nosuchnet") != NULL);
	emit("N2 badaddr=%d", getnetbyaddr(0xdeadbeef, AF_INET) != NULL);
	emit("N3 v6type=%d", getnetbyaddr(0x7f, AF_INET6) != NULL);
	setnetent(0);
	endnetent();
	emit("N4 setend ok=1");
}

/*
 * H: hostent via /etc/hosts only.
 */

static void
addr_text(const struct hostent *h, char *out, size_t len)
{
	out[0] = '\0';
	if (h == NULL || h->h_addr_list == NULL || h->h_addr_list[0] == NULL) return;
	if (inet_ntop(h->h_addrtype, h->h_addr_list[0], out, (socklen_t)len) == NULL)
		strlcpy(out, "?", len);
}

static void
probe_hosts(void)
{
	struct hostent *h;
	char a[64];

	h = gethostbyname("localhost");
	addr_text(h, a, sizeof(a));
	emit("H1 localhost found=%d name=%s af=%d len=%d addr=%s aliases=%d",
	    h != NULL, h && h->h_name ? h->h_name : "-", h ? h->h_addrtype : -1,
	    h ? h->h_length : -1, a, h && h->h_aliases ? (int)(h->h_aliases[0] != NULL) : -1);

	h = gethostbyname("broadcasthost");
	addr_text(h, a, sizeof(a));
	emit("H2 bcast found=%d name=%s addr=%s",
	    h != NULL, h && h->h_name ? h->h_name : "-", a);

	h = gethostbyname2("localhost", AF_INET6);
	addr_text(h, a, sizeof(a));
	emit("H3 localhost6 found=%d name=%s af=%d len=%d addr=%s",
	    h != NULL, h && h->h_name ? h->h_name : "-", h ? h->h_addrtype : -1,
	    h ? h->h_length : -1, a);

	h = gethostbyname("127.0.0.1");
	addr_text(h, a, sizeof(a));
	emit("H4 numeric found=%d name=%s af=%d addr=%s",
	    h != NULL, h && h->h_name ? h->h_name : "-", h ? h->h_addrtype : -1, a);

	{
		struct in_addr in;
		inet_aton("127.0.0.1", &in);
		h = gethostbyaddr(&in, sizeof(in), AF_INET);
		emit("H5 rev found=%d name=%s", h != NULL, h && h->h_name ? h->h_name : "-");
		inet_aton("255.255.255.255", &in);
		h = gethostbyaddr(&in, sizeof(in), AF_INET);
		emit("H6 rev-bcast found=%d name=%s", h != NULL, h && h->h_name ? h->h_name : "-");
	}
	{
		struct in6_addr in6;
		inet_pton(AF_INET6, "::1", &in6);
		h = gethostbyaddr(&in6, sizeof(in6), AF_INET6);
		emit("H7 rev6 found=%d name=%s", h != NULL, h && h->h_name ? h->h_name : "-");
	}

	h = gethostbyname("eden-nosuchhost.invalid");
	emit("H8 miss found=%d herr=%d", h != NULL, h_errno);
	h = gethostbyname2("eden-nosuchhost.invalid", AF_INET6);
	emit("H9 miss6 found=%d herr=%d", h != NULL, h_errno);
}

static void
child_host_empty(void)
{
	struct hostent *h = gethostbyname("");
	printf("found=%d herr=%d", h != NULL, h_errno);
}

/*
 * U/R: getpw*_r and getgr*_r error paths.
 */

static int
pw_same(const struct passwd *a, const struct passwd *b)
{
	if (a == NULL || b == NULL) return 0;
	if (a->pw_uid != b->pw_uid || a->pw_gid != b->pw_gid) return 0;
#define EQ(f) ((a->f == NULL && b->f == NULL) || (a->f != NULL && b->f != NULL && strcmp(a->f, b->f) == 0))
	return EQ(pw_name) && EQ(pw_passwd) && EQ(pw_dir) && EQ(pw_shell) && EQ(pw_gecos);
#undef EQ
}

static void
probe_users(void)
{
	struct passwd ref, pw, *res;
	char buf[4096];
	int r, sz, min = -1;

	memset(&ref, 0, sizeof(ref));
	{
		struct passwd *p = getpwnam("root");
		if (p == NULL) emit("U0 root missing");
		else {
			ref = *p;
			emit("U0 root found uid=%d", p->pw_uid);
		}
	}

	res = NULL;
	r = getpwnam_r("root", &pw, buf, sizeof(buf), &res);
	emit("U1 nam_r r=%d res=%d same=%d", r, res != NULL, pw_same(res, &ref));

	res = NULL;
	r = getpwuid_r(0, &pw, buf, sizeof(buf), &res);
	emit("U2 uid_r r=%d res=%d same=%d", r, res != NULL, pw_same(res, &ref));

	res = (void *)0x1;
	r = getpwnam_r("eden-nosuchuser", &pw, buf, sizeof(buf), &res);
	emit("U3 miss r=%d res=%d", r, res != NULL);
	res = (void *)0x1;
	r = getpwuid_r(4294967290u, &pw, buf, sizeof(buf), &res);
	emit("U4 miss-uid r=%d res=%d", r, res != NULL);

	r = getpwnam_r("root", NULL, buf, sizeof(buf), &res);
	emit("U5 pwNULL r=%d", r);
	r = getpwnam_r("root", &pw, NULL, sizeof(buf), &res);
	emit("U6 bufNULL r=%d", r);
	r = getpwnam_r("root", &pw, buf, sizeof(buf), NULL);
	emit("U7 resNULL r=%d", r);
	r = getpwnam_r("root", &pw, buf, 0, &res);
	emit("U8 size0 r=%d", r);

	for (sz = 1; sz <= 4096; sz++) {
		res = NULL;
		r = getpwnam_r("root", &pw, buf, sz, &res);
		if (r == 0 && res != NULL) { min = sz; break; }
		if (r != ERANGE) break;
	}
	emit("U9 min>1=%d", min > 1);
	if (min > 1) {
		res = NULL;
		r = getpwnam_r("root", &pw, buf, min - 1, &res);
		emit("U9 min-1 erange=%d res=%d", r == ERANGE, res != NULL);
		res = NULL;
		r = getpwnam_r("root", &pw, buf, min, &res);
		emit("U9 min ok=%d same=%d", r == 0 && res != NULL, pw_same(res, &ref));
	}
}

static int
gr_same(const struct group *a, const struct group *b)
{
	int i;

	if (a == NULL || b == NULL) return 0;
	if (a->gr_gid != b->gr_gid) return 0;
	if (a->gr_name == NULL || b->gr_name == NULL || strcmp(a->gr_name, b->gr_name)) return 0;
	for (i = 0; a->gr_mem && a->gr_mem[i]; i++) {
		if (b->gr_mem == NULL || b->gr_mem[i] == NULL ||
		    strcmp(a->gr_mem[i], b->gr_mem[i])) return 0;
	}
	return b->gr_mem == NULL || b->gr_mem[i] == NULL;
}

static void
probe_groups(void)
{
	struct group ref, gr, *res;
	char buf[4096];
	int r, sz, min = -1;

	memset(&ref, 0, sizeof(ref));
	{
		struct group *g = getgrnam("wheel");
		if (g == NULL) emit("R0 wheel missing");
		else {
			ref = *g;
			emit("R0 wheel found gid=%d", g->gr_gid);
		}
	}

	res = NULL;
	r = getgrnam_r("wheel", &gr, buf, sizeof(buf), &res);
	emit("R1 nam_r r=%d res=%d same=%d", r, res != NULL, gr_same(res, &ref));

	res = NULL;
	r = getgrgid_r(0, &gr, buf, sizeof(buf), &res);
	emit("R2 gid_r r=%d res=%d same=%d", r, res != NULL, gr_same(res, &ref));

	res = (void *)0x1;
	r = getgrnam_r("eden-nosuchgroup", &gr, buf, sizeof(buf), &res);
	emit("R3 miss r=%d res=%d", r, res != NULL);
	res = (void *)0x1;
	r = getgrgid_r(4294967290u, &gr, buf, sizeof(buf), &res);
	emit("R4 miss-gid r=%d res=%d", r, res != NULL);

	r = getgrnam_r("wheel", NULL, buf, sizeof(buf), &res);
	emit("R5 grNULL r=%d", r);
	r = getgrnam_r("wheel", &gr, NULL, sizeof(buf), &res);
	emit("R6 bufNULL r=%d", r);
	r = getgrnam_r("wheel", &gr, buf, sizeof(buf), NULL);
	emit("R7 resNULL r=%d", r);
	r = getgrnam_r("wheel", &gr, buf, 0, &res);
	emit("R8 size0 r=%d", r);

	for (sz = 1; sz <= 4096; sz++) {
		res = NULL;
		r = getgrnam_r("wheel", &gr, buf, sz, &res);
		if (r == 0 && res != NULL) { min = sz; break; }
		if (r != ERANGE) break;
	}
	emit("R9 min>1=%d", min > 1);
	if (min > 1) {
		res = NULL;
		r = getgrnam_r("wheel", &gr, buf, min - 1, &res);
		emit("R9 min-1 erange=%d res=%d", r == ERANGE, res != NULL);
		res = NULL;
		r = getgrnam_r("wheel", &gr, buf, min, &res);
		emit("R9 min ok=%d same=%d", r == 0 && res != NULL, gr_same(res, &ref));
	}
}

static void
child_pwnam_null(void)
{
	struct passwd pw, *res = NULL;
	char buf[256];
	int r = getpwnam_r(NULL, &pw, buf, sizeof(buf), &res);
	printf("r=%d res=%d", r, res != NULL);
}

static void
child_grnam_null(void)
{
	struct group gr, *res = NULL;
	char buf[256];
	int r = getgrnam_r(NULL, &gr, buf, sizeof(buf), &res);
	printf("r=%d res=%d", r, res != NULL);
}

static void
child_serv_null(void)
{
	printf("found=%d", getservbyname(NULL, "tcp") != NULL);
}

static void
child_proto_null(void)
{
	printf("found=%d", getprotobyname(NULL) != NULL);
}

static void
child_net_null(void)
{
	printf("found=%d", getnetbyname(NULL) != NULL);
}

/*
 * I: interface name/index relations.
 */

static void
probe_interfaces(void)
{
	unsigned int ix;
	char nm[IF_NAMESIZE];
	char *q;
	struct if_nameindex *idx, *e;

	errno = 1234;
	ix = if_nametoindex("lo0");
	emit("I1 lo0 index_nonzero=%d errno_kept=%d", ix != 0, errno == 1234);

	errno = 1234;
	q = if_indextoname(ix, nm);
	emit("I2 lo0 name=%d match=%d errno_cleared=%d", q != NULL,
	    q != NULL && strcmp(nm, "lo0") == 0, errno == 0);

	errno = 0;
	ix = if_nametoindex("eden-nosuchif");
	emit("I3 miss index0=%d errno=%d", ix == 0, errno);

	errno = 0;
	q = if_indextoname(0, nm);
	emit("I4 idx0 null=%d errno=%d", q == NULL, errno);

	errno = 0;
	q = if_indextoname(4294967295u, nm);
	emit("I5 idxbig null=%d errno=%d", q == NULL, errno);

	{
		int found = 0, bad = 0, dupidx = 0, dupname = 0, terminated = 0;
		errno = 1234;
		idx = if_nameindex();
		emit("I6 list found=%d errno_kept=%d", idx != NULL, errno == 1234);
		if (idx != NULL) {
			for (e = idx; e->if_index != 0 || e->if_name != NULL; e++) {
				struct if_nameindex *o;
				char b[IF_NAMESIZE];
				if (e->if_name == NULL) { bad++; continue; }
				if (strcmp(e->if_name, "lo0") == 0) found = 1;
				if (if_nametoindex(e->if_name) != e->if_index) bad++;
				else if (if_indextoname(e->if_index, b) == NULL ||
				    strcmp(b, e->if_name) != 0) bad++;
				for (o = idx; o < e; o++) {
					if (o->if_index == e->if_index) dupidx++;
					if (o->if_name && strcmp(o->if_name, e->if_name) == 0) dupname++;
				}
			}
			terminated = e->if_index == 0 && e->if_name == NULL;
			if_freenameindex(idx);
		}
		emit("I7 list lo0=%d bad=%d dupidx=%d dupname=%d term=%d",
		    found, bad, dupidx, dupname, terminated);
	}
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];

	probe_in6addr();
	probe_services();
	probe_protocols();
	probe_networks();
	probe_hosts();
	emit_forked("H10 empty", child_host_empty);
	probe_users();
	emit_forked("U10 nameNULL", child_pwnam_null);
	probe_groups();
	emit_forked("R10 nameNULL", child_grnam_null);
	emit_forked("S10 nameNULL", child_serv_null);
	emit_forked("P8 nameNULL", child_proto_null);
	emit_forked("N5 nameNULL", child_net_null);
	probe_interfaces();

	if (golden == NULL) {
		for (i = 0; i < nlines; i++) printf("%s\n", lines[i]);
		return 0;
	}

	{
		FILE *f = fopen(golden, "r");
		char *line = NULL;
		size_t cap = 0, n = 0;
		int bad = 0;

		if (f == NULL) {
			fprintf(stderr, "C151: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);
			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad++; break; }
			if (strcmp(line, lines[n]) != 0) {
				if (bad < 20)
					fprintf(stderr, "C151-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				bad++;
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C151-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C151-CHECK PASS %zu\n", n);
	}
	return 0;
}
