/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * eden-ipconfigd: minimal DHCP client daemon for ravynOS.
 *
 * Apple's path is configd + IPConfiguration (bootp) with mDNSResponder for
 * resolution; neither is buildable here yet (no SystemConfiguration
 * framework, no mDNSResponder daemon). This daemon performs the same
 * standard DHCP (RFC 2131) exchange at boot and applies the lease with the
 * public BSD interfaces (SIOCSIFADDR/SIOCSIFNETMASK, PF_ROUTE, resolv.conf),
 * so unmodified macOS clients (getaddrinfo, curl) work on a plain boot.
 * It is a documented stopgap: replace with configd/IPMonitor +
 * mDNSResponder when those build.
 *
 * Eden-original.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <SystemConfiguration/SystemConfiguration.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/bpf.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/if_media.h>
#include <net/route.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <netinet/udp.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sockio.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define IFACE_WAIT_S    120
#define DHCP_TIMEOUT_S  9
#define LEASE_MIN_S     600
#define DHCP_MIN_LEN    300

struct dhcp_lease {
    struct in_addr ip, mask, gw, dns[3];
    int ndns;
    char domain[64];
    struct in_addr server;
    unsigned lease_s;
};

static char g_ifname[IFNAMSIZ] = "en0";
static unsigned char g_mac[6];
static unsigned g_ifindex;
static uint32_t g_xid;

static void logmsg(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
}

static int get_mac(const char *ifname, unsigned char mac[6], unsigned *idx)
{
    struct ifaddrs *list = NULL, *cur;
    int ret = -1;

    if (getifaddrs(&list) != 0)
        return -1;
    for (cur = list; cur; cur = cur->ifa_next) {
        struct sockaddr_dl *sdl;
        char name[IFNAMSIZ];

        if (!cur->ifa_addr || cur->ifa_addr->sa_family != AF_LINK)
            continue;
        sdl = (struct sockaddr_dl *)cur->ifa_addr;
        if ((size_t)sdl->sdl_nlen >= sizeof(name))
            continue;
        memcpy(name, sdl->sdl_data, sdl->sdl_nlen);
        name[sdl->sdl_nlen] = '\0';
        if (strcmp(name, ifname) != 0)
            continue;
        if (sdl->sdl_alen == 6) {
            memcpy(mac, LLADDR(sdl), 6);
            if (idx)
                *idx = sdl->sdl_index;
            ret = 0;
        }
        break;
    }
    freeifaddrs(list);
    return ret;
}

static int iface_has_inet(const char *ifname)
{
    struct ifaddrs *list = NULL, *cur;
    int found = 0;

    if (getifaddrs(&list) != 0)
        return 0;
    for (cur = list; cur; cur = cur->ifa_next)
        if (cur->ifa_addr && cur->ifa_addr->sa_family == AF_INET &&
            strcmp(cur->ifa_name, ifname) == 0) {
            found = 1;
            break;
        }
    freeifaddrs(list);
    return found;
}

static int iface_ioctl(const char *name, unsigned long req, void *data)
{
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct ifreq ifr;
    int ret;

    if (s < 0)
        return -1;
    memset(&ifr, 0, sizeof(ifr));
    strlcpy(ifr.ifr_name, name, sizeof(ifr.ifr_name));
    if (data)
        memcpy(&ifr.ifr_ifru, data, sizeof(ifr.ifr_ifru));
    ret = ioctl(s, req, &ifr);
    if (ret == 0 && data)
        memcpy(data, &ifr.ifr_ifru, sizeof(ifr.ifr_ifru));
    close(s);
    return ret;
}

static void iface_up(void)
{
    struct ifreq ifr;
    short flags = 0;

    if (iface_ioctl(g_ifname, SIOCGIFFLAGS, &ifr.ifr_ifru) == 0)
        flags = ifr.ifr_flags;
    if ((flags & IFF_UP) != 0)
        return;
    memset(&ifr, 0, sizeof(ifr));
    ifr.ifr_flags = flags | IFF_UP;
    if (iface_ioctl(g_ifname, SIOCSIFFLAGS, &ifr.ifr_ifru) != 0)
        logmsg("eden-ipconfigd: %s up failed errno=%d %s", g_ifname,
               errno, strerror(errno));
}

static size_t dhcp_build(unsigned char *pkt, unsigned char msgtype,
                         const struct dhcp_lease *req)
{
    unsigned char *opt = pkt + 240;
    size_t len;

    memset(pkt, 0, DHCP_MIN_LEN + 64);
    pkt[0] = 1;
    pkt[1] = 1;
    pkt[2] = 6;
    pkt[4] = (unsigned char)(g_xid >> 24);
    pkt[5] = (unsigned char)(g_xid >> 16);
    pkt[6] = (unsigned char)(g_xid >> 8);
    pkt[7] = (unsigned char)g_xid;
    pkt[10] = 0x80;
    memcpy(pkt + 28, g_mac, 6);
    pkt[236] = 99; pkt[237] = 130; pkt[238] = 83; pkt[239] = 99;
    *opt++ = 53; *opt++ = 1; *opt++ = msgtype;
    if (msgtype == 3 && req) {
        *opt++ = 50; *opt++ = 4;
        memcpy(opt, &req->ip, 4); opt += 4;
        *opt++ = 54; *opt++ = 4;
        memcpy(opt, &req->server, 4); opt += 4;
    }
    *opt++ = 55; *opt++ = 4;
    *opt++ = 1; *opt++ = 3; *opt++ = 6; *opt++ = 51;
    *opt++ = 255;
    len = (size_t)(opt - pkt);
    if (len < DHCP_MIN_LEN)
        len = DHCP_MIN_LEN;
    return len;
}

static int dhcp_parse(const unsigned char *pkt, size_t len,
                      struct dhcp_lease *lease, unsigned char *msgtype)
{
    static const unsigned char cookie[4] = { 99, 130, 83, 99 };
    size_t i;

    if (len < 244 || pkt[0] != 2)
        return -1;
    if (memcmp(pkt + 236, cookie, 4) != 0)
        return -1;
    if ((((uint32_t)pkt[4] << 24) | ((uint32_t)pkt[5] << 16) |
         ((uint32_t)pkt[6] << 8) | pkt[7]) != g_xid)
        return -1;
    memcpy(&lease->ip, pkt + 16, 4);
    memset(&lease->mask, 0, sizeof(lease->mask));
    memset(&lease->gw, 0, sizeof(lease->gw));
    memset(lease->dns, 0, sizeof(lease->dns));
    lease->ndns = 0;
    lease->domain[0] = '\0';
    lease->lease_s = 0;
    memcpy(&lease->server, pkt + 20, 4);
    *msgtype = 0;
    for (i = 240; i + 1 < len; ) {
        unsigned char code = pkt[i], olen = pkt[i + 1];

        if (code == 0) { i++; continue; }
        if (code == 255)
            break;
        if (i + 2 + (size_t)olen > len)
            break;
        switch (code) {
        case 53:
            if (olen >= 1)
                *msgtype = pkt[i + 2];
            break;
        case 1:
            if (olen >= 4)
                memcpy(&lease->mask, pkt + i + 2, 4);
            break;
        case 3:
            if (olen >= 4)
                memcpy(&lease->gw, pkt + i + 2, 4);
            break;
        case 6: {
            int n = olen / 4, j;

            if (n > 3)
                n = 3;
            for (j = 0; j < n; j++)
                memcpy(&lease->dns[j], pkt + i + 2 + 4 * j, 4);
            lease->ndns = n;
            break;
        }
        case 15:
            if (olen > 0 && olen < sizeof(lease->domain)) {
                memcpy(lease->domain, pkt + i + 2, olen);
                lease->domain[olen] = '\0';
            }
            break;
        case 51:
            if (olen >= 4) {
                uint32_t t;

                memcpy(&t, pkt + i + 2, 4);
                lease->lease_s = ntohl(t);
            }
            break;
        case 54:
            if (olen >= 4)
                memcpy(&lease->server, pkt + i + 2, 4);
            break;
        }
        i += 2 + (size_t)olen;
    }
    return 0;
}

static int dhcp_exchange(int s, unsigned char msgtype,
                         const struct dhcp_lease *req,
                         struct dhcp_lease *resp, unsigned deadline_s)
{
    unsigned char pkt[548];
    struct sockaddr_in dst;
    size_t plen;
    time_t end = time(NULL) + deadline_s;
    unsigned want = msgtype == 1 ? 2 : 5;

    plen = dhcp_build(pkt, msgtype, req);
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(67);
    dst.sin_addr.s_addr = htonl(0xffffffffu);
    if (sendto(s, pkt, plen, 0, (struct sockaddr *)&dst, sizeof(dst)) < 0) {
        int err = errno;
        if (err != ENETUNREACH && err != EHOSTUNREACH) {
            logmsg("eden-ipconfigd: DHCP TX msg=%u failed errno=%d %s",
                   msgtype, err, strerror(err));
        }
        return -1;
    }
    while (time(NULL) < end) {
        struct pollfd pfd;
        unsigned char buf[2048];
        ssize_t n;
        unsigned char mt = 0;

        pfd.fd = s;
        pfd.events = POLLIN;
        pfd.revents = 0;
        if (poll(&pfd, 1, 1000) <= 0)
            continue;
        n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0)
            continue;
        memset(resp, 0, sizeof(*resp));
        if (dhcp_parse(buf, (size_t)n, resp, &mt) == 0 && mt == want)
            return want;
    }
    return -1;
}

static int dhcp_udp(struct dhcp_lease *offer, struct dhcp_lease *lease)
{
    int s, one = 1, mt;
    struct sockaddr_in addr;

    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return -1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (g_ifindex)
        setsockopt(s, IPPROTO_IP, IP_BOUND_IF, &g_ifindex, sizeof(g_ifindex));
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(68);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(s, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        close(s);
        return -1;
    }
    mt = dhcp_exchange(s, 1, NULL, offer, DHCP_TIMEOUT_S);
    if (mt == 2)
        mt = dhcp_exchange(s, 3, offer, lease, DHCP_TIMEOUT_S);
    close(s);
    return mt;
}

static unsigned short csum16(const unsigned short *buf, size_t len)
{
    unsigned long sum = 0;

    while (len > 1) { sum += *buf++; len -= 2; }
    if (len)
        sum += *(unsigned char *)buf;
    while (sum >> 16)
        sum = (sum & 0xffff) + (sum >> 16);
    return (unsigned short)~sum;
}

static int bpf_open_if(const char *ifname, unsigned int *out_blen)
{
    char path[32];
    int i;

    for (i = 0; i < 16; i++) {
        struct ifreq ifr;
        int fd, one = 1;
        unsigned int blen = 32768;

        snprintf(path, sizeof(path), "/dev/bpf%d", i);
        fd = open(path, O_RDWR);
        if (fd < 0) {
            if (errno == EBUSY)
                continue;
            return -1;
        }
        (void)ioctl(fd, BIOCSBLEN, &blen);
        memset(&ifr, 0, sizeof(ifr));
        strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
        if (ioctl(fd, BIOCSETIF, &ifr) != 0) {
            close(fd);
            continue;
        }
        if (ioctl(fd, BIOCGBLEN, &blen) != 0 || blen == 0)
            blen = 32768;
        (void)ioctl(fd, BIOCIMMEDIATE, &one);
        (void)ioctl(fd, BIOCSHDRCMPLT, &one);
#ifdef BIOCSSEESENT
        {
            int zero = 0;
            (void)ioctl(fd, BIOCSSEESENT, &zero);
        }
#endif
        {
            int fl = fcntl(fd, F_GETFL, 0);

            if (fl != -1)
                (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
        }
        if (out_blen)
            *out_blen = blen;
        return fd;
    }
    return -1;
}

static size_t dhcp_bpf_frame(unsigned char *frame, unsigned char msgtype,
                             const struct dhcp_lease *req)
{
    struct ether_header *eh = (struct ether_header *)frame;
    struct ip *ip = (struct ip *)(frame + ETHER_HDR_LEN);
    struct udphdr *udp = (struct udphdr *)((unsigned char *)ip + sizeof(*ip));
    unsigned char *bootp = (unsigned char *)(udp + 1);
    size_t plen = dhcp_build(bootp, msgtype, req);

    memset(eh->ether_dhost, 0xff, ETHER_ADDR_LEN);
    memcpy(eh->ether_shost, g_mac, ETHER_ADDR_LEN);
    eh->ether_type = htons(ETHERTYPE_IP);
    memset(ip, 0, sizeof(*ip));
    ip->ip_v = 4;
    ip->ip_hl = 5;
    ip->ip_len = htons((unsigned short)(sizeof(*ip) + sizeof(*udp) + plen));
    ip->ip_ttl = 64;
    ip->ip_p = IPPROTO_UDP;
    ip->ip_src.s_addr = 0;
    ip->ip_dst.s_addr = htonl(0xffffffffu);
    ip->ip_sum = csum16((unsigned short *)ip, sizeof(*ip));
    memset(udp, 0, sizeof(*udp));
    udp->uh_sport = htons(68);
    udp->uh_dport = htons(67);
    udp->uh_ulen = htons((unsigned short)(sizeof(*udp) + plen));
    {
        /* Compute RFC 768 UDP checksum over IPv4 pseudo-header + UDP + payload */
        uint32_t sum = 0;
        uint32_t src = ntohl(ip->ip_src.s_addr);
        uint32_t dst = ntohl(ip->ip_dst.s_addr);
        uint16_t ulen = (uint16_t)(sizeof(*udp) + plen);
        const unsigned char *up = (const unsigned char *)udp;
        size_t i;

        sum += (src >> 16) + (src & 0xffffu);
        sum += (dst >> 16) + (dst & 0xffffu);
        sum += (uint32_t)IPPROTO_UDP + (uint32_t)ulen;
        for (i = 0; i + 1 < (size_t)ulen; i += 2)
            sum += ((uint32_t)up[i] << 8) | (uint32_t)up[i + 1];
        if (ulen & 1u)
            sum += (uint32_t)up[ulen - 1] << 8;
        while (sum >> 16)
            sum = (sum & 0xffffu) + (sum >> 16);
        uint16_t csum = (uint16_t)(~sum);
        udp->uh_sum = htons(csum == 0 ? 0xffffu : csum);
    }
    return ETHER_HDR_LEN + sizeof(*ip) + sizeof(*udp) + plen;
}

static int dhcp_bpf_exchange(int fd, unsigned int blen, unsigned char msgtype,
                             const struct dhcp_lease *req,
                             struct dhcp_lease *resp, unsigned deadline_s,
                             int verbose_log)
{
    unsigned char frame[600];
    unsigned char *rbuf;
    size_t flen = dhcp_bpf_frame(frame, msgtype, req);
    time_t end = time(NULL) + deadline_s;
    unsigned want = msgtype == 1 ? 2 : 5;
    int tries = 0;
    int result = -1;

    rbuf = malloc(blen);
    if (!rbuf)
        return -1;

    while (time(NULL) < end && tries++ < 6) {
        time_t rx_end = time(NULL) + 1;

        if (write(fd, frame, flen) != (ssize_t)flen) {
            if (verbose_log)
                logmsg("eden-ipconfigd: BPF write msg=%u on %s failed errno=%d %s",
                       msgtype, g_ifname, errno, strerror(errno));
            break;
        }
        while (time(NULL) <= rx_end && time(NULL) < end) {
            struct pollfd pfd;
            ssize_t n;
            size_t off = 0;
            int guard = 0;

            pfd.fd = fd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            if (poll(&pfd, 1, 250) <= 0)
                continue;
            n = read(fd, rbuf, blen);
            if (n < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
                    continue;
                if (verbose_log)
                    logmsg("eden-ipconfigd: BPF read on %s failed errno=%d %s",
                           g_ifname, errno, strerror(errno));
                goto out;
            }
            if (n == 0)
                continue;
            while (off + sizeof(struct bpf_hdr) <= (size_t)n && guard++ < 64) {
                struct bpf_hdr *bh = (struct bpf_hdr *)(rbuf + off);
                const unsigned char *p = rbuf + off + bh->bh_hdrlen;
                size_t len = bh->bh_datalen;

                if (bh->bh_hdrlen == 0 || off + bh->bh_hdrlen + len > (size_t)n)
                    break;
                off += BPF_WORDALIGN(bh->bh_hdrlen + bh->bh_datalen);
                if (len < ETHER_HDR_LEN + sizeof(struct ip) +
                          sizeof(struct udphdr))
                    continue;
                if (((const struct ether_header *)p)->ether_type !=
                    htons(ETHERTYPE_IP))
                    continue;
                {
                    const struct ip *ip = (const struct ip *)(p + ETHER_HDR_LEN);
                    size_t ihl = (size_t)ip->ip_hl * 4;
                    const struct udphdr *udp;
                    unsigned char mt = 0;

                    if (ihl < sizeof(*ip) || ip->ip_p != IPPROTO_UDP ||
                        len < ETHER_HDR_LEN + ihl + sizeof(*udp))
                        continue;
                    udp = (const struct udphdr *)((const unsigned char *)ip + ihl);
                    if (udp->uh_dport != htons(68))
                        continue;
                    memset(resp, 0, sizeof(*resp));
                    if (dhcp_parse((const unsigned char *)udp + sizeof(*udp),
                                   len - ETHER_HDR_LEN - ihl - sizeof(*udp),
                                   resp, &mt) == 0 && mt == want) {
                        result = (int)want;
                        goto out;
                    }
                }
            }
        }
    }
out:
    free(rbuf);
    return result;
}

static int dhcp_bpf(struct dhcp_lease *offer, struct dhcp_lease *lease,
                    int verbose_log)
{
    unsigned int blen = 0;
    int fd = bpf_open_if(g_ifname, &blen), mt = -1;

    if (fd < 0) {
        if (verbose_log)
            logmsg("eden-ipconfigd: BPF open on %s failed errno=%d %s",
                   g_ifname, errno, strerror(errno));
        return -1;
    }
    mt = dhcp_bpf_exchange(fd, blen, 1, NULL, offer, 6, verbose_log);
    if (mt == 2)
        mt = dhcp_bpf_exchange(fd, blen, 3, offer, lease, 6, verbose_log);
    close(fd);
    return mt;
}

static struct in_addr g_route_gw;

static void route_change(int add, struct in_addr gw, const char *tag)
{
    struct sockaddr_in dst, mask, gate;
    struct sockaddr_in *sa_dst, *sa_gate, *sa_mask;
    char buf[sizeof(struct rt_msghdr) + 3 * sizeof(struct sockaddr_in)];
    struct rt_msghdr *rtm = (struct rt_msghdr *)buf;
    size_t off = sizeof(struct rt_msghdr);
    int s;

    s = socket(PF_ROUTE, SOCK_RAW, 0);
    if (s < 0)
        return;
    memset(&dst, 0, sizeof(dst));
    memset(&mask, 0, sizeof(mask));
    memset(&gate, 0, sizeof(gate));
    dst.sin_family = AF_INET;
    dst.sin_len = sizeof(dst);
    dst.sin_addr.s_addr = INADDR_ANY;
    mask.sin_family = AF_INET;
    mask.sin_len = sizeof(mask);
    mask.sin_addr.s_addr = 0;
    gate.sin_family = AF_INET;
    gate.sin_len = sizeof(gate);
    gate.sin_addr = gw;
    memset(buf, 0, sizeof(buf));
    sa_dst = (struct sockaddr_in *)(buf + off); off += sizeof(*sa_dst);
    sa_gate = (struct sockaddr_in *)(buf + off); off += sizeof(*sa_gate);
    sa_mask = (struct sockaddr_in *)(buf + off); off += sizeof(*sa_mask);
    *sa_dst = dst;
    *sa_gate = gate;
    *sa_mask = mask;
    rtm->rtm_msglen = (unsigned short)off;
    rtm->rtm_version = RTM_VERSION;
    rtm->rtm_type = add ? RTM_ADD : RTM_DELETE;
    rtm->rtm_index = g_ifindex;
    rtm->rtm_flags = RTF_UP | RTF_GATEWAY | RTF_STATIC;
    rtm->rtm_addrs = RTA_DST | RTA_GATEWAY | RTA_NETMASK;
    if (write(s, buf, off) < 0 && errno != EEXIST && errno != ESRCH)
        logmsg("eden-ipconfigd: default route %s failed errno=%d %s", tag,
               errno, strerror(errno));
    close(s);
}

static int iface_alias_ioctl(const char *name, unsigned long req,
                             struct ifaliasreq *ifra)
{
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    int ret;

    if (s < 0)
        return -1;
    memset(ifra->ifra_name, 0, sizeof(ifra->ifra_name));
    strlcpy(ifra->ifra_name, name, sizeof(ifra->ifra_name));
    ret = ioctl(s, req, ifra);
    close(s);
    return ret;
}

static void configure_addr(const struct dhcp_lease *lease)
{
    struct ifaliasreq ifra;
    struct sockaddr_in *sin;
    struct sockaddr_in addr;

    memset(&ifra, 0, sizeof(ifra));
    sin = (struct sockaddr_in *)&ifra.ifra_addr;
    sin->sin_len = sizeof(struct sockaddr_in);
    sin->sin_family = AF_INET;
    sin->sin_addr = lease->ip;
    sin = (struct sockaddr_in *)&ifra.ifra_broadaddr;
    sin->sin_len = sizeof(struct sockaddr_in);
    sin->sin_family = AF_INET;
    sin->sin_addr.s_addr = lease->ip.s_addr | ~lease->mask.s_addr;
    sin = (struct sockaddr_in *)&ifra.ifra_mask;
    sin->sin_len = sizeof(struct sockaddr_in);
    sin->sin_family = AF_INET;
    sin->sin_addr = lease->mask;
    if (iface_alias_ioctl(g_ifname, SIOCAIFADDR, &ifra) != 0) {
        logmsg("eden-ipconfigd: SIOCAIFADDR failed errno=%d %s, falling back",
               errno, strerror(errno));
        memset(&addr, 0, sizeof(addr));
        addr.sin_len = sizeof(addr);
        addr.sin_family = AF_INET;
        addr.sin_addr = lease->ip;
        if (iface_ioctl(g_ifname, SIOCSIFADDR, &addr) != 0)
            logmsg("eden-ipconfigd: SIOCSIFADDR failed errno=%d %s", errno,
                   strerror(errno));
        memset(&addr, 0, sizeof(addr));
        addr.sin_len = sizeof(addr);
        addr.sin_family = AF_INET;
        addr.sin_addr = lease->mask;
        if (iface_ioctl(g_ifname, SIOCSIFNETMASK, &addr) != 0)
            logmsg("eden-ipconfigd: SIOCSIFNETMASK failed errno=%d %s", errno,
                   strerror(errno));
    }
    if (lease->gw.s_addr == 0 || lease->gw.s_addr == g_route_gw.s_addr)
        return;
    if (g_route_gw.s_addr != 0)
        route_change(0, g_route_gw, "delete");
    route_change(1, lease->gw, "add");
    g_route_gw = lease->gw;
}

static int dns_usable(struct in_addr server)
{
    unsigned char pkt[64], answer[512];
    size_t plen;
    unsigned short id = (unsigned short)((time(NULL) ^ (unsigned)getpid()) & 0xffff);
    struct sockaddr_in dst;
    struct pollfd pfd;
    int s, ok = 0;
    time_t end;

    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return 0;
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    dst.sin_addr = server;
    if (connect(s, (struct sockaddr *)&dst, sizeof(dst)) != 0) {
        close(s);
        return 0;
    }
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = (unsigned char)(id >> 8);
    pkt[1] = (unsigned char)id;
    pkt[2] = 0x01;
    pkt[5] = 1;
    plen = 12;
    pkt[plen++] = 7; memcpy(pkt + plen, "example", 7); plen += 7;
    pkt[plen++] = 3; memcpy(pkt + plen, "com", 3); plen += 3;
    pkt[plen++] = 0;
    pkt[plen++] = 0; pkt[plen++] = 1;
    pkt[plen++] = 0; pkt[plen++] = 1;
    if (send(s, pkt, plen, 0) < 0) {
        close(s);
        return 0;
    }
    pfd.fd = s;
    pfd.events = POLLIN;
    pfd.revents = 0;
    end = time(NULL) + 2;
    while (time(NULL) <= end && poll(&pfd, 1, 500) > 0) {
        ssize_t n = recv(s, answer, sizeof(answer), 0);

        if (n >= 12 && answer[0] == pkt[0] && answer[1] == pkt[1] &&
            (answer[3] & 0x0f) == 0 && ((answer[6] << 8) | answer[7]) > 0) {
            ok = 1;
            break;
        }
    }
    close(s);
    return ok;
}

static int notify_mdnsresponder(void)
{
    FILE *p = fopen("/var/run/mDNSResponder.pid", "r");
    long pid = 0;
    int ok = 0;

    if (!p)
        return 0;
    if (fscanf(p, "%ld", &pid) == 1 && pid > 1)
        ok = kill((pid_t)pid, SIGHUP) == 0;
    fclose(p);
    return ok;
}

static void notify_mdnsresponder_retry(void)
{
    int i;

    for (i = 0; i < 3; i++) {
        if (notify_mdnsresponder())
            return;
        usleep(200000);
    }
}

static void write_resolv(const struct dhcp_lease *lease)
{
    char tmp[] = "/etc/resolv.conf.XXXXXX";
    char list[64];
    int fd, i, good = 0, off = 0;

    if (lease->ndns == 0)
        return;
    for (i = 0; i < lease->ndns; i++) {
        if (dns_usable(lease->dns[i]))
            good++;
        off += snprintf(list + off, sizeof(list) - (size_t)off, "%s%s",
                        off ? "," : "", inet_ntoa(lease->dns[i]));
        if ((size_t)off >= sizeof(list))
            off = (int)sizeof(list) - 1;
    }
    fd = mkstemp(tmp);
    if (fd < 0) {
        logmsg("eden-ipconfigd: /etc/resolv.conf temp failed errno=%d %s",
               errno, strerror(errno));
        return;
    }
    {
        FILE *f = fdopen(fd, "w");

        if (!f) {
            close(fd);
            unlink(tmp);
            return;
        }
        for (i = 0; i < lease->ndns; i++)
            fprintf(f, "nameserver %s\n", inet_ntoa(lease->dns[i]));
        if (lease->domain[0])
            fprintf(f, "search %s\n", lease->domain);
        fchmod(fd, 0644);
        if (fclose(f) != 0 || rename(tmp, "/etc/resolv.conf") != 0) {
            logmsg("eden-ipconfigd: /etc/resolv.conf install failed errno=%d %s",
                   errno, strerror(errno));
            unlink(tmp);
            return;
        }
    }
    logmsg("eden-ipconfigd: resolv.conf nameserver=%s domain=%s "
           "answered=%d/%d", list, lease->domain[0] ? lease->domain : "-",
           good, lease->ndns);
    notify_mdnsresponder_retry();
}

static int iface_is_running(const char *name)
{
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    struct ifreq ifr;
    struct ifmediareq ifmr;
    int running = 0;

    if (s < 0)
        return 0;
    memset(&ifr, 0, sizeof(ifr));
    strlcpy(ifr.ifr_name, name, sizeof(ifr.ifr_name));
    if (ioctl(s, SIOCGIFFLAGS, &ifr) == 0) {
        if ((ifr.ifr_flags & (IFF_UP | IFF_RUNNING)) == (IFF_UP | IFF_RUNNING))
            running = 1;
    }
    if (running) {
        memset(&ifmr, 0, sizeof(ifmr));
        strlcpy(ifmr.ifm_name, name, sizeof(ifmr.ifm_name));
        if (ioctl(s, SIOCGIFMEDIA, &ifmr) == 0 &&
            (ifmr.ifm_status & IFM_AVALID) != 0 &&
            (ifmr.ifm_status & IFM_ACTIVE) == 0) {
            running = 0;
        }
    }
    close(s);
    return running;
}

static int run_dhcp(struct dhcp_lease *lease, int verbose_log)
{
    struct dhcp_lease offer;
    int mt = -1;
    int has_v4;

    memset(&offer, 0, sizeof(offer));
    memset(lease, 0, sizeof(*lease));
    if (!iface_is_running(g_ifname))
        return -1;

    g_xid = ((uint32_t)time(NULL) << 16) ^ ((uint32_t)getpid() & 0xffff) ^ 0xD8C9;
    has_v4 = iface_has_inet(g_ifname);

    /* P0-LIVE-21: Use UDP DHCP for renewal when IPv4 is already configured;
     * otherwise acquire an initial lease directly over L2 BPF without any
     * hardcoded IP bootstrap fallback or ENETUNREACH (errno=51) spam. */
    if (has_v4) {
        mt = dhcp_udp(&offer, lease);
    } else {
        mt = dhcp_bpf(&offer, lease, verbose_log);
        if (mt != 5 && verbose_log)
            logmsg("eden-ipconfigd: BPF DHCP path gave no ACK on %s", g_ifname);
    }
    if (mt != 5) {
        if (verbose_log)
            logmsg("eden-ipconfigd: no DHCP ACK on %s (backing off)", g_ifname);
        return -1;
    }
    return 0;
}

static void log_lease(const struct dhcp_lease *lease)
{
    char ip[16], mask[16], gw[16], dns[3][16], srv[16];
    int i;

    inet_ntop(AF_INET, &lease->ip, ip, sizeof(ip));
    inet_ntop(AF_INET, &lease->mask, mask, sizeof(mask));
    inet_ntop(AF_INET, &lease->gw, gw, sizeof(gw));
    inet_ntop(AF_INET, &lease->server, srv, sizeof(srv));
    for (i = 0; i < lease->ndns; i++)
        inet_ntop(AF_INET, &lease->dns[i], dns[i], sizeof(dns[i]));
    logmsg("eden-ipconfigd: lease addr=%s mask=%s gw=%s dns=%s%s%s "
           "server=%s lease=%us", ip, mask, gw,
           lease->ndns > 0 ? dns[0] : "-",
           lease->ndns > 1 ? "," : "", lease->ndns > 1 ? dns[1] : "",
           srv, lease->lease_s);
}

#define MAX_NICS 16

struct nic_state {
    char name[IFNAMSIZ];
    unsigned char mac[6];
    unsigned ifindex;
    int active;
    int has_lease;
    struct dhcp_lease lease;
    time_t lease_start;
    time_t next_renew;
    unsigned backoff_s;
    unsigned fail_count;
    time_t last_fail_log;
};

static struct nic_state g_nics[MAX_NICS];
static int g_nic_count = 0;
static SCDynamicStoreRef g_sc_store = NULL;

static SCDynamicStoreRef ensure_sc_store(void)
{
    if (g_sc_store == NULL) {
        g_sc_store = SCDynamicStoreCreate(NULL, CFSTR("eden-ipconfigd"), NULL, NULL);
    }
    return g_sc_store;
}

static int ipv6_prefix_bits(const struct sockaddr *mask)
{
    const struct sockaddr_in6 *m6;
    int bits = 0, i;

    if (!mask || mask->sa_family != AF_INET6)
        return 64;
    m6 = (const struct sockaddr_in6 *)(const void *)mask;
    for (i = 0; i < 16; i++) {
        uint8_t b = m6->sin6_addr.s6_addr[i];
        while (b & 0x80) {
            bits++;
            b <<= 1;
        }
        if (b != 0)
            break;
    }
    return bits;
}

static void publish_nic_ipv6(SCDynamicStoreRef ds, const char *ifname)
{
    struct ifaddrs *list = NULL, *cur;
    CFMutableArrayRef addrs, prefixes;
    CFMutableDictionaryRef dict;
    char key[128];
    CFStringRef ks;

    if (!ds || getifaddrs(&list) != 0)
        return;
    addrs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    prefixes = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    for (cur = list; cur; cur = cur->ifa_next) {
        struct in6_addr a6;
        char buf[INET6_ADDRSTRLEN];
        CFStringRef as;
        int plen;
        CFNumberRef pnum;

        if (!cur->ifa_addr || cur->ifa_addr->sa_family != AF_INET6)
            continue;
        if (strcmp(cur->ifa_name, ifname) != 0)
            continue;
        if ((cur->ifa_flags & IFF_UP) == 0)
            continue;
        a6 = ((struct sockaddr_in6 *)(void *)cur->ifa_addr)->sin6_addr;
        if (IN6_IS_ADDR_LINKLOCAL(&a6)) {
            a6.s6_addr[2] = 0;
            a6.s6_addr[3] = 0;
        }
        if (!inet_ntop(AF_INET6, &a6, buf, sizeof(buf)))
            continue;
        as = CFStringCreateWithCString(NULL, buf, kCFStringEncodingUTF8);
        if (as) {
            CFArrayAppendValue(addrs, as);
            CFRelease(as);
        }
        plen = ipv6_prefix_bits(cur->ifa_netmask);
        pnum = CFNumberCreate(NULL, kCFNumberIntType, &plen);
        if (pnum) {
            CFArrayAppendValue(prefixes, pnum);
            CFRelease(pnum);
        }
    }
    freeifaddrs(list);

    snprintf(key, sizeof(key), "State:/Network/Interface/%s/IPv6", ifname);
    ks = CFStringCreateWithCString(NULL, key, kCFStringEncodingUTF8);
    if (ks) {
        if (CFArrayGetCount(addrs) > 0) {
            dict = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                             &kCFTypeDictionaryValueCallBacks);
            CFDictionarySetValue(dict, CFSTR("Addresses"), addrs);
            CFDictionarySetValue(dict, CFSTR("PrefixLength"), prefixes);
            (void)SCDynamicStoreSetValue(ds, ks, dict);
            CFRelease(dict);
        }
        CFRelease(ks);
    }
    CFRelease(addrs);
    CFRelease(prefixes);
}

static void publish_lease_to_configd(const struct nic_state *nic, int is_primary)
{
    SCDynamicStoreRef ds = ensure_sc_store();
    char ip[INET_ADDRSTRLEN], mask[INET_ADDRSTRLEN], gw[INET_ADDRSTRLEN];
    char key[128];
    CFMutableDictionaryRef v4, gv4, dns;
    CFMutableArrayRef addrs, masks, servers, domains;
    CFStringRef ks, s;
    Boolean ok = FALSE;
    int i, attempt;

    if (!ds)
        return;

    inet_ntop(AF_INET, &nic->lease.ip, ip, sizeof(ip));
    inet_ntop(AF_INET, &nic->lease.mask, mask, sizeof(mask));
    inet_ntop(AF_INET, &nic->lease.gw, gw, sizeof(gw));

    v4 = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                   &kCFTypeDictionaryValueCallBacks);
    addrs = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    masks = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    s = CFStringCreateWithCString(NULL, ip, kCFStringEncodingUTF8);
    if (s) { CFArrayAppendValue(addrs, s); CFRelease(s); }
    s = CFStringCreateWithCString(NULL, mask, kCFStringEncodingUTF8);
    if (s) { CFArrayAppendValue(masks, s); CFRelease(s); }
    CFDictionarySetValue(v4, CFSTR("Addresses"), addrs);
    CFDictionarySetValue(v4, CFSTR("SubnetMasks"), masks);
    if (nic->lease.gw.s_addr != 0) {
        s = CFStringCreateWithCString(NULL, gw, kCFStringEncodingUTF8);
        if (s) { CFDictionarySetValue(v4, CFSTR("Router"), s); CFRelease(s); }
    }
    snprintf(key, sizeof(key), "State:/Network/Interface/%s/IPv4", nic->name);
    ks = CFStringCreateWithCString(NULL, key, kCFStringEncodingUTF8);
    if (ks) {
        for (attempt = 0; attempt < 10; attempt++) {
            ok = SCDynamicStoreSetValue(ds, ks, v4);
            if (ok)
                break;
            usleep(200000);
        }
        CFRelease(ks);
    }
    CFRelease(addrs);
    CFRelease(masks);
    CFRelease(v4);
    if (!ok) {
        logmsg("eden-ipconfigd: failed to publish %s to configd", nic->name);
        return;
    }

    publish_nic_ipv6(ds, nic->name);

    if (is_primary) {
        gv4 = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                        &kCFTypeDictionaryValueCallBacks);
        s = CFStringCreateWithCString(NULL, nic->name, kCFStringEncodingUTF8);
        if (s) { CFDictionarySetValue(gv4, CFSTR("PrimaryInterface"), s); CFRelease(s); }
        CFDictionarySetValue(gv4, CFSTR("PrimaryService"), CFSTR("eden-primary"));
        if (nic->lease.gw.s_addr != 0) {
            s = CFStringCreateWithCString(NULL, gw, kCFStringEncodingUTF8);
            if (s) { CFDictionarySetValue(gv4, CFSTR("Router"), s); CFRelease(s); }
        }
        (void)SCDynamicStoreSetValue(ds, CFSTR("State:/Network/Global/IPv4"), gv4);
        CFRelease(gv4);

        if (nic->lease.ndns > 0 || nic->lease.domain[0] != '\0') {
            dns = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks,
                                            &kCFTypeDictionaryValueCallBacks);
            servers = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
            for (i = 0; i < nic->lease.ndns; i++) {
                char dstr[INET_ADDRSTRLEN];
                if (inet_ntop(AF_INET, &nic->lease.dns[i], dstr, sizeof(dstr))) {
                    s = CFStringCreateWithCString(NULL, dstr, kCFStringEncodingUTF8);
                    if (s) { CFArrayAppendValue(servers, s); CFRelease(s); }
                }
            }
            if (CFArrayGetCount(servers) > 0)
                CFDictionarySetValue(dns, CFSTR("ServerAddresses"), servers);
            CFRelease(servers);

            if (nic->lease.domain[0] != '\0') {
                domains = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
                s = CFStringCreateWithCString(NULL, nic->lease.domain, kCFStringEncodingUTF8);
                if (s) { CFArrayAppendValue(domains, s); CFRelease(s); }
                CFDictionarySetValue(dns, CFSTR("SearchDomains"), domains);
                CFRelease(domains);
            }
            (void)SCDynamicStoreSetValue(ds, CFSTR("State:/Network/Global/DNS"), dns);
            CFRelease(dns);
        }

        /* Publish the DHCP lease dictionary for SCDynamicStoreCopyDHCPInfo(). */
        {
            CFMutableDictionaryRef dhcp = CFDictionaryCreateMutable(NULL, 0,
                &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            if (dhcp != NULL) {
                time_t now = time(NULL);
                time_t start = nic->lease_start ? nic->lease_start : now;
                CFDateRef start_date = CFDateCreate(NULL,
                    (CFAbsoluteTime)start - 978307200.0);
                if (start_date != NULL) {
                    CFDictionarySetValue(dhcp, CFSTR("LeaseStartTime"), start_date);
                    CFRelease(start_date);
                }
                if (nic->lease.lease_s > 0) {
                    CFDateRef exp_date = CFDateCreate(NULL,
                        (CFAbsoluteTime)(start + (time_t)nic->lease.lease_s) - 978307200.0);
                    if (exp_date != NULL) {
                        CFDictionarySetValue(dhcp, CFSTR("LeaseExpirationTime"), exp_date);
                        CFRelease(exp_date);
                    }
                }
                if (nic->lease.mask.s_addr != 0) {
                    CFDataRef opt = CFDataCreate(NULL,
                        (const UInt8 *)&nic->lease.mask, sizeof(nic->lease.mask));
                    if (opt != NULL) {
                        CFDictionarySetValue(dhcp, CFSTR("Option_1"), opt);
                        CFRelease(opt);
                    }
                }
                if (nic->lease.gw.s_addr != 0) {
                    CFDataRef opt = CFDataCreate(NULL,
                        (const UInt8 *)&nic->lease.gw, sizeof(nic->lease.gw));
                    if (opt != NULL) {
                        CFDictionarySetValue(dhcp, CFSTR("Option_3"), opt);
                        CFRelease(opt);
                    }
                }
                if (nic->lease.ndns > 0) {
                    UInt8 dns_bytes[sizeof(nic->lease.dns)];
                    memcpy(dns_bytes, nic->lease.dns,
                           (size_t)nic->lease.ndns * sizeof(nic->lease.dns[0]));
                    CFDataRef opt = CFDataCreate(NULL, dns_bytes,
                        (CFIndex)((size_t)nic->lease.ndns * sizeof(nic->lease.dns[0])));
                    if (opt != NULL) {
                        CFDictionarySetValue(dhcp, CFSTR("Option_6"), opt);
                        CFRelease(opt);
                    }
                }
                if (nic->lease.domain[0] != '\0') {
                    size_t dlen = strlen(nic->lease.domain);
                    CFDataRef opt = CFDataCreate(NULL,
                        (const UInt8 *)nic->lease.domain, (CFIndex)dlen);
                    if (opt != NULL) {
                        CFDictionarySetValue(dhcp, CFSTR("Option_15"), opt);
                        CFRelease(opt);
                    }
                }
                {
                    uint32_t lease_be = htonl(nic->lease.lease_s);
                    CFDataRef opt = CFDataCreate(NULL,
                        (const UInt8 *)&lease_be, sizeof(lease_be));
                    if (opt != NULL) {
                        CFDictionarySetValue(dhcp, CFSTR("Option_51"), opt);
                        CFRelease(opt);
                    }
                }
                (void)SCDynamicStoreSetValue(ds,
                    CFSTR("State:/Network/Service/eden-primary/DHCP"), dhcp);
                CFRelease(dhcp);
            }
        }
    }
}

static int scan_nics(void)
{
    struct ifaddrs *list = NULL, *cur;
    int i, found = 0;

    for (i = 0; i < g_nic_count; i++)
        g_nics[i].active = 0;

    if (getifaddrs(&list) != 0)
        return 0;

    for (cur = list; cur; cur = cur->ifa_next) {
        unsigned char mac[6];
        unsigned idx = 0;
        int match = -1;

        if (!cur->ifa_addr || cur->ifa_addr->sa_family != AF_LINK)
            continue;
        if (strncmp(cur->ifa_name, "en", 2) != 0)
            continue;
        if (get_mac(cur->ifa_name, mac, &idx) != 0)
            continue;

        for (i = 0; i < g_nic_count; i++) {
            if (strcmp(g_nics[i].name, cur->ifa_name) == 0) {
                match = i;
                break;
            }
        }
        if (match < 0 && g_nic_count < MAX_NICS) {
            match = g_nic_count++;
            memset(&g_nics[match], 0, sizeof(g_nics[match]));
            strlcpy(g_nics[match].name, cur->ifa_name, sizeof(g_nics[match].name));
            logmsg("eden-ipconfigd: discovered iface=%s mac=%02x:%02x:%02x:%02x:%02x:%02x",
                   g_nics[match].name, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        }
        if (match >= 0) {
            memcpy(g_nics[match].mac, mac, 6);
            g_nics[match].ifindex = idx;
            g_nics[match].active = 1;
            found++;
        }
    }
    freeifaddrs(list);
    return found;
}

int main(void)
{
    int rt_fd, waited = 0, i;

    signal(SIGPIPE, SIG_IGN);
    rt_fd = socket(PF_ROUTE, SOCK_RAW, 0);
    if (rt_fd >= 0) {
        int fl = fcntl(rt_fd, F_GETFL, 0);
        if (fl >= 0)
            (void)fcntl(rt_fd, F_SETFL, fl | O_NONBLOCK);
    }

    while (scan_nics() == 0) {
        if (waited == 0)
            logmsg("eden-ipconfigd: waiting for en* interfaces");
        if (waited >= IFACE_WAIT_S) {
            logmsg("eden-ipconfigd: no en* interface after %ds, retrying", waited);
            waited = 0;
        }
        sleep(2);
        waited += 2;
    }

    for (;;) {
        time_t now = time(NULL);
        time_t earliest = now + 30;
        int primary_idx = -1;

        scan_nics();
        for (i = 0; i < g_nic_count; i++) {
            if (!g_nics[i].active)
                continue;
            if (primary_idx < 0 ||
                (g_nics[i].has_lease && !g_nics[primary_idx].has_lease) ||
                (g_nics[i].has_lease == g_nics[primary_idx].has_lease &&
                 strcmp(g_nics[i].name, "en0") == 0))
                primary_idx = i;
        }

        for (i = 0; i < g_nic_count; i++) {
            struct nic_state *nic = &g_nics[i];
            int need_dhcp;

            if (!nic->active)
                continue;

            strlcpy(g_ifname, nic->name, sizeof(g_ifname));
            memcpy(g_mac, nic->mac, 6);
            g_ifindex = nic->ifindex;
            iface_up();

            /* P0-DESK-4: Always honor next_renew backoff timer so unleased NICs
             * never spin in a tight retry loop. */
            need_dhcp = (now >= nic->next_renew);
            if (need_dhcp) {
                struct dhcp_lease lease;
                unsigned renew_s;
                int verbose_log = (nic->fail_count == 0 || (now - nic->last_fail_log) >= 60);

                if (run_dhcp(&lease, verbose_log) == 0) {
                    int is_primary;
                    nic->lease = lease;
                    nic->lease_start = time(NULL);
                    nic->has_lease = 1;
                    nic->backoff_s = 0;
                    nic->fail_count = 0;
                    if (primary_idx < 0 || !g_nics[primary_idx].has_lease)
                        primary_idx = i;
                    is_primary = (i == primary_idx);
                    log_lease(&lease);
                    configure_addr(&lease);
                    if (is_primary)
                        write_resolv(&lease);
                    publish_lease_to_configd(nic, is_primary);
                    renew_s = lease.lease_s ? lease.lease_s / 2 : 1800;
                    if (renew_s < LEASE_MIN_S)
                        renew_s = LEASE_MIN_S;
                    nic->next_renew = time(NULL) + (time_t)renew_s;
                } else {
                    publish_nic_ipv6(ensure_sc_store(), nic->name);
                    nic->fail_count++;
                    if (verbose_log)
                        nic->last_fail_log = time(NULL);
                    /* Bounded exponential backoff: 1 -> 2 -> 4 -> 8 -> 16 -> 30s */
                    if (nic->backoff_s == 0)
                        nic->backoff_s = 1;
                    else if (nic->backoff_s < 30)
                        nic->backoff_s = (nic->backoff_s * 2 > 30) ? 30 : (nic->backoff_s * 2);
                    nic->next_renew = time(NULL) + (time_t)nic->backoff_s;
                }
            } else {
                publish_nic_ipv6(ensure_sc_store(), nic->name);
            }
            if (nic->next_renew < earliest)
                earliest = nic->next_renew;
        }

        now = time(NULL);
        int wait_ms = (earliest > now) ? (int)((earliest - now) * 1000) : 1000;
        if (wait_ms > 30000)
            wait_ms = 30000;
        if (wait_ms < 500)
            wait_ms = 500;

        if (rt_fd >= 0) {
            struct pollfd pfd;
            pfd.fd = rt_fd;
            pfd.events = POLLIN;
            pfd.revents = 0;
            if (poll(&pfd, 1, wait_ms) > 0 && (pfd.revents & POLLIN)) {
                char rbuf[2048];
                ssize_t rn;
                int link_event = 0;
                while ((rn = read(rt_fd, rbuf, sizeof(rbuf))) > 0) {
                    if ((size_t)rn >= sizeof(struct rt_msghdr)) {
                        const struct rt_msghdr *rtm = (const struct rt_msghdr *)rbuf;
                        if (rtm->rtm_type == RTM_IFINFO || rtm->rtm_type == RTM_NEWADDR)
                            link_event = 1;
                    }
                }
                if (link_event) {
                    /* Reset backoff immediately on PF_ROUTE interface/link-up event */
                    for (i = 0; i < g_nic_count; i++) {
                        if (!g_nics[i].has_lease) {
                            g_nics[i].backoff_s = 0;
                            g_nics[i].next_renew = 0;
                        }
                    }
                }
            }
        } else {
            sleep((unsigned)(wait_ms / 1000));
        }
    }
    return 0;
}
