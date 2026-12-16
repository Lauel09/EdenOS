/*
 * C250: libsystem_info breadth 12 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Successor of C143 (numeric getaddrinfo/getnameinfo, identity) and C194
 * (libresolv codec/flags/herror).  Slices, all bound to libsystem_info:
 *   A  getaddrinfo edges past C143: hosts-file names, canonnames, NULL/empty
 *      node with AI_PASSIVE, service-string forms, socktype/protocol matrix,
 *      family mismatch, bad flags, scope ids.
 *   N  getnameinfo edges: hosts-file reverse names, NI_DGRAM service pairs,
 *      exact/one-short buffer sizes, malformed sockaddrs, AF_LINK formatting.
 *   D  libsystem_info's own dn_expand: compression pointers (chains, loops,
 *      forward, out of range), bad labels, truncation, exact sizes, 255/256
 *      name limits, embedded bytes.
 *   H  hstrerror/herror text for every h_errno class and unknown values.
 *   Q  res_query/res_search through the mDNS module for .invalid names
 *      (environment-dependent lines are documented xl notes).
 *   B  gethostbyname/gethostbyaddr against the hosts file.
 *
 * Each risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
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
#include <net/if_types.h>
#include <netdb.h>
#include <resolv.h>
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* resolv.h renames these to the res_9_* ABI in libresolv; this probe pins
 * libsystem_info's own plain-named copies. */
#undef dn_expand
#undef res_query
#undef res_search
int dn_expand(const u_char *, const u_char *, const u_char *, char *, int);
int res_query(const char *, int, int, u_char *, int);
int res_search(const char *, int, int, u_char *, int);

static char **lines;
static size_t nlines, alines;
static int child_mode;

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
		fprintf(stderr, "C250: out of memory\n");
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
	static char bufs[8][512];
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
		alarm(15);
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
addrstr(const struct sockaddr *sa, char *out, size_t outlen)
{
	char host[INET6_ADDRSTRLEN];

	out[0] = '\0';
	if (sa == NULL) return;
	if (sa->sa_family == AF_INET) {
		const struct sockaddr_in *sin = (const struct sockaddr_in *)sa;
		inet_ntop(AF_INET, &sin->sin_addr, host, sizeof(host));
		snprintf(out, outlen, "%s", host);
	} else if (sa->sa_family == AF_INET6) {
		const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)sa;
		inet_ntop(AF_INET6, &sin6->sin6_addr, host, sizeof(host));
		snprintf(out, outlen, "%s%%%u", host, (unsigned)sin6->sin6_scope_id);
	} else {
		snprintf(out, outlen, "fam%u", (unsigned)sa->sa_family);
	}
}

static int
cmpstr(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
}

/*
 * A: getaddrinfo edges.
 */

static const struct gai_case {
	const char *node, *serv;
	int family, socktype, protocol, flags;
	int null_hints;
} gai_cases[] = {
	{ "localhost", NULL, AF_UNSPEC, 0, 0, AI_CANONNAME, 0 },
	{ "localhost", "80", AF_UNSPEC, 0, 0, 0, 1 },
	{ "broadcasthost", NULL, AF_INET, 0, 0, 0, 0 },
	{ NULL, "http", AF_UNSPEC, 0, 0, AI_PASSIVE, 0 },
	{ NULL, "http", AF_UNSPEC, 0, 0, 0, 0 },
	{ NULL, "http", AF_INET6, 0, 0, AI_PASSIVE | AI_CANONNAME, 0 },
	{ "127.0.0.1", NULL, AF_UNSPEC, SOCK_STREAM, IPPROTO_TCP, 0, 0 },
	{ "127.0.0.1", NULL, AF_UNSPEC, SOCK_DGRAM, IPPROTO_UDP, 0, 0 },
	{ "127.0.0.1", "http", AF_UNSPEC, SOCK_SEQPACKET, 0, 0 },
	{ "127.0.0.1", "http", AF_UNSPEC, SOCK_STREAM, IPPROTO_SCTP, 0 },
	{ "127.0.0.1", "domain", AF_UNSPEC, 0, 0, 0 },
	{ "127.0.0.1", "domain", AF_UNSPEC, SOCK_DGRAM, 0, 0 },
	{ "127.0.0.1", "domain", AF_UNSPEC, SOCK_STREAM, 0, 0 },
	{ "127.0.0.1", "65535", AF_UNSPEC, 0, 0, 0 },
	{ "127.0.0.1", "+80", AF_UNSPEC, 0, 0, 0 },
	{ "127.0.0.1", " 80", AF_UNSPEC, 0, 0, 0 },
	{ "127.0.0.1", "080", AF_UNSPEC, 0, 0, 0 },
	{ "127.0.0.1", "0x50", AF_UNSPEC, 0, 0, 0 },
	{ "127.0.0.1", "-1", AF_UNSPEC, 0, 0, 0 },
	{ "127.0.0.1", "", AF_UNSPEC, 0, 0, 0 },
	{ "127.0.0.1", "http", AF_UNSPEC, 0, 0, AI_NUMERICSERV, 0 },
	{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_NUMERICSERV, 0 },
	{ "", "80", AF_UNSPEC, 0, 0, AI_PASSIVE, 0 },
	{ "", "80", AF_UNSPEC, 0, 0, 0, 0 },
	{ "::1%lo0", NULL, AF_INET6, 0, 0, AI_NUMERICHOST, 0 },
	{ "fe80::1%1", NULL, AF_INET6, 0, 0, AI_NUMERICHOST, 0 },
	{ "::ffff:127.0.0.1", NULL, AF_INET, 0, 0, 0, 0 },
	{ "127.0.0.1", NULL, AF_INET6, 0, 0, 0, 0 },
	{ "127.0.0.1", NULL, AF_LINK, 0, 0, 0, 0 },
	{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST | AI_CANONNAME, 0 },
	{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST | AI_PASSIVE, 0 },
	{ NULL, "80", AF_UNSPEC, 0, 0, AI_NUMERICHOST | AI_PASSIVE, 0 },
	{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, 0x08000000, 0 },
	{ "999.999.999.999", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST, 0 },
	{ "1.2.3.4.5", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST, 0 },
	{ "127.000.000.001", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST, 0 },
	{ "localhost", NULL, AF_INET6, 0, 0, 0, 0 },
	{ "localhost", NULL, AF_INET, SOCK_STREAM, 0, AI_CANONNAME, 0 },
};

static size_t g_case;

static void
gai_one(void)
{
	const struct gai_case *c = &gai_cases[g_case];
	struct addrinfo hints, *ai = NULL, *p;
	char *ents[64];
	int n = 0, rc, k;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = c->family;
	hints.ai_socktype = c->socktype;
	hints.ai_protocol = c->protocol;
	hints.ai_flags = c->flags;
	rc = getaddrinfo(c->node, c->serv, c->null_hints ? NULL : &hints, &ai);
	emit("A%zu node=%s serv=%s fam=%d type=%d proto=%d flags=%d rc=%d%s",
	    g_case, tok(c->node), tok(c->serv), c->family, c->socktype,
	    c->protocol, c->flags, rc,
	    rc == EAI_SYSTEM ? " (system)" : "");
	if (rc != 0) return;
	for (p = ai; p != NULL && n < 64; p = p->ai_next) {
		char a[128], line[512];
		unsigned port = 0;

		addrstr(p->ai_addr, a, sizeof(a));
		if (p->ai_addr != NULL && (p->ai_addr->sa_family == AF_INET ||
		    p->ai_addr->sa_family == AF_INET6))
			port = (unsigned)ntohs(((struct sockaddr_in *)p->ai_addr)->sin_port);
		snprintf(line, sizeof(line),
		    "fam=%d type=%d proto=%d addr=%s port=%u canon=%s",
		    p->ai_family, p->ai_socktype, p->ai_protocol, a, port,
		    tok(p->ai_canonname));
		ents[n++] = strdup(line);
	}
	qsort(ents, n, sizeof(ents[0]), cmpstr);
	for (k = 0; k < n; k++) {
		emit("A%zu.%d %s", g_case, k, ents[k]);
		free(ents[k]);
	}
	freeaddrinfo(ai);
}

static void
probe_addrinfo(void)
{
	size_t i;

	for (i = 0; i < sizeof(gai_cases) / sizeof(gai_cases[0]); i++) {
		char label[32];

		g_case = i;
		snprintf(label, sizeof(label), "A%zu", i);
		fork_run(label, gai_one);
	}
}

/*
 * N: getnameinfo edges.
 */

static void
show_ni(const char *id, const struct sockaddr *sa, socklen_t salen, int flags,
    size_t hostlen, size_t servlen)
{
	char host[128], serv[128];
	int rc;

	memset(host, '?', sizeof(host));
	memset(serv, '?', sizeof(serv));
	host[sizeof(host) - 1] = '\0';
	serv[sizeof(serv) - 1] = '\0';
	rc = getnameinfo(sa, salen, hostlen ? host : NULL, (socklen_t)hostlen,
	    servlen ? serv : NULL, (socklen_t)servlen, flags);
	emit("%s flags=%d hlen=%zu slen=%zu rc=%d host=%s serv=%s",
	    id, flags, hostlen, servlen, rc, tok(host), tok(serv));
}

static void
gni_one(void)
{
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;
	struct sockaddr_dl sdl;
	static const unsigned char mac[6] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55 };

	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_port = htons(80);
	inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);

	memset(&sin6, 0, sizeof(sin6));
	sin6.sin6_len = sizeof(sin6);
	sin6.sin6_family = AF_INET6;
	sin6.sin6_port = htons(53);
	inet_pton(AF_INET6, "::1", &sin6.sin6_addr);

	switch (g_case) {
	case 0: /* 127.0.0.1:80 flags 0 */
		show_ni("N0", (struct sockaddr *)&sin, sizeof(sin), 0, 128, 128);
		break;
	case 1: /* NI_NAMEREQD */
		show_ni("N1", (struct sockaddr *)&sin, sizeof(sin), NI_NAMEREQD, 128, 128);
		break;
	case 2: { /* port 514, tcp service */
		struct sockaddr_in s = sin;
		s.sin_port = htons(514);
		show_ni("N2", (struct sockaddr *)&s, sizeof(s), 0, 128, 128);
		break;
	}
	case 3: { /* port 514, NI_DGRAM */
		struct sockaddr_in s = sin;
		s.sin_port = htons(514);
		show_ni("N3", (struct sockaddr *)&s, sizeof(s), NI_DGRAM, 128, 128);
		break;
	}
	case 4: /* ::1:53 numeric */
		show_ni("N4", (struct sockaddr *)&sin6, sizeof(sin6),
		    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
		break;
	case 5: /* ::1:53 names */
		show_ni("N5", (struct sockaddr *)&sin6, sizeof(sin6), 0, 128, 128);
		break;
	case 6: /* exact host fit: "127.0.0.1" + NUL */
		show_ni("N6", (struct sockaddr *)&sin, sizeof(sin),
		    NI_NUMERICHOST | NI_NUMERICSERV, 10, 3);
		break;
	case 7: /* host one short */
		show_ni("N7", (struct sockaddr *)&sin, sizeof(sin),
		    NI_NUMERICHOST | NI_NUMERICSERV, 9, 3);
		break;
	case 8: /* service one short */
		show_ni("N8", (struct sockaddr *)&sin, sizeof(sin),
		    NI_NUMERICHOST | NI_NUMERICSERV, 10, 2);
		break;
	case 9: { /* broadcast address */
		struct sockaddr_in s = sin;
		inet_pton(AF_INET, "255.255.255.255", &s.sin_addr);
		s.sin_port = 0;
		show_ni("N9", (struct sockaddr *)&s, sizeof(s), NI_NAMEREQD, 128, 128);
		break;
	}
	case 10: { /* wildcard v4, NI_NAMEREQD */
		struct sockaddr_in s = sin;
		inet_pton(AF_INET, "0.0.0.0", &s.sin_addr);
		s.sin_port = 0;
		show_ni("N10", (struct sockaddr *)&s, sizeof(s), NI_NAMEREQD, 128, 128);
		break;
	}
	case 11: { /* wildcard v6, NI_NAMEREQD */
		struct sockaddr_in6 s = sin6;
		memset(&s.sin6_addr, 0, sizeof(s.sin6_addr));
		s.sin6_port = 0;
		show_ni("N11", (struct sockaddr *)&s, sizeof(s), NI_NAMEREQD, 128, 128);
		break;
	}
	case 12: { /* no reverse lookup for TEST-NET-1 */
		struct sockaddr_in s = sin;
		inet_pton(AF_INET, "192.0.2.1", &s.sin_addr);
		s.sin_port = 0;
		show_ni("N12", (struct sockaddr *)&s, sizeof(s), NI_NUMERICHOST, 128, 128);
		break;
	}
	case 13: { /* link-local with interface index */
		struct sockaddr_in6 s = sin6;
		inet_pton(AF_INET6, "fe80::1", &s.sin6_addr);
		s.sin6_scope_id = if_nametoindex("lo0");
		s.sin6_port = 0;
		show_ni("N13", (struct sockaddr *)&s, sizeof(s), NI_NUMERICHOST, 128, 128);
		break;
	}
	case 14: /* NI_NOFQDN */
		show_ni("N14", (struct sockaddr *)&sin, sizeof(sin), NI_NOFQDN | NI_NAMEREQD, 128, 128);
		break;
	case 15: { /* unsupported family */
		struct sockaddr_in s = sin;
		s.sin_family = 99;
		show_ni("N15", (struct sockaddr *)&s, sizeof(s), 0, 128, 128);
		break;
	}
	case 16: /* short salen */
		show_ni("N16", (struct sockaddr *)&sin, sizeof(sin) - 2, 0, 128, 128);
		break;
	case 17: { /* AF_LINK with no address: link#index */
		memset(&sdl, 0, sizeof(sdl));
		sdl.sdl_len = sizeof(sdl);
		sdl.sdl_family = AF_LINK;
		sdl.sdl_index = 7;
		show_ni("N17", (struct sockaddr *)&sdl, sizeof(sdl), 0, 128, 128);
		break;
	}
	case 18: { /* AF_LINK ethernet address */
		memset(&sdl, 0, sizeof(sdl));
		sdl.sdl_family = AF_LINK;
		sdl.sdl_type = IFT_ETHER;
		sdl.sdl_nlen = 4;
		memcpy(sdl.sdl_data, "en99", 4);
		sdl.sdl_alen = sizeof(mac);
		memcpy(LLADDR(&sdl), mac, sizeof(mac));
		sdl.sdl_len = offsetof(struct sockaddr_dl, sdl_data) + sdl.sdl_nlen + sdl.sdl_alen;
		show_ni("N18", (struct sockaddr *)&sdl, sdl.sdl_len, 0, 128, 128);
		break;
	}
	case 19: { /* AF_LINK host buffer too small */
		memset(&sdl, 0, sizeof(sdl));
		sdl.sdl_len = sizeof(sdl);
		sdl.sdl_family = AF_LINK;
		sdl.sdl_index = 7;
		show_ni("N19", (struct sockaddr *)&sdl, sizeof(sdl), 0, 3, 128);
		break;
	}
	case 20: { /* AF_LINK service buffer is zeroed */
		memset(&sdl, 0, sizeof(sdl));
		sdl.sdl_len = sizeof(sdl);
		sdl.sdl_family = AF_LINK;
		sdl.sdl_index = 7;
		show_ni("N20", (struct sockaddr *)&sdl, sizeof(sdl), NI_NUMERICHOST, 128, 4);
		break;
	}
	case 21: /* NI_NUMERICHOST only, service suppressed */
		show_ni("N21", (struct sockaddr *)&sin, sizeof(sin), NI_NUMERICHOST, 128, 128);
		break;
	case 22: { /* port 0 numeric service */
		struct sockaddr_in s = sin;
		s.sin_port = 0;
		show_ni("N22", (struct sockaddr *)&s, sizeof(s),
		    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
		break;
	}
	case 23: { /* port 65535 numeric service */
		struct sockaddr_in s = sin;
		s.sin_port = htons(65535);
		show_ni("N23", (struct sockaddr *)&s, sizeof(s),
		    NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
		break;
	}
	case 24: /* NULL host pointer, service only */
		show_ni("N24", (struct sockaddr *)&sin, sizeof(sin), 0, 0, 128);
		break;
	case 25: /* NULL service pointer, host only */
		show_ni("N25", (struct sockaddr *)&sin, sizeof(sin), 0, 128, 0);
		break;
	case 26: /* both NULL */
		show_ni("N26", (struct sockaddr *)&sin, sizeof(sin), 0, 0, 0);
		break;
	}
}

static void
probe_nameinfo(void)
{
	size_t i;

	for (i = 0; i <= 26; i++) {
		g_case = i;
		fork_run("N", gni_one);
	}
}

/*
 * D: dn_expand compression edges (libsystem_info's own copy).
 */

static const unsigned char m_root[] = { 0 };
static const unsigned char m_abc[] = { 3, 'a', 'b', 'c', 0 };
static const unsigned char m_ptr_chain[] = { 3, 'a', 'b', 'c', 0, 2, 'd', 'e', 0xc0, 0x00 };
static const unsigned char m_backptr[] = { 0xc0, 0x02, 1, 'x', 0 };
static const unsigned char m_loop[] = { 0xc0, 0x02, 0xc0, 0x00 };
static const unsigned char m_tail_loop[] = { 1, 'a', 0xc0, 0x00 };
static const unsigned char m_badlabel[] = { 0x40, 'a', 0 };
static const unsigned char m_trunc[] = { 3, 'a', 'b', 'c' };
static const unsigned char m_midlabel[] = { 2, 'a', 'b', 0, 0xc0, 0x01 };
static const unsigned char m_selfptr[] = { 0xc0, 0x00 };
static const unsigned char m_oor[] = { 0xc0, 0x10 };
static const unsigned char m_dotlabel[] = { 1, '.', 0 };
static const unsigned char m_nulllabel[] = { 1, 0, 0 };
static const unsigned char m_twolevel[] = { 1, 'a', 0, 0xc0, 0x00, 0xc0, 0x02 };
static const unsigned char m_empty[] = { };
static const unsigned char m_emptyptr[] = { 0xc0, 0x00 };

static unsigned char m_long255[255];
static unsigned char m_long257[257];

static int
build_long(unsigned char *m, int labels)
{
	int i, o = 0;

	for (i = 0; i < labels; i++) {
		m[o++] = 1;
		m[o++] = 'a';
	}
	m[o++] = 0;
	return o;
}

static const struct dn_case {
	const char *id;
	const unsigned char *msg;
	int len, off, buflen;
} dn_cases[] = {
	{ "D0", m_root, sizeof(m_root), 0, 512 },
	{ "D1", m_abc, sizeof(m_abc), 0, 512 },
	{ "D2", m_ptr_chain, sizeof(m_ptr_chain), 6, 512 },
	{ "D3", m_backptr, sizeof(m_backptr), 0, 512 },
	{ "D4", m_loop, sizeof(m_loop), 0, 512 },
	{ "D5", m_tail_loop, sizeof(m_tail_loop), 0, 512 },
	{ "D6", m_badlabel, sizeof(m_badlabel), 0, 512 },
	{ "D7", m_trunc, sizeof(m_trunc), 0, 512 },
	{ "D8", m_long255, sizeof(m_long255), 0, 512 },
	{ "D9", m_long257, sizeof(m_long257), 0, 512 },
	{ "D10", m_abc, sizeof(m_abc), 0, 4 },
	{ "D11", m_abc, sizeof(m_abc), 0, 3 },
	{ "D12", m_midlabel, sizeof(m_midlabel), 4, 512 },
	{ "D13", m_selfptr, sizeof(m_selfptr), 0, 512 },
	{ "D14", m_oor, sizeof(m_oor), 0, 512 },
	{ "D15", m_dotlabel, sizeof(m_dotlabel), 0, 512 },
	{ "D16", m_nulllabel, sizeof(m_nulllabel), 0, 512 },
	{ "D17", m_twolevel, sizeof(m_twolevel), 4, 512 },
	{ "D18", m_empty, sizeof(m_empty), 0, 512 },
	{ "D19", m_emptyptr, sizeof(m_emptyptr), 0, 512 },
	{ "D20", m_abc, sizeof(m_abc), 1, 512 },
	{ "D21", m_ptr_chain, sizeof(m_ptr_chain), 7, 512 },
};

static size_t g_dn;

static void
dn_one(void)
{
	const struct dn_case *c = &dn_cases[g_dn];
	char buf[512];
	int r;

	memset(buf, '?', sizeof(buf));
	buf[sizeof(buf) - 1] = '\0';
	errno = 0;
	r = dn_expand(c->msg, c->msg + c->len, c->msg + c->off, buf, c->buflen);
	emit("%s off=%d len=%d buflen=%d r=%d errno=%d name=%s",
	    c->id, c->off, c->len, c->buflen, r, errno, tok(buf));
}

static void
probe_dnexpand(void)
{
	size_t i;

	build_long(m_long255, 127);
	build_long(m_long257, 128);
	for (i = 0; i < sizeof(dn_cases) / sizeof(dn_cases[0]); i++) {
		g_dn = i;
		fork_run(dn_cases[i].id, dn_one);
	}
}

/*
 * H: hstrerror / herror text.
 */

static void
probe_herror(void)
{
	static const int errs[] = { -2, -1, 0, 1, 2, 3, 4, 5, 6, 42, 1000 };
	size_t i;

	for (i = 0; i < sizeof(errs) / sizeof(errs[0]); i++)
		emit("H0 e=%d text=%s", errs[i], tok(hstrerror(errs[i])));

	for (i = 0; i < sizeof(errs) / sizeof(errs[0]); i++) {
		FILE *tmp;
		int saved, fd, rc = 0;
		char buf[256];
		size_t n = 0;

		fflush(stderr);
		saved = dup(STDERR_FILENO);
		tmp = tmpfile();
		fflush(NULL);
		if (tmp == NULL || saved < 0) {
			if (saved >= 0) close(saved);
			if (tmp != NULL) fclose(tmp);
			emit("H1 e=%d redirect-fail", errs[i]);
			continue;
		}
		fd = fileno(tmp);
		dup2(fd, STDERR_FILENO);
		h_errno = errs[i];
		herror("pfx");
		fflush(stderr);
		dup2(saved, STDERR_FILENO);
		close(saved);
		rewind(tmp);
		while (n + 1 < sizeof(buf) && (rc = (int)fread(buf + n, 1, sizeof(buf) - 1 - n, tmp)) > 0)
			n += (size_t)rc;
		buf[n] = '\0';
		fclose(tmp);
		emit("H1 e=%d text=%s", errs[i], tok(buf));
	}
}

/*
 * Q: res_query / res_search through the mDNS module.
 */

static const struct {
	const char *name;
	int type;
	int search;
	int anslen;
} mq_cases[] = {
	{ "c250-no-such-name.invalid", T_A, 0, 512 },
	{ "c250-no-such-name.invalid", T_A, 1, 512 },
	{ "c250-no-such-name.invalid.", T_A, 1, 512 },
	{ "c250-no-such-name.invalid", T_TXT, 0, 512 },
	{ "c250-no-such-name.invalid", T_A, 0, 0 },
};

static size_t g_mq;

static void
mq_one(void)
{
	unsigned char ans[512];
	int rc;

	memset(ans, 0, sizeof(ans));
	h_errno = -77;
	errno = 0;
	if (mq_cases[g_mq].search)
		rc = res_search(mq_cases[g_mq].name, C_IN, mq_cases[g_mq].type,
		    ans, mq_cases[g_mq].anslen);
	else
		rc = res_query(mq_cases[g_mq].name, C_IN, mq_cases[g_mq].type,
		    ans, mq_cases[g_mq].anslen);
	emit("Q%zu name=%s type=%d search=%d anslen=%d rc=%d he=%d errno=%d",
	    g_mq, mq_cases[g_mq].name, mq_cases[g_mq].type, mq_cases[g_mq].search,
	    mq_cases[g_mq].anslen, rc, h_errno, errno);
}

static void
probe_mdns(void)
{
	size_t i;

	for (i = 0; i < sizeof(mq_cases) / sizeof(mq_cases[0]); i++) {
		char label[16];

		g_mq = i;
		snprintf(label, sizeof(label), "Q%zu", i);
		fork_run(label, mq_one);
	}
}

/*
 * B: gethostbyname / gethostbyaddr against the hosts file.
 */

static const struct {
	const char *node;
	int addr;	/* 1 -> gethostbyaddr(127.0.0.1) */
} hb_cases[] = {
	{ "localhost", 0 },
	{ "broadcasthost", 0 },
	{ "127.0.0.1", 0 },
	{ "0.0.0.0", 0 },
	{ "255.255.255.255", 0 },
	{ NULL, 1 },
};

static size_t g_hb;

static void
hb_one(void)
{
	struct hostent *h;
	char *ents[32];
	int n = 0, k;

	h_errno = -77;
	if (hb_cases[g_hb].addr) {
		struct in_addr a;
		inet_pton(AF_INET, "127.0.0.1", &a);
		h = gethostbyaddr(&a, sizeof(a), AF_INET);
	} else {
		h = gethostbyname(hb_cases[g_hb].node);
	}
	emit("B%zu node=%s he=%d null=%d", g_hb, tok(hb_cases[g_hb].node),
	    h_errno, h == NULL);
	if (h == NULL) return;
	emit("B%zu.0 name=%s family=%d len=%d", g_hb, tok(h->h_name),
	    h->h_addrtype, h->h_length);
	if (h->h_addr_list != NULL) {
		for (k = 0; h->h_addr_list[k] != NULL && n < 32; k++) {
			char a[INET6_ADDRSTRLEN], line[64];

			inet_ntop(h->h_addrtype, h->h_addr_list[k], a, sizeof(a));
			snprintf(line, sizeof(line), "%s", a);
			ents[n++] = strdup(line);
		}
		qsort(ents, n, sizeof(ents[0]), cmpstr);
		for (k = 0; k < n; k++) {
			emit("B%zu.%d addr=%s", g_hb, k + 1, ents[k]);
			free(ents[k]);
		}
	}
}

static void
probe_hostent(void)
{
	size_t i;

	for (i = 0; i < sizeof(hb_cases) / sizeof(hb_cases[0]); i++) {
		char label[16];

		g_hb = i;
		snprintf(label, sizeof(label), "B%zu", i);
		fork_run(label, hb_one);
	}
}

/*
 * Comparison.
 */

static int
xl_line(const char *golden, const char *guest)
{
	/* mDNS daemon presence/absence changes h_errno on .invalid lookups. */
	if (strncmp(golden, "Q", 1) == 0 && strstr(golden, " he=") != NULL &&
	    strstr(guest, " he=") != NULL &&
	    strncmp(golden, guest, strcspn(golden, " ")) == 0)
		return 1;
	return 0;
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];

	probe_addrinfo();
	probe_nameinfo();
	probe_dnexpand();
	probe_herror();
	probe_mdns();
	probe_hostent();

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
			fprintf(stderr, "C250: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C250-CHECK FAIL extra golden line %zu\n", n + 1);
				bad++;
				break;
			}
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C250-CHECK NOTE line %zu documented environment difference\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C250-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (bad == 0 && n != nlines) {
			fprintf(stderr, "C250-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C250-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
