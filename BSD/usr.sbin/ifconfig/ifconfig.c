/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * ifconfig -- interface report in Apple's ifconfig(8) display format.
 * Clean-room implementation from public ioctl(2)/getifaddrs(3) data.
 * Apple: network_cmds/ifconfig.tproj (format reference); host probe macOS 26.
 */
#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_media.h>
#include <net/if_types.h>
#include <net/route.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>
#include <regex.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

/* Pseudo address family: "link", "ether", "lladdr" print no address lines. */
#define F_LINK (-1)

static int Lflag;	/* -L: print IPv6 address lifetimes */
static int xflag;	/* -X: filter interface names by pattern */
static regex_t if_reg;

struct bit {
	unsigned int mask;
	const char *name;
};

/* Order matches Apple's ifconfig(8) tables. */
static const struct bit iff_bits[] = {
	{ IFF_UP, "UP" },
	{ IFF_BROADCAST, "BROADCAST" },
	{ IFF_DEBUG, "DEBUG" },
	{ IFF_LOOPBACK, "LOOPBACK" },
	{ IFF_POINTOPOINT, "POINTOPOINT" },
	{ 0x20, "SMART" },
	{ IFF_RUNNING, "RUNNING" },
	{ IFF_NOARP, "NOARP" },
	{ IFF_PROMISC, "PROMISC" },
	{ IFF_ALLMULTI, "ALLMULTI" },
	{ IFF_OACTIVE, "OACTIVE" },
	{ IFF_SIMPLEX, "SIMPLEX" },
	{ IFF_LINK0, "LINK0" },
	{ IFF_LINK1, "LINK1" },
	{ IFF_LINK2, "LINK2" },
	{ IFF_MULTICAST, "MULTICAST" },
	{ 0, NULL }
};

static const struct bit ifcap_bits[] = {
	{ IFCAP_RXCSUM, "RXCSUM" },
	{ IFCAP_TXCSUM, "TXCSUM" },
	{ IFCAP_VLAN_MTU, "VLAN_MTU" },
	{ IFCAP_VLAN_HWTAGGING, "VLAN_HWTAGGING" },
	{ IFCAP_JUMBO_MTU, "JUMBO_MTU" },
	{ IFCAP_TSO4, "TSO4" },
	{ IFCAP_TSO6, "TSO6" },
	{ IFCAP_LRO, "LRO" },
	{ IFCAP_AV, "AV" },
	{ IFCAP_TXSTATUS, "TXSTATUS" },
	{ IFCAP_SKYWALK, "CHANNEL_IO" },
	{ IFCAP_HW_TIMESTAMP, "HW_TIMESTAMP" },
	{ IFCAP_SW_TIMESTAMP, "SW_TIMESTAMP" },
	{ IFCAP_CSUM_PARTIAL, "PARTIAL_CSUM" },
	{ IFCAP_CSUM_ZERO_INVERT, "ZEROINVERT_CSUM" },
	{ 0, NULL }
};

static const struct bit nd6_bits[] = {
	{ ND6_IFF_PERFORMNUD, "PERFORMNUD" },
	{ 0x2, "ACCEPT_RTADV" },
	{ 0x4, "PREFER_SOURCE" },
	{ 0x8, "IFDISABLED" },
	{ 0x10, "DONT_SET_IFROUTE" },
	{ ND6_IFF_PROXY_PREFIXES, "PROXY_PREFIXES" },
	{ ND6_IFF_IGNORE_NA, "IGNORE_NA" },
	{ 0x80, "INSECURE" },
	{ ND6_IFF_REPLICATED, "REPLICATED" },
	{ ND6_IFF_DAD, "DAD" },
	{ 0, NULL }
};

static const struct bit in6_bits[] = {
	{ IN6_IFF_ANYCAST, "anycast" },
	{ IN6_IFF_TENTATIVE, "tentative" },
	{ IN6_IFF_OPTIMISTIC, "optimistic" },
	{ IN6_IFF_DUPLICATED, "duplicated" },
	{ IN6_IFF_DETACHED, "detached" },
	{ IN6_IFF_DEPRECATED, "deprecated" },
	{ IN6_IFF_AUTOCONF, "autoconf" },
	{ IN6_IFF_TEMPORARY, "temporary" },
	{ IN6_IFF_DYNAMIC, "dynamic" },
	{ IN6_IFF_SECURED, "secured" },
	{ 0, NULL }
};

/* Bit names follow the running kernel's own headers (net/if.h IFEF_/IFXF_);
 * a newer macOS ifconfig may name the same bit differently. */
static const struct bit ifef_bits[] = {
	{ IFEF_AUTOCONFIGURING, "AUTOCONFIGURING" },
	{ IFEF_ENQUEUE_MULTI, "ENQUEUE_MULTI" },
	{ IFEF_DELAY_START, "DELAY_START" },
	{ IFEF_PROBE_CONNECTIVITY, "PROBE_CONNECTIVITY" },
	{ IFEF_ADV_REPORT, "ADV_REPORT" },
	{ IFEF_IPV6_DISABLED, "IPV6_DISABLED" },
	{ IFEF_ACCEPT_RTADV, "ACCEPT_RTADV" },
	{ IFEF_TXSTART, "TXSTART" },
	{ IFEF_RXPOLL, "RXPOLL" },
	{ IFEF_VLAN, "VLAN" },
	{ IFEF_BOND, "BOND" },
	{ IFEF_ARPLL, "ARPLL" },
	{ IFEF_CLAT46, "CLAT46" },
	{ IFEF_NOAUTOIPV6LL, "NOAUTOIPV6LL" },
	{ IFEF_EXPENSIVE, "EXPENSIVE" },
	{ IFEF_IPV4_ROUTER, "IPV4_ROUTER" },
	{ IFEF_CLONE, "CLONE" },
	{ IFEF_LOCALNET_PRIVATE, "LOCALNET_PRIVATE" },
	{ IFEF_IPV6_ND6ALT, "ND6ALT" },
	{ IFEF_RESTRICTED_RECV, "RESTRICTED_RECV" },
	{ IFEF_AWDL, "AWDL" },
	{ IFEF_NOACKPRI, "NOACKPRI" },
	{ IFEF_AWDL_RESTRICTED, "AWDL_RESTRICTED" },
	{ IFEF_2KCL, "CL2K" },
	{ IFEF_SKYWALK_NATIVE, "SKYWALK_NATIVE" },
	{ IFEF_3CA, "3CA" },
	{ IFEF_SENDLIST, "SENDLIST" },
	{ IFEF_DIRECTLINK, "DIRECTLINK" },
	{ IFEF_QOSMARKING_ENABLED, "FASTLN_ON" },
	{ IFEF_UPDOWNCHANGE, "UPDOWNCHANGE" },
	{ 0, NULL }
};

/* IFXF_* masks are XNU_KERNEL_PRIVATE in net/if.h, so the values are
 * repeated here (Kernel/xnu/bsd/net/if_private.h). */
static const struct bit ifxf_bits[] = {
	{ 0x00000001, "WAKE_ON_MAGIC_PACKET" },
	{ 0x00000002, "TIMESTAMP_ENABLED" },
	{ 0x00000004, "NOAUTONX" },
	{ 0x00000008, "LEGACY" },
	{ 0x00000010, "LOW_INTERNET_UL" },
	{ 0x00000020, "LOW_INTERNET_DL" },
	{ 0x00000040, "ALLOC_KPI" },
	{ 0x00000080, "LOW_POWER" },
	{ 0x00000100, "MPK_LOG" },
	{ 0x00000200, "CONSTRAINED" },
	{ 0x00000400, "LOW_LATENCY" },
	{ 0x00000800, "MARKWKPKT" },
	{ 0x00001000, "FPD" },
	{ 0x00002000, "NOSHAPING" },
	{ 0x00004000, "MANAGEMENT" },
	{ 0x00008000, "ULTRA_CONSTRAINED" },
	{ 0x00010000, "IS_VPN" },
	{ 0x00020000, "DELAYWAKEPKTEVENT" },
	{ 0x00040000, "DISABLE_INPUT" },
	{ 0x00080000, "CONGESTED_LINK" },
	{ 0x00100000, "COMPANIONLINK" },
	{ 0x00200000, "RXFLOWSTEERING" },
	{ 0x00800000, "LINK_HEURISTICS" },
	{ 0x01000000, "LHOF" },
	{ 0x02000000, "POINTOPOINT_MDNS" },
	{ 0x04000000, "INBAND_WAKE_PKT" },
	{ 0x08000000, "LOW_POWER_WAKE" },
	{ 0, NULL }
};

/* Apple: network_cmds ifconfig.tproj IFHWASSISTBITS (format reference);
 * masks are the IFNET_* hwassist bits, pinned by the host probe. */
static const struct bit ifhwassist_bits[] = {
	{ 0x00000001, "CSUM_IP" },
	{ 0x00000002, "CSUM_TCP" },
	{ 0x00000004, "CSUM_UDP" },
	{ 0x00000008, "CSUM_IP_FRAGS" },
	{ 0x00000010, "CSUM_FRAGMENT" },
	{ 0x00000020, "CSUM_TCPIPV6" },
	{ 0x00000040, "CSUM_UDPIPV6" },
	{ 0x00000080, "CSUM_FRAGMENT_IPV6" },
	{ 0x00001000, "CSUM_PARTIAL" },
	{ 0x00002000, "CSUM_ZERO_INVERT" },
	{ 0x00010000, "VLAN_TAGGING" },
	{ 0x00020000, "VLAN_MTU" },
	{ 0x00100000, "MULTIPAGES" },
	{ 0x00200000, "TSO_V4" },
	{ 0x00400000, "TSO_V6" },
	{ 0x00800000, "TXSTATUS" },
	{ 0x01000000, "HW_TIMESTAMP" },
	{ 0x02000000, "SW_TIMESTAMP" },
	{ 0x10000000, "LRO" },
	{ 0x20000000, "RX_CSUM" },
	{ 0, NULL }
};

static void
usage(void)
{
	fprintf(stderr,
	    "usage: ifconfig [-C] [-L] interface address_family [address [dest_address]]\n"
	    "                [parameters]\n"
	    "       ifconfig interface create\n"
	    "       ifconfig -a [-C] [-L] [-d] [-m] [-u] [-v] [address_family]\n"
	    "       ifconfig -l [-d] [-u] [address_family]\n"
	    "       ifconfig [-C] [-L] [-d] [-m] [-u] [-v]\n"
	    "       ifconfig -X pattern [-C] [-L] [-a] [-d] [-d] [-m] [-u] [-v] [address_family]\n");
	exit(1);
}

static int
parse_family(const char *s)
{
	if (strcmp(s, "inet") == 0)
		return AF_INET;
	if (strcmp(s, "inet6") == 0)
		return AF_INET6;
	if (strcmp(s, "link") == 0 || strcmp(s, "ether") == 0 ||
	    strcmp(s, "lladdr") == 0)
		return F_LINK;
	return 0;
}

static int
name_matches(const char *name)
{
	return !xflag || regexec(&if_reg, name, 0, NULL, 0) == 0;
}

static void
list_cloners(void)
{
	struct if_clonereq ifcr;
	char *buf, *cp;
	int s, i;

	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s == -1)
		err(1, "socket(AF_INET,SOCK_DGRAM)");
	memset(&ifcr, 0, sizeof(ifcr));
	if (ioctl(s, SIOCIFGCLONERS, &ifcr) < 0)
		err(1, "SIOCIFGCLONERS for count");
	buf = malloc(ifcr.ifcr_total * IFNAMSIZ);
	if (buf == NULL)
		err(1, "unable to allocate cloner name buffer");
	ifcr.ifcr_count = ifcr.ifcr_total;
	ifcr.ifcr_buffer = buf;
	if (ioctl(s, SIOCIFGCLONERS, &ifcr) < 0)
		err(1, "SIOCIFGCLONERS for names");
	if (ifcr.ifcr_count > ifcr.ifcr_total)
		ifcr.ifcr_count = ifcr.ifcr_total;
	for (cp = buf, i = 0; i < ifcr.ifcr_count; i++, cp += IFNAMSIZ) {
		if (i > 0)
			putchar(' ');
		printf("%s", cp);
	}
	putchar('\n');
	free(buf);
	close(s);
}

static void
print_bits(const char *label, unsigned int v, const struct bit *t)
{
	size_t i;
	int first = 1;

	printf("%s=%x<", label, v);
	for (i = 0; t[i].name; i++) {
		if (v & t[i].mask) {
			printf("%s%s", first ? "" : ",", t[i].name);
			first = 0;
		}
	}
	printf(">");
}

static void
print_names(const struct bit *t, unsigned int v)
{
	size_t i;

	for (i = 0; t[i].name; i++)
		if (v & t[i].mask)
			printf("%s ", t[i].name);
}

/* Media words: the SDK's if_media.h publishes the description tables.
 * IFM_TYPE() is the top type; subtype and option words are looked up in
 * the shared table and, for Ethernet, in the Ethernet table. */
static const struct ifmedia_description media_types[] =
    IFM_TYPE_DESCRIPTIONS;
static const struct ifmedia_description media_sub_shared[] =
    IFM_SUBTYPE_SHARED_DESCRIPTIONS;
static const struct ifmedia_description media_sub_ether[] =
    IFM_SUBTYPE_ETHERNET_DESCRIPTIONS;
static const struct ifmedia_description media_opt_shared[] =
    IFM_SHARED_OPTION_DESCRIPTIONS;
static const struct ifmedia_description media_opt_ether[] =
    IFM_SUBTYPE_ETHERNET_OPTION_DESCRIPTIONS;

static const char *
media_lookup(const struct ifmedia_description *t, int word)
{
	for (; t->ifmt_string != NULL; t++)
		if (t->ifmt_word == word)
			return t->ifmt_string;
	return NULL;
}

static const char *
media_subtype(int w)
{
	const char *s = media_lookup(media_sub_shared, IFM_SUBTYPE(w));

	if (s == NULL && IFM_TYPE(w) == IFM_ETHER)
		s = media_lookup(media_sub_ether, IFM_SUBTYPE(w));
	return s;
}

static void
media_options(int w, int listmode)
{
	const struct ifmedia_description *t;
	size_t i;
	int seen = 0;

	for (i = 0; i < 2; i++) {
		if (i == 1 && IFM_TYPE(w) != IFM_ETHER)
			continue;
		for (t = i == 0 ? media_opt_shared : media_opt_ether;
		    t->ifmt_string != NULL; t++) {
			if (!(w & t->ifmt_word))
				continue;
			if (listmode) {
				printf(" mediaopt %s", t->ifmt_string);
			} else {
				printf("%s%s", seen ? "," : " <",
				    t->ifmt_string);
			}
			seen = 1;
		}
	}
	if (seen && !listmode)
		printf(">");
}

static void
media_word(int w)
{
	const char *s;

	if (media_lookup(media_types, IFM_TYPE(w)) == NULL) {
		printf("<unknown type>");
		return;
	}
	if ((s = media_subtype(w)) == NULL) {
		printf("<unknown subtype>");
		return;
	}
	printf("%s", s);
	media_options(w, 0);
}

static void
media_list_word(int w)
{
	const char *s;

	if (media_lookup(media_types, IFM_TYPE(w)) == NULL) {
		printf("<unknown type>");
		return;
	}
	if ((s = media_subtype(w)) == NULL) {
		printf("<unknown subtype>");
		return;
	}
	printf("media %s", s);
	media_options(w, 1);
}

static void
print_media(int s, const char *name, int supmedia)
{
	struct ifmediareq ifmr;
	int *list, i;

	memset(&ifmr, 0, sizeof(ifmr));
	strncpy(ifmr.ifm_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFXMEDIA, &ifmr) < 0)
		return;
	if (ifmr.ifm_count == 0)
		return;
	list = calloc((size_t)ifmr.ifm_count, sizeof(int));
	if (list == NULL)
		return;
	ifmr.ifm_ulist = list;
	if (ioctl(s, SIOCGIFXMEDIA, &ifmr) < 0) {
		free(list);
		return;
	}
	printf("\tmedia: ");
	media_word(ifmr.ifm_current);
	if (ifmr.ifm_active != ifmr.ifm_current) {
		printf(" (");
		media_word(ifmr.ifm_active);
		printf(")");
	}
	printf("\n");
	if (ifmr.ifm_status & IFM_AVALID)
		printf("\tstatus: %s\n",
		    (ifmr.ifm_status & IFM_ACTIVE) ? "active" : "inactive");
	if (supmedia) {
		printf("\tsupported media:\n");
		for (i = 0; i < ifmr.ifm_count; i++) {
			printf("\t\t");
			media_list_word(list[i]);
			printf("\n");
		}
	}
	free(list);
}

/* hwassist comes from the AF_LINK if_msghdr of NET_RT_IFLIST. */
static void
print_hwassist(const char *name)
{
	struct if_msghdr *ifm;
	unsigned int idx;
	char *buf;
	size_t len = 0;
	int mib[6];

	idx = if_nametoindex(name);
	if (idx == 0)
		return;
	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = AF_LINK;
	mib[4] = NET_RT_IFLIST;
	mib[5] = (int)idx;
	if (sysctl(mib, 6, NULL, &len, NULL, 0) < 0 || len < sizeof(*ifm))
		return;
	buf = calloc(1, len);
	if (buf == NULL)
		return;
	if (sysctl(mib, 6, buf, &len, NULL, 0) == 0) {
		ifm = (struct if_msghdr *)(void *)buf;
		if (ifm->ifm_data.ifi_hwassist != 0) {
			print_bits("\thwassist", ifm->ifm_data.ifi_hwassist,
			    ifhwassist_bits);
			printf("\n");
		}
	}
	free(buf);
}

static int
in6_prefix(const struct in6_addr *a)
{
	const unsigned char *p = (const unsigned char *)a;
	int byte, bit, len = 0;

	for (byte = 0; byte < 16 && p[byte] == 0xff; byte++)
		len += 8;
	if (byte == 16)
		return len;
	for (bit = 7; bit >= 0; bit--) {
		if (p[byte] & (1 << bit))
			len++;
		else
			break;
	}
	for (bit--; bit >= 0; bit--)
		if (p[byte] & (1 << bit))
			return 0;
	for (byte++; byte < 16; byte++)
		if (p[byte])
			return 0;
	return len;
}

static void
print_inet(const struct ifaddrs *ifa)
{
	const struct sockaddr_in *sin = (const struct sockaddr_in *)ifa->ifa_addr;
	char buf[INET_ADDRSTRLEN];

	if (sin == NULL)
		return;
	if (inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf)) == NULL)
		return;
	printf("\tinet %s", buf);
	if (ifa->ifa_netmask != NULL) {
		const struct sockaddr_in *m =
		    (const struct sockaddr_in *)ifa->ifa_netmask;
		printf(" netmask 0x%08x", ntohl(m->sin_addr.s_addr));
	}
	if ((ifa->ifa_flags & IFF_BROADCAST) && ifa->ifa_dstaddr != NULL) {
		const struct sockaddr_in *b =
		    (const struct sockaddr_in *)ifa->ifa_dstaddr;
		if (inet_ntop(AF_INET, &b->sin_addr, buf, sizeof(buf)) != NULL)
			printf(" broadcast %s", buf);
	}
	printf("\n");
}

static void
print_inet6(const struct ifaddrs *ifa)
{
	struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)ifa->ifa_addr;
	struct in6_ifreq ifr6;
	char buf[NI_MAXHOST];
	unsigned int flags6 = 0;
	int plen = 0, s6;

	if (sin6 == NULL)
		return;
	if (ifa->ifa_netmask != NULL)
		plen = in6_prefix(&((const struct sockaddr_in6 *)ifa->ifa_netmask)
		    ->sin6_addr);

	if (getnameinfo((struct sockaddr *)sin6, sin6->sin6_len, buf,
	    sizeof(buf), NULL, 0, NI_NUMERICHOST) != 0)
		inet_ntop(AF_INET6, &sin6->sin6_addr, buf, sizeof(buf));
	printf("\tinet6 %s", buf);

	if ((s6 = socket(AF_INET6, SOCK_DGRAM, 0)) >= 0) {
		memset(&ifr6, 0, sizeof(ifr6));
		strncpy(ifr6.ifr_name, ifa->ifa_name, IFNAMSIZ - 1);
		ifr6.ifr_addr = *sin6;
		if (ioctl(s6, SIOCGIFAFLAG_IN6, &ifr6) == 0)
			flags6 = ifr6.ifr_ifru.ifru_flags6;
		else
			warn("ioctl(SIOCGIFAFLAG_IN6)");
		close(s6);
	}

	printf(" prefixlen %d ", plen);
	print_names(in6_bits, flags6);
	if (sin6->sin6_scope_id)
		printf("scopeid 0x%x ", sin6->sin6_scope_id);
	if (Lflag) {
		struct in6_addrlifetime lt;
		time_t now = time(NULL);

		memset(&ifr6, 0, sizeof(ifr6));
		strncpy(ifr6.ifr_name, ifa->ifa_name, IFNAMSIZ - 1);
		ifr6.ifr_addr = *sin6;
		if ((s6 = socket(AF_INET6, SOCK_DGRAM, 0)) < 0) {
			warn("socket(AF_INET6,SOCK_DGRAM)");
		} else if (ioctl(s6, SIOCGIFALIFETIME_IN6, &ifr6) < 0) {
			warn("ioctl(SIOCGIFALIFETIME_IN6)");
			close(s6);
		} else {
			lt = ifr6.ifr_ifru.ifru_lifetime;
			close(s6);
			if (lt.ia6t_preferred != 0 || lt.ia6t_expire != 0) {
				printf("pltime ");
				if (lt.ia6t_preferred != 0)
					printf("%lu ", lt.ia6t_preferred < now ?
					    0UL : (unsigned long)
					    (lt.ia6t_preferred - now));
				else
					printf("infty ");
				printf("vltime ");
				if (lt.ia6t_expire != 0)
					printf("%lu ", lt.ia6t_expire < now ?
					    0UL : (unsigned long)
					    (lt.ia6t_expire - now));
				else
					printf("infty ");
			}
		}
	}
	printf("\n");
}

static void
print_nd6(const char *name)
{
	struct in6_ondireq nd;
	int s6;

	if ((s6 = socket(AF_INET6, SOCK_DGRAM, 0)) < 0)
		return;
	memset(&nd, 0, sizeof(nd));
	strncpy(nd.ifname, name, IFNAMSIZ - 1);
	if (ioctl(s6, SIOCGIFINFO_IN6, &nd) == 0) {
		if (nd.ndi.flags != 0) {
			print_bits("\tnd6 options", nd.ndi.flags, nd6_bits);
			printf("\n");
		}
	} else if (errno != EPFNOSUPPORT && errno != EINVAL) {
		warn("ioctl(SIOCGIFINFO_IN6)");
	}
	close(s6);
}

static void
print_linkquality(int lqm)
{
	printf("\tlink quality: %d ", lqm);
	if (lqm == IFNET_LQM_THRESH_OFF)
		printf("(off)");
	else if (lqm == IFNET_LQM_THRESH_UNKNOWN)
		printf("(unknown)");
	else if (lqm > IFNET_LQM_THRESH_UNKNOWN && lqm <= IFNET_LQM_THRESH_BAD)
		printf("(bad)");
	else if (lqm > IFNET_LQM_THRESH_UNKNOWN && lqm <= IFNET_LQM_THRESH_POOR)
		printf("(poor)");
	else if (lqm > IFNET_LQM_THRESH_POOR && lqm <= IFNET_LQM_THRESH_GOOD)
		printf("(good)");
	else
		printf("(?)");
	printf("\n");
}

/* Apple: network_cmds ifconfig.tproj af_inet6.c, in6_routermode(). */
static void
print_routermode6(const char *name)
{
	struct in6_ifreq ifr6;
	int s6;

	if ((s6 = socket(AF_INET6, SOCK_DGRAM, 0)) < 0)
		return;
	memset(&ifr6, 0, sizeof(ifr6));
	strncpy(ifr6.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s6, SIOCGETROUTERMODE_IN6, &ifr6) != -1)
		printf("\troutermode6: %s\n",
		    ifr6.ifr_intval == IPV6_ROUTER_MODE_EXCLUSIVE ? "enabled" :
		    ifr6.ifr_intval == IPV6_ROUTER_MODE_HYBRID ? "hybrid" :
		    "disabled");
	close(s6);
}

static void
print_verbose_tail(int s, const char *name, int curcap, uint64_t eflags,
    int eflags_valid)
{
	struct ifreq ifr;

#ifdef SIOCGIFGENERATIONID
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFGENERATIONID, &ifr) != -1)
		printf("\tgeneration id: %llu\n",
		    (unsigned long long)ifr.ifr_creation_generation_id);
#endif
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFLINKQUALITYMETRIC, &ifr) != -1)
		print_linkquality(ifr.ifr_link_quality_metric);
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFINTERFACESTATE, &ifr) != -1) {
		printf("\tstate");
		if (ifr.ifr_interface_state.valid_bitmask &
		    IF_INTERFACE_STATE_RRC_STATE_VALID) {
			uint8_t rrc = ifr.ifr_interface_state.rrc_state;

			printf(" rrc: %u ", rrc);
			if (rrc == IF_INTERFACE_STATE_RRC_STATE_CONNECTED)
				printf("(connected)");
			else if (rrc == IF_INTERFACE_STATE_RRC_STATE_IDLE)
				printf("(idle)");
			else
				printf("(?)");
		}
		if (ifr.ifr_interface_state.valid_bitmask &
		    IF_INTERFACE_STATE_INTERFACE_AVAILABILITY_VALID) {
			uint8_t av =
			    ifr.ifr_interface_state.interface_availability;

			printf(" availability: %u ", av);
			if (av == IF_INTERFACE_STATE_INTERFACE_AVAILABLE)
				printf("(true)");
			else if (av ==
			    IF_INTERFACE_STATE_INTERFACE_UNAVAILABLE)
				printf("(false)");
			else
				printf("(?)");
		} else {
			printf(" availability: (not valid)");
		}
	}
	printf("\n");
	if ((curcap & (IFCAP_HW_TIMESTAMP | IFCAP_SW_TIMESTAMP)) != 0) {
		memset(&ifr, 0, sizeof(ifr));
		strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
		if (ioctl(s, SIOCGIFTIMESTAMPENABLED, &ifr) != -1)
			printf("\ttimestamp: %s\n",
			    ifr.ifr_intval != 0 ? "enabled" : "disabled");
	}
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGQOSMARKINGENABLED, &ifr) != -1) {
		printf("\tqosmarking enabled: %s mode: ",
		    ifr.ifr_qosmarking_enabled ? "yes" : "no");
		if (ioctl(s, SIOCGQOSMARKINGMODE, &ifr) != -1) {
			switch (ifr.ifr_qosmarking_mode) {
			case IFRTYPE_QOSMARKING_MODE_NONE:
				printf("none\n");
				break;
			case IFRTYPE_QOSMARKING_FASTLANE:
				printf("fastlane\n");
				break;
			case IFRTYPE_QOSMARKING_RFC4594:
				printf("RFC4594\n");
				break;
			default:
				printf("unknown (%u)\n",
				    ifr.ifr_qosmarking_mode);
				break;
			}
		} else
			printf("\n");
	}
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFLOWPOWER, &ifr) != -1)
		printf("\tlow power mode: %s\n",
		    ifr.ifr_low_power_mode != 0 ? "enabled" : "disabled");
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFMPKLOG, &ifr) != -1)
		printf("\tmulti layer packet logging (mpklog): %s\n",
		    ifr.ifr_mpk_log != 0 ? "enabled" : "disabled");
	if (eflags_valid) {
		printf("\troutermode4: %s\n",
		    (eflags & IFEF_IPV4_ROUTER) ? "enabled" : "disabled");
	}
	print_routermode6(name);
}

static void
print_interface(int s, const char *name, int family, unsigned short fallback,
    struct ifaddrs *ifap, int mflag, int vflag)
{
	struct ifaddrs *ifa, *first = NULL;
	struct ifreq ifr;
	uint64_t eflags = 0;
	int curcap = 0;
	int eflags_valid = 0;

	for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
		if (strcmp(ifa->ifa_name, name) == 0) {
			first = ifa;
			break;
		}
	}

	printf("%s: ", name);
	print_bits("flags", first != NULL ? (unsigned int)first->ifa_flags :
	    fallback, iff_bits);
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFMETRIC, &ifr) == 0 && ifr.ifr_metric != 0)
		printf(" metric %d", ifr.ifr_metric);
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFMTU, &ifr) == 0)
		printf(" mtu %d", ifr.ifr_mtu);
	if (vflag) {
		unsigned int idx = if_nametoindex(name);

		if (idx != 0)
			printf(" index %u", idx);
	}
	printf("\n");

	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (vflag && ioctl(s, SIOCGIFEFLAGS, &ifr) != -1) {
		eflags_valid = 1;
		eflags = ifr.ifr_eflags;
		if (eflags != 0) {
			print_bits("\teflags", (unsigned int)eflags,
			    ifef_bits);
			printf("\n");
		}
	}
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (vflag && ioctl(s, SIOCGIFXFLAGS, &ifr) != -1 &&
	    ifr.ifr_xflags != 0) {
		print_bits("\txflags", (unsigned int)ifr.ifr_xflags,
		    ifxf_bits);
		printf("\n");
	}

	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFCAP, &ifr) == 0) {
		if (ifr.ifr_curcap != 0) {
			curcap = ifr.ifr_curcap;
			print_bits("\toptions", (unsigned short)ifr.ifr_curcap,
			    ifcap_bits);
			printf("\n");
		}
		if (mflag && ifr.ifr_reqcap != 0) {
			print_bits("\tcapabilities",
			    (unsigned short)ifr.ifr_reqcap, ifcap_bits);
			printf("\n");
		}
	}
	if (vflag)
		print_hwassist(name);

	for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
		if (strcmp(ifa->ifa_name, name) != 0 || ifa->ifa_addr == NULL)
			continue;
		if (ifa->ifa_addr->sa_family == AF_LINK) {
			struct sockaddr_dl *sdl =
			    (struct sockaddr_dl *)ifa->ifa_addr;

			if ((family == 0 || family == F_LINK) &&
			    sdl->sdl_alen > 0) {
				unsigned char *cp = (unsigned char *)LLADDR(sdl);
				int n = sdl->sdl_alen;

				printf(sdl->sdl_type == IFT_ETHER ?
				    "\tether " : "\tlladdr ");
				while (--n >= 0)
					printf("%02x%s", *cp++,
					    n > 0 ? ":" : "");
				printf("\n");
			}
		} else if (ifa->ifa_addr->sa_family == AF_INET) {
			if (family == 0 || family == AF_INET)
				print_inet(ifa);
		} else if (ifa->ifa_addr->sa_family == AF_INET6) {
			if (family == 0 || family == AF_INET6)
				print_inet6(ifa);
		}
	}

	if (family == 0 || family == AF_INET6)
		print_nd6(name);
	if (family == 0)
		print_media(s, name, mflag);
	{
		struct ifstat ifs;

		memset(&ifs, 0, sizeof(ifs));
		strncpy(ifs.ifs_name, name, IFNAMSIZ - 1);
		if (ioctl(s, SIOCGIFSTATUS, &ifs) == 0)
			printf("%s", ifs.ascii);
	}
	if (vflag)
		print_verbose_tail(s, name, curcap, eflags, eflags_valid);
}

static int
seen_before(struct ifaddrs *head, struct ifaddrs *cur)
{
	struct ifaddrs *p;

	for (p = head; p != NULL && p != cur; p = p->ifa_next)
		if (strcmp(p->ifa_name, cur->ifa_name) == 0)
			return 1;
	return 0;
}

static int
selected(const struct ifaddrs *ifa, int uflag, int dflag)
{
	if (uflag && !(ifa->ifa_flags & IFF_UP))
		return 0;
	if (dflag && (ifa->ifa_flags & IFF_UP))
		return 0;
	return 1;
}

static int
list_names(int uflag, int dflag)
{
	struct ifaddrs *ifap, *ifa;
	int first = 1;

	if (getifaddrs(&ifap) != 0)
		err(1, "getifaddrs");
	for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
		if (seen_before(ifap, ifa) || !selected(ifa, uflag, dflag) ||
		    !name_matches(ifa->ifa_name))
			continue;
		printf("%s%s", first ? "" : " ", ifa->ifa_name);
		first = 0;
	}
	printf("\n");
	freeifaddrs(ifap);
	return 0;
}

static int
list_detail(int family, int uflag, int dflag, int mflag, int vflag)
{
	struct ifaddrs *ifap, *ifa;
	int s;

	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0)
		err(1, "socket");
	if (getifaddrs(&ifap) != 0)
		err(1, "getifaddrs");
	for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
		if (seen_before(ifap, ifa) || !selected(ifa, uflag, dflag) ||
		    !name_matches(ifa->ifa_name))
			continue;
		print_interface(s, ifa->ifa_name, family, ifa->ifa_flags, ifap,
		    mflag, vflag);
	}
	freeifaddrs(ifap);
	close(s);
	return 0;
}

int
main(int argc, char **argv)
{
	const char *name;
	struct ifaddrs *ifap;
	struct ifreq ifr;
	int aflag = 0, dflag = 0, lflag = 0;
	int mflag = 0, uflag = 0, vflag = 0, family = 0;
	char *xpattern = NULL;
	int ch, s;

	while ((ch = getopt(argc, argv, "aCdlmuvLX:")) != -1) {
		if (xflag)
			break;
		switch (ch) {
		case 'a':
			aflag = 1;
			break;
		case 'C':
			list_cloners();
			exit(0);
		case 'd':
			dflag = 1;
			break;
		case 'l':
			lflag = 1;
			break;
		case 'L':
			Lflag = 1;
			break;
		case 'm':
			mflag = 1;
			break;
		case 'u':
			uflag = 1;
			break;
		case 'v':
			vflag = 1;
			break;
		case 'X':
			xflag = 1;
			xpattern = optarg;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;

	if ((dflag && uflag) || (lflag && (aflag || mflag)))
		usage();
	if (xpattern != NULL && (xpattern[0] == '\0' ||
	    regcomp(&if_reg, xpattern, REG_EXTENDED | REG_NOSUB) != 0))
		errx(1, "bad interface pattern '%s'", xpattern);

	if (!lflag && argc < 1)
		aflag = 1;
	if (aflag || lflag) {
		if (argc > 1)
			usage();
		if (argc == 1) {
			family = parse_family(argv[0]);
			if (family == 0)
				usage();
		}
		/* Apple's -l ignores the address family. */
		if (lflag)
			return list_names(uflag, dflag);
		return list_detail(family, uflag, dflag, mflag, vflag);
	}
	if (xpattern != NULL) {
		/* The host applies a trailing command to every matching
		 * interface; only the listing forms are supported here. */
		if (argc > 0) {
			family = parse_family(argv[0]);
			if (family == 0 || argc > 1)
				usage();
		}
		return list_detail(family, uflag, dflag, mflag, vflag);
	}

	name = argv[0];
	argc--;
	argv++;
	if (argc > 0) {
		family = parse_family(argv[0]);
		if (family != 0) {
			argc--;
			argv++;
		}
	}

	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0)
		err(1, "socket");

	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);

	/* Apple ifconfig(8): `ifconfig lo0 up [address]` marks the interface
	 * up and (optionally) assigns its IPv4 address.  The single-user guest
	 * boots with lo0 down, so loopback tools need this first. */
	if (argc > 0 && strcmp(argv[0], "up") == 0) {
		if (ioctl(s, SIOCGIFFLAGS, &ifr) < 0)
			err(1, "SIOCGIFFLAGS %s", name);
		ifr.ifr_flags |= IFF_UP | IFF_RUNNING;
		if (ioctl(s, SIOCSIFFLAGS, &ifr) < 0)
			err(1, "SIOCSIFFLAGS %s", name);
		if (argc > 1) {
			struct sockaddr_in a;
			memset(&ifr, 0, sizeof(ifr));
			strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
			memset(&a, 0, sizeof(a));
			a.sin_family = AF_INET;
			a.sin_len = sizeof(a);
			a.sin_addr.s_addr = inet_addr(argv[1]);
			memcpy(&ifr.ifr_addr, &a, sizeof(a));
			if (ioctl(s, SIOCSIFADDR, &ifr) < 0)
				err(1, "SIOCSIFADDR %s", name);
		}
		close(s);
		return 0;
	}

	if (ioctl(s, SIOCGIFFLAGS, &ifr) < 0) {
		if (errno == ENXIO || errno == ENODEV)
			errx(1, "interface %s does not exist", name);
		err(1, "SIOCGIFFLAGS %s", name);
	}
	if (argc > 0)
		errx(1, "%s: bad value", argv[0]);

	if (getifaddrs(&ifap) != 0)
		err(1, "getifaddrs");
	if (uflag || dflag) {
		struct ifaddrs *ifa;

		for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
			if (strcmp(ifa->ifa_name, name) == 0)
				break;
		}
		if (ifa == NULL || !selected(ifa, uflag, dflag)) {
			freeifaddrs(ifap);
			close(s);
			return 0;
		}
	}
	print_interface(s, name, family, ifr.ifr_flags, ifap, mflag, vflag);
	freeifaddrs(ifap);
	close(s);
	return 0;
}
