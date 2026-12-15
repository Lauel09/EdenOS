/* SPDX-License-Identifier: MPL-2.0
 *
 * netstat -- routing table and interface reports in Apple's netstat(1)
 * display format.
 *
 * Format reference: Apple network_cmds netstat.tproj (route.c, if.c),
 * studied as published APSL-2.0 source; every byte of the output is pinned
 * by host probes (tools/tests/B78-probe.sh, B81-probe.sh) against the macOS
 * netstat binary. Routing data comes from the public NET_RT_DUMP2 sysctl
 * (rt_msghdr2), interface data from NET_RT_IFLIST2 (if_msghdr2, ifa_msghdr,
 * ifma_msghdr2).
 */
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/time.h>

#include <net/ethernet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_types.h>
#include <net/route.h>

#include <netinet/in.h>

#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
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

#define ROUNDUP(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))

#define C(x)	((x) & 0xff)

static int aflag, bflag, dflag, iflag, nflag, rflag, tflag, Wflag;
static int af = AF_UNSPEC;
static const char *ifname;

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

	if (ifname != NULL)
		ifindex = if_nametoindex(ifname);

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
	    "Aabdf:ghI:ilmMnp:qRrsStuvw:Wxz")) != -1) {
		switch (ch) {
		case 'A':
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
		case 'n':
			nflag = 1;
			break;
		case 'p':
			/* only meaningful for socket modes, which are not implemented */
			break;
		case 'r':
			rflag = 1;
			break;
		case 't':
			tflag = 1;
			break;
		case 'W':
			Wflag = 1;
			break;
		case 'g':
		case 'l':
		case 'm':
		case 'M':
		case 'q':
		case 'R':
		case 's':
		case 'S':
		case 'u':
		case 'v':
		case 'w':
		case 'x':
		case 'z':
			fprintf(stderr, "netstat: -%c is not implemented\n", ch);
			exit(1);
		default:
			usage();
		}
	}
	if (iflag)
		return intpr() < 0 ? 1 : 0;
	if (rflag)
		return routepr() < 0 ? 1 : 0;
	fprintf(stderr, "netstat: socket listing is not implemented\n");
	return 1;
}
