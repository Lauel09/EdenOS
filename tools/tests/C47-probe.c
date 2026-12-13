/* SPDX-License-Identifier: MPL-2.0 */
/* C47 differential probe: libsystem_info / netdb / ifaddrs / user-group /
 * sysctl-name / resolver-file surface.  Runs identically on the host Mac and
 * in the EdenOS guest; the host output is the golden.  Every line is one
 * check with normalized values: booleans, sorted address lists and no pids,
 * times, interface names or user-specific counts. */
#define _DARWIN_C_SOURCE 1
#include <arpa/inet.h>
#include <errno.h>
#include <grp.h>
#include <ifaddrs.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pwd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <sys/types.h>
#include <unistd.h>

#define P(...) do { printf(__VA_ARGS__); putchar('\n'); } while (0)

static int
cmpstr(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void
sort_lines(char **v, int n)
{
	qsort(v, (size_t)n, sizeof(*v), cmpstr);
}

static void
free_lines(char **v, int n)
{
	for (int i = 0; i < n; i++)
		free(v[i]);
}

static const char *
fmt_addr(int family, const void *addr, char *buf, size_t sz)
{
	if (family == AF_INET) {
		inet_ntop(AF_INET, addr, buf, (socklen_t)sz);
		return buf;
	}
	if (family == AF_INET6) {
		const struct in6_addr *a6 = addr;
		if (IN6_IS_ADDR_V4MAPPED(a6)) {
			const uint8_t *p = a6->s6_addr + 12;
			snprintf(buf, sz, "v4map:%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
			return buf;
		}
		inet_ntop(AF_INET6, addr, buf, (socklen_t)sz);
		return buf;
	}
	snprintf(buf, sz, "fam:%d", family);
	return buf;
}

static void
ga(const char *label, const char *node, const char *serv, int family,
    int socktype, int protocol, int flags)
{
	struct addrinfo hints, *res = NULL, *ai;
	char *lines[64];
	int n = 0, err;

	memset(&hints, 0, sizeof hints);
	hints.ai_family = family;
	hints.ai_socktype = socktype;
	hints.ai_protocol = protocol;
	hints.ai_flags = flags;
	errno = 0;
	err = getaddrinfo(node, serv, &hints, &res);
	if (err != 0) {
		P("gai.%s err=%d str=%s", label, err, gai_strerror(err));
		return;
	}
	for (ai = res; ai != NULL && n < 64; ai = ai->ai_next) {
		char line[256], a[64];
		int port = 0;

		if (ai->ai_addr != NULL && ai->ai_family == AF_INET)
			port = ntohs(((struct sockaddr_in *)ai->ai_addr)->sin_port);
		else if (ai->ai_addr != NULL && ai->ai_family == AF_INET6)
			port = ntohs(((struct sockaddr_in6 *)ai->ai_addr)->sin6_port);
		snprintf(line, sizeof line, "family=%d type=%d proto=%d port=%d addr=%s canon=%s",
		    ai->ai_family, ai->ai_socktype, ai->ai_protocol, port,
		    ai->ai_addr ? fmt_addr(ai->ai_family,
		    ai->ai_family == AF_INET ?
		    (void *)&((struct sockaddr_in *)ai->ai_addr)->sin_addr :
		    (void *)&((struct sockaddr_in6 *)ai->ai_addr)->sin6_addr,
		    a, sizeof a) : "null",
		    ai->ai_canonname ? ai->ai_canonname : "-");
		lines[n++] = strdup(line);
	}
	sort_lines(lines, n);
	P("gai.%s n=%d", label, n);
	for (int i = 0; i < n; i++) {
		P("gai.%s [%d] %s", label, i, lines[i]);
		free(lines[i]);
	}
	freeaddrinfo(res);
}

static void
hbn(const char *label, const char *name, int af)
{
	struct hostent *he;
	char *lines[16];
	int n = 0, aliases = 0;

	errno = 0;
	he = af != 0 ? gethostbyname2(name, af) : gethostbyname(name);
	if (he == NULL) {
		P("hbn.%s null=1 herr=%d", label, h_errno);
		return;
	}
	for (char **p = he->h_aliases; p != NULL && *p != NULL; p++)
		aliases++;
	P("hbn.%s name=%s addrtype=%d length=%d aliases>=1=%d",
	    label, he->h_name, he->h_addrtype, he->h_length, aliases >= 1);
	for (char **p = he->h_addr_list; p != NULL && *p != NULL && n < 16; p++) {
		char a[64];

		lines[n++] = strdup(fmt_addr(he->h_addrtype, *p, a, sizeof a));
	}
	sort_lines(lines, n);
	P("hbn.%s addrs=%d", label, n);
	for (int i = 0; i < n; i++) {
		P("hbn.%s [%d] %s", label, i, lines[i]);
		free(lines[i]);
	}
}

static void
hba(const char *label, const void *addr, socklen_t len, int type)
{
	struct hostent *he;
	char *lines[16], a[64];
	int n = 0;

	errno = 0;
	he = gethostbyaddr(addr, len, type);
	if (he == NULL) {
		P("hba.%s null=1 herr=%d", label, h_errno);
		return;
	}
	P("hba.%s name=%s addrtype=%d length=%d",
	    label, he->h_name, he->h_addrtype, he->h_length);
	for (char **p = he->h_addr_list; p != NULL && *p != NULL && n < 16; p++)
		lines[n++] = strdup(fmt_addr(he->h_addrtype, *p, a, sizeof a));
	sort_lines(lines, n);
	P("hba.%s addrs=%d", label, n);
	for (int i = 0; i < n; i++) {
		P("hba.%s [%d] %s", label, i, lines[i]);
		free(lines[i]);
	}
}

static void
servname(const char *label, const char *name, const char *proto, int exact_proto)
{
	struct servent *se;
	char sname[64], sproto[64];
	int port;

	errno = 0;
	se = getservbyname(name, proto);
	if (se == NULL) {
		P("serv.%s null=1", label);
		return;
	}
	snprintf(sname, sizeof sname, "%s", se->s_name);
	snprintf(sproto, sizeof sproto, "%s", se->s_proto);
	port = ntohs(se->s_port);
	if (exact_proto)
		P("serv.%s name=%s port=%d proto=%s", label, sname, port, sproto);
	else
		P("serv.%s found=1 port=%d", label, port);
}

static void
servport(const char *label, int port, const char *proto, int exact_proto)
{
	struct servent *se;
	char sname[64], sproto[64];
	int rport;

	errno = 0;
	se = getservbyport(htons(port), proto);
	if (se == NULL) {
		P("servport.%s null=1", label);
		return;
	}
	snprintf(sname, sizeof sname, "%s", se->s_name);
	snprintf(sproto, sizeof sproto, "%s", se->s_proto);
	rport = ntohs(se->s_port);
	if (exact_proto)
		P("servport.%s name=%s port=%d proto=%s", label, sname, rport, sproto);
	else
		P("servport.%s found=1 port=%d", label, rport);
}

static void
protoname(const char *label, const char *name)
{
	struct protoent *pe;
	char pname[64];
	int num;

	errno = 0;
	pe = getprotobyname(name);
	if (pe == NULL) {
		P("proto.%s null=1", label);
		return;
	}
	snprintf(pname, sizeof pname, "%s", pe->p_name);
	num = pe->p_proto;
	P("proto.%s name=%s number=%d", label, pname, num);
}

static void
mib(const char *name)
{
	int m[8];
	size_t len = 8;
	int rc, usable = 0;

	errno = 0;
	rc = sysctlnametomib(name, m, &len);
	if (rc == 0) {
		/* the numeric OID is kernel-internal; the name is the ABI */
		usable = (sysctl(m, (u_int)len, NULL, NULL, NULL, 0) == 0);
		P("mib.%s rc=0 n=%zu usable=%d", name, len, usable);
	} else {
		P("mib.%s rc=%d errno=%d", name, rc, errno);
	}
}

static void
sysctl_str(const char *label, int *m, int n, int exact)
{
	char v[256];
	size_t len = sizeof v;
	int rc;

	memset(v, 0, sizeof v);
	errno = 0;
	rc = sysctl(m, (u_int)n, v, &len, NULL, 0);
	if (rc != 0) {
		P("sysctl.%s rc=%d errno=%d", label, rc, errno);
		return;
	}
	if (exact)
		P("sysctl.%s rc=0 value=%s", label, v);
	else {
		int shape = len > 1 && strspn(v, "0123456789."
		    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") >= len - 1;

		P("sysctl.%s rc=0 len>=1=%d digits_dots=%d", label, len >= 1, shape);
	}
}

static void
sysctl_int(const char *label, int *m, int n, int in01)
{
	int v = -1;
	size_t len = sizeof v;
	int rc;

	errno = 0;
	rc = sysctl(m, (u_int)n, &v, &len, NULL, 0);
	if (rc != 0) {
		P("sysctl.%s rc=%d errno=%d", label, rc, errno);
		return;
	}
	if (in01)
		P("sysctl.%s rc=0 in01=%d", label, v == 0 || v == 1);
	else
		P("sysctl.%s rc=0 int=1", label);
}


/* ---------------- check mode ---------------- */

static char **
read_lines(const char *path, int *count)
{
	FILE *f = fopen(path, "r");
	char **v = NULL;
	char buf[4096];
	int n = 0, cap = 0;

	*count = 0;
	if (f == NULL)
		return NULL;
	while (fgets(buf, sizeof(buf), f)) {
		size_t l = strlen(buf);

		while (l > 0 && (buf[l - 1] == '\n' || buf[l - 1] == '\r'))
			buf[--l] = 0;
		if (n == cap) {
			cap = cap ? cap * 2 : 128;
			v = realloc(v, (size_t)cap * sizeof(*v));
		}
		v[n++] = strdup(buf);
	}
	fclose(f);
	*count = n;
	return v;
}

static size_t
check_name_len(const char *line)
{
	const char *c = strchr(line, ':');

	return c ? (size_t)(c - line) : strlen(line);
}

static int
match_variant(char **variants, int vcount, const char *golden,
    const char **reason)
{
	for (int i = 0; i < vcount; i++) {
		const char *line = variants[i];
		const char *tab = strchr(line, '\t');
		size_t len = tab ? (size_t)(tab - line) : strlen(line);

		if (strlen(golden) == len && strncmp(golden, line, len) == 0) {
			*reason = tab ? tab + 1 : "no reason";
			return 1;
		}
	}
	return 0;
}

static int
run_check(const char *goldenfile, const char *variantsfile)
{
	char tmpl[] = "/tmp/c47check.XXXXXX";
	char exepath[PATH_MAX];
	uint32_t sz = sizeof(exepath);
	int fd, status = 0, gcount = 0, acount = 0, diffs = 0, nvariants = 0;
	int vcount = 0;
	char **variants = NULL;
	pid_t pid;

	if (_NSGetExecutablePath(exepath, &sz) != 0) {
		P("C47-CHECK FAIL reason=exe-path");
		return 2;
	}
	{
		char realexe[PATH_MAX];

		if (realpath(exepath, realexe) != NULL)
			snprintf(exepath, sizeof(exepath), "%s", realexe);
	}
	char **golden = read_lines(goldenfile, &gcount);
	if (golden == NULL || gcount == 0) {
		P("C47-CHECK FAIL reason=golden-unreadable file=%s", goldenfile);
		return 2;
	}
	if (variantsfile != NULL && *variantsfile != '\0')
		variants = read_lines(variantsfile, &vcount);
	fd = mkstemp(tmpl);
	if (fd < 0) {
		P("C47-CHECK FAIL reason=mkstemp errno=%d", errno);
		return 2;
	}
	pid = fork();
	if (pid == 0) {
		dup2(fd, STDOUT_FILENO);
		close(fd);
		execl(exepath, exepath, (char *)NULL);
		_exit(127);
	}
	close(fd);
	waitpid(pid, &status, 0);

	char **actual = read_lines(tmpl, &acount);
	unlink(tmpl);
	if (actual == NULL) {
		P("C47-CHECK FAIL reason=no-output status=%d", status);
		return 2;
	}
	for (int i = 0; i < acount; i++)
		P("%s", actual[i]);

	int *used = calloc((size_t)acount, sizeof(int));
	for (int i = 0; i < gcount; i++) {
		int hit = -1;
		for (int j = 0; j < acount; j++)
			if (!used[j] && strcmp(golden[i], actual[j]) == 0) {
				hit = j;
				break;
			}
		if (hit >= 0) {
			used[hit] = 1;
			continue;
		}
		const char *reason = NULL;
		if (match_variant(variants, vcount, golden[i], &reason)) {
			size_t nl = check_name_len(golden[i]);
			int vhit = -1;

			for (int j = 0; j < acount; j++)
				if (!used[j] && check_name_len(actual[j]) == nl &&
				    strncmp(actual[j], golden[i], nl) == 0 &&
				    actual[j][nl] == ':') {
					vhit = j;
					break;
				}
			if (vhit >= 0) {
				used[vhit] = 1;
				P("C47-VARIANT %s [%s]", actual[vhit], reason);
			} else {
				P("C47-VARIANT absent %.*s [%s]", (int)nl,
				    golden[i], reason);
			}
			nvariants++;
			continue;
		}
		P("C47-DIFF missing: %s", golden[i]);
		diffs++;
	}
	for (int j = 0; j < acount; j++)
		if (!used[j]) {
			P("C47-DIFF guest-only: %s", actual[j]);
			diffs++;
		}
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		P("C47-DIFF child-status: %d", status);
		diffs++;
	}
	if (diffs == 0)
		P("C47-CHECK PASS n=%d variants=%d", gcount, nvariants);
	else
		P("C47-CHECK FAIL diffs=%d golden=%d guest=%d", diffs,
		    gcount, acount);
	return diffs == 0 ? 0 : 1;
}

int
main(int argc, char **argv)
{
	char buf[1024];
	int m[8];

	if (argc > 2 && strcmp(argv[1], "--check") == 0)
		return run_check(argv[2], argc > 3 ? argv[3] : NULL);

	/* ---- gai_strerror strings ---- */
	{
		static const int codes[] = { EAI_ADDRFAMILY, EAI_AGAIN, EAI_BADFLAGS,
			EAI_FAIL, EAI_FAMILY, EAI_MEMORY, EAI_NODATA, EAI_NONAME,
			EAI_SERVICE, EAI_SOCKTYPE, EAI_SYSTEM, EAI_BADHINTS,
			EAI_PROTOCOL, EAI_OVERFLOW, 12345 };

		for (size_t i = 0; i < sizeof codes / sizeof codes[0]; i++)
			P("gai_strerror.%d=%s", codes[i], gai_strerror(codes[i]));
	}

	/* ---- getaddrinfo matrix ---- */
	ga("localhost", "localhost", NULL, 0, 0, 0, 0);
	ga("localhost-stream-http", "localhost", "http", 0, SOCK_STREAM, 0, 0);
	ga("localhost-dgram-domain", "localhost", "domain", 0, SOCK_DGRAM, 0, 0);
	ga("localhost-raw-http", "localhost", "http", 0, SOCK_RAW, 0, 0);
	ga("localhost-tcp-http", "localhost", "http", 0, SOCK_STREAM, IPPROTO_TCP, 0);
	ga("localhost-udp-http", "localhost", "http", 0, SOCK_DGRAM, IPPROTO_UDP, 0);
	ga("localhost-mismatch", "localhost", "http", 0, SOCK_DGRAM, IPPROTO_TCP, 0);
	ga("localhost-in6", "localhost", NULL, AF_INET6, 0, 0, 0);
	ga("localhost-in4", "localhost", NULL, AF_INET, 0, 0, 0);
	ga("passive-null", NULL, "http", 0, 0, 0, AI_PASSIVE);
	ga("passive-null-null", NULL, NULL, 0, 0, 0, AI_PASSIVE);
	ga("null-null", NULL, NULL, 0, 0, 0, 0);
	ga("empty-node", "", NULL, 0, 0, 0, 0);
	ga("empty-service", "localhost", "", 0, 0, 0, 0);
	ga("numeric-v4", "127.0.0.1", NULL, 0, 0, 0, AI_NUMERICHOST);
	ga("numeric-v6", "::1", NULL, 0, 0, 0, AI_NUMERICHOST);
	ga("numeric-v4-serv", "127.0.0.1", "80", 0, 0, 0,
	    AI_NUMERICHOST | AI_NUMERICSERV);
	ga("numerichost-nonnum", "not-an-ip", NULL, 0, 0, 0, AI_NUMERICHOST);
	ga("numericserv-name", "localhost", "http", 0, 0, 0, AI_NUMERICSERV);
	ga("bad-flags", "localhost", NULL, 0, 0, 0, 0x80000000);
	ga("bad-flags2", "localhost", NULL, 0, 0, 0, 0x8);
	ga("bad-family", "localhost", NULL, 12345, 0, 0, 0);
	ga("bad-socktype", "localhost", NULL, 0, 12345, 0, 0);
	ga("bad-protocol", "localhost", NULL, 0, 0, 12345, 0);
	ga("unknown-service", "localhost", "nosuchservice", 0, 0, 0, 0);
	ga("v4mapped", "127.0.0.1", NULL, AF_INET6, 0, 0,
	    AI_NUMERICHOST | AI_V4MAPPED);
	ga("v4mapped-all", "127.0.0.1", NULL, AF_INET6, 0, 0,
	    AI_NUMERICHOST | AI_V4MAPPED | AI_ALL);
	ga("addrconfig", "localhost", NULL, 0, 0, 0, AI_ADDRCONFIG);
	ga("canonname", "localhost", NULL, 0, 0, 0, AI_CANONNAME);
	freeaddrinfo(NULL);
	P("freeaddrinfo.null ok=1");

	/* ---- gethostbyname / gethostbyaddr ---- */
	hbn("localhost", "localhost", 0);
	hbn("localhost-in4", "localhost", AF_INET);
	hbn("localhost-in6", "localhost", AF_INET6);
	hbn("numeric", "127.0.0.1", 0);
	hbn("empty", "", 0);
	hbn("bad-family", "localhost", 12345);
	{
		struct in_addr a4;

		inet_pton(AF_INET, "127.0.0.1", &a4);
		hba("v4", &a4, sizeof a4, AF_INET);
		hba("v4-badlen", &a4, 3, AF_INET);
		hba("v4-badtype", &a4, sizeof a4, 12345);
	}
	{
		struct in6_addr a6;

		inet_pton(AF_INET6, "::1", &a6);
		hba("v6", &a6, sizeof a6, AF_INET6);
	}
	{
		static const int codes[] = { 1, 2, 3, 4, 99 };

		for (size_t i = 0; i < sizeof codes / sizeof codes[0]; i++)
			P("hstrerror.%d=%s", codes[i], hstrerror(codes[i]));
	}

	/* ---- services / protocols ---- */
	servname("http-tcp", "http", "tcp", 1);
	servname("http-udp", "http", "udp", 1);
	servname("http-null", "http", NULL, 0);
	servname("domain-udp", "domain", "udp", 1);
	servname("ssh-tcp", "ssh", "tcp", 1);
	servname("ftp-tcp", "ftp", "tcp", 1);
	servname("unknown", "nosuchservice", "tcp", 1);
	servname("http-badproto", "http", "nosuchproto", 0);
	servport("80-tcp", 80, "tcp", 1);
	servport("80-udp", 80, "udp", 1);
	servport("80-null", 80, NULL, 0);
	servport("53-udp", 53, "udp", 1);
	servport("22-tcp", 22, "tcp", 1);
	servport("0-tcp", 0, "tcp", 1);
	servport("80-badproto", 80, "nosuchproto", 1);
	protoname("tcp", "tcp");
	protoname("udp", "udp");
	protoname("icmp", "icmp");
	protoname("unknown", "nosuchproto");
	{
		struct protoent *pe = getprotobynumber(6);
		char pname[64];

		if (pe != NULL)
			snprintf(pname, sizeof pname, "%s", pe->p_name);
		P("proto.number-6 found=%d name=%s", pe != NULL,
		    pe != NULL ? pname : "-");
	}

	/* ---- ifaddrs ---- */
	{
		struct ifaddrs *ifa = NULL, *i;
		int rc, n = 0, inet = 0, inet6 = 0, link = 0, loop = 0;
		int bad_name = 0, bad_salen = 0, inet_no_netmask = 0;
		int bad_netmask = 0;
		int loop_inet = 0, loop_mask = 0, loop_dst = 0;
		char loop_name[IFNAMSIZ] = "";

		errno = 0;
		rc = getifaddrs(&ifa);
		P("ifaddrs.rc=%d", rc);
		for (i = ifa; i != NULL; i = i->ifa_next) {
			n++;
			if (i->ifa_name == NULL || i->ifa_name[0] == '\0')
				bad_name++;
			if (i->ifa_flags & IFF_LOOPBACK) {
				loop++;
				if (i->ifa_name != NULL)
					snprintf(loop_name, sizeof loop_name, "%s",
					    i->ifa_name);
			}
			if (i->ifa_addr != NULL) {
				switch (i->ifa_addr->sa_family) {
				case AF_INET: {
					struct sockaddr_in *sin =
					    (struct sockaddr_in *)i->ifa_addr;

					inet++;
					if (i->ifa_addr->sa_len !=
					    sizeof(struct sockaddr_in))
						bad_salen++;
					if (i->ifa_netmask == NULL)
						inet_no_netmask++;
					else if (i->ifa_netmask->sa_family != AF_INET)
						bad_netmask++;
					if ((i->ifa_flags & IFF_LOOPBACK) &&
					    ntohl(sin->sin_addr.s_addr) ==
					    0x7f000001) {
						loop_inet = 1;
						if (i->ifa_netmask != NULL &&
						    ntohl(((struct sockaddr_in *)
						    i->ifa_netmask)->sin_addr.s_addr)
						    == 0xff000000)
							loop_mask = 1;
						if (i->ifa_dstaddr != NULL)
							loop_dst = 1;
					}
					break;
				}
				case AF_INET6:
					inet6++;
					if (i->ifa_addr->sa_len !=
					    sizeof(struct sockaddr_in6))
						bad_salen++;
					break;
				case AF_LINK:
					link++;
					break;
				default:
					break;
				}
			}
		}
		P("ifaddrs.n>=1=%d", n >= 1);
		P("ifaddrs.inet>=1=%d", inet >= 1);
		P("ifaddrs.inet6>=1=%d", inet6 >= 1);
		P("ifaddrs.link>=1=%d", link >= 1);
		P("ifaddrs.loop>=1=%d", loop >= 1);
		P("ifaddrs.loop_inet=%d", loop_inet);
		P("ifaddrs.loop_mask=%d", loop_mask);
		P("ifaddrs.loop_dstaddr=%d", loop_dst);
		P("ifaddrs.bad_name=%d", bad_name);
		P("ifaddrs.bad_salen=%d", bad_salen);
		P("ifaddrs.inet_no_netmask=%d", inet_no_netmask);
		P("ifaddrs.bad_netmask=%d", bad_netmask);
		P("ifaddrs.loop_index=%d", if_nametoindex(loop_name));
		{
			char nb[IFNAMSIZ];

			memset(nb, 0, sizeof nb);
			P("ifaddrs.index1_name=%d",
			    if_indextoname(1, nb) != NULL &&
			    strcmp(nb, loop_name) == 0);
		}
		freeifaddrs(ifa);
		errno = 0;
		rc = getifaddrs(&ifa);
		P("ifaddrs.reget rc=%d", rc);
		freeifaddrs(ifa);
		freeifaddrs(NULL);
		P("ifaddrs.free_null ok=1");
	}
	{
		struct if_nameindex *ni = if_nameindex();
		int n = 0, term = 0;

		if (ni != NULL) {
			while (ni[n].if_index != 0 || ni[n].if_name != NULL)
				n++;
			term = ni[n].if_index == 0 && ni[n].if_name == NULL;
		}
		P("if_nameindex.n>=1=%d terminated=%d first_index=%d", n >= 1,
		    term, ni != NULL && n >= 1 ? ni[0].if_index : -1);
		if_freenameindex(ni);
	}

	/* ---- users and groups ---- */
	{
		struct passwd *pw;

		errno = 0;
		pw = getpwnam("root");
		if (pw != NULL)
			P("pwnam.root uid=%u gid=%u name=%s dir_abs=%d gecos=[%s] shell_sh=%d",
			    pw->pw_uid, pw->pw_gid, pw->pw_name,
			    pw->pw_dir != NULL && pw->pw_dir[0] == '/',
			    pw->pw_gecos ? pw->pw_gecos : "",
			    pw->pw_shell != NULL &&
			    strcmp(pw->pw_shell + strlen(pw->pw_shell) - 2, "sh") == 0);
		else
			P("pwnam.root null=1 errno=%d", errno);
		errno = 0;
		pw = getpwuid(0);
		if (pw != NULL)
			P("pwuid.0 uid=%u name=%s", pw->pw_uid, pw->pw_name);
		else
			P("pwuid.0 null=1 errno=%d", errno);
		errno = 0;
		pw = getpwnam("nosuchuser");
		P("pwnam.missing null=%d errno=%d", pw == NULL, errno);
		errno = 0;
		pw = getpwnam("");
		P("pwnam.empty null=%d errno=%d", pw == NULL, errno);
		errno = 0;
		pw = getpwuid((uid_t)-1);
		P("pwuid.max null=%d errno=%d", pw == NULL, errno);
	}
	{
		struct passwd pwd, *res = NULL;
		int rc;

		errno = 0;
		res = NULL;
		rc = getpwnam_r("root", &pwd, buf, sizeof buf, &res);
		P("pwnam_r.ok rc=%d found=%d uid=%u", rc, res != NULL,
		    res ? res->pw_uid : 0);
		errno = 0;
		res = NULL;
		rc = getpwnam_r("root", &pwd, buf, 4, &res);
		P("pwnam_r.tiny rc=%d resnull=%d", rc, res == NULL);
		errno = 0;
		res = NULL;
		rc = getpwnam_r("root", &pwd, NULL, 100, &res);
		P("pwnam_r.nullbuf rc=%d resnull=%d", rc, res == NULL);
		errno = 0;
		res = NULL;
		rc = getpwnam_r("nosuchuser", &pwd, buf, sizeof buf, &res);
		P("pwnam_r.missing rc=%d resnull=%d", rc, res == NULL);
	}
	{
		struct group *gr;
		struct group grp, *res = NULL;
		char gbuf[1024];
		int rc;

		errno = 0;
		gr = getgrnam("wheel");
		if (gr != NULL) {
			int members = 0;

			for (char **p = gr->gr_mem; p != NULL && *p != NULL; p++)
				members++;
			P("grnam.wheel gid=%u name=%s members>=1=%d",
			    gr->gr_gid, gr->gr_name, members >= 1);
		} else
			P("grnam.wheel null=1 errno=%d", errno);
		errno = 0;
		gr = getgrgid(0);
		P("grgid.0 name=%s", gr ? gr->gr_name : "(null)");
		errno = 0;
		gr = getgrnam("nosuchgroup");
		P("grnam.missing null=%d errno=%d", gr == NULL, errno);
		errno = 0;
		res = NULL;
		rc = getgrnam_r("wheel", &grp, gbuf, sizeof gbuf, &res);
		P("grnam_r.ok rc=%d found=%d gid=%u", rc, res != NULL,
		    res ? res->gr_gid : 0);
		errno = 0;
		res = NULL;
		rc = getgrnam_r("wheel", &grp, gbuf, 4, &res);
		P("grnam_r.tiny rc=%d resnull=%d", rc, res == NULL);
	}
	{
		gid_t g[64];
		int n, rc;

		n = getgroups(0, NULL);
		P("groups.count_ge0=%d fits=%d", n >= 0, n >= 0 && n <= 64);
		if (n >= 0 && n <= 64)
			P("groups.fill=%d", getgroups(n, g) == n);
		P("groups.zero_eq_count=%d", getgroups(0, g) == n);
		{
			int gl[64], ng = 64, has0 = 0;

			memset(gl, 0, sizeof gl);
			errno = 0;
			rc = getgrouplist("root", 0, gl, &ng);
			for (int i = 0; i < ng && i < 64; i++)
				if (gl[i] == 0)
					has0 = 1;
			P("grouplist.root rc_ok=%d has0=%d ng_ge1=%d",
			    rc == 0, has0, ng >= 1);
		}
	}

	/* ---- sysctl names ---- */
	mib("kern.ostype");
	mib("kern.osversion");
	mib("hw.machine");
	mib("hw.ncpu");
	mib("hw.pagesize");
	mib("net.inet.ip.forwarding");
	mib("net.inet.tcp.keepidle");
	mib("net.inet.udp.maxdgram");
	mib("net.link.generic.system.ifcount");
	mib("kern.nosuchsysctl");
	memcpy(m, (int[]){ CTL_KERN, KERN_OSTYPE }, sizeof(int[2]));
	sysctl_str("kern.ostype", m, 2, 1);
	memcpy(m, (int[]){ CTL_KERN, KERN_OSVERSION }, sizeof(int[2]));
	sysctl_str("kern.osversion", m, 2, 0);
	memcpy(m, (int[]){ CTL_HW, HW_MACHINE }, sizeof(int[2]));
	sysctl_str("hw.machine", m, 2, 1);
	memcpy(m, (int[]){ CTL_HW, HW_PAGESIZE }, sizeof(int[2]));
	sysctl_int("hw.pagesize", m, 2, 0);
	memcpy(m, (int[]){ CTL_NET, PF_INET, IPPROTO_IP, IPCTL_FORWARDING },
	    sizeof(int[4]));
	sysctl_int("net.inet.ip.forwarding", m, 4, 1);
	memcpy(m, (int[]){ CTL_KERN, 99999 }, sizeof(int[2]));
	{
		char v[16];
		size_t vl = sizeof v;

		errno = 0;
		{
			int rc = sysctl(m, 2, v, &vl, NULL, 0);

			P("sysctl.bad_mib rc=%d errno_set=%d", rc, errno != 0);
		}
	}
	{
		char v[64];
		size_t vl = sizeof v;

		int rc;

		memset(v, 0, sizeof v);
		errno = 0;
		rc = sysctlbyname("kern.ostype", v, &vl, NULL, 0);
		P("sysctlbyname.kern.ostype rc=%d value=%s", rc, v);
	}

	/* ---- resolver file (/etc/resolv.conf) ----
	 * Raw file facts: the resolver state API (_res/res_init) lives in
	 * libresolv.9.dylib, which the guest does not ship (see Docs/compat/C47.md);
	 * the file itself is what libinfo's DNS modules are configured from. */
	{
		FILE *f = fopen("/etc/resolv.conf", "r");
		char line[256];
		int ns = 0, bad_ns = 0, other = 0, seen = 0;

		P("resolv.exists=%d", f != NULL);
		if (f != NULL) {
			while (fgets(line, sizeof line, f) != NULL) {
				char *p = line, *tok, *addr;
				char a4[16], a6[16];

				seen++;
				while (*p == ' ' || *p == '\t')
					p++;
				if (*p == '#' || *p == ';' || *p == '\n' || *p == '\0')
					continue;
				tok = strtok(p, " \t\n");
				if (tok == NULL)
					continue;
				if (strcmp(tok, "nameserver") == 0) {
					addr = strtok(NULL, " \t\n");
					ns++;
					if (addr == NULL ||
					    (inet_pton(AF_INET, addr, a4) != 1 &&
					    inet_pton(AF_INET6, addr, a6) != 1))
						bad_ns++;
				} else
					other++;
			}
			fclose(f);
		}
		P("resolv.lines_ge1=%d", seen >= 1);
		P("resolv.nameservers_ge1=%d", ns >= 1);
		P("resolv.all_nameservers_parse=%d", ns >= 1 && bad_ns == 0);
		P("resolv.other_directives_ge0=%d", other >= 0);
	}

	P("C47-BEGIN checks done");
	return 0;
}
