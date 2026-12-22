/* SPDX-License-Identifier: MPL-2.0
 * B98 diagnostic: raw routing-socket RTM_CHANGE on a missing host route
 * and RTM_GET with truncated vs full netmask. Prints DIAG lines; used to
 * pin guest-kernel vs host-kernel differences found by B98-route-probe.
 * Restores any mtu it touches and removes any route it creates.
 */
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/types.h>

#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define ROUNDUP(a) \
	((a) > 0 ? (1 + (((a) - 1) | (sizeof(uint32_t) - 1))) : sizeof(uint32_t))
#define DADDR "192.0.2.99"

static int sfd;
static int seq;

static void
mkmsg(struct rt_msghdr *rtm, char *buf, int type, int flags,
    struct sockaddr_in *dst, struct sockaddr_in *mask, int masklen,
    struct sockaddr_in *gate, u_long inits, u_long mtu)
{
	char *cp = buf + sizeof(*rtm);
	int l;

	memset(rtm, 0, sizeof(*rtm));
	memset(buf + sizeof(*rtm), 0, 512 - sizeof(*rtm));
	rtm->rtm_type = (u_char)type;
	rtm->rtm_flags = flags;
	rtm->rtm_version = RTM_VERSION;
	rtm->rtm_seq = ++seq;
	rtm->rtm_inits = inits;
	rtm->rtm_rmx.rmx_mtu = mtu;
	rtm->rtm_addrs = RTA_DST;
	if (gate != NULL)
		rtm->rtm_addrs |= RTA_GATEWAY;
	if (mask != NULL)
		rtm->rtm_addrs |= RTA_NETMASK;
	memcpy(cp, dst, ROUNDUP(dst->sin_len));
	cp += ROUNDUP(dst->sin_len);
	if (gate != NULL) {
		memcpy(cp, gate, ROUNDUP(gate->sin_len));
		cp += ROUNDUP(gate->sin_len);
	}
	if (mask != NULL) {
		struct sockaddr_in tmpmask = *mask;

		l = masklen > 0 ? masklen : mask->sin_len;
		tmpmask.sin_len = (u_char)l;
		memcpy(cp, &tmpmask, l);
		if ((l % 4) != 0)
			memset(cp + l, 0, (4 - (l % 4)));
		cp += ROUNDUP(l);
	}
	rtm->rtm_msglen = (u_short)(cp - buf);
	rtm->rtm_pid = getpid();
}

static int
xsend(struct rt_msghdr *rtm, char *buf)
{
	int myseq = rtm->rtm_seq;
	struct pollfd pfd;
	int r;

	errno = 0;
	r = (int)write(sfd, buf, rtm->rtm_msglen);
	if (r < 0)
		return -errno;
	if (rtm->rtm_type == RTM_GET) {
		for (;;) {
			char rbuf[2048];
			ssize_t n;
			struct rt_msghdr *rrm = (struct rt_msghdr *)(void *)rbuf;

			pfd.fd = sfd;
			pfd.events = POLLIN;
			if (poll(&pfd, 1, 2000) <= 0)
				return -9999;
			n = read(sfd, rbuf, sizeof(rbuf));
			if (n < 0)
				return -errno;
			if (rrm->rtm_seq == myseq) {
				memcpy(rtm, rrm, sizeof(*rtm));
				memcpy(buf + sizeof(*rtm), rbuf + sizeof(*rtm),
				    (size_t)n - sizeof(*rtm));
				return (int)n;
			}
		}
	}
	return r;
}

static void
parse_reply(struct rt_msghdr *rtm, char *buf, char *dststr, char *maskstr,
    char *gatestr)
{
	char *cp = buf + sizeof(*rtm);
	int i;

	strlcpy(dststr, "none", 64);
	strlcpy(maskstr, "none", 64);
	strlcpy(gatestr, "none", 64);
	for (i = 1; i; i <<= 1) {
		if ((rtm->rtm_addrs & i) != 0) {
			struct sockaddr *sa = (struct sockaddr *)(void *)cp;
			struct sockaddr_in *sin =
			    (struct sockaddr_in *)(void *)sa;
			const char *p = NULL;
			char tmp[64];

			if (sa->sa_family == AF_INET &&
			    inet_ntop(AF_INET, &sin->sin_addr, tmp,
			    sizeof(tmp)) != NULL) {
				int zero = (sin->sin_addr.s_addr == 0);

				p = zero ? "default" : tmp;
			}
			if (p != NULL) {
				if (i == RTA_DST)
					strlcpy(dststr, p, 64);
				else if (i == RTA_NETMASK)
					strlcpy(maskstr, p, 64);
				else if (i == RTA_GATEWAY)
					strlcpy(gatestr, p, 64);
			}
			cp += ROUNDUP(sa->sa_len);
			if (cp > buf + rtm->rtm_msglen)
				break;
		}
	}
}

static void
do_get(const char *label, struct sockaddr_in *dst,
    struct sockaddr_in *mask, int masklen)
{
	static char buf[512];
	struct rt_msghdr *rtm = (struct rt_msghdr *)(void *)buf;
	char d[64], m[64], g[64];
	int r;

	mkmsg(rtm, buf, RTM_GET, 0, dst, mask, masklen, NULL, 0, 0);
	r = xsend(rtm, buf);
	if (r < 0) {
		printf("DIAG %s err=%s\n", label, strerror(-r));
		return;
	}
	parse_reply(rtm, buf, d, m, g);
	printf("DIAG %s dst=%s mask=%s gate=%s mtu=%lu errno=%d\n", label, d, m,
	    g, (unsigned long)rtm->rtm_rmx.rmx_mtu, rtm->rtm_errno);
	fflush(stdout);
}

static int
do_change(const char *label, struct sockaddr_in *dst, u_long mtu)
{
	static char buf[512];
	struct rt_msghdr *rtm = (struct rt_msghdr *)(void *)buf;
	int r;

	mkmsg(rtm, buf, RTM_CHANGE, RTF_UP | RTF_HOST | RTF_STATIC | RTF_GATEWAY,
	    dst, NULL, 0, NULL, RTV_MTU, mtu);
	r = xsend(rtm, buf);
	printf("DIAG %s write=%d errno=%s\n", label, r,
	    r < 0 ? strerror(-r) : "ok");
	fflush(stdout);
	return r;
}

static void
do_delete(struct sockaddr_in *dst, struct sockaddr_in *gate)
{
	static char buf[512];
	struct rt_msghdr *rtm = (struct rt_msghdr *)(void *)buf;
	int r;

	mkmsg(rtm, buf, RTM_DELETE, RTF_UP | RTF_HOST | RTF_STATIC, dst, NULL, 0,
	    gate, 0, 0);
	r = xsend(rtm, buf);
	printf("DIAG delete gate=%s write=%d errno=%s\n",
	    gate != NULL ? "yes" : "no", r, r < 0 ? strerror(-r) : "ok");
	fflush(stdout);
}

static void
mkin(struct sockaddr_in *sin, const char *ip)
{
	memset(sin, 0, sizeof(*sin));
	sin->sin_family = AF_INET;
	sin->sin_len = sizeof(*sin);
	inet_pton(AF_INET, ip, &sin->sin_addr);
}

int
main(void)
{
	struct sockaddr_in dst, gate, ndst, nmask;

	sfd = socket(PF_ROUTE, SOCK_RAW, 0);
	if (sfd < 0) {
		printf("DIAG socket err=%s\n", strerror(errno));
		printf("DIAG-DONE\n");
		return 0;
	}
	mkin(&dst, DADDR);
	mkin(&gate, "127.0.0.1");
	mkin(&ndst, "127.0.0.0");
	mkin(&nmask, "255.0.0.0");
	do_delete(&dst, &gate);
	do_get("getbefore", &dst, NULL, 0);
	do_change("chgmissing1400", &dst, 1400);
	do_get("getafter", &dst, NULL, 0);
	do_change("restore1500", &dst, 1500);
	do_get("getrestored", &dst, NULL, 0);
	do_delete(&dst, &gate);
	do_delete(&dst, NULL);
	do_get("getfinal", &dst, NULL, 0);
	do_get("getnet-trunc", &ndst, &nmask, 8);
	do_get("getnet-full", &ndst, &nmask, 0);
	printf("DIAG-DONE\n");
	close(sfd);
	return 0;
}
