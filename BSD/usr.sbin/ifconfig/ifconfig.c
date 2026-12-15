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
#include <netdb.h>
#include <netinet/in.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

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

int
main(int argc, char **argv)
{
	const char *name = (argc > 1) ? argv[1] : "lo0";
	struct ifaddrs *ifap, *ifa, *first = NULL;
	struct ifreq ifr;
	int s;

	s = socket(AF_INET, SOCK_DGRAM, 0);
	if (s < 0)
		err(1, "socket");

	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);

	/* Apple ifconfig(8): `ifconfig lo0 up [address]` marks the interface
	 * up and (optionally) assigns its IPv4 address.  The single-user guest
	 * boots with lo0 down, so loopback tools need this first. */
	if (argc > 2 && strcmp(argv[2], "up") == 0) {
		if (ioctl(s, SIOCGIFFLAGS, &ifr) < 0)
			err(1, "SIOCGIFFLAGS %s", name);
		ifr.ifr_flags |= IFF_UP | IFF_RUNNING;
		if (ioctl(s, SIOCSIFFLAGS, &ifr) < 0)
			err(1, "SIOCSIFFLAGS %s", name);
		if (argc > 3) {
			struct sockaddr_in a;
			memset(&ifr, 0, sizeof(ifr));
			strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
			memset(&a, 0, sizeof(a));
			a.sin_family = AF_INET;
			a.sin_len = sizeof(a);
			a.sin_addr.s_addr = inet_addr(argv[3]);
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

	if (getifaddrs(&ifap) != 0)
		err(1, "getifaddrs");
	for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
		if (strcmp(ifa->ifa_name, name) == 0) {
			first = ifa;
			break;
		}
	}

	printf("%s: ", name);
	print_bits("flags", first != NULL ? (unsigned int)first->ifa_flags :
	    (unsigned short)ifr.ifr_flags, iff_bits);
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFMETRIC, &ifr) == 0 && ifr.ifr_metric != 0)
		printf(" metric %d", ifr.ifr_metric);
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFMTU, &ifr) == 0)
		printf(" mtu %d", ifr.ifr_mtu);
	printf("\n");

	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFCAP, &ifr) == 0 && ifr.ifr_curcap != 0) {
		print_bits("\toptions", (unsigned short)ifr.ifr_curcap,
		    ifcap_bits);
		printf("\n");
	}

	for (ifa = ifap; ifa != NULL; ifa = ifa->ifa_next) {
		if (strcmp(ifa->ifa_name, name) != 0 || ifa->ifa_addr == NULL)
			continue;
		if (ifa->ifa_addr->sa_family == AF_INET)
			print_inet(ifa);
		else if (ifa->ifa_addr->sa_family == AF_INET6)
			print_inet6(ifa);
	}

	print_nd6(name);

	freeifaddrs(ifap);
	close(s);
	return 0;
}
