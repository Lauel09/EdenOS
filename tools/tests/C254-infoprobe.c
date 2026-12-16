/*
 * C254: libsystem_info breadth 13 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Successor of C250 (getaddrinfo/getnameinfo/dn_expand/herror/mDNS/hostent).
 * Slices, all bound to libsystem_info unless noted:
 *   I  getifaddrs/freeifaddrs: structural invariants, lo0 facts, AF_LINK
 *      entries, a second enumeration, free(NULL).
 *   J  if_nametoindex/if_indextoname/if_nameindex: round trips, errno for
 *      missing/empty/long names, index 0 and a huge index.
 *   K  netdb struct layouts (sizeof/offsetof) and the EAI_/AI_/NI_/IFF_/
 *      RES_/h_errno constant values.
 *   R  resolver state through the public BIND9 API (libresolv): res_init
 *      defaults and res_mkquery header/question bytes, no-recurse, the
 *      exact 255-byte encoded-name limit and one byte over.
 *   F  freeaddrinfo edges: after a normal result, NULL, after AI_CANONNAME,
 *      and getaddrinfo error paths that must not touch *res.
 *   G  gai_strerror text for every EAI class and unknown values.
 *   S  hostent/servent/protoent from the files: iterator invariants and
 *      well-known lookups.
 *   P  gethostbyname2 edges: numeric, v4/v6, empty, missing, bad family,
 *      over-long name.
 *
 * Every risky case runs in its own child process.  Lines are "ID key=value";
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
#include <ifaddrs.h>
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
		fprintf(stderr, "C254: out of memory\n");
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

static const char *
hexs(const unsigned char *p, size_t n)
{
	static char bufs[4][640];
	static int idx;
	char *b = bufs[idx++ & 3];
	size_t i;

	if (n > 300) n = 300;
	for (i = 0; i < n; i++) sprintf(b + 2 * i, "%02x", p[i]);
	b[2 * n] = '\0';
	return b;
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
 * I: getifaddrs.
 */

static void
ifaddrs_one(void)
{
	struct ifaddrs *ifa0 = NULL, *ifa2 = NULL, *ifa;
	int rc;
	int nullname = 0, nulladdr = 0, badlen = 0, badnet = 0;
	int badlink = 0, flagsplit = 0;
	int rc2, namesetsame = 0;
	int lo_up = 0, lo_loop = 0, lo_flags_ok = 1, lo_v6 = 0;
	int lo_alen4 = -1, lo_mlen4 = -1, lo_alen6 = -1, lo_mlen6 = -1;
	char lo_v4[64] = "-", lo_mask4[64] = "-";
	unsigned lo_flags0 = 0;
	int nlo = 0;

	rc = getifaddrs(&ifa0);
	emit("I0 rc=%d nonempty=%d", rc, ifa0 != NULL);
	if (rc != 0) {
		emit("I0 errno=%d", errno);
		return;
	}
	for (ifa = ifa0; ifa != NULL; ifa = ifa->ifa_next) {
		struct ifaddrs *q;

		if (ifa->ifa_name == NULL) { nullname++; continue; }
		if (strlen(ifa->ifa_name) >= IFNAMSIZ) badlen++;
		if (ifa->ifa_addr == NULL) { nulladdr++; continue; }
		if (ifa->ifa_addr->sa_len > sizeof(struct sockaddr_storage)) badlen++;
		if (ifa->ifa_netmask != NULL) {
			if (ifa->ifa_netmask->sa_family != ifa->ifa_addr->sa_family) badnet++;
			if (ifa->ifa_netmask->sa_len > sizeof(struct sockaddr_storage)) badlen++;
		}
		if (ifa->ifa_addr->sa_family == AF_LINK) {
			struct sockaddr_dl *dl = (struct sockaddr_dl *)ifa->ifa_addr;

			if (dl->sdl_family != AF_LINK ||
			    dl->sdl_nlen >= IFNAMSIZ ||
			    strncmp(dl->sdl_data, ifa->ifa_name, dl->sdl_nlen) != 0 ||
			    dl->sdl_len > sizeof(struct sockaddr_storage))
				badlink++;
		}
		for (q = ifa0; q != ifa; q = q->ifa_next) {
			if (q->ifa_name != NULL && strcmp(q->ifa_name, ifa->ifa_name) == 0) {
				if (q->ifa_flags != ifa->ifa_flags) flagsplit++;
				break;
			}
		}
		if (strcmp(ifa->ifa_name, "lo0") == 0) {
			char a[64], m[64];

			addrstr(ifa->ifa_addr, a, sizeof(a));
			addrstr(ifa->ifa_netmask, m, sizeof(m));
			if (nlo == 0) lo_flags0 = ifa->ifa_flags;
			if (ifa->ifa_flags != lo_flags0) lo_flags_ok = 0;
			if ((ifa->ifa_flags & IFF_UP) != 0) lo_up = 1;
			if ((ifa->ifa_flags & IFF_LOOPBACK) != 0) lo_loop = 1;
			if (ifa->ifa_addr->sa_family == AF_INET) {
				snprintf(lo_v4, sizeof(lo_v4), "%s", a);
				snprintf(lo_mask4, sizeof(lo_mask4), "%s", m);
				lo_alen4 = ifa->ifa_addr->sa_len;
				lo_mlen4 = ifa->ifa_netmask ? ifa->ifa_netmask->sa_len : -1;
			} else if (ifa->ifa_addr->sa_family == AF_INET6) {
				struct in6_addr any;

				if (inet_pton(AF_INET6, "::1", &any) == 1 &&
				    memcmp(&any, &((struct sockaddr_in6 *)ifa->ifa_addr)->sin6_addr,
				    sizeof(any)) == 0) {
					lo_v6 = 1;
					lo_alen6 = ifa->ifa_addr->sa_len;
					lo_mlen6 = ifa->ifa_netmask ? ifa->ifa_netmask->sa_len : -1;
				}
			}
			nlo++;
		}
	}
	emit("I2 nullname=%d nulladdr=%d badlen=%d badnet=%d badlink=%d flagsplit=%d union-same=%d",
	    nullname, nulladdr, badlen, badnet, badlink, flagsplit,
	    offsetof(struct ifaddrs, ifa_broadaddr) == offsetof(struct ifaddrs, ifa_dstaddr));
	if (nlo == 0) {
		emit("I1 lo0 absent");
	} else {
		emit("I1 lo0 v4=%s mask4=%s", lo_v4, lo_mask4);
		emit("I1 lo0 v6loopback=%d", lo_v6);
		emit("I1 lo0 up=%d loopback=%d flags-consistent=%d", lo_up, lo_loop, lo_flags_ok);
		emit("I1 lo0 alen4=%d mlen4=%d alen6=%d mlen6=%d",
		    lo_alen4, lo_mlen4, lo_alen6, lo_mlen6);
	}

	rc2 = getifaddrs(&ifa2);
	if (rc2 == 0 && ifa2 != NULL) {
		char *s1[256], *s2[256];
		int n1 = 0, n2 = 0, k;
		int same = 1;

		for (ifa = ifa0; ifa != NULL && n1 < 256; ifa = ifa->ifa_next) {
			char a[64], s[256];

			addrstr(ifa->ifa_addr, a, sizeof(a));
			snprintf(s, sizeof(s), "%s|%d|%s", tok(ifa->ifa_name),
			    ifa->ifa_addr ? ifa->ifa_addr->sa_family : -1, a);
			s1[n1++] = strdup(s);
		}
		for (ifa = ifa2; ifa != NULL && n2 < 256; ifa = ifa->ifa_next) {
			char a[64], s[256];

			addrstr(ifa->ifa_addr, a, sizeof(a));
			snprintf(s, sizeof(s), "%s|%d|%s", tok(ifa->ifa_name),
			    ifa->ifa_addr ? ifa->ifa_addr->sa_family : -1, a);
			s2[n2++] = strdup(s);
		}
		qsort(s1, n1, sizeof(s1[0]), cmpstr);
		qsort(s2, n2, sizeof(s2[0]), cmpstr);
		if (n1 != n2) same = 0;
		else for (k = 0; k < n1; k++) if (strcmp(s1[k], s2[k]) != 0) same = 0;
		for (k = 0; k < n1; k++) free(s1[k]);
		for (k = 0; k < n2; k++) free(s2[k]);
		namesetsame = same;
	}
	emit("I3 second=%d same=%d", rc2, namesetsame);
	freeifaddrs(ifa2);
	freeifaddrs(ifa0);
	freeifaddrs(NULL);
	emit("I4 freed=ok");
}

/*
 * J: if_nametoindex / if_indextoname / if_nameindex.
 */

static void
ifindex_one(void)
{
	unsigned idx, z;
	char buf[IF_NAMESIZE + 8];
	char *r;
	struct if_nameindex *ni;

	idx = if_nametoindex("lo0");
	r = if_indextoname(idx, buf);
	emit("J0 lo0 index-nonzero=%d roundtrip=%d", idx != 0, r != NULL && strcmp(r, "lo0") == 0);
	errno = 0;
	z = if_nametoindex("nosuchif0");
	emit("J1 missing=%u errno=%d", z, errno);
	errno = 0;
	z = if_nametoindex("");
	emit("J2 empty=%u errno=%d", z, errno);
	errno = 0;
	z = if_nametoindex("1234567890123456");
	emit("J3 long16=%u errno=%d", z, errno);
	errno = 0;
	z = if_nametoindex("12345678901234567");
	emit("J4 long17=%u errno=%d", z, errno);
	errno = 0;
	r = if_indextoname(0, buf);
	emit("J5 idx0=%s errno=%d", r ? tok(r) : "-", errno);
	errno = 0;
	r = if_indextoname(1000000, buf);
	emit("J6 big=%s errno=%d", r ? tok(r) : "-", errno);
	ni = if_nameindex();
	emit("J7 nonnull=%d", ni != NULL);
	if (ni != NULL) {
		struct if_nameindex *p;
		int count = 0, rt = 1, seenlo = 0, term = 0;

		for (p = ni; count < 1000; p++) {
			char b2[IF_NAMESIZE + 8];
			char *back;

			if (p->if_index == 0 && p->if_name == NULL) { term = 1; break; }
			count++;
			if (p->if_index == 0 || p->if_name == NULL) { rt = 0; continue; }
			back = if_indextoname(p->if_index, b2);
			if (back == NULL || strcmp(back, p->if_name) != 0) rt = 0;
			if (if_nametoindex(p->if_name) != p->if_index) rt = 0;
			if (strcmp(p->if_name, "lo0") == 0) seenlo = 1;
		}
		emit("J8 count-nonzero=%d roundtrip=%d lo0=%d terminated=%d",
		    count > 0, rt, seenlo, term);
		if_freenameindex(ni);
		emit("J9 freed=ok");
	}
}

/*
 * K: netdb layouts and constants.
 */

#define KOFF(t, f) emit("K off.%s.%s=%zu", #t, #f, offsetof(t, f))
#define KSZ(t) emit("K sz.%s=%zu", #t, sizeof(t))
#define KVAL(e) emit("K val.%s=%ld", #e, (long)(e))

static void
layout_one(void)
{
	KSZ(struct hostent); KSZ(struct servent); KSZ(struct protoent);
	KSZ(struct netent); KSZ(struct addrinfo); KSZ(struct ifaddrs);
	KSZ(struct sockaddr); KSZ(struct sockaddr_in); KSZ(struct sockaddr_in6);
	KSZ(struct sockaddr_dl); KSZ(struct if_nameindex);
	KOFF(struct hostent, h_name); KOFF(struct hostent, h_aliases);
	KOFF(struct hostent, h_addrtype); KOFF(struct hostent, h_length);
	KOFF(struct hostent, h_addr_list);
	KOFF(struct servent, s_name); KOFF(struct servent, s_aliases);
	KOFF(struct servent, s_port); KOFF(struct servent, s_proto);
	KOFF(struct protoent, p_name); KOFF(struct protoent, p_aliases);
	KOFF(struct protoent, p_proto);
	KOFF(struct netent, n_name); KOFF(struct netent, n_aliases);
	KOFF(struct netent, n_addrtype); KOFF(struct netent, n_net);
	KOFF(struct addrinfo, ai_flags); KOFF(struct addrinfo, ai_family);
	KOFF(struct addrinfo, ai_socktype); KOFF(struct addrinfo, ai_protocol);
	KOFF(struct addrinfo, ai_addrlen); KOFF(struct addrinfo, ai_canonname);
	KOFF(struct addrinfo, ai_addr); KOFF(struct addrinfo, ai_next);
	KOFF(struct ifaddrs, ifa_next); KOFF(struct ifaddrs, ifa_name);
	KOFF(struct ifaddrs, ifa_flags); KOFF(struct ifaddrs, ifa_addr);
	KOFF(struct ifaddrs, ifa_netmask); KOFF(struct ifaddrs, ifa_dstaddr);
	KOFF(struct ifaddrs, ifa_broadaddr); KOFF(struct ifaddrs, ifa_data);
	KOFF(struct sockaddr, sa_len); KOFF(struct sockaddr, sa_family);
	KOFF(struct sockaddr_in, sin_len); KOFF(struct sockaddr_in, sin_family);
	KOFF(struct sockaddr_in, sin_port); KOFF(struct sockaddr_in, sin_addr);
	KOFF(struct sockaddr_in, sin_zero);
	KOFF(struct sockaddr_in6, sin6_len); KOFF(struct sockaddr_in6, sin6_family);
	KOFF(struct sockaddr_in6, sin6_port); KOFF(struct sockaddr_in6, sin6_flowinfo);
	KOFF(struct sockaddr_in6, sin6_addr); KOFF(struct sockaddr_in6, sin6_scope_id);
	KOFF(struct sockaddr_dl, sdl_len); KOFF(struct sockaddr_dl, sdl_family);
	KOFF(struct sockaddr_dl, sdl_index); KOFF(struct sockaddr_dl, sdl_type);
	KOFF(struct sockaddr_dl, sdl_nlen); KOFF(struct sockaddr_dl, sdl_alen);
	KOFF(struct sockaddr_dl, sdl_slen); KOFF(struct sockaddr_dl, sdl_data);
	KOFF(struct if_nameindex, if_index); KOFF(struct if_nameindex, if_name);

	KVAL(IFNAMSIZ);
	KVAL(EAI_AGAIN); KVAL(EAI_BADFLAGS); KVAL(EAI_FAIL); KVAL(EAI_FAMILY);
	KVAL(EAI_MEMORY); KVAL(EAI_NONAME); KVAL(EAI_SERVICE); KVAL(EAI_SOCKTYPE);
	KVAL(EAI_SYSTEM); KVAL(EAI_OVERFLOW);
#ifdef EAI_ADDRFAMILY
	KVAL(EAI_ADDRFAMILY);
#endif
#ifdef EAI_NODATA
	KVAL(EAI_NODATA);
#endif
#ifdef EAI_BADHINTS
	KVAL(EAI_BADHINTS);
#endif
#ifdef EAI_PROTOCOL
	KVAL(EAI_PROTOCOL);
#endif
	KVAL(HOST_NOT_FOUND); KVAL(TRY_AGAIN); KVAL(NO_RECOVERY); KVAL(NO_DATA);
	KVAL(NO_ADDRESS); KVAL(NETDB_INTERNAL); KVAL(NETDB_SUCCESS);
	KVAL(AI_PASSIVE); KVAL(AI_CANONNAME); KVAL(AI_NUMERICHOST);
	KVAL(AI_V4MAPPED); KVAL(AI_ALL); KVAL(AI_ADDRCONFIG); KVAL(AI_NUMERICSERV);
#ifdef AI_MASK
	KVAL(AI_MASK);
#endif
	KVAL(NI_NOFQDN); KVAL(NI_NUMERICHOST); KVAL(NI_NAMEREQD);
	KVAL(NI_NUMERICSERV); KVAL(NI_DGRAM); KVAL(NI_MAXHOST); KVAL(NI_MAXSERV);
#ifdef NI_WITHSCOPEID
	KVAL(NI_WITHSCOPEID);
#endif
	KVAL(IFF_UP); KVAL(IFF_BROADCAST); KVAL(IFF_DEBUG); KVAL(IFF_LOOPBACK);
	KVAL(IFF_POINTOPOINT); KVAL(IFF_NOTRAILERS); KVAL(IFF_RUNNING);
	KVAL(IFF_NOARP); KVAL(IFF_PROMISC); KVAL(IFF_ALLMULTI); KVAL(IFF_OACTIVE);
	KVAL(IFF_SIMPLEX); KVAL(IFF_LINK0); KVAL(IFF_LINK1); KVAL(IFF_LINK2);
	KVAL(IFF_MULTICAST);
	KVAL(RES_INIT); KVAL(RES_DEBUG); KVAL(RES_USEVC); KVAL(RES_PRIMARY);
	KVAL(RES_RECURSE); KVAL(RES_DEFNAMES); KVAL(RES_DNSRCH);
#ifdef RES_NO_NIBBLE2
	KVAL(RES_NO_NIBBLE2);
#endif
	KVAL(RES_INSECURE1); KVAL(RES_INSECURE2); KVAL(RES_TIMEOUT);
	KVAL(RES_DFLRETRY); KVAL(RES_MAXNDOTS); KVAL(RES_MAXRETRANS);
	KVAL(RES_MAXRETRY);
#ifdef RES_OFFRETRANS
	KVAL(RES_OFFRETRANS);
#endif
}

/*
 * R: resolver state and query construction (public BIND9 API, libresolv).
 */

static void
mkdotted(char *out, const int *lens, int n)
{
	int i, j, o = 0;

	for (i = 0; i < n; i++) {
		if (i) out[o++] = '.';
		for (j = 0; j < lens[i]; j++) out[o++] = (char)('a' + i);
	}
	out[o] = '\0';
}

static void
res_one(void)
{
	struct __res_state save = _res;
	unsigned char q[512];
	int n;

	res_init();
	emit("R0 init-bit=%d", (_res.options & RES_INIT) != 0);

	_res.options = RES_INIT | RES_RECURSE;
	memset(q, 0, sizeof(q));
	n = res_mkquery(ns_o_query, "example.com", ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
	if (n >= (int)sizeof(HEADER)) {
		q[0] = q[1] = 0;
		emit("R2 rc=%d hdr=%s", n, hexs(q, sizeof(HEADER)));
		emit("R2q q=%s", hexs(q + sizeof(HEADER), (size_t)(n - (int)sizeof(HEADER))));
	} else {
		emit("R2 rc=%d errno=%d h_errno=%d", n, errno, h_errno);
	}
	_res.options = RES_INIT;
	memset(q, 0, sizeof(q));
	n = res_mkquery(ns_o_query, "example.com", ns_c_in, ns_t_ptr, NULL, 0, NULL, q, sizeof(q));
	if (n >= (int)sizeof(HEADER)) {
		q[0] = q[1] = 0;
		emit("R3 rc=%d hdr=%s", n, hexs(q, sizeof(HEADER)));
	} else {
		emit("R3 rc=%d errno=%d h_errno=%d", n, errno, h_errno);
	}

	{
		static const int l254[4] = { 63, 63, 63, 60 };
		static const int l255[4] = { 63, 63, 63, 61 };
		static const int l256[4] = { 63, 63, 63, 62 };
		static const int l64[1] = { 64 };
		char name[260];
		int rc;

		mkdotted(name, l254, 4);
		errno = 0;
		rc = res_mkquery(ns_o_query, name, ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		emit("R4 enc254 rc=%d errno=%d h_errno=%d", rc, errno, h_errno);
		mkdotted(name, l255, 4);
		errno = 0;
		rc = res_mkquery(ns_o_query, name, ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		emit("R5 enc255 rc=%d errno=%d h_errno=%d", rc, errno, h_errno);
		mkdotted(name, l256, 4);
		errno = 0;
		rc = res_mkquery(ns_o_query, name, ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		emit("R6 enc256 rc=%d errno=%d h_errno=%d", rc, errno, h_errno);
		mkdotted(name, l64, 1);
		errno = 0;
		rc = res_mkquery(ns_o_query, name, ns_c_in, ns_t_a, NULL, 0, NULL, q, sizeof(q));
		emit("R7 label64 rc=%d errno=%d h_errno=%d", rc, errno, h_errno);
	}

	_res = save;
}

/*
 * F: freeaddrinfo edges.
 */

static void
freeaddr_one(void)
{
	struct addrinfo *ai = NULL, *ai2 = NULL, *p;
	struct addrinfo hints;
	int rc, cnt = 0, cnt2 = 0;
	char a0[64] = "-", a1[64] = "-";

	rc = getaddrinfo("127.0.0.1", "80", NULL, &ai);
	for (p = ai; p != NULL; p = p->ai_next) cnt++;
	if (ai != NULL) addrstr(ai->ai_addr, a0, sizeof(a0));
	emit("F0 rc=%d count=%d first=%s", rc, cnt, a0);
	freeaddrinfo(ai);
	emit("F0.freed=ok");
	rc = getaddrinfo("127.0.0.1", "80", NULL, &ai2);
	for (p = ai2; p != NULL; p = p->ai_next) cnt2++;
	if (ai2 != NULL) addrstr(ai2->ai_addr, a1, sizeof(a1));
	emit("F0.again rc=%d same=%d", rc,
	    cnt == cnt2 && strcmp(a0, a1) == 0);
	freeaddrinfo(ai2);
	freeaddrinfo(NULL);
	emit("F1 null=ok");
	memset(&hints, 0, sizeof(hints));
	hints.ai_flags = AI_CANONNAME;
	hints.ai_socktype = SOCK_STREAM;
	ai = NULL;
	rc = getaddrinfo("localhost", NULL, &hints, &ai);
	emit("F2 rc=%d canon=%s", rc, ai != NULL ? tok(ai->ai_canonname) : "-");
	freeaddrinfo(ai);
	emit("F2.freed=ok");
	ai = (struct addrinfo *)(void *)0x1;
	rc = getaddrinfo("nonexistent.invalid", NULL, NULL, &ai);
	emit("F3 rc=%d", rc);
	emit("F3 untouched=%d", ai == (struct addrinfo *)(void *)0x1);
}

/*
 * G: gai_strerror text.
 */

static void
gaierr_one(void)
{
	static const int vals[] = {
		EAI_AGAIN, EAI_BADFLAGS, EAI_FAIL, EAI_FAMILY, EAI_MEMORY,
		EAI_NONAME, EAI_SERVICE, EAI_SOCKTYPE, EAI_SYSTEM, EAI_OVERFLOW,
#ifdef EAI_ADDRFAMILY
		EAI_ADDRFAMILY,
#endif
#ifdef EAI_NODATA
		EAI_NODATA,
#endif
		0, -1, 9999,
	};
	size_t i;

	for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++)
		emit("G%d text=%s", vals[i], tok(gai_strerror(vals[i])));
}

/*
 * S: hostent/servent/protoent from the files.
 */

static void
serv_one(void)
{
	struct servent *s;
	int count = 0, valid = 1, capped = 0;

	s = getservbyname("ssh", "tcp");
	emit("S0 ssh-tcp name=%s port=%d proto=%s",
	    s ? tok(s->s_name) : "-", s ? ntohs((uint16_t)s->s_port) : -1,
	    s ? tok(s->s_proto) : "-");
	s = getservbyname("http", "tcp");
	emit("S1 http-tcp name=%s port=%d", s ? tok(s->s_name) : "-",
	    s ? ntohs((uint16_t)s->s_port) : -1);
	s = getservbyport(htons(22), "tcp");
	emit("S2 port22-tcp name=%s", s ? tok(s->s_name) : "-");
	s = getservbyport(htons(22), "udp");
	emit("S3 port22-udp name=%s", s ? tok(s->s_name) : "-");
	s = getservbyname("ssh", "udp");
	emit("S4 ssh-udp name=%s", s ? tok(s->s_name) : "-");
	s = getservbyname("nosuchservice", "tcp");
	emit("S5 nosuch null=%d", s == NULL);
	setservent(0);
	while ((s = getservent()) != NULL) {
		int i;
		if (count >= 20000) { capped = 1; break; }
		count++;
		if (s->s_name == NULL || s->s_name[0] == '\0') valid = 0;
		if (s->s_proto == NULL || s->s_proto[0] == '\0') valid = 0;
		if (s->s_aliases == NULL) valid = 0;
		else for (i = 0; s->s_aliases[i] != NULL && i < 64; i++)
			if (s->s_aliases[i][0] == '\0') valid = 0;
	}
	endservent();
	emit("S6 iter valid=%d capped=%d", valid, capped);
	setservent(1);
	s = getservent();
	endservent();
	emit("S7 stayopen first-nonnull=%d", s != NULL);
}

static void
proto_one(void)
{
	struct protoent *p;
	int count = 0, valid = 1, capped = 0;

	p = getprotobyname("tcp");
	emit("S10 tcp name=%s proto=%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	p = getprotobyname("udp");
	emit("S11 udp name=%s proto=%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	p = getprotobyname("icmp");
	emit("S12 icmp name=%s proto=%d", p ? tok(p->p_name) : "-", p ? p->p_proto : -1);
	p = getprotobynumber(6);
	emit("S13 num6 name=%s", p ? tok(p->p_name) : "-");
	p = getprotobynumber(999);
	emit("S14 num999 null=%d", p == NULL);
	setprotoent(0);
	while ((p = getprotoent()) != NULL) {
		int i;
		if (count >= 5000) { capped = 1; break; }
		count++;
		if (p->p_name == NULL || p->p_name[0] == '\0') valid = 0;
		if (p->p_aliases == NULL) valid = 0;
		else for (i = 0; p->p_aliases[i] != NULL && i < 32; i++)
			if (p->p_aliases[i][0] == '\0') valid = 0;
	}
	endprotoent();
	emit("S15 iter valid=%d capped=%d", valid, capped);
}

static void
hostent_iter_one(void)
{
	struct hostent *h;
	int count = 0, valid = 1, capped = 0;
	char *ents[32];
	int n = 0, k;

	sethostent(0);
	while ((h = gethostent()) != NULL) {
		int i;
		if (count >= 5000) { capped = 1; break; }
		count++;
		if (h->h_name == NULL || h->h_name[0] == '\0') valid = 0;
		if (h->h_addr_list == NULL) { valid = 0; continue; }
		if (h->h_addrtype == AF_INET && h->h_length != 4) valid = 0;
		else if (h->h_addrtype == AF_INET6 && h->h_length != 16) valid = 0;
		else if (h->h_addrtype != AF_INET && h->h_addrtype != AF_INET6) valid = 0;
		for (i = 0; h->h_addr_list[i] != NULL && i < 32; i++) {}
		if (i == 0) valid = 0;
	}
	endhostent();
	emit("S20 iter valid=%d capped=%d", valid, capped);
	h = gethostbyname("localhost");
	emit("S21 localhost name=%s family=%d len=%d",
	    h ? tok(h->h_name) : "-", h ? h->h_addrtype : -1, h ? h->h_length : -1);
	if (h != NULL && h->h_addr_list != NULL) {
		for (k = 0; h->h_addr_list[k] != NULL && n < 32; k++) {
			char a[INET6_ADDRSTRLEN];

			inet_ntop(h->h_addrtype, h->h_addr_list[k], a, sizeof(a));
			ents[n++] = strdup(a);
		}
		qsort(ents, n, sizeof(ents[0]), cmpstr);
		for (k = 0; k < n; k++) {
			emit("S21.%d addr=%s", k, ents[k]);
			free(ents[k]);
		}
	}
}

/*
 * P: gethostbyname2 edges.
 */

static const struct h2_case {
	const char *name;
	int family;
} h2_cases[] = {
	{ "localhost", AF_INET },
	{ "localhost", AF_INET6 },
	{ "127.0.0.1", AF_INET },
	{ "::1", AF_INET6 },
	{ "", AF_INET },
	{ "nonexistent.invalid", AF_INET },
	{ "localhost", AF_UNIX },
	{ "localhost", AF_LINK },
	{ "localhost", 0 },
	{ "broadcasthost", AF_INET },
	{ "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", AF_INET },
};
static size_t g_h2;

static void
h2_one(void)
{
	const struct h2_case *c = &h2_cases[g_h2];
	struct hostent *h;
	char *ents[32];
	int n = 0, k;

	h_errno = -77;
	errno = 0;
	h = gethostbyname2(c->name, c->family);
	emit("P%zu name=%s fam=%d he=%d errno=%d null=%d", g_h2, tok(c->name),
	    c->family, h_errno, errno, h == NULL);
	if (h == NULL) return;
	emit("P%zu.0 canon=%s type=%d len=%d", g_h2, tok(h->h_name),
	    h->h_addrtype, h->h_length);
	if (h->h_addr_list != NULL) {
		for (k = 0; h->h_addr_list[k] != NULL && n < 32; k++) {
			char a[INET6_ADDRSTRLEN];

			inet_ntop(h->h_addrtype, h->h_addr_list[k], a, sizeof(a));
			ents[n++] = strdup(a);
		}
		qsort(ents, n, sizeof(ents[0]), cmpstr);
		for (k = 0; k < n; k++) {
			emit("P%zu.%d addr=%s", g_h2, k + 1, ents[k]);
			free(ents[k]);
		}
	}
}

static void
probe_h2(void)
{
	size_t i;

	for (i = 0; i < sizeof(h2_cases) / sizeof(h2_cases[0]); i++) {
		char label[16];

		g_h2 = i;
		snprintf(label, sizeof(label), "P%zu", i);
		fork_run(label, h2_one);
	}
}

/*
 * Comparison.
 */

static int
xl_line(const char *golden, const char *guest)
{
	size_t id = strcspn(golden, " ");

	/* No mDNSResponder in the guest: h_errno for .invalid differs. */
	if (strncmp(golden, "P", 1) == 0 && strstr(golden, "name=nonexistent.invalid") != NULL &&
	    strstr(golden, " he=") != NULL && strstr(guest, " he=") != NULL &&
	    strncmp(golden, guest, id) == 0)
		return 1;
	/* Same for the getaddrinfo error code; the *res contract is F3. */
	if (strncmp(golden, "F3 rc=", 6) == 0 && strncmp(golden, guest, 4) == 0)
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

	if (want('I')) fork_run("I", ifaddrs_one);
	if (want('J')) fork_run("J", ifindex_one);
	if (want('K')) layout_one();
	if (want('R')) res_one();
	if (want('F')) freeaddr_one();
	if (want('G')) gaierr_one();
	if (want('S')) {
		fork_run("S", serv_one);
		fork_run("S", proto_one);
		fork_run("S", hostent_iter_one);
	}
	if (want('P')) probe_h2();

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
			fprintf(stderr, "C254: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);

			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) {
				fprintf(stderr, "C254-CHECK FAIL extra golden line %zu\n", n + 1);
				bad++;
				break;
			}
			if (strcmp(line, lines[n]) != 0) {
				if (xl_line(line, lines[n])) {
					xl++;
					fprintf(stderr, "C254-CHECK NOTE line %zu documented environment difference\n  golden: %s\n  guest:  %s\n",
					    n + 1, line, lines[n]);
				} else {
					if (bad < 20)
						fprintf(stderr, "C254-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
						    n + 1, line, lines[n]);
					bad++;
				}
			}
			n++;
		}
		free(line);
		fclose(f);
		if (bad == 0 && n != nlines) {
			fprintf(stderr, "C254-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C254-CHECK PASS %zu notes=%d\n", n, xl);
	}
	return 0;
}
