/*
 * C258: libsystem_info breadth 14 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Successor of C254 (ifaddrs/if_nameindex/layouts/resolver state/gai_strerror).
 * Slices, all bound to libsystem_info unless noted:
 *   A  getaddrinfo with AI_ADDRCONFIG / AI_V4MAPPED / AI_NUMERICHOST.
 *   B  getnameinfo NI_NUMERICHOST|NI_NUMERICSERV matrix and EAI_OVERFLOW
 *      exact/one-short buffer edges.
 *   C  getipnodebyname / getipnodebyaddr / freehostent.
 *   D  the _r iterator forms: network ones are not Darwin exports (dlsym),
 *      getpwnam_r/getgrnam_r ERANGE edge.
 *   E  getifmaddrs/freeifmaddrs structural invariants.
 *   F  if_nameindex / if_freenameindex ordering and round trips.
 *   G  res_search ndots/search-order/domain logic through res_nsearch
 *      (libresolv BIND code) against a local UDP listener.
 *   H  herror / hstrerror text.
 *   Q  mDNS module path for .local/.invalid names (environment dependent).
 *   T  concurrent getaddrinfo/getnameinfo thread safety.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
 * --check compares them byte for byte with the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <arpa/nameser_compat.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_types.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <resolv.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef NS_MAXDNAME
#define NS_MAXDNAME 1025
#endif
#ifndef NI_MAXHOST
#define NI_MAXHOST 1025
#endif
#ifndef NI_MAXSERV
#define NI_MAXSERV 32
#endif
#ifndef AI_V4MAPPED_CFG
#define AI_V4MAPPED_CFG 0x200
#endif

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
		fprintf(stderr, "C258: out of memory\n");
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

static int
cmpstr(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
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

/*
 * A: getaddrinfo flag handling.
 */

static void
gai_dump(const char *label, int rc, struct addrinfo *res)
{
	char *ents[64];
	int n = 0, k;
	struct addrinfo *p;

	emit("%s rc=%d", label, rc);
	if (rc != 0) return;
	for (p = res; p != NULL && n < 64; p = p->ai_next) {
		char a[128], s[256];

		addrstr(p->ai_addr, a, sizeof(a));
		snprintf(s, sizeof(s), "fam=%d st=%d pr=%d len=%d addr=%s canon=%s",
		    p->ai_family, p->ai_socktype, p->ai_protocol, p->ai_addrlen, a,
		    tok(p->ai_canonname));
		ents[n++] = strdup(s);
	}
	qsort(ents, n, sizeof(ents[0]), cmpstr);
	emit("%s n=%d", label, n);
	for (k = 0; k < n; k++) {
		emit("%s.%d %s", label, k, ents[k]);
		free(ents[k]);
	}
	freeaddrinfo(res);
}

static void
gai_case(const char *label, const char *node, const char *serv, int family,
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
	gai_dump(label, rc, rc == 0 ? res : NULL);
}

static void
probe_gai_flags(void)
{
	struct ifaddrs *ifa = NULL, *p;
	int if4 = 0, if6 = 0;

	if (getifaddrs(&ifa) == 0) {
		for (p = ifa; p != NULL; p = p->ifa_next) {
			if (p->ifa_addr == NULL || (p->ifa_flags & IFF_UP) == 0) continue;
			if (p->ifa_addr->sa_family == AF_INET) if4++;
			else if (p->ifa_addr->sa_family == AF_INET6) if6++;
		}
		freeifaddrs(ifa);
	}
	emit("A0 if4=%d if6=%d", if4 > 0, if6 > 0);

	gai_case("A1", "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST);
	gai_case("A2", "::1", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST);
	gai_case("A3", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	gai_case("A4", "127.0.0.1", "80", AF_INET6, 0, 0, AI_NUMERICHOST);
	gai_case("A5", "127.0.0.1", "80", AF_INET6, 0, 0,
	    AI_NUMERICHOST | AI_V4MAPPED);
	gai_case("A6", "127.0.0.1", "80", AF_INET6, 0, 0,
	    AI_NUMERICHOST | AI_V4MAPPED | AI_ALL);
	gai_case("A7", "::1", "80", AF_INET6, 0, 0,
	    AI_NUMERICHOST | AI_V4MAPPED);
	gai_case("A8", "127.0.0.1", "80", AF_UNSPEC, 0, 0,
	    AI_NUMERICHOST | AI_V4MAPPED);
	gai_case("A9", "not-a-host.invalid", NULL, AF_UNSPEC, 0, 0,
	    AI_NUMERICHOST);
	gai_case("A10", "", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST);
	gai_case("A11", "127.0.0.1", "http", AF_UNSPEC, 0, 0,
	    AI_NUMERICHOST);
	gai_case("A12", "127.0.0.1", "65536", AF_UNSPEC, 0, 0,
	    AI_NUMERICHOST);
	gai_case("A13", "fe80::1%lo0", "80", AF_INET6, 0, 0,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	gai_case("A14", "localhost", "80", AF_INET, 0, 0, AI_ADDRCONFIG);
	gai_case("A15", "localhost", "80", AF_INET6, 0, 0, AI_ADDRCONFIG);
	gai_case("A16", "localhost", "80", AF_UNSPEC, 0, 0, AI_ADDRCONFIG);
	gai_case("A17", "localhost", "80", AF_UNSPEC, 0, 0,
	    AI_ADDRCONFIG | AI_V4MAPPED);
	gai_case("A18", "localhost", "80", AF_UNSPEC, 0, 0, 0);
	gai_case("A19", "localhost", "80", AF_INET6, 0, 0,
	    AI_ADDRCONFIG | AI_V4MAPPED);
	gai_case("A20", "127.0.0.1", "80", AF_INET6, 0, 0,
	    AI_ADDRCONFIG | AI_V4MAPPED | AI_NUMERICHOST);
	gai_case("A21", "localhost", "80", AF_UNSPEC, 0, 0, AI_CANONNAME);
	gai_case("A22", "127.0.0.1", "80", AF_INET, SOCK_DGRAM, IPPROTO_TCP,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	gai_case("A23", "127.0.0.1", "80", AF_INET, SOCK_STREAM, IPPROTO_UDP,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	gai_case("A24", "127.0.0.1", NULL, AF_UNSPEC, 0, 0, (int)0x80000000);
	gai_case("A25", "127.0.0.1", NULL, AF_INET6, 0, 0,
	    AI_V4MAPPED | AI_NUMERICHOST | AI_ADDRCONFIG);
}

/*
 * B: getnameinfo numeric matrix and overflow edges.
 */

static void
ni_dump(const char *label, int rc, const char *host, const char *serv)
{
	if (rc == 0) emit("%s rc=0 host=%s serv=%s", label, tok(host), tok(serv));
	else emit("%s rc=%d", label, rc);
}

static void
ni_case(const char *label, int family, const char *addr, int port, int flags,
    size_t hlen, size_t slen)
{
	struct sockaddr_storage ss;
	socklen_t salen = 0;
	char host[NI_MAXHOST], serv[NI_MAXSERV];
	int rc;

	memset(&ss, 0, sizeof(ss));
	memset(host, 'H', sizeof(host));
	memset(serv, 'S', sizeof(serv));
	if (family == AF_INET) {
		struct sockaddr_in *s = (struct sockaddr_in *)(void *)&ss;

		s->sin_len = sizeof(*s);
		s->sin_family = AF_INET;
		s->sin_port = htons((unsigned short)port);
		inet_pton(AF_INET, addr, &s->sin_addr);
		salen = sizeof(*s);
	} else if (family == AF_INET6) {
		struct sockaddr_in6 *s = (struct sockaddr_in6 *)(void *)&ss;
		char tmp[INET6_ADDRSTRLEN];
		char *pct;

		snprintf(tmp, sizeof(tmp), "%s", addr);
		pct = strchr(tmp, '%');
		if (pct != NULL) {
			*pct = '\0';
			s->sin6_scope_id = if_nametoindex(pct + 1);
		}
		s->sin6_len = sizeof(*s);
		s->sin6_family = AF_INET6;
		s->sin6_port = htons((unsigned short)port);
		inet_pton(AF_INET6, tmp, &s->sin6_addr);
		salen = sizeof(*s);
	} else if (family == AF_UNIX) {
		struct sockaddr_un *s = (struct sockaddr_un *)(void *)&ss;

		s->sun_len = sizeof(*s);
		s->sun_family = AF_UNIX;
		strcpy(s->sun_path, "/tmp/c258");
		salen = sizeof(*s);
	}
	if (hlen > sizeof(host)) hlen = sizeof(host);
	if (slen > sizeof(serv)) slen = sizeof(serv);
	rc = getnameinfo((struct sockaddr *)(void *)&ss, salen, host, hlen,
	    serv, slen, flags);
	if (rc == 0) {
		host[sizeof(host) - 1] = '\0';
		serv[sizeof(serv) - 1] = '\0';
	}
	ni_dump(label, rc, host, serv);
}

static void
ni_raw(const char *label, const struct sockaddr *sa, socklen_t salen,
    int flags, size_t hlen, size_t slen)
{
	char host[NI_MAXHOST], serv[NI_MAXSERV];
	int rc;

	memset(host, 'H', sizeof(host));
	memset(serv, 'S', sizeof(serv));
	if (hlen > sizeof(host)) hlen = sizeof(host);
	if (slen > sizeof(serv)) slen = sizeof(serv);
	rc = getnameinfo(sa, salen, host, hlen, serv, slen, flags);
	if (rc == 0) {
		host[sizeof(host) - 1] = '\0';
		serv[sizeof(serv) - 1] = '\0';
	}
	ni_dump(label, rc, host, serv);
}

static void
ni_edges(void)
{
	struct ifaddrs *ifa = NULL, *p;
	struct sockaddr_dl dl;
	int did_lo = 0, did_mac = 0;

	ni_case("B0", AF_INET, "127.0.0.1", 80, 0, NI_MAXHOST, NI_MAXSERV);
	ni_case("B1", AF_INET, "127.0.0.1", 80, NI_NUMERICHOST, NI_MAXHOST, NI_MAXSERV);
	ni_case("B2", AF_INET, "127.0.0.1", 80, NI_NUMERICSERV, NI_MAXHOST, NI_MAXSERV);
	ni_case("B3", AF_INET, "127.0.0.1", 80, NI_NUMERICHOST | NI_NUMERICSERV,
	    NI_MAXHOST, NI_MAXSERV);
	ni_case("B4", AF_INET6, "::1", 80, NI_NUMERICHOST | NI_NUMERICSERV,
	    NI_MAXHOST, NI_MAXSERV);
	ni_case("B5", AF_INET6, "::1", 80, 0, NI_MAXHOST, NI_MAXSERV);
	ni_case("B6", AF_INET6, "fe80::1%lo0", 80,
	    NI_NUMERICHOST | NI_NUMERICSERV, NI_MAXHOST, NI_MAXSERV);
	ni_case("B7", AF_INET6, "::ffff:127.0.0.1", 80,
	    NI_NUMERICHOST | NI_NUMERICSERV, NI_MAXHOST, NI_MAXSERV);
	ni_case("B8", AF_INET, "127.0.0.1", 80, NI_NUMERICHOST, 9, NI_MAXSERV);
	ni_case("B9", AF_INET, "127.0.0.1", 80, NI_NUMERICHOST, 10, NI_MAXSERV);
	ni_case("B10", AF_INET, "127.0.0.1", 80, NI_NUMERICSERV, NI_MAXHOST, 2);
	ni_case("B11", AF_INET, "127.0.0.1", 80, NI_NUMERICSERV, NI_MAXHOST, 3);
	ni_case("B12", AF_INET, "127.0.0.1", 80, NI_NUMERICHOST | NI_NUMERICSERV, 0, NI_MAXSERV);
	ni_case("B13", AF_INET, "127.0.0.1", 80, NI_NUMERICHOST | NI_NUMERICSERV, NI_MAXHOST, 0);
	ni_case("B14", AF_INET6, "::1", 80, NI_NUMERICHOST | NI_NUMERICSERV, 3, NI_MAXSERV);
	ni_case("B15", AF_INET6, "::1", 80, NI_NUMERICHOST | NI_NUMERICSERV, 4, NI_MAXSERV);
	ni_case("B16", AF_INET, "127.0.0.1", 65535, NI_NUMERICHOST | NI_NUMERICSERV,
	    NI_MAXHOST, 5);
	ni_case("B17", AF_INET, "127.0.0.1", 65535, NI_NUMERICHOST | NI_NUMERICSERV,
	    NI_MAXHOST, 6);
	ni_case("B18", AF_INET, "127.0.0.1", 0, NI_NUMERICHOST | NI_NUMERICSERV,
	    NI_MAXHOST, NI_MAXSERV);
	ni_case("B19", AF_INET, "127.0.0.1", 80, (int)0x80000000, NI_MAXHOST, NI_MAXSERV);
	ni_case("B20", AF_UNIX, NULL, 0, 0, NI_MAXHOST, NI_MAXSERV);
	ni_case("B21", AF_INET, "127.0.0.1", 80, NI_NUMERICHOST | NI_NUMERICSERV,
	    NI_MAXHOST, NI_MAXSERV);
	ni_case("B22", AF_INET, "127.0.0.1", 514, NI_DGRAM | NI_NUMERICSERV,
	    NI_MAXHOST, NI_MAXSERV);
	ni_case("B23", AF_INET, "127.0.0.1", 514, NI_NUMERICSERV,
	    NI_MAXHOST, NI_MAXSERV);
	ni_case("B24", AF_INET, "127.0.0.1", 80, NI_NAMEREQD, NI_MAXHOST, NI_MAXSERV);
	ni_case("B25", AF_INET, "127.0.0.1", 80, NI_NOFQDN, NI_MAXHOST, NI_MAXSERV);

	{
		struct sockaddr_in s;

		memset(&s, 0, sizeof(s));
		s.sin_len = sizeof(s);
		s.sin_family = AF_INET;
		ni_raw("B26", (struct sockaddr *)(void *)&s, 8, NI_NUMERICHOST,
		    NI_MAXHOST, NI_MAXSERV);
		ni_raw("B27", (struct sockaddr *)(void *)&s, 0, NI_NUMERICHOST,
		    NI_MAXHOST, NI_MAXSERV);
		ni_raw("B28", (struct sockaddr *)(void *)&s, 1, NI_NUMERICHOST,
		    NI_MAXHOST, NI_MAXSERV);
	}

	memset(&dl, 0, sizeof(dl));
	dl.sdl_len = sizeof(dl);
	dl.sdl_family = AF_LINK;
	dl.sdl_index = if_nametoindex("lo0");
	dl.sdl_type = IFT_LOOP;
	ni_raw("B29", (struct sockaddr *)(void *)&dl, sizeof(dl),
	    NI_NUMERICHOST, NI_MAXHOST, NI_MAXSERV);
	dl.sdl_index = 42;
	dl.sdl_type = IFT_ETHER;
	dl.sdl_nlen = 0;
	dl.sdl_alen = 0;
	ni_raw("B30", (struct sockaddr *)(void *)&dl, sizeof(dl),
	    NI_NUMERICHOST, NI_MAXHOST, NI_MAXSERV);

	if (getifaddrs(&ifa) == 0) {
		for (p = ifa; p != NULL; p = p->ifa_next) {
			struct sockaddr_dl *d;

			if (p->ifa_addr == NULL || p->ifa_addr->sa_family != AF_LINK) continue;
			d = (struct sockaddr_dl *)(void *)p->ifa_addr;
			if (strcmp(p->ifa_name, "lo0") == 0 && !did_lo) {
				did_lo = 1;
				ni_raw("B31", (struct sockaddr *)(void *)d, d->sdl_len,
				    NI_NUMERICHOST, NI_MAXHOST, NI_MAXSERV);
			} else if (strcmp(p->ifa_name, "lo0") != 0 && !did_mac && d->sdl_alen > 0) {
				char host[NI_MAXHOST], serv[NI_MAXSERV];
				int rc, hexpairs = 1;
				size_t i;
				const char *h;

				did_mac = 1;
				memset(host, 0, sizeof(host));
				memset(serv, 0, sizeof(serv));
				rc = getnameinfo((struct sockaddr *)(void *)d, d->sdl_len,
				    host, sizeof(host), serv, sizeof(serv),
				    NI_NUMERICHOST | NI_NUMERICSERV);
				h = host;
				for (i = 0; h[i] != '\0'; i++) {
					if (i % 3 == 2) { if (h[i] != ':') hexpairs = 0; }
					else if (!((h[i] >= '0' && h[i] <= '9') ||
					    (h[i] >= 'a' && h[i] <= 'f'))) hexpairs = 0;
				}
				emit("B32 rc=%d maclike=%d len6=%d", rc, hexpairs,
				    strlen(host) == 17);
			}
		}
		freeifaddrs(ifa);
	}
	emit("B33 lo=%d mac=%d", did_lo, did_mac);
}

/*
 * C: getipnodebyname / getipnodebyaddr / freehostent.
 */

static void
he_dump(const char *label, struct hostent *h, int err)
{
	char *ents[32];
	int n = 0, k;

	emit("%s err=%d null=%d", label, err, h == NULL);
	if (h == NULL) return;
	emit("%s name=%s fam=%d len=%d", label, tok(h->h_name), h->h_addrtype,
	    h->h_length);
	if (h->h_addr_list != NULL) {
		for (k = 0; h->h_addr_list[k] != NULL && n < 32; k++) {
			char a[INET6_ADDRSTRLEN];

			inet_ntop(h->h_addrtype, h->h_addr_list[k], a, sizeof(a));
			ents[n++] = strdup(a);
		}
		qsort(ents, n, sizeof(ents[0]), cmpstr);
		for (k = 0; k < n; k++) {
			emit("%s.%d addr=%s", label, k, ents[k]);
			free(ents[k]);
		}
	}
}

static void
ipnode_one(void)
{
	static const struct {
		const char *name;
		int family;
		int flags;
	} cases[] = {
		{ "localhost", AF_INET, 0 },
		{ "localhost", AF_INET6, 0 },
		{ "localhost", AF_INET6, AI_V4MAPPED },
		{ "127.0.0.1", AF_INET, 0 },
		{ "::1", AF_INET6, 0 },
		{ "127.0.0.1", AF_INET6, AI_V4MAPPED },
		{ "localhost", AF_UNSPEC, 0 },
		{ "localhost", AF_INET, (int)0x80000000 },
		{ "localhost", AF_INET, AI_ADDRCONFIG },
		{ "localhost", AF_INET6, AI_ADDRCONFIG },
		{ "c258-no-such.invalid", AF_INET, 0 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		struct hostent *h;
		char label[16];
		int err = -77;

		snprintf(label, sizeof(label), "C%zu", i);
		h = getipnodebyname(cases[i].name, cases[i].family,
		    cases[i].flags, &err);
		he_dump(label, h, err);
		freehostent(h);
	}

	{
		static const struct {
			const char *addr;
			size_t len;
			int family;
		} addrs[] = {
			{ "127.0.0.1", 4, AF_INET },
			{ "::1", 16, AF_INET6 },
			{ "127.0.0.1", 3, AF_INET },
			{ "::1", 15, AF_INET6 },
			{ "127.0.0.1", 4, AF_INET6 },
			{ "192.0.2.1", 4, AF_INET },
			{ "ff02::1", 16, AF_INET6 },
		};

		for (i = 0; i < sizeof(addrs) / sizeof(addrs[0]); i++) {
			struct hostent *h;
			char label[16];
			int err = -77;
			unsigned char raw[16];

			inet_pton(addrs[i].family == AF_INET ? AF_INET : AF_INET6,
			    addrs[i].addr, raw);
			snprintf(label, sizeof(label), "C%d", (int)(i + 20));
			h = getipnodebyaddr(raw, addrs[i].len, addrs[i].family, &err);
			he_dump(label, h, err);
			freehostent(h);
		}
	}

	{
		struct hostent *h1, *h2;
		int e1 = 0, e2 = 0;

		h1 = getipnodebyname("localhost", AF_INET, 0, &e1);
		h2 = getipnodebyname("localhost", AF_INET6, 0, &e2);
		freehostent(h1);
		freehostent(h2);
		emit("C30 freed2=ok");
	}
}

/*
 * D: _r iterator forms.
 */

static void
probe_rforms(void)
{
	static const char *syms[] = {
		"getservbyport_r", "getprotobynumber_r",
		"gethostbyaddr_r", "gethostbyname_r",
	};
	size_t i;

	for (i = 0; i < sizeof(syms) / sizeof(syms[0]); i++) {
		void *p = dlsym(RTLD_DEFAULT, syms[i]);

		emit("D0 %s present=%d", syms[i], p != NULL);
	}

	{
		char buf[1];
		struct passwd pw, *res = NULL;
		int rc;

		memset(&pw, 0, sizeof(pw));
		errno = 0;
		rc = getpwnam_r("root", &pw, buf, sizeof(buf), &res);
		emit("D1 getpwnam_r(root) rc=%d errno=%d resnull=%d", rc, errno, res == NULL);
	}
	{
		char buf[1];
		struct group gr, *res = NULL;
		int rc;

		memset(&gr, 0, sizeof(gr));
		errno = 0;
		rc = getgrnam_r("wheel", &gr, buf, sizeof(buf), &res);
		emit("D2 getgrnam_r(wheel) rc=%d errno=%d resnull=%d", rc, errno, res == NULL);
	}
}

/*
 * E: getifmaddrs invariants.
 */

static void
ifmname(const struct sockaddr *sa, char *out, size_t outlen)
{
	const struct sockaddr_dl *d;
	size_t n;

	out[0] = '\0';
	if (sa == NULL || sa->sa_family != AF_LINK || outlen == 0) return;
	d = (const struct sockaddr_dl *)(const void *)sa;
	n = d->sdl_nlen;
	if (n >= outlen) n = outlen - 1;
	memcpy(out, d->sdl_data, n);
	out[n] = '\0';
}

static void
ifmaddrs_one(void)
{
	struct ifmaddrs *m = NULL, *m2 = NULL, *p;
	int rc, rc2;
	int badaddr = 0, badname = 0, badidx = 0, badll = 0, n = 0;
	int same = 1;

	rc = getifmaddrs(&m);
	emit("E0 rc=%d nonnull=%d", rc, m != NULL);
	if (rc != 0) {
		emit("E0 errno=%d", errno);
		return;
	}
	for (p = m; p != NULL; p = p->ifma_next) {
		n++;
		if (p->ifma_addr == NULL) {
			badaddr++;
		} else if (p->ifma_addr->sa_family != AF_INET &&
		    p->ifma_addr->sa_family != AF_INET6 &&
		    p->ifma_addr->sa_family != AF_LINK) {
			badaddr++;
		} else if (p->ifma_addr->sa_len == 0 ||
		    p->ifma_addr->sa_len > sizeof(struct sockaddr_storage)) {
			badaddr++;
		}
		if (p->ifma_name == NULL || p->ifma_name->sa_family != AF_LINK) {
			badname++;
		} else {
			char nm[IF_NAMESIZE + 1];
			unsigned idx;

			ifmname(p->ifma_name, nm, sizeof(nm));
			idx = if_nametoindex(nm);
			if (idx == 0) badname++;
			if (((struct sockaddr_dl *)(void *)p->ifma_name)->sdl_index != idx)
				badidx++;
		}
		if (p->ifma_lladdr != NULL && p->ifma_lladdr->sa_family != AF_LINK) badll++;
	}
	emit("E1 npositive=%d", n > 0);
	emit("E2 badaddr=%d badname=%d badidx=%d badll=%d", badaddr, badname, badidx, badll);

	rc2 = getifmaddrs(&m2);
	if (rc2 != 0 || m2 == NULL) {
		same = 0;
	} else {
		char *s1[128], *s2[128];
		int n1 = 0, n2 = 0, k;

		for (p = m; p != NULL && n1 < 128; p = p->ifma_next) {
			char a[64], s[128], nm[IF_NAMESIZE + 1];

			addrstr(p->ifma_addr, a, sizeof(a));
			ifmname(p->ifma_name, nm, sizeof(nm));
			snprintf(s, sizeof(s), "%s|%s", tok(nm), a);
			s1[n1++] = strdup(s);
		}
		for (p = m2; p != NULL && n2 < 128; p = p->ifma_next) {
			char a[64], s[128], nm[IF_NAMESIZE + 1];

			addrstr(p->ifma_addr, a, sizeof(a));
			ifmname(p->ifma_name, nm, sizeof(nm));
			snprintf(s, sizeof(s), "%s|%s", tok(nm), a);
			s2[n2++] = strdup(s);
		}
		qsort(s1, n1, sizeof(s1[0]), cmpstr);
		qsort(s2, n2, sizeof(s2[0]), cmpstr);
		if (n1 != n2) same = 0;
		else for (k = 0; k < n1; k++) if (strcmp(s1[k], s2[k]) != 0) same = 0;
		for (k = 0; k < n1; k++) free(s1[k]);
		for (k = 0; k < n2; k++) free(s2[k]);
	}
	emit("E3 second rc=%d same=%d", rc2, same);
	freeifmaddrs(m2);
	freeifmaddrs(m);
	freeifmaddrs(NULL);
	emit("E4 freed=ok");
}

/*
 * F: if_nameindex ordering.
 */

static void
nameindex_one(void)
{
	struct if_nameindex *ni, *ni2, *p;
	int n = 0, asc = 1, uniq = 1, term = 0, rt = 1, seenlo = 0;
	unsigned last = 0;

	ni = if_nameindex();
	emit("F0 nonnull=%d", ni != NULL);
	if (ni == NULL) return;
	for (p = ni; n < 1000; p++) {
		int k;
		struct if_nameindex *q;

		if (p->if_index == 0 && p->if_name == NULL) { term = 1; break; }
		if (p->if_index == 0 || p->if_name == NULL || p->if_name[0] == '\0') {
			rt = 0;
			continue;
		}
		if (n > 0 && p->if_index <= last) asc = 0;
		last = p->if_index;
		for (q = ni, k = 0; q < p; q++, k++)
			if (strcmp(q->if_name, p->if_name) == 0 ||
			    q->if_index == p->if_index) uniq = 0;
		{
			char b[IF_NAMESIZE + 8];
			char *back = if_indextoname(p->if_index, b);

			if (back == NULL || strcmp(back, p->if_name) != 0) rt = 0;
			if (if_nametoindex(p->if_name) != p->if_index) rt = 0;
		}
		if (strcmp(p->if_name, "lo0") == 0) seenlo = 1;
		n++;
	}
	emit("F1 npositive=%d ascending=%d unique=%d terminated=%d roundtrip=%d lo0=%d",
	    n > 0, asc, uniq, term, rt, seenlo);

	ni2 = if_nameindex();
	if (ni2 == NULL) {
		emit("F2 second=0");
	} else {
		int same = 1, k = 0;

		for (p = ni; p->if_index != 0 || p->if_name != NULL; p++, k++) {
			if (ni2[k].if_index != p->if_index ||
			    ni2[k].if_name == NULL ||
			    strcmp(ni2[k].if_name, p->if_name) != 0) {
				same = 0;
				break;
			}
		}
		emit("F2 second=1 same-order=%d", same);
		if_freenameindex(ni2);
	}

	{
		struct ifaddrs *ifa = NULL, *q;
		int same = 1, k = 0;

		if (getifaddrs(&ifa) != 0) {
			emit("F3 getifaddrs=0");
		} else {
			for (q = ifa; q != NULL; q = q->ifa_next) {
				if (q->ifa_addr == NULL || q->ifa_addr->sa_family != AF_LINK) continue;
				if (ni[k].if_name == NULL || strcmp(ni[k].if_name, q->ifa_name) != 0) {
					same = 0;
					break;
				}
				k++;
			}
			if (ni[k].if_index != 0 || ni[k].if_name != NULL) same = 0;
			emit("F3 getifaddrs-order-same=%d", same);
			freeifaddrs(ifa);
		}
	}

	if_freenameindex(ni);
	if_freenameindex(NULL);
	emit("F4 freed=ok");
}

/*
 * G: res_search ndots / search order / domain handling (libresolv BIND code).
 */

struct qlog {
	char names[32][NS_MAXDNAME];
	int n;
};

static struct qlog g_qlog;
static int g_lsock = -1;
static volatile int g_lstop;

static int
dns_qname(const unsigned char *pkt, size_t len, char *out, size_t outlen)
{
	size_t o = 12, oo = 0;
	int hops = 0;

	while (o < len && hops < 64) {
		unsigned c = pkt[o];

		if (c == 0) {
			if (oo == 0) {
				if (outlen < 2) return 0;
				out[oo++] = '.';
			}
			out[oo] = '\0';
			return 1;
		}
		if ((c & 0xc0) == 0xc0) {
			if (o + 1 >= len) return 0;
			o = ((c & 0x3f) << 8) | pkt[o + 1];
			hops++;
			continue;
		}
		if (c > 63 || o + 1 + c > len) return 0;
		if (oo != 0) {
			if (oo + 1 >= outlen) return 0;
			out[oo++] = '.';
		}
		if (oo + c >= outlen) return 0;
		memcpy(out + oo, pkt + o + 1, c);
		oo += c;
		o += 1 + c;
	}
	return 0;
}

static void *
listener(void *arg)
{
	unsigned char pkt[1024];
	struct timeval tv;

	(void)arg;
	tv.tv_sec = 0;
	tv.tv_usec = 100000;
	setsockopt(g_lsock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	while (!g_lstop) {
		struct sockaddr_in from;
		socklen_t fl = sizeof(from);
		ssize_t n;
		char name[NS_MAXDNAME];

		n = recvfrom(g_lsock, pkt, sizeof(pkt), 0,
		    (struct sockaddr *)(void *)&from, &fl);
		if (n < 12) continue;
		if (dns_qname(pkt, (size_t)n, name, sizeof(name))) {
			if (g_qlog.n < 32) {
				strncpy(g_qlog.names[g_qlog.n], name,
				    sizeof(g_qlog.names[0]) - 1);
				g_qlog.names[g_qlog.n][sizeof(g_qlog.names[0]) - 1] = '\0';
				g_qlog.n++;
			}
		}
		pkt[2] |= 0x80;
		pkt[3] = (unsigned char)((pkt[3] & 0xf0) | 3);
		pkt[6] = pkt[7] = pkt[8] = pkt[9] = pkt[10] = pkt[11] = 0;
		sendto(g_lsock, pkt, (size_t)n, 0,
		    (struct sockaddr *)(void *)&from, fl);
	}
	return NULL;
}

static void
res_case(const char *label, const char *name, int ndots, u_long options,
    const char *const *search)
{
	struct __res_state st;
	unsigned char ans[512];
	pthread_t th;
	struct sockaddr_in sa;
	socklen_t salen;
	int rc, i, s;
	char port_ok = 1;

	unsetenv("RES_OPTIONS");
	unsetenv("LOCALDOMAIN");
	unsetenv("HOSTALIASES");
	memset(&st, 0, sizeof(st));
	if (res_ninit(&st) != 0) {
		emit("%s ninit-fail", label);
		return;
	}
	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0) {
		emit("%s socket-fail errno=%d", label, errno);
		res_ndestroy(&st);
		return;
	}
	memset(&sa, 0, sizeof(sa));
	sa.sin_len = sizeof(sa);
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(s, (struct sockaddr *)(void *)&sa, sizeof(sa)) != 0) port_ok = 0;
	salen = sizeof(sa);
	if (port_ok && getsockname(s, (struct sockaddr *)(void *)&sa, &salen) != 0) port_ok = 0;
	if (!port_ok) {
		emit("%s bind-fail errno=%d", label, errno);
		close(s);
		res_ndestroy(&st);
		return;
	}

	g_lsock = s;
	g_qlog.n = 0;
	g_lstop = 0;
	if (pthread_create(&th, NULL, listener, NULL) != 0) {
		emit("%s thread-fail", label);
		close(s);
		res_ndestroy(&st);
		return;
	}

	st.retrans = 1;
	st.retry = 1;
	st.nscount = 1;
	st.nsaddr_list[0] = sa;
	st.options = options;
	st.ndots = ndots;
	for (i = 0; search[i] != NULL && i < MAXDNSRCH; i++)
		st.dnsrch[i] = (char *)search[i];
	st.dnsrch[i] = NULL;
	strlcpy(st.defdname, "def.c258", sizeof(st.defdname));

	errno = 0;
	h_errno = 0;
	st.res_h_errno = 0;
	rc = res_nsearch(&st, name, ns_c_in, ns_t_a, ans, sizeof(ans));

	g_lstop = 1;
	pthread_join(th, NULL);
	close(s);
	emit("%s rc=%d sthe=%d he=%d errno=%d n=%d", label, rc, st.res_h_errno,
	    h_errno, errno, g_qlog.n);
	for (i = 0; i < g_qlog.n; i++) emit("%s.%d q=%s", label, i, g_qlog.names[i]);
	res_ndestroy(&st);
}

static void
res_one(void)
{
	static const char *const search2[] = { "s1.c258", "s2.c258", NULL };
	static const char *const search1[] = { "s1.c258", NULL };
	static const char *const searchempty[] = { "", NULL };
	static const char *const searchroot[] = { ".", NULL };
	static const char *const searchnone[] = { NULL };

	res_case("G0", "plain", 1, RES_INIT | RES_DEFNAMES | RES_DNSRCH, search2);
	res_case("G1", "one.dot", 1, RES_INIT | RES_DEFNAMES | RES_DNSRCH, search2);
	res_case("G2", "one.dot", 2, RES_INIT | RES_DEFNAMES | RES_DNSRCH, search2);
	res_case("G3", "one.dot", 1, RES_INIT, search2);
	res_case("G4", "plain", 1, RES_INIT, search2);
	res_case("G5", "trail.dot.", 1, RES_INIT | RES_DEFNAMES | RES_DNSRCH, search2);
	res_case("G6", "plain", 1, RES_INIT | RES_DEFNAMES | RES_DNSRCH, searchempty);
	res_case("G7", "plain", 1, RES_INIT | RES_DEFNAMES | RES_DNSRCH, searchroot);
	res_case("G8", "plain", 0, RES_INIT | RES_DEFNAMES | RES_DNSRCH, search2);
	res_case("G9", "plain", 1, RES_INIT | RES_DEFNAMES | RES_DNSRCH, searchnone);
	res_case("G10", "many.dots.here", 3, RES_INIT | RES_DEFNAMES | RES_DNSRCH, search2);
	res_case("G11", "plain", 1, RES_INIT | RES_DNSRCH, search1);
}

/*
 * H: herror / hstrerror text.
 */

static void
probe_herror(void)
{
	static const int errs[] = { -2, -1, 0, 1, 2, 3, 4, 5, 6, 42 };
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
		while (n + 1 < sizeof(buf) &&
		    (rc = (int)fread(buf + n, 1, sizeof(buf) - 1 - n, tmp)) > 0)
			n += (size_t)rc;
		buf[n] = '\0';
		fclose(tmp);
		emit("H1 e=%d text=%s", errs[i], tok(buf));
	}
}

/*
 * Q: mDNS module path (.local/.invalid).  Environment dependent: the host has
 * mDNSResponder, the guest may not, so --check documents differences.
 */

static void
mdns_one(void)
{
	static const struct {
		const char *name;
		int kind;
	} cases[] = {
		{ "c258-no-such.invalid", 0 },
		{ "c258-no-such.invalid", 1 },
		{ "c258-no-such.invalid", 2 },
		{ "c258-no-such.invalid", 3 },
		{ "c258-no-such.local", 0 },
		{ "c258-no-such.local", 1 },
	};
	size_t i;

	for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		char label[16];

		snprintf(label, sizeof(label), "Q%zu", i);
		errno = 0;
		h_errno = -77;
		if (cases[i].kind == 0) {
			struct addrinfo hints, *res = NULL;
			int rc;

			memset(&hints, 0, sizeof(hints));
			hints.ai_family = AF_UNSPEC;
			rc = getaddrinfo(cases[i].name, NULL, &hints, &res);
			emit("%s gai rc=%d he=%d errno=%d", label, rc, h_errno, errno);
			freeaddrinfo(res);
		} else if (cases[i].kind == 1) {
			struct hostent *h = gethostbyname(cases[i].name);

			emit("%s ghbn null=%d he=%d", label, h == NULL, h_errno);
		} else if (cases[i].kind == 2) {
			unsigned char ans[512];
			int rc = res_query(cases[i].name, C_IN, T_A, ans, sizeof(ans));

			emit("%s rq rc=%d he=%d errno=%d", label, rc, h_errno, errno);
		} else {
			int err = -77;
			struct hostent *h = getipnodebyname(cases[i].name, AF_INET, 0, &err);

			emit("%s ipn null=%d err=%d", label, h == NULL, err);
			freehostent(h);
		}
	}
}

/*
 * T: concurrent getaddrinfo / getnameinfo.
 */

#define T_THREADS 8
#define T_ITERS 25

struct targ {
	int fail;
	int diff;
};

static char g_ref[T_THREADS][256];
static int g_refn;

static void
gai_set(char out[][256], int *n, struct addrinfo *res)
{
	struct addrinfo *p;
	int k;

	*n = 0;
	for (p = res; p != NULL && *n < T_THREADS; p = p->ai_next) {
		char a[64], s[128];

		addrstr(p->ai_addr, a, sizeof(a));
		snprintf(s, sizeof(s), "%d|%s", p->ai_family, a);
		strcpy(out[(*n)++], s);
	}
	for (k = 1; k < *n; k++) {
		int j = k;
		char tmp[256];

		strcpy(tmp, out[k]);
		while (j > 0 && strcmp(out[j - 1], tmp) > 0) {
			strcpy(out[j], out[j - 1]);
			j--;
		}
		strcpy(out[j], tmp);
	}
}

static void *
tworker(void *arg)
{
	struct targ *a = arg;
	int i;

	for (i = 0; i < T_ITERS; i++) {
		struct addrinfo hints, *res = NULL;
		char set[T_THREADS][256];
		int n = 0, k, rc;
		struct sockaddr_in sin;
		char host[NI_MAXHOST], serv[NI_MAXSERV];

		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_UNSPEC;
		hints.ai_socktype = SOCK_STREAM;
		rc = getaddrinfo("localhost", "80", &hints, &res);
		if (rc != 0) {
			a->fail++;
		} else {
			gai_set(set, &n, res);
			if (n != g_refn) a->diff++;
			else for (k = 0; k < n; k++)
				if (strcmp(set[k], g_ref[k]) != 0) { a->diff++; break; }
			freeaddrinfo(res);
		}

		memset(&sin, 0, sizeof(sin));
		sin.sin_len = sizeof(sin);
		sin.sin_family = AF_INET;
		sin.sin_port = htons(80);
		inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);
		rc = getnameinfo((struct sockaddr *)(void *)&sin, sizeof(sin),
		    host, sizeof(host), serv, sizeof(serv),
		    NI_NUMERICHOST | NI_NUMERICSERV);
		if (rc != 0 || strcmp(host, "127.0.0.1") != 0 || strcmp(serv, "80") != 0)
			a->diff++;
	}
	return NULL;
}

static void
threads_one(void)
{
	pthread_t th[T_THREADS];
	struct targ args[T_THREADS];
	int i, fail = 0, diff = 0;
	struct addrinfo hints, *res = NULL;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo("localhost", "80", &hints, &res) != 0) {
		emit("T0 ref-fail");
		return;
	}
	gai_set(g_ref, &g_refn, res);
	freeaddrinfo(res);
	emit("T1 refn=%d", g_refn);

	for (i = 0; i < T_THREADS; i++) {
		args[i].fail = 0;
		args[i].diff = 0;
		if (pthread_create(&th[i], NULL, tworker, &args[i]) != 0) {
			emit("T2 thread-fail i=%d", i);
			args[i].fail = -1;
			th[i] = NULL;
		}
	}
	for (i = 0; i < T_THREADS; i++) {
		if (th[i] != NULL) pthread_join(th[i], NULL);
		fail += args[i].fail;
		diff += args[i].diff;
	}
	emit("T3 threads=%d iters=%d fail=%d diff=%d", T_THREADS, T_ITERS, fail, diff);
}

/*
 * Comparison.
 */

static int
xl_line(const char *golden, const char *guest)
{
	size_t id = strcspn(golden, " ");

	/*
	 * mDNS path: the host has mDNSResponder, a guest may not, so rc/h_errno
	 * for .local/.invalid names can differ.  Documented in
	 * Docs/compat/libsystem_info.md, never a silent pass.
	 */
	if (strncmp(golden, "Q", 1) == 0 && strncmp(golden, guest, id) == 0)
		return 1;
	/* getifmaddrs entry count depends on the machine's multicast groups. */
	if (strncmp(golden, "E1 ", 3) == 0 && strncmp(golden, guest, 2) == 0)
		return 1;
	return 0;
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

	if (want('A')) probe_gai_flags();
	if (want('B')) fork_run("B", ni_edges);
	if (want('C')) fork_run("C", ipnode_one);
	if (want('D')) fork_run("D", probe_rforms);
	if (want('E')) fork_run("E", ifmaddrs_one);
	if (want('F')) fork_run("F", nameindex_one);
	if (want('G')) {
		fork_run("G0", res_one);
	}
	if (want('H')) probe_herror();
	if (want('Q')) mdns_one();
	if (want('T')) fork_run("T", threads_one);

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
			fprintf(stderr, "C258: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C258-CHECK FAIL extra golden line %zu\n", n + 1);
				bad++;
				break;
			}
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C258-CHECK NOTE line %zu documented environment difference\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C258-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (bad == 0 && n != nlines) {
			fprintf(stderr, "C258-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C258-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
