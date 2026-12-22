/*
 * C56: libsystem_info identity/netdb parity probe.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Deterministic checks only: no DNS, no network traffic, no hostnames that
 * need a resolver.  Every line is "ID key=value ..." so the guest output can
 * be compared with the host golden line by line.
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/param.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/ethernet.h>
#include <ifaddrs.h>
#include <errno.h>
#include <grp.h>
#include <netdb.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct si_mod_s;
extern struct si_mod_s *si_module_with_name(const char *);
extern const char *si_module_name(struct si_mod_s *);

static int failures;

static void
chk(const char *id, int ok)
{
	if (!ok) failures++;
	printf("%s %s\n", id, ok ? "PASS" : "FAIL");
}

static void
addr4(char *buf, size_t len, const struct in_addr *a)
{
	inet_ntop(AF_INET, a, buf, len);
}

static void
addr6(char *buf, size_t len, const struct in6_addr *a)
{
	inet_ntop(AF_INET6, a, buf, len);
}

static int
cmpstr(const void *a, const void *b)
{
	return strcmp(*(const char * const *)a, *(const char * const *)b);
}

static int
ai_lines(struct addrinfo *ai, char **lines, int max)
{
	int n = 0;
	struct addrinfo *p;
	for (p = ai; p != NULL && n < max; p = p->ai_next) {
		char host[INET6_ADDRSTRLEN] = "-";
		if (p->ai_family == AF_INET)
			addr4(host, sizeof(host), &((struct sockaddr_in *)p->ai_addr)->sin_addr);
		else if (p->ai_family == AF_INET6)
			addr6(host, sizeof(host), &((struct sockaddr_in6 *)p->ai_addr)->sin6_addr);
		char *s = NULL;
		if (asprintf(&s, "%d/%d/%d/%s", p->ai_family, p->ai_socktype,
		    p->ai_protocol, host) < 0) continue;
		lines[n++] = s;
	}
	qsort(lines, n, sizeof(char *), cmpstr);
	return n;
}

static void
print_ai(const char *id, int rc, struct addrinfo *ai, int max)
{
	char *lines[32];
	int n = 0, i;
	if (rc == 0) n = ai_lines(ai, lines, max);
	printf("%s rc=%d n=%d", id, rc, n);
	for (i = 0; i < n; i++) printf(" %s", lines[i]);
	printf("\n");
	for (i = 0; i < n; i++) free(lines[i]);
	if (ai != NULL) freeaddrinfo(ai);
}

static void
section_pwd(void)
{
	struct passwd *pw;
	int rc, all, rootseen = 0, n = 0;

	errno = 0;
	pw = getpwnam("root");
	printf("P1 getpwnam_root null=%d name=%s uid=%d gid=%d\n",
	    pw == NULL, pw ? pw->pw_name : "-", pw ? pw->pw_uid : -1,
	    pw ? pw->pw_gid : -1);

	errno = 0;
	pw = getpwuid(0);
	printf("P2 getpwuid_0 null=%d name=%s uid=%d\n",
	    pw == NULL, pw ? pw->pw_name : "-", pw ? pw->pw_uid : -1);

	errno = 0;
	pw = getpwnam("no-such-user-c56");
	printf("P3 getpwnam_missing null=%d errno=%d\n", pw == NULL, errno);

	errno = 0;
	pw = getpwuid(2000000);
	printf("P4 getpwuid_missing null=%d errno=%d\n", pw == NULL, errno);

	{
		struct passwd pbuf, *res = NULL;
		char buf[4096];
		rc = getpwnam_r("root", &pbuf, buf, sizeof(buf), &res);
		printf("P5 pwnam_r_ok rc=%d res=%d name=%s uid=%d\n", rc, res != NULL,
		    res ? res->pw_name : "-", res ? res->pw_uid : -1);

		errno = 0;
		res = (struct passwd *)0x1;
		rc = getpwnam_r("root", &pbuf, buf, 1, &res);
		printf("P6 pwnam_r_size1 rc=%d res_null=%d\n", rc, res == NULL);

		errno = 0;
		res = (struct passwd *)0x1;
		rc = getpwnam_r("root", &pbuf, NULL, 0, &res);
		printf("P7 pwnam_r_null0 rc=%d res_null=%d\n", rc, res == NULL);

		errno = 0;
		res = (struct passwd *)0x1;
		rc = getpwnam_r("no-such-user-c56", &pbuf, buf, sizeof(buf), &res);
		printf("P8 pwnam_r_missing rc=%d res_null=%d errno=%d\n", rc,
		    res == NULL, errno);
	}

	setpwent();
	all = 1;
	while ((pw = getpwent()) != NULL) {
		struct passwd *q;
		n++;
		if (pw->pw_name == NULL) { all = 0; continue; }
		if (strcmp(pw->pw_name, "root") == 0) rootseen = 1;
		q = getpwnam(pw->pw_name);
		if (q == NULL || q->pw_uid != pw->pw_uid || q->pw_gid != pw->pw_gid)
			all = 0;
	}
	endpwent();
	printf("P9 getpwent n_gt0=%d all_roundtrip=%d root_seen=%d\n",
	    n > 0, all, rootseen);
}

static void
section_grp(void)
{
	struct group *gr;
	int rc, all, n = 0;

	gr = getgrgid(0);
	printf("G1 getgrgid_0 null=%d name=%s gid=%d\n",
	    gr == NULL, gr ? gr->gr_name : "-", gr ? gr->gr_gid : -1);

	errno = 0;
	gr = getgrnam("no-such-group-c56");
	printf("G2 getgrnam_missing null=%d errno=%d\n", gr == NULL, errno);

	{
		struct group gbuf, *res = NULL;
		char buf[4096];
		rc = getgrnam_r("wheel", &gbuf, buf, sizeof(buf), &res);
		printf("G3 grnam_r_ok rc=%d res=%d name=%s gid=%d\n", rc, res != NULL,
		    res ? res->gr_name : "-", res ? res->gr_gid : -1);

		res = (struct group *)0x1;
		rc = getgrnam_r("wheel", &gbuf, buf, 1, &res);
		printf("G4 grnam_r_size1 rc=%d res_null=%d\n", rc, res == NULL);

		res = (struct group *)0x1;
		rc = getgrnam_r("wheel", &gbuf, NULL, 0, &res);
		printf("G5 grnam_r_null0 rc=%d res_null=%d\n", rc, res == NULL);
	}

	{
		int groups[64], ng = 64, i, base_ok = 1, all_valid = 1, has0 = 0;
		rc = getgrouplist("root", 0, groups, &ng);
		for (i = 0; i < ng && i < 64; i++) {
			if (groups[i] == 0) has0 = 1;
			if (getgrgid(groups[i]) == NULL) all_valid = 0;
		}
		if (ng > 0 && groups[0] != 0) base_ok = 0;
		printf("G6 grouplist rc=%d ng_gt0=%d base_first=%d has0=%d all_valid=%d\n",
		    rc, ng > 0, base_ok, has0, all_valid);

		ng = 1;
		rc = getgrouplist("root", 0, groups, &ng);
		printf("G7 grouplist_small rc=%d ng_after=%d\n", rc, ng);
	}

	setgrent();
	all = 1;
	while ((gr = getgrent()) != NULL) {
		struct group *q;
		n++;
		if (gr->gr_name == NULL) { all = 0; continue; }
		q = getgrnam(gr->gr_name);
		if (q == NULL || q->gr_gid != gr->gr_gid) all = 0;
	}
	endgrent();
	printf("G8 getgrent n_gt0=%d all_roundtrip=%d\n", n > 0, all);
}

static void
section_hostent(void)
{
	struct hostent *he;
	struct in_addr a4;
	int i, n4 = 0;

	he = gethostbyname("localhost");
	if (he != NULL && he->h_addr_list != NULL)
		for (i = 0; he->h_addr_list[i] != NULL; i++) n4++;
	printf("H1 gethostbyname_localhost null=%d name=%s type=%d len=%d naddr=%d\n",
	    he == NULL, he ? he->h_name : "-", he ? he->h_addrtype : -1,
	    he ? he->h_length : -1, n4);

	inet_pton(AF_INET, "127.0.0.1", &a4);
	he = gethostbyaddr(&a4, sizeof(a4), AF_INET);
	printf("H2 gethostbyaddr_loop null=%d name=%s type=%d len=%d\n",
	    he == NULL, he ? he->h_name : "-", he ? he->h_addrtype : -1,
	    he ? he->h_length : -1);

	h_errno = 0;
	he = gethostbyaddr(&a4, sizeof(a4), 4242);
	printf("H3 gethostbyaddr_badfam null=%d herrno=%d\n", he == NULL, h_errno);

	he = gethostbyname("127.0.0.1");
	printf("H4 gethostbyname_numeric null=%d name=%s type=%d len=%d\n",
	    he == NULL, he ? he->h_name : "-", he ? he->h_addrtype : -1,
	    he ? he->h_length : -1);
}

static void
section_gai(void)
{
	struct addrinfo hints, *ai = NULL;
	int rc;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo("127.0.0.1", "80", &hints, &ai);
	print_ai("A1 v4", rc, ai, 8);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_DGRAM;
	rc = getaddrinfo("::1", "443", &hints, &ai);
	print_ai("A2 v6", rc, ai, 8);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_flags = AI_NUMERICHOST;
	rc = getaddrinfo("localhost", NULL, &hints, &ai);
	printf("A3 numeric_host rc=%d str=%s\n", rc, gai_strerror(rc));

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_flags = AI_NUMERICSERV;
	rc = getaddrinfo("127.0.0.1", "http", &hints, &ai);
	printf("A4 numeric_serv rc=%d str=%s\n", rc, gai_strerror(rc));

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_flags = AI_PASSIVE;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo(NULL, "8080", &hints, &ai);
	print_ai("A5 passive", rc, ai, 8);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET6;
	hints.ai_flags = AI_NUMERICHOST;
	rc = getaddrinfo("127.0.0.1", NULL, &hints, &ai);
	printf("A6 v6_family_v4_host rc=%d str=%s\n", rc, gai_strerror(rc));

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = 1234;
	rc = getaddrinfo("127.0.0.1", NULL, &hints, &ai);
	printf("A7 bad_family rc=%d str=%s\n", rc, gai_strerror(rc));

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = 1234;
	rc = getaddrinfo("127.0.0.1", NULL, &hints, &ai);
	printf("A8 bad_socktype rc=%d str=%s\n", rc, gai_strerror(rc));

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_flags = AI_NUMERICSERV;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo("127.0.0.1", "no-such-service-c56", &hints, &ai);
	printf("A9 bad_service rc=%d str=%s\n", rc, gai_strerror(rc));

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo("127.0.0.1", NULL, &hints, &ai);
	print_ai("A10 null_service", rc, ai, 8);

	freeaddrinfo(NULL);
	printf("A11 freeaddrinfo_null no_crash=1\n");
}

static void
section_gai_strerror(void)
{
	int i;
	for (i = 0; i <= 14; i++)
		printf("S%d %s\n", i, gai_strerror(i));
}

static void
section_nameinfo(void)
{
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;
	char host[64], serv[64];
	int rc;

	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_port = htons(80);
	inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);

	memset(&sin6, 0, sizeof(sin6));
	sin6.sin6_len = sizeof(sin6);
	sin6.sin6_family = AF_INET6;
	sin6.sin6_port = htons(443);
	inet_pton(AF_INET6, "::1", &sin6.sin6_addr);

	host[0] = serv[0] = 0;
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), NI_NUMERICHOST | NI_NUMERICSERV);
	printf("N1 numeric_v4 rc=%d host=%s serv=%s\n", rc, host, serv);

	host[0] = serv[0] = 0;
	rc = getnameinfo((struct sockaddr *)&sin6, sizeof(sin6), host, sizeof(host),
	    serv, sizeof(serv), NI_NUMERICHOST | NI_NUMERICSERV);
	printf("N2 numeric_v6 rc=%d host=%s serv=%s\n", rc, host, serv);

	host[0] = 0;
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    NULL, 0, 0);
	printf("N3 reverse_v4 rc=%d host=%s\n", rc, host);

	host[0] = 0;
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    NULL, 0, NI_NAMEREQD);
	printf("N4 namereqd_v4 rc=%d host=%s\n", rc, host);

	host[0] = 0;
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, 1,
	    NULL, 0, NI_NUMERICHOST);
	printf("N5 small_host rc=%d host0=%d\n", rc, host[0] == 0);

	serv[0] = 0;
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), NULL, 0, serv, 1,
	    NI_NUMERICSERV);
	printf("N6 small_serv rc=%d serv0=%d\n", rc, serv[0] == 0);

	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = (sa_family_t)4242;
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), 0);
	printf("N7 bad_family rc=%d str=%s\n", rc, gai_strerror(rc));

	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_port = htons(80);
	inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), NULL, 0, NULL, 0,
	    NI_NUMERICHOST | NI_NUMERICSERV);
	printf("N8 null_buffers rc=%d\n", rc);
}

static void
section_serv_proto(void)
{
	struct servent *se;
	struct protoent *pe;

	se = getservbyname("http", "tcp");
	printf("V1 serv_http_tcp null=%d port=%d proto=%s name=%s\n",
	    se == NULL, se ? ntohs(se->s_port) : -1, se ? se->s_proto : "-",
	    se ? se->s_name : "-");

	se = getservbyname("ssh", "tcp");
	printf("V2 serv_ssh_tcp null=%d port=%d\n", se == NULL,
	    se ? ntohs(se->s_port) : -1);

	se = getservbyport(htons(80), "tcp");
	printf("V3 serv_byport_80 null=%d port=%d\n", se == NULL,
	    se ? ntohs(se->s_port) : -1);

	se = getservbyname("no-such-service-c56", "tcp");
	printf("V4 serv_missing null=%d\n", se == NULL);

	pe = getprotobyname("tcp");
	printf("V5 proto_tcp null=%d proto=%d name=%s\n", pe == NULL,
	    pe ? pe->p_proto : -1, pe ? pe->p_name : "-");

	pe = getprotobyname("udp");
	printf("V6 proto_udp null=%d proto=%d\n", pe == NULL, pe ? pe->p_proto : -1);

	pe = getprotobyname("no-such-proto-c56");
	printf("V7 proto_missing null=%d\n", pe == NULL);

	pe = getprotobynumber(6);
	printf("V8 proto_bynum_6 null=%d proto=%d\n", pe == NULL, pe ? pe->p_proto : -1);
}

static void
section_if(void)
{
	struct if_nameindex *ifs, *p;
	char buf[IF_NAMESIZE];
	unsigned int idx;
	int n = 0, all = 1;

	ifs = if_nameindex();
	if (ifs != NULL) {
		for (p = ifs; p->if_index != 0 && p->if_name != NULL; p++) {
			char *back;
			n++;
			back = if_indextoname(p->if_index, buf);
			if (back == NULL || strcmp(back, p->if_name) != 0) all = 0;
			if (if_nametoindex(p->if_name) != p->if_index) all = 0;
		}
		if_freenameindex(ifs);
	}
	printf("I1 nameindex n_gt0=%d all_roundtrip=%d\n", n > 0, all);

	errno = 0;
	idx = if_nametoindex("definitely-not-an-if-c56");
	printf("I2 nametoindex_missing idx=%u errno=%d\n", idx, errno);

	errno = 0;
	printf("I3 indextoname_missing ret_null=%d errno=%d\n",
	    if_indextoname(0xffff, buf) == NULL, errno);
}

static void
section_modules(void)
{
	struct passwd *pw;
	struct group *gr;
	struct hostent *he;
	struct si_mod_s *m;
	const char *mname = NULL;
	int file_ok, missing_ok, name_ok;

	m = si_module_with_name("file");
	file_ok = m != NULL;
	if (m != NULL) mname = si_module_name(m);
	name_ok = mname != NULL && strcmp(mname, "file") == 0;
	missing_ok = si_module_with_name("no-such-module-c56") == NULL;
	printf("M1 module_with_name file=%d missing_null=%d name=%s\n",
	    file_ok, missing_ok, mname ? mname : "-");

	pw = getpwnam("root");
	gr = getgrnam("wheel");
	he = gethostbyname("localhost");
	printf("M2 identity root=%d wheel=%d localhost=%d\n",
	    pw != NULL && pw->pw_uid == 0,
	    gr != NULL && gr->gr_gid == 0,
	    he != NULL);
}

static void
section_r2_id(void)
{
	struct passwd pbuf, *res = NULL;
	struct group gbuf, *gres = NULL;
	char buf[4096], dn[256];
	int rc, c1 = 0, c2 = 0, g1 = 0, g2 = 0;

	rc = getpwuid_r(0, &pbuf, buf, sizeof(buf), &res);
	printf("Q1 pwuid_r_ok rc=%d res=%d uid=%d\n", rc, res != NULL,
	    res ? res->pw_uid : -1);

	res = (struct passwd *)0x1;
	rc = getpwuid_r(0, &pbuf, buf, 1, &res);
	printf("Q2 pwuid_r_size1 rc=%d res_null=%d\n", rc, res == NULL);

	errno = 0;
	res = (struct passwd *)0x1;
	rc = getpwuid_r(2000000, &pbuf, buf, sizeof(buf), &res);
	printf("Q3 pwuid_r_missing rc=%d res_null=%d errno=%d\n", rc,
	    res == NULL, errno);

	gres = (struct group *)0x1;
	rc = getgrgid_r(0, &gbuf, buf, 1, &gres);
	printf("Q4 grgid_r_size1 rc=%d res_null=%d\n", rc, gres == NULL);

	printf("Q5 pwnam_empty null=%d\n", getpwnam("") == NULL);
	printf("Q6 grnam_empty null=%d\n", getgrnam("") == NULL);

	setpwent();
	while (getpwent() != NULL) c1++;
	endpwent();
	setpwent();
	while (getpwent() != NULL) c2++;
	endpwent();
	printf("Q7 pwent_rewind gt0=%d equal=%d\n", c1 > 0, c1 == c2);

	setgrent();
	while (getgrent() != NULL) g1++;
	endgrent();
	setgrent();
	while (getgrent() != NULL) g2++;
	endgrent();
	printf("Q8 grent_rewind gt0=%d equal=%d\n", g1 > 0, g1 == g2);

	memset(dn, 0, sizeof(dn));
	rc = getdomainname(dn, sizeof(dn));
	printf("Q9 getdomainname rc=%d len=%zu\n", rc, strlen(dn));
}

static void
section_r2_host(void)
{
	struct hostent *he;
	struct in6_addr a6;

	he = gethostbyname2("::1", AF_INET6);
	printf("R1 hb2_v6lit null=%d name=%s len=%d\n", he == NULL,
	    he ? he->h_name : "-", he ? he->h_length : -1);

	he = gethostbyname2("localhost", AF_INET6);
	printf("R2 hb2_v6loc null=%d name=%s len=%d\n", he == NULL,
	    he ? he->h_name : "-", he ? he->h_length : -1);

	inet_pton(AF_INET6, "::1", &a6);
	he = gethostbyaddr(&a6, sizeof(a6), AF_INET6);
	printf("R3 hbaddr_v6 null=%d name=%s len=%d\n", he == NULL,
	    he ? he->h_name : "-", he ? he->h_length : -1);

	h_errno = 0;
	he = gethostbyname("");
	printf("R4 host_empty null=%d herrno=%d\n", he == NULL, h_errno);

	printf("R5 hstrerror1=%s\n", hstrerror(1));
	printf("R6 hstrerror2=%s\n", hstrerror(2));
	printf("R7 hstrerror4=%s\n", hstrerror(4));
}

static void
section_r2_gai(void)
{
	struct addrinfo hints, *ai = NULL;
	int rc;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET6;
	hints.ai_flags = AI_V4MAPPED;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo("127.0.0.1", "80", &hints, &ai);
	print_ai("T1 v4mapped", rc, ai, 8);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo("localhost", "http", &hints, &ai);
	print_ai("T2 localhost_http", rc, ai, 8);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	rc = getaddrinfo(NULL, NULL, &hints, &ai);
	printf("T3 nullnode_nullserv rc=%d str=%s\n", rc, gai_strerror(rc));
	if (ai != NULL) freeaddrinfo(ai), ai = NULL;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo("", "80", &hints, &ai);
	print_ai("T4 empty_node", rc, ai, 8);

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo("127.0.0.1", "0", &hints, &ai);
	print_ai("T5 serv0", rc, ai, 8);
}

static void
section_r2_misc(void)
{
	struct servent *se;
	struct protoent *pe;
	struct ether_addr *ea;
	struct sockaddr_in sin;
	char host[64], serv[64];
	int rc;

	se = getservbyname("domain", "udp");
	printf("U1 serv_domain_udp null=%d port=%d\n", se == NULL,
	    se ? ntohs(se->s_port) : -1);

	se = getservbyname("http", NULL);
	printf("U2 serv_http_nullproto null=%d port=%d proto_set=%d\n", se == NULL,
	    se ? ntohs(se->s_port) : -1,
	    se != NULL && se->s_proto != NULL && se->s_proto[0] != '\0');

	pe = getprotobynumber(9999);
	printf("U3 proto9999 null=%d\n", pe == NULL);

	pe = getprotobynumber(-1);
	printf("U4 proto_neg1 null=%d\n", pe == NULL);

	ea = ether_aton("aa:bb:cc:dd:ee:ff");
	printf("U5 ether null=%d ntoa=%s\n", ea == NULL, ea ? ether_ntoa(ea) : "-");
	printf("U6 ether_bad null=%d\n", ether_aton("zz:00:11:22:33:44") == NULL);

	memset(&sin, 0, sizeof(sin));
	sin.sin_len = sizeof(sin);
	sin.sin_family = AF_INET;
	sin.sin_port = htons(53);
	inet_pton(AF_INET, "127.0.0.1", &sin.sin_addr);
	host[0] = serv[0] = 0;
	rc = getnameinfo((struct sockaddr *)&sin, sizeof(sin), host, sizeof(host),
	    serv, sizeof(serv), NI_NUMERICHOST | NI_NUMERICSERV | NI_DGRAM);
	printf("U7 ninfo_dgram rc=%d host=%s serv=%s\n", rc, host, serv);
}

static void
section_r2_ifaddrs(void)
{
	struct ifaddrs *ifa = NULL, *p;
	int rc, lov4 = 0, lov6 = 0;

	rc = getifaddrs(&ifa);
	if (rc == 0 && ifa != NULL) {
		for (p = ifa; p != NULL; p = p->ifa_next) {
			char hh[INET6_ADDRSTRLEN];
			if (p->ifa_addr == NULL) continue;
			if (p->ifa_addr->sa_family == AF_INET) {
				inet_ntop(AF_INET,
				    &((struct sockaddr_in *)p->ifa_addr)->sin_addr,
				    hh, sizeof(hh));
				if (strcmp(hh, "127.0.0.1") == 0) lov4 = 1;
			} else if (p->ifa_addr->sa_family == AF_INET6) {
				inet_ntop(AF_INET6,
				    &((struct sockaddr_in6 *)p->ifa_addr)->sin6_addr,
				    hh, sizeof(hh));
				if (strcmp(hh, "::1") == 0) lov6 = 1;
			}
		}
	}
	printf("W1 ifaddrs rc=%d lov4=%d lov6=%d\n", rc, lov4, lov6);
	if (ifa != NULL) freeifaddrs(ifa);
}

static void
section_r2_modules(void)
{
	struct si_mod_s *m;

	m = si_module_with_name("search");
	printf("X1 mod_search=%d name=%s\n", m != NULL, m ? si_module_name(m) : "-");
	m = si_module_with_name("cache");
	printf("X2 mod_cache=%d name=%s\n", m != NULL, m ? si_module_name(m) : "-");
	m = si_module_with_name("file");
	printf("X3 mod_file=%d name=%s\n", m != NULL, m ? si_module_name(m) : "-");
	m = si_module_with_name("mdns");
	printf("X4 mod_mdns=%d name=%s\n", m != NULL, m ? si_module_name(m) : "-");
}

int
main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	section_pwd();
	section_grp();
	section_hostent();
	section_gai();
	section_gai_strerror();
	section_nameinfo();
	section_serv_proto();
	section_if();
	section_modules();
	section_r2_id();
	section_r2_host();
	section_r2_gai();
	section_r2_misc();
	section_r2_ifaddrs();
	section_r2_modules();
	printf("[end] failures=%d\n", failures);
	return failures != 0;
}
