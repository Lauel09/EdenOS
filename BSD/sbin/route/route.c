/* SPDX-License-Identifier: MPL-2.0
 *
 * route -- routing-table lookup ("get") in Apple's route(8) display format.
 *
 * Format reference: Apple's route(8) output observed on the macOS host and
 * pinned by tools/tests/B81-route-probe.sh. Data comes from the public
 * PF_ROUTE RTM_GET message (net/route.h). Commands that alter the table
 * (add, delete, change, flush, monitor) are not implemented here: they print
 * an explicit stderr line and exit 1.
 */
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <err.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysexits.h>
#include <unistd.h>

#ifndef RTF_GLOBAL
/* Source: macOS SDK net/route.h (Apple: route to the global internet). */
#define RTF_GLOBAL	0x40000000
#endif

#define ROUNDUP(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))

static int nflag, qflag, dflag, tflag, vflag;
static int af = AF_UNSPEC;
static int s = -1;
static pid_t pid;
static int seq;

static const struct {
	int bit;
	const char *name;
} flagnames[] = {
	{ RTF_UP, "UP" },
	{ RTF_GATEWAY, "GATEWAY" },
	{ RTF_HOST, "HOST" },
	{ RTF_REJECT, "REJECT" },
	{ RTF_DYNAMIC, "DYNAMIC" },
	{ RTF_MODIFIED, "MODIFIED" },
	{ RTF_DONE, "DONE" },
	{ RTF_CLONING, "CLONING" },
	{ RTF_XRESOLVE, "XRESOLVE" },
	{ RTF_LLINFO, "LLINFO" },
	{ RTF_STATIC, "STATIC" },
	{ RTF_BLACKHOLE, "BLACKHOLE" },
	{ RTF_PROTO2, "PROTO2" },
	{ RTF_PROTO1, "PROTO1" },
	{ RTF_PRCLONING, "PRCLONING" },
	{ RTF_WASCLONED, "WASCLONED" },
	{ RTF_PROTO3, "PROTO3" },
	{ RTF_LOCAL, "LOCAL" },
	{ RTF_BROADCAST, "BROADCAST" },
	{ RTF_MULTICAST, "MULTICAST" },
	{ RTF_IFSCOPE, "IFSCOPE" },
	{ RTF_IFREF, "IFREF" },
	{ RTF_PROXY, "PROXY" },
	{ RTF_ROUTER, "ROUTER" },
	{ RTF_GLOBAL, "GLOBAL" },
	{ 0, NULL }
};

static void
usage(void)
{
	fprintf(stderr, "usage: route [-dnqtv] command [[modifiers] args]\n");
	exit(EX_USAGE);
}

static void
flagstr(int flags, char *buf, size_t len)
{
	size_t off = 0;
	int i;

	buf[0] = '\0';
	for (i = 0; flagnames[i].name != NULL; i++) {
		if ((flags & flagnames[i].bit) == 0)
			continue;
		off += snprintf(buf + off, len - off, "%s%s",
		    off ? "," : "", flagnames[i].name);
		if (off >= len)
			break;
	}
}

/*
 * Print a sockaddr as Apple's route does: numeric with -n (or when the
 * name cannot be resolved), "default" for the all-zero address.
 */
static const char *
routename(struct sockaddr *sa)
{
	static char name[NI_MAXHOST];
	char num[NI_MAXHOST];
	int i, zero = 1;

	if (sa == NULL)
		return "?";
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
		if (inet_ntop(AF_INET6, &sin6->sin6_addr, name,
		    sizeof(name)) == NULL)
			return "?";
		return name;
	}
	default:
		return "?";
	}
}

static int
getaddr(const char *name, struct sockaddr_storage *ss)
{
	memset(ss, 0, sizeof(*ss));
	if (af == AF_INET || af == AF_UNSPEC) {
		struct sockaddr_in *sin = (struct sockaddr_in *)(void *)ss;
		struct in_addr in;

		if (inet_aton(name, &in)) {
			sin->sin_family = AF_INET;
			sin->sin_len = sizeof(*sin);
			sin->sin_addr = in;
			return 0;
		}
		if (af == AF_INET)
			errx(EX_NOHOST, "bad address: %s", name);
	}
	if (af == AF_INET6) {
		struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)(void *)ss;
		struct addrinfo hints, *res;
		int error;

		if (inet_pton(AF_INET6, name, &sin6->sin6_addr) == 1) {
			sin6->sin6_family = AF_INET6;
			sin6->sin6_len = sizeof(*sin6);
			return 0;
		}
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_INET6;
		hints.ai_socktype = SOCK_DGRAM;
		if ((error = getaddrinfo(name, NULL, &hints, &res)) != 0) {
			fprintf(stderr, "%s: %s\n", name, gai_strerror(error));
			exit(1);
		}
		memcpy(ss, res->ai_addr, res->ai_addrlen);
		freeaddrinfo(res);
		return 0;
	}
	errx(EX_NOHOST, "bad address: %s", name);
	return -1;
}

static void
print_get(struct rt_msghdr *rtm, struct sockaddr *asked)
{
	struct sockaddr *rti_info[RTAX_MAX];
	struct sockaddr *dst, *gate, *mask;
	char flags[256], ifname[IF_NAMESIZE];

	dst = (struct sockaddr *)(rtm + 1);
	for (int i = 0; i < RTAX_MAX; i++) {
		if (rtm->rtm_addrs & (1 << i)) {
			rti_info[i] = dst;
			dst = (struct sockaddr *)(void *)((char *)dst +
			    ROUNDUP(dst->sa_len));
		} else
			rti_info[i] = NULL;
	}
	dst = rti_info[RTAX_DST];
	gate = rti_info[RTAX_GATEWAY];
	mask = rti_info[RTAX_NETMASK];

	if (qflag)
		return;
	printf("   route to: %s\n", routename(asked));
	printf("destination: %s\n", routename(dst));
	if ((rtm->rtm_flags & RTF_HOST) == 0 && mask != NULL)
		printf("       mask: %s\n", routename(mask));
	if (rtm->rtm_flags & RTF_GATEWAY)
		printf("    gateway: %s\n", routename(gate));
	if (rtm->rtm_index != 0 &&
	    if_indextoname(rtm->rtm_index, ifname) != NULL)
		printf("  interface: %s\n", ifname);
	flagstr(rtm->rtm_flags, flags, sizeof(flags));
	printf("      flags: <%s>\n", flags);
	printf(" recvpipe  sendpipe  ssthresh  rtt,msec    rttvar  hopcount"
	    "      mtu     expire\n");
	printf("%8d %9d %9d %9d %9d %9d %9d %9d \n",
	    rtm->rtm_rmx.rmx_recvpipe, rtm->rtm_rmx.rmx_sendpipe,
	    rtm->rtm_rmx.rmx_ssthresh, rtm->rtm_rmx.rmx_rtt / 1000,
	    rtm->rtm_rmx.rmx_rttvar / 1000, rtm->rtm_rmx.rmx_hopcount,
	    rtm->rtm_rmx.rmx_mtu, rtm->rtm_rmx.rmx_expire);
}

static void
get(int argc, char **argv)
{
	struct {
		struct rt_msghdr m_rtm;
		char m_space[512];
	} m_rtmsg;
	struct rt_msghdr *rtm = &m_rtmsg.m_rtm;
	struct sockaddr_storage asked, dst;
	struct sockaddr *sa;
	char *cp;
	ssize_t len;
	int have_dst = 0;

	memset(&asked, 0, sizeof(asked));
	while (argc > 0) {
		if (strcmp(*argv, "-inet") == 0)
			af = AF_INET;
		else if (strcmp(*argv, "-inet6") == 0)
			af = AF_INET6;
		else if (**argv == '-') {
			static const char *const unimplemented[] = {
				"net", "host", "netmask", "ifscope", "ifa",
				"interface", "llinfo", "proxy", "static",
				"nostatic", "reject", "blackhole", "xresolve",
				"cloning", NULL
			};
			int i;

			for (i = 0; unimplemented[i] != NULL; i++)
				if (strcmp(*argv + 1, unimplemented[i]) == 0) {
					fprintf(stderr,
					    "route: %s: not implemented\n",
					    *argv + 1);
					exit(1);
				}
			fprintf(stderr, "route: bad keyword: %s\n",
			    *argv + 1);
			usage();
		} else {
			getaddr(*argv, &asked);
			have_dst = 1;
		}
		argc--, argv++;
	}

	if (tflag)
		s = open("/dev/null", O_WRONLY);
	else
		s = socket(PF_ROUTE, SOCK_RAW, 0);
	if (s < 0)
		err(EX_OSERR, "socket");

	pid = getpid();
	memset(&m_rtmsg, 0, sizeof(m_rtmsg));
	rtm->rtm_version = RTM_VERSION;
	rtm->rtm_type = RTM_GET;
	rtm->rtm_flags = 0;
	rtm->rtm_seq = ++seq;
	rtm->rtm_pid = pid;
	cp = m_rtmsg.m_space;
	if (have_dst) {
		memcpy(&dst, &asked, sizeof(dst));
		sa = (struct sockaddr *)(void *)&dst;
		rtm->rtm_addrs |= RTA_DST;
		memcpy(cp, sa, sa->sa_len);
		cp += ROUNDUP(sa->sa_len);
	}
	rtm->rtm_msglen = cp - (char *)rtm;
	len = rtm->rtm_msglen;
	if (write(s, &m_rtmsg, len) != (ssize_t)len) {
		warn("writing to routing socket");
		return;
	}
	do {
		len = read(s, &m_rtmsg, sizeof(m_rtmsg));
	} while (len > 0 && (rtm->rtm_seq != seq || rtm->rtm_pid != pid));
	if (len < 0)
		err(EX_OSERR, "read from routing socket");
	if (rtm->rtm_type == RTM_GET)
		print_get(rtm, (struct sockaddr *)(void *)&asked);
	close(s);
}

int
main(int argc, char **argv)
{
	const char *cmd;
	int ch;

	while ((ch = getopt(argc, argv, "dnqtv")) != -1) {
		switch (ch) {
		case 'd':
			dflag = 1;
			break;
		case 'n':
			nflag = 1;
			break;
		case 'q':
			qflag = 1;
			break;
		case 't':
			tflag = 1;
			break;
		case 'v':
			vflag = 1;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;
	if (argc < 1)
		usage();
	cmd = *argv;
	argc--, argv++;
	if (strcmp(cmd, "get") == 0) {
		get(argc, argv);
	} else if (strcmp(cmd, "add") == 0 || strcmp(cmd, "delete") == 0 ||
	    strcmp(cmd, "change") == 0 || strcmp(cmd, "flush") == 0 ||
	    strcmp(cmd, "monitor") == 0) {
		fprintf(stderr, "route: %s: not implemented\n", cmd);
		return 1;
	} else {
		fprintf(stderr, "route: bad keyword: %s\n", cmd);
		usage();
	}
	return 0;
}
