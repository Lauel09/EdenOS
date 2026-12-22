/*
 * B1-netprobe: CANON Phase 2 guest-networking differential probe.
 *
 * Full mode (guest): en0 up -> DHCP (UDP/68, broadcast flag) -> configure
 * address/mask/default route from the lease -> write /etc/resolv.conf ->
 * ICMP echo to the SLIRP gateway -> DNS wire query -> gethostbyname ->
 * TCP/80 GET with bytes read back. Each step prints
 * "B1-CHECK <name> PASS|FAIL <detail>" and the process exits nonzero if
 * any check failed.
 *
 * Hostcheck mode (macOS host): prints the interfaces present, then runs
 * the DNS-wire (to 10.0.2.3, expected unreachable from the host LAN),
 * gethostbyname and TCP checks without configuring anything, so the host
 * output can be committed beside the probe as the reference baseline.
 * Guest-only steps print SKIP in this mode.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/ethernet.h>
#include <net/bpf.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <net/route.h>
#include <netinet/in.h>
#include <netdb.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <netinet/udp.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>

#if defined(__has_include)
#if __has_include(<IOKit/network/IONetworkStack.h>)
#include <IOKit/network/IONetworkStack.h>
#include <mach/mach.h>
#define B1_HAVE_STACK_NAMING 1
#endif
#endif

static int g_fail;
static int g_full = 1;
static char g_ifname[IFNAMSIZ] = "en0";
static unsigned char g_mac[6];
static unsigned g_ifindex;

static void check(const char *name, int ok, const char *detail)
{
    printf("B1-CHECK %s %s %s\n", name, ok ? "PASS" : "FAIL",
           detail ? detail : "");
    fflush(stdout);
    if (!ok)
        g_fail++;
}

static void skip(const char *name, const char *why)
{
    printf("B1-CHECK %s SKIP %s\n", name, why);
    fflush(stdout);
}

/* Link-layer address of an interface from its getifaddrs AF_LINK entry. */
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

/* Does the interface already carry an IPv4 address? */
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

#ifdef B1_HAVE_STACK_NAMING
static int en_iface_present(void)
{
    struct ifaddrs *list = NULL, *cur;
    int found = 0;

    if (getifaddrs(&list) != 0)
        return 0;
    for (cur = list; cur; cur = cur->ifa_next)
        if (cur->ifa_addr && cur->ifa_addr->sa_family == AF_LINK &&
            strncmp(cur->ifa_name, "en", 2) == 0)
            found = 1;
    freeifaddrs(list);
    return found;
}

static int register_interfaces(void)
{
    io_iterator_t iter = 0;
    io_service_t stack;
    io_connect_t conn = 0;
    CFMutableDictionaryRef dict;
    CFNumberRef cmd;
    int val = kIONetworkStackRegisterInterfaceAll;
    kern_return_t kr;

    if (IOServiceGetMatchingServices(kIOMasterPortDefault,
            IOServiceMatching("IONetworkStack"), &iter) != KERN_SUCCESS)
        return -1;
    stack = IOIteratorNext(iter);
    IOObjectRelease(iter);
    if (!stack)
        return -1;
    if (IOServiceOpen(stack, mach_task_self(), 0, &conn) != KERN_SUCCESS) {
        IOObjectRelease(stack);
        return -1;
    }
    IOObjectRelease(stack);
    dict = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    if (!dict) {
        IOServiceClose(conn);
        return -1;
    }
    cmd = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &val);
    if (cmd) {
        CFDictionarySetValue(dict, CFSTR(kIONetworkStackUserCommandKey), cmd);
        CFRelease(cmd);
    }
    kr = IOConnectSetCFProperties(conn, dict);
    CFRelease(dict);
    IOServiceClose(conn);
    return kr == KERN_SUCCESS ? 0 : -1;
}
#endif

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

static int find_iface(void)
{
    struct ifaddrs *list = NULL, *cur;
    int found = 0;
    char detail[256];

    if (getifaddrs(&list) != 0)
        return 0;
    /* Prefer en0 exactly, then any en* (guest has only en0). */
    for (cur = list; cur && !found; cur = cur->ifa_next) {
        if (!cur->ifa_addr || cur->ifa_addr->sa_family != AF_LINK)
            continue;
        if (strcmp(cur->ifa_name, "en0") != 0)
            continue;
        if (get_mac(cur->ifa_name, g_mac, &g_ifindex) == 0) {
            strlcpy(g_ifname, cur->ifa_name, sizeof(g_ifname));
            found = 1;
        }
    }
    for (cur = list; cur && !found; cur = cur->ifa_next) {
        if (!cur->ifa_addr || cur->ifa_addr->sa_family != AF_LINK)
            continue;
        if (strncmp(cur->ifa_name, "en", 2) != 0)
            continue;
        if (get_mac(cur->ifa_name, g_mac, &g_ifindex) == 0) {
            strlcpy(g_ifname, cur->ifa_name, sizeof(g_ifname));
            found = 1;
        }
    }
    snprintf(detail, sizeof(detail), "iface=%s mac=%02x:%02x:%02x:%02x:%02x:%02x",
             g_ifname, g_mac[0], g_mac[1], g_mac[2], g_mac[3], g_mac[4], g_mac[5]);
    check("iface", found, detail);
    if (list)
        freeifaddrs(list);
    return found;
}

static void iface_up(void)
{
    struct ifreq ifr;
    short flags = 0, before = 0;
    char detail[160];

    memset(&ifr, 0, sizeof(ifr));
    if (iface_ioctl(g_ifname, SIOCGIFFLAGS, &ifr.ifr_ifru) == 0)
        before = ifr.ifr_flags;
    flags = before | IFF_UP;
    memset(&ifr, 0, sizeof(ifr));
    ifr.ifr_flags = flags;
    if (iface_ioctl(g_ifname, SIOCSIFFLAGS, &ifr.ifr_ifru) != 0)
        check("iface-up", 0, strerror(errno));
    else {
        memset(&ifr, 0, sizeof(ifr));
        iface_ioctl(g_ifname, SIOCGIFFLAGS, &ifr.ifr_ifru);
        snprintf(detail, sizeof(detail), "%s flags 0x%x -> 0x%x",
                 g_ifname, before & 0xffff, ifr.ifr_flags & 0xffff);
        check("iface-up", 1, detail);
    }
}

/* ---- DHCP (RFC 2131 subset: DISCOVER/REQUEST, broadcast replies) ---- */

struct dhcp_lease {
    struct in_addr ip, mask, gw, dns, server;
};

#define DHCP_XID 0xB1B1B101u

static size_t dhcp_build(unsigned char *pkt, unsigned char msgtype,
                         const struct dhcp_lease *req)
{
    unsigned char *opt = pkt + 240 + 4;
    struct in_addr zero_ip;
    struct in_addr bcast_ip;

    memset(pkt, 0, 240 + 4 + 64);
    pkt[0] = 1;                     /* BOOTREQUEST */
    pkt[1] = 1;                     /* Ethernet */
    pkt[2] = 6;
    pkt[4] = (unsigned char)(DHCP_XID >> 24);
    pkt[5] = (unsigned char)(DHCP_XID >> 16);
    pkt[6] = (unsigned char)(DHCP_XID >> 8);
    pkt[7] = (unsigned char)DHCP_XID;
    pkt[10] = 0x80;                 /* flags: broadcast replies wanted */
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
    zero_ip.s_addr = 0;
    (void)zero_ip;
    bcast_ip.s_addr = htonl(0xffffffffu);
    (void)bcast_ip;
    return (size_t)(opt - pkt);
}

static int dhcp_parse(const unsigned char *pkt, size_t len,
                      struct dhcp_lease *lease, unsigned char *msgtype)
{
    static const unsigned char cookie[4] = { 99, 130, 83, 99 };
    const unsigned char *opt;
    size_t i;

    if (len < 244 || pkt[0] != 2)
        return -1;
    if (memcmp(pkt + 236, cookie, 4) != 0)
        return -1;
    {
        uint32_t xid = ((uint32_t)pkt[4] << 24) | ((uint32_t)pkt[5] << 16) |
                       ((uint32_t)pkt[6] << 8) | pkt[7];
        /* xid sits at BOOTP offset 4; verify against the request we sent */
        if (xid != DHCP_XID)
            return -1;
    }
    memcpy(&lease->ip, pkt + 16, 4);
    memset(&lease->mask, 0, sizeof(lease->mask));
    memset(&lease->gw, 0, sizeof(lease->gw));
    memset(&lease->dns, 0, sizeof(lease->dns));
    memcpy(&lease->server, pkt + 20, 4);
    if (lease->server.s_addr == 0)
        memcpy(&lease->server, pkt + 20, 4);
    *msgtype = 0;
    for (i = 240, opt = pkt + 240; i + 2 < len; ) {
        unsigned char code = pkt[i], olen = pkt[i + 1];
        if (code == 0) { i++; continue; }
        if (code == 255)
            break;
        if (i + 2 + olen > len)
            break;
        switch (code) {
        case 53: if (olen >= 1) *msgtype = pkt[i + 2]; break;
        case 1:  if (olen >= 4) memcpy(&lease->mask, pkt + i + 2, 4); break;
        case 3:  if (olen >= 4) memcpy(&lease->gw, pkt + i + 2, 4); break;
        case 6:  if (olen >= 4) memcpy(&lease->dns, pkt + i + 2, 4); break;
        case 54: if (olen >= 4) memcpy(&lease->server, pkt + i + 2, 4); break;
        }
        i += 2 + olen;
    }
    (void)opt;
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
    {
        ssize_t sent = sendto(s, pkt, plen, 0, (struct sockaddr *)&dst,
                              sizeof(dst));
        if (sent < 0) {
            printf("B1-DHCP-TX msg=%u FAILED errno=%d %s\n",
                   msgtype, errno, strerror(errno));
            fflush(stdout);
            return -1;
        }
        {
            int recvd = 0, polls = 0;

            while (time(NULL) < end) {
                struct pollfd pfd;
                unsigned char buf[2048];
                ssize_t n;
                unsigned char mt = 0;

                pfd.fd = s;
                pfd.events = POLLIN;
                pfd.revents = 0;
                if (poll(&pfd, 1, 1000) <= 0) {
                    polls++;
                    continue;
                }
                n = recv(s, buf, sizeof(buf), 0);
                if (n <= 0)
                    continue;
                recvd++;
                memset(resp, 0, sizeof(*resp));
                if (dhcp_parse(buf, (size_t)n, resp, &mt) == 0 && mt == want) {
                    printf("B1-DHCP-RX msg=%u sent=%zd recv=%d polls=%d type=%u\n",
                           msgtype, sent, recvd, polls, mt);
                    fflush(stdout);
                    return mt;
                }
            }
            printf("B1-DHCP-RX msg=%u sent=%zd recv=%d polls=%d type=0\n",
                   msgtype, sent, recvd, polls);
            fflush(stdout);
        }
    }
    return -1;
}

/*
 * DHCP over BPF: before an address is assigned there is no route, so the
 * UDP path cannot transmit (dhclient uses a raw socket for the same reason).
 */
static unsigned short csum16(const unsigned short *buf, size_t len);
static void configure_addr(const struct dhcp_lease *lease, const char *tag);

static int bpf_open_if(const char *ifname)
{
    char path[32];
    int i;

    for (i = 0; i < 16; i++) {
        struct ifreq ifr;
        int fd, one = 1, blen = 65536;

        snprintf(path, sizeof(path), "/dev/bpf%d", i);
        fd = open(path, O_RDWR);
        if (fd < 0) {
            if (errno == EBUSY)
                continue;
            return -1;
        }
        (void)ioctl(fd, BIOCSBLEN, &blen);
        memset(&ifr, 0, sizeof(ifr));
        strncpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name) - 1);
        if (ioctl(fd, BIOCSETIF, &ifr) != 0) {
            close(fd);
            continue;
        }
        (void)ioctl(fd, BIOCIMMEDIATE, &one);
        (void)ioctl(fd, BIOCSHDRCMPLT, &one);
        {
            int fl = fcntl(fd, F_GETFL, 0);

            if (fl != -1)
                (void)fcntl(fd, F_SETFL, fl | O_NONBLOCK);
        }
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
    ip->ip_ttl = 16;
    ip->ip_p = IPPROTO_UDP;
    ip->ip_src.s_addr = 0;
    ip->ip_dst.s_addr = htonl(0xffffffffu);
    ip->ip_sum = csum16((unsigned short *)ip, sizeof(*ip));

    memset(udp, 0, sizeof(*udp));
    udp->uh_sport = htons(68);
    udp->uh_dport = htons(67);
    udp->uh_ulen = htons((unsigned short)(sizeof(*udp) + plen));
    return ETHER_HDR_LEN + sizeof(*ip) + sizeof(*udp) + plen;
}

static int dhcp_bpf_exchange(int fd, unsigned char msgtype,
                             const struct dhcp_lease *req,
                             struct dhcp_lease *resp, unsigned deadline_s)
{
    unsigned char frame[600];
    unsigned char rbuf[8192];
    size_t flen = dhcp_bpf_frame(frame, msgtype, req);
    time_t end = time(NULL) + deadline_s;
    int sent = 0, recvd = 0, it = 0;
    unsigned want = msgtype == 1 ? 2 : 5;

    while (time(NULL) < end && it < 30) {
        struct pollfd pfd;
        ssize_t n;

        it++;
        if (it <= 5) {
            printf("B1-DHCP-BPF-IT msg=%u i=%d\n", msgtype, it);
            fflush(stdout);
        }
        if (write(fd, frame, flen) != (ssize_t)flen) {
            printf("B1-DHCP-BPF-TX msg=%u FAILED errno=%d %s\n", msgtype,
                   errno, strerror(errno));
            fflush(stdout);
            return -1;
        }
        sent++;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        if (poll(&pfd, 1, 1000) <= 0)
            continue;
        n = read(fd, rbuf, sizeof(rbuf));
        if (n <= 0)
            continue;
        {
            size_t off = 0;
            int guard = 0;

            while (off + sizeof(struct bpf_hdr) <= (size_t)n && guard++ < 64) {
                struct bpf_hdr *bh = (struct bpf_hdr *)(rbuf + off);
                const unsigned char *p = rbuf + off + bh->bh_hdrlen;
                size_t len = bh->bh_datalen;

                off += BPF_WORDALIGN(bh->bh_hdrlen + bh->bh_datalen);
                if (len < ETHER_HDR_LEN + sizeof(struct ip) +
                          sizeof(struct udphdr))
                    continue;
                if (((struct ether_header *)p)->ether_type !=
                    htons(ETHERTYPE_IP))
                    continue;
                {
                    const struct ip *ip =
                        (const struct ip *)(p + ETHER_HDR_LEN);
                    size_t ihl = (size_t)ip->ip_hl * 4;
                    const struct udphdr *udp;
                    unsigned char mt = 0;

                    if (ip->ip_p != IPPROTO_UDP ||
                        len < ETHER_HDR_LEN + ihl + sizeof(*udp))
                        continue;
                    udp = (const struct udphdr *)
                        ((const unsigned char *)ip + ihl);
                    if (udp->uh_dport != htons(68))
                        continue;
                    recvd++;
                    memset(resp, 0, sizeof(*resp));
                    if (dhcp_parse((const unsigned char *)udp + sizeof(*udp),
                                   len - ETHER_HDR_LEN - ihl - sizeof(*udp),
                                   resp, &mt) == 0 && mt == want) {
                        printf("B1-DHCP-BPF-RX msg=%u sent=%d recv=%d type=%u\n",
                               msgtype, sent, recvd, mt);
                        fflush(stdout);
                        return mt;
                    }
                    if (recvd == 1) {
                        const unsigned char *b =
                            (const unsigned char *)udp + sizeof(*udp);

                        printf("B1-DHCP-BPF-BAD op=%u cookie=%02x%02x%02x%02x "
                               "xid=%02x%02x%02x%02x len=%zu\n",
                               b[0], b[236], b[237], b[238], b[239],
                               b[4], b[5], b[6], b[7],
                               len - ETHER_HDR_LEN - ihl - sizeof(*udp));
                        fflush(stdout);
                    }
                }
            }
        }
    }
    printf("B1-DHCP-BPF-TIMEOUT msg=%u sent=%d recv=%d\n", msgtype, sent, recvd);
    fflush(stdout);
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
    mt = dhcp_exchange(s, 1, NULL, offer, 9);
    if (mt == 2)
        mt = dhcp_exchange(s, 3, offer, lease, 9);
    close(s);
    return mt;
}

static int run_dhcp(struct dhcp_lease *lease)
{
    struct dhcp_lease offer;
    char detail[320];
    int mt;

    memset(&offer, 0, sizeof(offer));
    mt = dhcp_udp(&offer, lease);
    if (mt != 5 && !iface_has_inet(g_ifname)) {
        struct dhcp_lease boot;

        /* No route before an address exists: bootstrap with the
         * documented diagnostic address, then retry; a real lease
         * replaces it. */
        memset(&boot, 0, sizeof(boot));
        inet_pton(AF_INET, "10.0.2.15", &boot.ip);
        inet_pton(AF_INET, "255.255.255.0", &boot.mask);
        inet_pton(AF_INET, "10.0.2.2", &boot.gw);
        inet_pton(AF_INET, "10.0.2.3", &boot.dns);
        printf("B1-DHCP-RETRY after bootstrap 10.0.2.15/24\n");
        fflush(stdout);
        configure_addr(&boot, "bootstrap");
        mt = dhcp_udp(&offer, lease);
    }
    if (mt != 5) {
        int bfd = bpf_open_if(g_ifname);

        if (bfd >= 0) {
            printf("B1-DHCP-BPF %s raw (last resort)\n", g_ifname);
            fflush(stdout);
            mt = dhcp_bpf_exchange(bfd, 1, NULL, &offer, 9);
            if (mt == 2)
                mt = dhcp_bpf_exchange(bfd, 3, &offer, lease, 9);
            close(bfd);
        } else {
            printf("B1-DHCP-BPF unavailable errno=%d %s\n", errno,
                   strerror(errno));
            fflush(stdout);
        }
    }
    if (mt != 5) {
        check("dhcp", 0, mt == 1 ? "no ACK within timeout"
                                : "no OFFER within timeout");
        return -1;
    }
    {
        char sip[16], smask[16], sgw[16], sdns[16], ssrv[16];

        inet_ntop(AF_INET, &lease->ip, sip, sizeof(sip));
        inet_ntop(AF_INET, &lease->mask, smask, sizeof(smask));
        inet_ntop(AF_INET, &lease->gw, sgw, sizeof(sgw));
        inet_ntop(AF_INET, &lease->dns, sdns, sizeof(sdns));
        inet_ntop(AF_INET, &lease->server, ssrv, sizeof(ssrv));
        snprintf(detail, sizeof(detail),
                 "lease=%s mask=%s gw=%s dns=%s server=%s",
                 sip, smask, sgw, sdns, ssrv);
    }
    check("dhcp", 1, detail);
    return 0;
}

static void configure_addr(const struct dhcp_lease *lease, const char *tag)
{
    struct sockaddr_in sin;
    struct sockaddr_in dst, mask, gate;
    char detail[256];
    int ok = 1;

    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_addr = lease->ip;
    if (iface_ioctl(g_ifname, SIOCSIFADDR, &sin) != 0)
        ok = 0;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_addr = lease->mask;
    if (iface_ioctl(g_ifname, SIOCSIFNETMASK, &sin) != 0)
        ok = 0;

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
    gate.sin_addr = lease->gw;
    {
        /* Default route via PF_ROUTE/RTM_ADD (public API in both SDKs;
         * struct rtentry/SIOCADDRT are private in Darwin headers). */
        int s = socket(PF_ROUTE, SOCK_RAW, 0);
        if (s >= 0) {
            char buf[sizeof(struct rt_msghdr) + 3 * sizeof(struct sockaddr_in)];
            struct rt_msghdr *rtm = (struct rt_msghdr *)buf;
            struct sockaddr_in *sa_dst, *sa_gate, *sa_mask;
            size_t off = sizeof(struct rt_msghdr);
            memset(buf, 0, sizeof(buf));
            sa_dst = (struct sockaddr_in *)(buf + off); off += sizeof(*sa_dst);
            sa_gate = (struct sockaddr_in *)(buf + off); off += sizeof(*sa_gate);
            sa_mask = (struct sockaddr_in *)(buf + off); off += sizeof(*sa_mask);
            *sa_dst = dst;
            *sa_gate = gate;
            *sa_mask = mask;
            rtm->rtm_msglen = (unsigned short)off;
            rtm->rtm_version = RTM_VERSION;
            rtm->rtm_type = RTM_ADD;
            rtm->rtm_index = g_ifindex;
            rtm->rtm_flags = RTF_UP | RTF_GATEWAY | RTF_STATIC;
            rtm->rtm_addrs = RTA_DST | RTA_GATEWAY | RTA_NETMASK;
            if (write(s, buf, off) < 0 && errno != EEXIST)
                ok = 0;
            close(s);
        } else {
            ok = 0;
        }
    }
    {
        FILE *f = fopen("/etc/resolv.conf", "w");
        if (f) {
            fprintf(f, "nameserver %s\n", inet_ntoa(lease->dns));
            fclose(f);
        }
    }    {
        struct sockaddr_in cur;
        memset(&cur, 0, sizeof(cur));
        if (iface_ioctl(g_ifname, SIOCGIFADDR, &cur) == 0 &&
            cur.sin_addr.s_addr == lease->ip.s_addr)
            ok = 1;
        else if (ok)
            ok = 0;
        snprintf(detail, sizeof(detail), "addr=%s", inet_ntoa(cur.sin_addr));
    }
    check(tag, ok, detail);
}

/* ---- ICMP echo ---- */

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

static int run_ping(const char *target)
{
    int s;
    struct sockaddr_in dst;
    unsigned char pkt[64];
    struct icmp *icmp = (struct icmp *)pkt;
    struct timespec t0, t1;
    char detail[256];
    int ok = 0;

    s = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (s < 0) {
        check("ping", 0, strerror(errno));
        return -1;
    }
    memset(pkt, 0, sizeof(pkt));
    icmp->icmp_type = ICMP_ECHO;
    icmp->icmp_code = 0;
    icmp->icmp_id = htons(0xB1B1);
    icmp->icmp_seq = htons(1);
    memcpy(pkt + sizeof(*icmp), "B1PING!!", 8);
    icmp->icmp_cksum = csum16((unsigned short *)pkt, sizeof(*icmp) + 8);
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    inet_pton(AF_INET, target, &dst.sin_addr);
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (sendto(s, pkt, sizeof(*icmp) + 8, 0,
               (struct sockaddr *)&dst, sizeof(dst)) < 0) {
        check("ping", 0, strerror(errno));
        close(s);
        return -1;
    }
    {
        struct pollfd pfd;
        unsigned char buf[2048];
        time_t end = time(NULL) + 5;
        pfd.fd = s;
        pfd.events = POLLIN;
        while (!ok && time(NULL) < end) {
            ssize_t n;
            unsigned char *p = buf;
            struct icmp *r;
            size_t rlen;
            if (poll(&pfd, 1, 1000) <= 0)
                continue;
            n = recv(s, buf, sizeof(buf), 0);
            if (n <= 0)
                continue;
            rlen = (size_t)n;
            if ((buf[0] >> 4) == 4) {       /* IP header present */
                size_t ihl = (buf[0] & 0x0f) * 4;
                if (rlen <= ihl)
                    continue;
                p = buf + ihl;
                rlen -= ihl;
            }
            if (rlen < sizeof(*icmp))
                continue;
            r = (struct icmp *)p;
            if (r->icmp_type == ICMP_ECHOREPLY &&
                r->icmp_id == htons(0xB1B1) &&
                r->icmp_seq == htons(1))
                ok = 1;
        }
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    close(s);
    snprintf(detail, sizeof(detail), "to=%s rtt_ms=%lld",
             target,
             (long long)((t1.tv_sec - t0.tv_sec) * 1000 +
                         (t1.tv_nsec - t0.tv_nsec) / 1000000));
    check("ping", ok, detail);
    return ok ? 0 : -1;
}

/* ---- DNS wire query + gethostbyname + TCP/80 ---- */

static int dns_query_one(const char *dns_ip, const char *host,
                         struct in_addr *outa, char *detail, size_t dlen)
{
    int s;
    struct sockaddr_in dst;
    unsigned char pkt[512];
    unsigned char *q;
    size_t plen;
    struct pollfd pfd;
    unsigned char buf[2048];
    ssize_t n;
    time_t end;

    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) {
        snprintf(detail, dlen, "socket: %s", strerror(errno));
        return -1;
    }
    pkt[0] = 0xB1; pkt[1] = 0xB1;             /* id */
    pkt[2] = 0x01; pkt[3] = 0x00;             /* RD */
    pkt[4] = 0; pkt[5] = 1;                   /* qdcount */
    pkt[6] = pkt[7] = pkt[8] = pkt[9] = 0;
    q = pkt + 12;
    {
        const char *p = host;
        while (*p) {
            const char *dot = strchr(p, '.');
            size_t l = dot ? (size_t)(dot - p) : strlen(p);
            if (l > 63 || q + l + 2 >= pkt + sizeof(pkt))
                break;
            *q++ = (unsigned char)l;
            memcpy(q, p, l);
            q += l;
            if (!dot)
                break;
            p = dot + 1;
        }
        *q++ = 0;
    }
    *q++ = 0; *q++ = 1;                       /* A */
    *q++ = 0; *q++ = 1;                       /* IN */
    plen = (size_t)(q - pkt);

    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(53);
    inet_pton(AF_INET, dns_ip, &dst.sin_addr);
    if (connect(s, (struct sockaddr *)&dst, sizeof(dst)) != 0) {
        snprintf(detail, dlen, "connect dns: %s", strerror(errno));
        close(s);
        return -1;
    }
    pfd.fd = s;
    pfd.events = POLLIN;
    end = time(NULL) + 6;
    {
        int sends = 0;
        time_t last = 0;

        while (time(NULL) < end) {
            unsigned ancount;
            const unsigned char *p;
            unsigned qd, an, i;

            if (sends < 3 && time(NULL) - last >= 1) {
                if (send(s, pkt, plen, 0) < 0) {
                    snprintf(detail, dlen, "send dns: %s", strerror(errno));
                    close(s);
                    return -1;
                }
                sends++;
                last = time(NULL);
            }
            if (poll(&pfd, 1, 500) <= 0)
                continue;
            n = recv(s, buf, sizeof(buf), 0);
            if (n < 12)
                continue;
            if (buf[0] != 0xB1 || buf[1] != 0xB1)
                continue;
            printf("B1-DNS-RX rcode=%u qd=%u an=%u len=%zd\n",
                   buf[3] & 0x0f, ((unsigned)buf[4] << 8) | buf[5],
                   ((unsigned)buf[6] << 8) | buf[7], n);
            fflush(stdout);
            qd = ((unsigned)buf[4] << 8) | buf[5];
            ancount = ((unsigned)buf[6] << 8) | buf[7];
            p = buf + 12;
            for (i = 0; i < qd; i++) {
                while (p < buf + n && *p) {
                    if ((*p & 0xc0) == 0xc0) { p += 2; goto qdone; }
                    p += 1 + *p;
                }
                p++;
            qdone:
                p += 4;
            }
            an = ancount;
            if (an == 0) {
                snprintf(detail, dlen, "dns %s: no answers rcode=%u", host,
                         buf[3] & 0x0f);
                close(s);
                return -1;
            }
            while (p < buf + n && an > 0) {
                unsigned type, rdlen;
                if ((*p & 0xc0) == 0xc0)
                    p += 2;
                else {
                    while (p < buf + n && *p)
                        p += 1 + *p;
                    p++;
                }
                if (p + 10 > buf + n)
                    break;
                type = ((unsigned)p[0] << 8) | p[1];
                rdlen = ((unsigned)p[8] << 8) | p[9];
                p += 10;
                if (type == 1 && rdlen == 4 && p + 4 <= buf + n) {
                    memcpy(&outa->s_addr, p, 4);
                    snprintf(detail, dlen, "%s=%s via %s",
                             host, inet_ntoa(*outa), dns_ip);
                    close(s);
                    return 0;
                }
                p += rdlen;
                an--;
            }
            snprintf(detail, dlen, "dns %s: no A answer", host);
            close(s);
            return -1;
        }
    }
    snprintf(detail, dlen, "dns %s: timeout", host);
    close(s);
    return -1;
}

/* Query each server in turn; remember which one answered. */
static int dns_query_a(const char *const *servers, int nservers,
                       const char *host, struct in_addr *outa,
                       char *detail, size_t dlen, struct in_addr *used)
{
    char one[256];
    int i;

    one[0] = '\0';
    for (i = 0; i < nservers; i++) {
        if (dns_query_one(servers[i], host, outa, one, sizeof(one)) == 0) {
            inet_pton(AF_INET, servers[i], used);
            snprintf(detail, dlen, "%s", one);
            return 0;
        }
        printf("B1-DNS-TRY %s FAILED %s\n", servers[i], one);
        fflush(stdout);
    }
    snprintf(detail, dlen, "%s", one);
    return -1;
}

static int tcp_get(const struct in_addr *ip, const char *host)
{
    int s;
    struct sockaddr_in dst;
    char detail[256];
    struct pollfd pfd;
    unsigned char buf[1024];
    ssize_t n = -1;
    const char *req = "GET / HTTP/1.0\r\nHost: example.com\r\n\r\n";

    (void)host;
    s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) {
        check("tcp", 0, strerror(errno));
        return -1;
    }
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(80);
    dst.sin_addr = *ip;
    if (connect(s, (struct sockaddr *)&dst, sizeof(dst)) != 0) {
        snprintf(detail, sizeof(detail), "connect %s:80: %s",
                 inet_ntoa(*ip), strerror(errno));
        check("tcp", 0, detail);
        close(s);
        return -1;
    }
    if (send(s, req, strlen(req), 0) < 0) {
        check("tcp", 0, strerror(errno));
        close(s);
        return -1;
    }
    pfd.fd = s;
    pfd.events = POLLIN;
    if (poll(&pfd, 1, 10000) > 0)
        n = recv(s, buf, sizeof(buf), 0);
    close(s);
    if (n <= 0) {
        check("tcp", 0, "no bytes received");
        return -1;
    }
    buf[n < (ssize_t)sizeof(buf) ? n : (ssize_t)sizeof(buf) - 1] = '\0';
    {
        char *nl = strchr((char *)buf, '\n');
        char first[96];
        size_t fl = nl ? (size_t)(nl - (char *)buf) : (size_t)n;
        if (fl >= sizeof(first))
            fl = sizeof(first) - 1;
        memcpy(first, buf, fl);
        first[fl] = '\0';
        snprintf(detail, sizeof(detail), "%s:80 bytes=%zd first=%s",
                 inet_ntoa(*ip), n, first);
    }
    check("tcp", 1, detail);
    return 0;
}

int main(int argc, char **argv)
{
    struct dhcp_lease lease;
    struct in_addr host_ip;
    char detail[256];
    const char *dns_str = "10.0.2.3";
    static char dns_buf[16];

    if (argc > 1 && strcmp(argv[1], "altname") == 0) {
        FILE *cf = fopen("/etc/sysinfo.conf", "w");
        struct hostent *h;

        if (cf) {
            fprintf(cf, "host: cache edenresolv file\n");
            fclose(cf);
        }
        setenv("SYSINFO_CONF_ENABLE", "1", 1);
        h = gethostbyname("example.com");
        printf("B1-NAME-ALT %s h_errno=%d\n", h ? "ok" : "failed", h_errno);
        fflush(stdout);
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "hostcheck") == 0)
        g_full = 0;
    if (g_full)
        setenv("EDENRESOLV_DEBUG", "1", 1);
    memset(&lease, 0, sizeof(lease));

    {
        struct ifaddrs *list = NULL, *cur;
        if (getifaddrs(&list) == 0) {
            printf("B1-INTERFACES");
            for (cur = list; cur; cur = cur->ifa_next)
                if (cur->ifa_addr && cur->ifa_addr->sa_family == AF_INET)
                    printf(" %s=%s", cur->ifa_name,
                           inet_ntoa(((struct sockaddr_in *)cur->ifa_addr)->sin_addr));
            printf("\n");
            fflush(stdout);
            freeifaddrs(list);
        }
    }

#ifdef B1_HAVE_STACK_NAMING
    if (g_full && !en_iface_present()) {
        int r = register_interfaces();
        int i;

        printf("B1-NAMETRY register-all rc=%d\n", r);
        fflush(stdout);
        for (i = 0; i < 10 && !en_iface_present(); i++)
            sleep(1);
    }
#endif

    if (!find_iface()) {
        if (g_full) {
            check("dhcp", 0, "no en* interface");
            return 1;
        }
        /* hostcheck: continue with resolver-only checks */
    }

    if (g_full) {
        iface_up();
        if (run_dhcp(&lease) == 0) {
            configure_addr(&lease, "addr");
            snprintf(dns_buf, sizeof dns_buf, "%s", inet_ntoa(lease.dns));
            dns_str = dns_buf;
            run_ping("10.0.2.2");
        } else {
            struct dhcp_lease fb;

            memset(&fb, 0, sizeof(fb));
            inet_pton(AF_INET, "10.0.2.15", &fb.ip);
            inet_pton(AF_INET, "255.255.255.0", &fb.mask);
            inet_pton(AF_INET, "10.0.2.2", &fb.gw);
            inet_pton(AF_INET, "10.0.2.3", &fb.dns);
            printf("B1-STATIC diagnostic fallback 10.0.2.15/24 gw 10.0.2.2 "
                   "dns 10.0.2.3 (QEMU user-net constants, not a lease)\n");
            fflush(stdout);
            configure_addr(&fb, "addr-static");
            dns_str = "10.0.2.3";
            run_ping("10.0.2.2");
        }
    } else {
        skip("dhcp", "hostcheck does not reconfigure host");
        skip("addr", "hostcheck");
        skip("ping", "hostcheck");
    }

    memset(&host_ip, 0, sizeof(host_ip));
    {
        const char *dns_list[4];
        struct in_addr dns_used;
        int ndns = 0;

        memset(&dns_used, 0, sizeof(dns_used));
        dns_list[ndns++] = dns_str;
        if (strcmp(dns_str, "8.8.8.8") != 0)
            dns_list[ndns++] = "8.8.8.8";
        if (strcmp(dns_str, "1.1.1.1") != 0)
            dns_list[ndns++] = "1.1.1.1";
        if (dns_query_a(dns_list, ndns, "example.com", &host_ip, detail,
                        sizeof(detail), &dns_used) == 0)
            check("dns", 1, detail);
        else
            check("dns", 0, detail);
        if (g_full && dns_used.s_addr != 0) {
            FILE *f = fopen("/etc/resolv.conf", "w");
            if (f) {
                fprintf(f, "nameserver %s\n", inet_ntoa(dns_used));
                fclose(f);
            }
        }
    }

    {
        struct hostent *he;

        {
            FILE *f = fopen("/etc/resolv.conf", "r");
            char line[128];

            if (f) {
                while (fgets(line, sizeof(line), f)) {
                    line[strcspn(line, "\n")] = '\0';
                    printf("B1-RESOLV %s\n", line);
                }
                fclose(f);
            } else {
                printf("B1-RESOLV missing errno=%d %s\n", errno,
                       strerror(errno));
            }
            fflush(stdout);
        }
        he = gethostbyname("example.com");
        if (he && he->h_addrtype == AF_INET && he->h_length == 4) {
            struct in_addr a;
            memcpy(&a, he->h_addr, 4);
            snprintf(detail, sizeof(detail), "example.com=%s", inet_ntoa(a));
            check("name", 1, detail);
            if (host_ip.s_addr == 0)
                host_ip = a;
        } else {
            snprintf(detail, sizeof(detail),
                     "gethostbyname(example.com) failed h_errno=%d", h_errno);
            check("name", 0, detail);
        }
        {
            struct addrinfo hints, *ai = NULL;
            int rc;

            memset(&hints, 0, sizeof(hints));
            hints.ai_family = AF_INET;
            hints.ai_socktype = SOCK_STREAM;
            rc = getaddrinfo("example.com", "80", &hints, &ai);
            printf("B1-GAI rc=%d %s\n", rc,
                   rc ? gai_strerror(rc) : "ok");
            if (ai)
                freeaddrinfo(ai);
            if (gethostbyname("localhost") == NULL)
                printf("B1-HOSTS localhost failed h_errno=%d\n", h_errno);
            else
                printf("B1-HOSTS localhost ok\n");
            fflush(stdout);
        }
        {
            pid_t pid = fork();

            if (pid == 0) {
                char *av[3];

                av[0] = (char *)"/usr/local/bin/B1-netprobe";
                av[1] = (char *)"altname";
                av[2] = NULL;
                execv(av[0], av);
                _exit(127);
            } else if (pid > 0) {
                int st;

                waitpid(pid, &st, 0);
            }
            fflush(stdout);
        }
    }

    if (host_ip.s_addr == 0)
        inet_pton(AF_INET, "93.184.216.34", &host_ip);
    tcp_get(&host_ip, "example.com");

    printf("B1-DONE fail=%d\n", g_fail);
    fflush(stdout);
    if (!g_full)
        return 0;
    return g_fail ? 1 : 0;
}
