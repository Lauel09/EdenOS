/* SPDX-License-Identifier: MPL-2.0
 *
 * route -- manipulate the routing table (Apple route(8) format).
 *
 * Behavior, output text, exit codes and kernel interaction follow
 * Apple's route.c (network_cmds, studied, not copied) and host probes
 * pinned by tools/tests/B81-route-probe.sh and B98-route-probe.sh.
 * Commands: get, add, delete, change, flush, monitor.
 */
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/types.h>

#include <net/if.h>
#include <net/route.h>
#include <net/if_dl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <ifaddrs.h>

#include <ctype.h>
#include <err.h>
#include <fcntl.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysexits.h>
#include <time.h>
#include <unistd.h>

#ifndef RTF_GLOBAL
#define RTF_GLOBAL	0x40000000
#endif
#ifndef RTF_PINNED
#define RTF_PINNED	0x100000
#endif
#ifndef RTF_CONDEMNED
#define RTF_CONDEMNED	0x2000000
#endif
#ifndef RTM_GET_SILENT
#define RTM_GET_SILENT	0x11
#endif
#ifndef RTM_GET_EXT
#define RTM_GET_EXT	0x15
#endif
#ifndef INET6
#define INET6	1
#endif

#define ROUNDUP(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))
#define ADVANCE(x, n) (x += ROUNDUP((n)->sa_len))

union sockunion {
	struct sockaddr sa;
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;
	struct sockaddr_dl sdl;
	struct sockaddr_storage ss;
};
typedef union sockunion *sup;

static union sockunion so_dst, so_gate, so_mask, so_genmask, so_ifa, so_ifp;
static int rtm_addrs;
static int uid_e;
static int s = -1;
static int pid_v;
static int nflag, qflag, verbose, tflag, debugonly;
static int iflag, locking, lockrest;
static int af;
static int aflen = sizeof(struct sockaddr_in);
static unsigned int ifscope;
static struct rt_metrics rt_metrics;
static u_long rtm_inits;

static int forcehost, forcenet;
static int monitor_flags, monitor_no_flags;
static unsigned long monitor_type, monitor_no_type;
static int monitor_ifindex_match;	/* 0 any, 1 eq, 2 ne */
static unsigned int monitor_ifindex;

enum {
	K_INVALID = 0,
	K_ADD, K_BLACKHOLE, K_BROADCAST, K_CHANGE, K_CLONING, K_CONDEMNED,
	K_DEAD, K_DELADDR, K_DELCLONE, K_DELETE, K_DELMADDR, K_DST, K_DONE,
	K_DYNAMIC, K_EXPIRE, K_FLUSH, K_GATEWAY, K_GENMASK, K_GET, K_GET_EXT,
	K_GET2, K_GET_SILENT, K_HOPCOUNT, K_HOST, K_GLOBAL, K_IFA, K_IFACE,
	K_IFP, K_IFINDEX, K_IFINFO, K_IFINFO2, K_IFREF, K_IFSCOPE, K_INET,
	K_INET6, K_INTERFACE, K_ISO, K_LINK, K_LLINFO, K_LOCAL, K_LOCK,
	K_LOCKREST, K_MASK, K_MISS, K_MODIFIED, K_MONITOR, K_MTU, K_MULTICAST,
	K_NET, K_NETMASK, K_NEWADDR, K_NEWMADDR, K_NEWMADDR2, K_NOIFREF,
	K_NOSTATIC, K_OSI, K_PINNED, K_PRCLONING, K_PREFIXLEN, K_PROTO1,
	K_PROTO2, K_PROTO3, K_PROXY, K_RECVPIPE, K_REDIRECT, K_REJECT,
	K_RESOLVE, K_ROUTER, K_RTT, K_RTTVAR, K_SA, K_SENDPIPE, K_SSTHRESH,
	K_STATIC, K_UP, K_WASCLONED, K_X25, K_XNS, K_XRESOLVE
};

static const struct { const char *name; int key; } keywords[] = {
	{ "add", K_ADD }, { "blackhole", K_BLACKHOLE },
	{ "broadcast", K_BROADCAST }, { "change", K_CHANGE },
	{ "cloning", K_CLONING }, { "condemned", K_CONDEMNED },
	{ "dead", K_DEAD }, { "deladdr", K_DELADDR },
	{ "delclone", K_DELCLONE }, { "delete", K_DELETE },
	{ "delmaddr", K_DELMADDR }, { "dst", K_DST }, { "done", K_DONE },
	{ "dynamic", K_DYNAMIC }, { "expire", K_EXPIRE },
	{ "flush", K_FLUSH }, { "gateway", K_GATEWAY },
	{ "genmask", K_GENMASK }, { "get", K_GET },
	{ "get_ext", K_GET_EXT }, { "get2", K_GET2 },
	{ "get_silent", K_GET_SILENT }, { "hopcount", K_HOPCOUNT },
	{ "host", K_HOST }, { "global", K_GLOBAL }, { "ifa", K_IFA },
	{ "iface", K_IFACE }, { "ifp", K_IFP }, { "ifindex", K_IFINDEX },
	{ "ifinfo", K_IFINFO }, { "ifinfo2", K_IFINFO2 },
	{ "ifref", K_IFREF }, { "ifscope", K_IFSCOPE },
	{ "inet", K_INET }, { "inet6", K_INET6 },
	{ "interface", K_INTERFACE }, { "iso", K_ISO },
	{ "link", K_LINK }, { "llinfo", K_LLINFO }, { "local", K_LOCAL },
	{ "lock", K_LOCK }, { "lockrest", K_LOCKREST },
	{ "mask", K_MASK }, { "miss", K_MISS },
	{ "modified", K_MODIFIED }, { "monitor", K_MONITOR },
	{ "mtu", K_MTU }, { "mulicast", K_MULTICAST },
	{ "net", K_NET }, { "netmask", K_NETMASK },
	{ "newaddr", K_NEWADDR }, { "newmaddr", K_NEWMADDR },
	{ "newmadd2r", K_NEWMADDR2 }, { "noifref", K_NOIFREF },
	{ "nostatic", K_NOSTATIC }, { "osi", K_OSI },
	{ "pinned", K_PINNED }, { "prcloning", K_PRCLONING },
	{ "prefixlen", K_PREFIXLEN }, { "proto1", K_PROTO1 },
	{ "proto2", K_PROTO2 }, { "proto3", K_PROTO3 },
	{ "proxy", K_PROXY }, { "recvpipe", K_RECVPIPE },
	{ "redirect", K_REDIRECT }, { "reject", K_REJECT },
	{ "resolve", K_RESOLVE }, { "router", K_ROUTER },
	{ "rtt", K_RTT }, { "rttvar", K_RTTVAR }, { "sa", K_SA },
	{ "sendpipe", K_SENDPIPE }, { "ssthresh", K_SSTHRESH },
	{ "static", K_STATIC }, { "up", K_UP },
	{ "wascloned", K_WASCLONED }, { "x25", K_X25 },
	{ "xns", K_XNS }, { "xresolve", K_XRESOLVE },
	{ NULL, 0 }
};

static int
keyword(const char *cp)
{
	int i;

	for (i = 0; keywords[i].name != NULL; i++)
		if (strcasecmp(keywords[i].name, cp) == 0)
			return keywords[i].key;
	return K_INVALID;
}

static void
usage(const char *cp)
{
	if (cp != NULL)
		warnx("bad keyword: %s", cp);
	(void) fprintf(stderr,
	    "usage: route [-dnqtv] command [[modifiers] args]\n");
	exit(EX_USAGE);
}

static const char *
route_strerror(int error)
{
	switch (error) {
	case ESRCH:
		return "not in table";
	case EBUSY:
		return "entry in use";
	case ENOBUFS:
		return "routing table overflow";
	default:
		return strerror(error);
	}
}

static const char *
routename(struct sockaddr *sa)
{
	static char name[NI_MAXHOST];
	char num[NI_MAXHOST];
	int i, zero = 1;

	if (sa == NULL)
		return "?";
	if (sa->sa_len == 0)
		return "default";
	switch (sa->sa_family) {
	case AF_INET: {
		struct sockaddr_in *sin = (struct sockaddr_in *)(void *)sa;
		const u_char *p = (const u_char *)&sin->sin_addr;

		for (i = 0; i < 4; i++)
			if (p[i] != 0)
				zero = 0;
		if (zero)
			return "default";
		if (nflag || inet_ntop(AF_INET, &sin->sin_addr, num,
		    sizeof(num)) == NULL ||
		    getnameinfo(sa, sin->sin_len, name, sizeof(name), NULL, 0,
		    NI_NAMEREQD) != 0)
			inet_ntop(AF_INET, &sin->sin_addr, name, sizeof(name));
		return name;
	}
	case AF_INET6: {
		struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)(void *)sa;

		for (i = 0; i < 16; i++)
			if (sin6->sin6_addr.s6_addr[i] != 0)
				zero = 0;
		if (zero)
			return "default";
		if (sin6->sin6_scope_id != 0) {
			char ifname[IF_NAMESIZE];

			if (inet_ntop(AF_INET6, &sin6->sin6_addr, num,
			    sizeof(num)) == NULL)
				return "?";
			if (if_indextoname(sin6->sin6_scope_id, ifname) != NULL) {
				snprintf(name, sizeof(name), "%s%%%s", num, ifname);
				return name;
			}
			snprintf(name, sizeof(name), "%s%%%u", num,
			    sin6->sin6_scope_id);
			return name;
		}
		if (inet_ntop(AF_INET6, &sin6->sin6_addr, name,
		    sizeof(name)) == NULL)
			return "?";
		return name;
	}
	case AF_LINK: {
		struct sockaddr_dl *sdl = (struct sockaddr_dl *)(void *)sa;
		static char line[128];

		snprintf(line, sizeof(line), "index: %u %s", sdl->sdl_index,
		    link_ntoa(sdl));
		return line;
	}
	default:
		return "?";
	}
}

static const char *
netname(struct sockaddr *sa)
{
	static char line[NI_MAXHOST];
	struct in_addr in;
	in_addr_t i;

	if (sa == NULL)
		return "?";
	switch (sa->sa_family) {
	case AF_INET:
		in = ((struct sockaddr_in *)(void *)sa)->sin_addr;
		i = in.s_addr = ntohl(in.s_addr);
		if (in.s_addr == 0)
			return "default";
		if (!nflag) {
			struct netent *np = getnetbyaddr(i, AF_INET);

			if (np != NULL) {
				strlcpy(line, np->n_name, sizeof(line));
				return line;
			}
		}
#define C(x)	(unsigned)((x) & 0xff)
		if ((in.s_addr & 0xffffff) == 0)
			snprintf(line, sizeof(line), "%u", C(in.s_addr >> 24));
		else if ((in.s_addr & 0xffff) == 0)
			snprintf(line, sizeof(line), "%u.%u", C(in.s_addr >> 24),
			    C(in.s_addr >> 16));
		else if ((in.s_addr & 0xff) == 0)
			snprintf(line, sizeof(line), "%u.%u.%u",
			    C(in.s_addr >> 24), C(in.s_addr >> 16),
			    C(in.s_addr >> 8));
		else
			snprintf(line, sizeof(line), "%u.%u.%u.%u",
			    C(in.s_addr >> 24), C(in.s_addr >> 16),
			    C(in.s_addr >> 8), C(in.s_addr));
#undef C
		return line;
	case AF_INET6:
		return routename(sa);
	case AF_LINK:
		return link_ntoa((struct sockaddr_dl *)(void *)sa);
	default: {
		u_short *sp = (u_short *)(void *)sa->sa_data;
		u_short *slim = sp + ((sa->sa_len + 1) >> 1);
		char *cp = line + snprintf(line, sizeof(line), "af %d:",
		    sa->sa_family);
		char *cpe = line + sizeof(line);

		while (sp < slim && cp < cpe)
			cp += snprintf(cp, cpe - cp, " %x", *sp++);
		return line;
	}
	}
}

static void
sockaddr_parse(char *addr, struct sockaddr *sa)
{
	char *cp = (char *)(void *)sa;
	char *cplim = cp + sa->sa_len;
	int state = 0, byte = 0, newv = 0;

	memset(cp, 0, sa->sa_len);
	cp++;
	do {
		if (*addr >= '0' && *addr <= '9') {
			newv = *addr - '0';
		} else if (*addr >= 'a' && *addr <= 'f') {
			newv = *addr - 'a' + 10;
		} else if (*addr >= 'A' && *addr <= 'F') {
			newv = *addr - 'A' + 10;
		} else if (*addr == 0) {
			state |= 4;
		} else {
			state |= 8;
		}
		addr++;
		switch (state) {
		case 2:
			*cp++ = (char)byte;
			/* fall through */
		case 0:
			state = 1; byte = newv; continue;
		case 1:
			state = 2; byte = newv + (byte << 4); continue;
		case 5:
		case 6:
			*cp++ = (char)byte;
			/* fall through */
		case 4:
			break;
		default:
			state = 0; *cp++ = (char)byte; byte = 0; continue;
		}
		break;
	} while (cp < cplim);
	sa->sa_len = (u_char)(cp - (char *)(void *)sa);
}

static int
prefixlen(const char *str)
{
	int len = atoi(str), q, r, max;
	char *p;

	rtm_addrs |= RTA_NETMASK;
	switch (af) {
	case AF_INET6:
		max = 128;
		p = (char *)(void *)&so_mask.sin6.sin6_addr;
		break;
	case AF_INET:
		max = 32;
		p = (char *)(void *)&so_mask.sin.sin_addr;
		break;
	default:
		(void) fprintf(stderr, "prefixlen not supported in this af\n");
		exit(1);
	}
	if (len < 0 || max < len) {
		(void) fprintf(stderr, "%s: bad value\n", str);
		exit(1);
	}
	q = len >> 3;
	r = len & 7;
	so_mask.sa.sa_family = (u_char)af;
	so_mask.sa.sa_len = (u_char)aflen;
	memset((void *)p, 0, max / 8);
	if (q > 0)
		memset((void *)p, 0xff, q);
	if (r > 0)
		*((u_char *)p + q) = (u_char)((0xff00 >> r) & 0xff);
	return len == max ? -1 : len;
}

static void
inet_makenetandmask(in_addr_t net, struct sockaddr_in *sin,
    struct sockaddr_in *sin_mask, in_addr_t bits)
{
	in_addr_t mask = 0;

	rtm_addrs |= RTA_NETMASK;
	if (net > 0)
		while ((net & 0xff000000) == 0)
			net <<= 8;
	if (bits == 0 && net != 0) {
		u_long i, j;

		for (i = 0, j = 0xff; i < 4; i++) {
			if (net & j)
				break;
			j <<= 8;
		}
		bits = 32 - (i * 8);
	}
	if (bits != 0)
		mask = 0xffffffff << (32 - bits);
	sin->sin_addr.s_addr = htonl(net);
	sin_mask->sin_addr.s_addr = htonl(mask);
	sin_mask->sin_len = sizeof(struct sockaddr_in);
	sin_mask->sin_family = AF_INET;
}

#ifdef INET6
static int
inet6_makenetandmask(struct sockaddr_in6 *sin6, const char *plen)
{
	struct in6_addr in6;

	if (plen == NULL) {
		if (IN6_IS_ADDR_UNSPECIFIED(&sin6->sin6_addr) &&
		    sin6->sin6_scope_id == 0)
			plen = "0";
		else if ((sin6->sin6_addr.s6_addr[0] & 0xe0) == 0x20) {
			memset(&in6, 0, sizeof(in6));
			if (memcmp(&sin6->sin6_addr.s6_addr[8],
			    &in6.s6_addr[8], 8) == 0)
				plen = "64";
		}
	}
	if (plen == NULL || strcmp(plen, "128") == 0)
		return 1;
	rtm_addrs |= RTA_NETMASK;
	(void) prefixlen(plen);
	return 0;
}
#endif

static int
getaddr(int which, char *str, struct hostent **hpp)
{
	sup su = NULL;
	struct hostent *hp = NULL;
	struct netent *np;
	in_addr_t val;
	char *q;
	int afamily;
	struct hostent *local_hp = NULL;

	if (af == 0) {
		af = AF_INET;
		aflen = sizeof(struct sockaddr_in);
	}
	afamily = af;
	rtm_addrs |= which;
	switch (which) {
	case RTA_DST:
		su = &so_dst;
		break;
	case RTA_GATEWAY:
		su = &so_gate;
		if (iflag) {
			struct ifaddrs *ifap, *ifa;
			struct sockaddr_dl *sdl = NULL;

			if (getifaddrs(&ifap) != 0)
				err(EX_OSERR, "getifaddrs");
			for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
				if (ifa->ifa_addr == NULL ||
				    ifa->ifa_addr->sa_family != AF_LINK)
					continue;
				if (strcmp(str, ifa->ifa_name) != 0)
					continue;
				sdl = (struct sockaddr_dl *)(void *)ifa->ifa_addr;
			}
			if (sdl != NULL)
				memcpy(&su->sdl, sdl, sdl->sdl_len);
			freeifaddrs(ifap);
			if (sdl != NULL)
				return 1;
		}
		break;
	case RTA_NETMASK:
		su = &so_mask;
		break;
	case RTA_GENMASK:
		su = &so_genmask;
		break;
	case RTA_IFP:
		su = &so_ifp;
		afamily = AF_LINK;
		break;
	case RTA_IFA:
		su = &so_ifa;
		break;
	default:
		usage("internal error");
	}
	su->sa.sa_len = (u_char)aflen;
	su->sa.sa_family = (u_char)afamily;
	if (strcmp(str, "default") == 0) {
		switch (which) {
		case RTA_DST:
			forcenet++;
			(void) getaddr(RTA_NETMASK, str, NULL);
			break;
		case RTA_NETMASK:
		case RTA_GENMASK:
			su->sa.sa_len = 0;
			break;
		default:
			break;
		}
		return 0;
	}
	switch (afamily) {
#ifdef INET6
	case AF_INET6: {
		struct addrinfo hints, *res;
		int ecode;
		char *slash = NULL;

		if (which == RTA_DST && (slash = strchr(str, '/')) != NULL)
			*slash = '\0';
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_INET6;
		hints.ai_flags = AI_NUMERICHOST;
		hints.ai_socktype = SOCK_DGRAM;
		ecode = getaddrinfo(str, NULL, &hints, &res);
		if (ecode != 0 || res->ai_family != AF_INET6 ||
		    res->ai_addrlen != sizeof(su->sin6)) {
			(void) fprintf(stderr, "%s: %s\n", str,
			    gai_strerror(ecode != 0 ? ecode : EAI_NONAME));
			exit(1);
		}
		memcpy(&su->sin6, res->ai_addr, sizeof(su->sin6));
		freeaddrinfo(res);
		q = NULL;
		if (slash != NULL) {
			*slash = '/';
			q = slash + 1;
		}
		if (which == RTA_DST)
			return inet6_makenetandmask(&su->sin6, q);
		return 0;
	}
#endif
	case AF_LINK:
		link_addr(str, &su->sdl);
		return 1;
	case PF_ROUTE:
		su->sa.sa_len = sizeof(*su);
		sockaddr_parse(str, &su->sa);
		return 1;
	case AF_INET:
	default:
		break;
	}

	if (hpp == NULL)
		hpp = &local_hp;
	*hpp = NULL;
	q = strchr(str, '/');
	if (q != NULL && which == RTA_DST) {
		*q = '\0';
		if ((val = inet_network(str)) != INADDR_NONE) {
			inet_makenetandmask(val, &su->sin,
			    (struct sockaddr_in *)(void *)&so_mask,
			    (in_addr_t)strtoul(q + 1, NULL, 0));
			return 0;
		}
		*q = '/';
	}
	if ((which != RTA_DST || forcenet == 0) &&
	    inet_aton(str, &su->sin.sin_addr)) {
		val = su->sin.sin_addr.s_addr;
		if (which != RTA_DST || forcehost != 0 ||
		    inet_lnaof(su->sin.sin_addr) != INADDR_ANY)
			return 1;
		val = ntohl(val);
		goto netdone;
	}
	if (which == RTA_DST && forcehost == 0 &&
	    ((val = inet_network(str)) != INADDR_NONE ||
	    ((np = getnetbyname(str)) != NULL && (val = np->n_net) != 0))) {
netdone:
		inet_makenetandmask(val, &su->sin,
		    (struct sockaddr_in *)(void *)&so_mask, 0);
		return 0;
	}
	hp = gethostbyname(str);
	if (hp != NULL) {
		*hpp = hp;
		su->sin.sin_family = (u_char)hp->h_addrtype;
		memcpy(&su->sin.sin_addr, hp->h_addr,
		    MIN(hp->h_length, sizeof(su->sin.sin_addr)));
		return 1;
	}
	errx(EX_NOHOST, "bad address: %s", str);
	return -1;
}

static void
set_metric(char *value, int key)
{
	static u_int noval;
	u_int *valp = &noval;
	int flag = 0;

	switch (key) {
	case K_MTU: valp = (u_int *)&rt_metrics.rmx_mtu; flag = RTV_MTU; break;
	case K_HOPCOUNT: valp = (u_int *)&rt_metrics.rmx_hopcount; flag = RTV_HOPCOUNT; break;
	case K_EXPIRE: valp = (u_int *)&rt_metrics.rmx_expire; flag = RTV_EXPIRE; break;
	case K_RECVPIPE: valp = (u_int *)&rt_metrics.rmx_recvpipe; flag = RTV_RPIPE; break;
	case K_SENDPIPE: valp = (u_int *)&rt_metrics.rmx_sendpipe; flag = RTV_SPIPE; break;
	case K_SSTHRESH: valp = (u_int *)&rt_metrics.rmx_ssthresh; flag = RTV_SSTHRESH; break;
	case K_RTT: valp = (u_int *)&rt_metrics.rmx_rtt; flag = RTV_RTT; break;
	case K_RTTVAR: valp = (u_int *)&rt_metrics.rmx_rttvar; flag = RTV_RTTVAR; break;
	default: break;
	}
	rtm_inits |= (u_long)flag;
	if (lockrest || locking)
		rt_metrics.rmx_locks |= (u_long)flag;
	if (locking)
		locking = 0;
	*valp = (u_int)atoi(value);
}

static char metricnames[] =
"\011pksent\010rttvar\7rtt\6ssthresh\5sendpipe\4recvpipe\3expire\2hopcount"
"\1mtu";
static char routeflags[] =
"\1UP\2GATEWAY\3HOST\4REJECT\5DYNAMIC\6MODIFIED\7DONE\010DELCLONE"
"\011CLONING\012XRESOLVE\013LLINFO\014STATIC\015BLACKHOLE\016b016"
"\017PROTO2\020PROTO1\021PRCLONING\022WASCLONED\023PROTO3\024b024"
"\025PINNED\026LOCAL\027BROADCAST\030MULTICAST\031IFSCOPE\032CONDEMNED"
"\033IFREF\034PROXY\035ROUTER\037GLOBAL";
static char ifnetflags[] =
"\1UP\2BROADCAST\3DEBUG\4LOOPBACK\5PTP\6b6\7RUNNING\010NOARP"
"\011PPROMISC\012ALLMULTI\013OACTIVE\014SIMPLEX\015LINK0\016LINK1"
"\017LINK2\020MULTICAST";
static char addrnames[] =
"\1DST\2GATEWAY\3NETMASK\4GENMASK\5IFP\6IFA\7AUTHOR\010BRD";
static char *msgtypes[] = {
	"",
	"RTM_ADD: Add Route",
	"RTM_DELETE: Delete Route",
	"RTM_CHANGE: Change Metrics or flags",
	"RTM_GET: Report Metrics",
	"RTM_LOSING: Kernel Suspects Partitioning",
	"RTM_REDIRECT: Told to use different route",
	"RTM_MISS: Lookup failed on this address",
	"RTM_LOCK: fix specified metrics",
	"RTM_OLDADD: caused by SIOCADDRT",
	"RTM_OLDDEL: caused by SIOCDELRT",
	"RTM_RESOLVE: Route created by cloning",
	"RTM_NEWADDR: address being added to iface",
	"RTM_DELADDR: address being removed from iface",
	"RTM_IFINFO: iface status change",
	"RTM_NEWMADDR: new multicast group membership on iface",
	"RTM_DELMADDR: multicast group membership removed from iface",
	NULL
};

static void
bprintf(FILE *fp, int b, char *str)
{
	int i, gotsome = 0;

	if (b == 0)
		return;
	while ((i = (unsigned char)*str++) != 0) {
		if (b & (1 << (i - 1))) {
			if (gotsome == 0)
				i = '<';
			else
				i = ',';
			(void) putc(i, fp);
			gotsome = 1;
			for (; (i = (unsigned char)*str) > 32; str++)
				(void) putc(i, fp);
		} else
			while (*str > 32)
				str++;
	}
	if (gotsome)
		(void) putc('>', fp);
}

static void
pmsg_addrs(char *cp, int addrs)
{
	struct sockaddr *sa;
	int i;

	if (addrs == 0) {
		(void) putchar('\n');
		return;
	}
	(void) printf("\nsockaddrs: ");
	bprintf(stdout, addrs, addrnames);
	(void) putchar('\n');
	for (i = 1; i; i <<= 1) {
		if (i & addrs) {
			sa = (struct sockaddr *)(void *)cp;
			(void) printf(" %s", routename(sa));
			ADVANCE(cp, sa);
		}
	}
	(void) putchar('\n');
	(void) fflush(stdout);
}

static void
pmsg_common(struct rt_msghdr *rtm)
{
	(void) printf("\nlocks: ");
	bprintf(stdout, (int)rtm->rtm_rmx.rmx_locks, metricnames);
	(void) printf(" inits: ");
	bprintf(stdout, (int)rtm->rtm_inits, metricnames);
	pmsg_addrs(((char *)(void *)(rtm + 1)), rtm->rtm_addrs);
}

static void
print_rtmsg(struct rt_msghdr *rtm, int msglen)
{
	struct if_msghdr *ifm;
	struct ifa_msghdr *ifam;
	struct ifma_msghdr *ifmam;

	(void) msglen;
	if (verbose == 0)
		return;
	if (rtm->rtm_version != RTM_VERSION) {
		(void) printf("routing message version %d not understood\n",
		    rtm->rtm_version);
		return;
	}
	(void) printf("%s: len %d, ",
	    (rtm->rtm_type >= 0 && rtm->rtm_type < 17 &&
	    msgtypes[rtm->rtm_type] != NULL) ? msgtypes[rtm->rtm_type] : "?",
	    rtm->rtm_msglen);
	switch (rtm->rtm_type) {
	case RTM_IFINFO:
		ifm = (struct if_msghdr *)(void *)rtm;
		(void) printf("if# %d, flags:", ifm->ifm_index);
		bprintf(stdout, ifm->ifm_flags, ifnetflags);
		pmsg_addrs((char *)(void *)(ifm + 1), ifm->ifm_addrs);
		break;
	case RTM_NEWADDR:
	case RTM_DELADDR:
		ifam = (struct ifa_msghdr *)(void *)rtm;
		(void) printf("metric %d, flags:", ifam->ifam_metric);
		bprintf(stdout, ifam->ifam_flags, routeflags);
		pmsg_addrs((char *)(void *)(ifam + 1), ifam->ifam_addrs);
		break;
	case RTM_NEWMADDR:
	case RTM_DELMADDR:
		ifmam = (struct ifma_msghdr *)(void *)rtm;
		pmsg_addrs((char *)(void *)(ifmam + 1), ifmam->ifmam_addrs);
		break;
	default:
		(void) printf("pid: %ld, seq %d, errno %d, ",
		    (long)rtm->rtm_pid, rtm->rtm_seq, rtm->rtm_errno);
		if (rtm->rtm_flags & RTF_IFSCOPE)
			(void) printf("ifscope %d, ", rtm->rtm_index);
		if (rtm->rtm_flags & RTF_IFREF)
			(void) printf("ifref, ");
		(void) printf("flags:");
		bprintf(stdout, rtm->rtm_flags, routeflags);
		pmsg_common(rtm);
	}
}

static void
print_getmsg(struct rt_msghdr *rtm, int msglen)
{
	struct sockaddr *dst = NULL, *gate = NULL, *mask = NULL;
	struct sockaddr_dl *ifp = NULL;
	struct sockaddr *sa;
	char *cp;
	int i;

	(void) printf("   route to: %s\n", routename(&so_dst.sa));
	if (rtm->rtm_version != RTM_VERSION) {
		warnx("routing message version %d not understood",
		    rtm->rtm_version);
		return;
	}
	if (rtm->rtm_msglen > msglen) {
		warnx("message length mismatch, in packet %d, returned %d",
		    rtm->rtm_msglen, msglen);
	}
	if (rtm->rtm_errno != 0) {
		errno = rtm->rtm_errno;
		warn("message indicates error %d", errno);
		return;
	}
	cp = ((char *)(void *)(rtm + 1));
	if (rtm->rtm_addrs != 0) {
		for (i = 1; i; i <<= 1) {
			if (i & rtm->rtm_addrs) {
				sa = (struct sockaddr *)(void *)cp;
				switch (i) {
				case RTA_DST: dst = sa; break;
				case RTA_GATEWAY: gate = sa; break;
				case RTA_NETMASK: mask = sa; break;
				case RTA_IFP:
					if (sa->sa_family == AF_LINK &&
					    ((struct sockaddr_dl *)(void *)sa)->sdl_nlen != 0)
						ifp = (struct sockaddr_dl *)(void *)sa;
					break;
				default: break;
				}
				ADVANCE(cp, sa);
			}
		}
	}
	if (dst != NULL && mask != NULL)
		mask->sa_family = dst->sa_family;
	if (dst != NULL)
		(void) printf("destination: %s\n", routename(dst));
	if (mask != NULL) {
		int savenflag = nflag;

		nflag = 1;
		(void) printf("       mask: %s\n", routename(mask));
		nflag = savenflag;
	}
	if (gate != NULL && (rtm->rtm_flags & RTF_GATEWAY) != 0)
		(void) printf("    gateway: %s\n", routename(gate));
	if (ifp != NULL)
		(void) printf("  interface: %.*s\n", ifp->sdl_nlen,
		    ifp->sdl_data);
	else if (rtm->rtm_index != 0) {
		char ifname[IF_NAMESIZE];

		if (if_indextoname(rtm->rtm_index, ifname) != NULL)
			(void) printf("  interface: %s\n", ifname);
	}
	(void) printf("      flags: ");
	bprintf(stdout, rtm->rtm_flags, routeflags);

#define LOCKC(f) ((rtm->rtm_rmx.rmx_locks & RTV_##f) != 0 ? 'L' : ' ')
#define MSEC(u) (((u) + 500) / 1000)
	(void) printf("\n%s\n", "\
 recvpipe  sendpipe  ssthresh  rtt,msec    rttvar  hopcount      mtu     expire");
	(void) printf("%8lu%c ", (unsigned long)rtm->rtm_rmx.rmx_recvpipe,
	    LOCKC(RPIPE));
	(void) printf("%8lu%c ", (unsigned long)rtm->rtm_rmx.rmx_sendpipe,
	    LOCKC(SPIPE));
	(void) printf("%8lu%c ", (unsigned long)rtm->rtm_rmx.rmx_ssthresh,
	    LOCKC(SSTHRESH));
	(void) printf("%8lu%c ", (unsigned long)MSEC(rtm->rtm_rmx.rmx_rtt),
	    LOCKC(RTT));
	(void) printf("%8lu%c ", (unsigned long)MSEC(rtm->rtm_rmx.rmx_rttvar),
	    LOCKC(RTTVAR));
	(void) printf("%8lu%c ", (unsigned long)rtm->rtm_rmx.rmx_hopcount,
	    LOCKC(HOPCOUNT));
	(void) printf("%8lu%c ", (unsigned long)rtm->rtm_rmx.rmx_mtu,
	    LOCKC(MTU));
	if (rtm->rtm_rmx.rmx_expire != 0)
		rtm->rtm_rmx.rmx_expire -= (u_long)time(NULL);
	(void) printf("%8ld%c\n", (long)rtm->rtm_rmx.rmx_expire,
	    LOCKC(EXPIRE));
#undef LOCKC
#undef MSEC
#define RTA_IGN (RTA_DST|RTA_GATEWAY|RTA_NETMASK|RTA_IFP|RTA_IFA|RTA_BRD)
	if (verbose)
		pmsg_common(rtm);
	else if ((rtm->rtm_addrs & ~RTA_IGN) != 0) {
		(void) printf("sockaddrs: ");
		bprintf(stdout, rtm->rtm_addrs, addrnames);
		(void) putchar('\n');
	}
#undef RTA_IGN
}

static void
sodump(sup su, char *which)
{
	switch (su->sa.sa_family) {
	case AF_LINK:
		(void) printf("%s: link %s; ", which, link_ntoa(&su->sdl));
		break;
	case AF_INET:
		(void) printf("%s: inet %s; ", which,
		    inet_ntoa(su->sin.sin_addr));
		break;
	default:
		break;
	}
	(void) fflush(stdout);
}

static void
mask_addr(void)
{
	int olen = so_mask.sa.sa_len;
	char *cp1 = (char *)(void *)&so_mask + olen;
	char *cp2;

	for (so_mask.sa.sa_len = 0; cp1 > (char *)(void *)&so_mask;) {
		if (*--cp1 != 0) {
			so_mask.sa.sa_len =
			    (u_char)(1 + cp1 - (char *)(void *)&so_mask);
			break;
		}
	}
	if ((rtm_addrs & RTA_DST) == 0)
		return;
	switch (so_dst.sa.sa_family) {
	case AF_INET:
	case AF_INET6:
	case 0:
		return;
	default:
		break;
	}
	cp1 = (char *)(void *)&so_dst + so_mask.sa.sa_len + 1;
	cp2 = (char *)(void *)&so_dst + so_dst.sa.sa_len + 1;
	while (cp2 > cp1)
		*--cp2 = 0;
	cp2 = (char *)(void *)&so_mask + so_mask.sa.sa_len + 1;
	while (cp1 > (char *)(void *)&so_dst.sa.sa_data)
		*--cp1 &= *--cp2;
}

static struct {
	struct rt_msghdr m_rtm;
	char m_space[512];
} m_rtmsg;

static int
rtmsg(int cmd, int flags)
{
	static int seq;
	int rlen;
	char *cp = m_rtmsg.m_space;
	int l;

#define NEXTADDR(w, u) do { \
	if (rtm_addrs & (w)) { \
		l = ROUNDUP((u).sa.sa_len); \
		memcpy(cp, &(u), l); cp += l; \
		if (verbose) sodump(&(u), "u"); \
	} \
} while (0)

	errno = 0;
	memset(&m_rtmsg, 0, sizeof(m_rtmsg));
	if (cmd == 'a')
		cmd = RTM_ADD;
	else if (cmd == 'c')
		cmd = RTM_CHANGE;
	else if (cmd == 'g') {
		cmd = RTM_GET;
		if (so_ifp.sa.sa_family == 0) {
			so_ifp.sa.sa_family = AF_LINK;
			so_ifp.sa.sa_len = sizeof(struct sockaddr_dl);
			rtm_addrs |= RTA_IFP;
		}
	} else
		cmd = RTM_DELETE;
	m_rtmsg.m_rtm.rtm_type = (u_char)cmd;
	m_rtmsg.m_rtm.rtm_flags = flags;
	m_rtmsg.m_rtm.rtm_version = RTM_VERSION;
	m_rtmsg.m_rtm.rtm_seq = ++seq;
	m_rtmsg.m_rtm.rtm_addrs = rtm_addrs;
	m_rtmsg.m_rtm.rtm_rmx = rt_metrics;
	m_rtmsg.m_rtm.rtm_inits = rtm_inits;
	m_rtmsg.m_rtm.rtm_index = (u_short)ifscope;

	if ((rtm_addrs & RTA_NETMASK) != 0)
		mask_addr();
	NEXTADDR(RTA_DST, so_dst);
	NEXTADDR(RTA_GATEWAY, so_gate);
	NEXTADDR(RTA_NETMASK, so_mask);
	NEXTADDR(RTA_GENMASK, so_genmask);
	NEXTADDR(RTA_IFP, so_ifp);
	NEXTADDR(RTA_IFA, so_ifa);
	m_rtmsg.m_rtm.rtm_msglen = l = (int)(cp - (char *)(void *)&m_rtmsg);
	if (verbose)
		print_rtmsg(&m_rtmsg.m_rtm, l);
	if (debugonly)
		return 0;
	if ((rlen = (int)write(s, &m_rtmsg, (size_t)l)) < 0) {
		warnx("writing to routing socket: %s", route_strerror(errno));
		return -1;
	}
	if (cmd == RTM_GET) {
		do {
			l = (int)read(s, &m_rtmsg, sizeof(m_rtmsg));
		} while (l > 0 && m_rtmsg.m_rtm.rtm_seq != seq);
		if (l < 0)
			warn("read from routing socket");
		else
			print_getmsg(&m_rtmsg.m_rtm, l);
	}
#undef NEXTADDR
	return 0;
}

static void
newroute(int argc, char **argv)
{
	char *cmd, *dest = "", *gateway = "";
	int ishost = 0, ret, attempts, oerrno, flags = RTF_STATIC;
	int key;
	struct hostent *hp = NULL;

	if (uid_e != 0)
		errx(EX_NOPERM, "must be root to alter routing table");
	cmd = argv[0];
	if (*cmd != 'g')
		(void) shutdown(s, 0);
	while (--argc > 0) {
		if (**(++argv) == '-') {
			switch (key = keyword(1 + *argv)) {
			case K_LINK:
				af = AF_LINK;
				aflen = sizeof(struct sockaddr_dl);
				break;
			case K_INET:
				af = AF_INET;
				aflen = sizeof(struct sockaddr_in);
				break;
			case K_INET6:
				af = AF_INET6;
				aflen = sizeof(struct sockaddr_in6);
				break;
			case K_SA:
				af = PF_ROUTE;
				aflen = sizeof(union sockunion);
				break;
			case K_IFACE:
			case K_INTERFACE:
				iflag++;
				break;
			case K_NOSTATIC:
				flags &= ~RTF_STATIC;
				break;
			case K_LLINFO:
				flags |= RTF_LLINFO;
				break;
			case K_LOCK:
				locking = 1;
				break;
			case K_LOCKREST:
				lockrest = 1;
				break;
			case K_HOST:
				forcehost++;
				break;
			case K_REJECT:
				flags |= RTF_REJECT;
				break;
			case K_BLACKHOLE:
				flags |= RTF_BLACKHOLE;
				break;
			case K_PROTO1:
				flags |= RTF_PROTO1;
				break;
			case K_PROTO2:
				flags |= RTF_PROTO2;
				break;
			case K_CLONING:
				flags |= RTF_CLONING;
				break;
			case K_XRESOLVE:
				flags |= RTF_XRESOLVE;
				break;
			case K_STATIC:
				flags |= RTF_STATIC;
				break;
			case K_IFA:
				if (--argc == 0)
					usage(NULL);
				(void) getaddr(RTA_IFA, *++argv, NULL);
				break;
			case K_IFP:
				if (--argc == 0)
					usage(NULL);
				(void) getaddr(RTA_IFP, *++argv, NULL);
				break;
			case K_GENMASK:
				if (--argc == 0)
					usage(NULL);
				(void) getaddr(RTA_GENMASK, *++argv, NULL);
				break;
			case K_GATEWAY:
				if (--argc == 0)
					usage(NULL);
				(void) getaddr(RTA_GATEWAY, *++argv, &hp);
				break;
			case K_DST:
				if (--argc == 0)
					usage(NULL);
				ishost = getaddr(RTA_DST, *++argv, &hp);
				dest = *argv;
				break;
			case K_NETMASK:
				if (--argc == 0)
					usage(NULL);
				(void) getaddr(RTA_NETMASK, *++argv, NULL);
				/* fall through */
			case K_NET:
				forcenet++;
				break;
			case K_PREFIXLEN:
				if (--argc == 0)
					usage(NULL);
				if (prefixlen(*++argv) == -1) {
					forcenet = 0;
					ishost = 1;
				} else {
					forcenet = 1;
					ishost = 0;
				}
				break;
			case K_MTU:
			case K_HOPCOUNT:
			case K_EXPIRE:
			case K_RECVPIPE:
			case K_SENDPIPE:
			case K_SSTHRESH:
			case K_RTT:
			case K_RTTVAR:
				if (--argc == 0)
					usage(NULL);
				set_metric(*++argv, key);
				break;
			case K_IFSCOPE:
				if (--argc == 0)
					usage(NULL);
				if ((ifscope = if_nametoindex(*++argv)) != 0)
					flags |= RTF_IFSCOPE;
				else
					errx(1, "bad interface name");
				break;
			default:
				usage(1 + *argv);
			}
		} else {
			if ((rtm_addrs & RTA_DST) == 0) {
				dest = *argv;
				ishost = getaddr(RTA_DST, *argv, &hp);
			} else if ((rtm_addrs & RTA_GATEWAY) == 0) {
				gateway = *argv;
				(void) getaddr(RTA_GATEWAY, *argv, &hp);
			} else {
				(void) getaddr(RTA_NETMASK, *argv, NULL);
			}
		}
	}
	if (forcehost != 0) {
		ishost = 1;
		if (af == AF_INET6) {
			rtm_addrs &= ~RTA_NETMASK;
			memset(&so_mask, 0, sizeof(so_mask));
		}
	}
	if (forcenet != 0)
		ishost = 0;
	flags |= RTF_UP;
	if (ishost != 0)
		flags |= RTF_HOST;
	if (iflag == 0)
		flags |= RTF_GATEWAY;
	for (attempts = 1;; attempts++) {
		errno = 0;
		ret = rtmsg(*cmd, flags);
		if (ret == 0)
			break;
		if (errno != ENETUNREACH && errno != ESRCH)
			break;
		if (af == AF_INET && gateway[0] != '\0' && hp != NULL &&
		    hp->h_addr_list[1] != NULL) {
			hp->h_addr_list++;
			memcpy(&so_gate.sin.sin_addr, hp->h_addr_list[0],
			    MIN(hp->h_length, sizeof(so_gate.sin.sin_addr)));
		} else
			break;
	}
	if (*cmd == 'g')
		exit(0);
	oerrno = errno;
	(void) printf("%s %s %s", cmd, ishost ? "host" : "net", dest);
	if (gateway[0] != '\0') {
		(void) printf(": gateway %s", gateway);
		if (attempts > 1 && ret == 0 && af == AF_INET)
			(void) printf(" (%s)", inet_ntoa(so_gate.sin.sin_addr));
	}
	if (ret == 0)
		(void) printf("\n");
	else
		(void) printf(": %s\n", route_strerror(oerrno));
}

static void
flushroutes(int argc, char **argv)
{
	size_t needed;
	int mib[6], rlen, seqno = 0;
	char *buf, *next, *lim;
	struct rt_msghdr *rtm;

	if (uid_e != 0)
		errx(EX_NOPERM, "must be root to alter routing table");
	(void) shutdown(s, 0);
	if (argc > 1) {
		argv++;
		if (argc == 2 && **argv == '-') {
			switch (keyword(*argv + 1)) {
			case K_INET: af = AF_INET; break;
			case K_INET6: af = AF_INET6; break;
			case K_LINK: af = AF_LINK; break;
			default: usage(*argv);
			}
		} else
			usage(*argv);
	}
	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = 0;
	mib[4] = NET_RT_DUMP;
	mib[5] = 0;
	if (sysctl(mib, 6, NULL, &needed, NULL, 0) < 0)
		err(EX_OSERR, "route-sysctl-estimate");
	if ((buf = malloc(needed)) == NULL)
		errx(EX_OSERR, "malloc failed");
	if (sysctl(mib, 6, buf, &needed, NULL, 0) < 0)
		err(EX_OSERR, "route-sysctl-get");
	lim = buf + needed;
	if (verbose != 0)
		(void) printf("Examining routing table from sysctl\n");
	for (next = buf; next < lim; next += rtm->rtm_msglen) {
		rtm = (struct rt_msghdr *)(void *)next;
		if (verbose != 0)
			print_rtmsg(rtm, rtm->rtm_msglen);
		if ((rtm->rtm_flags & RTF_GATEWAY) == 0)
			continue;
		if (af != 0) {
			struct sockaddr *sa =
			    (struct sockaddr *)(void *)(rtm + 1);

			if (sa->sa_family != af)
				continue;
		}
		if (debugonly != 0)
			continue;
		rtm->rtm_type = RTM_DELETE;
		rtm->rtm_seq = seqno;
		rlen = (int)write(s, next, rtm->rtm_msglen);
		if (rlen < (int)rtm->rtm_msglen) {
			warn("write to routing socket");
			(void) printf("got only %d for rlen\n", rlen);
			break;
		}
		seqno++;
		if (qflag != 0)
			continue;
		if (verbose != 0)
			print_rtmsg(rtm, rlen);
		else {
			struct sockaddr *sa =
			    (struct sockaddr *)(void *)(rtm + 1);

			(void) printf("%-20.20s ",
			    (rtm->rtm_flags & RTF_HOST) != 0 ?
			    routename(sa) : netname(sa));
			sa = (struct sockaddr *)(void *)((char *)(void *)sa +
			    ROUNDUP(sa->sa_len));
			(void) printf("%-20.20s ", routename(sa));
			(void) printf("done\n");
		}
	}
	free(buf);
}

static void
interfaces(void)
{
	size_t needed;
	int mib[6];
	char *buf, *lim, *next;
	struct rt_msghdr *rtm;

	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = 0;
	mib[4] = NET_RT_IFLIST;
	mib[5] = 0;
	if (sysctl(mib, 6, NULL, &needed, NULL, 0) < 0)
		err(EX_OSERR, "route-sysctl-estimate");
	if ((buf = malloc(needed)) == NULL)
		errx(EX_OSERR, "malloc failed");
	if (sysctl(mib, 6, buf, &needed, NULL, 0) < 0)
		err(EX_OSERR, "actual retrieval of interface table");
	lim = buf + needed;
	for (next = buf; next < lim; next += rtm->rtm_msglen) {
		rtm = (struct rt_msghdr *)(void *)next;
		print_rtmsg(rtm, rtm->rtm_msglen);
	}
	free(buf);
}

static bool
match_msg_flags(int msg_flags)
{
#define CHECK_NO_FLAG(f) \
	if ((monitor_no_flags & (RTF_##f)) != 0 && \
	    (msg_flags & (RTF_##f)) != 0) return false;
#define CHECK_FLAG(f) \
	if ((monitor_flags & (RTF_##f)) != 0 && \
	    (msg_flags & (RTF_##f)) == 0) return false;
	CHECK_NO_FLAG(UP); CHECK_NO_FLAG(GATEWAY); CHECK_NO_FLAG(HOST);
	CHECK_NO_FLAG(REJECT); CHECK_NO_FLAG(DYNAMIC);
	CHECK_NO_FLAG(MODIFIED); CHECK_NO_FLAG(DONE);
	CHECK_NO_FLAG(DELCLONE); CHECK_NO_FLAG(CLONING);
	CHECK_NO_FLAG(XRESOLVE); CHECK_NO_FLAG(LLINFO);
	CHECK_NO_FLAG(STATIC); CHECK_NO_FLAG(BLACKHOLE);
	CHECK_NO_FLAG(NOIFREF); CHECK_NO_FLAG(PROTO2);
	CHECK_NO_FLAG(PROTO1); CHECK_NO_FLAG(PRCLONING);
	CHECK_NO_FLAG(WASCLONED); CHECK_NO_FLAG(PROTO3);
	CHECK_NO_FLAG(PINNED); CHECK_NO_FLAG(LOCAL);
	CHECK_NO_FLAG(BROADCAST); CHECK_NO_FLAG(MULTICAST);
	CHECK_NO_FLAG(IFSCOPE); CHECK_NO_FLAG(CONDEMNED);
	CHECK_NO_FLAG(IFREF); CHECK_NO_FLAG(PROXY);
	CHECK_NO_FLAG(ROUTER); CHECK_NO_FLAG(DEAD);
	CHECK_NO_FLAG(GLOBAL);
	CHECK_FLAG(UP); CHECK_FLAG(GATEWAY); CHECK_FLAG(HOST);
	CHECK_FLAG(REJECT); CHECK_FLAG(DYNAMIC);
	CHECK_FLAG(MODIFIED); CHECK_FLAG(DONE);
	CHECK_FLAG(DELCLONE); CHECK_FLAG(CLONING);
	CHECK_FLAG(XRESOLVE); CHECK_FLAG(LLINFO);
	CHECK_FLAG(STATIC); CHECK_FLAG(BLACKHOLE);
	CHECK_FLAG(NOIFREF); CHECK_FLAG(PROTO2);
	CHECK_FLAG(PROTO1); CHECK_FLAG(PRCLONING);
	CHECK_FLAG(WASCLONED); CHECK_FLAG(PROTO3);
	CHECK_FLAG(PINNED); CHECK_FLAG(LOCAL);
	CHECK_FLAG(BROADCAST); CHECK_FLAG(MULTICAST);
	CHECK_FLAG(IFSCOPE); CHECK_FLAG(CONDEMNED);
	CHECK_FLAG(IFREF); CHECK_FLAG(PROXY);
	CHECK_FLAG(ROUTER); CHECK_FLAG(DEAD);
	CHECK_FLAG(GLOBAL);
#undef CHECK_NO_FLAG
#undef CHECK_FLAG
	return true;
}

static unsigned short
get_link_idx(char *cp, int addrs)
{
	unsigned short val = 0;
	int i;

	for (i = 1; i; i <<= 1) {
		if ((i & addrs) != 0) {
			struct sockaddr *sa = (struct sockaddr *)(void *)cp;

			if (sa->sa_family == AF_LINK) {
				val = ((struct sockaddr_dl *)(void *)sa)->sdl_index;
				break;
			}
			ADVANCE(cp, sa);
		}
	}
	return val;
}

static unsigned short
get_msg_if_index(struct rt_msghdr *rtm)
{
	unsigned short val = 0;

	switch (rtm->rtm_type) {
	case RTM_IFINFO: {
		struct if_msghdr *ifm = (struct if_msghdr *)(void *)rtm;

		val = ifm->ifm_index;
		if (val == 0)
			val = get_link_idx((char *)(void *)(ifm + 1),
			    ifm->ifm_addrs);
		break;
	}
	case RTM_NEWADDR:
	case RTM_DELADDR: {
		struct ifa_msghdr *ifam =
		    (struct ifa_msghdr *)(void *)rtm;

		val = ifam->ifam_index;
		if (val == 0)
			val = get_link_idx((char *)(void *)(ifam + 1),
			    ifam->ifam_addrs);
		break;
	}
	case RTM_NEWMADDR:
	case RTM_DELMADDR: {
		struct ifma_msghdr *ifmam =
		    (struct ifma_msghdr *)(void *)rtm;

		val = ifmam->ifmam_index;
		if (val == 0)
			val = get_link_idx((char *)(void *)(ifmam + 1),
			    ifmam->ifmam_addrs);
		break;
	}
	default:
		val = rtm->rtm_index;
		if (val == 0)
			val = get_link_idx((char *)(void *)(rtm + 1),
			    rtm->rtm_addrs);
		break;
	}
	return val;
}

static bool
match_monitor_filter(struct rt_msghdr *rtm)
{
	if (rtm->rtm_version != RTM_VERSION)
		return true;
	if (monitor_type != 0 &&
	    (monitor_type & (1UL << rtm->rtm_type)) == 0)
		return false;
	if (monitor_no_type != 0 &&
	    (monitor_no_type & (1UL << rtm->rtm_type)) != 0)
		return false;
	if (monitor_ifindex_match != 0) {
		unsigned short val = get_msg_if_index(rtm);

		if (monitor_ifindex_match == 1 &&
		    val != monitor_ifindex)
			return false;
		if (monitor_ifindex_match == 2 &&
		    val == monitor_ifindex)
			return false;
	}
	if (monitor_flags != 0 || monitor_no_flags != 0) {
		switch (rtm->rtm_type) {
		case RTM_IFINFO: {
			struct if_msghdr *ifm =
			    (struct if_msghdr *)(void *)rtm;

			if (!match_msg_flags(ifm->ifm_flags))
				return false;
			break;
		}
		case RTM_NEWADDR:
		case RTM_DELADDR: {
			struct ifa_msghdr *ifam =
			    (struct ifa_msghdr *)(void *)rtm;

			if (!match_msg_flags(ifam->ifam_flags))
				return false;
			break;
		}
		case RTM_NEWMADDR:
		case RTM_DELMADDR: {
			struct ifma_msghdr *ifmam =
			    (struct ifma_msghdr *)(void *)rtm;

			if (!match_msg_flags(ifmam->ifmam_flags))
				return false;
			break;
		}
		default:
			if (!match_msg_flags(rtm->rtm_flags))
				return false;
			break;
		}
	}
	return true;
}

static void
parse_monitor_parameters(int argc, char **argv)
{
	int key;

	while (--argc > 0) {
		char *str;
		bool no = false;

		++argv;
		if (**argv != '-') {
			errx(EX_USAGE, "unsuported parameter \"%s\"", *argv + 1);
		}
		str = 1 + *argv;
		if (strncmp(str, "no", 2) == 0) {
			str += 2;
			no = true;
		}
		switch (key = keyword(str)) {
#define CASE_TYPE(suffix, kwcase, rtmtype) \
	case kwcase: \
		if (no) monitor_no_type |= (1UL << (rtmtype)); \
		else monitor_type |= (1UL << (rtmtype)); \
		break;
			CASE_TYPE(ADD, K_ADD, RTM_ADD);
			CASE_TYPE(DELETE, K_DELETE, RTM_DELETE);
			CASE_TYPE(CHANGE, K_CHANGE, RTM_CHANGE);
			CASE_TYPE(GET, K_GET, RTM_GET);
			CASE_TYPE(REDIRECT, K_REDIRECT, RTM_REDIRECT);
			CASE_TYPE(MISS, K_MISS, RTM_MISS);
			CASE_TYPE(LOCK, K_LOCK, RTM_LOCK);
			CASE_TYPE(RESOLVE, K_RESOLVE, RTM_RESOLVE);
			CASE_TYPE(NEWADDR, K_NEWADDR, RTM_NEWADDR);
			CASE_TYPE(DELADDR, K_DELADDR, RTM_DELADDR);
			CASE_TYPE(IFINFO, K_IFINFO, RTM_IFINFO);
			CASE_TYPE(NEWMADDR, K_NEWMADDR, RTM_NEWMADDR);
			CASE_TYPE(DELMADDR, K_DELMADDR, RTM_DELMADDR);
			CASE_TYPE(IFINFO2, K_IFINFO2, RTM_IFINFO2);
			CASE_TYPE(NEWMADDR2, K_NEWMADDR2, RTM_NEWMADDR2);
			CASE_TYPE(GET2, K_GET2, RTM_GET2);
			CASE_TYPE(GET_SILENT, K_GET_SILENT, RTM_GET_SILENT);
			CASE_TYPE(GET_EXT, K_GET_EXT, RTM_GET_EXT);
#undef CASE_TYPE
#define CASE_FLAG(kwcase, flag) \
	case kwcase: \
		if (no) monitor_no_flags |= (flag); \
		else monitor_flags |= (flag); \
		break;
			CASE_FLAG(K_UP, RTF_UP);
			CASE_FLAG(K_GATEWAY, RTF_GATEWAY);
			CASE_FLAG(K_HOST, RTF_HOST);
			CASE_FLAG(K_REJECT, RTF_REJECT);
			CASE_FLAG(K_DYNAMIC, RTF_DYNAMIC);
			CASE_FLAG(K_MODIFIED, RTF_MODIFIED);
			CASE_FLAG(K_DONE, RTF_DONE);
			CASE_FLAG(K_DELCLONE, RTF_DELCLONE);
			CASE_FLAG(K_CLONING, RTF_CLONING);
			CASE_FLAG(K_XRESOLVE, RTF_XRESOLVE);
			CASE_FLAG(K_LLINFO, RTF_LLINFO);
			CASE_FLAG(K_STATIC, RTF_STATIC);
			CASE_FLAG(K_BLACKHOLE, RTF_BLACKHOLE);
			CASE_FLAG(K_NOIFREF, RTF_NOIFREF);
			CASE_FLAG(K_PROTO2, RTF_PROTO2);
			CASE_FLAG(K_PROTO1, RTF_PROTO1);
			CASE_FLAG(K_PRCLONING, RTF_PRCLONING);
			CASE_FLAG(K_WASCLONED, RTF_WASCLONED);
			CASE_FLAG(K_PROTO3, RTF_PROTO3);
			CASE_FLAG(K_PINNED, RTF_PINNED);
			CASE_FLAG(K_LOCAL, RTF_LOCAL);
			CASE_FLAG(K_BROADCAST, RTF_BROADCAST);
			CASE_FLAG(K_MULTICAST, RTF_MULTICAST);
			CASE_FLAG(K_IFSCOPE, RTF_IFSCOPE);
			CASE_FLAG(K_CONDEMNED, RTF_CONDEMNED);
			CASE_FLAG(K_IFREF, RTF_IFREF);
			CASE_FLAG(K_PROXY, RTF_PROXY);
			CASE_FLAG(K_ROUTER, RTF_ROUTER);
			CASE_FLAG(K_DEAD, RTF_DEAD);
			CASE_FLAG(K_GLOBAL, RTF_GLOBAL);
#undef CASE_FLAG
			case K_IFINDEX: {
				char *ep;

				if (--argc == 0)
					usage(NULL);
				++argv;
				if (**argv == '\0')
					errx(EX_USAGE, "empty interface index: \"%s\"",
					    *argv);
				monitor_ifindex =
				    (unsigned int)strtoul(*argv, &ep, 0);
				if (*ep == '\0') {
					if (monitor_ifindex > USHRT_MAX)
						errx(EX_USAGE,
						    "interface index to big \"%s\"",
						    *argv);
					if (monitor_ifindex != 0) {
						char ifname[IF_NAMESIZE];

						if (if_indextoname(
						    monitor_ifindex, ifname) == NULL)
							warnx("no name for interface index: \"%s\"",
							    *argv);
					}
				} else {
					if ((monitor_ifindex =
					    if_nametoindex(*argv)) == 0)
						errx(EX_USAGE, "bad interface name: \"%s\"",
						    *argv);
				}
				monitor_ifindex_match = no ? 2 : 1;
				break;
			}
			default:
				errx(EX_USAGE, "unsuported parameter \"%s\"",
				    *argv);
		}
	}
}

static void
monitor(int argc, char **argv)
{
	if (argc > 1)
		parse_monitor_parameters(argc, argv);
	verbose += 1;
	if (debugonly != 0) {
		interfaces();
		exit(0);
	}
	for (;;) {
		char msg[2048];
		time_t now;
		ssize_t n = read(s, msg, sizeof(msg));

		now = time(NULL);
		if (n <= 0)
			continue;
		if (!match_monitor_filter((struct rt_msghdr *)(void *)msg))
			continue;
		(void) printf("\ngot message of size %ld on %s",
		    (long)n, ctime(&now));
		print_rtmsg((struct rt_msghdr *)(void *)msg, (int)n);
	}
}

int
main(int argc, char **argv)
{
	int ch;

	if (argc < 2)
		usage(NULL);
	while ((ch = getopt(argc, argv, "nqdtv")) != -1) {
		switch (ch) {
		case 'n': nflag = 1; break;
		case 'q': qflag = 1; break;
		case 'v': verbose = 1; break;
		case 't': tflag = 1; break;
		case 'd': debugonly = 1; break;
		case '?':
		default: usage(NULL);
		}
	}
	argc -= optind;
	argv += optind;
	pid_v = (int)getpid();
	uid_e = (int)geteuid();
	if (tflag != 0)
		s = open("/dev/null", O_WRONLY);
	else
		s = socket(PF_ROUTE, SOCK_RAW, 0);
	if (s < 0)
		err(EX_OSERR, "socket");
	(void) setuid((uid_t)uid_e);
	if (argv[0] != NULL) {
		switch (keyword(argv[0])) {
		case K_GET:
			uid_e = 0;
			/* fall through */
		case K_CHANGE:
		case K_ADD:
		case K_DELETE:
			newroute(argc, argv);
			exit(0);
		case K_MONITOR:
			monitor(argc, argv);
			break;
		case K_FLUSH:
			flushroutes(argc, argv);
			exit(0);
		default:
			break;
		}
	}
	usage(argv[0]);
	return 0;
}
