/* SPDX-License-Identifier: MPL-2.0 */
/*
 * C84-lookupprobe: differential netdb/libresolv lookup parity probe.
 *
 * Runs unchanged on the macOS host and in the ravynOS arm64 guest; every
 * "C84 " line must match. "C84-INFO " lines are environment (config-derived
 * resolver fields, resolv.conf contents) filtered by C84-gate. Loopback and
 * file lookups only; no external network names are resolved.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <resolv.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int g_fail;

static void P(const char *fmt, ...)
{
	va_list ap;

	fputs("C84 ", stdout);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	fputc('\n', stdout);
	fflush(stdout);
}

static void INFO(const char *fmt, ...)
{
	va_list ap;

	fputs("C84-INFO ", stdout);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	fputc('\n', stdout);
	fflush(stdout);
}

static void CHK(const char *name, int ok)
{
	if (!ok)
		g_fail++;
	P("CHK %s %s", name, ok ? "PASS" : "FAIL");
}

static const char *gai_name(int rc)
{
	switch (rc) {
	case 0: return "OK";
	case EAI_AGAIN: return "EAI_AGAIN";
	case EAI_BADFLAGS: return "EAI_BADFLAGS";
	case EAI_FAIL: return "EAI_FAIL";
	case EAI_FAMILY: return "EAI_FAMILY";
	case EAI_MEMORY: return "EAI_MEMORY";
	case EAI_NODATA: return "EAI_NODATA";
	case EAI_NONAME: return "EAI_NONAME";
	case EAI_SERVICE: return "EAI_SERVICE";
	case EAI_SOCKTYPE: return "EAI_SOCKTYPE";
	case EAI_SYSTEM: return "EAI_SYSTEM";
#ifdef EAI_OVERFLOW
	case EAI_OVERFLOW: return "EAI_OVERFLOW";
#endif
#ifdef EAI_ADDRFAMILY
	case EAI_ADDRFAMILY: return "EAI_ADDRFAMILY";
#endif
#ifdef EAI_BADHINTS
	case EAI_BADHINTS: return "EAI_BADHINTS";
#endif
#ifdef EAI_PROTOCOL
	case EAI_PROTOCOL: return "EAI_PROTOCOL";
#endif
	default: return "EAI_OTHER";
	}
}

static void hostent_case(const char *tag, struct hostent *h)
{
	int e = h_errno, i;

	if (h == NULL) {
		P("GH %s NULL h_errno=%d", tag, e);
		return;
	}
	P("GH %s name=%s type=%d len=%d", tag, h->h_name ? h->h_name : "(null)",
	    h->h_addrtype, h->h_length);
	if (h->h_aliases != NULL)
		for (i = 0; h->h_aliases[i] != NULL; i++)
			P("GH %s alias=%s", tag, h->h_aliases[i]);
	if (h->h_addr_list != NULL)
		for (i = 0; h->h_addr_list[i] != NULL; i++) {
			char b[INET6_ADDRSTRLEN] = "-";

			if (h->h_addrtype == AF_INET && h->h_length == 4)
				inet_ntop(AF_INET, h->h_addr_list[i], b, sizeof b);
			else if (h->h_addrtype == AF_INET6 && h->h_length == 16)
				inet_ntop(AF_INET6, h->h_addr_list[i], b, sizeof b);
			P("GH %s addr=%s", tag, b);
		}
	P("GH %s h_errno=%d", tag, e);
}

static void ghb(const char *tag, const char *name)
{
	h_errno = 0;
	hostent_case(tag, gethostbyname(name));
}

static void ghb2(const char *tag, const char *name, int af)
{
	h_errno = 0;
	hostent_case(tag, gethostbyname2(name, af));
}

static void ghba4(const char *tag, const char *text, socklen_t len, int type)
{
	unsigned char buf[16];
	struct in_addr a;

	memset(buf, 0, sizeof buf);
	if (inet_pton(AF_INET, text, &a) == 1)
		memcpy(buf, &a, sizeof a);
	h_errno = 0;
	hostent_case(tag, gethostbyaddr(buf, len, type));
}

static void ghba6(const char *tag, const char *text)
{
	struct in6_addr a;

	memset(&a, 0, sizeof a);
	inet_pton(AF_INET6, text, &a);
	h_errno = 0;
	hostent_case(tag, gethostbyaddr(&a, sizeof a, AF_INET6));
}

static void serv_name(const char *tag, const char *name, const char *proto)
{
	struct servent *s = getservbyname(name, proto);
	int i;

	if (s == NULL) {
		P("SBN %s NULL", tag);
		return;
	}
	P("SBN %s name=%s port=%d proto=%s", tag, s->s_name,
	    ntohs(s->s_port), s->s_proto ? s->s_proto : "(null)");
	if (s->s_aliases != NULL)
		for (i = 0; s->s_aliases[i] != NULL; i++)
			P("SBN %s alias=%s", tag, s->s_aliases[i]);
}

static void serv_port(const char *tag, int port, const char *proto)
{
	struct servent *s = getservbyport(port, proto);
	int i;

	if (s == NULL) {
		P("SBP %s NULL", tag);
		return;
	}
	P("SBP %s name=%s port=%d proto=%s", tag, s->s_name,
	    ntohs(s->s_port), s->s_proto ? s->s_proto : "(null)");
	if (s->s_aliases != NULL)
		for (i = 0; s->s_aliases[i] != NULL; i++)
			P("SBP %s alias=%s", tag, s->s_aliases[i]);
}

static void proto_name(const char *tag, const char *name)
{
	struct protoent *p = getprotobyname(name);
	int i;

	if (p == NULL) {
		P("PBN %s NULL", tag);
		return;
	}
	P("PBN %s name=%s num=%d", tag, p->p_name, p->p_proto);
	if (p->p_aliases != NULL)
		for (i = 0; p->p_aliases[i] != NULL; i++)
			P("PBN %s alias=%s", tag, p->p_aliases[i]);
}

static void proto_num(const char *tag, int num)
{
	struct protoent *p = getprotobynumber(num);
	int i;

	if (p == NULL) {
		P("PBNUM %s NULL", tag);
		return;
	}
	P("PBNUM %s name=%s num=%d", tag, p->p_name, p->p_proto);
	if (p->p_aliases != NULL)
		for (i = 0; p->p_aliases[i] != NULL; i++)
			P("PBNUM %s alias=%s", tag, p->p_aliases[i]);
}

static void gai_case(const char *tag, const char *node, const char *serv,
    int family, int type, int proto, int flags)
{
	struct addrinfo hints, *res = NULL, *ai;
	char *lines[32];
	int n = 0, rc, i;

	memset(&hints, 0, sizeof hints);
	hints.ai_family = family;
	hints.ai_socktype = type;
	hints.ai_protocol = proto;
	hints.ai_flags = flags;
	errno = 0;
	rc = getaddrinfo(node, serv, &hints, &res);
	P("GAI %s rc=%d gai=%s", tag, rc, gai_name(rc));
	if (rc != 0) {
		if (res != NULL)
			freeaddrinfo(res);
		return;
	}
	for (ai = res; ai != NULL && n < 32; ai = ai->ai_next) {
		char b[INET6_ADDRSTRLEN] = "-", buf[256];
		unsigned port = 0;

		if (ai->ai_family == AF_INET && ai->ai_addr != NULL) {
			inet_ntop(AF_INET,
			    &((struct sockaddr_in *)ai->ai_addr)->sin_addr,
			    b, sizeof b);
			port = ntohs(((struct sockaddr_in *)ai->ai_addr)->sin_port);
		} else if (ai->ai_family == AF_INET6 && ai->ai_addr != NULL) {
			inet_ntop(AF_INET6,
			    &((struct sockaddr_in6 *)ai->ai_addr)->sin6_addr,
			    b, sizeof b);
			port = ntohs(((struct sockaddr_in6 *)ai->ai_addr)->sin6_port);
		}
		snprintf(buf, sizeof buf, "GAI %s res f=%d t=%d p=%d addr=%s port=%u canon=%s",
		    tag, ai->ai_family, ai->ai_socktype, ai->ai_protocol, b, port,
		    ai->ai_canonname ? ai->ai_canonname : "-");
		lines[n++] = strdup(buf);
	}
	for (i = 0; i < n; i++)
		for (int j = i + 1; j < n; j++)
			if (strcmp(lines[i], lines[j]) > 0) {
				char *t = lines[i];

				lines[i] = lines[j];
				lines[j] = t;
			}
	for (i = 0; i < n; i++) {
		P("%s", lines[i] + 4);
		free(lines[i]);
	}
	if (res != NULL)
		freeaddrinfo(res);
}

static void files_case(void)
{
	int hosts = access("/etc/hosts", R_OK) == 0;
	int services = access("/etc/services", R_OK) == 0;
	int protocols = access("/etc/protocols", R_OK) == 0;
	int resolv = access("/etc/resolv.conf", R_OK) == 0;

	P("FILES hosts=%d services=%d protocols=%d resolv=%d", hosts, services,
	    protocols, resolv);
	CHK("files.hosts", hosts);
	CHK("files.services", services);
	CHK("files.protocols", protocols);
	CHK("files.resolv", resolv);
	{
		FILE *f = fopen("/etc/resolv.conf", "r");
		char line[256];
		int n = 0;

		INFO("resolv-ns begin");
		if (f != NULL) {
			while (fgets(line, sizeof line, f) != NULL && n < 8) {
				char *p = line, *e;

				while (*p == ' ' || *p == '\t')
					p++;
				if (strncmp(p, "nameserver", 10) != 0)
					continue;
				p += 10;
				while (*p == ' ' || *p == '\t')
					p++;
				e = p + strlen(p);
				while (e > p && (e[-1] == '\n' || e[-1] == '\r' ||
				    e[-1] == ' ' || e[-1] == '\t'))
					*--e = '\0';
				INFO("resolv-ns[%d]=%s", n++, p);
			}
			fclose(f);
		}
		INFO("resolv-ns count=%d", n);
	}
}

static void res_case(void)
{
	int rc, i;

	errno = 0;
	rc = res_init();
	P("RES rc=%d retry=%d options=0x%lx", rc, _res.retry,
	    (unsigned long)_res.options);
	for (i = 0; i < 2 && i < _res.nscount; i++) {
		char b[64] = "-";

		inet_ntop(AF_INET, &_res.nsaddr_list[i].sin_addr, b, sizeof b);
		P("RES ns%d=%s port=%u", i, b,
		    ntohs(_res.nsaddr_list[i].sin_port));
	}
	INFO("res nscount=%d retrans=%d defdname=%s dnsrch0=%s h_errno=%d",
	    _res.nscount, _res.retrans, _res.defdname[0] ? _res.defdname : "-",
	    _res.dnsrch[0] ? _res.dnsrch[0] : "-", _res.res_h_errno);
	CHK("res.rc", rc == 0);
}

int main(void)
{
	alarm(600);
	files_case();

	ghb("localhost", "localhost");
	ghb("num4", "127.0.0.1");
	ghb("num4-short", "127.1");
	ghb("broadcasthost", "broadcasthost");
	ghb("empty", "");
	ghb("nosuch-single", "nosuchhostc84xyz");
	ghb2("localhost-v6", "localhost", AF_INET6);
	ghb2("localhost-v4", "localhost", AF_INET);
	ghb2("localhost-unspec", "localhost", AF_UNSPEC);
	ghba4("v4-loop", "127.0.0.1", 4, AF_INET);
	ghba6("v6-loop", "::1");
	ghba4("v4-bcast", "255.255.255.255", 4, AF_INET);
	ghba4("v4-miss", "1.2.3.4", 4, AF_INET);
	ghba4("v4-shortlen", "127.0.0.1", 3, AF_INET);
	ghba4("v4-as-v6", "127.0.0.1", 16, AF_INET6);

	serv_name("http-tcp", "http", "tcp");
	serv_name("www-tcp", "www", "tcp");
	serv_name("HTTP-TCP", "HTTP", "TCP");
	serv_name("Http-tcp", "Http", "tcp");
	serv_name("http-TCP", "http", "TCP");
	serv_name("http-null", "http", NULL);
	serv_name("http-udp", "http", "udp");
	serv_name("ssh-tcp", "ssh", "tcp");
	serv_name("domain-null", "domain", NULL);
	serv_name("nosuch", "nosuchservc84", "tcp");
	serv_name("empty", "", "tcp");
	serv_port("80-tcp", htons(80), "tcp");
	serv_port("80-null", htons(80), NULL);
	serv_port("80-hostorder", 80, "tcp");
	serv_port("0-tcp", htons(0), "tcp");
	serv_port("22-udp", htons(22), "udp");
	serv_port("65000-tcp", htons(65000), "tcp");

	proto_name("tcp", "tcp");
	proto_name("TCP", "TCP");
	proto_name("ip", "ip");
	proto_name("icmp", "icmp");
	proto_name("UDP", "UDP");
	proto_name("nosuch", "nosuchprotoc84");
	proto_name("empty", "");
	proto_num("6", 6);
	proto_num("0", 0);
	proto_num("17", 17);
	proto_num("1", 1);
	proto_num("9999", 9999);
	proto_num("neg1", -1);

	res_case();

	gai_case("v4mapped", "127.0.0.1", "80", AF_INET6, SOCK_STREAM, 0, AI_V4MAPPED);
	gai_case("all-v4mapped", "127.0.0.1", "80", AF_INET6, SOCK_STREAM, 0, AI_ALL | AI_V4MAPPED);
	gai_case("addrconfig-v4", "127.0.0.1", "80", AF_UNSPEC, SOCK_STREAM, 0, AI_ADDRCONFIG);
	gai_case("addrconfig-localhost", "localhost", "80", AF_UNSPEC, SOCK_STREAM, 0, AI_ADDRCONFIG);
	gai_case("localhost-unspec", "localhost", "80", AF_UNSPEC, SOCK_STREAM, 0, 0);
	gai_case("localhost-v4", "localhost", "80", AF_INET, SOCK_STREAM, 0, 0);
	gai_case("localhost-v6", "localhost", "80", AF_INET6, SOCK_STREAM, 0, 0);
	gai_case("localhost-canon", "localhost", "80", AF_INET, SOCK_STREAM, 0, AI_CANONNAME);
	gai_case("passive-empty", "", "80", AF_UNSPEC, SOCK_STREAM, 0, AI_PASSIVE);
	gai_case("passive-null", NULL, "80", AF_UNSPEC, SOCK_STREAM, 0, AI_PASSIVE);
	gai_case("nonpassive-null", NULL, "80", AF_UNSPEC, SOCK_STREAM, 0, 0);
	gai_case("v6-v4mapped", "::1", "80", AF_UNSPEC, SOCK_STREAM, 0, AI_V4MAPPED);
	gai_case("badflags", "127.0.0.1", "80", AF_UNSPEC, SOCK_STREAM, 0, 0x80000000);
	gai_case("numerichost-localhost", "localhost", "80", AF_UNSPEC, 0, 0, AI_NUMERICHOST);
	gai_case("numericserv-080", "127.0.0.1", "080", AF_INET, SOCK_STREAM, 0, AI_NUMERICSERV);
	gai_case("serv-080", "127.0.0.1", "080", AF_INET, SOCK_STREAM, 0, 0);
	gai_case("serv-99999", "127.0.0.1", "99999", AF_INET, SOCK_STREAM, 0, 0);
	gai_case("serv-neg", "127.0.0.1", "-1", AF_INET, SOCK_STREAM, 0, 0);
	gai_case("empty-node", "", "80", AF_INET, SOCK_STREAM, 0, 0);
	gai_case("empty-serv", "127.0.0.1", "", AF_INET, SOCK_STREAM, 0, 0);
	gai_case("proto-udp", "127.0.0.1", "53", AF_INET, SOCK_DGRAM, IPPROTO_UDP, 0);
	gai_case("proto-mismatch", "127.0.0.1", "53", AF_INET, SOCK_STREAM, IPPROTO_UDP, 0);
	gai_case("type0-proto0", "127.0.0.1", "80", AF_INET, 0, 0, 0);
	gai_case("canon-numeric", "127.0.0.1", "80", AF_INET, SOCK_STREAM, 0, AI_CANONNAME | AI_NUMERICHOST);

	P("DONE fail=%d", g_fail);
	return g_fail ? 1 : 0;
}
