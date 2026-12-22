/*
 * SPDX-License-Identifier: MPL-2.0
 *
 * B17-probe: differential Bonjour/mDNS probe (CANON Phase 2).
 * Same binary logic on the macOS host (hostcheck) and in the ravynOS guest:
 * daemon socket/pid, DNS-SD register -> browse -> resolve round trip,
 * getaddrinfo of the resolved .local host, connect back to the service port,
 * and a raw multicast UDP/5353 query answered by the daemon.
 *
 * Guest: B17-probe guest [--check <host golden>]
 * Host:  B17-probe hostcheck
 *
 * Every step prints "B17-CHECK <name> PASS|FAIL|SKIP <detail>"; the exit
 * status is nonzero if any check failed. --check compares this run against
 * the host golden: every check the host PASSed must PASS here too.
 */
#include <arpa/inet.h>
#include <dns_sd.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define MAXCHK 40
#define NAMELEN 40

static int g_fail;
static int g_pass;
static int g_skip;
static char g_names[MAXCHK][NAMELEN];
static int g_stats[MAXCHK];
static int g_nchk;

static DNSServiceRef g_ref;
static DNSServiceRef g_reg_ref;
static int g_done;
static int g_err;
static int g_found;
static int g_res_ok;
static char g_instance[80];
static char g_host[256];
static char g_regtype[80];
static char g_domain[80];
static unsigned g_svcport;

static long now_ms(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static void check(const char *name, int ok, const char *detail)
{
    printf("B17-CHECK %s %s %s\n", name, ok ? "PASS" : "FAIL", detail);
    fflush(stdout);
    if (ok)
        g_pass++;
    else
        g_fail++;
    if (g_nchk < MAXCHK) {
        snprintf(g_names[g_nchk], NAMELEN, "%s", name);
        g_stats[g_nchk] = ok ? 1 : 0;
        g_nchk++;
    }
}

static void skip(const char *name, const char *why)
{
    printf("B17-CHECK %s SKIP %s\n", name, why);
    fflush(stdout);
    g_skip++;
    if (g_nchk < MAXCHK) {
        snprintf(g_names[g_nchk], NAMELEN, "%s", name);
        g_stats[g_nchk] = 2;
        g_nchk++;
    }
}

static int status_of(const char *name)
{
    int i;

    for (i = 0; i < g_nchk; i++)
        if (strcmp(g_names[i], name) == 0)
            return g_stats[i];
    return -1;
}

static long read_pid(void)
{
    FILE *f = fopen("/var/run/mDNSResponder.pid", "r");
    long pid = 0;

    if (f != NULL) {
        if (fscanf(f, "%ld", &pid) != 1)
            pid = 0;
        fclose(f);
    }
    return pid;
}

static size_t build_query(unsigned char *pkt, const char *name, uint16_t type)
{
    unsigned char *p = pkt;
    size_t len;

    memset(pkt, 0, 12);
    pkt[5] = 1;
    p += 12;
    for (;;) {
        const char *dot = strchr(name, '.');
        len = dot != NULL ? (size_t)(dot - name) : strlen(name);
        if (len == 0)
            break;
        *p++ = (unsigned char)len;
        memcpy(p, name, len);
        p += len;
        if (dot == NULL)
            break;
        name = dot + 1;
    }
    *p++ = 0;
    *p++ = (unsigned char)(type >> 8);
    *p++ = (unsigned char)(type & 0xff);
    *p++ = 0;
    *p++ = 1;
    return (size_t)(p - pkt);
}

static struct in_addr ipv4_iface(void)
{
    struct ifaddrs *ifa, *p;
    struct in_addr best, lo;

    best.s_addr = 0;
    lo.s_addr = 0;
    if (getifaddrs(&ifa) == 0) {
        for (p = ifa; p != NULL; p = p->ifa_next) {
            struct in_addr a;

            if (p->ifa_addr == NULL || p->ifa_addr->sa_family != AF_INET)
                continue;
            a = ((struct sockaddr_in *)p->ifa_addr)->sin_addr;
            if (a.s_addr == htonl(INADDR_LOOPBACK)) {
                lo = a;
                continue;
            }
            if (best.s_addr == 0)
                best = a;
        }
        freeifaddrs(ifa);
    }
    if (best.s_addr == 0)
        best = lo;
    return best;
}

static struct in_addr wait_ipv4(int timeout_ms)
{
    long deadline = now_ms() + timeout_ms;
    struct in_addr a = ipv4_iface();

    while ((a.s_addr == 0 || a.s_addr == htonl(INADDR_LOOPBACK)) &&
           now_ms() < deadline) {
        usleep(200000);
        a = ipv4_iface();
    }
    printf("B17-WAIT iface=%s wait_ms=%ld\n", inet_ntoa(a),
           timeout_ms - (deadline - now_ms()));
    fflush(stdout);
    return a;
}

/*
 * The arm64 image runs no DHCP client, so the NIC has no IPv4 address at
 * boot and mDNS would only ever see loopback. mDNS is link-local by design:
 * give the first non-loopback interface a 169.254/16 address, then SIGHUP
 * the daemon so it rescans its interfaces (PosixDaemon Reconfigure path).
 * Guest only: never touches a real host's configuration.
 */
static int find_iface(char *name, size_t n, int verbose)
{
    struct ifaddrs *ifa, *p;
    char first[IFNAMSIZ] = "", up[IFNAMSIZ] = "";
    int i;

    name[0] = '\0';
    if (getifaddrs(&ifa) != 0) {
        if (verbose)
            printf("B17-NET getifaddrs errno=%d\n", errno);
        return -1;
    }
    for (p = ifa; p != NULL; p = p->ifa_next) {
        int fam = p->ifa_addr != NULL ? p->ifa_addr->sa_family : -1;

        if (verbose)
            printf("B17-NET entry name=%s family=%d flags=0x%x\n",
                   p->ifa_name != NULL ? p->ifa_name : "-", fam,
                   p->ifa_flags);
        if (fam != AF_LINK || (p->ifa_flags & IFF_LOOPBACK))
            continue;
        if (first[0] == '\0')
            snprintf(first, sizeof(first), "%s", p->ifa_name);
        if ((p->ifa_flags & IFF_UP) && up[0] == '\0')
            snprintf(up, sizeof(up), "%s", p->ifa_name);
    }
    freeifaddrs(ifa);
    snprintf(name, n, "%s", up[0] != '\0' ? up : first);
    for (i = 0; name[0] == '\0' && i < 4; i++) {
        snprintf(name, n, "en%d", i);
        if (if_nametoindex(name) == 0)
            name[0] = '\0';
    }
    return name[0] != '\0' ? 0 : -1;
}

static int configure_guest_iface(void)
{
    char name[IFNAMSIZ];
    struct ifreq ifr;
    struct ifaliasreq ifra;
    struct sockaddr_in *sin;
    struct in_addr lo;
    long deadline;
    int s, rc, tries = 0;

    lo.s_addr = htonl(INADDR_LOOPBACK);
    if (ipv4_iface().s_addr != 0 && ipv4_iface().s_addr != lo.s_addr)
        return 0;
    deadline = now_ms() + 15000;
    while (find_iface(name, sizeof(name), tries == 0) != 0) {
        if (now_ms() >= deadline) {
            printf("B17-NET no non-loopback interface after 15s\n");
            return -1;
        }
        tries++;
        usleep(500000);
    }
    printf("B17-NET iface=%s index=%u\n", name, if_nametoindex(name));
    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) {
        printf("B17-NET iface=%s socket errno=%d\n", name, errno);
        return -1;
    }
    memset(&ifr, 0, sizeof(ifr));
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", name);
    if (ioctl(s, SIOCGIFFLAGS, &ifr) != 0) {
        printf("B17-NET iface=%s getflags errno=%d\n", name, errno);
        close(s);
        return -1;
    }
    printf("B17-NET iface=%s flags=0x%x\n", name, ifr.ifr_flags);
    if (!(ifr.ifr_flags & IFF_UP)) {
        ifr.ifr_flags |= IFF_UP;
        rc = ioctl(s, SIOCSIFFLAGS, &ifr);
        printf("B17-NET iface=%s set-up rc=%d errno=%d\n", name, rc,
               rc == 0 ? 0 : errno);
    }
    memset(&ifra, 0, sizeof(ifra));
    snprintf(ifra.ifra_name, sizeof(ifra.ifra_name), "%s", name);
    sin = (struct sockaddr_in *)&ifra.ifra_addr;
    sin->sin_len = sizeof(*sin);
    sin->sin_family = AF_INET;
    inet_aton("169.254.17.17", &sin->sin_addr);
    sin = (struct sockaddr_in *)&ifra.ifra_mask;
    sin->sin_len = sizeof(*sin);
    sin->sin_family = AF_INET;
    inet_aton("255.255.0.0", &sin->sin_addr);
    sin = (struct sockaddr_in *)&ifra.ifra_broadaddr;
    sin->sin_len = sizeof(*sin);
    sin->sin_family = AF_INET;
    inet_aton("169.254.255.255", &sin->sin_addr);
    rc = ioctl(s, SIOCAIFADDR, &ifra);
    printf("B17-NET configure %s addr=169.254.17.17 rc=%d errno=%d\n",
           name, rc, rc == 0 ? 0 : errno);
    fflush(stdout);
    close(s);
    if (rc == 0) {
        long pid = read_pid();

        if (pid > 1) {
            kill((pid_t)pid, SIGHUP);
            usleep(1000000);
        }
    }
    return rc;
}

static void do_multicast(void)
{
    int s, one = 1, ok = 0, recvcount = 0, ancount = -1, nsent = 0;
    long next_send;
    struct sockaddr_in sin, dst, from;
    struct ip_mreq mreq;
    struct in_addr ia;
    unsigned char q[160], buf[1024];
    size_t qlen;
    long deadline;
    char fromip[32] = "-";
    char ifip[32] = "-";
    char detail[200];

    ia = ipv4_iface();
    snprintf(ifip, sizeof(ifip), "%s", inet_ntoa(ia));
    s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) {
        check("mdns.multicast", 0, "socket failed");
        return;
    }
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    setsockopt(s, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
    if (setsockopt(s, IPPROTO_IP, IP_MULTICAST_LOOP, &one, sizeof(one)) != 0)
        printf("B17-NET multicast-loop errno=%d\n", errno);
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons(5353);
    sin.sin_addr.s_addr = INADDR_ANY;
    memset(&mreq, 0, sizeof(mreq));
    inet_aton("224.0.0.251", &mreq.imr_multiaddr);
    mreq.imr_interface = ia;
    if (bind(s, (struct sockaddr *)&sin, sizeof(sin)) != 0 ||
        (ia.s_addr != 0 &&
         setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &ia, sizeof(ia)) != 0) ||
        setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq)) != 0) {
        snprintf(detail, sizeof(detail), "port=5353 iface=%s setup errno=%d",
                 ifip, errno);
        check("mdns.multicast", 0, detail);
        close(s);
        return;
    }
    qlen = build_query(q, "_b17._tcp.local", 12);
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port = htons(5353);
    inet_aton("224.0.0.251", &dst.sin_addr);
    deadline = now_ms() + 5000;
    next_send = 0;
    while (!ok && now_ms() < deadline) {
        struct pollfd pfd;
        long now = now_ms();
        int left = (int)(deadline - now);

        if (now >= next_send) {
            if (sendto(s, q, qlen, 0, (struct sockaddr *)&dst, sizeof(dst)) ==
                (ssize_t)qlen)
                nsent++;
            else
                printf("B17-NET multicast send errno=%d\n", errno);
            next_send = now + 500;
        }
        if (left > 200)
            left = 200;
        if (left <= 0)
            break;
        pfd.fd = s;
        pfd.events = POLLIN;
        pfd.revents = 0;
        if (poll(&pfd, 1, left) <= 0)
            continue;
        for (;;) {
            ssize_t n;
            socklen_t fl = sizeof(from);

            memset(&from, 0, sizeof(from));
            n = recvfrom(s, buf, sizeof(buf), MSG_DONTWAIT,
                         (struct sockaddr *)&from, &fl);
            if (n < 0)
                break;
            if (n >= 12 && (buf[2] & 0x80) != 0) {
                int an = (buf[6] << 8) | buf[7];

                recvcount++;
                if (an > 0) {
                    ok = 1;
                    ancount = an;
                    snprintf(fromip, sizeof(fromip), "%s",
                             inet_ntoa(from.sin_addr));
                    break;
                }
            }
        }
    }
    snprintf(detail, sizeof(detail),
             "port=5353 iface=%s sent=%zu recv=%d an=%d from=%s", ifip,
             (size_t)nsent * qlen, recvcount, ancount, fromip);
    check("mdns.multicast", ok, detail);
    close(s);
}

static void reg_cb(DNSServiceRef ref, DNSServiceFlags flags,
                   DNSServiceErrorType err, const char *name,
                   const char *regtype, const char *domain, void *ctx)
{
    (void)ref; (void)flags; (void)name; (void)regtype; (void)domain; (void)ctx;
    g_err = err;
    g_done = 1;
}

static void browse_cb(DNSServiceRef ref, DNSServiceFlags flags,
                      uint32_t ifindex, DNSServiceErrorType err,
                      const char *serviceName, const char *regtype,
                      const char *replyDomain, void *ctx)
{
    (void)ref; (void)ifindex; (void)ctx;
    g_err = err;
    if (err == kDNSServiceErr_NoError &&
        (flags & kDNSServiceFlagsAdd) != 0 &&
        strcmp(serviceName, g_instance) == 0) {
        g_found = 1;
        g_done = 1;
        snprintf(g_regtype, sizeof(g_regtype), "%s", regtype);
        snprintf(g_domain, sizeof(g_domain), "%s", replyDomain);
    }
}

static void resolve_cb(DNSServiceRef ref, DNSServiceFlags flags,
                       uint32_t ifindex, DNSServiceErrorType err,
                       const char *fullname, const char *hosttarget,
                       uint16_t port, uint16_t txtLen,
                       const unsigned char *txt, void *ctx)
{
    (void)ref; (void)flags; (void)ifindex; (void)fullname; (void)txtLen;
    (void)txt; (void)ctx;
    g_err = err;
    if (err == kDNSServiceErr_NoError) {
        g_res_ok = 1;
        snprintf(g_host, sizeof(g_host), "%s", hosttarget);
        g_svcport = ntohs(port);
    }
    g_done = 1;
}

static int process(DNSServiceRef ref, long deadline)
{
    while (!g_done && now_ms() < deadline) {
        fd_set set;
        struct timeval tv;
        long left = deadline - now_ms();
        int fd = DNSServiceRefSockFD(ref);
        int n;

        if (fd < 0)
            return -1;
        if (left <= 0)
            break;
        tv.tv_sec = left / 1000;
        tv.tv_usec = (left % 1000) * 1000;
        FD_ZERO(&set);
        FD_SET(fd, &set);
        n = select(fd + 1, &set, NULL, NULL, &tv);
        if (n <= 0)
            return 0;
        if (DNSServiceProcessResult(ref) != kDNSServiceErr_NoError)
            return -1;
    }
    return g_done;
}

static DNSServiceRef g_rr_ref;
static DNSRecordRef g_rr_rec;
static int g_rr_err;

static void regrec_cb(DNSServiceRef ref, DNSRecordRef rec, DNSServiceFlags flags,
                      DNSServiceErrorType err, void *ctx)
{
    (void)ref; (void)rec; (void)flags; (void)ctx;
    g_rr_err = err;
    g_done = 1;
}

/* Resolve a name that exists only in mDNS: register an A record through the
 * daemon, then getaddrinfo() it and require the exact address back. */
static void do_gai_mdns(void)
{
    char host[80], detail[200], ip[32] = "-";
    unsigned char rdata[4] = { 203, 0, 113, 7 };
    struct addrinfo hints, *res = NULL;
    struct in_addr a4;
    int err = -1;

    a4.s_addr = 0;
    snprintf(host, sizeof(host), "B17host-%ld.local.", (long)getpid());
    g_done = g_rr_err = 0;
    if (DNSServiceCreateConnection(&g_rr_ref) == kDNSServiceErr_NoError &&
        DNSServiceRegisterRecord(g_rr_ref, &g_rr_rec,
                                 kDNSServiceFlagsUnique, 0, host,
                                 kDNSServiceType_A, kDNSServiceClass_IN, 4,
                                 rdata, 120, regrec_cb, NULL) ==
        kDNSServiceErr_NoError) {
        process(g_rr_ref, now_ms() + 2500);
    } else {
        g_rr_err = -1;
    }
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (g_rr_err == 0) {
        int tries;

        for (tries = 0; tries < 5; tries++) {
            err = getaddrinfo(host, NULL, &hints, &res);
            if (err == 0)
                break;
            usleep(300000);
        }
    }
    if (g_rr_ref != NULL) {
        DNSServiceRefDeallocate(g_rr_ref);
        g_rr_ref = NULL;
    }
    if (err == 0 && res != NULL && res->ai_family == AF_INET)
        a4 = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
    snprintf(ip, sizeof(ip), "%s", inet_ntoa(a4));
    snprintf(detail, sizeof(detail), "host=%s af=AF_INET addr=%s err=%d reg=%d",
             host, ip, err, g_rr_err);
    check("dnssd.gai-mdns", err == 0 && res != NULL &&
          res->ai_family == AF_INET && a4.s_addr == inet_addr("203.0.113.7"),
          detail);
    if (res != NULL)
        freeaddrinfo(res);
}

int main(int argc, char **argv)
{
    int host = argc > 1 && strcmp(argv[1], "hostcheck") == 0;
    const char *golden = NULL;
    long t0 = now_ms();
    long pid0 = 0;
    int i, ls = -1, lport = 0;
    char detail[256];

    for (i = 1; i + 1 < argc; i++)
        if (strcmp(argv[i], "--check") == 0)
            golden = argv[i + 1];

    snprintf(g_instance, sizeof(g_instance), "B17-%ld", (long)getpid());

    if (!host)
        (void)configure_guest_iface();
    (void)wait_ipv4(20000);

    check("daemon.socket", access("/var/run/mDNSResponder", F_OK) == 0,
          "/var/run/mDNSResponder");
    if (host) {
        skip("daemon.pid", "hostcheck does not inspect the host daemon");
    } else {
        pid0 = read_pid();
        snprintf(detail, sizeof(detail), "pid=%ld alive=%d", pid0,
                 pid0 > 1 && kill((pid_t)pid0, 0) == 0);
        check("daemon.pid", pid0 > 1 && kill((pid_t)pid0, 0) == 0, detail);
    }

    {
        struct sockaddr_in la;
        socklen_t ll = sizeof(la);

        ls = socket(AF_INET, SOCK_STREAM, 0);
        memset(&la, 0, sizeof(la));
        la.sin_family = AF_INET;
        la.sin_addr.s_addr = INADDR_ANY;
        la.sin_port = 0;
        if (ls >= 0 && bind(ls, (struct sockaddr *)&la, sizeof(la)) == 0 &&
            listen(ls, 1) == 0 &&
            getsockname(ls, (struct sockaddr *)&la, &ll) == 0)
            lport = ntohs(la.sin_port);
    }

    g_done = g_err = 0;
    if (DNSServiceRegister(&g_reg_ref, 0, 0, g_instance, "_b17._tcp", NULL,
                           NULL, htons((uint16_t)lport), 0, NULL, reg_cb,
                           NULL) == kDNSServiceErr_NoError) {
        process(g_reg_ref, now_ms() + 2000);
    } else {
        g_err = -1;
    }
    snprintf(detail, sizeof(detail), "instance=%s port=%d err=%d", g_instance,
             lport, g_err);
    check("dnssd.register", g_err == 0 && lport > 0, detail);

    g_done = g_found = g_err = 0;
    g_regtype[0] = g_domain[0] = '\0';
    {
        int attempt;

        for (attempt = 0; attempt < 3 && !g_found; attempt++) {
            g_done = 0;
            if (DNSServiceBrowse(&g_ref, 0, 0, "_b17._tcp", NULL, browse_cb,
                                 NULL) != kDNSServiceErr_NoError) {
                g_err = -1;
                break;
            }
            process(g_ref, now_ms() + 2500);
            DNSServiceRefDeallocate(g_ref);
            g_ref = NULL;
        }
    }
    snprintf(detail, sizeof(detail), "instance=%s found=%d err=%d", g_instance,
             g_found, g_err);
    check("dnssd.browse", g_found, detail);

    g_done = g_res_ok = g_err = 0;
    g_host[0] = '\0';
    g_svcport = 0;
    if (g_found &&
        DNSServiceResolve(&g_ref, 0, 0, g_instance, "_b17._tcp", "local.",
                          resolve_cb, NULL) == kDNSServiceErr_NoError) {
        process(g_ref, now_ms() + 2500);
        DNSServiceRefDeallocate(g_ref);
        g_ref = NULL;
    } else {
        g_err = -1;
    }
    snprintf(detail, sizeof(detail), "host=%s port=%u err=%d",
             g_host[0] != '\0' ? g_host : "-", g_svcport, g_err);
    check("dnssd.resolve", g_res_ok && g_svcport == (unsigned)lport, detail);

    {
        struct addrinfo hints, *res = NULL;
        int err = -1;
        struct in_addr a4;
        char ip[32] = "-";

        a4.s_addr = 0;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;
        if (g_host[0] != '\0')
            err = getaddrinfo(g_host, NULL, &hints, &res);
        if (err == 0 && res != NULL &&
            res->ai_family == AF_INET)
            a4 = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
        snprintf(ip, sizeof(ip), "%s", inet_ntoa(a4));
        snprintf(detail, sizeof(detail), "host=%s af=AF_INET addr=%s err=%d",
                 g_host[0] != '\0' ? g_host : "-", ip, err);
        check("dnssd.gai", err == 0 && res != NULL &&
              res->ai_family == AF_INET, detail);

        if (err == 0 && res != NULL && ls >= 0) {
            struct addrinfo *ai;
            int cs = -1, connected = 0;

            for (ai = res; ai != NULL && !connected; ai = ai->ai_next) {
                struct sockaddr_in sa = *(struct sockaddr_in *)ai->ai_addr;
                struct pollfd pfd;
                int as = -1;

                sa.sin_port = htons((uint16_t)lport);
                cs = socket(ai->ai_family, SOCK_STREAM, 0);
                if (cs < 0)
                    continue;
                if (connect(cs, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
                    pfd.fd = ls;
                    pfd.events = POLLIN;
                    pfd.revents = 0;
                    if (poll(&pfd, 1, 1500) > 0) {
                        as = accept(ls, NULL, NULL);
                        if (as >= 0) {
                            connected = 1;
                            close(as);
                        }
                    }
                }
                close(cs);
                cs = -1;
            }
            snprintf(detail, sizeof(detail), "port=%d connected=%d", lport,
                     connected);
            check("dnssd.connect", connected, detail);
        } else {
            check("dnssd.connect", 0, "no address from gai");
        }
        if (res != NULL)
            freeaddrinfo(res);
    }
    if (ls >= 0)
        close(ls);

    do_gai_mdns();
    do_multicast();

    if (host) {
        skip("daemon.stable", "hostcheck does not inspect the host daemon");
    } else {
        long pid1 = read_pid();

        snprintf(detail, sizeof(detail), "pid0=%ld pid1=%ld", pid0, pid1);
        check("daemon.stable", pid0 > 1 && pid0 == pid1 &&
              kill((pid_t)pid1, 0) == 0, detail);
    }

    if (g_reg_ref != NULL) {
        DNSServiceRefDeallocate(g_reg_ref);
        g_reg_ref = NULL;
    }

    if (g_fail > 0) {
        FILE *f = fopen("/var/log/mDNSResponder.log", "r");
        char line[240];

        if (f != NULL) {
            static char ring[10][240];
            int n = 0, i, start, cnt;

            while (fgets(line, sizeof(line), f) != NULL) {
                snprintf(ring[n % 10], sizeof(ring[0]), "%s", line);
                n++;
            }
            fclose(f);
            start = n > 10 ? n % 10 : 0;
            cnt = n > 10 ? 10 : n;
            for (i = 0; i < cnt; i++) {
                const char *l = ring[(start + i) % 10];

                printf("B17-LOG %s", l);
                if (l[0] != '\0' && l[strlen(l) - 1] != '\n')
                    printf("\n");
            }
        }
    }

    printf("B17-SUMMARY pass=%d fail=%d skip=%d\n", g_pass, g_fail, g_skip);

    if (golden != NULL) {
        FILE *f = fopen(golden, "r");
        char line[512];
        int diffs = 0, compared = 0;

        if (f == NULL) {
            printf("B17-DIFF golden unreadable %s\n", golden);
            diffs++;
        } else {
            while (fgets(line, sizeof(line), f) != NULL) {
                char name[NAMELEN], status[16];
                int st;

                if (sscanf(line, "B17-CHECK %39s %15s", name, status) != 2)
                    continue;
                if (strcmp(status, "PASS") != 0)
                    continue;
                st = status_of(name);
                compared++;
                if (st != 1) {
                    printf("B17-DIFF %s host=PASS guest=%s\n", name,
                           st == 1 ? "PASS" : st == 0 ? "FAIL" :
                           st == 2 ? "SKIP" : "MISSING");
                    diffs++;
                }
            }
            fclose(f);
        }
        printf("B17-GOLDEN %s compared=%d diffs=%d\n",
               diffs == 0 ? "PASS" : "FAIL", compared, diffs);
        if (diffs != 0)
            g_fail++;
    }

    printf("B17-RESULT %s\n", g_fail == 0 ? "PASS" : "FAIL");
    printf("B17-TIME total_ms=%ld\n", now_ms() - t0);
    return g_fail ? 1 : 0;
}
