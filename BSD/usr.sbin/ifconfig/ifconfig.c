/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * ifconfig -- read-only interface report (lo0).  Clean-room implementation of
 * the Apple ifconfig(8) display format using public ioctl(2) interfaces.
 * Apple: network_cmds/ifconfig; xnu bsd/net/if.c; host probe macOS 26.0 prints
 *   "lo0: flags=8049<UP,LOOPBACK,RUNNING,MULTICAST> mtu 16384"
 *   "\tinet 127.0.0.1 netmask 0xff000000"
 */
#include <arpa/inet.h>
#include <err.h>
#include <errno.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

struct flag {
	int bit;
	const char *name;
};

/* Order matches Apple's ifconfig print order for the standard IFF_* bits. */
static const struct flag flags[] = {
	{ IFF_UP, "UP" },
	{ IFF_BROADCAST, "BROADCAST" },
	{ IFF_DEBUG, "DEBUG" },
	{ IFF_LOOPBACK, "LOOPBACK" },
	{ IFF_POINTOPOINT, "POINTOPOINT" },
	{ IFF_NOTRAILERS, "NOTRAILERS" },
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

static void
print_flags(int f)
{
	size_t i;
	int first = 1;
	/* ifreq.ifr_flags is a signed short; mask off sign extension. */
	unsigned int bits = (unsigned short)f;

	printf("flags=%x<", bits);
	for (i = 0; flags[i].name; i++) {
		if (bits & (unsigned int)flags[i].bit) {
			printf("%s%s", first ? "" : ",", flags[i].name);
			first = 0;
		}
	}
	printf(">");
}

int
main(int argc, char **argv)
{
	const char *name = (argc > 1) ? argv[1] : "lo0";
	struct ifreq ifr;
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	struct sockaddr_in *sin;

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

	if (ioctl(s, SIOCGIFFLAGS, &ifr) < 0)
		err(1, "SIOCGIFFLAGS %s", name);
	printf("%s: ", name);
	print_flags(ifr.ifr_flags);
	if (ioctl(s, SIOCGIFMTU, &ifr) == 0)
		printf(" mtu %d", ifr.ifr_mtu);
	printf("\n");

	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFADDR, &ifr) == 0) {
		char abuf[INET_ADDRSTRLEN];
		sin = (struct sockaddr_in *)&ifr.ifr_addr;
		inet_ntop(AF_INET, &sin->sin_addr, abuf, sizeof(abuf));
		printf("\tinet %s", abuf);
		memset(&ifr, 0, sizeof(ifr));
		strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
		if (ioctl(s, SIOCGIFNETMASK, &ifr) == 0) {
			sin = (struct sockaddr_in *)&ifr.ifr_addr;
			printf(" netmask 0x%08x", ntohl(sin->sin_addr.s_addr));
		}
		printf("\n");
	}
	close(s);
	return 0;
}
