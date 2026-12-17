/* SPDX-License-Identifier: MPL-2.0
 *
 * ndp -- display and modify the IPv6 neighbor cache in Apple's ndp(8) format.
 *
 * Format reference: Apple network_cmds ndp.tproj/ndp.c, studied as published
 * APSL-2.0 source and reimplemented.  Neighbor entries come from the public
 * NET_RT_FLAGS routing dump (PF_ROUTE, AF_INET6, RTF_LLINFO), or from
 * NET_RT_DUMPX_FLAGS (rt_msghdr_ext) for the extended table; per-neighbor
 * state from SIOCGNBRINFO_IN6; modifications go through the PF_ROUTE socket
 * (RTM_GET/RTM_ADD/RTM_DELETE) with sockaddr_in6 and sockaddr_dl.
 */
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/ioctl.h>
#include <sys/time.h>

#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_types.h>
#include <net/route.h>

#include <netinet/in.h>
#include <netinet/if_ether.h>
#include <netinet/icmp6.h>
#include <netinet6/in6_var.h>
#include <netinet6/nd6.h>

#include <arpa/inet.h>

#include <err.h>
#include <errno.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sysexits.h>
#include <time.h>
#include <unistd.h>

#ifndef NI_WITHSCOPEID
#define NI_WITHSCOPEID 0
#endif

#define ROUNDUP(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : \
	sizeof(uint32_t))

#define W_ADDR	39
#define W_LL	17
#define W_IF	6

static int aflag, cflag, dflag, fflag, Hflag, iflag, Iflag, lflag, nflag;
static int pflag, Pflag, rflag, Rflag, sflag, tflag, wflag, Wflag, xflag;
static int zflag, repeat;

static pid_t pid;
static int s = -1;
static char host_buf[NI_MAXHOST];
static char ifix_buf[IFNAMSIZ];
static int found_entry;

static struct sockaddr_in6 so_mask;
static struct sockaddr_in6 blank_sin, sin_m;
static struct sockaddr_dl blank_sdl, sdl_m;
static int expire_time, flags;
static struct {
	struct rt_msghdr m_rtm;
	char m_space[512];
} m_rtmsg;

static void usage(void);
static void dump(struct in6_addr *);
static void dump_ext(struct in6_addr *);
static void get(char *);
static int delete(char *);
static int set(int, char **);
static int file(char *);
static int getsocket(void);
static int rtmsg(int);
static struct in6_nbrinfo *getnbrinfo(struct in6_addr *, int, int);
static char *ether_str(struct sockaddr_dl *);
static int ndp_ether_aton(char *, u_char *);
static void ifinfo(int, char **);
static void rtrlist(void);
static void plist(void);
static void rtilist(void);
static void pfx_flush(void);
static void rtr_flush(void);
static void harmonize_rtr(void);
static void setdefif(char *);
static void getdefif(void);
static char *sec2str(time_t);
static void ts_print(const struct timeval *);
static int read_cga_parameters(void);
static void write_cga_parameters(const char *);
static void printb(const char *, unsigned int, const char *);

static const char *rtpref_str[] = { "medium", "high", "rsv", "low" };

static void
usage(void)
{
	printf("usage: ndp hostname\n");
	printf("       ndp -a[lntx]\n");
	printf("       ndp -A wait [-nt]\n");
	printf("       ndp -c[nt]\n");
	printf("       ndp -d[nt] hostname\n");
	printf("       ndp -f[nt] filename\n");
	printf("       ndp -H\n");
	printf("       ndp -i interface [flags...]\n");
	printf("       ndp -I [interface | delete]\n");
	printf("       ndp -p\n");
	printf("       ndp -P\n");
	printf("       ndp -r\n");
	printf("       ndp -R\n");
	printf("       ndp -s hostname ether_addr [temp] [proxy]\n");
	printf("       ndp -w\n");
	printf("       ndp -W cfgfile\n");
	printf("       ndp -z[n]\n");
	exit(1);
}

int
main(int argc, char *argv[])
{
	int ch;

	pid = getpid();
	so_mask.sin6_len = sizeof(so_mask);
	so_mask.sin6_family = AF_INET6;
	blank_sin.sin6_len = sizeof(blank_sin);
	blank_sin.sin6_family = AF_INET6;
	blank_sdl.sdl_len = sizeof(blank_sdl);
	blank_sdl.sdl_family = AF_LINK;

	while ((ch = getopt(argc, argv, "acndfIilprstA:HPRxwWz")) != -1) {
		switch (ch) {
		case 'a':
			aflag = 1;
			break;
		case 'c':
			cflag = 1;
			break;
		case 'd':
			dflag = 1;
			break;
		case 'f':
			fflag = 1;
			break;
		case 'I':
			Iflag = 1;
			break;
		case 'i':
			iflag = 1;
			break;
		case 'l':
			lflag = 1;
			break;
		case 'n':
			nflag = 1;
			break;
		case 'p':
			pflag = 1;
			break;
		case 'r':
			rflag = 1;
			break;
		case 's':
			sflag = 1;
			break;
		case 't':
			tflag = 1;
			break;
		case 'A':
			aflag = 1;
			repeat = atoi(optarg);
			if (repeat < 0)
				usage();
			break;
		case 'H':
			Hflag = 1;
			break;
		case 'P':
			Pflag = 1;
			break;
		case 'R':
			Rflag = 1;
			break;
		case 'x':
			xflag = 1;
			lflag = 1;
			break;
		case 'w':
			wflag = 1;
			break;
		case 'W':
			Wflag = 1;
			break;
		case 'z':
			zflag = 1;
			break;
		default:
			usage();
		}
	}
	argc -= optind;
	argv += optind;

	if (Iflag) {
		if (argc > 0)
			setdefif(argv[0]);
		getdefif();
	} else if (iflag) {
		if (argc < 1)
			usage();
		ifinfo(argc, argv);
	} else if (aflag || cflag) {
		if (lflag)
			dump_ext(NULL);
		else
			dump(NULL);
	} else if (dflag) {
		if (argc != 1)
			usage();
		delete(argv[0]);
	} else if (fflag) {
		if (argc != 1)
			usage();
		file(argv[0]);
	} else if (pflag) {
		plist();
	} else if (rflag) {
		rtrlist();
	} else if (sflag) {
		if (argc < 2 || argc > 4)
			usage();
		return set(argc, argv) ? 1 : 0;
	} else if (Hflag) {
		harmonize_rtr();
	} else if (Pflag) {
		pfx_flush();
	} else if (Rflag) {
		rtr_flush();
	} else if (wflag) {
		read_cga_parameters();
	} else if (Wflag) {
		if (argc != 1)
			usage();
		write_cga_parameters(argv[0]);
	} else if (zflag) {
		rtilist();
	} else {
		if (argc != 1)
			usage();
		get(argv[0]);
	}
	return 0;
}

static int
getsocket(void)
{
	if (s < 0) {
		s = socket(PF_ROUTE, SOCK_RAW, 0);
		if (s < 0) {
			perror("ndp: socket");
			return -1;
		}
	}
	return s;
}

static char *
ether_str(struct sockaddr_dl *sdl)
{
	static char ebuf[32];
	u_char *cp;

	if (sdl->sdl_alen) {
		cp = (u_char *)LLADDR(sdl);
		snprintf(ebuf, sizeof(ebuf), "%x:%x:%x:%x:%x:%x",
		    cp[0], cp[1], cp[2], cp[3], cp[4], cp[5]);
	} else {
		snprintf(ebuf, sizeof(ebuf), "(incomplete)");
	}
	return ebuf;
}

static char *
sec2str(time_t total)
{
	static char result[256];
	int days, hours, mins, secs;
	int first = 1;
	char *p = result;

	days = (int)(total / 3600 / 24);
	hours = (int)((total / 3600) % 24);
	mins = (int)((total / 60) % 60);
	secs = (int)(total % 60);
	if (days) {
		first = 0;
		p += snprintf(p, sizeof(result) - (p - result), "%dd", days);
	}
	if (!first || hours) {
		first = 0;
		p += snprintf(p, sizeof(result) - (p - result), "%dh", hours);
	}
	if (!first || mins) {
		first = 0;
		p += snprintf(p, sizeof(result) - (p - result), "%dm", mins);
	}
	snprintf(p, sizeof(result) - (p - result), "%ds", secs);
	return result;
}

static void
ts_print(const struct timeval *tvp)
{
	int secs;

	secs = (int)(tvp->tv_sec % 86400);
	printf("%02d:%02d:%02d.%06u ", secs / 3600, (secs % 3600) / 60,
	    secs % 60, (uint32_t)tvp->tv_usec);
}

static struct in6_nbrinfo *
getnbrinfo(struct in6_addr *addr, int ifindex, int warning)
{
	static struct in6_nbrinfo nbi;
	int fd;

	if ((fd = socket(AF_INET6, SOCK_DGRAM, 0)) < 0) {
		warn("socket");
		return NULL;
	}
	memset(&nbi, 0, sizeof(nbi));
	if_indextoname(ifindex, nbi.ifname);
	nbi.addr = *addr;
	if (ioctl(fd, SIOCGNBRINFO_IN6, (caddr_t)&nbi) < 0) {
		if (warning)
			warn("ioctl(SIOCGNBRINFO_IN6)");
		close(fd);
		return NULL;
	}
	close(fd);
	return &nbi;
}

static void
dump(struct in6_addr *addr)
{
	int mib[6];
	size_t needed;
	char *lim, *buf = NULL, *newbuf, *next;
	struct rt_msghdr *rtm = NULL;
	struct sockaddr_in6 *sin;
	struct sockaddr_dl *sdl;
	struct in6_nbrinfo *nbi;
	struct timeval time;
	int addrwidth, llwidth, ifwidth;
	char flgbuf[8];
	char *ifname;
	int st;

	if (!tflag && !cflag)
		printf("%-*.*s %-*.*s %*.*s %-9.9s %2s %4s %4s\n",
		    W_ADDR, W_ADDR, "Neighbor", W_LL, W_LL, "Linklayer Address",
		    W_IF, W_IF, "Netif", "Expire", "St", "Flgs", "Prbs");
again:
	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = AF_INET6;
	mib[4] = NET_RT_FLAGS;
	mib[5] = RTF_LLINFO;
	if (sysctl(mib, 6, NULL, &needed, NULL, 0) < 0) {
		warn("sysctl(PF_ROUTE estimate)");
		goto done;
	}
	if (needed > 0) {
		if ((buf = malloc(needed)) == NULL) {
			warn("malloc");
			goto done;
		}
		for (;;) {
			newbuf = realloc(buf, needed);
			if (newbuf == NULL) {
				warn("realloc");
				goto done;
			}
			buf = newbuf;
			st = sysctl(mib, 6, buf, &needed, NULL, 0);
			if (st == 0 || errno != ENOMEM)
				break;
			needed += needed / 8;
		}
		if (st < 0) {
			warn("sysctl(PF_ROUTE, NET_RT_FLAGS)");
			goto done;
		}
		lim = buf + needed;
	} else
		buf = lim = NULL;

	for (next = buf; next && next < lim; next += rtm->rtm_msglen) {
		int isrouter = 0, prbs = 0;

		rtm = (struct rt_msghdr *)(void *)next;
		sin = (struct sockaddr_in6 *)(rtm + 1);
		sdl = (struct sockaddr_dl *)((char *)sin +
		    ROUNDUP(sin->sin6_len));

		if (sdl->sdl_family != AF_LINK)
			continue;
		if (addr) {
			if (!IN6_ARE_ADDR_EQUAL(addr, &sin->sin6_addr))
				continue;
			found_entry = 1;
		} else if (IN6_IS_ADDR_MULTICAST(&sin->sin6_addr))
			continue;
		if (IN6_IS_ADDR_LINKLOCAL(&sin->sin6_addr) ||
		    IN6_IS_ADDR_MC_NODELOCAL(&sin->sin6_addr) ||
		    IN6_IS_ADDR_MC_LINKLOCAL(&sin->sin6_addr)) {
			if (sin->sin6_scope_id == 0)
				sin->sin6_scope_id = sdl->sdl_index;
		}
		if (getnameinfo((struct sockaddr *)sin, sin->sin6_len,
		    host_buf, sizeof(host_buf), NULL, 0,
		    NI_WITHSCOPEID | (nflag ? NI_NUMERICHOST : 0)) != 0)
			strlcpy(host_buf, "?", sizeof(host_buf));
		if (cflag) {
			if (rtm->rtm_flags & RTF_WASCLONED)
				delete(host_buf);
			continue;
		}
		gettimeofday(&time, 0);
		if (tflag)
			ts_print(&time);

		addrwidth = (int)strlen(host_buf);
		if (addrwidth < W_ADDR)
			addrwidth = W_ADDR;
		llwidth = (int)strlen(ether_str(sdl));
		if (W_ADDR + W_LL - addrwidth > llwidth)
			llwidth = W_ADDR + W_LL - addrwidth;
		ifname = if_indextoname(sdl->sdl_index, ifix_buf);
		if (!ifname)
			ifname = "?";
		ifwidth = (int)strlen(ifname);
		if (W_ADDR + W_LL + W_IF - addrwidth - llwidth > ifwidth)
			ifwidth = W_ADDR + W_LL + W_IF - addrwidth - llwidth;

		printf("%-*.*s %-*.*s %*.*s", addrwidth, addrwidth, host_buf,
		    llwidth, llwidth, ether_str(sdl), ifwidth, ifwidth, ifname);

		nbi = getnbrinfo(&sin->sin6_addr, sdl->sdl_index, 1);
		if (nbi) {
			if (nbi->expire > time.tv_sec)
				printf(" %-9.9s", sec2str(nbi->expire -
				    time.tv_sec));
			else if (nbi->expire == 0)
				printf(" %-9.9s", "permanent");
			else
				printf(" %-9.9s", "expired");
			switch (nbi->state) {
			case ND6_LLINFO_NOSTATE:
				printf(" N");
				break;
			case ND6_LLINFO_INCOMPLETE:
				printf(" I");
				break;
			case ND6_LLINFO_REACHABLE:
				printf(" R");
				break;
			case ND6_LLINFO_STALE:
				printf(" S");
				break;
			case ND6_LLINFO_DELAY:
				printf(" D");
				break;
			case ND6_LLINFO_PROBE:
				printf(" P");
				break;
			default:
				printf(" ?");
				break;
			}
			isrouter = nbi->isrouter;
			prbs = (int)nbi->asked;
		} else {
			warnx("failed to get neighbor information");
			printf("  ");
		}
		putchar(' ');

		if ((rtm->rtm_addrs & RTA_NETMASK) == 0) {
			snprintf(flgbuf, sizeof(flgbuf), "%s%s",
			    isrouter ? "R" : "",
			    (rtm->rtm_flags & RTF_ANNOUNCE) ? "p" : "");
		} else {
			sin = (struct sockaddr_in6 *)(sdl->sdl_len +
			    (char *)sdl);
			snprintf(flgbuf, sizeof(flgbuf), "%s%s%s%s",
			    isrouter ? "R" : "",
			    !IN6_IS_ADDR_UNSPECIFIED(&sin->sin6_addr) ? "P" : "",
			    (sin->sin6_len != sizeof(struct sockaddr_in6)) ?
			    "W" : "",
			    (rtm->rtm_flags & RTF_ANNOUNCE) ? "p" : "");
		}
		printf(" %-4.4s", flgbuf);
		if (prbs)
			printf(" %4d", prbs);
		printf("\n");
	}
done:
	free(buf);
	if (repeat) {
		printf("\n");
		sleep((unsigned)repeat);
		goto again;
	}
}

static void
dump_ext(struct in6_addr *addr)
{
	int mib[6];
	size_t needed;
	char *lim, *buf = NULL, *newbuf, *next;
	struct rt_msghdr_ext *ertm = NULL;
	struct sockaddr_in6 *sin;
	struct sockaddr_dl *sdl;
	struct in6_nbrinfo *nbi;
	struct timeval time;
	int addrwidth, llwidth, ifwidth;
	char flgbuf[8];
	char *ifname;
	int st;

	if (!tflag && !cflag) {
		printf("%-*.*s %-*.*s %*.*s %-9.9s %-9.9s %2s %4s %4s",
		    W_ADDR, W_ADDR, "Neighbor", W_LL, W_LL,
		    "Linklayer Address", W_IF, W_IF, "Netif", "Expire(O)",
		    "Expire(I)", "St", "Flgs", "Prbs");
		if (xflag)
			printf(" %-7.7s %-7.7s %-7.7s", "RSSI", "LQM", "NPM");
		printf("\n");
	}
again:
	mib[0] = CTL_NET;
	mib[1] = PF_ROUTE;
	mib[2] = 0;
	mib[3] = AF_INET6;
	mib[4] = NET_RT_DUMPX_FLAGS;
	mib[5] = RTF_LLINFO;
	if (sysctl(mib, 6, NULL, &needed, NULL, 0) < 0) {
		warn("sysctl(PF_ROUTE estimate)");
		goto done;
	}
	if (needed > 0) {
		if ((buf = malloc(needed)) == NULL) {
			warn("malloc");
			goto done;
		}
		for (;;) {
			newbuf = realloc(buf, needed);
			if (newbuf == NULL) {
				warn("realloc");
				goto done;
			}
			buf = newbuf;
			st = sysctl(mib, 6, buf, &needed, NULL, 0);
			if (st == 0 || errno != ENOMEM)
				break;
			needed += needed / 8;
		}
		if (st < 0) {
			warn("sysctl(PF_ROUTE, NET_RT_DUMPX_FLAGS)");
			goto done;
		}
		lim = buf + needed;
	} else
		buf = lim = NULL;

	for (next = buf; next && next < lim; next += ertm->rtm_msglen) {
		int isrouter = 0, prbs = 0;

		ertm = (struct rt_msghdr_ext *)(void *)next;
		sin = (struct sockaddr_in6 *)(ertm + 1);
		sdl = (struct sockaddr_dl *)((char *)sin +
		    ROUNDUP(sin->sin6_len));

		if (sdl->sdl_family != AF_LINK)
			continue;
		if (addr) {
			if (!IN6_ARE_ADDR_EQUAL(addr, &sin->sin6_addr))
				continue;
			found_entry = 1;
		} else if (IN6_IS_ADDR_MULTICAST(&sin->sin6_addr))
			continue;
		if (IN6_IS_ADDR_LINKLOCAL(&sin->sin6_addr) ||
		    IN6_IS_ADDR_MC_NODELOCAL(&sin->sin6_addr) ||
		    IN6_IS_ADDR_MC_LINKLOCAL(&sin->sin6_addr)) {
			if (sin->sin6_scope_id == 0)
				sin->sin6_scope_id = sdl->sdl_index;
		}
		if (getnameinfo((struct sockaddr *)sin, sin->sin6_len,
		    host_buf, sizeof(host_buf), NULL, 0,
		    NI_WITHSCOPEID | (nflag ? NI_NUMERICHOST : 0)) != 0)
			strlcpy(host_buf, "?", sizeof(host_buf));
		if (cflag) {
			if (ertm->rtm_flags & RTF_WASCLONED)
				delete(host_buf);
			continue;
		}
		gettimeofday(&time, 0);
		if (tflag)
			ts_print(&time);

		addrwidth = (int)strlen(host_buf);
		if (addrwidth < W_ADDR)
			addrwidth = W_ADDR;
		llwidth = (int)strlen(ether_str(sdl));
		if (W_ADDR + W_LL - addrwidth > llwidth)
			llwidth = W_ADDR + W_LL - addrwidth;
		ifname = if_indextoname(sdl->sdl_index, ifix_buf);
		if (!ifname)
			ifname = "?";
		ifwidth = (int)strlen(ifname);
		if (W_ADDR + W_LL + W_IF - addrwidth - llwidth > ifwidth)
			ifwidth = W_ADDR + W_LL + W_IF - addrwidth - llwidth;

		printf("%-*.*s %-*.*s %*.*s", addrwidth, addrwidth, host_buf,
		    llwidth, llwidth, ether_str(sdl), ifwidth, ifwidth, ifname);

		if (ertm->rtm_ri.ri_refcnt == 0 ||
		    ertm->rtm_ri.ri_snd_expire == 0)
			printf(" %-9.9s", "(none)");
		else if (ertm->rtm_ri.ri_snd_expire > (uint64_t)time.tv_sec)
			printf(" %-9.9s",
			    sec2str((time_t)(ertm->rtm_ri.ri_snd_expire -
			    time.tv_sec)));
		else
			printf(" %-9.9s", "expired");

		if (ertm->rtm_ri.ri_refcnt == 0 ||
		    ertm->rtm_ri.ri_rcv_expire == 0)
			printf(" %-9.9s", "(none)");
		else if (ertm->rtm_ri.ri_rcv_expire > (uint64_t)time.tv_sec)
			printf(" %-9.9s",
			    sec2str((time_t)(ertm->rtm_ri.ri_rcv_expire -
			    time.tv_sec)));
		else
			printf(" %-9.9s", "expired");

		nbi = getnbrinfo(&sin->sin6_addr, sdl->sdl_index, 1);
		if (nbi) {
			switch (nbi->state) {
			case ND6_LLINFO_NOSTATE:
				printf(" N");
				break;
			case ND6_LLINFO_INCOMPLETE:
				printf(" I");
				break;
			case ND6_LLINFO_REACHABLE:
				printf(" R");
				break;
			case ND6_LLINFO_STALE:
				printf(" S");
				break;
			case ND6_LLINFO_DELAY:
				printf(" D");
				break;
			case ND6_LLINFO_PROBE:
				printf(" P");
				break;
			default:
				printf(" ?");
				break;
			}
			isrouter = nbi->isrouter;
			prbs = (int)nbi->asked;
		} else {
			warnx("failed to get neighbor information");
			printf("  ");
		}
		putchar(' ');

		if ((ertm->rtm_addrs & RTA_NETMASK) == 0) {
			snprintf(flgbuf, sizeof(flgbuf), "%s%s",
			    isrouter ? "R" : "",
			    (ertm->rtm_flags & RTF_ANNOUNCE) ? "p" : "");
		} else {
			sin = (struct sockaddr_in6 *)(sdl->sdl_len +
			    (char *)sdl);
			snprintf(flgbuf, sizeof(flgbuf), "%s%s%s%s",
			    isrouter ? "R" : "",
			    !IN6_IS_ADDR_UNSPECIFIED(&sin->sin6_addr) ? "P" : "",
			    (sin->sin6_len != sizeof(struct sockaddr_in6)) ?
			    "W" : "",
			    (ertm->rtm_flags & RTF_ANNOUNCE) ? "p" : "");
		}
		printf(" %-4.4s", flgbuf);
		if (prbs)
			printf(" %4d", prbs);
		if (xflag) {
			if (!prbs)
				printf(" %-4.4s", "none");
			if (ertm->rtm_ri.ri_rssi != IFNET_RSSI_UNKNOWN)
				printf(" %7d", ertm->rtm_ri.ri_rssi);
			else
				printf(" %-7.7s", "unknown");
			switch (ertm->rtm_ri.ri_lqm) {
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
				printf(" %7d", ertm->rtm_ri.ri_lqm);
				break;
			}
			switch (ertm->rtm_ri.ri_npm) {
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
				printf(" %7d", ertm->rtm_ri.ri_npm);
				break;
			}
		}
		printf("\n");
	}
done:
	free(buf);
	if (repeat) {
		printf("\n");
		sleep((unsigned)repeat);
		goto again;
	}
}

static int
ndp_ether_aton(char *a, u_char *n)
{
	int i, o[6];

	i = sscanf(a, "%x:%x:%x:%x:%x:%x", &o[0], &o[1], &o[2], &o[3],
	    &o[4], &o[5]);
	if (i != 6) {
		fprintf(stderr, "ndp: invalid Ethernet address '%s'\n", a);
		return 1;
	}
	for (i = 0; i < 6; i++)
		n[i] = o[i];
	return 0;
}

static int
set(int argc, char **argv)
{
	struct sockaddr_in6 *sin = &sin_m;
	struct sockaddr_dl *sdl;
	struct rt_msghdr *rtm = &m_rtmsg.m_rtm;
	struct addrinfo hints, *res = NULL;
	int gai_error;
	u_char *ea;
	char *host = argv[0], *eaddr = argv[1];

	if (getsocket() == -1)
		return EX_OSERR;
	argc -= 2;
	argv += 2;
	sdl_m = blank_sdl;
	sin_m = blank_sin;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET6;
	gai_error = getaddrinfo(host, NULL, &hints, &res);
	if (gai_error) {
		fprintf(stderr, "ndp: %s: %s\n", host,
		    gai_strerror(gai_error));
		return 1;
	}
	sin->sin6_addr = ((struct sockaddr_in6 *)res->ai_addr)->sin6_addr;
	freeaddrinfo(res);

	ea = (u_char *)LLADDR(&sdl_m);
	if (ndp_ether_aton(eaddr, ea) == 0)
		sdl_m.sdl_alen = 6;
	flags = expire_time = 0;
	while (argc-- > 0) {
		if (strncmp(argv[0], "temp", 4) == 0) {
			struct timeval time;

			gettimeofday(&time, 0);
			expire_time = (int)(time.tv_sec + 20 * 60);
		} else if (strncmp(argv[0], "proxy", 5) == 0)
			flags |= RTF_ANNOUNCE;
		argv++;
	}
	if (rtmsg(RTM_GET) < 0) {
		perror(host);
		return 1;
	}
	sin = (struct sockaddr_in6 *)(rtm + 1);
	sdl = (struct sockaddr_dl *)(ROUNDUP(sin->sin6_len) + (char *)sin);
	if (IN6_ARE_ADDR_EQUAL(&sin->sin6_addr, &sin_m.sin6_addr)) {
		if (sdl->sdl_family == AF_LINK &&
		    (rtm->rtm_flags & RTF_LLINFO) &&
		    !(rtm->rtm_flags & RTF_GATEWAY)) {
			switch (sdl->sdl_type) {
			case IFT_ETHER:
			case IFT_FDDI:
			case IFT_ISO88023:
			case IFT_ISO88024:
			case IFT_ISO88025:
				goto overwrite;
			}
		}
		fprintf(stderr, "set: cannot configure a new entry\n");
		return 1;
	}

overwrite:
	if (sdl->sdl_family != AF_LINK) {
		printf("cannot intuit interface index and type for %s\n",
		    host);
		return 1;
	}
	sdl_m.sdl_type = sdl->sdl_type;
	sdl_m.sdl_index = sdl->sdl_index;
	return rtmsg(RTM_ADD);
}

static void
get(char *host)
{
	struct sockaddr_in6 *sin = &sin_m;
	struct addrinfo hints, *res = NULL;
	int gai_error;

	sin_m = blank_sin;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET6;
	gai_error = getaddrinfo(host, NULL, &hints, &res);
	if (gai_error) {
		fprintf(stderr, "ndp: %s: %s\n", host,
		    gai_strerror(gai_error));
		return;
	}
	sin->sin6_addr = ((struct sockaddr_in6 *)res->ai_addr)->sin6_addr;
	freeaddrinfo(res);
	dump(&sin->sin6_addr);
	if (found_entry == 0) {
		getnameinfo((struct sockaddr *)sin, sin->sin6_len, host_buf,
		    sizeof(host_buf), NULL, 0, NI_WITHSCOPEID |
		    (nflag ? NI_NUMERICHOST : 0));
		printf("%s (%s) -- no entry\n", host, host_buf);
		exit(1);
	}
}

static int
delete(char *host)
{
	struct sockaddr_in6 *sin = &sin_m;
	struct rt_msghdr *rtm = &m_rtmsg.m_rtm;
	struct sockaddr_dl *sdl;
	struct addrinfo hints, *res = NULL;
	int gai_error;

	if (getsocket() == -1)
		return EX_OSERR;
	sin_m = blank_sin;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET6;
	gai_error = getaddrinfo(host, NULL, &hints, &res);
	if (gai_error) {
		fprintf(stderr, "ndp: %s: %s\n", host,
		    gai_strerror(gai_error));
		return 1;
	}
	sin->sin6_addr = ((struct sockaddr_in6 *)res->ai_addr)->sin6_addr;
	freeaddrinfo(res);
	if (rtmsg(RTM_GET) < 0) {
		perror(host);
		return 1;
	}
	sin = (struct sockaddr_in6 *)(rtm + 1);
	sdl = (struct sockaddr_dl *)(ROUNDUP(sin->sin6_len) + (char *)sin);
	if (IN6_ARE_ADDR_EQUAL(&sin->sin6_addr, &sin_m.sin6_addr)) {
		if (sdl->sdl_family == AF_LINK &&
		    (rtm->rtm_flags & RTF_LLINFO) &&
		    !(rtm->rtm_flags & RTF_GATEWAY))
			goto delete;
		fprintf(stderr, "delete: cannot delete non-NDP entry\n");
		return 1;
	}

delete:
	if (sdl->sdl_family != AF_LINK) {
		printf("cannot locate %s\n", host);
		return 1;
	}
	if (rtmsg(RTM_DELETE) == 0) {
		struct sockaddr_in6 s6 = *sin;

		getnameinfo((struct sockaddr *)&s6, s6.sin6_len, host_buf,
		    sizeof(host_buf), NULL, 0,
		    NI_WITHSCOPEID | (nflag ? NI_NUMERICHOST : 0));
		printf("%s (%s) deleted\n", host, host_buf);
	}
	return 0;
}

static int
file(char *name)
{
	FILE *fp;
	int i, retval;
	char line[100], arg[5][50], *args[5];

	if ((fp = fopen(name, "r")) == NULL) {
		fprintf(stderr, "ndp: cannot open %s\n", name);
		exit(1);
	}
	args[0] = &arg[0][0];
	args[1] = &arg[1][0];
	args[2] = &arg[2][0];
	args[3] = &arg[3][0];
	args[4] = &arg[4][0];
	retval = 0;
	while (fgets(line, 100, fp) != NULL) {
		i = sscanf(line, "%s %s %s %s %s", arg[0], arg[1], arg[2],
		    arg[3], arg[4]);
		if (i < 2) {
			fprintf(stderr, "ndp: bad line: %s\n", line);
			retval = 1;
			continue;
		}
		if (set(i, args))
			retval = 1;
	}
	fclose(fp);
	return retval;
}

static int
rtmsg(int cmd)
{
	static int seq;
	int rlen, l;
	struct rt_msghdr *rtm = &m_rtmsg.m_rtm;
	char *cp = m_rtmsg.m_space;

	errno = 0;
	if (cmd == RTM_DELETE)
		goto doit;
	memset(&m_rtmsg, 0, sizeof(m_rtmsg));
	rtm->rtm_flags = flags;
	rtm->rtm_version = RTM_VERSION;

	switch (cmd) {
	default:
		fprintf(stderr, "ndp: internal wrong cmd\n");
		exit(1);
	case RTM_ADD:
		rtm->rtm_addrs |= RTA_GATEWAY;
		rtm->rtm_rmx.rmx_expire = expire_time;
		rtm->rtm_inits = RTV_EXPIRE;
		rtm->rtm_flags |= (RTF_HOST | RTF_STATIC);
		if (rtm->rtm_flags & RTF_ANNOUNCE) {
			rtm->rtm_flags &= ~RTF_HOST;
			rtm->rtm_addrs |= RTA_NETMASK;
		}
		/* FALLTHROUGH */
	case RTM_GET:
		rtm->rtm_addrs |= RTA_DST;
	}
#define NEXTADDR(w, s) \
	if (rtm->rtm_addrs & (w)) { \
		memcpy(cp, &(s), sizeof(s)); cp += sizeof(s); \
	}
	NEXTADDR(RTA_DST, sin_m);
	NEXTADDR(RTA_GATEWAY, sdl_m);
	memset(&so_mask.sin6_addr, 0xff, sizeof(so_mask.sin6_addr));
	NEXTADDR(RTA_NETMASK, so_mask);
#undef NEXTADDR
	rtm->rtm_msglen = cp - (char *)&m_rtmsg;
doit:
	l = rtm->rtm_msglen;
	rtm->rtm_seq = ++seq;
	rtm->rtm_type = cmd;
	if ((rlen = (int)write(s, (char *)&m_rtmsg, (size_t)l)) < 0) {
		if (errno != ESRCH || cmd != RTM_DELETE) {
			perror("writing to routing socket");
			return -1;
		}
	}
	do {
		l = (int)read(s, (char *)&m_rtmsg, sizeof(m_rtmsg));
	} while (l > 0 && (rtm->rtm_seq != seq || rtm->rtm_pid != pid));
	if (l < 0)
		fprintf(stderr, "ndp: read from routing socket: %s\n",
		    strerror(errno));
	return 0;
}

static void
ifinfo(int argc, char **argv)
{
	struct in6_ndireq nd;
	int i, fd, found = 0;
	char *ifname = NULL;
	uint32_t newflags;
	struct ifaddrs *ifap = NULL, *ifa;
	const char *last_ifname = NULL;

	if ((fd = socket(AF_INET6, SOCK_DGRAM, 0)) < 0) {
		perror("ndp: socket");
		goto done;
	}
	if (getifaddrs(&ifap) != 0) {
		perror("getifaddrs");
		goto done;
	}

	if (argc > 0) {
		if (strcmp(argv[0], "nud") == 0 ||
		    strcmp(argv[0], "proxy_prefixes") == 0 ||
		    strcmp(argv[0], "disabled") == 0 ||
		    strcmp(argv[0], "insecure") == 0 ||
		    strcmp(argv[0], "replicated") == 0) {
			fprintf(stderr, "ndp: cannot apply flag '%s' to all "
			    "interfaces\n", argv[0]);
			goto done;
		}
		ifname = argv[0];
	}

	for (ifa = ifap; ifa; ifa = ifa->ifa_next) {
		if (ifname != NULL && strcmp(ifa->ifa_name, ifname) != 0)
			continue;
		if (last_ifname != NULL &&
		    strcmp(ifa->ifa_name, last_ifname) == 0)
			continue;
		last_ifname = ifa->ifa_name;
		found = 1;

		memset(&nd, 0, sizeof(nd));
		strlcpy(nd.ifname, last_ifname, sizeof(nd.ifname));
		if (ioctl(fd, SIOCGIFINFO_IN6, (caddr_t)&nd) < 0) {
			if (ifname != NULL) {
				perror("ioctl (SIOCGIFINFO_IN6)");
				goto done;
			}
			continue;
		}

		if (ifname != NULL && argc > 0) {
#define ND nd.ndi
			newflags = ND.flags;
			for (i = 1; i < argc; i++) {
				int clear = 0;
				char *cp = argv[i];

				if (*cp == '-') {
					clear = 1;
					cp++;
				}
#define SETFLAG(nm, f) \
	do { \
		if (strcmp(cp, (nm)) == 0) { \
			if (clear) \
				newflags &= ~(f); \
			else \
				newflags |= (f); \
		} \
	} while (0)
				SETFLAG("nud", ND6_IFF_PERFORMNUD);
				SETFLAG("proxy_prefixes",
				    ND6_IFF_PROXY_PREFIXES);
				SETFLAG("disabled", ND6_IFF_IFDISABLED);
				SETFLAG("insecure", ND6_IFF_INSECURE);
				SETFLAG("replicated", ND6_IFF_REPLICATED);
#undef SETFLAG
				ND.flags = newflags;
				if (ioctl(fd, SIOCSIFINFO_FLAGS,
				    (caddr_t)&nd) < 0) {
					perror("ioctl(SIOCSIFINFO_FLAGS)");
					exit(1);
				}
			}
		}

		if (ifname == NULL)
			printf("\n%s:\n", last_ifname);

		printf("linkmtu=%u", ND.linkmtu);
		printf(", curhlim=%u", ND.chlim);
		printf(", basereachable=%ds%dms", ND.basereachable / 1000,
		    ND.basereachable % 1000);
		printf(", reachable=%ds", ND.reachable);
		printf(", retrans=%ds%dms", ND.retrans / 1000,
		    ND.retrans % 1000);
		if (ND.flags) {
			printf("\nFlags: 0x%x ", ND.flags);
			if ((ND.flags & ND6_IFF_IFDISABLED) != 0)
				printf("IFDISABLED ");
			if ((ND.flags & ND6_IFF_INSECURE) != 0)
				printf("INSECURE ");
			if ((ND.flags & ND6_IFF_PERFORMNUD) != 0)
				printf("PERFORMNUD ");
			if ((ND.flags & ND6_IFF_PROXY_PREFIXES) != 0)
				printf("PROXY_PREFIXES ");
			if ((ND.flags & ND6_IFF_REPLICATED) != 0)
				printf("REPLICATED ");
			if ((ND.flags & ND6_IFF_DAD) != 0)
				printf("DAD ");
		}
		putc('\n', stdout);
#undef ND
	}
	if (ifname != NULL && !found) {
		memset(&nd, 0, sizeof(nd));
		strlcpy(nd.ifname, ifname, sizeof(nd.ifname));
		if (ioctl(fd, SIOCGIFINFO_IN6, (caddr_t)&nd) < 0) {
			perror("ioctl (SIOCGIFINFO_IN6)");
			exit(1);
		}
	}
done:
	freeifaddrs(ifap);
	if (fd >= 0)
		close(fd);
}

static void
rtrlist(void)
{
	int mib[] = { CTL_NET, PF_INET6, IPPROTO_ICMPV6, ICMPV6CTL_ND6_DRLIST };
	char *buf;
	struct in6_defrouter *p, *ep;
	size_t l;
	struct timeval time;

	if (sysctl(mib, sizeof(mib) / sizeof(mib[0]), NULL, &l, NULL, 0) < 0) {
		warn("sysctl(ICMPV6CTL_ND6_DRLIST)");
		return;
	}
	buf = malloc(l);
	if (buf == NULL) {
		warn("not enough core");
		return;
	}
	if (sysctl(mib, sizeof(mib) / sizeof(mib[0]), buf, &l, NULL, 0) < 0) {
		warn("sysctl(ICMPV6CTL_ND6_DRLIST)");
		goto done;
	}

	ep = (struct in6_defrouter *)(buf + l);
	for (p = (struct in6_defrouter *)(void *)buf; p < ep; p++) {
		int rtpref;

		if (getnameinfo((struct sockaddr *)&p->rtaddr,
		    p->rtaddr.sin6_len, host_buf, sizeof(host_buf), NULL, 0,
		    NI_WITHSCOPEID | (nflag ? NI_NUMERICHOST : 0)) != 0)
			strlcpy(host_buf, "?", sizeof(host_buf));

		printf("%s if=%s", host_buf,
		    if_indextoname(p->if_index, ifix_buf));
		printf(", flags=%s%s%s%s%s",
		    p->stateflags & NDDRF_IFSCOPE ? "I" : "",
		    p->flags & ND_RA_FLAG_MANAGED ? "M" : "",
		    p->flags & ND_RA_FLAG_OTHER ? "O" : "",
		    p->stateflags & NDDRF_STATIC ? "S" : "",
		    p->stateflags & NDDRF_INSTALLED ? "T" : "");
		rtpref = ((p->flags & ND_RA_FLAG_RTPREF_MASK) >> 3) & 0xff;
		printf(", pref=%s", rtpref_str[rtpref]);

		gettimeofday(&time, 0);
		if (p->expire == 0)
			printf(", expire=Never\n");
		else
			printf(", expire=%s\n",
			    sec2str((time_t)(p->expire - time.tv_sec)));
	}
done:
	free(buf);
}

static void
plist(void)
{
	int mib[] = { CTL_NET, PF_INET6, IPPROTO_ICMPV6, ICMPV6CTL_ND6_PRLIST };
	char *buf;
	struct in6_prefix *p, *ep, *n;
	struct sockaddr_in6 *advrtr;
	size_t l;
	struct timeval time;
	const int niflags = NI_NUMERICHOST | NI_WITHSCOPEID;
	int ninflags = (nflag ? NI_NUMERICHOST : 0) | NI_WITHSCOPEID;
	char namebuf[NI_MAXHOST];

	if (sysctl(mib, sizeof(mib) / sizeof(mib[0]), NULL, &l, NULL, 0) < 0) {
		warn("sysctl(ICMPV6CTL_ND6_PRLIST)");
		return;
	}
	buf = malloc(l);
	if (buf == NULL) {
		warn("not enough core");
		return;
	}
	if (sysctl(mib, sizeof(mib) / sizeof(mib[0]), buf, &l, NULL, 0) < 0) {
		warn("sysctl(ICMPV6CTL_ND6_PRLIST)");
		goto done;
	}

	ep = (struct in6_prefix *)(buf + l);
	for (p = (struct in6_prefix *)(void *)buf; p < ep; p = n) {
		advrtr = (struct sockaddr_in6 *)(p + 1);

		if ((uintptr_t)&advrtr[p->advrtrs] > (uintptr_t)(buf + l)) {
			warnx("plist: truncated data");
			break;
		}
		n = (struct in6_prefix *)&advrtr[p->advrtrs];

		if (getnameinfo((struct sockaddr *)&p->prefix,
		    p->prefix.sin6_len, namebuf, sizeof(namebuf),
		    NULL, 0, niflags) != 0)
			strlcpy(namebuf, "?", sizeof(namebuf));
		printf("%s/%d if=%s\n", namebuf, p->prefixlen,
		    if_indextoname(p->if_index, ifix_buf));

		gettimeofday(&time, 0);
		printf("flags=%s%s%s%s%s%s%s",
		    p->raflags.autonomous ? "A" : "",
		    (p->flags & NDPRF_DETACHED) != 0 ? "D" : "",
		    (p->flags & NDPRF_IFSCOPE) != 0 ? "I" : "",
		    p->raflags.onlink ? "L" : "",
		    (p->flags & NDPRF_STATIC) != 0 ? "S" : "",
		    (p->flags & NDPRF_ONLINK) != 0 ? "O" : "",
		    (p->flags & NDPRF_PRPROXY) != 0 ? "Y" : "");
		if (p->vltime == ND6_INFINITE_LIFETIME)
			printf(" vltime=infinity");
		else
			printf(" vltime=%ld", (long)p->vltime);
		if (p->pltime == ND6_INFINITE_LIFETIME)
			printf(", pltime=infinity");
		else
			printf(", pltime=%ld", (long)p->pltime);
		if (p->expire == 0)
			printf(", expire=Never");
		else if (p->expire >= (u_long)time.tv_sec)
			printf(", expire=%s",
			    sec2str((time_t)(p->expire - time.tv_sec)));
		else
			printf(", expired");
		printf(", ref=%d", p->refcnt);
		printf("\n");
		if (p->advrtrs) {
			int j;
			struct sockaddr_in6 *sin6;

			sin6 = (struct sockaddr_in6 *)(p + 1);
			printf("  advertised by\n");
			for (j = 0; j < p->advrtrs; j++) {
				struct in6_nbrinfo *nbi;

				if ((uintptr_t)(sin6 + 1) >
				    (uintptr_t)(buf + l)) {
					warnx("plist: truncated advertiser "
					    "data");
					break;
				}
				if (getnameinfo((struct sockaddr *)sin6,
				    sin6->sin6_len, namebuf, sizeof(namebuf),
				    NULL, 0, ninflags) != 0)
					strlcpy(namebuf, "?",
					    sizeof(namebuf));
				printf("    %s", namebuf);

				nbi = getnbrinfo(&sin6->sin6_addr,
				    p->if_index, 0);
				if (nbi) {
					switch (nbi->state) {
					case ND6_LLINFO_REACHABLE:
					case ND6_LLINFO_STALE:
					case ND6_LLINFO_DELAY:
					case ND6_LLINFO_PROBE:
						printf(" (reachable)\n");
						break;
					default:
						printf(" (unreachable)\n");
						break;
					}
				} else {
					printf(" (no neighbor state)\n");
				}
				sin6++;
			}
		} else {
			printf("  No advertising router\n");
		}
	}
done:
	free(buf);
}

static void
rtilist(void)
{
#ifdef ICMPV6CTL_ND6_RTILIST
	int mib[] = { CTL_NET, PF_INET6, IPPROTO_ICMPV6,
	    ICMPV6CTL_ND6_RTILIST };
	char *buf;
	struct in6_route_info *p, *ep, *n;
	struct in6_defrouter *dr;
	size_t l;
	struct timeval time;

	if (sysctl(mib, sizeof(mib) / sizeof(mib[0]), NULL, &l, NULL, 0) < 0) {
		warn("sysctl(ICMPV6CTL_ND6_RTILIST)");
		return;
	}
	buf = malloc(l);
	if (buf == NULL) {
		warn("not enough core");
		return;
	}
	if (sysctl(mib, sizeof(mib) / sizeof(mib[0]), buf, &l, NULL, 0) < 0) {
		warn("sysctl(ICMPV6CTL_ND6_RTILIST)");
		goto done;
	}
	ep = (struct in6_route_info *)(buf + l);
	for (p = (struct in6_route_info *)(void *)buf; p < ep; p = n) {
		dr = (struct in6_defrouter *)(p + 1);
		if ((uintptr_t)&dr[p->defrtrs] > (uintptr_t)(buf + l)) {
			warnx("rtilist: truncated data");
			break;
		}
		n = (struct in6_route_info *)&dr[p->defrtrs];
		inet_ntop(AF_INET6, &p->prefix, host_buf, sizeof(host_buf));
		printf("prefix: %s/%d\n", host_buf, p->prefixlen);
		if (p->defrtrs) {
			int j;
			struct in6_defrouter *x = dr;

			printf("  routers:\n");
			for (j = 0; j < p->defrtrs; j++) {
				int rtpref;

				if ((uintptr_t)(x + 1) >
				    (uintptr_t)(buf + l)) {
					warnx("rtilist: truncated router "
					    "data");
					break;
				}
				if (getnameinfo((struct sockaddr *)&x->rtaddr,
				    x->rtaddr.sin6_len, host_buf,
				    sizeof(host_buf), NULL, 0,
				    NI_WITHSCOPEID | (nflag ?
				    NI_NUMERICHOST : 0)) != 0)
					strlcpy(host_buf, "?",
					    sizeof(host_buf));
				printf("    %s if=%s", host_buf,
				    if_indextoname(x->if_index, ifix_buf));
				rtpref = ((x->flags & ND_RA_FLAG_RTPREF_MASK)
				    >> 3) & 0xff;
				printf(", pref=%s", rtpref_str[rtpref]);
				gettimeofday(&time, 0);
				printf(", expires=%s\n", x->expire == 0 ?
				    "Never" : sec2str((time_t)(x->expire -
				    time.tv_sec)));
				x++;
			}
		}
	}
done:
	free(buf);
#else
	fprintf(stderr, "ndp: -z: ICMPV6CTL_ND6_RTILIST is not available "
	    "on this system\n");
#endif
}

static void
pfx_flush(void)
{
	char dummyif[IFNAMSIZ + 8];
	int fd;

	if ((fd = socket(AF_INET6, SOCK_DGRAM, 0)) < 0) {
		warn("socket");
		return;
	}
	strlcpy(dummyif, "lo0", sizeof(dummyif));
	if (ioctl(fd, SIOCSPFXFLUSH_IN6, (caddr_t)&dummyif) < 0)
		err(1, "ioctl(SIOCSPFXFLUSH_IN6)");
	close(fd);
}

static void
rtr_flush(void)
{
	char dummyif[IFNAMSIZ + 8];
	int fd;

	if ((fd = socket(AF_INET6, SOCK_DGRAM, 0)) < 0) {
		warn("socket");
		return;
	}
	strlcpy(dummyif, "lo0", sizeof(dummyif));
	if (ioctl(fd, SIOCSRTRFLUSH_IN6, (caddr_t)&dummyif) < 0)
		err(1, "ioctl(SIOCSRTRFLUSH_IN6)");
	close(fd);
}

static void
harmonize_rtr(void)
{
	char dummyif[IFNAMSIZ + 8];
	int fd;

	if ((fd = socket(AF_INET6, SOCK_DGRAM, 0)) < 0) {
		warn("socket");
		return;
	}
	strlcpy(dummyif, "lo0", sizeof(dummyif));
	if (ioctl(fd, SIOCSNDFLUSH_IN6, (caddr_t)&dummyif) < 0)
		err(1, "ioctl (SIOCSNDFLUSH_IN6)");
	close(fd);
}

static void
setdefif(char *ifname)
{
	struct in6_ndifreq ndifreq;
	unsigned int ifindex;
	int fd;

	if (strcasecmp(ifname, "delete") == 0)
		ifindex = 0;
	else {
		if ((ifindex = if_nametoindex(ifname)) == 0)
			err(1, "failed to resolve i/f index for %s", ifname);
	}
	if ((fd = socket(AF_INET6, SOCK_DGRAM, 0)) < 0) {
		warn("socket");
		return;
	}
	strlcpy(ndifreq.ifname, "lo0", sizeof(ndifreq.ifname));
	ndifreq.ifindex = ifindex;
	if (ioctl(fd, SIOCSDEFIFACE_IN6, (caddr_t)&ndifreq) < 0)
		err(1, "ioctl (SIOCSDEFIFACE_IN6)");
	close(fd);
}

static void
getdefif(void)
{
	struct in6_ndifreq ndifreq;
	char ifname[IFNAMSIZ + 8];
	int fd;

	if ((fd = socket(AF_INET6, SOCK_DGRAM, 0)) < 0) {
		warn("socket");
		return;
	}
	memset(&ndifreq, 0, sizeof(ndifreq));
	strlcpy(ndifreq.ifname, "lo0", sizeof(ndifreq.ifname));
	if (ioctl(fd, SIOCGDEFIFACE_IN6, (caddr_t)&ndifreq) < 0) {
		warn("ioctl(SIOCGDEFIFACE_IN6)");
		goto done;
	}
	if (ndifreq.ifindex == 0)
		printf("No default interface.\n");
	else {
		if (if_indextoname((unsigned int)ndifreq.ifindex, ifname) ==
		    NULL) {
			warnx("failed to resolve ifname for index %lu",
			    ndifreq.ifindex);
			goto done;
		}
		printf("ND default interface = %s\n", ifname);
	}
done:
	close(fd);
}

#define SYSCTL_CGA_PARAMETERS_BUFFER_SIZE \
	2 * (sizeof(size_t) + IN6_CGA_KEY_MAXSIZE) + \
	sizeof(struct in6_cga_prepare)

static int
read_cga_parameters(void)
{
	static char oldb[SYSCTL_CGA_PARAMETERS_BUFFER_SIZE];
	int error;
	struct in6_cga_nodecfg cfg;
	struct iovec *iov;
	const char *oldp, *finp;
	size_t oldn;
	unsigned int column;
	uint16_t u16;

	oldn = sizeof(oldb);
	error = sysctlbyname("net.inet6.send.cga_parameters", oldb, &oldn,
	    NULL, 0);
	if (error != 0) {
		warn("sysctlbyname");
		return EX_OSERR;
	}
	if (oldn == 0) {
		printf("No CGA parameters.\n");
		return 0;
	}
	oldp = oldb;
	finp = &oldb[oldn];
	memset(&cfg, 0, sizeof(cfg));
	if (oldp + sizeof(cfg.cga_prepare) > finp) {
		warn("format error[1]");
		return EX_OSERR;
	}
	memcpy(&cfg.cga_prepare, oldp, sizeof(cfg.cga_prepare));
	oldp += sizeof(cfg.cga_prepare);

	iov = &cfg.cga_pubkey;
	if (oldp + sizeof(u16) > finp) {
		warn("format error[2]");
		return EX_OSERR;
	}
	memcpy(&u16, oldp, sizeof(u16));
	oldp += sizeof(u16);
	iov->iov_len = u16;
	if (oldp + iov->iov_len > finp) {
		warn("format error[3]");
		return EX_OSERR;
	}
	iov->iov_base = (void *)oldp;
	oldp += iov->iov_len;
	if (oldp != finp) {
		warn("format error[4]");
		return EX_OSERR;
	}

	puts("Public Key:");
	finp = &iov->iov_base[iov->iov_len];
	column = 0;
	oldp = iov->iov_base;
	while (oldp < finp) {
		if (column++ != 0)
			putchar(':');
		printf("%02x", (unsigned char)*oldp++);
		if (column >= 32) {
			column = 0;
			puts("");
		}
	}
	if (column < 32)
		puts("");
	puts("");
	puts("Modifier:");
	oldp = (const char *)cfg.cga_prepare.cga_modifier.octets;
	finp = &oldp[sizeof(cfg.cga_prepare.cga_modifier.octets)];
	column = 0;
	while (oldp < finp) {
		if (column++ != 0)
			putchar(':');
		printf("%02x", (unsigned char)*oldp++);
	}
	puts("\n");
	printf("Security Level: %u\n", cfg.cga_prepare.cga_security_level);
	return 0;
}

static void
write_cga_parameters(const char *filename)
{
	static char newb[SYSCTL_CGA_PARAMETERS_BUFFER_SIZE];
	int error;
	FILE *fp;
	size_t oldn = 0, newn;

	fp = fopen(filename, "r");
	if (fp == NULL) {
		warn("opening '%s' for reading.", filename);
		return;
	}
	newn = fread(newb, 1, sizeof(newb), fp);
	if (feof(fp) == 0) {
		warn("parameters too large");
		fclose(fp);
		return;
	}
	if (fclose(fp) != 0) {
		warn("closing file.");
		return;
	}
	error = sysctlbyname("net.inet6.send.cga_parameters", NULL, &oldn,
	    newb, newn);
	if (error != 0)
		warn("sysctlbyname");
}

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
		printf("%s%.*s", first ? "" : ",", (int)(bits - name), name);
		first = 0;
	}
	putchar('>');
}
