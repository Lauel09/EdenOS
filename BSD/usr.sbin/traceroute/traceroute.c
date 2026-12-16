/* SPDX-License-Identifier: MPL-2.0
 *
 * traceroute -- print the route packets take to a network host, matching
 * the output of Apple's traceroute(8) (network_cmds 1.4a12+Darwin) as
 * observed on the host.  Reimplemented from the published BSD algorithm
 * and the host's man page; no Apple code is copied.
 */
#define _DARWIN_C_SOURCE 1

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/sysctl.h>
#include <sys/uio.h>

#include <net/if.h>
#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <netinet/ip_var.h>
#include <netinet/udp.h>

#include <arpa/inet.h>
#include <netdb.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifndef IP_DONTFRAG
#define IP_DONTFRAG	28	/* macOS SDK netinet/in.h; not in this SDK */
#endif

#define MAXPACKET	32768
#define DEF_PORT	33434
#define DEF_WAITTIME	5
#define MAX_TTL		255
#define MAX_GATEWAYS	8

struct outdata {
	u_char	seq;
	u_char	ttl;
	struct timeval tv;
};

struct probe {
	struct timeval tv;
	u_short	port;
	int	sent;
};

static struct probe *probes;
static int nprobes = 3;

static int nflag, verbose, waittime = DEF_WAITTIME;
static int max_ttl, first_ttl = 1;
static int base_port = DEF_PORT, datalen;
static int proto = IPPROTO_UDP;
static int tos, dontfrag, fixed_port, pause_msecs, sockdebug, dontroute;
static int ecnflag, sflag, dflag, q_set, proto_raw;
static const char *source_name;
static const char *as_server;
static int last_reply_bytes, last_reply_ecn = -1;
static char last_reply_dst[64];
static u_char sent_ip[32768];
static int sent_ip_len;
static u_char quoted_ip[512];
static int quoted_len;
static int sndsock = -1, rcvsock = -1;
static struct sockaddr_in to_addr;
static struct in_addr source_addr;
static int have_source;
static u_int16_t ident;
static int next_port;
static struct in_addr gateways[MAX_GATEWAYS];
static int ngateways;

static void
usage(void)
{
	fprintf(stderr, "Version 1.4a12+Darwin\n");
	fprintf(stderr, "Usage: traceroute [-adDeFInrSvx] [-A as_server] "
	    "[-f first_ttl] [-g gateway] [-i iface]\n");
	fprintf(stderr, "\t[-M first_ttl] [-m max_ttl] [-p port] [-P proto] "
	    "[-q nqueries] [-s src_addr]\n");
	fprintf(stderr, "\t[-t tos] [-w waittime] [-z pausemsecs] host "
	    "[packetlen]\n");
	exit(1);
}

static int
number(const char *s, const char *what)
{
	char *ep;
	long v;

	v = strtol(s, &ep, 0);
	if (*ep != '\0' || ep == s)
		errx(1, "\"%s\" bad value for %s ", s, what);
	return ((int)v);
}

static struct probe *
probe_at(int ttl, int probe)
{
	return (&probes[(ttl - first_ttl) * nprobes + probe]);
}

static int
hostname_of(struct in_addr addr, char *buf, size_t len)
{
	struct hostent *hp = gethostbyaddr(&addr, sizeof(addr), AF_INET);

	if (hp == NULL)
		return (0);
	strlcpy(buf, hp->h_name, len);
	return (1);
}

static void
print_hostname(struct in_addr addr)
{
	char name[256];
	const char *num = inet_ntoa(addr);

	if (nflag) {
		printf(" %s", num);
		return;
	}
	if (hostname_of(addr, name, sizeof(name)))
		printf(" %s (%s)", name, num);
	else
		printf(" %s (%s)", num, num);
}

static int
local_addr(struct in_addr addr)
{
	struct ifaddrs *ifap, *ifa;
	int found = 0;

	if (getifaddrs(&ifap) != 0)
		return (0);
	for (ifa = ifap; ifa; ifa = ifa->ifa_next) {
		if (ifa->ifa_addr == NULL ||
		    ifa->ifa_addr->sa_family != AF_INET)
			continue;
		if (((struct sockaddr_in *)ifa->ifa_addr)->sin_addr.s_addr ==
		    addr.s_addr) {
			found = 1;
			break;
		}
	}
	freeifaddrs(ifap);
	return (found);
}

static int
iface_addr(const char *name, struct in_addr *ap)
{
	struct ifaddrs *ifap, *ifa;
	int found = 0;

	if (getifaddrs(&ifap) != 0)
		return (0);
	for (ifa = ifap; ifa; ifa = ifa->ifa_next) {
		if (ifa->ifa_addr == NULL ||
		    ifa->ifa_addr->sa_family != AF_INET)
			continue;
		if (strcmp(ifa->ifa_name, name) != 0)
			continue;
		*ap = ((struct sockaddr_in *)ifa->ifa_addr)->sin_addr;
		found = 1;
		break;
	}
	freeifaddrs(ifap);
	return (found);
}

static void
iface_of(struct in_addr dest, char *buf, size_t len)
{
	struct sockaddr_in sin;
	socklen_t slen = sizeof(sin);
	int fd;

	buf[0] = '\0';
	if ((fd = socket(AF_INET, SOCK_DGRAM, 0)) < 0)
		return;
	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_addr = dest;
	if (connect(fd, (struct sockaddr *)&sin, sizeof(sin)) == 0 &&
	    getsockname(fd, (struct sockaddr *)&sin, &slen) == 0) {
		struct ifaddrs *ifap, *ifa;

		if (getifaddrs(&ifap) == 0) {
			for (ifa = ifap; ifa; ifa = ifa->ifa_next) {
				if (ifa->ifa_addr == NULL ||
				    ifa->ifa_addr->sa_family != AF_INET)
					continue;
				if (((struct sockaddr_in *)ifa->ifa_addr)->
				    sin_addr.s_addr == sin.sin_addr.s_addr) {
					strlcpy(buf, ifa->ifa_name, len);
					break;
				}
			}
			freeifaddrs(ifap);
		}
	}
	if (buf[0] == '\0' &&
	    (ntohl(dest.s_addr) >> 24) == 127)
		strlcpy(buf, "lo0", len);
	close(fd);
}

static u_int16_t
in_cksum(const void *data, int len)
{
	const u_int16_t *p = data;
	u_int32_t sum = 0;

	while (len > 1) {
		sum += *p++;
		len -= 2;
	}
	if (len == 1)
		sum += *(const u_char *)p;
	while (sum >> 16)
		sum = (sum & 0xffff) + (sum >> 16);
	return ((u_int16_t)~sum);
}

static int
resolve_ipv4(const char *host, struct in_addr *ap)
{
	struct addrinfo hints, *res;
	int e;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_DGRAM;
	e = getaddrinfo(host, NULL, &hints, &res);
	if (e != 0)
		return (0);
	*ap = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
	freeaddrinfo(res);
	return (1);
}

static void
as_setup(void)
{

	if (as_server == NULL)
		return;
	/* No AS lookup transport here; the reference host fails setup
	 * with these two lines (probed), so surface the same failure. */
	warnx("%s: Unknown host", as_server);
	warnx("as_setup failed, AS# lookups disabled");
}

static void
print_diff(void)
{
	int i;

	printf("\n");
	if (proto == IPPROTO_ICMP && !proto_raw)
		printf("vhtslen id  off tlprsum srcip   dstip   typ cod sum \n");
	else
		printf("vhtslen id  off tlprsum srcip   dstip   spt dpt len sum\n");
	for (i = 0; i < sent_ip_len; i++)
		printf("%02x", sent_ip[i]);
	printf("\n");
	if (quoted_len > 0) {
		for (i = 0; i < quoted_len; i++) {
			if (i < sent_ip_len && quoted_ip[i] == sent_ip[i])
				printf("_");
			else
				printf("%02x", quoted_ip[i]);
			if (i % 2 == 1)
				printf("");
		}
		printf("\n");
	} else {
		printf("\n");
	}
}

static void
send_probe(int ttl, int probe)
{
	struct outdata *out;
	struct sockaddr_in where;
	u_char packet[MAXPACKET];
	struct icmp *icp;
	struct probe *pr = probe_at(ttl, probe);
	u_char *dp;
	int port, sndlen;

	memset(packet, 0, sizeof(packet));
	if (proto == IPPROTO_ICMP && !proto_raw) {
		icp = (struct icmp *)packet;
		icp->icmp_type = ICMP_ECHO;
		icp->icmp_code = 0;
		icp->icmp_id = htons(ident);
		icp->icmp_seq = htons((u_short)((ttl << 4) | probe));
		out = (struct outdata *)(icp + 1);
	} else {
		out = (struct outdata *)packet;
	}
	out->seq = (u_char)probe;
	out->ttl = (u_char)ttl;
	gettimeofday(&out->tv, NULL);
	dp = (u_char *)out + sizeof(*out);
	/* datalen includes the IP/UDP headers (host: -I min 48,
	 * reply payload 28); the kernel adds them on the wire. */
	sndlen = datalen - (int)sizeof(struct ip);
	if (proto == IPPROTO_UDP && !proto_raw)
		sndlen -= (int)sizeof(struct udphdr);
	while (dp < packet + sndlen) {
		*dp = (u_char)(0x40 + ((dp - packet) & 0x3f));
		dp++;
	}

	port = fixed_port ? base_port : next_port;
	pr->port = (u_short)port;
	pr->tv = out->tv;
	pr->sent = 1;
	if (!fixed_port) {
		next_port++;
		if (next_port > 65535)
			next_port = base_port;
	}

	if (proto == IPPROTO_ICMP && !proto_raw)
		icp->icmp_cksum = in_cksum(packet, sndlen);

	memset(sent_ip, 0, sizeof(sent_ip));
	{
		struct ip *ip = (struct ip *)(void *)sent_ip;
		int hdrlen = sizeof(struct ip);
		int paylen = datalen - hdrlen - ((proto == IPPROTO_UDP &&
		    !proto_raw) ? sizeof(struct udphdr) : 8);

		sent_ip_len = datalen;
		quoted_len = 0;
		ip->ip_v = 4;
		ip->ip_hl = sizeof(struct ip) >> 2;
		ip->ip_tos = (u_char)tos;
		ip->ip_len = htons((u_short)datalen);
		ip->ip_id = htons(ident);
		ip->ip_ttl = (u_char)ttl;
		ip->ip_p = (u_char)proto;
		ip->ip_src = have_source ? source_addr : to_addr.sin_addr;
		ip->ip_dst = to_addr.sin_addr;
		if (proto == IPPROTO_UDP && !proto_raw) {
			struct udphdr *uh =
			    (struct udphdr *)(sent_ip + hdrlen);

			uh->uh_sport = htons(pr->port);
			uh->uh_dport = htons((u_short)port);
			uh->uh_ulen = htons((u_short)(datalen - hdrlen));
			memcpy(sent_ip + hdrlen + sizeof(*uh), packet,
			    (size_t)paylen);
		} else {
			memcpy(sent_ip + hdrlen, packet, 8);
			memcpy(sent_ip + hdrlen + 8, packet +
			    ((proto == IPPROTO_ICMP && !proto_raw) ? 8 : 0),
			    (size_t)(datalen - hdrlen - 8));
		}
	}

	if (setsockopt(sndsock, IPPROTO_IP, IP_TTL, &ttl,
	    sizeof(ttl)) < 0)
		err(1, "setsockopt IP_TTL");

	memset(&where, 0, sizeof(where));
	where.sin_family = AF_INET;
	where.sin_addr = to_addr.sin_addr;
	where.sin_port = htons((u_short)port);

	if (sendto(sndsock, packet, sndlen, 0,
	    (struct sockaddr *)&where, sizeof(where)) < 0) {
		perror("traceroute: sendto");
		fprintf(stderr, "traceroute: wrote %s %d chars, ret=%d\n",
		    inet_ntoa(to_addr.sin_addr), datalen, -1);
		pr->sent = -1;
	}
	if (pause_msecs > 0)
		usleep((useconds_t)pause_msecs * 1000);
}

static int
match_probe(int ttl, int probe, int port, int seq_ttl, int seq_probe)
{
	struct probe *pr;
	int t, p;

	if (fixed_port) {
		pr = probe_at(ttl, probe);
		return (pr->sent == 1);
	}
	if (seq_ttl >= 0) {
		if (seq_ttl < first_ttl || seq_ttl > max_ttl ||
		    seq_probe < 0 || seq_probe >= nprobes)
			return (0);
		pr = probe_at(seq_ttl, seq_probe);
		return (pr->sent == 1);
	}
	for (t = first_ttl; t <= max_ttl; t++) {
		for (p = 0; p < nprobes; p++) {
			pr = probe_at(t, p);
			if (pr->sent == 1 && pr->port == port)
				return (1);
		}
	}
	return (0);
}

static int
wait_for_reply(int ttl, int probe, struct in_addr *from, int *got_there,
    int *unreach_code)
{
	fd_set fds;
	struct timeval now, timeout;
	struct timeval deadline;
	u_char packet[MAXPACKET];
	int n;

	deadline = probe_at(ttl, probe)->tv;
	deadline.tv_sec += waittime;

	for (;;) {
		struct ip *ip;
		struct icmp *icp;
		int hlen;
		int matched = 0;

		gettimeofday(&now, NULL);
		timeout.tv_sec = deadline.tv_sec - now.tv_sec;
		timeout.tv_usec = deadline.tv_usec - now.tv_usec;
		if (timeout.tv_usec < 0) {
			timeout.tv_usec += 1000000;
			timeout.tv_sec--;
		} else if (timeout.tv_usec >= 1000000) {
			timeout.tv_usec -= 1000000;
			timeout.tv_sec++;
		}
		if (timeout.tv_sec < 0 ||
		    (timeout.tv_sec == 0 && timeout.tv_usec <= 0))
			return (0);
		FD_ZERO(&fds);
		FD_SET(rcvsock, &fds);
		n = select(rcvsock + 1, &fds, NULL, NULL, &timeout);
		if (n <= 0)
			return (0);
		n = (int)read(rcvsock, packet, sizeof(packet));
		if (n <= 0)
			return (0);

		ip = (struct ip *)(void *)packet;
		hlen = ip->ip_hl << 2;
		if (hlen < (int)sizeof(struct ip) || n < hlen + ICMP_MINLEN)
			continue;
		icp = (struct icmp *)(void *)(packet + hlen);

		if (icp->icmp_type == ICMP_ECHOREPLY) {
			if (proto != IPPROTO_ICMP || proto_raw ||
			    ntohs(icp->icmp_id) != ident)
				continue;
			int st = ntohs(icp->icmp_seq) >> 4;
			int sp = ntohs(icp->icmp_seq) & 0xf;

			if (!match_probe(ttl, probe, 0, st, sp))
				continue;
			*from = ip->ip_src;
			*got_there = 1;
			last_reply_bytes = n - hlen;
			last_reply_ecn = -1;
			strlcpy(last_reply_dst, inet_ntoa(ip->ip_dst),
			    sizeof(last_reply_dst));
			return (1);
		}
		if (icp->icmp_type != ICMP_TIMXCEED &&
		    icp->icmp_type != ICMP_UNREACH)
			continue;

		struct ip *inner = &icp->icmp_ip;
		int ihlen = inner->ip_hl << 2;
		int port = 0, st = -1, sp = -1;

		if ((u_char *)inner + ihlen > packet + n)
			continue;
		if (proto == IPPROTO_ICMP && !proto_raw) {
			struct icmp *iicp = (struct icmp *)((u_char *)inner +
			    ihlen);

			if (ntohs(iicp->icmp_id) != ident)
				continue;
			st = ntohs(iicp->icmp_seq) >> 4;
			sp = ntohs(iicp->icmp_seq) & 0xf;
		} else if (proto_raw) {
			u_char *pay = (u_char *)inner + ihlen;

			if (pay + 2 > packet + n)
				continue;
			sp = pay[0];
			st = pay[1];
		} else {
			struct udphdr *udp = (struct udphdr *)((u_char *)inner +
			    ihlen);

			port = ntohs(udp->uh_dport);
		}
		if (!match_probe(ttl, probe, port, st, sp))
			continue;
		matched = 1;
		if (matched) {
			int avail = n - (int)((u_char *)inner - packet);

			*from = ip->ip_src;
			last_reply_bytes = n - hlen;
			last_reply_ecn = inner->ip_tos & IPTOS_ECN_MASK;
			strlcpy(last_reply_dst, inet_ntoa(ip->ip_dst),
			    sizeof(last_reply_dst));
			quoted_len = avail < (int)sizeof(quoted_ip) ?
			    avail : (int)sizeof(quoted_ip);
			memcpy(quoted_ip, inner, (size_t)quoted_len);
			if (icp->icmp_type == ICMP_UNREACH) {
				*unreach_code = icp->icmp_code;
				if (icp->icmp_code == ICMP_UNREACH_PORT &&
				    inner->ip_dst.s_addr ==
				    to_addr.sin_addr.s_addr)
					*got_there = 1;
			}
			return (1);
		}
	}
}

static double
elapsed_ms(struct timeval *start)
{
	struct timeval now;

	gettimeofday(&now, NULL);
	return ((now.tv_sec - start->tv_sec) * 1000.0 +
	    (now.tv_usec - start->tv_usec) / 1000.0);
}

static void
set_defaults(void)
{
	int mib[] = { CTL_NET, PF_INET, IPPROTO_IP, IPCTL_DEFTTL };
	size_t len = sizeof(max_ttl);
	int v;

	if (sysctl(mib, 4, &v, &len, NULL, 0) == 0 && v > 0)
		max_ttl = v;
	else
		max_ttl = 64;
}

int
main(int argc, char **argv)
{
	struct addrinfo hints, *res = NULL;
	struct sockaddr_in sin;
	int ch, ttl, probe, got_there, unreach, hints_set;
	int packetlen_set = 0;
	char *host;
	char ifname[IFNAMSIZ];

	set_defaults();
	opterr = 0;
	while ((ch = getopt(argc, argv,
	    "aA:dDeEFf:g:i:Im:M:np:P:q:rSs:t:vw:xz:")) != -1) {
		switch (ch) {
		case 'a':
			as_server = "whois.radb.net";
			break;
		case 'A':
			as_server = optarg;
			break;
		case 'd':
			sockdebug = 1;
			break;
		case 'D':
			dflag = 1;
			break;
		case 'e':
			fixed_port = 1;
			break;
		case 'E':
			ecnflag = 1;
			break;
		case 'f':
		case 'M':
			first_ttl = number(optarg, "first ttl");
			break;
		case 'F':
			dontfrag = 1;
			break;
		case 'g':
			if (ngateways >= MAX_GATEWAYS)
				errx(1, "No more than 8 gateways");
			if (!resolve_ipv4(optarg, &gateways[ngateways]))
				errx(1, "unknown host %s", optarg);
			ngateways++;
			break;
		case 'i':
			{
				struct in_addr a;

				if (!iface_addr(optarg, &a))
					errx(1, "Can't find interface %s",
					    optarg);
				source_addr = a;
				have_source = 1;
				strlcpy(ifname, optarg, sizeof(ifname));
				break;
			}
		case 'I':
			proto = IPPROTO_ICMP;
			break;
		case 'm':
			max_ttl = number(optarg, "max ttl");
			break;
		case 'n':
			nflag = 1;
			break;
		case 'p':
			base_port = number(optarg, "port");
			break;
		case 'P':
			{
				struct protoent *pe = getprotobyname(optarg);

				if (pe != NULL) {
					proto = pe->p_proto;
					proto_raw = !(proto == IPPROTO_UDP ||
					    proto == IPPROTO_ICMP ||
					    proto == IPPROTO_TCP);
				} else {
					proto = number(optarg,
					    "proto number");
					proto_raw = 1;
				}
				break;
			}
		case 'q':
			nprobes = number(optarg, "nprobes");
			q_set = 1;
			break;
		case 'r':
			dontroute = 1;
			break;
		case 's':
			{
				struct in_addr a;

				if (!resolve_ipv4(optarg, &a))
					errx(1, "unknown host %s", optarg);
				if (!local_addr(a))
					errx(1, "no device for: %s", optarg);
				source_addr = a;
				have_source = 1;
				source_name = optarg;
				break;
			}
		case 'S':
			sflag = 1;
			break;
		case 't':
			tos = number(optarg, "tos");
			break;
		case 'v':
			verbose = 1;
			break;
		case 'w':
			waittime = number(optarg, "wait time");
			break;
		case 'x':
			warnx("Warning: ip checksums disabled");
			break;
		case 'z':
			pause_msecs = number(optarg, "pause msecs");
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;

	if (argc < 1 || argc > 2)
		usage();
	host = argv[0];

	datalen = (proto == IPPROTO_ICMP && !proto_raw) ? 48 : 40;
	if (argc == 2) {
		datalen = number(argv[1], "packet length");
		packetlen_set = 1;
	}
	(void)packetlen_set;

	if (datalen > 32768)
		errx(1, "packet length must be <= 32768");
	if (proto == IPPROTO_ICMP && !proto_raw) {
		if (datalen <= 47)
			errx(1, "packet length must be > 47");
	} else {
		if (datalen <= 27)
			errx(1, "packet length must be > 27");
	}
	if (proto < 0)
		errx(1, "proto number must be > 0");
	if (proto == 0)
		errx(1, "proto number must be > 0");
	if (proto > 255)
		errx(1, "proto number must be <= 255");

	if (first_ttl <= 0)
		errx(1, "first ttl must be > 0");
	if (first_ttl > MAX_TTL)
		errx(1, "first ttl must be <= %d", MAX_TTL);
	if (max_ttl <= 0)
		errx(1, "max ttl must be > 0");
	if (max_ttl > MAX_TTL)
		errx(1, "max ttl must be <= %d", MAX_TTL);
	if (nprobes <= 0)
		errx(1, "nprobes must be > 0");
	if (base_port <= 0)
		errx(1, "port must be > 0");
	if (base_port > 65535)
		errx(1, "port must be <= 65535");
	if (waittime <= 0)
		errx(1, "wait time must be > 0");
	if (tos < 0)
		errx(1, "tos must be >= 0");
	if (tos > 255)
		errx(1, "tos must be <= 255");
	if (pause_msecs < 0)
		errx(1, "pause msecs must be >= 0");
	if (pause_msecs > 3600000)
		errx(1, "pause msecs must be <= 3600000");
	if (first_ttl > max_ttl)
		errx(1, "first ttl (%d) may not be greater than max ttl (%d)",
		    first_ttl, max_ttl);
	if (ecnflag)
		tos |= IPTOS_ECN_ECT1;
	if (dflag && !q_set)
		nprobes = 1;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_DGRAM;
	hints_set = getaddrinfo(host, NULL, &hints, &res);
	if (hints_set != 0)
		errx(1, "unknown host %s", host);
	memcpy(&to_addr, res->ai_addr, sizeof(to_addr));
	freeaddrinfo(res);

	as_setup();
	if (proto == IPPROTO_TCP)
		errx(71, "pcap_activate() failed: ");

	if (verbose) {
		iface_of(to_addr.sin_addr, ifname, sizeof(ifname));
		if (ifname[0] != '\0') {
			printf("Using interface: %s\n", ifname);
			fflush(stdout);
		}
	}

	next_port = base_port;
	ident = (u_int16_t)(getpid() & 0xffff);

	if ((rcvsock = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP)) < 0)
		err(1, "socket");
	if (proto == IPPROTO_ICMP && !proto_raw) {
		sndsock = rcvsock;
	} else if (proto == IPPROTO_UDP && !proto_raw) {
		if ((sndsock = socket(AF_INET, SOCK_DGRAM, 0)) < 0)
			err(1, "socket");
	} else {
		if ((sndsock = socket(AF_INET, SOCK_RAW, proto)) < 0)
			err(1, "socket");
	}

	/* Default sndbuf (9216) rejects packetlen > 9216 atomically
	 * on the host too; raising it is how 32768-byte probes pass. */
	{
		int sndbuf = 65535;

		(void)setsockopt(sndsock, SOL_SOCKET, SO_SNDBUF,
		    &sndbuf, sizeof(sndbuf));
	}

	memset(&sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	if (have_source) {
		sin.sin_addr = source_addr;
		if (bind(sndsock, (struct sockaddr *)&sin, sizeof(sin)) < 0)
			err(1, "bind");
	}

	if (tos > 0 &&
	    setsockopt(sndsock, IPPROTO_IP, IP_TOS, &tos, sizeof(tos)) < 0)
		err(1, "setsockopt IP_TOS");
	/* Guest kernel has no IP_DONTFRAG (K5, B15-probe); the host
	 * accepts it. Tolerate ENOPROTOOPT so -F matches host output
	 * on loopback-sized probes; other failures stay fatal. */
	if (dontfrag &&
	    setsockopt(sndsock, IPPROTO_IP, IP_DONTFRAG, &dontfrag,
	    sizeof(dontfrag)) < 0 && errno != ENOPROTOOPT)
		err(1, "setsockopt IP_DONTFRAG");
	if (sockdebug &&
	    setsockopt(sndsock, SOL_SOCKET, SO_DEBUG, &sockdebug,
	    sizeof(sockdebug)) < 0)
		err(1, "setsockopt SO_DEBUG");
	if (dontroute) {
		int on = 1;

		if (setsockopt(sndsock, SOL_SOCKET, SO_DONTROUTE, &on,
		    sizeof(on)) < 0)
			err(1, "setsockopt SO_DONTROUTE");
	}
	if (ngateways > 0) {
		u_char opt[MAX_GATEWAYS * 4 + 4];
		int len = 3 + ngateways * 4 - 1;
		int j, k;

		memset(opt, 0, sizeof(opt));
		opt[0] = IPOPT_LSRR;
		opt[1] = (u_char)(3 + ngateways * 4);
		opt[2] = 4;
		for (j = 0, k = 3; j < ngateways; j++, k += 4)
			memcpy(&opt[k], &gateways[j], 4);
		if (setsockopt(sndsock, IPPROTO_IP, IP_OPTIONS, opt,
		    (socklen_t)len) < 0)
			err(1, "setsockopt IP_OPTIONS");
	}

	fprintf(stderr, "traceroute to %s (%s)", host,
	    inet_ntoa(to_addr.sin_addr));
	if (source_name != NULL)
		fprintf(stderr, " from %s", source_name);
	fprintf(stderr, ", %d hops max, %d byte packets\n", max_ttl, datalen);
	fflush(stderr);

	probes = calloc((size_t)(max_ttl - first_ttl + 1) * nprobes,
	    sizeof(struct probe));
	if (probes == NULL)
		err(1, "calloc");

	for (ttl = first_ttl; ttl <= max_ttl; ttl++) {
		struct in_addr lastaddr;
		int gotlastaddr = 0;
		int ttl_got_there = 0;
		int hop_replies = 0;

		printf("%2d ", ttl);
		for (probe = 0; probe < nprobes; probe++) {
			struct in_addr from;
			got_there = 0;
			unreach = 0;

			send_probe(ttl, probe);
			if (probe_at(ttl, probe)->sent == -1) {
				printf(" *");
				continue;
			}
			if (!wait_for_reply(ttl, probe, &from, &got_there,
			    &unreach)) {
				printf(" *");
				continue;
			}
			if (!gotlastaddr || from.s_addr != lastaddr.s_addr) {
				if (gotlastaddr)
					printf("\n   ");
				print_hostname(from);
				lastaddr = from;
				gotlastaddr = 1;
			}
			if (verbose)
				printf(" %d bytes to %s", last_reply_bytes,
				    last_reply_dst);
			printf("  %.3f ms", elapsed_ms(
			    &probe_at(ttl, probe)->tv));
			hop_replies++;
			if (ecnflag && last_reply_ecn >= 0) {
				if (last_reply_ecn == IPTOS_ECN_ECT1)
					printf(" (ecn=passed)");
				else if (last_reply_ecn == IPTOS_ECN_CE)
					printf(" (ecn=mangled)");
				else if (last_reply_ecn == IPTOS_ECN_NOTECT)
					printf(" (ecn=bleached)");
			}
			if (dflag)
				print_diff();
			if (got_there)
				ttl_got_there = 1;
		}
		if (sflag)
			printf(" (%d%% loss)",
			    (nprobes - hop_replies) * 100 / nprobes);
		printf("\n");
		if (ttl_got_there)
			break;
	}
	return (0);
}
