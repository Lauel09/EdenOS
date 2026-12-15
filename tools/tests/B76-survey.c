/* SPDX-License-Identifier: MPL-2.0 */
/* B76 survey: networking facts (interfaces, route table, nd6, resolver). */
#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_var.h>
#include <net/route.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <unistd.h>

#define ROUNDUP(a) ((a) > 0 ? (1 + (((a) - 1) | (sizeof(long) - 1))) : sizeof(long))

static void
print_sa(const char *tag, const struct sockaddr *sa)
{
	char buf[INET6_ADDRSTRLEN];
	const struct sockaddr_in *sin;
	const struct sockaddr_in6 *sin6;
	const struct sockaddr_dl *sdl;

	if (sa == NULL || sa->sa_len == 0) {
		printf(" %s=-", tag);
		return;
	}
	switch (sa->sa_family) {
	case AF_INET:
		sin = (const struct sockaddr_in *)sa;
		inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf));
		printf(" %s=%s", tag, buf);
		break;
	case AF_INET6:
		sin6 = (const struct sockaddr_in6 *)sa;
		inet_ntop(AF_INET6, &sin6->sin6_addr, buf, sizeof(buf));
		printf(" %s=%s", tag, buf);
		break;
	case AF_LINK:
		sdl = (const struct sockaddr_dl *)sa;
		printf(" %s=link%d(%s)", tag, sdl->sdl_index,
		    sdl->sdl_nlen ? sdl->sdl_data : "");
		break;
	default:
		printf(" %s=af%d", tag, sa->sa_family);
	}
}

static void
dump_routes(int af)
{
	int mib[6] = { CTL_NET, PF_ROUTE, 0, af, NET_RT_DUMP, 0 };
	size_t len = 0;
	char *buf, *next, *end;
	struct rt_msghdr *rtm;
	struct sockaddr *sa;
	int i, n = 0;

	if (sysctl(mib, 6, NULL, &len, NULL, 0) < 0) {
		printf("B76-SURVEY route af=%d sysctl-size errno=%d(%s)\n",
		    af, errno, strerror(errno));
		return;
	}
	buf = malloc(len ? len : 1);
	if (buf == NULL)
		return;
	if (sysctl(mib, 6, buf, &len, NULL, 0) < 0) {
		printf("B76-SURVEY route af=%d sysctl-dump errno=%d(%s)\n",
		    af, errno, strerror(errno));
		free(buf);
		return;
	}
	end = buf + len;
	for (next = buf; next < end; next += rtm->rtm_msglen) {
		rtm = (struct rt_msghdr *)next;
		printf("B76-SURVEY route af=%d n=%d flags=%#x ifindex=%d addrs=%#x",
		    af, n++, rtm->rtm_flags, rtm->rtm_index, rtm->rtm_addrs);
		sa = (struct sockaddr *)(rtm + 1);
		for (i = 0; i < RTAX_MAX; i++) {
			if (rtm->rtm_addrs & (1 << i)) {
				switch (i) {
				case RTAX_DST: print_sa("dst", sa); break;
				case RTAX_GATEWAY: print_sa("gw", sa); break;
				case RTAX_NETMASK: print_sa("mask", sa); break;
				case RTAX_IFP: print_sa("ifp", sa); break;
				case RTAX_IFA: print_sa("ifa", sa); break;
				case RTAX_BRD: print_sa("brd", sa); break;
				}
				sa = (struct sockaddr *)((char *)sa + ROUNDUP(sa->sa_len));
			}
		}
		printf("\n");
	}
	free(buf);
}

static void
dump_iflist2(void)
{
	int mib[6] = { CTL_NET, PF_ROUTE, 0, 0, NET_RT_IFLIST2, 0 };
	size_t len = 0;
	char *buf, *next, *end;
	struct if_msghdr *ifm;
	struct if_msghdr2 *ifm2;
	char name[IFNAMSIZ];

	if (sysctl(mib, 6, NULL, &len, NULL, 0) < 0) {
		printf("B76-SURVEY iflist2 sysctl-size errno=%d(%s)\n",
		    errno, strerror(errno));
		return;
	}
	buf = malloc(len ? len : 1);
	if (buf == NULL)
		return;
	if (sysctl(mib, 6, buf, &len, NULL, 0) < 0) {
		printf("B76-SURVEY iflist2 sysctl-dump errno=%d(%s)\n",
		    errno, strerror(errno));
		free(buf);
		return;
	}
	end = buf + len;
	for (next = buf; next < end; next += ifm->ifm_msglen) {
		ifm = (struct if_msghdr *)next;
		if (ifm->ifm_type != RTM_IFINFO2)
			continue;
		ifm2 = (struct if_msghdr2 *)ifm;
		if (if_indextoname(ifm2->ifm_index, name) == NULL)
			snprintf(name, sizeof(name), "?%d", ifm2->ifm_index);
		printf("B76-SURVEY iflist2 %s idx=%d flags=%#x mtu=%u metric=%u "
		    "baud=%llu ipkts=%llu opkts=%llu ibytes=%llu obytes=%llu\n",
		    name, ifm2->ifm_index, ifm2->ifm_flags,
		    ifm2->ifm_data.ifi_mtu, ifm2->ifm_data.ifi_metric,
		    (unsigned long long)ifm2->ifm_data.ifi_baudrate,
		    (unsigned long long)ifm2->ifm_data.ifi_ipackets,
		    (unsigned long long)ifm2->ifm_data.ifi_opackets,
		    (unsigned long long)ifm2->ifm_data.ifi_ibytes,
		    (unsigned long long)ifm2->ifm_data.ifi_obytes);
	}
	free(buf);
}

static void
dump_ifaddrs(void)
{
	struct ifaddrs *ifa, *p;
	char buf[INET6_ADDRSTRLEN];

	if (getifaddrs(&ifa) != 0) {
		printf("B76-SURVEY ifaddrs errno=%d(%s)\n", errno, strerror(errno));
		return;
	}
	for (p = ifa; p; p = p->ifa_next) {
		const char *a = "-";
		const struct sockaddr *sa = p->ifa_addr;
		if (sa && sa->sa_family == AF_INET)
			a = inet_ntop(AF_INET, &((struct sockaddr_in *)sa)->sin_addr,
			    buf, sizeof(buf));
		else if (sa && sa->sa_family == AF_INET6)
			a = inet_ntop(AF_INET6, &((struct sockaddr_in6 *)sa)->sin6_addr,
			    buf, sizeof(buf));
		printf("B76-SURVEY ifa %s af=%d addr=%s flags=%#x",
		    p->ifa_name, sa ? sa->sa_family : -1, a, p->ifa_flags);
		if (sa && p->ifa_netmask && sa->sa_family == AF_INET)
			printf(" mask=%s", inet_ntop(AF_INET,
			    &((struct sockaddr_in *)p->ifa_netmask)->sin_addr,
			    buf, sizeof(buf)));
		if (sa && p->ifa_netmask && sa->sa_family == AF_INET6)
			printf(" mask6=%s", inet_ntop(AF_INET6,
			    &((struct sockaddr_in6 *)p->ifa_netmask)->sin6_addr,
			    buf, sizeof(buf)));
		if (sa && sa->sa_family == AF_INET6) {
			struct in6_ifreq ifr6;
			int s6 = socket(AF_INET6, SOCK_DGRAM, 0);
			if (s6 >= 0) {
				memset(&ifr6, 0, sizeof(ifr6));
				strncpy(ifr6.ifr_name, p->ifa_name, IFNAMSIZ - 1);
				ifr6.ifr_addr = *(struct sockaddr_in6 *)sa;
				if (ioctl(s6, SIOCGIFAFLAG_IN6, &ifr6) == 0)
					printf(" aflags6=%#x", ifr6.ifr_ifru.ifru_flags6);
				else
					printf(" aflags6-errno=%d", errno);
				memset(&ifr6, 0, sizeof(ifr6));
				strncpy(ifr6.ifr_name, p->ifa_name, IFNAMSIZ - 1);
				ifr6.ifr_addr = *(struct sockaddr_in6 *)sa;
				if (ioctl(s6, SIOCGIFALIFETIME_IN6, &ifr6) == 0)
					printf(" pltime=%u vltime=%u",
					    ifr6.ifr_ifru.ifru_lifetime.ia6t_pltime,
					    ifr6.ifr_ifru.ifru_lifetime.ia6t_vltime);
				close(s6);
			}
			printf(" scope=%u", ((struct sockaddr_in6 *)sa)->sin6_scope_id);
			{
				char nb[NI_MAXHOST];
				int e = getnameinfo((struct sockaddr *)sa, sa->sa_len,
				    nb, sizeof(nb), NULL, 0, NI_NUMERICHOST);
				printf(" gni=%d:%s", e, e == 0 ? nb : "-");
			}
		}
		if (p->ifa_data && sa && sa->sa_family == AF_LINK) {
			struct if_data *d = p->ifa_data;
			printf(" mtu=%u metric=%u baud=%u", d->ifi_mtu,
			    d->ifi_metric, d->ifi_baudrate);
		}
		printf("\n");
	}
	freeifaddrs(ifa);
}

static void
dump_nd6(const char *name)
{
	int s = socket(AF_INET6, SOCK_DGRAM, 0);
	struct in6_ondireq ondi;

	if (s < 0) {
		printf("B76-SURVEY nd6 socket errno=%d(%s)\n", errno, strerror(errno));
		return;
	}
	memset(&ondi, 0, sizeof(ondi));
	strncpy(ondi.ifname, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFINFO_IN6, &ondi) < 0)
		printf("B76-SURVEY nd6 %s ioctl errno=%d(%s)\n",
		    name, errno, strerror(errno));
	else
		printf("B76-SURVEY nd6 %s flags=%#x linkmtu=%u maxmtu=%u chlim=%u\n",
		    name, ondi.ndi.flags, ondi.ndi.linkmtu, ondi.ndi.maxmtu,
		    ondi.ndi.chlim);
	close(s);
}

static void
dump_flags(const char *name)
{
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	struct ifreq ifr;

	if (s < 0)
		return;
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFFLAGS, &ifr) == 0)
		printf("B76-SURVEY flags %s flags=%#x mtu=", name,
		    (unsigned short)ifr.ifr_flags);
	else
		printf("B76-SURVEY flags %s errno=%d(%s)\n", name, errno, strerror(errno));
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFMTU, &ifr) == 0)
		printf("%d\n", ifr.ifr_mtu);
	else
		printf("?\n");
	memset(&ifr, 0, sizeof(ifr));
	strncpy(ifr.ifr_name, name, IFNAMSIZ - 1);
	if (ioctl(s, SIOCGIFCAP, &ifr) == 0)
		printf("B76-SURVEY cap %s curcap=%#x reqcap=%#x\n",
		    name, (unsigned short)ifr.ifr_curcap,
		    (unsigned short)ifr.ifr_reqcap);
	else
		printf("B76-SURVEY cap %s errno=%d(%s)\n",
		    name, errno, strerror(errno));
	close(s);
}

static void
dump_file(const char *path)
{
	FILE *f = fopen(path, "r");
	char line[512];

	if (f == NULL) {
		printf("B76-SURVEY file %s errno=%d(%s)\n", path, errno, strerror(errno));
		return;
	}
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\n")] = 0;
		printf("B76-SURVEY file %s: %s\n", path, line);
	}
	fclose(f);
}

static void
dump_gai(const char *name)
{
	struct addrinfo hints, *res, *p;
	char buf[INET6_ADDRSTRLEN];
	int rc, n = 0;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	rc = getaddrinfo(name, NULL, &hints, &res);
	printf("B76-SURVEY gai %s rc=%d", name, rc);
	if (rc != 0) {
		printf(" err=%s\n", gai_strerror(rc));
		return;
	}
	for (p = res; p; p = p->ai_next) {
		const struct sockaddr *sa = p->ai_addr;
		if (sa->sa_family == AF_INET)
			inet_ntop(AF_INET, &((struct sockaddr_in *)sa)->sin_addr,
			    buf, sizeof(buf));
		else if (sa->sa_family == AF_INET6)
			inet_ntop(AF_INET6, &((struct sockaddr_in6 *)sa)->sin6_addr,
			    buf, sizeof(buf));
		else
			strcpy(buf, "?");
		printf(" %d:af%d=%s", n++, sa->sa_family, buf);
	}
	printf("\n");
	freeaddrinfo(res);
}

int
main(void)
{
	char host[256] = "";

	gethostname(host, sizeof(host));
	printf("B76-SURVEY START host=%s\n", host);
	dump_flags("lo0");
	dump_ifaddrs();
	dump_iflist2();
	dump_routes(AF_INET);
	dump_routes(AF_INET6);
	dump_nd6("lo0");
	dump_file("/etc/hosts");
	dump_file("/etc/resolv.conf");
	dump_gai("localhost");
	dump_gai("broadcasthost");
	dump_gai("no-such-name.invalid");
	printf("B76-SURVEY END\n");
	return 0;
}
