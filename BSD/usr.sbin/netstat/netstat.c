/* SPDX-License-Identifier: MPL-2.0
 *
 * netstat -- routing table and interface reports in Apple's netstat(1)
 * display format.
 *
 * Format reference: Apple network_cmds netstat.tproj (route.c, if.c,
 * mcast.c), studied as published APSL-2.0 source; every byte of the output
 * is pinned by host probes (tools/tests/B78-probe.sh, B81-probe.sh,
 * B95-netstat-probe.sh) against the macOS netstat binary. Routing data
 * comes from the public NET_RT_DUMP2/NET_RT_STAT/NET_RT_TRASH sysctls
 * (rt_msghdr2, rtstat), interface data from NET_RT_IFLIST2 (if_msghdr2,
 * ifa_msghdr, ifma_msghdr2).
 */
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/mbuf.h>

#include <net/ethernet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_mib.h>
#include <net/if_types.h>
#include <net/route.h>

#include <netinet/in.h>
#include <netinet/in_systm.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <sys/socketvar.h>
#include <sys/un.h>
#include <sys/unpcb.h>
#include <netinet/in_pcb.h>
#include <netinet/ip_var.h>
#include <netinet/icmp_var.h>
#include <netinet/igmp_var.h>
#include <netinet/icmp6.h>
#include <netinet6/ip6_var.h>
#include <netinet6/mld6_var.h>
#define TCPSTATES
#include <netinet/tcp_fsm.h>
#include <netinet/tcp_var.h>
#include <netinet/udp.h>
#include <netinet/udp_var.h>
#include <netinet6/in6_var.h>

#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef NI_WITHSCOPEID
#define NI_WITHSCOPEID 0
#endif

/* In the host SDK's route.h; the ravynOS SDK omits it. */
#ifndef RTF_GLOBAL
#define RTF_GLOBAL 0x40000000
#endif

#define ROUNDUP(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))

#define C(x)	((x) & 0xff)

static int aflag, bflag, dflag, gflag, iflag, nflag, rflag, tflag, Wflag;
static int sflag, lflag, Lflag, Aflag, mflag, interval;
static int vflag, uflag, qflag, Sflag, xflag, zflag, Rflag;
static int af = AF_UNSPEC;
static const char *ifname;
static const char *proto_name;

/*
 * Flags legend, same bit order as Apple's netstat.
 */
struct bits {
	uint32_t b_mask;
	char b_val;
};

static const struct bits bits[] = {
	{ RTF_UP,	'U' },
	{ RTF_GATEWAY,	'G' },
	{ RTF_HOST,	'H' },
	{ RTF_REJECT,	'R' },
	{ RTF_DYNAMIC,	'D' },
	{ RTF_MODIFIED,	'M' },
	{ RTF_MULTICAST,	'm' },
	{ RTF_DONE,	'd' },
	{ RTF_CLONING,	'C' },
	{ RTF_XRESOLVE,	'X' },
	{ RTF_LLINFO,	'L' },
	{ RTF_STATIC,	'S' },
	{ RTF_PROTO1,	'1' },
	{ RTF_PROTO2,	'2' },
	{ RTF_WASCLONED,	'W' },
	{ RTF_PRCLONING,	'c' },
	{ RTF_PROTO3,	'3' },
	{ RTF_BLACKHOLE,	'B' },
	{ RTF_BROADCAST,	'b' },
	{ RTF_IFSCOPE,	'I' },
	{ RTF_IFREF,	'i' },
	{ RTF_PROXY,	'Y' },
	{ RTF_ROUTER,	'r' },
#ifdef RTF_GLOBAL
	{ RTF_GLOBAL,	'g' },
#endif
	{ 0, 0 }
};

/* Column widths, each followed by one space, as Apple's netstat. */
#define WID_DST(f) \
	((f) == AF_INET6 ? (Wflag ? 53 : (nflag ? 39 : 18)) : 18)
#define WID_GW(f)	WID_DST(f)
#define WID_IF(f)	14

static void
pr_family(int fam)
{
	const char *afname;

	switch (fam) {
	case AF_INET:
		afname = "Internet";
		break;
	case AF_INET6:
		afname = "Internet6";
		break;
	default:
		afname = NULL;
		break;
	}
	if (afname != NULL)
		printf("\n%s:\n", afname);
	else
		printf("\nProtocol Family %d:\n", fam);
}

static void
pr_rthdr(int fam)
{
	printf("%-*.*s %-*.*s %-10.10s %*.*s %6s\n",
	    WID_DST(fam), WID_DST(fam), "Destination",
	    WID_GW(fam), WID_GW(fam), "Gateway",
	    "Flags", WID_IF(fam), WID_IF(fam), "Netif", "Expire");
}

static void
get_rtaddrs(int addrs, struct sockaddr *sa, struct sockaddr **rti_info)
{
	int i;

	for (i = 0; i < RTAX_MAX; i++) {
		if (addrs & (1 << i)) {
			rti_info[i] = sa;
			sa = (struct sockaddr *)(ROUNDUP(sa->sa_len) + (char *)sa);
		} else {
			rti_info[i] = NULL;
		}
	}
}

static char *
routename(uint32_t in)
{
	char *cp = NULL;
	static char line[MAXHOSTNAMELEN];

	if (!nflag) {
		struct hostent *hp = gethostbyaddr((char *)&in,
		    sizeof(struct in_addr), AF_INET);
		if (hp != NULL)
			cp = hp->h_name;
	}
	if (cp != NULL) {
		strlcpy(line, cp, sizeof(line));
	} else {
		in = ntohl(in);
		snprintf(line, sizeof(line), "%u.%u.%u.%u",
		    C(in >> 24), C(in >> 16), C(in >> 8), C(in));
	}
	return line;
}

static uint32_t
forgemask(uint32_t a)
{
	uint32_t m;

	if (IN_CLASSA(a))
		m = IN_CLASSA_NET;
	else if (IN_CLASSB(a))
		m = IN_CLASSB_NET;
	else
		m = IN_CLASSC_NET;
	return m;
}

static void
domask(char *dst, uint32_t addr, uint32_t mask)
{
	int b, i;

	if (!mask || (forgemask(addr) == mask)) {
		*dst = '\0';
		return;
	}
	i = 0;
	for (b = 0; b < 32; b++) {
		if (mask & (1U << b)) {
			int bb;

			i = b;
			for (bb = b + 1; bb < 32; bb++) {
				if (!(mask & (1U << bb))) {
					i = -1;
					break;
				}
			}
			break;
		}
	}
	if (i == -1)
		snprintf(dst, 10, "&0x%x", mask);
	else
		snprintf(dst, 10, "/%d", 32 - i);
}

static char *
netname(uint32_t in, uint32_t mask)
{
	char *cp = NULL;
	static char line[MAXHOSTNAMELEN];
	struct netent *np = NULL;
	uint32_t net, omask, dmask;
	uint32_t i;

	i = ntohl(in);
	dmask = forgemask(i);
	omask = mask;
	if (!nflag && i) {
		net = i & dmask;
		if ((np = getnetbyaddr(i, AF_INET)) == NULL && net != i)
			np = getnetbyaddr(net, AF_INET);
		if (np != NULL)
			cp = np->n_name;
	}
	if (cp != NULL) {
		strlcpy(line, cp, sizeof(line));
	} else {
		switch (dmask) {
		case IN_CLASSA_NET:
			if ((i & IN_CLASSA_HOST) == 0) {
				snprintf(line, sizeof(line), "%u", C(i >> 24));
				break;
			}
			/* FALLTHROUGH */
		case IN_CLASSB_NET:
			if ((i & IN_CLASSB_HOST) == 0) {
				snprintf(line, sizeof(line), "%u.%u",
				    C(i >> 24), C(i >> 16));
				break;
			}
			/* FALLTHROUGH */
		case IN_CLASSC_NET:
			if ((i & IN_CLASSC_HOST) == 0) {
				snprintf(line, sizeof(line), "%u.%u.%u",
				    C(i >> 24), C(i >> 16), C(i >> 8));
				break;
			}
			/* FALLTHROUGH */
		default:
			snprintf(line, sizeof(line), "%u.%u.%u.%u",
			    C(i >> 24), C(i >> 16), C(i >> 8), C(i));
			break;
		}
	}
	domask(line + strlen(line), i, omask);
	return line;
}

static char *
netname6(struct sockaddr_in6 *sa6, struct sockaddr *sam)
{
	static char line[MAXHOSTNAMELEN];
	u_char *lim;
	int masklen, illegal = 0, flag = NI_WITHSCOPEID;
	struct in6_addr *mask = sam ? &((struct sockaddr_in6 *)sam)->sin6_addr : NULL;

	if (sam && sam->sa_len == 0) {
		masklen = 0;
	} else if (mask != NULL) {
		u_char *p = (u_char *)mask;

		for (masklen = 0, lim = p + 16; p < lim; p++) {
			switch (*p) {
			case 0xff:
				masklen += 8;
				break;
			case 0xfe:
				masklen += 7;
				break;
			case 0xfc:
				masklen += 6;
				break;
			case 0xf8:
				masklen += 5;
				break;
			case 0xf0:
				masklen += 4;
				break;
			case 0xe0:
				masklen += 3;
				break;
			case 0xc0:
				masklen += 2;
				break;
			case 0x80:
				masklen += 1;
				break;
			case 0x00:
				break;
			default:
				illegal++;
				break;
			}
		}
		if (illegal)
			fprintf(stderr, "illegal prefixlen\n");
	} else {
		masklen = 128;
	}
	if (masklen == 0 && IN6_IS_ADDR_UNSPECIFIED(&sa6->sin6_addr))
		return "default";

	if (nflag)
		flag |= NI_NUMERICHOST;
	getnameinfo((struct sockaddr *)sa6, sa6->sin6_len, line, sizeof(line),
	    NULL, 0, flag);
	if (nflag)
		snprintf(&line[strlen(line)], sizeof(line) - strlen(line),
		    "/%d", masklen);
	return line;
}

static char *
routename6(struct sockaddr_in6 *sa6)
{
	static char line[MAXHOSTNAMELEN];
	int flag = NI_WITHSCOPEID;
	struct sockaddr_in6 sa6_local = { 0 };

	sa6_local.sin6_len = sizeof(sa6_local);
	sa6_local.sin6_family = AF_INET6;
	sa6_local.sin6_addr = sa6->sin6_addr;
	sa6_local.sin6_scope_id = sa6->sin6_scope_id;

	if (nflag)
		flag |= NI_NUMERICHOST;
	getnameinfo((struct sockaddr *)&sa6_local, sa6_local.sin6_len,
	    line, sizeof(line), NULL, 0, flag);
	return line;
}

static void
p_sockaddr(struct sockaddr *sa, struct sockaddr *mask, int flags, int width)
{
	char workbuf[128], *cplim;
	char *cp = workbuf;

	switch (sa->sa_family) {
	case AF_INET: {
		struct sockaddr_in *sin = (struct sockaddr_in *)sa;

		if (sin->sin_addr.s_addr == INADDR_ANY && mask != NULL &&
		    (ntohl(((struct sockaddr_in *)mask)->sin_addr.s_addr) == 0L ||
		    mask->sa_len == 0))
			cp = "default";
		else if (flags & RTF_HOST)
			cp = routename(sin->sin_addr.s_addr);
		else if (mask != NULL)
			cp = netname(sin->sin_addr.s_addr,
			    ntohl(((struct sockaddr_in *)mask)->sin_addr.s_addr));
		else
			cp = netname(sin->sin_addr.s_addr, 0L);
		break;
	}
	case AF_INET6: {
		struct sockaddr_in6 *sa6 = (struct sockaddr_in6 *)sa;
		struct in6_addr *in6 = &sa6->sin6_addr;

		if (IN6_IS_ADDR_LINKLOCAL(in6) ||
		    IN6_IS_ADDR_MC_NODELOCAL(in6) ||
		    IN6_IS_ADDR_MC_LINKLOCAL(in6)) {
			sa6->sin6_scope_id = (u_int32_t)
			    ntohs(*(u_short *)&in6->s6_addr[2]);
			*(u_short *)&in6->s6_addr[2] = 0;
		}
		if (flags & RTF_HOST)
			cp = routename6(sa6);
		else if (mask != NULL)
			cp = netname6(sa6, mask);
		else
			cp = netname6(sa6, NULL);
		break;
	}
	case AF_LINK: {
		struct sockaddr_dl *sdl = (struct sockaddr_dl *)sa;

		if (sdl->sdl_nlen == 0 && sdl->sdl_alen == 0 &&
		    sdl->sdl_slen == 0) {
			snprintf(workbuf, sizeof(workbuf), "link#%d",
			    sdl->sdl_index);
		} else {
			switch (sdl->sdl_type) {
			case IFT_ETHER: {
				int i;
				u_char *lla = (u_char *)sdl->sdl_data +
				    sdl->sdl_nlen;

				cplim = "";
				for (i = 0; i < sdl->sdl_alen; i++, lla++) {
					cp += snprintf(cp, sizeof(workbuf) -
					    (cp - workbuf), "%s%x", cplim, *lla);
					cplim = ":";
				}
				cp = workbuf;
				break;
			}
			default:
				cp = link_ntoa(sdl);
				break;
			}
		}
		break;
	}
	default: {
		u_char *s = (u_char *)sa->sa_data, *slim;

		slim = sa->sa_len + (u_char *)sa;
		cplim = cp + sizeof(workbuf) - 6;
		cp += snprintf(cp, sizeof(workbuf) - (cp - workbuf), "(%d)",
		    sa->sa_family);
		while (s < slim && cp < cplim) {
			cp += snprintf(cp, sizeof(workbuf) - (cp - workbuf),
			    " %02x", *s++);
			if (s < slim)
				cp += snprintf(cp, sizeof(workbuf) -
				    (cp - workbuf), "%02x", *s++);
		}
		cp = workbuf;
	}
	}
	if (width < 0)
		printf("%s ", cp);
	else if (nflag)
		printf("%-*s ", width, cp);
	else
		printf("%-*.*s ", width, width, cp);
}

static void
p_flags(int f)
{
	char name[33], *flags;
	const struct bits *p = bits;

	for (flags = name; p->b_mask; p++) {
		if (p->b_mask & f)
			*flags++ = p->b_val;
	}
	*flags = '\0';
	printf("%-10.10s ", name);
}

static void
np_rtentry(struct rt_msghdr2 *rtm)
{
	struct sockaddr *sa = (struct sockaddr *)(rtm + 1);
	struct sockaddr *rti_info[RTAX_MAX];
	static int old_fam;
	int fam;
	u_short lastindex = 0xffff;
	static char ifname[IFNAMSIZ + 1];
	union {
		uint32_t dummy;
		struct sockaddr u_sa;
		u_short u_data[128];
	} addr, mask;

	if ((rtm->rtm_flags & RTF_WASCLONED) &&
	    (rtm->rtm_parentflags & RTF_PRCLONING) && !aflag)
		return;

	fam = sa->sa_family;
	if (af != AF_UNSPEC && af != fam)
		return;
	if (fam != old_fam) {
		pr_family(fam);
		pr_rthdr(fam);
		old_fam = fam;
	}
	get_rtaddrs(rtm->rtm_addrs, sa, rti_info);
	memset(&addr, 0, sizeof(addr));
	if (rtm->rtm_addrs & RTA_DST)
		memcpy(&addr, rti_info[RTAX_DST], rti_info[RTAX_DST]->sa_len);
	memset(&mask, 0, sizeof(mask));
	if (rtm->rtm_addrs & RTA_NETMASK)
		memcpy(&mask, rti_info[RTAX_NETMASK],
		    rti_info[RTAX_NETMASK]->sa_len);
	p_sockaddr(&addr.u_sa, &mask.u_sa, rtm->rtm_flags,
	    WID_DST(addr.u_sa.sa_family));
	p_sockaddr(rti_info[RTAX_GATEWAY], NULL, RTF_HOST,
	    WID_GW(addr.u_sa.sa_family));
	p_flags(rtm->rtm_flags);
	if (rtm->rtm_index != lastindex) {
		if_indextoname(rtm->rtm_index, ifname);
		lastindex = rtm->rtm_index;
	}
	printf("%*.*s", WID_IF(addr.u_sa.sa_family),
	    WID_IF(addr.u_sa.sa_family), ifname);
	if (rtm->rtm_rmx.rmx_expire) {
		time_t expire_time;

		if ((expire_time = rtm->rtm_rmx.rmx_expire - time(NULL)) > 0)
			printf(" %6d", (int)expire_time);
		else
			printf(" %6s", "!");
	} else {
		printf(" %6s", "");
	}
	putchar('\n');
}

static int
routepr(void)
{
	size_t needed, extra_space;
	int mib[6];
	char *buf, *next, *lim;
	struct rt_msghdr2 *rtm;
	int try = 1;

	printf("Routing tables\n");
again:
	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = 0;
	mib[4] = NET_RT_DUMP2;
	mib[5] = 0;
	if (sysctl(mib, 6, NULL, &needed, NULL, 0) < 0) {
		warn("sysctl: net.route.0.0.dump estimate");
		return -1;
	}
	extra_space = needed / 2;
	if (needed <= (SIZE_MAX - extra_space))
		needed += extra_space;
	if ((buf = malloc(needed)) == NULL) {
		warn("malloc(%lu)", (unsigned long)needed);
		return -1;
	}
	if (sysctl(mib, 6, buf, &needed, NULL, 0) < 0) {
		if (errno == ENOMEM && try < 10) {
			free(buf);
			try++;
			goto again;
		}
		warn("sysctl: net.route.0.0.dump");
		free(buf);
		return -1;
	}
	lim = buf + needed;
	for (next = buf; next < lim; next += rtm->rtm_msglen) {
		rtm = (struct rt_msghdr2 *)next;
		np_rtentry(rtm);
	}
	free(buf);
	return 0;
}

/*
 * Interface report (-i): one row per interface and per configured address,
 * from the NET_RT_IFLIST2 routing dump.
 */
static void
show_stat(int width, uint64_t value, int show)
{
	if (show)
		printf("%*llu", width, (unsigned long long)value);
	else
		printf("%*s", width, "-");
}

static void
pr_ifhdr(void)
{
	printf("%-10.10s %-5.5s %-13.13s %-15.15s %8.8s %5.5s",
	    "Name", "Mtu", "Network", "Address", "Ipkts", "Ierrs");
	if (bflag)
		printf(" %10.10s", "Ibytes");
	printf(" %8.8s %5.5s", "Opkts", "Oerrs");
	if (bflag)
		printf(" %10.10s", "Obytes");
	printf(" %5s", "Coll");
	if (tflag)
		printf(" %s", "Time");
	if (dflag)
		printf(" %s", "Drop");
	putchar('\n');
}

static void
multipr(int family, char *buf, char *lim)
{
	char *next;
	char ntop[INET6_ADDRSTRLEN];

	for (next = buf; next < lim; ) {
		struct ifma_msghdr2 *ifmam = (struct ifma_msghdr2 *)(void *)next;
		struct sockaddr *rti_info[RTAX_MAX];
		struct sockaddr *sa;
		const char *fmt = NULL;

		next += ifmam->ifmam_msglen;
		if (ifmam->ifmam_type == RTM_IFINFO2)
			break;
		else if (ifmam->ifmam_type != RTM_NEWMADDR2)
			continue;
		get_rtaddrs(ifmam->ifmam_addrs, (struct sockaddr *)(ifmam + 1),
		    rti_info);
		sa = rti_info[RTAX_IFA];
		if (sa->sa_family != family)
			continue;
		switch (sa->sa_family) {
		case AF_INET: {
			struct sockaddr_in *sin = (struct sockaddr_in *)sa;

			fmt = routename(sin->sin_addr.s_addr);
			break;
		}
		case AF_INET6: {
			struct sockaddr_in6 sin6;

			memcpy(&sin6, sa, sizeof(sin6));
			if (IN6_IS_ADDR_LINKLOCAL(&sin6.sin6_addr) ||
			    IN6_IS_ADDR_MC_NODELOCAL(&sin6.sin6_addr) ||
			    IN6_IS_ADDR_MC_LINKLOCAL(&sin6.sin6_addr)) {
				sin6.sin6_scope_id = ntohs(*(u_int16_t *)
				    &sin6.sin6_addr.s6_addr[2]);
				sin6.sin6_addr.s6_addr[2] = 0;
				sin6.sin6_addr.s6_addr[3] = 0;
			}
			printf("%23s %-19.19s(refs: %d)\n", "",
			    inet_ntop(AF_INET6, &sin6.sin6_addr, ntop,
			    sizeof(ntop)), ifmam->ifmam_refcount);
			break;
		}
		case AF_LINK: {
			struct sockaddr_dl *sdl = (struct sockaddr_dl *)sa;

			switch (sdl->sdl_type) {
			case IFT_ETHER:
			case IFT_FDDI:
				fmt = ether_ntoa((struct ether_addr *)LLADDR(sdl));
				break;
			}
			break;
		}
		}
		if (fmt != NULL)
			printf("%23s %s\n", "", fmt);
	}
}

/*
 * Multicast group memberships (-g).  getifmaddrs() walks NET_RT_IFLIST2 and
 * returns the RTM_NEWMADDR2 entries (ifma_msghdr2) as ifmaddrs.  Format
 * reference: Apple network_cmds netstat.tproj mcast.c, reimplemented.
 */
static void
mcast_dump_af(const struct ifmaddrs *ifmap, int family)
{
	const struct ifmaddrs *ifma;
	const char *afname;

	switch (family) {
	case AF_INET:
		afname = "IPv4";
		break;
	case AF_INET6:
		afname = "IPv6";
		break;
	case AF_LINK:
		afname = "Link-layer";
		break;
	default:
		return;
	}

	printf("%s Multicast Group Memberships\n", afname);
	printf("%-20s\t%-16s\t%s\n", "Group", "Link-layer Address",
	    "Netif");

	for (ifma = ifmap; ifma != NULL; ifma = ifma->ifma_next) {
		struct sockaddr *sa, *llsa, *nsa;
		const char *group = NULL, *lladdr = "<none>";
		const char *ifname_out = "";
		static char myifname[IFNAMSIZ];

		if (ifma->ifma_name == NULL || ifma->ifma_addr == NULL)
			continue;
		sa = ifma->ifma_addr;
		if (sa->sa_family != family)
			continue;

		switch (family) {
		case AF_INET:
			group = inet_ntoa(((struct sockaddr_in *)sa)->sin_addr);
			break;
		case AF_INET6:
			group = routename6((struct sockaddr_in6 *)sa);
			break;
		case AF_LINK: {
			struct sockaddr_dl *sdl = (struct sockaddr_dl *)sa;

			if (sdl->sdl_alen == ETHER_ADDR_LEN ||
			    sdl->sdl_type == IFT_ETHER)
				group = ether_ntoa((struct ether_addr *)
				    sdl->sdl_data);
			break;
		}
		}
		if (group == NULL)
			continue;

		llsa = ifma->ifma_lladdr;
		if (llsa != NULL) {
			if (llsa->sa_family == AF_LINK) {
				struct sockaddr_dl *sdl =
				    (struct sockaddr_dl *)llsa;

				if (sdl->sdl_alen == ETHER_ADDR_LEN ||
				    sdl->sdl_type == IFT_ETHER)
					lladdr = ether_ntoa(
					    (struct ether_addr *)sdl->sdl_data);
			} else {
				lladdr = "<invalid>";
			}
		}

		nsa = ifma->ifma_name;
		if (nsa != NULL && nsa->sa_family == AF_LINK) {
			char *colon;

			strlcpy(myifname,
			    link_ntoa((struct sockaddr_dl *)nsa),
			    sizeof(myifname));
			colon = strchr(myifname, ':');
			if (colon != NULL)
				*colon = '\0';
			ifname_out = myifname;
		}

		printf("%-20s\t%-16s\t%s\n", group, lladdr, ifname_out);
	}
}

/*
 * Per-interface multicast state for -g -s.  Format reference: Apple
 * network_cmds netstat.tproj mcast.c (ifmalist_dump_mcstat), reimplemented.
 * Interface info comes from the net.inet.igmp.ifinfo and net.inet6.mld.ifinfo
 * sysctls, group filter modes from net.inet.ip.mcast.filters and
 * net.inet6.ip6.mcast.filters.
 */
union sockunion {
	struct sockaddr_storage ss;
	struct sockaddr sa;
	struct sockaddr_dl sdl;
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;
	char _padding[SOCK_MAXADDRLEN];
};

#define	sa_equal(a1, a2)	\
	(bcmp((a1), (a2), ((const struct sockaddr *)(a1))->sa_len) == 0)
#define	sa_dl_equal(a1, a2)	\
	((((const struct sockaddr_dl *)(a1))->sdl_len == \
	 ((const struct sockaddr_dl *)(a2))->sdl_len) && \
	 (bcmp(LLADDR((const struct sockaddr_dl *)(a1)), \
	       LLADDR((const struct sockaddr_dl *)(a2)), \
	       ((const struct sockaddr_dl *)(a1))->sdl_alen) == 0))

static const char *
sdl_addr_to_hex(const struct sockaddr_dl *sdl, char *buf, size_t buflen)
{
	const u_char *lladdr = (const u_char *)sdl->sdl_data + sdl->sdl_nlen;
	size_t i, maxbytes = buflen / 3;
	char *p = buf;

	if (maxbytes > sdl->sdl_alen)
		maxbytes = sdl->sdl_alen;
	*buf = '\0';
	for (i = 0; i < maxbytes; i++)
		p += snprintf(p, buflen - (size_t)(p - buf), "%02x%s",
		    lladdr[i], i == maxbytes - 1 ? "" : ":");
	return buf;
}

/* %b-style bit field: bits string is "\0<bit><name>..." i.e. real
 * names are preceded by control characters giving their bit number. */
static void
printb(const char *label, unsigned int v, const char *bits)
{
	const char *name;
	int bit, first = 1;

	printf("%s=%x<", label, v);
	if (*bits == '\020')
		bits++;
	while (*bits != '\0') {
		bit = *bits++;
		name = bits;
		while (*bits > 32)
			bits++;
		if ((v & (1u << (bit - 1))) == 0)
			continue;
		printf("%s%.*s", first ? "" : ",", (int)(bits - name),
		    name);
		first = 0;
	}
	putchar('>');
}

static const char *
inm_mode(u_int mode)
{
	switch (mode) {
	case 1:
		return "include";
	case 2:
		return "exclude";
	default:
		return NULL;
	}
}

static const char *
in6_n2a(const struct in6_addr *p)
{
	static char buf[NI_MAXHOST];
	struct sockaddr_in6 sin6;
	uint32_t scopeid;

	memset(&sin6, 0, sizeof(sin6));
	sin6.sin6_family = AF_INET6;
	sin6.sin6_len = sizeof(sin6);
	sin6.sin6_addr = *p;
	if (IN6_IS_ADDR_LINKLOCAL(p) || IN6_IS_ADDR_MC_LINKLOCAL(p) ||
	    IN6_IS_ADDR_MC_NODELOCAL(p)) {
		scopeid = ntohs(*(u_int16_t *)(void *)&sin6.sin6_addr.
		    s6_addr[2]);
		if (scopeid) {
			sin6.sin6_scope_id = scopeid;
			sin6.sin6_addr.s6_addr[2] = 0;
			sin6.sin6_addr.s6_addr[3] = 0;
		}
	}
	if (getnameinfo((struct sockaddr *)&sin6, sin6.sin6_len, buf,
	    sizeof(buf), NULL, 0, NI_NUMERICHOST) != 0)
		return "(invalid)";
	return buf;
}

static void
igmp_ifinfo(uint32_t ifindex)
{
	struct igmp_ifinfo igi;
	int mib[5];
	size_t mibsize = sizeof(mib) / sizeof(mib[0]), len = sizeof(igi);

	if (sysctlnametomib("net.inet.igmp.ifinfo", mib, &mibsize) == -1) {
		warn("sysctlnametomib");
		return;
	}
	mib[mibsize] = (int)ifindex;
	if (sysctl(mib, (u_int)mibsize + 1, &igi, &len, NULL, 0) == -1) {
		warn("sysctl net.inet.igmp.ifinfo");
		return;
	}
	printf("\t");
	switch (igi.igi_version) {
	case IGMP_VERSION_1:
	case IGMP_VERSION_2:
	case IGMP_VERSION_3:
		printf("igmpv%u", igi.igi_version);
		break;
	default:
		printf("igmpv?(%u)", igi.igi_version);
		break;
	}
	printb(" flags", igi.igi_flags, "\020\1SILENT\2LOOPBACK");
	if (igi.igi_version == IGMP_VERSION_3)
		printf(" rv %u qi %u qri %u uri %u", igi.igi_rv,
		    igi.igi_qi, igi.igi_qri, igi.igi_uri);
	printf("\n");
}

static void
mld_ifinfo(uint32_t ifindex)
{
	struct mld_ifinfo mli;
	int mib[5];
	size_t mibsize = sizeof(mib) / sizeof(mib[0]), len = sizeof(mli);

	if (sysctlnametomib("net.inet6.mld.ifinfo", mib, &mibsize) == -1) {
		warn("sysctlnametomib");
		return;
	}
	mib[mibsize] = (int)ifindex;
	if (sysctl(mib, (u_int)mibsize + 1, &mli, &len, NULL, 0) == -1) {
		warn("sysctl net.inet6.mld.ifinfo");
		return;
	}
	printf("\t");
	switch (mli.mli_version) {
	case MLD_VERSION_1:
	case MLD_VERSION_2:
		printf("mldv%u", mli.mli_version);
		break;
	default:
		printf("mldv?(%u)", mli.mli_version);
		break;
	}
	printb(" flags", mli.mli_flags, "\020\1SILENT");
	if (mli.mli_version == MLD_VERSION_2)
		printf(" rv %u qi %u qri %u uri %u", mli.mli_rv,
		    mli.mli_qi, mli.mli_qri, mli.mli_uri);
	printf("\n");
}

static void
mcast_filter_mode(int mib[], size_t miblen)
{
	size_t needed, len;
	char *buf;
	uint32_t *p, fmode;
	const char *mode;
	int try = 0;

	for (;;) {
		needed = 0;
		if (sysctl(mib, (u_int)miblen, NULL, &needed, NULL, 0) == -1)
			return;
		if ((buf = malloc(needed)) == NULL)
			return;
		if (sysctl(mib, (u_int)miblen, buf, &needed, NULL, 0) == 0)
			break;
		free(buf);
		if (errno != ENOMEM || ++try >= 5)
			return;
	}
	len = needed;
	if (len < sizeof(uint32_t)) {
		free(buf);
		return;
	}
	p = (uint32_t *)(void *)buf;
	fmode = *p;
	free(buf);
	mode = inm_mode(fmode);
	if (mode != NULL)
		printf(" mode %s", mode);
	else
		printf(" mode (%u)", fmode);
}

static void
inm_print_sources(uint32_t ifindex, struct in_addr gina)
{
	int mib[7];
	size_t mibsize = sizeof(mib) / sizeof(mib[0]);

	if (sysctlnametomib("net.inet.ip.mcast.filters", mib, &mibsize) == -1)
		return;
	mib[5] = (int)ifindex;
	mib[6] = (int)gina.s_addr;
	mcast_filter_mode(mib, mibsize + 2);
}

static void
in6m_print_sources(uint32_t ifindex, struct in6_addr *pgroup)
{
	int mib[10], *pi;
	size_t mibsize = sizeof(mib) / sizeof(mib[0]);
	int i;

	if (sysctlnametomib("net.inet6.ip6.mcast.filters", mib, &mibsize) == -1)
		return;
	mib[5] = (int)ifindex;
	pi = (int *)(void *)pgroup;
	for (i = 0; i < 4; i++)
		mib[6 + i] = *pi++;
	mcast_filter_mode(mib, mibsize + 5);
}

static int
mcast_stats(struct ifmaddrs *ifmap)
{
	char thisifname[IFNAMSIZ], addrbuf[NI_MAXHOST];
	struct ifaddrs *ifap = NULL, *ifa;
	struct ifmaddrs *ifma;
	union sockunion lastifasa, *psa, *pgsa, *pllsa, *pifasa;
	uint32_t lastifindex = 0, thisifindex, ifindex = 0;
	const char *pafname;
	char *pcolon;
	int error = 0;

	if (ifname != NULL)
		ifindex = if_nametoindex(ifname);
	if (getifaddrs(&ifap) != 0) {
		warn("getifaddrs");
		return -1;
	}
	lastifasa.ss.ss_family = AF_UNSPEC;

	for (ifma = ifmap; ifma != NULL; ifma = ifma->ifma_next) {
		if (ifma->ifma_name == NULL || ifma->ifma_addr == NULL)
			continue;
		psa = (union sockunion *)(void *)ifma->ifma_name;
		if (psa->sa.sa_family != AF_LINK) {
			fprintf(stderr,
			    "WARNING: Kernel returned invalid data.\n");
			error = -1;
			break;
		}
		thisifindex = psa->sdl.sdl_index;
		if (ifindex != 0 && thisifindex != ifindex)
			continue;
		pgsa = (union sockunion *)(void *)ifma->ifma_addr;
		if (af != 0 && pgsa->sa.sa_family != af)
			continue;
		strlcpy(thisifname, link_ntoa(&psa->sdl),
		    sizeof(thisifname));
		pcolon = strchr(thisifname, ':');
		if (pcolon != NULL)
			*pcolon = '\0';
		if (lastifindex == 0 || lastifindex != thisifindex) {
			lastifindex = thisifindex;
			printf("%s:\n", thisifname);
		}

		pifasa = NULL;
		for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
			if (strcmp(ifa->ifa_name, thisifname) != 0 ||
			    ifa->ifa_addr == NULL ||
			    ifa->ifa_addr->sa_family != pgsa->sa.sa_family)
				continue;
			pifasa = (union sockunion *)(void *)ifa->ifa_addr;
			if (pifasa->sa.sa_family == AF_INET6 &&
			    !IN6_IS_ADDR_LINKLOCAL(&pifasa->sin6.
			    sin6_addr)) {
				pifasa = NULL;
				continue;
			}
			break;
		}
		if (pifasa == NULL)
			continue;
		if (pifasa->sa.sa_family == AF_LINK)
			continue;

		if (lastifasa.ss.ss_family == AF_UNSPEC ||
		    (lastifasa.ss.ss_family == AF_LINK &&
		     !sa_dl_equal(&lastifasa.sa, &pifasa->sa)) ||
		    !sa_equal(&lastifasa.sa, &pifasa->sa)) {
			switch (pifasa->sa.sa_family) {
			case AF_INET:
				pafname = "inet";
				break;
			case AF_INET6:
				pafname = "inet6";
				break;
			case AF_LINK:
				pafname = "link";
				break;
			default:
				pafname = "unknown";
				break;
			}
			switch (pifasa->sa.sa_family) {
			case AF_INET6:
				strlcpy(addrbuf, in6_n2a(&pifasa->sin6.
				    sin6_addr), sizeof(addrbuf));
				break;
			case AF_INET:
				if (getnameinfo(&pifasa->sa,
				    pifasa->sa.sa_len, addrbuf,
				    sizeof(addrbuf), NULL, 0,
				    NI_NUMERICHOST) != 0)
					addrbuf[0] = '\0';
				break;
			case AF_LINK:
				sdl_addr_to_hex(&pifasa->sdl, addrbuf,
				    sizeof(addrbuf));
				break;
			default:
				addrbuf[0] = '\0';
				break;
			}
			printf("\t%s %s\n", pafname, addrbuf);
			if (pifasa->sa.sa_family == AF_INET)
				igmp_ifinfo(thisifindex);
			else if (pifasa->sa.sa_family == AF_INET6)
				mld_ifinfo(thisifindex);
			memcpy(&lastifasa, pifasa, pifasa->sa.sa_len);
		}

		if (pgsa->sa.sa_family == AF_INET6)
			strlcpy(addrbuf, in6_n2a(&pgsa->sin6.sin6_addr),
			    sizeof(addrbuf));
		else if (pgsa->sa.sa_family == AF_INET) {
			if (getnameinfo(&pgsa->sa, pgsa->sa.sa_len, addrbuf,
			    sizeof(addrbuf), NULL, 0, NI_NUMERICHOST) != 0)
				addrbuf[0] = '\0';
		} else
			sdl_addr_to_hex(&pgsa->sdl, addrbuf,
			    sizeof(addrbuf));
		printf("\t\tgroup %s", addrbuf);
		if (pgsa->sa.sa_family == AF_INET)
			inm_print_sources(thisifindex, pgsa->sin.sin_addr);
		else if (pgsa->sa.sa_family == AF_INET6)
			in6m_print_sources(thisifindex, &pgsa->sin6.sin6_addr);
		printf("\n");

		pllsa = (union sockunion *)(void *)ifma->ifma_lladdr;
		if (pllsa != NULL) {
			sdl_addr_to_hex(&pllsa->sdl, addrbuf,
			    sizeof(addrbuf));
			printf("\t\t\tmcast-macaddr %s\n", addrbuf);
		}
	}
	freeifaddrs(ifap);
	return error;
}

static int
mcast_dump(void)
{
	struct ifmaddrs *ifmap;

	if (getifmaddrs(&ifmap) != 0) {
		warn("getifmaddrs");
		return -1;
	}
	mcast_dump_af(ifmap, AF_LINK);
	putchar('\n');
	mcast_dump_af(ifmap, AF_INET);
	putchar('\n');
	mcast_dump_af(ifmap, AF_INET6);
	if (sflag) {
		putchar('\n');
		mcast_stats(ifmap);
	}
	freeifmaddrs(ifmap);
	return 0;
}

/* Interface names in intpr() order, for the -i -s per-interface sections. */
static char intpr_ifnames[256][IFNAMSIZ];
static int intpr_ifcount;

/*
 * -R/-x reachability report: per-interface link-layer source records from
 * sysctl net.link.generic.system.llreach_info.<ifindex>.  Layout from
 * Kernel/xnu/bsd/net/if_llreach.h (Apple XNU); the host's net/if_llreach.h
 * is private and not in the SDK.
 */
#define IF_LLREACHINFO_ADDRLEN	64
struct if_llreach_info {
	uint32_t lri_refcnt;
	uint32_t lri_ifindex;
	uint64_t lri_expire;
	uint32_t lri_probes;
	uint16_t lri_reserved;
	uint16_t lri_proto;
	uint8_t lri_addr[IF_LLREACHINFO_ADDRLEN];
	int32_t lri_rssi;
	int32_t lri_lqm;
	int32_t lri_npm;
	uint8_t lri_reserved2[16];
};

#ifndef IFNET_LQM_THRESH_OFF
#define IFNET_LQM_THRESH_OFF		(-2)
#define IFNET_LQM_THRESH_UNKNOWN	(-1)
#define IFNET_LQM_THRESH_BAD		10
#define IFNET_LQM_THRESH_POOR		50
#define IFNET_LQM_THRESH_GOOD		100
#endif
#ifndef IFNET_NPM_THRESH_UNKNOWN
#define IFNET_NPM_THRESH_UNKNOWN	(-1)
#define IFNET_NPM_THRESH_NEAR		30
#define IFNET_NPM_THRESH_GENERAL	70
#define IFNET_NPM_THRESH_FAR		100
#endif
#ifndef IFNET_RSSI_UNKNOWN
#define IFNET_RSSI_UNKNOWN		(-2147483647 - 1)
#endif

static void
reach_sec2str(char *result, size_t resultsize, time_t total)
{
	int days = (int)(total / 3600 / 24);
	int hours = (int)((total / 3600) % 24);
	int mins = (int)((total / 60) % 60);
	int secs = (int)(total % 60);
	int first = 1;
	char *p = result;

	if (days) {
		first = 0;
		p += snprintf(p, resultsize - (size_t)(p - result), "%dd", days);
	}
	if (!first || hours) {
		first = 0;
		p += snprintf(p, resultsize - (size_t)(p - result), "%dh", hours);
	}
	if (!first || mins) {
		first = 0;
		p += snprintf(p, resultsize - (size_t)(p - result), "%dm", mins);
	}
	snprintf(p, resultsize - (size_t)(p - result), "%ds", secs);
}

static int
llreach_dump(unsigned int ifindex)
{
	int mib[6], ntry = 0, i;
	size_t mibsize = 6, needed = 0, len, cnt;
	struct if_llreach_info *lri;
	struct timeval now;
	char *buf = NULL;
	char ifname[IF_NAMESIZE];
	char expire[32];
	int retval = 0;

	if (sysctlnametomib("net.link.generic.system.llreach_info", mib,
	    &mibsize) == -1) {
		perror("sysctlnametomib");
		return -1;
	}
	mib[5] = (int)ifindex;
	for (;;) {
		if (sysctl(mib, 6, NULL, &needed, NULL, 0) == -1) {
			perror("sysctl net.link.generic.system.llreach_info");
			return -1;
		}
		free(buf);
		if ((buf = malloc(needed > 0 ? needed : 1)) == NULL) {
			perror("malloc");
			return -1;
		}
		if (sysctl(mib, 6, buf, &needed, NULL, 0) == 0)
			break;
		if (errno != ENOMEM || ++ntry >= 5) {
			perror("sysctl");
			free(buf);
			return -1;
		}
	}

	len = needed;
	cnt = len / sizeof(*lri);
	lri = (struct if_llreach_info *)buf;
	gettimeofday(&now, NULL);
	if (if_indextoname(ifindex, ifname) == NULL)
		strlcpy(ifname, "?", sizeof(ifname));

	for (i = 0; i < (int)cnt; i++, lri++) {
		printf("0x%-4x %-17s %14.14s ", lri->lri_proto,
		    ether_ntoa((struct ether_addr *)lri->lri_addr), ifname);

		if (lri->lri_expire > (uint64_t)now.tv_sec) {
			reach_sec2str(expire, sizeof(expire),
			    (time_t)(lri->lri_expire - (uint64_t)now.tv_sec));
			printf("%-9.9s", expire);
		} else if (lri->lri_expire == 0) {
			printf("%-9.9s", "permanent");
		} else {
			printf("%-9.9s", "expired");
		}

		printf(" %4d", (int)lri->lri_refcnt);
		if (lri->lri_probes)
			printf(" %4d", (int)lri->lri_probes);

		if (xflag) {
			if (!lri->lri_probes)
				printf(" %-4.4s", "none");

			if (lri->lri_rssi != IFNET_RSSI_UNKNOWN)
				printf(" %7d", (int)lri->lri_rssi);
			else
				printf(" %-7.7s", "unknown");

			switch (lri->lri_lqm) {
			case IFNET_LQM_THRESH_OFF:
				printf(" %-7.7s", "off");
				break;
			case IFNET_LQM_THRESH_UNKNOWN:
				printf(" %-7.7s", "unknown");
				break;
			case IFNET_LQM_THRESH_POOR:
				printf(" %-7.7s", "poor");
				break;
			case IFNET_LQM_THRESH_GOOD:
				printf(" %-7.7s", "good");
				break;
			default:
				printf(" %7d", (int)lri->lri_lqm);
				break;
			}

			switch (lri->lri_npm) {
			case IFNET_NPM_THRESH_UNKNOWN:
				printf(" %-7.7s", "unknown");
				break;
			case IFNET_NPM_THRESH_NEAR:
				printf(" %-7.7s", "near");
				break;
			case IFNET_NPM_THRESH_GENERAL:
				printf(" %-7.7s", "general");
				break;
			case IFNET_NPM_THRESH_FAR:
				printf(" %-7.7s", "far");
				break;
			default:
				printf(" %7d", (int)lri->lri_npm);
				break;
			}
		}
		putchar('\n');
		len -= sizeof(*lri);
	}
	if (len > 0)
		fprintf(stderr, "warning: %u trailing bytes from %s\n",
		    (unsigned int)len, "net.link.generic.system.llreach_info");

	free(buf);
	return retval;
}

static int
intpr_ri(void)
{
	int mib[6];
	char *buf = NULL, *lim, *next;
	size_t len;
	unsigned int ifindex = 0;
	struct if_msghdr2 *if2m;
	int retval = 0;

	if (ifname != NULL) {
		ifindex = if_nametoindex(ifname);
		if (ifindex == 0) {
			fprintf(stderr, "interface name is not valid: %s\n",
			    ifname);
			return -1;
		}
	}

	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = 0;
	mib[4] = NET_RT_IFLIST2;
	mib[5] = 0;
	if (sysctl(mib, 6, NULL, &len, NULL, 0) < 0)
		return -1;
	if ((buf = malloc(len)) == NULL) {
		warn("malloc(%lu)", (unsigned long)len);
		return -1;
	}
	if (sysctl(mib, 6, buf, &len, NULL, 0) < 0) {
		free(buf);
		return -1;
	}

	printf("%-6s %-17s %14.14s %-9.9s %4s %4s", "Proto",
	    "Linklayer Address", "Netif", "Expire", "Refs", "Prbs");
	if (xflag)
		printf(" %7s %7s %7s", "RSSI", "LQM", "NPM");
	putchar('\n');

	lim = buf + len;
	for (next = buf; next < lim; ) {
		if2m = (struct if_msghdr2 *)(void *)next;
		next += if2m->ifm_msglen;
		if (if2m->ifm_type != RTM_IFINFO2)
			continue;
		if (ifname != NULL && if2m->ifm_index != (int)ifindex)
			continue;
		retval = llreach_dump((unsigned int)if2m->ifm_index);
		if (retval == -1)
			break;
	}
	free(buf);
	return retval;
}

/*
 * -S link status: interface name, time and SIOCGIFINTERFACESTATE fields in
 * Apple's netstat format.  The ntstat wifi/cellular status block needs the
 * NET_STAT_CONTROL_NAME kernel control client (private ntstat.h), which is
 * not in the SDK; it is a documented gap.
 */
static void
print_interface_state(struct ifreq *ifr)
{
	int lqm, rrc, avail;

	printf("\ninterface state:\n");

	if (ifr->ifr_interface_state.valid_bitmask &
	    IF_INTERFACE_STATE_LQM_STATE_VALID) {
		printf("\tlqm: ");
		lqm = ifr->ifr_interface_state.lqm_state;
		if (lqm == IFNET_LQM_THRESH_GOOD)
			printf("\"good\"");
		else if (lqm == IFNET_LQM_THRESH_POOR)
			printf("\"poor\"");
		else if (lqm == IFNET_LQM_THRESH_BAD)
			printf("\"bad\"");
		else if (lqm == IFNET_LQM_THRESH_UNKNOWN)
			printf("\"unknown\"");
		else if (lqm == IFNET_LQM_THRESH_OFF)
			printf("\"off\"");
		else
			printf("invalid(%d)", lqm);
	}
	if (ifr->ifr_interface_state.valid_bitmask &
	    IF_INTERFACE_STATE_RRC_STATE_VALID) {
		printf("\trrc: ");
		rrc = ifr->ifr_interface_state.rrc_state;
		if (rrc == IF_INTERFACE_STATE_RRC_STATE_CONNECTED)
			printf("\"connected\"");
		else if (rrc == IF_INTERFACE_STATE_RRC_STATE_IDLE)
			printf("\"idle\"");
		else
			printf("\"invalid(%d)\"", rrc);
	}
	if (ifr->ifr_interface_state.valid_bitmask &
	    IF_INTERFACE_STATE_INTERFACE_AVAILABILITY_VALID) {
		printf("\tavailability: ");
		avail = ifr->ifr_interface_state.interface_availability;
		if (avail == IF_INTERFACE_STATE_INTERFACE_AVAILABLE)
			printf("\"true\"");
		else if (avail == IF_INTERFACE_STATE_INTERFACE_UNAVAILABLE)
			printf("\"false\"");
		else
			printf("\"invalid(%d)\"", avail);
	}
	printf("\n");
}

static int
link_status_dump(void)
{
	struct ifaddrs *ifap, *ifa;
	struct ifreq ifr;
	const char *last = NULL;
	struct tm tm;
	time_t now;
	int s, retval = 0;

	if (ifname != NULL && if_nametoindex(ifname) == 0) {
		fprintf(stderr, "Invalid interface name\n");
		return 0;
	}
	if ((s = socket(AF_INET, SOCK_DGRAM, 0)) < 0) {
		warn("socket(AF_INET)");
		return -1;
	}
	if (getifaddrs(&ifap) != 0) {
		warn("getifaddrs");
		close(s);
		return -1;
	}
	for (ifa = ifap; ifa; ifa = ifa->ifa_next) {
		if (ifname != NULL && strcmp(ifa->ifa_name, ifname) != 0)
			continue;
		if (last != NULL && strcmp(ifa->ifa_name, last) == 0)
			continue;
		last = ifa->ifa_name;

		now = time(NULL);
		localtime_r(&now, &tm);
		printf("\n%s: %02d:%02d:%02d ", ifa->ifa_name, tm.tm_hour,
		    tm.tm_min, tm.tm_sec);

		memset(&ifr, 0, sizeof(ifr));
		strlcpy(ifr.ifr_name, ifa->ifa_name, sizeof(ifr.ifr_name));
		if (ioctl(s, SIOCGIFINTERFACESTATE, &ifr) == -1) {
			perror("ioctl(CTLIOCGINFO)");
			retval = -1;
			goto done;
		}
		print_interface_state(&ifr);
		fflush(stdout);
	}
done:
	freeifaddrs(ifap);
	close(s);
	return retval;
}

static int
intpr(void)
{
	int mib[6];
	char *buf = NULL, *lim, *next;
	size_t len;
	unsigned int ifindex = 0;
	struct if_msghdr *ifm;
	struct sockaddr *rti_info[RTAX_MAX];
	char name[32];
	uint64_t ipackets = 0, opackets = 0, ibytes = 0, obytes = 0;
	uint64_t ierrors = 0, oerrors = 0, collisions = 0;
	uint32_t mtu = 0;
	int timer = 0, drops = 0;
	struct sockaddr *sa = NULL;
	int network_layer, link_layer;

	if (Rflag)
		return intpr_ri();

	if (ifname != NULL)
		ifindex = if_nametoindex(ifname);
	intpr_ifcount = 0;

	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = 0;
	mib[4] = NET_RT_IFLIST2;
	mib[5] = 0;
	if (sysctl(mib, 6, NULL, &len, NULL, 0) < 0) {
		warn("sysctl: net.route.0.0.iflist2 estimate");
		return -1;
	}
	if ((buf = malloc(len)) == NULL) {
		warn("malloc(%lu)", (unsigned long)len);
		return -1;
	}
	if (sysctl(mib, 6, buf, &len, NULL, 0) < 0) {
		warn("sysctl: net.route.0.0.iflist2");
		free(buf);
		return -1;
	}

	pr_ifhdr();
	lim = buf + len;
	for (next = buf; next < lim; ) {
		ifm = (struct if_msghdr *)(void *)next;
		if (ifm->ifm_msglen == 0)
			break;
		next += ifm->ifm_msglen;
		network_layer = 0;
		link_layer = 0;
		if (ifm->ifm_type == RTM_IFINFO2) {
			struct if_msghdr2 *if2m = (struct if_msghdr2 *)ifm;
			struct sockaddr_dl *sdl =
			    (struct sockaddr_dl *)(if2m + 1);
			char *cp;

			if (ifname != NULL && if2m->ifm_index != ifindex)
				continue;
			memcpy(name, sdl->sdl_data,
			    MIN(sizeof(name) - 1, sdl->sdl_nlen));
			name[MIN(sizeof(name) - 1, sdl->sdl_nlen)] = '\0';
			if (intpr_ifcount < 256) {
				int dup = 0, i2;

				for (i2 = 0; i2 < intpr_ifcount; i2++)
					if (strcmp(intpr_ifnames[i2], name) == 0)
						dup = 1;
				if (!dup) {
					strlcpy(intpr_ifnames[intpr_ifcount],
					    name, IFNAMSIZ);
					intpr_ifcount++;
				}
			}
			cp = name + strlen(name);
			if ((if2m->ifm_flags & IFF_UP) == 0)
				*cp++ = '*';
			*cp = '\0';

			opackets = if2m->ifm_data.ifi_opackets;
			ipackets = if2m->ifm_data.ifi_ipackets;
			obytes = if2m->ifm_data.ifi_obytes;
			ibytes = if2m->ifm_data.ifi_ibytes;
			oerrors = if2m->ifm_data.ifi_oerrors;
			ierrors = if2m->ifm_data.ifi_ierrors;
			collisions = if2m->ifm_data.ifi_collisions;
			mtu = if2m->ifm_data.ifi_mtu;
			timer = if2m->ifm_timer;
			drops = if2m->ifm_snd_drops;

			/*
			 * The IFINFO2 byte counters are 32-bit limited in
			 * the kernel; IFDATA_GENERAL carries the full
			 * 64-bit if_data64 counters the host netstat shows.
			 */
			{
				struct ifmibdata ifmd;
				size_t miblen = sizeof(ifmd);
				int name[6];

				name[0] = CTL_NET;
				name[1] = PF_LINK;
				name[2] = NETLINK_GENERIC;
				name[3] = IFMIB_IFDATA;
				name[4] = if2m->ifm_index;
				name[5] = IFDATA_GENERAL;
				if (sysctl(name, 6, &ifmd, &miblen, NULL, 0)
				    == 0) {
					ibytes = ifmd.ifmd_data.ifi_ibytes;
					obytes = ifmd.ifmd_data.ifi_obytes;
				}
			}

			get_rtaddrs(if2m->ifm_addrs,
			    (struct sockaddr *)(if2m + 1), rti_info);
			sa = rti_info[RTAX_IFP];
		} else if (ifm->ifm_type == RTM_NEWADDR) {
			struct ifa_msghdr *ifam = (struct ifa_msghdr *)ifm;

			if (ifname != NULL && ifam->ifam_index != ifindex)
				continue;
			get_rtaddrs(ifam->ifam_addrs,
			    (struct sockaddr *)(ifam + 1), rti_info);
			sa = rti_info[RTAX_IFA];
		} else
			continue;

		printf("%-10.10s %-5u ", name, mtu);
		if (sa == NULL) {
			printf("%-13.13s %-15.15s ", "none", "none");
		} else {
			switch (sa->sa_family) {
			case AF_UNSPEC:
				printf("%-13.13s %-15.15s ", "none", "none");
				break;
			case AF_INET: {
				struct sockaddr_in *sin = (struct sockaddr_in *)sa;
				struct sockaddr_in mask;

				memset(&mask, 0, sizeof(mask));
				if (rti_info[RTAX_NETMASK] != NULL)
					memcpy(&mask, rti_info[RTAX_NETMASK],
					    ((struct sockaddr_in *)
					    rti_info[RTAX_NETMASK])->sin_len);
				printf("%-13.13s ", netname(
				    sin->sin_addr.s_addr & mask.sin_addr.s_addr,
				    ntohl(mask.sin_addr.s_addr)));
				printf("%-15.15s ",
				    routename(sin->sin_addr.s_addr));
				network_layer = 1;
				break;
			}
			case AF_INET6: {
				struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)sa;
				struct sockaddr *mask = rti_info[RTAX_NETMASK];
				char ntop[INET6_ADDRSTRLEN];

				printf("%-11.11s ", netname6(sin6, mask));
				printf("%-17.17s ", inet_ntop(AF_INET6,
				    &sin6->sin6_addr, ntop, sizeof(ntop)));
				network_layer = 1;
				break;
			}
			case AF_LINK: {
				struct sockaddr_dl *sdl = (struct sockaddr_dl *)sa;
				char linknum[10];
				u_char *cp = (u_char *)LLADDR(sdl);
				int n = sdl->sdl_alen;
				int m;

				snprintf(linknum, sizeof(linknum), "<Link#%d>",
				    sdl->sdl_index);
				m = printf("%-11.11s ", linknum);
				while (--n >= 0)
					m += printf("%02x%c", *cp++ & 0xff,
					    n > 0 ? ':' : ' ');
				m = 30 - m;
				while (m-- > 0)
					putchar(' ');
				link_layer = 1;
				break;
			}
			default: {
				u_char *cp = (u_char *)sa->sa_data;
				int n = sa->sa_len - offsetof(struct sockaddr,
				    sa_data);
				int m;

				while (n > 0 && cp[n - 1] == 0)
					n--;
				m = printf("(%d)", sa->sa_family);
				while (--n >= 0)
					m += printf("%02x%c", *cp++ & 0xff,
					    n > 0 ? ':' : ' ');
				m = 30 - m;
				while (m-- > 0)
					putchar(' ');
				link_layer = 1;
				break;
			}
			}
		}

		show_stat(8, ipackets, link_layer | network_layer);
		putchar(' ');
		show_stat(5, ierrors, link_layer);
		putchar(' ');
		if (bflag) {
			show_stat(10, ibytes, link_layer | network_layer);
			putchar(' ');
		}
		show_stat(8, opackets, link_layer | network_layer);
		putchar(' ');
		show_stat(5, oerrors, link_layer);
		putchar(' ');
		if (bflag) {
			show_stat(10, obytes, link_layer | network_layer);
			putchar(' ');
		}
		show_stat(5, collisions, link_layer);
		if (tflag) {
			putchar(' ');
			show_stat(3, timer, link_layer);
		}
		if (dflag) {
			putchar(' ');
			show_stat(3, drops, link_layer);
		}
		putchar('\n');

		if (aflag && sa != NULL)
			multipr(sa->sa_family, next, lim);
	}
	free(buf);
	return 0;
}

/*
 * Interval display (-w wait): one summary line per interval, summed
 * over every interface (or only the -I one), as Apple's netstat if.c.
 */
struct ifsum {
	uint64_t ipackets, ierrors, ibytes;
	uint64_t opackets, oerrors, obytes;
	uint64_t collisions, drops;
};

static int
ifsum_read(struct ifsum *s, unsigned int ifindex)
{
	int mib[6];
	char *buf = NULL, *lim, *next;
	size_t len;
	struct if_msghdr *ifm;

	memset(s, 0, sizeof(*s));
	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = 0;
	mib[4] = NET_RT_IFLIST2;
	mib[5] = 0;
	if (sysctl(mib, 6, NULL, &len, NULL, 0) < 0) {
		warn("sysctl: net.route.0.0.iflist2 estimate");
		return -1;
	}
	if ((buf = malloc(len)) == NULL) {
		warn("malloc(%lu)", (unsigned long)len);
		return -1;
	}
	if (sysctl(mib, 6, buf, &len, NULL, 0) < 0) {
		warn("sysctl: net.route.0.0.iflist2");
		free(buf);
		return -1;
	}
	lim = buf + len;
	for (next = buf; next < lim; ) {
		struct if_msghdr2 *if2m;

		ifm = (struct if_msghdr *)(void *)next;
		if (ifm->ifm_msglen == 0)
			break;
		next += ifm->ifm_msglen;
		if (ifm->ifm_type != RTM_IFINFO2)
			continue;
		if2m = (struct if_msghdr2 *)ifm;
		if (ifindex != 0 && if2m->ifm_index != ifindex)
			continue;
		s->ipackets += if2m->ifm_data.ifi_ipackets;
		s->ierrors += if2m->ifm_data.ifi_ierrors;
		s->ibytes += if2m->ifm_data.ifi_ibytes;
		s->opackets += if2m->ifm_data.ifi_opackets;
		s->oerrors += if2m->ifm_data.ifi_oerrors;
		s->obytes += if2m->ifm_data.ifi_obytes;
		s->collisions += if2m->ifm_data.ifi_collisions;
		s->drops += if2m->ifm_snd_drops;
	}
	free(buf);

	/*
	 * Same 32-bit limit as in intpr(): the IFMIB if_data64 counters
	 * carry the full byte counts.
	 */
	{
		struct ifmibdata *all;
		int ifcount = 0, i, name[6];
		size_t l = sizeof(ifcount);

		name[0] = CTL_NET;
		name[1] = PF_LINK;
		name[2] = NETLINK_GENERIC;
		name[3] = IFMIB_SYSTEM;
		name[4] = IFMIB_IFCOUNT;
		if (sysctl(name, 5, &ifcount, &l, NULL, 0) == 0 && ifcount > 0 &&
		    (all = malloc(ifcount * sizeof(*all))) != NULL) {
			l = ifcount * sizeof(*all);
			name[3] = IFMIB_IFALLDATA;
			name[4] = 0;
			name[5] = IFDATA_GENERAL;
			if (sysctl(name, 6, all, &l, NULL, 0) == 0) {
				s->ibytes = 0;
				s->obytes = 0;
				for (i = 0; i < ifcount; i++) {
					if (ifindex != 0 &&
					    if_nametoindex(all[i].ifmd_name) !=
					    ifindex)
						continue;
					s->ibytes +=
					    all[i].ifmd_data.ifi_ibytes;
					s->obytes +=
					    all[i].ifmd_data.ifi_obytes;
				}
			}
			free(all);
		}
	}
	return 0;
}

static int
intpr_interval(void)
{
	struct ifsum cur, prev;
	char mid[IFNAMSIZ + 3];
	unsigned int ifindex = 0;
	int first = 1, line = 0;

	snprintf(mid, sizeof(mid), "(Total)");
	if (ifname != NULL && (ifindex = if_nametoindex(ifname)) != 0)
		snprintf(mid, sizeof(mid), "(%.*s)", IFNAMSIZ, ifname);

banner:
	printf("%17s %14s %16s\n", "input", mid, "output");
	printf("%10s %5s %10s ", "packets", "errs", "bytes");
	printf("%10s %5s %10s %5s", "packets", "errs", "bytes", "colls");
	if (dflag)
		printf(" %5.5s", "drops");
	putchar('\n');
	fflush(stdout);

	for (;;) {
		if (ifsum_read(&cur, ifindex) < 0)
			return 1;
		if (!first) {
			printf("%10llu %5llu %10llu ",
			    (unsigned long long)(cur.ipackets - prev.ipackets),
			    (unsigned long long)(cur.ierrors - prev.ierrors),
			    (unsigned long long)(cur.ibytes - prev.ibytes));
			printf("%10llu %5llu %10llu %5llu",
			    (unsigned long long)(cur.opackets - prev.opackets),
			    (unsigned long long)(cur.oerrors - prev.oerrors),
			    (unsigned long long)(cur.obytes - prev.obytes),
			    (unsigned long long)(cur.collisions -
			    prev.collisions));
			if (dflag)
				printf(" %5llu", (unsigned long long)
				    (cur.drops - prev.drops));
			putchar('\n');
			fflush(stdout);
			if (++line == 21) {
				line = 0;
				goto banner;
			}
		}
		prev = cur;
		first = 0;
		sleep((unsigned int)interval);
	}
}

/*
 * Protocol statistics (-s).  A single -s prints every counter line,
 * including zeros; -s -s prints only non-zero counters, as Apple's
 * netstat does.  Format reference: Apple network_cmds netstat.tproj
 * inet.c, reimplemented.
 */
static char *
plural(uintmax_t n)
{
	return n > 1 ? "s" : "";
}

static char *
plurales(uintmax_t n)
{
	return n > 1 ? "es" : "";
}

static char *
pluralies(uintmax_t n)
{
	return n > 1 ? "ies" : "y";
}

/*
 * Per-interface protocol statistics for -i -s / -I <if> -s, following
 * Apple's tcp_ifstats/udp_ifstats (inet.c), ip6_ifstats/icmp6_ifstats
 * (inet6.c) and print_if_link_heuristics_stats (misc.c) in
 * network_cmds.  The IFDATA_SUPPLEMENTAL struct is private (XNU
 * if_mib.h/if_var.h); its layout here is pinned by a host probe of the
 * 712-byte sysctl result (packet_stats TCP counters at offset 288,
 * badformatipsec and faithprefix fields between the printed ones).
 * The link-heuristics tag (6) and field order are from misc.c; the
 * guest kernel does not implement tag 6, so no section appears there.
 */
#ifndef PF_LINK
#define PF_LINK		18
#endif
#define B98_IFMIB_IFDATA	2
#define B98_IFDATA_SUPPLEMENTAL	5
#define B98_IFDATA_LINKHEURISTICS	6

struct b98_packet_stats {
	uint64_t tcp_badformat;
	uint64_t tcp_unspecv6;
	uint64_t tcp_synfin;
	uint64_t tcp_badformatipsec;
	uint64_t tcp_noconnnolist;
	uint64_t tcp_noconnlist;
	uint64_t tcp_listbadsyn;
	uint64_t tcp_icmp6unreach;
	uint64_t tcp_deprecate6;
	uint64_t tcp_rstinsynrcv;
	uint64_t tcp_ooopacket;
	uint64_t tcp_dospacket;
	uint64_t tcp_cleanup;
	uint64_t tcp_synwindow;
	uint64_t tcp_reserved[6];
	uint64_t udp_port_unreach;
	uint64_t udp_faithprefix;
	uint64_t udp_port0;
	uint64_t udp_badlength;
	uint64_t udp_badchksum;
	uint64_t udp_badmcast;
	uint64_t udp_cleanup;
	uint64_t udp_badipsec;
	uint64_t udp_reserved[4];
};

struct b98_supp {
	uint64_t traffic_class[20];
	uint64_t data_extended[16];
	struct b98_packet_stats packet_stats;
	uint64_t rest[21];
};
_Static_assert(sizeof(struct b98_supp) == 712, "supplemental size");
_Static_assert(offsetof(struct b98_supp, packet_stats) == 288,
    "packet_stats offset");

static int
get_supplemental(const char *ifname, struct b98_supp *supp)
{
	int mib[6];
	size_t len = sizeof(*supp);
	unsigned int idx = if_nametoindex(ifname);

	memset(supp, 0, sizeof(*supp));
	if (idx == 0)
		return -1;
	mib[0] = CTL_NET;
	mib[1] = PF_LINK;
	mib[2] = 0;	/* NETLINK_GENERIC */
	mib[3] = B98_IFMIB_IFDATA;
	mib[4] = (int)idx;
	mib[5] = B98_IFDATA_SUPPLEMENTAL;
	if (sysctl(mib, 6, supp, &len, NULL, 0) < 0)
		return -1;
	return 0;
}

static int
tcp_ifstats(const char *ifname)
{
	struct b98_supp supp;

	printf("tcp on %s\n", ifname);
	if (get_supplemental(ifname, &supp) < 0) {
		warn("sysctl IFDATA_SUPPLEMENTAL");
		return -1;
	}
#define PIF(f, m) if (supp.packet_stats.f || sflag <= 1) \
	printf(m, (unsigned long long)supp.packet_stats.f, \
	    plural(supp.packet_stats.f))
	PIF(tcp_badformat, "\t%llu incoming packet%s with bad TCP header format\n");
	PIF(tcp_unspecv6, "\t%llu incoming packet%s with unspecified IPv6 address\n");
	PIF(tcp_synfin, "\t%llu incoming packet%s with SYN and FIN flags\n");
	PIF(tcp_noconnnolist, "\t%llu incoming packet%s to closed port\n");
	PIF(tcp_noconnlist, "\t%llu incoming packet%s for a closed socket\n");
	PIF(tcp_listbadsyn, "\t%llu incoming packet%s with SYN with ACK or RST flags\n");
	PIF(tcp_icmp6unreach, "\t%llu incoming packet%s to an IPv6 anycast address\n");
	PIF(tcp_deprecate6, "\t%llu incoming packet%s to an IPv6 deprecated address\n");
	PIF(tcp_rstinsynrcv, "\t%llu incoming RST packet%s in SYN_RECEIVED state\n");
	PIF(tcp_ooopacket, "\t%llu incoming packet%s with bad ACK in connecting states\n");
	PIF(tcp_dospacket, "\t%llu incoming packet%s with bad sequence number in SYN_RECEIVED state\n");
	PIF(tcp_cleanup, "\t%llu incoming packet%s received after close\n");
#undef PIF
	return 0;
}

static int
udp_ifstats(const char *ifname)
{
	struct b98_supp supp;

	printf("udp on %s\n", ifname);
	if (get_supplemental(ifname, &supp) < 0) {
		warn("sysctl IFDATA_SUPPLEMENTAL");
		return -1;
	}
#define PIF(f, m) if (supp.packet_stats.f || sflag <= 1) \
	printf(m, (unsigned long long)supp.packet_stats.f, \
	    plural(supp.packet_stats.f))
	PIF(udp_port_unreach, "\t%llu incoming packet%s for a closed port\n");
	PIF(udp_port0, "\t%llu incoming packet%s destination port 0\n");
	PIF(udp_badlength, "\t%llu incoming packet%s with a bad length\n");
	PIF(udp_badchksum, "\t%llu incoming packet%s with a bad checksum\n");
	PIF(udp_badmcast, "\t%llu incoming multicast packet%s for a closed port\n");
	PIF(udp_cleanup, "\t%llu incoming packet%s for closed socket\n");
	PIF(udp_badipsec, "\t%llu incoming packet%s not allowed by NECP\n");
#undef PIF
	return 0;
}

static int
ip6_ifstats(const char *ifname)
{
	struct in6_ifreq ifr;
	int s;

	s = socket(AF_INET6, SOCK_DGRAM, 0);
	if (s < 0) {
		perror("Warning: socket(AF_INET6)");
		return -1;
	}
	memset(&ifr, 0, sizeof(ifr));
	strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
	printf("ip6 on %s:\n", ifr.ifr_name);
	if (ioctl(s, SIOCGIFSTAT_IN6, &ifr) < 0) {
		close(s);
		return -1;
	}
	close(s);
#define P6(f, m) if (ifr.ifr_ifru.ifru_stat.f || sflag <= 1) \
	printf(m, (unsigned long long)ifr.ifr_ifru.ifru_stat.f, \
	    plural(ifr.ifr_ifru.ifru_stat.f))
	P6(ifs6_in_receive, "\t%llu total input datagram%s\n");
	P6(ifs6_in_hdrerr, "\t%llu datagram%s with invalid header received\n");
	P6(ifs6_in_toobig, "\t%llu datagram%s exceeded MTU received\n");
	P6(ifs6_in_noroute, "\t%llu datagram%s with no route received\n");
	P6(ifs6_in_addrerr, "\t%llu datagram%s with invalid dst received\n");
	P6(ifs6_in_protounknown, "\t%llu datagram%s with unknown proto received\n");
	P6(ifs6_in_truncated, "\t%llu truncated datagram%s received\n");
	P6(ifs6_in_discard, "\t%llu input datagram%s discarded\n");
	P6(ifs6_in_deliver, "\t%llu datagram%s delivered to an upper layer protocol\n");
	P6(ifs6_out_forward, "\t%llu datagram%s forwarded to this interface\n");
	P6(ifs6_out_request, "\t%llu datagram%s sent from an upper layer protocol\n");
	P6(ifs6_out_discard, "\t%llu total discarded output datagram%s\n");
	P6(ifs6_out_fragok, "\t%llu output datagram%s fragmented\n");
	P6(ifs6_out_fragfail, "\t%llu output datagram%s failed on fragment\n");
	P6(ifs6_out_fragcreat, "\t%llu output datagram%s succeeded on fragment\n");
	P6(ifs6_reass_reqd, "\t%llu incoming datagram%s fragmented\n");
	P6(ifs6_reass_ok, "\t%llu datagram%s reassembled\n");
	P6(ifs6_atmfrag_rcvd, "\t%llu atomic fragments%s received\n");
	P6(ifs6_reass_fail, "\t%llu datagram%s failed on reassembling\n");
	P6(ifs6_in_mcast, "\t%llu multicast datagram%s received\n");
	P6(ifs6_out_mcast, "\t%llu multicast datagram%s sent\n");
	P6(ifs6_cantfoward_icmp6, "\t%llu ICMPv6 packet%s received for unreachable destination\n");
	P6(ifs6_addr_expiry_cnt, "\t%llu address expiry event%s reported\n");
	P6(ifs6_pfx_expiry_cnt, "\t%llu prefix expiry event%s reported\n");
	P6(ifs6_defrtr_expiry_cnt, "\t%llu default router expiry event%s reported\n");
#undef P6
	return 0;
}

static int
icmp6_ifstats(const char *ifname)
{
	struct in6_ifreq ifr;
	int s;

	s = socket(AF_INET6, SOCK_DGRAM, 0);
	if (s < 0) {
		perror("Warning: socket(AF_INET6)");
		return -1;
	}
	memset(&ifr, 0, sizeof(ifr));
	strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
	printf("icmp6 on %s:\n", ifr.ifr_name);
	if (ioctl(s, SIOCGIFSTAT_ICMP6, &ifr) < 0) {
		close(s);
		return -1;
	}
	close(s);
#define PIC(f, m) if (ifr.ifr_ifru.ifru_icmp6stat.f || sflag <= 1) \
	printf(m, (unsigned long long)ifr.ifr_ifru.ifru_icmp6stat.f, \
	    plural(ifr.ifr_ifru.ifru_icmp6stat.f))
	PIC(ifs6_in_msg, "\t%llu total input message%s\n");
	PIC(ifs6_in_error, "\t%llu total input error message%s\n");
	PIC(ifs6_in_dstunreach, "\t%llu input destination unreachable error%s\n");
	PIC(ifs6_in_adminprohib, "\t%llu input administratively prohibited error%s\n");
	PIC(ifs6_in_timeexceed, "\t%llu input time exceeded error%s\n");
	PIC(ifs6_in_paramprob, "\t%llu input parameter problem error%s\n");
	PIC(ifs6_in_pkttoobig, "\t%llu input packet too big error%s\n");
	PIC(ifs6_in_echo, "\t%llu input echo request%s\n");
	PIC(ifs6_in_echoreply, "\t%llu input echo reply%s\n");
	PIC(ifs6_in_routersolicit, "\t%llu input router solicitation%s\n");
	PIC(ifs6_in_routeradvert, "\t%llu input router advertisement%s\n");
	PIC(ifs6_in_neighborsolicit, "\t%llu input neighbor solicitation%s\n");
	PIC(ifs6_in_neighboradvert, "\t%llu input neighbor advertisement%s\n");
	PIC(ifs6_in_redirect, "\t%llu input redirect%s\n");
	PIC(ifs6_in_mldquery, "\t%llu input MLD query%s\n");
	PIC(ifs6_in_mldreport, "\t%llu input MLD report%s\n");
	PIC(ifs6_in_mlddone, "\t%llu input MLD done%s\n");
	PIC(ifs6_out_msg, "\t%llu total output message%s\n");
	PIC(ifs6_out_error, "\t%llu total output error message%s\n");
	PIC(ifs6_out_dstunreach, "\t%llu output destination unreachable error%s\n");
	PIC(ifs6_out_adminprohib, "\t%llu output administratively prohibited error%s\n");
	PIC(ifs6_out_timeexceed, "\t%llu output time exceeded error%s\n");
	PIC(ifs6_out_paramprob, "\t%llu output parameter problem error%s\n");
	PIC(ifs6_out_pkttoobig, "\t%llu output packet too big error%s\n");
	PIC(ifs6_out_echo, "\t%llu output echo request%s\n");
	PIC(ifs6_out_echoreply, "\t%llu output echo reply%s\n");
	PIC(ifs6_out_routersolicit, "\t%llu output router solicitation%s\n");
	PIC(ifs6_out_routeradvert, "\t%llu output router advertisement%s\n");
	PIC(ifs6_out_neighborsolicit, "\t%llu output neighbor solicitation%s\n");
	PIC(ifs6_out_neighboradvert, "\t%llu output neighbor advertisement%s\n");
	PIC(ifs6_out_redirect, "\t%llu output redirect%s\n");
	PIC(ifs6_out_mldquery, "\t%llu output MLD query%s\n");
	PIC(ifs6_out_mldreport, "\t%llu output MLD report%s\n");
	PIC(ifs6_out_mlddone, "\t%llu output MLD done%s\n");
#undef PIC
	return 0;
}

struct b98_linkheur {
	uint64_t heur_cnt, heur_time;
	uint64_t cong_cnt, cong_time;
	uint64_t good_cnt, good_time;
	uint64_t poor_cnt, poor_time;
	uint64_t minv_cnt, minv_time;
	uint64_t bad_cnt, bad_time;
	uint64_t tcp_stealth, tcp_noackpri, tcp_comprxmt, tcp_synrxmt;
	uint64_t tcp_rxmtfloor, udp_stealth;
};

static int
linkheur_ifstats(const char *ifname)
{
	struct b98_linkheur lh;
	int mib[6];
	size_t len = sizeof(lh);
	unsigned int idx = if_nametoindex(ifname);

	if (idx == 0)
		return 0;
	mib[0] = CTL_NET;
	mib[1] = PF_LINK;
	mib[2] = 0;
	mib[3] = B98_IFMIB_IFDATA;
	mib[4] = (int)idx;
	mib[5] = B98_IFDATA_LINKHEURISTICS;
	memset(&lh, 0, sizeof(lh));
	if (sysctl(mib, 6, &lh, &len, NULL, 0) < 0)
		return 0;
	if (lh.heur_cnt == 0 && lh.cong_cnt == 0 && lh.good_cnt == 0 &&
	    lh.poor_cnt == 0 && lh.bad_cnt == 0)
		return 0;
	printf("link heuristics on %s\n", ifname);
	printf("\tenabled: false\n");
#define PLH(f, m) if (lh.f || sflag <= 1) \
	printf(m, (unsigned long long)lh.f, plural(lh.f))
#define PLHT(f, m) if (lh.f || sflag <= 1) \
	printf(m, (unsigned long long)(lh.f / 1000), \
	    (unsigned long long)(lh.f % 1000), plural(lh.f))
	PLH(heur_cnt, "\t%llu time%s link heuristics enabled\n");
	PLHT(heur_time, "\t%llu.%03llu seconds link heuristics enabled\n");
	PLH(cong_cnt, "\t%llu time%s link congested enabled\n");
	PLHT(cong_time, "\t%llu.%03llu seconds link congested\n");
	PLH(good_cnt, "\t%llu time%s good link quality enabled\n");
	PLHT(good_time, "\t%llu.%03llu seconds of good link quality\n");
	PLH(poor_cnt, "\t%llu time%s poor link quality enabled\n");
	PLHT(poor_time, "\t%llu.%03llu seconds of poor link quality\n");
	PLH(minv_cnt, "\t%llu time%s minimally viable link quality enabled\n");
	PLHT(minv_time, "\t%llu.%03llu seconds of minimally viable link quality\n");
	PLH(bad_cnt, "\t%llu time%s bad link quality enabled\n");
	PLHT(bad_time, "\t%llu.%03llu seconds of bad link quality\n");
	PLH(tcp_stealth, "\t%llu stealth TCP packet%s to closed port\n");
	PLH(tcp_noackpri, "\t%llu TCP packet%s ACK/SYN no prioritized\n");
	PLH(tcp_comprxmt, "\t%llu TCP data retransmission%s compressed\n");
	PLH(tcp_synrxmt, "\t%llu TCP SYN retransmission%s standard backoff\n");
	PLH(tcp_rxmtfloor, "\t%llu TCP retransmission%s delayed to floor\n");
	PLH(udp_stealth, "\t%llu stealth UDP packet%s to closed port\n");
#undef PLH
#undef PLHT
	return 0;
}

/*
 * -i -s / -I <if> -s: interface table followed by the per-interface
 * protocol sections grouped by protocol, as the host binary prints
 * them.  -f inet keeps tcp/udp, -f inet6 keeps ip6/icmp6, and the
 * link-heuristics sections appear only with no -f.
 */
static int
intpr_s(void)
{
	int r = intpr();
	int i;

	if (r < 0)
		return r;
	if (af == AF_UNSPEC || af == AF_INET) {
		for (i = 0; i < intpr_ifcount; i++)
			tcp_ifstats(intpr_ifnames[i]);
		for (i = 0; i < intpr_ifcount; i++)
			udp_ifstats(intpr_ifnames[i]);
	}
	if (af == AF_UNSPEC || af == AF_INET6) {
		for (i = 0; i < intpr_ifcount; i++)
			ip6_ifstats(intpr_ifnames[i]);
		for (i = 0; i < intpr_ifcount; i++)
			icmp6_ifstats(intpr_ifnames[i]);
	}
	if (af == AF_UNSPEC) {
		for (i = 0; i < intpr_ifcount; i++)
			linkheur_ifstats(intpr_ifnames[i]);
	}
	return 0;
}

static int
tcp_stats(const char *name)
{
	struct tcpstat ts;
	size_t len = sizeof(ts);
	uint32_t swcsum;
	u_int pcbcount;

	memset(&ts, 0, sizeof(ts));
	if (sysctlbyname("net.inet.tcp.stats", &ts, &len, NULL, 0) < 0) {
		warn("sysctl: net.inet.tcp.stats");
		return -1;
	}
	printf("%s:\n", name);
#define P(f, m) if (ts.f || sflag <= 1) printf(m, ts.f, plural(ts.f))
#define P0(f, m) if (ts.f || sflag <= 1) printf(m, ts.f)
#define P2(f1, f2, m) if (ts.f1 || ts.f2 || sflag <= 1) \
	printf(m, ts.f1, plural(ts.f1), ts.f2, plural(ts.f2))
#define P2A(f1, f2, m) if (ts.f1 || ts.f2 || sflag <= 1) \
	printf(m, ts.f1, plural(ts.f1), ts.f2)
#define PY(f, m) if (ts.f || sflag <= 1) \
	printf(m, ts.f, ts.f != 1 ? "ies" : "y")

	P(tcps_sndtotal, "\t%u packet%s sent\n");
	P2(tcps_sndpack, tcps_sndbyte, "\t\t%u data packet%s (%u byte%s)\n");
	P2(tcps_sndrexmitpack, tcps_sndrexmitbyte,
	    "\t\t%u data packet%s (%u byte%s) retransmitted\n");
	P(tcps_mturesent, "\t\t%u resend%s initiated by MTU discovery\n");
	P2A(tcps_sndacks, tcps_delack, "\t\t%u ack-only packet%s (%u delayed)\n");
	P(tcps_sndurg, "\t\t%u URG only packet%s\n");
	P(tcps_sndprobe, "\t\t%u window probe packet%s\n");
	P(tcps_sndwinup, "\t\t%u window update packet%s\n");
	P(tcps_sndctrl, "\t\t%u control packet%s\n");
	P(tcps_fcholdpacket, "\t\t%u data packet%s sent after flow control\n");
	P(tcps_synchallenge, "\t\t%u challenge ACK%s sent due to unexpected SYN\n");
	P(tcps_rstchallenge, "\t\t%u challenge ACK%s sent due to unexpected RST\n");
	P(tcps_minmssdrops, "\t\t%u challenge ACK%s sent due to unexpected RST\n");
	swcsum = ts.tcps_snd_swcsum + ts.tcps_snd6_swcsum;
	if (swcsum || sflag <= 1)
		printf("\t\t%u checksummed in software\n", swcsum);
	P2(tcps_snd_swcsum, tcps_snd_swcsum_bytes,
	    "\t\t\t%u segment%s (%u byte%s) over IPv4\n");
	P2(tcps_snd6_swcsum, tcps_snd6_swcsum_bytes,
	    "\t\t\t%u segment%s (%u byte%s) over IPv6\n");
	P(tcps_rcvtotal, "\t%u packet%s received\n");
	P2(tcps_rcvackpack, tcps_rcvackbyte, "\t\t%u ack%s (for %u byte%s)\n");
	P(tcps_rcvdupack, "\t\t%u duplicate ack%s\n");
	P(tcps_rcvacktoomuch, "\t\t%u ack%s for unsent data\n");
	P2(tcps_rcvpack, tcps_rcvbyte,
	    "\t\t%u packet%s (%u byte%s) received in-sequence\n");
	P2(tcps_rcvduppack, tcps_rcvdupbyte,
	    "\t\t%u completely duplicate packet%s (%u byte%s)\n");
	P(tcps_pawsdrop, "\t\t%u old duplicate packet%s\n");
	P(tcps_rcvmemdrop, "\t\t%u received packet%s dropped due to low memory\n");
	P2(tcps_rcvpartduppack, tcps_rcvpartdupbyte,
	    "\t\t%u packet%s with some dup. data (%u byte%s duped)\n");
	P2(tcps_rcvoopack, tcps_rcvoobyte,
	    "\t\t%u out-of-order packet%s (%u byte%s)\n");
	P2(tcps_rcvpackafterwin, tcps_rcvbyteafterwin,
	    "\t\t%u packet%s (%u byte%s) of data after window\n");
	P(tcps_rcvwinprobe, "\t\t%u window probe%s\n");
	P(tcps_rcvwinupd, "\t\t%u window update packet%s\n");
	P(tcps_recovered_pkts, "\t\t%u packet%s recovered after loss\n");
	P(tcps_rcvafterclose, "\t\t%u packet%s received after close\n");
	P(tcps_badrst, "\t\t%u bad reset%s\n");
	P(tcps_rcvbadsum, "\t\t%u discarded for bad checksum%s\n");
	swcsum = ts.tcps_rcv_swcsum + ts.tcps_rcv6_swcsum;
	if (swcsum || sflag <= 1)
		printf("\t\t%u checksummed in software\n", swcsum);
	P2(tcps_rcv_swcsum, tcps_rcv_swcsum_bytes,
	    "\t\t\t%u segment%s (%u byte%s) over IPv4\n");
	P2(tcps_rcv6_swcsum, tcps_rcv6_swcsum_bytes,
	    "\t\t\t%u segment%s (%u byte%s) over IPv6\n");
	P(tcps_rcvbadoff, "\t\t%u discarded for bad header offset field%s\n");
	P0(tcps_rcvshort, "\t\t%u discarded because packet too short\n");
	P(tcps_connattempt, "\t%u connection request%s\n");
	P(tcps_accepts, "\t%u connection accept%s\n");
	P(tcps_badsyn, "\t%u bad connection attempt%s\n");
	P(tcps_listendrop, "\t%u listen queue overflow%s\n");
	P(tcps_connects, "\t%u connection%s established (including accepts)\n");
	P2(tcps_closed, tcps_drops,
	    "\t%u connection%s closed (including %u drop%s)\n");
	P(tcps_cachedrtt, "\t\t%u connection%s updated cached RTT on close\n");
	P(tcps_cachedrttvar,
	    "\t\t%u connection%s updated cached RTT variance on close\n");
	P(tcps_cachedssthresh,
	    "\t\t%u connection%s updated cached ssthresh on close\n");
	P(tcps_usedrtt, "\t\t%u connection%s initialized RTT from route cache\n");
	P(tcps_usedrttvar,
	    "\t\t%u connection%s initialized RTT variance from route cache\n");
	P(tcps_usedssthresh,
	    "\t\t%u connection%s initialized ssthresh from route cache\n");
	P(tcps_conndrops, "\t%u embryonic connection%s dropped\n");
	P2(tcps_rttupdated, tcps_segstimed,
	    "\t%u segment%s updated rtt (of %u attempt%s)\n");
	P(tcps_rexmttimeo, "\t%u retransmit timeout%s\n");
	P(tcps_timeoutdrop, "\t\t%u connection%s dropped by rexmit timeout\n");
	P(tcps_rxtfindrop, "\t\t%u connection%s dropped after retransmitting FIN\n");
	P(tcps_sndrexmitbad, "\t\t%u unnecessary packet retransmissions%s\n");
	P(tcps_persisttimeo, "\t%u persist timeout%s\n");
	P(tcps_persistdrop, "\t\t%u connection%s dropped by persist timeout\n");
	P(tcps_keeptimeo, "\t%u keepalive timeout%s\n");
	P(tcps_keepprobe, "\t\t%u keepalive probe%s sent\n");
	P(tcps_keepdrops, "\t\t%u connection%s dropped by keepalive\n");
	P(tcps_ka_offload_drops, "\t\t%u connection%s dropped by keepalive offload\n");
	P(tcps_predack, "\t%u correct ACK header prediction%s\n");
	P(tcps_preddat, "\t%u correct data packet header prediction%s\n");
	P(tcps_sack_recovery_episode, "\t%u SACK recovery episode%s\n");
	P(tcps_sack_rexmits, "\t%u segment rexmit%s in SACK recovery episodes\n");
	P(tcps_sack_rexmit_bytes, "\t%u byte rexmit%s in SACK recovery episodes\n");
	P(tcps_sack_rcv_blocks, "\t%u SACK option%s (SACK blocks) received\n");
	P(tcps_sack_send_blocks, "\t%u SACK option%s (SACK blocks) sent\n");
	P0(tcps_sack_sboverflow, "\t%u SACK scoreboard overflow\n");
	P(tcps_limited_txt, "\t%u limited transmit%s done\n");
	P(tcps_early_rexmt, "\t%u early retransmit%s done\n");
	P(tcps_sack_ackadv, "\t%u time%s cumulative ack advanced along with SACK\n");
	P(tcps_pto, "\t%u probe timeout%s\n");
	P(tcps_rto_after_pto, "\t\t%u time%s retransmit timeout triggered after probe\n");
	P(tcps_probe_if, "\t\t%u time%s probe packets were sent for an interface\n");
	P(tcps_probe_if_conflict, "\t\t%u time%s couldn't send probe packets for an interface\n");
	P(tcps_tlp_recovery, "\t\t%u time%s fast recovery after tail loss\n");
	P(tcps_tlp_recoverlastpkt, "\t\t%u time%s recovered last packet \n");
	P(tcps_pto_in_recovery, "\t\t%u SACK based rescue retransmit%s\n");
	P(tcps_ecn_client_setup, "\t%u client connection%s attempted to negotiate ECN\n");
	P(tcps_ecn_client_success, "\t\t%u client connection%s successfully negotiated ECN\n");
	P(tcps_ecn_not_supported, "\t\t%u time%s graceful fallback to Non-ECN connection\n");
	P(tcps_ecn_lost_syn, "\t\t%u time%s lost ECN negotiating SYN, followed by retransmission\n");
	P(tcps_ecn_server_setup, "\t\t%u server connection%s attempted to negotiate ECN\n");
	P(tcps_ecn_server_success, "\t\t%u server connection%s successfully negotiated ECN\n");
	P(tcps_ecn_lost_synack, "\t\t%u time%s lost ECN negotiating SYN-ACK, followed by retransmission\n");
	P(tcps_ecn_recv_ce, "\t\t%u time%s received congestion experienced (CE) notification\n");
	P(tcps_ecn_recv_ece, "\t\t%u time%s CWR was sent in response to ECE\n");
	P(tcps_ecn_sent_ece, "\t\t%u time%s sent ECE notification\n");
	P(tcps_ecn_conn_recv_ce, "\t\t%u connection%s received CE atleast once\n");
	P(tcps_ecn_conn_recv_ece, "\t\t%u connection%s received ECE atleast once\n");
	P(tcps_ecn_conn_plnoce, "\t\t%u connection%s using ECN have seen packet loss but no CE\n");
	P(tcps_ecn_conn_pl_ce, "\t\t%u connection%s using ECN have seen packet loss and CE\n");
	P(tcps_ecn_conn_nopl_ce, "\t\t%u connection%s using ECN received CE but no packet loss\n");
	P(tcps_ecn_fallback_synloss, "\t\t%u connection%s fell back to non-ECN due to SYN-loss\n");
	P(tcps_ecn_fallback_reorder, "\t\t%u connection%s fell back to non-ECN due to reordering\n");
	P(tcps_ecn_fallback_ce, "\t\t%u connection%s fell back to non-ECN due to excessive CE-markings\n");
	P(tcps_ecn_fallback_droprst, "\t\t%u connection%s fell back caused by connection drop due to RST\n");
	P(tcps_ecn_fallback_droprxmt, "\t\t%u connection%s fell back due to drop after multiple retransmits \n");
	P(tcps_detect_reordering, "\t%u time%s packet reordering was detected on a connection\n");
	P(tcps_reordered_pkts, "\t\t%u time%s transmitted packets were reordered\n");
	P(tcps_delay_recovery, "\t\t%u time%s fast recovery was delayed to handle reordering\n");
	P(tcps_avoid_rxmt, "\t\t%u time%s retransmission was avoided by delaying recovery\n");
	P(tcps_tailloss_rto, "\t%u retransmission%s due to tail loss\n");
	P(tcps_dsack_sent, "\t%u time%s DSACK option was sent\n");
	P(tcps_dsack_recvd, "\t\t%u time%s DSACK option was received\n");
	P(tcps_dsack_badrexmt, "\t\t%u time%s recovered from bad retransmission using DSACK\n");
	P(tcps_dsack_ackloss, "\t\t%u time%s ignored DSACK due to ack loss\n");
	P(tcps_dsack_recvd_old, "\t\t%u time%s ignored old DSACK options\n");
	P(tcps_pmtudbh_reverted, "\t%u time%s PMTU Blackhole detection, size reverted\n");
	P(tcps_drop_after_sleep, "\t%u connection%s were dropped after long sleep\n");
	P(tcps_tfo_cookie_sent, "\t%u time%s a TFO-cookie has been announced\n");
	P(tcps_tfo_syn_data_rcv, "\t%u SYN%s with data and a valid TFO-cookie have been received\n");
	P(tcps_tfo_cookie_req_rcv, "\t%u SYN%s with TFO-cookie-request received\n");
	P(tcps_tfo_cookie_invalid, "\t%u time%s an invalid TFO-cookie has been received\n");
	P(tcps_tfo_cookie_req, "\t%u time%s we requested a TFO-cookie\n");
	P(tcps_tfo_cookie_rcv, "\t\t%u time%s the peer announced a TFO-cookie\n");
	P(tcps_tfo_syn_data_sent, "\t%u time%s we combined SYN with data and a TFO-cookie\n");
	P(tcps_tfo_syn_data_acked, "\t\t%u time%s our SYN with data has been acknowledged\n");
	P(tcps_tfo_syn_loss, "\t%u time%s a connection-attempt with TFO fell back to regular TCP\n");
	P(tcps_tfo_blackhole, "\t%u time%s a TFO-connection blackhole'd\n");
	P(tcps_tfo_cookie_wrong, "\t%u time%s a TFO-cookie we sent was wrong\n");
	P(tcps_tfo_no_cookie_rcv, "\t%u time%s did not received a TFO-cookie we asked for\n");
	P(tcps_tfo_heuristics_disable, "\t%u time%s TFO got disabled due to heuristicsn\n");
	P(tcps_tfo_sndblackhole, "\t%u time%s TFO got blackholed in the sending direction\n");
	P(tcps_mss_to_default, "\t%u time%s maximum segment size was changed to default\n");
	P(tcps_mss_to_medium, "\t%u time%s maximum segment size was changed to medium\n");
	P(tcps_mss_to_low, "\t%u time%s maximum segment size was changed to low\n");
	P(tcps_timer_drift_le_1_ms, "\t%u timer drift%s less or equal to 1 ms\n");
	P(tcps_timer_drift_le_10_ms, "\t%u timer drift%s less or equal to 10 ms\n");
	P(tcps_timer_drift_le_20_ms, "\t%u timer drift%s less or equal to 20 ms\n");
	P(tcps_timer_drift_le_50_ms, "\t%u timer drift%s less or equal to 50 ms\n");
	P(tcps_timer_drift_le_100_ms, "\t%u timer drift%s less or equal to 100 ms\n");
	P(tcps_timer_drift_le_200_ms, "\t%u timer drift%s less or equal to 200 ms\n");
	P(tcps_timer_drift_le_500_ms, "\t%u timer drift%s less or equal to 500 ms\n");
	P(tcps_timer_drift_le_1000_ms, "\t%u timer drift%s less or equal to 1000 ms\n");
	P(tcps_timer_drift_gt_1000_ms, "\t%u timer drift%s greater than to 1000 ms\n");
	P(tcps_sc_dropped, "\t%u time%s could not reply to packet\n");
	PY(tcps_sc_completed, "\t%u successful extraction of entr%s\n");
	PY(tcps_sc_aborted, "\t%u syncache entr%s aborted\n");
	P(tcps_sc_sendcookie, "\t%u SYN cookie%s sent\n");
	P(tcps_sc_recvcookie, "\t%u SYN cookie%s received\n");

#undef P
#undef P0
#undef P2
#undef P2A
#undef PY

	len = sizeof(pcbcount);
	if (sysctlbyname("net.inet.tcp.pcbcount", &pcbcount, &len, NULL, 0) == 0) {
		if (pcbcount != 0 || sflag <= 1)
			printf("\t%u open TCP socket%s\n", pcbcount,
			    plural(pcbcount));
	}
	return 0;
}

static int
udp_stats(const char *name)
{
	struct udpstat us;
	size_t len = sizeof(us);
	uint32_t swcsum;
	uint32_t delivered;
	u_int pcbcount;

	memset(&us, 0, sizeof(us));
	if (sysctlbyname("net.inet.udp.stats", &us, &len, NULL, 0) < 0) {
		warn("sysctl: net.inet.udp.stats");
		return -1;
	}
	printf("%s:\n", name);
#define P(f, m) if (us.f || sflag <= 1) printf(m, us.f, plural(us.f))
#define P0(f, m) if (us.f || sflag <= 1) printf(m, us.f)
#define P2(f1, f2, m) if (us.f1 || us.f2 || sflag <= 1) \
	printf(m, us.f1, plural(us.f1), us.f2, plural(us.f2))

	P(udps_ipackets, "\t%u datagram%s received\n");
	P0(udps_hdrops, "\t\t%u with incomplete header\n");
	P0(udps_badlen, "\t\t%u with bad data length field\n");
	P0(udps_badsum, "\t\t%u with bad checksum\n");
	P0(udps_nosum, "\t\t%u with no checksum\n");
	swcsum = us.udps_rcv_swcsum + us.udps_rcv6_swcsum;
	if (swcsum || sflag <= 1)
		printf("\t\t%u checksummed in software\n", swcsum);
	P2(udps_rcv_swcsum, udps_rcv_swcsum_bytes,
	    "\t\t\t%u datagram%s (%u byte%s) over IPv4\n");
	P2(udps_rcv6_swcsum, udps_rcv6_swcsum_bytes,
	    "\t\t\t%u datagram%s (%u byte%s) over IPv6\n");
	P0(udps_noport, "\t\t%u dropped due to no socket\n");
	P(udps_noportbcast, "\t\t%u broadcast/multicast datagram%s undelivered\n");
	P(udps_noportmcast, "\t\t%u IPv6 multicast datagram%s undelivered\n");
	P(udps_filtermcast, "\t\t%u time%s multicast source filter matched\n");
	P0(udps_fullsock, "\t\t%u dropped due to full socket buffers\n");
	P0(udpps_pcbhashmiss, "\t\t%u not for hashed pcb\n");
	delivered = us.udps_ipackets - us.udps_hdrops - us.udps_badlen -
	    us.udps_badsum - us.udps_noport - us.udps_noportbcast -
	    us.udps_fullsock;
	if (delivered || sflag <= 1)
		printf("\t\t%u delivered\n", delivered);
	P(udps_opackets, "\t%u datagram%s output\n");
	swcsum = us.udps_snd_swcsum + us.udps_snd6_swcsum;
	if (swcsum || sflag <= 1)
		printf("\t\t%u checksummed in software\n", swcsum);
	P2(udps_snd_swcsum, udps_snd_swcsum_bytes,
	    "\t\t\t%u datagram%s (%u byte%s) over IPv4\n");
	P2(udps_snd6_swcsum, udps_snd6_swcsum_bytes,
	    "\t\t\t%u datagram%s (%u byte%s) over IPv6\n");

#undef P
#undef P0
#undef P2

	len = sizeof(pcbcount);
	if (sysctlbyname("net.inet.udp.pcbcount", &pcbcount, &len, NULL, 0) == 0) {
		if (pcbcount != 0 || sflag <= 1)
			printf("\t%u open UDP socket%s\n", pcbcount,
			    plural(pcbcount));
	}
	return 0;
}

static int
ip_stats(const char *name)
{
	struct ipstat is;
	size_t len = sizeof(is);
	u_int pcbcount;

	memset(&is, 0, sizeof(is));
	if (sysctlbyname("net.inet.ip.stats", &is, &len, NULL, 0) < 0) {
		warn("sysctl: net.inet.ip.stats");
		return -1;
	}
	printf("%s:\n", name);
#define P(f, m) if (is.f || sflag <= 1) printf(m, is.f, plural(is.f))
#define P0(f, m) if (is.f || sflag <= 1) printf(m, is.f)
#define P2(f1, f2, m) if (is.f1 || is.f2 || sflag <= 1) \
	printf(m, is.f1, plural(is.f1), is.f2, plural(is.f2))

	P(ips_total, "\t%u total packet%s received\n");
	P(ips_badsum, "\t\t%u bad header checksum%s\n");
	P2(ips_rcv_swcsum, ips_rcv_swcsum_bytes,
	    "\t\t%u header%s (%u byte%s) checksummed in software\n");
	P0(ips_toosmall, "\t\t%u with size smaller than minimum\n");
	P0(ips_tooshort, "\t\t%u with data size < data length\n");
	P0(ips_adj, "\t\t%u with data size > data length\n");
	P(ips_adj_hwcsum_clr, "\t\t\t%u packet%s forced to software checksum\n");
	P0(ips_toolong, "\t\t%u with ip length > max ip packet size\n");
	P0(ips_badhlen, "\t\t%u with header length < data size\n");
	P0(ips_badlen, "\t\t%u with data length < header length\n");
	P0(ips_badoptions, "\t\t%u with bad options\n");
	P0(ips_badvers, "\t\t%u with incorrect version number\n");
	P(ips_fragments, "\t\t%u fragment%s received\n");
	P0(ips_fragdropped, "\t\t\t%u dropped (dup or out of space)\n");
	P0(ips_fragtimeout, "\t\t\t%u dropped after timeout\n");
	P0(ips_reassembled, "\t\t\t%u reassembled ok\n");
	P(ips_delivered, "\t\t%u packet%s for this host\n");
	P(ips_noproto, "\t\t%u packet%s for unknown/unsupported protocol\n");
	P(ips_forward, "\t\t%u packet%s forwarded");
	P(ips_fastforward, " (%u packet%s fast forwarded)");
	if (is.ips_forward || sflag <= 1)
		putchar('\n');
	P(ips_cantforward, "\t\t%u packet%s not forwardable\n");
	P(ips_notmember, "\t\t%u packet%s received for unknown multicast group\n");
	P(ips_redirectsent, "\t\t%u redirect%s sent\n");
	P(ips_rxc_collisions, "\t\t%u input packet%s not chained due to collision\n");
	P(ips_rxc_chained, "\t\t%u input packet%s processed in a chain\n");
	P(ips_rxc_notchain, "\t\t%u input packet%s unable to chain\n");
	P(ips_rxc_chainsz_gt2, "\t\t%u input packet chain%s processed with length greater than 2\n");
	P(ips_rxc_chainsz_gt4, "\t\t%u input packet chain%s processed with length greater than 4\n");
	P(ips_rxc_notlist, "\t\t%u input packet%s did not go through list processing path\n");
	P(ips_rcv_if_weak_match, "\t\t%u input packet%s that passed the weak ES interface address match\n");
	P(ips_rcv_if_no_match, "\t\t%u input packet%s with no interface address match\n");
	P(ips_localout, "\t%u packet%s sent from this host\n");
	P(ips_rawout, "\t\t%u packet%s sent with fabricated ip header\n");
	P(ips_odropped, "\t\t%u output packet%s dropped due to no bufs, etc.\n");
	P(ips_noroute, "\t\t%u output packet%s discarded due to no route\n");
	P(ips_fragmented, "\t\t%u output datagram%s fragmented\n");
	P(ips_ofragments, "\t\t%u fragment%s created\n");
	P(ips_cantfrag, "\t\t%u datagram%s that can't be fragmented\n");
	P(ips_nogif, "\t\t%u tunneling packet%s that can't find gif\n");
	P(ips_badaddr, "\t\t%u datagram%s with bad address in header\n");
	P(ips_pktdropcntrl, "\t\t%u packet%s dropped due to no bufs for control data\n");
	P(ips_necp_policy_drop, "\t\t%u packet%s dropped due to NECP policy\n");
	P2(ips_snd_swcsum, ips_snd_swcsum_bytes,
	    "\t\t%u header%s (%u byte%s) checksummed in software\n");

#undef P
#undef P0
#undef P2

	len = sizeof(pcbcount);
	if (sysctlbyname("net.inet.raw.pcbcount", &pcbcount, &len, NULL, 0) < 0)
		return -1;
	if (pcbcount != 0 || sflag <= 1)
		printf("\t%u open raw IP socket%s\n", pcbcount,
		    plural(pcbcount));
	return 0;
}

static const char *icmpnames[] = {
	"echo reply",
	"#1",
	"#2",
	"destination unreachable",
	"source quench",
	"routing redirect",
	"#6",
	"#7",
	"echo",
	"router advertisement",
	"router solicitation",
	"time exceeded",
	"parameter problem",
	"time stamp",
	"time stamp reply",
	"information request",
	"information request reply",
	"address mask request",
	"address mask reply",
};

static int
icmp_stats(const char *name)
{
	struct icmpstat ic;
	int mib[4];
	size_t len = sizeof(ic);
	int i, first;

	mib[0] = CTL_NET;
	mib[1] = PF_INET;
	mib[2] = IPPROTO_ICMP;
	mib[3] = ICMPCTL_STATS;
	memset(&ic, 0, len);
	if (sysctl(mib, 4, &ic, &len, NULL, 0) < 0)
		return -1;
	printf("%s:\n", name);
#define P(f, m) if (ic.f || sflag <= 1) printf(m, ic.f, plural(ic.f))
#define P0(f, m) if (ic.f || sflag <= 1) printf(m, ic.f)

	P(icps_error, "\t%u call%s to icmp_error\n");
	P(icps_oldicmp, "\t%u error%s not generated 'cuz old message was icmp\n");
	first = 1;
	for (i = 0; i < ICMP_MAXTYPE + 1; i++)
		if (ic.icps_outhist[i] != 0) {
			if (first) {
				printf("\tOutput histogram:\n");
				first = 0;
			}
			printf("\t\t%s: %u\n", icmpnames[i], ic.icps_outhist[i]);
		}
	P(icps_badcode, "\t%u message%s with bad code fields\n");
	P(icps_tooshort, "\t%u message%s < minimum length\n");
	P(icps_checksum, "\t%u bad checksum%s\n");
	P(icps_badlen, "\t%u message%s with bad length\n");
	P0(icps_bmcastecho, "\t%u multicast echo requests ignored\n");
	P0(icps_bmcasttstamp, "\t%u multicast timestamp requests ignored\n");
	first = 1;
	for (i = 0; i < ICMP_MAXTYPE + 1; i++)
		if (ic.icps_inhist[i] != 0) {
			if (first) {
				printf("\tInput histogram:\n");
				first = 0;
			}
			printf("\t\t%s: %u\n", icmpnames[i], ic.icps_inhist[i]);
		}
	P(icps_reflect, "\t%u message response%s generated\n");

#undef P
#undef P0

	mib[3] = ICMPCTL_MASKREPL;
	len = sizeof(i);
	if (sysctl(mib, 4, &i, &len, NULL, 0) < 0)
		return -1;
	printf("\tICMP address mask responses are %sabled\n", i ? "en" : "dis");
	return 0;
}

static int
igmp_stats(const char *name)
{
	struct igmpstat_v3 ig;
	size_t len = sizeof(ig);

	memset(&ig, 0, sizeof(ig));
	if (sysctlbyname("net.inet.igmp.v3stats", &ig, &len, NULL, 0) < 0) {
		warn("sysctl: net.inet.igmp.v3stats");
		return -1;
	}
	if (ig.igps_version != IGPS_VERSION_3)
		warnx("%s: version mismatch (%d != %d)", "igmp_stats",
		    ig.igps_version, IGPS_VERSION_3);
	if (ig.igps_len != IGPS_VERSION3_LEN)
		warnx("%s: size mismatch (%d != %d)", "igmp_stats",
		    ig.igps_len, IGPS_VERSION3_LEN);
	printf("%s:\n", name);
#define P(f, m) if (ig.f || sflag <= 1) \
	printf(m, (uintmax_t)ig.f, plural((uintmax_t)ig.f))
#define PY(f, m) if (ig.f || sflag <= 1) \
	printf(m, (uintmax_t)ig.f, ig.f != 1 ? "ies" : "y")

	P(igps_rcv_total, "\t%ju message%s received\n");
	P(igps_rcv_tooshort, "\t%ju message%s received with too few bytes\n");
	P(igps_rcv_badttl, "\t%ju message%s received with wrong TTL\n");
	P(igps_rcv_badsum, "\t%ju message%s received with bad checksum\n");
	PY(igps_rcv_v1v2_queries, "\t%ju V1/V2 membership quer%s received\n");
	PY(igps_rcv_v3_queries, "\t%ju V3 membership quer%s received\n");
	PY(igps_rcv_badqueries, "\t%ju membership quer%s received with invalid field(s)\n");
	PY(igps_rcv_gen_queries, "\t%ju general quer%s received\n");
	PY(igps_rcv_group_queries, "\t%ju group quer%s received\n");
	PY(igps_rcv_gsr_queries, "\t%ju group-source quer%s received\n");
	PY(igps_drop_gsr_queries, "\t%ju group-source quer%s dropped\n");
	P(igps_rcv_reports, "\t%ju membership report%s received\n");
	P(igps_rcv_badreports, "\t%ju membership report%s received with invalid field(s)\n");
	P(igps_rcv_ourreports, "\t%ju membership report%s received for groups to which we belong\n");
	P(igps_rcv_nora, "\t%ju V3 report%s received without Router Alert\n");
	P(igps_snd_reports, "\t%ju membership report%s sent\n");

#undef P
#undef PY

	return 0;
}

static const char *
ip6_nhname(int nh)
{
	static char buf[8];

	switch (nh) {
	case 0: return "hop by hop";
	case 1: return "ICMP";
	case 2: return "IGMP";
	case 4: return "IP";
	case 6: return "TCP";
	case 17: return "UDP";
	case 22: return "IDP";
	case 29: return "TP";
	case 41: return "IP6";
	case 43: return "routing";
	case 44: return "fragment";
	case 50: return "ESP";
	case 51: return "AH";
	case 58: return "ICMP6";
	case 59: return "no next header";
	case 60: return "destination option";
	case 62: return "mobility";
	case 80: return "ISOIP";
	case 89: return "OSPF";
	case 97: return "Ethernet";
	case 103: return "PIM";
	}
	(void)snprintf(buf, sizeof(buf), "#%d", nh);
	return (buf);
}

static void
ip6_scopestat(u_quad_t n, int scope)
{
	switch (scope) {
	case 1:
		printf("\t\t\t%llu node-local%s\n",
		    (unsigned long long)n, plural(n));
		break;
	case 2:
		printf("\t\t\t%llu link-local%s\n",
		    (unsigned long long)n, plural(n));
		break;
	case 5:
		printf("\t\t\t%llu site-local%s\n",
		    (unsigned long long)n, plural(n));
		break;
	case 14:
		printf("\t\t\t%llu global%s\n",
		    (unsigned long long)n, plural(n));
		break;
	default:
		printf("\t\t\t%llu addresses scope=%x\n",
		    (unsigned long long)n, scope);
	}
}

static const char *ip6_srcrulenames[IP6S_SRCRULE_COUNT] = {
	"default",
	"prefer same address",
	"prefer appropriate scope",
	"avoid deprecated addresses",
	"prefer home addresses",
	"prefer outgoing interface",
	"prefer matching label",
	"prefer temporary addresses",
	"prefer addresses on alive interfaces",
	"use longest matching prefix",
};

static int
ip6_stats(const char *name)
{
	struct ip6stat s;
	int mib[4], i, first;
	size_t len = sizeof(s);
	char ifbuf[IFNAMSIZ];

	mib[0] = CTL_NET;
	mib[1] = PF_INET6;
	mib[2] = IPPROTO_IPV6;
	mib[3] = IPV6CTL_STATS;
	memset(&s, 0, len);
	if (sysctl(mib, 4, &s, &len, NULL, 0) < 0) {
		warn("sysctl: net.inet6.ip6.stats");
		return (-1);
	}
	printf("%s:\n", name);
#define P(f, m) if (s.f || sflag <= 1) \
	printf(m, (unsigned long long)s.f, plural(s.f))
#define P0(f, m) if (s.f || sflag <= 1) \
	printf(m, (unsigned long long)s.f)

	P(ip6s_total, "\t%llu total packet%s received\n");
	P0(ip6s_toosmall, "\t\t%llu with size smaller than minimum\n");
	P0(ip6s_tooshort, "\t\t%llu with data size < data length\n");
	P0(ip6s_adj, "\t\t%llu with data size > data length\n");
	P(ip6s_adj_hwcsum_clr,
	    "\t\t\t%llu packet%s forced to software checksum\n");
	P0(ip6s_badoptions, "\t\t%llu with bad options\n");
	P0(ip6s_badvers, "\t\t%llu with incorrect version number\n");
	P(ip6s_fragments, "\t\t%llu fragment%s received\n");
	P0(ip6s_fragdropped, "\t\t\t%llu dropped (dup or out of space)\n");
	P0(ip6s_fragtimeout, "\t\t\t%llu dropped after timeout\n");
	P0(ip6s_fragoverflow, "\t\t\t%llu exceeded limit\n");
	P0(ip6s_reassembled, "\t\t\t%llu reassembled ok\n");
	P0(ip6s_atmfrag_rcvd, "\t\t\t%llu atomic fragments received\n");
	P(ip6s_delivered, "\t\t%llu packet%s for this host\n");
	P(ip6s_rcv_if_weak_match,
	    "\t\t%llu input packet%s that passed the weak ES interface address match\n");
	P(ip6s_rcv_if_no_match,
	    "\t\t%llu input packet%s with no interface address match\n");
	P(ip6s_forward, "\t\t%llu packet%s forwarded\n");
	P(ip6s_cantforward, "\t\t%llu packet%s not forwardable\n");
	P(ip6s_redirectsent, "\t\t%llu redirect%s sent\n");
	P(ip6s_notmember, "\t\t%llu multicast packet%s which we didn't join\n");
	P(ip6s_exthdrtoolong,
	    "\t\t%llu packet%s whose headers are not continuous\n");
	P(ip6s_nogif, "\t\t%llu tunneling packet%s that can't find gif\n");
	P(ip6s_toomanyhdr,
	    "\t\t%llu packet%s discarded due to too may headers\n");
	P0(ip6s_forward_cachehit, "\t\t%llu forward cache hit\n");
	P0(ip6s_forward_cachemiss, "\t\t%llu forward cache miss\n");
	P(ip6s_pktdropcntrl,
	    "\t\t%llu packet%s dropped due to no bufs for control data\n");
	P(ip6s_clat464_in_tooshort_drop,
	    "\t\t%llu input packet%s dropped due to too short length \n");
	P(ip6s_clat464_in_nov6addr_drop,
	    "\t\t%llu input packet%s dropped due to missing CLAT46 IPv6 address\n");
	P(ip6s_clat464_in_nov4addr_drop,
	    "\t\t%llu input packet%s dropped due to missing CLAT46 IPv4 address\n");
	P(ip6s_clat464_in_v4synthfail_drop,
	    "\t\t%llu input packet%s dropped due to CLAT46 IPv4 address derivation failure\n");
	P(ip6s_clat464_in_64transfail_drop,
	    "\t\t%llu input packet%s dropped due to CLAT46 IP header translation failure\n");
	P(ip6s_clat464_in_64proto_transfail_drop,
	    "\t\t%llu input packet%s dropped due to CLAT46 protocol translation failure\n");
	P(ip6s_clat464_in_64frag_transfail_drop,
	    "\t\t%llu input packet%s dropped due to CLAT46 fragment translation failure\n");
	P(ip6s_clat464_in_invalpbuf_drop,
	    "\t\t%llu input packet%s dropped due to invalid pbuf\n");
	P(ip6s_clat464_in_v4_drop,
	    "\t\t%llu input IPv4 packet%s dropped on CLAT46 enabled interface\n");
	P(ip6s_clat464_in_drop,
	    "\t\t%llu input packet%s dropped due to CLAT46 failures\n");
	P(ip6s_clat464_in_success,
	    "\t\t%llu input packet%s successfully translated from IPv6 to IPv4\n");
	P(ip6s_localout, "\t%llu packet%s sent from this host\n");
	P(ip6s_rawout, "\t\t%llu packet%s sent with fabricated ip header\n");
	P(ip6s_odropped,
	    "\t\t%llu output packet%s dropped due to no bufs, etc.\n");
	P(ip6s_noroute, "\t\t%llu output packet%s discarded due to no route\n");
	P(ip6s_fragmented, "\t\t%llu output datagram%s fragmented\n");
	P(ip6s_ofragments, "\t\t%llu fragment%s created\n");
	P(ip6s_cantfrag, "\t\t%llu datagram%s that can't be fragmented\n");
	P(ip6s_badscope, "\t\t%llu packet%s that violated scope rules\n");
	P(ip6s_necp_policy_drop, "\t\t%llu packet%s dropped due to NECP policy\n");
	P(ip6s_clat464_out_nov6addr_drop,
	    "\t\t%llu output packet%s dropped due to missing CLAT46 IPv6 address\n");
	P(ip6s_clat464_out_v6synthfail_drop,
	    "\t\t%llu output packet%s dropped due to CLAT46 IPv6 address synthesis failure\n");
	P(ip6s_clat464_out_46transfail_drop,
	    "\t\t%llu output packet%s dropped due to CLAT46 IP header translation failure\n");
	P(ip6s_clat464_out_46proto_transfail_drop,
	    "\t\t%llu output packet%s dropped due to CLAT46 protocol translation failure\n");
	P(ip6s_clat464_out_46frag_transfail_drop,
	    "\t\t%llu output packet%s dropped due to CLAT46 fragment translation failure\n");
	P(ip6s_clat464_out_invalpbuf_drop,
	    "\t\t%llu output packet%s dropped due to invalid pbuf\n");
	P(ip6s_clat464_out_drop,
	    "\t\t%llu output packet%s dropped due to CLAT46 failures\n");
	P(ip6s_clat464_out_success,
	    "\t\t%llu output packet%s successfully translated from IPv4 to IPv6\n");

	first = 1;
	for (i = 0; i < 256; i++)
		if (s.ip6s_nxthist[i] != 0) {
			if (first) {
				printf("\tInput histogram:\n");
				first = 0;
			}
			printf("\t\t%s: %llu\n", ip6_nhname(i),
			    (unsigned long long)s.ip6s_nxthist[i]);
		}

	printf("\tMbuf statistics:\n");
	printf("\t\t%llu one mbuf\n", (unsigned long long)s.ip6s_m1);
	for (first = 1, i = 0; i < 32; i++)
		if (s.ip6s_m2m[i] != 0) {
			if (first) {
				printf("\t\ttwo or more mbuf:\n");
				first = 0;
			}
			if (if_indextoname(i, ifbuf) != NULL)
				printf("\t\t\t%s= %llu\n", ifbuf,
				    (unsigned long long)s.ip6s_m2m[i]);
		}
	printf("\t\t%llu one ext mbuf\n", (unsigned long long)s.ip6s_mext1);
	printf("\t\t%llu two or more ext mbuf\n",
	    (unsigned long long)s.ip6s_mext2m);

	P(ip6s_sources_none,
	    "\t\t%llu failure%s of source address selection\n");
	for (i = 0; i < SCOPE6_ID_MAX; i++) {
		if (i == 0)
			printf("\t\tsource addresses on an outgoing I/F\n");
		ip6_scopestat(s.ip6s_sources_sameif[i], i);
	}
	for (i = 0; i < SCOPE6_ID_MAX; i++) {
		if (i == 0)
			printf("\t\tsource addresses on a non-outgoing I/F\n");
		ip6_scopestat(s.ip6s_sources_otherif[i], i);
	}
	for (i = 0; i < SCOPE6_ID_MAX; i++) {
		if (i == 0)
			printf("\t\tsource addresses of same scope\n");
		ip6_scopestat(s.ip6s_sources_samescope[i], i);
	}
	for (i = 0; i < SCOPE6_ID_MAX; i++) {
		if (i == 0)
			printf("\t\tsource addresses of a different scope\n");
		ip6_scopestat(s.ip6s_sources_otherscope[i], i);
	}
	for (i = 0; i < SCOPE6_ID_MAX; i++) {
		if (i == 0)
			printf("\t\tdeprecated source addresses\n");
		ip6_scopestat(s.ip6s_sources_deprecated[i], i);
	}
	printf("\t\tsource address selection\n");
	for (i = 0; i < IP6S_SRCRULE_COUNT; i++)
		if (ip6_srcrulenames[i] != NULL)
			printf("\t\t\t%llu rule%s %s\n",
			    (unsigned long long)s.ip6s_sources_rule[i],
			    plural(s.ip6s_sources_rule[i]),
			    ip6_srcrulenames[i]);
	P(ip6s_dad_collide,
	    "\t\t%llu duplicate address detection collision%s\n");
	P(ip6s_dad_loopcount,
	    "\t\t%llu duplicate address detection NS loop%s\n");
	P(ip6s_sources_skip_expensive_secondary_if,
	    "\t\t%llu time%s ignored source on secondary expensive I/F\n");

#undef P
#undef P0

	return (0);
}

static const char *
icmp6_name(int type)
{
	static char buf[8];

	switch (type) {
	case 1: return "unreach";
	case 2: return "packet too big";
	case 3: return "time exceed";
	case 4: return "parameter problem";
	case 128: return "echo";
	case 129: return "echo reply";
	case 130: return "multicast listener query";
	case 131: return "MLDv1 listener report";
	case 132: return "MLDv1 listener done";
	case 133: return "router solicitation";
	case 134: return "router advertisement";
	case 135: return "neighbor solicitation";
	case 136: return "neighbor advertisement";
	case 137: return "redirect";
	case 138: return "router renumbering";
	case 139: return "node information request";
	case 140: return "node information reply";
	case 141: return "inverse neighbor solicitation";
	case 142: return "inverse neighbor advertisement";
	case 143: return "MLDv2 listener report";
	}
	(void)snprintf(buf, sizeof(buf), "#%d", type);
	return (buf);
}

static int
icmp6_stats(const char *name)
{
	struct icmp6stat ic;
	int mib[4], i, first;
	size_t len;
	void *buf;

	mib[0] = CTL_NET;
	mib[1] = PF_INET6;
	mib[2] = IPPROTO_ICMPV6;
	mib[3] = ICMPV6CTL_STATS;
	len = 0;
	if (sysctl(mib, 4, NULL, &len, NULL, 0) < 0) {
		warn("sysctl: net.inet6.icmp6.stats");
		return (-1);
	}
	buf = calloc(1, len);
	if (buf == NULL) {
		warn("malloc");
		return (-1);
	}
	if (sysctl(mib, 4, buf, &len, NULL, 0) < 0) {
		warn("sysctl: net.inet6.icmp6.stats");
		free(buf);
		return (-1);
	}
	memset(&ic, 0, sizeof(ic));
	memcpy(&ic, buf, len < sizeof(ic) ? len : sizeof(ic));
	free(buf);
	printf("%s:\n", name);
#define P(f, m) if (ic.f || sflag <= 1) \
	printf(m, (unsigned long long)ic.f, plural(ic.f))
#define P0(f, m) printf(m, (unsigned long long)ic.f)

	P(icp6s_error, "\t%llu call%s to icmp_error\n");
	P(icp6s_canterror,
	    "\t%llu error%s not generated because old message was icmp error or so\n");
	P(icp6s_toofreq,
	    "\t%llu error%s not generated because rate limitation\n");
	first = 1;
	for (i = 0; i < 256; i++)
		if (ic.icp6s_outhist[i] != 0) {
			if (first) {
				printf("\tOutput histogram:\n");
				first = 0;
			}
			printf("\t\t%s: %llu\n", icmp6_name(i),
			    (unsigned long long)ic.icp6s_outhist[i]);
		}
	P(icp6s_badcode, "\t%llu message%s with bad code fields\n");
	P(icp6s_tooshort, "\t%llu message%s < minimum length\n");
	P(icp6s_checksum, "\t%llu bad checksum%s\n");
	P(icp6s_badlen, "\t%llu message%s with bad length\n");
	first = 1;
	for (i = 0; i < 256; i++)
		if (ic.icp6s_inhist[i] != 0) {
			if (first) {
				printf("\tInput histogram:\n");
				first = 0;
			}
			printf("\t\t%s: %llu\n", icmp6_name(i),
			    (unsigned long long)ic.icp6s_inhist[i]);
		}
	printf("\tHistogram of error messages to be generated:\n");
	P0(icp6s_odst_unreach_noroute, "\t\t%llu no route\n");
	P0(icp6s_odst_unreach_admin, "\t\t%llu administratively prohibited\n");
	P0(icp6s_odst_unreach_beyondscope, "\t\t%llu beyond scope\n");
	P0(icp6s_odst_unreach_addr, "\t\t%llu address unreachable\n");
	P0(icp6s_odst_unreach_noport, "\t\t%llu port unreachable\n");
	P0(icp6s_opacket_too_big, "\t\t%llu packet too big\n");
	P0(icp6s_otime_exceed_transit, "\t\t%llu time exceed transit\n");
	P0(icp6s_otime_exceed_reassembly, "\t\t%llu time exceed reassembly\n");
	P0(icp6s_oparamprob_header, "\t\t%llu erroneous header field\n");
	P0(icp6s_oparamprob_nextheader, "\t\t%llu unrecognized next header\n");
	P0(icp6s_oparamprob_option, "\t\t%llu unrecognized option\n");
	P0(icp6s_oredirect, "\t\t%llu redirect\n");
	P0(icp6s_ounknown, "\t\t%llu unknown\n");
	P(icp6s_reflect, "\t%llu message response%s generated\n");
	P(icp6s_nd_toomanyopt, "\t%llu message%s with too many ND options\n");
	P(icp6s_nd_badopt, "\t%llu message%s with bad ND options\n");
	P(icp6s_badns, "\t%llu bad neighbor solicitation message%s\n");
	P(icp6s_badna, "\t%llu bad neighbor advertisement message%s\n");
	P(icp6s_badrs, "\t%llu bad router solicitation message%s\n");
	P(icp6s_badra, "\t%llu bad router advertisement message%s\n");
	P(icp6s_badredirect, "\t%llu bad redirect message%s\n");
	P(icp6s_pmtuchg, "\t%llu path MTU change%s\n");
	P(icp6s_rfc6980_drop, "\t%llu dropped fragmented NDP message%s\n");

#undef P
#undef P0

	return (0);
}

struct protox {
	const char *name;
	int proto;
	int (*stats)(const char *);
};

static const struct protox protox[] = {
	{ "tcp", IPPROTO_TCP, tcp_stats },
	{ "udp", IPPROTO_UDP, udp_stats },
	{ "ip", IPPROTO_RAW, ip_stats },
	{ "icmp", IPPROTO_ICMP, icmp_stats },
	{ "igmp", IPPROTO_IGMP, igmp_stats },
	{ "ip6", IPPROTO_IPV6, ip6_stats },
	{ "icmp6", IPPROTO_ICMPV6, icmp6_stats },
	{ NULL, 0, NULL }
};

/*
 * Routing statistics (-rs).  Apple's 64-bit NET_RT_STAT_64 op and
 * struct rtstat_64 are not in the public SDK; the op number (11) and the
 * six uint64 fields in rtstat order are host-probed facts (the 48-byte
 * sysctl result matched struct rtstat field for field).  Kernels without
 * it, ravynOS included, serve the 32-bit NET_RT_STAT instead.
 */
#define NET_RT_STAT64	11
struct rtstat_64 {
	uint64_t rts_badredirect;
	uint64_t rts_dynamic;
	uint64_t rts_newgateway;
	uint64_t rts_unreach;
	uint64_t rts_wildcard;
	uint64_t rts_badrtgwroute;
};

static void
rt_stats(void)
{
	struct rtstat_64 rs64;
	struct rtstat rs;
	int mib[6];
	size_t len;
	int rttrash, pcbcount;

	printf("routing:\n");

	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = 0;
	mib[4] = NET_RT_STAT64;
	mib[5] = 0;
	len = sizeof(rs64);
	if (sysctl(mib, 6, &rs64, &len, NULL, 0) == 0) {
#define	PR64(f, m) if (rs64.f || sflag <= 1) \
	printf(m, (unsigned long long)rs64.f, plural(rs64.f))
		PR64(rts_badredirect, "\t%llu bad routing redirect%s\n");
		PR64(rts_dynamic, "\t%llu dynamically created route%s\n");
		PR64(rts_newgateway, "\t%llu new gateway%s due to redirects\n");
		PR64(rts_unreach, "\t%llu destination%s found unreachable\n");
		PR64(rts_wildcard, "\t%llu use%s of a wildcard route\n");
		PR64(rts_badrtgwroute, "\t%llu lookup%s returned indirect "
		    "routes pointing to indirect gateway route\n");
#undef PR64
	} else {
		mib[4] = NET_RT_STAT;
		len = sizeof(rs);
		if (sysctl(mib, 6, &rs, &len, NULL, 0) == 0) {
#define	PR32(f, m) if (rs.f || sflag <= 1) \
	printf(m, rs.f, plural(rs.f))
			PR32(rts_badredirect,
			    "\t%d bad routing redirect%s\n");
			PR32(rts_dynamic,
			    "\t%d dynamically created route%s\n");
			PR32(rts_newgateway,
			    "\t%d new gateway%s due to redirects\n");
			PR32(rts_unreach,
			    "\t%d destination%s found unreachable\n");
			PR32(rts_wildcard,
			    "\t%d use%s of a wildcard route\n");
			PR32(rts_badrtgwroute, "\t%d lookup%s returned "
			    "indirect routes pointing to indirect "
			    "gateway route\n");
#undef PR32
		}
	}

	mib[4] = NET_RT_TRASH;
	len = sizeof(rttrash);
	if (sysctl(mib, 6, &rttrash, &len, NULL, 0) == 0 &&
	    (rttrash || sflag <= 1))
		printf("\t%u route%s not in table but not freed\n",
		    rttrash, plural((uintmax_t)rttrash));

	len = sizeof(pcbcount);
	if (sysctlbyname("net.route.pcbcount", &pcbcount, &len, NULL,
	    0) == 0 && (pcbcount != 0 || sflag <= 1))
		printf("\t%u open routing socket%s\n", pcbcount,
		    plural((uintmax_t)pcbcount));
}

static int
stats_display(void)
{
	const struct protox *tp;
	int ret = 0;

	if (rflag) {
		rt_stats();
		return 0;
	}
	if (proto_name != NULL) {
		for (tp = protox; tp->name != NULL; tp++)
			if (strcmp(tp->name, proto_name) == 0)
				break;
		if (tp->name == NULL) {
			warnx("%s: unknown or uninstrumented protocol",
			    proto_name);
			return 1;
		}
		return tp->stats(tp->name) < 0 ? 1 : 0;
	}
	for (tp = protox; tp->name != NULL; tp++)
		if (tp->stats(tp->name) < 0)
			ret = 1;
	return ret;
}

/*
 * Internet socket listing (the default display).  Data comes from the
 * public pcblist64 sysctls: xtcpcb64 records for TCP, xinpcb64 for UDP.
 * Column layout follows Apple's netstat as observed on the host.
 */
#define ROUNDUP64(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))

static char *
inetname4(struct in_addr inp)
{
	static char line[NI_MAXHOST];
	struct hostent *hp;
	const char *cp = NULL;
	int net, lna;

	if (!nflag && inp.s_addr != INADDR_ANY) {
		net = inet_netof(inp);
		lna = inet_lnaof(inp);
		if (lna == INADDR_ANY) {
			struct netent *np = getnetbyaddr(net, AF_INET);

			if (np != NULL)
				cp = np->n_name;
		}
		if (cp == NULL) {
			hp = gethostbyaddr((char *)&inp, sizeof(inp), AF_INET);
			if (hp != NULL)
				cp = hp->h_name;
		}
	}
	if (inp.s_addr == INADDR_ANY)
		strlcpy(line, "*", sizeof(line));
	else if (cp != NULL)
		strlcpy(line, cp, sizeof(line));
	else if (inet_ntop(AF_INET, &inp, line, sizeof(line)) == NULL)
		strlcpy(line, "?", sizeof(line));
	return line;
}

static char *
inetname6(struct in6_addr *in6)
{
	static char line[NI_MAXHOST];
	struct hostent *hp;
	const char *cp = NULL;

	if (!nflag && !IN6_IS_ADDR_UNSPECIFIED(in6)) {
		hp = gethostbyaddr((char *)in6, sizeof(*in6), AF_INET6);
		if (hp != NULL)
			cp = hp->h_name;
	}
	if (IN6_IS_ADDR_UNSPECIFIED(in6))
		strlcpy(line, "*", sizeof(line));
	else if (cp != NULL)
		strlcpy(line, cp, sizeof(line));
	else if (inet_ntop(AF_INET6, in6, line, sizeof(line)) == NULL)
		strlcpy(line, "?", sizeof(line));
	return line;
}

static void
inetprint4(struct in_addr *in, int port, const char *proto, int numeric_port)
{
	struct servent *sp = NULL;
	char line[80], *cp;
	int width;

	if (Wflag)
		snprintf(line, sizeof(line), "%s.", inetname4(*in));
	else
		snprintf(line, sizeof(line), "%.*s.",
		    (Aflag && !numeric_port) ? 12 : 16, inetname4(*in));
	cp = line + strlen(line);
	if (!numeric_port && port)
		sp = getservbyport(port, proto);
	if (sp || port == 0)
		snprintf(cp, sizeof(line) - (cp - line), "%.15s ",
		    sp ? sp->s_name : "*");
	else
		snprintf(cp, sizeof(line) - (cp - line), "%d ",
		    ntohs((u_short)port));
	width = lflag ? 45 : Aflag ? 18 : 22;
	if (Wflag)
		printf("%-*s ", width, line);
	else
		printf("%-*.*s ", width, width, line);
}

static void
inetprint6(struct in6_addr *in6, int port, const char *proto, int numeric_port)
{
	struct servent *sp = NULL;
	char line[80], *cp;
	int width;

	snprintf(line, sizeof(line), "%.*s.", lflag ? 40 : 16, inetname6(in6));
	cp = line + strlen(line);
	if (!numeric_port && port)
		sp = getservbyport(port, proto);
	if (sp || port == 0)
		snprintf(cp, sizeof(line) - (cp - line), "%.15s ",
		    sp ? sp->s_name : "*");
	else
		snprintf(cp, sizeof(line) - (cp - line), "%d ",
		    ntohs((u_short)port));
	width = lflag ? 45 : Aflag ? 18 : 22;
	if (Wflag)
		printf("%-*s ", width, line);
	else
		printf("%-*.*s ", width, width, line);
}

static const char *
tcp_state(int state)
{
	static char num[12];

	if (state < 0 || state >= TCP_NSTATES) {
		snprintf(num, sizeof(num), "%d", state);
		return num;
	}
	return tcpstates[state];
}

static void
sock_addrprint(struct xinpcb64 *inp, const char *name)
{
	int numeric;

	if (nflag) {
		numeric = 1;
	} else if (inp->inp_flags & INP_ANONPORT) {
		numeric = 1;
	} else {
		numeric = 0;
	}
	if (inp->inp_vflag & INP_IPV4) {
		inetprint4(&inp->inp_dependladdr.inp46_local.ia46_addr4,
		    inp->inp_lport, name, numeric);
		if (Lflag)
			return;
		inetprint4(&inp->inp_dependfaddr.inp46_foreign.ia46_addr4,
		    inp->inp_fport, name,
		    nflag ? 1 : (inp->inp_flags & INP_ANONPORT) ? 0 :
		    inp->inp_lport != inp->inp_fport);
	} else if (inp->inp_vflag & INP_IPV6) {
		inetprint6(&inp->inp_dependladdr.inp6_local,
		    inp->inp_lport, name, numeric);
		if (Lflag)
			return;
		inetprint6(&inp->inp_dependfaddr.inp6_foreign,
		    inp->inp_fport, name,
		    nflag ? 1 : (inp->inp_flags & INP_ANONPORT) ? 0 :
		    inp->inp_lport != inp->inp_fport);
	}
}

static void
sock_addrprint_n(struct xinpcb_n *inp, const char *name)
{
	int numeric;

	if (nflag) {
		numeric = 1;
	} else if (inp->inp_flags & INP_ANONPORT) {
		numeric = 1;
	} else {
		numeric = 0;
	}
	if (inp->inp_vflag & INP_IPV4) {
		inetprint4(&inp->inp_dependladdr.inp46_local.ia46_addr4,
		    inp->inp_lport, name, numeric);
		if (Lflag)
			return;
		inetprint4(&inp->inp_dependfaddr.inp46_foreign.ia46_addr4,
		    inp->inp_fport, name,
		    nflag ? 1 : (inp->inp_flags & INP_ANONPORT) ? 0 :
		    inp->inp_lport != inp->inp_fport);
	} else if (inp->inp_vflag & INP_IPV6) {
		inetprint6(&inp->inp_dependladdr.inp6_local,
		    inp->inp_lport, name, numeric);
		if (Lflag)
			return;
		inetprint6(&inp->inp_dependfaddr.inp6_foreign,
		    inp->inp_fport, name,
		    nflag ? 1 : (inp->inp_flags & INP_ANONPORT) ? 0 :
		    inp->inp_lport != inp->inp_fport);
	}
}

static void
procname_for_pid(pid_t pid, char *buf, size_t len)
{
	struct kinfo_proc kp;
	int mib[4];
	size_t kplen = sizeof(kp);

	buf[0] = '\0';
	if (pid > 0) {
		mib[0] = CTL_KERN;
		mib[1] = KERN_PROC;
		mib[2] = KERN_PROC_PID;
		mib[3] = pid;
		if (sysctl(mib, 4, &kp, &kplen, NULL, 0) != 0 ||
		    kplen < sizeof(kp))
			kp.kp_proc.p_comm[0] = '\0';
		strlcpy(buf, kp.kp_proc.p_comm, len);
	}
	if (buf[0] == '\0')
		strlcpy(buf, "-", len);
}

#define ROUNDUP8(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint64_t) - 1))) : \
	sizeof(uint64_t))

/*
 * Verbose (-v) and flowhash (-A) inet listing from the pcblist_n sysctls:
 * per-socket xinpcb_n + xsocket_n + rcv/snd xsockbuf_n + xsockstat_n
 * (+ xtcpcb_n for TCP) items after the xinpgen header, as produced by
 * the kernel's get_pcblist_n.  usecnt/rtncnt/fltrs have no fields in
 * this kernel's xsocket_n and print as zero.
 */
static int
inet_sockpr_v(int proto, const char *name)
{
	char *buf = NULL, *next, *lim;
	const char *mibvar;
	struct xinpgen *oxig;
	size_t len, item_size;
	int istcp = (proto == IPPROTO_TCP);
	int retval = 0;
	int try = 0;
	u_int count, i;
	static int first = 1;

	mibvar = istcp ? "net.inet.tcp.pcblist_n" : "net.inet.udp.pcblist_n";
	item_size = 0;
	for (;;) {
		len = 0;
		if (sysctlbyname(mibvar, NULL, &len, NULL, 0) < 0) {
			warn("sysctl: %s", mibvar);
			return -1;
		}
		free(buf);
		if ((buf = malloc(len > 0 ? len : 1)) == NULL) {
			warn("malloc %lu bytes", (u_long)len);
			return -1;
		}
		if (sysctlbyname(mibvar, buf, &len, NULL, 0) == 0)
			break;
		if (errno != ENOMEM || ++try >= 5) {
			warn("sysctl: %s", mibvar);
			free(buf);
			return -1;
		}
	}
	if (len <= sizeof(struct xinpgen)) {
		free(buf);
		return 0;
	}
	lim = buf + len;
	oxig = (struct xinpgen *)buf;
	count = oxig->xig_count;
	next = buf + ROUNDUP8(oxig->xig_len);
	for (i = 0; i < count; i++) {
		struct xinpcb_n *xi;
		struct xsocket_n *xso;
		struct xsockbuf_n *xsbrcv, *xsbsnd;
		struct xsockstat_n *xsostats;
		struct xtcpcb_n *xt = NULL;
		const char *vchar;
		char procbuf[64], pname[32];
		pid_t pid;
		size_t adv;

		if (next + sizeof(*xi) > lim)
			break;
		xi = (struct xinpcb_n *)next;
		if (xi->xi_kind != XSO_INPCB)
			break;
		adv = ROUNDUP8(xi->xi_len ? xi->xi_len : sizeof(*xi));
		xso = (struct xsocket_n *)(next + adv);
		adv += ROUNDUP8(xso->xso_len ? xso->xso_len : sizeof(*xso));
		xsbrcv = (struct xsockbuf_n *)(next + adv);
		adv += ROUNDUP8(xsbrcv->xsb_len ? xsbrcv->xsb_len :
		    sizeof(*xsbrcv));
		xsbsnd = (struct xsockbuf_n *)(next + adv);
		adv += ROUNDUP8(xsbsnd->xsb_len ? xsbsnd->xsb_len :
		    sizeof(*xsbsnd));
		xsostats = (struct xsockstat_n *)(next + adv);
		adv += ROUNDUP8(xsostats->xst_len ? xsostats->xst_len :
		    sizeof(*xsostats));
		if (istcp) {
			xt = (struct xtcpcb_n *)(next + adv);
			adv += ROUNDUP8(xt->xt_len ? xt->xt_len :
			    sizeof(*xt));
		}
		item_size = adv;
		next += item_size;
		if (xso->xso_protocol != proto)
			continue;
		if (xi->inp_gencnt > oxig->xig_gen)
			continue;
		if ((af == AF_INET && (xi->inp_vflag & INP_IPV4) == 0) ||
		    (af == AF_INET6 && (xi->inp_vflag & INP_IPV6) == 0))
			continue;
		if (af == AF_UNSPEC && (xi->inp_vflag &
		    (INP_IPV4 | INP_IPV6)) == 0)
			continue;
		if (!aflag && istcp && xt != NULL && xt->t_state <= TCPS_LISTEN)
			continue;
		if (first) {
			printf("Active Internet connections");
			if (aflag)
				printf(" (including servers)");
			putchar('\n');
			if (Aflag) {
				printf("%-16.16s ", "Socket");
				printf("%-9.9s", "Flowhash");
			}
			printf("%-5.5s %-6.6s %-6.6s  ",
			    "Proto", "Recv-Q", "Send-Q");
			if (!lflag && !Aflag)
				printf("%-22.22s %-22.22s ",
				    "Local Address", "Foreign Address");
			else if (Aflag && !lflag)
				printf("%-18.18s %-18.18s ",
				    "Local Address", "Foreign Address");
			else
				printf("%-45.45s %-45.45s ",
				    "Local Address", "Foreign Address");
			printf("%-11.11s", "(state)");
			if (vflag)
				printf("      rxbytes      txbytes  "
				    "rhiwat  shiwat          process:pid    "
				    "state  options           gencnt    "
				    "flags   flags1 usecnt rtncnt fltrs");
			else if (bflag)
				printf("      rxbytes      txbytes");
			printf("\n");
			first = 0;
		}
		if (Aflag) {
			if (istcp)
				printf("%16lx ", (u_long)xi->inp_ppcb);
			else
				printf("%16lx ", (u_long)xso->so_pcb);
			printf("%8x ", xi->inp_flowhash);
		}
		if (xi->inp_vflag & INP_IPV6)
			vchar = (xi->inp_vflag & INP_IPV4) ? "46" : "6 ";
		else
			vchar = (xi->inp_vflag & INP_IPV4) ? "4 " : "  ";
		printf("%-3.3s%-2.2s %6u %6u  ", name, vchar,
		    xsbrcv->sb_cc, xsbsnd->sb_cc);
		sock_addrprint_n(xi, name);
		if (istcp && xt != NULL)
			printf("%-11s", tcp_state(xt->t_state));
		else
			printf("%-11s", "           ");
		if (vflag) {
			pid = xso->so_e_pid ? xso->so_e_pid : xso->so_last_pid;
			procname_for_pid(pid, pname, sizeof(pname));
			snprintf(procbuf, sizeof(procbuf), "%s:%d",
			    pname, (int)pid);
			printf(" %12u %12u %7u %7u %21s %05x %08x "
			    "%016llx %08x %08x %6u %6u %06x",
			    xsbrcv->sb_cc, xsbsnd->sb_cc,
			    xsbrcv->sb_hiwat, xsbsnd->sb_hiwat,
			    procbuf, (unsigned)xso->so_state,
			    (unsigned)xso->so_options,
			    (unsigned long long)xi->inp_gencnt,
			    (unsigned)xi->inp_flags,
			    (unsigned)xi->inp_flags2, 0u, 0u, 0u);
		} else if (bflag) {
			u_int64_t rx = 0, tx = 0;
			size_t tc, ntc = sizeof(xsostats->xst_tc_stats) /
			    sizeof(xsostats->xst_tc_stats[0]);

			for (tc = 0; tc < ntc; tc++) {
				rx += xsostats->xst_tc_stats[tc].rxbytes;
				tx += xsostats->xst_tc_stats[tc].txbytes;
			}
			printf(" %12llu %12llu",
			    (unsigned long long)rx, (unsigned long long)tx);
		}
		putchar('\n');
	}
	free(buf);
	return retval;
}

/*
 * UNIX-domain socket listing from the classic pcblist sysctls
 * (unp_pcblist, fixed-size xunpcb records). Used when the
 * pcblist64 sysctls are absent: the kernel registers those only
 * under !CONFIG_EMBEDDED, so embedded kernels expose just the
 * classic list. Columns match the pcblist64 listing; the
 * compat record has no unp_flags, so flags prints as zero.
 */
static int
unix_sockpr_classic(void)
{
	static const char *const mibvars[2] = {
		"net.local.stream.pcblist",
		"net.local.dgram.pcblist"
	};
	char *buf = NULL, *next, *lim;
	size_t len;
	int t, printed = 0, retval = 0;

	for (t = 0; t < 2; t++) {
		struct xunpcb *xu;
		size_t nrec, r;

		len = 0;
		if (sysctlbyname(mibvars[t], NULL, &len, NULL, 0) < 0) {
			warn("sysctl: %s", mibvars[t]);
			continue;
		}
		free(buf);
		buf = malloc(len);
		if (buf == NULL) {
			warn("malloc %lu bytes", (u_long)len);
			return -1;
		}
		if (sysctlbyname(mibvars[t], buf, &len, NULL, 0) < 0) {
			warn("sysctl: %s", mibvars[t]);
			continue;
		}
		lim = buf + len;
		nrec = 0;
		next = buf + ((struct xunpgen *)buf)->xug_len;
		for (; next + sizeof(*xu) <= lim; ) {
			xu = (struct xunpcb *)next;
			if (xu->xu_len != sizeof(*xu))
				break;
			nrec++;
			next += sizeof(*xu);
		}
		for (next = buf + ((struct xunpgen *)buf)->xug_len, r = 0;
		    r < nrec; r++) {
			struct sockaddr_un *au, *cau;
			const char *type, *path = NULL;
			size_t plen = 0;
			u_int refs;
			u_int32_t p;
			size_t hops;

			xu = (struct xunpcb *)next;
			next += sizeof(*xu);
			if (!printed) {
				printf("Active LOCAL (UNIX) domain sockets\n");
				printf("Address          Type   Recv-Q "
				    "Send-Q            Inode             "
				    "Conn             Refs          Nextref");
				if (vflag)
					printf("      rxbytes      txbytes  "
					    "rhiwat  shiwat          "
					    "process:pid    state  options"
					    "           gencnt    flags   "
					    "flags1 usecnt rtncnt fltrs");
				printf(" Addr\n");
				printed = 1;
			}
			switch (xu->xu_socket.so_type) {
			case SOCK_STREAM:
				type = "stream";
				break;
			case SOCK_DGRAM:
				type = "dgram";
				break;
			case SOCK_SEQPACKET:
				type = "seqpacket";
				break;
			default:
				type = "?";
				break;
			}
			au = &xu->xu_au.xuu_addr;
			cau = &xu->xu_cau.xuu_caddr;
			if (au->sun_len > 1) {
				path = au->sun_path;
				plen = au->sun_len -
				    offsetof(struct sockaddr_un, sun_path);
			} else if (cau->sun_len > 1) {
				path = cau->sun_path;
				plen = cau->sun_len -
				    offsetof(struct sockaddr_un, sun_path);
			}
			if (plen > sizeof(au->sun_path))
				plen = sizeof(au->sun_path);
			refs = 0;
			for (p = xu->xu_unp.unp_refs.lh_first, hops = 0;
			    p != 0 && hops <= nrec; hops++) {
				struct xunpcb *q;
				char *scan;
				int found = 0;

				for (scan = buf +
				    ((struct xunpgen *)buf)->xug_len;
				    scan + sizeof(*q) <= lim; ) {
					q = (struct xunpcb *)scan;
					if (q->xu_len != sizeof(*q))
						break;
					if (q->xu_unpp == p) {
						found = 1;
						break;
					}
					scan += sizeof(*q);
				}
				if (!found)
					break;
				refs++;
				p = q->xu_unp.unp_reflink.le_next;
			}
			printf("%16lx %-6s %6u %6u %16lx %16lx %16u %16lx",
			    (u_long)xu->xu_unpp, type,
			    xu->xu_socket.so_rcv.sb_cc,
			    xu->xu_socket.so_snd.sb_cc,
			    (u_long)xu->xu_unp.unp_ino,
			    (u_long)xu->xu_unp.unp_conn,
			    refs, (u_long)xu->xu_unp.unp_reflink.le_next);
			if (vflag) {
				char procbuf[32];

				snprintf(procbuf, sizeof(procbuf), "-:0");
				printf(" %12u %12u %7u %7u %21s %05x %08x "
				    "%016llx %08x %08x %6u %6u %06x",
				    xu->xu_socket.so_rcv.sb_cc,
				    xu->xu_socket.so_snd.sb_cc,
				    xu->xu_socket.so_rcv.sb_hiwat,
				    xu->xu_socket.so_snd.sb_hiwat,
				    procbuf,
				    (unsigned)xu->xu_socket.so_state,
				    (unsigned)xu->xu_socket.so_options,
				    (unsigned long long)
					xu->xu_unp.unp_gencnt,
				    0u, 0u, 0u, 0u, 0u);
			}
			if (path != NULL)
				printf(" %.*s", (int)plen, path);
			putchar('\n');
		}
	}
	free(buf);
	if (!printed) {
		printf("Active LOCAL (UNIX) domain sockets\n");
		printf("Address          Type   Recv-Q Send-Q            "
		    "Inode             Conn             Refs          "
		    "Nextref");
		if (vflag)
			printf("      rxbytes      txbytes  rhiwat  "
			    "shiwat          process:pid    state  "
			    "options           gencnt    flags   flags1 "
			    "usecnt rtncnt fltrs");
		printf(" Addr\n");
	}
	return retval;
}

/*
 * UNIX-domain socket listing from the pcblist64 sysctls (stream and
 * dgram), xunpcb64 records as produced by unp_pcblist64.
 */
static int
unix_sockpr(void)
{
	static const char *const mibvars[2] = {
		"net.local.stream.pcblist64",
		"net.local.dgram.pcblist64"
	};
	char *buf = NULL, *next, *lim;
	size_t len;
	int t, printed = 0, retval = 0;

	{
		size_t l0 = 0;

		if (sysctlbyname("net.local.stream.pcblist64", NULL, &l0,
		    NULL, 0) < 0)
			return unix_sockpr_classic();
	}
	for (t = 0; t < 2; t++) {
		struct xunpcb64 *xu;
		size_t nrec, r;

		len = 0;
		if (sysctlbyname(mibvars[t], NULL, &len, NULL, 0) < 0) {
			warn("sysctl: %s", mibvars[t]);
			continue;
		}
		free(buf);
		buf = malloc(len);
		if (buf == NULL) {
			warn("malloc %lu bytes", (u_long)len);
			return -1;
		}
		if (sysctlbyname(mibvars[t], buf, &len, NULL, 0) < 0) {
			warn("sysctl: %s", mibvars[t]);
			continue;
		}
		lim = buf + len;
		nrec = 0;
		next = buf + ((struct xinpgen *)buf)->xig_len;
		for (; next + sizeof(*xu) <= lim; ) {
			xu = (struct xunpcb64 *)next;
			if (xu->xu_len < sizeof(*xu))
				break;
			nrec++;
			next += xu->xu_len;
		}
		for (next = buf + ((struct xinpgen *)buf)->xig_len, r = 0;
		    r < nrec; r++) {
			struct sockaddr_un *au, *cau;
			const char *type, *path = NULL;
			size_t plen = 0;
			u_int refs;
			u_int64_t p;
			size_t hops;

			xu = (struct xunpcb64 *)next;
			next += xu->xu_len;
			if (!printed) {
				printf("Active LOCAL (UNIX) domain sockets\n");
				printf("Address          Type   Recv-Q "
				    "Send-Q            Inode             "
				    "Conn             Refs          Nextref");
				if (vflag)
					printf("      rxbytes      txbytes  "
					    "rhiwat  shiwat          "
					    "process:pid    state  options"
					    "           gencnt    flags   "
					    "flags1 usecnt rtncnt fltrs");
				printf(" Addr\n");
				printed = 1;
			}
			switch (xu->xu_socket.so_type) {
			case SOCK_STREAM:
				type = "stream";
				break;
			case SOCK_DGRAM:
				type = "dgram";
				break;
			case SOCK_SEQPACKET:
				type = "seqpacket";
				break;
			default:
				type = "?";
				break;
			}
			au = &xu->xunp_addr;
			cau = &xu->xunp_caddr;
			if (au->sun_len > 1) {
				path = au->sun_path;
				plen = au->sun_len -
				    offsetof(struct sockaddr_un, sun_path);
			} else if (cau->sun_len > 1) {
				path = cau->sun_path;
				plen = cau->sun_len -
				    offsetof(struct sockaddr_un, sun_path);
			}
			if (plen > sizeof(au->sun_path))
				plen = sizeof(au->sun_path);
			refs = 0;
			for (p = xu->xunp_refs, hops = 0;
			    p != 0 && hops <= nrec; hops++) {
				struct xunpcb64 *q;
				char *scan;
				int found = 0;

				for (scan = buf +
				    ((struct xinpgen *)buf)->xig_len;
				    scan + sizeof(*q) <= lim; ) {
					q = (struct xunpcb64 *)scan;
					if (q->xu_len < sizeof(*q))
						break;
					if (q->xu_unpp == p) {
						found = 1;
						break;
					}
					scan += q->xu_len;
				}
				if (!found)
					break;
				refs++;
				p = q->xunp_reflink.le_next;
			}
			printf("%16lx %-6s %6u %6u %16lx %16lx %16u %16lx",
			    (u_long)xu->xu_unpp, type,
			    xu->xu_socket.so_rcv.sb_cc,
			    xu->xu_socket.so_snd.sb_cc,
			    (u_long)xu->xunp_ino, (u_long)xu->xunp_conn,
			    refs, (u_long)xu->xunp_reflink.le_next);
			if (vflag) {
				char procbuf[32];

				snprintf(procbuf, sizeof(procbuf), "-:0");
				printf(" %12u %12u %7u %7u %21s %05x %08x "
				    "%016llx %08x %08x %6u %6u %06x",
				    xu->xu_socket.so_rcv.sb_cc,
				    xu->xu_socket.so_snd.sb_cc,
				    xu->xu_socket.so_rcv.sb_hiwat,
				    xu->xu_socket.so_snd.sb_hiwat,
				    procbuf,
				    (unsigned)xu->xu_socket.so_state,
				    (unsigned)xu->xu_socket.so_options,
				    (unsigned long long)xu->xunp_gencnt,
				    (unsigned)xu->xunp_flags, 0u, 0u, 0u, 0u);
			}
			if (path != NULL)
				printf(" %.*s", (int)plen, path);
			putchar('\n');
		}
	}
	free(buf);
	if (!printed) {
		printf("Active LOCAL (UNIX) domain sockets\n");
		printf("Address          Type   Recv-Q Send-Q            "
		    "Inode             Conn             Refs          "
		    "Nextref");
		if (vflag)
			printf("      rxbytes      txbytes  rhiwat  "
			    "shiwat          process:pid    state  "
			    "options           gencnt    flags   flags1 "
			    "usecnt rtncnt fltrs");
		printf(" Addr\n");
	}
	return retval;
}

static int
inet_sockpr(int proto, const char *name)
{
	char *buf = NULL, *next, *lim;

	if ((vflag || bflag || Aflag) && !Lflag)
		return inet_sockpr_v(proto, name);
	if (!Lflag) {
		/*
		 * pcblist64 is registered only under !CONFIG_EMBEDDED;
		 * embedded kernels expose just pcblist_n, whose listing
		 * above prints the same columns for the plain case.
		 */
		static int have64 = -1;

		if (have64 < 0) {
			size_t l0 = 0;

			have64 = sysctlbyname("net.inet.tcp.pcblist64",
			    NULL, &l0, NULL, 0) == 0;
		}
		if (!have64)
			return inet_sockpr_v(proto, name);
	}
	const char *mibvar;
	struct xinpgen *oxig;
	struct xinpcb64 *inp;
	struct xtcpcb64 *tp = NULL;
	struct xsocket64 *so;
	size_t len;
	int istcp = (proto == IPPROTO_TCP);
	int retval = 0;
	static int first = 1;

	mibvar = istcp ? "net.inet.tcp.pcblist64" : "net.inet.udp.pcblist64";
	len = 0;
	if (sysctlbyname(mibvar, NULL, &len, NULL, 0) < 0) {
		warn("sysctl: %s", mibvar);
		return -1;
	}
	if ((buf = malloc(len)) == NULL) {
		warn("malloc %lu bytes", (u_long)len);
		return -1;
	}
	if (sysctlbyname(mibvar, buf, &len, NULL, 0) < 0) {
		warn("sysctl: %s", mibvar);
		free(buf);
		return -1;
	}
	if (getenv("B89_DEBUG"))
		fprintf(stderr, "dbg %s buflen=%zu\n", mibvar, len);
	if (len <= sizeof(struct xinpgen)) {
		free(buf);
		return -1;
	}
	lim = buf + len;
	oxig = (struct xinpgen *)buf;
	for (next = buf + ROUNDUP64(oxig->xig_len); next < lim; ) {
		if (istcp) {
			tp = (struct xtcpcb64 *)next;
			if (tp->xt_len < sizeof(struct xtcpcb64))
				break;
			inp = &tp->xt_inpcb;
			next += ROUNDUP64(tp->xt_len);
		} else {
			inp = (struct xinpcb64 *)next;
			if (inp->xi_len < sizeof(struct xinpcb64))
				break;
			next += ROUNDUP64(inp->xi_len);
		}
		so = &inp->xi_socket;
		if (getenv("B89_DEBUG"))
			fprintf(stderr, "dbg len=%llu sz=%zu proto=%d vflag=%u gen=%llu xig=%llu lport=%u\n",
			    (unsigned long long)(istcp ? (unsigned long long)tp->xt_len : (unsigned long long)inp->xi_len),
			    istcp ? sizeof(struct xtcpcb64) : sizeof(struct xinpcb64),
			    so->xso_protocol, inp->inp_vflag,
			    (unsigned long long)inp->inp_gencnt,
			    (unsigned long long)oxig->xig_gen, inp->inp_lport);
		if (so->xso_protocol != proto)
			continue;
		if (inp->inp_gencnt > oxig->xig_gen)
			continue;
		if ((af == AF_INET && (inp->inp_vflag & INP_IPV4) == 0) ||
		    (af == AF_INET6 && (inp->inp_vflag & INP_IPV6) == 0))
			continue;
		if (af == AF_UNSPEC && (inp->inp_vflag &
		    (INP_IPV4 | INP_IPV6)) == 0)
			continue;
		if (!aflag && istcp && tp->t_state <= TCPS_LISTEN)
			continue;
		if (Lflag && !so->so_qlimit)
			continue;
		if (first) {
			if (!Lflag) {
				printf("Active Internet connections");
				if (aflag)
					printf(" (including servers)");
			} else
				printf("Current listen queue sizes "
				    "(qlen/incqlen/maxqlen)");
			putchar('\n');
			if (Aflag) {
				printf("%-16.16s ", "Socket");
				printf("%-9.9s", "Flowhash");
			}
			if (Lflag) {
				if (!lflag)
					printf("%-14.14s %-22.22s\n",
					    "Listen", "Local Address");
				else
					printf("%-14.14s %-39.39s\n",
					    "Listen", "Local Address");
			} else {
				printf("%-5.5s %-6.6s %-6.6s  ",
				    "Proto", "Recv-Q", "Send-Q");
				if (!lflag && !Aflag)
					printf("%-22.22s %-22.22s ",
					    "Local Address", "Foreign Address");
				else if (Aflag && !lflag)
					printf("%-18.18s %-18.18s ",
					    "Local Address", "Foreign Address");
				else
					printf("%-45.45s %-45.45s ",
					    "Local Address", "Foreign Address");
				printf("%-11.11s", "(state)");
				printf("\n");
			}
			first = 0;
		}
		if (Aflag) {
			if (istcp)
				printf("%16lx ", (u_long)inp->inp_ppcb);
			else
				printf("%16lx ", (u_long)so->so_pcb);
			printf("%8x ", inp->inp_flow);
		}
		if (Lflag) {
			char lb[15];

			snprintf(lb, sizeof(lb), "%d/%d/%d", so->so_qlen,
			    so->so_incqlen, so->so_qlimit);
			printf("%-14.14s ", lb);
		} else {
			const char *vchar;

			if (inp->inp_vflag & INP_IPV6)
				vchar = (inp->inp_vflag & INP_IPV4) ?
				    "46" : "6 ";
			else
				vchar = (inp->inp_vflag & INP_IPV4) ?
				    "4 " : "  ";
			printf("%-3.3s%-2.2s %6u %6u  ", name, vchar,
			    so->so_rcv.sb_cc, so->so_snd.sb_cc);
		}
		sock_addrprint(inp, name);
		if (istcp && !Lflag)
			printf("%-11s", tcp_state(tp->t_state));
		if (!istcp)
			printf("%-11s", "           ");
		putchar('\n');
	}
	free(buf);
	return retval;
}

static int
sock_display(void)
{
	int ret = 0;

	if (proto_name != NULL) {
		if (strcmp(proto_name, "tcp") == 0)
			return inet_sockpr(IPPROTO_TCP, "tcp") < 0 ? 1 : 0;
		if (strcmp(proto_name, "udp") == 0)
			return inet_sockpr(IPPROTO_UDP, "udp") < 0 ? 1 : 0;
		if (strcmp(proto_name, "ip") == 0 ||
		    strcmp(proto_name, "icmp") == 0 ||
		    strcmp(proto_name, "igmp") == 0 ||
		    strcmp(proto_name, "ipsec") == 0)
			return 0;
		warnx("%s: unknown or uninstrumented protocol", proto_name);
		return 1;
	}
	if (uflag) {
		if (Lflag)
			return 0;
		return unix_sockpr() < 0 ? 1 : 0;
	}
	if (af == AF_UNSPEC || af == AF_INET || af == AF_INET6) {
		if (inet_sockpr(IPPROTO_TCP, "tcp") < 0)
			ret = 1;
		if (inet_sockpr(IPPROTO_UDP, "udp") < 0)
			ret = 1;
	}
	/* The host's -L reports internet listen queues only. */
	if ((af == AF_UNIX || af == AF_UNSPEC) && !Lflag) {
		if (unix_sockpr() < 0)
			ret = 1;
	}
	return ret;
}

/*
 * Mbuf statistics (-m).  Data comes from the public kern.ipc sysctls
 * (mbstat, mb_stat, njclbytes); the report follows Apple's netstat(1)
 * mbuf.c display, pinned by tools/tests/B91-netstat-probe.sh.
 */
struct mbtype {
	int mt_type;
	const char *mt_name;
};

static const struct mbtype mbtypes[] = {
	{ MT_DATA, "data" },
	{ MT_OOBDATA, "oob data" },
	{ MT_CONTROL, "ancillary data" },
	{ MT_HEADER, "packet headers" },
	{ MT_SOCKET, "socket structures" },
	{ MT_PCB, "protocol control blocks" },
	{ MT_RTABLE, "routing table entries" },
	{ MT_HTABLE, "IMP host table entries" },
	{ MT_ATABLE, "address resolution tables" },
	{ MT_FTABLE, "fragment reassembly queue headers" },
	{ MT_SONAME, "socket names and addresses" },
	{ MT_SOOPTS, "socket options" },
	{ MT_RIGHTS, "access rights" },
	{ MT_IFADDR, "interface addresses" },
	{ MT_TAG, "packet tags" },
	{ 0, NULL }
};

#define MBPR_TYPES	(sizeof(((struct mbstat *)0)->m_mtypes) / sizeof(u_short))

static const char *
mbpr_state(int state)
{
	switch (state) {
	case MCS_DISABLED:
		return "dis";
	case MCS_ONLINE:
		return "on";
	case MCS_PURGING:
		return "purge";
	case MCS_OFFLINE:
		return "off";
	default:
		return "?";
	}
}

static const char *
mbpr_mem(uint32_t bytes)
{
	static char buf[33];
	double mem = bytes;

	if (mem < 1024)
		snprintf(buf, sizeof(buf), "%d", (int)mem);
	else if ((mem /= 1024) < 1024)
		snprintf(buf, sizeof(buf), "%.1f KB", mem);
	else
		snprintf(buf, sizeof(buf), "%.1f MB", mem / 1024);
	return buf;
}

/*
 * Mbuf tag statistics (-mmm), after Apple's mbpr_tag_stats.  The struct
 * is private to the kernel headers; its layout and the type-name list
 * come from Apple's XNU bsd/sys/mbuf.h.
 */
struct b91_m_tag_stats {
	uint32_t mts_id;
	uint16_t mts_type;
	uint16_t mts_len;
	uint64_t mts_alloc_count;
	uint64_t mts_alloc_failed;
	uint64_t mts_free_count;
};

static const char *const tag_type_names[] = {
	"other", "dummynet", "ipfilt", "encap", "inet6", "ipsec",
	"cfil_udp", "pf_reass", "aqm", "drvaux"
};

static void
mbpr_tag_stats(void)
{
	struct b91_m_tag_stats *stats;
	size_t len = 0, count;
	unsigned int i;

	if (sysctlbyname("kern.ipc.mb_tag_stats", NULL, &len, NULL, 0) != 0)
		return;
	count = len / sizeof(*stats);
	if (count == 0)
		return;
	if ((stats = calloc(count, sizeof(*stats))) == NULL)
		return;
	if (sysctlbyname("kern.ipc.mb_tag_stats", stats, &len, NULL, 0)
	    != 0) {
		free(stats);
		return;
	}
	printf("\nmbuf tags:\n");
	printf("%12s %12s %12s %12s %12s\n",
	    "type", "len", "alloc", "failed", "free");
	printf("%16.16s %12.12s %12.12s %12.12s %12.12s\n",
	    "--------------------", "--------------------",
	    "--------------------", "--------------------",
	    "--------------------");
	for (i = 0; i < count; i++) {
		char str[20];

		if (i < sizeof(tag_type_names) /
		    sizeof(tag_type_names[0]))
			snprintf(str, sizeof(str), "%s (%u)",
			    tag_type_names[i], i);
		else
			snprintf(str, sizeof(str), "%u (%u)", i, i);
		printf("%16.16s %12u %12llu %12llu %12llu\n", str,
		    stats[i].mts_len,
		    (unsigned long long)stats[i].mts_alloc_count,
		    (unsigned long long)stats[i].mts_alloc_failed,
		    (unsigned long long)stats[i].mts_free_count);
	}
	free(stats);
}

static int
mbpr(void)
{
	struct mbstat mbstat;
	mb_stat_t *mb_stat = NULL;
	mb_class_stat_t *cp;
	const struct mbtype *mp;
	unsigned int njclbytes = 0;
	unsigned long totmem = 0, totfree = 0, totmbufs, totused, totreturned = 0;
	double totpct;
	uint32_t m_msize, m_mbufs = 0, m_clfree = 0, m_bigclfree = 0;
	uint32_t m_mbufclfree = 0, m_mbufbigclfree = 0;
	uint32_t m_16kclusters = 0, m_16kclfree = 0, m_mbuf16kclfree = 0;
	char seen[MBPR_TYPES];
	size_t len, mbs_stride;
	void *raw;
	int i;

	memset(&mbstat, 0, sizeof(mbstat));
	memset(seen, 0, sizeof(seen));
	/*
	 * The kernel may return a mbstat larger than this header knows
	 * (later fields are appended); read its size first and keep the
	 * prefix we understand.
	 */
	len = 0;
	if (sysctlbyname("kern.ipc.mbstat", NULL, &len, NULL, 0) < 0) {
		warn("sysctl: kern.ipc.mbstat");
		return -1;
	}
	if ((raw = calloc(1, len)) == NULL) {
		fprintf(stderr, "Error allocating %lu bytes for sysctl data\n",
		    (u_long)len);
		return -1;
	}
	if (sysctlbyname("kern.ipc.mbstat", raw, &len, NULL, 0) < 0) {
		warn("sysctl: kern.ipc.mbstat");
		free(raw);
		return -1;
	}
	memcpy(&mbstat, raw, MIN(len, sizeof(mbstat)));
	free(raw);
	len = 0;
	if (sysctlbyname("kern.ipc.mb_stat", NULL, &len, NULL, 0) < 0) {
		fprintf(stderr, "Error retrieving length for kern.ipc.mb_stat\n");
		return -1;
	}
	if ((mb_stat = calloc(1, len)) == NULL) {
		fprintf(stderr, "Error allocating %lu bytes for sysctl data\n",
		    (u_long)len);
		return -1;
	}
	if (sysctlbyname("kern.ipc.mb_stat", mb_stat, &len, NULL, 0) < 0) {
		fprintf(stderr, "Error %d getting kern.ipc.mb_stat\n", errno);
		free(mb_stat);
		return -1;
	}
	if (mb_stat->mbs_cnt == 0) {
		fprintf(stderr, "Invalid mbuf class count (%d)\n",
		    mb_stat->mbs_cnt);
		free(mb_stat);
		return -1;
	}
	/*
	 * mb_class_stat has grown over time; the class array stride is
	 * whatever the kernel's sysctl length says.  The fields read here
	 * keep their offsets across those versions.
	 */
	mbs_stride = (len - offsetof(mb_stat_t, mbs_class)) / mb_stat->mbs_cnt;
	if (mbs_stride < offsetof(mb_class_stat_t, mbcl_mc_cached) +
	    sizeof(((mb_class_stat_t *)0)->mbcl_mc_cached)) {
		fprintf(stderr, "Invalid mbuf class size (%lu)\n",
		    (u_long)mbs_stride);
		free(mb_stat);
		return -1;
	}
	if (mflag > 3) {
		len = 0;
		if (sysctlbyname("kern.ipc.mleak_table", NULL, &len, NULL,
		    0) < 0)
			fprintf(stderr, "mbuf leak detection is not "
			    "enabled in the kernel.\n");
		else
			fprintf(stderr, "netstat: mbuf leak detection "
			    "table is not implemented\n");
	}
	len = sizeof(njclbytes);
	if (sysctlbyname("kern.ipc.njclbytes", &njclbytes, &len, NULL, 0) < 0)
		njclbytes = 0;

	m_msize = mbstat.m_msize;
	for (i = 0; i < (int)mb_stat->mbs_cnt; i++) {
		cp = (mb_class_stat_t *)(void *)((char *)mb_stat->mbs_class +
		    i * mbs_stride);
		if (cp->mbcl_size == m_msize)
			m_mbufs = cp->mbcl_active;
		else if (cp->mbcl_size == mbstat.m_mclbytes)
			m_clfree = cp->mbcl_total - cp->mbcl_active;
		else if (cp->mbcl_size == mbstat.m_bigmclbytes)
			m_bigclfree = cp->mbcl_total - cp->mbcl_active;
		else if (cp->mbcl_size == njclbytes) {
			m_16kclfree = cp->mbcl_total - cp->mbcl_active;
			m_16kclusters = cp->mbcl_total;
		} else if (cp->mbcl_size == (m_msize + mbstat.m_mclbytes))
			m_mbufclfree = cp->mbcl_total - cp->mbcl_active;
		else if (cp->mbcl_size == (m_msize + mbstat.m_bigmclbytes))
			m_mbufbigclfree = cp->mbcl_total - cp->mbcl_active;
		else if (cp->mbcl_size == (m_msize + njclbytes))
			m_mbuf16kclfree = cp->mbcl_total - cp->mbcl_active;
	}
	m_clfree += m_mbufclfree;
	m_bigclfree += m_mbufbigclfree;
	m_16kclfree += m_mbuf16kclfree;

	cp = (mb_class_stat_t *)(void *)mb_stat->mbs_class;
	for (i = 0; i < (int)mb_stat->mbs_cnt; i++, cp = (mb_class_stat_t *)
	    (void *)((char *)cp + mbs_stride)) {
		uint32_t mem = cp->mbcl_ctotal * cp->mbcl_size;

		totmem += mem;
		totreturned += cp->mbcl_release_cnt;
		totfree += (cp->mbcl_mc_cached + cp->mbcl_infree) *
		    cp->mbcl_size;
		if (mflag > 1) {
			if (i == 0)
				printf("class        buf   active   "
				    "ctotal    total cache   cached uncached"
				    "    memory\nname        size     bufs"
				    "     bufs     bufs state     bufs"
				    "     bufs     usage\n---------- "
				    "----- -------- -------- -------- "
				    "----- -------- -------- ---------\n");
			printf("%-10s %5u %8u %8u %8u %5s %8u %8u %9s\n",
			    cp->mbcl_cname, cp->mbcl_size,
			    cp->mbcl_active, cp->mbcl_ctotal,
			    cp->mbcl_total, mbpr_state(cp->mbcl_mc_state),
			    cp->mbcl_mc_cached, cp->mbcl_infree,
			    mbpr_mem(mem));
		}
	}

	cp = (mb_class_stat_t *)(void *)mb_stat->mbs_class;
	for (i = 0; i < (int)mb_stat->mbs_cnt; i++, cp = (mb_class_stat_t *)
	    (void *)((char *)cp + mbs_stride)) {
		if (mflag > 2) {
			if (i == 0)
				printf("\nclass        waiter   notify"
				    "    purge   wretry  nwretry  failure\n"
				    "name          count    count    count"
				    "    count    count    count\n"
				    "---------- -------- -------- --------"
				    " -------- -------- --------\n");
			printf("%-10s %8u %8llu %8llu %8u %8u %8llu\n",
			    cp->mbcl_cname, cp->mbcl_mc_waiter_cnt,
			    (unsigned long long)cp->mbcl_notified,
			    (unsigned long long)cp->mbcl_purge_cnt,
			    cp->mbcl_mc_wretry_cnt, cp->mbcl_mc_nwretry_cnt,
			    (unsigned long long)cp->mbcl_fail_cnt);
		}
	}
	if (mflag > 1)
		putchar('\n');

	totmbufs = 0;
	for (mp = mbtypes; mp->mt_name; mp++)
		totmbufs += mbstat.m_mtypes[mp->mt_type];
	if (totmbufs > m_mbufs)
		totmbufs = m_mbufs;
	printf("%lu/%u mbufs in use:\n", totmbufs, m_mbufs);
	for (mp = mbtypes; mp->mt_name; mp++)
		if (mbstat.m_mtypes[mp->mt_type]) {
			seen[mp->mt_type] = 1;
			printf("\t%u mbufs allocated to %s\n",
			    mbstat.m_mtypes[mp->mt_type], mp->mt_name);
		}
	seen[MT_FREE] = 1;
	for (i = 0; i < (int)MBPR_TYPES; i++)
		if (!seen[i] && mbstat.m_mtypes[i])
			printf("\t%u mbufs allocated to <mbuf type %d>\n",
			    mbstat.m_mtypes[i], i);
	if (m_mbufs > totmbufs)
		printf("\t%lu mbufs allocated to caches\n", m_mbufs - totmbufs);
	printf("%u/%u mbuf 2KB clusters in use\n",
	    (unsigned int)(mbstat.m_clusters - m_clfree),
	    (unsigned int)mbstat.m_clusters);
	printf("%u/%u mbuf 4KB clusters in use\n",
	    (unsigned int)(mbstat.m_bigclusters - m_bigclfree),
	    (unsigned int)mbstat.m_bigclusters);
	printf("%u/%u mbuf %uKB clusters in use\n",
	    m_16kclusters - m_16kclfree, m_16kclusters, njclbytes / 1024);

	totused = totmem - totfree;
	if (totmem == 0)
		totpct = 0;
	else if (totused < (ULONG_MAX / 100))
		totpct = (totused * 100) / (double)totmem;
	else {
		unsigned long totmem1 = totmem / 100;
		unsigned long totused1 = totused / 100;

		totpct = (totused1 * 100) / (double)totmem1;
	}
	printf("%lu KB allocated to network (%.1f%% in use)\n",
	    totmem / 1024, totpct);
	if (totreturned > 0)
		printf("%lu KB returned to the system\n", totreturned / 1024);

	if (mbstat.m_drops > 0)
		printf("%u requests for memory denied\n", mbstat.m_drops);
	if (mbstat.m_wait > 0)
		printf("%u requests for memory delayed\n", mbstat.m_wait);
	if (mbstat.m_drain > 0)
		printf("%u calls to drain routines\n", mbstat.m_drain);

	if (mflag > 2)
		mbpr_tag_stats();

	free(mb_stat);
	return 0;
}

static void
usage(void)
{
	fprintf(stderr, "Usage:\tnetstat [-AaLlnW] [-f address_family | -p protocol]\n");
	fprintf(stderr, "\tnetstat [-gilns] [-f address_family]\n");
	fprintf(stderr, "\tnetstat -i | -I interface [-w wait] [-abdgRtS]\n");
	fprintf(stderr, "\tnetstat -s [-s] [-f address_family | -p protocol] [-w wait]\n");
	fprintf(stderr, "\tnetstat -i | -I interface -s [-f address_family | -p protocol]\n");
	fprintf(stderr, "\tnetstat -m [-m]\n");
	fprintf(stderr, "\tnetstat -r [-Aaln] [-f address_family]\n");
	fprintf(stderr, "\tnetstat -rs [-s]\n");
	fprintf(stderr, "\n");
	exit(1);
}

static int
family(const char *name)
{
	if (strcmp(name, "inet") == 0)
		return AF_INET;
	if (strcmp(name, "inet6") == 0)
		return AF_INET6;
	if (strcmp(name, "unix") == 0)
		return AF_UNIX;
	if (strcmp(name, "ipx") == 0)
		return AF_IPX;
	if (strcmp(name, "pfkey") == 0)
		return PF_KEY;
	return -1;
}

int
main(int argc, char *argv[])
{
	int ch, fam;

	while ((ch = getopt(argc, argv,
	    "Aabdf:gI:ilLmnp:qRrsStuvw:Wxz")) != -1) {
		switch (ch) {
		case 'A':
			Aflag = 1;
			break;
		case 'a':
			aflag = 1;
			break;
		case 'f':
			fam = family(optarg);
			if (fam < 0) {
				fprintf(stderr, "netstat: %s: unknown address family\n",
				    optarg);
				exit(1);
			}
			af = fam;
			break;
		case 'b':
			bflag = 1;
			break;
		case 'd':
			dflag = 1;
			break;
		case 'i':
			iflag = 1;
			break;
		case 'I':
			iflag = 1;
			ifname = optarg;
			break;
		case 'l':
			lflag++;
			break;
		case 'L':
			Lflag++;
			break;
		case 'm':
			mflag++;
			break;
		case 'n':
			nflag = 1;
			break;
		case 'p':
			proto_name = optarg;
			break;
		case 'r':
			rflag = 1;
			break;
		case 's':
			sflag++;
			break;
		case 't':
			tflag = 1;
			break;
		case 'W':
			Wflag = 1;
			break;
		case 'w':
			interval = atoi(optarg);
			iflag = 1;
			break;
		case 'g':
			gflag = 1;
			break;
		case 'q':
			qflag = 1;
			break;
		case 'R':
			Rflag = 1;
			break;
		case 'S':
			Sflag = 1;
			break;
		case 'u':
			uflag = 1;
			break;
		case 'v':
			vflag = 1;
			break;
		case 'x':
			xflag = 1;
			Rflag = 1;
			break;
		case 'z':
			zflag = 1;
			break;
		default:
			usage();
		}
	}
	if (qflag) {
		if (ifname == NULL)
			fprintf(stderr,
			    "Queue statistics option requires interface name\n");
		else if (if_nametoindex(ifname) == 0)
			fprintf(stderr, "Invalid interface name\n");
		else
			printf("Queue statistics are not available on %s\n",
			    ifname);
		return 0;
	}
	if (Sflag && ifname == NULL) {
		fprintf(stderr,
		    "additional link status option requires interface name\n");
		return 0;
	}
	if (mflag) {
		mbpr();
		return 0;
	}
	if (interval > 0 && iflag) {
		const struct protox *tp;

		if (!sflag || proto_name == NULL)
			return intpr_interval();
		for (tp = protox; tp->name != NULL; tp++)
			if (strcmp(tp->name, proto_name) == 0)
				break;
		if (tp->name == NULL) {
			warnx("%s: unknown or uninstrumented protocol",
			    proto_name);
			return 1;
		}
		for (;;) {
			stats_display();
			fflush(stdout);
			sleep((unsigned int)interval);
		}
	}
	if (rflag) {
		if (sflag)
			return stats_display();
		return routepr() < 0 ? 1 : 0;
	}
	if (Sflag)
		return link_status_dump() < 0 ? 1 : 0;
	if (gflag)
		return mcast_dump() < 0 ? 1 : 0;
	if (sflag && iflag && proto_name == NULL)
		return intpr_s() < 0 ? 1 : 0;
	if (sflag)
		return stats_display();
	if (iflag)
		return intpr() < 0 ? 1 : 0;
	return sock_display();
}
