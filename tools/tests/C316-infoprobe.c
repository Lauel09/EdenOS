/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C316: libsystem_info breadth 23 parity probe.
 *
 * Successor of C311.  New families, all host-pinned:
 *   A  passwd/group iterator extras: setpassent/setgroupent, iterator vs
 *      lookup interleaving, _r vs non-_r field equivalence.
 *   B  getgrouplist exact/short buffers, getgrouplist_2/getgroupcount,
 *      unknown user, duplicate gids.
 *   C  netdb corners: numeric/family mismatches, named service/protocol
 *      forms, case sensitivity, reverse loopback.
 *   D  servent/protoent: set*ent(0) rewind, named lookup keeps position,
 *      lookup after end*ent.
 *   E  getaddrinfo/getnameinfo service and flag corners, v4-mapped,
 *      canonname, passive, bad flags, buffer limits.
 *   F  getipnodebyname/getipnodebyaddr family and mapped matrix.
 *   G  netgroup miss, long names, post-end state.
 *   H  dnsinfo copy/free/notify key.
 *   I  ifaddrs address lengths and family pairing, ifmaddrs, name/index
 *      bounds.
 *   J  fork safety of the group/protocol/network iterators and lookups.
 *   K  threaded _r lookups and getaddrinfo against the serial reference.
 *   L  uuid generate versions/variants, malformed parses, unparse case,
 *      ether bad forms and ether_line.
 *   M  in6addr_* data constants.
 *   N  XDR memory/stdio encoders and decoders, overflow and maxsize.
 *   P  kvbuf encode/decode/walk/append/query round trips.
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
#include <rpc/types.h>
#include <rpc/xdr.h>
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

/* kvbuf is a private ABI; layout and prototypes from
 * Libraries/Libsystem/libsystem_info/lookup.subproj/kvbuf.h. */
typedef struct {
	uint32_t datalen;
	char *databuf;
	uint32_t _size;
	uint32_t _dict;
	uint32_t _key;
	uint32_t _vlist;
	uint32_t _val;
} kvbuf_t;
typedef struct {
	uint32_t kcount;
	const char **key;
	uint32_t *vcount;
	const char ***val;
} kvdict_t;
typedef struct {
	uint32_t count;
	uint32_t curr;
	kvdict_t *dict;
	kvbuf_t *kv;
} kvarray_t;

extern kvbuf_t *kvbuf_new(void);
extern void kvbuf_add_dict(kvbuf_t *kv);
extern void kvbuf_add_key(kvbuf_t *kv, const char *key);
extern void kvbuf_add_val(kvbuf_t *kv, const char *val);
extern void kvbuf_add_val_len(kvbuf_t *kv, const char *val, uint32_t len);
extern uint32_t kvbuf_get_len(const char *p);
extern void kvbuf_free(kvbuf_t *kv);
extern kvarray_t *kvbuf_decode(kvbuf_t *kv);
extern void kvarray_free(kvarray_t *a);
extern void kvbuf_append_kvbuf(kvbuf_t *kv, const kvbuf_t *kv2);
extern uint32_t kvbuf_reset(kvbuf_t *kv);
extern uint32_t kvbuf_next_dict(kvbuf_t *kv);
extern char *kvbuf_next_key(kvbuf_t *kv, uint32_t *val_count);
extern char *kvbuf_next_val(kvbuf_t *kv);
extern char *kvbuf_next_val_len(kvbuf_t *kv, uint32_t *vl);
extern kvbuf_t *kvbuf_init(char *buffer, uint32_t length);
extern kvbuf_t *kvbuf_query_key_val(const char *key, const char *val);
extern kvbuf_t *kvbuf_query_key_int(const char *key, int32_t i);
extern kvbuf_t *kvbuf_query_key_uint(const char *key, uint32_t u);

extern int32_t getgrouplist_2(const char *name, gid_t basegid, gid_t **groups);
extern int32_t getgroupcount(const char *name, gid_t basegid);
extern void xdrstdio_create(XDR *xdrs, FILE *file, enum xdr_op op);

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
		fprintf(stderr, "C316: out of memory\n");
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
hx(const void *p, size_t n)
{
	static char bufs[8][512];
	static int idx;
	char *buf = bufs[idx++ & 7];
	const unsigned char *b = p;
	size_t i, o = 0;

	for (i = 0; i < n && o + 3 < sizeof(bufs[0]); i++)
		o += snprintf(buf + o, sizeof(bufs[0]) - o, "%02x", b[i]);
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

static unsigned long
fnvb(unsigned long h, const void *p, size_t n)
{
	const unsigned char *b = p;
	size_t i;

	if (h == 0) h = 2166136261UL;
	for (i = 0; i < n; i++) {
		h ^= b[i];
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
gid_has(const gid_t *b, int n, gid_t g)
{
	int i;

	for (i = 0; i < n; i++)
		if (b[i] == g) return 1;
	return 0;
}

/*
 * A: passwd/group iterator extras.
 */

static void
pw_iter_supp(void)
{
	struct passwd *p, *q;
	char names[8][64];
	int n = 0;
	int after1_first = -1, after1_second = -1, after0_first = -1, after0_third = -1;
	int inter = -1, uid_inter = -1, r_eq = -1, rrc = -1;
	struct passwd pr, *prr = NULL;
	char buf[1024];

	setpwent();
	while ((p = getpwent()) != NULL && n < 8) {
		snprintf(names[n], sizeof(names[0]), "%s", p->pw_name);
		n++;
	}
	endpwent();
	if (n < 3) {
		emit("A3pw-supp short=1 n=%d", n);
		return;
	}
	setpwent();
	(void)getpwent();
	setpassent(1);
	p = getpwent();
	after1_first = p != NULL && strcmp(p->pw_name, names[0]) == 0;
	after1_second = p != NULL && strcmp(p->pw_name, names[1]) == 0;
	setpassent(0);
	p = getpwent();
	after0_first = p != NULL && strcmp(p->pw_name, names[0]) == 0;
	after0_third = p != NULL && strcmp(p->pw_name, names[2]) == 0;
	endpwent();

	setpwent();
	(void)getpwent();
	(void)getpwnam(names[0]);
	p = getpwent();
	inter = p != NULL && strcmp(p->pw_name, names[1]) == 0;
	endpwent();

	setpwent();
	(void)getpwent();
	(void)getpwuid(0);
	p = getpwent();
	uid_inter = p != NULL && strcmp(p->pw_name, names[1]) == 0;
	endpwent();

	rrc = getpwnam_r(names[0], &pr, buf, sizeof(buf), &prr);
	q = getpwnam(names[0]);
	r_eq = prr != NULL && q != NULL && prr->pw_uid == q->pw_uid &&
	    prr->pw_gid == q->pw_gid && strcmp(prr->pw_dir, q->pw_dir) == 0 &&
	    strcmp(prr->pw_shell, q->pw_shell) == 0;
	emit("A3pw-supp after1_first=%d after1_second=%d after0_first=%d after0_third=%d inter=%d uid_inter=%d r_eq=%d rrc=%d",
	    after1_first, after1_second, after0_first, after0_third, inter,
	    uid_inter, r_eq, rrc);
}

static void
gr_iter_supp(void)
{
	struct group *g, *q;
	char names[8][64];
	int n = 0;
	int after1_first = -1, after1_second = -1, inter = -1, r_eq = -1, rrc = -1;
	struct group gr, *grr = NULL;
	char buf[8192];

	setgrent();
	while ((g = getgrent()) != NULL && n < 8) {
		snprintf(names[n], sizeof(names[0]), "%s", g->gr_name);
		n++;
	}
	endgrent();
	if (n < 3) {
		emit("A4gr-supp short=1 n=%d", n);
		return;
	}
	setgrent();
	(void)getgrent();
	setgroupent(1);
	g = getgrent();
	after1_first = g != NULL && strcmp(g->gr_name, names[0]) == 0;
	after1_second = g != NULL && strcmp(g->gr_name, names[1]) == 0;
	endgrent();

	setgrent();
	(void)getgrent();
	(void)getgrnam(names[0]);
	g = getgrent();
	inter = g != NULL && strcmp(g->gr_name, names[1]) == 0;
	endgrent();

	rrc = getgrgid_r(0, &gr, buf, sizeof(buf), &grr);
	q = getgrgid(0);
	r_eq = grr != NULL && q != NULL && grr->gr_gid == q->gr_gid &&
	    strcmp(grr->gr_name, q->gr_name) == 0;
	emit("A4gr-supp after1_first=%d after1_second=%d inter=%d r_eq=%d rrc=%d",
	    after1_first, after1_second, inter, r_eq, rrc);
}

/*
 * B: getgrouplist buffers and getgrouplist_2.
 */

static void
grouplist_more(void)
{
	gid_t *big, *ex, *sh, *g2 = NULL;
	int n = 256, ne, ns, i, j;
	int rc, rce, rcs, nfull, c2, gc, dup = 0, has0;

	big = malloc(256 * sizeof(gid_t));
	ex = malloc(256 * sizeof(gid_t));
	sh = malloc(256 * sizeof(gid_t));
	rc = getgrouplist("root", 0, big, &n);
	has0 = gid_has(big, n, 0);
	nfull = n;
	ne = nfull;
	rce = getgrouplist("root", 0, ex, &ne);
	ns = nfull > 1 ? nfull - 1 : 1;
	rcs = getgrouplist("root", 0, sh, &ns);
	c2 = getgrouplist_2("root", 0, &g2);
	if (c2 > 0 && g2 != NULL) {
		for (i = 0; i < c2; i++)
			for (j = i + 1; j < c2; j++)
				if (g2[i] == g2[j]) dup = 1;
	}
	gc = getgroupcount("root", 0);
	emit("B20grlist rc=%d n_ge1=%d has0=%d exact_rc=%d exact_n=%d short_rc=%d short_n_eq=%d g2_ge1=%d g2_has0=%d g2_dup=%d count_eq=%d",
	    rc, nfull >= 1, has0, rce, ne == nfull, rcs,
	    nfull >= 2 && ns == nfull - 1, c2 >= 1,
	    c2 > 0 && g2 != NULL && gid_has(g2, c2, 0), dup, gc == c2);

	{
		gid_t ub[8];
		int un = 8;
		int urc = getgrouplist("nosuchuser4242", 4242, ub, &un);
		/*
		 * The host's DirectoryService reply for an unknown user is
		 * [basegid, -1] when DS answers, and just [basegid] when DS is
		 * unreachable (probe shells in a sandbox have no DS). Accept
		 * both host-observed shapes.
		 */
		int n_ok = (un == 1) || (un == 2 && ub[1] == (gid_t)-1);

		emit("B21unknown rc=%d n_ok=%d has=%d", urc, n_ok,
		    gid_has(ub, un, 4242));
	}
	free(big);
	free(ex);
	free(sh);
	free(g2);
}

/*
 * C: netdb corners.
 */

static void
netdb_more(void)
{
	struct hostent *h;
	struct servent *s;
	struct protoent *p;
	struct netent *ne;

	h = gethostbyname("127.0.0.1x");
	emit("C20v4-garbage ok=%d herr=%d", h != NULL, h_errno);
	h = gethostbyname("::1");
	emit("C21v6-as-v4 ok=%d herr=%d", h != NULL, h_errno);
	h = gethostbyname2("::1", AF_INET);
	emit("C22v6node-v4fam ok=%d herr=%d", h != NULL, h_errno);
	h = gethostbyname2("127.0.0.1", AF_INET6);
	emit("C23v4node-v6fam ok=%d herr=%d", h != NULL, h_errno);
	h = gethostbyaddr("\x7f\0\0\x01", 4, AF_INET);
	emit("C24v4-rev ok=%d name=%s len=%d", h != NULL,
	    tok(h ? h->h_name : NULL), h ? h->h_length : -1);
	s = getservbyname("domain", "tcp");
	emit("C25serv-domain-tcp ok=%d port=%d proto=%s", s != NULL,
	    s ? ntohs((uint16_t)s->s_port) : -1, tok(s ? s->s_proto : NULL));
	s = getservbyname("http", "tcp");
	emit("C26serv-http-tcp ok=%d port=%d", s != NULL,
	    s ? ntohs((uint16_t)s->s_port) : -1);
	s = getservbyname("HTTP", "tcp");
	emit("C27serv-upper ok=%d", s != NULL);
	p = getprotobyname("TCP");
	emit("C28proto-upper ok=%d", p != NULL);
	p = getprotobyname("6");
	emit("C29proto-numstr ok=%d", p != NULL);
	p = getprotobynumber(-1);
	emit("C30proto-neg ok=%d", p != NULL);
	ne = getnetbyname("");
	emit("C31net-empty ok=%d", ne != NULL);
}

/*
 * D: servent/protoent continuation corners.
 */

static void
serv_iter_more(void)
{
	struct servent *s;
	struct protoent *p;
	char sn[8][64], pn[8][64];
	int ns = 0, np = 0;
	int set0_rewinds = -1, byport_keeps = -1, after_end_ok = -1;
	int proto_set0 = -1, proto_byname_keeps = -1;

	setservent(1);
	while ((s = getservent()) != NULL && ns < 8) {
		snprintf(sn[ns], sizeof(sn[0]), "%s", s->s_name);
		ns++;
	}
	endservent();
	if (ns >= 3) {
		setservent(1);
		(void)getservent();
		setservent(0);
		s = getservent();
		set0_rewinds = s != NULL && strcmp(s->s_name, sn[0]) == 0;
		endservent();

		setservent(1);
		(void)getservent();
		(void)getservbyport(htons(53), NULL);
		s = getservent();
		byport_keeps = s != NULL && strcmp(s->s_name, sn[1]) == 0;
		endservent();

		s = getservbyport(htons(53), NULL);
		after_end_ok = s != NULL && strcmp(s->s_name, "domain") == 0;
	}
	setprotoent(1);
	while ((p = getprotoent()) != NULL && np < 8) {
		snprintf(pn[np], sizeof(pn[0]), "%s", p->p_name);
		np++;
	}
	endprotoent();
	if (np >= 3) {
		setprotoent(1);
		(void)getprotoent();
		setprotoent(0);
		p = getprotoent();
		proto_set0 = p != NULL && strcmp(p->p_name, pn[0]) == 0;
		endprotoent();

		setprotoent(1);
		(void)getprotoent();
		(void)getprotobyname("tcp");
		p = getprotoent();
		proto_byname_keeps = p != NULL && strcmp(p->p_name, pn[1]) == 0;
		endprotoent();
	}
	emit("D10serv-all set0_rewinds=%d byport_keeps=%d after_end=%d proto_set0=%d proto_byname_keeps=%d",
	    set0_rewinds, byport_keeps, after_end_ok, proto_set0, proto_byname_keeps);
}

/*
 * E: getaddrinfo/getnameinfo service and flag corners.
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
gai_more(void)
{
	struct addrinfo hints, *res = NULL;
	int rc, mapped = -1, has4 = 0, canon = -1, n;
	struct addrinfo *r;

	gai_one("E30port0", "127.0.0.1", "0", AF_UNSPEC, SOCK_STREAM, 0, 0);
	gai_one("E31port65535", "127.0.0.1", "65535", AF_UNSPEC, SOCK_STREAM, 0, 0);
	gai_one("E32proto-infers", "127.0.0.1", "http", AF_UNSPEC, 0, IPPROTO_TCP, 0);
	gai_one("E33numhost-name", "localhost", "80", AF_UNSPEC, 0, 0, AI_NUMERICHOST);
	gai_one("E34numserv-name", "127.0.0.1", "http", AF_UNSPEC, 0, 0, AI_NUMERICSERV);
	gai_one("E37v4-v6fam", "127.0.0.1", "80", AF_INET6, 0, 0, 0);
	gai_one("E39proto-mismatch", "127.0.0.1", "domain", AF_UNSPEC, SOCK_STREAM, IPPROTO_UDP, 0);
	gai_one("E40badflags", "127.0.0.1", "80", AF_UNSPEC, SOCK_STREAM, 0, 0x40000000);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_flags = AI_CANONNAME;
	rc = getaddrinfo("127.0.0.1", "80", &hints, &res);
	canon = res != NULL && res->ai_canonname != NULL &&
	    strcmp(res->ai_canonname, "127.0.0.1") == 0;
	emit("E35canon rc=%d is_node=%d null=%d", rc, canon,
	    res != NULL && res->ai_canonname == NULL);
	if (res) freeaddrinfo(res);
	res = NULL;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET6;
	hints.ai_flags = AI_V4MAPPED;
	rc = getaddrinfo("127.0.0.1", "80", &hints, &res);
	if (rc == 0 && res != NULL && res->ai_addr != NULL) {
		unsigned char *b =
		    ((struct sockaddr_in6 *)(void *)res->ai_addr)->sin6_addr.s6_addr;
		int i, z = 1;

		for (i = 0; i < 10; i++)
			if (b[i] != 0) z = 0;
		mapped = z && b[10] == 0xff && b[11] == 0xff && b[12] == 127 &&
		    b[13] == 0 && b[14] == 0 && b[15] == 1;
	}
	emit("E36mapped rc=%d n=%d fam0=%d mapped=%d", rc, ai_count(res),
	    res ? res->ai_family : -1, mapped);
	if (res) freeaddrinfo(res);
	res = NULL;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_flags = AI_PASSIVE;
	rc = getaddrinfo(NULL, "80", &hints, &res);
	for (r = res, n = 0; r != NULL && n < 100; r = r->ai_next, n++)
		if (r->ai_family == AF_INET) has4 = 1;
	emit("E38passive rc=%d n_gt0=%d has4=%d", rc, ai_count(res) > 0, has4);
	if (res) freeaddrinfo(res);
}

static void
gni_more(void)
{
	struct sockaddr_in sin;
	char host[NI_MAXHOST], serv[NI_MAXSERV], small[16];
	int rc;

	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_port = htons(65535);
	sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), NI_NUMERICHOST | NI_NUMERICSERV);
	emit("E41gni-num rc=%d host=%s serv=%s", rc, tok(host), tok(serv));
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), NI_NUMERICSERV);
	emit("E42gni-serv rc=%d host_nonempty=%d serv=%s", rc,
	    rc == 0 && host[0] != '\0', tok(serv));
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), 0x40000000 | NI_NUMERICHOST);
	emit("E43gni-badflags rc=%d", rc);
	rc = getnameinfo((struct sockaddr *)&sin, 0, host, sizeof(host), serv,
	    sizeof(serv), NI_NUMERICHOST);
	emit("E44gni-salen0 rc=%d", rc);
	rc = getnameinfo((struct sockaddr *)&sin, 8, host, sizeof(host), serv,
	    sizeof(serv), NI_NUMERICHOST);
	emit("E45gni-salen8 rc=%d", rc);

	sin.sin_port = htons(80);
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), small, 10, NULL, 0,
	    NI_NUMERICHOST);
	emit("E46gni-host-exact rc=%d s=%s", rc, tok(small));
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), small, 9, NULL, 0,
	    NI_NUMERICHOST);
	emit("E47gni-host-short rc=%d", rc);
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), NULL, 0, small, 3,
	    NI_NUMERICSERV);
	emit("E48gni-serv-exact rc=%d s=%s", rc, tok(small));
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), NULL, 0, small, 2,
	    NI_NUMERICSERV);
	emit("E49gni-serv-short rc=%d", rc);
}

/*
 * F: getipnodeby* matrix.
 */

static void
ipnode_more(void)
{
	struct hostent *h;
	int err = 0, mapped = -1;

	h = getipnodebyname("localhost", AF_INET, 0, &err);
	emit("F10ipnode-v4 ok=%d fam=%d len=%d", h != NULL,
	    h ? h->h_addrtype : -1, h ? h->h_length : -1);
	freehostent(h);
	h = getipnodebyname("127.0.0.1", AF_INET6, AI_V4MAPPED, &err);
	if (h != NULL && h->h_addr_list != NULL) {
		int j;

		mapped = 0;
		for (j = 0; h->h_addr_list[j] != NULL && j < 32; j++) {
			unsigned char *b = (unsigned char *)h->h_addr_list[j];
			int i, z = 1;

			for (i = 0; i < 10; i++)
				if (b[i] != 0) z = 0;
			if (z && b[10] == 0xff && b[11] == 0xff && b[12] == 127 &&
			    b[13] == 0 && b[14] == 0 && b[15] == 1) mapped = 1;
		}
	}
	emit("F11ipnode-mapped ok=%d fam=%d has_mapped=%d", h != NULL,
	    h ? h->h_addrtype : -1, mapped);
	freehostent(h);
	h = getipnodebyname("127.0.0.1", AF_INET6, AI_ALL, &err);
	emit("F12ipnode-all ok=%d fam=%d naddr_gt0=%d", h != NULL,
	    h ? h->h_addrtype : -1,
	    h != NULL && h->h_addr_list != NULL && h->h_addr_list[0] != NULL);
	freehostent(h);
	h = getipnodebyname("", AF_INET, 0, &err);
	emit("F13ipnode-empty ok=%d err=%d", h != NULL, err);
	freehostent(h);
	h = getipnodebyaddr("\x7f\0\0\x01", 4, AF_INET, &err);
	emit("F14ipnode-rev ok=%d name_nonempty=%d", h != NULL,
	    h != NULL && h->h_name != NULL && h->h_name[0] != '\0');
	freehostent(h);
	h = getipnodebyaddr("\x7f\0\0\x01", 4, AF_INET6, &err);
	emit("F15ipnode-rev-v6fam ok=%d err=%d", h != NULL, err);
	freehostent(h);
	freehostent(NULL);
	emit("F16ipnode-free-null ok=1");
}

/*
 * G: netgroup corners.
 */

static void
netgroup_more(void)
{
	char *host = NULL, *user = NULL, *dom = NULL;
	char longg[256];

	setnetgrent("nosuchgroup4242");
	emit("G10miss next=%d", getnetgrent(&host, &user, &dom));
	endnetgrent();
	emit("G11innetgr-miss %d", innetgr("nosuchgroup4242", "h", "u", "d"));
	memset(longg, 'a', 255);
	longg[255] = '\0';
	setnetgrent(longg);
	emit("G12long next=%d", getnetgrent(&host, &user, &dom));
	endnetgrent();
	emit("G13post-end next=%d", getnetgrent(&host, &user, &dom));
}

/*
 * H: dnsinfo.
 */

static void
dns_more(void)
{
	void *(*copy)(void) = NULL;
	void (*freep)(void *) = NULL;
	const char *(*key)(void) = NULL;
	void *c;
	const char *k1 = NULL, *k2 = NULL;
	int free_null = 0;

	*(void **)(&copy) = dlsym(RTLD_DEFAULT, "dns_configuration_copy");
	*(void **)(&freep) = dlsym(RTLD_DEFAULT, "dns_configuration_free");
	*(void **)(&key) = dlsym(RTLD_DEFAULT, "dns_configuration_notify_key");
	c = copy != NULL ? copy() : NULL;
	if (key != NULL) {
		k1 = key();
		k2 = key();
	}
	if (freep != NULL) {
		freep(c);
		freep(NULL);
		free_null = 1;
	}
	emit("H10dns key_nonnull=%d key_len_gt0=%d key_same=%d free_null=%d",
	    k1 != NULL, k1 != NULL && k1[0] != '\0', k1 != NULL && k1 == k2,
	    free_null);
}

/*
 * I: ifaddrs/if_nameindex extras.
 */

static int
ifa_family_bad(struct ifaddrs *ifa)
{
	int bad = 0;

	if (ifa->ifa_name == NULL || ifa->ifa_name[0] == '\0') bad |= 1;
	if (ifa->ifa_addr == NULL) return bad | 2;
	switch (ifa->ifa_addr->sa_family) {
	case AF_INET:
		if (ifa->ifa_addr->sa_len != sizeof(struct sockaddr_in)) bad |= 4;
		break;
	case AF_INET6:
		if (ifa->ifa_addr->sa_len != sizeof(struct sockaddr_in6)) bad |= 8;
		break;
	case AF_LINK:
		if (ifa->ifa_addr->sa_len < offsetof(struct sockaddr_dl, sdl_data))
			bad |= 16;
		break;
	}
	if (ifa->ifa_netmask != NULL) {
		if (ifa->ifa_addr->sa_family == AF_INET &&
		    ifa->ifa_netmask->sa_family != AF_INET) bad |= 32;
		if (ifa->ifa_addr->sa_family == AF_INET6 &&
		    ifa->ifa_netmask->sa_family != AF_INET6) bad |= 64;
	}
	return bad;
}

static void
if_edges(void)
{
	struct ifaddrs *ifs = NULL, *ifa;
	struct ifmaddrs *ifm = NULL, *m;
	int bad = 0, n = 0, lo_up = 0, lo_loop = 0, lo_v4 = 0, lo_v6 = 0;
	int mbad = 0;
	unsigned long h1 = 0, h2 = 0;
	char name[IF_NAMESIZE];
	unsigned int idx;

	getifaddrs(&ifs);
	for (ifa = ifs; ifa != NULL; ifa = ifa->ifa_next) {
		n++;
		bad |= ifa_family_bad(ifa);
		h1 = fnv(h1, ifa->ifa_name ? ifa->ifa_name : "-");
		if (ifa->ifa_name != NULL && strcmp(ifa->ifa_name, "lo0") == 0) {
			if (ifa->ifa_flags & IFF_UP) lo_up = 1;
			if (ifa->ifa_flags & IFF_LOOPBACK) lo_loop = 1;
			if (ifa->ifa_addr != NULL && ifa->ifa_addr->sa_family == AF_INET) {
				struct sockaddr_in *s =
				    (struct sockaddr_in *)(void *)ifa->ifa_addr;

				if (s->sin_addr.s_addr == htonl(INADDR_LOOPBACK)) lo_v4 = 1;
			}
			if (ifa->ifa_addr != NULL && ifa->ifa_addr->sa_family == AF_INET6)
				lo_v6 = 1;
		}
	}
	freeifaddrs(ifs);
	getifaddrs(&ifs);
	for (ifa = ifs; ifa != NULL; ifa = ifa->ifa_next)
		h2 = fnv(h2, ifa->ifa_name ? ifa->ifa_name : "-");
	freeifaddrs(ifs);
	freeifaddrs(NULL);
	getifmaddrs(&ifm);
	for (m = ifm; m != NULL; m = m->ifma_next) {
		int fam = m->ifma_addr != NULL ? m->ifma_addr->sa_family : -1;

		if (m->ifma_name == NULL || m->ifma_addr == NULL ||
		    (fam != AF_INET && fam != AF_INET6 && fam != AF_LINK))
			mbad = 1;
	}
	freeifmaddrs(ifm);
	freeifmaddrs(NULL);
	idx = if_nametoindex("lo0");
	memset(name, 0, sizeof(name));
	emit("I10if n_gt0=%d bad=%d twice_same=%d lo_up=%d lo_loop=%d lo_v4=%d lo_v6=%d mbad=%d roundtrip=%d",
	    n > 0, bad, h1 == h2, lo_up, lo_loop, lo_v4, lo_v6, mbad,
	    idx != 0 && if_indextoname(idx, name) != NULL && strcmp(name, "lo0") == 0);
	emit("I11bounds zero=%d big=%d empty_name=%d", if_indextoname(0, name) == NULL,
	    if_indextoname(1000000, name) == NULL, if_nametoindex("") == 0);
}

/*
 * J: fork safety of more iterators.
 */

enum { IT_GR, IT_PROTO, IT_NET };

static char it_first[3][64];

static int
it_open(int which)
{
	struct group *g;
	struct protoent *p;
	struct netent *ne;

	switch (which) {
	case IT_GR:
		setgrent();
		g = getgrent();
		if (g == NULL) return 0;
		snprintf(it_first[which], sizeof(it_first[0]), "%s", g->gr_name);
		return 1;
	case IT_PROTO:
		setprotoent(1);
		p = getprotoent();
		if (p == NULL) return 0;
		snprintf(it_first[which], sizeof(it_first[0]), "%s", p->p_name);
		return 1;
	default:
		setnetent(1);
		ne = getnetent();
		if (ne == NULL) return 0;
		snprintf(it_first[which], sizeof(it_first[0]), "%s", ne->n_name);
		return 1;
	}
}

static int
it_next_ok(int which)
{
	struct group *g;
	struct protoent *p;
	struct netent *ne;
	const char *nm = NULL;

	switch (which) {
	case IT_GR:
		g = getgrent();
		if (g != NULL) nm = g->gr_name;
		break;
	case IT_PROTO:
		p = getprotoent();
		if (p != NULL) nm = p->p_name;
		break;
	default:
		ne = getnetent();
		if (ne != NULL) nm = ne->n_name;
		break;
	}
	return nm != NULL && strcmp(nm, it_first[which]) != 0;
}

static int
it_child_ok(int which)
{
	int fds[2], r = 0;
	pid_t pid;
	char c = '0';
	ssize_t got;

	if (pipe(fds) != 0) return -1;
	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		r = it_next_ok(which);
		c = r ? '1' : '0';
		(void)!write(fds[1], &c, 1);
		_exit(0);
	}
	close(fds[1]);
	got = read(fds[0], &c, 1);
	close(fds[0]);
	waitpid(pid, NULL, 0);
	return got == 1 ? c == '1' : -1;
}

static void
fork_iters(void)
{
	int w, child, parent;
	int which[2] = {IT_GR, IT_PROTO};
	int i;

	for (i = 0; i < 2; i++) {
		w = which[i];
		if (!it_open(w)) {
			emit("J%d%d open=0", w, w);
			continue;
		}
		child = it_child_ok(w);
		parent = it_next_ok(w);
		emit("J%d%d-fork child_advances=%d parent_advances=%d", w, w, child, parent);
	}
}

static void
fork_lookup(void)
{
	int fds[2], in_child = 0;
	pid_t pid;
	char c = '0';
	ssize_t got;
	struct passwd *p;
	struct addrinfo *res = NULL;

	if (pipe(fds) != 0) {
		emit("J30fork-lookup PIPE-FAIL");
		return;
	}
	fflush(NULL);
	pid = fork();
	if (pid == 0) {
		close(fds[0]);
		p = getpwnam("root");
		in_child = p != NULL && p->pw_uid == 0 &&
		    getaddrinfo("127.0.0.1", "80", NULL, &res) == 0 && res != NULL;
		if (res != NULL) freeaddrinfo(res);
		c = in_child ? '1' : '0';
		(void)!write(fds[1], &c, 1);
		_exit(0);
	}
	close(fds[1]);
	got = read(fds[0], &c, 1);
	close(fds[0]);
	waitpid(pid, NULL, 0);
	p = getpwnam("root");
	in_child = got == 1 ? c == '1' : -1;
	emit("J30fork-lookup child_ok=%d parent_ok=%d", in_child,
	    p != NULL && p->pw_uid == 0 &&
	    getaddrinfo("127.0.0.1", "80", NULL, &res) == 0 && res != NULL);
	if (res != NULL) freeaddrinfo(res);
}

/*
 * K: threads.
 */

struct targ {
	int kind;
	int bad;
};

static void *
thread_fn(void *v)
{
	struct targ *a = v;
	int i;

	for (i = 0; i < 100; i++) {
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
			struct addrinfo *res = NULL;

			if (getaddrinfo("127.0.0.1", "80", NULL, &res) != 0 ||
			    res == NULL) a->bad++;
			if (res != NULL) freeaddrinfo(res);
		} else {
			struct servent *s = getservbyname("domain", "tcp");

			if (s == NULL || ntohs((uint16_t)s->s_port) != 53) a->bad++;
		}
	}
	return NULL;
}

static void
threaded(void)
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
	emit("K10threads bad=%d", bad);
}

/*
 * L: uuid/ether.
 */

static void
uuid_ether_more(void)
{
	uuid_t g1, g2, gr, gt, fixed;
	char s[80];
	int p1, p2, p3, p4, p5, lo, up;
	struct ether_addr *ea;
	struct ether_addr e2;
	char name[64];
	int lrc, hrc;

	uuid_generate(g1);
	uuid_generate(g2);
	uuid_generate_random(gr);
	uuid_generate_time(gt);
	emit("L20gen differ=%d v=%x var=%x rand_v=%x time_v=%x",
	    memcmp(g1, g2, 16) != 0, (g1[6] >> 4) & 0xf, (g1[8] >> 6) & 3,
	    (gr[6] >> 4) & 0xf, (gt[6] >> 4) & 0xf);
	uuid_parse("01234567-89ab-cdef-0123-456789abcdef", fixed);
	uuid_unparse_lower(fixed, s);
	lo = strcmp(s, "01234567-89ab-cdef-0123-456789abcdef") == 0;
	uuid_unparse_upper(fixed, s);
	up = strcmp(s, "01234567-89AB-CDEF-0123-456789ABCDEF") == 0;
	emit("L21fixed lower=%d upper=%d", lo, up);
	p1 = uuid_parse("0123456789abcdef0123456789abcdef", fixed);
	p2 = uuid_parse("{01234567-89ab-cdef-0123-456789abcdef}", fixed);
	p3 = uuid_parse("01234567-89ab-cdef-0123-456789abcde", fixed);
	p4 = uuid_parse("01234567-89AB-CDEF-0123-456789ABCDEF", fixed);
	p5 = uuid_parse("01234567-89ab-cdef-0123-456789abcdeg", fixed);
	emit("L22parse nohyphen=%d braces=%d short=%d upper=%d badchar=%d",
	    p1, p2, p3, p4, p5);
	ea = ether_aton("1:2:3:4:5:6");
	emit("L23aton-six %s", ea ? tok(ether_ntoa(ea)) : "-");
	ea = ether_aton("1:2:3:4:5");
	emit("L24aton-five %s", ea ? tok(ether_ntoa(ea)) : "-");
	ea = ether_aton("1:2:3:4:5:6:7");
	emit("L25aton-seven %s", ea ? tok(ether_ntoa(ea)) : "-");
	ea = ether_aton("zz:0:0:0:0:0");
	emit("L26aton-bad %s", ea ? tok(ether_ntoa(ea)) : "-");
	lrc = ether_line("00:11:22:33:44:55 myhost", &e2, name);
	emit("L27line rc=%d name=%s addr=%s", lrc, tok(name), tok(ether_ntoa(&e2)));
	lrc = ether_line("garbage", &e2, name);
	emit("L28line-bad rc=%d", lrc);
	lrc = ether_line("", &e2, name);
	emit("L29line-empty rc=%d", lrc);
	hrc = ether_hostton("nosuchhost4242", &e2);
	emit("L30hostton rc_nonzero=%d", hrc != 0);
}

/*
 * M: in6addr data constants.
 */

static void
in6_consts(void)
{
	emit("M20in6-any %s", hx(&in6addr_any, 16));
	emit("M21in6-loopback %s", hx(&in6addr_loopback, 16));
	emit("M22in6-allnodes %s", hx(&in6addr_linklocal_allnodes, 16));
	emit("M23in6-allrouters %s", hx(&in6addr_linklocal_allrouters, 16));
	emit("M24in6-nodelocal %s", hx(&in6addr_nodelocal_allnodes, 16));
}

/*
 * N: XDR.
 */

static void
xdr_more(void)
{
	XDR x;
	char buf[512];
	int iv, ok, i1, dec[3], past, so, lmax, v, we, wd, be;
	u_int len, na, u1, uv, wlen, bolen;
	int64_t h1;
	bool_t b1;
	enum_t e1;
	char op[4];
	char *sp, *ws, *wo, *bp, *bo;

	memset(buf, 0, sizeof(buf));
	memset(op, 0, sizeof(op));
	xdrmem_create(&x, buf, sizeof(buf), XDR_ENCODE);
	ok = 1;
	iv = -1;
	uv = 0xdeadbeef;
	h1 = (int64_t)0x1122334455667788LL;
	b1 = TRUE;
	e1 = (enum_t)2;
	memcpy(op, "ABCD", 4);
	sp = "abc";
	{
		int arr[3] = {7, 8, 9};
		int *parr = arr;

		na = 3;
		ok &= xdr_int(&x, &iv);
		ok &= xdr_u_int(&x, &uv);
		ok &= xdr_hyper(&x, &h1);
		ok &= xdr_bool(&x, &b1);
		ok &= xdr_enum(&x, &e1);
		ok &= xdr_opaque(&x, op, 4);
		ok &= xdr_string(&x, &sp, 10);
		ok &= xdr_array(&x, (char **)&parr, &na, 3, sizeof(int),
		    (xdrproc_t)xdr_int);
	}
	len = xdr_getpos(&x);
	emit("N0xdr-enc ok=%d len=%u hex=%s fnv=%lx", ok, len, hx(buf, len),
	    fnvb(0, buf, len));

	xdrmem_create(&x, buf, len, XDR_DECODE);
	ok = 1;
	i1 = 0;
	u1 = 0;
	h1 = 0;
	b1 = FALSE;
	e1 = 0;
	memset(op, 0, sizeof(op));
	sp = NULL;
	memset(dec, 0, sizeof(dec));
	{
		int *pd = dec;

		na = 3;
		ok &= xdr_int(&x, &i1);
		ok &= xdr_u_int(&x, &u1);
		ok &= xdr_hyper(&x, &h1);
		ok &= xdr_bool(&x, &b1);
		ok &= xdr_enum(&x, &e1);
		ok &= xdr_opaque(&x, op, 4);
		ok &= xdr_string(&x, &sp, 10);
		ok &= xdr_array(&x, (char **)&pd, &na, 3, sizeof(int),
		    (xdrproc_t)xdr_int);
	}
	past = xdr_int(&x, &i1);
	emit("N1xdr-dec ok=%d i=%d u=%x h=%llx b=%d e=%u op=%s s=%s a=%d,%d,%d na=%u pos=%u past=%d",
	    ok, i1, u1, (unsigned long long)h1, b1, e1, hx(op, 4), tok(sp),
	    dec[0], dec[1], dec[2], na, xdr_getpos(&x), past);
	if (sp != NULL) free(sp);

	{
		char small[3];
		int iv2 = 42;

		xdrmem_create(&x, small, sizeof(small), XDR_ENCODE);
		so = xdr_int(&x, &iv2);
		emit("N2xdr-overflow ok=%d pos=%u", so, xdr_getpos(&x));
	}

	xdrmem_create(&x, buf, sizeof(buf), XDR_ENCODE);
	sp = "abcdef";
	lmax = xdr_string(&x, &sp, 3);
	emit("N3xdr-maxsize ok=%d pos=%u", lmax, xdr_getpos(&x));

	xdrmem_create(&x, buf, sizeof(buf), XDR_ENCODE);
	v = xdr_void();
	emit("N4xdr-void ok=%d pos=%u", v, xdr_getpos(&x));

	ws = strdup("hi");
	memset(buf, 0, sizeof(buf));
	xdrmem_create(&x, buf, sizeof(buf), XDR_ENCODE);
	we = xdr_wrapstring(&x, &ws);
	wlen = xdr_getpos(&x);
	wo = NULL;
	xdrmem_create(&x, buf, wlen, XDR_DECODE);
	wd = xdr_wrapstring(&x, &wo);
	emit("N5xdr-wrap enc=%d dec=%d eq=%d pos=%u", we, wd,
	    wo != NULL && strcmp(wo, "hi") == 0, xdr_getpos(&x));
	xdr_free((xdrproc_t)xdr_wrapstring, (char *)&wo);
	free(ws);

	{
		FILE *f = tmpfile();

		if (f != NULL) {
			XDR xs;
			unsigned char rb[8];
			size_t rn;
			int sv1 = 0x01020304, sv2 = -2;

			xdrstdio_create(&xs, f, XDR_ENCODE);
			(void)xdr_int(&xs, &sv1);
			(void)xdr_int(&xs, &sv2);
			fflush(f);
			fseek(f, 0, SEEK_SET);
			rn = fread(rb, 1, 8, f);
			emit("N6xdr-stdio rn=%zu hex=%s", rn, hx(rb, rn));
			fclose(f);
		} else {
			emit("N6xdr-stdio open=0");
		}
	}

	bp = "xyz";
	bolen = 3;
	memset(buf, 0, sizeof(buf));
	xdrmem_create(&x, buf, sizeof(buf), XDR_ENCODE);
	be = xdr_bytes(&x, &bp, &bolen, 5);
	wlen = xdr_getpos(&x);
	bo = NULL;
	bolen = 0;
	xdrmem_create(&x, buf, wlen, XDR_DECODE);
	ok = xdr_bytes(&x, &bo, &bolen, 5);
	emit("N7xdr-bytes enc=%d dec=%d len=%u eq=%d", be, ok, bolen,
	    bo != NULL && bolen == 3 && memcmp(bo, "xyz", 3) == 0);
	if (bo != NULL) free(bo);
}

/*
 * P: kvbuf.
 */

static void
kvbuf_more(void)
{
	kvbuf_t *kv, *k1, *k2, *ki, *q;
	kvarray_t *a, *qa;
	uint32_t nd, d1, d2, vc, vl;
	char *k, *v, *v2, *raw;
	int shape, vals, walk, emb, tail, init_ok, qok, qiok, quok;

	kv = kvbuf_new();
	kvbuf_add_dict(kv);
	kvbuf_add_key(kv, "alpha");
	kvbuf_add_val(kv, "one");
	kvbuf_add_val(kv, "two");
	kvbuf_add_key(kv, "beta");
	kvbuf_add_val(kv, "three");
	a = kvbuf_decode(kv);
	shape = a != NULL && a->count == 1 && a->dict != NULL &&
	    a->dict[0].kcount == 2;
	vals = shape && a->dict[0].vcount[0] == 2 &&
	    strcmp(a->dict[0].val[0][0], "one") == 0 &&
	    strcmp(a->dict[0].val[0][1], "two") == 0 &&
	    strcmp(a->dict[0].key[1], "beta") == 0 &&
	    strcmp(a->dict[0].val[1][0], "three") == 0;
	nd = kvbuf_reset(a->kv);
	d1 = kvbuf_next_dict(a->kv);
	k = kvbuf_next_key(a->kv, &vc);
	v = kvbuf_next_val(a->kv);
	v2 = kvbuf_next_val(a->kv);
	walk = nd == 1 && d1 == 2 && k != NULL && strcmp(k, "alpha") == 0 &&
	    vc == 2 && v != NULL && v2 != NULL && strcmp(v, "one") == 0 &&
	    strcmp(v2, "two") == 0;
	emit("P0kvbuf shape=%d vals=%d walk=%d", shape, vals, walk);
	kvarray_free(a);

	k1 = kvbuf_new();
	kvbuf_add_dict(k1);
	kvbuf_add_key(k1, "k");
	kvbuf_add_val_len(k1, "a\0b", 3);
	k2 = kvbuf_new();
	kvbuf_add_dict(k2);
	kvbuf_add_key(k2, "d");
	kvbuf_add_val(k2, "v");
	kvbuf_append_kvbuf(k1, k2);
	nd = kvbuf_reset(k1);
	d1 = kvbuf_next_dict(k1);
	k = kvbuf_next_key(k1, &vc);
	vl = 0;
	v = kvbuf_next_val_len(k1, &vl);
	emb = k != NULL && strcmp(k, "k") == 0 && v != NULL &&
	    vl == 3 && memcmp(v, "a\0b", 3) == 0;
	d2 = kvbuf_next_dict(k1);
	k = kvbuf_next_key(k1, &vc);
	v2 = kvbuf_next_val(k1);
	tail = k != NULL && v2 != NULL && strcmp(k, "d") == 0 &&
	    strcmp(v2, "v") == 0;
	raw = malloc(k1->datalen);
	memcpy(raw, k1->databuf, k1->datalen);
	ki = kvbuf_init(raw, k1->datalen);
	{
		kvarray_t *ia = kvbuf_decode(ki);

		init_ok = ia != NULL && ia->count == 2;
		kvarray_free(ia);
	}
	{
		kvarray_t *ka = kvbuf_decode(k1);
		int two = ka != NULL && ka->count == 2;

		emit("P1kvbuf-append two=%d nd=%u d1=%u emb=%d d2=%u tail=%d init=%d",
		    two, nd, d1, emb, d2, tail, init_ok);
		kvarray_free(ka);
	}
	kvbuf_free(k2);

	q = kvbuf_query_key_val("key", "val");
	qa = kvbuf_decode(q);
	qok = qa != NULL && qa->count == 1 && qa->dict[0].kcount == 1 &&
	    strcmp(qa->dict[0].key[0], "key") == 0 &&
	    strcmp(qa->dict[0].val[0][0], "val") == 0;
	kvarray_free(qa);
	q = kvbuf_query_key_int("n", -5);
	qa = kvbuf_decode(q);
	qiok = qa != NULL && strcmp(qa->dict[0].val[0][0], "-5") == 0;
	kvarray_free(qa);
	q = kvbuf_query_key_uint("n", 4000000000u);
	qa = kvbuf_decode(q);
	quok = qa != NULL && strcmp(qa->dict[0].val[0][0], "4000000000") == 0;
	kvarray_free(qa);
	emit("P2kvbuf-query val=%d int=%d uint=%d", qok, qiok, quok);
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

	if (want('A')) fork_run("A3", pw_iter_supp);
	if (want('A')) fork_run("A4", gr_iter_supp);
	if (want('B')) fork_run("B2", grouplist_more);
	if (want('C')) fork_run("C2", netdb_more);
	if (want('D')) fork_run("D1", serv_iter_more);
	if (want('E')) fork_run("E3", gai_more);
	if (want('E')) fork_run("E4", gni_more);
	if (want('F')) fork_run("F1", ipnode_more);
	if (want('G')) fork_run("G1", netgroup_more);
	if (want('H')) fork_run("H1", dns_more);
	if (want('I')) fork_run("I1", if_edges);
	if (want('J')) fork_run("J1", fork_iters);
	if (want('J')) fork_run("J3", fork_lookup);
	if (want('K')) fork_run("K1", threaded);
	if (want('L')) fork_run("L2", uuid_ether_more);
	if (want('M')) fork_run("M2", in6_consts);
	if (want('N')) fork_run("N0", xdr_more);
	if (want('P')) fork_run("P0", kvbuf_more);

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
			fprintf(stderr, "C316: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C316-CHECK FAIL extra golden line %zu\n", n + 1);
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
					fprintf(stderr, "C316-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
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
			fprintf(stderr, "C316-CHECK FAIL line count golden=%zu guest=%zu\n",
			    n, nlines);
			strlcat(ids, bad ? ",count" : "count", sizeof(ids));
			bad = 1;
		}
		if (bad) {
			printf("C316-CHECK FAIL n=%d ids=%s\n", bad, ids);
			return 1;
		}
		printf("C316-CHECK PASS %zu\n", n);
	}
	return 0;
}
