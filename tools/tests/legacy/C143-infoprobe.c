/*
 * C143: libsystem_info breadth 6 parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Slices chosen from the host CLI importer ranking (out/C143/rank.txt):
 * getpwnam/getpwuid/getgrnam/getgrgid are the four most imported
 * libsystem_info symbols, getaddrinfo/getnameinfo next.  Pins data-independent
 * identity semantics (enumeration self-consistency, set/end/rewind, _r edge
 * returns, user_from_uid/group_from_gid), a numeric-only getaddrinfo /
 * getnameinfo edge matrix and interface-relation facts.  No DNS, no live-id
 * database values, no machine counts.
 *
 * Each line is "ID key=value ..."; --check compares them byte for byte with
 * the host golden.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/if_dl.h>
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
		fprintf(stderr, "C143: out of memory\n");
		exit(2);
	}
	if (nlines == alines) {
		alines = alines ? alines * 2 : 128;
		lines = realloc(lines, alines * sizeof(*lines));
		if (lines == NULL) exit(2);
	}
	lines[nlines++] = s;
}

/* Printable, one-token rendering of arbitrary bytes.  Ring of buffers so
 * several calls can appear in one emit() argument list. */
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

/*
 * Identity: enumeration, rewind and _r edges.
 */

#define MAXSEEN 8192

static int
seen_add(char **seen, int *nseen, const char *s)
{
	int i;

	for (i = 0; i < *nseen; i++) if (strcmp(seen[i], s) == 0) return 1;
	if (*nseen < MAXSEEN) seen[(*nseen)++] = strdup(s);
	return 0;
}

static int
seen_add_id(unsigned *seen, int *nseen, unsigned id)
{
	int i;

	for (i = 0; i < *nseen; i++) if (seen[i] == id) return 1;
	if (*nseen < MAXSEEN) seen[(*nseen)++] = id;
	return 0;
}

static void
probe_passwd(void)
{
	struct passwd *pw, *q;
	static char *seen_name[MAXSEEN];
	static unsigned seen_uid[MAXSEEN];
	int nname = 0, nuid = 0, bad_name = 0, bad_uid = 0, n = 0;
	char cname[256];
	uid_t cuid, cgid;
	char buf[4096];
	struct passwd rpw;
	struct passwd *res;
	char rootname[256];
	int rc;

	{
		struct passwd *r0 = getpwuid(0);
		snprintf(rootname, sizeof(rootname), "%s", r0 ? r0->pw_name : "root");
	}

	{
		char n1[256], n2[256];
		uid_t u1, u2;
		int f1, f2;

		setpwent();
		pw = getpwent();
		f1 = pw != NULL;
		snprintf(n1, sizeof(n1), "%s", f1 ? pw->pw_name : "");
		u1 = f1 ? pw->pw_uid : 0;
		setpwent();
		q = getpwent();
		f2 = q != NULL;
		snprintf(n2, sizeof(n2), "%s", f2 ? q->pw_name : "");
		u2 = f2 ? q->pw_uid : 0;
		emit("P1 setpwent_restart found_eq=%d name_eq=%d uid_eq=%d",
		    f1 == f2, f1 == f2 && strcmp(n1, n2) == 0, f1 == f2 && u1 == u2);
		endpwent();
		pw = getpwent();
		f1 = pw != NULL;
		snprintf(n1, sizeof(n1), "%s", f1 ? pw->pw_name : "");
		u1 = f1 ? pw->pw_uid : 0;
		endpwent();
		q = getpwent();
		f2 = q != NULL;
		snprintf(n2, sizeof(n2), "%s", f2 ? q->pw_name : "");
		u2 = f2 ? q->pw_uid : 0;
		emit("P1 endpwent_restart found_eq=%d name_eq=%d uid_eq=%d",
		    f1 == f2, f1 == f2 && strcmp(n1, n2) == 0, f1 == f2 && u1 == u2);
	}

	setpwent();
	while ((pw = getpwent()) != NULL) {
		n++;
		snprintf(cname, sizeof(cname), "%s", pw->pw_name);
		cuid = pw->pw_uid;
		cgid = pw->pw_gid;
		if (!seen_add(seen_name, &nname, cname)) {
			q = getpwnam(cname);
			if (q == NULL || q->pw_uid != cuid || q->pw_gid != cgid) bad_name++;
		}
		if (!seen_add_id(seen_uid, &nuid, (unsigned)cuid)) {
			q = getpwuid(cuid);
			if (q == NULL || strcmp(q->pw_name, cname) != 0) bad_uid++;
		}
	}
	emit("P2 pw_enum records_nonzero=%d name_mismatch=%d uid_mismatch=%d",
	    n > 0, bad_name, bad_uid);
	emit("P2 pw_enum exhausted_null=%d", getpwent() == NULL);
	endpwent();

	pw = getpwnam("root");
	emit("P3 pwnam_root found=%d uid=%d gid=%d home_abs=%d shell_nonempty=%d",
	    pw != NULL, pw ? (int)pw->pw_uid : -1, pw ? (int)pw->pw_gid : -1,
	    pw && pw->pw_dir && pw->pw_dir[0] == '/',
	    pw && pw->pw_shell && pw->pw_shell[0] != '\0');

	errno = 0;
	pw = getpwnam("");
	emit("P4 pwnam_empty null=%d errno=%d", pw == NULL, errno);
	errno = 0;
	pw = getpwnam("no-such-user-C143");
	emit("P4 pwnam_missing null=%d errno=%d", pw == NULL, errno);
	{
		uid_t au = 4000000000u;
		while (getpwuid(au) != NULL && au > 0) au--;
		errno = 0;
		pw = getpwuid(au);
		emit("P4 pwuid_absent null=%d errno=%d", pw == NULL, errno);
	}

	memset(&rpw, 0, sizeof(rpw));
	res = (struct passwd *)&rpw;
	errno = 0;
	rc = getpwnam_r(rootname, &rpw, buf, 0, &res);
	emit("P5 pwnam_r size0 rc=%d resnull=%d", rc, res == NULL);
	res = (struct passwd *)&rpw;
	errno = 0;
	rc = getpwnam_r(rootname, &rpw, buf, 1, &res);
	emit("P5 pwnam_r size1 rc=%d resnull=%d", rc, res == NULL);
	res = NULL;
	errno = 0;
	rc = getpwnam_r(rootname, &rpw, buf, sizeof(buf), &res);
	emit("P5 pwnam_r size4096 rc=%d reseq=%d name_root=%d",
	    rc, res == &rpw, res && strcmp(res->pw_name, rootname) == 0);
	res = (struct passwd *)&rpw;
	errno = 123;
	rc = getpwnam_r("no-such-user-C143", &rpw, buf, sizeof(buf), &res);
	emit("P5 pwnam_r missing rc=%d resnull=%d errno=%d", rc, res == NULL, errno);
	res = (struct passwd *)&rpw;
	errno = 0;
	rc = getpwuid_r(0, &rpw, buf, 0, &res);
	emit("P5 pwuid_r size0 rc=%d resnull=%d", rc, res == NULL);
	res = NULL;
	rc = getpwuid_r(0, &rpw, buf, sizeof(buf), &res);
	emit("P5 pwuid_r size4096 rc=%d reseq=%d uid=%d",
	    rc, res == &rpw, res ? (int)res->pw_uid : -1);

	endpwent();
	emit("P7 passent_before=%d", setpassent(0));
	setpwent();
	(void)getpwent();
	emit("P7 passent_after=%d", setpassent(0));
	endpwent();

	{
		struct passwd *rp = getpwuid(0);
		char rn[256];
		char *u;
		snprintf(rn, sizeof(rn), "%s", rp ? rp->pw_name : "");
		u = user_from_uid(0, 0);
		emit("P8 user_from_uid0 eq_pwuid=%d", u && strcmp(u, rn) == 0);
		{
			uid_t au = 4000000000u;
			while (getpwuid(au) != NULL && au > 0) au--;
			u = user_from_uid(au, 0);
			emit("P8 user_from_uid_absent numeric_roundtrip=%d",
			    u != NULL && strtoul(u, NULL, 10) == (unsigned long)au &&
			    u[strspn(u, "0123456789")] == '\0');
			u = user_from_uid(au, 1);
			emit("P8 user_from_uid_absent_nouser null=%d", u == NULL);
		}
	}
}

static void
probe_group(void)
{
	struct group *gr, *q;
	static char *seen_name[MAXSEEN];
	static unsigned seen_gid[MAXSEEN];
	int nname = 0, ngid = 0, bad_name = 0, bad_gid = 0, bad_mem = 0, n = 0;
	char cname[256];
	gid_t cgid;
	char *mem[64];
	int nmem = 0, i;
	char buf[4096];
	struct group rgr;
	struct group *res;
	char gr0name[256];
	int rc;

	{
		struct group *g0 = getgrgid(0);
		snprintf(gr0name, sizeof(gr0name), "%s", g0 ? g0->gr_name : "wheel");
	}

	{
		char n1[256], n2[256];
		gid_t g1, g2;
		int f1, f2;

		setgrent();
		gr = getgrent();
		f1 = gr != NULL;
		snprintf(n1, sizeof(n1), "%s", f1 ? gr->gr_name : "");
		g1 = f1 ? gr->gr_gid : 0;
		setgrent();
		q = getgrent();
		f2 = q != NULL;
		snprintf(n2, sizeof(n2), "%s", f2 ? q->gr_name : "");
		g2 = f2 ? q->gr_gid : 0;
		emit("G1 setgrent_restart found_eq=%d name_eq=%d gid_eq=%d",
		    f1 == f2, f1 == f2 && strcmp(n1, n2) == 0, f1 == f2 && g1 == g2);
		endgrent();
		gr = getgrent();
		f1 = gr != NULL;
		snprintf(n1, sizeof(n1), "%s", f1 ? gr->gr_name : "");
		g1 = f1 ? gr->gr_gid : 0;
		endgrent();
		q = getgrent();
		f2 = q != NULL;
		snprintf(n2, sizeof(n2), "%s", f2 ? q->gr_name : "");
		g2 = f2 ? q->gr_gid : 0;
		emit("G1 endgrent_restart found_eq=%d name_eq=%d gid_eq=%d",
		    f1 == f2, f1 == f2 && strcmp(n1, n2) == 0, f1 == f2 && g1 == g2);
	}

	setgrent();
	while ((gr = getgrent()) != NULL) {
		n++;
		snprintf(cname, sizeof(cname), "%s", gr->gr_name);
		cgid = gr->gr_gid;
		nmem = 0;
		mem[0] = NULL;
		if (gr->gr_mem != NULL) {
			for (i = 0; gr->gr_mem[i] != NULL && nmem < 63; i++)
				mem[nmem++] = strdup(gr->gr_mem[i]);
			mem[nmem] = NULL;
		}
		if (!seen_add(seen_name, &nname, cname)) {
			q = getgrnam(cname);
			if (q == NULL || q->gr_gid != cgid) bad_name++;
			else {
				int j, m = 0;
				if (q->gr_mem != NULL) while (q->gr_mem[m] != NULL) m++;
				if (m != nmem) bad_mem++;
				else for (j = 0; j < nmem; j++)
					if (strcmp(q->gr_mem[j], mem[j]) != 0) { bad_mem++; break; }
			}
		}
		if (!seen_add_id(seen_gid, &ngid, (unsigned)cgid)) {
			q = getgrgid(cgid);
			if (q == NULL || strcmp(q->gr_name, cname) != 0) bad_gid++;
		}
		for (i = 0; i < nmem; i++) free(mem[i]);
	}
	emit("G2 gr_enum records_nonzero=%d name_mismatch=%d gid_mismatch=%d mem_mismatch=%d",
	    n > 0, bad_name, bad_gid, bad_mem);
	emit("G2 gr_enum exhausted_null=%d", getgrent() == NULL);
	endgrent();

	gr = getgrgid(0);
	emit("G3 grgid0 found=%d gid=%d name_nonempty=%d",
	    gr != NULL, gr ? (int)gr->gr_gid : -1,
	    gr && gr->gr_name && gr->gr_name[0] != '\0');

	errno = 0;
	gr = getgrnam("no-such-group-C143");
	emit("G4 grnam_missing null=%d errno=%d", gr == NULL, errno);
	{
		gid_t ag = 4000000000u;
		while (getgrgid(ag) != NULL && ag > 0) ag--;
		errno = 0;
		gr = getgrgid(ag);
		emit("G4 grgid_absent null=%d errno=%d", gr == NULL, errno);
	}

	memset(&rgr, 0, sizeof(rgr));
	res = (struct group *)&rgr;
	rc = getgrnam_r(gr0name, &rgr, buf, 0, &res);
	emit("G5 grnam_r size0 rc=%d resnull=%d", rc, res == NULL);
	res = (struct group *)&rgr;
	rc = getgrnam_r(gr0name, &rgr, buf, 1, &res);
	emit("G5 grnam_r size1 rc=%d resnull=%d", rc, res == NULL);
	res = (struct group *)&rgr;
	errno = 123;
	rc = getgrnam_r("no-such-group-C143", &rgr, buf, sizeof(buf), &res);
	emit("G5 grnam_r missing rc=%d resnull=%d errno=%d", rc, res == NULL, errno);
	res = NULL;
	rc = getgrgid_r(0, &rgr, buf, sizeof(buf), &res);
	emit("G5 grgid_r size4096 rc=%d reseq=%d gid=%d",
	    rc, res == &rgr, res ? (int)res->gr_gid : -1);

	endgrent();
	emit("G7 groupent_before=%d", setgroupent(0));
	setgrent();
	(void)getgrent();
	emit("G7 groupent_after=%d", setgroupent(0));
	endgrent();

	{
		struct group *rg = getgrgid(0);
		char rn[256];
		char *g;
		snprintf(rn, sizeof(rn), "%s", rg ? rg->gr_name : "");
		g = group_from_gid(0, 0);
		emit("G8 group_from_gid0 eq_grgid=%d", g && strcmp(g, rn) == 0);
		{
			gid_t ag = 4000000000u;
			while (getgrgid(ag) != NULL && ag > 0) ag--;
			g = group_from_gid(ag, 0);
			emit("G8 group_from_gid_absent numeric_roundtrip=%d",
			    g != NULL && strtoul(g, NULL, 10) == (unsigned long)ag &&
			    g[strspn(g, "0123456789")] == '\0');
			g = group_from_gid(ag, 1);
			emit("G8 group_from_gid_absent_nogroup null=%d", g == NULL);
		}
	}
}

/*
 * getaddrinfo / getnameinfo: numeric nodes and services only.
 */

static int
cmpstr(const void *a, const void *b)
{
	return strcmp(*(const char *const *)a, *(const char *const *)b);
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

static void
probe_addrinfo(void)
{
	static const struct {
		const char *node, *serv;
		int family, socktype, protocol, flags;
	} cases[] = {
		{ "127.0.0.1", "80", AF_UNSPEC, 0, 0, AI_CANONNAME },
		{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, 0 },
		{ "::1", "80", AF_INET6, 0, 0, 0 },
		{ "::ffff:127.0.0.1", NULL, AF_INET6, 0, 0, 0 },
		{ "127.1", NULL, AF_UNSPEC, 0, 0, 0 },
		{ "0x7f000001", NULL, AF_UNSPEC, 0, 0, 0 },
		{ "127.0.0.1.", NULL, AF_UNSPEC, 0, 0, 0 },
		{ "127.0.0.1", "http", AF_INET, SOCK_STREAM, 0, 0 },
		{ "127.0.0.1", "http", AF_INET, SOCK_DGRAM, 0, 0 },
		{ "127.0.0.1", "0", AF_UNSPEC, 0, 0, 0 },
		{ "127.0.0.1", "65536", AF_UNSPEC, 0, 0, 0 },
		{ NULL, "80", AF_INET, 0, 0, AI_PASSIVE },
		{ NULL, "80", AF_INET6, 0, 0, AI_PASSIVE },
		{ NULL, NULL, AF_UNSPEC, 0, 0, 0 },
		{ "", NULL, AF_UNSPEC, 0, 0, 0 },
		{ "127.0.0.1", "", AF_UNSPEC, 0, 0, 0 },
		{ "127.0.0.1", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST },
		{ "localhost", NULL, AF_UNSPEC, 0, 0, AI_NUMERICHOST },
		{ "127.0.0.1", "http", AF_UNSPEC, 0, 0, AI_NUMERICSERV },
		{ "127.0.0.1", "80", AF_UNSPEC, 0, 0, -1 },
		{ "127.0.0.1", "80", 9999, 0, 0, 0 },
		{ "127.0.0.1", "no-such-svc-C143", AF_UNSPEC, 0, 0, 0 },
		{ "127.0.0.1", "http", AF_UNSPEC, SOCK_RAW, 0, 0 },
		{ "127.0.0.1", "http", AF_UNSPEC, SOCK_STREAM, IPPROTO_UDP, 0 },
		{ "127.0.0.1", NULL, AF_INET6, 0, 0, AI_V4MAPPED },
		{ "127.0.0.1", NULL, AF_INET6, 0, 0, AI_V4MAPPED | AI_ALL },
		{ "::1", NULL, AF_INET, 0, 0, 0 },
		{ "::", "80", AF_INET6, 0, 0, AI_PASSIVE },
	};
	size_t c;

	for (c = 0; c < sizeof(cases) / sizeof(cases[0]); c++) {
		struct addrinfo hints, *ai = NULL, *p;
		char *ents[64];
		int n = 0, rc, k;

		memset(&hints, 0, sizeof(hints));
		hints.ai_family = cases[c].family;
		hints.ai_socktype = cases[c].socktype;
		hints.ai_protocol = cases[c].protocol;
		hints.ai_flags = cases[c].flags;
		rc = getaddrinfo(cases[c].node, cases[c].serv, &hints, &ai);
		emit("A%zu node=%s serv=%s fam=%d type=%d proto=%d flags=%d rc=%d",
		    c, tok(cases[c].node), tok(cases[c].serv), cases[c].family,
		    cases[c].socktype, cases[c].protocol, cases[c].flags, rc);
		if (rc == 0) {
			for (p = ai; p != NULL && n < 64; p = p->ai_next) {
				char a[128], line[512];
				addrstr(p->ai_addr, a, sizeof(a));
				snprintf(line, sizeof(line),
				    "fam=%d type=%d proto=%d addr=%s port=%u canon=%s",
				    p->ai_family, p->ai_socktype, p->ai_protocol, a,
				    p->ai_addr ? (unsigned)ntohs(((struct sockaddr_in *)p->ai_addr)->sin_port) : 0,
				    tok(p->ai_canonname));
				ents[n++] = strdup(line);
			}
			qsort(ents, n, sizeof(ents[0]), cmpstr);
			for (k = 0; k < n; k++) {
				emit("A%zu.%d %s", c, k, ents[k]);
				free(ents[k]);
			}
			freeaddrinfo(ai);
		}
	}
}

static void
show_ni(int id, const struct sockaddr *sa, socklen_t salen, int flags,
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
	emit("N%d flags=%d hlen=%zu slen=%zu rc=%d host=%s serv=%s",
	    id, flags, hostlen, servlen, rc, tok(host), tok(serv));
}

static void
probe_nameinfo(void)
{
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;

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

	show_ni(0, (struct sockaddr *)&sin, sizeof(sin), NI_NUMERICHOST | NI_NUMERICSERV, sizeof(char) * 128, 128);
	show_ni(1, (struct sockaddr *)&sin, sizeof(sin), NI_NUMERICHOST, 128, 128);
	show_ni(2, (struct sockaddr *)&sin, sizeof(sin), NI_NUMERICSERV | NI_DGRAM, 128, 128);
	show_ni(3, (struct sockaddr *)&sin6, sizeof(sin6), NI_NUMERICHOST | NI_NUMERICSERV, 128, 128);
	show_ni(4, (struct sockaddr *)&sin6, sizeof(sin6), NI_NUMERICHOST, 128, 128);
	show_ni(5, (struct sockaddr *)&sin, sizeof(sin), NI_NUMERICHOST | NI_NUMERICSERV, 1, 1);
	show_ni(6, (struct sockaddr *)&sin, sizeof(sin), NI_NUMERICHOST | NI_NUMERICSERV, 0, 128);
	show_ni(7, (struct sockaddr *)&sin, sizeof(sin), NI_NUMERICHOST | NI_NUMERICSERV, 128, 0);
	show_ni(8, (struct sockaddr *)&sin, sizeof(sin), -1, 128, 128);
	{
		struct sockaddr_in bad;
		memset(&bad, 0, sizeof(bad));
		bad.sin_len = sizeof(bad);
		bad.sin_family = 99;
		show_ni(9, (struct sockaddr *)&bad, sizeof(bad), 0, 128, 128);
	}
	show_ni(10, (struct sockaddr *)&sin, sizeof(sin), NI_NUMERICHOST | NI_NUMERICSERV, 64, 64);
}

/*
 * Exported IPv6 constants: values are ABI, not machine data.
 */
extern const struct in6_addr in6addr_any;
extern const struct in6_addr in6addr_loopback;
extern const struct in6_addr in6addr_nodelocal_allnodes;
extern const struct in6_addr in6addr_linklocal_allnodes;
extern const struct in6_addr in6addr_linklocal_allrouters;
extern const struct in6_addr in6addr_linklocal_allv2routers;

static void
probe_in6addr(void)
{
	static const struct { const char *name; const struct in6_addr *a; } vals[] = {
		{ "any", &in6addr_any },
		{ "loopback", &in6addr_loopback },
		{ "nodelocal_allnodes", &in6addr_nodelocal_allnodes },
		{ "linklocal_allnodes", &in6addr_linklocal_allnodes },
		{ "linklocal_allrouters", &in6addr_linklocal_allrouters },
		{ "linklocal_allv2routers", &in6addr_linklocal_allv2routers },
	};
	size_t i;
	char buf[INET6_ADDRSTRLEN];

	for (i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
		if (inet_ntop(AF_INET6, vals[i].a, buf, sizeof(buf)) == NULL)
			snprintf(buf, sizeof(buf), "?");
		emit("X1 %s=%s", vals[i].name, buf);
	}
}

/*
 * Interface relations (no counts: interface sets are per-machine).
 */
static void
probe_ifaddrs(void)
{
	struct ifaddrs *ifa, *p;
	int rc, n = 0, bad_link = 0, bad_family = 0, bad_name = 0;
	int link_names_nonempty = 0;

	rc = getifaddrs(&ifa);
	emit("I0 getifaddrs rc=%d", rc);
	if (rc != 0) return;
	for (p = ifa; p != NULL; p = p->ifa_next) {
		n++;
		if (p->ifa_addr == NULL) continue;
		if (p->ifa_addr->sa_family == AF_LINK) {
			struct sockaddr_dl *sdl = (struct sockaddr_dl *)p->ifa_addr;
			link_names_nonempty += sdl->sdl_nlen > 0;
			if (sdl->sdl_len != p->ifa_addr->sa_len ||
			    p->ifa_name == NULL || p->ifa_name[0] == '\0' ||
			    sdl->sdl_nlen != strlen(p->ifa_name))
				bad_link++;
			else if (sdl->sdl_nlen > 0 &&
			    strncmp(sdl->sdl_data, p->ifa_name, sdl->sdl_nlen) != 0)
				bad_link++;
		} else if (p->ifa_addr->sa_family == AF_INET ||
		    p->ifa_addr->sa_family == AF_INET6) {
			if (p->ifa_netmask == NULL ||
			    p->ifa_netmask->sa_family != p->ifa_addr->sa_family)
				bad_family++;
			if (p->ifa_name == NULL || if_nametoindex(p->ifa_name) == 0)
				bad_name++;
		}
	}
	freeifaddrs(ifa);
	emit("I1 entries_nonzero=%d link_names_nonempty=%d bad_link=%d bad_family=%d bad_name=%d",
	    n > 0, link_names_nonempty > 0, bad_link, bad_family, bad_name);

	{
		struct if_nameindex *idx = if_nameindex(), *q;
		int idxbad = 0, idxn = 0;
		if (idx == NULL) idxbad = 1;
		else for (q = idx; q->if_index != 0 || q->if_name != NULL; q++) {
			idxn++;
			if (if_nametoindex(q->if_name) != q->if_index) idxbad++;
			else {
				char nm[IF_NAMESIZE];
				if (if_indextoname(q->if_index, nm) == NULL ||
				    strcmp(nm, q->if_name) != 0) idxbad++;
			}
		}
		if (idx != NULL) if_freenameindex(idx);
		emit("I2 nameindex entries_nonzero=%d bad=%d", idxn > 0, idxbad);
	}
}

int
main(int argc, char **argv)
{
	const char *golden = NULL;
	size_t i;

	if (argc > 2 && strcmp(argv[1], "--check") == 0) golden = argv[2];

	probe_passwd();
	probe_group();
	probe_addrinfo();
	probe_nameinfo();
	probe_in6addr();
	probe_ifaddrs();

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
			fprintf(stderr, "C143: cannot open %s\n", golden);
			return 2;
		}
		while (getline(&line, &cap, f) >= 0) {
			size_t len = strlen(line);
			if (len && line[len - 1] == '\n') line[len - 1] = '\0';
			if (n >= nlines) { bad = 1; break; }
			if (strcmp(line, lines[n]) != 0) {
				fprintf(stderr, "C143-CHECK FAIL line %zu\n  golden: %s\n  guest:  %s\n",
				    n + 1, line, lines[n]);
				bad = 1;
				break;
			}
			n++;
		}
		free(line);
		fclose(f);
		if (!bad && n != nlines) {
			fprintf(stderr, "C143-CHECK FAIL line count golden=%zu guest=%zu\n", n, nlines);
			bad = 1;
		}
		if (bad) return 1;
		printf("C143-CHECK PASS %zu\n", n);
	}
	return 0;
}
